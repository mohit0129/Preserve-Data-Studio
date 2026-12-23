class SupportedLanguage {
  final String code;
  final String displayName;
  const SupportedLanguage(this.code, this.displayName);
}

class Localization {
  static const List<SupportedLanguage> supportedLanguages = [
    SupportedLanguage('en', 'English'),
    SupportedLanguage('es', 'Español'),
    SupportedLanguage('fr', 'Français'),
    SupportedLanguage('de', 'Deutsch'),
    SupportedLanguage('ja', '日本語'),
    SupportedLanguage('zh', '简体中文'),
    SupportedLanguage('hi', 'हिन्दी'),
  ];

  static final Localization instance = Localization._();
  Localization._();

  String _currentLang = 'en';
  String get currentLang => _currentLang;

  void setLanguage(String code) {
    if (_dictionaries.containsKey(code)) {
      _currentLang = code;
    } else {
      _currentLang = 'en';
    }
  }

  String tr(String key) {
    final dict = _dictionaries[_currentLang];
    if (dict != null && dict.containsKey(key)) {
      return dict[key]!;
    }
    final en = _dictionaries['en']!;
    return en[key] ?? key;
  }

  static const Map<String, Map<String, String>> _dictionaries = {
    'en': {
      'APP_NAME': 'Preserve Data Studio',
      'APP_SUBTITLE': 'Enterprise Backup & Disaster Recovery',
      'TAB_DASHBOARD': 'Dashboard',
      'TAB_BACKUP': 'Backup Wizard',
      'TAB_RESTORE': 'Restore Studio',
      'TAB_PROFILES': 'Profiles & Automation',
      'TAB_HEALTH': 'Health Check',
      'TAB_HISTORY': 'Activity Log',
      'TAB_OTHER_TOOLS': 'Other Tools',
      'TAB_SETTINGS': 'Settings & Support',
      'DASH_TITLE': 'Preserve Data Telemetry & System Overview',
      'DASH_SUBTITLE':
          'Enterprise-grade continuous data protection, deduplication telemetry, and health monitoring.',
      'DASH_QUICK_BACKUP': 'Create New Backup',
      'DASH_QUICK_RESTORE': 'Restore From Image',
      'DASH_TOTAL_PROTECTED': 'Total Data Protected',
      'DASH_TOTAL_BACKUPS': 'Backups Completed',
      'DASH_LAST_BACKUP': 'Last Backup Run',
      'DASH_INTEGRITY_STATUS': 'Vault Integrity',
      'WIZ_TITLE': 'Preserve Data Backup Wizard',
      'WIZ_SUBTITLE':
          'Create ultra-compressed, deduplicated, and encrypted Preserve Data Image (.pdi) backup packages.',
      'WIZ_BROWSE': 'Browse...',
      'WIZ_START_BACKUP': 'START BACKUP NOW',
      'WIZ_SAVE_PROFILE': 'Save as Automated Profile',
      'REST_START_RESTORE': 'RESTORE SELECTED',
      'SETTINGS_TITLE': 'Preserve Data Studio Settings & Enterprise Support',
      'SETTINGS_SUBTITLE':
          'Configure persistent storage defaults, theme aesthetics, language localization, engine performance, and access support.',
      'SETTINGS_GENERAL': 'Storage & Default Vault Settings',
      'SETTINGS_DEFAULT_DEST': 'Default Backup & Archive Storage Directory:',
      'SETTINGS_OPEN_FOLDER': 'Open in Windows Explorer',
      'SETTINGS_APPEARANCE': 'Appearance & Theme Studio',
      'SETTINGS_THEME_DARK': 'Obsidian Dark (Enterprise)',
      'SETTINGS_THEME_LIGHT': 'Clean Slate Light (Modern)',
      'SETTINGS_THEME_CYBER': 'Midnight Cyber (High-Tech)',
      'SETTINGS_LANGUAGE': 'Language & Multi-Language Localization',
      'SETTINGS_PERFORMANCE': 'Engine & Multi-Threading Performance',
      'SETTINGS_SHELL_INTEGRATION': 'Windows Shell Integration (.pdi Association)',
      'SETTINGS_SHELL_STATUS':
          'File Association Status: Registered with Windows Explorer',
      'SETTINGS_SHELL_BTN': 'Re-Register .pdi Association with Windows Shell',
      'SETTINGS_CONTACT': 'Contact Us & Enterprise Support Hub',
    },
    'es': {
      'APP_NAME': 'Preserve Data Studio',
      'TAB_DASHBOARD': 'Panel',
      'TAB_BACKUP': 'Asistente de Copia',
      'TAB_RESTORE': 'Estudio de Restauración',
      'TAB_PROFILES': 'Perfiles y Automatización',
      'TAB_HEALTH': 'Verificación de Salud',
      'TAB_HISTORY': 'Registro de Actividad',
      'TAB_OTHER_TOOLS': 'Otras Herramientas',
      'TAB_SETTINGS': 'Ajustes y Soporte',
      'DASH_TITLE': 'Telemetría y Estado de Preserve Data',
      'DASH_SUBTITLE':
          'Protección continua de datos de nivel empresarial, deduplicación y monitoreo.',
      'DASH_TOTAL_PROTECTED': 'Total de Datos Protegidos',
      'DASH_TOTAL_BACKUPS': 'Copias Completadas',
      'DASH_LAST_BACKUP': 'Última Copia',
      'DASH_INTEGRITY_STATUS': 'Integridad del Vault',
      'WIZ_BROWSE': 'Explorar...',
      'WIZ_START_BACKUP': 'INICIAR COPIA AHORA',
      'REST_START_RESTORE': 'RESTAURAR SELECCIONADOS',
      'SETTINGS_TITLE': 'Ajustes de Preserve Data Studio y Soporte',
      'SETTINGS_SUBTITLE':
          'Configure almacenamiento predeterminado, temas visuales, idioma, rendimiento y soporte.',
      'SETTINGS_GENERAL': 'Ajustes de Almacenamiento Predeterminado',
      'SETTINGS_DEFAULT_DEST': 'Directorio Predeterminado de Copias de Seguridad:',
      'SETTINGS_OPEN_FOLDER': 'Abrir en Explorador de Windows',
      'SETTINGS_APPEARANCE': 'Estudio de Apariencia y Temas',
      'SETTINGS_THEME_DARK': 'Obsidiana Oscuro (Empresarial)',
      'SETTINGS_THEME_LIGHT': 'Luz Limpia (Moderno)',
      'SETTINGS_THEME_CYBER': 'Cyber Medianoche (Alta Tecnología)',
      'SETTINGS_LANGUAGE': 'Idioma y Localización',
      'SETTINGS_PERFORMANCE': 'Rendimiento y Multiprocesamiento',
      'SETTINGS_SHELL_INTEGRATION': 'Integración con Windows (.pdi)',
      'SETTINGS_SHELL_STATUS': 'Estado: Registrado con Explorador de Windows',
      'SETTINGS_SHELL_BTN': 'Re-registrar Asociación .pdi con Windows',
      'SETTINGS_CONTACT': 'Contáctenos y Soporte Empresarial',
    },
    'fr': {
      'APP_NAME': 'Preserve Data Studio',
      'TAB_DASHBOARD': 'Tableau de bord',
      'TAB_BACKUP': 'Assistant de Sauvegarde',
      'TAB_RESTORE': 'Studio de Restauration',
      'TAB_PROFILES': 'Profils et Automatisation',
      'TAB_HEALTH': 'Vérification d\'Intégrité',
      'TAB_HISTORY': 'Journal d\'Activité',
      'TAB_OTHER_TOOLS': 'Autres Outils',
      'TAB_SETTINGS': 'Paramètres et Support',
      'DASH_TITLE': 'Télémétrie et Vue d\'Ensemble',
      'DASH_SUBTITLE':
          'Protection continue des données, déduplication et surveillance d\'intégrité.',
      'DASH_TOTAL_PROTECTED': 'Données Protégées',
      'DASH_TOTAL_BACKUPS': 'Sauvegardes Terminées',
      'DASH_LAST_BACKUP': 'Dernière Exécution',
      'DASH_INTEGRITY_STATUS': 'Intégrité du Coffre',
      'WIZ_BROWSE': 'Parcourir...',
      'WIZ_START_BACKUP': 'DÉMARRER LA SAUVEGARDE',
      'REST_START_RESTORE': 'RESTAURER LA SÉLECTION',
      'SETTINGS_TITLE': 'Paramètres de Preserve Data Studio et Support',
    },
    'de': {
      'APP_NAME': 'Preserve Data Studio',
      'TAB_DASHBOARD': 'Übersicht',
      'TAB_BACKUP': 'Backup-Assistent',
      'TAB_RESTORE': 'Wiederherstellung',
      'TAB_PROFILES': 'Profile & Zeitpläne',
      'TAB_HEALTH': 'Integritätsprüfung',
      'TAB_HISTORY': 'Aktivitätsprotokoll',
      'TAB_OTHER_TOOLS': 'Weitere Tools',
      'TAB_SETTINGS': 'Einstellungen & Support',
      'DASH_TITLE': 'Preserve Data Telemetrie & Übersicht',
      'WIZ_START_BACKUP': 'BACKUP JETZT STARTEN',
      'REST_START_RESTORE': 'AUSGEWÄHLTE WIEDERHERSTELLEN',
      'SETTINGS_TITLE': 'Einstellungen & Unternehmens-Support',
    },
    'ja': {
      'APP_NAME': 'Preserve Data Studio',
      'TAB_DASHBOARD': 'ダッシュボード',
      'TAB_BACKUP': 'バックアップ ウィザード',
      'TAB_RESTORE': 'リストア スタジオ',
      'TAB_PROFILES': 'プロファイル＆自動化',
      'TAB_HEALTH': '健全性チェック',
      'TAB_HISTORY': 'アクティビティ ログ',
      'TAB_OTHER_TOOLS': 'その他のツール',
      'TAB_SETTINGS': '設定＆サポート',
      'DASH_TITLE': 'Preserve Data システム概要＆テレメトリ',
      'WIZ_START_BACKUP': 'バックアップを開始',
      'REST_START_RESTORE': '選択項目を復元',
      'SETTINGS_TITLE': 'Preserve Data Studio 設定とサポート',
    },
    'zh': {
      'APP_NAME': 'Preserve Data Studio',
      'TAB_DASHBOARD': '仪表盘',
      'TAB_BACKUP': '备份向导',
      'TAB_RESTORE': '恢复工作室',
      'TAB_PROFILES': '配置文件与自动化',
      'TAB_HEALTH': '健康度检查',
      'TAB_HISTORY': '活动日志',
      'TAB_OTHER_TOOLS': '其他工具',
      'TAB_SETTINGS': '设置与支持',
      'DASH_TITLE': 'Preserve Data 系统遥测与概览',
      'WIZ_START_BACKUP': '立即开始备份',
      'REST_START_RESTORE': '恢复所选文件',
      'SETTINGS_TITLE': 'Preserve Data Studio 设置与企业支持',
    },
    'hi': {
      'APP_NAME': 'Preserve Data Studio',
      'TAB_DASHBOARD': 'डैशबोर्ड',
      'TAB_BACKUP': 'बैकअप विज़ार्ड',
      'TAB_RESTORE': 'रीस्टोर स्टूडियो',
      'TAB_PROFILES': 'प्रोफाइल और ऑटोमेशन',
      'TAB_HEALTH': 'हेल्थ चेक',
      'TAB_HISTORY': 'गतिविधि लॉग',
      'TAB_OTHER_TOOLS': 'अन्य टूल्स',
      'TAB_SETTINGS': 'सेटिंग्स और सपोर्ट',
      'DASH_TITLE': 'डेटा टेलीमेट्री और सिस्टम अवलोकन',
      'WIZ_START_BACKUP': 'बैकअप शुरू करें',
      'REST_START_RESTORE': 'चयनित फाइलों को रीस्टोर करें',
      'SETTINGS_TITLE': 'Preserve Data Studio सेटिंग्स और सहायता',
    },
  };
}
