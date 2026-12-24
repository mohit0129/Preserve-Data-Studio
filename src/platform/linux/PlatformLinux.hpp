#pragma once

#include <cstdlib>
#include <filesystem>
#include <limits.h>
#include <string>
#include <sys/types.h>
#include <unistd.h>

namespace PreserveData {
namespace Platform {

inline std::filesystem::path GetLinuxAppDataDirectory(const std::filesystem::path& homeDir) {
    const char* xdg = std::getenv("XDG_DATA_HOME");
    std::filesystem::path dir = (xdg && *xdg)
        ? (std::filesystem::path(xdg) / "PreserveDataStudio")
        : (homeDir / ".local" / "share" / "PreserveDataStudio");
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

inline std::filesystem::path GetLinuxExecutablePath() {
    char buf[PATH_MAX] = {0};
    ssize_t len = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (len > 0) {
        buf[len] = '\0';
        return std::filesystem::path(buf);
    }
    return {};
}

inline uint64_t GetLinuxTid() {
    return static_cast<uint64_t>(gettid());
}

inline std::filesystem::path GetLinuxAutostartDesktopPath(const std::filesystem::path& homeDir) {
    const char* cfg = std::getenv("XDG_CONFIG_HOME");
    std::filesystem::path base = (cfg && *cfg) ? std::filesystem::path(cfg) : (homeDir / ".config");
    return base / "autostart" / "preservedata-engine.desktop";
}

} // namespace Platform
} // namespace PreserveData
