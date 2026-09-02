#include "ShellAssociation.hpp"
#include <shlobj.h>
#include <iostream>

#pragma comment(lib, "advapi32.lib")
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
        (const BYTE*)data.c_str(),
        (DWORD)((data.length() + 1) * sizeof(wchar_t))
    );

    RegCloseKey(hKey);
    return (result == ERROR_SUCCESS);
}

std::filesystem::path ShellAssociation::GetCurrentExecutablePath() {
    wchar_t buffer[MAX_PATH] = {0};
    GetModuleFileNameW(NULL, buffer, MAX_PATH);
    return std::filesystem::path(buffer);
}

bool ShellAssociation::RegisterFileType() {
    std::filesystem::path exePath = GetCurrentExecutablePath();
    std::wstring exeStr = exePath.wstring();
    std::wstring openCommand = L"\"" + exeStr + L"\" \"%1\"";
    std::wstring iconStr = exeStr + L",0";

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
    std::wstring verifyCommand = L"\"" + exeStr + L"\" --verify \"%1\"";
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

void ShellAssociation::ShowAppNotFoundDialog(const std::wstring& targetFilePath) {
    std::wstring message = L"Preserve Data Studio was not found on this computer.\n\n"
                           L"Please install Preserve Data Studio from the official site to open and restore this Preserve Data Backup file.";
    if (!targetFilePath.empty()) {
        message += L"\n\nTarget File: " + targetFilePath;
    }

    MessageBoxW(
        NULL,
        message.c_str(),
        L"Preserve Data Studio - Software Not Found",
        MB_ICONWARNING | MB_OK | MB_TOPMOST
    );
}

} // namespace PreserveData
