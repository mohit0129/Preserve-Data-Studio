#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <windows.h>
#include <shobjidl.h>

namespace PreserveData {

class FileDialogs {
public:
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
};

} // namespace PreserveData
