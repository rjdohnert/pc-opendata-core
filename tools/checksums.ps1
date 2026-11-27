param([string]$Directory = "")
$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($Directory)) {
    $Directory = Join-Path $Root "bin"
}
$Output = Join-Path $Directory "SHA256SUMS.txt"
Get-ChildItem $Directory -File |
    Where-Object Name -ne "SHA256SUMS.txt" |
    Sort-Object Name |
    ForEach-Object {
        $Hash = (Get-FileHash $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        "$Hash  $($_.Name)"
    } | Set-Content $Output -Encoding ascii
Write-Host "Wrote $Output"
