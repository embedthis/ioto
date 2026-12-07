/*
    body-media-type.tst.c - A JSON or form body is parsed whatever the media-type spelling

    RFC 9110 media types are case-insensitive and may carry parameters, so
    "application/json; charset=utf-8" and "Application/JSON" are JSON bodies.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

static char *HTTP;

/************************************ Code ************************************/

static void checkParsed(cchar *body, cchar *type, bool parsed)
{
    Json *json;
    Url  *up;
    char url[256];

    up = urlAlloc(0);
    json = urlJson(up, "POST", SFMT(url, "%s/test/show", HTTP), body, (size_t) -1, "Content-Type: %s\r\n", type);
    tnotnull(json);
    if (json) {
        if (parsed) {
            tmatch(jsonGet(json, 0, "form.name", 0), "bob");
        } else {
            tnull(jsonGet(json, 0, "form.name", 0));
        }
        jsonFree(json);
    }
    urlFree(up);
}

static void testMediaTypes(void)
{
    checkParsed("{\"name\":\"bob\"}", "application/json", 1);
    checkParsed("name=bob", "application/x-www-form-urlencoded", 1);

    checkParsed("{\"name\":\"bob\"}", "application/json; charset=utf-8", 1);
    checkParsed("{\"name\":\"bob\"}", "Application/JSON", 1);
    checkParsed("name=bob", "application/x-www-form-urlencoded; charset=UTF-8", 1);
    checkParsed("name=bob", "Application/X-WWW-Form-Urlencoded", 1);

    //  Only the whole type token matches
    checkParsed("{\"name\":\"bob\"}", "application/jsonx", 0);
    checkParsed("{\"name\":\"bob\"}", "text/plain; note=application/json", 0);
}

static void fiberMain(void *data)
{
    if (setup(&HTTP, NULL)) {
        testMediaTypes();
    }
    rFree(HTTP);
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
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
