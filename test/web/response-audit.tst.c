/*
    response-audit.tst.c - Response edge cases

    - A JSON document the serializer refuses is answered with an error, not an empty 200, and the
      error carries a single Content-Type.
    - A trim pattern ending in "/" leaves an absolute path, so the destination route still authorizes it.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define JSON_ENDPOINT "http://127.0.0.1:4910"
#define TRIM_ENDPOINT "http://127.0.0.1:4911"

/************************************ Code ************************************/

static void echoJsonAction(Web *web)
{
    Json *json;

    json = webParseJson(web);
    webAddHeaderStaticString(web, "Content-Type", "application/json");
    webWriteJson(web, json);
    webFinalize(web);
    jsonFree(json);
}

static int exchange(cchar *endpoint, cchar *request, char *buf, size_t size)
{
    cchar *segments[1];

    segments[0] = request;
    return rawRequest(endpoint, segments, 1, 0, 1, buf, size);
}

static int postJson(cchar *body, char *buf, size_t size)
{
    char *req;
    int  status;

    req = sfmt("POST /echo HTTP/1.1\r\nHost: x\r\nContent-Type: application/json\r\nContent-Length: %d\r\n"
               "Connection: close\r\n\r\n%s", (int) slen(body), body);
    status = exchange(JSON_ENDPOINT, req, buf, size);
    rFree(req);
    return status;
}

static void testUnserializableJson(void)
{
    WebHost *host;
    RBuf    *body;
    cchar   *cp;
    char    buf[8192];
    int     i, status;

    host = startTestHost("{ web: { documents: './site', listen: ['" JSON_ENDPOINT "'], "
                         "routes: [ { match: '/echo', handler: 'action' }, {} ] } }");
    if (!host) {
        return;
    }
    webAddAction(host, "/echo", echoJsonAction, NULL);

    status = postJson("{\"a\":{\"b\":1}}", buf, sizeof(buf));
    teqi(status, 200);
    tcontains(buf, "{\"a\":{\"b\":1}}");

    //  Deeper than the serializer accepts
    body = rAllocBuf(0);
    for (i = 0; i < 40; i++) {
        rPutStringToBuf(body, "{\"a\":");
    }
    rPutCharToBuf(body, '1');
    for (i = 0; i < 40; i++) {
        rPutCharToBuf(body, '}');
    }
    rAddNullToBuf(body);
    status = postJson(rGetBufStart(body), buf, sizeof(buf));
    rFreeBuf(body);
    ttrue(status >= 400, "A document the serializer refuses must not be answered %d", status);
    cp = scontains(buf, "Content-Type:");
    tfalse(cp && scontains(cp + 1, "Content-Type:"));
    stopTestHost(host);
}

static void testTrimWithTrailingSlash(void)
{
    WebHost *host;
    char    buf[8192];
    int     status;

    host = startTestHost("{ web: { documents: './site', listen: ['" TRIM_ENDPOINT "'], "
                         "auth: { roles: { public: [], admin: [] } }, routes: [ "
                         "{ match: '/admin/', role: 'admin', handler: 'file' }, "
                         "{ match: '/pubf/', trim: '/pubf/', handler: 'file' }, {} ] } }");
    if (!host) {
        return;
    }
    status = exchange(TRIM_ENDPOINT, "GET /pubf/dir/index.html HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n",
                      buf, sizeof(buf));
    teqi(status, 200);
    status = exchange(TRIM_ENDPOINT, "GET /pubf/admin/secret.html HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n",
                      buf, sizeof(buf));
    teqi(status, 401);
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    testUnserializableJson();
    testTrimWithTrailingSlash();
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
