import 'dart:io';
import 'package:flutter/material.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

enum _BackupWizardMode { system, diskPartition, file }

class BackupWizardView extends StatefulWidget {
  final AppController controller;
  const BackupWizardView({super.key, required this.controller});

  @override
  State<BackupWizardView> createState() => _BackupWizardViewState();
}

class _BackupWizardViewState extends State<BackupWizardView> {
  _BackupWizardMode _mode = _BackupWizardMode.file;
  late final TextEditingController _filterCtrl;
  late final TextEditingController _profileNameCtrl;
  late final TextEditingController _destCtrl;
  late final TextEditingController _excludeCtrl;
  late final TextEditingController _passCtrl;
  final Set<String> _selectedRawPartKeys = {}; // "<disk>:<part>"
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

  void _selectMode(_BackupWizardMode mode) {
    final ctrl = widget.controller;
    setState(() => _mode = mode);
    if (mode == _BackupWizardMode.system) {
      if (ctrl.systemBackupPlan == null && !ctrl.isLoadingSystemPlan) {
        ctrl.loadSystemBackupPlan();
      }
      final sysLetters = ctrl.connectedDrives
          .where((d) => d.isSystemDrive)
          .map((d) => d.driveLetter.toLowerCase())
          .toSet();
      for (final root in ctrl.diskRoots) {
        final letter = root.fullPath.length >= 2
            ? root.fullPath.substring(0, 2).toLowerCase()
            : root.fullPath.toLowerCase();
        ctrl.setDiskNodeSelected(root, sysLetters.contains(letter));
      }
      if (_profileNameCtrl.text == 'My Backup' ||
          _profileNameCtrl.text == 'Disk Partition Backup') {
        _profileNameCtrl.text = 'System Backup';
        ctrl.wizardProfileName = 'System Backup';
      }
    } else if (mode == _BackupWizardMode.diskPartition) {
      if (ctrl.systemDisks.isEmpty && !ctrl.isLoadingSystemDisks) {
        ctrl.loadSystemDisks();
      }
      if (_profileNameCtrl.text == 'My Backup' ||
          _profileNameCtrl.text == 'System Backup') {
        _profileNameCtrl.text = 'Disk Partition Backup';
        ctrl.wizardProfileName = 'Disk Partition Backup';
      }
    } else {
      if (_profileNameCtrl.text == 'System Backup' ||
          _profileNameCtrl.text == 'Disk Partition Backup') {
        _profileNameCtrl.text = 'My Backup';
        ctrl.wizardProfileName = 'My Backup';
      }
    }
  }

  void _startBackupForMode(AppController ctrl) {
    if (_mode == _BackupWizardMode.file) {
      ctrl.startBackupJob();
      return;
    }
    final baseDir = _destCtrl.text.trim();
    if (baseDir.isEmpty) {
      ctrl.showToast('Please specify a destination vault directory.',
          isError: true);
      return;
    }
    final rawName = _profileNameCtrl.text.trim().isEmpty
        ? (_mode == _BackupWizardMode.system
            ? 'System_Backup'
            : 'Disk_Partition_Backup')
        : _profileNameCtrl.text
            .trim()
            .replaceAll(RegExp(r'[^A-Za-z0-9._-]'), '_');
    final stamp = DateTime.now()
        .toIso8601String()
        .replaceAll(':', '')
        .replaceAll('-', '')
        .split('.')
        .first;
    final sep = baseDir.endsWith('\\') || baseDir.endsWith('/') ? '' : '\\';
    final outPath = '$baseDir$sep${rawName}_$stamp.pdi';

    if (_mode == _BackupWizardMode.system) {
      ctrl.startSystemImageBackup(
        mode: 'system',
        outputPath: outPath,
        profileName: _profileNameCtrl.text.trim(),
        compressionLevel: ctrl.wizardCompression,
        encrypt: ctrl.wizardEncrypt,
        password: _passCtrl.text,
      );
      return;
    }

    // Disk/Partition block-level backup
    if (_selectedRawPartKeys.isEmpty) {
      ctrl.showToast(
          'Select at least one disk or partition to create a block-level image.',
          isError: true);
      return;
    }
    final byDisk = <int, List<int>>{};
    for (final key in _selectedRawPartKeys) {
      final parts = key.split(':');
      if (parts.length == 2) {
        final dNum = int.tryParse(parts[0]) ?? 0;
        final pNum = int.tryParse(parts[1]) ?? 0;
        byDisk.putIfAbsent(dNum, () => []).add(pNum);
      }
    }
    final targetDisk = byDisk.keys.first;
    final selectedParts = byDisk[targetDisk] ?? const [];
    ctrl.startSystemImageBackup(
      mode: 'partition',
      diskNumber: targetDisk,
      partitionNumbers: selectedParts,
      outputPath: outPath,
      profileName: _profileNameCtrl.text.trim(),
      compressionLevel: ctrl.wizardCompression,
      encrypt: ctrl.wizardEncrypt,
      password: _passCtrl.text,
    );
  }

  Widget _buildModeSelector(AppPalette pal) {
    return Row(
      children: [
        Expanded(
          child: _BackupModeCard(
            key: const Key('backup_mode_system'),
            icon: Icons.laptop_windows_rounded,
            title: 'System Backup',
            subtitle: 'Back up currently running Windows to an image file',
            selected: _mode == _BackupWizardMode.system,
            accentColor: pal.accent,
            pal: pal,
            onTap: () => _selectMode(_BackupWizardMode.system),
          ),
        ),
        const SizedBox(width: 12),
        Expanded(
          child: _BackupModeCard(
            key: const Key('backup_mode_disk'),
            icon: Icons.storage_rounded,
            title: 'Disk/Partition Backup',
            subtitle: 'Back up disks or partitions to an image file',
            selected: _mode == _BackupWizardMode.diskPartition,
            accentColor: pal.brandTeal,
            pal: pal,
            onTap: () => _selectMode(_BackupWizardMode.diskPartition),
          ),
        ),
        const SizedBox(width: 12),
        Expanded(
          child: _BackupModeCard(
            key: const Key('backup_mode_file'),
            icon: Icons.folder_copy_rounded,
            title: 'File Backup',
            subtitle: 'Back up files and folders to an image file',
            selected: _mode == _BackupWizardMode.file,
            accentColor: pal.success,
            pal: pal,
            onTap: () => _selectMode(_BackupWizardMode.file),
          ),
        ),
      ],
    );
  }

  Widget _buildSystemBackupSource(AppController ctrl, AppPalette pal) {
    final plan = ctrl.systemBackupPlan;
    final realParts = plan?.systemPartitions ?? const <SystemPartitionData>[];
    final sysDrives =
        ctrl.connectedDrives.where((d) => d.isSystemDrive).toList();
    final prog = ctrl.sysImgProgress;

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            Expanded(
              child: CardTitleRow(
                icon: Icons.laptop_windows_rounded,
                title: '1. Currently Running Windows (Auto-Selected)',
                accentColor: pal.accent,
                pal: pal,
              ),
            ),
            PillBadge(
              text: 'PDSYS01 + VSS',
              bgColor: pal.successSoft,
              textColor: pal.success,
            ),
          ],
        ),
        const SizedBox(height: 10),
        if (plan != null && plan.success)
          Padding(
            padding: const EdgeInsets.only(bottom: 10),
            child: Text(
              '${plan.osCaption}  •  Disk ${plan.osDisk.diskNumber} (${plan.osDisk.partitionStyle})  •  ${realParts.length} boot/OS partition(s)  •  ${formatBytes(plan.totalRawBytes)} raw',
              style: TextStyle(color: pal.textSecondary, fontSize: 12),
            ),
          ),
        Expanded(
          child: Container(
            padding: const EdgeInsets.all(14),
            decoration: BoxDecoration(
              color: pal.windowBg,
              borderRadius: BorderRadius.circular(9),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: ctrl.isLoadingSystemPlan
                ? Center(child: CircularProgressIndicator(color: pal.accent))
                : (realParts.isNotEmpty
                    ? ListView.separated(
                        itemCount: realParts.length,
                        separatorBuilder: (_, _) => const SizedBox(height: 8),
                        itemBuilder: (_, idx) {
                          final p = realParts[idx];
                          final usedPct = p.sizeBytes > 0
                              ? (p.usedBytes / p.sizeBytes).clamp(0.0, 1.0)
                              : 0.0;
                          return Container(
                            padding: const EdgeInsets.all(12),
                            decoration: BoxDecoration(
                              color: pal.cardBg,
                              borderRadius: BorderRadius.circular(10),
                              border: Border.all(
                                  color: pal.accent.withValues(alpha: 0.4)),
                            ),
                            child: Column(
                              crossAxisAlignment: CrossAxisAlignment.start,
                              children: [
                                Row(
                                  children: [
                                    Icon(Icons.verified_rounded,
                                        color: pal.success, size: 17),
                                    const SizedBox(width: 8),
                                    Expanded(
                                      child: Text(
                                        'Partition ${p.partitionNumber}: ${p.displayName}',
                                        style: TextStyle(
                                          color: pal.textPrimary,
                                          fontSize: 13,
                                          fontWeight: FontWeight.w700,
                                        ),
                                      ),
                                    ),
                                    PillBadge(
                                      text: p.role.toUpperCase(),
                                      bgColor: pal.accentSoft,
                                      textColor: pal.accent,
                                    ),
                                  ],
                                ),
                                const SizedBox(height: 8),
                                LinearProgressIndicator(
                                  value: usedPct,
                                  color: pal.accent,
                                  backgroundColor: pal.cardElevated,
                                  minHeight: 5,
                                  borderRadius: BorderRadius.circular(4),
                                ),
                                const SizedBox(height: 6),
                                Text(
                                  'Size: ${formatBytes(p.sizeBytes)}  •  Used: ${formatBytes(p.usedBytes)}  •  Offset: ${formatBytes(p.offsetBytes)}${p.isHidden ? "  •  Hidden/Boot" : ""}',
                                  style: TextStyle(
                                      color: pal.textSecondary, fontSize: 11.5),
                                ),
                              ],
                            ),
                          );
                        },
                      )
                    : (sysDrives.isEmpty
                        ? Center(
                            child: Text(
                              'Click Refresh to inspect Windows boot, EFI, MSR, OS, and Recovery partitions.',
                              style:
                                  TextStyle(color: pal.textMuted, fontSize: 13),
                            ),
                          )
                        : ListView.separated(
                            itemCount: sysDrives.length,
                            separatorBuilder: (_, _) =>
                                const SizedBox(height: 10),
                            itemBuilder: (_, idx) {
                              final d = sysDrives[idx];
                              return Container(
                                padding: const EdgeInsets.all(14),
                                decoration: BoxDecoration(
                                  color: pal.cardBg,
                                  borderRadius: BorderRadius.circular(10),
                                  border: Border.all(
                                      color:
                                          pal.accent.withValues(alpha: 0.45)),
                                ),
                                child: Text(
                                  '${d.driveLetter} ${d.volumeLabel.isEmpty ? "Windows OS" : d.volumeLabel} (${d.fileSystem}) — ${formatBytes(d.usedBytes)} / ${formatBytes(d.totalBytes)}',
                                  style: TextStyle(
                                    color: pal.textPrimary,
                                    fontSize: 13,
                                    fontWeight: FontWeight.w600,
                                  ),
                                ),
                              );
                            },
                          ))),
          ),
        ),
        if (prog.isRunning || prog.statusMessage.isNotEmpty) ...[
          const SizedBox(height: 10),
          _SystemImageProgressBar(
              prog: prog, pal: pal, onCancel: ctrl.cancelSystemImageJob),
        ],
        const SizedBox(height: 10),
        Row(
          children: [
            Expanded(
              child: Text(
                'Captures EFI, MSR, OS (via live VSS snapshot), Recovery, and GPT/MBR layout into a restorable .pdi image.',
                style: TextStyle(color: pal.textMuted, fontSize: 11.5),
              ),
            ),
            const SizedBox(width: 8),
            OutlinedButton.icon(
              style: secondaryBtnStyle(pal),
              onPressed: () {
                ctrl.rescanConnectedStorage();
                ctrl.loadSystemBackupPlan();
                _selectMode(_BackupWizardMode.system);
              },
              icon: const Icon(Icons.refresh_rounded, size: 16),
              label: const Text('Refresh'),
            ),
          ],
        ),
      ],
    );
  }

  Widget _buildDiskPartitionSource(AppController ctrl, AppPalette pal) {
    final rawDisks = ctrl.systemDisks;
    final prog = ctrl.sysImgProgress;

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        CardTitleRow(
          icon: Icons.storage_rounded,
          title: '1. Select Disks or Partitions to Backup',
          accentColor: pal.brandTeal,
          pal: pal,
        ),
        const SizedBox(height: 10),
        Wrap(
          spacing: 8,
          runSpacing: 6,
          children: [
            OutlinedButton(
              style: secondaryBtnStyle(pal),
              onPressed: () {
                setState(() {
                  _selectedRawPartKeys.clear();
                  for (final d in rawDisks) {
                    for (final p in d.partitions) {
                      _selectedRawPartKeys
                          .add('${d.diskNumber}:${p.partitionNumber}');
                    }
                  }
                });
              },
              child: const Text('Select All'),
            ),
            OutlinedButton(
              style: secondaryBtnStyle(pal),
              onPressed: () => setState(() => _selectedRawPartKeys.clear()),
              child: const Text('Clear All'),
            ),
            OutlinedButton(
              style: secondaryBtnStyle(pal),
              onPressed: ctrl.loadSystemDisks,
              child: const Text('Refresh'),
            ),
          ],
        ),
        const SizedBox(height: 10),
        Expanded(
          child: Container(
            padding: const EdgeInsets.all(10),
            decoration: BoxDecoration(
              color: pal.windowBg,
              borderRadius: BorderRadius.circular(9),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: ctrl.isLoadingSystemDisks
                ? Center(child: CircularProgressIndicator(color: pal.brandTeal))
                : (rawDisks.isEmpty
                    ? Center(
                        child: Text(
                          'Click Refresh to enumerate physical disks and partitions (including hidden EFI/Recovery).',
                          style: TextStyle(color: pal.textMuted, fontSize: 13),
                        ),
                      )
                    : ListView.separated(
                        itemCount: rawDisks.length,
                        separatorBuilder: (_, _) => const SizedBox(height: 10),
                        itemBuilder: (_, idx) {
                          final d = rawDisks[idx];
                          final allChecked = d.partitions.isNotEmpty &&
                              d.partitions.every((p) => _selectedRawPartKeys
                                  .contains(
                                      '${d.diskNumber}:${p.partitionNumber}'));
                          return Container(
                            padding: const EdgeInsets.all(12),
                            decoration: BoxDecoration(
                              color: pal.cardBg,
                              borderRadius: BorderRadius.circular(10),
                              border: Border.all(color: pal.borderSubtle),
                            ),
                            child: Column(
                              crossAxisAlignment: CrossAxisAlignment.start,
                              children: [
                                Row(
                                  children: [
                                    Checkbox(
                                      value: allChecked,
                                      activeColor: pal.brandTeal,
                                      onChanged: (v) {
                                        setState(() {
                                          for (final p in d.partitions) {
                                            final k =
                                                '${d.diskNumber}:${p.partitionNumber}';
                                            if (v == true) {
                                              _selectedRawPartKeys.add(k);
                                            } else {
                                              _selectedRawPartKeys.remove(k);
                                            }
                                          }
                                        });
                                      },
                                    ),
                                    Expanded(
                                      child: Text(
                                        'Disk ${d.diskNumber}: ${d.friendlyName} (${d.partitionStyle} • ${formatBytes(d.sizeBytes)})',
                                        overflow: TextOverflow.ellipsis,
                                        style: TextStyle(
                                          color: pal.textPrimary,
                                          fontSize: 13,
                                          fontWeight: FontWeight.w700,
                                        ),
                                      ),
                                    ),
                                    if (d.isSystemDisk || d.isBootDisk)
                                      PillBadge(
                                        text: 'OS DISK',
                                        bgColor: pal.accentSoft,
                                        textColor: pal.accent,
                                      ),
                                  ],
                                ),
                                for (final p in d.partitions)
                                  CheckboxListTile(
                                    dense: true,
                                    contentPadding:
                                        const EdgeInsets.only(left: 24),
                                    activeColor: pal.brandTeal,
                                    value: _selectedRawPartKeys.contains(
                                        '${d.diskNumber}:${p.partitionNumber}'),
                                    onChanged: (v) {
                                      setState(() {
                                        final k =
                                            '${d.diskNumber}:${p.partitionNumber}';
                                        if (v == true) {
                                          _selectedRawPartKeys.add(k);
                                        } else {
                                          _selectedRawPartKeys.remove(k);
                                        }
                                      });
                                    },
                                    title: Text(
                                      'Part ${p.partitionNumber}: ${p.displayName}',
                                      style: TextStyle(
                                          color: pal.textPrimary,
                                          fontSize: 12.5),
                                    ),
                                    subtitle: Text(
                                      '${p.role} • ${formatBytes(p.sizeBytes)} total${p.usedBytes > 0 ? " • ${formatBytes(p.usedBytes)} used" : ""}',
                                      style: TextStyle(
                                          color: pal.textMuted, fontSize: 11),
                                    ),
                                  ),
                              ],
                            ),
                          );
                        },
                      )),
          ),
        ),
        if (prog.isRunning || prog.statusMessage.isNotEmpty) ...[
          const SizedBox(height: 10),
          _SystemImageProgressBar(
              prog: prog, pal: pal, onCancel: ctrl.cancelSystemImageJob),
        ],
      ],
    );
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
                'Choose System Backup, Disk/Partition Backup, or File Backup — clean, fast, and flexible.',
            accentColor: pal.accent,
            pal: pal,
          ),
          _buildModeSelector(pal),
          const SizedBox(height: 14),
          Expanded(
            child: Row(
              crossAxisAlignment: CrossAxisAlignment.stretch,
              children: [
                // Left Column: Mode-specific source selector
                Expanded(
                  child: Container(
                    padding: const EdgeInsets.all(18),
                    decoration: BoxDecoration(
                      color: pal.cardBg,
                      borderRadius: BorderRadius.circular(12),
                      border: Border.all(color: pal.borderSubtle),
                    ),
                    child: _mode == _BackupWizardMode.system
                        ? _buildSystemBackupSource(ctrl, pal)
                        : (_mode == _BackupWizardMode.diskPartition
                            ? _buildDiskPartitionSource(ctrl, pal)
                            : Column(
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
                    )),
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
                  onPressed: ctrl.sysImgProgress.isRunning
                      ? null
                      : () => _startBackupForMode(ctrl),
                  icon: const Icon(Icons.play_arrow_rounded, size: 20),
                  label: Text(_mode == _BackupWizardMode.system
                      ? 'START SYSTEM BACKUP'
                      : (_mode == _BackupWizardMode.diskPartition
                          ? 'START DISK BACKUP'
                          : 'START BACKUP NOW')),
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

class _BackupModeCard extends StatefulWidget {
  final IconData icon;
  final String title;
  final String subtitle;
  final bool selected;
  final Color accentColor;
  final AppPalette pal;
  final VoidCallback onTap;

  const _BackupModeCard({
    super.key,
    required this.icon,
    required this.title,
    required this.subtitle,
    required this.selected,
    required this.accentColor,
    required this.pal,
    required this.onTap,
  });

  @override
  State<_BackupModeCard> createState() => _BackupModeCardState();
}

class _BackupModeCardState extends State<_BackupModeCard> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final pal = widget.pal;
    final active = widget.selected;
    return MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: AnimatedScale(
        scale: _hovered && !active ? 1.01 : 1.0,
        duration: const Duration(milliseconds: 140),
        curve: Curves.easeOutCubic,
        child: Material(
          color: Colors.transparent,
          child: InkWell(
            borderRadius: BorderRadius.circular(12),
            onTap: widget.onTap,
            child: AnimatedContainer(
              duration: const Duration(milliseconds: 160),
              curve: Curves.easeOutCubic,
              padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 14),
              decoration: BoxDecoration(
                color: active
                    ? widget.accentColor.withValues(alpha: 0.12)
                    : (_hovered ? pal.cardElevated : pal.cardBg),
                borderRadius: BorderRadius.circular(12),
                border: Border.all(
                  color: active
                      ? widget.accentColor.withValues(alpha: 0.75)
                      : (_hovered
                          ? widget.accentColor.withValues(alpha: 0.4)
                          : pal.borderSubtle),
                  width: active ? 1.6 : 1,
                ),
              ),
              child: Column(
                mainAxisSize: MainAxisSize.min,
                children: [
                  Row(
                    mainAxisAlignment: MainAxisAlignment.center,
                    children: [
                      Icon(
                        widget.icon,
                        size: 18,
                        color: active ? widget.accentColor : pal.textSecondary,
                      ),
                      const SizedBox(width: 8),
                      Flexible(
                        child: Text(
                          widget.title,
                          maxLines: 1,
                          overflow: TextOverflow.ellipsis,
                          style: TextStyle(
                            color: active
                                ? pal.textPrimary
                                : pal.textPrimary.withValues(alpha: 0.9),
                            fontSize: 14,
                            fontWeight: FontWeight.w700,
                          ),
                        ),
                      ),
                    ],
                  ),
                  const SizedBox(height: 5),
                  Text(
                    widget.subtitle,
                    textAlign: TextAlign.center,
                    maxLines: 2,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      color: active ? pal.textPrimary : pal.textMuted,
                      fontSize: 12,
                      height: 1.3,
                    ),
                  ),
                ],
              ),
            ),
          ),
        ),
      ),
    );
  }
}

class _SystemImageProgressBar extends StatelessWidget {
  final SystemImageProgressData prog;
  final AppPalette pal;
  final VoidCallback onCancel;

  const _SystemImageProgressBar({
    required this.prog,
    required this.pal,
    required this.onCancel,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(10),
      decoration: BoxDecoration(
        color: pal.cardElevated,
        borderRadius: BorderRadius.circular(8),
        border: Border.all(
            color: (prog.isFinished && !prog.isSuccess
                    ? pal.danger
                    : pal.accent)
                .withValues(alpha: 0.45)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                child: Text(
                  prog.statusMessage.isNotEmpty
                      ? prog.statusMessage
                      : '${prog.operationName} (${(prog.percent * 100).toStringAsFixed(1)}%)',
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontSize: 12,
                    fontWeight: FontWeight.w600,
                  ),
                ),
              ),
              if (prog.isRunning)
                TextButton(
                  onPressed: onCancel,
                  child: const Text('Cancel'),
                ),
            ],
          ),
          const SizedBox(height: 6),
          LinearProgressIndicator(
            value: prog.percent.clamp(0.0, 1.0),
            color: prog.isFinished && !prog.isSuccess ? pal.danger : pal.accent,
            backgroundColor: pal.windowBg,
          ),
          const SizedBox(height: 4),
          Text(
            '${(prog.percent * 100).toStringAsFixed(1)}%  •  Read: ${formatBytes(prog.bytesRead)}  •  Stored: ${formatBytes(prog.bytesWritten)}  •  Zero-skipped: ${formatBytes(prog.skippedZeroBytes)}  •  ${prog.speedMBs.toStringAsFixed(1)} MB/s',
            style: TextStyle(color: pal.textMuted, fontSize: 11),
          ),
        ],
      ),
    );
  }
}
