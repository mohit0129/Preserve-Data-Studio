@echo off
setlocal enabledelayedexpansion
cd /d "%~dp0"

set CMAKE_EXE=cmake
where cmake >nul 2>nul
if %ERRORLEVEL% NEQ 0 (
    set "CMAKE_EXE=C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
)

echo ========================================================
echo   BUILDING PRESERVE DATA STUDIO - NATIVE C++ (c+)
echo ========================================================

"%CMAKE_EXE%" -S . -B build -A x64
if %ERRORLEVEL% NEQ 0 exit /b %ERRORLEVEL%

"%CMAKE_EXE%" --build build --config Release --parallel
if %ERRORLEVEL% NEQ 0 exit /b %ERRORLEVEL%

if not exist bin mkdir bin
copy /Y "build\Release\PreserveDataStudioCPlus.exe" "bin\PreserveDataStudioCPlus.exe" >nul
copy /Y "build\Release\ExtData.json" "bin\ExtData.json" >nul
if exist "bin\app_info" rmdir /S /Q "bin\app_info"
xcopy /E /I /Y "build\Release\app_info" "bin\app_info" >nul

echo.
echo [SUCCESS] Built c+\bin\PreserveDataStudioCPlus.exe
