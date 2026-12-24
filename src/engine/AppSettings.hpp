#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>

#include "../../third_party/json/json.hpp"
#include "AtomicFile.hpp"

namespace PreserveData {

class AppSettings {
public:
    static AppSettings& Instance() {
        static AppSettings instance;
        return instance;
    }

    struct SettingsData {
        std::string defaultDestinationDirectory = "C:\\PreserveData_Backups";
        std::string defaultArchiveOpenDirectory = "";
        int themeId = 0; // 0 = Obsidian Dark, 1 = Modern Light, 2 = Midnight Cyber
        std::string languageCode = "en"; // en, hi, es, fr, de, ja, zh
        int defaultCompressionLevel = 2; // 0=Store, 1=Fast, 2=Standard (Recommended, Default), 3=Maximum, 4=Extreme LZMA2
        int threadPoolCores = 0; // 0 = Auto (Hardware concurrency)
        bool verifyChecksumsAfterRestore = true;
        bool enableSoundNotifications = true;
        bool autoRegisterShellAssociation = true;
        bool autoCheckUpdatesOnStartup = true;
        bool runEngineInBackground = true;
        int updateChannel = 0; // 0 = Enterprise Stable, 1 = Fast Ring Beta, 2 = Long-Term Support (LTS)
        std::string lastUpdateCheckIso = "";
    };

    static void ClampSettings(SettingsData& d) {
        d.themeId = (std::max)(0, (std::min)(2, d.themeId));
        d.defaultCompressionLevel = (std::max)(0, (std::min)(4, d.defaultCompressionLevel));
        d.threadPoolCores = (std::max)(0, (std::min)(256, d.threadPoolCores));
        d.updateChannel = (std::max)(0, (std::min)(2, d.updateChannel));
        if (d.languageCode.empty()) d.languageCode = "en";
    }

    void Load() {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::filesystem::path configDir = GetConfigDir();
        std::filesystem::path configPath = configDir / "settings.json";

        std::error_code ec;
        if (!std::filesystem::exists(configPath, ec)) {
            SaveInternal();
            return;
        }

        LoadFromPathLocked(configPath);
    }

    bool LoadFromFile(const std::filesystem::path& configPath) {
        std::lock_guard<std::mutex> lock(m_mutex);
        return LoadFromPathLocked(configPath);
    }

    bool SaveToFile(const std::filesystem::path& configPath) const {
        std::lock_guard<std::mutex> lock(m_mutex);
        return SaveToPathLocked(configPath);
    }

    void Save() {
        std::lock_guard<std::mutex> lock(m_mutex);
        ClampSettings(m_data);
        SaveInternal();
    }

    const SettingsData& Get() const {
        return m_data;
    }

    SettingsData& GetMutable() {
        return m_data;
    }

    void SetDestinationDirectory(const std::string& dir) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!dir.empty()) {
            m_data.defaultDestinationDirectory = dir;
            SaveInternal();
        }
    }

    void SetDefaultArchiveOpenDirectory(const std::string& dir) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_data.defaultArchiveOpenDirectory = dir;
        SaveInternal();
    }

    void SetTheme(int themeId) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_data.themeId = (std::max)(0, (std::min)(2, themeId));
        SaveInternal();
    }

    void SetLanguage(const std::string& langCode) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!langCode.empty()) {
            m_data.languageCode = langCode;
            SaveInternal();
        }
    }

    void ApplyRecommendedDefaults() {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::string lastCheck = m_data.lastUpdateCheckIso;
        m_data = SettingsData{};
        m_data.lastUpdateCheckIso = lastCheck;
        SaveInternal();
    }

    std::filesystem::path GetConfigDir() const {
        std::filesystem::path dir = "config";
        std::error_code ec;
        if (!std::filesystem::exists(dir, ec)) {
            std::filesystem::create_directories(dir, ec);
        }
        return dir;
    }

private:
    AppSettings() {
        Load();
    }

    bool LoadFromPathLocked(const std::filesystem::path& configPath) {
        std::ifstream file(configPath, std::ios::binary);
        if (!file.is_open()) return false;

        nlohmann::json j = nlohmann::json::parse(file, nullptr, false);
        if (!j.is_object()) return false;

        auto readStr = [&](const char* key, std::string& out) {
            auto it = j.find(key);
            if (it != j.end() && it->is_string()) out = it->get<std::string>();
        };
        auto readInt = [&](const char* key, int& out) {
            auto it = j.find(key);
            if (it != j.end() && it->is_number_integer()) out = it->get<int>();
        };
        auto readBool = [&](const char* key, bool& out) {
            auto it = j.find(key);
            if (it != j.end() && it->is_boolean()) out = it->get<bool>();
        };

        readStr("defaultDestinationDirectory", m_data.defaultDestinationDirectory);
        readStr("defaultArchiveOpenDirectory", m_data.defaultArchiveOpenDirectory);
        readInt("themeId", m_data.themeId);
        readStr("languageCode", m_data.languageCode);
        readInt("defaultCompressionLevel", m_data.defaultCompressionLevel);
        readInt("threadPoolCores", m_data.threadPoolCores);
        readBool("verifyChecksumsAfterRestore", m_data.verifyChecksumsAfterRestore);
        readBool("enableSoundNotifications", m_data.enableSoundNotifications);
        readBool("autoRegisterShellAssociation", m_data.autoRegisterShellAssociation);
        readBool("autoCheckUpdatesOnStartup", m_data.autoCheckUpdatesOnStartup);
        readBool("runEngineInBackground", m_data.runEngineInBackground);
        readInt("updateChannel", m_data.updateChannel);
        readStr("lastUpdateCheckIso", m_data.lastUpdateCheckIso);

        ClampSettings(m_data);
        return true;
    }

    bool SaveToPathLocked(const std::filesystem::path& configPath) const {
        nlohmann::json j;
        j["defaultDestinationDirectory"] = m_data.defaultDestinationDirectory;
        j["defaultArchiveOpenDirectory"] = m_data.defaultArchiveOpenDirectory;
        j["themeId"] = m_data.themeId;
        j["languageCode"] = m_data.languageCode;
        j["defaultCompressionLevel"] = m_data.defaultCompressionLevel;
        j["threadPoolCores"] = m_data.threadPoolCores;
        j["verifyChecksumsAfterRestore"] = m_data.verifyChecksumsAfterRestore;
        j["enableSoundNotifications"] = m_data.enableSoundNotifications;
        j["autoRegisterShellAssociation"] = m_data.autoRegisterShellAssociation;
        j["autoCheckUpdatesOnStartup"] = m_data.autoCheckUpdatesOnStartup;
        j["runEngineInBackground"] = m_data.runEngineInBackground;
        j["updateChannel"] = m_data.updateChannel;
        j["lastUpdateCheckIso"] = m_data.lastUpdateCheckIso;
        return WriteFileAtomic(configPath, j.dump(2) + "\n");
    }

    void SaveInternal() {
        ClampSettings(m_data);
        SaveToPathLocked(GetConfigDir() / "settings.json");
    }

    mutable std::mutex m_mutex;
    SettingsData m_data;
};

} // namespace PreserveData
