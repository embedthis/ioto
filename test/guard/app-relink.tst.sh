#!/usr/bin/env bash
#
#   app-relink.tst.sh - An app binary is relinked when libioto.a changes
#
#   The apps link libioto.a from another premake workspace, so their generated makefiles carry no
#   dependency on it unless the top-level Makefile supplies one. "make -n -W libioto.a" asks each app
#   makefile whether it would relink (-W is not passed to sub-makes, so the top-level make cannot be asked).
#
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BIN="$ROOT/build/bin"
status=0

if [ ! -f "$BIN/.config" ] || [ ! -f "$BIN/libioto.a" ] ; then
    echo "✓ app-relink: skipped, no build in build/bin"
    exit 0
fi
case "$(uname -s)" in
Darwin|Linux|FreeBSD) ;;
*) echo "✓ app-relink: skipped, no gmake2 build on $(uname -s)" ; exit 0 ;;
esac

#   Ask about the configuration build/bin actually holds
CONFIG=$(cat "$BIN/.config")
OPTIMIZE=${CONFIG%_*}

for app in blank http unit ; do
    if [ ! -f "$BIN/ioto-$app" ] ; then
        echo "✓ app-relink: skipped, ioto-$app is not built"
        exit 0
    fi
done

#   The link dependency the top-level Makefile gives the app makefiles, if any
top=$(env -u MAKEFLAGS -u MFLAGS -u MAKELEVEL -u LDDEPS \
    make -n --no-print-directory -C "$ROOT" OPTIMIZE="$OPTIMIZE" apps 2>&1)
deps=$(echo "$top" | sed -n 's/.* LDDEPS=\([^ ]*\).*/\1/p' | head -1)

appMake() {     # app [make args]
    local app=$1 ; shift
    env -u MAKEFLAGS -u MFLAGS -u MAKELEVEL -u LDDEPS \
        make -n --no-print-directory -C "$ROOT/apps/$app/projects/gmake2" -f "ioto-$app.make" \
        config="$CONFIG" ${deps:+LDDEPS="$deps"} "$@" 2>&1
}

for app in blank http unit ; do
    if appMake $app | grep -q "Link\] ioto-$app" ; then
        echo "✓ app-relink: skipped, ioto-$app is not up to date with $CONFIG"
        continue
    fi
    if appMake $app -W "$BIN/libioto.a" | grep -q "Link\] ioto-$app" ; then
        echo "✓ ioto-$app relinks when libioto.a changes"
    else
        echo "✗ ioto-$app is not relinked when libioto.a changes"
        status=1
    fi
done
exit $status
