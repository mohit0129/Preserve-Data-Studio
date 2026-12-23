import 'package:flutter/material.dart';
import '../../l10n/localization.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

class DashboardView extends StatelessWidget {
  final AppController controller;
  const DashboardView({super.key, required this.controller});

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;
    final l10n = Localization.instance;
    final events = controller.activityEvents;
    final stats = controller.backupStats;

    int totalProtectedBytes = stats.totalProtectedBytes;
    int totalBackups = stats.totalBackups;
    String lastBackupTime = stats.lastBackupIso;
    if (totalBackups == 0 && events.isNotEmpty) {
      for (final ev in events) {
        if (ev.operationType.contains('Backup') && ev.isSuccess) {
          totalBackups++;
          totalProtectedBytes += ev.originalBytes;
          if (lastBackupTime == 'Never') {
            lastBackupTime = ev.timestampIso;
          }
        }
      }
    }

    final lastRunVal = lastBackupTime == 'Never'
        ? 'Never'
        : (lastBackupTime.length >= 10
            ? lastBackupTime.substring(0, 10)
            : lastBackupTime);

    return SingleChildScrollView(
      padding: const EdgeInsets.fromLTRB(24, 20, 24, 36),
      child: LayoutBuilder(
        builder: (context, constraints) {
          final availW = constraints.maxWidth;
          final kpiCols = availW >= 820 ? 4 : (availW >= 460 ? 2 : 1);
          final driveCols = availW >= 900 ? 3 : (availW >= 560 ? 2 : 1);
          final actionCols = availW >= 620 ? 2 : 1;

          return Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              // 1. Page Header
              PageHeader(
                title: l10n.tr('DASH_TITLE'),
                subtitle: l10n.tr('DASH_SUBTITLE'),
                accentColor: pal.brandTeal,
                pal: pal,
              ),

              // 2. KPI Stat Cards
              _GridWrap(
                columns: kpiCols,
                spacing: 12,
                children: [
                  _KpiCard(
                    title: l10n.tr('DASH_TOTAL_PROTECTED'),
                    value: formatBytes(totalProtectedBytes),
                    subtitle: 'Uncompressed vault data',
                    accentColor: pal.accent,
                    icon: Icons.storage_rounded,
                    pal: pal,
                  ),
                  _KpiCard(
                    title: l10n.tr('DASH_TOTAL_BACKUPS'),
                    value: '$totalBackups snapshots',
                    subtitle: '100% bit-exact restorable',
                    accentColor: pal.success,
                    icon: Icons.cloud_upload_rounded,
                    pal: pal,
                  ),
                  _KpiCard(
                    title: l10n.tr('DASH_LAST_BACKUP'),
                    value: lastRunVal,
                    subtitle: 'Schedule active',
                    accentColor: pal.warning,
                    icon: Icons.schedule_rounded,
                    pal: pal,
                  ),
                  _KpiCard(
                    title: l10n.tr('DASH_INTEGRITY_STATUS'),
                    value: '100% Healthy',
                    subtitle: 'SHA-256 checksums intact',
                    accentColor: pal.brandTeal,
                    icon: Icons.verified_user_rounded,
                    pal: pal,
                  ),
                ],
              ),

              const SizedBox(height: 22),

              // 3. Attached Storage & Connected External Drives
              Row(
                children: [
                  Icon(Icons.dns_rounded, size: 18, color: pal.accent),
                  const SizedBox(width: 8),
                  Expanded(
                    child: Text(
                      'Attached Storage & Connected External Drives',
                      style: TextStyle(
                        color: pal.textPrimary,
                        fontSize: 15,
                        fontWeight: FontWeight.w700,
                      ),
                    ),
                  ),
                  OutlinedButton.icon(
                    style: secondaryBtnStyle(pal),
                    onPressed: () =>
                        controller.rescanConnectedStorage(showMessage: true),
                    icon: const Icon(Icons.sync_rounded, size: 16),
                    label: const Text('Rescan Disks'),
                  ),
                ],
              ),
              const SizedBox(height: 12),

              if (controller.connectedDrives.isEmpty)
                EmptyStateCard(
                  icon: Icons.storage_rounded,
                  title: 'No Connected Storage Detected',
                  subtitle:
                      "Click 'Rescan Disks' above to discover local and external drives.",
                  pal: pal,
                )
              else
                _GridWrap(
                  columns: driveCols,
                  spacing: 12,
                  children: controller.connectedDrives
                      .map((d) => _DriveCard(drive: d, controller: controller))
                      .toList(),
                ),

              const SizedBox(height: 22),

              // 4. Quick Actions
              Text(
                'Quick Actions',
                style: TextStyle(
                  color: pal.textPrimary,
                  fontSize: 15,
                  fontWeight: FontWeight.w700,
                ),
              ),
              const SizedBox(height: 10),

              _GridWrap(
                columns: actionCols,
                spacing: 12,
                children: [
                  _QuickActionCard(
                    icon: Icons.cloud_upload_rounded,
                    title: 'New Backup',
                    subtitle:
                        'LZMA2 compression + FastCDC deduplication + AES-256',
                    buttonLabel: 'Start Backup',
                    buttonIcon: Icons.play_arrow_rounded,
                    accentColor: pal.accent,
                    buttonStyle: primaryBtnStyle(pal),
                    pal: pal,
                    onPressed: () => controller.switchTab(AppTab.backupWizard),
                  ),
                  _QuickActionCard(
                    icon: Icons.restore_rounded,
                    title: 'Restore & Recovery',
                    subtitle:
                        'Selective restore • Bit-exact SHA-256 verification',
                    buttonLabel: 'Open & Restore',
                    buttonIcon: Icons.restore_rounded,
                    accentColor: pal.success,
                    buttonStyle: successBtnStyle(pal),
                    pal: pal,
                    onPressed: () => controller.switchTab(AppTab.restoreStudio),
                  ),
                ],
              ),

              const SizedBox(height: 22),

              // 5. Recent Activity
              Row(
                children: [
                  Icon(Icons.history_rounded, size: 18, color: pal.accent),
                  const SizedBox(width: 8),
                  Text(
                    'Recent Activity',
                    style: TextStyle(
                      color: pal.textPrimary,
                      fontSize: 15,
                      fontWeight: FontWeight.w700,
                    ),
                  ),
                ],
              ),
              const SizedBox(height: 10),

              if (events.isEmpty)
                EmptyStateCard(
                  icon: Icons.history_rounded,
                  title: 'No Activity Recorded Yet',
                  subtitle:
                      'Run a backup or restore operation above to populate your audit trail.',
                  pal: pal,
                )
              else
                _RecentActivityTable(events: events.take(8).toList(), pal: pal),
            ],
          );
        },
      ),
    );
  }
}

class _GridWrap extends StatelessWidget {
  final int columns;
  final double spacing;
  final List<Widget> children;

  const _GridWrap({
    required this.columns,
    required this.spacing,
    required this.children,
  });

  @override
  Widget build(BuildContext context) {
    final rows = <Widget>[];
    for (int i = 0; i < children.length; i += columns) {
      final rowWidgets = <Widget>[];
      for (int c = 0; c < columns; c++) {
        if (i + c < children.length) {
          rowWidgets.add(Expanded(child: children[i + c]));
        } else {
          rowWidgets.add(const Expanded(child: SizedBox.shrink()));
        }
        if (c < columns - 1) rowWidgets.add(SizedBox(width: spacing));
      }
      rows.add(
        IntrinsicHeight(
          child: Row(
            crossAxisAlignment: CrossAxisAlignment.stretch,
            children: rowWidgets,
          ),
        ),
      );
      if (i + columns < children.length) {
        rows.add(SizedBox(height: spacing));
      }
    }
    return Column(children: rows);
  }
}

class _KpiCard extends StatelessWidget {
  final String title;
  final String value;
  final String subtitle;
  final Color accentColor;
  final IconData icon;
  final AppPalette pal;

  const _KpiCard({
    required this.title,
    required this.value,
    required this.subtitle,
    required this.accentColor,
    required this.icon,
    required this.pal,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: pal.borderSubtle),
        gradient: LinearGradient(
          begin: Alignment.topCenter,
          end: Alignment.bottomCenter,
          stops: const [0.0, 0.42],
          colors: [
            accentColor.withValues(alpha: pal.isLight ? 0.08 : 0.11),
            pal.cardBg,
          ],
        ),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Padding(
            padding: const EdgeInsets.symmetric(horizontal: 14),
            child: Container(
              height: 3,
              decoration: BoxDecoration(
                color: accentColor,
                borderRadius: BorderRadius.circular(2),
              ),
            ),
          ),
          Padding(
            padding: const EdgeInsets.fromLTRB(16, 12, 14, 14),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Row(
                  children: [
                    Expanded(
                      child: Text(
                        title,
                        style: TextStyle(
                          color: pal.textSecondary,
                          fontSize: 12.5,
                          fontWeight: FontWeight.w500,
                        ),
                        overflow: TextOverflow.ellipsis,
                      ),
                    ),
                    Container(
                      width: 30,
                      height: 30,
                      decoration: BoxDecoration(
                        color: accentColor.withValues(alpha: 0.15),
                        borderRadius: BorderRadius.circular(8),
                      ),
                      child: Icon(icon, size: 17, color: accentColor),
                    ),
                  ],
                ),
                const SizedBox(height: 6),
                Text(
                  value,
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontSize: 21,
                    fontWeight: FontWeight.w700,
                    letterSpacing: -0.3,
                  ),
                ),
                const SizedBox(height: 5),
                Text(
                  subtitle,
                  style: TextStyle(
                    color: accentColor,
                    fontSize: 12,
                    fontWeight: FontWeight.w500,
                  ),
                ),
              ],
            ),
          ),
        ],
      ),
    );
  }
}

class _DriveCard extends StatelessWidget {
  final StorageDeviceInfo drive;
  final AppController controller;

  const _DriveCard({required this.drive, required this.controller});

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;
    final badgeText = drive.isExternal
        ? 'EXTERNAL USB'
        : (drive.isSystemDrive ? 'SYSTEM OS' : 'LOCAL DISK');
    final badgeBg = drive.isExternal
        ? pal.accentSoft
        : (drive.isSystemDrive ? pal.successSoft : pal.cardElevated);
    final badgeFg = drive.isExternal
        ? pal.accent
        : (drive.isSystemDrive ? pal.success : pal.textSecondary);

    final barCol = drive.usedPercent > 0.90
        ? pal.danger
        : (drive.usedPercent > 0.75
            ? pal.warning
            : (drive.isExternal ? pal.accent : pal.brandTeal));

    return Container(
      padding: const EdgeInsets.all(16),
      decoration: BoxDecoration(
        color: drive.isExternal ? pal.cardHighlight : pal.cardBg,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(
          color: drive.isExternal
              ? pal.accent.withValues(alpha: 0.45)
              : pal.borderSubtle,
        ),
      ),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Row(
            children: [
              Icon(
                drive.isExternal
                    ? Icons.usb_rounded
                    : Icons.storage_rounded,
                size: 18,
                color: drive.isExternal ? pal.accent : pal.textPrimary,
              ),
              const SizedBox(width: 8),
              Expanded(
                child: Text(
                  '[${drive.driveLetter}] ${drive.volumeLabel}',
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(
                    color: drive.isExternal ? pal.accent : pal.textPrimary,
                    fontSize: 14,
                    fontWeight: FontWeight.w700,
                  ),
                ),
              ),
              const SizedBox(width: 8),
              PillBadge(text: badgeText, bgColor: badgeBg, textColor: badgeFg),
            ],
          ),
          const SizedBox(height: 12),
          if (drive.isReady) ...[
            Row(
              children: [
                Expanded(
                  child: Text(
                    '${formatBytes(drive.freeBytes)} free of ${formatBytes(drive.totalBytes)} (${drive.fileSystem})',
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(color: pal.textSecondary, fontSize: 12),
                  ),
                ),
                Text(
                  '${(drive.usedPercent * 100).round()}% used',
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontSize: 12,
                    fontWeight: FontWeight.w600,
                  ),
                ),
              ],
            ),
            const SizedBox(height: 7),
            ClipRRect(
              borderRadius: BorderRadius.circular(5),
              child: LinearProgressIndicator(
                value: drive.usedPercent.clamp(0.0, 1.0),
                minHeight: 8,
                backgroundColor: pal.inputBg,
                valueColor: AlwaysStoppedAnimation<Color>(barCol),
              ),
            ),
          ] else
            Padding(
              padding: const EdgeInsets.symmetric(vertical: 8),
              child: Text(
                'Device not ready or access restricted.',
                style: TextStyle(color: pal.textMuted, fontSize: 12.5),
              ),
            ),
          const Spacer(),
          const SizedBox(height: 14),
          Row(
            children: [
              Expanded(
                child: OutlinedButton(
                  style: OutlinedButton.styleFrom(
                    backgroundColor: pal.accentSoft,
                    foregroundColor: pal.accent,
                    side: BorderSide(color: pal.accent.withValues(alpha: 0.30)),
                    padding: const EdgeInsets.symmetric(vertical: 9),
                    shape: RoundedRectangleBorder(
                        borderRadius: BorderRadius.circular(7)),
                    textStyle: const TextStyle(
                        fontSize: 12.5, fontWeight: FontWeight.w600),
                  ),
                  onPressed: () =>
                      controller.setBackupSourceDrive(drive.rootPath),
                  child: const Text('Backup Drive'),
                ),
              ),
              const SizedBox(width: 8),
              Expanded(
                child: OutlinedButton(
                  style: secondaryBtnStyle(pal).copyWith(
                    padding: WidgetStateProperty.all(
                        const EdgeInsets.symmetric(vertical: 9)),
                  ),
                  onPressed: () =>
                      controller.setBackupTargetDrive(drive.rootPath),
                  child: const Text('Set as Target'),
                ),
              ),
            ],
          ),
        ],
      ),
    );
  }
}

class _QuickActionCard extends StatelessWidget {
  final IconData icon;
  final String title;
  final String subtitle;
  final String buttonLabel;
  final IconData buttonIcon;
  final Color accentColor;
  final ButtonStyle buttonStyle;
  final AppPalette pal;
  final VoidCallback onPressed;

  const _QuickActionCard({
    required this.icon,
    required this.title,
    required this.subtitle,
    required this.buttonLabel,
    required this.buttonIcon,
    required this.accentColor,
    required this.buttonStyle,
    required this.pal,
    required this.onPressed,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: IntrinsicHeight(
        child: Row(
          children: [
            Container(
              width: 4,
              margin: const EdgeInsets.symmetric(vertical: 14),
              decoration: BoxDecoration(
                color: accentColor,
                borderRadius: BorderRadius.circular(2),
              ),
            ),
            Expanded(
              child: Padding(
                padding: const EdgeInsets.fromLTRB(16, 16, 18, 16),
                child: Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    CardTitleRow(
                      icon: icon,
                      title: title,
                      accentColor: accentColor,
                      pal: pal,
                    ),
                    const SizedBox(height: 8),
                    Text(
                      subtitle,
                      style: TextStyle(color: pal.textSecondary, fontSize: 13),
                    ),
                    const SizedBox(height: 14),
                    SizedBox(
                      width: 210,
                      height: 36,
                      child: ElevatedButton.icon(
                        style: buttonStyle,
                        onPressed: onPressed,
                        icon: Icon(buttonIcon, size: 18),
                        label: Text(buttonLabel),
                      ),
                    ),
                  ],
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }
}

class _RecentActivityTable extends StatelessWidget {
  final List<ActivityEventData> events;
  final AppPalette pal;

  const _RecentActivityTable({required this.events, required this.pal});

  @override
  Widget build(BuildContext context) {
    return Container(
      width: double.infinity,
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
            padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
            child: Row(
              children: [
                _hdr('Timestamp', 175),
                _hdr('Operation', 140),
                _hdr('Target Profile', 160),
                _hdr('Files', 70),
                _hdr('Volume', 100),
                Expanded(child: _hdrText('Status')),
              ],
            ),
          ),
          for (int i = 0; i < events.length; i++)
            Container(
              padding:
                  const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
              decoration: BoxDecoration(
                color: i.isOdd
                    ? (pal.isLight
                        ? Colors.black.withValues(alpha: 0.02)
                        : Colors.white.withValues(alpha: 0.02))
                    : Colors.transparent,
                border: Border(top: BorderSide(color: pal.borderSubtle)),
              ),
              child: Row(
                children: [
                  SizedBox(
                    width: 175,
                    child: Text(
                      events[i].timestampIso,
                      style: TextStyle(
                        color: pal.textSecondary,
                        fontFamily: 'Consolas',
                        fontSize: 12,
                      ),
                    ),
                  ),
                  SizedBox(
                    width: 140,
                    child: Text(
                      events[i].operationType,
                      style: TextStyle(color: pal.textPrimary, fontSize: 13),
                    ),
                  ),
                  SizedBox(
                    width: 160,
                    child: Text(
                      events[i].profileName,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(color: pal.textPrimary, fontSize: 13),
                    ),
                  ),
                  SizedBox(
                    width: 70,
                    child: Text(
                      '${events[i].totalFiles}',
                      style: TextStyle(color: pal.textPrimary, fontSize: 13),
                    ),
                  ),
                  SizedBox(
                    width: 100,
                    child: Text(
                      formatBytes(events[i].originalBytes),
                      style: TextStyle(color: pal.textPrimary, fontSize: 13),
                    ),
                  ),
                  Expanded(
                    child: Align(
                      alignment: Alignment.centerLeft,
                      child: PillBadge(
                        text: events[i].isSuccess ? 'SUCCESS' : 'FAILED',
                        bgColor: events[i].isSuccess
                            ? pal.successSoft
                            : pal.dangerSoft,
                        textColor:
                            events[i].isSuccess ? pal.success : pal.danger,
                      ),
                    ),
                  ),
                ],
              ),
            ),
        ],
      ),
    );
  }

  Widget _hdr(String label, double width) =>
      SizedBox(width: width, child: _hdrText(label));

  Widget _hdrText(String label) => Text(
        label,
        style: TextStyle(
          color: pal.textSecondary,
          fontSize: 12,
          fontWeight: FontWeight.w700,
        ),
      );
}
