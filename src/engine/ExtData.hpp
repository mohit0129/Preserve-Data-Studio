#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <windows.h>
#include "../../third_party/json/json.hpp"

namespace PreserveData {

struct ExtDataInfo {
    std::string appName = "Preserve Data Studio";
    std::string appDisplayTitle = "Preserve Data Studio Free V1.0.0";
    std::string appVersion = "v4.5.0 Enterprise";
    std::string shortVersion = "v4.5.0";
    std::string buildDate = "2026-08-28";
    std::string publisher = "Preserve Data Software";

    std::string websiteUrl = "https://preservedata.studio";
    std::string downloadUrl = "https://preservedata.studio/download";
    std::string releaseNotesUrl = "https://preservedata.studio/releases";
    std::string documentationUrl = "https://preservedata.studio/docs";
    std::string githubUrl = "https://github.com/preservedata/preserve-data-studio";

    std::string supportEmail = "support@preservedata.studio";
    std::string supportPhone = "";
    std::string communityUrl = "";

    std::string notInstalledTitle = "Preserve Data Studio - Software Not Installed";
    std::string notInstalledMessage = "Preserve Data Studio is not installed in this system. Install the software and try again later.";
    std::string downloadButtonLabel = "Download & Install Software";
    std::string notInstalledFooterLinkLabel = "Install Software / Download Link";
    std::string copyright = "Copyright (c) 2026 Preserve Data Studio";

    std::string loadedFromPath;
};

class ExtData {
public:
    static ExtData& Instance() {
        static ExtData inst;
        return inst;
    }

    static std::wstring Utf8ToWide(const std::string& utf8) {
        if (utf8.empty()) return {};
        int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
        if (len <= 0) return std::wstring(utf8.begin(), utf8.end());
        std::wstring out(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), &out[0], len);
        return out;
    }

    static std::string WideToUtf8(const std::wstring& wide) {
        if (wide.empty()) return {};
        int len = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
        if (len <= 0) return {};
        std::string out(static_cast<size_t>(len), '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), &out[0], len, nullptr, nullptr);
        return out;
    }

    void Reload() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_data = ExtDataInfo{};
        std::vector<std::filesystem::path> candidates = BuildSearchPaths();
        for (const auto& cand : candidates) {
            if (LoadFromFileInternal(cand)) {
                return;
            }
        }
    }

    bool LoadFromFile(const std::filesystem::path& path) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return LoadFromFileInternal(path);
    }

    ExtDataInfo Get() const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_data;
    }

    ExtDataInfo GetFresh() {
        Reload();
        return Get();
    }

    static std::filesystem::path FindExtDataFile() {
        for (const auto& cand : BuildSearchPaths()) {
            std::error_code ec;
            if (std::filesystem::exists(cand, ec) && std::filesystem::is_regular_file(cand, ec)) {
                return cand;
            }
        }
        return {};
    }

private:
    ExtData() {
        Reload();
    }

    static std::vector<std::filesystem::path> BuildSearchPaths() {
        wchar_t exeBuf[MAX_PATH] = {0};
        GetModuleFileNameW(NULL, exeBuf, MAX_PATH);
        std::filesystem::path exeDir = std::filesystem::path(exeBuf).parent_path();

        std::error_code ec;
        std::filesystem::path cwd = std::filesystem::current_path(ec);

        std::vector<std::filesystem::path> list;
        auto pushBase = [&list](const std::filesystem::path& dir) {
            if (dir.empty()) return;
            list.push_back(dir / "app_info" / "ExtData.json");
            list.push_back(dir / "ExtData.json");
            list.push_back(dir / "ExtData");
        };

        pushBase(exeDir);
        if (exeDir.has_parent_path()) pushBase(exeDir.parent_path());
        if (exeDir.has_parent_path() && exeDir.parent_path().has_parent_path()) {
            pushBase(exeDir.parent_path().parent_path());
        }
        pushBase(cwd);
        pushBase(cwd / "config");
        pushBase(exeDir / "config");
        return list;
    }

    bool LoadFromFileInternal(const std::filesystem::path& path) {
        std::error_code ec;
        if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) {
            return false;
        }
        std::ifstream f(path, std::ios::binary);
        if (!f.is_open()) return false;

        try {
            nlohmann::json j = nlohmann::json::parse(f);
            if (!j.is_object()) return false;

            auto takeStr = [&j](const char* key, std::string& dst) {
                if (j.contains(key) && j[key].is_string()) {
                    std::string val = j[key].get<std::string>();
                    if (!val.empty()) dst = val;
                }
            };
            auto takeStrAllowEmpty = [&j](const char* key, std::string& dst) {
                if (j.contains(key) && j[key].is_string()) {
                    dst = j[key].get<std::string>();
                }
            };

            takeStr("appName", m_data.appName);
            takeStr("appDisplayTitle", m_data.appDisplayTitle);
            takeStr("appVersion", m_data.appVersion);
            takeStr("shortVersion", m_data.shortVersion);
            takeStr("buildDate", m_data.buildDate);
            takeStr("publisher", m_data.publisher);

            takeStr("websiteUrl", m_data.websiteUrl);
            takeStr("downloadUrl", m_data.downloadUrl);
            takeStr("releaseNotesUrl", m_data.releaseNotesUrl);
            takeStr("documentationUrl", m_data.documentationUrl);
            takeStr("githubUrl", m_data.githubUrl);

            takeStr("supportEmail", m_data.supportEmail);
            takeStrAllowEmpty("supportPhone", m_data.supportPhone);
            takeStrAllowEmpty("communityUrl", m_data.communityUrl);

            takeStr("notInstalledTitle", m_data.notInstalledTitle);
            takeStr("notInstalledMessage", m_data.notInstalledMessage);
            takeStr("downloadButtonLabel", m_data.downloadButtonLabel);
            takeStr("notInstalledFooterLinkLabel", m_data.notInstalledFooterLinkLabel);
            takeStr("copyright", m_data.copyright);

            m_data.loadedFromPath = WideToUtf8(path.wstring());
            return true;
        } catch (...) {
            return false;
        }
    }

    mutable std::mutex m_mutex;
    ExtDataInfo m_data;
};

} // namespace PreserveData
