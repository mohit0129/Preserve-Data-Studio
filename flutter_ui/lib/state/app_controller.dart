import 'dart:async';
import 'dart:io';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import '../l10n/localization.dart';
import '../models/engine_models.dart';
import '../services/engine_ffi.dart';
import '../services/github_app_info.dart';
import '../services/github_updater.dart';
import '../theme/app_theme.dart';

class AppController extends ChangeNotifier {
  EngineBridge get _engine => EngineBridge.instance;
  bool _engineInitialized = false;

  AppTab activeTab = AppTab.dashboard;
  int hwnd = 0;
  bool isMaximized = false;

  SystemInfo systemInfo = const SystemInfo();
  AppSettingsData settings = AppSettingsData();
  ExtDataConfig extData = const ExtDataConfig();
  List<StorageDeviceInfo> connectedDrives = [];
  List<BackupProfileData> profiles = [];
  List<ActivityEventData> activityEvents = [];
  BackupStatsData backupStats = const BackupStatsData();

  // Backup Wizard state
  String wizardProfileName = 'My Backup';
  String wizardDestDir = r'C:\PreserveData_Backups';
  int wizardBackupType = 0;
  int wizardCompression = 2;
  bool wizardEncrypt = false;
  String wizardPassword = '';
  String wizardExcludePattern = '*.tmp, .git, node_modules';
  bool wizardShowEstimate = false;
  bool wizardEnableAutomation = false;
  bool wizardScheduleEnabled = true;
  int wizardScheduleIntervalMinutes = 60;
  bool isEstimatingBackup = false;
  BackupEstimateData? backupEstimate;
  Timer? _estimateTimer;
  int _estimateEpoch = 0;
  String explorerFilter = '';
  List<DiskExplorerNode> diskRoots = [];
  bool disksInitialized = false;

  // Restore Studio state
  String restoreArchivePath = '';
  String restoreDestDir = '';
  bool restoreToOriginal = false;
  int restoreConflictPolicy = 0;
  bool restoreVerifyHash = true;
  String restorePassword = '';
  bool restoreArchiveIsEncrypted = false;
  BackupManifestData? loadedRestoreManifest;
  bool isLoadingManifest = false;

  // Health Check state
  String healthArchivePath = '';
  String healthPassword = '';
  bool healthArchiveIsEncrypted = false;
  HealthReportData? healthReport;
  bool isCheckingHealth = false;

  // System / Disk / Partition Block-Level Imaging state (PDSYS01 + Live VSS)
  SystemBackupPlanData? systemBackupPlan;
  bool isLoadingSystemPlan = false;
  List<SystemDiskData> systemDisks = const [];
  bool isLoadingSystemDisks = false;
  SystemImageManifestData? loadedSystemImageManifest;
  SystemImageProgressData sysImgProgress = const SystemImageProgressData();
  Timer? _sysImgPollTimer;

  // Updates & Diagnostics state
  bool isCheckingUpdate = false;
  bool isDownloadingUpdate = false;
  double updateDownloadProgress = 0.0;
  String updateStatusMessage = '';
  PendingUpdateManifest? pendingUpdate;
  UpdateInfoData currentUpdateInfo = const UpdateInfoData();
  bool showUpdateDialogPending = false;

  // GitHub-hosted app_info state (ExtData.json, HELP.md, TERMS_OF_USE.md)
  bool isSyncingAppInfo = false;
  bool appInfoIsLive = false;
  bool appInfoIsOffline = false;
  bool appInfoIsRepoPrivate = false;
  String appInfoStatusNote = 'Waiting to sync from GitHub';
  String appInfoLastSync = '';
  String remoteHelpMarkdown = '';
  String remoteTermsMarkdown = '';

  // Background C++ core engine daemon state (PreserveDataEngine.exe)
  EngineDaemonStatus daemonStatus = const EngineDaemonStatus();
  Timer? _daemonWarmTimer;

  // Active Task Progress state
  bool showProgressModal = false;
  bool isProgressHiddenToStrip = false;
  bool isBackupModal = true;
  TaskProgressData taskProgress = const TaskProgressData();
  bool _notifiedCompletion = false;
  Timer? _pollTimer;
  Timer? _startupUpdateTimer;

  // Toast state
  String toastMessage = '';
  bool toastIsError = false;
  bool toastVisible = false;
  Timer? _toastTimer;
  bool _disposed = false;

  @override
  void notifyListeners() {
    if (_disposed) return;
    super.notifyListeners();
  }

  AppPalette get palette => AppPalette.forTheme(settings.themeId);
  bool get isEngineBusy =>
      taskProgress.isBackupBusy || taskProgress.isRestoreBusy;

  Future<void> initialize(List<String> args) async {
    final exeDir = File(Platform.resolvedExecutable).parent.path;
    extData = GitHubAppInfoService.defaultExtData();

    // Fast path: hydrate instantly (< 2 ms) from the warm background C++ engine daemon if running
    var hydratedFromDaemon = false;
    final snap = _engine.daemonRequest(const {'cmd': 'get_snapshot'}, timeoutMs: 60);
    if (snap['ok'] == true) {
      hydratedFromDaemon = true;
      if (snap['systemInfo'] is Map<String, dynamic>) {
        systemInfo = SystemInfo.fromJson(snap['systemInfo'] as Map<String, dynamic>);
      }
      if (snap['settings'] is Map<String, dynamic>) {
        settings = AppSettingsData.fromJson(snap['settings'] as Map<String, dynamic>);
      }
      if (snap['drives'] is List) {
        connectedDrives = (snap['drives'] as List)
            .whereType<Map<String, dynamic>>()
            .map(StorageDeviceInfo.fromJson)
            .toList();
      }
      if (snap['profiles'] is List) {
        profiles = (snap['profiles'] as List)
            .whereType<Map<String, dynamic>>()
            .map(BackupProfileData.fromJson)
            .toList();
      }
      if (snap['activityEvents'] is List) {
        activityEvents = (snap['activityEvents'] as List)
            .whereType<Map<String, dynamic>>()
            .map(ActivityEventData.fromJson)
            .toList();
      }
      if (snap['backupStats'] is Map<String, dynamic>) {
        backupStats = BackupStatsData.fromJson(snap['backupStats'] as Map<String, dynamic>);
      }
      if (snap['daemon'] is Map<String, dynamic>) {
        daemonStatus = EngineDaemonStatus.fromJson(
          snap['daemon'] as Map<String, dynamic>,
          autostartEnabled: _engine.getDaemonAutostart(),
        );
      }
      // Pause daemon's background scheduler while interactive UI owns scheduling
      _engine.daemonRequest({'cmd': 'ui_attach', 'pid': pid}, timeoutMs: 120);
    }

    _engine.initialize(workingDir: exeDir);
    _engineInitialized = true;

    final winState = await Future.wait<Object>([
      WindowService.getHwnd(),
      WindowService.isMaximized(),
    ]);
    hwnd = winState[0] as int;
    isMaximized = winState[1] as bool;

    WindowService.registerHandlers(onStorageChanged: () {
      rescanConnectedStorage();
    });

    if (!hydratedFromDaemon) {
      systemInfo = _engine.getSystemInfo();
      settings = _engine.getSettings();
      rescanConnectedStorage();
      refreshActivityAndProfiles();
    } else {
      // Ensure Backup Wizard File Backup tree is populated even on fast daemon hydration
      _rebuildDiskRoots();
    }

    Localization.instance.setLanguage(settings.languageCode);
    unawaited(WindowService.setThemeDark(!palette.isLight));

    wizardDestDir = settings.defaultDestinationDirectory;
    restoreDestDir = settings.defaultDestinationDirectory;
    wizardCompression = settings.defaultCompressionLevel.clamp(0, 4);
    restoreVerifyHash = settings.verifyChecksumsAfterRestore;

    // Emit hydrated UI state immediately so the first frame paints well under 2 seconds.
    notifyListeners();

    // Ensure background C++ core engine stays warm for instant next startup & background schedules
    if (settings.runEngineInBackground && !hydratedFromDaemon) {
      final started = _engine.startDaemon(exeDir);
      if (started) {
        _daemonWarmTimer?.cancel();
        _daemonWarmTimer = Timer(const Duration(milliseconds: 900), () {
          _engine.daemonRequest({'cmd': 'ui_attach', 'pid': pid}, timeoutMs: 120);
          refreshDaemonStatus();
        });
      }
    } else if (!hydratedFromDaemon) {
      refreshDaemonStatus();
    }

    // Start adaptive low-overhead engine polling timer (2.5s idle, 150ms active)
    _scheduleNextPoll(const Duration(milliseconds: 2500));

    // Check for any previously downloaded GitHub release staged for install
    pendingUpdate = GitHubUpdater.loadPendingUpdate(extData.shortVersion);
    if (pendingUpdate != null) {
      currentUpdateInfo = UpdateInfoData(
        isUpToDate: false,
        currentVersion: extData.appVersion,
        latestVersion: pendingUpdate!.version,
        shortVersion: pendingUpdate!.version,
        buildDate: extData.buildDate,
        channelName: GitHubUpdater.channelDisplayName(settings.updateChannel),
        releaseNotes:
            'Update ${pendingUpdate!.version} is already downloaded and ready to install. Restart Preserve Data Studio to apply it.',
        releaseUrl: pendingUpdate!.releaseUrl,
        assetName: pendingUpdate!.assetName,
        downloadedFilePath: pendingUpdate!.filePath,
        readyToInstall: true,
      );
      updateStatusMessage =
          'Update ${pendingUpdate!.version} ready to install on restart.';
      showToast(updateStatusMessage);
    }

    if (settings.autoCheckUpdatesOnStartup) {
      // Defer background network update check so startup render & disk scan stay instant
      _startupUpdateTimer?.cancel();
      _startupUpdateTimer = Timer(const Duration(seconds: 2), () {
        unawaited(triggerCheckForUpdates(
          showModal: false,
          autoDownload: true,
        ));
      });
    }

    // Fetch ExtData.json, HELP.md, and TERMS_OF_USE.md directly from GitHub
    unawaited(syncAppInfoFromGitHub());

    // Handle direct .pdi open or --verify from Windows Explorer shell context menu
    final hasVerifyFlag = args.any((a) => a.toLowerCase() == '--verify');
    for (final arg in args) {
      if (arg.isNotEmpty && !arg.startsWith('-') && File(arg).existsSync()) {
        if (hasVerifyFlag) {
          healthArchivePath = arg;
          activeTab = AppTab.healthCheck;
          unawaited(runHealthCheck());
        } else {
          await openArchiveDirectly(arg);
        }
        break;
      }
    }

    notifyListeners();
  }

  @override
  void dispose() {
    _disposed = true;
    _pollTimer?.cancel();
    _startupUpdateTimer?.cancel();
    _daemonWarmTimer?.cancel();
    _sysImgPollTimer?.cancel();
    _toastTimer?.cancel();
    _estimateTimer?.cancel();
    _estimateEpoch++;
    if (_engineInitialized) {
      if (settings.runEngineInBackground) {
        _engine.daemonRequest(const {'cmd': 'ui_detach'}, timeoutMs: 150);
      } else {
        _engine.stopDaemon();
      }
      _engine.cancelEstimate();
      _engine.shutdown();
    }
    super.dispose();
  }

  void _scheduleNextPoll(Duration delay) {
    _pollTimer?.cancel();
    _pollTimer = Timer(delay, _pollEngineState);
  }

  void _pollEngineState() {
    if (!_engineInitialized) return;
    final flags = _engine.getBusyFlags();
    final backupBusy = (flags & 1) != 0;
    final restoreBusy = (flags & 2) != 0;
    final anyCbReady = (flags & 12) != 0;

    // Zero-allocation fast path when engine is completely idle
    if (flags == 0 &&
        !showProgressModal &&
        !isProgressHiddenToStrip &&
        !taskProgress.isRunning) {
      _scheduleNextPoll(const Duration(milliseconds: 2500));
      return;
    }

    var prog = _engine.getTaskProgress(isBackupModal);

    if (!showProgressModal && !isProgressHiddenToStrip) {
      if (backupBusy) {
        final switched = !isBackupModal;
        showProgressModal = true;
        isBackupModal = true;
        _notifiedCompletion = false;
        if (switched) prog = _engine.getTaskProgress(true);
      } else if (restoreBusy) {
        final switched = isBackupModal;
        showProgressModal = true;
        isBackupModal = false;
        _notifiedCompletion = false;
        if (switched) prog = _engine.getTaskProgress(false);
      }
    }

    final changed = prog.isRunning != taskProgress.isRunning ||
        prog.percent != taskProgress.percent ||
        prog.statusCode != taskProgress.statusCode ||
        prog.isPaused != taskProgress.isPaused ||
        prog.statusMessage != taskProgress.statusMessage ||
        prog.elapsedMs != taskProgress.elapsedMs ||
        prog.speedMBs != taskProgress.speedMBs ||
        prog.remainingSec != taskProgress.remainingSec ||
        prog.transferredBytes != taskProgress.transferredBytes ||
        prog.isBackupBusy != taskProgress.isBackupBusy ||
        prog.isRestoreBusy != taskProgress.isRestoreBusy;

    taskProgress = prog;

    if (prog.callbackReady && !_notifiedCompletion) {
      _notifiedCompletion = true;
      showToast(prog.callbackMessage, isError: !prog.callbackSuccess);
      if (settings.enableSoundNotifications) {
        unawaited(SystemSound.play(SystemSoundType.alert));
      }
      refreshActivityAndProfiles();
    }

    if (changed) {
      notifyListeners();
    }

    final activeNow =
        backupBusy || restoreBusy || prog.isRunning || anyCbReady;
    _scheduleNextPoll(Duration(milliseconds: activeNow ? 150 : 2500));
  }

  void switchTab(AppTab tab) {
    activeTab = tab;
    if (tab == AppTab.dashboard ||
        tab == AppTab.history ||
        tab == AppTab.profiles) {
      refreshActivityAndProfiles();
    }
    notifyListeners();
  }

  void refreshActivityAndProfiles() {
    if (!_engineInitialized) return;
    activityEvents = _engine.getActivityLog();
    backupStats = _engine.getBackupStats();
    profiles = _engine.getProfiles();
    notifyListeners();
  }

  void showToast(String message, {bool isError = false}) {
    if (message.isEmpty) return;
    toastMessage = message;
    toastIsError = isError;
    toastVisible = true;
    _toastTimer?.cancel();
    _toastTimer = Timer(const Duration(milliseconds: 4500), () {
      toastVisible = false;
      notifyListeners();
    });
    notifyListeners();
  }

  void setTheme(int themeId) {
    settings.themeId = themeId;
    _engine.saveSettings(settings);
    WindowService.setThemeDark(!palette.isLight);
    final label = themeId == 1
        ? 'Applied Clean Slate Light Theme'
        : (themeId == 2
            ? 'Applied Midnight Cyber Theme'
            : 'Applied Obsidian Dark Theme');
    showToast(label);
    notifyListeners();
  }

  void setLanguage(String code, {String? displayName}) {
    settings.languageCode = code;
    Localization.instance.setLanguage(code);
    _engine.saveSettings(settings);
    if (displayName != null) {
      showToast('Language updated to $displayName');
    }
    notifyListeners();
  }

  String get archiveBrowseInitialDir =>
      settings.defaultArchiveOpenDirectory.isNotEmpty
          ? settings.defaultArchiveOpenDirectory
          : settings.defaultDestinationDirectory;

  void setDefaultArchiveOpenDirectory(
    String dir, {
    bool allowEmpty = false,
    bool notify = true,
  }) {
    final cleaned = dir.trim();
    if (!allowEmpty && cleaned.isEmpty) return;
    settings.defaultArchiveOpenDirectory = cleaned;
    _engine.saveSettings(settings);
    if (notify) {
      showToast(cleaned.isEmpty
          ? 'Archive open folder reset to match default backup folder.'
          : 'Default opening folder for Restore & Health Check set to: $cleaned');
      notifyListeners();
    }
  }

  void setDefaultDestination(
    String dir, {
    bool toast = false,
    bool notify = true,
  }) {
    if (dir.isEmpty) return;
    settings.defaultDestinationDirectory = dir;
    wizardDestDir = dir;
    restoreDestDir = dir;
    _engine.saveSettings(settings);
    if (notify) {
      if (toast) {
        showToast('Default destination directory updated and saved!');
      }
      if (wizardShowEstimate) {
        scheduleBackupEstimate();
      }
      notifyListeners();
    }
  }

  void setWizardShowEstimate(bool enabled) {
    wizardShowEstimate = enabled;
    if (!enabled) {
      _estimateTimer?.cancel();
      _estimateEpoch++;
      isEstimatingBackup = false;
      backupEstimate = null;
      if (_engineInitialized) {
        _engine.cancelEstimate();
      }
      notifyListeners();
      return;
    }
    notifyListeners();
    scheduleBackupEstimate(immediate: true);
  }

  void setWizardBackupType(int type) {
    wizardBackupType = type.clamp(0, 2);
    notifyListeners();
    if (wizardShowEstimate) {
      scheduleBackupEstimate(immediate: true);
    }
  }

  void setWizardCompression(int level) {
    wizardCompression = level.clamp(0, 4);
    notifyListeners();
    // Level matrix for [0..4] is already cached inside backupEstimate when available!
    if (wizardShowEstimate && backupEstimate == null) {
      scheduleBackupEstimate(immediate: true);
    }
  }

  void setWizardExcludePattern(String pattern) {
    wizardExcludePattern = pattern;
    if (wizardShowEstimate) {
      scheduleBackupEstimate();
    }
  }

  void setWizardEncrypt(bool encrypt) {
    wizardEncrypt = encrypt;
    notifyListeners();
    if (wizardShowEstimate) {
      scheduleBackupEstimate(immediate: true);
    }
  }

  void scheduleBackupEstimate({bool immediate = false}) {
    if (!wizardShowEstimate || !_engineInitialized) return;
    _estimateTimer?.cancel();
    _estimateTimer = Timer(
      immediate ? Duration.zero : const Duration(milliseconds: 180),
      () => _runEstimateScan(),
    );
  }

  Future<void> _runEstimateScan() async {
    if (!wizardShowEstimate || !_engineInitialized) return;
    final sources = collectSelectedBackupSources();
    if (sources.isEmpty) {
      _estimateEpoch++;
      _engine.cancelEstimate();
      isEstimatingBackup = false;
      backupEstimate = null;
      notifyListeners();
      return;
    }

    final myEpoch = ++_estimateEpoch;
    _engine.cancelEstimate();
    isEstimatingBackup = true;
    notifyListeners();

    final excludes = wizardExcludePattern
        .split(',')
        .map((e) => e.trim())
        .where((e) => e.isNotEmpty)
        .toList();

    try {
      final rep = await _engine.estimateBackupAsync(
        profileName: wizardProfileName,
        sourcePaths: sources,
        destinationDirectory: wizardDestDir,
        backupType: wizardBackupType,
        compressionLevel: wizardCompression,
        excludePatterns: excludes,
        enableEncryption: wizardEncrypt,
        threadPoolCores: settings.threadPoolCores,
      );

      if (!wizardShowEstimate || myEpoch != _estimateEpoch || rep.cancelled) {
        return;
      }
      backupEstimate = rep;
      isEstimatingBackup = false;
      notifyListeners();
    } catch (_) {
      if (myEpoch == _estimateEpoch) {
        isEstimatingBackup = false;
        notifyListeners();
      }
    }
  }

  void updatePerformanceSettings({
    bool? verifyHash,
    bool? sound,
    bool? runEngineInBackground,
    int? defaultCompressionLevel,
    int? threadPoolCores,
  }) {
    if (verifyHash != null) {
      settings.verifyChecksumsAfterRestore = verifyHash;
      restoreVerifyHash = verifyHash;
    }
    if (sound != null) {
      settings.enableSoundNotifications = sound;
    }
    if (runEngineInBackground != null) {
      settings.runEngineInBackground = runEngineInBackground;
    }
    if (defaultCompressionLevel != null) {
      settings.defaultCompressionLevel = defaultCompressionLevel.clamp(0, 4);
      wizardCompression = settings.defaultCompressionLevel;
    }
    if (threadPoolCores != null) {
      settings.threadPoolCores = threadPoolCores < 0 ? 0 : threadPoolCores;
    }
    if (_engineInitialized) {
      _engine.saveSettings(settings);
      if (runEngineInBackground == true) {
        startBackgroundEngine(silent: true);
      } else if (runEngineInBackground == false) {
        stopBackgroundEngine(silent: true);
      } else {
        notifyDaemonRefreshCache();
      }
    }
    notifyListeners();
  }

  void refreshDaemonStatus() {
    if (!_engineInitialized) return;
    final resp = _engine.daemonRequest(const {'cmd': 'ping'}, timeoutMs: 120);
    final auto = _engine.getDaemonAutostart();
    daemonStatus = resp['ok'] == true
        ? EngineDaemonStatus.fromJson(resp, autostartEnabled: auto)
        : EngineDaemonStatus(autostartEnabled: auto);
    notifyListeners();
  }

  void notifyDaemonRefreshCache({bool rescanDrives = false}) {
    if (!_engineInitialized || !daemonStatus.running) return;
    _engine.daemonRequest(
      {'cmd': 'refresh_cache', 'rescanDrives': rescanDrives},
      timeoutMs: 180,
    );
  }

  void startBackgroundEngine({bool silent = false}) {
    if (!_engineInitialized) return;
    final exeDir = File(Platform.resolvedExecutable).parent.path;
    final ok = _engine.startDaemon(exeDir);
    if (!silent) {
      showToast(
        ok
            ? 'Core C++ background engine started.'
            : 'PreserveDataEngine.exe not found next to the app.',
        isError: !ok,
      );
    }
    _daemonWarmTimer?.cancel();
    _daemonWarmTimer = Timer(const Duration(milliseconds: 650), () {
      _engine.daemonRequest({'cmd': 'ui_attach', 'pid': pid}, timeoutMs: 120);
      refreshDaemonStatus();
    });
  }

  void stopBackgroundEngine({bool silent = false}) {
    if (!_engineInitialized) return;
    final ok = _engine.stopDaemon();
    daemonStatus = EngineDaemonStatus(
      autostartEnabled: _engine.getDaemonAutostart(),
    );
    if (!silent) {
      showToast(ok
          ? 'Core C++ background engine stopped.'
          : 'Background engine is already stopped.');
    }
    notifyListeners();
  }

  void setDaemonAutostart(bool enabled) {
    if (!_engineInitialized) return;
    final exeDir = File(Platform.resolvedExecutable).parent.path;
    final ok = _engine.setDaemonAutostart(enabled, exeDir);
    daemonStatus = EngineDaemonStatus(
      running: daemonStatus.running,
      pid: daemonStatus.pid,
      uptimeMs: daemonStatus.uptimeMs,
      workingSetBytes: daemonStatus.workingSetBytes,
      hwCores: daemonStatus.hwCores,
      isElevated: daemonStatus.isElevated,
      uiAttached: daemonStatus.uiAttached,
      schedulerActive: daemonStatus.schedulerActive,
      autostartEnabled: ok ? enabled : daemonStatus.autostartEnabled,
      cacheReady: daemonStatus.cacheReady,
    );
    showToast(
      enabled
          ? 'Background C++ engine enabled at Windows sign-in.'
          : 'Removed background C++ engine from Windows sign-in.',
      isError: !ok,
    );
    notifyListeners();
  }

  void updateUpdateSettings({int? channel, bool? autoCheck}) {
    if (channel != null) {
      final normalized = channel == 1 ? 1 : 0;
      if (settings.updateChannel != normalized) {
        settings.updateChannel = normalized;
        updateStatusMessage = '';
      }
    }
    if (autoCheck != null) settings.autoCheckUpdatesOnStartup = autoCheck;
    _engine.saveSettings(settings);
    notifyListeners();
  }

  void registerShellAssociation() {
    final ok = _engine.registerShellAssociation();
    showToast(ok
        ? 'Successfully registered .pdi file association with Windows Shell!'
        : 'Registration completed.');
    systemInfo = _engine.getSystemInfo();
    notifyListeners();
  }

  void applyRecommendedSettings({bool toast = true}) {
    settings.defaultDestinationDirectory = r'C:\PreserveData_Backups';
    settings.defaultArchiveOpenDirectory = '';
    settings.defaultCompressionLevel = 2;
    settings.threadPoolCores = 0;
    settings.verifyChecksumsAfterRestore = true;
    settings.enableSoundNotifications = true;
    settings.autoRegisterShellAssociation = true;
    settings.autoCheckUpdatesOnStartup = true;
    settings.runEngineInBackground = true;
    settings.updateChannel = 0;
    wizardDestDir = settings.defaultDestinationDirectory;
    restoreDestDir = settings.defaultDestinationDirectory;
    wizardCompression = 2;
    wizardBackupType = 0;
    restoreVerifyHash = true;
    if (_engineInitialized) {
      _engine.saveSettings(settings);
      startBackgroundEngine(silent: true);
    }
    if (toast) {
      showToast(
          'Applied recommended defaults (Standard DEFLATE, Auto Threads, Verify ON).');
    }
    notifyListeners();
  }

  Future<void> syncAppInfoFromGitHub({bool showToastOnDone = false}) async {
    if (isSyncingAppInfo) return;
    isSyncingAppInfo = true;
    appInfoStatusNote = 'Syncing app info from GitHub...';
    notifyListeners();

    final res = await GitHubAppInfoService.fetchAll();
    isSyncingAppInfo = false;
    appInfoIsLive = res.isLive;
    appInfoIsOffline = res.isOffline;
    appInfoIsRepoPrivate = res.isRepoNotFound;
    appInfoStatusNote = res.statusNote;
    final now = DateTime.now();
    appInfoLastSync =
        '${now.hour.toString().padLeft(2, '0')}:${now.minute.toString().padLeft(2, '0')}:${now.second.toString().padLeft(2, '0')}';
    if (res.extData != null) {
      extData = res.extData!;
    }
    if (res.helpMarkdown.isNotEmpty) {
      remoteHelpMarkdown = res.helpMarkdown;
    }
    if (res.termsMarkdown.isNotEmpty) {
      remoteTermsMarkdown = res.termsMarkdown;
    }
    if (showToastOnDone) {
      showToast(res.statusNote, isError: res.isOffline || res.isRepoNotFound);
    }
    notifyListeners();
  }

  void reloadExtData() {
    unawaited(syncAppInfoFromGitHub(showToastOnDone: true));
  }

  void openExtDataFile() {
    openPathOrUrl(
      '${extData.githubUrl}/blob/main/app_info/ExtData.json',
    );
  }

  void previewNotInstalledDialog() {
    if (_engineInitialized) {
      _engine.showNotInstalledDialog('sample_archive.pdi');
    }
  }

  Future<void> triggerCheckForUpdates({
    bool showModal = true,
    bool autoDownload = false,
  }) async {
    if (isCheckingUpdate) return;
    isCheckingUpdate = true;
    updateStatusMessage = 'Checking GitHub Releases...';
    notifyListeners();

    final info = await GitHubUpdater.checkLatestRelease(
      githubUrl: extData.githubUrl,
      currentVersion: extData.appVersion,
      currentShortVersion: extData.shortVersion,
      currentBuildDate: extData.buildDate,
      channel: settings.updateChannel,
    );
    currentUpdateInfo = info;
    isCheckingUpdate = false;

    if (info.checkError.isNotEmpty) {
      updateStatusMessage = info.checkError;
      if (showModal) {
        showUpdateDialogPending = true;
        showToast(info.checkError, isError: true);
      }
      notifyListeners();
      return;
    }

    if (info.readyToInstall) {
      updateStatusMessage =
          'Update ${info.shortVersion} is downloaded and ready to install on restart.';
      if (showModal) showUpdateDialogPending = true;
      notifyListeners();
      return;
    }

    if (!info.isUpToDate) {
      updateStatusMessage = 'Update ${info.shortVersion} available on GitHub.';
      if (showModal) {
        showUpdateDialogPending = true;
      }
      notifyListeners();
      if (autoDownload && info.assetDownloadUrl.isNotEmpty) {
        await downloadAvailableUpdate(silent: !showModal);
      } else if (showModal) {
        showToast('New update available: ${info.shortVersion}');
      }
      return;
    }

    updateStatusMessage = 'Up to date (${info.currentVersion}).';
    if (showModal) {
      showUpdateDialogPending = true;
      showToast('Preserve Data Studio is up to date (${info.currentVersion})');
    }
    notifyListeners();
  }

  Future<void> downloadAvailableUpdate({bool silent = false}) async {
    if (isDownloadingUpdate) return;
    final info = currentUpdateInfo;
    if (info.isUpToDate || info.assetDownloadUrl.isEmpty) {
      if (!silent) {
        showToast('No downloadable Windows package found for this release.',
            isError: true);
      }
      return;
    }

    isDownloadingUpdate = true;
    updateDownloadProgress = 0.0;
    updateStatusMessage = 'Downloading ${info.shortVersion} from GitHub...';
    notifyListeners();

    try {
      final manifest = await GitHubUpdater.downloadUpdate(
        info: info,
        onProgress: (p) {
          updateDownloadProgress = p;
          notifyListeners();
        },
      );
      pendingUpdate = manifest;
      currentUpdateInfo = info.copyWith(
        downloadedFilePath: manifest.filePath,
        readyToInstall: true,
      );
      isDownloadingUpdate = false;
      updateDownloadProgress = 1.0;
      updateStatusMessage =
          'Update ${manifest.version} downloaded. Restart to install.';
      showToast(
          'Update ${manifest.version} downloaded from GitHub and will install on restart.');
      notifyListeners();
    } catch (e) {
      isDownloadingUpdate = false;
      updateStatusMessage = 'Download failed: $e';
      showToast('Failed to download update: $e', isError: true);
      notifyListeners();
    }
  }

  Future<void> restartAndInstallUpdate() async {
    final pending = pendingUpdate;
    if (pending == null) return;
    final launched = await GitHubUpdater.launchInstallAndRestart(pending);
    if (launched) {
      exit(0);
    } else {
      showToast('Could not start update installer.', isError: true);
    }
  }

  void consumeUpdateDialogTrigger() {
    showUpdateDialogPending = false;
  }

  void submitDiagnosticReport(String email, String message) {
    _engine.saveDiagnosticReport(email, message);
    showToast('Thank you! Diagnostic feedback saved to logs/diagnostics.log');
  }

  void rescanConnectedStorage({bool showMessage = false}) {
    connectedDrives = _engine.getConnectedDrives();
    _rebuildDiskRoots();
    if (showMessage) {
      showToast(
          'Storage rescan complete. Detected ${connectedDrives.length} drive(s).');
    }
    notifyListeners();
  }

  void _rebuildDiskRoots() {
    diskRoots = connectedDrives.map((d) {
      final spaceInfo = d.isReady
          ? ' (${formatBytes(d.freeBytes)} Free / ${formatBytes(d.totalBytes)})'
          : '';
      final tag = d.isExternal
          ? ' [EXTERNAL USB]'
          : (d.isSystemDrive ? ' [SYSTEM OS]' : ' [LOCAL DISK]');
      return DiskExplorerNode(
        name: '[${d.driveLetter}] ${d.volumeLabel}$tag$spaceInfo',
        fullPath: d.rootPath,
        isDrive: true,
        isDirectory: true,
        sizeBytes: d.totalBytes,
      );
    }).toList();
    disksInitialized = true;
  }

  void setBackupTargetDrive(String driveRoot) {
    var target = driveRoot;
    if (target.isNotEmpty && !target.endsWith('\\')) target += '\\';
    target += 'PreserveData_Backups';
    setDefaultDestination(target);
    showToast('Backup target set to: $target');
  }

  void setBackupSourceDrive(String driveRoot) {
    activeTab = AppTab.backupWizard;
    if (!disksInitialized) _rebuildDiskRoots();
    final normTarget =
        driveRoot.length >= 2 ? driveRoot.substring(0, 2) : driveRoot;
    for (final root in diskRoots) {
      final rootLetter = root.fullPath.length >= 2
          ? root.fullPath.substring(0, 2)
          : root.fullPath;
      final match = rootLetter.toLowerCase() == normTarget.toLowerCase();
      setDiskNodeSelected(root, match);
    }
    showToast('Selected drive [$normTarget] for backup.');
    notifyListeners();
  }

  Future<void> toggleDiskExpand(DiskExplorerNode node) async {
    node.isExpanded = !node.isExpanded;
    if (node.isExpanded && !node.isPopulated && !node.isLoading) {
      node.isLoading = true;
      notifyListeners();
      final children = await _engine.listDirectoryAsync(node.fullPath);
      for (final child in children) {
        child.isSelected = node.isSelected;
      }
      node.children = children;
      node.isPopulated = true;
      node.isLoading = false;
    }
    notifyListeners();
  }

  void setDiskNodeSelected(DiskExplorerNode node, bool selected) {
    node.isSelected = selected;
    for (final child in node.children) {
      setDiskNodeSelected(child, selected);
    }
    if (wizardShowEstimate) {
      scheduleBackupEstimate();
    }
    notifyListeners();
  }

  void setAllDisksSelected(bool selected) {
    for (final root in diskRoots) {
      setDiskNodeSelected(root, selected);
    }
    if (wizardShowEstimate) {
      scheduleBackupEstimate();
    }
    notifyListeners();
  }

  Future<void> selectSpecialFolder(String targetPath) async {
    if (targetPath.length < 3) return;
    final rootDrive = targetPath.substring(0, 3).toLowerCase();
    for (final root in diskRoots) {
      if (root.fullPath.toLowerCase().startsWith(rootDrive)) {
        if (!root.isPopulated) {
          root.children = await _engine.listDirectoryAsync(root.fullPath);
          root.isPopulated = true;
        }
        root.isExpanded = true;
        for (final child in root.children) {
          if (targetPath.toLowerCase() == child.fullPath.toLowerCase()) {
            setDiskNodeSelected(child, true);
            showToast('Selected: ${child.name}');
            notifyListeners();
            return;
          }
          if (targetPath.toLowerCase().startsWith(child.fullPath.toLowerCase())) {
            if (!child.isPopulated) {
              child.children = await _engine.listDirectoryAsync(child.fullPath);
              child.isPopulated = true;
            }
            child.isExpanded = true;
            for (final grandChild in child.children) {
              if (targetPath.toLowerCase() ==
                  grandChild.fullPath.toLowerCase()) {
                setDiskNodeSelected(grandChild, true);
                showToast('Selected: ${grandChild.name}');
                notifyListeners();
                return;
              }
            }
          }
        }
      }
    }
    notifyListeners();
  }

  List<String> collectSelectedBackupSources() {
    final out = <String>[];
    void walk(List<DiskExplorerNode> nodes) {
      for (final n in nodes) {
        if (n.isSelected) {
          out.add(n.fullPath);
        } else if (n.isDirectory && n.isPopulated) {
          walk(n.children);
        }
      }
    }
    walk(diskRoots);
    return out;
  }

  ({int items, int folders, int bytes}) countSelectedDiskItems() {
    int items = 0;
    int folders = 0;
    int bytes = 0;
    void walk(List<DiskExplorerNode> nodes) {
      for (final n in nodes) {
        if (n.isSelected) {
          items++;
          if (n.isDirectory) folders++;
          bytes += n.sizeBytes;
        } else if (n.isDirectory && n.isPopulated) {
          walk(n.children);
        }
      }
    }
    walk(diskRoots);
    return (items: items, folders: folders, bytes: bytes);
  }

  void startBackupJob() {
    final sources = collectSelectedBackupSources();
    if (sources.isEmpty) {
      showToast('Please check at least one disk, folder, or file to backup.',
          isError: true);
      return;
    }
    if (wizardDestDir.trim().isEmpty) {
      showToast('Please specify a destination vault directory.', isError: true);
      return;
    }
    if (wizardEncrypt && wizardPassword.isEmpty) {
      showToast('Please enter an encryption password.', isError: true);
      return;
    }

    final excludes = wizardExcludePattern
        .split(',')
        .map((e) => e.trim())
        .where((e) => e.isNotEmpty)
        .toList();

    _notifiedCompletion = false;
    final ok = _engine.startBackup(
      profileName: wizardProfileName,
      sourcePaths: sources,
      destinationDirectory: wizardDestDir,
      backupType: wizardBackupType,
      compressionLevel: wizardCompression,
      excludePatterns: excludes,
      enableEncryption: wizardEncrypt,
      encryptionPassword: wizardPassword,
    );
    if (ok) {
      isBackupModal = true;
      isProgressHiddenToStrip = false;
      showProgressModal = true;
      _scheduleNextPoll(const Duration(milliseconds: 80));
      showToast('Backup operation initiated in background!');
      notifyListeners();
    } else {
      showToast('Could not start backup (another task may be running).',
          isError: true);
    }
  }

  void setRestoreArchivePath(String path) {
    if (restoreArchivePath == path) return;
    restoreArchivePath = path;
    restoreArchiveIsEncrypted = false;
    restorePassword = '';
    loadedRestoreManifest = null;
    loadedSystemImageManifest = null;
    notifyListeners();
  }

  void setWizardEnableAutomation(bool enabled) {
    wizardEnableAutomation = enabled;
    notifyListeners();
  }

  void setWizardScheduleEnabled(bool enabled) {
    wizardScheduleEnabled = enabled;
    notifyListeners();
  }

  void setWizardScheduleInterval(int minutes) {
    wizardScheduleIntervalMinutes = minutes < 1 ? 1 : minutes;
    notifyListeners();
  }

  void setHealthArchivePath(String path) {
    if (healthArchivePath == path) return;
    healthArchivePath = path;
    healthArchiveIsEncrypted = false;
    healthPassword = '';
    healthReport = null;
    notifyListeners();
  }

  Future<void> probeHealthArchiveEncryption() async {
    final trimmed = healthArchivePath.trim();
    if (trimmed.isEmpty || !_engineInitialized) return;
    if (_engine.isSystemImageFile(trimmed)) {
      final sysM = await _engine.readSystemImageManifestAsync(trimmed, '');
      healthArchiveIsEncrypted = sysM.isEncrypted;
      notifyListeners();
      return;
    }
    final res = await _engine.readManifestAsync(trimmed, password: '');
    healthArchiveIsEncrypted =
        res.isEncrypted || (res.manifest?.isEncrypted ?? false);
    if (healthArchiveIsEncrypted && healthPassword.isEmpty) {
      showToast(
        'Archive is password protected. Enter password to run integrity scan.',
        isError: false,
      );
    }
    notifyListeners();
  }

  void saveWizardAsProfile() {
    final sources = collectSelectedBackupSources();
    if (sources.isEmpty) {
      showToast(
        'Please check at least one disk, folder, or file for this profile.',
        isError: true,
      );
      return;
    }
    if (wizardEncrypt && wizardPassword.isEmpty) {
      showToast(
        'Please enter an encryption password or disable encryption.',
        isError: true,
      );
      return;
    }
    const labels = ['Full', 'Incremental', 'Differential'];
    final excludes = wizardExcludePattern
        .split(',')
        .map((e) => e.trim())
        .where((e) => e.isNotEmpty)
        .toList();
    final profile = BackupProfileData(
      id: 'PROF_${DateTime.now().microsecondsSinceEpoch}',
      name: wizardProfileName.trim().isEmpty
          ? 'Scheduled Backup'
          : wizardProfileName.trim(),
      sourcePaths: List<String>.from(sources),
      destinationDirectory: wizardDestDir.trim().isEmpty
          ? settings.defaultDestinationDirectory
          : wizardDestDir.trim(),
      backupType: wizardBackupType.clamp(0, 2),
      backupTypeLabel: labels[wizardBackupType.clamp(0, 2)],
      compressionLevel: wizardCompression.clamp(0, 4),
      excludePatterns: excludes,
      enableEncryption: wizardEncrypt,
      encryptionPassword: wizardEncrypt ? wizardPassword : '',
      scheduleEnabled: wizardScheduleEnabled,
      scheduleIntervalMinutes:
          wizardScheduleIntervalMinutes < 1 ? 1 : wizardScheduleIntervalMinutes,
    );
    saveProfile(profile);
    showToast('Automation profile saved to Profiles & Automation!');
    notifyListeners();
  }

  // Restore Studio helpers
  Future<void> openArchiveDirectly(String path) async {
    restoreArchivePath = path;
    loadedRestoreManifest = null;
    activeTab = AppTab.restoreStudio;
    await loadRestoreManifest(fromDirectOpen: true);
  }

  Future<void> loadRestoreManifest({bool fromDirectOpen = false}) async {
    if (restoreArchivePath.trim().isEmpty) {
      showToast('Please select a backup archive file first.', isError: true);
      return;
    }
    loadedRestoreManifest = null;
    loadedSystemImageManifest = null;
    isLoadingManifest = true;
    notifyListeners();

    if (_engineInitialized &&
        _engine.isSystemImageFile(restoreArchivePath.trim())) {
      final sysM = await _engine.readSystemImageManifestAsync(
        restoreArchivePath.trim(),
        restorePassword,
      );
      isLoadingManifest = false;
      restoreArchiveIsEncrypted = sysM.isEncrypted;
      if (sysM.success) {
        loadedSystemImageManifest = sysM;
        showToast(
            'Loaded ${sysM.backupMode.toUpperCase()} image (${sysM.partitions.length} partitions).');
        if (systemDisks.isEmpty) {
          unawaited(loadSystemDisks());
        }
      } else {
        showToast(
            sysM.isEncrypted && restorePassword.isEmpty
                ? 'Archive is password protected. Enter the password and click Load Archive.'
                : (sysM.errorMessage.isNotEmpty
                    ? sysM.errorMessage
                    : 'Failed to read system image manifest.'),
            isError: true);
      }
      notifyListeners();
      return;
    }

    final res = await _engine.readManifestAsync(
      restoreArchivePath.trim(),
      password: restorePassword,
    );
    isLoadingManifest = false;
    restoreArchiveIsEncrypted =
        res.isEncrypted || (res.manifest?.isEncrypted ?? false);

    if (res.success && res.manifest != null) {
      loadedRestoreManifest = res.manifest;
      final parts = restoreArchivePath
          .trim()
          .split(RegExp(r'[\\/]'))
          .where((s) => s.isNotEmpty);
      final name = parts.isNotEmpty ? parts.last : restoreArchivePath.trim();
      showToast(fromDirectOpen
          ? 'Opened Preserve Data Backup file: $name'
          : 'Manifest loaded successfully!');
    } else {
      showToast(
          res.error.isNotEmpty
              ? res.error
              : 'Could not read manifest. If encrypted, enter decryption password above.',
          isError: true);
    }
    notifyListeners();
  }

  void setRestoreTreeSelection(FileTreeNode node, bool selected) {
    node.isSelected = selected;
    for (final child in node.children) {
      setRestoreTreeSelection(child, selected);
    }
    notifyListeners();
  }

  ({int count, int bytes}) countSelectedRestoreFiles() {
    final root = loadedRestoreManifest?.rootNode;
    if (root == null) return (count: 0, bytes: 0);
    int count = 0;
    int bytes = 0;
    void walk(FileTreeNode n) {
      if (!n.isFolder && n.isSelected) {
        count++;
        bytes += n.sizeBytes;
      }
      for (final c in n.children) {
        walk(c);
      }
    }
    walk(root);
    return (count: count, bytes: bytes);
  }

  List<String> collectSelectedRestorePaths() {
    final root = loadedRestoreManifest?.rootNode;
    if (root == null) return const [];
    final out = <String>[];
    void walk(FileTreeNode n) {
      if (!n.isFolder && n.isSelected) {
        out.add(n.relativePath);
      }
      for (final c in n.children) {
        walk(c);
      }
    }
    walk(root);
    return out;
  }

  void startRestoreJob() {
    final paths = collectSelectedRestorePaths();
    if (paths.isEmpty) {
      showToast('Please select at least one file to restore.', isError: true);
      return;
    }
    if (!restoreToOriginal && restoreDestDir.trim().isEmpty) {
      showToast(
          "Please specify a destination directory or choose 'Restore to original location'.",
          isError: true);
      return;
    }
    _notifiedCompletion = false;
    final ok = _engine.startRestore(
      archivePath: restoreArchivePath.trim(),
      destinationDirectory: restoreDestDir.trim(),
      restoreToOriginal: restoreToOriginal,
      selectedRelativePaths: paths,
      conflictPolicy: restoreConflictPolicy,
      verifyIntegrityAfterRestore: restoreVerifyHash,
      encryptionPassword: restorePassword,
    );
    if (ok) {
      isBackupModal = false;
      isProgressHiddenToStrip = false;
      showProgressModal = true;
      _scheduleNextPoll(const Duration(milliseconds: 80));
      showToast('Restore operation initiated in background!');
      notifyListeners();
    } else {
      showToast('Could not start restore (another task may be running).',
          isError: true);
    }
  }

  // Health Check
  Future<void> runHealthCheck() async {
    if (healthArchivePath.trim().isEmpty) {
      showToast('Please specify an archive path to verify.', isError: true);
      return;
    }
    isCheckingHealth = true;
    notifyListeners();

    if (_engineInitialized &&
        _engine.isSystemImageFile(healthArchivePath.trim())) {
      final vr = await _engine.verifySystemImageAsync(
          healthArchivePath.trim(), healthPassword);
      if (!vr.success &&
          vr.summaryMessage.toLowerCase().contains('password')) {
        healthArchiveIsEncrypted = true;
      }
      healthReport = HealthReportData(
        overallArchiveHealthy: vr.success,
        totalEntries: vr.totalBlocks,
        healthyEntries: vr.verifiedBlocks,
        corruptedEntries: vr.corruptedBlocks,
        totalBytes: vr.totalRawBytes,
        summaryMessage: vr.summaryMessage,
        records: [
          HealthRecordData(
            relativePath:
                'PDSYS01 Image Blocks (${vr.verifiedBlocks}/${vr.totalBlocks} verified, ${vr.zeroBlocks} zero-skipped)',
            sizeBytes: vr.totalRawBytes,
            compressedBytes: vr.manifest.totalStoredBytes,
            manifestSha256: 'SHA-256 block table',
            computedSha256: vr.corruptedBlocks == 0 ? 'SHA-256 matched' : 'MISMATCH',
            isHealthy: vr.success && vr.corruptedBlocks == 0,
            statusText: vr.success ? 'Verified 100% OK' : 'Integrity Mismatch',
          ),
        ],
      );
      isCheckingHealth = false;
      showToast(vr.summaryMessage, isError: !vr.success);
      refreshActivityAndProfiles();
      notifyListeners();
      return;
    }

    if (_engineInitialized && !healthArchiveIsEncrypted) {
      final probe =
          await _engine.readManifestAsync(healthArchivePath.trim(), password: '');
      if (probe.isEncrypted || (probe.manifest?.isEncrypted ?? false)) {
        healthArchiveIsEncrypted = true;
        if (healthPassword.isEmpty) {
          isCheckingHealth = false;
          showToast(
            'Archive is password protected. Enter the password and click Scan.',
            isError: true,
          );
          notifyListeners();
          return;
        }
      }
    }

    final report = await _engine.verifyArchiveAsync(
        healthArchivePath.trim(), healthPassword);
    healthReport = report;
    isCheckingHealth = false;
    showToast(report.summaryMessage, isError: !report.overallArchiveHealthy);
    refreshActivityAndProfiles();
    notifyListeners();
  }

  // Profiles
  void saveProfile(BackupProfileData profile) {
    _engine.addOrUpdateProfile(profile);
    refreshActivityAndProfiles();
    showToast('Profile saved successfully!');
  }

  void deleteProfile(String id) {
    _engine.deleteProfile(id);
    refreshActivityAndProfiles();
  }

  void runProfile(String id) {
    _notifiedCompletion = false;
    final ok = _engine.runProfile(id);
    if (ok) {
      isBackupModal = true;
      isProgressHiddenToStrip = false;
      showProgressModal = true;
      _scheduleNextPoll(const Duration(milliseconds: 80));
      showToast('Scheduled backup profile triggered!');
      notifyListeners();
    } else {
      showToast('Could not run profile (engine may be busy).', isError: true);
    }
  }

  // Activity log
  void clearActivityHistory() {
    _engine.clearActivityLog();
    refreshActivityAndProfiles();
    showToast('History log cleared.');
  }

  // Task Modal controls
  void toggleTaskPause() {
    if (_engineInitialized) {
      _engine.togglePause(isBackupModal);
      taskProgress = _engine.getTaskProgress(isBackupModal);
    } else {
      taskProgress = TaskProgressData(
        statusCode: taskProgress.statusCode,
        statusText: taskProgress.statusText,
        isRunning: taskProgress.isRunning,
        isBackupBusy: taskProgress.isBackupBusy,
        isRestoreBusy: taskProgress.isRestoreBusy,
        isPaused: !taskProgress.isPaused,
        processedFiles: taskProgress.processedFiles,
        totalFiles: taskProgress.totalFiles,
        transferredBytes: taskProgress.transferredBytes,
        totalBytes: taskProgress.totalBytes,
        percent: taskProgress.percent,
        speedMBs: taskProgress.speedMBs,
        elapsedMs: taskProgress.elapsedMs,
        remainingSec: taskProgress.remainingSec,
        statusMessage: taskProgress.statusMessage,
        errorMessage: taskProgress.errorMessage,
      );
    }
    notifyListeners();
  }

  void minimizeProgressToStrip() {
    showProgressModal = false;
    isProgressHiddenToStrip = true;
    notifyListeners();
  }

  void restoreProgressFromStrip() {
    isProgressHiddenToStrip = false;
    showProgressModal = true;
    notifyListeners();
  }

  void cancelTask() {
    if (_engineInitialized) {
      _engine.requestCancel(isBackupModal);
    }
  }

  void closeProgressModal() {
    showProgressModal = false;
    isProgressHiddenToStrip = false;
    if (_engineInitialized) {
      _engine.resetTaskProgress(isBackupModal);
    }
    refreshActivityAndProfiles();
    notifyListeners();
  }

  // Dialog & OS Shell helpers
  String pickFolder(String title, {String initialDir = ''}) =>
      _engine.selectFolder(hwnd, title, initialDir: initialDir);

  String? pickSingleArchive(String title, {String? initialDir}) {
    final res = _engine.selectFiles(
      hwnd,
      title,
      'Preserve Data Backup file (*.pdi;*.zip;*.pvault)',
      '*.pdi;*.zip;*.pvault',
      allowMulti: false,
      initialDir: initialDir ?? archiveBrowseInitialDir,
    );
    return res.isNotEmpty ? res.first : null;
  }

  List<String> pickFiles(String title) {
    return _engine.selectFiles(hwnd, title, 'All Files (*.*)', '*.*',
        allowMulti: true);
  }

  List<String> pickMultipleArchives(String title) {
    return _engine.selectFiles(
      hwnd,
      title,
      'Preserve Data Backup file (*.pdi;*.zip;*.pvault)',
      '*.pdi;*.zip;*.pvault',
      allowMulti: true,
      initialDir: archiveBrowseInitialDir,
    );
  }

  String saveFileDialog({
    required String title,
    required String filterName,
    required String filterSpec,
    String defaultExt = '',
    String defaultFileName = '',
    String initialDir = '',
  }) {
    if (!_engineInitialized) return '';
    return _engine.selectSaveFile(
      hwnd,
      title,
      filterName,
      filterSpec,
      defaultExt: defaultExt,
      defaultFileName: defaultFileName,
      initialDir: initialDir,
    );
  }

  void openPathOrUrl(String target, {bool createDir = false}) {
    _engine.openInExplorer(target, createDirIfMissing: createDir);
  }

  // ---------------------------------------------------------------------------
  // Other Tools Suite Operations
  // ---------------------------------------------------------------------------
  bool get isProcessElevated =>
      _engineInitialized ? _engine.isProcessElevated() : false;

  Future<ToolActionResultData> execToolAction(
      Map<String, dynamic> payload) async {
    if (!_engineInitialized) {
      return const ToolActionResultData(summary: 'Engine not initialized.');
    }
    final res = await _engine.execToolActionAsync(payload);
    final op = payload['op'] as String? ?? '';
    if (res.success &&
        const {
          'import_tasks',
          'batch_profile_dest',
          'migrate_vault',
          'merge_images',
          'delete_image',
          'mount_image',
          'unmount_image',
          'emergency_media',
        }.contains(op)) {
      if (op == 'migrate_vault' && res.outputPath.isNotEmpty) {
        settings = _engine.getSettings();
        wizardDestDir = settings.defaultDestinationDirectory;
        restoreDestDir = settings.defaultDestinationDirectory;
      }
      refreshActivityAndProfiles();
      if (op == 'migrate_vault' || op == 'format_drive') {
        rescanConnectedStorage();
      }
    }
    return res;
  }

  Future<BootMenuStatusData> getBootMenuStatus({bool attemptElevation = false}) {
    if (!_engineInitialized) return Future.value(const BootMenuStatusData());
    return _engine.getBootMenuStatusAsync(attemptElevation: attemptElevation);
  }

  ({List<String> availableLetters, List<MountedImageData> mounted})
      getMountState() {
    if (!_engineInitialized) {
      return (availableLetters: const ['Z:', 'Y:'], mounted: const []);
    }
    return _engine.getMountState();
  }

  Future<List<ArchiveCatalogItemData>> scanArchiveCatalog(
      List<String> extraDirs) {
    if (!_engineInitialized) return Future.value(const []);
    return _engine.scanArchiveCatalogAsync(extraDirs);
  }

  Map<String, dynamic> getStoragePathsSummary() {
    if (!_engineInitialized) return const {};
    return _engine.getStoragePathsSummary();
  }

  bool startWipeFreeSpace(String driveRoot, int passes) {
    if (!_engineInitialized) return false;
    return _engine.startWipeFreeSpace(driveRoot, passes);
  }

  WipeProgressData getWipeProgress() {
    if (!_engineInitialized) return const WipeProgressData();
    return _engine.getWipeProgress();
  }

  void cancelWipe() {
    if (_engineInitialized) _engine.cancelWipe();
  }

  Future<DiskMbrReportData> inspectDisksMbr(int diskNumber,
      {bool attemptElevation = false}) {
    if (!_engineInitialized) return Future.value(const DiskMbrReportData());
    return _engine.inspectDisksMbrAsync(diskNumber,
        attemptElevation: attemptElevation);
  }

  Future<VssDiagnosticData> queryVss({bool deepScan = false}) {
    if (!_engineInitialized) return Future.value(const VssDiagnosticData());
    return _engine.queryVssAsync(deepScan: deepScan);
  }

  Future<WmiDiagnosticData> queryWmi({bool attemptElevation = false}) {
    if (!_engineInitialized) return Future.value(const WmiDiagnosticData());
    return _engine.queryWmiAsync(attemptElevation: attemptElevation);
  }

  Future<({List<NetAdapterData> adapters, PxeServerStatusData status, bool ok, String error})>
      pxeCommand(Map<String, dynamic> cmd) async {
    if (!_engineInitialized) {
      return (
        adapters: const <NetAdapterData>[],
        status: const PxeServerStatusData(),
        ok: false,
        error: 'Engine not initialized',
      );
    }
    final res = await _engine.pxeControlAsync(cmd);
    final adapters = (res['adapters'] as List<dynamic>? ?? [])
        .map((e) => NetAdapterData.fromJson(e as Map<String, dynamic>))
        .toList();
    final st = res['status'] is Map<String, dynamic>
        ? PxeServerStatusData.fromJson(res['status'] as Map<String, dynamic>)
        : const PxeServerStatusData();
    return (
      adapters: adapters,
      status: st,
      ok: res['success'] as bool? ?? true,
      error: res['error'] as String? ?? '',
    );
  }

  CombinedLogsData getCombinedLogs({int maxLines = 400}) {
    if (!_engineInitialized) return const CombinedLogsData();
    return _engine.getCombinedLogs(maxLines: maxLines);
  }

  Future<HealthReportData> verifyArchiveFile(String path, String password) {
    if (!_engineInitialized) {
      return Future.value(const HealthReportData(
        overallArchiveHealthy: false,
        totalEntries: 0,
        healthyEntries: 0,
        corruptedEntries: 0,
        totalBytes: 0,
        summaryMessage: 'Engine not initialized.',
        records: [],
      ));
    }
    return _engine.verifyArchiveAsync(path, password);
  }

  // ---------------------------------------------------------------------------
  // System / Disk / Partition Block-Level Imaging Actions (PDSYS01 + Live VSS)
  // ---------------------------------------------------------------------------
  Future<void> loadSystemBackupPlan() async {
    if (!_engineInitialized || isLoadingSystemPlan) return;
    isLoadingSystemPlan = true;
    notifyListeners();
    systemBackupPlan = await _engine.getSystemBackupPlanAsync();
    isLoadingSystemPlan = false;
    notifyListeners();
  }

  Future<void> loadSystemDisks() async {
    if (!_engineInitialized || isLoadingSystemDisks) return;
    isLoadingSystemDisks = true;
    notifyListeners();
    systemDisks = await _engine.getSystemDisksAsync();
    isLoadingSystemDisks = false;
    notifyListeners();
  }

  void _startSysImgPolling() {
    _sysImgPollTimer?.cancel();
    _sysImgPollTimer =
        Timer.periodic(const Duration(milliseconds: 220), (timer) {
      if (_disposed || !_engineInitialized) {
        timer.cancel();
        return;
      }
      sysImgProgress = _engine.getSystemImageProgress();
      notifyListeners();
      if (!sysImgProgress.isRunning && sysImgProgress.isFinished) {
        timer.cancel();
        if (sysImgProgress.isSuccess) {
          showToast(sysImgProgress.statusMessage.isNotEmpty
              ? sysImgProgress.statusMessage
              : 'System image operation completed.');
        } else {
          showToast(
              sysImgProgress.errorMessage.isNotEmpty
                  ? sysImgProgress.errorMessage
                  : 'System image operation failed.',
              isError: true);
        }
        refreshActivityAndProfiles();
        notifyListeners();
      }
    });
  }

  Future<bool> startSystemImageBackup({
    required String mode, // "system" or "disk" or "partition"
    int diskNumber = 0,
    List<int> partitionNumbers = const [],
    required String outputPath,
    required String profileName,
    required int compressionLevel,
    required bool encrypt,
    required String password,
  }) async {
    if (!_engineInitialized) {
      showToast('Engine not initialized.', isError: true);
      return false;
    }
    if (outputPath.trim().isEmpty) {
      showToast('Please choose a destination image path (.pdi).', isError: true);
      return false;
    }
    if (encrypt && password.trim().isEmpty) {
      showToast('Please enter an encryption password.', isError: true);
      return false;
    }
    final res = await _engine.startSystemImageBackupAsync({
      'mode': mode,
      'diskNumber': diskNumber,
      'partitionNumbers': partitionNumbers,
      'outputPath': outputPath.trim(),
      'profileName': profileName.trim(),
      'compressionLevel': compressionLevel,
      'encrypt': encrypt,
      'password': password,
    });
    final ok = res['success'] as bool? ?? false;
    if (!ok) {
      showToast(res['error'] as String? ?? 'Could not start system backup.',
          isError: true);
      return false;
    }
    sysImgProgress = const SystemImageProgressData(
      isRunning: true,
      operationName: 'System Backup',
      statusMessage: 'Preparing VSS snapshot & partition layout...',
    );
    _startSysImgPolling();
    notifyListeners();
    return true;
  }

  Future<bool> startSystemImageRestore({
    required String imagePath,
    required String password,
    required int targetDiskNumber,
    int sourcePartitionIndex = -1,
    String targetPartitionDrive = '',
    bool repairBootWithBcdboot = true,
  }) async {
    if (!_engineInitialized) {
      showToast('Engine not initialized.', isError: true);
      return false;
    }
    final res = await _engine.startSystemImageRestoreAsync({
      'imagePath': imagePath.trim(),
      'password': password,
      'targetDiskNumber': targetDiskNumber,
      'sourcePartitionIndex': sourcePartitionIndex,
      'targetPartitionDrive': targetPartitionDrive,
      'repairBootWithBcdboot': repairBootWithBcdboot,
    });
    final ok = res['success'] as bool? ?? false;
    if (!ok) {
      showToast(res['error'] as String? ?? 'Could not start image restore.',
          isError: true);
      return false;
    }
    sysImgProgress = const SystemImageProgressData(
      isRunning: true,
      operationName: 'System/Disk Restore',
      statusMessage: 'Starting block-level restore...',
    );
    _startSysImgPolling();
    notifyListeners();
    return true;
  }

  void cancelSystemImageJob() {
    if (_engineInitialized) _engine.cancelSystemImageJob();
  }
}
