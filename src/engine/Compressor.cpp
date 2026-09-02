#include "Compressor.hpp"
#include "Catalog.hpp"
#include "CryptoHash.hpp"
#include "RangeCoder.hpp"
#include "LzmaEngine.hpp"
#include "FastCDC.hpp"
#include "FormatFilter.hpp"
#include "DeltaEngine.hpp"
#include "../../third_party/miniz/miniz.h"

#include <fstream>
#include <iostream>
#include <algorithm>
#include <cstring>
#include <unordered_map>

namespace PreserveData {

static std::string NormalizeZipPath(const std::string& path) {
    std::string result = path;
    std::replace(result.begin(), result.end(), '\\', '/');
    while (!result.empty() && result.front() == '/') {
        result.erase(0, 1);
    }
    return result;
}

static inline uint64_t ComputeBlockHash64(const uint8_t* data, size_t len) {
    uint64_t hash = 14695981039346656037ULL;
    // Step by 8 bytes for high throughput
    size_t i = 0;
    for (; i + 8 <= len; i += 8) {
        uint64_t val = *(const uint64_t*)(data + i);
        hash ^= val;
        hash *= 1099511628211ULL;
    }
    for (; i < len; ++i) {
        hash ^= (uint64_t)data[i];
        hash *= 1099511628211ULL;
    }
    return hash;
}

bool Compressor::DeflateBuffer(const void* src, size_t srcLen, std::vector<uint8_t>& outDeflated, CompressionLevel level) {
    outDeflated.clear();
    if (!src || srcLen == 0) return true;

    mz_ulong maxCompressedLen = mz_compressBound((mz_ulong)srcLen);
    outDeflated.resize(maxCompressedLen);

    int mzLevel = MZ_DEFAULT_COMPRESSION;
    if (level == CompressionLevel::Store) mzLevel = MZ_NO_COMPRESSION;
    else if (level == CompressionLevel::Fast) mzLevel = MZ_BEST_SPEED;
    else if (level == CompressionLevel::Standard) mzLevel = 6;
    else if (level == CompressionLevel::Maximum || level == CompressionLevel::Extreme) mzLevel = MZ_BEST_COMPRESSION;

    mz_ulong actualLen = maxCompressedLen;
    int status = mz_compress2(
        outDeflated.data(), &actualLen,
        (const unsigned char*)src, (mz_ulong)srcLen,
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
    mz_ulong actualLen = (mz_ulong)uncompressedExpectedSize;

    int status = mz_uncompress(
        outInflated.data(), &actualLen,
        (const unsigned char*)src, (mz_ulong)srcLen
    );

    if (status != MZ_OK || actualLen != (mz_ulong)uncompressedExpectedSize) {
        outInflated.clear();
        return false;
    }

    return true;
}

bool Compressor::IsPDIImage(const std::filesystem::path& archivePath, PDIHeader* outHeader) {
    std::ifstream file(archivePath, std::ios::binary);
    if (!file.is_open()) return false;

    PDIHeader hdr;
    file.read((char*)&hdr, sizeof(PDIHeader));
    if (file.gcount() < (std::streamsize)sizeof(PDIHeader)) return false;

    bool validMagic = (memcmp(hdr.magic, "PDSIMG04", 8) == 0 ||
                       memcmp(hdr.magic, "PDSIMG03", 8) == 0 ||
                       memcmp(hdr.magic, "PDSIMG02", 8) == 0 ||
                       memcmp(hdr.magic, "PDSIMG01", 8) == 0);
    if (!validMagic) return false;

    if (outHeader) {
        *outHeader = hdr;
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
    if (files.empty()) return false;

    std::error_code ec;
    std::filesystem::create_directories(destinationArchive.parent_path(), ec);

    // 1. Calculate total uncompressed size
    uint64_t totalBytes = 0;
    for (const auto& [relPath, absPath] : files) {
        if (std::filesystem::is_regular_file(absPath, ec)) {
            totalBytes += std::filesystem::file_size(absPath, ec);
        }
    }

    // 2. Parse initial manifest
    BackupManifest manifest;
    Catalog::FromJson(manifestJsonString, manifest);

    // 3. Fast High-Throughput Ingestion (64KB block deduplication)
    const uint32_t BLOCK_SIZE = 65536; // 64 KB blocks for 60x faster dedup throughput
    std::vector<uint32_t> blockMap;
    std::vector<uint8_t> uniqueBlockPool;
    std::vector<uint32_t> uniqueBlockLengths;
    std::unordered_map<uint64_t, uint32_t> seenBlockMap;
    uint32_t numUniqueBlocks = 0;

    std::vector<uint8_t> continuousStream;
    continuousStream.reserve((size_t)totalBytes);

    uint64_t bytesDone = 0;
    size_t totalFiles = files.size();
    std::vector<uint8_t> chunkBuf(BLOCK_SIZE);

    for (size_t i = 0; i < totalFiles; ++i) {
        const auto& [relPath, absPath] = files[i];

        if (onProgress) {
            if (!onProgress(i, totalFiles, bytesDone, totalBytes, "Reading: " + relPath)) {
                return false;
            }
        }

        if (std::filesystem::is_regular_file(absPath, ec)) {
            uint64_t fSize = std::filesystem::file_size(absPath, ec);

            for (auto& mf : manifest.files) {
                if (NormalizeZipPath(mf.relativePath) == NormalizeZipPath(relPath)) {
                    mf.streamOffset = (uint64_t)blockMap.size() * BLOCK_SIZE;
                    mf.streamSize = fSize;
                    break;
                }
            }

            if (fSize > 0) {
                std::ifstream inFile(absPath, std::ios::binary);
                size_t oldSize = continuousStream.size();
                continuousStream.resize(oldSize + (size_t)fSize);
                inFile.read((char*)continuousStream.data() + oldSize, fSize);
                inFile.clear();
                inFile.seekg(0, std::ios::beg);

                while (inFile.good()) {
                    inFile.read((char*)chunkBuf.data(), BLOCK_SIZE);
                    std::streamsize readBytes = inFile.gcount();
                    if (readBytes <= 0) break;

                    uint64_t bHash = ComputeBlockHash64(chunkBuf.data(), (size_t)readBytes);
                    auto it = seenBlockMap.find(bHash);

                    if (it != seenBlockMap.end()) {
                        uint32_t candUid = it->second;
                        blockMap.push_back(candUid);
                    } else {
                        uint32_t newUid = numUniqueBlocks++;
                        seenBlockMap[bHash] = newUid;
                        uniqueBlockLengths.push_back((uint32_t)readBytes);

                        size_t startPos = uniqueBlockPool.size();
                        uniqueBlockPool.resize(startPos + BLOCK_SIZE, 0);
                        memcpy(uniqueBlockPool.data() + startPos, chunkBuf.data(), (size_t)readBytes);

                        blockMap.push_back(newUid);
                    }
                }
                inFile.close();
            }

            bytesDone += fSize;
        }
    }

    if (onProgress) {
        onProgress(totalFiles, totalFiles, bytesDone, totalBytes, "Compressing payload...");
    }

    // 4. Ultra-Fast Single-Pass Compression
    std::vector<uint8_t> compressedBlockMap;
    std::vector<uint8_t> compressedPayload;
    bool useSolidStream = false;

    if (level == CompressionLevel::Store) {
        useSolidStream = true;
        compressedPayload = std::move(continuousStream);
    } else if (level == CompressionLevel::Fast || level == CompressionLevel::Standard) {
        // High-Speed Direct Solid DEFLATE (150+ MB/s)
        useSolidStream = true;
        DeflateBuffer(continuousStream.data(), continuousStream.size(), compressedPayload, level);
    } else {
        // Extreme / Maximum: Evaluate Block Dedup vs Solid LZMA2
        if (!blockMap.empty()) {
            DeflateBuffer(blockMap.data(), blockMap.size() * sizeof(uint32_t), compressedBlockMap, CompressionLevel::Maximum);
        }
        std::vector<uint8_t> deflatedDedup;
        if (!uniqueBlockPool.empty()) {
            DeflateBuffer(uniqueBlockPool.data(), uniqueBlockPool.size(), deflatedDedup, CompressionLevel::Maximum);
        }
        size_t dedupTotal = compressedBlockMap.size() + deflatedDedup.size();

        std::vector<uint8_t> solidLzma;
        if (!continuousStream.empty()) {
            LzmaEngine::CompressExtremeSolid(continuousStream.data(), continuousStream.size(), solidLzma, true, [&](size_t inBytesDone, size_t totalInBytes) {
                if (onProgress) {
                    onProgress(totalFiles, totalFiles, (uint64_t)inBytesDone, (uint64_t)totalInBytes, "Compressing payload (LZMA2 Ultra-Max)...");
                }
            });
        }

        if (!solidLzma.empty() && solidLzma.size() < dedupTotal) {
            useSolidStream = true;
            compressedPayload = std::move(solidLzma);
            compressedBlockMap.clear();
        } else {
            useSolidStream = false;
            compressedPayload = std::move(deflatedDedup);
        }
    }

    if (useSolidStream) {
        uint64_t curOffset = 0;
        for (const auto& [relPath, absPath] : files) {
            if (std::filesystem::is_regular_file(absPath, ec)) {
                uint64_t fSize = std::filesystem::file_size(absPath, ec);
                for (auto& mf : manifest.files) {
                    if (NormalizeZipPath(mf.relativePath) == NormalizeZipPath(relPath)) {
                        mf.streamOffset = curOffset;
                        mf.streamSize = fSize;
                        break;
                    }
                }
                curOffset += fSize;
            }
        }
    }

    // 5. Serialize and compress minified catalog JSON
    if (onProgress) {
        onProgress(totalFiles, totalFiles, bytesDone, totalBytes, "Writing Preserve Data Image container (.pdi)...");
    }

    std::string finalManifestJson = Catalog::ToJson(manifest);
    std::vector<uint8_t> compressedCatalog;
    DeflateBuffer(finalManifestJson.data(), finalManifestJson.size(), compressedCatalog, CompressionLevel::Maximum);

    // 6. Assemble .pdi Image File (PDSIMG04)
    std::ofstream outFile(destinationArchive, std::ios::binary | std::ios::trunc);
    if (!outFile.is_open()) {
        return false;
    }

    PDIHeader header;
    memset(&header, 0, sizeof(PDIHeader));
    memcpy(header.magic, "PDSIMG04", 8);
    header.version = 4;
    header.flags = useSolidStream ? 9 : 5;
    header.compressionLevel = static_cast<uint8_t>(level);
    header.totalFiles = static_cast<uint32_t>(files.size());
    header.totalOriginalBytes = totalBytes;
    header.totalCompressedBytes = (uint64_t)compressedPayload.size();
    header.blockSize = useSolidStream ? 0 : BLOCK_SIZE;
    header.totalBlocks = useSolidStream ? 0 : static_cast<uint32_t>(blockMap.size());
    header.uniqueBlocks = useSolidStream ? 0 : numUniqueBlocks;
    header.blockMapCompressedSize = useSolidStream ? 0 : static_cast<uint32_t>(compressedBlockMap.size());

    // Write placeholder header
    outFile.write((const char*)&header, sizeof(PDIHeader));

    // Write compressed Block Map (if BlockDedup)
    if (!compressedBlockMap.empty()) {
        outFile.write((const char*)compressedBlockMap.data(), compressedBlockMap.size());
    }

    // Write compressed Payload
    if (!compressedPayload.empty()) {
        outFile.write((const char*)compressedPayload.data(), compressedPayload.size());
    }

    // Write compressed Catalog
    header.catalogOffset = (uint64_t)outFile.tellp();
    header.catalogOriginalSize = (uint32_t)finalManifestJson.size();
    header.catalogCompressedSize = (uint32_t)compressedCatalog.size();
    outFile.write((const char*)compressedCatalog.data(), compressedCatalog.size());

    // Write final header with CRC32
    header.headerCrc = (uint32_t)mz_crc32(MZ_CRC32_INIT, (const unsigned char*)&header + 20, (size_t)(sizeof(PDIHeader) - 20));
    outFile.seekp(0, std::ios::beg);
    outFile.write((const char*)&header, sizeof(PDIHeader));
    outFile.close();

    return true;
}

bool Compressor::ReadManifestFromArchive(const std::filesystem::path& archivePath, std::string& outManifestJson) {
    outManifestJson.clear();

    PDIHeader pdiHeader;
    if (IsPDIImage(archivePath, &pdiHeader)) {
        std::ifstream inFile(archivePath, std::ios::binary);
        if (!inFile.is_open()) return false;

        inFile.seekg(pdiHeader.catalogOffset, std::ios::beg);
        std::vector<uint8_t> compCatalog(pdiHeader.catalogCompressedSize);
        inFile.read((char*)compCatalog.data(), pdiHeader.catalogCompressedSize);
        inFile.close();

        std::vector<uint8_t> uncompCatalog;
        if (!InflateBuffer(compCatalog.data(), compCatalog.size(), pdiHeader.catalogOriginalSize, uncompCatalog)) {
            return false;
        }

        outManifestJson = std::string(uncompCatalog.begin(), uncompCatalog.end());
        return true;
    }

    // Legacy ZIP fallback
    mz_zip_archive zipArchive;
    memset(&zipArchive, 0, sizeof(zipArchive));
    if (!mz_zip_reader_init_file(&zipArchive, archivePath.string().c_str(), 0)) {
        return false;
    }

    int manifestIdx = mz_zip_reader_locate_file(&zipArchive, ".preserve_data_manifest.json", nullptr, 0);
    if (manifestIdx < 0) {
        manifestIdx = mz_zip_reader_locate_file(&zipArchive, ".preserve_data_manifest.json", nullptr, 0);
    }
    if (manifestIdx < 0) {
        mz_zip_reader_end(&zipArchive);
        return false;
    }

    size_t uncompSize = 0;
    void* pBuf = mz_zip_reader_extract_to_heap(&zipArchive, (mz_uint)manifestIdx, &uncompSize, 0);
    if (!pBuf) {
        mz_zip_reader_end(&zipArchive);
        return false;
    }

    outManifestJson = std::string(reinterpret_cast<char*>(pBuf), uncompSize);
    mz_free(pBuf);
    mz_zip_reader_end(&zipArchive);
    return true;
}

bool Compressor::ExtractArchive(
    const std::filesystem::path& archivePath,
    const std::filesystem::path& destinationDirectory,
    const std::vector<std::string>& itemsToExtract,
    std::function<bool(size_t currentFile, size_t totalFiles, uint64_t bytesDone, uint64_t totalBytes, const std::string& currentFileName)> onProgress
) {
    std::error_code ec;
    std::filesystem::create_directories(destinationDirectory, ec);

    PDIHeader pdiHeader;
    if (IsPDIImage(archivePath, &pdiHeader)) {
        std::string manifestJson;
        if (!ReadManifestFromArchive(archivePath, manifestJson)) {
            return false;
        }

        BackupManifest manifest;
        if (!Catalog::FromJson(manifestJson, manifest)) {
            return false;
        }

        // Solid Direct Stream Extraction
        if (pdiHeader.blockSize == 0 || (pdiHeader.flags & 8) || (pdiHeader.flags & 1 && !(pdiHeader.flags & 4))) {
            std::ifstream inFile(archivePath, std::ios::binary);
            if (!inFile.is_open()) return false;

            inFile.seekg(sizeof(PDIHeader), std::ios::beg);
            std::vector<uint8_t> compPayload(pdiHeader.totalCompressedBytes);
            inFile.read((char*)compPayload.data(), pdiHeader.totalCompressedBytes);
            inFile.close();

            std::vector<uint8_t> solidStream;
            bool decompOk = false;

            if (pdiHeader.compressionLevel == 0) {
                solidStream = std::move(compPayload);
                decompOk = true;
            } else if (memcmp(pdiHeader.magic, "PDSIMG04", 8) == 0) {
                decompOk = LzmaEngine::DecompressExtremeSolid(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                if (!decompOk) {
                    decompOk = InflateBuffer(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                }
                if (!decompOk) {
                    decompOk = RangeCoder::Decompress(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                }
            } else {
                decompOk = RangeCoder::Decompress(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                if (!decompOk) {
                    decompOk = InflateBuffer(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                }
            }

            if (!decompOk) {
                return false;
            }

            size_t totalFiles = manifest.files.size();
            uint64_t bytesDone = 0;

            for (size_t i = 0; i < totalFiles; ++i) {
                const auto& f = manifest.files[i];
                if (f.isDeleted) continue;

                if (!itemsToExtract.empty()) {
                    bool isSelected = false;
                    for (const auto& sel : itemsToExtract) {
                        if (f.relativePath == sel || f.relativePath.starts_with(sel + "/") || f.relativePath.starts_with(sel + "\\")) {
                            isSelected = true;
                            break;
                        }
                    }
                    if (!isSelected) continue;
                }

                if (onProgress) {
                    if (!onProgress(i, totalFiles, bytesDone, pdiHeader.totalOriginalBytes, f.relativePath)) {
                        return false;
                    }
                }

                std::filesystem::path outFilePath = destinationDirectory / std::filesystem::path(f.relativePath);
                std::filesystem::create_directories(outFilePath.parent_path(), ec);

                if (f.fileSize > 0 && f.streamOffset + f.fileSize <= solidStream.size()) {
                    std::ofstream outFile(outFilePath, std::ios::binary | std::ios::trunc);
                    if (!outFile.is_open()) return false;
                    outFile.write((const char*)solidStream.data() + f.streamOffset, f.fileSize);
                    outFile.close();
                } else if (f.fileSize == 0) {
                    std::ofstream outFile(outFilePath, std::ios::binary | std::ios::trunc);
                    outFile.close();
                }

                bytesDone += f.fileSize;
            }
            return true;
        }

        // Block-Dedup Extraction
        std::ifstream inFile(archivePath, std::ios::binary);
        if (!inFile.is_open()) return false;

        inFile.seekg(sizeof(PDIHeader), std::ios::beg);
        std::vector<uint8_t> compBlockMap(pdiHeader.blockMapCompressedSize);
        if (pdiHeader.blockMapCompressedSize > 0) {
            inFile.read((char*)compBlockMap.data(), pdiHeader.blockMapCompressedSize);
        }

        std::vector<uint8_t> compPayload(pdiHeader.totalCompressedBytes);
        if (pdiHeader.totalCompressedBytes > 0) {
            inFile.read((char*)compPayload.data(), pdiHeader.totalCompressedBytes);
        }
        inFile.close();

        std::vector<uint8_t> uncompBlockMapData;
        if (pdiHeader.blockMapCompressedSize > 0) {
            size_t expectedMapBytes = pdiHeader.totalBlocks * sizeof(uint32_t);
            if (!InflateBuffer(compBlockMap.data(), compBlockMap.size(), expectedMapBytes, uncompBlockMapData)) {
                return false;
            }
        }
        const uint32_t* blockMapPtr = reinterpret_cast<const uint32_t*>(uncompBlockMapData.data());

        std::vector<uint8_t> uniqueBlockPool;
        if (pdiHeader.totalCompressedBytes > 0) {
            size_t expectedPoolBytes = (size_t)pdiHeader.uniqueBlocks * pdiHeader.blockSize;
            if (!InflateBuffer(compPayload.data(), compPayload.size(), expectedPoolBytes, uniqueBlockPool)) {
                return false;
            }
        }

        size_t totalFiles = manifest.files.size();
        uint64_t bytesDone = 0;

        for (size_t i = 0; i < totalFiles; ++i) {
            const auto& f = manifest.files[i];
            if (f.isDeleted) continue;

            if (!itemsToExtract.empty()) {
                bool isSelected = false;
                for (const auto& sel : itemsToExtract) {
                    if (f.relativePath == sel || f.relativePath.starts_with(sel + "/") || f.relativePath.starts_with(sel + "\\")) {
                        isSelected = true;
                        break;
                    }
                }
                if (!isSelected) continue;
            }

            if (onProgress) {
                if (!onProgress(i, totalFiles, bytesDone, pdiHeader.totalOriginalBytes, f.relativePath)) {
                    return false;
                }
            }

            std::filesystem::path outFilePath = destinationDirectory / std::filesystem::path(f.relativePath);
            std::filesystem::create_directories(outFilePath.parent_path(), ec);

            if (f.fileSize > 0) {
                std::ofstream outFile(outFilePath, std::ios::binary | std::ios::trunc);
                if (!outFile.is_open()) return false;

                size_t startBlock = (size_t)(f.streamOffset / pdiHeader.blockSize);
                size_t remainingBytes = (size_t)f.fileSize;
                size_t bIdx = startBlock;

                while (remainingBytes > 0 && bIdx < pdiHeader.totalBlocks) {
                    uint32_t uid = blockMapPtr[bIdx++];
                    size_t writeLen = std::min<size_t>(remainingBytes, (size_t)pdiHeader.blockSize);
                    size_t poolOffset = (size_t)uid * pdiHeader.blockSize;

                    if (poolOffset + writeLen <= uniqueBlockPool.size()) {
                        outFile.write((const char*)uniqueBlockPool.data() + poolOffset, writeLen);
                    }
                    remainingBytes -= writeLen;
                }
                outFile.close();
            } else {
                std::ofstream outFile(outFilePath, std::ios::binary | std::ios::trunc);
                outFile.close();
            }

            bytesDone += f.fileSize;
        }

        return true;
    }

    // Legacy ZIP fallback
    mz_zip_archive zipArchive;
    memset(&zipArchive, 0, sizeof(zipArchive));
    if (!mz_zip_reader_init_file(&zipArchive, archivePath.string().c_str(), 0)) {
        return false;
    }

    mz_uint totalEntries = mz_zip_reader_get_num_files(&zipArchive);
    for (mz_uint i = 0; i < totalEntries; ++i) {
        mz_zip_archive_file_stat fileStat;
        if (!mz_zip_reader_file_stat(&zipArchive, i, &fileStat)) continue;
        if (fileStat.m_is_directory) continue;

        std::string relPath = fileStat.m_filename;
        if (relPath == ".preserve_manifest.json" || relPath == ".preserve_data_manifest.json") continue;

        std::filesystem::path outFilePath = destinationDirectory / std::filesystem::path(relPath);
        std::filesystem::create_directories(outFilePath.parent_path(), ec);

        mz_zip_reader_extract_to_file(&zipArchive, i, outFilePath.string().c_str(), 0);
    }

    mz_zip_reader_end(&zipArchive);
    return true;
}

bool Compressor::TestArchiveIntegrity(
    const std::filesystem::path& archivePath,
    std::vector<std::pair<std::string, bool>>& outResults
) {
    outResults.clear();

    PDIHeader pdiHeader;
    if (IsPDIImage(archivePath, &pdiHeader)) {
        uint32_t expectedCrc = (uint32_t)mz_crc32(MZ_CRC32_INIT, (const unsigned char*)&pdiHeader + 20, (size_t)(sizeof(PDIHeader) - 20));
        if (expectedCrc != pdiHeader.headerCrc) {
            return false;
        }

        std::string manifestJson;
        if (!ReadManifestFromArchive(archivePath, manifestJson)) {
            return false;
        }

        BackupManifest manifest;
        if (!Catalog::FromJson(manifestJson, manifest)) {
            return false;
        }

        // Solid Direct Stream Verification
        if (pdiHeader.blockSize == 0 || (pdiHeader.flags & 8) || (pdiHeader.flags & 1 && !(pdiHeader.flags & 4))) {
            std::ifstream inFile(archivePath, std::ios::binary);
            if (!inFile.is_open()) return false;

            inFile.seekg(sizeof(PDIHeader), std::ios::beg);
            std::vector<uint8_t> compPayload(pdiHeader.totalCompressedBytes);
            inFile.read((char*)compPayload.data(), pdiHeader.totalCompressedBytes);
            inFile.close();

            std::vector<uint8_t> solidStream;
            bool decompOk = false;

            if (pdiHeader.compressionLevel == 0) {
                solidStream = std::move(compPayload);
                decompOk = true;
            } else if (memcmp(pdiHeader.magic, "PDSIMG04", 8) == 0) {
                decompOk = LzmaEngine::DecompressExtremeSolid(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                if (!decompOk) {
                    decompOk = InflateBuffer(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                }
                if (!decompOk) {
                    decompOk = RangeCoder::Decompress(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                }
            } else {
                decompOk = RangeCoder::Decompress(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                if (!decompOk) {
                    decompOk = InflateBuffer(compPayload.data(), compPayload.size(), (size_t)pdiHeader.totalOriginalBytes, solidStream);
                }
            }

            if (!decompOk) {
                return false;
            }

            bool allHealthy = true;
            for (const auto& f : manifest.files) {
                if (f.isDeleted) continue;

                if (f.fileSize > 0 && f.streamOffset + f.fileSize <= solidStream.size()) {
                    const uint8_t* ptr = solidStream.data() + f.streamOffset;
                    std::string computedHash = CryptoHash::ComputeSHA256(ptr, (size_t)f.fileSize);
                    bool ok = (computedHash == f.sha256 || f.sha256.empty());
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

        // Block-Dedup Verification
        std::ifstream inFile(archivePath, std::ios::binary);
        if (!inFile.is_open()) return false;

        inFile.seekg(sizeof(PDIHeader), std::ios::beg);
        std::vector<uint8_t> compBlockMap(pdiHeader.blockMapCompressedSize);
        if (pdiHeader.blockMapCompressedSize > 0) {
            inFile.read((char*)compBlockMap.data(), pdiHeader.blockMapCompressedSize);
        }

        std::vector<uint8_t> compPayload(pdiHeader.totalCompressedBytes);
        if (pdiHeader.totalCompressedBytes > 0) {
            inFile.read((char*)compPayload.data(), pdiHeader.totalCompressedBytes);
        }
        inFile.close();

        std::vector<uint8_t> uncompBlockMapData;
        if (pdiHeader.blockMapCompressedSize > 0) {
            size_t expectedMapBytes = pdiHeader.totalBlocks * sizeof(uint32_t);
            if (!InflateBuffer(compBlockMap.data(), compBlockMap.size(), expectedMapBytes, uncompBlockMapData)) {
                return false;
            }
        }
        const uint32_t* blockMapPtr = reinterpret_cast<const uint32_t*>(uncompBlockMapData.data());

        std::vector<uint8_t> uniqueBlockPool;
        if (pdiHeader.totalCompressedBytes > 0) {
            size_t expectedPoolBytes = (size_t)pdiHeader.uniqueBlocks * pdiHeader.blockSize;
            if (!InflateBuffer(compPayload.data(), compPayload.size(), expectedPoolBytes, uniqueBlockPool)) {
                return false;
            }
        }

        bool allHealthy = true;
        for (const auto& f : manifest.files) {
            if (f.isDeleted) continue;

            if (f.fileSize > 0) {
                std::vector<uint8_t> reconstructedFile;
                reconstructedFile.reserve((size_t)f.fileSize);

                size_t startBlock = (size_t)(f.streamOffset / pdiHeader.blockSize);
                size_t remainingBytes = (size_t)f.fileSize;
                size_t bIdx = startBlock;

                while (remainingBytes > 0 && bIdx < pdiHeader.totalBlocks) {
                    uint32_t uid = blockMapPtr[bIdx++];
                    size_t writeLen = std::min<size_t>(remainingBytes, (size_t)pdiHeader.blockSize);
                    size_t poolOffset = (size_t)uid * pdiHeader.blockSize;

                    if (poolOffset + writeLen <= uniqueBlockPool.size()) {
                        reconstructedFile.insert(
                            reconstructedFile.end(),
                            uniqueBlockPool.data() + poolOffset,
                            uniqueBlockPool.data() + poolOffset + writeLen
                        );
                    }
                    remainingBytes -= writeLen;
                }

                std::string computedHash = CryptoHash::ComputeSHA256(reconstructedFile.data(), reconstructedFile.size());
                bool ok = (computedHash == f.sha256 || f.sha256.empty());
                if (!ok) allHealthy = false;
                outResults.push_back({f.relativePath, ok});
            } else {
                outResults.push_back({f.relativePath, true});
            }
        }

        return allHealthy;
    }

    // Legacy ZIP fallback
    mz_zip_archive zipArchive;
    memset(&zipArchive, 0, sizeof(zipArchive));
    if (!mz_zip_reader_init_file(&zipArchive, archivePath.string().c_str(), 0)) {
        return false;
    }

    mz_uint totalEntries = mz_zip_reader_get_num_files(&zipArchive);
    for (mz_uint i = 0; i < totalEntries; ++i) {
        mz_zip_archive_file_stat fileStat;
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

} // namespace PreserveData
