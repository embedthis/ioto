#!/usr/bin/env bash
#
#   agent-cleanup.sh - Tidy a scenario group after its run
#
#   The agent's log is kept; its tail is printed on failure.
#
if [ "${TESTME_SUCCESS}" != "1" ] && [ -s ioto.log ] ; then
    echo "----- ioto.log (last 40 lines)"
    tail -40 ioto.log
fi

rm -f state/tmp/* state/site/upload/* .pidfile
exit 0
