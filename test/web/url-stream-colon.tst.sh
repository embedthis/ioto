#!/usr/bin/env bash
#   A decoded ':' in a URL path is refused where Win32 would read it as an alternate data stream separator and
#   is a plain name character elsewhere. Build hasBadPathChar as both kinds of target preprocess it
#   (ME_WIN_LIKE=1 and 0) and check the paths.
set -u

#   The module source, or the amalgamation where the test is vendored (agent/test/web)
SRC=${VALIDATE_SRC:-$( [ -f ../src/validate.c ] && echo ../src/validate.c || echo ../../lib/webLib.c )}
DIR=tmp/url-stream-colon
command -v cc >/dev/null 2>&1 || { echo "SKIP: no C compiler on PATH" ; exit 77 ; }
rm -fr "$DIR"
mkdir -p "$DIR"

#   The function under test, verbatim from the source
awk '/^static bool hasBadPathChar\(cchar \*path\)$/,/^}$/' "$SRC" > "$DIR/fn.c"
[ -s "$DIR/fn.c" ] || { echo "✗ hasBadPathChar not found in $SRC" ; exit 1 ; }

cat > "$DIR/main.c" <<'C'
#include <stdio.h>
#include <stdbool.h>
typedef const char cchar;
typedef unsigned char uchar;
#include "fn.c"

static int failures;

static void check(const char *path, bool expect)
{
    if (hasBadPathChar(path) != expect) {
        printf("✗ %s: expected %s\n", path, expect ? "refused" : "accepted");
        failures++;
    }
}

int main(void)
{
    check("/index.html", 0);
    check("/a/b.txt", 0);
    check("/a\\b", 1);
    check("/a\nb", 1);
    check("/a\x7f", 1);
#if ME_WIN_LIKE
    check("/note.txt:Zone.Identifier", 1);
    check("/x.bak:s", 1);
    check("/note.txt::$DATA", 1);
    check("/dir:/x", 1);
#else
    check("/note.txt:Zone.Identifier", 0);
#endif
    if (failures == 0) {
        printf("✓ ME_WIN_LIKE=%d\n", ME_WIN_LIKE);
    }
    return failures != 0;
}
C
rc=0
for win in 1 0 ; do
    cc -w -DME_WIN_LIKE=$win -o "$DIR/t$win" "$DIR/main.c" -I"$DIR" || { echo "✗ cannot build the check" ; rc=1 ; continue ; }
    "$DIR/t$win" || rc=1
done
rm -fr "$DIR"
exit $rc
