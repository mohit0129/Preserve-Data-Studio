#define NOMINMAX
#include "Catalog.hpp"
#include "CryptoHash.hpp"
#include "Compressor.hpp"
#include "FormatFilter.hpp"
#include "LzmaEngine.hpp"
#include "PlatformCompat.hpp"
#include "../../third_party/json/json.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <random>
#include <sstream>
#include <thread>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/statvfs.h>
#endif

using json = nlohmann::json;

namespace PreserveData {

namespace {
std::atomic<bool> g_estimateCancelFlag{false};
} // namespace

std::string PathToUtf8(const std::filesystem::path& p) {
    return Platform::PathToUtf8String(p);
}

std::filesystem::path Utf8ToPath(const std::string& utf8) {
    return Platform::Utf8StringToPath(utf8);
}

static bool MatchesPattern(const std::string& path, const std::string& pattern) {
    if (pattern.empty()) return false;
    std::string normPath = path;
    std::replace(normPath.begin(), normPath.end(), '\\', '/');
    std::string pat = pattern;
    std::replace(pat.begin(), pat.end(), '\\', '/');
    while (!pat.empty() && pat.front() == ' ') pat.erase(0, 1);
    while (!pat.empty() && pat.back() == ' ') pat.pop_back();
    if (pat.empty()) return false;

    // Extension / suffix wildcard: "*.tmp" or "*_bak"
    if (pat.front() == '*' && pat.size() > 1) {
        std::string suffix = pat.substr(1);
        if (normPath.size() >= suffix.size() &&
            normPath.compare(normPath.size() - suffix.size(), suffix.size(), suffix) == 0) {
            return true;
        }
        return false;
    }

    // Exact segment match (prevents ".git" from skipping "digital.txt" or ".gitignore")
    if (normPath == pat) return true;
    if (normPath.size() > pat.size() &&
        normPath.compare(0, pat.size(), pat) == 0 &&
        normPath[pat.size()] == '/') {
        return true;
    }
    if (normPath.size() > pat.size() &&
        normPath.compare(normPath.size() - pat.size(), pat.size(), pat) == 0 &&
        normPath[normPath.size() - pat.size() - 1] == '/') {
        return true;
    }
    std::string mid = "/" + pat + "/";
    if (normPath.find(mid) != std::string::npos) {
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
    j["parentArchivePath"] = m.parentArchivePath;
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
        outManifest.parentArchivePath = j.value("parentArchivePath", "");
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
            outManifest.files.reserve(j["files"].size());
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
                outManifest.files.push_back(std::move(f));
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
    const bool multipleRoots = sourceRoots.size() > 1;

    for (const auto& root : sourceRoots) {
        std::error_code ec;
        if (!std::filesystem::exists(root, ec)) continue;

        if (std::filesystem::is_regular_file(root, ec)) {
            std::string filename = PathToUtf8(root.filename());
            if (!IsExcluded(filename, excludePatterns)) {
                FileEntry fe;
                fe.relativePath = filename;
                fe.sourceRoot = PathToUtf8(root.parent_path());
                fe.absoluteDiskPath = PathToUtf8(root);
                fe.fileSize = std::filesystem::file_size(root, ec);
                auto ftime = std::filesystem::last_write_time(root, ec);
                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now()
                );
                fe.lastModifiedTime = std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();
                if (computeHashes) {
                    fe.sha256 = CryptoHash::ComputeFileSHA256(root);
                }
                entries.push_back(std::move(fe));
            }
            continue;
        }

        // Prefix root directory name when backing up multiple roots to prevent path collisions
        std::string rootFolderPrefix;
        std::string effectiveRootUtf8;
        if (multipleRoots) {
            std::filesystem::path normRoot = root;
            std::string rootStr = PathToUtf8(normRoot);
            while (rootStr.size() > 3 && (rootStr.back() == '/' || rootStr.back() == '\\')) {
                rootStr.pop_back();
            }
            normRoot = Utf8ToPath(rootStr);
            if (!normRoot.filename().empty()) {
                rootFolderPrefix = PathToUtf8(normRoot.filename());
                effectiveRootUtf8 = PathToUtf8(normRoot.parent_path());
            } else {
                effectiveRootUtf8 = PathToUtf8(normRoot);
            }
        } else {
            effectiveRootUtf8 = PathToUtf8(root);
        }

        for (const auto& dirEntry : std::filesystem::recursive_directory_iterator(root, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (ec) continue;

            if (dirEntry.is_regular_file(ec)) {
                std::filesystem::path rel = std::filesystem::relative(dirEntry.path(), root, ec);
                std::string relStr = PathToUtf8(rel);
                std::replace(relStr.begin(), relStr.end(), '\\', '/');
                if (!rootFolderPrefix.empty()) {
                    relStr = rootFolderPrefix + "/" + relStr;
                }

                if (IsExcluded(relStr, excludePatterns)) {
                    continue;
                }

                FileEntry fe;
                fe.relativePath = std::move(relStr);
                fe.sourceRoot = effectiveRootUtf8;
                fe.absoluteDiskPath = PathToUtf8(dirEntry.path());
                fe.fileSize = dirEntry.file_size(ec);

                auto ftime = dirEntry.last_write_time(ec);
                auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                    ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now()
                );
                fe.lastModifiedTime = std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();

                if (computeHashes) {
                    fe.sha256 = CryptoHash::ComputeFileSHA256(dirEntry.path());
                }

                entries.push_back(std::move(fe));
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
        if (it == parentMap.end() || it->second.isDeleted) {
            entry.isNew = true;
            entry.isModified = false;
            if (entry.sha256.empty()) {
                entry.sha256 = CryptoHash::ComputeFileSHA256(Utf8ToPath(entry.absoluteDiskPath));
            }
            outFilesToBackup.push_back(entry);
            outCompleteSnapshotFiles.push_back(entry);
        } else {
            const auto& pFile = it->second;
            bool modified = (entry.fileSize != pFile.fileSize) || (entry.lastModifiedTime != pFile.lastModifiedTime);

            if (modified) {
                if (entry.sha256.empty()) {
                    entry.sha256 = CryptoHash::ComputeFileSHA256(Utf8ToPath(entry.absoluteDiskPath));
                }
                if (entry.sha256 != pFile.sha256) {
                    entry.isModified = true;
                    entry.isNew = false;
                    outFilesToBackup.push_back(entry);
                    outCompleteSnapshotFiles.push_back(entry);
                    continue;
                }
            }

            // Unmodified file: reuse metadata and point to immediate owner backup
            FileEntry reused = pFile;
            reused.absoluteDiskPath = entry.absoluteDiskPath;
            reused.sourceRoot = entry.sourceRoot;
            reused.isModified = false;
            reused.isNew = false;
            if (reused.parentBackupId.empty()) {
                reused.parentBackupId = parentManifest.backupId;
            }
            outCompleteSnapshotFiles.push_back(reused);
        }
    }

    if (backupType == BackupType::Incremental || backupType == BackupType::Differential) {
        for (const auto& [relPath, pFile] : parentMap) {
            if (!pFile.isDeleted && seenInCurrent.find(relPath) == seenInCurrent.end()) {
                FileEntry deleted = pFile;
                deleted.isDeleted = true;
                outCompleteSnapshotFiles.push_back(deleted);
            }
        }
    }
}

std::filesystem::path Catalog::FindParentBackupArchive(
    const std::filesystem::path& destinationDirectory,
    const std::string& profileName,
    BackupType backupType,
    const std::string& password
) {
    if (backupType == BackupType::Full) return {};
    std::error_code ec;
    if (!std::filesystem::exists(destinationDirectory, ec) || !std::filesystem::is_directory(destinationDirectory, ec)) {
        return {};
    }

    struct Candidate {
        std::filesystem::path path;
        int64_t timestamp = 0;
        bool profileMatch = false;
        BackupType type = BackupType::Full;
    };
    std::vector<Candidate> candidates;

    for (const auto& entry : std::filesystem::directory_iterator(destinationDirectory, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string ext = PathToUtf8(entry.path().extension());
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext != ".pdi" && ext != ".zip" && ext != ".pvault" && ext != ".pdata" && ext != ".svault") continue;

        std::string mJson;
        if (!Compressor::ReadManifestFromArchive(entry.path(), mJson, password)) {
            if (!password.empty() || Compressor::ReadManifestFromArchive(entry.path(), mJson, "")) {
                // fallback attempted
            }
            if (mJson.empty()) continue;
        }
        BackupManifest m;
        if (!Catalog::FromJson(mJson, m)) continue;

        // Differential backups must chain from a Full baseline
        if (backupType == BackupType::Differential && m.backupType != BackupType::Full) continue;

        Candidate c;
        c.path = entry.path();
        c.timestamp = m.timestampEpoch;
        c.type = m.backupType;
        c.profileMatch = (!profileName.empty() && m.profileName == profileName);
        if (c.timestamp == 0) {
            auto ftime = entry.last_write_time(ec);
            auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now()
            );
            c.timestamp = std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();
        }
        candidates.push_back(std::move(c));
    }

    if (candidates.empty()) return {};

    // Prefer same-profile newest candidate; fall back to newest overall candidate
    std::sort(candidates.begin(), candidates.end(), [](const Candidate& a, const Candidate& b) {
        if (a.profileMatch != b.profileMatch) return a.profileMatch > b.profileMatch;
        return a.timestamp > b.timestamp;
    });

    return candidates.front().path;
}

std::string Catalog::GenerateBackupId() {
    auto now = std::chrono::system_clock::now();
    auto in_time_t = std::chrono::system_clock::to_time_t(now);
    std::tm bt{};
#ifdef _WIN32
    localtime_s(&bt, &in_time_t);
#else
    localtime_r(&in_time_t, &bt);
#endif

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
    std::tm bt{};
#ifdef _WIN32
    gmtime_s(&bt, &in_time_t);
#else
    gmtime_r(&in_time_t, &bt);
#endif

    std::ostringstream oss;
    oss << std::put_time(&bt, "%Y-%m-%dT%H:%M:%SZ");
    return oss.str();
}

void Catalog::CancelEstimate() {
    g_estimateCancelFlag.store(true, std::memory_order_relaxed);
}

Catalog::BackupEstimateReport Catalog::EstimateBackup(const BackupEstimateConfig& cfg) {
    g_estimateCancelFlag.store(false, std::memory_order_relaxed);
    auto t0 = std::chrono::steady_clock::now();

    BackupEstimateReport rep;
    const uint32_t hw = std::max<uint32_t>(1, std::thread::hardware_concurrency());
    const uint32_t activeThreads = cfg.threadPoolCores > 0
        ? static_cast<uint32_t>(cfg.threadPoolCores)
        : hw;
    rep.activeCpuThreads = activeThreads;

    if (cfg.sourcePaths.empty()) {
        rep.valid = true;
        return rep;
    }

    // Optional lightweight delta lookup using only metadata against parent manifest
    std::unordered_map<std::string, FileEntry> parentMap;
    bool haveParentDelta = false;
    if (cfg.backupType != BackupType::Full && !cfg.destinationDirectory.empty()) {
        std::filesystem::path parentPath = FindParentBackupArchive(
            cfg.destinationDirectory, cfg.profileName, cfg.backupType, cfg.password);
        if (!parentPath.empty()) {
            std::string mJson;
            if (Compressor::ReadManifestFromArchive(parentPath, mJson, cfg.password) ||
                (!cfg.password.empty() && Compressor::ReadManifestFromArchive(parentPath, mJson, ""))) {
                BackupManifest pm;
                if (FromJson(mJson, pm)) {
                    parentMap = pm.GetFileMap();
                    haveParentDelta = !parentMap.empty();
                }
            }
        }
    }

    struct SampleCandidate {
        std::wstring fullPath;
        uint64_t size = 0;
        DataTypeCategory cat = DataTypeCategory::GeneralGeneric;
    };
    std::vector<SampleCandidate> samplePool;
    samplePool.reserve(32);

    const bool multipleRoots = cfg.sourcePaths.size() > 1;
    std::vector<std::string> lowerExcludes = cfg.excludePatterns;

    auto considerFile = [&](const std::wstring& fullW, const std::string& relStr, uint64_t fSize, int64_t modTime) {
        if (IsExcluded(relStr, lowerExcludes)) return;
        rep.totalFiles++;
        rep.totalOriginalBytes += fSize;

        if (haveParentDelta) {
            auto it = parentMap.find(relStr);
            if (it != parentMap.end() && !it->second.isDeleted &&
                it->second.fileSize == fSize &&
                std::abs(it->second.lastModifiedTime - modTime) <= 2) {
                rep.unchangedSkippedFiles++;
                rep.unchangedSkippedBytes += fSize;
                return;
            }
        }

        rep.deltaFiles++;
        rep.deltaOriginalBytes += fSize;

        std::filesystem::path extPath = Utf8ToPath(relStr);
        DataTypeCategory cat = FormatFilter::CategorizeFile(extPath);
        switch (cat) {
            case DataTypeCategory::TextOrStructured: rep.textBytes += fSize; break;
            case DataTypeCategory::BinaryOrExec: rep.binaryBytes += fSize; break;
            case DataTypeCategory::AlreadyCompressed: rep.mediaBytes += fSize; break;
            default: rep.generalBytes += fSize; break;
        }

        if (cat != DataTypeCategory::AlreadyCompressed && fSize >= 1024 && samplePool.size() < 24) {
            samplePool.push_back({fullW, fSize, cat});
        } else if (cat != DataTypeCategory::AlreadyCompressed && fSize >= 1024 && (rep.deltaFiles % 97 == 0)) {
            samplePool[rep.deltaFiles % 24] = {fullW, fSize, cat};
        }
    };

#ifdef _WIN32
    auto filetimeToUnix = [](const FILETIME& ft) -> int64_t {
        ULARGE_INTEGER ull{};
        ull.LowPart = ft.dwLowDateTime;
        ull.HighPart = ft.dwHighDateTime;
        if (ull.QuadPart < 116444736000000000ULL) return 0;
        return static_cast<int64_t>((ull.QuadPart - 116444736000000000ULL) / 10000000ULL);
    };

    struct WalkDir {
        std::wstring fullDir;
        std::string relPrefix;
    };
    std::vector<WalkDir> stack;
    stack.reserve(256);

    for (const auto& root : cfg.sourcePaths) {
        if (g_estimateCancelFlag.load(std::memory_order_relaxed)) {
            rep.cancelled = true;
            return rep;
        }
        std::error_code ec;
        DWORD attrs = GetFileAttributesW(root.c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES) continue;

        if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
            WIN32_FILE_ATTRIBUTE_DATA fad{};
            uint64_t fSize = 0;
            int64_t mTime = 0;
            if (GetFileAttributesExW(root.c_str(), GetFileExInfoStandard, &fad)) {
                fSize = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
                mTime = filetimeToUnix(fad.ftLastWriteTime);
            }
            considerFile(root.wstring(), PathToUtf8(root.filename()), fSize, mTime);
            continue;
        }

        std::string rootPrefix;
        if (multipleRoots) {
            std::string rootStr = PathToUtf8(root);
            while (rootStr.size() > 3 && (rootStr.back() == '/' || rootStr.back() == '\\')) {
                rootStr.pop_back();
            }
            std::filesystem::path normRoot = Utf8ToPath(rootStr);
            if (!normRoot.filename().empty()) {
                rootPrefix = PathToUtf8(normRoot.filename());
            }
        }
        std::wstring cleanRoot = root.wstring();
        while (cleanRoot.size() > 3 && (cleanRoot.back() == L'/' || cleanRoot.back() == L'\\')) {
            cleanRoot.pop_back();
        }
        stack.push_back({cleanRoot, rootPrefix});
    }

    while (!stack.empty()) {
        if (g_estimateCancelFlag.load(std::memory_order_relaxed)) {
            rep.cancelled = true;
            return rep;
        }
        WalkDir cur = std::move(stack.back());
        stack.pop_back();

        std::wstring pattern = cur.fullDir;
        if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/') {
            pattern += L'\\';
        }
        pattern += L'*';

        WIN32_FIND_DATAW ffd{};
        HANDLE hFind = FindFirstFileExW(
            pattern.c_str(),
            FindExInfoBasic,
            &ffd,
            FindExSearchNameMatch,
            nullptr,
            FIND_FIRST_EX_LARGE_FETCH
        );
        if (hFind == INVALID_HANDLE_VALUE) continue;

        do {
            if (g_estimateCancelFlag.load(std::memory_order_relaxed)) {
                FindClose(hFind);
                rep.cancelled = true;
                return rep;
            }
            if (ffd.cFileName[0] == L'.' &&
                (ffd.cFileName[1] == L'\0' || (ffd.cFileName[1] == L'.' && ffd.cFileName[2] == L'\0'))) {
                continue;
            }
            std::string nameUtf8 = PathToUtf8(std::filesystem::path(ffd.cFileName));
            if (nameUtf8.empty() || nameUtf8 == "$RECYCLE.BIN" || nameUtf8 == "$Recycle.Bin" ||
                nameUtf8 == "System Volume Information" || nameUtf8 == "pagefile.sys" ||
                nameUtf8 == "hiberfil.sys" || nameUtf8 == "swapfile.sys") {
                continue;
            }

            std::string childRel = cur.relPrefix.empty() ? nameUtf8 : (cur.relPrefix + "/" + nameUtf8);
            std::wstring childFull = cur.fullDir;
            if (!childFull.empty() && childFull.back() != L'\\' && childFull.back() != L'/') childFull += L'\\';
            childFull += ffd.cFileName;

            if (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                // Skip NTFS junctions / symlink loops during fast scanning
                if (ffd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
                if (!IsExcluded(childRel, lowerExcludes)) {
                    rep.totalFolders++;
                    stack.push_back({std::move(childFull), std::move(childRel)});
                }
            } else {
                uint64_t fSize = (static_cast<uint64_t>(ffd.nFileSizeHigh) << 32) | ffd.nFileSizeLow;
                int64_t mTime = filetimeToUnix(ffd.ftLastWriteTime);
                considerFile(childFull, childRel, fSize, mTime);
            }
        } while (FindNextFileW(hFind, &ffd));

        FindClose(hFind);
    }
#else
    for (const auto& root : cfg.sourcePaths) {
        if (g_estimateCancelFlag.load(std::memory_order_relaxed)) {
            rep.cancelled = true;
            return rep;
        }
        std::error_code ec;
        if (!std::filesystem::exists(root, ec)) continue;
        if (std::filesystem::is_regular_file(root, ec)) {
            uint64_t fSize = std::filesystem::file_size(root, ec);
            auto ftime = std::filesystem::last_write_time(root, ec);
            auto sctp = std::chrono::time_point_cast<std::chrono::seconds>(
                std::chrono::system_clock::now() + (ftime - std::filesystem::file_time_type::clock::now()));
            considerFile(Platform::Utf8ToWide(root.string()), PathToUtf8(root.filename()), fSize, sctp.time_since_epoch().count());
            continue;
        }
        if (!std::filesystem::is_directory(root, ec)) continue;
        std::string rootPrefix = multipleRoots ? PathToUtf8(root.filename()) : "";
        std::filesystem::recursive_directory_iterator it(
            root, std::filesystem::directory_options::skip_permission_denied, ec), end;
        for (; it != end; it.increment(ec)) {
            if (ec) { ec.clear(); continue; }
            if (g_estimateCancelFlag.load(std::memory_order_relaxed)) {
                rep.cancelled = true;
                return rep;
            }
            const auto& entry = *it;
            if (entry.is_symlink(ec)) {
                if (entry.is_directory(ec)) it.disable_recursion_pending();
                continue;
            }
            std::filesystem::path relP = std::filesystem::relative(entry.path(), root, ec);
            if (ec) { ec.clear(); continue; }
            std::string relStr = rootPrefix.empty() ? PathToUtf8(relP) : (rootPrefix + "/" + PathToUtf8(relP));
            std::replace(relStr.begin(), relStr.end(), '\\', '/');
            if (entry.is_directory(ec)) {
                if (IsExcluded(relStr, lowerExcludes)) {
                    it.disable_recursion_pending();
                } else {
                    rep.totalFolders++;
                }
            } else if (entry.is_regular_file(ec)) {
                uint64_t fSize = entry.file_size(ec);
                auto ftime = entry.last_write_time(ec);
                auto sctp = std::chrono::time_point_cast<std::chrono::seconds>(
                    std::chrono::system_clock::now() + (ftime - std::filesystem::file_time_type::clock::now()));
                considerFile(Platform::Utf8ToWide(entry.path().string()), relStr, fSize, sctp.time_since_epoch().count());
            }
        }
    }
#endif

    // Micro-sampling & empirical CPU benchmark on actual dataset slices
    // Concatenates up to ~192 KiB sorted by category to measure cross-file solid compression ratio AND CPU speed
    std::vector<SampleCandidate> orderedSamples = samplePool;
    std::stable_sort(orderedSamples.begin(), orderedSamples.end(), [](const SampleCandidate& a, const SampleCandidate& b) {
        return static_cast<int>(a.cat) < static_cast<int>(b.cat);
    });

    std::vector<uint8_t> solidSampleBuf;
    solidSampleBuf.reserve(200 * 1024);
    uint64_t sampleRawTotal = 0;
    uint64_t sampleXpressTotal = 0;
    std::vector<uint8_t> chunkTmp(12288);
    std::vector<uint8_t> xpressTmp;

    double measuredXpressMBs = 0.0;
    for (const auto& sc : orderedSamples) {
        if (g_estimateCancelFlag.load(std::memory_order_relaxed)) {
            rep.cancelled = true;
            return rep;
        }
        if (solidSampleBuf.size() >= 196608) break;
#ifdef _WIN32
        HANDLE hF = CreateFileW(sc.fullPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hF == INVALID_HANDLE_VALUE) continue;
        DWORD maxSlice = static_cast<DWORD>(std::min<uint64_t>(sc.size, 12288ULL));
        DWORD remain = static_cast<DWORD>(196608 - solidSampleBuf.size());
        DWORD toRead = std::min(maxSlice, remain);
        DWORD got = 0;
        BOOL rOk = ReadFile(hF, chunkTmp.data(), toRead, &got, nullptr);
        CloseHandle(hF);
        if (!rOk || got < 128) continue;
#else
        std::ifstream f(Platform::WideToUtf8(sc.fullPath), std::ios::binary);
        if (!f.is_open()) continue;
        size_t maxSlice = static_cast<size_t>(std::min<uint64_t>(sc.size, 12288ULL));
        size_t remain = 196608 - solidSampleBuf.size();
        size_t toRead = std::min(maxSlice, remain);
        f.read(reinterpret_cast<char*>(chunkTmp.data()), static_cast<std::streamsize>(toRead));
        size_t got = static_cast<size_t>(f.gcount());
        if (got < 128) continue;
#endif

        solidSampleBuf.insert(solidSampleBuf.end(), chunkTmp.data(), chunkTmp.data() + got);
        sampleRawTotal += got;
        rep.sampleFilesTested++;
    }

    if (solidSampleBuf.size() >= 1024) {
        auto txA = std::chrono::steady_clock::now();
        if (Compressor::XpressHuffCompress(solidSampleBuf.data(), solidSampleBuf.size(), xpressTmp) && !xpressTmp.empty()) {
            sampleXpressTotal = std::min<uint64_t>(solidSampleBuf.size(), xpressTmp.size());
            double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - txA).count();
            if (sec > 0.0004 && solidSampleBuf.size() >= 32768) {
                measuredXpressMBs = std::clamp((static_cast<double>(solidSampleBuf.size()) / (1024.0 * 1024.0)) / sec, 30.0, 500.0);
            }
        }
    }

    double measuredDeflateRatio = 0.0;
    double measuredDeflateMBs = 0.0;
    double measuredLzmaFastRatio = 0.0;
    double measuredLzmaFastMBs = 0.0;
    double measuredLzmaDeepRatio = 0.0;
    double measuredLzmaDeepMBs = 0.0;

    if (solidSampleBuf.size() >= 8192 && !g_estimateCancelFlag.load(std::memory_order_relaxed)) {
        std::vector<uint8_t> compTmp;
        // 1. Calibrate Standard (DEFLATE)
        {
            auto ts = std::chrono::steady_clock::now();
            if (Compressor::DeflateBuffer(solidSampleBuf.data(), solidSampleBuf.size(), compTmp, CompressionLevel::Standard) && !compTmp.empty()) {
                double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - ts).count();
                measuredDeflateRatio = std::clamp(static_cast<double>(compTmp.size()) / static_cast<double>(solidSampleBuf.size()), 0.05, 1.0);
                if (dt > 0.001 && solidSampleBuf.size() >= 32768) {
                    measuredDeflateMBs = std::clamp((static_cast<double>(solidSampleBuf.size()) / (1024.0 * 1024.0)) / dt, 10.0, 220.0);
                }
            }
        }
        // 2. Calibrate Maximum (LZMA2 FastMax) on up to 128 KiB solid slice
        size_t lzFastLen = std::min<size_t>(solidSampleBuf.size(), 131072);
        {
            auto ts = std::chrono::steady_clock::now();
            if (LzmaEngine::CompressV5(solidSampleBuf.data(), lzFastLen, compTmp, LzmaPreset::FastMax, 2 * 1024 * 1024, nullptr, nullptr, &g_estimateCancelFlag) && !compTmp.empty()) {
                double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - ts).count();
                measuredLzmaFastRatio = std::clamp(static_cast<double>(compTmp.size()) / static_cast<double>(lzFastLen), 0.04, 1.0);
                if (dt > 0.002 && lzFastLen >= 32768) {
                    measuredLzmaFastMBs = std::clamp((static_cast<double>(lzFastLen) / (1024.0 * 1024.0)) / dt, 2.5, 80.0);
                }
            }
        }
        if (g_estimateCancelFlag.load(std::memory_order_relaxed)) {
            rep.cancelled = true;
            return rep;
        }
        // 3. Calibrate Ultra Max (LZMA2 UltraExtreme) on up to 96 KiB solid slice (~15-30ms)
        size_t lzDeepLen = std::min<size_t>(solidSampleBuf.size(), 98304);
        {
            auto ts = std::chrono::steady_clock::now();
            if (LzmaEngine::CompressV5(solidSampleBuf.data(), lzDeepLen, compTmp, LzmaPreset::UltraExtreme, 2 * 1024 * 1024, nullptr, nullptr, &g_estimateCancelFlag) && !compTmp.empty()) {
                double dt = std::chrono::duration<double>(std::chrono::steady_clock::now() - ts).count();
                measuredLzmaDeepRatio = std::clamp(static_cast<double>(compTmp.size()) / static_cast<double>(lzDeepLen), 0.03, 1.0);
                if (dt > 0.003 && lzDeepLen >= 24576) {
                    measuredLzmaDeepMBs = std::clamp((static_cast<double>(lzDeepLen) / (1024.0 * 1024.0)) / dt, 1.2, 40.0);
                }
            }
        }
    }
    if (g_estimateCancelFlag.load(std::memory_order_relaxed)) {
        rep.cancelled = true;
        return rep;
    }

    double empiricFastRatio = (sampleRawTotal > 0 && sampleXpressTotal > 0)
        ? std::clamp(static_cast<double>(sampleXpressTotal) / static_cast<double>(sampleRawTotal), 0.06, 1.0)
        : 0.54;
    rep.measuredSampleRatio = empiricFastRatio;

    // Destination disk free space query
    if (!cfg.destinationDirectory.empty()) {
        std::filesystem::path rootProbe = cfg.destinationDirectory;
        std::error_code ec;
        while (!rootProbe.empty() && !std::filesystem::exists(rootProbe, ec)) {
            auto p = rootProbe.parent_path();
            if (p == rootProbe) break;
            rootProbe = p;
        }
        if (!rootProbe.empty()) {
#ifdef _WIN32
            ULARGE_INTEGER freeBytes{};
            if (GetDiskFreeSpaceExW(rootProbe.c_str(), &freeBytes, nullptr, nullptr)) {
                rep.destFreeBytes = freeBytes.QuadPart;
                rep.destSpaceKnown = true;
            }
#else
            struct statvfs vfs{};
            if (::statvfs(rootProbe.c_str(), &vfs) == 0) {
                rep.destFreeBytes = static_cast<uint64_t>(vfs.f_bavail) * static_cast<uint64_t>(vfs.f_frsize);
                rep.destSpaceKnown = true;
            }
#endif
        }
    }

    // Build 5-tier model aligned with empirical CPU speed + solid-block LZMA2 gain + FastCDC dedup
    struct TierDef {
        int level;
        const char* name;
        const char* codec;
        uint32_t maxWorkers;
        double textFactor;
        double binFactor;
        double genFactor;
        double fallbackSingleMBs;
        double multiCoreEff;
        double solidGainVsMiniSample; // 4-8 MiB block finds longer matches than 96-192 KiB probe
        double restoreMBsPerWorker;
        uint32_t ramPerWorkerMb;
        uint32_t baseRamMb;
    };
    static const TierDef kTiers[5] = {
        {0, "Store",     "RAW + FastCDC",  4, 1.00, 1.00, 1.00, 290.0, 0.55, 1.00, 480.0,  4, 14},
        {1, "Fast",      "XPRESS-HUFF",    8, 0.38, 0.62, 0.66, 130.0, 0.72, 0.96, 380.0,  3, 16},
        {2, "Standard",  "DEFLATE + BCJ",  6, 0.27, 0.50, 0.56,  48.0, 0.70, 0.90, 240.0,  5, 18},
        {3, "Maximum",   "LZMA2-V5 Fast",  6, 0.19, 0.36, 0.44,  11.5, 0.65, 0.84, 105.0, 18, 22},
        {4, "Ultra Max", "LZMA2-V5 Deep",  4, 0.14, 0.28, 0.36,   3.9, 0.60, 0.76,  85.0, 34, 24},
    };

    const uint64_t compPayloadBytes = rep.textBytes + rep.binaryBytes + rep.generalBytes;
    const double effDedup = (rep.deltaOriginalBytes > 10ULL * 1024ULL * 1024ULL) ? 0.91 : 0.96;
    const double encSizeMult = cfg.enableEncryption ? 1.002 : 1.0;
    const double encSpeedMult = cfg.enableEncryption ? 0.91 : 1.0;
    const double fixedMetaBytes = static_cast<double>(sizeof(PDIHeader) + sizeof(PDIHeaderV5Ext)) +
                                  static_cast<double>(rep.totalFiles) * 96.0 + 1024.0;

    rep.levels.reserve(5);
    uint64_t prevMaxCompressed = UINT64_MAX;
    for (const auto& t : kTiers) {
        LevelEstimateInfo info;
        info.level = t.level;
        info.name = t.name;
        info.codecName = t.codec;

        uint32_t workers = std::min<uint32_t>(activeThreads, t.maxWorkers);
        if (rep.deltaOriginalBytes <= 4ULL * 1024ULL * 1024ULL) workers = 1;
        else if (rep.deltaOriginalBytes <= 16ULL * 1024ULL * 1024ULL) workers = std::min<uint32_t>(workers, 2);

        info.estimatedRamMb = t.baseRamMb + workers * t.ramPerWorkerMb;

        double estCompData = 0.0;
        if (t.level == 0) {
            estCompData = static_cast<double>(rep.deltaOriginalBytes) * effDedup;
        } else {
            // Select empirical ratio directly measured on user's dataset for each codec family
            double solidRatio = empiricFastRatio;
            if (t.level == 2 && measuredDeflateRatio > 0.0) solidRatio = measuredDeflateRatio;
            else if (t.level == 3 && measuredLzmaFastRatio > 0.0) solidRatio = measuredLzmaFastRatio;
            else if (t.level == 4 && measuredLzmaDeepRatio > 0.0) solidRatio = measuredLzmaDeepRatio;
            else if (t.level == 2) solidRatio = empiricFastRatio * 0.85;
            else if (t.level == 3) solidRatio = empiricFastRatio * 0.65;
            else if (t.level == 4) solidRatio = empiricFastRatio * 0.54;

            solidRatio = std::clamp(solidRatio * t.solidGainVsMiniSample, 0.04, 0.98);

            // Weight heavily toward actual measured solid compression on user's sample when samples were read
            double empWeightText = (rep.sampleFilesTested > 0) ? 0.80 : 0.0;
            double empWeightGen  = (rep.sampleFilesTested > 0) ? 0.78 : 0.0;
            double empWeightBin  = (rep.sampleFilesTested > 0) ? 0.70 : 0.0;

            double textRatio = empWeightText * solidRatio + (1.0 - empWeightText) * t.textFactor;
            double binRatio  = empWeightBin  * solidRatio + (1.0 - empWeightBin)  * t.binFactor;
            double genRatio  = empWeightGen  * solidRatio + (1.0 - empWeightGen)  * t.genFactor;

            double textComp = static_cast<double>(rep.textBytes) * std::min(0.98, textRatio);
            double binComp  = static_cast<double>(rep.binaryBytes) * std::min(0.98, binRatio);
            double genComp  = static_cast<double>(rep.generalBytes) * std::min(0.98, genRatio);
            double mediaComp = static_cast<double>(rep.mediaBytes) * 0.996;

            estCompData = (textComp + binComp + genComp + mediaComp) * effDedup;
        }

        uint64_t estTotal = rep.deltaOriginalBytes == 0
            ? 0
            : static_cast<uint64_t>(std::max(1.0, (estCompData + fixedMetaBytes) * encSizeMult));

        if (rep.deltaOriginalBytes > 0 && t.level > 0 && estTotal > rep.deltaOriginalBytes + 2048ULL) {
            estTotal = rep.deltaOriginalBytes + static_cast<uint64_t>(fixedMetaBytes);
        }
        // Guarantee monotonic compression order across tiers 0..4
        if (t.level > 0 && prevMaxCompressed < UINT64_MAX && estTotal > prevMaxCompressed) {
            estTotal = prevMaxCompressed;
        }
        prevMaxCompressed = estTotal;

        double spread = (t.level == 0) ? 0.02 : (rep.sampleFilesTested > 0 ? 0.07 : 0.14);
        info.estimatedCompressedBytes = estTotal;
        info.minCompressedBytes = static_cast<uint64_t>(std::max(0.0, static_cast<double>(estTotal) * (1.0 - spread)));
        info.maxCompressedBytes = static_cast<uint64_t>(static_cast<double>(estTotal) * (1.0 + spread));
        info.savedBytes = (rep.totalOriginalBytes > estTotal) ? (rep.totalOriginalBytes - estTotal) : 0;
        info.savedPercent = (rep.totalOriginalBytes > 0)
            ? std::max(0.0, (100.0 * static_cast<double>(info.savedBytes)) / static_cast<double>(rep.totalOriginalBytes))
            : 0.0;

        // Empirical single-core speed blended cleanly with sustained pipeline overhead (FastCDC + SHA-256 + BCJ + disk write)
        double singleMBs = t.fallbackSingleMBs;
        if (t.level == 1 && measuredXpressMBs > 0.0) singleMBs = 0.65 * measuredXpressMBs + 0.35 * t.fallbackSingleMBs;
        else if (t.level == 2 && measuredDeflateMBs > 0.0) singleMBs = 0.65 * measuredDeflateMBs + 0.35 * t.fallbackSingleMBs;
        else if (t.level == 3 && measuredLzmaFastMBs > 0.0) singleMBs = 0.70 * measuredLzmaFastMBs + 0.30 * t.fallbackSingleMBs;
        else if (t.level == 4 && measuredLzmaDeepMBs > 0.0) singleMBs = 0.72 * measuredLzmaDeepMBs + 0.28 * t.fallbackSingleMBs;

        double multiCoreGain = (workers <= 1) ? 1.0 : (1.0 + (static_cast<double>(workers) - 1.0) * t.multiCoreEff);
        const double pipelineFactor = (t.level >= 3) ? 0.84 : (t.level == 0 ? 0.90 : 0.86);
        double compMBs = std::min(750.0, singleMBs * multiCoreGain * pipelineFactor * encSpeedMult);
        double mediaMBs = 480.0 * encSpeedMult;
        double restoreMBs = std::min(850.0, t.restoreMBsPerWorker * std::min<double>(workers, 4.0) * encSpeedMult);

        double secComp = (static_cast<double>(compPayloadBytes) / (1024.0 * 1024.0)) / std::max(0.5, compMBs);
        double secMedia = (static_cast<double>(rep.mediaBytes) / (1024.0 * 1024.0)) / std::max(1.0, mediaMBs);
        double fileOpenOverheadSec = static_cast<double>(rep.deltaFiles) * 0.00022;
        double estSec = (rep.deltaFiles == 0) ? 0.0 : std::max(0.1, secComp + secMedia + fileOpenOverheadSec);
        if (t.level > 0 && !rep.levels.empty() && estSec < rep.levels.back().estimatedBackupSec) {
            estSec = rep.levels.back().estimatedBackupSec;
        }
        info.estimatedBackupSec = estSec;
        info.estimatedRestoreSec = (rep.deltaFiles == 0) ? 0.0 : std::max(0.1,
            ((static_cast<double>(rep.totalOriginalBytes) / (1024.0 * 1024.0)) / std::max(1.0, restoreMBs)) + fileOpenOverheadSec);
        info.estimatedThroughputMBs = (info.estimatedBackupSec > 0.0 && rep.deltaOriginalBytes > 0)
            ? std::max(0.5, (static_cast<double>(rep.deltaOriginalBytes) / (1024.0 * 1024.0)) / info.estimatedBackupSec)
            : compMBs;

        rep.levels.push_back(std::move(info));
    }

    auto t1 = std::chrono::steady_clock::now();
    rep.scanElapsedMs = static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count());
    rep.valid = true;
    return rep;
}

} // namespace PreserveData
