/*
    validated-items.tst.c - webWriteValidatedItems writes and finalizes without signatures

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "../utils/scenario.h"

/************************************ Code ************************************/

static void testValidatedItems(void)
{
    Url   *up;
    Json  *json;
    cchar *body;
    char  url[256];
    int   status;

    up = urlAlloc(0);
    urlSetTimeout(up, 5 * TPS);
    status = urlFetch(up, "GET", SFMT(url, "%s/api/public/validated-items", HTTP), NULL, 0, NULL);
    body = urlGetResponse(up);
    tinfo("  validated-items: status %d, body %.80s", status, body ? body : "");
    teqi(status, 200, "The list is written without signatures");
    json = jsonParse(body, 0);
    tnotnull(json);
    ttrue(json && jsonGetType(json, 0, 0) == JSON_ARRAY, "The response is a JSON array");
    ttrue(json && jsonGetLength(json, 0, 0) > 0, "The array holds the items");
    jsonFree(json);
    urlFree(up);
}

static void fiberMain(void *data)
{
    if (scenarioSetup()) {
        testValidatedItems();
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
