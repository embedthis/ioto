/*
    if-range-date.tst.c - If-Range with an HTTP-date is true only on an exact Last-Modified match

    RFC 9110 13.1.5. A replacement with an older modification time (archive restore, cp -p) must not match.
    Runs beside the standard test server (uses /upload/).

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "test.h"
#include <sys/stat.h>
#include <fcntl.h>

/*********************************** Locals ***********************************/

static char *HTTP;

#define V1_TIME 1600000000
#define V2_TIME 1500000000
#define LATER   "Thu, 01 Jan 2099 00:00:00 GMT"

/************************************ Code ************************************/

static int fetch(Url *up, cchar *method, cchar *path, cchar *body, cchar *headers)
{
    char url[160];

    urlClose(up);
    return urlFetch(up, method, SFMT(url, "%s%s", HTTP, path), body, body ? slen(body) : 0, headers);
}

#if ME_WEB_MUTATIONS && ME_UNIX_LIKE
static void setTime(cchar *file, time_t when)
{
    struct timespec times[2];

    times[0].tv_sec = times[1].tv_sec = when;
    times[0].tv_nsec = times[1].tv_nsec = 0;
    utimensat(AT_FDCWD, file, times, 0);
}

static void testIfRangeDateExactMatch(void)
{
    Url  *up;
    char *path, *lastModified, file[160], temp[176], headers[160];
    int  fd, status;

    up = urlAlloc(0);
    path = sfmt("/upload/if-range-date-%d.txt", getpid());
    status = fetch(up, "PUT", path, "VERSION-ONE-AAAAAAAAAAAA", NULL);
    ttrue(status == 201 || status == 204);
    SFMT(file, "site%s", path);
    setTime(file, V1_TIME);

    //  The client fetches version one and keeps its Last-Modified
    teqi(fetch(up, "GET", path, NULL, NULL), 200);
    lastModified = sclone(urlGetHeader(up, "Last-Modified"));
    ttrue(lastModified && *lastModified);

    //  Control: an unchanged document and the exact date resume with 206
    status = fetch(up, "GET", path, NULL, SFMT(headers, "Range: bytes=12-\r\nIf-Range: %s\r\n", lastModified));
    teqi(status, 206);

    //  A date that is not the document's Last-Modified is not a match, even a later one
    status = fetch(up, "GET", path, NULL, "Range: bytes=12-\r\nIf-Range: " LATER "\r\n");
    teqi(status, 200);

    //  Version two replaces it with an older modification time, as an archive restore would
    SFMT(temp, "%s.new", file);
    if ((fd = open(temp, O_WRONLY | O_CREAT | O_TRUNC, 0644)) >= 0) {
        ttrue(write(fd, "VERSION-TWO-BBBBBBBBBBBB", 24) == 24);
        close(fd);
    }
    setTime(temp, V2_TIME);
    ttrue(rename(temp, file) == 0);

    status = fetch(up, "GET", path, NULL, SFMT(headers, "Range: bytes=12-\r\nIf-Range: %s\r\n", lastModified));
    teqi(status, 200);
    tmatch(urlGetResponse(up), "VERSION-TWO-BBBBBBBBBBBB");

    fetch(up, "DELETE", path, NULL, NULL);
    rFree(lastModified);
    rFree(path);
    urlFree(up);
}
#endif

static void fiberMain(void *data)
{
    if (setup(&HTTP, NULL)) {
#if ME_WEB_MUTATIONS && ME_UNIX_LIKE
        testIfRangeDateExactMatch();
#endif
    }
    rFree(HTTP);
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
