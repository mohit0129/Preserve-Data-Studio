@echo off
setlocal enabledelayedexpansion

echo ========================================================
echo    BUILDING PRESERVE DATA STUDIO NATIVE C++ (MSVC 2026)
echo ========================================================

call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
cd /d "%~dp0"

if not exist bin mkdir bin

cl /nologo /std:c++20 /EHsc /O2 /MD /W3 /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE ^
   src\main.cpp ^
   src\ui\AppUI.cpp ^
   src\ui\Localization.cpp ^
   src\engine\CryptoHash.cpp ^
   src\engine\Compressor.cpp ^
   src\engine\Catalog.cpp ^
   src\engine\BackupEngine.cpp ^
   src\engine\RestoreEngine.cpp ^
   src\engine\HealthChecker.cpp ^
   src\engine\ActivityLog.cpp ^
   src\engine\TaskScheduler.cpp ^
   src\engine\ShellAssociation.cpp ^
   src\engine\RangeCoder.cpp ^
   src\engine\LzmaEngine.cpp ^
   src\engine\FastCDC.cpp ^
   src\engine\DeltaEngine.cpp ^
   src\engine\FormatFilter.cpp ^
   third_party\imgui\imgui.cpp ^
   third_party\imgui\imgui_draw.cpp ^
   third_party\imgui\imgui_tables.cpp ^
   third_party\imgui\imgui_widgets.cpp ^
   third_party\imgui\imgui_demo.cpp ^
   third_party\imgui\backends\imgui_impl_win32.cpp ^
   third_party\imgui\backends\imgui_impl_dx11.cpp ^
   third_party\miniz\miniz.c ^
   third_party\miniz\miniz_tdef.c ^
   third_party\miniz\miniz_tinfl.c ^
   third_party\miniz\miniz_zip.c ^
   /Ithird_party\imgui ^
   /Ithird_party\imgui\backends ^
   /Ithird_party\json ^
   /Ithird_party\miniz ^
   /Isrc ^
   /link /SUBSYSTEM:WINDOWS /ENTRY:WinMainCRTStartup ^
   d3d11.lib dxgi.lib d3dcompiler.lib bcrypt.lib shell32.lib ole32.lib user32.lib gdi32.lib gdiplus.lib comctl32.lib advapi32.lib ^
   /OUT:bin\PreserveDataStudio.exe

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ========================================================
    echo  [SUCCESS] PreserveDataStudio.exe built cleanly in bin\PreserveDataStudio.exe
    echo ========================================================
) else (
    echo.
    echo [ERROR] Build failed with error code %ERRORLEVEL%
)
