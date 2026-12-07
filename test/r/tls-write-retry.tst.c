/*
    tls-write-retry.tst.c - A TLS write that could not be sent must not report a later buffer as written

    The peer stops reading until the client's TLS write blocks. The client then writes a different, short buffer, as
    the MQTT queue does when it retransmits an earlier message before resuming a partial one. The write may succeed
    or fail, but if it reports the short buffer written, those bytes must reach the peer.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23170
#include "tls-common.h"

#if ME_COM_SSL

#define CHUNK 8192

static RBuf *received;
static bool drain;
static bool done;

/************************************ Code ************************************/

static void slowReader(void *arg, RSocket *sp)
{
    char  buf[16384];
    ssize n;

    (void) arg;
    while (!drain) {
        rSleep(10);
    }
    while ((n = rReadSocket(sp, buf, sizeof(buf), rGetTicks() + 2 * TPS)) > 0) {
        rPutBlockToBuf(received, buf, (size_t) n);
    }
    rFreeSocket(sp);
    done = 1;
}

static void testBlockedWriteNotMisreported(void)
{
    RSocket *listen, *sp;
    char    *chunk, *tail;
    ssize   n, sent, claimed;
    int     port, i;

    if (!rFileExists(CERT_DIR "/valid.crt")) {
        tinfo("Skipped: No valid test certificate");
        return;
    }
    received = rAllocBuf(1024 * 1024);
    listen = rAllocSocket();
    rSetSocketCerts(listen, NULL, CERT_DIR "/valid.key", CERT_DIR "/valid.crt", NULL);
    for (port = TLS_PORT; port < TLS_PORT + 10; port++) {
        if (rListenSocket(listen, "127.0.0.1", port, (RSocketProc) slowReader, NULL) == 0) {
            break;
        }
    }
    ttrue(port < TLS_PORT + 10);

    sp = rAllocSocket();
    rSetSocketCerts(sp, CA_CERT, NULL, NULL, NULL);
    rSetSocketVerify(sp, 1, 1);
    ttrue(rConnectSocket(sp, TEST_HOST, port, rGetTicks() + 5 * TPS) == 0, "connect: %s", rGetSocketError(sp));

    chunk = rAlloc(CHUNK);
    memset(chunk, 'A', CHUNK);
    sent = 0;
    for (i = 0; i < 64 * 1024; i++) {
        if ((n = rWriteSocketSync(sp, chunk, CHUNK)) <= 0) {
            break;
        }
        sent += n;
    }
    tinfo("Peer stopped reading after %lld bytes (last write %lld)", (long long) sent, (long long) n);
    ttrue(n == 0, "The write must block once the peer stops reading");

    //  The peer resumes reading. The socket becomes writable again, as when the MQTT queue is serviced.
    drain = 1;
    rSleep(300);

    //  A different buffer, as an MQTT retransmit of an earlier message would pass
    tail = "BBBBBBBBBB";
    claimed = rWriteSocketSync(sp, tail, 10);
    tinfo("Write of a different buffer after the block returned %lld", (long long) claimed);
    rSleep(200);
    rFreeSocket(sp);
    for (i = 0; i < 500 && !done; i++) {
        rSleep(10);
    }
    tinfo("Peer received %lld bytes", (long long) rGetBufLength(received));
    if (claimed > 0) {
        ttrue(rGetBufLength(received) >= (size_t) claimed &&
              memcmp(rGetBufEnd(received) - claimed, tail, (size_t) claimed) == 0,
              "Bytes reported written (%lld) must reach the peer: received %lld bytes ending in \"%.10s\"",
              (long long) claimed, (long long) rGetBufLength(received),
              rGetBufLength(received) >= 10 ? rGetBufEnd(received) - 10 : "");
    } else {
        ttrue(1, "The write after a block refused or deferred the different buffer");
    }
    rFree(chunk);
    rFreeBuf(received);
    rFreeSocket(listen);
}

static void fiberMain(void *arg)
{
    (void) arg;
    testBlockedWriteNotMisreported();
    rStop();
}

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
    return 0;
}

#else
int main(void)
{
    tskip("TLS not enabled");
    return 0;
}
#endif /* ME_COM_SSL */

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
