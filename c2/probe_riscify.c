// Stand-in callers for riscify.obj (never original code). The module's real callers (pogomd.obj: the RISC-undo pass
// calls RiscUndoOne with the source leaf and a dummy int; RegnumFindInLeafList is inlined there) are not in the link,
// so the probe only has to get both functions through the linker out of line: LTCG then keeps their own conventions
// (RegnumFindInLeafList regnum in eax, list in ecx; RiscUndoOne t in esi, *changed on the stack, ret 4), which is
// what the original's entry shows.
#include "c2.h"
#pragma inline_depth(0)

extern void probe_sink(unsigned long);

TUPLE* __fastcall probe_RegnumFindInLeafList(unsigned long regnum, TUPLE* list)
{
    return RegnumFindInLeafList(regnum, list);
}

TUPLE* __fastcall probe_RiscUndoOne(TUPLE* t)
{
    int changed = 0;
    return RiscUndoOne(t, &changed, 0);
}
#pragma inline_depth()
