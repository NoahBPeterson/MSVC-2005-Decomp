// c2.dll unicode.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\unicode.obj): wide-character / code page
// helpers. First draft: see unicode.md.
#include "c2.h"
#include <stdio.h>
#include <io.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

// 10bf7d20 GetMsgW: the (preloaded) text of message `id`, or an empty string
__declspec(noinline) unsigned short* __fastcall GetMsgW(unsigned int id)
{
    MSGENT* m;
    preload_msgs();
    for (m = MSGTAB; m->id != 0; m++)
        if ((unsigned)m->id == id)
            break;
    if (m->str == 0)
        return (unsigned short*)L"";
    return m->str;
}

// 10bf7d50 IsConsole: is the stdio stream a character device in console mode?
int __fastcall IsConsole(FILE* f)
{
    void* h = (void*)_get_osfhandle(_fileno(f));
    unsigned long mode;
    if ((GetFileType(h) & 0xffff7fff) != 2)
        return 0;
    return GetConsoleMode(h, &mode) != 0;
}

// 10bf7d90 UncMaxStrLenInCodepage: bytes needed to encode the wide string in code page cp, terminator included
int __fastcall UncMaxStrLenInCodepage(unsigned cp, const unsigned short* s)
{
    CPINFO_ info;
    GetCPInfo(cp, &info);
    return (int)wcslen(s) * (int)info.MaxCharSize + 1;
}

// 10bf7de0 UncStrIsUTF8: does the string have a non-ASCII byte?
int __fastcall UncStrIsUTF8(const char* s)
{
    unsigned char c;
    for (c = (unsigned char)*s; c != 0; c = (unsigned char)*++s)
        if (c >= 0x80)
            return 1;
    return 0;
}
