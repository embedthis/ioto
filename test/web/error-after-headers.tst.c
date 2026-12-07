/*
    error-after-headers.tst.c - An error after the response headers are sent must not complete the response

    Once headers are on the wire, a failure (webError, webWriteResponse, a document webWriteJson refuses) must
    leave the response visibly incomplete. A Content-Length response does that by being short. A chunked
    response is complete only when the zero-size chunk arrives, so the server must not send it after the
    failure or the client accepts the truncated body as a whole 200.

    Runs an in-process host on port 4975.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4975"

/************************************ Code ************************************/

//  Stream part of a body, then report an error
static void errorAction(Web *web)
{
    webWrite(web, "partial", 0);
    webError(web, 500, "Backend failed");
    webWrite(web, "more", 0);
    webFinalize(web);
}

//  Stream part of a body, then try to answer with a complete response
static void responseAction(Web *web)
{
    webWrite(web, "partial", 0);
    webWriteResponse(web, 500, "Backend %s", "failed");
    webFinalize(web);
}

//  Stream an array opening, then write a document the serializer refuses
static void deepAction(Web *web)
{
    Json *json;

    json = webParseJson(web);
    webAddHeaderStaticString(web, "Content-Type", "application/json");
    webWrite(web, "[{\"ok\":1},", 0);
    webWriteJson(web, json);
    webWrite(web, "]", 0);
    webFinalize(web);
    jsonFree(json);
}

//  Control: a complete chunked response
static void goodAction(Web *web)
{
    webWrite(web, "complete", 0);
    webFinalize(web);
}

static int request(cchar *req, char *buf, size_t size)
{
    cchar *segments[1];

    segments[0] = req;
    memset(buf, 0, size);
    //  Read until the server closes: want is larger than the one response expected
    return rawRequest(ENDPOINT, segments, 1, 0, 2, buf, size - 1);
}

static void testErrorAfterHeaders(void)
{
    WebHost *host;
    RBuf    *body;
    char    *req, buf[16384];
    int     i, status;

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "routes: [ { match: '/stream', handler: 'action' }, {} ] } }");
    if (!host) {
        return;
    }
    webAddAction(host, "/stream/error", errorAction, NULL);
    webAddAction(host, "/stream/response", responseAction, NULL);
    webAddAction(host, "/stream/deep", deepAction, NULL);
    webAddAction(host, "/stream/good", goodAction, NULL);

    status = request("GET /stream/good HTTP/1.1\r\nHost: x\r\n\r\n", buf, sizeof(buf));
    teqi(status, 200);
    tcontains(buf, "Transfer-Encoding: chunked", "The control response is chunked");
    tcontains(buf, "\r\n0\r\n\r\n", "A complete chunked response ends with the terminating chunk");

    status = request("GET /stream/error HTTP/1.1\r\nHost: x\r\n\r\n", buf, sizeof(buf));
    teqi(status, 200, "Headers were committed before the error");
    tfalse(scontains(buf, "\r\n0\r\n\r\n") != 0, "webError after headers must not send the terminating chunk");

    status = request("GET /stream/response HTTP/1.1\r\nHost: x\r\n\r\n", buf, sizeof(buf));
    teqi(status, 200, "Headers were committed before the error response");
    tfalse(scontains(buf, "\r\n0\r\n\r\n") != 0, "webWriteResponse after headers must not complete the response");

    body = rAllocBuf(0);
    for (i = 0; i < 40; i++) {
        rPutStringToBuf(body, "{\"a\":");
    }
    rPutCharToBuf(body, '1');
    for (i = 0; i < 40; i++) {
        rPutCharToBuf(body, '}');
    }
    rAddNullToBuf(body);
    req = sfmt("POST /stream/deep HTTP/1.1\r\nHost: x\r\nContent-Type: application/json\r\n"
               "Content-Length: %d\r\n\r\n%s", (int) rGetBufLength(body), rGetBufStart(body));
    rFreeBuf(body);
    status = request(req, buf, sizeof(buf));
    rFree(req);
    teqi(status, 200, "Headers were committed before the failure");
    tfalse(scontains(buf, "\r\n0\r\n\r\n") != 0,
           "A serialization failure after headers must not send the terminating chunk");
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testErrorAfterHeaders();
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
