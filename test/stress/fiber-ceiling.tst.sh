#!/usr/bin/env bash
#
#   fiber-ceiling.tst.sh - Slow connections well inside web.limits.connections must not deny service
#
#   The web server holds one fiber per connection, so the fiber pool must be sized from
#   web.limits.connections. HOLDERS is well below the configured connections; an ordinary request must
#   still be served while they are held mid-request. Not tested: how long one slow peer may hold a fiber.
#
set -u

ENDPOINT="${TM_HTTP:-http://localhost:4480}"
#   127.0.0.1: the listener binds IPv4 and localhost may resolve to ::1 first
HOSTNAME_=$(echo "$ENDPOINT" | sed -e 's|http://||' -e 's|:.*||')
HOST=127.0.0.1
PORT=$(echo "$ENDPOINT" | sed -e 's|.*:||')
HOLDERS=12
status=0

#   Bypass any environment proxy for loopback
curl_() {
    curl --noproxy '*' "$@"
}

alive() {
    [ "$(curl_ -s -o /dev/null -m 5 -w '%{http_code}' "${ENDPOINT}/index.html" 2>/dev/null)" = "200" ]
}

command -v nc >/dev/null 2>&1 || { echo "SKIP: nc is not available" ; exit 77 ; }

for _ in $(seq 1 100) ; do
    alive && break
    sleep 0.1
done
if ! alive ; then
    echo "✗ the agent is not answering on ${ENDPOINT} before the test starts"
    exit 1
fi

#
#   Each holder sends headers declaring a large body, then one byte, then stalls, holding its fiber.
#
PIDS=""
for i in $(seq 1 $HOLDERS) ; do
    (
        printf 'POST /api/public/upload HTTP/1.1\r\nHost: %s\r\nContent-Length: 1000000\r\n\r\nA' "$HOSTNAME_"
        sleep 20
    ) | nc "$HOST" "$PORT" > /dev/null 2>&1 &
    PIDS="$PIDS $!"
done

cleanup() {
    for p in $PIDS ; do
        kill -9 "$p" 2>/dev/null
    done
}
trap cleanup EXIT

#   Let the holders be accepted and reach their read
sleep 2

# A fiber-exhausted agent closes this without a response (empty status code)
code=$(curl_ -s -o /dev/null -m 5 -w '%{http_code}' "${ENDPOINT}/index.html" 2>/dev/null)
if [ "$code" = "200" ] ; then
    echo "✓ an ordinary request was served with ${HOLDERS} connections held mid-request"
else
    echo "✗ an ordinary request answered '${code}' with only ${HOLDERS} connections held;"
    echo "      the fiber pool, not web.limits.connections, is the binding ceiling"
    status=1
fi

cleanup
trap - EXIT

#   And the agent is still healthy once the holders go away
sleep 1
if alive ; then
    echo "✓ the agent recovered after the holders closed"
else
    echo "✗ the agent did not recover after the holders closed"
    status=1
fi

exit $status
