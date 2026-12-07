/*
    tls-truncation.tst.c - A close-delimited body cut short by a TLS close without close_notify must fail

    A response with neither Content-Length nor chunking ends when the server closes. Only an orderly TLS close
    (close_notify) marks the end of the body. A transport close without it may be an injected FIN, so the
    truncated body must be reported as an error rather than delivered as complete.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

#if ME_UNIX_LIKE
#include    <sys/socket.h>

/*********************************** Locals ***********************************/

#define BODY_LEN 500

static RSocket *listenSock;
static int     port;
static int     cutShort;

/************************************ Code ************************************/

static void closeDelimited(void *data, RSocket *sp)
{
    char buf[4096], body[BODY_LEN];
    cchar *headers;

    if (rReadSocket(sp, buf, sizeof(buf), rGetTicks() + 5 * TPS) > 0) {
        headers = "HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Type: text/plain\r\n\r\n";
        rWriteSocket(sp, headers, slen(headers), rGetTicks() + TPS);
        memset(body, 'b', sizeof(body));
        rWriteSocket(sp, body, sizeof(body), rGetTicks() + TPS);
        if (cutShort) {
            //  End the transport without a close_notify
            shutdown(sp->fd, SHUT_RDWR);
        }
    }
    rFreeSocket(sp);
}

static char *fetch(int *error)
{
    Url  *up;
    char uri[80], *body;

    up = urlAlloc(0);
    urlSetCerts(up, "../certs/ca.crt", NULL, NULL, NULL);
    SFMT(uri, "https://localhost:%d/", port);
    body = NULL;
    if (urlFetch(up, "GET", uri, NULL, 0, NULL) == 200) {
        body = sclone(urlGetResponse(up));
    }
    *error = up->error != 0;
    tinfo("cutShort %d: status %d error %d \"%s\" body %lld bytes", cutShort, up->status, *error,
          urlGetError(up) ? urlGetError(up) : "", body ? (long long) slen(body) : -1LL);
    urlFree(up);
    return body;
}

static void testTruncation(void)
{
    char ipbuf[64], *body;
    int  error;

    listenSock = rAllocSocket();
    rSetSocketCerts(listenSock, NULL, "../certs/test.key", "../certs/test.crt", NULL);
    rSetSocketVerify(listenSock, 0, 0);
    if (rListenSocket(listenSock, "127.0.0.1", 0, (RSocketProc) closeDelimited, NULL) < 0 ||
        rGetSocketAddr(listenSock, ipbuf, sizeof(ipbuf), &port) < 0 || port <= 0) {
        tfail("Cannot listen on 127.0.0.1");
        return;
    }
    cutShort = 0;
    body = fetch(&error);
    ttrue(body && slen(body) == BODY_LEN, "An orderly close completes the body");
    tfalse(error);
    rFree(body);

    cutShort = 1;
    body = fetch(&error);
    ttrue(body == NULL || error, "A close without close_notify must not complete the body");
    rFree(body);

    rFreeSocket(listenSock);
}

static void fiberMain(void *data)
{
    if (setup(NULL, NULL)) {
        testTruncation();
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

#else
int main(void)
{
    return 0;
}
#endif

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
