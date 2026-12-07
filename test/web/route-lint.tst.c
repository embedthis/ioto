/*
    route-lint.tst.c - A role route that can never select a request is reported at startup

    A non-canonical match (no leading "/", or an empty, "." or ".." segment) is rewritten to the form requests
    arrive in, and a role route shadowed by a broader earlier route is reported.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef RL_PORT
    #define RL_PORT "4989"
#endif
#define ENDPOINT "http://127.0.0.1:" RL_PORT

static RBuf *captured;

/************************************ Code ************************************/

static void captureLog(cchar *type, cchar *source, cchar *msg)
{
    rPutToBuf(captured, "%s: %s: %s\n", type, source, msg);
}

static int fetch(cchar *path)
{
    Url  *up;
    char url[256];
    int  status;

    up = urlAlloc(0);
    status = urlFetch(up, "GET", sfmtbuf(url, sizeof(url), "%s%s", ENDPOINT, path), NULL, 0, NULL);
    urlFree(up);
    return status;
}

/*
    Start a host with the routes, capturing the log of the startup. The caller reads the log from captured and
    stops the host.
 */
static WebHost *startRoutes(cchar *routes)
{
    WebHost     *host;
    RLogHandler prior;
    char        *config;

    config = sfmt("{ web: { documents: './site/', listen: ['" ENDPOINT "'], routes: [ %s ] } }", routes);
    captured = rAllocBuf(1024);
    prior = rSetLogHandler(captureLog);
    host = startTestHost(config);
    rSetLogHandler(prior);
    rFree(config);
    return host;
}

static void stopRoutes(WebHost *host)
{
    stopTestHost(host);
    rFreeBuf(captured);
    captured = 0;
}

static void testMissingLeadingSlash(void)
{
    WebHost *host;

    if ((host = startRoutes("{ match: 'admin/', role: 'admin' }, {}")) != 0) {
        tcontains(rBufToString(captured), "Route match 'admin/' is not in canonical request form, using '/admin/'");
        teqi(fetch("/admin/secret.html"), 401, "A role route lacking the leading slash still protects its subtree");
        teqi(fetch("/index.html"), 200, "The catch-all still serves other documents");
        stopRoutes(host);
    }
}

static void testDotSegments(void)
{
    WebHost *host;

    if ((host = startRoutes("{ match: '/admin//', role: 'admin' }, { match: '/x/../basic/', role: 'admin' }, {}"))) {
        tcontains(rBufToString(captured), "using '/admin/'");
        tcontains(rBufToString(captured), "using '/basic/'");
        teqi(fetch("/admin/secret.html"), 401, "An empty segment is removed from the match");
        teqi(fetch("/basic/secret.html"), 401, "A dot-dot segment is resolved in the match");
        stopRoutes(host);
    }
}

static void testUnreachableMatch(void)
{
    WebHost *host;

    if ((host = startRoutes("{ match: '/a/../../b/', role: 'admin' }, { match: '/back\\\\slash/', role: 'admin' }, {}"))) {
        tcontains(rBufToString(captured), "Route match '/a/../../b/' is not a request path");
        tcontains(rBufToString(captured), "Route match '/back\\slash/' is not a request path");
        stopRoutes(host);
    }
}

static void testShadowedRoute(void)
{
    WebHost *host;
    cchar   *log;

    if ((host = startRoutes("{ match: '/basic/' }, { match: '/basic/admin/', role: 'admin' }, "
                            "{ match: '/digest', role: 'user' }, { match: '/digest/x/', role: 'admin' }, {}"))) {
        log = rBufToString(captured);
        tcontains(log, "Route '/basic/admin/' (role 'admin') is never selected: the earlier route '/basic/'");
        tcontains(log, "Route '/digest/x/' (role 'admin') is never selected: the earlier route '/digest'");
        stopRoutes(host);
    }
    if ((host = startRoutes("{ match: '/basic/' }, { match: '', role: 'admin' }"))) {
        tfalse(scontains(rBufToString(captured), "never selected") != NULL,
               "A catch-all after a narrower route is not shadowed");
        stopRoutes(host);
    }
    if ((host = startRoutes("{ role: 'user' }, { match: '/basic/', role: 'admin' }"))) {
        tcontains(rBufToString(captured), "the earlier route '(catch-all)'");
        stopRoutes(host);
    }
}

static void testWellFormedTable(void)
{
    WebHost *host;
    cchar   *log;

    if ((host = startRoutes("{ match: '/admin/secret.html', role: 'admin' }, { match: '/admin/', role: 'user' }, "
                            "{ match: '/admin', role: 'admin' }, { match: '/basic/', role: 'admin' }, "
                            "{ match: '/', role: 'user' }, {}"))) {
        log = rBufToString(captured);
        tfalse(scontains(log, "canonical") != NULL, "A canonical table is not rewritten");
        tfalse(scontains(log, "never selected") != NULL, "An ordered table reports no shadow");
        tfalse(scontains(log, "not a request path") != NULL, "A canonical table has no unreachable match");
        stopRoutes(host);
    }
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testMissingLeadingSlash();
        testDotSegments();
        testUnreachableMatch();
        testShadowedRoute();
        testWellFormedTable();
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
