// Stand-in callers for functions that the original's LTCG link gave custom conventions (tools/ltcg.py --internal).
// Not original code: the real callers (GoptRangeCmpFold, LoptBlockMoveInit for TupFindBlock) replace these later.
#include "c2.h"

void probe_TupFindBlock(TUPLE* a, TUPLE* b)
{
    probe_use(TupFindBlock(a));
    probe_use(TupFindBlock(b));
}
