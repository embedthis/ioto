/*
    tls-config-retry.tst.c - A failed TLS configuration is rebuilt on the next connect

    The first connect fails because the CA file cannot be parsed. The file is then made valid and the same socket
    connects again without calling any setter. The second connect must load the corrected file, complete a verified
    handshake, and must not report the first attempt's error.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23090
#include "tls-common.h"

#if ME_COM_SSL

#define RETRY_CA CERT_DIR "/retry-ca.crt"

/************************************ Code ************************************/

static void testConfigFailureIsRetried(void)
{
    RSocket *sp;
    char    *ca;
    int     rc;

    if (!startServer("valid")) {
        tinfo("Skipped: No valid test certificate");
        return;
    }
    rWriteFile(RETRY_CA, "-----BEGIN CERTIFICATE-----\nAAAA\n-----END CERTIFICATE-----\n", 54, 0600);

    sp = rAllocSocket();
    rSetSocketCerts(sp, RETRY_CA, NULL, NULL, NULL);
    rSetSocketVerify(sp, 1, 1);

    rc = rConnectSocket(sp, TEST_HOST, listenPort, rGetTicks() + 5 * TPS);
    ttrue(rc < 0, "A CA file that cannot be parsed must fail the connect");
    ttrue(*rGetSocketError(sp) != '\0', "A failed configuration must report an error");
    rResetSocket(sp);

    //  The condition clears: the CA file becomes valid. No setter is called.
    ca = rReadFile(CA_CERT, NULL);
    rWriteFile(RETRY_CA, ca, slen(ca), 0600);
    rFree(ca);

    rc = rConnectSocket(sp, TEST_HOST, listenPort, rGetTicks() + 5 * TPS);
    ttrue(rc == 0, "The next connect must rebuild the TLS configuration, got %d: %s", rc, rGetSocketError(sp));
    ttrue(*rGetSocketError(sp) == '\0', "A successful connect must not report the previous error: \"%s\"",
          rGetSocketError(sp));
    rFreeSocket(sp);
    unlink(RETRY_CA);
    stopServer();
}

static void testStaleErrorClearedOnConnect(void)
{
    RSocket *sp;
    int     rc;

    if (!startServer("valid")) {
        tinfo("Skipped: No valid test certificate");
        return;
    }
    sp = rAllocSocket();
    rSetSocketCerts(sp, CA_CERT, NULL, NULL, NULL);
    rSetSocketVerify(sp, 1, 1);
    rSetSocketError(sp, "stale error from an earlier attempt");

    rc = rConnectSocket(sp, TEST_HOST, listenPort, rGetTicks() + 5 * TPS);
    ttrue(rc == 0, "Connect should succeed, got %d: %s", rc, rGetSocketError(sp));
    ttrue(*rGetSocketError(sp) == '\0', "A new connect must clear the previous error: \"%s\"", rGetSocketError(sp));
    rFreeSocket(sp);
    stopServer();
}

static void fiberMain(void *arg)
{
    (void) arg;
    testConfigFailureIsRetried();
    testStaleErrorClearedOnConnect();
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
