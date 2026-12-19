// Stand-in callers for memallo.obj (never original code; see docs/c2/decomp.md).
// LTCG merged some of memallo's callers (pstrdup, p2wcsdup) into their users; these callers keep them separate.
#include "c2.h"
#include <stdlib.h>

typedef struct POOLDUMPREC { POOL pool; int tag; char* text; } POOLDUMPREC;

extern POOLDUMPREC ProbeDump;      // defined by the probe driver (c2data / another stand-in)

#pragma inline_depth(0)
__declspec(noinline) void __fastcall ProbePstrdup(char* s, int heap)
{
    ProbeDump.text = pstrdup(s, heap);
}

void __fastcall ProbeP2wcsdup(unsigned short* s)
{
    ProbeDump.text = (char*)p2wcsdup(s);
}

void __fastcall ProbeP2malloc(unsigned n)
{
    ProbeDump.text = (char*)p2malloc(n);
}
#pragma inline_depth()
