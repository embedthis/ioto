/*
    session-exhaustion.tst.c - Anonymous traffic must not lock out logins

    When the table is full a new session evicts the least recently used anonymous session. An
    authenticated session is never evicted this way.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

static char *HTTPS;

/*
    More anonymous sessions than web.json5's limit (200). The flood reuses one keep-alive connection
    so other tests sharing the server are not starved of connections.
 */
#define FLOOD 250

/************************************ Code ************************************/

/*
    Drive the session table past its limit with anonymous requests, then confirm a fresh anonymous
    client can still obtain a session.
 */
static void testAnonymousFloodDoesNotDenyService(void)
{
    Url   *up;
    cchar *cookie;
    char  url[256];
    int   i, status, refused;

    refused = 0;
    up = urlAlloc(0);
    for (i = 0; i < FLOOD; i++) {
        status = urlFetch(up, "GET", SFMT(url, "%s/test/session/create", HTTPS), NULL, 0, NULL);
        if (status == 429) {
            refused++;
        }
    }
    urlFree(up);
    teqi(refused, 0);

    //  A fresh client after the flood must still be served
    up = urlAlloc(0);
    status = urlFetch(up, "GET", SFMT(url, "%s/test/session/create", HTTPS), NULL, 0, NULL);
    teqi(status, 200);
    cookie = urlGetHeader(up, "Set-Cookie");
    tnotnull(cookie);
    urlFree(up);
}

/*
    The property that matters: an authenticated session must survive an anonymous flood. This is the
    difference between evicting the oldest session and evicting the oldest *anonymous* session.
 */
static void testAuthenticatedSessionSurvivesFlood(void)
{
    Url   *up;
    char  *cookie;
    cchar *response;
    char  url[256];
    int   i, status;

    //  Establish an authenticated session and keep its cookie
    up = urlAlloc(0);
    status = urlFetch(up, "GET", SFMT(url, "%s/test/session/login?user=alice&role=user", HTTPS),
                      NULL, 0, NULL);
    teqi(status, 200);
    response = urlGetResponse(up);
    tmatch(response, "alice");
    cookie = sclone(urlGetHeader(up, WEB_SESSION_COOKIE));
    if (!cookie) {
        cookie = sclone(urlGetHeader(up, "Set-Cookie"));
    }
    tnotnull(cookie);
    urlFree(up);
    if (!cookie) {
        return;
    }
    //  Extract just the cookie value
    if (scontains(cookie, "=")) {
        char *val = stok(cookie, "=", &val) ? val : cookie;
        char *end = schr(val, ';');
        if (end) {
            *end = '\0';
        }
        //  Flood the table with anonymous sessions over one reused connection
        up = urlAlloc(0);
        for (i = 0; i < FLOOD; i++) {
            urlFetch(up, "GET", SFMT(url, "%s/test/session/create", HTTPS), NULL, 0, NULL);
        }
        urlFree(up);
        //  The authenticated session must still resolve to its stored username
        up = urlAlloc(0);
        status = urlFetch(up, "GET", SFMT(url, "%s/test/session/getvar?name=%s", HTTPS,
                                          WEB_SESSION_USERNAME), NULL, 0,
                          "Cookie: %s=%s\r\n", WEB_SESSION_COOKIE, val);
        teqi(status, 200);
        response = urlGetResponse(up);
        tmatch(response, "alice");
        urlFree(up);
    }
    rFree(cookie);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, &HTTPS)) {
        testAnonymousFloodDoesNotDenyService();
        testAuthenticatedSessionSurvivesFlood();
    }
    rFree(HTTPS);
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
