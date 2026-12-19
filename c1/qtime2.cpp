// qtime2.obj: AscFtime, a time stamp as text for the listing/PCH header.
// Status: src/c1/qtime2.md.
#include "c1.h"
#include <time.h>

#define C1_FILE "qtime2.c"

/* local declarations: to merge into the shared headers */
extern "C" char* __fastcall AscFtime(__time64_t t);                                        // 0x10a1cef0 (@AscFtime@8)

// ctime's "Www Mmm dd hh:mm:ss yyyy" is rearranged into "Www Mmm dd yyyy hh:mm:ss"
// @ 0x10a1cef0
extern "C" char* __fastcall AscFtime(__time64_t t)
{
    static char s_date[26] = "......Unknown date......";     // 0x10a8ca04
    char buf[26];

    if (_ctime64_s(buf, sizeof buf, &t) == 0) {
        memcpy(s_date, buf, 26);
        if (buf[8] == '0')
            s_date[8] = ' ';
        memcpy(&s_date[0x0b], &buf[0x14], 4);       // year
        memcpy(&s_date[0x10], &buf[0x0b], 4);       // hh:m
        memcpy(&s_date[0x14], &buf[0x0f], 4);       // m:ss
    }
    return s_date;
}
