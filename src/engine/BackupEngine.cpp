#include "BackupEngine.hpp"
#include "AppSettings.hpp"
#include "CryptoHash.hpp"
#include "ActivityLog.hpp"
#include <chrono>
#include <fstream>
#include <iostream>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <unordered_map>

namespace PreserveData {

static std::string FormatBytesHelper(uint64_t bytes) {
    const char* suffixes[] = {"B", "KB", "MB", "GB", "TB"};
    int s = 0;
    double count = static_cast<double>(bytes);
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
    m_progress.TogglePause();
}

bool BackupEngine::StartBackup(const BackupConfig& config, std::function<void(bool, const std::string&)> onComplete) {
    if (m_progress.isRunning.load()) {
        return false;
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
        if (Compressor::ReadManifestFromArchive(config.parentBackupArchivePath, parentJson, config.encryptionPassword)) {
            if (Catalog::FromJson(parentJson, parentManifest)) {
                parentBackupId = parentManifest.backupId;
                Catalog::ComputeDelta(liveScan, parentManifest, config.backupType, filesToArchive, fullSnapshotFiles);
            }
        }
    }

    if (config.backupType == BackupType::Full || (filesToArchive.empty() && parentBackupId.empty())) {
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

    // Step 2: Build initial manifest & launch single-pass parallel read/SHA-256/FastCDC/compression/streaming-crypto
    std::string backupId = Catalog::GenerateBackupId();
    BackupManifest manifest;
    manifest.backupId = backupId;
    manifest.profileName = config.profileName;
    manifest.backupType = config.backupType;
    manifest.parentBackupId = parentBackupId;
    manifest.parentArchivePath = PathToUtf8(config.parentBackupArchivePath);
    manifest.timestampIso = Catalog::GetCurrentTimestampIso();
    manifest.timestampEpoch = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    for (const auto& p : config.sourcePaths) {
        manifest.sourceRoots.push_back(PathToUtf8(p));
    }
    manifest.compressionLevel = config.compressionLevel;
    manifest.isEncrypted = config.enableEncryption;
    manifest.totalOriginalBytes = totalSourceBytes;
    manifest.files = std::move(fullSnapshotFiles);

    std::string safeName = config.profileName;
    if (safeName.empty()) safeName = "Backup";
    std::replace_if(
        safeName.begin(), safeName.end(),
        [](unsigned char c) {
            return c < 32 || c == ' ' || c == '<' || c == '>' || c == ':' ||
                   c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*';
        },
        '_');
    while (!safeName.empty() && (safeName.back() == '.' || safeName.back() == '_')) {
        safeName.pop_back();
    }
    if (safeName.empty()) safeName = "Backup";
    std::string filename = safeName + "_" + backupId + ".pdi";
    std::filesystem::path archivePath = config.destinationDirectory / Utf8ToPath(filename);
    manifest.destinationArchive = PathToUtf8(archivePath);

    std::vector<std::pair<std::string, std::filesystem::path>> archiveFilesList;
    archiveFilesList.reserve(filesToArchive.size());
    for (const auto& f : filesToArchive) {
        archiveFilesList.emplace_back(f.relativePath, Utf8ToPath(f.absoluteDiskPath));
    }

    m_progress.status = TaskStatus::BackingUp;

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

        if (curMsg.find("Writing Preserve Data") != std::string::npos) {
            m_progress.percent = 0.97;
        } else if (totalBytesCount > 0) {
            double fraction = static_cast<double>(bytesDone) / static_cast<double>(totalBytesCount);
            m_progress.percent = 0.03 + 0.94 * std::min<double>(fraction, 1.0);
        } else if (total > 0) {
            double fraction = static_cast<double>(currentIdx) / static_cast<double>(total);
            m_progress.percent = 0.03 + 0.94 * std::min<double>(fraction, 1.0);
        }

        int64_t curElapsedMs = m_progress.GetActiveElapsedMs();
        m_progress.elapsedMs = curElapsedMs;
        m_progress.elapsedSec = (curElapsedMs + 500) / 1000;

        double elapsedSecs = static_cast<double>(curElapsedMs) / 1000.0;
        if (elapsedSecs > 0.15 && bytesDone > 0) {
            double speed = (static_cast<double>(bytesDone) / (1024.0 * 1024.0)) / elapsedSecs;
            m_progress.speedMBs = speed;
            if (speed > 0.01 && totalBytesCount > bytesDone) {
                double remainingBytes = static_cast<double>(totalBytesCount - bytesDone);
                m_progress.remainingSec = static_cast<int64_t>(remainingBytes / (speed * 1024.0 * 1024.0));
            }
        }

        {
            std::lock_guard<std::mutex> lock(m_progress.stringMutex);
            m_progress.currentFileName = curMsg;
            m_progress.statusMessage = curMsg;
        }

        return true;
    };

    ArchiveCreateOptions createOpts;
    createOpts.level = config.compressionLevel;
    createOpts.threadPoolCores = AppSettings::Instance().Get().threadPoolCores;
    createOpts.externalPause = &m_progress.isPaused;
    createOpts.externalCancel = &m_progress.cancelRequested;
    if (config.enableEncryption && !config.encryptionPassword.empty()) {
        createOpts.encryptionPassword = config.encryptionPassword;
    }

    bool archiveCreated = Compressor::CreateArchiveEx(
        archivePath,
        archiveFilesList,
        createOpts,
        manifest,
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

    std::error_code ec;
    uint64_t finalArchiveSize = std::filesystem::file_size(archivePath, ec);
    manifest.totalCompressedBytes = finalArchiveSize;

    int64_t finalElapsedMs = m_progress.GetActiveElapsedMs();
    uint64_t totalDurationMs = static_cast<uint64_t>(std::max<int64_t>(1, finalElapsedMs));
    manifest.durationMs = totalDurationMs;

    m_progress.endEpochMs = TaskProgress::NowSteadyMs();
    m_progress.elapsedMs = finalElapsedMs;
    m_progress.elapsedSec = std::max<int64_t>(1, (finalElapsedMs + 500) / 1000);
    if (finalElapsedMs > 0 && totalSourceBytes > 0) {
        m_progress.speedMBs = (static_cast<double>(totalSourceBytes) / (1024.0 * 1024.0)) / (static_cast<double>(finalElapsedMs) / 1000.0);
    }
    m_progress.percent = 1.0;
    m_progress.currentFileIndex = m_progress.totalFiles.load();
    m_progress.bytesProcessed = totalSourceBytes;
    m_progress.remainingSec = 0;
    m_progress.isPaused = false;
    m_progress.status = TaskStatus::Completed;
    m_progress.isRunning = false;

    std::string successMsg = "Backup completed successfully! (" + FormatBytesHelper(finalArchiveSize) + ")";
    {
        std::lock_guard<std::mutex> lock(m_progress.stringMutex);
        m_progress.createdArchivePath = PathToUtf8(archivePath);
        m_progress.createdManifest = manifest;
        m_progress.statusMessage = successMsg;
    }

    LogEvent event;
    event.timestampIso = manifest.timestampIso;
    event.operationType = "Backup (" + std::string(BackupTypeToString(config.backupType)) + ")";
    event.profileName = config.profileName;
    event.archivePath = PathToUtf8(archivePath);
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
