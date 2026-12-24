import 'dart:convert';
import 'dart:io';

import '../models/engine_models.dart';

class PendingUpdateManifest {
  final String version;
  final String assetName;
  final String filePath;
  final String releaseUrl;
  final String downloadedAtIso;

  const PendingUpdateManifest({
    required this.version,
    required this.assetName,
    required this.filePath,
    required this.releaseUrl,
    required this.downloadedAtIso,
  });

  Map<String, dynamic> toJson() => {
        'version': version,
        'assetName': assetName,
        'filePath': filePath,
        'releaseUrl': releaseUrl,
        'downloadedAtIso': downloadedAtIso,
      };

  static PendingUpdateManifest? fromJson(Map<String, dynamic> j) {
    final version = (j['version'] as String? ?? '').trim();
    final assetName = (j['assetName'] as String? ?? '').trim();
    final filePath = (j['filePath'] as String? ?? '').trim();
    if (version.isEmpty || filePath.isEmpty) return null;
    return PendingUpdateManifest(
      version: version,
      assetName: assetName,
      filePath: filePath,
      releaseUrl: (j['releaseUrl'] as String? ?? '').trim(),
      downloadedAtIso: (j['downloadedAtIso'] as String? ?? '').trim(),
    );
  }
}

class GitHubUpdater {
  static const String defaultRepo = 'mohit0129/Preserve-Data-Studio';

  static String extractOwnerRepo(String githubUrl) {
    final cleaned = githubUrl.trim();
    if (cleaned.isEmpty) return defaultRepo;
    final uri = Uri.tryParse(cleaned);
    if (uri != null &&
        uri.host.toLowerCase().contains('github.com') &&
        uri.pathSegments.length >= 2) {
      final owner = uri.pathSegments[0].trim();
      var repo = uri.pathSegments[1].trim();
      if (repo.endsWith('.git')) {
        repo = repo.substring(0, repo.length - 4);
      }
      if (owner.isNotEmpty && repo.isNotEmpty) {
        return '$owner/$repo';
      }
    }
    return defaultRepo;
  }

  static String channelDisplayName(int channel) {
    switch (channel) {
      case 1:
        return 'Fast Ring Beta Channel';
      case 2:
        return 'Long-Term Support (LTS)';
      case 0:
      default:
        return 'Enterprise Stable Channel';
    }
  }

  static List<int> _parseSemver(String raw) {
    final match = RegExp(r'(\d+)(?:\.(\d+))?(?:\.(\d+))?').firstMatch(raw);
    if (match == null) return const [0, 0, 0];
    return [
      int.tryParse(match.group(1) ?? '0') ?? 0,
      int.tryParse(match.group(2) ?? '0') ?? 0,
      int.tryParse(match.group(3) ?? '0') ?? 0,
    ];
  }

  /// Returns > 0 if [remoteVersion] is newer than [currentVersion].
  static int compareVersions(String remoteVersion, String currentVersion) {
    final r = _parseSemver(remoteVersion);
    final c = _parseSemver(currentVersion);
    for (var i = 0; i < 3; i++) {
      if (r[i] != c[i]) return r[i] - c[i];
    }
    return 0;
  }

  static Directory getUpdatesDirectory() {
    final localAppData = Platform.environment['LOCALAPPDATA'];
    final base = (localAppData != null && localAppData.trim().isNotEmpty)
        ? '$localAppData\\PreserveDataStudio\\updates'
        : '${Directory.systemTemp.path}\\PreserveDataStudio\\updates';
    return Directory(base);
  }

  static File _pendingManifestFile() =>
      File('${getUpdatesDirectory().path}\\pending_update.json');

  static PendingUpdateManifest? loadPendingUpdate(String currentVersion) {
    try {
      final f = _pendingManifestFile();
      if (!f.existsSync()) return null;
      final data = jsonDecode(f.readAsStringSync());
      if (data is! Map<String, dynamic>) return null;
      final manifest = PendingUpdateManifest.fromJson(data);
      if (manifest == null) return null;
      if (!File(manifest.filePath).existsSync()) {
        f.deleteSync();
        return null;
      }
      if (compareVersions(manifest.version, currentVersion) <= 0) {
        f.deleteSync();
        return null;
      }
      return manifest;
    } catch (_) {
      return null;
    }
  }

  static Map<String, dynamic>? selectWindowsAsset(List<dynamic> assets) {
    Map<String, dynamic>? bestZip;
    Map<String, dynamic>? bestExe;
    Map<String, dynamic>? fallbackZip;

    for (final item in assets) {
      if (item is! Map<String, dynamic>) continue;
      final name = (item['name'] as String? ?? '').toLowerCase();
      final url = (item['browser_download_url'] as String? ?? '').trim();
      if (url.isEmpty) continue;

      if (name.endsWith('.zip')) {
        if (name.contains('win') || name.contains('x64')) {
          bestZip ??= item;
        } else {
          fallbackZip ??= item;
        }
      } else if (name.endsWith('.exe')) {
        bestExe ??= item;
      }
    }
    return bestZip ?? bestExe ?? fallbackZip;
  }

  static Future<UpdateInfoData> checkLatestRelease({
    required String githubUrl,
    required String currentVersion,
    required String currentShortVersion,
    required String currentBuildDate,
    required int channel,
  }) async {
    final repo = extractOwnerRepo(githubUrl);
    final channelName = channelDisplayName(channel);
    final endpoint = channel == 1
        ? 'https://api.github.com/repos/$repo/releases?per_page=5'
        : 'https://api.github.com/repos/$repo/releases/latest';

    HttpClient? client;
    try {
      client = HttpClient()..connectionTimeout = const Duration(seconds: 12);
      final req = await client.getUrl(Uri.parse(endpoint));
      req.headers.set(HttpHeaders.acceptHeader, 'application/vnd.github+json');
      req.headers.set(
          HttpHeaders.userAgentHeader, 'PreserveDataStudio-Updater/1.0');
      final res = await req.close().timeout(const Duration(seconds: 15));
      final body = await utf8.decoder.bind(res).join();

      if (res.statusCode == 404) {
        return UpdateInfoData(
          isUpToDate: true,
          currentVersion: currentVersion,
          latestVersion: currentVersion,
          shortVersion: currentShortVersion,
          buildDate: currentBuildDate,
          channelName: channelName,
          releaseNotes:
              'No published releases found yet on GitHub ($repo). You are running the latest local build.',
          releaseUrl: 'https://github.com/$repo/releases',
        );
      }

      if (res.statusCode < 200 || res.statusCode >= 300) {
        return UpdateInfoData(
          isUpToDate: true,
          currentVersion: currentVersion,
          latestVersion: currentVersion,
          shortVersion: currentShortVersion,
          buildDate: currentBuildDate,
          channelName: channelName,
          releaseUrl: 'https://github.com/$repo/releases',
          checkError:
              'GitHub API returned HTTP ${res.statusCode}. Try again later.',
        );
      }

      final decoded = jsonDecode(body);
      Map<String, dynamic>? release;
      if (decoded is Map<String, dynamic>) {
        release = decoded;
      } else if (decoded is List && decoded.isNotEmpty) {
        for (final entry in decoded) {
          if (entry is Map<String, dynamic> &&
              (entry['draft'] as bool? ?? false) == false) {
            release = entry;
            break;
          }
        }
      }

      if (release == null) {
        return UpdateInfoData(
          isUpToDate: true,
          currentVersion: currentVersion,
          latestVersion: currentVersion,
          shortVersion: currentShortVersion,
          buildDate: currentBuildDate,
          channelName: channelName,
          releaseNotes: 'No published releases available yet on GitHub.',
          releaseUrl: 'https://github.com/$repo/releases',
        );
      }

      final tagName = (release['tag_name'] as String? ?? '').trim();
      final releaseName = (release['name'] as String? ?? tagName).trim();
      final notes = (release['body'] as String? ?? '').trim();
      final publishedAt = (release['published_at'] as String? ?? '').trim();
      final releaseDate =
          publishedAt.length >= 10 ? publishedAt.substring(0, 10) : currentBuildDate;
      final htmlUrl = (release['html_url'] as String? ??
              'https://github.com/$repo/releases')
          .trim();
      final assets = release['assets'] as List<dynamic>? ?? const [];
      final asset = selectWindowsAsset(assets);
      final assetName = (asset?['name'] as String? ?? '').trim();
      final assetUrl = (asset?['browser_download_url'] as String? ?? '').trim();
      final assetSize = (asset?['size'] as num?)?.toInt() ?? 0;

      final isNewer = tagName.isNotEmpty &&
          compareVersions(tagName, currentShortVersion) > 0;
      final pending = loadPendingUpdate(currentShortVersion);
      final alreadyDownloaded = pending != null &&
          tagName.isNotEmpty &&
          compareVersions(pending.version, tagName) >= 0;

      return UpdateInfoData(
        isUpToDate: !isNewer,
        currentVersion: currentVersion,
        latestVersion: releaseName.isNotEmpty ? releaseName : tagName,
        shortVersion: tagName.isNotEmpty ? tagName : currentShortVersion,
        buildDate: releaseDate,
        channelName: channelName,
        releaseNotes: notes.isNotEmpty
            ? notes
            : 'Release $releaseName available on GitHub.',
        releaseUrl: htmlUrl,
        assetName: assetName,
        assetDownloadUrl: assetUrl,
        assetSizeBytes: assetSize,
        downloadedFilePath: alreadyDownloaded ? pending.filePath : '',
        readyToInstall: alreadyDownloaded,
      );
    } catch (e) {
      return UpdateInfoData(
        isUpToDate: true,
        currentVersion: currentVersion,
        latestVersion: currentVersion,
        shortVersion: currentShortVersion,
        buildDate: currentBuildDate,
        channelName: channelName,
        releaseUrl: 'https://github.com/$repo/releases',
        checkError: 'Could not reach GitHub Releases: $e',
      );
    } finally {
      client?.close(force: true);
    }
  }

  static Future<PendingUpdateManifest> downloadUpdate({
    required UpdateInfoData info,
    void Function(double progress)? onProgress,
  }) async {
    if (info.assetDownloadUrl.isEmpty) {
      throw StateError('No downloadable Windows asset found in this release.');
    }

    final updatesDir = getUpdatesDirectory();
    if (!updatesDir.existsSync()) {
      updatesDir.createSync(recursive: true);
    }

    final safeName = info.assetName.isNotEmpty
        ? info.assetName.replaceAll(RegExp(r'[^A-Za-z0-9._-]'), '_')
        : 'PreserveDataStudio_${info.shortVersion}.zip';
    final outFile = File('${updatesDir.path}\\$safeName');
    final tmpFile = File('${outFile.path}.part');
    if (tmpFile.existsSync()) tmpFile.deleteSync();

    HttpClient? client;
    IOSink? sink;
    try {
      client = HttpClient()..connectionTimeout = const Duration(seconds: 20);
      final req = await client.getUrl(Uri.parse(info.assetDownloadUrl));
      req.followRedirects = true;
      req.headers.set(
          HttpHeaders.userAgentHeader, 'PreserveDataStudio-Updater/1.0');
      final res = await req.close().timeout(const Duration(minutes: 5));
      if (res.statusCode < 200 || res.statusCode >= 300) {
        throw HttpException(
            'Download failed with HTTP ${res.statusCode} from GitHub.');
      }

      final total = res.contentLength > 0
          ? res.contentLength
          : (info.assetSizeBytes > 0 ? info.assetSizeBytes : -1);
      var received = 0;
      sink = tmpFile.openWrite();

      await for (final chunk in res) {
        sink.add(chunk);
        received += chunk.length;
        if (total > 0 && onProgress != null) {
          onProgress((received / total).clamp(0.0, 1.0));
        }
      }
      await sink.flush();
      await sink.close();
      sink = null;

      if (received == 0) {
        if (tmpFile.existsSync()) tmpFile.deleteSync();
        throw StateError('Downloaded an empty update package from GitHub.');
      }

      if (outFile.existsSync()) outFile.deleteSync();
      tmpFile.renameSync(outFile.path);

      final manifest = PendingUpdateManifest(
        version: info.shortVersion,
        assetName: safeName,
        filePath: outFile.path,
        releaseUrl: info.releaseUrl,
        downloadedAtIso: DateTime.now().toUtc().toIso8601String(),
      );
      _pendingManifestFile().writeAsStringSync(jsonEncode(manifest.toJson()));
      onProgress?.call(1.0);
      return manifest;
    } catch (e) {
      if (sink != null) await sink.close();
      if (tmpFile.existsSync()) tmpFile.deleteSync();
      rethrow;
    } finally {
      client?.close(force: true);
    }
  }

  /// Launches a detached PowerShell script that waits for the current app PID
  /// to close, installs the downloaded release package, and relaunches the app.
  static Future<bool> launchInstallAndRestart(
      PendingUpdateManifest pending) async {
    try {
      final exePath = Platform.resolvedExecutable;
      final appDir = File(exePath).parent.path;
      final currentPid = pid;
      final updatesDir = getUpdatesDirectory();
      final scriptFile = File('${updatesDir.path}\\apply_update.ps1');
      final manifestPath = _pendingManifestFile().path;

      String psEscape(String s) => s.replaceAll("'", "''");
      final isZip = pending.filePath.toLowerCase().endsWith('.zip');

      final script = isZip
          ? '''
param()
\$ErrorActionPreference = 'SilentlyContinue'
\$targetPid = $currentPid
for (\$i = 0; \$i -lt 120; \$i++) {
    if (-not (Get-Process -Id \$targetPid -ErrorAction SilentlyContinue)) { break }
    Start-Sleep -Milliseconds 250
}
# Gracefully stop background core engine daemon so DLL/EXE files can be replaced cleanly.
try {
    \$pipe = New-Object System.IO.Pipes.NamedPipeClientStream('.', 'PreserveDataStudioEngine', [System.IO.Pipes.PipeDirection]::InOut)
    \$pipe.Connect(600)
    \$sw = New-Object System.IO.StreamWriter(\$pipe); \$sw.AutoFlush = \$true
    \$sw.WriteLine('{"cmd":"shutdown"}')
    \$pipe.Dispose()
} catch {}
for (\$i = 0; \$i -lt 20; \$i++) {
    if (-not (Get-Process -Name 'PreserveDataEngine' -ErrorAction SilentlyContinue)) { break }
    Start-Sleep -Milliseconds 150
}
Get-Process -Name 'PreserveDataEngine' -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
\$zipPath = '${psEscape(pending.filePath)}'
\$appDir = '${psEscape(appDir)}'
\$exePath = '${psEscape(exePath)}'
\$extractDir = Join-Path '${psEscape(updatesDir.path)}' 'staging_extract'
if (Test-Path \$extractDir) { Remove-Item -Recurse -Force \$extractDir }
Expand-Archive -Path \$zipPath -DestinationPath \$extractDir -Force
\$sourceRoot = \$extractDir
\$nestedExe = Get-ChildItem -Path \$extractDir -Recurse -Filter 'PreserveDataStudio.exe' | Select-Object -First 1
if (\$nestedExe) { \$sourceRoot = \$nestedExe.Directory.FullName }
Get-ChildItem -Path \$sourceRoot -Force | ForEach-Object {
    if (\$_.Name -notin @('config', 'logs')) {
        Copy-Item -Path \$_.FullName -Destination \$appDir -Recurse -Force
    }
}
Remove-Item -Force '${psEscape(manifestPath)}' -ErrorAction SilentlyContinue
Remove-Item -Recurse -Force \$extractDir -ErrorAction SilentlyContinue
Start-Process -FilePath \$exePath
'''
          : '''
param()
\$ErrorActionPreference = 'SilentlyContinue'
\$targetPid = $currentPid
for (\$i = 0; \$i -lt 120; \$i++) {
    if (-not (Get-Process -Id \$targetPid -ErrorAction SilentlyContinue)) { break }
    Start-Sleep -Milliseconds 250
}
\$installer = '${psEscape(pending.filePath)}'
\$exePath = '${psEscape(exePath)}'
Remove-Item -Force '${psEscape(manifestPath)}' -ErrorAction SilentlyContinue
Start-Process -FilePath \$installer -Wait
if (Test-Path \$exePath) { Start-Process -FilePath \$exePath }
''';

      scriptFile.writeAsStringSync(script, encoding: utf8);

      await Process.start(
        'powershell.exe',
        [
          '-NoProfile',
          '-ExecutionPolicy',
          'Bypass',
          '-WindowStyle',
          'Hidden',
          '-File',
          scriptFile.path,
        ],
        mode: ProcessStartMode.detached,
      );
      return true;
    } catch (_) {
      return false;
    }
  }
}
