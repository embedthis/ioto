#!/usr/bin/env bash
#
#   secrets.tst.sh - Fail the suite when private key material is committed outside certs/
#
#   This checks commits; bin/make-dist separately refuses to pack key material. Exit 2 from the
#   script means there is nothing to scan (no git index or bin/check-secrets.sh) and is a skip.
#
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SCRIPT="$ROOT/bin/check-secrets.sh"

if [ ! -f "$SCRIPT" ]; then
    echo "✓ secrets: skipped, check-secrets.sh is not present in this tree"
    exit 0
fi

output=$(bash "$SCRIPT" --index 2>&1)
rc=$?
echo "$output"

case "$rc" in
0) echo "✓ secrets: no private key material outside certs/" ; exit 0 ;;
2) echo "✓ secrets: skipped, there is no git index to scan in this tree" ; exit 0 ;;
*) echo "✗ secrets: private key material is committed outside certs/" >&2 ; exit 1 ;;
esac
