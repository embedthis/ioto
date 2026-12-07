#!/usr/bin/env bash
#
#   web-log-drop.tst.sh - A root start that drops privileges gives its log to web.user
#
#   The log is opened before the drop, so it must be chowned for web.user to reopen it on rotation.
#   Needs root: run in the Linux test container.
#
set -u

PORT=4916
WEB=$(cd .. && pwd)/build/bin/web
USER_NAME=nobody

[ -x "$WEB" ] || { echo "SKIP: $WEB is not built" ; exit 77 ; }
[ "$(id -u)" = 0 ] || { echo "SKIP: needs root to drop privileges" ; exit 77 ; }
id "$USER_NAME" >/dev/null 2>&1 || { echo "SKIP: no $USER_NAME account" ; exit 77 ; }

#   Outside the checkout so web.user can traverse every ancestor
DIR=$(mktemp -d /tmp/web-log-drop.XXXXXX)
chmod 755 "$DIR"
mkdir -p "$DIR/site" "$DIR/logs" "$DIR/upload"
chown "$USER_NAME" "$DIR/logs" "$DIR/upload"
chmod 700 "$DIR/upload"

cat > "$DIR/web.json5" <<CFG
{
    log: { path: 'logs/web.log', types: 'error,info', sources: 'all' },
    web: {
        documents: 'site',
        listen: ['http://127.0.0.1:$PORT'],
        user: '$USER_NAME',
        upload: { dir: 'upload' },
        routes: [ {} ],
    },
}
CFG
(cd "$DIR" && exec "$WEB" --config web.json5) > "$DIR/out.txt" 2>&1 &
PID=$!
#   The log is written before the drop, so wait for its ownership to change
for _ in $(seq 1 30) ; do
    OWNER=$(stat -c %U "$DIR/logs/web.log" 2>/dev/null || stat -f %Su "$DIR/logs/web.log" 2>/dev/null)
    [ "$OWNER" = "$USER_NAME" ] && break
    sleep 0.1
done
kill $PID 2>/dev/null
wait $PID 2>/dev/null

status=0
if [ ! -s "$DIR/logs/web.log" ] ; then
    echo "✗ the log was not written" ; cat "$DIR/out.txt" ; status=1
elif [ "$OWNER" != "$USER_NAME" ] ; then
    echo "✗ the log is owned by $OWNER, not $USER_NAME, so it cannot be rotated" ; status=1
else
    echo "✓ the log is owned by web.user after the drop"
fi
rm -fr "$DIR"
exit $status
