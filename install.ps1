<#
.SYNOPSIS
    Installs PC/OpenData Core binary and library to C:\Program Files\OpenDataCore\bin and adds to PATH.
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

$installerScript = Join-Path $PSScriptRoot "installer\install.ps1"
if (-not (Test-Path $installerScript)) {
    $installerScript = Join-Path $PSScriptRoot "install.ps1"
}
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installerScript @PSBoundParameters
