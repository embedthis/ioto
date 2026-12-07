#!/usr/bin/env bash
#
#   vendored.tst.sh - Fail the suite when a vendored copy diverges from the module that owns it
#
#   Source distributions omit the guard scripts. A guard returns 2 when its inputs are absent.
#
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
status=0

check() {
    local name="$1" script="$2"
    shift 2
    local output rc

    if [ ! -f "$script" ]; then
        echo "✓ $name: skipped, $(basename "$script") is not present in this tree"
        return
    fi
    output=$(bash "$script" "$@" 2>&1)
    rc=$?

    echo "$output"
    case "$rc" in
    0) echo "✓ $name: vendored copies match their sources" ;;
    2) echo "✓ $name: skipped, the sources it compares are not present in this tree" ;;
    *) echo "✗ $name: a vendored copy diverges from the module that owns it" >&2
       status=1 ;;
    esac
}

check check-amalgamation "$ROOT/bin/check-amalgamation.sh"
check sync-tests         "$ROOT/bin/sync-tests.sh" --check
check check-published    "$ROOT/bin/check-published.sh"

exit $status
