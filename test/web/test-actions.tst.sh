#!/usr/bin/env bash
#
#   test-actions.tst.sh - The /test action table is not reachable unless it was asked for
#
#   The test action table is unauthenticated, so a server started without --test-actions must answer
#   404 for every route. Starts its own server on a private port; the shared one uses the flag.
#
set -u

PORT=4973
CONFIG=web.json5
LOG=tmp/test-actions.log

command -v web >/dev/null 2>&1 || { echo "SKIP: the web command is not on PATH" ; exit 77 ; }
mkdir -p tmp

web --config $CONFIG --listen $PORT --quiet > "$LOG" 2>&1 &
PID=$!
trap 'kill $PID 2>/dev/null' EXIT

for _ in $(seq 1 50) ; do
    if curl -fsS -o /dev/null "http://127.0.0.1:${PORT}/index.html" 2>/dev/null ; then
        break
    fi
    sleep 0.1
done

if ! kill -0 $PID 2>/dev/null ; then
    echo "✗ the server did not stay up"
    cat "$LOG"
    exit 1
fi

status=0

#
#   Every route webTestInit adds. A 404 is the pass: the route is not in the table.
#
for path in /test/show /test/bulk /test/recurse /test/upload ; do
    code=$(curl -s -o /dev/null -w '%{http_code}' "http://127.0.0.1:${PORT}${path}" 2>/dev/null)
    if [ "$code" = "404" ] ; then
        echo "✓ ${path} is not registered (404)"
    else
        echo "✗ ${path} answered ${code}, so the test actions are registered without --test-actions"
        status=1
    fi
done

#
#   /test/crash/null is a deliberate null dereference, so check the server is still alive
#
curl -s -o /dev/null -m 5 "http://127.0.0.1:${PORT}/test/crash/null" 2>/dev/null
sleep 0.3
if kill -0 $PID 2>/dev/null ; then
    echo "✓ the server survived /test/crash/null"
else
    echo "✗ /test/crash/null terminated the server, so the crash action is registered"
    status=1
fi

exit $status
