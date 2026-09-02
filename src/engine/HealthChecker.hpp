#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <cstdint>

namespace PreserveData {

struct FileHealthRecord {
    std::string relativePath;
    uint64_t sizeBytes = 0;
    uint64_t compressedBytes = 0;
    std::string manifestSha256;
    std::string computedSha256;
    bool isCrcValid = false;
    bool isShaValid = false;
    bool isHealthy = false;
    std::string statusText;
};

struct ArchiveHealthReport {
    bool archiveFound = false;
    bool headerValid = false;
    bool manifestFound = false;
    std::string backupId;
    std::string timestampIso;
    size_t totalEntries = 0;
    size_t healthyEntries = 0;
    size_t corruptedEntries = 0;
    uint64_t totalBytes = 0;
    bool overallArchiveHealthy = false;
    std::vector<FileHealthRecord> records;
    std::string summaryMessage;
};

class HealthChecker {
public:
    static ArchiveHealthReport VerifyArchive(const std::filesystem::path& archivePath, const std::string& password = "");
};

} // namespace PreserveData
