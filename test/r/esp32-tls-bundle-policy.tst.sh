#!/usr/bin/env bash
#
#   esp32-tls-bundle-policy.tst.sh - On ESP32 the certificate bundle must not displace the R verification policy
#
#   With no authority, outbound peers are verified against the ESP-IDF certificate bundle. esp_crt_bundle_attach
#   installs its own verify callback and a CA chain with no revocation list, so it must be attached before
#   verifyChain is installed, and verifyChain must call the bundle verifier and then apply the depth limit and
#   chain-wide revocation. A revocation list without an authority must be refused rather than silently dropped.
#   ESP-IDF cannot run on the host, so this is a source-level check.
#
here=$(cd "$(dirname "$0")" && pwd)

if [ -f "$here/../src/mbedtls.c" ]; then
    text=$(cat "$here/../src/mbedtls.c" "$here/../src/esp32.c")
elif [ -f "$here/../../lib/rLib.c" ]; then
    #   Vendored into the agent
    text=$(cat "$here/../../lib/rLib.c")
else
    echo "Skipped: no R source"
    exit 0
fi

echo "$text" | python3 -X utf8 -c '
import sys, re
s = sys.stdin.read()
a = s.index("static int configTls(Rtls *tp, bool server)\n{")
body = s[a:s.index("\n}\n", a)]
v = s.index("static int verifyChain(")
chain = s[v:s.index("\n}\n", v)]
install = body.find("mbedtls_ssl_conf_verify(&tp->conf, verifyChain")
attach = body.find("esp_crt_bundle_attach(")
hooked = re.search(r"static void customTls\([^)]*\)\n\{(.(?!\n\}\n))*esp_crt_bundle_attach", s, re.S) is not None
status = 0
if hooked:
    print("✗ the bundle is attached by the custom hook after verifyChain is installed and replaces it")
    status = 1
elif attach < 0 or attach > install:
    print("✗ esp_crt_bundle_attach must run in configTls before verifyChain is installed")
    status = 1
elif "esp_crt_verify_callback" not in chain:
    print("✗ verifyChain does not call the bundle verifier")
    status = 1
else:
    print("✓ R policy and the ESP32 bundle verifier both run")
if not re.search(r"revokeFile && !tp->caFile", body):
    print("✗ a revocation list without a certificate authority is accepted")
    status = 1
else:
    print("✓ a revocation list without an authority is refused")
sys.exit(status)
'
