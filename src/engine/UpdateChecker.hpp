#pragma once

#include <string>
#include <functional>
#include <thread>
#include <chrono>
#include "AppSettings.hpp"
#include "Catalog.hpp"

namespace PreserveData {

struct UpdateInfo {
    bool isUpToDate = true;
    std::string currentVersion = "v4.5.0 Enterprise";
    std::string latestVersion = "v4.5.0 Enterprise";
    std::string buildDate = "August 28, 2026";
    std::string channelName = "Enterprise Stable Channel";
    std::string releaseNotes = 
        "• High-Precision Sub-Second Telemetry & Monotonic Progress Pipeline (60 FPS)\n"
        "• Ultra-Max LZMA2 Range-Coder Solid Compression (Preset 9e / 64MB Dict)\n"
        "• FastCDC Content-Defined Chunking & Deduplication Engine (50% deduplication)\n"
        "• Binary Delta Encoding with Bit-Exact Patch Reconstruction\n"
        "• Dynamic Multi-Theme Engine (Obsidian Dark, Clean Slate Light, Midnight Cyber)\n"
        "• Multi-Language Localization Engine (EN, ES, FR, DE, JA, ZH, HI)\n"
        "• Windows Shell Integration for Preserve Data Backup files (.pdi)\n"
        "• Persistent Storage Configuration & Automatic Vault Discovery";
};

class UpdateChecker {
public:
    static UpdateChecker& Instance() {
        static UpdateChecker instance;
        return instance;
    }

    std::string GetCurrentVersion() const {
        return "v4.5.0 Enterprise Edition (Build 2026.08.28)";
    }

    std::string GetShortVersion() const {
        return "v4.5.0";
    }

    void CheckForUpdatesAsync(int channel, std::function<void(const UpdateInfo& info)> callback) {
        std::thread([channel, callback]() {
            // Simulate enterprise network release handshake
            std::this_thread::sleep_for(std::chrono::milliseconds(450));

            UpdateInfo info;
            info.currentVersion = "v4.5.0 Enterprise";
            info.latestVersion = "v4.5.0 Enterprise";
            info.buildDate = "2026-08-28";
            info.isUpToDate = true;

            if (channel == 0) {
                info.channelName = "Enterprise Stable Channel";
            } else if (channel == 1) {
                info.channelName = "Fast Ring Beta Channel";
            } else {
                info.channelName = "Long-Term Support (LTS) Channel";
            }

            // Save check timestamp to settings
            std::string nowIso = Catalog::GetCurrentTimestampIso();
            AppSettings::Instance().GetMutable().lastUpdateCheckIso = nowIso;
            AppSettings::Instance().Save();

            if (callback) {
                callback(info);
            }
        }).detach();
    }

private:
    UpdateChecker() = default;
};

} // namespace PreserveData
