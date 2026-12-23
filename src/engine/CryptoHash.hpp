#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <fstream>
#include <cstdint>

namespace PreserveData {

enum class EncryptedFormat {
    None = 0,
    LegacyV1 = 1, // "PDCRYPT01" / "SVCRYPT01"
    ChunkedV2 = 2 // "PDCRYPT02"
};

#pragma pack(push, 1)
struct CryptV2Header {
    char magic[16];          // "PDCRYPT02\0..."
    uint8_t salt[16];        // 16-byte random salt
    uint32_t chunkSize;      // Plaintext chunk size (default 4 MiB)
    uint32_t flags;          // Version / feature flags (1)
    uint64_t totalPlainSize; // Exact total plaintext length in bytes
};
#pragma pack(pop)

class CryptoHash {
public:
    static constexpr uint32_t DEFAULT_CRYPT_CHUNK_SIZE = 4u * 1024u * 1024u; // 4 MiB

    // Fast hex conversion using lookup table
    static std::string BytesToHex(const uint8_t* data, size_t length);

    // Calculates raw 32-byte SHA-256 digest using cached thread-local CNG handle
    static bool ComputeSHA256Raw(const void* data, size_t size, uint8_t outDigest[32]);

    // Calculates SHA-256 hex string for a given memory buffer
    static std::string ComputeSHA256(const void* data, size_t size);

    // Calculates SHA-256 hex string for a file on disk (reads in 512KB chunks)
    static std::string ComputeFileSHA256(const std::filesystem::path& filePath);

    // Incremental SHA-256 hasher (for single-pass read+hash without extra disk I/O)
    class IncrementalSHA256 {
    public:
        IncrementalSHA256();
        ~IncrementalSHA256();
        IncrementalSHA256(const IncrementalSHA256&) = delete;
        IncrementalSHA256& operator=(const IncrementalSHA256&) = delete;

        bool Init();
        bool Update(const void* data, size_t size);
        bool FinishRaw(uint8_t outDigest[32]);
        std::string FinishHex();

    private:
        void* m_hashHandle = nullptr;
        bool m_valid = false;
    };

    // Detects archive encryption format from header bytes
    static EncryptedFormat DetectEncryptionFormat(const std::filesystem::path& filePath, CryptV2Header* outV2Header = nullptr);

    // Legacy single-buffer AES-256-CBC (PDCRYPT01 compatibility)
    static bool EncryptAES256(const std::vector<uint8_t>& plaintext, const std::string& password, std::vector<uint8_t>& outCiphertext);
    static bool DecryptAES256(const std::vector<uint8_t>& ciphertext, const std::string& password, std::vector<uint8_t>& outPlaintext);

    // Derives a 32-byte key and 16-byte IV from password using PBKDF2/SHA256
    static bool DeriveKeyAndIV(const std::string& password, const uint8_t* salt, size_t saltLen, uint8_t* outKey32, uint8_t* outIV16);

    // Derives separate 32-byte encryption key + 32-byte HMAC key + 16-byte base IV
    static bool DeriveV2Keys(const std::string& password, const uint8_t* salt, size_t saltLen, uint8_t outEncKey[32], uint8_t outMacKey[32], uint8_t outBaseIV[16]);

    // Random-access chunked authenticated AES-256-CBC + HMAC-SHA256 session ("PDCRYPT02")
    class CryptV2Writer {
    public:
        CryptV2Writer() = default;
        ~CryptV2Writer();
        CryptV2Writer(const CryptV2Writer&) = delete;
        CryptV2Writer& operator=(const CryptV2Writer&) = delete;

        bool Open(const std::filesystem::path& path, const std::string& password, uint32_t chunkSize = DEFAULT_CRYPT_CHUNK_SIZE);
        bool Write(const void* data, size_t size);
        uint64_t Tell() const { return m_totalWritten; }
        bool PatchAtZero(const void* data, size_t size); // Patches up to header prefix cleanly
        bool Close();

    private:
        bool FlushChunk(uint64_t chunkIdx, const uint8_t* plain, size_t plainLen, uint64_t diskOffset);

        std::fstream m_file;
        CryptV2Header m_hdr{};
        uint8_t m_encKey[32]{};
        uint8_t m_macKey[32]{};
        uint8_t m_baseIV[16]{};
        std::vector<uint8_t> m_chunkBuf;
        std::vector<uint8_t> m_chunk0Head; // Retained first chunk (<=4MB) for zero-seek header patch
        bool m_hasChunk0 = false;
        uint64_t m_chunkIndex = 0;
        uint64_t m_totalWritten = 0;
        bool m_open = false;
    };

    class CryptV2Reader {
    public:
        CryptV2Reader() = default;
        ~CryptV2Reader();
        CryptV2Reader(const CryptV2Reader&) = delete;
        CryptV2Reader& operator=(const CryptV2Reader&) = delete;

        bool Open(const std::filesystem::path& path, const std::string& password);
        uint64_t GetPlainSize() const { return m_hdr.totalPlainSize; }
        bool ReadAt(uint64_t plainOffset, size_t size, void* outBuf);
        void Close();

    private:
        bool DecryptChunk(uint64_t chunkIdx, std::vector<uint8_t>& outPlain);

        std::ifstream m_file;
        CryptV2Header m_hdr{};
        uint8_t m_encKey[32]{};
        uint8_t m_macKey[32]{};
        uint8_t m_baseIV[16]{};
        uint64_t m_fileSize = 0;
        uint64_t m_numChunks = 0;
        uint64_t m_cachedChunkIdx = UINT64_MAX;
        std::vector<uint8_t> m_cachedChunkPlain;
        bool m_open = false;
    };
};

} // namespace PreserveData
