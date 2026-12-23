import 'dart:io';
import 'package:flutter/material.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

class BackupWizardView extends StatefulWidget {
  final AppController controller;
  const BackupWizardView({super.key, required this.controller});

  @override
  State<BackupWizardView> createState() => _BackupWizardViewState();
}

class _BackupWizardViewState extends State<BackupWizardView> {
  late final TextEditingController _filterCtrl;
  late final TextEditingController _profileNameCtrl;
  late final TextEditingController _destCtrl;
  late final TextEditingController _excludeCtrl;
  late final TextEditingController _passCtrl;
  bool _showAllLevelCompare = false;

  @override
  void initState() {
    super.initState();
    final c = widget.controller;
    _filterCtrl = TextEditingController(text: c.explorerFilter);
    _profileNameCtrl = TextEditingController(text: c.wizardProfileName);
    _destCtrl = TextEditingController(text: c.wizardDestDir);
    _excludeCtrl = TextEditingController(text: c.wizardExcludePattern);
    _passCtrl = TextEditingController(text: c.wizardPassword);
  }

  @override
  void didUpdateWidget(covariant BackupWizardView oldWidget) {
    super.didUpdateWidget(oldWidget);
    final c = widget.controller;
    if (_destCtrl.text != c.wizardDestDir) {
      _destCtrl.text = c.wizardDestDir;
    }
  }

  @override
  void dispose() {
    _filterCtrl.dispose();
    _profileNameCtrl.dispose();
    _destCtrl.dispose();
    _excludeCtrl.dispose();
    _passCtrl.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final ctrl = widget.controller;
    final pal = ctrl.palette;
    final userHome = ctrl.systemInfo.userProfile.isNotEmpty
        ? ctrl.systemInfo.userProfile
        : (Platform.environment['USERPROFILE'] ?? '');
    final selStats = ctrl.countSelectedDiskItems();

    return Padding(
      padding: const EdgeInsets.fromLTRB(24, 20, 24, 18),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          PageHeader(
            title: 'Backup Configuration Studio',
            subtitle:
                'Browse all PC disks & select checkboxes to backup. Zero external dialogs required.',
            accentColor: pal.accent,
            pal: pal,
          ),
          Expanded(
            child: Row(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                // Left Column: Disk & File Explorer
                Expanded(
                  child: Container(
                    padding: const EdgeInsets.all(18),
                    decoration: BoxDecoration(
                      color: pal.cardBg,
                      borderRadius: BorderRadius.circular(12),
                      border: Border.all(color: pal.borderSubtle),
                    ),
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        CardTitleRow(
                          icon: Icons.storage_rounded,
                          title: '1. Select Disks, Folders & Files to Backup',
                          accentColor: pal.accent,
                          pal: pal,
                        ),
                        const SizedBox(height: 12),
                        Row(
                          children: [
                            Expanded(
                              child: TextField(
                                controller: _filterCtrl,
                                onChanged: (v) {
                                  ctrl.explorerFilter = v;
                                  setState(() {});
                                },
                                decoration: const InputDecoration(
                                  hintText: 'Filter files / folders...',
                                  prefixIcon:
                                      Icon(Icons.search_rounded, size: 17),
                                ),
                              ),
                            ),
                            const SizedBox(width: 6),
                            OutlinedButton(
                              style: secondaryBtnStyle(pal),
                              onPressed: () => ctrl.setAllDisksSelected(true),
                              child: const Text('Select All'),
                            ),
                            const SizedBox(width: 6),
                            OutlinedButton(
                              style: secondaryBtnStyle(pal),
                              onPressed: () => ctrl.setAllDisksSelected(false),
                              child: const Text('Clear All'),
                            ),
                            const SizedBox(width: 6),
                            OutlinedButton(
                              style: secondaryBtnStyle(pal),
                              onPressed: () => ctrl.rescanConnectedStorage(),
                              child: const Text('Refresh'),
                            ),
                          ],
                        ),
                        const SizedBox(height: 10),
                        Wrap(
                          spacing: 6,
                          runSpacing: 6,
                          crossAxisAlignment: WrapCrossAlignment.center,
                          children: [
                            Text(
                              'Quick:',
                              style: TextStyle(
                                  color: pal.textSecondary, fontSize: 12.5),
                            ),
                            _QuickFolderChip(
                              label: 'Desktop',
                              pal: pal,
                              onTap: () =>
                                  ctrl.selectSpecialFolder('$userHome\\Desktop'),
                            ),
                            _QuickFolderChip(
                              label: 'Documents',
                              pal: pal,
                              onTap: () => ctrl
                                  .selectSpecialFolder('$userHome\\Documents'),
                            ),
                            _QuickFolderChip(
                              label: 'Downloads',
                              pal: pal,
                              onTap: () => ctrl
                                  .selectSpecialFolder('$userHome\\Downloads'),
                            ),
                            _QuickFolderChip(
                              label: 'Pictures',
                              pal: pal,
                              onTap: () => ctrl
                                  .selectSpecialFolder('$userHome\\Pictures'),
                            ),
                            _QuickFolderChip(
                              label: 'User Profile',
                              pal: pal,
                              onTap: () => ctrl.selectSpecialFolder(userHome),
                            ),
                          ],
                        ),
                        const SizedBox(height: 10),
                        Divider(height: 1, color: pal.borderSubtle),
                        const SizedBox(height: 10),
                        Expanded(
                          child: Container(
                            decoration: BoxDecoration(
                              color: pal.windowBg,
                              borderRadius: BorderRadius.circular(9),
                              border: Border.all(color: pal.borderSubtle),
                            ),
                            child: ListView(
                              padding: const EdgeInsets.all(8),
                              children: _buildFlatDiskNodes(
                                  ctrl.diskRoots, 0, ctrl),
                            ),
                          ),
                        ),
                        const SizedBox(height: 10),
                        if (selStats.items == 0)
                          Text(
                            'No items selected. Check boxes above to include in backup.',
                            style:
                                TextStyle(color: pal.textMuted, fontSize: 12.5),
                          )
                        else
                          StatusDotBadge(
                            text:
                                '${selStats.items} Selected (${selStats.folders} Folders, ${formatBytes(selStats.bytes)})',
                            bgColor: pal.successSoft,
                            dotColor: pal.success,
                            textColor: pal.success,
                          ),
                      ],
                    ),
                  ),
                ),

                const SizedBox(width: 14),

                // Right Column: Top-Right Estimator Forecast + Target & Engine Parameters
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: [
                      if (ctrl.wizardShowEstimate) ...[
                        _BackupEstimateCard(
                          ctrl: ctrl,
                          pal: pal,
                          selectedItemCount: selStats.items,
                          showAllLevels: _showAllLevelCompare,
                          onToggleAllLevels: () => setState(() =>
                              _showAllLevelCompare = !_showAllLevelCompare),
                        ),
                        const SizedBox(height: 12),
                      ],
                      Expanded(
                        child: Container(
                          padding: const EdgeInsets.all(18),
                          decoration: BoxDecoration(
                            color: pal.cardBg,
                            borderRadius: BorderRadius.circular(12),
                            border: Border.all(color: pal.borderSubtle),
                          ),
                          child: SingleChildScrollView(
                            child: Column(
                              crossAxisAlignment: CrossAxisAlignment.start,
                              children: [
                                CardTitleRow(
                                  icon: Icons.tune_rounded,
                                  title: '2. Backup Target & Engine Parameters',
                                  accentColor: pal.brandTeal,
                                  pal: pal,
                                ),
                                const SizedBox(height: 14),
                                Text('Job / Profile Name:',
                                    style: TextStyle(
                                        color: pal.textSecondary,
                                        fontSize: 12.5)),
                                const SizedBox(height: 5),
                                TextField(
                                  controller: _profileNameCtrl,
                                  onChanged: (v) => ctrl.wizardProfileName = v,
                                ),
                                const SizedBox(height: 12),
                                Text('Destination Vault Directory:',
                                    style: TextStyle(
                                        color: pal.textSecondary,
                                        fontSize: 12.5)),
                                const SizedBox(height: 5),
                                Row(
                                  children: [
                                    Expanded(
                                      child: TextField(
                                        controller: _destCtrl,
                                        onChanged: (v) =>
                                            ctrl.setDefaultDestination(v),
                                      ),
                                    ),
                                    const SizedBox(width: 8),
                                    OutlinedButton.icon(
                                      style: secondaryBtnStyle(pal),
                                      onPressed: () {
                                        final chosen = ctrl.pickFolder(
                                            'Select Destination Vault Folder');
                                        if (chosen.isNotEmpty) {
                                          _destCtrl.text = chosen;
                                          ctrl.setDefaultDestination(chosen);
                                        }
                                      },
                                      icon: const Icon(
                                          Icons.folder_open_rounded,
                                          size: 16),
                                      label: const Text('Browse...'),
                                    ),
                                  ],
                                ),
                                if (ctrl.connectedDrives
                                    .any((d) => d.isReady)) ...[
                                  const SizedBox(height: 10),
                                  Text('Quick Target:',
                                      style: TextStyle(
                                          color: pal.textSecondary,
                                          fontSize: 12)),
                                  const SizedBox(height: 6),
                                  Wrap(
                                    spacing: 6,
                                    runSpacing: 6,
                                    children: ctrl.connectedDrives
                                        .where((d) => d.isReady)
                                        .map((d) => _QuickFolderChip(
                                              label:
                                                  '${d.driveLetter} ${d.volumeLabel}',
                                              pal: pal,
                                              onTap: () {
                                                ctrl.setBackupTargetDrive(
                                                    d.rootPath);
                                                _destCtrl.text =
                                                    ctrl.wizardDestDir;
                                              },
                                            ))
                                        .toList(),
                                  ),
                                ],
                                const SizedBox(height: 14),
                                Text('Backup Mode:',
                                    style: TextStyle(
                                        color: pal.textSecondary,
                                        fontSize: 12.5)),
                                const SizedBox(height: 4),
                                RadioGroup<int>(
                                  groupValue: ctrl.wizardBackupType,
                                  onChanged: (v) {
                                    if (v != null) {
                                      ctrl.setWizardBackupType(v);
                                    }
                                  },
                                  child: Column(
                                    children: [
                                      _RadioRow(
                                        value: 0,
                                        label:
                                            'Full Backup (Complete Standalone Snapshot)',
                                        pal: pal,
                                      ),
                                      _RadioRow(
                                        value: 1,
                                        label:
                                            'Incremental Backup (Only modified/new delta since last backup)',
                                        pal: pal,
                                      ),
                                      _RadioRow(
                                        value: 2,
                                        label:
                                            'Differential Backup (Cumulative changes since last Full baseline)',
                                        pal: pal,
                                      ),
                                    ],
                                  ),
                                ),
                                const SizedBox(height: 12),
                                Text('Compression Level:',
                                    style: TextStyle(
                                        color: pal.textSecondary,
                                        fontSize: 12.5)),
                                const SizedBox(height: 5),
                                DropdownButtonFormField<int>(
                                  initialValue: ctrl.wizardCompression,
                                  dropdownColor: pal.popupBg,
                                  isExpanded: true,
                                  style: TextStyle(
                                      color: pal.textPrimary, fontSize: 13),
                                  items: const [
                                    DropdownMenuItem(
                                        value: 0,
                                        child: Text(
                                            'Store (Fastest Throughput + FastCDC Dedup)')),
                                    DropdownMenuItem(
                                        value: 1,
                                        child: Text(
                                            'Fast (Ultra-Fast XPRESS Huffman + FastCDC + Media Bypass)')),
                                    DropdownMenuItem(
                                        value: 2,
                                        child: Text(
                                            'Standard (Balanced Multi-Core DEFLATE + FastCDC + BCJ)')),
                                    DropdownMenuItem(
                                        value: 3,
                                        child: Text(
                                            'Maximum (High-Ratio Multi-Core LZMA-V5 + FastCDC + BCJ)')),
                                    DropdownMenuItem(
                                        value: 4,
                                        child: Text(
                                            'Ultra Max (Highest Ratio Deep LZMA-V5 + FastCDC + BCJ)')),
                                  ],
                                  onChanged: (v) {
                                    if (v != null) {
                                      ctrl.setWizardCompression(v);
                                    }
                                  },
                                ),
                                const SizedBox(height: 6),
                                InkWell(
                                  borderRadius: BorderRadius.circular(6),
                                  onTap: () => ctrl.setWizardShowEstimate(
                                      !ctrl.wizardShowEstimate),
                                  child: Padding(
                                    padding:
                                        const EdgeInsets.symmetric(vertical: 2),
                                    child: Row(
                                      children: [
                                        Checkbox(
                                          key: const Key(
                                              'estimate_size_time_checkbox'),
                                          value: ctrl.wizardShowEstimate,
                                          onChanged: (v) =>
                                              ctrl.setWizardShowEstimate(
                                                  v ?? false),
                                        ),
                                        const SizedBox(width: 4),
                                        Expanded(
                                          child: Text(
                                            'Estimated Size and Time',
                                            style: TextStyle(
                                              color: pal.textPrimary,
                                              fontSize: 13,
                                              fontWeight: FontWeight.w500,
                                            ),
                                          ),
                                        ),
                                        if (ctrl.wizardShowEstimate)
                                          PillBadge(
                                            text: ctrl.isEstimatingBackup
                                                ? 'Scanning...'
                                                : 'Live Top-Right',
                                            bgColor: pal.brandTealSoft,
                                            textColor: pal.brandTeal,
                                          ),
                                      ],
                                    ),
                                  ),
                                ),
                                const SizedBox(height: 10),
                                Text('File Exclusions (comma separated):',
                                    style: TextStyle(
                                        color: pal.textSecondary,
                                        fontSize: 12.5)),
                                const SizedBox(height: 5),
                                TextField(
                                  controller: _excludeCtrl,
                                  onChanged: (v) =>
                                      ctrl.setWizardExcludePattern(v),
                                ),
                                const SizedBox(height: 12),
                                InkWell(
                                  borderRadius: BorderRadius.circular(6),
                                  onTap: () => ctrl
                                      .setWizardEncrypt(!ctrl.wizardEncrypt),
                                  child: Row(
                                    children: [
                                      Checkbox(
                                        value: ctrl.wizardEncrypt,
                                        onChanged: (v) => ctrl
                                            .setWizardEncrypt(v ?? false),
                                      ),
                                      const SizedBox(width: 4),
                                      Expanded(
                                        child: Text(
                                          'Enable Streaming AES-256 + HMAC-SHA256 Encryption',
                                          style: TextStyle(
                                              color: pal.textPrimary,
                                              fontSize: 13),
                                        ),
                                      ),
                                    ],
                                  ),
                                ),
                                if (ctrl.wizardEncrypt) ...[
                                  const SizedBox(height: 8),
                                  Text('Archive Master Password:',
                                      style: TextStyle(
                                          color: pal.textSecondary,
                                          fontSize: 12.5)),
                                  const SizedBox(height: 5),
                                  TextField(
                                    controller: _passCtrl,
                                    obscureText: true,
                                    onChanged: (v) => ctrl.wizardPassword = v,
                                  ),
                                ],
                              ],
                            ),
                          ),
                        ),
                      ),
                    ],
                  ),
                ),
              ],
            ),
          ),
          const SizedBox(height: 14),
          Row(
            children: [
              SizedBox(
                width: 240,
                height: 42,
                child: ElevatedButton.icon(
                  style: successBtnStyle(pal),
                  onPressed: ctrl.startBackupJob,
                  icon: const Icon(Icons.play_arrow_rounded, size: 20),
                  label: const Text('START BACKUP NOW'),
                ),
              ),
              const SizedBox(width: 14),
              SizedBox(
                width: 260,
                height: 42,
                child: OutlinedButton.icon(
                  style: secondaryBtnStyle(pal),
                  onPressed: ctrl.saveWizardAsProfile,
                  icon: const Icon(Icons.schedule_rounded, size: 18),
                  label: const Text('Save as Automated Profile'),
                ),
              ),
            ],
          ),
        ],
      ),
    );
  }

  List<Widget> _buildFlatDiskNodes(
    List<DiskExplorerNode> nodes,
    int depth,
    AppController ctrl,
  ) {
    final pal = ctrl.palette;
    final filter = _filterCtrl.text.trim().toLowerCase();
    final widgets = <Widget>[];

    for (final node in nodes) {
      if (filter.isNotEmpty &&
          !node.isDrive &&
          !node.isDirectory &&
          !node.name.toLowerCase().contains(filter)) {
        continue;
      }

      widgets.add(
        InkWell(
          borderRadius: BorderRadius.circular(6),
          onTap: node.isDirectory
              ? () => ctrl.toggleDiskExpand(node)
              : () => ctrl.setDiskNodeSelected(node, !node.isSelected),
          child: Padding(
            padding:
                EdgeInsets.only(left: depth * 18.0, top: 3, bottom: 3, right: 6),
            child: Row(
              children: [
                SizedBox(
                  width: 24,
                  height: 24,
                  child: Checkbox(
                    value: node.isSelected,
                    onChanged: (v) =>
                        ctrl.setDiskNodeSelected(node, v ?? false),
                  ),
                ),
                if (node.isDirectory)
                  InkWell(
                    onTap: () => ctrl.toggleDiskExpand(node),
                    child: Icon(
                      node.isExpanded
                          ? Icons.keyboard_arrow_down_rounded
                          : Icons.keyboard_arrow_right_rounded,
                      size: 18,
                      color: pal.textSecondary,
                    ),
                  )
                else
                  const SizedBox(width: 18),
                const SizedBox(width: 4),
                Icon(
                  node.isDrive
                      ? Icons.storage_rounded
                      : (node.isDirectory
                          ? Icons.folder_rounded
                          : Icons.insert_drive_file_rounded),
                  size: 16,
                  color: node.isDrive
                      ? pal.accent
                      : (node.isDirectory ? pal.warning : pal.textSecondary),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: Text(
                    node.name,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(color: pal.textPrimary, fontSize: 13),
                  ),
                ),
                if (!node.isDirectory && node.sizeBytes > 0)
                  Text(
                    formatBytes(node.sizeBytes),
                    style: TextStyle(color: pal.textMuted, fontSize: 11.5),
                  ),
              ],
            ),
          ),
        ),
      );

      if (node.isDirectory && node.isExpanded) {
        if (node.isLoading) {
          widgets.add(Padding(
            padding: EdgeInsets.only(left: (depth + 1) * 18.0 + 28, top: 4, bottom: 4),
            child: Text('Loading...',
                style: TextStyle(color: pal.textMuted, fontSize: 12)),
          ));
        } else if (node.isPopulated && node.children.isEmpty) {
          widgets.add(Padding(
            padding: EdgeInsets.only(left: (depth + 1) * 18.0 + 28, top: 4, bottom: 4),
            child: Text('(Empty Folder)',
                style: TextStyle(color: pal.textMuted, fontSize: 12)),
          ));
        } else {
          widgets.addAll(_buildFlatDiskNodes(node.children, depth + 1, ctrl));
        }
      }
    }
    return widgets;
  }
}

class _QuickFolderChip extends StatelessWidget {
  final String label;
  final AppPalette pal;
  final VoidCallback onTap;

  const _QuickFolderChip({
    required this.label,
    required this.pal,
    required this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    return InkWell(
      borderRadius: BorderRadius.circular(14),
      onTap: onTap,
      child: Container(
        padding: const EdgeInsets.symmetric(horizontal: 11, vertical: 5),
        decoration: BoxDecoration(
          color: pal.cardElevated,
          borderRadius: BorderRadius.circular(14),
          border: Border.all(color: pal.borderSubtle),
        ),
        child: Text(
          label,
          style: TextStyle(
            color: pal.textPrimary,
            fontSize: 12,
            fontWeight: FontWeight.w500,
          ),
        ),
      ),
    );
  }
}

class _RadioRow extends StatelessWidget {
  final int value;
  final String label;
  final AppPalette pal;

  const _RadioRow({
    required this.value,
    required this.label,
    required this.pal,
  });

  @override
  Widget build(BuildContext context) {
    return InkWell(
      borderRadius: BorderRadius.circular(6),
      onTap: () => RadioGroup.maybeOf<int>(context)?.onChanged(value),
      child: Padding(
        padding: const EdgeInsets.symmetric(vertical: 2),
        child: Row(
          children: [
            Radio<int>(
              value: value,
              materialTapTargetSize: MaterialTapTargetSize.shrinkWrap,
            ),
            Expanded(
              child: Text(
                label,
                style: TextStyle(color: pal.textPrimary, fontSize: 13),
              ),
            ),
          ],
        ),
      ),
    );
  }
}

String _fmtDuration(double seconds) {
  if (seconds <= 0.0) return '0s';
  if (seconds < 1.0) return '< 1s';
  if (seconds < 60.0) return '${seconds.toStringAsFixed(0)}s';
  final totalSec = seconds.round();
  final hrs = totalSec ~/ 3600;
  final mins = (totalSec % 3600) ~/ 60;
  final secs = totalSec % 60;
  if (hrs > 0) return '${hrs}h ${mins}m';
  return '${mins}m ${secs}s';
}

class _BackupEstimateCard extends StatelessWidget {
  final AppController ctrl;
  final AppPalette pal;
  final int selectedItemCount;
  final bool showAllLevels;
  final VoidCallback onToggleAllLevels;

  const _BackupEstimateCard({
    required this.ctrl,
    required this.pal,
    required this.selectedItemCount,
    required this.showAllLevels,
    required this.onToggleAllLevels,
  });

  @override
  Widget build(BuildContext context) {
    final est = ctrl.backupEstimate;
    final activeLvl = est?.levelFor(ctrl.wizardCompression);

    return Container(
      key: const Key('backup_estimate_panel'),
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: pal.cardHighlight,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: pal.brandTeal.withValues(alpha: 0.45)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Expanded(
                child: Wrap(
                  spacing: 8,
                  runSpacing: 4,
                  crossAxisAlignment: WrapCrossAlignment.center,
                  children: [
                    Row(
                      mainAxisSize: MainAxisSize.min,
                      children: [
                        Icon(Icons.analytics_rounded,
                            size: 17, color: pal.brandTeal),
                        const SizedBox(width: 6),
                        Text(
                          'Estimated Size & Backup Time',
                          style: TextStyle(
                            color: pal.textPrimary,
                            fontSize: 13.5,
                            fontWeight: FontWeight.w700,
                          ),
                        ),
                      ],
                    ),
                    if (activeLvl != null)
                      PillBadge(
                        text: '${activeLvl.name} • ${activeLvl.codecName}',
                        bgColor: pal.accentSoft,
                        textColor: pal.accent,
                      ),
                    if (ctrl.isEstimatingBackup)
                      Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          SizedBox(
                            width: 13,
                            height: 13,
                            child: CircularProgressIndicator(
                              strokeWidth: 2,
                              color: pal.brandTeal,
                            ),
                          ),
                          const SizedBox(width: 6),
                          Text(
                            'Estimating...',
                            style: TextStyle(
                                color: pal.textSecondary, fontSize: 11.5),
                          ),
                        ],
                      )
                    else if (est != null && est.valid)
                      Text(
                        '${est.scanElapsedMs} ms (${est.sampleFilesTested} samples)',
                        style: TextStyle(color: pal.textMuted, fontSize: 11),
                      ),
                  ],
                ),
              ),
              const SizedBox(width: 8),
              Row(
                mainAxisSize: MainAxisSize.min,
                children: [
                  if (est != null && est.levels.isNotEmpty)
                    InkWell(
                      key: const Key('toggle_compare_levels_btn'),
                      borderRadius: BorderRadius.circular(6),
                      onTap: onToggleAllLevels,
                      child: Container(
                        padding: const EdgeInsets.symmetric(
                            horizontal: 8, vertical: 4),
                        decoration: BoxDecoration(
                          color: pal.cardElevated,
                          borderRadius: BorderRadius.circular(6),
                          border: Border.all(color: pal.borderSubtle),
                        ),
                        child: Text(
                          showAllLevels ? 'Hide Compare' : 'Compare 5 Levels',
                          style: TextStyle(
                            color: pal.textPrimary,
                            fontSize: 11,
                            fontWeight: FontWeight.w600,
                          ),
                        ),
                      ),
                    ),
                  const SizedBox(width: 4),
                  Tooltip(
                    message: 'Re-scan & recalculate estimate',
                    child: InkWell(
                      borderRadius: BorderRadius.circular(6),
                      onTap: () => ctrl.scheduleBackupEstimate(immediate: true),
                      child: Padding(
                        padding: const EdgeInsets.all(4),
                        child: Icon(Icons.refresh_rounded,
                            size: 16, color: pal.textSecondary),
                      ),
                    ),
                  ),
                ],
              ),
            ],
          ),
          const SizedBox(height: 10),
          if (selectedItemCount == 0 && (est == null || !est.valid))
            Text(
              'Check any disk, folder, or file on the left to preview estimated archive size, time, throughput, and level comparison.',
              style: TextStyle(color: pal.textSecondary, fontSize: 12),
            )
          else if (est != null && est.valid && activeLvl != null) ...[
            Row(
              children: [
                Expanded(
                  child: _EstMetricBox(
                    pal: pal,
                    label: 'Est. Archive Size',
                    value: formatBytes(activeLvl.estimatedCompressedBytes),
                    sub:
                        '-${activeLvl.savedPercent.toStringAsFixed(1)}% (${formatBytes(activeLvl.savedBytes)} saved)\n${formatBytes(activeLvl.minCompressedBytes)} – ${formatBytes(activeLvl.maxCompressedBytes)}',
                    accent: pal.success,
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: _EstMetricBox(
                    pal: pal,
                    label: 'Est. Backup Time',
                    value: _fmtDuration(activeLvl.estimatedBackupSec),
                    sub:
                        '${activeLvl.estimatedThroughputMBs.toStringAsFixed(0)} MB/s • ${est.activeCpuThreads} threads\nRestore ~${_fmtDuration(activeLvl.estimatedRestoreSec)}',
                    accent: pal.accent,
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: _EstMetricBox(
                    pal: pal,
                    label: 'Workload Scope',
                    value:
                        '${est.deltaFiles} files (${formatBytes(est.deltaOriginalBytes)})',
                    sub: est.unchangedSkippedFiles > 0
                        ? 'Delta skips ${est.unchangedSkippedFiles} unchanged\n(${formatBytes(est.unchangedSkippedBytes)} skipped)'
                        : '${est.totalFolders} folders • Raw ${formatBytes(est.totalOriginalBytes)}\nEst. RAM ~${activeLvl.estimatedRamMb} MB',
                    accent: pal.brandTeal,
                  ),
                ),
              ],
            ),
            if (est.destSpaceKnown) ...[
              const SizedBox(height: 8),
              Row(
                children: [
                  Icon(
                    est.destFreeBytes >= activeLvl.maxCompressedBytes
                        ? Icons.check_circle_outline_rounded
                        : Icons.warning_amber_rounded,
                    size: 14,
                    color: est.destFreeBytes >= activeLvl.maxCompressedBytes
                        ? pal.success
                        : pal.danger,
                  ),
                  const SizedBox(width: 6),
                  Expanded(
                    child: Text(
                      est.destFreeBytes >= activeLvl.maxCompressedBytes
                          ? 'Destination drive has ${formatBytes(est.destFreeBytes)} free (plenty of space). Peak RAM ~${activeLvl.estimatedRamMb} MB.'
                          : 'Warning: Destination has only ${formatBytes(est.destFreeBytes)} free (estimated max ${formatBytes(activeLvl.maxCompressedBytes)}).',
                      style: TextStyle(
                        color: est.destFreeBytes >= activeLvl.maxCompressedBytes
                            ? pal.textSecondary
                            : pal.danger,
                        fontSize: 11.5,
                      ),
                    ),
                  ),
                ],
              ),
            ],
            if (est.deltaOriginalBytes > 0) ...[
              const SizedBox(height: 8),
              _DataMixBar(est: est, pal: pal),
            ],
            if (showAllLevels && est.levels.isNotEmpty) ...[
              const SizedBox(height: 10),
              Container(
                decoration: BoxDecoration(
                  color: pal.cardBg,
                  borderRadius: BorderRadius.circular(8),
                  border: Border.all(color: pal.borderSubtle),
                ),
                child: Column(
                  children: est.levels.map((l) {
                    final selected = l.level == ctrl.wizardCompression;
                    return InkWell(
                      onTap: () => ctrl.setWizardCompression(l.level),
                      child: Container(
                        padding: const EdgeInsets.symmetric(
                            horizontal: 10, vertical: 6),
                        decoration: BoxDecoration(
                          color:
                              selected ? pal.accentSoft : Colors.transparent,
                          border: l.level > 0
                              ? Border(
                                  top: BorderSide(color: pal.borderSubtle))
                              : null,
                        ),
                        child: Row(
                          children: [
                            SizedBox(
                              width: 102,
                              child: Text(
                                '${l.level}. ${l.name}',
                                overflow: TextOverflow.ellipsis,
                                style: TextStyle(
                                  color: selected
                                      ? pal.accent
                                      : pal.textPrimary,
                                  fontSize: 11.5,
                                  fontWeight: selected
                                      ? FontWeight.w700
                                      : FontWeight.w500,
                                ),
                              ),
                            ),
                            SizedBox(
                              width: 84,
                              child: Text(
                                formatBytes(l.estimatedCompressedBytes),
                                overflow: TextOverflow.ellipsis,
                                style: TextStyle(
                                    color: pal.textPrimary, fontSize: 11.5),
                              ),
                            ),
                            SizedBox(
                              width: 54,
                              child: Text(
                                '-${l.savedPercent.toStringAsFixed(0)}%',
                                style: TextStyle(
                                    color: pal.success,
                                    fontSize: 11.5,
                                    fontWeight: FontWeight.w600),
                              ),
                            ),
                            SizedBox(
                              width: 56,
                              child: Text(
                                _fmtDuration(l.estimatedBackupSec),
                                style: TextStyle(
                                    color: pal.brandTeal,
                                    fontSize: 11.5,
                                    fontWeight: FontWeight.w600),
                              ),
                            ),
                            Expanded(
                              child: Text(
                                '${l.estimatedThroughputMBs.toStringAsFixed(0)} MB/s • ${l.estimatedRamMb} MB RAM',
                                textAlign: TextAlign.right,
                                overflow: TextOverflow.ellipsis,
                                style: TextStyle(
                                    color: pal.textMuted, fontSize: 11),
                              ),
                            ),
                          ],
                        ),
                      ),
                    );
                  }).toList(),
                ),
              ),
            ],
          ],
        ],
      ),
    );
  }
}

class _EstMetricBox extends StatelessWidget {
  final AppPalette pal;
  final String label;
  final String value;
  final String sub;
  final Color accent;

  const _EstMetricBox({
    required this.pal,
    required this.label,
    required this.value,
    required this.sub,
    required this.accent,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 8),
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(8),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(
            label,
            style: TextStyle(
                color: pal.textMuted,
                fontSize: 11,
                fontWeight: FontWeight.w600),
          ),
          const SizedBox(height: 3),
          Text(
            value,
            overflow: TextOverflow.ellipsis,
            style: TextStyle(
              color: accent,
              fontSize: 15,
              fontWeight: FontWeight.w700,
            ),
          ),
          const SizedBox(height: 2),
          Text(
            sub,
            style: TextStyle(
                color: pal.textSecondary, fontSize: 10.5, height: 1.3),
          ),
        ],
      ),
    );
  }
}

class _DataMixBar extends StatelessWidget {
  final BackupEstimateData est;
  final AppPalette pal;

  const _DataMixBar({required this.est, required this.pal});

  @override
  Widget build(BuildContext context) {
    final total = est.deltaOriginalBytes;
    if (total <= 0) return const SizedBox.shrink();
    final tPct = (est.textBytes / total * 100);
    final bPct = (est.binaryBytes / total * 100);
    final gPct = (est.generalBytes / total * 100);
    final mPct = (est.mediaBytes / total * 100);

    int flexOf(int bytes) =>
        bytes <= 0 ? 0 : ((bytes * 1000) ~/ total).clamp(1, 1000);

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        ClipRRect(
          borderRadius: BorderRadius.circular(4),
          child: SizedBox(
            height: 6,
            child: Row(
              children: [
                if (est.textBytes > 0)
                  Flexible(
                    flex: flexOf(est.textBytes),
                    child: Container(color: pal.success),
                  ),
                if (est.binaryBytes > 0)
                  Flexible(
                    flex: flexOf(est.binaryBytes),
                    child: Container(color: pal.accent),
                  ),
                if (est.generalBytes > 0)
                  Flexible(
                    flex: flexOf(est.generalBytes),
                    child: Container(color: pal.brandTeal),
                  ),
                if (est.mediaBytes > 0)
                  Flexible(
                    flex: flexOf(est.mediaBytes),
                    child: Container(color: pal.warning),
                  ),
              ],
            ),
          ),
        ),
        const SizedBox(height: 5),
        Wrap(
          spacing: 12,
          runSpacing: 2,
          children: [
            _legendDot('Text/Code ${tPct.toStringAsFixed(0)}%', pal.success, pal),
            _legendDot('Binaries ${bPct.toStringAsFixed(0)}%', pal.accent, pal),
            _legendDot('General ${gPct.toStringAsFixed(0)}%', pal.brandTeal, pal),
            _legendDot(
                'Media/Compressed ${mPct.toStringAsFixed(0)}%', pal.warning, pal),
          ],
        ),
      ],
    );
  }

  Widget _legendDot(String text, Color c, AppPalette pal) => Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Container(
            width: 7,
            height: 7,
            decoration: BoxDecoration(color: c, shape: BoxShape.circle),
          ),
          const SizedBox(width: 4),
          Text(text, style: TextStyle(color: pal.textMuted, fontSize: 10.5)),
        ],
      );
}
