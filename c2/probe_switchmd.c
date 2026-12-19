// Stand-in callers for switchmd.c functions whose LTCG-inlined callers c2 had. Not original code.
// Passed to tools/ltcg.py after switchmd.c (the generated c2root_switchmd callers are still added).
#include "c2.h"

#define NEXT(t)     ((t)->u.h.next)
#define OPC(t)      ((t)->u.h.opcode)

// fg.obj FgLowerSwitches 0x10b2a0e0 (FUNC* in edi): walk the tuple stream and lower every OPSWITCH
void __fastcall probe_FgLowerSwitches(FUNC* f)
{
    TUPLE* t;
    TUPLE* end;
    TUPLE* anchor = 0;

    if (PogoFlag == 2) {
        for (t = ((BLOCK*)f->fg->g.last)->end; t != 0; t = NEXT(t))
            if (OPC(t) == OPREGION)
                break;
        anchor = t;
    }
    end = ((BLOCK*)f->fg->g.last)->end;
    for (t = (TUPLE*)f->fg->g.last; t != end; t = NEXT(t)) {
        if (OPC(t) == OPSWITCH) {
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            SwMdLowerJumpTable(anchor, t, f);
        }
    }
}

// switch.obj SwSelectType 0x10beda70: calls SwMdLinearSearchSize then SwMdJumpTableSize and keeps the smaller
unsigned long probe_SwSelectType(struct casenode_st* c, int n, unsigned long span, unsigned int nl)
{
    unsigned long a;

    probe_use((int)nl);
    a = SwMdLinearSearchSize(c, n);
    if (SwMdJumpTableSize(span + (c != 0), n, 0) < a)
        return 1;
    return 2;
}

// switch.obj SwLinearSearch 0x10bee000: calls SwMdDoCmpAsSub
TUPLE* __fastcall probe_SwLinearSearch(TUPLE* sw, struct casenode_st* c, int n)
{
    if (SwMdDoCmpAsSub(c, n, sw->u.h.type))
        return SwMdLowerSubSwitch(sw);
    return sw;
}

int __fastcall probe_SwJumpTable(TUPLE* sw, FUNC* f)
{
    if (SwMdTwoLevelJumpTable(sw))
        SwMdLowerJumpTable(0, sw, f);
    return 0;
}
