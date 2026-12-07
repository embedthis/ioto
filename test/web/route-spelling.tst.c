/*
    route-spelling.tst.c - A route whose non-ASCII literal is not the stored spelling of its document is refused

    The file handler serves only the stored spelling and route matching folds ASCII case at most, so a route written
    in another Unicode normalization than the stored name guards nothing: the stored spelling misses the route and is
    served under the next one. Host allocation must fail for such a route and accept the stored spelling.

    Needs a normalization-insensitive file system (APFS, HFS+, ZFS normalization=formD) to create the mismatch;
    elsewhere the test reports a skip. Hosts are allocated but never started. Fixtures are under ./tmp/spelling/.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "test.h"

/*********************************** Locals ***********************************/

#define NFD "ge\xcc\x81re\xcc\x81"
#define NFC "g\xc3\xa9r\xc3\xa9"

/************************************ Code ************************************/

/*
    Allocate a host with a single guarded route. Returns true if the host was allocated.
 */
static bool allocWithRoute(cchar *match)
{
    WebHost *host;
    Json    *json;
    char    *config;

    config = sfmt("{ web: { documents: './tmp/spelling', listen: ['http://127.0.0.1:4956'], "
                  "routes: [ { match: '%s', role: 'admin', handler: 'file' }, { handler: 'file' } ] } }", match);
    json = jsonParse(config, 0);
    rFree(config);
    if (!json) {
        tfail("Cannot parse config");
        return 0;
    }
    if ((host = webAllocHost(json, 0)) == 0) {
        jsonFree(json);
        return 0;
    }
    webFreeHost(host);
    jsonFree(json);
    return 1;
}

static bool makeFixtures(void)
{
    struct stat info;

    mkdir("./tmp", 0755);
    mkdir("./tmp/spelling", 0755);
    mkdir("./tmp/spelling/" NFD, 0755);
    mkdir("./tmp/spelling/private", 0755);
    if (rWriteFile("./tmp/spelling/" NFD "/s.txt", "secret\n", 7, 0644) < 0) {
        tfail("Cannot create fixtures");
        return 0;
    }
    if (stat("./tmp/spelling/" NFC, &info) != 0) {
        tinfo("Skipping: file system does not equate Unicode normalizations");
        return 0;
    }
    return 1;
}

static void testRouteSpelling(void)
{
    //  A route in another normalization than the stored directory guards nothing
    tfalse(allocWithRoute("/" NFC "/"), "NFC route over an NFD-stored directory");
    tfalse(allocWithRoute("/" NFC "/s.txt"), "NFC route over an NFD-stored file path");

    //  The stored spelling starts
    ttrue(allocWithRoute("/" NFD "/"), "Stored-spelling route");
    ttrue(allocWithRoute("/" NFD "/s.txt"), "Stored-spelling route to a file");

    //  An ASCII route in another case, a route naming nothing, and a non-ASCII route naming nothing all start
    ttrue(allocWithRoute("/PRIVATE/"), "ASCII route in another case");
    ttrue(allocWithRoute("/nothing-here/"), "Route naming nothing");
    ttrue(allocWithRoute("/h\xc3\xa9llo/"), "Non-ASCII route naming nothing");
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL) && makeFixtures()) {
        testRouteSpelling();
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
