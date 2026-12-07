/*
    body-parse-integrity.tst.c - A request body has one reading: a body the server cannot parse is not validated as
    an empty object, a repeated JSON member name is refused, a form-field value holding NUL is refused and form
    and query values stay strings

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef BODY_PARSE_PORT
    #define BODY_PARSE_PORT "4936"
#endif
#define ENDPOINT "http://127.0.0.1:" BODY_PARSE_PORT
#define SCHEMA   "tmp/body-parse-integrity.json5"
#define SIG      "/test/sig/api/item"
#define JSON     "application/json"
#define FORM     "application/x-www-form-urlencoded"

static char response[8192];

/************************************ Code ************************************/

static bool writeSchema(void)
{
    cchar *text;

    text = "{ api: { item: { request: { type: 'object', fields: {"
           " name: { type: 'string' }, count: { type: 'number' } } } } } }\n";
    return rWriteFile(SCHEMA, text, slen(text), 0644) >= 0;
}

/*
    Send a POST with a body of the given length. A NULL type sends no Content-Type.
 */
static int postBlock(cchar *path, cchar *type, cchar *body, size_t length)
{
    RSocket *sp;
    char    *head;
    ssize   total;
    int     status;

    status = -1;
    head = sfmt("POST %s HTTP/1.1\r\nHost: x\r\nConnection: close\r\n%s%s%sContent-Length: %zd\r\n\r\n", path,
                type ? "Content-Type: " : "", type ? type : "", type ? "\r\n" : "", length);
    if ((sp = rawConnect(ENDPOINT)) != 0) {
        rWriteSocket(sp, head, slen(head), rGetTicks() + 5 * TPS);
        rWriteSocket(sp, body, length, rGetTicks() + 5 * TPS);
        total = rawRead(sp, response, sizeof(response), 1);
        status = total > 12 ? (int) stoi(&response[9]) : 0;
        rFreeSocket(sp);
    }
    rFree(head);
    return status;
}

static int post(cchar *path, cchar *type, cchar *body)
{
    return postBlock(path, type, body, slen(body));
}

static cchar *responseBody(void)
{
    cchar *cp;

    return (cp = scontains(response, "\r\n\r\n")) ? cp + 4 : "";
}

/*
    A strict object signature admits a body only if it examined it
 */
static void testUnparsedMedia(void)
{
    cchar *types[] = { "text/plain", "application/octet-stream", "application/jsonx", NULL };
    cchar *body;
    int   i;

    body = "{\"name\":\"a\",\"bogus\":1}";
    teqi(post(SIG, JSON, body), 400, "An undeclared field in a JSON body is refused");
    teqi(post(SIG, JSON, "{\"name\":\"a\"}"), 200, "A valid JSON body is accepted");
    teqi(postBlock(SIG, NULL, "", 0), 200, "An empty body is an empty object");
    for (i = 0; types[i]; i++) {
        teqi(post(SIG, types[i], body), 415, "A body in a media type the server cannot validate is refused");
    }
    teqi(post(SIG, NULL, body), 415, "A body without a Content-Type is refused under an object signature");
}

static void testDuplicateNames(void)
{
    teqi(post("/test/dup", JSON, "{\"name\":\"alpha\"}"), 200, "A JSON body without repeats is accepted");
    tcontains(responseBody(), "alpha");
    teqi(post("/test/dup", JSON, "{\"name\":\"alpha\",\"name\":\"bravo\"}"), 400, "A repeated member name is refused");
    teqi(post("/test/dup", JSON, "{\"o\":{\"k\":1,\"k\":2},\"name\":\"a\"}"), 400, "A repeated nested name is refused");
    teqi(post("/test/dup", JSON, "{\"l\":[{\"k\":1,\"k\":2}],\"name\":\"a\"}"), 400, "A repeated name in an array is refused");
    teqi(post("/test/dup", JSON, "{\"a\":{\"k\":1},\"b\":{\"k\":2},\"name\":\"xray\"}"), 200,
         "The same name in sibling objects is not a repeat");
    tcontains(responseBody(), "xray");
    teqi(post("/test/dup", FORM, "name=alpha&name=bravo"), 200, "A repeated form name keeps the last");
    tcontains(responseBody(), "bravo");
}

static void testFieldNul(void)
{
    cchar *type;
    char  body[256];
    int   len;

    type = "multipart/form-data; boundary=XX";
    len = snprintf(body, sizeof(body), "--XX\r\nContent-Disposition: form-data; name=\"name\"\r\n\r\nadmin\r\n--XX--\r\n");
    teqi(postBlock("/test/dup", type, body, (size_t) len), 200, "A multipart field is accepted");
    tcontains(responseBody(), "admin");

    len = snprintf(body, sizeof(body),
                   "--XX\r\nContent-Disposition: form-data; name=\"name\"\r\n\r\nadmin%cxyz\r\n--XX--\r\n", 0);
    teqi(postBlock("/test/dup", type, body, (size_t) len), 400, "A form-field value containing NUL is refused");
}

static void testValueTypes(void)
{
    teqi(post("/test/types?a=undefined&b=null&c=true&d=12", FORM, "a=undefined&b=null&c=true&d=12"), 200);
    tcontains(responseBody(), "11111111");

    teqi(post(SIG, FORM, "name=undefined"), 200, "The text undefined satisfies a string field");
    tcontains(responseBody(), "\"name\":\"undefined\"");
    teqi(post(SIG, FORM, "count=12"), 200, "A numeric string satisfies a number field");
    teqi(post(SIG, FORM, "count=abc"), 400, "Text is not a number");
}

/*
    Echo a variable, and the string type of the first four body and query variables
 */
static void dupAction(Web *web)
{
    webWriteFmt(web, "%s", webGetVar(web, "name", "-"));
    webFinalize(web);
}

static void typesAction(Web *web)
{
    cchar *names[] = { "a", "b", "c", "d", NULL };
    char  flags[16];
    int   i;

    for (i = 0; names[i]; i++) {
        flags[i] = jsonGetType(web->vars, 0, names[i]) == JSON_STRING ? '1' : '0';
        flags[i + 4] = jsonGetType(web->qvars, 0, names[i]) == JSON_STRING ? '1' : '0';
    }
    flags[8] = '\0';
    webWriteFmt(web, "%s", flags);
    webFinalize(web);
}

static void fiberMain(void *data)
{
    WebHost *host;

    if (setup(NULL, NULL) && writeSchema()) {
        host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                             "signatures: { enable: true, path: '" SCHEMA "', strict: true }, "
                             "upload: { dir: './tmp' }, "
                             "routes: [ { match: '/test/sig/', handler: 'action', validate: true }, "
                             "{ match: '/test/', handler: 'action', upload: true }, {} ] } }");
        if (host) {
            webAddAction(host, "/test/dup", dupAction, 0);
            webAddAction(host, "/test/types", typesAction, 0);
            testUnparsedMedia();
            testDuplicateNames();
            testFieldNul();
            testValueTypes();
            stopTestHost(host);
        }
        unlink(SCHEMA);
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
