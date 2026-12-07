/*
    cross-site.tst.c - A browser's cross-site state-changing request does not reach the handler

    An unsafe method whose Origin or Fetch Metadata names another site is refused unless the Origin is this
    host's own or listed in web.cors.origins, or the route sets crossSite. Clients sending neither header are
    unaffected.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef CS_PORT
    #define CS_PORT "4991"
#endif
#define ENDPOINT "http://127.0.0.1:" CS_PORT
#define FOREIGN  "https://evil.example"
#define LISTED   "https://console.example"

#define CONFIG                                                                                      \
    "{ web: { documents: './site/', listen: ['" ENDPOINT "'], cors: { origins: ['" LISTED "'] },"   \
    " routes: [ { match: '/callback/', handler: 'action', crossSite: true },"                       \
    " { match: '/test/', handler: 'action', methods: ['DELETE', 'GET', 'POST', 'PUT'] }, {} ] } }"

static int runs;

/************************************ Code ************************************/

static void markAction(Web *web)
{
    runs++;
    webWriteResponseString(web, 200, "ran\n");
}

/*
    Send a request with the optional Origin and extra header lines. Returns the status.
 */
static int exchange(cchar *method, cchar *uri, cchar *origin, cchar *extra)
{
    cchar *segments[1];
    char  *req, buf[8192];
    int   status;

    req = sfmt("%s %s HTTP/1.1\r\nHost: 127.0.0.1:" CS_PORT "\r\n%s%s%s%s"
               "Content-Length: 0\r\nConnection: close\r\n\r\n", method, uri,
               origin ? "Origin: " : "", origin ? origin : "", origin ? "\r\n" : "", extra ? extra : "");
    segments[0] = req;
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, buf, sizeof(buf));
    rFree(req);
    return status;
}

static void testCrossSite(void)
{
    WebHost *host;
    int     before;

    if ((host = startTestHost(CONFIG)) == 0) {
        return;
    }
    webAddAction(host, "/test/mark", markAction, NULL);
    webAddAction(host, "/callback/mark", markAction, NULL);

    before = runs;
    teqi(exchange("POST", "/test/mark", FOREIGN, NULL), 403, "A cross-site POST is refused");
#if ME_WEB_MUTATIONS
    teqi(exchange("PUT", "/test/mark", FOREIGN, NULL), 403, "A cross-site PUT is refused");
    teqi(exchange("DELETE", "/test/mark", FOREIGN, NULL), 403, "A cross-site DELETE is refused");
#endif
    teqi(exchange("POST", "/test/mark", "null", NULL), 403, "An opaque (null) origin POST is refused");
    teqi(exchange("POST", "/test/mark", NULL, "Sec-Fetch-Site: cross-site\r\n"), 403,
         "Fetch Metadata cross-site is refused");
    teqi(exchange("POST", "/test/mark", ENDPOINT, "Sec-Fetch-Site: cross-site\r\n"), 200,
         "An Origin that is this host's own is accepted");
    teqi(runs, before + 1, "The action ran only for the own-origin request");

    before = runs;
    teqi(exchange("POST", "/test/mark", ENDPOINT, NULL), 200, "Same origin is accepted");
    teqi(exchange("POST", "/test/mark", LISTED, NULL), 200, "A web.cors.origins origin is accepted");
    teqi(exchange("POST", "/test/mark", NULL, NULL), 200, "A client without Origin is accepted");
    teqi(exchange("POST", "/test/mark", NULL, "Sec-Fetch-Site: same-origin\r\n"), 200,
         "Fetch Metadata same-origin is accepted");
    teqi(exchange("GET", "/test/mark", FOREIGN, NULL), 200, "A cross-site GET is not state-changing");
    teqi(runs, before + 5, "The accepted requests ran");

    teqi(exchange("POST", "/callback/mark", FOREIGN, NULL), 200, "A crossSite route accepts another site's form");
    stopTestHost(host);
}

static void testNoCorsList(void)
{
    WebHost *host;

    host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], "
                         "routes: [ { match: '/test/', handler: 'action' }, {} ] } }");
    if (!host) {
        return;
    }
    teqi(exchange("POST", "/test/show", FOREIGN, NULL), 403,
         "Without web.cors.origins only the own origin is accepted");
    teqi(exchange("POST", "/test/show", LISTED, NULL), 403, "No origin is listed");
    teqi(exchange("POST", "/test/show", ENDPOINT, NULL), 200, "The own origin is accepted");
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testCrossSite();
        testNoCorsList();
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
