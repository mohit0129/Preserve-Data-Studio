#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <filesystem>
#include <unordered_set>

namespace PreserveData {

enum class DataTypeCategory {
    AlreadyCompressed, // Video, Audio, Archives, Compressed Images -> Store/Low effort
    TextOrStructured,  // Code, JSON, XML, CSV, Logs -> Text pre-filtering + High LZMA
    BinaryOrExec,      // Executables, DLLs, Object files, Binaries -> Solid LZMA
    GeneralGeneric     // All other unclassified data
};

class FormatFilter {
public:
    static DataTypeCategory CategorizeFile(const std::filesystem::path& path);
    static bool IsAlreadyCompressed(const std::filesystem::path& path);

    // Byte-level entropy pre-filtering for structured/tabular text
    static void ApplyDeltaPreFilter(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst);
    static void RevertDeltaPreFilter(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst);

    // BCJ x86 branch target pre-converter for 32-bit/64-bit binaries
    static void ApplyBCJFilter(uint8_t* data, size_t size, uint32_t ip = 0);
    static void RevertBCJFilter(uint8_t* data, size_t size, uint32_t ip = 0);
};

} // namespace PreserveData
