import 'dart:convert';
import 'dart:io';

import '../generated/ext_data_defaults.dart';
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
  static const String defaultRepo = ExtDataDefaults.githubRepo;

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
        return 'Beta Release (Pre-release)';
      case 0:
      default:
        return 'Stable Release';
    }
  }

  static ({List<int> core, List<String> prerelease}) _parseSemver(String raw) {
    final trimmed = raw.trim();
    final match = RegExp(
      r'(\d+)(?:\.(\d+))?(?:\.(\d+))?(?:-([0-9A-Za-z.-]+))?',
    ).firstMatch(trimmed);
    if (match == null) {
      return (core: const [0, 0, 0], prerelease: const []);
    }
    final preRaw = match.group(4);
    final pre = (preRaw != null && preRaw.isNotEmpty)
        ? preRaw.split('.').where((s) => s.isNotEmpty).toList()
        : const <String>[];
    return (
      core: [
        int.tryParse(match.group(1) ?? '0') ?? 0,
        int.tryParse(match.group(2) ?? '0') ?? 0,
        int.tryParse(match.group(3) ?? '0') ?? 0,
      ],
      prerelease: pre,
    );
  }

  /// SemVer 2.0 comparison: returns > 0 if [remoteVersion] is newer than [currentVersion].
  /// Stable releases outrank prereleases of the same core version (1.3.0 > 1.3.0-beta.2 > 1.3.0-beta.1).
  static int compareVersions(String remoteVersion, String currentVersion) {
    final r = _parseSemver(remoteVersion);
    final c = _parseSemver(currentVersion);
    for (var i = 0; i < 3; i++) {
      if (r.core[i] != c.core[i]) return r.core[i] - c.core[i];
    }
    if (r.prerelease.isEmpty && c.prerelease.isEmpty) return 0;
    if (r.prerelease.isEmpty) return 1;
    if (c.prerelease.isEmpty) return -1;

    final minLen = r.prerelease.length < c.prerelease.length
        ? r.prerelease.length
        : c.prerelease.length;
    for (var i = 0; i < minLen; i++) {
      final ri = int.tryParse(r.prerelease[i]);
      final ci = int.tryParse(c.prerelease[i]);
      if (ri != null && ci != null) {
        if (ri != ci) return ri - ci;
      } else if (ri != null) {
        return -1; // numeric < non-numeric per SemVer 2.0
      } else if (ci != null) {
        return 1;
      } else {
        final cmp = r.prerelease[i].compareTo(c.prerelease[i]);
        if (cmp != 0) return cmp;
      }
    }
    return r.prerelease.length - c.prerelease.length;
  }

  static Directory getUpdatesDirectory() {
    if (Platform.isWindows) {
      final localAppData = Platform.environment['LOCALAPPDATA'];
      final base = (localAppData != null && localAppData.trim().isNotEmpty)
          ? '$localAppData\\PreserveDataStudio\\updates'
          : '${Directory.systemTemp.path}\\PreserveDataStudio\\updates';
      return Directory(base);
    }
    final home = Platform.environment['HOME'] ?? Directory.systemTemp.path;
    if (Platform.isMacOS) {
      return Directory('$home/Library/Application Support/PreserveDataStudio/updates');
    }
    final xdgCache = Platform.environment['XDG_CACHE_HOME'];
    final base = (xdgCache != null && xdgCache.trim().isNotEmpty)
        ? '$xdgCache/PreserveDataStudio/updates'
        : '$home/.cache/PreserveDataStudio/updates';
    return Directory(base);
  }

  static File _pendingManifestFile() =>
      File('${getUpdatesDirectory().path}${Platform.pathSeparator}pending_update.json');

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
    return bestExe ?? bestZip ?? fallbackZip;
  }

  static Map<String, dynamic>? selectAssetForCurrentPlatform(List<dynamic> assets) {
    if (Platform.isWindows) return selectWindowsAsset(assets);
    if (Platform.isMacOS) {
      Map<String, dynamic>? bestDmg;
      Map<String, dynamic>? bestZip;
      for (final item in assets) {
        if (item is! Map<String, dynamic>) continue;
        final name = (item['name'] as String? ?? '').toLowerCase();
        final url = (item['browser_download_url'] as String? ?? '').trim();
        if (url.isEmpty) continue;
        if (name.endsWith('.dmg')) {
          bestDmg ??= item;
        } else if (name.endsWith('.zip') &&
            (name.contains('mac') || name.contains('darwin') || name.contains('osx'))) {
          bestZip ??= item;
        }
      }
      return bestDmg ?? bestZip;
    }
    Map<String, dynamic>? bestAppImage;
    Map<String, dynamic>? bestDeb;
    Map<String, dynamic>? bestTar;
    for (final item in assets) {
      if (item is! Map<String, dynamic>) continue;
      final name = (item['name'] as String? ?? '').toLowerCase();
      final url = (item['browser_download_url'] as String? ?? '').trim();
      if (url.isEmpty) continue;
      if (name.endsWith('.appimage')) {
        bestAppImage ??= item;
      } else if (name.endsWith('.deb')) {
        bestDeb ??= item;
      } else if (name.endsWith('.tar.gz') && name.contains('linux')) {
        bestTar ??= item;
      }
    }
    return bestAppImage ?? bestDeb ?? bestTar;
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
        ? 'https://api.github.com/repos/$repo/releases?per_page=10'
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
        String bestTag = '';
        for (final entry in decoded) {
          if (entry is! Map<String, dynamic> ||
              (entry['draft'] as bool? ?? false)) {
            continue;
          }
          final tag = (entry['tag_name'] as String? ?? '').trim();
          if (release == null ||
              (tag.isNotEmpty && compareVersions(tag, bestTag) > 0)) {
            release = entry;
            bestTag = tag;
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
      final asset = selectAssetForCurrentPlatform(assets);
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
    final dlUri = Uri.tryParse(info.assetDownloadUrl);
    if (dlUri == null || dlUri.scheme.toLowerCase() != 'https') {
      throw StateError('Refusing to download update over a non-HTTPS URL.');
    }

    final updatesDir = getUpdatesDirectory();
    if (!updatesDir.existsSync()) {
      updatesDir.createSync(recursive: true);
    }

    final safeName = info.assetName.isNotEmpty
        ? info.assetName.replaceAll(RegExp(r'[^A-Za-z0-9._-]'), '_')
        : 'PreserveDataStudio_${info.shortVersion}.${Platform.isWindows ? "exe" : (Platform.isMacOS ? "dmg" : "tar.gz")}';
    final outFile = File('${updatesDir.path}${Platform.pathSeparator}$safeName');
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
      if (info.assetSizeBytes > 0 && received != info.assetSizeBytes) {
        if (tmpFile.existsSync()) tmpFile.deleteSync();
        throw StateError(
            'Incomplete update download ($received of ${info.assetSizeBytes} bytes).');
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
      final manifestPath = _pendingManifestFile().path;

      if (!Platform.isWindows) {
        String shQuote(String s) => "'${s.replaceAll("'", "'\\''")}'";
        final scriptFile = File('${updatesDir.path}/apply_update.sh');
        final pkg = pending.filePath;
        final isTar = pkg.toLowerCase().endsWith('.tar.gz');
        final isDmg = pkg.toLowerCase().endsWith('.dmg');
        final script = '''#!/bin/sh
TARGET_PID=$currentPid
PKG=${shQuote(pkg)}
APP_DIR=${shQuote(appDir)}
EXE_PATH=${shQuote(exePath)}
MANIFEST=${shQuote(manifestPath)}
for i in \$(seq 1 120); do
  kill -0 "\$TARGET_PID" 2>/dev/null || break
  sleep 0.25
done
OK=0
if [ "${isTar ? 1 : 0}" = "1" ]; then
  STAGE="\$(mktemp -d)"
  if tar -xzf "\$PKG" -C "\$STAGE"; then
    cp -rf "\$STAGE"/* "\$APP_DIR"/ && OK=1
  fi
  rm -rf "\$STAGE"
elif [ "${isDmg ? 1 : 0}" = "1" ]; then
  if open "\$PKG"; then
    OK=1
  fi
else
  chmod +x "\$PKG" && OK=1
fi
if [ "\$OK" = "1" ]; then
  rm -f "\$PKG" "\$MANIFEST"
fi
if [ -x "\$EXE_PATH" ]; then
  nohup "\$EXE_PATH" >/dev/null 2>&1 &
fi
''';
        scriptFile.writeAsStringSync(script, encoding: utf8);
        await Process.run('chmod', ['+x', scriptFile.path]);
        await Process.start('/bin/sh', [scriptFile.path],
            mode: ProcessStartMode.detached);
        return true;
      }

      final scriptFile = File('${updatesDir.path}\\apply_update.ps1');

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
\$copyOk = \$false
try {
    \$ErrorActionPreference = 'Stop'
    Expand-Archive -Path \$zipPath -DestinationPath \$extractDir -Force
    \$sourceRoot = \$extractDir
    \$nestedExe = Get-ChildItem -Path \$extractDir -Recurse -Filter 'PreserveDataStudio.exe' | Select-Object -First 1
    if (\$nestedExe) { \$sourceRoot = \$nestedExe.Directory.FullName }
    Get-ChildItem -Path \$sourceRoot -Force | ForEach-Object {
        if (\$_.Name -notin @('config', 'logs')) {
            Copy-Item -Path \$_.FullName -Destination \$appDir -Recurse -Force
        }
    }
    \$copyOk = \$true
} catch {
    \$copyOk = \$false
}
if (\$copyOk) {
    Remove-Item -Force \$zipPath -ErrorAction SilentlyContinue
    Remove-Item -Force '${psEscape(manifestPath)}' -ErrorAction SilentlyContinue
}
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
\$proc = Start-Process -FilePath \$installer -Wait -PassThru
if (\$proc -and \$proc.ExitCode -eq 0) {
    Remove-Item -Force \$installer -ErrorAction SilentlyContinue
    Remove-Item -Force '${psEscape(manifestPath)}' -ErrorAction SilentlyContinue
}
if (-not (Get-Process -Name 'PreserveDataStudio' -ErrorAction SilentlyContinue) -and (Test-Path \$exePath)) {
    Start-Process -FilePath \$exePath
}
''';

      // Prefix UTF-8 BOM so Windows PowerShell 5.1 preserves non-ASCII user paths cleanly.
      scriptFile.writeAsStringSync('\uFEFF$script', encoding: utf8);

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
