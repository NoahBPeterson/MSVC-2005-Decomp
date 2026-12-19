// Stand-in callers for interf.obj functions (constants LTCG folded into them). Not original code.
#include "c2.h"
#include "interf.h"

// Stand-in callers for part d (not original code): pass the constants every c2 caller passes, which LTCG
// propagated into the callees.

SYM* __fastcall probe_GetDerefSym(SYM* s)
{
    return GetDerefSym(s, -1);              // c2: off = -1 folded into GetDerefSym 10b78a30
}

PASNODE* __fastcall probe_AddPasToPas(PASNODE* to, PASNODE* from)
{
    return AddPasToPas(to, from, 0);        // c2: heap = 0 folded into AddPasToPas 10b793d0
}
