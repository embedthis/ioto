/*
    sec-deep-item.tst.c - An item nested too deeply to serialize fails with an error

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "testme.h"
#include    "db.h"

/************************************ Code ************************************/

static char *deepValue(int depth)
{
    RBuf *buf;
    int  i;

    buf = rAllocBuf(depth * 8 + 16);
    for (i = 0; i < depth; i++) {
        rPutStringToBuf(buf, "{a:");
    }
    rPutStringToBuf(buf, "'leaf'");
    for (i = 0; i < depth; i++) {
        rPutCharToBuf(buf, '}');
    }
    return rBufToStringAndFree(buf);
}

static void testDeepCreateReportsError(void)
{
    Db           *db;
    const DbItem *item;
    char         *value;

    db = dbOpen("./db/sec-deep-item.db", "./sec-regress.json5", DB_OPEN_RESET);
    tnotnull(db);

    //  40 is deeper than ME_JSON_MAX_RECURSION (32). DB_JSON props are not cloned, so serialization refuses them
    value = deepValue(40);
    item = dbCreate(db, "Thing", DB_JSON("{id: 'deep-1', name: 'n', deep: %s}", value), NULL);
    tnull(item);
    tnotnull(dbGetError(db));
    tcontains(dbGetError(db), "nested too deeply");
    tnull(dbGet(db, "Thing", DB_PROPS("id", "deep-1"), NULL));
    rFree(value);
    dbClose(db);
}

static void testDeepUpdateReportsError(void)
{
    Db           *db;
    const DbItem *item;
    char         *value;

    db = dbOpen("./db/sec-deep-item-update.db", "./sec-regress.json5", DB_OPEN_RESET);
    tnotnull(db);

    item = dbCreate(db, "Thing", DB_PROPS("id", "deep-2", "name", "n"), NULL);
    tnotnull(item);

    value = deepValue(40);
    item = dbUpdate(db, "Thing", DB_JSON("{id: 'deep-2', name: 'n', deep: %s}", value), DB_PARAMS(.upsert = true));
    tnull(item);
    tnotnull(dbGetError(db));
    tcontains(dbGetError(db), "nested too deeply");

    item = dbUpdate(db, "Thing", DB_JSON("{id: 'deep-3', name: 'n', deep: %s}", value), DB_PARAMS(.upsert = true));
    tnull(item);
    tnotnull(dbGetError(db));
    tcontains(dbGetError(db), "nested too deeply");
    tnull(dbGet(db, "Thing", DB_PROPS("id", "deep-3"), NULL));
    rFree(value);

    item = dbGet(db, "Thing", DB_PROPS("id", "deep-2"), NULL);
    tnotnull(item);
    tmatch(dbField(item, "name"), "n");
    dbClose(db);
}

int main(void)
{
    rInit(0, 0);
    rSetLog("stdout:error:all", 0, 1);
    testDeepCreateReportsError();
    testDeepUpdateReportsError();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
