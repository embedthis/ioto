/*
    hostname-fallback.tst.c - webGetHostName generates no response when the socket address is unavailable

    With no configured host name, closing the socket makes the address lookup fail.
    Header writers need a NULL result so they can finish the response already in progress.

    Runs an in-process host on port 4973.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define PORT     "4973"
#define ENDPOINT "http://127.0.0.1:" PORT

static int  called;
static bool gotName;
static bool gotError;
static uint status;

/************************************ Code ************************************/

//  Close the connection, then ask for the host name as a header writer would
static void closedAction(Web *web)
{
    char *name;

    rCloseSocket(web->sock);
    status = 200;
    web->status = status;
    name = webGetHostName(web);
    gotName = name != 0;
    gotError = web->error != 0;
    status = web->status;
    called = 1;
    rFree(name);
}

static void openAction(Web *web)
{
    char *name;

    name = webGetHostName(web);
    webWriteFmt(web, "%s", name ? name : "(none)");
    webFinalize(web);
    rFree(name);
}

static void testHostNameWithoutAddress(void)
{
    WebHost *host;
    cchar   *segments[1];
    char    buf[4096];

    host = startTestHost("{ web: { documents: './site', listen: ['http://:" PORT "'], "
                         "routes: [ { match: '/hn/', handler: 'action' }, {} ] } }");
    if (!host) {
        return;
    }
    webAddAction(host, "/hn/closed", closedAction, NULL);
    webAddAction(host, "/hn/open", openAction, NULL);

    //  Control: with the connection open the socket address supplies a name
    segments[0] = "GET /hn/open HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n";
    teqi(rawRequest(ENDPOINT, segments, 1, 0, 1, buf, sizeof(buf) - 1), 200);
    tcontains(buf, "localhost:" PORT, "The socket address names the host");

    segments[0] = "GET /hn/closed HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n";
    (void) rawRequest(ENDPOINT, segments, 1, 0, 1, buf, sizeof(buf) - 1);
    ttrue(called, "The action ran");
    tfalse(gotName, "No host name is available once the connection has closed");
    tfalse(gotError, "webGetHostName must not raise an error response");
    teqi(status, 200, "webGetHostName must not change the response status");
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testHostNameWithoutAddress();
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
