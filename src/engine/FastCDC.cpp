#include "FastCDC.hpp"
#include "CryptoHash.hpp"
#include <algorithm>
#include <cstring>

namespace PreserveData {

// FastCDC 256-entry Gear Hash Matrix
static const uint64_t GEAR_MATRIX[256] = {
    0x0000010000000000ULL, 0x0000020000000000ULL, 0x0000040000000000ULL, 0x0000080000000000ULL,
    0x0000100000000000ULL, 0x0000200000000000ULL, 0x0000400000000000ULL, 0x0000800000000000ULL,
    0x0001000000000000ULL, 0x0002000000000000ULL, 0x0004000000000000ULL, 0x0008000000000000ULL,
    0x0010000000000000ULL, 0x0020000000000000ULL, 0x0040000000000000ULL, 0x0080000000000000ULL,
    0x0100000000000000ULL, 0x0200000000000000ULL, 0x0400000000000000ULL, 0x0800000000000000ULL,
    0x1000000000000000ULL, 0x2000000000000000ULL, 0x4000000000000000ULL, 0x8000000000000000ULL,
    0x0000000100000000ULL, 0x0000000200000000ULL, 0x0000000400000000ULL, 0x0000000800000000ULL,
    0x0000001000000000ULL, 0x0000002000000000ULL, 0x0000004000000000ULL, 0x0000008000000000ULL,
    0x0000000001000000ULL, 0x0000000002000000ULL, 0x0000000004000000ULL, 0x0000000008000000ULL,
    0x0000000010000000ULL, 0x0000000020000000ULL, 0x0000000040000000ULL, 0x0000000080000000ULL,
    0x0000000000010000ULL, 0x0000000000020000ULL, 0x0000000000040000ULL, 0x0000000000080000ULL,
    0x0000000000100000ULL, 0x0000000000200000ULL, 0x0000000000400000ULL, 0x0000000000800000ULL,
    0x0000000000000100ULL, 0x0000000000000200ULL, 0x0000000000000400ULL, 0x0000000000000800ULL,
    0x0000000000001000ULL, 0x0000000000002000ULL, 0x0000000000004000ULL, 0x0000000000008000ULL,
    0x0000000000000001ULL, 0x0000000000000002ULL, 0x0000000000000004ULL, 0x0000000000000008ULL,
    0x0000000000000010ULL, 0x0000000000000020ULL, 0x0000000000000040ULL, 0x0000000000000080ULL,
    0x2c26b38c4c7987beULL, 0x1f173f4bb2f54a86ULL, 0xd4756858e72750e3ULL, 0x6e24cb11cf856b3eULL,
    0xa5033c41ef58c734ULL, 0xb80ae14b9cb7b095ULL, 0x67137f766cb28d97ULL, 0xa7faae256c7d1e8eULL,
    0xc1dfa0cc6e3df6a1ULL, 0x82f9d854898b9e6fULL, 0x367f815206587c6aULL, 0xb1b64a27ffb43b67ULL,
    0x37c8340d04c4b693ULL, 0x37c44e99f0bb50d6ULL, 0x1f66d400788ab084ULL, 0xa5a5078ce0b09346ULL,
    0x9609c25ef6d5a1b3ULL, 0x7e704e6c38ecdd54ULL, 0x487920ab73656910ULL, 0x2e8f192b0c3f0b2fULL,
    0x7b653457a4e6b72aULL, 0x3c27e05417859cb1ULL, 0x3275a2f5f19614a9ULL, 0x4f7076a5c1a1820bULL,
    0x7f4e9a056a9080c3ULL, 0x1034f593b48074d2ULL, 0x1174982635908204ULL, 0x7687864319808209ULL,
    0x3847596205847291ULL, 0x2859283749586738ULL, 0x4859672049586738ULL, 0x5849382749586738ULL,
    0x1928374650192837ULL, 0x4859602938475610ULL, 0x5968473920194857ULL, 0x2039485710293847ULL,
    0x4958672019485760ULL, 0x1029384756102938ULL, 0x3948576102938475ULL, 0x5069784736251423ULL,
    0x1122334455667788ULL, 0x8877665544332211ULL, 0x99aabbccddeeff00ULL, 0x00ffeeddccbbaa99ULL,
    0x13579bdf2468ace0ULL, 0x0eca8642fdb97531ULL, 0xa1b2c3d4e5f60718ULL, 0x1807f6e5d4c3b2a1ULL,
    0xdeadbeefcafebabeULL, 0xfeedfacafedeadbeULL, 0x0123456789abcdefULL, 0xfedcba9876543210ULL,
    0x55aa55aa55aa55aaULL, 0xaa55aa55aa55aa55ULL, 0x33cc33cc33cc33ccULL, 0xcc33cc33cc33cc33ULL,
    0x0f0f0f0f0f0f0f0fULL, 0xf0f0f0f0f0f0f0f0ULL, 0x00ff00ff00ff00ffULL, 0xff00ff00ff00ff00ULL,
    0x0000ffff0000ffffULL, 0xffff0000ffff0000ULL, 0x00000000ffffffffULL, 0xffffffff00000000ULL,
    0x1a2b3c4d5e6f7081ULL, 0x8273645546372819ULL, 0x918273645a4b3c2dULL, 0xd2c3b4a564738291ULL,
    0x0403020108070605ULL, 0x0506070801020304ULL, 0x0c0b0a0904030201ULL, 0x01020304090a0b0cULL,
    0x1413121118171615ULL, 0x1516171811121314ULL, 0x1c1b1a1914131211ULL, 0x11121314191a1b1cULL,
    0x2423222128272625ULL, 0x2526272821222324ULL, 0x2c2b2a2924232221ULL, 0x21222324292a2b2cULL,
    0x3433323138373635ULL, 0x3536373831323334ULL, 0x3c3b3a3934333231ULL, 0x31323334393a3b3cULL,
    0x4443424148474645ULL, 0x4546474841424344ULL, 0x4c4b4a4944434241ULL, 0x41424344494a4b4cULL,
    0x5453525158575655ULL, 0x5556575851525354ULL, 0x5c5b5a5954535251ULL, 0x51525354595a5b5cULL,
    0x6463626168676665ULL, 0x6566676861626364ULL, 0x6c6b6a6964636261ULL, 0x61626364696a6b6cULL,
    0x7473727178777675ULL, 0x7576777871727374ULL, 0x7c7b7a7974737271ULL, 0x71727374797a7b7cULL,
    0x8483828188878685ULL, 0x8586878881828384ULL, 0x8c8b8a8984838281ULL, 0x81828384898a8b8cULL,
    0x9493929198979695ULL, 0x9596979891929394ULL, 0x9c9b9a9994939291ULL, 0x91929394999a9b9cULL,
    0xa4a3a2a1a8a7a6a5ULL, 0xa5a6a7a8a1a2a3a4ULL, 0xaca5aa99a4a3a2a1ULL, 0xa1a2a3a4a9aaabaULL,
    0xb4b3b2b1b8b7b6b5ULL, 0xb5b6b7b8b1b2b3b4ULL, 0xbcbbbba9b4b3b2b1ULL, 0xb1b2b3b4b9babbbcULL,
    0xc4c3c2c1c8c7c6c5ULL, 0xc5c6c7c8c1c2c3c4ULL, 0xcccbcac9c4c3c2c1ULL, 0xc1c2c3c4c9cacbccULL,
    0xd4d3d2d1d8d7d6d5ULL, 0xd5d6d7d8d1d2d3d4ULL, 0xdcdbdad9d4d3d2d1ULL, 0xd1d2d3d4d9dadbdcULL,
    0xe4e3e2e1e8e7e6e5ULL, 0xe5e6e7e8e1e2e3e4ULL, 0xecebeae9e4e3e2e1ULL, 0xe1e2e3e4e9eaebecULL,
    0xf4f3f2f1f8f7f6f5ULL, 0xf5f6f7f8f1f2f3f4ULL, 0xfcfbfa49f4f3f2f1ULL, 0xf1f2f3f4f9fafbfcULL,
    0x0a1b2c3d4e5f6071ULL, 0x71605f4e3d2c1b0aULL, 0x89abcdef01234567ULL, 0x67452301efcdab89ULL
};

std::string FastCDC::ComputeChunkDigest(const uint8_t* data, size_t size) {
    return CryptoHash::ComputeSHA256(data, size);
}

std::vector<ChunkInfo> FastCDC::CutChunks(
    const uint8_t* data,
    size_t size,
    uint32_t minChunk,
    uint32_t avgChunk,
    uint32_t maxChunk
) {
    std::vector<ChunkInfo> chunks;
    if (!data || size == 0) return chunks;

    if (size <= minChunk) {
        ChunkInfo ci;
        ci.offset = 0;
        ci.length = (uint32_t)size;
        ci.hash256 = ComputeChunkDigest(data, size);
        ci.chunkUid = 0;
        chunks.push_back(ci);
        return chunks;
    }

    // FastCDC Normalized Mask Calculation
    // MaskS for [minChunk, avgChunk) and MaskL for [avgChunk, maxChunk)
    uint64_t maskS = 0x0000d90303530000ULL; // ~64KB avg
    uint64_t maskL = 0x0000d90003530000ULL; // ~64KB avg adjusted

    size_t cursor = 0;
    while (cursor < size) {
        size_t remaining = size - cursor;
        if (remaining <= minChunk) {
            ChunkInfo ci;
            ci.offset = cursor;
            ci.length = (uint32_t)remaining;
            ci.hash256 = ComputeChunkDigest(data + cursor, remaining);
            ci.chunkUid = (uint32_t)chunks.size();
            chunks.push_back(ci);
            break;
        }

        size_t chunkMax = std::min<size_t>(remaining, maxChunk);
        size_t chunkMin = std::min<size_t>(remaining, minChunk);
        size_t chunkAvg = std::min<size_t>(remaining, avgChunk);

        uint64_t fingerprint = 0;
        size_t splitPoint = chunkMax;

        // Phase 1: Small mask [chunkMin, chunkAvg)
        size_t pos = chunkMin;
        for (; pos < chunkAvg; ++pos) {
            fingerprint = (fingerprint << 1) + GEAR_MATRIX[data[cursor + pos]];
            if ((fingerprint & maskS) == 0) {
                splitPoint = pos + 1;
                break;
            }
        }

        // Phase 2: Large mask [chunkAvg, chunkMax) if no split found
        if (splitPoint == chunkMax) {
            for (; pos < chunkMax; ++pos) {
                fingerprint = (fingerprint << 1) + GEAR_MATRIX[data[cursor + pos]];
                if ((fingerprint & maskL) == 0) {
                    splitPoint = pos + 1;
                    break;
                }
            }
        }

        ChunkInfo ci;
        ci.offset = cursor;
        ci.length = (uint32_t)splitPoint;
        ci.hash256 = ComputeChunkDigest(data + cursor, splitPoint);
        ci.chunkUid = (uint32_t)chunks.size();
        chunks.push_back(ci);

        cursor += splitPoint;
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

    for (auto& chunk : outChunkInfos) {
        auto it = m_chunkHashMap.find(chunk.hash256);
        if (it != m_chunkHashMap.end()) {
            // Re-use existing chunk UID
            uint32_t existingUid = it->second;
            chunk.chunkUid = existingUid;
            chunkIndices.push_back(existingUid);
        } else {
            // Allocate new unique chunk in the pool
            uint32_t newUid = (uint32_t)m_uniqueLengths.size();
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
