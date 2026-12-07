/*
    write-failure-close.tst.c - A response cut short by a write failure closes the connection

    After a body write fails part way, the connection must close so the next pipelined response
    ("SECOND-RESPONSE") never follows the truncated body.

    Runs an in-process host on port 4974.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define PORT     4974
#define ENDPOINT "http://127.0.0.1:4974"
#define BIG      (32 * 1024 * 1024)
#define BLOCK    65536

static int writeFailed;

/************************************ Code ************************************/

static void bigAction(Web *web)
{
    char   *block;
    size_t i;

    block = rAlloc(BLOCK);
    memset(block, 'A', BLOCK);
    webSetContentLength(web, BIG);
    for (i = 0; i < BIG / BLOCK; i++) {
        //  A typical handler stops writing when a write fails and lets the server finish the request
        if (webWrite(web, block, BLOCK) < 0) {
            writeFailed = 1;
            break;
        }
    }
    rFree(block);
    webFinalize(web);
}

static void smallAction(Web *web)
{
    webWriteFmt(web, "SECOND-RESPONSE");
    webFinalize(web);
}

static void testWriteTimeout(void)
{
    WebHost *host;
    RSocket *sp;
    cchar   *req;
    char    *buf;
    ssize   n, total;
    Ticks   start;

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "routes: [ { match: '/big', handler: 'action' }, { match: '/small', handler: 'action' } ], "
                         "timeouts: { parse: '5secs', inactivity: '1secs', request: '30secs' } } }");
    if (!host) {
        return;
    }
    webAddAction(host, "/big", bigAction, NULL);
    webAddAction(host, "/small", smallAction, NULL);

    req = "GET /big HTTP/1.1\r\nHost: x\r\n\r\nGET /small HTTP/1.1\r\nHost: x\r\n\r\n";
    sp = rAllocSocket();
    ttrue(rConnectSocket(sp, "127.0.0.1", PORT, 0) == 0);
    rWriteSocket(sp, req, slen(req), rGetTicks() + 2000);

    //  Stop reading until the server's inactivity deadline has expired on the full send buffer
    rSleep(1600);
    buf = rAlloc(BIG + BLOCK);
    total = 0;
    start = rGetTicks();
    while (rGetTicks() - start < 6000) {
        n = rReadSocket(sp, buf + total, (size_t) (BIG + BLOCK - total), rGetTicks() + 1500);
        if (n <= 0) {
            break;
        }
        total += n;
    }
    buf[total] = 0;
    tinfo("client read %lld of %d body bytes", (long long) total, BIG);
    ttrue(writeFailed, "The body write must have failed");
    tfalse(sncontains(buf, "SECOND-RESPONSE", (size_t) total) != NULL,
           "A response truncated by a write failure must not be followed by another on the connection");
    rFree(buf);
    rFreeSocket(sp);
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testWriteTimeout();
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
