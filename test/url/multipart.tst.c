/*
    multipart.tst.c - urlUpload chooses a multipart boundary that the uploaded content cannot predict

    Content that carries a time-derived delimiter for each millisecond of a short window must not be able to
    end the file part early and inject a part of its own. /test/show echoes the parts the server parsed.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

static char *HTTP;

/************************************ Code ************************************/

static bool writeSpray(cchar *path)
{
    RBuf *buf;
    Time now, t;
    bool ok;

    buf = rAllocBuf(0);
    rPutStringToBuf(buf, "ordinary file data");
    now = rGetTime();
    for (t = now - 1000; t < now + 3000; t++) {
        rPutToBuf(buf, "\r\n--BOUNDARY--%lld\r\nContent-Disposition: form-data; name=\"injected\"; "
                  "filename=\"injected.txt\"\r\n\r\nX", (long long) t);
    }
    ok = rWriteFile(path, rGetBufStart(buf), rGetBufLength(buf), 0600) == (ssize) rGetBufLength(buf);
    rFreeBuf(buf);
    return ok;
}

static void testBoundaryUnpredictable(void)
{
    Url   *up;
    RList *files;
    Json  *json;
    char  url[128], *path;

    path = rGetTempFile(NULL, "url-multipart");
    ttrue(writeSpray(path), "Write the upload content");
    up = urlAlloc(0);
    files = rAllocList(0, 0);
    rAddItem(files, path);
    teqi(urlStart(up, "POST", SFMT(url, "%s/test/show", HTTP)), 0, "Start the upload");
    teqi(urlUpload(up, files, NULL, NULL), 0, "Upload the file");
    teqi(urlGetStatus(up), 200, "The upload is accepted");
    ttrue(up->boundary && !sstarts(up->boundary, "--BOUNDARY--"), "The boundary is not time-derived");
    json = urlGetJsonResponse(up);
    ttrue(json != 0, "The server reports what it received");
    if (json) {
        ttrue(jsonGet(json, 0, "uploads[1]", 0) == 0, "The server sees only the file part that was sent");
        ttrue(!scontains(jsonString(json, 0), "injected.txt"), "Content cannot inject a part of its own");
        jsonFree(json);
    }
    rFreeList(files);
    urlFree(up);
    unlink(path);
    rFree(path);
}

static void fiberMain(void *data)
{
    if (setup(&HTTP, NULL)) {
        testBoundaryUnpredictable();
    }
    rFree(HTTP);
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
    This software is distributed under a commercial license. Consult the LICENSE.md
    distributed with this software for full details and copyrights.
 */
