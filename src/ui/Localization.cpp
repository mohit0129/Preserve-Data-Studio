#include "Localization.hpp"

namespace PreserveData {

void Localization::InitDictionaries() {
    // -------------------------------------------------------------
    // ENGLISH (en)
    // -------------------------------------------------------------
    auto& en = m_dictionaries["en"];
    en["APP_NAME"] = "Preserve Data Studio";
    en["APP_SUBTITLE"] = "Enterprise Backup & Disaster Recovery";
    en["TAB_DASHBOARD"] = "Dashboard";
    en["TAB_BACKUP"] = "Backup Wizard";
    en["TAB_RESTORE"] = "Restore Studio";
    en["TAB_PROFILES"] = "Profiles & Automation";
    en["TAB_HEALTH"] = "Health Check";
    en["TAB_HISTORY"] = "Activity Log";
    en["TAB_SETTINGS"] = "Settings & Support";

    en["DASH_TITLE"] = "Preserve Data Telemetry & System Overview";
    en["DASH_SUBTITLE"] = "Enterprise-grade continuous data protection, deduplication telemetry, and health monitoring.";
    en["DASH_QUICK_BACKUP"] = "Create New Backup";
    en["DASH_QUICK_RESTORE"] = "Restore From Image";
    en["DASH_TOTAL_PROTECTED"] = "Total Data Protected";
    en["DASH_TOTAL_BACKUPS"] = "Backups Completed";
    en["DASH_LAST_BACKUP"] = "Last Backup Run";
    en["DASH_INTEGRITY_STATUS"] = "Vault Integrity";

    en["WIZ_TITLE"] = "Preserve Data Backup Wizard";
    en["WIZ_SUBTITLE"] = "Create ultra-compressed, deduplicated, and encrypted Preserve Data Image (.pdi) backup packages.";
    en["WIZ_PROFILE_NAME"] = "Backup Job Name / Profile Identifier:";
    en["WIZ_SOURCE_PATHS"] = "Source Directories & Files to Preserve:";
    en["WIZ_ADD_FOLDER"] = "Add Folder...";
    en["WIZ_ADD_FILE"] = "Add File...";
    en["WIZ_CLEAR_ALL"] = "Clear All";
    en["WIZ_DEST_DIR"] = "Backup Destination Directory (.pdi Storage Vault):";
    en["WIZ_BROWSE"] = "Browse...";
    en["WIZ_BACKUP_TYPE"] = "Backup Mode & Deduplication Strategy:";
    en["WIZ_TYPE_FULL"] = "Full Backup (Independent Base Image)";
    en["WIZ_TYPE_INC"] = "Incremental (Only Changed Chunks Since Last Run)";
    en["WIZ_TYPE_DIFF"] = "Differential (Cumulative Changes Since Base Full)";
    en["WIZ_COMP_LEVEL"] = "Compression & Redundancy Reduction Engine:";
    en["WIZ_COMP_ULTRA"] = "Ultra-Max LZMA2 9e + FastCDC Dedup (Smallest Size)";
    en["WIZ_COMP_MAX"] = "Maximum DEFLATE (High Compression)";
    en["WIZ_COMP_STD"] = "Standard DEFLATE (Balanced Speed/Size)";
    en["WIZ_COMP_FAST"] = "Fast DEFLATE (High Speed 150+ MB/s)";
    en["WIZ_COMP_STORE"] = "Store (Zero Compression / Raw Ingestion)";
    en["WIZ_SECURITY"] = "Cryptographic Security & Protection:";
    en["WIZ_ENCRYPT_ENABLE"] = "Encrypt backup with Military-Grade AES-256-GCM";
    en["WIZ_PASSWORD"] = "Encryption Passphrase:";
    en["WIZ_EXCLUDE"] = "Filename / Extension Exclusion Patterns (comma separated):";
    en["WIZ_START_BACKUP"] = "START BACKUP NOW";
    en["WIZ_SAVE_PROFILE"] = "Save as Automated Profile";

    en["REST_TITLE"] = "Preserve Data Disaster Recovery & File Extraction";
    en["REST_SUBTITLE"] = "Selectively explore, verify cryptographic checksums, and recover files from .pdi backup images.";
    en["REST_SELECT_ARCHIVE"] = "Select Preserve Data Backup Image (.pdi):";
    en["REST_LOAD_EXPLORE"] = "Load & Explore Archive";
    en["REST_POLICIES"] = "Restore Policies & Collision Handling";
    en["REST_ORIGINAL_LOC"] = "Restore to original file locations";
    en["REST_CUSTOM_DEST"] = "Custom Destination Directory:";
    en["REST_CONFLICT"] = "Collision Resolution (Existing Files):";
    en["REST_OVERWRITE"] = "Overwrite Existing";
    en["REST_SKIP"] = "Skip Existing";
    en["REST_KEEP_BOTH"] = "Keep Both (Timestamped rename)";
    en["REST_VERIFY_HASH"] = "Verify SHA-256 Checksums after restore";
    en["REST_DECRYPT_PASS"] = "Decryption Password (if encrypted):";
    en["REST_START_RESTORE"] = "RESTORE SELECTED";

    en["SETTINGS_TITLE"] = "Preserve Data Studio Settings & Enterprise Support";
    en["SETTINGS_SUBTITLE"] = "Configure persistent storage defaults, theme aesthetics, language localization, engine performance, and access support.";
    en["SETTINGS_GENERAL"] = "Storage & Default Vault Settings";
    en["SETTINGS_DEFAULT_DEST"] = "Default Backup & Archive Storage Directory:";
    en["SETTINGS_OPEN_FOLDER"] = "Open in Windows Explorer";
    en["SETTINGS_APPEARANCE"] = "Appearance & Theme Studio";
    en["SETTINGS_THEME_DARK"] = "Obsidian Dark (Enterprise)";
    en["SETTINGS_THEME_LIGHT"] = "Clean Slate Light (Modern)";
    en["SETTINGS_THEME_CYBER"] = "Midnight Cyber (High-Tech)";
    en["SETTINGS_LANGUAGE"] = "Language & Multi-Language Localization";
    en["SETTINGS_PERFORMANCE"] = "Engine & Multi-Threading Performance";
    en["SETTINGS_THREAD_CORES"] = "Parallel CPU Cores for SHA-256 & Compression:";
    en["SETTINGS_AUTO_CORES"] = "Auto (All Hardware Threads)";
    en["SETTINGS_SHELL_INTEGRATION"] = "Windows Shell Integration (.pdi Association)";
    en["SETTINGS_SHELL_STATUS"] = "File Association Status: Registered with Windows Explorer";
    en["SETTINGS_SHELL_BTN"] = "Re-Register .pdi Association with Windows Shell";
    en["SETTINGS_CONTACT"] = "Contact Us & Enterprise Support Hub";
    en["SETTINGS_EMAIL"] = "Official Support Email:";
    en["SETTINGS_WEBSITE"] = "Official Website:";
    en["SETTINGS_DOCS"] = "Documentation & Knowledge Base";
    en["SETTINGS_FEEDBACK"] = "Send Feedback / Report Diagnostic Issue";
    en["SETTINGS_SYS_INFO"] = "System Environment & Hardware Diagnostics";
    en["SETTINGS_SAVE_BTN"] = "Save & Apply Settings";

    // -------------------------------------------------------------
    // SPANISH (es)
    // -------------------------------------------------------------
    auto& es = m_dictionaries["es"];
    es["APP_NAME"] = "Preserve Data Studio";
    es["APP_SUBTITLE"] = "Copia de Seguridad y Recuperación Empresarial";
    es["TAB_DASHBOARD"] = "Panel";
    es["TAB_BACKUP"] = "Asistente de Copia";
    es["TAB_RESTORE"] = "Estudio de Restauración";
    es["TAB_PROFILES"] = "Perfiles y Automatización";
    es["TAB_HEALTH"] = "Verificación de Salud";
    es["TAB_HISTORY"] = "Registro de Actividad";
    es["TAB_SETTINGS"] = "Ajustes y Soporte";

    es["DASH_TITLE"] = "Telemetría y Estado de Preserve Data";
    es["DASH_SUBTITLE"] = "Protección continua de datos de nivel empresarial, deduplicación y monitoreo.";
    es["DASH_QUICK_BACKUP"] = "Nueva Copia de Seguridad";
    es["DASH_QUICK_RESTORE"] = "Restaurar desde Imagen";
    es["DASH_TOTAL_PROTECTED"] = "Total de Datos Protegidos";
    es["DASH_TOTAL_BACKUPS"] = "Copias Completadas";
    es["DASH_LAST_BACKUP"] = "Última Copia";
    es["DASH_INTEGRITY_STATUS"] = "Integridad del Vault";

    es["WIZ_TITLE"] = "Asistente de Copia de Seguridad";
    es["WIZ_SUBTITLE"] = "Cree imágenes (.pdi) ultra-comprimidas, deduplicadas y cifradas.";
    es["WIZ_PROFILE_NAME"] = "Nombre del Trabajo / Identificador de Perfil:";
    es["WIZ_SOURCE_PATHS"] = "Carpetas y Archivos de Origen:";
    es["WIZ_ADD_FOLDER"] = "Añadir Carpeta...";
    es["WIZ_ADD_FILE"] = "Añadir Archivo...";
    es["WIZ_CLEAR_ALL"] = "Limpiar Todo";
    es["WIZ_DEST_DIR"] = "Directorio de Destino (.pdi Storage):";
    es["WIZ_BROWSE"] = "Explorar...";
    es["WIZ_BACKUP_TYPE"] = "Modo de Copia y Estrategia de Deduplicación:";
    es["WIZ_TYPE_FULL"] = "Completa (Imagen Base Independiente)";
    es["WIZ_TYPE_INC"] = "Incremental (Solo Cambios desde Última Ejecución)";
    es["WIZ_TYPE_DIFF"] = "Diferencial (Cambios Acumulativos desde Base)";
    es["WIZ_COMP_LEVEL"] = "Motor de Compresión y Deduplicación:";
    es["WIZ_COMP_ULTRA"] = "Ultra-Max LZMA2 9e + FastCDC Dedup (Menor Tamaño)";
    es["WIZ_COMP_MAX"] = "Máxima DEFLATE";
    es["WIZ_COMP_STD"] = "Estándar DEFLATE";
    es["WIZ_COMP_FAST"] = "Rápida DEFLATE (150+ MB/s)";
    es["WIZ_COMP_STORE"] = "Almacenar (Sin compresión)";
    es["WIZ_SECURITY"] = "Seguridad Criptográfica:";
    es["WIZ_ENCRYPT_ENABLE"] = "Cifrar copia de seguridad con AES-256-GCM";
    es["WIZ_PASSWORD"] = "Frase de Cifrado:";
    es["WIZ_EXCLUDE"] = "Patrones de Exclusión (separados por coma):";
    es["WIZ_START_BACKUP"] = "INICIAR COPIA AHORA";
    es["WIZ_SAVE_PROFILE"] = "Guardar como Perfil Automatizado";

    es["REST_TITLE"] = "Recuperación y Extracción de Archivos";
    es["REST_SUBTITLE"] = "Explore selectivamente, verifique firmas SHA-256 y recupere datos de imágenes .pdi.";
    es["REST_SELECT_ARCHIVE"] = "Seleccionar Imagen de Copia (.pdi):";
    es["REST_LOAD_EXPLORE"] = "Cargar y Explorar Archivo";
    es["REST_POLICIES"] = "Políticas de Restauración y Colisiones";
    es["REST_ORIGINAL_LOC"] = "Restaurar en ubicaciones originales";
    es["REST_CUSTOM_DEST"] = "Directorio de Destino Personalizado:";
    es["REST_CONFLICT"] = "Resolución de Conflictos:";
    es["REST_OVERWRITE"] = "Sobrescribir Existentes";
    es["REST_SKIP"] = "Omitir Existentes";
    es["REST_KEEP_BOTH"] = "Conservar Ambos (Renombrar con marca temporal)";
    es["REST_VERIFY_HASH"] = "Verificar sumas SHA-256 después de restaurar";
    es["REST_DECRYPT_PASS"] = "Contraseña de Descifrado (si está cifrado):";
    es["REST_START_RESTORE"] = "RESTAURAR SELECCIONADOS";

    es["SETTINGS_TITLE"] = "Ajustes de Preserve Data Studio y Soporte";
    es["SETTINGS_SUBTITLE"] = "Configure almacenamiento predeterminado, temas visuales, idioma, rendimiento y soporte.";
    es["SETTINGS_GENERAL"] = "Ajustes de Almacenamiento Predeterminado";
    es["SETTINGS_DEFAULT_DEST"] = "Directorio Predeterminado de Copias de Seguridad:";
    es["SETTINGS_OPEN_FOLDER"] = "Abrir en Explorador de Windows";
    es["SETTINGS_APPEARANCE"] = "Estudio de Apariencia y Temas";
    es["SETTINGS_THEME_DARK"] = "Obsidiana Oscuro (Empresarial)";
    es["SETTINGS_THEME_LIGHT"] = "Luz Limpia (Moderno)";
    es["SETTINGS_THEME_CYBER"] = "Cyber Medianoche (Alta Tecnología)";
    es["SETTINGS_LANGUAGE"] = "Idioma y Localización";
    es["SETTINGS_PERFORMANCE"] = "Rendimiento y Multiprocesamiento";
    es["SETTINGS_THREAD_CORES"] = "Núcleos CPU Paralelos para SHA-256 y Compresión:";
    es["SETTINGS_AUTO_CORES"] = "Automático (Todos los Hilos del Sistema)";
    es["SETTINGS_SHELL_INTEGRATION"] = "Integración con Windows (.pdi)";
    es["SETTINGS_SHELL_STATUS"] = "Estado: Registrado con Explorador de Windows";
    es["SETTINGS_SHELL_BTN"] = "Re-registrar Asociación .pdi con Windows";
    es["SETTINGS_CONTACT"] = "Contáctenos y Soporte Empresarial";
    es["SETTINGS_EMAIL"] = "Correo de Soporte:";
    es["SETTINGS_WEBSITE"] = "Sitio Web Oficial:";
    es["SETTINGS_DOCS"] = "Documentación y Base de Conocimiento";
    es["SETTINGS_FEEDBACK"] = "Enviar Comentarios / Reporte de Diagnóstico";
    es["SETTINGS_SYS_INFO"] = "Diagnóstico del Entorno y Hardware";
    es["SETTINGS_SAVE_BTN"] = "Guardar y Aplicar Ajustes";

    // -------------------------------------------------------------
    // FRENCH (fr)
    // -------------------------------------------------------------
    auto& fr = m_dictionaries["fr"];
    fr["APP_NAME"] = "Preserve Data Studio";
    fr["APP_SUBTITLE"] = "Sauvegarde et Restauration d'Entreprise";
    fr["TAB_DASHBOARD"] = "Tableau de bord";
    fr["TAB_BACKUP"] = "Assistant de Sauvegarde";
    fr["TAB_RESTORE"] = "Studio de Restauration";
    fr["TAB_PROFILES"] = "Profils et Automatisation";
    fr["TAB_HEALTH"] = "Vérification d'Intégrité";
    fr["TAB_HISTORY"] = "Journal d'Activité";
    fr["TAB_SETTINGS"] = "Paramètres et Support";

    fr["DASH_TITLE"] = "Télémétrie et Vue d'Ensemble";
    fr["DASH_SUBTITLE"] = "Protection continue des données, déduplication et surveillance d'intégrité.";
    fr["DASH_QUICK_BACKUP"] = "Créer une Sauvegarde";
    fr["DASH_QUICK_RESTORE"] = "Restaurer depuis une Image";
    fr["DASH_TOTAL_PROTECTED"] = "Données Protégées";
    fr["DASH_TOTAL_BACKUPS"] = "Sauvegardes Terminées";
    fr["DASH_LAST_BACKUP"] = "Dernière Exécution";
    fr["DASH_INTEGRITY_STATUS"] = "Intégrité du Coffre";

    fr["WIZ_TITLE"] = "Assistant de Sauvegarde Preserve Data";
    fr["WIZ_SUBTITLE"] = "Créez des images (.pdi) ultra-compressées, dédupliquées et chiffrées.";
    fr["WIZ_DEST_DIR"] = "Dossier de Destination (.pdi Storage Vault):";
    fr["WIZ_BROWSE"] = "Parcourir...";
    fr["WIZ_START_BACKUP"] = "DÉMARRER LA SAUVEGARDE";
    fr["REST_START_RESTORE"] = "RESTAURER LA SÉLECTION";
    fr["SETTINGS_TITLE"] = "Paramètres de Preserve Data Studio et Support";
    fr["SETTINGS_SAVE_BTN"] = "Enregistrer et Appliquer les Paramètres";

    // -------------------------------------------------------------
    // GERMAN (de)
    // -------------------------------------------------------------
    auto& de = m_dictionaries["de"];
    de["APP_NAME"] = "Preserve Data Studio";
    de["APP_SUBTITLE"] = "Unternehmens-Backup & Wiederherstellung";
    de["TAB_DASHBOARD"] = "Übersicht";
    de["TAB_BACKUP"] = "Backup-Assistent";
    de["TAB_RESTORE"] = "Wiederherstellung";
    de["TAB_PROFILES"] = "Profile & Zeitpläne";
    de["TAB_HEALTH"] = "Integritätsprüfung";
    de["TAB_HISTORY"] = "Aktivitätsprotokoll";
    de["TAB_SETTINGS"] = "Einstellungen & Support";

    de["DASH_TITLE"] = "Preserve Data Telemetrie & Übersicht";
    de["DASH_QUICK_BACKUP"] = "Neues Backup erstellen";
    de["DASH_QUICK_RESTORE"] = "Aus Image wiederherstellen";
    de["WIZ_START_BACKUP"] = "BACKUP JETZT STARTEN";
    de["REST_START_RESTORE"] = "AUSGEWÄHLTE WIEDERHERSTELLEN";
    de["SETTINGS_TITLE"] = "Einstellungen & Unternehmens-Support";
    de["SETTINGS_SAVE_BTN"] = "Einstellungen Speichern";

    // -------------------------------------------------------------
    // JAPANESE (ja)
    // -------------------------------------------------------------
    auto& ja = m_dictionaries["ja"];
    ja["APP_NAME"] = "Preserve Data Studio";
    ja["APP_SUBTITLE"] = "エンタープライズ バックアップ＆リカバリ";
    ja["TAB_DASHBOARD"] = "ダッシュボード";
    ja["TAB_BACKUP"] = "バックアップ ウィザード";
    ja["TAB_RESTORE"] = "リストア スタジオ";
    ja["TAB_PROFILES"] = "プロファイル＆自動化";
    ja["TAB_HEALTH"] = "健全性チェック";
    ja["TAB_HISTORY"] = "アクティビティ ログ";
    ja["TAB_SETTINGS"] = "設定＆サポート";

    ja["DASH_TITLE"] = "Preserve Data システム概要＆テレメトリ";
    ja["DASH_QUICK_BACKUP"] = "新規バックアップ作成";
    ja["DASH_QUICK_RESTORE"] = "イメージから復元";
    ja["WIZ_START_BACKUP"] = "バックアップを開始";
    ja["REST_START_RESTORE"] = "選択項目を復元";
    ja["SETTINGS_TITLE"] = "Preserve Data Studio 設定とサポート";
    ja["SETTINGS_SAVE_BTN"] = "設定を保存して適用";

    // -------------------------------------------------------------
    // CHINESE SIMPLIFIED (zh)
    // -------------------------------------------------------------
    auto& zh = m_dictionaries["zh"];
    zh["APP_NAME"] = "Preserve Data Studio";
    zh["APP_SUBTITLE"] = "企业级备份与灾难恢复中心";
    zh["TAB_DASHBOARD"] = "仪表盘";
    zh["TAB_BACKUP"] = "备份向导";
    zh["TAB_RESTORE"] = "恢复工作室";
    zh["TAB_PROFILES"] = "配置文件与自动化";
    zh["TAB_HEALTH"] = "健康度检查";
    zh["TAB_HISTORY"] = "活动日志";
    zh["TAB_SETTINGS"] = "设置与支持";

    zh["DASH_TITLE"] = "Preserve Data 系统遥测与概览";
    zh["DASH_QUICK_BACKUP"] = "创建新备份";
    zh["DASH_QUICK_RESTORE"] = "从镜像恢复";
    zh["WIZ_START_BACKUP"] = "立即开始备份";
    zh["REST_START_RESTORE"] = "恢复所选文件";
    zh["SETTINGS_TITLE"] = "Preserve Data Studio 设置与企业支持";
    zh["SETTINGS_SAVE_BTN"] = "保存并应用设置";

    // -------------------------------------------------------------
    // HINDI (hi)
    // -------------------------------------------------------------
    auto& hi = m_dictionaries["hi"];
    hi["APP_NAME"] = "Preserve Data Studio";
    hi["APP_SUBTITLE"] = "एंटरप्राइज बैकअप और डेटा रिकवरी";
    hi["TAB_DASHBOARD"] = "डैशबोर्ड";
    hi["TAB_BACKUP"] = "बैकअप विज़ार्ड";
    hi["TAB_RESTORE"] = "रीस्टोर स्टूडियो";
    hi["TAB_PROFILES"] = "प्रोफाइल और ऑटोमेशन";
    hi["TAB_HEALTH"] = "हेल्थ चेक";
    hi["TAB_HISTORY"] = "गतिविधि लॉग";
    hi["TAB_SETTINGS"] = "सेटिंग्स और सपोर्ट";

    hi["DASH_TITLE"] = "डेटा टेलीमेट्री और सिस्टम अवलोकन";
    hi["DASH_QUICK_BACKUP"] = "नया बैकअप बनाएं";
    hi["DASH_QUICK_RESTORE"] = "इमेज से रीस्टोर करें";
    hi["WIZ_START_BACKUP"] = "बैकअप शुरू करें";
    hi["REST_START_RESTORE"] = "चयनित फाइलों को रीस्टोर करें";
    hi["SETTINGS_TITLE"] = "Preserve Data Studio सेटिंग्स और सहायता";
    hi["SETTINGS_SAVE_BTN"] = "सेटिंग्स सहेजें";
}

} // namespace PreserveData
