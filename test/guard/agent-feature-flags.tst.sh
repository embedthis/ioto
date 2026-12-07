#!/usr/bin/env bash
#   The agent's own sources compile and resolve their web and crypt symbols with HTTP authentication or
#   bcrypt compiled out. test/web/feature-flags.tst.sh builds only the web command, not src/.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
CC=${CC:-cc}

case "$(uname -s)" in
    Darwin) RSP="$ROOT/projects/gmake2/tls-macosx.rsp" ;;
    Linux) RSP="$ROOT/projects/gmake2/tls-linux.rsp" ;;
    *) echo "SKIP: scratch builds are only scripted for macOS and Linux" ; exit 77 ;;
esac
[ -f "$RSP" ] || { echo "SKIP: $RSP not generated" ; exit 77 ; }
command -v "$CC" >/dev/null 2>&1 || { echo "SKIP: no C compiler" ; exit 77 ; }
command -v nm >/dev/null 2>&1 || { echo "SKIP: nm is not on PATH" ; exit 77 ; }

SOURCES="$ROOT/lib/webLib.c $ROOT/lib/cryptLib.c $ROOT/lib/websockLib.c"
for f in "$ROOT"/src/*.c ; do
    [ "$(basename "$f")" = esp32.c ] || SOURCES="$SOURCES $f"
done

work="$ROOT/test/guard/tmp/agent-feature-flags"
status=0
for flags in "-DME_WEB_HTTP_AUTH=0" "-DME_CRYPT_BCRYPT=0" ; do
    rm -fr "$work"
    mkdir -p "$work"
    built=1
    for f in $SOURCES ; do
        name=$(basename "$f" .c)
        #   Only link options in the response file go unused with -c; -w silences them
        if ! "$CC" -c -w -DME_VERSION='"0.0.0"' ${CPPFLAGS:-} $flags @"$RSP" -I"$ROOT/include" \
                -o "$work/$name.o" "$f" > "$work/$name.log" 2>&1 ; then
            echo "✗ $flags: $name.c does not compile"
            head -5 "$work/$name.log"
            built=0
            status=1
        fi
    done
    [ "$built" -eq 1 ] || continue
    nm -g "$work"/*.o 2>/dev/null | awk 'NF == 3 && $2 != "U" { print $3 }' | sort -u > "$work/defined"
    nm -g "$work"/*.o 2>/dev/null | awk 'NF == 2 && $1 == "U" { print $2 }' | grep -E '^_?(web|crypt)' | \
        sort -u > "$work/undefined"
    missing=$(comm -13 "$work/defined" "$work/undefined" | tr '\n' ' ')
    if [ -n "$missing" ] ; then
        echo "✗ $flags: unresolved $missing"
        status=1
    else
        echo "✓ $flags: the agent's sources compile and resolve their web and crypt symbols"
    fi
done
rm -fr "$work"
exit $status
