#pragma once

#include <atomic>
#include <string>
#include <vector>
#include <filesystem>
#include <functional>
#include <cstdint>

namespace PreserveData {

struct BackupManifest;

enum class CompressionLevel {
    Store = 0,     // Fastest possible throughput + FastCDC deduplication
    Fast = 1,      // High-speed XPRESS_HUFF + FastCDC + media store bypass
    Standard = 6,  // Balanced multi-core DEFLATE + FastCDC + BCJ + media bypass
    Maximum = 9,   // High-ratio multi-core LZMA-V5 (FastMax) + FastCDC + BCJ + media bypass
    Extreme = 10   // Highest-ratio multi-core LZMA-V5 (UltraExtreme) + FastCDC + BCJ + media bypass
};

enum class PDICodecId : uint8_t {
    Raw = 0,
    XpressHuff = 1,
    Deflate = 2,
    LzmaFast = 3,
    LzmaDeep = 4
};

#pragma pack(push, 1)
struct PDIHeader {
    char magic[8];                  // "PDSIMG05", "PDSIMG04", "PDSIMG03", "PDSIMG02", or "PDSIMG01"
    uint16_t version;               // 5 for PDSIMG05
    uint16_t flags;                 // Bit 0: Solid, Bit 1: Encrypted, Bit 2: FastCDC Dedup, Bit 3: LZMA, Bit 4: Delta, Bit 5: V5 Frame Index
    uint8_t compressionLevel;       // 0, 1, 6, 9, 10
    uint8_t reserved[3];            // Codec hints / alignment
    uint32_t headerCrc;             // CRC32 of fields from offset 20
    uint64_t totalOriginalBytes;    // Total uncompressed payload bytes
    uint64_t totalCompressedBytes;  // Total compressed payload bytes
    uint32_t totalFiles;            // Total files count
    uint64_t catalogOffset;         // Offset where manifest JSON starts
    uint32_t catalogCompressedSize; // Size of compressed manifest
    uint32_t catalogOriginalSize;   // Size of uncompressed manifest
    uint32_t blockSize;             // Target superblock size (or legacy block size)
    uint32_t totalBlocks;           // Number of compressed SuperBlocks
    uint32_t uniqueBlocks;          // Number of unique stored chunks
    uint32_t blockMapCompressedSize;// Compressed size of block directory
    uint8_t salt[16];               // Reserved / salt
};

struct PDIHeaderV5Ext {
    uint64_t blockDirOffset;
    uint32_t blockDirCompSize;
    uint32_t blockDirOrigSize;
    uint64_t chunkDirOffset;
    uint32_t chunkDirCompSize;
    uint32_t chunkDirOrigSize;
    uint64_t extentDirOffset;
    uint32_t extentDirCompSize;
    uint32_t extentDirOrigSize;
    uint32_t numBlocks;
    uint32_t numUniqueChunks;
    uint32_t numExtents;
    uint8_t reserved[16];
};

struct PDIBlockDesc {
    uint64_t fileOffset;
    uint32_t compressedSize;
    uint32_t originalSize;
    uint32_t compCrc32;
    uint32_t rawCrc32;
    uint8_t codec;      // PDICodecId
    uint8_t filters;    // Bit 0: x86 BCJ pre-filter
    uint16_t bucket;    // DataTypeCategory
    uint32_t reserved;
};

struct PDIChunkLoc {
    uint32_t blockId;
    uint32_t offsetInBlock;
    uint32_t length;
    uint32_t crc32;
};

struct PDIFileExtent {
    uint32_t fileIndex;
    uint32_t chunkId;
    uint64_t fileOffset;
};
#pragma pack(pop)

struct ArchiveCreateOptions {
    CompressionLevel level = CompressionLevel::Standard;
    std::string encryptionPassword; // If non-empty, writes directly as streaming PDCRYPT02
    int threadPoolCores = 0;        // 0 = Auto (hardware concurrency)
    const std::atomic<bool>* externalPause = nullptr;
    const std::atomic<bool>* externalCancel = nullptr;
};

struct ArchiveExtractOptions {
    int conflictPolicy = 0;         // 0=Overwrite, 1=Skip, 2=KeepBothWithTimestamp
    bool verifyIntegrity = false;   // Perform in-memory/parallel SHA-256 verification during extraction
    bool restoreToOriginal = false; // Restore each file into its recorded mf.sourceRoot instead of destinationDirectory
    std::string password;           // Decryption password if archive is encrypted
    int threadPoolCores = 0;        // 0 = Auto
    const std::atomic<bool>* externalPause = nullptr;
    const std::atomic<bool>* externalCancel = nullptr;
    size_t outFilesRestored = 0;
    size_t outFilesSkipped = 0;
    size_t outFilesVerified = 0;
    size_t outFilesCorrupted = 0;
    uint64_t outBytesRestored = 0;
    std::vector<std::string> outErrors;
};

class Compressor {
public:
    // Compresses a raw memory buffer using DEFLATE
    static bool DeflateBuffer(const void* src, size_t srcLen, std::vector<uint8_t>& outDeflated, CompressionLevel level = CompressionLevel::Standard);

    // Decompresses a DEFLATE memory buffer
    static bool InflateBuffer(const void* src, size_t srcLen, size_t uncompressedExpectedSize, std::vector<uint8_t>& outInflated);

    // Compresses/decompresses a raw memory buffer using Windows native XPRESS_HUFF (Level 1 Fast)
    static bool XpressHuffCompress(const void* src, size_t srcLen, std::vector<uint8_t>& outCompressed);
    static bool XpressHuffDecompress(const void* src, size_t srcLen, size_t expectedSize, std::vector<uint8_t>& outDecompressed);

    // High-performance streaming multi-threaded V5 archive creation (single read pass, bounded RAM)
    static bool CreateArchiveEx(
        const std::filesystem::path& destinationArchive,
        const std::vector<std::pair<std::string, std::filesystem::path>>& files,
        const ArchiveCreateOptions& options,
        BackupManifest& inOutManifest,
        std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress = nullptr
    );

    // Creates a new Preserve Data Image (.pdi) archive (routes through CreateArchiveEx PDSIMG05)
    static bool CreateArchive(
        const std::filesystem::path& destinationArchive,
        const std::vector<std::pair<std::string, std::filesystem::path>>& files,
        CompressionLevel level,
        const std::string& manifestJsonString,
        std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress = nullptr
    );

    // Reads the manifest JSON string stored inside a backup archive (supports .pdi v1-v5, encrypted PDCRYPT02/01, and legacy .zip)
    static bool ReadManifestFromArchive(const std::filesystem::path& archivePath, std::string& outManifestJson, const std::string& password = "");

    // Extracts specific files with selective chunked parallel restore, conflict handling, timestamps, and in-memory verification
    static bool ExtractArchiveEx(
        const std::filesystem::path& archivePath,
        const std::filesystem::path& destinationDirectory,
        const std::vector<std::string>& itemsToExtract,
        ArchiveExtractOptions& options,
        std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress = nullptr
    );

    // Legacy ExtractArchive wrapper (100% compatible)
    static bool ExtractArchive(
        const std::filesystem::path& archivePath,
        const std::filesystem::path& destinationDirectory,
        const std::vector<std::string>& itemsToExtract,
        std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress = nullptr
    );

    // Verifies structural and cryptographic integrity of every entry in the image archive (parallel for PDSIMG05)
    static bool TestArchiveIntegrity(
        const std::filesystem::path& archivePath,
        std::vector<std::pair<std::string, bool>>& outResults,
        const std::string& password = ""
    );

    // Checks if a file is a valid Preserve Data Image (.pdi) (also peeks into PDCRYPT02 if password provided)
    static bool IsPDIImage(const std::filesystem::path& archivePath, PDIHeader* outHeader = nullptr, const std::string& password = "");
};

} // namespace PreserveData
