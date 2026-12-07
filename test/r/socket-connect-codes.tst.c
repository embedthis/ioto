/**
    socket-connect-codes.tst.c - rConnectSocket reports ordinary failures with their own codes

    R_ERR_CANT_COMPLETE means another fiber freed the socket and the caller must not touch it. A failed TLS
    handshake or a missing host is an ordinary failure on a live socket the caller still owns and frees.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "testme.h"
#include "r.h"

/*********************************** Locals ***********************************/

#define PORT_BASE 23520

/************************************ Code ************************************/

//  Answer the ClientHello with bytes that are not TLS, then close
static void plainFn(void *arg, RSocket *sp)
{
    char buf[512];

    rReadSocket(sp, buf, sizeof(buf), rGetTicks() + 2 * TPS);
    rWriteSocket(sp, "HTTP/1.1 400 Bad Request\r\n\r\n", 28, rGetTicks() + TPS);
    rFreeSocket(sp);
}

static void fiberMain(void *data)
{
    RSocket *listen, *client;
    int     port, rc;

    listen = rAllocSocket();
    for (port = PORT_BASE; port < PORT_BASE + 10; port++) {
        if (rListenSocket(listen, "127.0.0.1", port, (RSocketProc) plainFn, NULL) == 0) {
            break;
        }
    }
    ttrue(port < PORT_BASE + 10);

    //  TLS client against a plain listener: the handshake fails but the socket is live
    client = rAllocSocket();
    rSetTls(client);
    rSetSocketVerify(client, 0, 0);
    rc = rConnectSocket(client, "127.0.0.1", port, rGetTicks() + 5 * TPS);
    teqi(rc, R_ERR_CANT_CONNECT);
    ttrue(*rGetSocketError(client) != '\0');
    rFreeSocket(client);

    //  A missing host is a bad argument
    client = rAllocSocket();
    teqi(rConnectSocket(client, NULL, port, 0), R_ERR_BAD_ARGS);
    ttrue(*rGetSocketError(client) != '\0');
    rFreeSocket(client);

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
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
