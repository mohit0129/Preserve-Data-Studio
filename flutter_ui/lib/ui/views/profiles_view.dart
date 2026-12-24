import 'package:flutter/material.dart';
import '../../l10n/localization.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

class ProfilesView extends StatelessWidget {
  final AppController controller;
  const ProfilesView({super.key, required this.controller});

  Future<void> _openProfileEditor(
      BuildContext context, BackupProfileData initial) async {
    await showDialog<void>(
      context: context,
      builder: (_) => _ProfileEditorDialog(
        controller: controller,
        initial: initial,
      ),
    );
  }

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;
    final l10n = Localization.instance;
    final profiles = controller.profiles;

    return Padding(
      padding: const EdgeInsets.fromLTRB(24, 20, 24, 20),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          PageHeader(
            title: l10n.tr('PROF_TITLE'),
            subtitle: l10n.tr('PROF_SUBTITLE'),
            accentColor: pal.accent,
            pal: pal,
          ),
          Expanded(
            child: profiles.isEmpty
                ? Align(
                    alignment: Alignment.topCenter,
                    child: EmptyStateCard(
                      icon: Icons.schedule_rounded,
                      title: l10n.tr('PROF_EMPTY_TITLE'),
                      subtitle:
                          "Open the Backup Wizard and check 'Create / Configure Backup Automation (Profile)' to create an automated backup.",
                      pal: pal,
                    ),
                  )
                : Container(
                    decoration: BoxDecoration(
                      color: pal.cardBg,
                      borderRadius: BorderRadius.circular(12),
                      border: Border.all(color: pal.borderSubtle),
                    ),
                    clipBehavior: Clip.antiAlias,
                    child: Column(
                      children: [
                        Container(
                          color: pal.cardElevated,
                          padding: const EdgeInsets.symmetric(
                              horizontal: 14, vertical: 11),
                          child: Row(
                            children: [
                              _col(l10n.tr('COL_NAME'), 175, pal),
                              _col(l10n.tr('COL_TYPE'), 120, pal),
                              _col(l10n.tr('COL_SOURCES'), 90, pal),
                              _col(l10n.tr('COL_SCHEDULE'), 130, pal),
                              Expanded(
                                  child: _hdrText(
                                      l10n.tr('COL_LAST_RUN'), pal)),
                              _col(l10n.tr('COL_ACTIONS'), 270, pal),
                            ],
                          ),
                        ),
                        Expanded(
                          child: ListView.builder(
                            itemCount: profiles.length,
                            itemBuilder: (_, idx) {
                              final prof = profiles[idx];
                              return Container(
                                padding: const EdgeInsets.symmetric(
                                    horizontal: 14, vertical: 10),
                                decoration: BoxDecoration(
                                  border: Border(
                                      top: BorderSide(color: pal.borderSubtle)),
                                ),
                                child: Row(
                                  children: [
                                    SizedBox(
                                      width: 175,
                                      child: Text(
                                        prof.name,
                                        overflow: TextOverflow.ellipsis,
                                        style: TextStyle(
                                          color: pal.textPrimary,
                                          fontSize: 13.5,
                                          fontWeight: FontWeight.w600,
                                        ),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 120,
                                      child: Text(
                                          '${prof.backupTypeLabel} (L${prof.compressionLevel})',
                                          style: TextStyle(
                                              color: pal.textPrimary,
                                              fontSize: 13)),
                                    ),
                                    SizedBox(
                                      width: 90,
                                      child: Text(
                                        '${prof.sourcePaths.length} items',
                                        style: TextStyle(
                                            color: pal.textPrimary,
                                            fontSize: 13),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 130,
                                      child: prof.scheduleEnabled
                                          ? Align(
                                              alignment: Alignment.centerLeft,
                                              child: PillBadge(
                                                text:
                                                    'Every ${prof.scheduleIntervalMinutes}m',
                                                bgColor: pal.successSoft,
                                                textColor: pal.success,
                                              ),
                                            )
                                          : Text(l10n.tr('PROF_MANUAL'),
                                              style: TextStyle(
                                                  color: pal.textMuted,
                                                  fontSize: 12.5)),
                                    ),
                                    Expanded(
                                      child: Text(
                                        prof.lastRunStatus,
                                        style: TextStyle(
                                            color: pal.textSecondary,
                                            fontSize: 12.5),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 270,
                                      child: FittedBox(
                                        fit: BoxFit.scaleDown,
                                        alignment: Alignment.centerLeft,
                                        child: Row(
                                          mainAxisSize: MainAxisSize.min,
                                          children: [
                                            SizedBox(
                                              height: 30,
                                              child: ElevatedButton.icon(
                                                style: successBtnStyle(pal)
                                                    .copyWith(
                                                  padding:
                                                      WidgetStateProperty.all(
                                                          const EdgeInsets
                                                              .symmetric(
                                                              horizontal: 10)),
                                                ),
                                                onPressed: () => controller
                                                    .runProfile(prof.id),
                                                icon: const Icon(
                                                    Icons.play_arrow_rounded,
                                                    size: 15),
                                                label: Text(l10n.tr('BTN_RUN')),
                                              ),
                                            ),
                                            const SizedBox(width: 6),
                                            SizedBox(
                                              height: 30,
                                              child: OutlinedButton.icon(
                                                style: secondaryBtnStyle(pal)
                                                    .copyWith(
                                                  padding:
                                                      WidgetStateProperty.all(
                                                          const EdgeInsets
                                                              .symmetric(
                                                              horizontal: 10)),
                                                ),
                                                onPressed: () =>
                                                    _openProfileEditor(
                                                        context, prof),
                                                icon: const Icon(
                                                    Icons.edit_rounded,
                                                    size: 14),
                                                label:
                                                    Text(l10n.tr('BTN_EDIT')),
                                              ),
                                            ),
                                            const SizedBox(width: 6),
                                            SizedBox(
                                              height: 30,
                                              child: ElevatedButton.icon(
                                                style: dangerBtnStyle(pal)
                                                    .copyWith(
                                                  padding:
                                                      WidgetStateProperty.all(
                                                          const EdgeInsets
                                                              .symmetric(
                                                              horizontal: 10)),
                                                ),
                                                onPressed: () async {
                                                  final ok =
                                                      await showConfirmYesNoDialog(
                                                    context,
                                                    pal: pal,
                                                    title:
                                                        'Delete Backup Profile?',
                                                    message:
                                                        'Are you sure you want to delete "${prof.name}"?\nExisting backup archives will NOT be deleted.',
                                                    yesLabel: 'Yes, Delete',
                                                    noLabel: 'No',
                                                  );
                                                  if (ok) {
                                                    controller.deleteProfile(
                                                        prof.id);
                                                  }
                                                },
                                                icon: const Icon(
                                                    Icons.delete_rounded,
                                                    size: 14),
                                                label:
                                                    Text(l10n.tr('BTN_DELETE')),
                                              ),
                                            ),
                                          ],
                                        ),
                                      ),
                                    ),
                                  ],
                                ),
                              );
                            },
                          ),
                        ),
                      ],
                    ),
                  ),
          ),
        ],
      ),
    );
  }

  Widget _col(String text, double w, AppPalette pal) =>
      SizedBox(width: w, child: _hdrText(text, pal));

  Widget _hdrText(String text, AppPalette pal) => Text(
        text,
        style: TextStyle(
          color: pal.textSecondary,
          fontSize: 12,
          fontWeight: FontWeight.w700,
        ),
      );
}

class _ProfileEditorDialog extends StatefulWidget {
  final AppController controller;
  final BackupProfileData initial;

  const _ProfileEditorDialog({
    required this.controller,
    required this.initial,
  });

  @override
  State<_ProfileEditorDialog> createState() => _ProfileEditorDialogState();
}

class _ProfileEditorDialogState extends State<_ProfileEditorDialog> {
  static const _backupModeLabels = ['Full', 'Incremental', 'Differential'];
  static const _compLabels = [
    '0 - Fastest + Lowest Ratio (Raw Stream)',
    '1 - Fast + Low Ratio (XPRESS Huffman)',
    '2 - Standard (DEFLATE) [Recommended, Default]',
    '3 - High Speed + High Ratio (LZMA2 Dict)',
    '4 - Fast + Highest Ratio (Ultra LZMA2)',
  ];

  late final TextEditingController _nameCtrl;
  late final TextEditingController _destCtrl;
  late final TextEditingController _intervalCtrl;
  late final TextEditingController _passCtrl;
  late final List<String> _sources;
  late bool _schedEnabled;
  late int _backupType;
  late int _compressionLevel;
  late bool _enableEncryption;

  @override
  void initState() {
    super.initState();
    final p = widget.initial;
    _nameCtrl = TextEditingController(text: p.name);
    _destCtrl = TextEditingController(text: p.destinationDirectory);
    _intervalCtrl =
        TextEditingController(text: p.scheduleIntervalMinutes.toString());
    _passCtrl = TextEditingController(text: p.encryptionPassword);
    _sources = List<String>.from(p.sourcePaths);
    _schedEnabled = p.scheduleEnabled;
    _backupType = p.backupType.clamp(0, 2);
    _compressionLevel = p.compressionLevel.clamp(0, 4);
    _enableEncryption = p.enableEncryption;
  }

  @override
  void dispose() {
    _nameCtrl.dispose();
    _destCtrl.dispose();
    _intervalCtrl.dispose();
    _passCtrl.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    return Dialog(
      backgroundColor: pal.popupBg,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(14),
        side: BorderSide(color: pal.borderDefault),
      ),
      child: SizedBox(
        width: 680,
        child: ConstrainedBox(
          constraints: const BoxConstraints(maxHeight: 680),
          child: Padding(
            padding: const EdgeInsets.all(24),
            child: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                CardTitleRow(
                  icon: Icons.schedule_rounded,
                  title: 'Edit Backup Profile',
                  accentColor: pal.accent,
                  pal: pal,
                ),
                const SizedBox(height: 14),
                Flexible(
                  child: SingleChildScrollView(
                    child: Column(
                      mainAxisSize: MainAxisSize.min,
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text('Profile Name:',
                            style: TextStyle(
                                color: pal.textSecondary, fontSize: 13)),
                        const SizedBox(height: 5),
                        TextField(controller: _nameCtrl),
                        const SizedBox(height: 12),
                        Row(
                          children: [
                            Expanded(
                              child: Column(
                                crossAxisAlignment: CrossAxisAlignment.start,
                                children: [
                                  Text('Backup Mode:',
                                      style: TextStyle(
                                          color: pal.textSecondary,
                                          fontSize: 13)),
                                  const SizedBox(height: 5),
                                  DropdownButtonFormField<int>(
                                    key: const Key(
                                        'profile_backup_type_dropdown'),
                                    initialValue: _backupType,
                                    isExpanded: true,
                                    dropdownColor: pal.popupBg,
                                    style: TextStyle(
                                        color: pal.textPrimary, fontSize: 13),
                                    items: List.generate(
                                      _backupModeLabels.length,
                                      (i) => DropdownMenuItem(
                                        value: i,
                                        child: Text(
                                          _backupModeLabels[i],
                                          overflow: TextOverflow.ellipsis,
                                        ),
                                      ),
                                    ),
                                    onChanged: (v) => setState(
                                        () => _backupType = v ?? _backupType),
                                  ),
                                ],
                              ),
                            ),
                            const SizedBox(width: 12),
                            Expanded(
                              flex: 2,
                              child: Column(
                                crossAxisAlignment: CrossAxisAlignment.start,
                                children: [
                                  Text('Compression Level:',
                                      style: TextStyle(
                                          color: pal.textSecondary,
                                          fontSize: 13)),
                                  const SizedBox(height: 5),
                                  DropdownButtonFormField<int>(
                                    key: const Key(
                                        'profile_compression_dropdown'),
                                    initialValue: _compressionLevel,
                                    isExpanded: true,
                                    dropdownColor: pal.popupBg,
                                    style: TextStyle(
                                        color: pal.textPrimary, fontSize: 13),
                                    items: List.generate(
                                      _compLabels.length,
                                      (i) => DropdownMenuItem(
                                        value: i,
                                        child: Text(
                                          _compLabels[i],
                                          overflow: TextOverflow.ellipsis,
                                        ),
                                      ),
                                    ),
                                    onChanged: (v) => setState(() =>
                                        _compressionLevel =
                                            v ?? _compressionLevel),
                                  ),
                                ],
                              ),
                            ),
                          ],
                        ),
                        const SizedBox(height: 12),
                        Text(
                            'Source Folders & Files (${_sources.length} added):',
                            style: TextStyle(
                                color: pal.textSecondary, fontSize: 13)),
                        const SizedBox(height: 6),
                        Row(
                          children: [
                            OutlinedButton.icon(
                              style: secondaryBtnStyle(pal),
                              onPressed: () {
                                final folder = widget.controller
                                    .pickFolder('Select Source Folder');
                                if (folder.isNotEmpty) {
                                  setState(() => _sources.add(folder));
                                }
                              },
                              icon: const Icon(Icons.create_new_folder_rounded,
                                  size: 16),
                              label: const Text('Add Folder...'),
                            ),
                            const SizedBox(width: 8),
                            OutlinedButton.icon(
                              style: secondaryBtnStyle(pal),
                              onPressed: () {
                                final files = widget.controller
                                    .pickFiles('Select Files');
                                if (files.isNotEmpty) {
                                  setState(() => _sources.addAll(files));
                                }
                              },
                              icon:
                                  const Icon(Icons.note_add_rounded, size: 16),
                              label: const Text('Add Files...'),
                            ),
                            const SizedBox(width: 8),
                            OutlinedButton.icon(
                              style: secondaryBtnStyle(pal),
                              onPressed: _sources.isEmpty
                                  ? null
                                  : () async {
                                      final ok = await showConfirmYesNoDialog(
                                        context,
                                        pal: pal,
                                        title: 'Clear Source List?',
                                        message:
                                            'Remove all ${_sources.length} source entries from this profile?',
                                        yesLabel: 'Yes, Clear',
                                        noLabel: 'No',
                                      );
                                      if (ok && mounted) {
                                        setState(() => _sources.clear());
                                      }
                                    },
                              icon: const Icon(Icons.delete_outline_rounded,
                                  size: 16),
                              label: const Text('Clear'),
                            ),
                          ],
                        ),
                        const SizedBox(height: 8),
                        Container(
                          height: 105,
                          decoration: BoxDecoration(
                            color: pal.windowBg,
                            borderRadius: BorderRadius.circular(9),
                            border: Border.all(color: pal.borderSubtle),
                          ),
                          child: ListView.builder(
                            padding: const EdgeInsets.all(8),
                            itemCount: _sources.length,
                            itemBuilder: (_, idx) => Padding(
                              padding: const EdgeInsets.symmetric(vertical: 2),
                              child: Row(
                                children: [
                                  InkWell(
                                    onTap: () =>
                                        setState(() => _sources.removeAt(idx)),
                                    child: Icon(Icons.close_rounded,
                                        size: 16, color: pal.danger),
                                  ),
                                  const SizedBox(width: 8),
                                  Expanded(
                                    child: Text(
                                      _sources[idx],
                                      style: TextStyle(
                                          color: pal.textPrimary,
                                          fontSize: 12.5),
                                    ),
                                  ),
                                ],
                              ),
                            ),
                          ),
                        ),
                        const SizedBox(height: 12),
                        Text('Destination Vault Directory:',
                            style: TextStyle(
                                color: pal.textSecondary, fontSize: 13)),
                        const SizedBox(height: 5),
                        Row(
                          children: [
                            Expanded(child: TextField(controller: _destCtrl)),
                            const SizedBox(width: 8),
                            OutlinedButton.icon(
                              style: secondaryBtnStyle(pal),
                              onPressed: () {
                                final chosen = widget.controller
                                    .pickFolder('Select Destination Vault');
                                if (chosen.isNotEmpty) {
                                  _destCtrl.text = chosen;
                                }
                              },
                              icon: const Icon(Icons.folder_open_rounded,
                                  size: 16),
                              label: const Text('Browse...'),
                            ),
                          ],
                        ),
                        const SizedBox(height: 10),
                        InkWell(
                          borderRadius: BorderRadius.circular(6),
                          onTap: () => setState(
                              () => _enableEncryption = !_enableEncryption),
                          child: Row(
                            children: [
                              Checkbox(
                                key: const Key('profile_encrypt_checkbox'),
                                value: _enableEncryption,
                                onChanged: (v) => setState(
                                    () => _enableEncryption = v ?? false),
                              ),
                              const SizedBox(width: 4),
                              Text('Encrypt Backup with AES-256 Password',
                                  style: TextStyle(
                                      color: pal.textPrimary, fontSize: 13)),
                            ],
                          ),
                        ),
                        if (_enableEncryption) ...[
                          const SizedBox(height: 4),
                          TextField(
                            key: const Key('profile_password_field'),
                            controller: _passCtrl,
                            obscureText: true,
                            decoration: const InputDecoration(
                                hintText: 'Enter encryption password...'),
                          ),
                        ],
                        const SizedBox(height: 6),
                        InkWell(
                          borderRadius: BorderRadius.circular(6),
                          onTap: () =>
                              setState(() => _schedEnabled = !_schedEnabled),
                          child: Row(
                            children: [
                              Checkbox(
                                value: _schedEnabled,
                                onChanged: (v) => setState(
                                    () => _schedEnabled = v ?? false),
                              ),
                              const SizedBox(width: 4),
                              Text('Enable Recurring Automated Schedule',
                                  style: TextStyle(
                                      color: pal.textPrimary, fontSize: 13)),
                            ],
                          ),
                        ),
                        if (_schedEnabled) ...[
                          const SizedBox(height: 6),
                          Text('Interval (minutes):',
                              style: TextStyle(
                                  color: pal.textSecondary, fontSize: 12.5)),
                          const SizedBox(height: 4),
                          SizedBox(
                            width: 180,
                            child: TextField(
                              controller: _intervalCtrl,
                              keyboardType: TextInputType.number,
                            ),
                          ),
                        ],
                      ],
                    ),
                  ),
                ),
                const SizedBox(height: 14),
                Divider(height: 1, color: pal.borderSubtle),
                const SizedBox(height: 14),
                Row(
                  children: [
                    ElevatedButton.icon(
                      style: successBtnStyle(pal),
                      onPressed: () {
                        final interval =
                            int.tryParse(_intervalCtrl.text.trim()) ?? 60;
                        final cleanName = _nameCtrl.text.trim();
                        final initial = widget.initial;
                        initial.name =
                            cleanName.isEmpty ? 'Untitled Profile' : cleanName;
                        initial.backupType = _backupType;
                        initial.backupTypeLabel =
                            _backupModeLabels[_backupType];
                        initial.compressionLevel = _compressionLevel;
                        initial.enableEncryption = _enableEncryption;
                        initial.encryptionPassword =
                            _enableEncryption ? _passCtrl.text : '';
                        initial.sourcePaths = _sources;
                        initial.destinationDirectory = _destCtrl.text.trim();
                        initial.scheduleEnabled = _schedEnabled;
                        initial.scheduleIntervalMinutes =
                            interval < 1 ? 1 : interval;
                        widget.controller.saveProfile(initial);
                        Navigator.of(context).pop();
                      },
                      icon: const Icon(Icons.save_rounded, size: 17),
                      label: const Text('Save Profile'),
                    ),
                    const SizedBox(width: 10),
                    OutlinedButton(
                      style: secondaryBtnStyle(pal),
                      onPressed: () => Navigator.of(context).pop(),
                      child: const Text('Cancel'),
                    ),
                  ],
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}
