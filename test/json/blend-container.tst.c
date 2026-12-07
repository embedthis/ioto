/*
    blend-container.tst.c - jsonBlend replacing a container destination removes its subtree

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/************************************ Code ************************************/

/*
    Blend src into dest at dkey and verify the exact JSON text and that it re-parses strictly
 */
static void blendCheck(cchar *destText, cchar *dkey, cchar *srcText, int flags, cchar *expected)
{
    Json    *dest, *src, *check;
    char    *out, *error;

    dest = parse(destText);
    src = parse(srcText);
    ttrue(jsonBlend(dest, 0, dkey, src, 0, 0, flags) == 0);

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

static void containerReplaced()
{
    Json *dest, *src;

    //  Scalar replaces object: nested keys must not be promoted to the parent
    blendCheck("{a:{x:1,y:2},b:3}", 0, "{a:5}", 0, "{\"a\":5,\"b\":3}");

    //  Scalar replaces array
    blendCheck("{a:[1,2],b:3}", 0, "{a:5}", 0, "{\"a\":5,\"b\":3}");

    //  Undefined removes a whole array under JSON_REMOVE_UNDEF
    blendCheck("{a:[1,2],b:3}", 0, "{a:undefined}", JSON_REMOVE_UNDEF, "{\"b\":3}");

    //  Undefined removes a whole nested object
    blendCheck("{a:{x:{z:1},y:2},b:3}", 0, "{a:undefined}", JSON_REMOVE_UNDEF, "{\"b\":3}");

    //  Array replaces object and object replaces array
    blendCheck("{a:{x:1,y:2},b:3}", 0, "{a:[7]}", 0, "{\"a\":[7],\"b\":3}");
    blendCheck("{a:[1,2],b:3}", 0, "{a:{k:1}}", 0, "{\"a\":{\"k\":1},\"b\":3}");

    //  Empty source array sets the array type
    blendCheck("{a:'str'}", 0, "{a:[]}", 0, "{\"a\":[]}");
    blendCheck("{a:[1,2],b:3}", 0, "{a:[]}", 0, "{\"a\":[],\"b\":3}");

    //  A conditional create must leave an existing container alone
    blendCheck("{a:{x:1}}", 0, "{'?a':5}", JSON_COMBINE, "{\"a\":{\"x\":1}}");

    //  The destination key keeps its name when blended at a dkey
    blendCheck("{a:{admin:true}}", "a.sub", "5", 0, "{\"a\":{\"admin\":true,\"sub\":5}}");
    blendCheck("{a:{sub:{p:1,q:2},admin:true}}", "a.sub", "5", 0, "{\"a\":{\"sub\":5,\"admin\":true}}");

    //  The promoted key must not be reachable at the parent level
    dest = parse("{a:{x:1,y:2},b:3}");
    src = parse("{a:5}");
    ttrue(jsonBlend(dest, 0, 0, src, 0, 0, 0) == 0);
    ttrue(jsonGet(dest, 0, "x", 0) == NULL);
    ttrue(jsonGet(dest, 0, "y", 0) == NULL);
    tmatch(jsonGet(dest, 0, "b", 0), "3");
    jsonFree(dest);
    jsonFree(src);
}

static void blendingStillWorks()
{
    //  Normal config blending semantics are unchanged
    blendCheck("{a:{x:1},b:3}", 0, "{a:{y:2}}", 0, "{\"a\":{\"x\":1,\"y\":2},\"b\":3}");
    blendCheck("{a:1,b:3}", 0, "{a:2}", 0, "{\"a\":2,\"b\":3}");
    blendCheck("{a:[1,2,3],b:3}", 0, "{a:[9]}", 0, "{\"a\":[9],\"b\":3}");
    blendCheck("{a:[1],b:3}", 0, "{a:[7,8,9]}", 0, "{\"a\":[7,8,9],\"b\":3}");
    blendCheck("{a:1}", 0, "{c:{d:1}}", 0, "{\"a\":1,\"c\":{\"d\":1}}");
}

int main(void)
{
    rInit(0, 0);
    containerReplaced();
    blendingStillWorks();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
