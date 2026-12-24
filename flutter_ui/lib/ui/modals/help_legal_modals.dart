import 'package:flutter/material.dart';
import '../../l10n/localization.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

Future<void> showHelpDialog(
    BuildContext context, AppController controller) async {
  await showDialog<void>(
    context: context,
    builder: (_) => _HelpDialog(controller: controller),
  );
}

Future<void> showTermsOfUseDialog(
    BuildContext context, AppController controller) async {
  await showDialog<void>(
    context: context,
    builder: (_) => _TermsOfUseDialog(controller: controller),
  );
}

class _HelpDialog extends StatefulWidget {
  final AppController controller;
  const _HelpDialog({required this.controller});

  @override
  State<_HelpDialog> createState() => _HelpDialogState();
}

class _HelpDialogState extends State<_HelpDialog> {
  int _tab = 0;

  @override
  Widget build(BuildContext context) {
    final ctrl = widget.controller;
    final pal = ctrl.palette;
    final sections = [
      (Icons.rocket_launch_rounded, 'Getting Started'),
      (Icons.cloud_upload_rounded, 'Backup & Compression'),
      (Icons.handyman_rounded, 'Other Tools'),
      (Icons.sync_rounded, 'Updates & Support'),
    ];

    return Dialog(
      backgroundColor: pal.popupBg,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(14),
        side: BorderSide(color: pal.borderDefault),
      ),
      child: ConstrainedBox(
        constraints: const BoxConstraints(maxWidth: 760, maxHeight: 580),
        child: Padding(
          padding: const EdgeInsets.all(22),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Row(
                children: [
                  Container(
                    width: 40,
                    height: 40,
                    decoration: BoxDecoration(
                      color: pal.accentSoft,
                      borderRadius: BorderRadius.circular(10),
                      border:
                          Border.all(color: pal.accent.withValues(alpha: 0.35)),
                    ),
                    child: Icon(Icons.help_outline_rounded,
                        size: 22, color: pal.accent),
                  ),
                  const SizedBox(width: 12),
                  Expanded(
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          Localization.instance.tr('HELP_TITLE'),
                          style: TextStyle(
                            color: pal.textPrimary,
                            fontSize: 16.5,
                            fontWeight: FontWeight.w700,
                          ),
                        ),
                        Text(
                          '${ctrl.extData.appName} • ${ctrl.extData.appVersion}',
                          style:
                              TextStyle(color: pal.textMuted, fontSize: 12.5),
                        ),
                      ],
                    ),
                  ),
                  IconButton(
                    tooltip: 'Refresh from GitHub',
                    onPressed: ctrl.isSyncingAppInfo
                        ? null
                        : () => ctrl.syncAppInfoFromGitHub(
                              showToastOnDone: true,
                            ),
                    icon: Icon(Icons.refresh_rounded, color: pal.accent),
                  ),
                  IconButton(
                    tooltip: 'Close',
                    onPressed: () => Navigator.of(context).pop(),
                    icon: Icon(Icons.close_rounded, color: pal.textSecondary),
                  ),
                ],
              ),
              const SizedBox(height: 14),
              ListenableBuilder(
                listenable: ctrl,
                builder: (_, _) {
                  if (ctrl.appInfoStatusNote.isEmpty &&
                      !ctrl.isSyncingAppInfo) {
                    return const SizedBox.shrink();
                  }
                  final col = ctrl.appInfoIsLive
                      ? pal.success
                      : (ctrl.appInfoIsRepoPrivate
                          ? pal.warning
                          : (ctrl.appInfoIsOffline ? pal.danger : pal.accent));
                  return Padding(
                    padding: const EdgeInsets.only(bottom: 10),
                    child: Container(
                      padding: const EdgeInsets.symmetric(
                          horizontal: 12, vertical: 7),
                      decoration: BoxDecoration(
                        color: col.withValues(alpha: 0.12),
                        borderRadius: BorderRadius.circular(8),
                        border: Border.all(color: col.withValues(alpha: 0.35)),
                      ),
                      child: Row(
                        children: [
                          Icon(
                            ctrl.appInfoIsLive
                                ? Icons.cloud_done_rounded
                                : Icons.info_outline_rounded,
                            size: 15,
                            color: col,
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: Text(
                              ctrl.appInfoStatusNote,
                              style: TextStyle(color: col, fontSize: 11.8),
                            ),
                          ),
                        ],
                      ),
                    ),
                  );
                },
              ),
              Wrap(
                spacing: 8,
                runSpacing: 8,
                children: [
                  for (var i = 0; i < sections.length; i++)
                    ChoiceChip(
                      avatar: Icon(
                        sections[i].$1,
                        size: 15,
                        color: _tab == i ? pal.accent : pal.textSecondary,
                      ),
                      label: Text(sections[i].$2),
                      selected: _tab == i,
                      onSelected: (_) => setState(() => _tab = i),
                    ),
                ],
              ),
              const SizedBox(height: 12),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 12),
              Expanded(
                child: SingleChildScrollView(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: [
                      if (ctrl.remoteHelpMarkdown.isNotEmpty)
                        _helpBlock(
                          pal,
                          'Synced Live from GitHub (HELP.md)',
                          ctrl.remoteHelpMarkdown,
                        ),
                      _buildTabContent(pal, ctrl),
                    ],
                  ),
                ),
              ),
              const SizedBox(height: 12),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 12),
              Wrap(
                spacing: 8,
                runSpacing: 8,
                alignment: WrapAlignment.spaceBetween,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  OutlinedButton.icon(
                    style: secondaryBtnStyle(pal),
                    onPressed: () =>
                        ctrl.openPathOrUrl(ctrl.extData.documentationUrl),
                    icon: const Icon(Icons.menu_book_rounded, size: 16),
                    label: const Text('Online Documentation'),
                  ),
                  OutlinedButton.icon(
                    style: secondaryBtnStyle(pal),
                    onPressed: () => ctrl.openPathOrUrl(ctrl.extData.githubUrl),
                    icon: const Icon(Icons.open_in_new_rounded, size: 16),
                    label: const Text('GitHub Repository'),
                  ),
                  ElevatedButton(
                    style: primaryBtnStyle(pal),
                    onPressed: () => Navigator.of(context).pop(),
                    child: const Text('Close'),
                  ),
                ],
              ),
            ],
          ),
        ),
      ),
    );
  }

  Widget _buildTabContent(AppPalette pal, AppController ctrl) {
    switch (_tab) {
      case 0:
        return Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            _helpBlock(
              pal,
              '1. Create Your First Backup',
              'Open the Backup tab, pick the folders or files you want to protect, choose a destination vault directory, pick a compression tier, and start the backup. You can optionally enable AES-256 encryption (PDCRYPT02) and schedule automatic runs as a Profile.',
            ),
            _helpBlock(
              pal,
              '2. Restore Files Anytime',
              'Open the Restore tab and select any .pdi, .pvault, or .zip archive. Enter the decryption password if protected, browse the folder tree, and restore either the entire archive or selected files only.',
            ),
            _helpBlock(
              pal,
              '3. Verify Archive Integrity',
              'Use Health Check (or Other Tools -> Check Image) to validate PDSEAL01 / PDCRYPT02 sealing, CRC32 block integrity, and SHA-256 checksums without modifying your files.',
            ),
            _helpBlock(
              pal,
              '4. Administrator Mode',
              'Preserve Data Studio runs elevated as Administrator so Windows recovery operations (BCD boot menu, raw disk MBR inspection, VSS/WMI repair, and volume formatting) work reliably.',
            ),
          ],
        );
      case 1:
        return Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            _helpBlock(
              pal,
              'PDSIMG05 Multi-Core Archive Format',
              'Backups are stored in bounded-RAM chunked containers with FastCDC content-defined deduplication and single-pass SHA-256 hashing.',
            ),
            _helpBlock(
              pal,
              '5 Compression Tiers',
              '• 0 — Store: Fastest, zero compression overhead.\n• 1 — Fast (XPRESS): Low CPU usage for rapid backups.\n• 2 — Standard (DEFLATE): Balanced speed and ratio.\n• 3 — Maximum (LZMA Fast): Stronger compression.\n• 4 — Extreme (LZMA Deep): Highest space savings.',
            ),
            _helpBlock(
              pal,
              'Backup Modes',
              'Choose Full backups for standalone images, Incremental backups to save only changes since the previous backup, or Differential backups relative to the base Full archive.',
            ),
          ],
        );
      case 2:
        return Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            _helpBlock(
              pal,
              'Recovery & Boot Utilities',
              '• Emergency Disk: Build a pure C++ ISO-9660 + Joliet rescue image or portable USB kit.\n• Add Boot Menu: Manage Windows BCD recovery entries safely with automatic BCD backup.\n• PXE Server: Built-in UDP TFTP + ProxyDHCP server for network recovery.',
            ),
            _helpBlock(
              pal,
              'Archive & Storage Maintenance',
              '• Mount/Unmount Image: Mount .pdi archives as browsable Windows virtual drives.\n• Merge Image: Consolidate Full + Incremental chains into one sealed .pdi image.\n• Delete Image, Check Image, Import/Export Tasks, and Storage Path Management.',
            ),
            _helpBlock(
              pal,
              'Disk & Windows Service Repair',
              '• Wipe Drive: Free-space wipe, secure folder shred, and non-system drive formatting.\n• Rebuild MBR: Inspect Sector 0 (0x55AA), back up MBR binaries, and repair boot sectors.\n• Repair VSS / Repair WMI: Diagnose and repair Windows snapshot and WMI repositories.\n• View Logs: Inspect, filter, and export combined system and audit logs.',
            ),
          ],
        );
      case 3:
      default:
        return Column(
          crossAxisAlignment: CrossAxisAlignment.start,
          children: [
            _helpBlock(
              pal,
              'Automatic GitHub Updates',
              'When enabled in Settings, Preserve Data Studio checks GitHub Releases (${ctrl.extData.githubUrl}) on startup. If a newer release with a Windows package is found, it downloads automatically in the background and installs when you restart the application.',
            ),
            _helpBlock(
              pal,
              'Logs & Diagnostics',
              'System tool logs, diagnostics reports, and operations history are saved locally and can be inspected or exported from Other Tools -> View Logs.',
            ),
            _helpBlock(
              pal,
              'Support Contact',
              'Email: ${ctrl.extData.supportEmail}\nReleases: ${ctrl.extData.releaseNotesUrl}',
            ),
          ],
        );
    }
  }

  Widget _helpBlock(AppPalette pal, String heading, String body) => Padding(
        padding: const EdgeInsets.only(bottom: 14),
        child: Container(
          width: double.infinity,
          padding: const EdgeInsets.all(14),
          decoration: BoxDecoration(
            color: pal.cardBg,
            borderRadius: BorderRadius.circular(10),
            border: Border.all(color: pal.borderSubtle),
          ),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Text(
                heading,
                style: TextStyle(
                  color: pal.textPrimary,
                  fontSize: 13.5,
                  fontWeight: FontWeight.w700,
                ),
              ),
              const SizedBox(height: 6),
              Text(
                body,
                style: TextStyle(
                  color: pal.textSecondary,
                  fontSize: 12.5,
                  height: 1.5,
                ),
              ),
            ],
          ),
        ),
      );
}

class _TermsOfUseDialog extends StatelessWidget {
  final AppController controller;
  const _TermsOfUseDialog({required this.controller});

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;
    final ext = controller.extData;

    final clauses = <(String, String)>[
      (
        '1. Acceptance of Terms & License Grant',
        'By installing, launching, or using ${ext.appName} ("the Software"), you agree to these Terms of Use. ${ext.publisher} grants you a non-exclusive, revocable license to use the Software on Windows systems you own or are authorized to administer, subject to applicable law.',
      ),
      (
        '2. Local Data Processing & Privacy',
        'All backup, compression, encryption, restoration, mounting, and integrity verification operations run locally on your machine. The Software does not upload your personal files, encryption passwords, or backup archives to external servers. If you lose an encryption password (PDCRYPT02), encrypted archives cannot be recovered.',
      ),
      (
        '3. Administrator Privileges & Destructive Utilities',
        'The Software requests Windows Administrator elevation to access system recovery and disk utilities. Features such as Wipe Drive, Secure Folder Shred, Format Drive, Add/Remove Boot Menu (BCD), Rebuild MBR, and WMI/VSS Repository Repair perform permanent or system-level changes. Always verify target drives and back up critical data before executing destructive operations.',
      ),
      (
        '4. Automatic Updates from GitHub Releases',
        'When automatic updates are enabled, the Software connects over HTTPS directly to the configured GitHub Releases repository (${ext.githubUrl}) solely to check for newer versions and download official release packages for installation upon restart. You may disable automatic startup checks at any time in Settings -> Support, Updates & Diagnostics.',
      ),
      (
        '5. Warranty Disclaimer',
        'THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE, AND NON-INFRINGEMENT. You assume all responsibility for verifying that your backups are healthy and restorable.',
      ),
      (
        '6. Limitation of Liability',
        'To the maximum extent permitted by law, ${ext.publisher} and contributors shall not be liable for any direct, indirect, incidental, special, or consequential damages, including data loss, business interruption, or system downtime arising from the use or inability to use the Software.',
      ),
      (
        '7. Ownership & Contact',
        '${ext.copyright}. All trademarks and product names remain the property of their respective owners. For support or inquiries regarding these Terms, contact ${ext.supportEmail} or visit ${ext.githubUrl}.',
      ),
    ];

    return Dialog(
      backgroundColor: pal.popupBg,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(14),
        side: BorderSide(color: pal.borderDefault),
      ),
      child: ConstrainedBox(
        constraints: const BoxConstraints(maxWidth: 740, maxHeight: 590),
        child: Padding(
          padding: const EdgeInsets.all(22),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: [
              Row(
                children: [
                  Container(
                    width: 40,
                    height: 40,
                    decoration: BoxDecoration(
                      color: pal.accentSoft,
                      borderRadius: BorderRadius.circular(10),
                      border:
                          Border.all(color: pal.accent.withValues(alpha: 0.35)),
                    ),
                    child: Icon(Icons.gavel_rounded,
                        size: 22, color: pal.accent),
                  ),
                  const SizedBox(width: 12),
                  Expanded(
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          Localization.instance.tr('TERMS_TITLE'),
                          style: TextStyle(
                            color: pal.textPrimary,
                            fontSize: 16.5,
                            fontWeight: FontWeight.w700,
                          ),
                        ),
                        Text(
                          '${ext.appName} • Effective 2026 • ${ext.publisher}',
                          style:
                              TextStyle(color: pal.textMuted, fontSize: 12.5),
                        ),
                      ],
                    ),
                  ),
                  IconButton(
                    tooltip: 'Refresh from GitHub',
                    onPressed: controller.isSyncingAppInfo
                        ? null
                        : () => controller.syncAppInfoFromGitHub(
                              showToastOnDone: true,
                            ),
                    icon: Icon(Icons.refresh_rounded, color: pal.accent),
                  ),
                  IconButton(
                    tooltip: 'Close',
                    onPressed: () => Navigator.of(context).pop(),
                    icon: Icon(Icons.close_rounded, color: pal.textSecondary),
                  ),
                ],
              ),
              const SizedBox(height: 12),
              ListenableBuilder(
                listenable: controller,
                builder: (_, _) {
                  if (controller.appInfoStatusNote.isEmpty &&
                      !controller.isSyncingAppInfo) {
                    return const SizedBox.shrink();
                  }
                  final col = controller.appInfoIsLive
                      ? pal.success
                      : (controller.appInfoIsRepoPrivate
                          ? pal.warning
                          : (controller.appInfoIsOffline
                              ? pal.danger
                              : pal.accent));
                  return Padding(
                    padding: const EdgeInsets.only(bottom: 10),
                    child: Container(
                      padding: const EdgeInsets.symmetric(
                          horizontal: 12, vertical: 7),
                      decoration: BoxDecoration(
                        color: col.withValues(alpha: 0.12),
                        borderRadius: BorderRadius.circular(8),
                        border: Border.all(color: col.withValues(alpha: 0.35)),
                      ),
                      child: Row(
                        children: [
                          Icon(
                            controller.appInfoIsLive
                                ? Icons.cloud_done_rounded
                                : Icons.info_outline_rounded,
                            size: 15,
                            color: col,
                          ),
                          const SizedBox(width: 8),
                          Expanded(
                            child: Text(
                              controller.appInfoStatusNote,
                              style: TextStyle(color: col, fontSize: 11.8),
                            ),
                          ),
                        ],
                      ),
                    ),
                  );
                },
              ),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 12),
              Expanded(
                child: SingleChildScrollView(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.stretch,
                    children: [
                      if (controller.remoteTermsMarkdown.isNotEmpty)
                        Padding(
                          padding: const EdgeInsets.only(bottom: 12),
                          child: Container(
                            padding: const EdgeInsets.all(14),
                            decoration: BoxDecoration(
                              color: pal.accentSoft,
                              borderRadius: BorderRadius.circular(10),
                              border: Border.all(
                                  color: pal.accent.withValues(alpha: 0.35)),
                            ),
                            child: Text(
                              controller.remoteTermsMarkdown,
                              style: TextStyle(
                                color: pal.textPrimary,
                                fontSize: 12.2,
                                height: 1.45,
                              ),
                            ),
                          ),
                        ),
                      for (final (title, body) in clauses)
                        Padding(
                          padding: const EdgeInsets.only(bottom: 12),
                          child: Container(
                            padding: const EdgeInsets.all(14),
                            decoration: BoxDecoration(
                              color: pal.cardBg,
                              borderRadius: BorderRadius.circular(10),
                              border: Border.all(color: pal.borderSubtle),
                            ),
                            child: Column(
                              crossAxisAlignment: CrossAxisAlignment.start,
                              children: [
                                Text(
                                  title,
                                  style: TextStyle(
                                    color: pal.textPrimary,
                                    fontSize: 13.5,
                                    fontWeight: FontWeight.w700,
                                  ),
                                ),
                                const SizedBox(height: 5),
                                Text(
                                  body,
                                  style: TextStyle(
                                    color: pal.textSecondary,
                                    fontSize: 12.5,
                                    height: 1.5,
                                  ),
                                ),
                              ],
                            ),
                          ),
                        ),
                    ],
                  ),
                ),
              ),
              const SizedBox(height: 12),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 12),
              Wrap(
                spacing: 8,
                runSpacing: 8,
                alignment: WrapAlignment.spaceBetween,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  Text(
                    ext.copyright,
                    style: TextStyle(color: pal.textMuted, fontSize: 12),
                  ),
                  ElevatedButton(
                    style: primaryBtnStyle(pal),
                    onPressed: () => Navigator.of(context).pop(),
                    child: const Text('I Understand & Close'),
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
