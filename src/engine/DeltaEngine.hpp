#pragma once

#include <vector>
#include <cstdint>
#include <string>

namespace PreserveData {

enum DeltaOpcode : uint8_t {
    DELTA_OP_COPY = 0x01,   // Copy len bytes from basis at basis_offset
    DELTA_OP_INSERT = 0x02, // Insert len literal bytes from payload
    DELTA_OP_END = 0xFF     // End of delta stream
};

class DeltaEngine {
public:
    // Generates a compact binary diff of target against basis
    static bool CreateDelta(
        const uint8_t* basis, size_t basisLen,
        const uint8_t* target, size_t targetLen,
        std::vector<uint8_t>& outDelta
    );

    // Applies a delta stream to a basis buffer to reconstruct the target
    static bool ApplyDelta(
        const uint8_t* basis, size_t basisLen,
        const uint8_t* delta, size_t deltaLen,
        size_t expectedTargetLen,
        std::vector<uint8_t>& outTarget
    );
};

} // namespace PreserveData
