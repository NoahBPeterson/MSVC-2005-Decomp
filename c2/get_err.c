// c2.dll get_err.obj (F:\SP\vctools\compiler\utc\src\Common\get_err.c): localized message lookup from the clui.dll
// string-table resources. First draft: see get_err.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)
#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\Common\\get_err.c"

// 10b02850 preload_msgs: copy every message of MSGTAB out of the resource into a heap string (once)
void __fastcall preload_msgs(void)
{
    MSGENT* m;
    unsigned short* s;
    unsigned short* e;
    unsigned n;
    unsigned short* d;
    unsigned short* t;

    if (PreloadedMsgs)
        return;
    m = MSGTAB;
    PreloadedMsgs = 1;
    for (; m->id != 0; m++) {
        s = get_msg(m->id, 0);
        if (s == 0)
            continue;
        t = s + 1;
        for (e = s; *e++ != 0; )
            ;
        n = (unsigned)(e - t) * 2 + 2;
        d = (unsigned short*)p2malloc(n);
        memcpy(d, s, n);
        m->str = d;
    }
}

// 10b028c0 get_msg: message `msg` of clui.dll's string table (RT_STRING blocks of 16; the block id is (msg>>4)+1)
unsigned short* __fastcall get_msg(int unused, int msg)
{
    unsigned short* p;
    int n;
    void* hRes;

    if (UIHandle == 0
        && (CluiPath == 0 || (UIHandle = LoadLibraryExW(CluiPath, 0, 2)) == 0)
        && (UIHandle = LoadCLUI(0, 0)) == 0) {
        print(L"fatal error C1510: Cannot load language resource clui.dll.\n");
        ExitP2(0);
        __assume(0);
    }
    hRes = FindResourceW(UIHandle, (const unsigned short*)(unsigned)(unsigned short)((msg >> 4) + 1),
                         (const unsigned short*)6);
    p = (unsigned short*)LoadResource(UIHandle, hRes);
    if (p == 0)
        return L"";
    for (n = msg % 16; n != 0; n--)
        p += *p + 1;
    if (*p == 0)
        return L"";
    return get_message(p + 1);
}

// 10b02970 get_message: copy a resource string into MsgBuf, translating \n and \t escapes
unsigned short* __fastcall get_message(unsigned short* res)
{
    unsigned short c;
    unsigned short* d;

    for (d = MsgBuf; ; ) {
        c = *res;
        if (c == 0) {
            *d = 0;
            return MsgBuf;
        }
        if (c == '\\') {
            if (d >= &MsgBuf[0x180]) {
                Nerrors++;
                fatal(1, ICE_FILE, 0x9b);
            }
            res++;
            if (*res == 'n')
                *d++ = 10;
            else if (*res == 't')
                *d++ = 9;
            else
                *d++ = '\\';
        }
        if (d >= &MsgBuf[0x180])
            break;
        *d++ = *res++;
        c = *res;
    }
    Nerrors++;
    fatal(1, ICE_FILE, 0xa5);
}
