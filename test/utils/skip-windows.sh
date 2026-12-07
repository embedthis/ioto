#!/usr/bin/env bash
#
#   skip-windows.sh - Skip a group that cannot run on Windows
#
#   TestMe runs a group when its skip service exits 0. Soak and stress launch, track and signal a
#   background agent by pid, and upload.tst.c uses <dirent.h>; none of that is available on Windows.
#
if [ "${TESTME_OS}" = "windows" ] || [ "${OS}" = "Windows_NT" ]; then
    echo "skipped on Windows: this group launches and signals a background agent, which needs a POSIX process model"
    exit 1
fi
exit 0
