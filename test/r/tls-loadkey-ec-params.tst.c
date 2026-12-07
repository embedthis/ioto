/*
    tls-loadkey-ec-params.tst.c - An EC PARAMETERS block ahead of a private key is skipped without losing key bytes

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23081
#include "tls-common.h"

#if ME_COM_SSL && ME_COM_OPENSSL && ME_UNIX_LIKE

#define DIR    ".test/ecparams"
#define PARAMS "-----BEGIN EC PARAMETERS-----\nBggqhkjOPQMBBw==\n-----END EC PARAMETERS-----"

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

//  Write the key file as prefix + key and return the config result
static int configWithPrefix(cchar *prefix, cchar *key, cchar *name)
{
    char *data, *path;
    int  rc;

    data = sjoin(prefix, key, NULL);
    path = sfmt("%s/%s", DIR, name);
    rWriteFile(path, data, slen(data), 0600);
    rc = configWith(DIR "/cert.pem", path);
    rFree(path);
    rFree(data);
    return rc;
}

static void testParamsBlock(void)
{
    char *key;

    if (system("mkdir -p " DIR " && openssl ecparam -name prime256v1 -genkey -noout -out " DIR "/key.pem "
               "&& openssl req -new -x509 -key " DIR "/key.pem -out " DIR "/cert.pem -days 30 -subj /CN=localhost "
               ">/dev/null 2>&1") != 0) {
        tinfo("Skipped: openssl command unavailable");
        return;
    }
    key = rReadFile(DIR "/key.pem", NULL);

    //  Normal layout: parameters, newline, key
    teqi(configWithPrefix(PARAMS "\n", key, "nl.pem"), 0);

    //  No newline after the marker: the first key byte must not be skipped
    teqi(configWithPrefix(PARAMS, key, "nonl.pem"), 0);

    //  CRLF line endings
    teqi(configWithPrefix("-----BEGIN EC PARAMETERS-----\r\nBggqhkjOPQMBBw==\r\n-----END EC PARAMETERS-----\r\n", key,
                          "crlf.pem"), 0);
    rFree(key);
}

static void testMarkerEndsFile(void)
{
    if (!rFileExists(DIR "/cert.pem")) {
        return;
    }
    //  The marker is the last byte of the file: no key, and no read past the buffer
    ttrue(configWithPrefix(PARAMS, "", "eof.pem") < 0, "A key file holding only EC parameters must be refused");
}

static void fiberMain(void *arg)
{
    (void) arg;
    testParamsBlock();
    testMarkerEndsFile();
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
