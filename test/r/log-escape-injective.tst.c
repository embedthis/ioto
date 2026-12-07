/**
    log-escape-injective.tst.c - Log escaping must be injective and cover C1 controls and Unicode line breaks

    A literal backslash escape in logged data must not read as an escaped control byte, and a C1 control (lone
    0x9b, U+0085 NEL) or a Unicode line separator (U+2028/U+2029) must not reach the log raw.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

#include    "testme.h"
#include    "r.h"

static char *format(cchar *msg)
{
    static RBuf *buf;

    if (!buf) {
        buf = rAllocBuf(256);
    }
    rFormatLog(buf, "error", "web", msg);
    return sclone(rBufToString(buf));
}

static void testInjective(void)
{
    char *escaped, *literal;

    escaped = format("A\x1b" "B");
    literal = format("A\\x1bB");
    tmatch(escaped, "A\\x1bB\n");
    //  A literal backslash escape in request data must not log as an escaped control byte
    ttrue(!smatch(escaped, literal));
    rFree(escaped);
    rFree(literal);
}

static void testC1(void)
{
    char *text;

    //  Lone C1 CSI: an 8-bit terminal escape introducer
    text = format("A\x9b" "2JB");
    tmatch(text, "A\\x9b2JB\n");
    rFree(text);

    //  U+0085 NEL: a line terminator for Unicode-aware log readers
    text = format("A\xc2\x85" "B");
    ttrue(!scontains(text, "\xc2\x85"));
    rFree(text);

    //  U+2028 LINE SEPARATOR
    text = format("A\xe2\x80\xa8" "B");
    ttrue(!scontains(text, "\xe2\x80\xa8"));
    rFree(text);

    //  Ordinary UTF-8 is still copied unchanged
    text = format("caf\xc3\xa9");
    tmatch(text, "caf\xc3\xa9\n");
    rFree(text);
}

static void fiberMain(void *data)
{
    rSetLogFormat("%M", 1);
    testInjective();
    testC1();
    rStop();
}

int main(void)
{
    rInit(fiberMain, 0);
    rServiceEvents();
    rTerm();
    return 0;
}

/*
    Copyright (c) Michael O'Brien. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
