#pragma once
#include <windows.h>
#include <d3d11.h>
#include <gdiplus.h>
#include <string>
#include <filesystem>
#include <vector>
#include <cmath>

#pragma comment(lib, "gdiplus.lib")

namespace PreserveData {

class TextureLoader {
public:
    static bool InitGDIPlus(ULONG_PTR& outToken) {
        Gdiplus::GdiplusStartupInput gdiplusStartupInput;
        Gdiplus::Status status = Gdiplus::GdiplusStartup(&outToken, &gdiplusStartupInput, NULL);
        return (status == Gdiplus::Ok);
    }

    static void ShutdownGDIPlus(ULONG_PTR token) {
        if (token) {
            Gdiplus::GdiplusShutdown(token);
        }
    }

    // Resolves path whether running from root directory, bin/ subdirectory, or installed folder
    static std::wstring ResolveAssetPath(const std::wstring& relPath) {
        if (std::filesystem::exists(relPath)) {
            return relPath;
        }

        wchar_t exePathBuf[MAX_PATH] = { 0 };
        GetModuleFileNameW(NULL, exePathBuf, MAX_PATH);
        std::filesystem::path exeDir = std::filesystem::path(exePathBuf).parent_path();

        // Check in exe folder (e.g. bin/resources/...)
        std::filesystem::path inExe = exeDir / relPath;
        if (std::filesystem::exists(inExe)) {
            return inExe.wstring();
        }

        // Check in parent folder (e.g. bin/../resources/...)
        std::filesystem::path inParent = exeDir.parent_path() / relPath;
        if (std::filesystem::exists(inParent)) {
            return inParent.wstring();
        }

        return relPath;
    }

    static ID3D11ShaderResourceView* CreateTextureFromRGBA(
        ID3D11Device* pDevice,
        const uint8_t* pRgbaData,
        int width,
        int height)
    {
        if (!pDevice || !pRgbaData || width <= 0 || height <= 0) return nullptr;

        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = (UINT)width;
        desc.Height = (UINT)height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        desc.CPUAccessFlags = 0;

        D3D11_SUBRESOURCE_DATA subResource = {};
        subResource.pSysMem = pRgbaData;
        subResource.SysMemPitch = (UINT)width * 4;
        subResource.SysMemSlicePitch = 0;

        ID3D11Texture2D* pTexture = nullptr;
        HRESULT hr = pDevice->CreateTexture2D(&desc, &subResource, &pTexture);
        if (FAILED(hr) || !pTexture) {
            return nullptr;
        }

        D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Texture2D.MipLevels = desc.MipLevels;
        srvDesc.Texture2D.MostDetailedMip = 0;

        ID3D11ShaderResourceView* pSRV = nullptr;
        hr = pDevice->CreateShaderResourceView(pTexture, &srvDesc, &pSRV);
        pTexture->Release();

        return SUCCEEDED(hr) ? pSRV : nullptr;
    }

    static ID3D11ShaderResourceView* CreateTextureFromHICON(
        ID3D11Device* pDevice,
        HICON hIcon,
        int targetSize,
        int& outWidth,
        int& outHeight)
    {
        outWidth = 0;
        outHeight = 0;
        if (!pDevice || !hIcon) return nullptr;

        HDC hdcScreen = GetDC(NULL);
        HDC hdcMem = CreateCompatibleDC(hdcScreen);

        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = targetSize;
        bmi.bmiHeader.biHeight = -targetSize; // Top-down
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        void* pBits = nullptr;
        HBITMAP hBmp = CreateDIBSection(hdcMem, &bmi, DIB_RGB_COLORS, &pBits, NULL, 0);
        if (!hBmp || !pBits) {
            DeleteDC(hdcMem);
            ReleaseDC(NULL, hdcScreen);
            return nullptr;
        }

        HGDIOBJ hOldBmp = SelectObject(hdcMem, hBmp);

        // Clear DIB section to transparent 0
        memset(pBits, 0, targetSize * targetSize * 4);

        // Render HICON to 32-bit DIB section
        DrawIconEx(hdcMem, 0, 0, hIcon, targetSize, targetSize, 0, NULL, DI_NORMAL);

        // Convert BGRA to RGBA
        std::vector<uint8_t> rgba(targetSize * targetSize * 4);
        const uint8_t* pSrc = (const uint8_t*)pBits;
        bool hasAlpha = false;

        for (int i = 0; i < targetSize * targetSize; ++i) {
            uint8_t b = pSrc[i * 4 + 0];
            uint8_t g = pSrc[i * 4 + 1];
            uint8_t r = pSrc[i * 4 + 2];
            uint8_t a = pSrc[i * 4 + 3];

            if (a > 0) hasAlpha = true;

            rgba[i * 4 + 0] = r;
            rgba[i * 4 + 1] = g;
            rgba[i * 4 + 2] = b;
            rgba[i * 4 + 3] = a;
        }

        // If icon lacked 32-bit alpha channel, infer alpha from non-black pixels
        if (!hasAlpha) {
            for (int i = 0; i < targetSize * targetSize; ++i) {
                uint8_t r = rgba[i * 4 + 0];
                uint8_t g = rgba[i * 4 + 1];
                uint8_t b = rgba[i * 4 + 2];
                rgba[i * 4 + 3] = (r == 0 && g == 0 && b == 0) ? 0 : 255;
            }
        }

        SelectObject(hdcMem, hOldBmp);
        DeleteObject(hBmp);
        DeleteDC(hdcMem);
        ReleaseDC(NULL, hdcScreen);

        ID3D11ShaderResourceView* pSRV = CreateTextureFromRGBA(pDevice, rgba.data(), targetSize, targetSize);
        if (pSRV) {
            outWidth = targetSize;
            outHeight = targetSize;
        }
        return pSRV;
    }

    static ID3D11ShaderResourceView* LoadTextureFromFile(
        ID3D11Device* pDevice,
        const std::wstring& relPath,
        int& outWidth,
        int& outHeight)
    {
        outWidth = 0;
        outHeight = 0;
        if (!pDevice) return nullptr;

        std::wstring fullPath = ResolveAssetPath(relPath);
        if (!std::filesystem::exists(fullPath)) {
            return nullptr;
        }

        // Check if file is .ico
        std::filesystem::path fsPath(fullPath);
        std::string ext = fsPath.extension().string();
        for (char& c : ext) c = (char)tolower(c);

        if (ext == ".ico") {
            // Load 48x48 icon for crisp rendering
            HICON hIco = (HICON)LoadImageW(NULL, fullPath.c_str(), IMAGE_ICON, 48, 48, LR_LOADFROMFILE);
            if (!hIco) {
                hIco = (HICON)LoadImageW(NULL, fullPath.c_str(), IMAGE_ICON, 32, 32, LR_LOADFROMFILE);
            }
            if (hIco) {
                ID3D11ShaderResourceView* pSRV = CreateTextureFromHICON(pDevice, hIco, 48, outWidth, outHeight);
                DestroyIcon(hIco);
                if (pSRV) return pSRV;
            }
        }

        // For PNG, JPG, BMP, or fallback for ICO: use GDI+
        Gdiplus::Bitmap* bmp = Gdiplus::Bitmap::FromFile(fullPath.c_str());
        if (bmp && bmp->GetLastStatus() == Gdiplus::Ok) {
            UINT width = bmp->GetWidth();
            UINT height = bmp->GetHeight();
            if (width > 0 && height > 0) {
                Gdiplus::Rect rect(0, 0, width, height);
                Gdiplus::BitmapData bmpData;
                if (bmp->LockBits(&rect, Gdiplus::ImageLockModeRead, PixelFormat32bppARGB, &bmpData) == Gdiplus::Ok) {
                    std::vector<uint8_t> rgbaBuffer(width * height * 4);
                    const uint8_t* pSrc = (const uint8_t*)bmpData.Scan0;
                    for (UINT y = 0; y < height; ++y) {
                        const uint8_t* rowSrc = pSrc + y * bmpData.Stride;
                        uint8_t* rowDst = rgbaBuffer.data() + y * width * 4;
                        for (UINT x = 0; x < width; ++x) {
                            uint8_t b = rowSrc[x * 4 + 0];
                            uint8_t g = rowSrc[x * 4 + 1];
                            uint8_t r = rowSrc[x * 4 + 2];
                            uint8_t a = rowSrc[x * 4 + 3];

                            rowDst[x * 4 + 0] = r;
                            rowDst[x * 4 + 1] = g;
                            rowDst[x * 4 + 2] = b;
                            rowDst[x * 4 + 3] = a;
                        }
                    }
                    bmp->UnlockBits(&bmpData);
                    delete bmp;

                    ID3D11ShaderResourceView* pSRV = CreateTextureFromRGBA(pDevice, rgbaBuffer.data(), (int)width, (int)height);
                    if (pSRV) {
                        outWidth = (int)width;
                        outHeight = (int)height;
                        return pSRV;
                    }
                }
            }
            delete bmp;
        }

        return nullptr;
    }

    // High-fidelity fallback procedural shield generator (so the UI ALWAYS has a beautiful logo)
    static ID3D11ShaderResourceView* CreateProceduralShieldTexture(
        ID3D11Device* pDevice,
        int size,
        int& outWidth,
        int& outHeight)
    {
        outWidth = 0;
        outHeight = 0;
        if (!pDevice || size <= 0) return nullptr;

        std::vector<uint8_t> rgba(size * size * 4, 0);
        float cx = (size - 1) / 2.0f;
        float cy = (size - 1) / 2.0f;
        float radius = size / 2.0f;

        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                float nx = (x - cx) / (radius * 0.95f);
                float ny = (cy - y) / (radius * 0.95f);

                bool is_inside = false;
                float top_bound = 0.85f - 0.25f * (nx * nx);

                if (ny <= top_bound && std::abs(nx) <= 0.88f) {
                    if (ny >= 0.0f) {
                        is_inside = true;
                    } else {
                        float t = -ny;
                        float allowed_w = 0.88f * (1.0f - std::pow(t, 1.3f));
                        if (std::abs(nx) <= allowed_w) {
                            is_inside = true;
                        }
                    }
                }

                int idx = (y * size + x) * 4;
                if (!is_inside) {
                    rgba[idx + 0] = 0;
                    rgba[idx + 1] = 0;
                    rgba[idx + 2] = 0;
                    rgba[idx + 3] = 0;
                } else {
                    float lock_dx = nx;
                    float lock_dy = ny - 0.05f;
                    float lock_dist = std::sqrt(lock_dx * lock_dx + lock_dy * lock_dy);

                    if (lock_dist < 0.28f) {
                        if (lock_dist < 0.12f) {
                            rgba[idx + 0] = 25; rgba[idx + 1] = 35; rgba[idx + 2] = 55; rgba[idx + 3] = 255;
                        } else if (lock_dist < 0.22f) {
                            float t_gold = (lock_dist - 0.12f) / 0.10f;
                            rgba[idx + 0] = (uint8_t)(255 - 20 * t_gold);
                            rgba[idx + 1] = (uint8_t)(210 - 40 * t_gold);
                            rgba[idx + 2] = (uint8_t)(40 - 20 * t_gold);
                            rgba[idx + 3] = 255;
                        } else {
                            rgba[idx + 0] = 70; rgba[idx + 1] = 180; rgba[idx + 2] = 240; rgba[idx + 3] = 255;
                        }
                    } else if (std::abs(nx) > 0.72f || (ny > top_bound - 0.15f) || (ny < -0.65f)) {
                        float t_vert = (ny + 0.95f) / 1.8f;
                        rgba[idx + 0] = (uint8_t)(20 + 30 * t_vert);
                        rgba[idx + 1] = (uint8_t)(120 + 110 * t_vert);
                        rgba[idx + 2] = (uint8_t)(220 + 35 * t_vert);
                        rgba[idx + 3] = 255;
                    } else {
                        float t_vert = (ny + 0.95f) / 1.8f;
                        uint8_t r = (uint8_t)(12 + 25 * t_vert);
                        uint8_t g = (uint8_t)(45 + 55 * t_vert);
                        uint8_t b = (uint8_t)(110 + 110 * t_vert);

                        float diag = (nx + ny) * 0.5f;
                        if (diag > 0.1f && diag < 0.35f) {
                            r = (uint8_t)min(255, (int)r + 45);
                            g = (uint8_t)min(255, (int)g + 60);
                            b = (uint8_t)min(255, (int)b + 60);
                        }
                        rgba[idx + 0] = r;
                        rgba[idx + 1] = g;
                        rgba[idx + 2] = b;
                        rgba[idx + 3] = 255;
                    }
                }
            }
        }

        ID3D11ShaderResourceView* pSRV = CreateTextureFromRGBA(pDevice, rgba.data(), size, size);
        if (pSRV) {
            outWidth = size;
            outHeight = size;
        }
        return pSRV;
    }
};

} // namespace PreserveData
