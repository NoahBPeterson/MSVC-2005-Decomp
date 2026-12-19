// c2.dll pogolur.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\pogolur.obj): profile-guided loop unrolling
// support. After the loop optimizer unrolls or peels a loop, the branch counts of the loop (64-bit counts kept in the
// loop's header tuple and in each branch's PGO record) are rescaled. First draft: see pogolur.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

// il.h (TBRANCH / TUPLE under PGO) [I]
// The PGO count records, as this module reads them (raw offsets of the tuple that heads a loop's first block and of
// a branch's PGO record, x20.pogo):
//   LURHDR(loop)  the tuple the loop's first block points at: its +0x30 is an i64* (the loop's entry count) and
//                 its +0x28 leads to the loop-back branch (+0x0c)
//   PG_TAKEN(p)   p+0x20: i64 taken count of a branch;  PG_TOTAL(p) p+0x28: i64 total (execution count)
#define LURHDR(loop)    (*(TUPLE**)(loop)->head->first)
#define LURCOUNT(t)     (*(i64**)((char*)(t) + 0x30))
#define LURBRANCH(t)    (*(TUPLE**)((char*)(*(void**)((char*)(t) + 0x28)) + 0xc))
#define PGREC(br)       ((char*)(br)->u.ins.x20.pogo)
#define PG_TAKEN(p)     (*(i64*)((p) + 0x20))
#define PG_TOTAL(p)     (*(i64*)((p) + 0x28))
// il.h BLOCK: i64 execution count at 0x190
#define BLK_COUNT(b)    (*(i64*)((char*)(b) + 0x190))

// 0x10d0fea0 (static local of PogoLurUnrollFixed) / 0x10d0fe98, 0x10d0fe9c (statics of PogoLurGuardAndPeel)
static i64* PogoLurUnrollFixed_li;
static int PogoLurGuardAndPeel_peelAmount;
static i64* PogoLurGuardAndPeel_li;

// 10cac3c0 PogoLurPrep: renumber the blocks (depth-first order) and regenerate the branch probabilities
void __fastcall PogoLurPrep(FUNC* f)
{
    GRNODE* b;
    FGRAPH* fg = f->fg;
    GrInitDFOWalk(&fg->g);
    for (b = fg->g.first; b != 0; b = b->next)
        ((BLOCK*)b)->number = -1;
    FgNumberBlocksDFO(f);
    PogoFgGenProbabilities(f);
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
}

// 10cac400 PogoLurUnrollFixed: loop unrolled `factor` times (0: only refresh the branch): divide the entry count
// by the factor and move the probes of the preheader
void __fastcall PogoLurUnrollFixed(LOOP* loop, int factor, TUPLE* br)
{
    BLOCK* pre;
    TUPLE* from;
    TUPLE* to;
    TUPLE* last;

    if (factor != 0) {
        PogoLurUnrollFixed_li = LURCOUNT(LURHDR(loop));
        *PogoLurUnrollFixed_li = *PogoLurUnrollFixed_li / factor;
        pre = loop->pad ? loop->pad : loop->prePad;
        from = *(TUPLE**)((char*)pre->end + 0x10);
        to = loop->tail->end;
        last = *(TUPLE**)to;
        if (last->u.h.kind == 0x1b)
            to = last;
        PogoPlaceScaleProbes(from, to);
    } else {
        PogoLurUpdateLoopBranch(loop->head->first->u.h.next);
        PogoLurUnrollFixed_li = 0;
    }
}

// 10cac480 PogoLurGuardAndPeel: the loop was peeled `peel` times (and guarded by br): split its entry count between
// the peeled copies and the remaining loop
void __fastcall PogoLurGuardAndPeel(LOOP* loop, int peel, TUPLE* br)
{
    BLOCK* pre;
    TUPLE* from;
    TUPLE* to;
    TUPLE* last;
    i64 per;

    if (peel != 0) {
        PogoLurGuardAndPeel_peelAmount = peel;
        PogoLurGuardAndPeel_li = LURCOUNT(LURHDR(loop));
        pre = loop->pad ? loop->pad : loop->prePad;
        from = *(TUPLE**)((char*)pre->end + 0x10);
        to = loop->tail->end;
        last = *(TUPLE**)to;
        if (last->u.h.kind == 0x1b)
            to = last;
        PogoPlaceScaleProbes(from, to);
        return;
    } else {
        if (br == 0) {
            *PogoLurGuardAndPeel_li += (i64)PogoLurGuardAndPeel_peelAmount * -100000000;
        } else {
            i64* p;
            TUPLE* inner;
            per = *PogoLurGuardAndPeel_li / 100000000 / PogoLurGuardAndPeel_peelAmount * 100000000;
            p = (i64*)getmem(0, 8);
            *(i64**)((char*)br + 0x30) = p;
            *p = per;
            *PogoLurGuardAndPeel_li -= (i64)PogoLurGuardAndPeel_peelAmount * per;
            inner = LURBRANCH(br);
            inner = PogoSetBranchInfo(inner, 3, 0);
            *(i64*)((char*)inner + 0x28) = BLK_COUNT(loop->prePad);
            inner->u.ins.f16 |= 0x10;
            PogoLurUpdateLoopBranch(br);
        }
    }
    pre = loop->pad ? loop->pad : loop->prePad;
    from = *(TUPLE**)((char*)pre->end + 0x10);
    to = loop->tail->end;
    last = *(TUPLE**)to;
    if (last->u.h.kind == 0x1b)
        to = last;
    PogoPlaceScaleProbes(from, to);
    PogoLurUpdateLoopBranch(LURHDR(loop));
}

// 10cac5e0 PogoLurUpdateLoopBranch: re-derive the loop-back branch's taken count from the loop's entry count
// (counts are scaled by 100,000,000): not taken (0) when the loop is cold, else total * count / 1e8 - total
void __fastcall PogoLurUpdateLoopBranch(TUPLE* t)
{
    TUPLE* br = LURBRANCH(t);
    i64 cnt = *LURCOUNT(t);
    char* pg = PGREC(br);

    if (cnt <= 100000000) {
        PG_TAKEN(pg) = 0;
        PogoSetBranchProb(br);
        return;
    }
    if (PG_TOTAL(pg) != 0)
        PG_TAKEN(pg) = PG_TOTAL(pg) * cnt / 100000000 - PG_TOTAL(pg);
    PogoSetBranchProb(br);
}
