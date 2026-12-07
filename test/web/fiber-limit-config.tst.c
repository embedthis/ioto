/*
    fiber-limit-config.tst.c - webGetFiberLimit reads web.limits.connections as the host does

    A negative connection limit falls back to the default rather than shrinking the fiber ceiling,
    and "unlimited" does not overflow int.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/************************************ Code ************************************/

static int fiberLimit(cchar *connections)
{
    Json *config;
    char text[128];
    int  limit;

    config = jsonParse(SFMT(text, "{web: {limits: {connections: '%s'}}}", connections), 0);
    limit = webGetFiberLimit(config, 8);
    jsonFree(config);
    return limit;
}

static void testFiberLimit(void)
{
    int standard, limit;

    standard = fiberLimit("100");
    teqi(standard, 108);
    limit = fiberLimit("-1");
    teqi(limit, standard);
    limit = fiberLimit("-20");
    teqi(limit, standard);
    limit = fiberLimit("unlimited");
    ttrue(limit > standard);
}

static void fiberMain(void *arg)
{
    testFiberLimit();
    rStop();
}

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
