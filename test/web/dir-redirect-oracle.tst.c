/*
    dir-redirect-oracle.tst.c - A slash-less directory request must not reveal a protected directory

    A directory is redirected only when the request may enter its slash route and the directory
    resolves inside the document root with its stored spelling. A decoded backslash is refused, as
    Win32 treats it as a separator that normalization and routing do not see.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

static char *HTTP;

/************************************ Code ************************************/

static void check(cchar *path, int expect)
{
    Url  *up;
    char url[256];
    int  status;

    up = urlAlloc(0);
    status = urlFetch(up, "GET", SFMT(url, "%s%s", HTTP, path), NULL, 0, NULL);
    teqi(status, expect, "%s", path);
    urlFree(up);
}

static void testDirectoryRedirect(void)
{
    //  A public directory is still redirected to its slash form
    check("/dir", 301);

    //  A protected directory answers as a missing one does
    check("/digest", 404);
    check("/nosuchdir", 404);

    //  A spelling that is not the stored one is not redirected
    check("/DIR", 404);

    //  A decoded backslash is refused
    check("/dir%5cindex.html", 400);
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
