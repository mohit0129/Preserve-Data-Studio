#pragma once

#include <string>
#include <vector>
#include <filesystem>
#include <functional>
#include <cstdint>

namespace PreserveData {

enum class CompressionLevel {
    Store = 0,     // No compression (fastest)
    Fast = 1,      // Fast DEFLATE compression
    Standard = 6,  // Standard DEFLATE (balanced)
    Maximum = 9,   // Maximum Solid DEFLATE + FastCDC Deduplication
    Extreme = 10   // Ultra Max: LZMA2 Preset 9e (64MB Dictionary) + FastCDC Chunking + Solid Archiving
};

#pragma pack(push, 1)
struct PDIHeader {
    char magic[8];                  // "PDSIMG04", "PDSIMG03", "PDSIMG02", or "PDSIMG01"
    uint16_t version;               // 4
    uint16_t flags;                 // Bit 0: Solid, Bit 1: Encrypted, Bit 2: FastCDC Dedup, Bit 3: LZMA2 9e, Bit 4: Delta
    uint8_t compressionLevel;       // 0, 1, 6, 9, 10
    uint8_t reserved[3];            // Padding
    uint32_t headerCrc;             // CRC32 of fields from offset 20
    uint64_t totalOriginalBytes;    // Total uncompressed payload bytes
    uint64_t totalCompressedBytes;  // Total compressed payload bytes
    uint32_t totalFiles;            // Total files count
    uint64_t catalogOffset;         // Offset where manifest JSON starts
    uint32_t catalogCompressedSize; // Size of compressed manifest
    uint32_t catalogOriginalSize;   // Size of uncompressed manifest
    uint32_t blockSize;             // Block size (1024 or 0 for variable FastCDC/Direct)
    uint32_t totalBlocks;           // Number of blocks/chunks in map
    uint32_t uniqueBlocks;          // Number of unique stored blocks/chunks
    uint32_t blockMapCompressedSize;// Compressed size of block/chunk map
    uint8_t salt[16];               // Cryptographic salt
};
#pragma pack(pop)

class Compressor {
public:
    // Compresses a raw memory buffer using DEFLATE
    static bool DeflateBuffer(const void* src, size_t srcLen, std::vector<uint8_t>& outDeflated, CompressionLevel level = CompressionLevel::Standard);

    // Decompresses a DEFLATE memory buffer
    static bool InflateBuffer(const void* src, size_t srcLen, size_t uncompressedExpectedSize, std::vector<uint8_t>& outInflated);

    // Creates a new Preserve Data Image (.pdi) archive with LZMA2 9e / FastCDC Solid Archiving
    static bool CreateArchive(
        const std::filesystem::path& destinationArchive,
        const std::vector<std::pair<std::string, std::filesystem::path>>& files,
        CompressionLevel level,
        const std::string& manifestJsonString,
        std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress = nullptr
    );

    // Reads the manifest JSON string stored inside a backup archive (supports .pdi v1/v2/v3/v4 and legacy .zip)
    static bool ReadManifestFromArchive(const std::filesystem::path& archivePath, std::string& outManifestJson);

    // Extracts specific files from an archive to a target directory (supports .pdi v1/v2/v3/v4 and legacy .zip)
    static bool ExtractArchive(
        const std::filesystem::path& archivePath,
        const std::filesystem::path& destinationDirectory,
        const std::vector<std::string>& itemsToExtract,
        std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress = nullptr
    );

    // Verifies the structural and cryptographic integrity of every entry in the image archive
    static bool TestArchiveIntegrity(
        const std::filesystem::path& archivePath,
        std::vector<std::pair<std::string, bool>>& outResults
    );

    // Helper: checks if a file is a valid Preserve Data Image (.pdi)
    static bool IsPDIImage(const std::filesystem::path& archivePath, PDIHeader* outHeader = nullptr);
};

} // namespace PreserveData
