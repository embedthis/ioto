/*
    removeif.tst.c - Unit tests for jsonRemoveIf

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/************************************ Code ************************************/

/*
    Every node's subtree must lie inside the tree and inside each enclosing subtree.
 */
static bool isWellFormed(Json *json)
{
    int i, j;

    for (i = 0; i < json->count; i++) {
        if (json->nodes[i].last <= i || json->nodes[i].last > json->count) {
            return 0;
        }
        for (j = i + 1; j < json->nodes[i].last; j++) {
            if (json->nodes[j].last > json->nodes[i].last) {
                return 0;
            }
        }
    }
    return 1;
}

static bool removePrefixed(void *arg, Json *json, JsonNode *node, int nid)
{
    return sstarts(node->name, (cchar*) arg);
}

static bool removeAll(void *arg, Json *json, JsonNode *node, int nid)
{
    return 1;
}

static bool removeNone(void *arg, Json *json, JsonNode *node, int nid)
{
    return 0;
}

static bool removeOdd(void *arg, Json *json, JsonNode *node, int nid)
{
    return stoi(node->value) % 2;
}

static bool removeDisabled(void *arg, Json *json, JsonNode *node, int nid)
{
    return smatch(jsonGet(json, nid, "enabled", 0), "false");
}

static bool keepNamed(void *arg, Json *json, JsonNode *node, int nid)
{
    return !smatch(node->name, (cchar*) arg);
}

static void check(Json *json, int rc, int expectRc, cchar *expect)
{
    char *s;

    teqi(rc, expectRc);
    ttrue(isWellFormed(json));
    s = jsonToString(json, 0, 0, JSON_JSON);
    tmatch(s, expect);
    rFree(s);
}

static void filterObject(void)
{
    Json *json;
    int  rc;

    json = parse("{a:1, x1:{deep:[1,2,{y:3}]}, b:2, x2:3, c:{d:4}, x3:[5]}");
    rc = jsonRemoveIf(json, 0, 0, removePrefixed, "x");
    check(json, rc, 3, "{\"a\":1,\"b\":2,\"c\":{\"d\":4}}");

    //  The tree accepts further edits after filtering
    jsonSet(json, 0, "c.e", "5", JSON_PRIMITIVE);
    jsonSet(json, 0, "z", "6", JSON_PRIMITIVE);
    check(json, 0, 0, "{\"a\":1,\"b\":2,\"c\":{\"d\":4,\"e\":5},\"z\":6}");
    jsonFree(json);
}

static void filterNested(void)
{
    Json *json;
    int  rc;

    //  Filter an inner object by key: nodes before and after it must keep their structure
    json = parse("{pre:{p:1}, obj:{x1:1, k:{v:2}, x2:{w:[1,2]}, x3:3}, post:{q:{r:4}}, tail:5}");
    rc = jsonRemoveIf(json, 0, "obj", removePrefixed, "x");
    check(json, rc, 3, "{\"pre\":{\"p\":1},\"obj\":{\"k\":{\"v\":2}},\"post\":{\"q\":{\"r\":4}},\"tail\":5}");
    tmatch(jsonGet(json, 0, "post.q.r", 0), "4");
    tmatch(jsonGet(json, 0, "obj.k.v", 0), "2");
    jsonFree(json);

    //  Filter by node ID rather than key
    json = parse("{a:{x:1, y:2}, b:3}");
    rc = jsonRemoveIf(json, jsonGetId(json, 0, "a"), 0, keepNamed, "y");
    check(json, rc, 1, "{\"a\":{\"y\":2},\"b\":3}");
    jsonFree(json);
}

static void filterArray(void)
{
    Json *json;
    int  rc;

    json = parse("{list:[1,2,3,4,5,6,7], after:true}");
    rc = jsonRemoveIf(json, 0, "list", removeOdd, 0);
    check(json, rc, 4, "{\"list\":[2,4,6],\"after\":true}");
    tmatch(jsonGet(json, 0, "list[1]", 0), "4");
    jsonFree(json);

    //  The callback may read the child's descendants by its node ID
    json = parse("{items:[{id:1, enabled:true}, {id:2, enabled:false}, {id:3, enabled:true}, {id:4, enabled:false}]}");
    rc = jsonRemoveIf(json, 0, "items", removeDisabled, 0);
    check(json, rc, 2, "{\"items\":[{\"id\":1,\"enabled\":true},{\"id\":3,\"enabled\":true}]}");
    jsonFree(json);
}

static void filterEdges(void)
{
    Json *json;
    int  rc;

    json = parse("{a:1, b:{c:2}, d:[3]}");
    rc = jsonRemoveIf(json, 0, 0, removeNone, 0);
    check(json, rc, 0, "{\"a\":1,\"b\":{\"c\":2},\"d\":[3]}");

    rc = jsonRemoveIf(json, 0, "b", removeAll, 0);
    check(json, rc, 1, "{\"a\":1,\"b\":{},\"d\":[3]}");

    rc = jsonRemoveIf(json, 0, 0, removeAll, 0);
    check(json, rc, 3, "{}");
    teqi(json->count, 1);

    //  Nothing to filter under an empty object or a scalar
    rc = jsonRemoveIf(json, 0, 0, removeAll, 0);
    check(json, rc, 0, "{}");
    jsonFree(json);

    json = parse("{a:1}");
    rc = jsonRemoveIf(json, 0, "a", removeAll, 0);
    check(json, rc, 0, "{\"a\":1}");
    jsonFree(json);
}

static void filterErrors(void)
{
    Json *json;

    json = parse("{a:1, b:2}");
    ttrue(jsonRemoveIf(NULL, 0, 0, removeAll, 0) < 0);
    ttrue(jsonRemoveIf(json, 0, 0, NULL, 0) < 0);
    ttrue(jsonRemoveIf(json, -1, 0, removeAll, 0) < 0);
    ttrue(jsonRemoveIf(json, json->count, 0, removeAll, 0) < 0);
    ttrue(jsonRemoveIf(json, 0, "missing", removeAll, 0) < 0);

    jsonLock(json);
    ttrue(jsonRemoveIf(json, 0, 0, removeAll, 0) < 0);
    jsonUnlock(json);
    check(json, 0, 0, "{\"a\":1,\"b\":2}");
    jsonFree(json);
}

/*
    Removing many properties must cost time linear in the tree size. Removing them one by one with jsonRemove
    moves the whole node array per removal and takes tens of seconds at this size.
 */
static void filterScale(void)
{
    Json   *json;
    RBuf   *buf;
    Ticks  start, elapsed;
    char   *s;
    int    i, n, rc;

    n = 50000;
    buf = rAllocBuf(0);
    rPutStringToBuf(buf, "{keep:{v:1},");
    for (i = 0; i < n; i++) {
        rPutToBuf(buf, "x%d:%d,", i, i);
    }
    rPutStringToBuf(buf, "}");
    json = parse(rBufToString(buf));
    rFreeBuf(buf);
    ttrue(json != NULL);

    start = rGetTicks();
    rc = jsonRemoveIf(json, 0, 0, removePrefixed, "x");
    elapsed = rGetTicks() - start;
    tinfo("Removed %d properties in %lld ms", rc, (long long) elapsed);

    teqi(rc, n);
    ttrue(elapsed < 1000);
    s = jsonToString(json, 0, 0, JSON_JSON);
    tmatch(s, "{\"keep\":{\"v\":1}}");
    rFree(s);
    teqi(json->count, 3);
    jsonFree(json);
}

int main(void)
{
    rInit(0, 0);
    filterObject();
    filterNested();
    filterArray();
    filterEdges();
    filterErrors();
    filterScale();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
