// Hand-written stand-in callers for cap.c (see docs/c2/decomp.md): not original code, never scored.
// CapInsertProbes in c2.dll is entered with FUNC* in ecx (ret 4); the generated forwarders reach it through a
// register argument plus a stored stack copy, these two call it the way dop2_PrePass/dop2_Codegen do.
#include "c2.h"

#pragma inline_depth(0)
void __fastcall probe_cap_insert(FUNC* f)
{
    if (DoCapProbes)
        CapInsertProbes(f);
    if (DoFastCapProbes)
        CapInsertProbes(f);
}

// make a call target's definition multi-use (the /fastcap path of CapInsertProbes)
void __fastcall probe_cap_sdsu(TUPLE* t)
{
    CapChangeSDSUtoSDMU(t);
}
#pragma inline_depth()
