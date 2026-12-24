import 'package:flutter/material.dart';
import 'models/engine_models.dart';
import 'state/app_controller.dart';
import 'ui/modals/settings_modals.dart';
import 'ui/modals/task_progress_modal.dart';
import 'ui/sidebar.dart';
import 'ui/top_app_bar.dart';
import 'ui/views/backup_wizard_view.dart';
import 'ui/views/dashboard_view.dart';
import 'ui/views/health_check_view.dart';
import 'ui/views/history_view.dart';
import 'ui/views/other_tools_view.dart';
import 'ui/views/profiles_view.dart';
import 'ui/views/restore_studio_view.dart';
import 'ui/views/settings_view.dart';
import 'ui/widgets/toast_banner.dart';

void main(List<String> args) {
  WidgetsFlutterBinding.ensureInitialized();
  // Cap Flutter image cache (default is 100 MiB) to keep desktop RAM lean
  PaintingBinding.instance.imageCache.maximumSize = 32;
  PaintingBinding.instance.imageCache.maximumSizeBytes = 8 * 1024 * 1024;
  runApp(PreserveDataStudioApp(startupArgs: args));
}

class PreserveDataStudioApp extends StatefulWidget {
  final List<String> startupArgs;
  const PreserveDataStudioApp({super.key, required this.startupArgs});

  @override
  State<PreserveDataStudioApp> createState() => _PreserveDataStudioAppState();
}

class _PreserveDataStudioAppState extends State<PreserveDataStudioApp> {
  final AppController _controller = AppController();
  bool _initialized = false;
  String? _initError;

  @override
  void initState() {
    super.initState();
    _controller.initialize(widget.startupArgs).then((_) {
      if (mounted) {
        setState(() => _initialized = true);
      }
    }).catchError((Object err) {
      if (mounted) {
        setState(() => _initError = err.toString());
      }
    });
  }

  @override
  void dispose() {
    _controller.dispose();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return ListenableBuilder(
      listenable: _controller,
      builder: (context, _) {
        final pal = _controller.palette;
        return MaterialApp(
          title: 'Preserve Data Studio - Data Backup & Recovery',
          debugShowCheckedModeBanner: false,
          theme: pal.toMaterialTheme(),
          home: _MainShell(
            controller: _controller,
            initialized: _initialized,
            initError: _initError,
          ),
        );
      },
    );
  }
}

class _MainShell extends StatelessWidget {
  final AppController controller;
  final bool initialized;
  final String? initError;

  const _MainShell({
    required this.controller,
    required this.initialized,
    this.initError,
  });

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;

    if (controller.showUpdateDialogPending) {
      controller.consumeUpdateDialogTrigger();
      WidgetsBinding.instance.addPostFrameCallback((_) {
        if (context.mounted) {
          showUpdateDialog(context, controller);
        }
      });
    }

    return Scaffold(
      backgroundColor: pal.windowBg,
      body: Stack(
        children: [
          Row(
            children: [
              SidebarWidget(controller: controller),
              Expanded(
                child: Column(
                  children: [
                    TopAppBarWidget(controller: controller),
                    TaskProgressStrip(controller: controller),
                    Expanded(
                      child: ColoredBox(
                        color: pal.contentBg,
                        child: initialized
                            ? AnimatedSwitcher(
                                duration: const Duration(milliseconds: 200),
                                switchInCurve: Curves.easeOutCubic,
                                switchOutCurve: Curves.easeInCubic,
                                transitionBuilder: (child, anim) {
                                  final slide = Tween<Offset>(
                                    begin: const Offset(0, 0.015),
                                    end: Offset.zero,
                                  ).animate(anim);
                                  return FadeTransition(
                                    opacity: anim,
                                    child: SlideTransition(
                                      position: slide,
                                      child: child,
                                    ),
                                  );
                                },
                                child: KeyedSubtree(
                                  key: ValueKey(controller.activeTab),
                                  child: _buildActiveView(),
                                ),
                              )
                            : (initError != null
                                ? Center(
                                    child: Padding(
                                      padding: const EdgeInsets.all(32),
                                      child: Column(
                                        mainAxisSize: MainAxisSize.min,
                                        children: [
                                          Icon(Icons.error_outline_rounded,
                                              color: pal.danger, size: 42),
                                          const SizedBox(height: 12),
                                          Text(
                                            'Failed to initialize Preserve Data Studio engine',
                                            style: TextStyle(
                                              color: pal.textPrimary,
                                              fontSize: 16,
                                              fontWeight: FontWeight.w700,
                                            ),
                                          ),
                                          const SizedBox(height: 8),
                                          SelectableText(
                                            initError!,
                                            textAlign: TextAlign.center,
                                            style: TextStyle(
                                              color: pal.textSecondary,
                                              fontSize: 12.5,
                                              fontFamily: 'Consolas',
                                            ),
                                          ),
                                        ],
                                      ),
                                    ),
                                  )
                                : Center(
                                    child: CircularProgressIndicator(
                                        color: pal.accent),
                                  )),
                      ),
                    ),
                  ],
                ),
              ),
            ],
          ),

          // Live Task Execution Modal
          TaskProgressOverlay(controller: controller),

          // Floating Bottom-Right Toast Banner
          Positioned(
            right: 24,
            bottom: 22,
            child: ToastBanner(controller: controller),
          ),
        ],
      ),
    );
  }

  Widget _buildActiveView() {
    switch (controller.activeTab) {
      case AppTab.dashboard:
        return DashboardView(controller: controller);
      case AppTab.backupWizard:
        return BackupWizardView(controller: controller);
      case AppTab.restoreStudio:
        return RestoreStudioView(controller: controller);
      case AppTab.profiles:
        return ProfilesView(controller: controller);
      case AppTab.healthCheck:
        return HealthCheckView(controller: controller);
      case AppTab.history:
        return HistoryView(controller: controller);
      case AppTab.otherTools:
        return OtherToolsView(controller: controller);
      case AppTab.settings:
        return SettingsView(controller: controller);
    }
  }
}
