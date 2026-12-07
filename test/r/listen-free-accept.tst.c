/**
    listen-free-accept.tst.c - A plain listener freed between accept and the connection fiber must not be used

    acceptSocket spawns socketHandlerFiber, which starts from a later event. If the owner frees the listening
    socket and its argument before that event runs (a host restart), the connection must be refused rather than
    dispatched to the handler with the freed listener and argument.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "testme.h"
#include "r.h"

/*********************************** Locals ***********************************/

#define TEST_PORT 23300

typedef struct Owner {
    int value;
} Owner;

static RSocket *listener;
static Owner   *owner;
static int     handlerCalls;
static int     stopped;

/************************************ Code ************************************/

static void ownerHandler(Owner *data, RSocket *sp)
{
    handlerCalls++;
    rFreeSocket(sp);
}

//  Runs from an event queued before the connection fiber's start event
static void stopOwner(void *data)
{
    rFreeSocket(listener);
    rFree(owner);
    listener = 0;
    owner = 0;
    stopped = 1;
}

static bool admit(cvoid *data, RSocket *listen, RSocket *sp)
{
    rStartEvent((REventProc) stopOwner, NULL, 0);
    return 1;
}

//  The listener is being freed, so its owner may be gone and must not be called
static void release(cvoid *data, RSocket *listen, RSocket *sp)
{
    tfail("Release must not be called once the listener is freed");
}

static void freeBeforeDispatch(void)
{
    RSocket *client;
    int     port;

    owner = rAllocType(Owner);
    listener = rAllocSocket();
    rSetSocketAdmit(listener, admit, release, 0);
    for (port = TEST_PORT; port < TEST_PORT + 50; port++) {
        if (rListenSocket(listener, "127.0.0.1", port, (RSocketProc) ownerHandler, owner) == 0) {
            break;
        }
    }
    ttrue(port < TEST_PORT + 50);

    client = rAllocSocket();
    ttrue(rConnectSocket(client, "127.0.0.1", port, rGetTicks() + 5 * TPS) == 0);
    rSleep(200);
    ttrue(stopped);
    teqi(handlerCalls, 0);
    rFreeSocket(client);
}

static void fiberMain(void *data)
{
    freeBeforeDispatch();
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
