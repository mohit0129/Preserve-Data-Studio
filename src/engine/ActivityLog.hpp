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

class ActivityLog {
public:
    static void Initialize();
    static void AddEvent(const LogEvent& event);
    static std::vector<LogEvent> GetEvents();
    static void Clear();
    static void Save();
    static void Load();

private:
    static std::vector<LogEvent> s_events;
    static std::mutex s_mutex;
    static std::string s_storagePath;
};

} // namespace PreserveData
