import 'package:flutter/material.dart';
import '../../l10n/localization.dart';
import '../../models/engine_models.dart';
import '../../theme/app_theme.dart';

class BackupModeCard extends StatefulWidget {
  final IconData icon;
  final String title;
  final String subtitle;
  final bool selected;
  final bool recommended;
  final Color accentColor;
  final AppPalette pal;
  final VoidCallback onTap;

  const BackupModeCard({
    super.key,
    required this.icon,
    required this.title,
    required this.subtitle,
    required this.selected,
    this.recommended = false,
    required this.accentColor,
    required this.pal,
    required this.onTap,
  });

  @override
  State<BackupModeCard> createState() => _BackupModeCardState();
}

class _BackupModeCardState extends State<BackupModeCard> {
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
                      if (widget.recommended) ...[
                        const SizedBox(width: 8),
                        PillBadge(
                          text: Localization.instance.tr('WIZ_RECOMMENDED'),
                          bgColor: widget.accentColor.withValues(alpha: 0.16),
                          textColor: widget.accentColor,
                        ),
                      ],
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

class SystemImageProgressBar extends StatelessWidget {
  final SystemImageProgressData prog;
  final AppPalette pal;
  final VoidCallback onCancel;

  const SystemImageProgressBar({
    super.key,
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
