import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import '../../l10n/localization.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';
import '../modals/help_legal_modals.dart';
import '../modals/settings_modals.dart';

class SettingsView extends StatefulWidget {
  final AppController controller;
  const SettingsView({super.key, required this.controller});

  @override
  State<SettingsView> createState() => _SettingsViewState();
}

class _SettingsViewState extends State<SettingsView> {
  int _selectedSection = 0;
  late final TextEditingController _destCtrl;

  @override
  void initState() {
    super.initState();
    _destCtrl = TextEditingController(
        text: widget.controller.settings.defaultDestinationDirectory);
  }

  @override
  void didUpdateWidget(covariant SettingsView oldWidget) {
    super.didUpdateWidget(oldWidget);
    final dir = widget.controller.settings.defaultDestinationDirectory;
    if (_destCtrl.text != dir) _destCtrl.text = dir;
  }

  @override
  void dispose() {
    _destCtrl.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final ctrl = widget.controller;
    final pal = ctrl.palette;
    final l10n = Localization.instance;

    return Padding(
      padding: const EdgeInsets.fromLTRB(28, 22, 28, 22),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          PageHeader(
            title: l10n.tr('SETTINGS_TITLE'),
            subtitle: l10n.tr('SETTINGS_SUBTITLE'),
            accentColor: pal.accent,
            pal: pal,
            trailing: Row(
              mainAxisSize: MainAxisSize.min,
              children: [
                StatusDotBadge(
                  text: l10n.tr('SETTINGS_AUTO_SAVED'),
                  bgColor: pal.successSoft,
                  dotColor: pal.success,
                  textColor: pal.success,
                ),
                const SizedBox(width: 10),
                ElevatedButton.icon(
                  style: primaryBtnStyle(pal),
                  onPressed: () {
                    ctrl.applyRecommendedSettings();
                    _destCtrl.text =
                        ctrl.settings.defaultDestinationDirectory;
                  },
                  icon: const Icon(Icons.auto_awesome_rounded, size: 16),
                  label: Text(l10n.tr('SETTINGS_APPLY_REC')),
                ),
              ],
            ),
          ),

          // Recommended Defaults Banner (1-click easy setup)
          Container(
            margin: const EdgeInsets.only(bottom: 14),
            padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 12),
            decoration: BoxDecoration(
              color: pal.accentSoft,
              borderRadius: BorderRadius.circular(11),
              border: Border.all(color: pal.accent.withValues(alpha: 0.35)),
            ),
            child: Row(
              children: [
                Icon(Icons.auto_awesome_rounded, size: 18, color: pal.accent),
                const SizedBox(width: 10),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                        l10n.tr('SETTINGS_REC_TITLE'),
                        style: TextStyle(
                          color: pal.textPrimary,
                          fontSize: 13,
                          fontWeight: FontWeight.w700,
                        ),
                      ),
                      const SizedBox(height: 2),
                      Text(
                        l10n.tr('SETTINGS_REC_SUB'),
                        style:
                            TextStyle(color: pal.textSecondary, fontSize: 11.8),
                      ),
                    ],
                  ),
                ),
              ],
            ),
          ),

          // Modern Segmented Pill Navigation Bar
          Container(
            padding: const EdgeInsets.all(4),
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(11),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: SingleChildScrollView(
              scrollDirection: Axis.horizontal,
              child: Row(
                mainAxisSize: MainAxisSize.min,
                children: [
                  _SegmentPill(
                    index: 0,
                    selected: _selectedSection == 0,
                    icon: Icons.folder_rounded,
                    label: l10n.tr('SETTINGS_SEG_STORAGE'),
                    pal: pal,
                    onTap: () => setState(() => _selectedSection = 0),
                  ),
                  const SizedBox(width: 4),
                  _SegmentPill(
                    index: 1,
                    selected: _selectedSection == 1,
                    icon: Icons.palette_rounded,
                    label: l10n.tr('SETTINGS_SEG_APPEARANCE'),
                    pal: pal,
                    onTap: () => setState(() => _selectedSection = 1),
                  ),
                  const SizedBox(width: 4),
                  _SegmentPill(
                    index: 2,
                    selected: _selectedSection == 2,
                    icon: Icons.tune_rounded,
                    label: l10n.tr('SETTINGS_SEG_LANG_PERF'),
                    pal: pal,
                    onTap: () => setState(() => _selectedSection = 2),
                  ),
                  const SizedBox(width: 4),
                  _SegmentPill(
                    index: 3,
                    selected: _selectedSection == 3,
                    icon: Icons.support_agent_rounded,
                    label: l10n.tr('SETTINGS_SEG_SUPPORT'),
                    pal: pal,
                    onTap: () => setState(() => _selectedSection = 3),
                  ),
                ],
              ),
            ),
          ),
          const SizedBox(height: 18),

          Expanded(
            child: SingleChildScrollView(
              padding: const EdgeInsets.only(bottom: 24),
              child: Align(
                alignment: Alignment.topLeft,
                child: ConstrainedBox(
                  constraints: const BoxConstraints(maxWidth: 1060),
                  child: AnimatedSwitcher(
                    duration: const Duration(milliseconds: 160),
                    child: KeyedSubtree(
                      key: ValueKey(_selectedSection),
                      child: _buildActiveSection(context, ctrl, pal, l10n),
                    ),
                  ),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }

  Widget _buildActiveSection(BuildContext context, AppController ctrl,
      AppPalette pal, Localization l10n) {
    switch (_selectedSection) {
      case 0:
        return _buildStorageSection(ctrl, pal, l10n);
      case 1:
        return _buildAppearanceSection(ctrl, pal, l10n);
      case 2:
        return _buildLanguagePerfSection(ctrl, pal, l10n);
      case 3:
      default:
        return _buildSupportSection(context, ctrl, pal, l10n);
    }
  }

  // ---------------------------------------------------------------------------
  // 1. Storage & Shell Integration
  // ---------------------------------------------------------------------------
  Widget _buildStorageSection(
      AppController ctrl, AppPalette pal, Localization l10n) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        _SettingsCard(
          pal: pal,
          icon: Icons.storage_rounded,
          iconColor: pal.accent,
          title: l10n.tr('SETTINGS_GENERAL'),
          subtitle: 'Manage where backups and .pdi image vaults are saved.',
          trailing: StatusDotBadge(
            text: 'config/settings.json',
            bgColor: pal.accentSoft,
            dotColor: pal.accent,
            textColor: pal.accent,
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(
                '${l10n.tr('SETTINGS_DEFAULT_DEST')}  (Default: C:\\PreserveData_Backups)',
                style: TextStyle(
                    color: pal.textSecondary,
                    fontSize: 12.5,
                    fontWeight: FontWeight.w500),
              ),
              const SizedBox(height: 8),
              Row(
                children: [
                  Expanded(
                    child: TextField(
                      controller: _destCtrl,
                      style: TextStyle(
                        color: pal.textPrimary,
                        fontFamily: 'Consolas',
                        fontSize: 13,
                      ),
                      onChanged: (v) => ctrl.setDefaultDestination(v),
                      decoration: InputDecoration(
                        prefixIcon: Icon(Icons.folder_outlined,
                            size: 18, color: pal.textSecondary),
                      ),
                    ),
                  ),
                  const SizedBox(width: 8),
                  SizedBox(
                    height: 38,
                    child: OutlinedButton.icon(
                      style: secondaryBtnStyle(pal),
                      onPressed: () {
                        final chosen = ctrl.pickFolder(
                            'Select Default Storage Vault Directory');
                        if (chosen.isNotEmpty) {
                          _destCtrl.text = chosen;
                          ctrl.setDefaultDestination(chosen, toast: true);
                        }
                      },
                      icon: const Icon(Icons.drive_folder_upload_rounded,
                          size: 16),
                      label: Text(l10n.tr('WIZ_BROWSE')),
                    ),
                  ),
                  const SizedBox(width: 8),
                  SizedBox(
                    height: 38,
                    child: OutlinedButton(
                      style: secondaryBtnStyle(pal),
                      onPressed: () {
                        const defPath = r'C:\PreserveData_Backups';
                        _destCtrl.text = defPath;
                        ctrl.setDefaultDestination(defPath, toast: true);
                      },
                      child: Text(l10n.tr('BTN_DEFAULT')),
                    ),
                  ),
                  const SizedBox(width: 8),
                  SizedBox(
                    height: 38,
                    child: ElevatedButton.icon(
                      style: primaryBtnStyle(pal),
                      onPressed: () =>
                          ctrl.openPathOrUrl(_destCtrl.text, createDir: true),
                      icon: const Icon(Icons.open_in_new_rounded, size: 16),
                      label: Text(l10n.tr('SETTINGS_OPEN_FOLDER')),
                    ),
                  ),
                ],
              ),
            ],
          ),
        ),
        const SizedBox(height: 16),
        _SettingsCard(
          pal: pal,
          icon: Icons.verified_user_rounded,
          iconColor: pal.brandTeal,
          title: l10n.tr('SETTINGS_SHELL_INTEGRATION'),
          subtitle:
              'Associate Preserve Data Image (.pdi) files directly with Windows Explorer.',
          trailing: PillBadge(
            text: ctrl.systemInfo.isShellRegistered
                ? 'REGISTERED'
                : 'NOT REGISTERED',
            bgColor: ctrl.systemInfo.isShellRegistered
                ? pal.successSoft
                : pal.warningSoft,
            textColor: ctrl.systemInfo.isShellRegistered
                ? pal.success
                : pal.warning,
          ),
          child: Column(
            children: [
              _SettingsRow(
                pal: pal,
                icon: Icons.insert_drive_file_rounded,
                iconColor: pal.brandTeal,
                title: l10n.tr('SETTINGS_SHELL_STATUS'),
                subtitle:
                    "File type: 'Preserve Data Backup file' (.pdi) — double-clicking opens Restore Studio via PreserveDataGuard.",
                trailing: SizedBox(
                  height: 36,
                  child: ElevatedButton.icon(
                    style: primaryBtnStyle(pal),
                    onPressed: ctrl.registerShellAssociation,
                    icon: const Icon(Icons.app_registration_rounded, size: 16),
                    label: Text(l10n.tr('SETTINGS_SHELL_BTN')),
                  ),
                ),
                isLast: false,
              ),
              _SettingsRow(
                pal: pal,
                icon: Icons.shield_rounded,
                iconColor: pal.accent,
                title: 'Exclusive Archive Sealing & Not-Installed Prompt',
                subtitle:
                    '.pdi files are cryptographically sealed (PDSEAL01) exclusively for ${ctrl.extData.appName}. If opened when uninstalled, PreserveDataGuard shows the ExtData download prompt.',
                trailing: SizedBox(
                  height: 36,
                  child: OutlinedButton.icon(
                    style: secondaryBtnStyle(pal),
                    onPressed: ctrl.previewNotInstalledDialog,
                    icon: const Icon(Icons.open_in_new_rounded, size: 16),
                    label: const Text('Preview Prompt'),
                  ),
                ),
                isLast: true,
              ),
            ],
          ),
        ),
      ],
    );
  }

  // ---------------------------------------------------------------------------
  // 2. Appearance & Themes
  // ---------------------------------------------------------------------------
  Widget _buildAppearanceSection(
      AppController ctrl, AppPalette pal, Localization l10n) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        _SettingsCard(
          pal: pal,
          icon: Icons.palette_rounded,
          iconColor: pal.accent,
          title: l10n.tr('SETTINGS_APPEARANCE'),
          subtitle:
              'All themes are calibrated for high dynamic contrast, clarity, and comfort.',
          child: Row(
            children: [
              Expanded(
                child: _ThemePreviewCard(
                  themeId: 0,
                  title: l10n.tr('SETTINGS_THEME_DARK'),
                  tagline: 'Deep navy-slate with sapphire accents',
                  previewPal: AppPalette.dark,
                  currentPal: pal,
                  isSelected: ctrl.settings.themeId == 0,
                  onTap: () => ctrl.setTheme(0),
                ),
              ),
              const SizedBox(width: 14),
              Expanded(
                child: _ThemePreviewCard(
                  themeId: 1,
                  title: l10n.tr('SETTINGS_THEME_LIGHT'),
                  tagline: 'Crisp studio white with cobalt highlights',
                  previewPal: AppPalette.light,
                  currentPal: pal,
                  isSelected: ctrl.settings.themeId == 1,
                  onTap: () => ctrl.setTheme(1),
                ),
              ),
              const SizedBox(width: 14),
              Expanded(
                child: _ThemePreviewCard(
                  themeId: 2,
                  title: l10n.tr('SETTINGS_THEME_CYBER'),
                  tagline: 'Abyssal indigo with electric cyan neon',
                  previewPal: AppPalette.cyber,
                  currentPal: pal,
                  isSelected: ctrl.settings.themeId == 2,
                  onTap: () => ctrl.setTheme(2),
                ),
              ),
            ],
          ),
        ),
        const SizedBox(height: 16),
        _SettingsCard(
          pal: pal,
          icon: Icons.auto_awesome_rounded,
          iconColor: pal.brandTeal,
          title: 'Typography & Visual Design Tokens',
          subtitle: 'Native Windows rendering pipeline and visual token specs.',
          child: Row(
            children: [
              Expanded(
                child: _TokenTile(
                  icon: Icons.font_download_rounded,
                  label: 'Font Family',
                  value: 'Segoe UI + Consolas',
                  pal: pal,
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: _TokenTile(
                  icon: Icons.format_size_rounded,
                  label: 'Type Scale',
                  value: '13.5 / 15 / 20 px',
                  pal: pal,
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: _TokenTile(
                  icon: Icons.widgets_rounded,
                  label: 'Icon System',
                  value: 'Material Rounded Vectors',
                  pal: pal,
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: _TokenTile(
                  icon: Icons.memory_rounded,
                  label: 'Graphics Engine',
                  value: 'Flutter GPU + DirectX',
                  pal: pal,
                ),
              ),
            ],
          ),
        ),
      ],
    );
  }

  // ---------------------------------------------------------------------------
  // 3. Language & Performance
  // ---------------------------------------------------------------------------
  Widget _buildLanguagePerfSection(
      AppController ctrl, AppPalette pal, Localization l10n) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        _SettingsCard(
          pal: pal,
          icon: Icons.public_rounded,
          iconColor: pal.accent,
          title: l10n.tr('SETTINGS_LANGUAGE'),
          subtitle: 'Changes take effect immediately across all screens.',
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              _SettingsRow(
                pal: pal,
                icon: Icons.translate_rounded,
                iconColor: pal.accent,
                title: 'Active Interface Language',
                subtitle:
                    'Select your preferred display language across navigation and actions.',
                trailing: SizedBox(
                  width: 240,
                  child: DropdownButtonFormField<String>(
                    initialValue: ctrl.settings.languageCode,
                    dropdownColor: pal.popupBg,
                    style: TextStyle(color: pal.textPrimary, fontSize: 13.5),
                    items: Localization.supportedLanguages
                        .map((l) => DropdownMenuItem(
                              value: l.code,
                              child: Text('${l.displayName} (${l.code})'),
                            ))
                        .toList(),
                    onChanged: (val) {
                      if (val != null) {
                        final lang = Localization.supportedLanguages
                            .firstWhere((e) => e.code == val);
                        ctrl.setLanguage(val, displayName: lang.displayName);
                      }
                    },
                  ),
                ),
              ),
              const SizedBox(height: 12),
              Wrap(
                spacing: 8,
                runSpacing: 8,
                children: Localization.supportedLanguages.map((lang) {
                  final active = ctrl.settings.languageCode == lang.code;
                  return InkWell(
                    borderRadius: BorderRadius.circular(20),
                    onTap: () => ctrl.setLanguage(lang.code,
                        displayName: lang.displayName),
                    child: AnimatedContainer(
                      duration: const Duration(milliseconds: 140),
                      padding: const EdgeInsets.symmetric(
                          horizontal: 14, vertical: 7),
                      decoration: BoxDecoration(
                        color: active ? pal.accentBtn : pal.cardElevated,
                        borderRadius: BorderRadius.circular(20),
                        border: Border.all(
                          color: active ? pal.accentBtn : pal.borderSubtle,
                        ),
                      ),
                      child: Text(
                        lang.displayName,
                        style: TextStyle(
                          color: active ? Colors.white : pal.textPrimary,
                          fontSize: 12.5,
                          fontWeight:
                              active ? FontWeight.w600 : FontWeight.w500,
                        ),
                      ),
                    ),
                  );
                }).toList(),
              ),
            ],
          ),
        ),
        const SizedBox(height: 16),
        _SettingsCard(
          pal: pal,
          icon: Icons.bolt_rounded,
          iconColor: pal.brandTeal,
          title: l10n.tr('SETTINGS_PERFORMANCE'),
          subtitle:
              'Configure native C++20 thread execution, verification, and alerts.',
          child: Column(
            children: [
              _SettingsRow(
                pal: pal,
                icon: Icons.memory_rounded,
                iconColor: pal.brandTeal,
                title: 'Multi-Thread Hardware Concurrency',
                subtitle:
                    'Parallel CPU worker threads for single-pass SHA-256 hashing, FastCDC, and block compression.',
                trailing: SizedBox(
                  width: 220,
                  child: DropdownButtonFormField<int>(
                    key: ValueKey('threads_${ctrl.settings.threadPoolCores}'),
                    initialValue: const [0, 2, 4, 8, 12, 16]
                            .contains(ctrl.settings.threadPoolCores)
                        ? ctrl.settings.threadPoolCores
                        : 0,
                    dropdownColor: pal.popupBg,
                    isExpanded: true,
                    style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
                    items: [
                      DropdownMenuItem(
                          value: 0,
                          child: Text(
                              'Auto (${ctrl.systemInfo.hwCores} Threads) [Recommended, Default]')),
                      const DropdownMenuItem(
                          value: 2, child: Text('2 Worker Threads (Quiet)')),
                      const DropdownMenuItem(
                          value: 4, child: Text('4 Worker Threads')),
                      const DropdownMenuItem(
                          value: 8, child: Text('8 Worker Threads')),
                      const DropdownMenuItem(
                          value: 12, child: Text('12 Worker Threads')),
                      const DropdownMenuItem(
                          value: 16, child: Text('16 Worker Threads')),
                    ],
                    onChanged: (v) {
                      if (v != null) {
                        ctrl.updatePerformanceSettings(threadPoolCores: v);
                      }
                    },
                  ),
                ),
              ),
              _SettingsRow(
                pal: pal,
                icon: Icons.compress_rounded,
                iconColor: pal.accent,
                title: 'Default Backup Compression Level',
                subtitle:
                    'Select the default speed-vs-size profile used for new backups.',
                trailing: SizedBox(
                  width: 245,
                  child: DropdownButtonFormField<int>(
                    key: ValueKey('comp_${ctrl.settings.defaultCompressionLevel}'),
                    initialValue: ctrl.settings.defaultCompressionLevel.clamp(0, 4),
                    dropdownColor: pal.popupBg,
                    isExpanded: true,
                    style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
                    items: const [
                      DropdownMenuItem(
                          value: 0, child: Text('Store (Fastest + Dedup)')),
                      DropdownMenuItem(
                          value: 1, child: Text('Fast (XPRESS Huffman)')),
                      DropdownMenuItem(
                          value: 2,
                          child: Text(
                              'Standard (DEFLATE) [Recommended, Default]')),
                      DropdownMenuItem(
                          value: 3, child: Text('Maximum (Fast LZMA-V5)')),
                      DropdownMenuItem(
                          value: 4, child: Text('Ultra Max (Deep LZMA-V5)')),
                    ],
                    onChanged: (v) {
                      if (v != null) {
                        ctrl.updatePerformanceSettings(
                            defaultCompressionLevel: v);
                      }
                    },
                  ),
                ),
              ),
              _SettingsRow(
                pal: pal,
                icon: Icons.verified_rounded,
                iconColor: pal.success,
                title:
                    'Verify SHA-256 Checksums after restore (Recommended, Default)',
                subtitle:
                    'Compares every restored file byte-for-byte against its catalog manifest hash.',
                trailing: Switch(
                  value: ctrl.settings.verifyChecksumsAfterRestore,
                  activeThumbColor: Colors.white,
                  activeTrackColor: pal.accentBtn,
                  onChanged: (v) =>
                      ctrl.updatePerformanceSettings(verifyHash: v),
                ),
              ),
              _SettingsRow(
                pal: pal,
                icon: Icons.notifications_active_rounded,
                iconColor: pal.warning,
                title: 'Enable Sound and Notification alerts (Default)',
                subtitle:
                    'Play completion cues and toast banners when backups or restores finish.',
                trailing: Switch(
                  value: ctrl.settings.enableSoundNotifications,
                  activeThumbColor: Colors.white,
                  activeTrackColor: pal.accentBtn,
                  onChanged: (v) => ctrl.updatePerformanceSettings(sound: v),
                ),
                isLast: true,
              ),
            ],
          ),
        ),
        const SizedBox(height: 16),
        _SettingsCard(
          pal: pal,
          icon: Icons.rocket_launch_rounded,
          iconColor: pal.accent,
          title: l10n.tr('SETTINGS_DAEMON_TITLE'),
          subtitle: ctrl.daemonStatus.running
              ? 'PID ${ctrl.daemonStatus.pid}  •  RAM ${formatBytes(ctrl.daemonStatus.workingSetBytes)}  •  Uptime ${(ctrl.daemonStatus.uptimeMs / 1000).floor()}s  •  Warm cache ready'
              : 'Keeps only the lightweight native C++ engine (~3–6 MB) running so the app opens instantaneously.',
          trailing: PillBadge(
            text: ctrl.daemonStatus.running ? 'RUNNING' : 'STOPPED',
            bgColor: ctrl.daemonStatus.running
                ? pal.successSoft
                : pal.cardElevated,
            textColor: ctrl.daemonStatus.running
                ? pal.success
                : pal.textSecondary,
          ),
          child: Column(
            children: [
              _SettingsRow(
                pal: pal,
                icon: Icons.bolt_rounded,
                iconColor: pal.accent,
                title: l10n.tr('SETTINGS_DAEMON_RUN'),
                subtitle:
                    'When you close the UI, only PreserveDataEngine.exe stays alive so schedules keep running and the next launch hydrates instantly.',
                trailing: Switch(
                  value: ctrl.settings.runEngineInBackground,
                  activeThumbColor: Colors.white,
                  activeTrackColor: pal.accentBtn,
                  onChanged: (v) => ctrl.updatePerformanceSettings(
                    runEngineInBackground: v,
                  ),
                ),
              ),
              _SettingsRow(
                pal: pal,
                icon: Icons.power_settings_new_rounded,
                iconColor: pal.brandTeal,
                title: l10n.tr('SETTINGS_DAEMON_AUTOSTART'),
                subtitle:
                    'Registers PreserveDataEngine.exe under your user Run key (HKCU) with no UAC prompt on boot.',
                trailing: Switch(
                  value: ctrl.daemonStatus.autostartEnabled,
                  activeThumbColor: Colors.white,
                  activeTrackColor: pal.accentBtn,
                  onChanged: ctrl.setDaemonAutostart,
                ),
                isLast: true,
              ),
              const SizedBox(height: 10),
              Wrap(
                spacing: 8,
                runSpacing: 8,
                children: [
                  if (!ctrl.daemonStatus.running)
                    ElevatedButton.icon(
                      style: primaryBtnStyle(pal),
                      onPressed: ctrl.startBackgroundEngine,
                      icon: const Icon(Icons.play_arrow_rounded, size: 16),
                      label: Text(l10n.tr('SETTINGS_DAEMON_START')),
                    )
                  else
                    OutlinedButton.icon(
                      style: secondaryBtnStyle(pal),
                      onPressed: ctrl.stopBackgroundEngine,
                      icon: const Icon(Icons.stop_rounded, size: 16),
                      label: Text(l10n.tr('SETTINGS_DAEMON_STOP')),
                    ),
                  OutlinedButton.icon(
                    style: secondaryBtnStyle(pal),
                    onPressed: ctrl.refreshDaemonStatus,
                    icon: const Icon(Icons.refresh_rounded, size: 16),
                    label: Text(l10n.tr('SETTINGS_DAEMON_REFRESH')),
                  ),
                ],
              ),
            ],
          ),
        ),
      ],
    );
  }

  // ---------------------------------------------------------------------------
  // 4. Support, Updates & Diagnostics
  // ---------------------------------------------------------------------------
  Widget _buildSupportSection(BuildContext context, AppController ctrl,
      AppPalette pal, Localization l10n) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        IntrinsicHeight(
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Expanded(
                child: _SettingsCard(
                  pal: pal,
                  icon: Icons.sync_rounded,
                  iconColor: pal.accent,
                  title: 'Software Updates',
                  subtitle:
                      'Checks & downloads automatically from GitHub Releases; installs on restart.',
                  trailing: PillBadge(
                    text: ctrl.systemInfo.shortVersion,
                    bgColor: pal.accentSoft,
                    textColor: pal.accent,
                  ),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                        'Installed: ${ctrl.systemInfo.version}  •  Build ${ctrl.systemInfo.buildDate}-x64',
                        style:
                            TextStyle(color: pal.textSecondary, fontSize: 12.5),
                      ),
                      const SizedBox(height: 12),
                      DropdownButtonFormField<int>(
                        initialValue: ctrl.settings.updateChannel.clamp(0, 2),
                        isExpanded: true,
                        dropdownColor: pal.popupBg,
                        style:
                            TextStyle(color: pal.textPrimary, fontSize: 13),
                        items: const [
                          DropdownMenuItem(
                              value: 0,
                              child: Text(
                                'Stable Channel (Recommended, Default)',
                                overflow: TextOverflow.ellipsis,
                              )),
                          DropdownMenuItem(
                              value: 1,
                              child: Text(
                                'Fast Ring Beta Channel',
                                overflow: TextOverflow.ellipsis,
                              )),
                          DropdownMenuItem(
                              value: 2,
                              child: Text(
                                'Long-Term Support (LTS)',
                                overflow: TextOverflow.ellipsis,
                              )),
                        ],
                        onChanged: (v) {
                          if (v != null) {
                            ctrl.updateUpdateSettings(channel: v);
                          }
                        },
                      ),
                      const SizedBox(height: 12),
                      Row(
                        children: [
                          Expanded(
                            child: Text(
                              'Auto-check updates on startup (Recommended, Default)',
                              style: TextStyle(
                                  color: pal.textPrimary, fontSize: 13),
                            ),
                          ),
                          Switch(
                            value: ctrl.settings.autoCheckUpdatesOnStartup,
                            activeThumbColor: Colors.white,
                            activeTrackColor: pal.accentBtn,
                            onChanged: (v) =>
                                ctrl.updateUpdateSettings(autoCheck: v),
                          ),
                        ],
                      ),
                      const SizedBox(height: 10),
                      if (ctrl.isDownloadingUpdate) ...[
                        LinearProgressIndicator(
                          value: ctrl.updateDownloadProgress > 0
                              ? ctrl.updateDownloadProgress
                              : null,
                          color: pal.accent,
                          backgroundColor: pal.windowBg,
                        ),
                        const SizedBox(height: 6),
                        Text(
                          'Downloading update... ${(ctrl.updateDownloadProgress * 100).toStringAsFixed(0)}%',
                          style: TextStyle(color: pal.accent, fontSize: 12),
                        ),
                        const SizedBox(height: 10),
                      ] else if (ctrl.updateStatusMessage.isNotEmpty) ...[
                        Text(
                          ctrl.updateStatusMessage,
                          style: TextStyle(
                            color: ctrl.pendingUpdate != null
                                ? pal.success
                                : pal.textMuted,
                            fontSize: 12,
                          ),
                        ),
                        const SizedBox(height: 8),
                      ],
                      if (ctrl.pendingUpdate != null) ...[
                        SizedBox(
                          width: double.infinity,
                          height: 36,
                          child: ElevatedButton.icon(
                            style: successBtnStyle(pal),
                            onPressed: ctrl.restartAndInstallUpdate,
                            icon: const Icon(Icons.restart_alt_rounded,
                                size: 17),
                            label: Text(
                                'Restart & Install ${ctrl.pendingUpdate!.version}'),
                          ),
                        ),
                        const SizedBox(height: 8),
                      ],
                      SizedBox(
                        width: double.infinity,
                        height: 36,
                        child: ElevatedButton.icon(
                          style: primaryBtnStyle(pal),
                          onPressed: ctrl.isCheckingUpdate
                              ? null
                              : () => ctrl.triggerCheckForUpdates(
                                  showModal: true, autoDownload: true),
                          icon: const Icon(Icons.sync_rounded, size: 17),
                          label: Text(ctrl.isCheckingUpdate
                              ? 'Checking GitHub...'
                              : 'Check GitHub Now'),
                        ),
                      ),
                    ],
                  ),
                ),
              ),
              const SizedBox(width: 16),
              Expanded(
                child: _SettingsCard(
                  pal: pal,
                  icon: Icons.support_agent_rounded,
                  iconColor: pal.brandTeal,
                  title: l10n.tr('SETTINGS_CONTACT'),
                  subtitle:
                      'Reach support, visit documentation, or export diagnostics.',
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      _ContactTile(
                        icon: Icons.email_outlined,
                        label: 'Support Email',
                        value: ctrl.extData.supportEmail,
                        pal: pal,
                        onCopy: () {
                          Clipboard.setData(
                              ClipboardData(text: ctrl.extData.supportEmail));
                          ctrl.showToast(
                              'Copied ${ctrl.extData.supportEmail} to clipboard');
                        },
                      ),
                      const SizedBox(height: 8),
                      _ContactTile(
                        icon: Icons.language_rounded,
                        label: 'Official Website',
                        value: ctrl.extData.websiteUrl,
                        pal: pal,
                        onCopy: () =>
                            ctrl.openPathOrUrl(ctrl.extData.websiteUrl),
                        copyIcon: Icons.open_in_new_rounded,
                        copyTooltip: 'Open website',
                      ),
                      const SizedBox(height: 8),
                      _ContactTile(
                        icon: Icons.download_rounded,
                        label: 'Download / Install Link',
                        value: ctrl.extData.downloadUrl,
                        pal: pal,
                        onCopy: () =>
                            ctrl.openPathOrUrl(ctrl.extData.downloadUrl),
                        copyIcon: Icons.open_in_new_rounded,
                        copyTooltip: 'Open download link',
                      ),
                      if (ctrl.extData.supportPhone.isNotEmpty) ...[
                        const SizedBox(height: 8),
                        _ContactTile(
                          icon: Icons.phone_outlined,
                          label: 'Support Phone',
                          value: ctrl.extData.supportPhone,
                          pal: pal,
                          onCopy: () {
                            Clipboard.setData(
                                ClipboardData(text: ctrl.extData.supportPhone));
                            ctrl.showToast(
                                'Copied ${ctrl.extData.supportPhone} to clipboard');
                          },
                        ),
                      ],
                      const SizedBox(height: 14),
                      Row(
                        children: [
                          Expanded(
                            child: SizedBox(
                              height: 36,
                              child: ElevatedButton.icon(
                                style: primaryBtnStyle(pal),
                                onPressed: () =>
                                    ctrl.openPathOrUrl(ctrl.extData.websiteUrl),
                                icon: const Icon(Icons.public_rounded,
                                    size: 16),
                                label: const Text('Visit Website'),
                              ),
                            ),
                          ),
                          const SizedBox(width: 10),
                          Expanded(
                            child: SizedBox(
                              height: 36,
                              child: OutlinedButton.icon(
                                style: secondaryBtnStyle(pal),
                                onPressed: () =>
                                    showFeedbackDialog(context, ctrl),
                                icon: const Icon(Icons.feedback_rounded,
                                    size: 16),
                                label: const Text('Feedback'),
                              ),
                            ),
                          ),
                        ],
                      ),
                    ],
                  ),
                ),
              ),
            ],
          ),
        ),
        const SizedBox(height: 16),
        _SettingsCard(
          pal: pal,
          icon: Icons.cloud_sync_rounded,
          iconColor: pal.accent,
          title: 'App Info, Help & Terms (Direct from GitHub)',
          subtitle: ctrl.appInfoLastSync.isNotEmpty
              ? '${ctrl.appInfoStatusNote}  •  Synced ${ctrl.appInfoLastSync}'
              : 'Fetched directly from github.com/mohit0129/Preserve-Data-Studio (no local app_info files needed).',
          trailing: PillBadge(
            text: ctrl.isSyncingAppInfo
                ? 'SYNCING'
                : (ctrl.appInfoIsLive
                    ? 'LIVE'
                    : (ctrl.appInfoIsRepoPrivate
                        ? 'PRIVATE / 404'
                        : (ctrl.appInfoIsOffline ? 'OFFLINE' : 'GITHUB'))),
            bgColor: ctrl.appInfoIsLive
                ? pal.successSoft
                : (ctrl.appInfoIsRepoPrivate
                    ? pal.warningSoft
                    : (ctrl.appInfoIsOffline ? pal.dangerSoft : pal.accentSoft)),
            textColor: ctrl.appInfoIsLive
                ? pal.success
                : (ctrl.appInfoIsRepoPrivate
                    ? pal.warning
                    : (ctrl.appInfoIsOffline ? pal.danger : pal.accent)),
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(
                children: [
                  Expanded(
                    child: _ContactTile(
                      icon: Icons.menu_book_rounded,
                      label: 'Documentation URL',
                      value: ctrl.extData.documentationUrl,
                      pal: pal,
                      onCopy: () =>
                          ctrl.openPathOrUrl(ctrl.extData.documentationUrl),
                      copyIcon: Icons.open_in_new_rounded,
                      copyTooltip: 'Open documentation',
                    ),
                  ),
                  const SizedBox(width: 12),
                  Expanded(
                    child: _ContactTile(
                      icon: Icons.code_rounded,
                      label: 'Release Notes / Repository',
                      value: ctrl.extData.githubUrl,
                      pal: pal,
                      onCopy: () => ctrl.openPathOrUrl(ctrl.extData.githubUrl),
                      copyIcon: Icons.open_in_new_rounded,
                      copyTooltip: 'Open repository',
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 12),
              Wrap(
                spacing: 10,
                runSpacing: 8,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  OutlinedButton.icon(
                    style: secondaryBtnStyle(pal),
                    onPressed: ctrl.openExtDataFile,
                    icon: const Icon(Icons.open_in_new_rounded, size: 16),
                    label: const Text('View on GitHub'),
                  ),
                  ElevatedButton.icon(
                    style: primaryBtnStyle(pal),
                    onPressed: ctrl.isSyncingAppInfo ? null : ctrl.reloadExtData,
                    icon: const Icon(Icons.refresh_rounded, size: 16),
                    label: Text(ctrl.isSyncingAppInfo
                        ? 'Syncing...'
                        : 'Sync from GitHub'),
                  ),
                  OutlinedButton.icon(
                    style: secondaryBtnStyle(pal),
                    onPressed: () => showHelpDialog(context, ctrl),
                    icon: const Icon(Icons.help_outline_rounded, size: 16),
                    label: const Text('Help Guide'),
                  ),
                  OutlinedButton.icon(
                    style: secondaryBtnStyle(pal),
                    onPressed: () => showTermsOfUseDialog(context, ctrl),
                    icon: const Icon(Icons.gavel_rounded, size: 16),
                    label: const Text('Terms of Use'),
                  ),
                  Text(
                    ctrl.extData.copyright,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(color: pal.textMuted, fontSize: 12),
                  ),
                ],
              ),
            ],
          ),
        ),
        const SizedBox(height: 16),
        _SettingsCard(
          pal: pal,
          icon: Icons.monitor_heart_rounded,
          iconColor: pal.success,
          title: 'System Diagnostics',
          subtitle: '${ctrl.extData.appName} ${ctrl.extData.appVersion}',
          trailing: StatusDotBadge(
            text: 'All Engine Components Healthy',
            bgColor: pal.successSoft,
            dotColor: pal.success,
            textColor: pal.success,
          ),
          child: Row(
            children: [
              Expanded(
                child: Column(
                  children: [
                    _DiagRow(
                      label: 'Graphics Backend',
                      value: 'Flutter Windows GPU + DirectX',
                      pal: pal,
                    ),
                    _DiagRow(
                      label: 'CPU Concurrency',
                      value: '${ctrl.systemInfo.hwCores} Hardware Threads Active',
                      pal: pal,
                    ),
                    _DiagRow(
                      label: 'Shell Integration',
                      value: ctrl.systemInfo.isShellRegistered
                          ? 'Registered (.pdi)'
                          : 'Not Registered',
                      pal: pal,
                      isLast: true,
                    ),
                  ],
                ),
              ),
              const SizedBox(width: 24),
              Expanded(
                child: Column(
                  children: [
                    _DiagRow(
                      label: 'Compression Engine',
                      value: 'PDSIMG05 Multi-Core (FastCDC + XPRESS / DEFLATE / LZMA-V5)',
                      pal: pal,
                    ),
                    _DiagRow(
                      label: 'Cryptography Suite',
                      value: 'Streaming AES-256-CBC + HMAC-SHA256 + PBKDF2',
                      pal: pal,
                    ),
                    _DiagRow(
                      label: 'Native Engine Bridge',
                      value: 'preserve_engine.dll (C++20 FFI)',
                      pal: pal,
                      isLast: true,
                    ),
                  ],
                ),
              ),
            ],
          ),
        ),
      ],
    );
  }
}

// =============================================================================
// Settings Visual Building Blocks
// =============================================================================

class _SegmentPill extends StatelessWidget {
  final int index;
  final bool selected;
  final IconData icon;
  final String label;
  final AppPalette pal;
  final VoidCallback onTap;

  const _SegmentPill({
    required this.index,
    required this.selected,
    required this.icon,
    required this.label,
    required this.pal,
    required this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    return Material(
      color: Colors.transparent,
      child: InkWell(
        borderRadius: BorderRadius.circular(8),
        onTap: onTap,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 150),
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 8),
          decoration: BoxDecoration(
            color: selected ? pal.accentBtn : Colors.transparent,
            borderRadius: BorderRadius.circular(8),
          ),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Icon(
                icon,
                size: 16,
                color: selected ? Colors.white : pal.textSecondary,
              ),
              const SizedBox(width: 8),
              Text(
                label,
                style: TextStyle(
                  color: selected ? Colors.white : pal.textSecondary,
                  fontSize: 13,
                  fontWeight: selected ? FontWeight.w600 : FontWeight.w500,
                ),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _SettingsCard extends StatelessWidget {
  final AppPalette pal;
  final IconData icon;
  final Color iconColor;
  final String title;
  final String subtitle;
  final Widget? trailing;
  final Widget child;

  const _SettingsCard({
    required this.pal,
    required this.icon,
    required this.iconColor,
    required this.title,
    required this.subtitle,
    required this.child,
    this.trailing,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(20),
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            crossAxisAlignment: CrossAxisAlignment.center,
            children: [
              Container(
                width: 34,
                height: 34,
                decoration: BoxDecoration(
                  color: iconColor.withValues(alpha: 0.14),
                  borderRadius: BorderRadius.circular(9),
                  border:
                      Border.all(color: iconColor.withValues(alpha: 0.30)),
                ),
                child: Icon(icon, size: 18, color: iconColor),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      title,
                      style: TextStyle(
                        color: pal.textPrimary,
                        fontSize: 15,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                    const SizedBox(height: 2),
                    Text(
                      subtitle,
                      style: TextStyle(color: pal.textSecondary, fontSize: 12.5),
                    ),
                  ],
                ),
              ),
              if (trailing != null) ...[
                const SizedBox(width: 12),
                trailing!,
              ],
            ],
          ),
          const SizedBox(height: 16),
          Divider(height: 1, color: pal.borderSubtle),
          const SizedBox(height: 16),
          child,
        ],
      ),
    );
  }
}

class _SettingsRow extends StatelessWidget {
  final AppPalette pal;
  final IconData icon;
  final Color iconColor;
  final String title;
  final String subtitle;
  final Widget trailing;
  final bool isLast;

  const _SettingsRow({
    required this.pal,
    required this.icon,
    required this.iconColor,
    required this.title,
    required this.subtitle,
    required this.trailing,
    this.isLast = false,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: EdgeInsets.only(bottom: isLast ? 0 : 14, top: 4),
      margin: EdgeInsets.only(bottom: isLast ? 0 : 12),
      decoration: isLast
          ? null
          : BoxDecoration(
              border: Border(bottom: BorderSide(color: pal.borderSubtle)),
            ),
      child: Row(
        children: [
          Container(
            width: 32,
            height: 32,
            decoration: BoxDecoration(
              color: iconColor.withValues(alpha: 0.12),
              borderRadius: BorderRadius.circular(8),
            ),
            child: Icon(icon, size: 17, color: iconColor),
          ),
          const SizedBox(width: 12),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  title,
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontSize: 13.5,
                    fontWeight: FontWeight.w600,
                  ),
                ),
                const SizedBox(height: 2),
                Text(
                  subtitle,
                  style: TextStyle(color: pal.textSecondary, fontSize: 12.5),
                ),
              ],
            ),
          ),
          const SizedBox(width: 16),
          trailing,
        ],
      ),
    );
  }
}

class _ThemePreviewCard extends StatefulWidget {
  final int themeId;
  final String title;
  final String tagline;
  final AppPalette previewPal;
  final AppPalette currentPal;
  final bool isSelected;
  final VoidCallback onTap;

  const _ThemePreviewCard({
    required this.themeId,
    required this.title,
    required this.tagline,
    required this.previewPal,
    required this.currentPal,
    required this.isSelected,
    required this.onTap,
  });

  @override
  State<_ThemePreviewCard> createState() => _ThemePreviewCardState();
}

class _ThemePreviewCardState extends State<_ThemePreviewCard> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final cur = widget.currentPal;
    final prev = widget.previewPal;
    final selected = widget.isSelected;

    return MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: InkWell(
        borderRadius: BorderRadius.circular(12),
        onTap: widget.onTap,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 160),
          padding: const EdgeInsets.all(14),
          decoration: BoxDecoration(
            color: selected
                ? cur.accentSoft
                : (_hovered ? cur.cardElevated : cur.windowBg),
            borderRadius: BorderRadius.circular(12),
            border: Border.all(
              color: selected
                  ? cur.accent
                  : (_hovered ? cur.borderDefault : cur.borderSubtle),
              width: selected ? 1.8 : 1.0,
            ),
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              // Miniature live UI mockup in that theme's exact palette
              Container(
                height: 92,
                decoration: BoxDecoration(
                  color: prev.contentBg,
                  borderRadius: BorderRadius.circular(8),
                  border: Border.all(color: prev.borderSubtle),
                ),
                clipBehavior: Clip.antiAlias,
                child: Column(
                  children: [
                    Container(
                      height: 16,
                      color: prev.topBarBg,
                      padding: const EdgeInsets.symmetric(horizontal: 8),
                      child: Row(
                        children: [
                          Container(
                            width: 7,
                            height: 7,
                            decoration: BoxDecoration(
                              color: prev.brandTeal,
                              shape: BoxShape.circle,
                            ),
                          ),
                          const SizedBox(width: 5),
                          Container(
                            width: 38,
                            height: 4,
                            decoration: BoxDecoration(
                              color: prev.textSecondary.withValues(alpha: 0.45),
                              borderRadius: BorderRadius.circular(2),
                            ),
                          ),
                          const Spacer(),
                          Container(
                            width: 14,
                            height: 6,
                            decoration: BoxDecoration(
                              color: prev.successSoft,
                              borderRadius: BorderRadius.circular(3),
                            ),
                          ),
                        ],
                      ),
                    ),
                    Expanded(
                      child: Row(
                        children: [
                          Container(
                            width: 44,
                            color: prev.sidebarBg,
                            padding: const EdgeInsets.all(6),
                            child: Column(
                              children: [
                                Container(
                                  height: 10,
                                  decoration: BoxDecoration(
                                    color: prev.navActiveBg,
                                    borderRadius: BorderRadius.circular(3),
                                  ),
                                ),
                                const SizedBox(height: 5),
                                Container(
                                  height: 6,
                                  decoration: BoxDecoration(
                                    color:
                                        prev.textMuted.withValues(alpha: 0.30),
                                    borderRadius: BorderRadius.circular(2),
                                  ),
                                ),
                                const SizedBox(height: 4),
                                Container(
                                  height: 6,
                                  decoration: BoxDecoration(
                                    color:
                                        prev.textMuted.withValues(alpha: 0.30),
                                    borderRadius: BorderRadius.circular(2),
                                  ),
                                ),
                              ],
                            ),
                          ),
                          Expanded(
                            child: Padding(
                              padding: const EdgeInsets.all(8),
                              child: Column(
                                crossAxisAlignment: CrossAxisAlignment.start,
                                children: [
                                  Row(
                                    children: [
                                      Expanded(
                                        child: Container(
                                          height: 22,
                                          decoration: BoxDecoration(
                                            color: prev.cardBg,
                                            borderRadius:
                                                BorderRadius.circular(4),
                                            border: Border.all(
                                                color: prev.borderSubtle),
                                          ),
                                          alignment: Alignment.topCenter,
                                          child: Container(
                                            height: 2.5,
                                            color: prev.accent,
                                          ),
                                        ),
                                      ),
                                      const SizedBox(width: 6),
                                      Expanded(
                                        child: Container(
                                          height: 22,
                                          decoration: BoxDecoration(
                                            color: prev.cardBg,
                                            borderRadius:
                                                BorderRadius.circular(4),
                                            border: Border.all(
                                                color: prev.borderSubtle),
                                          ),
                                          alignment: Alignment.topCenter,
                                          child: Container(
                                            height: 2.5,
                                            color: prev.brandTeal,
                                          ),
                                        ),
                                      ),
                                    ],
                                  ),
                                  const SizedBox(height: 7),
                                  Container(
                                    height: 26,
                                    decoration: BoxDecoration(
                                      color: prev.cardBg,
                                      borderRadius: BorderRadius.circular(4),
                                      border:
                                          Border.all(color: prev.borderSubtle),
                                    ),
                                    padding: const EdgeInsets.symmetric(
                                        horizontal: 7, vertical: 6),
                                    child: Row(
                                      children: [
                                        Container(
                                          width: 34,
                                          height: 6,
                                          decoration: BoxDecoration(
                                            color: prev.accentBtn,
                                            borderRadius:
                                                BorderRadius.circular(3),
                                          ),
                                        ),
                                        const SizedBox(width: 8),
                                        Expanded(
                                          child: Container(
                                            height: 4,
                                            decoration: BoxDecoration(
                                              color: prev.textMuted
                                                  .withValues(alpha: 0.35),
                                              borderRadius:
                                                  BorderRadius.circular(2),
                                            ),
                                          ),
                                        ),
                                      ],
                                    ),
                                  ),
                                ],
                              ),
                            ),
                          ),
                        ],
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(height: 12),
              Row(
                children: [
                  Expanded(
                    child: Text(
                      widget.title,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        color: cur.textPrimary,
                        fontSize: 13.5,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                  ),
                  const SizedBox(width: 6),
                  Icon(
                    selected
                        ? Icons.check_circle_rounded
                        : Icons.radio_button_unchecked_rounded,
                    size: 18,
                    color: selected ? cur.accent : cur.textMuted,
                  ),
                ],
              ),
              const SizedBox(height: 3),
              Text(
                widget.tagline,
                style: TextStyle(color: cur.textSecondary, fontSize: 12),
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class _TokenTile extends StatelessWidget {
  final IconData icon;
  final String label;
  final String value;
  final AppPalette pal;

  const _TokenTile({
    required this.icon,
    required this.label,
    required this.value,
    required this.pal,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: pal.windowBg,
        borderRadius: BorderRadius.circular(10),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Icon(icon, size: 18, color: pal.brandTeal),
          const SizedBox(height: 8),
          Text(label, style: TextStyle(color: pal.textSecondary, fontSize: 11.5)),
          const SizedBox(height: 3),
          Text(
            value,
            style: TextStyle(
              color: pal.textPrimary,
              fontSize: 13,
              fontWeight: FontWeight.w600,
            ),
          ),
        ],
      ),
    );
  }
}

class _ContactTile extends StatelessWidget {
  final IconData icon;
  final String label;
  final String value;
  final AppPalette pal;
  final VoidCallback onCopy;
  final IconData copyIcon;
  final String copyTooltip;

  const _ContactTile({
    required this.icon,
    required this.label,
    required this.value,
    required this.pal,
    required this.onCopy,
    this.copyIcon = Icons.copy_rounded,
    this.copyTooltip = 'Copy',
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 10),
      decoration: BoxDecoration(
        color: pal.windowBg,
        borderRadius: BorderRadius.circular(9),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: Row(
        children: [
          Icon(icon, size: 17, color: pal.accent),
          const SizedBox(width: 10),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(label,
                    style: TextStyle(color: pal.textMuted, fontSize: 11)),
                Text(
                  value,
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontSize: 13,
                    fontWeight: FontWeight.w500,
                  ),
                ),
              ],
            ),
          ),
          Tooltip(
            message: copyTooltip,
            child: InkWell(
              borderRadius: BorderRadius.circular(6),
              onTap: onCopy,
              child: Padding(
                padding: const EdgeInsets.all(6),
                child: Icon(copyIcon, size: 15, color: pal.textSecondary),
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _DiagRow extends StatelessWidget {
  final String label;
  final String value;
  final AppPalette pal;
  final bool isLast;

  const _DiagRow({
    required this.label,
    required this.value,
    required this.pal,
    this.isLast = false,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(vertical: 9),
      decoration: isLast
          ? null
          : BoxDecoration(
              border: Border(bottom: BorderSide(color: pal.borderSubtle)),
            ),
      child: Row(
        children: [
          SizedBox(
            width: 150,
            child: Text(
              label,
              style: TextStyle(color: pal.textSecondary, fontSize: 12.5),
            ),
          ),
          Expanded(
            child: Text(
              value,
              style: TextStyle(
                color: pal.textPrimary,
                fontSize: 13,
                fontWeight: FontWeight.w600,
              ),
            ),
          ),
        ],
      ),
    );
  }
}
