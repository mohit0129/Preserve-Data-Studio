#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <functional>
#include <atomic>
#include <mutex>
#include <thread>
#include "Catalog.hpp"
#include "Compressor.hpp"

namespace PreserveData {

struct BackupConfig {
    std::string profileName = "Default Backup";
    std::vector<std::filesystem::path> sourcePaths;
    std::filesystem::path destinationDirectory;
    BackupType backupType = BackupType::Full;
    CompressionLevel compressionLevel = CompressionLevel::Standard;
    std::vector<std::string> excludePatterns;
    bool enableEncryption = false;
    std::string encryptionPassword;
    std::filesystem::path parentBackupArchivePath; // Used for Incremental / Differential
};

enum class TaskStatus {
    Idle,
    Scanning,
    BackingUp,
    Verifying,
    Completed,
    Failed,
    Cancelled
};

inline const char* TaskStatusToString(TaskStatus s) {
    switch (s) {
        case TaskStatus::Idle: return "Idle";
        case TaskStatus::Scanning: return "Scanning files...";
        case TaskStatus::BackingUp: return "Backing up files...";
        case TaskStatus::Verifying: return "Verifying backup...";
        case TaskStatus::Completed: return "Completed Successfully";
        case TaskStatus::Failed: return "Failed";
        case TaskStatus::Cancelled: return "Cancelled";
        default: return "Unknown";
    }
}

struct TaskProgress {
    std::atomic<TaskStatus> status{TaskStatus::Idle};
    std::atomic<bool> isRunning{false};
    std::atomic<bool> isPaused{false};
    std::atomic<bool> cancelRequested{false};
    std::atomic<size_t> currentFileIndex{0};
    std::atomic<size_t> totalFiles{0};
    std::atomic<uint64_t> bytesProcessed{0};
    std::atomic<uint64_t> totalBytes{0};
    std::atomic<double> percent{0.0};
    std::atomic<double> speedMBs{0.0};
    std::atomic<int64_t> elapsedSec{0};
    std::atomic<int64_t> elapsedMs{0};
    std::atomic<int64_t> remainingSec{0};
    std::atomic<int64_t> startEpochMs{0};
    std::atomic<int64_t> endEpochMs{0};

    mutable std::mutex stringMutex;
    std::string currentFileName;
    std::string statusMessage;
    std::string errorMessage;
    std::string createdArchivePath;
    BackupManifest createdManifest;

    void Reset() {
        status = TaskStatus::Idle;
        isRunning = false;
        isPaused = false;
        cancelRequested = false;
        currentFileIndex = 0;
        totalFiles = 0;
        bytesProcessed = 0;
        totalBytes = 0;
        percent = 0.0;
        speedMBs = 0.0;
        elapsedSec = 0;
        elapsedMs = 0;
        remainingSec = 0;
        startEpochMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        endEpochMs = 0;
        std::lock_guard<std::mutex> lock(stringMutex);
        currentFileName.clear();
        statusMessage.clear();
        errorMessage.clear();
        createdArchivePath.clear();
    }
};

class BackupEngine {
public:
    BackupEngine();
    ~BackupEngine();

    // Starts an asynchronous backup job
    bool StartBackup(const BackupConfig& config, std::function<void(bool success, const std::string& msg)> onComplete = nullptr);

    // Request cancellation
    void RequestCancel();

    // Toggle pause
    void TogglePause();

    // Access progress thread-safely
    const TaskProgress& GetProgress() const { return m_progress; }
    TaskProgress& GetProgress() { return m_progress; }

    bool IsBusy() const { return m_progress.isRunning.load(); }

private:
    void ExecuteBackupThread(BackupConfig config, std::function<void(bool, const std::string&)> onComplete);

    TaskProgress m_progress;
    std::thread m_workerThread;
};

} // namespace PreserveData
