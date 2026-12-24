import 'package:flutter/material.dart';
import '../../l10n/localization.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

String formatReadableTimestamp(String rawIso) {
  final trimmed = rawIso.trim();
  if (trimmed.isEmpty) return '—';
  final dt = DateTime.tryParse(trimmed)?.toLocal();
  if (dt == null) return trimmed;
  const months = [
    'Jan',
    'Feb',
    'Mar',
    'Apr',
    'May',
    'Jun',
    'Jul',
    'Aug',
    'Sep',
    'Oct',
    'Nov',
    'Dec',
  ];
  final month = months[dt.month - 1];
  final hour24 = dt.hour;
  final ampm = hour24 >= 12 ? 'PM' : 'AM';
  final hour12 = hour24 == 0 ? 12 : (hour24 > 12 ? hour24 - 12 : hour24);
  final min = dt.minute.toString().padLeft(2, '0');
  return '$month ${dt.day}, ${dt.year}  •  $hour12:$min $ampm';
}

enum _LogStatusFilter { all, success, cancelled, failed }

enum _LogOpFilter { all, backup, restore, healthCheck, otherTools }

class HistoryView extends StatefulWidget {
  final AppController controller;
  const HistoryView({super.key, required this.controller});

  @override
  State<HistoryView> createState() => _HistoryViewState();
}

class _HistoryViewState extends State<HistoryView> {
  _LogStatusFilter _statusFilter = _LogStatusFilter.all;
  _LogOpFilter _opFilter = _LogOpFilter.all;

  static bool _isCancelledEvent(ActivityEventData ev) {
    if (ev.isSuccess) return false;
    final combined = '${ev.operationType} ${ev.details}'.toLowerCase();
    return combined.contains('cancel');
  }

  static _LogOpFilter _classifyOp(String opType) {
    final op = opType.toLowerCase();
    if (op.contains('backup')) return _LogOpFilter.backup;
    if (op.contains('restore')) return _LogOpFilter.restore;
    if (op.contains('health') || op.contains('verify') || op.contains('check')) {
      return _LogOpFilter.healthCheck;
    }
    return _LogOpFilter.otherTools;
  }

  bool _matches(ActivityEventData ev) {
    switch (_statusFilter) {
      case _LogStatusFilter.success:
        if (!ev.isSuccess) return false;
      case _LogStatusFilter.cancelled:
        if (!_isCancelledEvent(ev)) return false;
      case _LogStatusFilter.failed:
        if (ev.isSuccess || _isCancelledEvent(ev)) return false;
      case _LogStatusFilter.all:
        break;
    }

    if (_opFilter != _LogOpFilter.all &&
        _classifyOp(ev.operationType) != _opFilter) {
      return false;
    }
    return true;
  }

  @override
  Widget build(BuildContext context) {
    final controller = widget.controller;
    final pal = controller.palette;
    final l10n = Localization.instance;
    final allEvents = controller.activityEvents;
    final events = allEvents.where(_matches).toList();

    return Padding(
      padding: const EdgeInsets.fromLTRB(24, 20, 24, 20),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          PageHeader(
            title: l10n.tr('HIST_TITLE'),
            subtitle: l10n.tr('HIST_SUBTITLE'),
            accentColor: pal.accent,
            pal: pal,
          ),
          Wrap(
            spacing: 12,
            runSpacing: 10,
            crossAxisAlignment: WrapCrossAlignment.center,
            children: [
              SizedBox(
                width: 190,
                child: DropdownButtonFormField<_LogStatusFilter>(
                  key: const Key('history_status_filter'),
                  isExpanded: true,
                  initialValue: _statusFilter,
                  dropdownColor: pal.popupBg,
                  decoration: const InputDecoration(
                    labelText: 'Status Filter',
                    isDense: true,
                    contentPadding:
                        EdgeInsets.symmetric(horizontal: 12, vertical: 10),
                  ),
                  items: const [
                    DropdownMenuItem(
                        value: _LogStatusFilter.all, child: Text('All Statuses')),
                    DropdownMenuItem(
                        value: _LogStatusFilter.success, child: Text('Success')),
                    DropdownMenuItem(
                        value: _LogStatusFilter.cancelled,
                        child: Text('Cancelled')),
                    DropdownMenuItem(
                        value: _LogStatusFilter.failed, child: Text('Failed')),
                  ],
                  onChanged: (v) {
                    if (v != null) setState(() => _statusFilter = v);
                  },
                ),
              ),
              SizedBox(
                width: 205,
                child: DropdownButtonFormField<_LogOpFilter>(
                  key: const Key('history_op_filter'),
                  isExpanded: true,
                  initialValue: _opFilter,
                  dropdownColor: pal.popupBg,
                  decoration: const InputDecoration(
                    labelText: 'Operation Type',
                    isDense: true,
                    contentPadding:
                        EdgeInsets.symmetric(horizontal: 12, vertical: 10),
                  ),
                  items: const [
                    DropdownMenuItem(
                        value: _LogOpFilter.all, child: Text('All Operations')),
                    DropdownMenuItem(
                        value: _LogOpFilter.backup, child: Text('Backup')),
                    DropdownMenuItem(
                        value: _LogOpFilter.restore, child: Text('Restore')),
                    DropdownMenuItem(
                        value: _LogOpFilter.healthCheck,
                        child: Text('Health Check')),
                    DropdownMenuItem(
                        value: _LogOpFilter.otherTools,
                        child: Text('Other Tools')),
                  ],
                  onChanged: (v) {
                    if (v != null) setState(() => _opFilter = v);
                  },
                ),
              ),
              if (_statusFilter != _LogStatusFilter.all ||
                  _opFilter != _LogOpFilter.all)
                TextButton.icon(
                  onPressed: () => setState(() {
                    _statusFilter = _LogStatusFilter.all;
                    _opFilter = _LogOpFilter.all;
                  }),
                  icon: const Icon(Icons.clear_rounded, size: 16),
                  label: const Text('Reset Filters'),
                ),
              Text(
                'Showing ${events.length} of ${allEvents.length}',
                style: TextStyle(color: pal.textMuted, fontSize: 12.5),
              ),
              OutlinedButton.icon(
                style: secondaryBtnStyle(pal),
                onPressed: allEvents.isEmpty
                    ? null
                    : () async {
                        final ok = await showConfirmYesNoDialog(
                          context,
                          pal: pal,
                          title: 'Clear All Activity History?',
                          message:
                              'Are you sure you want to delete all ${allEvents.length} activity log entries?\n\nYour Dashboard KPI totals will stay preserved.',
                          yesLabel: 'Yes, Clear',
                          noLabel: 'No',
                        );
                        if (ok) controller.clearActivityHistory();
                      },
                icon: const Icon(Icons.delete_outline_rounded, size: 17),
                label: Text(l10n.tr('HIST_CLEAR')),
              ),
            ],
          ),
          const SizedBox(height: 12),
          Expanded(
            child: events.isEmpty
                ? Align(
                    alignment: Alignment.topCenter,
                    child: EmptyStateCard(
                      icon: Icons.receipt_long_rounded,
                      title: allEvents.isEmpty
                          ? l10n.tr('HIST_EMPTY_TITLE')
                          : 'No Matching Activity Logs',
                      subtitle: allEvents.isEmpty
                          ? l10n.tr('HIST_EMPTY_SUB')
                          : 'Try changing the Status or Operation Type filter above.',
                      pal: pal,
                    ),
                  )
                : Container(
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
                          padding: const EdgeInsets.symmetric(
                              horizontal: 14, vertical: 11),
                          child: Row(
                            children: [
                              _col(l10n.tr('COL_TIMESTAMP'), 195, pal),
                              _col(l10n.tr('COL_OPERATION'), 145, pal),
                              _col(l10n.tr('COL_PROFILE'), 160, pal),
                              _col(l10n.tr('COL_FILES'), 68, pal),
                              _col(l10n.tr('COL_VOLUME'), 100, pal),
                              _col(l10n.tr('COL_DURATION'), 88, pal),
                              Expanded(
                                  child: _hdrText(l10n.tr('COL_DETAILS'), pal)),
                            ],
                          ),
                        ),
                        Expanded(
                          child: ListView.builder(
                            itemCount: events.length,
                            itemBuilder: (_, idx) {
                              final ev = events[idx];
                              final cancelled = _isCancelledEvent(ev);
                              final statusText = ev.isSuccess
                                  ? l10n.tr('STATUS_SUCCESS')
                                  : (cancelled
                                      ? 'CANCELLED'
                                      : l10n.tr('STATUS_FAILED'));
                              final statusBg = ev.isSuccess
                                  ? pal.successSoft
                                  : (cancelled
                                      ? pal.warningSoft
                                      : pal.dangerSoft);
                              final statusFg = ev.isSuccess
                                  ? pal.success
                                  : (cancelled ? pal.warning : pal.danger);

                              return Container(
                                padding: const EdgeInsets.symmetric(
                                    horizontal: 14, vertical: 10),
                                decoration: BoxDecoration(
                                  border: Border(
                                      top: BorderSide(color: pal.borderSubtle)),
                                ),
                                child: Row(
                                  crossAxisAlignment: CrossAxisAlignment.center,
                                  children: [
                                    SizedBox(
                                      width: 195,
                                      child: Tooltip(
                                        message: ev.timestampIso,
                                        child: Text(
                                          formatReadableTimestamp(
                                              ev.timestampIso),
                                          overflow: TextOverflow.ellipsis,
                                          style: TextStyle(
                                            color: pal.textSecondary,
                                            fontSize: 12.2,
                                            fontWeight: FontWeight.w500,
                                          ),
                                        ),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 145,
                                      child: Text(
                                        ev.operationType,
                                        overflow: TextOverflow.ellipsis,
                                        style: TextStyle(
                                            color: pal.textPrimary,
                                            fontSize: 13),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 160,
                                      child: Text(
                                        ev.profileName,
                                        overflow: TextOverflow.ellipsis,
                                        style: TextStyle(
                                            color: pal.textPrimary,
                                            fontSize: 13),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 68,
                                      child: Text(
                                        '${ev.totalFiles}',
                                        style: TextStyle(
                                            color: pal.textPrimary,
                                            fontSize: 13),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 100,
                                      child: Text(
                                        formatBytes(ev.originalBytes),
                                        style: TextStyle(
                                            color: pal.textPrimary,
                                            fontSize: 13),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 88,
                                      child: Text(
                                        '${ev.durationMs} ms',
                                        style: TextStyle(
                                            color: pal.textSecondary,
                                            fontSize: 12.5),
                                      ),
                                    ),
                                    Expanded(
                                      child: Row(
                                        children: [
                                          PillBadge(
                                            text: statusText,
                                            bgColor: statusBg,
                                            textColor: statusFg,
                                          ),
                                          const SizedBox(width: 8),
                                          Expanded(
                                            child: Text(
                                              ev.details,
                                              overflow: TextOverflow.ellipsis,
                                              style: TextStyle(
                                                  color: pal.textSecondary,
                                                  fontSize: 12.5),
                                            ),
                                          ),
                                        ],
                                      ),
                                    ),
                                  ],
                                ),
                              );
                            },
                          ),
                        ),
                      ],
                    ),
                  ),
          ),
        ],
      ),
    );
  }

  Widget _col(String text, double w, AppPalette pal) =>
      SizedBox(width: w, child: _hdrText(text, pal));

  Widget _hdrText(String text, AppPalette pal) => Text(
        text,
        style: TextStyle(
          color: pal.textSecondary,
          fontSize: 12,
          fontWeight: FontWeight.w700,
        ),
      );
}
