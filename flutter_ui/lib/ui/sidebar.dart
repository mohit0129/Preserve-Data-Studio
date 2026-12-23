import 'package:flutter/material.dart';
import '../l10n/localization.dart';
import '../models/engine_models.dart';
import '../state/app_controller.dart';
import 'modals/help_legal_modals.dart';

class SidebarWidget extends StatelessWidget {
  final AppController controller;
  const SidebarWidget({super.key, required this.controller});

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;
    final l10n = Localization.instance;

    return Container(
      width: 220,
      decoration: BoxDecoration(
        color: pal.sidebarBg,
        border: Border(right: BorderSide(color: pal.borderSubtle, width: 1)),
      ),
      padding: const EdgeInsets.fromLTRB(12, 16, 12, 14),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          Expanded(
            child: SingleChildScrollView(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  _SectionLabel(text: 'WORKFLOWS', color: pal.textMuted),
                  _NavItem(
                    icon: Icons.dashboard_rounded,
                    label: l10n.tr('TAB_DASHBOARD'),
                    tab: AppTab.dashboard,
                    controller: controller,
                  ),
                  _NavItem(
                    icon: Icons.cloud_upload_rounded,
                    label: l10n.tr('TAB_BACKUP'),
                    tab: AppTab.backupWizard,
                    controller: controller,
                  ),
                  _NavItem(
                    icon: Icons.restore_rounded,
                    label: l10n.tr('TAB_RESTORE'),
                    tab: AppTab.restoreStudio,
                    controller: controller,
                  ),
                  const SizedBox(height: 10),
                  Divider(height: 1, color: pal.borderSubtle),
                  const SizedBox(height: 14),
                  _SectionLabel(text: 'MANAGEMENT', color: pal.textMuted),
                  _NavItem(
                    icon: Icons.schedule_rounded,
                    label: l10n.tr('TAB_PROFILES'),
                    tab: AppTab.profiles,
                    controller: controller,
                  ),
                  _NavItem(
                    icon: Icons.verified_user_rounded,
                    label: l10n.tr('TAB_HEALTH'),
                    tab: AppTab.healthCheck,
                    controller: controller,
                  ),
                  _NavItem(
                    icon: Icons.receipt_long_rounded,
                    label: l10n.tr('TAB_HISTORY'),
                    tab: AppTab.history,
                    controller: controller,
                  ),
                  _NavItem(
                    icon: Icons.handyman_rounded,
                    label: l10n.tr('TAB_OTHER_TOOLS'),
                    tab: AppTab.otherTools,
                    controller: controller,
                  ),
                  const SizedBox(height: 10),
                  Divider(height: 1, color: pal.borderSubtle),
                  const SizedBox(height: 14),
                  _SectionLabel(text: 'SYSTEM', color: pal.textMuted),
                  _NavItem(
                    icon: Icons.settings_rounded,
                    label: l10n.tr('TAB_SETTINGS'),
                    tab: AppTab.settings,
                    controller: controller,
                  ),
                ],
              ),
            ),
          ),
          const SizedBox(height: 10),
          Row(
            children: [
              Expanded(
                child: TextButton.icon(
                  onPressed: () => showHelpDialog(context, controller),
                  icon: Icon(Icons.help_outline_rounded,
                      size: 15, color: pal.textSecondary),
                  label: Text('Help',
                      style: TextStyle(color: pal.textSecondary, fontSize: 12)),
                  style: TextButton.styleFrom(
                    padding: const EdgeInsets.symmetric(vertical: 6),
                    minimumSize: Size.zero,
                    tapTargetSize: MaterialTapTargetSize.shrinkWrap,
                  ),
                ),
              ),
              Expanded(
                child: TextButton.icon(
                  onPressed: () => showTermsOfUseDialog(context, controller),
                  icon: Icon(Icons.gavel_rounded,
                      size: 15, color: pal.textSecondary),
                  label: Text('Terms',
                      style: TextStyle(color: pal.textSecondary, fontSize: 12)),
                  style: TextButton.styleFrom(
                    padding: const EdgeInsets.symmetric(vertical: 6),
                    minimumSize: Size.zero,
                    tapTargetSize: MaterialTapTargetSize.shrinkWrap,
                  ),
                ),
              ),
            ],
          ),
          const SizedBox(height: 6),
          Container(
            width: double.infinity,
            padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 10),
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(10),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: Row(
              children: [
                Icon(
                  controller.isProcessElevated
                      ? Icons.verified_user_rounded
                      : Icons.speed_rounded,
                  size: 16,
                  color: controller.isProcessElevated
                      ? pal.success
                      : pal.accent,
                ),
                const SizedBox(width: 8),
                Expanded(
                  child: Text(
                    controller.isProcessElevated
                        ? 'Admin • ${controller.systemInfo.hwCores} Threads'
                        : '${controller.systemInfo.hwCores} Threads',
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      color: pal.textSecondary,
                      fontSize: 12,
                      fontWeight: FontWeight.w500,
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
}

class _SectionLabel extends StatelessWidget {
  final String text;
  final Color color;
  const _SectionLabel({required this.text, required this.color});

  @override
  Widget build(BuildContext context) {
    return Padding(
      padding: const EdgeInsets.only(left: 8, bottom: 7),
      child: Text(
        text,
        style: TextStyle(
          color: color,
          fontSize: 11,
          fontWeight: FontWeight.w700,
          letterSpacing: 0.9,
        ),
      ),
    );
  }
}

class _NavItem extends StatelessWidget {
  final IconData icon;
  final String label;
  final AppTab tab;
  final AppController controller;

  const _NavItem({
    required this.icon,
    required this.label,
    required this.tab,
    required this.controller,
  });

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;
    final active = controller.activeTab == tab;

    return Padding(
      padding: const EdgeInsets.only(bottom: 4),
      child: Material(
        color: Colors.transparent,
        child: InkWell(
          borderRadius: BorderRadius.circular(9),
          onTap: () => controller.switchTab(tab),
          hoverColor: pal.isLight
              ? Colors.black.withValues(alpha: 0.04)
              : Colors.white.withValues(alpha: 0.05),
          child: AnimatedContainer(
            duration: const Duration(milliseconds: 140),
            height: 40,
            decoration: BoxDecoration(
              color: active ? pal.navActiveBg : Colors.transparent,
              borderRadius: BorderRadius.circular(9),
              border: active
                  ? Border.all(
                      color: pal.navBarAccent.withValues(alpha: 0.30),
                      width: 1,
                    )
                  : null,
            ),
            child: Row(
              children: [
                if (active)
                  Container(
                    width: 3.5,
                    height: 22,
                    margin: const EdgeInsets.only(left: 3, right: 9),
                    decoration: BoxDecoration(
                      color: pal.navBarAccent,
                      borderRadius: BorderRadius.circular(3),
                    ),
                  )
                else
                  const SizedBox(width: 15.5),
                Icon(
                  icon,
                  size: 18,
                  color: active ? pal.navActiveText : pal.textSecondary,
                ),
                const SizedBox(width: 11),
                Expanded(
                  child: Text(
                    label,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      color: active ? pal.navActiveText : pal.textSecondary,
                      fontSize: 13.5,
                      fontWeight: active ? FontWeight.w600 : FontWeight.w500,
                    ),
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
