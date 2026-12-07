#!/usr/bin/env bash
#   App templates must name the published test certificate and key only under the dev profile.
#   A top-level tls.certificate/tls.key applies to every profile, so a prod build serves the
#   published key. apps/unit is the loopback test harness and is exempt.
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
JSON="${JSON:-$ROOT/build/bin/json}"
status=0
if [ ! -x "$JSON" ] ; then
    echo "✓ prod-test-key: skipped, build/bin/json not built" ; exit 0
fi
for file in "$ROOT"/apps/*/ioto.json5 ; do
    app=$(basename "$(dirname "$file")")
    [ "$app" = unit ] && continue
    for prop in tls.certificate tls.key conditional.profile.prod.tls.certificate conditional.profile.prod.tls.key ; do
        value=$("$JSON" "$prop" "$file" 2>/dev/null)
        case "$value" in
        *test.crt|*test.key|*self.crt|*self.key|*ec.key|*ec.crt)
            echo "✗ apps/$app/ioto.json5: $prop = $value applies outside the dev profile" >&2
            status=1 ;;
        esac
    done
done
[ $status = 0 ] && echo "✓ published test pair is named only under conditional.profile.dev"
exit $status
