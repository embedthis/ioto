/*
    redirect-encoding.tst.c - A redirect Location encodes each part from its own representation

    The path is decoded and the query is not, so the query keeps its escapes and a "?" decoded from the
    path is re-encoded.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

static char *HTTP;

/************************************ Code ************************************/

static void checkLocation(cchar *path, cchar *expect)
{
    Url   *up;
    cchar *location;
    char  url[256];
    int   status;

    up = urlAlloc(0);
    status = urlFetch(up, "GET", SFMT(url, "%s%s", HTTP, path), NULL, 0, NULL);
    teqi(status, 301);
    location = urlGetHeader(up, "Location");
    tnotnull(location);
    if (location) {
        ttrue(sends(location, expect), "Location '%s' must end with '%s'", location, expect);
    }
    urlFree(up);
}

static void testDirectoryRedirect(void)
{
    //  The query keeps its escapes
    checkLocation("/dir?a=%41&b=x%20y", "/dir/?a=%41&b=x%20y");

#if !ME_WIN_LIKE
    //  A "?" decoded from the path is re-encoded, not emitted as a query delimiter
    mkdir("site/q?dir", 0755);
    checkLocation("/q%3Fdir", "/q%3Fdir/");
    rmdir("site/q?dir");
#endif
}

static void fiberMain(void *data)
{
    if (setup(&HTTP, NULL)) {
        testDirectoryRedirect();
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
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
