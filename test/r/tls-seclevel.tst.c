/*
    tls-seclevel.tst.c - A system openssl.cnf cannot lower the TLS security level below the R minimum

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23082
#include "tls-common.h"

#if ME_COM_SSL && ME_COM_OPENSSL && ME_UNIX_LIKE

#define DIR ".test/seclevel"

/************************************ Code ************************************/

static int configWith(cchar *cert, cchar *key)
{
    RSocket *sp;
    int     rc;

    sp = rAllocSocket();
    rSetSocketCerts(sp, NULL, key, cert, NULL);
    rc = rConfigTls(sp->tls, 1);
    rFreeSocket(sp);
    return rc;
}

//  A 1024 bit RSA certificate is below security level 2. A level 0 openssl.cnf would admit it.
static void testWeakCertRefused(void)
{
    if (system("openssl req -new -x509 -newkey rsa:1024 -nodes -sha256 -keyout " DIR "/weak.key -out " DIR "/weak.crt "
               "-days 30 -subj /CN=localhost >/dev/null 2>&1") != 0) {
        tinfo("Skipped: openssl command cannot make a 1024 bit key");
        return;
    }
    ttrue(configWith(DIR "/weak.crt", DIR "/weak.key") < 0,
          "A 1024 bit RSA certificate must be refused although openssl.cnf sets security level 0");
}

static void testStrongCertAccepted(void)
{
    if (!rFileExists(CERT_DIR "/valid.crt") || !rFileExists(CERT_DIR "/valid.key")) {
        tinfo("Skipped: No test certificates");
        return;
    }
    teqi(configWith(CERT_DIR "/valid.crt", CERT_DIR "/valid.key"), 0);
}

static void fiberMain(void *arg)
{
    (void) arg;
    testWeakCertRefused();
    testStrongCertAccepted();
    rStop();
}

int main(void)
{
    cchar *conf = "openssl_conf = d\n[d]\nssl_conf = s\n[s]\nsystem_default = sd\n[sd]\n"
                  "CipherString = DEFAULT@SECLEVEL=0\n";

    if (system("mkdir -p " DIR) != 0 || rWriteFile(DIR "/weak.cnf", conf, slen(conf), 0600) < 0) {
        return 0;
    }
    //  OpenSSL reads the configuration on first use, so it must be named before the runtime starts
    setenv("OPENSSL_CONF", DIR "/weak.cnf", 1);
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
