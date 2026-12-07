/*
    tls-crl-chain.tst.c - A revocation list applies to every certificate in the chain on both TLS providers

    A leaf issued by an intermediate whose list is absent from the revoke file cannot be checked and is
    refused. With the intermediate's list present it is accepted. Fixtures from prep.sh: .certs/chain.crt
    (leaf + intermediate), .certs/empty.crl (the test CA's list) and .certs/root-int.crl (the test CA's and
    the intermediate's lists).

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23160
#include "tls-common.h"

#if ME_COM_SSL

/************************************ Code ************************************/

static bool tryChain(cchar *name, cchar *revoke)
{
    RSocket *sp;
    char    path[ME_MAX_FNAME];
    bool    ok;

    if (!startServer(name)) {
        return 0;
    }
    sp = rAllocSocket();
    sfmtbuf(path, sizeof(path), "%s/%s", CERT_DIR, revoke);
    rSetSocketCerts(sp, CA_CERT, NULL, NULL, path);
    rSetSocketVerify(sp, 1, 1);
    ok = connectOnce(sp, TEST_HOST);
    if (!ok) {
        tinfo("%s with %s: %s", name, revoke, rGetSocketError(sp));
    }
    rFreeSocket(sp);
    stopServer();
    return ok;
}

static void testRevocationCoversChain(void)
{
    if (!rFileExists(CERT_DIR "/chain.crt") || !rFileExists(CERT_DIR "/empty.crl") ||
        !rFileExists(CERT_DIR "/root-int.crl")) {
        tinfo("Skipped: No chain, empty.crl or root-int.crl test certificates");
        return;
    }
    ttrue(tryChain("chain", "root-int.crl"), "A chain whose every issuer has a list must be accepted");
    tfalse(tryChain("chain", "empty.crl"), "A leaf whose issuing intermediate has no list must be refused");
}

static void fiberMain(void *arg)
{
    (void) arg;
    testRevocationCoversChain();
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
