import 'package:flutter/material.dart';

class AppPalette {
  final int themeId;
  final bool isLight;

  final Color windowBg;
  final Color topBarBg;
  final Color sidebarBg;
  final Color contentBg;
  final Color cardBg;
  final Color cardElevated;
  final Color cardHighlight;
  final Color inputBg;
  final Color popupBg;
  final Color borderSubtle;
  final Color borderDefault;

  final Color textPrimary;
  final Color textSecondary;
  final Color textMuted;

  final Color accent;
  final Color accentBtn;
  final Color accentBtnHover;
  final Color accentSoft;

  final Color brandTeal;
  final Color brandTealSoft;

  final Color success;
  final Color successBtn;
  final Color successSoft;

  final Color warning;
  final Color warningSoft;

  final Color danger;
  final Color dangerBtn;
  final Color dangerSoft;

  final Color navActiveBg;
  final Color navActiveText;
  final Color navBarAccent;

  const AppPalette({
    required this.themeId,
    required this.isLight,
    required this.windowBg,
    required this.topBarBg,
    required this.sidebarBg,
    required this.contentBg,
    required this.cardBg,
    required this.cardElevated,
    required this.cardHighlight,
    required this.inputBg,
    required this.popupBg,
    required this.borderSubtle,
    required this.borderDefault,
    required this.textPrimary,
    required this.textSecondary,
    required this.textMuted,
    required this.accent,
    required this.accentBtn,
    required this.accentBtnHover,
    required this.accentSoft,
    required this.brandTeal,
    required this.brandTealSoft,
    required this.success,
    required this.successBtn,
    required this.successSoft,
    required this.warning,
    required this.warningSoft,
    required this.danger,
    required this.dangerBtn,
    required this.dangerSoft,
    required this.navActiveBg,
    required this.navActiveText,
    required this.navBarAccent,
  });

  static AppPalette forTheme(int id) {
    if (id == 1) return light;
    if (id == 2) return cyber;
    return dark;
  }

  static const AppPalette dark = AppPalette(
    themeId: 0,
    isLight: false,
    windowBg: Color(0xFF060910),
    topBarBg: Color(0xFF090F19),
    sidebarBg: Color(0xFF070C14),
    contentBg: Color(0xFF090F19),
    cardBg: Color(0xFF0D1422),
    cardElevated: Color(0xFF131C2D),
    cardHighlight: Color(0xFF0E1929),
    inputBg: Color(0xFF0A101B),
    popupBg: Color(0xFF0F1726),
    borderSubtle: Color(0xFF192436),
    borderDefault: Color(0xFF23314A),
    textPrimary: Color(0xFFF3F7FC),
    textSecondary: Color(0xFF8FA1BA),
    textMuted: Color(0xFF607089),
    accent: Color(0xFF2AB6FF),
    accentBtn: Color(0xFF24B0FF),
    accentBtnHover: Color(0xFF45C0FF),
    accentSoft: Color(0x2424B0FF),
    brandTeal: Color(0xFF14B8A6),
    brandTealSoft: Color(0x2414B8A6),
    success: Color(0xFF34D399),
    successBtn: Color(0xFF0F7D4A),
    successSoft: Color(0x2E10B981),
    warning: Color(0xFFF5A524),
    warningSoft: Color(0x2EF5A524),
    danger: Color(0xFFF87171),
    dangerBtn: Color(0xFFB02A32),
    dangerSoft: Color(0x2EF87171),
    navActiveBg: Color(0xFF111D30),
    navActiveText: Color(0xFFFFFFFF),
    navBarAccent: Color(0xFF2AB6FF),
  );

  static const AppPalette light = AppPalette(
    themeId: 1,
    isLight: true,
    windowBg: Color(0xFFEEF2F8),
    topBarBg: Color(0xFFFFFFFF),
    sidebarBg: Color(0xFFF7F9FD),
    contentBg: Color(0xFFF2F5FA),
    cardBg: Color(0xFFFFFFFF),
    cardElevated: Color(0xFFEFF4FB),
    cardHighlight: Color(0xFFEDF6FF),
    inputBg: Color(0xFFF1F5FA),
    popupBg: Color(0xFFFFFFFF),
    borderSubtle: Color(0xFFDCE3EE),
    borderDefault: Color(0xFFC4D0E1),
    textPrimary: Color(0xFF0F172A),
    textSecondary: Color(0xFF475569),
    textMuted: Color(0xFF6B788D),
    accent: Color(0xFF2563EB),
    accentBtn: Color(0xFF2563EB),
    accentBtnHover: Color(0xFF1D4FD8),
    accentSoft: Color(0x222563EB),
    brandTeal: Color(0xFF0D9488),
    brandTealSoft: Color(0x220D9488),
    success: Color(0xFF059669),
    successBtn: Color(0xFF059669),
    successSoft: Color(0xFFD7F7E7),
    warning: Color(0xFFD97706),
    warningSoft: Color(0xFFFEF0CE),
    danger: Color(0xFFDC2626),
    dangerBtn: Color(0xFFDC2626),
    dangerSoft: Color(0xFFFEE2E2),
    navActiveBg: Color(0xFFDFEBFB),
    navActiveText: Color(0xFF1D4FD8),
    navBarAccent: Color(0xFF2563EB),
  );

  static const AppPalette cyber = AppPalette(
    themeId: 2,
    isLight: false,
    windowBg: Color(0xFF040711),
    topBarBg: Color(0xFF060A17),
    sidebarBg: Color(0xFF050916),
    contentBg: Color(0xFF070D1D),
    cardBg: Color(0xFF0A1328),
    cardElevated: Color(0xFF0F1B36),
    cardHighlight: Color(0xFF091933),
    inputBg: Color(0xFF0C1730),
    popupBg: Color(0xFF091021),
    borderSubtle: Color(0xFF113F73),
    borderDefault: Color(0xFF185CA3),
    textPrimary: Color(0xFFECFEFF),
    textSecondary: Color(0xFF82C7F1),
    textMuted: Color(0xFF548DB5),
    accent: Color(0xFF00D4FF),
    accentBtn: Color(0xFF0091E0),
    accentBtnHover: Color(0xFF00B0FA),
    accentSoft: Color(0x2D00BFFF),
    brandTeal: Color(0xFF00F5C4),
    brandTealSoft: Color(0x2900F5C4),
    success: Color(0xFF00F2AA),
    successBtn: Color(0xFF008C69),
    successSoft: Color(0xA6005940),
    warning: Color(0xFFFBBF24),
    warningSoft: Color(0x99663D0B),
    danger: Color(0xFFFB7185),
    dangerBtn: Color(0xFFBE2545),
    dangerSoft: Color(0xB36B1528),
    navActiveBg: Color(0xA600548C),
    navActiveText: Color(0xFF00EBFF),
    navBarAccent: Color(0xFF00EBFF),
  );

  ThemeData toMaterialTheme() {
    final brightness = isLight ? Brightness.light : Brightness.dark;
    return ThemeData(
      useMaterial3: true,
      brightness: brightness,
      fontFamily: 'Segoe UI',
      scaffoldBackgroundColor: windowBg,
      canvasColor: popupBg,
      cardColor: cardBg,
      dividerColor: borderSubtle,
      colorScheme: ColorScheme(
        brightness: brightness,
        primary: accentBtn,
        onPrimary: Colors.white,
        secondary: brandTeal,
        onSecondary: Colors.white,
        error: danger,
        onError: Colors.white,
        surface: cardBg,
        onSurface: textPrimary,
      ),
      textTheme: TextTheme(
        bodyMedium: TextStyle(color: textPrimary, fontSize: 13.5),
        bodySmall: TextStyle(color: textSecondary, fontSize: 12.5),
      ),
      inputDecorationTheme: InputDecorationTheme(
        filled: true,
        fillColor: inputBg,
        isDense: true,
        contentPadding:
            const EdgeInsets.symmetric(horizontal: 12, vertical: 10),
        hintStyle: TextStyle(color: textMuted, fontSize: 13),
        border: OutlineInputBorder(
          borderRadius: BorderRadius.circular(8),
          borderSide: BorderSide(color: borderSubtle),
        ),
        enabledBorder: OutlineInputBorder(
          borderRadius: BorderRadius.circular(8),
          borderSide: BorderSide(color: borderSubtle),
        ),
        focusedBorder: OutlineInputBorder(
          borderRadius: BorderRadius.circular(8),
          borderSide: BorderSide(color: accent, width: 1.5),
        ),
      ),
      checkboxTheme: CheckboxThemeData(
        shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(4)),
        fillColor: WidgetStateProperty.resolveWith((states) {
          if (states.contains(WidgetState.selected)) return accentBtn;
          return Colors.transparent;
        }),
        side: BorderSide(color: borderDefault, width: 1.5),
      ),
      radioTheme: RadioThemeData(
        fillColor: WidgetStateProperty.resolveWith((states) {
          if (states.contains(WidgetState.selected)) return accent;
          return textMuted;
        }),
      ),
      scrollbarTheme: ScrollbarThemeData(
        thumbVisibility: WidgetStateProperty.all(false),
        thickness: WidgetStateProperty.all(7),
        radius: const Radius.circular(6),
        thumbColor: WidgetStateProperty.all(textMuted.withValues(alpha: 0.45)),
      ),
    );
  }
}

class PageHeader extends StatelessWidget {
  final String title;
  final String subtitle;
  final Color accentColor;
  final AppPalette pal;
  final Widget? trailing;

  const PageHeader({
    super.key,
    required this.title,
    required this.subtitle,
    required this.accentColor,
    required this.pal,
    this.trailing,
  });

  @override
  Widget build(BuildContext context) {
    return Column(
      crossAxisAlignment: CrossAxisAlignment.start,
      children: [
        Row(
          crossAxisAlignment: CrossAxisAlignment.center,
          children: [
            Container(
              width: 4,
              height: 26,
              decoration: BoxDecoration(
                color: accentColor,
                borderRadius: BorderRadius.circular(2),
              ),
            ),
            const SizedBox(width: 12),
            Expanded(
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.start,
                children: [
                  Text(
                    title,
                    style: TextStyle(
                      color: pal.textPrimary,
                      fontSize: 20,
                      fontWeight: FontWeight.w700,
                      letterSpacing: -0.2,
                    ),
                  ),
                  const SizedBox(height: 2),
                  Text(
                    subtitle,
                    style: TextStyle(
                      color: pal.textSecondary,
                      fontSize: 13,
                    ),
                  ),
                ],
              ),
            ),
            ?trailing,
          ],
        ),
        const SizedBox(height: 12),
        Divider(height: 1, thickness: 1, color: pal.borderSubtle),
        const SizedBox(height: 16),
      ],
    );
  }
}

class CardTitleRow extends StatelessWidget {
  final IconData icon;
  final String title;
  final Color accentColor;
  final AppPalette pal;
  final Widget? trailing;

  const CardTitleRow({
    super.key,
    required this.icon,
    required this.title,
    required this.accentColor,
    required this.pal,
    this.trailing,
  });

  @override
  Widget build(BuildContext context) {
    return Row(
      children: [
        Container(
          width: 30,
          height: 30,
          decoration: BoxDecoration(
            color: accentColor.withValues(alpha: 0.15),
            borderRadius: BorderRadius.circular(8),
            border: Border.all(color: accentColor.withValues(alpha: 0.30)),
          ),
          child: Icon(icon, size: 17, color: accentColor),
        ),
        const SizedBox(width: 10),
        Expanded(
          child: Text(
            title,
            style: TextStyle(
              color: pal.textPrimary,
              fontSize: 15,
              fontWeight: FontWeight.w600,
            ),
            overflow: TextOverflow.ellipsis,
          ),
        ),
        ?trailing,
      ],
    );
  }
}

class StatusDotBadge extends StatelessWidget {
  final String text;
  final Color bgColor;
  final Color dotColor;
  final Color textColor;

  const StatusDotBadge({
    super.key,
    required this.text,
    required this.bgColor,
    required this.dotColor,
    required this.textColor,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 11, vertical: 4),
      decoration: BoxDecoration(
        color: bgColor,
        borderRadius: BorderRadius.circular(20),
        border: Border.all(color: dotColor.withValues(alpha: 0.35)),
      ),
      child: Row(
        mainAxisSize: MainAxisSize.min,
        children: [
          Container(
            width: 7,
            height: 7,
            decoration: BoxDecoration(
              color: dotColor,
              shape: BoxShape.circle,
              boxShadow: [
                BoxShadow(
                  color: dotColor.withValues(alpha: 0.55),
                  blurRadius: 5,
                  spreadRadius: 1,
                ),
              ],
            ),
          ),
          const SizedBox(width: 7),
          Text(
            text,
            style: TextStyle(
              color: textColor,
              fontSize: 11.5,
              fontWeight: FontWeight.w700,
              letterSpacing: 0.4,
            ),
          ),
        ],
      ),
    );
  }
}

class PillBadge extends StatelessWidget {
  final String text;
  final Color bgColor;
  final Color textColor;

  const PillBadge({
    super.key,
    required this.text,
    required this.bgColor,
    required this.textColor,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      padding: const EdgeInsets.symmetric(horizontal: 10, vertical: 3.5),
      decoration: BoxDecoration(
        color: bgColor,
        borderRadius: BorderRadius.circular(20),
      ),
      child: Text(
        text,
        style: TextStyle(
          color: textColor,
          fontSize: 11,
          fontWeight: FontWeight.w700,
          letterSpacing: 0.3,
        ),
      ),
    );
  }
}

class EmptyStateCard extends StatelessWidget {
  final IconData icon;
  final String title;
  final String subtitle;
  final AppPalette pal;

  const EmptyStateCard({
    super.key,
    required this.icon,
    required this.title,
    required this.subtitle,
    required this.pal,
  });

  @override
  Widget build(BuildContext context) {
    return Container(
      width: double.infinity,
      padding: const EdgeInsets.symmetric(horizontal: 28, vertical: 44),
      decoration: BoxDecoration(
        color: pal.cardBg,
        borderRadius: BorderRadius.circular(12),
        border: Border.all(color: pal.borderSubtle),
      ),
      child: Column(
        mainAxisSize: MainAxisSize.min,
        children: [
          Container(
            width: 52,
            height: 52,
            decoration: BoxDecoration(
              color: pal.accentSoft,
              borderRadius: BorderRadius.circular(14),
              border: Border.all(color: pal.accent.withValues(alpha: 0.30)),
            ),
            child: Icon(icon, size: 26, color: pal.accent),
          ),
          const SizedBox(height: 14),
          Text(
            title,
            style: TextStyle(
              color: pal.textPrimary,
              fontSize: 15.5,
              fontWeight: FontWeight.w600,
            ),
          ),
          const SizedBox(height: 6),
          Text(
            subtitle,
            textAlign: TextAlign.center,
            style: TextStyle(color: pal.textSecondary, fontSize: 13),
          ),
        ],
      ),
    );
  }
}

ButtonStyle primaryBtnStyle(AppPalette pal) => ElevatedButton.styleFrom(
      backgroundColor: pal.accentBtn,
      foregroundColor: Colors.white,
      elevation: 0,
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 10),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(8)),
      textStyle: const TextStyle(fontSize: 13, fontWeight: FontWeight.w600),
    );

ButtonStyle successBtnStyle(AppPalette pal) => ElevatedButton.styleFrom(
      backgroundColor: pal.successBtn,
      foregroundColor: Colors.white,
      elevation: 0,
      padding: const EdgeInsets.symmetric(horizontal: 16, vertical: 10),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(8)),
      textStyle: const TextStyle(fontSize: 13, fontWeight: FontWeight.w600),
    );

ButtonStyle dangerBtnStyle(AppPalette pal) => ElevatedButton.styleFrom(
      backgroundColor: pal.dangerBtn,
      foregroundColor: Colors.white,
      elevation: 0,
      padding: const EdgeInsets.symmetric(horizontal: 12, vertical: 8),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(8)),
      textStyle: const TextStyle(fontSize: 12.5, fontWeight: FontWeight.w600),
    );

ButtonStyle secondaryBtnStyle(AppPalette pal) => OutlinedButton.styleFrom(
      backgroundColor: pal.cardElevated,
      foregroundColor: pal.textPrimary,
      side: BorderSide(color: pal.borderSubtle),
      elevation: 0,
      padding: const EdgeInsets.symmetric(horizontal: 14, vertical: 10),
      shape: RoundedRectangleBorder(borderRadius: BorderRadius.circular(8)),
      textStyle: const TextStyle(fontSize: 13, fontWeight: FontWeight.w500),
    );

Future<bool> showConfirmYesNoDialog(
  BuildContext context, {
  required AppPalette pal,
  required String title,
  required String message,
  String yesLabel = 'Yes',
  String noLabel = 'No',
  bool destructive = true,
}) async {
  final res = await showDialog<bool>(
    context: context,
    barrierDismissible: false,
    builder: (ctx) => AlertDialog(
      backgroundColor: pal.popupBg,
      shape: RoundedRectangleBorder(
        borderRadius: BorderRadius.circular(14),
        side: BorderSide(color: pal.borderDefault),
      ),
      title: Row(
        children: [
          Icon(
            destructive
                ? Icons.warning_amber_rounded
                : Icons.help_outline_rounded,
            size: 21,
            color: destructive ? pal.danger : pal.accent,
          ),
          const SizedBox(width: 10),
          Expanded(
            child: Text(
              title,
              style: TextStyle(
                color: pal.textPrimary,
                fontSize: 16,
                fontWeight: FontWeight.w700,
              ),
            ),
          ),
        ],
      ),
      content: Text(
        message,
        style: TextStyle(color: pal.textSecondary, fontSize: 13, height: 1.45),
      ),
      actions: [
        OutlinedButton(
          style: secondaryBtnStyle(pal),
          onPressed: () => Navigator.of(ctx).pop(false),
          child: Text(noLabel),
        ),
        ElevatedButton(
          style: destructive ? dangerBtnStyle(pal) : primaryBtnStyle(pal),
          onPressed: () => Navigator.of(ctx).pop(true),
          child: Text(yesLabel),
        ),
      ],
    ),
  );
  return res == true;
}
