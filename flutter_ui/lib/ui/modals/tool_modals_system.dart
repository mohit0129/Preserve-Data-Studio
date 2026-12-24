import 'dart:async';
import 'package:flutter/material.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';
import 'tool_modal_shared.dart';

// =============================================================================
// 7. ADD BOOT MENU (Windows BCD Inspector & Recovery Entry Manager)
// =============================================================================
class AddBootMenuDialog extends StatefulWidget {
  final AppController controller;
  const AddBootMenuDialog({super.key, required this.controller});

  @override
  State<AddBootMenuDialog> createState() => _AddBootMenuDialogState();
}

class _AddBootMenuDialogState extends State<AddBootMenuDialog> {
  final TextEditingController _titleCtrl =
      TextEditingController(text: 'Preserve Data Studio Recovery');
  int _timeoutSec = 10;
  bool _loading = true;
  bool _busy = false;
  BootMenuStatusData _status = const BootMenuStatusData();
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    _scan(false);
  }

  @override
  void dispose() {
    _titleCtrl.dispose();
    super.dispose();
  }

  Future<void> _scan(bool elev) async {
    setState(() => _loading = true);
    final st = await widget.controller.getBootMenuStatus(attemptElevation: elev);
    if (mounted) {
      setState(() {
        _status = st;
        _loading = false;
      });
    }
  }

  Future<void> _addEntry() async {
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'add_boot_entry',
      'entryTitle': _titleCtrl.text.trim(),
      'timeoutSeconds': _timeoutSec,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
      await _scan(_status.isElevated || res.usedElevation);
    }
  }

  Future<void> _removeEntry(BootEntryData entry) async {
    final desc = entry.description.isNotEmpty ? entry.description : entry.identifier;
    final confirm = await showDialog<bool>(
      context: context,
      builder: (ctx) => AlertDialog(
        title: const Text('Remove Windows Boot Entry?'),
        content: Text(entry.isPreserveRecovery
            ? 'Are you sure you want to remove recovery boot entry "$desc" (${entry.identifier}) from Windows BCD?'
            : 'Remove non-Preserve boot entry "$desc" (${entry.identifier}) from Windows BCD?\nRemoving an OS boot entry may prevent booting that entry.'),
        actions: [
          TextButton(
              onPressed: () => Navigator.of(ctx).pop(false),
              child: const Text('No')),
          ElevatedButton(
              onPressed: () => Navigator.of(ctx).pop(true),
              child: const Text('Yes, Remove')),
        ],
      ),
    );
    if (confirm != true || !mounted) return;
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'remove_boot_entry',
      'identifier': entry.identifier,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
      await _scan(_status.isElevated || res.usedElevation);
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    return ToolDialogShell(
      pal: pal,
      icon: Icons.format_list_bulleted_rounded,
      title: 'Windows Boot Menu Manager (BCD)',
      subtitle:
          'Inspect Windows Boot Configuration Data and add or remove a Safe/Recovery boot option with automatic BCD backup.',
      headerTrailing: PillBadge(
        text: _status.isElevated ? 'ADMIN' : 'UAC READY',
        bgColor: _status.isElevated ? pal.successSoft : pal.warningSoft,
        textColor: _status.isElevated ? pal.success : pal.warning,
      ),
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                child: TextField(
                  controller: _titleCtrl,
                  decoration: const InputDecoration(
                      labelText: 'New Boot Menu Entry Title'),
                ),
              ),
              const SizedBox(width: 12),
              SizedBox(
                width: 150,
                child: DropdownButtonFormField<int>(
                  isExpanded: true,
                  initialValue: _timeoutSec,
                  dropdownColor: pal.popupBg,
                  decoration: const InputDecoration(labelText: 'Menu Timeout'),
                  items: const [5, 10, 15, 20, 30]
                      .map((s) => DropdownMenuItem(
                          value: s,
                          child: Text('$s sec',
                              overflow: TextOverflow.ellipsis)))
                      .toList(),
                  onChanged: (v) {
                    if (v != null) setState(() => _timeoutSec = v);
                  },
                ),
              ),
              const SizedBox(width: 12),
              ElevatedButton.icon(
                style: primaryBtnStyle(pal),
                onPressed: _busy ? null : _addEntry,
                icon: const Icon(Icons.add_circle_outline_rounded, size: 17),
                label: const Text('Add Boot Entry'),
              ),
            ],
          ),
          const SizedBox(height: 14),
          Row(
            children: [
              Expanded(
                child: toolFieldLabel(
                    'Detected BCD Entries (${_status.entries.length}):', pal),
              ),
              const SizedBox(width: 8),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: _loading ? null : () => _scan(true),
                icon: const Icon(Icons.security_rounded, size: 15),
                label: const Text('Query BCD (UAC)'),
              ),
            ],
          ),
          Container(
            height: 185,
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: _loading
                ? Center(child: CircularProgressIndicator(color: pal.accent))
                : _status.entries.isEmpty
                    ? Padding(
                        padding: const EdgeInsets.all(12),
                        child: ToolConsoleBox(
                          text: _status.rawOutput.isNotEmpty
                              ? _status.rawOutput
                              : 'BCD enumeration requires Administrator elevation. Click "Query BCD (UAC)" above.',
                          pal: pal,
                          height: 160,
                        ),
                      )
                    : ListView.builder(
                        itemCount: _status.entries.length,
                        itemBuilder: (_, idx) {
                          final e = _status.entries[idx];
                          const protectedIds = {
                            '{current}',
                            '{bootmgr}',
                            '{default}',
                            '{ramdiskoptions}',
                            '{memdiag}',
                            '{globalsettings}',
                            '{dbgsettings}',
                            '{badmemory}',
                            '{emssettings}',
                          };
                          final protected = protectedIds
                              .contains(e.identifier.toLowerCase());
                          return ListTile(
                            dense: true,
                            leading: PillBadge(
                              text: e.isCurrent
                                  ? 'CURRENT'
                                  : (e.isPreserveRecovery ? 'PRESERVE' : 'ENTRY'),
                              bgColor: e.isPreserveRecovery
                                  ? pal.successSoft
                                  : pal.accentSoft,
                              textColor: e.isPreserveRecovery
                                  ? pal.success
                                  : pal.accent,
                            ),
                            title: Text(
                              e.description.isNotEmpty
                                  ? e.description
                                  : e.identifier,
                              style: TextStyle(
                                  color: pal.textPrimary,
                                  fontSize: 13,
                                  fontWeight: FontWeight.w600),
                            ),
                            subtitle: Text(
                              '${e.identifier} • ${e.device} ${e.path}',
                              overflow: TextOverflow.ellipsis,
                              style: TextStyle(
                                  color: pal.textMuted, fontSize: 11.5),
                            ),
                            trailing: protected
                                ? Text('Protected',
                                    style: TextStyle(
                                        color: pal.textMuted, fontSize: 11.5))
                                : OutlinedButton(
                                    style: secondaryBtnStyle(pal),
                                    onPressed: _busy
                                        ? null
                                        : () => _removeEntry(e),
                                    child: const Text('Remove'),
                                  ),
                          );
                        },
                      ),
          ),
          ToolResultPanel(result: _result, busy: _busy, pal: pal),
        ],
      ),
      actions: [
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
      ],
    );
  }
}

// =============================================================================
// 8. STORAGE PATH MANAGEMENT
// =============================================================================
class StoragePathManagementDialog extends StatefulWidget {
  final AppController controller;
  const StoragePathManagementDialog({super.key, required this.controller});

  @override
  State<StoragePathManagementDialog> createState() =>
      _StoragePathManagementDialogState();
}

class _StoragePathManagementDialogState
    extends State<StoragePathManagementDialog> {
  late final TextEditingController _vaultCtrl;
  late final TextEditingController _openDirCtrl;
  bool _moveFilesOnMigrate = false;
  bool _busy = false;
  int _cacheBytes = 0;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    _vaultCtrl = TextEditingController(
        text: widget.controller.settings.defaultDestinationDirectory);
    _openDirCtrl = TextEditingController(
        text: widget.controller.archiveBrowseInitialDir);
    _refreshPaths();
  }

  @override
  void dispose() {
    _vaultCtrl.dispose();
    _openDirCtrl.dispose();
    super.dispose();
  }

  void _refreshPaths() {
    final sum = widget.controller.getStoragePathsSummary();
    setState(() {
      _cacheBytes = (sum['tempCacheBytes'] as num?)?.toInt() ?? 0;
    });
  }

  Future<void> _applyVaultMigration() async {
    final newDir = _vaultCtrl.text.trim();
    if (newDir.isEmpty) return;
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'migrate_vault',
      'oldDir': widget.controller.settings.defaultDestinationDirectory,
      'newDir': newDir,
      'moveFiles': _moveFilesOnMigrate,
    });
    if (mounted) {
      if (res.success) {
        widget.controller.setDefaultDestination(newDir, toast: false);
      }
      setState(() {
        _busy = false;
        _result = res;
      });
      _refreshPaths();
    }
  }

  Future<void> _repointAllProfiles() async {
    final newDir = _vaultCtrl.text.trim();
    if (newDir.isEmpty) return;
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'batch_profile_dest',
      'profileIds': const <String>[],
      'newDest': newDir,
    });
    if (mounted) {
      if (res.success) {
        widget.controller.refreshActivityAndProfiles();
      }
      setState(() {
        _busy = false;
        _result = res;
      });
    }
  }

  Future<void> _cleanCache() async {
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({'op': 'clean_cache'});
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
      _refreshPaths();
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    final drives = widget.controller.connectedDrives;

    return ToolDialogShell(
      pal: pal,
      icon: Icons.dns_rounded,
      title: 'Storage Path Management',
      subtitle:
          'Manage default vault paths, migrate archives, batch-repoint profiles, and reclaim orphan mount/temp cache.',
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          toolFieldLabel('Default Backup Vault Directory:', pal),
          Row(
            children: [
              Expanded(child: TextField(controller: _vaultCtrl)),
              const SizedBox(width: 8),
              OutlinedButton(
                style: secondaryBtnStyle(pal),
                onPressed: _busy
                    ? null
                    : () {
                        final p = widget.controller.pickFolder(
                            'Choose New Backup Vault Folder',
                            initialDir: _vaultCtrl.text);
                        if (p.isNotEmpty) setState(() => _vaultCtrl.text = p);
                      },
                child: const Text('Browse...'),
              ),
              const SizedBox(width: 8),
              OutlinedButton(
                style: secondaryBtnStyle(pal),
                onPressed: () => widget.controller
                    .openPathOrUrl(_vaultCtrl.text, createDir: true),
                child: const Text('Open'),
              ),
            ],
          ),
          Row(
            children: [
              Expanded(
                child: CheckboxListTile(
                  dense: true,
                  contentPadding: EdgeInsets.zero,
                  value: _moveFilesOnMigrate,
                  onChanged: (v) =>
                      setState(() => _moveFilesOnMigrate = v ?? false),
                  title: Text(
                    'Move existing .pdi archives when changing vault path (unchecked = copy safely)',
                    style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
                  ),
                ),
              ),
              ElevatedButton(
                style: primaryBtnStyle(pal),
                onPressed: _busy ? null : _applyVaultMigration,
                child: const Text('Update / Migrate Vault'),
              ),
            ],
          ),
          const SizedBox(height: 10),
          toolFieldLabel('Default Restore & Health Open Folder:', pal),
          Row(
            children: [
              Expanded(child: TextField(controller: _openDirCtrl)),
              const SizedBox(width: 8),
              OutlinedButton(
                style: secondaryBtnStyle(pal),
                onPressed: _busy
                    ? null
                    : () {
                        final dir = _openDirCtrl.text.trim();
                        if (dir.isEmpty) {
                          setState(() {
                            _result = const ToolActionResultData(
                              success: false,
                              summary: 'Default open folder cannot be empty.',
                            );
                          });
                          return;
                        }
                        widget.controller.setDefaultArchiveOpenDirectory(dir);
                        setState(() {
                          _result = const ToolActionResultData(
                            success: true,
                            summary: 'Default restore & health open folder saved.',
                          );
                        });
                      },
                child: const Text('Save'),
              ),
              const SizedBox(width: 8),
              OutlinedButton(
                style: secondaryBtnStyle(pal),
                onPressed: () {
                  final p = widget.controller.pickFolder(
                      'Select Default Restore/Health Folder',
                      initialDir: _openDirCtrl.text);
                  if (p.isNotEmpty) {
                    _openDirCtrl.text = p;
                    widget.controller.setDefaultArchiveOpenDirectory(p);
                    setState(() {
                      _result = const ToolActionResultData(
                        success: true,
                        summary: 'Default restore & health open folder saved.',
                      );
                    });
                  }
                },
                child: const Text('Browse & Save'),
              ),
            ],
          ),
          const SizedBox(height: 12),
          SizedBox(
            width: double.infinity,
            child: Wrap(
              alignment: WrapAlignment.spaceBetween,
              crossAxisAlignment: WrapCrossAlignment.center,
              spacing: 12,
              runSpacing: 8,
              children: [
                Text(
                  'Saved Profiles (${widget.controller.profiles.length}) & Orphan Cache (${formatBytes(_cacheBytes)})',
                  style: TextStyle(
                      color: pal.textPrimary,
                      fontSize: 13,
                      fontWeight: FontWeight.w600),
                ),
                Wrap(
                  spacing: 8,
                  runSpacing: 8,
                  children: [
                    OutlinedButton(
                      style: secondaryBtnStyle(pal),
                      onPressed: (_busy || widget.controller.profiles.isEmpty)
                          ? null
                          : _repointAllProfiles,
                      child: const Text('Repoint All Profiles to Vault'),
                    ),
                    ElevatedButton.icon(
                      style: secondaryBtnStyle(pal),
                      onPressed: _busy ? null : _cleanCache,
                      icon: const Icon(Icons.cleaning_services_rounded, size: 15),
                      label: const Text('Clean Temp Cache'),
                    ),
                  ],
                ),
              ],
            ),
          ),
          const SizedBox(height: 12),
          toolFieldLabel('Connected Volumes Free Space (${drives.length}):', pal),
          SizedBox(
            height: 105,
            child: ListView.separated(
              scrollDirection: Axis.horizontal,
              itemCount: drives.length,
              separatorBuilder: (_, _) => const SizedBox(width: 10),
              itemBuilder: (_, idx) {
                final d = drives[idx];
                return Container(
                  width: 210,
                  padding: const EdgeInsets.all(10),
                  decoration: BoxDecoration(
                    color: pal.cardBg,
                    borderRadius: BorderRadius.circular(10),
                    border: Border.all(color: pal.borderSubtle),
                  ),
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text('${d.driveLetter} ${d.volumeLabel}',
                          overflow: TextOverflow.ellipsis,
                          style: TextStyle(
                              color: pal.textPrimary,
                              fontSize: 12.5,
                              fontWeight: FontWeight.w700)),
                      const SizedBox(height: 4),
                      Text(
                        '${formatBytes(d.freeBytes)} free / ${formatBytes(d.totalBytes)}',
                        style:
                            TextStyle(color: pal.textSecondary, fontSize: 11.5),
                      ),
                      const Spacer(),
                      LinearProgressIndicator(
                        value: d.usedPercent.clamp(0.0, 1.0),
                        backgroundColor: pal.cardElevated,
                        color: d.usedPercent > 0.9 ? pal.danger : pal.accent,
                      ),
                    ],
                  ),
                );
              },
            ),
          ),
          ToolResultPanel(result: _result, busy: _busy, pal: pal),
        ],
      ),
      actions: [
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
      ],
    );
  }
}

// =============================================================================
// 9. WIPE DRIVE (Wipe Free Space / Secure Folder Shred / Format Non-System)
// =============================================================================
class WipeDriveDialog extends StatefulWidget {
  final AppController controller;
  const WipeDriveDialog({super.key, required this.controller});

  @override
  State<WipeDriveDialog> createState() => _WipeDriveDialogState();
}

class _WipeDriveDialogState extends State<WipeDriveDialog> {
  int _mode = 0; // 0 = Wipe Free Space, 1 = Secure Folder, 2 = Format Drive
  String _selectedDrive = '';
  int _passes = 1;
  String _fs = 'NTFS';
  bool _quickFormat = true;
  final TextEditingController _folderCtrl = TextEditingController();
  final TextEditingController _labelCtrl =
      TextEditingController(text: 'PDS_DATA');
  final TextEditingController _confirmCtrl = TextEditingController();
  WipeProgressData _wipeProg = const WipeProgressData();
  Timer? _timer;
  bool _busy = false;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    final drives = widget.controller.connectedDrives;
    if (drives.isNotEmpty) _selectedDrive = drives.first.driveLetter;
    _wipeProg = widget.controller.getWipeProgress();
    if (_wipeProg.isRunning) _startPoll();
  }

  @override
  void dispose() {
    _timer?.cancel();
    _folderCtrl.dispose();
    _labelCtrl.dispose();
    _confirmCtrl.dispose();
    super.dispose();
  }

  void _startPoll() {
    _timer?.cancel();
    _timer = Timer.periodic(const Duration(milliseconds: 250), (_) {
      final wp = widget.controller.getWipeProgress();
      if (!mounted) return;
      setState(() => _wipeProg = wp);
      if (!wp.isRunning) {
        _timer?.cancel();
      }
    });
  }

  Future<void> _execute() async {
    if (_mode == 0) {
      if (_selectedDrive.isEmpty) {
        setState(() {
          _result = const ToolActionResultData(
            success: false,
            summary: 'No drive selected for free-space wipe.',
          );
        });
        return;
      }
      final started =
          widget.controller.startWipeFreeSpace(_selectedDrive, _passes);
      if (started) {
        _startPoll();
      } else {
        setState(() {
          _result = const ToolActionResultData(
            success: false,
            summary: 'Unable to start free-space wipe on selected drive.',
          );
        });
      }
      return;
    }

    if (_mode == 1) {
      final dir = _folderCtrl.text.trim();
      if (dir.isEmpty) return;
      if (_confirmCtrl.text.trim().toUpperCase() != 'WIPE FOLDER') {
        setState(() {
          _result = const ToolActionResultData(
            success: false,
            summary: 'Type WIPE FOLDER in the confirmation box to proceed.',
          );
        });
        return;
      }
      setState(() {
        _busy = true;
        _result = null;
      });
      final res = await widget.controller.execToolAction({
        'op': 'wipe_folder',
        'folderPath': dir,
        'passes': _passes,
      });
      if (mounted) {
        setState(() {
          _busy = false;
          _result = res;
        });
      }
      return;
    }

    if (_mode == 2) {
      if (_confirmCtrl.text.trim().toUpperCase() !=
          'ERASE ${_selectedDrive.toUpperCase()}') {
        setState(() {
          _result = ToolActionResultData(
            success: false,
            summary:
                'Type ERASE ${_selectedDrive.toUpperCase()} cleanly to confirm formatting.',
          );
        });
        return;
      }
      setState(() {
        _busy = true;
        _result = null;
      });
      final res = await widget.controller.execToolAction({
        'op': 'format_drive',
        'driveLetter': _selectedDrive,
        'fileSystem': _fs,
        'volumeLabel': _labelCtrl.text.trim(),
        'quickFormat': _quickFormat,
      });
      if (mounted) {
        setState(() {
          _busy = false;
          _result = res;
        });
      }
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    final allDrives = widget.controller.connectedDrives;
    final writableDrives = _mode == 2
        ? allDrives.where((d) => !d.isSystemDrive).toList()
        : allDrives;
    if (writableDrives.isEmpty) {
      _selectedDrive = '';
    } else if (!writableDrives.any((d) => d.driveLetter == _selectedDrive)) {
      _selectedDrive = writableDrives.first.driveLetter;
    }

    return ToolDialogShell(
      pal: pal,
      icon: Icons.cleaning_services_rounded,
      title: 'Drive Sanitizer & Secure Wipe',
      subtitle:
          'Erase deleted file remnants from free space, shred sensitive folders, or format non-system removable volumes.',
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Wrap(
            spacing: 8,
            children: [
              ChoiceChip(
                label: const Text('Wipe Free Space Only (Safe)'),
                selected: _mode == 0,
                onSelected: (_) => setState(() {
                  _mode = 0;
                  _result = null;
                }),
              ),
              ChoiceChip(
                label: const Text('Secure Wipe Folder'),
                selected: _mode == 1,
                onSelected: (_) => setState(() {
                  _mode = 1;
                  _result = null;
                }),
              ),
              ChoiceChip(
                label: const Text('Format Non-System Drive'),
                selected: _mode == 2,
                onSelected: (_) => setState(() {
                  _mode = 2;
                  _result = null;
                }),
              ),
            ],
          ),
          const SizedBox(height: 14),
          if (_mode == 0 || _mode == 2) ...[
            Row(
              children: [
                Expanded(
                  child: DropdownButtonFormField<String>(
                    isExpanded: true,
                    initialValue: writableDrives
                            .any((d) => d.driveLetter == _selectedDrive)
                        ? _selectedDrive
                        : null,
                    dropdownColor: pal.popupBg,
                    decoration:
                        const InputDecoration(labelText: 'Target Volume'),
                    items: writableDrives
                        .map((d) => DropdownMenuItem(
                              value: d.driveLetter,
                              child: Text(
                                '${d.driveLetter} ${d.volumeLabel} (${formatBytes(d.freeBytes)} free)',
                                overflow: TextOverflow.ellipsis,
                              ),
                            ))
                        .toList(),
                    onChanged: (v) {
                      if (v != null) setState(() => _selectedDrive = v);
                    },
                  ),
                ),
                const SizedBox(width: 12),
                if (_mode == 0)
                  SizedBox(
                    width: 210,
                    child: DropdownButtonFormField<int>(
                      key: const ValueKey('wipe_passes_dd'),
                      isExpanded: true,
                      initialValue: _passes,
                      dropdownColor: pal.popupBg,
                      decoration:
                          const InputDecoration(labelText: 'Overwrite Passes'),
                      items: const [
                        DropdownMenuItem(
                            value: 1,
                            child: Text('1 Pass (Zeros)',
                                overflow: TextOverflow.ellipsis)),
                        DropdownMenuItem(
                            value: 2,
                            child: Text('2 Passes (Zero + Random)',
                                overflow: TextOverflow.ellipsis)),
                      ],
                      onChanged: (v) {
                        if (v != null) setState(() => _passes = v);
                      },
                    ),
                  )
                else ...[
                  SizedBox(
                    width: 150,
                    child: DropdownButtonFormField<String>(
                      key: const ValueKey('wipe_fs_dd'),
                      isExpanded: true,
                      initialValue: _fs,
                      dropdownColor: pal.popupBg,
                      decoration: const InputDecoration(labelText: 'Filesystem'),
                      items: const ['NTFS', 'EXFAT', 'FAT32']
                          .map((f) => DropdownMenuItem(
                              value: f,
                              child:
                                  Text(f, overflow: TextOverflow.ellipsis)))
                          .toList(),
                      onChanged: (v) {
                        if (v != null) setState(() => _fs = v);
                      },
                    ),
                  ),
                ],
              ],
            ),
          ],
          if (_mode == 1) ...[
            toolFieldLabel('Target Folder to Permanently Shred:', pal),
            Row(
              children: [
                Expanded(child: TextField(controller: _folderCtrl)),
                const SizedBox(width: 8),
                OutlinedButton(
                  style: secondaryBtnStyle(pal),
                  onPressed: () {
                    final dir = widget.controller
                        .pickFolder('Select Folder to Securely Wipe');
                    if (dir.isNotEmpty) setState(() => _folderCtrl.text = dir);
                  },
                  child: const Text('Browse...'),
                ),
              ],
            ),
          ],
          if (_mode == 2) ...[
            const SizedBox(height: 10),
            Row(
              children: [
                Expanded(
                  child: TextField(
                    controller: _labelCtrl,
                    decoration: const InputDecoration(labelText: 'Volume Label'),
                  ),
                ),
                const SizedBox(width: 12),
                Expanded(
                  child: SwitchListTile(
                    dense: true,
                    value: _quickFormat,
                    onChanged: (v) => setState(() => _quickFormat = v),
                    title: const Text('Quick Format'),
                  ),
                ),
              ],
            ),
          ],
          if (_mode == 2 && writableDrives.isEmpty) ...[
            const SizedBox(height: 10),
            Container(
              padding: const EdgeInsets.all(10),
              decoration: BoxDecoration(
                color: pal.warningSoft,
                borderRadius: BorderRadius.circular(8),
                border: Border.all(color: pal.warning.withValues(alpha: 0.45)),
              ),
              child: Text(
                'No non-system/removable drive detected. OS/system drives are excluded from Format Drive for safety.',
                style: TextStyle(color: pal.warning, fontSize: 12),
              ),
            ),
          ],
          if (_mode == 1 || _mode == 2) ...[
            const SizedBox(height: 10),
            TextField(
              controller: _confirmCtrl,
              decoration: InputDecoration(
                labelText: _mode == 1
                    ? 'Safety Confirmation (Type: WIPE FOLDER)'
                    : (_selectedDrive.isEmpty
                        ? 'Safety Confirmation (Attach a non-system drive first)'
                        : 'Safety Confirmation (Type: ERASE $_selectedDrive)'),
              ),
            ),
          ],
          if (_wipeProg.isRunning ||
              (_mode == 0 && _wipeProg.statusMessage.isNotEmpty)) ...[
            const SizedBox(height: 14),
            Container(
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
                      Expanded(
                        child: Text(
                          _wipeProg.operationName.isNotEmpty
                              ? '${_wipeProg.operationName} — ${(_wipeProg.percent * 100).toStringAsFixed(1)}%'
                              : _wipeProg.statusMessage,
                          style: TextStyle(
                              color: pal.textPrimary,
                              fontSize: 13,
                              fontWeight: FontWeight.w600),
                        ),
                      ),
                      if (_wipeProg.isRunning)
                        OutlinedButton(
                          style: secondaryBtnStyle(pal),
                          onPressed: widget.controller.cancelWipe,
                          child: const Text('Cancel'),
                        ),
                    ],
                  ),
                  const SizedBox(height: 8),
                  LinearProgressIndicator(
                    value: _wipeProg.percent.clamp(0.0, 1.0),
                    color: pal.accent,
                    backgroundColor: pal.cardElevated,
                  ),
                  const SizedBox(height: 6),
                  Text(
                    _wipeProg.isRunning
                        ? '${formatBytes(_wipeProg.bytesDone)} / ${formatBytes(_wipeProg.bytesTotal)} • ${_wipeProg.speedMBs.toStringAsFixed(1)} MB/s'
                        : _wipeProg.statusMessage,
                    style: TextStyle(color: pal.textSecondary, fontSize: 12),
                  ),
                ],
              ),
            ),
          ],
          ToolResultPanel(result: _result, busy: _busy, pal: pal),
        ],
      ),
      actions: [
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
        const SizedBox(width: 10),
        ElevatedButton.icon(
          style: _mode == 0 ? primaryBtnStyle(pal) : dangerBtnStyle(pal),
          onPressed: (_busy ||
                  _wipeProg.isRunning ||
                  (_mode == 2 && writableDrives.isEmpty))
              ? null
              : _execute,
          icon: const Icon(Icons.cleaning_services_rounded, size: 17),
          label: Text(_mode == 0
              ? 'Start Free Space Wipe'
              : (_mode == 1 ? 'Shred Folder' : 'Format Drive')),
        ),
      ],
    );
  }
}

// =============================================================================
// 10. REBUILD MBR (Physical Disk Style & Sector 0 Inspector / Repair)
// =============================================================================
class RebuildMbrDialog extends StatefulWidget {
  final AppController controller;
  const RebuildMbrDialog({super.key, required this.controller});

  @override
  State<RebuildMbrDialog> createState() => _RebuildMbrDialogState();
}

class _RebuildMbrDialogState extends State<RebuildMbrDialog> {
  DiskMbrReportData _report = const DiskMbrReportData();
  int _selectedDisk = 0;
  String _selectedPartitionDrive = 'C:';
  bool _loading = true;
  bool _busy = false;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    final drives = widget.controller.connectedDrives;
    if (drives.isNotEmpty) _selectedPartitionDrive = drives.first.driveLetter;
    _refresh(-1);
  }

  Future<void> _refresh(int inspectDisk,
      {bool attemptElevation = false}) async {
    setState(() => _loading = true);
    final rep = await widget.controller
        .inspectDisksMbr(inspectDisk, attemptElevation: attemptElevation);
    if (mounted) {
      setState(() {
        _report = rep;
        if (rep.disks.isNotEmpty &&
            !rep.disks.any((d) => d.diskNumber == _selectedDisk)) {
          _selectedDisk = rep.disks.first.diskNumber;
        }
        _loading = false;
      });
    }
  }

  Future<void> _backupMbr() async {
    final out = widget.controller.saveFileDialog(
      title: 'Backup Disk Sector 0 (MBR)',
      filterName: 'MBR Sector Binary (*.bin)',
      filterSpec: '*.bin',
      defaultExt: 'bin',
      defaultFileName: 'MBR_Disk$_selectedDisk.bin',
      initialDir: widget.controller.settings.defaultDestinationDirectory,
    );
    if (out.isEmpty) return;
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'backup_mbr',
      'diskNumber': _selectedDisk,
      'outBinPath': out,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
    }
  }

  Future<void> _repairMbr() async {
    final pal = widget.controller.palette;
    final ok = await showConfirmYesNoDialog(
      context,
      pal: pal,
      title: 'Rebuild MBR / Repair Boot Sector?',
      message:
          'This will rewrite boot sector code on Disk $_selectedDisk'
          '${_selectedPartitionDrive.isNotEmpty ? " (Partition $_selectedPartitionDrive)" : ""}. '
          'A safety backup of Sector 0 will be saved to your vault first.\n\nProceed?',
      yesLabel: 'Yes, Repair',
      noLabel: 'No',
    );
    if (!ok || !mounted) return;
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'repair_mbr',
      'driveLetter': _selectedPartitionDrive,
      'diskNumber': _selectedDisk,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    final mbr = _report.mbr;

    return ToolDialogShell(
      pal: pal,
      icon: Icons.settings_backup_restore_rounded,
      title: 'Disk Partition Inspector & Rebuild MBR',
      subtitle:
          'Verify GPT/MBR layout, inspect raw Sector 0 signature (0x55AA), back up MBR binaries, and repair legacy MBR boot code.',
      headerTrailing: Wrap(
        spacing: 8,
        children: [
          OutlinedButton.icon(
            style: secondaryBtnStyle(pal),
            onPressed: _loading ? null : () => _refresh(_selectedDisk),
            icon: const Icon(Icons.search_rounded, size: 15),
            label: const Text('Inspect Sector 0'),
          ),
          OutlinedButton.icon(
            style: secondaryBtnStyle(pal),
            onPressed: _loading
                ? null
                : () => _refresh(_selectedDisk, attemptElevation: true),
            icon: const Icon(Icons.admin_panel_settings_outlined, size: 15),
            label: const Text('Inspect (UAC)'),
          ),
        ],
      ),
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          toolFieldLabel(
              'Physical Storage Drives (${_report.disks.length}):', pal),
          Container(
            height: 140,
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: _loading
                ? Center(child: CircularProgressIndicator(color: pal.accent))
                : ListView.builder(
                    itemCount: _report.disks.length,
                    itemBuilder: (_, idx) {
                      final d = _report.disks[idx];
                      final sel = d.diskNumber == _selectedDisk;
                      return ListTile(
                        dense: true,
                        selected: sel,
                        onTap: () =>
                            setState(() => _selectedDisk = d.diskNumber),
                        leading: PillBadge(
                          text: d.partitionStyle,
                          bgColor: d.partitionStyle == 'MBR'
                              ? pal.warningSoft
                              : pal.accentSoft,
                          textColor: d.partitionStyle == 'MBR'
                              ? pal.warning
                              : pal.accent,
                        ),
                        title: Text(
                          'Disk ${d.diskNumber}: ${d.friendlyName}',
                          style: TextStyle(
                              color: pal.textPrimary,
                              fontSize: 13,
                              fontWeight: FontWeight.w600),
                        ),
                        subtitle: Text(
                          '${formatBytes(d.sizeBytes)} • ${d.busType} • ${d.healthStatus}'
                          '${d.isBoot ? ' • BOOT' : ''}${d.isSystem ? ' • SYSTEM' : ''}',
                          style:
                              TextStyle(color: pal.textMuted, fontSize: 11.5),
                        ),
                      );
                    },
                  ),
          ),
          if (mbr != null && mbr.diskNumber == _selectedDisk) ...[
            const SizedBox(height: 10),
            Container(
              padding: const EdgeInsets.all(10),
              decoration: BoxDecoration(
                color: pal.cardElevated,
                borderRadius: BorderRadius.circular(8),
                border: Border.all(color: pal.borderSubtle),
              ),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(
                    'Disk ${mbr.diskNumber} Sector 0: ${mbr.message}',
                    style: TextStyle(
                        color: pal.textPrimary,
                        fontSize: 12.5,
                        fontWeight: FontWeight.w600),
                  ),
                  for (final p in mbr.partitions)
                    Text(
                      'Slot ${p.slot}: Type 0x${p.partitionType.toRadixString(16).padLeft(2, '0')} | LBA ${p.startLba} | ${formatBytes(p.sizeBytes)} | ${p.bootable ? "ACTIVE" : "Inactive"}',
                      style: TextStyle(
                          color: pal.textSecondary,
                          fontFamily: 'Consolas',
                          fontSize: 11.5),
                    ),
                ],
              ),
            ),
          ],
          const SizedBox(height: 12),
          Wrap(
            spacing: 10,
            runSpacing: 10,
            crossAxisAlignment: WrapCrossAlignment.center,
            children: [
              SizedBox(
                width: 220,
                child: DropdownButtonFormField<String>(
                  isExpanded: true,
                  initialValue: widget.controller.connectedDrives
                          .any((d) => d.driveLetter == _selectedPartitionDrive)
                      ? _selectedPartitionDrive
                      : null,
                  dropdownColor: pal.popupBg,
                  decoration:
                      const InputDecoration(labelText: 'Target Partition Drive'),
                  items: widget.controller.connectedDrives
                      .map((d) => DropdownMenuItem(
                            value: d.driveLetter,
                            child: Text('${d.driveLetter} ${d.volumeLabel}',
                                overflow: TextOverflow.ellipsis),
                          ))
                      .toList(),
                  onChanged: (v) {
                    if (v != null) setState(() => _selectedPartitionDrive = v);
                  },
                ),
              ),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: _busy ? null : _backupMbr,
                icon: const Icon(Icons.save_alt_rounded, size: 16),
                label: const Text('Backup MBR (.bin)'),
              ),
              ElevatedButton.icon(
                style: primaryBtnStyle(pal),
                onPressed: _busy ? null : _repairMbr,
                icon: const Icon(Icons.build_rounded, size: 16),
                label: const Text('Rebuild MBR (UAC)'),
              ),
            ],
          ),
          ToolResultPanel(result: _result, busy: _busy, pal: pal),
        ],
      ),
      actions: [
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
      ],
    );
  }
}

// =============================================================================
// 11. REPAIR VSS (Volume Shadow Copy Services & Writers)
// =============================================================================
class RepairVssDialog extends StatefulWidget {
  final AppController controller;
  const RepairVssDialog({super.key, required this.controller});

  @override
  State<RepairVssDialog> createState() => _RepairVssDialogState();
}

class _RepairVssDialogState extends State<RepairVssDialog> {
  VssDiagnosticData _vss = const VssDiagnosticData();
  bool _loading = true;
  bool _busy = false;
  bool _reregCom = true;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    _refresh(false);
  }

  Future<void> _refresh(bool deep) async {
    setState(() => _loading = true);
    final data = await widget.controller.queryVss(deepScan: deep);
    if (mounted) {
      setState(() {
        _vss = data;
        _loading = false;
      });
    }
  }

  Future<void> _runRepair() async {
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'repair_vss',
      'reregisterComDlls': _reregCom,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
      await _refresh(res.usedElevation || _vss.isElevated);
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    return ToolDialogShell(
      pal: pal,
      icon: Icons.monitor_heart_rounded,
      title: 'Repair Volume Shadow Copy (VSS)',
      subtitle:
          'Diagnose Windows VSS & provider services, inspect VSS writers, and re-register VSS COM components.',
      headerTrailing: OutlinedButton.icon(
        style: secondaryBtnStyle(pal),
        onPressed: _loading ? null : () => _refresh(true),
        icon: const Icon(Icons.search_rounded, size: 15),
        label: const Text('Deep Scan Writers (UAC)'),
      ),
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          toolFieldLabel('Core Windows Snapshot Services:', pal),
          if (_loading)
            LinearProgressIndicator(color: pal.accent)
          else
            Wrap(
              spacing: 8,
              runSpacing: 8,
              children: _vss.services
                  .map((s) => Container(
                        width: 225,
                        padding: const EdgeInsets.all(9),
                        decoration: BoxDecoration(
                          color: pal.cardBg,
                          borderRadius: BorderRadius.circular(8),
                          border: Border.all(color: pal.borderSubtle),
                        ),
                        child: Row(
                          children: [
                            Icon(
                              s.running
                                  ? Icons.check_circle_rounded
                                  : Icons.pause_circle_outline_rounded,
                              size: 16,
                              color: s.running ? pal.success : pal.warning,
                            ),
                            const SizedBox(width: 8),
                            Expanded(
                              child: Column(
                                crossAxisAlignment: CrossAxisAlignment.start,
                                children: [
                                  Text(s.serviceName,
                                      style: TextStyle(
                                          color: pal.textPrimary,
                                          fontSize: 12.5,
                                          fontWeight: FontWeight.w700)),
                                  Text('${s.state} (${s.startType})',
                                      style: TextStyle(
                                          color: pal.textMuted,
                                          fontSize: 11)),
                                ],
                              ),
                            ),
                          ],
                        ),
                      ))
                  .toList(),
            ),
          const SizedBox(height: 12),
          if (_vss.writers.isNotEmpty) ...[
            toolFieldLabel('VSS Writers (${_vss.writers.length}):', pal),
            Container(
              height: 130,
              decoration: BoxDecoration(
                color: pal.cardBg,
                borderRadius: BorderRadius.circular(8),
                border: Border.all(color: pal.borderSubtle),
              ),
              child: ListView.builder(
                itemCount: _vss.writers.length,
                itemBuilder: (_, i) {
                  final w = _vss.writers[i];
                  return ListTile(
                    dense: true,
                    leading: Icon(
                      w.healthy ? Icons.verified_rounded : Icons.warning,
                      size: 16,
                      color: w.healthy ? pal.success : pal.danger,
                    ),
                    title: Text(w.writerName,
                        style: TextStyle(color: pal.textPrimary, fontSize: 12.5)),
                    subtitle: Text('${w.state} • ${w.lastError}',
                        style:
                            TextStyle(color: pal.textMuted, fontSize: 11.5)),
                  );
                },
              ),
            ),
          ] else if (_vss.rawOutput.isNotEmpty) ...[
            ToolConsoleBox(text: _vss.rawOutput, pal: pal, height: 90),
          ],
          const SizedBox(height: 8),
          CheckboxListTile(
            dense: true,
            contentPadding: EdgeInsets.zero,
            value: _reregCom,
            onChanged: (v) => setState(() => _reregCom = v ?? true),
            title: Text(
              'Re-register VSS COM DLLs (vss_ps.dll, swprv.dll, eventcls.dll, es.dll)',
              style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
            ),
          ),
          ToolResultPanel(result: _result, busy: _busy, pal: pal),
        ],
      ),
      actions: [
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
        const SizedBox(width: 10),
        ElevatedButton.icon(
          style: primaryBtnStyle(pal),
          onPressed: _busy ? null : _runRepair,
          icon: const Icon(Icons.healing_rounded, size: 17),
          label: const Text('Repair VSS Now (UAC)'),
        ),
      ],
    );
  }
}

// =============================================================================
// 12. REPAIR WMI (WMI Repository Verify, Salvage & Reset)
// =============================================================================
class RepairWmiDialog extends StatefulWidget {
  final AppController controller;
  const RepairWmiDialog({super.key, required this.controller});

  @override
  State<RepairWmiDialog> createState() => _RepairWmiDialogState();
}

class _RepairWmiDialogState extends State<RepairWmiDialog> {
  WmiDiagnosticData _wmi = const WmiDiagnosticData();
  bool _loading = true;
  bool _busy = false;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    _refresh();
  }

  Future<void> _refresh({bool attemptElevation = false}) async {
    setState(() => _loading = true);
    final data =
        await widget.controller.queryWmi(attemptElevation: attemptElevation);
    if (mounted) {
      setState(() {
        _wmi = data;
        _loading = false;
      });
    }
  }

  Future<void> _repair(bool deepReset) async {
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'repair_wmi',
      'deepReset': deepReset,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
      await _refresh();
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    return ToolDialogShell(
      pal: pal,
      icon: Icons.desktop_windows_rounded,
      title: 'Repair Windows Management Instrumentation (WMI)',
      subtitle:
          'Verify WMI repository consistency via winmgmt, test live CIM queries, salvage, or rebuild repository.',
      headerTrailing: Wrap(
        spacing: 8,
        children: [
          OutlinedButton.icon(
            style: secondaryBtnStyle(pal),
            onPressed: _loading ? null : () => _refresh(),
            icon: const Icon(Icons.refresh_rounded, size: 15),
            label: const Text('Re-Verify'),
          ),
          OutlinedButton.icon(
            style: secondaryBtnStyle(pal),
            onPressed: _loading
                ? null
                : () => _refresh(attemptElevation: true),
            icon: const Icon(Icons.admin_panel_settings_outlined, size: 15),
            label: const Text('Verify (UAC)'),
          ),
        ],
      ),
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          if (_loading)
            LinearProgressIndicator(color: pal.accent)
          else ...[
            Row(
              children: [
                Expanded(
                  child: _WmiStatTile(
                    label: 'winmgmt Service',
                    value: '${_wmi.service.state} (${_wmi.service.startType})',
                    healthy: _wmi.serviceRunning,
                    pal: pal,
                  ),
                ),
                const SizedBox(width: 10),
                Expanded(
                  child: _WmiStatTile(
                    label: 'Repository Check',
                    value: _wmi.repositoryConsistent
                        ? 'Consistent'
                        : (_wmi.verifyAccessDenied
                            ? 'UAC Required'
                            : 'Needs Attention'),
                    healthy: _wmi.repositoryConsistent,
                    pal: pal,
                  ),
                ),
                const SizedBox(width: 10),
                Expanded(
                  child: _WmiStatTile(
                    label: 'Live CIM Query',
                    value: _wmi.cimQueryOk
                        ? (_wmi.osCaption.isNotEmpty ? _wmi.osCaption : 'OK')
                        : 'Query Failed',
                    healthy: _wmi.cimQueryOk,
                    pal: pal,
                  ),
                ),
              ],
            ),
            if (_wmi.verifyAccessDenied && !_wmi.repositoryConsistent) ...[
              const SizedBox(height: 8),
              Text(
                'winmgmt /verifyrepository requires Administrator privileges. Click "Verify (UAC)" above to run an elevated check.',
                style: TextStyle(color: pal.warning, fontSize: 12),
              ),
            ],
            const SizedBox(height: 12),
            toolFieldLabel('winmgmt /verifyrepository Output:', pal),
            ToolConsoleBox(
                text: _wmi.rawOutput.trim().isNotEmpty
                    ? _wmi.rawOutput.trim()
                    : 'No output captured.',
                pal: pal,
                height: 100),
          ],
          ToolResultPanel(result: _result, busy: _busy, pal: pal),
        ],
      ),
      actions: [
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
        const SizedBox(width: 10),
        OutlinedButton.icon(
          style: secondaryBtnStyle(pal),
          onPressed: _busy ? null : () => _repair(true),
          icon: const Icon(Icons.restart_alt_rounded, size: 17),
          label: const Text('Reset Repository (UAC)'),
        ),
        const SizedBox(width: 10),
        ElevatedButton.icon(
          style: primaryBtnStyle(pal),
          onPressed: _busy ? null : () => _repair(false),
          icon: const Icon(Icons.healing_rounded, size: 17),
          label: const Text('Salvage Repository (UAC)'),
        ),
      ],
    );
  }
}

class _WmiStatTile extends StatelessWidget {
  final String label;
  final String value;
  final bool healthy;
  final AppPalette pal;

  const _WmiStatTile({
    required this.label,
    required this.value,
    required this.healthy,
    required this.pal,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.all(10),
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(10),
        border: Border.all(
            color: (healthy ? pal.success : pal.warning).withValues(alpha: 0.4)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(label,
              style: TextStyle(color: pal.textMuted, fontSize: 11.5)),
          const SizedBox(height: 4),
          Text(value,
              maxLines: 1,
              overflow: TextOverflow.ellipsis,
              style: TextStyle(
                color: healthy ? pal.success : pal.warning,
                fontSize: 12.5,
                fontWeight: FontWeight.w700,
              )),
        ],
      ),
    );
  }
}

// =============================================================================
// 13. PXE SERVER (Real WinSock2 TFTP + ProxyDHCP Server)
// =============================================================================
class PxeServerDialog extends StatefulWidget {
  final AppController controller;
  const PxeServerDialog({super.key, required this.controller});

  @override
  State<PxeServerDialog> createState() => _PxeServerDialogState();
}

class _PxeServerDialogState extends State<PxeServerDialog> {
  List<NetAdapterData> _adapters = [];
  String _bindIp = '0.0.0.0';
  late final TextEditingController _tftpPortCtrl;
  late final TextEditingController _dhcpPortCtrl;
  late final TextEditingController _bootRootCtrl;
  late final TextEditingController _bootFileCtrl;
  bool _enableProxyDhcp = true;
  PxeServerStatusData _status = const PxeServerStatusData();
  ToolActionResultData? _fwResult;
  bool _busy = false;
  Timer? _pollTimer;

  @override
  void initState() {
    super.initState();
    _tftpPortCtrl = TextEditingController(text: '69');
    _dhcpPortCtrl = TextEditingController(text: '4011');
    _bootRootCtrl = TextEditingController(
        text: widget.controller.settings.defaultDestinationDirectory);
    _bootFileCtrl = TextEditingController(text: r'boot\x64\wdsmgfw.efi');
    _initLoad();
  }

  @override
  void dispose() {
    _pollTimer?.cancel();
    _tftpPortCtrl.dispose();
    _dhcpPortCtrl.dispose();
    _bootRootCtrl.dispose();
    _bootFileCtrl.dispose();
    super.dispose();
  }

  Future<void> _initLoad() async {
    final res = await widget.controller.pxeCommand({'op': 'adapters'});
    if (!mounted) return;
    setState(() {
      _adapters = res.adapters;
      _status = res.status;
      if (_status.running) {
        _bindIp = _status.bindIp;
        _tftpPortCtrl.text = _status.tftpPort.toString();
        _dhcpPortCtrl.text = _status.dhcpPort.toString();
        if (_status.bootRootDir.isNotEmpty) {
          _bootRootCtrl.text = _status.bootRootDir;
        }
        _bootFileCtrl.text = _status.bootFileName;
        _enableProxyDhcp = _status.proxyDhcpEnabled;
        _startPolling();
      }
    });
  }

  void _startPolling() {
    _pollTimer?.cancel();
    _pollTimer = Timer.periodic(const Duration(milliseconds: 700), (_) async {
      final res = await widget.controller.pxeCommand({'op': 'status'});
      if (!mounted) return;
      setState(() => _status = res.status);
      if (!res.status.running) _pollTimer?.cancel();
    });
  }

  Future<void> _startServer() async {
    setState(() {
      _busy = true;
      _fwResult = null;
    });
    final res = await widget.controller.pxeCommand({
      'op': 'start',
      'bindIp': _bindIp,
      'tftpPort': int.tryParse(_tftpPortCtrl.text.trim()) ?? 69,
      'dhcpPort': int.tryParse(_dhcpPortCtrl.text.trim()) ?? 4011,
      'enableProxyDhcp': _enableProxyDhcp,
      'bootRootDir': _bootRootCtrl.text.trim(),
      'bootFileName': _bootFileCtrl.text.trim(),
    });
    if (!mounted) return;
    setState(() {
      _busy = false;
      _status = res.status;
      if (!res.ok) {
        _fwResult = ToolActionResultData(success: false, summary: res.error);
      }
    });
    if (res.status.running) _startPolling();
  }

  Future<void> _stopServer() async {
    setState(() => _busy = true);
    final res = await widget.controller.pxeCommand({'op': 'stop'});
    _pollTimer?.cancel();
    if (mounted) {
      setState(() {
        _busy = false;
        _status = res.status;
      });
    }
  }

  Future<void> _allowFirewall() async {
    setState(() => _busy = true);
    final res = await widget.controller.execToolAction({
      'op': 'pxe_firewall',
      'tftpPort': int.tryParse(_tftpPortCtrl.text.trim()) ?? 69,
      'dhcpPort': int.tryParse(_dhcpPortCtrl.text.trim()) ?? 4011,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _fwResult = res;
      });
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    final running = _status.running;

    return ToolDialogShell(
      pal: pal,
      icon: Icons.lan_rounded,
      title: 'PXE Network Boot Server (TFTP + ProxyDHCP)',
      subtitle:
          'Serve recovery images over your LAN via RFC-1350/2348 UDP TFTP and PXE ProxyDHCP responder.',
      headerTrailing: StatusDotBadge(
        text: running ? 'LISTENING' : 'STOPPED',
        bgColor: running ? pal.successSoft : pal.cardElevated,
        dotColor: running ? pal.success : pal.textMuted,
        textColor: running ? pal.success : pal.textSecondary,
      ),
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                flex: 2,
                child: DropdownButtonFormField<String>(
                  isExpanded: true,
                  initialValue:
                      _adapters.any((a) => a.ipAddress == _bindIp) ? _bindIp : null,
                  dropdownColor: pal.popupBg,
                  decoration: const InputDecoration(labelText: 'Bind Network IP'),
                  items: _adapters
                      .map((a) => DropdownMenuItem(
                            value: a.ipAddress,
                            child: Text('${a.ipAddress} (${a.name})',
                                overflow: TextOverflow.ellipsis),
                          ))
                      .toList(),
                  onChanged: running
                      ? null
                      : (v) {
                          if (v != null) setState(() => _bindIp = v);
                        },
                ),
              ),
              const SizedBox(width: 10),
              Expanded(
                child: TextField(
                  controller: _tftpPortCtrl,
                  enabled: !running,
                  decoration: const InputDecoration(labelText: 'TFTP UDP Port'),
                ),
              ),
              const SizedBox(width: 10),
              Expanded(
                child: TextField(
                  controller: _dhcpPortCtrl,
                  enabled: !running && _enableProxyDhcp,
                  decoration:
                      const InputDecoration(labelText: 'ProxyDHCP Port'),
                ),
              ),
            ],
          ),
          const SizedBox(height: 10),
          Row(
            children: [
              Expanded(
                flex: 2,
                child: TextField(
                  controller: _bootRootCtrl,
                  enabled: !running,
                  decoration: const InputDecoration(
                      labelText: 'TFTP Boot Root Directory'),
                ),
              ),
              const SizedBox(width: 8),
              OutlinedButton(
                style: secondaryBtnStyle(pal),
                onPressed: running
                    ? null
                    : () {
                        final dir = widget.controller
                            .pickFolder('Select PXE TFTP Boot Root Folder');
                        if (dir.isNotEmpty) {
                          setState(() => _bootRootCtrl.text = dir);
                        }
                      },
                child: const Text('Browse...'),
              ),
            ],
          ),
          const SizedBox(height: 10),
          Row(
            children: [
              Expanded(
                child: TextField(
                  controller: _bootFileCtrl,
                  enabled: !running,
                  decoration: const InputDecoration(
                      labelText: 'PXE Boot Filename (Option 67)'),
                ),
              ),
              const SizedBox(width: 12),
              SizedBox(
                width: 240,
                child: SwitchListTile(
                  dense: true,
                  value: _enableProxyDhcp,
                  onChanged: running
                      ? null
                      : (v) => setState(() => _enableProxyDhcp = v),
                  title: const Text('Enable ProxyDHCP'),
                ),
              ),
            ],
          ),
          const SizedBox(height: 10),
          Container(
            padding: const EdgeInsets.all(10),
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(8),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: SizedBox(
              width: double.infinity,
              child: Wrap(
                spacing: 16,
                runSpacing: 6,
                alignment: WrapAlignment.spaceAround,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  Text('TFTP Requests: ${_status.tftpRequests}',
                      style: TextStyle(color: pal.textPrimary, fontSize: 12.5)),
                  Text('DHCP Offers: ${_status.dhcpOffers}',
                      style: TextStyle(color: pal.textPrimary, fontSize: 12.5)),
                  Text('Served: ${formatBytes(_status.bytesServed)}',
                      style: TextStyle(
                          color: pal.accent,
                          fontSize: 12.5,
                          fontWeight: FontWeight.w700)),
                  ConstrainedBox(
                    constraints: const BoxConstraints(maxWidth: 260),
                    child: Text(
                      'Last: ${_status.lastRequestedFile.isEmpty ? "—" : _status.lastRequestedFile}',
                      maxLines: 1,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(color: pal.textSecondary, fontSize: 12),
                    ),
                  ),
                ],
              ),
            ),
          ),
          const SizedBox(height: 8),
          ToolConsoleBox(
            text: _status.recentLogs.isEmpty
                ? 'Server idle. Choose TFTP Boot Root (for example a rescue USB/folder created by Emergency Disk) and click Start PXE Server.'
                : _status.recentLogs.join('\n'),
            pal: pal,
            height: 120,
          ),
          ToolResultPanel(result: _fwResult, busy: _busy, pal: pal),
        ],
      ),
      actions: [
        OutlinedButton.icon(
          style: secondaryBtnStyle(pal),
          onPressed: _busy ? null : _allowFirewall,
          icon: const Icon(Icons.shield_outlined, size: 16),
          label: const Text('Allow Firewall Ports'),
        ),
        const SizedBox(width: 10),
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
        const SizedBox(width: 10),
        if (!running)
          ElevatedButton.icon(
            style: successBtnStyle(pal),
            onPressed: _busy ? null : _startServer,
            icon: const Icon(Icons.play_arrow_rounded, size: 18),
            label: const Text('Start PXE Server'),
          )
        else
          ElevatedButton.icon(
            style: dangerBtnStyle(pal),
            onPressed: _busy ? null : _stopServer,
            icon: const Icon(Icons.stop_rounded, size: 18),
            label: const Text('Stop PXE Server'),
          ),
      ],
    );
  }
}

// =============================================================================
// 14. VIEW LOGS (Multi-Source Log Inspector, Search & Exporter)
// =============================================================================
class ViewLogsDialog extends StatefulWidget {
  final AppController controller;
  const ViewLogsDialog({super.key, required this.controller});

  @override
  State<ViewLogsDialog> createState() => _ViewLogsDialogState();
}

class _ViewLogsDialogState extends State<ViewLogsDialog> {
  int _tab = 0; // 0 = System Tools, 1 = Operations Audit, 2 = Diagnostics
  String _filter = '';
  CombinedLogsData _logs = const CombinedLogsData();
  ToolActionResultData? _result;
  bool _busy = false;

  @override
  void initState() {
    super.initState();
    _refresh();
  }

  void _refresh() {
    widget.controller.refreshActivityAndProfiles();
    setState(() {
      _logs = widget.controller.getCombinedLogs(maxLines: 500);
    });
  }

  Future<void> _exportLogs() async {
    final dest = widget.controller.saveFileDialog(
      title: 'Export Combined Logs',
      filterName: 'Log Report (*.txt)',
      filterSpec: '*.txt',
      defaultExt: 'txt',
      defaultFileName: 'PreserveData_Combined_Logs.txt',
      initialDir: widget.controller.settings.defaultDestinationDirectory,
    );
    if (dest.isEmpty) return;
    setState(() => _busy = true);
    final res = await widget.controller.execToolAction({
      'op': 'export_logs',
      'destPath': dest,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
    }
  }

  Future<void> _clearToolLog() async {
    setState(() => _busy = true);
    final res = await widget.controller.execToolAction({'op': 'clear_logs'});
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
      _refresh();
    }
  }

  String _filteredText() {
    String raw;
    if (_tab == 0) {
      raw = _logs.toolLog.trim().isEmpty
          ? '(No system tool console log entries yet.)'
          : _logs.toolLog;
    } else if (_tab == 2) {
      raw = _logs.diagnosticsLog.trim().isEmpty
          ? '(No feedback or diagnostics reports logged yet.)'
          : _logs.diagnosticsLog;
    } else {
      final evs = widget.controller.activityEvents;
      if (evs.isEmpty) return '(No backup/restore activity logged yet.)';
      raw = evs
          .map((e) =>
              '[${e.timestampIso}] ${e.operationType} | ${e.profileName} | ${e.isSuccess ? "OK" : "ERR"} | ${e.details}')
          .join('\n');
    }

    if (_filter.trim().isEmpty) return raw;
    final needle = _filter.trim().toLowerCase();
    final matched = raw
        .split('\n')
        .where((line) => line.toLowerCase().contains(needle))
        .join('\n');
    return matched.isEmpty ? '(No lines matched "$_filter")' : matched;
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    return ToolDialogShell(
      pal: pal,
      icon: Icons.event_note_rounded,
      title: 'System & Operations Log Viewer',
      subtitle:
          'Inspect real system tools output, backup/restore audit events, and diagnostics logs.',
      headerTrailing: OutlinedButton.icon(
        style: secondaryBtnStyle(pal),
        onPressed: _refresh,
        icon: const Icon(Icons.refresh_rounded, size: 15),
        label: const Text('Refresh'),
      ),
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          SizedBox(
            width: double.infinity,
            child: Wrap(
              spacing: 8,
              runSpacing: 8,
              crossAxisAlignment: WrapCrossAlignment.center,
              children: [
                ChoiceChip(
                  label: const Text('System Tools Log'),
                  selected: _tab == 0,
                  onSelected: (_) => setState(() => _tab = 0),
                ),
                ChoiceChip(
                  label: Text(
                      'Audit History (${widget.controller.activityEvents.length})'),
                  selected: _tab == 1,
                  onSelected: (_) => setState(() => _tab = 1),
                ),
                ChoiceChip(
                  label: const Text('Diagnostics Log'),
                  selected: _tab == 2,
                  onSelected: (_) => setState(() => _tab = 2),
                ),
                SizedBox(
                  width: 220,
                  child: TextField(
                    decoration: const InputDecoration(
                      prefixIcon: Icon(Icons.search_rounded, size: 17),
                      hintText: 'Filter log lines...',
                    ),
                    onChanged: (v) => setState(() => _filter = v),
                  ),
                ),
              ],
            ),
          ),
          const SizedBox(height: 12),
          ToolConsoleBox(text: _filteredText(), pal: pal, height: 290),
          ToolResultPanel(
              result: _result,
              busy: _busy,
              pal: pal,
              controller: widget.controller),
        ],
      ),
      actions: [
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => widget.controller.openPathOrUrl(
              _logs.logsDir.isNotEmpty ? _logs.logsDir : 'logs',
              createDir: true),
          child: const Text('Open Logs Folder'),
        ),
        const SizedBox(width: 8),
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: _busy ? null : _clearToolLog,
          child: const Text('Clear Tools Log'),
        ),
        const SizedBox(width: 8),
        ElevatedButton.icon(
          style: primaryBtnStyle(pal),
          onPressed: _busy ? null : _exportLogs,
          icon: const Icon(Icons.download_rounded, size: 17),
          label: const Text('Export Logs (.txt)'),
        ),
        const SizedBox(width: 8),
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
      ],
    );
  }
}
