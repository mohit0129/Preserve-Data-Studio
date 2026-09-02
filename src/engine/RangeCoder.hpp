#pragma once

#include <vector>
#include <cstdint>
#include <cstddef>
#include <string>

namespace PreserveData {

class RangeCoder {
public:
    // Compresses raw buffer using Large-Window LZ (up to 4MB/16MB) + Adaptive Range Coder (Extreme Compression)
    static bool Compress(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst, size_t dictionarySize = 4 * 1024 * 1024);

    // Decompresses LZ-Range Coded data
    static bool Decompress(const uint8_t* src, size_t srcLen, size_t uncompressedExpectedSize, std::vector<uint8_t>& dst);

    // Delta / Differential Pre-Filter (helps structured, text, and numerical sequences)
    static void ApplyDeltaFilter(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst);
    static void RevertDeltaFilter(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst);
};

} // namespace PreserveData
