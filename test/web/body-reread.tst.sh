#!/usr/bin/env bash
#
#   body-reread.tst.sh - A second webReadBody must not re-parse and orphan the first parse
#
#   A chunked POST to a directory path without a trailing slash reads the body twice (the file
#   handler's redirect calls webReadBody again). The leak is invisible in the response, so this
#   measures the server's resident size across a batch of such requests.
#

set -u

PORT=$(json 'web.listen[0]' web.json5 | sed 's/.*://')
REQUESTS=400
#   The leak is ~20KB per request here, so ~8MB over the batch. Well clear of allocator noise.
THRESHOLD_KB=3000
BATCH=tmp/body-reread.req

. ./server-rss.sh

#
#   A pipelined batch of chunked POSTs to a directory path, which the file handler answers with a
#   301 to the slashed form. The last one closes the connection so the reader returns at once.
#
awk -v count=$REQUESTS 'BEGIN {
    body = "{"
    for (i = 0; i < 200; i++) {
        v = ""
        for (j = 0; j < 64; j++) v = v "v"
        body = body (i ? "," : "") "\"k" i "\":\"" v "\""
    }
    body = body "}"
    len = sprintf("%x", length(body))
    for (n = 0; n < count; n++) {
        close_hdr = (n == count - 1) ? "Connection: close\r\n" : ""
        printf "POST /upload HTTP/1.1\r\nHost: x\r\nContent-Type: application/json\r\nTransfer-Encoding: chunked\r\n%s\r\n%s\r\n%s\r\n0\r\n\r\n", close_hdr, len, body
    }
}' > $BATCH

#   Warm up so the sample is not measuring first-touch allocation
nc 127.0.0.1 ${PORT} < $BATCH > /dev/null 2>&1
BEFORE=$(rss)

nc 127.0.0.1 ${PORT} < $BATCH > /dev/null 2>&1
AFTER=$(rss)
rm -f $BATCH

if [ -z "$BEFORE" ] || [ -z "$AFTER" ] ; then
    echo "✗ cannot sample the resident size of pid ${PID}"
    exit 1
fi
GROWTH=$((AFTER - BEFORE))
echo "resident size ${BEFORE}KB -> ${AFTER}KB over ${REQUESTS} chunked redirect requests (${GROWTH}KB)"

if [ $GROWTH -gt $THRESHOLD_KB ] ; then
    echo "✗ the server grew ${GROWTH}KB, over the ${THRESHOLD_KB}KB threshold - the body parse is being orphaned"
    exit 1
fi
echo "✓ a re-read of a chunked body does not orphan the parse"
exit 0
