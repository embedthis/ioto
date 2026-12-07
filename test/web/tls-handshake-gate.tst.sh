#!/usr/bin/env bash
#
#   tls-handshake-gate.tst.sh - Silent TLS connections must not hold fibers outside web.limits.connections
#
#   Handshakes count against web.limits.connections before a fiber is allocated, and web.timeouts.parse
#   bounds them, so silent TCP connections to the https port cannot hold every fiber.
#
set -u

PORT=4980
TLS_PORT=4981
CONFIG=tmp/tls-handshake-gate.json5
LOG=tmp/tls-handshake-gate.log
PARSE=2
HOLDERS=12        # above the fiber ceiling of connections (2) plus the reserve (8)

command -v web >/dev/null 2>&1 || { echo "SKIP: the web command is not on PATH" ; exit 77 ; }
command -v nc  >/dev/null 2>&1 || { echo "SKIP: nc is not available" ; exit 77 ; }
mkdir -p tmp

cat > "$CONFIG" <<EOF
{
    tls: {
        certificate: '../certs/test.crt',
        key: '../certs/test.key',
    },
    web: {
        documents: 'site',
        index: 'index.html',
        listen: [ 'http://127.0.0.1:${PORT}', 'https://127.0.0.1:${TLS_PORT}' ],
        limits: {
            connections: '2',
        },
        timeouts: {
            parse: '${PARSE} secs',
            inactivity: '60 secs',
            request: '60 secs',
        },
        routes: [ { match: '', handler: 'file' } ],
    },
}
EOF

web --config "$CONFIG" --quiet > "$LOG" 2>&1 &
PID=$!
HELD=()
trap 'kill -9 $PID ${HELD[@]+"${HELD[@]}"} 2>/dev/null' EXIT

probe() {
    curl --noproxy '*' -s -o /dev/null -m 3 -w '%{http_code}' "http://127.0.0.1:${PORT}/index.html" 2>/dev/null
}

for _ in $(seq 1 50) ; do
    [ "$(probe)" = "200" ] && break
    sleep 0.1
done
if ! kill -0 $PID 2>/dev/null ; then
    echo "✗ the server did not stay up"
    cat "$LOG"
    exit 1
fi

#   Silent TCP connections to the TLS port: no ClientHello, held open by the sleep feeding nc
for _ in $(seq 1 $HOLDERS) ; do
    sleep 20 2>/dev/null | nc 127.0.0.1 $TLS_PORT > /dev/null 2>&1 &
    HELD+=($!)
done

#   Past the parse budget and well inside the 30 second default handshake timeout
sleep $((PARSE + 2))
status=0
code=$(probe)
if [ "$code" = "200" ] ; then
    echo "✓ the server serves while ${HOLDERS} silent TLS connections are open"
else
    echo "✗ the server answered '${code}' while ${HOLDERS} silent TLS connections were open"
    echo "      handshakes are holding fibers outside web.limits.connections or beyond web.timeouts.parse"
    status=1
fi
if ! kill -0 $PID 2>/dev/null ; then
    echo "✗ the server exited"
    status=1
fi
exit $status
