/*
    websocket-version.tst.c - A WebSocket upgrade is accepted only for exactly version 13 (RFC 6455 section 4.4)

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4984"

/************************************ Code ************************************/

#if ME_COM_WEBSOCK
/*
    Send an upgrade with the given version header line (may be empty) and return the status.
 */
static int upgrade(cchar *versionLine, char *buf, size_t size)
{
    cchar *segments[1];
    char  *req;
    int   status;

    req = sfmt("GET /test/ws HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
               "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n%s\r\n", versionLine);
    segments[0] = req;
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, buf, size);
    rFree(req);
    return status;
}

static void testVersions(void)
{
    WebHost *host;
    cchar   *refused[] = {
        "Sec-WebSocket-Version: 8\r\n", "Sec-WebSocket-Version: 12\r\n", "Sec-WebSocket-Version: 14\r\n",
        "Sec-WebSocket-Version: 99\r\n", "Sec-WebSocket-Version: 13x\r\n", "Sec-WebSocket-Version: \r\n", ""
    };
    char    buf[4096];
    int     i;

    host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], webSockets: { enable: true }, "
                         "routes: [ { match: '/test/ws', handler: 'action', webSockets: true }, {} ] } }");
    if (!host) {
        return;
    }
    teqi(upgrade("Sec-WebSocket-Version: 13\r\n", buf, sizeof(buf)), 101, "Version 13 is accepted");

    for (i = 0; i < (int) (sizeof(refused) / sizeof(refused[0])); i++) {
        teqi(upgrade(refused[i], buf, sizeof(buf)), 426, "Version header '%s' must be refused with 426", refused[i]);
        ttrue(scontains(buf, "Sec-WebSocket-Version: 13\r\n") != 0, "The 426 names the supported version");
    }
    stopTestHost(host);
}
#endif

static void fiberMain(void *arg)
{
#if ME_COM_WEBSOCK
    testVersions();
#endif
    rStop();
}

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
    return 0;
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
