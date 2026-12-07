/**
    event-stop-due.tst.c - rStopEvent must cancel an event that is due but has not yet run

    rRunEvents takes every due event off the queue before running any of them. An event that runs earlier in the
    same pass and stops a later one must prevent it from running, for both fast and fiber events.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "testme.h"
#include "r.h"

/*********************************** Locals ***********************************/

typedef struct Obj {
    REvent timer;
    int value;
} Obj;

static Obj *obj;
static int stopRc, timerRan, tornDown;

/************************************ Code ************************************/

static void objTimer(Obj *op)
{
    timerRan += op->value;
}

static void teardown(void *arg)
{
    stopRc = rStopEvent(obj->timer);
    rFree(obj);
    obj = 0;
    tornDown = 1;
}

static void run(bool fast)
{
    stopRc = 99;
    timerRan = 0;
    tornDown = 0;
    obj = rAllocType(Obj);
    obj->value = 1;

    //  Same due time: teardown is linked first so it runs first in the pass
    if (fast) {
        rStartFastEvent(teardown, 0, 20);
        obj->timer = rStartFastEvent((REventProc) objTimer, obj, 20);
    } else {
        rStartEvent(teardown, 0, 20);
        obj->timer = rStartEvent((REventProc) objTimer, obj, 20);
    }
    rSleep(200);
    tinfo("%s: rStopEvent returned %d, stopped timer ran %d", fast ? "fast" : "fiber", stopRc, timerRan);
    ttrue(tornDown);
    teqi(stopRc, 0);
    teqi(timerRan, 0);
}

static void fiberMain(void *data)
{
    run(1);
    run(0);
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
