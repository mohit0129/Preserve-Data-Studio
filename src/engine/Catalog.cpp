#include "Catalog.hpp"
#include "CryptoHash.hpp"
#include "../../third_party/json/json.hpp"
#include <chrono>
#include <sstream>
#include <iomanip>
#include <random>
#include <windows.h>

using json = nlohmann::json;

namespace PreserveData {

static bool MatchesPattern(const std::string& path, const std::string& pattern) {
    if (pattern.empty()) return false;
    // Simple wildcards: *ext or exact name
    if (pattern.front() == '*' && pattern.size() > 1) {
        std::string ext = pattern.substr(1);
        if (path.size() >= ext.size() && path.compare(path.size() - ext.size(), ext.size(), ext) == 0) {
            return true;
        }
    }
    if (path.find(pattern) != std::string::npos) {
        return true;
    }
    return false;
}

static bool IsExcluded(const std::string& relativePath, const std::vector<std::string>& excludePatterns) {
    for (const auto& pat : excludePatterns) {
        if (pat.empty()) continue;
        if (MatchesPattern(relativePath, pat)) {
            return true;
        }
    }
    return false;
}

std::string Catalog::ToJson(const BackupManifest& m) {
    json j;
    j["backupId"] = m.backupId;
    j["profileName"] = m.profileName;
    j["backupType"] = BackupTypeToString(m.backupType);
    j["parentBackupId"] = m.parentBackupId;
    j["timestampIso"] = m.timestampIso;
    j["timestampEpoch"] = m.timestampEpoch;
    j["sourceRoots"] = m.sourceRoots;
    j["destinationArchive"] = m.destinationArchive;
    j["compressionLevel"] = static_cast<int>(m.compressionLevel);
    j["isEncrypted"] = m.isEncrypted;
    j["totalOriginalBytes"] = m.totalOriginalBytes;
    j["totalCompressedBytes"] = m.totalCompressedBytes;
    j["durationMs"] = m.durationMs;

    json fileList = json::array();
    for (const auto& f : m.files) {
        json fj;
        fj["relativePath"] = f.relativePath;
        fj["sourceRoot"] = f.sourceRoot;
        fj["fileSize"] = f.fileSize;
        fj["compressedSize"] = f.compressedSize;
        fj["streamOffset"] = f.streamOffset;
        fj["streamSize"] = f.streamSize;
        fj["sha256"] = f.sha256;
        fj["lastModifiedTime"] = f.lastModifiedTime;
        fj["attributes"] = f.attributes;
        fj["isDeleted"] = f.isDeleted;
        fj["parentBackupId"] = f.parentBackupId;
        fileList.push_back(fj);
    }
    j["files"] = fileList;

    return j.dump();
}

bool Catalog::FromJson(const std::string& jsonStr, BackupManifest& outManifest) {
    try {
        json j = json::parse(jsonStr);
        outManifest.backupId = j.value("backupId", "");
        outManifest.profileName = j.value("profileName", "");
        outManifest.backupType = StringToBackupType(j.value("backupType", "Full"));
        outManifest.parentBackupId = j.value("parentBackupId", "");
        outManifest.timestampIso = j.value("timestampIso", "");
        outManifest.timestampEpoch = j.value("timestampEpoch", 0LL);
        outManifest.sourceRoots = j.value("sourceRoots", std::vector<std::string>{});
        outManifest.destinationArchive = j.value("destinationArchive", "");
        outManifest.compressionLevel = static_cast<CompressionLevel>(j.value("compressionLevel", 6));
        outManifest.isEncrypted = j.value("isEncrypted", false);
        outManifest.totalOriginalBytes = j.value("totalOriginalBytes", 0ULL);
        outManifest.totalCompressedBytes = j.value("totalCompressedBytes", 0ULL);
        outManifest.durationMs = j.value("durationMs", 0ULL);

        outManifest.files.clear();
        if (j.contains("files") && j["files"].is_array()) {
            for (const auto& fj : j["files"]) {
                FileEntry f;
                f.relativePath = fj.value("relativePath", "");
                f.sourceRoot = fj.value("sourceRoot", "");
                f.fileSize = fj.value("fileSize", 0ULL);
                f.compressedSize = fj.value("compressedSize", 0ULL);
                f.streamOffset = fj.value("streamOffset", 0ULL);
                f.streamSize = fj.value("streamSize", 0ULL);
                f.sha256 = fj.value("sha256", "");
                f.lastModifiedTime = fj.value("lastModifiedTime", 0LL);
                f.attributes = fj.value("attributes", 0U);
                f.isDeleted = fj.value("isDeleted", false);
                f.parentBackupId = fj.value("parentBackupId", "");
                outManifest.files.push_back(f);
            }
        }
        return true;
    } catch (const std::exception&) {
        return false;
    }
}

std::vector<FileEntry> Catalog::ScanSourceRoots(
    const std::vector<std::filesystem::path>& sourceRoots,
    const std::vector<std::string>& excludePatterns,
    bool computeHashes
) {
    std::vector<FileEntry> entries;

    for (const auto& root : sourceRoots) {
        std::error_code ec;
        if (!std::filesystem::exists(root, ec)) continue;

        std::string rootStr = root.string();

        if (std::filesystem::is_regular_file(root, ec)) {
            // Single file
            std::string filename = root.filename().string();
            if (!IsExcluded(filename, excludePatterns)) {
                FileEntry fe;
                fe.relativePath = filename;
                fe.sourceRoot = root.parent_path().string();
                fe.absoluteDiskPath = root.string();
                fe.fileSize = std::filesystem::file_size(root, ec);
                auto ftime = std::filesystem::last_write_time(root, ec);
                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now()
                );
                fe.lastModifiedTime = std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();
                if (computeHashes) {
                    fe.sha256 = CryptoHash::ComputeFileSHA256(root);
                }
                entries.push_back(fe);
            }
            continue;
        }

        // Recursive directory traversal
        for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (ec) continue;

            if (dirEntry.is_regular_file(ec)) {
                std::filesystem::path rel = std::filesystem::relative(dirEntry.path(), root, ec);
                std::string relStr = rel.string();
                std::replace(relStr.begin(), relStr.end(), '\\', '/');

                if (IsExcluded(relStr, excludePatterns)) {
                    continue;
                }

                FileEntry fe;
                fe.relativePath = relStr;
                fe.sourceRoot = rootStr;
                fe.absoluteDiskPath = dirEntry.path().string();
                fe.fileSize = dirEntry.file_size(ec);

                auto ftime = dirEntry.last_write_time(ec);
                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now()
                );
                fe.lastModifiedTime = std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();

                if (computeHashes) {
                    fe.sha256 = CryptoHash::ComputeFileSHA256(dirEntry.path());
                }

                entries.push_back(fe);
            }
        }
    }

    return entries;
}

void Catalog::ComputeDelta(
    const std::vector<FileEntry>& currentScan,
    const BackupManifest& parentManifest,
    BackupType backupType,
    std::vector<FileEntry>& outFilesToBackup,
    std::vector<FileEntry>& outCompleteSnapshotFiles
) {
    outFilesToBackup.clear();
    outCompleteSnapshotFiles.clear();

    auto parentMap = parentManifest.GetFileMap();
    std::unordered_map<std::string, bool> seenInCurrent;

    for (auto entry : currentScan) {
        seenInCurrent[entry.relativePath] = true;

        auto it = parentMap.find(entry.relativePath);
        if (it == parentMap.end()) {
            // New file!
            entry.isNew = true;
            entry.isModified = false;
            if (entry.sha256.empty()) {
                entry.sha256 = CryptoHash::ComputeFileSHA256(entry.absoluteDiskPath);
            }
            outFilesToBackup.push_back(entry);
            outCompleteSnapshotFiles.push_back(entry);
        } else {
            // Check if file modified (size diff or timestamp diff)
            const auto& pFile = it->second;
            bool modified = (entry.fileSize != pFile.fileSize) || (entry.lastModifiedTime != pFile.lastModifiedTime);

            if (modified) {
                // Confirm with SHA-256
                if (entry.sha256.empty()) {
                    entry.sha256 = CryptoHash::ComputeFileSHA256(entry.absoluteDiskPath);
                }
                if (entry.sha256 != pFile.sha256) {
                    entry.isModified = true;
                    entry.isNew = false;
                    outFilesToBackup.push_back(entry);
                    outCompleteSnapshotFiles.push_back(entry);
                    continue;
                }
            }

            // Unmodified file!
            FileEntry reused = pFile;
            reused.absoluteDiskPath = entry.absoluteDiskPath;
            reused.isModified = false;
            reused.isNew = false;
            if (reused.parentBackupId.empty()) {
                reused.parentBackupId = parentManifest.backupId;
            }
            outCompleteSnapshotFiles.push_back(reused);
        }
    }

    // Check for deleted files (only relevant in incremental)
    if (backupType == BackupType::Incremental) {
        for (const auto& [relPath, pFile] : parentMap) {
            if (!pFile.isDeleted && seenInCurrent.find(relPath) == seenInCurrent.end()) {
                FileEntry deleted = pFile;
                deleted.isDeleted = true;
                outCompleteSnapshotFiles.push_back(deleted);
            }
        }
    }
}

std::string Catalog::GenerateBackupId() {
    auto now = std::chrono::system_clock::now();
    auto in_time_t = std::chrono::system_clock::to_time_t(now);
    std::tm bt;
    localtime_s(&bt, &in_time_t);

    std::random_device rd;
    std::mt19937 gen(rd());
    std::uniform_int_distribution<uint32_t> dis(0x1000, 0xFFFF);

    std::ostringstream oss;
    oss << "PD_" << std::put_time(&bt, "%Y%m%d_%H%M%S") << "_" << std::hex << std::uppercase << dis(gen);
    return oss.str();
}

std::string Catalog::GetCurrentTimestampIso() {
    auto now = std::chrono::system_clock::now();
    auto in_time_t = std::chrono::system_clock::to_time_t(now);
    std::tm bt;
    gmtime_s(&bt, &in_time_t);

    std::ostringstream oss;
    oss << std::put_time(&bt, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

} // namespace PreserveData
