/*
    auth-timing.tst.c - A failed password check costs the same for unknown and known users

    An unknown username must not be distinguishable by time from a wrong password for a real user,
    whatever format that user's password is stored in. No server is started: webVerifyUserPassword
    is the path HTTP Basic and application logins share.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"
#include    <time.h>

/*********************************** Locals ***********************************/

#define SAMPLES 41
#define BATCH   10

//  password: 'password' under realm 'Test Realm'
#define ALICE_SHA256 "SHA256:11c66702489123a02c7dd0860e47fc4989bb0805ba5835fbbb36f316ec83eb83"
#define RALPH_BF1    "BF1:00128:ErbpOzVtv19JV20U:+i8PT5V/4GiR9Ti6NhoEkVG99dG78GuP"

/************************************ Code ************************************/

#if ME_WEB_HTTP_AUTH

static uint64 nowNs(void)
{
#if ME_WIN_LIKE
    LARGE_INTEGER count, frequency;

    QueryPerformanceCounter(&count);
    QueryPerformanceFrequency(&frequency);
    return (uint64) ((double) count.QuadPart * 1e9 / (double) frequency.QuadPart);
#else
    struct timespec ts;

    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64) ts.tv_sec * 1000000000ULL + (uint64) ts.tv_nsec;
#endif
}

static int compareTimes(const void *a, const void *b)
{
    uint64 x = *(const uint64*) a, y = *(const uint64*) b;

    return x < y ? -1 : x > y;
}

static uint64 medianCheck(WebHost *host, cchar *username)
{
    uint64 samples[SAMPLES], start;
    int    i, j;

    for (i = 0; i < SAMPLES; i++) {
        start = nowNs();
        for (j = 0; j < BATCH; j++) {
            if (webVerifyUserPassword(host, username, "wrong")) {
                tfail("A wrong password verified");
            }
        }
        samples[i] = (nowNs() - start) / BATCH;
    }
    qsort(samples, SAMPLES, sizeof(uint64), compareTimes);
    return samples[SAMPLES / 2];
}

static WebHost *allocHost(Json **config, cchar *users)
{
    char buf[1024];

    *config = jsonParse(SFMT(buf, "{ web: { documents: './site', listen: [], auth: { realm: 'Test Realm', "
                             "roles: { public: [], user: ['view'], admin: ['user'] }, users: { %s } } } }", users), 0);
    tnotnull(*config);
    return *config ? webAllocHost(*config, 0) : 0;
}

/*
    With only SHA-256 users, the default store
 */
static void testShaStore(void)
{
    WebHost *host;
    Json    *config;
    uint64  unknown, known;
    double  ratio;

    if ((host = allocHost(&config, "alice: { password: '" ALICE_SHA256 "', role: 'user' }")) == 0) {
        jsonFree(config);
        return;
    }
    ttrue(webVerifyUserPassword(host, "alice", "password"));
    tfalse(webVerifyUserPassword(host, "nosuchuser", "password"));

    medianCheck(host, "warmup");
    unknown = medianCheck(host, "nosuchuser");
    known = medianCheck(host, "alice");
    ratio = (double) unknown / (double) known;
    tinfo("median ns: unknown %llu, sha256 user %llu, ratio %.2f", (unsigned long long) unknown,
          (unsigned long long) known, ratio);
    ttrue(ratio < 2.0 && ratio > 0.5, "Unknown user must not be distinguishable from a SHA-256 user by time");
    webFreeHost(host);
    jsonFree(config);
}

/*
    A store mixing SHA-256 and bcrypt users: all three cases take the bcrypt cost.
 */
static void testMixedStore(void)
{
    WebHost *host;
    Json    *config;
    uint64  unknown, sha, bcrypt;

    if ((host = allocHost(&config, "alice: { password: '" ALICE_SHA256 "', role: 'user' }, "
                          "ralph: { password: '" RALPH_BF1 "', role: 'user' }")) == 0) {
        jsonFree(config);
        return;
    }
    ttrue(webVerifyUserPassword(host, "ralph", "password"));
    ttrue(webVerifyUserPassword(host, "alice", "password"));

    medianCheck(host, "warmup");
    unknown = medianCheck(host, "nosuchuser");
    sha = medianCheck(host, "alice");
    bcrypt = medianCheck(host, "ralph");
    tinfo("median ns: unknown %llu, sha256 user %llu, bcrypt user %llu", (unsigned long long) unknown,
          (unsigned long long) sha, (unsigned long long) bcrypt);
    ttrue((double) unknown / (double) sha < 2.0 && (double) sha / (double) unknown < 2.0,
          "Unknown user must not be distinguishable from a SHA-256 user by time");
    ttrue((double) unknown / (double) bcrypt < 2.0 && (double) bcrypt / (double) unknown < 2.0,
          "Unknown user must not be distinguishable from a bcrypt user by time");
    webFreeHost(host);
    jsonFree(config);
}

/*
    A bcrypt user added at runtime with a higher cost raises the decoy to match.
 */
static void testDecoyRaisedOnAdd(void)
{
    WebHost *host;
    Json    *config;
    char    *stored;

    if ((host = allocHost(&config, "alice: { password: '" ALICE_SHA256 "', role: 'user' }")) == 0) {
        jsonFree(config);
        return;
    }
    teqi(host->decoyRounds, CRYPT_BLOWFISH_ROUNDS);
    stored = cryptMakePassword("zed:Test Realm:password", CRYPT_BLOWFISH_SALT_LENGTH, 256);
    tnotnull(webAddUser(host, "zed", stored, "user"));
    teqi(host->decoyRounds, 256);
    ttrue(webVerifyUserPassword(host, "zed", "password"));
    rFree(stored);

    stored = cryptMakePassword("alice:Test Realm:password", CRYPT_BLOWFISH_SALT_LENGTH, 512);
    ttrue(webUpdateUser(host, "alice", stored, NULL));
    teqi(host->decoyRounds, 512);
    rFree(stored);
    webFreeHost(host);
    jsonFree(config);
}

static void fiberMain(void *data)
{
    webInit();
    testShaStore();
    testMixedStore();
    testDecoyRaisedOnAdd();
    webTerm();
    rStop();
}

#else

static void fiberMain(void *data)
{
    tinfo("HTTP authentication not enabled in build - test skipped");
    rStop();
}

#endif /* ME_WEB_HTTP_AUTH */

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
