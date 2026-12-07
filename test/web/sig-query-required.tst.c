/*
    sig-query-required.tst.c - A required query field is enforced when the request has no query string

    Query validation ran only when the request carried a "?", so a request without one skipped a
    field the signature marks required, while an empty "?" was refused.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define SCHEMA   "tmp/sig-query-required.json5"
#define ENDPOINT "http://127.0.0.1:4906"

/************************************ Code ************************************/

static int post(cchar *path)
{
    Url  *up;
    char url[256];
    int  status;

    up = urlAlloc(0);
    status = urlFetch(up, "POST", SFMT(url, "%s%s", ENDPOINT, path), "{\"name\":\"a\"}", (size_t) -1,
                      "Content-Type: application/json\r\n");
    urlFree(up);
    return status;
}

static void testQueryRequired(void)
{
    WebHost *host;
    cchar   *text;
    int     status;

    text = "{ form: { obj: { request: { type: 'object', fields: { name: { type: 'string' } },"
           " query: { type: 'object', hasRequired: true, fields: { id: { type: 'number', required: true } } } } } } }\n";
    if (rWriteFile(SCHEMA, text, slen(text), 0644) < 0) {
        tfail("Cannot write the signature schema");
        return;
    }
    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "signatures: { enable: true, path: '" SCHEMA "', strict: true }, "
                         "routes: [ { match: '/test/sig/', handler: 'action', validate: true }, {} ] } }");
    if (!host) {
        return;
    }
    status = post("/test/sig/form/obj?id=1");
    teqi(status, 200);
    status = post("/test/sig/form/obj?other=1");
    teqi(status, 400);
    status = post("/test/sig/form/obj?");
    teqi(status, 400);

    //  No query string at all must not skip the required field
    status = post("/test/sig/form/obj");
    teqi(status, 400);
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    testQueryRequired();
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
