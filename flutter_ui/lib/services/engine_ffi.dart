import 'dart:convert';
import 'dart:ffi';
import 'dart:io';
import 'dart:isolate';
import 'package:flutter/services.dart';
import '../models/engine_models.dart';

typedef _AllocNative = Pointer<Uint8> Function(IntPtr size);
typedef _AllocDart = Pointer<Uint8> Function(int size);

typedef _FreeNative = Void Function(Pointer<Void> ptr);
typedef _FreeDart = void Function(Pointer<Void> ptr);

typedef _VoidStrNative = Void Function(Pointer<Uint8> str);
typedef _VoidStrDart = void Function(Pointer<Uint8> str);

typedef _VoidVoidNative = Void Function();
typedef _VoidVoidDart = void Function();

typedef _StrVoidNative = Pointer<Uint8> Function();
typedef _StrVoidDart = Pointer<Uint8> Function();

typedef _StrStrNative = Pointer<Uint8> Function(Pointer<Uint8> a);
typedef _StrStrDart = Pointer<Uint8> Function(Pointer<Uint8> a);

typedef _StrStrStrNative = Pointer<Uint8> Function(
    Pointer<Uint8> a, Pointer<Uint8> b);
typedef _StrStrStrDart = Pointer<Uint8> Function(
    Pointer<Uint8> a, Pointer<Uint8> b);

typedef _StrIntNative = Pointer<Uint8> Function(Int32 v);
typedef _StrIntDart = Pointer<Uint8> Function(int v);

typedef _StrIntIntNative = Pointer<Uint8> Function(Int32 a, Int32 b);
typedef _StrIntIntDart = Pointer<Uint8> Function(int a, int b);

typedef _IntStrNative = Int32 Function(Pointer<Uint8> a);
typedef _IntStrDart = int Function(Pointer<Uint8> a);

typedef _IntVoidNative = Int32 Function();
typedef _IntVoidDart = int Function();

typedef _VoidIntNative = Void Function(Int32 v);
typedef _VoidIntDart = void Function(int v);

typedef _IntStrIntNative = Int32 Function(Pointer<Uint8> a, Int32 b);
typedef _IntStrIntDart = int Function(Pointer<Uint8> a, int b);

typedef _IntStrStrNative = Int32 Function(Pointer<Uint8> a, Pointer<Uint8> b);
typedef _IntStrStrDart = int Function(Pointer<Uint8> a, Pointer<Uint8> b);

typedef _StrStrIntNative = Pointer<Uint8> Function(Pointer<Uint8> a, Int32 b);
typedef _StrStrIntDart = Pointer<Uint8> Function(Pointer<Uint8> a, int b);

typedef _IntIntStrNative = Int32 Function(Int32 a, Pointer<Uint8> b);
typedef _IntIntStrDart = int Function(int a, Pointer<Uint8> b);

typedef _FolderDlgNative = Pointer<Uint8> Function(
    IntPtr hwnd, Pointer<Uint8> title);
typedef _FolderDlgDart = Pointer<Uint8> Function(int hwnd, Pointer<Uint8> title);

typedef _FolderInDirDlgNative = Pointer<Uint8> Function(
    IntPtr hwnd, Pointer<Uint8> title, Pointer<Uint8> initDir);
typedef _FolderInDirDlgDart = Pointer<Uint8> Function(
    int hwnd, Pointer<Uint8> title, Pointer<Uint8> initDir);

typedef _FilesDlgNative = Pointer<Uint8> Function(IntPtr hwnd,
    Pointer<Uint8> title, Pointer<Uint8> fName, Pointer<Uint8> fSpec, Int32 multi);
typedef _FilesDlgDart = Pointer<Uint8> Function(int hwnd, Pointer<Uint8> title,
    Pointer<Uint8> fName, Pointer<Uint8> fSpec, int multi);

typedef _FilesInDirDlgNative = Pointer<Uint8> Function(
    IntPtr hwnd,
    Pointer<Uint8> title,
    Pointer<Uint8> fName,
    Pointer<Uint8> fSpec,
    Int32 multi,
    Pointer<Uint8> initDir);
typedef _FilesInDirDlgDart = Pointer<Uint8> Function(
    int hwnd,
    Pointer<Uint8> title,
    Pointer<Uint8> fName,
    Pointer<Uint8> fSpec,
    int multi,
    Pointer<Uint8> initDir);

typedef _SaveFileDlgNative = Pointer<Uint8> Function(
    IntPtr hwnd,
    Pointer<Uint8> title,
    Pointer<Uint8> fName,
    Pointer<Uint8> fSpec,
    Pointer<Uint8> defExt,
    Pointer<Uint8> defName,
    Pointer<Uint8> initDir);
typedef _SaveFileDlgDart = Pointer<Uint8> Function(
    int hwnd,
    Pointer<Uint8> title,
    Pointer<Uint8> fName,
    Pointer<Uint8> fSpec,
    Pointer<Uint8> defExt,
    Pointer<Uint8> defName,
    Pointer<Uint8> initDir);

DynamicLibrary _openEngineLibrary() {
  final exeDir = File(Platform.resolvedExecutable).parent.path;
  final sep = Platform.pathSeparator;
  final libName = Platform.isWindows
      ? 'preserve_engine.dll'
      : (Platform.isMacOS
          ? 'libpreserve_engine.dylib'
          : 'libpreserve_engine.so');
  final osDir = Platform.isWindows
      ? 'windows'
      : (Platform.isMacOS ? 'macos' : 'linux');
  final candidates = <String>[
    '$exeDir$sep$libName',
    if (Platform.isLinux) '$exeDir${sep}lib$sep$libName',
    if (Platform.isMacOS) '$exeDir$sep..${sep}Frameworks$sep$libName',
    '${Directory.current.path}${sep}build$sep$osDir${sep}Release$sep$libName',
    '${Directory.current.path}${sep}build$sep$osDir$sep$libName',
    '${Directory.current.path}$sep..${sep}build$sep$osDir${sep}Release$sep$libName',
    '${Directory.current.path}$sep..${sep}build$sep$osDir$sep$libName',
    '${Directory.current.path}${sep}build${sep}Release$sep$libName',
    '${Directory.current.path}${sep}build$sep$libName',
    '${Directory.current.path}$sep..${sep}build${sep}Release$sep$libName',
    '${Directory.current.path}$sep..${sep}build$sep$libName',
    libName,
  ];
  for (final path in candidates) {
    if (File(path).existsSync()) {
      return DynamicLibrary.open(path);
    }
  }
  return DynamicLibrary.open(libName);
}

class EngineBridge {
  static final EngineBridge instance = EngineBridge._();

  late final DynamicLibrary _lib;
  late final _AllocDart _alloc;
  late final _FreeDart _free;
  late final _VoidStrDart _freeString;
  late final _VoidStrDart _initialize;
  late final _VoidVoidDart _shutdown;
  late final _StrVoidDart _getSystemInfoJson;
  late final _StrVoidDart _getConnectedDrivesJson;
  late final _StrStrDart _listDirectoryJson;
  late final _StrVoidDart _getSettingsJson;
  late final _IntStrDart _saveSettingsJson;
  late final _StrVoidDart _getExtDataJson;
  late final _IntVoidDart _registerShellAssociation;
  late final _IntStrDart _showNotInstalledDialog;
  late final _StrIntDart _checkUpdatesJson;
  late final _IntStrStrDart _saveDiagnosticReport;
  late final _FolderDlgDart _selectFolderDialog;
  late final _FolderInDirDlgDart _selectFolderInDirDialog;
  late final _FilesDlgDart _selectFilesDialog;
  late final _FilesInDirDlgDart _selectFilesInDirDialog;
  late final _IntStrIntDart _openInExplorer;
  late final _IntVoidDart _getBusyFlags;
  late final _StrStrDart _estimateBackupJson;
  late final _VoidVoidDart _cancelEstimate;
  late final _IntStrDart _startBackupJson;
  late final _IntStrDart _startRestoreJson;
  late final _StrIntDart _getTaskProgressJson;
  late final _VoidIntDart _togglePause;
  late final _VoidIntDart _requestCancel;
  late final _VoidIntDart _resetTaskProgress;
  late final _StrStrDart _readManifestJson;
  late final _StrStrStrDart _readManifestWithPasswordJson;
  late final _StrStrStrDart _verifyArchiveJson;
  late final _StrVoidDart _getProfilesJson;
  late final _IntStrDart _addOrUpdateProfileJson;
  late final _IntStrDart _deleteProfile;
  late final _IntStrDart _runProfile;
  late final _StrVoidDart _getActivityLogJson;
  late final _StrVoidDart _getBackupStatsJson;
  late final _VoidVoidDart _clearActivityLog;
  late final _SaveFileDlgDart _selectSaveFileDialog;
  late final _IntVoidDart _toolIsElevated;
  late final _StrStrDart _toolExecActionJson;
  late final _StrIntDart _toolGetBootMenuJson;
  late final _StrVoidDart _toolGetMountStateJson;
  late final _StrStrDart _toolScanCatalogJson;
  late final _StrVoidDart _toolGetStoragePathsJson;
  late final _IntStrIntDart _toolWipeFreeSpaceStart;
  late final _StrVoidDart _toolWipeProgressJson;
  late final _VoidVoidDart _toolWipeCancel;
  late final _StrIntIntDart _toolInspectDisksMbrExJson;
  late final _StrIntDart _toolQueryVssJson;
  late final _StrIntDart _toolQueryWmiExJson;
  late final _StrStrDart _toolPxeControlJson;
  late final _StrIntDart _toolGetLogsJson;
  late final _IntStrDart _sysImgIsSystemImage;
  late final _StrVoidDart _sysImgDisksJson;
  late final _StrVoidDart _sysImgPlanJson;
  late final _StrStrStrDart _sysImgReadManifestJson;
  late final _StrStrStrDart _sysImgVerifyJson;
  late final _StrStrDart _sysImgStartBackupJson;
  late final _StrStrDart _sysImgStartRestoreJson;
  late final _StrVoidDart _sysImgProgressJson;
  late final _VoidVoidDart _sysImgCancel;
  late final _VoidVoidDart _sysImgReset;
  late final _StrStrIntDart _daemonRequestJson;
  late final _IntStrDart _daemonStart;
  late final _IntVoidDart _daemonStop;
  late final _IntVoidDart _daemonGetAutostart;
  late final _IntIntStrDart _daemonSetAutostart;

  EngineBridge._() {
    _lib = _openEngineLibrary();
    _alloc = _lib.lookupFunction<_AllocNative, _AllocDart>('pds_alloc');
    _free = _lib.lookupFunction<_FreeNative, _FreeDart>('pds_free');
    _freeString =
        _lib.lookupFunction<_VoidStrNative, _VoidStrDart>('pds_free_string');
    _initialize =
        _lib.lookupFunction<_VoidStrNative, _VoidStrDart>('pds_initialize');
    _shutdown =
        _lib.lookupFunction<_VoidVoidNative, _VoidVoidDart>('pds_shutdown');
    _getSystemInfoJson = _lib
        .lookupFunction<_StrVoidNative, _StrVoidDart>('pds_get_system_info_json');
    _getConnectedDrivesJson = _lib.lookupFunction<_StrVoidNative, _StrVoidDart>(
        'pds_get_connected_drives_json');
    _listDirectoryJson = _lib.lookupFunction<_StrStrNative, _StrStrDart>(
        'pds_list_directory_json');
    _getSettingsJson = _lib
        .lookupFunction<_StrVoidNative, _StrVoidDart>('pds_get_settings_json');
    _saveSettingsJson = _lib
        .lookupFunction<_IntStrNative, _IntStrDart>('pds_save_settings_json');
    _getExtDataJson = _lib
        .lookupFunction<_StrVoidNative, _StrVoidDart>('pds_get_ext_data_json');
    _registerShellAssociation =
        _lib.lookupFunction<_IntVoidNative, _IntVoidDart>(
            'pds_register_shell_association');
    _showNotInstalledDialog = _lib.lookupFunction<_IntStrNative, _IntStrDart>(
        'pds_show_not_installed_dialog');
    _checkUpdatesJson = _lib
        .lookupFunction<_StrIntNative, _StrIntDart>('pds_check_updates_json');
    _saveDiagnosticReport =
        _lib.lookupFunction<_IntStrStrNative, _IntStrStrDart>(
            'pds_save_diagnostic_report');
    _selectFolderDialog = _lib.lookupFunction<_FolderDlgNative, _FolderDlgDart>(
        'pds_select_folder_dialog');
    _selectFolderInDirDialog =
        _lib.lookupFunction<_FolderInDirDlgNative, _FolderInDirDlgDart>(
            'pds_select_folder_in_dir_dialog');
    _selectFilesDialog = _lib.lookupFunction<_FilesDlgNative, _FilesDlgDart>(
        'pds_select_files_dialog');
    _selectFilesInDirDialog =
        _lib.lookupFunction<_FilesInDirDlgNative, _FilesInDirDlgDart>(
            'pds_select_files_in_dir_dialog');
    _openInExplorer = _lib
        .lookupFunction<_IntStrIntNative, _IntStrIntDart>('pds_open_in_explorer');
    _getBusyFlags = _lib
        .lookupFunction<_IntVoidNative, _IntVoidDart>('pds_get_busy_flags');
    _estimateBackupJson = _lib
        .lookupFunction<_StrStrNative, _StrStrDart>('pds_estimate_backup_json');
    _cancelEstimate = _lib
        .lookupFunction<_VoidVoidNative, _VoidVoidDart>('pds_cancel_estimate');
    _startBackupJson = _lib
        .lookupFunction<_IntStrNative, _IntStrDart>('pds_start_backup_json');
    _startRestoreJson = _lib
        .lookupFunction<_IntStrNative, _IntStrDart>('pds_start_restore_json');
    _getTaskProgressJson = _lib.lookupFunction<_StrIntNative, _StrIntDart>(
        'pds_get_task_progress_json');
    _togglePause =
        _lib.lookupFunction<_VoidIntNative, _VoidIntDart>('pds_toggle_pause');
    _requestCancel =
        _lib.lookupFunction<_VoidIntNative, _VoidIntDart>('pds_request_cancel');
    _resetTaskProgress = _lib.lookupFunction<_VoidIntNative, _VoidIntDart>(
        'pds_reset_task_progress');
    _readManifestJson = _lib
        .lookupFunction<_StrStrNative, _StrStrDart>('pds_read_manifest_json');
    _readManifestWithPasswordJson =
        _lib.lookupFunction<_StrStrStrNative, _StrStrStrDart>(
            'pds_read_manifest_with_password_json');
    _verifyArchiveJson = _lib.lookupFunction<_StrStrStrNative, _StrStrStrDart>(
        'pds_verify_archive_json');
    _getProfilesJson = _lib
        .lookupFunction<_StrVoidNative, _StrVoidDart>('pds_get_profiles_json');
    _addOrUpdateProfileJson =
        _lib.lookupFunction<_IntStrNative, _IntStrDart>(
            'pds_add_or_update_profile_json');
    _deleteProfile =
        _lib.lookupFunction<_IntStrNative, _IntStrDart>('pds_delete_profile');
    _runProfile =
        _lib.lookupFunction<_IntStrNative, _IntStrDart>('pds_run_profile');
    _getActivityLogJson = _lib.lookupFunction<_StrVoidNative, _StrVoidDart>(
        'pds_get_activity_log_json');
    _getBackupStatsJson = _lib.lookupFunction<_StrVoidNative, _StrVoidDart>(
        'pds_get_backup_stats_json');
    _clearActivityLog = _lib.lookupFunction<_VoidVoidNative, _VoidVoidDart>(
        'pds_clear_activity_log');
    _selectSaveFileDialog =
        _lib.lookupFunction<_SaveFileDlgNative, _SaveFileDlgDart>(
            'pds_select_save_file_dialog');
    _toolIsElevated = _lib
        .lookupFunction<_IntVoidNative, _IntVoidDart>('pds_tool_is_elevated');
    _toolExecActionJson =
        _lib.lookupFunction<_StrStrNative, _StrStrDart>(
            'pds_tool_exec_action_json');
    _toolGetBootMenuJson =
        _lib.lookupFunction<_StrIntNative, _StrIntDart>(
            'pds_tool_get_boot_menu_json');
    _toolGetMountStateJson =
        _lib.lookupFunction<_StrVoidNative, _StrVoidDart>(
            'pds_tool_get_mount_state_json');
    _toolScanCatalogJson =
        _lib.lookupFunction<_StrStrNative, _StrStrDart>(
            'pds_tool_scan_catalog_json');
    _toolGetStoragePathsJson =
        _lib.lookupFunction<_StrVoidNative, _StrVoidDart>(
            'pds_tool_get_storage_paths_json');
    _toolWipeFreeSpaceStart =
        _lib.lookupFunction<_IntStrIntNative, _IntStrIntDart>(
            'pds_tool_wipe_free_space_start');
    _toolWipeProgressJson =
        _lib.lookupFunction<_StrVoidNative, _StrVoidDart>(
            'pds_tool_wipe_progress_json');
    _toolWipeCancel = _lib
        .lookupFunction<_VoidVoidNative, _VoidVoidDart>('pds_tool_wipe_cancel');
    _toolInspectDisksMbrExJson =
        _lib.lookupFunction<_StrIntIntNative, _StrIntIntDart>(
            'pds_tool_inspect_disks_mbr_ex_json');
    _toolQueryVssJson = _lib
        .lookupFunction<_StrIntNative, _StrIntDart>('pds_tool_query_vss_json');
    _toolQueryWmiExJson = _lib
        .lookupFunction<_StrIntNative, _StrIntDart>('pds_tool_query_wmi_ex_json');
    _toolPxeControlJson =
        _lib.lookupFunction<_StrStrNative, _StrStrDart>(
            'pds_tool_pxe_control_json');
    _toolGetLogsJson = _lib
        .lookupFunction<_StrIntNative, _StrIntDart>('pds_tool_get_logs_json');
    _sysImgIsSystemImage = _lib
        .lookupFunction<_IntStrNative, _IntStrDart>('pds_sysimg_is_system_image');
    _sysImgDisksJson = _lib
        .lookupFunction<_StrVoidNative, _StrVoidDart>('pds_sysimg_disks_json');
    _sysImgPlanJson = _lib
        .lookupFunction<_StrVoidNative, _StrVoidDart>('pds_sysimg_plan_json');
    _sysImgReadManifestJson = _lib.lookupFunction<_StrStrStrNative, _StrStrStrDart>(
        'pds_sysimg_read_manifest_json');
    _sysImgVerifyJson = _lib.lookupFunction<_StrStrStrNative, _StrStrStrDart>(
        'pds_sysimg_verify_json');
    _sysImgStartBackupJson = _lib.lookupFunction<_StrStrNative, _StrStrDart>(
        'pds_sysimg_start_backup_json');
    _sysImgStartRestoreJson = _lib.lookupFunction<_StrStrNative, _StrStrDart>(
        'pds_sysimg_start_restore_json');
    _sysImgProgressJson = _lib.lookupFunction<_StrVoidNative, _StrVoidDart>(
        'pds_sysimg_progress_json');
    _sysImgCancel = _lib
        .lookupFunction<_VoidVoidNative, _VoidVoidDart>('pds_sysimg_cancel');
    _sysImgReset = _lib
        .lookupFunction<_VoidVoidNative, _VoidVoidDart>('pds_sysimg_reset');
    _daemonRequestJson = _lib
        .lookupFunction<_StrStrIntNative, _StrStrIntDart>('pds_daemon_request_json');
    _daemonStart = _lib
        .lookupFunction<_IntStrNative, _IntStrDart>('pds_daemon_start');
    _daemonStop = _lib
        .lookupFunction<_IntVoidNative, _IntVoidDart>('pds_daemon_stop');
    _daemonGetAutostart = _lib
        .lookupFunction<_IntVoidNative, _IntVoidDart>('pds_daemon_get_autostart');
    _daemonSetAutostart = _lib
        .lookupFunction<_IntIntStrNative, _IntIntStrDart>('pds_daemon_set_autostart');
  }

  Pointer<Uint8> _toNativeUtf8(String value) {
    final encoded = utf8.encode(value);
    final ptr = _alloc(encoded.length + 1);
    final view = ptr.asTypedList(encoded.length + 1);
    view.setRange(0, encoded.length, encoded);
    view[encoded.length] = 0;
    return ptr;
  }

  String _consumeNativeString(Pointer<Uint8> ptr) {
    if (ptr.address == 0) return '';
    try {
      int len = 0;
      while (ptr[len] != 0) {
        len++;
      }
      final bytes = Uint8List.fromList(ptr.asTypedList(len));
      return utf8.decode(bytes, allowMalformed: true);
    } finally {
      _freeString(ptr);
    }
  }

  void initialize({String workingDir = ''}) {
    final exeDir = File(Platform.resolvedExecutable).parent.path;
    final resolvedWd = workingDir.isNotEmpty ? workingDir : exeDir;
    final p = _toNativeUtf8(resolvedWd);
    try {
      _initialize(p);
    } finally {
      _free(p.cast());
    }
  }

  void shutdown() => _shutdown();

  SystemInfo getSystemInfo() {
    final raw = _consumeNativeString(_getSystemInfoJson());
    if (raw.isEmpty) return const SystemInfo();
    return SystemInfo.fromJson(jsonDecode(raw) as Map<String, dynamic>);
  }

  List<StorageDeviceInfo> getConnectedDrives() {
    final raw = _consumeNativeString(_getConnectedDrivesJson());
    if (raw.isEmpty) return const [];
    final list = jsonDecode(raw) as List<dynamic>;
    return list
        .map((e) => StorageDeviceInfo.fromJson(e as Map<String, dynamic>))
        .toList();
  }

  Future<List<DiskExplorerNode>> listDirectoryAsync(String path) async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(path);
      try {
        final raw = bridge._consumeNativeString(bridge._listDirectoryJson(p));
        if (raw.isEmpty) return <DiskExplorerNode>[];
        final list = jsonDecode(raw) as List<dynamic>;
        return list.map((e) {
          final m = e as Map<String, dynamic>;
          return DiskExplorerNode(
            name: m['name'] as String? ?? '',
            fullPath: m['fullPath'] as String? ?? '',
            isDirectory: m['isDirectory'] as bool? ?? false,
            sizeBytes: (m['sizeBytes'] as num?)?.toInt() ?? 0,
          );
        }).toList();
      } finally {
        bridge._free(p.cast());
      }
    });
  }

  AppSettingsData getSettings() {
    final raw = _consumeNativeString(_getSettingsJson());
    if (raw.isEmpty) return AppSettingsData();
    return AppSettingsData.fromJson(jsonDecode(raw) as Map<String, dynamic>);
  }

  bool saveSettings(AppSettingsData data) {
    final p = _toNativeUtf8(jsonEncode(data.toJson()));
    try {
      return _saveSettingsJson(p) != 0;
    } finally {
      _free(p.cast());
    }
  }

  bool registerShellAssociation() => _registerShellAssociation() != 0;

  ExtDataConfig getExtData() {
    final raw = _consumeNativeString(_getExtDataJson());
    if (raw.isEmpty) return const ExtDataConfig();
    return ExtDataConfig.fromJson(jsonDecode(raw) as Map<String, dynamic>);
  }

  bool showNotInstalledDialog([String targetFile = '']) {
    final p = _toNativeUtf8(targetFile);
    try {
      return _showNotInstalledDialog(p) != 0;
    } finally {
      _free(p.cast());
    }
  }

  Future<UpdateInfoData> checkUpdatesAsync(int channel) async {
    await Future<void>.delayed(const Duration(milliseconds: 350));
    final raw = _consumeNativeString(_checkUpdatesJson(channel));
    if (raw.isEmpty) return const UpdateInfoData();
    return UpdateInfoData.fromJson(jsonDecode(raw) as Map<String, dynamic>);
  }

  bool saveDiagnosticReport(String email, String message) {
    final pEmail = _toNativeUtf8(email);
    final pMsg = _toNativeUtf8(message);
    try {
      return _saveDiagnosticReport(pEmail, pMsg) != 0;
    } finally {
      _free(pEmail.cast());
      _free(pMsg.cast());
    }
  }

  String selectFolder(int hwnd, String title, {String initialDir = ''}) {
    final pTitle = _toNativeUtf8(title);
    final pInit = _toNativeUtf8(initialDir);
    try {
      return _consumeNativeString(
        initialDir.isEmpty
            ? _selectFolderDialog(hwnd, pTitle)
            : _selectFolderInDirDialog(hwnd, pTitle, pInit),
      );
    } finally {
      _free(pTitle.cast());
      _free(pInit.cast());
    }
  }

  List<String> selectFiles(
    int hwnd,
    String title,
    String filterName,
    String filterSpec, {
    bool allowMulti = false,
    String initialDir = '',
  }) {
    final pTitle = _toNativeUtf8(title);
    final pName = _toNativeUtf8(filterName);
    final pSpec = _toNativeUtf8(filterSpec);
    final pInit = _toNativeUtf8(initialDir);
    try {
      final raw = _consumeNativeString(
        initialDir.isEmpty
            ? _selectFilesDialog(hwnd, pTitle, pName, pSpec, allowMulti ? 1 : 0)
            : _selectFilesInDirDialog(
                hwnd, pTitle, pName, pSpec, allowMulti ? 1 : 0, pInit),
      );
      if (raw.isEmpty) return const [];
      return (jsonDecode(raw) as List<dynamic>)
          .map((e) => e.toString())
          .toList();
    } finally {
      _free(pTitle.cast());
      _free(pName.cast());
      _free(pSpec.cast());
      _free(pInit.cast());
    }
  }

  int getBusyFlags() => _getBusyFlags();

  void cancelEstimate() => _cancelEstimate();

  Future<BackupEstimateData> estimateBackupAsync({
    required String profileName,
    required List<String> sourcePaths,
    required String destinationDirectory,
    required int backupType,
    required int compressionLevel,
    required List<String> excludePatterns,
    required bool enableEncryption,
    required int threadPoolCores,
  }) async {
    final cfgJson = jsonEncode({
      'profileName': profileName,
      'sourcePaths': sourcePaths,
      'destinationDirectory': destinationDirectory,
      'backupType': backupType,
      'compressionLevel': compressionLevel,
      'excludePatterns': excludePatterns,
      'enableEncryption': enableEncryption,
      'threadPoolCores': threadPoolCores,
    });
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(cfgJson);
      try {
        final raw = bridge._consumeNativeString(bridge._estimateBackupJson(p));
        if (raw.isEmpty) return const BackupEstimateData();
        return BackupEstimateData.fromJson(
            jsonDecode(raw) as Map<String, dynamic>);
      } finally {
        bridge._free(p.cast());
      }
    });
  }

  bool openInExplorer(String pathOrUrl, {bool createDirIfMissing = false}) {
    final p = _toNativeUtf8(pathOrUrl);
    try {
      return _openInExplorer(p, createDirIfMissing ? 1 : 0) != 0;
    } finally {
      _free(p.cast());
    }
  }

  bool startBackup({
    required String profileName,
    required List<String> sourcePaths,
    required String destinationDirectory,
    required int backupType,
    required int compressionLevel,
    required List<String> excludePatterns,
    required bool enableEncryption,
    required String encryptionPassword,
  }) {
    final cfg = {
      'profileName': profileName,
      'sourcePaths': sourcePaths,
      'destinationDirectory': destinationDirectory,
      'backupType': backupType,
      'compressionLevel': compressionLevel,
      'excludePatterns': excludePatterns,
      'enableEncryption': enableEncryption,
      'encryptionPassword': encryptionPassword,
    };
    final p = _toNativeUtf8(jsonEncode(cfg));
    try {
      return _startBackupJson(p) != 0;
    } finally {
      _free(p.cast());
    }
  }

  bool startRestore({
    required String archivePath,
    required String destinationDirectory,
    required bool restoreToOriginal,
    required List<String> selectedRelativePaths,
    required int conflictPolicy,
    required bool verifyIntegrityAfterRestore,
    required String encryptionPassword,
  }) {
    final cfg = {
      'archivePath': archivePath,
      'destinationDirectory': destinationDirectory,
      'restoreToOriginal': restoreToOriginal,
      'selectedRelativePaths': selectedRelativePaths,
      'conflictPolicy': conflictPolicy,
      'verifyIntegrityAfterRestore': verifyIntegrityAfterRestore,
      'encryptionPassword': encryptionPassword,
    };
    final p = _toNativeUtf8(jsonEncode(cfg));
    try {
      return _startRestoreJson(p) != 0;
    } finally {
      _free(p.cast());
    }
  }

  TaskProgressData getTaskProgress(bool isBackup) {
    final raw = _consumeNativeString(_getTaskProgressJson(isBackup ? 1 : 0));
    if (raw.isEmpty) return const TaskProgressData();
    return TaskProgressData.fromJson(jsonDecode(raw) as Map<String, dynamic>);
  }

  void togglePause(bool isBackup) => _togglePause(isBackup ? 1 : 0);
  void requestCancel(bool isBackup) => _requestCancel(isBackup ? 1 : 0);
  void resetTaskProgress(bool isBackup) =>
      _resetTaskProgress(isBackup ? 1 : 0);

  Future<({bool success, bool isEncrypted, BackupManifestData? manifest, String error})>
      readManifestAsync(String archivePath, {String password = ''}) async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(archivePath);
      final pPass = bridge._toNativeUtf8(password);
      try {
        final raw = bridge._consumeNativeString(
          password.isEmpty
              ? bridge._readManifestJson(p)
              : bridge._readManifestWithPasswordJson(p, pPass),
        );
        final map = jsonDecode(raw) as Map<String, dynamic>;
        final ok = map['success'] as bool? ?? false;
        final isEnc = map['isEncrypted'] as bool? ?? false;
        if (!ok) {
          return (
            success: false,
            isEncrypted: isEnc,
            manifest: null,
            error: map['error'] as String? ?? 'Failed to read manifest.',
          );
        }
        return (
          success: true,
          isEncrypted: isEnc,
          manifest: BackupManifestData.fromJson(
              map['manifest'] as Map<String, dynamic>),
          error: '',
        );
      } finally {
        bridge._free(p.cast());
        bridge._free(pPass.cast());
      }
    });
  }

  Future<HealthReportData> verifyArchiveAsync(
      String archivePath, String password) async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final pPath = bridge._toNativeUtf8(archivePath);
      final pPass = bridge._toNativeUtf8(password);
      try {
        final raw = bridge
            ._consumeNativeString(bridge._verifyArchiveJson(pPath, pPass));
        return HealthReportData.fromJson(
            jsonDecode(raw) as Map<String, dynamic>);
      } finally {
        bridge._free(pPath.cast());
        bridge._free(pPass.cast());
      }
    });
  }

  List<BackupProfileData> getProfiles() {
    final raw = _consumeNativeString(_getProfilesJson());
    if (raw.isEmpty) return const [];
    final list = jsonDecode(raw) as List<dynamic>;
    return list
        .map((e) => BackupProfileData.fromJson(e as Map<String, dynamic>))
        .toList();
  }

  bool addOrUpdateProfile(BackupProfileData profile) {
    final p = _toNativeUtf8(jsonEncode(profile.toJson()));
    try {
      return _addOrUpdateProfileJson(p) != 0;
    } finally {
      _free(p.cast());
    }
  }

  bool deleteProfile(String profileId) {
    final p = _toNativeUtf8(profileId);
    try {
      return _deleteProfile(p) != 0;
    } finally {
      _free(p.cast());
    }
  }

  bool runProfile(String profileId) {
    final p = _toNativeUtf8(profileId);
    try {
      return _runProfile(p) != 0;
    } finally {
      _free(p.cast());
    }
  }

  List<ActivityEventData> getActivityLog() {
    final raw = _consumeNativeString(_getActivityLogJson());
    if (raw.isEmpty) return const [];
    final list = jsonDecode(raw) as List<dynamic>;
    return list
        .map((e) => ActivityEventData.fromJson(e as Map<String, dynamic>))
        .toList();
  }

  BackupStatsData getBackupStats() {
    final raw = _consumeNativeString(_getBackupStatsJson());
    if (raw.isEmpty) return const BackupStatsData();
    return BackupStatsData.fromJson(jsonDecode(raw) as Map<String, dynamic>);
  }

  void clearActivityLog() => _clearActivityLog();

  String selectSaveFile(
    int hwnd,
    String title,
    String filterName,
    String filterSpec, {
    String defaultExt = '',
    String defaultFileName = '',
    String initialDir = '',
  }) {
    final pT = _toNativeUtf8(title);
    final pFN = _toNativeUtf8(filterName);
    final pFS = _toNativeUtf8(filterSpec);
    final pExt = _toNativeUtf8(defaultExt);
    final pDef = _toNativeUtf8(defaultFileName);
    final pInit = _toNativeUtf8(initialDir);
    try {
      return _consumeNativeString(
          _selectSaveFileDialog(hwnd, pT, pFN, pFS, pExt, pDef, pInit));
    } finally {
      _free(pT.cast());
      _free(pFN.cast());
      _free(pFS.cast());
      _free(pExt.cast());
      _free(pDef.cast());
      _free(pInit.cast());
    }
  }

  bool isProcessElevated() => _toolIsElevated() != 0;

  Future<ToolActionResultData> execToolActionAsync(
      Map<String, dynamic> payload) async {
    final body = jsonEncode(payload);
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(body);
      try {
        final raw =
            bridge._consumeNativeString(bridge._toolExecActionJson(p));
        if (raw.isEmpty) return const ToolActionResultData();
        return ToolActionResultData.fromJson(
            jsonDecode(raw) as Map<String, dynamic>);
      } finally {
        bridge._free(p.cast());
      }
    });
  }

  Future<BootMenuStatusData> getBootMenuStatusAsync(
      {bool attemptElevation = false}) async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final raw = bridge._consumeNativeString(
          bridge._toolGetBootMenuJson(attemptElevation ? 1 : 0));
      if (raw.isEmpty) return const BootMenuStatusData();
      return BootMenuStatusData.fromJson(
          jsonDecode(raw) as Map<String, dynamic>);
    });
  }

  ({List<String> availableLetters, List<MountedImageData> mounted})
      getMountState() {
    final raw = _consumeNativeString(_toolGetMountStateJson());
    if (raw.isEmpty) {
      return (availableLetters: const <String>[], mounted: const <MountedImageData>[]);
    }
    final m = jsonDecode(raw) as Map<String, dynamic>;
    final letters = (m['availableLetters'] as List<dynamic>? ?? [])
        .map((e) => e.toString())
        .toList();
    final mounted = (m['mounted'] as List<dynamic>? ?? [])
        .map((e) => MountedImageData.fromJson(e as Map<String, dynamic>))
        .toList();
    return (availableLetters: letters, mounted: mounted);
  }

  Future<List<ArchiveCatalogItemData>> scanArchiveCatalogAsync(
      List<String> extraDirs) async {
    final body = jsonEncode(extraDirs);
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(body);
      try {
        final raw =
            bridge._consumeNativeString(bridge._toolScanCatalogJson(p));
        if (raw.isEmpty) return <ArchiveCatalogItemData>[];
        final list = jsonDecode(raw) as List<dynamic>;
        return list
            .map((e) =>
                ArchiveCatalogItemData.fromJson(e as Map<String, dynamic>))
            .toList();
      } finally {
        bridge._free(p.cast());
      }
    });
  }

  Map<String, dynamic> getStoragePathsSummary() {
    final raw = _consumeNativeString(_toolGetStoragePathsJson());
    if (raw.isEmpty) return const {};
    return jsonDecode(raw) as Map<String, dynamic>;
  }

  bool startWipeFreeSpace(String driveRoot, int passes) {
    final p = _toNativeUtf8(driveRoot);
    try {
      return _toolWipeFreeSpaceStart(p, passes) != 0;
    } finally {
      _free(p.cast());
    }
  }

  WipeProgressData getWipeProgress() {
    final raw = _consumeNativeString(_toolWipeProgressJson());
    if (raw.isEmpty) return const WipeProgressData();
    return WipeProgressData.fromJson(jsonDecode(raw) as Map<String, dynamic>);
  }

  void cancelWipe() => _toolWipeCancel();

  Future<DiskMbrReportData> inspectDisksMbrAsync(int diskNumber,
      {bool attemptElevation = false}) async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final raw = bridge._consumeNativeString(bridge
          ._toolInspectDisksMbrExJson(diskNumber, attemptElevation ? 1 : 0));
      if (raw.isEmpty) return const DiskMbrReportData();
      return DiskMbrReportData.fromJson(
          jsonDecode(raw) as Map<String, dynamic>);
    });
  }

  Future<VssDiagnosticData> queryVssAsync({bool deepScan = false}) async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final raw = bridge
          ._consumeNativeString(bridge._toolQueryVssJson(deepScan ? 1 : 0));
      if (raw.isEmpty) return const VssDiagnosticData();
      return VssDiagnosticData.fromJson(
          jsonDecode(raw) as Map<String, dynamic>);
    });
  }

  Future<WmiDiagnosticData> queryWmiAsync(
      {bool attemptElevation = false}) async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final raw = bridge._consumeNativeString(
          bridge._toolQueryWmiExJson(attemptElevation ? 1 : 0));
      if (raw.isEmpty) return const WmiDiagnosticData();
      return WmiDiagnosticData.fromJson(
          jsonDecode(raw) as Map<String, dynamic>);
    });
  }

  Future<Map<String, dynamic>> pxeControlAsync(
      Map<String, dynamic> cmd) async {
    final body = jsonEncode(cmd);
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(body);
      try {
        final raw =
            bridge._consumeNativeString(bridge._toolPxeControlJson(p));
        if (raw.isEmpty) return const <String, dynamic>{};
        return jsonDecode(raw) as Map<String, dynamic>;
      } finally {
        bridge._free(p.cast());
      }
    });
  }

  CombinedLogsData getCombinedLogs({int maxLines = 400}) {
    final raw = _consumeNativeString(_toolGetLogsJson(maxLines));
    if (raw.isEmpty) return const CombinedLogsData();
    return CombinedLogsData.fromJson(jsonDecode(raw) as Map<String, dynamic>);
  }

  // ---------------------------------------------------------------------------
  // System / Disk / Partition Block-Level Imaging (PDSYS01 + Live VSS)
  // ---------------------------------------------------------------------------
  bool isSystemImageFile(String path) {
    final p = _toNativeUtf8(path);
    try {
      return _sysImgIsSystemImage(p) != 0;
    } finally {
      _free(p.cast());
    }
  }

  Future<List<SystemDiskData>> getSystemDisksAsync() async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final raw = bridge._consumeNativeString(bridge._sysImgDisksJson());
      if (raw.isEmpty) return const <SystemDiskData>[];
      final list = jsonDecode(raw) as List<dynamic>;
      return list
          .map((e) => SystemDiskData.fromJson(e as Map<String, dynamic>))
          .toList();
    });
  }

  Future<SystemBackupPlanData> getSystemBackupPlanAsync() async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final raw = bridge._consumeNativeString(bridge._sysImgPlanJson());
      if (raw.isEmpty) return const SystemBackupPlanData();
      return SystemBackupPlanData.fromJson(
          jsonDecode(raw) as Map<String, dynamic>);
    });
  }

  Future<SystemImageManifestData> readSystemImageManifestAsync(
      String path, String password) async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(path);
      final pw = bridge._toNativeUtf8(password);
      try {
        final raw = bridge
            ._consumeNativeString(bridge._sysImgReadManifestJson(p, pw));
        if (raw.isEmpty) return const SystemImageManifestData();
        return SystemImageManifestData.fromJson(
            jsonDecode(raw) as Map<String, dynamic>);
      } finally {
        bridge._free(p.cast());
        bridge._free(pw.cast());
      }
    });
  }

  Future<SystemImageVerifyData> verifySystemImageAsync(
      String path, String password) async {
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(path);
      final pw = bridge._toNativeUtf8(password);
      try {
        final raw =
            bridge._consumeNativeString(bridge._sysImgVerifyJson(p, pw));
        if (raw.isEmpty) return const SystemImageVerifyData();
        return SystemImageVerifyData.fromJson(
            jsonDecode(raw) as Map<String, dynamic>);
      } finally {
        bridge._free(p.cast());
        bridge._free(pw.cast());
      }
    });
  }

  Future<Map<String, dynamic>> startSystemImageBackupAsync(
      Map<String, dynamic> req) async {
    final body = jsonEncode(req);
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(body);
      try {
        final raw =
            bridge._consumeNativeString(bridge._sysImgStartBackupJson(p));
        if (raw.isEmpty) return const <String, dynamic>{'success': false};
        return jsonDecode(raw) as Map<String, dynamic>;
      } finally {
        bridge._free(p.cast());
      }
    });
  }

  Future<Map<String, dynamic>> startSystemImageRestoreAsync(
      Map<String, dynamic> req) async {
    final body = jsonEncode(req);
    return Isolate.run(() {
      final bridge = EngineBridge.instance;
      final p = bridge._toNativeUtf8(body);
      try {
        final raw =
            bridge._consumeNativeString(bridge._sysImgStartRestoreJson(p));
        if (raw.isEmpty) return const <String, dynamic>{'success': false};
        return jsonDecode(raw) as Map<String, dynamic>;
      } finally {
        bridge._free(p.cast());
      }
    });
  }

  SystemImageProgressData getSystemImageProgress() {
    final raw = _consumeNativeString(_sysImgProgressJson());
    if (raw.isEmpty) return const SystemImageProgressData();
    return SystemImageProgressData.fromJson(
        jsonDecode(raw) as Map<String, dynamic>);
  }

  void cancelSystemImageJob() => _sysImgCancel();
  void resetSystemImageProgress() => _sysImgReset();

  Map<String, dynamic> daemonRequest(Map<String, dynamic> req,
      {int timeoutMs = 150}) {
    final p = _toNativeUtf8(jsonEncode(req));
    try {
      final raw = _consumeNativeString(_daemonRequestJson(p, timeoutMs));
      if (raw.isEmpty) return const <String, dynamic>{'ok': false};
      final decoded = jsonDecode(raw);
      return decoded is Map<String, dynamic>
          ? decoded
          : const <String, dynamic>{'ok': false};
    } catch (_) {
      return const <String, dynamic>{'ok': false};
    } finally {
      _free(p.cast());
    }
  }

  bool startDaemon(String exeDir) {
    final p = _toNativeUtf8(exeDir);
    try {
      return _daemonStart(p) != 0;
    } finally {
      _free(p.cast());
    }
  }

  bool stopDaemon() => _daemonStop() != 0;
  bool getDaemonAutostart() => _daemonGetAutostart() != 0;

  bool setDaemonAutostart(bool enabled, String exeDir) {
    final p = _toNativeUtf8(exeDir);
    try {
      return _daemonSetAutostart(enabled ? 1 : 0, p) != 0;
    } finally {
      _free(p.cast());
    }
  }
}

class WindowService {
  static const _channel = MethodChannel('preserve_data/window');

  static void registerHandlers({required VoidCallback onStorageChanged}) {
    _channel.setMethodCallHandler((call) async {
      if (call.method == 'onStorageChanged') {
        onStorageChanged();
      }
    });
  }

  static Future<int> getHwnd() async {
    return (await _channel.invokeMethod<int>('getHwnd')) ?? 0;
  }

  static Future<void> startDrag() => _channel.invokeMethod<void>('startDrag');
  static Future<void> minimize() => _channel.invokeMethod<void>('minimize');

  static Future<bool> toggleMaximize() async {
    return (await _channel.invokeMethod<bool>('toggleMaximize')) ?? false;
  }

  static Future<bool> isMaximized() async {
    return (await _channel.invokeMethod<bool>('isMaximized')) ?? false;
  }

  static Future<void> close() => _channel.invokeMethod<void>('close');

  static Future<void> setThemeDark(bool isDark) =>
      _channel.invokeMethod<void>('setThemeDark', isDark);
}
