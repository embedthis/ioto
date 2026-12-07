/**
    watch-signal.tst.c - A watcher removed after rSignal and before delivery must not be invoked

    rSignal queues one delivery per watcher. rWatchOff frees the watcher immediately, so the queued delivery
    must not read the freed watcher or invoke it.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "testme.h"
#include "r.h"

/*********************************** Locals ***********************************/

static int calls, keptCalls;

/************************************ Code ************************************/

static void onEvent(void *data, cvoid *arg)
{
    calls++;
}

static void onKept(void *data, cvoid *arg)
{
    keptCalls++;
}

static void fiberMain(void *arg)
{
    rWatch("test:signal", (RWatchProc) onEvent, NULL);
    rWatch("test:signal", (RWatchProc) onKept, NULL);
    rSignal("test:signal");
    rWatchOff("test:signal", (RWatchProc) onEvent, NULL);
    rSleep(50);
    teqi(calls, 0);
    teqi(keptCalls, 1);
    rWatchOff("test:signal", (RWatchProc) onKept, NULL);
    rStop();
}

int main(void)
{
    rInit((RFiberProc) fiberMain, 0);
    rServiceEvents();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
