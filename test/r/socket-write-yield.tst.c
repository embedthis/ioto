/**
    socket-write-yield.tst.c - A fiber writing to a peer that keeps up must share the event loop, and
    rSendFile must return when the file is shorter than the requested length

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "testme.h"
#include "r.h"

#if ME_UNIX_LIKE
#include <signal.h>
#include <sys/wait.h>
#include <fcntl.h>

/*********************************** Locals ***********************************/

#define WRITE_FOR       1500            //  Milliseconds the writer streams
#define TICK            20              //  Milliseconds between ticker events
#define MAX_GAP         250             //  Largest tolerated delay between ticks
#define WATCHDOG        20              //  Seconds before a hang is reported as a failure
#define BIG_FILE        ((Offset) 4 * 1024 * 1024 * 1024)

static RSocket *listener;
static RSocket *server;
static pid_t   drainer;
static int     accepted;
static int     writerDone;
static ssize   totalWritten;
static Ticks   lastTick, maxGap;
static int     ticks;
static char    bigPath[] = "/tmp/rswyXXXXXX";

/************************************ Code ************************************/

static void watchdog(int sig)
{
    static cchar msg[] = "writer never yielded or never returned\n";

    (void) sig;
    (void) !write(2, msg, sizeof(msg) - 1);
    if (drainer > 0) {
        kill(drainer, SIGKILL);
    }
    unlink(bigPath);
    _exit(1);
}

static void acceptFn(void *arg, RSocket *sp)
{
    (void) arg;
    server = sp;
    accepted = 1;
}

//  A peer that reads as fast as the kernel delivers, so the writer's send never has to wait
static void drain(int port)
{
    struct sockaddr_in addr;
    static char        buf[1 << 20];
    int                fd;

    fd = socket(AF_INET, SOCK_STREAM, 0);
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((ushort) port);
    if (connect(fd, (struct sockaddr*) &addr, sizeof(addr)) < 0) {
        _exit(2);
    }
    alarm(30);
    while (recv(fd, buf, sizeof(buf), 0) > 0) {
    }
    _exit(0);
}

static void tick(void *data)
{
    Ticks now, gap;

    (void) data;
    now = rGetTicks();
    gap = now - lastTick;
    if (gap > maxGap) {
        maxGap = gap;
    }
    lastTick = now;
    ticks++;
    if (!writerDone) {
        rStartEvent((REventProc) tick, NULL, TICK);
    }
}

static void writer(void *arg)
{
    static char buf[1 << 16];
    Ticks       end;
    ssize       nbytes;

    (void) arg;
    memset(buf, 'w', sizeof(buf));
    end = rGetTicks() + WRITE_FOR;
    while (rGetTicks() < end) {
        if ((nbytes = rWriteSocket(server, buf, sizeof(buf), rGetTicks() + 5 * TPS)) <= 0) {
            break;
        }
        totalWritten += nbytes;
    }
    writerDone = 1;
}

static void fileWriter(void *arg)
{
    ssize nbytes;
    int   fd;

    (void) arg;
    if ((fd = open(bigPath, O_RDONLY)) >= 0) {
        nbytes = rSendFile(server, fd, 0, (size_t) BIG_FILE, rGetTicks() + 60 * TPS);
        totalWritten = nbytes > 0 ? nbytes : 0;
        close(fd);
    }
    writerDone = 1;
}

static bool startPair(void)
{
    Ticks deadline;
    int   port;

    accepted = 0;
    writerDone = 0;
    totalWritten = 0;
    ticks = 0;
    maxGap = 0;
    listener = rAllocSocket();
    for (port = 23200; port < 23299; port++) {
        if (rListenSocket(listener, "127.0.0.1", port, (RSocketProc) acceptFn, NULL) == 0) {
            break;
        }
    }
    ttrue(port < 23299);
    if (port >= 23299) {
        rFreeSocket(listener);
        return 0;
    }
    if ((drainer = fork()) == 0) {
        drain(port);
    }
    deadline = rGetTicks() + 2000;
    while (!accepted && rGetTicks() < deadline) {
        rSleep(10);
    }
    ttrue(accepted);
    return accepted;
}

static void stopPair(void)
{
    kill(drainer, SIGKILL);
    waitpid(drainer, NULL, 0);
    drainer = 0;
    rFreeSocket(server);
    rFreeSocket(listener);
    server = listener = 0;
}

static void measure(RFiberProc fn, cchar *name)
{
    signal(SIGALRM, watchdog);
    alarm(WATCHDOG);
    lastTick = rGetTicks();
    rStartEvent((REventProc) tick, NULL, TICK);
    rSpawnFiber(name, fn, NULL);
    while (!writerDone) {
        rSleep(10);
    }
    alarm(0);
    //  A ticker that never ran waited for the whole transfer
    if (rGetTicks() - lastTick > maxGap) {
        maxGap = rGetTicks() - lastTick;
    }
    tinfo("%s wrote %lld bytes, %d ticks, longest gap %lld ms", name, (long long) totalWritten, ticks,
          (long long) maxGap);
}

static void testWriterYields(void)
{
    if (!startPair()) {
        return;
    }
    measure(writer, "writer");
    ttrue(totalWritten > 1024 * 1024);
    ttrue(maxGap < MAX_GAP, "rWriteSocket held the event loop for %lld ms", (long long) maxGap);
    stopPair();
}

static void testSendFileYields(void)
{
    int fd;

    if ((fd = mkstemp(bigPath)) < 0 || ftruncate(fd, (off_t) BIG_FILE) < 0) {
        tskip("Cannot create sparse file");
        return;
    }
    close(fd);
    if (!startPair()) {
        unlink(bigPath);
        return;
    }
    measure(fileWriter, "sendfile");
    ttrue(totalWritten > 1024 * 1024);
    ttrue(maxGap < MAX_GAP, "rSendFile held the event loop for %lld ms", (long long) maxGap);
    stopPair();
    unlink(bigPath);
}

/*
    The caller sized the transfer from fstat and the file was then truncated in place (log rotation,
    fopen "w" rewrite). rSendFile must return the short count rather than spin.
 */
static void testSendFileShortFile(void)
{
    char  path[] = "/tmp/rswsXXXXXX";
    ssize nbytes;
    int   fd;

    if ((fd = mkstemp(path)) < 0 || write(fd, "0123456789", 10) != 10) {
        tskip("Cannot create file");
        return;
    }
    if (!startPair()) {
        close(fd);
        unlink(path);
        return;
    }
    signal(SIGALRM, watchdog);
    alarm(5);
    nbytes = rSendFile(server, fd, 0, 100, rGetTicks() + 10 * TPS);
    alarm(0);
    ttrue(nbytes == 10, "rSendFile returned %lld for a 10 byte file", (long long) nbytes);
    close(fd);
    unlink(path);
    stopPair();
}

static void fiberMain(void *arg)
{
    (void) arg;
    testSendFileShortFile();
    testWriterYields();
    testSendFileYields();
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
#endif

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
