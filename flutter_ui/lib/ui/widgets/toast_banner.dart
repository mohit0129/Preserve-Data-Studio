import 'package:flutter/material.dart';
import '../../state/app_controller.dart';

class ToastBanner extends StatelessWidget {
  final AppController controller;
  const ToastBanner({super.key, required this.controller});

  @override
  Widget build(BuildContext context) {
    final pal = controller.palette;
    final accent = controller.toastIsError ? pal.danger : pal.success;

    return IgnorePointer(
      ignoring: !controller.toastVisible,
      child: AnimatedOpacity(
        opacity: controller.toastVisible ? 1.0 : 0.0,
        duration: const Duration(milliseconds: 220),
        child: Container(
          constraints: const BoxConstraints(maxWidth: 440, minWidth: 280),
          decoration: BoxDecoration(
            color: pal.popupBg,
            borderRadius: BorderRadius.circular(12),
            border: Border.all(color: accent.withValues(alpha: 0.70)),
            boxShadow: [
              BoxShadow(
                color: Colors.black.withValues(alpha: 0.35),
                blurRadius: 20,
                offset: const Offset(0, 8),
              ),
            ],
          ),
          padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 12),
          child: Row(
            mainAxisSize: MainAxisSize.min,
            children: [
              Container(
                width: 4,
                height: 26,
                decoration: BoxDecoration(
                  color: accent,
                  borderRadius: BorderRadius.circular(3),
                ),
              ),
              const SizedBox(width: 12),
              Icon(
                controller.toastIsError
                    ? Icons.warning_amber_rounded
                    : Icons.check_circle_rounded,
                size: 19,
                color: accent,
              ),
              const SizedBox(width: 10),
              Flexible(
                child: Text(
                  controller.toastMessage,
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
      ),
    );
  }
}
