#!/usr/bin/env bash
#
#   fortify-alloc-size.tst.sh - _FORTIFY_SOURCE must bound copies into R heap blocks
#
#   The R allocators carry alloc_size so the compiler can size an rAlloc() block and turn a memcpy into one into
#   __memcpy_chk. Compile a probe at the release fortify level, require the fortified call, then run it: a
#   12-byte copy into rAlloc(8) must trap.
#
#   _FORTIFY_SOURCE is a glibc and Darwin libc feature. The Windows runtime is built with MSVC, which has none.
case "$(uname -s)" in
MINGW* | MSYS* | CYGWIN*)
    echo "Skipped: Windows has no _FORTIFY_SOURCE"
    exit 0
    ;;
esac
here=$(cd "$(dirname "$0")" && pwd)

if [ -f "$here/../src/r.h" ]; then
    inc="-I$here/../src -I$here/../src/osdep -I$here/../src/uctx"
else
    #   Vendored into the agent
    inc="-I$here/../../include"
fi
cc="${CC:-cc}"
work=$(mktemp -d "${TMPDIR:-/tmp}/r-fortify.XXXXXX")
trap 'rm -rf "$work"' EXIT

cat > "$work/use.c" <<'C'
#include "r.h"
int main(int argc, char **argv) {
    char *p = rAlloc(8);
    memcpy(p, argv[1], slen(argv[1]));
    return p[0] == 0;
}
C
cat > "$work/alloc.c" <<'C'
#include <stdlib.h>
void *rAllocMem(size_t size) { return malloc(size); }
size_t slen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
C

if ! $cc -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3 $inc -DME_COM_OPENSSL=0 -DME_COM_MBEDTLS=0 -w \
        -c "$work/use.c" -o "$work/use.o" ; then
    echo "✗ probe does not compile"
    exit 1
fi
if ! $cc -w -c "$work/alloc.c" -o "$work/alloc.o" || ! $cc -w "$work/use.o" "$work/alloc.o" -o "$work/probe" ; then
    echo "✗ probe does not link"
    exit 1
fi
status=0
if ! nm "$work/use.o" | grep -q '__memcpy_chk' ; then
    echo "✗ memcpy into rAlloc(8) is not fortified (rAllocMem lacks alloc_size)"
    status=1
fi
if sh -c '"$1" 123456789012' probe "$work/probe" >/dev/null 2>&1 ; then
    echo "✗ a 12-byte copy into rAlloc(8) ran to completion"
    status=1
fi
[ $status = 0 ] && echo "✓ R heap copies are bounds-checked"
exit $status
