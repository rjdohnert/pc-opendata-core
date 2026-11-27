param(
    [ValidateSet("debug", "release")]
    [string]$Configuration = "release",
    [string]$Compiler = "",
    [ValidateSet("minimal", "standard", "full")]
    [string]$Profile = "full"
)

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$SourceRoot = Join-Path $Root "src"
$IncludeRoot = Join-Path $Root "include"
$BinRoot = Join-Path $Root "bin"
New-Item -ItemType Directory -Force -Path $BinRoot | Out-Null

if ([string]::IsNullOrWhiteSpace($Compiler)) {
    $Compiler = (Get-Command clang.exe -ErrorAction SilentlyContinue).Source
}
if ([string]::IsNullOrWhiteSpace($Compiler)) {
    throw "No C compiler found. Pass -Compiler <path-to-clang.exe>."
}

$Sources = @(
    "$SourceRoot\core\util.c",
    "$SourceRoot\json\json.c",
    "$SourceRoot\search\fts.c",
    "$SourceRoot\search\rtree.c",
    "$SourceRoot\extensions\extensions.c",
    "$SourceRoot\storage\storage.c",
    "$SourceRoot\sql\sql.c",
    "$SourceRoot\cli\shell.c",
    "$SourceRoot\tests\selftest.c",
    "$SourceRoot\cli\main.c"
)

$Flags = @(
    "-std=c11", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
    "-I", "$SourceRoot\core", "-I", $IncludeRoot
)
$ProfileDefines = switch ($Profile) {
    "minimal" { @("-DOPENDATA_PROFILE_MINIMAL=1") }
    "standard" { @("-DOPENDATA_PROFILE_STANDARD=1") }
    default { @("-DOPENDATA_PROFILE_FULL=1") }
}
$Flags += $ProfileDefines
if ($Configuration -eq "debug") {
    $Flags += @("-O0", "-g")
} else {
    $Flags += @("-O2", "-DNDEBUG")
}

$Output = Join-Path $BinRoot "opendatacore.exe"
& $Compiler @Flags @Sources "-o" $Output
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE."
}
Write-Host "Installed $Output"

$Archiver = Join-Path (Split-Path -Parent $Compiler) "llvm-ar.exe"
if (Test-Path $Archiver) {
    $ObjectRoot = Join-Path $Root "build\release-objects"
    New-Item -ItemType Directory -Force -Path $ObjectRoot | Out-Null
    $Objects = @()
    foreach ($Source in $Sources) {
        if ($Source -like "*\cli\main.c" -or $Source -like "*\tests\selftest.c") {
            continue
        }
        $Object = Join-Path $ObjectRoot (([IO.Path]::GetFileNameWithoutExtension($Source)) + ".o")
        & $Compiler @Flags "-c" $Source "-o" $Object
        if ($LASTEXITCODE -ne 0) { throw "Object compilation failed." }
        $Objects += $Object
    }
    $Archive = Join-Path $BinRoot "libopendata.lib"
    & $Archiver "rcs" $Archive @Objects
    if ($LASTEXITCODE -ne 0) { throw "Archive creation failed." }
    Write-Host "Installed $Archive"

    & $Compiler "-std=c11" "-Wall" "-Wextra" "-Wpedantic" "-Werror" `
        "-I" $IncludeRoot "$SourceRoot\tests\abi_test.c" `
        $Archive "-o" "$BinRoot\abi-test.exe"
    if ($LASTEXITCODE -ne 0) { throw "ABI test compilation failed." }

    foreach ($Test in @("fault_test", "format_recovery_test", "concurrency_test")) {
        & $Compiler @Flags "-I" "$SourceRoot\core" "-I" $IncludeRoot `
            "$SourceRoot\tests\$Test.c" $Archive `
            "-o" "$BinRoot\$Test.exe"
        if ($LASTEXITCODE -ne 0) { throw "$Test compilation failed." }
    }
}
