/*
    keepalive-idle-reclaim.tst.c - Idle keep-alive connections do not hold every connection slot

    With every slot held by an idle keep-alive connection, a new client is still served and the least
    recently active idle connection is closed.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef TE_PORT
    #define TE_PORT "4919"
#endif
#define ENDPOINT "http://127.0.0.1:" TE_PORT
#define LIMIT    4

/************************************ Code ************************************/

/*
    Send a request on a socket and read one response. Returns the status or 0.
 */
static int request(RSocket *sp, cchar *req)
{
    char  rx[4096];
    ssize total;

    if (rWriteSocket(sp, req, slen(req), rGetTicks() + 5 * TPS) < 0) {
        return 0;
    }
    total = rawRead(sp, rx, sizeof(rx), 1);
    return (total > 12) ? (int) stoi(&rx[9]) : 0;
}

static void testIdleReclaimed(WebHost *host)
{
    RSocket *held[LIMIT], *sp;
    cchar   *keep, *close;
    char    rx[64];
    int     i, served, status;

    keep = "GET /index.html HTTP/1.1\r\nHost: x\r\n\r\n";
    close = "GET /index.html HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n";

    served = 0;
    for (i = 0; i < LIMIT; i++) {
        if ((held[i] = rawConnect(ENDPOINT)) != 0 && request(held[i], keep) == 200) {
            served++;
        }
        //  Distinct activity times so the oldest idle connection is well defined
        rSleep(20);
    }
    teqi(served, LIMIT);
    teqi(host->connections, LIMIT);

    //  All slots hold idle keep-alive connections.
    status = 0;
    if ((sp = rawConnect(ENDPOINT)) != 0) {
        status = request(sp, close);
        rFreeSocket(sp);
    }
    teqi(status, 200);

    //  Only the oldest idle connection should close.
    ttrue(rReadSocket(held[0], rx, sizeof(rx), rGetTicks() + 2 * TPS) <= 0);
    status = request(held[LIMIT - 1], keep);
    teqi(status, 200);

    for (i = 0; i < LIMIT; i++) {
        rFreeSocket(held[i]);
    }
    rSleep(200);
}

static void fiberMain(void *arg)
{
    WebHost *host;

    if (setup(NULL, NULL)) {
        host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], "
                             "limits: { connections: 4 }, timeouts: { inactivity: '5 mins' }, "
                             "routes: [ {} ] } }");
        if (host) {
            testIdleReclaimed(host);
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
