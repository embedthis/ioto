/*
    webserver.c - Configure the embedded web server

    Copyright (c) All Rights Reserved. See copyright notice at the bottom of the file.
 */

/********************************** Includes **********************************/

#include "ioto.h"

#if SERVICES_WEB
/*********************************** Forwards *********************************/

static int parseShow(cchar *arg);
#if SERVICES_DATABASE
static void checkPublishedPassword(WebHost *host, const DbItem *item);
static void checkPublishedPasswords(WebHost *host);
static void userChanged(WebHost *host, Db *db, DbModel *model, DbItem *item, DbParams *params, cchar *cmd,
                        int events);

//  Password of the accounts seeded by older http templates, whose hashes were published
#define PUBLISHED_PASSWORD "demo"

/*
    The User row each database login was made from, keyed by row id. The User callback receives only the new
    row, so this is what tells it the username or password a cached web user and its sessions were made with.
 */
typedef struct DbLogin {
    char *username;
    char *password;
} DbLogin;

static RHash *dbLogins;

static void forgetLogin(cchar *id);
static void checkLoginChange(WebHost *host, Db *db, DbModel *model, DbItem *item, DbParams *params, cchar *cmd,
                             int events);
static void rememberLogin(const DbItem *user);
static void watchUsers(WebHost *host);
#endif

/************************************* Code ***********************************/

PUBLIC int ioInitWeb(void)
{
    WebHost *webHost;
    cchar   *webShow;
    char    *path;

    webInit();

    //  Expand "@" path prefixes in the documents directory
    path = rGetFilePath(jsonGet(ioto->config, 0, "web.documents", "site"));
    jsonSet(ioto->config, 0, "web.documents", path, JSON_STRING);
    rFree(path);

    if (ioto->cmdListen) {
        Json *listen = jsonParse(ioto->cmdListen, 0);
        if (listen) {
            jsonBlend(ioto->config, 0, "web.listen", listen, 0, 0, 0);
        } else {
            rError("web", "Failed to parse listen endpoints: %s", ioto->cmdListen);
            return R_ERR_CANT_READ;
        }
    }

    webShow = ioto->cmdWebShow ? ioto->cmdWebShow : jsonGet(ioto->config, 0, "log.show", "");

    if ((webHost = webAllocHost(ioto->config, parseShow(webShow))) == 0) {
        return R_ERR_CANT_INITIALIZE;
    }
#if SERVICES_DATABASE
    {
        cchar *url;
        if ((url = jsonGet(ioto->config, 0, "web.auth.login", 0)) != 0) {
            webAddAction(webHost, url, webLoginUser, NULL);
        }
        if ((url = jsonGet(ioto->config, 0, "web.auth.logout", 0)) != 0) {
            webAddAction(webHost, url, webLogoutUser, NULL);
        }
    }
#endif
#if ESP32
    webSetHostDefaultIP(webHost, rGetIP());
#endif

    if (webStartHost(webHost) < 0) {
        webFreeHost(webHost);
        return R_ERR_CANT_OPEN;
    }
    ioto->webHost = webHost;
#if SERVICES_DATABASE
    if (jsonGet(ioto->config, 0, "web.auth.login", 0)) {
        watchUsers(webHost);
    }
#endif
    return 0;
}

PUBLIC void ioTermWeb(void)
{
    if (ioto->webHost) {
#if SERVICES_DATABASE
        if (ioto->db) {
            dbRemoveCallback(ioto->db, (DbCallbackProc) userChanged, "User", ioto->webHost);
        }
        while (dbLogins && rGetHashLength(dbLogins) > 0) {
            forgetLogin(rGetNextName(dbLogins, 0)->name);
        }
        rFreeHash(dbLogins);
        dbLogins = 0;
#endif
        webStopHost(ioto->webHost);
        webFreeHost(ioto->webHost);
    }
    ioto->webHost = 0;
    webTerm();
}

PUBLIC int ioRestartWeb(void)
{
    webStopHost(ioto->webHost);
    return webStartHost(ioto->webHost);
}

/*
    Parse the HTTP show command argument
 */
static int parseShow(cchar *arg)
{
    int show;

    show = 0;
    if (!arg) {
        return show;
    }
    if (schr(arg, 'H')) {
        show |= WEB_SHOW_REQ_HEADERS;
    }
    if (schr(arg, 'B')) {
        show |= WEB_SHOW_REQ_BODY;
    }
    if (schr(arg, 'h')) {
        show |= WEB_SHOW_RESP_HEADERS;
    }
    if (schr(arg, 'b')) {
        show |= WEB_SHOW_RESP_BODY;
    }
    return show;
}

#if SERVICES_DATABASE
/*
    Serialize the item privately before a yielding write. Partial responses are not signature-validated or finalized
    here.
 */
PUBLIC ssize webWriteItem(Web *web, const DbItem *item)
{
    if (!item) {
        return 0;
    }
    return webWriteJson(web, dbJson(item));
}

/*
    Serialize the grid privately before yielding writes. Do not finalize the response.
 */
PUBLIC ssize webWriteItems(Web *web, RList *items)
{
    DbItem *item;
    RBuf   *buf;
    char   *str;
    ssize  index, rc;

    if (!items) {
        return 0;
    }
    buf = rAllocBuf(0);
    rPutCharToBuf(buf, '[');
    for (ITERATE_ITEMS(items, item, index)) {
        if (!item) {
            continue;
        }
        if ((str = jsonToString(dbJson(item), 0, NULL, JSON_JSON)) == 0) {
            //  Never send a list silently missing the items that could not be serialized
            rFreeBuf(buf);
            webError(web, 500, "Cannot serialize response");
            return R_ERR_WONT_FIT;
        }
        if (rGetBufLength(buf) > 1) {
            rPutCharToBuf(buf, ',');
        }
        rPutStringToBuf(buf, str);
        rFree(str);
    }
    rPutCharToBuf(buf, ']');
    rc = webWrite(web, rGetBufStart(buf), rGetBufLength(buf));
    rFreeBuf(buf);
    return rc;
}

/*
    Write a database item. DOES finalize the response.
 */
PUBLIC ssize webWriteValidatedItem(Web *web, const DbItem *item, cchar *sigKey)
{
    ssize rc;

    if (!item) {
        return 0;
    }
    if (web->host->signatures) {
        rc = webWriteValidatedJson(web, dbJson(item), sigKey);
    } else {
        rc = webWriteItem(web, item);
    }
    webFinalize(web);
    return rc;
}

/*
    Write a validated database grid as a response. Finalizes the response.
 */
PUBLIC ssize webWriteValidatedItems(Web *web, RList *items, cchar *sigKey)
{
    Json   *signatures;
    DbItem *item;
    ssize  index, rc;
    int    sid;

    if (!items) {
        return 0;
    }
    signatures = web->host->signatures;
    if (!signatures) {
        rc = webWriteItems(web, items);
        webFinalize(web);
        return rc;
    }
    if (sigKey) {
        sid = jsonGetId(signatures, 0, sigKey);
    } else {
        sid = jsonGetId(signatures, web->signature, "response.of");
    }
    if (sid < 0) {
        webWriteResponse(web, 0, "Invalid signature for response");
        return R_ERR_BAD_STATE;
    }
    webBuffer(web, 0);
    rPutCharToBuf(web->buffer, '[');

    for (ITERATE_ITEMS(items, item, index)) {
        if (item) {
            if (!webValidateSignature(web, web->buffer, dbJson(item), 0, sid, 0, "response")) {
                return R_ERR_BAD_ARGS;
            }
            rPutCharToBuf(web->buffer, ',');
        }
    }
    // Trim trailing comma
    if (rGetBufLength(web->buffer) > 1) {
        rAdjustBufEnd(web->buffer, -1);
    }
    rPutCharToBuf(web->buffer, ']');
    webFinalize(web);
    return (ssize) rGetBufLength(web->buffer);
}

/*
    Default login action. This is designed for web page use and redirects as a response (i.e. not for SPAs).
    Every failure gets the same response, log line and password work, so neither reveals which usernames exist.
 */
PUBLIC void webLoginUser(Web *web)
{
    /*
        SECURITY Acceptable:: Users should utilize the anti-CSRF token protection provided by the web server.
     */
    const DbItem *user;
    cchar        *password, *role, *username;
    bool         ok;

    if (webAuthBlocked(web)) {
        webLogAuthFailure(web, "too many failures");
        webWriteResponse(web, 429, "Too many failed logins");
        return;
    }
    watchUsers(web->host);
    username = webGetVar(web, "username", 0);
    password = webGetVar(web, "password", 0);
    user = username ? dbFindOne(ioto->db, "User", DB_PROPS("username", username), DB_PARAMS()) : 0;

    //  An unknown user is checked against a decoy hash
    ok = webCheckPassword(web->host, username, password, user ? dbField(user, "password") : 0);

    if (ok && webUserHasCredential(webLookupUser(web->host, username))) {
        rError("auth", "Database user \"%s\" has the name of a web.json5 user, so it cannot log in", username);
        ok = 0;
    }
    if (ok && smatch(password, PUBLISHED_PASSWORD)) {
        rError("auth", "Refused login as \"%s\": its password is the published default \"%s\". Set a new password.",
               username, PUBLISHED_PASSWORD);
        ok = 0;
    }
    if (!ok) {
        webAuthFailed(web);
        webLogAuthFailure(web, "login failed");
        webWriteResponse(web, 401, "Invalid username or password");
        return;
    }
    role = dbField(user, "role");
    if (!webLogin(web, username, role)) {
        webWriteResponse(web, 400, "Unknown user role");
    } else {
        rememberLogin(user);
        webRedirectLocal(web, 302, "/");
    }
}

PUBLIC void webLogoutUser(Web *web)
{
    //  Require POST so links and images cannot log users out
    if (!smatch(web->method, "POST")) {
        webError(web, 405, "Logout requires POST");
        return;
    }
    webLogout(web);
    webRedirectLocal(web, 302, "/");
}

/*
    User changes invalidate cached logins and sessions. Applications that install webLoginUser
    directly start the watch on first use.
 */
static void watchUsers(WebHost *host)
{
    if (dbLogins || !ioto->db) {
        return;
    }
    dbLogins = rAllocHash(0, R_TEMPORAL_NAME);
    dbAddCallback(ioto->db, (DbCallbackProc) userChanged, "User", host, DB_ON_CHANGE);
    checkPublishedPasswords(host);
}

static void rememberLogin(const DbItem *user)
{
    DbLogin *login;
    cchar   *id;

    if (!dbLogins || (id = dbField(user, "id")) == 0) {
        return;
    }
    forgetLogin(id);
    login = rAllocType(DbLogin);
    login->username = sclone(dbField(user, "username"));
    login->password = sclone(dbField(user, "password"));
    rAddName(dbLogins, id, login, 0);
}

static void forgetLogin(cchar *id)
{
    DbLogin *login;
    char    *key;

    if (!dbLogins || !id || (login = rLookupName(dbLogins, id)) == 0) {
        return;
    }
    key = sclone(id);
    rRemoveName(dbLogins, key);
    rFree(key);
    rFree(login->username);
    rFree(login->password);
    rFree(login);
}

/*
    Drop every cached application-managed web user that no User row of the same name and role backs. This
    covers sessions made by application code calling webLogin directly, which rememberLogin never sees.
 */
static void reconcileUsers(WebHost *host, Db *db)
{
    WebUser      *user;
    const DbItem *row;
    RList        *stale;
    RName        *np;
    char         *name;
    int          next;

    stale = rAllocList(0, R_DYNAMIC_VALUE);
    for (ITERATE_NAMES(host->users, np)) {
        user = np->value;
        if (webUserHasCredential(user)) {
            continue;
        }
        row = dbFindOne(db, "User", DB_PROPS("username", user->username), NULL);
        if (!row || !smatch(user->role, dbField(row, "role"))) {
            rAddItem(stale, sclone(user->username));
        }
    }
    for (ITERATE_ITEMS(stale, name, next)) {
        webRemoveUser(host, name);
    }
    rFreeList(stale);
}

/*
    A User row whose username, password or role changes, or that is removed, drops the cached web user made
    from it, which destroys its sessions. The next login rebuilds it from what the database now holds.
    Users defined in web.json5 are not database users.
 */
static void checkLoginChange(WebHost *host, Db *db, DbModel *model, DbItem *item, DbParams *params, cchar *cmd,
                             int events)
{
    DbLogin *login;
    WebUser *user;
    cchar   *id, *username;
    bool    changed;

    (void) db;
    (void) model;
    (void) params;
    (void) events;

    if (!smatch(cmd, "remove")) {
        checkPublishedPassword(host, item);
    }
    if (smatch(cmd, "create")) {
        return;
    }
    id = dbField(item, "id");
    login = id ? rLookupName(dbLogins, id) : 0;
    if ((username = login ? login->username : dbField(item, "username")) == 0) {
        return;
    }
    if ((user = webLookupUser(host, username)) == 0 || webUserHasCredential(user)) {
        forgetLogin(id);
        return;
    }
    changed = smatch(cmd, "remove") || !smatch(user->role, dbField(item, "role"));
    if (login) {
        changed = changed || !smatch(login->username, dbField(item, "username")) ||
                  !smatch(login->password, dbField(item, "password"));
    }
    if (changed) {
        webRemoveUser(host, username);
        forgetLogin(id);
    }
}

static void userChanged(WebHost *host, Db *db, DbModel *model, DbItem *item, DbParams *params, cchar *cmd,
                        int events)
{
    checkLoginChange(host, db, model, item, params, cmd, events);
    reconcileUsers(host, db);
}

/*
    Report an account whose password is the published default. Such an account cannot log in.
    Older templates hashed the bare password; the password utility hashes username:realm:password.
 */
static void checkPublishedPassword(WebHost *host, const DbItem *item)
{
    cchar *hash, *username;
    bool  published;

    username = dbField(item, "username");
    hash = dbField(item, "password");
    if (!username || !hash) {
        return;
    }
    published = webCheckPassword(host, username, PUBLISHED_PASSWORD, hash);
#if ME_CRYPT_BCRYPT
    published = published || cryptCheckPassword(PUBLISHED_PASSWORD, hash);
#endif
    if (published) {
        rError("auth", "User \"%s\" has the published default password \"%s\" and cannot log in. "
               "Set a new password or remove the account.", username, PUBLISHED_PASSWORD);
    }
}

static void checkPublishedPasswords(WebHost *host)
{
    RList  *users;
    DbItem *item;
    int    next;

    if ((users = dbFind(ioto->db, "User", NULL, NULL)) == 0) {
        return;
    }
    for (ITERATE_ITEMS(users, item, next)) {
        checkPublishedPassword(host, item);
    }
    rFreeList(users);
}
#endif /* SERVICES_DATABASE */

#else
void dummyWeb(void)
{
}
#endif /* SERVICES_WEB */
/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
