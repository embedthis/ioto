/*
    bodyless-status-body.tst.c - 1xx, 204 and 304 responses never carry a body on the wire

    A 1xx, 204 or 304 response ends at the blank line after its header fields (RFC 9110 6.4.1). The server
    sends neither Content-Length nor chunked framing for them, so a byte a handler writes after choosing such
    a status is read by the client as the start of the next response on the connection. The server must
    discard such bytes, as it does for HEAD.

    Runs an in-process host on port 4976.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4976"

/************************************ Code ************************************/

static void notModifiedAction(Web *web)
{
    webWriteResponseString(web, 304, "Not Modified");
}

//  A handler that picks 204 and then writes, as a JSON API that always serializes its result would
static void noContentAction(Web *web)
{
    webSetStatus(web, 204);
    webWrite(web, "HTTP/1.1 200 OK\r\nContent-Length: 6\r\n\r\nforged", 0);
    webFinalize(web);
}

static void okAction(Web *web)
{
    webWriteResponseString(web, 200, "second");
}

//  Send two pipelined requests and read until the server goes quiet, as the first response has no framing
static ssize pipeline(cchar *first, char *buf, size_t size)
{
    RSocket *sp;
    char    *req;
    ssize   total;

    if ((sp = rawConnect(ENDPOINT)) == 0) {
        return -1;
    }
    req = sfmt("GET %s HTTP/1.1\r\nHost: x\r\n\r\nGET /bl/ok HTTP/1.1\r\nHost: x\r\n\r\n", first);
    if (rWriteSocket(sp, req, slen(req), rGetTicks() + 5 * TPS) < 0) {
        rFree(req);
        rFreeSocket(sp);
        return -1;
    }
    rFree(req);
    total = rawRead(sp, buf, size, 99);
    rFreeSocket(sp);
    return total;
}

//  The bytes after the first response's header block must be the second response's status line
static cchar *afterFirst(cchar *buf)
{
    cchar *end;

    if ((end = scontains(buf, "\r\n\r\n")) == 0) {
        return "";
    }
    return end + 4;
}

static void testBodylessStatus(void)
{
    WebHost *host;
    char    buf[8192];

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "routes: [ { match: '/bl/', handler: 'action' }, {} ] } }");
    if (!host) {
        return;
    }
    webAddAction(host, "/bl/nm", notModifiedAction, NULL);
    webAddAction(host, "/bl/nc", noContentAction, NULL);
    webAddAction(host, "/bl/ok", okAction, NULL);

    tgti(pipeline("/bl/nm", buf, sizeof(buf)), 0, "304 pipeline answered");
    ttrue(sstarts(buf, "HTTP/1.1 304"), "First response is 304");
    ttrue(sstarts(afterFirst(buf), "HTTP/1.1 200"), "304 carries no body: next bytes are the second status line");

    tgti(pipeline("/bl/nc", buf, sizeof(buf)), 0, "204 pipeline answered");
    ttrue(sstarts(buf, "HTTP/1.1 204"), "First response is 204");
    ttrue(sstarts(afterFirst(buf), "HTTP/1.1 200"), "204 carries no body");
    tfalse(scontains(buf, "forged") != 0, "Handler bytes written after 204 never reach the wire");
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testBodylessStatus();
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
