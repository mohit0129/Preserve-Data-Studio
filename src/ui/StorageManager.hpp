#pragma once
#include <windows.h>
#include <winioctl.h>
#include <string>
#include <vector>
#include <filesystem>
#include <algorithm>

namespace PreserveData {

enum class StorageCategory {
    InternalDisk,
    ExternalUsb,
    RemovableDrive,
    NetworkShare,
    OpticalDrive,
    RamDisk,
    Unknown
};

struct StorageDeviceInfo {
    std::string rootPath;        // e.g. "C:\\" or "E:\\"
    std::string driveLetter;     // e.g. "C:" or "E:"
    std::string volumeLabel;     // e.g. "Windows", "Samsung T7", "SanDisk USB"
    std::string fileSystem;      // e.g. "NTFS", "exFAT", "FAT32"
    StorageCategory category = StorageCategory::InternalDisk;
    std::string categoryLabel;   // e.g. "External USB / SSD", "Local Fixed Disk"
    uint64_t totalBytes = 0;
    uint64_t freeBytes = 0;
    uint64_t usedBytes = 0;
    float usedPercent = 0.0f;
    bool isReady = false;
    bool isExternal = false;
    bool isSystemDrive = false;
};

class StorageManager {
public:
    static std::vector<StorageDeviceInfo> DetectConnectedDrives() {
        std::vector<StorageDeviceInfo> result;

        // Detect system drive letter
        wchar_t sysWinDir[MAX_PATH] = { 0 };
        GetWindowsDirectoryW(sysWinDir, MAX_PATH);
        std::wstring sysDriveLetter = L"C:";
        if (wcslen(sysWinDir) >= 2 && sysWinDir[1] == L':') {
            sysDriveLetter = std::wstring(sysWinDir, 2);
        }

        wchar_t driveBuffer[512] = { 0 };
        DWORD bufferLen = GetLogicalDriveStringsW(512, driveBuffer);
        wchar_t* pDrive = driveBuffer;

        while (bufferLen > 0 && *pDrive) {
            std::wstring driveW = pDrive; // e.g. L"E:\\"
            char utf8Drive[64] = { 0 };
            WideCharToMultiByte(CP_UTF8, 0, driveW.c_str(), -1, utf8Drive, sizeof(utf8Drive), NULL, NULL);
            std::string rootStr = utf8Drive;
            std::string letterStr = rootStr.substr(0, 2);

            StorageDeviceInfo info;
            info.rootPath = rootStr;
            info.driveLetter = letterStr;
            info.isSystemDrive = (_wcsicmp(driveW.substr(0, 2).c_str(), sysDriveLetter.c_str()) == 0);

            UINT driveType = GetDriveTypeW(driveW.c_str());

            // Query Bus Type to check for USB / External bus
            bool isUsbBus = false;
            std::wstring devicePath = L"\\\\.\\" + driveW.substr(0, 2);
            HANDLE hDevice = CreateFileW(
                devicePath.c_str(),
                0,
                FILE_SHARE_READ | FILE_SHARE_WRITE,
                NULL,
                OPEN_EXISTING,
                0,
                NULL
            );

            if (hDevice != INVALID_HANDLE_VALUE) {
                STORAGE_PROPERTY_QUERY query = {};
                query.PropertyId = StorageDeviceProperty;
                query.QueryType = PropertyStandardQuery;

                uint8_t buffer[1024] = { 0 };
                DWORD bytesReturned = 0;
                if (DeviceIoControl(
                    hDevice,
                    IOCTL_STORAGE_QUERY_PROPERTY,
                    &query,
                    sizeof(query),
                    buffer,
                    sizeof(buffer),
                    &bytesReturned,
                    NULL))
                {
                    STORAGE_DEVICE_DESCRIPTOR* desc = (STORAGE_DEVICE_DESCRIPTOR*)buffer;
                    if (desc->BusType == BusTypeUsb || desc->BusType == BusType1394 || desc->BusType == BusTypeSd) {
                        isUsbBus = true;
                    }
                }
                CloseHandle(hDevice);
            }

            if (driveType == DRIVE_REMOVABLE || isUsbBus) {
                info.category = StorageCategory::ExternalUsb;
                info.categoryLabel = isUsbBus ? "External USB Storage" : "Removable Flash Drive";
                info.isExternal = true;
            } else if (driveType == DRIVE_REMOTE) {
                info.category = StorageCategory::NetworkShare;
                info.categoryLabel = "Network Storage Share";
                info.isExternal = true;
            } else if (driveType == DRIVE_CDROM) {
                info.category = StorageCategory::OpticalDrive;
                info.categoryLabel = "Optical / ISO Disk";
                info.isExternal = true;
            } else if (driveType == DRIVE_RAMDISK) {
                info.category = StorageCategory::RamDisk;
                info.categoryLabel = "RAM Disk";
                info.isExternal = false;
            } else {
                info.category = StorageCategory::InternalDisk;
                info.categoryLabel = info.isSystemDrive ? "Windows System Disk" : "Internal Local Disk";
                info.isExternal = false;
            }

            // Volume Info
            wchar_t volumeName[MAX_PATH] = { 0 };
            wchar_t fsName[MAX_PATH] = { 0 };
            DWORD serialNumber = 0, maxComponentLen = 0, flags = 0;
            if (GetVolumeInformationW(driveW.c_str(), volumeName, MAX_PATH, &serialNumber, &maxComponentLen, &flags, fsName, MAX_PATH)) {
                char utf8Vol[MAX_PATH] = { 0 };
                char utf8Fs[MAX_PATH] = { 0 };
                WideCharToMultiByte(CP_UTF8, 0, volumeName, -1, utf8Vol, MAX_PATH, NULL, NULL);
                WideCharToMultiByte(CP_UTF8, 0, fsName, -1, utf8Fs, MAX_PATH, NULL, NULL);
                info.volumeLabel = utf8Vol;
                info.fileSystem = utf8Fs;
            }

            if (info.volumeLabel.empty()) {
                if (info.isSystemDrive) {
                    info.volumeLabel = "Windows OS System";
                } else if (info.category == StorageCategory::ExternalUsb) {
                    info.volumeLabel = "External Drive (" + info.driveLetter + ")";
                } else if (info.category == StorageCategory::NetworkShare) {
                    info.volumeLabel = "Remote Share (" + info.driveLetter + ")";
                } else {
                    info.volumeLabel = "Local Volume (" + info.driveLetter + ")";
                }
            }

            // Disk Space Free/Total
            ULARGE_INTEGER freeBytesAvail, totalBytes, totalFreeBytes;
            if (GetDiskFreeSpaceExW(driveW.c_str(), &freeBytesAvail, &totalBytes, &totalFreeBytes)) {
                info.totalBytes = totalBytes.QuadPart;
                info.freeBytes = freeBytesAvail.QuadPart;
                if (info.totalBytes >= info.freeBytes) {
                    info.usedBytes = info.totalBytes - info.freeBytes;
                }
                if (info.totalBytes > 0) {
                    info.usedPercent = (float)((double)info.usedBytes / (double)info.totalBytes);
                }
                info.isReady = true;
            } else {
                info.isReady = false;
            }

            result.push_back(info);
            pDrive += wcslen(pDrive) + 1;
        }

        // Sort: External/Removable first, then Local disks
        std::stable_sort(result.begin(), result.end(), [](const StorageDeviceInfo& a, const StorageDeviceInfo& b) {
            if (a.isExternal != b.isExternal) return a.isExternal > b.isExternal;
            return a.driveLetter < b.driveLetter;
        });

        return result;
    }
};

} // namespace PreserveData
