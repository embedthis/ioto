#!/usr/bin/env bash
#   A stop signal that lands just before the event loop blocks must still stop the loop promptly. An interposer
#   raises SIGTERM immediately before the blocking kevent (macOS) or epoll_wait (Linux) call.
here=$(cd "$(dirname "$0")" && pwd)
os=$(uname -s)

case "$os" in
Darwin) rsp="$here/../projects/gmake2/tls-macosx.rsp" ;;
Linux) rsp="$here/../projects/gmake2/tls-linux.rsp" ;;
*)
    echo "Skipped: needs kevent or epoll interposition"
    exit 0
    ;;
esac
lib="$here/../build/bin/libr.a"
if [ ! -f "$lib" ] || [ ! -f "$rsp" ]; then
    echo "Skipped: build the runtime first"
    exit 0
fi
work="${TMPDIR:-/tmp}/r-wait-wakeup.$$"
cc="${CC:-cc}"
mkdir -p "$work"
trap 'rm -rf "$work"' EXIT

cat > "$work/main.c" <<'EOT'
#include "r.h"

static void late(void *arg) { }

static void start(void *arg)
{
    rStartEvent((REventProc) late, 0, 5000);
}

int main(void)
{
    Ticks started, elapsed;

    rInit((RFiberProc) start, 0);
    started = rGetTicks();
    rServiceEvents();
    elapsed = rGetTicks() - started;
    rTerm();
    printf("elapsed %d\n", (int) elapsed);
    return elapsed < 1000 ? 0 : 1;
}
EOT

if [ "$os" = Darwin ]; then
    cat > "$work/interpose.c" <<'EOT'
#include <signal.h>
#include <sys/event.h>
#define DYLD_INTERPOSE(_r, _o) __attribute__((used)) static struct { const void *r; const void *o; } \
    _interpose_##_o __attribute__((section("__DATA,__interpose"))) = { (const void*) &_r, (const void*) &_o };
static int fired;
static int raiseKevent(int kq, const struct kevent *cl, int nc, struct kevent *el, int ne, const struct timespec *ts)
{
    if (!fired && ne > 0) {
        fired = 1;
        raise(SIGTERM);
    }
    return kevent(kq, cl, nc, el, ne, ts);
}
DYLD_INTERPOSE(raiseKevent, kevent)
EOT
    "$cc" -dynamiclib -o "$work/interpose.dylib" "$work/interpose.c" || exit 1
    preload="DYLD_INSERT_LIBRARIES=$work/interpose.dylib"
else
    cat > "$work/interpose.c" <<'EOT'
#define _GNU_SOURCE
#include <dlfcn.h>
#include <signal.h>
#include <sys/epoll.h>
static int fired;
int epoll_wait(int fd, struct epoll_event *events, int max, int timeout)
{
    static int (*next)(int, struct epoll_event*, int, int);
    if (!next) {
        next = (int (*)(int, struct epoll_event*, int, int)) dlsym(RTLD_NEXT, "epoll_wait");
    }
    if (!fired) {
        fired = 1;
        raise(SIGTERM);
    }
    return next(fd, events, max, timeout);
}
EOT
    "$cc" -shared -fPIC -o "$work/interpose.so" "$work/interpose.c" -ldl || exit 1
    preload="LD_PRELOAD=$work/interpose.so"
fi

"$cc" -w -g -DR_USE_CONFIG=1 -I"$here/../src" -I"$here/../src/osdep" -I"$here/../src/uctx" -o "$work/main" \
    "$work/main.c" "$lib" @"$rsp" -lm || exit 1

if env "$preload" "$work/main"; then
    echo "✓ Stop signal before the notifier blocks wakes the loop"
else
    echo "✗ Stop signal before the notifier blocks was lost until the next timer"
    exit 1
fi
