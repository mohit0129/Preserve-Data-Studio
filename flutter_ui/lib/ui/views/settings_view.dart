import 'package:flutter/material.dart';
import '../../l10n/localization.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

class SettingsView extends StatefulWidget {
  final AppController controller;
  const SettingsView({super.key, required this.controller});

  @override
  State<SettingsView> createState() => _SettingsViewState();
}

class _SettingsViewState extends State<SettingsView> {
  late final TextEditingController _destCtrl;
  late final TextEditingController _archiveOpenCtrl;
  bool _destDirty = false;
  bool _archiveDirty = false;

  @override
  void initState() {
    super.initState();
    _destCtrl = TextEditingController(
      text: widget.controller.settings.defaultDestinationDirectory,
    );
    _archiveOpenCtrl = TextEditingController(
      text: widget.controller.settings.defaultArchiveOpenDirectory,
    );
  }

  @override
  void didUpdateWidget(covariant SettingsView oldWidget) {
    super.didUpdateWidget(oldWidget);
    final dest = widget.controller.settings.defaultDestinationDirectory;
    if (!_destDirty && _destCtrl.text != dest) {
      _destCtrl.text = dest;
    }
    final openDir = widget.controller.settings.defaultArchiveOpenDirectory;
    if (!_archiveDirty && _archiveOpenCtrl.text != openDir) {
      _archiveOpenCtrl.text = openDir;
    }
  }

  @override
  void dispose() {
    if (_destDirty) {
      final v = _destCtrl.text.trim();
      if (v.isNotEmpty) {
        widget.controller.setDefaultDestination(v, notify: false);
      }
    }
    if (_archiveDirty) {
      widget.controller.setDefaultArchiveOpenDirectory(
        _archiveOpenCtrl.text.trim(),
        allowEmpty: true,
        notify: false,
      );
    }
    _destCtrl.dispose();
    _archiveOpenCtrl.dispose();
    super.dispose();
  }

  void _commitDest({bool toast = true}) {
    final v = _destCtrl.text.trim();
    if (v.isEmpty) {
      _destCtrl.text = widget.controller.settings.defaultDestinationDirectory;
      _destDirty = false;
      setState(() {});
      return;
    }
    _destDirty = false;
    widget.controller.setDefaultDestination(v, toast: toast);
    setState(() {});
  }

  void _commitArchiveOpen() {
    _archiveDirty = false;
    widget.controller.setDefaultArchiveOpenDirectory(
      _archiveOpenCtrl.text.trim(),
      allowEmpty: true,
    );
    setState(() {});
  }

  @override
  Widget build(BuildContext context) {
    final ctrl = widget.controller;
    final pal = ctrl.palette;
    final l10n = Localization.instance;

    return Padding(
      padding: const EdgeInsets.fromLTRB(26, 20, 26, 20),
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
                  text: (_destDirty || _archiveDirty)
                      ? 'Unsaved'
                      : l10n.tr('SETTINGS_AUTO_SAVED'),
                  bgColor: (_destDirty || _archiveDirty)
                      ? pal.warningSoft
                      : pal.successSoft,
                  dotColor: (_destDirty || _archiveDirty)
                      ? pal.warning
                      : pal.success,
                  textColor: (_destDirty || _archiveDirty)
                      ? pal.warning
                      : pal.success,
                ),
                const SizedBox(width: 10),
                ElevatedButton.icon(
                  key: const Key('settings_apply_recommended_btn'),
                  style: primaryBtnStyle(pal),
                  onPressed: () {
                    ctrl.applyRecommendedSettings();
                    _destDirty = false;
                    _archiveDirty = false;
                    _destCtrl.text = ctrl.settings.defaultDestinationDirectory;
                    _archiveOpenCtrl.text =
                        ctrl.settings.defaultArchiveOpenDirectory;
                    setState(() {});
                  },
                  icon: const Icon(Icons.auto_awesome_rounded, size: 15),
                  label: Text(l10n.tr('SETTINGS_APPLY_REC')),
                ),
              ],
            ),
          ),
          Expanded(
            child: SingleChildScrollView(
              padding: const EdgeInsets.only(bottom: 18),
              child: Align(
                alignment: Alignment.topLeft,
                child: ConstrainedBox(
                  constraints: const BoxConstraints(maxWidth: 1000),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: [
                      _buildStorageCard(ctrl, pal, l10n),
                      const SizedBox(height: 14),
                      _buildAppearanceLanguageCard(ctrl, pal, l10n),
                      const SizedBox(height: 14),
                      _buildDefaultsCard(ctrl, pal, l10n),
                      const SizedBox(height: 14),
                      _buildEngineCard(ctrl, pal, l10n),
                    ],
                  ),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }

  // ---------------------------------------------------------------------------
  // 1. Storage & .pdi File Association
  // ---------------------------------------------------------------------------
  Widget _buildStorageCard(
      AppController ctrl, AppPalette pal, Localization l10n) {
    return _SettingsCard(
      pal: pal,
      icon: Icons.folder_rounded,
      iconColor: pal.accent,
      title: 'Storage & File Association',
      subtitle: 'Default folders and Windows .pdi shell integration.',
      trailing: PillBadge(
        text: ctrl.systemInfo.isShellRegistered
            ? 'REGISTERED'
            : 'NOT REGISTERED',
        bgColor: ctrl.systemInfo.isShellRegistered
            ? pal.successSoft
            : pal.warningSoft,
        textColor:
            ctrl.systemInfo.isShellRegistered ? pal.success : pal.warning,
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          _FieldLabel(text: l10n.tr('SETTINGS_DEFAULT_DEST'), pal: pal),
          const SizedBox(height: 6),
          Row(
            children: [
              Expanded(
                child: TextField(
                  key: const Key('settings_dest_field'),
                  controller: _destCtrl,
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontFamily: 'Consolas',
                    fontSize: 12.5,
                  ),
                  onChanged: (_) => setState(() => _destDirty = true),
                  onSubmitted: (_) => _commitDest(),
                  decoration: InputDecoration(
                    isDense: true,
                    prefixIcon: Icon(Icons.folder_outlined,
                        size: 17, color: pal.textSecondary),
                  ),
                ),
              ),
              const SizedBox(width: 8),
              if (_destDirty) ...[
                _ActionBtn(
                  label: 'Save',
                  icon: Icons.check_rounded,
                  primary: true,
                  pal: pal,
                  onPressed: () => _commitDest(),
                ),
                const SizedBox(width: 6),
              ],
              _ActionBtn(
                label: l10n.tr('WIZ_BROWSE'),
                icon: Icons.drive_folder_upload_rounded,
                pal: pal,
                onPressed: () {
                  final chosen =
                      ctrl.pickFolder('Select Default Backup Folder');
                  if (chosen.isNotEmpty) {
                    _destCtrl.text = chosen;
                    _commitDest();
                  }
                },
              ),
              const SizedBox(width: 6),
              _ActionBtn(
                label: l10n.tr('BTN_DEFAULT'),
                pal: pal,
                onPressed: () {
                  _destCtrl.text = r'C:\PreserveData_Backups';
                  _commitDest();
                },
              ),
              const SizedBox(width: 6),
              _IconActionBtn(
                tooltip: l10n.tr('SETTINGS_OPEN_FOLDER'),
                icon: Icons.open_in_new_rounded,
                pal: pal,
                onPressed: () =>
                    ctrl.openPathOrUrl(_destCtrl.text, createDir: true),
              ),
            ],
          ),
          const SizedBox(height: 14),
          _FieldLabel(
            text: 'Default Folder to Open Archives (Restore & Health Check)',
            pal: pal,
          ),
          const SizedBox(height: 6),
          Row(
            children: [
              Expanded(
                child: TextField(
                  key: const Key('settings_archive_open_field'),
                  controller: _archiveOpenCtrl,
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontFamily: 'Consolas',
                    fontSize: 12.5,
                  ),
                  onChanged: (_) => setState(() => _archiveDirty = true),
                  onSubmitted: (_) => _commitArchiveOpen(),
                  decoration: InputDecoration(
                    isDense: true,
                    hintText: 'Same as default backup folder',
                    prefixIcon: Icon(Icons.folder_open_rounded,
                        size: 17, color: pal.textSecondary),
                  ),
                ),
              ),
              const SizedBox(width: 8),
              if (_archiveDirty) ...[
                _ActionBtn(
                  label: 'Save',
                  icon: Icons.check_rounded,
                  primary: true,
                  pal: pal,
                  onPressed: _commitArchiveOpen,
                ),
                const SizedBox(width: 6),
              ],
              _ActionBtn(
                label: l10n.tr('WIZ_BROWSE'),
                icon: Icons.drive_folder_upload_rounded,
                pal: pal,
                onPressed: () {
                  final chosen = ctrl.pickFolder(
                    'Select Default Folder to Open Backups',
                    initialDir: ctrl.archiveBrowseInitialDir,
                  );
                  if (chosen.isNotEmpty) {
                    _archiveOpenCtrl.text = chosen;
                    _commitArchiveOpen();
                  }
                },
              ),
              const SizedBox(width: 6),
              _ActionBtn(
                label: 'Clear',
                pal: pal,
                onPressed: () {
                  _archiveOpenCtrl.clear();
                  _commitArchiveOpen();
                },
              ),
            ],
          ),
          const SizedBox(height: 14),
          Divider(height: 1, color: pal.borderSubtle),
          const SizedBox(height: 12),
          Row(
            children: [
              Container(
                width: 32,
                height: 32,
                decoration: BoxDecoration(
                  color: pal.brandTeal.withValues(alpha: 0.12),
                  borderRadius: BorderRadius.circular(8),
                ),
                child: Icon(Icons.insert_drive_file_rounded,
                    size: 16, color: pal.brandTeal),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      '.pdi File Association',
                      style: TextStyle(
                        color: pal.textPrimary,
                        fontSize: 13.2,
                        fontWeight: FontWeight.w600,
                      ),
                    ),
                    Text(
                      'Open .pdi backup files directly in Restore Studio from Explorer.',
                      style:
                          TextStyle(color: pal.textSecondary, fontSize: 12),
                    ),
                  ],
                ),
              ),
              const SizedBox(width: 10),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: ctrl.previewNotInstalledDialog,
                icon: const Icon(Icons.open_in_new_rounded, size: 15),
                label: const Text('Preview Prompt'),
              ),
              const SizedBox(width: 8),
              ElevatedButton.icon(
                style: primaryBtnStyle(pal),
                onPressed: ctrl.registerShellAssociation,
                icon: const Icon(Icons.app_registration_rounded, size: 15),
                label: const Text('Re-Register .pdi'),
              ),
            ],
          ),
        ],
      ),
    );
  }

  // ---------------------------------------------------------------------------
  // 2. Appearance & Language
  // ---------------------------------------------------------------------------
  Widget _buildAppearanceLanguageCard(
      AppController ctrl, AppPalette pal, Localization l10n) {
    return _SettingsCard(
      pal: pal,
      icon: Icons.palette_rounded,
      iconColor: pal.brandTeal,
      title: 'Appearance & Language',
      subtitle: 'Changes apply immediately across the entire app.',
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                child: _ThemePreviewCard(
                  title: l10n.tr('SETTINGS_THEME_DARK'),
                  previewPal: AppPalette.dark,
                  currentPal: pal,
                  isSelected: ctrl.settings.themeId == 0,
                  onTap: () => ctrl.setTheme(0),
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: _ThemePreviewCard(
                  title: l10n.tr('SETTINGS_THEME_LIGHT'),
                  previewPal: AppPalette.light,
                  currentPal: pal,
                  isSelected: ctrl.settings.themeId == 1,
                  onTap: () => ctrl.setTheme(1),
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: _ThemePreviewCard(
                  title: l10n.tr('SETTINGS_THEME_CYBER'),
                  previewPal: AppPalette.cyber,
                  currentPal: pal,
                  isSelected: ctrl.settings.themeId == 2,
                  onTap: () => ctrl.setTheme(2),
                ),
              ),
            ],
          ),
          const SizedBox(height: 14),
          Divider(height: 1, color: pal.borderSubtle),
          const SizedBox(height: 12),
          Row(
            crossAxisAlignment: CrossAxisAlignment.center,
            children: [
              Icon(Icons.translate_rounded, size: 17, color: pal.accent),
              const SizedBox(width: 8),
              Text(
                'Language:',
                style: TextStyle(
                  color: pal.textPrimary,
                  fontSize: 13,
                  fontWeight: FontWeight.w600,
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: Wrap(
                  spacing: 7,
                  runSpacing: 7,
                  children: Localization.supportedLanguages.map((lang) {
                    final active = ctrl.settings.languageCode == lang.code;
                    return InkWell(
                      borderRadius: BorderRadius.circular(18),
                      onTap: () => ctrl.setLanguage(
                        lang.code,
                        displayName: lang.displayName,
                      ),
                      child: AnimatedContainer(
                        duration: const Duration(milliseconds: 140),
                        padding: const EdgeInsets.symmetric(
                          horizontal: 13,
                          vertical: 6,
                        ),
                        decoration: BoxDecoration(
                          color: active ? pal.accentBtn : pal.windowBg,
                          borderRadius: BorderRadius.circular(18),
                          border: Border.all(
                            color: active ? pal.accentBtn : pal.borderSubtle,
                          ),
                        ),
                        child: Text(
                          lang.displayName,
                          style: TextStyle(
                            color: active ? Colors.white : pal.textPrimary,
                            fontSize: 12.2,
                            fontWeight:
                                active ? FontWeight.w600 : FontWeight.w500,
                          ),
                        ),
                      ),
                    );
                  }).toList(),
                ),
              ),
            ],
          ),
        ],
      ),
    );
  }

  // ---------------------------------------------------------------------------
  // 3. Backup & Restore Defaults
  // ---------------------------------------------------------------------------
  Widget _buildDefaultsCard(
      AppController ctrl, AppPalette pal, Localization l10n) {
    return _SettingsCard(
      pal: pal,
      icon: Icons.tune_rounded,
      iconColor: pal.accent,
      title: 'Backup & Restore Defaults',
      subtitle: 'Defaults used for new backups, restores, and notifications.',
      child: Column(
        children: [
          _SettingsRow(
            pal: pal,
            icon: Icons.compress_rounded,
            iconColor: pal.accent,
            title: 'Default Compression',
            subtitle: 'Balances backup speed and archive size.',
            trailing: SizedBox(
              width: 240,
              child: DropdownButtonFormField<int>(
                key: ValueKey('comp_${ctrl.settings.defaultCompressionLevel}'),
                initialValue:
                    ctrl.settings.defaultCompressionLevel.clamp(0, 4),
                dropdownColor: pal.popupBg,
                isExpanded: true,
                isDense: true,
                style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
                items: const [
                  DropdownMenuItem(
                      value: 0, child: Text('Store (Fastest + Dedup)')),
                  DropdownMenuItem(
                      value: 1, child: Text('Fast (XPRESS Huffman)')),
                  DropdownMenuItem(
                      value: 2, child: Text('Standard (DEFLATE) [Recommended]')),
                  DropdownMenuItem(
                      value: 3, child: Text('Maximum (Fast LZMA-V5)')),
                  DropdownMenuItem(
                      value: 4, child: Text('Ultra Max (Deep LZMA-V5)')),
                ],
                onChanged: (v) {
                  if (v != null) {
                    ctrl.updatePerformanceSettings(defaultCompressionLevel: v);
                  }
                },
              ),
            ),
          ),
          _SettingsRow(
            pal: pal,
            icon: Icons.memory_rounded,
            iconColor: pal.brandTeal,
            title: 'CPU Worker Threads',
            subtitle: 'Parallel threads for hashing and compression.',
            trailing: SizedBox(
              width: 240,
              child: DropdownButtonFormField<int>(
                key: ValueKey('threads_${ctrl.settings.threadPoolCores}'),
                initialValue: const [0, 2, 4, 8, 12, 16]
                        .contains(ctrl.settings.threadPoolCores)
                    ? ctrl.settings.threadPoolCores
                    : 0,
                dropdownColor: pal.popupBg,
                isExpanded: true,
                isDense: true,
                style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
                items: [
                  DropdownMenuItem(
                    value: 0,
                    child: Text(
                        'Auto (${ctrl.systemInfo.hwCores} Threads) [Recommended]'),
                  ),
                  const DropdownMenuItem(value: 2, child: Text('2 Threads (Quiet)')),
                  const DropdownMenuItem(value: 4, child: Text('4 Threads')),
                  const DropdownMenuItem(value: 8, child: Text('8 Threads')),
                  const DropdownMenuItem(value: 12, child: Text('12 Threads')),
                  const DropdownMenuItem(value: 16, child: Text('16 Threads')),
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
            icon: Icons.verified_rounded,
            iconColor: pal.success,
            title: 'Verify SHA-256 checksums after restore (Recommended)',
            subtitle:
                'Confirms restored files match the archive manifest byte-for-byte.',
            trailing: Switch(
              key: const Key('settings_verify_switch'),
              value: ctrl.settings.verifyChecksumsAfterRestore,
              activeThumbColor: Colors.white,
              activeTrackColor: pal.accentBtn,
              onChanged: (v) => ctrl.updatePerformanceSettings(verifyHash: v),
            ),
          ),
          _SettingsRow(
            pal: pal,
            icon: Icons.volume_up_rounded,
            iconColor: pal.warning,
            title: 'Play sound when a task completes',
            subtitle:
                'Plays a system chime when backups or restores finish.',
            trailing: Switch(
              key: const Key('settings_sound_switch'),
              value: ctrl.settings.enableSoundNotifications,
              activeThumbColor: Colors.white,
              activeTrackColor: pal.accentBtn,
              onChanged: (v) => ctrl.updatePerformanceSettings(sound: v),
            ),
            isLast: true,
          ),
        ],
      ),
    );
  }

  // ---------------------------------------------------------------------------
  // 4. Background Engine
  // ---------------------------------------------------------------------------
  Widget _buildEngineCard(
      AppController ctrl, AppPalette pal, Localization l10n) {
    final running = ctrl.daemonStatus.running;
    return _SettingsCard(
      pal: pal,
      icon: Icons.rocket_launch_rounded,
      iconColor: running ? pal.success : pal.textSecondary,
      title: l10n.tr('SETTINGS_DAEMON_TITLE'),
      subtitle: running
          ? 'PID ${ctrl.daemonStatus.pid}  •  RAM ${formatBytes(ctrl.daemonStatus.workingSetBytes)}  •  Uptime ${(ctrl.daemonStatus.uptimeMs / 1000).floor()}s'
          : 'Keeps the lightweight C++ engine warm for fast startup & schedules.',
      trailing: PillBadge(
        text: running ? 'RUNNING' : 'STOPPED',
        bgColor: running ? pal.successSoft : pal.cardElevated,
        textColor: running ? pal.success : pal.textSecondary,
      ),
      child: Column(
        children: [
          _SettingsRow(
            pal: pal,
            icon: Icons.bolt_rounded,
            iconColor: pal.accent,
            title: l10n.tr('SETTINGS_DAEMON_RUN'),
            subtitle:
                'Keeps PreserveDataEngine.exe running after closing the window.',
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
            subtitle: 'Starts silently at Windows sign-in without a UAC prompt.',
            trailing: Switch(
              value: ctrl.daemonStatus.autostartEnabled,
              activeThumbColor: Colors.white,
              activeTrackColor: pal.accentBtn,
              onChanged: ctrl.setDaemonAutostart,
            ),
            isLast: true,
          ),
          const SizedBox(height: 12),
          Row(
            children: [
              if (!running)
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
              const SizedBox(width: 8),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: ctrl.refreshDaemonStatus,
                icon: const Icon(Icons.refresh_rounded, size: 15),
                label: Text(l10n.tr('SETTINGS_DAEMON_REFRESH')),
              ),
            ],
          ),
        ],
      ),
    );
  }
}

// =============================================================================
// Settings Visual Building Blocks
// =============================================================================

class _FieldLabel extends StatelessWidget {
  final String text;
  final AppPalette pal;
  const _FieldLabel({required this.text, required this.pal});

  @override
  Widget build(BuildContext context) {
    return Text(
      text,
      style: TextStyle(
        color: pal.textSecondary,
        fontSize: 12.2,
        fontWeight: FontWeight.w600,
      ),
    );
  }
}

class _ActionBtn extends StatelessWidget {
  final String label;
  final IconData? icon;
  final bool primary;
  final AppPalette pal;
  final VoidCallback onPressed;

  const _ActionBtn({
    required this.label,
    required this.pal,
    required this.onPressed,
    this.icon,
    this.primary = false,
  });

  @override
  Widget build(BuildContext context) {
    final style = primary ? primaryBtnStyle(pal) : secondaryBtnStyle(pal);
    return SizedBox(
      height: 36,
      child: icon != null
          ? (primary
              ? ElevatedButton.icon(
                  style: style,
                  onPressed: onPressed,
                  icon: Icon(icon, size: 15),
                  label: Text(label),
                )
              : OutlinedButton.icon(
                  style: style,
                  onPressed: onPressed,
                  icon: Icon(icon, size: 15),
                  label: Text(label),
                ))
          : OutlinedButton(
              style: style,
              onPressed: onPressed,
              child: Text(label),
            ),
    );
  }
}

class _IconActionBtn extends StatelessWidget {
  final String tooltip;
  final IconData icon;
  final AppPalette pal;
  final VoidCallback onPressed;

  const _IconActionBtn({
    required this.tooltip,
    required this.icon,
    required this.pal,
    required this.onPressed,
  });

  @override
  Widget build(BuildContext context) {
    return Tooltip(
      message: tooltip,
      child: SizedBox(
        width: 36,
        height: 36,
        child: OutlinedButton(
          style: OutlinedButton.styleFrom(
            padding: EdgeInsets.zero,
            foregroundColor: pal.textPrimary,
            side: BorderSide(color: pal.borderDefault),
            shape: RoundedRectangleBorder(
              borderRadius: BorderRadius.circular(8),
            ),
          ),
          onPressed: onPressed,
          child: Icon(icon, size: 16),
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
      padding: const EdgeInsets.all(18),
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Container(
                width: 32,
                height: 32,
                decoration: BoxDecoration(
                  color: iconColor.withValues(alpha: 0.14),
                  borderRadius: BorderRadius.circular(8),
                  border:
                      Border.all(color: iconColor.withValues(alpha: 0.28)),
                ),
                child: Icon(icon, size: 17, color: iconColor),
              ),
              const SizedBox(width: 11),
              Expanded(
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Text(
                      title,
                      style: TextStyle(
                        color: pal.textPrimary,
                        fontSize: 14.5,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                    Text(
                      subtitle,
                      style:
                          TextStyle(color: pal.textSecondary, fontSize: 12),
                    ),
                  ],
                ),
              ),
              if (trailing != null) ...[
                const SizedBox(width: 10),
                trailing!,
              ],
            ],
          ),
          const SizedBox(height: 14),
          Divider(height: 1, color: pal.borderSubtle),
          const SizedBox(height: 14),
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
      padding: EdgeInsets.only(bottom: isLast ? 0 : 12, top: 2),
      margin: EdgeInsets.only(bottom: isLast ? 0 : 12),
      decoration: isLast
          ? null
          : BoxDecoration(
              border: Border(bottom: BorderSide(color: pal.borderSubtle)),
            ),
      child: Row(
        children: [
          Container(
            width: 30,
            height: 30,
            decoration: BoxDecoration(
              color: iconColor.withValues(alpha: 0.12),
              borderRadius: BorderRadius.circular(8),
            ),
            child: Icon(icon, size: 16, color: iconColor),
          ),
          const SizedBox(width: 11),
          Expanded(
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Text(
                  title,
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontSize: 13.2,
                    fontWeight: FontWeight.w600,
                  ),
                ),
                Text(
                  subtitle,
                  style: TextStyle(color: pal.textSecondary, fontSize: 12),
                ),
              ],
            ),
          ),
          const SizedBox(width: 14),
          trailing,
        ],
      ),
    );
  }
}

class _ThemePreviewCard extends StatefulWidget {
  final String title;
  final AppPalette previewPal;
  final AppPalette currentPal;
  final bool isSelected;
  final VoidCallback onTap;

  const _ThemePreviewCard({
    required this.title,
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
        borderRadius: BorderRadius.circular(10),
        onTap: widget.onTap,
        child: AnimatedContainer(
          duration: const Duration(milliseconds: 150),
          padding: const EdgeInsets.all(10),
          decoration: BoxDecoration(
            color: selected
                ? cur.accentSoft
                : (_hovered ? cur.cardElevated : cur.windowBg),
            borderRadius: BorderRadius.circular(10),
            border: Border.all(
              color: selected
                  ? cur.accent
                  : (_hovered ? cur.borderDefault : cur.borderSubtle),
              width: selected ? 1.6 : 1.0,
            ),
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Container(
                height: 62,
                decoration: BoxDecoration(
                  color: prev.contentBg,
                  borderRadius: BorderRadius.circular(7),
                  border: Border.all(color: prev.borderSubtle),
                ),
                clipBehavior: Clip.antiAlias,
                child: Column(
                  children: [
                    Container(
                      height: 12,
                      color: prev.topBarBg,
                      padding: const EdgeInsets.symmetric(horizontal: 6),
                      child: Row(
                        children: [
                          Container(
                            width: 5,
                            height: 5,
                            decoration: BoxDecoration(
                              color: prev.brandTeal,
                              shape: BoxShape.circle,
                            ),
                          ),
                          const SizedBox(width: 4),
                          Container(
                            width: 28,
                            height: 3,
                            decoration: BoxDecoration(
                              color: prev.textSecondary.withValues(alpha: 0.45),
                              borderRadius: BorderRadius.circular(2),
                            ),
                          ),
                        ],
                      ),
                    ),
                    Expanded(
                      child: Row(
                        children: [
                          Container(
                            width: 34,
                            color: prev.sidebarBg,
                            padding: const EdgeInsets.all(5),
                            child: Column(
                              children: [
                                Container(
                                  height: 7,
                                  decoration: BoxDecoration(
                                    color: prev.navActiveBg,
                                    borderRadius: BorderRadius.circular(2),
                                  ),
                                ),
                                const SizedBox(height: 4),
                                Container(
                                  height: 4,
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
                              padding: const EdgeInsets.all(6),
                              child: Row(
                                children: [
                                  Expanded(
                                    child: Container(
                                      decoration: BoxDecoration(
                                        color: prev.cardBg,
                                        borderRadius: BorderRadius.circular(3),
                                        border: Border.all(
                                            color: prev.borderSubtle),
                                      ),
                                      alignment: Alignment.topCenter,
                                      child: Container(
                                          height: 2, color: prev.accent),
                                    ),
                                  ),
                                  const SizedBox(width: 5),
                                  Expanded(
                                    child: Container(
                                      decoration: BoxDecoration(
                                        color: prev.cardBg,
                                        borderRadius: BorderRadius.circular(3),
                                        border: Border.all(
                                            color: prev.borderSubtle),
                                      ),
                                      alignment: Alignment.topCenter,
                                      child: Container(
                                          height: 2, color: prev.brandTeal),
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
              const SizedBox(height: 8),
              Row(
                children: [
                  Expanded(
                    child: Text(
                      widget.title,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        color: cur.textPrimary,
                        fontSize: 12.6,
                        fontWeight: FontWeight.w600,
                      ),
                    ),
                  ),
                  const SizedBox(width: 4),
                  Icon(
                    selected
                        ? Icons.check_circle_rounded
                        : Icons.radio_button_unchecked_rounded,
                    size: 16,
                    color: selected ? cur.accent : cur.textMuted,
                  ),
                ],
              ),
            ],
          ),
        ),
      ),
    );
  }
}
