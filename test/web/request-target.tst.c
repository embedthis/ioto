/*
    request-target.tst.c - Only an origin-form request-target reaches routing

    Route patterns are absolute ("/admin/"), so a target without a leading "/" misses every
    protected prefix and is caught by the catch-all, while the join with a document root that ends
    in "/" still names the protected file. A raw "#" is a byte a front end may keep in the path
    while the server truncated at it, so the two would apply different rules to one request.

    In-process host on port 4842 serving ./site/ with a protected /admin/ route.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4842"
#define SECRET   "Admin Area"

/************************************ Code ************************************/

static int request(cchar *method, cchar *target, char *buf, size_t size)
{
    cchar *segments[1];
    char  *req;
    int   status;

    req = sfmt("%s %s HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n", method, target);
    segments[0] = req;
    memset(buf, 0, size);
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, buf, size);
    rFree(req);
    return status;
}

static void refused(cchar *target, cchar *msg)
{
    char buf[8192];
    int  status;

    status = request("GET", target, buf, sizeof(buf));
    teqi(status, 400, "%s: GET %s", msg, target);
    tfalse(scontains(buf, SECRET) != 0, "%s: GET %s must not disclose the file", msg, target);
}

static void testOriginForm(void)
{
    char buf[8192];
    int  status;

    status = request("GET", "/index.html", buf, sizeof(buf));
    teqi(status, 200, "Origin-form is served");
    status = request("GET", "/index.html?a=1", buf, sizeof(buf));
    teqi(status, 200, "A query is served");
    status = request("GET", "/admin/secret.html", buf, sizeof(buf));
    teqi(status, 401, "The protected file is refused");

    refused("admin/secret.html", "A relative target");
    refused("admin/", "A relative directory target");
    refused("x/../admin/secret.html", "A relative dot-segment target");
    refused("?admin/secret.html", "A target that is only a query");
    refused("*", "An asterisk target for GET");
    status = request("OPTIONS", "*", buf, sizeof(buf));
    tneqi(status, 400, "OPTIONS * remains acceptable");
}

static void testQuerySplit(void)
{
    char buf[8192];
    int  status;

    //  Only the first "?" separates the query: a second one belongs to the query
    status = request("GET", "/test/show??a=1", buf, sizeof(buf));
    teqi(status, 200, "A doubled ? is served");
    tcontains(buf, "\"query\":{\"?a\":1}", "The query keeps its leading ?");
}

static void testFragment(void)
{
    char buf[8192];
    int  status;

    status = request("GET", "/index.html%23x", buf, sizeof(buf));
    teqi(status, 404, "An encoded # is a path byte");
    refused("/index.html#x", "A raw # in the request-target");
    refused("/admin/secret.html#/../../index.html", "A raw # must not hide path segments");
}

static void fiberMain(void *arg)
{
    WebHost *host;

    if (setup(NULL, NULL)) {
        host = startTestHost("{ web: { documents: './site/', listen: ['" ENDPOINT "'], routes: [ "
                             "{ match: '/admin/', role: 'admin', handler: 'file' }, "
                             "{ match: '/test/', handler: 'action' }, {} ] } }");
        if (host) {
            testOriginForm();
            testQuerySplit();
            testFragment();
            stopTestHost(host);
        }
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
