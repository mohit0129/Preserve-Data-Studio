# macOS Platform Code

- `PlatformMac.hpp` — `~/Library/Application Support`, `_NSGetExecutablePath`, `pthread_threadid_np()`, `LaunchAgents` plist path.
- Shared POSIX implementations: `src/platform/posix/` (`SystemImageEnginePosix.inc`, `SystemToolsPosix.inc`, `EngineDaemonMainPosix.inc`).
- Flutter macOS runner: `flutter_ui/macos/`.
- Build & Release outputs: `build/macos/` and `dist/macos/` (`PreserveDataStudio-<ver>-macos.dmg`).
