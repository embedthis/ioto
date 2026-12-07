/*
    compressed-variant-auth.tst.c - A pre-compressed variant is authorized and deny-checked as its base name

    The route that authorizes a request is the route that governs the content served. A direct request
    for "secret.txt.gz" must be authorized and deny-checked as "secret.txt".

    In-process host on port 4912. Fixtures are created under ./tmp/variant-docs/.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4912"
#define SECRET   "fuzz-url-sibling-protected"

/************************************ Code ************************************/

static int request(cchar *target, char *buf, size_t size)
{
    cchar *segments[1];
    char  *req;
    int   status;

    req = sfmt("GET %s HTTP/1.1\r\nHost: x\r\nAccept-Encoding: gzip, br\r\nConnection: close\r\n\r\n", target);
    segments[0] = req;
    memset(buf, 0, size);
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, buf, size);
    rFree(req);
    return status;
}

static bool makeFixtures(void)
{
    cchar *files[] = { "secret.txt", "secret.txt.gz", "secret.txt.br", "server.key", "server.key.gz", 0 };
    char  path[256];
    int   i;

    mkdir("./tmp/variant-docs", 0755);
    if (rWriteFile("./tmp/variant-docs/pub.txt", "public\n", 7, 0644) < 0 ||
        rWriteFile("./tmp/variant-docs/pub.txt.gz", "public-gz\n", 10, 0644) < 0) {
        tfail("Cannot create fixtures");
        return 0;
    }
    for (i = 0; files[i]; i++) {
        SFMT(path, "./tmp/variant-docs/%s", files[i]);
        if (rWriteFile(path, SECRET "\n", slen(SECRET) + 1, 0644) < 0) {
            tfail("Cannot create fixtures");
            return 0;
        }
    }
    return 1;
}

static void refused(cchar *target, cchar *msg)
{
    char buf[8192];
    int  status;

    status = request(target, buf, sizeof(buf));
    ttrue(status != 200 && !scontains(buf, SECRET), "%s: GET %s (status %d)", msg, target, status);
}

static void testCompressedSibling(void)
{
    WebHost *host;
    char    buf[8192];
    int     status;

    host = startTestHost("{ web: { documents: './tmp/variant-docs', listen: ['" ENDPOINT "'], "
                         "deny: ['*.key', '.*'], routes: [ "
                         "{ match: '/secret.txt', role: 'admin', handler: 'file' }, "
                         "{ match: '/z/', trim: '/z', handler: 'file', compressed: true }, "
                         "{ handler: 'file', compressed: true } ] } }");
    if (!host) {
        return;
    }
    //  Controls
    status = request("/pub.txt", buf, sizeof(buf));
    teqi(status, 200, "A public file is served");
    status = request("/pub.txt.gz", buf, sizeof(buf));
    teqi(status, 200, "A public pre-compressed file is still served directly");
    status = request("/secret.txt", buf, sizeof(buf));
    teqi(status, 401, "The protected file is refused");
    status = request("/server.key", buf, sizeof(buf));
    teqi(status, 404, "The denied file is refused");

    refused("/secret.txt.gz", "The gzip variant of a protected file must not be served");
    refused("/secret.txt.br", "The brotli variant of a protected file must not be served");
    refused("/z/secret.txt.gz", "The gzip variant via a trim route must not be served");
    refused("/server.key.gz", "The gzip variant of a denied file must not be served");
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (makeFixtures()) {
        testCompressedSibling();
    }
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
