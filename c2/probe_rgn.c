/* src/c2/probe_rgn.c: hand stand-in callers for rgn.obj, to steer LTCG's register conventions.
 * Not original code.  Linked as roots with src/c2/rgn.c; never scored.
 * A function named here suppresses its generated c2root forwarder (tools/ltcg.py plan_roots),
 * so the shape of these calls decides the register convention LTCG gives the callees.
 */
#include "c2.h"

extern void __cdecl c2root_use(void*);

/* noinline value returns: the result lands in eax, steering the callee's first register arg. */
__declspec(noinline) int    probe_rgn_i(int x)      { return x; }
__declspec(noinline) REGION* probe_rgn_p(REGION* p) { return p; }
__declspec(noinline) FUNC*   probe_rgn_f(FUNC* f)   { return f; }
__declspec(noinline) TUPLE*  probe_rgn_t(TUPLE* t)  { return t; }

/* original RgnMakeRegion: parent in eax, kind/t/num on the stack */
void __fastcall probe_rgn_makeregion(int kind, TUPLE* t, int num, REGION* parent)
{
    c2root_use((void*)(int)RgnMakeRegion(kind, t, num, probe_rgn_p(parent)));
}

/* original RgnTranslateFilter(r): r in eax; RgnTranslateTry(r): r in edi */
void __fastcall probe_rgn_translatefilter(REGION* r) { RgnTranslateFilter(probe_rgn_p(r)); }
void __fastcall probe_rgn_translatetry(REGION* r)    { RgnTranslateTry(r); }

/* original RgnRemoveOpleave(f, unused): f in ebx */
void __fastcall probe_rgn_removeopleave(FUNC* f, int u) { RgnRemoveOpleave(f, u); }

/* original RgnPropagateRegionsThruFlowGraph(f): f in edi */
void __fastcall probe_rgn_propagate(FUNC* f) { RgnPropagateRegionsThruFlowGraph(f); }
