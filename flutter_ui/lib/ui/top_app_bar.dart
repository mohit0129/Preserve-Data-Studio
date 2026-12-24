import 'package:flutter/material.dart';
import '../l10n/localization.dart';
import '../models/engine_models.dart';
import '../services/engine_ffi.dart';
import '../state/app_controller.dart';
import '../theme/app_theme.dart';
import 'modals/sidebar_dialogs.dart';

class TopAppBarWidget extends StatefulWidget {
  final AppController controller;
  const TopAppBarWidget({super.key, required this.controller});

  @override
  State<TopAppBarWidget> createState() => _TopAppBarWidgetState();
}

class _TopAppBarWidgetState extends State<TopAppBarWidget> {
  final GlobalKey _settingsBtnKey = GlobalKey();
  bool _closeHover = false;

  void _openSettingsMenu() {
    final ctrl = widget.controller;
    final box =
        _settingsBtnKey.currentContext?.findRenderObject() as RenderBox?;
    if (box == null) return;
    final offset = box.localToGlobal(Offset.zero);

    showDialog<void>(
      context: context,
      barrierColor: Colors.transparent,
      builder: (ctx) {
        return Stack(
          children: [
            Positioned(
              top: offset.dy + box.size.height + 4,
              right: 16,
              child: Material(
                color: Colors.transparent,
                child: ListenableBuilder(
                  listenable: ctrl,
                  builder: (_, _) {
                    final p = ctrl.palette;
                    final l10n = Localization.instance;
                    return Container(
                      width: 240,
                      padding: const EdgeInsets.all(10),
                      decoration: BoxDecoration(
                        color: p.popupBg,
                        borderRadius: BorderRadius.circular(12),
                        border: Border.all(color: p.borderDefault),
                        boxShadow: [
                          BoxShadow(
                            color: Colors.black.withValues(alpha: 0.35),
                            blurRadius: 24,
                            offset: const Offset(0, 10),
                          ),
                        ],
                      ),
                      child: Column(
                        mainAxisSize: MainAxisSize.min,
                        crossAxisAlignment: CrossAxisAlignment.start,
                        children: [
                          Padding(
                            padding: const EdgeInsets.fromLTRB(8, 4, 8, 8),
                            child: Row(
                              children: [
                                Icon(Icons.settings_rounded,
                                    size: 15, color: p.accent),
                                const SizedBox(width: 8),
                                Expanded(
                                  child: Text(
                                    l10n.tr('TOP_PREFS'),
                                    overflow: TextOverflow.ellipsis,
                                    style: TextStyle(
                                      color: p.accent,
                                      fontSize: 13,
                                      fontWeight: FontWeight.w700,
                                    ),
                                  ),
                                ),
                              ],
                            ),
                          ),
                          Divider(height: 1, color: p.borderSubtle),
                          const SizedBox(height: 6),
                          _MenuItemRow(
                            key: const Key('topbar_open_settings_btn'),
                            icon: Icons.tune_rounded,
                            label: l10n.tr('TOP_OPEN_SETTINGS'),
                            pal: p,
                            onTap: () {
                              Navigator.of(ctx).pop();
                              ctrl.switchTab(AppTab.settings);
                            },
                          ),
                          const SizedBox(height: 2),
                          _MenuItemRow(
                            key: const Key('topbar_bug_report_btn'),
                            icon: Icons.bug_report_rounded,
                            label: l10n.tr('TAB_BUG_REPORT'),
                            pal: p,
                            onTap: () {
                              Navigator.of(ctx).pop();
                              if (mounted) {
                                showBugReportDialog(context, ctrl);
                              }
                            },
                          ),
                          const SizedBox(height: 2),
                          _MenuItemRow(
                            key: const Key('topbar_about_btn'),
                            icon: Icons.info_outline_rounded,
                            label: l10n.tr('TAB_ABOUT'),
                            pal: p,
                            onTap: () {
                              Navigator.of(ctx).pop();
                              if (mounted) {
                                showAboutDialogModal(context, ctrl);
                              }
                            },
                          ),
                        ],
                      ),
                    );
                  },
                ),
              ),
            ),
          ],
        );
      },
    );
  }

  @override
  Widget build(BuildContext context) {
    final ctrl = widget.controller;
    final pal = ctrl.palette;
    final isBusy = ctrl.isEngineBusy;

    return Container(
      height: 36,
      decoration: BoxDecoration(
        color: pal.contentBg,
      ),
      child: Row(
        children: [
          // Seamless frameless drag region + whisper-quiet ExtData title
          Expanded(
            child: GestureDetector(
              behavior: HitTestBehavior.translucent,
              onPanStart: (_) => WindowService.startDrag(),
              onDoubleTap: () async {
                final maximized = await WindowService.toggleMaximize();
                if (!mounted) return;
                ctrl.isMaximized = maximized;
                setState(() {});
              },
              child: Padding(
                padding: const EdgeInsets.only(left: 24),
                child: Row(
                  children: [
                    Flexible(
                      child: Text(
                        ctrl.extData.appDisplayTitle,
                        overflow: TextOverflow.ellipsis,
                        style: TextStyle(
                          color: pal.textMuted.withValues(alpha: 0.72),
                          fontSize: 11.5,
                          fontWeight: FontWeight.w500,
                        ),
                      ),
                    ),
                    if (isBusy) ...[
                      const SizedBox(width: 10),
                      StatusDotBadge(
                        text: Localization.instance.tr('STATUS_RUNNING'),
                        bgColor: pal.warningSoft,
                        dotColor: pal.warning,
                        textColor: pal.warning,
                      ),
                    ],
                  ],
                ),
              ),
            ),
          ),

          // Utility icons
          _BarIconBtn(
            key: const Key('topbar_default_open_folder_btn'),
            icon: Icons.folder_open_rounded,
            tooltip:
                'Set Default Restore / Health Check Opening Folder\nCurrent: ${ctrl.archiveBrowseInitialDir}\n(Click to choose folder • Right-click to open in Explorer)',
            pal: pal,
            onSecondaryTap: () {
              final dir = ctrl.archiveBrowseInitialDir;
              ctrl.openPathOrUrl(dir, createDir: true);
              ctrl.showToast('Opened folder: $dir');
            },
            onTap: () {
              final chosen = ctrl.pickFolder(
                'Set Default Folder to Open for Restore & Health Check',
                initialDir: ctrl.archiveBrowseInitialDir,
              );
              if (chosen.isNotEmpty) {
                ctrl.setDefaultArchiveOpenDirectory(chosen);
              }
            },
          ),
          _BarIconBtn(
            key: _settingsBtnKey,
            icon: Icons.tune_rounded,
            tooltip: 'Settings & Preferences',
            pal: pal,
            onTap: _openSettingsMenu,
          ),
          Container(
            width: 1,
            height: 20,
            margin: const EdgeInsets.symmetric(horizontal: 6),
            color: pal.borderSubtle,
          ),

          // Window caption controls
          _BarIconBtn(
            icon: Icons.remove_rounded,
            tooltip: Localization.instance.tr('TOP_MINIMIZE'),
            pal: pal,
            width: 44,
            onTap: () => WindowService.minimize(),
          ),
          _BarIconBtn(
            icon: ctrl.isMaximized
                ? Icons.filter_none_rounded
                : Icons.crop_square_rounded,
            iconSize: ctrl.isMaximized ? 14 : 16,
            tooltip: ctrl.isMaximized
                ? Localization.instance.tr('TOP_RESTORE_DOWN')
                : Localization.instance.tr('TOP_MAXIMIZE'),
            pal: pal,
            width: 44,
            onTap: () async {
              ctrl.isMaximized = await WindowService.toggleMaximize();
              setState(() {});
            },
          ),
          MouseRegion(
            onEnter: (_) => setState(() => _closeHover = true),
            onExit: (_) => setState(() => _closeHover = false),
            child: Tooltip(
              message: Localization.instance.tr('TOP_CLOSE'),
              child: InkWell(
                onTap: () => WindowService.close(),
                child: AnimatedContainer(
                  duration: const Duration(milliseconds: 120),
                  width: 46,
                  height: 36,
                  color: _closeHover
                      ? const Color(0xFFDC262E)
                      : Colors.transparent,
                  alignment: Alignment.center,
                  child: Icon(
                    Icons.close_rounded,
                    size: 18,
                    color: _closeHover ? Colors.white : pal.textSecondary,
                  ),
                ),
              ),
            ),
          ),
        ],
      ),
    );
  }
}

class _BarIconBtn extends StatelessWidget {
  final IconData icon;
  final String tooltip;
  final AppPalette pal;
  final VoidCallback onTap;
  final VoidCallback? onSecondaryTap;
  final double width;
  final double iconSize;

  const _BarIconBtn({
    super.key,
    required this.icon,
    required this.tooltip,
    required this.pal,
    required this.onTap,
    this.onSecondaryTap,
    this.width = 40,
    this.iconSize = 18,
  });

  @override
  Widget build(BuildContext context) {
    Widget btn = InkWell(
      onTap: onTap,
      hoverColor: pal.isLight
          ? Colors.black.withValues(alpha: 0.06)
          : Colors.white.withValues(alpha: 0.08),
      child: SizedBox(
        width: width,
        height: 36,
        child: Icon(icon, size: iconSize, color: pal.textSecondary),
      ),
    );
    if (onSecondaryTap != null) {
      btn = GestureDetector(
        onSecondaryTap: onSecondaryTap,
        child: btn,
      );
    }
    return Tooltip(
      message: tooltip,
      child: btn,
    );
  }
}

class _MenuItemRow extends StatelessWidget {
  final IconData icon;
  final String label;
  final AppPalette pal;
  final VoidCallback onTap;

  const _MenuItemRow({
    super.key,
    required this.icon,
    required this.label,
    required this.pal,
    required this.onTap,
  });

  @override
  Widget build(BuildContext context) {
    return InkWell(
      borderRadius: BorderRadius.circular(8),
      hoverColor: pal.isLight
          ? Colors.black.withValues(alpha: 0.05)
          : Colors.white.withValues(alpha: 0.06),
      onTap: onTap,
      child: Padding(
        padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 9),
        child: Row(
          children: [
            Icon(icon, size: 16, color: pal.textSecondary),
            const SizedBox(width: 10),
            Expanded(
              child: Text(
                label,
                overflow: TextOverflow.ellipsis,
                style: TextStyle(
                  color: pal.textPrimary,
                  fontSize: 13,
                  fontWeight: FontWeight.w500,
                ),
              ),
            ),
          ],
        ),
      ),
    );
  }
}
