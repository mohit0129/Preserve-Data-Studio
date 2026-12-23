#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace PreserveData {

constexpr uint32_t PDSYS_FORMAT_VERSION = 1;
constexpr uint32_t PDSYS_DEFAULT_BLOCK_SIZE = 1024u * 1024u; // 1 MiB

constexpr uint32_t PDSYS_FLAG_ENCRYPTED = 1u << 0;
constexpr uint32_t PDSYS_FLAG_HAS_VSS = 1u << 1;
constexpr uint32_t PDSYS_FLAG_HAS_LEAD_IN = 1u << 2;
constexpr uint32_t PDSYS_FLAG_HAS_GPT_BACKUP = 1u << 3;

constexpr uint32_t PDSYS_BLK_ALL_ZERO = 1u << 0;
constexpr uint32_t PDSYS_BLK_COMPRESSED = 1u << 1;
constexpr uint32_t PDSYS_BLK_ENCRYPTED = 1u << 2;

#pragma pack(push, 1)
struct SysImgHeader {
    char magic[8];               // "PDSYS01\0"
    uint32_t formatVersion;      // PDSYS_FORMAT_VERSION
    uint32_t flags;              // PDSYS_FLAG_*
    uint64_t manifestOffset;
    uint64_t manifestLength;     // stored byte length of manifest JSON (plain or encrypted)
    uint64_t blockIndexOffset;
    uint64_t blockIndexLength;   // blockCount * sizeof(SysImgBlockEntry)
    uint32_t blockSize;          // PDSYS_DEFAULT_BLOCK_SIZE (1 MiB)
    uint32_t blockCount;
    uint64_t leadInOffset;       // raw first 1 MiB (MBR + GPT primary)
    uint64_t leadInLength;
    uint64_t gptBackupOffset;    // raw trailing 34 sectors (GPT backup)
    uint64_t gptBackupLength;
    uint8_t manifestSha256[32];  // SHA-256 of stored manifest bytes
    uint8_t reserved[16];
};

struct SysImgBlockEntry {
    uint32_t partitionIndex;
    uint32_t flags;              // PDSYS_BLK_*
    uint64_t volumeOffset;       // offset relative to partition start
    uint64_t dataOffset;         // offset in .pdi file (0 when allZero)
    uint32_t rawSize;            // uncompressed byte count (<= blockSize)
    uint32_t storedSize;         // stored byte count in .pdi file
    uint8_t rawSha256[32];       // SHA-256 of raw uncompressed bytes
};
#pragma pack(pop)

struct SystemPartitionInfo {
    int diskNumber = 0;
    int partitionNumber = 0;
    std::string driveLetter;       // e.g. "C:" or "" for hidden EFI/MSR/Recovery
    std::string volumeLabel;
    std::string fileSystem;        // "NTFS", "FAT32", "RAW", etc.
    std::string gptTypeGuid;
    std::string partitionGuid;
    std::string volumeGuidPath;    // \\?\Volume{...} (with trailing slash at runtime)
    std::string role;              // "EFI", "MSR", "OS", "Recovery", "Data"
    uint64_t offsetBytes = 0;
    uint64_t sizeBytes = 0;
    uint64_t usedBytes = 0;
    bool isBoot = false;
    bool isSystem = false;
    bool isHidden = false;
    bool isActive = false;
};

struct SystemDiskInfo {
    int diskNumber = 0;
    std::string friendlyName;
    std::string busType;
    std::string partitionStyle;    // "GPT" or "MBR"
    std::string diskGuid;
    uint32_t mbrSignature = 0;
    uint32_t sectorSize = 512;
    uint64_t sizeBytes = 0;
    bool isSystemDisk = false;
    bool isBootDisk = false;
    bool isReadOnly = false;
    std::vector<SystemPartitionInfo> partitions;
};

struct SystemBackupPlan {
    bool success = false;
    bool isWinPE = false;
    bool isElevated = false;
    std::string errorMessage;
    std::string osCaption;
    std::string osVersion;
    SystemDiskInfo osDisk;
    std::vector<SystemPartitionInfo> systemPartitions;
    uint64_t totalRawBytes = 0;
    uint64_t estimatedUsedBytes = 0;
};

struct SystemImageManifestInfo {
    bool success = false;
    bool isSystemImage = false;
    bool isEncrypted = false;
    bool requiresPassword = false;
    bool hasVssSnapshot = false;
    std::string errorMessage;
    std::string backupId;
    std::string profileName;
    std::string backupMode;        // "system", "disk", "partition"
    std::string timestampIso;
    std::string osCaption;
    std::string sourceDiskStyle;   // "GPT" or "MBR"
    int sourceDiskNumber = 0;
    uint64_t sourceDiskSizeBytes = 0;
    uint32_t sectorSize = 512;
    int compressionLevel = 2;
    uint32_t blockSize = PDSYS_DEFAULT_BLOCK_SIZE;
    uint32_t blockCount = 0;
    uint64_t totalRawBytes = 0;
    uint64_t totalStoredBytes = 0;
    uint64_t skippedZeroBytes = 0;
    std::vector<SystemPartitionInfo> partitions;
};

struct SystemImageVerifyResult {
    bool success = false;
    bool isEncrypted = false;
    bool wrongPassword = false;
    uint32_t totalBlocks = 0;
    uint32_t verifiedBlocks = 0;
    uint32_t zeroBlocks = 0;
    uint32_t corruptedBlocks = 0;
    uint64_t totalRawBytes = 0;
    std::string summaryMessage;
    SystemImageManifestInfo manifest;
};

struct SystemImageProgress {
    std::atomic<bool> isRunning{false};
    std::atomic<bool> isFinished{false};
    std::atomic<bool> isSuccess{false};
    std::atomic<bool> cancelRequested{false};
    std::atomic<double> percent{0.0};
    std::atomic<uint64_t> bytesRead{0};
    std::atomic<uint64_t> bytesWritten{0};
    std::atomic<uint64_t> totalBytes{0};
    std::atomic<uint64_t> skippedZeroBytes{0};
    std::atomic<double> speedMBs{0.0};
    std::atomic<uint32_t> blocksDone{0};
    std::atomic<uint32_t> blocksTotal{0};
    mutable std::mutex msgMutex;
    std::string operationName;
    std::string statusMessage;
    std::string errorMessage;
    std::string outputPath;
};

struct RawSourcePartition {
    SystemPartitionInfo info;
    std::filesystem::path backingFile; // Used for deterministic unit tests or direct files
    std::string rawDevicePath;         // e.g. \\?\GLOBALROOT\Device\HarddiskVolumeShadowCopyN or \\.\PhysicalDriveN
    uint64_t deviceBaseOffset = 0;     // Offset within rawDevicePath (0 for VSS volume, info.offsetBytes for PhysicalDrive)
};

class SystemImageEngine {
public:
    static SystemImageEngine& Instance();
    ~SystemImageEngine();

    static bool IsSystemImageFile(const std::filesystem::path& path);
    static bool IsRunningInWinPE();
    static std::string DetectPartitionRole(const SystemPartitionInfo& p);

    static std::vector<SystemDiskInfo> EnumerateDisksAndPartitions();
    static SystemBackupPlan BuildSystemBackupPlan();
    static SystemImageManifestInfo ReadImageManifest(
        const std::filesystem::path& imagePath,
        const std::string& password = ""
    );
    static SystemImageVerifyResult VerifySystemImage(
        const std::filesystem::path& imagePath,
        const std::string& password = "",
        std::function<void(double, const std::string&)> onProgress = nullptr
    );

    // Core testable block-imaging primitives (used by live jobs & unit tests)
    static bool CreateImageFromSources(
        const SystemImageManifestInfo& metaTemplate,
        const std::vector<RawSourcePartition>& sources,
        const std::vector<uint8_t>& leadInBytes,
        const std::vector<uint8_t>& gptBackupBytes,
        const std::filesystem::path& outputPath,
        int compressionLevel,
        bool encrypt,
        const std::string& password,
        SystemImageProgress* progress,
        std::string& outError
    );

    static bool RestorePartitionFromImageToFile(
        const std::filesystem::path& imagePath,
        const std::string& password,
        uint32_t partitionIndex,
        const std::filesystem::path& targetPath,
        uint64_t targetOffset,
        bool verifySha256,
        SystemImageProgress* progress,
        std::string& outError
    );

    // Async live operations
    bool StartSystemBackup(
        const std::filesystem::path& outputPath,
        const std::string& profileName,
        int compressionLevel,
        bool encrypt,
        const std::string& password,
        std::string& outError
    );

    bool StartDiskPartitionBackup(
        int diskNumber,
        const std::vector<int>& partitionNumbers,
        const std::filesystem::path& outputPath,
        const std::string& profileName,
        int compressionLevel,
        bool encrypt,
        const std::string& password,
        std::string& outError
    );

    bool StartRestoreImage(
        const std::filesystem::path& imagePath,
        const std::string& password,
        int targetDiskNumber,
        int sourcePartitionIndexOrMinus1,
        const std::string& targetPartitionDriveOrEmpty,
        bool repairBootWithBcdboot,
        std::string& outError
    );

    void RequestCancel();
    void ResetProgress();
    bool IsBusy() const { return m_progress.isRunning.load(); }
    std::string GetProgressJson() const;
    static std::string DisksToJson(const std::vector<SystemDiskInfo>& disks);
    static std::string PlanToJson(const SystemBackupPlan& plan);
    static std::string ManifestToJson(const SystemImageManifestInfo& m);
    static std::string VerifyToJson(const SystemImageVerifyResult& v);

private:
    SystemImageEngine() = default;
    void JoinWorkerIfDone();

    SystemImageProgress m_progress;
    std::thread m_worker;
    std::mutex m_workerMutex;
};

} // namespace PreserveData
