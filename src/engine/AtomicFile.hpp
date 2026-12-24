#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <filesystem>
#include <fstream>
#include <string>

namespace PreserveData {

inline bool WriteFileAtomic(const std::filesystem::path& targetPath, const std::string& content) {
    std::error_code ec;
    const auto parent = targetPath.parent_path();
    if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
        std::filesystem::create_directories(parent, ec);
    }

    const std::wstring tmpSuffix = L".tmp." + std::to_wstring(GetCurrentProcessId()) +
                                   L"." + std::to_wstring(GetCurrentThreadId());
    std::filesystem::path tmpPath = targetPath;
    tmpPath += tmpSuffix;

    {
        std::ofstream out(tmpPath, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return false;
        }
        if (!content.empty()) {
            out.write(content.data(), static_cast<std::streamsize>(content.size()));
        }
        out.flush();
        if (!out.good()) {
            out.close();
            std::filesystem::remove(tmpPath, ec);
            return false;
        }
    }

    if (MoveFileExW(tmpPath.c_str(), targetPath.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        return true;
    }

    // Fallback cleanup if rename failed (e.g. target locked momentarily)
    const DWORD lastErr = GetLastError();
    std::filesystem::remove(tmpPath, ec);
    SetLastError(lastErr);
    return false;
}

} // namespace PreserveData
