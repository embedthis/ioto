/*
    idle-buffers.tst.c - An idle keep-alive connection does not retain buffers grown by its last request

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4983"
#define BODY_SIZE (90 * 1024)

static char response[8192];

/************************************ Code ************************************/

static Web *findIdle(WebHost *host)
{
    Web *web;
    int next;

    for (ITERATE_ITEMS(host->webs, web, next)) {
        if (web->idle) {
            return web;
        }
    }
    return 0;
}

static void testIdleBuffersReleased(void)
{
    WebHost *host;
    RSocket *sp;
    Web     *web;
    char    *head, *body, *request;
    cchar   *get;

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], limits: { body: '200K' }, "
                         "routes: [ { match: '/test/', handler: 'action' }, {} ] } }");
    if (!host) {
        return;
    }
    body = rAlloc(BODY_SIZE + 1);
    memset(body, 'a', BODY_SIZE);
    body[1] = '=';
    body[BODY_SIZE] = '\0';
    head = sfmt("POST /test/success HTTP/1.1\r\nHost: x\r\nContent-Type: application/x-www-form-urlencoded\r\n"
                "Content-Length: %d\r\n\r\n", BODY_SIZE);
    request = sfmt("%s%s", head, body);

    if ((sp = rawConnect(ENDPOINT)) == 0) {
        tfail("Cannot connect");
    } else {
        rWriteSocket(sp, request, slen(request), rGetTicks() + 5 * TPS);
        rawRead(sp, response, sizeof(response), 1);
        teqi((int) stoi(&response[9]), 200, "The large request is answered");
        rSleep(100);

        web = findIdle(host);
        tnotnull(web);
        if (web) {
            ttrue(rGetBufSize(web->body) <= ME_BUFSIZE, "The idle connection holds no grown body buffer");
            ttrue(rGetBufSize(web->buffer) <= ME_BUFSIZE, "The idle connection holds no grown response buffer");
            ttrue(rGetBufSize(web->rx) <= ME_BUFSIZE, "The idle connection holds no grown receive buffer");
            ttrue(rGetBufSize(web->rxHeaders) <= ME_BUFSIZE, "The idle connection holds no grown header buffer");
        }
        //  The connection is still usable
        get = "GET /index.html HTTP/1.1\r\nHost: x\r\n\r\n";
        rWriteSocket(sp, get, slen(get), rGetTicks() + 5 * TPS);
        rawRead(sp, response, sizeof(response), 1);
        teqi((int) stoi(&response[9]), 200, "A second request on the same connection is answered");
        rFreeSocket(sp);
    }
    rFree(body);
    rFree(head);
    rFree(request);
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    testIdleBuffersReleased();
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
