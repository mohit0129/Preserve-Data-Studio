# Windows Platform Code

- `PlatformWin.hpp` — Win32 paths, UTF-8/UTF-16 conversion, PID/TID, UAC elevation check, `SecureZeroMemory`, Named Pipe IPC path.
- Related Windows-specific targets:
  - `src/installer/InstallerMain.cpp` — Standalone native Setup Wizard & uninstaller (`PreserveDataStudio-<ver>-Setup.exe`)
  - `src/guard/PreserveDataGuard.cpp` — Standalone `.pdi` shell handler & GitHub downloader guard
  - `flutter_ui/windows/` — Flutter Windows runner
- Build & Release outputs: `build/windows/` and `dist/windows/`
