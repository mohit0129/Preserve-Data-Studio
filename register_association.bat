@echo off
echo ========================================================
echo   Registering Preserve Data Backup File Association (.pdi)
echo ========================================================

set EXE_PATH=%~dp0bin\PreserveDataStudio.exe
set GUARD_PATH=%~dp0bin\PreserveDataGuard.exe
if not exist "%EXE_PATH%" if exist "%~dp0PreserveDataStudio.exe" set EXE_PATH=%~dp0PreserveDataStudio.exe
if not exist "%GUARD_PATH%" if exist "%~dp0PreserveDataGuard.exe" set GUARD_PATH=%~dp0PreserveDataGuard.exe

set HANDLER_PATH=%GUARD_PATH%
if not exist "%HANDLER_PATH%" set HANDLER_PATH=%EXE_PATH%

if not exist "%HANDLER_PATH%" (
    echo [ERROR] PreserveDataStudio / PreserveDataGuard not found.
    echo Please build or install Preserve Data Studio first.
    pause
    exit /b 1
)

set ICON_PATH=%EXE_PATH%
if not exist "%ICON_PATH%" set ICON_PATH=%HANDLER_PATH%

reg add "HKCU\Software\Classes\.pdi" /ve /d "PreserveData.BackupFile" /f >nul
reg add "HKCU\Software\Classes\.pdi" /v "Content Type" /d "application/x-preservedata-backup" /f >nul

reg add "HKCU\Software\Classes\PreserveData.BackupFile" /ve /d "Preserve Data Backup file" /f >nul
reg add "HKCU\Software\Classes\PreserveData.BackupFile" /v "FriendlyTypeName" /d "Preserve Data Backup file" /f >nul
reg add "HKCU\Software\Classes\PreserveData.BackupFile\DefaultIcon" /ve /d "\"%ICON_PATH%\",0" /f >nul

reg add "HKCU\Software\Classes\PreserveData.BackupFile\shell\open" /ve /d "Open in Preserve Data Studio" /f >nul
reg add "HKCU\Software\Classes\PreserveData.BackupFile\shell\open\command" /ve /d "\"%HANDLER_PATH%\" \"%%1\"" /f >nul

reg add "HKCU\Software\Classes\PreserveData.BackupFile\shell\verify" /ve /d "Verify Backup Integrity (Preserve Data)" /f >nul
reg add "HKCU\Software\Classes\PreserveData.BackupFile\shell\verify\command" /ve /d "\"%HANDLER_PATH%\" --verify \"%%1\"" /f >nul

echo.
echo [SUCCESS] .pdi files are now registered as "Preserve Data Backup file".
echo Double-clicking any .pdi file will automatically open Preserve Data Studio!
echo ========================================================
