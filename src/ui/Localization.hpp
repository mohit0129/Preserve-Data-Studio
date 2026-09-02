#pragma once

#include <string>
#include <map>
#include <vector>

namespace PreserveData {

struct LanguageOption {
    std::string code;
    std::string displayName;
    std::string flagEmoji;
};

class Localization {
public:
    static Localization& Instance() {
        static Localization instance;
        return instance;
    }

    static const std::vector<LanguageOption>& GetSupportedLanguages() {
        static const std::vector<LanguageOption> languages = {
            {"en", "English", "EN"},
            {"es", "Español", "ES"},
            {"fr", "Français", "FR"},
            {"de", "Deutsch", "DE"},
            {"ja", "日本語", "JA"},
            {"zh", "简体中文", "ZH"},
            {"hi", "हिन्दी", "HI"}
        };
        return languages;
    }

    void SetLanguage(const std::string& code) {
        m_currentLang = code;
    }

    const std::string& GetCurrentLanguage() const {
        return m_currentLang;
    }

    const char* Translate(const std::string& key) const {
        auto langIt = m_dictionaries.find(m_currentLang);
        if (langIt != m_dictionaries.end()) {
            auto textIt = langIt->second.find(key);
            if (textIt != langIt->second.end()) {
                return textIt->second.c_str();
            }
        }
        // Fallback to English
        auto enIt = m_dictionaries.find("en");
        if (enIt != m_dictionaries.end()) {
            auto textIt = enIt->second.find(key);
            if (textIt != enIt->second.end()) {
                return textIt->second.c_str();
            }
        }
        return key.c_str();
    }

    static const char* Tr(const std::string& key) {
        return Instance().Translate(key);
    }

private:
    Localization() {
        InitDictionaries();
    }

    void InitDictionaries();

    std::string m_currentLang = "en";
    std::map<std::string, std::map<std::string, std::string>> m_dictionaries;
};

} // namespace PreserveData
