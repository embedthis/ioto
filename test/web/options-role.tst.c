/*
    options-role.tst.c - OPTIONS must not bypass a route role for anything but a CORS preflight

    Only a CORS preflight (Origin plus Access-Control-Request-Method), which a browser sends without
    credentials, is exempt from the route role, and an anonymous preflight learns only the host-wide
    method set, not the protected route's own.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4902"

/************************************ Code ************************************/

static int fetch(cchar *method, cchar *headers, char *allow, size_t size)
{
    Url   *up;
    cchar *value;
    int   status;

    up = urlAlloc(0);
    status = urlFetch(up, method, ENDPOINT "/private/x", NULL, 0, "%s", headers ? headers : "");
    if (allow) {
        value = urlGetHeader(up, "Access-Control-Allow-Methods");
        scopy(allow, size, value ? value : "");
    }
    urlFree(up);
    return status;
}

static void testOptionsHonoursRole(void)
{
    WebHost *host;
    char    allow[256];
    int     status;

    host = startTestHost("{web: {documents: './site', listen: ['" ENDPOINT "'],"
                         " methods: 'GET, HEAD, OPTIONS',"
                         " auth: {roles: {public: [], admin: []}},"
                         " routes: [ {match: '/private/', role: 'admin',"
                         " methods: ['GET', 'OPTIONS', 'PUT', 'DELETE']}, {} ]}}");
    if (!host) {
        return;
    }
    status = fetch("GET", NULL, NULL, 0);
    teqi(status, 401);

    //  A plain OPTIONS is refused by the route role
    status = fetch("OPTIONS", NULL, allow, sizeof(allow));
    teqi(status, 401);
    tfalse(scontains(allow, "DELETE"));

    //  A CORS preflight is answered, with the host method set only
    status = fetch("OPTIONS", "Origin: " ENDPOINT "\r\nAccess-Control-Request-Method: GET\r\n", allow, sizeof(allow));
    teqi(status, 200);
    tcontains(allow, "GET");
    tfalse(scontains(allow, "DELETE") || scontains(allow, "PUT"));
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    testOptionsHonoursRole();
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
