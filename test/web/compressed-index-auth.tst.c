/*
    compressed-index-auth.tst.c - A pre-compressed directory index is authorized as its base name

    On a compressed route a directory request "/pdir/" is substituted with the index "/pdir/index.html" and then
    with its pre-compressed variant "/pdir/index.html.br". A route that protects the index by exact name does not
    match "index.html.br", so the substituted variant must also be authorized through the base name's route.

    In-process host on port 4955. Fixtures are created under ./tmp/cindex/.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4955"
#define SECRET   "compressed-index-protected"

/************************************ Code ************************************/

static int request(cchar *target, cchar *encoding, char *buf, size_t size)
{
    cchar *segments[1];
    char  *req;
    int   status;

    req = sfmt("GET %s HTTP/1.1\r\nHost: x\r\n%s%s%sConnection: close\r\n\r\n", target,
               encoding ? "Accept-Encoding: " : "", encoding ? encoding : "", encoding ? "\r\n" : "");
    segments[0] = req;
    memset(buf, 0, size);
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, buf, size);
    rFree(req);
    return status;
}

static bool makeFixtures(void)
{
    cchar *files[] = { "pdir/index.html", "pdir/index.html.gz", "pdir/index.html.br", 0 };
    char  path[256];
    int   i;

    mkdir("./tmp", 0755);
    mkdir("./tmp/cindex", 0755);
    mkdir("./tmp/cindex/pdir", 0755);
    if (rWriteFile("./tmp/cindex/pdir/other.txt", "public\n", 7, 0644) < 0) {
        tfail("Cannot create fixtures");
        return 0;
    }
    for (i = 0; files[i]; i++) {
        SFMT(path, "./tmp/cindex/%s", files[i]);
        if (rWriteFile(path, SECRET "\n", slen(SECRET) + 1, 0644) < 0) {
            tfail("Cannot create fixtures");
            return 0;
        }
    }
    return 1;
}

static void refused(cchar *target, cchar *encoding, cchar *msg)
{
    char buf[8192];
    int  status;

    status = request(target, encoding, buf, sizeof(buf));
    ttrue(status != 200 && !scontains(buf, SECRET), "%s: GET %s (%s) status %d", msg, target, encoding, status);
}

static void testCompressedIndex(void)
{
    WebHost *host;
    char    buf[8192];

    host = startTestHost("{ web: { documents: './tmp/cindex', index: 'index.html', listen: ['" ENDPOINT "'], "
                         "routes: [ "
                         "{ match: '/pdir/index.html', role: 'admin', handler: 'file' }, "
                         "{ match: '/z/', trim: '/z', handler: 'file', compressed: true }, "
                         "{ handler: 'file', compressed: true } ] } }");
    if (!host) {
        return;
    }
    //  Controls
    teqi(request("/pdir/other.txt", "gzip, br", buf, sizeof(buf)), 200, "A public file is served");
    teqi(request("/pdir/index.html", "gzip, br", buf, sizeof(buf)), 401, "The protected index is refused by name");
    teqi(request("/pdir/", 0, buf, sizeof(buf)), 401, "The protected index is refused via its directory");

    refused("/pdir/", "br", "The brotli index substituted for a directory must not be served");
    refused("/pdir/", "gzip", "The gzip index substituted for a directory must not be served");
    refused("/z/pdir/", "gzip, br", "The compressed index via a trim route must not be served");
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL) && makeFixtures()) {
        testCompressedIndex();
    }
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
