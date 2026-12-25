#define NOMINMAX
#include "Compressor.hpp"
#include "Catalog.hpp"
#include "CryptoHash.hpp"
#include "RangeCoder.hpp"
#include "LzmaEngine.hpp"
#include "FastCDC.hpp"
#include "FormatFilter.hpp"
#include "DeltaEngine.hpp"
#include "PlatformCompat.hpp"
#include "../../third_party/miniz/miniz.h"

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#include <compressapi.h>
#pragma comment(lib, "Cabinet.lib")
#else
#include <fcntl.h>
#include <openssl/rand.h>
#include <unistd.h>
#endif

#include <algorithm>
#include <array>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#pragma comment(lib, "Cabinet.lib")

namespace PreserveData {

namespace {

std::wstring Utf8ToWidePath(const std::string& s) {
    return Platform::Utf8ToWide(s);
}

std::string NormalizeZipPath(const std::string& path) {
    std::string result = path;
    std::replace(result.begin(), result.end(), '\\', '/');
    while (!result.empty() && result.front() == '/') {
        result.erase(0, 1);
    }
    return result;
}

uint32_t ComputeHeaderCrc32(const PDIHeader& hdr) {
    return static_cast<uint32_t>(
        mz_crc32(MZ_CRC32_INIT, reinterpret_cast<const unsigned char*>(&hdr) + 20, sizeof(PDIHeader) - 20)
    );
}

uint32_t ComputeCrc32(const void* data, size_t len) {
    if (!data || len == 0) return static_cast<uint32_t>(MZ_CRC32_INIT);
    return static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, static_cast<const unsigned char*>(data), len));
}

bool MatchesSelection(const std::string& relPath, const std::vector<std::string>& itemsToExtract) {
    if (itemsToExtract.empty()) return true;
    std::string norm = NormalizeZipPath(relPath);
    for (const auto& selRaw : itemsToExtract) {
        std::string sel = NormalizeZipPath(selRaw);
        if (norm == sel || norm.starts_with(sel + "/")) return true;
    }
    return false;
}

std::filesystem::path ResolveConflictPath(const std::filesystem::path& initialPath, int conflictPolicy, bool& outShouldSkip) {
    outShouldSkip = false;
    std::error_code ec;
    if (!std::filesystem::exists(initialPath, ec)) {
        return initialPath;
    }
    if (conflictPolicy == 1) { // Skip
        outShouldSkip = true;
        return initialPath;
    }
    if (conflictPolicy == 2) { // KeepBothWithTimestamp
        auto now = std::chrono::system_clock::now();
        auto in_t = std::chrono::system_clock::to_time_t(now);
        std::tm bt{};
#ifdef _WIN32
        localtime_s(&bt, &in_t);
#else
        localtime_r(&in_t, &bt);
#endif
        char timeBuf[32]{};
        std::strftime(timeBuf, sizeof(timeBuf), "_restored_%Y%m%d_%H%M%S", &bt);
        std::filesystem::path stem = initialPath.stem();
        std::filesystem::path ext = initialPath.extension();
        std::filesystem::path cand = initialPath.parent_path() / Utf8ToPath(PathToUtf8(stem) + timeBuf + PathToUtf8(ext));
        int suffix = 1;
        while (std::filesystem::exists(cand, ec)) {
            cand = initialPath.parent_path() / Utf8ToPath(PathToUtf8(stem) + timeBuf + "_" + std::to_string(suffix++) + PathToUtf8(ext));
        }
        return cand;
    }
    return initialPath; // Overwrite
}

void ApplyFileTimestamp(const std::filesystem::path& path, int64_t epochSec) {
    if (epochSec <= 0) return;
    std::error_code ec;
    auto sctp = std::chrono::system_clock::time_point(std::chrono::seconds(epochSec));
    auto ftime = std::filesystem::file_time_type::clock::now() + (sctp - std::chrono::system_clock::now());
    std::filesystem::last_write_time(path, ftime, ec);
}

#ifdef _WIN32
// Thread-local Win32 XPRESS_HUFF compressor/decompressor cache
struct ThreadXpressCache {
    COMPRESSOR_HANDLE comp = NULL;
    DECOMPRESSOR_HANDLE decomp = NULL;

    ~ThreadXpressCache() {
        if (comp) CloseCompressor(comp);
        if (decomp) CloseDecompressor(decomp);
    }

    COMPRESSOR_HANDLE GetComp() {
        if (!comp) {
            if (!CreateCompressor(COMPRESS_ALGORITHM_XPRESS_HUFF | COMPRESS_RAW, NULL, &comp)) {
                comp = NULL;
            }
        } else {
            ResetCompressor(comp);
        }
        return comp;
    }

    DECOMPRESSOR_HANDLE GetDecomp() {
        if (!decomp) {
            if (!CreateDecompressor(COMPRESS_ALGORITHM_XPRESS_HUFF | COMPRESS_RAW, NULL, &decomp)) {
                decomp = NULL;
            }
        } else {
            ResetDecompressor(decomp);
        }
        return decomp;
    }
};

ThreadXpressCache& GetXpressCache() {
    thread_local ThreadXpressCache cache;
    return cache;
}
#endif

struct DigestKey {
    uint64_t w[4];
    bool operator==(const DigestKey& o) const {
        return w[0] == o.w[0] && w[1] == o.w[1] && w[2] == o.w[2] && w[3] == o.w[3];
    }
};

struct DigestKeyHash {
    size_t operator()(const DigestKey& k) const noexcept {
        uint64_t x = k.w[0] ^ (k.w[1] * 0x9E3779B97F4A7C15ULL);
        x ^= (k.w[2] * 0xBF58476D1CE4E5B9ULL);
        x ^= (k.w[3] >> 17);
        return static_cast<size_t>(x ^ (x >> 32));
    }
};

inline DigestKey BytesToDigestKey(const uint8_t d[32]) {
    DigestKey k;
    memcpy(k.w, d, 32);
    return k;
}

#pragma pack(push, 1)
struct PDSealHeader {
    char magic[16];        // "PDSEAL01\0..." (exclusive Preserve Data Studio container seal)
    uint32_t version;      // 1
    uint32_t flags;        // 1
    uint8_t salt[16];      // Per-archive random salt
    uint64_t plainSize;    // Exact sealed payload byte length
    uint8_t headerMac[16]; // First 16 bytes of keyed SHA-256 over header[0..48]
};
#pragma pack(pop)
static_assert(sizeof(PDSealHeader) == 64, "PDSealHeader must be 64 bytes");

inline void GetSealMasterSecret(uint8_t out[32]) {
    // Obfuscated application seal secret derived at runtime so static binary/file tools see no literal marker
    static constexpr uint8_t kMasked[32] = {
        0xD7, 0x3A, 0x91, 0x5C, 0xE2, 0x48, 0x19, 0xB4,
        0x7F, 0xC6, 0x22, 0xA5, 0x0E, 0x8D, 0x63, 0xF1,
        0x44, 0x9B, 0x37, 0xE8, 0x51, 0x1A, 0xD2, 0x6E,
        0x83, 0x25, 0xB9, 0x4F, 0xC0, 0x76, 0x09, 0xE4
    };
    for (int i = 0; i < 32; ++i) {
        out[i] = static_cast<uint8_t>(kMasked[i] ^ (0x5A + (i * 17)));
    }
}

inline void ComputeSealHeaderMac(const PDSealHeader& hdr, uint8_t outMac16[16]) {
    uint8_t secret[32]{};
    GetSealMasterSecret(secret);
    uint8_t buf[32 + 48]{};
    memcpy(buf, secret, 32);
    memcpy(buf + 32, &hdr, 48);
    uint8_t digest[32]{};
    CryptoHash::ComputeSHA256Raw(buf, sizeof(buf), digest);
    memcpy(outMac16, digest, 16);
}

inline void DeriveSealKeyWords(const uint8_t salt[16], uint64_t outKw[4]) {
    uint8_t secret[32]{};
    GetSealMasterSecret(secret);
    uint8_t seed[32 + 16 + 11]{};
    memcpy(seed, secret, 32);
    memcpy(seed + 32, salt, 16);
    memcpy(seed + 48, "PDS-SEAL-V1", 11);
    uint8_t digest[32]{};
    CryptoHash::ComputeSHA256Raw(seed, sizeof(seed), digest);
    memcpy(outKw, digest, 32);
}

inline uint64_t SplitMixStep(uint64_t z) {
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

inline uint64_t SealWordAt(const uint64_t kw[4], uint64_t wordIdx) {
    uint64_t a = kw[0] ^ (wordIdx * 0x9E3779B97F4A7C15ULL);
    uint64_t b = kw[1] + (wordIdx * 0xD6E8FEB86659FD93ULL);
    return SplitMixStep(a) ^ SplitMixStep(b ^ kw[2]) ^ kw[3];
}

void PreserveSealTransform(const uint64_t kw[4], uint64_t streamOffset, uint8_t* buf, size_t len) {
    if (!buf || len == 0) return;
    size_t i = 0;
    uint64_t pos = streamOffset;
    while (i < len && (pos & 7ULL) != 0) {
        uint64_t ks = SealWordAt(kw, pos >> 3);
        buf[i] ^= static_cast<uint8_t>(ks >> ((pos & 7ULL) * 8ULL));
        i++;
        pos++;
    }
    while (i + 8 <= len) {
        uint64_t ks = SealWordAt(kw, pos >> 3);
        uint64_t v = 0;
        memcpy(&v, buf + i, 8);
        v ^= ks;
        memcpy(buf + i, &v, 8);
        i += 8;
        pos += 8;
    }
    while (i < len) {
        uint64_t ks = SealWordAt(kw, pos >> 3);
        buf[i] ^= static_cast<uint8_t>(ks >> ((pos & 7ULL) * 8ULL));
        i++;
        pos++;
    }
}

// Transparent reader across proprietary PDSEAL01, streaming PDCRYPT02, legacy PDCRYPT01, and legacy plain PDSIMG01-05
class ArchiveStreamReader {
public:
    bool Open(const std::filesystem::path& path, const std::string& password) {
        Close();
        std::error_code ec;
        uint64_t diskSize = std::filesystem::file_size(path, ec);
        if (ec) return false;

        EncryptedFormat encFmt = CryptoHash::DetectEncryptionFormat(path);
        if (encFmt == EncryptedFormat::ChunkedV2) {
            if (password.empty()) return false;
            if (!m_v2Reader.Open(path, password)) return false;
            m_mode = Mode::CryptV2;
            m_plainSize = m_v2Reader.GetPlainSize();
            return true;
        }
        if (encFmt == EncryptedFormat::LegacyV1) {
            if (password.empty()) return false;
            std::ifstream f(path, std::ios::binary);
            if (!f.is_open()) return false;
            std::vector<uint8_t> cipher(static_cast<size_t>(diskSize));
            f.read(reinterpret_cast<char*>(cipher.data()), diskSize);
            f.close();
            if (!CryptoHash::DecryptAES256(cipher, password, m_legacyPlain)) return false;
            m_mode = Mode::Memory;
            m_plainSize = m_legacyPlain.size();
            return true;
        }

        m_plainFile.open(path, std::ios::binary);
        if (!m_plainFile.is_open()) return false;

        if (diskSize >= sizeof(PDSealHeader)) {
            PDSealHeader hdr{};
            m_plainFile.read(reinterpret_cast<char*>(&hdr), sizeof(PDSealHeader));
            if (m_plainFile.gcount() == static_cast<std::streamsize>(sizeof(PDSealHeader)) &&
                memcmp(hdr.magic, "PDSEAL01", 8) == 0 && hdr.version == 1) {
                uint8_t expectedMac[16]{};
                ComputeSealHeaderMac(hdr, expectedMac);
                if (memcmp(expectedMac, hdr.headerMac, 16) != 0) {
                    m_plainFile.close();
                    return false;
                }
                uint64_t avail = diskSize - sizeof(PDSealHeader);
                if (hdr.plainSize > avail) {
                    m_plainFile.close();
                    return false;
                }
                DeriveSealKeyWords(hdr.salt, m_sealKeyWords);
                m_mode = Mode::SealV1;
                m_plainSize = hdr.plainSize;
                return true;
            }
            m_plainFile.clear();
            m_plainFile.seekg(0, std::ios::beg);
        }

        m_mode = Mode::PlainFile;
        m_plainSize = diskSize;
        return true;
    }

    uint64_t GetSize() const { return m_plainSize; }

    bool ReadAt(uint64_t offset, size_t size, void* outBuf) {
        if (size == 0) return true;
        if (offset + size > m_plainSize) return false;
        if (m_mode == Mode::CryptV2) {
            return m_v2Reader.ReadAt(offset, size, outBuf);
        }
        if (m_mode == Mode::Memory) {
            memcpy(outBuf, m_legacyPlain.data() + offset, size);
            return true;
        }
        if (m_mode == Mode::SealV1) {
            m_plainFile.clear();
            m_plainFile.seekg(static_cast<std::streamoff>(sizeof(PDSealHeader) + offset), std::ios::beg);
            m_plainFile.read(static_cast<char*>(outBuf), static_cast<std::streamsize>(size));
            if (m_plainFile.gcount() != static_cast<std::streamsize>(size)) return false;
            PreserveSealTransform(m_sealKeyWords, offset, static_cast<uint8_t*>(outBuf), size);
            return true;
        }
        if (m_mode == Mode::PlainFile) {
            m_plainFile.clear();
            m_plainFile.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
            m_plainFile.read(static_cast<char*>(outBuf), static_cast<std::streamsize>(size));
            return m_plainFile.gcount() == static_cast<std::streamsize>(size);
        }
        return false;
    }

    void Close() {
        m_v2Reader.Close();
        m_legacyPlain.clear();
        m_legacyPlain.shrink_to_fit();
        memset(m_sealKeyWords, 0, sizeof(m_sealKeyWords));
        if (m_plainFile.is_open()) m_plainFile.close();
        m_mode = Mode::None;
        m_plainSize = 0;
    }

private:
    enum class Mode { None, PlainFile, SealV1, CryptV2, Memory };
    Mode m_mode = Mode::None;
    uint64_t m_plainSize = 0;
    std::ifstream m_plainFile;
    CryptoHash::CryptV2Reader m_v2Reader;
    std::vector<uint8_t> m_legacyPlain;
    uint64_t m_sealKeyWords[4]{};
};

// Transparent writer creating exclusive proprietary PDSEAL01 (unencrypted) OR streaming chunked PDCRYPT02 (encrypted) .pdi
class ArchiveStreamWriter {
public:
    bool Open(const std::filesystem::path& path, const std::string& password) {
        Close();
        if (!password.empty()) {
            if (!m_v2Writer.Open(path, password)) return false;
            m_encrypted = true;
            m_sealed = false;
            m_open = true;
            return true;
        }
        m_file.open(path, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
        if (!m_file.is_open()) return false;

        memset(&m_sealHdr, 0, sizeof(m_sealHdr));
        memcpy(m_sealHdr.magic, "PDSEAL01", 8);
        m_sealHdr.version = 1;
        m_sealHdr.flags = 1;
#ifdef _WIN32
        BCryptGenRandom(NULL, m_sealHdr.salt, sizeof(m_sealHdr.salt), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
#else
        RAND_bytes(m_sealHdr.salt, static_cast<int>(sizeof(m_sealHdr.salt)));
#endif
        DeriveSealKeyWords(m_sealHdr.salt, m_sealKeyWords);

        // Write placeholder 64-byte PDSEAL01 header; finalized with plainSize + headerMac on Close()
        m_file.write(reinterpret_cast<const char*>(&m_sealHdr), sizeof(PDSealHeader));
        if (!m_file.good()) {
            m_file.close();
            return false;
        }

        m_sealScratch.resize(65536);
        m_encrypted = false;
        m_sealed = true;
        m_written = 0;
        m_open = true;
        return true;
    }

    bool Write(const void* data, size_t size) {
        if (!m_open) return false;
        if (size == 0) return true;
        if (m_encrypted) {
            if (!m_v2Writer.Write(data, size)) return false;
            m_written += size;
            return true;
        }
        if (m_sealed) {
            const uint8_t* ptr = static_cast<const uint8_t*>(data);
            size_t rem = size;
            while (rem > 0) {
                size_t chunk = std::min<size_t>(rem, m_sealScratch.size());
                memcpy(m_sealScratch.data(), ptr, chunk);
                PreserveSealTransform(m_sealKeyWords, m_written, m_sealScratch.data(), chunk);
                m_file.write(reinterpret_cast<const char*>(m_sealScratch.data()), static_cast<std::streamsize>(chunk));
                if (!m_file.good()) return false;
                m_written += chunk;
                ptr += chunk;
                rem -= chunk;
            }
            return true;
        }
        m_file.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
        if (!m_file.good()) return false;
        m_written += size;
        return true;
    }

    uint64_t Tell() const { return m_written; }

    bool PatchAtZero(const void* data, size_t size) {
        if (!m_open) return false;
        if (m_encrypted) {
            return m_v2Writer.PatchAtZero(data, size);
        }
        if (m_sealed) {
            std::vector<uint8_t> buf(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
            PreserveSealTransform(m_sealKeyWords, 0, buf.data(), buf.size());
            m_file.seekp(static_cast<std::streamoff>(sizeof(PDSealHeader)), std::ios::beg);
            m_file.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
            return m_file.good();
        }
        m_file.seekp(0, std::ios::beg);
        m_file.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
        return m_file.good();
    }

    bool Close() {
        if (!m_open) return true;
        m_open = false;
        if (m_encrypted) return m_v2Writer.Close();
        bool ok = true;
        if (m_sealed && m_file.is_open()) {
            m_sealHdr.plainSize = m_written;
            ComputeSealHeaderMac(m_sealHdr, m_sealHdr.headerMac);
            m_file.clear();
            m_file.seekp(0, std::ios::beg);
            m_file.write(reinterpret_cast<const char*>(&m_sealHdr), sizeof(PDSealHeader));
            ok = m_file.good();
        }
        if (m_file.is_open()) m_file.close();
        memset(m_sealKeyWords, 0, sizeof(m_sealKeyWords));
        return ok;
    }

private:
    bool m_open = false;
    bool m_encrypted = false;
    bool m_sealed = false;
    uint64_t m_written = 0;
    std::fstream m_file;
    CryptoHash::CryptV2Writer m_v2Writer;
    PDSealHeader m_sealHdr{};
    uint64_t m_sealKeyWords[4]{};
    std::vector<uint8_t> m_sealScratch;
};

template <typename T>
bool CompressVector(const std::vector<T>& items, std::vector<uint8_t>& outComp, uint32_t& outOrigSize) {
    outOrigSize = static_cast<uint32_t>(items.size() * sizeof(T));
    if (outOrigSize == 0) {
        outComp.clear();
        return true;
    }
    return Compressor::DeflateBuffer(items.data(), outOrigSize, outComp, CompressionLevel::Standard);
}

template <typename T>
bool ReadAndDecompressVector(ArchiveStreamReader& reader, uint64_t offset, uint32_t compSize, uint32_t origSize, std::vector<T>& outItems) {
    outItems.clear();
    if (origSize == 0) return true;
    if (origSize % sizeof(T) != 0) return false;
    std::vector<uint8_t> comp(compSize);
    if (!reader.ReadAt(offset, compSize, comp.data())) return false;
    std::vector<uint8_t> plain;
    if (!Compressor::InflateBuffer(comp.data(), comp.size(), origSize, plain)) return false;
    outItems.resize(origSize / sizeof(T));
    memcpy(outItems.data(), plain.data(), origSize);
    return true;
}

bool CompressBlockPayload(
    std::vector<uint8_t>& rawBuf,
    PDICodecId targetCodec,
    bool applyBcj,
    std::vector<uint8_t>& outPayload,
    PDICodecId& outActualCodec,
    uint8_t& outFilters,
    uint32_t& outRawCrc,
    uint32_t& outCompCrc,
    std::function<void(size_t, size_t)> onSubProgress = nullptr,
    const std::atomic<bool>* externalPause = nullptr,
    const std::atomic<bool>* externalCancel = nullptr
) {
    outRawCrc = ComputeCrc32(rawBuf.data(), rawBuf.size());
    outFilters = 0;

    if (externalCancel && externalCancel->load(std::memory_order_relaxed)) {
        return false;
    }

    if (rawBuf.empty() || targetCodec == PDICodecId::Raw) {
        outActualCodec = PDICodecId::Raw;
        outPayload = std::move(rawBuf);
        outCompCrc = outRawCrc;
        return true;
    }

    // Reusable per-worker buffers eliminate multi-MB malloc/free churn across blocks
    struct BlockScratch {
        std::vector<uint8_t> workBuf;
        std::vector<uint8_t> bcjSample;
        std::vector<uint8_t> rawSampleComp;
        std::vector<uint8_t> bcjSampleComp;
        std::vector<uint8_t> compressed;
    };
    thread_local BlockScratch tl;

    // Smart x86 BCJ pre-filter on binaries (Levels 2-4, auto-verified with <1ms XPRESS_HUFF sample)
    const uint8_t* compSrc = rawBuf.data();
    size_t compSrcLen = rawBuf.size();
    if (applyBcj && targetCodec >= PDICodecId::LzmaFast && rawBuf.size() >= 1024) {
        size_t sampleLen = std::min<size_t>(rawBuf.size(), 262144);
        tl.bcjSample.assign(rawBuf.begin(), rawBuf.begin() + sampleLen);
        FormatFilter::ApplyBCJFilter(tl.bcjSample.data(), tl.bcjSample.size());
        if (Compressor::XpressHuffCompress(rawBuf.data(), sampleLen, tl.rawSampleComp) &&
            Compressor::XpressHuffCompress(tl.bcjSample.data(), sampleLen, tl.bcjSampleComp) &&
            tl.bcjSampleComp.size() < tl.rawSampleComp.size()) {
            tl.workBuf = rawBuf;
            FormatFilter::ApplyBCJFilter(tl.workBuf.data(), tl.workBuf.size());
            compSrc = tl.workBuf.data();
            outFilters = 1;
        }
    }

    auto& compressed = tl.compressed;
    compressed.clear();
    bool ok = false;
    switch (targetCodec) {
        case PDICodecId::XpressHuff:
            ok = Compressor::XpressHuffCompress(compSrc, compSrcLen, compressed);
            break;
        case PDICodecId::Deflate:
            ok = Compressor::DeflateBuffer(compSrc, compSrcLen, compressed, CompressionLevel::Standard);
            break;
        case PDICodecId::LzmaFast:
            ok = LzmaEngine::CompressV5(compSrc, compSrcLen, compressed, LzmaPreset::FastMax,
                LzmaEngine::DEFAULT_DICT_SIZE, std::move(onSubProgress), externalPause, externalCancel);
            break;
        case PDICodecId::LzmaDeep:
            ok = LzmaEngine::CompressV5(compSrc, compSrcLen, compressed, LzmaPreset::UltraExtreme,
                LzmaEngine::DEFAULT_DICT_SIZE, std::move(onSubProgress), externalPause, externalCancel);
            break;
        default:
            ok = false;
            break;
    }

    if (externalCancel && externalCancel->load(std::memory_order_relaxed)) {
        return false;
    }

    // Auto-store fallback if compression doesn't shrink the block (zero expansion guarantee!)
    if (!ok || compressed.empty() || compressed.size() >= rawBuf.size()) {
        outActualCodec = PDICodecId::Raw;
        outFilters = 0;
        outPayload = std::move(rawBuf);
        outCompCrc = outRawCrc;
        return true;
    }

    outActualCodec = targetCodec;
    outPayload.assign(compressed.begin(), compressed.end());
    outCompCrc = ComputeCrc32(outPayload.data(), outPayload.size());
    return true;
}

bool DecompressBlockPayload(
    const PDIBlockDesc& desc,
    const uint8_t* compData,
    size_t compLen,
    std::vector<uint8_t>& outRaw
) {
    outRaw.clear();
    if (compLen != desc.compressedSize) return false;
    if (ComputeCrc32(compData, compLen) != desc.compCrc32) return false;

    bool ok = false;
    switch (static_cast<PDICodecId>(desc.codec)) {
        case PDICodecId::Raw:
            outRaw.assign(compData, compData + compLen);
            ok = (outRaw.size() == desc.originalSize);
            break;
        case PDICodecId::XpressHuff:
            ok = Compressor::XpressHuffDecompress(compData, compLen, desc.originalSize, outRaw);
            break;
        case PDICodecId::Deflate:
            ok = Compressor::InflateBuffer(compData, compLen, desc.originalSize, outRaw);
            break;
        case PDICodecId::LzmaFast:
        case PDICodecId::LzmaDeep:
            ok = LzmaEngine::DecompressV5(compData, compLen, desc.originalSize, outRaw);
            break;
        default:
            ok = false;
            break;
    }
    if (!ok || outRaw.size() != desc.originalSize) return false;

    if (desc.filters & 1u) {
        FormatFilter::RevertBCJFilter(outRaw.data(), outRaw.size());
    }

    return ComputeCrc32(outRaw.data(), outRaw.size()) == desc.rawCrc32;
}

bool WriteWholeFileFast(const std::filesystem::path& path, const uint8_t* data, size_t size) {
#ifdef _WIN32
    std::wstring wPath = path.wstring();
    HANDLE hFile = CreateFileW(wPath.c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hFile == INVALID_HANDLE_VALUE) return false;
    size_t writtenTotal = 0;
    bool ok = true;
    while (writtenTotal < size) {
        DWORD toWrite = static_cast<DWORD>(std::min<size_t>(size - writtenTotal, 64u * 1024u * 1024u));
        DWORD actual = 0;
        if (!WriteFile(hFile, data + writtenTotal, toWrite, &actual, NULL) || actual != toWrite) {
            ok = false;
            break;
        }
        writtenTotal += actual;
    }
    CloseHandle(hFile);
    return ok;
#else
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    if (data && size > 0) {
        out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(size));
    }
    out.flush();
    return out.good();
#endif
}

bool ReadV5Metadata(
    ArchiveStreamReader& reader,
    const PDIHeader& hdr,
    PDIHeaderV5Ext& outExt,
    std::vector<PDIBlockDesc>& outBlocks,
    std::vector<PDIChunkLoc>& outChunks,
    std::vector<PDIFileExtent>& outExtents,
    BackupManifest& outManifest
) {
    if (hdr.version < 5 || memcmp(hdr.magic, "PDSIMG05", 8) != 0) return false;
    if (ComputeHeaderCrc32(hdr) != hdr.headerCrc) return false;

    if (!reader.ReadAt(sizeof(PDIHeader), sizeof(PDIHeaderV5Ext), &outExt)) return false;

    if (!ReadAndDecompressVector(reader, outExt.blockDirOffset, outExt.blockDirCompSize, outExt.blockDirOrigSize, outBlocks)) return false;
    if (!ReadAndDecompressVector(reader, outExt.chunkDirOffset, outExt.chunkDirCompSize, outExt.chunkDirOrigSize, outChunks)) return false;
    if (!ReadAndDecompressVector(reader, outExt.extentDirOffset, outExt.extentDirCompSize, outExt.extentDirOrigSize, outExtents)) return false;

    std::vector<uint8_t> compManifest(hdr.catalogCompressedSize);
    if (!reader.ReadAt(hdr.catalogOffset, hdr.catalogCompressedSize, compManifest.data())) return false;
    std::vector<uint8_t> plainManifest;
    if (!Compressor::InflateBuffer(compManifest.data(), compManifest.size(), hdr.catalogOriginalSize, plainManifest)) return false;

    std::string jsonStr(plainManifest.begin(), plainManifest.end());
    return Catalog::FromJson(jsonStr, outManifest);
}

// Helper for parent directory creation cache (avoids repeated CreateDirectory syscalls)
class DirCreationCache {
public:
    void EnsureParentExists(const std::filesystem::path& filePath) {
        std::filesystem::path parent = filePath.parent_path();
        if (parent.empty()) return;
        std::string key = parent.string();
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_created.find(key) != m_created.end()) return;
            m_created.insert(key);
        }
        std::error_code ec;
        std::filesystem::create_directories(parent, ec);
    }
private:
    std::mutex m_mutex;
    std::unordered_set<std::string> m_created;
};

} // namespace

// =============================================================================
// Public Buffer Codecs
// =============================================================================

bool Compressor::DeflateBuffer(const void* src, size_t srcLen, std::vector<uint8_t>& outDeflated, CompressionLevel level) {
    outDeflated.clear();
    if (!src || srcLen == 0) return true;

    mz_ulong maxCompressedLen = mz_compressBound(static_cast<mz_ulong>(srcLen));
    outDeflated.resize(maxCompressedLen);

    int mzLevel = MZ_DEFAULT_COMPRESSION;
    if (level == CompressionLevel::Store) mzLevel = MZ_NO_COMPRESSION;
    else if (level == CompressionLevel::Fast) mzLevel = MZ_BEST_SPEED;
    else if (level == CompressionLevel::Standard) mzLevel = 6;
    else if (level == CompressionLevel::Maximum || level == CompressionLevel::Extreme) mzLevel = MZ_BEST_COMPRESSION;

    mz_ulong actualLen = maxCompressedLen;
    int status = mz_compress2(
        outDeflated.data(), &actualLen,
        static_cast<const unsigned char*>(src), static_cast<mz_ulong>(srcLen),
        mzLevel
    );

    if (status != MZ_OK) {
        outDeflated.clear();
        return false;
    }

    outDeflated.resize(actualLen);
    return true;
}

bool Compressor::InflateBuffer(const void* src, size_t srcLen, size_t uncompressedExpectedSize, std::vector<uint8_t>& outInflated) {
    outInflated.clear();
    if (!src || srcLen == 0 || uncompressedExpectedSize == 0) return true;

    outInflated.resize(uncompressedExpectedSize);
    mz_ulong actualLen = static_cast<mz_ulong>(uncompressedExpectedSize);

    int status = mz_uncompress(
        outInflated.data(), &actualLen,
        static_cast<const unsigned char*>(src), static_cast<mz_ulong>(srcLen)
    );

    if (status != MZ_OK || actualLen != static_cast<mz_ulong>(uncompressedExpectedSize)) {
        outInflated.clear();
        return false;
    }

    return true;
}

bool Compressor::XpressHuffCompress(const void* src, size_t srcLen, std::vector<uint8_t>& outCompressed) {
    outCompressed.clear();
    if (!src || srcLen == 0) return true;

#ifdef _WIN32
    COMPRESSOR_HANDLE comp = GetXpressCache().GetComp();
    if (!comp) {
        return DeflateBuffer(src, srcLen, outCompressed, CompressionLevel::Fast);
    }

    SIZE_T needed = 0;
    Compress(comp, src, srcLen, NULL, 0, &needed);
    if (needed == 0) needed = srcLen + 65536;
    outCompressed.resize(needed);

    SIZE_T actual = 0;
    if (!Compress(comp, src, srcLen, outCompressed.data(), outCompressed.size(), &actual)) {
        outCompressed.clear();
        return false;
    }
    outCompressed.resize(actual);
    return true;
#else
    return DeflateBuffer(src, srcLen, outCompressed, CompressionLevel::Fast);
#endif
}

bool Compressor::XpressHuffDecompress(const void* src, size_t srcLen, size_t expectedSize, std::vector<uint8_t>& outDecompressed) {
    outDecompressed.clear();
    if (!src || srcLen == 0 || expectedSize == 0) return (expectedSize == 0);

#ifdef _WIN32
    DECOMPRESSOR_HANDLE dec = GetXpressCache().GetDecomp();
    if (!dec) {
        return InflateBuffer(src, srcLen, expectedSize, outDecompressed);
    }

    outDecompressed.resize(expectedSize);
    SIZE_T actual = 0;
    if (!Decompress(dec, src, srcLen, outDecompressed.data(), outDecompressed.size(), &actual) || actual != expectedSize) {
        outDecompressed.clear();
        return false;
    }
    return true;
#else
    return InflateBuffer(src, srcLen, expectedSize, outDecompressed);
#endif
}

bool Compressor::IsPDIImage(const std::filesystem::path& archivePath, PDIHeader* outHeader, const std::string& password) {
    ArchiveStreamReader reader;
    EncryptedFormat enc = CryptoHash::DetectEncryptionFormat(archivePath);
    if ((enc == EncryptedFormat::ChunkedV2 || enc == EncryptedFormat::LegacyV1) && password.empty()) {
        return false;
    }
    if (!reader.Open(archivePath, password)) return false;
    PDIHeader hdr{};
    if (!reader.ReadAt(0, sizeof(PDIHeader), &hdr)) return false;
    bool validMagic = (memcmp(hdr.magic, "PDSIMG05", 8) == 0 ||
                       memcmp(hdr.magic, "PDSIMG04", 8) == 0 ||
                       memcmp(hdr.magic, "PDSIMG03", 8) == 0 ||
                       memcmp(hdr.magic, "PDSIMG02", 8) == 0 ||
                       memcmp(hdr.magic, "PDSIMG01", 8) == 0);
    if (validMagic && outHeader) *outHeader = hdr;
    return validMagic;
}

// =============================================================================
// High-Throughput Multi-Threaded PDSIMG05 Archive Creation
// =============================================================================

bool Compressor::CreateArchiveEx(
    const std::filesystem::path& destinationArchive,
    const std::vector<std::pair<std::string, std::filesystem::path>>& files,
    const ArchiveCreateOptions& options,
    BackupManifest& inOutManifest,
    std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress
) {
    if (files.empty()) return false;

    std::error_code ec;
    if (!destinationArchive.parent_path().empty()) {
        std::filesystem::create_directories(destinationArchive.parent_path(), ec);
    }

    // Build O(1) manifest index lookup
    std::unordered_map<std::string, size_t> manifestIndexMap;
    manifestIndexMap.reserve(inOutManifest.files.size() * 2 + 1);
    for (size_t i = 0; i < inOutManifest.files.size(); ++i) {
        manifestIndexMap[NormalizeZipPath(inOutManifest.files[i].relativePath)] = i;
    }

    struct FileInputTask {
        size_t manifestIndex = SIZE_MAX;
        std::string relPath;
        std::filesystem::path absPath;
        uint64_t fileSize = 0;
        DataTypeCategory category = DataTypeCategory::GeneralGeneric;
        bool needFileSha = true;
    };

    std::vector<FileInputTask> tasks;
    tasks.reserve(files.size());
    uint64_t totalBytes = 0;

    for (const auto& [relPath, absPath] : files) {
        if (!std::filesystem::is_regular_file(absPath, ec)) continue;
        uint64_t fSize = std::filesystem::file_size(absPath, ec);
        if (ec) { ec.clear(); continue; }

        FileInputTask t;
        t.relPath = NormalizeZipPath(relPath);
        t.absPath = absPath;
        t.fileSize = fSize;
        t.category = FormatFilter::CategorizeFile(absPath);

        auto mIt = manifestIndexMap.find(t.relPath);
        if (mIt != manifestIndexMap.end()) {
            t.manifestIndex = mIt->second;
            t.needFileSha = inOutManifest.files[t.manifestIndex].sha256.empty();
        }
        totalBytes += fSize;
        tasks.push_back(std::move(t));
    }

    if (tasks.empty() && files.empty()) return false;

    // Sort tasks by category bucket for better solid compression dictionary density & media bypass
    // 0 = TextOrStructured, 1 = GeneralGeneric, 2 = BinaryOrExec, 3 = AlreadyCompressed
    auto bucketOrder = [](DataTypeCategory c) -> int {
        switch (c) {
            case DataTypeCategory::TextOrStructured: return 0;
            case DataTypeCategory::GeneralGeneric: return 1;
            case DataTypeCategory::BinaryOrExec: return 2;
            case DataTypeCategory::AlreadyCompressed: return 3;
            default: return 1;
        }
    };
    std::stable_sort(tasks.begin(), tasks.end(), [&](const FileInputTask& a, const FileInputTask& b) {
        return bucketOrder(a.category) < bucketOrder(b.category);
    });

    // Level configuration (5-tier memory-bounded curve)
    size_t hw = options.threadPoolCores > 0
        ? static_cast<size_t>(options.threadPoolCores)
        : std::max<size_t>(1, std::thread::hardware_concurrency());

    uint32_t targetBlockSize = 4u * 1024u * 1024u;
    PDICodecId primaryCodec = PDICodecId::Deflate;
    size_t numCompWorkers = hw;

    switch (options.level) {
        case CompressionLevel::Store:
            targetBlockSize = 4u * 1024u * 1024u;
            primaryCodec = PDICodecId::Raw;
            numCompWorkers = std::min<size_t>(hw, 4);
            break;
        case CompressionLevel::Fast:
            targetBlockSize = 2u * 1024u * 1024u;
#ifdef _WIN32
            primaryCodec = PDICodecId::XpressHuff;
#else
            primaryCodec = PDICodecId::Deflate;
#endif
            numCompWorkers = std::min<size_t>(hw, 8);
            break;
        case CompressionLevel::Standard:
            targetBlockSize = 4u * 1024u * 1024u;
            primaryCodec = PDICodecId::Deflate;
            numCompWorkers = std::min<size_t>(hw, 6);
            break;
        case CompressionLevel::Maximum:
            targetBlockSize = 4u * 1024u * 1024u;
            primaryCodec = PDICodecId::LzmaFast;
            numCompWorkers = std::min<size_t>(hw, 6);
            break;
        case CompressionLevel::Extreme:
        default:
            targetBlockSize = 8u * 1024u * 1024u;
            primaryCodec = PDICodecId::LzmaDeep;
            numCompWorkers = std::min<size_t>(hw, 4);
            break;
    }
    if (totalBytes <= 4ULL * 1024ULL * 1024ULL) {
        numCompWorkers = 1;
    } else if (totalBytes <= 16ULL * 1024ULL * 1024ULL) {
        numCompWorkers = std::min<size_t>(numCompWorkers, 2);
    }

    ArchiveStreamWriter writer;
    if (!writer.Open(destinationArchive, options.encryptionPassword)) {
        return false;
    }

    // Reserve header space (PDIHeader + PDIHeaderV5Ext)
    PDIHeader header{};
    PDIHeaderV5Ext headerExt{};
    if (!writer.Write(&header, sizeof(PDIHeader)) || !writer.Write(&headerExt, sizeof(PDIHeaderV5Ext))) {
        writer.Close();
        std::filesystem::remove(destinationArchive, ec);
        return false;
    }

    struct PendingBlockJob {
        uint32_t blockId = 0;
        PDICodecId targetCodec = PDICodecId::Raw;
        bool applyBcj = false;
        uint16_t bucket = 0;
        std::vector<uint8_t> rawData;
    };

    struct FinishedBlock {
        PDIBlockDesc desc{};
        std::vector<uint8_t> payload;
    };

    const size_t maxInFlight = std::min<size_t>(numCompWorkers + 1, (options.level >= CompressionLevel::Maximum) ? 5 : 8);
    std::mutex qMutex;
    std::condition_variable qNotEmpty;
    std::condition_variable qSlotFree;
    std::deque<PendingBlockJob> compQueue;
    bool producerDone = false;
    std::atomic<bool> abortFlag{false};
    std::atomic<bool> ioError{false};
    std::atomic<size_t> inFlightCount{0};

    std::mutex wMutex;
    std::condition_variable wReady;
    std::map<uint32_t, FinishedBlock> readyToWrite;
    std::atomic<size_t> activeCompWorkers{numCompWorkers};

    std::vector<PDIBlockDesc> blockDir;
    uint64_t totalCompressedPayloadBytes = 0;

    // Live cross-thread progress + clean CPU pause coordination
    std::atomic<uint64_t> bytesEncodedAtomic{0};
    std::atomic<size_t> activeFileIdx{0};
    std::mutex progMtx;
    int64_t lastProgMs = 0;
    std::mutex statusMsgMtx;
    std::string activeStatusMsg = "Starting compression pipeline...";
    size_t totalFiles = tasks.size();

    auto waitIfPaused = [&]() -> bool {
        while (options.externalPause && options.externalPause->load(std::memory_order_relaxed)) {
            if (abortFlag.load() || (options.externalCancel && options.externalCancel->load(std::memory_order_relaxed))) {
                abortFlag = true;
                qNotEmpty.notify_all();
                qSlotFree.notify_all();
                wReady.notify_all();
                return false;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
        if (options.externalCancel && options.externalCancel->load(std::memory_order_relaxed)) {
            abortFlag = true;
            qNotEmpty.notify_all();
            qSlotFree.notify_all();
            wReady.notify_all();
            return false;
        }
        return !abortFlag.load();
    };

    auto reportLiveProgress = [&](bool force) {
        if (!onProgress || abortFlag.load()) return;
        if (options.externalPause && options.externalPause->load(std::memory_order_relaxed)) return;

        std::lock_guard<std::mutex> lk(progMtx);
        int64_t nowMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        if (!force && (nowMs - lastProgMs) < 110) return;
        lastProgMs = nowMs;

        std::string msgCopy;
        {
            std::lock_guard<std::mutex> slk(statusMsgMtx);
            msgCopy = activeStatusMsg;
        }
        uint64_t curBytes = std::min<uint64_t>(bytesEncodedAtomic.load(), totalBytes);
        if (!onProgress(activeFileIdx.load(), totalFiles, curBytes, totalBytes, msgCopy)) {
            abortFlag = true;
            qNotEmpty.notify_all();
            qSlotFree.notify_all();
            wReady.notify_all();
        }
    };

    // Dedicated in-order disk writer thread
    std::thread writerThread([&]() {
        uint32_t nextWriteId = 0;
        while (true) {
            if (!waitIfPaused()) break;
            FinishedBlock fb;
            {
                std::unique_lock<std::mutex> lk(wMutex);
                wReady.wait(lk, [&]() {
                    return abortFlag.load() ||
                           readyToWrite.find(nextWriteId) != readyToWrite.end() ||
                           (activeCompWorkers.load() == 0 && readyToWrite.empty());
                });
                if (abortFlag.load()) break;
                auto it = readyToWrite.find(nextWriteId);
                if (it == readyToWrite.end()) {
                    if (activeCompWorkers.load() == 0) break;
                    continue;
                }
                fb = std::move(it->second);
                readyToWrite.erase(it);
            }

            if (!waitIfPaused()) break;
            fb.desc.fileOffset = writer.Tell();
            if (!fb.payload.empty()) {
                if (!writer.Write(fb.payload.data(), fb.payload.size())) {
                    ioError = true;
                    abortFlag = true;
                    qNotEmpty.notify_all();
                    qSlotFree.notify_all();
                    wReady.notify_all();
                    break;
                }
            }
            totalCompressedPayloadBytes += fb.payload.size();
            fb.desc.reserved = 0;
            if (nextWriteId >= blockDir.size()) blockDir.resize(static_cast<size_t>(nextWriteId) + 1);
            blockDir[nextWriteId] = fb.desc;
            nextWriteId++;

            {
                std::lock_guard<std::mutex> qlk(qMutex);
                inFlightCount.fetch_sub(1);
            }
            qSlotFree.notify_all();
        }
    });

    // Compression worker threads
    std::vector<std::thread> compWorkers;
    compWorkers.reserve(numCompWorkers);
    for (size_t w = 0; w < numCompWorkers; ++w) {
        compWorkers.emplace_back([&]() {
            while (!abortFlag.load()) {
                if (!waitIfPaused()) break;
                PendingBlockJob job;
                {
                    std::unique_lock<std::mutex> lk(qMutex);
                    qNotEmpty.wait(lk, [&]() {
                        return abortFlag.load() || !compQueue.empty() || producerDone;
                    });
                    if (abortFlag.load()) break;
                    if (compQueue.empty()) {
                        if (producerDone) break;
                        continue;
                    }
                    job = std::move(compQueue.front());
                    compQueue.pop_front();
                }

                if (!waitIfPaused()) break;
                FinishedBlock fb;
                uint64_t origBlockSz = static_cast<uint64_t>(job.rawData.size());
                fb.desc.originalSize = static_cast<uint32_t>(origBlockSz);
                fb.desc.bucket = job.bucket;
                PDICodecId actualCodec = PDICodecId::Raw;
                uint8_t actualFilters = 0;
                uint32_t rawCrc = 0;
                uint32_t compCrc = 0;

                size_t subReported = 0;
                auto onSubProgress = [&](size_t inDone, size_t /*totalIn*/) {
                    if (inDone > subReported) {
                        size_t delta = inDone - subReported;
                        subReported = inDone;
                        bytesEncodedAtomic.fetch_add(delta);
                        reportLiveProgress(false);
                    }
                };

                if (!CompressBlockPayload(
                        job.rawData, job.targetCodec, job.applyBcj,
                        fb.payload, actualCodec, actualFilters, rawCrc, compCrc,
                        onSubProgress, options.externalPause, options.externalCancel)) {
                    abortFlag = true;
                    qNotEmpty.notify_all();
                    qSlotFree.notify_all();
                    wReady.notify_all();
                    break;
                }
                if (origBlockSz > subReported) {
                    bytesEncodedAtomic.fetch_add(origBlockSz - subReported);
                }
                reportLiveProgress(false);

                // Explicitly free raw input buffer immediately after encoding
                std::vector<uint8_t>().swap(job.rawData);

                fb.desc.compressedSize = static_cast<uint32_t>(fb.payload.size());
                fb.desc.compCrc32 = compCrc;
                fb.desc.rawCrc32 = rawCrc;
                fb.desc.codec = static_cast<uint8_t>(actualCodec);
                fb.desc.filters = actualFilters;
                fb.desc.reserved = job.blockId; // temporarily store blockId until written

                {
                    std::lock_guard<std::mutex> wlk(wMutex);
                    readyToWrite.emplace(job.blockId, std::move(fb));
                }
                wReady.notify_all();
            }
            if (activeCompWorkers.fetch_sub(1) == 1) {
                wReady.notify_all();
            }
        });
    }

    // Deduplication state & block accumulator (owned exclusively by coordinator loop)
    std::unordered_map<DigestKey, uint32_t, DigestKeyHash> dedupMap;
    dedupMap.reserve(std::min<size_t>(16384, std::max<size_t>(128, static_cast<size_t>(totalBytes / 32768 + 16))));
    std::vector<PDIChunkLoc> chunkDir;
    std::vector<PDIFileExtent> extentDir;

    std::vector<uint8_t> activeBlockBuf;
    activeBlockBuf.reserve(targetBlockSize + FastCDC::DEFAULT_MAX_CHUNK);
    uint32_t nextBlockId = 0;
    int currentBucket = -1;

    auto enqueuePendingBlock = [&](PendingBlockJob&& job) {
        {
            std::unique_lock<std::mutex> lk(qMutex);
            qSlotFree.wait(lk, [&]() {
                return abortFlag.load() || inFlightCount.load() < maxInFlight;
            });
            if (abortFlag.load()) return;
            inFlightCount.fetch_add(1);
            compQueue.push_back(std::move(job));
        }
        qNotEmpty.notify_one();
    };

    auto flushActiveBlock = [&](int bucket) {
        if (activeBlockBuf.empty() || bucket < 0) return;
        PendingBlockJob job;
        job.blockId = nextBlockId++;
        job.bucket = static_cast<uint16_t>(bucket);
        if (bucket == 3) { // AlreadyCompressed -> store raw (still deduplicated)
            job.targetCodec = PDICodecId::Raw;
            job.applyBcj = false;
        } else {
            job.targetCodec = primaryCodec;
            job.applyBcj = (bucket == 2 && options.level >= CompressionLevel::Standard);
        }
        job.rawData = std::move(activeBlockBuf);
        activeBlockBuf.clear();
        activeBlockBuf.reserve(targetBlockSize + FastCDC::DEFAULT_MAX_CHUNK);
        enqueuePendingBlock(std::move(job));
    };

    auto ingestCutChunks = [&](
        const uint8_t* bufPtr,
        const std::vector<ChunkBoundary>& bounds,
        const std::vector<DigestKey>& digests,
        uint32_t manifestFileIdx,
        uint64_t& inOutFileOffset,
        int bucket
    ) {
        for (size_t c = 0; c < bounds.size(); ++c) {
            uint32_t chunkLen = bounds[c].length;
            const uint8_t* chunkData = bufPtr + bounds[c].offset;
            const DigestKey& key = digests[c];

            uint32_t chunkUid = 0;
            auto it = dedupMap.find(key);
            if (it != dedupMap.end()) {
                chunkUid = it->second;
                bytesEncodedAtomic.fetch_add(chunkLen);
            } else {
                chunkUid = static_cast<uint32_t>(chunkDir.size());
                dedupMap.emplace(key, chunkUid);

                if (activeBlockBuf.size() + chunkLen > targetBlockSize && !activeBlockBuf.empty()) {
                    flushActiveBlock(bucket);
                    if (abortFlag.load()) return;
                }

                PDIChunkLoc loc{};
                loc.blockId = nextBlockId;
                loc.offsetInBlock = static_cast<uint32_t>(activeBlockBuf.size());
                loc.length = chunkLen;
                loc.crc32 = ComputeCrc32(chunkData, chunkLen);
                chunkDir.push_back(loc);

                activeBlockBuf.insert(activeBlockBuf.end(), chunkData, chunkData + chunkLen);

                if (activeBlockBuf.size() >= targetBlockSize) {
                    flushActiveBlock(bucket);
                    if (abortFlag.load()) return;
                }
            }

            if (manifestFileIdx != UINT32_MAX) {
                PDIFileExtent ext{};
                ext.fileIndex = manifestFileIdx;
                ext.chunkId = chunkUid;
                ext.fileOffset = inOutFileOffset;
                extentDir.push_back(ext);
            }
            inOutFileOffset += chunkLen;
        }
    };

    // Helper for parallel chunk hashing inside an in-memory window/buffer
    const size_t hashThreadCount = std::max<size_t>(1, hw);
    uint64_t bytesDone = 0;

    auto hashChunksParallel = [&](const uint8_t* data, const std::vector<ChunkBoundary>& bounds, std::vector<DigestKey>& outDigests) {
        outDigests.resize(bounds.size());
        if (bounds.empty()) return;
        if (bounds.size() <= 4 || hashThreadCount == 1) {
            for (size_t i = 0; i < bounds.size(); ++i) {
                uint8_t d[32]{};
                FastCDC::ComputeChunkDigestRaw(data + bounds[i].offset, bounds[i].length, d);
                outDigests[i] = BytesToDigestKey(d);
            }
            return;
        }
        size_t workersN = std::min<size_t>(hashThreadCount, bounds.size());
        std::atomic<size_t> nextC{0};
        std::vector<std::thread> hwThreads;
        hwThreads.reserve(workersN);
        for (size_t t = 0; t < workersN; ++t) {
            hwThreads.emplace_back([&]() {
                while (true) {
                    size_t idx = nextC.fetch_add(1);
                    if (idx >= bounds.size()) break;
                    uint8_t d[32]{};
                    FastCDC::ComputeChunkDigestRaw(data + bounds[idx].offset, bounds[idx].length, d);
                    outDigests[idx] = BytesToDigestKey(d);
                }
            });
        }
        for (auto& ht : hwThreads) ht.join();
    };

    // Small/medium batch ingestion in parallel across threads; huge files streamed in 4 MiB windows
    constexpr uint64_t SMALL_FILE_THRESHOLD = 4ULL * 1024ULL * 1024ULL;
    constexpr size_t STREAM_WINDOW_SIZE = 4ULL * 1024ULL * 1024ULL;

    struct SmallFilePrepped {
        std::vector<uint8_t> data;
        std::vector<ChunkBoundary> bounds;
        std::vector<DigestKey> digests;
        std::string fileShaHex;
        bool readOk = true;
    };

    size_t idx = 0;
    std::vector<uint8_t> streamBuf(STREAM_WINDOW_SIZE);

    while (idx < totalFiles && !abortFlag.load()) {
        int bkt = bucketOrder(tasks[idx].category);
        if (currentBucket != -1 && currentBucket != bkt) {
            flushActiveBlock(currentBucket);
            if (abortFlag.load()) break;
        }
        currentBucket = bkt;

        if (tasks[idx].fileSize <= SMALL_FILE_THRESHOLD) {
            // Collect a bounded batch of small files within the same bucket (~<= 16 MiB total RAM)
            size_t batchEnd = idx;
            uint64_t batchBytes = 0;
            while (batchEnd < totalFiles &&
                   bucketOrder(tasks[batchEnd].category) == bkt &&
                   tasks[batchEnd].fileSize <= SMALL_FILE_THRESHOLD &&
                   (batchEnd - idx) < std::max<size_t>(8, hashThreadCount * 2) &&
                   (batchBytes + tasks[batchEnd].fileSize <= 16ULL * 1024ULL * 1024ULL || batchEnd == idx)) {
                batchBytes += tasks[batchEnd].fileSize;
                batchEnd++;
            }

            size_t batchCount = batchEnd - idx;
            std::vector<SmallFilePrepped> batch(batchCount);

            if (batchCount == 1 || hashThreadCount == 1) {
                for (size_t j = 0; j < batchCount; ++j) {
                    const auto& task = tasks[idx + j];
                    auto& out = batch[j];
                    if (task.fileSize > 0) {
                        std::ifstream in(task.absPath, std::ios::binary);
                        if (!in.is_open()) { out.readOk = false; continue; }
                        out.data.resize(static_cast<size_t>(task.fileSize));
                        in.read(reinterpret_cast<char*>(out.data.data()), static_cast<std::streamsize>(task.fileSize));
                        if (in.gcount() != static_cast<std::streamsize>(task.fileSize)) {
                            out.data.resize(static_cast<size_t>(in.gcount()));
                        }
                        if (task.needFileSha) {
                            out.fileShaHex = CryptoHash::ComputeSHA256(out.data.data(), out.data.size());
                        }
                        FastCDC::CutBoundaries(out.data.data(), out.data.size(), out.bounds);
                        out.digests.resize(out.bounds.size());
                        for (size_t c = 0; c < out.bounds.size(); ++c) {
                            uint8_t d[32]{};
                            FastCDC::ComputeChunkDigestRaw(out.data.data() + out.bounds[c].offset, out.bounds[c].length, d);
                            out.digests[c] = BytesToDigestKey(d);
                        }
                    } else if (task.needFileSha) {
                        out.fileShaHex = CryptoHash::ComputeSHA256(nullptr, 0);
                    }
                }
            } else {
                std::atomic<size_t> nextJ{0};
                size_t workersN = std::min<size_t>(hashThreadCount, batchCount);
                std::vector<std::thread> rThreads;
                rThreads.reserve(workersN);
                for (size_t t = 0; t < workersN; ++t) {
                    rThreads.emplace_back([&]() {
                        while (!abortFlag.load()) {
                            if (!waitIfPaused()) break;
                            size_t j = nextJ.fetch_add(1);
                            if (j >= batchCount) break;
                            const auto& task = tasks[idx + j];
                            auto& out = batch[j];
                            if (task.fileSize > 0) {
                                std::ifstream in(task.absPath, std::ios::binary);
                                if (!in.is_open()) { out.readOk = false; continue; }
                                out.data.resize(static_cast<size_t>(task.fileSize));
                                in.read(reinterpret_cast<char*>(out.data.data()), static_cast<std::streamsize>(task.fileSize));
                                if (in.gcount() != static_cast<std::streamsize>(task.fileSize)) {
                                    out.data.resize(static_cast<size_t>(in.gcount()));
                                }
                                if (task.needFileSha) {
                                    out.fileShaHex = CryptoHash::ComputeSHA256(out.data.data(), out.data.size());
                                }
                                FastCDC::CutBoundaries(out.data.data(), out.data.size(), out.bounds);
                                out.digests.resize(out.bounds.size());
                                for (size_t c = 0; c < out.bounds.size(); ++c) {
                                    uint8_t d[32]{};
                                    FastCDC::ComputeChunkDigestRaw(out.data.data() + out.bounds[c].offset, out.bounds[c].length, d);
                                    out.digests[c] = BytesToDigestKey(d);
                                }
                            } else if (task.needFileSha) {
                                out.fileShaHex = CryptoHash::ComputeSHA256(nullptr, 0);
                            }
                        }
                    });
                }
                for (auto& rt : rThreads) rt.join();
            }

            // Coordinator ingests deduplicated chunks in deterministic order
            for (size_t j = 0; j < batchCount && !abortFlag.load(); ++j) {
                if (!waitIfPaused()) break;
                const auto& task = tasks[idx + j];
                auto& prep = batch[j];

                activeFileIdx.store(idx + j);
                {
                    std::lock_guard<std::mutex> slk(statusMsgMtx);
                    activeStatusMsg = "Compressing: " + task.relPath;
                }
                reportLiveProgress(false);

                uint32_t mIdx = (task.manifestIndex != SIZE_MAX) ? static_cast<uint32_t>(task.manifestIndex) : UINT32_MAX;
                if (mIdx != UINT32_MAX) {
                    auto& mf = inOutManifest.files[mIdx];
                    if (task.needFileSha && !prep.fileShaHex.empty()) mf.sha256 = prep.fileShaHex;
                    mf.streamOffset = static_cast<uint64_t>(extentDir.size());
                    mf.streamSize = prep.data.size();
                }

                if (prep.readOk && !prep.data.empty()) {
                    uint64_t fileOff = 0;
                    ingestCutChunks(prep.data.data(), prep.bounds, prep.digests, mIdx, fileOff, bkt);
                }

                prep.data.clear();
                prep.data.shrink_to_fit();
                bytesDone += task.fileSize;
                // Release file buffer immediately after chunk ingestion to keep RSS flat
                std::vector<uint8_t>().swap(prep.data);
                std::vector<ChunkBoundary>().swap(prep.bounds);
                std::vector<DigestKey>().swap(prep.digests);
            }
            idx = batchEnd;
        } else {
            if (!waitIfPaused()) break;
            // Large file (> 4 MiB): stream in 4 MiB windows with bounded memory + parallel chunk hashing
            const auto& task = tasks[idx];
            activeFileIdx.store(idx);
            {
                std::lock_guard<std::mutex> slk(statusMsgMtx);
                activeStatusMsg = "Streaming: " + task.relPath;
            }
            reportLiveProgress(false);

            std::ifstream in(task.absPath, std::ios::binary);
            CryptoHash::IncrementalSHA256 fileHasher;
            if (task.needFileSha) fileHasher.Init();

            uint32_t mIdx = (task.manifestIndex != SIZE_MAX) ? static_cast<uint32_t>(task.manifestIndex) : UINT32_MAX;
            if (mIdx != UINT32_MAX) {
                inOutManifest.files[mIdx].streamOffset = static_cast<uint64_t>(extentDir.size());
                inOutManifest.files[mIdx].streamSize = task.fileSize;
            }

            uint64_t fileOff = 0;
            uint64_t fileDone = 0;
            while (in.is_open() && in.good() && !abortFlag.load()) {
                if (!waitIfPaused()) break;
                in.read(reinterpret_cast<char*>(streamBuf.data()), streamBuf.size());
                std::streamsize n = in.gcount();
                if (n <= 0) break;

                size_t winLen = static_cast<size_t>(n);
                if (task.needFileSha) fileHasher.Update(streamBuf.data(), winLen);

                std::vector<ChunkBoundary> bounds;
                FastCDC::CutBoundaries(streamBuf.data(), winLen, bounds);
                std::vector<DigestKey> digests;
                hashChunksParallel(streamBuf.data(), bounds, digests);

                ingestCutChunks(streamBuf.data(), bounds, digests, mIdx, fileOff, bkt);
                fileDone += winLen;
                reportLiveProgress(false);
            }

            if (mIdx != UINT32_MAX && task.needFileSha) {
                inOutManifest.files[mIdx].sha256 = fileHasher.FinishHex();
            }

            bytesDone += task.fileSize;
            idx++;
        }
    }

    if (!abortFlag.load() && currentBucket >= 0) {
        flushActiveBlock(currentBucket);
    }

    {
        std::lock_guard<std::mutex> lk(qMutex);
        producerDone = true;
    }
    qNotEmpty.notify_all();
    qSlotFree.notify_all();
    wReady.notify_all();

    for (auto& cw : compWorkers) {
        if (cw.joinable()) cw.join();
    }
    if (writerThread.joinable()) writerThread.join();

    if (abortFlag.load() || ioError.load()) {
        writer.Close();
        std::filesystem::remove(destinationArchive, ec);
        return false;
    }

    // Pro-rate compressed size contribution per file accurately for telemetry
    inOutManifest.totalCompressedBytes = totalCompressedPayloadBytes;
    if (totalBytes > 0) {
        for (const auto& t : tasks) {
            if (t.manifestIndex != SIZE_MAX) {
                auto& mf = inOutManifest.files[t.manifestIndex];
                mf.compressedSize = static_cast<uint64_t>(
                    (static_cast<double>(mf.fileSize) / static_cast<double>(totalBytes)) *
                    static_cast<double>(totalCompressedPayloadBytes)
                );
            }
        }
    }

    if (onProgress) {
        onProgress(totalFiles, totalFiles, totalBytes, totalBytes, "Writing Preserve Data Image (.pdi) index...");
    }

    // Serialize and write directories (BlockDirectory, ChunkDirectory, ExtentDirectory, ManifestJSON)
    std::vector<uint8_t> blockDirComp, chunkDirComp, extentDirComp, catalogComp;
    uint32_t blockDirOrig = 0, chunkDirOrig = 0, extentDirOrig = 0;

    if (!CompressVector(blockDir, blockDirComp, blockDirOrig) ||
        !CompressVector(chunkDir, chunkDirComp, chunkDirOrig) ||
        !CompressVector(extentDir, extentDirComp, extentDirOrig)) {
        writer.Close();
        std::filesystem::remove(destinationArchive, ec);
        return false;
    }

    std::string finalManifestJson = Catalog::ToJson(inOutManifest);
    if (!DeflateBuffer(finalManifestJson.data(), finalManifestJson.size(), catalogComp, CompressionLevel::Standard)) {
        writer.Close();
        std::filesystem::remove(destinationArchive, ec);
        return false;
    }

    headerExt.blockDirOffset = writer.Tell();
    headerExt.blockDirCompSize = static_cast<uint32_t>(blockDirComp.size());
    headerExt.blockDirOrigSize = blockDirOrig;
    if (!writer.Write(blockDirComp.data(), blockDirComp.size())) {
        writer.Close(); std::filesystem::remove(destinationArchive, ec); return false;
    }

    headerExt.chunkDirOffset = writer.Tell();
    headerExt.chunkDirCompSize = static_cast<uint32_t>(chunkDirComp.size());
    headerExt.chunkDirOrigSize = chunkDirOrig;
    if (!writer.Write(chunkDirComp.data(), chunkDirComp.size())) {
        writer.Close(); std::filesystem::remove(destinationArchive, ec); return false;
    }

    headerExt.extentDirOffset = writer.Tell();
    headerExt.extentDirCompSize = static_cast<uint32_t>(extentDirComp.size());
    headerExt.extentDirOrigSize = extentDirOrig;
    if (!writer.Write(extentDirComp.data(), extentDirComp.size())) {
        writer.Close(); std::filesystem::remove(destinationArchive, ec); return false;
    }

    headerExt.numBlocks = static_cast<uint32_t>(blockDir.size());
    headerExt.numUniqueChunks = static_cast<uint32_t>(chunkDir.size());
    headerExt.numExtents = static_cast<uint32_t>(extentDir.size());

    uint64_t catalogOffset = writer.Tell();
    if (!writer.Write(catalogComp.data(), catalogComp.size())) {
        writer.Close(); std::filesystem::remove(destinationArchive, ec); return false;
    }

    // Finalize PDIHeader + PDIHeaderV5Ext at offset 0
    memset(&header, 0, sizeof(PDIHeader));
    memcpy(header.magic, "PDSIMG05", 8);
    header.version = 5;
    header.flags = static_cast<uint16_t>(1u | 4u | 32u | (options.encryptionPassword.empty() ? 0u : 2u) | (options.level >= CompressionLevel::Maximum ? 8u : 0u));
    header.compressionLevel = static_cast<uint8_t>(options.level);
    header.totalOriginalBytes = totalBytes;
    header.totalCompressedBytes = totalCompressedPayloadBytes;
    header.totalFiles = static_cast<uint32_t>(tasks.size());
    header.catalogOffset = catalogOffset;
    header.catalogCompressedSize = static_cast<uint32_t>(catalogComp.size());
    header.catalogOriginalSize = static_cast<uint32_t>(finalManifestJson.size());
    header.blockSize = targetBlockSize;
    header.totalBlocks = static_cast<uint32_t>(blockDir.size());
    header.uniqueBlocks = static_cast<uint32_t>(chunkDir.size());
    header.blockMapCompressedSize = headerExt.blockDirCompSize;
    header.headerCrc = ComputeHeaderCrc32(header);

    uint8_t combinedHdr[sizeof(PDIHeader) + sizeof(PDIHeaderV5Ext)]{};
    memcpy(combinedHdr, &header, sizeof(PDIHeader));
    memcpy(combinedHdr + sizeof(PDIHeader), &headerExt, sizeof(PDIHeaderV5Ext));

    if (!writer.PatchAtZero(combinedHdr, sizeof(combinedHdr)) || !writer.Close()) {
        std::filesystem::remove(destinationArchive, ec);
        return false;
    }

    return true;
}

bool Compressor::CreateArchive(
    const std::filesystem::path& destinationArchive,
    const std::vector<std::pair<std::string, std::filesystem::path>>& files,
    CompressionLevel level,
    const std::string& manifestJsonString,
    std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress
) {
    BackupManifest manifest;
    Catalog::FromJson(manifestJsonString, manifest);
    if (manifest.files.empty() && !files.empty()) {
        std::error_code ec;
        for (const auto& [relPath, absPath] : files) {
            FileEntry fe;
            fe.relativePath = NormalizeZipPath(relPath);
            fe.absoluteDiskPath = PathToUtf8(absPath);
            if (std::filesystem::is_regular_file(absPath, ec)) {
                fe.fileSize = std::filesystem::file_size(absPath, ec);
            }
            manifest.files.push_back(std::move(fe));
        }
    }

    ArchiveCreateOptions opts;
    opts.level = level;
    return CreateArchiveEx(destinationArchive, files, opts, manifest, std::move(onProgress));
}

// =============================================================================
// Manifest Reader (.pdi v1-v5, encrypted PDCRYPT01/02, legacy .zip)
// =============================================================================

bool Compressor::ReadManifestFromArchive(const std::filesystem::path& archivePath, std::string& outManifestJson, const std::string& password) {
    outManifestJson.clear();

    EncryptedFormat enc = CryptoHash::DetectEncryptionFormat(archivePath);
    if (enc != EncryptedFormat::None && password.empty()) {
        return false;
    }

    ArchiveStreamReader reader;
    if (reader.Open(archivePath, password)) {
        if (reader.GetSize() >= sizeof(PDIHeader)) {
            PDIHeader pdiHeader{};
            if (reader.ReadAt(0, sizeof(PDIHeader), &pdiHeader)) {
                bool isPdi = (memcmp(pdiHeader.magic, "PDSIMG05", 8) == 0 ||
                              memcmp(pdiHeader.magic, "PDSIMG04", 8) == 0 ||
                              memcmp(pdiHeader.magic, "PDSIMG03", 8) == 0 ||
                              memcmp(pdiHeader.magic, "PDSIMG02", 8) == 0 ||
                              memcmp(pdiHeader.magic, "PDSIMG01", 8) == 0);
                if (isPdi) {
                    std::vector<uint8_t> compCatalog(pdiHeader.catalogCompressedSize);
                    if (!reader.ReadAt(pdiHeader.catalogOffset, pdiHeader.catalogCompressedSize, compCatalog.data())) {
                        return false;
                    }
                    std::vector<uint8_t> uncompCatalog;
                    if (!InflateBuffer(compCatalog.data(), compCatalog.size(), pdiHeader.catalogOriginalSize, uncompCatalog)) {
                        return false;
                    }
                    outManifestJson.assign(uncompCatalog.begin(), uncompCatalog.end());
                    return true;
                }
            }
        }
        reader.Close();
    }

    // Legacy ZIP fallback (unencrypted)
    if (enc == EncryptedFormat::None) {
        mz_zip_archive zipArchive{};
        if (!mz_zip_reader_init_file(&zipArchive, archivePath.string().c_str(), 0)) {
            return false;
        }
        int manifestIdx = mz_zip_reader_locate_file(&zipArchive, ".preserve_data_manifest.json", nullptr, 0);
        if (manifestIdx < 0) manifestIdx = mz_zip_reader_locate_file(&zipArchive, ".preserve_data/manifest.json", nullptr, 0);
        if (manifestIdx < 0) manifestIdx = mz_zip_reader_locate_file(&zipArchive, ".preservedata/manifest.json", nullptr, 0);
        if (manifestIdx < 0) manifestIdx = mz_zip_reader_locate_file(&zipArchive, "manifest.json", nullptr, 0);
        if (manifestIdx < 0) {
            mz_zip_reader_end(&zipArchive);
            return false;
        }
        size_t uncompSize = 0;
        void* pBuf = mz_zip_reader_extract_to_heap(&zipArchive, static_cast<mz_uint>(manifestIdx), &uncompSize, 0);
        if (!pBuf) {
            mz_zip_reader_end(&zipArchive);
            return false;
        }
        outManifestJson.assign(reinterpret_cast<const char*>(pBuf), uncompSize);
        mz_free(pBuf);
        mz_zip_reader_end(&zipArchive);
        return true;
    }

    return false;
}

// =============================================================================
// Selective Multi-Core Parallel Restore (PDSIMG05 + PDSIMG01-04 + ZIP)
// =============================================================================

static std::string CanonicalArchiveKey(const std::filesystem::path& p) {
    std::error_code ec;
    std::filesystem::path canon = std::filesystem::weakly_canonical(p, ec);
    std::string key = PathToUtf8(ec ? p : canon);
    std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return key;
}

static std::filesystem::path ResolveParentArchivePath(
    const std::filesystem::path& childArchivePath,
    const BackupManifest& childManifest,
    const std::string& desiredBackupId
) {
    std::error_code ec;
    std::string childKey = CanonicalArchiveKey(childArchivePath);

    // 1. Direct recorded path match when desiredBackupId matches immediate parent (or is unspecified)
    if (!childManifest.parentArchivePath.empty() &&
        (desiredBackupId.empty() || desiredBackupId == childManifest.parentBackupId)) {
        std::filesystem::path recorded = Utf8ToPath(childManifest.parentArchivePath);
        if (std::filesystem::exists(recorded, ec) && std::filesystem::is_regular_file(recorded, ec) &&
            CanonicalArchiveKey(recorded) != childKey) {
            return recorded;
        }
        // Also try same directory as child in case folder was moved
        std::filesystem::path relocated = childArchivePath.parent_path() / recorded.filename();
        if (std::filesystem::exists(relocated, ec) && std::filesystem::is_regular_file(relocated, ec) &&
            CanonicalArchiveKey(relocated) != childKey) {
            return relocated;
        }
    }

    // 2. Sibling search in the child archive directory matching desiredBackupId
    std::filesystem::path parentDir = childArchivePath.parent_path();
    if (!desiredBackupId.empty() && !parentDir.empty() && std::filesystem::exists(parentDir, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(parentDir, ec)) {
            if (ec || !entry.is_regular_file(ec)) continue;
            if (CanonicalArchiveKey(entry.path()) == childKey) continue;
            std::string ext = PathToUtf8(entry.path().extension());
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext != ".pdi") continue;
            std::string stem = PathToUtf8(entry.path().stem());
            if (stem.find(desiredBackupId) != std::string::npos) {
                return entry.path();
            }
        }
    }

    // 3. Multi-hop chain fallback: walk through immediate parent archive
    if (!childManifest.parentArchivePath.empty()) {
        std::filesystem::path recorded = Utf8ToPath(childManifest.parentArchivePath);
        if (std::filesystem::exists(recorded, ec) && std::filesystem::is_regular_file(recorded, ec) &&
            CanonicalArchiveKey(recorded) != childKey) {
            return recorded;
        }
        std::filesystem::path relocated = childArchivePath.parent_path() / recorded.filename();
        if (std::filesystem::exists(relocated, ec) && std::filesystem::is_regular_file(relocated, ec) &&
            CanonicalArchiveKey(relocated) != childKey) {
            return relocated;
        }
    }
    if (!childManifest.parentBackupId.empty() && childManifest.parentBackupId != desiredBackupId &&
        !parentDir.empty() && std::filesystem::exists(parentDir, ec)) {
        for (const auto& entry : std::filesystem::directory_iterator(parentDir, ec)) {
            if (ec || !entry.is_regular_file(ec)) continue;
            if (CanonicalArchiveKey(entry.path()) == childKey) continue;
            std::string ext = PathToUtf8(entry.path().extension());
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext != ".pdi") continue;
            std::string stem = PathToUtf8(entry.path().stem());
            if (stem.find(childManifest.parentBackupId) != std::string::npos) {
                return entry.path();
            }
        }
    }

    return {};
}

static bool ExtractArchiveExImpl(
    const std::filesystem::path& archivePath,
    const std::filesystem::path& destinationDirectory,
    const std::vector<std::string>& itemsToExtract,
    ArchiveExtractOptions& options,
    std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)>& onProgress,
    std::unordered_set<std::string>& activeStack
) {
    std::error_code ec;
    std::string visitKey = CanonicalArchiveKey(archivePath);
    if (!activeStack.insert(visitKey).second) {
        options.outErrors.push_back("Circular parent backup chain detected at: " + PathToUtf8(archivePath));
        return false;
    }
    struct StackPopGuard {
        std::unordered_set<std::string>& s;
        std::string k;
        ~StackPopGuard() { s.erase(k); }
    } popGuard{activeStack, visitKey};

    if (!options.restoreToOriginal && !destinationDirectory.empty()) {
        std::filesystem::create_directories(destinationDirectory, ec);
    }

    ArchiveStreamReader reader;
    if (!reader.Open(archivePath, options.password)) {
        options.outErrors.push_back("Failed to open archive or incorrect decryption password.");
        return false;
    }

    if (reader.GetSize() >= sizeof(PDIHeader)) {
        PDIHeader pdiHeader{};
        if (reader.ReadAt(0, sizeof(PDIHeader), &pdiHeader)) {
            bool isPdi = (memcmp(pdiHeader.magic, "PDSIMG05", 8) == 0 ||
                          memcmp(pdiHeader.magic, "PDSIMG04", 8) == 0 ||
                          memcmp(pdiHeader.magic, "PDSIMG03", 8) == 0 ||
                          memcmp(pdiHeader.magic, "PDSIMG02", 8) == 0 ||
                          memcmp(pdiHeader.magic, "PDSIMG01", 8) == 0);

            if (isPdi && pdiHeader.version >= 5 && memcmp(pdiHeader.magic, "PDSIMG05", 8) == 0) {
                PDIHeaderV5Ext extHdr{};
                std::vector<PDIBlockDesc> blockDir;
                std::vector<PDIChunkLoc> chunkDir;
                std::vector<PDIFileExtent> extentDir;
                BackupManifest manifest;

                if (!ReadV5Metadata(reader, pdiHeader, extHdr, blockDir, chunkDir, extentDir, manifest)) {
                    options.outErrors.push_back("Corrupted PDSIMG05 metadata or block directory.");
                    return false;
                }

                struct RestoreFileInfo {
                    size_t manifestIdx = 0;
                    std::filesystem::path targetPath;
                    uint64_t fileSize = 0;
                    int64_t modifiedTime = 0;
                    std::string expectedSha256;
                    std::string relPath;
                    bool selected = false;
                    bool skipped = false;
                    bool singleBlockContiguous = false;
                    uint32_t singleBlockId = 0;
                    std::vector<size_t> extentIndices;
                    std::atomic<size_t> pendingExtents{0};
                    std::unique_ptr<std::mutex> writeMutex;
                };

                size_t totalManifestFiles = manifest.files.size();
                std::vector<RestoreFileInfo> rfList(totalManifestFiles);
                uint64_t localRestoreBytes = 0;
                size_t localSelectedCount = 0;

                for (size_t i = 0; i < totalManifestFiles; ++i) {
                    const auto& mf = manifest.files[i];
                    if (mf.isDeleted) continue;
                    if (!MatchesSelection(mf.relativePath, itemsToExtract)) continue;

                    std::filesystem::path baseDir = (options.restoreToOriginal && !mf.sourceRoot.empty())
                        ? Utf8ToPath(mf.sourceRoot)
                        : destinationDirectory;
                    std::filesystem::path rawDest = baseDir / Utf8ToPath(mf.relativePath);
                    bool shouldSkip = false;
                    std::filesystem::path finalDest = ResolveConflictPath(rawDest, options.conflictPolicy, shouldSkip);
                    if (shouldSkip) {
                        options.outFilesSkipped++;
                        rfList[i].skipped = true;
                        continue;
                    }

                    auto& rf = rfList[i];
                    rf.manifestIdx = i;
                    rf.targetPath = finalDest;
                    rf.fileSize = mf.fileSize;
                    rf.modifiedTime = mf.lastModifiedTime;
                    rf.expectedSha256 = mf.sha256;
                    rf.relPath = mf.relativePath;
                    rf.selected = true;
                }

                // Map extents to selected files
                for (size_t ei = 0; ei < extentDir.size(); ++ei) {
                    uint32_t fIdx = extentDir[ei].fileIndex;
                    if (fIdx < totalManifestFiles && rfList[fIdx].selected) {
                        rfList[fIdx].extentIndices.push_back(ei);
                    }
                }

                // Identify which blocks are needed and group Single-Block vs Multi-Block vs Parent-Deferred jobs
                std::vector<bool> requiredBlock(blockDir.size(), false);
                std::vector<std::vector<size_t>> singleBlockFiles(blockDir.size());
                struct MultiChunkWriteJob {
                    size_t fileIdx;
                    uint64_t fileOffset;
                    uint32_t offsetInBlock;
                    uint32_t length;
                };
                std::vector<std::vector<MultiChunkWriteJob>> multiBlockJobs(blockDir.size());

                std::unordered_map<std::string, std::vector<std::string>> deferredByParent;
                std::vector<std::string> deferredParentOrder;
                size_t missingExtentErrors = 0;

                DirCreationCache dirCache;
                std::atomic<size_t> filesDoneAtomic{0};
                std::atomic<uint64_t> bytesDoneAtomic{0};
                std::atomic<size_t> verifiedAtomic{0};
                std::atomic<size_t> corruptedAtomic{0};
                std::mutex errMutex;

                for (size_t i = 0; i < totalManifestFiles; ++i) {
                    auto& rf = rfList[i];
                    if (!rf.selected) continue;
                    const auto& mf = manifest.files[i];

                    if (rf.fileSize == 0) {
                        dirCache.EnsureParentExists(rf.targetPath);
                        WriteWholeFileFast(rf.targetPath, nullptr, 0);
                        ApplyFileTimestamp(rf.targetPath, rf.modifiedTime);
                        filesDoneAtomic.fetch_add(1);
                        localSelectedCount++;
                        if (options.verifyIntegrity && !rf.expectedSha256.empty()) {
                            if (CryptoHash::ComputeSHA256(nullptr, 0) == rf.expectedSha256) verifiedAtomic.fetch_add(1);
                            else {
                                corruptedAtomic.fetch_add(1);
                                std::lock_guard<std::mutex> elk(errMutex);
                                options.outErrors.push_back("Hash mismatch for " + rf.relPath);
                            }
                        }
                        continue;
                    }

                    if (rf.extentIndices.empty()) {
                        // Non-empty file carried over unmodified from parent snapshot (Incremental / Differential)
                        std::string pId = !mf.parentBackupId.empty() ? mf.parentBackupId : manifest.parentBackupId;
                        if (pId.empty() && manifest.parentArchivePath.empty()) {
                            corruptedAtomic.fetch_add(1);
                            missingExtentErrors++;
                            options.outErrors.push_back("Missing compressed data and parent backup reference for " + rf.relPath);
                        } else {
                            if (deferredByParent.find(pId) == deferredByParent.end()) {
                                deferredParentOrder.push_back(pId);
                            }
                            deferredByParent[pId].push_back(rf.relPath);
                        }
                        rf.selected = false;
                        continue;
                    }

                    dirCache.EnsureParentExists(rf.targetPath);
                    localSelectedCount++;
                    localRestoreBytes += rf.fileSize;

                    uint32_t firstBlk = chunkDir[extentDir[rf.extentIndices[0]].chunkId].blockId;
                    bool sameBlock = true;
                    for (size_t ei : rf.extentIndices) {
                        uint32_t cid = extentDir[ei].chunkId;
                        uint32_t bid = chunkDir[cid].blockId;
                        if (bid < blockDir.size()) requiredBlock[bid] = true;
                        if (bid != firstBlk) sameBlock = false;
                    }

                    if (sameBlock && rf.fileSize <= blockDir[firstBlk].originalSize) {
                        rf.singleBlockContiguous = true;
                        rf.singleBlockId = firstBlk;
                        singleBlockFiles[firstBlk].push_back(i);
                    } else {
                        // Pre-create multi-block target file & mutex cleanly
                        rf.writeMutex = std::make_unique<std::mutex>();
                        rf.pendingExtents.store(rf.extentIndices.size());
#ifdef _WIN32
                        std::wstring wPath = rf.targetPath.wstring();
                        HANDLE hFile = CreateFileW(wPath.c_str(), GENERIC_WRITE, FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
                        if (hFile != INVALID_HANDLE_VALUE) {
                            LARGE_INTEGER li;
                            li.QuadPart = static_cast<LONGLONG>(rf.fileSize);
                            SetFilePointerEx(hFile, li, NULL, FILE_BEGIN);
                            SetEndOfFile(hFile);
                            CloseHandle(hFile);
                        }
#else
                        {
                            int fd = ::open(rf.targetPath.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
                            if (fd >= 0) {
                                if (::ftruncate(fd, static_cast<off_t>(rf.fileSize)) != 0) {}
                                ::close(fd);
                            }
                        }
#endif
                        for (size_t ei : rf.extentIndices) {
                            const auto& ext = extentDir[ei];
                            const auto& cloc = chunkDir[ext.chunkId];
                            multiBlockJobs[cloc.blockId].push_back({
                                i, ext.fileOffset, cloc.offsetInBlock, cloc.length
                            });
                        }
                    }
                }

                // Multi-threaded selective block decompression & extraction for blocks present in this archive
                size_t reqBlockCount = 0;
                for (bool r : requiredBlock) if (r) reqBlockCount++;

                std::atomic<bool> cancelFlag{false};
                std::atomic<bool> decodeError{false};

                if (reqBlockCount > 0) {
                    size_t hw = options.threadPoolCores > 0
                        ? static_cast<size_t>(options.threadPoolCores)
                        : std::max<size_t>(1, std::thread::hardware_concurrency());
                    size_t numWorkers = std::max<size_t>(1, std::min<size_t>(hw, reqBlockCount));

                    struct EncodedBlockItem {
                        uint32_t blockId;
                        std::vector<uint8_t> compPayload;
                    };

                    std::mutex rqMutex;
                    std::condition_variable rqNotEmpty;
                    std::condition_variable rqSlotFree;
                    std::deque<EncodedBlockItem> readQueue;
                    bool readDone = false;
                    const size_t maxQueued = numWorkers + 2;

                    std::vector<std::thread> workers;
                    workers.reserve(numWorkers);
                    for (size_t w = 0; w < numWorkers; ++w) {
                        workers.emplace_back([&]() {
                            std::vector<uint8_t> blockRaw;
                            std::vector<uint8_t> fileBuf;
                            while (!cancelFlag.load()) {
                                while (options.externalPause && options.externalPause->load(std::memory_order_relaxed)) {
                                    if (options.externalCancel && options.externalCancel->load(std::memory_order_relaxed)) {
                                        cancelFlag = true;
                                        break;
                                    }
                                    std::this_thread::sleep_for(std::chrono::milliseconds(40));
                                }
                                if (cancelFlag.load() || (options.externalCancel && options.externalCancel->load(std::memory_order_relaxed))) {
                                    cancelFlag = true;
                                    break;
                                }
                                EncodedBlockItem item;
                                {
                                    std::unique_lock<std::mutex> lk(rqMutex);
                                    rqNotEmpty.wait(lk, [&]() {
                                        return cancelFlag.load() || !readQueue.empty() || readDone;
                                    });
                                    if (cancelFlag.load()) break;
                                    if (readQueue.empty()) {
                                        if (readDone) break;
                                        continue;
                                    }
                                    item = std::move(readQueue.front());
                                    readQueue.pop_front();
                                }
                                rqSlotFree.notify_one();

                                const auto& bDesc = blockDir[item.blockId];
                                if (!DecompressBlockPayload(bDesc, item.compPayload.data(), item.compPayload.size(), blockRaw)) {
                                    decodeError = true;
                                    cancelFlag = true;
                                    rqNotEmpty.notify_all();
                                    rqSlotFree.notify_all();
                                    break;
                                }
                                item.compPayload.clear();

                                // Extract all Single-Block Files residing inside this block (with zero-read in-memory SHA-256!)
                                for (size_t fIdx : singleBlockFiles[item.blockId]) {
                                    if (cancelFlag.load()) break;
                                    const auto& rf = rfList[fIdx];
                                    fileBuf.resize(static_cast<size_t>(rf.fileSize));
                                    for (size_t ei : rf.extentIndices) {
                                        const auto& ext = extentDir[ei];
                                        const auto& cloc = chunkDir[ext.chunkId];
                                        if (ext.fileOffset + cloc.length <= fileBuf.size() &&
                                            cloc.offsetInBlock + cloc.length <= blockRaw.size()) {
                                            memcpy(fileBuf.data() + ext.fileOffset, blockRaw.data() + cloc.offsetInBlock, cloc.length);
                                        }
                                    }

                                    if (options.verifyIntegrity && !rf.expectedSha256.empty()) {
                                        std::string h = CryptoHash::ComputeSHA256(fileBuf.data(), fileBuf.size());
                                        if (h == rf.expectedSha256) verifiedAtomic.fetch_add(1);
                                        else {
                                            corruptedAtomic.fetch_add(1);
                                            std::lock_guard<std::mutex> elk(errMutex);
                                            options.outErrors.push_back("Hash mismatch for " + rf.relPath);
                                        }
                                    }

                                    if (!WriteWholeFileFast(rf.targetPath, fileBuf.data(), fileBuf.size())) {
                                        std::lock_guard<std::mutex> elk(errMutex);
                                        options.outErrors.push_back("Failed to write: " + rf.relPath);
                                    }
                                    ApplyFileTimestamp(rf.targetPath, rf.modifiedTime);

                                    size_t fDoneNow = filesDoneAtomic.fetch_add(1) + 1;
                                    uint64_t bDoneNow = bytesDoneAtomic.fetch_add(rf.fileSize) + rf.fileSize;
                                    if (onProgress) {
                                        if (!onProgress(fDoneNow, localSelectedCount, bDoneNow, localRestoreBytes, rf.relPath)) {
                                            cancelFlag = true;
                                            rqNotEmpty.notify_all();
                                            rqSlotFree.notify_all();
                                            break;
                                        }
                                    }
                                }

                                // Write slices belonging to Multi-Block files
                                for (const auto& mj : multiBlockJobs[item.blockId]) {
                                    if (cancelFlag.load()) break;
                                    auto& rf = rfList[mj.fileIdx];
                                    if (mj.offsetInBlock + mj.length <= blockRaw.size()) {
                                        std::lock_guard<std::mutex> flk(*rf.writeMutex);
#ifdef _WIN32
                                        std::wstring wPath = rf.targetPath.wstring();
                                        HANDLE hFile = CreateFileW(wPath.c_str(), GENERIC_WRITE, FILE_SHARE_WRITE | FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
                                        if (hFile != INVALID_HANDLE_VALUE) {
                                            LARGE_INTEGER li;
                                            li.QuadPart = static_cast<LONGLONG>(mj.fileOffset);
                                            SetFilePointerEx(hFile, li, NULL, FILE_BEGIN);
                                            DWORD actual = 0;
                                            WriteFile(hFile, blockRaw.data() + mj.offsetInBlock, mj.length, &actual, NULL);
                                            CloseHandle(hFile);
                                        }
#else
                                        {
                                            int fd = ::open(rf.targetPath.c_str(), O_WRONLY);
                                            if (fd >= 0) {
                                                if (::pwrite(fd, blockRaw.data() + mj.offsetInBlock, mj.length, static_cast<off_t>(mj.fileOffset)) < 0) {}
                                                ::close(fd);
                                            }
                                        }
#endif
                                    }

                                    uint64_t bDoneNow = bytesDoneAtomic.fetch_add(mj.length) + mj.length;
                                    if (rf.pendingExtents.fetch_sub(1) == 1) {
                                        ApplyFileTimestamp(rf.targetPath, rf.modifiedTime);
                                        if (options.verifyIntegrity && !rf.expectedSha256.empty()) {
                                            std::string h = CryptoHash::ComputeFileSHA256(rf.targetPath);
                                            if (h == rf.expectedSha256) verifiedAtomic.fetch_add(1);
                                            else {
                                                corruptedAtomic.fetch_add(1);
                                                std::lock_guard<std::mutex> elk(errMutex);
                                                options.outErrors.push_back("Hash mismatch for " + rf.relPath);
                                            }
                                        }
                                        size_t fDoneNow = filesDoneAtomic.fetch_add(1) + 1;
                                        if (onProgress) {
                                            if (!onProgress(fDoneNow, localSelectedCount, bDoneNow, localRestoreBytes, rf.relPath)) {
                                                cancelFlag = true;
                                                rqNotEmpty.notify_all();
                                                rqSlotFree.notify_all();
                                                break;
                                            }
                                        }
                                    }
                                }
                            }
                        });
                    }

                    // Sequential reader feeds only required blocks
                    for (uint32_t bid = 0; bid < blockDir.size() && !cancelFlag.load(); ++bid) {
                        while (options.externalPause && options.externalPause->load(std::memory_order_relaxed)) {
                            if (options.externalCancel && options.externalCancel->load(std::memory_order_relaxed)) {
                                cancelFlag = true;
                                break;
                            }
                            std::this_thread::sleep_for(std::chrono::milliseconds(40));
                        }
                        if (cancelFlag.load() || (options.externalCancel && options.externalCancel->load(std::memory_order_relaxed))) {
                            cancelFlag = true;
                            break;
                        }
                        if (!requiredBlock[bid]) continue;
                        EncodedBlockItem item;
                        item.blockId = bid;
                        item.compPayload.resize(blockDir[bid].compressedSize);
                        if (blockDir[bid].compressedSize > 0 &&
                            !reader.ReadAt(blockDir[bid].fileOffset, blockDir[bid].compressedSize, item.compPayload.data())) {
                            decodeError = true;
                            cancelFlag = true;
                            break;
                        }
                        {
                            std::unique_lock<std::mutex> lk(rqMutex);
                            rqSlotFree.wait(lk, [&]() {
                                return cancelFlag.load() || readQueue.size() < maxQueued;
                            });
                            if (cancelFlag.load()) break;
                            readQueue.push_back(std::move(item));
                        }
                        rqNotEmpty.notify_one();
                    }

                    {
                        std::lock_guard<std::mutex> lk(rqMutex);
                        readDone = true;
                    }
                    rqNotEmpty.notify_all();
                    for (auto& w : workers) if (w.joinable()) w.join();
                }

                reader.Close();

                options.outFilesRestored += filesDoneAtomic.load();
                options.outFilesVerified += verifiedAtomic.load();
                options.outFilesCorrupted += corruptedAtomic.load();
                options.outBytesRestored += bytesDoneAtomic.load();

                bool allOk = (!cancelFlag.load() && !decodeError.load() && missingExtentErrors == 0);

                // Resolve unmodified files carried over from parent archives (Incremental / Differential)
                for (const auto& pId : deferredParentOrder) {
                    if (cancelFlag.load()) {
                        allOk = false;
                        break;
                    }
                    const auto& relPaths = deferredByParent[pId];
                    std::filesystem::path parentPath = ResolveParentArchivePath(archivePath, manifest, pId);
                    if (parentPath.empty() || !std::filesystem::exists(parentPath, ec)) {
                        options.outFilesCorrupted += relPaths.size();
                        options.outErrors.push_back("Parent backup archive not found for incremental/differential restore (expected ID: " +
                            (pId.empty() ? std::string("unknown") : pId) + ")");
                        allOk = false;
                        continue;
                    }

                    ArchiveExtractOptions childOpts;
                    childOpts.conflictPolicy = options.conflictPolicy;
                    childOpts.verifyIntegrity = options.verifyIntegrity;
                    childOpts.restoreToOriginal = options.restoreToOriginal;
                    childOpts.password = options.password;
                    childOpts.threadPoolCores = options.threadPoolCores;
                    childOpts.externalPause = options.externalPause;
                    childOpts.externalCancel = options.externalCancel;

                    bool childOk = ExtractArchiveExImpl(parentPath, destinationDirectory, relPaths, childOpts, onProgress, activeStack);
                    options.outFilesRestored += childOpts.outFilesRestored;
                    options.outFilesSkipped += childOpts.outFilesSkipped;
                    options.outFilesVerified += childOpts.outFilesVerified;
                    options.outFilesCorrupted += childOpts.outFilesCorrupted;
                    options.outBytesRestored += childOpts.outBytesRestored;
                    for (auto& err : childOpts.outErrors) {
                        options.outErrors.push_back(std::move(err));
                    }
                    if (!childOk) allOk = false;
                }

                return allOk;
            }

            // Legacy PDSIMG01-04 extraction
            if (isPdi) {
                std::vector<uint8_t> compCatalog(pdiHeader.catalogCompressedSize);
                if (!reader.ReadAt(pdiHeader.catalogOffset, pdiHeader.catalogCompressedSize, compCatalog.data())) return false;
                std::vector<uint8_t> uncompCatalog;
                if (!Compressor::InflateBuffer(compCatalog.data(), compCatalog.size(), pdiHeader.catalogOriginalSize, uncompCatalog)) return false;
                std::string manifestJson(uncompCatalog.begin(), uncompCatalog.end());
                BackupManifest manifest;
                if (!Catalog::FromJson(manifestJson, manifest)) return false;

                DirCreationCache dirCache;
                if (pdiHeader.blockSize == 0 || (pdiHeader.flags & 8) || ((pdiHeader.flags & 1) && !(pdiHeader.flags & 4))) {
                    std::vector<uint8_t> compPayload(pdiHeader.totalCompressedBytes);
                    if (!reader.ReadAt(sizeof(PDIHeader), pdiHeader.totalCompressedBytes, compPayload.data())) return false;

                    std::vector<uint8_t> solidStream;
                    bool decompOk = false;
                    if (pdiHeader.compressionLevel == 0) {
                        solidStream = std::move(compPayload);
                        decompOk = true;
                    } else if (memcmp(pdiHeader.magic, "PDSIMG04", 8) == 0) {
                        decompOk = LzmaEngine::DecompressExtremeSolid(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                        if (!decompOk) decompOk = Compressor::InflateBuffer(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                        if (!decompOk) decompOk = RangeCoder::Decompress(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                    } else {
                        decompOk = RangeCoder::Decompress(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                        if (!decompOk) decompOk = Compressor::InflateBuffer(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                    }
                    if (!decompOk) return false;

                    size_t totalFiles = manifest.files.size();
                    uint64_t bytesDone = 0;
                    for (size_t i = 0; i < totalFiles; ++i) {
                        const auto& f = manifest.files[i];
                        if (f.isDeleted || !MatchesSelection(f.relativePath, itemsToExtract)) continue;
                        if (onProgress && !onProgress(i, totalFiles, bytesDone, pdiHeader.totalOriginalBytes, f.relativePath)) return false;

                        bool skip = false;
                        std::filesystem::path baseDir = (options.restoreToOriginal && !f.sourceRoot.empty())
                            ? Utf8ToPath(f.sourceRoot)
                            : destinationDirectory;
                        std::filesystem::path outFilePath = ResolveConflictPath(baseDir / Utf8ToPath(f.relativePath), options.conflictPolicy, skip);
                        if (skip) { options.outFilesSkipped++; continue; }

                        dirCache.EnsureParentExists(outFilePath);
                        if (f.fileSize > 0 && f.streamOffset + f.fileSize <= solidStream.size()) {
                            const uint8_t* ptr = solidStream.data() + f.streamOffset;
                            if (options.verifyIntegrity && !f.sha256.empty()) {
                                if (CryptoHash::ComputeSHA256(ptr, static_cast<size_t>(f.fileSize)) == f.sha256) options.outFilesVerified++;
                                else {
                                    options.outFilesCorrupted++;
                                    options.outErrors.push_back("Hash mismatch for " + f.relativePath);
                                }
                            }
                            if (!WriteWholeFileFast(outFilePath, ptr, static_cast<size_t>(f.fileSize))) return false;
                        } else {
                            WriteWholeFileFast(outFilePath, nullptr, 0);
                            if (options.verifyIntegrity && !f.sha256.empty()) {
                                if (CryptoHash::ComputeSHA256(nullptr, 0) == f.sha256) options.outFilesVerified++;
                            }
                        }
                        ApplyFileTimestamp(outFilePath, f.lastModifiedTime);
                        options.outFilesRestored++;
                        options.outBytesRestored += f.fileSize;
                        bytesDone += f.fileSize;
                    }
                    return true;
                }

                // Legacy Block-Dedup PDSIMG02-04
                std::vector<uint8_t> compBlockMap(pdiHeader.blockMapCompressedSize);
                if (pdiHeader.blockMapCompressedSize > 0 &&
                    !reader.ReadAt(sizeof(PDIHeader), pdiHeader.blockMapCompressedSize, compBlockMap.data())) return false;
                std::vector<uint8_t> compPayload(pdiHeader.totalCompressedBytes);
                if (pdiHeader.totalCompressedBytes > 0 &&
                    !reader.ReadAt(sizeof(PDIHeader) + pdiHeader.blockMapCompressedSize, pdiHeader.totalCompressedBytes, compPayload.data())) return false;

                std::vector<uint8_t> uncompBlockMapData;
                if (pdiHeader.blockMapCompressedSize > 0 &&
                    !Compressor::InflateBuffer(compBlockMap.data(), compBlockMap.size(), pdiHeader.totalBlocks * sizeof(uint32_t), uncompBlockMapData)) return false;
                const uint32_t* blockMapPtr = reinterpret_cast<const uint32_t*>(uncompBlockMapData.data());

                std::vector<uint8_t> uniqueBlockPool;
                if (pdiHeader.totalCompressedBytes > 0 &&
                    !Compressor::InflateBuffer(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.uniqueBlocks) * pdiHeader.blockSize, uniqueBlockPool)) return false;

                size_t totalFiles = manifest.files.size();
                uint64_t bytesDone = 0;
                for (size_t i = 0; i < totalFiles; ++i) {
                    const auto& f = manifest.files[i];
                    if (f.isDeleted || !MatchesSelection(f.relativePath, itemsToExtract)) continue;
                    if (onProgress && !onProgress(i, totalFiles, bytesDone, pdiHeader.totalOriginalBytes, f.relativePath)) return false;

                    bool skip = false;
                    std::filesystem::path baseDir = (options.restoreToOriginal && !f.sourceRoot.empty())
                        ? Utf8ToPath(f.sourceRoot)
                        : destinationDirectory;
                    std::filesystem::path outFilePath = ResolveConflictPath(baseDir / Utf8ToPath(f.relativePath), options.conflictPolicy, skip);
                    if (skip) { options.outFilesSkipped++; continue; }

                    dirCache.EnsureParentExists(outFilePath);
                    std::vector<uint8_t> fileBuf;
                    if (f.fileSize > 0) {
                        fileBuf.reserve(static_cast<size_t>(f.fileSize));
                        size_t startBlock = static_cast<size_t>(f.streamOffset / pdiHeader.blockSize);
                        size_t remainingBytes = static_cast<size_t>(f.fileSize);
                        size_t bIdx = startBlock;
                        while (remainingBytes > 0 && bIdx < pdiHeader.totalBlocks) {
                            uint32_t uid = blockMapPtr[bIdx++];
                            size_t writeLen = std::min<size_t>(remainingBytes, static_cast<size_t>(pdiHeader.blockSize));
                            size_t poolOffset = static_cast<size_t>(uid) * pdiHeader.blockSize;
                            if (poolOffset + writeLen <= uniqueBlockPool.size()) {
                                fileBuf.insert(fileBuf.end(), uniqueBlockPool.data() + poolOffset, uniqueBlockPool.data() + poolOffset + writeLen);
                            }
                            remainingBytes -= writeLen;
                        }
                    }
                    if (options.verifyIntegrity && !f.sha256.empty()) {
                        if (CryptoHash::ComputeSHA256(fileBuf.data(), fileBuf.size()) == f.sha256) options.outFilesVerified++;
                        else {
                            options.outFilesCorrupted++;
                            options.outErrors.push_back("Hash mismatch for " + f.relativePath);
                        }
                    }
                    WriteWholeFileFast(outFilePath, fileBuf.data(), fileBuf.size());
                    ApplyFileTimestamp(outFilePath, f.lastModifiedTime);
                    options.outFilesRestored++;
                    options.outBytesRestored += f.fileSize;
                    bytesDone += f.fileSize;
                }
                return true;
            }
        }
    }

    reader.Close();

    // Legacy ZIP fallback
    mz_zip_archive zipArchive{};
    if (!mz_zip_reader_init_file(&zipArchive, archivePath.string().c_str(), 0)) {
        return false;
    }

    DirCreationCache dirCache;
    mz_uint totalEntries = mz_zip_reader_get_num_files(&zipArchive);
    for (mz_uint i = 0; i < totalEntries; ++i) {
        mz_zip_archive_file_stat fileStat{};
        if (!mz_zip_reader_file_stat(&zipArchive, i, &fileStat)) continue;
        if (fileStat.m_is_directory) continue;
        std::string relPath = fileStat.m_filename;
        if (relPath == ".preserve_manifest.json" || relPath == ".preserve_data_manifest.json" ||
            relPath == ".preserve_data/manifest.json" || relPath == ".preservedata/manifest.json") continue;
        if (!MatchesSelection(relPath, itemsToExtract)) continue;

        bool skip = false;
        std::filesystem::path outFilePath = ResolveConflictPath(destinationDirectory / Utf8ToPath(relPath), options.conflictPolicy, skip);
        if (skip) { options.outFilesSkipped++; continue; }

        dirCache.EnsureParentExists(outFilePath);
        if (mz_zip_reader_extract_to_file(&zipArchive, i, outFilePath.string().c_str(), 0)) {
            options.outFilesRestored++;
            options.outBytesRestored += fileStat.m_uncomp_size;
        }
    }
    mz_zip_reader_end(&zipArchive);
    return true;
}

bool Compressor::ExtractArchiveEx(
    const std::filesystem::path& archivePath,
    const std::filesystem::path& destinationDirectory,
    const std::vector<std::string>& itemsToExtract,
    ArchiveExtractOptions& options,
    std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress
) {
    std::unordered_set<std::string> activeStack;
    return ExtractArchiveExImpl(archivePath, destinationDirectory, itemsToExtract, options, onProgress, activeStack);
}

bool Compressor::ExtractArchive(
    const std::filesystem::path& archivePath,
    const std::filesystem::path& destinationDirectory,
    const std::vector<std::string>& itemsToExtract,
    std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress
) {
    ArchiveExtractOptions opts;
    opts.conflictPolicy = 0;
    opts.verifyIntegrity = false;
    return ExtractArchiveEx(archivePath, destinationDirectory, itemsToExtract, opts, std::move(onProgress));
}

// =============================================================================
// Deep Parallel Archive Integrity Verification
// =============================================================================

static bool TestArchiveIntegrityImpl(
    const std::filesystem::path& archivePath,
    std::vector<std::pair<std::string, bool>>& outResults,
    const std::string& password,
    std::unordered_set<std::string>& activeStack,
    std::unordered_map<std::string, std::unordered_map<std::string, bool>>& parentCache
) {
    outResults.clear();
    std::string visitKey = CanonicalArchiveKey(archivePath);
    if (!activeStack.insert(visitKey).second) {
        return false;
    }
    struct StackPopGuard {
        std::unordered_set<std::string>& s;
        std::string k;
        ~StackPopGuard() { s.erase(k); }
    } popGuard{activeStack, visitKey};

    ArchiveStreamReader reader;
    if (reader.Open(archivePath, password) && reader.GetSize() >= sizeof(PDIHeader)) {
        PDIHeader pdiHeader{};
        if (reader.ReadAt(0, sizeof(PDIHeader), &pdiHeader)) {
            bool isPdi = (memcmp(pdiHeader.magic, "PDSIMG05", 8) == 0 ||
                          memcmp(pdiHeader.magic, "PDSIMG04", 8) == 0 ||
                          memcmp(pdiHeader.magic, "PDSIMG03", 8) == 0 ||
                          memcmp(pdiHeader.magic, "PDSIMG02", 8) == 0 ||
                          memcmp(pdiHeader.magic, "PDSIMG01", 8) == 0);

            if (isPdi) {
                if (ComputeHeaderCrc32(pdiHeader) != pdiHeader.headerCrc) return false;

                // PDSIMG05 parallel block & cryptographic verification
                if (pdiHeader.version >= 5 && memcmp(pdiHeader.magic, "PDSIMG05", 8) == 0) {
                    PDIHeaderV5Ext extHdr{};
                    std::vector<PDIBlockDesc> blockDir;
                    std::vector<PDIChunkLoc> chunkDir;
                    std::vector<PDIFileExtent> extentDir;
                    BackupManifest manifest;
                    if (!ReadV5Metadata(reader, pdiHeader, extHdr, blockDir, chunkDir, extentDir, manifest)) return false;

                    // Map extents per file
                    size_t nFiles = manifest.files.size();
                    std::vector<std::vector<size_t>> fileExtents(nFiles);
                    for (size_t ei = 0; ei < extentDir.size(); ++ei) {
                        uint32_t fi = extentDir[ei].fileIndex;
                        if (fi < nFiles) fileExtents[fi].push_back(ei);
                    }

                    std::vector<std::vector<size_t>> singleBlockFiles(blockDir.size());
                    std::vector<bool> fileIsSingleBlock(nFiles, false);
                    std::vector<uint8_t> fileHealth(nFiles, 0); // 1=OK, 2=CORRUPT, 3=DEFERRED_TO_PARENT
                    std::unordered_map<std::string, std::vector<size_t>> deferredByParent;

                    for (size_t fi = 0; fi < nFiles; ++fi) {
                        const auto& mf = manifest.files[fi];
                        if (mf.isDeleted) continue;
                        if (mf.fileSize == 0) {
                            bool ok = (mf.sha256.empty() || CryptoHash::ComputeSHA256(nullptr, 0) == mf.sha256);
                            fileHealth[fi] = ok ? 1 : 2;
                            continue;
                        }
                        if (fileExtents[fi].empty()) {
                            std::string pId = !mf.parentBackupId.empty() ? mf.parentBackupId : manifest.parentBackupId;
                            if (pId.empty() && manifest.parentArchivePath.empty()) {
                                fileHealth[fi] = 2;
                            } else {
                                fileHealth[fi] = 3;
                                deferredByParent[pId].push_back(fi);
                            }
                            continue;
                        }
                        uint32_t blk0 = chunkDir[extentDir[fileExtents[fi][0]].chunkId].blockId;
                        bool same = true;
                        for (size_t ei : fileExtents[fi]) {
                            if (chunkDir[extentDir[ei].chunkId].blockId != blk0) {
                                same = false;
                                break;
                            }
                        }
                        if (same && mf.fileSize <= blockDir[blk0].originalSize) {
                            fileIsSingleBlock[fi] = true;
                            singleBlockFiles[blk0].push_back(fi);
                        }
                    }

                    // Verify every block in parallel + validate chunk CRCs & single-block file SHA-256s
                    std::vector<uint8_t> chunkValid(chunkDir.size(), 0);
                    std::vector<uint8_t> blockValid(blockDir.size(), 0);
                    std::vector<std::vector<uint32_t>> chunksInBlock(blockDir.size());
                    for (uint32_t cid = 0; cid < chunkDir.size(); ++cid) {
                        if (chunkDir[cid].blockId < blockDir.size()) {
                            chunksInBlock[chunkDir[cid].blockId].push_back(cid);
                        }
                    }

                    if (!blockDir.empty()) {
                        size_t hw = std::max<size_t>(1, std::thread::hardware_concurrency());
                        size_t numWorkers = std::min<size_t>(hw, blockDir.size());
                        struct BlockWork { uint32_t id; std::vector<uint8_t> comp; };
                        std::mutex qm;
                        std::condition_variable qcv, qslot;
                        std::deque<BlockWork> bq;
                        bool bDone = false;

                        std::vector<std::thread> workers;
                        for (size_t t = 0; t < numWorkers; ++t) {
                            workers.emplace_back([&]() {
                                std::vector<uint8_t> raw;
                                std::vector<uint8_t> fileBuf;
                                while (true) {
                                    BlockWork item;
                                    {
                                        std::unique_lock<std::mutex> lk(qm);
                                        qcv.wait(lk, [&]() { return !bq.empty() || bDone; });
                                        if (bq.empty()) break;
                                        item = std::move(bq.front());
                                        bq.pop_front();
                                    }
                                    qslot.notify_one();

                                    bool bOk = DecompressBlockPayload(blockDir[item.id], item.comp.data(), item.comp.size(), raw);
                                    blockValid[item.id] = bOk ? 1 : 2;
                                    if (bOk) {
                                        for (uint32_t cid : chunksInBlock[item.id]) {
                                            const auto& cl = chunkDir[cid];
                                            if (cl.offsetInBlock + cl.length <= raw.size() &&
                                                ComputeCrc32(raw.data() + cl.offsetInBlock, cl.length) == cl.crc32) {
                                                chunkValid[cid] = 1;
                                            } else {
                                                chunkValid[cid] = 2;
                                            }
                                        }
                                        for (size_t fi : singleBlockFiles[item.id]) {
                                            const auto& mf = manifest.files[fi];
                                            fileBuf.resize(static_cast<size_t>(mf.fileSize));
                                            bool extentsOk = true;
                                            for (size_t ei : fileExtents[fi]) {
                                                const auto& ext = extentDir[ei];
                                                const auto& cl = chunkDir[ext.chunkId];
                                                if (chunkValid[ext.chunkId] != 1 ||
                                                    ext.fileOffset + cl.length > fileBuf.size() ||
                                                    cl.offsetInBlock + cl.length > raw.size()) {
                                                    extentsOk = false;
                                                    break;
                                                }
                                                memcpy(fileBuf.data() + ext.fileOffset, raw.data() + cl.offsetInBlock, cl.length);
                                            }
                                            bool shaOk = extentsOk && (mf.sha256.empty() ||
                                                CryptoHash::ComputeSHA256(fileBuf.data(), fileBuf.size()) == mf.sha256);
                                            fileHealth[fi] = shaOk ? 1 : 2;
                                        }
                                    } else {
                                        for (size_t fi : singleBlockFiles[item.id]) fileHealth[fi] = 2;
                                    }
                                }
                            });
                        }

                        for (uint32_t bid = 0; bid < blockDir.size(); ++bid) {
                            BlockWork item;
                            item.id = bid;
                            item.comp.resize(blockDir[bid].compressedSize);
                            if (blockDir[bid].compressedSize > 0) {
                                reader.ReadAt(blockDir[bid].fileOffset, blockDir[bid].compressedSize, item.comp.data());
                            }
                            {
                                std::unique_lock<std::mutex> lk(qm);
                                qslot.wait(lk, [&]() { return bq.size() < numWorkers + 2; });
                                bq.push_back(std::move(item));
                            }
                            qcv.notify_one();
                        }
                        {
                            std::lock_guard<std::mutex> lk(qm);
                            bDone = true;
                        }
                        qcv.notify_all();
                        for (auto& w : workers) if (w.joinable()) w.join();
                    }

                    reader.Close();

                    // Resolve carried-over parent entries for Incremental / Differential archives
                    std::error_code ec;
                    for (const auto& [pId, fIndices] : deferredByParent) {
                        std::filesystem::path parentPath = ResolveParentArchivePath(archivePath, manifest, pId);
                        if (parentPath.empty() || !std::filesystem::exists(parentPath, ec)) {
                            for (size_t fi : fIndices) fileHealth[fi] = 2;
                            continue;
                        }
                        std::string pKey = CanonicalArchiveKey(parentPath);
                        if (parentCache.find(pKey) == parentCache.end()) {
                            std::vector<std::pair<std::string, bool>> pRes;
                            TestArchiveIntegrityImpl(parentPath, pRes, password, activeStack, parentCache);
                            auto& pMap = parentCache[pKey];
                            for (const auto& kv : pRes) {
                                pMap[kv.first] = kv.second;
                            }
                        }
                        const auto& pMap = parentCache[pKey];
                        for (size_t fi : fIndices) {
                            auto it = pMap.find(manifest.files[fi].relativePath);
                            fileHealth[fi] = (it != pMap.end() && it->second) ? 1 : 2;
                        }
                    }

                    // Evaluate any multi-block files via chunk digests + block health
                    bool allHealthy = true;
                    for (size_t fi = 0; fi < nFiles; ++fi) {
                        const auto& mf = manifest.files[fi];
                        if (mf.isDeleted) continue;
                        bool fOk = false;
                        if (fileHealth[fi] == 1) {
                            fOk = true;
                        } else if (fileHealth[fi] == 2) {
                            fOk = false;
                        } else {
                            fOk = true;
                            for (size_t ei : fileExtents[fi]) {
                                uint32_t cid = extentDir[ei].chunkId;
                                if (cid >= chunkValid.size() || chunkValid[cid] != 1) {
                                    fOk = false;
                                    break;
                                }
                            }
                        }
                        if (!fOk) allHealthy = false;
                        outResults.push_back({mf.relativePath, fOk});
                    }
                    return allHealthy;
                }

                // Legacy PDSIMG01-04 verification
                std::vector<uint8_t> compCatalog(pdiHeader.catalogCompressedSize);
                if (!reader.ReadAt(pdiHeader.catalogOffset, pdiHeader.catalogCompressedSize, compCatalog.data())) return false;
                std::vector<uint8_t> uncompCatalog;
                if (!Compressor::InflateBuffer(compCatalog.data(), compCatalog.size(), pdiHeader.catalogOriginalSize, uncompCatalog)) return false;
                std::string manifestJson(uncompCatalog.begin(), uncompCatalog.end());
                BackupManifest manifest;
                if (!Catalog::FromJson(manifestJson, manifest)) return false;

                if (pdiHeader.blockSize == 0 || (pdiHeader.flags & 8) || ((pdiHeader.flags & 1) && !(pdiHeader.flags & 4))) {
                    std::vector<uint8_t> compPayload(pdiHeader.totalCompressedBytes);
                    if (!reader.ReadAt(sizeof(PDIHeader), pdiHeader.totalCompressedBytes, compPayload.data())) return false;
                    std::vector<uint8_t> solidStream;
                    bool decompOk = false;
                    if (pdiHeader.compressionLevel == 0) {
                        solidStream = std::move(compPayload);
                        decompOk = true;
                    } else if (memcmp(pdiHeader.magic, "PDSIMG04", 8) == 0) {
                        decompOk = LzmaEngine::DecompressExtremeSolid(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                        if (!decompOk) decompOk = Compressor::InflateBuffer(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                        if (!decompOk) decompOk = RangeCoder::Decompress(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                    } else {
                        decompOk = RangeCoder::Decompress(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                        if (!decompOk) decompOk = Compressor::InflateBuffer(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.totalOriginalBytes), solidStream);
                    }
                    if (!decompOk) return false;

                    bool allHealthy = true;
                    for (const auto& f : manifest.files) {
                        if (f.isDeleted) continue;
                        if (f.fileSize > 0 && f.streamOffset + f.fileSize <= solidStream.size()) {
                            std::string h = CryptoHash::ComputeSHA256(solidStream.data() + f.streamOffset, static_cast<size_t>(f.fileSize));
                            bool ok = (h == f.sha256 || f.sha256.empty());
                            if (!ok) allHealthy = false;
                            outResults.push_back({f.relativePath, ok});
                        } else if (f.fileSize == 0) {
                            outResults.push_back({f.relativePath, true});
                        } else {
                            allHealthy = false;
                            outResults.push_back({f.relativePath, false});
                        }
                    }
                    return allHealthy;
                }

                // Legacy block dedup check
                std::vector<uint8_t> compBlockMap(pdiHeader.blockMapCompressedSize);
                if (pdiHeader.blockMapCompressedSize > 0 &&
                    !reader.ReadAt(sizeof(PDIHeader), pdiHeader.blockMapCompressedSize, compBlockMap.data())) return false;
                std::vector<uint8_t> compPayload(pdiHeader.totalCompressedBytes);
                if (pdiHeader.totalCompressedBytes > 0 &&
                    !reader.ReadAt(sizeof(PDIHeader) + pdiHeader.blockMapCompressedSize, pdiHeader.totalCompressedBytes, compPayload.data())) return false;

                std::vector<uint8_t> uncompBlockMapData;
                if (pdiHeader.blockMapCompressedSize > 0 &&
                    !Compressor::InflateBuffer(compBlockMap.data(), compBlockMap.size(), pdiHeader.totalBlocks * sizeof(uint32_t), uncompBlockMapData)) return false;
                const uint32_t* blockMapPtr = reinterpret_cast<const uint32_t*>(uncompBlockMapData.data());

                std::vector<uint8_t> uniqueBlockPool;
                if (pdiHeader.totalCompressedBytes > 0 &&
                    !Compressor::InflateBuffer(compPayload.data(), compPayload.size(), static_cast<size_t>(pdiHeader.uniqueBlocks) * pdiHeader.blockSize, uniqueBlockPool)) return false;

                bool allHealthy = true;
                for (const auto& f : manifest.files) {
                    if (f.isDeleted) continue;
                    if (f.fileSize > 0) {
                        std::vector<uint8_t> reconstructed;
                        reconstructed.reserve(static_cast<size_t>(f.fileSize));
                        size_t startBlock = static_cast<size_t>(f.streamOffset / pdiHeader.blockSize);
                        size_t remainingBytes = static_cast<size_t>(f.fileSize);
                        size_t bIdx = startBlock;
                        while (remainingBytes > 0 && bIdx < pdiHeader.totalBlocks) {
                            uint32_t uid = blockMapPtr[bIdx++];
                            size_t writeLen = std::min<size_t>(remainingBytes, static_cast<size_t>(pdiHeader.blockSize));
                            size_t poolOffset = static_cast<size_t>(uid) * pdiHeader.blockSize;
                            if (poolOffset + writeLen <= uniqueBlockPool.size()) {
                                reconstructed.insert(reconstructed.end(), uniqueBlockPool.data() + poolOffset, uniqueBlockPool.data() + poolOffset + writeLen);
                            }
                            remainingBytes -= writeLen;
                        }
                        std::string h = CryptoHash::ComputeSHA256(reconstructed.data(), reconstructed.size());
                        bool ok = (h == f.sha256 || f.sha256.empty());
                        if (!ok) allHealthy = false;
                        outResults.push_back({f.relativePath, ok});
                    } else {
                        outResults.push_back({f.relativePath, true});
                    }
                }
                return allHealthy;
            }
        }
    }
    reader.Close();

    // Legacy ZIP fallback
    mz_zip_archive zipArchive{};
    if (!mz_zip_reader_init_file(&zipArchive, archivePath.string().c_str(), 0)) return false;
    mz_uint totalEntries = mz_zip_reader_get_num_files(&zipArchive);
    for (mz_uint i = 0; i < totalEntries; ++i) {
        mz_zip_archive_file_stat fileStat{};
        if (!mz_zip_reader_file_stat(&zipArchive, i, &fileStat)) {
            outResults.push_back({"Entry #" + std::to_string(i), false});
            continue;
        }
        if (fileStat.m_is_directory) continue;
        size_t uncompSize = 0;
        void* pBuf = mz_zip_reader_extract_to_heap(&zipArchive, i, &uncompSize, 0);
        bool ok = (pBuf != nullptr);
        if (pBuf) mz_free(pBuf);
        outResults.push_back({fileStat.m_filename, ok});
    }
    mz_zip_reader_end(&zipArchive);
    return true;
}

bool Compressor::TestArchiveIntegrity(
    const std::filesystem::path& archivePath,
    std::vector<std::pair<std::string, bool>>& outResults,
    const std::string& password
) {
    std::unordered_set<std::string> activeStack;
    std::unordered_map<std::string, std::unordered_map<std::string, bool>> parentCache;
    return TestArchiveIntegrityImpl(archivePath, outResults, password, activeStack, parentCache);
}

} // namespace PreserveData
