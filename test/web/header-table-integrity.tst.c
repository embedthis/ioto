/*
    header-table-integrity.tst.c - webParseHeadersBlock must reject a header block it cannot tokenize, and
    must leave the header table exactly as received.

    Covers a block starting with NUL, and Authorization parsing that must not split the header table.
 */
#include    "test.h"

static Web *allocWeb(WebHost *host, cchar *block, size_t len)
{
    Web *web;

    web = rAllocType(Web);
    web->host = host;
    web->rxLen = -1;
    web->rxRemaining = WEB_UNLIMITED;
    web->rxHeaders = rAllocBuf(len + 1);
    rPutBlockToBuf(web->rxHeaders, block, len);
    rAddNullToBuf(web->rxHeaders);
    return web;
}

static void freeWeb(Web *web)
{
#if ME_WEB_HTTP_AUTH
    rFree(web->authType);
    rFree(web->authDetails);
#endif
    rFree(web->error);
    rFreeBuf(web->rxHeaders);
    rFree(web);
}

static void testLeadingNulRejected(void)
{
    WebHost host = {0};
    Web     *web;
    static cchar block[] = "\0Transfer-Encoding: chunked\r\nHost: a\r\n";

    host.maxBody = 1024;
    web = allocWeb(&host, block, sizeof(block) - 1);
    tfalse(webParseHeadersBlock(web, rGetBufStart(web->rxHeaders), rGetBufLength(web->rxHeaders), 0));
    freeWeb(web);
}

static void testAuthorizationLeavesTableIntact(void)
{
    WebHost host = {0};
    Web     *web;
    cchar   *key, *value;
    int     count;
    static cchar block[] = "Authorization: Bearer host\r\nHost: real.example\r\n";

    host.maxBody = 1024;
    web = allocWeb(&host, block, sizeof(block) - 1);
    ttrue(webParseHeadersBlock(web, rGetBufStart(web->rxHeaders), rGetBufLength(web->rxHeaders), 0));
#if ME_WEB_HTTP_AUTH
    tmatch(web->authType, "Bearer");
    tmatch(web->authDetails, "host");
#endif
    tmatch(webGetHeader(web, "authorization"), "Bearer host");
    tmatch(webGetHeader(web, "host"), "real.example");
    key = value = 0;
    for (count = 0; webGetNextHeader(web, &key, &value); count++) {}
    teqi(count, 2);
    freeWeb(web);
}

int main(void)
{
    rInit(0, 0);
    testLeadingNulRejected();
    testAuthorizationLeavesTableIntact();
    rTerm();
    return 0;
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
