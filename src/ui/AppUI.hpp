#pragma once

#include <string>
#include <vector>
#include <memory>
#include <map>
#include <filesystem>
#include <windows.h>
#include <shellapi.h>
#include "../engine/BackupEngine.hpp"
#include "../engine/RestoreEngine.hpp"
#include "../engine/TaskScheduler.hpp"
#include "../engine/HealthChecker.hpp"
#include "../engine/ActivityLog.hpp"
#include "../engine/AppSettings.hpp"
#include "../engine/ShellAssociation.hpp"
#include "../engine/UpdateChecker.hpp"
#include "Theme.hpp"
#include "Localization.hpp"
#include "Icons.hpp"
#include "StorageManager.hpp"

namespace PreserveData {

enum class AppTab {
    Dashboard,
    BackupWizard,
    RestoreStudio,
    Profiles,
    HealthCheck,
    History,
    Settings
};

struct FileTreeNode {
    std::string name;
    std::string relativePath;
    bool isFolder = false;
    uint64_t sizeBytes = 0;
    std::string sha256;
    int64_t lastModifiedTime = 0;
    bool isSelected = true;
    std::vector<FileTreeNode> children;
};

struct DiskExplorerNode {
    std::string name;             // e.g. "Local Disk (C:)" or "Documents" or "report.docx"
    std::string fullPath;         // e.g. "C:\\" or "C:\\Users\\mohit\\Documents"
    bool isDrive = false;
    bool isDirectory = false;
    uint64_t sizeBytes = 0;
    int64_t lastModified = 0;
    bool isSelected = false;
    bool isPopulated = false;     // Loaded on-demand when expanded
    std::vector<DiskExplorerNode> children;
};

class AppUI {
public:
    AppUI();
    ~AppUI();

    void Initialize(HWND hwnd);
    void Render(HWND hwnd);

    void ShowToast(const std::string& message, bool isError = false);
    void SwitchTab(AppTab tab);
    void OpenArchiveDirectly(const std::filesystem::path& archivePath);
    void SetLogoTexture(void* srv, int w, int h) {
        m_logoTexture = srv;
        m_logoWidth = w;
        m_logoHeight = h;
    }
    void RescanConnectedStorage();
    void SetBackupTargetDrive(const std::string& driveRoot);
    void SetBackupSourceDrive(const std::string& driveRoot);

private:
    void RenderSidebar();
    void RenderDashboard();
    void RenderBackupWizard(HWND hwnd);
    void RenderRestoreStudio(HWND hwnd);
    void RenderProfiles(HWND hwnd);
    void RenderHealthCheck(HWND hwnd);
    void RenderHistory();
    void RenderSettings(HWND hwnd);
    void RenderActiveProgressModal();
    void RenderToast();
    void RenderProfileModal(HWND hwnd);
    void RenderFeedbackModal();

    // Helpers
    void BuildRestoreTree(const BackupManifest& manifest);
    void RenderTreeNode(FileTreeNode& node);
    void SetAllChildrenSelected(FileTreeNode& node, bool selected);
    void CollectSelectedPaths(const FileTreeNode& node, std::vector<std::string>& outPaths);
    size_t CountSelectedFiles(const FileTreeNode& node, uint64_t& outBytes);

    // In-App Disk & File Explorer Tree Helpers
    void InitializeDiskRoots();
    void PopulateDirectoryNode(DiskExplorerNode& node);
    void RenderDiskExplorerNode(DiskExplorerNode& node, int depth = 0);
    void SetDiskNodeSelected(DiskExplorerNode& node, bool selected);
    void CollectSelectedSourcesFromDisks(const std::vector<DiskExplorerNode>& roots, std::vector<std::string>& outSources);
    size_t CountSelectedDiskItems(const std::vector<DiskExplorerNode>& roots, uint64_t& outBytes, size_t& outFolderCount);
    void SetAllDisksSelected(bool selected);
    void SelectSpecialFolder(const std::string& targetPath);

    // Core Engine Instances
    std::unique_ptr<BackupEngine> m_backupEngine;
    std::unique_ptr<RestoreEngine> m_restoreEngine;
    std::unique_ptr<TaskScheduler> m_taskScheduler;

    // Navigation
    AppTab m_activeTab = AppTab::Dashboard;

    // Backup Wizard State & In-App Disk Explorer State
    char m_wizardProfileName[128] = "My Backup";
    std::vector<std::string> m_wizardSources;
    char m_wizardDestDir[512] = "C:\\PreserveData_Backups";
    int m_wizardBackupType = 0; // 0=Full, 1=Incremental, 2=Differential
    int m_wizardCompression = 4; // 0=Store, 1=Fast, 2=Standard, 3=Maximum, 4=Ultra Max LZMA2 9e
    bool m_wizardEncrypt = false;
    char m_wizardPassword[128] = "";
    char m_wizardExcludePattern[256] = "*.tmp, .git, node_modules";
    std::vector<DiskExplorerNode> m_diskRoots;
    bool m_disksInitialized = false;
    char m_explorerFilter[128] = "";

    // Restore Studio State
    char m_restoreArchivePath[512] = "";
    char m_restoreDestDir[512] = "";
    bool m_restoreToOriginal = false;
    int m_restoreConflictPolicy = 0; // 0=Overwrite, 1=Skip, 2=KeepBoth
    bool m_restoreVerifyHash = true;
    char m_restorePassword[128] = "";
    BackupManifest m_loadedRestoreManifest;
    bool m_hasLoadedManifest = false;
    FileTreeNode m_restoreRootNode;
    std::string m_restoreStatusMessage;

    // Health Check State
    char m_healthArchivePath[512] = "";
    char m_healthPassword[128] = "";
    ArchiveHealthReport m_healthReport;
    bool m_hasHealthReport = false;
    bool m_isCheckingHealth = false;

    // Settings State
    char m_settingsDestDir[512] = "C:\\PreserveData_Backups";
    int m_settingsTheme = 0;
    int m_settingsLangIdx = 0;
    int m_settingsCores = 0;
    bool m_settingsVerifyHash = true;
    bool m_settingsSound = true;
    bool m_settingsAutoAssociate = true;
    bool m_showFeedbackModal = false;
    char m_feedbackUserEmail[128] = "";
    char m_feedbackUserMessage[1024] = "";

    // Update Checker State & Modals
    bool m_showUpdateModal = false;
    bool m_isCheckingUpdate = false;
    UpdateInfo m_currentUpdateInfo;
    bool m_settingsAutoCheckUpdates = true;
    int m_settingsUpdateChannel = 0;

    void TriggerCheckForUpdates(bool showToastIfUpToDate = true);
    void RenderUpdateModal();

    // Profile Editor Modal State
    bool m_showProfileModal = false;
    bool m_isEditingProfile = false;
    BackupProfile m_editingProfile;

    // Task Progress Modal State
    bool m_showProgressModal = false;
    bool m_isBackupModal = true;

    // Toast Notification
    std::string m_toastMessage;
    bool m_toastIsError = false;
    float m_toastTimer = 0.0f;

    // Quick Stats Cache
    uint64_t m_cachedTotalProtectedBytes = 0;
    size_t m_cachedTotalBackupsCount = 0;
    std::string m_cachedLastBackupTime = "Never";

    // Application Logo GPU Texture
    void* m_logoTexture = nullptr;
    int m_logoWidth = 0;
    int m_logoHeight = 0;

    // Attached & External Storage Devices
    std::vector<StorageDeviceInfo> m_connectedDrives;
    bool m_storageScanned = false;
};

} // namespace PreserveData
