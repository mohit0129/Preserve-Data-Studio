#include "LzmaEngine.hpp"
#include "FormatFilter.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstring>
#include <memory>
#include <thread>

namespace PreserveData {

namespace {

static constexpr uint32_t RC_TOP_VALUE = 1u << 24;
static constexpr uint32_t RC_BIT_MODEL_TOTAL_BITS = 11;
static constexpr uint32_t RC_BIT_MODEL_TOTAL = 1u << RC_BIT_MODEL_TOTAL_BITS; // 2048
static constexpr uint32_t RC_MOVE_BITS = 5;

class RangeEncoderV5 {
public:
    std::vector<uint8_t>& out;
    uint64_t low = 0;
    uint32_t range = 0xFFFFFFFFu;
    uint8_t cache = 0;
    uint64_t cacheSize = 1;

    explicit RangeEncoderV5(std::vector<uint8_t>& dst) : out(dst) {}

    inline void ShiftLow() {
        uint32_t lowHi = static_cast<uint32_t>(low >> 32);
        if (lowHi != 0 || static_cast<uint32_t>(low) < 0xFF000000u) {
            uint8_t temp = cache;
            do {
                out.push_back(static_cast<uint8_t>(temp + lowHi));
                temp = 0xFF;
            } while (--cacheSize != 0);
            cache = static_cast<uint8_t>(static_cast<uint32_t>(low) >> 24);
        }
        cacheSize++;
        low = static_cast<uint32_t>(low) << 8;
    }

    inline void EncodeBit(uint16_t& prob, uint32_t bit) {
        uint32_t p = prob;
        uint32_t newBound = (range >> RC_BIT_MODEL_TOTAL_BITS) * p;
        if (bit == 0) {
            range = newBound;
            prob = static_cast<uint16_t>(p + ((RC_BIT_MODEL_TOTAL - p) >> RC_MOVE_BITS));
        } else {
            low += newBound;
            range -= newBound;
            prob = static_cast<uint16_t>(p - (p >> RC_MOVE_BITS));
        }
        if (range < RC_TOP_VALUE) {
            range <<= 8;
            ShiftLow();
        }
    }

    inline void EncodeDirectBits(uint32_t v, int numTotalBits) {
        for (int i = numTotalBits - 1; i >= 0; --i) {
            range >>= 1;
            if ((v >> i) & 1u) low += range;
            if (range < RC_TOP_VALUE) {
                range <<= 8;
                ShiftLow();
            }
        }
    }

    inline void EncodeTree(uint16_t* probs, int numBits, uint32_t symbol) {
        uint32_t m = 1;
        for (int bitIndex = numBits - 1; bitIndex >= 0; --bitIndex) {
            uint32_t bit = (symbol >> bitIndex) & 1u;
            EncodeBit(probs[m], bit);
            m = (m << 1) | bit;
        }
    }

    inline void EncodeReverseTree(uint16_t* probs, int numBits, uint32_t symbol) {
        uint32_t m = 1;
        for (int i = 0; i < numBits; ++i) {
            uint32_t bit = symbol & 1u;
            EncodeBit(probs[m], bit);
            m = (m << 1) | bit;
            symbol >>= 1;
        }
    }

    void Flush() {
        for (int i = 0; i < 5; ++i) ShiftLow();
    }
};

class RangeDecoderV5 {
public:
    const uint8_t* in;
    size_t inLen;
    size_t pos = 0;
    uint32_t range = 0xFFFFFFFFu;
    uint32_t code = 0;

    RangeDecoderV5(const uint8_t* src, size_t len) : in(src), inLen(len) {
        for (int i = 0; i < 5; ++i) {
            code = (code << 8) | (pos < inLen ? in[pos++] : 0);
        }
    }

    inline uint32_t DecodeBit(uint16_t& prob) {
        uint32_t p = prob;
        uint32_t bound = (range >> RC_BIT_MODEL_TOTAL_BITS) * p;
        uint32_t bit;
        if (code < bound) {
            range = bound;
            prob = static_cast<uint16_t>(p + ((RC_BIT_MODEL_TOTAL - p) >> RC_MOVE_BITS));
            bit = 0;
        } else {
            range -= bound;
            code -= bound;
            prob = static_cast<uint16_t>(p - (p >> RC_MOVE_BITS));
            bit = 1;
        }
        if (range < RC_TOP_VALUE) {
            code = (code << 8) | (pos < inLen ? in[pos++] : 0);
            range <<= 8;
        }
        return bit;
    }

    inline uint32_t DecodeDirectBits(int numTotalBits) {
        uint32_t result = 0;
        for (int i = numTotalBits; i > 0; --i) {
            range >>= 1;
            code -= range;
            uint32_t t = 0u - (code >> 31);
            code += range & t;
            result = (result << 1) | (t + 1u);
            if (range < RC_TOP_VALUE) {
                code = (code << 8) | (pos < inLen ? in[pos++] : 0);
                range <<= 8;
            }
        }
        return result;
    }

    inline uint32_t DecodeTree(uint16_t* probs, int numBits) {
        uint32_t m = 1;
        for (int i = 0; i < numBits; ++i) {
            m = (m << 1) | DecodeBit(probs[m]);
        }
        return m - (1u << numBits);
    }

    inline uint32_t DecodeReverseTree(uint16_t* probs, int numBits) {
        uint32_t m = 1;
        uint32_t sym = 0;
        for (int i = 0; i < numBits; ++i) {
            uint32_t bit = DecodeBit(probs[m]);
            m = (m << 1) | bit;
            sym |= (bit << i);
        }
        return sym;
    }
};

static constexpr uint32_t kNumStates = 12;
static constexpr uint32_t kNumPosBitsMax = 4;
static constexpr uint32_t kNumPosStatesMax = 1u << kNumPosBitsMax;
static constexpr uint32_t kLenNumLowBits = 3;
static constexpr uint32_t kLenNumLowSymbols = 1u << kLenNumLowBits;
static constexpr uint32_t kLenNumMidBits = 3;
static constexpr uint32_t kLenNumMidSymbols = 1u << kLenNumMidBits;
static constexpr uint32_t kLenNumHighBits = 8;
static constexpr uint32_t kLenNumHighSymbols = 1u << kLenNumHighBits;
static constexpr uint32_t kMatchMinLen = 3;
static constexpr uint32_t kMatchMaxLen = kMatchMinLen + kLenNumLowSymbols + kLenNumMidSymbols + kLenNumHighSymbols - 1; // 274
static constexpr uint32_t kNumLenToPosStates = 4;
static constexpr uint32_t kNumPosSlotBits = 6;
static constexpr uint32_t kStartPosModelIndex = 4;
static constexpr uint32_t kEndPosModelIndex = 14;
static constexpr uint32_t kNumAlignBits = 4;
static constexpr uint32_t kAlignTableSize = 1u << kNumAlignBits;

static inline uint32_t GetLenToPosState(uint32_t len) {
    len -= kMatchMinLen;
    return (len < kNumLenToPosStates) ? len : (kNumLenToPosStates - 1);
}

static inline uint32_t GetPosSlot(uint32_t pos) {
    if (pos < 4) return pos;
    unsigned long msb = 31u - static_cast<unsigned long>(std::countl_zero(pos));
    return (msb << 1) + ((pos >> (msb - 1)) & 1u);
}

struct LzmaModelsV5 {
    uint16_t isMatch[kNumStates][kNumPosStatesMax];
    uint16_t isRep[kNumStates];
    uint16_t isRepG0[kNumStates];
    uint16_t isRepG1[kNumStates];
    uint16_t isRepG2[kNumStates];
    uint16_t isRep0Long[kNumStates][kNumPosStatesMax];
    uint16_t posSlot[kNumLenToPosStates][1u << kNumPosSlotBits];
    uint16_t posEncoders[115];
    uint16_t posAlign[kAlignTableSize];
    uint16_t litProbs[256][768];

    struct LenCoder {
        uint16_t choice = 1024;
        uint16_t choice2 = 1024;
        uint16_t low[kNumPosStatesMax][kLenNumLowSymbols];
        uint16_t mid[kNumPosStatesMax][kLenNumMidSymbols];
        uint16_t high[kLenNumHighSymbols];

        void Init() {
            choice = choice2 = 1024;
            for (auto& r : low) for (auto& v : r) v = 1024;
            for (auto& r : mid) for (auto& v : r) v = 1024;
            for (auto& v : high) v = 1024;
        }

        inline void Encode(RangeEncoderV5& rc, uint32_t len, uint32_t posState) {
            len -= kMatchMinLen;
            if (len < kLenNumLowSymbols) {
                rc.EncodeBit(choice, 0);
                rc.EncodeTree(low[posState], kLenNumLowBits, len);
            } else {
                rc.EncodeBit(choice, 1);
                len -= kLenNumLowSymbols;
                if (len < kLenNumMidSymbols) {
                    rc.EncodeBit(choice2, 0);
                    rc.EncodeTree(mid[posState], kLenNumMidBits, len);
                } else {
                    rc.EncodeBit(choice2, 1);
                    rc.EncodeTree(high, kLenNumHighBits, len - kLenNumMidSymbols);
                }
            }
        }

        inline uint32_t Decode(RangeDecoderV5& rc, uint32_t posState) {
            if (rc.DecodeBit(choice) == 0) {
                return kMatchMinLen + rc.DecodeTree(low[posState], kLenNumLowBits);
            }
            if (rc.DecodeBit(choice2) == 0) {
                return kMatchMinLen + kLenNumLowSymbols + rc.DecodeTree(mid[posState], kLenNumMidBits);
            }
            return kMatchMinLen + kLenNumLowSymbols + kLenNumMidSymbols + rc.DecodeTree(high, kLenNumHighBits);
        }
    } lenEnc, repLenEnc;

    void Init() {
        for (auto& r : isMatch) for (auto& v : r) v = 1024;
        for (auto& v : isRep) v = 1024;
        for (auto& v : isRepG0) v = 1024;
        for (auto& v : isRepG1) v = 1024;
        for (auto& v : isRepG2) v = 1024;
        for (auto& r : isRep0Long) for (auto& v : r) v = 1024;
        for (auto& r : posSlot) for (auto& v : r) v = 1024;
        for (auto& v : posEncoders) v = 1024;
        for (auto& v : posAlign) v = 1024;
        for (auto& r : litProbs) for (auto& v : r) v = 1024;
        lenEnc.Init();
        repLenEnc.Init();
    }
};

static inline size_t MatchLenFast(const uint8_t* a, const uint8_t* b, size_t maxLen) {
    size_t l = 0;
    while (l + 8 <= maxLen) {
        uint64_t va, vb;
        memcpy(&va, a + l, 8);
        memcpy(&vb, b + l, 8);
        uint64_t diff = va ^ vb;
        if (diff != 0) {
            return l + (static_cast<size_t>(std::countr_zero(diff)) >> 3);
        }
        l += 8;
    }
    while (l < maxLen && a[l] == b[l]) l++;
    return l;
}

// Legacy PDSIMG04 "LZM2" stream decoder (kept for 100% backward compatibility)
bool DecompressLegacyLZM2(const uint8_t* src, size_t srcLen, size_t expectedUncompressedSize, std::vector<uint8_t>& dst) {
    dst.clear();
    if (!src || srcLen < 12) return (expectedUncompressedSize == 0);
    uint64_t expectedLen = 0;
    memcpy(&expectedLen, src + 4, 8);
    if (expectedUncompressedSize != 0 && static_cast<size_t>(expectedLen) != expectedUncompressedSize) {
        return false;
    }

    dst.reserve(static_cast<size_t>(expectedLen));
    RangeDecoderV5 rc(src + 12, srcLen - 12);

    uint16_t isMatchProb[12][16];
    uint16_t isRepProb[12];
    auto litProbs = std::make_unique<uint16_t[][256]>(256);
    uint16_t lenChoiceProbs[2];

    for (int i = 0; i < 12; i++) {
        isRepProb[i] = 1024;
        for (int j = 0; j < 16; j++) isMatchProb[i][j] = 1024;
    }
    for (int i = 0; i < 256; i++) {
        for (int j = 0; j < 256; j++) litProbs[i][j] = 1024;
    }
    lenChoiceProbs[0] = lenChoiceProbs[1] = 1024;

    uint32_t state = 0;
    while (dst.size() < static_cast<size_t>(expectedLen)) {
        uint32_t posState = static_cast<uint32_t>(dst.size() & 0x03);
        if (rc.DecodeBit(isMatchProb[state][posState]) == 0) {
            uint8_t prevByte = dst.empty() ? 0 : dst.back();
            uint32_t symbol = 1;
            while (symbol < 0x100) {
                symbol = (symbol << 1) | rc.DecodeBit(litProbs[prevByte][symbol]);
            }
            dst.push_back(static_cast<uint8_t>(symbol));
            state = (state < 4) ? 0 : (state < 10) ? state - 3 : state - 6;
        } else {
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
            for (size_t l = 0; l < matchLen && dst.size() < static_cast<size_t>(expectedLen); l++) {
                dst.push_back(dst[srcPos + l]);
            }
            state = (state < 7) ? 7 : 10;
        }
    }
    return (dst.size() == static_cast<size_t>(expectedLen));
}

} // namespace

bool LzmaEngine::CompressV5(
    const uint8_t* src, size_t srcLen,
    std::vector<uint8_t>& dst,
    LzmaPreset preset,
    size_t dictSize,
    std::function<void(size_t inBytesDone, size_t totalInBytes)> onProgress,
    const std::atomic<bool>* externalPause,
    const std::atomic<bool>* externalCancel
) {
    dst.clear();
    if (!src || srcLen == 0) return true;

    dst.reserve(std::min<size_t>(srcLen / 4 + 1024, srcLen + 64));
    dst.push_back('L'); dst.push_back('Z'); dst.push_back('V'); dst.push_back('5');
    uint64_t len64 = static_cast<uint64_t>(srcLen);
    dst.insert(dst.end(), reinterpret_cast<const uint8_t*>(&len64), reinterpret_cast<const uint8_t*>(&len64) + 8);

    // Reusable thread-local encoder state: eliminates per-block multi-MB heap allocations & cuts cache footprint
    constexpr uint32_t kHashBits = 18; // 256K buckets (1 MiB, fits L3 cache cleanly)
    constexpr uint32_t kHashSize = 1u << kHashBits;
    struct LzmaEncoderScratch {
        std::unique_ptr<LzmaModelsV5> models;
        std::vector<uint32_t> head;
        std::vector<uint32_t> prev;
        LzmaEncoderScratch()
            : models(std::make_unique<LzmaModelsV5>()),
              head(kHashSize, 0xFFFFFFFFu) {}
    };
    thread_local LzmaEncoderScratch scratch;

    LzmaModelsV5* m = scratch.models.get();
    m->Init();
    RangeEncoderV5 rc(dst);

    const int maxProbes = (preset == LzmaPreset::FastMax) ? 6 : 24;
    const bool lazyMatch = (preset == LzmaPreset::UltraExtreme);
    const size_t clampedDict = std::min<size_t>(dictSize, 8ULL * 1024ULL * 1024ULL);
    const size_t dictLimit = std::max<size_t>(4096, clampedDict);
    const size_t winSize = std::min<size_t>(srcLen, dictLimit);

    std::vector<uint32_t>& head = scratch.head;
    std::vector<uint32_t>& prev = scratch.prev;
    std::fill(head.begin(), head.end(), 0xFFFFFFFFu);
    if (prev.size() < winSize) {
        prev.assign(winSize, 0xFFFFFFFFu);
    } else {
        std::fill_n(prev.begin(), winSize, 0xFFFFFFFFu);
    }

    auto hash3 = [](const uint8_t* p) -> uint32_t {
        uint32_t v = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16);
        return (v * 0x1e35a7bdu) >> (32 - kHashBits);
    };

    uint32_t rep[4] = {1, 1, 1, 1};
    uint32_t state = 0;
    size_t cur = 0;
    size_t lastReport = 0;

    auto findBest = [&](size_t pos, size_t& outLen, uint32_t& outDist, bool updateChain) {
        outLen = 0;
        outDist = 0;
        if (pos + kMatchMinLen > srcLen) return;
        size_t maxL = std::min<size_t>(srcLen - pos, kMatchMaxLen);
        uint32_t h = hash3(src + pos);
        uint32_t cand = head[h];
        if (updateChain) {
            prev[pos % winSize] = cand;
            head[h] = static_cast<uint32_t>(pos);
        }
        int probes = maxProbes;
        while (cand != 0xFFFFFFFFu && probes-- > 0) {
            if (pos <= cand || (pos - cand) > dictLimit) break;
            uint32_t dist = static_cast<uint32_t>(pos - cand);
            if (src[cand] == src[pos] && src[cand + 1] == src[pos + 1] && src[cand + 2] == src[pos + 2]) {
                if (outLen < 3 || src[cand + outLen] == src[pos + outLen]) {
                    size_t l = 3 + MatchLenFast(src + cand + 3, src + pos + 3, maxL - 3);
                    if (l > outLen) {
                        outLen = l;
                        outDist = dist;
                        if (l == maxL) break;
                    }
                }
            }
            cand = prev[cand % winSize];
        }
    };

    while (cur < srcLen) {
        if (externalCancel && externalCancel->load(std::memory_order_relaxed)) {
            dst.clear();
            return false;
        }
        if ((cur - lastReport >= 131072 || cur + 4 >= srcLen)) {
            while (externalPause && externalPause->load(std::memory_order_relaxed)) {
                if (externalCancel && externalCancel->load(std::memory_order_relaxed)) {
                    dst.clear();
                    return false;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(40));
            }
            if (onProgress) onProgress(cur, srcLen);
            lastReport = cur;
        }

        uint32_t posState = static_cast<uint32_t>(cur & 3u);
        size_t maxL = std::min<size_t>(srcLen - cur, kMatchMaxLen);

        int bestRepIdx = -1;
        size_t bestRepLen = 0;
        if (maxL >= 2) {
            for (int r = 0; r < 4; ++r) {
                uint32_t d = rep[r];
                if (d <= cur) {
                    const uint8_t* p = src + cur - d;
                    if (p[0] == src[cur] && p[1] == src[cur + 1]) {
                        size_t l = 2 + MatchLenFast(p + 2, src + cur + 2, maxL - 2);
                        if (l >= kMatchMinLen && l > bestRepLen) {
                            bestRepLen = l;
                            bestRepIdx = r;
                        }
                    }
                }
            }
        }

        size_t bestLen = 0;
        uint32_t bestDist = 0;
        if (bestRepLen < 128) {
            findBest(cur, bestLen, bestDist, true);
        }

        if (lazyMatch && bestLen >= kMatchMinLen && bestLen < 64 && bestRepLen < bestLen + 1 && cur + 1 < srcLen) {
            size_t nextLen = 0;
            uint32_t nextDist = 0;
            findBest(cur + 1, nextLen, nextDist, false);
            if (nextLen >= bestLen + 2) {
                bestLen = 0;
            }
        }

        bool emitRep = (bestRepIdx >= 0 && (bestRepLen >= bestLen || (bestRepLen + 1 >= bestLen && bestDist > 128)));

        if (emitRep) {
            rc.EncodeBit(m->isMatch[state][posState], 1);
            rc.EncodeBit(m->isRep[state], 1);
            if (bestRepIdx == 0) {
                rc.EncodeBit(m->isRepG0[state], 0);
                rc.EncodeBit(m->isRep0Long[state][posState], 1);
            } else {
                rc.EncodeBit(m->isRepG0[state], 1);
                if (bestRepIdx == 1) {
                    rc.EncodeBit(m->isRepG1[state], 0);
                } else {
                    rc.EncodeBit(m->isRepG1[state], 1);
                    rc.EncodeBit(m->isRepG2[state], static_cast<uint32_t>(bestRepIdx - 2));
                }
                uint32_t d = rep[bestRepIdx];
                for (int r = bestRepIdx; r > 0; --r) rep[r] = rep[r - 1];
                rep[0] = d;
            }
            m->repLenEnc.Encode(rc, static_cast<uint32_t>(bestRepLen), posState);
            state = (state < 7) ? 8 : 11;
            size_t adv = std::min<size_t>(bestRepLen, 8);
            for (size_t k = 1; k < adv && cur + k + kMatchMinLen <= srcLen; ++k) {
                uint32_t h = hash3(src + cur + k);
                prev[(cur + k) % winSize] = head[h];
                head[h] = static_cast<uint32_t>(cur + k);
            }
            cur += bestRepLen;
        } else if (bestLen >= kMatchMinLen) {
            rc.EncodeBit(m->isMatch[state][posState], 1);
            rc.EncodeBit(m->isRep[state], 0);
            m->lenEnc.Encode(rc, static_cast<uint32_t>(bestLen), posState);

            uint32_t dist = bestDist - 1;
            uint32_t posSlot = GetPosSlot(dist);
            rc.EncodeTree(m->posSlot[GetLenToPosState(static_cast<uint32_t>(bestLen))], kNumPosSlotBits, posSlot);
            if (posSlot >= kStartPosModelIndex) {
                int footerBits = static_cast<int>((posSlot >> 1) - 1);
                uint32_t base = (2u | (posSlot & 1u)) << footerBits;
                uint32_t posReduced = dist - base;
                if (posSlot < kEndPosModelIndex) {
                    rc.EncodeReverseTree(m->posEncoders + base - posSlot, footerBits, posReduced);
                } else {
                    rc.EncodeDirectBits(posReduced >> kNumAlignBits, footerBits - static_cast<int>(kNumAlignBits));
                    rc.EncodeReverseTree(m->posAlign, kNumAlignBits, posReduced & (kAlignTableSize - 1u));
                }
            }
            rep[3] = rep[2]; rep[2] = rep[1]; rep[1] = rep[0]; rep[0] = bestDist;
            state = (state < 7) ? 7 : 10;
            size_t adv = std::min<size_t>(bestLen, 8);
            for (size_t k = 1; k < adv && cur + k + kMatchMinLen <= srcLen; ++k) {
                uint32_t h = hash3(src + cur + k);
                prev[(cur + k) % winSize] = head[h];
                head[h] = static_cast<uint32_t>(cur + k);
            }
            cur += bestLen;
        } else if (cur >= rep[0] && src[cur] == src[cur - rep[0]]) {
            // 1-byte short rep0 match
            rc.EncodeBit(m->isMatch[state][posState], 1);
            rc.EncodeBit(m->isRep[state], 1);
            rc.EncodeBit(m->isRepG0[state], 0);
            rc.EncodeBit(m->isRep0Long[state][posState], 0);
            state = (state < 7) ? 9 : 11;
            cur++;
        } else {
            rc.EncodeBit(m->isMatch[state][posState], 0);
            uint8_t prevByte = (cur > 0) ? src[cur - 1] : 0;
            uint16_t* probs = m->litProbs[prevByte];
            uint32_t symbol = src[cur];
            uint32_t ctx = 1;
            if (state >= 7 && cur >= rep[0]) {
                uint8_t mb = src[cur - rep[0]];
                uint32_t mMask = 0x100u;
                for (int bit = 7; bit >= 0; --bit) {
                    uint32_t b = (symbol >> bit) & 1u;
                    uint32_t mbit = (mb >> bit) & 1u;
                    uint32_t probIdx = (mMask ? (0x100u + (mbit << 8)) : 0u) + ctx;
                    rc.EncodeBit(probs[probIdx], b);
                    ctx = (ctx << 1) | b;
                    if (b != mbit) mMask = 0;
                }
            } else {
                for (int bit = 7; bit >= 0; --bit) {
                    uint32_t b = (symbol >> bit) & 1u;
                    rc.EncodeBit(probs[ctx], b);
                    ctx = (ctx << 1) | b;
                }
            }
            state = (state < 4) ? 0 : (state < 10 ? state - 3 : state - 6);
            cur++;
        }
    }

    if (onProgress) onProgress(srcLen, srcLen);
    rc.Flush();
    return true;
}

bool LzmaEngine::DecompressV5(const uint8_t* src, size_t srcLen, size_t expectedUncompressedSize, std::vector<uint8_t>& dst) {
    dst.clear();
    if (!src || srcLen < 12) return (expectedUncompressedSize == 0);
    if (src[0] != 'L' || src[1] != 'Z' || src[2] != 'V' || src[3] != '5') return false;

    uint64_t expectedLen = 0;
    memcpy(&expectedLen, src + 4, 8);
    if (expectedUncompressedSize != 0 && static_cast<size_t>(expectedLen) != expectedUncompressedSize) return false;
    if (expectedLen == 0) return true;

    dst.resize(static_cast<size_t>(expectedLen));
    auto m = std::make_unique<LzmaModelsV5>();
    m->Init();
    RangeDecoderV5 rc(src + 12, srcLen - 12);

    uint32_t rep[4] = {1, 1, 1, 1};
    uint32_t state = 0;
    size_t cur = 0;

    while (cur < expectedLen) {
        uint32_t posState = static_cast<uint32_t>(cur & 3u);
        if (rc.DecodeBit(m->isMatch[state][posState]) == 0) {
            uint8_t prevByte = (cur > 0) ? dst[cur - 1] : 0;
            uint16_t* probs = m->litProbs[prevByte];
            uint32_t ctx = 1;
            if (state >= 7 && cur >= rep[0]) {
                uint8_t mb = dst[cur - rep[0]];
                uint32_t mMask = 0x100u;
                for (int bit = 7; bit >= 0; --bit) {
                    uint32_t mbit = (mb >> bit) & 1u;
                    uint32_t probIdx = (mMask ? (0x100u + (mbit << 8)) : 0u) + ctx;
                    uint32_t b = rc.DecodeBit(probs[probIdx]);
                    ctx = (ctx << 1) | b;
                    if (b != mbit) mMask = 0;
                }
            } else {
                for (int bit = 7; bit >= 0; --bit) {
                    ctx = (ctx << 1) | rc.DecodeBit(probs[ctx]);
                }
            }
            dst[cur++] = static_cast<uint8_t>(ctx);
            state = (state < 4) ? 0 : (state < 10 ? state - 3 : state - 6);
        } else {
            size_t len = 0;
            if (rc.DecodeBit(m->isRep[state]) == 1) {
                uint32_t dist = 0;
                if (rc.DecodeBit(m->isRepG0[state]) == 0) {
                    if (rc.DecodeBit(m->isRep0Long[state][posState]) == 0) {
                        if (rep[0] > cur || cur >= expectedLen) return false;
                        dst[cur] = dst[cur - rep[0]];
                        state = (state < 7) ? 9 : 11;
                        cur++;
                        continue;
                    }
                    dist = rep[0];
                } else {
                    if (rc.DecodeBit(m->isRepG1[state]) == 0) {
                        dist = rep[1];
                        rep[1] = rep[0]; rep[0] = dist;
                    } else if (rc.DecodeBit(m->isRepG2[state]) == 0) {
                        dist = rep[2];
                        rep[2] = rep[1]; rep[1] = rep[0]; rep[0] = dist;
                    } else {
                        dist = rep[3];
                        rep[3] = rep[2]; rep[2] = rep[1]; rep[1] = rep[0]; rep[0] = dist;
                    }
                }
                len = m->repLenEnc.Decode(rc, posState);
                state = (state < 7) ? 8 : 11;
                if (dist > cur || cur + len > expectedLen) return false;
                for (size_t i = 0; i < len; ++i) dst[cur + i] = dst[cur - dist + i];
                cur += len;
            } else {
                len = m->lenEnc.Decode(rc, posState);
                uint32_t posSlot = rc.DecodeTree(m->posSlot[GetLenToPosState(static_cast<uint32_t>(len))], kNumPosSlotBits);
                uint32_t dist = 0;
                if (posSlot < kStartPosModelIndex) {
                    dist = posSlot + 1;
                } else {
                    int footerBits = static_cast<int>((posSlot >> 1) - 1);
                    uint32_t base = (2u | (posSlot & 1u)) << footerBits;
                    if (posSlot < kEndPosModelIndex) {
                        dist = base + rc.DecodeReverseTree(m->posEncoders + base - posSlot, footerBits) + 1;
                    } else {
                        uint32_t mid = rc.DecodeDirectBits(footerBits - static_cast<int>(kNumAlignBits)) << kNumAlignBits;
                        uint32_t low = rc.DecodeReverseTree(m->posAlign, kNumAlignBits);
                        dist = base + mid + low + 1;
                    }
                }
                rep[3] = rep[2]; rep[2] = rep[1]; rep[1] = rep[0]; rep[0] = dist;
                state = (state < 7) ? 7 : 10;
                if (dist > cur || cur + len > expectedLen) return false;
                for (size_t i = 0; i < len; ++i) dst[cur + i] = dst[cur - dist + i];
                cur += len;
            }
        }
    }

    return true;
}

bool LzmaEngine::Compress(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst, size_t dictSize, std::function<void(size_t inBytesDone, size_t totalInBytes)> onProgress) {
    return CompressV5(src, srcLen, dst, LzmaPreset::UltraExtreme, dictSize, std::move(onProgress));
}

bool LzmaEngine::Decompress(const uint8_t* src, size_t srcLen, size_t expectedUncompressedSize, std::vector<uint8_t>& dst) {
    if (!src || srcLen < 4) return (expectedUncompressedSize == 0);
    if (src[0] == 'L' && src[1] == 'Z' && src[2] == 'V' && src[3] == '5') {
        return DecompressV5(src, srcLen, expectedUncompressedSize, dst);
    }
    if (src[0] == 'L' && src[1] == 'Z' && src[2] == 'M' && src[3] == '2') {
        return DecompressLegacyLZM2(src, srcLen, expectedUncompressedSize, dst);
    }
    return false;
}

bool LzmaEngine::CompressExtremeSolid(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst, bool /*applyPreFilter*/, std::function<void(size_t inBytesDone, size_t totalInBytes)> onProgress) {
    dst.clear();
    if (!src || srcLen == 0) return true;

    std::vector<uint8_t> payload;
    if (!CompressV5(src, srcLen, payload, LzmaPreset::UltraExtreme, DEFAULT_DICT_SIZE, std::move(onProgress))) {
        return false;
    }

    dst.resize(payload.size() + 1);
    dst[0] = 0x02; // Tag 0x02: Direct LZV5 (no text-hurting delta filter)
    memcpy(dst.data() + 1, payload.data(), payload.size());
    return true;
}

bool LzmaEngine::DecompressExtremeSolid(const uint8_t* src, size_t srcLen, size_t expectedSize, std::vector<uint8_t>& dst) {
    if (!src || srcLen < 1) return (expectedSize == 0);

    uint8_t tag = src[0];
    const uint8_t* payload = src + 1;
    size_t payloadLen = srcLen - 1;

    if (tag == 0x02 || tag == 0x00) {
        return Decompress(payload, payloadLen, expectedSize, dst);
    }

    // Legacy 0x01: Delta Filtered LZM2
    std::vector<uint8_t> uncompressed;
    if (!Decompress(payload, payloadLen, expectedSize, uncompressed)) {
        return false;
    }
    FormatFilter::RevertDeltaPreFilter(uncompressed.data(), uncompressed.size(), dst);
    return (dst.size() == expectedSize);
}

} // namespace PreserveData
