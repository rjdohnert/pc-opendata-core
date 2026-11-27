<#
.SYNOPSIS
    Uninstalls PC/OpenData Core and removes it from the PATH environment variable.

.PARAMETER TargetDir
    The directory to uninstall. Default: C:\Program Files\OpenDataCore\bin

.PARAMETER RemoveFromPath
    Whether to remove TargetDir from PATH. Default: $true

.PARAMETER PathScope
    Environment scope to clean: 'Machine' or 'User'. Default: Machine
#>
[CmdletBinding()]
param(
    [string]$TargetDir = "C:\Program Files\OpenDataCore\bin",
    $RemoveFromPath = $true,
    [ValidateSet("Machine", "User")]
    [string]$PathScope = "Machine",
    [switch]$NoElevation
)

$ErrorActionPreference = "Stop"

if ($RemoveFromPath -is [string]) {
    $RemoveFromPath = ($RemoveFromPath -notin @("false", "0", "$false", "no"))
} else {
    $RemoveFromPath = [bool]$RemoveFromPath
}
$TargetDir = $TargetDir -replace '\|', '\'
$TargetDir = [System.IO.Path]::GetFullPath($TargetDir)

$isAdmin = ([Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
$requiresAdmin = ($PathScope -eq "Machine" -and $RemoveFromPath) -or ($TargetDir.StartsWith("C:\Program Files", [System.StringComparison]::OrdinalIgnoreCase))

if ($requiresAdmin -and -not $isAdmin) {
    if (-not $NoElevation) {
        Write-Host "Elevated permissions are required to uninstall from '$TargetDir'." -ForegroundColor Yellow
        try {
            $proc = Start-Process -FilePath "powershell.exe" -ArgumentList @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", "`"$PSCommandPath`"", "-TargetDir", "`"$TargetDir`"", "-PathScope", $PathScope, "-RemoveFromPath", "$RemoveFromPath", "-NoElevation") -Verb RunAs -PassThru -Wait
            exit $proc.ExitCode
        } catch {
            Write-Warning "Failed to launch elevated process: $($_.Exception.Message)"
        }
    }
    Write-Error "Administrator privileges required to uninstall from '$TargetDir' or update $PathScope PATH. Please run as Administrator."
    exit 1
}

Write-Host "=== PC/OpenData Core Uninstaller ===" -ForegroundColor Cyan

# Remove from PATH
if ($RemoveFromPath) {
    try {
        $targetEnum = [System.Enum]::Parse([System.EnvironmentVariableTarget], $PathScope)
        $currentPath = [System.Environment]::GetEnvironmentVariable("PATH", $targetEnum)
        if ($currentPath) {
            $normalizedTarget = $TargetDir.TrimEnd('\', '/')
            $entries = $currentPath -split ';' | Where-Object {
                -not [string]::IsNullOrWhiteSpace($_) -and ($_.TrimEnd('\', '/') -ne $normalizedTarget)
            }
            $newPath = $entries -join ';'
            [System.Environment]::SetEnvironmentVariable("PATH", $newPath, $targetEnum)
            Write-Host "[OK] Removed '$TargetDir' from $PathScope PATH." -ForegroundColor Green
        }
    } catch {
        Write-Warning "Could not update PATH: $($_.Exception.Message)"
    }
}

# Remove directory
if (Test-Path $TargetDir) {
    Remove-Item -Path $TargetDir -Recurse -Force
    Write-Host "[OK] Removed directory: $TargetDir" -ForegroundColor Green
    
    # Clean up parent directory if empty
    $parent = Split-Path $TargetDir -Parent
    if ((Test-Path $parent) -and ((Get-ChildItem $parent).Count -eq 0)) {
        Remove-Item -Path $parent -Force
        Write-Host "[OK] Removed empty parent: $parent" -ForegroundColor Gray
    }
} else {
    Write-Host "Directory '$TargetDir' does not exist." -ForegroundColor Gray
}

Write-Host "Uninstallation complete." -ForegroundColor Green
