#!/usr/bin/env sh
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
CONFIGURATION=${1:-release}
PROFILE=${2:-full}
CC_BIN=${CC:-cc}
EXTRA_CFLAGS=${CFLAGS:-}
EXTRA_LDFLAGS=${LDFLAGS:-}
mkdir -p "$ROOT/bin"

case "$CONFIGURATION" in
    debug) FLAGS="-O0 -g" ;;
    release) FLAGS="-O2 -DNDEBUG" ;;
    *) echo "Usage: $0 [release|debug]" >&2; exit 2 ;;
esac

case "$PROFILE" in
    minimal) PROFILE_FLAGS=-DOPENDATA_PROFILE_MINIMAL=1 ;;
    standard) PROFILE_FLAGS=-DOPENDATA_PROFILE_STANDARD=1 ;;
    full) PROFILE_FLAGS=-DOPENDATA_PROFILE_FULL=1 ;;
    *) echo "Usage: $0 [release|debug] [minimal|standard|full]" >&2; exit 2 ;;
esac

# shellcheck disable=SC2086
"$CC_BIN" \
    -std=c11 $FLAGS $PROFILE_FLAGS $EXTRA_CFLAGS \
    -Wall -Wextra -Wpedantic -Werror -pthread \
    -I"$ROOT/src/core" -I"$ROOT/include" \
    "$ROOT/src/core/util.c" \
    "$ROOT/src/json/json.c" \
    "$ROOT/src/search/fts.c" \
    "$ROOT/src/search/rtree.c" \
    "$ROOT/src/extensions/extensions.c" \
    "$ROOT/src/storage/storage.c" \
    "$ROOT/src/sql/sql.c" \
    "$ROOT/src/cli/shell.c" \
    "$ROOT/src/tests/selftest.c" \
    "$ROOT/src/cli/main.c" \
    -o "$ROOT/bin/opendatacore" $EXTRA_LDFLAGS \
    -ldl

echo "Installed $ROOT/bin/opendatacore"

AR_BIN=${AR:-ar}
OBJECT_DIR="$ROOT/build/release-objects"
mkdir -p "$OBJECT_DIR"
OBJECTS=
for SOURCE in \
    "$ROOT/src/core/util.c" \
    "$ROOT/src/json/json.c" \
    "$ROOT/src/search/fts.c" \
    "$ROOT/src/search/rtree.c" \
    "$ROOT/src/extensions/extensions.c" \
    "$ROOT/src/storage/storage.c" \
    "$ROOT/src/sql/sql.c" \
    "$ROOT/src/cli/shell.c"
do
    OBJECT="$OBJECT_DIR/$(basename "$SOURCE" .c).o"
    # shellcheck disable=SC2086
    "$CC_BIN" -std=c11 $FLAGS $PROFILE_FLAGS $EXTRA_CFLAGS \
        -Wall -Wextra -Wpedantic -Werror \
        -I"$ROOT/src/core" -I"$ROOT/include" -c "$SOURCE" -o "$OBJECT"
    OBJECTS="$OBJECTS $OBJECT"
done
# shellcheck disable=SC2086
"$AR_BIN" rcs "$ROOT/bin/libopendata.a" $OBJECTS
echo "Installed $ROOT/bin/libopendata.a"

"$CC_BIN" -std=c11 -Wall -Wextra -Wpedantic -Werror \
    -I"$ROOT/include" "$ROOT/src/tests/abi_test.c" \
    "$ROOT/bin/libopendata.a" -o "$ROOT/bin/abi-test" \
    $EXTRA_CFLAGS $EXTRA_LDFLAGS -ldl -pthread

for TEST in fault_test format_recovery_test concurrency_test; do
    # shellcheck disable=SC2086
    "$CC_BIN" -std=c11 $FLAGS $PROFILE_FLAGS $EXTRA_CFLAGS \
        -Wall -Wextra -Wpedantic -Werror -I"$ROOT/src/core" \
        -I"$ROOT/include" "$ROOT/src/tests/$TEST.c" \
        "$ROOT/bin/libopendata.a" -o "$ROOT/bin/$TEST" \
        $EXTRA_LDFLAGS -ldl -pthread
done
