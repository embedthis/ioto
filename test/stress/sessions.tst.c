/*
    sessions.tst.c - Logins past the per-user and session table limits, and what the table does about them

    Every login is a fresh session that is never released. One account holds at most userSessions,
    evicting its own oldest. Two accounts fill the table, which must then refuse a third account rather
    than evict an authenticated session, and one logout must make room for exactly one more.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "../utils/scenario.h"

/*********************************** Locals ***********************************/

//  Logins per account per depth. All exceed the per-user limit; the higher depths many times over.
static const int COUNTS[] = { 25, 40, 60, 100, 200, 400, 800, 1600, 3200, 6400 };

//  web.limits.sessions and web.limits.userSessions in utils/agent/web.json5
#define SESSION_LIMIT      20
#define USER_SESSION_LIMIT 10

/************************************ Code ************************************/
/*
    Log in count times as username and return how many were accepted. The first and last session
    cookies are returned for the caller to free, and *peak raised to the most sessions seen live.
 */
static int loginMany(cchar *username, int count, char **first, char **last, int *peak)
{
    Stats stats;
    char  *cookie;
    int   i, accepted;

    *first = *last = NULL;
    for (i = 0, accepted = 0; i < count; i++) {
        if ((cookie = login(username, FIXTURE_PASSWORD)) != 0) {
            accepted++;
            if (!*first) {
                *first = cookie;
            } else {
                rFree(*last);
                *last = cookie;
            }
        }
        if ((i % 10) == 9 && getStats(&stats) && stats.sessions > *peak) {
            *peak = stats.sessions;
        }
    }
    if (getStats(&stats) && stats.sessions > *peak) {
        *peak = stats.sessions;
    }
    tinfo("  %s: %d of %d logins accepted, peak %d sessions", username, accepted, count, *peak);
    return accepted;
}

/*
    The status of an authenticated request presenting the cookie
 */
static int whoami(cchar *cookie)
{
    char *header, url[256];
    int  status;

    header = cookieHeader(cookie);
    status = request("GET", SFMT(url, "%s/api/user/whoami", HTTP), NULL, 0, header);
    rFree(header);
    return status;
}

static void testSessionLimits(void)
{
    Stats stats;
    char  *first, *last, *adminFirst, *adminLast, *superFirst, *superLast, *cookie, *header, url[256];
    int   depth, count, baseline, peak, accepted;

    depth = tdepth();
    depth = depth < 0 ? 0 : (depth > 9 ? 9 : depth);
    count = COUNTS[depth];

    ttrue(getStats(&stats));
    baseline = stats.sessions;
    tinfo("  %d sessions live before the run, limits %d per user and %d in all, %d logins per user at depth %d",
          baseline, USER_SESSION_LIMIT, SESSION_LIMIT, count, tdepth());
    ttrue(baseline + 2 * USER_SESSION_LIMIT <= SESSION_LIMIT, "The table has room for two accounts' share");

    //  One account: every login succeeds, but it holds only its share and its oldest session is gone
    peak = baseline;
    accepted = loginMany("guest", count, &first, &last, &peak);
    teqi(accepted, count, "An account at its limit is never refused");
    ttrue(peak <= baseline + USER_SESSION_LIMIT, "An account never holds more than its share");
    ttrue(getStats(&stats));
    teqi(stats.sessions, baseline + USER_SESSION_LIMIT, "The account holds exactly its share");
    ttrue(whoami(first) != 200, "The account's oldest session was evicted");
    teqi(whoami(last), 200, "The account's newest session is live");

    //  A second account at its share fills the table
    accepted = loginMany("admin", count, &adminFirst, &adminLast, &peak);
    teqi(accepted, count, "A second account at its limit is never refused");
    ttrue(getStats(&stats));
    teqi(stats.sessions, baseline + 2 * USER_SESSION_LIMIT, "Two accounts hold their shares");

    //  A third account takes only what room is left, then is refused rather than grow the table
    accepted = loginMany("super", count, &superFirst, &superLast, &peak);
    teqi(accepted, SESSION_LIMIT - baseline - 2 * USER_SESSION_LIMIT, "The full table refuses a third account");
    ttrue(peak <= SESSION_LIMIT, "The table never exceeds its limit");
    ttrue(getStats(&stats));
    teqi(stats.sessions, SESSION_LIMIT, "The table is full");

    //  Releasing one session makes room for exactly one more
    header = cookieHeader(last);
    ttrue(expect("POST", SFMT(url, "%s/api/user/logout", HTTP), NULL, 0, header, 302));
    rFree(header);
    ttrue(getStats(&stats));
    teqi(stats.sessions, SESSION_LIMIT - 1);
    cookie = login("super", FIXTURE_PASSWORD);
    ttrue(cookie != NULL, "A logout makes room for one login");
    rFree(cookie);
    ttrue(login("super", FIXTURE_PASSWORD) == NULL, "And for only one");
    ttrue(getStats(&stats));
    teqi(stats.sessions, SESSION_LIMIT);

    rFree(first);
    rFree(last);
    rFree(adminFirst);
    rFree(adminLast);
    rFree(superFirst);
    rFree(superLast);
}

static void fiberMain(void *data)
{
    if (scenarioSetup()) {
        testSessionLimits();
    }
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
