#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <filesystem>
#include <string>
#include "../engine/ShellAssociation.hpp"

// Enable Common Controls v6 so TaskDialogIndirect renders native clickable footer hyperlinks
#pragma comment(linker, "/manifestdependency:\"type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    INITCOMMONCONTROLSEX icc{ sizeof(icc), ICC_STANDARD_CLASSES | ICC_LINK_CLASS };
    InitCommonControlsEx(&icc);

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    bool forceNotInstalled = false;
    bool verifyMode = false;
    std::wstring targetFile;
    std::wstring forwardedArgs;

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (_wcsicmp(arg.c_str(), L"--test-not-installed") == 0 ||
            _wcsicmp(arg.c_str(), L"--not-installed") == 0) {
            forceNotInstalled = true;
            continue;
        }
        if (_wcsicmp(arg.c_str(), L"--verify") == 0) {
            verifyMode = true;
            continue;
        }
        if (targetFile.empty() && !arg.empty() && arg[0] != L'-') {
            targetFile = arg;
        }
    }
    if (argv) LocalFree(argv);

    std::filesystem::path guardDir = PreserveData::ShellAssociation::GetCurrentExecutablePath().parent_path();
    std::filesystem::path appExe = forceNotInstalled
        ? std::filesystem::path{}
        : PreserveData::ShellAssociation::FindInstalledAppExecutable(guardDir);

    if (!appExe.empty()) {
        if (verifyMode) forwardedArgs += L"--verify ";
        if (!targetFile.empty()) forwardedArgs += L"\"" + targetFile + L"\"";
        ShellExecuteW(NULL, L"open", appExe.c_str(),
            forwardedArgs.empty() ? NULL : forwardedArgs.c_str(),
            appExe.parent_path().c_str(), SW_SHOWNORMAL);
        return 0;
    }

    PreserveData::ShellAssociation::ShowAppNotFoundDialog(targetFile);
    return 0;
}
