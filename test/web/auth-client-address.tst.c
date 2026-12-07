/*
    auth-client-address.tst.c - The failure limit keys a client by its canonical address

    From a trusted proxy (web.proxies) the client is the address the proxy appended to X-Forwarded-For.
    A proxy that appends "address:port" or "[v6]:port" names the same client on every connection, so the
    key is the address alone. A value that is not an address is not an identity and leaves the proxy's
    address in force. An IPv6 client is keyed by its /64.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT    "http://127.0.0.1:4921"

#define USERS       "users: { alice: { password: " \
    "'SHA256:11c66702489123a02c7dd0860e47fc4989bb0805ba5835fbbb36f316ec83eb83', role: 'admin' } }"

#define AUTH        "auth: { realm: 'Test Realm', authType: 'basic', requireTlsForBasic: false, " \
    "maxFailures: 3, failurePeriod: '1min', roles: { user: [], admin: ['user'] }, " USERS " }, "

#define ROUTES      "routes: [ { match: '/admin/', role: 'admin', authType: 'basic' }, {} ]"

#define CONFIG      "{ web: { documents: './site', listen: ['" ENDPOINT "'], proxies: ['127.0.0.1'], " \
    AUTH ROUTES " } }"

/************************************ Code ************************************/

#if ME_WEB_HTTP_AUTH && ME_WEB_AUTH_BASIC

static int fetchStatus(cchar *credentials, cchar *forwardedFor)
{
    Url  *up;
    char headers[512], url[256], *encoded;
    int  status;

    headers[0] = '\0';
    encoded = cryptEncode64(credentials);
    sncat(headers, sizeof(headers), SFMT(url, "Authorization: Basic %s\r\n", encoded));
    rFree(encoded);
    if (forwardedFor) {
        sncat(headers, sizeof(headers), SFMT(url, "X-Forwarded-For: %s\r\n", forwardedFor));
    }
    up = urlAlloc(0);
    status = urlFetch(up, "GET", ENDPOINT "/admin/secret.html", NULL, 0, "%s", headers);
    urlFree(up);
    return status;
}

/*
    Azure Application Gateway and some IIS/ARR and F5 configurations append "client:port". The client
    chooses its source port per connection, so a key that keeps the port gives every attempt a fresh
    failure counter.
 */
static void testForwardedPortIsNotIdentity(void)
{
    WebHost *host;
    char    addr[64];
    int     i;

    if ((host = startTestHost(CONFIG)) == 0) {
        return;
    }
    for (i = 0; i < 3; i++) {
        teqi(fetchStatus("nosuchuser:wrong", SFMT(addr, "198.51.100.7:%d", 40001 + i)), 401);
    }
    teqi(fetchStatus("alice:password", "198.51.100.7:40009"), 429);
    teqi(fetchStatus("alice:password", "198.51.100.7"), 429);
    //  Another client of the same proxy is unaffected
    teqi(fetchStatus("alice:password", "203.0.113.9:40001"), 200);
    stopTestHost(host);

    //  Bracketed IPv6 with a port is the same client as the bare address
    if ((host = startTestHost(CONFIG)) == 0) {
        return;
    }
    for (i = 0; i < 3; i++) {
        teqi(fetchStatus("nosuchuser:wrong", SFMT(addr, "[2001:db8::7]:%d", 40001 + i)), 401);
    }
    teqi(fetchStatus("alice:password", "2001:db8::7"), 429);
    stopTestHost(host);
}

/*
    Hex digits, dots and colons are not an address. Such an entry must not become a counter of its own.
 */
static void testForwardedNonAddressIgnored(void)
{
    WebHost *host;
    cchar   *bogus[] = { "abc", "dead", "...", 0 };
    int     i;

    if ((host = startTestHost(CONFIG)) == 0) {
        return;
    }
    for (i = 0; bogus[i]; i++) {
        teqi(fetchStatus("nosuchuser:wrong", bogus[i]), 401);
    }
    //  Invalid forwarded addresses share the proxy's failure count.
    teqi(fetchStatus("alice:password", "beef"), 429);
    stopTestHost(host);
}

/*
    Addresses of one IPv6 /64 share a failure key, and a v4-mapped address is the IPv4 client.
 */
static void testIpv6PrefixAndMapped(void)
{
    WebHost *host;

    if ((host = startTestHost(CONFIG)) == 0) {
        return;
    }
    teqi(fetchStatus("nosuchuser:wrong", "2001:db8:1:2::1"), 401);
    teqi(fetchStatus("nosuchuser:wrong", "2001:db8:1:2:ffff::9"), 401);
    teqi(fetchStatus("nosuchuser:wrong", "2001:DB8:1:2:0:0:0:3"), 401);
    teqi(fetchStatus("alice:password", "2001:db8:1:2:aaaa::1"), 429, "One /64 shares a failure key");
    teqi(fetchStatus("alice:password", "2001:db8:1:3::1"), 200, "Another /64 is another client");

    teqi(fetchStatus("nosuchuser:wrong", "::ffff:198.51.100.9"), 401);
    teqi(fetchStatus("nosuchuser:wrong", "198.51.100.9"), 401);
    teqi(fetchStatus("nosuchuser:wrong", "[::ffff:198.51.100.9]:5000"), 401);
    teqi(fetchStatus("alice:password", "198.51.100.9"), 429, "A v4-mapped address is the IPv4 client");
    stopTestHost(host);
}

static void fiberMain(void *data)
{
    testForwardedPortIsNotIdentity();
    testForwardedNonAddressIgnored();
    testIpv6PrefixAndMapped();
    rStop();
}

#else

static void fiberMain(void *data)
{
    tinfo("HTTP Basic authentication not enabled in build - test skipped");
    rStop();
}

#endif

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
