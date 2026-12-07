/*
    chunk-limit-close.tst.c - A chunked body refused at the upload limit is not drained

    A chunked upload refused with 413 must close the connection, since draining it has no bound.
    The pipelined request behind the over-limit body is never answered.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef TE_PORT
    #define TE_PORT "4916"
#endif
#define ENDPOINT "http://127.0.0.1:" TE_PORT

//  64 chunks of 1K against a 1K upload limit
#define CHUNKS   64
#define CHUNK    1024

/************************************ Code ************************************/

/*
    Send headers, a chunked body of CHUNKS x CHUNK bytes, the last chunk and a pipelined GET.
    Write errors are expected once the server closes and are ignored. Returns the number of
    complete responses read and sets *status to the first status.
 */
static int sendOverLimit(cchar *headers, cchar *preamble, int *status)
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
    buf = rAllocBuf(CHUNKS * (CHUNK + 16) + 1024);
    rPutStringToBuf(buf, headers);
    if (preamble) {
        rPutToBuf(buf, "%x\r\n%s\r\n", (int) slen(preamble), preamble);
    }
    for (i = 0; i < CHUNKS; i++) {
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

#if ME_WEB_MUTATIONS
static void testChunkedPutOverLimit(void)
{
    int count, status;

    count = sendOverLimit("PUT /upload/limit-close.txt HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                          "Transfer-Encoding: chunked\r\n\r\n", NULL, &status);
    ttrue(status == 413 || status == 0, "Refused with 413 or closed");
    ttrue(count < 2, "A chunked PUT over the upload limit closes: the pipelined request is not served");
}
#endif

static void testChunkedUploadOverLimit(void)
{
    int count, status;

    count = sendOverLimit("POST /test/upload HTTP/1.1\r\nHost: 127.0.0.1\r\n"
                          "Content-Type: multipart/form-data; boundary=XyZ\r\nTransfer-Encoding: chunked\r\n\r\n",
                          "--XyZ\r\nContent-Disposition: form-data; name=\"f\"; filename=\"a.txt\"\r\n\r\n", &status);
    ttrue(status == 413 || status == 0, "Refused with 413 or closed");
    ttrue(count < 2, "A chunked upload over the upload limit closes: the pipelined request is not served");
}

static void testChunkedUnderLimit(void)
{
    RSocket *sp;
    cchar   *underLimit;
    char    rx[8192];
    ssize   total;

    underLimit = "POST /test/show HTTP/1.1\r\nHost: 127.0.0.1\r\nTransfer-Encoding: chunked\r\n\r\n"
                 "5\r\nhello\r\n0\r\n\r\nGET /index.html HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
    //  Control: a small chunked body keeps the connection and the pipelined request is served
    if ((sp = rawConnect(ENDPOINT)) == 0) {
        tfail("Cannot connect");
        return;
    }
    rWriteSocket(sp, underLimit, slen(underLimit), rGetTicks() + 5 * TPS);
    total = rawRead(sp, rx, sizeof(rx), 2);
    rFreeSocket(sp);
    teqi(rawCountResponses(rx, total), 2, "A chunked body under the limit keeps the connection");
}

static void fiberMain(void *arg)
{
    WebHost *host;

    if (setup(NULL, NULL)) {
        host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], "
                             "limits: { body: '1K', upload: '1K' }, upload: { dir: './tmp' }, "
                             "routes: [ { match: '/test/', handler: 'action', upload: true }, "
                             "{ match: '/upload/', methods: ['DELETE', 'GET', 'PUT'] }, {} ] } }");
        if (host) {
            testChunkedUnderLimit();
#if ME_WEB_MUTATIONS
            testChunkedPutOverLimit();
#else
            tinfo("Skipped: PUT and DELETE are unavailable on this platform");
#endif
            testChunkedUploadOverLimit();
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
