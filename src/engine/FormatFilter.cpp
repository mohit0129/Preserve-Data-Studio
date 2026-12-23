#include "FormatFilter.hpp"
#include <algorithm>
#include <cstring>

namespace PreserveData {

static std::string ToLower(std::string str) {
    std::transform(str.begin(), str.end(), str.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return str;
}

DataTypeCategory FormatFilter::CategorizeFile(const std::filesystem::path& path) {
    std::string ext = ToLower(path.extension().string());

    static const std::unordered_set<std::string> compressedExts = {
        ".zip", ".7z", ".rar", ".gz", ".bz2", ".xz", ".zst", ".tar.gz", ".tgz",
        ".jpg", ".jpeg", ".png", ".gif", ".webp", ".avif", ".heic",
        ".mp4", ".mkv", ".avi", ".mov", ".wmv", ".webm", ".flv",
        ".mp3", ".aac", ".ogg", ".flac", ".m4a", ".opus",
        ".pdf", ".docx", ".xlsx", ".pptx", ".odt", ".ods", ".pdi", ".apk", ".jar"
    };

    static const std::unordered_set<std::string> textExts = {
        ".txt", ".csv", ".json", ".xml", ".yaml", ".yml", ".html", ".htm", ".css", ".js",
        ".ts", ".cpp", ".c", ".h", ".hpp", ".cs", ".java", ".py", ".rb", ".go", ".rs",
        ".sql", ".log", ".ini", ".cfg", ".conf", ".md", ".sh", ".bat", ".ps1", ".asm"
    };

    static const std::unordered_set<std::string> binaryExts = {
        ".exe", ".dll", ".so", ".dylib", ".bin", ".dat", ".sys", ".drv", ".obj", ".lib", ".a"
    };

    if (compressedExts.find(ext) != compressedExts.end()) {
        return DataTypeCategory::AlreadyCompressed;
    }
    if (textExts.find(ext) != textExts.end()) {
        return DataTypeCategory::TextOrStructured;
    }
    if (binaryExts.find(ext) != binaryExts.end()) {
        return DataTypeCategory::BinaryOrExec;
    }

    return DataTypeCategory::GeneralGeneric;
}

bool FormatFilter::IsAlreadyCompressed(const std::filesystem::path& path) {
    return CategorizeFile(path) == DataTypeCategory::AlreadyCompressed;
}

void FormatFilter::ApplyDeltaPreFilter(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst) {
    dst.resize(srcLen);
    if (srcLen == 0) return;
    dst[0] = src[0];
    for (size_t i = 1; i < srcLen; ++i) {
        dst[i] = (uint8_t)(src[i] - src[i - 1]);
    }
}

void FormatFilter::RevertDeltaPreFilter(const uint8_t* src, size_t srcLen, std::vector<uint8_t>& dst) {
    dst.resize(srcLen);
    if (srcLen == 0) return;
    dst[0] = src[0];
    for (size_t i = 1; i < srcLen; ++i) {
        dst[i] = (uint8_t)(dst[i - 1] + src[i]);
    }
}

void FormatFilter::ApplyBCJFilter(uint8_t* data, size_t size, uint32_t ip) {
    if (!data || size < 5) return;
    size_t limit = size - 5;
    for (size_t i = 0; i <= limit; ++i) {
        if (data[i] == 0xE8 || data[i] == 0xE9) { // CALL / JMP relative
            uint8_t msb = data[i + 4];
            if (msb == 0x00 || msb == 0xFF) {
                uint32_t src = (uint32_t)data[i + 1] | ((uint32_t)data[i + 2] << 8) |
                               ((uint32_t)data[i + 3] << 16) | ((uint32_t)msb << 24);
                // Bijective 25-bit range transform keeps top byte in {0x00, 0xFF}
                uint32_t dest = (src + (ip + (uint32_t)i + 5)) & 0x01FFFFFFu;
                uint32_t out = (dest & 0x01000000u) ? (dest | 0xFE000000u) : dest;
                data[i + 1] = (uint8_t)(out);
                data[i + 2] = (uint8_t)(out >> 8);
                data[i + 3] = (uint8_t)(out >> 16);
                data[i + 4] = (uint8_t)(out >> 24);
                i += 4;
            }
        }
    }
}

void FormatFilter::RevertBCJFilter(uint8_t* data, size_t size, uint32_t ip) {
    if (!data || size < 5) return;
    size_t limit = size - 5;
    for (size_t i = 0; i <= limit; ++i) {
        if (data[i] == 0xE8 || data[i] == 0xE9) {
            uint8_t msb = data[i + 4];
            if (msb == 0x00 || msb == 0xFF) {
                uint32_t dest = (uint32_t)data[i + 1] | ((uint32_t)data[i + 2] << 8) |
                                ((uint32_t)data[i + 3] << 16) | ((uint32_t)msb << 24);
                uint32_t src = (dest - (ip + (uint32_t)i + 5)) & 0x01FFFFFFu;
                uint32_t out = (src & 0x01000000u) ? (src | 0xFE000000u) : src;
                data[i + 1] = (uint8_t)(out);
                data[i + 2] = (uint8_t)(out >> 8);
                data[i + 3] = (uint8_t)(out >> 16);
                data[i + 4] = (uint8_t)(out >> 24);
                i += 4;
            }
        }
    }
}

} // namespace PreserveData
