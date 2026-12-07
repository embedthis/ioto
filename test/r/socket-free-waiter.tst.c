/**
    socket-free-waiter.tst.c - A fiber blocked in rReadSocket or rWriteSocket must not touch the socket after
    another non-main fiber frees it

    From a non-main fiber, rFreeSocket only queues the resume of the waiting fiber, then frees the wait and the
    socket before the waiter runs. The waiter must return a negative error without touching the socket, and must
    be resumed only once.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "testme.h"
#include "r.h"

#if ME_UNIX_LIKE
#include <sys/socket.h>

/*********************************** Locals ***********************************/

static RSocket *sock;
static ssize   result;
static int     done;

/************************************ Code ************************************/

static RSocket *wrapFd(int fd)
{
    RSocket *sp;

    sp = rAllocSocket();
    sp->fd = fd;
    sp->wait = rAllocWait(fd);
    rSetSocketBlocking(sp, 0);
    return sp;
}

static void reader(void *arg)
{
    char buf[16];

    result = rReadSocket(sock, buf, sizeof(buf), rGetTicks() + 3000);
    //  The socket may be gone: touch nothing but locals
    done++;
}

static void writer(void *arg)
{
    char   *buf;
    size_t len;

    len = 4 * 1024 * 1024;
    buf = rAllocZero(len);
    result = rWriteSocket(sock, buf, len, rGetTicks() + 3000);
    rFree(buf);
    done++;
}

static void freeFromFiber(void *arg)
{
    ttrue(!rIsMain());
    rFreeSocket(sock);
    sock = 0;
}

static void run(bool write)
{
    int fds[2], size;

    done = 0;
    result = 0;
    ttrue(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
    if (write) {
        size = 4096;
        setsockopt(fds[0], SOL_SOCKET, SO_SNDBUF, &size, sizeof(size));
    }
    sock = wrapFd(fds[0]);
    rSpawnFiber(write ? "writer" : "reader", write ? writer : reader, NULL);

    //  A non-fast event runs on its own fiber, so the free is not on the main fiber
    rStartEvent((REventProc) freeFromFiber, NULL, 100);
    rSleep(400);

    tinfo("%s: done %d result %d", write ? "write" : "read", done, (int) result);
    teqi(done, 1);
    ttrue(result < 0);
    close(fds[1]);
}

static void fiberMain(void *data)
{
    run(0);
    run(1);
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
