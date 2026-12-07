/*
    request-newline-trace.tst.c - A decoded request name must not split a trace record

    With strict signatures an undeclared query or body name is reflected into the 400 message, and the message is
    traced. The name is decoded, so %0a would put a raw newline in the record and let the text after it read as a
    separate, forged log record.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef TRACE_NL_PORT
    #define TRACE_NL_PORT "4937"
#endif
#define ENDPOINT "http://127.0.0.1:" TRACE_NL_PORT
#define SCHEMA   "tmp/request-newline-trace.json5"

static int records;
static int splitRecords;

/************************************ Code ************************************/

static void capture(cchar *type, cchar *source, cchar *msg)
{
    if (!scontains(msg, "forged")) {
        return;
    }
    records++;
    if (schr(msg, '\n')) {
        splitRecords++;
        tinfo("split record: %s", msg);
    }
}

static void testNewlineName(void)
{
    WebHost     *host;
    RLogHandler prior;
    Url         *up;
    cchar       *schema;
    int         status;

    schema = "{ form: { item: { request: { type: 'object', fields: { label: { type: 'string' } },"
             " query: { type: 'object', fields: { label: { type: 'string' } } } } } } }\n";
    ttrue(rWriteFile(SCHEMA, schema, slen(schema), 0644) >= 0, "Write the schema");

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "signatures: { enable: true, path: '" SCHEMA "', strict: true }, "
                         "routes: [ { match: '/test/sig/', handler: 'action', validate: true }, {} ] } }");
    if (!host) {
        return;
    }
    rSetLogFilter("error,info,trace", "all", 1);
    prior = rSetLogHandler(capture);

    up = urlAlloc(0);
    status = urlFetch(up, "GET", ENDPOINT "/test/sig/form/item?x%0aNov%2011%2000:00:00%20auth:%20info:%20forged=1",
                      NULL, 0, NULL);
    teqi(status, 400, "An undeclared query name is refused");
    status = urlFetch(up, "POST", ENDPOINT "/test/sig/form/item", "{\"x\\nauth: info: forged\":1}", (size_t) -1,
                      "Content-Type: application/json\r\n");
    teqi(status, 400, "An undeclared body name is refused");
    urlFree(up);

    rSetLogHandler(prior);
    tinfo("records %d, split %d", records, splitRecords);
    ttrue(records >= 2, "The refusals are traced");
    teqi(splitRecords, 0, "A newline in a decoded name must not split a trace record");

    stopTestHost(host);
    unlink(SCHEMA);
}

static void fiberMain(void *data)
{
    if (setup(NULL, NULL)) {
        testNewlineName();
    }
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
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
