#!/usr/bin/env bash
#   The authentication failure limit keys an IPv6 client by its /64 on every platform that can parse an
#   address, not only on Unix. Build webGetAddressKey as a non-Unix target preprocesses it (ME_UNIX_LIKE=0)
#   and check two addresses of one /64 share a key.
set -u

#   The check simulates a non-Unix build with POSIX socket headers, so it runs on the Unix hosts
case "$(uname -s)" in
MINGW* | MSYS* | CYGWIN*)
    echo "SKIP: needs POSIX socket headers" ; exit 77 ;;
esac

#   The module source, or the amalgamation where the test is vendored (agent/test/web)
SRC=${AUTH_SRC:-$( [ -f ../src/auth.c ] && echo ../src/auth.c || echo ../../lib/webLib.c )}
DIR=tmp/auth-ipv6-key
command -v cc >/dev/null 2>&1 || { echo "SKIP: no C compiler on PATH" ; exit 77 ; }
rm -fr "$DIR"
mkdir -p "$DIR"

#   The platform gate and the function under test, verbatim from the source
awk '/^#if ME_WIN_LIKE \|\| defined\(IN6_IS_ADDR_V4MAPPED\)$/ && !g { g = 1; n = 0 }
     g && n < 6 { print; n++ }' "$SRC" > "$DIR/gate.h"
awk '/^PUBLIC bool webGetAddressKey\(cchar \*address, char \*key, size_t keyLen\)$/,/^}$/' "$SRC" > "$DIR/fn.c"
[ -s "$DIR/fn.c" ] || { echo "✗ webGetAddressKey not found in $SRC" ; exit 1 ; }

cat > "$DIR/main.c" <<'C'
#include <stdio.h>
#include <string.h>
#include <stdbool.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#define ME_UNIX_LIKE 0
#define ME_WIN_LIKE 0
#define PUBLIC
typedef const char cchar;
static char *schr(const char *s, int c) { return strchr(s, c); }
static size_t slen(const char *s) { return s ? strlen(s) : 0; }
static void scopy(char *dest, size_t len, const char *src) { snprintf(dest, len, "%s", src); }
#include "gate.h"
#include "fn.c"
int main(void)
{
    char ka[64], kb[64];
    webGetAddressKey("2001:db8:1:2::1", ka, sizeof(ka));
    webGetAddressKey("2001:db8:1:2:ffff::9", kb, sizeof(kb));
    if (strcmp(ka, kb) != 0) {
        printf("✗ non-Unix build: one /64 gives distinct failure keys '%s' and '%s'\n", ka, kb);
        return 1;
    }
    printf("✓ non-Unix build: one /64 shares the failure key '%s'\n", ka);
    return 0;
}
C
cc -w -o "$DIR/t" "$DIR/main.c" -I"$DIR" || { echo "✗ cannot build the check" ; exit 1 ; }
"$DIR/t"
rc=$?
rm -fr "$DIR"
exit $rc
