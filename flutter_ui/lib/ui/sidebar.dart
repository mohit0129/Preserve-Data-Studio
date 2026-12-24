import 'package:flutter/material.dart';
import '../l10n/localization.dart';
import '../models/engine_models.dart';
import '../services/engine_ffi.dart';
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
      width: 222,
      decoration: BoxDecoration(
        color: pal.sidebarBg,
        border: Border(right: BorderSide(color: pal.borderSubtle, width: 1)),
      ),
      padding: const EdgeInsets.fromLTRB(14, 16, 14, 14),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          // Full-height sidebar brand header (matches screenshot)
          GestureDetector(
            behavior: HitTestBehavior.translucent,
            onPanStart: (_) => WindowService.startDrag(),
            child: Padding(
              padding: const EdgeInsets.fromLTRB(4, 2, 4, 20),
              child: Row(
                children: [
                  ClipRRect(
                    borderRadius: BorderRadius.circular(9),
                    child: Image.asset(
                      'assets/images/Preserve.png',
                      width: 34,
                      height: 34,
                      cacheWidth: 102,
                      cacheHeight: 102,
                      fit: BoxFit.cover,
                      filterQuality: FilterQuality.medium,
                    ),
                  ),
                  const SizedBox(width: 10),
                  Expanded(
                    child: Column(
                      crossAxisAlignment: CrossAxisAlignment.start,
                      children: [
                        Text(
                          'PreserveData',
                          overflow: TextOverflow.ellipsis,
                          style: TextStyle(
                            color: pal.textPrimary,
                            fontSize: 14,
                            fontWeight: FontWeight.w700,
                            letterSpacing: -0.2,
                          ),
                        ),
                        Text(
                          'Version ${controller.extData.shortVersion}',
                          overflow: TextOverflow.ellipsis,
                          style: TextStyle(
                            color: pal.textMuted,
                            fontSize: 10.5,
                            fontWeight: FontWeight.w500,
                          ),
                        ),
                      ],
                    ),
                  ),
                ],
              ),
            ),
          ),

          Expanded(
            child: SingleChildScrollView(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  _SectionLabel(
                      text: l10n.tr('NAV_SEC_BACKUP'), color: pal.textMuted),
                  _NavItem(
                    icon: Icons.grid_view_rounded,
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
                  const SizedBox(height: 16),
                  _SectionLabel(
                      text: l10n.tr('NAV_SEC_MANAGE'), color: pal.textMuted),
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
                    icon: Icons.build_rounded,
                    label: l10n.tr('TAB_OTHER_TOOLS'),
                    tab: AppTab.otherTools,
                    controller: controller,
                  ),
                  const SizedBox(height: 16),
                  _SectionLabel(
                      text: l10n.tr('NAV_SEC_SYSTEM'), color: pal.textMuted),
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
              TextButton.icon(
                onPressed: () => showHelpDialog(context, controller),
                icon: Icon(Icons.help_outline_rounded,
                    size: 14, color: pal.textSecondary),
                label: Text(l10n.tr('HELP'),
                    style: TextStyle(color: pal.textSecondary, fontSize: 12)),
                style: TextButton.styleFrom(
                  padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 6),
                  minimumSize: Size.zero,
                  tapTargetSize: MaterialTapTargetSize.shrinkWrap,
                ),
              ),
              const SizedBox(width: 8),
              TextButton.icon(
                onPressed: () => showTermsOfUseDialog(context, controller),
                icon: Icon(Icons.gavel_rounded,
                    size: 14, color: pal.textSecondary),
                label: Text(l10n.tr('TERMS'),
                    style: TextStyle(color: pal.textSecondary, fontSize: 12)),
                style: TextButton.styleFrom(
                  padding: const EdgeInsets.symmetric(horizontal: 6, vertical: 6),
                  minimumSize: Size.zero,
                  tapTargetSize: MaterialTapTargetSize.shrinkWrap,
                ),
              ),
            ],
          ),
          const SizedBox(height: 8),
          Container(
            width: double.infinity,
            padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 10),
            decoration: BoxDecoration(
              color: pal.cardBg,
              borderRadius: BorderRadius.circular(11),
              border: Border.all(color: pal.borderSubtle),
            ),
            child: Row(
              children: [
                Icon(
                  controller.isProcessElevated
                      ? Icons.verified_user_outlined
                      : Icons.speed_rounded,
                  size: 16,
                  color:
                      controller.isProcessElevated ? pal.success : pal.accent,
                ),
                const SizedBox(width: 9),
                Expanded(
                  child: Column(
                    crossAxisAlignment: CrossAxisAlignment.start,
                    children: [
                      Text(
                        controller.isProcessElevated
                            ? '${l10n.tr('ADMIN_THREADS')} • ${controller.systemInfo.hwCores} ${l10n.tr('THREADS')}'
                            : '${controller.systemInfo.hwCores} ${l10n.tr('THREADS')}',
                        overflow: TextOverflow.ellipsis,
                        style: TextStyle(
                          color: pal.textPrimary,
                          fontSize: 11.5,
                          fontWeight: FontWeight.w600,
                        ),
                      ),
                      const SizedBox(height: 1),
                      Text(
                        controller.daemonStatus.running
                            ? l10n.tr('ENGINE_WARM')
                            : l10n.tr('ENGINE_READY'),
                        overflow: TextOverflow.ellipsis,
                        style: TextStyle(
                          color: controller.daemonStatus.running
                              ? pal.success
                              : pal.success.withValues(alpha: 0.85),
                          fontSize: 10.5,
                          fontWeight: FontWeight.w500,
                        ),
                      ),
                    ],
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
      padding: const EdgeInsets.only(left: 10, bottom: 7),
      child: Text(
        text,
        style: TextStyle(
          color: color,
          fontSize: 10,
          fontWeight: FontWeight.w700,
          letterSpacing: 1.0,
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
      padding: const EdgeInsets.only(bottom: 3),
      child: Material(
        color: Colors.transparent,
        child: InkWell(
          borderRadius: BorderRadius.circular(8),
          onTap: () => controller.switchTab(tab),
          hoverColor: pal.isLight
              ? Colors.black.withValues(alpha: 0.04)
              : Colors.white.withValues(alpha: 0.04),
          child: AnimatedContainer(
            duration: const Duration(milliseconds: 140),
            height: 36,
            padding: const EdgeInsets.symmetric(horizontal: 11),
            decoration: BoxDecoration(
              color: active ? pal.navActiveBg : Colors.transparent,
              borderRadius: BorderRadius.circular(8),
              border: active
                  ? Border.all(
                      color: pal.borderDefault.withValues(alpha: 0.9),
                      width: 1,
                    )
                  : null,
            ),
            child: Row(
              children: [
                Icon(
                  icon,
                  size: 16.5,
                  color: active ? pal.accent : pal.textMuted,
                ),
                const SizedBox(width: 11),
                Expanded(
                  child: Text(
                    label,
                    maxLines: 1,
                    overflow: TextOverflow.ellipsis,
                    style: TextStyle(
                      color: active ? pal.navActiveText : pal.textSecondary,
                      fontSize: 12.8,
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
