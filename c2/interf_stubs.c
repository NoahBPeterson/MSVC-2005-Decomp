// Stand-in data and callers for interf.obj (not original code). The function stand-ins (StkGetOverlayedSyms,
// symtablook, our_ltoa) were dropped at the 2026-12-13 integration: stack.c, p2symtab.c and error.c define them.
#include "c2.h"
#include "interf.h"

STKOVERLAY* OverlayList;

// Stand-ins for other modules' functions and data used by part d, so LTCG gives their calls the original's
// conventions. Not interf.obj.

// ---- data of other modules (not interf.obj) ----
TUPLE* MscInitializerList;      // 0x10d19450 misc.obj
ASMINFO* ItfAsmInfoList;        // 0x10d0d260
GEHREC* GEH_rec;                // 0x10d0f9ec eh.obj

// Stand-ins for part h (not original code). hash.obj's list of PAS/bit-vector pairs.
ITFBVPAIR* HshBigPasKillVectorSummary;           // 0x10d11794 hash.obj

// hash.obj callers: LTCG folded the list and heap arguments into the callees
void stub_ph_HshBigPasKillVectorSummary(unsigned pas, SBV* bv)
{
    HshBigPasKillVectorSummary = ItfAddBvToPasBvPairs(HshBigPasKillVectorSummary, pas, bv, 7);
    ItfFreePasBvPairs(&HshBigPasKillVectorSummary);
}
