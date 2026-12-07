/*
    soak.tst.c - A sustained mixed workload through the assembled agent, and what its resource
    use does across it

    Runs the database, web server, url client and unit app actions together as one process to catch
    leaks that reach the OS: descriptors, sessions, journal entries, per-request buffer growth.

    Measures resident set and descriptors (from the stats fixture, not ps), database plus journal size
    and live sessions. It cannot see inside the R allocator, so a pass does not prove the agent leak-free.

    Growth is bounded by ratio, not zero: caches, the session table, the journal and the allocator
    high-water mark all grow then plateau. Raw figures are printed every run.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "../utils/scenario.h"

/*
    The suite builds the agent with the same sanitizer flags. ASan quarantines freed memory, so resident size
    is not a measure of leaks there.
 */
#if defined(__has_feature)
    #if __has_feature(address_sanitizer)
        #define TEST_ASAN 1
    #endif
#endif
#if defined(__SANITIZE_ADDRESS__)
    #define TEST_ASAN 1
#endif

/*********************************** Locals ***********************************/

/*
    Seconds of workload per depth. Depth 0 is a harness smoke test; real soaks are depth 3 and above.
 */
static const int SECONDS[] = { 3, 10, 30, 60, 120, 240, 480, 900, 1800, 3600 };

/*
    Allowed resident memory growth. Generous because caches and the allocator high-water mark settle
    high; a real leak is linear in request count and far exceeds this.
 */
#define RSS_GROWTH_LIMIT 1.6

//  Descriptors must not grow at all beyond a small allowance for pooled connections
#define FD_GROWTH_LIMIT 24

/*
    The database plus its journal may sit anywhere below the checkpoint size at either sample,
    so the allowance is twice database.maxJournalSize (50k).
 */
#define DB_GROWTH_LIMIT (100 * 1024)

//  web.limits.sessions. Every round logs out, so the table stays flat.
#define SESSION_LIMIT 20

/*
    The rejected login costs a full password check. Issuing it every round would weigh the round
    toward bcrypt, so it runs every REJECT_EVERY rounds.
 */
#define REJECT_EVERY 10

#define UPLOAD_FILE "state/site/size/10K.txt"

typedef struct Sample {
    int64 rssKb;
    int   fds;
    int   sessions;
    int64 dbBytes;
} Sample;

typedef struct Arm {
    cchar *name;
    bool  (*run)(void);
    int   failures;
} Arm;

static bool wsEchoed;

/************************************ Code ************************************/

static bool sample(Sample *s)
{
    Stats stats;

    if (!getStats(&stats)) {
        return 0;
    }
    s->rssKb = stats.rssKb;
    s->fds = stats.fds;
    s->sessions = stats.sessions;
    s->dbBytes = fileSize("state/db/device.db") + fileSize("state/db/device.db.jnl");
    return 1;
}

static void show(cchar *label, Sample *s)
{
    tinfo("  %-8s rss %.1f MB, %d descriptors, %d sessions, db %lld bytes", label, s->rssKb / 1024.0, s->fds,
          s->sessions, (long long) s->dbBytes);
}

/*
    A document must arrive whole. The byte count is compared with the file on disk, so a
    response that is truncated after its headers still fails.
 */
static bool fetchDocument(cchar *base, cchar *path, cchar *file)
{
    char  url[256];
    int64 bytes;
    int   status;

    bytes = fetchBytes(SFMT(url, "%s%s", base, path), &status);
    if (status != 200 || bytes != fileSize(file)) {
        tinfo("  GET %s answered %d with %lld of %lld bytes", url, status, (long long) bytes, (long long) fileSize(file));
        return 0;
    }
    return 1;
}

static bool armStatic(void)
{
    return fetchDocument(HTTP, "/index.html", "state/site/index.html");
}

static bool armLarge(void)
{
    return fetchDocument(HTTP, "/size/1M.txt", "state/site/size/1M.txt");
}

static bool armAction(void)
{
    char url[256];

    return expect("GET", SFMT(url, "%s/api/public/stats", HTTP), NULL, 0, NULL, 200);
}

/*
    Log in, make an authorized request, log out. The logout keeps the session table flat.
 */
static bool armLogin(void)
{
    Url   *up;
    cchar *body;
    char  url[256], *cookie, *header;
    bool  ok;

    if ((cookie = login("guest", FIXTURE_PASSWORD)) == 0) {
        tinfo("  login as guest did not establish a session");
        return 0;
    }
    header = cookieHeader(cookie);
    up = urlAlloc(0);
    ok = urlFetch(up, "GET", SFMT(url, "%s/api/user/whoami", HTTP), NULL, 0, "%s", header) == 200;
    body = urlGetResponse(up);
    ok = ok && body && scontains(body, "\"username\":\"guest\"") != 0;
    urlFree(up);
    if (!ok) {
        tinfo("  the session did not authenticate /api/user/whoami");
    }
    ok = expect("POST", SFMT(url, "%s/api/user/logout", HTTP), NULL, 0, header, 302) && ok;
    rFree(header);
    rFree(cookie);
    return ok;
}

static bool armReject(void)
{
    char  url[256];
    cchar *body = "username=guest&password=wrong";

    return expect("POST", SFMT(url, "%s/api/public/login", HTTP), body, slen(body),
                  "Content-Type: application/x-www-form-urlencoded\r\n", 401);
}

static bool armChurn(void)
{
    Url   *up;
    cchar *body;
    char  url[256];
    bool  ok;

    up = urlAlloc(0);
    ok = urlFetch(up, "GET", SFMT(url, "%s/api/public/churn", HTTP), NULL, 0, NULL) == 200;
    body = urlGetResponse(up);
    ok = ok && jsonNumber(body, "count") > 0;
    urlFree(up);
    return ok;
}

/*
    A multipart upload through the filter. The filter stages a temp file per part and removes it
    when the request completes, so a staging path that leaks shows up as descriptor growth.
 */
static bool armUpload(void)
{
    Url   *up;
    RList *files;
    RHash *forms;
    cchar *body;
    char  url[256];
    bool  ok;

    files = rAllocList(0, 0);
    rAddItem(files, UPLOAD_FILE);
    forms = rAllocHash(0, 0);
    rAddName(forms, "arm", "upload", 0);

    up = urlAlloc(0);
    ok = urlStart(up, "POST", SFMT(url, "%s/api/public/upload", HTTP)) == 0 && urlUpload(up, files, forms, NULL) == 0 &&
         urlFinalize(up) == 0 && urlGetStatus(up) == 200;
    body = urlGetResponse(up);
    ok = ok && body && scontains(body, "FILE ") != 0 && scontains(body, "VAR arm=upload") != 0;
    if (!ok) {
        tinfo("  upload answered %d", urlGetStatus(up));
    }
    urlFree(up);
    rFree(forms);
    rFree(files);
    return ok;
}

static void wsEvent(WebSocket *ws, int event, cchar *data, size_t len, void *arg)
{
    if (event == WS_EVENT_OPEN) {
        webSocketSend(ws, "soak");
    } else if (event == WS_EVENT_MESSAGE) {
        wsEchoed = (len == 4 && sncmp(data, "soak", 4) == 0);
        webSocketSendClose(ws, WS_STATUS_OK, "done");
    }
}

static bool armWebSocket(void)
{
    char url[256];

    wsEchoed = 0;
    if (urlWebSocket(SFMT(url, "ws%s/api/public/echo", &HTTP[4]), wsEvent, NULL, NULL) < 0) {
        tinfo("  WebSocket upgrade to /api/public/echo failed");
        return 0;
    }
    return wsEchoed;
}

static bool armTls(void)
{
    return fetchDocument(HTTPS, "/index.html", "state/site/index.html");
}

static bool armRedirect(void)
{
    char url[256];

    return expect("GET", SFMT(url, "%s/old", HTTP), NULL, 0, NULL, 302);
}

static bool armNotFound(void)
{
    char url[256];

    return expect("GET", SFMT(url, "%s/no-such-page.html", HTTP), NULL, 0, NULL, 404);
}

/*
    The mix. Each arm reaches a different subsystem: files, large bodies, actions, login and sessions,
    rejected logins, database writes, uploads, WebSockets, TLS, redirects and errors.
 */
static Arm arms[] = {
    { "static", armStatic, 0 },
    { "large", armLarge, 0 },
    { "action", armAction, 0 },
    { "login", armLogin, 0 },
    { "reject", armReject, 0 },
    { "churn", armChurn, 0 },
    { "upload", armUpload, 0 },
    { "websocket", armWebSocket, 0 },
    { "tls", armTls, 0 },
    { "redirect", armRedirect, 0 },
    { "notfound", armNotFound, 0 },
    { NULL, NULL, 0 },
};

static void soak(void)
{
    Sample before, after;
    Ticks  started, duration;
    double rssRatio;
    int    depth, i, rounds, issued, failed, fdGrowth;
    int64  dbGrowth;

    depth = tdepth();
    if (depth < 0) {
        depth = 0;
    } else if (depth > 9) {
        depth = 9;
    }
    duration = SECONDS[depth] * TPS;

    /*
        Skip if the platform cannot be measured, rather than assert on zeros.
     */
    if (!sample(&before)) {
        tskip("soak skipped: the agent's /api/public/stats fixture did not answer");
        return;
    }
    if (before.rssKb <= 0) {
        tskip("soak skipped: this platform cannot report the agent's resident set");
        return;
    }

    /*
        Warm up before the baseline so filling caches and tables is not counted as growth
     */
    for (i = 0; i < 20; i++) {
        armStatic();
        armLarge();
        armChurn();
        armLogin();
    }
    if (!sample(&before)) {
        tfail("cannot sample the agent after warm-up");
        return;
    }
    show("start", &before);

    rounds = issued = failed = 0;
    started = rGetTicks();

    while (rGetTicks() - started < duration) {
        for (i = 0; arms[i].name; i++) {
            if (arms[i].run == armReject && (rounds % REJECT_EVERY) != 0) {
                continue;
            }
            issued++;
            if (!arms[i].run()) {
                arms[i].failures++;
                failed++;
            }
        }
        rounds++;
    }

    if (!sample(&after)) {
        tfail("cannot sample the agent after the soak");
        return;
    }
    show("end", &after);
    tinfo("  %d rounds, %d requests, %d failed, over %.1fs at depth %d", rounds, issued, failed,
          (rGetTicks() - started) / (double) TPS, tdepth());

    /*
        Every request answered. Per-arm figures identify the failing subsystem.
     */
    if (failed) {
        tinfo("soak: %d of %d requests did not answer as expected", failed, issued);
        for (i = 0; arms[i].name; i++) {
            if (arms[i].failures) {
                tinfo("soak:   %-10s %d failed", arms[i].name, arms[i].failures);
            }
        }
    }
    ttrue(failed == 0);
    ttrue(issued > 0);

    //  Reported before asserted, so a failing run leaves the numbers
    rssRatio = after.rssKb / (double) before.rssKb;
    fdGrowth = after.fds - before.fds;
    dbGrowth = after.dbBytes - before.dbBytes;
    tinfo("  rss x%.2f, descriptors %+d, db %+lld bytes, sessions %d", rssRatio, fdGrowth, (long long) dbGrowth,
          after.sessions);

#if TEST_ASAN
    tinfo("  resident memory bound not applied under AddressSanitizer");
#else
    if (rssRatio > RSS_GROWTH_LIMIT) {
        tinfo("soak: resident memory grew %.2fx over %d requests (%lld KB to %lld KB)", rssRatio, issued,
              (long long) before.rssKb, (long long) after.rssKb);
    }
    ttrue(rssRatio <= RSS_GROWTH_LIMIT);
#endif

    if (after.fds > 0) {
        if (fdGrowth > FD_GROWTH_LIMIT) {
            tinfo("soak: open descriptors grew by %d over %d requests", fdGrowth, issued);
        }
        ttrue(fdGrowth <= FD_GROWTH_LIMIT);
    } else {
        tinfo("  descriptors not reported on this platform");
    }

    if (dbGrowth > DB_GROWTH_LIMIT) {
        tinfo("soak: database plus journal grew by %lld bytes over %d requests", (long long) dbGrowth, issued);
    }
    ttrue(dbGrowth <= DB_GROWTH_LIMIT);

    if (after.sessions > SESSION_LIMIT) {
        tinfo("soak: %d live sessions exceeds the configured limit of %d", after.sessions, SESSION_LIMIT);
    }
    ttrue(after.sessions <= SESSION_LIMIT);

    /*
        The agent still serves: a wedged event loop would satisfy every growth bound above.
     */
    ttrue(armStatic());
    ttrue(armChurn());
    ttrue(armLogin());
    ttrue(armWebSocket());
}

static void fiberMain(void *data)
{
    if (scenarioSetup()) {
        soak();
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
