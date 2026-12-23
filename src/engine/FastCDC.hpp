#pragma once

#include <vector>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <array>

namespace PreserveData {

struct ChunkInfo {
    uint64_t offset;
    uint32_t length;
    std::string hash256;
    uint32_t chunkUid;
};

struct ChunkBoundary {
    size_t offset;
    uint32_t length;
};

class FastCDC {
public:
    static constexpr uint32_t DEFAULT_MIN_CHUNK = 16384;   // 16 KB
    static constexpr uint32_t DEFAULT_AVG_CHUNK = 65536;   // 64 KB
    static constexpr uint32_t DEFAULT_MAX_CHUNK = 262144;  // 256 KB

    // Ultra-fast boundary detection only (no heap hash allocation)
    static void CutBoundaries(
        const uint8_t* data,
        size_t size,
        std::vector<ChunkBoundary>& outBoundaries,
        uint32_t minChunk = DEFAULT_MIN_CHUNK,
        uint32_t avgChunk = DEFAULT_AVG_CHUNK,
        uint32_t maxChunk = DEFAULT_MAX_CHUNK
    );

    // Cuts a continuous byte buffer into content-defined chunks using FastCDC Gear algorithm
    static std::vector<ChunkInfo> CutChunks(
        const uint8_t* data,
        size_t size,
        uint32_t minChunk = DEFAULT_MIN_CHUNK,
        uint32_t avgChunk = DEFAULT_AVG_CHUNK,
        uint32_t maxChunk = DEFAULT_MAX_CHUNK
    );

    // High-performance 256-bit hash for chunk indexing
    static std::string ComputeChunkDigest(const uint8_t* data, size_t size);
    static void ComputeChunkDigestRaw(const uint8_t* data, size_t size, uint8_t outDigest[32]);

    // Global chunk deduplicator across files and past backups
    class Deduplicator {
    public:
        Deduplicator();

        // Ingests a file or stream, returning list of chunk UIDs (reusing existing unique chunks)
        std::vector<uint32_t> IngestStream(const uint8_t* data, size_t size, std::vector<ChunkInfo>& outChunkInfos);

        const std::vector<uint8_t>& GetUniqueChunkPool() const { return m_uniquePool; }
        const std::vector<uint32_t>& GetUniqueChunkLengths() const { return m_uniqueLengths; }
        const std::vector<uint64_t>& GetUniqueChunkOffsets() const { return m_uniqueOffsets; }
        size_t GetTotalUniqueChunks() const { return m_uniqueLengths.size(); }
        uint64_t GetTotalUniqueBytes() const { return m_uniquePool.size(); }
        uint64_t GetTotalIngestedBytes() const { return m_totalIngestedBytes; }
        uint64_t GetDeduplicatedBytesSaved() const {
            return (m_totalIngestedBytes > m_uniquePool.size()) ? (m_totalIngestedBytes - m_uniquePool.size()) : 0;
        }

    private:
        std::unordered_map<std::string, uint32_t> m_chunkHashMap;
        std::vector<uint8_t> m_uniquePool;
        std::vector<uint32_t> m_uniqueLengths;
        std::vector<uint64_t> m_uniqueOffsets;
        uint64_t m_totalIngestedBytes = 0;
    };
};

} // namespace PreserveData
