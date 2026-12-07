/**
    tls-truncation-eof.tst.c - A disorderly close must be distinguishable from an orderly end of stream

    A TLS peer that closes the transport without a close_notify, or a TCP reset, ends the stream abnormally. The
    socket is then marked R_SOCKET_ABORTED as well as R_SOCKET_EOF, so a close-delimited protocol can refuse a
    truncated body. An orderly close (close_notify, or a TCP FIN on a plain socket) sets only R_SOCKET_EOF.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23400
#include "tls-common.h"

#if ME_UNIX_LIKE
#include <sys/socket.h>

/*********************************** Locals ***********************************/

#define CLOSE_ORDERLY   0               //  close_notify (TLS) or FIN (plain)
#define CLOSE_TRUNCATE  1               //  TLS: FIN without close_notify
#define CLOSE_RESET     2               //  RST

static int closeMode;

/************************************ Code ************************************/

static void sendThenClose(void *arg, RSocket *sp)
{
    struct linger linger;
    char          buf[100];

    (void) arg;
    memset(buf, 'd', sizeof(buf));
    rWriteSocket(sp, buf, sizeof(buf), rGetTicks() + TPS);
    if (closeMode == CLOSE_TRUNCATE) {
        shutdown(sp->fd, SHUT_RDWR);
    } else if (closeMode == CLOSE_RESET) {
        //  rCloseSocket always shuts down first (FIN), so abort the connection here to send an RST
        linger.l_onoff = 1;
        linger.l_linger = 0;
        setsockopt(sp->fd, SOL_SOCKET, SO_LINGER, (char*) &linger, sizeof(linger));
        close(sp->fd);
        sp->fd = INVALID_SOCKET;
    }
    rFreeSocket(sp);
}

static RSocket *listenOn(bool tls)
{
    RSocket *sp;
    char    cert[256], key[256];
    int     port;

    sp = rAllocSocket();
    if (tls) {
        SFMT(cert, "%s/valid.crt", CERT_DIR);
        SFMT(key, "%s/valid.key", CERT_DIR);
        if (!rFileExists(cert) || !rFileExists(key)) {
            rFreeSocket(sp);
            return 0;
        }
        rSetSocketCerts(sp, NULL, key, cert, NULL);
        rSetSocketVerify(sp, 0, 0);
    }
    for (port = TLS_PORT; port < TLS_PORT + 20; port++) {
        if (rListenSocket(sp, "127.0.0.1", port, (RSocketProc) sendThenClose, NULL) == 0) {
            listenPort = port;
            return sp;
        }
    }
    rFreeSocket(sp);
    return 0;
}

/*
    Read to end of stream and return the socket flags seen at the end
 */
static int readToEnd(bool tls, ssize *total)
{
    RSocket *client;
    char    buf[256];
    ssize   nbytes;
    int     flags;

    *total = 0;
    client = rAllocSocket();
    if (tls) {
        rSetSocketCerts(client, CA_CERT, NULL, NULL, NULL);
        rSetSocketVerify(client, 1, 1);
    }
    if (rConnectSocket(client, TEST_HOST, listenPort, rGetTicks() + 5 * TPS) < 0) {
        rFreeSocket(client);
        return -1;
    }
    while ((nbytes = rReadSocket(client, buf, sizeof(buf), rGetTicks() + 5 * TPS)) > 0) {
        *total += nbytes;
    }
    flags = client->flags;
    rFreeSocket(client);
    return flags;
}

static void check(bool tls, int mode, bool aborted)
{
    RSocket *listen;
    ssize   total;
    int     flags;

    if ((listen = listenOn(tls)) == 0) {
        tskip("No test certificates or port");
        return;
    }
    closeMode = mode;
    flags = readToEnd(tls, &total);
    rFreeSocket(listen);
    rSleep(20);

    ttrue(flags >= 0, "connect failed");
    teqz((size_t) total, (size_t) 100);
    ttrue(flags & R_SOCKET_EOF);
    if (aborted) {
        ttrue(flags & R_SOCKET_ABORTED, "%s mode %d must be marked aborted", tls ? "TLS" : "plain", mode);
    } else {
        tfalse(flags & R_SOCKET_ABORTED, "%s mode %d must not be marked aborted", tls ? "TLS" : "plain", mode);
    }
}

static void fiberMain(void *data)
{
    check(0, CLOSE_ORDERLY, 0);
    check(0, CLOSE_RESET, 1);
    check(1, CLOSE_ORDERLY, 0);
    check(1, CLOSE_TRUNCATE, 1);
    rStop();
}

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
    return 0;
}

#else
int main(void)
{
    return 0;
}
#endif

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
