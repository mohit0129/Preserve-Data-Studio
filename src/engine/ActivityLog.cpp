#include "ActivityLog.hpp"
#include "../../third_party/json/json.hpp"
#include <fstream>
#include <filesystem>
#include <shlobj.h>
#include <windows.h>

using json = nlohmann::json;

namespace PreserveData {

std::vector<LogEvent> ActivityLog::s_events;
std::mutex ActivityLog::s_mutex;
std::string ActivityLog::s_storagePath;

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
    s_storagePath = (GetAppDataDirectory() / "history.json").string();
    Load();
}

void ActivityLog::AddEvent(const LogEvent& event) {
    std::lock_guard<std::mutex> lock(s_mutex);
    s_events.insert(s_events.begin(), event); // Most recent first
    if (s_events.size() > 500) {
        s_events.resize(500);
    }
    Save();
}

std::vector<LogEvent> ActivityLog::GetEvents() {
    std::lock_guard<std::mutex> lock(s_mutex);
    return s_events;
}

void ActivityLog::Clear() {
    std::lock_guard<std::mutex> lock(s_mutex);
    s_events.clear();
    Save();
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
        std::ofstream out(s_storagePath);
        out << j.dump(2);
    } catch (...) {}
}

void ActivityLog::Load() {
    if (s_storagePath.empty() || !std::filesystem::exists(s_storagePath)) return;
    try {
        std::ifstream in(s_storagePath);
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

} // namespace PreserveData
