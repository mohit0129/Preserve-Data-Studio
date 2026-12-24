#pragma once

#include <cstdlib>
#include <filesystem>
#include <limits.h>
#include <mach-o/dyld.h>
#include <pthread.h>
#include <string>

namespace PreserveData {
namespace Platform {

inline std::filesystem::path GetMacAppDataDirectory(const std::filesystem::path& homeDir) {
    std::filesystem::path dir = homeDir / "Library" / "Application Support" / "PreserveDataStudio";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

inline std::filesystem::path GetMacExecutablePath() {
    char buf[PATH_MAX] = {0};
    uint32_t size = sizeof(buf);
    if (_NSGetExecutablePath(buf, &size) == 0) {
        std::error_code ec;
        auto can = std::filesystem::canonical(buf, ec);
        return ec ? std::filesystem::path(buf) : can;
    }
    return {};
}

inline uint64_t GetMacTid() {
    uint64_t tid = 0;
    pthread_threadid_np(NULL, &tid);
    return tid;
}

inline std::filesystem::path GetMacLaunchAgentPath(const std::filesystem::path& homeDir) {
    return homeDir / "Library" / "LaunchAgents" / "studio.preservedata.engine.plist";
}

} // namespace Platform
} // namespace PreserveData
