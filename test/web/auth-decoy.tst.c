/*
    auth-decoy.tst.c - The unknown-user decoy exists for any realm and equalizes every kind of account

    A long realm must not leave the decoy unbuilt, a long guess must not skip it, and a bcrypt account
    cheaper than the decoy must not pay a second key schedule. No server is started:
    webVerifyUserPassword is the path HTTP Basic and application logins share.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"
#include    <time.h>

/*********************************** Locals ***********************************/

#define SAMPLES 41
#define BATCH   10

#define LONG_REALM "Acme Thermostat Pro"
#define LONG_GUESS "a-guess-that-is-long-enough-to-overflow-the-blowfish-key-schedule-with-any-name"

/************************************ Code ************************************/

#if ME_WEB_HTTP_AUTH && ME_CRYPT_BCRYPT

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

static uint64 medianCheck(WebHost *host, cchar *username, cchar *password)
{
    uint64 samples[SAMPLES], start;
    int    i, j;

    for (i = 0; i < SAMPLES; i++) {
        start = nowNs();
        for (j = 0; j < BATCH; j++) {
            if (webVerifyUserPassword(host, username, password)) {
                tfail("A wrong password verified");
            }
        }
        samples[i] = (nowNs() - start) / BATCH;
    }
    qsort(samples, SAMPLES, sizeof(uint64), compareTimes);
    return samples[SAMPLES / 2];
}

static WebHost *allocHost(Json **config, cchar *realm, cchar *users)
{
    char buf[2048];

    *config = jsonParse(SFMT(buf, "{ web: { documents: './site', listen: [], auth: { realm: '%s', "
                             "roles: { public: [], user: ['view'], admin: ['user'] }, users: { %s } } } }",
                             realm, users), 0);
    tnotnull(*config);
    return *config ? webAllocHost(*config, 0) : 0;
}

static char *userEntry(cchar *name, cchar *realm, int rounds)
{
    char *preimage, *stored, *entry;

    preimage = sfmt("%s:%s:password", name, realm);
    stored = cryptMakePassword(preimage, CRYPT_BLOWFISH_SALT_LENGTH, (size_t) rounds);
    entry = sfmt("%s: { password: '%s', role: 'user' }", name, stored);
    rFree(preimage);
    rFree(stored);
    return entry;
}

/*
    The decoy check must run even when a realm exceeds 14 characters.
 */
static void testLongRealm(void)
{
    WebHost *host;
    Json    *config;
    char    *entry;
    uint64  unknown, known;
    double  ratio;

    entry = userEntry("ralph", LONG_REALM, CRYPT_BLOWFISH_ROUNDS);
    if ((host = allocHost(&config, LONG_REALM, entry)) == 0) {
        jsonFree(config);
        rFree(entry);
        return;
    }
    tnotnull(host->decoyPassword, "The decoy must be built for a realm of any length");
    ttrue(webVerifyUserPassword(host, "ralph", "password"));

    medianCheck(host, "warmup", "wrong");
    unknown = medianCheck(host, "zelda", "wrong");
    known = medianCheck(host, "ralph", "wrong");
    ratio = (double) unknown / (double) known;
    tinfo("median ns: unknown %llu, bcrypt user %llu, ratio %.2f", (unsigned long long) unknown,
          (unsigned long long) known, ratio);
    ttrue(ratio < 2.0 && ratio > 0.5, "Unknown user must not be distinguishable from a bcrypt user by time");
    webFreeHost(host);
    jsonFree(config);
    rFree(entry);
}

/*
    Long guesses must incur the bcrypt check cost for both known and unknown users.
 */
static void testLongGuess(void)
{
    WebHost *host;
    Json    *config;
    char    *entry;
    uint64  shortUnknown, longUnknown, shortKnown, longKnown;

    entry = userEntry("ralph", "Test Realm", CRYPT_BLOWFISH_ROUNDS);
    if ((host = allocHost(&config, "Test Realm", entry)) == 0) {
        jsonFree(config);
        rFree(entry);
        return;
    }
    medianCheck(host, "warmup", "wrong");
    shortUnknown = medianCheck(host, "zelda", "wrong");
    longUnknown = medianCheck(host, "zelda", LONG_GUESS);
    shortKnown = medianCheck(host, "ralph", "wrong");
    longKnown = medianCheck(host, "ralph", LONG_GUESS);
    tinfo("median ns: unknown short %llu long %llu, bcrypt user short %llu long %llu",
          (unsigned long long) shortUnknown, (unsigned long long) longUnknown,
          (unsigned long long) shortKnown, (unsigned long long) longKnown);
    ttrue((double) longUnknown / (double) shortUnknown > 0.5, "A long guess must not skip the unknown-user decoy");
    ttrue((double) longKnown / (double) shortKnown > 0.5, "A long guess must not skip the bcrypt check cost");
    webFreeHost(host);
    jsonFree(config);
    rFree(entry);
}

/*
    Lower-cost bcrypt accounts should take about as long to check as unknown users.
 */
static void testMixedCost(void)
{
    WebHost *host;
    Json    *config;
    char    *low, *high, *entries;
    uint64  unknown, known;
    double  ratio;

    low = userEntry("carol", "Test Realm", CRYPT_BLOWFISH_ROUNDS);
    high = userEntry("dave", "Test Realm", 256);
    entries = sfmt("%s, %s", low, high);
    if ((host = allocHost(&config, "Test Realm", entries)) == 0) {
        jsonFree(config);
        rFree(low);
        rFree(high);
        rFree(entries);
        return;
    }
    teqi(host->decoyRounds, 256);
    ttrue(webVerifyUserPassword(host, "carol", "password"));

    medianCheck(host, "warmup", "wrong");
    unknown = medianCheck(host, "nobody", "wrong");
    known = medianCheck(host, "carol", "wrong");
    ratio = (double) known / (double) unknown;
    tinfo("median ns: unknown %llu, default-cost user %llu, ratio %.2f", (unsigned long long) unknown,
          (unsigned long long) known, ratio);
    ttrue(ratio < 1.3, "A bcrypt account below the decoy cost must not pay for a second key schedule");
    webFreeHost(host);
    jsonFree(config);
    rFree(low);
    rFree(high);
    rFree(entries);
}

static void fiberMain(void *data)
{
    webInit();
    testLongRealm();
    testLongGuess();
    testMixedCost();
    webTerm();
    rStop();
}

#else

static void fiberMain(void *data)
{
    tinfo("HTTP authentication or bcrypt not enabled in build - test skipped");
    rStop();
}

#endif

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
