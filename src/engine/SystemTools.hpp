#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace PreserveData {

class TaskScheduler;

struct ToolActionResult {
    bool success = false;
    bool usedElevation = false;
    bool cancelled = false;
    int exitCode = 0;
    std::string summary;
    std::string outputPath;
    std::string consoleOutput;
    uint64_t bytesProcessed = 0;
    size_t itemsProcessed = 0;
};

struct MountedImageInfo {
    std::string id;
    std::string driveLetter;   // e.g. "Z:"
    std::string archivePath;
    std::string backingDir;
    std::string mountedAtIso;
    size_t fileCount = 0;
    uint64_t totalBytes = 0;
    bool isActiveInOs = false;
};

struct ArchiveCatalogItem {
    std::string archivePath;
    std::string fileName;
    std::string formatLabel;   // "PDSEAL01", "PDCRYPT02", "PDSIMG", "ZIP"
    uint64_t fileSize = 0;
    int64_t modifiedEpoch = 0;
    std::string modifiedIso;
    bool isEncrypted = false;
    bool isSealed = false;
    bool isChainParent = false;
    std::string profileName;
};

struct BootEntryInfo {
    std::string identifier;
    std::string description;
    std::string device;
    std::string path;
    bool isCurrent = false;
    bool isPreserveRecovery = false;
};

struct BootMenuStatus {
    bool isElevated = false;
    bool querySucceeded = false;
    bool winreAvailable = false;
    std::string winreLocation;
    std::vector<BootEntryInfo> entries;
    std::string rawOutput;
};

struct PhysicalDiskInfo {
    int diskNumber = 0;
    std::string friendlyName;
    std::string partitionStyle; // "MBR", "GPT", "RAW"
    std::string busType;
    uint64_t sizeBytes = 0;
    std::string healthStatus;
    bool isBoot = false;
    bool isSystem = false;
    bool isReadOnly = false;
};

struct MbrPartitionEntry {
    int slot = 0;
    bool bootable = false;
    uint8_t partitionType = 0;
    uint32_t startLba = 0;
    uint32_t sectorCount = 0;
    uint64_t sizeBytes = 0;
};

struct MbrInspectResult {
    bool success = false;
    int diskNumber = 0;
    bool validSignature = false;
    uint16_t bootSignature = 0;
    bool isGptProtective = false;
    std::vector<MbrPartitionEntry> partitions;
    std::string message;
};

struct ServiceHealthItem {
    std::string serviceName;
    std::string displayName;
    std::string state;
    std::string startType;
    bool running = false;
};

struct VssWriterItem {
    std::string writerName;
    std::string writerId;
    std::string state;
    std::string lastError;
    bool healthy = false;
};

struct VssDiagnosticStatus {
    bool isElevated = false;
    bool writersQueried = false;
    std::vector<ServiceHealthItem> services;
    std::vector<VssWriterItem> writers;
    std::string rawOutput;
};

struct WmiDiagnosticStatus {
    bool isElevated = false;
    bool serviceRunning = false;
    bool repositoryConsistent = false;
    bool verifyAccessDenied = false;
    bool cimQueryOk = false;
    ServiceHealthItem service;
    std::string osCaption;
    std::string rawOutput;
};

struct NetAdapterInfo {
    std::string name;
    std::string ipAddress;
    bool isLoopback = false;
};

struct PxeServerStatus {
    bool running = false;
    std::string bindIp;
    int tftpPort = 69;
    int dhcpPort = 4011;
    bool proxyDhcpEnabled = true;
    std::string bootRootDir;
    std::string bootFileName;
    uint64_t tftpRequests = 0;
    uint64_t dhcpOffers = 0;
    uint64_t bytesServed = 0;
    std::string lastClientIp;
    std::string lastRequestedFile;
    std::string lastError;
    std::vector<std::string> recentLogs;
};

struct ToolOperationProgress {
    std::atomic<bool> isRunning{false};
    std::atomic<bool> cancelRequested{false};
    std::atomic<double> percent{0.0};
    std::atomic<uint64_t> bytesDone{0};
    std::atomic<uint64_t> bytesTotal{0};
    std::atomic<double> speedMBs{0.0};
    mutable std::mutex msgMutex;
    std::string operationName;
    std::string statusMessage;
    std::string resultJson;
};

class SystemTools {
public:
    static SystemTools& Instance();

    ~SystemTools();

    // Privilege & Log helpers
    static bool IsProcessElevated();
    static std::string GetToolLogsDirectory();
    static void AppendToolLog(const std::string& category, const std::string& message);
    static std::string ReadToolLogText(size_t maxLines = 400);
    static std::string ReadDiagnosticsLogText(size_t maxLines = 400);
    static bool ClearToolLogs();
    static bool ExportCombinedLogs(const std::filesystem::path& destPath);

    // 1. Emergency Disk (Portable USB/Folder rescue kit or pure-C++ ISO-9660 image)
    static BootMenuStatus QueryWinREAndBootStatus(bool attemptElevationIfNeeded = false);
    static bool BuildIso9660Image(
        const std::filesystem::path& sourceDir,
        const std::filesystem::path& outIsoPath,
        const std::string& volumeLabel,
        std::string& outError
    );
    static ToolActionResult CreateEmergencyMedia(
        const std::filesystem::path& appExeDir,
        const std::filesystem::path& targetPath,
        bool asIsoImage,
        bool includeWinRE
    );

    // 2. Add / Manage Windows Boot Menu (BCD)
    static ToolActionResult AddRecoveryBootEntry(
        const std::string& entryTitle,
        int timeoutSeconds,
        const std::filesystem::path& bcdBackupDir
    );
    static ToolActionResult RemoveBootEntry(
        const std::string& identifier,
        const std::filesystem::path& bcdBackupDir
    );

    // 3. Import / Export Scheduled Tasks
    static ToolActionResult ExportTasksToFile(TaskScheduler* scheduler, const std::filesystem::path& destPath, const std::vector<std::string>& profileIds = {});
    static std::string InspectTasksFileJson(const std::filesystem::path& srcPath);
    static ToolActionResult ImportTasksFromFile(TaskScheduler* scheduler, const std::filesystem::path& srcPath, bool overwriteExisting);

    // 4. Mount / Unmount Archive Image as Windows Virtual Drive (DefineDosDeviceW)
    static std::vector<std::string> GetAvailableDriveLetters();
    static std::vector<MountedImageInfo> ListMountedArchives();
    static ToolActionResult MountArchive(
        const std::filesystem::path& archivePath,
        const std::string& driveLetter,
        const std::string& password = ""
    );
    static ToolActionResult UnmountArchive(const std::string& driveLetterOrId);

    // 5. Merge Multiple Archives into a Single Consolidated .pdi (PDSEAL01 / PDCRYPT02)
    static ToolActionResult MergeArchives(
        const std::vector<std::filesystem::path>& inputArchives,
        const std::vector<std::string>& passwords,
        const std::filesystem::path& outputArchivePath,
        const std::string& profileName,
        int compressionLevel,
        bool enableEncryption,
        const std::string& outputPassword,
        bool honorDeletions
    );

    // 6. Delete / Shred Image Catalog
    static std::vector<ArchiveCatalogItem> ScanArchiveCatalog(const std::vector<std::filesystem::path>& directories);
    static ToolActionResult DeleteArchive(const std::filesystem::path& archivePath, bool permanentShred);

    // 7. Storage Path Management & Cache Maintenance
    static ToolActionResult MigrateVaultDirectory(const std::filesystem::path& oldDir, const std::filesystem::path& newDir, bool moveFiles);
    static ToolActionResult BatchUpdateProfileDestinations(TaskScheduler* scheduler, const std::vector<std::string>& profileIds, const std::filesystem::path& newDest);
    static uint64_t MeasureTempCacheBytes();
    static ToolActionResult CleanOrphanTempCache();

    // 8. Wipe Drive / Wipe Free Space / Secure Folder Wipe
    ToolActionResult StartWipeFreeSpace(const std::string& driveRoot, int passes);
    ToolActionResult WipeFolderSecurely(const std::filesystem::path& folderPath, int passes, ToolOperationProgress* progressOut = nullptr);
    static ToolActionResult FormatRemovableDrive(const std::string& driveLetter, const std::string& fileSystem, const std::string& volumeLabel, bool quickFormat);
    ToolOperationProgress& GetAsyncToolProgress() { return m_asyncProgress; }
    void RequestCancelAsyncTool() { m_asyncProgress.cancelRequested = true; }

    // 9. Disk Partition Style & Rebuild MBR
    static std::vector<PhysicalDiskInfo> EnumeratePhysicalDisks();
    static MbrInspectResult InspectDiskMbrSector(int diskNumber, bool attemptElevationIfNeeded = false);
    static ToolActionResult BackupDiskMbrSector(int diskNumber, const std::filesystem::path& outBinPath);
    static ToolActionResult RepairDriveMbrAndBootSector(const std::string& driveLetter, int diskNumber, const std::filesystem::path& backupDir);

    // 10. Repair VSS
    static VssDiagnosticStatus QueryVssStatus(bool attemptElevatedWriterQuery = false);
    static ToolActionResult RepairVssService(bool reregisterComDlls);

    // 11. Repair WMI
    static WmiDiagnosticStatus QueryWmiStatus(bool attemptElevationIfNeeded = false);
    static ToolActionResult RepairWmiRepository(bool deepReset);

    // 12. Real UDP PXE (ProxyDHCP + RFC 1350/2348 TFTP) Server
    static std::vector<NetAdapterInfo> GetNetworkAdapters();
    bool StartPxeServer(
        const std::string& bindIp,
        int tftpPort,
        int dhcpPort,
        bool enableProxyDhcp,
        const std::filesystem::path& bootRootDir,
        const std::string& bootFileName,
        std::string& outError
    );
    void StopPxeServer();
    PxeServerStatus GetPxeStatus() const;
    static ToolActionResult ConfigurePxeFirewallRules(int tftpPort, int dhcpPort);

    // Generic elevated command runner (captures stdout + exit code via UAC if needed)
    static ToolActionResult RunCommandScript(const std::wstring& commandLine, bool requireAdmin, uint32_t timeoutMs = 90000);

private:
    SystemTools() = default;

    void PxeTftpWorker();
    void PxeDhcpWorker();
    void PushPxeLog(const std::string& msg);

    ToolOperationProgress m_asyncProgress;
    std::thread m_wipeThread;

    mutable std::mutex m_pxeMutex;
    std::atomic<bool> m_pxeRunning{false};
    std::string m_pxeBindIp = "0.0.0.0";
    int m_pxeTftpPort = 69;
    int m_pxeDhcpPort = 4011;
    bool m_pxeProxyDhcp = true;
    std::filesystem::path m_pxeBootRoot;
    std::string m_pxeBootFile = "boot\\x64\\wdsmgfw.efi";
    uint64_t m_pxeTftpSocket = ~0ULL;
    uint64_t m_pxeDhcpSocket = ~0ULL;
    std::thread m_pxeTftpThread;
    std::thread m_pxeDhcpThread;
    std::atomic<uint64_t> m_pxeRequests{0};
    std::atomic<uint64_t> m_pxeOffers{0};
    std::atomic<uint64_t> m_pxeBytesServed{0};
    std::atomic<int> m_activeTftpWorkers{0};
    std::string m_pxeLastClient;
    std::string m_pxeLastFile;
    std::string m_pxeLastError;
    std::vector<std::string> m_pxeLogs;
};

} // namespace PreserveData
