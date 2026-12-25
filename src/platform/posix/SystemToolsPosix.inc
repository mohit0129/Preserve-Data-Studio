// POSIX (Linux & macOS) implementation of SystemTools.

#include "../../engine/SystemTools.hpp"
#include "../../engine/ActivityLog.hpp"
#include "../../engine/AppSettings.hpp"
#include "../../engine/Catalog.hpp"
#include "../../engine/Compressor.hpp"
#include "../../engine/CryptoHash.hpp"
#include "../../engine/ExtData.hpp"
#include "../../engine/PlatformCompat.hpp"
#include "../../engine/SystemImageEngine.hpp"
#include "../../engine/TaskScheduler.hpp"

#include "../../../third_party/json/json.hpp"

#include <algorithm>
#include <arpa/inet.h>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <functional>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <openssl/rand.h>
#include <set>
#include <sstream>
#include <sys/socket.h>
#include <unistd.h>

namespace PreserveData {

namespace {

std::vector<MountedImageInfo> g_mounts;
std::mutex g_mountMutex;

std::string RunPosixCmd(const std::string& cmd, int& outExit) {
    FILE* fp = popen(cmd.c_str(), "r");
    if (!fp) {
        outExit = -1;
        return {};
    }
    std::string out;
    char buf[4096];
    while (size_t n = fread(buf, 1, sizeof(buf), fp)) out.append(buf, n);
    outExit = pclose(fp);
    return out;
}

bool ShredFilePosix(const std::filesystem::path& path, int passes) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) || !std::filesystem::is_regular_file(path, ec)) {
        return false;
    }
    uint64_t fSize = std::filesystem::file_size(path, ec);
    int actualPasses = std::max(1, std::min(passes, 7));
    std::vector<uint8_t> buf(65536);

    for (int p = 0; p < actualPasses; ++p) {
        std::fstream f(path, std::ios::binary | std::ios::in | std::ios::out);
        if (!f.is_open()) return false;
        uint64_t rem = fSize;
        while (rem > 0) {
            size_t step = static_cast<size_t>(std::min<uint64_t>(rem, buf.size()));
            if (p + 1 == actualPasses) std::fill(buf.begin(), buf.begin() + step, 0);
            else RAND_bytes(buf.data(), static_cast<int>(step));
            f.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(step));
            rem -= step;
        }
        f.flush();
    }
    return std::filesystem::remove(path, ec);
}

} // namespace

SystemTools& SystemTools::Instance() {
    static SystemTools inst;
    return inst;
}

SystemTools::~SystemTools() {
    StopPxeServer();
    m_asyncProgress.cancelRequested = true;
    if (m_wipeThread.joinable()) m_wipeThread.join();
}

bool SystemTools::IsProcessElevated() {
    return Platform::IsProcessElevated();
}

std::string SystemTools::GetToolLogsDirectory() {
    auto dir = Platform::GetAppDataDirectory() / "logs";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir.string();
}

void SystemTools::AppendToolLog(const std::string& category, const std::string& message) {
    auto path = std::filesystem::path(GetToolLogsDirectory()) / "tools.log";
    std::ofstream out(path, std::ios::app);
    if (!out.is_open()) return;
    out << "[" << Catalog::GetCurrentTimestampIso() << "] [" << category << "] " << message << "\n";
}

std::string SystemTools::ReadToolLogText(size_t maxLines) {
    auto path = std::filesystem::path(GetToolLogsDirectory()) / "tools.log";
    std::ifstream in(path);
    if (!in.is_open()) return "No tool logs recorded yet.";
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) lines.push_back(std::move(line));
    size_t start = lines.size() > maxLines ? (lines.size() - maxLines) : 0;
    std::ostringstream oss;
    for (size_t i = start; i < lines.size(); ++i) oss << lines[i] << "\n";
    return oss.str();
}

std::string SystemTools::ReadDiagnosticsLogText(size_t) {
    return ReadToolLogText(400);
}

bool SystemTools::ClearToolLogs() {
    std::error_code ec;
    std::filesystem::remove(std::filesystem::path(GetToolLogsDirectory()) / "tools.log", ec);
    return !ec;
}

bool SystemTools::ExportCombinedLogs(const std::filesystem::path& destPath) {
    std::ofstream out(destPath, std::ios::binary | std::ios::trunc);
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
                << " | Size: " << ev.originalBytes << " -> " << ev.compressedBytes << "\n";
        }
    }
    return out.good();
}

BootMenuStatus SystemTools::QueryWinREAndBootStatus(bool) {
    BootMenuStatus st;
    st.isElevated = IsProcessElevated();
    st.querySucceeded = false;
#ifdef __APPLE__
    st.rawOutput = "macOS uses Apple Startup Manager / RecoveryOS (Windows BCD is not applicable).";
#else
    int rc = 0;
    st.rawOutput = RunPosixCmd("grep -E '^menuentry ' /boot/grub/grub.cfg 2>/dev/null || echo 'GRUB config not readable (requires root or non-GRUB bootloader).'", rc);
    st.querySucceeded = (rc == 0);
#endif
    return st;
}

namespace {

std::string IsoSafeUpper(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

std::u16string Utf8ToUtf16(const std::string& s) {
    std::u16string out;
    size_t i = 0;
    while (i < s.size()) {
        uint8_t b0 = static_cast<uint8_t>(s[i]);
        uint32_t cp = 0;
        if (b0 < 0x80) {
            cp = b0;
            i += 1;
        } else if ((b0 & 0xE0) == 0xC0 && i + 1 < s.size()) {
            cp = ((b0 & 0x1Fu) << 6) | (static_cast<uint8_t>(s[i + 1]) & 0x3Fu);
            i += 2;
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < s.size()) {
            cp = ((b0 & 0x0Fu) << 12) |
                 ((static_cast<uint8_t>(s[i + 1]) & 0x3Fu) << 6) |
                 (static_cast<uint8_t>(s[i + 2]) & 0x3Fu);
            i += 3;
        } else if ((b0 & 0xF8) == 0xF0 && i + 3 < s.size()) {
            cp = ((b0 & 0x07u) << 18) |
                 ((static_cast<uint8_t>(s[i + 1]) & 0x3Fu) << 12) |
                 ((static_cast<uint8_t>(s[i + 2]) & 0x3Fu) << 6) |
                 (static_cast<uint8_t>(s[i + 3]) & 0x3Fu);
            i += 4;
        } else {
            cp = '_';
            i += 1;
        }
        if (cp <= 0xFFFFu) {
            out.push_back(static_cast<char16_t>(cp));
        } else if (cp <= 0x10FFFFu) {
            cp -= 0x10000u;
            out.push_back(static_cast<char16_t>(0xD800u + (cp >> 10)));
            out.push_back(static_cast<char16_t>(0xDC00u + (cp & 0x3FFu)));
        }
    }
    return out;
}

void IsoWriteU16LE(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
}

void IsoWriteU16BE(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[1] = static_cast<uint8_t>(v & 0xFF);
}

void IsoWriteU16Both(uint8_t* p, uint16_t v) {
    IsoWriteU16LE(p, v);
    IsoWriteU16BE(p + 2, v);
}

void IsoWriteU32LE(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}

void IsoWriteU32BE(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>((v >> 24) & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[3] = static_cast<uint8_t>(v & 0xFF);
}

void IsoWriteU32Both(uint8_t* p, uint32_t v) {
    IsoWriteU32LE(p, v);
    IsoWriteU32BE(p + 4, v);
}

void IsoFillDate7(uint8_t* p) {
    std::time_t now = std::time(nullptr);
    std::tm tmVal{};
    localtime_r(&now, &tmVal);
    p[0] = static_cast<uint8_t>(tmVal.tm_year);
    p[1] = static_cast<uint8_t>(tmVal.tm_mon + 1);
    p[2] = static_cast<uint8_t>(tmVal.tm_mday);
    p[3] = static_cast<uint8_t>(tmVal.tm_hour);
    p[4] = static_cast<uint8_t>(tmVal.tm_min);
    p[5] = static_cast<uint8_t>(tmVal.tm_sec);
    p[6] = 0;
}

std::string IsoMakeIdent(const std::string& raw, bool isDir, std::set<std::string>& used) {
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

std::string IsoMakeJolietIdentBytes(const std::string& rawUtf8, bool isDir, std::set<std::u16string>& used) {
    std::u16string w = Utf8ToUtf16(rawUtf8);
    if (w.empty()) w = isDir ? u"Dir" : u"File";
    for (char16_t& wc : w) {
        if (wc < 32 || wc == u'\\' || wc == u'/' || wc == u':' || wc == u'*' ||
            wc == u'?' || wc == u'"' || wc == u'<' || wc == u'>' || wc == u'|') {
            wc = u'_';
        }
    }
    std::u16string cand;
    if (isDir) {
        if (w.size() > 62) w.resize(62);
        cand = w;
        int n = 1;
        while (used.count(cand)) {
            std::u16string sfx = Utf8ToUtf16("_" + std::to_string(n++));
            size_t maxLen = (62 > sfx.size()) ? (62 - sfx.size()) : 1;
            cand = w.substr(0, maxLen) + sfx;
        }
        used.insert(cand);
    } else {
        size_t dot = w.rfind(u'.');
        std::u16string stem = (dot == std::u16string::npos) ? w : w.substr(0, dot);
        std::u16string ext = (dot == std::u16string::npos) ? u"" : w.substr(dot);
        if (ext.size() > 16) ext.resize(16);
        if (stem.empty()) stem = u"File";
        if (stem.size() + ext.size() > 62) stem.resize(62 - ext.size());
        cand = stem + ext;
        int n = 1;
        while (used.count(cand)) {
            std::u16string sfx = Utf8ToUtf16("_" + std::to_string(n++));
            size_t maxStem = (62 > ext.size() + sfx.size()) ? (62 - ext.size() - sfx.size()) : 1;
            cand = stem.substr(0, maxStem) + sfx + ext;
        }
        used.insert(cand);
        cand += u";1";
    }
    std::string be;
    be.reserve(cand.size() * 2);
    for (char16_t wc : cand) {
        be.push_back(static_cast<char>((wc >> 8) & 0xFF));
        be.push_back(static_cast<char>(wc & 0xFF));
    }
    return be;
}

void IsoFillJolietPaddedField(uint8_t* dst, size_t byteLen, const std::string& utf8) {
    std::u16string w = Utf8ToUtf16(utf8);
    size_t maxChars = byteLen / 2;
    for (size_t i = 0; i < maxChars; ++i) {
        char16_t wc = (i < w.size()) ? w[i] : u' ';
        dst[i * 2] = static_cast<uint8_t>((wc >> 8) & 0xFF);
        dst[i * 2 + 1] = static_cast<uint8_t>(wc & 0xFF);
    }
}

void IsoAppendRecord(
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
    IsoWriteU32Both(r + 2, extentLba);
    IsoWriteU32Both(r + 10, dataLen);
    IsoFillDate7(r + 18);
    r[25] = isDir ? 0x02 : 0x00;
    r[26] = 0;
    r[27] = 0;
    IsoWriteU16Both(r + 28, 1);
    r[32] = idLen;
    std::memcpy(r + 33, ident.data(), idLen);
}

} // namespace

bool SystemTools::BuildIso9660Image(const std::filesystem::path& sourceDir, const std::filesystem::path& outIsoPath, const std::string& volumeLabel, std::string& outError) {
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
    dirs[0].nameIdent = std::string(1, '\x00');
    dirs[0].jolietNameBytes = std::string(1, '\x00');

    std::function<bool(uint16_t, const std::filesystem::path&)> collectDir =
        [&](uint16_t dirIdx, const std::filesystem::path& diskDir) -> bool {
            std::set<std::string> usedNames;
            std::set<std::u16string> usedJoliet;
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
                std::string u8 = fp.filename().string();
                IsoFile f;
                f.diskPath = fp;
                f.isoIdent = IsoMakeIdent(u8, false, usedNames);
                f.jolietIdentBytes = IsoMakeJolietIdentBytes(u8, false, usedJoliet);
                f.size = static_cast<uint32_t>(fz);
                dirs[dirIdx].files.push_back(std::move(f));
            }
            for (const auto& dp : subDirs) {
                if (dirs.size() >= 65530) {
                    outError = "Too many directories for ISO-9660 path table.";
                    return false;
                }
                std::string u8 = dp.filename().string();
                IsoDir sub;
                sub.selfIndex = static_cast<uint16_t>(dirs.size() + 1);
                sub.parentIndex = dirs[dirIdx].selfIndex;
                sub.nameIdent = IsoMakeIdent(u8, true, usedNames);
                sub.jolietNameBytes = IsoMakeJolietIdentBytes(u8, true, usedJoliet);
                uint16_t childVecIdx = static_cast<uint16_t>(dirs.size());
                dirs.push_back(std::move(sub));
                dirs[dirIdx].childDirs.push_back(childVecIdx);
            }
            for (size_t i = 0; i < subDirs.size(); ++i) {
                if (!collectDir(dirs[dirIdx].childDirs[i], subDirs[i])) return false;
            }
            return true;
        };

    if (!collectDir(0, sourceDir)) return false;

    std::vector<uint32_t> dirSizes(dirs.size(), 2048);
    std::vector<uint32_t> jolietDirSizes(dirs.size(), 2048);
    for (size_t di = 0; di < dirs.size(); ++di) {
        auto& d = dirs[di];
        d.rawRecords.clear();
        IsoAppendRecord(d.rawRecords, std::string(1, '\x00'), 0, 2048, true);
        IsoAppendRecord(d.rawRecords, std::string(1, '\x01'), 0, 2048, true);
        for (uint16_t cIdx : d.childDirs) IsoAppendRecord(d.rawRecords, dirs[cIdx].nameIdent, 0, 2048, true);
        for (const auto& f : d.files) IsoAppendRecord(d.rawRecords, f.isoIdent, 0, f.size, false);
        size_t padded = ((d.rawRecords.size() + 2047) / 2048) * 2048;
        if (padded == 0) padded = 2048;
        dirSizes[di] = static_cast<uint32_t>(padded);
        d.rawRecords.resize(padded, 0);

        d.jolietRawRecords.clear();
        IsoAppendRecord(d.jolietRawRecords, std::string(1, '\x00'), 0, 2048, true);
        IsoAppendRecord(d.jolietRawRecords, std::string(1, '\x01'), 0, 2048, true);
        for (uint16_t cIdx : d.childDirs) IsoAppendRecord(d.jolietRawRecords, dirs[cIdx].jolietNameBytes, 0, 2048, true);
        for (const auto& f : d.files) IsoAppendRecord(d.jolietRawRecords, f.jolietIdentBytes, 0, f.size, false);
        size_t jPadded = ((d.jolietRawRecords.size() + 2047) / 2048) * 2048;
        if (jPadded == 0) jPadded = 2048;
        jolietDirSizes[di] = static_cast<uint32_t>(jPadded);
        d.jolietRawRecords.resize(jPadded, 0);
    }

    std::vector<uint8_t> pathTableL, pathTableM, jPathTableL, jPathTableM;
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
            pathTableL[off] = nameLen;
            IsoWriteU32LE(pathTableL.data() + off + 2, d.startLba);
            IsoWriteU16LE(pathTableL.data() + off + 6, d.parentIndex);
            std::memcpy(pathTableL.data() + off + 8, d.nameIdent.data(), nameLen);
            pathTableM[off] = nameLen;
            IsoWriteU32BE(pathTableM.data() + off + 2, d.startLba);
            IsoWriteU16BE(pathTableM.data() + off + 6, d.parentIndex);
            std::memcpy(pathTableM.data() + off + 8, d.nameIdent.data(), nameLen);

            uint8_t jNameLen = static_cast<uint8_t>(d.jolietNameBytes.size());
            size_t jRecLen = 8 + jNameLen + (jNameLen % 2);
            size_t jOff = jPathTableL.size();
            jPathTableL.resize(jOff + jRecLen, 0);
            jPathTableM.resize(jOff + jRecLen, 0);
            jPathTableL[jOff] = jNameLen;
            IsoWriteU32LE(jPathTableL.data() + jOff + 2, d.jolietStartLba);
            IsoWriteU16LE(jPathTableL.data() + jOff + 6, d.parentIndex);
            std::memcpy(jPathTableL.data() + jOff + 8, d.jolietNameBytes.data(), jNameLen);
            jPathTableM[jOff] = jNameLen;
            IsoWriteU32BE(jPathTableM.data() + jOff + 2, d.jolietStartLba);
            IsoWriteU16BE(jPathTableM.data() + jOff + 6, d.parentIndex);
            std::memcpy(jPathTableM.data() + jOff + 8, d.jolietNameBytes.data(), jNameLen);
        }
    };
    buildPathTables();

    uint32_t ptSectors = std::max<uint32_t>(1, static_cast<uint32_t>((pathTableL.size() + 2047) / 2048));
    uint32_t jPtSectors = std::max<uint32_t>(1, static_cast<uint32_t>((jPathTableL.size() + 2047) / 2048));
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

    buildPathTables();
    for (size_t di = 0; di < dirs.size(); ++di) {
        auto& d = dirs[di];
        d.rawRecords.clear();
        IsoAppendRecord(d.rawRecords, std::string(1, '\x00'), d.startLba, dirSizes[di], true);
        IsoAppendRecord(d.rawRecords, std::string(1, '\x01'), dirs[d.parentIndex - 1].startLba, dirSizes[d.parentIndex - 1], true);
        for (uint16_t cIdx : d.childDirs) IsoAppendRecord(d.rawRecords, dirs[cIdx].nameIdent, dirs[cIdx].startLba, dirSizes[cIdx], true);
        for (const auto& f : d.files) IsoAppendRecord(d.rawRecords, f.isoIdent, f.startLba, f.size, false);
        d.rawRecords.resize(dirSizes[di], 0);

        d.jolietRawRecords.clear();
        IsoAppendRecord(d.jolietRawRecords, std::string(1, '\x00'), d.jolietStartLba, jolietDirSizes[di], true);
        IsoAppendRecord(d.jolietRawRecords, std::string(1, '\x01'), dirs[d.parentIndex - 1].jolietStartLba, jolietDirSizes[d.parentIndex - 1], true);
        for (uint16_t cIdx : d.childDirs) IsoAppendRecord(d.jolietRawRecords, dirs[cIdx].jolietNameBytes, dirs[cIdx].jolietStartLba, jolietDirSizes[cIdx], true);
        for (const auto& f : d.files) IsoAppendRecord(d.jolietRawRecords, f.jolietIdentBytes, f.startLba, f.size, false);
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
    iso.write(reinterpret_cast<const char*>(zeros.data()), 32768);

    std::vector<uint8_t> pvd(2048, 0);
    pvd[0] = 1;
    std::memcpy(pvd.data() + 1, "CD001", 5);
    pvd[6] = 1;
    std::memset(pvd.data() + 8, ' ', 32);
#ifdef __APPLE__
    std::memcpy(pvd.data() + 8, "MACOS", 5);
#else
    std::memcpy(pvd.data() + 8, "LINUX", 5);
#endif
    std::memset(pvd.data() + 40, ' ', 32);
    std::string cleanLabel = IsoSafeUpper(volumeLabel.empty() ? "PRESERVE_RESCUE" : volumeLabel);
    if (cleanLabel.size() > 32) cleanLabel.resize(32);
    std::memcpy(pvd.data() + 40, cleanLabel.data(), cleanLabel.size());
    IsoWriteU32Both(pvd.data() + 80, totalVolumeSectors);
    IsoWriteU16Both(pvd.data() + 120, 1);
    IsoWriteU16Both(pvd.data() + 124, 1);
    IsoWriteU16Both(pvd.data() + 128, 2048);
    IsoWriteU32Both(pvd.data() + 132, static_cast<uint32_t>(pathTableL.size()));
    IsoWriteU32LE(pvd.data() + 140, ptLLba);
    IsoWriteU32BE(pvd.data() + 148, ptMLba);
    pvd[156] = 34;
    IsoWriteU32Both(pvd.data() + 156 + 2, dirs[0].startLba);
    IsoWriteU32Both(pvd.data() + 156 + 10, static_cast<uint32_t>(dirs[0].rawRecords.size()));
    IsoFillDate7(pvd.data() + 156 + 18);
    pvd[156 + 25] = 0x02;
    IsoWriteU16Both(pvd.data() + 156 + 28, 1);
    pvd[156 + 32] = 1;
    pvd[881] = 1;
    iso.write(reinterpret_cast<const char*>(pvd.data()), 2048);

    std::vector<uint8_t> svd(2048, 0);
    svd[0] = 2;
    std::memcpy(svd.data() + 1, "CD001", 5);
    svd[6] = 1;
#ifdef __APPLE__
    IsoFillJolietPaddedField(svd.data() + 8, 32, "MACOS");
#else
    IsoFillJolietPaddedField(svd.data() + 8, 32, "LINUX");
#endif
    IsoFillJolietPaddedField(svd.data() + 40, 32, volumeLabel.empty() ? "Preserve Rescue" : volumeLabel);
    IsoWriteU32Both(svd.data() + 80, totalVolumeSectors);
    svd[88] = 0x25;
    svd[89] = 0x2F;
    svd[90] = 0x45;
    IsoWriteU16Both(svd.data() + 120, 1);
    IsoWriteU16Both(svd.data() + 124, 1);
    IsoWriteU16Both(svd.data() + 128, 2048);
    IsoWriteU32Both(svd.data() + 132, static_cast<uint32_t>(jPathTableL.size()));
    IsoWriteU32LE(svd.data() + 140, jPtLLba);
    IsoWriteU32BE(svd.data() + 148, jPtMLba);
    svd[156] = 34;
    IsoWriteU32Both(svd.data() + 156 + 2, dirs[0].jolietStartLba);
    IsoWriteU32Both(svd.data() + 156 + 10, static_cast<uint32_t>(dirs[0].jolietRawRecords.size()));
    IsoFillDate7(svd.data() + 156 + 18);
    svd[156 + 25] = 0x02;
    IsoWriteU16Both(svd.data() + 156 + 28, 1);
    svd[156 + 32] = 1;
    svd[881] = 1;
    iso.write(reinterpret_cast<const char*>(svd.data()), 2048);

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
                outError = "Failed reading file for ISO: " + f.diskPath.string();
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

ToolActionResult SystemTools::CreateEmergencyMedia(const std::filesystem::path& appExeDir, const std::filesystem::path& targetPath, bool asIsoImage, bool) {
    ToolActionResult res;
    std::error_code ec;
    auto stage = Platform::GetAppDataDirectory() / "rescue_stage";
    std::filesystem::remove_all(stage, ec);
    std::filesystem::create_directories(stage, ec);
    std::ofstream info(stage / "README.txt");
    info << "Preserve Data Studio Rescue Media\nSource: " << appExeDir.string() << "\n";
    info.close();

    if (asIsoImage) {
        std::string err;
        res.success = BuildIso9660Image(stage, targetPath, "PRESERVE_RESCUE", err);
        res.summary = res.success ? ("Created rescue ISO: " + targetPath.string()) : err;
        res.outputPath = targetPath.string();
    } else {
        std::filesystem::create_directories(targetPath, ec);
        std::filesystem::copy(stage, targetPath, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
        res.success = !ec;
        res.summary = res.success ? ("Created portable rescue folder: " + targetPath.string()) : ec.message();
        res.outputPath = targetPath.string();
    }
    std::filesystem::remove_all(stage, ec);
    AppendToolLog("EmergencyMedia", res.summary);
    return res;
}

ToolActionResult SystemTools::AddRecoveryBootEntry(const std::string&, int, const std::filesystem::path&) {
    return {false, IsProcessElevated(), false, -1, "Windows BCD boot menu editing is not supported on Linux/macOS.", "", "", 0, 0};
}

ToolActionResult SystemTools::RemoveBootEntry(const std::string&, const std::filesystem::path&) {
    return {false, IsProcessElevated(), false, -1, "Windows BCD boot menu editing is not supported on Linux/macOS.", "", "", 0, 0};
}

ToolActionResult SystemTools::ExportTasksToFile(TaskScheduler* scheduler, const std::filesystem::path& destPath, const std::vector<std::string>& profileIds) {
    ToolActionResult res;
    if (!scheduler) {
        res.summary = "Scheduler unavailable.";
        return res;
    }
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& p : scheduler->GetProfiles()) {
        if (!profileIds.empty() && std::find(profileIds.begin(), profileIds.end(), p.id) == profileIds.end()) continue;
        arr.push_back({
            {"id", p.id}, {"name", p.name}, {"sourcePaths", p.sourcePaths},
            {"destinationDirectory", p.destinationDirectory},
            {"backupType", BackupTypeToString(p.backupType)},
            {"compressionLevel", static_cast<int>(p.compressionLevel)},
            {"excludePatterns", p.excludePatterns},
            {"enableEncryption", p.enableEncryption},
            {"scheduleEnabled", p.scheduleEnabled},
            {"scheduleIntervalMinutes", p.scheduleIntervalMinutes},
        });
    }
    std::ofstream out(destPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) {
        res.summary = "Could not write tasks export file.";
        return res;
    }
    out << arr.dump(2);
    res.success = true;
    res.itemsProcessed = arr.size();
    res.outputPath = destPath.string();
    res.summary = "Exported " + std::to_string(arr.size()) + " profile(s).";
    return res;
}

std::string SystemTools::InspectTasksFileJson(const std::filesystem::path& srcPath) {
    std::ifstream in(srcPath);
    if (!in.is_open()) return "[]";
    auto j = nlohmann::json::parse(in, nullptr, false);
    return j.is_array() ? j.dump() : "[]";
}

ToolActionResult SystemTools::ImportTasksFromFile(TaskScheduler* scheduler, const std::filesystem::path& srcPath, bool overwriteExisting) {
    ToolActionResult res;
    if (!scheduler) {
        res.summary = "Scheduler unavailable.";
        return res;
    }
    std::ifstream in(srcPath);
    auto j = nlohmann::json::parse(in, nullptr, false);
    if (!j.is_array()) {
        res.summary = "Invalid tasks JSON file.";
        return res;
    }
    size_t count = 0;
    for (const auto& pj : j) {
        if (!pj.is_object()) continue;
        BackupProfile p;
        p.id = pj.value("id", "IMP_" + std::to_string(count));
        BackupProfile existing;
        if (!overwriteExisting && scheduler->GetProfile(p.id, existing)) continue;
        p.name = pj.value("name", "Imported Task");
        p.sourcePaths = pj.value("sourcePaths", std::vector<std::string>{});
        p.destinationDirectory = pj.value("destinationDirectory", "");
        p.backupType = StringToBackupType(pj.value("backupType", "Full"));
        p.compressionLevel = static_cast<CompressionLevel>(pj.value("compressionLevel", 2));
        p.excludePatterns = pj.value("excludePatterns", std::vector<std::string>{});
        p.enableEncryption = pj.value("enableEncryption", false);
        p.scheduleEnabled = pj.value("scheduleEnabled", false);
        p.scheduleIntervalMinutes = pj.value("scheduleIntervalMinutes", 60);
        scheduler->AddOrUpdateProfile(p);
        count++;
    }
    res.success = true;
    res.itemsProcessed = count;
    res.summary = "Imported " + std::to_string(count) + " profile(s).";
    return res;
}

std::vector<std::string> SystemTools::GetAvailableDriveLetters() {
    return {"/tmp/pds_mount_1", "/tmp/pds_mount_2", "/tmp/pds_mount_3"};
}

std::vector<MountedImageInfo> SystemTools::ListMountedArchives() {
    std::lock_guard<std::mutex> lk(g_mountMutex);
    return g_mounts;
}

ToolActionResult SystemTools::MountArchive(const std::filesystem::path& archivePath, const std::string& mountPoint, const std::string& password) {
    ToolActionResult res;
    std::filesystem::path target = mountPoint.empty() ? (Platform::GetAppDataDirectory() / "mounts" / archivePath.stem()) : std::filesystem::path(mountPoint);
    std::error_code ec;
    std::filesystem::create_directories(target, ec);
    ArchiveExtractOptions opts;
    opts.password = password;
    opts.verifyIntegrity = true;
    if (!Compressor::ExtractArchiveEx(archivePath, target, {}, opts)) {
        res.summary = "Failed to mount/extract archive for browsing.";
        return res;
    }
    MountedImageInfo mi;
    mi.id = Catalog::GenerateBackupId();
    mi.driveLetter = target.string();
    mi.archivePath = archivePath.string();
    mi.backingDir = target.string();
    mi.mountedAtIso = Catalog::GetCurrentTimestampIso();
    mi.fileCount = opts.outFilesRestored;
    mi.totalBytes = opts.outBytesRestored;
    mi.isActiveInOs = true;
    {
        std::lock_guard<std::mutex> lk(g_mountMutex);
        g_mounts.push_back(mi);
    }
    res.success = true;
    res.outputPath = target.string();
    res.summary = "Mounted archive at " + target.string();
    return res;
}

ToolActionResult SystemTools::UnmountArchive(const std::string& idOrPath) {
    ToolActionResult res;
    std::lock_guard<std::mutex> lk(g_mountMutex);
    auto it = std::find_if(g_mounts.begin(), g_mounts.end(), [&](const MountedImageInfo& m) {
        return m.id == idOrPath || m.driveLetter == idOrPath;
    });
    if (it == g_mounts.end()) {
        res.summary = "Mount point not found.";
        return res;
    }
    std::error_code ec;
    std::filesystem::remove_all(it->backingDir, ec);
    g_mounts.erase(it);
    res.success = true;
    res.summary = "Unmounted archive.";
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
    bool
) {
    ToolActionResult res;
    if (inputArchives.empty()) {
        res.summary = "Select at least one archive to merge.";
        return res;
    }
    if (outputArchivePath.empty()) {
        res.summary = "Specify a valid output archive path.";
        return res;
    }
    std::error_code ec;
    auto outCanon = std::filesystem::weakly_canonical(outputArchivePath, ec);
    const std::string outKey = (outCanon.empty() ? outputArchivePath : outCanon).string();
    for (const auto& inp : inputArchives) {
        auto inCanon = std::filesystem::weakly_canonical(inp, ec);
        if ((inCanon.empty() ? inp : inCanon).string() == outKey) {
            res.summary = "Output merged archive path cannot overwrite one of the input archives.";
            return res;
        }
    }
    auto stage = Platform::GetAppDataDirectory() / ("merge_stage_" + Catalog::GenerateBackupId());
    std::filesystem::create_directories(stage, ec);

    for (size_t i = 0; i < inputArchives.size(); ++i) {
        ArchiveExtractOptions dopts;
        dopts.password = i < passwords.size() ? passwords[i] : "";
        if (!Compressor::ExtractArchiveEx(inputArchives[i], stage, {}, dopts)) {
            std::filesystem::remove_all(stage, ec);
            res.summary = "Failed extracting input archive: " + inputArchives[i].filename().string();
            return res;
        }
    }

    std::vector<std::pair<std::string, std::filesystem::path>> files;
    BackupManifest manifest;
    manifest.backupId = Catalog::GenerateBackupId();
    manifest.profileName = profileName.empty() ? "Merged Archive" : profileName;
    manifest.timestampIso = Catalog::GetCurrentTimestampIso();
    manifest.backupType = BackupType::Full;
    manifest.compressionLevel = static_cast<CompressionLevel>(std::clamp(compressionLevel, 0, 4));
    for (const auto& entry : std::filesystem::recursive_directory_iterator(stage, ec)) {
        if (ec) { ec.clear(); continue; }
        if (!entry.is_regular_file(ec)) continue;
        std::string rel = std::filesystem::relative(entry.path(), stage, ec).string();
        std::replace(rel.begin(), rel.end(), '\\', '/');
        FileEntry fe;
        fe.relativePath = rel;
        fe.fileSize = entry.file_size(ec);
        fe.sha256 = CryptoHash::ComputeFileSHA256(entry.path());
        fe.isNew = true;
        fe.isDeleted = false;
        fe.isModified = false;
        manifest.totalOriginalBytes += fe.fileSize;
        manifest.files.push_back(std::move(fe));
        files.emplace_back(rel, entry.path());
    }
    manifest.timestampEpoch = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    manifest.isEncrypted = enableEncryption && !outputPassword.empty();

    ArchiveCreateOptions copts;
    copts.level = manifest.compressionLevel;
    copts.encryptionPassword = enableEncryption ? outputPassword : "";
    if (outputArchivePath.has_parent_path()) {
        std::filesystem::create_directories(outputArchivePath.parent_path(), ec);
    }
    if (!Compressor::CreateArchiveEx(outputArchivePath, files, copts, manifest)) {
        std::filesystem::remove_all(stage, ec);
        res.summary = "Failed creating merged archive.";
        return res;
    }
    std::filesystem::remove_all(stage, ec);
    res.success = true;
    res.itemsProcessed = manifest.files.size();
    res.bytesProcessed = std::filesystem::file_size(outputArchivePath, ec);
    res.outputPath = outputArchivePath.string();
    res.summary = "Merged " + std::to_string(inputArchives.size()) + " archive(s) cleanly.";
    return res;
}

std::vector<ArchiveCatalogItem> SystemTools::ScanArchiveCatalog(const std::vector<std::filesystem::path>& directories) {
    std::vector<ArchiveCatalogItem> out;
    std::error_code ec;
    for (const auto& dir : directories) {
        if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(dir, std::filesystem::directory_options::skip_permission_denied, ec)) {
            if (ec) { ec.clear(); continue; }
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (ext != ".pdi" && ext != ".zip" && ext != ".pvault") continue;
            ArchiveCatalogItem item;
            item.archivePath = entry.path().string();
            item.fileName = entry.path().filename().string();
            item.fileSize = entry.file_size(ec);
            item.isEncrypted = CryptoHash::DetectEncryptionFormat(entry.path()) != EncryptedFormat::None;
            item.formatLabel = item.isEncrypted ? "PDCRYPT02" : (ext == ".zip" ? "ZIP" : "PDSIMG");
            out.push_back(std::move(item));
        }
    }
    return out;
}

ToolActionResult SystemTools::DeleteArchive(const std::filesystem::path& archivePath, bool permanentShred) {
    ToolActionResult res;
    std::error_code ec;
    if (permanentShred) {
        res.success = ShredFilePosix(archivePath, 3);
    } else {
        res.success = std::filesystem::remove(archivePath, ec);
    }
    res.summary = res.success ? (permanentShred ? "Securely shredded archive." : "Deleted archive.") : "Failed to delete archive.";
    return res;
}

ToolActionResult SystemTools::MigrateVaultDirectory(const std::filesystem::path& oldDir, const std::filesystem::path& newDir, bool moveFiles) {
    ToolActionResult res;
    std::error_code ec;
    std::filesystem::create_directories(newDir, ec);
    bool sameDir = false;
    if (std::filesystem::exists(oldDir, ec) && std::filesystem::exists(newDir, ec)) {
        sameDir = std::filesystem::equivalent(oldDir, newDir, ec);
        ec.clear();
    }
    if (!sameDir) {
        auto oldCanon = std::filesystem::weakly_canonical(oldDir, ec);
        auto newCanon = std::filesystem::weakly_canonical(newDir, ec);
        sameDir = !oldCanon.empty() && oldCanon == newCanon;
    }
    size_t moved = 0;
    if (!sameDir && moveFiles && std::filesystem::exists(oldDir, ec)) {
        for (const auto& e : std::filesystem::directory_iterator(oldDir, ec)) {
            auto dst = newDir / e.path().filename();
            std::filesystem::copy(e.path(), dst, std::filesystem::copy_options::recursive | std::filesystem::copy_options::overwrite_existing, ec);
            if (!ec) {
                std::filesystem::remove_all(e.path(), ec);
                moved++;
            }
        }
    }
    AppSettings::Instance().SetDestinationDirectory(newDir.string());
    res.success = true;
    res.itemsProcessed = moved;
    res.outputPath = newDir.string();
    res.summary = sameDir
        ? ("Vault path already points to " + newDir.string())
        : ("Vault path updated to " + newDir.string());
    return res;
}

ToolActionResult SystemTools::BatchUpdateProfileDestinations(TaskScheduler* scheduler, const std::vector<std::string>& profileIds, const std::filesystem::path& newDest) {
    ToolActionResult res;
    if (!scheduler) {
        res.summary = "Scheduler unavailable.";
        return res;
    }
    size_t updated = 0;
    for (auto p : scheduler->GetProfiles()) {
        if (!profileIds.empty() && std::find(profileIds.begin(), profileIds.end(), p.id) == profileIds.end()) continue;
        p.destinationDirectory = newDest.string();
        scheduler->AddOrUpdateProfile(p);
        updated++;
    }
    res.success = true;
    res.itemsProcessed = updated;
    res.summary = "Updated " + std::to_string(updated) + " profile(s).";
    return res;
}

uint64_t SystemTools::MeasureTempCacheBytes() {
    uint64_t total = 0;
    std::error_code ec;
    auto stage = Platform::GetAppDataDirectory() / "mounts";
    if (!std::filesystem::exists(stage, ec)) return 0;
    for (const auto& e : std::filesystem::recursive_directory_iterator(stage, ec)) {
        if (e.is_regular_file(ec)) total += e.file_size(ec);
    }
    return total;
}

ToolActionResult SystemTools::CleanOrphanTempCache() {
    ToolActionResult res;
    std::error_code ec;
    auto stage = Platform::GetAppDataDirectory() / "mounts";
    res.bytesProcessed = MeasureTempCacheBytes();
    std::filesystem::remove_all(stage, ec);
    res.success = true;
    res.summary = "Cleaned temporary cache.";
    return res;
}

ToolActionResult SystemTools::StartWipeFreeSpace(const std::string&, int) {
    return {false, IsProcessElevated(), false, -1, "Use Secure Folder Shred on Linux/macOS to overwrite specific directories safely.", "", "", 0, 0};
}

ToolActionResult SystemTools::WipeFolderSecurely(const std::filesystem::path& folderPath, int passes, ToolOperationProgress* progressOut) {
    ToolActionResult res;
    std::error_code ec;
    if (!std::filesystem::exists(folderPath, ec)) {
        res.summary = "Target folder does not exist.";
        return res;
    }
    size_t count = 0;
    for (const auto& e : std::filesystem::recursive_directory_iterator(folderPath, ec)) {
        if (progressOut && progressOut->cancelRequested.load()) {
            res.cancelled = true;
            res.summary = "Wipe cancelled.";
            return res;
        }
        if (e.is_regular_file(ec)) {
            if (ShredFilePosix(e.path(), passes)) count++;
        }
    }
    std::filesystem::remove_all(folderPath, ec);
    res.success = true;
    res.itemsProcessed = count;
    res.summary = "Securely shredded " + std::to_string(count) + " file(s).";
    return res;
}

ToolActionResult SystemTools::FormatRemovableDrive(const std::string&, const std::string&, const std::string&, bool) {
    return {false, IsProcessElevated(), false, -1, "Drive formatting must be performed with Disk Utility (macOS) or mkfs/GParted (Linux) for safety.", "", "", 0, 0};
}

std::vector<PhysicalDiskInfo> SystemTools::EnumeratePhysicalDisks() {
    std::vector<PhysicalDiskInfo> out;
    for (const auto& d : SystemImageEngine::EnumerateDisksAndPartitions()) {
        PhysicalDiskInfo p;
        p.diskNumber = d.diskNumber;
        p.friendlyName = d.friendlyName;
        p.partitionStyle = d.partitionStyle;
        p.busType = d.busType;
        p.sizeBytes = d.sizeBytes;
        p.isBoot = d.isBootDisk;
        p.isSystem = d.isSystemDisk;
        p.isReadOnly = d.isReadOnly;
        p.healthStatus = "Online";
        out.push_back(std::move(p));
    }
    return out;
}

MbrInspectResult SystemTools::InspectDiskMbrSector(int diskNumber, bool) {
    MbrInspectResult r;
    r.diskNumber = diskNumber;
    r.message = "Raw Sector 0 inspection requires root access to the block device on Linux/macOS.";
    return r;
}

ToolActionResult SystemTools::BackupDiskMbrSector(int, const std::filesystem::path&) {
    return {false, IsProcessElevated(), false, -1, "MBR sector backup requires root access on Linux/macOS.", "", "", 0, 0};
}

ToolActionResult SystemTools::RepairDriveMbrAndBootSector(const std::string&, int, const std::filesystem::path&) {
    return {false, IsProcessElevated(), false, -1, "Windows MBR repair is not applicable on Linux/macOS (use grub-install on Linux or RecoveryOS on macOS).", "", "", 0, 0};
}

VssDiagnosticStatus SystemTools::QueryVssStatus(bool) {
    VssDiagnosticStatus st;
    st.isElevated = IsProcessElevated();
    st.rawOutput = "Volume Shadow Copy (VSS) is a Windows-only service.";
    return st;
}

ToolActionResult SystemTools::RepairVssService(bool) {
    return {false, IsProcessElevated(), false, -1, "Repair VSS is Windows-only and not applicable on Linux/macOS.", "", "", 0, 0};
}

WmiDiagnosticStatus SystemTools::QueryWmiStatus(bool) {
    WmiDiagnosticStatus st;
    st.isElevated = IsProcessElevated();
    st.rawOutput = "Windows Management Instrumentation (WMI) is a Windows-only service.";
    return st;
}

ToolActionResult SystemTools::RepairWmiRepository(bool) {
    return {false, IsProcessElevated(), false, -1, "Repair WMI is Windows-only and not applicable on Linux/macOS.", "", "", 0, 0};
}

std::vector<NetAdapterInfo> SystemTools::GetNetworkAdapters() {
    std::vector<NetAdapterInfo> out;
    struct ifaddrs* ifa = nullptr;
    if (getifaddrs(&ifa) != 0 || !ifa) return out;
    for (auto* p = ifa; p != nullptr; p = p->ifa_next) {
        if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) continue;
        char ip[INET_ADDRSTRLEN]{};
        auto* sin = reinterpret_cast<struct sockaddr_in*>(p->ifa_addr);
        if (!inet_ntop(AF_INET, &sin->sin_addr, ip, sizeof(ip))) continue;
        NetAdapterInfo ni;
        ni.name = p->ifa_name ? p->ifa_name : "";
        ni.ipAddress = ip;
        ni.isLoopback = (std::strcmp(ip, "127.0.0.1") == 0);
        out.push_back(std::move(ni));
    }
    freeifaddrs(ifa);
    return out;
}

void SystemTools::PushPxeLog(const std::string& msg) {
    std::lock_guard<std::mutex> lk(m_pxeMutex);
    m_pxeLogs.push_back(msg);
    if (m_pxeLogs.size() > 100) m_pxeLogs.erase(m_pxeLogs.begin());
}

bool SystemTools::StartPxeServer(const std::string& bindIp, int tftpPort, int dhcpPort, bool enableProxyDhcp, const std::filesystem::path& bootRootDir, const std::string& bootFileName, std::string& outError) {
    outError = "Bind UDP ports 69/4011 with sudo to run PXE Server on Linux/macOS.";
    (void)bindIp; (void)tftpPort; (void)dhcpPort; (void)enableProxyDhcp; (void)bootRootDir; (void)bootFileName;
    return false;
}

void SystemTools::StopPxeServer() {
    m_pxeRunning = false;
}

PxeServerStatus SystemTools::GetPxeStatus() const {
    std::lock_guard<std::mutex> lk(m_pxeMutex);
    PxeServerStatus st;
    st.running = m_pxeRunning.load();
    st.bindIp = m_pxeBindIp;
    st.tftpPort = m_pxeTftpPort;
    st.dhcpPort = m_pxeDhcpPort;
    st.proxyDhcpEnabled = m_pxeProxyDhcp;
    st.bootRootDir = m_pxeBootRoot.string();
    st.bootFileName = m_pxeBootFile;
    st.lastError = m_pxeLastError;
    st.recentLogs = m_pxeLogs;
    return st;
}

ToolActionResult SystemTools::ConfigurePxeFirewallRules(int tftpPort, int dhcpPort) {
    return {false, IsProcessElevated(), false, -1,
        "Open UDP ports " + std::to_string(tftpPort) + " and " + std::to_string(dhcpPort) + " in ufw/firewalld (Linux) or System Settings (macOS).", "", "", 0, 0};
}

ToolActionResult SystemTools::RunCommandScript(const std::wstring& commandLine, bool, uint32_t) {
    ToolActionResult res;
    int rc = 0;
    res.consoleOutput = RunPosixCmd(Platform::WideToUtf8(commandLine), rc);
    res.exitCode = rc;
    res.success = (rc == 0);
    return res;
}

} // namespace PreserveData
