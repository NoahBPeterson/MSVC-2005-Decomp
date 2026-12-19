// c2.dll debug.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\debug.obj): debug-output helpers (dbprint) and
// the assert hook. First draft: see debug.md.
#include "c2.h"
#include <stdio.h>
#include <stdarg.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

// c2 reloads DbOutputStream from memory at each use (the CRT callees could change it);
// keep LTCG from coalescing those loads into one register.
#define DBOUT DbOutputStream

// 10b23280 dboutputToDbOutputStream: write a wide string to the debug stream (console: fwprintf; file: OutputToFile)
NOINL
int __fastcall dboutputToDbOutputStream(const unsigned short* s)
{
    if (!bisDbOutputStreamConsoleEvaluated) {
        bisDbOutputStreamConsoleResult = IsConsole(DBOUT);
        bisDbOutputStreamConsoleEvaluated = 1;
    }
    if (bisDbOutputStreamConsoleResult)
        return fwprintf(DBOUT, (const wchar_t*)s);
    return OutputToFile(DBOUT, s);
}
INL

// 10b232d0 dbprint: printf into the debug output stream (UTF-8 narrow text converted to wide)
NOINL
int __cdecl dbprint(const char* fmt, ...)
{
    char nbuf[0x800];
    unsigned short wbuf[0x800];
    unsigned short* w;
    char* n = nbuf;
    unsigned nsize = strlen(fmt) + 0x209;
    unsigned wbytes;
    va_list ap;

    va_start(ap, fmt);
    w = wbuf;
    if (nsize > 0x800)
        n = (char*)getmem(7, nsize);
    _vsnprintf_s(n, nsize, (size_t)-1, fmt, ap);
    wbytes = strlen(n) * 2 + 2;
    if (wbytes > 0x800)
        w = (unsigned short*)getmem(7, strlen(n) * 2 + 2);
    MultiByteToWideChar(0xfde9, 0, n, -1, w, (int)strlen(n) + 1);
    if (DbOutputStream == 0)
        DbOutputStream = stdout;
    return dboutputToDbOutputStream(w);
}
INL

// 10b233f0 assert: internal-error hook (file name and line from the call site)
__declspec(noinline) void __fastcall assert(const unsigned short* file, int line)
{
    Nerrors++;
    fatal(1, file, line);
}
