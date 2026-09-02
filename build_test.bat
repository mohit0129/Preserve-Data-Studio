@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
cd /d "C:\Users\mohit\.gemini\antigravity-ide\scratch\Preserve-Data"

cl /nologo /std:c++20 /EHsc /O2 /MD /W3 /DWIN32_LEAN_AND_MEAN /D_CRT_SECURE_NO_WARNINGS ^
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
   src\engine\RangeCoder.cpp ^
   src\engine\LzmaEngine.cpp ^
   src\engine\FastCDC.cpp ^
   src\engine\DeltaEngine.cpp ^
   src\engine\FormatFilter.cpp ^
   third_party\miniz\miniz.c ^
   third_party\miniz\miniz_tdef.c ^
   third_party\miniz\miniz_tinfl.c ^
   third_party\miniz\miniz_zip.c ^
   /Ithird_party\json ^
   /Ithird_party\miniz ^
   /link bcrypt.lib shell32.lib user32.lib ole32.lib advapi32.lib /OUT:test_engine.exe

if %ERRORLEVEL% EQU 0 (
    echo Compilation successful! Running test_engine.exe...
    test_engine.exe
) else (
    echo Compilation failed with code %ERRORLEVEL%
)
