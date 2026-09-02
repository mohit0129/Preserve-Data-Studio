# Preserve Data Studio - High-Performance Native C++ Backup & Disaster Recovery Studio

![Preserve Data Studio](https://img.shields.io/badge/C%2B%2B-20%20%2F%2023-00599C?logo=c%2B%2B)
![DirectX](https://img.shields.io/badge/Graphics-DirectX%2011-107C41?logo=windows)
![Platform](https://img.shields.io/badge/Platform-Windows%20x64-0078D6?logo=windows)
![Container](https://img.shields.io/badge/Container-Preserve%20Data%20Image%20(.pdi)-8A2BE2)
![Status](https://img.shields.io/badge/Status-100%25%20Functional%20%26%20Tested-success)

**Preserve Data Studio** is an enterprise-grade desktop backup and disaster recovery suite written natively in modern C++ (C++20/C++23) with a hardware-accelerated DirectX 11 graphical interface powered by Dear ImGui.

Preserve Data Studio performs **100% genuine file operations** with zero mocked or simulated data, storing backups in high-efficiency, proprietary **Preserve Data Image (`.pdi`)** containers.

---

## Key Features

- **Proprietary Preserve Data Image (`.pdi`) Container**:
  - Uses custom 64-byte binary container headers (`PDSIMG01` signature) with stream offsets and CRC32 header verification.
  - Exclusively recognized, mounted, verified, and restored by **Preserve Data Studio** — standard third-party tools (e.g. WinRAR, 7-Zip, Windows Explorer) cannot open or tamper with the image.
- **Massive Lossless Size Reduction (Solid Stream Compression)**:
  - Continuously streams data across multiple files into a single unified compression dictionary, eliminating per-file header bloat and drastically reducing backup size without losing a single bit of original file data.
  - Multi-tiered DEFLATE engine with customizable levels: *Store (0)*, *Fast (1)*, *Standard (6)*, and *Ultra Solid Maximum (9)*.
- **Full, Incremental & Differential Backups**:
  - Automatically detects modified, new, and deleted files using modified timestamps, attributes, and hardware-accelerated SHA-256 cryptographic hashes.
- **Military-Grade AES-256 Encryption**:
  - Optional PBKDF2 key derivation (10,000 iterations) and AES-256-CBC image payload encryption for sensitive storage vaults.
- **Granular Selective Restore & Time-Travel Explorer**:
  - Load any `.pdi` backup image.
  - Interactive hierarchical file tree with select all / selective checkboxes.
  - Collision resolution policies: *Overwrite Existing*, *Skip Existing*, or *Keep Both (Timestamped rename)*.
  - Restore directly to original location or custom destination folder.
- **Post-Restore Byte-for-Byte SHA-256 Verification**:
  - Automatically computes live SHA-256 hashes of all restored files on disk and validates them against the recorded manifest.
- **Deep Image Health & Integrity Validator**:
  - Decompresses and tests internal solid streams in memory, validating every block against stored SHA-256 hashes without extracting files to disk.
- **Automated Task Scheduler & Profiles**:
  - Save backup jobs as reusable profiles.
  - Background scheduler thread triggers automated backups on recurring minute/hour intervals.
- **Real-Time Visual Telemetry & Controls**:
  - Live throughput monitor (`MB/s`), active file name, data volume counter, animated progress bar, ETA countdown, and Pause/Cancel controls.

---

## Proprietary `.pdi` Container Architecture

```
+--------------------------------------------------------------------------------+
| PRESERVE DATA IMAGE (.pdi) BINARY CONTAINER                                    |
+--------------------------------------------------------------------------------+
| 1. Fixed Header (64 bytes)                                                     |
|    - Magic: "PDSIMG01" (8 bytes)                                               |
|    - Version: uint16_t (1)                                                     |
|    - Flags: uint16_t (Solid=1, Encrypted=2, CompressedCatalog=4)              |
|    - CompressionLevel: uint8_t (0=Store, 1=Fast, 6=Standard, 9=Ultra Solid)     |
|    - HeaderCRC: uint32_t (CRC32 Checksum)                                      |
|    - TotalOriginalBytes: uint64_t                                              |
|    - TotalCompressedBytes: uint64_t                                            |
|    - TotalFiles: uint32_t                                                      |
|    - CatalogOffset: uint64_t (Byte offset of embedded catalog)                 |
|    - CatalogCompressedBytes: uint32_t                                          |
|    - CatalogOriginalBytes: uint32_t                                            |
|    - CryptoSalt: uint8_t[16] (PBKDF2 cryptographic salt)                       |
+--------------------------------------------------------------------------------+
| 2. Solid High-Ratio Compressed Payload Stream                                  |
|    - All file contents packed into unified lossless solid stream.              |
+--------------------------------------------------------------------------------+
| 3. Compressed Catalog & File Offset Index (at CatalogOffset)                   |
|    - Per-file relative paths, byte stream offsets, sizes, SHA-256 hashes,     |
|      timestamps, and attributes.                                               |
+--------------------------------------------------------------------------------+
```

---

## Directory Structure

```
PreserveDataStudio/
├── build.bat                   # 1-Click MSVC 2026 build script
├── build_test.bat              # Engine test suite compile & run script
├── CMakeLists.txt              # Standard CMake build definition
├── bin/
│   └── PreserveDataStudio.exe  # Compiled native application executable
├── src/
│   ├── main.cpp                # Win32 entry point & DirectX 11 pipeline
│   ├── engine/
│   │   ├── BackupEngine.hpp/.cpp    # Multi-threaded backup executor (.pdi)
│   │   ├── RestoreEngine.hpp/.cpp   # Full/selective restore executor
│   │   ├── Catalog.hpp/.cpp         # Manifest JSON models & stream index
│   │   ├── CryptoHash.hpp/.cpp      # Windows BCrypt SHA-256 & AES-256
│   │   ├── Compressor.hpp/.cpp      # Proprietary .pdi solid engine & Miniz
│   │   ├── HealthChecker.hpp/.cpp   # Deep .pdi image integrity scanner
│   │   ├── TaskScheduler.hpp/.cpp   # Background task automation
│   │   └── ActivityLog.hpp/.cpp     # Persistent history log
│   └── ui/
│       ├── AppUI.hpp/.cpp           # Main UI controller & views
│       ├── FileDialogs.hpp          # Modern Windows native shell pickers
│       └── Theme.hpp                # Dark Obsidian glassmorphic styling
├── tests/
│   └── test_engine.cpp         # Automated end-to-end engine validation suite
└── third_party/
    ├── imgui/                  # Dear ImGui + Win32/DX11 backends
    ├── miniz/                  # DEFLATE / ZIP compression library
    └── json/                   # nlohmann/json parser
```

---

## Building & Running

### Option 1: 1-Click Batch Build (Recommended)
Open Command Prompt / PowerShell and execute:
```cmd
build.bat
```
The compiled executable will be generated at `bin\PreserveDataStudio.exe`.

### Option 2: Running Unit Tests
To verify all `.pdi` image engine functionality (SHA-256 calculation, Solid `.pdi` creation, proprietary header check, health check, selective restore, AES-256 encryption):
```cmd
build_test.bat
```

### Option 3: Standard CMake Build
```cmd
mkdir build
cd build
cmake ..
cmake --build . --config Release
```
