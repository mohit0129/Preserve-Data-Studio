import 'package:flutter/material.dart';
import '../../l10n/localization.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

class HistoryView extends StatelessWidget {
  final AppController controller;
  const HistoryView({super.key, required this.controller});

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;
    final l10n = Localization.instance;
    final events = controller.activityEvents;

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
          SizedBox(
            width: 220,
            height: 36,
            child: OutlinedButton.icon(
              style: secondaryBtnStyle(pal),
              onPressed: events.isEmpty
                  ? null
                  : () async {
                      final ok = await showConfirmYesNoDialog(
                        context,
                        pal: pal,
                        title: 'Clear All Activity History?',
                        message:
                            'Are you sure you want to delete all ${events.length} activity log entries?\n\nYour Dashboard KPI totals will stay preserved.',
                        yesLabel: 'Yes, Clear',
                        noLabel: 'No',
                      );
                      if (ok) controller.clearActivityHistory();
                    },
              icon: const Icon(Icons.delete_outline_rounded, size: 17),
              label: Text(l10n.tr('HIST_CLEAR')),
            ),
          ),
          const SizedBox(height: 12),
          Expanded(
            child: events.isEmpty
                ? Align(
                    alignment: Alignment.topCenter,
                    child: EmptyStateCard(
                      icon: Icons.receipt_long_rounded,
                      title: l10n.tr('HIST_EMPTY_TITLE'),
                      subtitle: l10n.tr('HIST_EMPTY_SUB'),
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
                              _col(l10n.tr('COL_TIMESTAMP'), 175, pal),
                              _col(l10n.tr('COL_OPERATION'), 145, pal),
                              _col(l10n.tr('COL_PROFILE'), 165, pal),
                              _col(l10n.tr('COL_FILES'), 75, pal),
                              _col(l10n.tr('COL_VOLUME'), 105, pal),
                              _col(l10n.tr('COL_DURATION'), 95, pal),
                              Expanded(
                                  child:
                                      _hdrText(l10n.tr('COL_DETAILS'), pal)),
                            ],
                          ),
                        ),
                        Expanded(
                          child: ListView.builder(
                            itemCount: events.length,
                            itemBuilder: (_, idx) {
                              final ev = events[idx];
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
                                      width: 175,
                                      child: Text(
                                        ev.timestampIso,
                                        style: TextStyle(
                                          color: pal.textSecondary,
                                          fontFamily: 'Consolas',
                                          fontSize: 12,
                                        ),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 145,
                                      child: Text(
                                        ev.operationType,
                                        style: TextStyle(
                                            color: pal.textPrimary,
                                            fontSize: 13),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 165,
                                      child: Text(
                                        ev.profileName,
                                        overflow: TextOverflow.ellipsis,
                                        style: TextStyle(
                                            color: pal.textPrimary,
                                            fontSize: 13),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 75,
                                      child: Text(
                                        '${ev.totalFiles}',
                                        style: TextStyle(
                                            color: pal.textPrimary,
                                            fontSize: 13),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 105,
                                      child: Text(
                                        formatBytes(ev.originalBytes),
                                        style: TextStyle(
                                            color: pal.textPrimary,
                                            fontSize: 13),
                                      ),
                                    ),
                                    SizedBox(
                                      width: 95,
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
                                            text: ev.isSuccess
                                                ? l10n.tr('STATUS_SUCCESS')
                                                : l10n.tr('STATUS_FAILED'),
                                            bgColor: ev.isSuccess
                                                ? pal.successSoft
                                                : pal.dangerSoft,
                                            textColor: ev.isSuccess
                                                ? pal.success
                                                : pal.danger,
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
