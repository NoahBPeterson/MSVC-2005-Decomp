// Stand-in callers / callees for pogoprepass.obj.
//
// Experiment (reverted): a stand-in PogoLayoutUnlinkArc whose body uses its
// argument in eax made LTCG pass `a` in eax at PogoPrepDeleteLayoutArcs's call
// site (matching c2), but the stand-in either got inlined into the caller
// (inline_depth default) or, under inline_depth(0), forced a completely
// different loop/register layout.  The single-byte difference that remains in
// PogoPrepDeleteLayoutArcs (`mov eax,esi` vs `mov ecx,esi` before the call) is
// caused by modules.h declaring PogoLayoutUnlinkArc as __fastcall (arg in ecx)
// when c2 passes it in eax; that header cannot be edited from this module.
//
// This file is intentionally empty: the scored build command does not include
// it.  Never add a definition of another module's function here without also
// adding this file to the ltcg.py command line.
#include "c2.h"
