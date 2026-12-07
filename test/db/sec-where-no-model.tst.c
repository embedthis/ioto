/*
    sec-where-no-model.tst.c - A read without a model and with a where callback

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "testme.h"
#include    "db.h"
#include    "json.h"

/************************************ Code ************************************/

static int whereAll(Json *json, int nid, cvoid *arg)
{
    return 1;
}

static void testWhereWithoutModel(void)
{
    Db           *db;
    RList        *list;
    const DbItem *item;
    char         *expired;
    int          next;

    db = dbOpen("./db/sec-where-no-model.db", "./sec-regress.json5", DB_OPEN_RESET);
    tnotnull(db);

    tnotnull(dbCreate(db, "Thing", DB_PROPS("id", "live", "name", "fresh"), NULL));
    expired = rGetIsoDate(rGetTime() - 10000);
    tnotnull(dbCreate(db, "Thing", DB_PROPS("id", "old", "name", "stale", "expires", expired), NULL));
    rFree(expired);

    //  The item's own model supplies the expiry field, so the expired item is not returned
    list = dbFind(db, NULL, NULL, DB_PARAMS(.where = (DbWhere) whereAll));
    tnotnull(list);
    teqz(rGetListLength(list), 1);
    for (ITERATE_ITEMS(list, item, next)) {
        tmatch(dbField(item, "id"), "live");
    }
    rFreeList(list);

    rRunEvents();
    dbClose(db);
}

int main(void)
{
    rInit(0, 0);
    rSetLog("stdout:error", 0, 1);
    testWhereWithoutModel();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
