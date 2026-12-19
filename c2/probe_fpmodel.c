// Hand stand-in callers for fpmodel.obj (probe only, never scored: ltcg.py ignores probe_*/c2root_* names).
// The generated --all-internal forwarders pass their parameters as variables; c2's real callers pass values the
// optimizer keeps entirely in registers, so the original callees have no home slot for the register argument
// (e.g. FPMNeedToStoreToRound reads `word ptr [eax+0xa]` twice, never a 16-bit local). These callers hand each
// argument to an external as an r-value, like the original call sites. Register map from the 14.00 code:
//   FPMNeedToStoreToRound(t):    eax = the tuple of t->type (a TUPLE dispatch: add eax, 0x18)
//   FPMNeedToStoreCmp(t):        edi = the instruction
//   FPMIsPowTwo(c):              ecx = the constant
//   FPMIsTupAssociative(op):     eax = the opcode word
//   FPMInliningIsAllowed(a,b,s): eax = inlinee FUNC, edx = caller FUNC, [esp+4] = TUPLE
//   FPMPropagateFlags(to,from):  to = eax, from = esi (the caller rotates them)
//   FPMPrecisionsMatch(a,b,s):   a = esi, b = edx, site on the stack (in c2 only FPMInliningIsAllowed calls it, so
//                                it is no root of the tools' plan and a static wrapper keeps it alive here)
#include "c2.h"
extern void __cdecl c2root_use(void*);

#pragma inline_depth(0)
void __fastcall probe_FPMNeedToStoreToRound(TUPLE* t) { c2root_use((void*)(int)FPMNeedToStoreToRound((TUPLE*)((unsigned)t->u.h.type))); }
void __fastcall probe_FPMNeedToStoreCmp(TUPLE* t) { c2root_use((void*)(int)FPMNeedToStoreCmp(&t[0])); }
void __fastcall probe_FPMIsPowTwo(TUPLE* c) { c2root_use((void*)(int)FPMIsPowTwo(&c[0])); }
void __fastcall probe_FPMIsTupAssociative(TUPLE* t) { c2root_use((void*)(int)FPMIsTupAssociative(t->u.h.opcode)); }
void __fastcall probe_FPMInliningIsAllowed(FUNC* a, FUNC* b, TUPLE* site)
{
    c2root_use((void*)(int)FPMInliningIsAllowed(&a[0], &b[0], &site[0]));
}
void __fastcall probe_FPMPropagateFlags(FUNC* to, FUNC* from) { FPMPropagateFlags(&to[0], &from[0]); }
static unsigned char __fastcall FPMProbeKeepAlive(FUNC* a, FUNC* b, TUPLE* site)
{
    return FPMPrecisionsMatch(&a[0], &b[0], &site[0]);
}
void __fastcall probe_FPMPrecisionsMatch(FUNC* a, FUNC* b, TUPLE* site)
{
    c2root_use((void*)(int)FPMProbeKeepAlive(&a[0], &b[0], &site[0]));
}
#pragma inline_depth()
