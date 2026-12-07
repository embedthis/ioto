/*
    proxy-cache.tst.c - Proxy topology and response cacheability

    1. Behind a reverse proxy every request arrives from the proxy's address. The authentication
       failure limit must count failures per real client when the proxy is configured as trusted,
       and must never trust X-Forwarded-For from an address that is not a configured proxy.
    2. A host-wide Cache-Control in web.headers must not stop an authentication challenge or an
       authenticated response being marked no-store.

    Each case runs its own host in process on port 4914.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT    "http://127.0.0.1:4914"

#define USERS       "users: { alice: { password: " \
    "'SHA256:11c66702489123a02c7dd0860e47fc4989bb0805ba5835fbbb36f316ec83eb83', role: 'admin' } }"

#define AUTH        "auth: { realm: 'Test Realm', authType: 'basic', requireTlsForBasic: false, " \
    "maxFailures: 3, failurePeriod: '1min', roles: { user: [], admin: ['user'] }, " USERS " }, "

#define ROUTES      "routes: [ { match: '/admin/', role: 'admin', authType: 'basic' }, {} ]"

/************************************ Code ************************************/

static Url *fetch(cchar *path, cchar *credentials, cchar *forwardedFor, int *status)
{
    Url  *up;
    char headers[512], url[256], *encoded;

    headers[0] = '\0';
    if (credentials) {
        encoded = cryptEncode64(credentials);
        sncat(headers, sizeof(headers), SFMT(url, "Authorization: Basic %s\r\n", encoded));
        rFree(encoded);
    }
    if (forwardedFor) {
        sncat(headers, sizeof(headers), SFMT(url, "X-Forwarded-For: %s\r\n", forwardedFor));
    }
    up = urlAlloc(0);
    *status = urlFetch(up, "GET", SFMT(url, "%s%s", ENDPOINT, path), NULL, 0, "%s", headers);
    return up;
}

static void check(cchar *path, cchar *credentials, cchar *forwardedFor, int expect)
{
    Url *up;
    int status;

    up = fetch(path, credentials, forwardedFor, &status);
    urlFree(up);
    teqi(status, expect);
}

/*
    The loopback peer stands in for a reverse proxy on the same device. One client's failures
    must not lock every other client of the proxy out.
 */
static void testProxyFailureLimitPerClient(void)
{
    WebHost *host;
    int     i;

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], proxies: ['127.0.0.1'], "
                         AUTH ROUTES " } }");
    if (!host) {
        return;
    }
    for (i = 0; i < 3; i++) {
        check("/admin/secret.html", "nosuchuser:wrong", "198.51.100.7", 401);
    }
    check("/admin/secret.html", "alice:password", "203.0.113.9", 200);
    check("/admin/secret.html", "alice:password", "198.51.100.7", 429);
    check("/admin/secret.html", "alice:password", "203.0.113.9, 198.51.100.7", 429);
    stopTestHost(host);
}

/*
    Without a configured proxy, X-Forwarded-For is client data and must not choose the address
    failures are counted against.
 */
static void testForwardedForIgnoredWithoutProxy(void)
{
    WebHost *host;
    char    addr[32];
    int     i;

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], " AUTH ROUTES " } }");
    if (!host) {
        return;
    }
    for (i = 0; i < 3; i++) {
        check("/admin/secret.html", "nosuchuser:wrong", SFMT(addr, "198.51.100.%d", i + 1), 401);
    }
    check("/admin/secret.html", "alice:password", "203.0.113.9", 429);
    stopTestHost(host);

    //  A configured proxy is trusted only when it is the peer
    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], proxies: ['192.0.2.1'], "
                         AUTH ROUTES " } }");
    if (!host) {
        return;
    }
    for (i = 0; i < 3; i++) {
        check("/admin/secret.html", "nosuchuser:wrong", SFMT(addr, "198.51.100.%d", i + 1), 401);
    }
    check("/admin/secret.html", "alice:password", "203.0.113.9", 429);
    stopTestHost(host);
}

/*
    A host-wide Cache-Control from web.headers is a default for ordinary content. It must not make
    a 401 challenge or an authenticated body storable by a shared cache.
 */
static void testConfiguredCacheControlKeepsNoStore(void)
{
    WebHost *host;
    Url     *up;
    cchar   *cc;
    int     status;

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "headers: { 'Cache-Control': 'public, max-age=600' }, "
                         "auth: { realm: 'Test Realm', authType: 'basic', requireTlsForBasic: false, maxFailures: 0, "
                         "roles: { user: [], admin: ['user'] }, " USERS " }, " ROUTES " } }");
    if (!host) {
        return;
    }
    up = fetch("/index.html", NULL, NULL, &status);
    teqi(status, 200);
    tmatch(urlGetHeader(up, "Cache-Control"), "public, max-age=600", "Ordinary content keeps the configured policy");
    urlFree(up);

    up = fetch("/admin/secret.html", NULL, NULL, &status);
    teqi(status, 401);
    cc = urlGetHeader(up, "Cache-Control");
    ttrue(cc && scontains(cc, "no-store"), "A challenge must be no-store");
    tfalse(cc && scontains(cc, "public"), "A challenge must not be public");
    urlFree(up);

    up = fetch("/admin/secret.html", "alice:password", NULL, &status);
    teqi(status, 200);
    cc = urlGetHeader(up, "Cache-Control");
    ttrue(cc && scontains(cc, "no-store"), "An authenticated body must be no-store");
    tfalse(cc && scontains(cc, "public"), "An authenticated body must not be public");
    urlFree(up);
    stopTestHost(host);
}

static void fiberMain(void *data)
{
    testProxyFailureLimitPerClient();
    testForwardedForIgnoredWithoutProxy();
    testConfiguredCacheControlKeepsNoStore();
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
