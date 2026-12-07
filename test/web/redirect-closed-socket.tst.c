/*
    redirect-closed-socket.tst.c - A redirect issued after the client ends the connection mid-body is safe

    With no web.name and a listen endpoint that names no host, webGetHostName returns NULL once the
    socket closes. The server must survive and still redirect a normal request.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef TE_PORT
    #define TE_PORT "4918"
#endif
#define ENDPOINT "http://127.0.0.1:" TE_PORT

/************************************ Code ************************************/

static void testRedirectClosedSocket(void)
{
    RSocket *sp;
    cchar   *req;
    char    rx[4096];
    int     i, status;

    req = "POST /old HTTP/1.1\r\nHost: x\r\nContent-Length: 100\r\n\r\nab";
    for (i = 0; i < 3; i++) {
        if ((sp = rawConnect(ENDPOINT)) == 0) {
            tfail("Cannot connect");
            return;
        }
        rWriteSocket(sp, req, slen(req), rGetTicks() + 5 * TPS);
        shutdown((int) sp->fd, SHUT_WR);
        rSleep(200);
        rFreeSocket(sp);
    }
    req = "GET /old HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n";
    status = rawRequest(ENDPOINT, &req, 1, 0, 1, rx, sizeof(rx));
    teqi(status, 302);
}

static void fiberMain(void *arg)
{
    WebHost *host;

    if (setup(NULL, NULL)) {
        //  The endpoint names no scheme or "://" host, so the redirect needs the socket address
        host = startTestHost("{ web: { documents: './site/', listen: ['127.0.0.1:" TE_PORT "'], "
                             "routes: [ { match: '/old', redirect: '/new' }, {} ] } }");
        if (host) {
            testRedirectClosedSocket();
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
