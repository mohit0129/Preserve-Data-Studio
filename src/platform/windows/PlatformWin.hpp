#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <filesystem>
#include <shlobj.h>
#include <string>
#include <windows.h>

namespace PreserveData {
namespace Platform {

inline std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) return std::wstring(utf8.begin(), utf8.end());
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), &out[0], len);
    return out;
}

inline std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), &out[0], len, nullptr, nullptr);
    return out;
}

inline std::string PathToUtf8String(const std::filesystem::path& p) {
    return WideToUtf8(p.wstring());
}

inline std::filesystem::path Utf8StringToPath(const std::string& s) {
    return std::filesystem::path(Utf8ToWide(s));
}

inline std::filesystem::path GetHomeDirectory() {
    wchar_t buf[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_PROFILE, NULL, 0, buf))) {
        return std::filesystem::path(buf);
    }
    const char* up = std::getenv("USERPROFILE");
    if (up && *up) return Utf8StringToPath(up);
    return std::filesystem::path("C:\\");
}

inline std::filesystem::path GetAppDataDirectory() {
    std::filesystem::path dir;
    wchar_t buf[MAX_PATH] = {0};
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, buf))) {
        dir = std::filesystem::path(buf) / "PreserveDataStudio";
    } else {
        dir = std::filesystem::path("PreserveData_data");
    }
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir;
}

inline std::filesystem::path GetDefaultBackupDirectory() {
    return std::filesystem::path("C:\\PreserveData_Backups");
}

inline std::filesystem::path GetCurrentExecutablePath() {
    wchar_t buf[MAX_PATH] = {0};
    GetModuleFileNameW(NULL, buf, MAX_PATH);
    return std::filesystem::path(buf);
}

inline uint64_t GetCurrentPid() {
    return static_cast<uint64_t>(GetCurrentProcessId());
}

inline uint64_t GetCurrentTid() {
    return static_cast<uint64_t>(GetCurrentThreadId());
}

inline bool IsProcessElevated() {
    BOOL elevated = FALSE;
    HANDLE hToken = nullptr;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken)) {
        TOKEN_ELEVATION elev{};
        DWORD sz = sizeof(elev);
        if (GetTokenInformation(hToken, TokenElevation, &elev, sizeof(elev), &sz)) {
            elevated = elev.TokenIsElevated;
        }
        CloseHandle(hToken);
    }
    return elevated != FALSE;
}

inline void SecureZero(void* ptr, size_t len) {
    if (!ptr || len == 0) return;
    SecureZeroMemory(ptr, len);
}

inline std::string GetDaemonSocketPath() {
    return R"(\\.\pipe\PreserveDataStudioEngine)";
}

} // namespace Platform
} // namespace PreserveData
