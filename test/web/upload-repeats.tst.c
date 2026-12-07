/*
    upload-repeats.tst.c - A multipart body has one reading: a repeated boundary, name, Content-Disposition or
    part Content-Type is refused, a delimiter line is never a part header,
    and a refusal raised while the body is received closes the connection and leaves nothing staged

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"
#include    <sys/stat.h>

/*********************************** Locals ***********************************/

#ifndef UPLOAD_REPEATS_PORT
    #define UPLOAD_REPEATS_PORT "4938"
#endif
#define ENDPOINT   "http://127.0.0.1:" UPLOAD_REPEATS_PORT
#define UPLOAD_DIR "./tmp/upload-repeats"

static char response[64 * 1024];

/************************************ Code ************************************/

static int post(cchar *contentType, cchar *body)
{
    cchar *segments[1];
    char  *req;
    int   status;

    req = sfmt("POST /test/show HTTP/1.1\r\nHost: x\r\nConnection: close\r\n"
               "Content-Type: %s\r\nContent-Length: %zd\r\n\r\n%s", contentType, slen(body), body);
    segments[0] = req;
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, response, sizeof(response));
    rFree(req);
    return status;
}

static int postB0(cchar *body)
{
    return post("multipart/form-data; boundary=B0", body);
}

/*
    Remove staging files left by an earlier run that was stopped mid-request. The directory belongs to this test.
 */
static void clearStaged(void)
{
    RList *files;
    char  *path;
    int   next;

    files = rGetFiles(UPLOAD_DIR, "tmp-*", R_WALK_FILES | R_WALK_MISSING);
    for (ITERATE_ITEMS(files, path, next)) {
        unlink(path);
    }
    rFreeList(files);
}

static int countStaged(void)
{
    RList *files;
    int   count;

    files = rGetFiles(UPLOAD_DIR, "tmp-*", R_WALK_FILES | R_WALK_MISSING);
    count = rGetListLength(files);
    rFreeList(files);
    return count;
}

static void testRepeatedBoundary(void)
{
    cchar *ct;

    ct = "multipart/form-data; boundary=B0; boundary=B1";
    teqi(post(ct, "--B0\r\nContent-Disposition: form-data; name=\"v\"\r\n\r\nfirst\r\n--B0--\r\n"), 400,
         "A repeated boundary is refused when the first frames the body");
    teqi(post(ct, "--B1\r\nContent-Disposition: form-data; name=\"v\"\r\n\r\nlast\r\n--B1--\r\n"), 400,
         "A repeated boundary is refused when the last frames the body");
    teqi(post("multipart/form-data; charset=utf-8; boundary=B0",
              "--B0\r\nContent-Disposition: form-data; name=\"v\"\r\n\r\nok\r\n--B0--\r\n"), 200,
         "One boundary beside another parameter is accepted");
    ttrue(scontains(response, "\"v\":\"ok\""), "The field is delivered");
}

static void testRepeatedPartHeaders(void)
{
    teqi(postB0("--B0\r\nContent-Disposition: form-data; name=\"a\"; name=\"b\"\r\n\r\nX\r\n--B0--\r\n"), 400,
         "A repeated name parameter is refused");
    teqi(postB0("--B0\r\nContent-Disposition: form-data; name=\"f\"\r\n"
                "Content-Disposition: form-data; name=\"g\"; filename=\"z.cgi\"\r\n\r\nX\r\n--B0--\r\n"), 400,
         "A second Content-Disposition cannot turn a field into a file");
    teqi(postB0("--B0\r\nContent-Disposition: form-data; name=\"f\"; filename=\"z.txt\"\r\n"
                "Content-Type: text/plain\r\nContent-Type: application/x-sh\r\n\r\nX\r\n--B0--\r\n"), 400,
         "A repeated part Content-Type is refused");
    teqi(countStaged(), 0, "Refused parts leave nothing staged");
}

static void testDelimiterLineNotHeader(void)
{
    teqi(post("multipart/form-data; boundary=\"a:b\"",
              "--a:b\r\nContent-Disposition: form-data; name=\"v\"\r\n"
              "--a:b\r\nContent-Disposition: form-data; name=\"w\"\r\n\r\nW\r\n--a:b--\r\n"), 400,
         "A delimiter line containing a colon does not pass as a part header");
    teqi(post("multipart/form-data; boundary=\"a:b\"",
              "--a:b\r\nContent-Disposition: form-data; name=\"v\"\r\n\r\nV\r\n--a:b--\r\n"), 200,
         "A boundary with a colon still frames a well-formed body");
}

/*
    A form field past the part scanner is refused after a file part has been staged. The rest of the body is
    never sent: the refusal must close the connection, and the staged file must be gone by the time it is read.
 */
static void testRefusalReleasesStaged(void)
{
    RSocket *sp;
    RBuf    *buf;
    char    *field, *head, *body;
    ssize   total;
    int     staged;

    field = rAlloc(70001);
    memset(field, 'V', 70000);
    field[70000] = '\0';
    buf = rAllocBuf(0);
    rPutStringToBuf(buf, "--B0\r\nContent-Disposition: form-data; name=\"f\"; filename=\"a.txt\"\r\n\r\n");
    rPutStringToBuf(buf, "file data\r\n--B0\r\nContent-Disposition: form-data; name=\"v\"\r\n\r\n");
    rPutStringToBuf(buf, field);
    body = rBufToStringAndFree(buf);
    head = sfmt("POST /test/show HTTP/1.1\r\nHost: x\r\nContent-Type: multipart/form-data; boundary=B0\r\n"
                "Content-Length: %zd\r\n\r\n", slen(body) + 100000);

    sp = rawConnect(ENDPOINT);
    ttrue(sp != 0, "Connect");
    if (sp) {
        rWriteSocket(sp, head, slen(head), rGetTicks() + 5 * TPS);
        rWriteSocket(sp, body, slen(body), rGetTicks() + 5 * TPS);
        total = rawRead(sp, response, sizeof(response), 1);
        staged = countStaged();
        ttrue(total > 12, "The refusal is answered before the body is complete");
        teqi(staged, 0, "No staged file survives once the refusal is read");
        teqi((int) stoi(&response[9]), 413, "An oversized form field is refused with 413");
        ttrue(scontains(response, "Connection: close") != 0, "The refusal closes the connection");
        rFreeSocket(sp);
    }
    rFree(head);
    rFree(body);
    rFree(field);
}

/*
    Set UPLOAD_REPEATS_CASE to run a single case.
 */
static bool runCase(cchar *name)
{
    cchar *only;

    only = getenv("UPLOAD_REPEATS_CASE");
    return !only || smatch(only, name);
}

static void fiberMain(void *data)
{
    WebHost *host;

    mkdir("./tmp", 0755);
    mkdir(UPLOAD_DIR, 0700);
    chmod(UPLOAD_DIR, 0700);
    clearStaged();
    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "limits: { body: '100K', upload: '1MB' }, upload: { dir: '" UPLOAD_DIR "' }, "
                         "routes: [ { match: '/test/', handler: 'action', upload: true }, {} ] } }");
    if (host) {
        if (runCase("RepeatedBoundary")) testRepeatedBoundary();
        if (runCase("RepeatedPartHeaders")) testRepeatedPartHeaders();
        if (runCase("DelimiterLineNotHeader")) testDelimiterLineNotHeader();
        if (runCase("RefusalReleasesStaged")) testRefusalReleasesStaged();
        stopTestHost(host);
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