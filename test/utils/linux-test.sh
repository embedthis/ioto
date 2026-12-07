#!/bin/bash
#
#   linux-test.sh - Build and run the suite inside the Linux test container.
#
#   Invoked by bin/test-linux.sh. /src is the host tree (read only), /work a container volume. The tree is
#   staged into /work because build/bin is not per platform and a Linux build in place would overwrite the
#   macOS binaries. Arguments are passed to tm; with none, the whole suite runs.
#
set -u

if [ ! -d /src ] || [ ! -d /work ] ; then
    echo "      [Error] linux-test.sh runs inside the test container only" >&2
    exit 255
fi

#
#   Runs twice: as root to stage the tree, then as an unprivileged user (like the CI runner) to build and
#   test. As root the server drops to web.user and cannot write the root-staged tree, failing PUT and
#   upload tests. IOTO_LINUX_ROOT=1 stays root, which exercises the privilege-drop paths.
#
if [ -z "${IOTO_LINUX_STAGED:-}" ] ; then
    #
    #   Exclude .testme (cached host binaries would look up to date), .local.mk (host-only targets) and
    #   apps/*/state (host run state). --delete-excluded removes stale excluded files; the Linux build and
    #   TestMe cache are protected explicitly.
    #
    echo "       [Run] stage /src into /work"
    rsync -a --delete --delete-excluded \
        --filter 'protect /build/' \
        --filter 'protect .testme/' \
        --exclude '.git' \
        --exclude '.local.mk' \
        --exclude '.testme' \
        --exclude '.testme-pidfile' \
        --exclude '.DS_Store' \
        --exclude 'build' \
        --exclude 'node_modules' \
        --exclude 'doc' \
        --exclude 'apps/*/state' \
        /src/ /work/ || exit 255

    if [ -z "${IOTO_LINUX_ROOT:-}" ] ; then
        echo "       [Run] hand /work to ubuntu and drop root"
        chown -R ubuntu:ubuntu /work || exit 255
        exec setpriv --reuid=ubuntu --regid=ubuntu --init-groups \
            env HOME=/home/ubuntu IOTO_LINUX_STAGED=1 PATH="$PATH" \
            bash "$0" ${1+"$@"}
    fi
fi

cd /work || exit 255

#
#   Ubuntu 24.04 ships a vendor-patched OpenSSL 3.0, below the runtime's 3.5 floor, so opt in as CI does.
#
export CPPFLAGS="${CPPFLAGS:+${CPPFLAGS} }-DME_R_TLS_VENDOR_OPENSSL=1"

echo "       [Run] make OPTIMIZE=debug [linux]"
make OPTIMIZE=debug || exit 255

# The image is arm64 and the CI runner x86_64, so report what was exercised
echo "      [Info] $(uname -s) $(uname -m), gcc $(gcc -dumpversion 2>/dev/null), $(openssl version 2>/dev/null)"

./bin/prep-test.sh || exit 255

if [ $# -eq 0 ] ; then
    set -- test
fi

# Rebuild cached tests when their statically linked library changes.
if [ -n "$(find test -type f -perm -u+x ! -newer build/bin/libioto.a -print -quit 2>/dev/null)" ] ; then
    echo "      [Info] library is newer than the test binaries - rebuilding"
    set -- --rebuild "$@"
fi
echo "       [Run] tm $*"
tm "$@"
