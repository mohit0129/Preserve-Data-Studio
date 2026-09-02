#include "TaskScheduler.hpp"
#include "../../third_party/json/json.hpp"
#include <fstream>
#include <chrono>
#include <algorithm>
#include <shlobj.h>
#include <windows.h>

using json = nlohmann::json;

namespace PreserveData {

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

TaskScheduler::TaskScheduler() = default;

TaskScheduler::~TaskScheduler() {
    Shutdown();
}

void TaskScheduler::Initialize(BackupEngine* backupEngine) {
    m_backupEngine = backupEngine;
    m_storagePath = (GetAppDataDirectory() / "profiles.json").string();
    Load();

    m_running = true;
    m_schedulerThread = std::thread(&TaskScheduler::SchedulerLoop, this);
}

void TaskScheduler::Shutdown() {
    m_running = false;
    if (m_schedulerThread.joinable()) {
        m_schedulerThread.join();
    }
}

void TaskScheduler::AddOrUpdateProfile(const BackupProfile& profile) {
    std::lock_guard<std::mutex> lock(m_mutex);
    bool found = false;
    for (auto& p : m_profiles) {
        if (p.id == profile.id) {
            p = profile;
            found = true;
            break;
        }
    }
    if (!found) {
        m_profiles.push_back(profile);
    }
    Save();
}

void TaskScheduler::DeleteProfile(const std::string& profileId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_profiles.erase(
        std::remove_if(m_profiles.begin(), m_profiles.end(), [&](const BackupProfile& p) { return p.id == profileId; }),
        m_profiles.end()
    );
    Save();
}

std::vector<BackupProfile> TaskScheduler::GetProfiles() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_profiles;
}

bool TaskScheduler::GetProfile(const std::string& profileId, BackupProfile& outProfile) {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& p : m_profiles) {
        if (p.id == profileId) {
            outProfile = p;
            return true;
        }
    }
    return false;
}

bool TaskScheduler::RunProfile(const std::string& profileId, std::function<void(bool, const std::string&)> onComplete) {
    if (!m_backupEngine || m_backupEngine->IsBusy()) {
        return false;
    }

    BackupProfile prof;
    if (!GetProfile(profileId, prof)) {
        return false;
    }

    BackupConfig cfg;
    cfg.profileName = prof.name;
    for (const auto& sp : prof.sourcePaths) {
        cfg.sourcePaths.push_back(std::filesystem::path(sp));
    }
    cfg.destinationDirectory = std::filesystem::path(prof.destinationDirectory);
    cfg.backupType = prof.backupType;
    cfg.compressionLevel = prof.compressionLevel;
    cfg.excludePatterns = prof.excludePatterns;
    cfg.enableEncryption = prof.enableEncryption;
    cfg.encryptionPassword = prof.encryptionPassword;

    // Locate latest parent backup if incremental/differential
    if (prof.backupType != BackupType::Full) {
        std::error_code ec;
        std::filesystem::path latestArchive;
        int64_t latestTime = 0;

        if (std::filesystem::exists(cfg.destinationDirectory, ec)) {
            for (const auto& entry : std::filesystem::directory_iterator(cfg.destinationDirectory, ec)) {
                if (entry.is_regular_file(ec)) {
                    std::string ext = entry.path().extension().string();
                    if (ext == ".pdi" || ext == ".pvault" || ext == ".zip" || ext == ".pdata" || ext == ".svault") {
                        auto ftime = entry.last_write_time(ec);
                        auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                            ftime - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now()
                        );
                        int64_t t = std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();
                        if (t > latestTime) {
                            latestTime = t;
                            latestArchive = entry.path();
                        }
                    }
                }
            }
        }
        cfg.parentBackupArchivePath = latestArchive;
    }

    auto wrappedComplete = [this, profileId, onComplete](bool success, const std::string& msg) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (auto& p : m_profiles) {
                if (p.id == profileId) {
                    p.lastRunEpoch = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
                    p.lastRunStatus = success ? "Success: " + msg : "Failed: " + msg;
                    break;
                }
            }
            Save();
        }
        if (onComplete) onComplete(success, msg);
    };

    return m_backupEngine->StartBackup(cfg, wrappedComplete);
}

void TaskScheduler::SchedulerLoop() {
    while (m_running.load()) {
        std::this_thread::sleep_for(std::chrono::seconds(10));
        if (!m_running.load()) break;

        if (!m_backupEngine || m_backupEngine->IsBusy()) {
            continue;
        }

        int64_t now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        std::string targetProfileId;

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (const auto& prof : m_profiles) {
                if (prof.scheduleEnabled && prof.scheduleIntervalMinutes > 0) {
                    int64_t intervalSeconds = prof.scheduleIntervalMinutes * 60;
                    if (now - prof.lastRunEpoch >= intervalSeconds) {
                        targetProfileId = prof.id;
                        break;
                    }
                }
            }
        }

        if (!targetProfileId.empty()) {
            RunProfile(targetProfileId);
        }
    }
}

void TaskScheduler::Save() {
    if (m_storagePath.empty()) return;
    try {
        json j = json::array();
        for (const auto& p : m_profiles) {
            json pj;
            pj["id"] = p.id;
            pj["name"] = p.name;
            pj["sourcePaths"] = p.sourcePaths;
            pj["destinationDirectory"] = p.destinationDirectory;
            pj["backupType"] = BackupTypeToString(p.backupType);
            pj["compressionLevel"] = static_cast<int>(p.compressionLevel);
            pj["excludePatterns"] = p.excludePatterns;
            pj["enableEncryption"] = p.enableEncryption;
            pj["encryptionPassword"] = p.encryptionPassword;
            pj["scheduleEnabled"] = p.scheduleEnabled;
            pj["scheduleIntervalMinutes"] = p.scheduleIntervalMinutes;
            pj["lastRunEpoch"] = p.lastRunEpoch;
            pj["lastRunStatus"] = p.lastRunStatus;
            j.push_back(pj);
        }
        std::ofstream out(m_storagePath);
        out << j.dump(2);
    } catch (...) {}
}

void TaskScheduler::Load() {
    if (m_storagePath.empty() || !std::filesystem::exists(m_storagePath)) return;
    try {
        std::ifstream in(m_storagePath);
        if (!in.is_open()) return;
        json j = json::parse(in);
        m_profiles.clear();
        for (const auto& pj : j) {
            BackupProfile p;
            p.id = pj.value("id", "");
            p.name = pj.value("name", "Backup Task");
            p.sourcePaths = pj.value("sourcePaths", std::vector<std::string>{});
            p.destinationDirectory = pj.value("destinationDirectory", "");
            p.backupType = StringToBackupType(pj.value("backupType", "Full"));
            p.compressionLevel = static_cast<CompressionLevel>(pj.value("compressionLevel", 6));
            p.excludePatterns = pj.value("excludePatterns", std::vector<std::string>{});
            p.enableEncryption = pj.value("enableEncryption", false);
            p.encryptionPassword = pj.value("encryptionPassword", "");
            p.scheduleEnabled = pj.value("scheduleEnabled", false);
            p.scheduleIntervalMinutes = pj.value("scheduleIntervalMinutes", 60);
            p.lastRunEpoch = pj.value("lastRunEpoch", 0LL);
            p.lastRunStatus = pj.value("lastRunStatus", "Never executed");
            m_profiles.push_back(p);
        }
    } catch (...) {}
}

} // namespace PreserveData
