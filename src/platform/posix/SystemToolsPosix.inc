// POSIX (Linux & macOS) implementation of SystemTools.

#include "../../engine/SystemTools.hpp"
#include "../../engine/ActivityLog.hpp"
#include "../../engine/AppSettings.hpp"
#include "../../engine/Catalog.hpp"
#include "../../engine/Compressor.hpp"
#include "../../engine/CryptoHash.hpp"
#include "../../engine/ExtData.hpp"
#include "../../engine/PlatformCompat.hpp"
#include "../../engine/SystemImageEngine.hpp"
#include "../../engine/TaskScheduler.hpp"

#include "../../../third_party/json/json.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <openssl/rand.h>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

namespace PreserveData {

namespace {

std::vector<MountedImageInfo> g_mounts;
std::mutex g_mountMutex;

std::string RunPosixCmd(const std::string& cmd, int& outExit) {
    FILE* fp = popen(cmd.c_str(), "r");
    if (!fp) {
        outExit = -1;
        return {};
    }
    std::string out;
    char buf[4096];
    while (size_t n = fread(buf, 1, sizeof(buf), fp)) out.append(buf, n);
    outExit = pclose(fp);
    return out;
}

bool ShredFilePosix(const std::filesystem::path& path, int passes) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) {
        return false;
    }
    uint64_t fSize = std::filesystem::file_size(path, ec);
    int actualPasses = std::max(1, std::min(passes, 7));
    std::vector<uint8_t> buf(65536);

    for (int p = 0; p < actualPasses; ++p) {
        std::fstream f(path, std::ios::binary | std::ios::in | std::ios::out);
        if (!f.is_open()) return false;
        uint64_t rem = fSize;
        while (rem > 0) {
            size_t step = static_cast<size_t>(std::min<uint64_t>(rem, buf.size()));
            if (p + 1 == actualPasses) std::fill(buf.begin(), buf.begin() + step, 0);
            else RAND_bytes(buf.data(), static_cast<int>(step));
            f.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(step));
            rem -= step;
        }
        f.flush();
    }
    return std::filesystem::remove(path, ec);
}

} // namespace

SystemTools& SystemTools::Instance() {
    static SystemTools inst;
    return inst;
}

SystemTools::~SystemTools() {
    StopPxeServer();
    m_asyncProgress.cancelRequested = true;
    if (m_wipeThread.joinable()) m_wipeThread.join();
}

bool SystemTools::IsProcessElevated() {
    return Platform::IsProcessElevated();
}

std::string SystemTools::GetToolLogsDirectory() {
    auto dir = Platform::GetAppDataDirectory() / "logs";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir.string();
}

void SystemTools::AppendToolLog(const std::string& category, const std::string& message) {
    auto path = std::filesystem::path(GetToolLogsDirectory()) / "tools.log";
    std::ofstream out(path, std::ios::app);
    if (!out.is_open()) return;
    out << "[" << Catalog::GetCurrentTimestampIso() << "] [" << category << "] " << message << "\n";
}

std::string SystemTools::ReadToolLogText(size_t maxLines) {
    auto path = std::filesystem::path(GetToolLogsDirectory()) / "tools.log";
    std::ifstream in(path);
    if (!in.is_open()) return "No tool logs recorded yet.";
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(std::move(line));
    size_t start = lines.size() > maxLines ? (lines.size() - maxLines) : 0;
    std::ostringstream oss;
    for (size_t i = start; i < lines.size(); ++i) oss << lines[i] << "\n";
    return oss.str();
}

std::string SystemTools::ReadDiagnosticsLogText(size_t) {
    return ReadToolLogText(400);
}

bool SystemTools::ClearToolLogs() {
    std::error_code ec;
    std::filesystem::remove(std::filesystem::path(GetToolLogsDirectory()) / "tools.log", ec);
    return !ec;
}

bool SystemTools::ExportCombinedLogs(const std::filesystem::path& destPath) {
    std::ofstream out(destPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    out << ReadToolLogText(2000);
    return out.good();
}

BootMenuStatus SystemTools::QueryWinREAndBootStatus(bool) {
    BootMenuStatus st;
    st.isElevated = IsProcessElevated();
    st.querySucceeded = false;
#ifdef __APPLE__
    st.rawOutput = "macOS uses Apple Startup Manager / RecoveryOS (Windows BCD is not applicable).";
#else
    int rc = 0;
    st.rawOutput = RunPosixCmd("grep -E '^menuentry ' /boot/grub/grub.cfg 2>/dev/null || echo 'GRUB config not readable (requires root or non-GRUB bootloader).'", rc);
    st.querySucceeded = (rc == 0);
#endif
    return st;
}

bool SystemTools::BuildIso9660Image(const std::filesystem::path& sourceDir, const std::filesystem::path& outIsoPath, const std::string& volumeLabel, std::string& outError) {
    int rc = 0;
#ifdef __APPLE__
    std::string cmd = "hdiutil makehybrid -o " + Platform::ShellEscapeSingleQuoted(outIsoPath.string()) +
        " -iso -joliet -default-volume-name " + Platform::ShellEscapeSingleQuoted(volumeLabel.empty() ? "PRESERVE_RESCUE" : volumeLabel) +
        " " + Platform::ShellEscapeSingleQuoted(sourceDir.string()) + " 2>&1";
#else
    std::string cmd = "(command -v xorriso >/dev/null && xorriso -as mkisofs -o " + Platform::ShellEscapeSingleQuoted(outIsoPath.string()) +
        " -V " + Platform::ShellEscapeSingleQuoted(volumeLabel.empty() ? "PRESERVE_RESCUE" : volumeLabel) +
        " -r -J " + Platform::ShellEscapeSingleQuoted(sourceDir.string()) +
        ") || (command -v genisoimage >/dev/null && genisoimage -o " + Platform::ShellEscapeSingleQuoted(outIsoPath.string()) +
        " -V " + Platform::ShellEscapeSingleQuoted(volumeLabel.empty() ? "PRESERVE_RESCUE" : volumeLabel) +
        " -r -J " + Platform::ShellEscapeSingleQuoted(sourceDir.string()) + ") 2>&1";
#endif
    std::string out = RunPosixCmd(cmd, rc);
    if (rc != 0) {
        outError = out.empty() ? "Failed to create ISO image (install xorriso/genisoimage on Linux)." : out;
        return false;
    }
    return true;
}

ToolActionResult SystemTools::CreateEmergencyMedia(const std::filesystem::path& appExeDir, const std::filesystem::path& targetPath, bool asIsoImage, bool) {
    ToolActionResult res;
    std::error_code ec;
    auto stage = Platform::GetAppDataDirectory() / "rescue_stage";
    std::filesystem::remove_all(stage, ec);
    std::filesystem::create_directories(stage, ec);
    std::ofstream info(stage / "README.txt");
    info << "Preserve Data Studio Rescue Media\nSource: " << appExeDir.string() << "\n";
    info.close();

    if (asIsoImage) {
        std::string err;
        res.success = BuildIso9660Image(stage, targetPath, "PRESERVE_RESCUE", err);
        res.summary = res.success ? ("Created rescue ISO: " + targetPath.string()) : err;
        res.outputPath = targetPath.string();
    } else {
        std::filesystem::create_directories(targetPath, ec);
        std::filesystem::copy(stage, targetPath, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
        res.success = !ec;
        res.summary = res.success ? ("Created portable rescue folder: " + targetPath.string()) : ec.message();
        res.outputPath = targetPath.string();
    }
    std::filesystem::remove_all(stage, ec);
    AppendToolLog("EmergencyMedia", res.summary);
    return res;
}

ToolActionResult SystemTools::AddRecoveryBootEntry(const std::string&, int, const std::filesystem::path&) {
    return {false, IsProcessElevated(), false, -1, "Windows BCD boot menu editing is not supported on Linux/macOS.", "", "", 0, 0};
}

ToolActionResult SystemTools::RemoveBootEntry(const std::string&, const std::filesystem::path&) {
    return {false, IsProcessElevated(), false, -1, "Windows BCD boot menu editing is not supported on Linux/macOS.", "", "", 0, 0};
}

ToolActionResult SystemTools::ExportTasksToFile(TaskScheduler* scheduler, const std::filesystem::path& destPath, const std::vector<std::string>& profileIds) {
    ToolActionResult res;
    if (!scheduler) {
        res.summary = "Scheduler unavailable.";
        return res;
    }
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& p : scheduler->GetProfiles()) {
        if (!profileIds.empty() && std::find(profileIds.begin(), profileIds.end(), p.id) == profileIds.end()) continue;
        arr.push_back({
            {"id", p.id}, {"name", p.name}, {"sourcePaths", p.sourcePaths},
            {"destinationDirectory", p.destinationDirectory},
            {"backupType", BackupTypeToString(p.backupType)},
            {"compressionLevel", static_cast<int>(p.compressionLevel)},
            {"excludePatterns", p.excludePatterns},
            {"enableEncryption", p.enableEncryption},
            {"scheduleEnabled", p.scheduleEnabled},
            {"scheduleIntervalMinutes", p.scheduleIntervalMinutes},
        });
    }
    std::ofstream out(destPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        res.summary = "Could not write tasks export file.";
        return res;
    }
    out << arr.dump(2);
    res.success = true;
    res.itemsProcessed = arr.size();
    res.outputPath = destPath.string();
    res.summary = "Exported " + std::to_string(arr.size()) + " profile(s).";
    return res;
}

std::string SystemTools::InspectTasksFileJson(const std::filesystem::path& srcPath) {
    std::ifstream in(srcPath);
    if (!in.is_open()) return "[]";
    auto j = nlohmann::json::parse(in, nullptr, false);
    return j.is_array() ? j.dump() : "[]";
}

ToolActionResult SystemTools::ImportTasksFromFile(TaskScheduler* scheduler, const std::filesystem::path& srcPath, bool overwriteExisting) {
    ToolActionResult res;
    if (!scheduler) {
        res.summary = "Scheduler unavailable.";
        return res;
    }
    std::ifstream in(srcPath);
    auto j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_array()) {
        res.summary = "Invalid tasks JSON file.";
        return res;
    }
    size_t count = 0;
    for (const auto& pj : j) {
        if (!pj.is_object()) continue;
        BackupProfile p;
        p.id = pj.value("id", "IMP_" + std::to_string(count));
        BackupProfile existing;
        if (!overwriteExisting && scheduler->GetProfile(p.id, existing)) continue;
        p.name = pj.value("name", "Imported Task");
        p.sourcePaths = pj.value("sourcePaths", std::vector<std::string>{});
        p.destinationDirectory = pj.value("destinationDirectory", "");
        p.backupType = StringToBackupType(pj.value("backupType", "Full"));
        p.compressionLevel = static_cast<CompressionLevel>(pj.value("compressionLevel", 2));
        p.excludePatterns = pj.value("excludePatterns", std::vector<std::string>{});
        p.enableEncryption = pj.value("enableEncryption", false);
        p.scheduleEnabled = pj.value("scheduleEnabled", false);
        p.scheduleIntervalMinutes = pj.value("scheduleIntervalMinutes", 60);
        scheduler->AddOrUpdateProfile(p);
        count++;
    }
    res.success = true;
    res.itemsProcessed = count;
    res.summary = "Imported " + std::to_string(count) + " profile(s).";
    return res;
}

std::vector<std::string> SystemTools::GetAvailableDriveLetters() {
    return {"/tmp/pds_mount_1", "/tmp/pds_mount_2", "/tmp/pds_mount_3"};
}

std::vector<MountedImageInfo> SystemTools::ListMountedArchives() {
    std::lock_guard<std::mutex> lk(g_mountMutex);
    return g_mounts;
}

ToolActionResult SystemTools::MountArchive(const std::filesystem::path& archivePath, const std::string& mountPoint, const std::string& password) {
    ToolActionResult res;
    std::filesystem::path target = mountPoint.empty() ? (Platform::GetAppDataDirectory() / "mounts" / archivePath.stem()) : std::filesystem::path(mountPoint);
    std::error_code ec;
    std::filesystem::create_directories(target, ec);
    ArchiveExtractOptions opts;
    opts.password = password;
    opts.verifyIntegrity = true;
    if (!Compressor::ExtractArchiveEx(archivePath, target, {}, opts)) {
        res.summary = "Failed to mount/extract archive for browsing.";
        return res;
    }
    MountedImageInfo mi;
    mi.id = Catalog::GenerateBackupId();
    mi.driveLetter = target.string();
    mi.archivePath = archivePath.string();
    mi.backingDir = target.string();
    mi.mountedAtIso = Catalog::GetCurrentTimestampIso();
    mi.fileCount = opts.outFilesRestored;
    mi.totalBytes = opts.outBytesRestored;
    mi.isActiveInOs = true;
    {
        std::lock_guard<std::mutex> lk(g_mountMutex);
        g_mounts.push_back(mi);
    }
    res.success = true;
    res.outputPath = target.string();
    res.summary = "Mounted archive at " + target.string();
    return res;
}

ToolActionResult SystemTools::UnmountArchive(const std::string& idOrPath) {
    ToolActionResult res;
    std::lock_guard<std::mutex> lk(g_mountMutex);
    auto it = std::find_if(g_mounts.begin(), g_mounts.end(), [&](const MountedImageInfo& m) {
        return m.id == idOrPath || m.driveLetter == idOrPath;
    });
    if (it == g_mounts.end()) {
        res.summary = "Mount point not found.";
        return res;
    }
    std::error_code ec;
    std::filesystem::remove_all(it->backingDir, ec);
    g_mounts.erase(it);
    res.success = true;
    res.summary = "Unmounted archive.";
    return res;
}

ToolActionResult SystemTools::MergeArchives(
    const std::vector<std::filesystem::path>& inputArchives,
    const std::vector<std::string>& passwords,
    const std::filesystem::path& outputArchivePath,
    const std::string& profileName,
    int compressionLevel,
    bool enableEncryption,
    const std::string& outputPassword,
    bool
) {
    ToolActionResult res;
    if (inputArchives.empty()) {
        res.summary = "Select at least one archive to merge.";
        return res;
    }
    std::error_code ec;
    auto stage = Platform::GetAppDataDirectory() / ("merge_stage_" + Catalog::GenerateBackupId());
    std::filesystem::create_directories(stage, ec);

    for (size_t i = 0; i < inputArchives.size(); ++i) {
        ArchiveExtractOptions dopts;
        dopts.password = i < passwords.size() ? passwords[i] : "";
        if (!Compressor::ExtractArchiveEx(inputArchives[i], stage, {}, dopts)) {
            std::filesystem::remove_all(stage, ec);
            res.summary = "Failed extracting input archive: " + inputArchives[i].filename().string();
            return res;
        }
    }

    std::vector<std::pair<std::string, std::filesystem::path>> files;
    BackupManifest manifest;
    manifest.backupId = Catalog::GenerateBackupId();
    manifest.profileName = profileName.empty() ? "Merged Archive" : profileName;
    manifest.timestampIso = Catalog::GetCurrentTimestampIso();
    manifest.backupType = BackupType::Full;
    manifest.compressionLevel = static_cast<CompressionLevel>(std::clamp(compressionLevel, 0, 4));
    for (const auto& entry : std::filesystem::recursive_directory_iterator(stage, ec)) {
        if (ec) { ec.clear(); continue; }
        if (!entry.is_regular_file(ec)) continue;
        std::string rel = std::filesystem::relative(entry.path(), stage, ec).string();
        std::replace(rel.begin(), rel.end(), '\\', '/');
        files.emplace_back(rel, entry.path());
    }

    ArchiveCreateOptions copts;
    copts.level = manifest.compressionLevel;
    copts.encryptionPassword = enableEncryption ? outputPassword : "";
    if (!Compressor::CreateArchiveEx(outputArchivePath, files, copts, manifest)) {
        std::filesystem::remove_all(stage, ec);
        res.summary = "Failed creating merged archive.";
        return res;
    }
    std::filesystem::remove_all(stage, ec);
    res.success = true;
    res.outputPath = outputArchivePath.string();
    res.summary = "Merged " + std::to_string(inputArchives.size()) + " archive(s) cleanly.";
    return res;
}

std::vector<ArchiveCatalogItem> SystemTools::ScanArchiveCatalog(const std::vector<std::filesystem::path>& directories) {
    std::vector<ArchiveCatalogItem> out;
    std::error_code ec;
    for (const auto& dir : directories) {
        if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(dir, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (ec) { ec.clear(); continue; }
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".pdi" && ext != ".zip" && ext != ".pvault") continue;
            ArchiveCatalogItem item;
            item.archivePath = entry.path().string();
            item.fileName = entry.path().filename().string();
            item.fileSize = entry.file_size(ec);
            item.isEncrypted = CryptoHash::DetectEncryptionFormat(entry.path()) != EncryptedFormat::None;
            item.formatLabel = item.isEncrypted ? "PDCRYPT02" : (ext == ".zip" ? "ZIP" : "PDSIMG");
            out.push_back(std::move(item));
        }
    }
    return out;
}

ToolActionResult SystemTools::DeleteArchive(const std::filesystem::path& archivePath, bool permanentShred) {
    ToolActionResult res;
    std::error_code ec;
    if (permanentShred) {
        res.success = ShredFilePosix(archivePath, 3);
    } else {
        res.success = std::filesystem::remove(archivePath, ec);
    }
    res.summary = res.success ? (permanentShred ? "Securely shredded archive." : "Deleted archive.") : "Failed to delete archive.";
    return res;
}

ToolActionResult SystemTools::MigrateVaultDirectory(const std::filesystem::path& oldDir, const std::filesystem::path& newDir, bool moveFiles) {
    ToolActionResult res;
    std::error_code ec;
    std::filesystem::create_directories(newDir, ec);
    size_t moved = 0;
    if (moveFiles && std::filesystem::exists(oldDir, ec)) {
        for (const auto& e : std::filesystem::directory_iterator(oldDir, ec)) {
            auto dst = newDir / e.path().filename();
            std::filesystem::copy(e.path(), dst, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
            if (!ec) {
                std::filesystem::remove_all(e.path(), ec);
                moved++;
            }
        }
    }
    AppSettings::Instance().SetDestinationDirectory(newDir.string());
    res.success = true;
    res.itemsProcessed = moved;
    res.outputPath = newDir.string();
    res.summary = "Vault path updated to " + newDir.string();
    return res;
}

ToolActionResult SystemTools::BatchUpdateProfileDestinations(TaskScheduler* scheduler, const std::vector<std::string>& profileIds, const std::filesystem::path& newDest) {
    ToolActionResult res;
    if (!scheduler) {
        res.summary = "Scheduler unavailable.";
        return res;
    }
    size_t updated = 0;
    for (auto p : scheduler->GetProfiles()) {
        if (!profileIds.empty() && std::find(profileIds.begin(), profileIds.end(), p.id) == profileIds.end()) continue;
        p.destinationDirectory = newDest.string();
        scheduler->AddOrUpdateProfile(p);
        updated++;
    }
    res.success = true;
    res.itemsProcessed = updated;
    res.summary = "Updated " + std::to_string(updated) + " profile(s).";
    return res;
}

uint64_t SystemTools::MeasureTempCacheBytes() {
    uint64_t total = 0;
    std::error_code ec;
    auto stage = Platform::GetAppDataDirectory() / "mounts";
    if (!std::filesystem::exists(stage, ec)) return 0;
    for (const auto& e : std::filesystem::recursive_directory_iterator(stage, ec)) {
        if (e.is_regular_file(ec)) total += e.file_size(ec);
    }
    return total;
}

ToolActionResult SystemTools::CleanOrphanTempCache() {
    ToolActionResult res;
    std::error_code ec;
    auto stage = Platform::GetAppDataDirectory() / "mounts";
    res.bytesProcessed = MeasureTempCacheBytes();
    std::filesystem::remove_all(stage, ec);
    res.success = true;
    res.summary = "Cleaned temporary cache.";
    return res;
}

ToolActionResult SystemTools::StartWipeFreeSpace(const std::string&, int) {
    return {false, IsProcessElevated(), false, -1, "Use Secure Folder Shred on Linux/macOS to overwrite specific directories safely.", "", "", 0, 0};
}

ToolActionResult SystemTools::WipeFolderSecurely(const std::filesystem::path& folderPath, int passes, ToolOperationProgress* progressOut) {
    ToolActionResult res;
    std::error_code ec;
    if (!std::filesystem::exists(folderPath, ec)) {
        res.summary = "Target folder does not exist.";
        return res;
    }
    size_t count = 0;
    for (const auto& e : std::filesystem::recursive_directory_iterator(folderPath, ec)) {
        if (progressOut && progressOut->cancelRequested.load()) {
            res.cancelled = true;
            res.summary = "Wipe cancelled.";
            return res;
        }
        if (e.is_regular_file(ec)) {
            if (ShredFilePosix(e.path(), passes)) count++;
        }
    }
    std::filesystem::remove_all(folderPath, ec);
    res.success = true;
    res.itemsProcessed = count;
    res.summary = "Securely shredded " + std::to_string(count) + " file(s).";
    return res;
}

ToolActionResult SystemTools::FormatRemovableDrive(const std::string&, const std::string&, const std::string&, bool) {
    return {false, IsProcessElevated(), false, -1, "Drive formatting must be performed with Disk Utility (macOS) or mkfs/GParted (Linux) for safety.", "", "", 0, 0};
}

std::vector<PhysicalDiskInfo> SystemTools::EnumeratePhysicalDisks() {
    std::vector<PhysicalDiskInfo> out;
    for (const auto& d : SystemImageEngine::EnumerateDisksAndPartitions()) {
        PhysicalDiskInfo p;
        p.diskNumber = d.diskNumber;
        p.friendlyName = d.friendlyName;
        p.partitionStyle = d.partitionStyle;
        p.busType = d.busType;
        p.sizeBytes = d.sizeBytes;
        p.isBoot = d.isBootDisk;
        p.isSystem = d.isSystemDisk;
        p.isReadOnly = d.isReadOnly;
        p.healthStatus = "Online";
        out.push_back(std::move(p));
    }
    return out;
}

MbrInspectResult SystemTools::InspectDiskMbrSector(int diskNumber, bool) {
    MbrInspectResult r;
    r.diskNumber = diskNumber;
    r.message = "Raw Sector 0 inspection requires root access to the block device on Linux/macOS.";
    return r;
}

ToolActionResult SystemTools::BackupDiskMbrSector(int, const std::filesystem::path&) {
    return {false, IsProcessElevated(), false, -1, "MBR sector backup requires root access on Linux/macOS.", "", "", 0, 0};
}

ToolActionResult SystemTools::RepairDriveMbrAndBootSector(const std::string&, int, const std::filesystem::path&) {
    return {false, IsProcessElevated(), false, -1, "Windows MBR repair is not applicable on Linux/macOS (use grub-install on Linux or RecoveryOS on macOS).", "", "", 0, 0};
}

VssDiagnosticStatus SystemTools::QueryVssStatus(bool) {
    VssDiagnosticStatus st;
    st.isElevated = IsProcessElevated();
    st.rawOutput = "Volume Shadow Copy (VSS) is a Windows-only service.";
    return st;
}

ToolActionResult SystemTools::RepairVssService(bool) {
    return {false, IsProcessElevated(), false, -1, "Repair VSS is Windows-only and not applicable on Linux/macOS.", "", "", 0, 0};
}

WmiDiagnosticStatus SystemTools::QueryWmiStatus(bool) {
    WmiDiagnosticStatus st;
    st.isElevated = IsProcessElevated();
    st.rawOutput = "Windows Management Instrumentation (WMI) is a Windows-only service.";
    return st;
}

ToolActionResult SystemTools::RepairWmiRepository(bool) {
    return {false, IsProcessElevated(), false, -1, "Repair WMI is Windows-only and not applicable on Linux/macOS.", "", "", 0, 0};
}

std::vector<NetAdapterInfo> SystemTools::GetNetworkAdapters() {
    std::vector<NetAdapterInfo> out;
    struct ifaddrs* ifa = nullptr;
    if (getifaddrs(&ifa) != 0 || !ifa) return out;
    for (auto* p = ifa; p != nullptr; p = p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
        char ip[INET_ADDRSTRLEN]{};
        auto* sin = reinterpret_cast<struct sockaddr_in*>(p->ifa_addr);
        if (!inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip))) continue;
        NetAdapterInfo ni;
        ni.name = p->ifa_name ? p->ifa_name : "";
        ni.ipAddress = ip;
        ni.isLoopback = (std::strcmp(ip, "127.0.0.1") == 0);
        out.push_back(std::move(ni));
    }
    freeifaddrs(ifa);
    return out;
}

void SystemTools::PushPxeLog(const std::string& msg) {
    std::lock_guard<std::mutex> lk(m_pxeMutex);
    m_pxeLogs.push_back(msg);
    if (m_pxeLogs.size() > 100) m_pxeLogs.erase(m_pxeLogs.begin());
}

bool SystemTools::StartPxeServer(const std::string& bindIp, int tftpPort, int dhcpPort, bool enableProxyDhcp, const std::filesystem::path& bootRootDir, const std::string& bootFileName, std::string& outError) {
    outError = "Bind UDP ports 69/4011 with sudo to run PXE Server on Linux/macOS.";
    (void)bindIp; (void)tftpPort; (void)dhcpPort; (void)enableProxyDhcp; (void)bootRootDir; (void)bootFileName;
    return false;
}

void SystemTools::StopPxeServer() {
    m_pxeRunning = false;
}

PxeServerStatus SystemTools::GetPxeStatus() const {
    std::lock_guard<std::mutex> lk(m_pxeMutex);
    PxeServerStatus st;
    st.running = m_pxeRunning.load();
    st.bindIp = m_pxeBindIp;
    st.tftpPort = m_pxeTftpPort;
    st.dhcpPort = m_pxeDhcpPort;
    st.proxyDhcpEnabled = m_pxeProxyDhcp;
    st.bootRootDir = m_pxeBootRoot.string();
    st.bootFileName = m_pxeBootFile;
    st.lastError = m_pxeLastError;
    st.recentLogs = m_pxeLogs;
    return st;
}

ToolActionResult SystemTools::ConfigurePxeFirewallRules(int tftpPort, int dhcpPort) {
    return {false, IsProcessElevated(), false, -1,
        "Open UDP ports " + std::to_string(tftpPort) + " and " + std::to_string(dhcpPort) + " in ufw/firewalld (Linux) or System Settings (macOS).", "", "", 0, 0};
}

ToolActionResult SystemTools::RunCommandScript(const std::wstring& commandLine, bool, uint32_t) {
    ToolActionResult res;
    int rc = 0;
    res.consoleOutput = RunPosixCmd(Platform::WideToUtf8(commandLine), rc);
    res.exitCode = rc;
    res.success = (rc == 0);
    return res;
}

} // namespace PreserveData
