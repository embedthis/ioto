/*
    sec-reset-remnants.tst.c - A reset removes every file the store writes beside itself

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "testme.h"
#include    "db.h"
#include    "json.h"

#include    <sys/stat.h>

/************************************ Code ************************************/

static bool exists(cchar *path)
{
    struct stat info;

    return stat(path, &info) == 0;
}

static void testResetRemovesRemnants(void)
{
    Db     *db;
    char   *path, *journal, *corrupt, *save, *data, id[16];
    size_t len;
    int    i;

    path = sfmt("./db/sec-reset-remnants-%d.db", getpid());
    journal = sfmt("%s.jnl", path);
    corrupt = sfmt("%s.corrupt", path);
    save = sfmt("%s.save", path);

    db = dbOpen(path, "./sec-regress.json5", DB_OPEN_RESET);
    tnotnull(db);
    for (i = 0; i < 6; i++) {
        sfmtbuf(id, sizeof(id), "%d", i);
        tnotnull(dbCreate(db, "Thing", DB_PROPS("id", id, "name", "old-secret-record-padding"), NULL));
    }
    teqi(dbSave(db, NULL), 0);
    dbClose(db);

    //  Tear the tail so the next open preserves a .corrupt copy of the old store
    data = rReadFile(path, &len);
    tnotnull(data);
    ttrue(len > 40);
    ttrue(rWriteFile(path, data, len - 40, 0600) == (ssize) (len - 40));
    rFree(data);
    db = dbOpen(path, "./sec-regress.json5", 0);
    tnotnull(db);
    dbClose(db);
    ttrue(exists(corrupt));

    //  A save interrupted after its temp file was written
    rWriteFile(save, "x", 1, 0600);
    ttrue(exists(save));

    dbReset(path);
    tfalse(exists(path));
    tfalse(exists(journal));
    tfalse(exists(corrupt));
    tfalse(exists(save));

    rFree(path);
    rFree(journal);
    rFree(corrupt);
    rFree(save);
}

int main(void)
{
    rInit(0, 0);
    rSetLog("stdout:error", 0, 1);
    testResetRemovesRemnants();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
