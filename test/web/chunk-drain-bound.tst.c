/*
    chunk-drain-bound.tst.c - An unread chunked body behind an early response is drained only up to the limit

    A chunked body over web.limits.body behind a 405 closes the connection, so the pipelined request is never
    answered. A small one keeps the connection.

    Runs an in-process host on port 4977.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4977"

//  64 chunks of 1K against a 1K body limit
#define CHUNKS   64
#define CHUNK    1024

/************************************ Code ************************************/

/*
    Send headers, a chunked body of count x CHUNK bytes, the last chunk and a pipelined GET. Write errors are
    expected once the server closes and are ignored. Returns the number of complete responses read.
 */
static int sendBehindError(cchar *headers, int count, int *status)
{
    RSocket *sp;
    RBuf    *buf;
    char    data[CHUNK], rx[16384];
    ssize   total;
    int     i;

    *status = 0;
    if ((sp = rawConnect(ENDPOINT)) == 0) {
        return -1;
    }
    memset(data, 'a', sizeof(data));
    buf = rAllocBuf((size_t) count * (CHUNK + 16) + 1024);
    rPutStringToBuf(buf, headers);
    for (i = 0; i < count; i++) {
        rPutToBuf(buf, "%x\r\n", CHUNK);
        rPutBlockToBuf(buf, data, sizeof(data));
        rPutStringToBuf(buf, "\r\n");
    }
    rPutStringToBuf(buf, "0\r\n\r\nGET /index.html HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n");
    (void) rWriteSocket(sp, rGetBufStart(buf), rGetBufLength(buf), rGetTicks() + 5 * TPS);
    rFreeBuf(buf);

    total = rawRead(sp, rx, sizeof(rx), 2);
    rFreeSocket(sp);
    if (total > 12) {
        *status = (int) stoi(&rx[9]);
    }
    return total > 0 ? rawCountResponses(rx, total) : 0;
}

static void testUnderLimitKeepsConnection(void)
{
    int count, status;

    count = sendBehindError("POST /upload/x.txt HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                            "Transfer-Encoding: chunked\r\n\r\n", 0, &status);
    teqi(status, 405, "Method refused before the body is read");
    teqi(count, 2, "A small unread chunked body is drained and the pipelined request served");
}

static void testOverLimitCloses(void)
{
    int count, status;

    count = sendBehindError("POST /upload/x.txt HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                            "Transfer-Encoding: chunked\r\n\r\n", CHUNKS, &status);
    ttrue(status == 405 || status == 0, "Refused with 405 or closed");
    ttrue(count < 2, "An unread chunked body over the body limit is not drained: the pipelined request is not served");
}

static void fiberMain(void *arg)
{
    WebHost *host;

    if (setup(NULL, NULL)) {
        host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], "
                             "limits: { body: '1K', upload: '1K' }, upload: { dir: './tmp' }, "
                             "routes: [ { match: '/test/', handler: 'action' }, "
                             "{ match: '/upload/', methods: ['DELETE', 'GET', 'PUT'] }, {} ] } }");
        if (host) {
            testUnderLimitKeepsConnection();
            testOverLimitCloses();
            stopTestHost(host);
        }
    }
    rStop();
}

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
