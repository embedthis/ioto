/*
    action-content-type.tst.c - An action's response type is not chosen by the request URL extension

    An action matches its registered prefix and any deeper path, so /api/item and /api/item/x.html run the
    same action. Typing the response from the extension of the request path would let a client make the server
    declare JSON built from stored or request data as text/html. Only the file handler types a response from
    the request extension. webWriteJson supplies application/json as documented.

    Runs an in-process host on port 4972.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4972"

/************************************ Code ************************************/

//  Return a record that holds client-supplied text
static void itemAction(Web *web)
{
    Json *json;

    json = jsonAlloc();
    jsonSet(json, 0, "name", webGetQueryVar(web, "name", "device"), JSON_STRING);
    webWriteJson(web, json);
    webFinalize(web);
    jsonFree(json);
}

//  An action that sets its own type keeps it
static void typedAction(Web *web)
{
    webAddHeaderStaticString(web, "Content-Type", "text/csv");
    webWriteFmt(web, "a,b\r\n");
    webFinalize(web);
}

static int fetch(cchar *uri, char *buf, size_t size)
{
    cchar *segments[1];
    char  *req;
    int   status;

    req = sfmt("GET %s HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n", uri);
    segments[0] = req;
    memset(buf, 0, size);
    status = rawRequest(ENDPOINT, segments, 1, 0, 1, buf, size - 1);
    rFree(req);
    return status;
}

static bool typed(cchar *buf, cchar *type)
{
    char line[160];

    SFMT(line, "\r\nContent-Type: %s", type);
    return sncaselesscontains(buf, line, slen(buf)) != 0;
}

static void testActionType(void)
{
    WebHost *host;
    char    buf[8192];

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], "
                         "routes: [ { match: '/api/', handler: 'action' }, {} ] } }");
    if (!host) {
        return;
    }
    webAddAction(host, "/api/item", itemAction, NULL);
    webAddAction(host, "/api/csv", typedAction, NULL);

    teqi(fetch("/api/item?name=a", buf, sizeof(buf)), 200);
    tcontains(buf, "\"name\"", "Action body is returned");
    ttrue(typed(buf, "application/json"), "webWriteJson types its response application/json");

    //  The client chooses a trailing segment; the action still runs
    teqi(fetch("/api/item/x.html?name=%3Cb%3Ehi%3C/b%3E", buf, sizeof(buf)), 200);
    tcontains(buf, "<b>hi</b>", "Action ran for the extended path");
    tfalse(typed(buf, "text/html"), "A client-chosen .html must not type an action response as text/html");
    ttrue(typed(buf, "application/json"), "The action response stays application/json");

    teqi(fetch("/api/item/x.svg?name=a", buf, sizeof(buf)), 200);
    tfalse(typed(buf, "image/svg+xml"), "A client-chosen .svg must not type an action response");

    teqi(fetch("/api/csv/x.html", buf, sizeof(buf)), 200);
    ttrue(typed(buf, "text/csv"), "A type the action set is kept");
    stopTestHost(host);
}

//  The file handler still types a document from its extension
static void testFileType(void)
{
    WebHost *host;
    char    buf[8192];

    host = startTestHost("{ web: { documents: './site', listen: ['" ENDPOINT "'], routes: [ {} ] } }");
    if (!host) {
        return;
    }
    teqi(fetch("/index.html", buf, sizeof(buf)), 200);
    ttrue(typed(buf, "text/html"), "The file handler types a document from its extension");
    stopTestHost(host);
}

static void fiberMain(void *arg)
{
    if (setup(NULL, NULL)) {
        testActionType();
        testFileType();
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
