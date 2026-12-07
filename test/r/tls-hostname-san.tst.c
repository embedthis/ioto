/*
    tls-hostname-san.tst.c - A DNS host name is matched against subjectAltName only, on every backend and version

    RFC 9525 §6.2.1 excludes the subject CN, including on TLS backends that support CN fallback.

    Fixtures (signed by the test CA): cnonly has CN=localhost and no SAN; cnipsan has CN=localhost and only
    an iPAddress SAN. Both are made by prep.sh.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23190
#include "tls-common.h"

#if ME_COM_SSL

static int failures;

/************************************ Code ************************************/

static void expect(cchar *name, cchar *host, bool accept, cchar *why)
{
    RSocket *sp;
    bool    ok;

    if (!startServer(name)) {
        tinfo("Skipped: No %s test certificate", name);
        return;
    }
    sp = rAllocSocket();
    rSetSocketCerts(sp, CA_CERT, NULL, NULL, NULL);
    rSetSocketVerify(sp, 1, 1);
    ok = connectOnce(sp, host);
    tinfo("%s as %s: %s %s", name, host, ok ? "accepted" : "refused", rGetSocketError(sp));
    if (ok != accept) {
        tinfo("FAIL: %s", why);
        failures++;
    }
    rFreeSocket(sp);
    stopServer();
}

static void fiberMain(void *arg)
{
    (void) arg;
    expect("valid", "localhost", 1, "A dNSName SAN matching the host is accepted");
    expect("cnonly", "localhost", 0, "A certificate naming the host only in its CN must be refused");
    expect("cnipsan", "localhost", 0, "A certificate with an IP SAN and the host only in its CN must be refused");
    expect("cnipsan", "127.0.0.1", 1, "An iPAddress SAN matching an IP literal is accepted");
    ttrue(failures == 0, "Host names must come from subjectAltName only: %d case(s) differ", failures);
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
