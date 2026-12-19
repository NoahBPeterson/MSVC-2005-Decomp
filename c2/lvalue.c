// c2.dll lvalue.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\lvalue.obj): the value table of the
// optimizer (VALTABLEENTRY array indexed by SSA definition ordinal). First draft: see lvalue.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

// 10ccac30 VtInit: free pool 0xc (the value-table pool) and allocate a fresh table of 3 dwords per definition + 3
void __fastcall VtInit(struct tagVALTABLEENTRY** vt)
{
    freememInl(0xc);
    ValTable = (struct tagVALTABLEENTRY**)getmem(0xc, (ssaDefOrdinal * 3 + 3) * 4);
}
