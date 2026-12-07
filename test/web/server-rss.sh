#!/usr/bin/env bash
#
#   server-rss.sh - Find this suite's server and sample its resident size. Sourced by the growth tests, not run.
#
#   Requires PORT. Defines PID and rss(). Skips where resident size is not a measure of leaks.
#

case "$(uname -s)" in
Darwin|Linux) ;;
*)  echo "SKIP: resident size is only sampled on macOS and Linux" ; exit 77 ;;
esac

# Use ss when lsof is unavailable.
if command -v lsof >/dev/null 2>&1 ; then
    PID=$(lsof -ti tcp:${PORT} -sTCP:LISTEN 2>/dev/null | head -1)
else
    PID=$(ss -Hltnp "sport = :${PORT}" 2>/dev/null | sed -n 's/.*pid=\([0-9]*\).*/\1/p' | head -1)
fi
if [ -z "$PID" ] ; then
    echo "✗ cannot find the server listening on ${PORT}"
    exit 1
fi

#   ASan quarantines freed memory, so a sanitized server grows without leaking
if [ -r "/proc/${PID}/exe" ] ; then
    EXE=$(readlink "/proc/${PID}/exe")
else
    EXE=$(ps -o comm= -p "$PID" 2>/dev/null)
    case "$EXE" in
    /*) ;;
    *)  EXE=$(command -v "$EXE") ;;
    esac
fi
if { nm "$EXE" ; nm -D "$EXE" ; } 2>/dev/null | grep -q 'asan_init' ; then
    echo "SKIP: the server is built with AddressSanitizer, so resident size does not measure leaks"
    exit 77
fi

rss() {
    ps -o rss= -p "$PID" 2>/dev/null | tr -d ' '
}
