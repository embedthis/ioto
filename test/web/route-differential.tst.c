/*
    route-differential.tst.c - The policy decision and the handler judge a request by the same rules

    - Deny patterns match a name whatever its case, as the route gate folds case on a case-insensitive
      document root ("CONFIG.BAK" is denied by "*.bak").
    - A described request body is validated on a stream: true route too, so the action never reads
      bytes the validator did not see.
    - The file handler never answers 101 Switching Protocols.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define DENY_ENDPOINT    "http://127.0.0.1:4907"
#define STREAM_ENDPOINT  "http://127.0.0.1:4908"
#define UPGRADE_ENDPOINT "http://127.0.0.1:4909"
#define DOCS             "tmp/diff-deny-docs"
#define SIGS             "tmp/diff-stream-sigs.json5"

/************************************ Code ************************************/

static int exchange(cchar *endpoint, cchar *request)
{
    cchar *segments[1];
    char  buf[8192];

    segments[0] = request;
    return rawRequest(endpoint, segments, 1, 0, 1, buf, sizeof(buf));
}

static int get(cchar *target)
{
    char *req;
    int  status;

    req = sfmt("GET %s HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n", target);
    status = exchange(DENY_ENDPOINT, req);
    rFree(req);
    return status;
}

static void testDenyFoldsCase(void)
{
    WebHost *host;
    int     status;

    mkdir(DOCS, 0755);
    rWriteFile(DOCS "/index.html", "index", 5, 0644);
    rWriteFile(DOCS "/CONFIG.BAK", "secret", 6, 0644);
    rWriteFile(DOCS "/Site.Map", "map", 3, 0644);

    host = startTestHost("{ web: { documents: './" DOCS "', listen: ['" DENY_ENDPOINT "'], routes: [ {} ] } }");
    if (host) {
        status = get("/index.html");
        teqi(status, 200);
        status = get("/CONFIG.BAK");
        teqi(status, 404);
        status = get("/Site.Map");
        teqi(status, 404);
        stopTestHost(host);
    }
    unlink(DOCS "/index.html");
    unlink(DOCS "/CONFIG.BAK");
    unlink(DOCS "/Site.Map");
    rmdir(DOCS);
}

static int sendBody(cchar *method, cchar *body)
{
    char *req;
    int  status;

    req = sfmt("%s /test/put HTTP/1.1\r\nHost: x\r\nContent-Type: application/json\r\n"
               "Content-Length: %d\r\nConnection: close\r\n\r\n%s", method, (int) slen(body), body);
    status = exchange(STREAM_ENDPOINT, req);
    rFree(req);
    return status;
}

static void testStreamValidated(void)
{
    WebHost *host;
    cchar   *sigs = "{ put: { request: { type: 'object', fields: { name: { type: 'string' } } } } }";
    int     status;

    rWriteFile(SIGS, sigs, slen(sigs), 0644);
    host = startTestHost("{ web: { documents: './site/', listen: ['" STREAM_ENDPOINT "'], "
                         "signatures: { enable: true, path: './" SIGS "', strict: true }, "
                         "routes: [ { match: '/test/', handler: 'action', stream: true, methods: ['POST', 'PUT'] }, "
                         "{} ] } }");
    if (host) {
        status = sendBody("POST", "{\"name\":\"a\"}");
        teqi(status, 200);
        status = sendBody("POST", "{\"role\":\"admin\"}");
        teqi(status, 400);
        status = sendBody("POST", "not json");
        teqi(status, 400);
        status = sendBody("PUT", "{\"role\":\"admin\"}");
        teqi(status, 400);
        stopTestHost(host);
    }
    unlink(SIGS);
}

static int handshake(cchar *path)
{
    char *req;
    int  status;

    req = sfmt("GET %s HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
               "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n", path);
    status = exchange(UPGRADE_ENDPOINT, req);
    rFree(req);
    return status;
}

static void testUpgradeOnlyWebSocketRoutes(void)
{
    WebHost *host;
    int     status;

    host = startTestHost("{ web: { documents: './site/', listen: ['" UPGRADE_ENDPOINT "'], webSockets: { enable: true }, "
                         "routes: [ { match: '/test/ws', handler: 'action', webSockets: true }, "
                         "{ match: '/test/', handler: 'action' }, {} ] } }");
    if (host) {
        status = handshake("/test/ws");
        teqi(status, 101);
        status = handshake("/index.html");
        tneqi(status, 101);
        stopTestHost(host);
    }
}

static void fiberMain(void *arg)
{
    testDenyFoldsCase();
    testStreamValidated();
#if ME_COM_WEBSOCK
    testUpgradeOnlyWebSocketRoutes();
#endif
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
