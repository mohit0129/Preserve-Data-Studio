#pragma once

#include "PlatformCompat.hpp"
#include <filesystem>
#include <fstream>
#include <string>

#ifndef _WIN32
#include <fcntl.h>
#include <unistd.h>
#endif

namespace PreserveData {

inline bool WriteFileAtomic(const std::filesystem::path& targetPath, const std::string& content) {
    std::error_code ec;
    const auto parent = targetPath.parent_path();
    if (!parent.empty() && !std::filesystem::exists(parent, ec)) {
        std::filesystem::create_directories(parent, ec);
    }

    const std::string tmpSuffix = ".tmp." + std::to_string(Platform::GetCurrentPid()) +
                                  "." + std::to_string(Platform::GetCurrentTid());
    std::filesystem::path tmpPath = targetPath;
    tmpPath += tmpSuffix;

#ifdef _WIN32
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

    const DWORD lastErr = GetLastError();
    std::filesystem::remove(tmpPath, ec);
    SetLastError(lastErr);
    return false;
#else
    int fd = ::open(tmpPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;

    const char* ptr = content.data();
    size_t remaining = content.size();
    bool ok = true;
    while (remaining > 0) {
        ssize_t written = ::write(fd, ptr, remaining);
        if (written < 0) {
            if (errno == EINTR) continue;
            ok = false;
            break;
        }
        ptr += written;
        remaining -= static_cast<size_t>(written);
    }
    if (ok && ::fsync(fd) != 0) {
        ok = false;
    }
    if (::close(fd) != 0) {
        ok = false;
    }
    if (!ok) {
        std::filesystem::remove(tmpPath, ec);
        return false;
    }
    if (::rename(tmpPath.c_str(), targetPath.c_str()) != 0) {
        std::filesystem::remove(tmpPath, ec);
        return false;
    }
    if (!parent.empty()) {
        int dfd = ::open(parent.c_str(), O_RDONLY);
        if (dfd >= 0) {
            ::fsync(dfd);
            ::close(dfd);
        }
    }
    return true;
#endif
}

} // namespace PreserveData
