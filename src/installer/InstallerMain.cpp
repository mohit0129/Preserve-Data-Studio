#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <tlhelp32.h>
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "../../third_party/json/json.hpp"
#include "../../third_party/miniz/miniz.h"
#include "../engine/ExtDataGenerated.hpp"

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")

#ifndef DWMWA_WINDOW_CORNER_PREFERENCE
#define DWMWA_WINDOW_CORNER_PREFERENCE 33
#endif
#ifndef DWMWCP_ROUND
#define DWMWCP_ROUND 2
#endif

namespace {

constexpr int kWinW = 720;
constexpr int kWinH = 540;
constexpr int kHeaderH = 78;
constexpr int kFooterH = 58;

constexpr int IDI_APP_ICON = 101;
constexpr int IDR_TERMS_MD = 102;
constexpr char kPayloadMagic[8] = {'P', 'D', 'S', 'I', 'N', 'S', 'T', '1'};
constexpr const wchar_t* kUninstallRegKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\PreserveDataStudio";
constexpr const wchar_t* kRunRegKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* kRunValueName = L"PreserveDataEngine";
constexpr const wchar_t* kAppPathsKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\PreserveDataStudio.exe";

constexpr UINT WM_INSTALL_PROGRESS = WM_APP + 1;
constexpr UINT WM_INSTALL_DONE = WM_APP + 2;

enum PageId {
    PAGE_WELCOME = 0,
    PAGE_TERMS = 1,
    PAGE_PREFS = 2,
    PAGE_LOCATION = 3,
    PAGE_TASKS = 4,
    PAGE_PROGRESS = 5,
    PAGE_FINISH = 6,
};

enum CtrlId {
    IDC_BACK = 1001,
    IDC_NEXT = 1002,
    IDC_CANCEL = 1003,
    IDC_WIN_MIN = 1004,
    IDC_WIN_CLOSE = 1005,
    IDC_TERMS_EDIT = 1101,
    IDC_TERMS_ACCEPT = 1102,
    IDC_LANG_COMBO = 1201,
    IDC_THEME_DARK = 1202,
    IDC_THEME_LIGHT = 1203,
    IDC_THEME_CYBER = 1204,
    IDC_COMP_COMBO = 1205,
    IDC_INSTALL_EDIT = 1301,
    IDC_INSTALL_BROWSE = 1302,
    IDC_VAULT_EDIT = 1303,
    IDC_VAULT_BROWSE = 1304,
    IDC_SPACE_LABEL = 1305,
    IDC_TASK_DESKTOP = 1401,
    IDC_TASK_STARTMENU = 1402,
    IDC_TASK_ASSOC = 1403,
    IDC_TASK_DAEMON = 1404,
    IDC_TASK_UPDATES = 1405,
    IDC_PROG_BAR = 1501,
    IDC_PROG_STATUS = 1502,
    IDC_PROG_FILE = 1503,
    IDC_FINISH_LAUNCH = 1601,
    IDC_FINISH_DAEMON = 1602,
};

struct LanguageChoice {
    const char* code;
    const wchar_t* label;
};

// Hindi kept strictly in 2nd place to match the application language order.
constexpr LanguageChoice kLanguages[] = {
    {"en", L"English (Default)"},
    {"hi", L"\u0939\u093F\u0928\u094D\u0926\u0940 (Hindi)"},
    {"es", L"Espa\u00F1ol (Spanish)"},
    {"fr", L"Fran\u00E7ais (French)"},
    {"de", L"Deutsch (German)"},
    {"ja", L"\u65E5\u672C\u8A9E (Japanese)"},
    {"zh", L"\u4E2D\u6587 (Chinese)"},
};

constexpr const wchar_t* kCompressionLabels[] = {
    L"Store (Fastest Throughput + FastCDC Dedup)",
    L"Fast (XPRESS Huffman + Media Bypass)",
    L"Standard (DEFLATE + FastCDC)  [Recommended, Default]",
    L"Maximum (High-Ratio Multi-Core LZMA-V5)",
    L"Ultra Max (Highest Ratio Deep LZMA-V5)",
};

struct PayloadFooter {
    uint64_t zipOffset;
    uint64_t zipSize;
    char magic[8];
};

struct InstallerOptions {
    std::wstring installDir;
    std::wstring vaultDir = L"C:\\PreserveData_Backups";
    std::string languageCode = "en";
    int themeId = 0; // 0=Obsidian Dark, 1=Clean Slate Light, 2=Midnight Cyber
    int compressionLevel = 2; // Standard (Recommended, Default)
    bool acceptTerms = false;
    bool createDesktopShortcut = true;
    bool createStartMenuShortcut = true;
    bool registerFileAssoc = true;
    bool runEngineOnLogin = true;
    bool autoCheckUpdates = true;
    bool launchOnFinish = true;
    bool silent = false;
    bool uninstall = false;
};

struct InstallerApp {
    HINSTANCE hInst = nullptr;
    HWND hwnd = nullptr;
    HFONT fontBody = nullptr;
    HFONT fontBold = nullptr;
    HFONT fontTitle = nullptr;
    HFONT fontHeaderTitle = nullptr;
    HFONT fontSub = nullptr;
    HFONT fontMono = nullptr;
    HBRUSH bgBrush = nullptr;
    HBRUSH headerBrush = nullptr;
    HBRUSH footerBrush = nullptr;
    HICON appIcon = nullptr;
    HICON appIconSm = nullptr;

    int page = PAGE_WELCOME;
    int hoveredCtrlId = 0;
    InstallerOptions opts;
    std::vector<HWND> pageControls;

    HWND hTermsAccept = nullptr;
    HWND hLangCombo = nullptr;
    HWND hThemeDark = nullptr;
    HWND hThemeLight = nullptr;
    HWND hThemeCyber = nullptr;
    HWND hCompCombo = nullptr;
    HWND hInstallEdit = nullptr;
    HWND hVaultEdit = nullptr;
    HWND hSpaceLabel = nullptr;
    HWND hTaskDesktop = nullptr;
    HWND hTaskStart = nullptr;
    HWND hTaskAssoc = nullptr;
    HWND hTaskDaemon = nullptr;
    HWND hTaskUpdates = nullptr;
    HWND hProgBar = nullptr;
    HWND hProgStatus = nullptr;
    HWND hProgFile = nullptr;
    HWND hFinishLaunch = nullptr;
    HWND hFinishDaemon = nullptr;
    HWND hBackBtn = nullptr;
    HWND hNextBtn = nullptr;
    HWND hCancelBtn = nullptr;
    HWND hMinBtn = nullptr;
    HWND hCloseBtn = nullptr;

    std::atomic<bool> installing{false};
    std::atomic<bool> installOk{false};
    std::string installError;
    std::thread worker;
    std::wstring statusText;
    std::wstring currentFileText;
    int progressPct = 0;
};

std::wstring Utf8ToWide(const std::string& utf8) {
    if (utf8.empty()) return {};
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), nullptr, 0);
    if (len <= 0) return {};
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), static_cast<int>(utf8.size()), &out[0], len);
    return out;
}

std::string WideToUtf8(const std::wstring& wide) {
    if (wide.empty()) return {};
    int len = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) return {};
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), &out[0], len, nullptr, nullptr);
    return out;
}

std::wstring GetSelfPath() {
    wchar_t buf[MAX_PATH * 2] = {0};
    GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    return buf;
}

std::wstring GetDefaultInstallDir() {
    PWSTR pf = nullptr;
    std::wstring out = L"C:\\Program Files\\Preserve Data Studio";
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &pf)) && pf) {
        out = std::wstring(pf) + L"\\" + Utf8ToWide(PreserveData::ExtDataGenerated::kAppName);
        CoTaskMemFree(pf);
    }
    return out;
}

std::wstring FormatBytesW(uint64_t bytes) {
    const wchar_t* units[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
    int idx = 0;
    double val = static_cast<double>(bytes);
    while (val >= 1024.0 && idx < 4) {
        val /= 1024.0;
        idx++;
    }
    std::wostringstream ss;
    ss << std::fixed << std::setprecision(idx == 0 ? 0 : 1) << val << L" " << units[idx];
    return ss.str();
}

std::wstring LoadTermsFromResource(HINSTANCE hInst) {
    HRSRC hRes = FindResourceW(hInst, MAKEINTRESOURCEW(IDR_TERMS_MD), RT_RCDATA);
    if (!hRes) return L"By installing this software, you agree to the Terms of Use.";
    HGLOBAL hData = LoadResource(hInst, hRes);
    if (!hData) return L"By installing this software, you agree to the Terms of Use.";
    DWORD sz = SizeofResource(hInst, hRes);
    const char* ptr = static_cast<const char*>(LockResource(hData));
    if (!ptr || sz == 0) return L"By installing this software, you agree to the Terms of Use.";
    std::string raw(ptr, sz);
    std::string crlf;
    crlf.reserve(raw.size() + 64);
    for (size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == '\n' && (i == 0 || raw[i - 1] != '\r')) crlf.push_back('\r');
        crlf.push_back(raw[i]);
    }
    return Utf8ToWide(crlf);
}

bool ReadEmbeddedPayloadFooter(const std::wstring& exePath, PayloadFooter& outFooter) {
    std::ifstream ifs(std::filesystem::path(exePath), std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) return false;
    auto fileSize = static_cast<uint64_t>(ifs.tellg());
    if (fileSize < sizeof(PayloadFooter)) return false;
    ifs.seekg(static_cast<std::streamoff>(fileSize - sizeof(PayloadFooter)), std::ios::beg);
    ifs.read(reinterpret_cast<char*>(&outFooter), sizeof(PayloadFooter));
    if (!ifs.good()) return false;
    if (std::memcmp(outFooter.magic, kPayloadMagic, 8) != 0) return false;
    if (outFooter.zipSize == 0 || outFooter.zipOffset + outFooter.zipSize + sizeof(PayloadFooter) > fileSize) {
        return false;
    }
    return true;
}

bool IsSafeRelativeZipEntry(const std::string& entry) {
    if (entry.empty()) return false;
    if (entry[0] == '/' || entry[0] == '\\') return false;
    if (entry.size() >= 2 && entry[1] == ':') return false;
    if (entry.find("..\\") != std::string::npos || entry.find("../") != std::string::npos || entry == "..") {
        return false;
    }
    return true;
}

void StopRunningProcessesGracefully() {
    HANDLE hPipe = CreateFileW(L"\\\\.\\pipe\\PreserveDataStudioEngine",
                               GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (hPipe != INVALID_HANDLE_VALUE) {
        const char* cmd = "{\"cmd\":\"shutdown\"}\n";
        DWORD written = 0;
        WriteFile(hPipe, cmd, static_cast<DWORD>(std::strlen(cmd)), &written, nullptr);
        CloseHandle(hPipe);
        Sleep(500);
    }
}

bool SetRegStr(HKEY root, const std::wstring& key, const std::wstring& name, const std::wstring& val) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, key.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    LONG rc = RegSetValueExW(hKey, name.empty() ? nullptr : name.c_str(), 0, REG_SZ,
                             reinterpret_cast<const BYTE*>(val.c_str()),
                             static_cast<DWORD>((val.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    return rc == ERROR_SUCCESS;
}

bool SetRegDword(HKEY root, const std::wstring& key, const std::wstring& name, DWORD val) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(root, key.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    LONG rc = RegSetValueExW(hKey, name.c_str(), 0, REG_DWORD,
                             reinterpret_cast<const BYTE*>(&val), sizeof(val));
    RegCloseKey(hKey);
    return rc == ERROR_SUCCESS;
}

bool CreateShellShortcut(const std::wstring& lnkPath, const std::wstring& targetExe,
                         const std::wstring& workDir, const std::wstring& desc, const std::wstring& iconPath) {
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(lnkPath).parent_path(), ec);
    IShellLinkW* psl = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_IShellLinkW, reinterpret_cast<void**>(&psl)))) {
        return false;
    }
    psl->SetPath(targetExe.c_str());
    psl->SetWorkingDirectory(workDir.c_str());
    psl->SetDescription(desc.c_str());
    psl->SetIconLocation(iconPath.c_str(), 0);

    IPersistFile* ppf = nullptr;
    bool ok = false;
    if (SUCCEEDED(psl->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&ppf)))) {
        ok = SUCCEEDED(ppf->Save(lnkPath.c_str(), TRUE));
        ppf->Release();
    }
    psl->Release();
    return ok;
}

std::wstring GetKnownFolderPathW(REFKNOWNFOLDERID id) {
    PWSTR p = nullptr;
    std::wstring res;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)) && p) {
        res = p;
        CoTaskMemFree(p);
    }
    return res;
}

std::wstring DeployPersistentGuardExe(const std::wstring& installDir) {
    std::error_code ec;
    std::filesystem::path src = std::filesystem::path(installDir) / L"PreserveDataGuard.exe";
    if (!std::filesystem::exists(src, ec) || !std::filesystem::is_regular_file(src, ec)) {
        return {};
    }

    auto tryEnv = [&](const wchar_t* envVar) -> std::wstring {
        wchar_t buf[MAX_PATH] = {0};
        DWORD len = GetEnvironmentVariableW(envVar, buf, MAX_PATH);
        if (len == 0 || len >= MAX_PATH) return {};
        std::filesystem::path guardDir = std::filesystem::path(buf) / L"PreserveDataStudio" / L"Guard";
        std::filesystem::path dst = guardDir / L"PreserveDataGuard.exe";
        std::filesystem::create_directories(guardDir, ec);
        if (ec) {
            ec.clear();
            return {};
        }
        if (CopyFileW(src.c_str(), dst.c_str(), FALSE)) {
            return dst.wstring();
        }
        if (std::filesystem::exists(dst, ec) && std::filesystem::is_regular_file(dst, ec)) {
            return dst.wstring();
        }
        return {};
    };

    std::wstring deployed = tryEnv(L"ProgramData");
    if (!deployed.empty()) return deployed;
    return tryEnv(L"LOCALAPPDATA");
}

void WritePdiRegistryEntries(const std::wstring& handlerExe) {
    std::wstring iconStr = handlerExe + L",0";
    SetRegStr(HKEY_CURRENT_USER, L"Software\\Classes\\.pdi", L"", L"PreserveData.BackupFile");
    SetRegStr(HKEY_CURRENT_USER, L"Software\\Classes\\.pdi", L"Content Type", L"application/x-preservedata-backup");
    SetRegStr(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile", L"", L"Preserve Data Backup file");
    SetRegStr(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile", L"FriendlyTypeName", L"Preserve Data Backup file");
    SetRegStr(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\DefaultIcon", L"", iconStr);
    SetRegStr(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\shell\\open", L"", L"Open in Preserve Data Studio");
    SetRegStr(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\shell\\open\\command", L"", L"\"" + handlerExe + L"\" \"%1\"");
    SetRegStr(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\shell\\verify", L"", L"Verify Backup Integrity (Preserve Data)");
    SetRegStr(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile\\shell\\verify\\command", L"", L"\"" + handlerExe + L"\" --verify \"%1\"");
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
}

void RegisterPdiAssociation(const std::wstring& installDir) {
    std::wstring persistentGuard = DeployPersistentGuardExe(installDir);
    std::filesystem::path appExe = std::filesystem::path(installDir) / L"PreserveDataStudio.exe";
    std::wstring handler = !persistentGuard.empty() ? persistentGuard : appExe.wstring();
    WritePdiRegistryEntries(handler);
}

bool IsPdiAssociationRegistered() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\.pdi", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    RegCloseKey(hKey);
    return true;
}

void WriteInitialSettings(const InstallerOptions& opts) {
    std::filesystem::path cfgDir = std::filesystem::path(opts.installDir) / L"config";
    std::error_code ec;
    std::filesystem::create_directories(cfgDir, ec);
    std::filesystem::path cfgPath = cfgDir / L"settings.json";

    nlohmann::json j = nlohmann::json::object();
    {
        std::ifstream existing(cfgPath, std::ios::binary);
        if (existing.is_open()) {
            nlohmann::json parsed = nlohmann::json::parse(existing, nullptr, false);
            if (parsed.is_object()) {
                j = std::move(parsed);
            }
        }
    }
    j["defaultDestinationDirectory"] = WideToUtf8(opts.vaultDir);
    if (!j.contains("defaultArchiveOpenDirectory")) j["defaultArchiveOpenDirectory"] = "";
    j["themeId"] = (std::max)(0, (std::min)(2, opts.themeId));
    j["languageCode"] = opts.languageCode.empty() ? "en" : opts.languageCode;
    j["defaultCompressionLevel"] = (std::max)(0, (std::min)(4, opts.compressionLevel));
    if (!j.contains("threadPoolCores")) j["threadPoolCores"] = 0;
    if (!j.contains("verifyChecksumsAfterRestore")) j["verifyChecksumsAfterRestore"] = true;
    if (!j.contains("enableSoundNotifications")) j["enableSoundNotifications"] = true;
    j["autoRegisterShellAssociation"] = opts.registerFileAssoc;
    j["autoCheckUpdatesOnStartup"] = opts.autoCheckUpdates;
    j["runEngineInBackground"] = opts.runEngineOnLogin;
    if (!j.contains("updateChannel")) j["updateChannel"] = 0;
    if (!j.contains("lastUpdateCheckIso")) j["lastUpdateCheckIso"] = "";

    std::filesystem::path tmpPath = cfgPath;
    tmpPath += L".tmp";
    {
        std::ofstream ofs(tmpPath, std::ios::binary | std::ios::trunc);
        if (ofs.is_open()) {
            const std::string data = j.dump(2) + "\n";
            ofs.write(data.data(), static_cast<std::streamsize>(data.size()));
            ofs.flush();
        }
    }
    MoveFileExW(tmpPath.c_str(), cfgPath.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

void PostProgress(HWND hwnd, InstallerApp* app, int pct, const std::wstring& status, const std::wstring& file) {
    if (!hwnd) return;
    app->progressPct = pct;
    app->statusText = status;
    app->currentFileText = file;
    PostMessageW(hwnd, WM_INSTALL_PROGRESS, static_cast<WPARAM>(pct), 0);
}

bool ExecuteInstall(const InstallerOptions& opts, InstallerApp* app, std::string& outError) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const std::wstring selfPath = GetSelfPath();
    PayloadFooter footer{};
    if (!ReadEmbeddedPayloadFooter(selfPath, footer)) {
        outError = "Installer payload is missing or corrupted.";
        CoUninitialize();
        return false;
    }

    PostProgress(app ? app->hwnd : nullptr, app, 5, L"Stopping any running background engine...", L"");
    StopRunningProcessesGracefully();

    std::error_code ec;
    std::filesystem::path installPath(opts.installDir);
    std::filesystem::create_directories(installPath, ec);
    if (ec) {
        outError = "Could not create installation folder: " + WideToUtf8(opts.installDir);
        CoUninitialize();
        return false;
    }

    PostProgress(app ? app->hwnd : nullptr, app, 10, L"Loading installation archive...", L"");
    std::vector<uint8_t> zipBytes(static_cast<size_t>(footer.zipSize));
    {
        std::ifstream ifs(std::filesystem::path(selfPath), std::ios::binary);
        if (!ifs.is_open()) {
            outError = "Unable to open installer package.";
            CoUninitialize();
            return false;
        }
        ifs.seekg(static_cast<std::streamoff>(footer.zipOffset), std::ios::beg);
        ifs.read(reinterpret_cast<char*>(zipBytes.data()), static_cast<std::streamsize>(footer.zipSize));
        if (static_cast<uint64_t>(ifs.gcount()) != footer.zipSize) {
            outError = "Failed reading embedded installer archive.";
            CoUninitialize();
            return false;
        }
    }

    mz_zip_archive zip{};
    if (!mz_zip_reader_init_mem(&zip, zipBytes.data(), zipBytes.size(), 0)) {
        outError = "Embedded installer archive is invalid.";
        CoUninitialize();
        return false;
    }

    const mz_uint totalFiles = mz_zip_reader_get_num_files(&zip);
    uint64_t totalExtractedBytes = 0;
    for (mz_uint i = 0; i < totalFiles; ++i) {
        mz_zip_archive_file_stat st{};
        if (!mz_zip_reader_file_stat(&zip, i, &st)) continue;
        std::string name(st.m_filename);
        if (!IsSafeRelativeZipEntry(name)) continue;

        std::wstring relW = Utf8ToWide(name);
        std::replace(relW.begin(), relW.end(), L'/', L'\\');
        std::filesystem::path target = installPath / relW;

        if (st.m_is_directory || (!name.empty() && (name.back() == '/' || name.back() == '\\'))) {
            std::filesystem::create_directories(target, ec);
            continue;
        }

        std::filesystem::create_directories(target.parent_path(), ec);
        size_t extractedSize = 0;
        void* pMem = mz_zip_reader_extract_to_heap(&zip, i, &extractedSize, 0);
        if (!pMem) {
            mz_zip_reader_end(&zip);
            outError = "Failed extracting file: " + name;
            CoUninitialize();
            return false;
        }
        std::filesystem::path tmpFile = target;
        tmpFile += L".pdsnew";
        {
            std::ofstream ofs(tmpFile, std::ios::binary | std::ios::trunc);
            if (!ofs.is_open()) {
                mz_free(pMem);
                mz_zip_reader_end(&zip);
                outError = "Failed writing file (close Preserve Data Studio if running): " + name;
                CoUninitialize();
                return false;
            }
            if (extractedSize > 0) {
                ofs.write(static_cast<const char*>(pMem), static_cast<std::streamsize>(extractedSize));
            }
            ofs.flush();
        }
        mz_free(pMem);
        if (!MoveFileExW(tmpFile.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            std::filesystem::remove(tmpFile, ec);
            mz_zip_reader_end(&zip);
            outError = "Could not overwrite locked file: " + name;
            CoUninitialize();
            return false;
        }
        totalExtractedBytes += extractedSize;

        if (totalFiles > 0) {
            int pct = 12 + static_cast<int>((static_cast<uint64_t>(i + 1) * 73ULL) / totalFiles);
            PostProgress(app ? app->hwnd : nullptr, app, pct, L"Extracting application files...", relW);
        }
    }
    mz_zip_reader_end(&zip);

    PostProgress(app ? app->hwnd : nullptr, app, 88, L"Saving theme, language & engine preferences...", L"config\\settings.json");
    WriteInitialSettings(opts);

    if (!opts.vaultDir.empty()) {
        std::filesystem::create_directories(std::filesystem::path(opts.vaultDir), ec);
    }

    PostProgress(app ? app->hwnd : nullptr, app, 92, L"Registering Windows uninstaller & shortcuts...", L"Uninstall.exe");
    std::filesystem::path uninstExe = installPath / L"Uninstall.exe";
    CopyFileW(selfPath.c_str(), uninstExe.c_str(), FALSE);

    const std::wstring appNameW = Utf8ToWide(PreserveData::ExtDataGenerated::kAppName);
    const std::wstring appExe = (installPath / L"PreserveDataStudio.exe").wstring();
    const std::wstring daemonExe = (installPath / L"PreserveDataEngine.exe").wstring();

    SetRegStr(HKEY_CURRENT_USER, kAppPathsKey, L"", appExe);
    SetRegStr(HKEY_CURRENT_USER, kAppPathsKey, L"Path", opts.installDir);

    SetRegStr(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"DisplayName", appNameW);
    SetRegStr(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"DisplayVersion", Utf8ToWide(PreserveData::ExtDataGenerated::kSemverPlain));
    SetRegStr(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"Publisher", Utf8ToWide(PreserveData::ExtDataGenerated::kPublisher));
    SetRegStr(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"DisplayIcon", appExe + L",0");
    SetRegStr(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"InstallLocation", opts.installDir);
    SetRegStr(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"UninstallString", L"\"" + uninstExe.wstring() + L"\" --uninstall");
    SetRegStr(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"URLInfoAbout", Utf8ToWide(PreserveData::ExtDataGenerated::kWebsiteUrl));
    SetRegDword(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"EstimatedSize", static_cast<DWORD>(totalExtractedBytes / 1024ULL));
    SetRegDword(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"NoModify", 1);
    SetRegDword(HKEY_LOCAL_MACHINE, kUninstallRegKey, L"NoRepair", 1);

    if (opts.registerFileAssoc) {
        RegisterPdiAssociation(opts.installDir);
    } else {
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\.pdi");
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile");
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    }

    if (opts.runEngineOnLogin && std::filesystem::exists(daemonExe, ec)) {
        SetRegStr(HKEY_CURRENT_USER, kRunRegKey, kRunValueName, L"\"" + daemonExe + L"\"");
    } else {
        HKEY hRun = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, KEY_WRITE, &hRun) == ERROR_SUCCESS) {
            RegDeleteValueW(hRun, kRunValueName);
            RegCloseKey(hRun);
        }
    }

    if (opts.createDesktopShortcut) {
        std::wstring userDesktop = GetKnownFolderPathW(FOLDERID_Desktop);
        std::wstring pubDesktop = GetKnownFolderPathW(FOLDERID_PublicDesktop);
        bool ok = false;
        if (!userDesktop.empty()) {
            std::wstring lnk = userDesktop + L"\\" + appNameW + L".lnk";
            ok = CreateShellShortcut(lnk, appExe, opts.installDir,
                                     Utf8ToWide(PreserveData::ExtDataGenerated::kAppDisplayTitle), appExe);
            if (ok) SHChangeNotify(SHCNE_CREATE, SHCNF_PATHW, lnk.c_str(), nullptr);
        }
        if (!ok && !pubDesktop.empty()) {
            std::wstring lnk = pubDesktop + L"\\" + appNameW + L".lnk";
            ok = CreateShellShortcut(lnk, appExe, opts.installDir,
                                     Utf8ToWide(PreserveData::ExtDataGenerated::kAppDisplayTitle), appExe);
            if (ok) SHChangeNotify(SHCNE_CREATE, SHCNF_PATHW, lnk.c_str(), nullptr);
        }
    }

    if (opts.createStartMenuShortcut) {
        std::wstring userPrograms = GetKnownFolderPathW(FOLDERID_Programs);
        std::wstring pubPrograms = GetKnownFolderPathW(FOLDERID_CommonPrograms);
        bool ok = false;
        if (!userPrograms.empty()) {
            std::wstring folder = userPrograms + L"\\" + appNameW;
            ok = CreateShellShortcut(folder + L"\\" + appNameW + L".lnk", appExe, opts.installDir,
                                     Utf8ToWide(PreserveData::ExtDataGenerated::kAppDisplayTitle), appExe);
            CreateShellShortcut(folder + L"\\Uninstall " + appNameW + L".lnk", uninstExe.wstring(), opts.installDir,
                                L"Uninstall " + appNameW, uninstExe.wstring());
        }
        if (!ok && !pubPrograms.empty()) {
            std::wstring folder = pubPrograms + L"\\" + appNameW;
            ok = CreateShellShortcut(folder + L"\\" + appNameW + L".lnk", appExe, opts.installDir,
                                     Utf8ToWide(PreserveData::ExtDataGenerated::kAppDisplayTitle), appExe);
            CreateShellShortcut(folder + L"\\Uninstall " + appNameW + L".lnk", uninstExe.wstring(), opts.installDir,
                                L"Uninstall " + appNameW, uninstExe.wstring());
        }
    }

    PostProgress(app ? app->hwnd : nullptr, app, 100, L"Installation complete!", L"");
    CoUninitialize();
    return true;
}

void ForceStopProcessesInDir(const std::wstring& installDir) {
    // 1. Graceful named-pipe shutdown for background core engine daemon
    StopRunningProcessesGracefully();

    // 2. Kill any lingering PreserveDataStudio.exe / PreserveDataEngine.exe processes directly via Win32
    //    (using full executable path prefix match so we never touch unrelated processes).
    std::wstring dirLower = installDir;
    std::transform(dirLower.begin(), dirLower.end(), dirLower.begin(), ::towlower);
    if (!dirLower.empty() && dirLower.back() != L'\\') dirLower.push_back(L'\\');

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    const DWORD selfPid = GetCurrentProcessId();
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID == selfPid) continue;
            if (_wcsicmp(pe.szExeFile, L"PreserveDataStudio.exe") != 0 &&
                _wcsicmp(pe.szExeFile, L"PreserveDataEngine.exe") != 0 &&
                _wcsicmp(pe.szExeFile, L"PreserveDataGuard.exe") != 0) {
                continue;
            }
            HANDLE hProc = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (!hProc) continue;
            wchar_t imgPath[MAX_PATH * 2] = {0};
            DWORD imgLen = static_cast<DWORD>(std::size(imgPath));
            bool inInstallDir = false;
            if (QueryFullProcessImageNameW(hProc, 0, imgPath, &imgLen)) {
                std::wstring imgLower(imgPath, imgLen);
                std::transform(imgLower.begin(), imgLower.end(), imgLower.begin(), ::towlower);
                if (imgLower.rfind(dirLower, 0) == 0) inInstallDir = true;
            }
            if (inInstallDir) {
                TerminateProcess(hProc, 0);
                WaitForSingleObject(hProc, 2000);
            }
            CloseHandle(hProc);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
}

int RunUninstallMode(bool silent) {
    const std::wstring appNameW = Utf8ToWide(PreserveData::ExtDataGenerated::kAppName);
    if (!silent) {
        int res = MessageBoxW(
            nullptr,
            (L"Are you sure you want to uninstall " + appNameW + L"?\n\nYour backup archives will NOT be deleted.").c_str(),
            (L"Uninstall " + appNameW).c_str(),
            MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2);
        if (res != IDYES) return 0;
    }

    const std::filesystem::path selfPath(GetSelfPath());
    const std::filesystem::path installPath = selfPath.parent_path();
    const std::wstring installDir = installPath.wstring();

    // Safety guard: never wipe a drive root or suspiciously short path
    if (installDir.size() < 8 || installPath == installPath.root_path()) {
        if (!silent) {
            MessageBoxW(nullptr, L"Refusing to delete an invalid installation directory.", appNameW.c_str(), MB_ICONERROR | MB_OK);
        }
        return 1;
    }

    // Move cwd out of installDir so Windows allows removing the folder
    SetCurrentDirectoryW(L"C:\\");

    ForceStopProcessesInDir(installDir);

    const bool hadPdiAssoc = IsPdiAssociationRegistered();
    std::wstring persistentGuard;
    if (hadPdiAssoc) {
        persistentGuard = DeployPersistentGuardExe(installDir);
    }

    if (!persistentGuard.empty()) {
        // Keep the lightweight standalone Guard registered for .pdi so opening a .pdi file
        // after uninstall shows "Preserve Data Studio was not found on this system."
        WritePdiRegistryEntries(persistentGuard);
    } else {
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\.pdi");
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\PreserveData.BackupFile");
    }
    RegDeleteTreeW(HKEY_CURRENT_USER, kAppPathsKey);
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kAppPathsKey);
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, kUninstallRegKey);
    HKEY hRun = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegKey, 0, KEY_WRITE, &hRun) == ERROR_SUCCESS) {
        RegDeleteValueW(hRun, kRunValueName);
        RegCloseKey(hRun);
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);

    std::error_code ec;
    for (const auto& fid : {FOLDERID_PublicDesktop, FOLDERID_Desktop}) {
        std::wstring d = GetKnownFolderPathW(fid);
        if (!d.empty()) std::filesystem::remove(d + L"\\" + appNameW + L".lnk", ec);
    }
    for (const auto& fid : {FOLDERID_CommonPrograms, FOLDERID_Programs}) {
        std::wstring p = GetKnownFolderPathW(fid);
        if (!p.empty()) std::filesystem::remove_all(p + L"\\" + appNameW, ec);
    }

    // Step 1: Delete every file & subfolder directly in C++ right now (except Uninstall.exe itself).
    for (const auto& entry : std::filesystem::directory_iterator(installPath, ec)) {
        if (ec) break;
        if (_wcsicmp(entry.path().filename().c_str(), selfPath.filename().c_str()) == 0) {
            continue;
        }
        std::error_code rmEc;
        SetFileAttributesW(entry.path().c_str(), FILE_ATTRIBUTE_NORMAL);
        std::filesystem::remove_all(entry.path(), rmEc);
    }

    // Show completion notice BEFORE launching the self-delete script so Uninstall.exe
    // exits immediately after the user clicks OK and rmdir succeeds on the very first retry.
    if (!silent) {
        MessageBoxW(nullptr, (appNameW + L" has been uninstalled cleanly.").c_str(),
                    appNameW.c_str(), MB_ICONINFORMATION | MB_OK);
    }

    // Step 2: Schedule a tiny temp .bat script (no && abort, no quoting bugs) to remove Uninstall.exe
    //         and the now-empty installDir after this process exits, then delete itself.
    wchar_t tempDir[MAX_PATH] = {0};
    if (GetTempPathW(MAX_PATH, tempDir)) {
        std::filesystem::path batPath = std::filesystem::path(tempDir) /
            (L"pds_cleanup_" + std::to_wstring(GetCurrentProcessId()) + L".bat");
        const std::string installDirUtf8 = WideToUtf8(installDir);
        const std::string batBody =
            "@echo off\r\n"
            "chcp 65001 >nul\r\n"
            "cd /d C:\\\r\n"
            "for /L %%i in (1,1,10) do (\r\n"
            "  if not exist \"" + installDirUtf8 + "\" goto done\r\n"
            "  ping 127.0.0.1 -n 2 >nul\r\n"
            "  rmdir /S /Q \"" + installDirUtf8 + "\" >nul 2>&1\r\n"
            ")\r\n"
            ":done\r\n"
            "del /F /Q \"%~f0\" >nul 2>&1\r\n";
        {
            std::ofstream ofs(batPath, std::ios::binary | std::ios::trunc);
            if (ofs.is_open()) {
                ofs.write(batBody.data(), static_cast<std::streamsize>(batBody.size()));
            }
        }
        std::wstring cmd = L"cmd.exe /c \"" + batPath.wstring() + L"\"";
        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        PROCESS_INFORMATION pi{};
        if (CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE,
                           CREATE_NO_WINDOW | DETACHED_PROCESS, nullptr, L"C:\\", &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
    }

    // Extra belt-and-suspenders: if anything was still locked, ensure Windows clears it on reboot.
    MoveFileExW(selfPath.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    MoveFileExW(installPath.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
    return 0;
}

std::wstring BrowseFolderDialog(HWND owner, const std::wstring& title, const std::wstring& initialDir) {
    std::wstring result;
    IFileOpenDialog* pfd = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_IFileOpenDialog, reinterpret_cast<void**>(&pfd)))) {
        DWORD opts = 0;
        pfd->GetOptions(&opts);
        pfd->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        pfd->SetTitle(title.c_str());
        if (!initialDir.empty()) {
            IShellItem* psi = nullptr;
            if (SUCCEEDED(SHCreateItemFromParsingName(initialDir.c_str(), nullptr, IID_IShellItem, reinterpret_cast<void**>(&psi)))) {
                pfd->SetFolder(psi);
                psi->Release();
            }
        }
        if (SUCCEEDED(pfd->Show(owner))) {
            IShellItem* psiRes = nullptr;
            if (SUCCEEDED(pfd->GetResult(&psiRes))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(psiRes->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path) {
                    result = path;
                    CoTaskMemFree(path);
                }
                psiRes->Release();
            }
        }
        pfd->Release();
    }
    return result;
}

void UpdateDiskSpaceLabel(InstallerApp* app) {
    if (!app->hSpaceLabel || !app->hInstallEdit) return;
    wchar_t dirBuf[MAX_PATH * 2] = {0};
    GetWindowTextW(app->hInstallEdit, dirBuf, static_cast<DWORD>(std::size(dirBuf)));
    std::wstring root = dirBuf;
    if (root.size() >= 3 && root[1] == L':') root = root.substr(0, 3);
    ULARGE_INTEGER freeBytes{};
    if (GetDiskFreeSpaceExW(root.c_str(), &freeBytes, nullptr, nullptr)) {
        std::wstring text = L"Space required: ~45 MB     |     Available on " + root + L": " + FormatBytesW(freeBytes.QuadPart);
        SetWindowTextW(app->hSpaceLabel, text.c_str());
    }
}

void SaveCurrentPageState(InstallerApp* app) {
    if (app->page == PAGE_TERMS && app->hTermsAccept) {
        app->opts.acceptTerms = (SendMessageW(app->hTermsAccept, BM_GETCHECK, 0, 0) == BST_CHECKED);
    } else if (app->page == PAGE_PREFS) {
        if (app->hLangCombo) {
            LRESULT sel = SendMessageW(app->hLangCombo, CB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < static_cast<LRESULT>(std::size(kLanguages))) {
                app->opts.languageCode = kLanguages[sel].code;
            }
        }
        if (app->hThemeLight && SendMessageW(app->hThemeLight, BM_GETCHECK, 0, 0) == BST_CHECKED) app->opts.themeId = 1;
        else if (app->hThemeCyber && SendMessageW(app->hThemeCyber, BM_GETCHECK, 0, 0) == BST_CHECKED) app->opts.themeId = 2;
        else app->opts.themeId = 0;

        if (app->hCompCombo) {
            LRESULT sel = SendMessageW(app->hCompCombo, CB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel <= 4) app->opts.compressionLevel = static_cast<int>(sel);
        }
    } else if (app->page == PAGE_LOCATION) {
        wchar_t buf[MAX_PATH * 2] = {0};
        if (app->hInstallEdit) {
            GetWindowTextW(app->hInstallEdit, buf, static_cast<DWORD>(std::size(buf)));
            app->opts.installDir = buf;
        }
        if (app->hVaultEdit) {
            buf[0] = L'\0';
            GetWindowTextW(app->hVaultEdit, buf, static_cast<DWORD>(std::size(buf)));
            app->opts.vaultDir = buf;
        }
    } else if (app->page == PAGE_TASKS) {
        if (app->hTaskDesktop) app->opts.createDesktopShortcut = (SendMessageW(app->hTaskDesktop, BM_GETCHECK, 0, 0) == BST_CHECKED);
        if (app->hTaskStart) app->opts.createStartMenuShortcut = (SendMessageW(app->hTaskStart, BM_GETCHECK, 0, 0) == BST_CHECKED);
        if (app->hTaskAssoc) app->opts.registerFileAssoc = (SendMessageW(app->hTaskAssoc, BM_GETCHECK, 0, 0) == BST_CHECKED);
        if (app->hTaskDaemon) app->opts.runEngineOnLogin = (SendMessageW(app->hTaskDaemon, BM_GETCHECK, 0, 0) == BST_CHECKED);
        if (app->hTaskUpdates) app->opts.autoCheckUpdates = (SendMessageW(app->hTaskUpdates, BM_GETCHECK, 0, 0) == BST_CHECKED);
    } else if (app->page == PAGE_FINISH) {
        if (app->hFinishLaunch) app->opts.launchOnFinish = (SendMessageW(app->hFinishLaunch, BM_GETCHECK, 0, 0) == BST_CHECKED);
        if (app->hFinishDaemon) app->opts.runEngineOnLogin = (SendMessageW(app->hFinishDaemon, BM_GETCHECK, 0, 0) == BST_CHECKED);
    }
}

void ClearPageControls(InstallerApp* app) {
    for (HWND h : app->pageControls) {
        if (h) DestroyWindow(h);
    }
    app->pageControls.clear();
    app->hTermsAccept = app->hLangCombo = app->hThemeDark = app->hThemeLight = app->hThemeCyber = nullptr;
    app->hCompCombo = app->hInstallEdit = app->hVaultEdit = app->hSpaceLabel = nullptr;
    app->hTaskDesktop = app->hTaskStart = app->hTaskAssoc = app->hTaskDaemon = app->hTaskUpdates = nullptr;
    app->hProgBar = app->hProgStatus = app->hProgFile = app->hFinishLaunch = app->hFinishDaemon = nullptr;
}

HWND AddCtrl(InstallerApp* app, const wchar_t* cls, const wchar_t* text, DWORD style,
             int x, int y, int w, int h, int id, HFONT font = nullptr, DWORD exStyle = 0) {
    HWND ctrl = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style,
                                x, y, w, h, app->hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                app->hInst, nullptr);
    SendMessageW(ctrl, WM_SETFONT, reinterpret_cast<WPARAM>(font ? font : app->fontBody), TRUE);
    app->pageControls.push_back(ctrl);
    return ctrl;
}

void BuildPage(InstallerApp* app, int newPage) {
    ClearPageControls(app);
    app->page = newPage;

    const int left = 28;
    const int contentW = kWinW - 56;
    const int yTop = kHeaderH + 22;

    if (newPage == PAGE_WELCOME) {
        const std::wstring appNameW = Utf8ToWide(PreserveData::ExtDataGenerated::kAppName);
        const std::wstring verW = Utf8ToWide(PreserveData::ExtDataGenerated::kAppVersion);
        const std::wstring pubW = Utf8ToWide(PreserveData::ExtDataGenerated::kPublisher);

        AddCtrl(app, L"STATIC", (L"Welcome to the " + appNameW + L" Setup Wizard").c_str(),
                0, left, yTop, contentW, 34, 0, app->fontTitle);
        AddCtrl(app, L"STATIC",
                (L"This will install " + appNameW + L" " + verW +
                 L" on your computer.\r\n\r\n"
                 L"During setup you can choose:\r\n"
                 L"   \u2022  Language (English, Hindi, Spanish, French, German, Japanese, Chinese)\r\n"
                 L"   \u2022  Theme (Obsidian Dark, Clean Slate Light, Midnight Cyber)\r\n"
                 L"   \u2022  Default compression & backup vault folder\r\n"
                 L"   \u2022  Shortcuts, .pdi association & background core engine\r\n\r\n"
                 L"Publisher: " + pubW + L"\r\n"
                 L"Click Next to continue, or Cancel to exit Setup.").c_str(),
                SS_LEFT, left, yTop + 46, contentW, 290, 0, app->fontBody);
        EnableWindow(app->hBackBtn, FALSE);
        EnableWindow(app->hNextBtn, TRUE);
        EnableWindow(app->hCancelBtn, TRUE);
        SetWindowTextW(app->hNextBtn, L"Next  >");
    } else if (newPage == PAGE_TERMS) {
        AddCtrl(app, L"STATIC", L"License Agreement & Terms of Use", 0, left, yTop, contentW, 28, 0, app->fontTitle);
        AddCtrl(app, L"STATIC", L"Please read the Terms of Use before installing:", 0, left, yTop + 32, contentW, 22, 0, app->fontSub);
        std::wstring terms = LoadTermsFromResource(app->hInst);
        AddCtrl(app, L"EDIT", terms.c_str(),
                ES_MULTILINE | ES_READONLY | WS_VSCROLL | ES_AUTOVSCROLL,
                left, yTop + 60, contentW, 194, IDC_TERMS_EDIT, app->fontMono, WS_EX_CLIENTEDGE);
        app->hTermsAccept = AddCtrl(app, L"BUTTON", L"I accept the Terms of Use and Software License Agreement",
                                    BS_AUTOCHECKBOX, left, yTop + 266, contentW, 26, IDC_TERMS_ACCEPT, app->fontBold);
        SendMessageW(app->hTermsAccept, BM_SETCHECK, app->opts.acceptTerms ? BST_CHECKED : BST_UNCHECKED, 0);
        EnableWindow(app->hBackBtn, TRUE);
        EnableWindow(app->hNextBtn, app->opts.acceptTerms ? TRUE : FALSE);
        EnableWindow(app->hCancelBtn, TRUE);
        SetWindowTextW(app->hNextBtn, L"Next  >");
    } else if (newPage == PAGE_PREFS) {
        AddCtrl(app, L"STATIC", L"Language, Theme & Defaults", 0, left, yTop, contentW, 28, 0, app->fontTitle);
        AddCtrl(app, L"STATIC", L"Choose your preferences for first launch:", 0, left, yTop + 30, contentW, 22, 0, app->fontSub);

        AddCtrl(app, L"STATIC", L"Application Language:", 0, left, yTop + 68, 300, 24, 0, app->fontBold);
        app->hLangCombo = AddCtrl(app, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, left, yTop + 96, 360, 240, IDC_LANG_COMBO);
        int selLang = 0;
        for (int i = 0; i < static_cast<int>(std::size(kLanguages)); ++i) {
            SendMessageW(app->hLangCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kLanguages[i].label));
            if (app->opts.languageCode == kLanguages[i].code) selLang = i;
        }
        SendMessageW(app->hLangCombo, CB_SETCURSEL, selLang, 0);

        AddCtrl(app, L"STATIC", L"Application Theme:", 0, left, yTop + 144, 300, 24, 0, app->fontBold);
        app->hThemeDark = AddCtrl(app, L"BUTTON", L"Obsidian Dark  (Recommended, Default)",
                                  BS_AUTORADIOBUTTON | WS_GROUP, left + 8, yTop + 172, 420, 26, IDC_THEME_DARK);
        app->hThemeLight = AddCtrl(app, L"BUTTON", L"Clean Slate Light",
                                   BS_AUTORADIOBUTTON, left + 8, yTop + 202, 420, 26, IDC_THEME_LIGHT);
        app->hThemeCyber = AddCtrl(app, L"BUTTON", L"Midnight Cyber",
                                   BS_AUTORADIOBUTTON, left + 8, yTop + 232, 420, 26, IDC_THEME_CYBER);
        SendMessageW(app->opts.themeId == 1 ? app->hThemeLight : (app->opts.themeId == 2 ? app->hThemeCyber : app->hThemeDark),
                     BM_SETCHECK, BST_CHECKED, 0);

        AddCtrl(app, L"STATIC", L"Default Compression Profile:", 0, left, yTop + 272, 340, 24, 0, app->fontBold);
        app->hCompCombo = AddCtrl(app, L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL, left, yTop + 300, 520, 220, IDC_COMP_COMBO);
        for (const auto* lbl : kCompressionLabels) {
            SendMessageW(app->hCompCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(lbl));
        }
        SendMessageW(app->hCompCombo, CB_SETCURSEL, (std::max)(0, (std::min)(4, app->opts.compressionLevel)), 0);

        EnableWindow(app->hBackBtn, TRUE);
        EnableWindow(app->hNextBtn, TRUE);
        EnableWindow(app->hCancelBtn, TRUE);
        SetWindowTextW(app->hNextBtn, L"Next  >");
    } else if (newPage == PAGE_LOCATION) {
        AddCtrl(app, L"STATIC", L"Choose Install Location & Backup Vault", 0, left, yTop, contentW, 28, 0, app->fontTitle);
        AddCtrl(app, L"STATIC", L"Select where Preserve Data Studio and your default backups will be stored:", 0, left, yTop + 30, contentW, 22, 0, app->fontSub);

        AddCtrl(app, L"STATIC", L"Destination Installation Folder:", 0, left, yTop + 74, contentW, 22, 0, app->fontBold);
        app->hInstallEdit = AddCtrl(app, L"EDIT", app->opts.installDir.c_str(), ES_AUTOHSCROLL,
                                    left, yTop + 100, 486, 30, IDC_INSTALL_EDIT, app->fontBody, WS_EX_CLIENTEDGE);
        AddCtrl(app, L"BUTTON", L"Browse...", BS_PUSHBUTTON, left + 498, yTop + 99, 106, 32, IDC_INSTALL_BROWSE);

        AddCtrl(app, L"STATIC", L"Default Backup Vault Directory:", 0, left, yTop + 154, contentW, 22, 0, app->fontBold);
        app->hVaultEdit = AddCtrl(app, L"EDIT", app->opts.vaultDir.c_str(), ES_AUTOHSCROLL,
                                  left, yTop + 180, 486, 30, IDC_VAULT_EDIT, app->fontBody, WS_EX_CLIENTEDGE);
        AddCtrl(app, L"BUTTON", L"Browse...", BS_PUSHBUTTON, left + 498, yTop + 179, 106, 32, IDC_VAULT_BROWSE);

        app->hSpaceLabel = AddCtrl(app, L"STATIC", L"", 0, left, yTop + 236, contentW, 22, IDC_SPACE_LABEL, app->fontSub);
        UpdateDiskSpaceLabel(app);

        EnableWindow(app->hBackBtn, TRUE);
        EnableWindow(app->hNextBtn, TRUE);
        EnableWindow(app->hCancelBtn, TRUE);
        SetWindowTextW(app->hNextBtn, L"Next  >");
    } else if (newPage == PAGE_TASKS) {
        AddCtrl(app, L"STATIC", L"Select Additional Tasks", 0, left, yTop, contentW, 28, 0, app->fontTitle);
        AddCtrl(app, L"STATIC", L"Choose shortcuts and system integrations:", 0, left, yTop + 30, contentW, 22, 0, app->fontSub);

        app->hTaskDesktop = AddCtrl(app, L"BUTTON", L"Create a Desktop shortcut", BS_AUTOCHECKBOX, left + 6, yTop + 74, contentW, 26, IDC_TASK_DESKTOP);
        app->hTaskStart = AddCtrl(app, L"BUTTON", L"Create a Start Menu folder and shortcut", BS_AUTOCHECKBOX, left + 6, yTop + 110, contentW, 26, IDC_TASK_STARTMENU);
        app->hTaskAssoc = AddCtrl(app, L"BUTTON", L"Associate .pdi backup archive files with Preserve Data Studio", BS_AUTOCHECKBOX, left + 6, yTop + 146, contentW, 26, IDC_TASK_ASSOC);
        app->hTaskDaemon = AddCtrl(app, L"BUTTON", L"Start core C++ engine daemon on Windows login  (Recommended)", BS_AUTOCHECKBOX, left + 6, yTop + 182, contentW, 26, IDC_TASK_DAEMON);
        app->hTaskUpdates = AddCtrl(app, L"BUTTON", L"Automatically check for updates from GitHub Releases", BS_AUTOCHECKBOX, left + 6, yTop + 218, contentW, 26, IDC_TASK_UPDATES);

        SendMessageW(app->hTaskDesktop, BM_SETCHECK, app->opts.createDesktopShortcut ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(app->hTaskStart, BM_SETCHECK, app->opts.createStartMenuShortcut ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(app->hTaskAssoc, BM_SETCHECK, app->opts.registerFileAssoc ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(app->hTaskDaemon, BM_SETCHECK, app->opts.runEngineOnLogin ? BST_CHECKED : BST_UNCHECKED, 0);
        SendMessageW(app->hTaskUpdates, BM_SETCHECK, app->opts.autoCheckUpdates ? BST_CHECKED : BST_UNCHECKED, 0);

        EnableWindow(app->hBackBtn, TRUE);
        EnableWindow(app->hNextBtn, TRUE);
        EnableWindow(app->hCancelBtn, TRUE);
        SetWindowTextW(app->hNextBtn, L"Install");
    } else if (newPage == PAGE_PROGRESS) {
        AddCtrl(app, L"STATIC", L"Installing Preserve Data Studio...", 0, left, yTop, contentW, 28, 0, app->fontTitle);
        app->hProgStatus = AddCtrl(app, L"STATIC", L"Preparing installation...", 0, left, yTop + 48, contentW, 24, IDC_PROG_STATUS, app->fontBold);
        app->hProgBar = AddCtrl(app, PROGRESS_CLASSW, L"", PBS_SMOOTH, left, yTop + 84, contentW, 26, IDC_PROG_BAR);
        SendMessageW(app->hProgBar, PBM_SETRANGE, 0, MAKELPARAM(0, 100));
        SendMessageW(app->hProgBar, PBM_SETPOS, 0, 0);
        app->hProgFile = AddCtrl(app, L"STATIC", L"", SS_PATHELLIPSIS, left, yTop + 124, contentW, 22, IDC_PROG_FILE, app->fontSub);

        EnableWindow(app->hBackBtn, FALSE);
        EnableWindow(app->hNextBtn, FALSE);
        EnableWindow(app->hCancelBtn, FALSE);
        SetWindowTextW(app->hNextBtn, L"Installing...");

        app->installing.store(true);
        if (app->worker.joinable()) app->worker.join();
        InstallerOptions copyOpts = app->opts;
        app->worker = std::thread([app, copyOpts]() {
            std::string err;
            bool ok = ExecuteInstall(copyOpts, app, err);
            app->installError = err;
            app->installOk.store(ok);
            app->installing.store(false);
            PostMessageW(app->hwnd, WM_INSTALL_DONE, ok ? 1 : 0, 0);
        });
    } else if (newPage == PAGE_FINISH) {
        const std::wstring appNameW = Utf8ToWide(PreserveData::ExtDataGenerated::kAppName);
        if (app->installOk.load()) {
            AddCtrl(app, L"STATIC", (L"Completing " + appNameW + L" Setup").c_str(), 0, left, yTop, contentW, 30, 0, app->fontTitle);
            AddCtrl(app, L"STATIC",
                    (appNameW + L" has been installed with your selected language, theme, and engine defaults.\r\n\r\n"
                     L"Click Finish to close Setup.").c_str(),
                    0, left, yTop + 46, contentW, 125, 0, app->fontBody);
            app->hFinishLaunch = AddCtrl(app, L"BUTTON", (L"Launch " + appNameW + L" now").c_str(),
                                         BS_AUTOCHECKBOX, left + 6, yTop + 190, contentW, 28, IDC_FINISH_LAUNCH, app->fontBold);
            SendMessageW(app->hFinishLaunch, BM_SETCHECK, BST_CHECKED, 0);
            app->hFinishDaemon = AddCtrl(app, L"BUTTON", L"Start background C++ engine daemon now",
                                         BS_AUTOCHECKBOX, left + 6, yTop + 228, contentW, 28, IDC_FINISH_DAEMON);
            SendMessageW(app->hFinishDaemon, BM_SETCHECK, app->opts.runEngineOnLogin ? BST_CHECKED : BST_UNCHECKED, 0);
        } else {
            AddCtrl(app, L"STATIC", L"Installation Failed", 0, left, yTop, contentW, 30, 0, app->fontTitle);
            AddCtrl(app, L"STATIC", Utf8ToWide(app->installError.empty() ? "Unknown installation error." : app->installError).c_str(),
                    0, left, yTop + 48, contentW, 130, 0, app->fontBody);
        }
        EnableWindow(app->hBackBtn, FALSE);
        EnableWindow(app->hNextBtn, TRUE);
        EnableWindow(app->hCancelBtn, FALSE);
        SetWindowTextW(app->hNextBtn, L"Finish");
    }

    InvalidateRect(app->hwnd, nullptr, TRUE);
}

void DrawHeaderWinButton(InstallerApp* app, DRAWITEMSTRUCT* dis) {
    const int id = static_cast<int>(dis->CtlID);
    const bool hovered = (app->hoveredCtrlId == id);
    COLORREF bg = RGB(11, 17, 29);
    COLORREF fg = RGB(168, 182, 204);
    if (hovered && id == IDC_WIN_CLOSE) {
        bg = RGB(220, 38, 38);
        fg = RGB(255, 255, 255);
    } else if (hovered) {
        bg = RGB(26, 36, 56);
        fg = RGB(241, 245, 249);
    }
    HBRUSH br = CreateSolidBrush(bg);
    FillRect(dis->hDC, &dis->rcItem, br);
    DeleteObject(br);
    SetBkMode(dis->hDC, TRANSPARENT);
    SetTextColor(dis->hDC, fg);
    SelectObject(dis->hDC, app->fontBody);
    DrawTextW(dis->hDC, id == IDC_WIN_CLOSE ? L"\u00D7" : L"\u2014", -1, &dis->rcItem,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* app = reinterpret_cast<InstallerApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_CREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            app = static_cast<InstallerApp*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
            app->hwnd = hwnd;

            int corner = DWMWCP_ROUND;
            DwmSetWindowAttribute(hwnd, DWMWA_WINDOW_CORNER_PREFERENCE, &corner, sizeof(corner));

            // Custom frameless Minimize & Close buttons in dark header
            app->hMinBtn = CreateWindowExW(0, L"BUTTON", L"-", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                           kWinW - 88, 1, 44, 34, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_WIN_MIN)), app->hInst, nullptr);
            app->hCloseBtn = CreateWindowExW(0, L"BUTTON", L"x", WS_CHILD | WS_VISIBLE | BS_OWNERDRAW,
                                             kWinW - 44, 1, 43, 34, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_WIN_CLOSE)), app->hInst, nullptr);

            app->hBackBtn = CreateWindowExW(0, L"BUTTON", L"<  Back", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                            kWinW - 332, kWinH - 44, 98, 32, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BACK)), app->hInst, nullptr);
            app->hNextBtn = CreateWindowExW(0, L"BUTTON", L"Next  >", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                                            kWinW - 226, kWinH - 44, 106, 32, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NEXT)), app->hInst, nullptr);
            app->hCancelBtn = CreateWindowExW(0, L"BUTTON", L"Cancel", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                              kWinW - 112, kWinH - 44, 88, 32, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CANCEL)), app->hInst, nullptr);
            SendMessageW(app->hBackBtn, WM_SETFONT, reinterpret_cast<WPARAM>(app->fontBody), TRUE);
            SendMessageW(app->hNextBtn, WM_SETFONT, reinterpret_cast<WPARAM>(app->fontBold), TRUE);
            SendMessageW(app->hCancelBtn, WM_SETFONT, reinterpret_cast<WPARAM>(app->fontBody), TRUE);

            BuildPage(app, PAGE_WELCOME);
            return 0;
        }
        case WM_NCHITTEST: {
            POINT pt{static_cast<short>(LOWORD(lParam)), static_cast<short>(HIWORD(lParam))};
            ScreenToClient(hwnd, &pt);
            if (pt.y < kHeaderH && pt.x < kWinW - 88) {
                return HTCAPTION;
            }
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }
        case WM_DRAWITEM: {
            auto* dis = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
            if (dis->CtlID == IDC_WIN_MIN || dis->CtlID == IDC_WIN_CLOSE) {
                DrawHeaderWinButton(app, dis);
                return TRUE;
            }
            break;
        }
        case WM_SETCURSOR: {
            HWND target = reinterpret_cast<HWND>(wParam);
            int id = GetDlgCtrlID(target);
            if (id != app->hoveredCtrlId) {
                int prev = app->hoveredCtrlId;
                app->hoveredCtrlId = id;
                if (prev == IDC_WIN_MIN || prev == IDC_WIN_CLOSE) {
                    HWND hp = GetDlgItem(hwnd, prev);
                    if (hp) InvalidateRect(hp, nullptr, FALSE);
                }
                if (id == IDC_WIN_MIN || id == IDC_WIN_CLOSE) {
                    InvalidateRect(target, nullptr, FALSE);
                }
            }
            break;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc{0, 0, kWinW, kWinH};

            // Classic crisp white wizard body
            FillRect(hdc, &rc, app->bgBrush);

            // Custom dark obsidian header bar
            RECT hdr{0, 0, kWinW, kHeaderH};
            FillRect(hdc, &hdr, app->headerBrush);
            HPEN accentPen = CreatePen(PS_SOLID, 2, RGB(42, 168, 255));
            HGDIOBJ oldPen = SelectObject(hdc, accentPen);
            MoveToEx(hdc, 0, kHeaderH, nullptr);
            LineTo(hdc, kWinW, kHeaderH);
            SelectObject(hdc, oldPen);
            DeleteObject(accentPen);

            if (app->appIcon) {
                DrawIconEx(hdc, 22, 14, app->appIcon, 46, 46, 0, nullptr, DI_NORMAL);
            }
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(241, 245, 249));
            SelectObject(hdc, app->fontHeaderTitle);
            std::wstring titleW = Utf8ToWide(PreserveData::ExtDataGenerated::kAppDisplayTitle);
            RECT tr{82, 15, kWinW - 104, 42};
            DrawTextW(hdc, titleW.c_str(), -1, &tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);

            SetTextColor(hdc, RGB(148, 163, 184));
            SelectObject(hdc, app->fontSub);
            std::wstring subW = L"Windows x64 Setup Wizard  \u2022  " + Utf8ToWide(PreserveData::ExtDataGenerated::kPublisher);
            RECT sr{82, 43, kWinW - 104, 65};
            DrawTextW(hdc, subW.c_str(), -1, &sr, DT_LEFT | DT_SINGLELINE);

            // Footer bar
            RECT ftr{0, kWinH - kFooterH, kWinW, kWinH};
            FillRect(hdc, &ftr, app->footerBrush);
            HPEN sepPen = CreatePen(PS_SOLID, 1, RGB(218, 225, 234));
            oldPen = SelectObject(hdc, sepPen);
            MoveToEx(hdc, 0, kWinH - kFooterH, nullptr);
            LineTo(hdc, kWinW, kWinH - kFooterH);

            // Crisp 1px outer frame border
            HGDIOBJ oldBr = SelectObject(hdc, GetStockObject(NULL_BRUSH));
            Rectangle(hdc, 0, 0, kWinW, kWinH);
            SelectObject(hdc, oldBr);
            SelectObject(hdc, oldPen);
            DeleteObject(sepPen);

            SetTextColor(hdc, RGB(108, 122, 140));
            SelectObject(hdc, app->fontSub);
            RECT cr{24, kWinH - 37, 320, kWinH - 16};
            std::wstring copyW = Utf8ToWide(PreserveData::ExtDataGenerated::kCopyright);
            DrawTextW(hdc, copyW.c_str(), -1, &cr, DT_LEFT | DT_SINGLELINE);

            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_CTLCOLORSTATIC: {
            HDC hdc = reinterpret_cast<HDC>(wParam);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, RGB(24, 34, 48));
            return reinterpret_cast<INT_PTR>(app->bgBrush);
        }
        case WM_CTLCOLORBTN: {
            return reinterpret_cast<INT_PTR>(app->bgBrush);
        }
        case WM_INSTALL_PROGRESS: {
            if (app->hProgBar) SendMessageW(app->hProgBar, PBM_SETPOS, wParam, 0);
            if (app->hProgStatus) SetWindowTextW(app->hProgStatus, app->statusText.c_str());
            if (app->hProgFile) SetWindowTextW(app->hProgFile, app->currentFileText.c_str());
            return 0;
        }
        case WM_INSTALL_DONE: {
            if (app->worker.joinable()) app->worker.join();
            BuildPage(app, PAGE_FINISH);
            return 0;
        }
        case WM_COMMAND: {
            const int id = LOWORD(wParam);
            const int code = HIWORD(wParam);
            if (id == IDC_WIN_MIN) {
                ShowWindow(hwnd, SW_MINIMIZE);
                return 0;
            }
            if (id == IDC_WIN_CLOSE || id == IDC_CANCEL) {
                if (!app->installing.load()) {
                    int r = MessageBoxW(hwnd, L"Cancel Preserve Data Studio Setup?", L"Exit Setup", MB_ICONQUESTION | MB_YESNO);
                    if (r == IDYES) DestroyWindow(hwnd);
                }
                return 0;
            }
            if (id == IDC_TERMS_ACCEPT && app->hTermsAccept) {
                app->opts.acceptTerms = (SendMessageW(app->hTermsAccept, BM_GETCHECK, 0, 0) == BST_CHECKED);
                EnableWindow(app->hNextBtn, app->opts.acceptTerms ? TRUE : FALSE);
                return 0;
            }
            if (id == IDC_TASK_DESKTOP || id == IDC_TASK_STARTMENU || id == IDC_TASK_ASSOC ||
                id == IDC_TASK_DAEMON || id == IDC_TASK_UPDATES || id == IDC_FINISH_LAUNCH || id == IDC_FINISH_DAEMON) {
                SaveCurrentPageState(app);
                return 0;
            }
            if (id == IDC_INSTALL_EDIT && code == EN_CHANGE) {
                UpdateDiskSpaceLabel(app);
                return 0;
            }
            if (id == IDC_INSTALL_BROWSE && app->hInstallEdit) {
                wchar_t cur[MAX_PATH * 2] = {0};
                GetWindowTextW(app->hInstallEdit, cur, static_cast<DWORD>(std::size(cur)));
                std::wstring chosen = BrowseFolderDialog(hwnd, L"Select Installation Folder", cur);
                if (!chosen.empty()) {
                    SetWindowTextW(app->hInstallEdit, chosen.c_str());
                    UpdateDiskSpaceLabel(app);
                }
                return 0;
            }
            if (id == IDC_VAULT_BROWSE && app->hVaultEdit) {
                wchar_t cur[MAX_PATH * 2] = {0};
                GetWindowTextW(app->hVaultEdit, cur, static_cast<DWORD>(std::size(cur)));
                std::wstring chosen = BrowseFolderDialog(hwnd, L"Select Default Backup Vault Folder", cur);
                if (!chosen.empty()) SetWindowTextW(app->hVaultEdit, chosen.c_str());
                return 0;
            }
            if (id == IDC_BACK) {
                SaveCurrentPageState(app);
                if (app->page > PAGE_WELCOME) BuildPage(app, app->page - 1);
                return 0;
            }
            if (id == IDC_NEXT) {
                SaveCurrentPageState(app);
                if (app->page == PAGE_LOCATION && app->opts.installDir.empty()) {
                    MessageBoxW(hwnd, L"Please choose a valid installation folder.", L"Setup", MB_ICONWARNING | MB_OK);
                    return 0;
                }
                if (app->page < PAGE_FINISH) {
                    BuildPage(app, app->page + 1);
                } else {
                    if (app->installOk.load()) {
                        std::filesystem::path dir(app->opts.installDir);
                        if (app->opts.runEngineOnLogin) {
                            std::filesystem::path daemon = dir / L"PreserveDataEngine.exe";
                            ShellExecuteW(nullptr, L"open", daemon.c_str(), nullptr, dir.c_str(), SW_HIDE);
                        }
                        if (app->opts.launchOnFinish) {
                            std::filesystem::path exe = dir / L"PreserveDataStudio.exe";
                            ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
                        }
                    }
                    DestroyWindow(hwnd);
                }
                return 0;
            }
            break;
        }
        case WM_CLOSE:
            if (app && app->installing.load()) return 0;
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY:
            if (app && app->worker.joinable()) app->worker.join();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void ParseCommandLine(InstallerOptions& opts) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return;
    for (int i = 1; i < argc; ++i) {
        std::wstring a = argv[i];
        if (_wcsicmp(a.c_str(), L"--uninstall") == 0 || _wcsicmp(a.c_str(), L"/uninstall") == 0) {
            opts.uninstall = true;
        } else if (_wcsicmp(a.c_str(), L"--silent") == 0 || _wcsicmp(a.c_str(), L"/S") == 0) {
            opts.silent = true;
        } else if (a.rfind(L"--dir=", 0) == 0) {
            opts.installDir = a.substr(6);
        } else if (a.rfind(L"--vault=", 0) == 0) {
            opts.vaultDir = a.substr(8);
        } else if (a.rfind(L"--lang=", 0) == 0) {
            opts.languageCode = WideToUtf8(a.substr(7));
        } else if (a.rfind(L"--theme=", 0) == 0) {
            opts.themeId = (std::max)(0, (std::min)(2, _wtoi(a.substr(8).c_str())));
        } else if (a.rfind(L"--compression=", 0) == 0) {
            opts.compressionLevel = (std::max)(0, (std::min)(4, _wtoi(a.substr(14).c_str())));
        }
    }
    LocalFree(argv);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc{sizeof(icc), ICC_STANDARD_CLASSES | ICC_PROGRESS_CLASS | ICC_BAR_CLASSES};
    InitCommonControlsEx(&icc);

    InstallerApp app;
    app.hInst = hInst;
    app.opts.installDir = GetDefaultInstallDir();
    ParseCommandLine(app.opts);

    // Auto-enter uninstall mode when launched directly as Uninstall.exe without --uninstall flag.
    if (!app.opts.uninstall) {
        std::filesystem::path self(GetSelfPath());
        if (_wcsicmp(self.filename().c_str(), L"Uninstall.exe") == 0) {
            app.opts.uninstall = true;
        }
    }

    if (app.opts.uninstall) {
        int rc = RunUninstallMode(app.opts.silent);
        CoUninitialize();
        return rc;
    }

    if (app.opts.silent) {
        std::string err;
        bool ok = ExecuteInstall(app.opts, nullptr, err);
        CoUninitialize();
        return ok ? 0 : 1;
    }

    app.fontBody = CreateFontW(-17, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    app.fontBold = CreateFontW(-17, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    app.fontHeaderTitle = CreateFontW(-22, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    app.fontTitle = CreateFontW(-24, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    app.fontSub = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    app.fontMono = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Consolas");
    app.bgBrush = CreateSolidBrush(RGB(255, 255, 255));
    app.headerBrush = CreateSolidBrush(RGB(11, 17, 29));
    app.footerBrush = CreateSolidBrush(RGB(244, 246, 250));
    app.appIcon = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 46, 46, LR_DEFAULTCOLOR));
    app.appIconSm = static_cast<HICON>(LoadImageW(hInst, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"PreserveDataStudioSetupWnd";
    wc.hIcon = app.appIcon;
    wc.hIconSm = app.appIconSm;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = app.bgBrush;
    RegisterClassExW(&wc);

    const DWORD style = WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU;
    const int posX = (GetSystemMetrics(SM_CXSCREEN) - kWinW) / 2;
    const int posY = (GetSystemMetrics(SM_CYSCREEN) - kWinH) / 2;

    std::wstring wndTitle = Utf8ToWide(PreserveData::ExtDataGenerated::kAppName) + L" Setup";
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, wndTitle.c_str(), style,
                                posX, posY, kWinW, kWinH, nullptr, nullptr, hInst, &app);
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    DeleteObject(app.fontBody);
    DeleteObject(app.fontBold);
    DeleteObject(app.fontHeaderTitle);
    DeleteObject(app.fontTitle);
    DeleteObject(app.fontSub);
    DeleteObject(app.fontMono);
    DeleteObject(app.bgBrush);
    DeleteObject(app.headerBrush);
    DeleteObject(app.footerBrush);
    if (app.appIcon) DestroyIcon(app.appIcon);
    if (app.appIconSm) DestroyIcon(app.appIconSm);
    CoUninitialize();
    return app.installOk.load() ? 0 : 2;
}
