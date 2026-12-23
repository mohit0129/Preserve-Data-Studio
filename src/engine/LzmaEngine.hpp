#pragma once

#include <atomic>
#include <vector>
#include <cstdint>
#include <string>
#include <functional>

namespace PreserveData {

enum class LzmaPreset {
    FastMax = 0,     // High speed + large-window LZMA (Level 3 Maximum)
    UltraExtreme = 1 // Deep hash-chain + lazy match LZMA (Level 4 Ultra Max)
};

class LzmaEngine {
public:
    static constexpr size_t DEFAULT_DICT_SIZE = 32 * 1024 * 1024; // 32 MiB Dictionary

    // Upgraded LZMA-V5 compressor & decompressor (rep0-rep3, shortRep0, log distance slots, fast word matcher)
    static bool CompressV5(
        const uint8_t* src, size_t srcLen,
        std::vector<uint8_t>& dst,
        LzmaPreset preset = LzmaPreset::UltraExtreme,
        size_t dictSize = DEFAULT_DICT_SIZE,
        std::function<void(size_t inBytesDone, size_t totalInBytes)> onProgress = nullptr,
        const std::atomic<bool>* externalPause = nullptr,
        const std::atomic<bool>* externalCancel = nullptr
    );

    static bool DecompressV5(
        const uint8_t* src, size_t srcLen,
        size_t expectedUncompressedSize,
        std::vector<uint8_t>& dst
    );

    // Backward-compatible Compress/Decompress API (routes to V5 on encode, auto-detects LZM2/LZV5 on decode)
    static bool Compress(
        const uint8_t* src, size_t srcLen,
        std::vector<uint8_t>& dst,
        size_t dictSize = DEFAULT_DICT_SIZE,
        std::function<void(size_t inBytesDone, size_t totalInBytes)> onProgress = nullptr
    );

    static bool Decompress(
        const uint8_t* src, size_t srcLen,
        size_t expectedUncompressedSize,
        std::vector<uint8_t>& dst
    );

    // Format-aware Extreme Solid Pipeline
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
