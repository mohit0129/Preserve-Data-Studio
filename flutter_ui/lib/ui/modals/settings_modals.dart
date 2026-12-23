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
  final pal = controller.palette;
  final info = controller.currentUpdateInfo;

  await showDialog<void>(
    context: context,
    builder: (ctx) => ListenableBuilder(
      listenable: controller,
      builder: (_, _) {
        final p = controller.palette;
        final cur = controller.currentUpdateInfo;
        return Dialog(
          backgroundColor: p.popupBg,
          shape: RoundedRectangleBorder(
            borderRadius: BorderRadius.circular(14),
            side: BorderSide(color: p.borderDefault),
          ),
          child: SizedBox(
            width: 620,
            child: Padding(
              padding: const EdgeInsets.all(24),
              child: Column(
                mainAxisSize: MainAxisSize.min,
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  CardTitleRow(
                    icon: Icons.check_circle_rounded,
                    title: 'Software Is Up To Date',
                    accentColor: pal.success,
                    pal: p,
                  ),
                  const SizedBox(height: 12),
                  Divider(height: 1, color: p.borderSubtle),
                  const SizedBox(height: 14),
                  Text('Installed Version: ${cur.currentVersion}',
                      style: TextStyle(color: p.textPrimary, fontSize: 13.5)),
                  const SizedBox(height: 4),
                  Text('Release Channel: ${cur.channelName}',
                      style: TextStyle(color: p.textPrimary, fontSize: 13.5)),
                  const SizedBox(height: 4),
                  Text('Build Release Date: ${cur.buildDate}',
                      style: TextStyle(color: p.textSecondary, fontSize: 13)),
                  const SizedBox(height: 14),
                  Text("What's New in this Enterprise Edition:",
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
                        info.releaseNotes,
                        style: TextStyle(
                            color: p.textPrimary, fontSize: 13, height: 1.5),
                      ),
                    ),
                  ),
                  const SizedBox(height: 16),
                  Divider(height: 1, color: p.borderSubtle),
                  const SizedBox(height: 14),
                  Row(
                    children: [
                      ElevatedButton.icon(
                        style: primaryBtnStyle(p),
                        onPressed: controller.isCheckingUpdate
                            ? null
                            : () => controller.triggerCheckForUpdates(
                                showModal: false),
                        icon: const Icon(Icons.sync_rounded, size: 17),
                        label: Text(controller.isCheckingUpdate
                            ? 'Checking...'
                            : 'Check Again'),
                      ),
                      const SizedBox(width: 10),
                      OutlinedButton.icon(
                        style: secondaryBtnStyle(p),
                        onPressed: () => controller
                            .openPathOrUrl(controller.extData.releaseNotesUrl),
                        icon: const Icon(Icons.public_rounded, size: 17),
                        label: const Text('Visit Release Notes'),
                      ),
                      const SizedBox(width: 10),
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
