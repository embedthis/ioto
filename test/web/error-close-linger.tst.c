/*
    error-close-linger.tst.c - An error response that closes before the body is read reaches the client

    Closing with unread input sends a reset that may make a client discard the response, so the server must
    half-close and drain. A client that keeps sending, then reads, receives the 415 and an orderly EOF.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#ifndef ERROR_LINGER_PORT
    #define ERROR_LINGER_PORT "4992"
#endif
#define ENDPOINT "http://127.0.0.1:" ERROR_LINGER_PORT

static char response[4096];

/************************************ Code ************************************/

static void testRefusedUpload(void)
{
    RSocket *sp;
    char    *head, body[4096];
    cchar   *part;
    ssize   total;

    part = "--B0\r\nContent-Disposition: form-data; name=\"f\"; filename=\"a.bin\"\r\n\r\n";
    head = sfmt("GET /index.html HTTP/1.1\r\nHost: x\r\nConnection: close\r\n"
                "Content-Type: multipart/form-data; boundary=B0\r\nContent-Length: %zd\r\n\r\n",
                slen(part) + 2 * sizeof(body));
    memset(body, 'x', sizeof(body));

    if ((sp = rawConnect(ENDPOINT)) == 0) {
        tfail("Cannot connect");
        rFree(head);
        return;
    }
    rWriteSocket(sp, head, slen(head), rGetTicks() + 5 * TPS);
    rWriteSocket(sp, part, slen(part), rGetTicks() + 5 * TPS);

    //  Send the rest of the body after the server has answered, and give any reset time to arrive
    rSleep(200);
    rWriteSocket(sp, body, sizeof(body), rGetTicks() + 5 * TPS);
    rWriteSocket(sp, body, sizeof(body), rGetTicks() + 5 * TPS);
    rSleep(200);

    total = rawRead(sp, response, sizeof(response), 1);
    ttrue(total > 12, "The client receives the response");
    teqi(total > 12 ? (int) stoi(&response[9]) : 0, 415, "The refused upload is answered with 415");

    //  Read to the end: the server closes once the response is complete
    while (rReadSocket(sp, response, sizeof(response), rGetTicks() + 3 * TPS) > 0) {}
    ttrue(rIsSocketEof(sp), "The connection is closed");
    tfalse(sp->flags & R_SOCKET_ABORTED, "The connection ends in order, not with a reset");
    rFreeSocket(sp);
    rFree(head);
}

static void fiberMain(void *data)
{
    WebHost *host;

    host = startTestHost("{ web: { documents: './site', index: 'index.html', listen: ['" ENDPOINT "'], "
                         "limits: { body: '100K', upload: '1MB' }, "
                         "routes: [ { match: '', handler: 'file', methods: ['GET'] } ] } }");
    if (host) {
        testRefusedUpload();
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
