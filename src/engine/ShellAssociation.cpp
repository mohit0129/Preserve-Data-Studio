#include "ShellAssociation.hpp"
#include "ExtData.hpp"
#include "../../third_party/json/json.hpp"
#include <shlobj.h>
#include <shellapi.h>
#include <commctrl.h>
#include <winhttp.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstring>
#include <cwctype>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <thread>
#include <vector>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "winhttp.lib")

namespace PreserveData {

namespace {

std::wstring ToLowerWide(std::wstring s) {
    std::transform(s.begin(), s.end(), s.begin(), ::towlower);
    return s;
}

std::string ToLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string StripQueryAndFragment(const std::string& url) {
    size_t cut = url.find_first_of("?#");
    return cut == std::string::npos ? url : url.substr(0, cut);
}

bool IsDirectPackageUrl(const std::string& url) {
    std::string clean = ToLowerAscii(StripQueryAndFragment(url));
    return (clean.size() >= 4 && clean.compare(clean.size() - 4, 4, ".exe") == 0) ||
           (clean.size() >= 4 && clean.compare(clean.size() - 4, 4, ".zip") == 0);
}

std::string ExtractGitHubOwnerRepo(const std::string& githubUrl, const std::string& downloadUrl) {
    auto tryParse = [](const std::string& raw) -> std::string {
        std::string lower = ToLowerAscii(raw);
        size_t pos = lower.find("github.com/");
        if (pos == std::string::npos) return {};
        std::string rest = raw.substr(pos + std::strlen("github.com/"));
        rest = StripQueryAndFragment(rest);
        size_t s1 = rest.find('/');
        if (s1 == std::string::npos || s1 == 0) return {};
        std::string owner = rest.substr(0, s1);
        std::string tail = rest.substr(s1 + 1);
        size_t s2 = tail.find('/');
        std::string repo = (s2 == std::string::npos) ? tail : tail.substr(0, s2);
        if (repo.size() > 4 && ToLowerAscii(repo.substr(repo.size() - 4)) == ".git") {
            repo.resize(repo.size() - 4);
        }
        if (owner.empty() || repo.empty()) return {};
        return owner + "/" + repo;
    };

    std::string r = tryParse(githubUrl);
    if (!r.empty()) return r;
    r = tryParse(downloadUrl);
    if (!r.empty()) return r;
    return "mohit0129/Preserve-Data-Studio";
}

std::string FileNameFromUrl(const std::string& url) {
    std::string clean = StripQueryAndFragment(url);
    size_t slash = clean.find_last_of('/');
    std::string name = (slash == std::string::npos) ? clean : clean.substr(slash + 1);
    std::string safe;
    for (char c : name) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '.' || c == '_' || c == '-') {
            safe.push_back(c);
        } else {
            safe.push_back('_');
        }
    }
    if (safe.empty()) return "PreserveDataStudio_Setup.zip";
    return safe;
}

bool ResolveDirectInstallerUrl(const NotInstalledPromptInfo& info, std::string& outUrl, std::string& outAssetName, std::string& outError) {
    std::string rawDownload = ExtData::WideToUtf8(info.downloadUrl);
    if (!rawDownload.empty() && IsDirectPackageUrl(rawDownload)) {
        outUrl = rawDownload;
        outAssetName = FileNameFromUrl(rawDownload);
        return true;
    }

    std::string repo = ExtractGitHubOwnerRepo(ExtData::WideToUtf8(info.githubUrl), rawDownload);
    std::string apiUrl = "https://api.github.com/repos/" + repo + "/releases/latest";

    std::string body;
    std::string fetchErr;
    if (!ExtData::FetchUrlText(apiUrl, body, &fetchErr, 12000)) {
        outError = "Could not fetch installer metadata from GitHub Releases (" + repo + "). " + fetchErr;
        return false;
    }

    nlohmann::json release = nlohmann::json::parse(body, nullptr, false);
    if (!release.is_object() || !release.contains("assets") || !release["assets"].is_array()) {
        outError = "No valid release assets found on GitHub (" + repo + ").";
        return false;
    }

    std::string bestZipUrl, bestZipName;
    std::string bestExeUrl, bestExeName;
    std::string fallbackZipUrl, fallbackZipName;

    for (const auto& item : release["assets"]) {
        if (!item.is_object()) continue;
        std::string name = item.value("name", "");
        std::string dl = item.value("browser_download_url", "");
        if (dl.empty()) continue;
        std::string lower = ToLowerAscii(name);
        if (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".zip") == 0) {
            if (lower.find("win") != std::string::npos || lower.find("x64") != std::string::npos) {
                if (bestZipUrl.empty()) { bestZipUrl = dl; bestZipName = name; }
            } else if (fallbackZipUrl.empty()) {
                fallbackZipUrl = dl;
                fallbackZipName = name;
            }
        } else if (lower.size() >= 4 && lower.compare(lower.size() - 4, 4, ".exe") == 0) {
            if (bestExeUrl.empty()) { bestExeUrl = dl; bestExeName = name; }
        }
    }

    if (!bestExeUrl.empty()) {
        outUrl = bestExeUrl;
        outAssetName = bestExeName;
        return true;
    }
    if (!bestZipUrl.empty()) {
        outUrl = bestZipUrl;
        outAssetName = bestZipName;
        return true;
    }
    if (!fallbackZipUrl.empty()) {
        outUrl = fallbackZipUrl;
        outAssetName = fallbackZipName;
        return true;
    }

    outError = "No Windows installer (.exe or .zip) was found in the latest GitHub release (" + repo + ").";
    return false;
}

bool DownloadFileWithProgress(
    const std::string& url,
    const std::filesystem::path& destPath,
    const std::atomic<bool>& cancelled,
    std::atomic<int>& outPercent,
    std::atomic<uint64_t>& outDownloaded,
    std::atomic<uint64_t>& outTotal,
    std::string& outError
) {
    outPercent.store(0);
    outDownloaded.store(0);
    outTotal.store(0);

    std::wstring wideUrl = ExtData::Utf8ToWide(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwSchemeLength = static_cast<DWORD>(-1);
    uc.dwHostNameLength = static_cast<DWORD>(-1);
    uc.dwUrlPathLength = static_cast<DWORD>(-1);
    uc.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(wideUrl.c_str(), static_cast<DWORD>(wideUrl.size()), 0, &uc)) {
        outError = "Invalid installer download URL.";
        return false;
    }
    if (uc.nScheme != INTERNET_SCHEME_HTTPS && uc.nScheme != INTERNET_SCHEME_HTTP) {
        outError = "Unsupported download URL scheme.";
        return false;
    }

    std::wstring host(uc.lpszHostName, uc.dwHostNameLength);
    std::wstring path(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.dwExtraInfoLength > 0) path.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    if (path.empty()) path = L"/";

    HINTERNET hSession = WinHttpOpen(
        L"PreserveDataStudio-Installer/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!hSession) {
        outError = "Failed to initialize network session.";
        return false;
    }
    WinHttpSetTimeouts(hSession, 15000, 15000, 30000, 60000);

    HINTERNET hConnect = WinHttpConnect(hSession, host.c_str(), uc.nPort, 0);
    HINTERNET hRequest = nullptr;
    bool ok = false;

    std::filesystem::path partPath = destPath;
    partPath += L".part";
    std::error_code ec;
    std::filesystem::remove(partPath, ec);

    if (!hConnect) {
        outError = "Failed to connect to download server.";
    } else {
        DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        hRequest = WinHttpOpenRequest(hConnect, L"GET", path.c_str(), nullptr,
                                      WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
        if (!hRequest) {
            outError = "Failed to create download request.";
        } else {
            DWORD redirectPolicy = WINHTTP_OPTION_REDIRECT_POLICY_ALWAYS;
            WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redirectPolicy, sizeof(redirectPolicy));
            if (!WinHttpSendRequest(hRequest, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                                    WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
                !WinHttpReceiveResponse(hRequest, nullptr)) {
                outError = "Unable to reach installer download server.";
            } else {
                DWORD statusCode = 0;
                DWORD statusSize = sizeof(statusCode);
                if (!WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                         WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                                         WINHTTP_NO_HEADER_INDEX) || statusCode != 200) {
                    outError = "Download server returned HTTP " + std::to_string(statusCode) + ".";
                } else {
                    wchar_t clBuf[64] = {0};
                    DWORD clSize = sizeof(clBuf);
                    uint64_t totalBytes = 0;
                    if (WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_CONTENT_LENGTH,
                                            WINHTTP_HEADER_NAME_BY_INDEX, clBuf, &clSize,
                                            WINHTTP_NO_HEADER_INDEX)) {
                        totalBytes = _wcstoui64(clBuf, nullptr, 10);
                        outTotal.store(totalBytes);
                    }

                    std::ofstream out(partPath, std::ios::binary | std::ios::trunc);
                    if (!out.is_open()) {
                        outError = "Could not create temporary installer file.";
                    } else {
                        std::vector<char> buf(65536);
                        uint64_t received = 0;
                        ok = true;
                        while (!cancelled.load()) {
                            DWORD avail = 0;
                            if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
                                outError = "Connection interrupted during download.";
                                ok = false;
                                break;
                            }
                            if (avail == 0) break;
                            DWORD toRead = static_cast<DWORD>((std::min)(static_cast<size_t>(avail), buf.size()));
                            DWORD readBytes = 0;
                            if (!WinHttpReadData(hRequest, buf.data(), toRead, &readBytes)) {
                                outError = "Failed reading installer data.";
                                ok = false;
                                break;
                            }
                            if (readBytes == 0) break;
                            out.write(buf.data(), readBytes);
                            if (!out.good()) {
                                outError = "Disk write failed while saving installer.";
                                ok = false;
                                break;
                            }
                            received += readBytes;
                            outDownloaded.store(received);
                            if (totalBytes > 0) {
                                int pct = static_cast<int>((std::min)(uint64_t{100}, (received * 100ULL) / totalBytes));
                                outPercent.store(pct);
                            }
                        }
                        out.flush();
                        out.close();

                        if (cancelled.load()) {
                            ok = false;
                            outError = "Installation cancelled.";
                        } else if (ok && received == 0) {
                            ok = false;
                            outError = "Downloaded installer file was empty.";
                        }
                    }
                }
            }
        }
    }

    if (hRequest) WinHttpCloseHandle(hRequest);
    if (hConnect) WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);

    if (ok) {
        if (!MoveFileExW(partPath.c_str(), destPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::filesystem::remove(partPath, ec);
            outError = "Failed to finalize downloaded installer file.";
            return false;
        }
        outPercent.store(100);
        return true;
    }

    std::filesystem::remove(partPath, ec);
    return false;
}

std::wstring PowerShellEscapeSingleQuoted(const std::wstring& s) {
    std::wstring out;
    out.reserve(s.size() + 8);
    for (wchar_t c : s) {
        if (c == L'\'') out += L"''";
        else out.push_back(c);
    }
    return out;
}

bool InstallDownloadedPackage(const std::filesystem::path& filePath, const std::wstring& targetFilePath, std::string& outError) {
    std::wstring ext = ToLowerWide(filePath.extension().wstring());
    if (ext == L".exe") {
        HINSTANCE res = ShellExecuteW(NULL, L"open", filePath.c_str(), NULL,
                                      filePath.parent_path().c_str(), SW_SHOWNORMAL);
        if (reinterpret_cast<intptr_t>(res) <= 32) {
            outError = "Failed to launch the downloaded installer.";
            return false;
        }
        return true;
    }

    if (ext == L".zip") {
        wchar_t localAppData[MAX_PATH] = {0};
        if (!GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH)) {
            outError = "Could not locate LocalAppData directory for installation.";
            return false;
        }
        std::filesystem::path installDir = std::filesystem::path(localAppData) / L"Programs" / L"PreserveDataStudio";
        std::wstring script =
            L"$ErrorActionPreference='Stop';"
            L"$zip='" + PowerShellEscapeSingleQuoted(filePath.wstring()) + L"';"
            L"$dst='" + PowerShellEscapeSingleQuoted(installDir.wstring()) + L"';"
            L"$tmp=Join-Path ([System.IO.Path]::GetTempPath()) ('pds_extract_' + [System.Guid]::NewGuid().ToString('N'));"
            L"Expand-Archive -Path $zip -DestinationPath $tmp -Force;"
            L"$src=$tmp;"
            L"$exe=Get-ChildItem -Path $tmp -Recurse -Filter 'PreserveDataStudio.exe' | Select-Object -First 1;"
            L"if($exe){$src=$exe.Directory.FullName};"
            L"New-Item -ItemType Directory -Force -Path $dst | Out-Null;"
            L"Get-ChildItem -Path $src -Force | ForEach-Object { Copy-Item -Path $_.FullName -Destination $dst -Recurse -Force };"
            L"Remove-Item -Recurse -Force $tmp -ErrorAction SilentlyContinue;";

        std::wstring cmdLine = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -Command \"" + script + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, &cmdLine[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
            outError = "Failed to extract the downloaded installation archive.";
            return false;
        }
        WaitForSingleObject(pi.hProcess, 120000);
        DWORD exitCode = 1;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        if (exitCode != 0) {
            outError = "Failed extracting Preserve Data Studio archive (exit code " + std::to_string(exitCode) + ").";
            return false;
        }

        std::filesystem::path installedExe = installDir / L"PreserveDataStudio.exe";
        std::error_code ec;
        if (!std::filesystem::exists(installedExe, ec)) {
            outError = "Archive extracted, but PreserveDataStudio.exe was not found inside it.";
            return false;
        }
        std::wstring args = targetFilePath.empty() ? L"" : (L"\"" + targetFilePath + L"\"");
        ShellExecuteW(NULL, L"open", installedExe.c_str(),
                      args.empty() ? NULL : args.c_str(),
                      installDir.c_str(), SW_SHOWNORMAL);
        return true;
    }

    outError = "Unsupported installer package type.";
    return false;
}

struct DownloadInstallContext {
    NotInstalledPromptInfo info;
    std::wstring targetFilePath;
    std::atomic<bool> cancelled{false};
    std::atomic<bool> done{false};
    std::atomic<bool> succeeded{false};
    std::atomic<int> percent{0};
    std::atomic<uint64_t> downloaded{0};
    std::atomic<uint64_t> total{0};
    std::atomic<bool> installing{false};
    std::string errorMsg;
    std::thread worker;
};

std::wstring FormatMbPair(uint64_t done, uint64_t total) {
    std::wostringstream ss;
    ss << std::fixed << std::setprecision(1) << (static_cast<double>(done) / (1024.0 * 1024.0)) << L" MB";
    if (total > 0) {
        ss << L" / " << (static_cast<double>(total) / (1024.0 * 1024.0)) << L" MB";
    }
    return ss.str();
}

HRESULT CALLBACK DownloadProgressCallback(HWND hwnd, UINT msg, WPARAM /*wParam*/, LPARAM /*lParam*/, LONG_PTR lpRefData) {
    auto* ctx = reinterpret_cast<DownloadInstallContext*>(lpRefData);
    if (!ctx) return S_OK;

    if (msg == TDN_CREATED) {
        SendMessageW(hwnd, TDM_SET_MARQUEE_PROGRESS_BAR, TRUE, 0);
        SendMessageW(hwnd, TDM_SET_PROGRESS_BAR_MARQUEE, TRUE, 30);
    } else if (msg == TDN_BUTTON_CLICKED) {
        ctx->cancelled.store(true);
        return S_OK;
    } else if (msg == TDN_TIMER) {
        if (ctx->done.load()) {
            SendMessageW(hwnd, TDM_CLICK_BUTTON, IDCANCEL, 0);
            return S_OK;
        }
        if (ctx->installing.load()) {
            SendMessageW(hwnd, TDM_SET_MARQUEE_PROGRESS_BAR, TRUE, 0);
            SendMessageW(hwnd, TDM_SET_PROGRESS_BAR_MARQUEE, TRUE, 30);
            SendMessageW(hwnd, TDM_SET_ELEMENT_TEXT, TDE_CONTENT,
                         reinterpret_cast<LPARAM>(L"Installing Preserve Data Studio..."));
        } else if (ctx->total.load() > 0) {
            int pct = ctx->percent.load();
            SendMessageW(hwnd, TDM_SET_MARQUEE_PROGRESS_BAR, FALSE, 0);
            SendMessageW(hwnd, TDM_SET_PROGRESS_BAR_POS, pct, 0);
            std::wstring text = L"Downloading installer... " + FormatMbPair(ctx->downloaded.load(), ctx->total.load()) +
                                L" (" + std::to_wstring(pct) + L"%)";
            SendMessageW(hwnd, TDM_SET_ELEMENT_TEXT, TDE_CONTENT, reinterpret_cast<LPARAM>(text.c_str()));
        }
    }
    return S_OK;
}

void DownloadAndInstallSoftware(const NotInstalledPromptInfo& info, const std::wstring& targetFilePath) {
    DownloadInstallContext ctx;
    ctx.info = info;
    ctx.targetFilePath = targetFilePath;

    ctx.worker = std::thread([&ctx]() {
        std::string dlUrl, assetName, err;
        if (!ResolveDirectInstallerUrl(ctx.info, dlUrl, assetName, err)) {
            ctx.errorMsg = err;
            ctx.succeeded.store(false);
            ctx.done.store(true);
            return;
        }

        wchar_t tempDir[MAX_PATH] = {0};
        if (!GetTempPathW(MAX_PATH, tempDir)) {
            ctx.errorMsg = "Could not access temporary folder for download.";
            ctx.succeeded.store(false);
            ctx.done.store(true);
            return;
        }
        std::filesystem::path destPath = std::filesystem::path(tempDir) / ExtData::Utf8ToWide(assetName);
        if (!DownloadFileWithProgress(dlUrl, destPath, ctx.cancelled, ctx.percent, ctx.downloaded, ctx.total, err)) {
            ctx.errorMsg = err;
            ctx.succeeded.store(false);
            ctx.done.store(true);
            return;
        }

        ctx.installing.store(true);
        if (!InstallDownloadedPackage(destPath, ctx.targetFilePath, err)) {
            ctx.errorMsg = err;
            ctx.succeeded.store(false);
            ctx.done.store(true);
            return;
        }

        ctx.succeeded.store(true);
        ctx.done.store(true);
    });

    using PFNTaskDialogIndirect = HRESULT (WINAPI*)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    HMODULE hComCtl = LoadLibraryW(L"comctl32.dll");
    PFNTaskDialogIndirect pTaskDialogIndirect = hComCtl
        ? reinterpret_cast<PFNTaskDialogIndirect>(GetProcAddress(hComCtl, "TaskDialogIndirect"))
        : nullptr;

    if (pTaskDialogIndirect) {
        const TASKDIALOG_BUTTON cancelBtn[] = { { IDCANCEL, L"Cancel" } };
        TASKDIALOGCONFIG tdc{};
        tdc.cbSize = sizeof(tdc);
        tdc.dwFlags = TDF_SHOW_MARQUEE_PROGRESS_BAR | TDF_ALLOW_DIALOG_CANCELLATION | TDF_CALLBACK_TIMER;
        tdc.pszWindowTitle = L"Preserve Data Studio";
        tdc.pszMainIcon = TD_INFORMATION_ICON;
        tdc.pszMainInstruction = L"Downloading & Installing Preserve Data Studio...";
        tdc.pszContent = L"Contacting installer source...";
        tdc.cButtons = 1;
        tdc.pButtons = cancelBtn;
        tdc.pfCallback = DownloadProgressCallback;
        tdc.lpCallbackData = reinterpret_cast<LONG_PTR>(&ctx);

        int clicked = 0;
        pTaskDialogIndirect(&tdc, &clicked, nullptr, nullptr);
    }
    if (hComCtl) FreeLibrary(hComCtl);

    if (ctx.worker.joinable()) {
        ctx.worker.join();
    }

    if (!ctx.succeeded.load() && !ctx.cancelled.load()) {
        std::wstring msg = L"Could not download and install Preserve Data Studio.\n\n" +
                           ExtData::Utf8ToWide(ctx.errorMsg.empty() ? "Unknown installation error." : ctx.errorMsg);
        MessageBoxW(NULL, msg.c_str(), L"Preserve Data Studio", MB_ICONERROR | MB_OK | MB_TOPMOST);
    }
}

} // namespace

static bool SetRegistryValue(HKEY hRoot, const std::wstring& subKey, const std::wstring& valueName, const std::wstring& data) {
    HKEY hKey = NULL;
    LONG result = RegCreateKeyExW(hRoot, subKey.c_str(), 0, NULL, REG_OPTION_NON_VOLATILE, KEY_WRITE, NULL, &hKey, NULL);
    if (result != ERROR_SUCCESS) {
        return false;
    }

    result = RegSetValueExW(
        hKey,
        valueName.empty() ? NULL : valueName.c_str(),
        0,
        REG_SZ,
        reinterpret_cast<const BYTE*>(data.c_str()),
        static_cast<DWORD>((data.length() + 1) * sizeof(wchar_t))
    );

    RegCloseKey(hKey);
    return (result == ERROR_SUCCESS);
}

static std::wstring ReadRegistryString(HKEY hRoot, const std::wstring& subKey, const std::wstring& valueName) {
    HKEY hKey = NULL;
    if (RegOpenKeyExW(hRoot, subKey.c_str(), 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return {};
    }
    wchar_t buf[MAX_PATH * 2] = {0};
    DWORD bytes = sizeof(buf);
    DWORD type = 0;
    LONG rc = RegQueryValueExW(hKey, valueName.empty() ? NULL : valueName.c_str(), NULL, &type, reinterpret_cast<BYTE*>(buf), &bytes);
    RegCloseKey(hKey);
    if (rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ)) {
        return std::wstring(buf);
    }
    return {};
}

std::filesystem::path ShellAssociation::GetCurrentExecutablePath() {
    wchar_t buffer[MAX_PATH] = {0};
    GetModuleFileNameW(NULL, buffer, MAX_PATH);
    return std::filesystem::path(buffer);
}

std::filesystem::path ShellAssociation::FindInstalledAppExecutable(const std::filesystem::path& guardDir) {
    std::error_code ec;
    std::filesystem::path base = guardDir.empty() ? GetCurrentExecutablePath().parent_path() : guardDir;

    std::vector<std::filesystem::path> candidates;
    if (!base.empty()) {
        candidates.push_back(base / L"PreserveDataStudio.exe");
        candidates.push_back(base / L"bin" / L"PreserveDataStudio.exe");
        if (base.has_parent_path()) {
            candidates.push_back(base.parent_path() / L"PreserveDataStudio.exe");
            candidates.push_back(base.parent_path() / L"bin" / L"PreserveDataStudio.exe");
        }
    }

    for (const auto& c : candidates) {
        if (std::filesystem::exists(c, ec) && std::filesystem::is_regular_file(c, ec)) {
            return c;
        }
    }

    std::wstring regPath = ReadRegistryString(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\PreserveDataStudio.exe", L"");
    if (regPath.empty()) {
        regPath = ReadRegistryString(HKEY_LOCAL_MACHINE, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\PreserveDataStudio.exe", L"");
    }
    if (!regPath.empty()) {
        std::filesystem::path p(regPath);
        if (std::filesystem::exists(p, ec) && std::filesystem::is_regular_file(p, ec)) {
            return p;
        }
    }
    return {};
}

bool ShellAssociation::RegisterFileType() {
    std::filesystem::path exePath = GetCurrentExecutablePath();
    std::filesystem::path exeDir = exePath.parent_path();
    std::error_code ec;

    // Locate main GUI binary and companion Guard handler
    std::filesystem::path appExe = exePath;
    if (_wcsicmp(exePath.filename().c_str(), L"PreserveDataStudio.exe") == 0) {
        SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\PreserveDataStudio.exe", L"", exePath.wstring());
        SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\PreserveDataStudio.exe", L"Path", exeDir.wstring());
    } else {
        std::filesystem::path foundApp = FindInstalledAppExecutable(exeDir);
        if (!foundApp.empty()) appExe = foundApp;
    }

    std::filesystem::path guardExe = exeDir / L"PreserveDataGuard.exe";
    std::filesystem::path handlerExe = (std::filesystem::exists(guardExe, ec) && std::filesystem::is_regular_file(guardExe, ec))
        ? guardExe
        : appExe;

    std::wstring handlerStr = handlerExe.wstring();
    std::wstring iconStr = appExe.wstring() + L",0";
    std::wstring openCommand = L"\"" + handlerStr + L"\" \"%1\"";
    std::wstring verifyCommand = L"\"" + handlerStr + L"\" --verify \"%1\"";

    // 1. Associate .pdi with PreserveData.BackupFile in HKCU
    SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Classes\\.pdi", L"", L"PreserveData.BackupFile");
    SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Classes\\.pdi", L"Content Type", L"application/x-preservedata-backup");

    // 2. Set ProgID details
    SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile", L"", L"Preserve Data Backup file");
    SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile", L"FriendlyTypeName", L"Preserve Data Backup file");
    SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\DefaultIcon", L"", iconStr);

    // 3. Shell Open Command
    SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\shell\\open", L"", L"Open in Preserve Data Studio");
    SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\shell\\open\\command", L"", openCommand);

    // 4. Shell Verify Command
    SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\shell\\verify", L"", L"Verify Backup Integrity (Preserve Data)");
    SetRegistryValue(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\shell\\verify\\command", L"", verifyCommand);

    // 5. Notify Windows Shell of association change
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    return true;
}

bool ShellAssociation::UnregisterFileType() {
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\.pdi");
    RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile");
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);
    return true;
}

bool ShellAssociation::IsFileTypeRegistered() {
    HKEY hKey = NULL;
    LONG result = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\.pdi", 0, KEY_READ, &hKey);
    if (result == ERROR_SUCCESS) {
        RegCloseKey(hKey);
        return true;
    }
    return false;
}

NotInstalledPromptInfo ShellAssociation::BuildNotInstalledPromptInfo(const std::wstring& targetFilePath) {
    return BuildNotInstalledPromptInfoFor(ExtData::Instance().GetFresh(), targetFilePath);
}

NotInstalledPromptInfo ShellAssociation::BuildNotInstalledPromptInfoFor(const ExtDataInfo& ext, const std::wstring& /*targetFilePath*/) {
    NotInstalledPromptInfo info;
    info.title = L"Preserve Data Studio";
    info.mainInstruction = L"Preserve Data Studio was not found on this system.";
    info.bodyText = L"Preserve Data Studio is not installed in this system, only the software can restore this exclusive backup archive format. Please install the software and try again later.";
    info.downloadButtonLabel = L"Install Software";
    info.laterButtonLabel = L"Install and Backup Later";
    info.downloadUrl = ExtData::Utf8ToWide(ext.downloadUrl.empty() ? ext.websiteUrl : ext.downloadUrl);
    info.githubUrl = ExtData::Utf8ToWide(ext.githubUrl);
    info.websiteUrl = ExtData::Utf8ToWide(ext.websiteUrl);
    info.supportEmail = ExtData::Utf8ToWide(ext.supportEmail);
    info.footerHyperlinkHtml.clear();
    return info;
}

void ShellAssociation::ShowAppNotFoundDialog(const std::wstring& targetFilePath) {
    NotInstalledPromptInfo info = BuildNotInstalledPromptInfo(targetFilePath);

    using PFNTaskDialogIndirect = HRESULT (WINAPI*)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    HMODULE hComCtl = LoadLibraryW(L"comctl32.dll");
    PFNTaskDialogIndirect pTaskDialogIndirect = hComCtl
        ? reinterpret_cast<PFNTaskDialogIndirect>(GetProcAddress(hComCtl, "TaskDialogIndirect"))
        : nullptr;

    if (pTaskDialogIndirect) {
        const TASKDIALOG_BUTTON buttons[] = {
            { 1001, info.downloadButtonLabel.c_str() },
            { IDCANCEL, info.laterButtonLabel.c_str() }
        };

        TASKDIALOGCONFIG tdc{};
        tdc.cbSize = sizeof(tdc);
        tdc.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION | TDF_USE_COMMAND_LINKS;
        tdc.pszWindowTitle = info.title.c_str();
        tdc.pszMainIcon = TD_WARNING_ICON;
        tdc.pszMainInstruction = info.mainInstruction.c_str();
        tdc.pszContent = info.bodyText.c_str();
        tdc.cButtons = 2;
        tdc.pButtons = buttons;
        tdc.nDefaultButton = 1001;

        int clickedBtn = 0;
        HRESULT hr = pTaskDialogIndirect(&tdc, &clickedBtn, nullptr, nullptr);
        if (hComCtl) FreeLibrary(hComCtl);
        if (SUCCEEDED(hr)) {
            if (clickedBtn == 1001) {
                DownloadAndInstallSoftware(info, targetFilePath);
            }
            return;
        }
    } else if (hComCtl) {
        FreeLibrary(hComCtl);
    }

    // Minimal fallback prompt when ComCtl v6 is not enabled in the host process
    std::wstring fallbackMsg = info.mainInstruction + L"\n\n" + info.bodyText +
                               L"\n\nYes = Install Software\nNo = Install and Backup Later";
    int choice = MessageBoxW(
        NULL,
        fallbackMsg.c_str(),
        info.title.c_str(),
        MB_ICONWARNING | MB_YESNO | MB_TOPMOST
    );
    if (choice == IDYES) {
        DownloadAndInstallSoftware(info, targetFilePath);
    }
}

} // namespace PreserveData
