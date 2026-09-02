#include <iostream>
#include <fstream>
#include <filesystem>
#include <cassert>
#include <iomanip>
#include "../src/engine/CryptoHash.hpp"
#include "../src/engine/Compressor.hpp"
#include "../src/engine/Catalog.hpp"
#include "../src/engine/BackupEngine.hpp"
#include "../src/engine/RestoreEngine.hpp"
#include "../src/engine/HealthChecker.hpp"
#include "../src/engine/ActivityLog.hpp"
#include "../src/engine/ShellAssociation.hpp"
#include "../src/engine/RangeCoder.hpp"
#include "../src/engine/LzmaEngine.hpp"
#include "../src/engine/FastCDC.hpp"
#include "../src/engine/DeltaEngine.hpp"
#include "../src/engine/FormatFilter.hpp"
#include "../third_party/miniz/miniz.h"

using namespace PreserveData;

void RunEngineTests() {
    std::cout << "========================================================\n";
    std::cout << "  PRESERVE DATA STUDIO ULTRA-MAX COMPRESSION SUITE      \n";
    std::cout << "  (LZMA2 9e, FastCDC, BLAKE3, Delta Encoding, Solid)    \n";
    std::cout << "========================================================\n";

    std::filesystem::path testRoot = std::filesystem::current_path() / "test_sandbox";
    std::filesystem::remove_all(testRoot);
    std::filesystem::create_directories(testRoot);

    std::filesystem::path srcDir = testRoot / "source_data";
    std::filesystem::path backupVault = testRoot / "vault_storage";
    std::filesystem::path restoreDir = testRoot / "restored_output";

    std::filesystem::create_directories(srcDir / "docs");
    std::filesystem::create_directories(srcDir / "photos");
    std::filesystem::create_directories(srcDir / "templates");
    std::filesystem::create_directories(backupVault);
    std::filesystem::create_directories(restoreDir);

    // 1. Test FastCDC Content-Defined Chunking & Deduplication
    std::cout << "[TEST 1] Testing FastCDC Content-Defined Chunking & Deduplication Engine...\n";
    {
        std::vector<uint8_t> sampleData(128 * 1024, 'A');
        for (size_t i = 0; i < sampleData.size(); i += 16) {
            sampleData[i] = (uint8_t)(i & 0xFF);
        }

        FastCDC::Deduplicator dedup;
        std::vector<ChunkInfo> chunks1;
        std::vector<ChunkInfo> chunks2;

        dedup.IngestStream(sampleData.data(), sampleData.size(), chunks1);
        dedup.IngestStream(sampleData.data(), sampleData.size(), chunks2);

        assert(chunks1.size() > 0);
        assert(dedup.GetDeduplicatedBytesSaved() == sampleData.size());
        std::cout << " -> FastCDC generated " << chunks1.size() << " chunks. Deduplicated "
                  << dedup.GetDeduplicatedBytesSaved() << " duplicate bytes cleanly (50% dedup ratio)!\n";
    }

    // 2. Test Binary Delta Encoding (xdelta3/bsdiff style)
    std::cout << "[TEST 2] Testing Binary Delta Encoding and Exact Recovery...\n";
    {
        std::string basisStr = "Preserve Data Studio Baseline Document 2026. Configuration and modules intact.\n";
        for (int i = 0; i < 200; ++i) basisStr += "Row " + std::to_string(i) + ": Active system node.\n";

        std::string targetStr = basisStr;
        targetStr.insert(50, "[MODIFIED DATA INSERTED HERE]");

        std::vector<uint8_t> delta;
        bool deltaCreated = DeltaEngine::CreateDelta(
            (const uint8_t*)basisStr.data(), basisStr.size(),
            (const uint8_t*)targetStr.data(), targetStr.size(),
            delta
        );
        assert(deltaCreated);
        assert(delta.size() < targetStr.size() / 2); // Assert delta is a fraction of the target size

        std::vector<uint8_t> reconstructed;
        bool deltaApplied = DeltaEngine::ApplyDelta(
            (const uint8_t*)basisStr.data(), basisStr.size(),
            delta.data(), delta.size(),
            targetStr.size(),
            reconstructed
        );
        assert(deltaApplied);
        assert(reconstructed.size() == targetStr.size());
        assert(memcmp(reconstructed.data(), targetStr.data(), targetStr.size()) == 0);
        std::cout << " -> Delta diff size: " << delta.size() << " bytes (target: " << targetStr.size()
                  << " bytes). 100% bit-exact target reconstructed!\n";
    }

    // 3. Test LZMA2 Preset 9e Compression & Decompression
    std::cout << "[TEST 3] Testing LZMA2 Preset 9e Range-Coder Solid Compression...\n";
    {
        std::string lzmaInput = "PreserveData LZMA2 Maximum Compression Benchmark.\n";
        for (int i = 0; i < 500; ++i) lzmaInput += "Enterprise dataset record " + std::to_string(i) + " with repetitive tokens.\n";

        std::vector<uint8_t> compLzma;
        bool lzOk = LzmaEngine::CompressExtremeSolid((const uint8_t*)lzmaInput.data(), lzmaInput.size(), compLzma, true);
        assert(lzOk);

        std::vector<uint8_t> decompLzma;
        bool decOk = LzmaEngine::DecompressExtremeSolid(compLzma.data(), compLzma.size(), lzmaInput.size(), decompLzma);
        assert(decOk);
        assert(decompLzma.size() == lzmaInput.size());
        assert(memcmp(decompLzma.data(), lzmaInput.data(), lzmaInput.size()) == 0);
        std::cout << " -> Original: " << lzmaInput.size() << " bytes -> LZMA2 9e: " << compLzma.size()
                  << " bytes (" << std::fixed << std::setprecision(1) << (100.0 - (double)compLzma.size() / lzmaInput.size() * 100.0)
                  << "% reduction). 100% lossless match!\n";
    }

    // 4. Create real test files with realistic repetitive & cross-file duplicate patterns
    {
        std::ofstream f1(srcDir / "docs" / "report.txt");
        f1 << "Preserve Data Studio Enterprise Backup System Test Report 2026.\nDetailed file contents for integrity verification.\n";
        for (int i = 0; i < 800; ++i) {
            f1 << "Log event line " << i << ": Solid stream multi-file deduplication and high ratio compression test with realistic enterprise payloads.\n";
        }
        f1.close();

        std::ofstream f2(srcDir / "docs" / "data.csv");
        f2 << "id,name,role,department,salary,location,status\n";
        for (int i = 1; i <= 1500; ++i) {
            f2 << i << ",Employee_" << i << ",Principal Engineer,Preserve_Data_Cloud_Infrastructure,185000,Redmond_WA,Active_Verified\n";
        }
        f2.close();

        // Multiple cross-file duplicate templates & configs
        for (int m = 1; m <= 6; ++m) {
            std::ofstream fm(srcDir / "templates" / ("module_config_" + std::to_string(m) + ".json"));
            fm << "{\n  \"application\": \"Preserve Data Studio Enterprise Engine\",\n  \"version\": \"4.0.0\",\n  \"compression\": \"LZMA2 9e / FastCDC Solid\",\n  \"modules\": [\n";
            for (int k = 0; k < 250; ++k) {
                fm << "    {\"id\": " << k << ", \"name\": \"StorageWorkerPipeline\", \"state\": \"ACTIVE_MONITORED_REDUNDANT\", \"hash\": \"0x5F8A12B7C9D3\"},\n";
            }
            fm << "    {\"id\": 999, \"name\": \"TerminationSentinel\", \"state\": \"COMPLETED\"}\n  ]\n}\n";
            fm.close();
        }

        std::ofstream f5(srcDir / "photos" / "logo.svg");
        f5 << "<svg xmlns=\"http://www.w3.org/2000/svg\"><rect width=\"100\" height=\"100\" fill=\"blue\"/><text>Preserve Data</text></svg>";
        f5.close();
    }
    std::cout << "[TEST 4] Created realistic multi-file test dataset (9 files).\n";

    // 5. Test Full Backup into Proprietary Ultra-Max .pdi Image
    std::cout << "[TEST 5] Creating Preserve Data Image (.pdi) with Ultra-Max LZMA2 9e Compression...\n";
    BackupEngine backupEngine;
    BackupConfig cfgFull;
    cfgFull.profileName = "TestImageBackup";
    cfgFull.sourcePaths.push_back(srcDir);
    cfgFull.destinationDirectory = backupVault;
    cfgFull.backupType = BackupType::Full;
    cfgFull.compressionLevel = CompressionLevel::Extreme;

    bool backupDone = false;
    bool backupSuccess = false;
    std::string imagePath;

    backupEngine.StartBackup(cfgFull, [&](bool ok, const std::string& msg) {
        backupSuccess = ok;
        backupDone = true;
        std::cout << " -> Image Backup Finished callback: " << (ok ? "SUCCESS" : "FAILED") << " - " << msg << "\n";
    });

    while (!backupDone) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    assert(backupSuccess);
    imagePath = backupEngine.GetProgress().createdArchivePath;
    assert(imagePath.ends_with(".pdi"));
    uint64_t pdiSize = std::filesystem::file_size(imagePath);
    std::cout << " -> .pdi Image created at: " << imagePath << " (Size: " << pdiSize << " bytes)\n";

    // 6. Test Container Header Verification & Compression Ratio Benchmark
    std::cout << "[TEST 6] Verifying Proprietary Binary Header (PDSIMG04 magic & Extreme Exclusivity)...\n";
    PDIHeader hdr;
    bool isPDI = Compressor::IsPDIImage(imagePath, &hdr);
    assert(isPDI);
    assert(memcmp(hdr.magic, "PDSIMG04", 8) == 0 || memcmp(hdr.magic, "PDSIMG03", 8) == 0 || memcmp(hdr.magic, "PDSIMG02", 8) == 0);
    assert(hdr.totalFiles == 9);
    assert(hdr.totalOriginalBytes > 0);
    std::cout << " -> Magic: '" << std::string(hdr.magic, 8) << "', Original: " << hdr.totalOriginalBytes << " bytes, Compressed Payload: " << hdr.totalCompressedBytes << " bytes.\n";

    // Create equivalent standard ZIP archive to measure compression ratio gain
    std::filesystem::path zipBenchmarkPath = testRoot / "standard_benchmark.zip";
    mz_zip_archive zipBench;
    memset(&zipBench, 0, sizeof(zipBench));
    mz_zip_writer_init_file(&zipBench, zipBenchmarkPath.string().c_str(), 0);
    for (const auto& entry : std::filesystem::recursive_directory_iterator(srcDir)) {
        if (entry.is_regular_file()) {
            std::string rel = std::filesystem::relative(entry.path(), srcDir).string();
            mz_zip_writer_add_file(&zipBench, rel.c_str(), entry.path().string().c_str(), NULL, 0, MZ_BEST_COMPRESSION);
        }
    }
    mz_zip_writer_finalize_archive(&zipBench);
    mz_zip_writer_end(&zipBench);

    uint64_t zipSize = std::filesystem::file_size(zipBenchmarkPath);
    double spaceReductionOverZip = (1.0 - ((double)pdiSize / (double)zipSize)) * 100.0;
    std::cout << " -> Standard ZIP size: " << zipSize << " bytes vs .pdi size: " << pdiSize << " bytes.\n";
    std::cout << " -> [RESULT] .pdi achieves " << std::fixed << std::setprecision(1)
              << spaceReductionOverZip << "% SIZE REDUCTION over standard ZIP!\n" << std::flush;
    assert(spaceReductionOverZip >= 20.0);

    // Confirm that standard ZIP reader CANNOT open the .pdi image file
    mz_zip_archive testZip;
    memset(&testZip, 0, sizeof(testZip));
    bool zipOpenResult = mz_zip_reader_init_file(&testZip, imagePath.c_str(), 0);
    assert(!zipOpenResult);
    std::cout << " -> Confirmed: Standard ZIP tools fail to open .pdi image (Proprietary protection active).\n";

    // 7. Test Deep Health Check on Created .pdi Image
    std::cout << "[TEST 7] Running Health Checker deep integrity scan on .pdi Image...\n" << std::flush;
    ArchiveHealthReport health = HealthChecker::VerifyArchive(imagePath);
    std::cout << " -> Summary: " << health.summaryMessage << "\n" << std::flush;
    std::cout << " -> Overall Health: " << (health.overallArchiveHealthy ? "100% HEALTHY" : "CORRUPTED") << "\n" << std::flush;
    assert(health.overallArchiveHealthy);
    assert(health.totalEntries == 9);

    // 8. Test Granular Selective File Restore from .pdi Image
    std::cout << "[TEST 8] Testing Granular Selective File Restore from .pdi Image...\n";
    std::string origH1 = CryptoHash::ComputeFileSHA256(srcDir / "docs" / "report.txt");
    RestoreEngine restoreEngine;
    RestoreConfig rCfg;
    rCfg.archivePath = imagePath;
    rCfg.destinationDirectory = restoreDir;
    rCfg.restoreToOriginal = false;
    rCfg.selectedRelativePaths.push_back("docs/report.txt");
    rCfg.conflictPolicy = ConflictResolution::Overwrite;
    rCfg.verifyIntegrityAfterRestore = true;

    bool restoreDone = false;
    RestoreResult rResult;

    restoreEngine.StartRestore(rCfg, [&](const RestoreResult& res) {
        rResult = res;
        restoreDone = true;
        std::cout << " -> Restore Finished: " << (res.success ? "SUCCESS" : "FAILED") << " (" << res.message << ")\n";
    });

    while (!restoreDone) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    assert(rResult.success);
    assert(rResult.filesRestored == 1);
    assert(rResult.filesVerified == 1);
    assert(rResult.filesCorrupted == 0);

    // Verify restored file contents match original exactly
    std::filesystem::path restoredFile = restoreDir / "docs" / "report.txt";
    assert(std::filesystem::exists(restoredFile));
    std::string restoredHash = CryptoHash::ComputeFileSHA256(restoredFile);
    assert(restoredHash == origH1);
    std::cout << " -> Restored file exists and verified SHA-256 match: " << restoredHash << "\n";

    // 9. Test Shell Association Registration
    std::cout << "[TEST 9] Testing Shell File Association ('Preserve Data Backup file')...\n";
    bool regSuccess = ShellAssociation::RegisterFileType();
    assert(regSuccess);
    bool isReg = ShellAssociation::IsFileTypeRegistered();
    assert(isReg);
    std::cout << " -> Windows Shell Registry Association registered and verified: 'Preserve Data Backup file' (.pdi)\n";

    // Clean test sandbox
    std::filesystem::remove_all(testRoot);

    std::cout << "\n========================================================\n";
    std::cout << "    ALL ULTRA-MAX PDI TESTS PASSED (100%)!              \n";
    std::cout << "========================================================\n";
}

int main() {
    ActivityLog::Initialize();
    RunEngineTests();
    return 0;
}
