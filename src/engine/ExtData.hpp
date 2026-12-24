#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <mutex>
#include "PlatformCompat.hpp"
#include "../../third_party/json/json.hpp"
#include "ExtDataGenerated.hpp"
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#else
#include <cstdio>
#ifdef PDS_HAS_CURL
#include <curl/curl.h>
#endif
#endif

namespace PreserveData {

struct ExtDataInfo {
    std::string appName = ExtDataGenerated::kAppName;
    std::string appDisplayTitle = ExtDataGenerated::kAppDisplayTitle;
    std::string appVersion = ExtDataGenerated::kAppVersion;
    std::string shortVersion = ExtDataGenerated::kShortVersion;
    std::string buildDate = ExtDataGenerated::kBuildDate;
    std::string publisher = ExtDataGenerated::kPublisher;

    std::string websiteUrl = ExtDataGenerated::kWebsiteUrl;
    std::string downloadUrl = ExtDataGenerated::kDownloadUrl;
    std::string releaseNotesUrl = ExtDataGenerated::kReleaseNotesUrl;
    std::string documentationUrl = ExtDataGenerated::kDocumentationUrl;
    std::string githubUrl = ExtDataGenerated::kGithubUrl;

    std::string supportEmail = ExtDataGenerated::kSupportEmail;
    std::string supportPhone = ExtDataGenerated::kSupportPhone;
    std::string communityUrl = ExtDataGenerated::kCommunityUrl;

    std::string notInstalledTitle = ExtDataGenerated::kNotInstalledTitle;
    std::string notInstalledMainInstruction = ExtDataGenerated::kNotInstalledMainInstruction;
    std::string notInstalledMessage = ExtDataGenerated::kNotInstalledMessage;
    std::string downloadButtonLabel = ExtDataGenerated::kDownloadButtonLabel;
    std::string notInstalledLaterButtonLabel = ExtDataGenerated::kNotInstalledLaterButtonLabel;
    std::string notInstalledFooterLinkLabel = ExtDataGenerated::kNotInstalledFooterLinkLabel;
    std::string copyright = ExtDataGenerated::kCopyright;

    std::string loadedFromPath = "built-in defaults";
};

class ExtData {
public:
    static constexpr const char* kGitHubAppInfoBaseUrl =
        ExtDataGenerated::kGithubRawAppInfoBaseUrl;

    static ExtData& Instance() {
        static ExtData inst;
        return inst;
    }

    static std::wstring Utf8ToWide(const std::string& utf8) {
        return Platform::Utf8ToWide(utf8);
    }

    static std::string WideToUtf8(const std::wstring& wide) {
        return Platform::WideToUtf8(wide);
    }

    void ResetToDefaults() {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_data = ExtDataInfo{};
    }

    bool LoadFromJsonString(const std::string& jsonText, const std::string& sourceLabel) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return LoadFromJsonStringInternal(jsonText, sourceLabel);
    }

    // Fetches a UTF-8 text resource over HTTPS (or HTTP) using WinHTTP on Windows
    // and libcurl (or curl CLI fallback) on Linux/macOS.
    static bool FetchUrlText(const std::string& url, std::string& outBody, std::string* outError = nullptr, uint32_t timeoutMs = 6000) {
        outBody.clear();
#ifdef _WIN32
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
#elif defined(PDS_HAS_CURL)
        if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) {
            if (outError) *outError = "Unsupported URL scheme.";
            return false;
        }
        CURL* curl = curl_easy_init();
        if (!curl) {
            if (outError) *outError = "Failed to initialize libcurl.";
            return false;
        }
        constexpr size_t kMaxBytes = 1024 * 1024;
        struct WriteCtx { std::string* out; bool overflow = false; } wctx{ &outBody, false };
        auto writeCb = +[](char* ptr, size_t size, size_t nmemb, void* userdata) -> size_t {
            auto* c = static_cast<WriteCtx*>(userdata);
            size_t total = size * nmemb;
            if (c->out->size() + total > kMaxBytes) {
                c->overflow = true;
                return 0;
            }
            c->out->append(ptr, total);
            return total;
        };
        curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
        curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 8L);
        curl_easy_setopt(curl, CURLOPT_USERAGENT, "PreserveDataStudio/1.0");
        curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, static_cast<long>(timeoutMs));
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(timeoutMs));
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeCb);
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, &wctx);
        CURLcode res = curl_easy_perform(curl);
        long statusCode = 0;
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &statusCode);
        curl_easy_cleanup(curl);
        if (wctx.overflow) {
            outBody.clear();
            if (outError) *outError = "Remote file exceeded 1 MiB safety limit.";
            return false;
        }
        if (res != CURLE_OK || statusCode != 200) {
            outBody.clear();
            if (outError) *outError = (res != CURLE_OK) ? curl_easy_strerror(res) : ("HTTP error status " + std::to_string(statusCode) + ".");
            return false;
        }
        return true;
#else
        if (url.rfind("https://", 0) != 0 && url.rfind("http://", 0) != 0) {
            if (outError) *outError = "Unsupported URL scheme.";
            return false;
        }
        long sec = static_cast<long>((timeoutMs + 999) / 1000);
        std::string cmd = "curl -fsSL --max-time " + std::to_string(sec) + " -A \"PreserveDataStudio/1.0\" " + Platform::ShellEscapeSingleQuoted(url);
        FILE* fp = popen(cmd.c_str(), "r");
        if (!fp) {
            if (outError) *outError = "curl command unavailable.";
            return false;
        }
        char buf[4096];
        constexpr size_t kMaxBytes = 1024 * 1024;
        while (size_t n = fread(buf, 1, sizeof(buf), fp)) {
            if (outBody.size() + n > kMaxBytes) {
                pclose(fp);
                outBody.clear();
                if (outError) *outError = "Remote file exceeded 1 MiB safety limit.";
                return false;
            }
            outBody.append(buf, n);
        }
        int rc = pclose(fp);
        if (rc != 0) {
            outBody.clear();
            if (outError) *outError = "Network request failed (curl exit " + std::to_string(rc) + ").";
            return false;
        }
        return true;
#endif
    }

    static bool FetchAppInfoFileFromGitHub(const std::string& fileName, std::string& outBody, std::string* outError = nullptr, uint32_t timeoutMs = 6000) {
        std::string url = std::string(kGitHubAppInfoBaseUrl) + fileName;
        return FetchUrlText(url, outBody, outError, timeoutMs);
    }

    bool SyncFromGitHub(std::string* outError = nullptr, uint32_t timeoutMs = 6000) {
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
        std::filesystem::path exeDir = Platform::GetCurrentExecutablePath().parent_path();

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
            takeStr("notInstalledMainInstruction", m_data.notInstalledMainInstruction);
            takeStr("notInstalledMessage", m_data.notInstalledMessage);
            takeStr("downloadButtonLabel", m_data.downloadButtonLabel);
            takeStr("notInstalledLaterButtonLabel", m_data.notInstalledLaterButtonLabel);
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
