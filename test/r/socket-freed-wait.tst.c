/**
    socket-freed-wait.tst.c - Socket I/O on a socket freed by another fiber while waiting reports R_ERR_CANT_COMPLETE

    R_ERR_CANT_COMPLETE tells the caller that it no longer owns the socket.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23500
#include "tls-common.h"

/*********************************** Locals ***********************************/

#define OP_READ    1
#define OP_WRITE   2
#define OP_CONNECT 3

#define WRITE_CHUNK (1024 * 1024)

static RSocket *peer;
static RSocket *client;
static int     port;
static ssize   result;
static int     done;

/************************************ Code ************************************/

//  Hold the accepted connection and never read or write it, so the client's I/O blocks
static void holdFn(void *arg, RSocket *sp)
{
    peer = sp;
}

static void ioFiber(void *arg)
{
    char *buf;
    int  op;

    op = (int) (ssize) arg;
    if (op == OP_READ) {
        buf = rAlloc(64);
        result = rReadSocket(client, buf, 64, rGetTicks() + 10 * TPS);
    } else if (op == OP_WRITE) {
        //  Write until the peer's receive and our send buffers fill. Windows auto-tunes them to absorb a lot.
        buf = rAlloc(WRITE_CHUNK);
        memset(buf, 'x', WRITE_CHUNK);
        do {
            result = rWriteSocket(client, buf, WRITE_CHUNK, rGetTicks() + 10 * TPS);
        } while (result > 0);
    } else {
        buf = 0;
        client = rAllocSocket();
        rSetSocketVerify(client, 0, 0);
        rSetTls(client);
        result = rConnectSocket(client, "127.0.0.1", port, rGetTicks() + 10 * TPS);
    }
    rFree(buf);
    done = 1;
}

static void freeWhileWaiting(cchar *name, int op)
{
    Ticks deadline;

    peer = 0;
    done = 0;
    result = 0;
    if (op != OP_CONNECT) {
        client = rAllocSocket();
        if (rConnectSocket(client, "127.0.0.1", port, rGetTicks() + 5 * TPS) < 0) {
            tfail("Cannot connect");
            return;
        }
    }
    rSpawnFiber(name, ioFiber, (void*) (ssize) op);

    //  Let the fiber block, then free its socket from this fiber
    rSleep(300);
    tinfo("%s", name);
    tfalse(done, "%s finished before its socket was freed, result %d", name, (int) result);
    rFreeSocket(client);
    client = 0;

    for (deadline = rGetTicks() + 5 * TPS; !done && rGetTicks() < deadline; ) {
        rSleep(10);
    }
    ttrue(done);
    teqz(result, R_ERR_CANT_COMPLETE);
    rFreeSocket(peer);
}

static void fiberMain(void *data)
{
    RSocket *listen;

    listen = rAllocSocket();
    for (port = TLS_PORT; port < TLS_PORT + 10; port++) {
        if (rListenSocket(listen, "127.0.0.1", port, (RSocketProc) holdFn, 0) == 0) {
            break;
        }
    }
    ttrue(port < TLS_PORT + 10);

    freeWhileWaiting("read", OP_READ);
    freeWhileWaiting("write", OP_WRITE);
#if ME_COM_SSL
    //  A plain listener never answers the client hello, so the client handshake waits
    freeWhileWaiting("connect", OP_CONNECT);
#endif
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
