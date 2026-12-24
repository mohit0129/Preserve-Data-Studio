#pragma once

#include <stdint.h>
#include <stddef.h>

#ifdef _WIN32
#ifdef PDS_BUILD_DLL
#define PDS_API __declspec(dllexport)
#else
#define PDS_API __declspec(dllimport)
#endif
#else
#define PDS_API __attribute__((visibility("default")))
#endif

#ifdef __cplusplus
extern "C" {
#endif

// Memory helpers for pure-Dart FFI without external packages
PDS_API void* pds_alloc(size_t size);
PDS_API void pds_free(void* ptr);
PDS_API void pds_free_string(const char* str);

// Lifecycle
PDS_API void pds_initialize(const char* workingDirUtf8);
PDS_API void pds_shutdown(void);

// System & Storage
PDS_API const char* pds_get_system_info_json(void);
PDS_API const char* pds_get_connected_drives_json(void);
PDS_API const char* pds_list_directory_json(const char* pathUtf8);

// Settings, Updates, ExtData, Shell Integration & Diagnostics
PDS_API const char* pds_get_settings_json(void);
PDS_API int32_t pds_save_settings_json(const char* settingsJsonUtf8);
PDS_API const char* pds_get_ext_data_json(void);
PDS_API int32_t pds_register_shell_association(void);
PDS_API int32_t pds_show_not_installed_dialog(const char* targetFileUtf8);
PDS_API const char* pds_check_updates_json(int32_t channel);
PDS_API int32_t pds_save_diagnostic_report(const char* emailUtf8, const char* messageUtf8);

// Native Windows Dialogs & Shell
PDS_API const char* pds_select_folder_dialog(uintptr_t hwndVal, const char* titleUtf8);
PDS_API const char* pds_select_folder_in_dir_dialog(uintptr_t hwndVal, const char* titleUtf8, const char* initialDirUtf8);
PDS_API const char* pds_select_files_dialog(
    uintptr_t hwndVal,
    const char* titleUtf8,
    const char* filterNameUtf8,
    const char* filterSpecUtf8,
    int32_t allowMulti
);
PDS_API const char* pds_select_files_in_dir_dialog(
    uintptr_t hwndVal,
    const char* titleUtf8,
    const char* filterNameUtf8,
    const char* filterSpecUtf8,
    int32_t allowMulti,
    const char* initialDirUtf8
);
PDS_API const char* pds_select_save_file_dialog(
    uintptr_t hwndVal,
    const char* titleUtf8,
    const char* filterNameUtf8,
    const char* filterSpecUtf8,
    const char* defaultExtUtf8,
    const char* defaultNameUtf8,
    const char* initialDirUtf8
);
PDS_API int32_t pds_open_in_explorer(const char* pathOrUrlUtf8, int32_t createDirIfMissing);

// Backup, Estimation & Restore Execution
PDS_API int32_t pds_get_busy_flags(void);
PDS_API const char* pds_estimate_backup_json(const char* configJsonUtf8);
PDS_API void pds_cancel_estimate(void);
PDS_API int32_t pds_start_backup_json(const char* configJsonUtf8);
PDS_API int32_t pds_start_restore_json(const char* configJsonUtf8);
PDS_API const char* pds_get_task_progress_json(int32_t isBackup);
PDS_API void pds_toggle_pause(int32_t isBackup);
PDS_API void pds_request_cancel(int32_t isBackup);
PDS_API void pds_reset_task_progress(int32_t isBackup);

// Restore Tree Inspection & Health Check
PDS_API const char* pds_read_manifest_json(const char* archivePathUtf8);
PDS_API const char* pds_read_manifest_with_password_json(const char* archivePathUtf8, const char* passwordUtf8);
PDS_API const char* pds_verify_archive_json(const char* archivePathUtf8, const char* passwordUtf8);

// Profiles & Scheduler
PDS_API const char* pds_get_profiles_json(void);
PDS_API int32_t pds_add_or_update_profile_json(const char* profileJsonUtf8);
PDS_API int32_t pds_delete_profile(const char* profileIdUtf8);
PDS_API int32_t pds_run_profile(const char* profileIdUtf8);

// Activity Log & Persistent Backup Summary Stats
PDS_API const char* pds_get_activity_log_json(void);
PDS_API const char* pds_get_backup_stats_json(void);
PDS_API void pds_clear_activity_log(void);

// Other Tools Suite (Emergency Disk, Boot Menu, Import/Export Tasks, Mount, Merge, Delete, Storage, Wipe, MBR, VSS, WMI, PXE, Logs)
PDS_API int32_t pds_tool_is_elevated(void);
PDS_API const char* pds_tool_exec_action_json(const char* actionJsonUtf8);
PDS_API const char* pds_tool_get_boot_menu_json(int32_t attemptElev);
PDS_API const char* pds_tool_get_mount_state_json(void);
PDS_API const char* pds_tool_scan_catalog_json(const char* dirsJsonUtf8);
PDS_API const char* pds_tool_get_storage_paths_json(void);
PDS_API int32_t pds_tool_wipe_free_space_start(const char* driveRootUtf8, int32_t passes);
PDS_API const char* pds_tool_wipe_progress_json(void);
PDS_API void pds_tool_wipe_cancel(void);
PDS_API const char* pds_tool_inspect_disks_mbr_json(int32_t diskNumOrMinus1);
PDS_API const char* pds_tool_inspect_disks_mbr_ex_json(int32_t diskNumOrMinus1, int32_t attemptElev);
PDS_API const char* pds_tool_query_vss_json(int32_t deepScan);
PDS_API const char* pds_tool_query_wmi_json(void);
PDS_API const char* pds_tool_query_wmi_ex_json(int32_t attemptElev);
PDS_API const char* pds_tool_pxe_control_json(const char* cmdJsonUtf8);
PDS_API const char* pds_tool_get_logs_json(int32_t maxLines);

// System / Disk / Partition Block-Level Imaging Engine (PDSYS01 + Live VSS)
PDS_API int32_t pds_sysimg_is_system_image(const char* pathUtf8);
PDS_API const char* pds_sysimg_disks_json(void);
PDS_API const char* pds_sysimg_plan_json(void);
PDS_API const char* pds_sysimg_read_manifest_json(const char* pathUtf8, const char* passwordUtf8);
PDS_API const char* pds_sysimg_verify_json(const char* pathUtf8, const char* passwordUtf8);
PDS_API const char* pds_sysimg_start_backup_json(const char* reqJsonUtf8);
PDS_API const char* pds_sysimg_start_restore_json(const char* reqJsonUtf8);
PDS_API const char* pds_sysimg_progress_json(void);
PDS_API void pds_sysimg_cancel(void);
PDS_API void pds_sysimg_reset(void);

// Lightweight Background Core C++ Engine Daemon (PreserveDataEngine.exe)
PDS_API const char* pds_daemon_request_json(const char* requestJsonUtf8, int32_t timeoutMs);
PDS_API int32_t pds_daemon_start(const char* exeDirUtf8);
PDS_API int32_t pds_daemon_stop(void);
PDS_API int32_t pds_daemon_get_autostart(void);
PDS_API int32_t pds_daemon_set_autostart(int32_t enabled, const char* exeDirUtf8);

#ifdef __cplusplus
}
#endif
