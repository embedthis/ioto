/*
    session-evict-fairness.tst.c - Anonymous session eviction is fair to clients

    A burst of anonymous sessions from one client displaces that client's own sessions, not another's.
    The loopback peer is a configured proxy, so each simulated client is named by X-Forwarded-For.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define PORT 4922

#define CONFIG                                                                      \
    "{web: {documents: './site', listen: [], proxies: ['127.0.0.1'],"               \
    " limits: {sessions: 6, userSessions: 2}, timeouts: {session: '30mins'},"       \
    " auth: {roles: {public: [], user: ['view'], admin: ['user', 'edit']}},"        \
    " routes: [{}]}}"

static RSocket *peer;
static int     clientFd;

/************************************ Code ************************************/

/*
    One accepted loopback connection whose peer is 127.0.0.1. Shared by every Web; never freed per Web.
 */
static RSocket *openPeer(void)
{
    struct sockaddr_in addr;
    RSocket            *sp;
    int                lfd, cfd, afd, on;

    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    on = 1;
    if ((lfd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        return 0;
    }
    setsockopt(lfd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
    if (bind(lfd, (struct sockaddr*) &addr, sizeof(addr)) < 0 || listen(lfd, 1) < 0) {
        closesocket(lfd);
        return 0;
    }
    if ((cfd = socket(AF_INET, SOCK_STREAM, 0)) < 0) {
        closesocket(lfd);
        return 0;
    }
    if (connect(cfd, (struct sockaddr*) &addr, sizeof(addr)) < 0 || (afd = accept(lfd, 0, 0)) < 0) {
        closesocket(cfd);
        closesocket(lfd);
        return 0;
    }
    closesocket(lfd);
    clientFd = cfd;
    sp = rAllocSocket();
    sp->fd = afd;
    return sp;
}

static Web *allocTestWeb(WebHost *host, cchar *sessionId, cchar *ip)
{
    Web *web;

    web = rAllocType(Web);
    web->host = host;
    web->txHeaders = rAllocHash(16, R_DYNAMIC_VALUE);
    web->rxHeaders = rAllocBuf(64);
    //  Header storage is "name\0value\0"
    rPutStringToBuf(web->rxHeaders, "X-Forwarded-For");
    rPutCharToBuf(web->rxHeaders, '\0');
    rPutStringToBuf(web->rxHeaders, ip);
    rPutCharToBuf(web->rxHeaders, '\0');
    web->vars = jsonAlloc();
    web->signature = -1;
    web->status = 200;
    web->cookie = sessionId ? sfmt("%s=%s", host->sessionCookie, sessionId) : 0;
    web->sock = peer;
    return web;
}

static void freeTestWeb(Web *web)
{
    webFreeRetiredSessions(web);
    rFreeHash(web->txHeaders);
    rFreeBuf(web->rxHeaders);
    jsonFree(web->vars);
    rFree(web->cookie);
    rFree(web->sessionId);
    rFree(web->securityToken);
    rFree(web->username);
    rFree(web->role);
    rFree(web->error);
    rFree(web);
}

/*
    A cookieless GET on an xsrf route: returns the minted session id and its token.
 */
static char *xsrfGet(WebHost *host, cchar *ip, char **token)
{
    Web  *web;
    char *id;

    web = allocTestWeb(host, NULL, ip);
    id = 0;
    if (webAddSecurityToken(web, 0) == 0) {
        id = sclone(web->sessionId);
        if (token) {
            *token = sclone(web->securityToken);
        }
    }
    freeTestWeb(web);
    return id;
}

static bool xsrfPost(WebHost *host, cchar *ip, cchar *id, cchar *token)
{
    Web  *web;
    bool ok;

    web = allocTestWeb(host, id, ip);
    jsonSet(web->vars, 0, WEB_XSRF_PARAM, token, JSON_STRING);
    ok = webCheckSecurityToken(web);
    freeTestWeb(web);
    return ok;
}

static void testAnonymousFloodDisplacesOwn(WebHost *host)
{
    char *id, *token, client[ME_MAX_IP];
    Web  *web;
    int  i;

    web = allocTestWeb(host, NULL, "192.168.1.10");
    ttrue(webGetClientAddress(web, client, sizeof(client)) && smatch(client, "192.168.1.10"),
          "Control: the simulated client address is resolved through the trusted loopback proxy");
    freeTestWeb(web);

    token = 0;
    id = xsrfGet(host, "192.168.1.10", &token);
    tnotnull(id);
    tnotnull(token);
    ttrue(xsrfPost(host, "192.168.1.10", id, token), "Control: token accepted before the flood");

    //  Another client floods the table with cookieless XSRF GETs. Sleeps keep the LRU order exact.
    for (i = 0; i < 20; i++) {
        rSleep(2);
        rFree(xsrfGet(host, "192.168.1.66", 0));
    }
    tnotnull(rLookupName(host->sessions, id), "An anonymous flood must not evict another client's session");
    ttrue(xsrfPost(host, "192.168.1.10", id, token),
          "A token fetched before another client's flood must still be accepted");
    rFree(id);
    rFree(token);
}

/*
    When no client holds more than one anonymous session, the least recently used one yields.
 */
static void testDistinctClientsEvictLru(WebHost *host)
{
    char *oldest, *ip;
    int  i;

    oldest = xsrfGet(host, "10.0.0.1", 0);
    tnotnull(oldest);
    for (i = 2; i <= 7; i++) {
        rSleep(2);
        ip = sfmt("10.0.0.%d", i);
        rFree(xsrfGet(host, ip, 0));
        rFree(ip);
    }
    tnull(rLookupName(host->sessions, oldest), "The least recently used single-session client yields first");
    teqi(rGetHashLength(host->sessions), 6);
    rFree(oldest);
}

static void fiberMain(void *arg)
{
    WebHost *host;
    Json    *config;

    webInit();
    config = jsonParse(CONFIG, 0);
    tnotnull(config);
    peer = openPeer();
    tnotnull(peer, "Cannot open the loopback peer");
    if (peer && config && (host = webAllocHost(config, 0)) != 0) {
        testAnonymousFloodDisplacesOwn(host);
        webFreeHost(host);
    }
    if (peer && config && (host = webAllocHost(config, 0)) != 0) {
        testDistinctClientsEvictLru(host);
        webFreeHost(host);
    }
    jsonFree(config);
    rFreeSocket(peer);
    if (clientFd > 0) {
        closesocket(clientFd);
    }
    webTerm();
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
    This is proprietary software and requires a commercial license from the author.
 */
