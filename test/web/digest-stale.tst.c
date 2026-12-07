/*
    digest-stale.tst.c - An expired Digest nonce with valid credentials is challenged with stale=true

    RFC 7616 3.3: stale=true tells the client its credentials were right and only the nonce was old,
    so it retries with the new nonce instead of asking the user for the password again. It must only
    be sent for a correct digest, or it would confirm a guessed password.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4900"
#define URI      "/digest/secret.html"

/************************************ Code ************************************/

#if ME_WEB_HTTP_AUTH && ME_WEB_AUTH_DIGEST

static char *getParam(cchar *header, cchar *name, char *buf, size_t bufsize)
{
    cchar  *start, *end;
    char   key[64];
    size_t len;

    if ((start = scontains(header, SFMT(key, "%s=\"", name))) == 0) {
        return 0;
    }
    start += slen(key);
    if ((end = schr(start, '"')) == 0) {
        return 0;
    }
    len = min((size_t) (end - start), bufsize - 1);
    memcpy(buf, start, len);
    buf[len] = '\0';
    return buf;
}

/*
    Send one request under the nonce with alice's credentials, or a wrong password.
    Returns the status and the challenge, if any, in challenge.
 */
static int digestRequest(cchar *nonce, cchar *nc, cchar *password, char *challenge, size_t challengeSize)
{
    Url   *up;
    char  buf[1024], header[2048], url[256], *ha1, *ha2, *response;
    cchar *value;
    int   status;

    ha1 = webHash(SFMT(buf, "alice:Test Realm:%s", password), "SHA-256");
    ha2 = webHash("GET:" URI, "SHA-256");
    response = webHash(SFMT(buf, "%s:%s:%s:stale01:auth:%s", ha1, nonce, nc, ha2), "SHA-256");
    SFMT(header, "Authorization: Digest username=\"alice\", realm=\"Test Realm\", nonce=\"%s\", uri=\"%s\", "
         "response=\"%s\", algorithm=\"SHA-256\", qop=auth, nc=%s, cnonce=\"stale01\"\r\n",
         nonce, URI, response, nc);
    up = urlAlloc(0);
    status = urlFetch(up, "GET", SFMT(url, "%s%s", ENDPOINT, URI), NULL, 0, "%s", header);
    value = urlGetHeader(up, "WWW-Authenticate");
    scopy(challenge, challengeSize, value ? value : "");
    urlFree(up);
    rFree(ha1);
    rFree(ha2);
    rFree(response);
    return status;
}

static void testStaleNonce(void)
{
    WebHost *host;
    Url     *up;
    char    nonce[256], challenge[1024], url[256];
    int     status;

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "auth: { realm: 'Test Realm', secret: 'test-secret-0123456789', "
                         "roles: { user: [] }, users: { "
                         "alice: { password: 'SHA256:11c66702489123a02c7dd0860e47fc4989bb0805ba5835fbbb36f316ec83eb83', "
                         "role: 'user' } } }, "
                         "timeouts: { digest: '1 sec' }, "
                         "routes: [ { match: '/digest/', role: 'user', authType: 'digest' }, {} ] } }");
    if (!host) {
        return;
    }
    up = urlAlloc(0);
    status = urlFetch(up, "GET", SFMT(url, "%s%s", ENDPOINT, URI), NULL, 0, NULL);
    teqi(status, 401);
    tnotnull(getParam(urlGetHeader(up, "WWW-Authenticate"), "nonce", nonce, sizeof(nonce)));
    urlFree(up);

    status = digestRequest(nonce, "00000001", "password", challenge, sizeof(challenge));
    teqi(status, 200);

    //  Let the nonce expire
    rSleep(2500);

    //  Wrong password under the expired nonce: an ordinary challenge
    status = digestRequest(nonce, "00000002", "wrong", challenge, sizeof(challenge));
    teqi(status, 401);
    tfalse(scontains(challenge, "stale=true"));

    //  Correct password under the expired nonce: stale=true and a fresh nonce
    status = digestRequest(nonce, "00000002", "password", challenge, sizeof(challenge));
    teqi(status, 401);
    ttrue(scontains(challenge, "stale=true"));

    //  The fresh nonce authenticates
    tnotnull(getParam(challenge, "nonce", nonce, sizeof(nonce)));
    status = digestRequest(nonce, "00000001", "password", challenge, sizeof(challenge));
    teqi(status, 200);
    stopTestHost(host);
}

static void fiberMain(void *data)
{
    testStaleNonce();
    rStop();
}

#else

static void fiberMain(void *data)
{
    tinfo("Digest authentication not enabled in build - test skipped");
    rStop();
}

#endif /* ME_WEB_HTTP_AUTH && ME_WEB_AUTH_DIGEST */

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
