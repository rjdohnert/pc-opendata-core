<#
.SYNOPSIS
    Builds the Linux RPM package for PC/OpenData Core using Azure Linux 4 in WSL.

.PARAMETER Distribution
    The WSL distribution name. Default: AzureLinux-4
#>
[CmdletBinding()]
param(
    [string]$Distribution = "AzureLinux-4"
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot

Write-Host "=== Building RPM package in WSL ($Distribution) ===" -ForegroundColor Cyan

# Check if WSL distribution is available
$distList = wsl.exe -l -q 2>$null
if ($LASTEXITCODE -ne 0) {
    throw "WSL command failed. Ensure WSL is enabled and running."
}

# Normalize distro list text
$found = $false
foreach ($line in ($distList -split "`r?`n")) {
    $clean = $line -replace '\0', ''
    if ($clean.Trim() -eq $Distribution) {
        $found = $true
        break
    }
}

if (-not $found) {
    throw "WSL distribution '$Distribution' not found. Available distributions:`n$distList"
}

# Run Linux build script in WSL
$wslPath = "/mnt/" + $Root.Substring(0, 1).ToLower() + $Root.Substring(2).Replace('\', '/')
$command = "cd `"$wslPath`" && bash ./Linux/build-rpm.sh"

Write-Host "Executing in WSL: $command" -ForegroundColor Gray
wsl.exe -d $Distribution -- bash -lc "$command"

if ($LASTEXITCODE -ne 0) {
    throw "RPM build failed with exit code $LASTEXITCODE."
}

Write-Host "RPM packaging succeeded. Packages located in dist/ and Linux/RPMS/." -ForegroundColor Green
