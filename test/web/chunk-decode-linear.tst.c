/*
    chunk-decode-linear.tst.c - Chunk decoding cost is linear in the bytes read

    A PUT of tiny chunks must cost no more than a few times the same bytes in one chunk, not a
    quadratic factor that would hold the event loop.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef TE_PORT
    #define TE_PORT "4920"
#endif
#define ENDPOINT "http://127.0.0.1:" TE_PORT

//  Two million one-byte chunks: 12 MB on the wire, 10 MB of framing
#define UNITS    (2 * 1024 * 1024)

/************************************ Code ************************************/

/*
    PUT the body and return the elapsed time in ticks until the response arrives, or -1.
 */
#if ME_WEB_MUTATIONS
static Ticks put(cchar *body, size_t len, int *status)
{
    RSocket *sp;
    Ticks   start;
    char    rx[4096];
    cchar   *headers;
    ssize   nbytes, total;

    *status = 0;
    headers = "PUT /upload/linear.txt HTTP/1.1\r\nHost: 127.0.0.1\r\nTransfer-Encoding: chunked\r\n\r\n";
    if ((sp = rawConnect(ENDPOINT)) == 0) {
        return -1;
    }
    start = rGetTicks();
    if (rWriteSocket(sp, headers, slen(headers), rGetTicks() + 60 * TPS) < 0 ||
        rWriteSocket(sp, body, len, rGetTicks() + 60 * TPS) < 0) {
        rFreeSocket(sp);
        return -1;
    }
    //  A 204 has no body, so read only to the end of the response headers
    total = 0;
    rx[0] = '\0';
    while (!scontains(rx, "\r\n\r\n") && total < (ssize) sizeof(rx) - 1) {
        if ((nbytes = rReadSocket(sp, &rx[total], sizeof(rx) - 1 - (size_t) total, rGetTicks() + 60 * TPS)) <= 0) {
            break;
        }
        total += nbytes;
        rx[total] = '\0';
    }
    rFreeSocket(sp);
    if (total > 12) {
        *status = (int) stoi(&rx[9]);
    }
    return rGetTicks() - start;
}
#endif

#if ME_WEB_MUTATIONS
static void testTinyChunksLinear(void)
{
    RBuf  *tiny, *one;
    Ticks tinyTime, oneTime;
    int   i, status;

    tiny = rAllocBuf(UNITS * 6 + 16);
    for (i = 0; i < UNITS; i++) {
        rPutBlockToBuf(tiny, "1\r\nA\r\n", 6);
    }
    rPutStringToBuf(tiny, "0\r\n\r\n");

    one = rAllocBuf(UNITS + 32);
    rPutToBuf(one, "%x\r\n", UNITS);
    for (i = 0; i < UNITS; i++) {
        rPutCharToBuf(one, 'A');
    }
    rPutStringToBuf(one, "\r\n0\r\n\r\n");

    oneTime = put(rGetBufStart(one), rGetBufLength(one), &status);
    ttrue(status == 201 || status == 204, "Single-chunk PUT succeeds");

    tinyTime = put(rGetBufStart(tiny), rGetBufLength(tiny), &status);
    ttrue(status == 201 || status == 204, "Tiny-chunk PUT succeeds");

    tinfo("one chunk %lld ms, tiny chunks %lld ms", (long long) oneTime, (long long) tinyTime);
    ttrue(oneTime >= 0 && tinyTime >= 0, "Both PUTs completed");
    //  Tiny chunks carry six times the bytes; allow that and a margin, not a quadratic factor
    ttrue(tinyTime <= 10 * max(oneTime, 50), "Decoding tiny chunks is linear in the bytes read");
    rFreeBuf(tiny);
    rFreeBuf(one);
}
#endif

static void fiberMain(void *arg)
{
    WebHost *host;

    if (setup(NULL, NULL)) {
        host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], "
                             "limits: { body: '100K', upload: '20MB' }, upload: { dir: './tmp' }, "
                             "timeouts: { request: '5 mins', inactivity: '5 mins' }, "
                             "routes: [ { match: '/upload/', methods: ['DELETE', 'GET', 'PUT'] }, {} ] } }");
        if (host) {
#if ME_WEB_MUTATIONS
            testTinyChunksLinear();
#else
            tinfo("Skipped: PUT is unavailable on this platform");
#endif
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
