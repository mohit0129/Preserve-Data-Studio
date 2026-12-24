#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <psapi.h>
#include <sddl.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "../../third_party/json/json.hpp"
#include "../engine/ActivityLog.hpp"
#include "../engine/AppSettings.hpp"
#include "../engine/BackupEngine.hpp"
#include "../engine/ExtData.hpp"
#include "../engine/ShellAssociation.hpp"
#include "../engine/SystemTools.hpp"
#include "../engine/TaskScheduler.hpp"
#include "../ui/StorageManager.hpp"

#pragma comment(lib, "psapi.lib")
#pragma comment(lib, "advapi32.lib")

using json = nlohmann::json;
using namespace PreserveData;

namespace {

constexpr const wchar_t* kPipeName = L"\\\\.\\pipe\\PreserveDataStudioEngine";
constexpr const wchar_t* kSingletonMutexName = L"Local\\PreserveDataStudio_EngineDaemon_v1";
constexpr size_t kMaxRequestBytes = 16 * 1024;

struct DaemonState {
    std::atomic<bool> stopRequested{false};
    HANDLE stopEvent = nullptr;
    int64_t startSteadyMs = 0;

    std::mutex cacheMutex;
    std::string cachedSnapshotPrefix; // JSON object without closing '}' for zero-parse get_snapshot
    std::string cachedDrivesJson = "[]";
    std::atomic<bool> cacheReady{false};

    std::mutex uiMutex;
    DWORD attachedUiPid = 0;
    HANDLE attachedUiHandle = nullptr;

    std::unique_ptr<BackupEngine> backupEngine;
    std::unique_ptr<TaskScheduler> scheduler;
    std::atomic<bool> schedulerActive{false};
};

int64_t NowSteadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

uint64_t GetCurrentWorkingSetBytes() {
    PROCESS_MEMORY_COUNTERS pmc{};
    pmc.cb = sizeof(pmc);
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return static_cast<uint64_t>(pmc.WorkingSetSize);
    }
    return 0;
}

std::string WideToUtf8Local(const std::wstring& wide) {
    if (wide.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), &out[0], len, nullptr, nullptr);
    return out;
}

json BuildDaemonInfoJson(DaemonState& st) {
    json d;
    d["ok"] = true;
    d["running"] = true;
    d["pid"] = static_cast<uint32_t>(GetCurrentProcessId());
    d["uptimeMs"] = (std::max)(int64_t{0}, NowSteadyMs() - st.startSteadyMs);
    d["workingSetBytes"] = GetCurrentWorkingSetBytes();
    d["hwCores"] = static_cast<int>(std::thread::hardware_concurrency());
    d["isElevated"] = SystemTools::IsProcessElevated();
    d["engineReady"] = st.cacheReady.load();
    d["schedulerActive"] = st.schedulerActive.load();
    d["schedulerBusy"] = st.backupEngine ? st.backupEngine->IsBusy() : false;
    {
        std::lock_guard<std::mutex> lock(st.uiMutex);
        d["uiAttached"] = (st.attachedUiPid != 0);
        d["uiPid"] = static_cast<uint32_t>(st.attachedUiPid);
    }
    return d;
}

json BuildSettingsJson() {
    const auto& s = AppSettings::Instance().Get();
    std::string destDir = s.defaultDestinationDirectory;
    if (destDir.empty()) {
        wchar_t userProfile[MAX_PATH] = {0};
        if (GetEnvironmentVariableW(L"USERPROFILE", userProfile, MAX_PATH)) {
            destDir = WideToUtf8Local(userProfile) + "\\PreserveData_Backups";
        }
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
    return j;
}

void RebuildCache(DaemonState& st, bool rescanDrives) {
    AppSettings::Instance().Load();
    ActivityLog::Initialize();
    if (st.scheduler) st.scheduler->Load();

    const ExtDataInfo ext = ExtData::Instance().Get();
    unsigned cores = std::thread::hardware_concurrency();
    if (cores == 0) cores = 4;

    json sys;
    sys["hwCores"] = static_cast<int>(cores);
    sys["version"] = ext.appVersion;
    sys["shortVersion"] = ext.shortVersion;
    sys["buildDate"] = ext.buildDate;
    sys["isShellRegistered"] = ShellAssociation::IsFileTypeRegistered();
    wchar_t up[MAX_PATH] = {0};
    sys["userProfile"] = GetEnvironmentVariableW(L"USERPROFILE", up, MAX_PATH) ? WideToUtf8Local(up) : "";

    json drivesArr = json::array();
    if (rescanDrives) {
        auto drives = StorageManager::DetectConnectedDrives();
        for (const auto& d : drives) {
            json dj;
            dj["rootPath"] = d.rootPath;
            dj["driveLetter"] = d.driveLetter;
            dj["volumeLabel"] = d.volumeLabel;
            dj["fileSystem"] = d.fileSystem;
            dj["categoryLabel"] = d.categoryLabel;
            dj["totalBytes"] = d.totalBytes;
            dj["freeBytes"] = d.freeBytes;
            dj["usedBytes"] = d.usedBytes;
            dj["usedPercent"] = d.usedPercent;
            dj["isReady"] = d.isReady;
            dj["isExternal"] = d.isExternal;
            dj["isSystemDrive"] = d.isSystemDrive;
            drivesArr.push_back(std::move(dj));
        }
    }

    json profilesArr = json::array();
    if (st.scheduler) {
        auto profs = st.scheduler->GetProfiles();
        for (const auto& p : profs) {
            json pj;
            pj["id"] = p.id;
            pj["name"] = p.name;
            pj["sourcePaths"] = p.sourcePaths;
            pj["destinationDirectory"] = p.destinationDirectory;
            pj["backupType"] = static_cast<int>(p.backupType);
            int cIdx = 2;
            switch (p.compressionLevel) {
                case CompressionLevel::Store: cIdx = 0; break;
                case CompressionLevel::Fast: cIdx = 1; break;
                case CompressionLevel::Standard: cIdx = 2; break;
                case CompressionLevel::Maximum: cIdx = 3; break;
                case CompressionLevel::Extreme: cIdx = 4; break;
            }
            pj["compressionLevel"] = cIdx;
            pj["excludePatterns"] = p.excludePatterns;
            pj["enableEncryption"] = p.enableEncryption;
            pj["encryptionPassword"] = p.encryptionPassword;
            pj["scheduleEnabled"] = p.scheduleEnabled;
            pj["scheduleIntervalMinutes"] = p.scheduleIntervalMinutes;
            pj["lastRunEpoch"] = p.lastRunEpoch;
            pj["lastRunStatus"] = p.lastRunStatus;
            profilesArr.push_back(std::move(pj));
        }
    }

    json eventsArr = json::array();
    for (const auto& ev : ActivityLog::GetEvents()) {
        json ej;
        ej["timestampIso"] = ev.timestampIso;
        ej["operationType"] = ev.operationType;
        ej["profileName"] = ev.profileName;
        ej["archivePath"] = ev.archivePath;
        ej["totalFiles"] = ev.totalFiles;
        ej["originalBytes"] = ev.originalBytes;
        ej["compressedBytes"] = ev.compressedBytes;
        ej["durationMs"] = ev.durationMs;
        ej["isSuccess"] = ev.isSuccess;
        ej["details"] = ev.details;
        eventsArr.push_back(std::move(ej));
    }

    const BackupSummaryStats bs = ActivityLog::GetBackupStats();
    json stats;
    stats["totalProtectedBytes"] = bs.totalProtectedBytes;
    stats["totalBackups"] = bs.totalBackups;
    stats["lastBackupIso"] = bs.lastBackupIso;

    json snap;
    snap["ok"] = true;
    snap["systemInfo"] = std::move(sys);
    snap["settings"] = BuildSettingsJson();
    snap["profiles"] = std::move(profilesArr);
    snap["activityEvents"] = std::move(eventsArr);
    snap["backupStats"] = std::move(stats);

    std::lock_guard<std::mutex> lock(st.cacheMutex);
    if (rescanDrives) {
        st.cachedDrivesJson = drivesArr.dump();
        snap["drives"] = std::move(drivesArr);
    } else {
        auto parsedDrives = json::parse(st.cachedDrivesJson, nullptr, false);
        snap["drives"] = parsedDrives.is_array() ? std::move(parsedDrives) : json::array();
    }
    std::string dumped = snap.dump();
    if (!dumped.empty() && dumped.back() == '}') {
        dumped.pop_back();
    }
    st.cachedSnapshotPrefix = std::move(dumped);
    st.cacheReady.store(true);
}

void StartSchedulerIfIdle(DaemonState& st) {
    if (!st.schedulerActive.exchange(true)) {
        st.scheduler->Initialize(st.backupEngine.get());
    }
}

void PauseSchedulerForUi(DaemonState& st) {
    if (st.schedulerActive.exchange(false)) {
        st.scheduler->Shutdown();
    }
}

void CheckDetachedUi(DaemonState& st) {
    bool shouldResume = false;
    {
        std::lock_guard<std::mutex> lock(st.uiMutex);
        if (st.attachedUiHandle != nullptr) {
            DWORD waitRes = WaitForSingleObject(st.attachedUiHandle, 0);
            if (waitRes == WAIT_OBJECT_0) {
                CloseHandle(st.attachedUiHandle);
                st.attachedUiHandle = nullptr;
                st.attachedUiPid = 0;
                shouldResume = true;
            }
        }
    }
    if (shouldResume) {
        RebuildCache(st, false);
        StartSchedulerIfIdle(st);
    }
}

std::string HandleRequest(DaemonState& st, const std::string& rawReq) {
    json req = json::parse(rawReq, nullptr, false);
    if (!req.is_object()) {
        return R"({"ok":false,"error":"invalid_json"})";
    }
    const std::string cmd = req.value("cmd", "");

    if (cmd == "ping") {
        return BuildDaemonInfoJson(st).dump();
    }
    if (cmd == "get_snapshot") {
        std::lock_guard<std::mutex> lock(st.cacheMutex);
        if (!st.cacheReady.load() || st.cachedSnapshotPrefix.empty()) {
            return R"({"ok":false,"error":"cache_not_ready"})";
        }
        std::string daemonJson = BuildDaemonInfoJson(st).dump();
        std::string out;
        out.reserve(st.cachedSnapshotPrefix.size() + daemonJson.size() + 16);
        out.append(st.cachedSnapshotPrefix);
        out.append(",\"daemon\":");
        out.append(daemonJson);
        out.push_back('}');
        return out;
    }
    if (cmd == "refresh_cache") {
        bool scanDrives = req.value("rescanDrives", false);
        RebuildCache(st, scanDrives);
        return BuildDaemonInfoJson(st).dump();
    }
    if (cmd == "ui_attach") {
        DWORD pid = req.value("pid", uint32_t{0});
        PauseSchedulerForUi(st);
        {
            std::lock_guard<std::mutex> lock(st.uiMutex);
            if (st.attachedUiHandle) {
                CloseHandle(st.attachedUiHandle);
                st.attachedUiHandle = nullptr;
            }
            st.attachedUiPid = pid;
            if (pid != 0) {
                st.attachedUiHandle = OpenProcess(SYNCHRONIZE, FALSE, pid);
            }
        }
        return BuildDaemonInfoJson(st).dump();
    }
    if (cmd == "ui_detach") {
        {
            std::lock_guard<std::mutex> lock(st.uiMutex);
            if (st.attachedUiHandle) {
                CloseHandle(st.attachedUiHandle);
                st.attachedUiHandle = nullptr;
            }
            st.attachedUiPid = 0;
        }
        RebuildCache(st, false);
        StartSchedulerIfIdle(st);
        return BuildDaemonInfoJson(st).dump();
    }
    if (cmd == "shutdown") {
        st.stopRequested.store(true);
        if (st.stopEvent) SetEvent(st.stopEvent);
        return R"({"ok":true,"stopping":true})";
    }
    return R"({"ok":false,"error":"unknown_cmd"})";
}

HANDLE CreateSecurePipe(SECURITY_ATTRIBUTES* sa) {
    return CreateNamedPipeW(
        kPipeName,
        PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
        4,
        1024 * 1024,
        static_cast<DWORD>(kMaxRequestBytes),
        0,
        sa);
}

void ServeClient(HANDLE hPipe, DaemonState& st) {
    std::string req;
    req.reserve(256);
    char buf[4096];
    DWORD bytesRead = 0;
    while (req.size() < kMaxRequestBytes) {
        OVERLAPPED ov{};
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!ov.hEvent) break;
        BOOL ok = ReadFile(hPipe, buf, sizeof(buf), &bytesRead, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            if (WaitForSingleObject(ov.hEvent, 2000) == WAIT_OBJECT_0) {
                ok = GetOverlappedResult(hPipe, &ov, &bytesRead, FALSE);
            } else {
                CancelIoEx(hPipe, &ov);
                DWORD cancelledBytes = 0;
                GetOverlappedResult(hPipe, &ov, &cancelledBytes, TRUE);
                CloseHandle(ov.hEvent);
                break;
            }
        }
        CloseHandle(ov.hEvent);
        if (!ok || bytesRead == 0) break;
        req.append(buf, bytesRead);
        auto nl = req.find('\n');
        if (nl != std::string::npos) {
            req.resize(nl);
            break;
        }
    }

    std::string resp = HandleRequest(st, req);
    resp.push_back('\n');

    size_t sent = 0;
    while (sent < resp.size()) {
        DWORD toWrite = static_cast<DWORD>((std::min)(resp.size() - sent, size_t{65536}));
        DWORD written = 0;
        OVERLAPPED ov{};
        ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!ov.hEvent) break;
        BOOL ok = WriteFile(hPipe, resp.data() + sent, toWrite, &written, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            if (WaitForSingleObject(ov.hEvent, 2000) == WAIT_OBJECT_0) {
                ok = GetOverlappedResult(hPipe, &ov, &written, FALSE);
            } else {
                CancelIoEx(hPipe, &ov);
                DWORD cancelledBytes = 0;
                GetOverlappedResult(hPipe, &ov, &cancelledBytes, TRUE);
                CloseHandle(ov.hEvent);
                break;
            }
        }
        CloseHandle(ov.hEvent);
        if (!ok || written == 0) break;
        sent += written;
    }
    FlushFileBuffers(hPipe);
    DisconnectNamedPipe(hPipe);
    CloseHandle(hPipe);
}

} // namespace

int APIENTRY wWinMain(_In_ HINSTANCE, _In_opt_ HINSTANCE, _In_ LPWSTR, _In_ int) {
    HANDLE hMutex = CreateMutexW(nullptr, TRUE, kSingletonMutexName);
    if (!hMutex || GetLastError() == ERROR_ALREADY_EXISTS) {
        if (hMutex) CloseHandle(hMutex);
        return 0;
    }

    // Anchor cwd to executable directory so config/ matches bin/ even on Windows login autostart
    wchar_t exePath[MAX_PATH] = {0};
    if (GetModuleFileNameW(nullptr, exePath, MAX_PATH)) {
        std::filesystem::path exeDir = std::filesystem::path(exePath).parent_path();
        SetCurrentDirectoryW(exeDir.c_str());
    }

    DaemonState st;
    st.startSteadyMs = NowSteadyMs();
    st.stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    ExtData::Instance().ResetToDefaults();
    AppSettings::Instance().Load();
    ActivityLog::Initialize();
    st.backupEngine = std::make_unique<BackupEngine>();
    st.scheduler = std::make_unique<TaskScheduler>();
    st.scheduler->Load();

    // Warm the in-memory snapshot cache immediately before opening the pipe
    RebuildCache(st, true);
    StartSchedulerIfIdle(st);
    // Trim cold startup pages so idle background memory stays minimal
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));

    // Allow only SYSTEM, Administrators, and current Owner to access the IPC pipe
    PSECURITY_DESCRIPTOR pSD = nullptr;
    SECURITY_ATTRIBUTES sa{};
    SECURITY_ATTRIBUTES* pSA = nullptr;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:(A;;GA;;;SY)(A;;GA;;;BA)(A;;GA;;;OW)",
            SDDL_REVISION_1, &pSD, nullptr)) {
        sa.nLength = sizeof(sa);
        sa.lpSecurityDescriptor = pSD;
        sa.bInheritHandle = FALSE;
        pSA = &sa;
    }

    HANDLE connectEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    while (!st.stopRequested.load()) {
        HANDLE hPipe = CreateSecurePipe(pSA);
        if (hPipe == INVALID_HANDLE_VALUE) {
            Sleep(150);
            continue;
        }

        ResetEvent(connectEvent);
        OVERLAPPED ov{};
        ov.hEvent = connectEvent;
        BOOL connected = ConnectNamedPipe(hPipe, &ov);
        DWORD err = connected ? ERROR_SUCCESS : GetLastError();
        if (!connected && err == ERROR_IO_PENDING) {
            HANDLE waits[2] = {st.stopEvent, connectEvent};
            while (!st.stopRequested.load()) {
                DWORD wr = WaitForMultipleObjects(2, waits, FALSE, 500);
                if (wr == WAIT_OBJECT_0) {
                    CancelIoEx(hPipe, &ov);
                    DWORD cancelledBytes = 0;
                    GetOverlappedResult(hPipe, &ov, &cancelledBytes, TRUE);
                    CloseHandle(hPipe);
                    hPipe = INVALID_HANDLE_VALUE;
                    break;
                }
                if (wr == WAIT_OBJECT_0 + 1) {
                    connected = TRUE;
                    break;
                }
                CheckDetachedUi(st);
            }
        } else if (!connected && err == ERROR_PIPE_CONNECTED) {
            connected = TRUE;
        }

        if (hPipe == INVALID_HANDLE_VALUE) continue;
        if (!connected || st.stopRequested.load()) {
            CloseHandle(hPipe);
            continue;
        }

        ServeClient(hPipe, st);
    }

    if (connectEvent) CloseHandle(connectEvent);
    if (pSD) LocalFree(pSD);
    // Stop scheduler first, then cancel/join BackupEngine while TaskScheduler is still alive.
    PauseSchedulerForUi(st);
    st.backupEngine.reset();
    st.scheduler.reset();
    {
        std::lock_guard<std::mutex> lock(st.uiMutex);
        if (st.attachedUiHandle) {
            CloseHandle(st.attachedUiHandle);
            st.attachedUiHandle = nullptr;
        }
    }
    if (st.stopEvent) CloseHandle(st.stopEvent);
    CloseHandle(hMutex);
    return 0;
}
#else
#include "../platform/posix/EngineDaemonMainPosix.inc"
#endif
