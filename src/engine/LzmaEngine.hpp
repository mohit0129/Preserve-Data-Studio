#pragma once

#include <vector>
#include <cstdint>
#include <string>
#include <functional>

namespace PreserveData {

class LzmaEngine {
public:
    static const size_t DEFAULT_DICT_SIZE = 64 * 1024 * 1024; // 64 MiB Dictionary (Preset 9e)

    // Compresses data using LZMA2 extreme mode (Preset 9e with large dictionary)
    static bool Compress(
        const uint8_t* src, size_t srcLen,
        std::vector<uint8_t>& dst,
        size_t dictSize = DEFAULT_DICT_SIZE,
        std::function<void(size_t inBytesDone, size_t totalInBytes)> onProgress = nullptr
    );

    // Decompresses LZMA2 payload to expected uncompressed size
    static bool Decompress(
        const uint8_t* src, size_t srcLen,
        size_t expectedUncompressedSize,
        std::vector<uint8_t>& dst
    );

    // Format-aware Extreme Solid LZMA2 Pipeline
    static bool CompressExtremeSolid(
        const uint8_t* src, size_t srcLen,
        std::vector<uint8_t>& dst,
        bool applyPreFilter = true,
        std::function<void(size_t inBytesDone, size_t totalInBytes)> onProgress = nullptr
    );

    static bool DecompressExtremeSolid(
        const uint8_t* src, size_t srcLen,
        size_t expectedSize,
        std::vector<uint8_t>& dst
    );
};

} // namespace PreserveData
