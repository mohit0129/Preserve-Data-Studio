#pragma once

#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <string>

#ifdef _WIN32
#include "../platform/windows/PlatformWin.hpp"
#else
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>
#ifdef __APPLE__
#include "../platform/macos/PlatformMac.hpp"
#else
#include "../platform/linux/PlatformLinux.hpp"
#endif

namespace PreserveData {
namespace Platform {

inline std::wstring Utf8ToWide(const std::string& utf8) {
    return std::wstring(utf8.begin(), utf8.end());
}

inline std::string WideToUtf8(const std::wstring& wide) {
    std::string out;
    out.reserve(wide.size());
    for (wchar_t wc : wide) out.push_back(static_cast<char>(wc & 0xFF));
    return out;
}

inline std::string PathToUtf8String(const std::filesystem::path& p) {
    return p.string();
}

inline std::filesystem::path Utf8StringToPath(const std::string& s) {
    return std::filesystem::path(s);
}

inline std::string GetEnvString(const char* name) {
    if (!name) return {};
    const char* val = std::getenv(name);
    return (val && *val) ? std::string(val) : std::string{};
}

inline std::filesystem::path GetHomeDirectory() {
    std::string home = GetEnvString("HOME");
    return home.empty() ? std::filesystem::path("/tmp") : std::filesystem::path(home);
}

inline std::filesystem::path GetAppDataDirectory() {
#ifdef __APPLE__
    return GetMacAppDataDirectory(GetHomeDirectory());
#else
    return GetLinuxAppDataDirectory(GetHomeDirectory());
#endif
}

inline std::filesystem::path GetDefaultBackupDirectory() {
    return GetHomeDirectory() / "PreserveData_Backups";
}

inline std::filesystem::path GetCurrentExecutablePath() {
#ifdef __APPLE__
    return GetMacExecutablePath();
#else
    return GetLinuxExecutablePath();
#endif
}

inline uint64_t GetCurrentPid() {
    return static_cast<uint64_t>(getpid());
}

inline uint64_t GetCurrentTid() {
#ifdef __APPLE__
    return GetMacTid();
#else
    return GetLinuxTid();
#endif
}

inline bool IsProcessElevated() {
    return geteuid() == 0;
}

inline void SecureZero(void* ptr, size_t len) {
    if (!ptr || len == 0) return;
    volatile uint8_t* p = static_cast<volatile uint8_t*>(ptr);
    while (len--) *p++ = 0;
}

inline std::string GetDaemonSocketPath() {
    return PathToUtf8String(GetAppDataDirectory() / "engine.sock");
}

} // namespace Platform
} // namespace PreserveData
#endif

namespace PreserveData {
namespace Platform {

#ifdef _WIN32
inline std::string GetEnvString(const char* name) {
    if (!name) return {};
    const char* val = std::getenv(name);
    return (val && *val) ? std::string(val) : std::string{};
}
#endif

inline std::string ShellEscapeSingleQuoted(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    out.push_back('\'');
    for (char c : s) {
        if (c == '\'') out += "'\\''";
        else out.push_back(c);
    }
    out.push_back('\'');
    return out;
}

} // namespace Platform
} // namespace PreserveData
