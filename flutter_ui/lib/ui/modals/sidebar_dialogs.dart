import 'dart:io';
import 'package:flutter/material.dart';
import 'package:flutter/services.dart';
import '../../l10n/localization.dart';
import '../../services/github_issues.dart';
import '../../services/github_updater.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';
import 'settings_modals.dart';

// =============================================================================
// BUG REPORT POPUP (Connected to GitHub Issues as Open Issue)
// =============================================================================
Future<void> showBugReportDialog(
    BuildContext context, AppController controller) async {
  await showDialog<void>(
    context: context,
    builder: (_) => _BugReportDialog(controller: controller),
  );
}

class _BugReportDialog extends StatefulWidget {
  final AppController controller;
  const _BugReportDialog({required this.controller});

  @override
  State<_BugReportDialog> createState() => _BugReportDialogState();
}

class _BugReportDialogState extends State<_BugReportDialog> {
  final _titleCtrl = TextEditingController();
  final _descCtrl = TextEditingController();
  final _tokenCtrl = TextEditingController();
  bool _includeDiagnostics = true;
  bool _showTokenInput = false;
  bool _submitting = false;
  BugReportResult? _result;

  @override
  void dispose() {
    _titleCtrl.dispose();
    _descCtrl.dispose();
    _tokenCtrl.dispose();
    super.dispose();
  }

  String _repo() =>
      GitHubUpdater.extractOwnerRepo(widget.controller.extData.githubUrl);

  String _buildDiagnosticsText() {
    final c = widget.controller;
    return [
      'App: ${c.extData.appDisplayTitle}',
      'Version: ${c.extData.shortVersion} (Build ${c.extData.buildDate})',
      'OS: ${Platform.operatingSystem} ${Platform.operatingSystemVersion}',
      'CPU Threads: ${c.systemInfo.hwCores}',
      'Elevated (Admin): ${c.isProcessElevated}',
      'Background Engine: ${c.daemonStatus.running ? "Running" : "Stopped"}',
      'Theme ID: ${c.settings.themeId}',
      'Language: ${c.settings.languageCode}',
    ].join('\n');
  }

  Future<void> _submit() async {
    final title = _titleCtrl.text.trim();
    final desc = _descCtrl.text.trim();
    if (title.isEmpty || desc.isEmpty) {
      setState(() {
        _result = const BugReportResult(
          success: false,
          message: 'Please enter both a bug title and description.',
        );
      });
      return;
    }

    setState(() {
      _submitting = true;
      _result = null;
    });

    final body = GitHubIssuesService.composeBody(
      description: desc,
      diagnostics: _includeDiagnostics ? _buildDiagnosticsText() : '',
    );
    final res = await GitHubIssuesService.submitOpenIssue(
      repo: _repo(),
      title: title,
      body: body,
      token: _tokenCtrl.text.trim(),
    );

    if (!mounted) return;
    setState(() {
      _submitting = false;
      _result = res;
    });
    if (res.success) {
      widget.controller.showToast(res.message);
    }
  }

  void _openPrefilledInBrowser() {
    final body = GitHubIssuesService.composeBody(
      description: _descCtrl.text.trim(),
      diagnostics: _includeDiagnostics ? _buildDiagnosticsText() : '',
    );
    final url = GitHubIssuesService.buildNewIssueUrl(
      repo: _repo(),
      title: _titleCtrl.text.trim(),
      body: body,
    );
    widget.controller.openPathOrUrl(url);
  }

  @override
  Widget build(BuildContext context) {
    final pal = widget.controller.palette;
    final hasEnvToken = GitHubIssuesService.envToken != null;
    final res = _result;

    return Dialog(
      backgroundColor: pal.popupBg,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(14),
        side: BorderSide(color: pal.borderDefault),
      ),
      child: SizedBox(
        width: 640,
        child: Padding(
          padding: const EdgeInsets.all(24),
          child: SingleChildScrollView(
            child: Column(
              mainAxisSize: MainAxisSize.min,
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Row(
                  children: [
                    Expanded(
                      child: CardTitleRow(
                        icon: Icons.bug_report_rounded,
                        title: 'Report a Bug (GitHub Issues)',
                        accentColor: pal.danger,
                        pal: pal,
                      ),
                    ),
                    PillBadge(
                      text: _repo(),
                      bgColor: pal.accentSoft,
                      textColor: pal.accent,
                    ),
                  ],
                ),
                const SizedBox(height: 12),
                Divider(height: 1, color: pal.borderSubtle),
                const SizedBox(height: 14),
                Text(
                  'Bug Title *',
                  style: TextStyle(
                      color: pal.textSecondary,
                      fontSize: 13,
                      fontWeight: FontWeight.w600),
                ),
                const SizedBox(height: 6),
                TextField(
                  key: const Key('bug_report_title_field'),
                  controller: _titleCtrl,
                  onChanged: (_) => setState(() {}),
                  decoration: const InputDecoration(
                    hintText: 'Short summary of the bug...',
                  ),
                ),
                const SizedBox(height: 14),
                Text(
                  'Description & Steps to Reproduce *',
                  style: TextStyle(
                      color: pal.textSecondary,
                      fontSize: 13,
                      fontWeight: FontWeight.w600),
                ),
                const SizedBox(height: 6),
                TextField(
                  key: const Key('bug_report_desc_field'),
                  controller: _descCtrl,
                  maxLines: 6,
                  decoration: const InputDecoration(
                    hintText:
                        'Describe what happened, what you expected, and steps to reproduce...',
                  ),
                ),
                const SizedBox(height: 10),
                Row(
                  children: [
                    Checkbox(
                      value: _includeDiagnostics,
                      onChanged: (v) =>
                          setState(() => _includeDiagnostics = v ?? true),
                    ),
                    Expanded(
                      child: Text(
                        'Include system diagnostics (version, OS, CPU threads, engine state)',
                        style:
                            TextStyle(color: pal.textPrimary, fontSize: 12.5),
                      ),
                    ),
                  ],
                ),
                TextButton.icon(
                  onPressed: () =>
                      setState(() => _showTokenInput = !_showTokenInput),
                  icon: Icon(
                    _showTokenInput
                        ? Icons.expand_less_rounded
                        : Icons.key_rounded,
                    size: 16,
                    color: pal.textSecondary,
                  ),
                  label: Text(
                    hasEnvToken
                        ? 'GitHub token detected from PDS_GITHUB_TOKEN'
                        : 'Optional: GitHub token for direct open-issue push',
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(color: pal.textSecondary, fontSize: 12),
                  ),
                ),
                if (_showTokenInput) ...[
                  const SizedBox(height: 6),
                  TextField(
                    key: const Key('bug_report_token_field'),
                    controller: _tokenCtrl,
                    obscureText: true,
                    decoration: const InputDecoration(
                      hintText: 'ghp_... (issues:write permission)',
                    ),
                  ),
                  const SizedBox(height: 4),
                  Text(
                    'Used only in memory for this request; never saved to disk or bundled in the app.',
                    style: TextStyle(color: pal.textMuted, fontSize: 11.5),
                  ),
                ],
                if (res != null) ...[
                  const SizedBox(height: 12),
                  Container(
                    width: double.infinity,
                    padding: const EdgeInsets.all(12),
                    decoration: BoxDecoration(
                      color: res.success ? pal.successSoft : pal.warningSoft,
                      borderRadius: BorderRadius.circular(9),
                      border: Border.all(
                        color: (res.success ? pal.success : pal.warning)
                            .withValues(alpha: 0.5),
                      ),
                    ),
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          res.message,
                          style: TextStyle(
                            color: res.success ? pal.success : pal.textPrimary,
                            fontSize: 12.5,
                            fontWeight: FontWeight.w600,
                          ),
                        ),
                        if (res.success && res.issueUrl.isNotEmpty) ...[
                          const SizedBox(height: 6),
                          InkWell(
                            onTap: () =>
                                widget.controller.openPathOrUrl(res.issueUrl),
                            child: Text(
                              res.issueUrl,
                              style: TextStyle(
                                color: pal.accent,
                                fontSize: 12,
                                decoration: TextDecoration.underline,
                              ),
                            ),
                          ),
                        ],
                      ],
                    ),
                  ),
                ],
                const SizedBox(height: 16),
                Divider(height: 1, color: pal.borderSubtle),
                const SizedBox(height: 14),
                Wrap(
                  spacing: 10,
                  runSpacing: 8,
                  children: [
                    ElevatedButton.icon(
                      key: const Key('bug_report_submit_btn'),
                      style: primaryBtnStyle(pal),
                      onPressed: _submitting ? null : _submit,
                      icon: const Icon(Icons.send_rounded, size: 16),
                      label: Text(_submitting
                          ? 'Submitting...'
                          : 'Submit Bug Report'),
                    ),
                    if (_titleCtrl.text.trim().isNotEmpty ||
                        (res?.needsBrowserFallback ?? false))
                      OutlinedButton.icon(
                        key: const Key('bug_report_open_github_btn'),
                        style: secondaryBtnStyle(pal),
                        onPressed: _openPrefilledInBrowser,
                        icon: const Icon(Icons.open_in_new_rounded, size: 16),
                        label: const Text('Open on GitHub'),
                      ),
                    OutlinedButton(
                      style: secondaryBtnStyle(pal),
                      onPressed: () => Navigator.of(context).pop(),
                      child: const Text('Close'),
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

// =============================================================================
// ABOUT POPUP (Moved from Settings > Support, Updates & Diagnostics)
// =============================================================================
Future<void> showAboutDialogModal(
    BuildContext context, AppController controller) async {
  await showDialog<void>(
    context: context,
    builder: (ctx) => ListenableBuilder(
      listenable: controller,
      builder: (_, _) {
        final ctrl = controller;
        final pal = ctrl.palette;
        final l10n = Localization.instance;

        return Dialog(
          key: const Key('about_popup_dialog'),
          backgroundColor: pal.popupBg,
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(14),
            side: BorderSide(color: pal.borderDefault),
          ),
          child: ConstrainedBox(
            constraints: const BoxConstraints(maxWidth: 780, maxHeight: 620),
            child: Padding(
              padding: const EdgeInsets.all(18),
              child: Column(
                mainAxisSize: MainAxisSize.min,
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Row(
                    children: [
                      ClipRRect(
                        borderRadius: BorderRadius.circular(10),
                        child: Image.asset(
                          'assets/images/Preserve.png',
                          width: 32,
                          height: 32,
                          cacheWidth: 96,
                          cacheHeight: 96,
                          fit: BoxFit.cover,
                        ),
                      ),
                      const SizedBox(width: 10),
                      Expanded(
                        child: Column(
                          crossAxisAlignment: CrossAxisAlignment.start,
                          children: [
                            Text(
                              'About ${ctrl.extData.appName}',
                              style: TextStyle(
                                color: pal.textPrimary,
                                fontSize: 16.5,
                                fontWeight: FontWeight.w700,
                              ),
                            ),
                            Text(
                              'Updates, Support & Diagnostics',
                              style: TextStyle(
                                color: pal.textSecondary,
                                fontSize: 11.8,
                              ),
                            ),
                          ],
                        ),
                      ),
                      PillBadge(
                        text: ctrl.extData.shortVersion,
                        bgColor: pal.accentSoft,
                        textColor: pal.accent,
                      ),
                      const SizedBox(width: 6),
                      IconButton(
                        key: const Key('about_close_btn'),
                        tooltip: 'Close',
                        visualDensity: VisualDensity.compact,
                        onPressed: () => Navigator.of(ctx).pop(),
                        icon: Icon(Icons.close_rounded, color: pal.textMuted),
                      ),
                    ],
                  ),
                  const SizedBox(height: 10),
                  Divider(height: 1, color: pal.borderSubtle),
                  const SizedBox(height: 12),
                  Flexible(
                    child: SingleChildScrollView(
                      child: Column(
                        crossAxisAlignment: CrossAxisAlignment.stretch,
                        children: [
                          IntrinsicHeight(
                            child: Row(
                              crossAxisAlignment: CrossAxisAlignment.stretch,
                              children: [
                                Expanded(
                                  child: _AboutCard(
                                    pal: pal,
                                    icon: Icons.sync_rounded,
                                    iconColor: pal.accent,
                                    title: 'Software Updates',
                                    subtitle:
                                        'GitHub Releases (auto-download, install on restart).',
                                    trailing: PillBadge(
                                      text: ctrl.systemInfo.shortVersion,
                                      bgColor: pal.accentSoft,
                                      textColor: pal.accent,
                                    ),
                                    child: Column(
                                      crossAxisAlignment:
                                          CrossAxisAlignment.start,
                                      children: [
                                        Text(
                                          'Installed: ${ctrl.systemInfo.version}  •  ${ctrl.systemInfo.buildDate}',
                                          style: TextStyle(
                                              color: pal.textSecondary,
                                              fontSize: 12),
                                        ),
                                        const SizedBox(height: 10),
                                        DropdownButtonFormField<int>(
                                          initialValue:
                                              ctrl.settings.updateChannel == 1
                                                  ? 1
                                                  : 0,
                                          isExpanded: true,
                                          isDense: true,
                                          dropdownColor: pal.popupBg,
                                          style: TextStyle(
                                              color: pal.textPrimary,
                                              fontSize: 12.5),
                                          items: const [
                                            DropdownMenuItem(
                                                value: 0,
                                                child: Text(
                                                  'Stable Release (Recommended)',
                                                  overflow:
                                                      TextOverflow.ellipsis,
                                                )),
                                            DropdownMenuItem(
                                                value: 1,
                                                child: Text(
                                                  'Beta Release (Pre-release)',
                                                  overflow:
                                                      TextOverflow.ellipsis,
                                                )),
                                          ],
                                          onChanged: (v) {
                                            if (v != null) {
                                              ctrl.updateUpdateSettings(
                                                  channel: v);
                                            }
                                          },
                                        ),
                                        const SizedBox(height: 8),
                                        Row(
                                          children: [
                                            Expanded(
                                              child: Text(
                                                'Auto-check on startup',
                                                style: TextStyle(
                                                    color: pal.textPrimary,
                                                    fontSize: 12.2),
                                              ),
                                            ),
                                            Switch(
                                              value: ctrl.settings
                                                  .autoCheckUpdatesOnStartup,
                                              activeThumbColor: Colors.white,
                                              activeTrackColor: pal.accentBtn,
                                              onChanged: (v) =>
                                                  ctrl.updateUpdateSettings(
                                                      autoCheck: v),
                                            ),
                                          ],
                                        ),
                                        if (ctrl.isDownloadingUpdate) ...[
                                          const SizedBox(height: 6),
                                          LinearProgressIndicator(
                                            value:
                                                ctrl.updateDownloadProgress > 0
                                                    ? ctrl
                                                        .updateDownloadProgress
                                                    : null,
                                            color: pal.accent,
                                            backgroundColor: pal.windowBg,
                                          ),
                                          const SizedBox(height: 4),
                                          Text(
                                            'Downloading... ${(ctrl.updateDownloadProgress * 100).toStringAsFixed(0)}%',
                                            style: TextStyle(
                                                color: pal.accent,
                                                fontSize: 11.5),
                                          ),
                                        ] else if (ctrl
                                            .updateStatusMessage
                                            .isNotEmpty) ...[
                                          const SizedBox(height: 4),
                                          Text(
                                            ctrl.updateStatusMessage,
                                            style: TextStyle(
                                              color: ctrl.pendingUpdate != null
                                                  ? pal.success
                                                  : pal.textMuted,
                                              fontSize: 11.5,
                                            ),
                                          ),
                                        ],
                                        if (ctrl.pendingUpdate != null) ...[
                                          const SizedBox(height: 8),
                                          SizedBox(
                                            width: double.infinity,
                                            height: 32,
                                            child: ElevatedButton.icon(
                                              style: successBtnStyle(pal),
                                              onPressed:
                                                  ctrl.restartAndInstallUpdate,
                                              icon: const Icon(
                                                  Icons.restart_alt_rounded,
                                                  size: 16),
                                              label: Text(
                                                  'Restart & Install ${ctrl.pendingUpdate!.version}'),
                                            ),
                                          ),
                                        ],
                                        const SizedBox(height: 8),
                                        SizedBox(
                                          width: double.infinity,
                                          height: 32,
                                          child: ElevatedButton.icon(
                                            style: primaryBtnStyle(pal),
                                            onPressed: ctrl.isCheckingUpdate
                                                ? null
                                                : () => ctrl
                                                    .triggerCheckForUpdates(
                                                        showModal: true,
                                                        autoDownload: true),
                                            icon: const Icon(
                                                Icons.sync_rounded,
                                                size: 16),
                                            label: Text(ctrl.isCheckingUpdate
                                                ? 'Checking GitHub...'
                                                : 'Check GitHub Now'),
                                          ),
                                        ),
                                      ],
                                    ),
                                  ),
                                ),
                                const SizedBox(width: 12),
                                Expanded(
                                  child: _AboutCard(
                                    pal: pal,
                                    icon: Icons.support_agent_rounded,
                                    iconColor: pal.brandTeal,
                                    title: l10n.tr('SETTINGS_CONTACT'),
                                    subtitle:
                                        'Support channels and feedback.',
                                    child: Column(
                                      crossAxisAlignment:
                                          CrossAxisAlignment.start,
                                      children: [
                                        _AboutContactTile(
                                          icon: Icons.email_outlined,
                                          label: 'Support Email',
                                          value: ctrl.extData.supportEmail,
                                          pal: pal,
                                          onCopy: () {
                                            Clipboard.setData(ClipboardData(
                                                text: ctrl
                                                    .extData.supportEmail));
                                            ctrl.showToast(
                                                'Copied ${ctrl.extData.supportEmail} to clipboard');
                                          },
                                        ),
                                        const SizedBox(height: 6),
                                        _AboutContactTile(
                                          icon: Icons.language_rounded,
                                          label: 'Official Website',
                                          value: ctrl.extData.websiteUrl,
                                          pal: pal,
                                          onCopy: () => ctrl.openPathOrUrl(
                                              ctrl.extData.websiteUrl),
                                          copyIcon: Icons.open_in_new_rounded,
                                          copyTooltip: 'Open website',
                                        ),
                                        const SizedBox(height: 6),
                                        _AboutContactTile(
                                          icon: Icons.download_rounded,
                                          label: 'Download Link',
                                          value: ctrl.extData.downloadUrl,
                                          pal: pal,
                                          onCopy: () => ctrl.openPathOrUrl(
                                              ctrl.extData.downloadUrl),
                                          copyIcon: Icons.open_in_new_rounded,
                                          copyTooltip: 'Open download link',
                                        ),
                                        const SizedBox(height: 10),
                                        Row(
                                          children: [
                                            Expanded(
                                              child: SizedBox(
                                                height: 32,
                                                child: ElevatedButton.icon(
                                                  style: primaryBtnStyle(pal),
                                                  onPressed: () =>
                                                      ctrl.openPathOrUrl(ctrl
                                                          .extData.websiteUrl),
                                                  icon: const Icon(
                                                      Icons.public_rounded,
                                                      size: 15),
                                                  label: const Text(
                                                      'Visit Website'),
                                                ),
                                              ),
                                            ),
                                            const SizedBox(width: 8),
                                            Expanded(
                                              child: SizedBox(
                                                height: 32,
                                                child: OutlinedButton.icon(
                                                  style: secondaryBtnStyle(pal),
                                                  onPressed: () =>
                                                      showFeedbackDialog(
                                                          ctx, ctrl),
                                                  icon: const Icon(
                                                      Icons.feedback_rounded,
                                                      size: 15),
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
                          const SizedBox(height: 12),
                          _AboutCard(
                            pal: pal,
                            icon: Icons.monitor_heart_rounded,
                            iconColor: pal.success,
                            title: 'System Diagnostics',
                            subtitle:
                                '${ctrl.extData.appName} ${ctrl.extData.appVersion}',
                            trailing: StatusDotBadge(
                              text: 'Healthy',
                              bgColor: pal.successSoft,
                              dotColor: pal.success,
                              textColor: pal.success,
                            ),
                            child: Row(
                              children: [
                                Expanded(
                                  child: Column(
                                    children: [
                                      _AboutDiagRow(
                                        label: 'PC Name',
                                        value: Platform.localHostname,
                                        pal: pal,
                                      ),
                                      _AboutDiagRow(
                                        label: 'OS Version',
                                        value: Platform.operatingSystemVersion,
                                        pal: pal,
                                      ),
                                      _AboutDiagRow(
                                        label: 'CPU Threads',
                                        value:
                                            '${ctrl.systemInfo.hwCores} Threads',
                                        pal: pal,
                                        isLast: true,
                                      ),
                                    ],
                                  ),
                                ),
                                const SizedBox(width: 18),
                                Expanded(
                                  child: Column(
                                    children: [
                                      _AboutDiagRow(
                                        label: 'Shell (.pdi)',
                                        value: ctrl.systemInfo.isShellRegistered
                                            ? 'Registered'
                                            : 'Not Registered',
                                        pal: pal,
                                      ),
                                      _AboutDiagRow(
                                        label: 'Privileges',
                                        value: ctrl.isProcessElevated
                                            ? 'Administrator'
                                            : 'Standard User',
                                        pal: pal,
                                      ),
                                      _AboutDiagRow(
                                        label: 'Engine Bridge',
                                        value: 'C++20 (preserve_engine.dll)',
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
                      ),
                    ),
                  ),
                ],
              ),
            ),
          ),
        );
      },
    ),
  );
}

class _AboutCard extends StatelessWidget {
  final AppPalette pal;
  final IconData icon;
  final Color iconColor;
  final String title;
  final String subtitle;
  final Widget? trailing;
  final Widget child;

  const _AboutCard({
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

class _AboutContactTile extends StatelessWidget {
  final IconData icon;
  final String label;
  final String value;
  final AppPalette pal;
  final VoidCallback onCopy;
  final IconData copyIcon;
  final String copyTooltip;

  const _AboutContactTile({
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

class _AboutDiagRow extends StatelessWidget {
  final String label;
  final String value;
  final AppPalette pal;
  final bool isLast;

  const _AboutDiagRow({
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
