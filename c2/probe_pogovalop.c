// Stand-in callers for pogovalop.obj (not original code).
//
// Experiments that did NOT help (reverted): a four-argument __fastcall hand caller for
// PogoSwAdjustForRemovedCase (trying to get c in esi / both in edi) and a reordered
// (a, b, pi) caller for PogoSwSwapPC (trying to get pi in edi) left LTCG's register
// choices unchanged. A file-wide #pragma inline_depth(0) also gained no MATCH and
// left static helpers (LinkBefore, LinkAfter, MakeIConst, NewInfo, MarkLeafShared)
// out of line and unbound, so it was reverted as well.
//
// This file is intentionally empty; keep it only so future experiments have a home.
#include "c2.h"

// Trial: steer LTCG to give PogoAddValueProbe both args on the stack (orig ret 8),
// by covering it with a stand-in that calls it through a __stdcall pointer.
typedef void (__stdcall *PAVP)(TUPLE*, unsigned);
void probe_pavp(TUPLE* t, unsigned id)
{
    ((PAVP)PogoAddValueProbe)(t, id);
}

// Trial: steer PogoValReadValueCountsEx to take its table arg on the stack (orig ret 4).
typedef void (__stdcall *PRVCE)(struct tagPROBEINFO**);
void probe_prvce(struct tagPROBEINFO** t)
{
    ((PRVCE)PogoValReadValueCountsEx)(t);
}

// Trial: alternate stand-in caller for PogoOptimizeValueProbes (change LTCG regalloc view).
typedef void (__stdcall *POVP)(FUNC*);
void probe_povp(FUNC* f)
{
    ((POVP)PogoOptimizeValueProbes)(f);
}

// Trials: alternate stand-in callers for the remaining large functions.
typedef void (__stdcall *PSES)(FUNC*);
void probe_pses(FUNC* f) { ((PSES)PogoSwExpandSwitches)(f); }
typedef struct casenode_st* (__stdcall *PSUTPI)(void*, TUPLE*);
void probe_psutpi(void* v, TUPLE* s) { PSUTPI fn=(PSUTPI)PogoSwUseTemplatedProfileInfo; fn(v,s); }
typedef void (__stdcall *PIVC)(FUNC*, TUPLE*, void*, unsigned, i64, i64);
void probe_pivc(FUNC* f, TUPLE* t, void* pi, unsigned s, i64 v, i64 h) { ((PIVC)PogoInsertValueCheck)(f,t,pi,s,v,h); }
typedef void (__stdcall *PIVCC)(TUPLE*, void*, void*, i64, i64, int);
void probe_pivcc(TUPLE* c, void* pi, void* cal, i64 h, i64 r, int first) { ((PIVCC)PogoInsertVCallCheck)(c,pi,cal,h,r,first); }






