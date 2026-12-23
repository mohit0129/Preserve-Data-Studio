#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <tchar.h>
#include <iostream>

#include "../third_party/imgui/imgui.h"
#include "../third_party/imgui/backends/imgui_impl_win32.h"
#include "../third_party/imgui/backends/imgui_impl_dx11.h"

#include "ui/Theme.hpp"
#include "ui/AppUI.hpp"
#include "ui/TextureLoader.hpp"
#include "engine/ShellAssociation.hpp"

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "dwmapi.lib")

// Data
static ID3D11Device*            g_pd3dDevice = nullptr;
static ID3D11DeviceContext*     g_pd3dDeviceContext = nullptr;
static IDXGISwapChain*          g_pSwapChain = nullptr;
static UINT                     g_ResizeWidth = 0, g_ResizeHeight = 0;
static ID3D11RenderTargetView*  g_mainRenderTargetView = nullptr;
static ID3D11ShaderResourceView* g_pLogoTextureSRV = nullptr;
static int                      g_LogoTextureWidth = 0;
static int                      g_LogoTextureHeight = 0;
static ULONG_PTR                g_gdiplusToken = 0;
static PreserveData::AppUI*     g_pGlobalAppUI = nullptr;

// Forward declarations
bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

// Forward declare message handler from imgui_impl_win32.cpp
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace PreserveData {
AppFonts g_AppFonts;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    // Enable Per-Monitor High-DPI Awareness
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // Initialize GDI+ for image / texture decoding
    PreserveData::TextureLoader::InitGDIPlus(g_gdiplusToken);

    // Load Application Icon (embedded resource first, then resources/app_icon.ico fallback)
    HICON hAppIcon = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR);
    HICON hAppIconSm = (HICON)LoadImageW(hInstance, MAKEINTRESOURCEW(101), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR);
    if (!hAppIcon || !hAppIconSm) {
        std::wstring resolvedIcoPath = PreserveData::TextureLoader::ResolveAssetPath(L"resources\\app_icon.ico");
        if (!hAppIcon) hAppIcon = (HICON)LoadImageW(NULL, resolvedIcoPath.c_str(), IMAGE_ICON, 48, 48, LR_LOADFROMFILE);
        if (!hAppIconSm) hAppIconSm = (HICON)LoadImageW(NULL, resolvedIcoPath.c_str(), IMAGE_ICON, 16, 16, LR_LOADFROMFILE);
    }

    // Register Window Class
    WNDCLASSEXW wc = { sizeof(wc), CS_CLASSDC, WndProc, 0L, 0L, hInstance, hAppIcon, NULL, NULL, NULL, L"PreserveDataStudioWindowClass", hAppIconSm };
    RegisterClassExW(&wc);

    // Center Window on Primary Screen Work Area
    RECT workArea;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    int screenW = workArea.right - workArea.left;
    int screenH = workArea.bottom - workArea.top;
    int winW = (screenW >= 1480) ? 1420 : (int)(screenW * 0.96f);
    int winH = (screenH >= 980) ? 920 : (int)(screenH * 0.95f);
    if (winW < 1200) winW = (screenW > 1200) ? 1200 : screenW;
    if (winH < 760) winH = (screenH > 760) ? 760 : screenH;
    int posX = workArea.left + (screenW - winW) / 2;
    int posY = workArea.top + (screenH - winH) / 2;
    if (posX < workArea.left) posX = workArea.left;
    if (posY < workArea.top) posY = workArea.top;

    // Create Application Window
    HWND hwnd = CreateWindowW(
        wc.lpszClassName,
        L"Preserve Data Studio - Data Backup & Recovery",
        WS_OVERLAPPEDWINDOW,
        posX, posY, winW, winH,
        NULL, NULL, wc.hInstance, NULL
    );

    if (hAppIcon) {
        SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hAppIcon);
    }
    if (hAppIconSm) {
        SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hAppIconSm);
    }

    // Enable DWM client frame extension for custom frameless titlebar with native Aero shadows
    MARGINS margins = { 1, 1, 1, 1 };
    DwmExtendFrameIntoClientArea(hwnd, &margins);
    SetWindowPos(hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);

    // Initialize Direct3D
    if (!CreateDeviceD3D(hwnd)) {
        CleanupDeviceD3D();
        PreserveData::TextureLoader::ShutdownGDIPlus(g_gdiplusToken);
        UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return 1;
    }

    // Load GPU Logo Texture (tries resources\Preserve.png, resources\logo.png, resources\app_icon.png, resources\app_icon.ico, hAppIcon, then procedural shield)
    g_pLogoTextureSRV = PreserveData::TextureLoader::LoadTextureFromFile(g_pd3dDevice, L"resources\\Preserve.png", g_LogoTextureWidth, g_LogoTextureHeight);
    if (!g_pLogoTextureSRV) {
        g_pLogoTextureSRV = PreserveData::TextureLoader::LoadTextureFromFile(g_pd3dDevice, L"resources\\logo.png", g_LogoTextureWidth, g_LogoTextureHeight);
    }
    if (!g_pLogoTextureSRV) {
        g_pLogoTextureSRV = PreserveData::TextureLoader::LoadTextureFromFile(g_pd3dDevice, L"resources\\app_icon.png", g_LogoTextureWidth, g_LogoTextureHeight);
    }
    if (!g_pLogoTextureSRV) {
        g_pLogoTextureSRV = PreserveData::TextureLoader::LoadTextureFromFile(g_pd3dDevice, L"resources\\app_icon.ico", g_LogoTextureWidth, g_LogoTextureHeight);
    }
    if (!g_pLogoTextureSRV && hAppIcon) {
        g_pLogoTextureSRV = PreserveData::TextureLoader::CreateTextureFromHICON(g_pd3dDevice, hAppIcon, 48, g_LogoTextureWidth, g_LogoTextureHeight);
    }
    if (!g_pLogoTextureSRV) {
        g_pLogoTextureSRV = PreserveData::TextureLoader::CreateProceduralShieldTexture(g_pd3dDevice, 64, g_LogoTextureWidth, g_LogoTextureHeight);
    }

    // Determine screen DPI scaling factor
    float dpiScale = 1.0f;
    typedef UINT(WINAPI* PFN_GetDpiForWindow)(HWND);
    HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
    if (hUser32) {
        PFN_GetDpiForWindow pfnGetDpiForWindow = (PFN_GetDpiForWindow)GetProcAddress(hUser32, "GetDpiForWindow");
        if (pfnGetDpiForWindow) {
            UINT dpi = pfnGetDpiForWindow(hwnd);
            if (dpi > 0) {
                dpiScale = (float)dpi / 96.0f;
            }
        }
    }
    if (dpiScale < 1.0f) dpiScale = 1.0f;

    // Show the window
    ShowWindow(hwnd, SW_SHOWDEFAULT);
    UpdateWindow(hwnd);

    // Setup Dear ImGui context
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    // Load High-Quality TrueType Fonts with generous, readable typography hierarchy
    ImFontConfig fontCfg;
    fontCfg.OversampleH = 3;
    fontCfg.OversampleV = 2;
    fontCfg.PixelSnapH = true;

    // Resolve system Windows font directory
    wchar_t winDirBuf[MAX_PATH];
    GetWindowsDirectoryW(winDirBuf, MAX_PATH);
    char utf8WinDir[MAX_PATH];
    WideCharToMultiByte(CP_UTF8, 0, winDirBuf, -1, utf8WinDir, MAX_PATH, NULL, NULL);
    std::string fontsDir = std::string(utf8WinDir) + "\\Fonts\\";

    std::string segoePath = fontsDir + "segoeui.ttf";
    std::string segoeSemiPath = fontsDir + "seguisb.ttf";
    std::string segoeBoldPath = fontsDir + "segoeuib.ttf";
    std::string consolasPath = fontsDir + "consola.ttf";
    std::string segmdl2Path = fontsDir + "segmdl2.ttf";

    // Calibrated sleek and balanced typography hierarchy (scaled by DPI)
    float sizeRegular = 15.5f * dpiScale;
    float sizeBold    = 16.5f * dpiScale;
    float sizeHeader  = 22.0f * dpiScale;
    float sizeTitle   = 26.0f * dpiScale;
    float sizeMono    = 14.0f * dpiScale;

    static const ImWchar icon_ranges[] = {
        0xE700, 0xF8FF, // Private Use Area for Segoe MDL2 vector icons
        0
    };

    ImFontConfig iconCfg;
    iconCfg.MergeMode = true;
    iconCfg.PixelSnapH = true;
    iconCfg.OversampleH = 3;
    iconCfg.OversampleV = 2;
    iconCfg.GlyphOffset = ImVec2(0.0f, 1.5f);

    if (std::filesystem::exists(segoePath)) {
        PreserveData::g_AppFonts.Regular = io.Fonts->AddFontFromFileTTF(segoePath.c_str(), sizeRegular, &fontCfg);
        if (std::filesystem::exists(segmdl2Path)) {
            io.Fonts->AddFontFromFileTTF(segmdl2Path.c_str(), sizeRegular * 0.92f, &iconCfg, icon_ranges);
        }
    }
    const std::string& boldPath = std::filesystem::exists(segoeSemiPath) ? segoeSemiPath : segoeBoldPath;
    if (std::filesystem::exists(boldPath)) {
        PreserveData::g_AppFonts.Bold = io.Fonts->AddFontFromFileTTF(boldPath.c_str(), sizeBold, &fontCfg);
        if (std::filesystem::exists(segmdl2Path)) {
            io.Fonts->AddFontFromFileTTF(segmdl2Path.c_str(), sizeBold * 0.92f, &iconCfg, icon_ranges);
        }
    }
    if (std::filesystem::exists(segoeBoldPath)) {
        PreserveData::g_AppFonts.Header = io.Fonts->AddFontFromFileTTF(segoeBoldPath.c_str(), sizeHeader, &fontCfg);
        if (std::filesystem::exists(segmdl2Path)) {
            io.Fonts->AddFontFromFileTTF(segmdl2Path.c_str(), sizeHeader * 0.90f, &iconCfg, icon_ranges);
        }
        PreserveData::g_AppFonts.Title = io.Fonts->AddFontFromFileTTF(segoeBoldPath.c_str(), sizeTitle, &fontCfg);
        if (std::filesystem::exists(segmdl2Path)) {
            io.Fonts->AddFontFromFileTTF(segmdl2Path.c_str(), sizeTitle * 0.90f, &iconCfg, icon_ranges);
        }
    }
    if (std::filesystem::exists(consolasPath)) {
        PreserveData::g_AppFonts.Monospace = io.Fonts->AddFontFromFileTTF(consolasPath.c_str(), sizeMono, &fontCfg);
    }

    // Fallbacks
    if (!PreserveData::g_AppFonts.Regular) PreserveData::g_AppFonts.Regular = io.Fonts->AddFontDefault();
    if (!PreserveData::g_AppFonts.Bold) PreserveData::g_AppFonts.Bold = PreserveData::g_AppFonts.Regular;
    if (!PreserveData::g_AppFonts.Header) PreserveData::g_AppFonts.Header = PreserveData::g_AppFonts.Bold;
    if (!PreserveData::g_AppFonts.Title) PreserveData::g_AppFonts.Title = PreserveData::g_AppFonts.Bold;
    if (!PreserveData::g_AppFonts.Monospace) PreserveData::g_AppFonts.Monospace = PreserveData::g_AppFonts.Regular;

    // Explicitly set default font for whole application
    io.FontDefault = PreserveData::g_AppFonts.Regular;

    // Setup Dear ImGui style
    PreserveData::Theme::ApplyDarkModernTheme();
    if (dpiScale > 1.0f) {
        ImGui::GetStyle().ScaleAllSizes(dpiScale);
    }

    // Setup Platform/Renderer backends
    ImGui_ImplWin32_Init(hwnd);
    ImGui_ImplDX11_Init(g_pd3dDevice, g_pd3dDeviceContext);

    // Register Windows Shell File Association (.pdi -> "Preserve Data Backup file")
    PreserveData::ShellAssociation::RegisterFileType();

    // Parse command-line parameters for direct double-click file opening
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::filesystem::path targetFileToOpen;

    if (argc > 1 && argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring arg = argv[i];
            if (arg == L"--app-not-found-dialog") {
                std::wstring target = (i + 1 < argc) ? argv[++i] : L"";
                PreserveData::ShellAssociation::ShowAppNotFoundDialog(target);
                LocalFree(argv);
                CleanupDeviceD3D();
                UnregisterClassW(wc.lpszClassName, wc.hInstance);
                return 0;
            } else if (!arg.empty() && arg[0] != L'-') {
                targetFileToOpen = arg;
            }
        }
        LocalFree(argv);
    }

    // Initialize Preserve Data Studio UI Controller
    PreserveData::AppUI appUI;
    g_pGlobalAppUI = &appUI;
    appUI.Initialize(hwnd);
    if (g_pLogoTextureSRV) {
        appUI.SetLogoTexture(g_pLogoTextureSRV, g_LogoTextureWidth, g_LogoTextureHeight);
    }

    // If launched via double-clicking a Preserve Data Backup file (.pdi), load it immediately
    if (!targetFileToOpen.empty() && std::filesystem::exists(targetFileToOpen)) {
        appUI.OpenArchiveDirectly(targetFileToOpen);
    }

    // Main loop
    bool done = false;
    while (!done) {
        MSG msg;
        while (PeekMessage(&msg, nullptr, 0U, 0U, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT)
                done = true;
        }
        if (done)
            break;

        // Handle window being minimized or screen locked
        if (g_ResizeWidth != 0 && g_ResizeHeight != 0) {
            CleanupRenderTarget();
            g_pSwapChain->ResizeBuffers(0, g_ResizeWidth, g_ResizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_ResizeWidth = g_ResizeHeight = 0;
            CreateRenderTarget();
        }

        // Start Dear ImGui frame
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        // Render Preserve Data Studio Application
        appUI.Render(hwnd);

        // Rendering
        ImGui::Render();
        const float clear_color_with_alpha[4] = { 0.05f, 0.07f, 0.09f, 1.00f };
        g_pd3dDeviceContext->OMSetRenderTargets(1, &g_mainRenderTargetView, nullptr);
        g_pd3dDeviceContext->ClearRenderTargetView(g_mainRenderTargetView, clear_color_with_alpha);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_pSwapChain->Present(1, 0); // VSync enabled for smooth rendering
    }

    // Cleanup
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    g_pGlobalAppUI = nullptr;
    CleanupDeviceD3D();
    PreserveData::TextureLoader::ShutdownGDIPlus(g_gdiplusToken);
    DestroyWindow(hwnd);
    UnregisterClassW(wc.lpszClassName, wc.hInstance);

    return 0;
}

// Helper functions for DirectX 11
bool CreateDeviceD3D(HWND hWnd) {
    DXGI_SWAP_CHAIN_DESC sd;
    ZeroMemory(&sd, sizeof(sd));
    sd.BufferCount = 2;
    sd.BufferDesc.Width = 0;
    sd.BufferDesc.Height = 0;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.Flags = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hWnd;
    sd.SampleDesc.Count = 1;
    sd.SampleDesc.Quality = 0;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    UINT createDeviceFlags = 0;
    D3D_FEATURE_LEVEL featureLevel;
    const D3D_FEATURE_LEVEL featureLevelArray[2] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0, };
    HRESULT res = D3D11CreateDeviceAndSwapChain(
        nullptr,
        D3D_DRIVER_TYPE_HARDWARE,
        nullptr,
        createDeviceFlags,
        featureLevelArray,
        2,
        D3D11_SDK_VERSION,
        &sd,
        &g_pSwapChain,
        &g_pd3dDevice,
        &featureLevel,
        &g_pd3dDeviceContext
    );

    if (res == DXGI_ERROR_UNSUPPORTED) { // Fallback to WARP
        res = D3D11CreateDeviceAndSwapChain(
            nullptr,
            D3D_DRIVER_TYPE_WARP,
            nullptr,
            createDeviceFlags,
            featureLevelArray,
            2,
            D3D11_SDK_VERSION,
            &sd,
            &g_pSwapChain,
            &g_pd3dDevice,
            &featureLevel,
            &g_pd3dDeviceContext
        );
    }
    if (res != S_OK)
        return false;

    CreateRenderTarget();
    return true;
}

void CleanupDeviceD3D() {
    if (g_pLogoTextureSRV) {
        g_pLogoTextureSRV->Release();
        g_pLogoTextureSRV = nullptr;
    }
    CleanupRenderTarget();
    if (g_pSwapChain) { g_pSwapChain->Release(); g_pSwapChain = nullptr; }
    if (g_pd3dDeviceContext) { g_pd3dDeviceContext->Release(); g_pd3dDeviceContext = nullptr; }
    if (g_pd3dDevice) { g_pd3dDevice->Release(); g_pd3dDevice = nullptr; }
}

void CreateRenderTarget() {
    ID3D11Texture2D* pBackBuffer;
    g_pSwapChain->GetBuffer(0, IID_PPV_ARGS(&pBackBuffer));
    g_pd3dDevice->CreateRenderTargetView(pBackBuffer, nullptr, &g_mainRenderTargetView);
    pBackBuffer->Release();
}

void CleanupRenderTarget() {
    if (g_mainRenderTargetView) { g_mainRenderTargetView->Release(); g_mainRenderTargetView = nullptr; }
}

LRESULT WINAPI WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hWnd, msg, wParam, lParam))
        return true;

    switch (msg) {
    case WM_NCCALCSIZE:
        if (wParam == TRUE) {
            // Remove OS non-client frame so TopAppBar serves as custom titlebar
            return 0;
        }
        break;
    case WM_GETMINMAXINFO:
        {
            MINMAXINFO* mmi = (MINMAXINFO*)lParam;
            HMONITOR hMon = MonitorFromWindow(hWnd, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi = { sizeof(mi) };
            if (GetMonitorInfoW(hMon, &mi)) {
                mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
                mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
                mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
            }
            mmi->ptMinTrackSize.x = 1000;
            mmi->ptMinTrackSize.y = 650;
            return 0;
        }
    case WM_SIZE:
        if (wParam == SIZE_MINIMIZED)
            return 0;
        g_ResizeWidth = (UINT)LOWORD(lParam);
        g_ResizeHeight = (UINT)HIWORD(lParam);
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xfff0) == SC_KEYMENU) // Disable ALT application menu
            return 0;
        break;
    case WM_DEVICECHANGE:
        if (g_pGlobalAppUI) {
            g_pGlobalAppUI->RescanConnectedStorage();
        }
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hWnd, msg, wParam, lParam);
}
