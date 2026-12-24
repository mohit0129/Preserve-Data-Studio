import 'dart:convert';
import 'dart:io';

import '../models/engine_models.dart';

class GitHubAppInfoResult {
  final ExtDataConfig? extData;
  final String helpMarkdown;
  final String termsMarkdown;
  final int syncedCount;
  final String statusNote;
  final bool isLive;
  final bool isOffline;
  final bool isRepoNotFound;

  const GitHubAppInfoResult({
    this.extData,
    this.helpMarkdown = '',
    this.termsMarkdown = '',
    this.syncedCount = 0,
    this.statusNote = '',
    this.isLive = false,
    this.isOffline = false,
    this.isRepoNotFound = false,
  });
}

class GitHubAppInfoService {
  static const String baseUrl =
      'https://raw.githubusercontent.com/mohit0129/Preserve-Data-Studio/main/app_info/';
  static const int _maxBytes = 1024 * 1024; // 1 MiB safety cap

  static ExtDataConfig defaultExtData() => const ExtDataConfig(
        appName: 'Preserve Data Studio',
        appDisplayTitle: 'Preserve Data Studio Free V1.0.0',
        appVersion: 'v1.0.0',
        shortVersion: 'v1.0.0',
        buildDate: '2026-12-23',
        publisher: 'Preserve Data Software',
        websiteUrl: 'https://preservedata.studio',
        downloadUrl:
            'https://github.com/mohit0129/Preserve-Data-Studio/releases/latest',
        releaseNotesUrl:
            'https://github.com/mohit0129/Preserve-Data-Studio/releases',
        documentationUrl:
            'https://github.com/mohit0129/Preserve-Data-Studio#readme',
        githubUrl: 'https://github.com/mohit0129/Preserve-Data-Studio',
        supportEmail: 'support@preservedata.studio',
        copyright: 'Copyright (c) 2026 Preserve Data Studio',
        loadedFromPath: 'built-in defaults',
      );

  static Future<({String body, String error})> _fetchFile(
    String fileName, {
    Duration timeout = const Duration(seconds: 6),
  }) async {
    HttpClient? client;
    try {
      client = HttpClient()..connectionTimeout = timeout;
      final uri = Uri.parse('$baseUrl$fileName');
      final req = await client.getUrl(uri).timeout(timeout);
      req.headers.set('User-Agent', 'PreserveDataStudio/1.0');
      req.headers.set('Cache-Control', 'no-cache');
      final res = await req.close().timeout(timeout);
      if (res.statusCode != 200) {
        return (body: '', error: 'HTTP ${res.statusCode}');
      }
      final chunks = <int>[];
      await for (final chunk in res.timeout(timeout)) {
        if (chunks.length + chunk.length > _maxBytes) {
          return (body: '', error: 'Response exceeded 1 MiB limit');
        }
        chunks.addAll(chunk);
      }
      return (body: utf8.decode(chunks), error: '');
    } catch (e) {
      return (body: '', error: e.toString());
    } finally {
      client?.close(force: true);
    }
  }

  static Future<GitHubAppInfoResult> fetchAll() async {
    final results = await Future.wait([
      _fetchFile('ExtData.json'),
      _fetchFile('HELP.md'),
      _fetchFile('TERMS_OF_USE.md'),
    ]);

    final extRes = results[0];
    final helpRes = results[1];
    final termsRes = results[2];

    ExtDataConfig? parsedExt;
    var okCount = 0;
    if (extRes.body.isNotEmpty) {
      try {
        final decoded = jsonDecode(extRes.body);
        if (decoded is Map<String, dynamic>) {
          decoded['loadedFromPath'] = 'GitHub (main/app_info/ExtData.json)';
          parsedExt = ExtDataConfig.fromJson(decoded);
          okCount++;
        }
      } catch (_) {}
    }
    if (helpRes.body.isNotEmpty) okCount++;
    if (termsRes.body.isNotEmpty) okCount++;

    if (okCount == 3) {
      return GitHubAppInfoResult(
        extData: parsedExt,
        helpMarkdown: helpRes.body,
        termsMarkdown: termsRes.body,
        syncedCount: 3,
        statusNote: 'Live from GitHub (main/app_info)',
        isLive: true,
      );
    }
    if (okCount > 0) {
      return GitHubAppInfoResult(
        extData: parsedExt,
        helpMarkdown: helpRes.body,
        termsMarkdown: termsRes.body,
        syncedCount: okCount,
        statusNote: 'Synced $okCount/3 files from GitHub',
      );
    }

    final err = extRes.error.isNotEmpty ? extRes.error : 'Network unreachable';
    if (err.contains('HTTP 404')) {
      return const GitHubAppInfoResult(
        statusNote:
            'GitHub returned HTTP 404 (repository appears private — make mohit0129/Preserve-Data-Studio public to sync live app_info)',
        isRepoNotFound: true,
      );
    }
    return GitHubAppInfoResult(
      statusNote: 'Offline ($err) — using built-in defaults',
      isOffline: true,
    );
  }
}
