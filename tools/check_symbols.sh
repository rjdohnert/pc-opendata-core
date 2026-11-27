#!/usr/bin/env sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
NM_BIN=${NM:-nm}
SYMBOLS="$ROOT/build/public-symbols.txt"
DEFINED="$ROOT/build/defined-symbols.txt"
mkdir -p "$ROOT/build"
grep -o 'opendata_[A-Za-z0-9_]*[[:space:]]*(' \
    "$ROOT/include/opendatacore.h" |
    sed 's/[[:space:]]*(//' | sort -u > "$SYMBOLS"
"$NM_BIN" -g --defined-only "$ROOT/bin/libopendata.a" |
    awk '{print $NF}' | sort -u > "$DEFINED"

while IFS= read -r symbol; do
    if ! grep -Fqx "$symbol" "$DEFINED"; then
        echo "Missing public symbol: $symbol" >&2
        exit 1
    fi
done < "$SYMBOLS"
echo "Verified $(wc -l < "$SYMBOLS" | tr -d ' ') public symbols."
rm -f "$SYMBOLS" "$DEFINED"
