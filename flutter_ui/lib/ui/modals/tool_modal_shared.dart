import 'package:flutter/material.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

class ToolDialogShell extends StatelessWidget {
  final AppPalette pal;
  final IconData icon;
  final String title;
  final String subtitle;
  final Widget? headerTrailing;
  final Widget body;
  final List<Widget> actions;
  final double width;
  final double maxHeight;

  const ToolDialogShell({
    super.key,
    required this.pal,
    required this.icon,
    required this.title,
    required this.subtitle,
    this.headerTrailing,
    required this.body,
    required this.actions,
    this.width = 760,
    this.maxHeight = 640,
  });

  @override
  Widget build(BuildContext context) {
    return TweenAnimationBuilder<double>(
      tween: Tween(begin: 0.96, end: 1.0),
      duration: const Duration(milliseconds: 180),
      curve: Curves.easeOutCubic,
      builder: (context, t, child) {
        final opacity = ((t - 0.96) / 0.04).clamp(0.0, 1.0);
        return Opacity(
          opacity: opacity,
          child: Transform.scale(scale: t, child: child),
        );
      },
      child: Dialog(
        backgroundColor: pal.popupBg,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(14),
        side: BorderSide(color: pal.borderDefault),
      ),
      child: ConstrainedBox(
        constraints: BoxConstraints(maxWidth: width, maxHeight: maxHeight),
        child: Padding(
          padding: const EdgeInsets.all(22),
          child: Column(
            mainAxisSize: MainAxisSize.min,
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
                    child: Icon(icon, size: 22, color: pal.accent),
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
                            fontSize: 16.5,
                            fontWeight: FontWeight.w700,
                          ),
                        ),
                        const SizedBox(height: 2),
                        Text(
                          subtitle,
                          style: TextStyle(
                            color: pal.textSecondary,
                            fontSize: 12.5,
                          ),
                        ),
                      ],
                    ),
                  ),
                  ?headerTrailing,
                  const SizedBox(width: 6),
                  IconButton(
                    tooltip: 'Close',
                    onPressed: () => Navigator.of(context).pop(),
                    icon: Icon(Icons.close_rounded,
                        size: 20, color: pal.textSecondary),
                  ),
                ],
              ),
              const SizedBox(height: 12),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 14),
              Flexible(
                child: SingleChildScrollView(
                  child: body,
                ),
              ),
              const SizedBox(height: 14),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 12),
              Wrap(
                alignment: WrapAlignment.end,
                spacing: 8,
                runSpacing: 8,
                children: actions.where((w) => w is! SizedBox).toList(),
              ),
            ],
          ),
        ),
      ),
    ),
    );
  }
}

class ToolResultPanel extends StatelessWidget {
  final ToolActionResultData? result;
  final bool busy;
  final AppPalette pal;
  final AppController? controller;

  const ToolResultPanel({
    super.key,
    required this.result,
    required this.busy,
    required this.pal,
    this.controller,
  });

  @override
  Widget build(BuildContext context) {
    if (busy) {
      return Container(
        margin: const EdgeInsets.only(top: 14),
        padding: const EdgeInsets.all(14),
        decoration: BoxDecoration(
          color: pal.cardElevated,
          borderRadius: BorderRadius.circular(10),
          border: Border.all(color: pal.borderSubtle),
        ),
        child: Row(
          children: [
            SizedBox(
              width: 18,
              height: 18,
              child: CircularProgressIndicator(
                  strokeWidth: 2.2, color: pal.accent),
            ),
            const SizedBox(width: 12),
            Text(
              'Executing native operation... Please wait (UAC prompt may appear for system tools).',
              style: TextStyle(color: pal.textSecondary, fontSize: 12.5),
            ),
          ],
        ),
      );
    }

    final r = result;
    if (r == null) return const SizedBox.shrink();

    final ok = r.success;
    final tint = ok ? pal.success : pal.danger;
    final bg = ok ? pal.successSoft : pal.dangerSoft;

    return Container(
      margin: const EdgeInsets.only(top: 14),
      padding: const EdgeInsets.all(12),
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(10),
        border: Border.all(color: tint.withValues(alpha: 0.45)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Container(
                padding:
                    const EdgeInsets.symmetric(horizontal: 8, vertical: 3),
                decoration: BoxDecoration(
                  color: bg,
                  borderRadius: BorderRadius.circular(6),
                ),
                child: Text(
                  ok ? 'SUCCESS' : 'ATTENTION',
                  style: TextStyle(
                    color: tint,
                    fontSize: 11,
                    fontWeight: FontWeight.w700,
                  ),
                ),
              ),
              const SizedBox(width: 10),
              Expanded(
                child: Text(
                  r.summary,
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontSize: 13,
                    fontWeight: FontWeight.w600,
                  ),
                ),
              ),
              if (r.outputPath.isNotEmpty && controller != null)
                TextButton.icon(
                  onPressed: () => controller!.openPathOrUrl(r.outputPath),
                  icon: const Icon(Icons.folder_open_rounded, size: 15),
                  label: const Text('Open'),
                ),
            ],
          ),
          if (r.consoleOutput.trim().isNotEmpty) ...[
            const SizedBox(height: 8),
            ToolConsoleBox(text: r.consoleOutput.trim(), pal: pal, height: 110),
          ],
        ],
      ),
    );
  }
}

class ToolConsoleBox extends StatelessWidget {
  final String text;
  final AppPalette pal;
  final double height;

  const ToolConsoleBox({
    super.key,
    required this.text,
    required this.pal,
    this.height = 140,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      width: double.infinity,
      height: height,
      padding: const EdgeInsets.all(10),
      decoration: BoxDecoration(
        color: pal.inputBg,
        borderRadius: BorderRadius.circular(8),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: SingleChildScrollView(
        child: SelectableText(
          text,
          style: TextStyle(
            color: pal.textSecondary,
            fontFamily: 'Consolas',
            fontSize: 11.5,
            height: 1.4,
          ),
        ),
      ),
    );
  }
}

Widget toolFieldLabel(String text, AppPalette pal) => Padding(
      padding: const EdgeInsets.only(bottom: 6),
      child: Text(
        text,
        style: TextStyle(
          color: pal.textSecondary,
          fontSize: 12.5,
          fontWeight: FontWeight.w600,
        ),
      ),
    );
