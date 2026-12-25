#define NOMINMAX
#include "CryptoHash.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif
#else
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/params.h>
#include <openssl/rand.h>
#endif

namespace PreserveData {

namespace {

#ifdef _WIN32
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
#endif

bool RandomBytes(uint8_t* out, size_t len) {
#ifdef _WIN32
    return NT_SUCCESS(BCryptGenRandom(NULL, out, static_cast<ULONG>(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
#else
    return RAND_bytes(out, static_cast<int>(len)) == 1;
#endif
}

bool ComputeHmacSha256Raw(const uint8_t key[32], uint64_t chunkIdx, const uint8_t* data, size_t len, uint8_t outTag[32]) {
#ifdef _WIN32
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
#else
#if OPENSSL_VERSION_NUMBER >= 0x30000000L
    EVP_MAC* mac = EVP_MAC_fetch(nullptr, "HMAC", nullptr);
    if (!mac) return false;
    EVP_MAC_CTX* ctx = EVP_MAC_CTX_new(mac);
    EVP_MAC_free(mac);
    if (!ctx) return false;
    char digestName[] = "SHA256";
    OSSL_PARAM params[2] = {
        OSSL_PARAM_construct_utf8_string("digest", digestName, 0),
        OSSL_PARAM_construct_end()
    };
    bool ok = EVP_MAC_init(ctx, key, 32, params) == 1 &&
              EVP_MAC_update(ctx, reinterpret_cast<const unsigned char*>(&chunkIdx), sizeof(chunkIdx)) == 1;
    if (ok && data && len > 0) {
        ok = EVP_MAC_update(ctx, data, len) == 1;
    }
    size_t outLen = 0;
    if (ok) {
        ok = EVP_MAC_final(ctx, outTag, &outLen, 32) == 1 && outLen == 32;
    }
    EVP_MAC_CTX_free(ctx);
    return ok;
#else
    HMAC_CTX* ctx = HMAC_CTX_new();
    if (!ctx) return false;
    bool ok = HMAC_Init_ex(ctx, key, 32, EVP_sha256(), nullptr) == 1 &&
              HMAC_Update(ctx, reinterpret_cast<const unsigned char*>(&chunkIdx), sizeof(chunkIdx)) == 1;
    if (ok && data && len > 0) {
        ok = HMAC_Update(ctx, data, len) == 1;
    }
    unsigned int outLen = 0;
    if (ok) {
        ok = HMAC_Final(ctx, outTag, &outLen) == 1 && outLen == 32;
    }
    HMAC_CTX_free(ctx);
    return ok;
#endif
#endif
}

bool Aes256CbcEncrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t* plain, size_t plainLen, std::vector<uint8_t>& outCipher) {
#ifdef _WIN32
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetAesCbc();
    if (!hAlg) return false;
    BCRYPT_KEY_HANDLE hKey = NULL;
    if (!NT_SUCCESS(BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, const_cast<PUCHAR>(key), 32, 0))) return false;
    uint8_t ivQ[16];
    memcpy(ivQ, iv, 16);
    ULONG cipherLen = 0;
    NTSTATUS status = BCryptEncrypt(hKey, const_cast<PUCHAR>(plain), static_cast<ULONG>(plainLen), NULL, ivQ, 16, NULL, 0, &cipherLen, BCRYPT_BLOCK_PADDING);
    if (!NT_SUCCESS(status)) {
        BCryptDestroyKey(hKey);
        return false;
    }
    uint8_t ivE[16];
    memcpy(ivE, iv, 16);
    outCipher.resize(cipherLen);
    ULONG written = 0;
    status = BCryptEncrypt(hKey, const_cast<PUCHAR>(plain), static_cast<ULONG>(plainLen), NULL, ivE, 16, outCipher.data(), cipherLen, &written, BCRYPT_BLOCK_PADDING);
    BCryptDestroyKey(hKey);
    if (!NT_SUCCESS(status)) return false;
    outCipher.resize(written);
    return true;
#else
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;
    outCipher.resize(plainLen + 32);
    int len1 = 0, len2 = 0;
    bool ok = EVP_EncryptInit_ex(ctx, EVP_aes_256_cbc(), nullptr, key, iv) == 1 &&
              EVP_EncryptUpdate(ctx, outCipher.data(), &len1, plain, static_cast<int>(plainLen)) == 1 &&
              EVP_EncryptFinal_ex(ctx, outCipher.data() + len1, &len2) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) {
        outCipher.clear();
        return false;
    }
    outCipher.resize(static_cast<size_t>(len1 + len2));
    return true;
#endif
}

bool Aes256CbcDecrypt(const uint8_t key[32], const uint8_t iv[16], const uint8_t* cipher, size_t cipherLen, std::vector<uint8_t>& outPlain) {
#ifdef _WIN32
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetAesCbc();
    if (!hAlg) return false;
    BCRYPT_KEY_HANDLE hKey = NULL;
    if (!NT_SUCCESS(BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, const_cast<PUCHAR>(key), 32, 0))) return false;
    uint8_t ivQ[16];
    memcpy(ivQ, iv, 16);
    ULONG plainLen = 0;
    NTSTATUS status = BCryptDecrypt(hKey, const_cast<PUCHAR>(cipher), static_cast<ULONG>(cipherLen), NULL, ivQ, 16, NULL, 0, &plainLen, BCRYPT_BLOCK_PADDING);
    if (!NT_SUCCESS(status)) {
        BCryptDestroyKey(hKey);
        return false;
    }
    uint8_t ivD[16];
    memcpy(ivD, iv, 16);
    outPlain.resize(plainLen);
    ULONG written = 0;
    status = BCryptDecrypt(hKey, const_cast<PUCHAR>(cipher), static_cast<ULONG>(cipherLen), NULL, ivD, 16, outPlain.data(), plainLen, &written, BCRYPT_BLOCK_PADDING);
    BCryptDestroyKey(hKey);
    if (!NT_SUCCESS(status)) return false;
    outPlain.resize(written);
    return true;
#else
    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (!ctx) return false;
    outPlain.resize(cipherLen + 16);
    int len1 = 0, len2 = 0;
    bool ok = EVP_DecryptInit_ex(ctx, EVP_aes_256_cbc(), nullptr, key, iv) == 1 &&
              EVP_DecryptUpdate(ctx, outPlain.data(), &len1, cipher, static_cast<int>(cipherLen)) == 1 &&
              EVP_DecryptFinal_ex(ctx, outPlain.data() + len1, &len2) == 1;
    EVP_CIPHER_CTX_free(ctx);
    if (!ok) {
        outPlain.clear();
        return false;
    }
    outPlain.resize(static_cast<size_t>(len1 + len2));
    return true;
#endif
}

bool Pbkdf2Sha256(const std::string& password, const uint8_t* salt, size_t saltLen, uint32_t iterations, uint8_t* outKey, size_t outLen) {
#ifdef _WIN32
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetHmacSha();
    if (!hAlg) return false;
    NTSTATUS status = BCryptDeriveKeyPBKDF2(
        hAlg,
        (PUCHAR)password.data(),
        (ULONG)password.length(),
        (PUCHAR)salt,
        (ULONG)saltLen,
        iterations,
        outKey,
        static_cast<ULONG>(outLen),
        0
    );
    return NT_SUCCESS(status);
#else
    return PKCS5_PBKDF2_HMAC(
        password.data(),
        static_cast<int>(password.length()),
        salt,
        static_cast<int>(saltLen),
        static_cast<int>(iterations),
        EVP_sha256(),
        static_cast<int>(outLen),
        outKey
    ) == 1;
#endif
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
    IncrementalSHA256 h;
    if (!h.Init()) return false;
    if (data && size > 0 && !h.Update(data, size)) return false;
    return h.FinishRaw(outDigest);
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

    std::vector<uint8_t> buffer(512 * 1024);
    while (file.good()) {
        file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        std::streamsize bytesRead = file.gcount();
        if (bytesRead <= 0) break;
        if (!hasher.Update(buffer.data(), static_cast<size_t>(bytesRead))) return "";
    }

    return hasher.FinishHex();
}

CryptoHash::IncrementalSHA256::IncrementalSHA256() = default;

CryptoHash::IncrementalSHA256::~IncrementalSHA256() {
    if (m_hashHandle) {
#ifdef _WIN32
        BCryptDestroyHash(static_cast<BCRYPT_HASH_HANDLE>(m_hashHandle));
#else
        EVP_MD_CTX_free(static_cast<EVP_MD_CTX*>(m_hashHandle));
#endif
        m_hashHandle = nullptr;
    }
}

bool CryptoHash::IncrementalSHA256::Init() {
    if (m_hashHandle) {
#ifdef _WIN32
        BCryptDestroyHash(static_cast<BCRYPT_HASH_HANDLE>(m_hashHandle));
#else
        EVP_MD_CTX_free(static_cast<EVP_MD_CTX*>(m_hashHandle));
#endif
        m_hashHandle = nullptr;
    }
    m_valid = false;
#ifdef _WIN32
    BCRYPT_ALG_HANDLE hAlg = GetCngCache().GetSha();
    if (!hAlg) return false;
    BCRYPT_HASH_HANDLE hHash = NULL;
    if (!NT_SUCCESS(BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0))) return false;
    m_hashHandle = hHash;
#else
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) return false;
    if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1) {
        EVP_MD_CTX_free(ctx);
        return false;
    }
    m_hashHandle = ctx;
#endif
    m_valid = true;
    return true;
}

bool CryptoHash::IncrementalSHA256::Update(const void* data, size_t size) {
    if (!m_valid || !m_hashHandle) return false;
    if (!data || size == 0) return true;
#ifdef _WIN32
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
#else
    if (EVP_DigestUpdate(static_cast<EVP_MD_CTX*>(m_hashHandle), data, size) != 1) {
        m_valid = false;
        return false;
    }
    return true;
#endif
}

bool CryptoHash::IncrementalSHA256::FinishRaw(uint8_t outDigest[32]) {
    if (!m_valid || !m_hashHandle) return false;
#ifdef _WIN32
    NTSTATUS status = BCryptFinishHash(static_cast<BCRYPT_HASH_HANDLE>(m_hashHandle), outDigest, 32, 0);
    BCryptDestroyHash(static_cast<BCRYPT_HASH_HANDLE>(m_hashHandle));
    m_hashHandle = nullptr;
    m_valid = false;
    return NT_SUCCESS(status);
#else
    unsigned int outLen = 0;
    int ok = EVP_DigestFinal_ex(static_cast<EVP_MD_CTX*>(m_hashHandle), outDigest, &outLen);
    EVP_MD_CTX_free(static_cast<EVP_MD_CTX*>(m_hashHandle));
    m_hashHandle = nullptr;
    m_valid = false;
    return ok == 1 && outLen == 32;
#endif
}

std::string CryptoHash::IncrementalSHA256::FinishHex() {
    uint8_t digest[32]{};
    if (!FinishRaw(digest)) return "";
    return BytesToHex(digest, sizeof(digest));
}

bool CryptoHash::DeriveKeyAndIV(const std::string& password, const uint8_t* salt, size_t saltLen, uint8_t* outKey32, uint8_t* outIV16) {
    if (!Pbkdf2Sha256(password, salt, saltLen, 10000, outKey32, 32)) return false;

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
    uint8_t master[64]{};
    if (!Pbkdf2Sha256(password, salt, saltLen, 10000, master, sizeof(master))) return false;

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
    if (plaintext.size() > 0xFFFFFF00ULL) return false;

    uint8_t salt[16]{};
    if (!RandomBytes(salt, sizeof(salt))) return false;

    uint8_t key[32]{};
    uint8_t iv[16]{};
    if (!DeriveKeyAndIV(password, salt, sizeof(salt), key, iv)) return false;

    std::vector<uint8_t> encrypted;
    if (!Aes256CbcEncrypt(key, iv, plaintext.data(), plaintext.size(), encrypted)) return false;

    const char magic[16] = "PDCRYPT01\0\0\0\0\0\0";
    outCiphertext.clear();
    outCiphertext.insert(outCiphertext.end(), magic, magic + 16);
    outCiphertext.insert(outCiphertext.end(), salt, salt + 16);
    outCiphertext.insert(outCiphertext.end(), encrypted.begin(), encrypted.end());
    return true;
}

bool CryptoHash::DecryptAES256(const std::vector<uint8_t>& ciphertext, const std::string& password, std::vector<uint8_t>& outPlaintext) {
    if (ciphertext.size() < 32 || password.empty()) return false;

    const char* magic = reinterpret_cast<const char*>(ciphertext.data());
    if (strncmp(magic, "PDCRYPT01", 9) != 0 && strncmp(magic, "SVCRYPT01", 9) != 0) return false;
    if (ciphertext.size() - 32 > 0xFFFFFFFFULL) return false;

    const uint8_t* salt = ciphertext.data() + 16;
    const uint8_t* cipherData = ciphertext.data() + 32;
    size_t cipherDataLen = ciphertext.size() - 32;

    uint8_t key[32]{};
    uint8_t iv[16]{};
    if (!DeriveKeyAndIV(password, salt, 16, key, iv)) return false;

    return Aes256CbcDecrypt(key, iv, cipherData, cipherDataLen, outPlaintext);
}

// =============================================================================
// Chunked Authenticated Random-Access AES-256 Writer / Reader ("PDCRYPT02")
// =============================================================================

CryptoHash::CryptV2Writer::~CryptV2Writer() {
    if (m_open) Close();
}

bool CryptoHash::CryptV2Writer::Open(const std::filesystem::path& path, const std::string& password, uint32_t chunkSize) {
    if (password.empty() || chunkSize < 4096) return false;
    chunkSize = (chunkSize + 15u) & ~15u;

    m_file.open(path, std::ios::binary | std::ios::in | std::ios::out | std::ios::trunc);
    if (!m_file.is_open()) return false;

    memset(&m_hdr, 0, sizeof(m_hdr));
    memcpy(m_hdr.magic, "PDCRYPT02\0\0\0\0\0\0", 16);
    if (!RandomBytes(m_hdr.salt, sizeof(m_hdr.salt))) {
        m_file.close();
        return false;
    }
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
    uint8_t iv[16]{};
    ComputeChunkIV(m_hdr.salt, m_baseIV, chunkIdx, iv);

    std::vector<uint8_t> cipher;
    if (!Aes256CbcEncrypt(m_encKey, iv, plain, plainLen, cipher)) return false;

    uint8_t tag[32]{};
    if (!ComputeHmacSha256Raw(m_macKey, chunkIdx, cipher.data(), cipher.size(), tag)) return false;

    m_file.seekp(static_cast<std::streamoff>(diskOffset), std::ios::beg);
    m_file.write(reinterpret_cast<const char*>(tag), 32);
    m_file.write(reinterpret_cast<const char*>(cipher.data()), static_cast<std::streamsize>(cipher.size()));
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
    m_file.read(reinterpret_cast<char*>(cipher.data()), static_cast<std::streamsize>(cipherLen));
    if (m_file.gcount() != (std::streamsize)cipherLen) return false;

    uint8_t calcTag[32]{};
    if (!ComputeHmacSha256Raw(m_macKey, chunkIdx, cipher.data(), cipher.size(), calcTag)) return false;
    if (!ConstantTimeEqual(storedTag, calcTag, 32)) return false;

    uint8_t iv[16]{};
    ComputeChunkIV(m_hdr.salt, m_baseIV, chunkIdx, iv);
    return Aes256CbcDecrypt(m_encKey, iv, cipher.data(), cipher.size(), outPlain);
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
