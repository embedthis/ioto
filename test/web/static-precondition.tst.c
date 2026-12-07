/*
    static-precondition.tst.c - Conditional request and content-coding negotiation

    If-Match, If-None-Match, If-Unmodified-Since, If-Modified-Since and If-Range are each evaluated
    against their own header in the order of RFC 9110 13.2.2. A conditional PUT is evaluated again
    after its body is read. Accept-Encoding q=0 refuses a coding and codings are whole tokens. A
    same-size rewrite within one second still changes the ETag.
    Uses /upload/, /compressed/ and /range-test.txt on the shared test server.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "test.h"
#include <sys/stat.h>
#include <fcntl.h>

/*********************************** Locals ***********************************/

static char *HTTP;
static char *HTTPS;

#define OLD_DATE   "Mon, 01 Jan 1990 00:00:00 GMT"
#define OLDER_DATE "Mon, 01 Jan 1980 00:00:00 GMT"
#define FUTURE     "Thu, 01 Jan 2099 00:00:00 GMT"

/************************************ Code ************************************/

static int fetch(Url *up, cchar *method, cchar *path, cchar *body, cchar *headers)
{
    char url[160];

    urlClose(up);
    return urlFetch(up, method, SFMT(url, "%s%s", HTTP, path), body, body ? slen(body) : 0, headers);
}

/*
    Send once and check the status. teqi evaluates its first argument more than once.
 */
static void check(Url *up, cchar *method, cchar *path, cchar *body, cchar *headers, int expect)
{
    int status;

    status = fetch(up, method, path, body, headers);
    teqi(status, expect);
}

static char *makeDocument(Url *up, cchar *tag)
{
    char *path;
    int  status;

    path = sfmt("/upload/static-pre-%s-%d.txt", tag, getpid());
    status = fetch(up, "PUT", path, "original", NULL);
    ttrue(status == 201 || status == 204);
    return path;
}

static char *currentEtag(Url *up, cchar *path)
{
    cchar *etag;

    fetch(up, "GET", path, NULL, NULL);
    etag = urlGetHeader(up, "ETag");
    return etag ? sclone(etag) : sclone("");
}

#if ME_WEB_MUTATIONS
/*
    If-Match and If-None-Match are separate preconditions. A wildcard in one must not satisfy the other.
 */
static void testIfMatchIsolatedFromIfNoneMatch(void)
{
    Url  *up;
    char *path;

    up = urlAlloc(0);
    path = makeDocument(up, "im-inm");

    check(up, "PUT", path, "changed", "If-Match: \"wrong\"\r\nIf-None-Match: *\r\n", 412);
    check(up, "GET", path, NULL, NULL, 200);
    tmatch(urlGetResponse(up), "original");
    check(up, "DELETE", path, NULL, "If-Match: \"wrong\"\r\nIf-None-Match: *\r\n", 412);
    check(up, "GET", path, NULL, "If-Match: *\r\nIf-None-Match: \"nomatch\"\r\n", 200);

    fetch(up, "DELETE", path, NULL, NULL);
    rFree(path);
    urlFree(up);
}

/*
    If-Unmodified-Since must be evaluated even when If-Modified-Since is also present.
 */
static void testIfUnmodifiedSinceNotShadowed(void)
{
    Url  *up;
    char *path;

    up = urlAlloc(0);
    path = makeDocument(up, "ius");
    check(up, "PUT", path, "changed", "If-Unmodified-Since: " OLD_DATE "\r\nIf-Modified-Since: " OLDER_DATE "\r\n", 412);
    check(up, "GET", path, NULL, NULL, 200);
    tmatch(urlGetResponse(up), "original");
    check(up, "DELETE", path, NULL, "If-Unmodified-Since: " OLD_DATE "\r\nIf-Modified-Since: " OLDER_DATE "\r\n", 412);
    fetch(up, "DELETE", path, NULL, NULL);
    rFree(path);
    urlFree(up);
}

/*
    If-None-Match: * on PUT means create-only; If-Match on an absent document fails; If-Match on GET is evaluated.
 */
static void testUnevaluatedPreconditions(void)
{
    Url  *up;
    char *path, absent[80];

    up = urlAlloc(0);
    path = makeDocument(up, "inm-star");
    check(up, "PUT", path, "changed", "If-None-Match: *\r\n", 412);
    check(up, "GET", path, NULL, NULL, 200);
    tmatch(urlGetResponse(up), "original");
    check(up, "GET", path, NULL, "If-Match: \"wrong\"\r\n", 412);

    SFMT(absent, "/upload/static-pre-absent-%d.txt", getpid());
    check(up, "PUT", absent, "created", "If-Match: *\r\n", 412);
    check(up, "GET", absent, NULL, NULL, 404);

    fetch(up, "DELETE", absent, NULL, NULL);
    fetch(up, "DELETE", path, NULL, NULL);
    rFree(path);
    urlFree(up);
}

/*
    A conditional PUT whose precondition held when its headers arrived must not replace a document
    that another request changed while the body was being read.
 */
static void testStalePutRejected(void)
{
    RSocket *sock;
    Url     *up;
    cchar   *scheme, *host, *upath, *query, *hash;
    char    *path, *etag, *buf, request[512], response[2048];
    ssize   nbytes;
    int     port;

    up = urlAlloc(0);
    path = makeDocument(up, "race");
    etag = currentEtag(up, path);

    buf = webParseUrl(HTTP, &scheme, &host, &port, &upath, &query, &hash);
    sock = rAllocSocket();
    if (!buf || rConnectSocket(sock, host, port, rGetTicks() + 5000) < 0) {
        tfail("Cannot connect for the stale PUT test");
    } else {
        SFMT(request, "PUT %s HTTP/1.1\r\nHost: localhost\r\nIf-Match: %s\r\nContent-Length: 12\r\n"
             "Connection: close\r\n\r\nSTAL", path, etag);
        rWriteSocket(sock, request, slen(request), rGetTicks() + 2000);
        rSleep(300);

        //  A concurrent writer changes the document while the conditional PUT is mid-body
        check(up, "PUT", path, "concurrent", NULL, 204);

        rWriteSocket(sock, "E-UPDATE", 8, rGetTicks() + 2000);
        nbytes = rReadSocket(sock, response, sizeof(response) - 1, rGetTicks() + 3000);
        response[max(nbytes, 0)] = '\0';
        ttrue(sstarts(response, "HTTP/1.1 412"), "Stale If-Match PUT must fail with 412");
        check(up, "GET", path, NULL, NULL, 200);
        tmatch(urlGetResponse(up), "concurrent");
    }
    rCloseSocket(sock);
    rFreeSocket(sock);
    rFree(buf);
    fetch(up, "DELETE", path, NULL, NULL);
    rFree(etag);
    rFree(path);
    urlFree(up);
}
#endif

/*
    An If-Range date must not replace If-Modified-Since.
 */
static void testIfRangeDateDoesNotReplaceIfModifiedSince(void)
{
    Url *up;

    up = urlAlloc(0);
    check(up, "GET", "/range-test.txt", NULL, "If-Modified-Since: " OLD_DATE "\r\n", 200);
    check(up, "GET", "/range-test.txt", NULL, "If-Modified-Since: " OLD_DATE "\r\nIf-Range: " FUTURE "\r\n", 200);
    urlFree(up);
}

/*
    q=0 refuses a coding, and a coding is named by a whole token.
 */
static void testAcceptEncodingRefusal(void)
{
    Url   *up;
    cchar *encoding;

    up = urlAlloc(0);
    check(up, "GET", "/compressed/app.js", NULL, "Accept-Encoding: br;q=0, gzip\r\n", 200);
    encoding = urlGetHeader(up, "Content-Encoding");
    tmatch(encoding ? encoding : "", "gzip");

    check(up, "GET", "/compressed/app.js", NULL, "Accept-Encoding: gzip;q=0\r\n", 200);
    tnull(urlGetHeader(up, "Content-Encoding"));

    check(up, "GET", "/compressed/app.js", NULL, "Accept-Encoding: xbrx\r\n", 200);
    tnull(urlGetHeader(up, "Content-Encoding"));
    urlFree(up);
}

#if ME_UNIX_LIKE && ME_WEB_MUTATIONS
/*
    A same-size, same-second rewrite must change the strong validator.
 */
static void testEtagChangesWithinSecond(void)
{
    struct timespec times[2];
    Url             *up;
    char            *path, *before, *after, file[160], etagHeader[80];
    time_t          now;
    int             fd;

    up = urlAlloc(0);
    path = makeDocument(up, "nsec");
    SFMT(file, "site%s", path);
    now = time(0);
    times[0].tv_sec = times[1].tv_sec = now;
    times[0].tv_nsec = times[1].tv_nsec = 1000;
    utimensat(AT_FDCWD, file, times, 0);
    before = currentEtag(up, path);

    if ((fd = open(file, O_WRONLY)) >= 0) {
        ttrue(write(fd, "rewrite!", 8) == 8);
        close(fd);
    }
    times[0].tv_nsec = times[1].tv_nsec = 5000;
    utimensat(AT_FDCWD, file, times, 0);
    after = currentEtag(up, path);
    ttrue(!smatch(before, after), "ETag must change when the content changes within one second");

    check(up, "GET", path, NULL, SFMT(etagHeader, "If-None-Match: %s\r\n", before), 200);
    tmatch(urlGetResponse(up), "rewrite!");

    fetch(up, "DELETE", path, NULL, NULL);
    rFree(before);
    rFree(after);
    rFree(path);
    urlFree(up);
}
#endif

static void fiberMain(void *data)
{
    if (setup(&HTTP, &HTTPS)) {
#if ME_WEB_MUTATIONS
        testIfMatchIsolatedFromIfNoneMatch();
        testIfUnmodifiedSinceNotShadowed();
        testUnevaluatedPreconditions();
        testStalePutRejected();
#endif
        testIfRangeDateDoesNotReplaceIfModifiedSince();
        testAcceptEncodingRefusal();
#if ME_UNIX_LIKE && ME_WEB_MUTATIONS
        testEtagChangesWithinSecond();
#endif
    }
    rFree(HTTP);
    rFree(HTTPS);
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
    This is proprietary software and requires a commercial license from the author.
 */
