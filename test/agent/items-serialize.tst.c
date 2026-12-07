/*
    items-serialize.tst.c - webWriteItems fails a list holding an item it cannot serialize

    The unit app's deep-items action lists a shallow item and one nested deeper than the JSON
    serializer accepts. The response must be 500, never 200 with the shallow item alone.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "../utils/scenario.h"

/************************************ Code ************************************/

static void testDeepItems(void)
{
    Url   *up;
    cchar *body;
    char  url[256];
    int   status;

    up = urlAlloc(0);
    status = urlFetch(up, "GET", SFMT(url, "%s/api/public/deep-items", HTTP), NULL, 0, NULL);
    body = urlGetResponse(up);
    tinfo("  deep-items: status %d, body %.80s", status, body ? body : "");
    tfalse(scontains(body, "Cannot build Deep items"), "The fixture builds its items");
    teqi(status, 500, "A list holding an item that cannot be serialized fails the response");
    tfalse(scontains(body, "shallow"), "No partial list is sent");
    urlFree(up);
}

static void fiberMain(void *data)
{
    if (scenarioSetup()) {
        testDeepItems();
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
