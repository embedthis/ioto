/*
    scheme.tst.c - The URL scheme selects the transport case-insensitively and unknown schemes are refused

    RFC 3986 3.1 makes the scheme case-insensitive, so "HTTPS://h/" names https. A TLS scheme in any case
    must never go out in plaintext, and a scheme the client does not support must not be sent as http.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

static char *HTTP;

/************************************ Code ************************************/

static int fetch(cchar *scheme, cchar *path)
{
    Url  *up;
    char url[256];
    int  status;

    //  Replace the "http" scheme of the plaintext test endpoint
    SFMT(url, "%s%s%s", scheme, &HTTP[4], path);
    up = urlAlloc(0);
    urlSetTimeout(up, 5 * TPS);
    status = urlFetch(up, "GET", url, NULL, 0, NULL);
    urlFree(up);
    return status;
}

static void testSchemeCase(void)
{
    cchar *tlsSchemes[] = { "HTTPS", "Https", "hTTps", 0 };
    cchar *otherSchemes[] = { "ftp", "httpx", "FTP", 0 };
    int   i, status;

    teqi(fetch("http", "/index.html"), 200, "Plaintext http is served");
    teqi(fetch("HTTP", "/index.html"), 200, "An upper-case http scheme is http");

    for (i = 0; tlsSchemes[i]; i++) {
        status = fetch(tlsSchemes[i], "/index.html");
        ttrue(status != 200, "TLS scheme %s must not be sent in plaintext (status %d)", tlsSchemes[i], status);
    }
    for (i = 0; otherSchemes[i]; i++) {
        status = fetch(otherSchemes[i], "/index.html");
        ttrue(status < 0, "Unsupported scheme %s must be refused (status %d)", otherSchemes[i], status);
    }
}

static void testParseLowersScheme(void)
{
    Url *up;

    up = urlAlloc(0);
    teqi(urlParse(up, "WSS://example.com/path"), 0, "Parse an upper-case wss URL");
    tmatch(up->scheme, "wss");
    teqi(up->port, 443, "An upper-case TLS scheme selects port 443");
    ttrue(urlParse(up, "gopher://example.com/") < 0, "Refuse an unsupported scheme");
    urlFree(up);
}

static void fiberMain(void *data)
{
    if (setup(&HTTP, NULL)) {
        testParseLowersScheme();
        testSchemeCase();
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
