/*
    session-var-lifetime.tst.c - A webGetSessionVar value survives the request rotating its session

    webGetSessionVar returns a borrowed pointer into the session's cache. webLogin rotates the session,
    and webLogout and webDestroySession drop it, which frees the cache. The value must stay valid until
    the request ends, so the usual "remember where the user was going, log in, redirect there" works.
    Freed memory is then reused so a stale read is seen without a sanitizer.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define CONFIG                                                                      \
    "{web: {documents: './site', listen: [],"                                       \
    " limits: {sessions: 10, userSessions: 1}, timeouts: {session: '30mins'},"      \
    " auth: {roles: {public: [], user: ['view'], admin: ['user', 'edit']}},"        \
    " routes: [{}]}}"

#define TARGET  "/app/settings/with/a/long/path/so/that/the/value/occupies/its/own/heap/block/0123456789abcdef"
#define CHURN   32

/************************************ Code ************************************/

static Web *allocTestWeb(WebHost *host, cchar *sessionId)
{
    Web *web;

    web = rAllocType(Web);
    web->host = host;
    web->txHeaders = rAllocHash(16, R_DYNAMIC_VALUE);
    web->signature = -1;
    web->status = 200;
    web->cookie = sessionId ? sfmt("%s=%s", host->sessionCookie, sessionId) : 0;
    return web;
}

static void freeTestWeb(Web *web)
{
    webFreeRetiredSessions(web);
    rFreeHash(web->txHeaders);
    rFree(web->cookie);
    rFree(web->sessionId);
    rFree(web->securityToken);
    rFree(web->username);
    rFree(web->role);
    rFree(web);
}

/*
    Allocate and dirty blocks of the value's size so memory freed by the rotation is reused.
 */
static void churn(void)
{
    char *blocks[CHURN];
    int  i;

    for (i = 0; i < CHURN; i++) {
        blocks[i] = rAlloc(slen(TARGET) + 1);
        memset(blocks[i], 'Z', slen(TARGET));
        blocks[i][slen(TARGET)] = '\0';
    }
    for (i = 0; i < CHURN; i++) {
        rFree(blocks[i]);
    }
}

static void testRotationOnLogin(WebHost *host)
{
    Web   *web;
    cchar *next;

    web = allocTestWeb(host, NULL);
    tnotnull(webSetSessionVar(web, "next", "%s", TARGET));
    next = webGetSessionVar(web, "next", 0);
    tmatch(next, TARGET);

    ttrue(webLogin(web, "alice", "admin"));
    churn();
    tmatch(next, TARGET, "A value read before webLogin must survive the session rotation");
    webDestroySession(web);
    freeTestWeb(web);
}

static void testDestroyAndLogout(WebHost *host)
{
    Web   *web;
    cchar *value;

    web = allocTestWeb(host, NULL);
    tnotnull(webSetSessionVar(web, "next", "%s", TARGET));
    value = webGetSessionVar(web, "next", 0);
    webDestroySession(web);
    churn();
    tmatch(value, TARGET, "A value read before webDestroySession must survive it");
    freeTestWeb(web);

    web = allocTestWeb(host, NULL);
    ttrue(webLogin(web, "bob", "user"));
    tnotnull(webSetSessionVar(web, "next", "%s", TARGET));
    value = webGetSessionVar(web, "next", 0);
    webLogout(web);
    churn();
    tmatch(value, TARGET, "A value read before webLogout must survive it");
    freeTestWeb(web);
}

/*
    A second login by the same user trims the per-user sessions (userSessions: 1) and rotates the session.
 */
static void testTrimByAnotherLogin(WebHost *host)
{
    Web   *web, *other;
    cchar *value;

    web = allocTestWeb(host, NULL);
    ttrue(webLogin(web, "carol", "user"));
    tnotnull(webSetSessionVar(web, "next", "%s", TARGET));
    value = webGetSessionVar(web, "next", 0);

    ttrue(webLogin(web, "carol", "user"));
    churn();
    tmatch(value, TARGET, "A value must survive the per-user session trim");
    webDestroySession(web);
    freeTestWeb(web);

    other = allocTestWeb(host, NULL);
    ttrue(webLogin(other, "carol", "user"));
    webDestroySession(other);
    freeTestWeb(other);
}

static void fiberMain(void *arg)
{
    WebHost *host;
    Json    *config;

    webInit();
    config = jsonParse(CONFIG, 0);
    tnotnull(config);
    if (config && (host = webAllocHost(config, 0)) != 0) {
        testRotationOnLogin(host);
        testDestroyAndLogout(host);
        testTrimByAnotherLogin(host);
        webFreeHost(host);
    }
    jsonFree(config);
    webTerm();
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
