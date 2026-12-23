#pragma once

#include <string>
#include <vector>
#include <mutex>
#include <cstdint>

namespace PreserveData {

struct LogEvent {
    std::string timestampIso;
    std::string operationType; // "Backup (Full)", "Backup (Incremental)", "Restore", "Health Check"
    std::string profileName;
    std::string archivePath;
    size_t totalFiles = 0;
    uint64_t originalBytes = 0;
    uint64_t compressedBytes = 0;
    uint64_t durationMs = 0;
    bool isSuccess = true;
    std::string details;
};

struct BackupSummaryStats {
    uint64_t totalProtectedBytes = 0;
    uint64_t totalBackups = 0;
    std::string lastBackupIso = "Never";
};

class ActivityLog {
public:
    static void Initialize();
    static void AddEvent(const LogEvent& event);
    static std::vector<LogEvent> GetEvents();
    static BackupSummaryStats GetBackupStats();
    static void Clear();
    static void Save();
    static void Load();
    static void SaveStats();
    static void LoadStats();

private:
    static std::vector<LogEvent> s_events;
    static BackupSummaryStats s_stats;
    static std::mutex s_mutex;
    static std::string s_storagePath;
    static std::string s_statsPath;
};

} // namespace PreserveData
