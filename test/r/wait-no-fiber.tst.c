/**
    wait-no-fiber.tst.c - A wait handler that cannot get a fiber must run once, not once per poll

    When the fiber pool is exhausted, the handler run is deferred. Later polls that report the fd, or an expired
    deadline, must not queue further runs of the same handler while one is pending.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "testme.h"
#include "r.h"

#if ME_UNIX_LIKE
#include <sys/socket.h>

/*********************************** Locals ***********************************/

static RWait *wp;
static int   calls;

/************************************ Code ************************************/

static void handler(void *arg, int mask)
{
    (void) arg;
    (void) mask;
    calls++;
    //  The first run owns the connection and disarms the wait, as webProcessRequest does
    rSetWaitHandler(wp, NULL, NULL, 0, 0, 0);
}

static void exhaustPool(void)
{
    uint64 hits, misses;
    int    active, max, pooled, poolMax, poolMin;

    rGetFiberStats(&active, &max, &pooled, &poolMax, &poolMin, &hits, &misses);
    rSetFiberLimits(active, 0, 0);
}

static void run(cchar *label, bool useDeadline, int writes)
{
    int fds[2], i;

    calls = 0;
    ttrue(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
    fcntl(fds[0], F_SETFL, O_NONBLOCK);
    wp = rAllocWait(fds[0]);

    exhaustPool();
    rSetWaitHandler(wp, (RWaitProc) handler, NULL, R_READABLE, useDeadline ? rGetTicks() + 20 : 0, 0);
    for (i = 0; i < writes; i++) {
        (void) !write(fds[1], "x", 1);
        rSleep(50);
    }
    rSleep(200);

    //  Free the pool and let any deferred handlers run
    rSetFiberLimits(0, 0, 4);
    rSleep(300);
    tinfo("%s: handler ran %d times", label, calls);
    teqi(calls, 1);

    rFreeWait(wp);
    close(fds[0]);
    close(fds[1]);
}

/*
    A pending deferred run is cancelled when the wait is freed
 */
static void cancelOnFree(void)
{
    int fds[2];

    calls = 0;
    ttrue(socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
    fcntl(fds[0], F_SETFL, O_NONBLOCK);
    wp = rAllocWait(fds[0]);

    exhaustPool();
    rSetWaitHandler(wp, (RWaitProc) handler, NULL, R_READABLE, 0, 0);
    (void) !write(fds[1], "x", 1);
    rSleep(100);
    rFreeWait(wp);
    wp = 0;
    rSetFiberLimits(0, 0, 4);
    rSleep(200);
    teqi(calls, 0);
    close(fds[0]);
    close(fds[1]);
}

static void fiberMain(void *data)
{
    run("readable", 0, 3);
    run("deadline", 1, 0);
    cancelOnFree();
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
