/*
    upload-parts.tst.c - Multipart form fields share web.limits.body, a part ends only at CRLF and the
    delimiter, part headers cannot run into the next part and Content-Disposition values honour
    quoting

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef UPLOAD_PARTS_PORT
    #define UPLOAD_PARTS_PORT "4917"
#endif
#define ENDPOINT "http://127.0.0.1:" UPLOAD_PARTS_PORT

static char response[64 * 1024];

/************************************ Code ************************************/

/*
    POST a multipart body (boundary B0) with Content-Length to /test/show
 */
static int post(cchar *body)
{
    cchar *segments[1];
    char  *req;
    int   status;

    req = sfmt("POST /test/show HTTP/1.1\r\nHost: x\r\nConnection: close\r\n"
               "Content-Type: multipart/form-data; boundary=B0\r\nContent-Length: %zd\r\n\r\n%s", slen(body), body);
    segments[0] = req;
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, response, sizeof(response));
    rFree(req);
    return status;
}

/*
    Body of count form-field parts with distinct names, each size bytes
 */
static char *fields(int count, int size, bool chunked)
{
    RBuf *buf;
    char *data, *part;
    int  i;

    data = rAlloc((size_t) size + 1);
    memset(data, 'A', (size_t) size);
    data[size] = '\0';
    buf = rAllocBuf(0);
    for (i = 0; i < count; i++) {
        part = sfmt("--B0\r\nContent-Disposition: form-data; name=\"f%d\"\r\n\r\n%s\r\n", i, data);
        if (chunked) {
            rPutToBuf(buf, "%zx\r\n%s\r\n", slen(part), part);
        } else {
            rPutStringToBuf(buf, part);
        }
        rFree(part);
    }
    if (chunked) {
        rPutToBuf(buf, "%zx\r\n--B0--\r\n\r\n0\r\n\r\n", slen("--B0--\r\n"));
    } else {
        rPutStringToBuf(buf, "--B0--\r\n");
    }
    rFree(data);
    return rBufToStringAndFree(buf);
}

static int postChunked(cchar *body)
{
    cchar *segments[2];

    segments[0] = "POST /test/show HTTP/1.1\r\nHost: x\r\nConnection: close\r\nTransfer-Encoding: chunked\r\n"
                  "Content-Type: multipart/form-data; boundary=B0\r\n\r\n";
    segments[1] = body;
    return rawRequest(ENDPOINT, segments, 2, 0, 1, response, sizeof(response));
}

static void testFieldBytesLimited(void)
{
    char *body;

    body = fields(1, 4000, 0);
    teqi(post(body), 200, "Form fields within web.limits.body are accepted");
    rFree(body);

    body = fields(3, 4000, 0);
    teqi(post(body), 413, "Form fields over web.limits.body must be refused");
    rFree(body);

    body = fields(3, 4000, 1);
    teqi(postChunked(body), 413, "Chunked form fields over web.limits.body must be refused");
    rFree(body);
}

static void testDelimiterNeedsCrlf(void)
{
    int status;

    status = post("--B0\r\nContent-Disposition: form-data; name=\"f\"; filename=\"a.txt\"\r\n\r\n"
                  "abcd--B0\r\nContent-Disposition: form-data; name=\"g\"; filename=\"evil.cgi\"\r\n\r\nX\r\n--B0--\r\n");
    teqi(status, 200, "Boundary text inside part data is data");
    ttrue(scontains(response, "\"clientFilename\":\"a.txt\""), "The first file is kept");
    ttrue(!scontains(response, "evil.cgi"), "No part may start without CRLF before the delimiter");
    ttrue(scontains(response, "\"size\":76"), "The part data is kept whole");

    status = post("--B0\r\nContent-Disposition: form-data; name=\"v\"\r\n\r\nabcd--B0--\r\n");
    teqi(status, 400, "A field not ended by CRLF and the delimiter is refused, not truncated");
}

static void testHeaderBlockBounded(void)
{
    int status;

    status = post("--B0\r\nContent-Disposition: form-data; name=\"a\"\r\n"
                  "--B0\r\nContent-Disposition: form-data; name=\"b\"; filename=\"c.cgi\"\r\n\r\nDATA\r\n--B0--\r\n");
    teqi(status, 400, "A part header block must not run into the next part");
}

static void testQuotedParameters(void)
{
    int status;

    status = post("--B0\r\nContent-Disposition: form-data; name=\"f\"; filename=\"evil.cgi;.txt\"\r\n\r\nX\r\n--B0--\r\n");
    teqi(status, 200, "Quoted filename with a semicolon is accepted");
    ttrue(scontains(response, "\"clientFilename\":\"evil.cgi;.txt\""), "Quoted filename is taken whole");

    status = post("--B0\r\nContent-Disposition: form-data; name=\"a;filename=x\"\r\n\r\nX\r\n--B0--\r\n");
    ttrue(!scontains(response, "\"uploads\""), "A filename inside a quoted name does not make a file part");

    status = post("--B0\r\nContent-Disposition: form-data; name=\"f; filename=\"x.txt\"\r\n\r\nX\r\n--B0--\r\n");
    teqi(status, 400, "Unterminated or malformed quoted parameter is refused");
}

static void testEmptyField(void)
{
    teqi(post("--B0\r\nContent-Disposition: form-data; name=\"v\"\r\n\r\n\r\n--B0--\r\n"), 200,
         "An empty field is accepted");
    ttrue(scontains(response, "\"v\":\"\""), "The empty value is kept");
}

static void fiberMain(void *data)
{
    WebHost *host;

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "limits: { body: '8K', upload: '1MB' }, "
                         "routes: [ { match: '/test/', handler: 'action', upload: true }, {} ] } }");
    if (host) {
        testFieldBytesLimited();
        testDelimiterNeedsCrlf();
        testHeaderBlockBounded();
        testQuotedParameters();
        testEmptyField();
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
