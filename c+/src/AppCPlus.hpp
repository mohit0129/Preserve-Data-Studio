#pragma once

#include <atomic>
#include <filesystem>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
#include <windows.h>

#include "engine/ActivityLog.hpp"
#include "engine/BackupEngine.hpp"
#include "engine/ExtData.hpp"
#include "engine/HealthChecker.hpp"
#include "engine/RestoreEngine.hpp"
#include "engine/SystemImageEngine.hpp"
#include "engine/SystemTools.hpp"
#include "engine/TaskScheduler.hpp"
#include "ui/StorageManager.hpp"

namespace PreserveDataCPlus {

enum class TabId {
    Dashboard = 0,
    Backup,
    Restore,
    Profiles,
    HealthCheck,
    History,
    OtherTools,
    Settings
};

enum class BackupModeId {
    System = 0,
    DiskPartition = 1,
    File = 2
};

enum class ToolModalId {
    None = -1,
    EmergencyDisk = 0,
    AddBootMenu,
    ImportExportTasks,
    MountUnmountImage,
    MergeImage,
    DeleteImage,
    CheckImage,
    StoragePathManagement,
    WipeDrive,
    RebuildMbr,
    RepairVss,
    RepairWmi,
    PxeServer,
    ViewLogs
};

class AppCPlus {
public:
    AppCPlus();
    ~AppCPlus();

    void Initialize(HWND hwnd);
    void Shutdown();
    void Render();
    bool HasActiveWork() const;

private:
    void RefreshDrives();
    void RefreshHistoryAndStats();
    void RefreshSystemPlanAsync();
    void RefreshSystemDisksAsync();
    void LoadInfoDocs();
    void RenderTopBar();
    void RenderSidebar();
    void RenderDashboard();
    void RenderBackupWizard();
    void RenderRestoreStudio();
    void RenderProfiles();
    void RenderHealthCheck();
    void RenderHistory();
    void RenderOtherTools();
    void RenderSettings();
    void RenderToolModal();
    void RenderHelpModal();
    void RenderTermsModal();
    void RenderToast();
    void SetToast(const std::string& msg, bool isError = false);

    HWND m_hwnd = nullptr;
    TabId m_activeTab = TabId::Dashboard;
    BackupModeId m_backupMode = BackupModeId::File;
    ToolModalId m_activeToolModal = ToolModalId::None;
    bool m_showHelpModal = false;
    bool m_showTermsModal = false;
    int m_themeId = 0;

    PreserveData::ExtDataInfo m_ext{};
    PreserveData::BackupEngine m_backupEngine;
    PreserveData::RestoreEngine m_restoreEngine;
    PreserveData::TaskScheduler m_scheduler;

    std::vector<PreserveData::StorageDeviceInfo> m_drives;
    std::vector<PreserveData::LogEvent> m_events;
    PreserveData::BackupSummaryStats m_stats;
    std::vector<PreserveData::BackupProfile> m_profiles;

    // System / Disk imaging state
    mutable std::mutex m_dataMutex;
    std::atomic<bool> m_needsHistoryRefresh{false};
    PreserveData::SystemBackupPlan m_sysPlan;
    std::atomic<bool> m_sysPlanLoaded{false};
    std::atomic<bool> m_sysPlanBusy{false};
    std::thread m_sysPlanThread;
    std::vector<PreserveData::SystemDiskInfo> m_sysDisks;
    std::atomic<bool> m_sysDisksLoaded{false};
    std::atomic<bool> m_sysDisksBusy{false};
    std::thread m_sysDisksThread;
    std::set<std::string> m_selectedRawParts;

    // Backup form state
    char m_profileName[128] = "My Backup";
    char m_destDir[512] = "";
    char m_password[128] = "";
    bool m_encrypt = false;
    int m_compressionLevel = 2; // 0..4
    int m_backupType = 0;       // 0 Full, 1 Inc, 2 Diff
    std::vector<std::string> m_fileSources;

    // Restore form state
    char m_restorePath[512] = "";
    char m_restoreDest[512] = "";
    char m_restorePass[128] = "";
    bool m_restoreSysDetected = false;
    PreserveData::SystemImageManifestInfo m_loadedSysManifest;
    int m_restoreTargetDisk = 0;
    int m_restoreSourcePartIdx = -1;
    std::string m_restoreFileSummary;

    // Health Check state
    char m_healthPath[512] = "";
    char m_healthPass[128] = "";
    std::string m_healthSummary;
    bool m_healthOk = false;
    std::atomic<bool> m_healthHasResult{false};
    std::atomic<bool> m_healthBusy{false};
    std::thread m_healthThread;

    // Other Tools shared state
    char m_toolSearch[128] = "";
    char m_toolPathA[512] = "";
    char m_toolPathB[512] = "";
    char m_toolText[128] = "";
    std::string m_toolResult;
    bool m_toolResultOk = true;
    int m_toolFlag = 0;
    std::vector<std::string> m_mergeInputs;

    // Help & Terms markdown loaded from app_info/
    std::string m_helpText;
    std::string m_termsText;

    // Toast
    std::string m_toastMsg;
    bool m_toastIsError = false;
    std::atomic<ULONGLONG> m_toastUntilTick{0};
};

} // namespace PreserveDataCPlus
