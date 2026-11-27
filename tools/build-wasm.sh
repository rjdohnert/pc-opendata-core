#!/usr/bin/env sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
"$ROOT/tools/amalgamate.sh"
mkdir -p "$ROOT/bin"
emcc "$ROOT/amalgamation/opendatacore.c" \
  -O3 -std=c11 -sWASM=1 -sENVIRONMENT=worker -sMODULARIZE=1 \
  -sEXPORT_ES6=1 -sEXPORT_NAME=createOpenDataCore -sFORCE_FILESYSTEM=1 \
  -sALLOW_MEMORY_GROWTH=1 \
  -sEXPORTED_FUNCTIONS='["_opendata_wasm_create","_opendata_wasm_execute","_opendata_wasm_close","_malloc","_free"]' \
  -sEXPORTED_RUNTIME_METHODS='["FS","allocateUTF8"]' -pthread \
  -o "$ROOT/bin/opendatacore.wasm.js"
echo "Installed $ROOT/bin/opendatacore.wasm.js"
