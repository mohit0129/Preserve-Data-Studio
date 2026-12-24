#include "ActivityLog.hpp"
#include "AtomicFile.hpp"
#include "Catalog.hpp"
#include "../../third_party/json/json.hpp"
#include <fstream>
#include <filesystem>
#include <shlobj.h>
#include <windows.h>

using json = nlohmann::json;

namespace PreserveData {

std::vector<LogEvent> ActivityLog::s_events;
BackupSummaryStats ActivityLog::s_stats;
std::mutex ActivityLog::s_mutex;
std::string ActivityLog::s_storagePath;
std::string ActivityLog::s_statsPath;

static std::filesystem::path GetAppDataDirectory() {
    wchar_t path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, path))) {
        std::filesystem::path p = path;
        p = p / "PreserveDataStudio";
        std::filesystem::create_directories(p);
        return p;
    }
    std::filesystem::path fallback = "PreserveData_data";
    std::filesystem::create_directories(fallback);
    return fallback;
}

void ActivityLog::Initialize() {
    std::lock_guard<std::mutex> lock(s_mutex);
    auto appDir = GetAppDataDirectory();
    s_storagePath = (appDir / "history.json").string();
    s_statsPath = (appDir / "backup_stats.json").string();
    Load();
    LoadStats();
}

void ActivityLog::AddEvent(const LogEvent& event) {
    std::lock_guard<std::mutex> lock(s_mutex);
    s_events.insert(s_events.begin(), event); // Most recent first
    if (s_events.size() > 500) {
        s_events.resize(500);
    }
    if (event.isSuccess && event.operationType.find("Backup") != std::string::npos) {
        s_stats.totalBackups++;
        s_stats.totalProtectedBytes += event.originalBytes;
        if (!event.timestampIso.empty()) {
            s_stats.lastBackupIso = event.timestampIso;
        }
        SaveStats();
    }
    Save();
}

std::vector<LogEvent> ActivityLog::GetEvents() {
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_events;
}

BackupSummaryStats ActivityLog::GetBackupStats() {
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_stats;
}

void ActivityLog::Clear() {
    std::lock_guard<std::mutex> lock(s_mutex);
    s_events.clear();
    Save();
    // Intentionally keep s_stats / backup_stats.json intact so Dashboard KPIs
    // (Data Protected, Snapshots, Last Backup Run) are preserved when history is cleared.
}

void ActivityLog::Save() {
    if (s_storagePath.empty()) return;
    try {
        json j = json::array();
        for (const auto& ev : s_events) {
            json item;
            item["timestampIso"] = ev.timestampIso;
            item["operationType"] = ev.operationType;
            item["profileName"] = ev.profileName;
            item["archivePath"] = ev.archivePath;
            item["totalFiles"] = ev.totalFiles;
            item["originalBytes"] = ev.originalBytes;
            item["compressedBytes"] = ev.compressedBytes;
            item["durationMs"] = ev.durationMs;
            item["isSuccess"] = ev.isSuccess;
            item["details"] = ev.details;
            j.push_back(item);
        }
        WriteFileAtomic(Utf8ToPath(s_storagePath), j.dump(2));
    } catch (...) {}
}

void ActivityLog::Load() {
    if (s_storagePath.empty() || !std::filesystem::exists(Utf8ToPath(s_storagePath))) return;
    try {
        std::ifstream in(Utf8ToPath(s_storagePath));
        if (!in.is_open()) return;
        json j = json::parse(in);
        s_events.clear();
        for (const auto& item : j) {
            LogEvent ev;
            ev.timestampIso = item.value("timestampIso", "");
            ev.operationType = item.value("operationType", "");
            ev.profileName = item.value("profileName", "");
            ev.archivePath = item.value("archivePath", "");
            ev.totalFiles = item.value("totalFiles", 0ULL);
            ev.originalBytes = item.value("originalBytes", 0ULL);
            ev.compressedBytes = item.value("compressedBytes", 0ULL);
            ev.durationMs = item.value("durationMs", 0ULL);
            ev.isSuccess = item.value("isSuccess", true);
            ev.details = item.value("details", "");
            s_events.push_back(ev);
        }
    } catch (...) {}
}

void ActivityLog::SaveStats() {
    if (s_statsPath.empty()) return;
    try {
        json j;
        j["totalProtectedBytes"] = s_stats.totalProtectedBytes;
        j["totalBackups"] = s_stats.totalBackups;
        j["lastBackupIso"] = s_stats.lastBackupIso;
        WriteFileAtomic(Utf8ToPath(s_statsPath), j.dump(2));
    } catch (...) {}
}

void ActivityLog::LoadStats() {
    if (s_statsPath.empty()) return;
    const auto statsFsPath = Utf8ToPath(s_statsPath);
    if (std::filesystem::exists(statsFsPath)) {
        try {
            std::ifstream in(statsFsPath);
            if (!in.is_open()) return;
            json j = json::parse(in);
            s_stats.totalProtectedBytes = j.value("totalProtectedBytes", 0ULL);
            s_stats.totalBackups = j.value("totalBackups", 0ULL);
            s_stats.lastBackupIso = j.value("lastBackupIso", std::string("Never"));
            return;
        } catch (...) {}
    }
    // Seed stats once from any existing history events when upgrading
    s_stats = BackupSummaryStats{};
    for (const auto& ev : s_events) {
        if (ev.isSuccess && ev.operationType.find("Backup") != std::string::npos) {
            s_stats.totalBackups++;
            s_stats.totalProtectedBytes += ev.originalBytes;
            if (s_stats.lastBackupIso == "Never" && !ev.timestampIso.empty()) {
                s_stats.lastBackupIso = ev.timestampIso;
            }
        }
    }
    if (s_stats.totalBackups > 0) {
        SaveStats();
    }
}

} // namespace PreserveData
