import 'package:flutter/material.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

Future<void> showFeedbackDialog(
    BuildContext context, AppController controller) async {
  final emailCtrl = TextEditingController();
  final msgCtrl = TextEditingController();
  final pal = controller.palette;

  await showDialog<void>(
    context: context,
    builder: (ctx) => Dialog(
      backgroundColor: pal.popupBg,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(14),
        side: BorderSide(color: pal.borderDefault),
      ),
      child: SizedBox(
        width: 600,
        child: Padding(
          padding: const EdgeInsets.all(24),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              CardTitleRow(
                icon: Icons.feedback_rounded,
                title: 'Contact Support & Submit Diagnostics',
                accentColor: pal.accent,
                pal: pal,
              ),
              const SizedBox(height: 12),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 14),
              Text('Your Email Address (Optional):',
                  style: TextStyle(color: pal.textSecondary, fontSize: 13)),
              const SizedBox(height: 6),
              TextField(
                controller: emailCtrl,
                decoration:
                    const InputDecoration(hintText: 'you@company.com'),
              ),
              const SizedBox(height: 14),
              Text('Describe your question, feature request, or issue:',
                  style: TextStyle(color: pal.textSecondary, fontSize: 13)),
              const SizedBox(height: 6),
              TextField(
                controller: msgCtrl,
                maxLines: 5,
                decoration: const InputDecoration(
                    hintText: 'Share diagnostic details...'),
              ),
              const SizedBox(height: 10),
              Text(
                'Note: A copy of this diagnostic log is saved locally in logs/diagnostics.log',
                style: TextStyle(color: pal.textMuted, fontSize: 12),
              ),
              const SizedBox(height: 16),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 14),
              Row(
                children: [
                  ElevatedButton.icon(
                    style: primaryBtnStyle(pal),
                    onPressed: () {
                      controller.submitDiagnosticReport(
                          emailCtrl.text, msgCtrl.text);
                      Navigator.of(ctx).pop();
                    },
                    icon: const Icon(Icons.check_rounded, size: 17),
                    label: const Text('Submit Diagnostic Report'),
                  ),
                  const SizedBox(width: 10),
                  OutlinedButton(
                    style: secondaryBtnStyle(pal),
                    onPressed: () => Navigator.of(ctx).pop(),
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
  emailCtrl.dispose();
  msgCtrl.dispose();
}

Future<void> showUpdateDialog(
    BuildContext context, AppController controller) async {
  await showDialog<void>(
    context: context,
    builder: (ctx) => ListenableBuilder(
      listenable: controller,
      builder: (_, _) {
        final p = controller.palette;
        final cur = controller.currentUpdateInfo;
        final hasError = cur.checkError.isNotEmpty;
        final ready = cur.readyToInstall && controller.pendingUpdate != null;
        final available = !cur.isUpToDate && !ready;

        final IconData headerIcon = ready
            ? Icons.system_update_alt_rounded
            : (hasError
                ? Icons.cloud_off_rounded
                : (available
                    ? Icons.new_releases_rounded
                    : Icons.check_circle_rounded));
        final Color headerColor = ready
            ? p.success
            : (hasError
                ? p.warning
                : (available ? p.accent : p.success));
        final String headerTitle = ready
            ? 'Update Ready to Install'
            : (hasError
                ? 'Could Not Check GitHub Releases'
                : (available
                    ? 'Update Available (${cur.shortVersion})'
                    : 'Software Is Up To Date'));

        return Dialog(
          backgroundColor: p.popupBg,
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(14),
            side: BorderSide(color: p.borderDefault),
          ),
          child: SizedBox(
            width: 640,
            child: Padding(
              padding: const EdgeInsets.all(24),
              child: Column(
                mainAxisSize: MainAxisSize.min,
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  CardTitleRow(
                    icon: headerIcon,
                    title: headerTitle,
                    accentColor: headerColor,
                    pal: p,
                  ),
                  const SizedBox(height: 12),
                  Divider(height: 1, color: p.borderSubtle),
                  const SizedBox(height: 14),
                  Text('Installed Version: ${cur.currentVersion}',
                      style: TextStyle(color: p.textPrimary, fontSize: 13.5)),
                  const SizedBox(height: 4),
                  Text('Latest GitHub Release: ${cur.latestVersion}',
                      style: TextStyle(color: p.textPrimary, fontSize: 13.5)),
                  const SizedBox(height: 4),
                  Text('Release Channel: ${cur.channelName}',
                      style: TextStyle(color: p.textSecondary, fontSize: 13)),
                  const SizedBox(height: 4),
                  Text('Release Date: ${cur.buildDate}',
                      style: TextStyle(color: p.textSecondary, fontSize: 13)),
                  if (controller.isDownloadingUpdate) ...[
                    const SizedBox(height: 14),
                    LinearProgressIndicator(
                      value: controller.updateDownloadProgress > 0
                          ? controller.updateDownloadProgress
                          : null,
                      color: p.accent,
                      backgroundColor: p.cardBg,
                    ),
                    const SizedBox(height: 6),
                    Text(
                      'Downloading from GitHub... ${(controller.updateDownloadProgress * 100).toStringAsFixed(0)}%',
                      style: TextStyle(color: p.accent, fontSize: 12.5),
                    ),
                  ] else if (controller.updateStatusMessage.isNotEmpty) ...[
                    const SizedBox(height: 10),
                    Text(
                      controller.updateStatusMessage,
                      style: TextStyle(
                        color: hasError
                            ? p.warning
                            : (ready ? p.success : p.textSecondary),
                        fontSize: 12.5,
                      ),
                    ),
                  ],
                  const SizedBox(height: 14),
                  Text('Release Notes:',
                      style: TextStyle(color: p.textSecondary, fontSize: 13)),
                  const SizedBox(height: 8),
                  Container(
                    width: double.infinity,
                    height: 180,
                    padding: const EdgeInsets.all(14),
                    decoration: BoxDecoration(
                      color: p.windowBg,
                      borderRadius: BorderRadius.circular(10),
                      border: Border.all(color: p.borderSubtle),
                    ),
                    child: SingleChildScrollView(
                      child: Text(
                        hasError
                            ? cur.checkError
                            : (cur.releaseNotes.isNotEmpty
                                ? cur.releaseNotes
                                : 'No release notes provided for this version.'),
                        style: TextStyle(
                            color: p.textPrimary, fontSize: 13, height: 1.5),
                      ),
                    ),
                  ),
                  const SizedBox(height: 16),
                  Divider(height: 1, color: p.borderSubtle),
                  const SizedBox(height: 14),
                  Wrap(
                    spacing: 10,
                    runSpacing: 8,
                    children: [
                      if (ready)
                        ElevatedButton.icon(
                          style: successBtnStyle(p),
                          onPressed: () {
                            Navigator.of(ctx).pop();
                            controller.restartAndInstallUpdate();
                          },
                          icon: const Icon(Icons.restart_alt_rounded, size: 17),
                          label: const Text('Restart & Install Update'),
                        )
                      else if (available && cur.assetDownloadUrl.isNotEmpty)
                        ElevatedButton.icon(
                          style: primaryBtnStyle(p),
                          onPressed: controller.isDownloadingUpdate
                              ? null
                              : () => controller.downloadAvailableUpdate(),
                          icon: const Icon(Icons.download_rounded, size: 17),
                          label: Text(controller.isDownloadingUpdate
                              ? 'Downloading...'
                              : 'Download Update'),
                        ),
                      OutlinedButton.icon(
                        style: secondaryBtnStyle(p),
                        onPressed: controller.isCheckingUpdate
                            ? null
                            : () => controller.triggerCheckForUpdates(
                                showModal: false),
                        icon: const Icon(Icons.sync_rounded, size: 17),
                        label: Text(controller.isCheckingUpdate
                            ? 'Checking...'
                            : 'Check Again'),
                      ),
                      OutlinedButton.icon(
                        style: secondaryBtnStyle(p),
                        onPressed: () => controller.openPathOrUrl(
                            cur.releaseUrl.isNotEmpty
                                ? cur.releaseUrl
                                : controller.extData.releaseNotesUrl),
                        icon: const Icon(Icons.public_rounded, size: 17),
                        label: const Text('Open GitHub Releases'),
                      ),
                      OutlinedButton(
                        style: secondaryBtnStyle(p),
                        onPressed: () => Navigator.of(ctx).pop(),
                        child: const Text('Close'),
                      ),
                    ],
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
