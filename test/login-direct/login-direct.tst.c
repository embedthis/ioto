/*
    login-direct.tst.c - A User table change takes effect when the application installs webLoginUser itself

    Demoting a user must invalidate the user's open session.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "../auth/auth.h"

/*********************************** Locals ***********************************/

#define CAROL_PASSWORD "carol-fixture-pw"

/************************************ Code ************************************/

static void testDirectRevocation(void)
{
    char *admin, *carol, *role, *hash;

    admin = loginAdmin();
    tnotnull(admin, "The application installed login action must log in");
    if (!admin) {
        return;
    }
    hash = makeHash("carol", CAROL_PASSWORD);
    teqi(changeUser(admin, "carol", "admin", hash, 0), 200);

    carol = NULL;
    postLogin("carol", CAROL_PASSWORD, NULL, &carol);
    tnotnull(carol);
    role = whoami(carol);
    tmatch(role, "admin");
    rFree(role);

    teqi(changeUser(admin, "carol", "user", NULL, 0), 200);
    role = whoami(carol);
    tnull(role, "A demoted user's session must stop authenticating");
    rFree(role);

    teqi(changeUser(admin, "carol", NULL, NULL, 1), 200);
    rFree(carol);
    rFree(hash);
    rFree(admin);
}

static void fiberMain(void *data)
{
    if (scenarioSetup()) {
        testDirectRevocation();
    }
    rStop();
}

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
    return 0;
}

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
