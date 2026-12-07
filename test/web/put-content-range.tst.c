/*
    put-content-range.tst.c - A PUT carrying Content-Range is refused, not stored as the whole document

    RFC 9110 14.5: a PUT with Content-Range is a partial replacement the server does not support. Storing the
    fragment as the whole would replace the document with the slice and report success.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "test.h"

/*********************************** Locals ***********************************/

static char *HTTP;

/************************************ Code ************************************/

static int fetch(Url *up, cchar *method, cchar *path, cchar *body, cchar *headers)
{
    char url[160];

    urlClose(up);
    return urlFetch(up, method, SFMT(url, "%s%s", HTTP, path), body, body ? slen(body) : 0, headers);
}

#if ME_WEB_MUTATIONS
static void testPutContentRange(void)
{
    Url  *up;
    char *path;
    int  status;

    up = urlAlloc(0);
    path = sfmt("/upload/put-range-%d.txt", getpid());
    status = fetch(up, "PUT", path, "0123456789ABCDEFGHIJ", NULL);
    ttrue(status == 201 || status == 204);

    //  A ranged PUT is refused and the document is untouched
    status = fetch(up, "PUT", path, "vwxyz", "Content-Range: bytes 5-9/20\r\n");
    teqi(status, 400);
    teqi(fetch(up, "GET", path, NULL, NULL), 200);
    tmatch(urlGetResponse(up), "0123456789ABCDEFGHIJ");

    //  A plain PUT still replaces the document
    status = fetch(up, "PUT", path, "whole", NULL);
    teqi(status, 204);
    teqi(fetch(up, "GET", path, NULL, NULL), 200);
    tmatch(urlGetResponse(up), "whole");

    fetch(up, "DELETE", path, NULL, NULL);
    rFree(path);
    urlFree(up);
}
#endif

static void fiberMain(void *data)
{
    if (setup(&HTTP, NULL)) {
#if ME_WEB_MUTATIONS
        testPutContentRange();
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
