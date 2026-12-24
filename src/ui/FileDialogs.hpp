#pragma once

#include <string>
#include <vector>
#include <filesystem>
#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#else
#include <cstdio>
#include <sstream>
#include "../engine/PlatformCompat.hpp"
using HWND = void*;
#endif

namespace PreserveData {

class FileDialogs {
public:
#ifdef _WIN32
    static std::wstring Utf8ToWide(const std::string& s) {
        if (s.empty()) return {};
        int len = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
        if (len <= 0) return std::wstring(s.begin(), s.end());
        std::wstring out(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), &out[0], len);
        return out;
    }

    // Opens modern Windows folder selection dialog (with optional initial directory)
    static bool SelectFolder(HWND parentHwnd, const std::string& title, std::string& outFolderPath, const std::string& initialDir = "") {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        bool uninit = SUCCEEDED(hr);

        IFileDialog* pfd = NULL;
        bool success = false;

        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
            DWORD dwOptions;
            if (SUCCEEDED(pfd->GetOptions(&dwOptions))) {
                pfd->SetOptions(dwOptions | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
            }

            if (!title.empty()) {
                std::wstring wTitle = Utf8ToWide(title);
                pfd->SetTitle(wTitle.c_str());
            }

            if (!initialDir.empty()) {
                std::wstring wDir = Utf8ToWide(initialDir);
                IShellItem* psiInit = NULL;
                if (SUCCEEDED(SHCreateItemFromParsingName(wDir.c_str(), NULL, IID_PPV_ARGS(&psiInit)))) {
                    pfd->SetFolder(psiInit);
                    pfd->SetDefaultFolder(psiInit);
                    psiInit->Release();
                }
            }

            if (SUCCEEDED(pfd->Show(parentHwnd))) {
                IShellItem* psi = NULL;
                if (SUCCEEDED(pfd->GetResult(&psi))) {
                    PWSTR pszPath = NULL;
                    if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath))) {
                        int size_needed = WideCharToMultiByte(CP_UTF8, 0, pszPath, (int)wcslen(pszPath), NULL, 0, NULL, NULL);
                        std::string strTo(size_needed, 0);
                        WideCharToMultiByte(CP_UTF8, 0, pszPath, (int)wcslen(pszPath), &strTo[0], size_needed, NULL, NULL);
                        outFolderPath = strTo;
                        CoTaskMemFree(pszPath);
                        success = true;
                    }
                    psi->Release();
                }
            }
            pfd->Release();
        }

        if (uninit) {
            CoUninitialize();
        }
        return success;
    }

    // Opens modern Windows file selection dialog (single or multiple, with optional initial directory)
    static bool SelectFiles(HWND parentHwnd, const std::string& title, const std::string& filterName, const std::string& filterSpec, std::vector<std::string>& outFiles, bool allowMulti = true, const std::string& initialDir = "") {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        bool uninit = SUCCEEDED(hr);

        IFileOpenDialog* pfd = NULL;
        bool success = false;

        if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
            DWORD dwOptions;
            if (SUCCEEDED(pfd->GetOptions(&dwOptions))) {
                DWORD flags = FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST;
                if (allowMulti) flags |= FOS_ALLOWMULTISELECT;
                pfd->SetOptions(dwOptions | flags);
            }

            if (!title.empty()) {
                std::wstring wTitle = Utf8ToWide(title);
                pfd->SetTitle(wTitle.c_str());
            }

            if (!initialDir.empty()) {
                std::wstring wDir = Utf8ToWide(initialDir);
                IShellItem* psiInit = NULL;
                if (SUCCEEDED(SHCreateItemFromParsingName(wDir.c_str(), NULL, IID_PPV_ARGS(&psiInit)))) {
                    pfd->SetFolder(psiInit);
                    pfd->SetDefaultFolder(psiInit);
                    psiInit->Release();
                }
            }

            if (!filterName.empty() && !filterSpec.empty()) {
                std::wstring wName = Utf8ToWide(filterName);
                std::wstring wSpec = Utf8ToWide(filterSpec);
                COMDLG_FILTERSPEC filter[] = { { wName.c_str(), wSpec.c_str() } };
                pfd->SetFileTypes(1, filter);
            }

            if (SUCCEEDED(pfd->Show(parentHwnd))) {
                if (allowMulti) {
                    IShellItemArray* psia = NULL;
                    if (SUCCEEDED(pfd->GetResults(&psia))) {
                        DWORD count = 0;
                        psia->GetCount(&count);
                        for (DWORD i = 0; i < count; ++i) {
                            IShellItem* psi = NULL;
                            if (SUCCEEDED(psia->GetItemAt(i, &psi))) {
                                PWSTR pszPath = NULL;
                                if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath))) {
                                    int size_needed = WideCharToMultiByte(CP_UTF8, 0, pszPath, (int)wcslen(pszPath), NULL, 0, NULL, NULL);
                                    std::string strTo(size_needed, 0);
                                    WideCharToMultiByte(CP_UTF8, 0, pszPath, (int)wcslen(pszPath), &strTo[0], size_needed, NULL, NULL);
                                    outFiles.push_back(strTo);
                                    CoTaskMemFree(pszPath);
                                }
                                psi->Release();
                            }
                        }
                        psia->Release();
                        success = !outFiles.empty();
                    }
                } else {
                    IShellItem* psi = NULL;
                    if (SUCCEEDED(pfd->GetResult(&psi))) {
                        PWSTR pszPath = NULL;
                        if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath))) {
                            int size_needed = WideCharToMultiByte(CP_UTF8, 0, pszPath, (int)wcslen(pszPath), NULL, 0, NULL, NULL);
                            std::string strTo(size_needed, 0);
                            WideCharToMultiByte(CP_UTF8, 0, pszPath, (int)wcslen(pszPath), &strTo[0], size_needed, NULL, NULL);
                            outFiles.push_back(strTo);
                            CoTaskMemFree(pszPath);
                            success = true;
                        }
                        psi->Release();
                    }
                }
            }
            pfd->Release();
        }

        if (uninit) {
            CoUninitialize();
        }
        return success;
    }

    // Opens modern Windows Save File dialog
    static bool SaveFile(
        HWND parentHwnd,
        const std::string& title,
        const std::string& filterName,
        const std::string& filterSpec,
        const std::string& defaultExt,
        const std::string& defaultFileName,
        std::string& outFilePath,
        const std::string& initialDir = ""
    ) {
        HRESULT hr = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        bool uninit = SUCCEEDED(hr);

        IFileSaveDialog* pfd = NULL;
        bool success = false;

        if (SUCCEEDED(CoCreateInstance(CLSID_FileSaveDialog, NULL, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&pfd)))) {
            DWORD dwOptions = 0;
            if (SUCCEEDED(pfd->GetOptions(&dwOptions))) {
                pfd->SetOptions(dwOptions | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT | FOS_PATHMUSTEXIST);
            }
            if (!title.empty()) {
                std::wstring wTitle = Utf8ToWide(title);
                pfd->SetTitle(wTitle.c_str());
            }
            if (!defaultExt.empty()) {
                std::wstring wExt = Utf8ToWide(defaultExt);
                pfd->SetDefaultExtension(wExt.c_str());
            }
            if (!defaultFileName.empty()) {
                std::wstring wName = Utf8ToWide(defaultFileName);
                pfd->SetFileName(wName.c_str());
            }
            if (!initialDir.empty()) {
                std::wstring wDir = Utf8ToWide(initialDir);
                IShellItem* psiInit = NULL;
                if (SUCCEEDED(SHCreateItemFromParsingName(wDir.c_str(), NULL, IID_PPV_ARGS(&psiInit)))) {
                    pfd->SetFolder(psiInit);
                    pfd->SetDefaultFolder(psiInit);
                    psiInit->Release();
                }
            }
            if (!filterName.empty() && !filterSpec.empty()) {
                std::wstring wName = Utf8ToWide(filterName);
                std::wstring wSpec = Utf8ToWide(filterSpec);
                COMDLG_FILTERSPEC filter[] = { { wName.c_str(), wSpec.c_str() } };
                pfd->SetFileTypes(1, filter);
            }
            if (SUCCEEDED(pfd->Show(parentHwnd))) {
                IShellItem* psi = NULL;
                if (SUCCEEDED(pfd->GetResult(&psi))) {
                    PWSTR pszPath = NULL;
                    if (SUCCEEDED(psi->GetDisplayName(SIGDN_FILESYSPATH, &pszPath))) {
                        int size_needed = WideCharToMultiByte(CP_UTF8, 0, pszPath, (int)wcslen(pszPath), NULL, 0, NULL, NULL);
                        std::string strTo(size_needed, 0);
                        WideCharToMultiByte(CP_UTF8, 0, pszPath, (int)wcslen(pszPath), &strTo[0], size_needed, NULL, NULL);
                        outFilePath = strTo;
                        CoTaskMemFree(pszPath);
                        success = true;
                    }
                    psi->Release();
                }
            }
            pfd->Release();
        }

        if (uninit) {
            CoUninitialize();
        }
        return success;
    }
#else
    static std::string RunDialogCmd(const std::string& cmd) {
        FILE* fp = popen(cmd.c_str(), "r");
        if (!fp) return {};
        std::string out;
        char buf[1024];
        while (fgets(buf, sizeof(buf), fp)) out += buf;
        int rc = pclose(fp);
        if (rc != 0) return {};
        while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
        return out;
    }

    static bool SelectFolder(HWND, const std::string& title, std::string& outFolderPath, const std::string& initialDir = "") {
#ifdef __APPLE__
        std::string script = "POSIX path of (choose folder with prompt " + Platform::ShellEscapeSingleQuoted(title) + ")";
        outFolderPath = RunDialogCmd("osascript -e " + Platform::ShellEscapeSingleQuoted(script) + " 2>/dev/null");
#else
        std::string cmd = "zenity --file-selection --directory --title=" + Platform::ShellEscapeSingleQuoted(title);
        if (!initialDir.empty()) cmd += " --filename=" + Platform::ShellEscapeSingleQuoted(initialDir + "/");
        cmd += " 2>/dev/null";
        outFolderPath = RunDialogCmd(cmd);
#endif
        return !outFolderPath.empty();
    }

    static bool SelectFiles(HWND, const std::string& title, const std::string&, const std::string&, std::vector<std::string>& outFiles, bool allowMulti = true, const std::string& initialDir = "") {
        outFiles.clear();
#ifdef __APPLE__
        std::string script = allowMulti
            ? ("set fs to choose file with prompt " + Platform::ShellEscapeSingleQuoted(title) + " with multiple selections allowed\nset out to \"\"\nrepeat with f in fs\nset out to out & POSIX path of f & linefeed\nend repeat\nreturn out")
            : ("POSIX path of (choose file with prompt " + Platform::ShellEscapeSingleQuoted(title) + ")");
        std::string res = RunDialogCmd("osascript -e " + Platform::ShellEscapeSingleQuoted(script) + " 2>/dev/null");
        std::istringstream iss(res);
        std::string line;
        while (std::getline(iss, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
            if (!line.empty()) outFiles.push_back(line);
        }
#else
        std::string cmd = "zenity --file-selection --title=" + Platform::ShellEscapeSingleQuoted(title);
        if (allowMulti) cmd += " --multiple --separator=\"\n\"";
        if (!initialDir.empty()) cmd += " --filename=" + Platform::ShellEscapeSingleQuoted(initialDir + "/");
        cmd += " 2>/dev/null";
        std::string res = RunDialogCmd(cmd);
        std::istringstream iss(res);
        std::string line;
        while (std::getline(iss, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
            if (!line.empty()) outFiles.push_back(line);
        }
#endif
        return !outFiles.empty();
    }

    static bool SaveFile(
        HWND,
        const std::string& title,
        const std::string&,
        const std::string&,
        const std::string& defaultExt,
        const std::string& defaultFileName,
        std::string& outFilePath,
        const std::string& initialDir = ""
    ) {
        std::string defName = defaultFileName;
        if (!defaultExt.empty() && defName.find('.') == std::string::npos) {
            defName += "." + defaultExt;
        }
#ifdef __APPLE__
        std::string script = "POSIX path of (choose file name with prompt " + Platform::ShellEscapeSingleQuoted(title);
        if (!defName.empty()) script += " default name " + Platform::ShellEscapeSingleQuoted(defName);
        script += ")";
        outFilePath = RunDialogCmd("osascript -e " + Platform::ShellEscapeSingleQuoted(script) + " 2>/dev/null");
#else
        std::string cmd = "zenity --file-selection --save --confirm-overwrite --title=" + Platform::ShellEscapeSingleQuoted(title);
        if (!initialDir.empty() || !defName.empty()) {
            std::string pre = initialDir.empty() ? defName : (initialDir + "/" + defName);
            cmd += " --filename=" + Platform::ShellEscapeSingleQuoted(pre);
        }
        cmd += " 2>/dev/null";
        outFilePath = RunDialogCmd(cmd);
#endif
        return !outFilePath.empty();
    }
#endif
};

} // namespace PreserveData
