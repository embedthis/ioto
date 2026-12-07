/*
    sec-journal-cloexec.tst.c - The open journal is not inherited by child processes

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "testme.h"
#include    "db.h"
#include    "json.h"

/************************************ Code ************************************/

#if ME_UNIX_LIKE
static bool isCloseOnExec(Db *db)
{
    int flags;

    if (!db->journal) {
        return 0;
    }
    flags = fcntl(fileno(db->journal), F_GETFD);
    return flags >= 0 && (flags & FD_CLOEXEC);
}

static void testJournalCloseOnExec(void)
{
    Db           *db;
    const DbItem *item;
    int          rc;

    db = dbOpen("./db/sec-journal-cloexec.db", "./schema.json", DB_OPEN_RESET);
    tnotnull(db);
    ttrue(isCloseOnExec(db));

    item = dbCreate(db, "Port", DB_PROPS("name", "eth0"), NULL);
    tnotnull(item);
    ttrue(isCloseOnExec(db));

    //  Saving starts a fresh journal
    rc = dbSave(db, NULL);
    teqi(rc, 0);
    ttrue(isCloseOnExec(db));

    dbClose(db);
}
#endif

int main(void)
{
    rInit(0, 0);
    rSetLog("stdout:error:all", 0, 1);
#if ME_UNIX_LIKE
    testJournalCloseOnExec();
#else
    tskip("close-on-exec is POSIX only");
#endif
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
