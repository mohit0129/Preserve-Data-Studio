#pragma once

#include <string>
#include <filesystem>
#include <windows.h>

namespace PreserveData {

class ShellAssociation {
public:
    // Registers the .pdi file extension under HKCU\Software\Classes as "Preserve Data Backup file"
    static bool RegisterFileType();

    // Removes the file association from the Windows registry
    static bool UnregisterFileType();

    // Checks if the .pdi file extension is currently registered
    static bool IsFileTypeRegistered();

    // Displays a modal dialog when Preserve Data Studio is missing
    static void ShowAppNotFoundDialog(const std::wstring& targetFilePath = L"");

    // Retrieves current executable path
    static std::filesystem::path GetCurrentExecutablePath();
};

} // namespace PreserveData
