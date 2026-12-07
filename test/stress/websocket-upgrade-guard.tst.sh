#!/usr/bin/env bash
#
#   websocket-upgrade-guard.tst.sh - An Upgrade header the server did not act on must not kill it
#
#   The header parser sets web->upgrade for any Upgrade value, but only "websocket" allocates
#   web->webSocket, so a handler must check web->upgraded. Each case ends with a liveness probe, since a
#   crashed server shows only as a dropped connection.
#
set -u

ENDPOINT="${TM_HTTP:-http://localhost:4480}"
ROUTE="/api/public/echo"
status=0

#   Bypass any environment proxy for loopback. A function, not a variable, so "*" is not globbed.
curl_() {
    curl --noproxy '*' "$@"
}

# Check the status code, not curl's exit status: "curl -f" can fail on a short transfer from a live server
alive() {
    [ "$(curl_ -s -o /dev/null -m 5 -w '%{http_code}' "${ENDPOINT}/index.html" 2>/dev/null)" = "200" ]
}

# Wait for the agent: opening the database takes longer than binding the listeners
for _ in $(seq 1 100) ; do
    alive && break
    sleep 0.1
done

if ! alive ; then
    echo "✗ the agent is not answering on ${ENDPOINT} within 10 seconds"
    exit 1
fi

# Every Upgrade token the server does not act on, including empty
for value in "h2c" "x" "" ; do
    label=${value:-<empty>}

    code=$(curl_ -s -o /dev/null -m 5 -w '%{http_code}' \
        -H "Upgrade: ${value}" "${ENDPOINT}${ROUTE}" 2>/dev/null)

    if [ "$code" = "400" ] ; then
        echo "✓ Upgrade: ${label} was refused with 400"
    else
        echo "✗ Upgrade: ${label} answered '${code}', expected 400"
        status=1
    fi

    if alive ; then
        echo "✓ the agent is still serving after Upgrade: ${label}"
    else
        echo "✗ the agent died on Upgrade: ${label}"
        exit 1
    fi
done

# Control: no Upgrade header is refused the same way, so a 400 above is the guard, not the parser
code=$(curl_ -s -o /dev/null -m 5 -w '%{http_code}' "${ENDPOINT}${ROUTE}" 2>/dev/null)
if [ "$code" = "400" ] ; then
    echo "✓ a plain request to ${ROUTE} was refused with 400"
else
    echo "✗ a plain request to ${ROUTE} answered '${code}', expected 400"
    status=1
fi

exit $status
