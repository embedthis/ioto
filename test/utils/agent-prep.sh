#!/usr/bin/env bash
#
#   agent-prep.sh - Build the state directory a scenario group runs the agent from
#
#   Runs in the group directory before agent-setup.sh. TM_HTTP and TM_HTTPS come from the group's
#   testme.json5. Builds the apps/unit state layout; the blended schema requires a prior "make". The
#   database is emptied each run so every soak starts from the same baseline.
#
set -e

UTILS="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$UTILS/../.." && pwd)"
UNIT="$ROOT/apps/unit"

: "${TM_HTTP:?TM_HTTP must be set in the group's testme.json5 environment}"
: "${TM_HTTPS:?TM_HTTPS must be set in the group's testme.json5 environment}"

if [ ! -f "$UNIT/state/config/schema.json5" ] ; then
    echo "Error: $UNIT/state/config/schema.json5 is missing. Run make first." >&2
    exit 1
fi

mkdir -p state/config state/db state/site/size state/site/upload state/tmp
rm -f state/db/* state/tmp/* state/site/upload/*

cp "$UTILS/agent/ioto.json5" state/config/ioto.json5
#   Login failure limit is off unless TM_MAX_FAILURES is set: the groups fail logins on purpose.
sed -e "s|@HTTP@|${TM_HTTP}|g" -e "s|@HTTPS@|${TM_HTTPS}|g" -e "s|@MAX_FAILURES@|${TM_MAX_FAILURES:-0}|g" \
    "$UTILS/agent/web.json5" > state/config/web.json5
#
#   Test accounts live here, not in apps/unit, so no shipped template carries a working credential.
#
cp "$UTILS/agent/db.json5" state/config/db.json5
cp "$UNIT/device.json5" state/config/device.json5
cp "$UNIT/state/config/schema.json5" state/config/schema.json5

if [ ! -f state/site/index.html ] ; then
    printf '<html><body><h1>Scenario test index</h1></body></html>\n' > state/site/index.html
fi

# Sized documents of 50-byte lines, as the web module's tests use
"$ROOT/bin/make-files" 20 state/site/size/1K.txt >/dev/null
"$ROOT/bin/make-files" 205 state/site/size/10K.txt >/dev/null
"$ROOT/bin/make-files" 2050 state/site/size/100K.txt >/dev/null
"$ROOT/bin/make-files" 21000 state/site/size/1M.txt >/dev/null

#
#   5 GB document for stress/huge.tst.c, only at depth 5+. Real bytes, not sparse. Reused if already sized.
#
HUGE=state/site/huge.txt
HUGE_SIZE=5368709120
if [ "${TESTME_DEPTH:-0}" -ge 5 ] ; then
    if [ ! -f "$HUGE" ] || [ "$(stat -f %z "$HUGE" 2>/dev/null || stat -c %s "$HUGE")" -ne "$HUGE_SIZE" ] ; then
        echo "      [Generate] $HUGE (5 GB)"
        rm -f "$HUGE"
        yes '0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcde' | head -c "$HUGE_SIZE" > "$HUGE"
    fi
fi
exit 0
