import 'dart:io';
import 'package:flutter/material.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';
import 'tool_modal_shared.dart';

// =============================================================================
// 1. EMERGENCY DISK (Bootable Rescue ISO / USB Media Creator)
// =============================================================================
class EmergencyDiskDialog extends StatefulWidget {
  final AppController controller;
  const EmergencyDiskDialog({super.key, required this.controller});

  @override
  State<EmergencyDiskDialog> createState() => _EmergencyDiskDialogState();
}

class _EmergencyDiskDialogState extends State<EmergencyDiskDialog> {
  bool _asIso = true;
  bool _includeWinRE = true;
  bool _busy = false;
  late final TextEditingController _targetCtrl;
  BootMenuStatusData? _winreInfo;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    final defDir = widget.controller.settings.defaultDestinationDirectory;
    _targetCtrl = TextEditingController(
        text: '$defDir\\PreserveData_Recovery_${DateTime.now().year}.iso');
    _probeWinRE();
  }

  @override
  void dispose() {
    _targetCtrl.dispose();
    super.dispose();
  }

  Future<void> _probeWinRE() async {
    final st = await widget.controller.getBootMenuStatus(attemptElevation: false);
    if (mounted) setState(() => _winreInfo = st);
  }

  void _browse() {
    if (_asIso) {
      final path = widget.controller.saveFileDialog(
        title: 'Save Emergency Recovery ISO Image',
        filterName: 'ISO Disc Image (*.iso)',
        filterSpec: '*.iso',
        defaultExt: 'iso',
        defaultFileName: 'PreserveData_Recovery.iso',
        initialDir: widget.controller.settings.defaultDestinationDirectory,
      );
      if (path.isNotEmpty) setState(() => _targetCtrl.text = path);
    } else {
      final dir = widget.controller.pickFolder(
        'Select USB Drive or Recovery Destination Folder',
        initialDir: widget.controller.settings.defaultDestinationDirectory,
      );
      if (dir.isNotEmpty) setState(() => _targetCtrl.text = dir);
    }
  }

  Future<void> _createMedia() async {
    final target = _targetCtrl.text.trim();
    if (target.isEmpty) return;
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'emergency_media',
      'targetPath': target,
      'asIsoImage': _asIso,
      'includeWinRE': _includeWinRE,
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
    final winre = _winreInfo;

    return ToolDialogShell(
      pal: pal,
      icon: Icons.medical_services_rounded,
      title: 'Emergency Disk & Rescue Media Builder',
      subtitle:
          'Generate an ISO-9660 rescue disc image or portable USB recovery kit with native Preserve Data Studio.',
      headerTrailing: PillBadge(
        text: winre == null
            ? 'PROBING WINRE'
            : (winre.winreAvailable ? 'WINRE DETECTED' : 'PORTABLE SUITE'),
        bgColor: (winre?.winreAvailable ?? false)
            ? pal.successSoft
            : pal.accentSoft,
        textColor:
            (winre?.winreAvailable ?? false) ? pal.success : pal.accent,
      ),
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          toolFieldLabel('Output Media Format:', pal),
          Row(
            children: [
              Expanded(
                child: ChoiceChip(
                  label: const Text('ISO-9660 Rescue Image (.iso)',
                      overflow: TextOverflow.ellipsis),
                  selected: _asIso,
                  onSelected: (_) {
                    setState(() {
                      _asIso = true;
                      if (!_targetCtrl.text.toLowerCase().endsWith('.iso')) {
                        _targetCtrl.text =
                            '${widget.controller.settings.defaultDestinationDirectory}\\PreserveData_Recovery.iso';
                      }
                    });
                  },
                ),
              ),
              const SizedBox(width: 10),
              Expanded(
                child: ChoiceChip(
                  label: const Text('Portable USB / Folder Kit',
                      overflow: TextOverflow.ellipsis),
                  selected: !_asIso,
                  onSelected: (_) {
                    setState(() {
                      _asIso = false;
                      if (_targetCtrl.text.toLowerCase().endsWith('.iso')) {
                        _targetCtrl.text =
                            '${widget.controller.settings.defaultDestinationDirectory}\\Rescue_USB';
                      }
                    });
                  },
                ),
              ),
            ],
          ),
          const SizedBox(height: 14),
          toolFieldLabel(
              _asIso ? 'Target ISO File Path:' : 'Target USB / Folder Path:', pal),
          Row(
            children: [
              Expanded(child: TextField(controller: _targetCtrl)),
              const SizedBox(width: 8),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: _busy ? null : _browse,
                icon: const Icon(Icons.folder_open_rounded, size: 16),
                label: const Text('Browse...'),
              ),
            ],
          ),
          const SizedBox(height: 10),
          CheckboxListTile(
            contentPadding: EdgeInsets.zero,
            value: _includeWinRE,
            onChanged: (v) => setState(() => _includeWinRE = v ?? true),
            title: Text(
              'Bundle Windows Recovery image (Winre.wim) when accessible',
              style: TextStyle(color: pal.textPrimary, fontSize: 13),
            ),
            subtitle: Text(
              winre?.winreLocation.isNotEmpty == true
                  ? 'Detected: ${winre!.winreLocation}'
                  : 'Packages standalone PreserveDataStudio + engine DLLs + ExtData + launch scripts.',
              style: TextStyle(color: pal.textMuted, fontSize: 11.5),
            ),
          ),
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
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
        const SizedBox(width: 10),
        ElevatedButton.icon(
          style: primaryBtnStyle(pal),
          onPressed: _busy ? null : _createMedia,
          icon: const Icon(Icons.build_circle_rounded, size: 17),
          label: Text(_asIso ? 'Create Recovery ISO' : 'Create Recovery Media'),
        ),
      ],
    );
  }
}

// =============================================================================
// 2. IMPORT / EXPORT TASKS (Backup Profiles Portability)
// =============================================================================
class ImportExportTasksDialog extends StatefulWidget {
  final AppController controller;
  const ImportExportTasksDialog({super.key, required this.controller});

  @override
  State<ImportExportTasksDialog> createState() =>
      _ImportExportTasksDialogState();
}

class _ImportExportTasksDialogState extends State<ImportExportTasksDialog> {
  final Set<String> _selectedExportIds = {};
  final TextEditingController _importPathCtrl = TextEditingController();
  bool _overwrite = false;
  bool _busy = false;
  Map<String, dynamic>? _inspected;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    for (final p in widget.controller.profiles) {
      _selectedExportIds.add(p.id);
    }
  }

  @override
  void dispose() {
    _importPathCtrl.dispose();
    super.dispose();
  }

  Future<void> _exportTasks() async {
    final dest = widget.controller.saveFileDialog(
      title: 'Export Backup Tasks Bundle',
      filterName: 'Preserve Data Tasks (*.pdtasks.json;*.json)',
      filterSpec: '*.pdtasks.json;*.json',
      defaultExt: 'json',
      defaultFileName: 'preserve_tasks.pdtasks.json',
      initialDir: widget.controller.settings.defaultDestinationDirectory,
    );
    if (dest.isEmpty) return;

    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'export_tasks',
      'destPath': dest,
      'profileIds': _selectedExportIds.toList(),
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
    }
  }

  Future<void> _pickImportFile() async {
    final res = widget.controller.pickFiles('Select Task Bundle (.pdtasks.json)');
    if (res.isEmpty) return;
    _importPathCtrl.text = res.first;
    final insp = await widget.controller.execToolAction({
      'op': 'inspect_tasks',
      'srcPath': res.first,
    });
    if (mounted) {
      setState(() {
        _inspected = insp.extra;
        _result = insp.success ? null : insp;
      });
    }
  }

  Future<void> _importTasks() async {
    final path = _importPathCtrl.text.trim();
    if (path.isEmpty) return;
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'import_tasks',
      'srcPath': path,
      'overwriteExisting': _overwrite,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
        for (final p in widget.controller.profiles) {
          _selectedExportIds.add(p.id);
        }
      });
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    final profiles = widget.controller.profiles;

    return ToolDialogShell(
      pal: pal,
      icon: Icons.swap_vert_rounded,
      title: 'Import / Export Backup Tasks',
      subtitle:
          'Transfer automated backup profiles and schedules cleanly across workstations.',
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          toolFieldLabel(
              'Export Saved Profiles (${profiles.length} total):', pal),
          Container(
            height: 150,
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: profiles.isEmpty
                ? Center(
                    child: Text(
                      'No saved backup profiles yet. Create one in Backup Wizard or Profiles tab.',
                      style: TextStyle(color: pal.textMuted, fontSize: 12.5),
                    ),
                  )
                : ListView.builder(
                    itemCount: profiles.length,
                    itemBuilder: (_, idx) {
                      final p = profiles[idx];
                      final checked = _selectedExportIds.contains(p.id);
                      return CheckboxListTile(
                        dense: true,
                        value: checked,
                        onChanged: (v) {
                          setState(() {
                            if (v == true) {
                              _selectedExportIds.add(p.id);
                            } else {
                              _selectedExportIds.remove(p.id);
                            }
                          });
                        },
                        title: Text(p.name,
                            style: TextStyle(
                                color: pal.textPrimary, fontSize: 13)),
                        subtitle: Text(
                          '${p.backupTypeLabel} • ${p.sourcePaths.length} source(s) -> ${p.destinationDirectory}',
                          overflow: TextOverflow.ellipsis,
                          style:
                              TextStyle(color: pal.textMuted, fontSize: 11.5),
                        ),
                      );
                    },
                  ),
          ),
          const SizedBox(height: 10),
          ElevatedButton.icon(
            style: primaryBtnStyle(pal),
            onPressed: (_busy || profiles.isEmpty || _selectedExportIds.isEmpty)
                ? null
                : _exportTasks,
            icon: const Icon(Icons.upload_file_rounded, size: 17),
            label: Text(
                'Export ${_selectedExportIds.length} Selected Task(s)...'),
          ),
          const SizedBox(height: 18),
          Divider(height: 1, color: pal.borderSubtle),
          const SizedBox(height: 14),
          toolFieldLabel('Import Tasks From File (.pdtasks.json):', pal),
          Row(
            children: [
              Expanded(
                child: TextField(
                  controller: _importPathCtrl,
                  onChanged: (_) => setState(() {}),
                  decoration: const InputDecoration(
                      hintText: 'Choose exported tasks JSON file...'),
                ),
              ),
              const SizedBox(width: 8),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: _busy ? null : _pickImportFile,
                icon: const Icon(Icons.folder_open_rounded, size: 16),
                label: const Text('Browse...'),
              ),
            ],
          ),
          if (_inspected != null && (_inspected!['valid'] == true)) ...[
            const SizedBox(height: 8),
            Container(
              padding: const EdgeInsets.all(10),
              decoration: BoxDecoration(
                color: pal.accentSoft,
                borderRadius: BorderRadius.circular(8),
              ),
              child: Text(
                'Verified bundle: ${_inspected!['taskCount']} task(s) — ${(_inspected!['taskNames'] as List<dynamic>? ?? []).join(', ')}',
                style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
              ),
            ),
          ],
          CheckboxListTile(
            dense: true,
            contentPadding: EdgeInsets.zero,
            value: _overwrite,
            onChanged: (v) => setState(() => _overwrite = v ?? false),
            title: Text(
              'Overwrite existing tasks with the same ID',
              style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
            ),
          ),
          ElevatedButton.icon(
            style: successBtnStyle(pal),
            onPressed: (_busy || _importPathCtrl.text.trim().isEmpty)
                ? null
                : _importTasks,
            icon: const Icon(Icons.download_done_rounded, size: 17),
            label: const Text('Import Tasks Into Scheduler'),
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
// 3. MOUNT / UNMOUNT IMAGE (Virtual Windows Drive Letter via DefineDosDeviceW)
// =============================================================================
class MountImageDialog extends StatefulWidget {
  final AppController controller;
  const MountImageDialog({super.key, required this.controller});

  @override
  State<MountImageDialog> createState() => _MountImageDialogState();
}

class _MountImageDialogState extends State<MountImageDialog> {
  final TextEditingController _archCtrl = TextEditingController();
  final TextEditingController _passCtrl = TextEditingController();
  List<String> _freeLetters = [];
  List<MountedImageData> _mounted = [];
  String _selectedLetter = '';
  bool _busy = false;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    _refreshMounts();
  }

  @override
  void dispose() {
    _archCtrl.dispose();
    _passCtrl.dispose();
    super.dispose();
  }

  void _refreshMounts() {
    final st = widget.controller.getMountState();
    setState(() {
      _freeLetters = st.availableLetters;
      _mounted = st.mounted;
      if (_freeLetters.isNotEmpty && !_freeLetters.contains(_selectedLetter)) {
        _selectedLetter = _freeLetters.first;
      }
    });
  }

  Future<void> _mount() async {
    final p = _archCtrl.text.trim();
    if (p.isEmpty) return;
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'mount_image',
      'archivePath': p,
      'driveLetter': _selectedLetter,
      'password': _passCtrl.text,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
      _refreshMounts();
    }
  }

  Future<void> _unmount(String idOrDrive) async {
    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'unmount_image',
      'driveLetterOrId': idOrDrive,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
      _refreshMounts();
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    return ToolDialogShell(
      pal: pal,
      icon: Icons.storage_rounded,
      title: 'Mount / Unmount Image',
      subtitle:
          'Expose any .pdi backup image as a browsable Windows virtual drive letter (Explorer, CMD, Tools).',
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          toolFieldLabel('Select Backup Archive (.pdi / .pvault / .zip):', pal),
          Row(
            children: [
              Expanded(
                child: TextField(
                  controller: _archCtrl,
                  decoration: const InputDecoration(
                      hintText: 'Choose archive to mount...'),
                ),
              ),
              const SizedBox(width: 8),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: _busy
                    ? null
                    : () {
                        final p = widget.controller
                            .pickSingleArchive('Select Backup Image to Mount');
                        if (p != null) setState(() => _archCtrl.text = p);
                      },
                icon: const Icon(Icons.folder_open_rounded, size: 16),
                label: const Text('Browse...'),
              ),
            ],
          ),
          const SizedBox(height: 10),
          Row(
            children: [
              SizedBox(
                width: 170,
                child: DropdownButtonFormField<String>(
                  isExpanded: true,
                  initialValue:
                      _freeLetters.contains(_selectedLetter) ? _selectedLetter : null,
                  dropdownColor: pal.popupBg,
                  decoration:
                      const InputDecoration(labelText: 'Drive Letter'),
                  items: _freeLetters
                      .map((l) => DropdownMenuItem(value: l, child: Text(l)))
                      .toList(),
                  onChanged: (v) {
                    if (v != null) setState(() => _selectedLetter = v);
                  },
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: TextField(
                  controller: _passCtrl,
                  obscureText: true,
                  decoration: const InputDecoration(
                      labelText: 'Decryption Password (if encrypted)'),
                ),
              ),
              const SizedBox(width: 12),
              SizedBox(
                height: 40,
                child: ElevatedButton.icon(
                  style: primaryBtnStyle(pal),
                  onPressed:
                      (_busy || _freeLetters.isEmpty) ? null : _mount,
                  icon: const Icon(Icons.eject_rounded, size: 17),
                  label: const Text('Mount Drive'),
                ),
              ),
            ],
          ),
          const SizedBox(height: 16),
          toolFieldLabel('Mounted Virtual Drives (${_mounted.length}):', pal),
          Container(
            height: 170,
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: _mounted.isEmpty
                ? Center(
                    child: Text(
                      'No virtual backup drives currently mounted.',
                      style: TextStyle(color: pal.textMuted, fontSize: 12.5),
                    ),
                  )
                : ListView.builder(
                    itemCount: _mounted.length,
                    itemBuilder: (_, idx) {
                      final m = _mounted[idx];
                      return ListTile(
                        leading: PillBadge(
                          text: m.driveLetter,
                          bgColor: m.isActiveInOs
                              ? pal.successSoft
                              : pal.warningSoft,
                          textColor:
                              m.isActiveInOs ? pal.success : pal.warning,
                        ),
                        title: Text(
                          File(m.archivePath).uri.pathSegments.last,
                          style: TextStyle(
                              color: pal.textPrimary,
                              fontSize: 13,
                              fontWeight: FontWeight.w600),
                        ),
                        subtitle: Text(
                          '${m.fileCount} files • ${formatBytes(m.totalBytes)} • ${m.isActiveInOs ? 'Active in Windows Explorer' : 'Offline mapping'}',
                          style:
                              TextStyle(color: pal.textMuted, fontSize: 11.5),
                        ),
                        trailing: Row(
                          mainAxisSize: MainAxisSize.min,
                          children: [
                            if (m.isActiveInOs)
                              OutlinedButton(
                                style: secondaryBtnStyle(pal),
                                onPressed: () => widget.controller
                                    .openPathOrUrl('${m.driveLetter}\\'),
                                child: const Text('Open'),
                              ),
                            const SizedBox(width: 8),
                            ElevatedButton(
                              style: dangerBtnStyle(pal),
                              onPressed: _busy ? null : () => _unmount(m.id),
                              child: const Text('Unmount'),
                            ),
                          ],
                        ),
                      );
                    },
                  ),
          ),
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
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
      ],
    );
  }
}

// =============================================================================
// 4. MERGE IMAGE (Consolidate 2+ .pdi / Incremental Archives)
// =============================================================================
class MergeImageDialog extends StatefulWidget {
  final AppController controller;
  const MergeImageDialog({super.key, required this.controller});

  @override
  State<MergeImageDialog> createState() => _MergeImageDialogState();
}

class _MergeImageDialogState extends State<MergeImageDialog> {
  final List<String> _inputs = [];
  late final TextEditingController _outPathCtrl;
  final TextEditingController _profileNameCtrl =
      TextEditingController(text: 'Merged_Archive');
  final TextEditingController _srcPassCtrl = TextEditingController();
  final TextEditingController _outPassCtrl = TextEditingController();
  int _compressionLevel = 2;
  bool _encryptOut = false;
  bool _honorDeletions = true;
  bool _busy = false;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    _outPathCtrl = TextEditingController(
        text:
            '${widget.controller.settings.defaultDestinationDirectory}\\Merged_${DateTime.now().millisecondsSinceEpoch}.pdi');
  }

  @override
  void dispose() {
    _outPathCtrl.dispose();
    _profileNameCtrl.dispose();
    _srcPassCtrl.dispose();
    _outPassCtrl.dispose();
    super.dispose();
  }

  void _addArchives() {
    final picked =
        widget.controller.pickMultipleArchives('Select .pdi Archives to Merge');
    if (picked.isEmpty) return;
    setState(() {
      for (final p in picked) {
        if (!_inputs.contains(p)) _inputs.add(p);
      }
    });
  }

  Future<void> _runMerge() async {
    if (_inputs.length < 2 || _outPathCtrl.text.trim().isEmpty) return;
    setState(() {
      _busy = true;
      _result = null;
    });
    final passes = List<String>.filled(_inputs.length, _srcPassCtrl.text);
    final res = await widget.controller.execToolAction({
      'op': 'merge_images',
      'inputPaths': _inputs,
      'passwords': passes,
      'outputPath': _outPathCtrl.text.trim(),
      'profileName': _profileNameCtrl.text.trim(),
      'compressionLevel': _compressionLevel,
      'enableEncryption': _encryptOut,
      'outputPassword': _outPassCtrl.text,
      'honorDeletions': _honorDeletions,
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
    return ToolDialogShell(
      pal: pal,
      icon: Icons.merge_type_rounded,
      title: 'Merge Backup Images (.pdi)',
      subtitle:
          'Consolidate a Full + Incremental chain or multiple archives into a single sealed PDSEAL01 image.',
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                child: toolFieldLabel(
                    'Source Archives in Order (Base -> Latest) [${_inputs.length}]:',
                    pal),
              ),
              const SizedBox(width: 8),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: _busy ? null : _addArchives,
                icon: const Icon(Icons.add_rounded, size: 16),
                label: const Text('Add Archives...'),
              ),
              if (_inputs.isNotEmpty) ...[
                const SizedBox(width: 8),
                TextButton(
                  onPressed: _busy ? null : () => setState(() => _inputs.clear()),
                  child: const Text('Clear'),
                ),
              ],
            ],
          ),
          const SizedBox(height: 6),
          Container(
            height: 130,
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: _inputs.isEmpty
                ? Center(
                    child: Text(
                      'Click "Add Archives..." to select 2 or more .pdi backups.',
                      style: TextStyle(color: pal.textMuted, fontSize: 12.5),
                    ),
                  )
                : ListView.builder(
                    itemCount: _inputs.length,
                    itemBuilder: (_, idx) => ListTile(
                      dense: true,
                      leading: Text('#${idx + 1}',
                          style: TextStyle(
                              color: pal.accent, fontWeight: FontWeight.w700)),
                      title: Text(_inputs[idx],
                          overflow: TextOverflow.ellipsis,
                          style:
                              TextStyle(color: pal.textPrimary, fontSize: 12.5)),
                      trailing: IconButton(
                        icon: Icon(Icons.close_rounded,
                            size: 16, color: pal.textMuted),
                        onPressed: () =>
                            setState(() => _inputs.removeAt(idx)),
                      ),
                    ),
                  ),
          ),
          const SizedBox(height: 12),
          toolFieldLabel('Merged Output Archive Path (.pdi):', pal),
          Row(
            children: [
              Expanded(child: TextField(controller: _outPathCtrl)),
              const SizedBox(width: 8),
              OutlinedButton(
                style: secondaryBtnStyle(pal),
                onPressed: _busy
                    ? null
                    : () {
                        final p = widget.controller.saveFileDialog(
                          title: 'Save Merged Backup Image',
                          filterName: 'Preserve Data Backup (*.pdi)',
                          filterSpec: '*.pdi',
                          defaultExt: 'pdi',
                          defaultFileName: 'Merged_Backup.pdi',
                          initialDir: widget
                              .controller.settings.defaultDestinationDirectory,
                        );
                        if (p.isNotEmpty) setState(() => _outPathCtrl.text = p);
                      },
                child: const Text('Browse...'),
              ),
            ],
          ),
          const SizedBox(height: 10),
          Row(
            children: [
              Expanded(
                child: DropdownButtonFormField<int>(
                  isExpanded: true,
                  initialValue: _compressionLevel,
                  dropdownColor: pal.popupBg,
                  decoration:
                      const InputDecoration(labelText: 'Output Compression'),
                  items: const [
                    DropdownMenuItem(
                        value: 0,
                        child: Text('0 - Store (Fastest)',
                            overflow: TextOverflow.ellipsis)),
                    DropdownMenuItem(
                        value: 1,
                        child: Text('1 - Fast (XPRESS)',
                            overflow: TextOverflow.ellipsis)),
                    DropdownMenuItem(
                        value: 2,
                        child: Text('2 - Standard (DEFLATE)',
                            overflow: TextOverflow.ellipsis)),
                    DropdownMenuItem(
                        value: 3,
                        child: Text('3 - High (LZMA Fast)',
                            overflow: TextOverflow.ellipsis)),
                    DropdownMenuItem(
                        value: 4,
                        child: Text('4 - Ultra-Max (LZMA Deep)',
                            overflow: TextOverflow.ellipsis)),
                  ],
                  onChanged: (v) {
                    if (v != null) setState(() => _compressionLevel = v);
                  },
                ),
              ),
              const SizedBox(width: 12),
              Expanded(
                child: TextField(
                  controller: _srcPassCtrl,
                  obscureText: true,
                  decoration: const InputDecoration(
                      labelText: 'Source Password (optional)'),
                ),
              ),
            ],
          ),
          const SizedBox(height: 8),
          CheckboxListTile(
            dense: true,
            contentPadding: EdgeInsets.zero,
            value: _honorDeletions,
            onChanged: (v) => setState(() => _honorDeletions = v ?? true),
            title: Text(
              'Apply deletion tombstones recorded in incremental archives',
              style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
            ),
          ),
          CheckboxListTile(
            dense: true,
            contentPadding: EdgeInsets.zero,
            value: _encryptOut,
            onChanged: (v) => setState(() => _encryptOut = v ?? false),
            title: Text(
              'Encrypt merged output archive with AES-256 (PDCRYPT02)',
              style: TextStyle(color: pal.textPrimary, fontSize: 12.5),
            ),
          ),
          if (_encryptOut)
            TextField(
              controller: _outPassCtrl,
              obscureText: true,
              decoration:
                  const InputDecoration(labelText: 'Output Encryption Password'),
            ),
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
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
        const SizedBox(width: 10),
        ElevatedButton.icon(
          style: primaryBtnStyle(pal),
          onPressed: (_busy || _inputs.length < 2) ? null : _runMerge,
          icon: const Icon(Icons.merge_type_rounded, size: 17),
          label: const Text('Merge Images'),
        ),
      ],
    );
  }
}

// =============================================================================
// 5. DELETE IMAGE (Archive Catalog + Recycle Bin / Secure Shred)
// =============================================================================
class DeleteImageDialog extends StatefulWidget {
  final AppController controller;
  const DeleteImageDialog({super.key, required this.controller});

  @override
  State<DeleteImageDialog> createState() => _DeleteImageDialogState();
}

class _DeleteImageDialogState extends State<DeleteImageDialog> {
  final List<String> _scanDirs = [];
  List<ArchiveCatalogItemData> _items = [];
  bool _loading = true;
  bool _busy = false;
  bool _permanentShred = false;
  ToolActionResultData? _result;

  @override
  void initState() {
    super.initState();
    _rescan();
  }

  Future<void> _rescan() async {
    setState(() => _loading = true);
    final res = await widget.controller.scanArchiveCatalog(_scanDirs);
    if (mounted) {
      setState(() {
        _items = res;
        _loading = false;
      });
    }
  }

  Future<void> _deleteItem(ArchiveCatalogItemData item) async {
    if (_permanentShred || item.isChainParent) {
      final chainWarning = item.isChainParent
          ? '\n\nWarning: "${item.fileName}" is a base/chain parent archive. Deleting it may break dependent incremental or differential backups.'
          : '';
      final confirm = await showDialog<bool>(
        context: context,
        builder: (ctx) => AlertDialog(
          title: Text(_permanentShred
              ? 'Confirm Permanent Cryptographic Shred'
              : 'Delete Chain Parent Archive?'),
          content: Text(_permanentShred
              ? 'Permanently overwrite and erase "${item.fileName}"?\nThis cannot be undone and is not recoverable from Recycle Bin.$chainWarning'
              : 'Move "${item.fileName}" to Recycle Bin?$chainWarning'),
          actions: [
            TextButton(
                onPressed: () => Navigator.of(ctx).pop(false),
                child: const Text('Cancel')),
            ElevatedButton(
                onPressed: () => Navigator.of(ctx).pop(true),
                child: Text(_permanentShred
                    ? 'Shred Permanently'
                    : 'Move to Recycle Bin')),
          ],
        ),
      );
      if (confirm != true) return;
    }

    setState(() {
      _busy = true;
      _result = null;
    });
    final res = await widget.controller.execToolAction({
      'op': 'delete_image',
      'archivePath': item.archivePath,
      'permanentShred': _permanentShred,
    });
    if (mounted) {
      setState(() {
        _busy = false;
        _result = res;
      });
      await _rescan();
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    return ToolDialogShell(
      pal: pal,
      icon: Icons.delete_sweep_rounded,
      title: 'Delete / Shred Backup Images',
      subtitle:
          'Manage backup archives safely via Windows Recycle Bin or multi-pass cryptographic shredding.',
      headerTrailing: OutlinedButton.icon(
        style: secondaryBtnStyle(pal),
        onPressed: _busy ? null : _rescan,
        icon: const Icon(Icons.refresh_rounded, size: 15),
        label: const Text('Rescan'),
      ),
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Expanded(
                child: SwitchListTile(
                  dense: true,
                  contentPadding: EdgeInsets.zero,
                  value: _permanentShred,
                  onChanged: (v) => setState(() => _permanentShred = v),
                  title: Text(
                    _permanentShred
                        ? 'Mode: Permanent Cryptographic Shred (2-Pass Random + Zero)'
                        : 'Mode: Move to Windows Recycle Bin (Safe / Undoable)',
                    style: TextStyle(
                      color: _permanentShred ? pal.danger : pal.textPrimary,
                      fontSize: 13,
                      fontWeight: FontWeight.w600,
                    ),
                  ),
                ),
              ),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: _busy
                    ? null
                    : () {
                        final dir = widget.controller
                            .pickFolder('Add Backup Folder to Scan');
                        if (dir.isNotEmpty) {
                          _scanDirs.add(dir);
                          _rescan();
                        }
                      },
                icon: const Icon(Icons.create_new_folder_outlined, size: 16),
                label: const Text('Scan Folder...'),
              ),
            ],
          ),
          const SizedBox(height: 10),
          Container(
            height: 270,
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: _loading
                ? Center(child: CircularProgressIndicator(color: pal.accent))
                : _items.isEmpty
                    ? Center(
                        child: Text(
                          'No .pdi / .pvault / .zip backup files found in default vaults.',
                          style:
                              TextStyle(color: pal.textMuted, fontSize: 12.5),
                        ),
                      )
                    : ListView.builder(
                        itemCount: _items.length,
                        itemBuilder: (_, idx) {
                          final it = _items[idx];
                          return ListTile(
                            leading: PillBadge(
                              text: it.formatLabel,
                              bgColor: it.isEncrypted
                                  ? pal.warningSoft
                                  : pal.accentSoft,
                              textColor:
                                  it.isEncrypted ? pal.warning : pal.accent,
                            ),
                            title: Row(
                              children: [
                                Expanded(
                                  child: Text(
                                    it.fileName,
                                    overflow: TextOverflow.ellipsis,
                                    style: TextStyle(
                                        color: pal.textPrimary,
                                        fontSize: 13,
                                        fontWeight: FontWeight.w600),
                                  ),
                                ),
                                if (it.isChainParent)
                                  PillBadge(
                                    text: 'CHAIN BASE',
                                    bgColor: pal.warningSoft,
                                    textColor: pal.warning,
                                  ),
                              ],
                            ),
                            subtitle: Text(
                              '${formatBytes(it.fileSize)} • ${it.modifiedIso} • ${it.archivePath}',
                              overflow: TextOverflow.ellipsis,
                              style: TextStyle(
                                  color: pal.textMuted, fontSize: 11.5),
                            ),
                            trailing: ElevatedButton.icon(
                              style: dangerBtnStyle(pal),
                              onPressed:
                                  _busy ? null : () => _deleteItem(it),
                              icon: Icon(
                                _permanentShred
                                    ? Icons.delete_forever_rounded
                                    : Icons.delete_outline_rounded,
                                size: 15,
                              ),
                              label: Text(_permanentShred ? 'Shred' : 'Delete'),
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
// 6. CHECK IMAGE (Cryptographic Integrity Verification)
// =============================================================================
class CheckImageDialog extends StatefulWidget {
  final AppController controller;
  const CheckImageDialog({super.key, required this.controller});

  @override
  State<CheckImageDialog> createState() => _CheckImageDialogState();
}

class _CheckImageDialogState extends State<CheckImageDialog> {
  late final TextEditingController _pathCtrl;
  final TextEditingController _passCtrl = TextEditingController();
  bool _busy = false;
  HealthReportData? _report;

  @override
  void initState() {
    super.initState();
    _pathCtrl = TextEditingController(text: widget.controller.healthArchivePath);
  }

  @override
  void dispose() {
    _pathCtrl.dispose();
    _passCtrl.dispose();
    super.dispose();
  }

  Future<void> _verifyNow() async {
    final p = _pathCtrl.text.trim();
    if (p.isEmpty) return;
    setState(() {
      _busy = true;
      _report = null;
    });
    final rep = await widget.controller.verifyArchiveFile(p, _passCtrl.text);
    if (mounted) {
      setState(() {
        _busy = false;
        _report = rep;
      });
    }
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    final rep = _report;

    return ToolDialogShell(
      pal: pal,
      icon: Icons.fact_check_rounded,
      title: 'Check Backup Image Integrity',
      subtitle:
          'Verify PDSEAL01 / PDCRYPT02 header MAC, CRC32 block integrity, and SHA-256 checksums.',
      body: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          toolFieldLabel('Archive File (.pdi / .pvault / .zip):', pal),
          Row(
            children: [
              Expanded(
                child: TextField(
                  controller: _pathCtrl,
                  onChanged: (_) => setState(() {}),
                ),
              ),
              const SizedBox(width: 8),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: _busy
                    ? null
                    : () {
                        final p = widget.controller
                            .pickSingleArchive('Select Backup Archive to Verify');
                        if (p != null) setState(() => _pathCtrl.text = p);
                      },
                icon: const Icon(Icons.folder_open_rounded, size: 16),
                label: const Text('Browse...'),
              ),
            ],
          ),
          const SizedBox(height: 10),
          TextField(
            controller: _passCtrl,
            obscureText: true,
            decoration: const InputDecoration(
                labelText: 'Decryption Password (only if encrypted)'),
          ),
          if (_busy) ...[
            const SizedBox(height: 14),
            LinearProgressIndicator(color: pal.accent),
          ],
          if (rep != null) ...[
            const SizedBox(height: 14),
            Container(
              padding: const EdgeInsets.all(12),
              decoration: BoxDecoration(
                color: rep.overallArchiveHealthy
                    ? pal.successSoft
                    : pal.dangerSoft,
                borderRadius: BorderRadius.circular(10),
              ),
              child: Row(
                children: [
                  Icon(
                    rep.overallArchiveHealthy
                        ? Icons.verified_rounded
                        : Icons.error_outline_rounded,
                    color:
                        rep.overallArchiveHealthy ? pal.success : pal.danger,
                  ),
                  const SizedBox(width: 10),
                  Expanded(
                    child: Text(
                      '${rep.summaryMessage} (${rep.healthyEntries}/${rep.totalEntries} healthy • ${formatBytes(rep.totalBytes)})',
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
            if (rep.records.isNotEmpty) ...[
              const SizedBox(height: 8),
              Container(
                height: 170,
                decoration: BoxDecoration(
                  color: pal.cardBg,
                  borderRadius: BorderRadius.circular(8),
                  border: Border.all(color: pal.borderSubtle),
                ),
                child: ListView.builder(
                  itemCount: rep.records.length,
                  itemBuilder: (_, idx) {
                    final r = rep.records[idx];
                    return ListTile(
                      dense: true,
                      leading: Icon(
                        r.isHealthy ? Icons.check_circle_rounded : Icons.warning,
                        size: 16,
                        color: r.isHealthy ? pal.success : pal.danger,
                      ),
                      title: Text(r.relativePath,
                          overflow: TextOverflow.ellipsis,
                          style:
                              TextStyle(color: pal.textPrimary, fontSize: 12.5)),
                      trailing: Text(r.statusText,
                          style: TextStyle(
                              color: r.isHealthy ? pal.success : pal.danger,
                              fontSize: 11.5,
                              fontWeight: FontWeight.w600)),
                    );
                  },
                ),
              ),
            ],
          ],
        ],
      ),
      actions: [
        if (_pathCtrl.text.trim().isNotEmpty)
          OutlinedButton(
            style: secondaryBtnStyle(pal),
            onPressed: () {
              widget.controller.healthArchivePath = _pathCtrl.text.trim();
              widget.controller.healthPassword = _passCtrl.text;
              Navigator.of(context).pop();
              widget.controller.switchTab(AppTab.healthCheck);
              widget.controller.runHealthCheck();
            },
            child: const Text('Open in Health Center'),
          ),
        const SizedBox(width: 10),
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(context).pop(),
          child: const Text('Close'),
        ),
        const SizedBox(width: 10),
        ElevatedButton.icon(
          style: primaryBtnStyle(pal),
          onPressed: _busy ? null : _verifyNow,
          icon: const Icon(Icons.verified_user_rounded, size: 17),
          label: const Text('Run Verification'),
        ),
      ],
    );
  }
}
