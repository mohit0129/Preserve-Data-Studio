import 'package:flutter/material.dart';
import '../../l10n/localization.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

class RestoreStudioView extends StatefulWidget {
  final AppController controller;
  const RestoreStudioView({super.key, required this.controller});

  @override
  State<RestoreStudioView> createState() => _RestoreStudioViewState();
}

class _RestoreStudioViewState extends State<RestoreStudioView> {
  late final TextEditingController _archiveCtrl;
  late final TextEditingController _destCtrl;
  late final TextEditingController _passCtrl;
  int _selectedTargetDisk = -1;
  int _selectedSourcePartition = -1; // -1 = full disk bare-metal restore
  String _selectedTargetPartitionDrive = '';
  bool _repairBootWithBcdboot = true;

  @override
  void initState() {
    super.initState();
    final c = widget.controller;
    _archiveCtrl = TextEditingController(text: c.restoreArchivePath);
    _destCtrl = TextEditingController(text: c.restoreDestDir);
    _passCtrl = TextEditingController(text: c.restorePassword);
  }

  @override
  void didUpdateWidget(covariant RestoreStudioView oldWidget) {
    super.didUpdateWidget(oldWidget);
    final c = widget.controller;
    if (_archiveCtrl.text != c.restoreArchivePath) {
      _archiveCtrl.text = c.restoreArchivePath;
    }
    if (_destCtrl.text != c.restoreDestDir) {
      _destCtrl.text = c.restoreDestDir;
    }
    if (_passCtrl.text != c.restorePassword) {
      _passCtrl.text = c.restorePassword;
    }
  }

  @override
  void dispose() {
    _archiveCtrl.dispose();
    _destCtrl.dispose();
    _passCtrl.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final ctrl = widget.controller;
    final pal = ctrl.palette;
    final l10n = Localization.instance;
    final manifest = ctrl.loadedRestoreManifest;
    final sysManifest = ctrl.loadedSystemImageManifest;
    final selStats = ctrl.countSelectedRestoreFiles();

    return Padding(
      padding: const EdgeInsets.fromLTRB(24, 20, 24, 20),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          PageHeader(
            title: l10n.tr('REST_TITLE'),
            subtitle: l10n.tr('REST_SUBTITLE'),
            accentColor: pal.success,
            pal: pal,
          ),

          // Top: Archive Loader Card
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 14),
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(12),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: Row(
              children: [
                Text(
                  'Archive File:',
                  style: TextStyle(
                      color: pal.textSecondary,
                      fontSize: 13,
                      fontWeight: FontWeight.w500),
                ),
                const SizedBox(width: 12),
                Expanded(
                  child: TextField(
                    controller: _archiveCtrl,
                    onChanged: (v) => ctrl.setRestoreArchivePath(v),
                    decoration: const InputDecoration(
                        hintText: 'Select a .pdi, .zip, or .pvault archive...'),
                  ),
                ),
                if (ctrl.restoreArchiveIsEncrypted) ...[
                  const SizedBox(width: 8),
                  SizedBox(
                    width: 200,
                    child: TextField(
                      key: const Key('restore_password_field'),
                      controller: _passCtrl,
                      obscureText: true,
                      onChanged: (v) => ctrl.restorePassword = v,
                      onSubmitted: (_) => ctrl.loadRestoreManifest(),
                      decoration: const InputDecoration(
                          hintText: 'Password required'),
                    ),
                  ),
                ],
                const SizedBox(width: 8),
                OutlinedButton.icon(
                  style: secondaryBtnStyle(pal),
                  onPressed: () {
                    final chosen =
                        ctrl.pickSingleArchive('Select Backup File to Restore');
                    if (chosen != null) {
                      _archiveCtrl.text = chosen;
                      ctrl.setRestoreArchivePath(chosen);
                      ctrl.loadRestoreManifest();
                    }
                  },
                  icon: const Icon(Icons.folder_open_rounded, size: 16),
                  label: Text(l10n.tr('WIZ_BROWSE')),
                ),
                const SizedBox(width: 8),
                ElevatedButton.icon(
                  style: primaryBtnStyle(pal),
                  onPressed: ctrl.isLoadingManifest
                      ? null
                      : () => ctrl.loadRestoreManifest(),
                  icon: const Icon(Icons.search_rounded, size: 17),
                  label: Text(
                      ctrl.isLoadingManifest ? 'Loading...' : 'Load Archive'),
                ),
              ],
            ),
          ),
          const SizedBox(height: 12),

          if (sysManifest != null) ...[
            Expanded(
              child: _buildSystemImageRestorePanel(ctrl, pal, sysManifest),
            ),
          ] else if (manifest != null) ...[
            // Snapshot Banner
            Container(
              padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 12),
              decoration: BoxDecoration(
                color: pal.cardHighlight,
                borderRadius: BorderRadius.circular(10),
                border: Border.all(color: pal.accent.withValues(alpha: 0.35)),
              ),
              child: Row(
                children: [
                  Expanded(
                    flex: 4,
                    child: Row(
                      children: [
                        Icon(Icons.verified_user_rounded,
                            size: 17, color: pal.accent),
                        const SizedBox(width: 8),
                        Flexible(
                          child: Text(
                            'Snapshot: ${manifest.backupId}',
                            overflow: TextOverflow.ellipsis,
                            style: TextStyle(
                              color: pal.accent,
                              fontSize: 13,
                              fontWeight: FontWeight.w600,
                            ),
                          ),
                        ),
                      ],
                    ),
                  ),
                  Expanded(
                    flex: 3,
                    child: Text(
                      'Created: ${manifest.timestampIso}',
                      style: TextStyle(color: pal.textSecondary, fontSize: 13),
                    ),
                  ),
                  Expanded(
                    flex: 3,
                    child: Text(
                      'Total: ${manifest.fileCount} files (${formatBytes(manifest.totalOriginalBytes)})',
                      textAlign: TextAlign.right,
                      style: TextStyle(
                        color: pal.textPrimary,
                        fontSize: 13,
                        fontWeight: FontWeight.w600,
                      ),
                    ),
                  ),
                ],
              ),
            ),
            const SizedBox(height: 12),

            // 2-Column Interactive Tree & Restore Policies
            Expanded(
              child: Row(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  Expanded(
                    flex: 56,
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
                          Row(
                            children: [
                              Expanded(
                                child: Text(
                                  'Select Items to Restore:',
                                  style: TextStyle(
                                    color: pal.textPrimary,
                                    fontSize: 14.5,
                                    fontWeight: FontWeight.w700,
                                  ),
                                ),
                              ),
                              OutlinedButton(
                                style: secondaryBtnStyle(pal),
                                onPressed: () => ctrl.setRestoreTreeSelection(
                                    manifest.rootNode, true),
                                child: const Text('Select All'),
                              ),
                              const SizedBox(width: 6),
                              OutlinedButton(
                                style: secondaryBtnStyle(pal),
                                onPressed: () => ctrl.setRestoreTreeSelection(
                                    manifest.rootNode, false),
                                child: const Text('Deselect All'),
                              ),
                            ],
                          ),
                          const SizedBox(height: 10),
                          Divider(height: 1, color: pal.borderSubtle),
                          const SizedBox(height: 8),
                          Expanded(
                            child: ListView(
                              children: _buildRestoreTree(
                                  manifest.rootNode.children, 0, ctrl),
                            ),
                          ),
                        ],
                      ),
                    ),
                  ),
                  const SizedBox(width: 14),
                  Expanded(
                    flex: 44,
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
                              icon: Icons.restore_rounded,
                              title: 'Restore Policies',
                              accentColor: pal.accent,
                              pal: pal,
                            ),
                            const SizedBox(height: 12),
                            InkWell(
                              borderRadius: BorderRadius.circular(6),
                              onTap: () => setState(() =>
                                  ctrl.restoreToOriginal =
                                      !ctrl.restoreToOriginal),
                              child: Row(
                                children: [
                                  Checkbox(
                                    value: ctrl.restoreToOriginal,
                                    onChanged: (v) => setState(() =>
                                        ctrl.restoreToOriginal = v ?? false),
                                  ),
                                  const SizedBox(width: 4),
                                  Expanded(
                                    child: Text(
                                      'Restore to original file locations',
                                      style: TextStyle(
                                          color: pal.textPrimary, fontSize: 13),
                                    ),
                                  ),
                                ],
                              ),
                            ),
                            const SizedBox(height: 10),
                            Text(
                              ctrl.restoreToOriginal
                                  ? 'Original File Location(s):'
                                  : 'Custom Destination Directory:',
                              style: TextStyle(
                                  color: pal.textSecondary, fontSize: 12.5),
                            ),
                            const SizedBox(height: 5),
                            Row(
                              children: [
                                Expanded(
                                  child: ctrl.restoreToOriginal
                                      ? TextFormField(
                                          key: ValueKey(
                                              'restore_orig_dest_${manifest.backupId}'),
                                          readOnly: true,
                                          initialValue:
                                              manifest.sourceRoots.isNotEmpty
                                                  ? manifest.sourceRoots
                                                      .join('; ')
                                                  : 'Original locations from archive manifest',
                                          style: TextStyle(
                                              color: pal.textSecondary,
                                              fontSize: 13),
                                        )
                                      : TextField(
                                          key: const Key(
                                              'restore_custom_dest_field'),
                                          controller: _destCtrl,
                                          onChanged: (v) {
                                            ctrl.restoreDestDir = v;
                                            ctrl.setDefaultDestination(v);
                                          },
                                        ),
                                ),
                                if (!ctrl.restoreToOriginal) ...[
                                  const SizedBox(width: 8),
                                  OutlinedButton.icon(
                                    key: const Key('restore_dest_browse_btn'),
                                    style: secondaryBtnStyle(pal),
                                    onPressed: () {
                                      final chosen = ctrl.pickFolder(
                                          'Select Restore Destination Directory');
                                      if (chosen.isNotEmpty) {
                                        _destCtrl.text = chosen;
                                        ctrl.restoreDestDir = chosen;
                                        ctrl.setDefaultDestination(chosen);
                                      }
                                    },
                                    icon: const Icon(Icons.folder_open_rounded,
                                        size: 16),
                                    label: Text(l10n.tr('WIZ_BROWSE')),
                                  ),
                                ],
                              ],
                            ),
                            const SizedBox(height: 14),
                            Divider(height: 1, color: pal.borderSubtle),
                            const SizedBox(height: 12),
                            Text('Collision Resolution (Existing Files):',
                                style: TextStyle(
                                    color: pal.textSecondary, fontSize: 12.5)),
                            const SizedBox(height: 4),
                            RadioGroup<int>(
                              groupValue: ctrl.restoreConflictPolicy,
                              onChanged: (v) {
                                if (v != null) {
                                  setState(
                                      () => ctrl.restoreConflictPolicy = v);
                                }
                              },
                              child: Column(
                                children: [
                                  _ConflictRadio(
                                      value: 0,
                                      label: 'Overwrite Existing',
                                      pal: pal),
                                  _ConflictRadio(
                                      value: 1,
                                      label: 'Skip Existing',
                                      pal: pal),
                                  _ConflictRadio(
                                      value: 2,
                                      label: 'Keep Both (Timestamped rename)',
                                      pal: pal),
                                ],
                              ),
                            ),
                            const SizedBox(height: 10),
                            InkWell(
                              borderRadius: BorderRadius.circular(6),
                              onTap: () => setState(() =>
                                  ctrl.restoreVerifyHash =
                                      !ctrl.restoreVerifyHash),
                              child: Row(
                                children: [
                                  Checkbox(
                                    value: ctrl.restoreVerifyHash,
                                    onChanged: (v) => setState(() =>
                                        ctrl.restoreVerifyHash = v ?? true),
                                  ),
                                  const SizedBox(width: 4),
                                  Expanded(
                                    child: Text(
                                      l10n.tr('REST_VERIFY_LABEL'),
                                      style: TextStyle(
                                          color: pal.textPrimary, fontSize: 13),
                                    ),
                                  ),
                                ],
                              ),
                            ),
                            if (manifest.isEncrypted) ...[
                              const SizedBox(height: 10),
                              Row(
                                children: [
                                  Icon(Icons.lock_rounded,
                                      size: 14, color: pal.warning),
                                  const SizedBox(width: 6),
                                  Expanded(
                                    child: Text(
                                      'Encrypted archive — using password from loader bar above.',
                                      style: TextStyle(
                                          color: pal.textSecondary,
                                          fontSize: 12),
                                    ),
                                  ),
                                ],
                              ),
                            ],
                            const SizedBox(height: 16),
                            Divider(height: 1, color: pal.borderSubtle),
                            const SizedBox(height: 14),
                            SizedBox(
                              width: double.infinity,
                              height: 42,
                              child: ElevatedButton.icon(
                                style: primaryBtnStyle(pal),
                                onPressed: ctrl.startRestoreJob,
                                icon:
                                    const Icon(Icons.restore_rounded, size: 18),
                                label: Text(
                                  'RESTORE SELECTED (${selStats.count} files, ${formatBytes(selStats.bytes)})',
                                ),
                              ),
                            ),
                          ],
                        ),
                      ),
                    ),
                  ),
                ],
              ),
            ),
          ] else
            EmptyStateCard(
              icon: Icons.restore_rounded,
              title: 'No Backup Image Loaded',
              subtitle:
                  "Load a .pdi, .zip, or .pvault archive above to explore snapshots, inspect files, and start recovery.",
              pal: pal,
            ),
        ],
      ),
    );
  }

  List<Widget> _buildRestoreTree(
      List<FileTreeNode> nodes, int depth, AppController ctrl) {
    final pal = ctrl.palette;
    final widgets = <Widget>[];
    for (final node in nodes) {
      widgets.add(
        InkWell(
          borderRadius: BorderRadius.circular(6),
          onTap: node.isFolder
              ? () => setState(() => node.isExpanded = !node.isExpanded)
              : () => ctrl.setRestoreTreeSelection(node, !node.isSelected),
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
                        ctrl.setRestoreTreeSelection(node, v ?? false),
                  ),
                ),
                if (node.isFolder)
                  Icon(
                    node.isExpanded
                        ? Icons.keyboard_arrow_down_rounded
                        : Icons.keyboard_arrow_right_rounded,
                    size: 18,
                    color: pal.textSecondary,
                  )
                else
                  const SizedBox(width: 18),
                const SizedBox(width: 4),
                Icon(
                  node.isFolder
                      ? Icons.folder_rounded
                      : Icons.insert_drive_file_rounded,
                  size: 16,
                  color: node.isFolder ? pal.warning : pal.textSecondary,
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: Text(
                    node.name,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(color: pal.textPrimary, fontSize: 13),
                  ),
                ),
                if (!node.isFolder)
                  Text(
                    formatBytes(node.sizeBytes),
                    style: TextStyle(color: pal.textMuted, fontSize: 11.5),
                  ),
              ],
            ),
          ),
        ),
      );
      if (node.isFolder && node.isExpanded) {
        widgets.addAll(_buildRestoreTree(node.children, depth + 1, ctrl));
      }
    }
    return widgets;
  }

  Widget _buildSystemImageRestorePanel(
    AppController ctrl,
    AppPalette pal,
    SystemImageManifestData sys,
  ) {
    final disks = ctrl.systemDisks;
    if (_selectedTargetDisk < 0 && disks.isNotEmpty) {
      final nonOs = disks.where((d) => !d.isSystemDisk && !d.isBootDisk);
      _selectedTargetDisk =
          nonOs.isNotEmpty ? nonOs.first.diskNumber : disks.first.diskNumber;
    }
    final partDrives = ctrl.connectedDrives
        .where((d) => d.isReady && d.driveLetter.isNotEmpty)
        .map((d) => d.driveLetter)
        .toList();
    if (_selectedTargetPartitionDrive.isEmpty && partDrives.isNotEmpty) {
      final nonSys = ctrl.connectedDrives
          .where((d) => d.isReady && !d.isSystemDrive && d.driveLetter.isNotEmpty);
      _selectedTargetPartitionDrive =
          nonSys.isNotEmpty ? nonSys.first.driveLetter : partDrives.first;
    }
    final canStartSysRestore = _selectedSourcePartition < 0
        ? _selectedTargetDisk >= 0
        : _selectedTargetPartitionDrive.isNotEmpty;
    final prog = ctrl.sysImgProgress;

    return Column(
      crossAxisAlignment: CrossAxisAlignment.stretch,
      children: [
        Container(
          padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 12),
          decoration: BoxDecoration(
            color: pal.cardHighlight,
            borderRadius: BorderRadius.circular(10),
            border: Border.all(color: pal.accent.withValues(alpha: 0.35)),
          ),
          child: Wrap(
            spacing: 16,
            runSpacing: 6,
            crossAxisAlignment: WrapCrossAlignment.center,
            children: [
              PillBadge(
                text: 'PDSYS01 ${sys.backupMode.toUpperCase()}',
                bgColor: pal.accentSoft,
                textColor: pal.accent,
              ),
              if (sys.hasVssSnapshot)
                PillBadge(
                  text: 'VSS CONSISTENT',
                  bgColor: pal.successSoft,
                  textColor: pal.success,
                ),
              if (sys.isEncrypted)
                PillBadge(
                  text: 'AES-256 ENCRYPTED',
                  bgColor: pal.warningSoft,
                  textColor: pal.warning,
                ),
              Text(
                '${sys.osCaption}  •  ${sys.sourceDiskStyle}  •  ${sys.blockCount} blocks  •  Raw: ${formatBytes(sys.totalRawBytes)}  •  Stored: ${formatBytes(sys.totalStoredBytes)}',
                style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
              ),
            ],
          ),
        ),
        const SizedBox(height: 12),
        Expanded(
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Expanded(
                flex: 55,
                child: Container(
                  padding: const EdgeInsets.all(16),
                  decoration: BoxDecoration(
                    color: pal.cardBg,
                    borderRadius: BorderRadius.circular(12),
                    border: Border.all(color: pal.borderSubtle),
                  ),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                        'Captured Partitions (${sys.partitions.length}):',
                        style: TextStyle(
                          color: pal.textPrimary,
                          fontSize: 14.5,
                          fontWeight: FontWeight.w700,
                        ),
                      ),
                      const SizedBox(height: 10),
                      Expanded(
                        child: ListView.separated(
                          itemCount: sys.partitions.length,
                          separatorBuilder: (_, _) => const SizedBox(height: 8),
                          itemBuilder: (_, idx) {
                            final p = sys.partitions[idx];
                            final selected = _selectedSourcePartition == idx;
                            return Material(
                              color: Colors.transparent,
                              child: ListTile(
                                selected: selected,
                                shape: RoundedRectangleBorder(
                                  borderRadius: BorderRadius.circular(8),
                                  side: BorderSide(
                                    color: selected
                                        ? pal.accent
                                        : pal.borderSubtle,
                                  ),
                                ),
                                tileColor: pal.windowBg,
                                leading: PillBadge(
                                  text: p.role.toUpperCase(),
                                  bgColor: pal.accentSoft,
                                  textColor: pal.accent,
                                ),
                                title: Text(
                                  'Part ${p.partitionNumber}: ${p.displayName}',
                                  style: TextStyle(
                                      color: pal.textPrimary,
                                      fontSize: 13,
                                      fontWeight: FontWeight.w600),
                                ),
                                subtitle: Text(
                                  'Size: ${formatBytes(p.sizeBytes)} • Offset: ${formatBytes(p.offsetBytes)}',
                                  style: TextStyle(
                                      color: pal.textMuted, fontSize: 11.5),
                                ),
                                onTap: () => setState(() =>
                                    _selectedSourcePartition =
                                        selected ? -1 : idx),
                              ),
                            );
                          },
                        ),
                      ),
                      const SizedBox(height: 8),
                      Text(
                        _selectedSourcePartition < 0
                            ? 'Mode: Full Disk Bare-Metal Restore (all partitions + GPT/MBR layout).'
                            : 'Mode: Single Partition Restore (click again to restore full disk).',
                        style: TextStyle(color: pal.textMuted, fontSize: 12),
                      ),
                    ],
                  ),
                ),
              ),
              const SizedBox(width: 14),
              Expanded(
                flex: 45,
                child: Container(
                  padding: const EdgeInsets.all(16),
                  decoration: BoxDecoration(
                    color: pal.cardBg,
                    borderRadius: BorderRadius.circular(12),
                    border: Border.all(color: pal.borderSubtle),
                  ),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                        'Restore Target & Safety:',
                        style: TextStyle(
                          color: pal.textPrimary,
                          fontSize: 14.5,
                          fontWeight: FontWeight.w700,
                        ),
                      ),
                      const SizedBox(height: 12),
                      DropdownButtonFormField<int>(
                        isExpanded: true,
                        initialValue: disks.any(
                                (d) => d.diskNumber == _selectedTargetDisk)
                            ? _selectedTargetDisk
                            : null,
                        dropdownColor: pal.popupBg,
                        decoration:
                            const InputDecoration(labelText: 'Target Disk'),
                        items: disks
                            .map((d) => DropdownMenuItem(
                                  value: d.diskNumber,
                                  child: Text(
                                    'Disk ${d.diskNumber}: ${d.friendlyName} (${formatBytes(d.sizeBytes)})${(d.isBootDisk || d.isSystemDisk) ? " [LIVE OS]" : ""}',
                                    overflow: TextOverflow.ellipsis,
                                  ),
                                ))
                            .toList(),
                        onChanged: (v) {
                          if (v != null) {
                            setState(() => _selectedTargetDisk = v);
                          }
                        },
                      ),
                      const SizedBox(height: 10),
                      if (_selectedSourcePartition >= 0) ...[
                        DropdownButtonFormField<String>(
                          key: const Key('restore_target_partition_dropdown'),
                          isExpanded: true,
                          initialValue:
                              partDrives.contains(_selectedTargetPartitionDrive)
                                  ? _selectedTargetPartitionDrive
                                  : null,
                          dropdownColor: pal.popupBg,
                          decoration: const InputDecoration(
                              labelText: 'Target Partition Drive Letter'),
                          items: ctrl.connectedDrives
                              .where((d) => d.isReady && d.driveLetter.isNotEmpty)
                              .map((d) => DropdownMenuItem(
                                    value: d.driveLetter,
                                    child: Text(
                                      '${d.driveLetter} ${d.volumeLabel} (${formatBytes(d.totalBytes)})${d.isSystemDrive ? " [LIVE OS]" : ""}',
                                      overflow: TextOverflow.ellipsis,
                                    ),
                                  ))
                              .toList(),
                          onChanged: (v) {
                            if (v != null) {
                              setState(
                                  () => _selectedTargetPartitionDrive = v);
                            }
                          },
                        ),
                        const SizedBox(height: 10),
                      ],
                      Material(
                        color: Colors.transparent,
                        child: SwitchListTile(
                          dense: true,
                          contentPadding: EdgeInsets.zero,
                          value: _repairBootWithBcdboot,
                          onChanged: (v) =>
                              setState(() => _repairBootWithBcdboot = v),
                          title: Text(
                            'Refresh disk layout & repair boot records after restore',
                            style: TextStyle(
                                color: pal.textPrimary, fontSize: 12.5),
                          ),
                        ),
                      ),
                      const SizedBox(height: 8),
                      Text(
                        'Safety Lock: Overwriting the currently running Windows OS disk is blocked outside WinPE. Boot from Emergency Disk / WinPE USB for bare-metal restore.',
                        style: TextStyle(color: pal.warning, fontSize: 12),
                      ),
                      if (prog.isRunning || prog.statusMessage.isNotEmpty) ...[
                        const SizedBox(height: 12),
                        LinearProgressIndicator(
                          value: prog.percent.clamp(0.0, 1.0),
                          color: prog.isFinished && !prog.isSuccess
                              ? pal.danger
                              : pal.success,
                          backgroundColor: pal.windowBg,
                        ),
                        const SizedBox(height: 6),
                        Text(
                          prog.statusMessage,
                          style: TextStyle(
                              color: pal.textSecondary, fontSize: 12),
                        ),
                      ],
                      const Spacer(),
                      SizedBox(
                        width: double.infinity,
                        height: 42,
                        child: ElevatedButton.icon(
                          style: successBtnStyle(pal),
                          onPressed: (prog.isRunning || !canStartSysRestore)
                              ? null
                              : () {
                                  ctrl.startSystemImageRestore(
                                    imagePath: _archiveCtrl.text.trim(),
                                    password: _passCtrl.text,
                                    targetDiskNumber: _selectedTargetDisk,
                                    sourcePartitionIndex:
                                        _selectedSourcePartition,
                                    targetPartitionDrive:
                                        _selectedSourcePartition >= 0
                                            ? _selectedTargetPartitionDrive
                                            : '',
                                    repairBootWithBcdboot:
                                        _repairBootWithBcdboot,
                                  );
                                },
                          icon: const Icon(Icons.restore_rounded, size: 18),
                          label: Text(_selectedSourcePartition < 0
                              ? 'RESTORE FULL SYSTEM IMAGE'
                              : 'RESTORE SELECTED PARTITION'),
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
    );
  }
}

class _ConflictRadio extends StatelessWidget {
  final int value;
  final String label;
  final AppPalette pal;

  const _ConflictRadio({
    required this.value,
    required this.label,
    required this.pal,
  });

  @override
  Widget build(BuildContext context) {
    return InkWell(
      borderRadius: BorderRadius.circular(6),
      onTap: () => RadioGroup.maybeOf<int>(context)?.onChanged(value),
      child: Row(
        children: [
          Radio<int>(
            value: value,
            materialTapTargetSize: MaterialTapTargetSize.shrinkWrap,
          ),
          Expanded(
            child: Text(label,
                style: TextStyle(color: pal.textPrimary, fontSize: 13)),
          ),
        ],
      ),
    );
  }
}
