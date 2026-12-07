/*
    hook-xsrf-order.tst.c - A route's XSRF requirement must be enforced before WEB_HOOK_RUN

    A custom handler run from the hook on an xsrf route must not execute for a POST without a token.

    In-process host on port 4905.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

static int hookRuns;

/************************************ Code ************************************/

static int customHook(Web *web, int event)
{
    if (event == WEB_HOOK_RUN && sstarts(web->path, "/hooked/")) {
        //  Stands for a custom handler with a side effect
        hookRuns++;
        webWriteResponseString(web, 200, "hooked\n");
    }
    return 0;
}

static int fetch(cchar *method, cchar *url, cchar *body, cchar *headers)
{
    Url *up;
    int status;

    up = urlAlloc(0);
    status = urlFetch(up, method, url, body, body ? (size_t) -1 : 0, headers);
    urlFree(up);
    return status;
}

static void testXsrfBeforeRunHook(void)
{
    WebHost *host;

    if ((host = startTestHost("{web: {documents: './site', listen: ['http://127.0.0.1:4905'],"
                              " routes: [ {match: '/hooked/', handler: 'action', xsrf: true}, {} ]}}")) != 0) {
        webSetHook(host, customHook);
        hookRuns = 0;
        fetch("POST", "http://127.0.0.1:4905/hooked/op", "{}", "Content-Type: application/json\r\n");
        teqi(hookRuns, 0, "A POST without an XSRF token must not reach the RUN hook of an xsrf route");
        stopTestHost(host);
    }
}

static void fiberMain(void *arg)
{
    testXsrfBeforeRunHook();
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
