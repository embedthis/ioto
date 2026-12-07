/*
    cors-config.tst.c - web.cors.origins must govern CORS on routed responses and preflights

    A listed origin is echoed on simple requests and preflights; an unlisted one never is.

    In-process host on port 4913.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4913"
#define LISTED   "https://console.example"
#define UNLISTED "https://evil.example"

#define CONFIG                                                              \
    "{web: {documents: './site', listen: ['" ENDPOINT "'],"                 \
    " cors: {origins: ['" LISTED "']},"                                     \
    " routes: [{match: '/api/', handler: 'action', methods: ['GET', 'POST', 'OPTIONS']},"  \
    "          {match: '/test/', handler: 'action'}, {}]}}"

/************************************ Code ************************************/

static void apiAction(Web *web)
{
    webAddHeaderStaticString(web, "Content-Type", "application/json");
    webWriteResponseString(web, 200, "{\"device\":\"config\"}\n");
}

static int fetch(cchar *method, cchar *uri, cchar *origin, cchar *extra, char *buf, size_t size)
{
    cchar *segments[1];
    char  *req;
    int   status;

    req = sfmt("%s %s HTTP/1.1\r\nHost: 127.0.0.1:4913\r\n%s%s%s%sConnection: close\r\n\r\n", method, uri,
               origin ? "Origin: " : "", origin ? origin : "", origin ? "\r\n" : "", extra ? extra : "");
    segments[0] = req;
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, buf, size);
    rFree(req);
    return status;
}

static int check(cchar *method, cchar *uri, cchar *origin, cchar *extra, char *buf, size_t size, int expect)
{
    int status;

    status = fetch(method, uri, origin, extra, buf, size);
    teqi(status, expect);
    return status;
}

static bool allowOrigin(cchar *buf, cchar *origin)
{
    char line[160];

    SFMT(line, "\r\nAccess-Control-Allow-Origin: %s\r\n", origin);
    return sncaselesscontains(buf, line, slen(buf)) != 0;
}

static void testConfiguredOrigins(void)
{
    WebHost *host;
    char    buf[8192];

    if ((host = startTestHost(CONFIG)) == 0) {
        return;
    }
    webAddAction(host, "/api/config", apiAction, NULL);

    //  Simple request from a listed origin: the browser needs the origin echoed to read the body
    check("GET", "/api/config", LISTED, NULL, buf, sizeof(buf), 200);
    ttrue(allowOrigin(buf, LISTED), "A listed origin is allowed on a routed response");
    tcontains(buf, "Origin", "Vary names Origin");

    //  Preflight from a listed origin
    check("OPTIONS", "/api/config", LISTED,
               "Access-Control-Request-Method: POST\r\nAccess-Control-Request-Headers: content-type\r\n",
               buf, sizeof(buf), 200);
    ttrue(allowOrigin(buf, LISTED), "A preflight from a listed origin is allowed");

    //  An unlisted origin is never echoed, on either path
    check("GET", "/api/config", UNLISTED, NULL, buf, sizeof(buf), 200);
    tfalse(allowOrigin(buf, UNLISTED), "An unlisted origin is not echoed");
    check("OPTIONS", "/api/config", UNLISTED, "Access-Control-Request-Method: POST\r\n", buf, sizeof(buf), 200);
    tfalse(allowOrigin(buf, UNLISTED), "A preflight from an unlisted origin is not echoed");
    tfalse(scontains(buf, "Access-Control-Allow-Credentials"), "No credentials are granted");

    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    testConfiguredOrigins();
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
