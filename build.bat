@echo off
setlocal enabledelayedexpansion

echo ========================================================
echo    BUILDING PRESERVE DATA STUDIO (FLUTTER UI + C++20)
echo ========================================================

cd /d "%~dp0"

echo [SYNC] Syncing metadata from app_info\ExtData.json...
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\sync_extdata.ps1"
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] ExtData sync failed!
    exit /b %ERRORLEVEL%
)

where flutter >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Flutter CLI not found in PATH. Install Flutter Windows SDK first.
    exit /b 1
)

pushd flutter_ui
call flutter pub get --offline >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
    call flutter pub get
)
call flutter build windows --release --no-pub --no-tree-shake-icons
set BUILD_RC=%ERRORLEVEL%
popd

if %BUILD_RC% NEQ 0 (
    echo.
    echo [ERROR] Flutter Windows Release build failed with error code %BUILD_RC%
    exit /b %BUILD_RC%
)

if not exist bin mkdir bin
set RELEASE_DIR=flutter_ui\build\windows\x64\runner\Release

copy /Y "%RELEASE_DIR%\PreserveDataStudio.exe" "bin\PreserveDataStudio.exe" >nul
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Failed to copy PreserveDataStudio.exe to bin\ ^(is the app still running?^)
    exit /b 1
)
copy /Y "%RELEASE_DIR%\preserve_engine.dll" "bin\preserve_engine.dll" >nul
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Failed to copy preserve_engine.dll to bin\ ^(is the app still running?^)
    exit /b 1
)
if exist "%RELEASE_DIR%\PreserveDataGuard.exe" copy /Y "%RELEASE_DIR%\PreserveDataGuard.exe" "bin\PreserveDataGuard.exe" >nul
if exist "%RELEASE_DIR%\PreserveDataEngine.exe" (
    copy /Y "%RELEASE_DIR%\PreserveDataEngine.exe" "bin\PreserveDataEngine.exe" >nul
    if %ERRORLEVEL% NEQ 0 (
        echo [WARNING] Could not overwrite running bin\PreserveDataEngine.exe
    )
)
if exist "bin\ExtData.json" del /F /Q "bin\ExtData.json" >nul
if exist "bin\app_info" rmdir /S /Q "bin\app_info" >nul
copy /Y "%RELEASE_DIR%\flutter_windows.dll" "bin\flutter_windows.dll" >nul
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] Failed to copy flutter_windows.dll to bin\ ^(is the app still running?^)
    exit /b 1
)
if exist "bin\data" rmdir /S /Q "bin\data"
xcopy /E /I /Y "%RELEASE_DIR%\data" "bin\data" >nul

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ========================================================
    echo  [SUCCESS] PreserveDataStudio.exe deployed to bin\PreserveDataStudio.exe
    echo ========================================================
) else (
    echo.
    echo [ERROR] Failed to copy build outputs to bin\
    exit /b 1
)
