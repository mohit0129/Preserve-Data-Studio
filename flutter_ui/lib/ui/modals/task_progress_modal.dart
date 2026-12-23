import 'package:flutter/material.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

String _formatElapsedText(int elapsedMs) {
  final elSec = elapsedMs ~/ 1000;
  final elSub = (elapsedMs % 1000) ~/ 100;
  return '${(elSec ~/ 60).toString().padLeft(2, '0')}:${(elSec % 60).toString().padLeft(2, '0')}.${elSub}s';
}

class TaskProgressOverlay extends StatelessWidget {
  final AppController controller;
  const TaskProgressOverlay({super.key, required this.controller});

  @override
  Widget build(BuildContext context) {
    if (!controller.showProgressModal) return const SizedBox.shrink();

    final pal = controller.palette;
    final prog = controller.taskProgress;
    final isBackup = controller.isBackupModal;

    String title = isBackup
        ? 'Backup Operation in Progress'
        : 'Restore Operation in Progress';
    Color titleColor = pal.accent;
    IconData titleIcon = Icons.sync_rounded;

    if (prog.isCompleted) {
      title = 'Operation Completed Successfully!';
      titleColor = pal.success;
      titleIcon = Icons.check_circle_rounded;
    } else if (prog.isFailed) {
      title = 'Operation Encountered an Error';
      titleColor = pal.danger;
      titleIcon = Icons.error_rounded;
    } else if (prog.isCancelled) {
      title = 'Operation Cancelled';
      titleColor = pal.warning;
      titleIcon = Icons.cancel_rounded;
    } else if (prog.isPaused) {
      title = isBackup ? 'Backup Operation Paused' : 'Restore Operation Paused';
      titleColor = pal.warning;
      titleIcon = Icons.pause_circle_rounded;
    }

    final elapsedBase = _formatElapsedText(prog.elapsedMs);
    final elapsedText = prog.isPaused ? '$elapsedBase (Paused)' : elapsedBase;
    final throughputText = prog.isPaused
        ? '${prog.speedMBs.toStringAsFixed(2)} MB/s (Frozen)'
        : '${prog.speedMBs.toStringAsFixed(2)} MB/s';

    String etaText = '--';
    if (prog.isCompleted) {
      etaText = '00:00 (Done)';
    } else if (prog.isRunning) {
      if (prog.isPaused) {
        etaText = prog.remainingSec >= 0
            ? '${(prog.remainingSec ~/ 60).toString().padLeft(2, '0')}:${(prog.remainingSec % 60).toString().padLeft(2, '0')} (Paused)'
            : 'Paused';
      } else if (prog.remainingSec >= 0) {
        etaText =
            '${(prog.remainingSec ~/ 60).toString().padLeft(2, '0')}:${(prog.remainingSec % 60).toString().padLeft(2, '0')}';
      } else {
        etaText = 'Estimating...';
      }
    }

    return ColoredBox(
      color: Colors.black.withValues(alpha: pal.isLight ? 0.42 : 0.72),
      child: Center(
        child: Container(
          width: 680,
          padding: const EdgeInsets.all(24),
          decoration: BoxDecoration(
            color: pal.popupBg,
            borderRadius: BorderRadius.circular(14),
            border: Border.all(color: pal.borderDefault),
            boxShadow: [
              BoxShadow(
                color: Colors.black.withValues(alpha: 0.45),
                blurRadius: 32,
                offset: const Offset(0, 14),
              ),
            ],
          ),
          child: Column(
            mainAxisSize: MainAxisSize.min,
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(
                children: [
                  Expanded(
                    child: CardTitleRow(
                      icon: titleIcon,
                      title: title,
                      accentColor: titleColor,
                      pal: pal,
                    ),
                  ),
                  if (prog.isPaused)
                    Padding(
                      padding: const EdgeInsets.only(right: 8),
                      child: PillBadge(
                        text: 'PAUSED',
                        bgColor: pal.warningSoft,
                        textColor: pal.warning,
                      ),
                    ),
                ],
              ),
              const SizedBox(height: 12),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 14),
              Text(
                prog.statusMessage.isNotEmpty
                    ? prog.statusMessage
                    : prog.statusText,
                style: TextStyle(color: pal.textPrimary, fontSize: 13.5),
              ),
              if (prog.errorMessage.isNotEmpty) ...[
                const SizedBox(height: 8),
                Text(
                  'Error: ${prog.errorMessage}',
                  style: TextStyle(color: pal.danger, fontSize: 13),
                ),
              ],
              const SizedBox(height: 16),
              // Modern Progress Bar
              ClipRRect(
                borderRadius: BorderRadius.circular(8),
                child: Stack(
                  alignment: Alignment.center,
                  children: [
                    LinearProgressIndicator(
                      value: prog.percent.clamp(0.0, 1.0),
                      minHeight: 28,
                      backgroundColor: pal.inputBg,
                      valueColor: AlwaysStoppedAnimation<Color>(
                        prog.isCompleted ? pal.success : pal.accentBtn,
                      ),
                    ),
                    Text(
                      '${(prog.percent * 100.0).toStringAsFixed(1)}%',
                      style: const TextStyle(
                        color: Colors.white,
                        fontSize: 12.5,
                        fontWeight: FontWeight.w700,
                        shadows: [
                          Shadow(color: Colors.black54, blurRadius: 4),
                        ],
                      ),
                    ),
                  ],
                ),
              ),
              const SizedBox(height: 18),
              Container(
                decoration: BoxDecoration(
                  color: pal.cardBg,
                  borderRadius: BorderRadius.circular(10),
                  border: Border.all(color: pal.borderSubtle),
                ),
                child: Column(
                  children: [
                    _StatRow(
                      label: 'Processed Files:',
                      value: '${prog.processedFiles} / ${prog.totalFiles} files',
                      pal: pal,
                    ),
                    _StatRow(
                      label: 'Transferred Data:',
                      value:
                          '${formatBytes(prog.transferredBytes)} / ${formatBytes(prog.totalBytes)}',
                      pal: pal,
                    ),
                    _StatRow(
                      label: 'Transfer Throughput:',
                      value: throughputText,
                      valueColor: prog.isPaused ? pal.warning : pal.accent,
                      pal: pal,
                    ),
                    _StatRow(
                      label: 'Elapsed Time:',
                      value: elapsedText,
                      valueColor: prog.isPaused ? pal.warning : pal.textPrimary,
                      pal: pal,
                    ),
                    _StatRow(
                      label: 'Estimated Remaining:',
                      value: etaText,
                      valueColor: prog.isCompleted ? pal.success : pal.textPrimary,
                      pal: pal,
                      isLast: true,
                    ),
                  ],
                ),
              ),
              const SizedBox(height: 18),
              Divider(height: 1, color: pal.borderSubtle),
              const SizedBox(height: 14),
              Wrap(
                spacing: 10,
                runSpacing: 8,
                crossAxisAlignment: WrapCrossAlignment.center,
                children: [
                  if (prog.isRunning) ...[
                    OutlinedButton.icon(
                      key: const Key('progress_pause_btn'),
                      style: secondaryBtnStyle(pal),
                      onPressed: controller.toggleTaskPause,
                      icon: Icon(
                        prog.isPaused
                            ? Icons.play_arrow_rounded
                            : Icons.pause_rounded,
                        size: 18,
                      ),
                      label: Text(
                          prog.isPaused ? 'Resume Operation' : 'Pause Operation'),
                    ),
                    OutlinedButton.icon(
                      key: const Key('progress_hide_window_btn'),
                      style: secondaryBtnStyle(pal),
                      onPressed: controller.minimizeProgressToStrip,
                      icon: const Icon(Icons.keyboard_double_arrow_up_rounded,
                          size: 18),
                      label: const Text('Hide This Window'),
                    ),
                    ElevatedButton.icon(
                      key: const Key('progress_cancel_btn'),
                      style: dangerBtnStyle(pal),
                      onPressed: controller.cancelTask,
                      icon: const Icon(Icons.close_rounded, size: 17),
                      label: const Text('Cancel Task'),
                    ),
                  ] else if (prog.isCompleted) ...[
                    ElevatedButton.icon(
                      style: successBtnStyle(pal),
                      onPressed: controller.closeProgressModal,
                      icon: const Icon(Icons.check_rounded, size: 18),
                      label: const Text('DONE - Close Window'),
                    ),
                  ] else ...[
                    ElevatedButton(
                      style: primaryBtnStyle(pal),
                      onPressed: controller.closeProgressModal,
                      child: const Text('Close Window'),
                    ),
                  ],
                ],
              ),
            ],
          ),
        ),
      ),
    );
  }
}

class TaskProgressStrip extends StatelessWidget {
  final AppController controller;
  const TaskProgressStrip({super.key, required this.controller});

  @override
  Widget build(BuildContext context) {
    if (!controller.isProgressHiddenToStrip || controller.showProgressModal) {
      return const SizedBox.shrink();
    }

    final pal = controller.palette;
    final prog = controller.taskProgress;
    final isBackup = controller.isBackupModal;

    Color accentColor = pal.accent;
    Color softColor = pal.accentSoft;
    String modeTag = isBackup ? 'BACKUP IN PROGRESS' : 'RESTORE IN PROGRESS';
    if (prog.isCompleted) {
      accentColor = pal.success;
      softColor = pal.successSoft;
      modeTag = isBackup ? 'BACKUP COMPLETE' : 'RESTORE COMPLETE';
    } else if (prog.isFailed) {
      accentColor = pal.danger;
      softColor = pal.dangerSoft;
      modeTag = 'FAILED';
    } else if (prog.isCancelled) {
      accentColor = pal.warning;
      softColor = pal.warningSoft;
      modeTag = 'CANCELLED';
    } else if (prog.isPaused) {
      accentColor = pal.warning;
      softColor = pal.warningSoft;
      modeTag = isBackup ? 'BACKUP PAUSED' : 'RESTORE PAUSED';
    }

    final pctText = '${(prog.percent * 100.0).toStringAsFixed(1)}%';
    final elText = _formatElapsedText(prog.elapsedMs);
    final speedText = '${prog.speedMBs.toStringAsFixed(2)} MB/s';

    return Container(
      key: const Key('task_progress_strip'),
      height: 40,
      padding: const EdgeInsets.symmetric(horizontal: 14),
      decoration: BoxDecoration(
        color: pal.cardHighlight,
        border: Border(
          bottom: BorderSide(color: accentColor.withValues(alpha: 0.45)),
        ),
      ),
      child: Row(
        children: [
          StatusDotBadge(
            text: modeTag,
            bgColor: softColor,
            dotColor: accentColor,
            textColor: accentColor,
          ),
          const SizedBox(width: 12),
          Expanded(
            flex: 2,
            child: ClipRRect(
              borderRadius: BorderRadius.circular(5),
              child: LinearProgressIndicator(
                value: prog.percent.clamp(0.0, 1.0),
                minHeight: 8,
                backgroundColor: pal.inputBg,
                valueColor: AlwaysStoppedAnimation<Color>(accentColor),
              ),
            ),
          ),
          const SizedBox(width: 10),
          Text(
            pctText,
            key: const Key('strip_percent_text'),
            style: TextStyle(
              color: pal.textPrimary,
              fontSize: 12.5,
              fontWeight: FontWeight.w700,
            ),
          ),
          const SizedBox(width: 16),
          Icon(Icons.timer_outlined, size: 14, color: pal.textMuted),
          const SizedBox(width: 4),
          Text(
            prog.isPaused ? '$elText (Paused)' : elText,
            key: const Key('strip_elapsed_text'),
            style: TextStyle(
              color: prog.isPaused ? pal.warning : pal.textSecondary,
              fontSize: 12,
              fontWeight: FontWeight.w600,
            ),
          ),
          const SizedBox(width: 14),
          Icon(Icons.speed_rounded, size: 14, color: pal.textMuted),
          const SizedBox(width: 4),
          Text(
            speedText,
            key: const Key('strip_throughput_text'),
            style: TextStyle(
              color: prog.isPaused ? pal.warning : pal.accent,
              fontSize: 12,
              fontWeight: FontWeight.w600,
            ),
          ),
          const SizedBox(width: 14),
          if (prog.isRunning)
            SizedBox(
              height: 28,
              child: OutlinedButton.icon(
                key: const Key('strip_pause_btn'),
                style: secondaryBtnStyle(pal).copyWith(
                  padding: WidgetStateProperty.all(
                      const EdgeInsets.symmetric(horizontal: 10)),
                ),
                onPressed: controller.toggleTaskPause,
                icon: Icon(
                  prog.isPaused
                      ? Icons.play_arrow_rounded
                      : Icons.pause_rounded,
                  size: 14,
                ),
                label: Text(
                  prog.isPaused ? 'Resume' : 'Pause',
                  style: const TextStyle(fontSize: 11.5),
                ),
              ),
            ),
          const SizedBox(width: 6),
          SizedBox(
            height: 28,
            child: OutlinedButton.icon(
              key: const Key('strip_show_window_btn'),
              style: secondaryBtnStyle(pal).copyWith(
                padding: WidgetStateProperty.all(
                    const EdgeInsets.symmetric(horizontal: 10)),
              ),
              onPressed: controller.restoreProgressFromStrip,
              icon: const Icon(Icons.open_in_full_rounded, size: 13),
              label: const Text('Show Window', style: TextStyle(fontSize: 11.5)),
            ),
          ),
          if (!prog.isRunning) ...[
            const SizedBox(width: 4),
            Tooltip(
              message: 'Dismiss Progress Strip',
              child: InkWell(
                key: const Key('strip_dismiss_btn'),
                borderRadius: BorderRadius.circular(6),
                onTap: controller.closeProgressModal,
                child: Padding(
                  padding: const EdgeInsets.all(4),
                  child: Icon(Icons.close_rounded,
                      size: 16, color: pal.textSecondary),
                ),
              ),
            ),
          ],
        ],
      ),
    );
  }
}

class _StatRow extends StatelessWidget {
  final String label;
  final String value;
  final Color? valueColor;
  final AppPalette pal;
  final bool isLast;

  const _StatRow({
    required this.label,
    required this.value,
    required this.pal,
    this.valueColor,
    this.isLast = false,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 9),
      decoration: BoxDecoration(
        border: isLast
            ? null
            : Border(bottom: BorderSide(color: pal.borderSubtle)),
      ),
      child: Row(
        children: [
          SizedBox(
            width: 210,
            child: Text(
              label,
              style: TextStyle(color: pal.textSecondary, fontSize: 13),
            ),
          ),
          Expanded(
            child: Text(
              value,
              style: TextStyle(
                color: valueColor ?? pal.textPrimary,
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
