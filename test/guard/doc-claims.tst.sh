#!/usr/bin/env bash
#   The shipped user information and release notes state only what the code does. Each check pairs a
#   documented statement with the behaviour that makes it true. Skips where the user information is absent.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
PORT=4583
VER=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$ROOT/package.json" | head -1)
UI="$ROOT/doc/releases/$VER/user-information.md"
RN="$ROOT/doc/releases/$VER/release-notes.md"
TMP="$ROOT/test/guard/tmp/doc-claims"
status=0
PID=

if [ ! -f "$UI" ] || [ ! -f "$RN" ] ; then
    echo "✓ doc-claims: skipped, no user information or release notes for $VER in this tree"
    exit 0
fi

fail() {
    echo "✗ $1"
    status=1
}

stop() {
    if [ -n "$PID" ] ; then
        kill "$PID" 2>/dev/null
        wait "$PID" 2>/dev/null
        PID=
    fi
}
trap 'stop; rm -fr "$TMP"' EXIT

#
#   §4.2: route authorization is applied to the resolved request path, and a request target that is not
#   origin-form is refused. A relative target must not reach a file behind a role-protected route.
#
checkRequestTarget() {
    local hash body
    if [ ! -x "$ROOT/build/bin/web" ] || [ ! -x "$ROOT/build/bin/password" ] ; then
        echo "  [Skip] request target: build/bin/web and build/bin/password are not built"
        return
    fi
    if ! command -v curl >/dev/null 2>&1 || ! command -v nc >/dev/null 2>&1 ; then
        echo "  [Skip] request target: curl and nc are required"
        return
    fi
    if curl -s -o /dev/null "http://127.0.0.1:$PORT/" ; then
        fail "request target: port $PORT is already in use"
        return
    fi
    rm -fr "$TMP"
    mkdir -p "$TMP/site/admin"
    echo public > "$TMP/site/index.html"
    echo PROTECTED-BODY > "$TMP/site/admin/secret.html"
    hash=$("$ROOT/build/bin/password" --cipher blowfish --realm web --password 'S3cret-pass' admin |
        sed -n "s/.*password: '\(BF1:[^']*\)'.*/\1/p" | head -1)
    cat > "$TMP/web.json5" <<EOF
{ web: { documents: './site/', listen: ['http://127.0.0.1:$PORT'],
  auth: { realm: 'web', requireTlsForBasic: false, roles: { public: [], user: [], admin: ['user'] },
          users: { admin: { password: '$hash', role: 'admin' } } },
  routes: [ { match: '/admin/', role: 'admin', authType: 'basic', handler: 'file' }, { match: '', handler: 'file' } ] } }
EOF
    (cd "$TMP" && exec "$ROOT/build/bin/web" --config web.json5 > web.log 2>&1) &
    PID=$!
    for i in $(seq 1 50) ; do
        curl -s -o /dev/null "http://127.0.0.1:$PORT/index.html" && break
        sleep 0.2
    done
    if [ "$(curl -s -o /dev/null -w '%{http_code}' -u admin:S3cret-pass "http://127.0.0.1:$PORT/admin/secret.html")" != 200 ] ; then
        fail "request target: the protected file is not served to its role, so the check proves nothing"
    else
        body=$(printf 'GET admin/secret.html HTTP/1.1\r\nHost: x\r\nConnection: close\r\n\r\n' | nc -w 2 127.0.0.1 "$PORT")
        if echo "$body" | grep -q PROTECTED-BODY ; then
            fail "user information §4.2: relative request target 'admin/secret.html' served the admin-only file"
        fi
    fi
    stop
}

#
#   Release notes module versions match the vendored paks the archive ships
#
checkModuleVersions() {
    local line pk m v
    if [ ! -d "$ROOT/paks" ] ; then
        echo "  [Skip] module versions: paks/ is not present"
        return
    fi
    line=$(grep -m1 'Module versions:' "$RN")
    for pk in "$ROOT"/paks/*/package.json ; do
        m=$(basename "$(dirname "$pk")")
        v=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$pk" | head -1)
        if echo "$line" | grep -qw "$m" && ! echo "$line" | grep -q "$m $v[,.]" ; then
            fail "release notes list $(echo "$line" | grep -o "$m [0-9.]*[0-9]"), the vendored pak is $v"
        fi
    done
}

#
#   §7.3: every feature the user information says to compile out builds without it
#
checkCompileOut() {
    local cc def
    cc=${CC:-cc}
    command -v "$cc" >/dev/null 2>&1 || { echo "  [Skip] compile out: no C compiler" ; return ; }
    if ! "$cc" -fsyntax-only -w -I"$ROOT/include" "$ROOT/src/ai.c" "$ROOT/src/agent.c" 2>/dev/null ; then
        echo "  [Skip] compile out: $cc cannot compile src/ on this host"
        return
    fi
    for def in $(sed -n '/^### 7\.3/,/^## /p' "$UI" | grep -o 'ME_[A-Z_]*' | sort -u) ; do
        if ! "$cc" -fsyntax-only -w -I"$ROOT/include" "-D$def=0" "$ROOT/src/ai.c" "$ROOT/src/agent.c" 2>/dev/null ; then
            fail "user information §7.3 says to compile out $def, but src/ does not build with $def=0"
        fi
    done
}

#
#   Check the platform-specific flags documented in §7.1 against the generated release projects.
#
checkBuildFlags() {
    local mk cf lf flag opt proj
    mk="$ROOT/projects/gmake2/ioto.make"
    [ -f "$mk" ] || { echo "  [Skip] build flags: no generated makefiles" ; return ; }
    cf=$(awk '/config\),release_linux/{f=1} f && /^ALL_CFLAGS/{print; exit}' "$mk")
    lf=$(awk '/config\),release_linux/{f=1} f && /^ALL_LDFLAGS/{print; exit}' "$ROOT/apps/http/projects/gmake2/ioto-http.make")
    for flag in $(sed -n '/^### 7\.1/,/^### 7\.2/p' "$UI" | sed -n '/^```$/,/^```$/p' | grep -v '^```') ; do
        [ "$flag" = -ftrivial-auto-var-init=zero ] && flag='$(IOTO_AUTO_VAR_INIT)'
        if ! echo " $cf $lf " | grep -qF -- " $flag " ; then
            fail "user information §7.1 lists $flag, but the Linux release projects do not use it"
        fi
    done
    if grep -q 'Linux and macOS projects compile' "$UI" "$RN" ; then
        fail "user information or release notes say macOS projects carry the Linux flags; the macOS projects do not"
    fi
    for opt in $(sed -n '/^### 7\.1/,/^### 7\.2/p' "$UI" | grep -o '`/[A-Za-z:]*`' | tr -d '`' | sort -u) ; do
        for proj in "$ROOT"/apps/*/projects/vs2022/*.vcxproj ; do
            grep -q -- "<AdditionalOptions>.*$opt" "$proj" || fail "user information §7.1 says Windows links with $opt, ${proj#"$ROOT"/} does not"
        done
    done
}

checkStaleLimits() {
    if [ -f "$ROOT/test/web/route-trim-policy.tst.c" ] && grep -qE 'trim[^.]*ends in `/`' "$UI" "$RN" ; then
        fail "user information or release notes still state the trailing-'/' trim gap, which is fixed"
    fi
    if grep -qE 'typedef +ssize_t +ssize' "$ROOT/include/osdep.h" &&
        grep -qiE 'ssize.*always 64|always 64.*ssize' "$ROOT/doc/operations/claude-customer.md" ; then
        fail "the customer CLAUDE.md says ssize is always 64 bits; it is ssize_t, 32 bits on 32-bit targets"
    fi
}

checkProxies() {
    if grep -q '"web.proxies"' "$ROOT/lib/webLib.c" ; then
        grep -q 'web.proxies' "$UI" || fail "user information does not document web.proxies (deployment behind a reverse proxy)"
        grep -q 'web.proxies' "$RN" || fail "release notes do not mention web.proxies"
    fi
}

checkRequestTarget
checkModuleVersions
checkCompileOut
checkBuildFlags
checkStaleLimits
checkProxies

if [ $status -eq 0 ] ; then
    echo "✓ doc-claims: the checked user information and release note statements hold"
fi
exit $status
