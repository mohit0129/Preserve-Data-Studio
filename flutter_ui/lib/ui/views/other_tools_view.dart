import 'package:flutter/material.dart';
import '../../l10n/localization.dart';
import '../../state/app_controller.dart';
import '../../theme/app_theme.dart';
import '../modals/tool_modals_archive.dart';
import '../modals/tool_modals_system.dart';

enum CommonToolId {
  emergencyDisk,
  addBootMenu,
  importExportTasks,
  mountUnmountImage,
  mergeImage,
  deleteImage,
  checkImage,
  storagePathManagement,
  wipeDrive,
  rebuildMbr,
  repairVss,
  repairWmi,
  pxeServer,
  viewLogs,
}

class _ToolGridEntry {
  final CommonToolId id;
  final String title;
  final String description;
  final IconData icon;
  final Color Function(AppPalette pal) color;

  const _ToolGridEntry({
    required this.id,
    required this.title,
    required this.description,
    required this.icon,
    required this.color,
  });
}

class OtherToolsView extends StatefulWidget {
  final AppController controller;
  const OtherToolsView({super.key, required this.controller});

  @override
  State<OtherToolsView> createState() => _OtherToolsViewState();
}

class _OtherToolsViewState extends State<OtherToolsView> {
  static final List<_ToolGridEntry> _tools = [
    _ToolGridEntry(
      id: CommonToolId.emergencyDisk,
      title: 'Emergency Disk',
      description: 'Create bootable ISO-9660 or portable USB rescue media',
      icon: Icons.medical_services_rounded,
      color: (p) => p.accent,
    ),
    _ToolGridEntry(
      id: CommonToolId.addBootMenu,
      title: 'Add Boot Menu',
      description: 'Manage Windows Boot Configuration recovery entry',
      icon: Icons.format_list_bulleted_rounded,
      color: (p) => p.accent,
    ),
    _ToolGridEntry(
      id: CommonToolId.importExportTasks,
      title: 'Import/Export Tasks',
      description: 'Export and import scheduled backup profiles (.pdtasks.json)',
      icon: Icons.swap_vert_rounded,
      color: (p) => p.brandTeal,
    ),
    _ToolGridEntry(
      id: CommonToolId.mountUnmountImage,
      title: 'Mount/Unmount Image',
      description: 'Mount any .pdi backup as a browsable Windows drive letter',
      icon: Icons.storage_rounded,
      color: (p) => p.accent,
    ),
    _ToolGridEntry(
      id: CommonToolId.mergeImage,
      title: 'Merge Image',
      description: 'Consolidate Full + Incremental .pdi archives into one image',
      icon: Icons.merge_type_rounded,
      color: (p) => p.brandTeal,
    ),
    _ToolGridEntry(
      id: CommonToolId.deleteImage,
      title: 'Delete Image',
      description: 'Inspect vault archives, Recycle Bin or securely shred files',
      icon: Icons.delete_sweep_rounded,
      color: (p) => p.danger,
    ),
    _ToolGridEntry(
      id: CommonToolId.checkImage,
      title: 'Check Image',
      description: 'Run deep SHA-256 and PDSEAL01 / PDCRYPT02 integrity verification',
      icon: Icons.fact_check_rounded,
      color: (p) => p.success,
    ),
    _ToolGridEntry(
      id: CommonToolId.storagePathManagement,
      title: 'Storage Path Management',
      description: 'Migrate vault locations, repoint profiles & clean temp cache',
      icon: Icons.dns_rounded,
      color: (p) => p.accent,
    ),
    _ToolGridEntry(
      id: CommonToolId.wipeDrive,
      title: 'Wipe Drive',
      description: 'Sanitize free space, shred folders or format removable drives',
      icon: Icons.cleaning_services_rounded,
      color: (p) => p.warning,
    ),
    _ToolGridEntry(
      id: CommonToolId.rebuildMbr,
      title: 'Rebuild MBR',
      description: 'Inspect disk GPT/MBR Sector 0, back up MBR & repair boot sector',
      icon: Icons.settings_backup_restore_rounded,
      color: (p) => p.accent,
    ),
    _ToolGridEntry(
      id: CommonToolId.repairVss,
      title: 'Repair VSS',
      description: 'Diagnose Volume Shadow Copy writers & re-register COM DLLs',
      icon: Icons.monitor_heart_rounded,
      color: (p) => p.brandTeal,
    ),
    _ToolGridEntry(
      id: CommonToolId.repairWmi,
      title: 'Repair WMI',
      description: 'Verify, salvage or reset Windows Management Instrumentation',
      icon: Icons.desktop_windows_rounded,
      color: (p) => p.brandTeal,
    ),
    _ToolGridEntry(
      id: CommonToolId.pxeServer,
      title: 'PXE Server',
      description: 'Run live TFTP + ProxyDHCP server to boot rescue images over LAN',
      icon: Icons.lan_rounded,
      color: (p) => p.accent,
    ),
    _ToolGridEntry(
      id: CommonToolId.viewLogs,
      title: 'View Logs',
      description: 'Inspect system tool output, audit trail & export combined logs',
      icon: Icons.event_note_rounded,
      color: (p) => p.accent,
    ),
  ];

  bool _pxeRunning = false;

  @override
  void initState() {
    super.initState();
    _syncStatus();
  }

  Future<void> _syncStatus() async {
    final res = await widget.controller.pxeCommand({'op': 'status'});
    if (mounted) {
      setState(() => _pxeRunning = res.status.running);
    }
  }

  Future<void> _openTool(CommonToolId id) async {
    await showDialog<void>(
      context: context,
      barrierDismissible: false,
      builder: (_) {
        final c = widget.controller;
        switch (id) {
          case CommonToolId.emergencyDisk:
            return EmergencyDiskDialog(controller: c);
          case CommonToolId.addBootMenu:
            return AddBootMenuDialog(controller: c);
          case CommonToolId.importExportTasks:
            return ImportExportTasksDialog(controller: c);
          case CommonToolId.mountUnmountImage:
            return MountImageDialog(controller: c);
          case CommonToolId.mergeImage:
            return MergeImageDialog(controller: c);
          case CommonToolId.deleteImage:
            return DeleteImageDialog(controller: c);
          case CommonToolId.checkImage:
            return CheckImageDialog(controller: c);
          case CommonToolId.storagePathManagement:
            return StoragePathManagementDialog(controller: c);
          case CommonToolId.wipeDrive:
            return WipeDriveDialog(controller: c);
          case CommonToolId.rebuildMbr:
            return RebuildMbrDialog(controller: c);
          case CommonToolId.repairVss:
            return RepairVssDialog(controller: c);
          case CommonToolId.repairWmi:
            return RepairWmiDialog(controller: c);
          case CommonToolId.pxeServer:
            return PxeServerDialog(controller: c);
          case CommonToolId.viewLogs:
            return ViewLogsDialog(controller: c);
        }
      },
    );
    if (mounted) {
      await _syncStatus();
    }
  }

  @override
  Widget build(BuildContext context) {
    final ctrl = widget.controller;
    final pal = ctrl.palette;
    final l10n = Localization.instance;

    return SingleChildScrollView(
      padding: const EdgeInsets.fromLTRB(28, 22, 28, 28),
      child: Column(
        crossAxisAlignment: CrossAxisAlignment.start,
        children: [
          PageHeader(
            title: l10n.tr('TOOLS_TITLE'),
            subtitle: l10n.tr('TOOLS_SUBTITLE'),
            accentColor: pal.accent,
            pal: pal,
            trailing: PillBadge(
              text: ctrl.isProcessElevated
                  ? l10n.tr('TOOLS_ADMIN')
                  : l10n.tr('TOOLS_USER'),
              bgColor: ctrl.isProcessElevated ? pal.successSoft : pal.accentSoft,
              textColor: ctrl.isProcessElevated ? pal.success : pal.accent,
            ),
          ),
          const SizedBox(height: 6),
          LayoutBuilder(
            builder: (context, constraints) {
              final w = constraints.maxWidth;
              final cols = w >= 980
                  ? 5
                  : (w >= 720 ? 4 : (w >= 480 ? 3 : 2));
              return GridView.builder(
                shrinkWrap: true,
                physics: const NeverScrollableScrollPhysics(),
                itemCount: _tools.length,
                gridDelegate: SliverGridDelegateWithFixedCrossAxisCount(
                  crossAxisCount: cols,
                  mainAxisSpacing: 16,
                  crossAxisSpacing: 16,
                  childAspectRatio: 1.18,
                ),
                itemBuilder: (context, idx) {
                  final tool = _tools[idx];
                  final iconColor = tool.color(pal);
                  final isPxeActive =
                      tool.id == CommonToolId.pxeServer && _pxeRunning;

                  return _CommonToolTile(
                    key: Key('other_tool_${tool.id.name}'),
                    title: l10n.tr('TOOL_${tool.id.name}_T'),
                    description: l10n.tr('TOOL_${tool.id.name}_D'),
                    icon: tool.icon,
                    iconColor: iconColor,
                    badgeText: isPxeActive ? 'LIVE' : null,
                    pal: pal,
                    onTap: () => _openTool(tool.id),
                  );
                },
              );
            },
          ),
        ],
      ),
    );
  }
}

class _CommonToolTile extends StatefulWidget {
  final String title;
  final String description;
  final IconData icon;
  final Color iconColor;
  final String? badgeText;
  final AppPalette pal;
  final VoidCallback onTap;

  const _CommonToolTile({
    super.key,
    required this.title,
    required this.description,
    required this.icon,
    required this.iconColor,
    this.badgeText,
    required this.pal,
    required this.onTap,
  });

  @override
  State<_CommonToolTile> createState() => _CommonToolTileState();
}

class _CommonToolTileState extends State<_CommonToolTile> {
  bool _hovered = false;

  @override
  Widget build(BuildContext context) {
    final pal = widget.pal;
    return Tooltip(
      message: widget.description,
      waitDuration: const Duration(milliseconds: 350),
      child: MouseRegion(
        onEnter: (_) => setState(() => _hovered = true),
        onExit: (_) => setState(() => _hovered = false),
        child: AnimatedScale(
          scale: _hovered ? 1.02 : 1.0,
          duration: const Duration(milliseconds: 160),
          curve: Curves.easeOutCubic,
          child: Material(
            color: Colors.transparent,
            child: InkWell(
              borderRadius: BorderRadius.circular(12),
              onTap: widget.onTap,
              child: AnimatedContainer(
                duration: const Duration(milliseconds: 160),
                curve: Curves.easeOutCubic,
                padding:
                    const EdgeInsets.symmetric(horizontal: 14, vertical: 16),
                decoration: BoxDecoration(
                  color: _hovered ? pal.cardElevated : pal.cardBg,
                  borderRadius: BorderRadius.circular(12),
                  border: Border.all(
                    color: _hovered
                        ? widget.iconColor.withValues(alpha: 0.65)
                        : pal.borderSubtle,
                    width: _hovered ? 1.4 : 1,
                  ),
                  boxShadow: _hovered
                      ? [
                          BoxShadow(
                            color: widget.iconColor.withValues(alpha: 0.14),
                            blurRadius: 14,
                            offset: const Offset(0, 6),
                          ),
                        ]
                      : const [],
                ),
              child: Stack(
                children: [
                  if (widget.badgeText != null)
                    Positioned(
                      right: 0,
                      top: 0,
                      child: PillBadge(
                        text: widget.badgeText!,
                        bgColor: pal.successSoft,
                        textColor: pal.success,
                      ),
                    ),
                  Center(
                    child: Column(
                      mainAxisSize: MainAxisSize.min,
                      children: [
                        Container(
                          width: 56,
                          height: 56,
                          decoration: BoxDecoration(
                            color: widget.iconColor.withValues(alpha: 0.12),
                            borderRadius: BorderRadius.circular(14),
                          ),
                          child: Icon(
                            widget.icon,
                            size: 34,
                            color: widget.iconColor,
                          ),
                        ),
                        const SizedBox(height: 12),
                        Text(
                          widget.title,
                          textAlign: TextAlign.center,
                          maxLines: 2,
                          overflow: TextOverflow.ellipsis,
                          style: TextStyle(
                            color: pal.textPrimary,
                            fontSize: 13.5,
                            fontWeight: FontWeight.w600,
                          ),
                        ),
                      ],
                    ),
                  ),
                ],
              ),
            ),
          ),
        ),
      ),
      ),
    );
  }
}
