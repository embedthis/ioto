/*
    fd-cloexec.tst.c - Descriptors the web module opens are close-on-exec

    A command an embedder starts with rRun while a transfer is in flight must not inherit the
    document, the PUT temporary file and its directory, or an upload temporary file. Each request is
    parked mid-body so its descriptors are open while this process's descriptor table is inspected.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

/*********************************** Locals ***********************************/

#define ENDPOINT "http://127.0.0.1:4904"
#define MAX_FDS  256

/************************************ Code ************************************/

#if ME_UNIX_LIKE
/*
    Mark each descriptor a child process would inherit
 */
static void snapshot(bool *set)
{
    int fd, flags;

    for (fd = 3; fd < MAX_FDS; fd++) {
        flags = fcntl(fd, F_GETFD);
        set[fd] = flags >= 0 && !(flags & FD_CLOEXEC);
    }
}

/*
    Send the start of a request and leave the server reading its body, then require that nothing it
    opened since the baseline is inheritable. Complete the request afterwards.
 */
static void checkParked(cchar *head, cchar *rest, cchar *what)
{
    RSocket *sp;
    bool    baseline[MAX_FDS], now[MAX_FDS];
    char    buf[4096];
    int     fd;

    snapshot(baseline);
    if ((sp = rawConnect(ENDPOINT)) == 0) {
        tfail("Cannot connect");
        return;
    }
    rWriteSocket(sp, head, slen(head), rGetTicks() + 5 * TPS);
    rSleep(300);
    snapshot(now);
    for (fd = 3; fd < MAX_FDS; fd++) {
        if (now[fd] && !baseline[fd]) {
            tfail("%s: descriptor %d would be inherited by a child process", what, fd);
        }
    }
    rWriteSocket(sp, rest, slen(rest), rGetTicks() + 5 * TPS);
    buf[0] = '\0';
    rawRead(sp, buf, sizeof(buf), 1);
    ttrue(sstarts(buf, "HTTP/1.1 2"), "%s: the request completes, got '%.16s'", what, buf);
    rFreeSocket(sp);
}

static void testCloseOnExec(void)
{
    WebHost *host;

    host = startTestHost("{web: {documents: './site', listen: ['" ENDPOINT "'],"
                         " upload: {dir: './tmp'},"
                         " routes: [ {match: '/upload/', methods: ['DELETE', 'GET', 'PUT']},"
                         " {match: '/test/', handler: 'action', upload: true}, {} ]}}");
    if (!host) {
        return;
    }
    checkParked("PUT /upload/fd-cloexec.txt HTTP/1.1\r\nHost: x\r\nContent-Length: 10\r\nConnection: close\r\n\r\n01234",
                "56789", "PUT");

    checkParked("POST /test/show HTTP/1.1\r\nHost: x\r\nConnection: close\r\n"
                "Content-Type: multipart/form-data; boundary=B0\r\nContent-Length: 86\r\n\r\n"
                "--B0\r\nContent-Disposition: form-data; name=\"f\"; filename=\"a.txt\"\r\n\r\nAAAA",
                "AAAA\r\n--B0--\r\n", "upload");
    unlink("site/upload/fd-cloexec.txt");
    stopTestHost(host);
}
#endif

static void fiberMain(void *data)
{
#if ME_UNIX_LIKE
    testCloseOnExec();
#else
    tinfo("Descriptor inheritance is checked on Unix only");
#endif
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
