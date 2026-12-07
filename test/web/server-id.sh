#!/usr/bin/env bash
#
#   server-id.sh - Identify this suite's web server. Sourced by prep.sh and setup.sh, not run.
#
#   Identifies THIS checkout's server, not merely a server: prep.sh writes the test directory's path
#   into site/${PROBE}, so another checkout or a vendored copy of this suite does not match.
#

#   Must match the healthcheck document in testme.json5
PROBE=suite-id.txt
SUITE_ID=$(pwd -P)

if [ -f "web.json5" ]; then
    CONFIG="web.json5"
elif [ -f "../web.json5" ]; then
    CONFIG="../web.json5"
else
    echo "Error: Cannot find web.json5" >&2
    exit 1
fi

ENDPOINT=`json 'web.listen[0]' $CONFIG`
if [ -z "$ENDPOINT" ]; then
    echo "Error: Cannot get endpoint from $CONFIG" >&2
    exit 1
fi

#
#   A server already serving THIS suite. curl exits 0 on a 404 or any other error response, so
#   neither its exit status nor a 200 is enough: the identity document is compared.
#
probe() {
    [ "$(curl -sf --max-time 2 ${ENDPOINT}/${PROBE} 2>/dev/null)" = "${SUITE_ID}" ]
}

#
#   Something is answering on the port, whatever it is. Without -f this succeeds on any HTTP
#   response and fails only when nothing accepts the connection.
#
occupied() {
    curl -s -o /dev/null --max-time 2 ${ENDPOINT}/ 2>/dev/null
}

#
#   A foreign server holds the port. Name the conflict rather than run the suite against it.
#
refuseForeign() {
    echo "Error: another web server is listening on ${ENDPOINT}." >&2
    echo "       It did not serve ${PROBE} as ${SUITE_ID}, so it is not this suite's server." >&2
    echo "       Stop it and re-run; no test was executed against it." >&2
    lsof -nP -iTCP:${ENDPOINT##*:} -sTCP:LISTEN >&2 2>/dev/null
}
