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
        ? l10n.tr('DASH_NEVER')
        : (lastBackupTime.length >= 10
            ? lastBackupTime.substring(0, 10)
            : lastBackupTime);
    final isBusy = controller.isEngineBusy;

    return SingleChildScrollView(
      padding: const EdgeInsets.fromLTRB(26, 4, 26, 30),
      child: LayoutBuilder(
        builder: (context, constraints) {
          final availW = constraints.maxWidth;
          final splitWorkspace = availW >= 900;

          return Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              // 1. Minimal Header Row
              Row(
                crossAxisAlignment: CrossAxisAlignment.center,
                children: [
                  Expanded(
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Row(
                          children: [
                            Flexible(
                              child: Text(
                                l10n.tr('DASH_TITLE'),
                                overflow: TextOverflow.ellipsis,
                                style: TextStyle(
                                  color: pal.textPrimary,
                                  fontSize: 23,
                                  fontWeight: FontWeight.w700,
                                  letterSpacing: -0.4,
                                ),
                              ),
                            ),
                            const SizedBox(width: 10),
                            StatusDotBadge(
                              text: isBusy
                                  ? l10n.tr('STATUS_RUNNING')
                                  : l10n.tr('STATUS_READY'),
                              bgColor:
                                  isBusy ? pal.warningSoft : pal.successSoft,
                              dotColor: isBusy ? pal.warning : pal.success,
                              textColor: isBusy ? pal.warning : pal.success,
                            ),
                          ],
                        ),
                        const SizedBox(height: 3),
                        Text(
                          l10n.tr('DASH_SUBTITLE'),
                          style: TextStyle(
                            color: pal.textMuted,
                            fontSize: 12.5,
                          ),
                        ),
                      ],
                    ),
                  ),
                  const SizedBox(width: 12),
                  OutlinedButton.icon(
                    style: OutlinedButton.styleFrom(
                      backgroundColor: pal.cardBg,
                      foregroundColor: pal.textPrimary,
                      side: BorderSide(color: pal.borderDefault),
                      padding: const EdgeInsets.symmetric(
                          horizontal: 14, vertical: 11),
                      shape: RoundedRectangleBorder(
                        borderRadius: BorderRadius.circular(8),
                      ),
                      textStyle: const TextStyle(
                        fontSize: 12.5,
                        fontWeight: FontWeight.w600,
                      ),
                    ),
                    onPressed: () =>
                        controller.rescanConnectedStorage(showMessage: true),
                    icon: const Icon(Icons.sync_rounded, size: 15),
                    label: Text(l10n.tr('DASH_RESCAN')),
                  ),
                ],
              ),

              const SizedBox(height: 20),

              // 2. Unified 4-Segment Horizontal KPI Bar
              _UnifiedKpiBar(
                pal: pal,
                compact: availW < 760,
                items: [
                  _KpiMetric(
                    label: l10n.tr('DASH_TOTAL_PROTECTED'),
                    value: formatBytes(totalProtectedBytes),
                    caption: l10n.tr('DASH_KPI_PROTECTED_SUB'),
                    color: pal.accent,
                    icon: Icons.shield_outlined,
                  ),
                  _KpiMetric(
                    label: l10n.tr('DASH_TOTAL_BACKUPS'),
                    value: '$totalBackups ${l10n.tr('DASH_SNAPSHOTS')}',
                    caption: l10n.tr('DASH_KPI_BACKUPS_SUB'),
                    color: pal.success,
                    icon: Icons.inventory_2_outlined,
                  ),
                  _KpiMetric(
                    label: l10n.tr('DASH_LAST_BACKUP'),
                    value: lastRunVal,
                    caption: controller.profiles.isEmpty
                        ? l10n.tr('DASH_KPI_LAST_NONE')
                        : '${controller.profiles.length} ${l10n.tr('TAB_PROFILES')}',
                    color: pal.warning,
                    icon: Icons.event_outlined,
                  ),
                  _KpiMetric(
                    label: l10n.tr('DASH_INTEGRITY_STATUS'),
                    value: l10n.tr('DASH_KPI_HEALTHY'),
                    caption: l10n.tr('DASH_KPI_INTEGRITY_SUB'),
                    color: pal.brandTeal,
                    icon: Icons.verified_user_outlined,
                  ),
                ],
              ),

              const SizedBox(height: 24),

              // 3. Balanced 2-Column Workspace: Attached Storage + Quick Actions
              if (splitWorkspace)
                Row(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    Expanded(
                      flex: 52,
                      child: _buildStorageSection(pal, l10n),
                    ),
                    const SizedBox(width: 20),
                    Expanded(
                      flex: 48,
                      child: _buildQuickActionsSection(pal, l10n),
                    ),
                  ],
                )
              else ...[
                _buildStorageSection(pal, l10n),
                const SizedBox(height: 22),
                _buildQuickActionsSection(pal, l10n),
              ],

              const SizedBox(height: 24),

              // 4. Full-Width Recent Activity Section
              _buildRecentActivitySection(pal, l10n, events),
            ],
          );
        },
      ),
    );
  }

  Widget _buildStorageSection(AppPalette pal, Localization l10n) {
    final drives = controller.connectedDrives;
    final hasExternal = drives.any((d) => d.isExternal);

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            Text(
              l10n.tr('DASH_ATTACHED_STORAGE'),
              style: TextStyle(
                color: pal.textPrimary,
                fontSize: 15,
                fontWeight: FontWeight.w700,
              ),
            ),
            const Spacer(),
            Text(
              '${drives.length} ${drives.length == 1 ? l10n.tr('DASH_DRIVE_ONE') : l10n.tr('DASH_DRIVE_MANY')}',
              style: TextStyle(
                color: pal.accent,
                fontSize: 12,
                fontWeight: FontWeight.w600,
              ),
            ),
          ],
        ),
        const SizedBox(height: 10),
        Container(
          width: double.infinity,
          padding: const EdgeInsets.all(18),
          decoration: BoxDecoration(
            color: pal.cardBg,
            borderRadius: BorderRadius.circular(12),
            border: Border.all(color: pal.borderSubtle),
          ),
          child: drives.isEmpty
              ? Padding(
                  padding: const EdgeInsets.symmetric(vertical: 18),
                  child: Center(
                    child: Text(
                      l10n.tr('DASH_NO_DRIVES'),
                      style: TextStyle(color: pal.textMuted, fontSize: 12.5),
                    ),
                  ),
                )
              : Column(
                  crossAxisAlignment: CrossAxisAlignment.start,
                  children: [
                    for (int i = 0; i < drives.length; i++) ...[
                      _DriveRowItem(
                          drive: drives[i], controller: controller, l10n: l10n),
                      if (i < drives.length - 1) ...[
                        const SizedBox(height: 14),
                        Divider(height: 1, color: pal.borderSubtle),
                        const SizedBox(height: 14),
                      ],
                    ],
                    if (!hasExternal) ...[
                      const SizedBox(height: 18),
                      Divider(height: 1, color: pal.borderSubtle),
                      const SizedBox(height: 12),
                      Row(
                        children: [
                          Icon(Icons.info_outline_rounded,
                              size: 14, color: pal.textMuted),
                          const SizedBox(width: 8),
                          Expanded(
                            child: Text(
                              l10n.tr('DASH_NO_EXTERNAL'),
                              style: TextStyle(
                                color: pal.textMuted,
                                fontSize: 11.5,
                              ),
                            ),
                          ),
                        ],
                      ),
                    ],
                  ],
                ),
        ),
      ],
    );
  }

  Widget _buildQuickActionsSection(AppPalette pal, Localization l10n) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Text(
          l10n.tr('DASH_QUICK_ACTIONS'),
          style: TextStyle(
            color: pal.textPrimary,
            fontSize: 15,
            fontWeight: FontWeight.w700,
          ),
        ),
        const SizedBox(height: 10),
        Row(
          children: [
            Expanded(
              child: _QuickTile(
                icon: Icons.cloud_upload_outlined,
                title: l10n.tr('DASH_QUICK_BACKUP'),
                subtitle: l10n.tr('DASH_QA_BACKUP_SUB'),
                accentColor: pal.accent,
                pal: pal,
                badge: l10n.tr('DASH_QA_BEST'),
                onTap: () => controller.switchTab(AppTab.backupWizard),
              ),
            ),
            const SizedBox(width: 12),
            Expanded(
              child: _QuickTile(
                icon: Icons.restore_rounded,
                title: l10n.tr('DASH_QUICK_RESTORE'),
                subtitle: l10n.tr('DASH_QA_RESTORE_SUB'),
                accentColor: pal.brandTeal,
                pal: pal,
                onTap: () => controller.switchTab(AppTab.restoreStudio),
              ),
            ),
          ],
        ),
        const SizedBox(height: 12),
        Row(
          children: [
            Expanded(
              child: _QuickTile(
                icon: Icons.verified_user_outlined,
                title: l10n.tr('DASH_QA_VERIFY'),
                subtitle: l10n.tr('DASH_QA_VERIFY_SUB'),
                accentColor: pal.success,
                pal: pal,
                onTap: () => controller.switchTab(AppTab.healthCheck),
              ),
            ),
            const SizedBox(width: 12),
            Expanded(
              child: _QuickTile(
                icon: Icons.build_outlined,
                title: l10n.tr('DASH_QA_TOOLS'),
                subtitle: l10n.tr('DASH_QA_TOOLS_SUB'),
                accentColor: pal.warning,
                pal: pal,
                onTap: () => controller.switchTab(AppTab.otherTools),
              ),
            ),
          ],
        ),
      ],
    );
  }

  Widget _buildRecentActivitySection(
      AppPalette pal, Localization l10n, List<ActivityEventData> events) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            Text(
              l10n.tr('DASH_RECENT_ACTIVITY'),
              style: TextStyle(
                color: pal.textPrimary,
                fontSize: 15,
                fontWeight: FontWeight.w700,
              ),
            ),
            const SizedBox(width: 10),
            Container(
              padding: const EdgeInsets.symmetric(horizontal: 8, vertical: 3),
              decoration: BoxDecoration(
                color: pal.cardElevated,
                borderRadius: BorderRadius.circular(5),
                border: Border.all(color: pal.borderSubtle),
              ),
              child: Text(
                '${events.length} ${l10n.tr('DASH_EVENTS')}',
                style: TextStyle(
                  color: pal.textSecondary,
                  fontSize: 10,
                  fontWeight: FontWeight.w700,
                  letterSpacing: 0.4,
                ),
              ),
            ),
            const Spacer(),
            InkWell(
              borderRadius: BorderRadius.circular(4),
              onTap: () => controller.switchTab(AppTab.history),
              child: Padding(
                padding: const EdgeInsets.symmetric(horizontal: 4, vertical: 2),
                child: Row(
                  mainAxisSize: MainAxisSize.min,
                  children: [
                    Text(
                      l10n.tr('DASH_VIEW_ALL'),
                      style: TextStyle(
                        color: pal.accent,
                        fontSize: 12,
                        fontWeight: FontWeight.w600,
                      ),
                    ),
                    const SizedBox(width: 3),
                    Icon(Icons.chevron_right_rounded,
                        size: 16, color: pal.accent),
                  ],
                ),
              ),
            ),
          ],
        ),
        const SizedBox(height: 10),
        Container(
          width: double.infinity,
          decoration: BoxDecoration(
            color: pal.cardBg,
            borderRadius: BorderRadius.circular(12),
            border: Border.all(color: pal.borderSubtle),
          ),
          clipBehavior: Clip.antiAlias,
          child: events.isEmpty
              ? Padding(
                  padding: const EdgeInsets.symmetric(
                      horizontal: 24, vertical: 42),
                  child: Column(
                    children: [
                      Container(
                        width: 40,
                        height: 40,
                        decoration: BoxDecoration(
                          color: pal.cardElevated,
                          borderRadius: BorderRadius.circular(10),
                          border: Border.all(color: pal.borderSubtle),
                        ),
                        child: Icon(Icons.history_rounded,
                            size: 19, color: pal.textMuted),
                      ),
                      const SizedBox(height: 14),
                      Text(
                        l10n.tr('DASH_NO_ACTIVITY'),
                        style: TextStyle(
                          color: pal.textPrimary,
                          fontSize: 13.5,
                          fontWeight: FontWeight.w700,
                        ),
                      ),
                      const SizedBox(height: 6),
                      ConstrainedBox(
                        constraints: const BoxConstraints(maxWidth: 440),
                        child: Text(
                          l10n.tr('DASH_NO_ACTIVITY_SUB'),
                          textAlign: TextAlign.center,
                          style: TextStyle(
                            color: pal.textMuted,
                            fontSize: 12,
                            height: 1.45,
                          ),
                        ),
                      ),
                    ],
                  ),
                )
              : _RecentActivityTable(
                  events: events.take(8).toList(), pal: pal, l10n: l10n),
        ),
      ],
    );
  }
}

class _KpiMetric {
  final String label;
  final String value;
  final String caption;
  final Color color;
  final IconData icon;

  const _KpiMetric({
    required this.label,
    required this.value,
    required this.caption,
    required this.color,
    required this.icon,
  });
}

class _UnifiedKpiBar extends StatelessWidget {
  final AppPalette pal;
  final List<_KpiMetric> items;
  final bool compact;

  const _UnifiedKpiBar({
    required this.pal,
    required this.items,
    required this.compact,
  });

  @override
  Widget build(BuildContext context) {
    Widget buildCell(_KpiMetric m) => Padding(
          padding: const EdgeInsets.fromLTRB(20, 16, 18, 16),
          child: Column(
            crossAxisAlignment: CrossAxisAlignment.start,
            children: [
              Row(
                children: [
                  Expanded(
                    child: Text(
                      m.label,
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        color: pal.textSecondary,
                        fontSize: 11.5,
                        fontWeight: FontWeight.w500,
                      ),
                    ),
                  ),
                  Icon(m.icon, size: 15, color: m.color),
                ],
              ),
              const SizedBox(height: 8),
              Text(
                m.value,
                overflow: TextOverflow.ellipsis,
                style: TextStyle(
                  color: pal.textPrimary,
                  fontSize: 22,
                  fontWeight: FontWeight.w700,
                  letterSpacing: -0.4,
                ),
              ),
              const SizedBox(height: 5),
              Text(
                m.caption,
                overflow: TextOverflow.ellipsis,
                style: TextStyle(
                  color: m.color,
                  fontSize: 11.2,
                  fontWeight: FontWeight.w500,
                ),
              ),
            ],
          ),
        );

    return Container(
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: compact
          ? Column(
              children: [
                Row(
                  children: [
                    Expanded(child: buildCell(items[0])),
                    Container(width: 1, height: 92, color: pal.borderSubtle),
                    Expanded(child: buildCell(items[1])),
                  ],
                ),
                Divider(height: 1, color: pal.borderSubtle),
                Row(
                  children: [
                    Expanded(child: buildCell(items[2])),
                    Container(width: 1, height: 92, color: pal.borderSubtle),
                    Expanded(child: buildCell(items[3])),
                  ],
                ),
              ],
            )
          : IntrinsicHeight(
              child: Row(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  for (int i = 0; i < items.length; i++) ...[
                    Expanded(child: buildCell(items[i])),
                    if (i < items.length - 1)
                      VerticalDivider(
                        width: 1,
                        thickness: 1,
                        indent: 14,
                        endIndent: 14,
                        color: pal.borderSubtle,
                      ),
                  ],
                ],
              ),
            ),
    );
  }
}

class _DriveRowItem extends StatelessWidget {
  final StorageDeviceInfo drive;
  final AppController controller;
  final Localization l10n;

  const _DriveRowItem({
    required this.drive,
    required this.controller,
    required this.l10n,
  });

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;
    final badgeText = drive.isExternal
        ? l10n.tr('DASH_BADGE_EXT')
        : (drive.isSystemDrive
            ? l10n.tr('DASH_BADGE_SYS')
            : l10n.tr('DASH_BADGE_LOCAL'));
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

    final pctInt = (drive.usedPercent * 100).round();

    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          children: [
            Container(
              width: 36,
              height: 36,
              decoration: BoxDecoration(
                color: pal.cardElevated,
                borderRadius: BorderRadius.circular(9),
                border: Border.all(color: pal.borderSubtle),
              ),
              child: Icon(
                drive.isExternal ? Icons.usb_rounded : Icons.dns_outlined,
                size: 18,
                color: drive.isExternal ? pal.accent : pal.textSecondary,
              ),
            ),
            const SizedBox(width: 12),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(
                    '[${drive.driveLetter}] ${drive.volumeLabel}',
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      color: pal.textPrimary,
                      fontSize: 13.5,
                      fontWeight: FontWeight.w700,
                    ),
                  ),
                  if (drive.isReady)
                    Text(
                      '${formatBytes(drive.freeBytes)} / ${formatBytes(drive.totalBytes)} (${drive.fileSystem})',
                      overflow: TextOverflow.ellipsis,
                      style: TextStyle(
                        color: pal.textMuted,
                        fontSize: 11.5,
                      ),
                    ),
                ],
              ),
            ),
            const SizedBox(width: 10),
            Container(
              padding: const EdgeInsets.symmetric(horizontal: 9, vertical: 3.5),
              decoration: BoxDecoration(
                color: badgeBg,
                borderRadius: BorderRadius.circular(5),
              ),
              child: Text(
                badgeText,
                style: TextStyle(
                  color: badgeFg,
                  fontSize: 10,
                  fontWeight: FontWeight.w700,
                  letterSpacing: 0.4,
                ),
              ),
            ),
          ],
        ),
        const SizedBox(height: 14),
        if (drive.isReady) ...[
          Row(
            children: [
              Text(
                l10n.tr('DASH_VOLUME_ALLOC'),
                style: TextStyle(
                  color: pal.textMuted,
                  fontSize: 11.2,
                  fontWeight: FontWeight.w500,
                ),
              ),
              const Spacer(),
              Text(
                '$pctInt% ${l10n.tr('DASH_USED')}',
                style: TextStyle(
                  color: barCol,
                  fontSize: 10.8,
                  fontWeight: FontWeight.w700,
                  letterSpacing: 0.3,
                ),
              ),
            ],
          ),
          const SizedBox(height: 6),
          ClipRRect(
            borderRadius: BorderRadius.circular(4),
            child: LinearProgressIndicator(
              value: drive.usedPercent.clamp(0.0, 1.0),
              minHeight: 5,
              backgroundColor: pal.cardElevated,
              valueColor: AlwaysStoppedAnimation<Color>(barCol),
            ),
          ),
        ] else
          Text(
            l10n.tr('DASH_DRIVE_NOT_READY'),
            style: TextStyle(color: pal.textMuted, fontSize: 12),
          ),
        const SizedBox(height: 14),
        Row(
          children: [
            Expanded(
              child: OutlinedButton.icon(
                style: OutlinedButton.styleFrom(
                  backgroundColor: pal.cardElevated,
                  foregroundColor: pal.textPrimary,
                  side: BorderSide(color: pal.borderDefault),
                  padding: const EdgeInsets.symmetric(vertical: 10),
                  shape: RoundedRectangleBorder(
                    borderRadius: BorderRadius.circular(7),
                  ),
                  textStyle: const TextStyle(
                    fontSize: 12,
                    fontWeight: FontWeight.w600,
                  ),
                ),
                onPressed: () =>
                    controller.setBackupSourceDrive(drive.rootPath),
                icon: Icon(Icons.cloud_upload_outlined,
                    size: 14, color: pal.accent),
                label: Text(l10n.tr('DASH_BACKUP_DRIVE')),
              ),
            ),
            const SizedBox(width: 10),
            Expanded(
              child: OutlinedButton.icon(
                style: OutlinedButton.styleFrom(
                  backgroundColor: pal.inputBg,
                  foregroundColor: pal.textSecondary,
                  side: BorderSide(color: pal.borderSubtle),
                  padding: const EdgeInsets.symmetric(vertical: 10),
                  shape: RoundedRectangleBorder(
                    borderRadius: BorderRadius.circular(7),
                  ),
                  textStyle: const TextStyle(
                    fontSize: 12,
                    fontWeight: FontWeight.w600,
                  ),
                ),
                onPressed: () =>
                    controller.setBackupTargetDrive(drive.rootPath),
                icon: const Icon(Icons.track_changes_rounded, size: 14),
                label: Text(l10n.tr('DASH_SET_TARGET')),
              ),
            ),
          ],
        ),
      ],
    );
  }
}

class _QuickTile extends StatefulWidget {
  final IconData icon;
  final String title;
  final String subtitle;
  final Color accentColor;
  final AppPalette pal;
  final String? badge;
  final VoidCallback onTap;

  const _QuickTile({
    required this.icon,
    required this.title,
    required this.subtitle,
    required this.accentColor,
    required this.pal,
    this.badge,
    required this.onTap,
  });

  @override
  State<_QuickTile> createState() => _QuickTileState();
}

class _QuickTileState extends State<_QuickTile> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final pal = widget.pal;
    final col = widget.accentColor;

    return MouseRegion(
      onEnter: (_) => setState(() => _hovered = true),
      onExit: (_) => setState(() => _hovered = false),
      child: Material(
        color: Colors.transparent,
        child: InkWell(
          borderRadius: BorderRadius.circular(12),
          onTap: widget.onTap,
          child: AnimatedContainer(
            duration: const Duration(milliseconds: 140),
            height: 118,
            padding: const EdgeInsets.all(16),
            decoration: BoxDecoration(
              color: _hovered ? pal.cardElevated : pal.cardBg,
              borderRadius: BorderRadius.circular(12),
              border: Border.all(
                color: _hovered
                    ? col.withValues(alpha: 0.55)
                    : pal.borderSubtle,
              ),
            ),
            child: Column(
              crossAxisAlignment: CrossAxisAlignment.start,
              children: [
                Row(
                  children: [
                    Container(
                      width: 32,
                      height: 32,
                      decoration: BoxDecoration(
                        color: col.withValues(alpha: 0.14),
                        borderRadius: BorderRadius.circular(8),
                        border: Border.all(color: col.withValues(alpha: 0.25)),
                      ),
                      child: Icon(widget.icon, size: 16, color: col),
                    ),
                    const Spacer(),
                    if (widget.badge != null)
                      Container(
                        padding: const EdgeInsets.symmetric(
                            horizontal: 8, vertical: 3),
                        decoration: BoxDecoration(
                          color: pal.accentBtn,
                          borderRadius: BorderRadius.circular(5),
                        ),
                        child: Text(
                          widget.badge!,
                          style: TextStyle(
                            color: pal.isLight
                                ? Colors.white
                                : const Color(0xFF06131F),
                            fontSize: 9.5,
                            fontWeight: FontWeight.w800,
                            letterSpacing: 0.4,
                          ),
                        ),
                      ),
                  ],
                ),
                const Spacer(),
                Text(
                  widget.title,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(
                    color: pal.textPrimary,
                    fontSize: 13.5,
                    fontWeight: FontWeight.w700,
                  ),
                ),
                const SizedBox(height: 2),
                Text(
                  widget.subtitle,
                  maxLines: 1,
                  overflow: TextOverflow.ellipsis,
                  style: TextStyle(
                    color: pal.textMuted,
                    fontSize: 11.2,
                  ),
                ),
              ],
            ),
          ),
        ),
      ),
    );
  }
}

class _RecentActivityTable extends StatelessWidget {
  final List<ActivityEventData> events;
  final AppPalette pal;
  final Localization l10n;

  const _RecentActivityTable({
    required this.events,
    required this.pal,
    required this.l10n,
  });

  @override
  Widget build(BuildContext context) {
    return Column(
      children: [
        Container(
          color: pal.cardElevated,
          padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 10),
          child: Row(
            children: [
              _hdr(l10n.tr('COL_TIMESTAMP'), 175),
              _hdr(l10n.tr('COL_OPERATION'), 140),
              _hdr(l10n.tr('COL_PROFILE'), 160),
              _hdr(l10n.tr('COL_FILES'), 70),
              _hdr(l10n.tr('COL_VOLUME'), 100),
              Expanded(child: _hdrText(l10n.tr('COL_STATUS'))),
            ],
          ),
        ),
        for (int i = 0; i < events.length; i++)
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 11),
            decoration: BoxDecoration(
              color: i.isOdd
                  ? (pal.isLight
                      ? Colors.black.withValues(alpha: 0.02)
                      : Colors.white.withValues(alpha: 0.015))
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
                    style: TextStyle(color: pal.textPrimary, fontSize: 12.8),
                  ),
                ),
                SizedBox(
                  width: 160,
                  child: Text(
                    events[i].profileName,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(color: pal.textPrimary, fontSize: 12.8),
                  ),
                ),
                SizedBox(
                  width: 70,
                  child: Text(
                    '${events[i].totalFiles}',
                    style: TextStyle(color: pal.textPrimary, fontSize: 12.8),
                  ),
                ),
                SizedBox(
                  width: 100,
                  child: Text(
                    formatBytes(events[i].originalBytes),
                    style: TextStyle(color: pal.textPrimary, fontSize: 12.8),
                  ),
                ),
                Expanded(
                  child: Align(
                    alignment: Alignment.centerLeft,
                    child: PillBadge(
                      text: events[i].isSuccess
                          ? l10n.tr('STATUS_SUCCESS')
                          : l10n.tr('STATUS_FAILED'),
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
    );
  }

  Widget _hdr(String label, double width) =>
      SizedBox(width: width, child: _hdrText(label));

  Widget _hdrText(String label) => Text(
        label,
        style: TextStyle(
          color: pal.textMuted,
          fontSize: 11.2,
          fontWeight: FontWeight.w700,
        ),
      );
}
