#!/usr/bin/env bash
#
#   prep.sh - Build the shared agent fixture without web.auth.login
#
set -e
../utils/agent-prep.sh
grep -v "^ *login: '/api/public/login'," state/config/web.json5 > state/config/web.json5.tmp
mv state/config/web.json5.tmp state/config/web.json5
if grep -q "login:" state/config/web.json5 ; then
    echo "Error: web.auth.login is still configured" >&2
    exit 1
fi
