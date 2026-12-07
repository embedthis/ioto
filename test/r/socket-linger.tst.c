/**
    socket-linger.tst.c - A server that answers without reading the request body must not reset the response

    The server reads only the head of a request, writes a response and closes while the client is still sending.
    Closing with unread input sends a reset, and a peer that receives the reset may discard the response unread
    (Windows does). rLingerSocket half-closes and discards input until the client closes.

    Oracle: the client reads the whole response then an orderly end of file, not a reset, and the server's linger
    ends when the client closes rather than at its deadline.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "testme.h"
#include "r.h"

/*********************************** Locals ***********************************/

#define LINGER_PORT 23520
#define RESPONSE    "RESPONSE"

static int   port;
static int   lingered;
static Ticks lingerEnded;

/************************************ Code ************************************/

static void acceptFn(void *arg, RSocket *sp)
{
    char head[4];

    //  Read the head only, leaving the body unread
    if (rReadSocket(sp, head, sizeof(head), rGetTicks() + 5 * TPS) > 0) {
        rWriteSocket(sp, RESPONSE, slen(RESPONSE), rGetTicks() + 5 * TPS);
        rLingerSocket(sp, 64 * 1024, rGetTicks() + 5 * TPS);
        lingerEnded = rGetTicks();
        lingered = 1;
    }
    rFreeSocket(sp);
}

static void testLinger(void)
{
    RSocket *sp;
    char    body[4096], buf[64], *response;
    ssize   nbytes, total;
    Ticks   closed;

    sp = rAllocSocket();
    if (rConnectSocket(sp, "127.0.0.1", port, rGetTicks() + 5 * TPS) < 0) {
        tfail("Cannot connect");
        return;
    }
    memset(body, 'x', sizeof(body));
    rWriteSocket(sp, "HEAD", 4, rGetTicks() + 5 * TPS);
    rWriteSocket(sp, body, sizeof(body), rGetTicks() + 5 * TPS);

    //  Keep sending after the server has responded
    rSleep(200);
    rWriteSocket(sp, body, sizeof(body), rGetTicks() + 5 * TPS);

    //  Give a reset for the late data time to arrive before the response is read
    rSleep(200);

    response = rAlloc(sizeof(buf));
    total = 0;
    while ((nbytes = rReadSocket(sp, buf, sizeof(buf), rGetTicks() + 5 * TPS)) > 0) {
        memcpy(&response[total], buf, (size_t) min(nbytes, (ssize) sizeof(buf) - total - 1));
        total += nbytes;
    }
    response[min(total, (ssize) sizeof(buf) - 1)] = 0;
    tmatch(response, RESPONSE, "The client reads the whole response");
    ttrue(rIsSocketEof(sp), "The response ends at end of file");
    tfalse(sp->flags & R_SOCKET_ABORTED, "The connection ends in order, not with a reset");

    closed = rGetTicks();
    rFreeSocket(sp);
    rFree(response);

    while (!lingered && rGetTicks() - closed < 5 * TPS) {
        rSleep(10);
    }
    ttrue(lingered, "The server's linger ends");
    ttrue(lingerEnded - closed < 2 * TPS, "The linger ends when the client closes, not at its deadline");
}

static void fiberMain(void *data)
{
    RSocket *listen;

    listen = rAllocSocket();
    for (port = LINGER_PORT; port < LINGER_PORT + 10; port++) {
        if (rListenSocket(listen, "127.0.0.1", port, (RSocketProc) acceptFn, 0) == 0) {
            break;
        }
    }
    ttrue(port < LINGER_PORT + 10);
    testLinger();
    rFreeSocket(listen);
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
