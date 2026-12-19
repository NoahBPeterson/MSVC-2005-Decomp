// Stand-in callers for lg.obj: the original's callers gave LgFindExitBlocks its stack `depth` argument and
// LgMakeLandingPad1/LgMakeSinkPad/LgCanMakeLandingPad the edi/ebx/edx parameter registers. Built with
// tools/c2score.py --modules lg (which links it with lg.c). "lglg" names no module, so c2score.py also links this
// file with every full run; the definitions are static, so that link gets nothing from it.
// (tools/ltcg.py, the probe I tune against, only knows probe_<module>.c and does not link this file - see
// work/fleet/lg.md.)
#include "c2.h"

#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

// LgFindExitBlocks: the original keeps `depth` on the stack (read from [esp+0x14] after four pushes) while l/f
// are in ecx/edx.
NOINL static void __fastcall tbl_lglg_exits(LOOP* l, FUNC* f, int depth)
{
    LgFindExitBlocks(l, f, depth);
    LgFindExitBlocks1(l, f, depth);
}
INL

// LgMakeLandingPad1 (edi=l, ebp=f): the original's only caller (LgBuildLoopGraph) passes the FUNC* f and reads
// the result. Build the FUNC* in a callee-saved register first, then keep it and read f's fields.
NOINL static int __fastcall tbl_lglg_landing1(LOOP* l, int* mark)
{
    FUNC* f = (FUNC*)mark;
    int r = LgMakeLandingPad1(l, f);
    BLOCK* b = (BLOCK*)f->fg->g.first;

    *mark |= r;
    if (b && LgCanMakeLandingPad(l, f))
        *mark += b->number;
    return r;
}
INL

// LgMakeSinkPad1 (ebx=l, ebp=f): f is used after the first call.
NOINL static int __fastcall tbl_lglg_sinkpad(LOOP* l, int* mark)
{
    FUNC* f = (FUNC*)mark;
    int r = LgMakeSinkPad(l, f);
    BLOCK* b = (BLOCK*)f->fg->g.first;

    *mark |= r;
    if (b && LgMakeSinkPad1(l, f))
        *mark += b->number;
    return r;
}
INL

// LgCanMakeLandingPad (edx=l, ecx=f) and LgFindExitBlocks1 (ebx=depth) from a caller that holds l and f in
// callee-saved registers and passes depth as a stack argument.
NOINL static int __fastcall tbl_lglg_rcan(LOOP* l, FUNC* f, int depth)
{
    int r = 0;

    if (f->fg && l->head) {
        LgFindExitBlocks1(l, f, depth);
        r = LgCanMakeLandingPad(l, f);
    }
    return r;
}
INL
