/**
    run-child-fds.tst.c - rRun's child gets the pipe on stdout and stderr and does not read the server's stdin

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */
/********************************** Includes **********************************/

#include    "testme.h"
#include    "r.h"

/************************************ Code ************************************/

#if ME_UNIX_LIKE
//  With descriptors 0 and 1 free the pipe lands on them
static void runLowDescriptors(void)
{
    char *output;
    int  status, savedIn, savedOut;

    savedIn = dup(0);
    savedOut = dup(1);
    close(0);
    close(1);
    output = NULL;
    status = rRun("/bin/sh -c \"echo to-stdout; echo to-stderr >&2\"", &output);
    dup2(savedIn, 0);
    dup2(savedOut, 1);
    close(savedIn);
    close(savedOut);
    teqi(status, 0);
    ttrue(output && scontains(output, "to-stdout") && !scontains(output, "Bad file descriptor"));
    rFree(output);
}

static void runStdinIsNull(void)
{
    char *output;
    int  fds[2];

    //  Give the server a stdin with data; the child must not see it
    if (pipe(fds) < 0) {
        tfail("pipe");
        return;
    }
    dup2(fds[0], 0);
    close(fds[0]);
    if (write(fds[1], "server-stdin\n", 13) != 13) {
        tfail("write");
    }
    close(fds[1]);
    output = NULL;
    teqi(rRun("/bin/cat", &output), 0);
    ttrue(output && !scontains(output, "server-stdin"));
    rFree(output);
}

int main(void)
{
    rInit(0, 0);
    runLowDescriptors();
    runStdinIsNull();
    rTerm();
    return 0;
}
#else
int main(void) { return 0; }
#endif

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
