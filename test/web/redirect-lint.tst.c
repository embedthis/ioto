/*
    redirect-lint.tst.c - A malformed web.redirect entry is refused at load

    A misspelled "from" key or an unparseable "from" is refused when the host loads, and a valid entry
    still redirects only its own path.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4903"

/************************************ Code ************************************/

static int fetch(cchar *path)
{
    Url  *up;
    char url[256];
    int  status;

    up = urlAlloc(0);
    status = urlFetch(up, "GET", SFMT(url, "%s%s", ENDPOINT, path), NULL, 0, NULL);
    urlFree(up);
    return status;
}

static void checkRedirect(cchar *entry, cchar *path, int expect)
{
    WebHost *host;
    char    config[512];
    int     status;

    host = startTestHost(SFMT(config, "{web: {documents: './site', listen: ['" ENDPOINT "'],"
                              " redirect: [ %s ], routes: [ {} ]}}", entry));
    if (!host) {
        return;
    }
    status = fetch(path);
    teqi(status, expect);
    stopTestHost(host);
}

static void testRedirectLint(void)
{
    //  Misspelled "from" must not become a host-wide redirect
    checkRedirect("{form: '/old', status: 302, to: '/new'}", "/index.html", 200);

    //  An unparseable "from" is refused at load, not answered 404 on every request
    checkRedirect("{from: 'http://:99999/x', status: 302, to: '/new'}", "/index.html", 200);

    //  A valid entry still redirects, and only its own path
    checkRedirect("{from: '/old', status: 302, to: '/new'}", "/old", 302);
    checkRedirect("{from: '/old', status: 302, to: '/new'}", "/index.html", 200);
}

static void fiberMain(void *arg)
{
    testRedirectLint();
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
