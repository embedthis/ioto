/**
    log-filter-defaults.tst.c - A filter naming only types (or only sources) keeps the default for the other

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "testme.h"
#include    "r.h"

/************************************ Code ************************************/

static void testTypesOnly(void)
{
    //  r.h documents sources as defaulting to "all"
    rSetLogFilter("error,info", NULL, 1);
    ttrue(rEmitLog("error", "web"));
    ttrue(rEmitLog("info", "auth"));
    tfalse(rEmitLog("trace", "web"));
}

static void testSourcesOnly(void)
{
    //  r.h documents types as defaulting to "error, info"
    rSetLogFilter(NULL, "all", 1);
    ttrue(rEmitLog("error", "web"));
    ttrue(rEmitLog("info", "auth"));
}

static void fiberMain(void *data)
{
    testTypesOnly();
    testSourcesOnly();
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
