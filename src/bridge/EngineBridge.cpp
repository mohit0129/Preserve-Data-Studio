#include "EngineBridge.hpp"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <fcntl.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#endif
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../../third_party/json/json.hpp"
#include "../engine/ActivityLog.hpp"
#include "../engine/AppSettings.hpp"
#include "../engine/BackupEngine.hpp"
#include "../engine/Catalog.hpp"
#include "../engine/Compressor.hpp"
#include "../engine/CryptoHash.hpp"
#include "../engine/ExtData.hpp"
#include "../engine/HealthChecker.hpp"
#include "../engine/PlatformCompat.hpp"
#include "../engine/RestoreEngine.hpp"
#include "../engine/ShellAssociation.hpp"
#include "../engine/SystemImageEngine.hpp"
#include "../engine/SystemTools.hpp"
#include "../engine/TaskScheduler.hpp"
#include "../engine/UpdateChecker.hpp"
#include "../ui/FileDialogs.hpp"
#include "../ui/StorageManager.hpp"

using json = nlohmann::json;
using namespace PreserveData;

namespace {

std::unique_ptr<BackupEngine> g_backupEngine;
std::unique_ptr<RestoreEngine> g_restoreEngine;
std::unique_ptr<TaskScheduler> g_taskScheduler;
std::mutex g_initMutex;
std::atomic<bool> g_initialized{false};

std::mutex g_cbMutex;
bool g_backupCbReady = false;
bool g_backupCbOk = false;
std::string g_backupCbMsg;

bool g_restoreCbReady = false;
bool g_restoreCbOk = false;
std::string g_restoreCbMsg;

const char* AllocCString(const std::string& str) {
    char* buf = static_cast<char*>(std::malloc(str.size() + 1));
    if (!buf) return nullptr;
    std::memcpy(buf, str.data(), str.size());
    buf[str.size()] = '\0';
    return buf;
}

std::wstring Utf8ToWide(const std::string& utf8) {
    return Platform::Utf8ToWide(utf8);
}

std::string WideToUtf8(const std::wstring& wide) {
    return Platform::WideToUtf8(wide);
}

CompressionLevel IntToCompressionLevel(int val) {
    switch (val) {
        case 0: return CompressionLevel::Store;
        case 1: return CompressionLevel::Fast;
        case 2: return CompressionLevel::Standard;
        case 3: return CompressionLevel::Maximum;
        case 4: return CompressionLevel::Extreme;
        case 6: return CompressionLevel::Standard;
        case 9: return CompressionLevel::Maximum;
        case 10: return CompressionLevel::Extreme;
        default: return CompressionLevel::Extreme;
    }
}

int CompressionLevelToIndex(CompressionLevel lvl) {
    switch (lvl) {
        case CompressionLevel::Store: return 0;
        case CompressionLevel::Fast: return 1;
        case CompressionLevel::Standard: return 2;
        case CompressionLevel::Maximum: return 3;
        case CompressionLevel::Extreme: return 4;
        default: return 4;
    }
}

BackupType IntToBackupType(int val) {
    if (val == 1) return BackupType::Incremental;
    if (val == 2) return BackupType::Differential;
    return BackupType::Full;
}

void EnsureInitialized() {
    std::lock_guard<std::mutex> lock(g_initMutex);
    if (g_initialized) return;

    ActivityLog::Initialize();
    ExtData::Instance().Reload();
    AppSettings::Instance().Load();

    g_backupEngine = std::make_unique<BackupEngine>();
    g_restoreEngine = std::make_unique<RestoreEngine>();
    g_taskScheduler = std::make_unique<TaskScheduler>();
    g_taskScheduler->Initialize(g_backupEngine.get());

    g_initialized = true;
}

} // namespace

extern "C" {

PDS_API void* pds_alloc(size_t size) {
    return std::malloc(size > 0 ? size : 1);
}

PDS_API void pds_free(void* ptr) {
    std::free(ptr);
}

PDS_API void pds_free_string(const char* str) {
    std::free(const_cast<char*>(str));
}

PDS_API void pds_initialize(const char* workingDirUtf8) {
    if (workingDirUtf8 && workingDirUtf8[0] != '\0') {
        std::wstring wd = Utf8ToWide(workingDirUtf8);
        if (!wd.empty()) {
            SetCurrentDirectoryW(wd.c_str());
        }
    }
    EnsureInitialized();

    const auto& settings = AppSettings::Instance().Get();
    if (settings.autoRegisterShellAssociation && !ShellAssociation::IsFileTypeRegistered()) {
        ShellAssociation::RegisterFileType();
    }
}

PDS_API void pds_shutdown(void) {
    std::lock_guard<std::mutex> lock(g_initMutex);
    if (!g_initialized) return;
    SystemTools::Instance().StopPxeServer();
    if (g_taskScheduler) {
        g_taskScheduler->Shutdown();
    }
    // Destroy engines before scheduler so any in-flight completion callback stays valid.
    g_backupEngine.reset();
    g_restoreEngine.reset();
    g_taskScheduler.reset();
    g_initialized.store(false);
}

PDS_API const char* pds_get_system_info_json(void) {
    EnsureInitialized();
    const auto ext = ExtData::Instance().Get();

    json j;
    j["hwCores"] = std::thread::hardware_concurrency();
    j["version"] = ext.appVersion + " (Build " + ext.buildDate + ")";
    j["shortVersion"] = ext.shortVersion;
    j["buildDate"] = ext.buildDate;
    j["userProfile"] = Platform::PathToUtf8String(Platform::GetHomeDirectory());
    j["isShellRegistered"] = ShellAssociation::IsFileTypeRegistered();
    return AllocCString(j.dump());
}

PDS_API const char* pds_get_connected_drives_json(void) {
    EnsureInitialized();
    auto drives = StorageManager::DetectConnectedDrives();
    json arr = json::array();
    for (const auto& d : drives) {
        json item;
        item["rootPath"] = d.rootPath;
        item["driveLetter"] = d.driveLetter;
        item["volumeLabel"] = d.volumeLabel;
        item["fileSystem"] = d.fileSystem;
        item["categoryLabel"] = d.categoryLabel;
        item["totalBytes"] = d.totalBytes;
        item["freeBytes"] = d.freeBytes;
        item["usedBytes"] = d.usedBytes;
        item["usedPercent"] = d.usedPercent;
        item["isReady"] = d.isReady;
        item["isExternal"] = d.isExternal;
        item["isSystemDrive"] = d.isSystemDrive;
        arr.push_back(item);
    }
    return AllocCString(arr.dump());
}

PDS_API const char* pds_list_directory_json(const char* pathUtf8) {
    EnsureInitialized();
    json arr = json::array();
    if (!pathUtf8 || pathUtf8[0] == '\0') {
        return AllocCString(arr.dump());
    }

    std::error_code ec;
    std::filesystem::path dirPath = Utf8ToPath(pathUtf8);
    if (!std::filesystem::exists(dirPath, ec) || !std::filesystem::is_directory(dirPath, ec)) {
        return AllocCString(arr.dump());
    }

    struct EntryInfo {
        std::string name;
        std::string fullPath;
        bool isDirectory;
        uint64_t sizeBytes;
    };
    std::vector<EntryInfo> dirs;
    std::vector<EntryInfo> files;

    for (const auto& entry : std::filesystem::directory_iterator(
             dirPath, std::filesystem::directory_options::skip_permission_denied, ec)) {
        if (ec) {
            ec.clear();
            break;
        }
        std::string filename = WideToUtf8(entry.path().filename().wstring());
        if (filename.empty() || filename[0] == '$' ||
            filename == "System Volume Information" ||
            filename == "pagefile.sys" ||
            filename == "hiberfil.sys" ||
            filename == "swapfile.sys" ||
            filename == "DumpStack.log.tmp") {
            continue;
        }

        bool isDir = entry.is_directory(ec);
        if (ec) {
            ec.clear();
            continue;
        }

        EntryInfo info;
        info.name = filename;
        info.fullPath = WideToUtf8(entry.path().wstring());
        info.isDirectory = isDir;
        info.sizeBytes = isDir ? 0 : entry.file_size(ec);
        if (ec) {
            ec.clear();
            info.sizeBytes = 0;
        }

        if (isDir) dirs.push_back(std::move(info));
        else files.push_back(std::move(info));
    }

    auto ciSort = [](const EntryInfo& a, const EntryInfo& b) {
#ifdef _WIN32
        return _stricmp(a.name.c_str(), b.name.c_str()) < 0;
#else
        return strcasecmp(a.name.c_str(), b.name.c_str()) < 0;
#endif
    };
    std::sort(dirs.begin(), dirs.end(), ciSort);
    std::sort(files.begin(), files.end(), ciSort);

    auto pushEntries = [&arr](const std::vector<EntryInfo>& list) {
        for (const auto& item : list) {
            json obj;
            obj["name"] = item.name;
            obj["fullPath"] = item.fullPath;
            obj["isDirectory"] = item.isDirectory;
            obj["sizeBytes"] = item.sizeBytes;
            arr.push_back(obj);
        }
    };
    pushEntries(dirs);
    pushEntries(files);

    return AllocCString(arr.dump());
}

PDS_API const char* pds_get_settings_json(void) {
    EnsureInitialized();
    const auto& s = AppSettings::Instance().Get();

    std::string destDir = s.defaultDestinationDirectory;
    if (destDir.empty()) {
        destDir = Platform::PathToUtf8String(Platform::GetDefaultBackupDirectory());
        AppSettings::Instance().SetDestinationDirectory(destDir);
    }

    json j;
    j["defaultDestinationDirectory"] = destDir;
    j["defaultArchiveOpenDirectory"] = s.defaultArchiveOpenDirectory;
    j["themeId"] = s.themeId;
    j["languageCode"] = s.languageCode;
    j["defaultCompressionLevel"] = s.defaultCompressionLevel;
    j["threadPoolCores"] = s.threadPoolCores;
    j["verifyChecksumsAfterRestore"] = s.verifyChecksumsAfterRestore;
    j["enableSoundNotifications"] = s.enableSoundNotifications;
    j["autoRegisterShellAssociation"] = s.autoRegisterShellAssociation;
    j["autoCheckUpdatesOnStartup"] = s.autoCheckUpdatesOnStartup;
    j["runEngineInBackground"] = s.runEngineInBackground;
    j["updateChannel"] = s.updateChannel;
    j["lastUpdateCheckIso"] = s.lastUpdateCheckIso;
    return AllocCString(j.dump());
}

PDS_API int32_t pds_save_settings_json(const char* settingsJsonUtf8) {
    EnsureInitialized();
    if (!settingsJsonUtf8) return 0;
    try {
        json j = json::parse(settingsJsonUtf8);
        if (!j.is_object()) return 0;
        auto& s = AppSettings::Instance().GetMutable();
        if (j.contains("defaultDestinationDirectory") && j["defaultDestinationDirectory"].is_string()) {
            s.defaultDestinationDirectory = j["defaultDestinationDirectory"].get<std::string>();
        }
        if (j.contains("defaultArchiveOpenDirectory") && j["defaultArchiveOpenDirectory"].is_string()) {
            s.defaultArchiveOpenDirectory = j["defaultArchiveOpenDirectory"].get<std::string>();
        }
        if (j.contains("themeId") && j["themeId"].is_number_integer()) {
            s.themeId = j["themeId"].get<int>();
        }
        if (j.contains("languageCode") && j["languageCode"].is_string()) {
            s.languageCode = j["languageCode"].get<std::string>();
        }
        if (j.contains("defaultCompressionLevel") && j["defaultCompressionLevel"].is_number_integer()) {
            s.defaultCompressionLevel = j["defaultCompressionLevel"].get<int>();
        }
        if (j.contains("threadPoolCores") && j["threadPoolCores"].is_number_integer()) {
            s.threadPoolCores = j["threadPoolCores"].get<int>();
        }
        if (j.contains("verifyChecksumsAfterRestore") && j["verifyChecksumsAfterRestore"].is_boolean()) {
            s.verifyChecksumsAfterRestore = j["verifyChecksumsAfterRestore"].get<bool>();
        }
        if (j.contains("enableSoundNotifications") && j["enableSoundNotifications"].is_boolean()) {
            s.enableSoundNotifications = j["enableSoundNotifications"].get<bool>();
        }
        if (j.contains("autoRegisterShellAssociation") && j["autoRegisterShellAssociation"].is_boolean()) {
            s.autoRegisterShellAssociation = j["autoRegisterShellAssociation"].get<bool>();
        }
        if (j.contains("autoCheckUpdatesOnStartup") && j["autoCheckUpdatesOnStartup"].is_boolean()) {
            s.autoCheckUpdatesOnStartup = j["autoCheckUpdatesOnStartup"].get<bool>();
        }
        if (j.contains("runEngineInBackground") && j["runEngineInBackground"].is_boolean()) {
            s.runEngineInBackground = j["runEngineInBackground"].get<bool>();
        }
        if (j.contains("updateChannel") && j["updateChannel"].is_number_integer()) {
            s.updateChannel = j["updateChannel"].get<int>();
        }
        AppSettings::ClampSettings(s);
        AppSettings::Instance().Save();
        return 1;
    } catch (...) {
        return 0;
    }
}

PDS_API const char* pds_get_ext_data_json(void) {
    EnsureInitialized();
    const auto ext = ExtData::Instance().GetFresh();
    json j;
    j["appName"] = ext.appName;
    j["appDisplayTitle"] = ext.appDisplayTitle;
    j["appVersion"] = ext.appVersion;
    j["shortVersion"] = ext.shortVersion;
    j["buildDate"] = ext.buildDate;
    j["publisher"] = ext.publisher;
    j["websiteUrl"] = ext.websiteUrl;
    j["downloadUrl"] = ext.downloadUrl;
    j["releaseNotesUrl"] = ext.releaseNotesUrl;
    j["documentationUrl"] = ext.documentationUrl;
    j["githubUrl"] = ext.githubUrl;
    j["supportEmail"] = ext.supportEmail;
    j["supportPhone"] = ext.supportPhone;
    j["communityUrl"] = ext.communityUrl;
    j["notInstalledTitle"] = ext.notInstalledTitle;
    j["notInstalledMessage"] = ext.notInstalledMessage;
    j["downloadButtonLabel"] = ext.downloadButtonLabel;
    j["notInstalledFooterLinkLabel"] = ext.notInstalledFooterLinkLabel;
    j["copyright"] = ext.copyright;
    j["loadedFromPath"] = ext.loadedFromPath;
    return AllocCString(j.dump());
}

PDS_API int32_t pds_register_shell_association(void) {
    EnsureInitialized();
    return ShellAssociation::RegisterFileType() ? 1 : 0;
}

PDS_API int32_t pds_show_not_installed_dialog(const char* targetFileUtf8) {
    EnsureInitialized();
    std::string target = targetFileUtf8 ? targetFileUtf8 : "";
    std::thread([target]() {
        ShellAssociation::ShowAppNotFoundDialog(ExtData::Utf8ToWide(target));
    }).detach();
    return 1;
}

PDS_API const char* pds_check_updates_json(int32_t channel) {
    EnsureInitialized();
    std::string nowIso = Catalog::GetCurrentTimestampIso();
    AppSettings::Instance().GetMutable().lastUpdateCheckIso = nowIso;
    AppSettings::Instance().Save();

    UpdateInfo info;
    if (channel == 0) info.channelName = "Enterprise Stable Channel";
    else if (channel == 1) info.channelName = "Fast Ring Beta Channel";
    else info.channelName = "Long-Term Support (LTS) Channel";
    info.buildDate = "2026-08-28";

    json j;
    j["isUpToDate"] = info.isUpToDate;
    j["currentVersion"] = info.currentVersion;
    j["latestVersion"] = info.latestVersion;
    j["shortVersion"] = UpdateChecker::Instance().GetShortVersion();
    j["buildDate"] = info.buildDate;
    j["channelName"] = info.channelName;
    j["releaseNotes"] = info.releaseNotes;
    return AllocCString(j.dump());
}

PDS_API int32_t pds_save_diagnostic_report(const char* emailUtf8, const char* messageUtf8) {
    EnsureInitialized();
    try {
        std::filesystem::path logDir = Utf8ToPath(SystemTools::GetToolLogsDirectory());
        std::error_code ec;
        std::filesystem::create_directories(logDir, ec);
        std::ofstream logFile(logDir / "diagnostics.log", std::ios::app);
        if (!logFile.is_open()) return 0;

        logFile << "=== DIAGNOSTIC REPORT [" << Catalog::GetCurrentTimestampIso() << "] ===\n";
        logFile << "User Email: " << (emailUtf8 ? emailUtf8 : "") << "\n";
        logFile << "Message: " << (messageUtf8 ? messageUtf8 : "") << "\n";
        logFile << "CPU Threads: " << std::thread::hardware_concurrency() << "\n";
        logFile << "Destination Vault: " << AppSettings::Instance().Get().defaultDestinationDirectory << "\n";
        logFile << "===========================================\n\n";
        return 1;
    } catch (...) {
        return 0;
    }
}

PDS_API const char* pds_select_folder_dialog(uintptr_t hwndVal, const char* titleUtf8) {
    return pds_select_folder_in_dir_dialog(hwndVal, titleUtf8, "");
}

PDS_API const char* pds_select_folder_in_dir_dialog(uintptr_t hwndVal, const char* titleUtf8, const char* initialDirUtf8) {
    std::string chosen;
    std::string title = titleUtf8 ? titleUtf8 : "Select Folder";
    std::string initDir = initialDirUtf8 ? initialDirUtf8 : "";
    if (FileDialogs::SelectFolder(reinterpret_cast<HWND>(hwndVal), title, chosen, initDir)) {
        return AllocCString(chosen);
    }
    return AllocCString("");
}

PDS_API const char* pds_select_files_dialog(
    uintptr_t hwndVal,
    const char* titleUtf8,
    const char* filterNameUtf8,
    const char* filterSpecUtf8,
    int32_t allowMulti) {
    return pds_select_files_in_dir_dialog(hwndVal, titleUtf8, filterNameUtf8, filterSpecUtf8, allowMulti, "");
}

PDS_API const char* pds_select_files_in_dir_dialog(
    uintptr_t hwndVal,
    const char* titleUtf8,
    const char* filterNameUtf8,
    const char* filterSpecUtf8,
    int32_t allowMulti,
    const char* initialDirUtf8) {
    std::vector<std::string> files;
    std::string title = titleUtf8 ? titleUtf8 : "Select File";
    std::string fName = filterNameUtf8 ? filterNameUtf8 : "All Files (*.*)";
    std::string fSpec = filterSpecUtf8 ? filterSpecUtf8 : "*.*";
    std::string initDir = initialDirUtf8 ? initialDirUtf8 : "";
    FileDialogs::SelectFiles(reinterpret_cast<HWND>(hwndVal), title, fName, fSpec, files, allowMulti != 0, initDir);
    json arr = json::array();
    for (const auto& f : files) arr.push_back(f);
    return AllocCString(arr.dump());
}

PDS_API int32_t pds_get_busy_flags(void) {
    if (!g_initialized) return 0;
    int32_t flags = 0;
    if (g_backupEngine && g_backupEngine->IsBusy()) flags |= 1;
    if (g_restoreEngine && g_restoreEngine->IsBusy()) flags |= 2;
    {
        std::lock_guard<std::mutex> lock(g_cbMutex);
        if (g_backupCbReady) flags |= 4;
        if (g_restoreCbReady) flags |= 8;
    }
    return flags;
}

PDS_API void pds_cancel_estimate(void) {
    Catalog::CancelEstimate();
}

PDS_API const char* pds_estimate_backup_json(const char* configJsonUtf8) {
    EnsureInitialized();
    json res;
    if (!configJsonUtf8) {
        res["valid"] = false;
        return AllocCString(res.dump());
    }
    try {
        json j = json::parse(configJsonUtf8);
        Catalog::BackupEstimateConfig cfg;
        if (j.contains("sourcePaths") && j["sourcePaths"].is_array()) {
            for (const auto& s : j["sourcePaths"]) {
                cfg.sourcePaths.push_back(Utf8ToPath(s.get<std::string>()));
            }
        }
        cfg.destinationDirectory = Utf8ToPath(j.value("destinationDirectory", ""));
        cfg.profileName = j.value("profileName", "My Backup");
        cfg.backupType = IntToBackupType(j.value("backupType", 0));
        cfg.selectedCompressionLevel = j.value("compressionLevel", 4);
        cfg.enableEncryption = j.value("enableEncryption", false);
        cfg.password = j.value("encryptionPassword", "");
        cfg.threadPoolCores = j.value("threadPoolCores", AppSettings::Instance().Get().threadPoolCores);
        if (j.contains("excludePatterns") && j["excludePatterns"].is_array()) {
            for (const auto& pat : j["excludePatterns"]) {
                cfg.excludePatterns.push_back(pat.get<std::string>());
            }
        }

        Catalog::BackupEstimateReport rep = Catalog::EstimateBackup(cfg);
        res["valid"] = rep.valid;
        res["cancelled"] = rep.cancelled;
        res["totalFiles"] = rep.totalFiles;
        res["totalFolders"] = rep.totalFolders;
        res["totalOriginalBytes"] = rep.totalOriginalBytes;
        res["deltaFiles"] = rep.deltaFiles;
        res["deltaOriginalBytes"] = rep.deltaOriginalBytes;
        res["unchangedSkippedFiles"] = rep.unchangedSkippedFiles;
        res["unchangedSkippedBytes"] = rep.unchangedSkippedBytes;
        res["textBytes"] = rep.textBytes;
        res["binaryBytes"] = rep.binaryBytes;
        res["generalBytes"] = rep.generalBytes;
        res["mediaBytes"] = rep.mediaBytes;
        res["measuredSampleRatio"] = rep.measuredSampleRatio;
        res["sampleFilesTested"] = rep.sampleFilesTested;
        res["activeCpuThreads"] = rep.activeCpuThreads;
        res["destFreeBytes"] = rep.destFreeBytes;
        res["destSpaceKnown"] = rep.destSpaceKnown;
        res["scanElapsedMs"] = rep.scanElapsedMs;

        json lvls = json::array();
        for (const auto& l : rep.levels) {
            json lj;
            lj["level"] = l.level;
            lj["name"] = l.name;
            lj["codecName"] = l.codecName;
            lj["estimatedCompressedBytes"] = l.estimatedCompressedBytes;
            lj["minCompressedBytes"] = l.minCompressedBytes;
            lj["maxCompressedBytes"] = l.maxCompressedBytes;
            lj["savedBytes"] = l.savedBytes;
            lj["savedPercent"] = l.savedPercent;
            lj["estimatedBackupSec"] = l.estimatedBackupSec;
            lj["estimatedRestoreSec"] = l.estimatedRestoreSec;
            lj["estimatedThroughputMBs"] = l.estimatedThroughputMBs;
            lj["estimatedRamMb"] = l.estimatedRamMb;
            lvls.push_back(std::move(lj));
        }
        res["levels"] = std::move(lvls);
        return AllocCString(res.dump());
    } catch (...) {
        res["valid"] = false;
        return AllocCString(res.dump());
    }
}

PDS_API int32_t pds_open_in_explorer(const char* pathOrUrlUtf8, int32_t createDirIfMissing) {
    if (!pathOrUrlUtf8 || pathOrUrlUtf8[0] == '\0') return 0;
    std::string target = pathOrUrlUtf8;
    if (createDirIfMissing) {
        std::error_code ec;
        std::filesystem::create_directories(Platform::Utf8StringToPath(target), ec);
    }
#ifdef _WIN32
    std::wstring wTarget = Utf8ToWide(target);
    HINSTANCE res = ShellExecuteW(NULL, L"open", wTarget.c_str(), NULL, NULL, SW_SHOWNORMAL);
    return (reinterpret_cast<INT_PTR>(res) > 32) ? 1 : 0;
#elif defined(__APPLE__)
    int rc = std::system(("open " + Platform::ShellEscapeSingleQuoted(target) + " >/dev/null 2>&1 &").c_str());
    return (rc == 0) ? 1 : 0;
#else
    int rc = std::system(("xdg-open " + Platform::ShellEscapeSingleQuoted(target) + " >/dev/null 2>&1 &").c_str());
    return (rc == 0) ? 1 : 0;
#endif
}

PDS_API int32_t pds_start_backup_json(const char* configJsonUtf8) {
    EnsureInitialized();
    if (!configJsonUtf8 || !g_backupEngine) return 0;

    try {
        json j = json::parse(configJsonUtf8);
        BackupConfig cfg;
        cfg.profileName = j.value("profileName", "My Backup");
        for (const auto& s : j["sourcePaths"]) {
            cfg.sourcePaths.push_back(Utf8ToPath(s.get<std::string>()));
        }
        cfg.destinationDirectory = Utf8ToPath(j.value("destinationDirectory", ""));
        cfg.backupType = IntToBackupType(j.value("backupType", 0));
        cfg.compressionLevel = IntToCompressionLevel(j.value("compressionLevel", 4));
        cfg.enableEncryption = j.value("enableEncryption", false);
        cfg.encryptionPassword = j.value("encryptionPassword", "");
        if (j.contains("excludePatterns") && j["excludePatterns"].is_array()) {
            for (const auto& pat : j["excludePatterns"]) {
                cfg.excludePatterns.push_back(pat.get<std::string>());
            }
        }

        if (cfg.backupType != BackupType::Full) {
            cfg.parentBackupArchivePath = Catalog::FindParentBackupArchive(
                cfg.destinationDirectory,
                cfg.profileName,
                cfg.backupType,
                cfg.encryptionPassword
            );
        }

        {
            std::lock_guard<std::mutex> lock(g_cbMutex);
            g_backupCbReady = false;
            g_backupCbOk = false;
            g_backupCbMsg.clear();
        }

        bool started = g_backupEngine->StartBackup(cfg, [](bool ok, const std::string& msg) {
            std::lock_guard<std::mutex> lock(g_cbMutex);
            g_backupCbReady = true;
            g_backupCbOk = ok;
            g_backupCbMsg = msg;
        });
        return started ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

PDS_API int32_t pds_start_restore_json(const char* configJsonUtf8) {
    EnsureInitialized();
    if (!configJsonUtf8 || !g_restoreEngine) return 0;

    try {
        json j = json::parse(configJsonUtf8);
        RestoreConfig cfg;
        cfg.archivePath = Utf8ToPath(j.value("archivePath", ""));
        cfg.destinationDirectory = Utf8ToPath(j.value("destinationDirectory", ""));
        cfg.restoreToOriginal = j.value("restoreToOriginal", false);
        if (j.contains("selectedRelativePaths") && j["selectedRelativePaths"].is_array()) {
            for (const auto& p : j["selectedRelativePaths"]) {
                cfg.selectedRelativePaths.push_back(p.get<std::string>());
            }
        }
        int policy = j.value("conflictPolicy", 0);
        cfg.conflictPolicy = (policy == 1) ? ConflictResolution::Skip
                           : (policy == 2) ? ConflictResolution::KeepBothWithTimestamp
                                           : ConflictResolution::Overwrite;
        cfg.verifyIntegrityAfterRestore = j.value("verifyIntegrityAfterRestore", true);
        cfg.encryptionPassword = j.value("encryptionPassword", "");

        {
            std::lock_guard<std::mutex> lock(g_cbMutex);
            g_restoreCbReady = false;
            g_restoreCbOk = false;
            g_restoreCbMsg.clear();
        }

        bool started = g_restoreEngine->StartRestore(cfg, [](const RestoreResult& res) {
            std::lock_guard<std::mutex> lock(g_cbMutex);
            g_restoreCbReady = true;
            g_restoreCbOk = res.success;
            g_restoreCbMsg = res.message;
        });
        return started ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

PDS_API const char* pds_get_task_progress_json(int32_t isBackup) {
    EnsureInitialized();
    TaskProgress& prog = (isBackup != 0) ? g_backupEngine->GetProgress() : g_restoreEngine->GetProgress();

    TaskStatus st = prog.status.load();
    bool isRunning = prog.isRunning.load();
    bool isPaused = prog.isPaused.load();
    double pct = prog.percent.load();
    if (st == TaskStatus::Completed) pct = 1.0;
    if (pct < 0.0) pct = 0.0;
    if (pct > 1.0) pct = 1.0;

    int64_t elMs = prog.GetActiveElapsedMs();
    if (isRunning && !isPaused) {
        prog.elapsedMs = elMs;
        prog.elapsedSec = (elMs + 500) / 1000;
    }

    size_t totFiles = prog.totalFiles.load();
    size_t curFiles = (st == TaskStatus::Completed)
        ? totFiles
        : std::min<size_t>(totFiles, prog.currentFileIndex.load());

    uint64_t totBytes = prog.totalBytes.load();
    uint64_t curBytes = (st == TaskStatus::Completed)
        ? totBytes
        : std::min<uint64_t>(totBytes, prog.bytesProcessed.load());

    double elSeconds = static_cast<double>(elMs) / 1000.0;
    double speedMBs = 0.0;
    int64_t remSec = -1;

    if (st == TaskStatus::Completed) {
        speedMBs = (elSeconds > 0.05 && curBytes > 0)
            ? ((static_cast<double>(curBytes) / (1024.0 * 1024.0)) / elSeconds)
            : prog.speedMBs.load();
        remSec = 0;
    } else if (isPaused) {
        speedMBs = prog.frozenSpeedMBs.load();
        remSec = prog.frozenRemSec.load();
    } else if (isRunning) {
        if (elSeconds > 0.15 && curBytes > 0) {
            speedMBs = (static_cast<double>(curBytes) / (1024.0 * 1024.0)) / elSeconds;
            if (speedMBs > 0.01 && totBytes > curBytes) {
                remSec = static_cast<int64_t>(std::round(
                    static_cast<double>(totBytes - curBytes) / (speedMBs * 1024.0 * 1024.0)));
                if (remSec < 0) remSec = 0;
            }
        } else {
            speedMBs = prog.speedMBs.load();
        }
    }

    json j;
    j["statusCode"] = static_cast<int>(st);
    j["statusText"] = TaskStatusToString(st);
    j["isRunning"] = isRunning;
    j["isBackupBusy"] = g_backupEngine->IsBusy();
    j["isRestoreBusy"] = g_restoreEngine->IsBusy();
    j["isPaused"] = isPaused;
    j["processedFiles"] = curFiles;
    j["totalFiles"] = totFiles;
    j["transferredBytes"] = curBytes;
    j["totalBytes"] = totBytes;
    j["percent"] = pct;
    j["speedMBs"] = speedMBs;
    j["elapsedMs"] = elMs;
    j["remainingSec"] = remSec;

    {
        std::lock_guard<std::mutex> lock(prog.stringMutex);
        j["currentFileName"] = prog.currentFileName;
        j["statusMessage"] = prog.statusMessage;
        j["errorMessage"] = prog.errorMessage;
        j["createdArchivePath"] = prog.createdArchivePath;
    }
    {
        std::lock_guard<std::mutex> lock(g_cbMutex);
        j["callbackReady"] = (isBackup != 0) ? g_backupCbReady : g_restoreCbReady;
        j["callbackSuccess"] = (isBackup != 0) ? g_backupCbOk : g_restoreCbOk;
        j["callbackMessage"] = (isBackup != 0) ? g_backupCbMsg : g_restoreCbMsg;
    }

    return AllocCString(j.dump());
}

PDS_API void pds_toggle_pause(int32_t isBackup) {
    EnsureInitialized();
    if (isBackup != 0) g_backupEngine->TogglePause();
    else g_restoreEngine->TogglePause();
}

PDS_API void pds_request_cancel(int32_t isBackup) {
    EnsureInitialized();
    if (isBackup != 0) g_backupEngine->RequestCancel();
    else g_restoreEngine->RequestCancel();
}

PDS_API void pds_reset_task_progress(int32_t isBackup) {
    EnsureInitialized();
    if (isBackup != 0) {
        g_backupEngine->GetProgress().Reset();
        std::lock_guard<std::mutex> lock(g_cbMutex);
        g_backupCbReady = false;
        g_backupCbMsg.clear();
    } else {
        g_restoreEngine->GetProgress().Reset();
        std::lock_guard<std::mutex> lock(g_cbMutex);
        g_restoreCbReady = false;
        g_restoreCbMsg.clear();
    }
}

PDS_API const char* pds_read_manifest_with_password_json(const char* archivePathUtf8, const char* passwordUtf8) {
    EnsureInitialized();
    json res;
    if (!archivePathUtf8 || archivePathUtf8[0] == '\0') {
        res["success"] = false;
        res["error"] = "Archive path is empty.";
        return AllocCString(res.dump());
    }

    std::filesystem::path archPath = Utf8ToPath(archivePathUtf8);
    std::string pass = passwordUtf8 ? passwordUtf8 : "";
    EncryptedFormat encFmt = CryptoHash::DetectEncryptionFormat(archPath);

    std::string manifestJson;
    if (!Compressor::ReadManifestFromArchive(archPath, manifestJson, pass)) {
        res["success"] = false;
        res["isEncrypted"] = (encFmt != EncryptedFormat::None);
        if (encFmt != EncryptedFormat::None && pass.empty()) {
            res["error"] = "Archive is encrypted. Enter the decryption password above and click Load / Inspect Archive.";
        } else if (encFmt != EncryptedFormat::None) {
            res["error"] = "Decryption failed. Incorrect password or corrupted encrypted header.";
        } else {
            res["error"] = "Could not read manifest from archive.";
        }
        return AllocCString(res.dump());
    }

    BackupManifest manifest;
    if (!Catalog::FromJson(manifestJson, manifest)) {
        res["success"] = false;
        res["error"] = "Failed to parse archive manifest.";
        return AllocCString(res.dump());
    }

    res["success"] = true;
    res["isEncrypted"] = manifest.isEncrypted || (encFmt != EncryptedFormat::None);
    res["manifest"] = json::parse(Catalog::ToJson(manifest));
    return AllocCString(res.dump());
}

PDS_API const char* pds_read_manifest_json(const char* archivePathUtf8) {
    return pds_read_manifest_with_password_json(archivePathUtf8, "");
}

PDS_API const char* pds_verify_archive_json(const char* archivePathUtf8, const char* passwordUtf8) {
    EnsureInitialized();
    std::string pathStr = archivePathUtf8 ? archivePathUtf8 : "";
    std::string passStr = passwordUtf8 ? passwordUtf8 : "";
    ArchiveHealthReport rep = HealthChecker::VerifyArchive(Utf8ToPath(pathStr), passStr);

    json j;
    j["archiveFound"] = rep.archiveFound;
    j["headerValid"] = rep.headerValid;
    j["manifestFound"] = rep.manifestFound;
    j["backupId"] = rep.backupId;
    j["timestampIso"] = rep.timestampIso;
    j["totalEntries"] = rep.totalEntries;
    j["healthyEntries"] = rep.healthyEntries;
    j["corruptedEntries"] = rep.corruptedEntries;
    j["totalBytes"] = rep.totalBytes;
    j["overallArchiveHealthy"] = rep.overallArchiveHealthy;
    j["summaryMessage"] = rep.summaryMessage;

    json recs = json::array();
    for (const auto& r : rep.records) {
        json item;
        item["relativePath"] = r.relativePath;
        item["sizeBytes"] = r.sizeBytes;
        item["compressedBytes"] = r.compressedBytes;
        item["manifestSha256"] = r.manifestSha256;
        item["computedSha256"] = r.computedSha256;
        item["isCrcValid"] = r.isCrcValid;
        item["isShaValid"] = r.isShaValid;
        item["isHealthy"] = r.isHealthy;
        item["statusText"] = r.statusText;
        recs.push_back(item);
    }
    j["records"] = recs;
    return AllocCString(j.dump());
}

PDS_API const char* pds_get_profiles_json(void) {
    EnsureInitialized();
    auto profiles = g_taskScheduler->GetProfiles();
    json arr = json::array();
    for (const auto& p : profiles) {
        json item;
        item["id"] = p.id;
        item["name"] = p.name;
        item["sourcePaths"] = p.sourcePaths;
        item["destinationDirectory"] = p.destinationDirectory;
        item["backupType"] = static_cast<int>(p.backupType);
        item["backupTypeLabel"] = BackupTypeToString(p.backupType);
        item["compressionLevel"] = CompressionLevelToIndex(p.compressionLevel);
        item["excludePatterns"] = p.excludePatterns;
        item["enableEncryption"] = p.enableEncryption;
        item["encryptionPassword"] = p.encryptionPassword;
        item["scheduleEnabled"] = p.scheduleEnabled;
        item["scheduleIntervalMinutes"] = p.scheduleIntervalMinutes;
        item["lastRunEpoch"] = p.lastRunEpoch;
        item["lastRunStatus"] = p.lastRunStatus;
        arr.push_back(item);
    }
    return AllocCString(arr.dump());
}

PDS_API int32_t pds_add_or_update_profile_json(const char* profileJsonUtf8) {
    EnsureInitialized();
    if (!profileJsonUtf8) return 0;
    try {
        json j = json::parse(profileJsonUtf8);
        BackupProfile p;
        p.id = j.value("id", "PROF_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));
        p.name = j.value("name", "Scheduled Backup");
        if (j.contains("sourcePaths") && j["sourcePaths"].is_array()) {
            for (const auto& s : j["sourcePaths"]) p.sourcePaths.push_back(s.get<std::string>());
        }
        p.destinationDirectory = j.value("destinationDirectory", "");
        p.backupType = IntToBackupType(j.value("backupType", 0));
        p.compressionLevel = IntToCompressionLevel(j.value("compressionLevel", 4));
        if (j.contains("excludePatterns") && j["excludePatterns"].is_array()) {
            for (const auto& pat : j["excludePatterns"]) p.excludePatterns.push_back(pat.get<std::string>());
        }
        p.enableEncryption = j.value("enableEncryption", false);
        p.encryptionPassword = j.value("encryptionPassword", "");
        p.scheduleEnabled = j.value("scheduleEnabled", false);
        p.scheduleIntervalMinutes = (std::max)(1, j.value("scheduleIntervalMinutes", 60));
        p.lastRunEpoch = j.value("lastRunEpoch", 0LL);
        p.lastRunStatus = j.value("lastRunStatus", "Never executed");

        g_taskScheduler->AddOrUpdateProfile(p);
        return 1;
    } catch (...) {
        return 0;
    }
}

PDS_API int32_t pds_delete_profile(const char* profileIdUtf8) {
    EnsureInitialized();
    if (!profileIdUtf8) return 0;
    g_taskScheduler->DeleteProfile(profileIdUtf8);
    return 1;
}

PDS_API int32_t pds_run_profile(const char* profileIdUtf8) {
    EnsureInitialized();
    if (!profileIdUtf8) return 0;

    {
        std::lock_guard<std::mutex> lock(g_cbMutex);
        g_backupCbReady = false;
        g_backupCbOk = false;
        g_backupCbMsg.clear();
    }

    bool ok = g_taskScheduler->RunProfile(profileIdUtf8, [](bool success, const std::string& msg) {
        std::lock_guard<std::mutex> lock(g_cbMutex);
        g_backupCbReady = true;
        g_backupCbOk = success;
        g_backupCbMsg = msg;
    });
    return ok ? 1 : 0;
}

PDS_API const char* pds_get_activity_log_json(void) {
    EnsureInitialized();
    auto events = ActivityLog::GetEvents();
    json arr = json::array();
    for (const auto& ev : events) {
        json item;
        item["timestampIso"] = ev.timestampIso;
        item["operationType"] = ev.operationType;
        item["profileName"] = ev.profileName;
        item["archivePath"] = ev.archivePath;
        item["totalFiles"] = ev.totalFiles;
        item["originalBytes"] = ev.originalBytes;
        item["compressedBytes"] = ev.compressedBytes;
        item["durationMs"] = ev.durationMs;
        item["isSuccess"] = ev.isSuccess;
        item["details"] = ev.details;
        arr.push_back(item);
    }
    return AllocCString(arr.dump());
}

PDS_API const char* pds_get_backup_stats_json(void) {
    EnsureInitialized();
    auto st = ActivityLog::GetBackupStats();
    json j;
    j["totalProtectedBytes"] = st.totalProtectedBytes;
    j["totalBackups"] = st.totalBackups;
    j["lastBackupIso"] = st.lastBackupIso;
    return AllocCString(j.dump());
}

PDS_API void pds_clear_activity_log(void) {
    EnsureInitialized();
    ActivityLog::Clear();
}

static const char* ToolActionResultToCString(const ToolActionResult& r) {
    json j;
    j["success"] = r.success;
    j["usedElevation"] = r.usedElevation;
    j["cancelled"] = r.cancelled;
    j["exitCode"] = r.exitCode;
    j["summary"] = r.summary;
    j["outputPath"] = r.outputPath;
    j["consoleOutput"] = r.consoleOutput;
    j["bytesProcessed"] = r.bytesProcessed;
    j["itemsProcessed"] = r.itemsProcessed;
    return AllocCString(j.dump());
}

PDS_API const char* pds_select_save_file_dialog(
    uintptr_t hwndVal,
    const char* titleUtf8,
    const char* filterNameUtf8,
    const char* filterSpecUtf8,
    const char* defaultExtUtf8,
    const char* defaultNameUtf8,
    const char* initialDirUtf8
) {
    std::string outPath;
    std::string title = titleUtf8 ? titleUtf8 : "Save File";
    std::string fName = filterNameUtf8 ? filterNameUtf8 : "All Files";
    std::string fSpec = filterSpecUtf8 ? filterSpecUtf8 : "*.*";
    std::string dExt = defaultExtUtf8 ? defaultExtUtf8 : "";
    std::string dName = defaultNameUtf8 ? defaultNameUtf8 : "";
    std::string initDir = initialDirUtf8 ? initialDirUtf8 : "";
    if (FileDialogs::SaveFile(reinterpret_cast<HWND>(hwndVal), title, fName, fSpec, dExt, dName, outPath, initDir)) {
        return AllocCString(outPath);
    }
    return AllocCString("");
}

PDS_API int32_t pds_tool_is_elevated(void) {
    return SystemTools::IsProcessElevated() ? 1 : 0;
}

PDS_API const char* pds_tool_exec_action_json(const char* actionJsonUtf8) {
    EnsureInitialized();
    ToolActionResult r;
    if (!actionJsonUtf8) {
        r.summary = "Empty request.";
        return ToolActionResultToCString(r);
    }
    try {
        json req = json::parse(actionJsonUtf8);
        std::string op = req.value("op", "");

        if (op == "emergency_media") {
            wchar_t exeBuf[MAX_PATH] = {0};
            GetModuleFileNameW(NULL, exeBuf, MAX_PATH);
            std::filesystem::path appDir = std::filesystem::path(exeBuf).parent_path();
            std::filesystem::path target = Utf8ToPath(req.value("targetPath", ""));
            bool asIso = req.value("asIsoImage", true);
            bool includeWinRe = req.value("includeWinRE", true);
            r = SystemTools::CreateEmergencyMedia(appDir, target, asIso, includeWinRe);
        } else if (op == "add_boot_entry") {
            std::string title = req.value("entryTitle", "Preserve Data Studio Recovery");
            int timeout = req.value("timeoutSeconds", 10);
            std::filesystem::path bakDir = Utf8ToPath(AppSettings::Instance().Get().defaultDestinationDirectory) / "BCD_Backups";
            r = SystemTools::AddRecoveryBootEntry(title, timeout, bakDir);
        } else if (op == "remove_boot_entry") {
            std::string ident = req.value("identifier", "");
            std::filesystem::path bakDir = Utf8ToPath(AppSettings::Instance().Get().defaultDestinationDirectory) / "BCD_Backups";
            r = SystemTools::RemoveBootEntry(ident, bakDir);
        } else if (op == "export_tasks") {
            std::filesystem::path dest = Utf8ToPath(req.value("destPath", ""));
            std::vector<std::string> ids;
            if (req.contains("profileIds") && req["profileIds"].is_array()) {
                for (const auto& s : req["profileIds"]) ids.push_back(s.get<std::string>());
            }
            r = SystemTools::ExportTasksToFile(g_taskScheduler.get(), dest, ids);
        } else if (op == "inspect_tasks") {
            std::string insp = SystemTools::InspectTasksFileJson(Utf8ToPath(req.value("srcPath", "")));
            json parsed = json::parse(insp);
            json out;
            out["success"] = parsed.value("valid", false);
            out["summary"] = parsed.value("valid", false)
                ? ("Found " + std::to_string(parsed.value("taskCount", 0)) + " task(s).")
                : parsed.value("error", "Invalid task bundle.");
            out["extra"] = parsed;
            return AllocCString(out.dump());
        } else if (op == "import_tasks") {
            std::filesystem::path src = Utf8ToPath(req.value("srcPath", ""));
            bool overwrite = req.value("overwriteExisting", false);
            r = SystemTools::ImportTasksFromFile(g_taskScheduler.get(), src, overwrite);
        } else if (op == "mount_image") {
            r = SystemTools::MountArchive(
                Utf8ToPath(req.value("archivePath", "")),
                req.value("driveLetter", ""),
                req.value("password", "")
            );
        } else if (op == "unmount_image") {
            r = SystemTools::UnmountArchive(req.value("driveLetterOrId", ""));
        } else if (op == "merge_images") {
            std::vector<std::filesystem::path> ins;
            std::vector<std::string> passes;
            if (req.contains("inputPaths") && req["inputPaths"].is_array()) {
                for (const auto& p : req["inputPaths"]) ins.push_back(Utf8ToPath(p.get<std::string>()));
            }
            if (req.contains("passwords") && req["passwords"].is_array()) {
                for (const auto& pw : req["passwords"]) passes.push_back(pw.get<std::string>());
            }
            r = SystemTools::MergeArchives(
                ins,
                passes,
                Utf8ToPath(req.value("outputPath", "")),
                req.value("profileName", "Merged Image"),
                req.value("compressionLevel", 2),
                req.value("enableEncryption", false),
                req.value("outputPassword", ""),
                req.value("honorDeletions", true)
            );
        } else if (op == "delete_image") {
            r = SystemTools::DeleteArchive(Utf8ToPath(req.value("archivePath", "")), req.value("permanentShred", false));
        } else if (op == "migrate_vault") {
            r = SystemTools::MigrateVaultDirectory(
                Utf8ToPath(req.value("oldDir", "")),
                Utf8ToPath(req.value("newDir", "")),
                req.value("moveFiles", false)
            );
        } else if (op == "batch_profile_dest") {
            std::vector<std::string> ids;
            if (req.contains("profileIds") && req["profileIds"].is_array()) {
                for (const auto& s : req["profileIds"]) ids.push_back(s.get<std::string>());
            }
            r = SystemTools::BatchUpdateProfileDestinations(g_taskScheduler.get(), ids, Utf8ToPath(req.value("newDest", "")));
        } else if (op == "clean_cache") {
            r = SystemTools::CleanOrphanTempCache();
        } else if (op == "wipe_folder") {
            r = SystemTools::Instance().WipeFolderSecurely(
                Utf8ToPath(req.value("folderPath", "")),
                req.value("passes", 1)
            );
        } else if (op == "format_drive") {
            r = SystemTools::FormatRemovableDrive(
                req.value("driveLetter", ""),
                req.value("fileSystem", "NTFS"),
                req.value("volumeLabel", "PDS_DATA"),
                req.value("quickFormat", true)
            );
        } else if (op == "backup_mbr") {
            r = SystemTools::BackupDiskMbrSector(req.value("diskNumber", 0), Utf8ToPath(req.value("outBinPath", "")));
        } else if (op == "repair_mbr") {
            std::filesystem::path bakDir = Utf8ToPath(AppSettings::Instance().Get().defaultDestinationDirectory) / "MBR_Backups";
            r = SystemTools::RepairDriveMbrAndBootSector(req.value("driveLetter", ""), req.value("diskNumber", 0), bakDir);
        } else if (op == "repair_vss") {
            r = SystemTools::RepairVssService(req.value("reregisterComDlls", true));
        } else if (op == "repair_wmi") {
            r = SystemTools::RepairWmiRepository(req.value("deepReset", false));
        } else if (op == "pxe_firewall") {
            r = SystemTools::ConfigurePxeFirewallRules(req.value("tftpPort", 69), req.value("dhcpPort", 4011));
        } else if (op == "clear_logs") {
            r.success = SystemTools::ClearToolLogs();
            r.summary = r.success ? "Cleared system tools console log." : "Failed clearing logs.";
        } else if (op == "export_logs") {
            std::filesystem::path dst = Utf8ToPath(req.value("destPath", ""));
            r.success = SystemTools::ExportCombinedLogs(dst);
            r.outputPath = PathToUtf8(dst);
            r.summary = r.success ? ("Exported combined logs to " + PathToUtf8(dst.filename())) : "Failed exporting logs.";
        } else {
            r.summary = "Unknown tool operation: " + op;
        }
    } catch (const std::exception& e) {
        r.summary = std::string("Tool error: ") + e.what();
    }
    return ToolActionResultToCString(r);
}

PDS_API const char* pds_tool_get_boot_menu_json(int32_t attemptElev) {
    EnsureInitialized();
    BootMenuStatus st = SystemTools::QueryWinREAndBootStatus(attemptElev != 0);
    json j;
    j["isElevated"] = st.isElevated;
    j["querySucceeded"] = st.querySucceeded;
    j["winreAvailable"] = st.winreAvailable;
    j["winreLocation"] = st.winreLocation;
    j["rawOutput"] = st.rawOutput;
    json arr = json::array();
    for (const auto& e : st.entries) {
        json item;
        item["identifier"] = e.identifier;
        item["description"] = e.description;
        item["device"] = e.device;
        item["path"] = e.path;
        item["isCurrent"] = e.isCurrent;
        item["isPreserveRecovery"] = e.isPreserveRecovery;
        arr.push_back(item);
    }
    j["entries"] = arr;
    return AllocCString(j.dump());
}

PDS_API const char* pds_tool_get_mount_state_json(void) {
    EnsureInitialized();
    json j;
    j["availableLetters"] = SystemTools::GetAvailableDriveLetters();
    json arr = json::array();
    for (const auto& m : SystemTools::ListMountedArchives()) {
        json item;
        item["id"] = m.id;
        item["driveLetter"] = m.driveLetter;
        item["archivePath"] = m.archivePath;
        item["backingDir"] = m.backingDir;
        item["mountedAtIso"] = m.mountedAtIso;
        item["fileCount"] = m.fileCount;
        item["totalBytes"] = m.totalBytes;
        item["isActiveInOs"] = m.isActiveInOs;
        arr.push_back(item);
    }
    j["mounted"] = arr;
    return AllocCString(j.dump());
}

PDS_API const char* pds_tool_scan_catalog_json(const char* dirsJsonUtf8) {
    EnsureInitialized();
    std::vector<std::filesystem::path> dirs;
    dirs.push_back(Utf8ToPath(AppSettings::Instance().Get().defaultDestinationDirectory));
    std::string openDir = AppSettings::Instance().Get().defaultArchiveOpenDirectory;
    if (!openDir.empty()) dirs.push_back(Utf8ToPath(openDir));
    if (dirsJsonUtf8 && dirsJsonUtf8[0] != '\0') {
        try {
            json arr = json::parse(dirsJsonUtf8);
            if (arr.is_array()) {
                for (const auto& d : arr) {
                    std::string s = d.get<std::string>();
                    if (!s.empty()) dirs.push_back(Utf8ToPath(s));
                }
            }
        } catch (...) {}
    }

    auto items = SystemTools::ScanArchiveCatalog(dirs);
    json out = json::array();
    for (const auto& it : items) {
        json obj;
        obj["archivePath"] = it.archivePath;
        obj["fileName"] = it.fileName;
        obj["formatLabel"] = it.formatLabel;
        obj["fileSize"] = it.fileSize;
        obj["modifiedEpoch"] = it.modifiedEpoch;
        obj["modifiedIso"] = it.modifiedIso;
        obj["isEncrypted"] = it.isEncrypted;
        obj["isSealed"] = it.isSealed;
        obj["isChainParent"] = it.isChainParent;
        obj["profileName"] = it.profileName;
        out.push_back(obj);
    }
    return AllocCString(out.dump());
}

PDS_API const char* pds_tool_get_storage_paths_json(void) {
    EnsureInitialized();
    const auto& s = AppSettings::Instance().Get();
    json j;
    j["defaultDestinationDirectory"] = s.defaultDestinationDirectory;
    j["defaultArchiveOpenDirectory"] = s.defaultArchiveOpenDirectory;
    j["tempCacheBytes"] = SystemTools::MeasureTempCacheBytes();
    std::error_code ec;
    j["defaultDestExists"] = std::filesystem::exists(Utf8ToPath(s.defaultDestinationDirectory), ec);
    return AllocCString(j.dump());
}

PDS_API int32_t pds_tool_wipe_free_space_start(const char* driveRootUtf8, int32_t passes) {
    EnsureInitialized();
    if (!driveRootUtf8) return 0;
    return SystemTools::Instance().StartWipeFreeSpace(driveRootUtf8, passes).success ? 1 : 0;
}

PDS_API const char* pds_tool_wipe_progress_json(void) {
    auto& tp = SystemTools::Instance().GetAsyncToolProgress();
    json j;
    j["isRunning"] = tp.isRunning.load();
    j["cancelRequested"] = tp.cancelRequested.load();
    j["percent"] = tp.percent.load();
    j["bytesDone"] = tp.bytesDone.load();
    j["bytesTotal"] = tp.bytesTotal.load();
    j["speedMBs"] = tp.speedMBs.load();
    {
        std::lock_guard<std::mutex> lock(tp.msgMutex);
        j["operationName"] = tp.operationName;
        j["statusMessage"] = tp.statusMessage;
    }
    return AllocCString(j.dump());
}

PDS_API void pds_tool_wipe_cancel(void) {
    SystemTools::Instance().RequestCancelAsyncTool();
}

PDS_API const char* pds_tool_inspect_disks_mbr_ex_json(int32_t diskNumOrMinus1, int32_t attemptElev) {
    EnsureInitialized();
    json j;
    j["isElevated"] = SystemTools::IsProcessElevated();
    json dArr = json::array();
    for (const auto& d : SystemTools::EnumeratePhysicalDisks()) {
        json item;
        item["diskNumber"] = d.diskNumber;
        item["friendlyName"] = d.friendlyName;
        item["partitionStyle"] = d.partitionStyle;
        item["busType"] = d.busType;
        item["sizeBytes"] = d.sizeBytes;
        item["healthStatus"] = d.healthStatus;
        item["isBoot"] = d.isBoot;
        item["isSystem"] = d.isSystem;
        item["isReadOnly"] = d.isReadOnly;
        dArr.push_back(item);
    }
    j["disks"] = dArr;
    if (diskNumOrMinus1 >= 0) {
        MbrInspectResult m = SystemTools::InspectDiskMbrSector(diskNumOrMinus1, attemptElev != 0);
        json mj;
        mj["success"] = m.success;
        mj["diskNumber"] = m.diskNumber;
        mj["validSignature"] = m.validSignature;
        mj["bootSignature"] = m.bootSignature;
        mj["isGptProtective"] = m.isGptProtective;
        mj["message"] = m.message;
        json parts = json::array();
        for (const auto& pe : m.partitions) {
            json pj;
            pj["slot"] = pe.slot;
            pj["bootable"] = pe.bootable;
            pj["partitionType"] = pe.partitionType;
            pj["startLba"] = pe.startLba;
            pj["sectorCount"] = pe.sectorCount;
            pj["sizeBytes"] = pe.sizeBytes;
            parts.push_back(pj);
        }
        mj["partitions"] = parts;
        j["mbr"] = mj;
    }
    return AllocCString(j.dump());
}

PDS_API const char* pds_tool_inspect_disks_mbr_json(int32_t diskNumOrMinus1) {
    return pds_tool_inspect_disks_mbr_ex_json(diskNumOrMinus1, 0);
}

PDS_API const char* pds_tool_query_vss_json(int32_t deepScan) {
    EnsureInitialized();
    VssDiagnosticStatus st = SystemTools::QueryVssStatus(deepScan != 0);
    json j;
    j["isElevated"] = st.isElevated;
    j["writersQueried"] = st.writersQueried;
    j["rawOutput"] = st.rawOutput;
    json svcs = json::array();
    for (const auto& s : st.services) {
        svcs.push_back({{"serviceName", s.serviceName}, {"displayName", s.displayName}, {"state", s.state}, {"startType", s.startType}, {"running", s.running}});
    }
    j["services"] = svcs;
    json wrs = json::array();
    for (const auto& w : st.writers) {
        wrs.push_back({{"writerName", w.writerName}, {"writerId", w.writerId}, {"state", w.state}, {"lastError", w.lastError}, {"healthy", w.healthy}});
    }
    j["writers"] = wrs;
    return AllocCString(j.dump());
}

PDS_API const char* pds_tool_query_wmi_ex_json(int32_t attemptElev) {
    EnsureInitialized();
    WmiDiagnosticStatus st = SystemTools::QueryWmiStatus(attemptElev != 0);
    json j;
    j["isElevated"] = st.isElevated;
    j["serviceRunning"] = st.serviceRunning;
    j["repositoryConsistent"] = st.repositoryConsistent;
    j["verifyAccessDenied"] = st.verifyAccessDenied;
    j["cimQueryOk"] = st.cimQueryOk;
    j["osCaption"] = st.osCaption;
    j["rawOutput"] = st.rawOutput;
    j["service"] = {
        {"serviceName", st.service.serviceName},
        {"displayName", st.service.displayName},
        {"state", st.service.state},
        {"startType", st.service.startType},
        {"running", st.service.running}
    };
    return AllocCString(j.dump());
}

PDS_API const char* pds_tool_query_wmi_json(void) {
    return pds_tool_query_wmi_ex_json(0);
}

PDS_API const char* pds_tool_pxe_control_json(const char* cmdJsonUtf8) {
    EnsureInitialized();
    json out;
    out["success"] = true;
    try {
        json req = (cmdJsonUtf8 && cmdJsonUtf8[0]) ? json::parse(cmdJsonUtf8) : json::object();
        std::string op = req.value("op", "status");
        if (op == "adapters") {
            json arr = json::array();
            for (const auto& a : SystemTools::GetNetworkAdapters()) {
                arr.push_back({{"name", a.name}, {"ipAddress", a.ipAddress}, {"isLoopback", a.isLoopback}});
            }
            out["adapters"] = arr;
        } else if (op == "start") {
            std::string err;
            bool ok = SystemTools::Instance().StartPxeServer(
                req.value("bindIp", "0.0.0.0"),
                req.value("tftpPort", 69),
                req.value("dhcpPort", 4011),
                req.value("enableProxyDhcp", true),
                Utf8ToPath(req.value("bootRootDir", "")),
                req.value("bootFileName", "boot\\x64\\wdsmgfw.efi"),
                err
            );
            out["success"] = ok;
            out["error"] = err;
        } else if (op == "stop") {
            SystemTools::Instance().StopPxeServer();
        }
    } catch (const std::exception& e) {
        out["success"] = false;
        out["error"] = e.what();
    }
    PxeServerStatus st = SystemTools::Instance().GetPxeStatus();
    out["status"] = {
        {"running", st.running},
        {"bindIp", st.bindIp},
        {"tftpPort", st.tftpPort},
        {"dhcpPort", st.dhcpPort},
        {"proxyDhcpEnabled", st.proxyDhcpEnabled},
        {"bootRootDir", st.bootRootDir},
        {"bootFileName", st.bootFileName},
        {"tftpRequests", st.tftpRequests},
        {"dhcpOffers", st.dhcpOffers},
        {"bytesServed", st.bytesServed},
        {"lastClientIp", st.lastClientIp},
        {"lastRequestedFile", st.lastRequestedFile},
        {"lastError", st.lastError},
        {"recentLogs", st.recentLogs}
    };
    return AllocCString(out.dump());
}

PDS_API const char* pds_tool_get_logs_json(int32_t maxLines) {
    EnsureInitialized();
    size_t n = maxLines > 0 ? static_cast<size_t>(maxLines) : 400;
    json j;
    j["toolLog"] = SystemTools::ReadToolLogText(n);
    j["diagnosticsLog"] = SystemTools::ReadDiagnosticsLogText(n);
    j["activityCount"] = ActivityLog::GetEvents().size();
    j["logsDir"] = SystemTools::GetToolLogsDirectory();
    return AllocCString(j.dump());
}

PDS_API int32_t pds_sysimg_is_system_image(const char* pathUtf8) {
    if (!pathUtf8 || !pathUtf8[0]) return 0;
    return SystemImageEngine::IsSystemImageFile(Utf8ToPath(pathUtf8)) ? 1 : 0;
}

PDS_API const char* pds_sysimg_disks_json(void) {
    EnsureInitialized();
    return AllocCString(SystemImageEngine::DisksToJson(SystemImageEngine::EnumerateDisksAndPartitions()));
}

PDS_API const char* pds_sysimg_plan_json(void) {
    EnsureInitialized();
    return AllocCString(SystemImageEngine::PlanToJson(SystemImageEngine::BuildSystemBackupPlan()));
}

PDS_API const char* pds_sysimg_read_manifest_json(const char* pathUtf8, const char* passwordUtf8) {
    EnsureInitialized();
    std::string p = pathUtf8 ? pathUtf8 : "";
    std::string pw = passwordUtf8 ? passwordUtf8 : "";
    return AllocCString(SystemImageEngine::ManifestToJson(SystemImageEngine::ReadImageManifest(Utf8ToPath(p), pw)));
}

PDS_API const char* pds_sysimg_verify_json(const char* pathUtf8, const char* passwordUtf8) {
    EnsureInitialized();
    std::string p = pathUtf8 ? pathUtf8 : "";
    std::string pw = passwordUtf8 ? passwordUtf8 : "";
    return AllocCString(SystemImageEngine::VerifyToJson(SystemImageEngine::VerifySystemImage(Utf8ToPath(p), pw)));
}

PDS_API const char* pds_sysimg_start_backup_json(const char* reqJsonUtf8) {
    EnsureInitialized();
    json out;
    out["success"] = false;
    try {
        json req = json::parse(reqJsonUtf8 ? reqJsonUtf8 : "{}");
        std::string mode = req.value("mode", "system");
        std::string outPath = req.value("outputPath", "");
        std::string profileName = req.value("profileName", "System Backup");
        int compLevel = req.value("compressionLevel", 2);
        bool encrypt = req.value("encrypt", false);
        std::string password = req.value("password", "");
        std::string err;
        bool ok = false;
        if (mode == "system") {
            ok = SystemImageEngine::Instance().StartSystemBackup(Utf8ToPath(outPath), profileName, compLevel, encrypt, password, err);
        } else {
            int diskNum = req.value("diskNumber", 0);
            std::vector<int> partNums;
            if (req.contains("partitionNumbers") && req["partitionNumbers"].is_array()) {
                for (const auto& v : req["partitionNumbers"]) {
                    if (v.is_number_integer()) partNums.push_back(v.get<int>());
                }
            }
            ok = SystemImageEngine::Instance().StartDiskPartitionBackup(diskNum, partNums, Utf8ToPath(outPath), profileName, compLevel, encrypt, password, err);
        }
        out["success"] = ok;
        out["error"] = err;
    } catch (const std::exception& e) {
        out["error"] = e.what();
    }
    return AllocCString(out.dump());
}

PDS_API const char* pds_sysimg_start_restore_json(const char* reqJsonUtf8) {
    EnsureInitialized();
    json out;
    out["success"] = false;
    try {
        json req = json::parse(reqJsonUtf8 ? reqJsonUtf8 : "{}");
        std::string imgPath = req.value("imagePath", "");
        std::string password = req.value("password", "");
        int targetDisk = req.value("targetDiskNumber", -1);
        int srcPartIdx = req.value("sourcePartitionIndex", -1);
        std::string targetDrv = req.value("targetPartitionDrive", "");
        bool repairBoot = req.value("repairBootWithBcdboot", true);
        std::string err;
        bool ok = SystemImageEngine::Instance().StartRestoreImage(
            Utf8ToPath(imgPath), password, targetDisk, srcPartIdx, targetDrv, repairBoot, err);
        out["success"] = ok;
        out["error"] = err;
    } catch (const std::exception& e) {
        out["error"] = e.what();
    }
    return AllocCString(out.dump());
}

PDS_API const char* pds_sysimg_progress_json(void) {
    EnsureInitialized();
    return AllocCString(SystemImageEngine::Instance().GetProgressJson());
}

PDS_API void pds_sysimg_cancel(void) {
    SystemImageEngine::Instance().RequestCancel();
}

PDS_API void pds_sysimg_reset(void) {
    SystemImageEngine::Instance().ResetProgress();
}

} // extern "C"

namespace {

#ifdef _WIN32
constexpr const wchar_t* kDaemonPipeName = L"\\\\.\\pipe\\PreserveDataStudioEngine";
constexpr const wchar_t* kDaemonRunRegPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kDaemonRunValueName = L"PreserveDataEngine";

std::string DaemonPipeRequestInternal(const std::string& reqJson, int timeoutMs) {
    const DWORD waitMs = (timeoutMs > 0) ? static_cast<DWORD>(timeoutMs) : 120;
    const DWORD ioTimeoutMs = (timeoutMs > 1500) ? static_cast<DWORD>(timeoutMs) : 1500;
    if (!WaitNamedPipeW(kDaemonPipeName, waitMs)) {
        return R"({"ok":false,"running":false})";
    }
    HANDLE hPipe = CreateFileW(
        kDaemonPipeName,
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_OVERLAPPED,
        nullptr);
    if (hPipe == INVALID_HANDLE_VALUE) {
        return R"({"ok":false,"running":false})";
    }

    std::string payload = reqJson;
    if (payload.empty() || payload.back() != '\n') payload.push_back('\n');

    HANDLE hEv = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!hEv) {
        CloseHandle(hPipe);
        return R"({"ok":false,"running":false,"error":"event_failed"})";
    }

    size_t sent = 0;
    while (sent < payload.size()) {
        ResetEvent(hEv);
        OVERLAPPED ov{};
        ov.hEvent = hEv;
        DWORD toWrite = static_cast<DWORD>((std::min)(payload.size() - sent, size_t{65536}));
        DWORD written = 0;
        BOOL wOk = WriteFile(hPipe, payload.data() + sent, toWrite, &written, &ov);
        if (!wOk && GetLastError() == ERROR_IO_PENDING) {
            if (WaitForSingleObject(hEv, ioTimeoutMs) == WAIT_OBJECT_0) {
                wOk = GetOverlappedResult(hPipe, &ov, &written, FALSE);
            } else {
                CancelIoEx(hPipe, &ov);
                DWORD dummy = 0;
                GetOverlappedResult(hPipe, &ov, &dummy, TRUE);
                CloseHandle(hEv);
                CloseHandle(hPipe);
                return R"({"ok":false,"running":false,"error":"write_timeout"})";
            }
        }
        if (!wOk || written == 0) {
            CloseHandle(hEv);
            CloseHandle(hPipe);
            return R"({"ok":false,"running":false,"error":"write_failed"})";
        }
        sent += written;
    }

    std::string resp;
    resp.reserve(1024);
    char buf[8192];
    constexpr size_t kMaxResp = 4 * 1024 * 1024;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(ioTimeoutMs);
    while (resp.size() < kMaxResp) {
        auto now = std::chrono::steady_clock::now();
        if (now >= deadline) break;
        DWORD remainMs = static_cast<DWORD>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline - now).count());
        if (remainMs == 0) remainMs = 1;

        ResetEvent(hEv);
        OVERLAPPED ov{};
        ov.hEvent = hEv;
        DWORD readBytes = 0;
        BOOL rOk = ReadFile(hPipe, buf, sizeof(buf), &readBytes, &ov);
        if (!rOk && GetLastError() == ERROR_IO_PENDING) {
            if (WaitForSingleObject(hEv, remainMs) == WAIT_OBJECT_0) {
                rOk = GetOverlappedResult(hPipe, &ov, &readBytes, FALSE);
            } else {
                CancelIoEx(hPipe, &ov);
                DWORD dummy = 0;
                GetOverlappedResult(hPipe, &ov, &dummy, TRUE);
                break;
            }
        }
        if (!rOk || readBytes == 0) break;
        resp.append(buf, readBytes);
        auto nl = resp.find('\n');
        if (nl != std::string::npos) {
            resp.resize(nl);
            break;
        }
    }
    CloseHandle(hEv);
    CloseHandle(hPipe);
    if (resp.empty()) return R"({"ok":false,"running":false,"error":"empty_response"})";
    return resp;
}
#else
std::string DaemonPipeRequestInternal(const std::string& reqJson, int timeoutMs) {
    std::string sockPath = Platform::GetDaemonSocketPath();
    if (sockPath.size() >= sizeof(sockaddr_un::sun_path)) {
        return R"({"ok":false,"running":false})";
    }
    int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0) return R"({"ok":false,"running":false})";
    int ms = timeoutMs > 0 ? timeoutMs : 1500;
    struct timeval tv{};
    tv.tv_sec = ms / 1000;
    tv.tv_usec = (ms % 1000) * 1000;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);
    if (::connect(fd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(fd);
        return R"({"ok":false,"running":false})";
    }
    std::string payload = reqJson;
    if (payload.empty() || payload.back() != '\n') payload.push_back('\n');
    size_t sent = 0;
    while (sent < payload.size()) {
        ssize_t n = ::send(fd, payload.data() + sent, payload.size() - sent, 0);
        if (n <= 0) break;
        sent += static_cast<size_t>(n);
    }
    std::string resp;
    char buf[8192];
    while (resp.size() < 4 * 1024 * 1024) {
        ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) break;
        resp.append(buf, static_cast<size_t>(n));
        auto nl = resp.find('\n');
        if (nl != std::string::npos) {
            resp.resize(nl);
            break;
        }
    }
    ::close(fd);
    if (resp.empty()) return R"({"ok":false,"running":false})";
    return resp;
}

std::filesystem::path GetPosixAutostartFilePath() {
#ifdef __APPLE__
    return Platform::GetHomeDirectory() / "Library" / "LaunchAgents" / "studio.preservedata.engine.plist";
#else
    auto cfg = Platform::GetEnvString("XDG_CONFIG_HOME");
    std::filesystem::path base = cfg.empty() ? (Platform::GetHomeDirectory() / ".config") : std::filesystem::path(cfg);
    return base / "autostart" / "preservedata-engine.desktop";
#endif
}
#endif

} // namespace

extern "C" {

PDS_API const char* pds_daemon_request_json(const char* requestJsonUtf8, int32_t timeoutMs) {
    std::string req = requestJsonUtf8 ? requestJsonUtf8 : R"({"cmd":"ping"})";
    return AllocCString(DaemonPipeRequestInternal(req, timeoutMs));
}

PDS_API int32_t pds_daemon_start(const char* exeDirUtf8) {
    std::string pingResp = DaemonPipeRequestInternal(R"({"cmd":"ping"})", 80);
    auto pingJson = json::parse(pingResp, nullptr, false);
    if (pingJson.is_object() && pingJson.value("ok", false)) {
        return 1; // Already running
    }
#ifdef _WIN32
    std::wstring dirW;
    if (exeDirUtf8 && exeDirUtf8[0]) {
        dirW = Utf8ToWide(exeDirUtf8);
    } else {
        wchar_t selfPath[MAX_PATH] = {0};
        if (GetModuleFileNameW(nullptr, selfPath, MAX_PATH)) {
            dirW = std::filesystem::path(selfPath).parent_path().wstring();
        }
    }
    std::filesystem::path daemonPath = std::filesystem::path(dirW) / L"PreserveDataEngine.exe";
    std::error_code ec;
    if (!std::filesystem::exists(daemonPath, ec)) {
        return 0;
    }

    std::wstring cmdLine = L"\"" + daemonPath.wstring() + L"\"";
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    BOOL started = CreateProcessW(
        daemonPath.c_str(),
        &cmdLine[0],
        nullptr,
        nullptr,
        FALSE,
        DETACHED_PROCESS | CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP,
        nullptr,
        dirW.empty() ? nullptr : dirW.c_str(),
        &si,
        &pi);
    if (!started) {
        return 0;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
#else
    std::filesystem::path dir = (exeDirUtf8 && exeDirUtf8[0])
        ? std::filesystem::path(exeDirUtf8)
        : Platform::GetCurrentExecutablePath().parent_path();
    std::filesystem::path daemonPath = dir / "PreserveDataEngine";
    std::error_code ec;
    if (!std::filesystem::exists(daemonPath, ec)) {
        return 0;
    }
    pid_t pid = ::fork();
    if (pid < 0) return 0;
    if (pid == 0) {
        ::setsid();
        std::string pStr = daemonPath.string();
        char* const argv[] = { const_cast<char*>(pStr.c_str()), nullptr };
        ::execv(pStr.c_str(), argv);
        ::_exit(127);
    }
    return 1;
#endif
}

PDS_API int32_t pds_daemon_stop(void) {
    std::string resp = DaemonPipeRequestInternal(R"({"cmd":"shutdown"})", 300);
    auto j = json::parse(resp, nullptr, false);
    return (j.is_object() && j.value("ok", false)) ? 1 : 0;
}

PDS_API int32_t pds_daemon_get_autostart(void) {
#ifdef _WIN32
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kDaemonRunRegPath, 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return 0;
    }
    DWORD type = 0;
    DWORD size = 0;
    LONG rc = RegQueryValueExW(hKey, kDaemonRunValueName, nullptr, &type, nullptr, &size);
    RegCloseKey(hKey);
    return (rc == ERROR_SUCCESS && type == REG_SZ && size > sizeof(wchar_t)) ? 1 : 0;
#else
    std::error_code ec;
    return std::filesystem::exists(GetPosixAutostartFilePath(), ec) ? 1 : 0;
#endif
}

PDS_API int32_t pds_daemon_set_autostart(int32_t enabled, const char* exeDirUtf8) {
#ifdef _WIN32
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, kDaemonRunRegPath, 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return 0;
    }
    LONG rc = ERROR_SUCCESS;
    if (enabled) {
        std::wstring dirW;
        if (exeDirUtf8 && exeDirUtf8[0]) {
            dirW = Utf8ToWide(exeDirUtf8);
        } else {
            wchar_t selfPath[MAX_PATH] = {0};
            if (GetModuleFileNameW(nullptr, selfPath, MAX_PATH)) {
                dirW = std::filesystem::path(selfPath).parent_path().wstring();
            }
        }
        std::wstring val = L"\"" + (std::filesystem::path(dirW) / L"PreserveDataEngine.exe").wstring() + L"\"";
        rc = RegSetValueExW(
            hKey,
            kDaemonRunValueName,
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(val.c_str()),
            static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
    } else {
        rc = RegDeleteValueW(hKey, kDaemonRunValueName);
        if (rc == ERROR_FILE_NOT_FOUND) rc = ERROR_SUCCESS;
    }
    RegCloseKey(hKey);
    return (rc == ERROR_SUCCESS) ? 1 : 0;
#else
    auto path = GetPosixAutostartFilePath();
    std::error_code ec;
    if (!enabled) {
        std::filesystem::remove(path, ec);
        return 1;
    }
    std::filesystem::create_directories(path.parent_path(), ec);
    std::filesystem::path dir = (exeDirUtf8 && exeDirUtf8[0])
        ? std::filesystem::path(exeDirUtf8)
        : Platform::GetCurrentExecutablePath().parent_path();
    std::filesystem::path daemonPath = dir / "PreserveDataEngine";
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return 0;
#ifdef __APPLE__
    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        << "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        << "<plist version=\"1.0\"><dict>\n"
        << "  <key>Label</key><string>studio.preservedata.engine</string>\n"
        << "  <key>ProgramArguments</key><array><string>" << daemonPath.string() << "</string></array>\n"
        << "  <key>RunAtLoad</key><true/>\n"
        << "</dict></plist>\n";
#else
    out << "[Desktop Entry]\n"
        << "Type=Application\n"
        << "Name=Preserve Data Studio Engine\n"
        << "Exec=\"" << daemonPath.string() << "\"\n"
        << "Terminal=false\n"
        << "Hidden=false\n"
        << "X-GNOME-Autostart-enabled=true\n";
#endif
    return out.good() ? 1 : 0;
#endif
}

} // extern "C"
