#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <windows.h>
#include <shobjidl.h>

namespace PreserveData {

class FileDialogs {
public:
    // Opens modern Windows folder selection dialog
    static bool SelectFolder(HWND parentHwnd, const std::string& title, std::string& outFolderPath) {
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
                std::wstring wTitle(title.begin(), title.end());
                pfd->SetTitle(wTitle.c_str());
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

    // Opens modern Windows file selection dialog (single or multiple)
    static bool SelectFiles(HWND parentHwnd, const std::string& title, const std::string& filterName, const std::string& filterSpec, std::vector<std::string>& outFiles, bool allowMulti = true) {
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
                std::wstring wTitle(title.begin(), title.end());
                pfd->SetTitle(wTitle.c_str());
            }

            if (!filterName.empty() && !filterSpec.empty()) {
                std::wstring wName(filterName.begin(), filterName.end());
                std::wstring wSpec(filterSpec.begin(), filterSpec.end());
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
};

} // namespace PreserveData
