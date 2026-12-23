#define NOMINMAX
#include "CryptoHash.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <vector>

#pragma comment(lib, "bcrypt.lib")

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

namespace PreserveData {

namespace {

struct ThreadCngCache {
    BCRYPT_ALG_HANDLE shaAlg = NULL;
    BCRYPT_ALG_HANDLE hmacShaAlg = NULL;
    BCRYPT_ALG_HANDLE aesCbcAlg = NULL;

    ~ThreadCngCache() {
        if (shaAlg) BCryptCloseAlgorithmProvider(shaAlg, 0);
        if (hmacShaAlg) BCryptCloseAlgorithmProvider(hmacShaAlg, 0);
        if (aesCbcAlg) BCryptCloseAlgorithmProvider(aesCbcAlg, 0);
    }

    BCRYPT_ALG_HANDLE GetSha() {
        if (!shaAlg) {
            BCryptOpenAlgorithmProvider(&shaAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0);
        }
        return shaAlg;
    }

    BCRYPT_ALG_HANDLE GetHmacSha() {
        if (!hmacShaAlg) {
            BCryptOpenAlgorithmProvider(&hmacShaAlg, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG);
        }
        return hmacShaAlg;
    }

    BCRYPT_ALG_HANDLE GetAesCbc() {
        if (!aesCbcAlg) {
            if (NT_SUCCESS(BCryptOpenAlgorithmProvider(&aesCbcAlg, BCRYPT_AES_ALGORITHM, NULL, 0))) {
                BCryptSetProperty(aesCbcAlg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
            }
        }
        return aesCbcAlg;
    }
};

inline ThreadCngCache& GetCngCache() {
    thread_local ThreadCngCache cache;
    return cache;
}

bool ComputeHmacSha256Raw(const uint8_t key[32], uint64_t chunkIdx, const uint8_t* data, size_t len, uint8_t outTag[32]) {
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetHmacSha();
    if (!hAlg) return false;
    BCRYPT_HASH_HANDLE hHash = NULL;
    if (!NT_SUCCESS(BCryptCreateHash(hAlg, &hHash, NULL, 0, (PUCHAR)key, 32, 0))) {
        return false;
    }
    NTSTATUS status = BCryptHashData(hHash, (PUCHAR)&chunkIdx, sizeof(chunkIdx), 0);
    size_t offset = 0;
    const size_t kSlice = 0x20000000ULL;
    while (NT_SUCCESS(status) && offset < len) {
        ULONG step = (ULONG)std::min<size_t>(kSlice, len - offset);
        status = BCryptHashData(hHash, (PUCHAR)(data + offset), step, 0);
        offset += step;
    }
    if (NT_SUCCESS(status)) {
        status = BCryptFinishHash(hHash, outTag, 32, 0);
    }
    BCryptDestroyHash(hHash);
    return NT_SUCCESS(status);
}

void ComputeChunkIV(const uint8_t salt[16], const uint8_t baseIV[16], uint64_t chunkIdx, uint8_t outIV[16]) {
    uint8_t buf[40];
    memcpy(buf, salt, 16);
    memcpy(buf + 16, baseIV, 16);
    memcpy(buf + 32, &chunkIdx, 8);
    uint8_t digest[32]{};
    CryptoHash::ComputeSHA256Raw(buf, sizeof(buf), digest);
    memcpy(outIV, digest, 16);
}

bool ConstantTimeEqual(const uint8_t* a, const uint8_t* b, size_t n) {
    uint8_t diff = 0;
    for (size_t i = 0; i < n; ++i) diff |= (a[i] ^ b[i]);
    return diff == 0;
}

} // namespace

std::string CryptoHash::BytesToHex(const uint8_t* data, size_t length) {
    static const char hex[] = "0123456789abcdef";
    std::string out(length * 2, '\0');
    for (size_t i = 0; i < length; ++i) {
        out[i * 2] = hex[(data[i] >> 4) & 0xF];
        out[i * 2 + 1] = hex[data[i] & 0xF];
    }
    return out;
}

bool CryptoHash::ComputeSHA256Raw(const void* data, size_t size, uint8_t outDigest[32]) {
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetSha();
    if (!hAlg) return false;

    BCRYPT_HASH_HANDLE hHash = NULL;
    NTSTATUS status = BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0);
    if (!NT_SUCCESS(status)) return false;

    const uint8_t* ptr = static_cast<const uint8_t*>(data);
    size_t offset = 0;
    const size_t kMaxSlice = 0x20000000ULL; // 512 MiB chunks stay well inside ULONG
    while (NT_SUCCESS(status) && offset < size && ptr != nullptr) {
        ULONG step = static_cast<ULONG>(std::min<size_t>(kMaxSlice, size - offset));
        status = BCryptHashData(hHash, (PUCHAR)(ptr + offset), step, 0);
        offset += step;
    }

    if (NT_SUCCESS(status)) {
        status = BCryptFinishHash(hHash, outDigest, 32, 0);
    }

    BCryptDestroyHash(hHash);
    return NT_SUCCESS(status);
}

std::string CryptoHash::ComputeSHA256(const void* data, size_t size) {
    uint8_t hash[32]{};
    if (!ComputeSHA256Raw(data, size, hash)) return "";
    return BytesToHex(hash, sizeof(hash));
}

std::string CryptoHash::ComputeFileSHA256(const std::filesystem::path& filePath) {
    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open()) return "";

    IncrementalSHA256 hasher;
    if (!hasher.Init()) return "";

    std::vector<uint8_t> buffer(512 * 1024); // 512 KB read buffer
    while (file.good()) {
        file.read(reinterpret_cast<char*>(buffer.data()), buffer.size());
        std::streamsize bytesRead = file.gcount();
        if (bytesRead <= 0) break;
        if (!hasher.Update(buffer.data(), static_cast<size_t>(bytesRead))) return "";
    }

    return hasher.FinishHex();
}

CryptoHash::IncrementalSHA256::IncrementalSHA256() = default;

CryptoHash::IncrementalSHA256::~IncrementalSHA256() {
    if (m_hashHandle) {
        BCryptDestroyHash(static_cast<BCRYPT_HASH_HANDLE>(m_hashHandle));
        m_hashHandle = nullptr;
    }
}

bool CryptoHash::IncrementalSHA256::Init() {
    if (m_hashHandle) {
        BCryptDestroyHash(static_cast<BCRYPT_HASH_HANDLE>(m_hashHandle));
        m_hashHandle = nullptr;
    }
    m_valid = false;
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetSha();
    if (!hAlg) return false;
    BCRYPT_HASH_HANDLE hHash = NULL;
    if (!NT_SUCCESS(BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0))) return false;
    m_hashHandle = hHash;
    m_valid = true;
    return true;
}

bool CryptoHash::IncrementalSHA256::Update(const void* data, size_t size) {
    if (!m_valid || !m_hashHandle) return false;
    if (!data || size == 0) return true;
    const uint8_t* ptr = static_cast<const uint8_t*>(data);
    size_t offset = 0;
    const size_t kMaxSlice = 0x20000000ULL;
    while (offset < size) {
        ULONG step = static_cast<ULONG>(std::min<size_t>(kMaxSlice, size - offset));
        if (!NT_SUCCESS(BCryptHashData(static_cast<BCRYPT_HASH_HANDLE>(m_hashHandle), (PUCHAR)(ptr + offset), step, 0))) {
            m_valid = false;
            return false;
        }
        offset += step;
    }
    return true;
}

bool CryptoHash::IncrementalSHA256::FinishRaw(uint8_t outDigest[32]) {
    if (!m_valid || !m_hashHandle) return false;
    NTSTATUS status = BCryptFinishHash(static_cast<BCRYPT_HASH_HANDLE>(m_hashHandle), outDigest, 32, 0);
    BCryptDestroyHash(static_cast<BCRYPT_HASH_HANDLE>(m_hashHandle));
    m_hashHandle = nullptr;
    m_valid = false;
    return NT_SUCCESS(status);
}

std::string CryptoHash::IncrementalSHA256::FinishHex() {
    uint8_t digest[32]{};
    if (!FinishRaw(digest)) return "";
    return BytesToHex(digest, sizeof(digest));
}

bool CryptoHash::DeriveKeyAndIV(const std::string& password, const uint8_t* salt, size_t saltLen, uint8_t* outKey32, uint8_t* outIV16) {
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetHmacSha();
    if (!hAlg) return false;

    NTSTATUS status = BCryptDeriveKeyPBKDF2(
        hAlg,
        (PUCHAR)password.data(),
        (ULONG)password.length(),
        (PUCHAR)salt,
        (ULONG)saltLen,
        10000,
        outKey32,
        32,
        0
    );
    if (!NT_SUCCESS(status)) return false;

    std::vector<uint8_t> ivInput;
    ivInput.reserve(32 + saltLen);
    ivInput.insert(ivInput.end(), outKey32, outKey32 + 32);
    ivInput.insert(ivInput.end(), salt, salt + saltLen);
    uint8_t ivHash[32]{};
    if (!ComputeSHA256Raw(ivInput.data(), ivInput.size(), ivHash)) return false;
    memcpy(outIV16, ivHash, 16);
    return true;
}

bool CryptoHash::DeriveV2Keys(const std::string& password, const uint8_t* salt, size_t saltLen, uint8_t outEncKey[32], uint8_t outMacKey[32], uint8_t outBaseIV[16]) {
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetHmacSha();
    if (!hAlg) return false;

    uint8_t master[64]{};
    NTSTATUS status = BCryptDeriveKeyPBKDF2(
        hAlg,
        (PUCHAR)password.data(),
        (ULONG)password.length(),
        (PUCHAR)salt,
        (ULONG)saltLen,
        10000,
        master,
        sizeof(master),
        0
    );
    if (!NT_SUCCESS(status)) return false;

    memcpy(outEncKey, master, 32);
    memcpy(outMacKey, master + 32, 32);

    std::vector<uint8_t> ivSeed;
    ivSeed.reserve(32 + saltLen);
    ivSeed.insert(ivSeed.end(), outMacKey, outMacKey + 32);
    ivSeed.insert(ivSeed.end(), salt, salt + saltLen);
    uint8_t ivHash[32]{};
    if (!ComputeSHA256Raw(ivSeed.data(), ivSeed.size(), ivHash)) return false;
    memcpy(outBaseIV, ivHash, 16);
    return true;
}

EncryptedFormat CryptoHash::DetectEncryptionFormat(const std::filesystem::path& filePath, CryptV2Header* outV2Header) {
    std::error_code ec;
    uint64_t fSize = std::filesystem::file_size(filePath, ec);
    if (ec || fSize < 32) return EncryptedFormat::None;

    std::ifstream f(filePath, std::ios::binary);
    if (!f.is_open()) return EncryptedFormat::None;

    char magic[16]{};
    f.read(magic, 16);
    if (f.gcount() < 16) return EncryptedFormat::None;

    if (strncmp(magic, "PDCRYPT02", 9) == 0 && fSize >= sizeof(CryptV2Header)) {
        if (outV2Header) {
            f.seekg(0, std::ios::beg);
            f.read(reinterpret_cast<char*>(outV2Header), sizeof(CryptV2Header));
        }
        return EncryptedFormat::ChunkedV2;
    }
    if (strncmp(magic, "PDCRYPT01", 9) == 0 || strncmp(magic, "SVCRYPT01", 9) == 0) {
        return EncryptedFormat::LegacyV1;
    }
    return EncryptedFormat::None;
}

bool CryptoHash::EncryptAES256(const std::vector<uint8_t>& plaintext, const std::string& password, std::vector<uint8_t>& outCiphertext) {
    if (password.empty()) return false;
    if (plaintext.size() > 0xFFFFFF00ULL) return false; // Legacy V1 is bounded by 32-bit ULONG

    uint8_t salt[16]{};
    BCryptGenRandom(NULL, salt, sizeof(salt), BCRYPT_USE_SYSTEM_PREFERRED_RNG);

    uint8_t key[32]{};
    uint8_t iv[16]{};
    if (!DeriveKeyAndIV(password, salt, sizeof(salt), key, iv)) return false;

    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetAesCbc();
    if (!hAlg) return false;

    BCRYPT_KEY_HANDLE hKey = NULL;
    NTSTATUS status = BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, key, sizeof(key), 0);
    if (!NT_SUCCESS(status)) return false;

    ULONG cipherLen = 0;
    status = BCryptEncrypt(hKey, (PUCHAR)plaintext.data(), (ULONG)plaintext.size(), NULL, iv, sizeof(iv), NULL, 0, &cipherLen, BCRYPT_BLOCK_PADDING);
    if (!NT_SUCCESS(status)) {
        BCryptDestroyKey(hKey);
        return false;
    }

    uint8_t ivEncrypt[16];
    memcpy(ivEncrypt, iv, 16);
    std::vector<uint8_t> encrypted(cipherLen);
    ULONG bytesWritten = 0;
    status = BCryptEncrypt(hKey, (PUCHAR)plaintext.data(), (ULONG)plaintext.size(), NULL, ivEncrypt, sizeof(ivEncrypt), encrypted.data(), cipherLen, &bytesWritten, BCRYPT_BLOCK_PADDING);
    BCryptDestroyKey(hKey);
    if (!NT_SUCCESS(status)) return false;

    const char magic[16] = "PDCRYPT01\0\0\0\0\0\0";
    outCiphertext.clear();
    outCiphertext.insert(outCiphertext.end(), magic, magic + 16);
    outCiphertext.insert(outCiphertext.end(), salt, salt + 16);
    outCiphertext.insert(outCiphertext.end(), encrypted.begin(), encrypted.begin() + bytesWritten);
    return true;
}

bool CryptoHash::DecryptAES256(const std::vector<uint8_t>& ciphertext, const std::string& password, std::vector<uint8_t>& outPlaintext) {
    if (ciphertext.size() < 32 || password.empty()) return false;

    const char* magic = reinterpret_cast<const char*>(ciphertext.data());
    if (strncmp(magic, "PDCRYPT01", 9) != 0 && strncmp(magic, "SVCRYPT01", 9) != 0) return false;
    if (ciphertext.size() - 32 > 0xFFFFFFFFULL) return false;

    const uint8_t* salt = ciphertext.data() + 16;
    const uint8_t* cipherData = ciphertext.data() + 32;
    ULONG cipherDataLen = static_cast<ULONG>(ciphertext.size() - 32);

    uint8_t key[32]{};
    uint8_t iv[16]{};
    if (!DeriveKeyAndIV(password, salt, 16, key, iv)) return false;

    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetAesCbc();
    if (!hAlg) return false;

    BCRYPT_KEY_HANDLE hKey = NULL;
    NTSTATUS status = BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, key, sizeof(key), 0);
    if (!NT_SUCCESS(status)) return false;

    ULONG plainLen = 0;
    uint8_t ivQuery[16];
    memcpy(ivQuery, iv, 16);
    status = BCryptDecrypt(hKey, (PUCHAR)cipherData, cipherDataLen, NULL, ivQuery, sizeof(ivQuery), NULL, 0, &plainLen, BCRYPT_BLOCK_PADDING);
    if (!NT_SUCCESS(status)) {
        BCryptDestroyKey(hKey);
        return false;
    }

    uint8_t ivDecrypt[16];
    memcpy(ivDecrypt, iv, 16);
    outPlaintext.resize(plainLen);
    ULONG bytesWritten = 0;
    status = BCryptDecrypt(hKey, (PUCHAR)cipherData, cipherDataLen, NULL, ivDecrypt, sizeof(ivDecrypt), outPlaintext.data(), plainLen, &bytesWritten, BCRYPT_BLOCK_PADDING);
    BCryptDestroyKey(hKey);
    if (!NT_SUCCESS(status)) return false;

    outPlaintext.resize(bytesWritten);
    return true;
}

// =============================================================================
// Chunked Authenticated Random-Access AES-256 Writer / Reader ("PDCRYPT02")
// =============================================================================

CryptoHash::CryptV2Writer::~CryptV2Writer() {
    if (m_open) Close();
}

bool CryptoHash::CryptV2Writer::Open(const std::filesystem::path& path, const std::string& password, uint32_t chunkSize) {
    if (password.empty() || chunkSize < 4096) return false;
    // Align chunkSize to multiple of 16 bytes so full chunks always encrypt cleanly to chunkSize + 16
    chunkSize = (chunkSize + 15u) & ~15u;

    m_file.open(path, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
    if (!m_file.is_open()) return false;

    memset(&m_hdr, 0, sizeof(m_hdr));
    memcpy(m_hdr.magic, "PDCRYPT02\0\0\0\0\0\0", 16);
    BCryptGenRandom(NULL, m_hdr.salt, sizeof(m_hdr.salt), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    m_hdr.chunkSize = chunkSize;
    m_hdr.flags = 1;
    m_hdr.totalPlainSize = 0;

    if (!DeriveV2Keys(password, m_hdr.salt, sizeof(m_hdr.salt), m_encKey, m_macKey, m_baseIV)) {
        m_file.close();
        return false;
    }

    m_file.write(reinterpret_cast<const char*>(&m_hdr), sizeof(m_hdr));
    m_chunkBuf.clear();
    m_chunkBuf.reserve(chunkSize);
    m_chunk0Head.clear();
    m_hasChunk0 = false;
    m_chunkIndex = 0;
    m_totalWritten = 0;
    m_open = m_file.good();
    return m_open;
}

bool CryptoHash::CryptV2Writer::FlushChunk(uint64_t chunkIdx, const uint8_t* plain, size_t plainLen, uint64_t diskOffset) {
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetAesCbc();
    if (!hAlg) return false;
    BCRYPT_KEY_HANDLE hKey = NULL;
    if (!NT_SUCCESS(BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, m_encKey, sizeof(m_encKey), 0))) return false;

    uint8_t iv[16]{};
    ComputeChunkIV(m_hdr.salt, m_baseIV, chunkIdx, iv);

    ULONG cipherLen = 0;
    NTSTATUS status = BCryptEncrypt(hKey, (PUCHAR)plain, (ULONG)plainLen, NULL, iv, sizeof(iv), NULL, 0, &cipherLen, BCRYPT_BLOCK_PADDING);
    if (!NT_SUCCESS(status)) {
        BCryptDestroyKey(hKey);
        return false;
    }

    uint8_t ivEnc[16];
    memcpy(ivEnc, iv, 16);
    std::vector<uint8_t> cipher(cipherLen);
    ULONG written = 0;
    status = BCryptEncrypt(hKey, (PUCHAR)plain, (ULONG)plainLen, NULL, ivEnc, sizeof(ivEnc), cipher.data(), cipherLen, &written, BCRYPT_BLOCK_PADDING);
    BCryptDestroyKey(hKey);
    if (!NT_SUCCESS(status)) return false;

    uint8_t tag[32]{};
    if (!ComputeHmacSha256Raw(m_macKey, chunkIdx, cipher.data(), written, tag)) return false;

    m_file.seekp(static_cast<std::streamoff>(diskOffset), std::ios::beg);
    m_file.write(reinterpret_cast<const char*>(tag), 32);
    m_file.write(reinterpret_cast<const char*>(cipher.data()), written);
    return m_file.good();
}

bool CryptoHash::CryptV2Writer::Write(const void* data, size_t size) {
    if (!m_open) return false;
    if (!data || size == 0) return true;

    const uint8_t* ptr = static_cast<const uint8_t*>(data);
    size_t rem = size;

    while (rem > 0) {
        size_t space = m_hdr.chunkSize - m_chunkBuf.size();
        size_t take = std::min<size_t>(rem, space);
        m_chunkBuf.insert(m_chunkBuf.end(), ptr, ptr + take);
        ptr += take;
        rem -= take;
        m_totalWritten += take;

        if (m_chunkBuf.size() == m_hdr.chunkSize) {
            uint64_t stride = static_cast<uint64_t>(m_hdr.chunkSize) + 16ULL + 32ULL;
            uint64_t diskOff = sizeof(CryptV2Header) + m_chunkIndex * stride;
            if (m_chunkIndex == 0 && !m_hasChunk0) {
                m_chunk0Head = m_chunkBuf;
                m_hasChunk0 = true;
            }
            if (!FlushChunk(m_chunkIndex, m_chunkBuf.data(), m_chunkBuf.size(), diskOff)) return false;
            m_chunkIndex++;
            m_chunkBuf.clear();
        }
    }
    return true;
}

bool CryptoHash::CryptV2Writer::PatchAtZero(const void* data, size_t size) {
    if (!m_open || !data || size == 0) return true;
    if (size > m_totalWritten) return false;

    if (m_chunkIndex == 0) {
        // Chunk 0 hasn't been flushed yet
        if (size > m_chunkBuf.size()) return false;
        memcpy(m_chunkBuf.data(), data, size);
        return true;
    }

    if (!m_hasChunk0 || size > m_chunk0Head.size()) return false;
    memcpy(m_chunk0Head.data(), data, size);
    return FlushChunk(0, m_chunk0Head.data(), m_chunk0Head.size(), sizeof(CryptV2Header));
}

bool CryptoHash::CryptV2Writer::Close() {
    if (!m_open) return true;
    m_open = false;

    bool ok = true;
    if (!m_chunkBuf.empty() || m_totalWritten == 0) {
        uint64_t stride = static_cast<uint64_t>(m_hdr.chunkSize) + 16ULL + 32ULL;
        uint64_t diskOff = sizeof(CryptV2Header) + m_chunkIndex * stride;
        ok = FlushChunk(m_chunkIndex, m_chunkBuf.data(), m_chunkBuf.size(), diskOff);
        m_chunkBuf.clear();
    }

    if (ok) {
        m_hdr.totalPlainSize = m_totalWritten;
        m_file.seekp(0, std::ios::beg);
        m_file.write(reinterpret_cast<const char*>(&m_hdr), sizeof(m_hdr));
        ok = m_file.good();
    }
    m_chunk0Head.clear();
    m_file.close();
    return ok;
}

CryptoHash::CryptV2Reader::~CryptV2Reader() {
    Close();
}

bool CryptoHash::CryptV2Reader::Open(const std::filesystem::path& path, const std::string& password) {
    Close();
    if (password.empty()) return false;

    std::error_code ec;
    m_fileSize = std::filesystem::file_size(path, ec);
    if (ec || m_fileSize < sizeof(CryptV2Header)) return false;

    m_file.open(path, std::ios::binary);
    if (!m_file.is_open()) return false;

    m_file.read(reinterpret_cast<char*>(&m_hdr), sizeof(m_hdr));
    if (m_file.gcount() != (std::streamsize)sizeof(m_hdr)) return false;
    if (strncmp(m_hdr.magic, "PDCRYPT02", 9) != 0 || m_hdr.chunkSize < 4096) return false;

    if (!DeriveV2Keys(password, m_hdr.salt, sizeof(m_hdr.salt), m_encKey, m_macKey, m_baseIV)) {
        return false;
    }

    m_numChunks = (m_hdr.totalPlainSize == 0)
        ? 1
        : ((m_hdr.totalPlainSize + m_hdr.chunkSize - 1) / m_hdr.chunkSize);

    // Authenticate chunk 0 right away so bad password fails cleanly on Open()
    std::vector<uint8_t> firstPlain;
    if (!DecryptChunk(0, firstPlain)) {
        Close();
        return false;
    }
    m_cachedChunkIdx = 0;
    m_cachedChunkPlain = std::move(firstPlain);
    m_open = true;
    return true;
}

bool CryptoHash::CryptV2Reader::DecryptChunk(uint64_t chunkIdx, std::vector<uint8_t>& outPlain) {
    if (chunkIdx >= m_numChunks) return false;
    uint64_t stride = static_cast<uint64_t>(m_hdr.chunkSize) + 16ULL + 32ULL;
    uint64_t diskOff = sizeof(CryptV2Header) + chunkIdx * stride;
    if (diskOff + 32 >= m_fileSize) return false;

    size_t cipherLen = 0;
    if (chunkIdx + 1 < m_numChunks) {
        cipherLen = static_cast<size_t>(m_hdr.chunkSize) + 16ULL;
    } else {
        uint64_t remFile = m_fileSize - diskOff - 32ULL;
        cipherLen = static_cast<size_t>(remFile);
    }
    if (diskOff + 32ULL + cipherLen > m_fileSize || cipherLen == 0) return false;

    m_file.clear();
    m_file.seekg(static_cast<std::streamoff>(diskOff), std::ios::beg);
    uint8_t storedTag[32]{};
    m_file.read(reinterpret_cast<char*>(storedTag), 32);
    if (m_file.gcount() != 32) return false;

    std::vector<uint8_t> cipher(cipherLen);
    m_file.read(reinterpret_cast<char*>(cipher.data()), cipherLen);
    if (m_file.gcount() != (std::streamsize)cipherLen) return false;

    uint8_t calcTag[32]{};
    if (!ComputeHmacSha256Raw(m_macKey, chunkIdx, cipher.data(), cipher.size(), calcTag)) return false;
    if (!ConstantTimeEqual(storedTag, calcTag, 32)) return false;

    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetAesCbc();
    if (!hAlg) return false;
    BCRYPT_KEY_HANDLE hKey = NULL;
    if (!NT_SUCCESS(BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, m_encKey, sizeof(m_encKey), 0))) return false;

    uint8_t iv[16]{};
    ComputeChunkIV(m_hdr.salt, m_baseIV, chunkIdx, iv);

    outPlain.resize(cipherLen);
    ULONG plainWritten = 0;
    NTSTATUS status = BCryptDecrypt(hKey, cipher.data(), (ULONG)cipherLen, NULL, iv, sizeof(iv), outPlain.data(), (ULONG)cipherLen, &plainWritten, BCRYPT_BLOCK_PADDING);
    BCryptDestroyKey(hKey);
    if (!NT_SUCCESS(status)) return false;

    outPlain.resize(plainWritten);
    return true;
}

bool CryptoHash::CryptV2Reader::ReadAt(uint64_t plainOffset, size_t size, void* outBuf) {
    if (!m_open) return false;
    if (size == 0) return true;
    if (plainOffset + size > m_hdr.totalPlainSize) return false;

    uint8_t* dst = static_cast<uint8_t*>(outBuf);
    size_t rem = size;
    uint64_t pos = plainOffset;

    while (rem > 0) {
        uint64_t chunkIdx = pos / m_hdr.chunkSize;
        size_t inChunkOff = static_cast<size_t>(pos % m_hdr.chunkSize);
        if (m_cachedChunkIdx != chunkIdx) {
            std::vector<uint8_t> dec;
            if (!DecryptChunk(chunkIdx, dec)) return false;
            m_cachedChunkIdx = chunkIdx;
            m_cachedChunkPlain = std::move(dec);
        }
        if (inChunkOff >= m_cachedChunkPlain.size()) return false;
        size_t take = std::min<size_t>(rem, m_cachedChunkPlain.size() - inChunkOff);
        memcpy(dst, m_cachedChunkPlain.data() + inChunkOff, take);
        dst += take;
        pos += take;
        rem -= take;
    }
    return true;
}

void CryptoHash::CryptV2Reader::Close() {
    m_open = false;
    m_cachedChunkIdx = UINT64_MAX;
    m_cachedChunkPlain.clear();
    if (m_file.is_open()) m_file.close();
}

} // namespace PreserveData
