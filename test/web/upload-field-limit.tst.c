/*
    upload-field-limit.tst.c - Multipart form-field bytes share web.limits.body

    Only file bytes count against web.limits.upload. Form-field values are held in memory like a
    url-encoded body, so their total must be bounded by web.limits.body, with or without a declared
    Content-Length.

    In-process host on port 4843 with web.limits.body of 8K.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4843"

static char response[64 * 1024];

/************************************ Code ************************************/

/*
    Body of count form-field parts with distinct names, each size bytes, optionally chunk-framed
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
    int  status;

    body = fields(1, 4000, 0);
    status = post(body);
    teqi(status, 200, "Form fields within web.limits.body are accepted");
    rFree(body);

    body = fields(3, 4000, 0);
    status = post(body);
    teqi(status, 413, "Form fields over web.limits.body must be refused");
    tcontains(response, "Connection: close", "The connection is closed after the refusal");
    rFree(body);

    body = fields(3, 4000, 1);
    status = postChunked(body);
    teqi(status, 413, "Chunked form fields over web.limits.body must be refused");
    rFree(body);
}

static void testFileBytesNotCounted(void)
{
    RBuf *buf;
    char *data;
    int  status;

    //  File bytes count against web.limits.upload only
    data = rAlloc(20001);
    memset(data, 'F', 20000);
    data[20000] = '\0';
    buf = rAllocBuf(0);
    rPutToBuf(buf, "--B0\r\nContent-Disposition: form-data; name=\"f\"; filename=\"a.txt\"\r\n\r\n%s\r\n--B0--\r\n",
              data);
    status = post(rBufToString(buf));
    teqi(status, 200, "File bytes over web.limits.body are accepted within web.limits.upload");
    rFreeBuf(buf);
    rFree(data);
}

static void fiberMain(void *arg)
{
    WebHost *host;

    if (setup(NULL, NULL)) {
        host = startTestHost("{ web: { documents: './site', uploadDir: './tmp', listen: ['" ENDPOINT "'], "
                             "limits: { body: '8K', upload: '1MB' }, "
                             "routes: [ { match: '/test/', handler: 'action', upload: true }, {} ] } }");
        if (host) {
            testFieldBytesLimited();
            testFileBytesNotCounted();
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
