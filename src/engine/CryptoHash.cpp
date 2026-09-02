#include "CryptoHash.hpp"
#include <windows.h>
#include <bcrypt.h>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <vector>
#include <random>

#pragma comment(lib, "bcrypt.lib")

#ifndef NT_SUCCESS
#define NT_SUCCESS(Status) (((NTSTATUS)(Status)) >= 0)
#endif

namespace PreserveData {

static std::string ToHex(const uint8_t* data, size_t length) {
    std::ostringstream oss;
    for (size_t i = 0; i < length; ++i) {
        oss << std::hex << std::setw(2) << std::setfill('0') << static_cast<int>(data[i]);
    }
    return oss.str();
}

std::string CryptoHash::ComputeSHA256(const void* data, size_t size) {
    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    NTSTATUS status = 0;

    status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0);
    if (!NT_SUCCESS(status)) return "";

    status = BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0);
    if (!NT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return "";
    }

    if (size > 0 && data != nullptr) {
        status = BCryptHashData(hHash, (PUCHAR)data, (ULONG)size, 0);
    }

    uint8_t hash[32] = {0};
    if (NT_SUCCESS(status)) {
        status = BCryptFinishHash(hHash, hash, sizeof(hash), 0);
    }

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    if (!NT_SUCCESS(status)) return "";
    return ToHex(hash, sizeof(hash));
}

std::string CryptoHash::ComputeFileSHA256(const std::filesystem::path& filePath) {
    std::ifstream file(filePath, std::ios::binary);
    if (!file.is_open()) {
        return "";
    }

    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_HASH_HANDLE hHash = NULL;
    NTSTATUS status = 0;

    status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, 0);
    if (!NT_SUCCESS(status)) return "";

    status = BCryptCreateHash(hAlg, &hHash, NULL, 0, NULL, 0, 0);
    if (!NT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return "";
    }

    std::vector<char> buffer(65536); // 64 KB read buffer
    while (file.read(buffer.data(), buffer.size()) || file.gcount() > 0) {
        std::streamsize bytesRead = file.gcount();
        if (bytesRead <= 0) break;
        status = BCryptHashData(hHash, (PUCHAR)buffer.data(), (ULONG)bytesRead, 0);
        if (!NT_SUCCESS(status)) break;
    }

    uint8_t hash[32] = {0};
    if (NT_SUCCESS(status)) {
        status = BCryptFinishHash(hHash, hash, sizeof(hash), 0);
    }

    BCryptDestroyHash(hHash);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    if (!NT_SUCCESS(status)) return "";
    return ToHex(hash, sizeof(hash));
}

bool CryptoHash::DeriveKeyAndIV(const std::string& password, const uint8_t* salt, size_t saltLen, uint8_t* outKey32, uint8_t* outIV16) {
    BCRYPT_ALG_HANDLE hAlg = NULL;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (!NT_SUCCESS(status)) return false;

    // PBKDF2 using BCryptDeriveKeyPBKDF2
    status = BCryptDeriveKeyPBKDF2(
        hAlg,
        (PUCHAR)password.data(),
        (ULONG)password.length(),
        (PUCHAR)salt,
        (ULONG)saltLen,
        10000, // 10,000 iterations
        outKey32,
        32,
        0
    );

    BCryptCloseAlgorithmProvider(hAlg, 0);
    if (!NT_SUCCESS(status)) return false;

    // Derive IV by hashing Key + Salt
    std::vector<uint8_t> ivInput;
    ivInput.insert(ivInput.end(), outKey32, outKey32 + 32);
    ivInput.insert(ivInput.end(), salt, salt + saltLen);
    std::string ivHash = ComputeSHA256(ivInput.data(), ivInput.size());
    for (size_t i = 0; i < 16; ++i) {
        std::string byteStr = ivHash.substr(i * 2, 2);
        outIV16[i] = static_cast<uint8_t>(std::stoul(byteStr, nullptr, 16));
    }

    return true;
}

bool CryptoHash::EncryptAES256(const std::vector<uint8_t>& plaintext, const std::string& password, std::vector<uint8_t>& outCiphertext) {
    if (password.empty()) return false;

    // Generate 16-byte random salt
    uint8_t salt[16];
    BCryptGenRandom(NULL, salt, sizeof(salt), BCRYPT_USE_SYSTEM_PREFERRED_RNG);

    uint8_t key[32] = {0};
    uint8_t iv[16] = {0};
    if (!DeriveKeyAndIV(password, salt, sizeof(salt), key, iv)) return false;

    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_KEY_HANDLE hKey = NULL;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, NULL, 0);
    if (!NT_SUCCESS(status)) return false;

    status = BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
    if (!NT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }

    status = BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, key, sizeof(key), 0);
    if (!NT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }

    ULONG cipherLen = 0;
    // Query required buffer length (with PKCS7 padding)
    status = BCryptEncrypt(hKey, (PUCHAR)plaintext.data(), (ULONG)plaintext.size(), NULL, iv, sizeof(iv), NULL, 0, &cipherLen, BCRYPT_BLOCK_PADDING);
    if (!NT_SUCCESS(status)) {
        BCryptDestroyKey(hKey);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }

    // Reset IV for actual encryption
    uint8_t ivEncrypt[16];
    memcpy(ivEncrypt, iv, 16);

    std::vector<uint8_t> encrypted(cipherLen);
    ULONG bytesWritten = 0;
    status = BCryptEncrypt(hKey, (PUCHAR)plaintext.data(), (ULONG)plaintext.size(), NULL, ivEncrypt, sizeof(ivEncrypt), encrypted.data(), cipherLen, &bytesWritten, BCRYPT_BLOCK_PADDING);

    BCryptDestroyKey(hKey);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    if (!NT_SUCCESS(status)) return false;

    // Output format: [16 bytes Magic: "PDCRYPT01\0\0\0\0\0\0\0"] [16 bytes Salt] [Ciphertext]
    const char magic[16] = "PDCRYPT01\0\0\0\0\0\0";
    outCiphertext.clear();
    outCiphertext.insert(outCiphertext.end(), magic, magic + 16);
    outCiphertext.insert(outCiphertext.end(), salt, salt + 16);
    outCiphertext.insert(outCiphertext.end(), encrypted.begin(), encrypted.begin() + bytesWritten);

    return true;
}

bool CryptoHash::DecryptAES256(const std::vector<uint8_t>& ciphertext, const std::string& password, std::vector<uint8_t>& outPlaintext) {
    if (ciphertext.size() < 32 || password.empty()) return false;

    const char* magic = (const char*)ciphertext.data();
    if (strncmp(magic, "PDCRYPT01", 9) != 0 && strncmp(magic, "SVCRYPT01", 9) != 0) return false;

    const uint8_t* salt = ciphertext.data() + 16;
    const uint8_t* cipherData = ciphertext.data() + 32;
    ULONG cipherDataLen = static_cast<ULONG>(ciphertext.size() - 32);

    uint8_t key[32] = {0};
    uint8_t iv[16] = {0};
    if (!DeriveKeyAndIV(password, salt, 16, key, iv)) return false;

    BCRYPT_ALG_HANDLE hAlg = NULL;
    BCRYPT_KEY_HANDLE hKey = NULL;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, NULL, 0);
    if (!NT_SUCCESS(status)) return false;

    status = BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_CBC, sizeof(BCRYPT_CHAIN_MODE_CBC), 0);
    if (!NT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }

    status = BCryptGenerateSymmetricKey(hAlg, &hKey, NULL, 0, key, sizeof(key), 0);
    if (!NT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }

    ULONG plainLen = 0;
    uint8_t ivQuery[16];
    memcpy(ivQuery, iv, 16);
    status = BCryptDecrypt(hKey, (PUCHAR)cipherData, cipherDataLen, NULL, ivQuery, sizeof(ivQuery), NULL, 0, &plainLen, BCRYPT_BLOCK_PADDING);
    if (!NT_SUCCESS(status)) {
        BCryptDestroyKey(hKey);
        BCryptCloseAlgorithmProvider(hAlg, 0);
        return false;
    }

    uint8_t ivDecrypt[16];
    memcpy(ivDecrypt, iv, 16);
    outPlaintext.resize(plainLen);
    ULONG bytesWritten = 0;
    status = BCryptDecrypt(hKey, (PUCHAR)cipherData, cipherDataLen, NULL, ivDecrypt, sizeof(ivDecrypt), outPlaintext.data(), plainLen, &bytesWritten, BCRYPT_BLOCK_PADDING);

    BCryptDestroyKey(hKey);
    BCryptCloseAlgorithmProvider(hAlg, 0);

    if (!NT_SUCCESS(status)) return false;
    outPlaintext.resize(bytesWritten);
    return true;
}

} // namespace PreserveData
