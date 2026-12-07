/*
    sec-long-path.tst.c - Names derived from the database path must never alias the database itself

    With a database path of ME_MAX_FNAME - 1 bytes, a fixed size "<path>.corrupt" or "<path>.save"
    name truncates to the path. A torn store would then be copied over itself and emptied, and a
    save would rewrite the live file in place instead of replacing it atomically.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "testme.h"
#include    "db.h"

#if !ME_WIN_LIKE
#include    <sys/stat.h>

/*********************************** Locals ***********************************/

#define LONGDIR "./db/longpath"

static char dbpath[ME_MAX_FNAME];

/************************************ Code ************************************/

/*
    Make an absolute database path of exactly ME_MAX_FNAME - 1 bytes
 */
static void makeLongPath(void)
{
    char   *cwd;
    size_t len;

    mkdir(LONGDIR, 0700);
    cwd = rGetCwd();
    sfmtbuf(dbpath, sizeof(dbpath), "%s/%s/", cwd, &LONGDIR[2]);
    rFree(cwd);
    len = slen(dbpath);
    while (len < ME_MAX_FNAME - 1 - 3) {
        dbpath[len++] = 'd';
    }
    scopy(&dbpath[len], sizeof(dbpath) - len, ".db");
    teqz(slen(dbpath), ME_MAX_FNAME - 1);
}

static ino_t inodeOf(cchar *path)
{
    struct stat info;

    return stat(path, &info) == 0 ? info.st_ino : 0;
}

static void populate(void)
{
    Db   *db;
    char id[16];
    int  i;

    db = dbOpen(dbpath, "./schema.json", DB_OPEN_RESET);
    tnotnull(db);
    for (i = 0; i < 6; i++) {
        tnotnull(dbCreate(db, "Item", DB_PROPS("id", SFMT(id, "item-%d", i)), NULL));
    }
    teqi(dbSave(db, NULL), 0);
    dbClose(db);
}

/*
    Truncate the store mid record, as a power loss during a save on a non-atomic file system would
 */
static ssize tearStore(void)
{
    ssize size;

    size = rGetFileSize(dbpath);
    ttrue(size > 30);
    ttrue(truncate(dbpath, (off_t) (size - 30)) == 0);
    return rGetFileSize(dbpath);
}

/*
    A read-only open must never write the store, even when it is torn
 */
static void testReadOnlyTornStore(void)
{
    Db    *db;
    ssize torn;

    populate();
    torn = tearStore();
    db = dbOpen(dbpath, "./schema.json", DB_READ_ONLY);
    tnotnull(db);
    dbClose(db);
    teqz(rGetFileSize(dbpath), torn);
}

/*
    A read-write open of a torn store preserves the damaged bytes in a separate copy
 */
static void testTornStoreCopy(void)
{
    Db     *db;
    char   *corrupt, *before, *after;
    size_t beforeLen, afterLen;

    populate();
    tearStore();
    before = rReadFile(dbpath, &beforeLen);
    tnotnull(before);

    db = dbOpen(dbpath, "./schema.json", 0);
    tnotnull(db);
    corrupt = sfmt("%s.corrupt", dbpath);
    after = rReadFile(corrupt, &afterLen);
    tnotnull(after);
    teqz(afterLen, beforeLen);
    ttrue(after && memcmp(before, after, beforeLen) == 0);
    teqz(rGetFileSize(dbpath), beforeLen);
    dbClose(db);

    unlink(corrupt);
    rFree(corrupt);
    rFree(before);
    rFree(after);
}

/*
    A save writes a temporary file and renames it over the store, giving the store a new inode
 */
static void testSaveReplaces(void)
{
    Db    *db;
    ino_t before;

    populate();
    before = inodeOf(dbpath);
    db = dbOpen(dbpath, "./schema.json", 0);
    tnotnull(db);
    tnotnull(dbCreate(db, "Item", DB_PROPS("id", "more"), NULL));
    teqi(dbSave(db, NULL), 0);
    dbClose(db);
    ttrue(inodeOf(dbpath) != before);
}

int main(void)
{
    rInit(0, 0);
    rSetLog("stdout:error", 0, 1);
    makeLongPath();

    testReadOnlyTornStore();
    testTornStoreCopy();
    testSaveReplaces();

    dbReset(dbpath);
    rmdir(LONGDIR);
    rTerm();
    return 0;
}

#else
int main(void)
{
    tskip("Uses POSIX truncate and inode numbers");
    return 0;
}
#endif

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
