<#
.SYNOPSIS
    Builds a single-file standalone Windows Setup installer EXE linked to app_info/ExtData.json.
.DESCRIPTION
    1. Runs scripts/sync_extdata.ps1 so version, publisher, title, copyright, and Terms match app_info/ExtData.json.
    2. Compiles the native Win32 setup stub (PreserveDataSetupStub.exe) in Release x64 via CMake.
    3. Compresses the clean application payload from bin\ (excluding logs\, config\, app_info\, ExtData.json).
    4. Appends the ZIP payload + 24-byte PDSINST1 footer to create dist\PreserveDataStudio-v<version>-Windows.exe.
    5. Writes SHA-256 checksum to dist\SETUP_SHA256.txt.
#>
[CmdletBinding()]
param(
    [string]$BinDir = "bin",
    [string]$BuildDir = "build/windows",
    [string]$DistDir = "dist/windows"
)

$ErrorActionPreference = "Stop"

$RepoRoot = Split-Path -Parent $PSScriptRoot
Push-Location $RepoRoot
try {
    Write-Host "========================================================"
    Write-Host "  PRESERVE DATA STUDIO - STANDALONE INSTALLER BUILDER"
    Write-Host "========================================================"

    # 1. Sync ExtData metadata (single source of truth)
    $global:LASTEXITCODE = 0
    & (Join-Path $PSScriptRoot "sync_extdata.ps1")
    if ($LASTEXITCODE -ne 0) { throw "sync_extdata.ps1 failed" }

    $extJson = Get-Content -Path (Join-Path $RepoRoot "app_info\ExtData.json") -Raw | ConvertFrom-Json
    $version = ([string]$extJson.shortVersion).Trim()
    if ([string]::IsNullOrWhiteSpace($version)) { $version = "v1.0.0" }
    $safeVersion = $version -replace '[^A-Za-z0-9._-]', '-'
    $verTag = "v" + ($safeVersion -replace '^[vV]', '')

    function Resolve-Abs([string]$p) {
        if ([System.IO.Path]::IsPathRooted($p)) { return [System.IO.Path]::GetFullPath($p) }
        return [System.IO.Path]::GetFullPath((Join-Path $RepoRoot $p))
    }

    $binFull = Resolve-Abs $BinDir
    if (-not (Test-Path (Join-Path $binFull "PreserveDataStudio.exe"))) {
        throw "bin\PreserveDataStudio.exe not found! Run build.bat first."
    }

    # 2. Locate CMake and compile PreserveDataSetupStub
    $cmakeExe = (Get-Command cmake -ErrorAction SilentlyContinue).Source
    if (-not $cmakeExe) {
        $vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
        if (Test-Path $vsWhere) {
            $vsPath = & $vsWhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.CMake.Project -property installationPath
            if ($vsPath) {
                $cmakeExe = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
            }
        }
    }
    if (-not $cmakeExe -or -not (Test-Path $cmakeExe)) {
        throw "CMake not found."
    }

    $buildFull = Resolve-Abs $BuildDir
    $distFull = Resolve-Abs $DistDir
    New-Item -ItemType Directory -Path $distFull -Force | Out-Null

    Write-Host "[1/3] Compiling native Setup Wizard stub (Release x64)..."
    & $cmakeExe -S $RepoRoot -B $buildFull -A x64 -DBUILD_IMGUI_APP=OFF -DBUILD_INSTALLER=ON
    if ($LASTEXITCODE -ne 0) { throw "CMake configure failed" }
    & $cmakeExe --build $buildFull --config Release --target PreserveDataSetupStub --parallel
    if ($LASTEXITCODE -ne 0) { throw "PreserveDataSetupStub build failed" }

    $stubExe = Join-Path $buildFull "Release\PreserveDataSetupStub.exe"
    if (-not (Test-Path $stubExe)) { throw "Stub EXE missing: $stubExe" }

    # 3. Stage clean bin/ payload (exclude logs, config, local app_info/ExtData.json)
    Write-Host "[2/3] Compressing application payload from $binFull..."
    $stageDir = Join-Path $distFull "_installer_stage"
    $payloadZip = Join-Path $distFull "_payload.zip"
    if (Test-Path $stageDir) { Remove-Item -Recurse -Force $stageDir }
    if (Test-Path $payloadZip) { Remove-Item -Force $payloadZip }
    New-Item -ItemType Directory -Path $stageDir -Force | Out-Null

    Get-ChildItem -Path $binFull -Force | ForEach-Object {
        if ($_.Name -notin @("logs", "config", "app_info", "ExtData.json", "Uninstall.exe")) {
            Copy-Item -Path $_.FullName -Destination (Join-Path $stageDir $_.Name) -Recurse -Force
        }
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [System.IO.Compression.ZipFile]::CreateFromDirectory(
        $stageDir, $payloadZip, [System.IO.Compression.CompressionLevel]::Optimal, $false
    )
    Remove-Item -Recurse -Force $stageDir

    # 4. Append ZIP payload + 24-byte PDSINST1 footer onto setup stub
    Write-Host "[3/3] Packing single-file Setup EXE..."
    $outExeName = "PreserveDataStudio-$verTag-Windows.exe"
    $outExePath = Join-Path $distFull $outExeName
    if (Test-Path $outExePath) { Remove-Item -Force $outExePath }

    $stubBytes = [System.IO.File]::ReadAllBytes($stubExe)
    $zipInfo = Get-Item $payloadZip
    [uint64]$zipOffset = [uint64]$stubBytes.LongLength
    [uint64]$zipSize = [uint64]$zipInfo.Length
    $magic = [System.Text.Encoding]::ASCII.GetBytes("PDSINST1")

    $outStream = [System.IO.File]::Create($outExePath)
    try {
        $outStream.Write($stubBytes, 0, $stubBytes.Length)
        $zipStream = [System.IO.File]::OpenRead($payloadZip)
        try {
            $zipStream.CopyTo($outStream)
        } finally {
            $zipStream.Dispose()
        }
        $bw = New-Object System.IO.BinaryWriter($outStream)
        $bw.Write($zipOffset)
        $bw.Write($zipSize)
        $bw.Write($magic)
        $bw.Flush()
    } finally {
        $outStream.Dispose()
    }
    Remove-Item -Force $payloadZip

    $hash = (Get-FileHash -Path $outExePath -Algorithm SHA256).Hash.ToLowerInvariant()
    $shaFile = Join-Path $distFull "SETUP_SHA256.txt"
    [System.IO.File]::WriteAllText($shaFile, "$hash  $outExeName`n", [System.Text.UTF8Encoding]::new($false))

    $finalSizeMb = [math]::Round((Get-Item $outExePath).Length / 1MB, 2)
    Write-Host ""
    Write-Host "========================================================"
    Write-Host "  [SUCCESS] Created $outExeName ($finalSizeMb MB)"
    Write-Host "  Path:   $outExePath"
    Write-Host "  SHA256: $hash"
    Write-Host "========================================================"
}
finally {
    Pop-Location
}
