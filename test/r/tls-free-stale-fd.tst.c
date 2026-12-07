/**
    tls-free-stale-fd.tst.c - Freeing a TLS socket after rCloseSocket must not do TLS I/O on its old descriptor

    rCloseSocket closes the descriptor and rFreeSocket may run later, after an unrelated descriptor has reused the
    number. Freeing must neither consume bytes from that descriptor nor write a TLS record to it.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23140
#include "tls-common.h"

#if ME_UNIX_LIKE
#include <fcntl.h>
#include <sys/socket.h>

/*********************************** Locals ***********************************/

#define MESSAGE "GET /index.html HTTP/1.1\r\n"

static RSocket *held;
static bool    holdAccepted;


/************************************ Code ************************************/

static void serverFn(void *arg, RSocket *sp)
{
    if (holdAccepted) {
        //  Never answer the client's close_notify
        held = sp;
    } else {
        //  Close at once so the client sees EOF
        rFreeSocket(sp);
    }
}

static void staleDescriptor(cchar *label, bool hold)
{
    RSocket *client;
    Socket  pair[2], reused, other;
    char    buf[128];
    ssize   nbytes;
    int     fd;

    holdAccepted = hold;
    held = 0;
    client = rAllocSocket();
    rSetTls(client);
    rSetSocketVerify(client, 0, 0);
    teqi(rConnectSocket(client, "127.0.0.1", listenPort, rGetTicks() + 5 * TPS), 0);
    fd = (int) client->fd;
    if (!hold) {
        //  Peer closed: the client sees EOF so rCloseSocket skips rCloseTls
        rReadSocket(client, buf, sizeof(buf), rGetTicks() + TPS);
    }
    rCloseSocket(client);

    //  An unrelated connection takes the descriptor number
    ttrue(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    fcntl(pair[0], F_SETFL, O_NONBLOCK);
    fcntl(pair[1], F_SETFL, O_NONBLOCK);
    reused = (int) pair[0] == fd ? pair[0] : pair[1];
    other = reused == pair[0] ? pair[1] : pair[0];
    if ((int) reused != fd) {
        tinfo("%s: descriptor %d not reused, skipping", label, fd);
        close(pair[0]);
        close(pair[1]);
        rFreeSocket(client);
        rFreeSocket(held);
        return;
    }
    ttrue(send(other, MESSAGE, sizeof(MESSAGE) - 1, 0) == (ssize) (sizeof(MESSAGE) - 1));

    rFreeSocket(client);

    nbytes = recv(reused, buf, sizeof(buf), 0);
    teqz((ssize) nbytes, (ssize) (sizeof(MESSAGE) - 1));
    nbytes = recv(other, buf, sizeof(buf), 0);
    ttrue(nbytes <= 0);

    close(pair[0]);
    close(pair[1]);
    rFreeSocket(held);
}

static RSocket *startHolder(void)
{
    RSocket *sp;
    char    cert[256], key[256];
    int     port;

    SFMT(cert, "%s/valid.crt", CERT_DIR);
    SFMT(key, "%s/valid.key", CERT_DIR);
    if (!rFileExists(cert) || !rFileExists(key)) {
        return 0;
    }
    sp = rAllocSocket();
    rSetSocketCerts(sp, NULL, key, cert, NULL);
    rSetSocketVerify(sp, 0, 0);
    for (port = TLS_PORT; port < TLS_PORT + 10; port++) {
        if (rListenSocket(sp, "127.0.0.1", port, (RSocketProc) serverFn, NULL) == 0) {
            listenPort = port;
            return sp;
        }
    }
    rFreeSocket(sp);
    return 0;
}

static void fiberMain(void *data)
{
    RSocket *listen;

    if ((listen = startHolder()) == 0) {
        tskip("No test certificates");
    } else {
        staleDescriptor("peer silent", 1);
        staleDescriptor("peer closed", 0);
        rFreeSocket(listen);
    }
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
    tskip("Unix only");
    return 0;
}
#endif

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
