@echo off
echo ========================================================
echo   Registering Preserve Data Backup File Association (.pdi)
echo ========================================================

set EXE_PATH=%~dp0bin\PreserveDataStudio.exe

if not exist "%EXE_PATH%" (
    echo [ERROR] PreserveDataStudio.exe not found at %EXE_PATH%
    echo Please build or install Preserve Data Studio first.
    pause
    exit /b 1
)

reg add "HKCU\Software\Classes\.pdi" /ve /d "PreserveData.BackupFile" /f >nul
reg add "HKCU\Software\Classes\.pdi" /v "Content Type" /d "application/x-preservedata-backup" /f >nul

reg add "HKCU\Software\Classes\PreserveData.BackupFile" /ve /d "Preserve Data Backup file" /f >nul
reg add "HKCU\Software\Classes\PreserveData.BackupFile" /v "FriendlyTypeName" /d "Preserve Data Backup file" /f >nul
reg add "HKCU\Software\Classes\PreserveData.BackupFile\DefaultIcon" /ve /d "\"%EXE_PATH%\",0" /f >nul

reg add "HKCU\Software\Classes\PreserveData.BackupFile\shell\open" /ve /d "Open in Preserve Data Studio" /f >nul
reg add "HKCU\Software\Classes\PreserveData.BackupFile\shell\open\command" /ve /d "\"%EXE_PATH%\" \"%%1\"" /f >nul

reg add "HKCU\Software\Classes\PreserveData.BackupFile\shell\verify" /ve /d "Verify Backup Integrity (Preserve Data)" /f >nul
reg add "HKCU\Software\Classes\PreserveData.BackupFile\shell\verify\command" /ve /d "\"%EXE_PATH%\" --verify \"%%1\"" /f >nul

echo.
echo [SUCCESS] .pdi files are now registered as "Preserve Data Backup file".
echo Double-clicking any .pdi file will automatically open Preserve Data Studio!
echo ========================================================
