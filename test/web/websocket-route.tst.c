/*
    websocket-route.tst.c - Only a route that declares WebSocket endpoints switches protocols

    An ordinary action, or a path with no action, must answer a handshake as HTTP, since an upgrade
    lifts the request deadline.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef WR_PORT
    #define WR_PORT "4987"
#endif
#define ENDPOINT "http://127.0.0.1:" WR_PORT
#define HANDSHAKE "Host: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n" \
    "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n"

/************************************ Code ************************************/

#if ME_COM_WEBSOCK
static int handshake(cchar *path)
{
    cchar *segments[1];
    char  *req, buf[8192];
    int   status;

    req = sfmt("GET %s HTTP/1.1\r\n" HANDSHAKE, path);
    segments[0] = req;
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, buf, sizeof(buf));
    rFree(req);
    return status;
}

/*
    Send a handshake to a body-reading action and send nothing else. Return the seconds the server kept
    the connection open, capped at limit.
 */
static double heldFor(cchar *path, int limit)
{
    RSocket *sp;
    char    *req, buf[4096];
    Ticks   start, deadline;
    ssize   nbytes;

    if ((sp = rawConnect(ENDPOINT)) == 0) {
        return -1;
    }
    req = sfmt("GET %s HTTP/1.1\r\n" HANDSHAKE, path);
    rWriteSocket(sp, req, slen(req), rGetTicks() + 5 * TPS);
    rFree(req);
    start = rGetTicks();
    deadline = start + limit * TPS;
    do {
        nbytes = rReadSocket(sp, buf, sizeof(buf), deadline);
    } while (nbytes > 0 && rGetTicks() < deadline);
    rFreeSocket(sp);
    return (double) (rGetTicks() - start) / TPS;
}

static void testUpgradeOnlyDeclaredRoutes(void)
{
    WebHost *host;
    double  held;

    host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], webSockets: { enable: true }, "
                         "timeouts: { inactivity: '1 sec', parse: '2 secs', receive: '2 secs', request: '2 secs' }, "
                         "routes: [ { match: '/test/ws', handler: 'action', webSockets: true }, "
                         "{ match: '/test/', handler: 'action' }, {} ] } }");
    if (!host) {
        return;
    }
    teqi(handshake("/test/ws"), 101, "The WebSocket route switches protocols");
    tneqi(handshake("/test/show"), 101, "An ordinary action does not answer 101 Switching Protocols");
    tneqi(handshake("/test/no-such-action"), 101, "A path with no action does not answer 101 Switching Protocols");
    teqi(handshake("/test/show"), 200, "An ordinary action answers the handshake as HTTP");

    held = heldFor("/test/stream", 8);
    tinfo("Handshake to a body-reading action held for %.1f secs", held);
    ttrue(held >= 0 && held < 6, "A handshake to a non-WebSocket action does not outlive the request timeout");
    stopTestHost(host);
}
#endif

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
#if ME_COM_WEBSOCK
        testUpgradeOnlyDeclaredRoutes();
#else
        tinfo("WebSockets not enabled in build - test skipped");
#endif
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
