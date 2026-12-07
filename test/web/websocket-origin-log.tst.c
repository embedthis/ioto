/*
    websocket-origin-log.tst.c - A refused cross-origin WebSocket upgrade does not write unbounded error records

    The refusal is triggered by the client, so it is traced with a bounded prefix of the client's Origin
    rather than logged at error level with the whole header, which would let an unauthenticated client
    rotate the retained log.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef WO_PORT
    #define WO_PORT "4986"
#endif
#define ENDPOINT "http://127.0.0.1:" WO_PORT
#define REQUESTS 20

static ssize errorBytes;
static int   errorRecords;

/************************************ Code ************************************/

#if ME_COM_WEBSOCK
static void captureLog(cchar *type, cchar *source, cchar *msg)
{
    if (smatch(type, "error")) {
        errorRecords++;
        errorBytes += (ssize) slen(msg);
    }
}

static int upgrade(cchar *origin)
{
    Url  *up;
    char *headers;
    int  status;

    headers = sfmt("Upgrade: websocket\r\nConnection: Upgrade\r\n"
                   "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n"
                   "Origin: %s\r\n", origin);
    up = urlAlloc(0);
    status = urlFetch(up, "GET", ENDPOINT "/test/ws", NULL, 0, "%s", headers);
    urlFree(up);
    rFree(headers);
    return status;
}

static void testRefusalLogBounded(void)
{
    WebHost     *host;
    RLogHandler prior;
    char        *origin;
    int         i;

    host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], limits: { header: '20K' }, "
                         "routes: [ { match: '/test/ws', handler: 'action', webSockets: true }, {} ], "
                         "webSockets: { enable: true } } }");
    if (!host) {
        return;
    }
    origin = rAlloc(8001);
    memset(origin, 'a', 8000);
    memcpy(origin, "https://", 8);
    origin[8000] = '\0';

    rSetLogFilter("error,info", "all", 1);
    prior = rSetLogHandler(captureLog);
    for (i = 0; i < REQUESTS; i++) {
        teqi(upgrade(origin), 403, "Cross-origin upgrade is refused");
    }
    rSetLogHandler(prior);
    tinfo("%d refused upgrades wrote %d error records, %d bytes", REQUESTS, errorRecords, (int) errorBytes);
    ttrue(errorBytes <= REQUESTS * 256, "Refusals write no unbounded error records");

    rFree(origin);
    stopTestHost(host);
}
#endif

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
#if ME_COM_WEBSOCK
        testRefusalLogBounded();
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
