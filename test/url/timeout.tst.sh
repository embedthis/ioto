#!/usr/bin/env bash
#
#   timeout.tst.sh - The url command's --timeout is in seconds
#
#   A Bun server on a system-chosen port answers after 200 ms. A one second timeout must allow that.
#
set -u

DIR=tmp/timeout
command -v bun >/dev/null 2>&1 || { echo "SKIP: bun is required for the delay server" ; exit 77 ; }

rm -fr "$DIR"
mkdir -p "$DIR"

bun -e '
const server = Bun.serve({
    hostname: "127.0.0.1",
    port: 0,
    async fetch(req) {
        await Bun.sleep(200)
        return new Response("delayed")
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
[ -n "$PORT" ] || { echo "✗ delay server did not start: $(cat "$DIR/server.log")" ; exit 1 ; }

OUT=$(url -s b --timeout 1 "http://127.0.0.1:${PORT}/" 2>&1)
if [ "$OUT" != "delayed" ] ; then
    echo "✗ --timeout 1 did not wait one second for a 200 ms response, got: $OUT"
    exit 1
fi
echo "✓ --timeout is in seconds"
exit 0
