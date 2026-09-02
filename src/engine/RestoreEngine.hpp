#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <functional>
#include <atomic>
#include <mutex>
#include <thread>
#include "Catalog.hpp"
#include "BackupEngine.hpp"

namespace PreserveData {

enum class ConflictResolution {
    Overwrite,
    Skip,
    KeepBothWithTimestamp
};

inline const char* ConflictResolutionToString(ConflictResolution r) {
    switch (r) {
        case ConflictResolution::Overwrite: return "Overwrite existing files";
        case ConflictResolution::Skip: return "Skip if file exists";
        case ConflictResolution::KeepBothWithTimestamp: return "Keep both (rename with timestamp)";
        default: return "Overwrite";
    }
}

struct RestoreConfig {
    std::filesystem::path archivePath;
    std::filesystem::path destinationDirectory; // If empty or restoreToOriginal=true, uses manifest source roots
    bool restoreToOriginal = false;
    std::vector<std::string> selectedRelativePaths; // If empty, restores all files
    ConflictResolution conflictPolicy = ConflictResolution::Overwrite;
    bool verifyIntegrityAfterRestore = true;
    std::string encryptionPassword; // For encrypted archives
};

struct RestoreResult {
    bool success = false;
    size_t filesRestored = 0;
    size_t filesSkipped = 0;
    size_t filesVerified = 0;
    size_t filesCorrupted = 0;
    uint64_t totalBytesRestored = 0;
    uint64_t durationMs = 0;
    std::string message;
    std::vector<std::string> errorList;
};

class RestoreEngine {
public:
    RestoreEngine();
    ~RestoreEngine();

    // Starts asynchronous restore operation
    bool StartRestore(const RestoreConfig& config, std::function<void(const RestoreResult& result)> onComplete = nullptr);

    // Request cancel
    void RequestCancel();

    // Toggle pause
    void TogglePause();

    const TaskProgress& GetProgress() const { return m_progress; }
    TaskProgress& GetProgress() { return m_progress; }

    bool IsBusy() const { return m_progress.isRunning.load(); }

private:
    void ExecuteRestoreThread(RestoreConfig config, std::function<void(const RestoreResult&)> onComplete);

    TaskProgress m_progress;
    std::thread m_workerThread;
};

} // namespace PreserveData
