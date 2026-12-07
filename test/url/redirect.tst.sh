#!/usr/bin/env bash
#
#   redirect.tst.sh - The url command resolves a relative redirect against the request that issued it
#
#   A relative Location keeps the scheme, host and port of the request (RFC 3986 5.2), and a
#   path-relative Location is joined to the directory of the request path. The web test server
#   always redirects to an absolute URL, so a small Bun server on a system-chosen port issues
#   the relative ones. It does not echo Connection: close, so the client must close on its own.
#
set -u

DIR=tmp/redirect
command -v bun >/dev/null 2>&1 || { echo "SKIP: bun is required for the redirect server" ; exit 77 ; }

rm -fr "$DIR"
mkdir -p "$DIR"

bun -e '
const server = Bun.serve({
    hostname: "127.0.0.1",
    port: 0,
    fetch(req) {
        const url = new URL(req.url)
        if (url.pathname == "/dir/start") {
            return new Response("", {status: 302, headers: {Location: "next"}})
        }
        if (url.pathname == "/dir/next") {
            return new Response("", {status: 302, headers: {Location: "/final?x=1"}})
        }
        if (url.pathname == "/final") {
            return new Response("arrived " + url.search)
        }
        return new Response("wrong " + url.pathname, {status: 404})
    },
})
console.log(server.port)
' > "$DIR/port" 2>"$DIR/server.log" &
SERVER=$!
trap 'kill $SERVER 2>/dev/null' EXIT

for i in $(seq 50) ; do
    [ -s "$DIR/port" ] && break
    sleep 0.1
done
PORT=$(head -1 "$DIR/port")
[ -n "$PORT" ] || { echo "✗ redirect server did not start: $(cat "$DIR/server.log")" ; exit 1 ; }

OUT=$(url -s b --timeout 10 --redirects 5 "http://127.0.0.1:${PORT}/dir/start" 2>&1)
if [ "$OUT" != "arrived ?x=1" ] ; then
    echo "✗ relative redirects did not stay on 127.0.0.1:${PORT}, got: $OUT"
    exit 1
fi
echo "✓ relative redirects resolved against the issuing request"
exit 0
