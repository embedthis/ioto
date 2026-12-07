/*
    stop-idle-connections.tst.c - Stopping a host releases idle keep-alive connections

    An idle keep-alive connection has no fiber to resume, only a wait handler, so the stop must free it.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef SI_PORT
    #define SI_PORT "4988"
#endif
#define ENDPOINT "http://127.0.0.1:" SI_PORT

/************************************ Code ************************************/

//  Complete one request so the connection is left idle in keep-alive
static RSocket *openIdle(void)
{
    RSocket *sp;
    cchar   *req;
    char    buf[8192];

    req = "GET /index.html HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
    if ((sp = rawConnect(ENDPOINT)) == 0) {
        tfail("Cannot connect");
        return 0;
    }
    rWriteSocket(sp, req, slen(req), rGetTicks() + 5 * TPS);
    if (rawRead(sp, buf, sizeof(buf), 1) <= 0) {
        tfail("No response");
        rFreeSocket(sp);
        return 0;
    }
    return sp;
}

static void testStopReleasesIdle(void)
{
    WebHost *host;
    RSocket *idle, *next;
    cchar   *req;
    char    buf[8192];

    host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], "
                         "timeouts: { inactivity: '1sec' }, routes: [ { match: '', handler: 'file' } ] } }");
    if (!host) {
        return;
    }
    if ((idle = openIdle()) != 0) {
        rSleep(100);
        teqi(host->connections, 1, "One idle connection before the stop");

        webStopHost(host);
        teqi(host->connections, 0, "Stopping the host releases the idle connection");
        teqi(rGetListLength(host->webs), 0, "No connection is left in the host list");

        //  A restarted host serves, and takes the descriptor numbers the stopped connection held
        teqi(webStartHost(host), 0, "The host restarts");
        if ((next = openIdle()) != 0) {
            rFreeSocket(next);
        }
        rSleep(1500);
        req = "GET /index.html HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n";
        rWriteSocket(idle, req, slen(req), rGetTicks() + TPS);
        teqz(rawRead(idle, buf, sizeof(buf), 1), 0, "The released connection is closed");
        teqi(host->connections, 0, "No connection outlives its inactivity timeout");
        rFreeSocket(idle);
    }
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testStopReleasesIdle();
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
