/*
    upload-field-raw.tst.c - Multipart form-field values are delivered as sent

    RFC 7578 carries a form-data field value as raw octets, so "+" and "%" must not be decoded.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

static char *HTTP;

/************************************ Code ************************************/

static void testFieldValueRaw(void)
{
    Json *json;
    Url  *up;
    char url[256];

    up = urlAlloc(0);
    json = urlJson(up, "POST", SFMT(url, "%s/test/show", HTTP),
                   "--B0\r\nContent-Disposition: form-data; name=\"name\"\r\n\r\na+b%41%3Cx%3E\r\n--B0--\r\n",
                   (size_t) -1, "%s", "Content-Type: multipart/form-data; boundary=B0\r\n");
    tnotnull(json);
    if (json) {
        tmatch(jsonGet(json, 0, "form.name", 0), "a+b%41%3Cx%3E");
        jsonFree(json);
    }
    urlFree(up);
}

static void fiberMain(void *data)
{
    if (setup(&HTTP, NULL)) {
        testFieldValueRaw();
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
