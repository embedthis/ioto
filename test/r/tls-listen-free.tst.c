/**
    tls-listen-free.tst.c - A TLS handshake in flight when its listener is freed must not use the listener

    socketHandlerFiber runs the server handshake, which yields. If the owner frees the listening socket and its
    argument meanwhile (a host restart), the connection must be refused when the handshake completes rather than
    dispatched to the handler with the freed listener argument.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23120
#include "tls-common.h"

/*********************************** Locals ***********************************/

typedef struct Owner {
    int value;
} Owner;

static int handlerCalls;

/************************************ Code ************************************/

static void ownerHandler(Owner *owner, RSocket *sp)
{
    handlerCalls++;
    rFreeSocket(sp);
}

static void freeDuringHandshake(void)
{
    RSocket *listen, *client;
    Owner   *owner;
    char    cert[256], key[256];
    int     port, rc;

    SFMT(cert, "%s/valid.crt", CERT_DIR);
    SFMT(key, "%s/valid.key", CERT_DIR);
    if (!rFileExists(cert) || !rFileExists(key)) {
        tskip("No test certificates");
        return;
    }
    owner = rAllocType(Owner);
    listen = rAllocSocket();
    rSetSocketCerts(listen, NULL, key, cert, NULL);
    rSetSocketVerify(listen, 0, 0);
    for (port = TLS_PORT; port < TLS_PORT + 10; port++) {
        if (rListenSocket(listen, "127.0.0.1", port, (RSocketProc) ownerHandler, owner) == 0) {
            break;
        }
    }
    ttrue(port < TLS_PORT + 10);

    //  Plain TCP connect: the server fiber accepts and blocks in its handshake waiting for the client hello
    client = rAllocSocket();
    ttrue(rConnectSocket(client, "127.0.0.1", port, rGetTicks() + 5 * TPS) == 0);
    rSleep(100);

    //  The owner stops: frees the listener and its argument while the handshake is in flight
    rFreeSocket(listen);
    rFree(owner);

    //  Complete the handshake on the old connection
    client->tls = rAllocTls(client);
    rSetTlsVerify(client->tls, 0, 0);
    if (rConfigTls(client->tls, 0) == 0) {
        rc = rUpgradeTls(client->tls, client->fd, TEST_HOST, rGetTicks() + 2 * TPS);
        tinfo("client handshake rc %d", rc);
    }
    rSleep(200);
    teqi(handlerCalls, 0);
    rFreeSocket(client);
}

static void fiberMain(void *data)
{
    freeDuringHandshake();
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
