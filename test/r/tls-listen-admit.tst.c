/**
    tls-listen-admit.tst.c - A listener's admission callback bounds connections before they hold a fiber

    acceptSocket consults the admission callback before spawning the connection's fiber, and counts the
    admitted TLS connections in listen->handshakes until their handshake completes. The handshake of an
    admitted connection is bounded by the listener's handshake timeout, not the fixed 30 second default.
    An admitted connection freed before dispatch is reported to the release callback, with its peer address.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23140
#include "tls-common.h"

/*********************************** Locals ***********************************/

#define MAX_HANDSHAKES 1

static int admitCalls;
static int handlerCalls;
static int releaseCalls;
static bool peerRecorded;

/************************************ Code ************************************/

static bool admitConnection(void *arg, RSocket *listen, RSocket *sp)
{
    admitCalls++;
    peerRecorded = smatch(rGetSocketPeerAddress(sp), "127.0.0.1");
    return listen->handshakes < MAX_HANDSHAKES;
}

static void releaseConnection(void *arg, RSocket *listen, RSocket *sp)
{
    releaseCalls++;
    ttrue(smatch(rGetSocketPeerAddress(sp), "127.0.0.1"));
}

static void handler(void *arg, RSocket *sp)
{
    handlerCalls++;
    rFreeSocket(sp);
}

static RSocket *connectSilent(int port)
{
    RSocket *sp;

    sp = rAllocSocket();
    ttrue(rConnectSocket(sp, "127.0.0.1", port, rGetTicks() + 5 * TPS) == 0);
    return sp;
}

static bool isClosed(RSocket *sp)
{
    char buf[16];

    return rReadSocket(sp, buf, sizeof(buf), rGetTicks() + TPS) < 0;
}

static void admitAndBound(void)
{
    RSocket *listen, *held, *refused, *late;
    char    cert[256], key[256];
    int     port, rc;

    SFMT(cert, "%s/valid.crt", CERT_DIR);
    SFMT(key, "%s/valid.key", CERT_DIR);
    if (!rFileExists(cert) || !rFileExists(key)) {
        tskip("No test certificates");
        return;
    }
    listen = rAllocSocket();
    rSetSocketCerts(listen, NULL, key, cert, NULL);
    rSetSocketVerify(listen, 0, 0);
    rSetSocketAdmit(listen, (RSocketAdmit) admitConnection, (RSocketRelease) releaseConnection, TPS / 2);
    for (port = TLS_PORT; port < TLS_PORT + 10; port++) {
        if (rListenSocket(listen, "127.0.0.1", port, (RSocketProc) handler, NULL) == 0) {
            break;
        }
    }
    ttrue(port < TLS_PORT + 10);

    //  The first silent connection is admitted and held in its handshake, the second is refused at once
    held = connectSilent(port);
    rSleep(100);
    teqi(listen->handshakes, 1);
    ttrue(peerRecorded, "The admit callback must see the peer address");
    refused = connectSilent(port);
    rSleep(100);
    teqi(admitCalls, 2);
    teqi(listen->handshakes, 1);
    ttrue(isClosed(refused));
    teqi(releaseCalls, 0, "A refused connection was never admitted, so it is not released");

    //  The held handshake expires at the listener's budget rather than the 30 second default
    rSleep(TPS / 2);
    teqi(listen->handshakes, 0);
    ttrue(isClosed(held));
    teqi(releaseCalls, 1, "An admitted connection whose handshake failed is released");

    //  Capacity is back: a real client is admitted and reaches the handler
    late = connectSilent(port);
    late->tls = rAllocTls(late);
    rSetTlsVerify(late->tls, 0, 0);
    if (rConfigTls(late->tls, 0) == 0) {
        rc = rUpgradeTls(late->tls, late->fd, TEST_HOST, rGetTicks() + 2 * TPS);
        teqi(rc, 0);
    }
    rSleep(100);
    teqi(handlerCalls, 1);
    teqi(listen->handshakes, 0);
    teqi(releaseCalls, 1, "A dispatched connection belongs to the handler and is not released");

    rFreeSocket(held);
    rFreeSocket(refused);
    rFreeSocket(late);
    rFreeSocket(listen);
}

static void fiberMain(void *data)
{
    admitAndBound();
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
