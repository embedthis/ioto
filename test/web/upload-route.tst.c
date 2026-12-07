/*
    upload-route.tst.c - Only a route that opts in with "upload: true" parses multipart bodies and stages files

    Other routes, including GET-only static routes, must not stage file parts.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"
#include    <sys/stat.h>

/*********************************** Locals ***********************************/

#ifndef UPLOAD_ROUTE_PORT
    #define UPLOAD_ROUTE_PORT "4990"
#endif
#define ENDPOINT   "http://127.0.0.1:" UPLOAD_ROUTE_PORT
#define UPLOAD_DIR "./tmp/upload-route"

static char response[64 * 1024];

/************************************ Code ************************************/

static int countStaged(void)
{
    RList *files;
    int   count;

    files = rGetFiles(UPLOAD_DIR, "tmp-*", R_WALK_FILES | R_WALK_MISSING);
    count = rGetListLength(files);
    rFreeList(files);
    return count;
}

/*
    Send a multipart request whose file part is staged before the closing delimiter, which is withheld. Return
    the number of files staged at that moment, then finish the request and return its status in *status.
 */
static int stagedDuring(cchar *method, cchar *path, int *status)
{
    RSocket *sp;
    char    *head;
    cchar   *part, *tail;
    int     staged;

    part = "--B0\r\nContent-Disposition: form-data; name=\"f\"; filename=\"a.bin\"\r\n\r\nfile data\r\n--B0";
    tail = "--\r\n";
    head = sfmt("%s %s HTTP/1.1\r\nHost: x\r\nConnection: close\r\nContent-Type: multipart/form-data; boundary=B0\r\n"
                "Content-Length: %zd\r\n\r\n", method, path, slen(part) + slen(tail));
    staged = -1;
    *status = 0;
    if ((sp = rawConnect(ENDPOINT)) != 0) {
        rWriteSocket(sp, head, slen(head), rGetTicks() + 5 * TPS);
        rWriteSocket(sp, part, slen(part), rGetTicks() + 5 * TPS);
        rSleep(200);
        staged = countStaged();
        rWriteSocket(sp, tail, slen(tail), rGetTicks() + 5 * TPS);
        if (rawRead(sp, response, sizeof(response), 1) > 12) {
            *status = (int) stoi(&response[9]);
        }
        rFreeSocket(sp);
    }
    rFree(head);
    return staged;
}

static void testRouteOptIn(void)
{
    int status;

    teqi(stagedDuring("GET", "/index.html", &status), 0, "A static GET route stages nothing");
    teqi(status, 415, "A static GET route refuses a multipart body");

    teqi(stagedDuring("POST", "/plain/show", &status), 0, "An action route without upload: true stages nothing");
    teqi(status, 415, "An action route without upload: true refuses a multipart body");

    teqi(stagedDuring("POST", "/test/show", &status), 1, "A route with upload: true stages the file");
    teqi(status, 200, "A route with upload: true accepts the upload");
    teqi(countStaged(), 0, "Nothing is left staged");
}

static void fiberMain(void *data)
{
    WebHost *host;

    mkdir("./tmp", 0755);
    mkdir(UPLOAD_DIR, 0700);
    chmod(UPLOAD_DIR, 0700);
    host = startTestHost("{ web: { documents: './site', index: 'index.html', listen: ['" ENDPOINT "'], "
                         "limits: { body: '100K', upload: '1MB' }, upload: { dir: '" UPLOAD_DIR "' }, "
                         "routes: [ { match: '/test/', handler: 'action', upload: true }, "
                         "{ match: '/plain/', handler: 'action' }, "
                         "{ match: '', handler: 'file', methods: ['GET'] } ] } }");
    if (host) {
#if ME_WEB_TEST_ACTIONS
        webTestInit(host, "/plain");
#endif
        testRouteOptIn();
        stopTestHost(host);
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
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
