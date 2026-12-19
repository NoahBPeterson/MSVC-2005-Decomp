// Stand-in callers for iltcg.obj. Not original code.
//
// IltcgSectionKind (10b60960) and IltcgImportSection (10b60a00) are static in the original and are only called
// from IltcgInit (import section: section in eax, object in edx, map on the stack) and from each other (kind:
// name in esi). These callers keep them reachable and give the name a register live across a call, as in the
// original; the iltcg.c definitions carry `// @ 0x` markers so tools/ltcg.py binds them to their own bodies.
#include "c2.h"

static unsigned long size_a, size_b;

int __fastcall c2probe_iltcg_kind(OBJFOBJ* p1, OBJFOBJ* p2)
{
    int n = (int)p1 * 3;
    ((void (__fastcall *)(OBJFOBJ*, OBJFOBJ**))p2->vt[3])(p2, (OBJFOBJ**)&size_a);
    n += IltcgSectionKind((char*)size_a);
    return n + (int)size_b;
}

void __fastcall c2probe_iltcg_import(OBJFOBJ* p1, OBJFOBJ* p2)
{
    OBJFOBJ* sec;
    ((void (__fastcall *)(OBJFOBJ*, OBJFOBJ**))p2->vt[3])(p2, &sec);
    ((void (__fastcall *)(OBJFOBJ*, OBJFOBJ**))p1->vt[3])(p1, &sec);
    IltcgImportSection(sec, (ILTCGOBJ*)p1, &size_b);
}
