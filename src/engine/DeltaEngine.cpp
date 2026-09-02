#include "DeltaEngine.hpp"
#include <unordered_map>
#include <cstring>
#include <algorithm>

namespace PreserveData {

static inline uint32_t Hash16(const uint8_t* p) {
    uint32_t h = 0x811c9dc5;
    for (int i = 0; i < 16; ++i) {
        h = (h ^ p[i]) * 0x01000193;
    }
    return h;
}

bool DeltaEngine::CreateDelta(
    const uint8_t* basis, size_t basisLen,
    const uint8_t* target, size_t targetLen,
    std::vector<uint8_t>& outDelta
) {
    outDelta.clear();
    if (!target || targetLen == 0) {
        outDelta.push_back(DELTA_OP_END);
        return true;
    }

    if (!basis || basisLen < 16) {
        // No basis or basis too small: emit entire target as INSERT
        outDelta.push_back(DELTA_OP_INSERT);
        uint32_t len = (uint32_t)targetLen;
        outDelta.insert(outDelta.end(), (const uint8_t*)&len, (const uint8_t*)&len + 4);
        outDelta.insert(outDelta.end(), target, target + targetLen);
        outDelta.push_back(DELTA_OP_END);
        return true;
    }

    // Step 1: Build 16-byte hash index of basis
    std::unordered_map<uint32_t, std::vector<uint32_t>> basisIndex;
    const size_t STEP = 8;
    for (size_t i = 0; i + 16 <= basisLen; i += STEP) {
        uint32_t h = Hash16(basis + i);
        basisIndex[h].push_back((uint32_t)i);
    }

    // Step 2: Match target against basis
    std::vector<uint8_t> pendingLiterals;
    size_t targetCursor = 0;

    auto flushLiterals = [&]() {
        if (!pendingLiterals.empty()) {
            outDelta.push_back(DELTA_OP_INSERT);
            uint32_t len = (uint32_t)pendingLiterals.size();
            outDelta.insert(outDelta.end(), (const uint8_t*)&len, (const uint8_t*)&len + 4);
            outDelta.insert(outDelta.end(), pendingLiterals.begin(), pendingLiterals.end());
            pendingLiterals.clear();
        }
    };

    while (targetCursor < targetLen) {
        if (targetCursor + 16 > targetLen) {
            pendingLiterals.push_back(target[targetCursor++]);
            continue;
        }

        uint32_t h = Hash16(target + targetCursor);
        auto it = basisIndex.find(h);

        size_t bestMatchOffset = 0;
        size_t bestMatchLen = 0;

        if (it != basisIndex.end()) {
            for (uint32_t bOffset : it->second) {
                // Verify 16-byte match
                if (memcmp(basis + bOffset, target + targetCursor, 16) == 0) {
                    // Extend match forwards
                    size_t curLen = 16;
                    while (targetCursor + curLen < targetLen &&
                           bOffset + curLen < basisLen &&
                           target[targetCursor + curLen] == basis[bOffset + curLen]) {
                        curLen++;
                    }

                    if (curLen > bestMatchLen) {
                        bestMatchLen = curLen;
                        bestMatchOffset = bOffset;
                    }
                }
            }
        }

        if (bestMatchLen >= 16) {
            flushLiterals();

            outDelta.push_back(DELTA_OP_COPY);
            uint32_t off32 = (uint32_t)bestMatchOffset;
            uint32_t len32 = (uint32_t)bestMatchLen;
            outDelta.insert(outDelta.end(), (const uint8_t*)&off32, (const uint8_t*)&off32 + 4);
            outDelta.insert(outDelta.end(), (const uint8_t*)&len32, (const uint8_t*)&len32 + 4);

            targetCursor += bestMatchLen;
        } else {
            pendingLiterals.push_back(target[targetCursor++]);
        }
    }

    flushLiterals();
    outDelta.push_back(DELTA_OP_END);
    return true;
}

bool DeltaEngine::ApplyDelta(
    const uint8_t* basis, size_t basisLen,
    const uint8_t* delta, size_t deltaLen,
    size_t expectedTargetLen,
    std::vector<uint8_t>& outTarget
) {
    outTarget.clear();
    outTarget.reserve(expectedTargetLen);

    if (!delta || deltaLen == 0) {
        return (expectedTargetLen == 0);
    }

    size_t cursor = 0;
    while (cursor < deltaLen) {
        uint8_t op = delta[cursor++];
        if (op == DELTA_OP_END) {
            break;
        } else if (op == DELTA_OP_COPY) {
            if (cursor + 8 > deltaLen) return false;
            uint32_t off32 = *(const uint32_t*)(delta + cursor);
            uint32_t len32 = *(const uint32_t*)(delta + cursor + 4);
            cursor += 8;

            if (!basis || (size_t)off32 + len32 > basisLen) return false;
            outTarget.insert(outTarget.end(), basis + off32, basis + off32 + len32);
        } else if (op == DELTA_OP_INSERT) {
            if (cursor + 4 > deltaLen) return false;
            uint32_t len32 = *(const uint32_t*)(delta + cursor);
            cursor += 4;

            if (cursor + len32 > deltaLen) return false;
            outTarget.insert(outTarget.end(), delta + cursor, delta + cursor + len32);
            cursor += len32;
        } else {
            return false; // Unknown opcode
        }
    }

    return (expectedTargetLen == 0 || outTarget.size() == expectedTargetLen);
}

} // namespace PreserveData
