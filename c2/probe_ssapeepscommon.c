// Stand-in callers for ssapeepscommon.c functions whose c2 callers live in other objects. Not original code.
//
// tools/ltcg.py --all-internal writes a forwarder for every function that is not standard-convention in the
// original, so a callee's arguments already arrive where c2.dll's caller puts them (SsaPeepsMd passes t in eax to
// PpSsaRemoveDummyAssign, CleanSsaMdIsRedundantLoad passes t in esi and the definition in ebx to
// CleanSsaHandleRedundantLoad, ...). These stubs exist for the cases where LTCG's forwarder differs from the real
// caller; they reproduce the argument registers only.
//
// Tried and removed (see work/fleet/ssapeepscommon.md): stand-in *callees* (TupCopy, ItfPartialInterf, SymCmpSym,
// TupRemove, ...) with c2's register conventions. They fix the argument registers at the call sites but their
// bodies cannot have the original kill sets (which volatile registers the callee clobbers), and when they do
// write those registers the caller's allocation changes more than the conventions fix. Only the real modules
// (tuple.obj, ssa_core.obj, interf.obj, ...) can give both.
#include "c2.h"
#pragma inline_depth(0)

/* ssapeeps.obj SsaPeepsMd (0x10ccf590) passes t in eax: 0x10cccc90 takes t in eax, the address in [esp+4],
   and keeps it in esi while it holds the address in a second callee-saved register (push edi; xor edi, edi) */
void stub_PpSsaRemoveDummyAssign(TUPLE* t)
{
    TUPLE* next = 0;

    if (PpSsaRemoveDummyAssign(t, &next))
        probe_use((int)next);
}

/* ssapeeps.obj CleanSsaMdIsRedundantLoad (0x10ccf9a0) passes t in esi and the definition in ebx: 0x10ccef20
   reads them there (mov edi,[esi+0x2c]; ... mov ecx, dword ptr [G + ebx*4]; call TupCopy) */
void stub_CleanSsaHandleRedundantLoad(TUPLE* t, unsigned def)
{
    if (CleanSsaHandleRedundantLoad(t, def))
        probe_use((int)t);
}
