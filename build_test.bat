@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
cd /d "%~dp0"

if exist build\bat_obj rmdir /S /Q build\bat_obj
mkdir build\bat_obj

cl /nologo /MP /std:c++20 /EHsc /O2 /MD /W3 /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE ^
   /c /Fobuild\bat_obj\ ^
   tests\test_engine.cpp ^
   src\engine\CryptoHash.cpp ^
   src\engine\Compressor.cpp ^
   src\engine\Catalog.cpp ^
   src\engine\BackupEngine.cpp ^
   src\engine\RestoreEngine.cpp ^
   src\engine\HealthChecker.cpp ^
   src\engine\ActivityLog.cpp ^
   src\engine\TaskScheduler.cpp ^
   src\engine\ShellAssociation.cpp ^
   src\engine\SystemTools.cpp ^
   src\engine\SystemImageEngine.cpp ^
   src\engine\RangeCoder.cpp ^
   src\engine\LzmaEngine.cpp ^
   src\engine\FastCDC.cpp ^
   src\engine\DeltaEngine.cpp ^
   src\engine\FormatFilter.cpp ^
   /Ithird_party\json ^
   /Ithird_party\miniz ^
   /Isrc
if %ERRORLEVEL% NEQ 0 goto :fail

cl /nologo /MP /O2 /MD /W3 /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE ^
   /c /Fobuild\bat_obj\ ^
   third_party\miniz\miniz.c ^
   third_party\miniz\miniz_tdef.c ^
   third_party\miniz\miniz_tinfl.c ^
   third_party\miniz\miniz_zip.c ^
   /Ithird_party\miniz
if %ERRORLEVEL% NEQ 0 goto :fail

link /nologo /OUT:build\test_engine_bat.exe ^
   build\bat_obj\*.obj ^
   bcrypt.lib cabinet.lib shell32.lib user32.lib ole32.lib comctl32.lib advapi32.lib ws2_32.lib iphlpapi.lib

if %ERRORLEVEL% EQU 0 (
    echo Compilation successful! Running build\test_engine_bat.exe...
    build\test_engine_bat.exe
    exit /b %ERRORLEVEL%
)

:fail
echo Compilation failed with code %ERRORLEVEL%
exit /b %ERRORLEVEL%
