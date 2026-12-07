/*
    tls-ffdhe-groups.tst.c - A listener must not agree a large finite field key exchange group

    In TLS 1.3 the client chooses the key exchange group in its key share. The MbedTLS preset list and the OpenSSL
    3.0 defaults include the RFC 7919 groups up to ffdhe8192, which costs the single-threaded server about half a
    second of CPU per ClientHello. A client that offers only ffdhe8192 must be refused; one that offers X25519 must
    succeed. The client runs in a thread with the backend's own API, since the R socket API cannot choose a group.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define TLS_PORT 23180
#include "tls-common.h"

#if ME_COM_SSL

#if ME_COM_OPENSSL
    #include <openssl/ssl.h>
#else
    #include "mbedtls/ssl.h"
    #include "mbedtls/net_sockets.h"
    #include "mbedtls/ctr_drbg.h"
#endif

typedef struct Probe {
    cchar *group;
    int   ok;
} Probe;

/************************************ Code ************************************/

static int dial(void)
{
    struct sockaddr_in sa;
    int                fd;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    memset(&sa, 0, sizeof(sa));
    sa.sin_family = AF_INET;
    sa.sin_port = htons((uint16_t) listenPort);
    sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd, (struct sockaddr*) &sa, sizeof(sa)) < 0) {
        closesocket(fd);
        return -1;
    }
    return fd;
}

static void *handshakeWith(Probe *probe)
{
    int fd;

    probe->ok = 0;
    if ((fd = dial()) < 0) {
        return 0;
    }
#if ME_COM_OPENSSL
    SSL_CTX *ctx = SSL_CTX_new(TLS_client_method());
    SSL     *ssl;
    SSL_CTX_set_min_proto_version(ctx, TLS1_3_VERSION);
    SSL_CTX_set_verify(ctx, SSL_VERIFY_NONE, NULL);
    if (SSL_CTX_set1_groups_list(ctx, probe->group) == 1) {
        ssl = SSL_new(ctx);
        SSL_set_fd(ssl, fd);
        probe->ok = SSL_connect(ssl) == 1;
        SSL_free(ssl);
    }
    SSL_CTX_free(ctx);
#else
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config  conf;
    mbedtls_net_context net;
    uint16_t            groups[2];

    groups[0] = smatch(probe->group, "ffdhe8192") ? MBEDTLS_SSL_IANA_TLS_GROUP_FFDHE8192 :
                MBEDTLS_SSL_IANA_TLS_GROUP_X25519;
    groups[1] = MBEDTLS_SSL_IANA_TLS_GROUP_NONE;
    mbedtls_ssl_init(&ssl);
    mbedtls_ssl_config_init(&conf);
    mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    mbedtls_ssl_conf_min_tls_version(&conf, MBEDTLS_SSL_VERSION_TLS1_3);
    mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_NONE);
    mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, rGetTlsRng());
    mbedtls_ssl_conf_groups(&conf, groups);
    mbedtls_ssl_setup(&ssl, &conf);
    net.fd = fd;
    mbedtls_ssl_set_bio(&ssl, &net, mbedtls_net_send, mbedtls_net_recv, NULL);
    probe->ok = mbedtls_ssl_handshake(&ssl) == 0;
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
#endif
    closesocket(fd);
    return 0;
}

static void testGroups(void)
{
    Probe probe;

    if (!startServer("valid")) {
        tinfo("Skipped: No valid test certificate");
        return;
    }
    probe.group = "X25519";
    rSpawnThread((RThreadProc) handshakeWith, &probe);
    ttrue(probe.ok, "A TLS 1.3 client offering X25519 must be served");

    probe.group = "ffdhe8192";
    rSpawnThread((RThreadProc) handshakeWith, &probe);
    ttrue(!probe.ok, "A TLS 1.3 client offering only ffdhe8192 must be refused");
    stopServer();
}

static void fiberMain(void *arg)
{
    (void) arg;
    testGroups();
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
