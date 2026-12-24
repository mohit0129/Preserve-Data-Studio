#pragma once

#include <string>
#include <vector>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <atomic>
#include <filesystem>
#include "Catalog.hpp"
#include "BackupEngine.hpp"

namespace PreserveData {

struct BackupProfile {
    std::string id;
    std::string name;
    std::vector<std::string> sourcePaths;
    std::string destinationDirectory;
    BackupType backupType = BackupType::Full;
    CompressionLevel compressionLevel = CompressionLevel::Standard;
    std::vector<std::string> excludePatterns;
    bool enableEncryption = false;
    std::string encryptionPassword;
    bool scheduleEnabled = false;
    int scheduleIntervalMinutes = 60; // default 1 hour
    int64_t lastRunEpoch = 0;
    std::string lastRunStatus = "Never executed";
};

class TaskScheduler {
public:
    TaskScheduler();
    ~TaskScheduler();

    void Initialize(BackupEngine* backupEngine);
    void Shutdown();

    void AddOrUpdateProfile(const BackupProfile& profile);
    void DeleteProfile(const std::string& profileId);
    std::vector<BackupProfile> GetProfiles();
    bool GetProfile(const std::string& profileId, BackupProfile& outProfile);

    bool RunProfile(const std::string& profileId, std::function<void(bool, const std::string&)> onComplete = nullptr);

    void Save();
    void Load();

    // Exposed for unit testing DPAPI secret protection at rest.
    static std::string ProtectSecret(const std::string& plain);
    static std::string UnprotectSecret(const std::string& stored);

private:
    void SchedulerLoop();
    void SaveLocked();

    BackupEngine* m_backupEngine = nullptr;
    std::vector<BackupProfile> m_profiles;
    std::mutex m_mutex;
    std::mutex m_cvMutex;
    std::condition_variable m_cv;
    std::string m_storagePath;
    std::atomic<bool> m_running{false};
    std::thread m_schedulerThread;
};

} // namespace PreserveData
