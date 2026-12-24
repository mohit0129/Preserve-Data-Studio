#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "SystemTools.hpp"

#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <winioctl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <bcrypt.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>

#include "../../third_party/json/json.hpp"
#include "ActivityLog.hpp"
#include "AppSettings.hpp"
#include "Catalog.hpp"
#include "Compressor.hpp"
#include "CryptoHash.hpp"
#include "ExtData.hpp"
#include "TaskScheduler.hpp"

#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

using json = nlohmann::json;

namespace PreserveData {

namespace {

std::mutex g_toolLogMutex;
std::mutex g_mountJsonMutex;
std::once_flag g_wsaOnce;

void EnsureWsaInit() {
    std::call_once(g_wsaOnce, []() {
        WSADATA wsa{};
        WSAStartup(MAKEWORD(2, 2), &wsa);
    });
}

std::filesystem::path ResolveWritableSubdir(const char* subName) {
    std::error_code ec;
    std::filesystem::path localRel(subName);
    std::filesystem::create_directories(localRel, ec);
    if (!ec && std::filesystem::exists(localRel, ec)) {
        std::filesystem::path probe = localRel / ".pds_write_probe";
        HANDLE h = CreateFileW(probe.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                               FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
            return localRel;
        }
    }
    wchar_t localAppData[MAX_PATH] = {0};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH) > 0) {
        std::filesystem::path fb = std::filesystem::path(localAppData) / L"PreserveDataStudio" / ExtData::Utf8ToWide(subName);
        std::filesystem::create_directories(fb, ec);
        return fb;
    }
    std::filesystem::path tmp = std::filesystem::temp_directory_path(ec) / ("PreserveDataStudio_" + std::string(subName));
    std::filesystem::create_directories(tmp, ec);
    return tmp;
}

std::filesystem::path GetMountsDbPath() {
    return ResolveWritableSubdir("config") / "mounted_images.json";
}

std::filesystem::path GetLogsDir() {
    return ResolveWritableSubdir("logs");
}

std::wstring Base64EncodeUtf16Le(const std::wstring& script) {
    static const wchar_t* kB64 = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<uint8_t> bytes;
    bytes.reserve(script.size() * 2);
    for (wchar_t wc : script) {
        bytes.push_back(static_cast<uint8_t>(wc & 0xFF));
        bytes.push_back(static_cast<uint8_t>((wc >> 8) & 0xFF));
    }
    std::wstring out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        uint32_t b0 = bytes[i];
        uint32_t b1 = (i + 1 < bytes.size()) ? bytes[i + 1] : 0;
        uint32_t b2 = (i + 2 < bytes.size()) ? bytes[i + 2] : 0;
        uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kB64[(triple >> 18) & 0x3F]);
        out.push_back(kB64[(triple >> 12) & 0x3F]);
        out.push_back((i + 1 < bytes.size()) ? kB64[(triple >> 6) & 0x3F] : L'=');
        out.push_back((i + 2 < bytes.size()) ? kB64[triple & 0x3F] : L'=');
    }
    return out;
}

std::vector<uint8_t> Base64DecodeBytes(const std::string& b64) {
    static int T[256];
    static bool init = false;
    if (!init) {
        std::fill(std::begin(T), std::end(T), -1);
        const char* kChars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) T[static_cast<unsigned char>(kChars[i])] = i;
        init = true;
    }
    std::vector<uint8_t> out;
    int val = 0, valb = -8;
    for (unsigned char c : b64) {
        if (std::isspace(c)) continue;
        if (c == '=') break;
        int d = T[c];
        if (d == -1) break;
        val = (val << 6) + d;
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<uint8_t>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return out;
}

std::filesystem::path GetMountsStagingRoot() {
    wchar_t localAppData[MAX_PATH] = {0};
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH) > 0) {
        return std::filesystem::path(localAppData) / L"PreserveDataStudio" / L"Mounts";
    }
    return std::filesystem::temp_directory_path() / "PreserveDataStudio_Mounts";
}

std::string NormalizeDriveLetterColon(const std::string& raw) {
    for (char c : raw) {
        if (std::isalpha(static_cast<unsigned char>(c))) {
            return std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(c)))) + ":";
        }
    }
    return "";
}

std::string SafeUpper(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

std::string TrimStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string QuotePwshSingle(const std::string& s) {
    std::string out = "'";
    for (char c : s) {
        if (c == '\'') out += "''";
        else out += c;
    }
    out += "'";
    return out;
}

std::string QuoteWinArg(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c != '"') out += c;
    }
    out += "\"";
    return out;
}

bool IsProtectedSystemDriveRoot(const std::string& driveColon) {
    wchar_t winDir[MAX_PATH] = {0};
    GetWindowsDirectoryW(winDir, MAX_PATH);
    if (wcslen(winDir) >= 2 && winDir[1] == L':') {
        char sysCh = static_cast<char>(std::toupper(static_cast<unsigned char>(winDir[0])));
        if (!driveColon.empty() &&
            static_cast<char>(std::toupper(static_cast<unsigned char>(driveColon[0]))) == sysCh) {
            return true;
        }
    }
    return false;
}

bool FillRandomBytes(uint8_t* dst, size_t len) {
    if (!dst || len == 0) return true;
    return BCRYPT_SUCCESS(BCryptGenRandom(NULL, dst, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
}

std::string RandomTokenHex(size_t bytesLen) {
    std::vector<uint8_t> buf(bytesLen, 0);
    FillRandomBytes(buf.data(), buf.size());
    static const char* kHex = "0123456789abcdef";
    std::string out;
    out.reserve(bytesLen * 2);
    for (uint8_t b : buf) {
        out.push_back(kHex[(b >> 4) & 0xF]);
        out.push_back(kHex[b & 0xF]);
    }
    return out;
}

ServiceHealthItem QueryWinService(const char* name, const char* displayFallback) {
    ServiceHealthItem item;
    item.serviceName = name;
    item.displayName = displayFallback;
    item.state = "Unavailable";
    item.startType = "Unknown";

    std::wstring wName = ExtData::Utf8ToWide(name);
    SC_HANDLE scm = OpenSCManagerW(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm) return item;

    SC_HANDLE svc = OpenServiceW(scm, wName.c_str(), SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG);
    if (!svc) {
        svc = OpenServiceW(scm, wName.c_str(), SERVICE_QUERY_STATUS);
    }
    if (svc) {
        SERVICE_STATUS_PROCESS ssp{};
        DWORD bytesNeeded = 0;
        if (QueryServiceStatusEx(svc, SC_STATUS_PROCESS_INFO, reinterpret_cast<LPBYTE>(&ssp), sizeof(ssp), &bytesNeeded)) {
            switch (ssp.dwCurrentState) {
                case SERVICE_RUNNING: item.state = "Running"; item.running = true; break;
                case SERVICE_STOPPED: item.state = "Stopped"; break;
                case SERVICE_START_PENDING: item.state = "Start Pending"; break;
                case SERVICE_STOP_PENDING: item.state = "Stop Pending"; break;
                case SERVICE_PAUSED: item.state = "Paused"; break;
                default: item.state = "Other"; break;
            }
        }
        std::vector<uint8_t> cfgBuf(4096, 0);
        if (QueryServiceConfigW(svc, reinterpret_cast<LPQUERY_SERVICE_CONFIGW>(cfgBuf.data()), static_cast<DWORD>(cfgBuf.size()), &bytesNeeded)) {
            auto* cfg = reinterpret_cast<LPQUERY_SERVICE_CONFIGW>(cfgBuf.data());
            if (cfg->lpDisplayName) item.displayName = ExtData::WideToUtf8(cfg->lpDisplayName);
            switch (cfg->dwStartType) {
                case SERVICE_AUTO_START: item.startType = "Automatic"; break;
                case SERVICE_DEMAND_START: item.startType = "Manual"; break;
                case SERVICE_DISABLED: item.startType = "Disabled"; break;
                default: item.startType = "System/Boot"; break;
            }
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return item;
}

std::vector<MountedImageInfo> LoadMountsJsonInternal() {
    std::lock_guard<std::mutex> lock(g_mountJsonMutex);
    std::vector<MountedImageInfo> out;
    std::ifstream ifs(GetMountsDbPath());
    if (!ifs.is_open()) return out;
    try {
        json arr = json::parse(ifs);
        if (!arr.is_array()) return out;
        for (const auto& j : arr) {
            MountedImageInfo m;
            m.id = j.value("id", "");
            m.driveLetter = NormalizeDriveLetterColon(j.value("driveLetter", ""));
            m.archivePath = j.value("archivePath", "");
            m.backingDir = j.value("backingDir", "");
            m.mountedAtIso = j.value("mountedAtIso", "");
            m.fileCount = j.value("fileCount", 0ULL);
            m.totalBytes = j.value("totalBytes", 0ULL);
            if (!m.driveLetter.empty()) {
                wchar_t target[MAX_PATH * 2] = {0};
                std::wstring wDrv = ExtData::Utf8ToWide(m.driveLetter);
                m.isActiveInOs = (QueryDosDeviceW(wDrv.c_str(), target, MAX_PATH * 2) > 0);
                out.push_back(std::move(m));
            }
        }
    } catch (...) {
    }
    return out;
}

void SaveMountsJsonInternal(const std::vector<MountedImageInfo>& list) {
    std::lock_guard<std::mutex> lock(g_mountJsonMutex);
    json arr = json::array();
    for (const auto& m : list) {
        json j;
        j["id"] = m.id;
        j["driveLetter"] = m.driveLetter;
        j["archivePath"] = m.archivePath;
        j["backingDir"] = m.backingDir;
        j["mountedAtIso"] = m.mountedAtIso;
        j["fileCount"] = m.fileCount;
        j["totalBytes"] = m.totalBytes;
        arr.push_back(j);
    }
    std::ofstream ofs(GetMountsDbPath(), std::ios::trunc);
    if (ofs.is_open()) {
        ofs << arr.dump(2);
    }
}

void ParseBcdEnumOutput(const std::string& raw, std::vector<BootEntryInfo>& entries) {
    entries.clear();
    std::istringstream iss(raw);
    std::string line;
    BootEntryInfo current;
    bool inEntry = false;

    auto flushEntry = [&]() {
        if (inEntry && (!current.identifier.empty() || !current.description.empty())) {
            std::string descLow = SafeUpper(current.description);
            if (descLow.find("PRESERVE") != std::string::npos || descLow.find("RECOVERY") != std::string::npos) {
                current.isPreserveRecovery = (descLow.find("PRESERVE") != std::string::npos);
            }
            current.isCurrent = (_stricmp(current.identifier.c_str(), "{current}") == 0);
            entries.push_back(current);
        }
        current = BootEntryInfo{};
        inEntry = false;
    };

    while (std::getline(iss, line)) {
        std::string t = TrimStr(line);
        if (t.empty()) continue;
        if (t.rfind("----", 0) == 0) {
            flushEntry();
            inEntry = true;
            continue;
        }
        if (!inEntry) continue;
        size_t sp = t.find_first_of(" \t");
        if (sp == std::string::npos) continue;
        std::string key = SafeUpper(t.substr(0, sp));
        std::string val = TrimStr(t.substr(sp + 1));
        if (key == "IDENTIFIER") current.identifier = val;
        else if (key == "DESCRIPTION") current.description = val;
        else if (key == "DEVICE") current.device = val;
        else if (key == "PATH") current.path = val;
    }
    flushEntry();
}

// Pure-C++ ISO-9660 writer helpers
void WriteU16Both(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[3] = static_cast<uint8_t>(v & 0xFF);
}

void WriteU32Both(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
    p[4] = static_cast<uint8_t>((v >> 24) & 0xFF);
    p[5] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[6] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[7] = static_cast<uint8_t>(v & 0xFF);
}

void WriteU16LE(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

void WriteU16BE(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[1] = static_cast<uint8_t>(v & 0xFF);
}

void WriteU32LE(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}

void WriteU32BE(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>((v >> 24) & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[3] = static_cast<uint8_t>(v & 0xFF);
}

void FillIsoDate7(uint8_t* p) {
    std::time_t now = std::time(nullptr);
    std::tm tmVal{};
    localtime_s(&tmVal, &now);
    p[0] = static_cast<uint8_t>(tmVal.tm_year);
    p[1] = static_cast<uint8_t>(tmVal.tm_mon + 1);
    p[2] = static_cast<uint8_t>(tmVal.tm_mday);
    p[3] = static_cast<uint8_t>(tmVal.tm_hour);
    p[4] = static_cast<uint8_t>(tmVal.tm_min);
    p[5] = static_cast<uint8_t>(tmVal.tm_sec);
    p[6] = 0;
}

std::string MakeIsoIdent(const std::string& raw, bool isDir, std::set<std::string>& used) {
    std::string cleaned;
    cleaned.reserve(raw.size());
    for (unsigned char c : raw) {
        if (std::isalnum(c)) cleaned.push_back(static_cast<char>(std::toupper(c)));
        else if (c == '_' || c == '.' || c == '-') cleaned.push_back(c == '-' ? '_' : static_cast<char>(c));
        else cleaned.push_back('_');
    }
    if (cleaned.empty()) cleaned = isDir ? "DIR" : "FILE";
    if (isDir) {
        if (cleaned.size() > 24) cleaned.resize(24);
        std::string cand = cleaned;
        int n = 1;
        while (used.count(cand)) {
            cand = cleaned.substr(0, 18) + "_" + std::to_string(n++);
        }
        used.insert(cand);
        return cand;
    }

    size_t dot = cleaned.rfind('.');
    std::string stem = (dot == std::string::npos) ? cleaned : cleaned.substr(0, dot);
    std::string ext = (dot == std::string::npos) ? "" : cleaned.substr(dot);
    if (ext.size() > 8) ext.resize(8);
    if (stem.empty()) stem = "FILE";
    if (stem.size() + ext.size() > 28) stem.resize(28 - ext.size());
    std::string cand = stem + ext;
    int n = 1;
    while (used.count(cand)) {
        std::string sfx = "_" + std::to_string(n++);
        size_t maxStem = (28 > ext.size() + sfx.size()) ? (28 - ext.size() - sfx.size()) : 1;
        cand = stem.substr(0, maxStem) + sfx + ext;
    }
    used.insert(cand);
    return cand + ";1";
}

std::string MakeJolietIdentBytes(const std::string& rawUtf8, bool isDir, std::set<std::wstring>& used) {
    std::wstring w = ExtData::Utf8ToWide(rawUtf8);
    if (w.empty()) w = isDir ? L"Dir" : L"File";
    for (wchar_t& wc : w) {
        if (wc < 32 || wc == L'\\' || wc == L'/' || wc == L':' || wc == L'*' ||
            wc == L'?' || wc == L'"' || wc == L'<' || wc == L'>' || wc == L'|') {
            wc = L'_';
        }
    }
    std::wstring cand;
    if (isDir) {
        if (w.size() > 62) w.resize(62);
        cand = w;
        int n = 1;
        while (used.count(cand)) {
            std::wstring sfx = L"_" + std::to_wstring(n++);
            size_t maxLen = (62 > sfx.size()) ? (62 - sfx.size()) : 1;
            cand = w.substr(0, maxLen) + sfx;
        }
        used.insert(cand);
    } else {
        size_t dot = w.rfind(L'.');
        std::wstring stem = (dot == std::wstring::npos) ? w : w.substr(0, dot);
        std::wstring ext = (dot == std::wstring::npos) ? L"" : w.substr(dot);
        if (ext.size() > 16) ext.resize(16);
        if (stem.empty()) stem = L"File";
        if (stem.size() + ext.size() > 62) stem.resize(62 - ext.size());
        cand = stem + ext;
        int n = 1;
        while (used.count(cand)) {
            std::wstring sfx = L"_" + std::to_wstring(n++);
            size_t maxStem = (62 > ext.size() + sfx.size()) ? (62 - ext.size() - sfx.size()) : 1;
            cand = stem.substr(0, maxStem) + sfx + ext;
        }
        used.insert(cand);
        cand += L";1";
    }
    std::string be;
    be.reserve(cand.size() * 2);
    for (wchar_t wc : cand) {
        be.push_back(static_cast<char>((wc >> 8) & 0xFF));
        be.push_back(static_cast<char>(wc & 0xFF));
    }
    return be;
}

void FillJolietPaddedField(uint8_t* dst, size_t byteLen, const std::string& asciiOrUtf8) {
    std::wstring w = ExtData::Utf8ToWide(asciiOrUtf8);
    size_t maxChars = byteLen / 2;
    for (size_t i = 0; i < maxChars; ++i) {
        wchar_t wc = (i < w.size()) ? w[i] : L' ';
        dst[i * 2] = static_cast<uint8_t>((wc >> 8) & 0xFF);
        dst[i * 2 + 1] = static_cast<uint8_t>(wc & 0xFF);
    }
}

uint8_t AppendIsoRecord(
    std::vector<uint8_t>& dirBytes,
    const std::string& ident,
    uint32_t extentLba,
    uint32_t dataLen,
    bool isDir
) {
    uint8_t idLen = static_cast<uint8_t>(ident.size());
    uint8_t recLen = static_cast<uint8_t>(33 + idLen + ((idLen % 2 == 0) ? 1 : 0));
    size_t curInSector = dirBytes.size() % 2048;
    if (curInSector + recLen > 2048) {
        dirBytes.resize(dirBytes.size() + (2048 - curInSector), 0);
    }
    size_t off = dirBytes.size();
    dirBytes.resize(off + recLen, 0);
    uint8_t* r = dirBytes.data() + off;
    r[0] = recLen;
    r[1] = 0;
    WriteU32Both(r + 2, extentLba);
    WriteU32Both(r + 10, dataLen);
    FillIsoDate7(r + 18);
    r[25] = isDir ? 0x02 : 0x00;
    r[26] = 0;
    r[27] = 0;
    WriteU16Both(r + 28, 1);
    r[32] = idLen;
    std::memcpy(r + 33, ident.data(), idLen);
    return recLen;
}

bool SanitizeTftpSubpath(const std::filesystem::path& root, const std::string& reqPath, std::filesystem::path& outResolved) {
    if (reqPath.empty()) return false;
    std::string norm;
    norm.reserve(reqPath.size());
    for (char c : reqPath) {
        if (c == ':' || static_cast<unsigned char>(c) < 32) return false;
        norm.push_back(c == '/' ? '\\' : c);
    }
    while (!norm.empty() && norm.front() == '\\') norm.erase(norm.begin());
    if (norm.empty() || norm.find("..") != std::string::npos) return false;

    std::error_code ec;
    std::filesystem::path canonRoot = std::filesystem::weakly_canonical(root, ec);
    std::filesystem::path cand = std::filesystem::weakly_canonical(canonRoot / Utf8ToPath(norm), ec);
    if (ec) return false;

    std::wstring rW = canonRoot.wstring();
    std::wstring cW = cand.wstring();
    if (cW.size() < rW.size() || _wcsnicmp(cW.c_str(), rW.c_str(), rW.size()) != 0) {
        return false;
    }
    if (cW.size() > rW.size() && !rW.empty() && rW.back() != L'\\' && cW[rW.size()] != L'\\') {
        return false;
    }
    if (!std::filesystem::exists(cand, ec) || !std::filesystem::is_regular_file(cand, ec)) {
        return false;
    }
    outResolved = cand;
    return true;
}

} // namespace

SystemTools& SystemTools::Instance() {
    static SystemTools inst;
    return inst;
}

SystemTools::~SystemTools() {
    StopPxeServer();
    m_asyncProgress.cancelRequested = true;
    if (m_wipeThread.joinable()) {
        m_wipeThread.join();
    }
}

bool SystemTools::IsProcessElevated() {
    HANDLE token = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elev{};
    DWORD sz = sizeof(elev);
    bool ok = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &sz) && elev.TokenIsElevated != 0;
    CloseHandle(token);
    return ok;
}

std::string SystemTools::GetToolLogsDirectory() {
    std::error_code ec;
    std::filesystem::path d = std::filesystem::weakly_canonical(GetLogsDir(), ec);
    return PathToUtf8(d.empty() ? GetLogsDir() : d);
}

void SystemTools::AppendToolLog(const std::string& category, const std::string& message) {
    std::lock_guard<std::mutex> lock(g_toolLogMutex);
    std::filesystem::path logFile = GetLogsDir() / "system_tools.log";
    std::ofstream ofs(logFile, std::ios::app);
    if (!ofs.is_open()) return;
    ofs << "[" << Catalog::GetCurrentTimestampIso() << "] [" << category << "] " << message << "\n";
}

std::string ReadTailLines(const std::filesystem::path& p, size_t maxLines) {
    std::ifstream ifs(p);
    if (!ifs.is_open()) return "";
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(ifs, line)) {
        lines.push_back(std::move(line));
        if (lines.size() > maxLines * 2) {
            lines.erase(lines.begin(), lines.begin() + static_cast<ptrdiff_t>(maxLines));
        }
    }
    size_t start = lines.size() > maxLines ? (lines.size() - maxLines) : 0;
    std::ostringstream oss;
    for (size_t i = start; i < lines.size(); ++i) {
        oss << lines[i] << "\n";
    }
    return oss.str();
}

std::string SystemTools::ReadToolLogText(size_t maxLines) {
    std::lock_guard<std::mutex> lock(g_toolLogMutex);
    return ReadTailLines(GetLogsDir() / "system_tools.log", maxLines);
}

std::string SystemTools::ReadDiagnosticsLogText(size_t maxLines) {
    std::string txt = ReadTailLines(GetLogsDir() / "diagnostics.log", maxLines);
    if (txt.empty()) txt = ReadTailLines("logs/diagnostics.log", maxLines);
    return txt;
}

bool SystemTools::ClearToolLogs() {
    std::lock_guard<std::mutex> lock(g_toolLogMutex);
    std::ofstream ofs(GetLogsDir() / "system_tools.log", std::ios::trunc);
    return ofs.is_open();
}

bool SystemTools::ExportCombinedLogs(const std::filesystem::path& destPath) {
    try {
        std::ofstream out(destPath, std::ios::trunc);
        if (!out.is_open()) return false;
        out << "=== PRESERVE DATA STUDIO - COMBINED LOG EXPORT (" << Catalog::GetCurrentTimestampIso() << ") ===\n\n";

        out << "--- SYSTEM TOOLS CONSOLE LOG ---\n";
        std::string tLog = ReadToolLogText(2000);
        out << (tLog.empty() ? "(No entries)\n" : tLog) << "\n";

        out << "--- DIAGNOSTICS & FEEDBACK LOG ---\n";
        std::string dLog = ReadDiagnosticsLogText(2000);
        out << (dLog.empty() ? "(No entries)\n" : dLog) << "\n";

        out << "--- OPERATIONS AUDIT LOG ---\n";
        auto events = ActivityLog::GetEvents();
        if (events.empty()) {
            out << "(No events)\n";
        } else {
            for (const auto& ev : events) {
                out << "[" << ev.timestampIso << "] " << ev.operationType << " | " << ev.profileName
                    << " | " << (ev.isSuccess ? "SUCCESS" : "FAILED") << " | Files: " << ev.totalFiles
                    << " | Size: " << ev.originalBytes << " -> " << ev.compressedBytes
                    << " | " << ev.details << "\n";
            }
        }
        return true;
    } catch (...) {
        return false;
    }
}

ToolActionResult SystemTools::RunCommandScript(const std::wstring& commandLine, bool requireAdmin, uint32_t timeoutMs) {
    ToolActionResult res;
    bool elevatedNow = IsProcessElevated();

    if (requireAdmin && !elevatedNow) {
        std::string id = RandomTokenHex(6);
        std::filesystem::path tmpDir = std::filesystem::temp_directory_path();
        std::filesystem::path ps1Path = tmpDir / ("pds_elev_" + id + ".ps1");
        std::filesystem::path outPath = tmpDir / ("pds_out_" + id + ".txt");
        std::filesystem::path rcPath = tmpDir / ("pds_rc_" + id + ".txt");

        {
            std::ofstream ofs(ps1Path, std::ios::binary);
            std::string utf8Cmd = ExtData::WideToUtf8(commandLine);
            ofs << "$ErrorActionPreference = 'Continue'\n";
            ofs << "$outFile = " << QuotePwshSingle(PathToUtf8(outPath)) << "\n";
            ofs << "$rcFile = " << QuotePwshSingle(PathToUtf8(rcPath)) << "\n";
            ofs << "$global:LASTEXITCODE = 0\n";
            ofs << "$output = (& { " << utf8Cmd << " } *>&1 | Out-String)\n";
            ofs << "$code = if ($null -ne $LASTEXITCODE) { [int]$LASTEXITCODE } else { 0 }\n";
            ofs << "[System.IO.File]::WriteAllText($outFile, $output, [System.Text.UTF8Encoding]::new($false))\n";
            ofs << "[System.IO.File]::WriteAllText($rcFile, $code.ToString())\n";
        }

        std::wstring params = L"-NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \"" + ps1Path.wstring() + L"\"";
        SHELLEXECUTEINFOW sei{};
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.lpVerb = L"runas";
        sei.lpFile = L"powershell.exe";
        sei.lpParameters = params.c_str();
        sei.nShow = SW_HIDE;

        if (!ShellExecuteExW(&sei)) {
            DWORD err = GetLastError();
            std::error_code ec;
            std::filesystem::remove(ps1Path, ec);
            res.exitCode = static_cast<int>(err);
            res.summary = (err == ERROR_CANCELLED)
                ? "Administrator permission (UAC) was cancelled by user."
                : "Failed to launch elevated command.";
            res.consoleOutput = res.summary;
            return res;
        }

        res.usedElevation = true;
        if (sei.hProcess) {
            DWORD wr = WaitForSingleObject(sei.hProcess, timeoutMs);
            CloseHandle(sei.hProcess);
            if (wr == WAIT_TIMEOUT) {
                std::error_code ec;
                std::filesystem::remove(ps1Path, ec);
                std::filesystem::remove(outPath, ec);
                std::filesystem::remove(rcPath, ec);
                res.exitCode = -1;
                res.summary = "Elevated operation timed out.";
                res.consoleOutput = res.summary;
                return res;
            }
        }

        std::ifstream outIfs(outPath, std::ios::binary);
        if (outIfs.is_open()) {
            res.consoleOutput.assign((std::istreambuf_iterator<char>(outIfs)), std::istreambuf_iterator<char>());
        }
        std::ifstream rcIfs(rcPath);
        if (rcIfs.is_open()) {
            rcIfs >> res.exitCode;
        } else {
            res.exitCode = -1;
        }

        std::error_code ec;
        std::filesystem::remove(ps1Path, ec);
        std::filesystem::remove(outPath, ec);
        std::filesystem::remove(rcPath, ec);

        res.success = (res.exitCode == 0);
        res.summary = res.success ? "Elevated operation completed successfully." : "Elevated command returned non-zero status.";
        return res;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hRead = NULL, hWrite = NULL;
    if (!CreatePipe(&hRead, &hWrite, &sa, 0)) {
        res.summary = "Failed to create process output pipe.";
        return res;
    }
    SetHandleInformation(hRead, HANDLE_FLAG_INHERIT, 0);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = hWrite;
    si.hStdError = hWrite;
    PROCESS_INFORMATION pi{};

    std::wstring cmdCopy = L"powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -EncodedCommand " + Base64EncodeUtf16Le(commandLine);
    BOOL ok = CreateProcessW(NULL, cmdCopy.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    CloseHandle(hWrite);

    if (!ok) {
        CloseHandle(hRead);
        res.summary = "CreateProcessW failed.";
        return res;
    }

    DWORD deadline = GetTickCount() + timeoutMs;
    std::string captured;
    char buf[4096];
    DWORD readBytes = 0;
    while (ReadFile(hRead, buf, sizeof(buf), &readBytes, NULL) && readBytes > 0) {
        captured.append(buf, readBytes);
        if (GetTickCount() > deadline) {
            TerminateProcess(pi.hProcess, 1);
            break;
        }
    }
    WaitForSingleObject(pi.hProcess, 5000);
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CloseHandle(hRead);

    res.exitCode = static_cast<int>(exitCode);
    res.consoleOutput = std::move(captured);
    res.success = (res.exitCode == 0);
    res.summary = res.success ? "Command completed successfully." : "Command exited with errors.";
    return res;
}

bool SystemTools::BuildIso9660Image(
    const std::filesystem::path& sourceDir,
    const std::filesystem::path& outIsoPath,
    const std::string& volumeLabel,
    std::string& outError
) {
    std::error_code ec;
    if (!std::filesystem::exists(sourceDir, ec) || !std::filesystem::is_directory(sourceDir, ec)) {
        outError = "Source directory does not exist.";
        return false;
    }

    struct IsoFile {
        std::filesystem::path diskPath;
        std::string isoIdent;
        std::string jolietIdentBytes;
        uint32_t size = 0;
        uint32_t startLba = 0;
    };
    struct IsoDir {
        std::string nameIdent;
        std::string jolietNameBytes;
        uint16_t selfIndex = 1;
        uint16_t parentIndex = 1;
        uint32_t startLba = 0;
        uint32_t jolietStartLba = 0;
        std::vector<uint16_t> childDirs;
        std::vector<IsoFile> files;
        std::vector<uint8_t> rawRecords;
        std::vector<uint8_t> jolietRawRecords;
    };

    std::vector<IsoDir> dirs(1);
    dirs[0].selfIndex = 1;
    dirs[0].parentIndex = 1;
    dirs[0].nameIdent = "\x00";
    dirs[0].jolietNameBytes = "\x00";

    std::function<bool(uint16_t, const std::filesystem::path&)> collectDir =
        [&](uint16_t dirIdx, const std::filesystem::path& diskDir) -> bool {
            std::set<std::string> usedNames;
            std::set<std::wstring> usedJoliet;
            std::vector<std::filesystem::path> subDirs;
            std::vector<std::filesystem::path> subFiles;
            for (const auto& entry : std::filesystem::directory_iterator(diskDir, ec)) {
                if (ec) {
                    outError = "Failed reading directory entries.";
                    return false;
                }
                if (entry.is_directory(ec)) subDirs.push_back(entry.path());
                else if (entry.is_regular_file(ec)) subFiles.push_back(entry.path());
            }
            std::sort(subDirs.begin(), subDirs.end());
            std::sort(subFiles.begin(), subFiles.end());

            for (const auto& fp : subFiles) {
                uint64_t fz = std::filesystem::file_size(fp, ec);
                if (fz > 0xFFFFFFFFULL) {
                    outError = "File exceeds 4GB ISO-9660 extent limit.";
                    return false;
                }
                std::string u8 = PathToUtf8(fp.filename());
                IsoFile f;
                f.diskPath = fp;
                f.isoIdent = MakeIsoIdent(u8, false, usedNames);
                f.jolietIdentBytes = MakeJolietIdentBytes(u8, false, usedJoliet);
                f.size = static_cast<uint32_t>(fz);
                dirs[dirIdx].files.push_back(std::move(f));
            }
            for (const auto& dp : subDirs) {
                if (dirs.size() >= 65530) {
                    outError = "Too many directories for ISO-9660 path table.";
                    return false;
                }
                std::string u8 = PathToUtf8(dp.filename());
                IsoDir sub;
                sub.selfIndex = static_cast<uint16_t>(dirs.size() + 1);
                sub.parentIndex = dirs[dirIdx].selfIndex;
                sub.nameIdent = MakeIsoIdent(u8, true, usedNames);
                sub.jolietNameBytes = MakeJolietIdentBytes(u8, true, usedJoliet);
                uint16_t childVecIdx = static_cast<uint16_t>(dirs.size());
                dirs.push_back(std::move(sub));
                dirs[dirIdx].childDirs.push_back(childVecIdx);
            }
            for (size_t i = 0; i < subDirs.size(); ++i) {
                uint16_t childIdx = dirs[dirIdx].childDirs[i];
                if (!collectDir(childIdx, subDirs[i])) return false;
            }
            return true;
        };

    if (!collectDir(0, sourceDir)) return false;

    // Two-pass directory sizing for both ISO-9660 and Joliet UCS-2 trees
    std::vector<uint32_t> dirSizes(dirs.size(), 2048);
    std::vector<uint32_t> jolietDirSizes(dirs.size(), 2048);
    for (size_t di = 0; di < dirs.size(); ++di) {
        auto& d = dirs[di];
        d.rawRecords.clear();
        AppendIsoRecord(d.rawRecords, std::string(1, '\x00'), 0, 2048, true);
        AppendIsoRecord(d.rawRecords, std::string(1, '\x01'), 0, 2048, true);
        for (uint16_t cIdx : d.childDirs) {
            AppendIsoRecord(d.rawRecords, dirs[cIdx].nameIdent, 0, 2048, true);
        }
        for (const auto& f : d.files) {
            AppendIsoRecord(d.rawRecords, f.isoIdent, 0, f.size, false);
        }
        size_t padded = ((d.rawRecords.size() + 2047) / 2048) * 2048;
        if (padded == 0) padded = 2048;
        dirSizes[di] = static_cast<uint32_t>(padded);
        d.rawRecords.resize(padded, 0);

        d.jolietRawRecords.clear();
        AppendIsoRecord(d.jolietRawRecords, std::string(1, '\x00'), 0, 2048, true);
        AppendIsoRecord(d.jolietRawRecords, std::string(1, '\x01'), 0, 2048, true);
        for (uint16_t cIdx : d.childDirs) {
            AppendIsoRecord(d.jolietRawRecords, dirs[cIdx].jolietNameBytes, 0, 2048, true);
        }
        for (const auto& f : d.files) {
            AppendIsoRecord(d.jolietRawRecords, f.jolietIdentBytes, 0, f.size, false);
        }
        size_t jPadded = ((d.jolietRawRecords.size() + 2047) / 2048) * 2048;
        if (jPadded == 0) jPadded = 2048;
        jolietDirSizes[di] = static_cast<uint32_t>(jPadded);
        d.jolietRawRecords.resize(jPadded, 0);
    }

    // Build Path Tables L & M for ISO-9660 and Joliet
    std::vector<uint8_t> pathTableL;
    std::vector<uint8_t> pathTableM;
    std::vector<uint8_t> jPathTableL;
    std::vector<uint8_t> jPathTableM;
    auto buildPathTables = [&]() {
        pathTableL.clear();
        pathTableM.clear();
        jPathTableL.clear();
        jPathTableM.clear();
        for (const auto& d : dirs) {
            uint8_t nameLen = static_cast<uint8_t>(d.nameIdent.size());
            size_t recLen = 8 + nameLen + (nameLen % 2);
            size_t off = pathTableL.size();
            pathTableL.resize(off + recLen, 0);
            pathTableM.resize(off + recLen, 0);

            pathTableL[off + 0] = nameLen;
            pathTableL[off + 1] = 0;
            WriteU32LE(pathTableL.data() + off + 2, d.startLba);
            WriteU16LE(pathTableL.data() + off + 6, d.parentIndex);
            std::memcpy(pathTableL.data() + off + 8, d.nameIdent.data(), nameLen);

            pathTableM[off + 0] = nameLen;
            pathTableM[off + 1] = 0;
            WriteU32BE(pathTableM.data() + off + 2, d.startLba);
            WriteU16BE(pathTableM.data() + off + 6, d.parentIndex);
            std::memcpy(pathTableM.data() + off + 8, d.nameIdent.data(), nameLen);

            uint8_t jNameLen = static_cast<uint8_t>(d.jolietNameBytes.size());
            size_t jRecLen = 8 + jNameLen + (jNameLen % 2);
            size_t jOff = jPathTableL.size();
            jPathTableL.resize(jOff + jRecLen, 0);
            jPathTableM.resize(jOff + jRecLen, 0);

            jPathTableL[jOff + 0] = jNameLen;
            jPathTableL[jOff + 1] = 0;
            WriteU32LE(jPathTableL.data() + jOff + 2, d.jolietStartLba);
            WriteU16LE(jPathTableL.data() + jOff + 6, d.parentIndex);
            std::memcpy(jPathTableL.data() + jOff + 8, d.jolietNameBytes.data(), jNameLen);

            jPathTableM[jOff + 0] = jNameLen;
            jPathTableM[jOff + 1] = 0;
            WriteU32BE(jPathTableM.data() + jOff + 2, d.jolietStartLba);
            WriteU16BE(jPathTableM.data() + jOff + 6, d.parentIndex);
            std::memcpy(jPathTableM.data() + jOff + 8, d.jolietNameBytes.data(), jNameLen);
        }
    };
    buildPathTables();

    uint32_t ptSectors = static_cast<uint32_t>((pathTableL.size() + 2047) / 2048);
    if (ptSectors == 0) ptSectors = 1;
    uint32_t jPtSectors = static_cast<uint32_t>((jPathTableL.size() + 2047) / 2048);
    if (jPtSectors == 0) jPtSectors = 1;

    // LBA 16 = PVD, LBA 17 = Joliet SVD, LBA 18 = Volume Terminator, LBA 19+ = tables/dirs/data
    uint32_t ptLLba = 19;
    uint32_t ptMLba = ptLLba + ptSectors;
    uint32_t jPtLLba = ptMLba + ptSectors;
    uint32_t jPtMLba = jPtLLba + jPtSectors;
    uint32_t curLba = jPtMLba + jPtSectors;

    for (auto& d : dirs) {
        d.startLba = curLba;
        curLba += static_cast<uint32_t>(d.rawRecords.size() / 2048);
    }
    for (auto& d : dirs) {
        d.jolietStartLba = curLba;
        curLba += static_cast<uint32_t>(d.jolietRawRecords.size() / 2048);
    }
    for (auto& d : dirs) {
        for (auto& f : d.files) {
            f.startLba = curLba;
            curLba += (f.size == 0) ? 0 : ((f.size + 2047) / 2048);
        }
    }
    uint32_t totalVolumeSectors = curLba;

    // Pass 2: finalize directory records and path tables with true LBAs & exact sizes
    buildPathTables();
    for (size_t di = 0; di < dirs.size(); ++di) {
        auto& d = dirs[di];
        d.rawRecords.clear();
        AppendIsoRecord(d.rawRecords, std::string(1, '\x00'), d.startLba, dirSizes[di], true);
        AppendIsoRecord(d.rawRecords, std::string(1, '\x01'), dirs[d.parentIndex - 1].startLba, dirSizes[d.parentIndex - 1], true);
        for (uint16_t cIdx : d.childDirs) {
            AppendIsoRecord(d.rawRecords, dirs[cIdx].nameIdent, dirs[cIdx].startLba, dirSizes[cIdx], true);
        }
        for (const auto& f : d.files) {
            AppendIsoRecord(d.rawRecords, f.isoIdent, f.startLba, f.size, false);
        }
        d.rawRecords.resize(dirSizes[di], 0);

        d.jolietRawRecords.clear();
        AppendIsoRecord(d.jolietRawRecords, std::string(1, '\x00'), d.jolietStartLba, jolietDirSizes[di], true);
        AppendIsoRecord(d.jolietRawRecords, std::string(1, '\x01'), dirs[d.parentIndex - 1].jolietStartLba, jolietDirSizes[d.parentIndex - 1], true);
        for (uint16_t cIdx : d.childDirs) {
            AppendIsoRecord(d.jolietRawRecords, dirs[cIdx].jolietNameBytes, dirs[cIdx].jolietStartLba, jolietDirSizes[cIdx], true);
        }
        for (const auto& f : d.files) {
            AppendIsoRecord(d.jolietRawRecords, f.jolietIdentBytes, f.startLba, f.size, false);
        }
        d.jolietRawRecords.resize(jolietDirSizes[di], 0);
    }

    if (outIsoPath.has_parent_path()) {
        std::filesystem::create_directories(outIsoPath.parent_path(), ec);
    }
    std::ofstream iso(outIsoPath, std::ios::binary | std::ios::trunc);
    if (!iso.is_open()) {
        outError = "Unable to open output ISO file for writing.";
        return false;
    }

    std::vector<uint8_t> zeros(32768, 0);
    iso.write(reinterpret_cast<const char*>(zeros.data()), 32768); // LBA 0..15

    // LBA 16: Primary Volume Descriptor
    std::vector<uint8_t> pvd(2048, 0);
    pvd[0] = 1;
    std::memcpy(pvd.data() + 1, "CD001", 5);
    pvd[6] = 1;
    std::memset(pvd.data() + 8, ' ', 32);
    std::memcpy(pvd.data() + 8, "WINDOWS", 7);
    std::memset(pvd.data() + 40, ' ', 32);
    std::string cleanLabel = SafeUpper(volumeLabel.empty() ? "PRESERVE_RESCUE" : volumeLabel);
    if (cleanLabel.size() > 32) cleanLabel.resize(32);
    std::memcpy(pvd.data() + 40, cleanLabel.data(), cleanLabel.size());
    WriteU32Both(pvd.data() + 80, totalVolumeSectors);
    WriteU16Both(pvd.data() + 120, 1);
    WriteU16Both(pvd.data() + 124, 1);
    WriteU16Both(pvd.data() + 128, 2048);
    WriteU32Both(pvd.data() + 132, static_cast<uint32_t>(pathTableL.size()));
    WriteU32LE(pvd.data() + 140, ptLLba);
    WriteU32BE(pvd.data() + 148, ptMLba);
    // Root directory entry inside PVD at offset 156 (34 bytes)
    pvd[156] = 34;
    WriteU32Both(pvd.data() + 156 + 2, dirs[0].startLba);
    WriteU32Both(pvd.data() + 156 + 10, static_cast<uint32_t>(dirs[0].rawRecords.size()));
    FillIsoDate7(pvd.data() + 156 + 18);
    pvd[156 + 25] = 0x02;
    WriteU16Both(pvd.data() + 156 + 28, 1);
    pvd[156 + 32] = 1;
    pvd[156 + 33] = 0;
    pvd[881] = 1;
    iso.write(reinterpret_cast<const char*>(pvd.data()), 2048);

    // LBA 17: Joliet Supplementary Volume Descriptor (UCS-2 Level 3: %/E)
    std::vector<uint8_t> svd(2048, 0);
    svd[0] = 2;
    std::memcpy(svd.data() + 1, "CD001", 5);
    svd[6] = 1;
    svd[7] = 0;
    FillJolietPaddedField(svd.data() + 8, 32, "WINDOWS");
    FillJolietPaddedField(svd.data() + 40, 32, volumeLabel.empty() ? "Preserve Rescue" : volumeLabel);
    WriteU32Both(svd.data() + 80, totalVolumeSectors);
    svd[88] = 0x25; // '%'
    svd[89] = 0x2F; // '/'
    svd[90] = 0x45; // 'E' -> Joliet UCS-2 Level 3
    WriteU16Both(svd.data() + 120, 1);
    WriteU16Both(svd.data() + 124, 1);
    WriteU16Both(svd.data() + 128, 2048);
    WriteU32Both(svd.data() + 132, static_cast<uint32_t>(jPathTableL.size()));
    WriteU32LE(svd.data() + 140, jPtLLba);
    WriteU32BE(svd.data() + 148, jPtMLba);
    svd[156] = 34;
    WriteU32Both(svd.data() + 156 + 2, dirs[0].jolietStartLba);
    WriteU32Both(svd.data() + 156 + 10, static_cast<uint32_t>(dirs[0].jolietRawRecords.size()));
    FillIsoDate7(svd.data() + 156 + 18);
    svd[156 + 25] = 0x02;
    WriteU16Both(svd.data() + 156 + 28, 1);
    svd[156 + 32] = 1;
    svd[156 + 33] = 0;
    svd[881] = 1;
    iso.write(reinterpret_cast<const char*>(svd.data()), 2048);

    // LBA 18: Volume Descriptor Set Terminator
    std::vector<uint8_t> term(2048, 0);
    term[0] = 255;
    std::memcpy(term.data() + 1, "CD001", 5);
    term[6] = 1;
    iso.write(reinterpret_cast<const char*>(term.data()), 2048);

    auto writePaddedBuf = [&](const std::vector<uint8_t>& buf) {
        iso.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        size_t rem = buf.size() % 2048;
        if (rem != 0) {
            std::vector<uint8_t> pad(2048 - rem, 0);
            iso.write(reinterpret_cast<const char*>(pad.data()), static_cast<std::streamsize>(pad.size()));
        }
    };
    writePaddedBuf(pathTableL);
    writePaddedBuf(pathTableM);
    writePaddedBuf(jPathTableL);
    writePaddedBuf(jPathTableM);

    for (const auto& d : dirs) {
        iso.write(reinterpret_cast<const char*>(d.rawRecords.data()), static_cast<std::streamsize>(d.rawRecords.size()));
    }
    for (const auto& d : dirs) {
        iso.write(reinterpret_cast<const char*>(d.jolietRawRecords.data()), static_cast<std::streamsize>(d.jolietRawRecords.size()));
    }

    std::vector<uint8_t> ioBuf(1024 * 1024);
    for (const auto& d : dirs) {
        for (const auto& f : d.files) {
            if (f.size == 0) continue;
            std::ifstream src(f.diskPath, std::ios::binary);
            if (!src.is_open()) {
                outError = "Failed reading file for ISO: " + PathToUtf8(f.diskPath);
                return false;
            }
            uint64_t remaining = f.size;
            while (remaining > 0) {
                size_t chunk = static_cast<size_t>(std::min<uint64_t>(remaining, ioBuf.size()));
                src.read(reinterpret_cast<char*>(ioBuf.data()), static_cast<std::streamsize>(chunk));
                std::streamsize got = src.gcount();
                if (got <= 0) break;
                iso.write(reinterpret_cast<const char*>(ioBuf.data()), got);
                remaining -= static_cast<uint64_t>(got);
            }
            size_t rem = f.size % 2048;
            if (rem != 0) {
                std::vector<uint8_t> pad(2048 - rem, 0);
                iso.write(reinterpret_cast<const char*>(pad.data()), static_cast<std::streamsize>(pad.size()));
            }
        }
    }

    iso.flush();
    return iso.good();
}

BootMenuStatus SystemTools::QueryWinREAndBootStatus(bool attemptElevationIfNeeded) {
    BootMenuStatus st;
    st.isElevated = IsProcessElevated();

    std::filesystem::path winreDefault(L"C:\\Windows\\System32\\Recovery\\Winre.wim");
    std::error_code ec;
    if (std::filesystem::exists(winreDefault, ec)) {
        st.winreAvailable = true;
        st.winreLocation = PathToUtf8(winreDefault);
    }

    bool needElev = !st.isElevated && attemptElevationIfNeeded;
    ToolActionResult r = RunCommandScript(L"bcdedit /enum", needElev, 25000);
    st.rawOutput = r.consoleOutput;
    st.querySucceeded = r.success;
    if (r.success) {
        ParseBcdEnumOutput(r.consoleOutput, st.entries);
    }

    ToolActionResult re = RunCommandScript(L"reagentc /info", needElev, 15000);
    if (re.success && !re.consoleOutput.empty()) {
        if (re.consoleOutput.find("Enabled") != std::string::npos) {
            st.winreAvailable = true;
        }
        st.rawOutput += "\n--- WinRE Status ---\n" + re.consoleOutput;
    }
    return st;
}

ToolActionResult SystemTools::CreateEmergencyMedia(
    const std::filesystem::path& appExeDir,
    const std::filesystem::path& targetPath,
    bool asIsoImage,
    bool includeWinRE
) {
    ToolActionResult res;
    std::error_code ec;
    std::filesystem::path stageDir = asIsoImage
        ? (std::filesystem::temp_directory_path() / ("pds_rescue_" + RandomTokenHex(5)))
        : targetPath;

    std::filesystem::create_directories(stageDir, ec);
    if (ec) {
        res.summary = "Cannot create target rescue directory: " + PathToUtf8(stageDir);
        return res;
    }

    size_t filesCopied = 0;
    uint64_t bytesCopied = 0;
    std::ostringstream log;

    auto copyOne = [&](const std::filesystem::path& src, const std::filesystem::path& dst) {
        if (!std::filesystem::exists(src, ec) || !std::filesystem::is_regular_file(src, ec)) return;
        std::filesystem::create_directories(dst.parent_path(), ec);
        if (std::filesystem::copy_file(src, dst, std::filesystem::copy_options::overwrite_existing, ec)) {
            ++filesCopied;
            bytesCopied += std::filesystem::file_size(dst, ec);
        }
    };

    const std::vector<std::string> coreFiles = {
        "PreserveDataStudio.exe",
        "preserve_engine.dll",
        "PreserveDataGuard.exe",
        "flutter_windows.dll",
        "native_assets.json",
        "ExtData.json"
    };
    for (const auto& name : coreFiles) {
        copyOne(appExeDir / name, stageDir / name);
    }
    if (std::filesystem::exists(appExeDir / "data", ec)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(appExeDir / "data", ec)) {
            if (entry.is_regular_file(ec)) {
                auto rel = std::filesystem::relative(entry.path(), appExeDir, ec);
                copyOne(entry.path(), stageDir / rel);
            }
        }
    }

    // Write launch scripts and recovery manifest
    {
        std::ofstream bat(stageDir / "Launch_Recovery_Studio.bat");
        bat << "@echo off\r\n"
            << "cd /d \"%~dp0\"\r\n"
            << "echo Starting Preserve Data Studio Recovery Environment...\r\n"
            << "if exist PreserveDataStudio.exe start \"\" PreserveDataStudio.exe\r\n";
    }
    {
        std::ofstream readme(stageDir / "RECOVERY_INFO.txt");
        readme << "Preserve Data Studio - Emergency Recovery Media\n"
               << "Created: " << Catalog::GetCurrentTimestampIso() << "\n"
               << "Run Launch_Recovery_Studio.bat inside Windows PE or live Windows to inspect & restore .pdi backups.\n";
    }
    filesCopied += 2;

    if (includeWinRE) {
        std::filesystem::path winreSrc(L"C:\\Windows\\System32\\Recovery\\Winre.wim");
        if (std::filesystem::exists(winreSrc, ec)) {
            copyOne(winreSrc, stageDir / "sources" / "boot.wim");
            log << "Included Winre.wim recovery image.\n";
        } else {
            log << "Winre.wim not directly readable without System permission; portable Studio rescue suite included.\n";
        }
    }

    if (asIsoImage) {
        std::string isoErr;
        if (!BuildIso9660Image(stageDir, targetPath, "PDS_RESCUE", isoErr)) {
            std::filesystem::remove_all(stageDir, ec);
            res.summary = "ISO generation failed: " + isoErr;
            return res;
        }
        std::filesystem::remove_all(stageDir, ec);
        res.bytesProcessed = std::filesystem::file_size(targetPath, ec);
        res.itemsProcessed = filesCopied;
        res.outputPath = PathToUtf8(targetPath);
        res.success = true;
        res.summary = "Emergency Recovery ISO generated (" + std::to_string(filesCopied) + " files packaged).";
    } else {
        res.bytesProcessed = bytesCopied;
        res.itemsProcessed = filesCopied;
        res.outputPath = PathToUtf8(targetPath);
        res.success = filesCopied > 0;
        res.summary = "Portable Emergency Recovery Kit staged (" + std::to_string(filesCopied) + " files).";
    }

    log << res.summary << "\nOutput: " << res.outputPath;
    res.consoleOutput = log.str();
    AppendToolLog("EmergencyDisk", res.consoleOutput);
    ActivityLog::AddEvent({Catalog::GetCurrentTimestampIso(), "Emergency Disk", "Rescue Media", res.outputPath, filesCopied, res.bytesProcessed, res.bytesProcessed, 0, res.success, res.summary});
    return res;
}

ToolActionResult SystemTools::AddRecoveryBootEntry(
    const std::string& entryTitle,
    int timeoutSeconds,
    const std::filesystem::path& bcdBackupDir
) {
    ToolActionResult res;
    std::error_code ec;
    std::filesystem::create_directories(bcdBackupDir, ec);
    std::filesystem::path bcdBak = bcdBackupDir / ("BCD_Backup_" + RandomTokenHex(4) + ".bcd");
    std::string cleanTitle = entryTitle.empty() ? "Preserve Data Studio Recovery" : entryTitle;
    int tmo = (std::max)(3, (std::min)(60, timeoutSeconds));

    std::ostringstream ps;
    ps << "$ErrorActionPreference='Continue'; "
       << "bcdedit /export " << QuotePwshSingle(PathToUtf8(bcdBak)) << "; "
       << "$copyOut = (bcdedit /copy '{current}' /d " << QuotePwshSingle(cleanTitle) << " | Out-String); "
       << "Write-Output $copyOut; "
       << "if ($copyOut -match '(\\{[0-9a-fA-F-]+\\})') { "
       << "$guid = $Matches[1]; "
       << "bcdedit /set $guid safeboot minimal; "
       << "bcdedit /timeout " << tmo << "; "
       << "Write-Output ('CREATED_GUID=' + $guid); exit 0 } else { exit 1 }";

    res = RunCommandScript(ExtData::Utf8ToWide(ps.str()), true, 30000);
    res.outputPath = PathToUtf8(bcdBak);
    if (res.success) {
        res.summary = "Added boot menu entry '" + cleanTitle + "' (BCD backed up to " + PathToUtf8(bcdBak.filename()) + ").";
    } else if (res.consoleOutput.find("cancelled") == std::string::npos) {
        res.summary = "Failed to modify BCD boot configuration. See console output.";
    }
    AppendToolLog("BootMenu", res.summary + "\n" + res.consoleOutput);
    return res;
}

ToolActionResult SystemTools::RemoveBootEntry(const std::string& identifier, const std::filesystem::path& bcdBackupDir) {
    ToolActionResult res;
    std::string clean = TrimStr(identifier);
    static const char* kProtected[] = {
        "{current}", "{bootmgr}", "{default}", "{ramdiskoptions}",
        "{memdiag}", "{globalsettings}", "{dbgsettings}", "{badmemory}", "{emssettings}"
    };
    bool isProtected = clean.empty();
    for (const char* prot : kProtected) {
        if (_stricmp(clean.c_str(), prot) == 0) {
            isProtected = true;
            break;
        }
    }
    if (isProtected) {
        res.summary = "Safety guard: cannot remove protected Windows system boot object (" + clean + ").";
        return res;
    }
    std::error_code ec;
    std::filesystem::create_directories(bcdBackupDir, ec);
    std::filesystem::path bcdBak = bcdBackupDir / ("BCD_Backup_" + RandomTokenHex(4) + ".bcd");
    std::ostringstream ps;
    ps << "bcdedit /export " << QuotePwshSingle(PathToUtf8(bcdBak)) << "; "
       << "bcdedit /delete " << QuotePwshSingle(clean) << " /cleanup";
    res = RunCommandScript(ExtData::Utf8ToWide(ps.str()), true, 30000);
    res.outputPath = PathToUtf8(bcdBak);
    res.summary = res.success ? ("Removed boot entry " + clean) : "Failed to remove boot entry.";
    AppendToolLog("BootMenu", res.summary + "\n" + res.consoleOutput);
    return res;
}

ToolActionResult SystemTools::ExportTasksToFile(
    TaskScheduler* scheduler,
    const std::filesystem::path& destPath,
    const std::vector<std::string>& profileIds
) {
    ToolActionResult res;
    if (!scheduler) {
        res.summary = "Task scheduler not initialized.";
        return res;
    }

    auto all = scheduler->GetProfiles();
    std::set<std::string> filter(profileIds.begin(), profileIds.end());
    json arr = json::array();
    for (const auto& p : all) {
        if (!filter.empty() && !filter.count(p.id)) continue;
        json item;
        item["id"] = p.id;
        item["name"] = p.name;
        item["sourcePaths"] = p.sourcePaths;
        item["destinationDirectory"] = p.destinationDirectory;
        item["backupType"] = static_cast<int>(p.backupType);
        item["compressionLevel"] = static_cast<int>(p.compressionLevel);
        item["excludePatterns"] = p.excludePatterns;
        item["enableEncryption"] = p.enableEncryption;
        item["encryptionPassword"] = p.encryptionPassword;
        item["scheduleEnabled"] = p.scheduleEnabled;
        item["scheduleIntervalMinutes"] = p.scheduleIntervalMinutes;
        arr.push_back(item);
    }

    json doc;
    doc["schema"] = "PreserveDataTasksV1";
    doc["exportedAtIso"] = Catalog::GetCurrentTimestampIso();
    doc["taskCount"] = arr.size();
    doc["tasks"] = arr;

    std::error_code ec;
    if (destPath.has_parent_path()) std::filesystem::create_directories(destPath.parent_path(), ec);
    std::ofstream ofs(destPath, std::ios::trunc);
    if (!ofs.is_open()) {
        res.summary = "Failed writing export file: " + PathToUtf8(destPath);
        return res;
    }
    std::string body = doc.dump(2);
    ofs << body;
    ofs.close();

    res.success = true;
    res.itemsProcessed = arr.size();
    res.bytesProcessed = body.size();
    res.outputPath = PathToUtf8(destPath);
    res.summary = "Exported " + std::to_string(arr.size()) + " backup task(s) to " + PathToUtf8(destPath.filename()) + ".";
    res.consoleOutput = res.summary;
    AppendToolLog("ImportExportTasks", res.summary);
    return res;
}

std::string SystemTools::InspectTasksFileJson(const std::filesystem::path& srcPath) {
    json out;
    out["valid"] = false;
    try {
        std::ifstream ifs(srcPath);
        if (!ifs.is_open()) {
            out["error"] = "Cannot open file.";
            return out.dump();
        }
        json doc = json::parse(ifs);
        const json* arrPtr = nullptr;
        if (doc.is_array()) arrPtr = &doc;
        else if (doc.contains("tasks") && doc["tasks"].is_array()) arrPtr = &doc["tasks"];
        if (!arrPtr) {
            out["error"] = "Not a valid Preserve Data task bundle.";
            return out.dump();
        }
        out["valid"] = true;
        out["taskCount"] = arrPtr->size();
        out["exportedAtIso"] = doc.value("exportedAtIso", "");
        json names = json::array();
        for (const auto& t : *arrPtr) names.push_back(t.value("name", "Unnamed Task"));
        out["taskNames"] = names;
        return out.dump();
    } catch (const std::exception& e) {
        out["error"] = e.what();
        return out.dump();
    }
}

ToolActionResult SystemTools::ImportTasksFromFile(
    TaskScheduler* scheduler,
    const std::filesystem::path& srcPath,
    bool overwriteExisting
) {
    ToolActionResult res;
    if (!scheduler) {
        res.summary = "Task scheduler not initialized.";
        return res;
    }
    try {
        std::ifstream ifs(srcPath);
        if (!ifs.is_open()) {
            res.summary = "Unable to open task file.";
            return res;
        }
        json doc = json::parse(ifs);
        const json* arrPtr = nullptr;
        if (doc.is_array()) arrPtr = &doc;
        else if (doc.contains("tasks") && doc["tasks"].is_array()) arrPtr = &doc["tasks"];
        if (!arrPtr) {
            res.summary = "Invalid tasks JSON schema.";
            return res;
        }

        auto existing = scheduler->GetProfiles();
        std::set<std::string> existingIds;
        for (const auto& e : existing) existingIds.insert(e.id);

        size_t imported = 0;
        size_t skipped = 0;
        for (const auto& item : *arrPtr) {
            BackupProfile p;
            p.id = item.value("id", "IMP_" + RandomTokenHex(4));
            if (existingIds.count(p.id) && !overwriteExisting) {
                ++skipped;
                continue;
            }
            p.name = item.value("name", "Imported Backup Task");
            if (item.contains("sourcePaths") && item["sourcePaths"].is_array()) {
                for (const auto& s : item["sourcePaths"]) p.sourcePaths.push_back(s.get<std::string>());
            }
            p.destinationDirectory = item.value("destinationDirectory", "C:\\PreserveData_Backups");
            if (item.contains("backupType") && item["backupType"].is_string()) {
                p.backupType = StringToBackupType(item["backupType"].get<std::string>());
            } else {
                int bt = (item.contains("backupType") && item["backupType"].is_number_integer())
                    ? item["backupType"].get<int>()
                    : 0;
                p.backupType = (bt == 1) ? BackupType::Incremental : (bt == 2 ? BackupType::Differential : BackupType::Full);
            }
            int cl = (item.contains("compressionLevel") && item["compressionLevel"].is_number_integer())
                ? item["compressionLevel"].get<int>()
                : 6;
            switch (cl) {
                case 0: p.compressionLevel = CompressionLevel::Store; break;
                case 1: p.compressionLevel = CompressionLevel::Fast; break;
                case 2: case 6: p.compressionLevel = CompressionLevel::Standard; break;
                case 3: case 9: p.compressionLevel = CompressionLevel::Maximum; break;
                default: p.compressionLevel = CompressionLevel::Extreme; break;
            }
            if (item.contains("excludePatterns") && item["excludePatterns"].is_array()) {
                for (const auto& pat : item["excludePatterns"]) p.excludePatterns.push_back(pat.get<std::string>());
            }
            p.enableEncryption = item.value("enableEncryption", false);
            p.encryptionPassword = item.value("encryptionPassword", "");
            p.scheduleEnabled = item.value("scheduleEnabled", false);
            p.scheduleIntervalMinutes = (std::max)(1, item.value("scheduleIntervalMinutes", 60));
            scheduler->AddOrUpdateProfile(p);
            ++imported;
        }

        res.success = true;
        res.itemsProcessed = imported;
        res.summary = "Imported " + std::to_string(imported) + " task(s)" +
                      (skipped > 0 ? (", skipped " + std::to_string(skipped) + " existing") : "") + ".";
        res.consoleOutput = res.summary;
        AppendToolLog("ImportExportTasks", res.summary);
        return res;
    } catch (const std::exception& e) {
        res.summary = std::string("Failed importing tasks: ") + e.what();
        return res;
    }
}

std::vector<std::string> SystemTools::GetAvailableDriveLetters() {
    DWORD mask = GetLogicalDrives();
    std::vector<std::string> freeLetters;
    for (int i = 25; i >= 3; --i) { // Prefer Z: down to D:
        if ((mask & (1u << i)) != 0) continue;
        std::string drv = std::string(1, static_cast<char>('A' + i)) + ":";
        wchar_t target[MAX_PATH] = {0};
        if (QueryDosDeviceW(ExtData::Utf8ToWide(drv).c_str(), target, MAX_PATH) == 0) {
            freeLetters.push_back(drv);
        }
    }
    return freeLetters;
}

std::vector<MountedImageInfo> SystemTools::ListMountedArchives() {
    return LoadMountsJsonInternal();
}

ToolActionResult SystemTools::MountArchive(
    const std::filesystem::path& archivePath,
    const std::string& driveLetter,
    const std::string& password
) {
    ToolActionResult res;
    std::error_code ec;
    if (!std::filesystem::exists(archivePath, ec) || !std::filesystem::is_regular_file(archivePath, ec)) {
        res.summary = "Archive file not found: " + PathToUtf8(archivePath);
        return res;
    }

    std::string normDrv = NormalizeDriveLetterColon(driveLetter);
    if (normDrv.empty()) {
        auto freeDrives = GetAvailableDriveLetters();
        if (freeDrives.empty()) {
            res.summary = "No available Windows drive letters remain for mounting.";
            return res;
        }
        normDrv = freeDrives.front();
    }

    wchar_t existing[MAX_PATH] = {0};
    std::wstring wDrv = ExtData::Utf8ToWide(normDrv);
    if (QueryDosDeviceW(wDrv.c_str(), existing, MAX_PATH) > 0) {
        res.summary = "Drive letter " + normDrv + " is already in use.";
        return res;
    }

    std::string manifestJson;
    if (!Compressor::ReadManifestFromArchive(archivePath, manifestJson, password)) {
        res.summary = "Failed to open archive manifest (invalid format or wrong password).";
        return res;
    }

    std::string mountId = "MNT_" + RandomTokenHex(4);
    std::filesystem::path stagingDir = GetMountsStagingRoot() / (std::string(1, normDrv[0]) + "_" + mountId);
    std::filesystem::create_directories(stagingDir, ec);
    if (ec) {
        res.summary = "Failed creating mount workspace: " + PathToUtf8(stagingDir);
        return res;
    }

    ArchiveExtractOptions opts;
    opts.password = password;
    opts.verifyIntegrity = true;
    opts.conflictPolicy = 0;

    if (!Compressor::ExtractArchiveEx(archivePath, stagingDir, {}, opts)) {
        std::filesystem::remove_all(stagingDir, ec);
        res.summary = "Failed materializing archive contents for virtual drive mount.";
        return res;
    }

    std::wstring cleanTarget = stagingDir.wstring();
    while (cleanTarget.size() > 3 && (cleanTarget.back() == L'\\' || cleanTarget.back() == L'/')) {
        cleanTarget.pop_back();
    }
    if (!DefineDosDeviceW(0, wDrv.c_str(), cleanTarget.c_str())) {
        DWORD err = GetLastError();
        std::filesystem::remove_all(stagingDir, ec);
        res.exitCode = static_cast<int>(err);
        res.summary = "DefineDosDeviceW failed for " + normDrv + " (Error " + std::to_string(err) + ").";
        return res;
    }

    std::wstring rootNotify = wDrv + L"\\";
    SHChangeNotify(SHCNE_DRIVEADD, SHCNF_PATHW, rootNotify.c_str(), NULL);

    MountedImageInfo info;
    info.id = mountId;
    info.driveLetter = normDrv;
    info.archivePath = PathToUtf8(archivePath);
    info.backingDir = PathToUtf8(stagingDir);
    info.mountedAtIso = Catalog::GetCurrentTimestampIso();
    info.fileCount = opts.outFilesRestored;
    info.totalBytes = opts.outBytesRestored;
    info.isActiveInOs = true;

    auto mounts = LoadMountsJsonInternal();
    mounts.push_back(info);
    SaveMountsJsonInternal(mounts);

    res.success = true;
    res.itemsProcessed = info.fileCount;
    res.bytesProcessed = info.totalBytes;
    res.outputPath = normDrv + "\\";
    res.summary = "Mounted " + PathToUtf8(archivePath.filename()) + " as virtual drive " + res.outputPath + " (" + std::to_string(info.fileCount) + " files).";
    res.consoleOutput = res.summary;
    AppendToolLog("MountImage", res.summary);
    ActivityLog::AddEvent({Catalog::GetCurrentTimestampIso(), "Mount Image", normDrv, info.archivePath, info.fileCount, info.totalBytes, 0, 0, true, res.summary});
    return res;
}

ToolActionResult SystemTools::UnmountArchive(const std::string& driveLetterOrId) {
    ToolActionResult res;
    auto mounts = LoadMountsJsonInternal();
    std::string keyNorm = NormalizeDriveLetterColon(driveLetterOrId);

    std::vector<MountedImageInfo> remaining;
    bool found = false;
    std::error_code ec;

    for (const auto& m : mounts) {
        if (!found && (m.id == driveLetterOrId || (!keyNorm.empty() && m.driveLetter == keyNorm))) {
            found = true;
            std::wstring wDrv = ExtData::Utf8ToWide(m.driveLetter);
            DefineDosDeviceW(DDD_REMOVE_DEFINITION, wDrv.c_str(), NULL);
            std::wstring rootNotify = wDrv + L"\\";
            SHChangeNotify(SHCNE_DRIVEREMOVED, SHCNF_PATHW, rootNotify.c_str(), NULL);
            if (!m.backingDir.empty()) {
                std::filesystem::remove_all(Utf8ToPath(m.backingDir), ec);
            }
            res.success = true;
            res.outputPath = m.driveLetter + "\\";
            res.summary = "Unmounted virtual drive " + m.driveLetter + " and cleaned mount staging.";
        } else {
            remaining.push_back(m);
        }
    }

    if (!found && !keyNorm.empty()) {
        std::wstring wDrv = ExtData::Utf8ToWide(keyNorm);
        if (DefineDosDeviceW(DDD_REMOVE_DEFINITION, wDrv.c_str(), NULL)) {
            res.success = true;
            res.summary = "Removed DOS device mapping for " + keyNorm + ".";
        } else {
            res.summary = "No active mounted image found for '" + driveLetterOrId + "'.";
        }
    }

    SaveMountsJsonInternal(remaining);
    AppendToolLog("MountImage", res.summary);
    return res;
}

ToolActionResult SystemTools::MergeArchives(
    const std::vector<std::filesystem::path>& inputArchives,
    const std::vector<std::string>& passwords,
    const std::filesystem::path& outputArchivePath,
    const std::string& profileName,
    int compressionLevel,
    bool enableEncryption,
    const std::string& outputPassword,
    bool honorDeletions
) {
    ToolActionResult res;
    if (inputArchives.size() < 2) {
        res.summary = "Select at least 2 archives to merge.";
        return res;
    }
    if (outputArchivePath.empty()) {
        res.summary = "Specify a valid output archive path.";
        return res;
    }

    std::error_code ec;
    std::filesystem::path outCanon = std::filesystem::weakly_canonical(outputArchivePath, ec);
    std::string outNormUpper = SafeUpper(PathToUtf8(outCanon.empty() ? outputArchivePath : outCanon));
    for (const auto& inp : inputArchives) {
        std::filesystem::path inCanon = std::filesystem::weakly_canonical(inp, ec);
        if (SafeUpper(PathToUtf8(inCanon.empty() ? inp : inCanon)) == outNormUpper) {
            res.summary = "Output merged archive path cannot overwrite one of the input archives.";
            return res;
        }
    }

    auto normRelKey = [](std::string s) {
        std::replace(s.begin(), s.end(), '\\', '/');
        while (!s.empty() && s.front() == '/') s.erase(s.begin());
        return s;
    };

    std::filesystem::path stageDir = std::filesystem::temp_directory_path() / ("pds_merge_" + RandomTokenHex(5));
    std::filesystem::create_directories(stageDir, ec);

    struct SelectedOrigin {
        size_t archiveIdx = 0;
        std::string rawRelPath;
        FileEntry entry;
    };
    std::map<std::string, SelectedOrigin> mergedEntries;
    std::vector<BackupManifest> manifests(inputArchives.size());
    std::vector<std::string> mergedRoots;
    std::set<std::string> seenRoots;

    for (size_t i = 0; i < inputArchives.size(); ++i) {
        std::string pass = (i < passwords.size()) ? passwords[i] : "";
        std::string jsonStr;
        if (!Compressor::ReadManifestFromArchive(inputArchives[i], jsonStr, pass) ||
            !Catalog::FromJson(jsonStr, manifests[i])) {
            std::filesystem::remove_all(stageDir, ec);
            res.summary = "Cannot read manifest from archive #" + std::to_string(i + 1) + ": " + PathToUtf8(inputArchives[i].filename());
            return res;
        }
        for (const auto& sr : manifests[i].sourceRoots) {
            if (!sr.empty() && seenRoots.insert(SafeUpper(sr)).second) {
                mergedRoots.push_back(sr);
            }
        }
        for (const auto& f : manifests[i].files) {
            std::string key = normRelKey(f.relativePath);
            if (f.isDeleted) {
                if (honorDeletions) mergedEntries.erase(key);
                continue;
            }
            mergedEntries[key] = SelectedOrigin{i, f.relativePath, f};
        }
    }

    if (mergedEntries.empty()) {
        std::filesystem::remove_all(stageDir, ec);
        res.summary = "No live files found across the selected archives.";
        return res;
    }

    // Group extracts by source archive index
    std::vector<std::vector<std::string>> perArchiveItems(inputArchives.size());
    for (const auto& [normRel, orig] : mergedEntries) {
        perArchiveItems[orig.archiveIdx].push_back(normRel);
    }

    std::vector<std::pair<std::string, std::filesystem::path>> filesToPack;
    BackupManifest outManifest;
    outManifest.backupId = "MERGE_" + RandomTokenHex(4);
    outManifest.profileName = profileName.empty() ? "Merged Image" : profileName;
    outManifest.backupType = BackupType::Full;
    outManifest.sourceRoots = std::move(mergedRoots);
    outManifest.timestampIso = Catalog::GetCurrentTimestampIso();
    outManifest.timestampEpoch = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    outManifest.isEncrypted = enableEncryption && !outputPassword.empty();
    switch (compressionLevel) {
        case 0: outManifest.compressionLevel = CompressionLevel::Store; break;
        case 1: outManifest.compressionLevel = CompressionLevel::Fast; break;
        case 2: case 6: outManifest.compressionLevel = CompressionLevel::Standard; break;
        case 3: case 9: outManifest.compressionLevel = CompressionLevel::Maximum; break;
        default: outManifest.compressionLevel = CompressionLevel::Extreme; break;
    }

    for (size_t i = 0; i < inputArchives.size(); ++i) {
        if (perArchiveItems[i].empty()) continue;
        std::filesystem::path subStage = stageDir / ("src_" + std::to_string(i));
        std::filesystem::create_directories(subStage, ec);
        ArchiveExtractOptions opts;
        opts.password = (i < passwords.size()) ? passwords[i] : "";
        opts.conflictPolicy = 0;
        opts.verifyIntegrity = true;
        if (!Compressor::ExtractArchiveEx(inputArchives[i], subStage, perArchiveItems[i], opts)) {
            std::filesystem::remove_all(stageDir, ec);
            res.summary = "Extraction failed while reading source archive #" + std::to_string(i + 1);
            return res;
        }
        for (const auto& normRel : perArchiveItems[i]) {
            const auto& origin = mergedEntries[normRel];
            std::filesystem::path diskFile = subStage / Utf8ToPath(origin.rawRelPath);
            if (!std::filesystem::exists(diskFile, ec)) {
                diskFile = subStage / Utf8ToPath(normRel);
            }
            if (!std::filesystem::exists(diskFile, ec)) continue;
            FileEntry fe = origin.entry;
            fe.relativePath = normRel;
            fe.isDeleted = false;
            fe.isModified = false;
            fe.isNew = true;
            fe.parentBackupId.clear();
            filesToPack.emplace_back(normRel, diskFile);
            outManifest.totalOriginalBytes += fe.fileSize;
            outManifest.files.push_back(std::move(fe));
        }
    }

    if (outputArchivePath.has_parent_path()) {
        std::filesystem::create_directories(outputArchivePath.parent_path(), ec);
    }
    ArchiveCreateOptions cOpts;
    cOpts.level = outManifest.compressionLevel;
    cOpts.encryptionPassword = (enableEncryption && !outputPassword.empty()) ? outputPassword : "";
    bool created = Compressor::CreateArchiveEx(outputArchivePath, filesToPack, cOpts, outManifest);
    std::filesystem::remove_all(stageDir, ec);

    if (!created) {
        res.summary = "Failed creating merged .pdi archive.";
        return res;
    }

    uint64_t outSize = std::filesystem::file_size(outputArchivePath, ec);
    res.success = true;
    res.itemsProcessed = outManifest.files.size();
    res.bytesProcessed = outSize;
    res.outputPath = PathToUtf8(outputArchivePath);
    res.summary = "Merged " + std::to_string(inputArchives.size()) + " archives into " +
                  PathToUtf8(outputArchivePath.filename()) + " (" + std::to_string(outManifest.files.size()) + " files).";
    res.consoleOutput = res.summary;
    AppendToolLog("MergeImage", res.summary);
    ActivityLog::AddEvent({Catalog::GetCurrentTimestampIso(), "Merge Image", outManifest.profileName, res.outputPath, outManifest.files.size(), outManifest.totalOriginalBytes, outSize, 0, true, res.summary});
    return res;
}

std::vector<ArchiveCatalogItem> SystemTools::ScanArchiveCatalog(const std::vector<std::filesystem::path>& directories) {
    std::vector<ArchiveCatalogItem> items;
    std::set<std::string> seenPaths;
    std::set<std::string> referencedParents;
    std::error_code ec;

    for (const auto& dir : directories) {
        if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(dir, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = SafeUpper(PathToUtf8(entry.path().extension()));
            if (ext != ".PDI" && ext != ".PVAULT" && ext != ".ZIP") continue;
            std::string utfPath = PathToUtf8(entry.path());
            if (!seenPaths.insert(SafeUpper(utfPath)).second) continue;

            ArchiveCatalogItem item;
            item.archivePath = utfPath;
            item.fileName = PathToUtf8(entry.path().filename());
            item.fileSize = entry.file_size(ec);

            auto ftime = entry.last_write_time(ec);
            auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
                ftime - decltype(ftime)::clock::now() + std::chrono::system_clock::now());
            item.modifiedEpoch = std::chrono::duration_cast<std::chrono::seconds>(sctp.time_since_epoch()).count();
            std::time_t tt = static_cast<std::time_t>(item.modifiedEpoch);
            std::tm tmVal{};
            localtime_s(&tmVal, &tt);
            char tbuf[32] = {0};
            std::strftime(tbuf, sizeof(tbuf), "%Y-%m-%d %H:%M", &tmVal);
            item.modifiedIso = tbuf;

            char magic[16] = {0};
            {
                std::ifstream ifs(entry.path(), std::ios::binary);
                ifs.read(magic, 8);
            }
            EncryptedFormat ef = CryptoHash::DetectEncryptionFormat(entry.path());
            item.isEncrypted = (ef != EncryptedFormat::None);
            if (std::memcmp(magic, "PDSEAL01", 8) == 0) {
                item.isSealed = true;
                item.formatLabel = "PDSEAL01";
            } else if (item.isEncrypted) {
                item.formatLabel = "PDCRYPT02";
            } else if (std::memcmp(magic, "PDSIMG", 6) == 0) {
                item.formatLabel = "PDSIMG";
            } else if (std::memcmp(magic, "PK\x03\x04", 4) == 0) {
                item.formatLabel = "ZIP";
            } else {
                item.formatLabel = "ARCHIVE";
            }

            if (!item.isEncrypted) {
                std::string mfJson;
                if (Compressor::ReadManifestFromArchive(entry.path(), mfJson)) {
                    BackupManifest mf;
                    if (Catalog::FromJson(mfJson, mf)) {
                        item.profileName = mf.profileName;
                        if (!mf.parentArchivePath.empty()) {
                            std::filesystem::path pCanon = std::filesystem::weakly_canonical(Utf8ToPath(mf.parentArchivePath), ec);
                            std::string pKey = SafeUpper(PathToUtf8(pCanon.empty() ? Utf8ToPath(mf.parentArchivePath) : pCanon));
                            std::replace(pKey.begin(), pKey.end(), '/', '\\');
                            referencedParents.insert(pKey);
                        }
                    }
                }
            }
            items.push_back(std::move(item));
        }
    }

    for (auto& item : items) {
        std::filesystem::path iCanon = std::filesystem::weakly_canonical(Utf8ToPath(item.archivePath), ec);
        std::string iKey = SafeUpper(PathToUtf8(iCanon.empty() ? Utf8ToPath(item.archivePath) : iCanon));
        std::replace(iKey.begin(), iKey.end(), '/', '\\');
        if (referencedParents.count(iKey)) {
            item.isChainParent = true;
        }
    }
    std::sort(items.begin(), items.end(), [](const ArchiveCatalogItem& a, const ArchiveCatalogItem& b) {
        return a.modifiedEpoch > b.modifiedEpoch;
    });
    return items;
}

ToolActionResult SystemTools::DeleteArchive(const std::filesystem::path& archivePath, bool permanentShred) {
    ToolActionResult res;
    std::error_code ec;
    if (!std::filesystem::exists(archivePath, ec) || !std::filesystem::is_regular_file(archivePath, ec)) {
        res.summary = "Archive does not exist: " + PathToUtf8(archivePath);
        return res;
    }

    uint64_t fSize = std::filesystem::file_size(archivePath, ec);
    if (!permanentShred) {
        std::wstring dblNull = archivePath.wstring() + L"\0\0";
        dblNull.resize(archivePath.wstring().size() + 2, L'\0');
        SHFILEOPSTRUCTW op{};
        op.wFunc = FO_DELETE;
        op.pFrom = dblNull.c_str();
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT;
        int rc = SHFileOperationW(&op);
        if (rc == 0 && !op.fAnyOperationsAborted) {
            res.success = true;
            res.bytesProcessed = fSize;
            res.itemsProcessed = 1;
            res.outputPath = PathToUtf8(archivePath);
            res.summary = "Moved " + PathToUtf8(archivePath.filename()) + " to Windows Recycle Bin.";
        } else {
            res.summary = "Failed moving file to Recycle Bin (Code " + std::to_string(rc) + ").";
        }
    } else {
        {
            HANDLE hf = CreateFileW(archivePath.c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_FLAG_WRITE_THROUGH, NULL);
            if (hf != INVALID_HANDLE_VALUE) {
                std::vector<uint8_t> zeros(512 * 1024, 0);
                std::vector<uint8_t> noise(512 * 1024, 0);
                FillRandomBytes(noise.data(), noise.size());

                for (int pass = 0; pass < 2; ++pass) {
                    LARGE_INTEGER liZero{};
                    SetFilePointerEx(hf, liZero, NULL, FILE_BEGIN);
                    uint64_t rem = fSize;
                    const uint8_t* src = (pass == 0) ? noise.data() : zeros.data();
                    size_t bufCap = noise.size();
                    while (rem > 0) {
                        DWORD chunk = static_cast<DWORD>(std::min<uint64_t>(rem, bufCap));
                        DWORD written = 0;
                        if (!WriteFile(hf, src, chunk, &written, NULL) || written == 0) break;
                        rem -= written;
                    }
                    FlushFileBuffers(hf);
                }
                CloseHandle(hf);
            }
        }
        if (std::filesystem::remove(archivePath, ec)) {
            res.success = true;
            res.bytesProcessed = fSize;
            res.itemsProcessed = 1;
            res.outputPath = PathToUtf8(archivePath);
            res.summary = "Securely shredded & permanently deleted " + PathToUtf8(archivePath.filename()) + ".";
        } else {
            res.summary = "Failed deleting file: " + ec.message();
        }
    }

    res.consoleOutput = res.summary;
    AppendToolLog("DeleteImage", res.summary);
    ActivityLog::AddEvent({Catalog::GetCurrentTimestampIso(), permanentShred ? "Shred Image" : "Recycle Image", PathToUtf8(archivePath.filename()), PathToUtf8(archivePath), 1, fSize, 0, 0, res.success, res.summary});
    return res;
}

ToolActionResult SystemTools::MigrateVaultDirectory(
    const std::filesystem::path& oldDir,
    const std::filesystem::path& newDir,
    bool moveFiles
) {
    ToolActionResult res;
    std::error_code ec;
    std::filesystem::create_directories(newDir, ec);
    if (ec) {
        res.summary = "Unable to create target folder: " + PathToUtf8(newDir);
        return res;
    }

    size_t count = 0;
    uint64_t bytes = 0;
    bool sameDir = std::filesystem::equivalent(oldDir, newDir, ec);
    if (ec) {
        ec.clear();
        std::filesystem::path c1 = std::filesystem::weakly_canonical(oldDir, ec);
        std::filesystem::path c2 = std::filesystem::weakly_canonical(newDir, ec);
        sameDir = (SafeUpper(PathToUtf8(c1.empty() ? oldDir : c1)) == SafeUpper(PathToUtf8(c2.empty() ? newDir : c2)));
    }
    if (!sameDir && std::filesystem::exists(oldDir, ec) && std::filesystem::is_directory(oldDir, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(oldDir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = SafeUpper(PathToUtf8(entry.path().extension()));
            if (ext != ".PDI" && ext != ".PVAULT" && ext != ".ZIP") continue;
            std::filesystem::path dst = newDir / entry.path().filename();
            uint64_t sz = entry.file_size(ec);
            if (std::filesystem::copy_file(entry.path(), dst, std::filesystem::copy_options::overwrite_existing, ec)) {
                ++count;
                bytes += sz;
                if (moveFiles) {
                    std::filesystem::remove(entry.path(), ec);
                }
            }
        }
    }

    AppSettings::Instance().SetDestinationDirectory(PathToUtf8(newDir));
    res.success = true;
    res.itemsProcessed = count;
    res.bytesProcessed = bytes;
    res.outputPath = PathToUtf8(newDir);
    res.summary = std::string(moveFiles ? "Moved " : "Copied ") + std::to_string(count) +
                  " archive(s) and updated default storage vault to " + res.outputPath + ".";
    res.consoleOutput = res.summary;
    AppendToolLog("StoragePath", res.summary);
    return res;
}

ToolActionResult SystemTools::BatchUpdateProfileDestinations(
    TaskScheduler* scheduler,
    const std::vector<std::string>& profileIds,
    const std::filesystem::path& newDest
) {
    ToolActionResult res;
    if (!scheduler) {
        res.summary = "Scheduler not available.";
        return res;
    }
    std::error_code ec;
    std::filesystem::create_directories(newDest, ec);
    std::set<std::string> ids(profileIds.begin(), profileIds.end());
    size_t updated = 0;
    for (auto p : scheduler->GetProfiles()) {
        if (ids.empty() || ids.count(p.id)) {
            p.destinationDirectory = PathToUtf8(newDest);
            scheduler->AddOrUpdateProfile(p);
            ++updated;
        }
    }
    res.success = true;
    res.itemsProcessed = updated;
    res.outputPath = PathToUtf8(newDest);
    res.summary = "Updated destination directory for " + std::to_string(updated) + " profile(s).";
    AppendToolLog("StoragePath", res.summary);
    return res;
}

uint64_t SystemTools::MeasureTempCacheBytes() {
    uint64_t total = 0;
    std::error_code ec;
    std::filesystem::path mntRoot = GetMountsStagingRoot();
    if (std::filesystem::exists(mntRoot, ec)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(mntRoot, ec)) {
            if (entry.is_regular_file(ec)) total += entry.file_size(ec);
        }
    }
    std::filesystem::path tmpDir = std::filesystem::temp_directory_path();
    for (const auto& entry : std::filesystem::directory_iterator(tmpDir, ec)) {
        std::string name = PathToUtf8(entry.path().filename());
        if (name.rfind("pds_", 0) == 0 || name.rfind("pds_merge_", 0) == 0 || name.rfind("pds_rescue_", 0) == 0) {
            if (entry.is_directory(ec)) {
                for (const auto& sub : std::filesystem::recursive_directory_iterator(entry.path(), ec)) {
                    if (sub.is_regular_file(ec)) total += sub.file_size(ec);
                }
            } else if (entry.is_regular_file(ec)) {
                total += entry.file_size(ec);
            }
        }
    }
    return total;
}

ToolActionResult SystemTools::CleanOrphanTempCache() {
    ToolActionResult res;
    std::set<std::string> activeMountDirs;
    for (const auto& m : LoadMountsJsonInternal()) {
        if (m.isActiveInOs && !m.backingDir.empty()) activeMountDirs.insert(SafeUpper(m.backingDir));
    }

    uint64_t freed = 0;
    size_t removedItems = 0;
    std::error_code ec;
    std::filesystem::path mntRoot = GetMountsStagingRoot();
    if (std::filesystem::exists(mntRoot, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(mntRoot, ec)) {
            if (!entry.is_directory(ec)) continue;
            if (activeMountDirs.count(SafeUpper(PathToUtf8(entry.path())))) continue;
            for (const auto& sub : std::filesystem::recursive_directory_iterator(entry.path(), ec)) {
                if (sub.is_regular_file(ec)) freed += sub.file_size(ec);
            }
            std::filesystem::remove_all(entry.path(), ec);
            ++removedItems;
        }
    }
    std::filesystem::path tmpDir = std::filesystem::temp_directory_path();
    for (const auto& entry : std::filesystem::directory_iterator(tmpDir, ec)) {
        std::string name = PathToUtf8(entry.path().filename());
        if (name.rfind("pds_", 0) == 0) {
            if (entry.is_directory(ec)) {
                for (const auto& sub : std::filesystem::recursive_directory_iterator(entry.path(), ec)) {
                    if (sub.is_regular_file(ec)) freed += sub.file_size(ec);
                }
                std::filesystem::remove_all(entry.path(), ec);
            } else {
                freed += entry.file_size(ec);
                std::filesystem::remove(entry.path(), ec);
            }
            ++removedItems;
        }
    }

    res.success = true;
    res.bytesProcessed = freed;
    res.itemsProcessed = removedItems;
    res.summary = "Cleaned " + std::to_string(removedItems) + " orphan cache folder/file(s).";
    res.consoleOutput = res.summary;
    AppendToolLog("StoragePath", res.summary);
    return res;
}

ToolActionResult SystemTools::WipeFolderSecurely(
    const std::filesystem::path& folderPath,
    int passes,
    ToolOperationProgress* progressOut
) {
    ToolActionResult res;
    std::error_code ec;
    std::filesystem::path canon = std::filesystem::weakly_canonical(folderPath, ec);
    std::string utf = PathToUtf8(canon);
    if (utf.size() <= 3 || SafeUpper(utf).find("C:\\WINDOWS") == 0) {
        res.summary = "Safety guard: cannot wipe drive roots or Windows OS system directories directly via folder wipe.";
        return res;
    }
    if (!std::filesystem::exists(canon, ec) || !std::filesystem::is_directory(canon, ec)) {
        res.summary = "Target folder does not exist.";
        return res;
    }

    std::vector<std::filesystem::path> files;
    uint64_t totalBytes = 0;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(canon, ec)) {
        if (entry.is_regular_file(ec)) {
            files.push_back(entry.path());
            totalBytes += entry.file_size(ec);
        }
    }

    int usePasses = (std::max)(1, (std::min)(3, passes));
    if (progressOut) {
        progressOut->isRunning = true;
        progressOut->cancelRequested = false;
        progressOut->bytesDone = 0;
        progressOut->bytesTotal = totalBytes * static_cast<uint64_t>(usePasses);
        progressOut->percent = 0.0;
    }

    std::vector<uint8_t> zeros(512 * 1024, 0);
    std::vector<uint8_t> noise(512 * 1024, 0);
    FillRandomBytes(noise.data(), noise.size());

    uint64_t doneBytes = 0;
    size_t shreddedCount = 0;
    for (const auto& f : files) {
        if (progressOut && progressOut->cancelRequested.load()) {
            res.cancelled = true;
            res.summary = "Secure wipe cancelled by user.";
            if (progressOut) progressOut->isRunning = false;
            return res;
        }
        uint64_t fSize = std::filesystem::file_size(f, ec);
        HANDLE hf = CreateFileW(f.c_str(), GENERIC_WRITE, 0, NULL, OPEN_EXISTING, FILE_FLAG_WRITE_THROUGH, NULL);
        if (hf != INVALID_HANDLE_VALUE) {
            for (int p = 0; p < usePasses; ++p) {
                LARGE_INTEGER z{};
                SetFilePointerEx(hf, z, NULL, FILE_BEGIN);
                uint64_t rem = fSize;
                const uint8_t* src = (p % 2 == 0) ? noise.data() : zeros.data();
                while (rem > 0) {
                    if (progressOut && progressOut->cancelRequested.load()) break;
                    DWORD ch = static_cast<DWORD>(std::min<uint64_t>(rem, zeros.size()));
                    DWORD wr = 0;
                    if (!WriteFile(hf, src, ch, &wr, NULL) || wr == 0) break;
                    rem -= wr;
                    doneBytes += wr;
                    if (progressOut && progressOut->bytesTotal.load() > 0) {
                        progressOut->bytesDone = doneBytes;
                        progressOut->percent = static_cast<double>(doneBytes) / static_cast<double>(progressOut->bytesTotal.load());
                    }
                }
                FlushFileBuffers(hf);
            }
            CloseHandle(hf);
        }
        if (std::filesystem::remove(f, ec)) ++shreddedCount;
    }
    std::filesystem::remove_all(canon, ec);

    if (progressOut) {
        progressOut->percent = 1.0;
        progressOut->isRunning = false;
    }
    res.success = true;
    res.itemsProcessed = shreddedCount;
    res.bytesProcessed = totalBytes;
    res.outputPath = PathToUtf8(canon);
    res.summary = "Securely wiped " + std::to_string(shreddedCount) + " file(s) (" + std::to_string(usePasses) + " pass(es)).";
    res.consoleOutput = res.summary;
    AppendToolLog("WipeDrive", res.summary);
    return res;
}

ToolActionResult SystemTools::StartWipeFreeSpace(const std::string& driveRoot, int passes) {
    ToolActionResult res;
    std::string drv = NormalizeDriveLetterColon(driveRoot);
    if (drv.empty()) {
        res.summary = "Invalid drive specified.";
        return res;
    }
    if (m_asyncProgress.isRunning.load()) {
        res.summary = "Another wipe operation is already running.";
        return res;
    }
    if (m_wipeThread.joinable()) m_wipeThread.join();

    int usePasses = (std::max)(1, (std::min)(2, passes));
    std::string rootDir = drv + "\\";
    m_asyncProgress.isRunning = true;
    m_asyncProgress.cancelRequested = false;
    m_asyncProgress.percent = 0.0;
    m_asyncProgress.bytesDone = 0;
    m_asyncProgress.bytesTotal = 0;
    {
        std::lock_guard<std::mutex> lock(m_asyncProgress.msgMutex);
        m_asyncProgress.operationName = "Wipe Free Space (" + drv + ")";
        m_asyncProgress.statusMessage = "Measuring available free space...";
        m_asyncProgress.resultJson.clear();
    }

    m_wipeThread = std::thread([this, rootDir, drv, usePasses]() {
        ULARGE_INTEGER avail{}, total{}, totFree{};
        if (!GetDiskFreeSpaceExW(ExtData::Utf8ToWide(rootDir).c_str(), &avail, &total, &totFree)) {
            std::lock_guard<std::mutex> lock(m_asyncProgress.msgMutex);
            m_asyncProgress.statusMessage = "Unable to query drive free space.";
            m_asyncProgress.isRunning = false;
            return;
        }
        uint64_t margin = 32ULL * 1024ULL * 1024ULL; // Keep 32 MB OS margin safe
        uint64_t targetBytes = avail.QuadPart > margin ? (avail.QuadPart - margin) : 0;
        m_asyncProgress.bytesTotal = targetBytes * static_cast<uint64_t>(usePasses);

        constexpr uint64_t kMaxSegmentBytes = 1536ULL * 1024ULL * 1024ULL; // 1.5 GiB cap for FAT32 compatibility
        std::string token = RandomTokenHex(4);
        std::vector<uint8_t> zeros(1024 * 1024, 0);
        std::vector<uint8_t> noise(1024 * 1024, 0);
        FillRandomBytes(noise.data(), noise.size());

        uint64_t done = 0;
        auto t0 = std::chrono::steady_clock::now();
        bool cancelled = false;
        std::error_code ec;

        for (int p = 0; p < usePasses && !cancelled; ++p) {
            const uint8_t* src = (p % 2 == 0) ? zeros.data() : noise.data();
            uint64_t remPass = targetBytes;
            int segIdx = 0;
            std::vector<std::filesystem::path> segFiles;
            while (remPass > 0 && !cancelled) {
                std::filesystem::path segFile = Utf8ToPath(rootDir) /
                    ("__pds_freespace_wipe_" + token + "_" + std::to_string(p) + "_" + std::to_string(segIdx++) + ".tmp");
                HANDLE hf = CreateFileW(segFile.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                        FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_WRITE_THROUGH, NULL);
                if (hf == INVALID_HANDLE_VALUE) break;
                segFiles.push_back(segFile);
                uint64_t remSeg = std::min<uint64_t>(remPass, kMaxSegmentBytes);
                bool writeOk = true;
                while (remSeg > 0) {
                    if (m_asyncProgress.cancelRequested.load()) {
                        cancelled = true;
                        break;
                    }
                    DWORD ch = static_cast<DWORD>(std::min<uint64_t>(remSeg, zeros.size()));
                    DWORD wr = 0;
                    if (!WriteFile(hf, src, ch, &wr, NULL) || wr == 0) {
                        writeOk = false;
                        break;
                    }
                    remSeg -= wr;
                    remPass -= wr;
                    done += wr;
                    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                    m_asyncProgress.bytesDone = done;
                    if (sec > 0.05) m_asyncProgress.speedMBs = (static_cast<double>(done) / (1024.0 * 1024.0)) / sec;
                    if (m_asyncProgress.bytesTotal.load() > 0) {
                        m_asyncProgress.percent = static_cast<double>(done) / static_cast<double>(m_asyncProgress.bytesTotal.load());
                    }
                }
                FlushFileBuffers(hf);
                CloseHandle(hf);
                if (!writeOk) break;
            }
            for (const auto& sf : segFiles) {
                std::filesystem::remove(sf, ec);
            }
        }

        {
            std::lock_guard<std::mutex> lock(m_asyncProgress.msgMutex);
            m_asyncProgress.statusMessage = cancelled
                ? "Free space wipe cancelled safely (temp file removed)."
                : ("Free space wipe on " + drv + " completed cleanly.");
        }
        AppendToolLog("WipeDrive", m_asyncProgress.statusMessage);
        if (!cancelled) m_asyncProgress.percent = 1.0;
        m_asyncProgress.isRunning = false;
    });

    res.success = true;
    res.summary = "Started background free-space wipe on " + drv + ".";
    return res;
}

ToolActionResult SystemTools::FormatRemovableDrive(
    const std::string& driveLetter,
    const std::string& fileSystem,
    const std::string& volumeLabel,
    bool quickFormat
) {
    ToolActionResult res;
    std::string drv = NormalizeDriveLetterColon(driveLetter);
    if (drv.empty() || IsProtectedSystemDriveRoot(drv)) {
        res.summary = "Safety block: formatting the Windows System OS drive (" + drv + ") is permanently blocked.";
        return res;
    }
    UINT dtype = GetDriveTypeW(ExtData::Utf8ToWide(drv + "\\").c_str());
    if (dtype == DRIVE_FIXED && !IsProcessElevated()) {
        // Also permit non-system removable USB disks detected via StorageManager
    }
    std::string fs = SafeUpper(fileSystem);
    if (fs != "NTFS" && fs != "EXFAT" && fs != "FAT32") fs = "NTFS";
    std::string lbl;
    for (char c : volumeLabel) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-') lbl.push_back(c);
    }
    if (lbl.empty()) lbl = "PDS_DATA";
    if (lbl.size() > 11 && fs == "FAT32") lbl.resize(11);

    std::ostringstream ps;
    ps << "$args = @('" << drv << "', '/FS:" << fs << "', '/V:" << lbl << "', '/Y'";
    if (quickFormat) ps << ", '/Q'";
    ps << "); & format.com @args";
    res = RunCommandScript(ExtData::Utf8ToWide(ps.str()), true, 120000);
    if (res.success) res.summary = "Formatted drive " + drv + " (" + fs + ").";
    else if (res.summary.empty()) res.summary = "Drive format returned non-zero status.";
    AppendToolLog("WipeDrive", res.summary + "\n" + res.consoleOutput);
    return res;
}

std::vector<PhysicalDiskInfo> SystemTools::EnumeratePhysicalDisks() {
    std::vector<PhysicalDiskInfo> disks;
    ToolActionResult r = RunCommandScript(
        L"Get-Disk | Select-Object Number,FriendlyName,"
        L"@{N='PartitionStyle';E={[string]$_.PartitionStyle}},"
        L"@{N='BusType';E={[string]$_.BusType}},"
        L"Size,"
        L"@{N='HealthStatus';E={[string]$_.HealthStatus}},"
        L"IsBoot,IsSystem,IsReadOnly | ConvertTo-Json -Compress",
        false,
        15000
    );
    auto jsonStr = [](const json& obj, const char* key, const std::string& defVal) -> std::string {
        if (!obj.contains(key) || obj[key].is_null()) return defVal;
        if (obj[key].is_string()) return obj[key].get<std::string>();
        if (obj[key].is_number_integer()) return std::to_string(obj[key].get<int64_t>());
        return defVal;
    };
    auto jsonBool = [](const json& obj, const char* key, bool defVal) -> bool {
        if (!obj.contains(key) || obj[key].is_null()) return defVal;
        if (obj[key].is_boolean()) return obj[key].get<bool>();
        if (obj[key].is_number_integer()) return obj[key].get<int64_t>() != 0;
        return defVal;
    };
    auto jsonU64 = [](const json& obj, const char* key, uint64_t defVal) -> uint64_t {
        if (!obj.contains(key) || obj[key].is_null()) return defVal;
        if (obj[key].is_number_unsigned()) return obj[key].get<uint64_t>();
        if (obj[key].is_number_integer()) {
            int64_t v = obj[key].get<int64_t>();
            return v > 0 ? static_cast<uint64_t>(v) : 0ULL;
        }
        return defVal;
    };
    if (r.success && !r.consoleOutput.empty()) {
        try {
            json parsed = json::parse(TrimStr(r.consoleOutput));
            json arr = parsed.is_array() ? parsed : json::array({parsed});
            for (const auto& d : arr) {
                if (!d.is_object()) continue;
                PhysicalDiskInfo p;
                p.diskNumber = static_cast<int>(jsonU64(d, "Number", 0));
                p.friendlyName = jsonStr(d, "FriendlyName", "Physical Disk");
                p.partitionStyle = jsonStr(d, "PartitionStyle", "Unknown");
                if (p.partitionStyle == "0") p.partitionStyle = "RAW";
                else if (p.partitionStyle == "1") p.partitionStyle = "MBR";
                else if (p.partitionStyle == "2") p.partitionStyle = "GPT";
                p.busType = jsonStr(d, "BusType", "");
                p.sizeBytes = jsonU64(d, "Size", 0ULL);
                p.healthStatus = jsonStr(d, "HealthStatus", "Healthy");
                p.isBoot = jsonBool(d, "IsBoot", false);
                p.isSystem = jsonBool(d, "IsSystem", false);
                p.isReadOnly = jsonBool(d, "IsReadOnly", false);
                disks.push_back(std::move(p));
            }
        } catch (...) {
        }
    }
    return disks;
}

static void ParseMbrSectorBytes(int diskNumber, const uint8_t* sec, MbrInspectResult& out) {
    out.diskNumber = diskNumber;
    out.success = true;
    out.bootSignature = static_cast<uint16_t>(sec[510] | (static_cast<uint16_t>(sec[511]) << 8));
    out.validSignature = (out.bootSignature == 0xAA55);
    out.partitions.clear();
    out.isGptProtective = false;
    for (int i = 0; i < 4; ++i) {
        const uint8_t* e = sec + 446 + i * 16;
        uint8_t pType = e[4];
        uint32_t lba = static_cast<uint32_t>(e[8]) | (static_cast<uint32_t>(e[9]) << 8) |
                       (static_cast<uint32_t>(e[10]) << 16) | (static_cast<uint32_t>(e[11]) << 24);
        uint32_t secs = static_cast<uint32_t>(e[12]) | (static_cast<uint32_t>(e[13]) << 8) |
                        (static_cast<uint32_t>(e[14]) << 16) | (static_cast<uint32_t>(e[15]) << 24);
        if (pType == 0xEE) out.isGptProtective = true;
        if (pType != 0 || secs != 0) {
            MbrPartitionEntry pe;
            pe.slot = i + 1;
            pe.bootable = (e[0] == 0x80);
            pe.partitionType = pType;
            pe.startLba = lba;
            pe.sectorCount = secs;
            pe.sizeBytes = static_cast<uint64_t>(secs) * 512ULL;
            out.partitions.push_back(pe);
        }
    }
    out.message = out.isGptProtective
        ? "Disk uses GPT Protective MBR (UEFI GPT disk)."
        : (out.validSignature ? "Valid MBR boot signature (0x55AA) found." : "Missing or corrupt 0x55AA MBR signature!");
}

MbrInspectResult SystemTools::InspectDiskMbrSector(int diskNumber, bool attemptElevationIfNeeded) {
    MbrInspectResult out;
    out.diskNumber = diskNumber;
    std::wstring path = L"\\\\.\\PhysicalDrive" + std::to_wstring(diskNumber);
    HANDLE hd = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (hd == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err == ERROR_ACCESS_DENIED && attemptElevationIfNeeded && !IsProcessElevated()) {
            std::ostringstream ps;
            ps << "$fs=[System.IO.File]::Open('\\\\.\\PhysicalDrive" << diskNumber << "','Open','Read','ReadWrite'); "
               << "$buf=New-Object byte[] 512; $n=$fs.Read($buf,0,512); $fs.Close(); "
               << "if ($n -ge 512) { Write-Output ('MBR_B64=' + [Convert]::ToBase64String($buf)) } else { exit 1 }";
            ToolActionResult er = RunCommandScript(ExtData::Utf8ToWide(ps.str()), true, 25000);
            size_t pos = er.consoleOutput.find("MBR_B64=");
            if (er.success && pos != std::string::npos) {
                std::string b64 = er.consoleOutput.substr(pos + 8);
                size_t nl = b64.find_first_of("\r\n");
                if (nl != std::string::npos) b64.resize(nl);
                auto raw = Base64DecodeBytes(b64);
                if (raw.size() >= 512) {
                    ParseMbrSectorBytes(diskNumber, raw.data(), out);
                    return out;
                }
            }
            out.message = er.consoleOutput.empty()
                ? "Elevated Sector 0 inspection was cancelled or failed."
                : TrimStr(er.consoleOutput);
            return out;
        }
        out.message = (err == ERROR_ACCESS_DENIED)
            ? "Reading raw disk Sector 0 requires Administrator privileges. Click 'Inspect Sector 0 (UAC)' to elevate."
            : ("Cannot open PhysicalDrive" + std::to_string(diskNumber) + " (Error " + std::to_string(err) + ").");
        return out;
    }
    uint8_t sec[512] = {0};
    DWORD read = 0;
    BOOL ok = ReadFile(hd, sec, 512, &read, NULL);
    CloseHandle(hd);
    if (!ok || read < 512) {
        out.message = "Failed reading 512-byte MBR Sector 0.";
        return out;
    }
    ParseMbrSectorBytes(diskNumber, sec, out);
    return out;
}

ToolActionResult SystemTools::BackupDiskMbrSector(int diskNumber, const std::filesystem::path& outBinPath) {
    ToolActionResult res;
    std::error_code ec;
    if (outBinPath.has_parent_path()) std::filesystem::create_directories(outBinPath.parent_path(), ec);
    std::ostringstream ps;
    ps << "$fs=[System.IO.File]::Open('\\\\.\\PhysicalDrive" << diskNumber << "','Open','Read','ReadWrite'); "
       << "$buf=New-Object byte[] 512; $null=$fs.Read($buf,0,512); $fs.Close(); "
       << "[System.IO.File]::WriteAllBytes(" << QuotePwshSingle(PathToUtf8(outBinPath)) << ", $buf); "
       << "Write-Output 'Saved 512-byte MBR Sector 0 backup.'";
    res = RunCommandScript(ExtData::Utf8ToWide(ps.str()), true, 25000);
    res.outputPath = PathToUtf8(outBinPath);
    if (res.success) res.summary = "Backed up Sector 0 of Disk " + std::to_string(diskNumber) + ".";
    AppendToolLog("RebuildMBR", res.summary + "\n" + res.consoleOutput);
    return res;
}

ToolActionResult SystemTools::RepairDriveMbrAndBootSector(
    const std::string& driveLetter,
    int diskNumber,
    const std::filesystem::path& backupDir
) {
    ToolActionResult res;
    std::string drv = NormalizeDriveLetterColon(driveLetter);
    if (drv.empty()) {
        res.summary = "Select a valid target partition drive letter.";
        return res;
    }
    std::error_code ec;
    std::filesystem::create_directories(backupDir, ec);
    std::filesystem::path mbrBak = backupDir / ("MBR_Disk" + std::to_string(diskNumber) + "_" + RandomTokenHex(4) + ".bin");

    std::ostringstream ps;
    ps << "$d = Get-Disk -Number " << diskNumber << " -ErrorAction SilentlyContinue; "
       << "if ($d -and $d.PartitionStyle -eq 'GPT') { Write-Output 'GPT disk detected; skipping raw /mbr overwrite to protect EFI partitions. Checking EFI/boot files...'; exit 2 }; "
       << "$fs=[System.IO.File]::Open('\\\\.\\PhysicalDrive" << diskNumber << "','Open','Read','ReadWrite'); "
       << "$buf=New-Object byte[] 512; $null=$fs.Read($buf,0,512); $fs.Close(); "
       << "[System.IO.File]::WriteAllBytes(" << QuotePwshSingle(PathToUtf8(mbrBak)) << ", $buf); "
       << "Write-Output 'MBR Sector 0 backed up cleanly.'; "
       << "& bootsect.exe /nt60 " << drv << " /mbr";
    res = RunCommandScript(ExtData::Utf8ToWide(ps.str()), true, 45000);
    res.outputPath = PathToUtf8(mbrBak);
    if (res.success) res.summary = "Rebuilt MBR & NT60 boot sector for " + drv + " (Disk " + std::to_string(diskNumber) + ").";
    else if (res.exitCode == 2) res.summary = "Disk is GPT (UEFI). Raw MBR overwrite was safely skipped.";
    AppendToolLog("RebuildMBR", res.summary + "\n" + res.consoleOutput);
    return res;
}

VssDiagnosticStatus SystemTools::QueryVssStatus(bool attemptElevatedWriterQuery) {
    VssDiagnosticStatus st;
    st.isElevated = IsProcessElevated();
    st.services.push_back(QueryWinService("vss", "Volume Shadow Copy (VSS)"));
    st.services.push_back(QueryWinService("swprv", "Microsoft Software Shadow Copy Provider"));
    st.services.push_back(QueryWinService("RpcSs", "Remote Procedure Call (RPC)"));
    st.services.push_back(QueryWinService("COMSysApp", "COM+ System Application"));
    st.services.push_back(QueryWinService("CryptSvc", "Cryptographic Services"));

    bool runElev = !st.isElevated && attemptElevatedWriterQuery;
    if (st.isElevated || attemptElevatedWriterQuery) {
        ToolActionResult r = RunCommandScript(L"vssadmin list writers", runElev, 25000);
        st.rawOutput = r.consoleOutput;
        st.writersQueried = r.success;
        if (r.success) {
            std::istringstream iss(r.consoleOutput);
            std::string line;
            VssWriterItem cur;
            bool inWriter = false;
            auto flushW = [&]() {
                if (inWriter && !cur.writerName.empty()) {
                    cur.healthy = (cur.state.find("Stable") != std::string::npos &&
                                   cur.lastError.find("No error") != std::string::npos);
                    st.writers.push_back(cur);
                }
                cur = VssWriterItem{};
                inWriter = false;
            };
            while (std::getline(iss, line)) {
                std::string t = TrimStr(line);
                if (t.rfind("Writer name:", 0) == 0) {
                    flushW();
                    inWriter = true;
                    cur.writerName = TrimStr(t.substr(12));
                } else if (inWriter && t.rfind("Writer Id:", 0) == 0) {
                    cur.writerId = TrimStr(t.substr(10));
                } else if (inWriter && t.rfind("State:", 0) == 0) {
                    cur.state = TrimStr(t.substr(6));
                } else if (inWriter && t.rfind("Last error:", 0) == 0) {
                    cur.lastError = TrimStr(t.substr(11));
                }
            }
            flushW();
        }
    } else {
        st.rawOutput = "Service states queried live. Click 'Deep Scan Writers (UAC)' to query VSS writers via vssadmin (requires Administrator permission on Windows).";
    }
    return st;
}

ToolActionResult SystemTools::RepairVssService(bool reregisterComDlls) {
    std::ostringstream ps;
    ps << "$ErrorActionPreference='Continue'; "
       << "net stop swprv /y; net stop vss /y; "
       << "sc.exe config vss start= demand; sc.exe config swprv start= demand; sc.exe config RpcSs start= auto; ";
    if (reregisterComDlls) {
        ps << "cd $env:WINDIR\\System32; "
           << "foreach ($d in @('ole32.dll','oleaut32.dll','vss_ps.dll','swprv.dll','eventcls.dll','es.dll','stdprov.dll','vssui.dll','msxml3.dll')) { "
           << "if (Test-Path $d) { regsvr32.exe /s $d } }; ";
    }
    ps << "net start RpcSs; net start vss; net start swprv; "
       << "vssadmin list writers";

    ToolActionResult res = RunCommandScript(ExtData::Utf8ToWide(ps.str()), true, 60000);
    if (res.success) res.summary = "VSS services repaired and verified via vssadmin.";
    AppendToolLog("RepairVSS", res.summary + "\n" + res.consoleOutput);
    return res;
}

WmiDiagnosticStatus SystemTools::QueryWmiStatus(bool attemptElevationIfNeeded) {
    WmiDiagnosticStatus st;
    st.isElevated = IsProcessElevated();
    st.service = QueryWinService("winmgmt", "Windows Management Instrumentation (WMI)");
    st.serviceRunning = st.service.running;

    bool needElev = !st.isElevated && attemptElevationIfNeeded;
    ToolActionResult vr = RunCommandScript(L"winmgmt /verifyrepository", needElev, 20000);
    st.rawOutput = vr.consoleOutput;
    st.verifyAccessDenied = (vr.consoleOutput.find("0x80041003") != std::string::npos ||
                             vr.consoleOutput.find("Access denied") != std::string::npos);
    st.repositoryConsistent = (!st.verifyAccessDenied &&
                               vr.consoleOutput.find("consistent") != std::string::npos &&
                               vr.consoleOutput.find("inconsistent") == std::string::npos);

    ToolActionResult cim = RunCommandScript(L"(Get-CimInstance Win32_OperatingSystem).Caption", false, 15000);
    if (cim.success && !TrimStr(cim.consoleOutput).empty()) {
        st.cimQueryOk = true;
        st.osCaption = TrimStr(cim.consoleOutput);
    }
    return st;
}

ToolActionResult SystemTools::RepairWmiRepository(bool deepReset) {
    std::ostringstream ps;
    ps << "$ErrorActionPreference='Continue'; ";
    if (!deepReset) {
        ps << "sc.exe config winmgmt start= auto; net start winmgmt; "
           << "winmgmt /verifyrepository; winmgmt /salvagerepository; winmgmt /verifyrepository";
    } else {
        ps << "sc.exe config winmgmt start= auto; "
           << "net stop winmgmt /y; "
           << "winmgmt /resetrepository; "
           << "net start winmgmt; "
           << "winmgmt /verifyrepository";
    }
    ToolActionResult res = RunCommandScript(ExtData::Utf8ToWide(ps.str()), true, 90000);
    if (res.success) {
        res.summary = deepReset ? "WMI repository reset & restarted cleanly." : "WMI repository salvage & consistency verification complete.";
    }
    AppendToolLog("RepairWMI", res.summary + "\n" + res.consoleOutput);
    return res;
}

std::vector<NetAdapterInfo> SystemTools::GetNetworkAdapters() {
    EnsureWsaInit();
    std::vector<NetAdapterInfo> out;
    out.push_back({"All Interfaces (0.0.0.0)", "0.0.0.0", false});
    out.push_back({"Loopback Localhost", "127.0.0.1", true});

    ULONG bufLen = 16384;
    std::vector<uint8_t> buf(bufLen);
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                             NULL, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &bufLen) == ERROR_BUFFER_OVERFLOW) {
        buf.resize(bufLen);
        GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER,
                             NULL, reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data()), &bufLen);
    }

    auto* cur = reinterpret_cast<PIP_ADAPTER_ADDRESSES>(buf.data());
    while (cur) {
        if (cur->OperStatus == IfOperStatusUp && cur->IfType != IF_TYPE_SOFTWARE_LOOPBACK) {
            std::string name = cur->FriendlyName ? ExtData::WideToUtf8(cur->FriendlyName) : "Network Adapter";
            for (auto* ua = cur->FirstUnicastAddress; ua; ua = ua->Next) {
                if (ua->Address.lpSockaddr && ua->Address.lpSockaddr->sa_family == AF_INET) {
                    char ip[INET_ADDRSTRLEN] = {0};
                    auto* sin = reinterpret_cast<sockaddr_in*>(ua->Address.lpSockaddr);
                    if (inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip))) {
                        out.push_back({name, std::string(ip), false});
                    }
                }
            }
        }
        cur = cur->Next;
    }
    return out;
}

void SystemTools::PushPxeLog(const std::string& msg) {
    std::lock_guard<std::mutex> lock(m_pxeMutex);
    m_pxeLogs.push_back("[" + Catalog::GetCurrentTimestampIso() + "] " + msg);
    if (m_pxeLogs.size() > 200) {
        m_pxeLogs.erase(m_pxeLogs.begin());
    }
}

bool SystemTools::StartPxeServer(
    const std::string& bindIp,
    int tftpPort,
    int dhcpPort,
    bool enableProxyDhcp,
    const std::filesystem::path& bootRootDir,
    const std::string& bootFileName,
    std::string& outError
) {
    StopPxeServer();
    EnsureWsaInit();

    std::error_code ec;
    if (!std::filesystem::exists(bootRootDir, ec) || !std::filesystem::is_directory(bootRootDir, ec)) {
        outError = "Boot root directory does not exist.";
        return false;
    }

    SOCKET tSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (tSock == INVALID_SOCKET) {
        outError = "Failed creating TFTP UDP socket.";
        return false;
    }
    BOOL reuse = TRUE;
    setsockopt(tSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in tAddr{};
    tAddr.sin_family = AF_INET;
    tAddr.sin_port = htons(static_cast<u_short>(tftpPort));
    std::string useBind = bindIp.empty() ? "0.0.0.0" : bindIp;
    if (useBind == "0.0.0.0") {
        tAddr.sin_addr.s_addr = INADDR_ANY;
    } else {
        inet_pton(AF_INET, useBind.c_str(), &tAddr.sin_addr);
    }

    if (bind(tSock, reinterpret_cast<sockaddr*>(&tAddr), sizeof(tAddr)) == SOCKET_ERROR) {
        int err = WSAGetLastError();
        closesocket(tSock);
        outError = "Failed binding TFTP UDP port " + std::to_string(tftpPort) + " (WSA " + std::to_string(err) + "). Try Allow Firewall or another port.";
        return false;
    }
    socklen_t tLen = sizeof(tAddr);
    getsockname(tSock, reinterpret_cast<sockaddr*>(&tAddr), &tLen);
    int actualTftpPort = ntohs(tAddr.sin_port);

    SOCKET dSock = INVALID_SOCKET;
    int actualDhcpPort = dhcpPort;
    if (enableProxyDhcp) {
        dSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (dSock != INVALID_SOCKET) {
            BOOL bcast = TRUE;
            setsockopt(dSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));
            setsockopt(dSock, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&bcast), sizeof(bcast));
            sockaddr_in dAddr{};
            dAddr.sin_family = AF_INET;
            dAddr.sin_port = htons(static_cast<u_short>(dhcpPort));
            dAddr.sin_addr.s_addr = (useBind == "0.0.0.0") ? INADDR_ANY : tAddr.sin_addr.s_addr;
            if (bind(dSock, reinterpret_cast<sockaddr*>(&dAddr), sizeof(dAddr)) == SOCKET_ERROR) {
                int err = WSAGetLastError();
                closesocket(dSock);
                closesocket(tSock);
                outError = "Failed binding ProxyDHCP UDP port " + std::to_string(dhcpPort) + " (WSA " + std::to_string(err) + ").";
                return false;
            }
            socklen_t dLen = sizeof(dAddr);
            getsockname(dSock, reinterpret_cast<sockaddr*>(&dAddr), &dLen);
            actualDhcpPort = ntohs(dAddr.sin_port);
        }
    }

    {
        std::lock_guard<std::mutex> lock(m_pxeMutex);
        m_pxeBindIp = useBind;
        m_pxeTftpPort = actualTftpPort;
        m_pxeDhcpPort = actualDhcpPort;
        m_pxeProxyDhcp = enableProxyDhcp;
        m_pxeBootRoot = bootRootDir;
        m_pxeBootFile = bootFileName.empty() ? "boot\\x64\\wdsmgfw.efi" : bootFileName;
        m_pxeTftpSocket = static_cast<uint64_t>(tSock);
        m_pxeDhcpSocket = static_cast<uint64_t>(dSock);
        m_pxeRequests = 0;
        m_pxeOffers = 0;
        m_pxeBytesServed = 0;
        m_pxeLastClient.clear();
        m_pxeLastFile.clear();
        m_pxeLastError.clear();
        m_pxeLogs.clear();
    }

    m_pxeRunning = true;
    PushPxeLog("PXE TFTP listening on " + useBind + ":" + std::to_string(actualTftpPort) +
               " | Root: " + PathToUtf8(bootRootDir));
    m_pxeTftpThread = std::thread(&SystemTools::PxeTftpWorker, this);
    if (enableProxyDhcp && dSock != INVALID_SOCKET) {
        PushPxeLog("ProxyDHCP PXE Responder active on UDP :" + std::to_string(actualDhcpPort) +
                   " (BootFile: " + m_pxeBootFile + ")");
        m_pxeDhcpThread = std::thread(&SystemTools::PxeDhcpWorker, this);
    }

    AppendToolLog("PXEServer", "Started TFTP :" + std::to_string(actualTftpPort) +
                               (enableProxyDhcp ? (" + ProxyDHCP :" + std::to_string(actualDhcpPort)) : ""));
    return true;
}

void SystemTools::StopPxeServer() {
    m_pxeRunning = false;
    {
        std::lock_guard<std::mutex> lock(m_pxeMutex);
        if (m_pxeTftpSocket != ~0ULL) {
            closesocket(static_cast<SOCKET>(m_pxeTftpSocket));
            m_pxeTftpSocket = ~0ULL;
        }
        if (m_pxeDhcpSocket != ~0ULL) {
            closesocket(static_cast<SOCKET>(m_pxeDhcpSocket));
            m_pxeDhcpSocket = ~0ULL;
        }
    }
    if (m_pxeTftpThread.joinable()) m_pxeTftpThread.join();
    if (m_pxeDhcpThread.joinable()) m_pxeDhcpThread.join();
    for (int i = 0; i < 40 && m_activeTftpWorkers.load() > 0; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
    }
}

PxeServerStatus SystemTools::GetPxeStatus() const {
    std::lock_guard<std::mutex> lock(m_pxeMutex);
    PxeServerStatus st;
    st.running = m_pxeRunning.load();
    st.bindIp = m_pxeBindIp;
    st.tftpPort = m_pxeTftpPort;
    st.dhcpPort = m_pxeDhcpPort;
    st.proxyDhcpEnabled = m_pxeProxyDhcp;
    st.bootRootDir = PathToUtf8(m_pxeBootRoot);
    st.bootFileName = m_pxeBootFile;
    st.tftpRequests = m_pxeRequests.load();
    st.dhcpOffers = m_pxeOffers.load();
    st.bytesServed = m_pxeBytesServed.load();
    st.lastClientIp = m_pxeLastClient;
    st.lastRequestedFile = m_pxeLastFile;
    st.lastError = m_pxeLastError;
    st.recentLogs = m_pxeLogs;
    return st;
}

void SystemTools::PxeTftpWorker() {
    SOCKET sock = static_cast<SOCKET>(m_pxeTftpSocket);
    std::filesystem::path bootRoot;
    {
        std::lock_guard<std::mutex> lock(m_pxeMutex);
        bootRoot = m_pxeBootRoot;
    }

    while (m_pxeRunning.load()) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(sock, &fds);
        timeval tv{0, 200000};
        int sel = select(0, &fds, NULL, NULL, &tv);
        if (sel <= 0) continue;

        uint8_t pkt[1500]{};
        sockaddr_in cli{};
        int cliLen = sizeof(cli);
        int n = recvfrom(sock, reinterpret_cast<char*>(pkt), sizeof(pkt), 0, reinterpret_cast<sockaddr*>(&cli), &cliLen);
        if (n < 4) continue;

        uint16_t opcode = static_cast<uint16_t>((pkt[0] << 8) | pkt[1]);
        if (opcode != 1) continue; // Only RRQ supported

        char ipStr[INET_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET, &cli.sin_addr, ipStr, sizeof(ipStr));

        // Parse null-terminated filename, mode, and optional RFC2348 options
        std::vector<std::string> fields;
        int idx = 2;
        while (idx < n) {
            int start = idx;
            while (idx < n && pkt[idx] != 0) ++idx;
            fields.emplace_back(reinterpret_cast<const char*>(pkt + start), static_cast<size_t>(idx - start));
            ++idx;
        }
        if (fields.size() < 2) continue;
        std::string reqFile = fields[0];
        uint16_t blkSize = 512;
        bool hasBlkOpt = false;
        bool hasTsizeOpt = false;

        for (size_t i = 2; i + 1 < fields.size(); i += 2) {
            std::string optK = SafeUpper(fields[i]);
            if (optK == "BLKSIZE") {
                int bs = std::atoi(fields[i + 1].c_str());
                if (bs >= 512) {
                    blkSize = static_cast<uint16_t>((std::min)(bs, 1468));
                    hasBlkOpt = true;
                }
            } else if (optK == "TSIZE") {
                hasTsizeOpt = true;
            }
        }

        m_pxeRequests++;
        {
            std::lock_guard<std::mutex> lock(m_pxeMutex);
            m_pxeLastClient = ipStr;
            m_pxeLastFile = reqFile;
        }

        // Spawn detached transfer socket so main listener immediately accepts next file
        std::filesystem::path resolvedFile;
        bool validPath = SanitizeTftpSubpath(bootRoot, reqFile, resolvedFile);
        m_activeTftpWorkers.fetch_add(1);
        std::thread([this, cli, reqFile, resolvedFile, validPath, blkSize, hasBlkOpt, hasTsizeOpt, ipStrStr = std::string(ipStr)]() {
            struct WorkerGuard {
                std::atomic<int>& cnt;
                ~WorkerGuard() { cnt.fetch_sub(1); }
            } wGuard{m_activeTftpWorkers};
            SOCKET xfer = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
            if (xfer == INVALID_SOCKET) return;
            DWORD rcvTmo = 3000;
            setsockopt(xfer, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&rcvTmo), sizeof(rcvTmo));

            if (!validPath) {
                std::string errMsg = "File not found";
                std::vector<uint8_t> errPkt(5 + errMsg.size(), 0);
                errPkt[0] = 0; errPkt[1] = 5;
                errPkt[2] = 0; errPkt[3] = 1;
                std::memcpy(errPkt.data() + 4, errMsg.data(), errMsg.size());
                sendto(xfer, reinterpret_cast<const char*>(errPkt.data()), static_cast<int>(errPkt.size()), 0,
                       reinterpret_cast<const sockaddr*>(&cli), sizeof(cli));
                closesocket(xfer);
                PushPxeLog("TFTP 404 from " + ipStrStr + ": " + reqFile);
                return;
            }

            std::ifstream ifs(resolvedFile, std::ios::binary | std::ios::ate);
            if (!ifs.is_open()) {
                closesocket(xfer);
                return;
            }
            uint64_t totalSz = static_cast<uint64_t>(ifs.tellg());
            ifs.seekg(0, std::ios::beg);
            PushPxeLog("TFTP RRQ " + ipStrStr + " -> " + reqFile + " (" + std::to_string(totalSz) + " bytes)");

            auto waitAck = [&](uint16_t expectedBlk) -> bool {
                for (int slice = 0; slice < 15 && m_pxeRunning.load(); ++slice) {
                    fd_set rfds;
                    FD_ZERO(&rfds);
                    FD_SET(xfer, &rfds);
                    timeval tv{0, 200000};
                    int sel = select(0, &rfds, NULL, NULL, &tv);
                    if (sel < 0) return false;
                    if (sel == 0) continue;
                    uint8_t ack[64]{};
                    sockaddr_in from{};
                    int flen = sizeof(from);
                    int r = recvfrom(xfer, reinterpret_cast<char*>(ack), sizeof(ack), 0, reinterpret_cast<sockaddr*>(&from), &flen);
                    if (r >= 4 && ack[0] == 0 && ack[1] == 4) {
                        uint16_t gotBlk = static_cast<uint16_t>((ack[2] << 8) | ack[3]);
                        if (gotBlk == expectedBlk) return true;
                    }
                }
                return false;
            };

            if (hasBlkOpt || hasTsizeOpt) {
                std::vector<uint8_t> oack;
                oack.push_back(0); oack.push_back(6);
                if (hasBlkOpt) {
                    std::string k = "blksize";
                    std::string v = std::to_string(blkSize);
                    oack.insert(oack.end(), k.begin(), k.end()); oack.push_back(0);
                    oack.insert(oack.end(), v.begin(), v.end()); oack.push_back(0);
                }
                if (hasTsizeOpt) {
                    std::string k = "tsize";
                    std::string v = std::to_string(totalSz);
                    oack.insert(oack.end(), k.begin(), k.end()); oack.push_back(0);
                    oack.insert(oack.end(), v.begin(), v.end()); oack.push_back(0);
                }
                bool okAck0 = false;
                for (int tries = 0; tries < 3 && !okAck0 && m_pxeRunning.load(); ++tries) {
                    sendto(xfer, reinterpret_cast<const char*>(oack.data()), static_cast<int>(oack.size()), 0,
                           reinterpret_cast<const sockaddr*>(&cli), sizeof(cli));
                    okAck0 = waitAck(0);
                }
                if (!okAck0) {
                    closesocket(xfer);
                    return;
                }
            }

            std::vector<uint8_t> dataPkt(4 + blkSize);
            uint16_t block = 1;
            uint64_t remaining = totalSz;
            bool doneZeroTerm = false;

            while (m_pxeRunning.load() && (!doneZeroTerm)) {
                size_t chunk = static_cast<size_t>(std::min<uint64_t>(remaining, blkSize));
                if (chunk > 0) {
                    ifs.read(reinterpret_cast<char*>(dataPkt.data() + 4), static_cast<std::streamsize>(chunk));
                    chunk = static_cast<size_t>(ifs.gcount());
                }
                dataPkt[0] = 0; dataPkt[1] = 3;
                dataPkt[2] = static_cast<uint8_t>((block >> 8) & 0xFF);
                dataPkt[3] = static_cast<uint8_t>(block & 0xFF);

                bool acked = false;
                for (int tries = 0; tries < 4 && !acked && m_pxeRunning.load(); ++tries) {
                    sendto(xfer, reinterpret_cast<const char*>(dataPkt.data()), static_cast<int>(4 + chunk), 0,
                           reinterpret_cast<const sockaddr*>(&cli), sizeof(cli));
                    acked = waitAck(block);
                }
                if (!acked) break;

                m_pxeBytesServed += chunk;
                remaining -= chunk;
                ++block;
                if (chunk < blkSize) doneZeroTerm = true;
            }
            closesocket(xfer);
        }).detach();
    }
}

void SystemTools::PxeDhcpWorker() {
    SOCKET sock = static_cast<SOCKET>(m_pxeDhcpSocket);
    std::string bindIp, bootFile;
    {
        std::lock_guard<std::mutex> lock(m_pxeMutex);
        bindIp = m_pxeBindIp;
        bootFile = m_pxeBootFile;
    }

    while (m_pxeRunning.load()) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(sock, &fds);
        timeval tv{0, 200000};
        if (select(0, &fds, NULL, NULL, &tv) <= 0) continue;

        uint8_t pkt[1024]{};
        sockaddr_in cli{};
        int cliLen = sizeof(cli);
        int n = recvfrom(sock, reinterpret_cast<char*>(pkt), sizeof(pkt), 0, reinterpret_cast<sockaddr*>(&cli), &cliLen);
        if (n < 240 || pkt[0] != 1) continue; // BOOTREQUEST only

        if (pkt[236] != 99 || pkt[237] != 130 || pkt[238] != 83 || pkt[239] != 99) continue; // DHCP magic cookie

        uint8_t msgType = 1;
        int pos = 240;
        while (pos < n) {
            uint8_t opt = pkt[pos++];
            if (opt == 255) break;
            if (opt == 0) continue;
            if (pos >= n) break;
            uint8_t len = pkt[pos++];
            if (pos + len > n) break;
            if (opt == 53 && len >= 1) msgType = pkt[pos];
            pos += len;
        }
        if (msgType != 1 && msgType != 3) continue; // DISCOVER or REQUEST

        std::vector<uint8_t> reply(360, 0);
        std::memcpy(reply.data(), pkt, 236);
        reply[0] = 2; // BOOTREPLY

        char ipStr[INET_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET, &cli.sin_addr, ipStr, sizeof(ipStr));

        in_addr siaddr{};
        std::string srvIp = bindIp;
        if (srvIp == "0.0.0.0" || srvIp.empty()) {
            if (std::string(ipStr).rfind("127.", 0) == 0) {
                srvIp = "127.0.0.1";
            } else {
                srvIp = "127.0.0.1";
                auto adapters = GetNetworkAdapters();
                uint32_t cliNet = ntohl(cli.sin_addr.s_addr) & 0xFFFFFF00u;
                for (const auto& a : adapters) {
                    if (!a.isLoopback && a.ipAddress != "0.0.0.0") {
                        in_addr cand{};
                        if (inet_pton(AF_INET, a.ipAddress.c_str(), &cand) == 1) {
                            if (srvIp == "127.0.0.1") srvIp = a.ipAddress;
                            if ((ntohl(cand.s_addr) & 0xFFFFFF00u) == cliNet) {
                                srvIp = a.ipAddress;
                                break;
                            }
                        }
                    }
                }
            }
        }
        inet_pton(AF_INET, srvIp.c_str(), &siaddr);
        std::memcpy(reply.data() + 20, &siaddr, 4); // siaddr = TFTP next-server

        std::string cleanBoot = bootFile;
        if (cleanBoot.size() > 127) cleanBoot.resize(127);
        std::memcpy(reply.data() + 108, cleanBoot.data(), cleanBoot.size()); // file

        reply[236] = 99; reply[237] = 130; reply[238] = 83; reply[239] = 99;
        size_t o = 240;
        reply[o++] = 53; reply[o++] = 1; reply[o++] = (msgType == 1) ? 2 : 5; // DHCPOFFER / DHCPACK
        reply[o++] = 54; reply[o++] = 4; std::memcpy(reply.data() + o, &siaddr, 4); o += 4;
        const char* pxeStr = "PXEClient";
        reply[o++] = 60; reply[o++] = 9; std::memcpy(reply.data() + o, pxeStr, 9); o += 9;
        reply[o++] = 67; reply[o++] = static_cast<uint8_t>(cleanBoot.size());
        std::memcpy(reply.data() + o, cleanBoot.data(), cleanBoot.size()); o += cleanBoot.size();
        reply[o++] = 255;

        sendto(sock, reinterpret_cast<const char*>(reply.data()), static_cast<int>(o), 0,
               reinterpret_cast<const sockaddr*>(&cli), cliLen);
        m_pxeOffers++;

        PushPxeLog("ProxyDHCP Offer/Ack sent to " + std::string(ipStr) + " (" + cleanBoot + ")");
    }
}

ToolActionResult SystemTools::ConfigurePxeFirewallRules(int tftpPort, int dhcpPort) {
    std::ostringstream ps;
    ps << "netsh advfirewall firewall add rule name=\"PreserveData_PXE_TFTP\" dir=in action=allow protocol=UDP localport=" << tftpPort << "; "
       << "netsh advfirewall firewall add rule name=\"PreserveData_PXE_DHCP\" dir=in action=allow protocol=UDP localport=" << dhcpPort;
    ToolActionResult res = RunCommandScript(ExtData::Utf8ToWide(ps.str()), true, 25000);
    if (res.success) res.summary = "Opened Windows Firewall UDP ports " + std::to_string(tftpPort) + " & " + std::to_string(dhcpPort) + ".";
    AppendToolLog("PXEServer", res.summary + "\n" + res.consoleOutput);
    return res;
}

} // namespace PreserveData
#else
#include "../platform/posix/SystemToolsPosix.inc"
#endif
