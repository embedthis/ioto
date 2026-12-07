/*
    cron-range.tst.c - cronUntil rejects a spec with a field out of range

    Build cron.c directly so the test also runs without MQTT or update services.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#define SERVICES_CRON 1
#include "testme.h"
#include "../../src/cron.c"

/************************************ Code ************************************/

static void testRange(void)
{
    tltll(cronUntil("* * * 13 *", 0), 0LL, "Month 13");
    tltll(cronUntil("* * * 200 *", 0), 0LL, "Month 200");
    tltll(cronUntil("* * * 1-13 *", 0), 0LL, "Month range end 13");
    tltll(cronUntil("60 * * * *", 0), 0LL, "Minute 60");
    tltll(cronUntil("* 24 * * *", 0), 0LL, "Hour 24");
    tltll(cronUntil("* * 32 * *", 0), 0LL, "Day 32");
    tltll(cronUntil("* * 0 * *", 0), 0LL, "Day 0");
    tltll(cronUntil("* * * * 7", 0), 0LL, "Weekday 7");
    tltll(cronUntil("* * * 99999999999 *", 0), 0LL, "Month overflow");

    tltll(cronUntil("* * * x *", 0), 0LL, "Non-numeric month");
    tltll(cronUntil("* * * 1, *", 0), 0LL, "Trailing comma");
    tltll(cronUntil("* * * 1- *", 0), 0LL, "Open range");
    tltll(cronUntil("* * *", 0), 0LL, "Missing fields");

    tgtell(cronUntil("* * * * *", 0), 0LL);
    tgtell(cronUntil("0 0 1 12 *", 0), 0LL);
    tgtell(cronUntil("0-5,30 9-17 1-31 1-12 0-6", 0), 0LL);
    tgtell(cronUntil("workhours", 0), 0LL);
    tgtell(cronUntil("night", 0), 0LL);
    teqll(cronUntil("never", 0), (int64) MAXTIME);
}

int main(void)
{
    rInit(0, 0);
    testRange();
    rTerm();
    return 0;
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
