#!/usr/bin/env bash
#
#   web-log-config.tst.sh - The web command honours the web.json5 log block
#
#   log.path, log.types, log.sources and log.format must take effect.
#
PORT=4915
WEB=$(cd .. && pwd)/build/bin/web
DIR=tmp/web-log-config

[ -x "$WEB" ] || { echo "SKIP: $WEB is not built" ; exit 77 ; }
rm -fr "$DIR"
mkdir -p "$DIR/site"

#   web.deny without ".*" is reported at info, so an info line is written at startup
cat > "$DIR/web.json5" <<CFG
{
    log: { path: 'cfg.log', types: 'error,info', sources: 'all', format: 'CFG %T: %M' },
    web: { documents: 'site', listen: ['http://127.0.0.1:$PORT'], deny: ['*.bak'], routes: [ {} ] },
}
CFG
(cd "$DIR" && exec "$WEB" --config web.json5) > "$DIR/out.txt" 2>&1 &
PID=$!
for _ in $(seq 1 30) ; do
    [ -s "$DIR/cfg.log" ] && break
    sleep 0.1
done
kill $PID 2>/dev/null
wait $PID 2>/dev/null

status=0
if ! grep -q "^CFG info: " "$DIR/cfg.log" 2>/dev/null ; then
    echo "✗ log.path and log.format are ignored" ; cat "$DIR/out.txt" ; status=1
elif grep -q "web.deny" "$DIR/out.txt" ; then
    echo "✗ logging still goes to stderr" ; status=1
else
    echo "✓ the web command logs to log.path in log.format"
fi
rm -fr "$DIR"
exit $status
