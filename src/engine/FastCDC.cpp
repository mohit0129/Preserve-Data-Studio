#include "FastCDC.hpp"
#include "CryptoHash.hpp"
#include <algorithm>
#include <cstring>

namespace PreserveData {

namespace {

// Deterministic full-entropy 64-bit Gear table (SplitMix64 generated across all 256 byte values)
const uint64_t* GetGearTable() {
    static const struct GearInit {
        uint64_t table[256];
        GearInit() {
            uint64_t z = 0x9E3779B97F4A7C15ULL;
            for (int i = 0; i < 256; ++i) {
                z += 0x9E3779B97F4A7C15ULL;
                uint64_t x = z;
                x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
                x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
                table[i] = x ^ (x >> 31);
            }
        }
    } gear;
    return gear.table;
}

} // namespace

void FastCDC::ComputeChunkDigestRaw(const uint8_t* data, size_t size, uint8_t outDigest[32]) {
    CryptoHash::ComputeSHA256Raw(data, size, outDigest);
}

std::string FastCDC::ComputeChunkDigest(const uint8_t* data, size_t size) {
    return CryptoHash::ComputeSHA256(data, size);
}

void FastCDC::CutBoundaries(
    const uint8_t* data,
    size_t size,
    std::vector<ChunkBoundary>& outBoundaries,
    uint32_t minChunk,
    uint32_t avgChunk,
    uint32_t maxChunk
) {
    outBoundaries.clear();
    if (!data || size == 0) return;

    if (size <= minChunk) {
        outBoundaries.push_back({0, static_cast<uint32_t>(size)});
        return;
    }

    const uint64_t* gear = GetGearTable();
    // Normalized FastCDC masks centered at 64KB average chunking:
    // maskS has 17 set bits in upper mixing range, maskL has 14 set bits.
    constexpr uint64_t maskS = 0x0008d95703530000ULL;
    constexpr uint64_t maskL = 0x0000590303530000ULL;

    size_t cursor = 0;
    while (cursor < size) {
        size_t remaining = size - cursor;
        if (remaining <= minChunk) {
            outBoundaries.push_back({cursor, static_cast<uint32_t>(remaining)});
            break;
        }

        size_t chunkMax = std::min<size_t>(remaining, maxChunk);
        size_t chunkMin = std::min<size_t>(remaining, minChunk);
        size_t chunkAvg = std::min<size_t>(remaining, avgChunk);

        uint64_t fingerprint = 0;
        size_t splitPoint = chunkMax;

        const uint8_t* ptr = data + cursor;
        size_t pos = chunkMin;
        for (; pos < chunkAvg; ++pos) {
            fingerprint = (fingerprint << 1) + gear[ptr[pos]];
            if ((fingerprint & maskS) == 0) {
                splitPoint = pos + 1;
                break;
            }
        }

        if (splitPoint == chunkMax && pos < chunkMax) {
            for (; pos < chunkMax; ++pos) {
                fingerprint = (fingerprint << 1) + gear[ptr[pos]];
                if ((fingerprint & maskL) == 0) {
                    splitPoint = pos + 1;
                    break;
                }
            }
        }

        outBoundaries.push_back({cursor, static_cast<uint32_t>(splitPoint)});
        cursor += splitPoint;
    }
}

std::vector<ChunkInfo> FastCDC::CutChunks(
    const uint8_t* data,
    size_t size,
    uint32_t minChunk,
    uint32_t avgChunk,
    uint32_t maxChunk
) {
    std::vector<ChunkBoundary> bounds;
    CutBoundaries(data, size, bounds, minChunk, avgChunk, maxChunk);

    std::vector<ChunkInfo> chunks;
    chunks.reserve(bounds.size());
    for (size_t i = 0; i < bounds.size(); ++i) {
        ChunkInfo ci;
        ci.offset = bounds[i].offset;
        ci.length = bounds[i].length;
        ci.hash256 = ComputeChunkDigest(data + ci.offset, ci.length);
        ci.chunkUid = static_cast<uint32_t>(i);
        chunks.push_back(std::move(ci));
    }
    return chunks;
}

FastCDC::Deduplicator::Deduplicator() = default;

std::vector<uint32_t> FastCDC::Deduplicator::IngestStream(
    const uint8_t* data,
    size_t size,
    std::vector<ChunkInfo>& outChunkInfos
) {
    std::vector<uint32_t> chunkIndices;
    if (!data || size == 0) return chunkIndices;

    m_totalIngestedBytes += size;
    outChunkInfos = FastCDC::CutChunks(data, size);
    chunkIndices.reserve(outChunkInfos.size());

    for (auto& chunk : outChunkInfos) {
        auto it = m_chunkHashMap.find(chunk.hash256);
        if (it != m_chunkHashMap.end()) {
            uint32_t existingUid = it->second;
            chunk.chunkUid = existingUid;
            chunkIndices.push_back(existingUid);
        } else {
            uint32_t newUid = static_cast<uint32_t>(m_uniqueLengths.size());
            m_chunkHashMap[chunk.hash256] = newUid;
            chunk.chunkUid = newUid;

            uint64_t poolOffset = m_uniquePool.size();
            m_uniqueOffsets.push_back(poolOffset);
            m_uniqueLengths.push_back(chunk.length);

            m_uniquePool.resize(poolOffset + chunk.length);
            memcpy(m_uniquePool.data() + poolOffset, data + chunk.offset, chunk.length);

            chunkIndices.push_back(newUid);
        }
    }

    return chunkIndices;
}

} // namespace PreserveData
