/*
    tls-chain-depth.tst.c - ME_R_TLS_MAX_DEPTH counts intermediates on both TLS providers

    A chain with exactly ME_R_TLS_MAX_DEPTH intermediates is accepted and one with more is refused.
    Fixtures from prep.sh: .certs/deep8.crt (8 intermediates) and .certs/deepchain.crt (9 intermediates).

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23100
#include "tls-common.h"

#if ME_COM_SSL

/************************************ Code ************************************/

static bool tryChain(cchar *name)
{
    RSocket *sp;
    bool    ok;

    if (!startServer(name)) {
        return 0;
    }
    sp = rAllocSocket();
    rSetSocketCerts(sp, CA_CERT, NULL, NULL, NULL);
    rSetSocketVerify(sp, 1, 1);
    ok = connectOnce(sp, TEST_HOST);
    if (!ok) {
        tinfo("%s: %s", name, rGetSocketError(sp));
    }
    rFreeSocket(sp);
    stopServer();
    return ok;
}

static void testDepthBoundary(void)
{
    if (!rFileExists(CERT_DIR "/deep8.crt") || !rFileExists(CERT_DIR "/deepchain.crt")) {
        tinfo("Skipped: No deep8 or deepchain test certificates");
        return;
    }
    ttrue(tryChain("deep8"), "A chain with ME_R_TLS_MAX_DEPTH intermediates must be accepted");
    tfalse(tryChain("deepchain"), "A chain with more than ME_R_TLS_MAX_DEPTH intermediates must be refused");
}

static void fiberMain(void *arg)
{
    (void) arg;
    testDepthBoundary();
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
    return 0;
}
#endif

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
