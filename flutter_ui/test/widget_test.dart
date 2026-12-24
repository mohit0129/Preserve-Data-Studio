import 'package:flutter/material.dart';
import 'package:flutter_test/flutter_test.dart';

import 'package:preserve_data_studio/l10n/localization.dart';
import 'package:preserve_data_studio/models/engine_models.dart';
import 'package:preserve_data_studio/services/github_updater.dart';
import 'package:preserve_data_studio/state/app_controller.dart';
import 'package:preserve_data_studio/theme/app_theme.dart';
import 'package:preserve_data_studio/ui/modals/task_progress_modal.dart';
import 'package:preserve_data_studio/ui/modals/tool_modals_archive.dart';
import 'package:preserve_data_studio/ui/modals/tool_modals_system.dart';
import 'package:preserve_data_studio/ui/sidebar.dart';
import 'package:preserve_data_studio/ui/top_app_bar.dart';
import 'package:preserve_data_studio/ui/views/backup_wizard_view.dart';
import 'package:preserve_data_studio/ui/views/dashboard_view.dart';
import 'package:preserve_data_studio/ui/views/health_check_view.dart';
import 'package:preserve_data_studio/ui/views/history_view.dart';
import 'package:preserve_data_studio/ui/views/other_tools_view.dart';
import 'package:preserve_data_studio/ui/views/profiles_view.dart';
import 'package:preserve_data_studio/ui/views/restore_studio_view.dart';
import 'package:preserve_data_studio/ui/views/settings_view.dart';

class _TestAppController extends AppController {
  BackupProfileData? lastSavedProfile;
  String? pickedFolderResult;
  String? lastPickFolderInitialDir;
  String? lastSavedOpenDir;
  List<String> openedTargets = [];
  BootMenuStatusData bootMenuStatus = const BootMenuStatusData();
  DiskMbrReportData diskMbrReport = const DiskMbrReportData();
  VssDiagnosticData vssStatus = const VssDiagnosticData();
  WmiDiagnosticData wmiStatus = const WmiDiagnosticData();
  List<ArchiveCatalogItemData> archiveCatalog = const [];
  CombinedLogsData combinedLogs =
      const CombinedLogsData(logsDir: r'C:\temp\pds_logs');
  bool? lastWmiAttemptElevation;
  bool? lastMbrAttemptElevation;

  @override
  void refreshActivityAndProfiles() {}

  @override
  void openPathOrUrl(String target, {bool createDir = false}) {
    openedTargets.add(target);
  }

  @override
  void saveProfile(BackupProfileData profile) {
    lastSavedProfile = profile;
    profiles = [profile];
    notifyListeners();
  }

  @override
  String pickFolder(String title, {String initialDir = ''}) {
    lastPickFolderInitialDir = initialDir;
    return pickedFolderResult ?? '';
  }

  @override
  void setDefaultArchiveOpenDirectory(
    String dir, {
    bool allowEmpty = false,
    bool notify = true,
  }) {
    final cleaned = dir.trim();
    if (!allowEmpty && cleaned.isEmpty) return;
    settings.defaultArchiveOpenDirectory = cleaned;
    lastSavedOpenDir = cleaned;
    if (notify) notifyListeners();
  }

  @override
  Future<BootMenuStatusData> getBootMenuStatus(
          {bool attemptElevation = false}) =>
      Future.value(bootMenuStatus);

  @override
  ({List<String> availableLetters, List<MountedImageData> mounted})
      getMountState() =>
          (availableLetters: const ['Z:', 'Y:'], mounted: const []);

  @override
  Future<List<ArchiveCatalogItemData>> scanArchiveCatalog(
          List<String> extraDirs) =>
      Future.value(archiveCatalog);

  @override
  Map<String, dynamic> getStoragePathsSummary() => {
        'vaultDir': settings.defaultDestinationDirectory,
        'openDir': settings.defaultArchiveOpenDirectory,
        'tempCacheBytes': 0,
      };

  @override
  WipeProgressData getWipeProgress() => const WipeProgressData();

  @override
  Future<DiskMbrReportData> inspectDisksMbr(int diskNumber,
      {bool attemptElevation = false}) {
    lastMbrAttemptElevation = attemptElevation;
    return Future.value(diskMbrReport);
  }

  @override
  Future<VssDiagnosticData> queryVss({bool deepScan = false}) =>
      Future.value(vssStatus);

  @override
  Future<WmiDiagnosticData> queryWmi({bool attemptElevation = false}) {
    lastWmiAttemptElevation = attemptElevation;
    return Future.value(wmiStatus);
  }

  @override
  Future<
      ({
        List<NetAdapterData> adapters,
        PxeServerStatusData status,
        bool ok,
        String error
      })> pxeCommand(Map<String, dynamic> cmd) async => (
        adapters: const [
          NetAdapterData(
              name: 'Ethernet', ipAddress: '192.168.1.10', isLoopback: false),
        ],
        status: const PxeServerStatusData(),
        ok: true,
        error: '',
      );

  @override
  CombinedLogsData getCombinedLogs({int maxLines = 400}) => combinedLogs;
}

void main() {
  test('formatBytes formats byte sizes cleanly', () {
    expect(formatBytes(0), '0 B');
    expect(formatBytes(512), '512 B');
    expect(formatBytes(1024), '1.00 KB');
    expect(formatBytes(1024 * 1024 * 5), '5.00 MB');
  });

  test('Localization translates and puts Hindi in 2nd place', () {
    expect(Localization.supportedLanguages[0].code, 'en');
    expect(Localization.supportedLanguages[1].code, 'hi');
    final l10n = Localization.instance;
    l10n.setLanguage('hi');
    expect(l10n.tr('TAB_DASHBOARD'), 'डैशबोर्ड');
    expect(l10n.tr('DASH_TITLE'), 'सिस्टम अवलोकन');
    expect(l10n.tr('TOOL_emergencyDisk_T'), 'इमरजेंसी डिस्क');
    expect(l10n.tr('SETTINGS_APPLY_REC'), 'अनुशंसित सेटिंग लागू करें');
    l10n.setLanguage('es');
    expect(l10n.tr('TAB_DASHBOARD'), 'Panel');
    expect(l10n.tr('WIZ_SAVE_PROFILE'), 'Save as Automated Profile');
    l10n.setLanguage('en');
    expect(l10n.tr('TAB_DASHBOARD'), 'Dashboard');
  });

  test('BackupManifestData builds hierarchical file tree', () {
    final manifest = BackupManifestData.fromJson({
      'backupId': 'PD_TEST_1',
      'profileName': 'Test',
      'timestampIso': '2026-12-04T12:00:00Z',
      'totalOriginalBytes': 2048,
      'totalCompressedBytes': 512,
      'files': [
        {
          'relativePath': 'docs/report.txt',
          'fileSize': 1024,
          'sha256': 'abc',
          'isDeleted': false,
        },
        {
          'relativePath': 'docs/data.csv',
          'fileSize': 1024,
          'sha256': 'def',
          'isDeleted': false,
        },
      ],
    });

    expect(manifest.fileCount, 2);
    expect(manifest.rootNode.children.length, 1);
    expect(manifest.rootNode.children.first.name, 'docs');
    expect(manifest.rootNode.children.first.isFolder, isTrue);
    expect(manifest.rootNode.children.first.children.length, 2);
  });

  testWidgets('Theme widgets render cleanly in Dark, Light, and Cyber palettes',
      (WidgetTester tester) async {
    for (final id in [0, 1, 2]) {
      final pal = AppPalette.forTheme(id);
      await tester.pumpWidget(
        MaterialApp(
          theme: pal.toMaterialTheme(),
          home: Scaffold(
            body: Column(
              children: [
                PageHeader(
                  title: 'Test Header',
                  subtitle: 'Subtitle',
                  accentColor: pal.accent,
                  pal: pal,
                ),
                StatusDotBadge(
                  text: 'READY',
                  bgColor: pal.successSoft,
                  dotColor: pal.success,
                  textColor: pal.success,
                ),
              ],
            ),
          ),
        ),
      );
      expect(find.text('Test Header'), findsOneWidget);
      expect(find.text('READY'), findsOneWidget);
    }
  });

  testWidgets(
      'Restore Studio shows password only for encrypted archives and keeps readonly original destination',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    tester.view.physicalSize = const Size(1400, 900);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    // 1. Unencrypted / before detection -> password field hidden
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: RestoreStudioView(controller: ctrl)),
      ),
    );
    expect(find.byKey(const Key('restore_password_field')), findsNothing);

    // 2. Encrypted archive detected -> password field appears
    ctrl.restoreArchiveIsEncrypted = true;
    ctrl.loadedRestoreManifest = BackupManifestData(
      backupId: 'PD_ENC_1',
      profileName: 'Encrypted Test',
      timestampIso: '2026-12-23T12:00:00Z',
      isEncrypted: true,
      totalOriginalBytes: 1024,
      totalCompressedBytes: 512,
      fileCount: 1,
      sourceRoots: const [r'C:\Users\Demo\Docs'],
      rootNode: FileTreeNode(name: 'Root', relativePath: '', isFolder: true),
    );
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: RestoreStudioView(controller: ctrl)),
      ),
    );
    final passField = find.byKey(const Key('restore_password_field'));
    expect(passField, findsOneWidget);
    await tester.enterText(passField, 'Secret#2026');
    expect(ctrl.restorePassword, 'Secret#2026');

    // 3. Checking Restore to original file locations keeps destination readonly & hides Browse
    expect(find.byKey(const Key('restore_dest_browse_btn')), findsOneWidget);
    await tester.tap(find.text('Restore to original file locations'));
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('restore_dest_browse_btn')), findsNothing);
    expect(find.text(r'C:\Users\Demo\Docs'), findsOneWidget);
  });

  testWidgets(
      'Health Check view shows password field only for encrypted archives',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    tester.view.physicalSize = const Size(1400, 900);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: HealthCheckView(controller: ctrl)),
      ),
    );
    expect(find.byKey(const Key('health_password_field')), findsNothing);

    ctrl.healthArchiveIsEncrypted = true;
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: HealthCheckView(controller: ctrl)),
      ),
    );
    final passField = find.byKey(const Key('health_password_field'));
    expect(passField, findsOneWidget);
    await tester.enterText(passField, 'HealthPass!99');
    expect(ctrl.healthPassword, 'HealthPass!99');

    // Loader card displays in the empty space while scanning
    ctrl.isCheckingHealth = true;
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: HealthCheckView(controller: ctrl)),
      ),
    );
    expect(find.byKey(const Key('health_check_loading_state')), findsOneWidget);
    expect(find.text('Checking Archive Health & Integrity...'), findsOneWidget);
  });

  testWidgets(
      'ProfilesView removes create button, edits in-place, and confirms delete',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    final prof = BackupProfileData(
      id: 'p1',
      name: 'Docs Plan',
      backupType: 0,
      backupTypeLabel: 'Full',
      compressionLevel: 2,
      sourcePaths: const [r'C:\Docs'],
    );
    ctrl.profiles = [prof];

    tester.view.physicalSize = const Size(1400, 900);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: ProfilesView(controller: ctrl)),
      ),
    );

    expect(find.text('Create New Backup Profile'), findsNothing);
    await tester.tap(find.text('Edit'));
    await tester.pumpAndSettle();

    expect(find.byKey(const Key('profile_backup_type_dropdown')), findsOneWidget);
    expect(
        find.byKey(const Key('profile_compression_dropdown')), findsOneWidget);
    expect(find.byKey(const Key('profile_encrypt_checkbox')), findsOneWidget);

    await tester.tap(find.byKey(const Key('profile_encrypt_checkbox')));
    await tester.pumpAndSettle();
    await tester.enterText(
        find.byKey(const Key('profile_password_field')), 'VaultPass');
    await tester.tap(find.text('Save Profile'));
    await tester.pumpAndSettle();

    expect(ctrl.lastSavedProfile?.id, 'p1');
    expect(ctrl.lastSavedProfile?.enableEncryption, isTrue);
    expect(ctrl.lastSavedProfile?.encryptionPassword, 'VaultPass');
    expect(ctrl.lastSavedProfile?.compressionLevel, 2);

    // Delete asks Yes / No confirmation
    await tester.tap(find.text('Delete'));
    await tester.pumpAndSettle();
    expect(find.text('Delete Backup Profile?'), findsOneWidget);
    expect(find.text('No'), findsOneWidget);
    expect(find.text('Yes, Delete'), findsOneWidget);
    await tester.tap(find.text('No'));
    await tester.pumpAndSettle();
    expect(ctrl.profiles.length, 1);

    // Backup Wizard tile 2 still holds creation automation checkbox
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(
          body: ListenableBuilder(
            listenable: ctrl,
            builder: (_, _) => BackupWizardView(controller: ctrl),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('backup_mode_chooser_screen')), findsOneWidget);
    expect(find.byKey(const Key('wizard_automation_checkbox')), findsNothing);
    await tester.tap(find.byKey(const Key('backup_mode_file')));
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('wizard_automation_checkbox')), findsOneWidget);
  });

  testWidgets(
      'Backup Wizard shows Estimated Size and Time only when checkbox is checked',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.diskRoots = [
      DiskExplorerNode(
        name: '[C:] System',
        fullPath: r'C:\',
        isDrive: true,
        isDirectory: true,
        isSelected: true,
        sizeBytes: 1024 * 1024 * 500,
      ),
    ];
    ctrl.backupEstimate = const BackupEstimateData(
      valid: true,
      totalFiles: 120,
      totalFolders: 14,
      totalOriginalBytes: 500 * 1024 * 1024,
      deltaFiles: 120,
      deltaOriginalBytes: 500 * 1024 * 1024,
      textBytes: 200 * 1024 * 1024,
      binaryBytes: 150 * 1024 * 1024,
      generalBytes: 100 * 1024 * 1024,
      mediaBytes: 50 * 1024 * 1024,
      sampleFilesTested: 16,
      activeCpuThreads: 8,
      destFreeBytes: 50 * 1024 * 1024 * 1024,
      destSpaceKnown: true,
      scanElapsedMs: 18,
      levels: [
        LevelEstimateData(
          level: 0,
          name: 'Store',
          codecName: 'RAW + FastCDC',
          estimatedCompressedBytes: 480 * 1024 * 1024,
          minCompressedBytes: 470 * 1024 * 1024,
          maxCompressedBytes: 490 * 1024 * 1024,
          savedBytes: 20 * 1024 * 1024,
          savedPercent: 4.0,
          estimatedBackupSec: 1.5,
          estimatedRestoreSec: 1.2,
          estimatedThroughputMBs: 333.0,
          estimatedRamMb: 30,
        ),
        LevelEstimateData(
          level: 4,
          name: 'Ultra Max',
          codecName: 'LZMA2-V5 Deep',
          estimatedCompressedBytes: 180 * 1024 * 1024,
          minCompressedBytes: 165 * 1024 * 1024,
          maxCompressedBytes: 195 * 1024 * 1024,
          savedBytes: 320 * 1024 * 1024,
          savedPercent: 64.0,
          estimatedBackupSec: 19.0,
          estimatedRestoreSec: 4.0,
          estimatedThroughputMBs: 26.0,
          estimatedRamMb: 160,
        ),
      ],
    );

    tester.view.physicalSize = const Size(1440, 920);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(
          body: ListenableBuilder(
            listenable: ctrl,
            builder: (_, _) => BackupWizardView(controller: ctrl),
          ),
        ),
      ),
    );

    await tester.pumpAndSettle();
    expect(find.byKey(const Key('backup_mode_chooser_screen')), findsOneWidget);
    expect(find.byKey(const Key('estimate_size_time_checkbox')), findsNothing);
    await tester.tap(find.byKey(const Key('backup_mode_file')));
    await tester.pumpAndSettle();

    // Unchecked by default -> panel must NOT be rendered
    final cbFinder = find.byKey(const Key('estimate_size_time_checkbox'));
    expect(cbFinder, findsOneWidget);
    expect(find.text('Estimated Size and Time'), findsOneWidget);
    expect(find.byKey(const Key('backup_estimate_panel')), findsNothing);

    // Check checkbox -> panel appears at top-right with size, time, and 5-level compare toggle
    await tester.ensureVisible(cbFinder);
    await tester.tap(cbFinder);
    await tester.pumpAndSettle();

    expect(ctrl.wizardShowEstimate, isTrue);
    expect(find.byKey(const Key('backup_estimate_panel')), findsOneWidget);
    expect(find.text('Estimated Size & Backup Time'), findsOneWidget);
    expect(find.text('180.00 MB'), findsOneWidget);
    expect(find.text('19s'), findsOneWidget);

    await tester.tap(find.byKey(const Key('toggle_compare_levels_btn')));
    await tester.pumpAndSettle();
    expect(find.text('0. Store'), findsOneWidget);

    await tester.tap(find.text('0. Store'));
    await tester.pumpAndSettle();
    expect(ctrl.wizardCompression, 0);
  });

  testWidgets(
      'Top app bar folder button configures default opening folder for Restore & Health Check',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.settings.defaultDestinationDirectory = r'C:\VaultA';
    ctrl.pickedFolderResult = r'D:\MyArchives';

    tester.view.physicalSize = const Size(1280, 720);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(
          body: TopAppBarWidget(controller: ctrl),
        ),
      ),
    );

    final folderBtn = find.byKey(const Key('topbar_default_open_folder_btn'));
    expect(folderBtn, findsOneWidget);
    expect(ctrl.archiveBrowseInitialDir, r'C:\VaultA');

    await tester.tap(folderBtn);
    await tester.pumpAndSettle();

    expect(ctrl.lastPickFolderInitialDir, r'C:\VaultA');
    expect(ctrl.lastSavedOpenDir, r'D:\MyArchives');
    expect(ctrl.archiveBrowseInitialDir, r'D:\MyArchives');
  });

  testWidgets(
      'Progress overlay hides into top strip below top bar and freezes metrics on Pause',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.showProgressModal = true;
    ctrl.isBackupModal = true;
    ctrl.taskProgress = const TaskProgressData(
      statusCode: 2,
      statusText: 'Backing up files...',
      isRunning: true,
      isBackupBusy: true,
      isPaused: false,
      processedFiles: 45,
      totalFiles: 70,
      transferredBytes: 640 * 1024 * 1024,
      totalBytes: 1000 * 1024 * 1024,
      percent: 0.642,
      speedMBs: 42.10,
      elapsedMs: 84300,
      remainingSec: 12,
      statusMessage: 'Compressing: archive.bin',
    );

    tester.view.physicalSize = const Size(1400, 900);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(
          body: ListenableBuilder(
            listenable: ctrl,
            builder: (_, _) => Stack(
              children: [
                Column(
                  children: [
                    TopAppBarWidget(controller: ctrl),
                    TaskProgressStrip(controller: ctrl),
                    const Expanded(child: SizedBox()),
                  ],
                ),
                TaskProgressOverlay(controller: ctrl),
              ],
            ),
          ),
        ),
      ),
    );

    // Modal visible with Hide This Window button; strip hidden initially
    final hideBtn = find.byKey(const Key('progress_hide_window_btn'));
    expect(hideBtn, findsOneWidget);
    expect(find.byKey(const Key('task_progress_strip')), findsNothing);

    // Click Hide This Window -> minimizes to strip directly below TopAppBarWidget
    await tester.tap(hideBtn);
    await tester.pumpAndSettle();

    expect(ctrl.showProgressModal, isFalse);
    expect(ctrl.isProgressHiddenToStrip, isTrue);
    expect(find.byKey(const Key('task_progress_strip')), findsOneWidget);
    expect(find.text('64.2%'), findsOneWidget);
    expect(find.text('01:24.3s'), findsOneWidget);
    expect(find.text('42.10 MB/s'), findsOneWidget);

    // Pause freezes strip state & updates label while keeping throughput/elapsed intact
    await tester.tap(find.byKey(const Key('strip_pause_btn')));
    await tester.pumpAndSettle();

    expect(ctrl.taskProgress.isPaused, isTrue);
    expect(find.text('BACKUP PAUSED'), findsOneWidget);
    expect(find.text('01:24.3s (Paused)'), findsOneWidget);
    expect(find.text('42.10 MB/s'), findsOneWidget);

    // Restore full window from strip
    await tester.tap(find.byKey(const Key('strip_show_window_btn')));
    await tester.pumpAndSettle();

    expect(ctrl.showProgressModal, isTrue);
    expect(find.byKey(const Key('task_progress_strip')), findsNothing);
    expect(find.byKey(const Key('progress_hide_window_btn')), findsOneWidget);
  });

  testWidgets(
      'ExtData drives TopAppBar title and SettingsView external support/download links',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.extData = const ExtDataConfig(
      appName: 'Preserve Data Studio',
      appDisplayTitle: 'Preserve Data Studio Custom V9.9',
      appVersion: 'v9.9.0 Custom',
      shortVersion: 'v9.9.0',
      websiteUrl: 'https://custom-site.example/home',
      downloadUrl: 'https://custom-site.example/download-installer',
      documentationUrl: 'https://custom-site.example/docs',
      githubUrl: 'https://github.com/custom/pds',
      supportEmail: 'desk@custom-site.example',
      copyright: 'Copyright Custom 2026',
    );
    ctrl.systemInfo = const SystemInfo(
      hwCores: 8,
      version: 'v9.9.0 Custom',
      shortVersion: 'v9.9.0',
      buildDate: '2026-12-05',
      userProfile: r'C:\Users\tester',
      isShellRegistered: true,
    );

    tester.view.physicalSize = const Size(1400, 960);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(
          body: Row(
            children: [
              SidebarWidget(controller: ctrl),
              Expanded(
                child: Column(
                  children: [
                    TopAppBarWidget(controller: ctrl),
                    Expanded(child: SettingsView(controller: ctrl)),
                  ],
                ),
              ),
            ],
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.text('Preserve Data Studio Custom V9.9'), findsOneWidget);
    expect(find.text('Preview Prompt'), findsOneWidget);
    // Support, Updates & Diagnostics was moved out of Settings into Sidebar > About popup
    expect(find.text('Support, Updates & Diagnostics'), findsNothing);
    // Filler design tokens & redundant banner removed from redesigned SettingsView
    expect(find.text('Typography & Visual Design Tokens'), findsNothing);
    expect(find.byKey(const Key('settings_archive_open_field')), findsOneWidget);
    expect(find.byKey(const Key('settings_verify_switch')), findsOneWidget);
    expect(find.byKey(const Key('settings_sound_switch')), findsOneWidget);
    // Toggling verify switch updates both settings and active Restore Studio state
    ctrl.updatePerformanceSettings(verifyHash: false);
    expect(ctrl.settings.verifyChecksumsAfterRestore, isFalse);
    expect(ctrl.restoreVerifyHash, isFalse);
    ctrl.updatePerformanceSettings(verifyHash: true);
    expect(ctrl.restoreVerifyHash, isTrue);
    // Clearing archive open folder resets it back to default
    ctrl.setDefaultArchiveOpenDirectory('C:\\CustomVault');
    expect(ctrl.settings.defaultArchiveOpenDirectory, 'C:\\CustomVault');
    await tester.tap(find.text('Clear'));
    await tester.pumpAndSettle();
    expect(ctrl.settings.defaultArchiveOpenDirectory, '');

    // Open Settings & Preferences popup on top app bar (Bug Report & About moved here)
    expect(find.byKey(const Key('sidebar_about_btn')), findsNothing);
    expect(find.byKey(const Key('sidebar_bug_report_btn')), findsNothing);
    await tester.tap(find.byTooltip('Settings & Preferences'));
    await tester.pumpAndSettle();
    expect(find.text('Theme Appearance:'), findsNothing);
    expect(find.text('Software Updates:'), findsNothing);
    expect(find.text('Language / Idioma:'), findsNothing);
    await tester.tap(find.byKey(const Key('topbar_about_btn')));
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('about_popup_dialog')), findsOneWidget);

    expect(find.text('desk@custom-site.example'), findsOneWidget);
    expect(find.text('https://custom-site.example/home'), findsOneWidget);
    expect(find.text('https://custom-site.example/download-installer'),
        findsOneWidget);
    expect(find.text('App Info, Help & Terms (Direct from GitHub)'),
        findsNothing);
    expect(find.text('PC Name'), findsOneWidget);
    expect(find.text('OS Version'), findsOneWidget);
    expect(find.text('Stable Release (Recommended)'), findsOneWidget);

    await tester.ensureVisible(find.text('Visit Website'));
    await tester.tap(find.text('Visit Website'));
    await tester.pumpAndSettle();
    expect(ctrl.openedTargets, contains('https://custom-site.example/home'));
    await tester.tap(find.byKey(const Key('about_close_btn')));
    await tester.pumpAndSettle();

    // Verify Bug Report popup opens from Settings & Preferences on top bar
    await tester.tap(find.byTooltip('Settings & Preferences'));
    await tester.pumpAndSettle();
    await tester.tap(find.byKey(const Key('topbar_bug_report_btn')));
    await tester.pumpAndSettle();
    expect(find.text('Report a Bug (GitHub Issues)'), findsOneWidget);
    expect(find.byKey(const Key('bug_report_title_field')), findsOneWidget);
    expect(find.byKey(const Key('bug_report_desc_field')), findsOneWidget);
    await tester.tap(find.text('Close'));
    await tester.pumpAndSettle();

    // Editing a Settings path and unmounting SettingsView must flush safely without dispose errors
    await tester.enterText(
      find.byKey(const Key('settings_archive_open_field')),
      r'C:\FlushedOnDispose',
    );
    await tester.pump();
    await tester.pumpWidget(const MaterialApp(home: SizedBox()));
    await tester.pumpAndSettle();
    expect(ctrl.settings.defaultArchiveOpenDirectory, r'C:\FlushedOnDispose');
  });

  testWidgets(
      'Sidebar Other Tools tab opens Common Tools grid with 13 tool dialogs (no View Logs)',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.connectedDrives = const [
      StorageDeviceInfo(
        rootPath: r'C:\',
        driveLetter: 'C:',
        volumeLabel: 'Windows',
        fileSystem: 'NTFS',
        categoryLabel: 'Windows System Disk',
        totalBytes: 500 * 1024 * 1024 * 1024,
        freeBytes: 200 * 1024 * 1024 * 1024,
        usedBytes: 300 * 1024 * 1024 * 1024,
        usedPercent: 0.6,
        isReady: true,
        isExternal: false,
        isSystemDrive: true,
      ),
    ];

    tester.view.physicalSize = const Size(1440, 960);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(
          body: ListenableBuilder(
            listenable: ctrl,
            builder: (_, _) => Row(
              children: [
                SidebarWidget(controller: ctrl),
                Expanded(
                  child: ctrl.activeTab == AppTab.otherTools
                      ? OtherToolsView(controller: ctrl)
                      : const SizedBox(),
                ),
              ],
            ),
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    await tester.tap(find.text('Other Tools').first);
    await tester.pumpAndSettle();
    expect(ctrl.activeTab, AppTab.otherTools);
    expect(find.byKey(const Key('other_tool_emergencyDisk')), findsOneWidget);

    const expectedTools = [
      'Emergency Disk',
      'Add Boot Menu',
      'Import/Export Tasks',
      'Mount/Unmount Image',
      'Merge Image',
      'Delete Image',
      'Check Image',
      'Storage Path Management',
      'Wipe Drive',
      'Rebuild MBR',
      'Repair VSS',
      'Repair WMI',
      'PXE Server',
    ];
    for (final name in expectedTools) {
      expect(find.text(name), findsOneWidget);
    }
    expect(find.text('View Logs'), findsNothing);

    const expectedDialogs = <(String, String)>[
      ('other_tool_emergencyDisk', 'Emergency Disk & Rescue Media Builder'),
      ('other_tool_addBootMenu', 'Windows Boot Menu Manager (BCD)'),
      ('other_tool_importExportTasks', 'Import / Export Backup Tasks'),
      ('other_tool_mountUnmountImage', 'Mount / Unmount Image'),
      ('other_tool_mergeImage', 'Merge Backup Images (.pdi)'),
      ('other_tool_deleteImage', 'Delete / Shred Backup Images'),
      ('other_tool_checkImage', 'Check Backup Image Integrity'),
      ('other_tool_storagePathManagement', 'Storage Path Management'),
      ('other_tool_wipeDrive', 'Drive Sanitizer & Secure Wipe'),
      ('other_tool_rebuildMbr', 'Disk Partition Inspector & Rebuild MBR'),
      ('other_tool_repairVss', 'Repair Volume Shadow Copy (VSS)'),
      ('other_tool_repairWmi',
          'Repair Windows Management Instrumentation (WMI)'),
      ('other_tool_pxeServer', 'PXE Network Boot Server (TFTP + ProxyDHCP)'),
    ];
    for (final (keyName, headingText) in expectedDialogs) {
      final tile = find.byKey(Key(keyName));
      await tester.ensureVisible(tile);
      await tester.tap(tile);
      await tester.pumpAndSettle();
      expect(
          find.descendant(
              of: find.byType(Dialog), matching: find.text(headingText)),
          findsOneWidget);
      await tester.tap(find.text('Close'));
      await tester.pumpAndSettle();
    }
  });

  testWidgets(
      'Other Tools edge guards: WMI UAC Required, Wipe non-system guard, and Import Tasks dynamic button',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.connectedDrives = const [
      StorageDeviceInfo(
        rootPath: r'C:\',
        driveLetter: 'C:',
        volumeLabel: 'Windows',
        fileSystem: 'NTFS',
        categoryLabel: 'Windows System Disk',
        totalBytes: 500 * 1024 * 1024 * 1024,
        freeBytes: 200 * 1024 * 1024 * 1024,
        usedBytes: 300 * 1024 * 1024 * 1024,
        usedPercent: 0.6,
        isReady: true,
        isExternal: false,
        isSystemDrive: true,
      ),
    ];
    ctrl.wmiStatus = const WmiDiagnosticData(
      isElevated: false,
      serviceRunning: true,
      repositoryConsistent: false,
      verifyAccessDenied: true,
      cimQueryOk: true,
      service: ServiceHealthData(
        serviceName: 'winmgmt',
        state: 'RUNNING',
        startType: 'AUTO_START',
        running: true,
      ),
      osCaption: 'Microsoft Windows 11',
      rawOutput: 'ERROR: Access denied (0x80041003)',
    );

    tester.view.physicalSize = const Size(1440, 960);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    // 1. WMI UAC Required state and Verify (UAC) trigger
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: RepairWmiDialog(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();
    expect(find.text('UAC Required'), findsOneWidget);
    expect(find.text('Verify (UAC)'), findsOneWidget);
    await tester.tap(find.text('Verify (UAC)'));
    await tester.pumpAndSettle();
    expect(ctrl.lastWmiAttemptElevation, isTrue);

    // 2. Wipe Drive Format Non-System Drive guard when only system drive C: exists
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: WipeDriveDialog(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();
    await tester.tap(find.text('Format Non-System Drive'));
    await tester.pumpAndSettle();
    expect(find.textContaining('No non-system/removable drive detected'),
        findsOneWidget);
    final fmtBtn = tester.widget<ElevatedButton>(
      find.ancestor(
          of: find.text('Format Drive'),
          matching: find.byWidgetPredicate((w) => w is ElevatedButton)),
    );
    expect(fmtBtn.onPressed, isNull);

    // 3. Import/Export Tasks dynamically enables Import button when typing path
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: ImportExportTasksDialog(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();
    final importBtnFinder = find.ancestor(
        of: find.text('Import Tasks Into Scheduler'),
        matching: find.byWidgetPredicate((w) => w is ElevatedButton));
    expect(tester.widget<ElevatedButton>(importBtnFinder).onPressed, isNull);
    final pathField = find.byWidgetPredicate((w) =>
        w is TextField &&
        w.decoration?.hintText == 'Choose exported tasks JSON file...');
    await tester.enterText(pathField, r'C:\temp\my_tasks.pdtasks.json');
    await tester.pump();
    expect(
        tester.widget<ElevatedButton>(importBtnFinder).onPressed, isNotNull);

    // 4. Delete Image warns even in Recycle Bin mode for chain parent archives
    ctrl.archiveCatalog = const [
      ArchiveCatalogItemData(
        archivePath: r'C:\Vault\Base_2026.pdi',
        fileName: 'Base_2026.pdi',
        formatLabel: 'PDSEAL01',
        fileSize: 4096,
        modifiedEpoch: 1796500000,
        modifiedIso: '2026-12-06T09:00:00Z',
        isEncrypted: false,
        isSealed: true,
        isChainParent: true,
        profileName: 'Daily Base',
      ),
    ];
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: DeleteImageDialog(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();
    expect(find.text('Base_2026.pdi'), findsOneWidget);
    await tester.tap(find.byIcon(Icons.delete_outline_rounded).first);
    await tester.pumpAndSettle();
    expect(find.text('Delete Chain Parent Archive?'), findsOneWidget);
    await tester.tap(find.text('Cancel'));
    await tester.pumpAndSettle();

    // 5. Add Boot Menu protects {bootmgr}, {current}, and {ramdiskoptions}
    ctrl.bootMenuStatus = const BootMenuStatusData(
      isElevated: false,
      querySucceeded: true,
      winreAvailable: true,
      winreLocation:
          r'\\?\GLOBALROOT\device\harddisk0\partition4\Recovery\WindowsRE',
      entries: [
        BootEntryData(
          identifier: '{bootmgr}',
          description: 'Windows Boot Manager',
          device: 'partition=C:',
          path: r'\EFI\Microsoft\Boot\bootmgfw.efi',
          isCurrent: false,
          isPreserveRecovery: false,
        ),
        BootEntryData(
          identifier: '{current}',
          description: 'Windows 11',
          device: 'partition=C:',
          path: r'\Windows\system32\winload.efi',
          isCurrent: true,
          isPreserveRecovery: false,
        ),
        BootEntryData(
          identifier: '{ramdiskoptions}',
          description: 'Ramdisk Options',
          device: '',
          path: '',
          isCurrent: false,
          isPreserveRecovery: false,
        ),
      ],
    );
    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: AddBootMenuDialog(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();
    expect(find.text('Protected'), findsNWidgets(3));
  });

  test('GitHubUpdater parses repo, compares semver, and picks Windows asset', () {
    expect(
      GitHubUpdater.extractOwnerRepo(
          'https://github.com/mohit0129/Preserve-Data-Studio'),
      'mohit0129/Preserve-Data-Studio',
    );
    expect(GitHubUpdater.compareVersions('v4.6.0', 'v4.5.0'), greaterThan(0));
    expect(GitHubUpdater.compareVersions('v4.5.0', 'v4.5.0'), 0);
    expect(GitHubUpdater.compareVersions('v4.4.9', 'v4.5.0'), lessThan(0));
    expect(GitHubUpdater.compareVersions('v1.3.0', 'v1.3.0-beta.1'),
        greaterThan(0));
    expect(GitHubUpdater.compareVersions('v1.3.0-beta.2', 'v1.3.0-beta.1'),
        greaterThan(0));
    expect(GitHubUpdater.compareVersions('v1.3.0-beta.1', 'v1.3.0-alpha.1'),
        greaterThan(0));

    final picked = GitHubUpdater.selectWindowsAsset([
      {
        'name': 'SHA256SUMS.txt',
        'browser_download_url': 'https://example.com/SHA256SUMS.txt',
      },
      {
        'name': 'PreserveDataStudio-v4.6.0-windows-x64.zip',
        'browser_download_url':
            'https://example.com/PreserveDataStudio-v4.6.0-windows-x64.zip',
      },
    ]);
    expect(picked?['name'], 'PreserveDataStudio-v4.6.0-windows-x64.zip');

    final prefersExe = GitHubUpdater.selectWindowsAsset([
      {
        'name': 'PreserveDataStudio-v4.6.0-windows-x64.zip',
        'browser_download_url':
            'https://example.com/PreserveDataStudio-v4.6.0-windows-x64.zip',
      },
      {
        'name': 'PreserveDataStudio-v4.6.0-Setup.exe',
        'browser_download_url':
            'https://example.com/PreserveDataStudio-v4.6.0-Setup.exe',
      },
    ]);
    expect(prefersExe?['name'], 'PreserveDataStudio-v4.6.0-Setup.exe');
  });

  testWidgets('Sidebar opens Help Guide and Terms of Use dialogs cleanly',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    tester.view.physicalSize = const Size(1440, 960);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(
          body: Row(
            children: [
              SidebarWidget(controller: ctrl),
              const Expanded(child: SizedBox()),
            ],
          ),
        ),
      ),
    );
    await tester.pumpAndSettle();

    await tester.tap(find.text('Help'));
    await tester.pumpAndSettle();
    expect(find.text('Help & User Guide'), findsOneWidget);
    expect(find.text('1. Create Your First Backup'), findsOneWidget);
    await tester.tap(find.text('Other Tools').last);
    await tester.pumpAndSettle();
    expect(find.text('Recovery & Boot Utilities'), findsOneWidget);
    await tester.tap(find.text('Close'));
    await tester.pumpAndSettle();

    await tester.tap(find.text('Terms'));
    await tester.pumpAndSettle();
    expect(find.text('Terms of Use & Software License'), findsOneWidget);
    expect(find.text('4. Automatic Updates from GitHub Releases'),
        findsOneWidget);
    await tester.tap(find.text('I Understand & Close'));
    await tester.pumpAndSettle();
  });

  testWidgets(
      'Backup Wizard switches between System, Disk/Partition, and File Backup',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.connectedDrives = const [
      StorageDeviceInfo(
        rootPath: r'C:\',
        driveLetter: 'C:',
        volumeLabel: 'Windows',
        fileSystem: 'NTFS',
        categoryLabel: 'Windows System Disk',
        totalBytes: 500 * 1024 * 1024 * 1024,
        freeBytes: 200 * 1024 * 1024 * 1024,
        usedBytes: 300 * 1024 * 1024 * 1024,
        usedPercent: 0.6,
        isReady: true,
        isExternal: false,
        isSystemDrive: true,
      ),
    ];
    ctrl.diskRoots = [
      DiskExplorerNode(
        name: '[C:] Windows [SYSTEM OS]',
        fullPath: r'C:\',
        isDrive: true,
        isDirectory: true,
        sizeBytes: 500 * 1024 * 1024 * 1024,
      ),
    ];

    tester.view.physicalSize = const Size(1440, 960);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: BackupWizardView(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.byKey(const Key('backup_mode_chooser_screen')), findsOneWidget);
    expect(find.text('System Backup'), findsOneWidget);
    expect(find.text('Disk/Partition Backup'), findsOneWidget);
    expect(find.text('File Backup'), findsOneWidget);
    expect(find.text('START BACKUP NOW'), findsNothing);
    expect(find.text('1. Select Disks, Folders & Files to Backup'), findsNothing);

    await tester.tap(find.byKey(const Key('backup_mode_system')));
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('backup_mode_chooser_screen')), findsNothing);
    expect(
      find.text('1. Currently Running Windows (Auto-Selected)'),
      findsOneWidget,
    );
    expect(ctrl.diskRoots.first.isSelected, isTrue);

    await tester.tap(find.byKey(const Key('backup_wizard_back_btn')));
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('backup_mode_chooser_screen')), findsOneWidget);

    await tester.tap(find.byKey(const Key('backup_mode_disk')));
    await tester.pumpAndSettle();
    expect(
      find.text('1. Select Disks or Partitions to Backup'),
      findsOneWidget,
    );

    await tester.tap(find.byKey(const Key('backup_wizard_back_btn')));
    await tester.pumpAndSettle();
    await tester.tap(find.byKey(const Key('backup_mode_file')));
    await tester.pumpAndSettle();
    expect(
      find.text('1. Select Disks, Folders & Files to Backup'),
      findsOneWidget,
    );
  });

  test('SystemImageManifestData parses PDSYS01 partitions cleanly', () {
    final m = SystemImageManifestData.fromJson({
      'success': true,
      'isSystemImage': true,
      'isEncrypted': true,
      'hasVssSnapshot': true,
      'backupMode': 'system',
      'osCaption': 'Microsoft Windows 11',
      'sourceDiskStyle': 'GPT',
      'blockCount': 42,
      'totalRawBytes': 44040192,
      'totalStoredBytes': 12345678,
      'partitions': [
        {
          'diskNumber': 0,
          'partitionNumber': 1,
          'role': 'EFI',
          'fileSystem': 'FAT32',
          'sizeBytes': 104857600,
          'isHidden': true,
        },
        {
          'diskNumber': 0,
          'partitionNumber': 3,
          'driveLetter': 'C:',
          'role': 'OS',
          'fileSystem': 'NTFS',
          'sizeBytes': 256000000000,
          'isBoot': true,
          'isSystem': true,
        },
      ],
    });
    expect(m.isSystemImage, isTrue);
    expect(m.hasVssSnapshot, isTrue);
    expect(m.partitions.length, 2);
    expect(m.partitions.first.role, 'EFI');
    expect(m.partitions.last.driveLetter, 'C:');
  });

  testWidgets(
      'Dashboard preserves KPI stats tiles when activity history is cleared',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.activityEvents = const [];
    ctrl.backupStats = const BackupStatsData(
      totalProtectedBytes: 5 * 1024 * 1024 * 1024,
      totalBackups: 7,
      lastBackupIso: '2026-12-23T10:00:00Z',
    );
    tester.view.physicalSize = const Size(1440, 960);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: DashboardView(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.text('5.00 GB'), findsOneWidget);
    expect(find.text('7 snapshots'), findsOneWidget);
    expect(find.text('2026-12-23'), findsOneWidget);
    expect(find.text('No Activity Recorded Yet'), findsOneWidget);
  });

  test('BackupProfileData preserves excludePatterns through JSON roundtrip', () {
    final p = BackupProfileData.fromJson({
      'id': 'PROF_EX1',
      'name': 'Dev Backup',
      'sourcePaths': [r'C:\src'],
      'destinationDirectory': r'D:\Vault',
      'excludePatterns': ['*.tmp', '.git', 'node_modules'],
      'scheduleEnabled': true,
      'scheduleIntervalMinutes': 30,
    });
    expect(p.excludePatterns, ['*.tmp', '.git', 'node_modules']);
    final back = BackupProfileData.fromJson(p.toJson());
    expect(back.excludePatterns, ['*.tmp', '.git', 'node_modules']);
    expect(back.scheduleIntervalMinutes, 30);
  });

  testWidgets(
      'RestoreStudio shows Target Partition dropdown for single-partition PDSYS01 restore',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.connectedDrives = const [
      StorageDeviceInfo(
        rootPath: r'C:\',
        driveLetter: 'C:',
        volumeLabel: 'Windows',
        fileSystem: 'NTFS',
        categoryLabel: 'Windows System Disk',
        totalBytes: 256 * 1024 * 1024 * 1024,
        freeBytes: 120 * 1024 * 1024 * 1024,
        usedBytes: 136 * 1024 * 1024 * 1024,
        usedPercent: 0.53,
        isReady: true,
        isExternal: false,
        isSystemDrive: true,
      ),
      StorageDeviceInfo(
        rootPath: r'D:\',
        driveLetter: 'D:',
        volumeLabel: 'Data',
        fileSystem: 'NTFS',
        categoryLabel: 'Internal Volume',
        totalBytes: 512 * 1024 * 1024 * 1024,
        freeBytes: 400 * 1024 * 1024 * 1024,
        usedBytes: 112 * 1024 * 1024 * 1024,
        usedPercent: 0.22,
        isReady: true,
        isExternal: false,
        isSystemDrive: false,
      ),
    ];
    ctrl.systemDisks = const [
      SystemDiskData(
        diskNumber: 0,
        friendlyName: 'NVMe SSD',
        partitionStyle: 'GPT',
        sizeBytes: 256 * 1024 * 1024 * 1024,
        sectorSize: 512,
        isBootDisk: true,
        isSystemDisk: true,
        partitions: [],
      ),
    ];
    ctrl.loadedSystemImageManifest = SystemImageManifestData.fromJson({
      'success': true,
      'isSystemImage': true,
      'backupMode': 'system',
      'osCaption': 'Windows 11',
      'sourceDiskStyle': 'GPT',
      'blockCount': 10,
      'totalRawBytes': 10485760,
      'totalStoredBytes': 4194304,
      'partitions': [
        {
          'diskNumber': 0,
          'partitionNumber': 3,
          'driveLetter': 'C:',
          'role': 'OS',
          'fileSystem': 'NTFS',
          'sizeBytes': 10485760,
          'isBoot': true,
          'isSystem': true,
        },
      ],
    });

    tester.view.physicalSize = const Size(1440, 960);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: RestoreStudioView(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.byKey(const Key('restore_target_partition_dropdown')),
        findsNothing);
    expect(find.text('RESTORE FULL SYSTEM IMAGE'), findsOneWidget);

    await tester.tap(find.textContaining('Part 3:'));
    await tester.pumpAndSettle();
    expect(find.byKey(const Key('restore_target_partition_dropdown')),
        findsOneWidget);
    expect(find.text('RESTORE SELECTED PARTITION'), findsOneWidget);
  });

  testWidgets('RebuildMbrDialog asks confirmation before repairing MBR',
      (WidgetTester tester) async {
    final ctrl = _TestAppController();
    ctrl.connectedDrives = const [
      StorageDeviceInfo(
        rootPath: r'C:\',
        driveLetter: 'C:',
        volumeLabel: 'Windows',
        fileSystem: 'NTFS',
        categoryLabel: 'Windows System Disk',
        totalBytes: 256 * 1024 * 1024 * 1024,
        freeBytes: 120 * 1024 * 1024 * 1024,
        usedBytes: 136 * 1024 * 1024 * 1024,
        usedPercent: 0.53,
        isReady: true,
        isExternal: false,
        isSystemDrive: true,
      ),
    ];

    tester.view.physicalSize = const Size(1440, 960);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: RebuildMbrDialog(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();

    final repairBtn = find.text('Rebuild MBR (UAC)');
    expect(repairBtn, findsOneWidget);
    await tester.ensureVisible(repairBtn);
    await tester.tap(repairBtn);
    await tester.pumpAndSettle();
    expect(find.text('Rebuild MBR / Repair Boot Sector?'), findsOneWidget);
    await tester.tap(find.text('No'));
    await tester.pumpAndSettle();
    expect(find.text('Rebuild MBR / Repair Boot Sector?'), findsNothing);
  });

  testWidgets(
      'HistoryView filters by status/operation type and formats readable timestamps',
      (WidgetTester tester) async {
    expect(formatReadableTimestamp('2026-12-23T10:15:00Z'), contains('Dec 23, 2026'));

    final ctrl = _TestAppController();
    ctrl.activityEvents = const [
      ActivityEventData(
        timestampIso: '2026-12-23T10:15:00Z',
        operationType: 'Backup (Full)',
        profileName: 'Daily Backup',
        archivePath: r'D:\a.pdi',
        totalFiles: 10,
        originalBytes: 2048,
        compressedBytes: 1024,
        durationMs: 120,
        isSuccess: true,
        details: 'OK',
      ),
      ActivityEventData(
        timestampIso: '2026-12-23T11:00:00Z',
        operationType: 'Restore',
        profileName: 'Restore Job',
        archivePath: r'D:\a.pdi',
        totalFiles: 5,
        originalBytes: 1024,
        compressedBytes: 512,
        durationMs: 80,
        isSuccess: false,
        details: 'Cancelled by user',
      ),
      ActivityEventData(
        timestampIso: '2026-12-23T12:00:00Z',
        operationType: 'System Backup',
        profileName: 'OS Image',
        archivePath: r'D:\sys.pdi',
        totalFiles: 3,
        originalBytes: 4096,
        compressedBytes: 2048,
        durationMs: 300,
        isSuccess: false,
        details: 'Disk full',
      ),
    ];

    tester.view.physicalSize = const Size(1440, 960);
    tester.view.devicePixelRatio = 1.0;
    addTearDown(tester.view.resetPhysicalSize);

    await tester.pumpWidget(
      MaterialApp(
        theme: ctrl.palette.toMaterialTheme(),
        home: Scaffold(body: HistoryView(controller: ctrl)),
      ),
    );
    await tester.pumpAndSettle();

    expect(find.text('Showing 3 of 3'), findsOneWidget);
    expect(find.text('CANCELLED'), findsOneWidget);

    await tester.tap(find.byKey(const Key('history_status_filter')));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Cancelled').last);
    await tester.pumpAndSettle();
    expect(find.text('Showing 1 of 3'), findsOneWidget);
    expect(find.text('Restore Job'), findsOneWidget);
    expect(find.text('OS Image'), findsNothing);

    await tester.tap(find.text('Reset Filters'));
    await tester.pumpAndSettle();
    expect(find.text('Showing 3 of 3'), findsOneWidget);

    await tester.tap(find.byKey(const Key('history_op_filter')));
    await tester.pumpAndSettle();
    await tester.tap(find.text('Backup').last);
    await tester.pumpAndSettle();
    expect(find.text('Showing 2 of 3'), findsOneWidget);
    expect(find.text('Restore Job'), findsNothing);
  });
}
