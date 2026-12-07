#!/usr/bin/env bash
#   Non-growable VM fiber stacks (-DME_FIBER_GROWABLE_STACK=0, the default on RTOS ports with VM stacks) have no guard
#   page. A fiber that runs off the bottom of its stack must be reported (R_MEM_STACK, exit 7) and must not silently
#   overwrite the live stack of the adjacent fiber.
here=$(cd "$(dirname "$0")" && pwd)

case "$(uname -s)" in
MINGW* | MSYS* | CYGWIN*)
    echo "Skipped: Windows fibers allocate their own stacks"
    exit 0
    ;;
esac

if [ -f "$here/../src/r.c" ]; then
    inc="-I$here/../src -I$here/../src/osdep -I$here/../src/uctx"
    files=""
    for f in buf event fiber fs hash list log mem printf r run socket string thread time unix wait ; do
        files="$files $here/../src/$f.c"
    done
    files="$files $here/../src/uctx/uctxLib.c $here/../src/uctx/uctxAssembly.S"
else
    #   Vendored into the agent, which builds the runtime from its amalgamation
    inc="-I$here/../../include"
    files="$here/../../lib/rLib.c $here/../../lib/uctxLib.c $here/../../lib/uctxAssembly.S"
fi
work="${TMPDIR:-/tmp}/r-fiber-vm-nogrow.$$"
cc="${CC:-cc}"

mkdir -p "$work"
cat > "$work/main.c" <<'EOT'
#include "r.h"

static char *top[2], *bot[2];

static void handler(int cause, size_t size)
{
    (void) size;
    _exit(cause == R_MEM_STACK ? 7 : 8);
}

static void victim(void *arg)
{
    (void) arg;
    top[0] = rGetFiberStack();
    bot[0] = top[0] - rGetFiberStackSize();
    rSleep(60 * 1000);
}

static void runaway(void *arg)
{
    (void) arg;
    top[1] = rGetFiberStack();
    bot[1] = top[1] - rGetFiberStackSize();
    //  A too-deep call chain writes below the stack bottom
    memset(bot[1] - 64, 0x5A, 64);
    //  Yield: the guard check runs here
    rSleep(10);
    printf("overflow not reported\n");
    fflush(stdout);
    _exit(1);
}

static void fiberMain(void *arg)
{
    (void) arg;
    rSpawnFiber("victim", victim, 0);
    rSpawnFiber("runaway", runaway, 0);
    rSleep(60 * 1000);
}

int main(void)
{
    rSetMemHandler(handler);
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
    return 0;
}
EOT

"$cc" -w -g -DR_USE_CONFIG=1 -DME_COM_SSL=0 -DME_COM_OPENSSL=0 -DME_COM_MBEDTLS=0 -DME_DEBUG=0 \
    -DME_FIBER_VM_STACK=1 -DME_FIBER_GROWABLE_STACK=0 $inc -o "$work/guard" "$work/main.c" $files -lm -lpthread \
    2>"$work/build.log" || { echo "✗ build failed: $(head -5 "$work/build.log")"; rm -rf "$work"; exit 1; }
"$work/guard" >/dev/null 2>&1
rc=$?
rm -rf "$work"
if [ $rc -ne 7 ]; then
    echo "✗ overflow of a non-growable VM fiber stack was not reported (status $rc, expected 7)"
    exit 1
fi
echo "✓ overflow of a non-growable VM fiber stack is reported"
exit 0
