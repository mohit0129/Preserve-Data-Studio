# Preserve Data Studio — Help & User Guide

## 1. Getting Started
1. **Create a Backup**: Open the **Backup** tab, select the folders or files to protect, choose a destination vault directory, select a compression tier, and start the backup. Optionally enable AES-256 encryption (`PDCRYPT02`) and save as a scheduled Profile.
2. **Restore Files**: Open the **Restore** tab, choose a `.pdi`, `.pvault`, or `.zip` archive, enter your password if encrypted, and restore the entire archive or selected files only.
3. **Verify Integrity**: Use **Health Check** (or **Other Tools -> Check Image**) to validate sealing (`PDSEAL01`), CRC32 block integrity, and SHA-256 checksums without modifying data.
4. **Administrator Elevation**: Preserve Data Studio launches as Administrator so Windows recovery operations (BCD boot menu, raw MBR inspection, VSS/WMI repair, and volume formatting) work reliably.

## 2. Backup & Compression Engine
- **Format**: `PDSIMG05` multi-core chunked archive format with bounded RAM and FastCDC content-defined deduplication.
- **Compression Tiers**:
  - `0 — Store`: Fastest, zero compression overhead.
  - `1 — Fast (XPRESS)`: Low CPU usage for rapid backups.
  - `2 — Standard (DEFLATE)`: Balanced speed and compression ratio.
  - `3 — Maximum (LZMA Fast)`: Stronger compression savings.
  - `4 — Extreme (LZMA Deep)`: Highest compression ratio.
- **Backup Modes**: Full (standalone), Incremental (changes since last backup), and Differential (changes since base Full archive).

## 3. Other Tools Suite (14 Native Utilities)
- **Recovery & Boot**: Emergency Disk (ISO-9660 + Joliet / portable USB kit), Add Boot Menu (BCD), PXE Server (UDP TFTP + ProxyDHCP).
- **Archive & Storage**: Mount/Unmount Image, Merge Image, Delete Image, Check Image, Import/Export Tasks, Storage Path Management.
- **Disk & Windows Service Repair**: Wipe Drive, Rebuild MBR, Repair VSS, Repair WMI, View Logs.

## 4. Automatic GitHub Updates & Support
- When enabled in **Settings -> Support, Updates & Diagnostics**, Preserve Data Studio checks GitHub Releases automatically on startup, downloads newer Windows packages in the background, and installs them when the application restarts.
- Support Email: `support@preservedata.studio`
- GitHub Releases: `https://github.com/mohit0129/Preserve-Data-Studio/releases`
