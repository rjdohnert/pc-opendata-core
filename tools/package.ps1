<#
.SYNOPSIS
    Packages PC/OpenData Core into a distributable release ZIP archive.

.PARAMETER OutputDir
    Destination folder for the generated ZIP file. Default: <RepoRoot>\dist

.PARAMETER ZipName
    Name of the release zip. Default: OpenDataCore-27.04-windows-x64.zip

.PARAMETER SkipBuild
    Skip running tools\build.ps1 before packaging.
#>
[CmdletBinding()]
param(
    [string]$OutputDir = "",
    [string]$ZipName = "OpenDataCore-27.04-windows-x64.zip",
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot

if ([string]::IsNullOrWhiteSpace($OutputDir)) {
    $OutputDir = Join-Path $Root "dist"
}

Write-Host "=== Packaging PC/OpenData Core Release ===" -ForegroundColor Cyan

# 1. Build release binaries if not skipped
if (-not $SkipBuild) {
    Write-Host "`n[1/5] Building release profile..." -ForegroundColor Yellow
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "build.ps1") -Configuration release -Profile full
    if ($LASTEXITCODE -ne 0) { throw "Build failed with exit code $LASTEXITCODE." }
}

# 2. Update checksums
Write-Host "`n[2/5] Calculating SHA-256 integrity checksums..." -ForegroundColor Yellow
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot "checksums.ps1")
if ($LASTEXITCODE -ne 0) { throw "Checksum generation failed." }

# 3. Create staging area
Write-Host "`n[3/5] Staging distribution files..." -ForegroundColor Yellow
$StageDir = Join-Path $Root "build\stage\opendatacore"
if (Test-Path $StageDir) {
    Remove-Item -Path $StageDir -Recurse -Force
}
New-Item -ItemType Directory -Path $StageDir -Force | Out-Null

$StageBin = Join-Path $StageDir "bin"
$StageInclude = Join-Path $StageDir "include"
$StageInstaller = Join-Path $StageDir "installer"
$StageAmalgamation = Join-Path $StageDir "amalgamation"

New-Item -ItemType Directory -Path $StageBin -Force | Out-Null
New-Item -ItemType Directory -Path $StageInclude -Force | Out-Null
New-Item -ItemType Directory -Path $StageInstaller -Force | Out-Null
New-Item -ItemType Directory -Path $StageAmalgamation -Force | Out-Null

# Copy binaries and libs
$BinSource = Join-Path $Root "bin"
$BinFiles = @(
    "opendatacore.exe",
    "opendatacore-amalgamated.exe",
    "libopendata.lib",
    "libopendata.a",
    "opendatacore.pdb",
    "abi-test.exe",
    "fault_test.exe",
    "format_recovery_test.exe",
    "concurrency_test.exe",
    "SHA256SUMS.txt"
)
foreach ($bf in $BinFiles) {
    $src = Join-Path $BinSource $bf
    if (Test-Path $src) {
        Copy-Item -Path $src -Destination $StageBin -Force
        Write-Host "  + bin/$bf" -ForegroundColor Gray
    }
}

# Copy headers
Get-ChildItem -Path (Join-Path $Root "include") -Filter "*.h" | ForEach-Object {
    Copy-Item -Path $_.FullName -Destination $StageInclude -Force
    Write-Host "  + include/$($_.Name)" -ForegroundColor Gray
}

# Copy installer scripts
$InstallerSource = Join-Path $Root "installer"
Get-ChildItem -Path $InstallerSource -File | ForEach-Object {
    Copy-Item -Path $_.FullName -Destination $StageInstaller -Force
    # Also place installer scripts at the root of the archive for convenience
    Copy-Item -Path $_.FullName -Destination $StageDir -Force
    Write-Host "  + $($_.Name)" -ForegroundColor Gray
}

# Copy amalgamation
$AmalgamationSource = Join-Path $Root "amalgamation\opendatacore.c"
if (Test-Path $AmalgamationSource) {
    Copy-Item -Path $AmalgamationSource -Destination $StageAmalgamation -Force
    Write-Host "  + amalgamation/opendatacore.c" -ForegroundColor Gray
}

# Copy documentation and license
$Docs = @("license.txt", "readme.md", "user_guide.md", "DEVELOPER.md", "ARCHITECTURE.md")
foreach ($doc in $Docs) {
    $src = Join-Path $Root $doc
    if (Test-Path $src) {
        Copy-Item -Path $src -Destination $StageDir -Force
        Write-Host "  + $doc" -ForegroundColor Gray
    }
}

# 4. Generate release zip
Write-Host "`n[4/5] Creating release ZIP archive..." -ForegroundColor Yellow
if (-not (Test-Path $OutputDir)) {
    New-Item -ItemType Directory -Path $OutputDir -Force | Out-Null
}

$ZipPath = Join-Path $OutputDir $ZipName
if (Test-Path $ZipPath) {
    Remove-Item -Path $ZipPath -Force
}

$ProgressPreference = 'SilentlyContinue'
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($StageDir, $ZipPath, [System.IO.Compression.CompressionLevel]::Optimal, $false)

# Also create opendatacore-release.zip as an alias/convenience name
$GenericZip = Join-Path $OutputDir "opendatacore-release.zip"
Copy-Item -Path $ZipPath -Destination $GenericZip -Force

# Also copy to root for immediate visibility if OutputDir is dist
$RootZip = Join-Path $Root $ZipName
Copy-Item -Path $ZipPath -Destination $RootZip -Force

# 5. Summary and checksums
Write-Host "`n[5/5] Release package created successfully!" -ForegroundColor Green
$ZipItem = Get-Item $ZipPath
$ZipHash = (Get-FileHash $ZipPath -Algorithm SHA256).Hash.ToLowerInvariant()
$ZipSizeMB = [math]::Round($ZipItem.Length / 1MB, 2)

Write-Host "Archive File : $($ZipItem.FullName)" -ForegroundColor Cyan
Write-Host "Archive Size : $ZipSizeMB MB ($($ZipItem.Length) bytes)"
Write-Host "SHA-256      : $ZipHash"
Write-Host "Aliases      : $GenericZip"
Write-Host "               $RootZip"
