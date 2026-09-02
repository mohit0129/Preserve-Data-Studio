#include "BackupEngine.hpp"
#include "CryptoHash.hpp"
#include "ActivityLog.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <sstream>
#include <iomanip>

namespace PreserveData {

static std::string FormatBytesHelper(uint64_t bytes) {
    const char* suffixes[] = {"B", "KB", "MB", "GB", "TB"};
    int s = 0;
    double count = (double)bytes;
    while (count >= 1024.0 && s < 4) {
        s++;
        count /= 1024.0;
    }
    std::stringstream ss;
    ss << std::fixed << std::setprecision(s == 0 ? 0 : 1) << count << " " << suffixes[s];
    return ss.str();
}

BackupEngine::BackupEngine() = default;

BackupEngine::~BackupEngine() {
    RequestCancel();
    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }
}

void BackupEngine::RequestCancel() {
    m_progress.cancelRequested = true;
}

void BackupEngine::TogglePause() {
    m_progress.isPaused = !m_progress.isPaused.load();
}

bool BackupEngine::StartBackup(const BackupConfig& config, std::function<void(bool, const std::string&)> onComplete) {
    if (m_progress.isRunning.load()) {
        return false; // Already running
    }

    if (config.sourcePaths.empty() || config.destinationDirectory.empty()) {
        return false;
    }

    if (m_workerThread.joinable()) {
        m_workerThread.join();
    }

    m_progress.Reset();
    m_progress.isRunning = true;
    m_progress.status = TaskStatus::Scanning;
    m_progress.percent = 0.01;

    m_workerThread = std::thread(&BackupEngine::ExecuteBackupThread, this, config, onComplete);
    return true;
}

void BackupEngine::ExecuteBackupThread(BackupConfig config, std::function<void(bool, const std::string&)> onComplete) {
    auto startTime = std::chrono::steady_clock::now();

    {
        std::lock_guard<std::mutex> lock(m_progress.stringMutex);
        m_progress.statusMessage = "Scanning source folders and analyzing files...";
    }

    // Step 1: Scan filesystem (0% -> 5%)
    std::vector<FileEntry> liveScan = Catalog::ScanSourceRoots(config.sourcePaths, config.excludePatterns, false);
    if (m_progress.cancelRequested.load()) {
        m_progress.status = TaskStatus::Cancelled;
        m_progress.isRunning = false;
        if (onComplete) onComplete(false, "Backup cancelled by user");
        return;
    }

    if (liveScan.empty()) {
        m_progress.status = TaskStatus::Failed;
        m_progress.isRunning = false;
        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.errorMessage = "No files found to backup in specified source paths.";
        }
        if (onComplete) onComplete(false, "No files found in source paths.");
        return;
    }

    m_progress.percent = 0.05;

    std::vector<FileEntry> filesToArchive;
    std::vector<FileEntry> fullSnapshotFiles;
    BackupManifest parentManifest;
    std::string parentBackupId;

    if (config.backupType != BackupType::Full && !config.parentBackupArchivePath.empty()) {
        std::string parentJson;
        if (Compressor::ReadManifestFromArchive(config.parentBackupArchivePath, parentJson)) {
            if (Catalog::FromJson(parentJson, parentManifest)) {
                parentBackupId = parentManifest.backupId;
                Catalog::ComputeDelta(liveScan, parentManifest, config.backupType, filesToArchive, fullSnapshotFiles);
            }
        }
    }

    if (config.backupType == BackupType::Full || filesToArchive.empty() && parentBackupId.empty()) {
        filesToArchive = liveScan;
        fullSnapshotFiles = liveScan;
        for (auto& f : filesToArchive) {
            f.isNew = true;
        }
    }

    uint64_t totalSourceBytes = 0;
    for (const auto& file : filesToArchive) {
        totalSourceBytes += file.fileSize;
    }

    m_progress.totalFiles = filesToArchive.size();
    m_progress.totalBytes = totalSourceBytes;

    // Step 2: Compute SHA-256 for all files in parallel across CPU threads (5% -> 25%)
    {
        std::lock_guard<std::mutex> lock(m_progress.stringMutex);
        m_progress.statusMessage = "Generating cryptographic SHA-256 checksums in parallel...";
    }

    if (!filesToArchive.empty()) {
        const size_t numThreads = std::max<size_t>(1, std::min<size_t>((size_t)std::thread::hardware_concurrency(), filesToArchive.size()));
        std::atomic<size_t> nextFileIdx = 0;
        std::atomic<uint64_t> bytesHashed = 0;
        std::vector<std::thread> workers;

        for (size_t t = 0; t < numThreads; ++t) {
            workers.emplace_back([&]() {
                while (!m_progress.cancelRequested.load()) {
                    size_t i = nextFileIdx.fetch_add(1);
                    if (i >= filesToArchive.size()) break;

                    auto& file = filesToArchive[i];
                    if (file.sha256.empty()) {
                        file.sha256 = CryptoHash::ComputeFileSHA256(file.absoluteDiskPath);
                    }
                    uint64_t curHashed = bytesHashed.fetch_add(file.fileSize) + file.fileSize;
                    m_progress.bytesProcessed = curHashed;
                    m_progress.currentFileIndex = std::min<size_t>(i + 1, filesToArchive.size());
                    if (totalSourceBytes > 0) {
                        m_progress.percent = 0.05 + 0.20 * std::min<double>((double)curHashed / (double)totalSourceBytes, 1.0);
                    }
                }
            });
        }

        for (auto& w : workers) {
            if (w.joinable()) w.join();
        }
    }
    m_progress.percent = 0.25;

    // Update full snapshot with verified hashes
    for (auto& sFile : fullSnapshotFiles) {
        for (const auto& aFile : filesToArchive) {
            if (sFile.relativePath == aFile.relativePath) {
                sFile.sha256 = aFile.sha256;
                break;
            }
        }
    }

    // Step 3: Build Manifest
    std::string backupId = Catalog::GenerateBackupId();
    BackupManifest manifest;
    manifest.backupId = backupId;
    manifest.profileName = config.profileName;
    manifest.backupType = config.backupType;
    manifest.parentBackupId = parentBackupId;
    manifest.timestampIso = Catalog::GetCurrentTimestampIso();
    manifest.timestampEpoch = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    for (const auto& p : config.sourcePaths) {
        manifest.sourceRoots.push_back(p.string());
    }
    manifest.compressionLevel = config.compressionLevel;
    manifest.isEncrypted = config.enableEncryption;
    manifest.totalOriginalBytes = totalSourceBytes;
    manifest.files = fullSnapshotFiles;

    // Step 4: Prepare Archive Path
    std::string safeName = config.profileName;
    std::replace_if(safeName.begin(), safeName.end(), [](char c) { return c == ' ' || c == ':' || c == '/' || c == '\\'; }, '_');
    std::string filename = safeName + "_" + backupId + ".pdi";
    std::filesystem::path archivePath = config.destinationDirectory / filename;
    manifest.destinationArchive = archivePath.string();

    // Prepare list for Compressor
    std::vector<std::pair<std::string, std::filesystem::path>> archiveFilesList;
    for (const auto& f : filesToArchive) {
        archiveFilesList.push_back({f.relativePath, f.absoluteDiskPath});
    }

    m_progress.status = TaskStatus::BackingUp;

    // Progress lambda for Compressor (25% -> 90%)
    auto progressCallback = [&](size_t currentIdx, size_t total, uint64_t bytesDone, uint64_t totalBytesCount, const std::string& curMsg) -> bool {
        while (m_progress.isPaused.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            if (m_progress.cancelRequested.load()) return false;
        }

        if (m_progress.cancelRequested.load()) {
            return false;
        }

        m_progress.currentFileIndex = currentIdx;
        m_progress.bytesProcessed = bytesDone;

        if (curMsg.find("Compressing payload") != std::string::npos) {
            double lzmaFrac = (totalBytesCount > 0) ? std::min<double>(1.0, (double)bytesDone / (double)totalBytesCount) : 1.0;
            m_progress.percent = 0.60 + 0.28 * lzmaFrac;
        } else if (curMsg.find("Writing Preserve Data") != std::string::npos) {
            m_progress.percent = 0.92;
        } else if (totalBytesCount > 0) {
            double fraction = (double)bytesDone / (double)totalBytesCount;
            m_progress.percent = 0.25 + 0.35 * std::min<double>(fraction, 1.0);
        } else if (total > 0) {
            double fraction = (double)currentIdx / (double)total;
            m_progress.percent = 0.25 + 0.35 * std::min<double>(fraction, 1.0);
        }

        auto nowEpoch = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        int64_t curElapsedMs = nowEpoch - m_progress.startEpochMs.load();
        if (curElapsedMs < 0) curElapsedMs = 0;
        m_progress.elapsedMs = curElapsedMs;
        m_progress.elapsedSec = (curElapsedMs + 500) / 1000;

        double elapsedSecs = (double)curElapsedMs / 1000.0;
        if (elapsedSecs > 0.2 && bytesDone > 0) {
            double speed = ((double)bytesDone / (1024.0 * 1024.0)) / elapsedSecs;
            m_progress.speedMBs = speed;

            if (speed > 0.01 && totalBytesCount > bytesDone) {
                double remainingBytes = (double)(totalBytesCount - bytesDone);
                m_progress.remainingSec = (int64_t)(remainingBytes / (speed * 1024.0 * 1024.0));
            }
        }

        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.currentFileName = curMsg;
            m_progress.statusMessage = curMsg;
        }

        return true;
    };

    std::string manifestJson = Catalog::ToJson(manifest);
    bool archiveCreated = Compressor::CreateArchive(
        archivePath,
        archiveFilesList,
        config.compressionLevel,
        manifestJson,
        progressCallback
    );

    if (!archiveCreated || m_progress.cancelRequested.load()) {
        m_progress.status = m_progress.cancelRequested.load() ? TaskStatus::Cancelled : TaskStatus::Failed;
        m_progress.isRunning = false;
        std::string err = m_progress.cancelRequested.load() ? "Backup cancelled by user" : "Failed to create archive file";
        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.errorMessage = err;
        }
        if (onComplete) onComplete(false, err);
        return;
    }

    // Step 5: If encryption enabled, encrypt archive file (90% -> 96%)
    if (config.enableEncryption && !config.encryptionPassword.empty()) {
        m_progress.percent = 0.92;
        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.statusMessage = "Encrypting backup archive with AES-256-CBC...";
        }

        std::ifstream inFile(archivePath, std::ios::binary);
        std::vector<uint8_t> plainData((std::istreambuf_iterator<char>(inFile)), std::istreambuf_iterator<char>());
        inFile.close();

        std::vector<uint8_t> cipherData;
        if (CryptoHash::EncryptAES256(plainData, config.encryptionPassword, cipherData)) {
            std::ofstream outFile(archivePath, std::ios::binary | std::ios::trunc);
            outFile.write((const char*)cipherData.data(), cipherData.size());
            outFile.close();
        } else {
            m_progress.status = TaskStatus::Failed;
            m_progress.isRunning = false;
            if (onComplete) onComplete(false, "Encryption failed");
            return;
        }
    }

    // Compute final size & duration
    std::error_code ec;
    uint64_t finalArchiveSize = std::filesystem::file_size(archivePath, ec);
    manifest.totalCompressedBytes = finalArchiveSize;

    auto endTime = std::chrono::steady_clock::now();
    uint64_t totalDurationMs = std::chrono::duration_cast<std::chrono::milliseconds>(endTime - startTime).count();
    manifest.durationMs = totalDurationMs;

    m_progress.status = TaskStatus::Completed;
    m_progress.percent = 1.0;
    m_progress.isRunning = false;
    m_progress.currentFileIndex = m_progress.totalFiles.load();
    m_progress.bytesProcessed = totalSourceBytes;
    m_progress.remainingSec = 0;

    auto endEpochNow = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    m_progress.endEpochMs = endEpochNow;
    int64_t finalElapsedMs = endEpochNow - m_progress.startEpochMs.load();
    if (finalElapsedMs < 0) finalElapsedMs = (int64_t)totalDurationMs;
    m_progress.elapsedMs = finalElapsedMs;
    m_progress.elapsedSec = std::max<int64_t>(1, (finalElapsedMs + 500) / 1000);

    std::string successMsg = "Backup completed successfully! (" + FormatBytesHelper(finalArchiveSize) + ")";
    {
        std::lock_guard<std::mutex> lock(m_progress.stringMutex);
        m_progress.createdArchivePath = archivePath.string();
        m_progress.createdManifest = manifest;
        m_progress.statusMessage = successMsg;
    }

    // Record activity in History Log
    LogEvent event;
    event.timestampIso = manifest.timestampIso;
    event.operationType = "Backup (" + std::string(BackupTypeToString(config.backupType)) + ")";
    event.profileName = config.profileName;
    event.archivePath = archivePath.string();
    event.totalFiles = manifest.files.size();
    event.originalBytes = totalSourceBytes;
    event.compressedBytes = finalArchiveSize;
    event.durationMs = totalDurationMs;
    event.isSuccess = true;
    event.details = successMsg;
    ActivityLog::AddEvent(event);

    if (onComplete) {
        onComplete(true, successMsg);
    }
}

} // namespace PreserveData
