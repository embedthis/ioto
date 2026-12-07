/*
    session-expiry.tst.c - Session idle and absolute lifetimes are enforced when the session is used

    A cookie idle past web.timeouts.session must stop authenticating at once, not when the periodic
    prune next runs. web.timeouts.sessionLifetime caps a session's age however active it is.
    web.sessions.secure: 'always' marks the session cookie Secure behind a TLS-terminating proxy.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4901"

#define CONFIG                                                              \
    "{web: {documents: './site', listen: ['" ENDPOINT "'],"                 \
    " timeouts: {session: '%s', sessionLifetime: '%s'},"                    \
    " sessions: {secure: '%s'},"                                            \
    " auth: {roles: {public: [], user: ['view'], admin: ['user']}},"        \
    " routes: ["                                                            \
    "  {match: '/test/admin/', handler: 'action', role: 'admin'},"          \
    "  {match: '/test/', handler: 'action'},"                               \
    "  {}"                                                                  \
    " ]}}"

/************************************ Code ************************************/

/*
    Log in and return the session cookie, or NULL. The caller frees both.
 */
static char *login(char **setCookie)
{
    Url   *up;
    cchar *header;
    char  url[256], *cookie, *end;

    up = urlAlloc(0);
    if (urlFetch(up, "GET", SFMT(url, "%s/test/session/login?user=alice&role=admin", ENDPOINT), NULL, 0, NULL) != 200) {
        urlFree(up);
        return 0;
    }
    if ((header = urlGetHeader(up, "Set-Cookie")) == 0) {
        urlFree(up);
        return 0;
    }
    if (setCookie) {
        *setCookie = sclone(header);
    }
    cookie = sclone(header);
    if ((end = schr(cookie, ';')) != 0) {
        *end = '\0';
    }
    urlFree(up);
    return cookie;
}

static int fetchAdmin(cchar *cookie)
{
    Url  *up;
    char url[256];
    int  status;

    up = urlAlloc(0);
    status = urlFetch(up, "GET", SFMT(url, "%s/test/admin/show", ENDPOINT), NULL, 0, "Cookie: %s\r\n", cookie);
    urlFree(up);
    return status;
}

static WebHost *start(cchar *idle, cchar *lifetime, cchar *secure)
{
    char config[1024];

    return startTestHost(SFMT(config, CONFIG, idle, lifetime, secure));
}

static void testIdleExpiry(void)
{
    WebHost *host;
    char    *cookie;
    int     status;

    if ((host = start("2secs", "1day", "auto")) == 0) {
        return;
    }
    if ((cookie = login(NULL)) != 0) {
        status = fetchAdmin(cookie);
        teqi(status, 200);
        rSleep(3000);
        //  Idle past the session timeout: refused, though the prune has not run
        status = fetchAdmin(cookie);
        teqi(status, 401);
    } else {
        tfail("Cannot log in");
    }
    rFree(cookie);
    stopTestHost(host);
}

static void testAbsoluteLifetime(void)
{
    WebHost *host;
    char    *cookie;
    int     i, status;

    if ((host = start("1min", "3secs", "auto")) == 0) {
        return;
    }
    if ((cookie = login(NULL)) != 0) {
        //  Kept active, so never idle
        for (i = 0; i < 2; i++) {
            status = fetchAdmin(cookie);
            teqi(status, 200);
            rSleep(1000);
        }
        rSleep(2000);
        status = fetchAdmin(cookie);
        teqi(status, 401);
    } else {
        tfail("Cannot log in");
    }
    rFree(cookie);
    stopTestHost(host);
}

static void testSecureCookie(void)
{
    WebHost *host;
    char    *cookie, *setCookie;

    if ((host = start("1min", "1day", "always")) == 0) {
        return;
    }
    setCookie = 0;
    if ((cookie = login(&setCookie)) != 0) {
        tcontains(setCookie, "Secure");
    } else {
        tfail("Cannot log in");
    }
    rFree(cookie);
    rFree(setCookie);
    stopTestHost(host);

    if ((host = start("1min", "1day", "auto")) == 0) {
        return;
    }
    setCookie = 0;
    if ((cookie = login(&setCookie)) != 0) {
        tfalse(scontains(setCookie, "Secure"));
    }
    rFree(cookie);
    rFree(setCookie);
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    testIdleExpiry();
    testAbsoluteLifetime();
    testSecureCookie();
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
