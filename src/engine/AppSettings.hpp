#pragma once

#include <string>
#include <filesystem>
#include <mutex>
#include <fstream>
#include <sstream>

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
        std::string languageCode = "en"; // en, es, fr, de, ja, zh, hi
        int defaultCompressionLevel = 4; // 0=Store, 1=Fast, 2=Standard, 3=Maximum, 4=Ultra-Max LZMA2 9e
        int threadPoolCores = 0; // 0 = Auto (Hardware concurrency)
        bool verifyChecksumsAfterRestore = true;
        bool enableSoundNotifications = true;
        bool autoRegisterShellAssociation = true;
        bool autoCheckUpdatesOnStartup = true;
        int updateChannel = 0; // 0 = Enterprise Stable, 1 = Fast Ring Beta, 2 = Long-Term Support (LTS)
        std::string lastUpdateCheckIso = "";
    };

    void Load() {
        std::lock_guard<std::mutex> lock(m_mutex);
        std::filesystem::path configDir = GetConfigDir();
        std::filesystem::path configPath = configDir / "settings.json";

        std::error_code ec;
        if (!std::filesystem::exists(configPath, ec)) {
            // Save defaults
            SaveInternal();
            return;
        }

        std::ifstream file(configPath);
        if (!file.is_open()) return;

        std::string line;
        while (std::getline(file, line)) {
            size_t colonPos = line.find(':');
            if (colonPos == std::string::npos) continue;

            std::string key = Trim(line.substr(0, colonPos));
            std::string val = Trim(line.substr(colonPos + 1));
            if (!val.empty() && val.back() == ',') val.pop_back();

            // Strip quotes if any
            if (key.size() >= 2 && key.front() == '"' && key.back() == '"') {
                key = key.substr(1, key.size() - 2);
            }
            if (val.size() >= 2 && val.front() == '"' && val.back() == '"') {
                val = val.substr(1, val.size() - 2);
            }

            if (key == "defaultDestinationDirectory") {
                m_data.defaultDestinationDirectory = UnescapeJson(val);
            } else if (key == "defaultArchiveOpenDirectory") {
                m_data.defaultArchiveOpenDirectory = UnescapeJson(val);
            } else if (key == "themeId") {
                m_data.themeId = std::atoi(val.c_str());
            } else if (key == "languageCode") {
                m_data.languageCode = val;
            } else if (key == "defaultCompressionLevel") {
                m_data.defaultCompressionLevel = std::atoi(val.c_str());
            } else if (key == "threadPoolCores") {
                m_data.threadPoolCores = std::atoi(val.c_str());
            } else if (key == "verifyChecksumsAfterRestore") {
                m_data.verifyChecksumsAfterRestore = (val == "true" || val == "1");
            } else if (key == "enableSoundNotifications") {
                m_data.enableSoundNotifications = (val == "true" || val == "1");
            } else if (key == "autoRegisterShellAssociation") {
                m_data.autoRegisterShellAssociation = (val == "true" || val == "1");
            } else if (key == "autoCheckUpdatesOnStartup") {
                m_data.autoCheckUpdatesOnStartup = (val == "true" || val == "1");
            } else if (key == "updateChannel") {
                m_data.updateChannel = std::atoi(val.c_str());
            } else if (key == "lastUpdateCheckIso") {
                m_data.lastUpdateCheckIso = val;
            }
        }
    }

    void Save() {
        std::lock_guard<std::mutex> lock(m_mutex);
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
        m_data.themeId = themeId;
        SaveInternal();
    }

    void SetLanguage(const std::string& langCode) {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_data.languageCode = langCode;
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

    void SaveInternal() {
        std::filesystem::path configDir = GetConfigDir();
        std::filesystem::path configPath = configDir / "settings.json";

        std::ofstream file(configPath);
        if (!file.is_open()) return;

        file << "{\n";
        file << "  \"defaultDestinationDirectory\": \"" << EscapeJson(m_data.defaultDestinationDirectory) << "\",\n";
        file << "  \"defaultArchiveOpenDirectory\": \"" << EscapeJson(m_data.defaultArchiveOpenDirectory) << "\",\n";
        file << "  \"themeId\": " << m_data.themeId << ",\n";
        file << "  \"languageCode\": \"" << m_data.languageCode << "\",\n";
        file << "  \"defaultCompressionLevel\": " << m_data.defaultCompressionLevel << ",\n";
        file << "  \"threadPoolCores\": " << m_data.threadPoolCores << ",\n";
        file << "  \"verifyChecksumsAfterRestore\": " << (m_data.verifyChecksumsAfterRestore ? "true" : "false") << ",\n";
        file << "  \"enableSoundNotifications\": " << (m_data.enableSoundNotifications ? "true" : "false") << ",\n";
        file << "  \"autoRegisterShellAssociation\": " << (m_data.autoRegisterShellAssociation ? "true" : "false") << ",\n";
        file << "  \"autoCheckUpdatesOnStartup\": " << (m_data.autoCheckUpdatesOnStartup ? "true" : "false") << ",\n";
        file << "  \"updateChannel\": " << m_data.updateChannel << ",\n";
        file << "  \"lastUpdateCheckIso\": \"" << m_data.lastUpdateCheckIso << "\"\n";
        file << "}\n";
    }

    static std::string Trim(const std::string& str) {
        size_t first = str.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return "";
        size_t last = str.find_last_not_of(" \t\r\n");
        return str.substr(first, last - first + 1);
    }

    static std::string EscapeJson(const std::string& str) {
        std::ostringstream ss;
        for (char c : str) {
            if (c == '\\') ss << "\\\\";
            else if (c == '"') ss << "\\\"";
            else ss << c;
        }
        return ss.str();
    }

    static std::string UnescapeJson(const std::string& str) {
        std::string out;
        for (size_t i = 0; i < str.size(); ++i) {
            if (str[i] == '\\' && i + 1 < str.size()) {
                if (str[i + 1] == '\\') { out += '\\'; i++; }
                else if (str[i + 1] == '"') { out += '"'; i++; }
                else if (str[i + 1] == 'n') { out += '\n'; i++; }
                else if (str[i + 1] == 'r') { out += '\r'; i++; }
                else if (str[i + 1] == 't') { out += '\t'; i++; }
                else { out += str[i]; }
            } else {
                out += str[i];
            }
        }
        return out;
    }

    mutable std::mutex m_mutex;
    SettingsData m_data;
};

} // namespace PreserveData
