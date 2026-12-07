/*
    device-names.tst.c - webIsDeviceName names every Win32 reserved device

    On Windows pickFile refuses a request path naming a device before stat or open can touch it. The predicate is
    compiled on every platform, so this runs anywhere. It must know CONIN$, CONOUT$ and the superscript forms
    COM1-3 / LPT1-3, as UTF-8 and as the Windows-1252 single byte the ANSI file APIs see.

    Copyright (c) All Rights Reserved. See details at the end of the file.
 */

/********************************** Includes **********************************/

#include "test.h"

/************************************ Code ************************************/

static void testDeviceNames(void)
{
    ttrue(webIsDeviceName("/CON"));
    ttrue(webIsDeviceName("/dir/com1.txt"));
    ttrue(webIsDeviceName("/LPT9"));
    tfalse(webIsDeviceName("/index.html"));
    tfalse(webIsDeviceName("/COM10"));
    tfalse(webIsDeviceName("/console"));
    tfalse(webIsDeviceName("/COMx"));

    //  Console handles
    ttrue(webIsDeviceName("/CONIN$"), "CONIN$ is a device");
    ttrue(webIsDeviceName("/conout$.txt"), "CONOUT$ is a device");
    tfalse(webIsDeviceName("/CONIN"));
    tfalse(webIsDeviceName("/CONIN$$"));

    //  Superscript digits: "/COM%B9" decodes to the cp1252 byte, "/COM%C2%B9" to UTF-8
    ttrue(webIsDeviceName("/COM\xb9"), "COM superscript one (cp1252) is a device");
    ttrue(webIsDeviceName("/lpt\xb2.log"), "LPT superscript two (cp1252) is a device");
    ttrue(webIsDeviceName("/COM\xc2\xb3"), "COM superscript three (UTF-8) is a device");
    ttrue(webIsDeviceName("/LPT\xc2\xb9:stream"), "LPT superscript one (UTF-8) is a device");
    tfalse(webIsDeviceName("/COM\xc2\xb4"));
    tfalse(webIsDeviceName("/COM\xb4"));
    tfalse(webIsDeviceName("/COM\xc3\xb9"));
}

static void fiberMain(void *arg)
{
    testDeviceNames();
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
    Copyright (c) Embedthis Pty Ltd. All Rights Reserved.
    This is proprietary software and requires a commercial license from the author.
 */
