// POSIX (Linux & macOS) lightweight background C++ core engine daemon.
// Serves zero-copy snapshot hydration, cache refresh, ui_attach, and shutdown
// over a user-scoped Unix domain socket (mode 0600).

#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <thread>
#include <unistd.h>

#include "../../../third_party/json/json.hpp"
#include "../../engine/ActivityLog.hpp"
#include "../../engine/AppSettings.hpp"
#include "../../engine/BackupEngine.hpp"
#include "../../engine/ExtData.hpp"
#include "../../engine/PlatformCompat.hpp"
#include "../../engine/ShellAssociation.hpp"
#include "../../engine/SystemTools.hpp"
#include "../../engine/TaskScheduler.hpp"
#include "../../ui/StorageManager.hpp"

using json = nlohmann::json;
using namespace PreserveData;

namespace {

std::atomic<bool> g_stop{false};
int g_listenFd = -1;
int64_t g_startMs = 0;

struct PosixDaemonState {
    std::mutex cacheMutex;
    std::string cachedSnapshotPrefix;
    std::string cachedDrivesJson = "[]";
    std::atomic<bool> cacheReady{false};
    std::unique_ptr<BackupEngine> backupEngine;
    std::unique_ptr<TaskScheduler> scheduler;
    std::atomic<bool> schedulerActive{false};
};

int64_t NowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

uint64_t GetRssBytes() {
    struct rusage ru{};
    if (getrusage(RUSAGE_SELF, &ru) != 0) return 0;
#ifdef __APPLE__
    return static_cast<uint64_t>(ru.ru_maxrss);
#else
    return static_cast<uint64_t>(ru.ru_maxrss) * 1024ULL;
#endif
}

void HandleSignal(int) {
    g_stop.store(true);
    if (g_listenFd >= 0) {
        ::shutdown(g_listenFd, SHUT_RDWR);
    }
}

json BuildDaemonInfo(PosixDaemonState& st) {
    json d;
    d["ok"] = true;
    d["running"] = true;
    d["pid"] = static_cast<uint64_t>(::getpid());
    d["uptimeMs"] = NowMs() - g_startMs;
    d["workingSetBytes"] = GetRssBytes();
    d["hwCores"] = std::thread::hardware_concurrency();
    d["isElevated"] = Platform::IsProcessElevated();
    d["uiAttached"] = false;
    d["schedulerActive"] = st.schedulerActive.load();
    d["cacheReady"] = st.cacheReady.load();
    return d;
}

void RebuildCache(PosixDaemonState& st, bool rescanDrives) {
    std::string drivesJson;
    if (rescanDrives || !st.cacheReady.load()) {
        auto drives = StorageManager::DetectConnectedDrives();
        json arr = json::array();
        for (const auto& d : drives) {
            arr.push_back({
                {"rootPath", d.rootPath}, {"driveLetter", d.driveLetter},
                {"volumeLabel", d.volumeLabel}, {"fileSystem", d.fileSystem},
                {"categoryLabel", d.categoryLabel}, {"totalBytes", d.totalBytes},
                {"freeBytes", d.freeBytes}, {"usedBytes", d.usedBytes},
                {"usedPercent", d.usedPercent}, {"isReady", d.isReady},
                {"isExternal", d.isExternal}, {"isSystemDrive", d.isSystemDrive},
            });
        }
        drivesJson = arr.dump();
    } else {
        std::lock_guard<std::mutex> lk(st.cacheMutex);
        drivesJson = st.cachedDrivesJson;
    }

    const auto ext = ExtData::Instance().Get();
    const auto& s = AppSettings::Instance().Get();
    std::string destDir = s.defaultDestinationDirectory.empty()
        ? Platform::PathToUtf8String(Platform::GetDefaultBackupDirectory())
        : s.defaultDestinationDirectory;

    json snap;
    snap["ok"] = true;
    snap["systemInfo"] = {
        {"hwCores", std::thread::hardware_concurrency()},
        {"version", ext.appVersion + " (Build " + ext.buildDate + ")"},
        {"shortVersion", ext.shortVersion},
        {"buildDate", ext.buildDate},
        {"userProfile", Platform::PathToUtf8String(Platform::GetHomeDirectory())},
        {"isShellRegistered", ShellAssociation::IsFileTypeRegistered()},
    };
    snap["settings"] = {
        {"defaultDestinationDirectory", destDir},
        {"defaultArchiveOpenDirectory", s.defaultArchiveOpenDirectory},
        {"themeId", s.themeId},
        {"languageCode", s.languageCode},
        {"defaultCompressionLevel", s.defaultCompressionLevel},
        {"threadPoolCores", s.threadPoolCores},
        {"verifyChecksumsAfterRestore", s.verifyChecksumsAfterRestore},
        {"enableSoundNotifications", s.enableSoundNotifications},
        {"autoRegisterShellAssociation", s.autoRegisterShellAssociation},
        {"autoCheckUpdatesOnStartup", s.autoCheckUpdatesOnStartup},
        {"runEngineInBackground", s.runEngineInBackground},
        {"updateChannel", s.updateChannel},
        {"lastUpdateCheckIso", s.lastUpdateCheckIso},
    };
    snap["drives"] = json::parse(drivesJson, nullptr, false);

    json profArr = json::array();
    if (st.scheduler) {
        for (const auto& p : st.scheduler->GetProfiles()) {
            profArr.push_back({
                {"id", p.id}, {"name", p.name}, {"sourcePaths", p.sourcePaths},
                {"destinationDirectory", p.destinationDirectory},
                {"backupType", static_cast<int>(p.backupType)},
                {"backupTypeLabel", BackupTypeToString(p.backupType)},
                {"compressionLevel", static_cast<int>(p.compressionLevel)},
                {"excludePatterns", p.excludePatterns},
                {"enableEncryption", p.enableEncryption},
                {"scheduleEnabled", p.scheduleEnabled},
                {"scheduleIntervalMinutes", p.scheduleIntervalMinutes},
                {"lastRunEpoch", p.lastRunEpoch},
                {"lastRunStatus", p.lastRunStatus},
            });
        }
    }
    snap["profiles"] = std::move(profArr);

    json evArr = json::array();
    for (const auto& ev : ActivityLog::GetEvents()) {
        evArr.push_back({
            {"timestampIso", ev.timestampIso}, {"operationType", ev.operationType},
            {"profileName", ev.profileName}, {"archivePath", ev.archivePath},
            {"totalFiles", ev.totalFiles}, {"originalBytes", ev.originalBytes},
            {"compressedBytes", ev.compressedBytes}, {"durationMs", ev.durationMs},
            {"isSuccess", ev.isSuccess}, {"details", ev.details},
        });
    }
    snap["activityEvents"] = std::move(evArr);
    const auto bs = ActivityLog::GetBackupStats();
    snap["backupStats"] = {
        {"totalProtectedBytes", bs.totalProtectedBytes},
        {"totalBackups", bs.totalBackups},
        {"lastBackupIso", bs.lastBackupIso},
    };

    std::string dumped = snap.dump();
    if (!dumped.empty() && dumped.back() == '}') dumped.pop_back();

    std::lock_guard<std::mutex> lk(st.cacheMutex);
    st.cachedDrivesJson = std::move(drivesJson);
    st.cachedSnapshotPrefix = std::move(dumped);
    st.cacheReady = true;
}

std::string HandleCmd(PosixDaemonState& st, const std::string& raw) {
    auto j = json::parse(raw, nullptr, false);
    std::string cmd = j.is_object() ? j.value("cmd", "ping") : "ping";
    if (cmd == "shutdown") {
        g_stop.store(true);
        return R"({"ok":true,"stopping":true})";
    }
    if (cmd == "refresh_cache") {
        bool rescan = j.is_object() && j.value("rescanDrives", false);
        RebuildCache(st, rescan);
        return BuildDaemonInfo(st).dump();
    }
    if (cmd == "get_snapshot") {
        std::lock_guard<std::mutex> lk(st.cacheMutex);
        if (st.cacheReady.load()) {
            return st.cachedSnapshotPrefix + ",\"daemon\":" + BuildDaemonInfo(st).dump() + "}";
        }
    }
    return BuildDaemonInfo(st).dump();
}

} // namespace

int main() {
    std::signal(SIGTERM, HandleSignal);
    std::signal(SIGINT, HandleSignal);
    std::signal(SIGPIPE, SIG_IGN);

    g_startMs = NowMs();
    AppSettings::Instance().Load();
    ActivityLog::Initialize();

    PosixDaemonState st;
    st.backupEngine = std::make_unique<BackupEngine>();
    st.scheduler = std::make_unique<TaskScheduler>();
    st.scheduler->Initialize(st.backupEngine.get());
    st.schedulerActive = true;
    RebuildCache(st, true);

    std::string sockPath = Platform::GetDaemonSocketPath();
    if (sockPath.size() >= sizeof(sockaddr_un::sun_path)) {
        return 1;
    }
    ::unlink(sockPath.c_str());

    g_listenFd = ::socket(AF_UNIX, SOCK_STREAM, 0);
    if (g_listenFd < 0) return 1;

    struct sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, sockPath.c_str(), sizeof(addr.sun_path) - 1);
    if (::bind(g_listenFd, reinterpret_cast<struct sockaddr*>(&addr), sizeof(addr)) != 0) {
        ::close(g_listenFd);
        return 1;
    }
    ::chmod(sockPath.c_str(), 0600);
    if (::listen(g_listenFd, 16) != 0) {
        ::close(g_listenFd);
        ::unlink(sockPath.c_str());
        return 1;
    }

    while (!g_stop.load()) {
        int cfd = ::accept(g_listenFd, nullptr, nullptr);
        if (cfd < 0) {
            if (g_stop.load()) break;
            continue;
        }
        char buf[16384];
        ssize_t n = ::recv(cfd, buf, sizeof(buf) - 1, 0);
        if (n > 0) {
            buf[n] = '\0';
            std::string resp = HandleCmd(st, std::string(buf, static_cast<size_t>(n))) + "\n";
            (void)::send(cfd, resp.data(), resp.size(), 0);
        }
        ::close(cfd);
    }

    if (st.scheduler) st.scheduler->Shutdown();
    st.backupEngine.reset();
    st.scheduler.reset();
    ::close(g_listenFd);
    ::unlink(sockPath.c_str());
    return 0;
}
