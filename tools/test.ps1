param(
    [string]$Compiler = ""
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$BinRoot = Join-Path $Root "bin"
if ([string]::IsNullOrWhiteSpace($Compiler)) {
    $Compiler = (Get-Command clang.exe -ErrorAction SilentlyContinue).Source
}
if ([string]::IsNullOrWhiteSpace($Compiler)) {
    throw "No C compiler found. Pass -Compiler <path-to-clang.exe>."
}

& "$BinRoot\opendatacore.exe" --self-test
if ($LASTEXITCODE -ne 0) { throw "Self-test failed." }
& "$BinRoot\opendatacore.exe" --stress-test
if ($LASTEXITCODE -ne 0) { throw "Stress-test failed." }
foreach ($Test in @("abi-test", "fault_test", "format_recovery_test",
                    "concurrency_test")) {
    & "$BinRoot\$Test.exe"
    if ($LASTEXITCODE -ne 0) { throw "$Test failed." }
}
& "$Root\tools\check_symbols.ps1" -Nm (
    Join-Path (Split-Path -Parent $Compiler) "llvm-nm.exe"
)

foreach ($Suffix in @("", ".wal", ".idx", ".lock")) {
    Remove-Item "opendatacore-selftest.pod$Suffix" -Force `
        -ErrorAction SilentlyContinue
}
& $Compiler "-std=c11" "-O2" "-Wall" "-Wextra" "-Wpedantic" "-Werror" `
    "$Root\amalgamation\opendatacore.c" `
    "-o" "$BinRoot\opendatacore-amalgamated.exe"
if ($LASTEXITCODE -ne 0) { throw "Amalgamation build failed." }
& "$BinRoot\opendatacore-amalgamated.exe" --self-test
if ($LASTEXITCODE -ne 0) { throw "Amalgamation self-test failed." }
