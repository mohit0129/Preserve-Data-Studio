<#
.SYNOPSIS
    CI/CD build, automated test, and release packaging script for Preserve Data Studio.
.DESCRIPTION
    1. Configures and builds C++ engine tests (test_engine) via CMake.
    2. Runs the automated C++ CTest suite (EngineUnitTests).
    3. Runs Flutter static analysis (flutter analyze) and unit/widget tests (flutter test).
    4. Builds the Flutter Windows Release application (PreserveDataStudio.exe + preserve_engine.dll).
    5. Stages and packages the portable Windows x64 ZIP and SHA256SUMS.txt into dist/.
#>
[CmdletBinding()]
param(
    [string]$Version = "",
    [ValidateSet("Release", "Debug", "RelWithDebInfo", "MinSizeRel")]
    [string]$Configuration = "Release",
    [string]$BuildDir = "build",
    [string]$DistDir = "dist",
    [switch]$SkipTests,
    [switch]$Clean
)

$ErrorActionPreference = "Stop"

$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot

function Invoke-Checked {
    param(
        [string]$FilePath,
        [string[]]$Arguments,
        [string]$FailureMessage
    )
    & $FilePath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$FailureMessage (exit code $LASTEXITCODE)"
    }
}

function Resolve-CMakeTool {
    param([string]$ToolName)
    $cmd = Get-Command $ToolName -ErrorAction SilentlyContinue
    if ($cmd) {
        return $cmd.Source
    }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath
        if ($vsPath) {
            $candidate = [System.IO.Path]::Combine(
                $vsPath, "Common7", "IDE", "CommonExtensions", "Microsoft", "CMake", "CMake", "bin", "$ToolName.exe"
            )
            if (Test-Path $candidate) {
                return $candidate
            }
        }
    }

    throw "Could not locate $ToolName. Install CMake or Visual Studio with C++ CMake tools."
}

function Resolve-FlutterCli {
    $cmd = Get-Command "flutter" -ErrorAction SilentlyContinue
    if ($cmd) {
        return $cmd.Source
    }
    $fallback = "C:\flutter\bin\flutter.bat"
    if (Test-Path $fallback) {
        return $fallback
    }
    throw "Could not locate Flutter CLI. Ensure Flutter SDK is installed and on PATH."
}

function Resolve-ReleaseVersion {
    param([string]$RequestedVersion)
    if (-not [string]::IsNullOrWhiteSpace($RequestedVersion)) {
        return $RequestedVersion.Trim()
    }
    if ($env:GITHUB_REF_TYPE -eq "tag" -and -not [string]::IsNullOrWhiteSpace($env:GITHUB_REF_NAME)) {
        return $env:GITHUB_REF_NAME.Trim()
    }

    $extDataPath = [System.IO.Path]::Combine($RepoRoot, "app_info", "ExtData.json")
    if (-not (Test-Path $extDataPath)) {
        $extDataPath = [System.IO.Path]::Combine($RepoRoot, "ExtData.json")
    }
    if (Test-Path $extDataPath) {
        try {
            $extJson = Get-Content -Path $extDataPath -Raw | ConvertFrom-Json
            if ($extJson.shortVersion -and -not [string]::IsNullOrWhiteSpace([string]$extJson.shortVersion)) {
                return ([string]$extJson.shortVersion).Trim()
            }
        } catch {}
    }

    $updateHeader = [System.IO.Path]::Combine($RepoRoot, "src", "engine", "UpdateChecker.hpp")
    if (Test-Path $updateHeader) {
        $content = Get-Content -Path $updateHeader -Raw
        if ($content -match 'GetShortVersion\(\)\s*const\s*\{\s*return\s*"([^"]+)"') {
            return $Matches[1].Trim()
        }
    }

    return "v0.0.0-dev"
}

try {
    Write-Host "========================================================"
    Write-Host "  PRESERVE DATA STUDIO - CI/CD BUILD, TEST & RELEASE"
    Write-Host "========================================================"

    $cmakeExe = Resolve-CMakeTool -ToolName "cmake"
    $ctestExe = Resolve-CMakeTool -ToolName "ctest"
    $flutterCmd = Resolve-FlutterCli
    Write-Host "[INFO] CMake:   $cmakeExe"
    Write-Host "[INFO] CTest:   $ctestExe"
    Write-Host "[INFO] Flutter: $flutterCmd"

    $buildFull  = [System.IO.Path]::GetFullPath((Join-Path $RepoRoot $BuildDir))
    $distFull   = [System.IO.Path]::GetFullPath((Join-Path $RepoRoot $DistDir))
    $flutterDir = [System.IO.Path]::Combine($RepoRoot, "flutter_ui")

    if ($Clean -and (Test-Path $buildFull)) {
        Write-Host "[INFO] Cleaning build directory: $buildFull"
        Remove-Item -Path $buildFull -Recurse -Force
    }
    if (Test-Path $distFull) {
        Remove-Item -Path $distFull -Recurse -Force
    }
    New-Item -ItemType Directory -Path $distFull -Force | Out-Null

    Write-Host ""
    Write-Host "[1/5] Configuring & building C++ engine & test suite ($Configuration)..."
    Invoke-Checked -FilePath $cmakeExe -Arguments @("-S", $RepoRoot, "-B", $buildFull, "-A", "x64", "-DBUILD_IMGUI_APP=OFF") -FailureMessage "CMake configuration failed"
    Invoke-Checked -FilePath $cmakeExe -Arguments @("--build", $buildFull, "--config", $Configuration, "--target", "test_engine", "--parallel") -FailureMessage "CMake test_engine build failed"

    if (-not $SkipTests) {
        Write-Host ""
        Write-Host "[2/5] Running C++ engine CTest suite..."
        Invoke-Checked -FilePath $ctestExe -Arguments @("--test-dir", $buildFull, "-C", $Configuration, "--output-on-failure") -FailureMessage "C++ engine tests failed"
    } else {
        Write-Host ""
        Write-Host "[2/5] Skipping C++ engine tests (-SkipTests specified)."
    }

    Write-Host ""
    Write-Host "[3/5] Running Flutter static analysis & widget tests..."
    $prevNoProxy = $env:NO_PROXY
    $env:NO_PROXY = "127.0.0.1,localhost"
    Push-Location $flutterDir
    try {
        & $flutterCmd pub get --offline
        if ($LASTEXITCODE -ne 0) {
            Invoke-Checked -FilePath $flutterCmd -Arguments @("pub", "get") -FailureMessage "flutter pub get failed"
        }
        if (-not $SkipTests) {
            Invoke-Checked -FilePath $flutterCmd -Arguments @("analyze", "--no-fatal-infos") -FailureMessage "flutter analyze failed"
            Invoke-Checked -FilePath $flutterCmd -Arguments @("test") -FailureMessage "flutter test failed"
        } else {
            Write-Host "[INFO] Skipping flutter analyze/test (-SkipTests specified)."
        }

        Write-Host ""
        Write-Host "[4/5] Building Flutter Windows Release (PreserveDataStudio.exe + preserve_engine.dll)..."
        Invoke-Checked -FilePath $flutterCmd -Arguments @("build", "windows", "--release", "--no-pub", "--no-tree-shake-icons") -FailureMessage "flutter build windows failed"
    }
    finally {
        Pop-Location
        $env:NO_PROXY = $prevNoProxy
    }

    Write-Host ""
    Write-Host "[5/5] Packaging release bundle..."
    $releaseOutDir = [System.IO.Path]::Combine($flutterDir, "build", "windows", "x64", "runner", "Release")
    $builtExe = [System.IO.Path]::Combine($releaseOutDir, "PreserveDataStudio.exe")
    $builtDll = [System.IO.Path]::Combine($releaseOutDir, "preserve_engine.dll")
    $flutterDll = [System.IO.Path]::Combine($releaseOutDir, "flutter_windows.dll")
    $dataDir = [System.IO.Path]::Combine($releaseOutDir, "data")

    if (-not (Test-Path $builtExe) -or -not (Test-Path $builtDll)) {
        throw "Built Flutter Windows release binaries missing in $releaseOutDir"
    }

    $resolvedVersion = Resolve-ReleaseVersion -RequestedVersion $Version
    $safeVersion = ($resolvedVersion -replace '[^A-Za-z0-9._-]', '-')

    $stageName = "PreserveDataStudio-$safeVersion-windows-x64"
    $stageRoot = Join-Path $distFull "_stage"
    $stageBin  = Join-Path $stageRoot "bin"
    New-Item -ItemType Directory -Path $stageBin -Force | Out-Null

    Copy-Item -Path $builtExe -Destination (Join-Path $stageBin "PreserveDataStudio.exe") -Force
    Copy-Item -Path $builtDll -Destination (Join-Path $stageBin "preserve_engine.dll") -Force
    $builtGuard = [System.IO.Path]::Combine($releaseOutDir, "PreserveDataGuard.exe")
    if (Test-Path $builtGuard) {
        Copy-Item -Path $builtGuard -Destination (Join-Path $stageBin "PreserveDataGuard.exe") -Force
    }
    $appInfoSrc = Join-Path $RepoRoot "app_info"
    $extDataSrc = Join-Path $appInfoSrc "ExtData.json"
    if (-not (Test-Path $extDataSrc)) {
        $extDataSrc = Join-Path $RepoRoot "ExtData.json"
    }
    if (Test-Path $appInfoSrc) {
        Copy-Item -Path $appInfoSrc -Destination (Join-Path $stageBin "app_info") -Recurse -Force
        Copy-Item -Path $appInfoSrc -Destination (Join-Path $stageRoot "app_info") -Recurse -Force
    }
    if (Test-Path $extDataSrc) {
        Copy-Item -Path $extDataSrc -Destination (Join-Path $stageBin "ExtData.json") -Force
        Copy-Item -Path $extDataSrc -Destination (Join-Path $stageRoot "ExtData.json") -Force
    }
    Copy-Item -Path $flutterDll -Destination (Join-Path $stageBin "flutter_windows.dll") -Force
    Copy-Item -Path $dataDir -Destination (Join-Path $stageBin "data") -Recurse -Force
    Copy-Item -Path (Join-Path $RepoRoot "resources") -Destination (Join-Path $stageRoot "resources") -Recurse -Force
    Copy-Item -Path (Join-Path $RepoRoot "register_association.bat") -Destination (Join-Path $stageRoot "register_association.bat") -Force
    Copy-Item -Path (Join-Path $RepoRoot "README.md") -Destination (Join-Path $stageRoot "README.md") -Force

    $zipPath = Join-Path $distFull "$stageName.zip"
    Compress-Archive -Path (Join-Path $stageRoot "*") -DestinationPath $zipPath -CompressionLevel Optimal -Force
    Remove-Item -Path $stageRoot -Recurse -Force

    $shaLines = @()
    $hash = (Get-FileHash -Path $zipPath -Algorithm SHA256).Hash.ToLowerInvariant()
    $leaf = Split-Path -Leaf $zipPath
    $shaLines += "$hash  $leaf"

    $shaPath = Join-Path $distFull "SHA256SUMS.txt"
    [System.IO.File]::WriteAllLines($shaPath, $shaLines, [System.Text.UTF8Encoding]::new($false))

    Write-Host ""
    Write-Host "========================================================"
    Write-Host "  [SUCCESS] CI/CD pipeline completed for $resolvedVersion"
    Write-Host "========================================================"
    Write-Host "Release artifacts in $distFull`:"
    Get-ChildItem -Path $distFull | ForEach-Object {
        Write-Host ("  - {0} ({1:N0} bytes)" -f $_.Name, $_.Length)
    }

    if ($env:GITHUB_OUTPUT) {
        Add-Content -Path $env:GITHUB_OUTPUT -Value "version=$resolvedVersion"
        Add-Content -Path $env:GITHUB_OUTPUT -Value "safe_version=$safeVersion"
        Add-Content -Path $env:GITHUB_OUTPUT -Value "zip_name=$stageName.zip"
    }

    if ($env:GITHUB_STEP_SUMMARY) {
        $summary = @(
            "## Preserve Data Studio CI/CD Build Summary",
            "",
            "- **Version:** ``$resolvedVersion``",
            "- **UI / Engine:** Flutter Windows Desktop + C++20 FFI Engine (Windows x64)",
            "- **C++ Engine CTest & Flutter Tests:** $(if ($SkipTests) { 'Skipped' } else { 'Passed (100%)' })",
            "",
            "### Packaged Release Artifacts & SHA-256 Checksums",
            '```text'
        ) + $shaLines + @('```')
        Add-Content -Path $env:GITHUB_STEP_SUMMARY -Value ($summary -join "`n")
    }
}
finally {
    Pop-Location
}
