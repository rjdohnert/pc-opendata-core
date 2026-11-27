#!/usr/bin/env sh
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
DIRECTORY=${1:-"$ROOT/bin"}
cd "$DIRECTORY"
find . -maxdepth 1 -type f ! -name SHA256SUMS.txt -print |
    sort |
    sed 's|^\./||' |
    xargs sha256sum > SHA256SUMS.txt
echo "Wrote $DIRECTORY/SHA256SUMS.txt"
