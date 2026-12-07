#!/usr/bin/env bash
#
#   verify.tst.sh - url --verify refuses a self-signed certificate that names the right host,
#   and accepts a certificate issued by the authority given with --ca
#
set -u

DIR=tmp/verify
command -v openssl >/dev/null 2>&1 || { echo "SKIP: openssl is required" ; exit 77 ; }

rm -fr "$DIR"
mkdir -p "$DIR"

openssl req -x509 -newkey rsa:2048 -nodes -days 1 -subj "/CN=localhost" \
    -addext "subjectAltName=DNS:localhost,IP:127.0.0.1" -keyout "$DIR/rogue.key" -out "$DIR/rogue.crt" 2>/dev/null
PORT=$((20000 + RANDOM % 20000))
openssl s_server -quiet -cert "$DIR/rogue.crt" -key "$DIR/rogue.key" -accept $PORT -www >/dev/null 2>&1 &
SERVER=$!
trap 'kill $SERVER 2>/dev/null' EXIT
sleep 1

FAIL=0
if url --timeout 10 --verify https://localhost:$PORT/ >/dev/null 2>&1 ; then
    echo "✗ url --verify accepted a self-signed certificate"; FAIL=1
else
    echo "✓ url --verify refused a self-signed certificate"
fi
if url --timeout 10 --ca ../certs/roots.crt --verify https://localhost:$PORT/ >/dev/null 2>&1 ; then
    echo "✗ url --ca roots.crt --verify accepted a self-signed certificate"; FAIL=1
else
    echo "✓ url --ca roots.crt --verify refused a self-signed certificate"
fi
if url --timeout 10 --ca ../certs/ca.crt --cert ../certs/test.crt --key ../certs/test.key --verify \
        https://localhost:3891/index.html >/dev/null 2>&1 ; then
    echo "✓ url --verify accepted a certificate issued by a trusted authority"
else
    echo "✗ url --verify refused the test server certificate issued by a trusted authority"; FAIL=1
fi
exit $FAIL
