#include "flutter_window.h"

#include <dwmapi.h>

#include <optional>

#include "flutter/generated_plugin_registrant.h"

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

FlutterWindow::FlutterWindow(const flutter::DartProject& project)
    : project_(project) {}

FlutterWindow::~FlutterWindow() {}

bool FlutterWindow::OnCreate() {
  if (!Win32Window::OnCreate()) {
    return false;
  }

  RECT frame = GetClientArea();

  flutter_controller_ = std::make_unique<flutter::FlutterViewController>(
      frame.right - frame.left, frame.bottom - frame.top, project_);
  if (!flutter_controller_->engine() || !flutter_controller_->view()) {
    return false;
  }
  RegisterPlugins(flutter_controller_->engine());
  SetupWindowChannel();
  SetChildContent(flutter_controller_->view()->GetNativeWindow());

  flutter_controller_->engine()->SetNextFrameCallback([&]() {
    this->Show();
    HWND hwnd = this->GetHandle();
    if (hwnd) {
      // Bring window cleanly above every other opened app on startup without locking topmost.
      ::ShowWindow(hwnd, SW_SHOW);
      ::SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
      ::SetForegroundWindow(hwnd);
      ::BringWindowToTop(hwnd);
      ::SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE);
    }
  });

  flutter_controller_->ForceRedraw();

  return true;
}

void FlutterWindow::SetupWindowChannel() {
  window_channel_ =
      std::make_unique<flutter::MethodChannel<flutter::EncodableValue>>(
          flutter_controller_->engine()->messenger(), "preserve_data/window",
          &flutter::StandardMethodCodec::GetInstance());

  window_channel_->SetMethodCallHandler(
      [this](const flutter::MethodCall<flutter::EncodableValue>& call,
             std::unique_ptr<flutter::MethodResult<flutter::EncodableValue>>
                 result) {
        HWND hwnd = GetHandle();
        const std::string& method = call.method_name();

        if (method == "getHwnd") {
          result->Success(
              flutter::EncodableValue(reinterpret_cast<int64_t>(hwnd)));
        } else if (method == "startDrag") {
          if (hwnd) {
            ::ReleaseCapture();
            ::SendMessageW(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);
          }
          result->Success();
        } else if (method == "minimize") {
          if (hwnd) {
            ::ShowWindow(hwnd, SW_MINIMIZE);
          }
          result->Success();
        } else if (method == "toggleMaximize") {
          bool zoomed = false;
          if (hwnd) {
            if (::IsZoomed(hwnd)) {
              ::ShowWindow(hwnd, SW_RESTORE);
              zoomed = false;
            } else {
              ::ShowWindow(hwnd, SW_MAXIMIZE);
              zoomed = true;
            }
          }
          result->Success(flutter::EncodableValue(zoomed));
        } else if (method == "isMaximized") {
          bool zoomed = hwnd ? (::IsZoomed(hwnd) != 0) : false;
          result->Success(flutter::EncodableValue(zoomed));
        } else if (method == "close") {
          if (hwnd) {
            ::PostMessageW(hwnd, WM_CLOSE, 0, 0);
          }
          result->Success();
        } else if (method == "setThemeDark") {
          if (hwnd && call.arguments()) {
            if (const auto* is_dark = std::get_if<bool>(call.arguments())) {
              BOOL dark_mode = (*is_dark) ? TRUE : FALSE;
              ::DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE,
                                      &dark_mode, sizeof(dark_mode));
            }
          }
          result->Success();
        } else {
          result->NotImplemented();
        }
      });
}

void FlutterWindow::OnDestroy() {
  window_channel_.reset();
  if (flutter_controller_) {
    flutter_controller_ = nullptr;
  }

  Win32Window::OnDestroy();
}

LRESULT
FlutterWindow::MessageHandler(HWND hwnd, UINT const message,
                              WPARAM const wparam,
                              LPARAM const lparam) noexcept {
  if (flutter_controller_) {
    std::optional<LRESULT> result =
        flutter_controller_->HandleTopLevelWindowProc(hwnd, message, wparam,
                                                      lparam);
    if (result) {
      return *result;
    }
  }

  switch (message) {
    case WM_FONTCHANGE:
      if (flutter_controller_) {
        flutter_controller_->engine()->ReloadSystemFonts();
      }
      break;
    case WM_DEVICECHANGE:
      if (window_channel_) {
        window_channel_->InvokeMethod("onStorageChanged", nullptr);
      }
      break;
  }

  return Win32Window::MessageHandler(hwnd, message, wparam, lparam);
}
