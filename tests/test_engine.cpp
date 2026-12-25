#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif
#include <iostream>
#include <fstream>
#include <filesystem>
#include <cassert>
#include <iomanip>
#include <cstring>
#include "../src/engine/CryptoHash.hpp"
#include "../src/engine/Compressor.hpp"
#include "../src/engine/Catalog.hpp"
#include "../src/engine/BackupEngine.hpp"
#include "../src/engine/RestoreEngine.hpp"
#include "../src/engine/HealthChecker.hpp"
#include "../src/engine/ActivityLog.hpp"
#include "../src/engine/ShellAssociation.hpp"
#include "../src/engine/SystemTools.hpp"
#include "../src/engine/SystemImageEngine.hpp"
#include "../src/engine/AppSettings.hpp"
#include "../src/engine/TaskScheduler.hpp"
#include "../src/engine/ExtData.hpp"
#include "../src/engine/RangeCoder.hpp"
#include "../src/engine/LzmaEngine.hpp"
#include "../src/engine/FastCDC.hpp"
#include "../src/engine/DeltaEngine.hpp"
#include "../src/engine/FormatFilter.hpp"
#include "../third_party/miniz/miniz.h"

using namespace PreserveData;

#define PDS_CHECK(cond) do { \
    if (!(cond)) { \
        std::cerr << "\n[TEST FAILURE] Condition failed at line " << __LINE__ << ": " #cond "\n" << std::flush; \
        std::exit(2); \
    } \
} while (0)

#undef assert
#define assert(cond) PDS_CHECK(cond)

static void RunCoreTests(const std::filesystem::path& testRoot, const std::filesystem::path& srcDir) {
    std::cout << "========================================================\n";
    std::cout << "  PRESERVE DATA STUDIO ULTRA-MAX COMPRESSION SUITE      \n";
    std::cout << "  (LZMA2 9e, FastCDC, BLAKE3, Delta Encoding, Solid)    \n";
    std::cout << "========================================================\n";

    std::filesystem::remove_all(testRoot);
    std::filesystem::create_directories(testRoot);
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
    assert(memcmp(hdr.magic, "PDSIMG05", 8) == 0 || memcmp(hdr.magic, "PDSIMG04", 8) == 0 || memcmp(hdr.magic, "PDSIMG03", 8) == 0 || memcmp(hdr.magic, "PDSIMG02", 8) == 0);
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
#ifdef __APPLE__
    {
        const bool hasInstalledBundle = !ShellAssociation::FindInstalledAppExecutable().empty();
        bool regSuccess = ShellAssociation::RegisterFileType();
        bool isReg = ShellAssociation::IsFileTypeRegistered();
        assert(regSuccess == hasInstalledBundle);
        assert(isReg == hasInstalledBundle);
        if (hasInstalledBundle) {
            std::cout << " -> macOS app bundle association verified (.pdi)\n";
        } else {
            std::cout << " -> Skipped macOS runtime registration check (declared via Info.plist; no installed .app bundle on CI runner)\n";
        }
    }
#else
    bool regSuccess = ShellAssociation::RegisterFileType();
    assert(regSuccess);
    bool isReg = ShellAssociation::IsFileTypeRegistered();
    assert(isReg);
    std::cout << " -> Shell File Association registered and verified: 'Preserve Data Backup file' (.pdi)\n";
#endif

    // 10. Test FormatFilter BCJ 25-bit Bijective Filter on boundary bytes
    std::cout << "[TEST 10] Testing FormatFilter BCJ 25-bit bijective transform round-trip...\n";
    {
        std::vector<uint8_t> binOrig(65536, 0x90);
        for (size_t i = 0; i + 5 < binOrig.size(); i += 17) {
            binOrig[i] = (i % 2 == 0) ? 0xE8 : 0xE9;
            binOrig[i + 1] = static_cast<uint8_t>(i);
            binOrig[i + 2] = 0xFF;
            binOrig[i + 3] = 0xFE;
            binOrig[i + 4] = (i % 3 == 0) ? 0x00 : ((i % 3 == 1) ? 0xFF : 0x42);
        }
        std::vector<uint8_t> binCopy = binOrig;
        FormatFilter::ApplyBCJFilter(binCopy.data(), binCopy.size());
        FormatFilter::RevertBCJFilter(binCopy.data(), binCopy.size());
        assert(binCopy == binOrig);
        std::cout << " -> BCJ Filter round-trip is 100% bit-exact across 0x00/0xFF/arbitrary bytes!\n";
    }
}

static void RunTierAndEncryptionTests(const std::filesystem::path& testRoot, const std::filesystem::path& srcDir) {

    // 11. Test all 5 Compression Levels (Store, Fast, Standard, Maximum, Extreme)
    std::cout << "[TEST 11] Benchmarking & validating all 5 compression levels (PDSIMG05)...\n";
    {
        // Add a dummy binary + media file to test FormatFilter routing
        std::vector<uint8_t> dummyExe(128 * 1024, 0x90);
        for (size_t i = 0; i + 5 < dummyExe.size(); i += 11) {
            dummyExe[i] = 0xE8;
            dummyExe[i + 1] = 0x10;
            dummyExe[i + 4] = 0x00;
        }
        std::ofstream fExe(srcDir / "app_worker.exe", std::ios::binary);
        fExe.write(reinterpret_cast<const char*>(dummyExe.data()), dummyExe.size());
        fExe.close();

        std::vector<uint8_t> dummyJpg(64 * 1024);
        uint32_t seed = 0xABCDEF01u;
        for (auto& b : dummyJpg) { seed = seed * 1664525u + 1013904223u; b = static_cast<uint8_t>(seed >> 24); }
        std::ofstream fJpg(srcDir / "photos" / "snapshot.jpg", std::ios::binary);
        fJpg.write(reinterpret_cast<const char*>(dummyJpg.data()), dummyJpg.size());
        fJpg.close();

        const CompressionLevel levels[5] = {
            CompressionLevel::Store,
            CompressionLevel::Fast,
            CompressionLevel::Standard,
            CompressionLevel::Maximum,
            CompressionLevel::Extreme
        };
        const char* names[5] = {"Store", "Fast", "Standard", "Maximum", "Extreme"};
        uint64_t sizes[5]{};

        std::string origReportHash = CryptoHash::ComputeFileSHA256(srcDir / "docs" / "report.txt");
        std::string origJpgHash = CryptoHash::ComputeFileSHA256(srcDir / "photos" / "snapshot.jpg");

        for (int li = 0; li < 5; ++li) {
            std::filesystem::path lvlVault = testRoot / ("vault_lvl_" + std::to_string(li));
            std::filesystem::path lvlOut = testRoot / ("restore_lvl_" + std::to_string(li));
            std::filesystem::create_directories(lvlVault);
            std::filesystem::create_directories(lvlOut);

            BackupConfig bCfg;
            bCfg.profileName = std::string("LevelTest_") + names[li];
            bCfg.sourcePaths.push_back(srcDir);
            bCfg.destinationDirectory = lvlVault;
            bCfg.backupType = BackupType::Full;
            bCfg.compressionLevel = levels[li];

            BackupEngine bEng;
            bool bDone = false, bOk = false;
            bEng.StartBackup(bCfg, [&](bool ok, const std::string&) { bOk = ok; bDone = true; });
            while (!bDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
            assert(bOk);

            std::string arch = bEng.GetProgress().createdArchivePath;
            sizes[li] = std::filesystem::file_size(arch);
            std::cout << "    [" << names[li] << "] Archive size: " << sizes[li] << " bytes\n";

            ArchiveHealthReport hRep = HealthChecker::VerifyArchive(arch);
            assert(hRep.overallArchiveHealthy);
            assert(hRep.totalEntries == 11);

            RestoreConfig rrCfg;
            rrCfg.archivePath = arch;
            rrCfg.destinationDirectory = lvlOut;
            rrCfg.verifyIntegrityAfterRestore = true;

            RestoreEngine rEng;
            bool rDone = false;
            RestoreResult rRes;
            rEng.StartRestore(rrCfg, [&](const RestoreResult& r) { rRes = r; rDone = true; });
            while (!rDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
            assert(rRes.success);
            assert(rRes.filesRestored == 11);
            assert(rRes.filesVerified == 11);
            assert(CryptoHash::ComputeFileSHA256(lvlOut / "docs" / "report.txt") == origReportHash);
            assert(CryptoHash::ComputeFileSHA256(lvlOut / "photos" / "snapshot.jpg") == origJpgHash);
        }

        // Compressed levels must shrink below Store, and Extreme must be <= Fast & Standard
        assert(sizes[1] < sizes[0]);
        assert(sizes[2] < sizes[0]);
        assert(sizes[3] < sizes[0]);
        assert(sizes[4] <= sizes[2]);
        assert(sizes[4] <= sizes[1]);
    }

    // 12. Test Streaming Chunked PDCRYPT02 Encryption, Health Check & Selective Restore
    std::cout << "[TEST 12] Testing streaming chunked PDCRYPT02 AES-256-CBC + HMAC-SHA256 encryption...\n";
    {
        std::filesystem::path encVault = testRoot / "vault_enc";
        std::filesystem::path encRestore = testRoot / "restore_enc";
        std::filesystem::create_directories(encVault);
        std::filesystem::create_directories(encRestore);

        BackupConfig eCfg;
        eCfg.profileName = "EncryptedStreamingTest";
        eCfg.sourcePaths.push_back(srcDir);
        eCfg.destinationDirectory = encVault;
        eCfg.compressionLevel = CompressionLevel::Standard;
        eCfg.enableEncryption = true;
        eCfg.encryptionPassword = "CorrectHorseBatteryStaple!2026";

        BackupEngine eEng;
        bool bDone = false, bOk = false;
        eEng.StartBackup(eCfg, [&](bool ok, const std::string&) { bOk = ok; bDone = true; });
        while (!bDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(bOk);

        std::string encArch = eEng.GetProgress().createdArchivePath;
        assert(CryptoHash::DetectEncryptionFormat(encArch) == EncryptedFormat::ChunkedV2);

        // Wrong password must fail cleanly
        ArchiveHealthReport badHealth = HealthChecker::VerifyArchive(encArch, "WrongPassword");
        assert(!badHealth.overallArchiveHealthy);

        // Correct password passes deep verification
        ArchiveHealthReport goodHealth = HealthChecker::VerifyArchive(encArch, eCfg.encryptionPassword);
        assert(goodHealth.overallArchiveHealthy);
        assert(goodHealth.totalEntries == 11);

        // Selective restore from encrypted PDCRYPT02
        RestoreConfig erCfg;
        erCfg.archivePath = encArch;
        erCfg.destinationDirectory = encRestore;
        erCfg.selectedRelativePaths = {"docs/data.csv"};
        erCfg.verifyIntegrityAfterRestore = true;
        erCfg.encryptionPassword = eCfg.encryptionPassword;

        RestoreEngine rEng;
        bool rDone = false;
        RestoreResult erRes;
        rEng.StartRestore(erCfg, [&](const RestoreResult& r) { erRes = r; rDone = true; });
        while (!rDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(erRes.success);
        assert(erRes.filesRestored == 1);
        assert(erRes.filesVerified == 1);
        assert(CryptoHash::ComputeFileSHA256(encRestore / "docs" / "data.csv") ==
               CryptoHash::ComputeFileSHA256(srcDir / "docs" / "data.csv"));

        // 13. Test Conflict Policies (Skip and KeepBothWithTimestamp)
        erCfg.conflictPolicy = ConflictResolution::Skip;
        rDone = false;
        rEng.StartRestore(erCfg, [&](const RestoreResult& r) { erRes = r; rDone = true; });
        while (!rDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(erRes.filesSkipped == 1);
        assert(erRes.filesRestored == 0);

        erCfg.conflictPolicy = ConflictResolution::KeepBothWithTimestamp;
        rDone = false;
        rEng.StartRestore(erCfg, [&](const RestoreResult& r) { erRes = r; rDone = true; });
        while (!rDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(erRes.success);
        assert(erRes.filesRestored == 1);
        std::cout << " -> Streaming PDCRYPT02 + selective restore + conflict policies verified!\n";
    }

    // 14. Test Incremental & Differential Chains, Parent Discovery, Verification, and Full Restore
    std::cout << "[TEST 14] Testing Incremental/Differential parent chaining & restoration...\n";
    {
        std::filesystem::path chainSrc = testRoot / "chain_src";
        std::filesystem::path chainVault = testRoot / "chain_vault";
        std::filesystem::path chainOut = testRoot / "chain_restore";
        std::filesystem::create_directories(chainSrc / "sub");
        std::filesystem::create_directories(chainVault);
        std::filesystem::create_directories(chainOut);

        {
            std::ofstream f1(chainSrc / "base.txt", std::ios::binary);
            std::ofstream f2(chainSrc / "sub" / "keep.txt", std::ios::binary);
            for (int i = 0; i < 200; ++i) {
                f1 << "BASE_V1_LINE_" << i << "_PAYLOAD\n";
                f2 << "UNCHANGED_PARENT_FILE_" << i << "_DATA\n";
            }
        }
        std::string origKeepHash = CryptoHash::ComputeFileSHA256(chainSrc / "sub" / "keep.txt");

        // Full Baseline
        BackupConfig fCfg;
        fCfg.profileName = "ChainProfile";
        fCfg.sourcePaths = {chainSrc};
        fCfg.destinationDirectory = chainVault;
        fCfg.backupType = BackupType::Full;
        fCfg.compressionLevel = CompressionLevel::Fast;

        BackupEngine bEng;
        bool bDone = false, bOk = false;
        bEng.StartBackup(fCfg, [&](bool ok, const std::string&) { bOk = ok; bDone = true; });
        while (!bDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(bOk);
        std::filesystem::path fullArch = Utf8ToPath(bEng.GetProgress().createdArchivePath);

        // Create a dummy archive from another profile to ensure FindParentBackupArchive filters by profileName
        BackupConfig otherCfg = fCfg;
        otherCfg.profileName = "OtherProfile";
        bDone = false; bOk = false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1100));
        bEng.StartBackup(otherCfg, [&](bool ok, const std::string&) { bOk = ok; bDone = true; });
        while (!bDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(bOk);

        // Modify base.txt & add added_inc1.txt; sub/keep.txt remains unmodified
        {
            std::ofstream f1(chainSrc / "base.txt", std::ios::binary);
            std::ofstream f3(chainSrc / "added_inc1.txt", std::ios::binary);
            for (int i = 0; i < 260; ++i) {
                f1 << "BASE_V2_MODIFIED_LINE_" << i << "_PAYLOAD\n";
            }
            for (int i = 0; i < 80; ++i) {
                f3 << "INC1_ADDED_CONTENT_" << i << "\n";
            }
        }
        std::string v2BaseHash = CryptoHash::ComputeFileSHA256(chainSrc / "base.txt");
        std::string inc1AddedHash = CryptoHash::ComputeFileSHA256(chainSrc / "added_inc1.txt");

        std::filesystem::path foundIncParent = Catalog::FindParentBackupArchive(chainVault, "ChainProfile", BackupType::Incremental);
        assert(std::filesystem::weakly_canonical(foundIncParent) == std::filesystem::weakly_canonical(fullArch));

        BackupConfig inc1Cfg = fCfg;
        inc1Cfg.backupType = BackupType::Incremental;
        inc1Cfg.parentBackupArchivePath = foundIncParent;
        bDone = false; bOk = false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1100));
        bEng.StartBackup(inc1Cfg, [&](bool ok, const std::string&) { bOk = ok; bDone = true; });
        while (!bDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(bOk);
        std::filesystem::path inc1Arch = Utf8ToPath(bEng.GetProgress().createdArchivePath);

        // Verify Differential picks FULL baseline even after Incremental 1 exists, while Incremental picks inc1Arch
        assert(std::filesystem::weakly_canonical(Catalog::FindParentBackupArchive(chainVault, "ChainProfile", BackupType::Differential)) ==
               std::filesystem::weakly_canonical(fullArch));
        assert(std::filesystem::weakly_canonical(Catalog::FindParentBackupArchive(chainVault, "ChainProfile", BackupType::Incremental)) ==
               std::filesystem::weakly_canonical(inc1Arch));

        // Add added_inc2.txt; sub/keep.txt and added_inc1.txt are carried from parent chain
        {
            std::ofstream f4(chainSrc / "added_inc2.txt", std::ios::binary);
            for (int i = 0; i < 60; ++i) f4 << "INC2_NEW_FILE_" << i << "\n";
        }
        std::string inc2AddedHash = CryptoHash::ComputeFileSHA256(chainSrc / "added_inc2.txt");

        BackupConfig inc2Cfg = fCfg;
        inc2Cfg.backupType = BackupType::Incremental;
        inc2Cfg.parentBackupArchivePath = inc1Arch;
        bDone = false; bOk = false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1100));
        bEng.StartBackup(inc2Cfg, [&](bool ok, const std::string&) { bOk = ok; bDone = true; });
        while (!bDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(bOk);
        std::filesystem::path inc2Arch = Utf8ToPath(bEng.GetProgress().createdArchivePath);

        // Health Check must verify carried-over parent files via chain
        ArchiveHealthReport chainHealth = HealthChecker::VerifyArchive(inc2Arch);
        assert(chainHealth.overallArchiveHealthy);
        assert(chainHealth.totalEntries == 4);
        assert(chainHealth.corruptedEntries == 0);

        // Full Restore of Incremental 2 must restore ALL 4 intact files across full + inc1 + inc2
        RestoreConfig crCfg;
        crCfg.archivePath = inc2Arch;
        crCfg.destinationDirectory = chainOut;
        crCfg.verifyIntegrityAfterRestore = true;

        RestoreEngine rEng;
        bool rDone = false;
        RestoreResult crRes;
        rEng.StartRestore(crCfg, [&](const RestoreResult& r) { crRes = r; rDone = true; });
        while (!rDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(crRes.success);
        assert(crRes.filesRestored == 4);
        assert(crRes.filesVerified == 4);
        assert(crRes.filesCorrupted == 0);
        assert(CryptoHash::ComputeFileSHA256(chainOut / "sub" / "keep.txt") == origKeepHash);
        assert(CryptoHash::ComputeFileSHA256(chainOut / "base.txt") == v2BaseHash);
        assert(CryptoHash::ComputeFileSHA256(chainOut / "added_inc1.txt") == inc1AddedHash);
        assert(CryptoHash::ComputeFileSHA256(chainOut / "added_inc2.txt") == inc2AddedHash);
        std::cout << " -> Incremental/Differential chain resolve, health check, and restore passed!\n";
    }

    // 15. Test Windows Unicode Paths, Whole-Segment Exclusions, and Multi-Root Restore-To-Original
    std::cout << "[TEST 15] Testing UTF-8 Unicode paths, segment exclusions, and multi-root restoreToOriginal...\n";
    {
        std::filesystem::path rootA = testRoot / "multi_roots" / "RootA";
        std::filesystem::path rootB = testRoot / "multi_roots" / "RootB";
        std::filesystem::path uniVault = testRoot / "vault_unicode";
        std::filesystem::create_directories(rootA / ".git");
        std::filesystem::create_directories(rootB / "sub");
        std::filesystem::create_directories(uniVault);

        std::filesystem::path uniFile = rootA / Utf8ToPath("caf\xC3\xA9_\xE6\x97\xA5\xE6\x9C\xAC.txt");
        std::filesystem::path substringSafe = rootA / "digital_notes.txt";
        std::filesystem::path gitExcluded = rootA / ".git" / "config";
        std::filesystem::path rootBFile = rootB / "sub" / "asset.txt";

        {
            std::ofstream u(uniFile, std::ios::binary); u << "Unicode path content 1234567890!";
            std::ofstream s(substringSafe, std::ios::binary); s << "Must NOT be excluded by .git!";
            std::ofstream g(gitExcluded, std::ios::binary); g << "Should be excluded";
            std::ofstream b(rootBFile, std::ios::binary); b << "RootB asset data payload";
        }
        std::string uniHash = CryptoHash::ComputeFileSHA256(uniFile);
        std::string safeHash = CryptoHash::ComputeFileSHA256(substringSafe);
        std::string rootBHash = CryptoHash::ComputeFileSHA256(rootBFile);

        BackupConfig mCfg;
        mCfg.profileName = "UnicodeMultiRoot";
        mCfg.sourcePaths = {rootA, rootB};
        mCfg.destinationDirectory = uniVault;
        mCfg.excludePatterns = {".git", "*.tmp"};
        mCfg.compressionLevel = CompressionLevel::Fast;

        BackupEngine mEng;
        bool bDone = false, bOk = false;
        mEng.StartBackup(mCfg, [&](bool ok, const std::string&) { bOk = ok; bDone = true; });
        while (!bDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(bOk);

        std::filesystem::path uniArch = Utf8ToPath(mEng.GetProgress().createdArchivePath);
        std::string manJson;
        assert(Compressor::ReadManifestFromArchive(uniArch, manJson));
        BackupManifest uniMan;
        assert(Catalog::FromJson(manJson, uniMan));
        assert(uniMan.files.size() == 3); // digital_notes.txt, unicode file, RootB/sub/asset.txt (.git/config excluded)

        // Delete originals and test per-file restoreToOriginal across BOTH roots
        std::filesystem::remove(uniFile);
        std::filesystem::remove(substringSafe);
        std::filesystem::remove(rootBFile);
        assert(!std::filesystem::exists(uniFile));
        assert(!std::filesystem::exists(rootBFile));

        RestoreConfig mrCfg;
        mrCfg.archivePath = uniArch;
        mrCfg.restoreToOriginal = true;
        mrCfg.verifyIntegrityAfterRestore = true;

        RestoreEngine rEng;
        bool rDone = false;
        RestoreResult mrRes;
        rEng.StartRestore(mrCfg, [&](const RestoreResult& r) { mrRes = r; rDone = true; });
        while (!rDone) std::this_thread::sleep_for(std::chrono::milliseconds(15));
        assert(mrRes.success);
        assert(mrRes.filesRestored == 3);
        assert(mrRes.filesVerified == 3);
        assert(CryptoHash::ComputeFileSHA256(uniFile) == uniHash);
        assert(CryptoHash::ComputeFileSHA256(substringSafe) == safeHash);
        assert(CryptoHash::ComputeFileSHA256(rootBFile) == rootBHash);
        std::cout << " -> UTF-8 Unicode paths, segment exclusions, and multi-root restoreToOriginal passed!\n";
    }

    // 16. Test Fast Native Backup Estimator (Win32 FindFirstFileExW + Micro-Sampling + 5-Level Curve)
    std::cout << "[TEST 16] Testing fast Backup Estimator (size, time, exclusions, 5-level matrix)...\n";
    {
        std::filesystem::path estSrc = testRoot / "est_src";
        std::filesystem::path estVault = testRoot / "est_vault";
        std::filesystem::create_directories(estSrc / ".git");
        std::filesystem::create_directories(estVault);

        {
            std::ofstream txt(estSrc / "app.log", std::ios::binary);
            for (int i = 0; i < 4000; ++i) {
                txt << "2026-12-04T20:30:00Z INFO Pipeline worker chunk heartbeat OK index=" << i << "\n";
            }
            std::ofstream media(estSrc / "clip.mp4", std::ios::binary);
            uint32_t prng = 0x12345678u;
            std::vector<uint8_t> noise(100 * 1024);
            for (auto& b : noise) {
                prng = prng * 1664525u + 1013904223u;
                b = static_cast<uint8_t>(prng >> 24);
            }
            media.write(reinterpret_cast<const char*>(noise.data()), static_cast<std::streamsize>(noise.size()));
            std::ofstream ign(estSrc / ".git" / "config", std::ios::binary);
            ign << "[core]\n";
        }

        Catalog::BackupEstimateConfig eCfg;
        eCfg.sourcePaths = {estSrc};
        eCfg.destinationDirectory = estVault;
        eCfg.excludePatterns = {".git", "*.tmp"};
        eCfg.backupType = BackupType::Full;
        eCfg.selectedCompressionLevel = 4;

        Catalog::BackupEstimateReport rep = Catalog::EstimateBackup(eCfg);
        assert(rep.valid && !rep.cancelled);
        assert(rep.totalFiles == 2); // app.log + clip.mp4 (.git/config excluded)
        assert(rep.textBytes > 100000);
        assert(rep.mediaBytes == 100 * 1024);
        assert(rep.sampleFilesTested >= 1);
        assert(rep.levels.size() == 5);
        assert(rep.levels[4].estimatedCompressedBytes <= rep.levels[2].estimatedCompressedBytes);
        assert(rep.levels[2].estimatedCompressedBytes <= rep.levels[0].estimatedCompressedBytes);
        assert(rep.levels[4].estimatedBackupSec >= rep.levels[1].estimatedBackupSec);
        assert(rep.levels[4].estimatedRamMb <= 200);
        assert(rep.destSpaceKnown);
        std::cout << " -> Estimator scanned 2 files in " << rep.scanElapsedMs
                  << " ms (L1=" << rep.levels[1].estimatedCompressedBytes
                  << "B, L4=" << rep.levels[4].estimatedCompressedBytes << "B, RAM="
                  << rep.levels[4].estimatedRamMb << "MB)!\n";
    }

    // 17. Test Accurate Active Elapsed Time, Pause Freeze & Worker Pause/Resume
    std::cout << "[TEST 17] Testing TaskProgress pause freeze & multi-core pause/resume...\n";
    {
        TaskProgress tp;
        tp.Reset();
        tp.isRunning = true;
        tp.speedMBs = 42.5;
        std::this_thread::sleep_for(std::chrono::milliseconds(160));
        tp.TogglePause();
        assert(tp.isPaused.load());
        int64_t pausedElapsed1 = tp.GetActiveElapsedMs();
        double frozenSpd = tp.frozenSpeedMBs.load();
        assert(pausedElapsed1 >= 120);
        assert(frozenSpd > 42.0 && frozenSpd < 43.0);

        // Must remain completely frozen while paused across sleep
        std::this_thread::sleep_for(std::chrono::milliseconds(280));
        int64_t pausedElapsed2 = tp.GetActiveElapsedMs();
        assert(pausedElapsed2 == pausedElapsed1);

        // Resuming excludes paused duration from active elapsed time
        tp.TogglePause();
        assert(!tp.isPaused.load());
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        int64_t resumedElapsed = tp.GetActiveElapsedMs();
        assert(resumedElapsed >= pausedElapsed1 + 60);
        assert(resumedElapsed < pausedElapsed1 + 260);
        tp.isRunning = false;

        // End-to-end BackupEngine Pause & Resume on Extreme workload
        std::filesystem::path pSrc = testRoot / "pause_src";
        std::filesystem::path pVault = testRoot / "pause_vault";
        std::filesystem::create_directories(pSrc);
        std::filesystem::create_directories(pVault);
        {
            std::ofstream bf(pSrc / "heavy.dat", std::ios::binary);
            std::vector<uint8_t> buf(2 * 1024 * 1024);
            uint32_t x = 0xCAFEBABEu;
            for (size_t i = 0; i < buf.size(); ++i) {
                x = x * 1664525u + 1013904223u;
                buf[i] = static_cast<uint8_t>((i & 31) ? (x & 0x3F) : (x >> 24));
            }
            bf.write(reinterpret_cast<const char*>(buf.data()), static_cast<std::streamsize>(buf.size()));
        }

        BackupConfig pCfg;
        pCfg.profileName = "PauseTest";
        pCfg.sourcePaths = {pSrc};
        pCfg.destinationDirectory = pVault;
        pCfg.compressionLevel = CompressionLevel::Extreme;

        BackupEngine pEng;
        std::atomic<bool> done{false}, ok{false};
        pEng.StartBackup(pCfg, [&](bool s, const std::string&) { ok = s; done = true; });
        std::this_thread::sleep_for(std::chrono::milliseconds(90));
        if (!done.load()) {
            pEng.TogglePause();
            if (pEng.GetProgress().isPaused.load()) {
                int64_t elA = pEng.GetProgress().GetActiveElapsedMs();
                std::this_thread::sleep_for(std::chrono::milliseconds(200));
                int64_t elB = pEng.GetProgress().GetActiveElapsedMs();
                assert(elA == elB);
                pEng.TogglePause();
            }
        }
        while (!done.load()) std::this_thread::sleep_for(std::chrono::milliseconds(20));
        assert(ok.load());
        std::cout << " -> TaskProgress pause freeze & worker resume passed!\n";
    }
}

static void RunSealTests(const std::filesystem::path& testRoot) {

    // 18. Test Exclusive PDSEAL01 Container Sealing, External Config (ExtData), & Missing-App Prompt
    std::cout << "[TEST 18] Testing exclusive PDSEAL01 sealing, ExtData config, & not-installed prompt...\n";
    {
        std::filesystem::path sealSrc = testRoot / "seal_src";
        std::filesystem::path sealVault = testRoot / "seal_vault";
        std::filesystem::path sealRestore = testRoot / "seal_restore";
        std::filesystem::create_directories(sealSrc);
        std::filesystem::create_directories(sealVault);
        std::filesystem::create_directories(sealRestore);

        std::string secretMarker = "EXCLUSIVE_MARKER_SECRET_DATA_998877";
        std::string payloadContent;
        for (int i = 0; i < 64; ++i) {
            payloadContent += secretMarker + "_LINE_" + std::to_string(i) + "\n";
        }
        {
            std::ofstream sf(sealSrc / "secret_payload.txt", std::ios::binary);
            sf.write(payloadContent.data(), static_cast<std::streamsize>(payloadContent.size()));
        }

        auto verifyExclusiveArchive = [&](CompressionLevel lvl, const char* profName) {
            std::filesystem::path subVault = sealVault / profName;
            std::filesystem::path subOut = sealRestore / profName;
            std::filesystem::create_directories(subVault);
            std::filesystem::create_directories(subOut);

            BackupConfig cfg;
            cfg.profileName = profName;
            cfg.sourcePaths = {sealSrc};
            cfg.destinationDirectory = subVault;
            cfg.compressionLevel = lvl;
            cfg.enableEncryption = false;

            BackupEngine bEng;
            std::atomic<bool> done{false}, ok{false};
            std::string msg;
            bEng.StartBackup(cfg, [&](bool s, const std::string& m) { ok = s; msg = m; done = true; });
            while (!done.load()) std::this_thread::sleep_for(std::chrono::milliseconds(15));
            assert(ok.load());

            std::filesystem::path pdiPath;
            for (const auto& entry : std::filesystem::directory_iterator(subVault)) {
                if (entry.path().extension() == ".pdi") {
                    pdiPath = entry.path();
                    break;
                }
            }
            assert(!pdiPath.empty());
            assert(Compressor::IsPDIImage(pdiPath));

            // Read raw bytes of .pdi file directly from disk: no other reader or plaintext scan may read it
            std::ifstream rf(pdiPath, std::ios::binary);
            assert(rf.is_open());
            std::string rawBytes((std::istreambuf_iterator<char>(rf)), std::istreambuf_iterator<char>());
            assert(rawBytes.size() > 64);
            assert(rawBytes.compare(0, 8, "PDSEAL01") == 0);
            assert(rawBytes.find("PK\x03\x04") == std::string::npos);
            assert(rawBytes.find("PDSIMG05") == std::string::npos);
            assert(rawBytes.find(secretMarker) == std::string::npos);
            assert(rawBytes.find("secret_payload.txt") == std::string::npos);

            // Standard third-party ZIP reader (miniz) must reject our proprietary sealed container
            mz_zip_archive thirdPartyZip;
            std::memset(&thirdPartyZip, 0, sizeof(thirdPartyZip));
            assert(mz_zip_reader_init_file(&thirdPartyZip, pdiPath.string().c_str(), 0) == MZ_FALSE);

            // Preserve Data Studio's native RestoreEngine restores bit-for-bit identical without password
            RestoreConfig rCfg;
            rCfg.archivePath = pdiPath;
            rCfg.destinationDirectory = subOut;
            rCfg.verifyIntegrityAfterRestore = true;

            RestoreEngine rEng;
            std::atomic<bool> rDone{false}, rOk{false};
            rEng.StartRestore(rCfg, [&](const RestoreResult& res) { rOk = res.success; rDone = true; });
            while (!rDone.load()) std::this_thread::sleep_for(std::chrono::milliseconds(15));
            assert(rOk.load());

            std::filesystem::path restoredPayload = std::filesystem::exists(subOut / "secret_payload.txt")
                ? (subOut / "secret_payload.txt")
                : (subOut / "seal_src" / "secret_payload.txt");
            std::ifstream outF(restoredPayload, std::ios::binary);
            assert(outF.is_open());
            std::string restoredContent((std::istreambuf_iterator<char>(outF)), std::istreambuf_iterator<char>());
            assert(restoredContent == payloadContent);

            // Tampering 1 byte inside sealed payload must fail HealthChecker cleanly
            std::filesystem::path tamperedPdi = subVault / "tampered.pdi";
            std::filesystem::copy_file(pdiPath, tamperedPdi, std::filesystem::copy_options::overwrite_existing);
            {
                std::fstream tf(tamperedPdi, std::ios::binary | std::ios::in | std::ios::out);
                tf.seekp(static_cast<std::streamoff>(rawBytes.size() - 24));
                char flipped = static_cast<char>(rawBytes[rawBytes.size() - 24] ^ 0x5A);
                tf.write(&flipped, 1);
            }
            ArchiveHealthReport tamperReport = HealthChecker::VerifyArchive(tamperedPdi, "");
            assert(!tamperReport.overallArchiveHealthy);
        };

        verifyExclusiveArchive(CompressionLevel::Store, "SealStore");
        verifyExclusiveArchive(CompressionLevel::Standard, "SealStd");

        // Test ExtData dynamic configuration + Not-Installed prompt generation
        std::filesystem::path customExtPath = testRoot / "ExtData.json";
        {
            std::ofstream ef(customExtPath);
            ef << R"({
              "appName": "Preserve Data Studio",
              "appDisplayTitle": "Preserve Data Studio Pro V2.1",
              "downloadUrl": "https://custom.example.org/install-pds",
              "websiteUrl": "https://custom.example.org",
              "supportEmail": "help@custom.example.org",
              "notInstalledTitle": "Preserve Data Studio",
              "notInstalledMainInstruction": "Preserve Data Studio was not found on this system.",
              "notInstalledMessage": "Preserve Data Studio is not installed in this system, only the software can restore this exclusive backup archive format. Please install the software and try again later.",
              "downloadButtonLabel": "Install Software",
              "notInstalledLaterButtonLabel": "Install and Backup Later",
              "notInstalledFooterLinkLabel": "Install Software / Download Link"
            })";
        }
        assert(ExtData::Instance().LoadFromFile(customExtPath));
        ExtDataInfo loadedExt = ExtData::Instance().Get();
        assert(loadedExt.appDisplayTitle == "Preserve Data Studio Pro V2.1");
        assert(loadedExt.downloadUrl == "https://custom.example.org/install-pds");
        assert(loadedExt.supportEmail == "help@custom.example.org");

        NotInstalledPromptInfo prompt = ShellAssociation::BuildNotInstalledPromptInfoFor(loadedExt, L"C:\\vault\\backup.pdi");
        assert(prompt.mainInstruction == L"Preserve Data Studio was not found on this system.");
        assert(prompt.bodyText == L"Preserve Data Studio is not installed in this system, only the software can restore this exclusive backup archive format. Please install the software and try again later.");
        assert(prompt.bodyText.find(L"Selected File:") == std::wstring::npos);
        assert(prompt.bodyText.find(L"Support:") == std::wstring::npos);
        assert(prompt.downloadButtonLabel == L"Install Software");
        assert(prompt.laterButtonLabel == L"Install and Backup Later");
        assert(prompt.footerHyperlinkHtml.empty());
        assert(prompt.downloadUrl == L"https://custom.example.org/install-pds");

        ExtData::Instance().Reload();
        std::cout << " -> PDSEAL01 exclusive container, tamper rejection, & ExtData prompt passed!\n";
    }
}

static void RunSystemToolsTests(const std::filesystem::path& testRoot) {

    // 19. Test SystemTools: ISO-9660 Emergency Media, Merge Image, Import/Export Tasks, Wipe, Catalog & Diagnostics
    std::cout << "[TEST 19] Testing SystemTools (ISO-9660, Merge, Tasks Import/Export, Wipe, Catalog, Diagnostics)...\n";
    {
        // A. Pure C++ ISO-9660 + Joliet UCS-2 Level 3 Rescue Image generation
        std::filesystem::path isoSrc = testRoot / "iso_src";
        std::filesystem::create_directories(isoSrc / "data" / "flutter_assets" / "fonts");
        std::string rescueNote = "PRESERVE_RESCUE_ISO_MARKER_42";
        {
            std::ofstream f1(isoSrc / "README.TXT", std::ios::binary);
            f1 << rescueNote;
            std::ofstream f2(isoSrc / "data" / "BOOTINFO.CFG", std::ios::binary);
            f2 << "BOOT_MODE=RECOVERY\n";
            std::ofstream f3(isoSrc / "data" / "flutter_assets" / "fonts" / "MaterialIcons-Regular.otf", std::ios::binary);
            f3 << "JOLIET_FONT_BYTES";
        }
        std::filesystem::path outIso = testRoot / "rescue_test.iso";
        std::string isoErr;
        assert(SystemTools::BuildIso9660Image(isoSrc, outIso, "PDS_TEST", isoErr));
        assert(std::filesystem::exists(outIso));
        {
            std::ifstream isoIn(outIso, std::ios::binary);
            std::string isoBytes((std::istreambuf_iterator<char>(isoIn)), std::istreambuf_iterator<char>());
            assert(isoBytes.size() >= 2048 * 24);
            // LBA 16: Primary Volume Descriptor
            assert(static_cast<uint8_t>(isoBytes[32768]) == 1);
            assert(isoBytes.compare(32769, 5, "CD001") == 0);
            // LBA 17: Joliet Supplementary Volume Descriptor (%/E)
            assert(static_cast<uint8_t>(isoBytes[34816]) == 2);
            assert(isoBytes.compare(34817, 5, "CD001") == 0);
            assert(static_cast<uint8_t>(isoBytes[34816 + 88]) == 0x25);
            assert(static_cast<uint8_t>(isoBytes[34816 + 89]) == 0x2F);
            assert(static_cast<uint8_t>(isoBytes[34816 + 90]) == 0x45);
            // LBA 18: Volume Descriptor Set Terminator
            assert(static_cast<uint8_t>(isoBytes[36864]) == 255);
            assert(isoBytes.compare(36865, 5, "CD001") == 0);
            assert(isoBytes.find(rescueNote) != std::string::npos);
            // Verify UTF-16BE Joliet filename preserves hyphen and mixed case
            std::string utf16FontName;
            const std::string asciiFontName = "MaterialIcons-Regular.otf";
            for (char ch : asciiFontName) {
                utf16FontName.push_back('\0');
                utf16FontName.push_back(ch);
            }
            assert(isoBytes.find(utf16FontName) != std::string::npos);
        }

        // B. Merge two .pdi archives into one consolidated sealed image
        std::filesystem::path mSrcA = testRoot / "merge_src_a";
        std::filesystem::path mSrcB = testRoot / "merge_src_b";
        std::filesystem::path mVault = testRoot / "merge_vault";
        std::filesystem::path mOut = testRoot / "merge_restored";
        std::filesystem::create_directories(mSrcA);
        std::filesystem::create_directories(mSrcB);
        std::filesystem::create_directories(mVault);
        std::filesystem::create_directories(mOut);
        {
            std::ofstream fa1(mSrcA / "alpha.txt", std::ios::binary); fa1 << "ALPHA_V1";
            std::ofstream fa2(mSrcA / "shared.txt", std::ios::binary); fa2 << "SHARED_OLD";
            std::ofstream fb1(mSrcB / "shared.txt", std::ios::binary); fb1 << "SHARED_NEW_LATEST";
            std::ofstream fb2(mSrcB / "beta.txt", std::ios::binary); fb2 << "BETA_V1";
        }
        auto makeQuickPdi = [&](const std::filesystem::path& src, const std::filesystem::path& outDir, const char* name) {
            BackupConfig cfg;
            cfg.profileName = name;
            cfg.sourcePaths = {src};
            cfg.destinationDirectory = outDir;
            cfg.compressionLevel = CompressionLevel::Standard;
            BackupEngine bEng;
            std::atomic<bool> done{false}, ok{false};
            bEng.StartBackup(cfg, [&](bool s, const std::string&) { ok = s; done = true; });
            while (!done.load()) std::this_thread::sleep_for(std::chrono::milliseconds(15));
            assert(ok.load());
            return std::filesystem::path(bEng.GetProgress().createdArchivePath);
        };
        std::filesystem::path pdiA = makeQuickPdi(mSrcA, mVault / "A", "PartA");
        std::filesystem::path pdiB = makeQuickPdi(mSrcB, mVault / "B", "PartB");
        std::filesystem::path mergedPdi = mVault / "Merged_Final.pdi";
        ToolActionResult mergeRes = SystemTools::MergeArchives({pdiA, pdiB}, {}, mergedPdi, "MergedProf", 2, false, "", true);
        assert(mergeRes.success);
        assert(mergeRes.itemsProcessed == 3);
        assert(Compressor::IsPDIImage(mergedPdi));
        ToolActionResult mergeOverwriteErr = SystemTools::MergeArchives({pdiA, pdiB}, {}, pdiA, "MergedOverwrite", 2, false, "", true);
        assert(!mergeOverwriteErr.success);

        {
            RestoreConfig rCfg;
            rCfg.archivePath = mergedPdi;
            rCfg.destinationDirectory = mOut;
            rCfg.verifyIntegrityAfterRestore = true;
            RestoreEngine rEng;
            std::atomic<bool> rDone{false}, rOk{false};
            rEng.StartRestore(rCfg, [&](const RestoreResult& rr) { rOk = rr.success; rDone = true; });
            while (!rDone.load()) std::this_thread::sleep_for(std::chrono::milliseconds(15));
            assert(rOk.load());
            auto readStr = [](const std::filesystem::path& p) {
                std::ifstream ifs(p, std::ios::binary);
                return std::string((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
            };
            assert(readStr(mOut / "alpha.txt") == "ALPHA_V1");
            assert(readStr(mOut / "beta.txt") == "BETA_V1");
            assert(readStr(mOut / "shared.txt") == "SHARED_NEW_LATEST");
        }

        // C. Task Import / Export round-trip
        {
            BackupEngine dummyEng;
            TaskScheduler sched;
            sched.Initialize(&dummyEng);
            BackupProfile p;
            p.id = "TEST_EXPORT_PROF_99";
            p.name = "Portable Task 99";
            p.sourcePaths = {PathToUtf8(isoSrc)};
            p.destinationDirectory = PathToUtf8(mVault);
            p.scheduleIntervalMinutes = 45;
            sched.AddOrUpdateProfile(p);

            std::filesystem::path tasksJson = testRoot / "tasks_bundle.pdtasks.json";
            ToolActionResult expRes = SystemTools::ExportTasksToFile(&sched, tasksJson, {p.id});
            assert(expRes.success);
            assert(expRes.itemsProcessed == 1);

            sched.DeleteProfile(p.id);
            BackupProfile checkMissing;
            assert(!sched.GetProfile(p.id, checkMissing));

            ToolActionResult impRes = SystemTools::ImportTasksFromFile(&sched, tasksJson, true);
            assert(impRes.success);
            assert(impRes.itemsProcessed == 1);
            BackupProfile restoredProf;
            assert(sched.GetProfile(p.id, restoredProf));
            assert(restoredProf.name == "Portable Task 99");
            assert(restoredProf.scheduleIntervalMinutes == 45);
            sched.DeleteProfile(p.id);
            sched.Shutdown();
        }

        // D. Catalog scan, shred delete, and folder secure wipe
        auto catalog = SystemTools::ScanArchiveCatalog({mVault});
        assert(!catalog.empty());
        ToolActionResult delRes = SystemTools::DeleteArchive(mergedPdi, true);
        assert(delRes.success);
        assert(!std::filesystem::exists(mergedPdi));

        std::filesystem::path wipeTarget = testRoot / "wipe_me";
        std::filesystem::create_directories(wipeTarget);
        {
            std::ofstream wf(wipeTarget / "secret.bin", std::ios::binary);
            wf << std::string(4096, 'Z');
        }
        ToolActionResult wipeRes = SystemTools::Instance().WipeFolderSecurely(wipeTarget, 2);
        assert(wipeRes.success);
        assert(!std::filesystem::exists(wipeTarget));

        // E. Non-destructive diagnostics queries
        auto availLetters = SystemTools::GetAvailableDriveLetters();
        assert(!availLetters.empty());
        auto netAdapters = SystemTools::GetNetworkAdapters();
        assert(!netAdapters.empty());
        auto vssSt = SystemTools::QueryVssStatus(false);
        auto wmiSt = SystemTools::QueryWmiStatus();
#ifdef _WIN32
        assert(vssSt.services.size() >= 4);
        assert(!wmiSt.service.serviceName.empty());
#else
        assert(!vssSt.rawOutput.empty());
        assert(!wmiSt.rawOutput.empty());
#endif

        // F. Mount/Unmount Virtual Drive, Vault Same-Dir Safety, Quote-Safe Script Runner, Log Export
        {
            ToolActionResult mntRes = SystemTools::MountArchive(pdiA, "", "");
            assert(mntRes.success);
            assert(!mntRes.outputPath.empty());
            std::filesystem::path mountedAlpha = std::filesystem::path(mntRes.outputPath) / "alpha.txt";
            std::ifstream mfs(mountedAlpha, std::ios::binary);
            std::string mContent((std::istreambuf_iterator<char>(mfs)), std::istreambuf_iterator<char>());
            mfs.close();
            assert(mContent == "ALPHA_V1");
            auto mounts = SystemTools::ListMountedArchives();
            assert(!mounts.empty());
            ToolActionResult unmRes = SystemTools::UnmountArchive(mntRes.outputPath);
            assert(unmRes.success);
        }

        {
            std::string prevDest = AppSettings::Instance().Get().defaultDestinationDirectory;
#ifdef _WIN32
            std::filesystem::path sameVaultVariant = testRoot / "Merge_Vault/";
#else
            std::filesystem::path sameVaultVariant = testRoot / "merge_vault/";
#endif
            assert(std::filesystem::exists(pdiA));
            ToolActionResult migRes = SystemTools::MigrateVaultDirectory(mVault, sameVaultVariant, true);
            assert(migRes.success);
            assert(std::filesystem::exists(pdiA));
            assert(std::filesystem::exists(pdiB));
            AppSettings::Instance().SetDestinationDirectory(prevDest);
        }

        {
#ifdef _WIN32
            ToolActionResult qCmd = SystemTools::RunCommandScript(L"Write-Output \"QUOTE_TEST_OK\"", false, 15000);
#else
            ToolActionResult qCmd = SystemTools::RunCommandScript(L"printf '%s\\n' \"QUOTE_TEST_OK\"", false, 15000);
#endif
            assert(qCmd.success);
            assert(qCmd.consoleOutput.find("QUOTE_TEST_OK") != std::string::npos);
        }

        {
            SystemTools::AppendToolLog("TEST", "UNIT_TEST_LOG_MARKER_77");
            std::filesystem::path combinedOut = testRoot / "combined_logs.txt";
            assert(SystemTools::ExportCombinedLogs(combinedOut));
            std::ifstream lfs(combinedOut, std::ios::binary);
            std::string logText((std::istreambuf_iterator<char>(lfs)), std::istreambuf_iterator<char>());
            assert(logText.find("SYSTEM TOOLS CONSOLE LOG") != std::string::npos);
            assert(logText.find("UNIT_TEST_LOG_MARKER_77") != std::string::npos);
        }
        std::cout << " -> ISO-9660/Joliet, Merge, Mount/Unmount, Import/Export Tasks, Shred, Wipe, VSS/WMI, Logs passed!\n";
    }
}

static void RunPxeTests(const std::filesystem::path& testRoot) {

    // 20. Test SystemTools PXE Server (Real UDP TFTP multi-block transfer + ProxyDHCP handshake + path traversal guard)
    std::cout << "[TEST 20] Testing real UDP PXE TFTP + ProxyDHCP server on localhost...\n";
    {
        std::filesystem::path pxeRoot = testRoot / "pxe_root";
        std::filesystem::create_directories(pxeRoot / "boot" / "x64");
        std::vector<uint8_t> expectedBoot(1800);
        for (size_t i = 0; i < expectedBoot.size(); ++i) {
            expectedBoot[i] = static_cast<uint8_t>((i * 37 + 13) & 0xFF);
        }
        {
            std::ofstream bf(pxeRoot / "boot" / "x64" / "test_boot.efi", std::ios::binary);
            bf.write(reinterpret_cast<const char*>(expectedBoot.data()), static_cast<std::streamsize>(expectedBoot.size()));
        }

        std::string pxeErr;
#ifndef _WIN32
        assert(!SystemTools::Instance().StartPxeServer("127.0.0.1", 0, 0, true, pxeRoot, "boot/x64/test_boot.efi", pxeErr));
        assert(!pxeErr.empty());
        std::cout << " -> POSIX PXE guard verified (" << pxeErr << ")\n";
        return;
#else
        assert(SystemTools::Instance().StartPxeServer("127.0.0.1", 0, 0, true, pxeRoot, "boot\\x64\\test_boot.efi", pxeErr));
        PxeServerStatus pSt = SystemTools::Instance().GetPxeStatus();
        assert(pSt.running && pSt.tftpPort > 0 && pSt.dhcpPort > 0);

        using TestSock = SOCKET;
        constexpr TestSock kBadSock = INVALID_SOCKET;
        using TestSockLen = int;
        auto closeTestSock = [](TestSock s) { closesocket(s); };
        TestSock cliSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        assert(cliSock != kBadSock);
        DWORD rcvTmo = 3000;
        setsockopt(cliSock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&rcvTmo), sizeof(rcvTmo));

        // 1) ProxyDHCP handshake
        std::vector<uint8_t> discover(300, 0);
        discover[0] = 1; // BOOTREQUEST
        discover[1] = 1; discover[2] = 6;
        discover[4] = 0x12; discover[5] = 0x34; discover[6] = 0x56; discover[7] = 0x78;
        discover[236] = 99; discover[237] = 130; discover[238] = 83; discover[239] = 99;
        discover[240] = 53; discover[241] = 1; discover[242] = 1; // DHCPDISCOVER
        discover[243] = 255;

        sockaddr_in dTarget{};
        dTarget.sin_family = AF_INET;
        dTarget.sin_port = htons(static_cast<u_short>(pSt.dhcpPort));
        inet_pton(AF_INET, "127.0.0.1", &dTarget.sin_addr);
        sendto(cliSock, reinterpret_cast<const char*>(discover.data()), static_cast<int>(discover.size()), 0,
               reinterpret_cast<const sockaddr*>(&dTarget), sizeof(dTarget));

        uint8_t dReply[512]{};
        sockaddr_in from{};
        TestSockLen flen = sizeof(from);
        int dn = recvfrom(cliSock, reinterpret_cast<char*>(dReply), sizeof(dReply), 0, reinterpret_cast<sockaddr*>(&from), &flen);
        assert(dn >= 250);
        assert(dReply[0] == 2); // BOOTREPLY
        std::string replyStr(reinterpret_cast<const char*>(dReply), static_cast<size_t>(dn));
        assert(replyStr.find("PXEClient") != std::string::npos);
        assert(replyStr.find("boot\\x64\\test_boot.efi") != std::string::npos);

        // 2) Multi-block RFC-1350 TFTP RRQ download
        std::string fname = "boot/x64/test_boot.efi";
        std::string mode = "octet";
        std::vector<uint8_t> rrq;
        rrq.push_back(0); rrq.push_back(1);
        rrq.insert(rrq.end(), fname.begin(), fname.end()); rrq.push_back(0);
        rrq.insert(rrq.end(), mode.begin(), mode.end()); rrq.push_back(0);

        sockaddr_in tTarget{};
        tTarget.sin_family = AF_INET;
        tTarget.sin_port = htons(static_cast<u_short>(pSt.tftpPort));
        inet_pton(AF_INET, "127.0.0.1", &tTarget.sin_addr);
        sendto(cliSock, reinterpret_cast<const char*>(rrq.data()), static_cast<int>(rrq.size()), 0,
               reinterpret_cast<const sockaddr*>(&tTarget), sizeof(tTarget));

        std::vector<uint8_t> downloaded;
        uint16_t expectedBlk = 1;
        while (true) {
            uint8_t dataBuf[600]{};
            sockaddr_in srvPeer{};
            TestSockLen slen = sizeof(srvPeer);
            int rn = recvfrom(cliSock, reinterpret_cast<char*>(dataBuf), sizeof(dataBuf), 0, reinterpret_cast<sockaddr*>(&srvPeer), &slen);
            assert(rn >= 4);
            assert(dataBuf[0] == 0 && dataBuf[1] == 3); // DATA
            uint16_t blk = static_cast<uint16_t>((dataBuf[2] << 8) | dataBuf[3]);
            assert(blk == expectedBlk);
            downloaded.insert(downloaded.end(), dataBuf + 4, dataBuf + rn);

            uint8_t ack[4] = {0, 4, dataBuf[2], dataBuf[3]};
            sendto(cliSock, reinterpret_cast<const char*>(ack), 4, 0, reinterpret_cast<const sockaddr*>(&srvPeer), slen);
            ++expectedBlk;
            if (rn < 516) break; // Final block < 512 payload bytes
        }
        assert(downloaded == expectedBoot);

        // 3) Security: path traversal request must return TFTP ERROR (opcode 5)
        std::string badName = "../../ExtData.json";
        std::vector<uint8_t> badRrq;
        badRrq.push_back(0); badRrq.push_back(1);
        badRrq.insert(badRrq.end(), badName.begin(), badName.end()); badRrq.push_back(0);
        badRrq.insert(badRrq.end(), mode.begin(), mode.end()); badRrq.push_back(0);
        sendto(cliSock, reinterpret_cast<const char*>(badRrq.data()), static_cast<int>(badRrq.size()), 0,
               reinterpret_cast<const sockaddr*>(&tTarget), sizeof(tTarget));
        uint8_t errBuf[128]{};
        int en = recvfrom(cliSock, reinterpret_cast<char*>(errBuf), sizeof(errBuf), 0, reinterpret_cast<sockaddr*>(&from), &flen);
        assert(en >= 4 && errBuf[0] == 0 && errBuf[1] == 5);

        closeTestSock(cliSock);
        SystemTools::Instance().StopPxeServer();
        PxeServerStatus finalPxe = SystemTools::Instance().GetPxeStatus();
        assert(!finalPxe.running);
        assert(finalPxe.bytesServed == expectedBoot.size());
        assert(finalPxe.dhcpOffers >= 1);
        std::cout << " -> Live UDP TFTP (1800B 4-block download) + ProxyDHCP + traversal guard passed!\n";
#endif
    }
}

static void RunSystemImageTests(const std::filesystem::path& testRoot) {
    std::cout << "[TEST 21] Testing SystemImageEngine (PDSYS01 block imaging, zero-skip, AES-256, verify, restore)...\n";
    std::filesystem::path imgDir = testRoot / "sysimg_test";
    std::filesystem::create_directories(imgDir);

    // Build synthetic EFI (1.5 MiB) and OS (3 MiB, middle 1 MiB all zeros)
    std::vector<uint8_t> efiBytes(1536u * 1024u);
    for (size_t i = 0; i < efiBytes.size(); ++i) {
        efiBytes[i] = static_cast<uint8_t>((i * 37u + 13u) & 0xFFu);
    }
    std::vector<uint8_t> osBytes(3u * 1024u * 1024u, 0);
    for (size_t i = 0; i < 1024u * 1024u; ++i) {
        osBytes[i] = static_cast<uint8_t>((i * 17u + 5u) & 0xFFu);
    }
    for (size_t i = 2u * 1024u * 1024u; i < osBytes.size(); ++i) {
        osBytes[i] = static_cast<uint8_t>((i * 29u + 91u) & 0xFFu);
    }

    auto writeVec = [](const std::filesystem::path& p, const std::vector<uint8_t>& v) {
        std::ofstream ofs(p, std::ios::binary | std::ios::trunc);
        ofs.write(reinterpret_cast<const char*>(v.data()), static_cast<std::streamsize>(v.size()));
    };
    auto readVec = [](const std::filesystem::path& p) {
        std::ifstream ifs(p, std::ios::binary);
        return std::vector<uint8_t>((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    };

    std::filesystem::path efiPath = imgDir / "efi.bin";
    std::filesystem::path osPath = imgDir / "os.bin";
    writeVec(efiPath, efiBytes);
    writeVec(osPath, osBytes);

    RawSourcePartition srcEfi;
    srcEfi.info.diskNumber = 0;
    srcEfi.info.partitionNumber = 1;
    srcEfi.info.role = "EFI";
    srcEfi.info.fileSystem = "FAT32";
    srcEfi.info.sizeBytes = efiBytes.size();
    srcEfi.info.isHidden = true;
    srcEfi.backingFile = efiPath;

    RawSourcePartition srcOs;
    srcOs.info.diskNumber = 0;
    srcOs.info.partitionNumber = 3;
    srcOs.info.driveLetter = "C:";
    srcOs.info.role = "OS";
    srcOs.info.fileSystem = "NTFS";
    srcOs.info.sizeBytes = osBytes.size();
    srcOs.info.isBoot = true;
    srcOs.info.isSystem = true;
    srcOs.backingFile = osPath;

    std::vector<uint8_t> leadIn(4096, 0xAB);
    std::vector<uint8_t> gptBak(4096, 0xCD);
    SystemImageManifestInfo meta;
    meta.profileName = "Unit Test System Image";
    meta.backupMode = "system";
    meta.osCaption = "Microsoft Windows 11 Test";
    meta.sourceDiskStyle = "GPT";
    meta.sourceDiskNumber = 0;
    meta.sourceDiskSizeBytes = 100ull * 1024ull * 1024ull * 1024ull;
    meta.hasVssSnapshot = true;

    std::filesystem::path outPdi = imgDir / "win_sys_test.pdi";
    SystemImageProgress prog;
    std::string err;
    const std::string pass = "SysImg!Pass2026";
    PDS_CHECK(SystemImageEngine::CreateImageFromSources(
        meta, {srcEfi, srcOs}, leadIn, gptBak, outPdi, 2, true, pass, &prog, err));
    PDS_CHECK(SystemImageEngine::IsSystemImageFile(outPdi));

    // Verify password protection
    auto noPwManifest = SystemImageEngine::ReadImageManifest(outPdi, "");
    PDS_CHECK(!noPwManifest.success && noPwManifest.requiresPassword);
    auto badPwManifest = SystemImageEngine::ReadImageManifest(outPdi, "WrongPass");
    PDS_CHECK(!badPwManifest.success && badPwManifest.requiresPassword);

    auto okManifest = SystemImageEngine::ReadImageManifest(outPdi, pass);
    PDS_CHECK(okManifest.success);
    PDS_CHECK(okManifest.backupMode == "system");
    PDS_CHECK(okManifest.partitions.size() == 2);
    PDS_CHECK(okManifest.skippedZeroBytes >= 1024u * 1024u);

    auto ver = SystemImageEngine::VerifySystemImage(outPdi, pass);
    PDS_CHECK(ver.success);
    PDS_CHECK(ver.corruptedBlocks == 0);
    PDS_CHECK(ver.zeroBlocks >= 1);
    PDS_CHECK(ver.verifiedBlocks == ver.totalBlocks);

    // Restore both partitions and compare bit-for-bit
    std::filesystem::path restEfi = imgDir / "efi_restored.bin";
    std::filesystem::path restOs = imgDir / "os_restored.bin";
    PDS_CHECK(SystemImageEngine::RestorePartitionFromImageToFile(outPdi, pass, 0, restEfi, 0, true, nullptr, err));
    PDS_CHECK(SystemImageEngine::RestorePartitionFromImageToFile(outPdi, pass, 1, restOs, 0, true, nullptr, err));
    PDS_CHECK(readVec(restEfi) == efiBytes);
    PDS_CHECK(readVec(restOs) == osBytes);

    // Live non-destructive disk/system plan smoke check
    auto plan = SystemImageEngine::BuildSystemBackupPlan();
    if (!plan.success) {
        std::cerr << " [DEBUG] BuildSystemBackupPlan error: " << plan.errorMessage << "\n";
    }
    PDS_CHECK(plan.success);
    PDS_CHECK(!plan.systemPartitions.empty());

    std::cout << " -> PDSYS01 block imaging, zero-block skip (" << okManifest.skippedZeroBytes
              << " B), AES-256, SHA-256 verify, bit-exact restore & live OS plan ("
              << plan.systemPartitions.size() << " parts) passed!\n";
}

static void RunHardeningTests(const std::filesystem::path& testRoot) {
    std::cout << "[TEST 20] Testing DPAPI secret protection, atomic file I/O & AppSettings JSON hardening...\n";
    std::filesystem::create_directories(testRoot);

    // A. DPAPI secret roundtrip, empty string, and legacy plaintext fallback
    PDS_CHECK(TaskScheduler::ProtectSecret("").empty());
    PDS_CHECK(TaskScheduler::UnprotectSecret("").empty());
    const std::string plain = "S3cr3t!P@ss_2026_UTF8_हिंदी";
    const std::string sealed = TaskScheduler::ProtectSecret(plain);
#ifdef _WIN32
    PDS_CHECK(sealed.rfind("dpapi:", 0) == 0);
#else
    PDS_CHECK(sealed.rfind("pdsenc:", 0) == 0);
#endif
    PDS_CHECK(sealed.find(plain) == std::string::npos);
    PDS_CHECK(TaskScheduler::ProtectSecret(sealed) == sealed); // idempotent
    PDS_CHECK(TaskScheduler::UnprotectSecret(sealed) == plain);
    PDS_CHECK(TaskScheduler::UnprotectSecret("legacy_plaintext") == "legacy_plaintext");

    // B. AppSettings minified JSON load, numeric clamping, and atomic save
    const auto tmpCfg = testRoot / "hardened_settings.json";
    {
        std::ofstream f(tmpCfg, std::ios::binary | std::ios::trunc);
        f << R"({"defaultDestinationDirectory":"D:\\Vault:Test","themeId":99,"languageCode":"hi","defaultCompressionLevel":-5,"threadPoolCores":999,"updateChannel":4,"verifyChecksumsAfterRestore":false})";
    }
    const auto prevSettings = AppSettings::Instance().Get();
    PDS_CHECK(AppSettings::Instance().LoadFromFile(tmpCfg));
    const auto loaded = AppSettings::Instance().Get();
    PDS_CHECK(loaded.defaultDestinationDirectory == "D:\\Vault:Test");
    PDS_CHECK(loaded.themeId == 2);
    PDS_CHECK(loaded.languageCode == "hi");
    PDS_CHECK(loaded.defaultCompressionLevel == 0);
    PDS_CHECK(loaded.threadPoolCores == 256);
    PDS_CHECK(loaded.updateChannel == 2);
    PDS_CHECK(loaded.verifyChecksumsAfterRestore == false);
    PDS_CHECK(AppSettings::Instance().SaveToFile(tmpCfg));
    PDS_CHECK(AppSettings::Instance().LoadFromFile(tmpCfg));
    PDS_CHECK(AppSettings::Instance().Get().languageCode == "hi");
    // Restore original settings in memory so nothing else in the test run shifts
    AppSettings::Instance().GetMutable() = prevSettings;

    // C. HealthChecker Unicode legacy ZIP check (ensures _wfopen path works cleanly)
    const auto uniZipPath = testRoot / Utf8ToPath("health_caf\xC3\xA9.zip");
    {
        mz_zip_archive zw{};
        PDS_CHECK(mz_zip_writer_init_heap(&zw, 0, 0));
        const char* sample = "Unicode ZIP integrity check payload";
        PDS_CHECK(mz_zip_writer_add_mem(&zw, "hello.txt", sample, std::strlen(sample), MZ_BEST_COMPRESSION));
        void* zBuf = nullptr;
        size_t zLen = 0;
        PDS_CHECK(mz_zip_writer_finalize_heap_archive(&zw, &zBuf, &zLen));
        {
            std::ofstream zOut(uniZipPath, std::ios::binary | std::ios::trunc);
            zOut.write(static_cast<const char*>(zBuf), static_cast<std::streamsize>(zLen));
        }
        mz_free(zBuf);
        mz_zip_writer_end(&zw);
    }
    const ArchiveHealthReport uniRep = HealthChecker::VerifyArchive(uniZipPath, "");
    PDS_CHECK(uniRep.overallArchiveHealthy);
    PDS_CHECK(uniRep.healthyEntries == 1);
    PDS_CHECK(uniRep.corruptedEntries == 0);

    // D. HealthChecker must report empty/corrupt .pdi clearly and never fake matching computedSha256
    const auto badPdiPath = testRoot / "empty_bad.pdi";
    {
        std::ofstream f(badPdiPath, std::ios::binary | std::ios::trunc);
        f << "PDSEAL01" << std::string(96, '\0');
    }
    const ArchiveHealthReport badRep = HealthChecker::VerifyArchive(badPdiPath, "");
    PDS_CHECK(!badRep.overallArchiveHealthy);
    for (const auto& r : badRep.records) {
        if (!r.isHealthy) PDS_CHECK(r.computedSha256 != r.manifestSha256);
    }

    std::cout << " -> DPAPI secret sealing, legacy fallback, atomic writes, JSON clamping & HealthChecker fixes passed!\n";
}

void RunEngineTests() {
    std::filesystem::path testRoot = std::filesystem::current_path() / "test_sandbox";
    std::filesystem::path srcDir = testRoot / "source_data";
    RunCoreTests(testRoot, srcDir);
    RunTierAndEncryptionTests(testRoot, srcDir);
    RunSealTests(testRoot);
    RunSystemToolsTests(testRoot);
    RunPxeTests(testRoot);
    RunSystemImageTests(testRoot);
    RunHardeningTests(testRoot);

    // Clean test sandbox
    std::filesystem::remove_all(testRoot);

    std::cout << "\n========================================================\n";
    std::cout << "    ALL ULTRA-MAX PDI TESTS PASSED (100%)!              \n";
    std::cout << "========================================================\n";
}

int main() {
    std::cout << std::unitbuf;
    std::cerr << std::unitbuf;
    ActivityLog::Initialize();
    try {
        RunEngineTests();
    } catch (const std::exception& e) {
        std::cerr << "[FATAL EXCEPTION] " << e.what() << "\n" << std::flush;
        return 3;
    }
    return 0;
}
