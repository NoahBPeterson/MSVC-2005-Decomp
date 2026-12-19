// Stand-ins for error.obj (never original code). In c1.dll fatal_varargs, fatal and format keep an 8-byte
// aligned stack (`and esp, -8` frames: do_format handles doubles), and LTCG makes their callers keep esp 8-aligned
// too (the `push ebp; mov ebp, esp; and esp, -8` and `push ecx` pads of HeapExtend, Destroy, MapAtAddress...).
// Undefined, they are plain externals and no caller is aligned. Each stand-in has an 8-byte local whose address
// escapes, which makes LTCG want an aligned stack for it. Replace with error.cpp when error.obj is decompiled.
// fatal_io_CRT is the real body (sigmgr's nextRgn inlines it).
#include "c1.h"

extern "C" void __cdecl c2root_use(void*);

void __cdecl fatal_varargs(FatalNumber n, ...)
{
    double d = (double)n;
    c2root_use(&d);
    for (;;)
        ;
}

void __cdecl fatal(FatalNumber n)
{
    fatal_varargs(n);
}

int __cdecl format(char* buf, char const* fmt, int cb, ...)
{
    double d = (double)cb;
    c2root_use(&d);
    c2root_use(buf);
    return (int)fmt;
}

void __cdecl error(ErrorNumber n, ...)
{
    double d = (double)n;
    c2root_use(&d);
}

// @ 0x10a50830
int __fastcall fatal_io_CRT(FatalNumber n, int msg, unsigned char* file)
{
    if (ExecutionState != 7 && ExecutionState != 6)
        fatal_varargs(n, msg, file ? file : (unsigned char*)"", 'e', *_errno());
    return 0;
}
