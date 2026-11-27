param(
    [string]$Nm = ""
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($Nm)) {
    $Nm = (Get-Command llvm-nm.exe -ErrorAction SilentlyContinue).Source
}
if ([string]::IsNullOrWhiteSpace($Nm)) {
    throw "llvm-nm.exe is required to verify public symbols."
}

$header = Get-Content (Join-Path $Root "include\opendatacore.h") -Raw
$expected = [regex]::Matches(
    $header, "opendata_[A-Za-z0-9_]+(?=\s*\()"
).Value | Sort-Object -Unique
$output = & $Nm "--extern-only" "--defined-only" `
    (Join-Path $Root "bin\libopendata.lib")
if ($LASTEXITCODE -ne 0) { throw "Symbol enumeration failed." }
foreach ($symbol in $expected) {
    if (-not ($output | Select-String -Pattern "(^|\s)$([regex]::Escape($symbol))$")) {
        throw "Missing public symbol: $symbol"
    }
}
Write-Host "Verified $($expected.Count) public symbols."
