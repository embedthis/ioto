/*
    websocket-ping-units.tst.c - web.webSockets.ping is a duration stored in Ticks

    The period is configured in seconds like every other web timeout, but websock adds it to rGetTicks()
    as milliseconds. A value left in seconds pings every 30 ms for '30secs'.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/************************************ Code ************************************/

#if ME_COM_WEBSOCK
static Ticks pingOf(cchar *value)
{
    WebHost *host;
    Json    *config;
    Ticks   period;
    char    text[256];

    sfmtbuf(text, sizeof(text), "{ web: { documents: './site/', webSockets: { ping: '%s' } } }", value);
    config = jsonParse(text, 0);
    if ((host = webAllocHost(config, 0)) == 0) {
        tfail("Cannot allocate host");
        jsonFree(config);
        return -1;
    }
    period = host->webSocketsPingPeriod;
    webFreeHost(host);
    jsonFree(config);
    return period;
}

static void testPingUnits(void)
{
    Ticks period;

    teqll(pingOf("30secs"), 30 * TPS, "ping '30secs' is 30 seconds of Ticks");
    teqll(pingOf("1min"), 60 * TPS, "ping '1min' is 60 seconds of Ticks");
    teqll(pingOf("0"), 0, "ping '0' disables pings");

    period = pingOf("never");
    ttrue(period > (Ticks) 100 * 365 * 86400 * TPS, "ping 'never' does not fire within a century");
    ttrue(period <= MAXINT64 - rGetTicks(), "rGetTicks() + ping 'never' does not overflow");
}
#endif

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
#if ME_COM_WEBSOCK
        testPingUnits();
#else
        tinfo("WebSockets not enabled in build - test skipped");
#endif
    }
    rStop();
}

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
