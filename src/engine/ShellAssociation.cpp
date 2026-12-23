#include "ShellAssociation.hpp"
#include "ExtData.hpp"
#include <shlobj.h>
#include <shellapi.h>
#include <commctrl.h>
#include <iostream>

#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")

namespace PreserveData {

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

NotInstalledPromptInfo ShellAssociation::BuildNotInstalledPromptInfoFor(const ExtDataInfo& ext, const std::wstring& targetFilePath) {
    NotInstalledPromptInfo info;
    info.title = ExtData::Utf8ToWide(ext.notInstalledTitle);
    info.mainInstruction = ExtData::Utf8ToWide(ext.appName + " is not installed on this system.");
    info.downloadButtonLabel = ExtData::Utf8ToWide(ext.downloadButtonLabel);
    info.downloadUrl = ExtData::Utf8ToWide(ext.downloadUrl.empty() ? ext.websiteUrl : ext.downloadUrl);
    info.websiteUrl = ExtData::Utf8ToWide(ext.websiteUrl);
    info.supportEmail = ExtData::Utf8ToWide(ext.supportEmail);

    std::wstring body = ExtData::Utf8ToWide(ext.notInstalledMessage);
    body += L"\n\nOnly " + ExtData::Utf8ToWide(ext.appName) + L" can read and restore this exclusive backup archive format (.pdi).";
    if (!targetFilePath.empty()) {
        body += L"\n\nSelected File:\n" + targetFilePath;
    }
    if (!info.supportEmail.empty()) {
        body += L"\n\nSupport: " + info.supportEmail;
    }
    if (!ext.supportPhone.empty()) {
        body += L"\nPhone: " + ExtData::Utf8ToWide(ext.supportPhone);
    }
    info.bodyText = body;

    std::wstring linkLabel = ExtData::Utf8ToWide(ext.notInstalledFooterLinkLabel);
    std::wstring footer = L"<a href=\"" + info.downloadUrl + L"\">" + linkLabel + L": " + info.downloadUrl + L"</a>";
    if (!info.websiteUrl.empty() && info.websiteUrl != info.downloadUrl) {
        footer += L"  |  <a href=\"" + info.websiteUrl + L"\">Official Website</a>";
    }
    if (!info.supportEmail.empty()) {
        footer += L"  |  " + info.supportEmail;
    }
    info.footerHyperlinkHtml = footer;
    return info;
}

static HRESULT CALLBACK NotInstalledTaskDialogCallback(HWND hwnd, UINT msg, WPARAM /*wParam*/, LPARAM lParam, LONG_PTR /*lpRefData*/) {
    if (msg == TDN_HYPERLINK_CLICKED && lParam != 0) {
        LPCWSTR url = reinterpret_cast<LPCWSTR>(lParam);
        ShellExecuteW(hwnd, L"open", url, NULL, NULL, SW_SHOWNORMAL);
    }
    return S_OK;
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
            { IDCANCEL, L"Close" }
        };

        TASKDIALOGCONFIG tdc{};
        tdc.cbSize = sizeof(tdc);
        tdc.dwFlags = TDF_ENABLE_HYPERLINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_USE_COMMAND_LINKS;
        tdc.pszWindowTitle = info.title.c_str();
        tdc.pszMainIcon = TD_WARNING_ICON;
        tdc.pszMainInstruction = info.mainInstruction.c_str();
        tdc.pszContent = info.bodyText.c_str();
        tdc.cButtons = 2;
        tdc.pButtons = buttons;
        tdc.nDefaultButton = 1001;
        tdc.pszFooterIcon = TD_INFORMATION_ICON;
        tdc.pszFooter = info.footerHyperlinkHtml.c_str();
        tdc.pfCallback = NotInstalledTaskDialogCallback;

        int clickedBtn = 0;
        HRESULT hr = pTaskDialogIndirect(&tdc, &clickedBtn, nullptr, nullptr);
        if (hComCtl) FreeLibrary(hComCtl);
        if (SUCCEEDED(hr)) {
            if (clickedBtn == 1001 && !info.downloadUrl.empty()) {
                ShellExecuteW(NULL, L"open", info.downloadUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
            }
            return;
        }
    } else if (hComCtl) {
        FreeLibrary(hComCtl);
    }

    // Fallback prompt when ComCtl v6 is not enabled in the host process
    std::wstring fallbackMsg = info.bodyText + L"\n\nDownload Link: " + info.downloadUrl + L"\n\nOpen the download link now?";
    int choice = MessageBoxW(
        NULL,
        fallbackMsg.c_str(),
        info.title.c_str(),
        MB_ICONWARNING | MB_YESNO | MB_TOPMOST
    );
    if (choice == IDYES && !info.downloadUrl.empty()) {
        ShellExecuteW(NULL, L"open", info.downloadUrl.c_str(), NULL, NULL, SW_SHOWNORMAL);
    }
}

} // namespace PreserveData
