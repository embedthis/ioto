/*
    cors-vary-no-origin.tst.c - A response on a CORS host varies by Origin whether or not the request had one

    Access-Control-Allow-Origin depends on the request Origin. A cacheable response to a request without an
    Origin must still say Vary: Origin, or a shared cache serves it, without the CORS header, to a later
    cross-origin fetch.

    Runs an in-process host on port 4971.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4971"

/************************************ Code ************************************/

static int fetch(cchar *origin, char *vary, size_t size)
{
    cchar *segments[1], *cp, *end;
    char  *req, buf[4096];
    int   status;

    req = sfmt("GET /index.html HTTP/1.1\r\nHost: 127.0.0.1\r\n%s%s%sConnection: close\r\n\r\n",
               origin ? "Origin: " : "", origin ? origin : "", origin ? "\r\n" : "");
    segments[0] = req;
    memset(buf, 0, sizeof(buf));
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, buf, sizeof(buf) - 1);
    rFree(req);
    vary[0] = '\0';
    if ((cp = sncaselesscontains(buf, "\r\nVary: ", slen(buf))) != 0) {
        cp += 8;
        end = strstr(cp, "\r\n");
        sncopy(vary, size, cp, end ? (size_t) (end - cp) : slen(cp));
    }
    return status;
}

static void testVaryOrigin(void)
{
    WebHost *host;
    char    vary[256];

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "cors: { origins: ['https://app.example'] }, "
                         "routes: [ { cache: { maxAge: 600 } } ] } }");
    if (!host) {
        return;
    }
    teqi(fetch("https://app.example", vary, sizeof(vary)), 200);
    tcontains(vary, "Origin", "A CORS response varies by Origin");

    teqi(fetch(NULL, vary, sizeof(vary)), 200);
    tcontains(vary, "Origin", "A response without Origin on a CORS host must still carry Vary: Origin");
    stopTestHost(host);
}

static void testNoVaryWithoutCors(void)
{
    WebHost *host;
    char    vary[256];

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "routes: [ { cache: { maxAge: 600 } } ] } }");
    if (!host) {
        return;
    }
    teqi(fetch(NULL, vary, sizeof(vary)), 200);
    tfalse(scontains(vary, "Origin") != 0, "A host with no CORS policy does not vary by Origin");
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testVaryOrigin();
        testNoVaryWithoutCors();
    }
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
