#pragma once

#include <string>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#endif

namespace PreserveData {

struct ExtDataInfo;

struct NotInstalledPromptInfo {
    std::wstring title;
    std::wstring mainInstruction;
    std::wstring bodyText;
    std::wstring downloadButtonLabel;
    std::wstring laterButtonLabel;
    std::wstring downloadUrl;
    std::wstring githubUrl;
    std::wstring websiteUrl;
    std::wstring supportEmail;
    std::wstring footerHyperlinkHtml;
};

class ShellAssociation {
public:
    // Registers the .pdi file extension under HKCU\Software\Classes as "Preserve Data Backup file"
    static bool RegisterFileType();

    // Removes the file association from the Windows registry
    static bool UnregisterFileType();

    // Checks if the .pdi file extension is currently registered
    static bool IsFileTypeRegistered();

    // Copies PreserveDataGuard.exe into a persistent directory that survives app uninstall
    // so double-clicking .pdi files still warns when Preserve Data Studio is not installed.
    static std::filesystem::path DeployPersistentGuardExecutable(const std::filesystem::path& sourceGuardExe);

    // Finds installed PreserveDataStudio.exe near guardDir or Windows App Paths registry
    static std::filesystem::path FindInstalledAppExecutable(const std::filesystem::path& guardDir = {});

    // Builds ExtData-driven prompt text & footer hyperlink strings (testable without blocking modal UI)
    static NotInstalledPromptInfo BuildNotInstalledPromptInfo(const std::wstring& targetFilePath = L"");
    static NotInstalledPromptInfo BuildNotInstalledPromptInfoFor(const ExtDataInfo& ext, const std::wstring& targetFilePath = L"");

    // Displays a modal dialog when Preserve Data Studio is not installed, with clickable ExtData download link
    static void ShowAppNotFoundDialog(const std::wstring& targetFilePath = L"");

    // Retrieves current executable path
    static std::filesystem::path GetCurrentExecutablePath();
};

} // namespace PreserveData
