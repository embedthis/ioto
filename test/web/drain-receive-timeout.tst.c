/*
    drain-receive-timeout.tst.c - The drain of an unread body after an early response is bounded by timeouts.receive

    A refused request that declares a body and then sends none must not hold the connection for the longer request
    timeout. The server answers 401, waits at most the receive timeout for the body to drain, and closes.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4980"

static char response[4096];

/************************************ Code ************************************/

static void testStalledDrainIsBounded(void)
{
    RSocket *sp;
    Ticks   start;
    cchar   *head;

    head = "POST /priv/x HTTP/1.1\r\nHost: x\r\nContent-Type: text/plain\r\nContent-Length: 1000\r\n\r\n";
    if ((sp = rawConnect(ENDPOINT)) == 0) {
        tfail("Cannot connect");
        return;
    }
    rWriteSocket(sp, head, slen(head), rGetTicks() + 5 * TPS);
    start = rGetTicks();
    ttrue(rawRead(sp, response, sizeof(response), 1) > 12, "The client receives the response");
    teqi((int) stoi(&response[9]), 401, "The refused request is answered with 401");

    //  The server closes once the receive timeout expires, well inside the 10 second request timeout
    while (rReadSocket(sp, response, sizeof(response), rGetTicks() + 6 * TPS) > 0) {}
    ttrue(rIsSocketEof(sp), "The connection is closed");
    ttrue(rGetTicks() - start < 3 * TPS, "The stalled drain is bounded by the receive timeout");
    rFreeSocket(sp);
}

static void testPromptBodyKeepsConnection(void)
{
    RSocket *sp;
    cchar   *reqs;

    reqs = "POST /priv/x HTTP/1.1\r\nHost: x\r\nContent-Type: text/plain\r\nContent-Length: 5\r\n\r\nhello"
           "GET /index.html HTTP/1.1\r\nHost: x\r\n\r\n";
    if ((sp = rawConnect(ENDPOINT)) == 0) {
        tfail("Cannot connect");
        return;
    }
    rWriteSocket(sp, reqs, slen(reqs), rGetTicks() + 5 * TPS);
    //  The 200 has no length framing, so read until quiet rather than for a count
    rawRead(sp, response, sizeof(response), 3);
    ttrue(scontains(response, "HTTP/1.1 401") != 0, "The refused request is answered with 401");
    ttrue(scontains(response, "HTTP/1.1 200") != 0, "The pipelined request is answered with 200");
    rFreeSocket(sp);
}

static void fiberMain(void *data)
{
    WebHost *host;

    host = startTestHost("{ web: { documents: './site', index: 'index.html', listen: ['" ENDPOINT "'], "
                         "auth: { roles: { public: [], admin: ['view'] } }, "
                         "timeouts: { receive: '1sec', inactivity: '10secs', request: '10secs' }, "
                         "routes: [ { match: '/priv/', handler: 'file', role: 'admin' }, "
                         "{ match: '', handler: 'file', methods: ['GET'] } ] } }");
    if (host) {
        testStalledDrainIsBounded();
        testPromptBodyKeepsConnection();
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
