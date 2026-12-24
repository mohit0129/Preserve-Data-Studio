#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <windows.h>
#include <winhttp.h>
#include "../../third_party/json/json.hpp"

#pragma comment(lib, "winhttp.lib")

namespace PreserveData {

struct ExtDataInfo {
    std::string appName = "Preserve Data Studio";
    std::string appDisplayTitle = "Preserve Data Studio Free V1.2.0";
    std::string appVersion = "v1.2.0";
    std::string shortVersion = "v1.2.0";
    std::string buildDate = "2026-12-23";
    std::string publisher = "Preserve Data Software";

    std::string websiteUrl = "https://preservedata.studio";
    std::string downloadUrl = "https://github.com/mohit0129/Preserve-Data-Studio/releases/latest";
    std::string releaseNotesUrl = "https://github.com/mohit0129/Preserve-Data-Studio/releases";
    std::string documentationUrl = "https://github.com/mohit0129/Preserve-Data-Studio#readme";
    std::string githubUrl = "https://github.com/mohit0129/Preserve-Data-Studio";

    std::string supportEmail = "support@preservedata.studio";
    std::string supportPhone = "";
    std::string communityUrl = "";

    std::string notInstalledTitle = "Preserve Data Studio - Software Not Installed";
    std::string notInstalledMessage = "Preserve Data Studio is not installed in this system. Install the software and try again later.";
    std::string downloadButtonLabel = "Download & Install Software";
    std::string notInstalledFooterLinkLabel = "Install Software / Download Link";
    std::string copyright = "Copyright (c) 2026 Preserve Data Studio";

    std::string loadedFromPath = "built-in defaults";
};

class ExtData {
public:
    static constexpr const char* kGitHubAppInfoBaseUrl =
        "https://raw.githubusercontent.com/mohit0129/Preserve-Data-Studio/main/app_info/";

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

    void ResetToDefaults() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_data = ExtDataInfo{};
    }

    bool LoadFromJsonString(const std::string& jsonText, const std::string& sourceLabel) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return LoadFromJsonStringInternal(jsonText, sourceLabel);
    }

    // Fetches a UTF-8 text resource over HTTPS (or HTTP) using Windows WinHTTP.
    // Caps response size at 1 MiB and returns true only on HTTP 200.
    static bool FetchUrlText(const std::string& url, std::string& outBody, std::string* outError = nullptr, DWORD timeoutMs = 6000) {
        outBody.clear();
        std::wstring wideUrl = Utf8ToWide(url);
        URL_COMPONENTS uc{};
        uc.dwStructSize = sizeof(uc);
        uc.dwSchemeLength = static_cast<DWORD>(-1);
        uc.dwHostNameLength = static_cast<DWORD>(-1);
        uc.dwUrlPathLength = static_cast<DWORD>(-1);
        uc.dwExtraInfoLength = static_cast<DWORD>(-1);
        if (!WinHttpCrackUrl(wideUrl.c_str(), static_cast<DWORD>(wideUrl.size()), 0, &uc)) {
            if (outError) *outError = "Invalid URL format.";
            return false;
        }
        if (uc.nScheme != INTERNET_SCHEME_HTTPS && uc.nScheme != INTERNET_SCHEME_HTTP) {
            if (outError) *outError = "Unsupported URL scheme.";
            return false;
        }

        std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
        std::wstring path(uc.lpszUrlPath, uc.dwUrlPathLength);
        if (uc.dwExtraInfoLength > 0) {
            path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
        }
        if (path.empty()) path = L"/";

        HINTERNET hSession = WinHttpOpen(
            L"PreserveDataStudio/1.0",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
        if (!hSession) {
            if (outError) *outError = "Failed to initialize WinHTTP session.";
            return false;
        }
        WinHttpSetTimeouts(hSession, timeoutMs, timeoutMs, timeoutMs, timeoutMs);

        bool ok = false;
        HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), uc.nPort, 0);
        HINTERNET hRequest = nullptr;
        if (!hConnect) {
            if (outError) *outError = "Failed to connect to GitHub host.";
        } else {
            DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
            hRequest = WinHttpOpenRequest(hConnect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
            if (!hRequest) {
                if (outError) *outError = "Failed to open HTTP request.";
            } else {
                DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
                WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
                const wchar_t* headers = L"Cache-Control: no-cache\r\n";
                if (!WinHttpSendRequest(hRequest, headers, static_cast<DWORD>(-1L), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
                    !WinHttpReceiveResponse(hRequest, nullptr)) {
                    if (outError) *outError = "Network request failed or timed out.";
                } else {
                    DWORD statusCode = 0;
                    DWORD statusSize = sizeof(statusCode);
                    if (!WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                             WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX) ||
                        statusCode != 200) {
                        if (outError) *outError = "HTTP error status " + std::to_string(statusCode) + ".";
                    } else {
                        constexpr size_t kMaxBytes = 1024 * 1024;
                        DWORD avail = 0;
                        ok = true;
                        while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0) {
                            if (outBody.size() + avail > kMaxBytes) {
                                if (outError) *outError = "Remote file exceeded 1 MiB safety limit.";
                                ok = false;
                                outBody.clear();
                                break;
                            }
                            size_t oldSize = outBody.size();
                            outBody.resize(oldSize + avail);
                            DWORD readBytes = 0;
                            if (!WinHttpReadData(hRequest, outBody.data() + oldSize, avail, &readBytes)) {
                                if (outError) *outError = "Failed reading response body.";
                                ok = false;
                                outBody.clear();
                                break;
                            }
                            outBody.resize(oldSize + readBytes);
                        }
                    }
                }
            }
        }

        if (hRequest) WinHttpCloseHandle(hRequest);
        if (hConnect) WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return ok;
    }

    static bool FetchAppInfoFileFromGitHub(const std::string& fileName, std::string& outBody, std::string* outError = nullptr, DWORD timeoutMs = 6000) {
        std::string url = std::string(kGitHubAppInfoBaseUrl) + fileName;
        return FetchUrlText(url, outBody, outError, timeoutMs);
    }

    bool SyncFromGitHub(std::string* outError = nullptr, DWORD timeoutMs = 6000) {
        std::string body;
        if (!FetchAppInfoFileFromGitHub("ExtData.json", body, outError, timeoutMs)) {
            return false;
        }
        bool parsed = LoadFromJsonString(body, "GitHub (main/app_info/ExtData.json)");
        if (!parsed && outError) {
            *outError = "Remote ExtData.json could not be parsed.";
        }
        return parsed;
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
        std::string content((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        return LoadFromJsonStringInternal(content, WideToUtf8(path.wstring()));
    }

    bool LoadFromJsonStringInternal(const std::string& jsonText, const std::string& sourceLabel) {
        try {
            nlohmann::json j = nlohmann::json::parse(jsonText);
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

            m_data.loadedFromPath = sourceLabel;
            return true;
        } catch (...) {
            return false;
        }
    }

    mutable std::mutex m_mutex;
    ExtDataInfo m_data;
};

} // namespace PreserveData
