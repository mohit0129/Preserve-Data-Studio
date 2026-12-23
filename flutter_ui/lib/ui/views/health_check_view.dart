import 'package:flutter/material.dart';
import '../../models/engine_models.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';

class HealthCheckView extends StatefulWidget {
  final AppController controller;
  const HealthCheckView({super.key, required this.controller});

  @override
  State<HealthCheckView> createState() => _HealthCheckViewState();
}

class _HealthCheckViewState extends State<HealthCheckView> {
  late final TextEditingController _archiveCtrl;
  late final TextEditingController _passCtrl;

  @override
  void initState() {
    super.initState();
    _archiveCtrl =
        TextEditingController(text: widget.controller.healthArchivePath);
    _passCtrl =
        TextEditingController(text: widget.controller.healthPassword);
  }

  @override
  void didUpdateWidget(covariant HealthCheckView oldWidget) {
    super.didUpdateWidget(oldWidget);
    final c = widget.controller;
    if (_archiveCtrl.text != c.healthArchivePath) {
      _archiveCtrl.text = c.healthArchivePath;
    }
    if (_passCtrl.text != c.healthPassword) {
      _passCtrl.text = c.healthPassword;
    }
  }

  @override
  void dispose() {
    _archiveCtrl.dispose();
    _passCtrl.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    final ctrl = widget.controller;
    final pal = ctrl.palette;
    final report = ctrl.healthReport;

    return Padding(
      padding: const EdgeInsets.fromLTRB(24, 20, 24, 20),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          PageHeader(
            title: 'Archive Health & Integrity Center',
            subtitle:
                'Perform deep cryptographic SHA-256 verification and stream CRC tests across any backup archive.',
            accentColor: pal.brandTeal,
            pal: pal,
          ),

          // Target Archive Bar
          Container(
            padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 14),
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(12),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: Row(
              children: [
                Text(
                  'Archive to Verify:',
                  style: TextStyle(
                      color: pal.textSecondary,
                      fontSize: 13,
                      fontWeight: FontWeight.w500),
                ),
                const SizedBox(width: 12),
                Expanded(
                  child: TextField(
                    controller: _archiveCtrl,
                    onChanged: (v) => ctrl.healthArchivePath = v,
                    decoration: const InputDecoration(
                        hintText: 'Select a .pdi, .zip, or .pvault archive...'),
                  ),
                ),
                const SizedBox(width: 8),
                SizedBox(
                  width: 200,
                  child: TextField(
                    key: const Key('health_password_field'),
                    controller: _passCtrl,
                    obscureText: true,
                    onChanged: (v) => ctrl.healthPassword = v,
                    onSubmitted: (_) =>
                        ctrl.isCheckingHealth ? null : ctrl.runHealthCheck(),
                    decoration: const InputDecoration(
                        hintText: 'Password (if encrypted)'),
                  ),
                ),
                const SizedBox(width: 8),
                OutlinedButton.icon(
                  style: secondaryBtnStyle(pal),
                  onPressed: () {
                    final chosen =
                        ctrl.pickSingleArchive('Select Backup File to Verify');
                    if (chosen != null) {
                      _archiveCtrl.text = chosen;
                      ctrl.healthArchivePath = chosen;
                    }
                  },
                  icon: const Icon(Icons.folder_open_rounded, size: 16),
                  label: const Text('Browse...'),
                ),
                const SizedBox(width: 8),
                ElevatedButton.icon(
                  style: primaryBtnStyle(pal),
                  onPressed:
                      ctrl.isCheckingHealth ? null : () => ctrl.runHealthCheck(),
                  icon: const Icon(Icons.verified_user_rounded, size: 17),
                  label: Text(ctrl.isCheckingHealth
                      ? 'SCANNING...'
                      : 'RUN INTEGRITY SCAN'),
                ),
              ],
            ),
          ),
          const SizedBox(height: 12),

          if (report != null) ...[
            Container(
              width: double.infinity,
              padding: const EdgeInsets.symmetric(horizontal: 18, vertical: 14),
              decoration: BoxDecoration(
                color: report.overallArchiveHealthy
                    ? pal.successSoft
                    : pal.dangerSoft,
                borderRadius: BorderRadius.circular(12),
                border: Border.all(
                  color: (report.overallArchiveHealthy
                          ? pal.success
                          : pal.danger)
                      .withValues(alpha: 0.55),
                ),
              ),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Row(
                    children: [
                      Icon(
                        report.overallArchiveHealthy
                            ? Icons.check_circle_rounded
                            : Icons.warning_amber_rounded,
                        size: 19,
                        color: report.overallArchiveHealthy
                            ? pal.success
                            : pal.danger,
                      ),
                      const SizedBox(width: 8),
                      Text(
                        report.overallArchiveHealthy
                            ? 'STATUS: 100% HEALTHY - ALL CHECKSUMS MATCH'
                            : 'STATUS: INTEGRITY ISSUES DETECTED',
                        style: TextStyle(
                          color: report.overallArchiveHealthy
                              ? pal.success
                              : pal.danger,
                          fontSize: 14,
                          fontWeight: FontWeight.w700,
                        ),
                      ),
                    ],
                  ),
                  const SizedBox(height: 6),
                  Text(
                    'Total Files: ${report.totalEntries}   |   Verified Intact: ${report.healthyEntries}   |   Corrupted: ${report.corruptedEntries}   |   Data Volume: ${formatBytes(report.totalBytes)}',
                    style: TextStyle(color: pal.textPrimary, fontSize: 13),
                  ),
                ],
              ),
            ),
            const SizedBox(height: 14),
            Text(
              'Detailed File Integrity Verification Matrix:',
              style: TextStyle(
                color: pal.textPrimary,
                fontSize: 14.5,
                fontWeight: FontWeight.w700,
              ),
            ),
            const SizedBox(height: 8),
            Expanded(
              child: Container(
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
                          Expanded(child: _hdrText('File Relative Path', pal)),
                          _col('Size', 100, pal),
                          _col('Manifest Hash (Expected)', 200, pal),
                          _col('Calculated Hash', 200, pal),
                          _col('Integrity Status', 130, pal),
                        ],
                      ),
                    ),
                    Expanded(
                      child: ListView.builder(
                        itemCount: report.records.length,
                        itemBuilder: (_, idx) {
                          final rec = report.records[idx];
                          final exp = rec.manifestSha256.isEmpty
                              ? '(none)'
                              : '${rec.manifestSha256.substring(0, rec.manifestSha256.length.clamp(0, 16))}...';
                          final got = rec.computedSha256.isEmpty
                              ? '(none)'
                              : '${rec.computedSha256.substring(0, rec.computedSha256.length.clamp(0, 16))}...';

                          return Container(
                            padding: const EdgeInsets.symmetric(
                                horizontal: 14, vertical: 10),
                            decoration: BoxDecoration(
                              border: Border(
                                  top: BorderSide(color: pal.borderSubtle)),
                            ),
                            child: Row(
                              children: [
                                Expanded(
                                  child: Text(
                                    rec.relativePath,
                                    overflow: TextOverflow.ellipsis,
                                    style: TextStyle(
                                        color: pal.textPrimary, fontSize: 13),
                                  ),
                                ),
                                SizedBox(
                                  width: 100,
                                  child: Text(
                                    formatBytes(rec.sizeBytes),
                                    style: TextStyle(
                                        color: pal.textPrimary, fontSize: 13),
                                  ),
                                ),
                                SizedBox(
                                  width: 200,
                                  child: Text(
                                    exp,
                                    style: TextStyle(
                                      color: pal.textSecondary,
                                      fontFamily: 'Consolas',
                                      fontSize: 12,
                                    ),
                                  ),
                                ),
                                SizedBox(
                                  width: 200,
                                  child: Text(
                                    got,
                                    style: TextStyle(
                                      color: pal.textSecondary,
                                      fontFamily: 'Consolas',
                                      fontSize: 12,
                                    ),
                                  ),
                                ),
                                SizedBox(
                                  width: 130,
                                  child: Align(
                                    alignment: Alignment.centerLeft,
                                    child: PillBadge(
                                      text: rec.isHealthy
                                          ? '100% OK'
                                          : 'CORRUPTED',
                                      bgColor: rec.isHealthy
                                          ? pal.successSoft
                                          : pal.dangerSoft,
                                      textColor: rec.isHealthy
                                          ? pal.success
                                          : pal.danger,
                                    ),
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
          ] else
            EmptyStateCard(
              icon: Icons.verified_user_rounded,
              title: 'Ready for Deep Cryptographic Verification',
              subtitle:
                  "Select any .pdi, .zip, or .pvault archive above and click 'RUN INTEGRITY SCAN' to validate every file checksum.",
              pal: pal,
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
