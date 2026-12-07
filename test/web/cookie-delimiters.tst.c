/*
    cookie-delimiters.tst.c - A Cookie header of nothing but delimiters

    A header of only ';' and '=' makes stok return NULL; the parsers must not pass that to the next stok.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

static char *HTTP;

/************************************ Code ************************************/

/*
    Send a request to a session-authorized route carrying the given Cookie header, and require a
    well-formed answer rather than a dropped connection.
 */
static void checkCookie(cchar *cookie, cchar *why)
{
    cchar *segments[1];
    char  *req, buf[8192];
    int   status;

    req = sfmt("GET /test/admin/show HTTP/1.1\r\nHost: x\r\nCookie: %s\r\nConnection: close\r\n\r\n", cookie);
    segments[0] = req;
    status = rawRequest(HTTP, segments, 1, 0, 1, buf, sizeof(buf));
    rFree(req);

    teqi(status, 401, "%s must be answered, not dropped", why);
    ttrue(sstarts(buf, "HTTP/1.1 "), "%s must produce a well-formed response, got '%.16s'", why, buf);
}

static void testDelimiterOnlyCookies(void)
{
    //  Shapes where stok returns NULL
    checkCookie(";", "A single semicolon");
    checkCookie(";;;;", "A run of semicolons");
    checkCookie(";;", "A pair of semicolons");

    //  Controls that produce a token
    checkCookie("; ; ;", "Semicolons separated by spaces");
    checkCookie("-web-session-=abc", "A well-formed but unknown session cookie");
    checkCookie("a=1; b=2", "Two well-formed cookies");
}

static void fiberMain(void *arg)
{
    if (setup(&HTTP, NULL)) {
        testDelimiterOnlyCookies();
    }
    rFree(HTTP);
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
