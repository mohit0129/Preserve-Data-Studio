#include "TaskScheduler.hpp"
#include "AtomicFile.hpp"
#include "../../third_party/json/json.hpp"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <shlobj.h>
#include <windows.h>
#include <wincrypt.h>

#pragma comment(lib, "crypt32.lib")

using json = nlohmann::json;

namespace PreserveData {

namespace {

constexpr const char* kDpapiPrefix = "dpapi:";

std::string BytesToBase64(const BYTE* data, DWORD len) {
    if (!data || len == 0) return {};
    DWORD outLen = 0;
    if (!CryptBinaryToStringA(data, len, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, nullptr, &outLen)) {
        return {};
    }
    std::string out(outLen, '\0');
    if (!CryptBinaryToStringA(data, len, CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF, &out[0], &outLen)) {
        return {};
    }
    while (!out.empty() && out.back() == '\0') out.pop_back();
    return out;
}

bool Base64ToBytes(const std::string& b64, std::vector<BYTE>& out) {
    if (b64.empty()) {
        out.clear();
        return true;
    }
    DWORD outLen = 0;
    if (!CryptStringToBinaryA(b64.c_str(), static_cast<DWORD>(b64.size()),
                              CRYPT_STRING_BASE64, nullptr, &outLen, nullptr, nullptr)) {
        return false;
    }
    out.resize(outLen);
    return CryptStringToBinaryA(b64.c_str(), static_cast<DWORD>(b64.size()),
                                CRYPT_STRING_BASE64, out.data(), &outLen, nullptr, nullptr) != FALSE;
}

std::filesystem::path GetAppDataDirectory() {
    wchar_t path[MAX_PATH];
    if (SUCCEEDED(SHGetFolderPathW(NULL, CSIDL_APPDATA, NULL, 0, path))) {
        std::filesystem::path p = path;
        p = p / "PreserveDataStudio";
        std::error_code ec;
        std::filesystem::create_directories(p, ec);
        return p;
    }
    std::filesystem::path fallback = "PreserveData_data";
    std::error_code ec;
    std::filesystem::create_directories(fallback, ec);
    return fallback;
}

} // namespace

std::string TaskScheduler::ProtectSecret(const std::string& plain) {
    if (plain.empty()) return {};
    if (plain.rfind(kDpapiPrefix, 0) == 0) return plain;

    DATA_BLOB inBlob{};
    inBlob.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()));
    inBlob.cbData = static_cast<DWORD>(plain.size());

    DATA_BLOB outBlob{};
    if (!CryptProtectData(&inBlob, L"PreserveDataStudioProfileSecret",
                          nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
        return plain;
    }
    std::string encoded = BytesToBase64(outBlob.pbData, outBlob.cbData);
    LocalFree(outBlob.pbData);
    if (encoded.empty()) return plain;
    return std::string(kDpapiPrefix) + encoded;
}

std::string TaskScheduler::UnprotectSecret(const std::string& stored) {
    if (stored.empty()) return {};
    if (stored.rfind(kDpapiPrefix, 0) != 0) {
        // Legacy plaintext entry — returned transparently and re-encrypted on next Save().
        return stored;
    }
    std::vector<BYTE> cipher;
    if (!Base64ToBytes(stored.substr(std::strlen(kDpapiPrefix)), cipher) || cipher.empty()) {
        return {};
    }
    DATA_BLOB inBlob{};
    inBlob.pbData = cipher.data();
    inBlob.cbData = static_cast<DWORD>(cipher.size());

    DATA_BLOB outBlob{};
    if (!CryptUnprotectData(&inBlob, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
        return {};
    }
    std::string plain(reinterpret_cast<const char*>(outBlob.pbData), outBlob.cbData);
    SecureZeroMemory(outBlob.pbData, outBlob.cbData);
    LocalFree(outBlob.pbData);
    return plain;
}

TaskScheduler::TaskScheduler() = default;

TaskScheduler::~TaskScheduler() {
    Shutdown();
}

void TaskScheduler::Initialize(BackupEngine* backupEngine) {
    // Prevent overwriting a joinable std::thread (which would invoke std::terminate).
    if (m_schedulerThread.joinable()) {
        Shutdown();
    }
    m_backupEngine = backupEngine;
    m_storagePath = PathToUtf8(GetAppDataDirectory() / "profiles.json");
    Load();

    m_running = true;
    m_schedulerThread = std::thread(&TaskScheduler::SchedulerLoop, this);
}

void TaskScheduler::Shutdown() {
    {
        std::lock_guard<std::mutex> lock(m_cvMutex);
        m_running = false;
    }
    m_cv.notify_all();
    if (m_schedulerThread.joinable()) {
        m_schedulerThread.join();
    }
}

void TaskScheduler::AddOrUpdateProfile(const BackupProfile& profile) {
    std::lock_guard<std::mutex> lock(m_mutex);
    bool found = false;
    for (auto& p : m_profiles) {
        if (p.id == profile.id) {
            p = profile;
            found = true;
            break;
        }
    }
    if (!found) {
        m_profiles.push_back(profile);
    }
    SaveLocked();
}

void TaskScheduler::DeleteProfile(const std::string& profileId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_profiles.erase(
        std::remove_if(m_profiles.begin(), m_profiles.end(), [&](const BackupProfile& p) { return p.id == profileId; }),
        m_profiles.end()
    );
    SaveLocked();
}

std::vector<BackupProfile> TaskScheduler::GetProfiles() {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_profiles;
}

bool TaskScheduler::GetProfile(const std::string& profileId, BackupProfile& outProfile) {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (const auto& p : m_profiles) {
        if (p.id == profileId) {
            outProfile = p;
            return true;
        }
    }
    return false;
}

bool TaskScheduler::RunProfile(const std::string& profileId, std::function<void(bool, const std::string&)> onComplete) {
    if (!m_backupEngine || m_backupEngine->IsBusy()) {
        return false;
    }

    BackupProfile prof;
    if (!GetProfile(profileId, prof)) {
        return false;
    }
    if (prof.sourcePaths.empty() || prof.destinationDirectory.empty()) {
        return false;
    }

    BackupConfig cfg;
    cfg.profileName = prof.name;
    for (const auto& sp : prof.sourcePaths) {
        cfg.sourcePaths.push_back(Utf8ToPath(sp));
    }
    cfg.destinationDirectory = Utf8ToPath(prof.destinationDirectory);
    cfg.backupType = prof.backupType;
    cfg.compressionLevel = prof.compressionLevel;
    cfg.excludePatterns = prof.excludePatterns;
    cfg.enableEncryption = prof.enableEncryption;
    cfg.encryptionPassword = prof.encryptionPassword;

    // Locate matching parent backup (latest Full for Differential; latest snapshot for Incremental)
    if (prof.backupType != BackupType::Full) {
        cfg.parentBackupArchivePath = Catalog::FindParentBackupArchive(
            cfg.destinationDirectory,
            cfg.profileName,
            cfg.backupType,
            cfg.encryptionPassword
        );
    }

    auto wrappedComplete = [this, profileId, onComplete](bool success, const std::string& msg) {
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (auto& p : m_profiles) {
                if (p.id == profileId) {
                    p.lastRunEpoch = std::chrono::duration_cast<std::chrono::seconds>(
                        std::chrono::system_clock::now().time_since_epoch()).count();
                    p.lastRunStatus = success ? "Success: " + msg : "Failed: " + msg;
                    break;
                }
            }
            SaveLocked();
        }
        if (onComplete) onComplete(success, msg);
    };

    return m_backupEngine->StartBackup(cfg, wrappedComplete);
}

void TaskScheduler::SchedulerLoop() {
    while (true) {
        {
            std::unique_lock<std::mutex> lk(m_cvMutex);
            m_cv.wait_for(lk, std::chrono::seconds(10), [this]() { return !m_running.load(); });
            if (!m_running.load()) break;
        }

        if (!m_backupEngine || m_backupEngine->IsBusy()) {
            continue;
        }

        int64_t now = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        std::string targetProfileId;

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            for (const auto& prof : m_profiles) {
                if (prof.scheduleEnabled && prof.scheduleIntervalMinutes > 0 &&
                    !prof.sourcePaths.empty() && !prof.destinationDirectory.empty()) {
                    int64_t intervalSeconds = static_cast<int64_t>((std::max)(1, prof.scheduleIntervalMinutes)) * 60LL;
                    if (now - prof.lastRunEpoch >= intervalSeconds) {
                        targetProfileId = prof.id;
                        break;
                    }
                }
            }
        }

        if (!targetProfileId.empty()) {
            RunProfile(targetProfileId);
        }
    }
}

void TaskScheduler::SaveLocked() {
    if (m_storagePath.empty()) return;
    try {
        json j = json::array();
        for (const auto& p : m_profiles) {
            json pj;
            pj["id"] = p.id;
            pj["name"] = p.name;
            pj["sourcePaths"] = p.sourcePaths;
            pj["destinationDirectory"] = p.destinationDirectory;
            pj["backupType"] = BackupTypeToString(p.backupType);
            pj["compressionLevel"] = static_cast<int>(p.compressionLevel);
            pj["excludePatterns"] = p.excludePatterns;
            pj["enableEncryption"] = p.enableEncryption;
            pj["encryptionPassword"] = p.encryptionPassword.empty() ? "" : ProtectSecret(p.encryptionPassword);
            pj["scheduleEnabled"] = p.scheduleEnabled;
            pj["scheduleIntervalMinutes"] = (std::max)(1, p.scheduleIntervalMinutes);
            pj["lastRunEpoch"] = p.lastRunEpoch;
            pj["lastRunStatus"] = p.lastRunStatus;
            j.push_back(std::move(pj));
        }
        WriteFileAtomic(Utf8ToPath(m_storagePath), j.dump(2));
    } catch (...) {}
}

void TaskScheduler::Save() {
    std::lock_guard<std::mutex> lock(m_mutex);
    SaveLocked();
}

void TaskScheduler::Load() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_storagePath.empty()) {
        m_storagePath = PathToUtf8(GetAppDataDirectory() / "profiles.json");
    }
    const auto path = Utf8ToPath(m_storagePath);
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return;
    bool needsMigrationSave = false;
    try {
        std::ifstream in(path, std::ios::binary);
        if (!in.is_open()) return;
        json j = json::parse(in, nullptr, false);
        if (!j.is_array()) return;
        m_profiles.clear();
        for (const auto& pj : j) {
            if (!pj.is_object()) continue;
            BackupProfile p;
            p.id = pj.value("id", "");
            p.name = pj.value("name", "Backup Task");
            p.sourcePaths = pj.value("sourcePaths", std::vector<std::string>{});
            p.destinationDirectory = pj.value("destinationDirectory", "");
            p.backupType = StringToBackupType(pj.value("backupType", "Full"));
            int rawLvl = pj.value("compressionLevel", 6);
            p.compressionLevel = static_cast<CompressionLevel>(rawLvl);
            p.excludePatterns = pj.value("excludePatterns", std::vector<std::string>{});
            p.enableEncryption = pj.value("enableEncryption", false);
            std::string rawPass = pj.value("encryptionPassword", "");
            if (!rawPass.empty() && rawPass.rfind(kDpapiPrefix, 0) != 0) {
                needsMigrationSave = true;
            }
            p.encryptionPassword = UnprotectSecret(rawPass);
            p.scheduleEnabled = pj.value("scheduleEnabled", false);
            p.scheduleIntervalMinutes = (std::max)(1, pj.value("scheduleIntervalMinutes", 60));
            p.lastRunEpoch = pj.value("lastRunEpoch", 0LL);
            p.lastRunStatus = pj.value("lastRunStatus", "Never executed");
            m_profiles.push_back(std::move(p));
        }
        if (needsMigrationSave) {
            SaveLocked();
        }
    } catch (...) {}
}

} // namespace PreserveData
