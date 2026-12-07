/*
    sample-login-throttle.tst.c - The web-auth sample login must stop answering after the failure limit

    The sample's login action is compiled in unchanged and served on 127.0.0.1:4478 with
    web.auth.maxFailures 3. Wrong guesses answer 401 until the limit, then 429.
 */
#include    "ioto.h"
#include    "testme.h"

#include    "../../samples/web-auth/sample.c"

static int post(cchar *body)
{
    Url   *up;
    int   status;

    up = urlAlloc(0);
    status = urlFetch(up, "POST", "http://127.0.0.1:4478/auth/login", body, slen(body),
                      "Content-Type: application/x-www-form-urlencoded\r\n");
    urlFree(up);
    return status;
}

static void fiberMain(void *arg)
{
    WebHost *host;
    Json    *config;
    int     i, status, blocked;

    config = jsonParse("{ web: { documents: '.', listen: ['http://127.0.0.1:4478'], "
                       "auth: { maxFailures: 3, roles: { user: [] }, users: { alice: { "
                       "password: 'BF1:00128:ErbpOzVtv19JV20U:+i8PT5V/4GiR9Ti6NhoEkVG99dG78GuP', role: 'user' } } }, "
                       "routes: [ { match: '/auth/', handler: 'action' }, {} ] } }", 0);
    webInit();
    host = webAllocHost(config, 0);
    ioto = rAllocType(Ioto);
    ioto->webHost = host;
    ioStart();
    webStartHost(host);

    blocked = 0;
    for (i = 0; i < 8; i++) {
        status = post("username=alice&password=guess");
        tinfo("guess %d -> %d", i + 1, status);
        if (status == 429) {
            blocked = 1;
        }
    }
    ttrue(blocked);
    webStopHost(host);
    webFreeHost(host);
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
