#include "RestoreEngine.hpp"
#include "AppSettings.hpp"
#include "CryptoHash.hpp"
#include "ActivityLog.hpp"
#include "../../third_party/miniz/miniz.h"
#include <chrono>
#include <fstream>
#include <iostream>

namespace PreserveData {

RestoreEngine::RestoreEngine() = default;

RestoreEngine::~RestoreEngine() {
    RequestCancel();
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
}

void RestoreEngine::RequestCancel() {
    m_progress.cancelRequested = true;
}

void RestoreEngine::TogglePause() {
    m_progress.TogglePause();
}

bool RestoreEngine::StartRestore(const RestoreConfig& config, std::function<void(const RestoreResult&)> onComplete) {
    if (m_progress.isRunning.load()) {
        return false;
    }

    if (config.archivePath.empty()) {
        return false;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_progress.Reset();
    m_progress.isRunning = true;
    m_progress.status = TaskStatus::Scanning;

    m_workerThread = std::thread(&RestoreEngine::ExecuteRestoreThread, this, config, onComplete);
    return true;
}

void RestoreEngine::ExecuteRestoreThread(RestoreConfig config, std::function<void(const RestoreResult&)> onComplete) {
    auto startTime = std::chrono::steady_clock::now();
    RestoreResult result;

    {
        std::lock_guard<std::mutex> lock(m_progress.stringMutex);
        m_progress.statusMessage = "Opening and inspecting backup archive...";
    }

    std::error_code ec;
    if (!std::filesystem::exists(config.archivePath, ec)) {
        m_progress.status = TaskStatus::Failed;
        m_progress.isRunning = false;
        result.success = false;
        result.message = "Archive file does not exist.";
        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.errorMessage = result.message;
        }
        if (onComplete) onComplete(result);
        return;
    }

    EncryptedFormat encFmt = CryptoHash::DetectEncryptionFormat(config.archivePath);
    if (encFmt != EncryptedFormat::None && config.encryptionPassword.empty()) {
        m_progress.status = TaskStatus::Failed;
        m_progress.isRunning = false;
        result.success = false;
        result.message = "Archive is encrypted. Please provide the correct decryption password.";
        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.errorMessage = result.message;
        }
        if (onComplete) onComplete(result);
        return;
    }

    std::string manifestJson;
    BackupManifest manifest;
    bool hasManifest = Compressor::ReadManifestFromArchive(config.archivePath, manifestJson, config.encryptionPassword);
    if (hasManifest) {
        Catalog::FromJson(manifestJson, manifest);
    }

    if (encFmt != EncryptedFormat::None && !hasManifest) {
        m_progress.status = TaskStatus::Failed;
        m_progress.isRunning = false;
        result.success = false;
        result.message = "Decryption failed. Incorrect password or corrupted data.";
        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.errorMessage = result.message;
        }
        if (onComplete) onComplete(result);
        return;
    }

    PDIHeader pdiHdr{};
    if (Compressor::IsPDIImage(config.archivePath, &pdiHdr, config.encryptionPassword)) {
        m_progress.status = TaskStatus::BackingUp;

        uint64_t expectedBytes = 0;
        size_t expectedFiles = 0;
        for (const auto& f : manifest.files) {
            if (f.isDeleted) continue;
            if (!config.selectedRelativePaths.empty()) {
                bool isSel = false;
                for (const auto& sel : config.selectedRelativePaths) {
                    if (f.relativePath == sel || f.relativePath.starts_with(sel + "/") || f.relativePath.starts_with(sel + "\\")) {
                        isSel = true;
                        break;
                    }
                }
                if (!isSel) continue;
            }
            expectedFiles++;
            expectedBytes += f.fileSize;
        }
        m_progress.totalFiles = expectedFiles > 0 ? expectedFiles : manifest.files.size();
        m_progress.totalBytes = expectedBytes > 0 ? expectedBytes : manifest.totalOriginalBytes;

        std::filesystem::path targetDir = config.restoreToOriginal && !manifest.sourceRoots.empty()
            ? std::filesystem::path(manifest.sourceRoots.front())
            : config.destinationDirectory;

        auto progressCallback = [&](size_t currentIdx, size_t /*total*/, uint64_t bytesDone, uint64_t totalBytesCount, const std::string& curFile) -> bool {
            while (m_progress.isPaused.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (m_progress.cancelRequested.load()) return false;
            }
            if (m_progress.cancelRequested.load()) return false;

            m_progress.currentFileIndex = currentIdx;
            m_progress.bytesProcessed = bytesDone;
            if (totalBytesCount > 0) {
                m_progress.percent = std::min<double>(1.0, static_cast<double>(bytesDone) / static_cast<double>(totalBytesCount));
            }
            int64_t curElapsedMs = m_progress.GetActiveElapsedMs();
            m_progress.elapsedMs = curElapsedMs;
            m_progress.elapsedSec = (curElapsedMs + 500) / 1000;
            double elapsed = static_cast<double>(curElapsedMs) / 1000.0;
            if (elapsed > 0.15 && bytesDone > 0) {
                double speed = (static_cast<double>(bytesDone) / (1024.0 * 1024.0)) / elapsed;
                m_progress.speedMBs = speed;
                if (speed > 0.01 && totalBytesCount > bytesDone) {
                    m_progress.remainingSec = static_cast<int64_t>((totalBytesCount - bytesDone) / (speed * 1024.0 * 1024.0));
                }
            }
            {
                std::lock_guard<std::mutex> lock(m_progress.stringMutex);
                m_progress.currentFileName = curFile;
                m_progress.statusMessage = "Restoring: " + curFile;
            }
            return true;
        };

        ArchiveExtractOptions extOpts;
        extOpts.conflictPolicy = static_cast<int>(config.conflictPolicy);
        extOpts.verifyIntegrity = config.verifyIntegrityAfterRestore;
        extOpts.restoreToOriginal = config.restoreToOriginal;
        extOpts.password = config.encryptionPassword;
        extOpts.threadPoolCores = AppSettings::Instance().Get().threadPoolCores;
        extOpts.externalPause = &m_progress.isPaused;
        extOpts.externalCancel = &m_progress.cancelRequested;

        bool ok = Compressor::ExtractArchiveEx(
            config.archivePath,
            config.destinationDirectory,
            config.selectedRelativePaths,
            extOpts,
            progressCallback
        );

        if (!ok || m_progress.cancelRequested.load()) {
            m_progress.status = m_progress.cancelRequested.load() ? TaskStatus::Cancelled : TaskStatus::Failed;
            m_progress.isRunning = false;
            result.success = false;
            result.errorList = std::move(extOpts.outErrors);
            result.message = m_progress.cancelRequested.load()
                ? "Restore cancelled by user"
                : (!result.errorList.empty() ? result.errorList.front() : "Failed to extract .pdi image payload");
            {
                std::lock_guard<std::mutex> lock(m_progress.stringMutex);
                m_progress.errorMessage = result.message;
            }
            if (onComplete) onComplete(result);
            return;
        }

        int64_t finalElapsedMs = m_progress.GetActiveElapsedMs();
        uint64_t duration = static_cast<uint64_t>(std::max<int64_t>(1, finalElapsedMs));

        result.filesRestored = extOpts.outFilesRestored;
        result.filesSkipped = extOpts.outFilesSkipped;
        result.filesVerified = extOpts.outFilesVerified;
        result.filesCorrupted = extOpts.outFilesCorrupted;
        result.totalBytesRestored = extOpts.outBytesRestored;
        result.errorList = std::move(extOpts.outErrors);
        result.success = (result.filesCorrupted == 0 && result.errorList.empty() && (result.filesRestored > 0 || result.filesSkipped > 0));
        result.durationMs = duration;
        result.message = "Successfully restored " + std::to_string(result.filesRestored) + " files (" +
                         std::to_string(result.totalBytesRestored / 1024) + " KB) from Preserve Data Image (.pdi) in " +
                         std::to_string(duration) + " ms.";

        m_progress.endEpochMs = TaskProgress::NowSteadyMs();
        m_progress.elapsedMs = finalElapsedMs;
        m_progress.elapsedSec = std::max<int64_t>(1, (finalElapsedMs + 500) / 1000);
        m_progress.percent = 1.0;
        m_progress.currentFileIndex = result.filesRestored;
        m_progress.bytesProcessed = result.totalBytesRestored;
        m_progress.remainingSec = 0;
        m_progress.isPaused = false;
        m_progress.status = result.success ? TaskStatus::Completed : TaskStatus::Failed;
        m_progress.isRunning = false;

        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.statusMessage = result.message;
            if (!result.success && !result.errorList.empty()) {
                m_progress.errorMessage = result.errorList.front();
            }
        }

        LogEvent event;
        event.timestampIso = Catalog::GetCurrentTimestampIso();
        event.operationType = "Restore";
        event.profileName = manifest.profileName.empty() ? "Direct Restore" : manifest.profileName;
        event.archivePath = PathToUtf8(config.archivePath);
        event.totalFiles = result.filesRestored;
        event.originalBytes = result.totalBytesRestored;
        event.compressedBytes = 0;
        event.durationMs = duration;
        event.isSuccess = result.success;
        event.details = result.message + (result.filesVerified > 0 ? " [" + std::to_string(result.filesVerified) + " verified OK]" : "");
        ActivityLog::AddEvent(event);

        if (onComplete) {
            onComplete(result);
        }
        return;
    }

    // Legacy ZIP fallback
    mz_zip_archive zip{};
    std::string archStr = config.archivePath.string();
    if (!mz_zip_reader_init_file(&zip, archStr.c_str(), 0)) {
        m_progress.status = TaskStatus::Failed;
        m_progress.isRunning = false;
        result.success = false;
        result.message = "Failed to open archive structure.";
        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.errorMessage = result.message;
        }
        if (onComplete) onComplete(result);
        return;
    }

    mz_uint numFiles = mz_zip_reader_get_num_files(&zip);
    auto manifestFileMap = manifest.GetFileMap();

    struct ExtractTask {
        mz_uint zipIndex;
        std::string relativePath;
        std::filesystem::path finalDiskPath;
        uint64_t uncompressedSize;
        std::string expectedSha256;
        int64_t modifiedTime;
    };

    std::vector<ExtractTask> tasks;
    uint64_t totalRestoreBytes = 0;

    for (mz_uint i = 0; i < numFiles; ++i) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip, i, &stat)) continue;
        if (stat.m_is_directory) continue;

        std::string entryName = stat.m_filename;
        if (entryName == ".preservedata/manifest.json" || entryName == ".preserve_data/manifest.json" ||
            entryName == ".preserve_data_manifest.json" || entryName == "manifest.json") continue;

        bool isSelected = config.selectedRelativePaths.empty();
        if (!isSelected) {
            for (const auto& sel : config.selectedRelativePaths) {
                if (entryName == sel || entryName.rfind(sel + "/", 0) == 0) {
                    isSelected = true;
                    break;
                }
            }
        }
        if (!isSelected) continue;

        std::filesystem::path destPath;
        if (config.restoreToOriginal && manifestFileMap.find(entryName) != manifestFileMap.end() && !manifestFileMap[entryName].sourceRoot.empty()) {
            destPath = Utf8ToPath(manifestFileMap[entryName].sourceRoot) / Utf8ToPath(entryName);
        } else {
            destPath = config.destinationDirectory / Utf8ToPath(entryName);
        }

        if (std::filesystem::exists(destPath, ec)) {
            if (config.conflictPolicy == ConflictResolution::Skip) {
                result.filesSkipped++;
                continue;
            } else if (config.conflictPolicy == ConflictResolution::KeepBothWithTimestamp) {
                auto now = std::chrono::system_clock::now();
                auto in_t = std::chrono::system_clock::to_time_t(now);
                std::tm bt{};
#ifdef _WIN32
                localtime_s(&bt, &in_t);
#else
                localtime_r(&in_t, &bt);
#endif
                char timeBuf[32]{};
                std::strftime(timeBuf, sizeof(timeBuf), "_restored_%Y%m%d_%H%M%S", &bt);
                destPath = destPath.parent_path() / Utf8ToPath(PathToUtf8(destPath.stem()) + timeBuf + PathToUtf8(destPath.extension()));
            }
        }

        ExtractTask task;
        task.zipIndex = i;
        task.relativePath = entryName;
        task.finalDiskPath = destPath;
        task.uncompressedSize = stat.m_uncomp_size;
        if (manifestFileMap.find(entryName) != manifestFileMap.end()) {
            task.expectedSha256 = manifestFileMap[entryName].sha256;
            task.modifiedTime = manifestFileMap[entryName].lastModifiedTime;
        }
        tasks.push_back(task);
        totalRestoreBytes += stat.m_uncomp_size;
    }

    m_progress.status = TaskStatus::BackingUp;
    m_progress.totalFiles = tasks.size();
    m_progress.totalBytes = totalRestoreBytes;

    auto workStartTime = std::chrono::steady_clock::now();
    uint64_t bytesRestoredSoFar = 0;

    for (size_t idx = 0; idx < tasks.size(); ++idx) {
        while (m_progress.isPaused.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (m_progress.cancelRequested.load()) break;
        }
        if (m_progress.cancelRequested.load()) {
            mz_zip_reader_end(&zip);
            m_progress.status = TaskStatus::Cancelled;
            m_progress.isRunning = false;
            result.success = false;
            result.message = "Restore operation cancelled by user.";
            if (onComplete) onComplete(result);
            return;
        }

        const auto& t = tasks[idx];
        m_progress.currentFileIndex = idx;
        m_progress.bytesProcessed = bytesRestoredSoFar;
        if (totalRestoreBytes > 0) {
            m_progress.percent = static_cast<double>(bytesRestoredSoFar) / static_cast<double>(totalRestoreBytes);
        }

        auto now = std::chrono::steady_clock::now();
        double elapsedSecs = std::chrono::duration<double>(now - workStartTime).count();
        m_progress.elapsedSec = static_cast<int64_t>(elapsedSecs);
        if (elapsedSecs > 0.2 && bytesRestoredSoFar > 0) {
            double speed = (static_cast<double>(bytesRestoredSoFar) / (1024.0 * 1024.0)) / elapsedSecs;
            m_progress.speedMBs = speed;
            if (speed > 0.01 && totalRestoreBytes > bytesRestoredSoFar) {
                m_progress.remainingSec = static_cast<int64_t>((totalRestoreBytes - bytesRestoredSoFar) / (speed * 1024.0 * 1024.0));
            }
        }

        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.currentFileName = t.relativePath;
            m_progress.statusMessage = "Extracting: " + t.relativePath;
        }

        std::filesystem::create_directories(t.finalDiskPath.parent_path(), ec);
        if (!mz_zip_reader_extract_to_file(&zip, t.zipIndex, t.finalDiskPath.string().c_str(), 0)) {
            result.errorList.push_back("Failed to extract: " + t.relativePath);
            continue;
        }

        if (t.modifiedTime > 0) {
            auto sctp = std::chrono::system_clock::time_point(std::chrono::seconds(t.modifiedTime));
            auto ftime = std::filesystem::file_time_type::clock::now() + (sctp - std::chrono::system_clock::now());
            std::filesystem::last_write_time(t.finalDiskPath, ftime, ec);
        }

        if (config.verifyIntegrityAfterRestore && !t.expectedSha256.empty()) {
            std::string realHash = CryptoHash::ComputeFileSHA256(t.finalDiskPath);
            if (realHash == t.expectedSha256) result.filesVerified++;
            else {
                result.filesCorrupted++;
                result.errorList.push_back("Hash mismatch for " + t.relativePath + " (expected " + t.expectedSha256 + ", got " + realHash + ")");
            }
        }

        result.filesRestored++;
        bytesRestoredSoFar += t.uncompressedSize;
    }

    mz_zip_reader_end(&zip);

    auto endTime = std::chrono::steady_clock::now();
    uint64_t duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();

    result.success = (result.filesCorrupted == 0 && result.errorList.empty());
    result.totalBytesRestored = bytesRestoredSoFar;
    result.durationMs = duration;
    result.message = "Successfully restored " + std::to_string(result.filesRestored) + " files (" +
                     std::to_string(bytesRestoredSoFar / 1024) + " KB) in " + std::to_string(duration) + " ms.";

    m_progress.status = result.success ? TaskStatus::Completed : TaskStatus::Failed;
    m_progress.percent = 1.0;
    m_progress.isRunning = false;

    {
        std::lock_guard<std::mutex> lock(m_progress.stringMutex);
        m_progress.statusMessage = result.message;
        if (!result.success && !result.errorList.empty()) {
            m_progress.errorMessage = result.errorList.front();
        }
    }

    LogEvent event;
    event.timestampIso = Catalog::GetCurrentTimestampIso();
    event.operationType = "Restore";
    event.profileName = manifest.profileName.empty() ? "Direct Restore" : manifest.profileName;
    event.archivePath = PathToUtf8(config.archivePath);
    event.totalFiles = result.filesRestored;
    event.originalBytes = result.totalBytesRestored;
    event.compressedBytes = 0;
    event.durationMs = duration;
    event.isSuccess = result.success;
    event.details = result.message + (result.filesVerified > 0 ? " [" + std::to_string(result.filesVerified) + " verified OK]" : "");
    ActivityLog::AddEvent(event);

    if (onComplete) {
        onComplete(result);
    }
}

} // namespace PreserveData
