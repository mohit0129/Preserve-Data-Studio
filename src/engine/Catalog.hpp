#pragma once

#include <string>
#include <vector>
#include <unordered_map>
#include <filesystem>
#include <cstdint>
#include "Compressor.hpp"

namespace PreserveData {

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
    std::string relativePath;      // Relative path inside backup / source root
    std::string sourceRoot;        // Absolute root folder it came from
    std::string absoluteDiskPath;  // Live path on disk during scanning (not saved in zip)
    uint64_t fileSize = 0;         // Uncompressed bytes
    uint64_t compressedSize = 0;   // Compressed bytes
    uint64_t streamOffset = 0;     // Byte offset inside solid image container
    uint64_t streamSize = 0;       // Byte length inside solid stream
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

    // Fast lookup map
    std::unordered_map<std::string, FileEntry> GetFileMap() const {
        std::unordered_map<std::string, FileEntry> map;
        for (const auto& f : files) {
            map[f.relativePath] = f;
        }
        return map;
    }
};

class Catalog {
public:
    // Serializes a BackupManifest struct to a clean JSON string
    static std::string ToJson(const BackupManifest& manifest);

    // Parses a JSON string into a BackupManifest struct
    static bool FromJson(const std::string& jsonStr, BackupManifest& outManifest);

    // Scans the source directory trees on disk and computes file stats
    static std::vector<FileEntry> ScanSourceRoots(
        const std::vector<std::filesystem::path>& sourceRoots,
        const std::vector<std::string>& excludePatterns,
        bool computeHashes = false
    );

    // Computes delta changes between current live scan and a parent manifest
    // Returns: items that need to be packaged, and constructs the new manifest file list
    static void ComputeDelta(
        const std::vector<FileEntry>& currentScan,
        const BackupManifest& parentManifest,
        BackupType backupType,
        std::vector<FileEntry>& outFilesToBackup,
        std::vector<FileEntry>& outCompleteSnapshotFiles
    );

    // Generates a unique backup ID string (e.g. "SV_20260827_183045_F8A9")
    static std::string GenerateBackupId();

    // Gets current ISO 8601 timestamp
    static std::string GetCurrentTimestampIso();
};

} // namespace PreserveData
