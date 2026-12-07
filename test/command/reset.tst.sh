#!/usr/bin/env bash
#
#   reset.tst.sh - A factory reset (--reset) leaves no copy of the old database
#
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
BIN="$ROOT/build/bin"
SCRATCH="$(pwd)/.testme/reset"
PORT=4466
MARKER='old-owner-record'

status=0

. "$ROOT/test/utils/app-copy.sh"

fail() {
    echo "✗ $*" >&2
    status=1
}

if [ ! -x "$BIN/ioto-http" ] ; then
    echo "✗ ioto-http is not built" >&2
    exit 1
fi
if ! copyApp http "$SCRATCH" ; then
    echo "✗ cannot make a scratch copy of the http app" >&2
    exit 1
fi
DIR=$SCRATCH/apps/http
DB=$DIR/state/db/device.db

for suffix in .jnl .save .corrupt .sync ; do
    echo "$MARKER" > "$DB$suffix"
done

(cd "$DIR" && exec "$BIN/ioto-http" --reset --exit 1 --listen "['http://127.0.0.1:${PORT}']" \
    > "$DIR/ioto.out" 2>&1)
rc=$?
if [ $rc -ne 0 ] ; then
    fail "ioto-http --reset exited with status $rc"
    sed -n '1,40p' "$DIR/ioto.out" >&2
fi
for suffix in .save .corrupt .sync ; do
    if [ -e "$DB$suffix" ] ; then
        fail "device.db$suffix survived the reset"
    fi
done
for file in "$DB" "$DB.jnl" ; do
    if [ -e "$file" ] && grep -q "$MARKER" "$file" ; then
        fail "$(basename "$file") still holds the old records"
    fi
done

if [ $status -eq 0 ] ; then
    rm -rf "$SCRATCH"
fi
exit $status
