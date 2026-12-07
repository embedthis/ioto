/*
    sec-unknown-props.tst.c - Undeclared properties are removed in linear time

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "testme.h"
#include    "db.h"
#include    "json.h"

/*********************************** Locals ***********************************/

#define UNKNOWN_COUNT 30000

/************************************ Code ************************************/

static Json *unknownProps(cchar *id, int count)
{
    RBuf *buf;
    Json *json;
    int  i;

    buf = rAllocBuf(count * 12 + 64);
    rPutToBuf(buf, "{\"id\":\"%s\",\"name\":\"eth0\"", id);
    for (i = 0; i < count; i++) {
        rPutToBuf(buf, ",\"u%d\":1", i);
    }
    rPutCharToBuf(buf, '}');
    json = jsonParse(rBufToString(buf), 0);
    rFreeBuf(buf);
    return json;
}

static void testManyUnknownProps(void)
{
    Db           *db;
    Json         *props;
    const DbItem *item;
    Ticks        start, elapsed;

    db = dbOpen("./db/sec-unknown-props.db", "./schema.json", DB_OPEN_RESET);
    tnotnull(db);

    props = unknownProps("p1", UNKNOWN_COUNT);
    tnotnull(props);
    start = rGetTicks();
    item = dbCreate(db, "Port", props, NULL);
    elapsed = rGetTicks() - start;
    tnotnull(item);
    tinfo("dbCreate with %d unknown properties: %lld msec", UNKNOWN_COUNT, (long long) elapsed);
    ttrue(elapsed < 1000);
    tmatch(dbField(item, "name"), "eth0");
    tnull(dbField(item, "u0"));
    tnull(dbField(item, "u29999"));
    jsonFree(props);

    props = unknownProps("p1", UNKNOWN_COUNT);
    start = rGetTicks();
    item = dbUpdate(db, "Port", props, NULL);
    elapsed = rGetTicks() - start;
    tnotnull(item);
    tinfo("dbUpdate with %d unknown properties: %lld msec", UNKNOWN_COUNT, (long long) elapsed);
    ttrue(elapsed < 1000);
    tnull(dbField(item, "u0"));
    jsonFree(props);

    dbClose(db);
}

int main(void)
{
    rInit(0, 0);
    rSetLog("stdout:error:all", 0, 1);
    testManyUnknownProps();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
