/*
    clone.tst.c - Verify that cloning never returns a truncated tree.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */
#include "test.h"

#ifndef ME_JSON_MAX_RECURSION
#define ME_JSON_MAX_RECURSION 32
#endif

static void checkClone(Json *src, Json *dest)
{
    JsonNode *sp, *dp;
    int      i;

    ttrue(dest != NULL);
    if (!dest) {
        return;
    }
    ttrue(dest->error == NULL);
    teqi(dest->count, src->count);
    for (i = 0; i < src->count && i < dest->count; i++) {
        sp = &src->nodes[i];
        dp = &dest->nodes[i];
        teqi(dp->type, sp->type);
        teqi(dp->last, sp->last);
        if (sp->name) {
            tmatch(dp->name, sp->name);
            ttrue(dp->name != sp->name);
        }
        if (sp->value) {
            tmatch(dp->value, sp->value);
            ttrue(dp->value != sp->value);
        }
    }
}

/*
    Nest open/close depth times. Each repetition opens nest containers.
 */
static void cloneDepthTest(cchar *open, cchar *close, int nest, int depth, bool succeeds)
{
    Json *src, *dest;
    RBuf *buf;
    char *text;
    int  i;

    buf = rAllocBuf(128);
    for (i = 0; i < depth; i++) {
        rPutStringToBuf(buf, open);
    }
    rPutStringToBuf(buf, "42");
    for (i = 0; i < depth; i++) {
        rPutStringToBuf(buf, close);
    }
    text = rBufToStringAndFree(buf);
    src = parse(text);
    ttrue(src != NULL);
    dest = jsonClone(src, 0);
    if (succeeds) {
        checkClone(src, dest);
    } else {
        ttrue(dest == NULL);
    }
    teqi(src->count, depth * nest + 1);
    ttrue(src->error == NULL);
    tmatch(src->nodes[depth * nest].value, "42");
    jsonFree(dest);
    jsonFree(src);
    rFree(text);
}

/*
    A clone is a faithful copy: duplicate keys and an array root are preserved
 */
static void cloneFidelityTest(cchar *text, cchar *expected)
{
    Json *src, *dest;

    src = parse(text);
    ttrue(src != NULL);
    dest = jsonClone(src, 0);
    checkClone(src, dest);
    tmatch(jsonString(dest, JSON_JSON), expected);
    jsonFree(dest);
    jsonFree(src);
}

/*
    Cloning costs time linear in the size of the tree
 */
static void cloneLargeTest(void)
{
    Json  *src, *dest;
    RBuf  *buf;
    char  *text;
    Ticks start, elapsed;
    int   i, count;

    count = 50000;
    buf = rAllocBuf(count * 12);
    rPutStringToBuf(buf, "{");
    for (i = 0; i < count; i++) {
        rPutToBuf(buf, "%sk%d:%d", i ? "," : "", i, i);
    }
    rPutStringToBuf(buf, "}");
    text = rBufToStringAndFree(buf);
    src = parse(text);
    ttrue(src != NULL);

    start = rGetTicks();
    dest = jsonClone(src, 0);
    elapsed = rGetTicks() - start;
    tinfo("Cloned %d properties in %lld msec", count, (long long) elapsed);
    ttrue(elapsed < 1000);
    checkClone(src, dest);
    tmatch(jsonGet(dest, 0, "k49999", 0), "49999");
    jsonFree(dest);
    jsonFree(src);
    rFree(text);
}

int main(void)
{
    rInit(0, 0);
    /* Leaves do not count toward depth: containers nest at most ME_JSON_MAX_RECURSION below the root. */
    cloneDepthTest("{a:", "}", 1, ME_JSON_MAX_RECURSION, true);
    cloneDepthTest("{a:", "}", 1, ME_JSON_MAX_RECURSION + 1, true);
    cloneDepthTest("{a:", "}", 1, ME_JSON_MAX_RECURSION + 2, false);
    cloneDepthTest("{a:", "}", 1, 100, false);
    cloneDepthTest("[", "]", 1, ME_JSON_MAX_RECURSION + 1, true);
    cloneDepthTest("[", "]", 1, ME_JSON_MAX_RECURSION + 2, false);
    cloneDepthTest("[{a:", "}]", 2, (ME_JSON_MAX_RECURSION + 1) / 2, true);
    cloneDepthTest("[{a:", "}]", 2, (ME_JSON_MAX_RECURSION + 3) / 2, false);

    cloneFidelityTest("{a:1,b:{c:[1,2,{d:null}]},e:'x'}", "{\"a\":1,\"b\":{\"c\":[1,2,{\"d\":null}]},\"e\":\"x\"}");
    cloneFidelityTest("{a:1,a:2}", "{\"a\":1,\"a\":2}");
    cloneFidelityTest("[]", "[]");
    cloneFidelityTest("{}", "{}");
    cloneFidelityTest("[1,{a:[]}]", "[1,{\"a\":[]}]");

    cloneLargeTest();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
