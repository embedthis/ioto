/*
    blend-replace.tst.c - jsonBlend JSON_REPLACE keeps the destination a string

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/************************************ Code ************************************/

static void blendCheck(cchar *destText, cchar *srcText, cchar *expected)
{
    Json    *dest, *src, *check;
    char    *out, *error;

    dest = parse(destText);
    src = parse(srcText);
    ttrue(jsonBlend(dest, 0, 0, src, 0, 0, JSON_COMBINE) == 0);

    out = jsonToString(dest, 0, 0, JSON_JSON);
    tmatch(out, expected);

    check = jsonParseString(out, &error, JSON_STRICT_PARSE);
    ttrue(check != 0);
    if (!check) {
        rFree(error);
    }
    jsonFree(check);
    jsonFree(dest);
    jsonFree(src);
    rFree(out);
}

static void replaceKeepsString()
{
    blendCheck("{a:'x1y'}", "{'-a':1}", "{\"a\":\"xy\"}");
    blendCheck("{a:'1'}", "{'-a':1}", "{\"a\":\"\"}");
    blendCheck("{a:'hello world'}", "{'-a':'hello '}", "{\"a\":\"world\"}");
    blendCheck("{a:'x\"y'}", "{'-a':'z'}", "{\"a\":\"x\\\"y\"}");
}

int main(void)
{
    rInit(0, 0);
    replaceKeepsString();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
