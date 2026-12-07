/**
    wait-stale-fd.tst.c - The wait of a closed socket must not disturb the wait that reused its fd number

    A socket closed before its wait is freed releases the fd number, and the next socket takes both the number
    and the registration. Freeing or re-arming the older wait must leave the newer one registered.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "testme.h"
#include "r.h"

#if ME_UNIX_LIKE
#include <sys/socket.h>

/*********************************** Locals ***********************************/

static int calls;

/************************************ Code ************************************/

static void handler(void *arg, int mask)
{
    char buf[8];

    (void) mask;
    calls++;
    (void) !read((int) (ssize) arg, buf, sizeof(buf));
}

/*
    Close the first socket and open a second on the same fd number. Return false if the number was not reused.
 */
static bool reuseFd(int a[2], int b[2], RWait **wa, RWait **wb)
{
    ttrue(socketpair(AF_UNIX, SOCK_STREAM, 0, a) == 0);
    *wa = rAllocWait(a[0]);
    close(a[0]);

    ttrue(socketpair(AF_UNIX, SOCK_STREAM, 0, b) == 0);
    if (b[0] != a[0]) {
        tinfo("fd number not reused (%d vs %d)", b[0], a[0]);
        rFreeWait(*wa);
        close(a[1]);
        close(b[0]);
        close(b[1]);
        return 0;
    }
    fcntl(b[0], F_SETFL, O_NONBLOCK);
    *wb = rAllocWait(b[0]);
    return 1;
}

static void freeStale(void)
{
    RWait *wa, *wb;
    int   a[2], b[2], rc;

    if (!reuseFd(a, b, &wa, &wb)) {
        return;
    }
    rFreeWait(wa);

    (void) !write(b[1], "x", 1);
    rc = rWaitForIO(wb, R_READABLE, rGetTicks() + 1000);
    ttrue(rc > 0 && (rc & R_READABLE));

    rFreeWait(wb);
    close(a[1]);
    close(b[0]);
    close(b[1]);
}

static void armStale(void)
{
    RWait *wa, *wb;
    int   a[2], b[2];

    if (!reuseFd(a, b, &wa, &wb)) {
        return;
    }
    calls = 0;
    rSetWaitHandler(wb, (RWaitProc) handler, (void*) (ssize) b[0], R_READABLE, 0, R_WAIT_MAIN_FIBER);
    rSetWaitMask(wa, R_READABLE, 0);
    (void) !write(b[1], "x", 1);
    rSleep(100);
    teqi(calls, 1);

    rSetWaitMask(wa, 0, 0);
    (void) !write(b[1], "x", 1);
    rSleep(100);
    teqi(calls, 2);

    rFreeWait(wa);
    (void) !write(b[1], "x", 1);
    rSleep(100);
    teqi(calls, 3);

    rFreeWait(wb);
    close(a[1]);
    close(b[0]);
    close(b[1]);
}

static void watchdog(void *arg)
{
    tfail("Wait on the reused fd was never resumed");
    exit(1);
}

static void fiberMain(void *data)
{
    rStartEvent(watchdog, 0, 5000);
    freeStale();
    armStale();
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
