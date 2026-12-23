# Preserve Data Studio — Native C++ UI (`c+`)

Ultra-lightweight **pure C++20 + DirectX 11 + Dear ImGui** version of Preserve Data Studio.
- **No Flutter, no Dart VM, no ANGLE/Skia, no FFI/JSON bridge.**
- Calls the exact same C++20 core engine in `../src/engine/` directly (`SystemImageEngine`, `SystemTools`, `BackupEngine`, `RestoreEngine`, `HealthChecker`, `TaskScheduler`, `ActivityLog`, `ExtData`).
- Uses `MsgWaitForMultipleObjects` so idle CPU drops to **~0%** and idle memory stays around **~15–30 MB**.
- Shares `../app_info/ExtData.json`, `../app_info/HELP.md`, and `../app_info/TERMS_OF_USE.md`.

## Build
```bat
cd c+
build_cplus.bat
```
Output: `c+\bin\PreserveDataStudioCPlus.exe` (configured with `requireAdministrator` manifest).
