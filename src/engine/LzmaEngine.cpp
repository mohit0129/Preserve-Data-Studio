#include "LzmaEngine.hpp"
#include "FormatFilter.hpp"
#include "Compressor.hpp"
#include <algorithm>
#include <cstring>

namespace PreserveData {

// LZMA Range Coder Constants
static const uint32_t RC_TOP_VALUE = 1 << 24;
static const uint32_t RC_BIT_MODEL_TOTAL_BITS = 11;
static const uint32_t RC_BIT_MODEL_TOTAL = 1 << RC_BIT_MODEL_TOTAL_BITS; // 2048
static const uint32_t RC_MOVE_BITS = 5;

// Memory-based Range Encoder
class CMemoryRangeEncoder {
public:
    std::vector<uint8_t>& out;
    uint64_t low = 0;
    uint32_t range = 0xFFFFFFFF;
    uint8_t cache = 0;
    uint32_t cacheSize = 1;

    CMemoryRangeEncoder(std::vector<uint8_t>& dst) : out(dst) {}

    inline void EncodeBit(uint16_t& prob, uint32_t bit) {
        uint32_t bound = (range >> RC_BIT_MODEL_TOTAL_BITS) * prob;
        if (bit == 0) {
            range = bound;
            prob += (RC_BIT_MODEL_TOTAL - prob) >> RC_MOVE_BITS;
        } else {
            low += bound;
            range -= bound;
            prob -= prob >> RC_MOVE_BITS;
        }
        while (range < RC_TOP_VALUE) {
            range <<= 8;
            ShiftLow();
        }
    }

    inline void EncodeDirectBits(uint32_t value, int numBits) {
        for (int i = numBits - 1; i >= 0; i--) {
            range >>= 1;
            if ((value >> i) & 1) {
                low += range;
            }
            while (range < RC_TOP_VALUE) {
                range <<= 8;
                ShiftLow();
            }
        }
    }

    inline void ShiftLow() {
        if ((uint32_t)low < 0xFF000000 || (uint32_t)(low >> 32) != 0) {
            uint8_t temp = cache;
            do {
                out.push_back((uint8_t)(temp + (uint8_t)(low >> 32)));
                temp = 0xFF;
            } while (--cacheSize != 0);
            cache = (uint8_t)((uint32_t)low >> 24);
        }
        cacheSize++;
        low = (uint32_t)low << 8;
    }

    void Flush() {
        for (int i = 0; i < 5; i++) {
            ShiftLow();
        }
    }
};

// Memory-based Range Decoder
class CMemoryRangeDecoder {
public:
    const uint8_t* in;
    size_t inLen;
    size_t inPos = 0;
    uint32_t code = 0;
    uint32_t range = 0xFFFFFFFF;

    CMemoryRangeDecoder(const uint8_t* src, size_t len) : in(src), inLen(len) {
        for (int i = 0; i < 5; i++) {
            code = (code << 8) | (inPos < inLen ? in[inPos++] : 0);
        }
    }

    inline uint32_t DecodeBit(uint16_t& prob) {
        uint32_t bound = (range >> RC_BIT_MODEL_TOTAL_BITS) * prob;
        uint32_t bit;
        if (code < bound) {
            range = bound;
            prob += (RC_BIT_MODEL_TOTAL - prob) >> RC_MOVE_BITS;
            bit = 0;
        } else {
            range -= bound;
            code -= bound;
            prob -= prob >> RC_MOVE_BITS;
            bit = 1;
        }
        while (range < RC_TOP_VALUE) {
            code = (code << 8) | (inPos < inLen ? in[inPos++] : 0);
            range <<= 8;
        }
        return bit;
    }

    inline uint32_t DecodeDirectBits(int numBits) {
        uint32_t value = 0;
        for (int i = 0; i < numBits; i++) {
            range >>= 1;
            code -= range;
            uint32_t bit = 1 - (code >> 31);
            if (bit == 0) {
                code += range;
            }
            value = (value << 1) | bit;
            while (range < RC_TOP_VALUE) {
                code = (code << 8) | (inPos < inLen ? in[inPos++] : 0);
                range <<= 8;
            }
        }
        return value;
    }
};

bool LzmaEngine::Compress(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst, size_t dictSize, std::function<void(size_t inBytesDone, size_t totalInBytes)> onProgress) {
    dst.clear();
    if (!src || srcLen == 0) return true;

    // Header: LZMA2 Magic 'L', 'Z', 'M', '2' + Uncompressed Length (8 bytes)
    dst.reserve(std::min<size_t>(srcLen / 2 + 64, srcLen + 64));
    dst.push_back('L'); dst.push_back('Z'); dst.push_back('M'); dst.push_back('2');
    uint64_t len64 = (uint64_t)srcLen;
    dst.insert(dst.end(), (const uint8_t*)&len64, (const uint8_t*)&len64 + 8);

    CMemoryRangeEncoder rc(dst);

    // Probability Models
    uint16_t isMatchProb[12][16];
    uint16_t isRepProb[12];
    uint16_t litProbs[256][256];
    uint16_t lenChoiceProbs[2];
    uint16_t lenLowProbs[16];
    uint16_t lenMidProbs[16];
    uint16_t lenHighProbs[256];

    for (int i = 0; i < 12; i++) {
        isRepProb[i] = 1024;
        for (int j = 0; j < 16; j++) isMatchProb[i][j] = 1024;
    }
    for (int i = 0; i < 256; i++) {
        for (int j = 0; j < 256; j++) litProbs[i][j] = 1024;
        lenHighProbs[i] = 1024;
    }
    lenChoiceProbs[0] = lenChoiceProbs[1] = 1024;
    for (int i = 0; i < 16; i++) {
        lenLowProbs[i] = 1024;
        lenMidProbs[i] = 1024;
    }

    // High-Throughput 18-bit Hash Table (256K buckets with 2 direct match positions)
    const uint32_t HASH_SHIFT = 14;
    const uint32_t HASH_SIZE = 1 << 18;
    std::vector<uint32_t> head0(HASH_SIZE, 0xFFFFFFFF);
    std::vector<uint32_t> head1(HASH_SIZE, 0xFFFFFFFF);

    auto hash4 = [](const uint8_t* p) -> uint32_t {
        uint32_t val = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
        return (val * 0x1e35a7bd) >> HASH_SHIFT;
    };

    uint32_t state = 0;
    size_t cursor = 0;
    size_t lastReportCursor = 0;

    while (cursor < srcLen) {
        if (onProgress && (cursor - lastReportCursor >= 65536 || cursor + 4 >= srcLen)) {
            onProgress(cursor, srcLen);
            lastReportCursor = cursor;
        }

        uint32_t posState = (uint32_t)(cursor & 0x03);

        size_t bestMatchLen = 0;
        size_t bestMatchDist = 0;

        if (cursor + 4 <= srcLen) {
            uint32_t h = hash4(src + cursor);
            uint32_t cand0 = head0[h];
            uint32_t cand1 = head1[h];

            head1[h] = cand0;
            head0[h] = (uint32_t)cursor;

            size_t maxLen = std::min<size_t>(srcLen - cursor, 273);

            // Test Candidate 0
            if (cand0 != 0xFFFFFFFF && cursor > cand0) {
                size_t dist = cursor - cand0;
                if (dist <= dictSize && src[cand0] == src[cursor] && src[cand0 + 1] == src[cursor + 1]) {
                    size_t l = 2;
                    while (l < maxLen && src[cand0 + l] == src[cursor + l]) l++;
                    if (l >= 3) {
                        bestMatchLen = l;
                        bestMatchDist = dist;
                    }
                }
            }

            // Test Candidate 1 if candidate 0 wasn't a long match
            if (bestMatchLen < 32 && cand1 != 0xFFFFFFFF && cursor > cand1) {
                size_t dist = cursor - cand1;
                if (dist <= dictSize && src[cand1] == src[cursor] && src[cand1 + 1] == src[cursor + 1]) {
                    size_t l = 2;
                    while (l < maxLen && src[cand1 + l] == src[cursor + l]) l++;
                    if (l > bestMatchLen) {
                        bestMatchLen = l;
                        bestMatchDist = dist;
                    }
                }
            }
        }

        if (bestMatchLen >= 3) {
            // Encode MATCH
            rc.EncodeBit(isMatchProb[state][posState], 1);
            rc.EncodeBit(isRepProb[state], 0);

            // Encode Length (Len - 2)
            uint32_t lenCode = (uint32_t)(bestMatchLen - 2);
            if (lenCode < 8) {
                rc.EncodeBit(lenChoiceProbs[0], 0);
                rc.EncodeBit(lenLowProbs[lenCode], 0);
                rc.EncodeDirectBits(lenCode, 3);
            } else if (lenCode < 16) {
                rc.EncodeBit(lenChoiceProbs[0], 1);
                rc.EncodeBit(lenChoiceProbs[1], 0);
                rc.EncodeDirectBits(lenCode - 8, 3);
            } else {
                rc.EncodeBit(lenChoiceProbs[0], 1);
                rc.EncodeBit(lenChoiceProbs[1], 1);
                rc.EncodeDirectBits(std::min<uint32_t>(lenCode - 16, 255), 8);
            }

            // Encode Distance
            uint32_t dist = (uint32_t)bestMatchDist - 1;
            rc.EncodeDirectBits(dist, 24);

            state = (state < 7) ? 7 : 10;
            cursor += bestMatchLen;
        } else {
            // Encode LITERAL
            rc.EncodeBit(isMatchProb[state][posState], 0);
            uint8_t lit = src[cursor];
            uint8_t prevByte = (cursor > 0) ? src[cursor - 1] : 0;

            uint32_t symbol = 1;
            for (int bit = 7; bit >= 0; bit--) {
                uint32_t b = (lit >> bit) & 1;
                rc.EncodeBit(litProbs[prevByte][symbol], b);
                symbol = (symbol << 1) | b;
            }

            state = (state < 4) ? 0 : (state < 10) ? state - 3 : state - 6;
            cursor++;
        }
    }

    if (onProgress) {
        onProgress(srcLen, srcLen);
    }

    rc.Flush();
    return true;
}

bool LzmaEngine::Decompress(const uint8_t* src, size_t srcLen, size_t expectedUncompressedSize, std::vector<uint8_t>& dst) {
    dst.clear();
    if (!src || srcLen < 12) return (expectedUncompressedSize == 0);

    if (src[0] != 'L' || src[1] != 'Z' || src[2] != 'M' || src[3] != '2') {
        return false;
    }

    uint64_t expectedLen = *(const uint64_t*)(src + 4);
    if (expectedUncompressedSize != 0 && (size_t)expectedLen != expectedUncompressedSize) {
        return false;
    }

    dst.reserve((size_t)expectedLen);
    CMemoryRangeDecoder rc(src + 12, srcLen - 12);

    // Probability Models
    uint16_t isMatchProb[12][16];
    uint16_t isRepProb[12];
    uint16_t litProbs[256][256];
    uint16_t lenChoiceProbs[2];
    uint16_t lenLowProbs[16];
    uint16_t lenMidProbs[16];

    for (int i = 0; i < 12; i++) {
        isRepProb[i] = 1024;
        for (int j = 0; j < 16; j++) isMatchProb[i][j] = 1024;
    }
    for (int i = 0; i < 256; i++) {
        for (int j = 0; j < 256; j++) litProbs[i][j] = 1024;
    }
    lenChoiceProbs[0] = lenChoiceProbs[1] = 1024;
    for (int i = 0; i < 16; i++) {
        lenLowProbs[i] = 1024;
        lenMidProbs[i] = 1024;
    }

    uint32_t state = 0;
    while (dst.size() < (size_t)expectedLen) {
        uint32_t posState = (uint32_t)(dst.size() & 0x03);

        if (rc.DecodeBit(isMatchProb[state][posState]) == 0) {
            // LITERAL
            uint8_t prevByte = dst.empty() ? 0 : dst.back();
            uint32_t symbol = 1;
            while (symbol < 0x100) {
                symbol = (symbol << 1) | rc.DecodeBit(litProbs[prevByte][symbol]);
            }
            dst.push_back((uint8_t)symbol);
            state = (state < 4) ? 0 : (state < 10) ? state - 3 : state - 6;
        } else {
            // MATCH
            rc.DecodeBit(isRepProb[state]);

            uint32_t lenCode = 0;
            if (rc.DecodeBit(lenChoiceProbs[0]) == 0) {
                lenCode = rc.DecodeDirectBits(3);
            } else if (rc.DecodeBit(lenChoiceProbs[1]) == 0) {
                lenCode = 8 + rc.DecodeDirectBits(3);
            } else {
                lenCode = 16 + rc.DecodeDirectBits(8);
            }

            size_t matchLen = lenCode + 2;
            uint32_t dist = rc.DecodeDirectBits(24) + 1;

            if (dist > dst.size()) return false;
            size_t srcPos = dst.size() - dist;
            for (size_t l = 0; l < matchLen && dst.size() < (size_t)expectedLen; l++) {
                dst.push_back(dst[srcPos + l]);
            }
            state = (state < 7) ? 7 : 10;
        }
    }

    return (dst.size() == (size_t)expectedLen);
}

bool LzmaEngine::CompressExtremeSolid(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst, bool applyPreFilter, std::function<void(size_t inBytesDone, size_t totalInBytes)> onProgress) {
    dst.clear();
    if (!src || srcLen == 0) return true;

    std::vector<uint8_t> payload;
    if (applyPreFilter) {
        std::vector<uint8_t> filtered;
        FormatFilter::ApplyDeltaPreFilter(src, srcLen, filtered);
        Compress(filtered.data(), filtered.size(), payload, DEFAULT_DICT_SIZE, onProgress);

        dst.resize(payload.size() + 1);
        dst[0] = 0x01; // Tag: Delta Filtered LZMA2
        memcpy(dst.data() + 1, payload.data(), payload.size());
    } else {
        Compress(src, srcLen, payload, DEFAULT_DICT_SIZE, onProgress);

        dst.resize(payload.size() + 1);
        dst[0] = 0x00; // Tag: Raw LZMA2
        memcpy(dst.data() + 1, payload.data(), payload.size());
    }

    return true;
}

bool LzmaEngine::DecompressExtremeSolid(const uint8_t* src, size_t srcLen, size_t expectedSize, std::vector<uint8_t>& dst) {
    if (!src || srcLen < 1) return (expectedSize == 0);

    uint8_t tag = src[0];
    const uint8_t* payload = src + 1;
    size_t payloadLen = srcLen - 1;

    std::vector<uint8_t> uncompressed;
    if (!Decompress(payload, payloadLen, expectedSize, uncompressed)) {
        return false;
    }

    if (tag == 0x01) {
        FormatFilter::RevertDeltaPreFilter(uncompressed.data(), uncompressed.size(), dst);
    } else {
        dst = std::move(uncompressed);
    }

    return (dst.size() == expectedSize);
}

} // namespace PreserveData
