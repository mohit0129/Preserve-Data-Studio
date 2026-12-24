import '../generated/ext_data_defaults.dart';

enum AppTab {
  dashboard,
  backupWizard,
  restoreStudio,
  profiles,
  healthCheck,
  history,
  otherTools,
  settings,
}

String formatBytes(int bytes) {
  if (bytes <= 0) return '0 B';
  const units = ['B', 'KB', 'MB', 'GB', 'TB'];
  int i = 0;
  double d = bytes.toDouble();
  while (d >= 1024.0 && i < units.length - 1) {
    d /= 1024.0;
    i++;
  }
  if (i == 0) return '$bytes B';
  return '${d.toStringAsFixed(2)} ${units[i]}';
}

class SystemInfo {
  final int hwCores;
  final String version;
  final String shortVersion;
  final String buildDate;
  final String userProfile;
  final bool isShellRegistered;

  const SystemInfo({
    this.hwCores = 8,
    this.version = ExtDataDefaults.appVersion,
    this.shortVersion = ExtDataDefaults.shortVersion,
    this.buildDate = ExtDataDefaults.buildDate,
    this.userProfile = '',
    this.isShellRegistered = true,
  });

  factory SystemInfo.fromJson(Map<String, dynamic> j) => SystemInfo(
        hwCores: (j['hwCores'] as num?)?.toInt() ?? 8,
        version: j['version'] as String? ?? ExtDataDefaults.appVersion,
        shortVersion:
            j['shortVersion'] as String? ?? ExtDataDefaults.shortVersion,
        buildDate: j['buildDate'] as String? ?? ExtDataDefaults.buildDate,
        userProfile: j['userProfile'] as String? ?? '',
        isShellRegistered: j['isShellRegistered'] as bool? ?? true,
      );
}

class StorageDeviceInfo {
  final String rootPath;
  final String driveLetter;
  final String volumeLabel;
  final String fileSystem;
  final String categoryLabel;
  final int totalBytes;
  final int freeBytes;
  final int usedBytes;
  final double usedPercent;
  final bool isReady;
  final bool isExternal;
  final bool isSystemDrive;

  const StorageDeviceInfo({
    required this.rootPath,
    required this.driveLetter,
    required this.volumeLabel,
    required this.fileSystem,
    required this.categoryLabel,
    required this.totalBytes,
    required this.freeBytes,
    required this.usedBytes,
    required this.usedPercent,
    required this.isReady,
    required this.isExternal,
    required this.isSystemDrive,
  });

  factory StorageDeviceInfo.fromJson(Map<String, dynamic> j) =>
      StorageDeviceInfo(
        rootPath: j['rootPath'] as String? ?? '',
        driveLetter: j['driveLetter'] as String? ?? '',
        volumeLabel: j['volumeLabel'] as String? ?? '',
        fileSystem: j['fileSystem'] as String? ?? '',
        categoryLabel: j['categoryLabel'] as String? ?? '',
        totalBytes: (j['totalBytes'] as num?)?.toInt() ?? 0,
        freeBytes: (j['freeBytes'] as num?)?.toInt() ?? 0,
        usedBytes: (j['usedBytes'] as num?)?.toInt() ?? 0,
        usedPercent: (j['usedPercent'] as num?)?.toDouble() ?? 0.0,
        isReady: j['isReady'] as bool? ?? false,
        isExternal: j['isExternal'] as bool? ?? false,
        isSystemDrive: j['isSystemDrive'] as bool? ?? false,
      );
}

class DiskExplorerNode {
  final String name;
  final String fullPath;
  final bool isDrive;
  final bool isDirectory;
  final int sizeBytes;
  bool isSelected;
  bool isExpanded;
  bool isPopulated;
  bool isLoading;
  List<DiskExplorerNode> children;

  DiskExplorerNode({
    required this.name,
    required this.fullPath,
    this.isDrive = false,
    this.isDirectory = false,
    this.sizeBytes = 0,
    this.isSelected = false,
    this.isExpanded = false,
    this.isPopulated = false,
    this.isLoading = false,
    List<DiskExplorerNode>? children,
  }) : children = children ?? [];
}

class FileTreeNode {
  final String name;
  final String relativePath;
  final bool isFolder;
  final int sizeBytes;
  final String sha256;
  bool isSelected;
  bool isExpanded;
  final List<FileTreeNode> children;

  FileTreeNode({
    required this.name,
    required this.relativePath,
    required this.isFolder,
    this.sizeBytes = 0,
    this.sha256 = '',
    this.isSelected = true,
    this.isExpanded = true,
    List<FileTreeNode>? children,
  }) : children = children ?? [];
}

class BackupManifestData {
  final String backupId;
  final String profileName;
  final String timestampIso;
  final bool isEncrypted;
  final int totalOriginalBytes;
  final int totalCompressedBytes;
  final int fileCount;
  final List<String> sourceRoots;
  final FileTreeNode rootNode;

  BackupManifestData({
    required this.backupId,
    required this.profileName,
    required this.timestampIso,
    this.isEncrypted = false,
    required this.totalOriginalBytes,
    required this.totalCompressedBytes,
    required this.fileCount,
    this.sourceRoots = const [],
    required this.rootNode,
  });

  factory BackupManifestData.fromJson(Map<String, dynamic> j) {
    final files = (j['files'] as List<dynamic>? ?? [])
        .where((e) => (e['isDeleted'] as bool? ?? false) == false)
        .toList();

    final root = FileTreeNode(
      name: 'Archive Root',
      relativePath: '',
      isFolder: true,
      isSelected: true,
    );

    for (final f in files) {
      final rawPath = (f['relativePath'] as String? ?? '').replaceAll('\\', '/');
      final parts = rawPath.split('/').where((p) => p.isNotEmpty).toList();
      var current = root;
      var accum = '';
      for (int i = 0; i < parts.length; i++) {
        final part = parts[i];
        final isLast = i == parts.length - 1;
        accum = accum.isEmpty ? part : '$accum/$part';
        final existing = current.children.where((c) => c.name == part).toList();
        if (existing.isEmpty) {
          final node = FileTreeNode(
            name: part,
            relativePath: accum,
            isFolder: !isLast,
            sizeBytes: isLast ? ((f['fileSize'] as num?)?.toInt() ?? 0) : 0,
            sha256: isLast ? (f['sha256'] as String? ?? '') : '',
            isSelected: true,
            isExpanded: false,
          );
          current.children.add(node);
          current = node;
        } else {
          current = existing.first;
        }
      }
    }

    return BackupManifestData(
      backupId: j['backupId'] as String? ?? '',
      profileName: j['profileName'] as String? ?? '',
      timestampIso: j['timestampIso'] as String? ?? '',
      isEncrypted: j['isEncrypted'] as bool? ?? false,
      totalOriginalBytes: (j['totalOriginalBytes'] as num?)?.toInt() ?? 0,
      totalCompressedBytes: (j['totalCompressedBytes'] as num?)?.toInt() ?? 0,
      fileCount: files.length,
      sourceRoots: (j['sourceRoots'] as List<dynamic>? ?? [])
          .map((e) => e.toString())
          .where((s) => s.trim().isNotEmpty)
          .toList(),
      rootNode: root,
    );
  }
}

class AppSettingsData {
  String defaultDestinationDirectory;
  String defaultArchiveOpenDirectory;
  int themeId;
  String languageCode;
  int defaultCompressionLevel;
  int threadPoolCores;
  bool verifyChecksumsAfterRestore;
  bool enableSoundNotifications;
  bool autoRegisterShellAssociation;
  bool autoCheckUpdatesOnStartup;
  bool runEngineInBackground;
  int updateChannel;
  String lastUpdateCheckIso;

  AppSettingsData({
    this.defaultDestinationDirectory = r'C:\PreserveData_Backups',
    this.defaultArchiveOpenDirectory = '',
    this.themeId = 0,
    this.languageCode = 'en',
    this.defaultCompressionLevel = 2,
    this.threadPoolCores = 0,
    this.verifyChecksumsAfterRestore = true,
    this.enableSoundNotifications = true,
    this.autoRegisterShellAssociation = true,
    this.autoCheckUpdatesOnStartup = true,
    this.runEngineInBackground = true,
    this.updateChannel = 0,
    this.lastUpdateCheckIso = '',
  });

  factory AppSettingsData.fromJson(Map<String, dynamic> j) => AppSettingsData(
        defaultDestinationDirectory:
            j['defaultDestinationDirectory'] as String? ??
                r'C:\PreserveData_Backups',
        defaultArchiveOpenDirectory:
            j['defaultArchiveOpenDirectory'] as String? ?? '',
        themeId: (j['themeId'] as num?)?.toInt() ?? 0,
        languageCode: j['languageCode'] as String? ?? 'en',
        defaultCompressionLevel:
            (j['defaultCompressionLevel'] as num?)?.toInt() ?? 2,
        threadPoolCores: (j['threadPoolCores'] as num?)?.toInt() ?? 0,
        verifyChecksumsAfterRestore:
            j['verifyChecksumsAfterRestore'] as bool? ?? true,
        enableSoundNotifications:
            j['enableSoundNotifications'] as bool? ?? true,
        autoRegisterShellAssociation:
            j['autoRegisterShellAssociation'] as bool? ?? true,
        autoCheckUpdatesOnStartup:
            j['autoCheckUpdatesOnStartup'] as bool? ?? true,
        runEngineInBackground: j['runEngineInBackground'] as bool? ?? true,
        updateChannel: (j['updateChannel'] as num?)?.toInt() ?? 0,
        lastUpdateCheckIso: j['lastUpdateCheckIso'] as String? ?? '',
      );

  Map<String, dynamic> toJson() => {
        'defaultDestinationDirectory': defaultDestinationDirectory,
        'defaultArchiveOpenDirectory': defaultArchiveOpenDirectory,
        'themeId': themeId,
        'languageCode': languageCode,
        'defaultCompressionLevel': defaultCompressionLevel,
        'threadPoolCores': threadPoolCores,
        'verifyChecksumsAfterRestore': verifyChecksumsAfterRestore,
        'enableSoundNotifications': enableSoundNotifications,
        'autoRegisterShellAssociation': autoRegisterShellAssociation,
        'autoCheckUpdatesOnStartup': autoCheckUpdatesOnStartup,
        'runEngineInBackground': runEngineInBackground,
        'updateChannel': updateChannel,
        'lastUpdateCheckIso': lastUpdateCheckIso,
      };
}

class EngineDaemonStatus {
  final bool running;
  final int pid;
  final int uptimeMs;
  final int workingSetBytes;
  final int hwCores;
  final bool isElevated;
  final bool uiAttached;
  final bool schedulerActive;
  final bool autostartEnabled;
  final bool cacheReady;

  const EngineDaemonStatus({
    this.running = false,
    this.pid = 0,
    this.uptimeMs = 0,
    this.workingSetBytes = 0,
    this.hwCores = 0,
    this.isElevated = false,
    this.uiAttached = false,
    this.schedulerActive = false,
    this.autostartEnabled = false,
    this.cacheReady = false,
  });

  factory EngineDaemonStatus.fromJson(
    Map<String, dynamic> j, {
    bool autostartEnabled = false,
  }) =>
      EngineDaemonStatus(
        running: (j['running'] as bool? ?? false) || (j['ok'] as bool? ?? false),
        pid: (j['pid'] as num?)?.toInt() ?? 0,
        uptimeMs: (j['uptimeMs'] as num?)?.toInt() ?? 0,
        workingSetBytes: (j['workingSetBytes'] as num?)?.toInt() ?? 0,
        hwCores: (j['hwCores'] as num?)?.toInt() ?? 0,
        isElevated: j['isElevated'] as bool? ?? false,
        uiAttached: j['uiAttached'] as bool? ?? false,
        schedulerActive: j['schedulerActive'] as bool? ?? false,
        autostartEnabled: autostartEnabled,
        cacheReady: j['engineReady'] as bool? ?? false,
      );
}

class UpdateInfoData {
  final bool isUpToDate;
  final String currentVersion;
  final String latestVersion;
  final String shortVersion;
  final String buildDate;
  final String channelName;
  final String releaseNotes;
  final String releaseUrl;
  final String assetName;
  final String assetDownloadUrl;
  final int assetSizeBytes;
  final String checkError;
  final String downloadedFilePath;
  final bool readyToInstall;

  const UpdateInfoData({
    this.isUpToDate = true,
    this.currentVersion = ExtDataDefaults.appVersion,
    this.latestVersion = ExtDataDefaults.appVersion,
    this.shortVersion = ExtDataDefaults.shortVersion,
    this.buildDate = ExtDataDefaults.buildDate,
    this.channelName = 'Enterprise Stable Channel',
    this.releaseNotes = '',
    this.releaseUrl = '',
    this.assetName = '',
    this.assetDownloadUrl = '',
    this.assetSizeBytes = 0,
    this.checkError = '',
    this.downloadedFilePath = '',
    this.readyToInstall = false,
  });

  UpdateInfoData copyWith({
    bool? isUpToDate,
    String? currentVersion,
    String? latestVersion,
    String? shortVersion,
    String? buildDate,
    String? channelName,
    String? releaseNotes,
    String? releaseUrl,
    String? assetName,
    String? assetDownloadUrl,
    int? assetSizeBytes,
    String? checkError,
    String? downloadedFilePath,
    bool? readyToInstall,
  }) =>
      UpdateInfoData(
        isUpToDate: isUpToDate ?? this.isUpToDate,
        currentVersion: currentVersion ?? this.currentVersion,
        latestVersion: latestVersion ?? this.latestVersion,
        shortVersion: shortVersion ?? this.shortVersion,
        buildDate: buildDate ?? this.buildDate,
        channelName: channelName ?? this.channelName,
        releaseNotes: releaseNotes ?? this.releaseNotes,
        releaseUrl: releaseUrl ?? this.releaseUrl,
        assetName: assetName ?? this.assetName,
        assetDownloadUrl: assetDownloadUrl ?? this.assetDownloadUrl,
        assetSizeBytes: assetSizeBytes ?? this.assetSizeBytes,
        checkError: checkError ?? this.checkError,
        downloadedFilePath: downloadedFilePath ?? this.downloadedFilePath,
        readyToInstall: readyToInstall ?? this.readyToInstall,
      );

  factory UpdateInfoData.fromJson(Map<String, dynamic> j) => UpdateInfoData(
        isUpToDate: j['isUpToDate'] as bool? ?? true,
        currentVersion:
            j['currentVersion'] as String? ?? ExtDataDefaults.appVersion,
        latestVersion:
            j['latestVersion'] as String? ?? ExtDataDefaults.appVersion,
        shortVersion:
            j['shortVersion'] as String? ?? ExtDataDefaults.shortVersion,
        buildDate: j['buildDate'] as String? ?? ExtDataDefaults.buildDate,
        channelName:
            j['channelName'] as String? ?? 'Enterprise Stable Channel',
        releaseNotes: j['releaseNotes'] as String? ?? '',
        releaseUrl: j['releaseUrl'] as String? ?? '',
        assetName: j['assetName'] as String? ?? '',
        assetDownloadUrl: j['assetDownloadUrl'] as String? ?? '',
        assetSizeBytes: (j['assetSizeBytes'] as num?)?.toInt() ?? 0,
        checkError: j['checkError'] as String? ?? '',
        downloadedFilePath: j['downloadedFilePath'] as String? ?? '',
        readyToInstall: j['readyToInstall'] as bool? ?? false,
      );
}

class TaskProgressData {
  final int statusCode; // 0=Idle,1=Scan,2=Backup,3=Verify,4=Completed,5=Failed,6=Cancelled
  final String statusText;
  final bool isRunning;
  final bool isBackupBusy;
  final bool isRestoreBusy;
  final bool isPaused;
  final int processedFiles;
  final int totalFiles;
  final int transferredBytes;
  final int totalBytes;
  final double percent;
  final double speedMBs;
  final int elapsedMs;
  final int remainingSec;
  final String currentFileName;
  final String statusMessage;
  final String errorMessage;
  final String createdArchivePath;
  final bool callbackReady;
  final bool callbackSuccess;
  final String callbackMessage;

  const TaskProgressData({
    this.statusCode = 0,
    this.statusText = 'Idle',
    this.isRunning = false,
    this.isBackupBusy = false,
    this.isRestoreBusy = false,
    this.isPaused = false,
    this.processedFiles = 0,
    this.totalFiles = 0,
    this.transferredBytes = 0,
    this.totalBytes = 0,
    this.percent = 0.0,
    this.speedMBs = 0.0,
    this.elapsedMs = 0,
    this.remainingSec = -1,
    this.currentFileName = '',
    this.statusMessage = '',
    this.errorMessage = '',
    this.createdArchivePath = '',
    this.callbackReady = false,
    this.callbackSuccess = false,
    this.callbackMessage = '',
  });

  bool get isCompleted => statusCode == 4;
  bool get isFailed => statusCode == 5;
  bool get isCancelled => statusCode == 6;

  factory TaskProgressData.fromJson(Map<String, dynamic> j) => TaskProgressData(
        statusCode: (j['statusCode'] as num?)?.toInt() ?? 0,
        statusText: j['statusText'] as String? ?? 'Idle',
        isRunning: j['isRunning'] as bool? ?? false,
        isBackupBusy: j['isBackupBusy'] as bool? ?? false,
        isRestoreBusy: j['isRestoreBusy'] as bool? ?? false,
        isPaused: j['isPaused'] as bool? ?? false,
        processedFiles: (j['processedFiles'] as num?)?.toInt() ?? 0,
        totalFiles: (j['totalFiles'] as num?)?.toInt() ?? 0,
        transferredBytes: (j['transferredBytes'] as num?)?.toInt() ?? 0,
        totalBytes: (j['totalBytes'] as num?)?.toInt() ?? 0,
        percent: (j['percent'] as num?)?.toDouble() ?? 0.0,
        speedMBs: (j['speedMBs'] as num?)?.toDouble() ?? 0.0,
        elapsedMs: (j['elapsedMs'] as num?)?.toInt() ?? 0,
        remainingSec: (j['remainingSec'] as num?)?.toInt() ?? -1,
        currentFileName: j['currentFileName'] as String? ?? '',
        statusMessage: j['statusMessage'] as String? ?? '',
        errorMessage: j['errorMessage'] as String? ?? '',
        createdArchivePath: j['createdArchivePath'] as String? ?? '',
        callbackReady: j['callbackReady'] as bool? ?? false,
        callbackSuccess: j['callbackSuccess'] as bool? ?? false,
        callbackMessage: j['callbackMessage'] as String? ?? '',
      );
}

class HealthRecordData {
  final String relativePath;
  final int sizeBytes;
  final int compressedBytes;
  final String manifestSha256;
  final String computedSha256;
  final bool isHealthy;
  final String statusText;

  const HealthRecordData({
    required this.relativePath,
    required this.sizeBytes,
    required this.compressedBytes,
    required this.manifestSha256,
    required this.computedSha256,
    required this.isHealthy,
    required this.statusText,
  });

  factory HealthRecordData.fromJson(Map<String, dynamic> j) => HealthRecordData(
        relativePath: j['relativePath'] as String? ?? '',
        sizeBytes: (j['sizeBytes'] as num?)?.toInt() ?? 0,
        compressedBytes: (j['compressedBytes'] as num?)?.toInt() ?? 0,
        manifestSha256: j['manifestSha256'] as String? ?? '',
        computedSha256: j['computedSha256'] as String? ?? '',
        isHealthy: j['isHealthy'] as bool? ?? false,
        statusText: j['statusText'] as String? ?? '',
      );
}

class HealthReportData {
  final bool overallArchiveHealthy;
  final int totalEntries;
  final int healthyEntries;
  final int corruptedEntries;
  final int totalBytes;
  final String summaryMessage;
  final List<HealthRecordData> records;

  const HealthReportData({
    required this.overallArchiveHealthy,
    required this.totalEntries,
    required this.healthyEntries,
    required this.corruptedEntries,
    required this.totalBytes,
    required this.summaryMessage,
    required this.records,
  });

  factory HealthReportData.fromJson(Map<String, dynamic> j) => HealthReportData(
        overallArchiveHealthy: j['overallArchiveHealthy'] as bool? ?? false,
        totalEntries: (j['totalEntries'] as num?)?.toInt() ?? 0,
        healthyEntries: (j['healthyEntries'] as num?)?.toInt() ?? 0,
        corruptedEntries: (j['corruptedEntries'] as num?)?.toInt() ?? 0,
        totalBytes: (j['totalBytes'] as num?)?.toInt() ?? 0,
        summaryMessage: j['summaryMessage'] as String? ?? '',
        records: (j['records'] as List<dynamic>? ?? [])
            .map((e) => HealthRecordData.fromJson(e as Map<String, dynamic>))
            .toList(),
      );
}

class BackupProfileData {
  String id;
  String name;
  List<String> sourcePaths;
  String destinationDirectory;
  int backupType;
  String backupTypeLabel;
  int compressionLevel;
  List<String> excludePatterns;
  bool enableEncryption;
  String encryptionPassword;
  bool scheduleEnabled;
  int scheduleIntervalMinutes;
  int lastRunEpoch;
  String lastRunStatus;

  BackupProfileData({
    required this.id,
    required this.name,
    List<String>? sourcePaths,
    this.destinationDirectory = r'C:\PreserveData_Backups',
    this.backupType = 0,
    this.backupTypeLabel = 'Full',
    this.compressionLevel = 4,
    List<String>? excludePatterns,
    this.enableEncryption = false,
    this.encryptionPassword = '',
    this.scheduleEnabled = false,
    this.scheduleIntervalMinutes = 60,
    this.lastRunEpoch = 0,
    this.lastRunStatus = 'Never executed',
  })  : sourcePaths = sourcePaths ?? [],
        excludePatterns = excludePatterns ?? [];

  factory BackupProfileData.fromJson(Map<String, dynamic> j) =>
      BackupProfileData(
        id: j['id'] as String? ?? '',
        name: j['name'] as String? ?? '',
        sourcePaths: (j['sourcePaths'] as List<dynamic>? ?? [])
            .map((e) => e.toString())
            .toList(),
        destinationDirectory: j['destinationDirectory'] as String? ?? '',
        backupType: (j['backupType'] as num?)?.toInt() ?? 0,
        backupTypeLabel: j['backupTypeLabel'] as String? ?? 'Full',
        compressionLevel: (j['compressionLevel'] as num?)?.toInt() ?? 4,
        excludePatterns: (j['excludePatterns'] as List<dynamic>? ?? [])
            .map((e) => e.toString())
            .toList(),
        enableEncryption: j['enableEncryption'] as bool? ?? false,
        encryptionPassword: j['encryptionPassword'] as String? ?? '',
        scheduleEnabled: j['scheduleEnabled'] as bool? ?? false,
        scheduleIntervalMinutes:
            (j['scheduleIntervalMinutes'] as num?)?.toInt() ?? 60,
        lastRunEpoch: (j['lastRunEpoch'] as num?)?.toInt() ?? 0,
        lastRunStatus: j['lastRunStatus'] as String? ?? 'Never executed',
      );

  Map<String, dynamic> toJson() => {
        'id': id,
        'name': name,
        'sourcePaths': sourcePaths,
        'destinationDirectory': destinationDirectory,
        'backupType': backupType,
        'compressionLevel': compressionLevel,
        'excludePatterns': excludePatterns,
        'enableEncryption': enableEncryption,
        'encryptionPassword': encryptionPassword,
        'scheduleEnabled': scheduleEnabled,
        'scheduleIntervalMinutes': scheduleIntervalMinutes,
        'lastRunEpoch': lastRunEpoch,
        'lastRunStatus': lastRunStatus,
      };
}

class ActivityEventData {
  final String timestampIso;
  final String operationType;
  final String profileName;
  final String archivePath;
  final int totalFiles;
  final int originalBytes;
  final int compressedBytes;
  final int durationMs;
  final bool isSuccess;
  final String details;

  const ActivityEventData({
    required this.timestampIso,
    required this.operationType,
    required this.profileName,
    required this.archivePath,
    required this.totalFiles,
    required this.originalBytes,
    required this.compressedBytes,
    required this.durationMs,
    required this.isSuccess,
    required this.details,
  });

  factory ActivityEventData.fromJson(Map<String, dynamic> j) =>
      ActivityEventData(
        timestampIso: j['timestampIso'] as String? ?? '',
        operationType: j['operationType'] as String? ?? '',
        profileName: j['profileName'] as String? ?? '',
        archivePath: j['archivePath'] as String? ?? '',
        totalFiles: (j['totalFiles'] as num?)?.toInt() ?? 0,
        originalBytes: (j['originalBytes'] as num?)?.toInt() ?? 0,
        compressedBytes: (j['compressedBytes'] as num?)?.toInt() ?? 0,
        durationMs: (j['durationMs'] as num?)?.toInt() ?? 0,
        isSuccess: j['isSuccess'] as bool? ?? true,
        details: j['details'] as String? ?? '',
      );
}

class BackupStatsData {
  final int totalProtectedBytes;
  final int totalBackups;
  final String lastBackupIso;

  const BackupStatsData({
    this.totalProtectedBytes = 0,
    this.totalBackups = 0,
    this.lastBackupIso = 'Never',
  });

  factory BackupStatsData.fromJson(Map<String, dynamic> j) => BackupStatsData(
        totalProtectedBytes: (j['totalProtectedBytes'] as num?)?.toInt() ?? 0,
        totalBackups: (j['totalBackups'] as num?)?.toInt() ?? 0,
        lastBackupIso: j['lastBackupIso'] as String? ?? 'Never',
      );
}

class LevelEstimateData {
  final int level;
  final String name;
  final String codecName;
  final int estimatedCompressedBytes;
  final int minCompressedBytes;
  final int maxCompressedBytes;
  final int savedBytes;
  final double savedPercent;
  final double estimatedBackupSec;
  final double estimatedRestoreSec;
  final double estimatedThroughputMBs;
  final int estimatedRamMb;

  const LevelEstimateData({
    required this.level,
    required this.name,
    required this.codecName,
    required this.estimatedCompressedBytes,
    required this.minCompressedBytes,
    required this.maxCompressedBytes,
    required this.savedBytes,
    required this.savedPercent,
    required this.estimatedBackupSec,
    required this.estimatedRestoreSec,
    required this.estimatedThroughputMBs,
    required this.estimatedRamMb,
  });

  factory LevelEstimateData.fromJson(Map<String, dynamic> j) =>
      LevelEstimateData(
        level: (j['level'] as num?)?.toInt() ?? 0,
        name: j['name'] as String? ?? '',
        codecName: j['codecName'] as String? ?? '',
        estimatedCompressedBytes:
            (j['estimatedCompressedBytes'] as num?)?.toInt() ?? 0,
        minCompressedBytes: (j['minCompressedBytes'] as num?)?.toInt() ?? 0,
        maxCompressedBytes: (j['maxCompressedBytes'] as num?)?.toInt() ?? 0,
        savedBytes: (j['savedBytes'] as num?)?.toInt() ?? 0,
        savedPercent: (j['savedPercent'] as num?)?.toDouble() ?? 0.0,
        estimatedBackupSec:
            (j['estimatedBackupSec'] as num?)?.toDouble() ?? 0.0,
        estimatedRestoreSec:
            (j['estimatedRestoreSec'] as num?)?.toDouble() ?? 0.0,
        estimatedThroughputMBs:
            (j['estimatedThroughputMBs'] as num?)?.toDouble() ?? 0.0,
        estimatedRamMb: (j['estimatedRamMb'] as num?)?.toInt() ?? 0,
      );
}

class BackupEstimateData {
  final bool valid;
  final bool cancelled;
  final int totalFiles;
  final int totalFolders;
  final int totalOriginalBytes;
  final int deltaFiles;
  final int deltaOriginalBytes;
  final int unchangedSkippedFiles;
  final int unchangedSkippedBytes;
  final int textBytes;
  final int binaryBytes;
  final int generalBytes;
  final int mediaBytes;
  final double measuredSampleRatio;
  final int sampleFilesTested;
  final int activeCpuThreads;
  final int destFreeBytes;
  final bool destSpaceKnown;
  final int scanElapsedMs;
  final List<LevelEstimateData> levels;

  const BackupEstimateData({
    this.valid = false,
    this.cancelled = false,
    this.totalFiles = 0,
    this.totalFolders = 0,
    this.totalOriginalBytes = 0,
    this.deltaFiles = 0,
    this.deltaOriginalBytes = 0,
    this.unchangedSkippedFiles = 0,
    this.unchangedSkippedBytes = 0,
    this.textBytes = 0,
    this.binaryBytes = 0,
    this.generalBytes = 0,
    this.mediaBytes = 0,
    this.measuredSampleRatio = 1.0,
    this.sampleFilesTested = 0,
    this.activeCpuThreads = 1,
    this.destFreeBytes = 0,
    this.destSpaceKnown = false,
    this.scanElapsedMs = 0,
    this.levels = const [],
  });

  LevelEstimateData? levelFor(int lvl) {
    for (final l in levels) {
      if (l.level == lvl) return l;
    }
    return levels.isNotEmpty ? levels.last : null;
  }

  factory BackupEstimateData.fromJson(Map<String, dynamic> j) =>
      BackupEstimateData(
        valid: j['valid'] as bool? ?? false,
        cancelled: j['cancelled'] as bool? ?? false,
        totalFiles: (j['totalFiles'] as num?)?.toInt() ?? 0,
        totalFolders: (j['totalFolders'] as num?)?.toInt() ?? 0,
        totalOriginalBytes: (j['totalOriginalBytes'] as num?)?.toInt() ?? 0,
        deltaFiles: (j['deltaFiles'] as num?)?.toInt() ?? 0,
        deltaOriginalBytes: (j['deltaOriginalBytes'] as num?)?.toInt() ?? 0,
        unchangedSkippedFiles:
            (j['unchangedSkippedFiles'] as num?)?.toInt() ?? 0,
        unchangedSkippedBytes:
            (j['unchangedSkippedBytes'] as num?)?.toInt() ?? 0,
        textBytes: (j['textBytes'] as num?)?.toInt() ?? 0,
        binaryBytes: (j['binaryBytes'] as num?)?.toInt() ?? 0,
        generalBytes: (j['generalBytes'] as num?)?.toInt() ?? 0,
        mediaBytes: (j['mediaBytes'] as num?)?.toInt() ?? 0,
        measuredSampleRatio:
            (j['measuredSampleRatio'] as num?)?.toDouble() ?? 1.0,
        sampleFilesTested: (j['sampleFilesTested'] as num?)?.toInt() ?? 0,
        activeCpuThreads: (j['activeCpuThreads'] as num?)?.toInt() ?? 1,
        destFreeBytes: (j['destFreeBytes'] as num?)?.toInt() ?? 0,
        destSpaceKnown: j['destSpaceKnown'] as bool? ?? false,
        scanElapsedMs: (j['scanElapsedMs'] as num?)?.toInt() ?? 0,
        levels: (j['levels'] as List<dynamic>? ?? [])
            .map((e) => LevelEstimateData.fromJson(e as Map<String, dynamic>))
            .toList(),
      );
}

class ExtDataConfig {
  final String appName;
  final String appDisplayTitle;
  final String appVersion;
  final String shortVersion;
  final String buildDate;
  final String publisher;
  final String websiteUrl;
  final String downloadUrl;
  final String releaseNotesUrl;
  final String documentationUrl;
  final String githubUrl;
  final String supportEmail;
  final String supportPhone;
  final String communityUrl;
  final String notInstalledTitle;
  final String notInstalledMainInstruction;
  final String notInstalledMessage;
  final String downloadButtonLabel;
  final String notInstalledLaterButtonLabel;
  final String notInstalledFooterLinkLabel;
  final String copyright;
  final String loadedFromPath;

  const ExtDataConfig({
    this.appName = ExtDataDefaults.appName,
    this.appDisplayTitle = ExtDataDefaults.appDisplayTitle,
    this.appVersion = ExtDataDefaults.appVersion,
    this.shortVersion = ExtDataDefaults.shortVersion,
    this.buildDate = ExtDataDefaults.buildDate,
    this.publisher = ExtDataDefaults.publisher,
    this.websiteUrl = ExtDataDefaults.websiteUrl,
    this.downloadUrl = ExtDataDefaults.downloadUrl,
    this.releaseNotesUrl = ExtDataDefaults.releaseNotesUrl,
    this.documentationUrl = ExtDataDefaults.documentationUrl,
    this.githubUrl = ExtDataDefaults.githubUrl,
    this.supportEmail = ExtDataDefaults.supportEmail,
    this.supportPhone = ExtDataDefaults.supportPhone,
    this.communityUrl = ExtDataDefaults.communityUrl,
    this.notInstalledTitle = ExtDataDefaults.notInstalledTitle,
    this.notInstalledMainInstruction =
        ExtDataDefaults.notInstalledMainInstruction,
    this.notInstalledMessage = ExtDataDefaults.notInstalledMessage,
    this.downloadButtonLabel = ExtDataDefaults.downloadButtonLabel,
    this.notInstalledLaterButtonLabel =
        ExtDataDefaults.notInstalledLaterButtonLabel,
    this.notInstalledFooterLinkLabel =
        ExtDataDefaults.notInstalledFooterLinkLabel,
    this.copyright = ExtDataDefaults.copyright,
    this.loadedFromPath = 'built-in defaults',
  });

  factory ExtDataConfig.fromJson(Map<String, dynamic> j) {
    String pick(String key, String fallback) {
      final raw = j[key] as String?;
      return (raw != null && raw.trim().isNotEmpty) ? raw.trim() : fallback;
    }

    return ExtDataConfig(
      appName: pick('appName', ExtDataDefaults.appName),
      appDisplayTitle: pick('appDisplayTitle', ExtDataDefaults.appDisplayTitle),
      appVersion: pick('appVersion', ExtDataDefaults.appVersion),
      shortVersion: pick('shortVersion', ExtDataDefaults.shortVersion),
      buildDate: pick('buildDate', ExtDataDefaults.buildDate),
      publisher: pick('publisher', ExtDataDefaults.publisher),
      websiteUrl: pick('websiteUrl', ExtDataDefaults.websiteUrl),
      downloadUrl: pick('downloadUrl', ExtDataDefaults.downloadUrl),
      releaseNotesUrl: pick('releaseNotesUrl', ExtDataDefaults.releaseNotesUrl),
      documentationUrl:
          pick('documentationUrl', ExtDataDefaults.documentationUrl),
      githubUrl: pick('githubUrl', ExtDataDefaults.githubUrl),
      supportEmail: pick('supportEmail', ExtDataDefaults.supportEmail),
      supportPhone: (j['supportPhone'] as String? ?? '').trim(),
      communityUrl: (j['communityUrl'] as String? ?? '').trim(),
      notInstalledTitle:
          pick('notInstalledTitle', ExtDataDefaults.notInstalledTitle),
      notInstalledMainInstruction: pick('notInstalledMainInstruction',
          ExtDataDefaults.notInstalledMainInstruction),
      notInstalledMessage:
          pick('notInstalledMessage', ExtDataDefaults.notInstalledMessage),
      downloadButtonLabel:
          pick('downloadButtonLabel', ExtDataDefaults.downloadButtonLabel),
      notInstalledLaterButtonLabel: pick('notInstalledLaterButtonLabel',
          ExtDataDefaults.notInstalledLaterButtonLabel),
      notInstalledFooterLinkLabel: pick('notInstalledFooterLinkLabel',
          ExtDataDefaults.notInstalledFooterLinkLabel),
      copyright: pick('copyright', ExtDataDefaults.copyright),
      loadedFromPath: (j['loadedFromPath'] as String? ?? '').trim(),
    );
  }
}

class ToolActionResultData {
  final bool success;
  final bool usedElevation;
  final bool cancelled;
  final int exitCode;
  final String summary;
  final String outputPath;
  final String consoleOutput;
  final int bytesProcessed;
  final int itemsProcessed;
  final Map<String, dynamic> extra;

  const ToolActionResultData({
    this.success = false,
    this.usedElevation = false,
    this.cancelled = false,
    this.exitCode = 0,
    this.summary = '',
    this.outputPath = '',
    this.consoleOutput = '',
    this.bytesProcessed = 0,
    this.itemsProcessed = 0,
    this.extra = const {},
  });

  factory ToolActionResultData.fromJson(Map<String, dynamic> j) =>
      ToolActionResultData(
        success: j['success'] as bool? ?? false,
        usedElevation: j['usedElevation'] as bool? ?? false,
        cancelled: j['cancelled'] as bool? ?? false,
        exitCode: (j['exitCode'] as num?)?.toInt() ?? 0,
        summary: j['summary'] as String? ?? '',
        outputPath: j['outputPath'] as String? ?? '',
        consoleOutput: j['consoleOutput'] as String? ?? '',
        bytesProcessed: (j['bytesProcessed'] as num?)?.toInt() ?? 0,
        itemsProcessed: (j['itemsProcessed'] as num?)?.toInt() ?? 0,
        extra: (j['extra'] as Map<String, dynamic>?) ?? const {},
      );
}

class MountedImageData {
  final String id;
  final String driveLetter;
  final String archivePath;
  final String backingDir;
  final String mountedAtIso;
  final int fileCount;
  final int totalBytes;
  final bool isActiveInOs;

  const MountedImageData({
    required this.id,
    required this.driveLetter,
    required this.archivePath,
    required this.backingDir,
    required this.mountedAtIso,
    required this.fileCount,
    required this.totalBytes,
    required this.isActiveInOs,
  });

  factory MountedImageData.fromJson(Map<String, dynamic> j) => MountedImageData(
        id: j['id'] as String? ?? '',
        driveLetter: j['driveLetter'] as String? ?? '',
        archivePath: j['archivePath'] as String? ?? '',
        backingDir: j['backingDir'] as String? ?? '',
        mountedAtIso: j['mountedAtIso'] as String? ?? '',
        fileCount: (j['fileCount'] as num?)?.toInt() ?? 0,
        totalBytes: (j['totalBytes'] as num?)?.toInt() ?? 0,
        isActiveInOs: j['isActiveInOs'] as bool? ?? false,
      );
}

class ArchiveCatalogItemData {
  final String archivePath;
  final String fileName;
  final String formatLabel;
  final int fileSize;
  final int modifiedEpoch;
  final String modifiedIso;
  final bool isEncrypted;
  final bool isSealed;
  final bool isChainParent;
  final String profileName;

  const ArchiveCatalogItemData({
    required this.archivePath,
    required this.fileName,
    required this.formatLabel,
    required this.fileSize,
    required this.modifiedEpoch,
    required this.modifiedIso,
    required this.isEncrypted,
    required this.isSealed,
    required this.isChainParent,
    required this.profileName,
  });

  factory ArchiveCatalogItemData.fromJson(Map<String, dynamic> j) =>
      ArchiveCatalogItemData(
        archivePath: j['archivePath'] as String? ?? '',
        fileName: j['fileName'] as String? ?? '',
        formatLabel: j['formatLabel'] as String? ?? '',
        fileSize: (j['fileSize'] as num?)?.toInt() ?? 0,
        modifiedEpoch: (j['modifiedEpoch'] as num?)?.toInt() ?? 0,
        modifiedIso: j['modifiedIso'] as String? ?? '',
        isEncrypted: j['isEncrypted'] as bool? ?? false,
        isSealed: j['isSealed'] as bool? ?? false,
        isChainParent: j['isChainParent'] as bool? ?? false,
        profileName: j['profileName'] as String? ?? '',
      );
}

class BootEntryData {
  final String identifier;
  final String description;
  final String device;
  final String path;
  final bool isCurrent;
  final bool isPreserveRecovery;

  const BootEntryData({
    required this.identifier,
    required this.description,
    required this.device,
    required this.path,
    required this.isCurrent,
    required this.isPreserveRecovery,
  });

  factory BootEntryData.fromJson(Map<String, dynamic> j) => BootEntryData(
        identifier: j['identifier'] as String? ?? '',
        description: j['description'] as String? ?? '',
        device: j['device'] as String? ?? '',
        path: j['path'] as String? ?? '',
        isCurrent: j['isCurrent'] as bool? ?? false,
        isPreserveRecovery: j['isPreserveRecovery'] as bool? ?? false,
      );
}

class BootMenuStatusData {
  final bool isElevated;
  final bool querySucceeded;
  final bool winreAvailable;
  final String winreLocation;
  final List<BootEntryData> entries;
  final String rawOutput;

  const BootMenuStatusData({
    this.isElevated = false,
    this.querySucceeded = false,
    this.winreAvailable = false,
    this.winreLocation = '',
    this.entries = const [],
    this.rawOutput = '',
  });

  factory BootMenuStatusData.fromJson(Map<String, dynamic> j) =>
      BootMenuStatusData(
        isElevated: j['isElevated'] as bool? ?? false,
        querySucceeded: j['querySucceeded'] as bool? ?? false,
        winreAvailable: j['winreAvailable'] as bool? ?? false,
        winreLocation: j['winreLocation'] as String? ?? '',
        entries: (j['entries'] as List<dynamic>? ?? [])
            .map((e) => BootEntryData.fromJson(e as Map<String, dynamic>))
            .toList(),
        rawOutput: j['rawOutput'] as String? ?? '',
      );
}

class PhysicalDiskData {
  final int diskNumber;
  final String friendlyName;
  final String partitionStyle;
  final String busType;
  final int sizeBytes;
  final String healthStatus;
  final bool isBoot;
  final bool isSystem;
  final bool isReadOnly;

  const PhysicalDiskData({
    required this.diskNumber,
    required this.friendlyName,
    required this.partitionStyle,
    required this.busType,
    required this.sizeBytes,
    required this.healthStatus,
    required this.isBoot,
    required this.isSystem,
    required this.isReadOnly,
  });

  factory PhysicalDiskData.fromJson(Map<String, dynamic> j) => PhysicalDiskData(
        diskNumber: (j['diskNumber'] as num?)?.toInt() ?? 0,
        friendlyName: j['friendlyName'] as String? ?? '',
        partitionStyle: j['partitionStyle'] as String? ?? '',
        busType: j['busType'] as String? ?? '',
        sizeBytes: (j['sizeBytes'] as num?)?.toInt() ?? 0,
        healthStatus: j['healthStatus'] as String? ?? '',
        isBoot: j['isBoot'] as bool? ?? false,
        isSystem: j['isSystem'] as bool? ?? false,
        isReadOnly: j['isReadOnly'] as bool? ?? false,
      );
}

class MbrPartitionEntryData {
  final int slot;
  final bool bootable;
  final int partitionType;
  final int startLba;
  final int sectorCount;
  final int sizeBytes;

  const MbrPartitionEntryData({
    required this.slot,
    required this.bootable,
    required this.partitionType,
    required this.startLba,
    required this.sectorCount,
    required this.sizeBytes,
  });

  factory MbrPartitionEntryData.fromJson(Map<String, dynamic> j) =>
      MbrPartitionEntryData(
        slot: (j['slot'] as num?)?.toInt() ?? 0,
        bootable: j['bootable'] as bool? ?? false,
        partitionType: (j['partitionType'] as num?)?.toInt() ?? 0,
        startLba: (j['startLba'] as num?)?.toInt() ?? 0,
        sectorCount: (j['sectorCount'] as num?)?.toInt() ?? 0,
        sizeBytes: (j['sizeBytes'] as num?)?.toInt() ?? 0,
      );
}

class MbrInspectData {
  final bool success;
  final int diskNumber;
  final bool validSignature;
  final int bootSignature;
  final bool isGptProtective;
  final String message;
  final List<MbrPartitionEntryData> partitions;

  const MbrInspectData({
    this.success = false,
    this.diskNumber = 0,
    this.validSignature = false,
    this.bootSignature = 0,
    this.isGptProtective = false,
    this.message = '',
    this.partitions = const [],
  });

  factory MbrInspectData.fromJson(Map<String, dynamic> j) => MbrInspectData(
        success: j['success'] as bool? ?? false,
        diskNumber: (j['diskNumber'] as num?)?.toInt() ?? 0,
        validSignature: j['validSignature'] as bool? ?? false,
        bootSignature: (j['bootSignature'] as num?)?.toInt() ?? 0,
        isGptProtective: j['isGptProtective'] as bool? ?? false,
        message: j['message'] as String? ?? '',
        partitions: (j['partitions'] as List<dynamic>? ?? [])
            .map((e) => MbrPartitionEntryData.fromJson(e as Map<String, dynamic>))
            .toList(),
      );
}

class DiskMbrReportData {
  final bool isElevated;
  final List<PhysicalDiskData> disks;
  final MbrInspectData? mbr;

  const DiskMbrReportData({
    this.isElevated = false,
    this.disks = const [],
    this.mbr,
  });

  factory DiskMbrReportData.fromJson(Map<String, dynamic> j) =>
      DiskMbrReportData(
        isElevated: j['isElevated'] as bool? ?? false,
        disks: (j['disks'] as List<dynamic>? ?? [])
            .map((e) => PhysicalDiskData.fromJson(e as Map<String, dynamic>))
            .toList(),
        mbr: j['mbr'] is Map<String, dynamic>
            ? MbrInspectData.fromJson(j['mbr'] as Map<String, dynamic>)
            : null,
      );
}

class ServiceHealthData {
  final String serviceName;
  final String displayName;
  final String state;
  final String startType;
  final bool running;

  const ServiceHealthData({
    this.serviceName = '',
    this.displayName = '',
    this.state = '',
    this.startType = '',
    this.running = false,
  });

  factory ServiceHealthData.fromJson(Map<String, dynamic> j) =>
      ServiceHealthData(
        serviceName: j['serviceName'] as String? ?? '',
        displayName: j['displayName'] as String? ?? '',
        state: j['state'] as String? ?? '',
        startType: j['startType'] as String? ?? '',
        running: j['running'] as bool? ?? false,
      );
}

class VssWriterData {
  final String writerName;
  final String writerId;
  final String state;
  final String lastError;
  final bool healthy;

  const VssWriterData({
    required this.writerName,
    required this.writerId,
    required this.state,
    required this.lastError,
    required this.healthy,
  });

  factory VssWriterData.fromJson(Map<String, dynamic> j) => VssWriterData(
        writerName: j['writerName'] as String? ?? '',
        writerId: j['writerId'] as String? ?? '',
        state: j['state'] as String? ?? '',
        lastError: j['lastError'] as String? ?? '',
        healthy: j['healthy'] as bool? ?? false,
      );
}

class VssDiagnosticData {
  final bool isElevated;
  final bool writersQueried;
  final List<ServiceHealthData> services;
  final List<VssWriterData> writers;
  final String rawOutput;

  const VssDiagnosticData({
    this.isElevated = false,
    this.writersQueried = false,
    this.services = const [],
    this.writers = const [],
    this.rawOutput = '',
  });

  factory VssDiagnosticData.fromJson(Map<String, dynamic> j) =>
      VssDiagnosticData(
        isElevated: j['isElevated'] as bool? ?? false,
        writersQueried: j['writersQueried'] as bool? ?? false,
        services: (j['services'] as List<dynamic>? ?? [])
            .map((e) => ServiceHealthData.fromJson(e as Map<String, dynamic>))
            .toList(),
        writers: (j['writers'] as List<dynamic>? ?? [])
            .map((e) => VssWriterData.fromJson(e as Map<String, dynamic>))
            .toList(),
        rawOutput: j['rawOutput'] as String? ?? '',
      );
}

class WmiDiagnosticData {
  final bool isElevated;
  final bool serviceRunning;
  final bool repositoryConsistent;
  final bool verifyAccessDenied;
  final bool cimQueryOk;
  final ServiceHealthData service;
  final String osCaption;
  final String rawOutput;

  const WmiDiagnosticData({
    this.isElevated = false,
    this.serviceRunning = false,
    this.repositoryConsistent = false,
    this.verifyAccessDenied = false,
    this.cimQueryOk = false,
    this.service = const ServiceHealthData(),
    this.osCaption = '',
    this.rawOutput = '',
  });

  factory WmiDiagnosticData.fromJson(Map<String, dynamic> j) =>
      WmiDiagnosticData(
        isElevated: j['isElevated'] as bool? ?? false,
        serviceRunning: j['serviceRunning'] as bool? ?? false,
        repositoryConsistent: j['repositoryConsistent'] as bool? ?? false,
        verifyAccessDenied: j['verifyAccessDenied'] as bool? ?? false,
        cimQueryOk: j['cimQueryOk'] as bool? ?? false,
        service: j['service'] is Map<String, dynamic>
            ? ServiceHealthData.fromJson(j['service'] as Map<String, dynamic>)
            : const ServiceHealthData(),
        osCaption: j['osCaption'] as String? ?? '',
        rawOutput: j['rawOutput'] as String? ?? '',
      );
}

class NetAdapterData {
  final String name;
  final String ipAddress;
  final bool isLoopback;

  const NetAdapterData({
    required this.name,
    required this.ipAddress,
    required this.isLoopback,
  });

  factory NetAdapterData.fromJson(Map<String, dynamic> j) => NetAdapterData(
        name: j['name'] as String? ?? '',
        ipAddress: j['ipAddress'] as String? ?? '',
        isLoopback: j['isLoopback'] as bool? ?? false,
      );
}

class PxeServerStatusData {
  final bool running;
  final String bindIp;
  final int tftpPort;
  final int dhcpPort;
  final bool proxyDhcpEnabled;
  final String bootRootDir;
  final String bootFileName;
  final int tftpRequests;
  final int dhcpOffers;
  final int bytesServed;
  final String lastClientIp;
  final String lastRequestedFile;
  final String lastError;
  final List<String> recentLogs;

  const PxeServerStatusData({
    this.running = false,
    this.bindIp = '0.0.0.0',
    this.tftpPort = 69,
    this.dhcpPort = 4011,
    this.proxyDhcpEnabled = true,
    this.bootRootDir = '',
    this.bootFileName = r'boot\x64\wdsmgfw.efi',
    this.tftpRequests = 0,
    this.dhcpOffers = 0,
    this.bytesServed = 0,
    this.lastClientIp = '',
    this.lastRequestedFile = '',
    this.lastError = '',
    this.recentLogs = const [],
  });

  factory PxeServerStatusData.fromJson(Map<String, dynamic> j) =>
      PxeServerStatusData(
        running: j['running'] as bool? ?? false,
        bindIp: j['bindIp'] as String? ?? '0.0.0.0',
        tftpPort: (j['tftpPort'] as num?)?.toInt() ?? 69,
        dhcpPort: (j['dhcpPort'] as num?)?.toInt() ?? 4011,
        proxyDhcpEnabled: j['proxyDhcpEnabled'] as bool? ?? true,
        bootRootDir: j['bootRootDir'] as String? ?? '',
        bootFileName: j['bootFileName'] as String? ?? r'boot\x64\wdsmgfw.efi',
        tftpRequests: (j['tftpRequests'] as num?)?.toInt() ?? 0,
        dhcpOffers: (j['dhcpOffers'] as num?)?.toInt() ?? 0,
        bytesServed: (j['bytesServed'] as num?)?.toInt() ?? 0,
        lastClientIp: j['lastClientIp'] as String? ?? '',
        lastRequestedFile: j['lastRequestedFile'] as String? ?? '',
        lastError: j['lastError'] as String? ?? '',
        recentLogs: (j['recentLogs'] as List<dynamic>? ?? [])
            .map((e) => e.toString())
            .toList(),
      );
}

class WipeProgressData {
  final bool isRunning;
  final bool cancelRequested;
  final double percent;
  final int bytesDone;
  final int bytesTotal;
  final double speedMBs;
  final String operationName;
  final String statusMessage;

  const WipeProgressData({
    this.isRunning = false,
    this.cancelRequested = false,
    this.percent = 0.0,
    this.bytesDone = 0,
    this.bytesTotal = 0,
    this.speedMBs = 0.0,
    this.operationName = '',
    this.statusMessage = '',
  });

  factory WipeProgressData.fromJson(Map<String, dynamic> j) =>
      WipeProgressData(
        isRunning: j['isRunning'] as bool? ?? false,
        cancelRequested: j['cancelRequested'] as bool? ?? false,
        percent: (j['percent'] as num?)?.toDouble() ?? 0.0,
        bytesDone: (j['bytesDone'] as num?)?.toInt() ?? 0,
        bytesTotal: (j['bytesTotal'] as num?)?.toInt() ?? 0,
        speedMBs: (j['speedMBs'] as num?)?.toDouble() ?? 0.0,
        operationName: j['operationName'] as String? ?? '',
        statusMessage: j['statusMessage'] as String? ?? '',
      );
}

class CombinedLogsData {
  final String toolLog;
  final String diagnosticsLog;
  final int activityCount;
  final String logsDir;

  const CombinedLogsData({
    this.toolLog = '',
    this.diagnosticsLog = '',
    this.activityCount = 0,
    this.logsDir = 'logs',
  });

  factory CombinedLogsData.fromJson(Map<String, dynamic> j) =>
      CombinedLogsData(
        toolLog: j['toolLog'] as String? ?? '',
        diagnosticsLog: j['diagnosticsLog'] as String? ?? '',
        activityCount: (j['activityCount'] as num?)?.toInt() ?? 0,
        logsDir: j['logsDir'] as String? ?? 'logs',
      );
}

// =============================================================================
// System / Disk / Partition Block-Level Imaging Models (PDSYS01 + Live VSS)
// =============================================================================
class SystemPartitionData {
  final int diskNumber;
  final int partitionNumber;
  final String driveLetter;
  final String volumeLabel;
  final String fileSystem;
  final String gptTypeGuid;
  final String partitionGuid;
  final String volumeGuidPath;
  final String role;
  final int offsetBytes;
  final int sizeBytes;
  final int usedBytes;
  final bool isBoot;
  final bool isSystem;
  final bool isHidden;
  final bool isActive;

  const SystemPartitionData({
    this.diskNumber = 0,
    this.partitionNumber = 0,
    this.driveLetter = '',
    this.volumeLabel = '',
    this.fileSystem = '',
    this.gptTypeGuid = '',
    this.partitionGuid = '',
    this.volumeGuidPath = '',
    this.role = 'Data',
    this.offsetBytes = 0,
    this.sizeBytes = 0,
    this.usedBytes = 0,
    this.isBoot = false,
    this.isSystem = false,
    this.isHidden = false,
    this.isActive = false,
  });

  factory SystemPartitionData.fromJson(Map<String, dynamic> j) =>
      SystemPartitionData(
        diskNumber: (j['diskNumber'] as num?)?.toInt() ?? 0,
        partitionNumber: (j['partitionNumber'] as num?)?.toInt() ?? 0,
        driveLetter: j['driveLetter'] as String? ?? '',
        volumeLabel: j['volumeLabel'] as String? ?? '',
        fileSystem: j['fileSystem'] as String? ?? '',
        gptTypeGuid: j['gptTypeGuid'] as String? ?? '',
        partitionGuid: j['partitionGuid'] as String? ?? '',
        volumeGuidPath: j['volumeGuidPath'] as String? ?? '',
        role: j['role'] as String? ?? 'Data',
        offsetBytes: (j['offsetBytes'] as num?)?.toInt() ?? 0,
        sizeBytes: (j['sizeBytes'] as num?)?.toInt() ?? 0,
        usedBytes: (j['usedBytes'] as num?)?.toInt() ?? 0,
        isBoot: j['isBoot'] as bool? ?? false,
        isSystem: j['isSystem'] as bool? ?? false,
        isHidden: j['isHidden'] as bool? ?? false,
        isActive: j['isActive'] as bool? ?? false,
      );

  String get displayName {
    final letter = driveLetter.isNotEmpty ? '$driveLetter ' : '';
    final label = volumeLabel.isNotEmpty ? volumeLabel : role;
    final fs = fileSystem.isNotEmpty ? ' ($fileSystem)' : '';
    return '$letter$label$fs';
  }
}

class SystemDiskData {
  final int diskNumber;
  final String friendlyName;
  final String busType;
  final String partitionStyle;
  final String diskGuid;
  final int mbrSignature;
  final int sectorSize;
  final int sizeBytes;
  final bool isSystemDisk;
  final bool isBootDisk;
  final bool isReadOnly;
  final List<SystemPartitionData> partitions;

  const SystemDiskData({
    this.diskNumber = 0,
    this.friendlyName = '',
    this.busType = '',
    this.partitionStyle = 'GPT',
    this.diskGuid = '',
    this.mbrSignature = 0,
    this.sectorSize = 512,
    this.sizeBytes = 0,
    this.isSystemDisk = false,
    this.isBootDisk = false,
    this.isReadOnly = false,
    this.partitions = const [],
  });

  factory SystemDiskData.fromJson(Map<String, dynamic> j) => SystemDiskData(
        diskNumber: (j['diskNumber'] as num?)?.toInt() ?? 0,
        friendlyName: j['friendlyName'] as String? ?? '',
        busType: j['busType'] as String? ?? '',
        partitionStyle: j['partitionStyle'] as String? ?? 'GPT',
        diskGuid: j['diskGuid'] as String? ?? '',
        mbrSignature: (j['mbrSignature'] as num?)?.toInt() ?? 0,
        sectorSize: (j['sectorSize'] as num?)?.toInt() ?? 512,
        sizeBytes: (j['sizeBytes'] as num?)?.toInt() ?? 0,
        isSystemDisk: j['isSystemDisk'] as bool? ?? false,
        isBootDisk: j['isBootDisk'] as bool? ?? false,
        isReadOnly: j['isReadOnly'] as bool? ?? false,
        partitions: (j['partitions'] as List<dynamic>? ?? [])
            .map((e) =>
                SystemPartitionData.fromJson(e as Map<String, dynamic>))
            .toList(),
      );
}

class SystemBackupPlanData {
  final bool success;
  final bool isWinPE;
  final bool isElevated;
  final String errorMessage;
  final String osCaption;
  final String osVersion;
  final SystemDiskData osDisk;
  final List<SystemPartitionData> systemPartitions;
  final int totalRawBytes;
  final int estimatedUsedBytes;

  const SystemBackupPlanData({
    this.success = false,
    this.isWinPE = false,
    this.isElevated = false,
    this.errorMessage = '',
    this.osCaption = '',
    this.osVersion = '',
    this.osDisk = const SystemDiskData(),
    this.systemPartitions = const [],
    this.totalRawBytes = 0,
    this.estimatedUsedBytes = 0,
  });

  factory SystemBackupPlanData.fromJson(Map<String, dynamic> j) =>
      SystemBackupPlanData(
        success: j['success'] as bool? ?? false,
        isWinPE: j['isWinPE'] as bool? ?? false,
        isElevated: j['isElevated'] as bool? ?? false,
        errorMessage: j['errorMessage'] as String? ?? '',
        osCaption: j['osCaption'] as String? ?? '',
        osVersion: j['osVersion'] as String? ?? '',
        osDisk: j['osDisk'] is Map<String, dynamic>
            ? SystemDiskData.fromJson(j['osDisk'] as Map<String, dynamic>)
            : const SystemDiskData(),
        systemPartitions: (j['systemPartitions'] as List<dynamic>? ?? [])
            .map((e) =>
                SystemPartitionData.fromJson(e as Map<String, dynamic>))
            .toList(),
        totalRawBytes: (j['totalRawBytes'] as num?)?.toInt() ?? 0,
        estimatedUsedBytes: (j['estimatedUsedBytes'] as num?)?.toInt() ?? 0,
      );
}

class SystemImageManifestData {
  final bool success;
  final bool isSystemImage;
  final bool isEncrypted;
  final bool requiresPassword;
  final bool hasVssSnapshot;
  final String errorMessage;
  final String backupId;
  final String profileName;
  final String backupMode;
  final String timestampIso;
  final String osCaption;
  final String sourceDiskStyle;
  final int sourceDiskNumber;
  final int sourceDiskSizeBytes;
  final int sectorSize;
  final int compressionLevel;
  final int blockSize;
  final int blockCount;
  final int totalRawBytes;
  final int totalStoredBytes;
  final int skippedZeroBytes;
  final List<SystemPartitionData> partitions;

  const SystemImageManifestData({
    this.success = false,
    this.isSystemImage = false,
    this.isEncrypted = false,
    this.requiresPassword = false,
    this.hasVssSnapshot = false,
    this.errorMessage = '',
    this.backupId = '',
    this.profileName = '',
    this.backupMode = 'system',
    this.timestampIso = '',
    this.osCaption = '',
    this.sourceDiskStyle = 'GPT',
    this.sourceDiskNumber = 0,
    this.sourceDiskSizeBytes = 0,
    this.sectorSize = 512,
    this.compressionLevel = 2,
    this.blockSize = 1048576,
    this.blockCount = 0,
    this.totalRawBytes = 0,
    this.totalStoredBytes = 0,
    this.skippedZeroBytes = 0,
    this.partitions = const [],
  });

  factory SystemImageManifestData.fromJson(Map<String, dynamic> j) =>
      SystemImageManifestData(
        success: j['success'] as bool? ?? false,
        isSystemImage: j['isSystemImage'] as bool? ?? false,
        isEncrypted: j['isEncrypted'] as bool? ?? false,
        requiresPassword: j['requiresPassword'] as bool? ?? false,
        hasVssSnapshot: j['hasVssSnapshot'] as bool? ?? false,
        errorMessage: j['errorMessage'] as String? ?? '',
        backupId: j['backupId'] as String? ?? '',
        profileName: j['profileName'] as String? ?? '',
        backupMode: j['backupMode'] as String? ?? 'system',
        timestampIso: j['timestampIso'] as String? ?? '',
        osCaption: j['osCaption'] as String? ?? '',
        sourceDiskStyle: j['sourceDiskStyle'] as String? ?? 'GPT',
        sourceDiskNumber: (j['sourceDiskNumber'] as num?)?.toInt() ?? 0,
        sourceDiskSizeBytes: (j['sourceDiskSizeBytes'] as num?)?.toInt() ?? 0,
        sectorSize: (j['sectorSize'] as num?)?.toInt() ?? 512,
        compressionLevel: (j['compressionLevel'] as num?)?.toInt() ?? 2,
        blockSize: (j['blockSize'] as num?)?.toInt() ?? 1048576,
        blockCount: (j['blockCount'] as num?)?.toInt() ?? 0,
        totalRawBytes: (j['totalRawBytes'] as num?)?.toInt() ?? 0,
        totalStoredBytes: (j['totalStoredBytes'] as num?)?.toInt() ?? 0,
        skippedZeroBytes: (j['skippedZeroBytes'] as num?)?.toInt() ?? 0,
        partitions: (j['partitions'] as List<dynamic>? ?? [])
            .map((e) =>
                SystemPartitionData.fromJson(e as Map<String, dynamic>))
            .toList(),
      );
}

class SystemImageProgressData {
  final bool isRunning;
  final bool isFinished;
  final bool isSuccess;
  final bool cancelRequested;
  final double percent;
  final int bytesRead;
  final int bytesWritten;
  final int totalBytes;
  final int skippedZeroBytes;
  final double speedMBs;
  final int blocksDone;
  final int blocksTotal;
  final String operationName;
  final String statusMessage;
  final String errorMessage;
  final String outputPath;

  const SystemImageProgressData({
    this.isRunning = false,
    this.isFinished = false,
    this.isSuccess = false,
    this.cancelRequested = false,
    this.percent = 0.0,
    this.bytesRead = 0,
    this.bytesWritten = 0,
    this.totalBytes = 0,
    this.skippedZeroBytes = 0,
    this.speedMBs = 0.0,
    this.blocksDone = 0,
    this.blocksTotal = 0,
    this.operationName = '',
    this.statusMessage = '',
    this.errorMessage = '',
    this.outputPath = '',
  });

  factory SystemImageProgressData.fromJson(Map<String, dynamic> j) =>
      SystemImageProgressData(
        isRunning: j['isRunning'] as bool? ?? false,
        isFinished: j['isFinished'] as bool? ?? false,
        isSuccess: j['isSuccess'] as bool? ?? false,
        cancelRequested: j['cancelRequested'] as bool? ?? false,
        percent: (j['percent'] as num?)?.toDouble() ?? 0.0,
        bytesRead: (j['bytesRead'] as num?)?.toInt() ?? 0,
        bytesWritten: (j['bytesWritten'] as num?)?.toInt() ?? 0,
        totalBytes: (j['totalBytes'] as num?)?.toInt() ?? 0,
        skippedZeroBytes: (j['skippedZeroBytes'] as num?)?.toInt() ?? 0,
        speedMBs: (j['speedMBs'] as num?)?.toDouble() ?? 0.0,
        blocksDone: (j['blocksDone'] as num?)?.toInt() ?? 0,
        blocksTotal: (j['blocksTotal'] as num?)?.toInt() ?? 0,
        operationName: j['operationName'] as String? ?? '',
        statusMessage: j['statusMessage'] as String? ?? '',
        errorMessage: j['errorMessage'] as String? ?? '',
        outputPath: j['outputPath'] as String? ?? '',
      );
}

class SystemImageVerifyData {
  final bool success;
  final bool isEncrypted;
  final bool wrongPassword;
  final int totalBlocks;
  final int verifiedBlocks;
  final int zeroBlocks;
  final int corruptedBlocks;
  final int totalRawBytes;
  final String summaryMessage;
  final SystemImageManifestData manifest;

  const SystemImageVerifyData({
    this.success = false,
    this.isEncrypted = false,
    this.wrongPassword = false,
    this.totalBlocks = 0,
    this.verifiedBlocks = 0,
    this.zeroBlocks = 0,
    this.corruptedBlocks = 0,
    this.totalRawBytes = 0,
    this.summaryMessage = '',
    this.manifest = const SystemImageManifestData(),
  });

  factory SystemImageVerifyData.fromJson(Map<String, dynamic> j) =>
      SystemImageVerifyData(
        success: j['success'] as bool? ?? false,
        isEncrypted: j['isEncrypted'] as bool? ?? false,
        wrongPassword: j['wrongPassword'] as bool? ?? false,
        totalBlocks: (j['totalBlocks'] as num?)?.toInt() ?? 0,
        verifiedBlocks: (j['verifiedBlocks'] as num?)?.toInt() ?? 0,
        zeroBlocks: (j['zeroBlocks'] as num?)?.toInt() ?? 0,
        corruptedBlocks: (j['corruptedBlocks'] as num?)?.toInt() ?? 0,
        totalRawBytes: (j['totalRawBytes'] as num?)?.toInt() ?? 0,
        summaryMessage: j['summaryMessage'] as String? ?? '',
        manifest: j['manifest'] is Map<String, dynamic>
            ? SystemImageManifestData.fromJson(
                j['manifest'] as Map<String, dynamic>)
            : const SystemImageManifestData(),
      );
}
