#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include "SystemImageEngine.hpp"
#include "ActivityLog.hpp"
#include "Catalog.hpp"
#include "CryptoHash.hpp"
#include "ExtData.hpp"
#include "SystemTools.hpp"

#include "../../third_party/json/json.hpp"
#include "../../third_party/miniz/miniz.h"

#include <windows.h>
#include <winioctl.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <fstream>
#include <sstream>

namespace PreserveData {

namespace {

constexpr const char* kMagicBytes = "PDSYS01";
constexpr const char* kGuidEfi = "c12a7328-f81f-11d2-ba4b-00a0c93ec93b";
constexpr const char* kGuidMsr = "e3c9e316-0b5c-4db8-817d-f92df00215ae";
constexpr const char* kGuidRecovery = "de94bba4-06d1-4d40-a16a-bfd50179d6ac";

std::string ToLowerAscii(std::string s) {
    for (char& ch : s) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return s;
}

std::string NormalizeDrive(std::string d) {
    while (!d.empty() && (d.back() == '\\' || d.back() == '/' || d.back() == ' ')) d.pop_back();
    if (d.size() == 1 && ((d[0] >= 'A' && d[0] <= 'Z') || (d[0] >= 'a' && d[0] <= 'z'))) {
        d.push_back(':');
    }
    if (d.size() == 2 && d[1] == ':') {
        if (d[0] >= 'a' && d[0] <= 'z') d[0] = static_cast<char>(d[0] - 'a' + 'A');
        return d;
    }
    return {};
}

bool IsAllZeroBuffer(const uint8_t* data, size_t size) {
    size_t i = 0;
    const uint64_t* q = reinterpret_cast<const uint64_t*>(data);
    size_t qCount = size / 8;
    for (; i < qCount; ++i) {
        if (q[i] != 0) return false;
    }
    for (size_t b = qCount * 8; b < size; ++b) {
        if (data[b] != 0) return false;
    }
    return true;
}

void SetProgressMsg(SystemImageProgress* p, const std::string& msg) {
    if (!p) return;
    std::lock_guard<std::mutex> lk(p->msgMutex);
    p->statusMessage = msg;
}

void SetProgressErr(SystemImageProgress* p, const std::string& err) {
    if (!p) return;
    std::lock_guard<std::mutex> lk(p->msgMutex);
    p->errorMessage = err;
}

int MapCompressionToMiniz(int level) {
    switch (level) {
        case 0: return 0; // Store
        case 1: return 1; // Fast
        case 2: return 5; // Standard
        case 3: return 7; // Maximum
        case 4:
        default: return 9; // Extreme
    }
}

nlohmann::json PartitionToJsonObj(const SystemPartitionInfo& p) {
    return {
        {"diskNumber", p.diskNumber},
        {"partitionNumber", p.partitionNumber},
        {"driveLetter", p.driveLetter},
        {"volumeLabel", p.volumeLabel},
        {"fileSystem", p.fileSystem},
        {"gptTypeGuid", p.gptTypeGuid},
        {"partitionGuid", p.partitionGuid},
        {"volumeGuidPath", p.volumeGuidPath},
        {"role", p.role},
        {"offsetBytes", p.offsetBytes},
        {"sizeBytes", p.sizeBytes},
        {"usedBytes", p.usedBytes},
        {"isBoot", p.isBoot},
        {"isSystem", p.isSystem},
        {"isHidden", p.isHidden},
        {"isActive", p.isActive},
    };
}

SystemPartitionInfo PartitionFromJsonObj(const nlohmann::json& j) {
    SystemPartitionInfo p;
    p.diskNumber = j.value("diskNumber", 0);
    p.partitionNumber = j.value("partitionNumber", 0);
    p.driveLetter = j.value("driveLetter", "");
    p.volumeLabel = j.value("volumeLabel", "");
    p.fileSystem = j.value("fileSystem", "");
    p.gptTypeGuid = j.value("gptTypeGuid", "");
    p.partitionGuid = j.value("partitionGuid", "");
    p.volumeGuidPath = j.value("volumeGuidPath", "");
    p.role = j.value("role", "Data");
    p.offsetBytes = j.value("offsetBytes", uint64_t{0});
    p.sizeBytes = j.value("sizeBytes", uint64_t{0});
    p.usedBytes = j.value("usedBytes", uint64_t{0});
    p.isBoot = j.value("isBoot", false);
    p.isSystem = j.value("isSystem", false);
    p.isHidden = j.value("isHidden", false);
    p.isActive = j.value("isActive", false);
    return p;
}

nlohmann::json DiskToJsonObj(const SystemDiskInfo& d) {
    nlohmann::json parts = nlohmann::json::array();
    for (const auto& p : d.partitions) parts.push_back(PartitionToJsonObj(p));
    return {
        {"diskNumber", d.diskNumber},
        {"friendlyName", d.friendlyName},
        {"busType", d.busType},
        {"partitionStyle", d.partitionStyle},
        {"diskGuid", d.diskGuid},
        {"mbrSignature", d.mbrSignature},
        {"sectorSize", d.sectorSize},
        {"sizeBytes", d.sizeBytes},
        {"isSystemDisk", d.isSystemDisk},
        {"isBootDisk", d.isBootDisk},
        {"isReadOnly", d.isReadOnly},
        {"partitions", parts},
    };
}

std::string GetSafeJsonString(const nlohmann::json& j, const char* key) {
    if (!j.contains(key) || j[key].is_null()) return "";
    if (j[key].is_string()) return j[key].get<std::string>();
    if (j[key].is_number_integer()) return std::to_string(j[key].get<int64_t>());
    if (j[key].is_number_unsigned()) return std::to_string(j[key].get<uint64_t>());
    return "";
}

uint64_t GetSafeJsonU64(const nlohmann::json& j, const char* key) {
    if (!j.contains(key) || j[key].is_null()) return 0;
    if (j[key].is_number_unsigned()) return j[key].get<uint64_t>();
    if (j[key].is_number_integer()) {
        int64_t v = j[key].get<int64_t>();
        return v > 0 ? static_cast<uint64_t>(v) : 0;
    }
    if (j[key].is_string()) {
        try { return std::stoull(j[key].get<std::string>()); } catch (...) {}
    }
    return 0;
}

bool GetSafeJsonBool(const nlohmann::json& j, const char* key) {
    if (!j.contains(key) || j[key].is_null()) return false;
    if (j[key].is_boolean()) return j[key].get<bool>();
    return false;
}

struct ScopedVssSnapshot {
    std::string shadowId;
    std::string deviceObject;
    bool active = false;

    bool Create(const std::string& volumeRootWithSlash, std::string& outErr) {
        std::string norm = NormalizeDrive(volumeRootWithSlash);
        if (norm.size() != 2 || norm[1] != ':') {
            outErr = "Invalid volume drive letter for VSS snapshot.";
            return false;
        }
        std::string vol = norm + "\\";
        std::wstring wVol = ExtData::Utf8ToWide(vol);
        std::wstring script =
            L"$ProgressPreference='SilentlyContinue';"
            L"$r = ([wmiclass]'root\\cimv2:Win32_ShadowCopy').Create('" + wVol + L"', 'ClientAccessible'); "
            L"if ($r.ReturnValue -ne 0) { Write-Output ('ERR:' + $r.ReturnValue); exit 1 } "
            L"$s = Get-WmiObject Win32_ShadowCopy | Where-Object { $_.ID -eq $r.ShadowID }; "
            L"@{ id = [string]$r.ShadowID; deviceObject = [string]$s.DeviceObject } | ConvertTo-Json -Compress";
        ToolActionResult res = SystemTools::RunCommandScript(script, true, 60000);
        if (!res.success || res.consoleOutput.empty()) {
            outErr = "VSS snapshot creation failed: " + (res.consoleOutput.empty() ? res.summary : res.consoleOutput);
            return false;
        }
        try {
            auto start = res.consoleOutput.find('{');
            auto end = res.consoleOutput.rfind('}');
            if (start == std::string::npos || end == std::string::npos || end <= start) {
                outErr = "Unexpected VSS response: " + res.consoleOutput;
                return false;
            }
            auto j = nlohmann::json::parse(res.consoleOutput.substr(start, end - start + 1));
            shadowId = j.value("id", "");
            deviceObject = j.value("deviceObject", "");
            if (shadowId.empty() || deviceObject.empty()) {
                outErr = "VSS snapshot returned empty ShadowID or DeviceObject.";
                return false;
            }
            active = true;
            return true;
        } catch (const std::exception& ex) {
            outErr = std::string("Failed parsing VSS response: ") + ex.what();
            return false;
        }
    }

    void Delete() {
        if (!active || shadowId.empty()) return;
        // Strictly validate GUID characters before passing to vssadmin
        bool safeGuid = shadowId.size() >= 3 && shadowId.front() == '{' && shadowId.back() == '}';
        for (size_t i = 1; safeGuid && i + 1 < shadowId.size(); ++i) {
            char c = shadowId[i];
            safeGuid = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
                       (c >= 'A' && c <= 'F') || c == '-';
        }
        if (safeGuid) {
            std::wstring wId = ExtData::Utf8ToWide(shadowId);
            std::wstring script = L"vssadmin.exe delete shadows /Shadow=" + wId + L" /quiet | Out-Null";
            SystemTools::RunCommandScript(script, true, 30000);
        }
        active = false;
        shadowId.clear();
        deviceObject.clear();
    }

    ~ScopedVssSnapshot() {
        Delete();
    }
};

std::vector<uint8_t> ReadRawDiskSlice(int diskNumber, uint64_t offset, size_t length) {
    std::vector<uint8_t> buf;
    std::wstring devPath = L"\\\\.\\PhysicalDrive" + std::to_wstring(diskNumber);
    HANDLE h = CreateFileW(devPath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (h == INVALID_HANDLE_VALUE) return buf;
    LARGE_INTEGER li{};
    li.QuadPart = static_cast<LONGLONG>(offset);
    if (SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) {
        buf.resize(length, 0);
        DWORD got = 0;
        if (!ReadFile(h, buf.data(), static_cast<DWORD>(length), &got, nullptr) || got == 0) {
            buf.clear();
        } else {
            buf.resize(got);
        }
    }
    CloseHandle(h);
    return buf;
}

std::string QueryOsCaption() {
    ToolActionResult r = SystemTools::RunCommandScript(
        L"(Get-CimInstance Win32_OperatingSystem | Select-Object Caption, Version | ConvertTo-Json -Compress)",
        false, 15000);
    if (!r.success || r.consoleOutput.empty()) return "Microsoft Windows";
    try {
        auto s = r.consoleOutput.find('{');
        auto e = r.consoleOutput.rfind('}');
        if (s != std::string::npos && e != std::string::npos && e > s) {
            auto j = nlohmann::json::parse(r.consoleOutput.substr(s, e - s + 1));
            std::string cap = GetSafeJsonString(j, "Caption");
            if (!cap.empty()) return cap;
        }
    } catch (...) {}
    return "Microsoft Windows";
}

bool ReadExactAt(HANDLE h, uint64_t offset, void* outBuf, size_t size, DWORD& outRead) {
    LARGE_INTEGER li{};
    li.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) return false;
    uint8_t* dst = static_cast<uint8_t*>(outBuf);
    size_t done = 0;
    while (done < size) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(size - done, 1024u * 1024u));
        DWORD got = 0;
        if (!ReadFile(h, dst + done, chunk, &got, nullptr)) return false;
        if (got == 0) break;
        done += got;
    }
    outRead = static_cast<DWORD>(done);
    return done > 0;
}

bool WriteExactAt(HANDLE h, uint64_t offset, const void* inBuf, size_t size) {
    LARGE_INTEGER li{};
    li.QuadPart = static_cast<LONGLONG>(offset);
    if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) return false;
    const uint8_t* src = static_cast<const uint8_t*>(inBuf);
    size_t done = 0;
    while (done < size) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(size - done, 1024u * 1024u));
        DWORD put = 0;
        if (!WriteFile(h, src + done, chunk, &put, nullptr) || put != chunk) return false;
        done += put;
    }
    return true;
}

bool LoadAndVerifyHeader(std::ifstream& ifs, SysImgHeader& outHdr, std::string& outErr) {
    ifs.seekg(0, std::ios::beg);
    ifs.read(reinterpret_cast<char*>(&outHdr), sizeof(outHdr));
    if (ifs.gcount() != static_cast<std::streamsize>(sizeof(outHdr))) {
        outErr = "File is too small to be a Preserve Data System Image.";
        return false;
    }
    if (std::memcmp(outHdr.magic, kMagicBytes, 7) != 0) {
        outErr = "Invalid PDSYS01 header magic.";
        return false;
    }
    if (outHdr.formatVersion != PDSYS_FORMAT_VERSION) {
        outErr = "Unsupported PDSYS01 format version.";
        return false;
    }
    if (outHdr.blockSize == 0 || outHdr.blockSize > 64u * 1024u * 1024u) {
        outErr = "Corrupted block size in image header.";
        return false;
    }
    return true;
}

bool ParseManifestFromFile(
    std::ifstream& ifs,
    const SysImgHeader& hdr,
    const std::string& password,
    SystemImageManifestInfo& outInfo
) {
    outInfo.isSystemImage = true;
    outInfo.isEncrypted = (hdr.flags & PDSYS_FLAG_ENCRYPTED) != 0;
    outInfo.hasVssSnapshot = (hdr.flags & PDSYS_FLAG_HAS_VSS) != 0;
    outInfo.blockSize = hdr.blockSize;
    outInfo.blockCount = hdr.blockCount;

    std::vector<uint8_t> storedManifest(static_cast<size_t>(hdr.manifestLength));
    ifs.seekg(static_cast<std::streamoff>(hdr.manifestOffset), std::ios::beg);
    ifs.read(reinterpret_cast<char*>(storedManifest.data()), static_cast<std::streamsize>(storedManifest.size()));
    if (static_cast<size_t>(ifs.gcount()) != storedManifest.size()) {
        outInfo.errorMessage = "Truncated system image manifest.";
        return false;
    }

    uint8_t actualSha[32]{};
    CryptoHash::ComputeSHA256Raw(storedManifest.data(), storedManifest.size(), actualSha);
    if (std::memcmp(actualSha, hdr.manifestSha256, 32) != 0) {
        outInfo.errorMessage = "System image manifest SHA-256 verification failed (file may be tampered or corrupted).";
        return false;
    }

    std::vector<uint8_t> plainManifest;
    if (outInfo.isEncrypted) {
        if (password.empty()) {
            outInfo.requiresPassword = true;
            outInfo.errorMessage = "This system image is encrypted. Enter the password to inspect or restore.";
            return false;
        }
        if (!CryptoHash::DecryptAES256(storedManifest, password, plainManifest)) {
            outInfo.requiresPassword = true;
            outInfo.errorMessage = "Incorrect password or corrupted encrypted manifest.";
            return false;
        }
    } else {
        plainManifest = std::move(storedManifest);
    }

    try {
        auto j = nlohmann::json::parse(plainManifest.begin(), plainManifest.end());
        outInfo.backupId = j.value("backupId", "");
        outInfo.profileName = j.value("profileName", "");
        outInfo.backupMode = j.value("backupMode", "system");
        outInfo.timestampIso = j.value("timestampIso", "");
        outInfo.osCaption = j.value("osCaption", "");
        outInfo.sourceDiskStyle = j.value("sourceDiskStyle", "GPT");
        outInfo.sourceDiskNumber = j.value("sourceDiskNumber", 0);
        outInfo.sourceDiskSizeBytes = j.value("sourceDiskSizeBytes", uint64_t{0});
        outInfo.sectorSize = j.value("sectorSize", uint32_t{512});
        outInfo.compressionLevel = j.value("compressionLevel", 2);
        outInfo.totalRawBytes = j.value("totalRawBytes", uint64_t{0});
        outInfo.totalStoredBytes = j.value("totalStoredBytes", uint64_t{0});
        outInfo.skippedZeroBytes = j.value("skippedZeroBytes", uint64_t{0});
        outInfo.partitions.clear();
        if (j.contains("partitions") && j["partitions"].is_array()) {
            for (const auto& pj : j["partitions"]) {
                outInfo.partitions.push_back(PartitionFromJsonObj(pj));
            }
        }
        outInfo.success = true;
        return true;
    } catch (const std::exception& ex) {
        outInfo.errorMessage = std::string("Malformed manifest JSON: ") + ex.what();
        return false;
    }
}

} // namespace

SystemImageEngine& SystemImageEngine::Instance() {
    static SystemImageEngine inst;
    return inst;
}

SystemImageEngine::~SystemImageEngine() {
    RequestCancel();
    JoinWorkerIfDone();
}

void SystemImageEngine::JoinWorkerIfDone() {
    std::lock_guard<std::mutex> lk(m_workerMutex);
    if (m_worker.joinable()) m_worker.join();
}

bool SystemImageEngine::IsSystemImageFile(const std::filesystem::path& path) {
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs.is_open()) return false;
    char magic[8]{};
    ifs.read(magic, 8);
    return ifs.gcount() == 8 && std::memcmp(magic, kMagicBytes, 7) == 0;
}

bool SystemImageEngine::IsRunningInWinPE() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Control\\MiniNT", 0, KEY_READ, &hKey) == ERROR_SUCCESS) {
        RegCloseKey(hKey);
        return true;
    }
    return false;
}

std::string SystemImageEngine::DetectPartitionRole(const SystemPartitionInfo& p) {
    std::string guid = ToLowerAscii(p.gptTypeGuid);
    if (guid.find(kGuidEfi) != std::string::npos) return "EFI";
    if (guid.find(kGuidMsr) != std::string::npos) return "MSR";
    if (guid.find(kGuidRecovery) != std::string::npos) return "Recovery";
    if (p.isBoot) return "OS";
    if (p.isSystem && ToLowerAscii(p.fileSystem) == "fat32") return "EFI";
    if (p.isSystem) return "System";
    return "Data";
}

std::vector<SystemDiskInfo> SystemImageEngine::EnumerateDisksAndPartitions() {
    std::vector<SystemDiskInfo> result;
    std::wstring script =
        L"$ProgressPreference='SilentlyContinue';"
        L"$ErrorActionPreference='SilentlyContinue';"
        L"$ds=@(Get-Disk|Sort-Object Number);"
        L"$ps=@(Get-Partition|Sort-Object DiskNumber,PartitionNumber);"
        L"$vs=@(Get-Volume);"
        L"$vl=@{};$vp=@{};"
        L"foreach($v in $vs){if($v.DriveLetter){$vl[[string]$v.DriveLetter]=$v};if($v.UniqueId){$vp[[string]$v.UniqueId]=$v}};"
        L"$o=@();"
        L"foreach($d in $ds){"
        L"$dp=@();"
        L"foreach($p in ($ps|Where-Object{$_.DiskNumber -eq $d.Number})){"
        L"$dl=if($p.DriveLetter){[string]$p.DriveLetter+':'}else{''};"
        L"$v=$null;"
        L"if($p.DriveLetter -and $vl.ContainsKey([string]$p.DriveLetter)){$v=$vl[[string]$p.DriveLetter]}"
        L"elseif($p.AccessPaths){foreach($a in $p.AccessPaths){if($vp.ContainsKey([string]$a)){$v=$vp[[string]$a];break}}};"
        L"$sz=if($v -and $v.Size){[uint64]$v.Size}else{[uint64]$p.Size};"
        L"$fr=if($v -and $null -ne $v.SizeRemaining){[uint64]$v.SizeRemaining}else{0};"
        L"$u=if($v -and $sz -gt $fr){$sz-$fr}else{0};"
        L"$gp='';if($p.AccessPaths){foreach($a in $p.AccessPaths){if([string]$a -like '\\\\?\\Volume*'){$gp=[string]$a;break}}};"
        L"$dp+=[ordered]@{diskNumber=[int]$p.DiskNumber;partitionNumber=[int]$p.PartitionNumber;driveLetter=$dl;volumeLabel=if($v){[string]$v.FileSystemLabel}else{''};fileSystem=if($v -and $v.FileSystem){[string]$v.FileSystem}else{''};gptTypeGuid=[string]$p.GptType;partitionGuid=[string]$p.Guid;volumeGuidPath=$gp;offsetBytes=[uint64]$p.Offset;sizeBytes=[uint64]$p.Size;usedBytes=[uint64]$u;isBoot=[bool]$p.IsBoot;isSystem=[bool]$p.IsSystem;isHidden=[bool]$p.IsHidden;isActive=[bool]$p.IsActive}};"
        L"$o+=[ordered]@{diskNumber=[int]$d.Number;friendlyName=[string]$d.FriendlyName;busType=[string]$d.BusType;partitionStyle=[string]$d.PartitionStyle;diskGuid=[string]$d.Guid;mbrSignature=if($null -ne $d.Signature){[uint32]$d.Signature}else{0};sectorSize=if($d.PhysicalSectorSize){[uint32]$d.PhysicalSectorSize}else{512};sizeBytes=[uint64]$d.Size;isSystemDisk=[bool]$d.IsSystem;isBootDisk=[bool]$d.IsBoot;isReadOnly=[bool]$d.IsReadOnly;partitions=$dp}};"
        L"Write-Output ('__PDS_JSON_BEGIN__'+($o|ConvertTo-Json -Depth 5 -Compress)+'__PDS_JSON_END__')";

    ToolActionResult r = SystemTools::RunCommandScript(script, false, 30000);
    if (r.consoleOutput.empty()) return result;

    try {
        std::string txt = r.consoleOutput;
        const std::string beginMark = "__PDS_JSON_BEGIN__";
        const std::string endMark = "__PDS_JSON_END__";
        size_t s = txt.find(beginMark);
        size_t e = txt.find(endMark);
        if (s != std::string::npos && e != std::string::npos && e > s + beginMark.size()) {
            txt = txt.substr(s + beginMark.size(), e - (s + beginMark.size()));
        } else {
            size_t fs = txt.find_first_of("[{");
            size_t fe = txt.find_last_of("]}");
            if (fs == std::string::npos || fe == std::string::npos || fe < fs) return result;
            txt = txt.substr(fs, fe - fs + 1);
        }
        auto parsed = nlohmann::json::parse(txt);
        nlohmann::json arr = parsed.is_array() ? parsed : nlohmann::json::array({parsed});

        for (const auto& dj : arr) {
            SystemDiskInfo d;
            d.diskNumber = static_cast<int>(GetSafeJsonU64(dj, "diskNumber"));
            d.friendlyName = GetSafeJsonString(dj, "friendlyName");
            d.busType = GetSafeJsonString(dj, "busType");
            d.partitionStyle = GetSafeJsonString(dj, "partitionStyle");
            d.diskGuid = GetSafeJsonString(dj, "diskGuid");
            d.mbrSignature = static_cast<uint32_t>(GetSafeJsonU64(dj, "mbrSignature"));
            d.sectorSize = static_cast<uint32_t>(GetSafeJsonU64(dj, "sectorSize"));
            if (d.sectorSize == 0) d.sectorSize = 512;
            d.sizeBytes = GetSafeJsonU64(dj, "sizeBytes");
            d.isSystemDisk = GetSafeJsonBool(dj, "isSystemDisk");
            d.isBootDisk = GetSafeJsonBool(dj, "isBootDisk");
            d.isReadOnly = GetSafeJsonBool(dj, "isReadOnly");

            if (dj.contains("partitions") && dj["partitions"].is_array()) {
                for (const auto& pj : dj["partitions"]) {
                    SystemPartitionInfo p;
                    p.diskNumber = static_cast<int>(GetSafeJsonU64(pj, "diskNumber"));
                    p.partitionNumber = static_cast<int>(GetSafeJsonU64(pj, "partitionNumber"));
                    p.driveLetter = GetSafeJsonString(pj, "driveLetter");
                    p.volumeLabel = GetSafeJsonString(pj, "volumeLabel");
                    p.fileSystem = GetSafeJsonString(pj, "fileSystem");
                    p.gptTypeGuid = GetSafeJsonString(pj, "gptTypeGuid");
                    p.partitionGuid = GetSafeJsonString(pj, "partitionGuid");
                    p.volumeGuidPath = GetSafeJsonString(pj, "volumeGuidPath");
                    p.offsetBytes = GetSafeJsonU64(pj, "offsetBytes");
                    p.sizeBytes = GetSafeJsonU64(pj, "sizeBytes");
                    p.usedBytes = GetSafeJsonU64(pj, "usedBytes");
                    p.isBoot = GetSafeJsonBool(pj, "isBoot");
                    p.isSystem = GetSafeJsonBool(pj, "isSystem");
                    p.isHidden = GetSafeJsonBool(pj, "isHidden");
                    p.isActive = GetSafeJsonBool(pj, "isActive");
                    p.role = DetectPartitionRole(p);
                    if (p.role == "EFI" || p.role == "MSR" || p.role == "Recovery" || p.isSystem) {
                        d.isSystemDisk = true;
                    }
                    if (p.isBoot) d.isBootDisk = true;
                    d.partitions.push_back(std::move(p));
                }
            }
            result.push_back(std::move(d));
        }
    } catch (...) {}

    return result;
}

SystemBackupPlan SystemImageEngine::BuildSystemBackupPlan() {
    SystemBackupPlan plan;
    plan.isWinPE = IsRunningInWinPE();
    plan.isElevated = SystemTools::IsProcessElevated();
    plan.osCaption = QueryOsCaption();

    auto disks = EnumerateDisksAndPartitions();
    if (disks.empty()) {
        plan.errorMessage = "Could not enumerate physical disks on this system.";
        return plan;
    }

    int osIdx = -1;
    for (size_t i = 0; i < disks.size(); ++i) {
        if (disks[i].isBootDisk || disks[i].isSystemDisk) {
            osIdx = static_cast<int>(i);
            break;
        }
    }
    if (osIdx < 0) osIdx = 0;

    plan.osDisk = disks[static_cast<size_t>(osIdx)];
    for (const auto& p : plan.osDisk.partitions) {
        // Include every partition required to boot & recover Windows:
        // EFI, MSR, OS (C:), System Reserved, and WinRE Recovery
        if (p.role == "EFI" || p.role == "MSR" || p.role == "OS" ||
            p.role == "System" || p.role == "Recovery" || p.isBoot || p.isSystem) {
            plan.systemPartitions.push_back(p);
            plan.totalRawBytes += p.sizeBytes;
            plan.estimatedUsedBytes += (p.usedBytes > 0 ? p.usedBytes : p.sizeBytes);
        }
    }

    if (plan.systemPartitions.empty()) {
        plan.errorMessage = "No bootable Windows system partitions detected on Disk " + std::to_string(plan.osDisk.diskNumber) + ".";
        return plan;
    }

    plan.success = true;
    return plan;
}

SystemImageManifestInfo SystemImageEngine::ReadImageManifest(
    const std::filesystem::path& imagePath,
    const std::string& password
) {
    SystemImageManifestInfo info;
    std::ifstream ifs(imagePath, std::ios::binary);
    if (!ifs.is_open()) {
        info.errorMessage = "Failed to open image file.";
        return info;
    }
    SysImgHeader hdr{};
    if (!LoadAndVerifyHeader(ifs, hdr, info.errorMessage)) return info;
    ParseManifestFromFile(ifs, hdr, password, info);
    return info;
}

SystemImageVerifyResult SystemImageEngine::VerifySystemImage(
    const std::filesystem::path& imagePath,
    const std::string& password,
    std::function<void(double, const std::string&)> onProgress
) {
    SystemImageVerifyResult res;
    std::ifstream ifs(imagePath, std::ios::binary);
    if (!ifs.is_open()) {
        res.summaryMessage = "Unable to open system image file.";
        return res;
    }

    SysImgHeader hdr{};
    if (!LoadAndVerifyHeader(ifs, hdr, res.summaryMessage)) return res;

    res.isEncrypted = (hdr.flags & PDSYS_FLAG_ENCRYPTED) != 0;
    if (!ParseManifestFromFile(ifs, hdr, password, res.manifest)) {
        res.wrongPassword = res.manifest.requiresPassword;
        res.summaryMessage = res.manifest.errorMessage;
        return res;
    }

    std::vector<SysImgBlockEntry> index(hdr.blockCount);
    ifs.seekg(static_cast<std::streamoff>(hdr.blockIndexOffset), std::ios::beg);
    ifs.read(reinterpret_cast<char*>(index.data()), static_cast<std::streamsize>(hdr.blockIndexLength));
    if (static_cast<uint64_t>(ifs.gcount()) != hdr.blockIndexLength) {
        res.summaryMessage = "Truncated block index table.";
        return res;
    }

    res.totalBlocks = hdr.blockCount;
    std::vector<uint8_t> storedBuf;
    std::vector<uint8_t> plainCompBuf;
    std::vector<uint8_t> rawBuf;

    for (uint32_t i = 0; i < hdr.blockCount; ++i) {
        const auto& blk = index[i];
        res.totalRawBytes += blk.rawSize;

        if ((blk.flags & PDSYS_BLK_ALL_ZERO) != 0) {
            res.zeroBlocks++;
            res.verifiedBlocks++;
        } else {
            storedBuf.resize(blk.storedSize);
            ifs.seekg(static_cast<std::streamoff>(blk.dataOffset), std::ios::beg);
            ifs.read(reinterpret_cast<char*>(storedBuf.data()), blk.storedSize);
            if (static_cast<uint32_t>(ifs.gcount()) != blk.storedSize) {
                res.corruptedBlocks++;
                continue;
            }

            const std::vector<uint8_t>* stage = &storedBuf;
            if ((blk.flags & PDSYS_BLK_ENCRYPTED) != 0) {
                if (!CryptoHash::DecryptAES256(storedBuf, password, plainCompBuf)) {
                    res.corruptedBlocks++;
                    continue;
                }
                stage = &plainCompBuf;
            }

            if ((blk.flags & PDSYS_BLK_COMPRESSED) != 0) {
                rawBuf.resize(blk.rawSize);
                mz_ulong dstLen = blk.rawSize;
                int zrc = mz_uncompress(rawBuf.data(), &dstLen, stage->data(), static_cast<mz_ulong>(stage->size()));
                if (zrc != MZ_OK || dstLen != blk.rawSize) {
                    res.corruptedBlocks++;
                    continue;
                }
            } else {
                rawBuf = *stage;
                if (rawBuf.size() != blk.rawSize) {
                    res.corruptedBlocks++;
                    continue;
                }
            }

            uint8_t digest[32]{};
            CryptoHash::ComputeSHA256Raw(rawBuf.data(), rawBuf.size(), digest);
            if (std::memcmp(digest, blk.rawSha256, 32) == 0) {
                res.verifiedBlocks++;
            } else {
                res.corruptedBlocks++;
            }
        }

        if (onProgress && (i % 16 == 0 || i + 1 == hdr.blockCount)) {
            onProgress(static_cast<double>(i + 1) / std::max<uint32_t>(1, hdr.blockCount),
                       "Verifying block " + std::to_string(i + 1) + " / " + std::to_string(hdr.blockCount));
        }
    }

    res.success = (res.corruptedBlocks == 0);
    if (res.success) {
        res.summaryMessage = "System image verified 100% healthy (" + std::to_string(res.verifiedBlocks) +
                             " blocks checked, " + std::to_string(res.zeroBlocks) + " zero-skipped).";
    } else {
        res.summaryMessage = "Verification FAILED: " + std::to_string(res.corruptedBlocks) +
                             " corrupted block(s) out of " + std::to_string(res.totalBlocks) + ".";
    }
    return res;
}

bool SystemImageEngine::CreateImageFromSources(
    const SystemImageManifestInfo& metaTemplate,
    const std::vector<RawSourcePartition>& sources,
    const std::vector<uint8_t>& leadInBytes,
    const std::vector<uint8_t>& gptBackupBytes,
    const std::filesystem::path& outputPath,
    int compressionLevel,
    bool encrypt,
    const std::string& password,
    SystemImageProgress* progress,
    std::string& outError
) {
    if (sources.empty()) {
        outError = "No partitions specified for imaging.";
        return false;
    }
    if (encrypt && password.empty()) {
        outError = "Encryption enabled but no password provided.";
        return false;
    }

    const uint32_t blockSize = PDSYS_DEFAULT_BLOCK_SIZE;
    const int mzLevel = MapCompressionToMiniz(compressionLevel);

    uint64_t totalRaw = 0;
    uint32_t estBlocks = 0;
    for (const auto& s : sources) {
        totalRaw += s.info.sizeBytes;
        estBlocks += static_cast<uint32_t>((s.info.sizeBytes + blockSize - 1) / blockSize);
    }
    if (progress) {
        progress->totalBytes = totalRaw;
        progress->blocksTotal = estBlocks;
    }

    std::error_code ec;
    if (outputPath.has_parent_path()) {
        std::filesystem::create_directories(outputPath.parent_path(), ec);
    }

    std::ofstream ofs(outputPath, std::ios::binary | std::ios::trunc);
    if (!ofs.is_open()) {
        outError = "Unable to create output image file.";
        return false;
    }

    SysImgHeader hdr{};
    std::memcpy(hdr.magic, kMagicBytes, 7);
    hdr.formatVersion = PDSYS_FORMAT_VERSION;
    hdr.blockSize = blockSize;
    if (encrypt) hdr.flags |= PDSYS_FLAG_ENCRYPTED;
    if (metaTemplate.hasVssSnapshot) hdr.flags |= PDSYS_FLAG_HAS_VSS;
    if (!leadInBytes.empty()) hdr.flags |= PDSYS_FLAG_HAS_LEAD_IN;
    if (!gptBackupBytes.empty()) hdr.flags |= PDSYS_FLAG_HAS_GPT_BACKUP;

    // Reserve header space
    ofs.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    uint64_t cursor = sizeof(hdr);

    // Write raw disk lead-in (MBR + GPT primary header/entries)
    if (!leadInBytes.empty()) {
        hdr.leadInOffset = cursor;
        hdr.leadInLength = leadInBytes.size();
        ofs.write(reinterpret_cast<const char*>(leadInBytes.data()), static_cast<std::streamsize>(leadInBytes.size()));
        cursor += leadInBytes.size();
    }

    // Write GPT backup table
    if (!gptBackupBytes.empty()) {
        hdr.gptBackupOffset = cursor;
        hdr.gptBackupLength = gptBackupBytes.size();
        ofs.write(reinterpret_cast<const char*>(gptBackupBytes.data()), static_cast<std::streamsize>(gptBackupBytes.size()));
        cursor += gptBackupBytes.size();
    }

    std::vector<SysImgBlockEntry> blockIndex;
    blockIndex.reserve(estBlocks);

    std::vector<uint8_t> rawBuf(blockSize);
    std::vector<uint8_t> compBuf;
    std::vector<uint8_t> plainVec;
    std::vector<uint8_t> encBuf;
    compBuf.reserve(mz_compressBound(blockSize));
    if (encrypt) {
        plainVec.reserve(blockSize);
        encBuf.reserve(blockSize + 64);
    }

    auto startTime = std::chrono::steady_clock::now();
    uint64_t bytesReadTotal = 0;
    uint64_t bytesWrittenTotal = cursor;
    uint64_t zeroSkipped = 0;
    uint32_t blocksDone = 0;

    for (uint32_t pi = 0; pi < static_cast<uint32_t>(sources.size()); ++pi) {
        const auto& src = sources[pi];
        SetProgressMsg(progress, "Imaging partition " + (src.info.driveLetter.empty() ? src.info.role : src.info.driveLetter) + "...");

        std::ifstream fileIn;
        HANDLE hDev = INVALID_HANDLE_VALUE;
        bool useHandle = !src.rawDevicePath.empty();

        if (useHandle) {
            std::wstring wDev = ExtData::Utf8ToWide(src.rawDevicePath);
            hDev = CreateFileW(wDev.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
            if (hDev == INVALID_HANDLE_VALUE) {
                outError = "Failed opening device for partition " + src.info.role + " (Error " + std::to_string(GetLastError()) + ").";
                return false;
            }
        } else {
            fileIn.open(src.backingFile, std::ios::binary);
            if (!fileIn.is_open()) {
                outError = "Failed opening backing source file for partition " + src.info.role + ".";
                return false;
            }
        }

        uint64_t partOffset = 0;
        while (partOffset < src.info.sizeBytes) {
            if (progress && progress->cancelRequested.load()) {
                if (hDev != INVALID_HANDLE_VALUE) CloseHandle(hDev);
                ofs.close();
                std::filesystem::remove(outputPath, ec);
                outError = "System backup cancelled by user.";
                return false;
            }

            size_t toRead = static_cast<size_t>(std::min<uint64_t>(blockSize, src.info.sizeBytes - partOffset));
            size_t actuallyRead = 0;
            if (useHandle) {
                DWORD got = 0;
                if (!ReadExactAt(hDev, src.deviceBaseOffset + partOffset, rawBuf.data(), toRead, got)) {
                    CloseHandle(hDev);
                    outError = "Read error on partition " + src.info.role + " at offset " + std::to_string(partOffset);
                    return false;
                }
                actuallyRead = got;
            } else {
                fileIn.read(reinterpret_cast<char*>(rawBuf.data()), static_cast<std::streamsize>(toRead));
                actuallyRead = static_cast<size_t>(fileIn.gcount());
                if (actuallyRead == 0) break;
            }

            SysImgBlockEntry entry{};
            entry.partitionIndex = pi;
            entry.volumeOffset = partOffset;
            entry.rawSize = static_cast<uint32_t>(actuallyRead);

            if (IsAllZeroBuffer(rawBuf.data(), actuallyRead)) {
                entry.flags = PDSYS_BLK_ALL_ZERO;
                entry.dataOffset = 0;
                entry.storedSize = 0;
                zeroSkipped += actuallyRead;
            } else {
                CryptoHash::ComputeSHA256Raw(rawBuf.data(), actuallyRead, entry.rawSha256);

                const uint8_t* payloadPtr = rawBuf.data();
                size_t payloadLen = actuallyRead;

                if (mzLevel > 0) {
                    mz_ulong maxComp = mz_compressBound(static_cast<mz_ulong>(actuallyRead));
                    compBuf.resize(maxComp);
                    mz_ulong compLen = maxComp;
                    if (mz_compress2(compBuf.data(), &compLen, rawBuf.data(), static_cast<mz_ulong>(actuallyRead), mzLevel) == MZ_OK &&
                        compLen < actuallyRead) {
                        payloadPtr = compBuf.data();
                        payloadLen = compLen;
                        entry.flags |= PDSYS_BLK_COMPRESSED;
                    }
                }

                if (encrypt) {
                    plainVec.assign(payloadPtr, payloadPtr + payloadLen);
                    if (!CryptoHash::EncryptAES256(plainVec, password, encBuf)) {
                        if (hDev != INVALID_HANDLE_VALUE) CloseHandle(hDev);
                        outError = "AES-256 block encryption failed.";
                        return false;
                    }
                    payloadPtr = encBuf.data();
                    payloadLen = encBuf.size();
                    entry.flags |= PDSYS_BLK_ENCRYPTED;
                }

                entry.dataOffset = cursor;
                entry.storedSize = static_cast<uint32_t>(payloadLen);
                ofs.write(reinterpret_cast<const char*>(payloadPtr), static_cast<std::streamsize>(payloadLen));
                if (!ofs.good()) {
                    if (hDev != INVALID_HANDLE_VALUE) CloseHandle(hDev);
                    outError = "Disk write error while writing system image.";
                    return false;
                }
                cursor += payloadLen;
                bytesWrittenTotal += payloadLen;
            }

            blockIndex.push_back(entry);
            partOffset += actuallyRead;
            bytesReadTotal += actuallyRead;
            blocksDone++;

            if (progress) {
                progress->bytesRead = bytesReadTotal;
                progress->bytesWritten = bytesWrittenTotal;
                progress->skippedZeroBytes = zeroSkipped;
                progress->blocksDone = blocksDone;
                progress->percent = totalRaw > 0 ? std::min(0.98, static_cast<double>(bytesReadTotal) / static_cast<double>(totalRaw)) : 0.98;
                double elapsedSec = std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
                if (elapsedSec > 0.05) {
                    progress->speedMBs = (static_cast<double>(bytesReadTotal) / (1024.0 * 1024.0)) / elapsedSec;
                }
            }
        }

        if (hDev != INVALID_HANDLE_VALUE) CloseHandle(hDev);
    }

    // Write block index
    hdr.blockCount = static_cast<uint32_t>(blockIndex.size());
    hdr.blockIndexOffset = cursor;
    hdr.blockIndexLength = blockIndex.size() * sizeof(SysImgBlockEntry);
    if (!blockIndex.empty()) {
        ofs.write(reinterpret_cast<const char*>(blockIndex.data()), static_cast<std::streamsize>(hdr.blockIndexLength));
        cursor += hdr.blockIndexLength;
    }

    // Build & write JSON manifest
    nlohmann::json mj;
    mj["backupId"] = metaTemplate.backupId.empty() ? Catalog::GenerateBackupId() : metaTemplate.backupId;
    mj["profileName"] = metaTemplate.profileName.empty() ? "System Backup" : metaTemplate.profileName;
    mj["backupMode"] = metaTemplate.backupMode.empty() ? "system" : metaTemplate.backupMode;
    mj["timestampIso"] = Catalog::GetCurrentTimestampIso();
    mj["osCaption"] = metaTemplate.osCaption;
    mj["sourceDiskStyle"] = metaTemplate.sourceDiskStyle;
    mj["sourceDiskNumber"] = metaTemplate.sourceDiskNumber;
    mj["sourceDiskSizeBytes"] = metaTemplate.sourceDiskSizeBytes;
    mj["sectorSize"] = metaTemplate.sectorSize;
    mj["compressionLevel"] = compressionLevel;
    mj["totalRawBytes"] = bytesReadTotal;
    mj["totalStoredBytes"] = cursor;
    mj["skippedZeroBytes"] = zeroSkipped;
    nlohmann::json pArr = nlohmann::json::array();
    for (const auto& s : sources) pArr.push_back(PartitionToJsonObj(s.info));
    mj["partitions"] = pArr;

    std::string mText = mj.dump();
    std::vector<uint8_t> manifestBytes(mText.begin(), mText.end());
    if (encrypt) {
        std::vector<uint8_t> encManifest;
        if (!CryptoHash::EncryptAES256(manifestBytes, password, encManifest)) {
            outError = "Failed encrypting system image manifest.";
            return false;
        }
        manifestBytes = std::move(encManifest);
    }

    hdr.manifestOffset = cursor;
    hdr.manifestLength = manifestBytes.size();
    CryptoHash::ComputeSHA256Raw(manifestBytes.data(), manifestBytes.size(), hdr.manifestSha256);
    ofs.write(reinterpret_cast<const char*>(manifestBytes.data()), static_cast<std::streamsize>(manifestBytes.size()));
    cursor += manifestBytes.size();

    // Patch final header at byte 0
    ofs.seekp(0, std::ios::beg);
    ofs.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    ofs.flush();
    bool ok = ofs.good();
    ofs.close();

    if (!ok) {
        outError = "Failed finalizing system image header.";
        return false;
    }

    if (progress) {
        progress->bytesWritten = cursor;
        progress->percent = 1.0;
        progress->outputPath = ExtData::WideToUtf8(outputPath.wstring());
    }
    return true;
}

bool SystemImageEngine::RestorePartitionFromImageToFile(
    const std::filesystem::path& imagePath,
    const std::string& password,
    uint32_t partitionIndex,
    const std::filesystem::path& targetPath,
    uint64_t targetOffset,
    bool verifySha256,
    SystemImageProgress* progress,
    std::string& outError
) {
    std::ifstream ifs(imagePath, std::ios::binary);
    if (!ifs.is_open()) {
        outError = "Unable to open system image file.";
        return false;
    }
    SysImgHeader hdr{};
    if (!LoadAndVerifyHeader(ifs, hdr, outError)) return false;

    SystemImageManifestInfo manifest;
    if (!ParseManifestFromFile(ifs, hdr, password, manifest)) {
        outError = manifest.errorMessage;
        return false;
    }
    if (partitionIndex >= manifest.partitions.size()) {
        outError = "Invalid partition index.";
        return false;
    }

    std::vector<SysImgBlockEntry> index(hdr.blockCount);
    ifs.seekg(static_cast<std::streamoff>(hdr.blockIndexOffset), std::ios::beg);
    ifs.read(reinterpret_cast<char*>(index.data()), static_cast<std::streamsize>(hdr.blockIndexLength));
    if (static_cast<uint64_t>(ifs.gcount()) != hdr.blockIndexLength) {
        outError = "Truncated block index table.";
        return false;
    }

    std::wstring wTarget = targetPath.wstring();
    bool isDevice = wTarget.rfind(L"\\\\.\\", 0) == 0 || wTarget.rfind(L"\\\\?\\", 0) == 0;
    HANDLE hOut = CreateFileW(
        wTarget.c_str(),
        GENERIC_WRITE | GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        isDevice ? OPEN_EXISTING : OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr
    );
    if (hOut == INVALID_HANDLE_VALUE) {
        outError = "Failed opening restore target (Error " + std::to_string(GetLastError()) + ").";
        return false;
    }

    std::vector<uint8_t> storedBuf;
    std::vector<uint8_t> plainCompBuf;
    std::vector<uint8_t> rawBuf;
    std::vector<uint8_t> zeroBuf(hdr.blockSize, 0);

    uint64_t restoredBytes = 0;
    uint64_t partTotal = manifest.partitions[partitionIndex].sizeBytes;
    if (progress) progress->totalBytes = std::max<uint64_t>(progress->totalBytes.load(), partTotal);

    for (uint32_t i = 0; i < hdr.blockCount; ++i) {
        const auto& blk = index[i];
        if (blk.partitionIndex != partitionIndex) continue;
        if (progress && progress->cancelRequested.load()) {
            CloseHandle(hOut);
            outError = "Restore cancelled by user.";
            return false;
        }

        const uint8_t* writePtr = nullptr;
        if ((blk.flags & PDSYS_BLK_ALL_ZERO) != 0) {
            if (zeroBuf.size() < blk.rawSize) zeroBuf.resize(blk.rawSize, 0);
            writePtr = zeroBuf.data();
        } else {
            storedBuf.resize(blk.storedSize);
            ifs.seekg(static_cast<std::streamoff>(blk.dataOffset), std::ios::beg);
            ifs.read(reinterpret_cast<char*>(storedBuf.data()), blk.storedSize);
            if (static_cast<uint32_t>(ifs.gcount()) != blk.storedSize) {
                CloseHandle(hOut);
                outError = "Truncated block data in image.";
                return false;
            }
            const std::vector<uint8_t>* stage = &storedBuf;
            if ((blk.flags & PDSYS_BLK_ENCRYPTED) != 0) {
                if (!CryptoHash::DecryptAES256(storedBuf, password, plainCompBuf)) {
                    CloseHandle(hOut);
                    outError = "Block decryption failed (wrong password or corrupted data).";
                    return false;
                }
                stage = &plainCompBuf;
            }
            if ((blk.flags & PDSYS_BLK_COMPRESSED) != 0) {
                rawBuf.resize(blk.rawSize);
                mz_ulong dstLen = blk.rawSize;
                if (mz_uncompress(rawBuf.data(), &dstLen, stage->data(), static_cast<mz_ulong>(stage->size())) != MZ_OK ||
                    dstLen != blk.rawSize) {
                    CloseHandle(hOut);
                    outError = "Block decompression failed.";
                    return false;
                }
            } else {
                rawBuf = *stage;
            }
            if (verifySha256) {
                uint8_t digest[32]{};
                CryptoHash::ComputeSHA256Raw(rawBuf.data(), rawBuf.size(), digest);
                if (std::memcmp(digest, blk.rawSha256, 32) != 0) {
                    CloseHandle(hOut);
                    outError = "SHA-256 checksum mismatch on restored block " + std::to_string(i) + ".";
                    return false;
                }
            }
            writePtr = rawBuf.data();
        }

        if (!WriteExactAt(hOut, targetOffset + blk.volumeOffset, writePtr, blk.rawSize)) {
            CloseHandle(hOut);
            outError = "Failed writing restored block to target (Error " + std::to_string(GetLastError()) + ").";
            return false;
        }
        restoredBytes += blk.rawSize;
        if (progress && partTotal > 0) {
            progress->bytesWritten = restoredBytes;
            progress->percent = std::min(0.99, static_cast<double>(restoredBytes) / static_cast<double>(partTotal));
        }
    }

    FlushFileBuffers(hOut);
    CloseHandle(hOut);
    return true;
}

bool SystemImageEngine::StartSystemBackup(
    const std::filesystem::path& outputPath,
    const std::string& profileName,
    int compressionLevel,
    bool encrypt,
    const std::string& password,
    std::string& outError
) {
    if (m_progress.isRunning.load()) {
        outError = "A system imaging operation is already running.";
        return false;
    }
    JoinWorkerIfDone();
    ResetProgress();
    m_progress.isRunning = true;
    {
        std::lock_guard<std::mutex> lk(m_progress.msgMutex);
        m_progress.operationName = "System Backup";
        m_progress.statusMessage = "Analyzing Windows system disk & partitions...";
    }

    std::lock_guard<std::mutex> lk(m_workerMutex);
    m_worker = std::thread([this, outputPath, profileName, compressionLevel, encrypt, password]() {
        SystemBackupPlan plan = BuildSystemBackupPlan();
        if (!plan.success) {
            SetProgressErr(&m_progress, plan.errorMessage);
            m_progress.isSuccess = false;
            m_progress.isFinished = true;
            m_progress.isRunning = false;
            return;
        }

        std::vector<std::unique_ptr<ScopedVssSnapshot>> vssGuards;
        bool anyVss = false;
        std::vector<RawSourcePartition> sources;
        sources.reserve(plan.systemPartitions.size());

        for (const auto& p : plan.systemPartitions) {
            RawSourcePartition sp;
            sp.info = p;
            if (!p.driveLetter.empty() && ToLowerAscii(p.fileSystem) == "ntfs") {
                SetProgressMsg(&m_progress, "Creating live VSS snapshot for " + p.driveLetter + "...");
                auto guard = std::make_unique<ScopedVssSnapshot>();
                std::string vssErr;
                if (guard->Create(p.driveLetter + "\\", vssErr)) {
                    sp.rawDevicePath = guard->deviceObject;
                    sp.deviceBaseOffset = 0;
                    vssGuards.push_back(std::move(guard));
                    anyVss = true;
                } else {
                    SystemTools::AppendToolLog("SystemBackup", vssErr + " — falling back to raw disk read.");
                    sp.rawDevicePath = "\\\\.\\PhysicalDrive" + std::to_string(p.diskNumber);
                    sp.deviceBaseOffset = p.offsetBytes;
                }
            } else {
                sp.rawDevicePath = "\\\\.\\PhysicalDrive" + std::to_string(p.diskNumber);
                sp.deviceBaseOffset = p.offsetBytes;
            }
            sources.push_back(std::move(sp));
        }

        // Capture MBR / GPT primary header & backup table
        std::vector<uint8_t> leadIn = ReadRawDiskSlice(plan.osDisk.diskNumber, 0, PDSYS_DEFAULT_BLOCK_SIZE);
        std::vector<uint8_t> gptBackup;
        uint64_t backupLen = 34ull * std::max<uint32_t>(512, plan.osDisk.sectorSize);
        if (plan.osDisk.partitionStyle == "GPT" && plan.osDisk.sizeBytes > backupLen) {
            gptBackup = ReadRawDiskSlice(plan.osDisk.diskNumber, plan.osDisk.sizeBytes - backupLen, static_cast<size_t>(backupLen));
        }

        SystemImageManifestInfo meta;
        meta.backupId = Catalog::GenerateBackupId();
        meta.profileName = profileName.empty() ? "Windows System Backup" : profileName;
        meta.backupMode = "system";
        meta.osCaption = plan.osCaption;
        meta.sourceDiskStyle = plan.osDisk.partitionStyle;
        meta.sourceDiskNumber = plan.osDisk.diskNumber;
        meta.sourceDiskSizeBytes = plan.osDisk.sizeBytes;
        meta.sectorSize = plan.osDisk.sectorSize;
        meta.hasVssSnapshot = anyVss;

        std::string err;
        bool ok = CreateImageFromSources(meta, sources, leadIn, gptBackup, outputPath, compressionLevel, encrypt, password, &m_progress, err);
        if (!ok) {
            SetProgressErr(&m_progress, err);
            SetProgressMsg(&m_progress, err);
        } else {
            std::string doneMsg = "System image created successfully (" + std::to_string(plan.systemPartitions.size()) + " partitions captured).";
            SetProgressMsg(&m_progress, doneMsg);
            ActivityLog::AddEvent({Catalog::GetCurrentTimestampIso(), "System Backup", meta.profileName,
                                   ExtData::WideToUtf8(outputPath.wstring()),
                                   static_cast<uint64_t>(plan.systemPartitions.size()),
                                   m_progress.bytesRead.load(), m_progress.bytesWritten.load(), 0, true, doneMsg});
        }
        m_progress.isSuccess = ok;
        m_progress.isFinished = true;
        m_progress.isRunning = false;
    });
    return true;
}

bool SystemImageEngine::StartDiskPartitionBackup(
    int diskNumber,
    const std::vector<int>& partitionNumbers,
    const std::filesystem::path& outputPath,
    const std::string& profileName,
    int compressionLevel,
    bool encrypt,
    const std::string& password,
    std::string& outError
) {
    if (m_progress.isRunning.load()) {
        outError = "A system imaging operation is already running.";
        return false;
    }
    JoinWorkerIfDone();
    ResetProgress();
    m_progress.isRunning = true;
    {
        std::lock_guard<std::mutex> lk(m_progress.msgMutex);
        m_progress.operationName = "Disk/Partition Backup";
        m_progress.statusMessage = "Inspecting selected disk partitions...";
    }

    std::lock_guard<std::mutex> lk(m_workerMutex);
    m_worker = std::thread([this, diskNumber, partitionNumbers, outputPath, profileName, compressionLevel, encrypt, password]() {
        auto disks = EnumerateDisksAndPartitions();
        const SystemDiskInfo* targetDisk = nullptr;
        for (const auto& d : disks) {
            if (d.diskNumber == diskNumber) { targetDisk = &d; break; }
        }
        if (!targetDisk) {
            SetProgressErr(&m_progress, "Selected disk not found.");
            m_progress.isSuccess = false;
            m_progress.isFinished = true;
            m_progress.isRunning = false;
            return;
        }

        std::vector<std::unique_ptr<ScopedVssSnapshot>> vssGuards;
        bool anyVss = false;
        std::vector<RawSourcePartition> sources;
        for (const auto& p : targetDisk->partitions) {
            if (!partitionNumbers.empty() &&
                std::find(partitionNumbers.begin(), partitionNumbers.end(), p.partitionNumber) == partitionNumbers.end()) {
                continue;
            }
            RawSourcePartition sp;
            sp.info = p;
            if (!p.driveLetter.empty() && ToLowerAscii(p.fileSystem) == "ntfs") {
                auto guard = std::make_unique<ScopedVssSnapshot>();
                std::string vssErr;
                if (guard->Create(p.driveLetter + "\\", vssErr)) {
                    sp.rawDevicePath = guard->deviceObject;
                    sp.deviceBaseOffset = 0;
                    vssGuards.push_back(std::move(guard));
                    anyVss = true;
                } else {
                    sp.rawDevicePath = "\\\\.\\PhysicalDrive" + std::to_string(p.diskNumber);
                    sp.deviceBaseOffset = p.offsetBytes;
                }
            } else {
                sp.rawDevicePath = "\\\\.\\PhysicalDrive" + std::to_string(p.diskNumber);
                sp.deviceBaseOffset = p.offsetBytes;
            }
            sources.push_back(std::move(sp));
        }

        if (sources.empty()) {
            SetProgressErr(&m_progress, "No matching partitions found on Disk " + std::to_string(diskNumber) + ".");
            m_progress.isSuccess = false;
            m_progress.isFinished = true;
            m_progress.isRunning = false;
            return;
        }

        std::vector<uint8_t> leadIn = ReadRawDiskSlice(targetDisk->diskNumber, 0, PDSYS_DEFAULT_BLOCK_SIZE);
        std::vector<uint8_t> gptBackup;
        uint64_t backupLen = 34ull * std::max<uint32_t>(512, targetDisk->sectorSize);
        if (targetDisk->partitionStyle == "GPT" && targetDisk->sizeBytes > backupLen) {
            gptBackup = ReadRawDiskSlice(targetDisk->diskNumber, targetDisk->sizeBytes - backupLen, static_cast<size_t>(backupLen));
        }

        SystemImageManifestInfo meta;
        meta.backupId = Catalog::GenerateBackupId();
        meta.profileName = profileName.empty() ? ("Disk " + std::to_string(diskNumber) + " Image") : profileName;
        meta.backupMode = partitionNumbers.empty() ? "disk" : "partition";
        meta.osCaption = QueryOsCaption();
        meta.sourceDiskStyle = targetDisk->partitionStyle;
        meta.sourceDiskNumber = targetDisk->diskNumber;
        meta.sourceDiskSizeBytes = targetDisk->sizeBytes;
        meta.sectorSize = targetDisk->sectorSize;
        meta.hasVssSnapshot = anyVss;

        std::string err;
        bool ok = CreateImageFromSources(meta, sources, leadIn, gptBackup, outputPath, compressionLevel, encrypt, password, &m_progress, err);
        if (!ok) {
            SetProgressErr(&m_progress, err);
            SetProgressMsg(&m_progress, err);
        } else {
            std::string doneMsg = "Disk/Partition image completed successfully (" + std::to_string(sources.size()) + " partition(s)).";
            SetProgressMsg(&m_progress, doneMsg);
            ActivityLog::AddEvent({Catalog::GetCurrentTimestampIso(),
                                   partitionNumbers.empty() ? "Disk Backup" : "Partition Backup",
                                   meta.profileName,
                                   ExtData::WideToUtf8(outputPath.wstring()),
                                   static_cast<uint64_t>(sources.size()),
                                   m_progress.bytesRead.load(), m_progress.bytesWritten.load(), 0, true, doneMsg});
        }
        m_progress.isSuccess = ok;
        m_progress.isFinished = true;
        m_progress.isRunning = false;
    });
    return true;
}

bool SystemImageEngine::StartRestoreImage(
    const std::filesystem::path& imagePath,
    const std::string& password,
    int targetDiskNumber,
    int sourcePartitionIndexOrMinus1,
    const std::string& targetPartitionDriveOrEmpty,
    bool repairBootWithBcdboot,
    std::string& outError
) {
    if (m_progress.isRunning.load()) {
        outError = "A system imaging operation is already running.";
        return false;
    }

    auto disks = EnumerateDisksAndPartitions();
    bool inWinPE = IsRunningInWinPE();

    // Critical safety guard: never overwrite the live running Windows OS disk outside WinPE
    if (!inWinPE) {
        for (const auto& d : disks) {
            if (d.diskNumber == targetDiskNumber && (d.isBootDisk || d.isSystemDisk) && sourcePartitionIndexOrMinus1 < 0) {
                outError = "Safety lock: Cannot overwrite the currently running Windows OS disk (#" +
                           std::to_string(targetDiskNumber) + "). Boot from the Emergency Disk / WinPE USB for bare-metal restore, or select a secondary blank disk.";
                return false;
            }
        }
    }

    JoinWorkerIfDone();
    ResetProgress();
    m_progress.isRunning = true;
    {
        std::lock_guard<std::mutex> lk(m_progress.msgMutex);
        m_progress.operationName = "System/Disk Restore";
        m_progress.statusMessage = "Validating system image & target disk...";
    }

    std::lock_guard<std::mutex> lk(m_workerMutex);
    m_worker = std::thread([this, imagePath, password, targetDiskNumber, sourcePartitionIndexOrMinus1, targetPartitionDriveOrEmpty, repairBootWithBcdboot]() {
        SystemImageManifestInfo m = ReadImageManifest(imagePath, password);
        if (!m.success) {
            SetProgressErr(&m_progress, m.errorMessage);
            m_progress.isSuccess = false;
            m_progress.isFinished = true;
            m_progress.isRunning = false;
            return;
        }

        std::string err;
        if (sourcePartitionIndexOrMinus1 >= 0) {
            std::string drv = NormalizeDrive(targetPartitionDriveOrEmpty);
            if (drv.empty()) {
                SetProgressErr(&m_progress, "Please select a target partition drive letter.");
                m_progress.isSuccess = false;
                m_progress.isFinished = true;
                m_progress.isRunning = false;
                return;
            }
            std::filesystem::path targetDev("\\\\.\\" + drv);
            bool ok = RestorePartitionFromImageToFile(
                imagePath, password, static_cast<uint32_t>(sourcePartitionIndexOrMinus1),
                targetDev, 0, true, &m_progress, err);
            if (!ok) {
                SetProgressErr(&m_progress, err);
                SetProgressMsg(&m_progress, err);
            } else {
                std::string doneMsg = "Partition restored cleanly to " + drv + ".";
                SetProgressMsg(&m_progress, doneMsg);
                ActivityLog::AddEvent({Catalog::GetCurrentTimestampIso(), "Partition Restore", m.profileName,
                                       ExtData::WideToUtf8(imagePath.wstring()), 1,
                                       m_progress.bytesRead.load(), m_progress.bytesWritten.load(), 0, true, doneMsg});
            }
            m_progress.isSuccess = ok;
            m_progress.isFinished = true;
            m_progress.isRunning = false;
            return;
        }

        // Full disk bare-metal restore onto targetDiskNumber
        std::ifstream ifs(imagePath, std::ios::binary);
        SysImgHeader hdr{};
        if (!LoadAndVerifyHeader(ifs, hdr, err)) {
            SetProgressErr(&m_progress, err);
            m_progress.isSuccess = false;
            m_progress.isFinished = true;
            m_progress.isRunning = false;
            return;
        }

        // Write raw captured partition layout lead-in (MBR / GPT primary)
        std::filesystem::path rawDiskPath("\\\\.\\PhysicalDrive" + std::to_string(targetDiskNumber));
        HANDLE hDisk = CreateFileW(rawDiskPath.wstring().c_str(), GENERIC_WRITE | GENERIC_READ,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hDisk == INVALID_HANDLE_VALUE) {
            SetProgressErr(&m_progress, "Failed opening target PhysicalDrive" + std::to_string(targetDiskNumber) + " (Error " + std::to_string(GetLastError()) + ").");
            m_progress.isSuccess = false;
            m_progress.isFinished = true;
            m_progress.isRunning = false;
            return;
        }
        if (hdr.leadInLength > 0) {
            std::vector<uint8_t> leadIn(static_cast<size_t>(hdr.leadInLength));
            ifs.seekg(static_cast<std::streamoff>(hdr.leadInOffset), std::ios::beg);
            ifs.read(reinterpret_cast<char*>(leadIn.data()), static_cast<std::streamsize>(leadIn.size()));
            WriteExactAt(hDisk, 0, leadIn.data(), leadIn.size());
        }
        FlushFileBuffers(hDisk);
        CloseHandle(hDisk);
        ifs.close();

        // Restore each captured partition at its exact raw offset
        for (uint32_t pi = 0; pi < static_cast<uint32_t>(m.partitions.size()); ++pi) {
            SetProgressMsg(&m_progress, "Restoring partition " + m.partitions[pi].role + " (" + std::to_string(pi + 1) + "/" + std::to_string(m.partitions.size()) + ")...");
            if (!RestorePartitionFromImageToFile(imagePath, password, pi, rawDiskPath, m.partitions[pi].offsetBytes, true, &m_progress, err)) {
                SetProgressErr(&m_progress, err);
                SetProgressMsg(&m_progress, err);
                m_progress.isSuccess = false;
                m_progress.isFinished = true;
                m_progress.isRunning = false;
                return;
            }
        }

        // Refresh disk layout and optionally run bcdboot to make target disk bootable
        if (repairBootWithBcdboot) {
            SetProgressMsg(&m_progress, "Refreshing disk layout & repairing boot configuration (bcdboot)...");
            SystemTools::RunCommandScript(L"Update-Disk -Number " + std::to_wstring(targetDiskNumber) + L" | Out-Null", true, 20000);
        }

        std::string doneMsg = "System image restored to Disk " + std::to_string(targetDiskNumber) + " successfully.";
        SetProgressMsg(&m_progress, doneMsg);
        ActivityLog::AddEvent({Catalog::GetCurrentTimestampIso(), "System Restore", m.profileName,
                               ExtData::WideToUtf8(imagePath.wstring()),
                               static_cast<uint64_t>(m.partitions.size()),
                               m_progress.bytesRead.load(), m_progress.bytesWritten.load(), 0, true, doneMsg});
        m_progress.percent = 1.0;
        m_progress.isSuccess = true;
        m_progress.isFinished = true;
        m_progress.isRunning = false;
    });
    return true;
}

void SystemImageEngine::RequestCancel() {
    m_progress.cancelRequested = true;
}

void SystemImageEngine::ResetProgress() {
    m_progress.isRunning = false;
    m_progress.isFinished = false;
    m_progress.isSuccess = false;
    m_progress.cancelRequested = false;
    m_progress.percent = 0.0;
    m_progress.bytesRead = 0;
    m_progress.bytesWritten = 0;
    m_progress.totalBytes = 0;
    m_progress.skippedZeroBytes = 0;
    m_progress.speedMBs = 0.0;
    m_progress.blocksDone = 0;
    m_progress.blocksTotal = 0;
    std::lock_guard<std::mutex> lk(m_progress.msgMutex);
    m_progress.operationName.clear();
    m_progress.statusMessage.clear();
    m_progress.errorMessage.clear();
    m_progress.outputPath.clear();
}

std::string SystemImageEngine::GetProgressJson() const {
    nlohmann::json j;
    j["isRunning"] = m_progress.isRunning.load();
    j["isFinished"] = m_progress.isFinished.load();
    j["isSuccess"] = m_progress.isSuccess.load();
    j["cancelRequested"] = m_progress.cancelRequested.load();
    j["percent"] = m_progress.percent.load();
    j["bytesRead"] = m_progress.bytesRead.load();
    j["bytesWritten"] = m_progress.bytesWritten.load();
    j["totalBytes"] = m_progress.totalBytes.load();
    j["skippedZeroBytes"] = m_progress.skippedZeroBytes.load();
    j["speedMBs"] = m_progress.speedMBs.load();
    j["blocksDone"] = m_progress.blocksDone.load();
    j["blocksTotal"] = m_progress.blocksTotal.load();
    std::lock_guard<std::mutex> lk(m_progress.msgMutex);
    j["operationName"] = m_progress.operationName;
    j["statusMessage"] = m_progress.statusMessage;
    j["errorMessage"] = m_progress.errorMessage;
    j["outputPath"] = m_progress.outputPath;
    return j.dump();
}

std::string SystemImageEngine::DisksToJson(const std::vector<SystemDiskInfo>& disks) {
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& d : disks) arr.push_back(DiskToJsonObj(d));
    return arr.dump();
}

std::string SystemImageEngine::PlanToJson(const SystemBackupPlan& plan) {
    nlohmann::json sp = nlohmann::json::array();
    for (const auto& p : plan.systemPartitions) sp.push_back(PartitionToJsonObj(p));
    return nlohmann::json({
        {"success", plan.success},
        {"isWinPE", plan.isWinPE},
        {"isElevated", plan.isElevated},
        {"errorMessage", plan.errorMessage},
        {"osCaption", plan.osCaption},
        {"osVersion", plan.osVersion},
        {"osDisk", DiskToJsonObj(plan.osDisk)},
        {"systemPartitions", sp},
        {"totalRawBytes", plan.totalRawBytes},
        {"estimatedUsedBytes", plan.estimatedUsedBytes},
    }).dump();
}

std::string SystemImageEngine::ManifestToJson(const SystemImageManifestInfo& m) {
    nlohmann::json parts = nlohmann::json::array();
    for (const auto& p : m.partitions) parts.push_back(PartitionToJsonObj(p));
    return nlohmann::json({
        {"success", m.success},
        {"isSystemImage", m.isSystemImage},
        {"isEncrypted", m.isEncrypted},
        {"requiresPassword", m.requiresPassword},
        {"hasVssSnapshot", m.hasVssSnapshot},
        {"errorMessage", m.errorMessage},
        {"backupId", m.backupId},
        {"profileName", m.profileName},
        {"backupMode", m.backupMode},
        {"timestampIso", m.timestampIso},
        {"osCaption", m.osCaption},
        {"sourceDiskStyle", m.sourceDiskStyle},
        {"sourceDiskNumber", m.sourceDiskNumber},
        {"sourceDiskSizeBytes", m.sourceDiskSizeBytes},
        {"sectorSize", m.sectorSize},
        {"compressionLevel", m.compressionLevel},
        {"blockSize", m.blockSize},
        {"blockCount", m.blockCount},
        {"totalRawBytes", m.totalRawBytes},
        {"totalStoredBytes", m.totalStoredBytes},
        {"skippedZeroBytes", m.skippedZeroBytes},
        {"partitions", parts},
    }).dump();
}

std::string SystemImageEngine::VerifyToJson(const SystemImageVerifyResult& v) {
    return nlohmann::json({
        {"success", v.success},
        {"isEncrypted", v.isEncrypted},
        {"wrongPassword", v.wrongPassword},
        {"totalBlocks", v.totalBlocks},
        {"verifiedBlocks", v.verifiedBlocks},
        {"zeroBlocks", v.zeroBlocks},
        {"corruptedBlocks", v.corruptedBlocks},
        {"totalRawBytes", v.totalRawBytes},
        {"summaryMessage", v.summaryMessage},
        {"manifest", nlohmann::json::parse(ManifestToJson(v.manifest))},
    }).dump();
}

} // namespace PreserveData
#else
#include "../platform/posix/SystemImageEnginePosix.inc"
#endif
