import 'package:flutter/material.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

String formatEstimateDuration(double seconds) {
  if (seconds <= 0.0) return '0s';
  if (seconds < 1.0) return '< 1s';
  final totalSec = seconds.round();
  if (totalSec < 60) return '${totalSec}s';
  final hrs = totalSec ~/ 3600;
  final mins = (totalSec % 3600) ~/ 60;
  final secs = totalSec % 60;
  if (hrs > 0) return '${hrs}h ${mins}m';
  return '${mins}m ${secs}s';
}

class BackupEstimateCard extends StatelessWidget {
  final AppController ctrl;
  final AppPalette pal;
  final int selectedItemCount;
  final bool showAllLevels;
  final VoidCallback onToggleAllLevels;

  const BackupEstimateCard({
    super.key,
    required this.ctrl,
    required this.pal,
    required this.selectedItemCount,
    required this.showAllLevels,
    required this.onToggleAllLevels,
  });

  @override
  Widget build(BuildContext context) {
    final est = ctrl.backupEstimate;
    final activeLvl = est?.levelFor(ctrl.wizardCompression);

    return Container(
      key: const Key('backup_estimate_panel'),
      padding: const EdgeInsets.all(14),
      decoration: BoxDecoration(
        color: pal.cardHighlight,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: pal.brandTeal.withValues(alpha: 0.45)),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Expanded(
                child: Wrap(
                  spacing: 8,
                  runSpacing: 4,
                  crossAxisAlignment: WrapCrossAlignment.center,
                  children: [
                    Row(
                      mainAxisSize: MainAxisSize.min,
                      children: [
                        Icon(Icons.analytics_rounded,
                            size: 17, color: pal.brandTeal),
                        const SizedBox(width: 6),
                        Text(
                          'Estimated Size & Backup Time',
                          style: TextStyle(
                            color: pal.textPrimary,
                            fontSize: 13.5,
                            fontWeight: FontWeight.w700,
                          ),
                        ),
                      ],
                    ),
                    if (activeLvl != null)
                      PillBadge(
                        text: '${activeLvl.name} • ${activeLvl.codecName}',
                        bgColor: pal.accentSoft,
                        textColor: pal.accent,
                      ),
                    if (ctrl.isEstimatingBackup)
                      Row(
                        mainAxisSize: MainAxisSize.min,
                        children: [
                          SizedBox(
                            width: 13,
                            height: 13,
                            child: CircularProgressIndicator(
                              strokeWidth: 2,
                              color: pal.brandTeal,
                            ),
                          ),
                          const SizedBox(width: 6),
                          Text(
                            'Estimating...',
                            style: TextStyle(
                                color: pal.textSecondary, fontSize: 11.5),
                          ),
                        ],
                      )
                    else if (est != null && est.valid)
                      Text(
                        '${est.scanElapsedMs} ms (${est.sampleFilesTested} samples)',
                        style: TextStyle(color: pal.textMuted, fontSize: 11),
                      ),
                  ],
                ),
              ),
              const SizedBox(width: 8),
              Row(
                mainAxisSize: MainAxisSize.min,
                children: [
                  if (est != null && est.levels.isNotEmpty)
                    InkWell(
                      key: const Key('toggle_compare_levels_btn'),
                      borderRadius: BorderRadius.circular(6),
                      onTap: onToggleAllLevels,
                      child: Container(
                        padding: const EdgeInsets.symmetric(
                            horizontal: 8, vertical: 4),
                        decoration: BoxDecoration(
                          color: pal.cardElevated,
                          borderRadius: BorderRadius.circular(6),
                          border: Border.all(color: pal.borderSubtle),
                        ),
                        child: Text(
                          showAllLevels ? 'Hide Compare' : 'Compare 5 Levels',
                          style: TextStyle(
                            color: pal.textPrimary,
                            fontSize: 11,
                            fontWeight: FontWeight.w600,
                          ),
                        ),
                      ),
                    ),
                  const SizedBox(width: 4),
                  Tooltip(
                    message: 'Re-scan & recalculate estimate',
                    child: InkWell(
                      borderRadius: BorderRadius.circular(6),
                      onTap: () => ctrl.scheduleBackupEstimate(immediate: true),
                      child: Padding(
                        padding: const EdgeInsets.all(4),
                        child: Icon(Icons.refresh_rounded,
                            size: 16, color: pal.textSecondary),
                      ),
                    ),
                  ),
                ],
              ),
            ],
          ),
          const SizedBox(height: 10),
          if (selectedItemCount == 0 && (est == null || !est.valid))
            Text(
              'Check any disk, folder, or file on the left to preview estimated archive size, time, throughput, and level comparison.',
              style: TextStyle(color: pal.textSecondary, fontSize: 12),
            )
          else if (est != null && est.valid && activeLvl != null) ...[
            Row(
              children: [
                Expanded(
                  child: _EstMetricBox(
                    pal: pal,
                    label: 'Est. Archive Size',
                    value: formatBytes(activeLvl.estimatedCompressedBytes),
                    sub:
                        '-${activeLvl.savedPercent.toStringAsFixed(1)}% (${formatBytes(activeLvl.savedBytes)} saved)\n${formatBytes(activeLvl.minCompressedBytes)} – ${formatBytes(activeLvl.maxCompressedBytes)}',
                    accent: pal.success,
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: _EstMetricBox(
                    pal: pal,
                    label: 'Est. Backup Time',
                    value: formatEstimateDuration(activeLvl.estimatedBackupSec),
                    sub:
                        '${activeLvl.estimatedThroughputMBs.toStringAsFixed(0)} MB/s • ${est.activeCpuThreads} threads\nRestore ~${formatEstimateDuration(activeLvl.estimatedRestoreSec)}',
                    accent: pal.accent,
                  ),
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: _EstMetricBox(
                    pal: pal,
                    label: 'Workload Scope',
                    value:
                        '${est.deltaFiles} files (${formatBytes(est.deltaOriginalBytes)})',
                    sub: est.unchangedSkippedFiles > 0
                        ? 'Delta skips ${est.unchangedSkippedFiles} unchanged\n(${formatBytes(est.unchangedSkippedBytes)} skipped)'
                        : '${est.totalFolders} folders • Raw ${formatBytes(est.totalOriginalBytes)}\nEst. RAM ~${activeLvl.estimatedRamMb} MB',
                    accent: pal.brandTeal,
                  ),
                ),
              ],
            ),
            if (est.destSpaceKnown) ...[
              const SizedBox(height: 8),
              Row(
                children: [
                  Icon(
                    est.destFreeBytes >= activeLvl.maxCompressedBytes
                        ? Icons.check_circle_outline_rounded
                        : Icons.warning_amber_rounded,
                    size: 14,
                    color: est.destFreeBytes >= activeLvl.maxCompressedBytes
                        ? pal.success
                        : pal.danger,
                  ),
                  const SizedBox(width: 6),
                  Expanded(
                    child: Text(
                      est.destFreeBytes >= activeLvl.maxCompressedBytes
                          ? 'Destination drive has ${formatBytes(est.destFreeBytes)} free (plenty of space). Peak RAM ~${activeLvl.estimatedRamMb} MB.'
                          : 'Warning: Destination has only ${formatBytes(est.destFreeBytes)} free (estimated max ${formatBytes(activeLvl.maxCompressedBytes)}).',
                      style: TextStyle(
                        color: est.destFreeBytes >= activeLvl.maxCompressedBytes
                            ? pal.textSecondary
                            : pal.danger,
                        fontSize: 11.5,
                      ),
                    ),
                  ),
                ],
              ),
            ],
            if (est.deltaOriginalBytes > 0) ...[
              const SizedBox(height: 8),
              _DataMixBar(est: est, pal: pal),
            ],
            if (showAllLevels && est.levels.isNotEmpty) ...[
              const SizedBox(height: 10),
              Container(
                decoration: BoxDecoration(
                  color: pal.cardBg,
                  borderRadius: BorderRadius.circular(8),
                  border: Border.all(color: pal.borderSubtle),
                ),
                child: Column(
                  children: est.levels.map((l) {
                    final selected = l.level == ctrl.wizardCompression;
                    return InkWell(
                      onTap: () => ctrl.setWizardCompression(l.level),
                      child: Container(
                        padding: const EdgeInsets.symmetric(
                            horizontal: 10, vertical: 6),
                        decoration: BoxDecoration(
                          color:
                              selected ? pal.accentSoft : Colors.transparent,
                          border: l.level > 0
                              ? Border(
                                  top: BorderSide(color: pal.borderSubtle))
                              : null,
                        ),
                        child: Row(
                          children: [
                            SizedBox(
                              width: 102,
                              child: Text(
                                '${l.level}. ${l.name}',
                                overflow: TextOverflow.ellipsis,
                                style: TextStyle(
                                  color: selected
                                      ? pal.accent
                                      : pal.textPrimary,
                                  fontSize: 11.5,
                                  fontWeight: selected
                                      ? FontWeight.w700
                                      : FontWeight.w500,
                                ),
                              ),
                            ),
                            SizedBox(
                              width: 84,
                              child: Text(
                                formatBytes(l.estimatedCompressedBytes),
                                overflow: TextOverflow.ellipsis,
                                style: TextStyle(
                                    color: pal.textPrimary, fontSize: 11.5),
                              ),
                            ),
                            SizedBox(
                              width: 54,
                              child: Text(
                                '-${l.savedPercent.toStringAsFixed(0)}%',
                                style: TextStyle(
                                    color: pal.success,
                                    fontSize: 11.5,
                                    fontWeight: FontWeight.w600),
                              ),
                            ),
                            SizedBox(
                              width: 56,
                              child: Text(
                                formatEstimateDuration(l.estimatedBackupSec),
                                style: TextStyle(
                                    color: pal.brandTeal,
                                    fontSize: 11.5,
                                    fontWeight: FontWeight.w600),
                              ),
                            ),
                            Expanded(
                              child: Text(
                                '${l.estimatedThroughputMBs.toStringAsFixed(0)} MB/s • ${l.estimatedRamMb} MB RAM',
                                textAlign: TextAlign.right,
                                overflow: TextOverflow.ellipsis,
                                style: TextStyle(
                                    color: pal.textMuted, fontSize: 11),
                              ),
                            ),
                          ],
                        ),
                      ),
                    );
                  }).toList(),
                ),
              ),
            ],
          ],
        ],
      ),
    );
  }
}

class _EstMetricBox extends StatelessWidget {
  final AppPalette pal;
  final String label;
  final String value;
  final String sub;
  final Color accent;

  const _EstMetricBox({
    required this.pal,
    required this.label,
    required this.value,
    required this.sub,
    required this.accent,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 8),
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(8),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Text(
            label,
            style: TextStyle(
                color: pal.textMuted,
                fontSize: 11,
                fontWeight: FontWeight.w600),
          ),
          const SizedBox(height: 3),
          Text(
            value,
            overflow: TextOverflow.ellipsis,
            style: TextStyle(
              color: accent,
              fontSize: 15,
              fontWeight: FontWeight.w700,
            ),
          ),
          const SizedBox(height: 2),
          Text(
            sub,
            style: TextStyle(
                color: pal.textSecondary, fontSize: 10.5, height: 1.3),
          ),
        ],
      ),
    );
  }
}

class _DataMixBar extends StatelessWidget {
  final BackupEstimateData est;
  final AppPalette pal;

  const _DataMixBar({required this.est, required this.pal});

  @override
  Widget build(BuildContext context) {
    final total = est.deltaOriginalBytes;
    if (total <= 0) return const SizedBox.shrink();
    final tPct = (est.textBytes / total * 100);
    final bPct = (est.binaryBytes / total * 100);
    final gPct = (est.generalBytes / total * 100);
    final mPct = (est.mediaBytes / total * 100);

    int flexOf(int bytes) =>
        bytes <= 0 ? 0 : ((bytes * 1000) ~/ total).clamp(1, 1000);

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        ClipRRect(
          borderRadius: BorderRadius.circular(4),
          child: SizedBox(
            height: 6,
            child: Row(
              children: [
                if (est.textBytes > 0)
                  Flexible(
                    flex: flexOf(est.textBytes),
                    child: Container(color: pal.success),
                  ),
                if (est.binaryBytes > 0)
                  Flexible(
                    flex: flexOf(est.binaryBytes),
                    child: Container(color: pal.accent),
                  ),
                if (est.generalBytes > 0)
                  Flexible(
                    flex: flexOf(est.generalBytes),
                    child: Container(color: pal.brandTeal),
                  ),
                if (est.mediaBytes > 0)
                  Flexible(
                    flex: flexOf(est.mediaBytes),
                    child: Container(color: pal.warning),
                  ),
              ],
            ),
          ),
        ),
        const SizedBox(height: 5),
        Wrap(
          spacing: 12,
          runSpacing: 2,
          children: [
            _legendDot('Text/Code ${tPct.toStringAsFixed(0)}%', pal.success, pal),
            _legendDot('Binaries ${bPct.toStringAsFixed(0)}%', pal.accent, pal),
            _legendDot('General ${gPct.toStringAsFixed(0)}%', pal.brandTeal, pal),
            _legendDot(
                'Media/Compressed ${mPct.toStringAsFixed(0)}%', pal.warning, pal),
          ],
        ),
      ],
    );
  }

  Widget _legendDot(String text, Color c, AppPalette pal) => Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Container(
            width: 7,
            height: 7,
            decoration: BoxDecoration(color: c, shape: BoxShape.circle),
          ),
          const SizedBox(width: 4),
          Text(text, style: TextStyle(color: pal.textMuted, fontSize: 10.5)),
        ],
      );
}
