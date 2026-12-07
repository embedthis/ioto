/*
    connections-per-client.tst.c - One client cannot hold every connection slot

    Each client is held to web.limits.connectionsPerClient from admission until its socket is freed.
    127.0.0.1 is the attacker and ::1 the victim.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define HTTP_PORT  4982
#define HTTPS_PORT 4983
#define PER_CLIENT 3

/************************************ Code ************************************/

static RSocket *connectTo(cchar *ip, int port)
{
    RSocket *sp;

    sp = rAllocSocket();
    if (rConnectSocket(sp, ip, port, rGetTicks() + 5 * TPS) < 0) {
        rFreeSocket(sp);
        return 0;
    }
    return sp;
}

static int get(RSocket *sp)
{
    cchar *req;
    char  rx[4096];
    ssize total;

    req = "GET /index.html HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n";
    if (!sp || rWriteSocket(sp, req, slen(req), rGetTicks() + 5 * TPS) < 0) {
        return 0;
    }
    total = rawRead(sp, rx, sizeof(rx), 1);
    return (total > 12) ? (int) stoi(&rx[9]) : 0;
}

static bool isClosed(RSocket *sp)
{
    char buf[16];

    return !sp || rReadSocket(sp, buf, sizeof(buf), rGetTicks() + TPS) < 0;
}

static int clientCount(WebHost *host, cchar *key)
{
    return (int) (ssize) rLookupName(host->clientConnections, key);
}

/*
    Partial request lines: the attacker's connections are dispatched and wait for headers
 */
static void testPartialRequests(void)
{
    WebHost *host;
    RSocket *held[PER_CLIENT], *extra, *victim, *sp;
    char    endpoints[160];
    int     i;

    //  No host: listen on every interface, IPv4 and IPv6
    SFMT(endpoints, "'http://:%d'", HTTP_PORT);
    host = startTestHost(sfmt("{ web: { documents: './site/', listen: [%s], "
                              "limits: { connections: 20, connectionsPerClient: %d }, timeouts: { parse: '30secs' }, "
                              "routes: [ {} ] } }", endpoints, PER_CLIENT));
    if (!host) {
        return;
    }
    if ((victim = connectTo("::1", HTTP_PORT)) == 0) {
        tskip("IPv6 loopback is unavailable");
        stopTestHost(host);
        return;
    }
    rFreeSocket(victim);
    rSleep(100);

    for (i = 0; i < PER_CLIENT; i++) {
        held[i] = connectTo("127.0.0.1", HTTP_PORT);
        rWriteSocket(held[i], "GET /", 5, rGetTicks() + TPS);
    }
    rSleep(100);
    teqi(clientCount(host, "127.0.0.1"), PER_CLIENT);

    extra = connectTo("127.0.0.1", HTTP_PORT);
    ttrue(isClosed(extra), "A client over its connection limit must be refused");
    rFreeSocket(extra);

    victim = connectTo("::1", HTTP_PORT);
    teqi(get(victim), 200, "Another client must still be served");
    rFreeSocket(victim);

    //  Freeing a held connection returns its slot to the client
    rFreeSocket(held[0]);
    held[0] = 0;
    rSleep(200);
    teqi(clientCount(host, "127.0.0.1"), PER_CLIENT - 1);
    sp = connectTo("127.0.0.1", HTTP_PORT);
    teqi(get(sp), 200, "The client is admitted again once below its limit");
    rFreeSocket(sp);

    for (i = 1; i < PER_CLIENT; i++) {
        rFreeSocket(held[i]);
    }
    rSleep(200);
    teqi(clientCount(host, "127.0.0.1"), 0);
    teqi(clientCount(host, "::1"), 0);
    stopTestHost(host);
}

/*
    Silent TLS handshakes: the attacker's connections are never dispatched. They count until the handshake
    times out and are then released.
 */
static void testSilentHandshakes(void)
{
    WebHost *host;
    RSocket *held[PER_CLIENT], *extra;
    char    endpoints[160];
    int     i;

    SFMT(endpoints, "'https://127.0.0.1:%d'", HTTPS_PORT);
    host = startTestHost(sfmt("{ tls: { certificate: '../certs/test.crt', key: '../certs/test.key' }, "
                              "web: { documents: './site/', listen: [%s], "
                              "limits: { connections: 20, connectionsPerClient: %d }, timeouts: { parse: '1sec' }, "
                              "routes: [ {} ] } }", endpoints, PER_CLIENT));
    if (!host) {
        return;
    }
    for (i = 0; i < PER_CLIENT; i++) {
        held[i] = connectTo("127.0.0.1", HTTPS_PORT);
    }
    rSleep(100);
    teqi(clientCount(host, "127.0.0.1"), PER_CLIENT);

    extra = connectTo("127.0.0.1", HTTPS_PORT);
    ttrue(isClosed(extra), "A client over its limit must be refused while its handshakes are held");
    rFreeSocket(extra);

    //  The handshakes time out at the parse timeout and their count is released
    rSleep(TPS + 500);
    teqi(clientCount(host, "127.0.0.1"), 0, "Failed handshakes must release the client's count");

    for (i = 0; i < PER_CLIENT; i++) {
        rFreeSocket(held[i]);
    }
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testPartialRequests();
        testSilentHandshakes();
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
