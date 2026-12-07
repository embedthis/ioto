/*
    cloexec.tst.c - Descriptors opened by the url module must not be inherited by an rRun child

    urlWriteFile reads from a FIFO fed by a helper thread. While urlWriteFile holds the FIFO open,
    the thread finds that descriptor and checks it is close-on-exec.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include    "test.h"

#if ME_UNIX_LIKE
#include    <pthread.h>
#include    <sys/stat.h>

/*********************************** Locals ***********************************/

#define MAX_FDS 256

static char  *HTTP;
static char  fifoPath[256];
static cchar *content = "cloexec upload body";

typedef struct FifoState {
    bool found;
    bool inheritable;
} FifoState;

/************************************ Code ************************************/

/*
    Find the descriptor, other than skip, open on the FIFO
 */
static int findFifoFd(struct stat *fifo, int skip)
{
    struct stat st;
    int         fd;

    for (fd = 3; fd < MAX_FDS; fd++) {
        if (fd != skip && fstat(fd, &st) == 0 && st.st_dev == fifo->st_dev && st.st_ino == fifo->st_ino) {
            return fd;
        }
    }
    return -1;
}

static void *feedFifo(void *arg)
{
    FifoState   *state;
    struct stat fifo;
    int         wfd, fd, i;

    state = arg;
    if ((wfd = open(fifoPath, O_WRONLY | O_CLOEXEC)) < 0) {
        return NULL;
    }
    fstat(wfd, &fifo);
    for (i = 0; i < 1000; i++) {
        if ((fd = findFifoFd(&fifo, wfd)) >= 0) {
            state->found = 1;
            state->inheritable = !(fcntl(fd, F_GETFD) & FD_CLOEXEC);
            break;
        }
        usleep(1000);
    }
    if (write(wfd, content, slen(content)) < 0) {
        state->found = 0;
    }
    close(wfd);
    return NULL;
}

static void testWriteFileCloexec(void)
{
    FifoState state;
    pthread_t thread;
    Url       *up;
    Json      *json;
    char      url[128];

    memset(&state, 0, sizeof(state));
    SFMT(fifoPath, "./cloexec-%d.fifo", getpid());
    unlink(fifoPath);
    if (mkfifo(fifoPath, 0600) < 0) {
        tfail("Cannot create fifo");
        return;
    }
    up = urlAlloc(0);
    ttrue(urlStart(up, "POST", SFMT(url, "%s/test/show", HTTP)) == 0);

    pthread_create(&thread, NULL, feedFifo, &state);
    ttrue(urlWriteFile(up, fifoPath) == (ssize) slen(content));
    pthread_join(thread, NULL);

    ttrue(state.found);
    tfalse(state.inheritable);

    ttrue(urlFinalize(up) == 0);
    json = urlGetJsonResponse(up);
    tmatch(jsonGet(json, 0, "body", 0), content);
    jsonFree(json);
    urlFree(up);
    unlink(fifoPath);
}

static void fiberMain(void *data)
{
    if (setup(&HTTP, NULL)) {
        testWriteFileCloexec();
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
#else
int main(void)
{
    return 0;
}
#endif /* ME_UNIX_LIKE */

/*
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
