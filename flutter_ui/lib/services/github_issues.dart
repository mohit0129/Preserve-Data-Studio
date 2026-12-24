import 'dart:convert';
import 'dart:io';

class BugReportResult {
  final bool success;
  final bool needsBrowserFallback;
  final String message;
  final String issueUrl;
  final int issueNumber;

  const BugReportResult({
    required this.success,
    this.needsBrowserFallback = false,
    required this.message,
    this.issueUrl = '',
    this.issueNumber = 0,
  });
}

class GitHubIssuesService {
  const GitHubIssuesService._();

  static String? get envToken {
    final t = Platform.environment['PDS_GITHUB_TOKEN']?.trim();
    return (t != null && t.isNotEmpty) ? t : null;
  }

  static String composeBody({
    required String description,
    String diagnostics = '',
  }) {
    final buf = StringBuffer()
      ..writeln('### Bug Description')
      ..writeln(description.trim());
    if (diagnostics.trim().isNotEmpty) {
      buf
        ..writeln()
        ..writeln('### System Diagnostics')
        ..writeln('```')
        ..writeln(diagnostics.trim())
        ..writeln('```');
    }
    return buf.toString();
  }

  static String buildNewIssueUrl({
    required String repo,
    required String title,
    required String body,
  }) {
    final qp = {
      'title': title.trim(),
      'body': body,
      'labels': 'bug',
    };
    return Uri.https('github.com', '/$repo/issues/new', qp).toString();
  }

  static Future<BugReportResult> submitOpenIssue({
    required String repo,
    required String title,
    required String body,
    String? token,
  }) async {
    final cleanRepo = repo.trim();
    final cleanTitle = title.trim();
    final effectiveToken =
        (token != null && token.trim().isNotEmpty) ? token.trim() : envToken;

    if (cleanTitle.isEmpty) {
      return const BugReportResult(
        success: false,
        message: 'Please enter a bug report title.',
      );
    }

    if (effectiveToken == null || effectiveToken.isEmpty) {
      return BugReportResult(
        success: false,
        needsBrowserFallback: true,
        issueUrl: buildNewIssueUrl(
          repo: cleanRepo,
          title: cleanTitle,
          body: body,
        ),
        message:
            'No GitHub token configured for direct API push. Click "Open on GitHub" to submit this pre-filled open issue, or paste a token with issues:write.',
      );
    }

    HttpClient? client;
    try {
      client = HttpClient()..connectionTimeout = const Duration(seconds: 12);
      final uri = Uri.parse('https://api.github.com/repos/$cleanRepo/issues');
      final req = await client.postUrl(uri);
      req.headers.set(HttpHeaders.acceptHeader, 'application/vnd.github+json');
      req.headers.set(HttpHeaders.authorizationHeader, 'Bearer $effectiveToken');
      req.headers
          .set(HttpHeaders.userAgentHeader, 'PreserveDataStudio-BugReport/1.0');
      req.headers.contentType = ContentType.json;

      final payload = jsonEncode({
        'title': cleanTitle,
        'body': body,
        'labels': ['bug'],
      });
      final bytes = utf8.encode(payload);
      req.contentLength = bytes.length;
      req.add(bytes);

      final res = await req.close().timeout(const Duration(seconds: 15));
      final respBody = await utf8.decoder.bind(res).join();

      if (res.statusCode == 201) {
        final decoded = jsonDecode(respBody);
        final num = (decoded is Map<String, dynamic>)
            ? (decoded['number'] as int? ?? 0)
            : 0;
        final htmlUrl = (decoded is Map<String, dynamic>)
            ? (decoded['html_url'] as String? ?? '')
            : '';
        return BugReportResult(
          success: true,
          issueNumber: num,
          issueUrl: htmlUrl,
          message: num > 0
              ? 'Bug report created as open GitHub Issue #$num.'
              : 'Bug report created as an open GitHub Issue.',
        );
      }

      final fallbackUrl = buildNewIssueUrl(
        repo: cleanRepo,
        title: cleanTitle,
        body: body,
      );
      return BugReportResult(
        success: false,
        needsBrowserFallback: true,
        issueUrl: fallbackUrl,
        message:
            'GitHub API returned HTTP ${res.statusCode}. Check token permissions (issues:write) or submit directly on GitHub.',
      );
    } catch (e) {
      return BugReportResult(
        success: false,
        needsBrowserFallback: true,
        issueUrl: buildNewIssueUrl(
          repo: cleanRepo,
          title: cleanTitle,
          body: body,
        ),
        message: 'Could not reach GitHub Issues API: $e',
      );
    } finally {
      client?.close(force: true);
    }
  }
}
