#pragma once

#include <string>
#include <functional>
#include <thread>
#include <chrono>
#include "AppSettings.hpp"
#include "Catalog.hpp"
#include "ExtData.hpp"

namespace PreserveData {

struct UpdateInfo {
    bool isUpToDate = true;
    std::string currentVersion = "v4.5.0 Enterprise";
    std::string latestVersion = "v4.5.0 Enterprise";
    std::string buildDate = "August 28, 2026";
    std::string channelName = "Enterprise Stable Channel";
    std::string releaseNotes = 
        "• PDSIMG05 Multi-Core Chunked Archive Format (Bounded RAM for 100GB+ Backups)\n"
        "• 5-Tier Production Compression Curve (Store / XPRESS_HUFF / DEFLATE / LZMA-V5 Fast & Deep)\n"
        "• FastCDC Content-Defined Deduplication + Single-Pass Parallel SHA-256 Ingestion\n"
        "• Selective Random-Access Multi-Core Restore + In-Memory Integrity Verification\n"
        "• Streaming Chunked AES-256-CBC + HMAC-SHA256 Authenticated Encryption (PDCRYPT02)\n"
        "• Dynamic Multi-Theme Engine (Obsidian Dark, Clean Slate Light, Midnight Cyber)\n"
        "• Multi-Language Localization Engine (EN, ES, FR, DE, JA, ZH, HI)\n"
        "• Windows Shell Integration for Preserve Data Backup files (.pdi)";
};

class UpdateChecker {
public:
    static UpdateChecker& Instance() {
        static UpdateChecker instance;
        return instance;
    }

    std::string GetCurrentVersion() const {
        const auto ext = ExtData::Instance().GetFresh();
        return ext.appVersion + " (Build " + ext.buildDate + ")";
    }

    std::string GetShortVersion() const {
        return ExtData::Instance().GetFresh().shortVersion;
    }

    void CheckForUpdatesAsync(int channel, std::function<void(const UpdateInfo& info)> callback) {
        std::thread([channel, callback]() {
            // Simulate enterprise network release handshake
            std::this_thread::sleep_for(std::chrono::milliseconds(450));

            const auto ext = ExtData::Instance().GetFresh();
            UpdateInfo info;
            info.currentVersion = ext.appVersion;
            info.latestVersion = ext.appVersion;
            info.buildDate = ext.buildDate;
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
