#include <flutter/dart_project.h>
#include <flutter/flutter_view_controller.h>
#include <windows.h>

#include "flutter_window.h"
#include "utils.h"

int APIENTRY wWinMain(_In_ HINSTANCE instance, _In_opt_ HINSTANCE prev,
                      _In_ wchar_t *command_line, _In_ int show_command) {
  if (!::AttachConsole(ATTACH_PARENT_PROCESS) && ::IsDebuggerPresent()) {
    CreateAndAttachConsole();
  }

  ::CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

  flutter::DartProject project(L"data");

  std::vector<std::string> command_line_arguments =
      GetCommandLineArguments();

  project.set_dart_entrypoint_arguments(std::move(command_line_arguments));

  // Center window on primary monitor work area in logical pixels
  RECT work_area{};
  ::SystemParametersInfoW(SPI_GETWORKAREA, 0, &work_area, 0);
  HMONITOR monitor = ::MonitorFromWindow(::GetDesktopWindow(), MONITOR_DEFAULTTOPRIMARY);
  UINT dpi = FlutterDesktopGetDpiForMonitor(monitor);
  double scale = (dpi > 0) ? (dpi / 96.0) : 1.0;

  int logical_screen_w = static_cast<int>((work_area.right - work_area.left) / scale);
  int logical_screen_h = static_cast<int>((work_area.bottom - work_area.top) / scale);
  int win_w = (logical_screen_w >= 1480) ? 1420 : static_cast<int>(logical_screen_w * 0.94);
  int win_h = (logical_screen_h >= 960) ? 900 : static_cast<int>(logical_screen_h * 0.92);
  if (win_w < 1080) win_w = (logical_screen_w > 1080) ? 1080 : logical_screen_w;
  if (win_h < 700) win_h = (logical_screen_h > 700) ? 700 : logical_screen_h;

  int logical_left = static_cast<int>(work_area.left / scale) + (logical_screen_w - win_w) / 2;
  int logical_top = static_cast<int>(work_area.top / scale) + (logical_screen_h - win_h) / 2;
  if (logical_left < 0) logical_left = 0;
  if (logical_top < 0) logical_top = 0;

  FlutterWindow window(project);
  Win32Window::Point origin(static_cast<unsigned int>(logical_left),
                            static_cast<unsigned int>(logical_top));
  Win32Window::Size size(static_cast<unsigned int>(win_w),
                         static_cast<unsigned int>(win_h));
  if (!window.Create(L"Preserve Data Studio - Data Backup & Recovery", origin, size)) {
    return EXIT_FAILURE;
  }
  window.SetQuitOnClose(true);

  ::MSG msg;
  while (::GetMessage(&msg, nullptr, 0, 0)) {
    ::TranslateMessage(&msg);
    ::DispatchMessage(&msg);
  }

  ::CoUninitialize();
  return EXIT_SUCCESS;
}
