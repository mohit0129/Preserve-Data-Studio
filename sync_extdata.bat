@echo off
setlocal
cd /d "%~dp0"
echo ========================================================
echo   SYNCING ALL FILES FROM app_info\ExtData.json
echo ========================================================
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\sync_extdata.ps1"
if %ERRORLEVEL% NEQ 0 (
    echo [ERROR] ExtData sync failed!
    pause
    exit /b %ERRORLEVEL%
)
echo.
echo All version numbers, titles, URLs, and dialogs are now synced.
echo Run build.bat to rebuild with the updated ExtData.
