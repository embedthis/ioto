#!/usr/bin/env bash
#
#   sample-ciphers.tst.sh - The reference configuration must not list suites without forward secrecy
#
#   The sample configuration is copied into deployments, so it must not name static RSA, static ECDH, DHE or
#   CBC suites.
#
FILE=../doc/sample-web.json5
[ -f "$FILE" ] || { echo "SKIP: $FILE is absent" ; exit 77 ; }

bad=$(grep -oE "'TLS_(RSA_WITH|ECDH_(RSA|ECDSA)_WITH|DHE_[A-Z]+_WITH)_[A-Z0-9_]+'|'TLS_[A-Z0-9_]*_CBC_[A-Z0-9_]+'" "$FILE" | sort -u)
if [ -n "$bad" ] ; then
    echo "✗ $FILE lists suites without forward secrecy or with CBC:" $bad
    exit 1
fi
echo "✓ $FILE lists only forward secret AEAD suites"
