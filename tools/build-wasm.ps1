param([string]$Compiler = "emcc")

$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$Input = Join-Path $Root "amalgamation\opendatacore.c"
$Output = Join-Path $Root "bin\opendatacore.wasm.js"
New-Item -ItemType Directory -Force -Path (Join-Path $Root "bin") | Out-Null
& (Join-Path $PSScriptRoot "amalgamate.ps1")
& $Compiler $Input -O3 -std=c11 -sWASM=1 -sENVIRONMENT=worker `
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createOpenDataCore `
    -sFORCE_FILESYSTEM=1 -sALLOW_MEMORY_GROWTH=1 `
    -sEXPORTED_FUNCTIONS='["_opendata_wasm_create","_opendata_wasm_execute","_opendata_wasm_close","_malloc","_free"]' `
    -sEXPORTED_RUNTIME_METHODS='["FS","allocateUTF8"]' -pthread -o $Output
if ($LASTEXITCODE -ne 0) { throw "Wasm build failed." }
Write-Host "Installed $Output"
