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
        scale: _hovered && !active ? 1.02 : 1.0,
        duration: const Duration(milliseconds: 160),
        curve: Curves.easeOutCubic,
        child: AspectRatio(
          aspectRatio: 1.08,
          child: Material(
            color: Colors.transparent,
            child: InkWell(
              borderRadius: BorderRadius.circular(12),
              onTap: widget.onTap,
              child: AnimatedContainer(
                duration: const Duration(milliseconds: 160),
                curve: Curves.easeOutCubic,
                padding:
                    const EdgeInsets.symmetric(horizontal: 18, vertical: 18),
                decoration: BoxDecoration(
                  color: active
                      ? widget.accentColor.withValues(alpha: 0.12)
                      : (_hovered ? pal.cardElevated : pal.cardBg),
                  borderRadius: BorderRadius.circular(12),
                  border: Border.all(
                    color: active
                        ? widget.accentColor.withValues(alpha: 0.75)
                        : (_hovered
                            ? widget.accentColor.withValues(alpha: 0.65)
                            : pal.borderSubtle),
                    width: active ? 1.6 : (_hovered ? 1.4 : 1),
                  ),
                  boxShadow: (_hovered || active)
                      ? [
                          BoxShadow(
                            color: widget.accentColor.withValues(alpha: 0.14),
                            blurRadius: 14,
                            offset: const Offset(0, 6),
                          ),
                        ]
                      : const [],
                ),
                child: Stack(
                  children: [
                    if (widget.recommended)
                      Positioned(
                        right: 0,
                        top: 0,
                        child: PillBadge(
                          text: Localization.instance.tr('WIZ_RECOMMENDED'),
                          bgColor: widget.accentColor.withValues(alpha: 0.14),
                          textColor: widget.accentColor,
                        ),
                      ),
                    Center(
                      child: Column(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          Container(
                            width: 58,
                            height: 58,
                            decoration: BoxDecoration(
                              color:
                                  widget.accentColor.withValues(alpha: 0.12),
                              borderRadius: BorderRadius.circular(14),
                            ),
                            child: Icon(
                              widget.icon,
                              size: 34,
                              color: widget.accentColor,
                            ),
                          ),
                          const SizedBox(height: 14),
                          Text(
                            widget.title,
                            textAlign: TextAlign.center,
                            maxLines: 2,
                            overflow: TextOverflow.ellipsis,
                            style: TextStyle(
                              color: pal.textPrimary,
                              fontSize: 15,
                              fontWeight: FontWeight.w700,
                            ),
                          ),
                          const SizedBox(height: 6),
                          Text(
                            widget.subtitle,
                            textAlign: TextAlign.center,
                            maxLines: 2,
                            overflow: TextOverflow.ellipsis,
                            style: TextStyle(
                              color: active ? pal.textPrimary : pal.textMuted,
                              fontSize: 12,
                              height: 1.35,
                            ),
                          ),
                        ],
                      ),
                    ),
                  ],
                ),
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
