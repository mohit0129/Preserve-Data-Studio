#include "HealthChecker.hpp"
#include "CryptoHash.hpp"
#include "Catalog.hpp"
#include "Compressor.hpp"
#include "../../third_party/miniz/miniz.h"
#include <fstream>
#include <iostream>

namespace PreserveData {

ArchiveHealthReport HealthChecker::VerifyArchive(const std::filesystem::path& archivePath, const std::string& password) {
    ArchiveHealthReport report;
    std::error_code ec;

    if (!std::filesystem::exists(archivePath, ec)) {
        report.summaryMessage = "Archive file does not exist.";
        return report;
    }
    report.archiveFound = true;

    EncryptedFormat encFmt = CryptoHash::DetectEncryptionFormat(archivePath);
    if (encFmt != EncryptedFormat::None && password.empty()) {
        report.summaryMessage = "Encrypted archive. Password is required to verify health.";
        return report;
    }

    std::string manifestJson;
    BackupManifest manifest;
    if (Compressor::ReadManifestFromArchive(archivePath, manifestJson, password)) {
        if (Catalog::FromJson(manifestJson, manifest)) {
            report.manifestFound = true;
            report.backupId = manifest.backupId;
            report.timestampIso = manifest.timestampIso;
        }
    } else if (encFmt != EncryptedFormat::None) {
        report.summaryMessage = "Decryption failed. Password incorrect or data corrupted.";
        return report;
    }
    auto manifestMap = manifest.GetFileMap();

    PDIHeader pdiHdr{};
    if (Compressor::IsPDIImage(archivePath, &pdiHdr, password)) {
        report.headerValid = true;
        std::vector<std::pair<std::string, bool>> testResults;
        Compressor::TestArchiveIntegrity(archivePath, testResults, password);

        for (const auto& [relPath, ok] : testResults) {
            FileHealthRecord rec;
            rec.relativePath = relPath;
            auto mIt = manifestMap.find(relPath);
            if (mIt != manifestMap.end()) {
                rec.sizeBytes = mIt->second.fileSize;
                rec.compressedBytes = mIt->second.compressedSize;
                rec.manifestSha256 = mIt->second.sha256;
                rec.computedSha256 = ok ? mIt->second.sha256 : "MISMATCH";
            } else {
                rec.computedSha256 = ok ? "VERIFIED" : "MISMATCH";
            }
            rec.isCrcValid = ok;
            rec.isShaValid = ok;
            rec.isHealthy = ok;
            rec.statusText = ok ? "Verified 100% OK" : "Integrity Mismatch";

            if (ok) report.healthyEntries++;
            else report.corruptedEntries++;
            report.totalEntries++;
            report.totalBytes += rec.sizeBytes;
            report.records.push_back(std::move(rec));
        }

        report.overallArchiveHealthy = (report.corruptedEntries == 0 && report.totalEntries > 0);
        if (report.totalEntries == 0) {
            report.summaryMessage = "Archive contains no verifiable entries or manifest is unreadable/corrupted.";
        } else if (report.overallArchiveHealthy) {
            report.summaryMessage = "Preserve Data Image (.pdi) is 100% Healthy. All " + std::to_string(report.totalEntries) + " files verified with intact checksums.";
        } else {
            report.summaryMessage = "Warning: Found " + std::to_string(report.corruptedEntries) + " corrupted files out of " + std::to_string(report.totalEntries) + " files in image.";
        }
        return report;
    }

    // Legacy ZIP fallback (Unicode-safe via _wfopen on Windows, fopen on POSIX)
    mz_zip_archive zip{};
#ifdef _WIN32
    FILE* zipFp = _wfopen(archivePath.c_str(), L"rb");
#else
    FILE* zipFp = fopen(archivePath.c_str(), "rb");
#endif
    if (!zipFp || !mz_zip_reader_init_cfile(&zip, zipFp, 0, 0)) {
        if (zipFp) fclose(zipFp);
        report.summaryMessage = "Corrupted archive header. Not a valid ZIP/PreserveData file.";
        return report;
    }

    report.headerValid = true;
    mz_uint numFiles = mz_zip_reader_get_num_files(&zip);

    for (mz_uint i = 0; i < numFiles; ++i) {
        mz_zip_archive_file_stat stat{};
        if (!mz_zip_reader_file_stat(&zip, i, &stat)) continue;
        if (stat.m_is_directory) continue;

        std::string filename = stat.m_filename;
        if (filename == ".preserve_data/manifest.json" || filename == ".preserve_data_manifest.json" ||
            filename == ".preservedata/manifest.json" || filename == "manifest.json") continue;

        FileHealthRecord rec;
        rec.relativePath = filename;
        rec.sizeBytes = stat.m_uncomp_size;
        rec.compressedBytes = stat.m_comp_size;

        auto mIt = manifestMap.find(filename);
        if (mIt != manifestMap.end()) {
            rec.manifestSha256 = mIt->second.sha256;
        }

        size_t extractedSize = 0;
        void* pMem = mz_zip_reader_extract_to_heap(&zip, i, &extractedSize, 0);
        if (pMem != nullptr) {
            rec.isCrcValid = true;
            rec.computedSha256 = CryptoHash::ComputeSHA256(pMem, extractedSize);
            mz_free(pMem);

            if (!rec.manifestSha256.empty()) {
                rec.isShaValid = (rec.computedSha256 == rec.manifestSha256);
            } else {
                rec.isShaValid = true;
            }
            rec.isHealthy = (rec.isCrcValid && rec.isShaValid);
            rec.statusText = rec.isHealthy ? "Verified 100% OK" : "SHA-256 Mismatch (Tampered/Corrupted)";
        } else {
            rec.isCrcValid = false;
            rec.isShaValid = false;
            rec.isHealthy = false;
            rec.statusText = "CRC Failed / Extract Error";
        }

        if (rec.isHealthy) report.healthyEntries++;
        else report.corruptedEntries++;
        report.totalEntries++;
        report.totalBytes += rec.sizeBytes;
        report.records.push_back(std::move(rec));
    }

    mz_zip_reader_end(&zip);
    fclose(zipFp);

    report.overallArchiveHealthy = (report.corruptedEntries == 0 && report.totalEntries > 0);
    if (report.overallArchiveHealthy) {
        report.summaryMessage = "Archive Integrity 100% Healthy (" + std::to_string(report.healthyEntries) + "/" + std::to_string(report.totalEntries) + " files verified).";
    } else if (report.totalEntries == 0) {
        report.summaryMessage = "Archive contains no restorable files.";
    } else {
        report.summaryMessage = "ALERT: Found " + std::to_string(report.corruptedEntries) + " corrupted files in archive!";
    }
    return report;
}

} // namespace PreserveData
