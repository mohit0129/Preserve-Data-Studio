#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <filesystem>
#include <cstdint>
#include "Compressor.hpp"

namespace PreserveData {

// UTF-8 <-> std::filesystem::path helpers for Windows Unicode paths
std::string PathToUtf8(const std::filesystem::path& p);
std::filesystem::path Utf8ToPath(const std::string& utf8);

enum class BackupType {
    Full = 0,
    Incremental = 1,
    Differential = 2
};

inline const char* BackupTypeToString(BackupType type) {
    switch (type) {
        case BackupType::Full: return "Full";
        case BackupType::Incremental: return "Incremental";
        case BackupType::Differential: return "Differential";
        default: return "Full";
    }
}

inline BackupType StringToBackupType(const std::string& str) {
    if (str == "Incremental") return BackupType::Incremental;
    if (str == "Differential") return BackupType::Differential;
    return BackupType::Full;
}

struct FileEntry {
    std::string relativePath;      // Relative path inside backup / source root (UTF-8)
    std::string sourceRoot;        // Absolute root folder it came from (UTF-8)
    std::string absoluteDiskPath;  // Live path on disk during scanning (UTF-8, not saved in archive)
    uint64_t fileSize = 0;         // Uncompressed bytes
    uint64_t compressedSize = 0;   // Compressed bytes
    uint64_t streamOffset = 0;     // Byte/extent index inside image container
    uint64_t streamSize = 0;       // Byte length inside stream
    std::string sha256;            // SHA-256 hex string
    int64_t lastModifiedTime = 0;  // Unix timestamp (seconds)
    uint32_t attributes = 0;       // Windows file attributes
    bool isModified = false;       // Modified since parent backup
    bool isNew = false;            // Brand new file
    bool isDeleted = false;        // Deleted in incremental snapshot
    std::string parentBackupId;    // If reused from an earlier backup
};

struct BackupManifest {
    std::string backupId;
    std::string profileName;
    BackupType backupType = BackupType::Full;
    std::string parentBackupId;
    std::string parentArchivePath; // Stored archive path of parent baseline for incremental/differential chaining
    std::string timestampIso;
    int64_t timestampEpoch = 0;
    std::vector<std::string> sourceRoots;
    std::string destinationArchive;
    CompressionLevel compressionLevel = CompressionLevel::Standard;
    bool isEncrypted = false;
    uint64_t totalOriginalBytes = 0;
    uint64_t totalCompressedBytes = 0;
    uint64_t durationMs = 0;
    std::vector<FileEntry> files;

    std::unordered_map<std::string, FileEntry> GetFileMap() const {
        std::unordered_map<std::string, FileEntry> map;
        map.reserve(files.size() * 2 + 1);
        for (const auto& f : files) {
            map[f.relativePath] = f;
        }
        return map;
    }
};

class Catalog {
public:
    static std::string ToJson(const BackupManifest& manifest);
    static bool FromJson(const std::string& jsonStr, BackupManifest& outManifest);

    static std::vector<FileEntry> ScanSourceRoots(
        const std::vector<std::filesystem::path>& sourceRoots,
        const std::vector<std::string>& excludePatterns,
        bool computeHashes = false
    );

    static void ComputeDelta(
        const std::vector<FileEntry>& currentScan,
        const BackupManifest& parentManifest,
        BackupType backupType,
        std::vector<FileEntry>& outFilesToBackup,
        std::vector<FileEntry>& outCompleteSnapshotFiles
    );

    // Finds the matching parent archive (latest Full for Differential; latest snapshot for Incremental)
    static std::filesystem::path FindParentBackupArchive(
        const std::filesystem::path& destinationDirectory,
        const std::string& profileName,
        BackupType backupType,
        const std::string& password = ""
    );

    struct LevelEstimateInfo {
        int level = 0;
        std::string name;
        std::string codecName;
        uint64_t estimatedCompressedBytes = 0;
        uint64_t minCompressedBytes = 0;
        uint64_t maxCompressedBytes = 0;
        uint64_t savedBytes = 0;
        double savedPercent = 0.0;
        double estimatedBackupSec = 0.0;
        double estimatedRestoreSec = 0.0;
        double estimatedThroughputMBs = 0.0;
        uint32_t estimatedRamMb = 0;
    };

    struct BackupEstimateConfig {
        std::vector<std::filesystem::path> sourcePaths;
        std::filesystem::path destinationDirectory;
        std::string profileName;
        BackupType backupType = BackupType::Full;
        int selectedCompressionLevel = 4;
        std::vector<std::string> excludePatterns;
        bool enableEncryption = false;
        int threadPoolCores = 0;
        std::string password;
    };

    struct BackupEstimateReport {
        bool valid = false;
        bool cancelled = false;
        size_t totalFiles = 0;
        size_t totalFolders = 0;
        uint64_t totalOriginalBytes = 0;
        size_t deltaFiles = 0;
        uint64_t deltaOriginalBytes = 0;
        size_t unchangedSkippedFiles = 0;
        uint64_t unchangedSkippedBytes = 0;
        uint64_t textBytes = 0;
        uint64_t binaryBytes = 0;
        uint64_t generalBytes = 0;
        uint64_t mediaBytes = 0;
        double measuredSampleRatio = 1.0;
        size_t sampleFilesTested = 0;
        uint32_t activeCpuThreads = 1;
        uint64_t destFreeBytes = 0;
        bool destSpaceKnown = false;
        uint64_t scanElapsedMs = 0;
        std::vector<LevelEstimateInfo> levels;
    };

    static BackupEstimateReport EstimateBackup(const BackupEstimateConfig& cfg);
    static void CancelEstimate();

    static std::string GenerateBackupId();
    static std::string GetCurrentTimestampIso();
};

} // namespace PreserveData
