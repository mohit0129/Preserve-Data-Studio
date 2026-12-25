// POSIX (Linux & macOS) implementation of SystemImageEngine.
// Supports PDSYS01 image inspection, verification, creation, and restoration,
// plus real disk/partition discovery via lsblk (Linux) and diskutil (macOS).

#include "../../engine/SystemImageEngine.hpp"
#include "../../engine/ActivityLog.hpp"
#include "../../engine/Catalog.hpp"
#include "../../engine/CryptoHash.hpp"
#include "../../engine/PlatformCompat.hpp"
#include "../../engine/SystemTools.hpp"

#include "../../../third_party/json/json.hpp"
#include "../../../third_party/miniz/miniz.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <sys/utsname.h>
#include <unistd.h>

namespace PreserveData {

namespace {

std::string RunCmdCapture(const std::string& cmd) {
    FILE* fp = popen(cmd.c_str(), "r");
    if (!fp) return {};
    std::string out;
    char buf[4096];
    while (size_t n = fread(buf, 1, sizeof(buf), fp)) out.append(buf, n);
    pclose(fp);
    return out;
}

std::string GetOsCaptionPosix() {
    struct utsname u{};
    if (uname(&u) == 0) {
        return std::string(u.sysname) + " " + u.release + " (" + u.machine + ")";
    }
#ifdef __APPLE__
    return "macOS";
#else
    return "Linux";
#endif
}

bool CompressBlockRaw(const uint8_t* src, size_t len, int level, std::vector<uint8_t>& out) {
    if (level <= 0 || len == 0) return false;
    mz_ulong bound = mz_compressBound(static_cast<mz_ulong>(len));
    out.resize(bound);
    mz_ulong outLen = bound;
    int zLvl = (level == 1) ? MZ_BEST_SPEED : ((level >= 3) ? MZ_BEST_COMPRESSION : MZ_DEFAULT_COMPRESSION);
    if (mz_compress2(out.data(), &outLen, src, static_cast<mz_ulong>(len), zLvl) != MZ_OK || outLen >= len) {
        out.clear();
        return false;
    }
    out.resize(outLen);
    return true;
}

bool DecompressBlockRaw(const uint8_t* src, size_t len, size_t expected, std::vector<uint8_t>& out) {
    out.resize(expected);
    mz_ulong outLen = static_cast<mz_ulong>(expected);
    if (mz_uncompress(out.data(), &outLen, src, static_cast<mz_ulong>(len)) != MZ_OK || outLen != expected) {
        out.clear();
        return false;
    }
    return true;
}

bool IsAllZero(const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; ++i) {
        if (data[i] != 0) return false;
    }
    return true;
}

void SetProgMsg(SystemImageProgress* p, const std::string& msg) {
    if (!p) return;
    std::lock_guard<std::mutex> lk(p->msgMutex);
    p->statusMessage = msg;
}

void SetProgError(SystemImageProgress* p, const std::string& err) {
    if (!p) return;
    std::lock_guard<std::mutex> lk(p->msgMutex);
    p->errorMessage = err;
    p->statusMessage = err;
}

} // namespace

SystemImageEngine& SystemImageEngine::Instance() {
    static SystemImageEngine inst;
    return inst;
}

SystemImageEngine::~SystemImageEngine() {
    RequestCancel();
    if (m_worker.joinable()) m_worker.join();
}

void SystemImageEngine::JoinWorkerIfDone() {
    std::lock_guard<std::mutex> lk(m_workerMutex);
    if (m_worker.joinable() && !m_progress.isRunning.load()) {
        m_worker.join();
    }
}

bool SystemImageEngine::IsSystemImageFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) return false;
    char magic[8]{};
    in.read(magic, 8);
    return in.gcount() == 8 && std::memcmp(magic, "PDSYS01\0", 8) == 0;
}

bool SystemImageEngine::IsRunningInWinPE() {
    return false;
}

std::string SystemImageEngine::DetectPartitionRole(const SystemPartitionInfo& p) {
    std::string fs = p.fileSystem;
    std::transform(fs.begin(), fs.end(), fs.begin(), ::tolower);
    if (p.driveLetter == "/" || p.isBoot) return "OS";
    if (p.driveLetter == "/boot/efi" || fs == "vfat" || fs == "fat32") return "EFI";
    if (fs == "swap" || fs == "linux-swap") return "Recovery";
    if (p.driveLetter == "/boot") return "Recovery";
    return "Data";
}

std::vector<SystemDiskInfo> SystemImageEngine::EnumerateDisksAndPartitions() {
    std::vector<SystemDiskInfo> disks;
#ifdef __APPLE__
    std::string raw = RunCmdCapture("diskutil list 2>/dev/null");
    SystemDiskInfo cur;
    int diskIdx = 0;
    std::istringstream iss(raw);
    std::string line;
    auto pushCur = [&]() {
        if (!cur.friendlyName.empty()) {
            disks.push_back(std::move(cur));
            cur = SystemDiskInfo{};
        }
    };
    while (std::getline(iss, line)) {
        if (line.rfind("/dev/disk", 0) == 0) {
            pushCur();
            cur.diskNumber = diskIdx++;
            cur.friendlyName = line.substr(0, line.find(' '));
            cur.partitionStyle = "GPT";
            cur.busType = "APFS/NVMe";
            cur.isSystemDisk = (cur.diskNumber == 0);
            cur.isBootDisk = cur.isSystemDisk;
            continue;
        }
        if (cur.friendlyName.empty()) continue;
        size_t firstNonWs = line.find_first_not_of(" \t");
        if (firstNonWs == std::string::npos) continue;
        std::istringstream ls(line.substr(firstNonWs));
        std::vector<std::string> toks;
        std::string tok;
        while (ls >> tok) toks.push_back(tok);
        if (toks.size() < 4 || toks[0].back() != ':') continue;
        int partNum = 0;
        try {
            partNum = std::stoi(toks[0].substr(0, toks[0].size() - 1));
        } catch (...) {
            continue;
        }
        if (partNum <= 0) continue;
        const std::string& ident = toks.back();
        if (ident.rfind("disk", 0) != 0) continue;
        std::string typeLower = toks[1];
        std::transform(typeLower.begin(), typeLower.end(), typeLower.begin(), ::tolower);

        SystemPartitionInfo p;
        p.diskNumber = cur.diskNumber;
        p.partitionNumber = partNum;
        p.volumeGuidPath = "/dev/" + ident;
        p.volumeLabel = toks.size() >= 3 ? toks[2] : "";
        if (typeLower == "efi") {
            p.fileSystem = "FAT32";
            p.role = "EFI";
            p.isSystem = true;
            p.isHidden = true;
        } else if (typeLower.find("boot") != std::string::npos || p.volumeLabel == "Recovery") {
            p.fileSystem = "APFS";
            p.role = "Recovery";
            p.isHidden = true;
        } else if (typeLower.find("apfs") != std::string::npos || typeLower.find("hfs") != std::string::npos) {
            p.fileSystem = (typeLower.find("hfs") != std::string::npos) ? "HFS+" : "APFS";
            p.role = (p.volumeLabel == "VM" || p.volumeLabel == "Preboot") ? "Recovery" : "OS";
            p.isBoot = (p.role == "OS");
            p.isSystem = (p.role == "OS");
        } else {
            p.fileSystem = toks[1];
            p.role = "Data";
        }
        cur.partitions.push_back(std::move(p));
    }
    pushCur();
#else
    auto jsonStr = [](const nlohmann::json& obj, const char* key, const char* fallback = "") -> std::string {
        auto it = obj.find(key);
        if (it == obj.end() || !it->is_string()) return fallback;
        return it->get<std::string>();
    };
    auto jsonU64 = [](const nlohmann::json& obj, const char* key) -> uint64_t {
        auto it = obj.find(key);
        if (it == obj.end() || it->is_null()) return 0;
        if (it->is_number_unsigned()) return it->get<uint64_t>();
        if (it->is_number_integer()) return static_cast<uint64_t>(std::max<int64_t>(0, it->get<int64_t>()));
        if (it->is_string()) {
            try { return std::stoull(it->get<std::string>()); } catch (...) { return 0; }
        }
        return 0;
    };
    std::string raw = RunCmdCapture("lsblk -b -J -o NAME,KNAME,SIZE,TYPE,FSTYPE,MOUNTPOINT,MODEL,LABEL,PTTYPE 2>/dev/null");
    if (!raw.empty()) {
        auto j = nlohmann::json::parse(raw, nullptr, false);
        if (j.is_object() && j.contains("blockdevices") && j["blockdevices"].is_array()) {
            int diskIdx = 0;
            for (const auto& d : j["blockdevices"]) {
                if (jsonStr(d, "type") != "disk") continue;
                SystemDiskInfo info;
                info.diskNumber = diskIdx++;
                std::string kname = jsonStr(d, "kname", jsonStr(d, "name").c_str());
                std::string model = jsonStr(d, "model");
                info.friendlyName = model.empty() ? ("/dev/" + kname) : (model + " (/dev/" + kname + ")");
                std::string pt = jsonStr(d, "pttype", "GPT");
                std::transform(pt.begin(), pt.end(), pt.begin(), ::toupper);
                info.partitionStyle = pt.empty() ? "GPT" : pt;
                info.sizeBytes = jsonU64(d, "size");
                if (d.contains("children") && d["children"].is_array()) {
                    int pIdx = 1;
                    for (const auto& c : d["children"]) {
                        SystemPartitionInfo p;
                        p.diskNumber = info.diskNumber;
                        p.partitionNumber = pIdx++;
                        p.volumeGuidPath = "/dev/" + jsonStr(c, "kname", jsonStr(c, "name").c_str());
                        p.driveLetter = jsonStr(c, "mountpoint");
                        p.volumeLabel = jsonStr(c, "label");
                        p.fileSystem = jsonStr(c, "fstype");
                        p.sizeBytes = jsonU64(c, "size");
                        p.isBoot = (p.driveLetter == "/" || p.driveLetter == "/boot");
                        p.isSystem = (p.driveLetter == "/" || p.driveLetter == "/boot/efi");
                        p.isHidden = p.driveLetter.empty();
                        p.role = DetectPartitionRole(p);
                        if (p.isSystem) {
                            info.isSystemDisk = true;
                            info.isBootDisk = true;
                        }
                        info.partitions.push_back(std::move(p));
                    }
                } else {
                    SystemPartitionInfo p;
                    p.diskNumber = info.diskNumber;
                    p.partitionNumber = 1;
                    p.volumeGuidPath = "/dev/" + kname;
                    p.driveLetter = jsonStr(d, "mountpoint");
                    p.volumeLabel = jsonStr(d, "label");
                    p.fileSystem = jsonStr(d, "fstype");
                    p.sizeBytes = info.sizeBytes;
                    p.isBoot = (p.driveLetter == "/" || p.driveLetter == "/boot");
                    p.isSystem = (p.driveLetter == "/" || p.driveLetter == "/boot/efi");
                    p.isHidden = p.driveLetter.empty();
                    p.role = DetectPartitionRole(p);
                    if (p.isSystem) {
                        info.isSystemDisk = true;
                        info.isBootDisk = true;
                    }
                    info.partitions.push_back(std::move(p));
                }
                disks.push_back(std::move(info));
            }
        }
    }
#endif
    return disks;
}

SystemBackupPlan SystemImageEngine::BuildSystemBackupPlan() {
    SystemBackupPlan plan;
    plan.isElevated = Platform::IsProcessElevated();
    plan.osCaption = GetOsCaptionPosix();
    plan.osVersion = plan.osCaption;
    auto disks = EnumerateDisksAndPartitions();
    for (const auto& d : disks) {
        if (d.isSystemDisk || d.isBootDisk) {
            plan.osDisk = d;
            for (const auto& p : d.partitions) {
                if (p.isSystem || p.isBoot || p.role == "EFI" || p.role == "OS" || p.role == "Recovery") {
                    plan.systemPartitions.push_back(p);
                    plan.totalRawBytes += p.sizeBytes;
                    plan.estimatedUsedBytes += p.usedBytes > 0 ? p.usedBytes : p.sizeBytes;
                }
            }
            break;
        }
    }
    if (plan.osDisk.friendlyName.empty() && !disks.empty()) {
        plan.osDisk = disks.front();
    }
    if (plan.systemPartitions.empty() && !plan.osDisk.friendlyName.empty()) {
        if (!plan.osDisk.partitions.empty()) {
            plan.systemPartitions = plan.osDisk.partitions;
        } else {
            SystemPartitionInfo fallback;
            fallback.diskNumber = plan.osDisk.diskNumber;
            fallback.partitionNumber = 1;
            fallback.volumeGuidPath = plan.osDisk.friendlyName;
            fallback.fileSystem = "RAW";
            fallback.role = "OS";
            fallback.sizeBytes = plan.osDisk.sizeBytes;
            fallback.isBoot = true;
            fallback.isSystem = true;
            plan.systemPartitions.push_back(fallback);
        }
        for (const auto& p : plan.systemPartitions) {
            plan.totalRawBytes += p.sizeBytes;
            plan.estimatedUsedBytes += p.usedBytes > 0 ? p.usedBytes : p.sizeBytes;
        }
    }
    plan.success = !plan.osDisk.friendlyName.empty();
    if (!plan.success) {
        plan.errorMessage = "Could not detect system disk. Ensure lsblk (Linux) or diskutil (macOS) is available.";
    }
    return plan;
}

bool SystemImageEngine::CreateImageFromSources(
    const SystemImageManifestInfo& metaTemplate,
    const std::vector<RawSourcePartition>& sources,
    const std::vector<uint8_t>& leadInBytes,
    const std::vector<uint8_t>& gptBackupBytes,
    const std::filesystem::path& outputPath,
    int compressionLevel,
    bool encrypt,
    const std::string& password,
    SystemImageProgress* progress,
    std::string& outError
) {
    if (sources.empty()) {
        outError = "No source partitions provided.";
        return false;
    }
    if (encrypt && password.empty()) {
        outError = "Encryption password is required when encryption is enabled.";
        return false;
    }

    std::error_code ec;
    if (!outputPath.parent_path().empty()) {
        std::filesystem::create_directories(outputPath.parent_path(), ec);
    }

    std::ofstream out(outputPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        outError = "Failed to open output image file for writing.";
        return false;
    }

    SysImgHeader hdr{};
    std::memcpy(hdr.magic, "PDSYS01\0", 8);
    hdr.formatVersion = PDSYS_FORMAT_VERSION;
    hdr.blockSize = metaTemplate.blockSize > 0 ? metaTemplate.blockSize : PDSYS_DEFAULT_BLOCK_SIZE;
    if (encrypt) hdr.flags |= PDSYS_FLAG_ENCRYPTED;
    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));

    if (!leadInBytes.empty()) {
        hdr.flags |= PDSYS_FLAG_HAS_LEAD_IN;
        hdr.leadInOffset = static_cast<uint64_t>(out.tellp());
        hdr.leadInLength = leadInBytes.size();
        out.write(reinterpret_cast<const char*>(leadInBytes.data()), static_cast<std::streamsize>(leadInBytes.size()));
    }
    if (!gptBackupBytes.empty()) {
        hdr.flags |= PDSYS_FLAG_HAS_GPT_BACKUP;
        hdr.gptBackupOffset = static_cast<uint64_t>(out.tellp());
        hdr.gptBackupLength = gptBackupBytes.size();
        out.write(reinterpret_cast<const char*>(gptBackupBytes.data()), static_cast<std::streamsize>(gptBackupBytes.size()));
    }

    std::vector<SysImgBlockEntry> index;
    std::vector<uint8_t> rawBuf(hdr.blockSize);
    std::vector<uint8_t> compBuf, encBuf;
    uint64_t totalRaw = 0, totalStored = 0, zeroSkipped = 0;

    for (size_t pIdx = 0; pIdx < sources.size(); ++pIdx) {
        const auto& src = sources[pIdx];
        std::filesystem::path srcPath = !src.backingFile.empty() ? src.backingFile : std::filesystem::path(src.rawDevicePath);
        std::ifstream in(srcPath, std::ios::binary);
        if (!in.is_open()) {
            outError = "Failed to open source: " + srcPath.string();
            return false;
        }
        if (src.deviceBaseOffset > 0) {
            in.seekg(static_cast<std::streamoff>(src.deviceBaseOffset), std::ios::beg);
        }
        uint64_t partSize = src.info.sizeBytes;
        if (partSize == 0 && !src.backingFile.empty()) {
            partSize = std::filesystem::file_size(src.backingFile, ec);
        }

        uint64_t off = 0;
        while (off < partSize) {
            if (progress && progress->cancelRequested.load()) {
                outError = "Backup cancelled by user.";
                return false;
            }
            size_t toRead = static_cast<size_t>(std::min<uint64_t>(hdr.blockSize, partSize - off));
            in.read(reinterpret_cast<char*>(rawBuf.data()), static_cast<std::streamsize>(toRead));
            size_t got = static_cast<size_t>(in.gcount());
            if (got == 0) break;

            SysImgBlockEntry entry{};
            entry.partitionIndex = static_cast<uint32_t>(pIdx);
            entry.volumeOffset = off;
            entry.rawSize = static_cast<uint32_t>(got);
            CryptoHash::ComputeSHA256Raw(rawBuf.data(), got, entry.rawSha256);
            totalRaw += got;

            if (IsAllZero(rawBuf.data(), got)) {
                entry.flags |= PDSYS_BLK_ALL_ZERO;
                zeroSkipped += got;
            } else {
                const uint8_t* payloadPtr = rawBuf.data();
                size_t payloadLen = got;
                if (CompressBlockRaw(rawBuf.data(), got, compressionLevel, compBuf)) {
                    entry.flags |= PDSYS_BLK_COMPRESSED;
                    payloadPtr = compBuf.data();
                    payloadLen = compBuf.size();
                }
                if (encrypt) {
                    std::vector<uint8_t> pt(payloadPtr, payloadPtr + payloadLen);
                    if (!CryptoHash::EncryptAES256(pt, password, encBuf)) {
                        outError = "Block encryption failed.";
                        return false;
                    }
                    entry.flags |= PDSYS_BLK_ENCRYPTED;
                    payloadPtr = encBuf.data();
                    payloadLen = encBuf.size();
                }
                entry.dataOffset = static_cast<uint64_t>(out.tellp());
                entry.storedSize = static_cast<uint32_t>(payloadLen);
                out.write(reinterpret_cast<const char*>(payloadPtr), static_cast<std::streamsize>(payloadLen));
                totalStored += payloadLen;
            }
            index.push_back(entry);
            off += got;
            if (progress) {
                progress->bytesRead = totalRaw;
                progress->bytesWritten = totalStored;
                progress->skippedZeroBytes = zeroSkipped;
                progress->blocksDone = static_cast<uint32_t>(index.size());
            }
        }
    }

    hdr.blockIndexOffset = static_cast<uint64_t>(out.tellp());
    hdr.blockCount = static_cast<uint32_t>(index.size());
    hdr.blockIndexLength = static_cast<uint64_t>(index.size()) * sizeof(SysImgBlockEntry);
    if (!index.empty()) {
        out.write(reinterpret_cast<const char*>(index.data()), static_cast<std::streamsize>(hdr.blockIndexLength));
    }

    SystemImageManifestInfo finalMeta = metaTemplate;
    finalMeta.partitions.clear();
    finalMeta.partitions.reserve(sources.size());
    for (const auto& src : sources) {
        finalMeta.partitions.push_back(src.info);
    }
    if (finalMeta.hasVssSnapshot) hdr.flags |= PDSYS_FLAG_HAS_VSS;
    nlohmann::json mj = nlohmann::json::parse(ManifestToJson(finalMeta));
    mj["blockCount"] = hdr.blockCount;
    mj["totalRawBytes"] = totalRaw;
    mj["totalStoredBytes"] = totalStored;
    mj["skippedZeroBytes"] = zeroSkipped;
    mj["isEncrypted"] = encrypt;
    if (mj["backupId"].get<std::string>().empty()) mj["backupId"] = Catalog::GenerateBackupId();
    if (mj["timestampIso"].get<std::string>().empty()) mj["timestampIso"] = Catalog::GetCurrentTimestampIso();
    std::string mStr = mj.dump();
    std::vector<uint8_t> mBytes(mStr.begin(), mStr.end());
    if (encrypt) {
        std::vector<uint8_t> mEnc;
        if (!CryptoHash::EncryptAES256(mBytes, password, mEnc)) {
            outError = "Manifest encryption failed.";
            return false;
        }
        mBytes = std::move(mEnc);
    }

    hdr.manifestOffset = static_cast<uint64_t>(out.tellp());
    hdr.manifestLength = mBytes.size();
    CryptoHash::ComputeSHA256Raw(mBytes.data(), mBytes.size(), hdr.manifestSha256);
    out.write(reinterpret_cast<const char*>(mBytes.data()), static_cast<std::streamsize>(mBytes.size()));

    out.seekp(0, std::ios::beg);
    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    out.flush();
    return out.good();
}

SystemImageManifestInfo SystemImageEngine::ReadImageManifest(const std::filesystem::path& imagePath, const std::string& password) {
    SystemImageManifestInfo info;
    std::ifstream in(imagePath, std::ios::binary);
    if (!in.is_open()) {
        info.errorMessage = "Could not open image file.";
        return info;
    }
    SysImgHeader hdr{};
    in.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    if (in.gcount() != static_cast<std::streamsize>(sizeof(hdr)) || std::memcmp(hdr.magic, "PDSYS01\0", 8) != 0) {
        info.errorMessage = "Not a valid PDSYS01 system image.";
        return info;
    }
    info.isSystemImage = true;
    info.isEncrypted = (hdr.flags & PDSYS_FLAG_ENCRYPTED) != 0;
    info.hasVssSnapshot = (hdr.flags & PDSYS_FLAG_HAS_VSS) != 0;
    info.blockSize = hdr.blockSize;
    info.blockCount = hdr.blockCount;

    std::vector<uint8_t> mBytes(static_cast<size_t>(hdr.manifestLength));
    in.seekg(static_cast<std::streamoff>(hdr.manifestOffset), std::ios::beg);
    in.read(reinterpret_cast<char*>(mBytes.data()), static_cast<std::streamsize>(mBytes.size()));
    uint8_t sha[32]{};
    CryptoHash::ComputeSHA256Raw(mBytes.data(), mBytes.size(), sha);
    if (std::memcmp(sha, hdr.manifestSha256, 32) != 0) {
        info.errorMessage = "Manifest integrity check failed (checksum mismatch).";
        return info;
    }

    if (info.isEncrypted) {
        if (password.empty()) {
            info.requiresPassword = true;
            info.errorMessage = "Image is encrypted; password required.";
            return info;
        }
        std::vector<uint8_t> plain;
        if (!CryptoHash::DecryptAES256(mBytes, password, plain)) {
            info.requiresPassword = true;
            info.errorMessage = "Incorrect password for encrypted system image.";
            return info;
        }
        mBytes = std::move(plain);
    }

    auto j = nlohmann::json::parse(std::string(mBytes.begin(), mBytes.end()), nullptr, false);
    if (!j.is_object()) {
        info.errorMessage = "Invalid manifest JSON.";
        return info;
    }
    info.backupId = j.value("backupId", "");
    info.profileName = j.value("profileName", "");
    info.backupMode = j.value("backupMode", "system");
    info.timestampIso = j.value("timestampIso", "");
    info.osCaption = j.value("osCaption", "");
    info.sourceDiskStyle = j.value("sourceDiskStyle", "GPT");
    info.sourceDiskNumber = j.value("sourceDiskNumber", 0);
    info.sourceDiskSizeBytes = j.value("sourceDiskSizeBytes", uint64_t{0});
    info.sectorSize = j.value("sectorSize", uint32_t{512});
    info.compressionLevel = j.value("compressionLevel", 2);
    info.totalRawBytes = j.value("totalRawBytes", uint64_t{0});
    info.totalStoredBytes = j.value("totalStoredBytes", uint64_t{0});
    info.skippedZeroBytes = j.value("skippedZeroBytes", uint64_t{0});
    if (j.contains("partitions") && j["partitions"].is_array()) {
        for (const auto& pj : j["partitions"]) {
            SystemPartitionInfo p;
            p.diskNumber = pj.value("diskNumber", 0);
            p.partitionNumber = pj.value("partitionNumber", 0);
            p.driveLetter = pj.value("driveLetter", "");
            p.volumeLabel = pj.value("volumeLabel", "");
            p.fileSystem = pj.value("fileSystem", "");
            p.role = pj.value("role", "Data");
            p.offsetBytes = pj.value("offsetBytes", uint64_t{0});
            p.sizeBytes = pj.value("sizeBytes", uint64_t{0});
            p.usedBytes = pj.value("usedBytes", uint64_t{0});
            p.isBoot = pj.value("isBoot", false);
            p.isSystem = pj.value("isSystem", false);
            p.isHidden = pj.value("isHidden", false);
            info.partitions.push_back(std::move(p));
        }
    }
    info.success = true;
    return info;
}

SystemImageVerifyResult SystemImageEngine::VerifySystemImage(
    const std::filesystem::path& imagePath,
    const std::string& password,
    std::function<void(double, const std::string&)> onProgress
) {
    SystemImageVerifyResult vr;
    vr.manifest = ReadImageManifest(imagePath, password);
    vr.isEncrypted = vr.manifest.isEncrypted;
    if (!vr.manifest.success) {
        vr.wrongPassword = vr.manifest.requiresPassword && !password.empty();
        vr.summaryMessage = vr.manifest.errorMessage;
        return vr;
    }

    std::ifstream in(imagePath, std::ios::binary);
    SysImgHeader hdr{};
    in.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    std::vector<SysImgBlockEntry> index(hdr.blockCount);
    if (hdr.blockCount > 0) {
        in.seekg(static_cast<std::streamoff>(hdr.blockIndexOffset), std::ios::beg);
        in.read(reinterpret_cast<char*>(index.data()), static_cast<std::streamsize>(hdr.blockIndexLength));
    }

    vr.totalBlocks = hdr.blockCount;
    std::vector<uint8_t> stored, dec, raw;
    for (uint32_t i = 0; i < hdr.blockCount; ++i) {
        const auto& e = index[i];
        vr.totalRawBytes += e.rawSize;
        if (e.flags & PDSYS_BLK_ALL_ZERO) {
            vr.zeroBlocks++;
            vr.verifiedBlocks++;
            continue;
        }
        stored.resize(e.storedSize);
        in.seekg(static_cast<std::streamoff>(e.dataOffset), std::ios::beg);
        in.read(reinterpret_cast<char*>(stored.data()), static_cast<std::streamsize>(stored.size()));
        const uint8_t* ptr = stored.data();
        size_t len = stored.size();
        if (e.flags & PDSYS_BLK_ENCRYPTED) {
            if (!CryptoHash::DecryptAES256(stored, password, dec)) {
                vr.corruptedBlocks++;
                continue;
            }
            ptr = dec.data();
            len = dec.size();
        }
        if (e.flags & PDSYS_BLK_COMPRESSED) {
            if (!DecompressBlockRaw(ptr, len, e.rawSize, raw)) {
                vr.corruptedBlocks++;
                continue;
            }
            ptr = raw.data();
            len = raw.size();
        }
        uint8_t sha[32]{};
        CryptoHash::ComputeSHA256Raw(ptr, len, sha);
        if (std::memcmp(sha, e.rawSha256, 32) == 0) vr.verifiedBlocks++;
        else vr.corruptedBlocks++;

        if (onProgress && (i % 8 == 0 || i + 1 == hdr.blockCount)) {
            onProgress(static_cast<double>(i + 1) / hdr.blockCount, "Verifying block " + std::to_string(i + 1) + "/" + std::to_string(hdr.blockCount));
        }
    }
    vr.success = (vr.corruptedBlocks == 0);
    vr.summaryMessage = vr.success
        ? ("Verified " + std::to_string(vr.verifiedBlocks) + "/" + std::to_string(vr.totalBlocks) + " blocks (100% healthy).")
        : ("Detected " + std::to_string(vr.corruptedBlocks) + " corrupted block(s).");
    return vr;
}

bool SystemImageEngine::RestorePartitionFromImageToFile(
    const std::filesystem::path& imagePath,
    const std::string& password,
    uint32_t partitionIndex,
    const std::filesystem::path& targetPath,
    uint64_t targetOffset,
    bool verifySha256,
    SystemImageProgress* progress,
    std::string& outError
) {
    auto m = ReadImageManifest(imagePath, password);
    if (!m.success) {
        outError = m.errorMessage;
        return false;
    }
    std::ifstream in(imagePath, std::ios::binary);
    SysImgHeader hdr{};
    in.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
    std::vector<SysImgBlockEntry> index(hdr.blockCount);
    if (hdr.blockCount > 0) {
        in.seekg(static_cast<std::streamoff>(hdr.blockIndexOffset), std::ios::beg);
        in.read(reinterpret_cast<char*>(index.data()), static_cast<std::streamsize>(hdr.blockIndexLength));
    }

    std::fstream out(targetPath, std::ios::binary | std::ios::in | std::ios::out);
    if (!out.is_open()) {
        out.open(targetPath, std::ios::binary | std::ios::out | std::ios::trunc);
    }
    if (!out.is_open()) {
        outError = "Failed to open restore destination: " + targetPath.string();
        return false;
    }

    std::vector<uint8_t> stored, dec, raw, zeroBuf;
    for (const auto& e : index) {
        if (e.partitionIndex != partitionIndex) continue;
        if (progress && progress->cancelRequested.load()) {
            outError = "Restore cancelled by user.";
            return false;
        }
        out.seekp(static_cast<std::streamoff>(targetOffset + e.volumeOffset), std::ios::beg);
        if (e.flags & PDSYS_BLK_ALL_ZERO) {
            zeroBuf.assign(e.rawSize, 0);
            out.write(reinterpret_cast<const char*>(zeroBuf.data()), static_cast<std::streamsize>(e.rawSize));
            continue;
        }
        stored.resize(e.storedSize);
        in.seekg(static_cast<std::streamoff>(e.dataOffset), std::ios::beg);
        in.read(reinterpret_cast<char*>(stored.data()), static_cast<std::streamsize>(stored.size()));
        const uint8_t* ptr = stored.data();
        size_t len = stored.size();
        if (e.flags & PDSYS_BLK_ENCRYPTED) {
            if (!CryptoHash::DecryptAES256(stored, password, dec)) {
                outError = "Block decryption failed.";
                return false;
            }
            ptr = dec.data();
            len = dec.size();
        }
        if (e.flags & PDSYS_BLK_COMPRESSED) {
            if (!DecompressBlockRaw(ptr, len, e.rawSize, raw)) {
                outError = "Block decompression failed.";
                return false;
            }
            ptr = raw.data();
            len = raw.size();
        }
        if (verifySha256) {
            uint8_t sha[32]{};
            CryptoHash::ComputeSHA256Raw(ptr, len, sha);
            if (std::memcmp(sha, e.rawSha256, 32) != 0) {
                outError = "Restored block SHA-256 checksum mismatch.";
                return false;
            }
        }
        out.write(reinterpret_cast<const char*>(ptr), static_cast<std::streamsize>(len));
    }
    out.flush();
    return out.good();
}

bool SystemImageEngine::StartSystemBackup(const std::filesystem::path&, const std::string&, int, bool, const std::string&, std::string& outError) {
    outError = Platform::IsProcessElevated()
        ? "Live full-system block backup on Linux/macOS requires an offline snapshot device (use File Backup for live OS data, or mount a snapshot volume)."
        : "Root privileges (sudo) are required for raw system block backup.";
    return false;
}

bool SystemImageEngine::StartDiskPartitionBackup(int, const std::vector<int>&, const std::filesystem::path&, const std::string&, int, bool, const std::string&, std::string& outError) {
    outError = Platform::IsProcessElevated()
        ? "Raw disk/partition block backup requires unmounted block devices or an LVM/Btrfs/APFS snapshot."
        : "Root privileges (sudo) are required for raw disk/partition backup.";
    return false;
}

bool SystemImageEngine::StartRestoreImage(const std::filesystem::path&, const std::string&, int, int, const std::string&, bool, std::string& outError) {
    outError = Platform::IsProcessElevated()
        ? "Live raw disk/partition restore should be performed to a secondary unmounted device or from rescue media."
        : "Root privileges (sudo) are required for raw disk/partition restore.";
    return false;
}

void SystemImageEngine::RequestCancel() {
    m_progress.cancelRequested = true;
}

void SystemImageEngine::ResetProgress() {
    JoinWorkerIfDone();
    m_progress.isRunning = false;
    m_progress.isFinished = false;
    m_progress.isSuccess = false;
    m_progress.cancelRequested = false;
    m_progress.percent = 0.0;
    m_progress.bytesRead = 0;
    m_progress.bytesWritten = 0;
    m_progress.totalBytes = 0;
    m_progress.skippedZeroBytes = 0;
    m_progress.speedMBs = 0.0;
    m_progress.blocksDone = 0;
    m_progress.blocksTotal = 0;
    SetProgMsg(&m_progress, "");
}

std::string SystemImageEngine::GetProgressJson() const {
    std::lock_guard<std::mutex> lk(m_progress.msgMutex);
    return nlohmann::json({
        {"isRunning", m_progress.isRunning.load()},
        {"isFinished", m_progress.isFinished.load()},
        {"isSuccess", m_progress.isSuccess.load()},
        {"percent", m_progress.percent.load()},
        {"bytesRead", m_progress.bytesRead.load()},
        {"bytesWritten", m_progress.bytesWritten.load()},
        {"totalBytes", m_progress.totalBytes.load()},
        {"skippedZeroBytes", m_progress.skippedZeroBytes.load()},
        {"speedMBs", m_progress.speedMBs.load()},
        {"blocksDone", m_progress.blocksDone.load()},
        {"blocksTotal", m_progress.blocksTotal.load()},
        {"operationName", m_progress.operationName},
        {"statusMessage", m_progress.statusMessage},
        {"errorMessage", m_progress.errorMessage},
        {"outputPath", m_progress.outputPath},
    }).dump();
}

std::string SystemImageEngine::DisksToJson(const std::vector<SystemDiskInfo>& disks) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& d : disks) {
        nlohmann::json pj = nlohmann::json::array();
        for (const auto& p : d.partitions) {
            pj.push_back({
                {"diskNumber", p.diskNumber},
                {"partitionNumber", p.partitionNumber},
                {"driveLetter", p.driveLetter},
                {"volumeLabel", p.volumeLabel},
                {"fileSystem", p.fileSystem},
                {"role", p.role},
                {"offsetBytes", p.offsetBytes},
                {"sizeBytes", p.sizeBytes},
                {"usedBytes", p.usedBytes},
                {"isBoot", p.isBoot},
                {"isSystem", p.isSystem},
                {"isHidden", p.isHidden},
            });
        }
        arr.push_back({
            {"diskNumber", d.diskNumber},
            {"friendlyName", d.friendlyName},
            {"busType", d.busType},
            {"partitionStyle", d.partitionStyle},
            {"sizeBytes", d.sizeBytes},
            {"isSystemDisk", d.isSystemDisk},
            {"isBootDisk", d.isBootDisk},
            {"isReadOnly", d.isReadOnly},
            {"partitions", std::move(pj)},
        });
    }
    return arr.dump();
}

std::string SystemImageEngine::PlanToJson(const SystemBackupPlan& plan) {
    nlohmann::json pj = nlohmann::json::array();
    for (const auto& p : plan.systemPartitions) {
        pj.push_back({
            {"diskNumber", p.diskNumber},
            {"partitionNumber", p.partitionNumber},
            {"driveLetter", p.driveLetter},
            {"volumeLabel", p.volumeLabel},
            {"fileSystem", p.fileSystem},
            {"role", p.role},
            {"offsetBytes", p.offsetBytes},
            {"sizeBytes", p.sizeBytes},
            {"usedBytes", p.usedBytes},
            {"isBoot", p.isBoot},
            {"isSystem", p.isSystem},
            {"isHidden", p.isHidden},
        });
    }
    return nlohmann::json({
        {"success", plan.success},
        {"isWinPE", plan.isWinPE},
        {"isElevated", plan.isElevated},
        {"errorMessage", plan.errorMessage},
        {"osCaption", plan.osCaption},
        {"osVersion", plan.osVersion},
        {"totalRawBytes", plan.totalRawBytes},
        {"estimatedUsedBytes", plan.estimatedUsedBytes},
        {"osDisk", nlohmann::json::parse(DisksToJson({plan.osDisk}))[0]},
        {"systemPartitions", std::move(pj)},
    }).dump();
}

std::string SystemImageEngine::ManifestToJson(const SystemImageManifestInfo& m) {
    nlohmann::json pj = nlohmann::json::array();
    for (const auto& p : m.partitions) {
        pj.push_back({
            {"diskNumber", p.diskNumber},
            {"partitionNumber", p.partitionNumber},
            {"driveLetter", p.driveLetter},
            {"volumeLabel", p.volumeLabel},
            {"fileSystem", p.fileSystem},
            {"role", p.role},
            {"offsetBytes", p.offsetBytes},
            {"sizeBytes", p.sizeBytes},
            {"usedBytes", p.usedBytes},
            {"isBoot", p.isBoot},
            {"isSystem", p.isSystem},
            {"isHidden", p.isHidden},
        });
    }
    return nlohmann::json({
        {"success", m.success},
        {"isSystemImage", m.isSystemImage},
        {"isEncrypted", m.isEncrypted},
        {"requiresPassword", m.requiresPassword},
        {"hasVssSnapshot", m.hasVssSnapshot},
        {"errorMessage", m.errorMessage},
        {"backupId", m.backupId},
        {"profileName", m.profileName},
        {"backupMode", m.backupMode},
        {"timestampIso", m.timestampIso},
        {"osCaption", m.osCaption},
        {"sourceDiskStyle", m.sourceDiskStyle},
        {"sourceDiskNumber", m.sourceDiskNumber},
        {"sourceDiskSizeBytes", m.sourceDiskSizeBytes},
        {"sectorSize", m.sectorSize},
        {"compressionLevel", m.compressionLevel},
        {"blockSize", m.blockSize},
        {"blockCount", m.blockCount},
        {"totalRawBytes", m.totalRawBytes},
        {"totalStoredBytes", m.totalStoredBytes},
        {"skippedZeroBytes", m.skippedZeroBytes},
        {"partitions", std::move(pj)},
    }).dump();
}

std::string SystemImageEngine::VerifyToJson(const SystemImageVerifyResult& v) {
    return nlohmann::json({
        {"success", v.success},
        {"isEncrypted", v.isEncrypted},
        {"wrongPassword", v.wrongPassword},
        {"totalBlocks", v.totalBlocks},
        {"verifiedBlocks", v.verifiedBlocks},
        {"zeroBlocks", v.zeroBlocks},
        {"corruptedBlocks", v.corruptedBlocks},
        {"totalRawBytes", v.totalRawBytes},
        {"summaryMessage", v.summaryMessage},
        {"manifest", nlohmann::json::parse(ManifestToJson(v.manifest))},
    }).dump();
}

} // namespace PreserveData
