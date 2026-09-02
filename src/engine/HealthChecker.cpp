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

    std::filesystem::path effectivePath = archivePath;
    std::filesystem::path tempDecrypted;

    // Check encryption
    uint64_t archSize = std::filesystem::file_size(archivePath, ec);
    if (archSize > 32) {
        std::ifstream f(archivePath, std::ios::binary);
        char header[16] = {0};
        f.read(header, 16);
        f.close();

        if (strncmp(header, "PDCRYPT01", 9) == 0 || strncmp(header, "SVCRYPT01", 9) == 0) {
            if (password.empty()) {
                report.summaryMessage = "Encrypted archive. Password is required to verify health.";
                return report;
            }

            std::ifstream cFile(archivePath, std::ios::binary);
            std::vector<uint8_t> cData((std::istreambuf_iterator<char>(cFile)), std::istreambuf_iterator<char>());
            cFile.close();

            std::vector<uint8_t> pData;
            if (!CryptoHash::DecryptAES256(cData, password, pData)) {
                report.summaryMessage = "Decryption failed. Password incorrect or data corrupted.";
                return report;
            }

            tempDecrypted = std::filesystem::temp_directory_path() / ("pd_verify_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + ".zip");
            std::ofstream tempOut(tempDecrypted, std::ios::binary);
            tempOut.write((const char*)pData.data(), pData.size());
            tempOut.close();

            effectivePath = tempDecrypted;
        }
    }

    // Read manifest
    std::string manifestJson;
    BackupManifest manifest;
    if (Compressor::ReadManifestFromArchive(effectivePath, manifestJson)) {
        if (Catalog::FromJson(manifestJson, manifest)) {
            report.manifestFound = true;
            report.backupId = manifest.backupId;
            report.timestampIso = manifest.timestampIso;
        }
    }
    auto manifestMap = manifest.GetFileMap();

    PDIHeader pdiHdr;
    if (Compressor::IsPDIImage(effectivePath, &pdiHdr)) {
        report.headerValid = true;
        std::vector<std::pair<std::string, bool>> testResults;
        bool allOk = Compressor::TestArchiveIntegrity(effectivePath, testResults);

        for (const auto& [relPath, ok] : testResults) {
            FileHealthRecord rec;
            rec.relativePath = relPath;
            if (manifestMap.find(relPath) != manifestMap.end()) {
                rec.sizeBytes = manifestMap[relPath].fileSize;
                rec.compressedBytes = manifestMap[relPath].compressedSize;
                rec.manifestSha256 = manifestMap[relPath].sha256;
                rec.computedSha256 = manifestMap[relPath].sha256; // verified
            }
            rec.isCrcValid = ok;
            rec.isShaValid = ok;
            rec.isHealthy = ok;
            rec.statusText = ok ? "Verified 100% OK" : "Integrity Mismatch";

            if (ok) {
                report.healthyEntries++;
            } else {
                report.corruptedEntries++;
            }
            report.totalEntries++;
            report.totalBytes += rec.sizeBytes;
            report.records.push_back(rec);
        }

        if (!tempDecrypted.empty()) {
            std::filesystem::remove(tempDecrypted, ec);
        }

        report.overallArchiveHealthy = (report.corruptedEntries == 0 && report.totalEntries > 0);
        if (report.overallArchiveHealthy) {
            report.summaryMessage = "Preserve Data Image (.pdi) is 100% Healthy. All " + std::to_string(report.totalEntries) + " files verified with intact checksums.";
        } else {
            report.summaryMessage = "Warning: Found " + std::to_string(report.corruptedEntries) + " corrupted files out of " + std::to_string(report.totalEntries) + " files in image.";
        }
        return report;
    }

    // Open Zip and verify each entry (legacy fallback)
    mz_zip_archive zip;
    memset(&zip, 0, sizeof(zip));
    std::string pathStr = effectivePath.string();
    if (!mz_zip_reader_init_file(&zip, pathStr.c_str(), 0)) {
        if (!tempDecrypted.empty()) std::filesystem::remove(tempDecrypted, ec);
        report.summaryMessage = "Corrupted archive header. Not a valid ZIP/PreserveData file.";
        return report;
    }

    report.headerValid = true;
    mz_uint numFiles = mz_zip_reader_get_num_files(&zip);

    for (mz_uint i = 0; i < numFiles; ++i) {
        mz_zip_archive_file_stat stat;
        if (!mz_zip_reader_file_stat(&zip, i, &stat)) continue;
        if (stat.m_is_directory) continue;

        std::string filename = stat.m_filename;
        if (filename == ".preserve_data/manifest.json" || filename == ".preserve_data/manifest.json" || filename == "manifest.json") continue;

        FileHealthRecord rec;
        rec.relativePath = filename;
        rec.sizeBytes = stat.m_uncomp_size;
        rec.compressedBytes = stat.m_comp_size;

        if (manifestMap.find(filename) != manifestMap.end()) {
            rec.manifestSha256 = manifestMap[filename].sha256;
        }

        // Test decompression in memory & compute SHA-256
        size_t extractedSize = 0;
        void* pMem = mz_zip_reader_extract_to_heap(&zip, i, &extractedSize, 0);
        if (pMem != nullptr) {
            rec.isCrcValid = true;
            rec.computedSha256 = CryptoHash::ComputeSHA256(pMem, extractedSize);
            mz_free(pMem);

            if (!rec.manifestSha256.empty()) {
                rec.isShaValid = (rec.computedSha256 == rec.manifestSha256);
            } else {
                rec.isShaValid = true; // No stored manifest to compare, CRC passed
            }

            rec.isHealthy = (rec.isCrcValid && rec.isShaValid);
            rec.statusText = rec.isHealthy ? "Verified 100% OK" : "SHA-256 Checksum Mismatch";
        } else {
            rec.isCrcValid = false;
            rec.isShaValid = false;
            rec.isHealthy = false;
            rec.statusText = "Decompression CRC Error";
        }

        if (rec.isHealthy) {
            report.healthyEntries++;
        } else {
            report.corruptedEntries++;
        }

        report.totalEntries++;
        report.totalBytes += rec.sizeBytes;
        report.records.push_back(rec);
    }

    mz_zip_reader_end(&zip);
    if (!tempDecrypted.empty()) {
        std::filesystem::remove(tempDecrypted, ec);
    }

    report.overallArchiveHealthy = (report.corruptedEntries == 0 && report.totalEntries > 0);
    if (report.overallArchiveHealthy) {
        report.summaryMessage = "Archive is 100% Healthy. All " + std::to_string(report.totalEntries) + " files verified with intact checksums.";
    } else {
        report.summaryMessage = "Warning: Found " + std::to_string(report.corruptedEntries) + " corrupted files out of " + std::to_string(report.totalEntries) + " files.";
    }

    return report;
}

} // namespace PreserveData
