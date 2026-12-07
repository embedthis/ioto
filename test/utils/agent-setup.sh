#!/usr/bin/env bash
#
#   agent-setup.sh - Start the agent for a scenario group and hold it open until TestMe stops it
#
#   Runs in the group directory after agent-prep.sh. Never adopts a running server: the soak needs a known
#   baseline. The pid goes to .pidfile so tests sample this process, not every ioto-unit by name.
#
set -m

PIDFILE=.pidfile
PROBE=index.html
ENDPOINT=$(json 'listen[0]' state/config/web.json5)

if [ -z "$ENDPOINT" ] ; then
    echo "Error: cannot read listen[0] from state/config/web.json5. Did agent-prep.sh run?" >&2
    exit 1
fi

#
#   Test the status, not curl's exit code: a sandbox that refuses sendfile can withhold the body.
#
probe() {
    [ "$(curl -s -o /dev/null -w '%{http_code}' --max-time 2 "${ENDPOINT}/${PROBE}" 2>/dev/null)" = "200" ]
}

#
#   Kill a stale agent from a previous run, only if its pid still belongs to ioto-unit.
#
if [ -f "$PIDFILE" ] ; then
    STALE=$(cat "$PIDFILE" 2>/dev/null)
    case "$STALE" in
    ''|*[!0-9]*) ;;
    *)
        case "$(ps -p "$STALE" -o command= 2>/dev/null)" in
        *ioto-unit*)
            kill -9 "$STALE" 2>/dev/null
            sleep 0.3
            ;;
        esac
        ;;
    esac
    rm -f "$PIDFILE"
fi

if probe ; then
    echo "Error: something already answers on ${ENDPOINT}. This group must start its own agent." >&2
    lsof -nP -iTCP:"${ENDPOINT##*:}" -sTCP:LISTEN >&2 2>/dev/null
    exit 1
fi

ioto-unit &
PID=$!
echo "$PID" > "$PIDFILE"

#
#   SIGTERM first so the database closes cleanly. Installed before the readiness wait because TestMe may
#   stop this script within a second.
#
stopAgent() {
    kill -TERM "$PID" 2>/dev/null
    for i in 1 2 3 4 5 6 7 8 9 10 ; do
        kill -0 "$PID" 2>/dev/null || break
        sleep 0.5
    done
    kill -9 "$PID" 2>/dev/null
    rm -f "$PIDFILE"
}

#   Being asked to stop is success; an exit of our own keeps its status
trap 'stopAgent; exit 0' SIGINT SIGTERM SIGQUIT
trap stopAgent EXIT

# Wait for the agent to answer so tests cannot race the startup
for i in $(seq 1 100) ; do
    if probe ; then
        break
    fi
    if ! kill -0 "$PID" 2>/dev/null ; then
        echo "Error: ioto-unit exited immediately. See ioto.log" >&2
        tail -20 ioto.log 2>/dev/null >&2
        exit 1
    fi
    sleep 0.1
done
if ! probe ; then
    echo "Error: ioto-unit did not answer on ${ENDPOINT}/${PROBE} within 10 seconds" >&2
    exit 1
fi

wait "$PID"
