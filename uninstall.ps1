<#
.SYNOPSIS
    Uninstalls PC/OpenData Core and removes it from the PATH environment variable.
#>
[CmdletBinding()]
param(
    [string]$TargetDir = "C:\Program Files\OpenDataCore\bin",
    $RemoveFromPath = $true,
    [ValidateSet("Machine", "User")]
    [string]$PathScope = "Machine",
    [switch]$NoElevation
)

$uninstallerScript = Join-Path $PSScriptRoot "installer\uninstall.ps1"
if (-not (Test-Path $uninstallerScript)) {
    $uninstallerScript = Join-Path $PSScriptRoot "uninstall.ps1"
}
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $uninstallerScript @PSBoundParameters
