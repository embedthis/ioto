#!/usr/bin/env bash
#
#   origin.tst.sh - Resolve relative redirects and keep credentials on the issuing origin.
#
set -u

DIR=tmp/origin
command -v bun >/dev/null 2>&1 || { echo "SKIP: bun is required for the origin servers" ; exit 77 ; }

rm -fr "$DIR"
mkdir -p "$DIR"

bun -e '
const log = []
const handler = (name) => (req) => {
    const url = new URL(req.url)
    const h = req.headers
    console.error(`${name} ${url.pathname}${url.search} auth=${h.get("authorization")} ` +
        `proxy=${h.get("proxy-authorization")} cookie=${h.get("cookie")} xtag=${h.get("x-tag")}`)
    if (name == "a" && url.pathname == "/cross") {
        return new Response("", {status: 302, headers: {Location: `http://127.0.0.1:${b.port}/landing`}})
    }
    if (name == "a" && url.pathname == "/rel") {
        return new Response("", {status: 302, headers: {Location: "/next?u=http://x/"}})
    }
    return new Response("ok")
}
const a = Bun.serve({hostname: "127.0.0.1", port: 0, fetch: handler("a")})
const b = Bun.serve({hostname: "127.0.0.1", port: 0, fetch: handler("b")})
console.log(a.port)
' > "$DIR/port" 2>"$DIR/server.log" &
SERVER=$!
trap 'kill $SERVER 2>/dev/null' EXIT

for i in $(seq 50) ; do
    [ -s "$DIR/port" ] && break
    sleep 0.1
done
PORT=$(head -1 "$DIR/port")
[ -n "$PORT" ] || { echo "✗ origin servers did not start: $(cat "$DIR/server.log")" ; exit 1 ; }

FAIL=0
url --timeout 10 --redirects 5 "http://127.0.0.1:${PORT}/rel" >/dev/null 2>&1
if grep -q '^a /next?u=http://x/ ' "$DIR/server.log" ; then
    echo "✓ relative Location with :// in its query followed on the issuing origin"
else
    echo "✗ relative Location with :// in its query left the issuing origin"; FAIL=1
fi

url --timeout 10 --redirects 5 --header 'Authorization: Bearer secret-token' \
    --header 'Proxy-Authorization: Basic secret-proxy' --header 'X-Tag: kept' --cookie 'sid=secret-cookie' \
    "http://127.0.0.1:${PORT}/cross" >/dev/null 2>&1
if grep -q '^a /cross auth=Bearer secret-token proxy=Basic secret-proxy cookie=sid=secret-cookie' "$DIR/server.log"
then
    echo "✓ credentials sent to the origin they were given for"
else
    echo "✗ credentials missing on the first origin: $(grep '^a /cross' "$DIR/server.log")"; FAIL=1
fi
if grep -q '^b /landing auth=null proxy=null cookie=null xtag=kept' "$DIR/server.log" ; then
    echo "✓ credentials withheld from the cross-origin redirect target, other headers kept"
else
    echo "✗ cross-origin redirect target received: $(grep '^b ' "$DIR/server.log")"; FAIL=1
fi
exit $FAIL
