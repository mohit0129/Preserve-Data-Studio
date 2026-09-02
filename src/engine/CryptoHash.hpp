#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <cstdint>

namespace PreserveData {

class CryptoHash {
public:
    // Calculates SHA-256 hex string for a given memory buffer
    static std::string ComputeSHA256(const void* data, size_t size);

    // Calculates SHA-256 hex string for a file on disk (reads in 64KB chunks)
    static std::string ComputeFileSHA256(const std::filesystem::path& filePath);

    // Encrypts raw data with AES-256-CBC using password derived key (with PKCS7 padding & random IV)
    static bool EncryptAES256(const std::vector<uint8_t>& plaintext, const std::string& password, std::vector<uint8_t>& outCiphertext);

    // Decrypts AES-256-CBC ciphertext using password
    static bool DecryptAES256(const std::vector<uint8_t>& ciphertext, const std::string& password, std::vector<uint8_t>& outPlaintext);

    // Derives a 32-byte key and 16-byte IV from password using PBKDF2/SHA256
    static bool DeriveKeyAndIV(const std::string& password, const uint8_t* salt, size_t saltLen, uint8_t* outKey32, uint8_t* outIV16);
};

} // namespace PreserveData
