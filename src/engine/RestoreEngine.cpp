#include "RestoreEngine.hpp"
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
    m_progress.isPaused = !m_progress.isPaused.load();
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
        m_progress.statusMessage = "Opening and verifying backup archive...";
    }

    std::filesystem::path effectiveArchivePath = config.archivePath;
    std::filesystem::path tempDecryptedPath;

    // Check if archive is encrypted
    std::error_code ec;
    uint64_t archSize = std::filesystem::file_size(config.archivePath, ec);
    if (archSize > 32) {
        std::ifstream f(config.archivePath, std::ios::binary);
        char header[16] = {0};
        f.read(header, 16);
        f.close();

        if (strncmp(header, "PDCRYPT01", 9) == 0 || strncmp(header, "SVCRYPT01", 9) == 0) {
            // Requires decryption
            if (config.encryptionPassword.empty()) {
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

            {
                std::lock_guard<std::mutex> lock(m_progress.stringMutex);
                m_progress.statusMessage = "Decrypting archive with AES-256...";
            }

            std::ifstream cipherFile(config.archivePath, std::ios::binary);
            std::vector<uint8_t> cipherData((std::istreambuf_iterator<char>(cipherFile)), std::istreambuf_iterator<char>());
            cipherFile.close();

            std::vector<uint8_t> plainData;
            if (!CryptoHash::DecryptAES256(cipherData, config.encryptionPassword, plainData)) {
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

            tempDecryptedPath = std::filesystem::temp_directory_path() / ("pd_temp_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".zip");
            std::ofstream tempOut(tempDecryptedPath, std::ios::binary);
            tempOut.write((const char*)plainData.data(), plainData.size());
            tempOut.close();

            effectiveArchivePath = tempDecryptedPath;
        }
    }

    // Read manifest
    std::string manifestJson;
    BackupManifest manifest;
    bool hasManifest = Compressor::ReadManifestFromArchive(effectiveArchivePath, manifestJson);
    if (hasManifest) {
        Catalog::FromJson(manifestJson, manifest);
    }

    PDIHeader pdiHdr;
    if (Compressor::IsPDIImage(effectiveArchivePath, &pdiHdr)) {
        // Direct extraction from Preserve Data Image (.pdi)
        m_progress.status = TaskStatus::BackingUp;
        m_progress.totalFiles = manifest.files.size();
        m_progress.totalBytes = manifest.totalOriginalBytes;

        auto workStartTime = std::chrono::steady_clock::now();

        std::filesystem::path targetDir = config.restoreToOriginal && !manifest.sourceRoots.empty()
            ? std::filesystem::path(manifest.sourceRoots.front())
            : config.destinationDirectory;

        auto progressCallback = [&](size_t currentIdx, size_t total, uint64_t bytesDone, uint64_t totalBytesCount, const std::string& curFile) -> bool {
            while (m_progress.isPaused.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                if (m_progress.cancelRequested.load()) return false;
            }

            if (m_progress.cancelRequested.load()) return false;

            m_progress.currentFileIndex = currentIdx;
            m_progress.bytesProcessed = bytesDone;
            if (totalBytesCount > 0) {
                m_progress.percent = (double)bytesDone / (double)totalBytesCount;
            }
            auto nowEpoch = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
            int64_t curElapsedMs = nowEpoch - m_progress.startEpochMs.load();
            if (curElapsedMs < 0) curElapsedMs = 0;
            m_progress.elapsedMs = curElapsedMs;
            m_progress.elapsedSec = (curElapsedMs + 500) / 1000;
            double elapsed = (double)curElapsedMs / 1000.0;
            if (elapsed > 0.2 && bytesDone > 0) {
                m_progress.speedMBs = ((double)bytesDone / (1024.0 * 1024.0)) / elapsed;
            }
            {
                std::lock_guard<std::mutex> lock(m_progress.stringMutex);
                m_progress.currentFileName = curFile;
                m_progress.statusMessage = "Extracting: " + curFile;
            }
            return true;
        };

        bool ok = Compressor::ExtractArchive(effectiveArchivePath, targetDir, config.selectedRelativePaths, progressCallback);

        if (!ok || m_progress.cancelRequested.load()) {
            if (!tempDecryptedPath.empty()) std::filesystem::remove(tempDecryptedPath, ec);
            m_progress.status = m_progress.cancelRequested.load() ? TaskStatus::Cancelled : TaskStatus::Failed;
            m_progress.isRunning = false;
            result.success = false;
            result.message = m_progress.cancelRequested.load() ? "Restore cancelled by user" : "Failed to extract .pdi image payload";
            if (onComplete) onComplete(result);
            return;
        }

        // Post-restore SHA-256 validation
        uint64_t restoredBytes = 0;
        for (const auto& f : manifest.files) {
            if (f.isDeleted) continue;
            if (!config.selectedRelativePaths.empty()) {
                bool isSel = false;
                for (const auto& sel : config.selectedRelativePaths) {
                    if (f.relativePath == sel || f.relativePath.starts_with(sel + "/")) {
                        isSel = true;
                        break;
                    }
                }
                if (!isSel) continue;
            }

            std::filesystem::path diskPath = targetDir / std::filesystem::path(f.relativePath);
            if (std::filesystem::exists(diskPath, ec)) {
                result.filesRestored++;
                restoredBytes += f.fileSize;

                if (config.verifyIntegrityAfterRestore && !f.sha256.empty()) {
                    std::string realHash = CryptoHash::ComputeFileSHA256(diskPath);
                    if (realHash == f.sha256) {
                        result.filesVerified++;
                    } else {
                        result.filesCorrupted++;
                        result.errorList.push_back("Hash mismatch for " + f.relativePath);
                    }
                }
            }
        }

        if (!tempDecryptedPath.empty()) {
            std::filesystem::remove(tempDecryptedPath, ec);
        }

        auto endTime = std::chrono::steady_clock::now();
        uint64_t duration = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();

        result.success = (result.filesCorrupted == 0 && result.errorList.empty() && result.filesRestored > 0);
        result.totalBytesRestored = restoredBytes;
        result.durationMs = duration;
        result.message = "Successfully restored " + std::to_string(result.filesRestored) + " files (" +
                         std::to_string(restoredBytes / 1024) + " KB) from Preserve Data Image (.pdi) in " +
                         std::to_string(duration) + " ms.";

        m_progress.status = result.success ? TaskStatus::Completed : TaskStatus::Failed;
        m_progress.percent = 1.0;
        m_progress.isRunning = false;
        m_progress.currentFileIndex = result.filesRestored;
        m_progress.bytesProcessed = restoredBytes;
        m_progress.remainingSec = 0;

        auto endEpochNow = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        m_progress.endEpochMs = endEpochNow;
        int64_t finalElapsedMs = endEpochNow - m_progress.startEpochMs.load();
        if (finalElapsedMs < 0) finalElapsedMs = (int64_t)duration;
        m_progress.elapsedMs = finalElapsedMs;
        m_progress.elapsedSec = std::max<int64_t>(1, (finalElapsedMs + 500) / 1000);

        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.statusMessage = result.message;
            if (!result.success && !result.errorList.empty()) {
                m_progress.errorMessage = result.errorList.front();
            }
        }

        // Record Activity Log
        LogEvent event;
        event.timestampIso = Catalog::GetCurrentTimestampIso();
        event.operationType = "Restore";
        event.profileName = manifest.profileName.empty() ? "Direct Restore" : manifest.profileName;
        event.archivePath = config.archivePath.string();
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

    // Open ZIP archive (legacy fallback)
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    std::string archStr = effectiveArchivePath.string();
    if (!mz_zip_reader_init_file(&zip, archStr.c_str(), 0)) {
        if (!tempDecryptedPath.empty()) std::filesystem::remove(tempDecryptedPath, ec);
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

    // Determine target files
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
        mz_zip_archive_file_stat stat;
        if (!mz_zip_reader_file_stat(&zip, i, &stat)) continue;
        if (stat.m_is_directory) continue;

        std::string entryName = stat.m_filename;
        if (entryName == ".preservedata/manifest.json" || entryName == ".preserve_data/manifest.json" || entryName == "manifest.json") continue;

        // Filter by selected relative paths
        bool isSelected = false;
        if (config.selectedRelativePaths.empty()) {
            isSelected = true;
        } else {
            for (const auto& sel : config.selectedRelativePaths) {
                if (entryName == sel || entryName.rfind(sel + "/", 0) == 0) {
                    isSelected = true;
                    break;
                }
            }
        }

        if (!isSelected) continue;

        // Determine destination disk path
        std::filesystem::path destPath;
        if (config.restoreToOriginal && manifestFileMap.find(entryName) != manifestFileMap.end()) {
            const auto& fe = manifestFileMap[entryName];
            destPath = std::filesystem::path(fe.sourceRoot) / std::filesystem::path(entryName);
        } else {
            destPath = config.destinationDirectory / std::filesystem::path(entryName);
        }

        // Handle collision
        if (std::filesystem::exists(destPath, ec)) {
            if (config.conflictPolicy == ConflictResolution::Skip) {
                result.filesSkipped++;
                continue;
            } else if (config.conflictPolicy == ConflictResolution::KeepBothWithTimestamp) {
                auto now = std::chrono::system_clock::now();
                auto in_t = std::chrono::system_clock::to_time_t(now);
                std::tm bt;
                localtime_s(&bt, &in_t);
                char timeBuf[32];
                std::strftime(timeBuf, sizeof(timeBuf), "_restored_%Y%m%d_%H%M%S", &bt);

                std::filesystem::path stem = destPath.stem();
                std::filesystem::path ext = destPath.extension();
                destPath = destPath.parent_path() / (stem.string() + timeBuf + ext.string());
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

    m_progress.status = TaskStatus::BackingUp; // restoring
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
            if (!tempDecryptedPath.empty()) std::filesystem::remove(tempDecryptedPath, ec);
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
            m_progress.percent = (double)bytesRestoredSoFar / (double)totalRestoreBytes;
        }

        auto now = std::chrono::steady_clock::now();
        double elapsedSecs = std::chrono::duration<double>(now - workStartTime).count();
        m_progress.elapsedSec = (int64_t)elapsedSecs;
        if (elapsedSecs > 0.2 && bytesRestoredSoFar > 0) {
            double speed = ((double)bytesRestoredSoFar / (1024.0 * 1024.0)) / elapsedSecs;
            m_progress.speedMBs = speed;
            if (speed > 0.01 && totalRestoreBytes > bytesRestoredSoFar) {
                m_progress.remainingSec = (int64_t)((totalRestoreBytes - bytesRestoredSoFar) / (speed * 1024.0 * 1024.0));
            }
        }

        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.currentFileName = t.relativePath;
            m_progress.statusMessage = "Extracting: " + t.relativePath;
        }

        // Create parent directories
        std::filesystem::create_directories(t.finalDiskPath.parent_path(), ec);

        std::string destStr = t.finalDiskPath.string();
        mz_bool extractOk = mz_zip_reader_extract_to_file(&zip, t.zipIndex, destStr.c_str(), 0);
        if (!extractOk) {
            result.errorList.push_back("Failed to extract: " + t.relativePath);
            continue;
        }

        // Restore timestamp if available
        if (t.modifiedTime > 0) {
            auto sctp = std::chrono::system_clock::time_point(std::chrono::seconds(t.modifiedTime));
            auto ftime = std::filesystem::file_time_type::clock::now() + (sctp - std::chrono::system_clock::now());
            std::filesystem::last_write_time(t.finalDiskPath, ftime, ec);
        }

        // Post-restore SHA-256 Integrity Verification
        if (config.verifyIntegrityAfterRestore && !t.expectedSha256.empty()) {
            std::string realHash = CryptoHash::ComputeFileSHA256(t.finalDiskPath);
            if (realHash == t.expectedSha256) {
                result.filesVerified++;
            } else {
                result.filesCorrupted++;
                result.errorList.push_back("Hash mismatch for " + t.relativePath + " (expected " + t.expectedSha256 + ", got " + realHash + ")");
            }
        }

        result.filesRestored++;
        bytesRestoredSoFar += t.uncompressedSize;
    }

    mz_zip_reader_end(&zip);
    if (!tempDecryptedPath.empty()) {
        std::filesystem::remove(tempDecryptedPath, ec);
    }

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

    // Record Activity Log
    LogEvent event;
    event.timestampIso = Catalog::GetCurrentTimestampIso();
    event.operationType = "Restore";
    event.profileName = manifest.profileName.empty() ? "Direct Restore" : manifest.profileName;
    event.archivePath = config.archivePath.string();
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
