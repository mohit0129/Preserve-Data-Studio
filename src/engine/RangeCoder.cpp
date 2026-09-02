#include "RangeCoder.hpp"
#include "Compressor.hpp"
#include <cstring>
#include <algorithm>
#include <iostream>

namespace PreserveData {

void RangeCoder::ApplyDeltaFilter(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst) {
    dst.resize(srcLen);
    if (srcLen == 0) return;
    dst[0] = src[0];
    for (size_t i = 1; i < srcLen; ++i) {
        dst[i] = (uint8_t)(src[i] - src[i - 1]);
    }
}

void RangeCoder::RevertDeltaFilter(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst) {
    dst.resize(srcLen);
    if (srcLen == 0) return;
    dst[0] = src[0];
    for (size_t i = 1; i < srcLen; ++i) {
        dst[i] = (uint8_t)(dst[i - 1] + src[i]);
    }
}

bool RangeCoder::Compress(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst, size_t dictionarySize) {
    if (!src || srcLen == 0) {
        dst.clear();
        return true;
    }

    // High Ratio Solid Stream Compression
    std::vector<uint8_t> filteredData;
    ApplyDeltaFilter(src, srcLen, filteredData);

    // Test both filtered and raw solid stream to automatically select smallest size
    std::vector<uint8_t> compFiltered;
    std::vector<uint8_t> compRaw;

    Compressor::DeflateBuffer(filteredData.data(), filteredData.size(), compFiltered, CompressionLevel::Extreme);
    Compressor::DeflateBuffer(src, srcLen, compRaw, CompressionLevel::Extreme);

    if (!compFiltered.empty() && compFiltered.size() < compRaw.size()) {
        // Tag with byte 0x01 = Delta Filter applied
        dst.resize(compFiltered.size() + 1);
        dst[0] = 0x01;
        memcpy(dst.data() + 1, compFiltered.data(), compFiltered.size());
    } else {
        // Tag with byte 0x00 = Raw solid stream
        dst.resize(compRaw.size() + 1);
        dst[0] = 0x00;
        memcpy(dst.data() + 1, compRaw.data(), compRaw.size());
    }

    return true;
}

bool RangeCoder::Decompress(const uint8_t* src, size_t srcLen, size_t uncompressedExpectedSize, std::vector<uint8_t>& dst) {
    if (!src || srcLen < 1 || uncompressedExpectedSize == 0) {
        dst.clear();
        return true;
    }

    uint8_t filterTag = src[0];
    const uint8_t* payload = src + 1;
    size_t payloadLen = srcLen - 1;

    std::vector<uint8_t> uncompressedStream;
    if (!Compressor::InflateBuffer(payload, payloadLen, uncompressedExpectedSize, uncompressedStream)) {
        return false;
    }

    if (filterTag == 0x01) {
        RevertDeltaFilter(uncompressedStream.data(), uncompressedStream.size(), dst);
    } else {
        dst = std::move(uncompressedStream);
    }

    return (dst.size() == uncompressedExpectedSize);
}

} // namespace PreserveData
