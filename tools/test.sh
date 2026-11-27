#!/usr/bin/env sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
CC_BIN=${CC:-cc}
EXTRA_CFLAGS=${CFLAGS:-}
EXTRA_LDFLAGS=${LDFLAGS:-}

"$ROOT/bin/opendatacore" --self-test
"$ROOT/bin/opendatacore" --stress-test
"$ROOT/bin/abi-test"
"$ROOT/bin/fault_test"
"$ROOT/bin/format_recovery_test"
"$ROOT/bin/concurrency_test"
sh "$ROOT/tools/check_symbols.sh"

rm -f opendatacore-selftest.pod opendatacore-selftest.pod.wal \
    opendatacore-selftest.pod.idx opendatacore-selftest.pod.lock
# shellcheck disable=SC2086
"$CC_BIN" -D_POSIX_C_SOURCE=200809L -std=c11 $EXTRA_CFLAGS -O2 -pthread \
    -Wall -Wextra -Wpedantic -Werror \
    "$ROOT/amalgamation/opendatacore.c" \
    -o "$ROOT/bin/opendatacore-amalgamated" $EXTRA_LDFLAGS -ldl
"$ROOT/bin/opendatacore-amalgamated" --self-test
