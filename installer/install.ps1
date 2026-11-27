<#
.SYNOPSIS
    Installs PC/OpenData Core binary and library to the specified directory and adds to PATH.

.DESCRIPTION
    Installs opendatacore.exe and libopendata.lib (plus optional tools and headers)
    into C:\Program Files\OpenDataCore\bin (or a user-specified path) and updates the
    system PATH environment variable.

.PARAMETER TargetDir
    The target directory where binaries and libraries will be placed.
    Default: C:\Program Files\OpenDataCore\bin

.PARAMETER AddToPath
    Whether to add the TargetDir to the environment PATH.
    Default: $true

.PARAMETER PathScope
    The environment scope for PATH modification: 'Machine' (System PATH) or 'User'.
    Default: Machine

.PARAMETER IncludeHeaders
    Whether to also install the C header files into an adjacent 'include' directory.
    Default: $true

.PARAMETER NoElevation
    Prevents automatic UAC elevation prompt if not running as Administrator.

.EXAMPLE
    .\install.ps1
    Installs opendatacore.exe and libopendata.lib to C:\Program Files\OpenDataCore\bin and adds to System PATH.

.EXAMPLE
    .\install.ps1 -TargetDir "$env:LOCALAPPDATA\OpenDataCore\bin" -PathScope User
    Installs to a local user folder without requiring administrator privileges.
#>
[CmdletBinding()]
param(
    [string]$TargetDir = "C:\Program Files\OpenDataCore\bin",
    $AddToPath = $true,
    [ValidateSet("Machine", "User")]
    [string]$PathScope = "Machine",
    $IncludeHeaders = $true,
    [switch]$NoElevation
)

$ErrorActionPreference = "Stop"

if ($AddToPath -is [string]) {
    $AddToPath = ($AddToPath -notin @("false", "0", "$false", "no"))
} else {
    $AddToPath = [bool]$AddToPath
}
if ($IncludeHeaders -is [string]) {
    $IncludeHeaders = ($IncludeHeaders -notin @("false", "0", "$false", "no"))
} else {
    $IncludeHeaders = [bool]$IncludeHeaders
}

# Sanitize TargetDir: fix any accidental pipe characters ('|' -> '\')
$TargetDir = $TargetDir -replace '\|', '\'
$TargetDir = [System.IO.Path]::GetFullPath($TargetDir)

# Check if target requires administrative elevation
$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$requiresAdmin = ($PathScope -eq "Machine" -and $AddToPath) -or ($TargetDir.StartsWith("C:\Program Files", [System.StringComparison]::OrdinalIgnoreCase))

if ($requiresAdmin -and -not $isAdmin) {
    if (-not $NoElevation) {
        Write-Host "Elevated permissions are required to install to '$TargetDir' and modify System PATH." -ForegroundColor Yellow
        Write-Host "Requesting administrative privileges..." -ForegroundColor Cyan
        try {
            $argList = @(
                "-NoProfile",
                "-ExecutionPolicy", "Bypass",
                "-File", "`"$PSCommandPath`"",
                "-TargetDir", "`"$TargetDir`"",
                "-PathScope", $PathScope
            )
            if ($AddToPath) { $argList += "-AddToPath" }
            if ($IncludeHeaders) { $argList += "-IncludeHeaders" }
            $argList += "-NoElevation"

            $proc = Start-Process -FilePath "powershell.exe" -ArgumentList $argList -Verb RunAs -PassThru -Wait
            if ($proc.ExitCode -eq 0) {
                Write-Host "Installation completed successfully via elevated session." -ForegroundColor Green
                exit 0
            } else {
                Write-Warning "Elevated installer exited with code $($proc.ExitCode)."
                exit $proc.ExitCode
            }
        } catch {
            Write-Warning "Failed to launch elevated process: $($_.Exception.Message)"
        }
    }
    Write-Error @"
Administrator privileges are required to install into:
  $TargetDir
and update the $PathScope PATH.

Please run PowerShell as Administrator, or specify a non-protected target:
  .\install.ps1 -TargetDir `"`$env:LOCALAPPDATA\OpenDataCore\bin`" -PathScope User
"@
    exit 1
}

Write-Host "=== PC/OpenData Core Installer ===" -ForegroundColor Cyan
Write-Host "Target Directory : $TargetDir"
Write-Host "Update PATH      : $AddToPath ($PathScope)"

# Locate source directories
$ScriptRoot = $PSScriptRoot
$CandidateBinDirs = @(
    (Join-Path $ScriptRoot "bin"),
    (Join-Path (Split-Path $ScriptRoot -Parent) "bin"),
    $ScriptRoot
)
$CandidateIncludeDirs = @(
    (Join-Path $ScriptRoot "include"),
    (Join-Path (Split-Path $ScriptRoot -Parent) "include")
)

$SourceBinDir = $null
foreach ($dir in $CandidateBinDirs) {
    if ((Test-Path (Join-Path $dir "opendatacore.exe")) -or (Test-Path (Join-Path $dir "libopendata.lib"))) {
        $SourceBinDir = $dir
        break
    }
}

if (-not $SourceBinDir) {
    throw "Source binaries not found. Expected 'opendatacore.exe' or 'libopendata.lib' in one of: $($CandidateBinDirs -join ', ')"
}

Write-Host "Source Directory : $SourceBinDir"

# Create target directory
if (-not (Test-Path $TargetDir)) {
    Write-Host "Creating directory: $TargetDir" -ForegroundColor Gray
    New-Item -ItemType Directory -Path $TargetDir -Force | Out-Null
}

# Files to copy
$PrimaryFiles = @("opendatacore.exe", "libopendata.lib")
$OptionalFiles = @("opendatacore-amalgamated.exe", "libopendata.a", "opendatacore.pdb", "abi-test.exe", "SHA256SUMS.txt")

$InstalledCount = 0
foreach ($file in $PrimaryFiles) {
    $src = Join-Path $SourceBinDir $file
    if (Test-Path $src) {
        $dst = Join-Path $TargetDir $file
        Copy-Item -Path $src -Destination $dst -Force
        Write-Host "  [OK] Installed $file -> $dst" -ForegroundColor Green
        $InstalledCount++
    } else {
        Write-Warning "Primary file '$file' not found in $SourceBinDir."
    }
}

foreach ($file in $OptionalFiles) {
    $src = Join-Path $SourceBinDir $file
    if (Test-Path $src) {
        $dst = Join-Path $TargetDir $file
        Copy-Item -Path $src -Destination $dst -Force
        Write-Host "  [OK] Installed $file -> $dst" -ForegroundColor Gray
        $InstalledCount++
    }
}

# Install C Headers if requested
if ($IncludeHeaders) {
    $SourceIncludeDir = $null
    foreach ($dir in $CandidateIncludeDirs) {
        if (Test-Path (Join-Path $dir "opendatacore.h")) {
            $SourceIncludeDir = $dir
            break
        }
    }
    if ($SourceIncludeDir) {
        $TargetIncludeDir = Join-Path (Split-Path $TargetDir -Parent) "include"
        if (-not (Test-Path $TargetIncludeDir)) {
            New-Item -ItemType Directory -Path $TargetIncludeDir -Force | Out-Null
        }
        Get-ChildItem -Path $SourceIncludeDir -Filter "*.h" | ForEach-Object {
            $dst = Join-Path $TargetIncludeDir $_.Name
            Copy-Item -Path $_.FullName -Destination $dst -Force
            Write-Host "  [OK] Installed header $($_.Name) -> $dst" -ForegroundColor Gray
        }
    }
}

# Update PATH
if ($AddToPath) {
    try {
        $targetEnum = [System.Enum]::Parse([System.EnvironmentVariableTarget], $PathScope)
        $currentPath = [System.Environment]::GetEnvironmentVariable("PATH", $targetEnum)
        if (-not $currentPath) { $currentPath = "" }
        
        $pathEntries = $currentPath -split ';' | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }
        $normalizedTarget = $TargetDir.TrimEnd('\', '/')
        
        $alreadyInPath = $false
        foreach ($entry in $pathEntries) {
            if ($entry.TrimEnd('\', '/') -eq $normalizedTarget) {
                $alreadyInPath = $true
                break
            }
        }
        
        if (-not $alreadyInPath) {
            $newPath = if ([string]::IsNullOrWhiteSpace($currentPath)) { $TargetDir } else { "$currentPath;$TargetDir" }
            [System.Environment]::SetEnvironmentVariable("PATH", $newPath, $targetEnum)
            Write-Host "[OK] Added '$TargetDir' to $PathScope PATH." -ForegroundColor Green
            
            # Broadcast setting change so explorer and open apps see the new PATH
            try {
                Add-Type -Namespace Win32Installer -Name NativeMethods -MemberDefinition @'
                    [System.Runtime.InteropServices.DllImport("user32.dll", SetLastError = true, CharSet = System.Runtime.InteropServices.CharSet.Auto)]
                    public static extern IntPtr SendMessageTimeout(IntPtr hWnd, uint Msg, UIntPtr wParam, string lParam, uint fuFlags, uint uTimeout, out UIntPtr lpdwResult);
'@ -ErrorAction SilentlyContinue | Out-Null
                $HWND_BROADCAST = [IntPtr]0xffff
                $WM_SETTINGCHANGE = 0x001a
                $res = [UIntPtr]::Zero
                [Win32Installer.NativeMethods]::SendMessageTimeout($HWND_BROADCAST, $WM_SETTINGCHANGE, [UIntPtr]::Zero, "Environment", 2, 5000, [ref]$res) | Out-Null
            } catch {}
        } else {
            Write-Host "[OK] '$TargetDir' is already present in $PathScope PATH." -ForegroundColor Cyan
        }
        
        # Also update current session PATH
        if (($env:PATH -split ';') -notcontains $TargetDir) {
            $env:PATH = "$TargetDir;$env:PATH"
        }
    } catch {
        Write-Warning "Failed to update $PathScope PATH: $($_.Exception.Message)"
    }
}

# Verify installation
$installedExe = Join-Path $TargetDir "opendatacore.exe"
if (Test-Path $installedExe) {
    try {
        $ver = & $installedExe --version 2>&1
        Write-Host "`nInstalled Version Information:" -ForegroundColor Cyan
        $ver | ForEach-Object { Write-Host "  $_" -ForegroundColor Gray }
    } catch {
        Write-Warning "Installed binary test failed: $($_.Exception.Message)"
    }
}

Write-Host "`nInstallation finished successfully ($InstalledCount files placed)." -ForegroundColor Green
