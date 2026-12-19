// c2.dll pogoopt.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\pogoopt.obj, source P2\pogoopt.c): PGO block
// layout. Forms traces (hot chains of blocks) from the block counts, orders them by impact/affinity, moves the
// blocks, separates dead (never executed) traces to the end of the function, tail-duplicates hot traces that have
// side entrances, scales the counts of duplicated blocks, and runs the profile-driven branch peepholes (compare
// reordering, conditional/unconditional branch pair swaps), plus the trace/SESE helpers PogoSb uses.
// First draft (see pogoopt.md): functions in original address order, each with its VA.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146 4003)
#define ICE_FILE C2_SRCDIR L"pogoopt.c"

// tuple / block shorthands [il.h]
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define ISINS(t)    (((t)->u.h.iflags & 1) != 0)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define LINE(t)     ((t)->u.ins.line)
#define LBLSSR(t)   ((SSR_LABEL*)(t)->u.sym.u.ssr)          // TK_CODEADDR leaf -> label SSR
#define BR_TARGET(br)  (LBLSSR(SRC(br))->tuple)             // the TK_LABEL a branch jumps to
#define IS_CBRANCH(b) ((b)->u.br.ccsetters || OPC(b) == 0x2c6 \
    || (OPC(b) > 0x315 && OPC(b) < 0x477 && OPC(b) != 0x381 && OPC(b) != 0x399 && OPC(b) != 0x408 && OPC(b) != 0x409))
#define IS_UNCOND(t) (K(t) == TK_BRANCH && !IS_CBRANCH(t))   // unconditional jump
#define IS_BR_SW(t)  (K(t) == TK_BRANCH || K(t) == TK_SWITCH)
#define JMP_OPC      (Wvm_flag ? 0x2c0 : 0x10)               // OPGOTO under WVM, x86 jmp otherwise
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)
#define LASTBLK(f)  ((BLOCK*)(f)->fg->g.last)
#define NEXTBLK(b)  ((BLOCK*)(b)->n.next)
#define PREVBLK(b)  ((BLOCK*)(b)->n.prev)
#define ARC_SRC(a)  ((BLOCK*)(a)->e.src)
#define ARC_DST(a)  ((BLOCK*)(a)->e.dst)
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define AT64(p, o)  (*(i64*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define BLK_COUNT(b)    (*(i64*)((char*)(b) + 0x190))   // BLOCK.count [il.h]
#define BLK_FLAGS(b)    ((b)->n.flags)
#define BLK_TRACE(b)    (*(struct tagTRACE**)((char*)(b) + 0x24))   // BLOCK 0x24: the trace the block was put on (spIn) [il.h]
#define BLK_TRACEMARK   0x20000000u                     // GRNODE.flags: block is on the trace being processed
#define BLK_USED        0x00000001u                     // GRNODE.flags: block already on a trace
#define BLK_BACKEDGE    0x00100000u                     // GRNODE.flags: block is the target of a back edge (PrepTraceFormation)
#define FBV_TEST(fbv, n) (((FBV*)(fbv))->bits[(unsigned)(n) >> 6] & BIT_masks[(unsigned)(n) & 63])
// the probe/count record at a branch's +0x20 [il.h INSTRHDR.x20.pogo]: +0x20 taken count, +0x28 not-taken count,
// +0x10 record type (3 = no counts), +0x49 flags (bit0 done, bit1 live)
#define PR(t)           ((char*)(t)->u.ins.x20.pogo)
#define PR_TAKEN(t)     AT64(PR(t), 0x20)
#define PR_NOTTAKEN(t)  AT64(PR(t), 0x28)
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

// a TK_BLOCK/LABEL-or-instruction scan from t forwards; 0 when the next block marker comes first (Ghidra's
// open-coded TupFindNextInstr)
static TUPLE* NextInstrOf(TUPLE* t)
{
    while (!ISINS(t)) {
        if (K(t) == TK_BLOCK || (t = NEXT(t)) == 0)
            return 0;
    }
    return t;
}
static TUPLE* PrevInstrOf(TUPLE* t)
{
    while (!ISINS(t)) {
        if (K(t) == TK_BLOCK || (t = PREV(t)) == 0)
            return 0;
    }
    return t;
}
// take t out of the stream, leaving it floating
static __forceinline void Unlink(TUPLE* t)
{
    TUPLE* p = PREV(t);
    TUPLE* n = NEXT(t);
    if (p) NEXT(p) = n;
    if (n) PREV(n) = p;
    PREV(t) = 0;
    NEXT(t) = 0;
}
// put n after t in the stream
static __forceinline void InsAfter(TUPLE* t, TUPLE* n)
{
    NEXT(n) = NEXT(t); NEXT(t) = n; PREV(n) = t; PREV(NEXT(n)) = n;
}
// unlink and put after `after` (the original open-codes this where TupMoveAfter was inlined)
static __forceinline void MoveAfter(TUPLE* t, TUPLE* after)
{
    Unlink(t);
    InsAfter(after, t);
}
// graph.obj's FgAddArc, inlined by c2 in PogoOptDuplicateBlock (the arc allocation loop is open-coded there)
static __forceinline ARC* FgAddArcInl(FUNC* f, BLOCK* src, BLOCK* dst)
{
    GRAPH* g = &f->fg->g;
    ARC* a = (ARC*)g->edge_free;

    if (a == 0)
        a = (ARC*)getmem(g->heap, g->edge_size);
    else
        g->edge_free = a->e.next_succ;
    a->e.next_succ = src->n.succs;
    a->e.next_pred = dst->n.preds;
    a->e.src = &src->n;
    a->e.dst = &dst->n;
    src->n.succs = &a->e;
    dst->n.preds = &a->e;
    a->f10 = 0;
    a->count_valid = 0;
    a->count = 0;
    a->number = -1;
    return a;
}

// c2 inlines TupAlloc at the two allocation sites in TailDuplicate (kind in bl, free lists open-coded);
// our probe has fewer TupAlloc call sites so LTCG inlines it nowhere. Open-coded copy under a new static name.
static __forceinline TUPLE* TupAllocInl(unsigned char kind)
{
    unsigned size = TupKindSize[kind];
    TUPLE* t = TupSizeFreeList[size];
    if (t) {
        TupSizeFreeList[size] = t->u.h.next;
    } else if (size + 4 > 0x40 || (t = TupSizeFreeList[size + 4]) == 0) {
        t = (TUPLE*)getmem(0, size);
        t->u.h.kind = kind;
        return t;
    } else {
        TupSizeFreeList[size + 4] = t->u.h.next;
    }
    memset(t, 0, size);
    t->u.h.kind = kind;
    return t;
}

// 10cac660  form traces over the function, order them and move the blocks; returns the trace list
NOINL
TRACE* __fastcall PogoOptBuildRuns(FUNC* f)
{
    TRACE* all;
    TRACE* live;
    TRACE* dead;
    TRACE* order;
    TRACE* t;

    PogoOptPrepTraceFormation(f);
    if (PogoFlag == 0) {
        all = 0;
    } else {
        BLOCK** scratch = (BLOCK**)getmem(7, FgBlockCount * 4);
        all = PogoOptFormTracesCoreImpact(0, FIRSTBLK(f), LASTBLK(f), scratch, 0);
        if (PogoFlag != 0 && all != 0) {
            BLOCK* prev;

            PogoOptSplitTraces(all, &live, &dead);
            order = PogoOptReorderTracesImpactAffinityMod(f, live, FIRSTBLK(f));
            prev = FIRSTBLK(f);
            for (t = order; t != 0; t = t->next) {
                int first = (t == order);
                TRACEBLOCK* n;
                for (n = t->first; n != 0; n = n->next) {
                    BLOCK* nb = n->blk;
                    PogoOptMoveBlock(nb, prev, f, first);
                    first = 0;
                    prev = nb;
                }
            }
            if (dead != 0) {
                BLOCK* anchor = PogoOptSeparateDeadTraces(f, &dead);
                for (t = dead; t != 0; t = t->next) {
                    int first = (t == dead || t->first->blk == anchor);
                    TRACEBLOCK* n;
                    BLOCK* after = anchor;
                    for (n = t->first; n != 0; n = n->next) {
                        BLOCK* nb = n->blk;
                        PogoOptMoveBlock(nb, after, f, first);
                        first = 0;
                        after = nb;
                    }
                }
                PogoOptSeparateDeadCode(f, anchor);
            }
        }
    }
    FgFreeDomInfoGraph(f->fg);
    FgFreeExistingGraph(f);
    FgCoalesceLabels(f);
    FgOptimizeLabelBranch(f);
    FgDeleteUnusedLabels(f);
    return all;
}
INL

// 10cac7d0  put user-label pragmas after the label that follows them, build the minimal flow graph with the
// canonical shape, mark the entry/exit and the loop-closing blocks
NOINL
void __fastcall PogoOptPrepTraceFormation(FUNC* f)
{
    TUPLE* t;
    BLOCK* b;

    for (t = FIRSTBLK(f)->first; t != 0; t = NEXT(t)) {
        if (K(t) == TK_PRAGMA && OPC(t) - OPUSERLABEL == 0) {
            while (K(NEXT(t)) == TK_LABEL)
                MoveAfter(t, NEXT(t));
        }
    }
    FFgEHFlowIsSpecial = 1;
    FgBuildFlowGraphMinimal(f);
    FFgEHFlowIsSpecial = 0;
    if (PogoFlag != 0) {
        PogoOptCanonFlowGraph(f);
        FgFindDominatorsGraph(f->fg);
        LASTBLK(f)->n.flags |= 1;
        FIRSTBLK(f)->n.flags |= 1;
        if (K(PREV(LASTBLK(f)->first)) == TK_LABEL)
            PREVBLK(LASTBLK(f))->n.flags |= 1;
        for (b = FIRSTBLK(f); b != 0; b = NEXTBLK(b)) {
            ARC* pa = (ARC*)b->n.preds;
            ARC* sa = (ARC*)b->n.succs;
            if (pa != 0 && pa->e.next_pred == 0 && sa != 0 && sa->e.next_succ == 0) {
                int predNum = ARC_SRC(pa)->number;
                if (b->number < predNum) {
                    ARC* a;
                    for (a = (ARC*)PREVBLK(b)->n.succs; a != 0; a = (ARC*)a->e.next_succ) {
                        if (b->number < ARC_DST(a)->number && ARC_DST(a)->number <= predNum) {
                            b->n.flags |= BLK_BACKEDGE;
                            break;
                        }
                    }
                }
            }
        }
    }
}
INL

// 10cac920  form traces from first..last: seeds in order of decreasing count, grown forwards by the best
// successor and backwards by the best predecessor
NOINL
__forceinline TRACE* __fastcall PogoOptFormTracesCoreImpact(TRACE* traces, BLOCK* first, BLOCK* last, BLOCK** scratch, int dead)
{
    unsigned nblk = FgBlockCount;
    unsigned n = 0;
    BLOCK* b = first;
    TRACE* head = traces;
    TRACE** link;
    TRACE* p;
    int idx = 0;
    int skip;
    BLOCK* seed;
    BLOCK* cur;
    TRACE* tr;
    TRACEBLOCK* nd;
    TRACEBLOCK* prevNode;

    if (first == (BLOCK*)last->n.next)
        return 0;
    do {
        if (nblk <= n) break;
        if ((b->n.flags & BLK_USED) == 0)
            scratch[n++] = b;
        b = NEXTBLK(b);
    } while (b != (BLOCK*)last->n.next);
    if (n == 0)
        return 0;
    {
        link = &head;
        skip = (first->number == 1);

        if (n > 1)
            PogoQuickSortBlocks(scratch, skip, (n - skip) - 1);
        for (p = traces; p != 0; p = p->next)
            link = &p->next;
        while (n != 0) {
            tr = 0;
            nd = 0;
            prevNode = 0;

            while ((scratch[idx]->n.flags & BLK_USED) != 0)
                idx++;
            seed = scratch[idx];
            cur = seed;
            do {
                if (prevNode != 0) {
                    nd = (TRACEBLOCK*)getmem(7, 8);
                    prevNode->next = nd;
                } else {
                    tr = (TRACE*)getmem(7, 0x20);
                    *link = tr;
                    tr->flags ^= (tr->flags ^ dead) & 1;
                    nd = (TRACEBLOCK*)getmem(7, 8);
                    tr->first = nd;
                    link = &tr->next;
                }
                nd->blk = cur;
                tr->last = nd;
                cur->n.flags |= BLK_USED;
                n--;
                BLK_TRACE(cur) = tr;
                cur = PogoOptFindBestSuccessorFull(cur, first, last, 0x33);
                prevNode = nd;
            } while (cur != 0);
            nd->next = 0;
            cur = seed;
            do {
                if (cur != seed) {
                    TRACEBLOCK* pn = (TRACEBLOCK*)getmem(7, 8);
                    pn->blk = cur;
                    pn->next = tr->first;
                    tr->first = pn;
                    cur->n.flags |= BLK_USED;
                    n--;
                    BLK_TRACE(cur) = tr;
                }
                cur = PogoOptFindBestPredecessorFull(cur, first, last, 0x33);
            } while (cur != 0);
        }
    }
    return head;
}
INL

// the loop-closing test shared by the two searches: block s is not a back edge target of b
#define NOT_BACKEDGE(from, s) ((from)->number < (s)->number || \
    (((s)->n.flags & BLK_BACKEDGE) == 0 && !FBV_TEST((from)->dom, (s)->number)))

// 10cacad0  best successor of b to continue a trace with (0 = none); minPct is the least share of b's count
__forceinline BLOCK* __fastcall PogoOptFindBestSuccessorFull(BLOCK* b, BLOCK* first, BLOCK* last, unsigned minPct)
{
    int sawBack = 0;
    int nsucc = 0;
    ARC* bestArc = 0;
    ARC* a;

    if (BLK_COUNT(b) == 0) {
        for (a = (ARC*)b->n.succs; a != 0; a = (ARC*)a->e.next_succ) {
            BLOCK* s = ARC_DST(a);
            if (BLK_COUNT(s) == 0 && s->n.preds != 0 && ((ARC*)s->n.preds)->e.next_pred == 0
                && (s->n.flags & BLK_USED) == 0 && first->number <= s->number && s->number <= last->number
                && (b->number < s->number || ((s->n.flags & BLK_BACKEDGE) == 0 && !FbvTestBit(s->number, b->dom)))) {
                bestArc = a;
                if (b->n.next == &s->n)
                    return s;
            }
        }
        if (bestArc != 0)
            return ARC_DST(bestArc);
        return 0;
    }
    for (a = (ARC*)b->n.succs; a != 0; a = (ARC*)a->e.next_succ) {
        BLOCK* s = ARC_DST(a);
        nsucc++;
        if (!(s->number > b->number || ((s->n.flags & BLK_BACKEDGE) == 0 && !FBV_TEST(b->dom, s->number)))) {
            sawBack = 1;
        } else if ((s->n.flags & BLK_USED) == 0 && s->number >= first->number && s->number <= last->number
                   && (s->n.flags & BLK_BACKEDGE) == 0) {
            if (a->count > 0) {
                ARC* best = a;
                ARC* p;
                int worse = 0;
                for (p = (ARC*)s->n.preds; p != 0; p = (ARC*)p->e.next_pred) {
                    BLOCK* ps = ARC_SRC(p);
                    if ((ps->n.flags & BLK_USED) == 0) {
                        if (p->count > best->count
                            && (s->number > ps->number || !FbvTestBit(s->number, ps->dom)))
                            best = p;
                    }
                }
                if (best != a)
                    worse = 1;
                if (!worse) {
                    if (bestArc != 0 && a->count <= bestArc->count)
                        continue;
                    bestArc = a;
                }
            }
        }
    }
    if (bestArc != 0) {
        if (sawBack || nsucc != 2)
            return ARC_DST(bestArc);
        if (BLK_COUNT(b) > 0) {
            i64 pct = (bestArc->count * 100) / BLK_COUNT(b);
            if (pct >= minPct)
                return ARC_DST(bestArc);
        }
    }
    return 0;
}

// 10cacd90  best predecessor of b to extend a trace backwards with (0 = none)
__forceinline BLOCK* __fastcall PogoOptFindBestPredecessorFull(BLOCK* b, BLOCK* first, BLOCK* last, unsigned minPct)
{
    int sawBack = 0;
    ARC* a;
    ARC* bestArc;

    if (BLK_COUNT(b) == 0) {
        ARC* found = 0;
        for (a = (ARC*)b->n.preds; a != 0; a = (ARC*)a->e.next_pred) {
            BLOCK* p = ARC_SRC(a);
            if (BLK_COUNT(p) == 0 && p->n.succs != 0 && ((ARC*)p->n.succs)->e.next_succ == 0
                && (p->n.flags & BLK_USED) == 0 && p->number >= first->number && p->number <= last->number
                && (b->number > p->number || ((b->n.flags & BLK_BACKEDGE) == 0 && !FbvTestBit(p->number, b->dom)))) {
                found = a;
                if (p->n.next == &b->n)
                    return p;
            }
        }
        if (found != 0)
            return ARC_SRC(found);
        return 0;
    }
    bestArc = 0;
    for (a = (ARC*)b->n.preds; a != 0; a = (ARC*)a->e.next_pred) {
        BLOCK* p = ARC_SRC(a);
        if (!(b->number > p->number || ((b->n.flags & BLK_BACKEDGE) == 0 && !FBV_TEST(p->dom, b->number)))) {
            sawBack = 1;
        } else if ((p->n.flags & BLK_USED) == 0 && p->number >= first->number && p->number <= last->number) {
            if (a->count > 0) {
                ARC* best = a;
                ARC* s;
                for (s = (ARC*)p->n.succs; s != 0; s = (ARC*)s->e.next_succ) {
                    BLOCK* sd = ARC_DST(s);
                    if ((sd->n.flags & BLK_USED) == 0) {
                        if (s->count > best->count
                            && (sd->number > p->number || ((sd->n.flags & BLK_BACKEDGE) == 0 && !FbvTestBit(sd->number, p->dom))))
                            best = s;
                    }
                }
                if (best != a)
                    continue;
                if ((p->n.flags & BLK_BACKEDGE) != 0)
                    return p;
                if (bestArc != 0 && a->count <= bestArc->count)
                    continue;
                bestArc = a;
            }
        }
    }
    if (bestArc != 0) {
        BLOCK* p = ARC_SRC(bestArc);
        int nsucc = 0;
        ARC* s;
        for (s = (ARC*)p->n.succs; s != 0; s = (ARC*)s->e.next_succ)
            nsucc++;
        if (sawBack || nsucc != 2)
            return p;
        if (BLK_COUNT(p) > 0) {
            i64 pct = (bestArc->count * 100) / BLK_COUNT(p);
            if (pct >= minPct)
                return p;
        }
    }
    return 0;
}

// 10cad040  split the trace list into the live traces (*live) and the dead ones (*dead), keeping the order
NOINL
void __fastcall PogoOptSplitTraces(TRACE* all, TRACE** live, TRACE** dead)
{
    for (; all != 0; all = all->next) {
        if (PogoOptTraceIsDead(all) == 0) {
            *live = all;
            live = &all->next;
        } else {
            *dead = all;
            dead = &all->next;
        }
    }
    *live = 0;
    *dead = 0;
}
INL

// 10cad080  a trace is dead when its first block (and with flaky counts every block) never ran
int __fastcall PogoOptTraceIsDead(TRACE* t)
{
    TRACEBLOCK* n;
    TRACEBLOCK* first = t->first;

    if (BLK_COUNT(first->blk) != 0)
        goto zero;
    if (PogoFlakyCounts != 0) {
        for (n = first->next; n != 0; n = n->next)
            if (BLK_COUNT(n->blk) != 0)
                goto zero;
    }
    return 1;
zero:
    return 0;
}

// 10cad0d0  decide which dead traces are separated into their own segment: returns the first block of the first one
BLOCK* __fastcall PogoOptSeparateDeadTraces(FUNC* f, TRACE** dead)
{
    TRACE* t;
    TRACE* nextT;
    TRACE* tailA = 0;      // traces PogoMdSeparateDeadTrace accepted (sep list)
    TRACE* headA = 0;
    TRACE* tailB = 0;      // the rest (stay in place)
    TRACE* headB = 0;

    if (*dead == 0)
        return 0;
    PogoMdInitSeparation(f);
    if (PogoFlakyCounts != 0) {
        for (t = *dead; t != 0; t = t->next) {
            TRACEBLOCK* n;
            for (n = t->first; n != 0; n = n->next) {
                if (K(NEXT(n->blk->first)) == TK_LABEL)
                    NEXT(n->blk->first)->u.ins.seqno = 0;
            }
        }
    }
    t = *dead;
    if (t != 0) {
        do {
            if (t->first->next == 0) {
                TUPLE* in = NEXT(t->first->blk->first);
                if (in != 0) {
                    while (!ISINS(in)) {
                        if (K(in) == TK_BLOCK || (in = NEXT(in)) == 0)
                            goto listB;
                    }
                    if ((K(in) == TK_BRANCH && IS_UNCOND(in)) || K(in) == TK_RETURN)
                        goto listB;
                } else
                    goto listB;
            }
            if (PogoMdSeparateDeadTrace(t, 0) != 0)
                goto listA;
        listB:
            nextT = t->next;
            if (tailB != 0)
                tailB->next = t;
            else
                headB = t;
            t->flags |= 1;
            t->next = headA;
            tailB = t;
            goto next;
        listA:
            nextT = t->next;
            if (tailA == 0) {
                if (tailB != 0)
                    tailB->next = t;
                headA = t;
            } else
                tailA->next = t;
            t->next = 0;
            tailA = t;
        next:
            t = nextT;
        } while (t != 0);
    }
    *dead = (headB != 0) ? headB : headA;
    if (headA == 0)
        return 0;
    return headA->first->blk;
}

// 10cad230  sort blocks[lo..hi] by decreasing count, ties by increasing block number (quicksort)
void __fastcall PogoQuickSortBlocks(BLOCK** a, long lo, long hi)
{
    while (lo >= 0 && lo < hi) {
        BLOCK* tmp = a[lo];
        int mid = (lo + hi) / 2;
        int last;
        int i;

        a[lo] = a[mid];
        a[mid] = tmp;
        last = lo;
        for (i = lo + 1; i <= hi; i++) {
            BLOCK* x = a[i];
            BLOCK* p = a[lo];
            if (BLK_COUNT(x) > BLK_COUNT(p) || (BLK_COUNT(x) == BLK_COUNT(p) && x->number < p->number)) {
                tmp = a[last + 1];
                last++;
                a[last] = x;
                a[i] = tmp;
            }
        }
        tmp = a[lo];
        a[lo] = a[last];
        a[last] = tmp;
        PogoQuickSortBlocks(a, lo, last - 1);
        lo = last + 1;
    }
}

// 10cad310  order the live traces: the one holding the entry's successor first, then repeatedly the trace with the
// most arc weight from already placed traces (and from cur's branch); cur = the last block placed
__forceinline TRACE* __fastcall PogoOptReorderTracesImpactAffinityMod(FUNC* f, TRACE* traces, BLOCK* cur)
{
    TRACE* list = traces;
    TRACE* head = 0;
    TRACE** tail = &head;
    TRACE* t;

    for (t = traces; t != 0; t = t->next)
        t->flags &= ~2u;
    if (f != 0) {
        TRACE* entry = 0;
        BLOCK* entryBlk = ARC_DST((ARC*)FIRSTBLK(f)->n.succs);
        for (t = traces; t != 0; t = t->next) {
            TRACEBLOCK* n;
            for (n = t->first; n != 0; n = n->next)
                if (n->blk == entryBlk)
                    entry = t;
        }
        if (entry == traces) {
            list = traces->next;
        } else {
            TRACE* p = traces;
            while (p->next != entry)
                p = p->next;
            p->next = entry->next;
        }
        entry->flags |= 2;
        head = entry;
        tail = &entry->next;
    }
    if (list == 0) {
        *tail = 0;
        return head;
    }
    for (;;) {
        TRACE* best = 0;
        TRACE* cand;
        int picked = 0;

        for (t = list; t != 0; t = t->next) {
            TRACEBLOCK* n;
            ARC* a;
            t->weight = 0;
            for (n = t->first; n != 0; n = n->next) {
                for (a = (ARC*)n->blk->n.preds; a != 0; a = (ARC*)a->e.next_pred) {
                    BLOCK* ps = ARC_SRC(a);
                    if (BLK_COUNT(ps) != 0) {
                        if (BLK_TRACE(ps) == 0) {
                            if (ps->number == 0) {
                                picked = 1;
                                best = t;
                                goto found;
                            }
                        } else if ((BLK_TRACE(ps)->flags & 2) != 0)
                            t->weight += a->count;
                    }
                }
            }
            for (a = (ARC*)cur->n.succs; a != 0; a = (ARC*)a->e.next_succ) {
                if (ARC_DST(a) == t->first->blk) {
                    TUPLE* lastT = PREV(cur->end);
                    if (a != 0 && K(lastT) == TK_BRANCH && K(SRC(lastT)) == TK_CODEADDR
                        && LBLSSR(SRC(lastT))->cls == 3 && LBLSSR(SRC(lastT))->tuple != 0)
                        t->weight += a->count;
                    break;
                }
            }
        }
    found:
        if (!picked) {
            best = list;
            for (cand = list->next; cand != 0; cand = cand->next)
                if (cand->weight > best->weight)
                    best = cand;
        }
        if (best == list) {
            list = list->next;
        } else {
            TRACE* p = list;
            while (p->next != best)
                p = p->next;
            p->next = best->next;
        }
        best->flags |= 2;
        *tail = best;
        cur = best->last->blk;
        tail = &best->next;
        if (list == 0) {
            best->next = 0;
            return head;
        }
    }
}

// 10cad520  move block b to follow `after`, fixing the tuple stream and the block links; unless `first`, a goto that
// now just jumps to the block that follows it is deleted (or a conditional branch around it is inverted)
void __fastcall PogoOptMoveBlock(BLOCK* b, BLOCK* after, FUNC* f, int first)
{
    BLOCK* oldPrev = PREVBLK(b);
    TUPLE* afterLast = PREV(after->end);
    TUPLE* oldPrevLast = PREV(oldPrev->end);
    BLOCK* afterNext = NEXTBLK(after);
    TUPLE* bLast = PREV(b->end);
    BLOCK* bNext = NEXTBLK(b);

    if (afterNext != b) {
        after->n.next = &b->n;
        b->n.prev = &after->n;
        after->end = b->first;
        b->n.next = &afterNext->n;
        afterNext->n.prev = &b->n;
        b->end = afterNext->first;
        oldPrev->n.next = &bNext->n;
        bNext->n.prev = &oldPrev->n;
        oldPrev->end = bNext->first;
        NEXT(afterLast) = after->end;
        PREV(after->end) = afterLast;
        NEXT(bLast) = b->end;
        PREV(b->end) = bLast;
        NEXT(oldPrevLast) = oldPrev->end;
        PREV(oldPrev->end) = oldPrevLast;
    }
    if (first == 0 && IS_UNCOND(afterLast) && TupHasBranchLabel(afterLast) != 0 && (afterLast->u.h.iflags & 8) == 0) {
        TUPLE* lab = NEXT(b->first);
        if (K(lab) == TK_LABEL) {
            if (BR_TARGET(afterLast) != lab) {
                TUPLE* pb = PREV(afterLast);
                if (K(pb) != TK_BRANCH)
                    return;
                if (pb->u.br.ccsetters == 0 && OPC(pb) != 0x2c6) {
                    if (OPC(pb) < 0x316 || OPC(pb) > 0x476 || OPC(pb) == 0x381 || OPC(pb) == 0x399
                        || OPC(pb) == 0x408 || OPC(pb) == 0x409)
                        return;
                }
                if (BR_TARGET(pb) != lab)
                    return;
                if (OPC(pb) == 0x2c6)
                    return;
                TupInvertCBranch(pb);
                TupReplaceBranchTarget(pb, BR_TARGET(afterLast), 0);
            }
            TupRemove(afterLast);
        }
    }
}

// 10cad6b0  tail-duplicate the blocks of a trace that have side entrances: copy the block, send the side-entrance
// arcs to the copy, scale the counts between the two; returns 1 when something was duplicated
int __fastcall PogoOptTailDuplicate(TRACEBLOCK* nodes, FUNC* f, int limit)
{
    int changed = 0;
    BLOCK* b;
    TRACEBLOCK* n;
    TRACEBLOCK* nn;

    for (b = FIRSTBLK(f); b != 0; b = NEXTBLK(b))
        b->n.flags &= ~BLK_TRACEMARK;
    if (nodes != 0) {
        for (n = nodes; n != 0; n = n->next)
            n->blk->n.flags |= BLK_TRACEMARK;
        do {
            if (NEXT(nodes->blk->first) != nodes->blk->end)
                break;
            nodes = nodes->next;
        } while (nodes != 0);
    }
    for (nn = nodes->next; nn != 0; nn = nn->next) {
        BLOCK* blk = nn->blk;
        ARC* a;
        BLOCK* lastBlk;
        TUPLE* lf;
        TUPLE* pr;
        TUPLE* t;
        i64 total;
        TRACEBLOCK* cur;

        for (a = (ARC*)blk->n.preds; a != 0; a = (ARC*)a->e.next_pred)
            if ((ARC_SRC(a)->n.flags & BLK_TRACEMARK) == 0)
                break;
        if (a == 0)
            continue;
        lastBlk = LASTBLK(f);
        if (NEXTBLK(blk) == lastBlk)
            return 0;
        // pragmas that sit before the exit block's first tuple belong after it
        lf = lastBlk->first;
        pr = PREV(lf);
        while (K(pr) == TK_PRAGMA) {
            MoveAfter(pr, lf);
            lf = lastBlk->first;
            pr = PREV(lf);
        }
        {
            BLOCK* pb = PREVBLK(lastBlk);
            int hasInstr = 0;
            for (t = NEXT(pb->first); t != 0; t = NEXT(t)) {
                if (ISINS(t)) { hasInstr = 1; break; }
                if (K(t) == TK_BLOCK) break;
            }
            if (!hasInstr) {
                ARC* sa;
                for (sa = (ARC*)PREVBLK(pb)->n.succs; sa != 0; sa = (ARC*)sa->e.next_succ) {
                    if (ARC_DST(sa) == pb) {
                        TUPLE* ep = PREV(pb->first);
                        if (OPC(ep) == 0x2f9)
                            MoveAfter(ep, lastBlk->first);
                        break;
                    }
                }
            }
        }
        total = 0;
        for (a = (ARC*)blk->n.preds; a != 0; a = (ARC*)a->e.next_pred)
            if ((ARC_SRC(a)->n.flags & BLK_TRACEMARK) != 0)
                total += a->count;
        cur = nn;
        for (;;) {
            TRACEBLOCK* nextNode;
            BLOCK* ob;
            BLOCK* nb;
            TUPLE* movedLab;
            TUPLE* newLab = 0;
            ARC* next;
            ARC* arc;

            if (total == 0 || (nextNode = cur->next) == 0) {
                if (!changed)
                    return 0;
                PogoNoConsistencyCheck = 1;
                return 1;
            }
            ob = cur->blk;
            for (t = NEXT(ob->first); t != ob->end; t = NEXT(t))
                if (K(t) == TK_INTRINSIC && ATP(t, 0x20) != 0) {
                    if (!changed)
                        return 0;
                    PogoNoConsistencyCheck = 1;
                    return 1;
                }
            changed = 1;
            nb = PogoOptDuplicateBlock(f, ob);
            movedLab = NEXT(ob->first);
            if (K(movedLab) == TK_LABEL) {
                // the label moves to the copy so the side entrances land there
                MoveAfter(movedLab, nb->first);
                movedLab->u.ins.x20.bb = nb;
            } else
                movedLab = 0;
            for (arc = (ARC*)ob->n.preds; arc != 0; arc = next) {
                next = (ARC*)arc->e.next_pred;
                if ((ARC_SRC(arc)->n.flags & BLK_TRACEMARK) == 0) {
                    BLOCK* src = ARC_SRC(arc);
                    FgChangeSink(arc, nb, f);
                    if (src == PREVBLK(ob)) {
                        TUPLE* lt = PrevInstrOf(PREV(src->end));
                        if (lt != 0 && (IS_UNCOND(lt) || K(lt) == TK_SWITCH || (K(lt) == TK_RETURN && SdsuIsValid == 0)))
                            continue;
                        FgBreakFallThrough2(src, NEXTBLK(src), lt, f);
                    }
                } else if (movedLab != 0) {
                    TUPLE* lt = PrevInstrOf(PREV(ARC_SRC(arc)->end));
                    int hit = 0;
                    if (lt != 0 && (K(lt) == TK_BRANCH || K(lt) == TK_SWITCH)) {
                        if (K(lt) == TK_BRANCH) {
                            SSR* target = (K(SRC(lt)) == TK_CODEADDR) ? SRC(lt)->u.sym.u.ssr : 0;
                            if (target == (SSR*)movedLab->u.ins.x24.label)
                                hit = 1;
                        } else {
                            TUPLE* c;
                            if (lt->u.sw.deflt == movedLab)
                                hit = 1;
                            for (c = lt->u.sw.cases; c != 0 && !hit; c = NEXT(c))
                                if (c->u.cs.label == movedLab)
                                    hit = 1;
                        }
                    }
                    if (!hit)
                        continue;
                    if (newLab == 0)
                        newLab = FgMakeLabelInBlock(newlabel(), ob);
                    if (K(lt) != TK_BRANCH) {
                        TupReplaceSwitchCaseTarget(lt, 0, newLab);
                    } else {
                        TUPLE* oldLeaf = SRC(lt);
                        TUPLE* lbl = ((SSR_LABEL*)oldLeaf->u.sym.u.ssr)->tuple;
                        TUPLE* rn = lbl->u.label.refs;
                        TUPLE* leaf;
                        TUPLE* node;
                        // drop this branch's reference node from the old label
                        if (rn->u.brl.tup == lt) {
                            lbl->u.label.refs = NEXT(rn);
                            if (NEXT(rn) != 0)
                                NEXT(rn)->u.brl.tail = rn->u.brl.tail;
                        } else {
                            TUPLE* p = rn;
                            while (NEXT(p)->u.brl.tup != lt)
                                p = NEXT(p);
                            rn = NEXT(p);
                            NEXT(p) = NEXT(rn);
                            if (rn == lbl->u.label.refs->u.brl.tail)
                                lbl->u.label.refs->u.brl.tail = p;
                        }
                        TupFree(rn);
                        ((SSR_LABEL*)oldLeaf->u.sym.u.ssr)->refCount--;
                        // reference the new label instead
                        node = TupAllocInl(TK_BRLIST);
                        node->u.brl.tup = lt;
                        if (newLab->u.label.refs == 0)
                            newLab->u.label.refs = node;
                        else
                            NEXT(newLab->u.label.refs->u.brl.tail) = node;
                        newLab->u.label.refs->u.brl.tail = node;
                        newLab->u.ins.x24.label->refCount++;
                        leaf = TupAllocInl(TK_CODEADDR);
                        OPC(leaf) = 0x284;
                        leaf->u.sym.u.ssr = (SSR*)newLab->u.ins.x24.label;
                        TupReplaceSrc(lt, oldLeaf, leaf);
                    }
                }
            }
            total = PogoOptScaleCounts(ob, nb, total, nextNode, 0);
            PogoOptBreakTailDupFallThrough(f, nb, ob);
            cur = nextNode;
        }
    }
    if (!changed)
        return 0;
    PogoNoConsistencyCheck = 1;
    return 1;
}

// 10cadd10  split the counts of block orig between it and its copy dup: count stays on orig, the rest moves to dup;
// every branch / call count record is divided in the same ratio. Returns the count flowing on to the next trace block
i64 __fastcall PogoOptScaleCounts(BLOCK* orig, BLOCK* dup, i64 count, TRACEBLOCK* node, int x)
{
    i64 oc = BLK_COUNT(orig);
    i64 sumO = 0;       // lVar8: counts given to single-count records of orig so far
    i64 sumD = 0;       // local_30: ... and what is left on dup's
    TUPLE* d;
    TUPLE* o;

    if (oc < count) {
        count = oc;
        if (FPogoHasScaledInlinee == 0)
            PogoCountCheckFailed = 1;
    }
    BLK_COUNT(orig) = count;
    BLK_COUNT(dup) = oc - count;
    dup->has_count = 1;
    d = NEXT(dup->first);
    if (K(d) == TK_LABEL)
        d = NEXT(d);
    o = NEXT(orig->first);
    if (K(o) == TK_LABEL)
        o = NEXT(o);
    for (; K(d) != TK_BLOCK; d = NEXT(d), o = NEXT(o)) {
        char* ro;
        char* rd;
        i64 newCount = count;

        if (!ISINS(d) || (ro = PR(o)) == 0)
            continue;
        rd = PR(d);
        if (*(int*)(ro + 4) == 0x12) {
            if ((AT8(ro, 0x49) & 1) != 0 && (AT8(ro, 0x49) & 2) != 0) {
                i64 oldD = AT64(rd, 0x28);
                i64 portion;
                if (AT64(ro, 0x28) != oldD)
                    PogoCountCheckFailed = 1;
                if (oc == 0)
                    portion = 0;
                else {
                    portion = (AT64(ro, 0x28) * count) / oc;
                    if (oc < portion)
                        PogoCountCheckFailed = 1;
                }
                sumO += portion;
                AT64(rd, 0x28) = oldD - portion;
                AT64(ro, 0x28) = portion;
                sumD += AT64(rd, 0x28);
                newCount = count - portion;
            }
        } else {
            i64 dTaken = AT64(rd, 0x20);
            i64 oTaken = AT64(ro, 0x20);
            i64 oNot = AT64(ro, 0x28);
            i64 portion;
            if (oTaken != dTaken)
                PogoCountCheckFailed = 1;
            if (oNot != AT64(rd, 0x28))
                PogoCountCheckFailed = 1;
            if (count == 0)
                portion = 0;
            else {
                portion = (oTaken * count) / (oNot + oTaken);
                if (count < portion)
                    PogoCountCheckFailed = 1;
            }
            AT64(rd, 0x20) = dTaken - portion;
            AT64(ro, 0x20) = portion;
            AT64(ro, 0x28) = count - portion;
            if (count - portion < 0)
                PogoCountCheckFailed = 1;
            AT64(rd, 0x28) -= count - portion;
            if (AT64(rd, 0x28) < 0)
                PogoCountCheckFailed = 1;
            if (count != oc - sumO)
                PogoCountCheckFailed = 1;
            if (AT64(rd, 0x20) + AT64(rd, 0x28) != BLK_COUNT(dup) - sumD)
                PogoCountCheckFailed = 1;
            if (node != 0) {
                ARC* arc = (ARC*)orig->n.succs;
                if (arc->e.next_succ != 0 && ARC_DST((ARC*)arc->e.next_succ) == NEXTBLK(orig))
                    arc = (ARC*)arc->e.next_succ;
                if (ARC_DST(arc) == node->blk) {
                    newCount = count - portion;
                    if (count < count - portion)
                        PogoCountCheckFailed = 1;
                } else {
                    newCount = portion;
                    if (count < portion)
                        PogoCountCheckFailed = 1;
                }
            }
        }
        count = newCount;
    }
    return count;
}

// 10cae0e0  after the copy nb of a block: if nb falls through, give it an explicit jump to the block that followed orig
void __fastcall PogoOptBreakTailDupFallThrough(FUNC* f, BLOCK* nb, BLOCK* orig)
{
    TUPLE* last = PREV(nb->end);
    TUPLE* lab;

    if (ISINS(last) && TupHasFallThrough(last) == 0)
        return;
    if (K(last) == TK_LABEL)
        FgAddArc(f, nb, NEXTBLK(orig));
    lab = TupFindOrMakeAnAdjacentLabel(nb->first);
    lab->u.ins.x20.bb = NEXTBLK(orig);
    if (!IS_UNCOND(last) && K(last) != TK_SWITCH) {
        FgBreakFallThrough2(nb, NEXTBLK(orig), last, f);
        return;
    }
    TupReplaceBranchTarget(last, FgIsTransferTarget(last, lab), 0);
}

// 10cae1b0  a new empty block at the end of the function (before the exit block)
BLOCK* __fastcall PogoOptNewBlock(FUNC* f)
{
    BLOCK* ex = LASTBLK(f);
    TUPLE* m;
    BLOCK* nb;
    TUPLE* lf;
    TUPLE* before;

    if (SdsuIsValid != 0) {
        TUPLE* lt = PREV(PREVBLK(ex)->end);
        if (!(ISINS(lt) && TupHasFallThrough(lt) == 0)) {
            TUPLE* lab = TupFindOrMakeAnAdjacentLabel(ex->first);
            lab->u.ins.x20.bb = ex;
            if (LINE(lt) != 0) {
                LineOffset = LINE(lt);
                LineNumber = f->baseLine + LINE(lt);
            }
            TupMakeBranch(JMP_OPC, 0, lab, 0, 0, TupInsertBefore, NEXT(lt));
        }
    }
    m = TupAlloc(TK_BLOCK);
    OPC(m) = 0x2f3;
    LINE(m) = 0;
    before = PREV(ex->first);
    InsAfter(before, m);
    lf = ex->first;
    nb = (BLOCK*)GrInsertNode(&f->fg->g, &ex->n);
    nb->number = -1;
    nb->eh_depth = -1;
    nb->first = m;
    nb->end = lf;
    nb->f17e = 0;
    m->u.ins.x20.bb = nb;
    if (nb->n.prev != 0)
        ((BLOCK*)nb->n.prev)->end = m;
    nb->f17e = ex->f17e;
    nb->eh_depth = ex->eh_depth;
    nb->loop = ex->loop;
    return nb;
}

// 10cae2d0  a copy of block b in a new block: the tuples (without the label) and the successor arcs
BLOCK* __fastcall PogoOptDuplicateBlock(FUNC* f, BLOCK* b)
{
    BLOCK* nb = PogoOptNewBlock(f);
    TUPLE* end = b->end;

    if (NEXT(b->first) != end) {
        TUPLE* first = NEXT(b->first);
        if (K(first) == TK_LABEL)
            first = NEXT(first);
        if (first != end) {
            TUPLE* endPrev = PREV(end);
            TUPLE* copy;
            TUPLE* old;
            TUPLE* head;
            TUPLE* tl;
            TUPLE* nx;
            ARC* a;

            NEXT(endPrev) = 0;
            if (SdsuIsValid != 0)
                copy = TupCopyUniqueList(first);
            else
                copy = TupCopyList(first);
            NEXT(endPrev) = b->end;
            head = nb->first;
            old = NEXT(head);
            NEXT(head) = copy;
            tl = copy;
            PREV(copy) = head;
            if (old != 0) {
                nx = NEXT(tl);
                while (nx != 0) {
                    tl = nx;
                    nx = NEXT(tl);
                }
                NEXT(tl) = old;
                PREV(old) = tl;
            }
            for (a = (ARC*)b->n.succs; a != 0; a = (ARC*)a->e.next_succ)
                FgAddArcInl(f, nb, ARC_DST(a));
        }
    }
    return nb;
}

// 10cae3b0  delete the code (and the successor arcs) of blocks that follow a transfer and have no entry label
void __fastcall PogoOptRemoveDeadCode(FUNC* f)
{
    BLOCK* b = FIRSTBLK(f);
    int dead = 0;

    for (;;) {
        if (b == 0 || b == LASTBLK(f))
            return;
        if (dead) {
            TUPLE* t = NEXT(b->first);
            while (K(t) == TK_LABEL) {
                TUPLE* refs = t->u.label.refs;
                if (refs != 0 && refs->u.brl.tup != 0 && NEXT(refs) == 0 && refs->u.brl.tup == PREV(t)
                    && OPC(refs->u.brl.tup) == 0x2c0) {
                    TUPLE* g = refs->u.brl.tup;
                    if (PREV(g) != 0) NEXT(PREV(g)) = NEXT(g);
                    if (NEXT(g) != 0) PREV(NEXT(g)) = PREV(g);
                    PREV(g) = 0;
                    NEXT(g) = 0;
                    TupFree(g);
                }
                if (!FgCanRemoveLabel(t)) {
                    dead = 0;
                    break;
                }
                TupRemoveLabel(t);
                t = NEXT(b->first);
            }
            if (K(t) == TK_TUPLIST && OPC(t) == 0x2ce) {
                dead = 0;
                goto live;
            }
            if (OPC(t) == 0x301) {
                for (t = NEXT(t); t != 0; t = NEXT(t))
                    if (ISINS(t) || K(t) == TK_LABEL)
                        break;
                if (K(t) != TK_LABEL) {
                    NEXT(PREV(t)) = NEXT(t);
                    PREV(NEXT(t)) = PREV(t);
                    TupFree(t);
                }
                dead = 0;
                goto live;
            }
            if (!dead)
                goto live;
            while (K(t) != TK_BLOCK) {
                TUPLE* nx = NEXT(t);
                if (K(t) == TK_BRANCH) {
                    TupFreeList(t->u.br.ccsetters);
                    t->u.br.ccsetters = 0;
                    TupRemove(t);
                } else if (K(t) == TK_SWITCH) {
                    TupFreeList(t->u.sw.cases);
                    t->u.sw.cases = 0;
                    TupRemove(t);
                } else if (ISINS(t)) {
                    NEXT(PREV(t)) = NEXT(t);
                    PREV(NEXT(t)) = PREV(t);
                    TupFree(t);
                }
                t = nx;
            }
            {
                GREDGE* e = b->n.succs;
                while (e != 0) {
                    GREDGE* nx = e->next_succ;
                    GrDeleteEdge(&f->fg->g, e);
                    e = nx;
                }
                b->n.succs = 0;
            }
        } else {
        live:
            if (ISINS(PREV(b->end)) && TupHasFallThrough(PREV(b->end)) == 0)
                dead = 1;
        }
        b = NEXTBLK(b);
    }
}

// 10cae590  the PGO block-layout driver: total the taken counts, run the peepholes, form and move the traces
NOINL
void __fastcall PogoOptCodeMotion(FUNC* f)
{
    freememInl(7);
    if (PogoScenarioDeadFunction == 0) {
        PogoOptTotalTaken(f, 0);
        PogoOptPeeps(f);
        PogoOptBuildRuns(f);
        if (PogoFlag == 0)
            return;
        PogoOptTotalTaken(f, "Trace formation");
        PogoOptBranchPairPeep(f);
    }
    freememInl(7);
}
INL

// log the line a peephole fired at
static void PogoOptLogLine(FUNC* f, TUPLE* t, const char* fmt)
{
    unsigned line = LineNumber;
    if (LINE(t) != 0) {
        LineOffset = LINE(t);
        line = f->baseLine + LineOffset;
    }
    LineNumber = LinVirtualToPhysicalLine(line);
    PogoWriteLog(fmt, LineNumber);
}

// 10cae640  peephole: two compare/branch pairs on the same operand where the second branch is the hotter: swap
// them (reordering the comparisons) when the counts say it pays; repeats until nothing changes
void __fastcall PogoOptPeeps(FUNC* f)
{
    int changed = 1;
    TUPLE* end;
    TUPLE* t;

    while (changed) {
        changed = 0;
        end = LASTBLK(f)->end;
        t = NEXT(FIRSTBLK(f)->first);

        if (t == end)
            return;
        do {
            TUPLE* br1 = NEXT(t);
            TUPLE* adv = br1;

            if (OPC(t) == 0x2f && K(br1) == TK_BRANCH && IS_CBRANCH(br1)) {
                TUPLE* q;
                for (q = NEXT(br1); q != 0; q = NEXT(q)) {
                    TUPLE* br2;
                    char* r1;
                    char* r2;
                    i64 t1, t2;

                    if (!ISINS(q) && K(q) != TK_LABEL)
                        continue;
                    br2 = NEXT(q);
                    if (OPC(q) != 0x2f || br2 == 0 || K(br2) != TK_BRANCH || !IS_CBRANCH(br2)
                        || K(SRC(br1)) != TK_CODEADDR || LBLSSR(SRC(br1))->cls != 3 || LBLSSR(SRC(br1))->tuple == 0
                        || K(SRC(br2)) != TK_CODEADDR || LBLSSR(SRC(br2))->cls != 3 || LBLSSR(SRC(br2))->tuple == 0)
                        break;
                    r1 = PR(br1);
                    r2 = PR(br2);
                    adv = q;
                    if (*(int*)(r1 + 0x10) == 3 || *(int*)(r2 + 0x10) == 3)
                        break;
                    t1 = AT64(r1, 0x20);
                    t2 = AT64(r2, 0x20);
                    if (t1 < AT64(r2, 0x28) && TupCmpLeafs(SRC(t), SRC(q)) != 0) {
                        TUPLE* nx = TupFindNextLabelOrInstr(br2);
                        if (K(nx) == TK_LABEL && BR_TARGET(br1) == nx) {
                            FgMakeGoto(BR_TARGET(br2), BR_TARGET(br2)->u.ins.x20.bb->first);
                            TupInvertCBranch(br2);
                            TupReplaceBranchTarget(br2, nx, 0);
                            t2 = AT64(r2, 0x20);
                        }
                    }
                    if (t2 == 0 || t2 <= t1)
                        break;
                    if (TupCmpLeafs(SRC(t), SRC(q)) == 0) {
                        TUPLE* s0 = SRC(q);
                        if ((1 << K(s0)) & TK_MEMREF_MASK)
                            break;
                        if (K(s0) == TK_SYM && (s0->u.leaf.lflags & 0x40) != 0)
                            break;
                        if (TupCmpLeafs(SRC(br1), SRC(br2)) != 0
                            && ((br1->u.h.type & 0xf) != 1 || (br2->u.h.type & 0xf) != 1
                                || K(SRC(t)) != TK_ICONST || K(SRC(q)) != TK_ICONST))
                            break;
                    } else {
                        TUPLE* s0 = SRC(q);
                        if ((1 << K(s0)) & TK_MEMREF_MASK)
                            break;
                        if (K(s0) == TK_SYM && (s0->u.leaf.lflags & 0x40) != 0)
                            break;
                        if (K(SRC(br1)) == TK_SYM && (SRC(br1)->u.leaf.lflags & 0x40) != 0)
                            break;
                        if ((1 << K(SRC(br1))) & TK_MEMREF_MASK)
                            break;
                        if (TupCmpLeafs(SRC(br1), SRC(br2)) != 0)
                            break;
                    }
                    if (TupListUsesRegInternal(TupFindNextInstr(t), DST(q)->u.reg.reg) == 0
                        && TupListUsesRegInternal(TupFindNextInstr(q), DST(q)->u.reg.reg) == 0) {
                        TupMoveBefore(q, t);
                        TupMoveBefore(br2, t);
                        AT64(r2, 0x28) += t1;
                        AT64(r1, 0x28) -= t2;
                        changed = 1;
                        adv = t;
                        if (PogoLogFile != 0)
                            PogoOptLogLine(f, t, "PEEP:\tComparisons reordered near line %lu\n");
                    }
                    break;
                }
            }
            t = adv;
        } while (t != end);
    }
}

// 10caeaa0  peephole: an unconditional branch preceded by a conditional one: swap them when the conditional one is
// the less taken (invert the branch, exchange the targets), or reorder two conditional branches that exclude each other
void __fastcall PogoOptBranchPairPeep(FUNC* f)
{
    TUPLE* t;
    unsigned labNo = 0;
    int n = 0;

    for (t = FIRSTBLK(f)->first; t != 0; t = NEXT(t)) {
        if (K(t) == TK_LABEL)
            AT32(t, 0x34) = ++n;       // number the labels (reuses the TK_LABEL f28 slot) [I]
    }
    for (t = FIRSTBLK(f)->first; t != 0; t = NEXT(t)) {
        TUPLE* lab1;
        TUPLE* t2;

        if (K(t) == TK_LABEL)
            labNo = AT32(t, 0x34);
        if (K(t) == TK_BRANCH && IS_CBRANCH(t) && (t->u.h.iflags & 8) == 0 && AT32(t, 0x2c) == 0
            && K(SRC(t)) == TK_CODEADDR && LBLSSR(SRC(t))->cls == 3 && (lab1 = LBLSSR(SRC(t))->tuple) != 0) {
            for (t2 = NEXT(t); t2 != 0; t2 = NEXT(t2)) {
                if (ISINS(t2) || K(t2) == TK_LABEL) {
                    TUPLE* lab2;
                    char* r1;
                    char* r2;
                    if (K(t2) != TK_BRANCH || (t2->u.h.iflags & 8) != 0 || AT32(t2, 0x2c) != 0 || TupHasBranchLabel(t2) == 0)
                        break;
                    if (t2->u.br.ccsetters == 0 && OPC(t2) != 0x2c6 && IS_UNCOND(t2)) {
                        lab2 = BR_TARGET(t2);
                        r1 = PR(t);
                        {
                            int fwd1 = (labNo < AT32(lab1, 0x34));
                            int fwd2 = (labNo < AT32(lab2, 0x34));
                            if (fwd1) {
                                // forward conditional branch: compare against the unconditional's weight
                                if (fwd2) {
                                    if (AT64(r1, 0x20) < AT64(r1, 0x28))
                                        break;
                                } else if (AT64(r1, 0x28) <= AT64(r1, 0x20))
                                    break;
                            } else {
                                if (fwd2)
                                    break;
                                if (AT64(r1, 0x28) <= AT64(r1, 0x20))
                                    break;
                            }
                        }
                        TupInvertCBranch(t);
                        TupReplaceBranchTarget(lab2, t, 0);
                        TupReplaceBranchTarget(lab1, t2, 0);
                        if (PogoLogFile != 0)
                            PogoOptLogLine(f, t, "PEEP:\tReordered conditional/unconditional branch pair near line %lu\n");
                    } else {
                        if ((TupCCExclude[t->u.h.type & 0xf] & (1u << (t2->u.h.type & 0xf))) == 0)
                            break;
                        r2 = PR(t2);
                        r1 = PR(t);
                        if (AT64(r2, 0x20) <= AT64(r1, 0x20))
                            break;
                        AT64(r2, 0x28) += AT64(r1, 0x20);
                        AT64(r1, 0x28) -= AT64(r2, 0x20);
                        TupMoveBefore(t2, t);
                        if (PogoLogFile != 0)
                            PogoOptLogLine(f, t, "PEEP:\tConditional branches reordered near line %lu\n");
                    }
                    break;
                }
            }
        }
    }
}

// 10caedc0  put the separated (dead) code behind a jump and mark its start with the .text$x segment pragma
void __fastcall PogoOptSeparateDeadCode(FUNC* f, BLOCK* anchor)
{
    BLOCK* prev;
    TUPLE* lastIns;
    TUPLE* pragma;

    if (PogoMaxCount == 0)
        return;
    if (anchor == 0)
        return;
    prev = PREVBLK(anchor);
    for (lastIns = PREV(prev->end); lastIns != 0; lastIns = PREV(lastIns))
        if (ISINS(lastIns))
            break;
    if (lastIns == 0 || TupHasFallThrough(lastIns) != 0) {
        TUPLE* nx;
        for (nx = NEXT(prev->end); nx != 0; nx = NEXT(nx))
            if (ISINS(nx))
                break;
        if (K(nx) == TK_BRANCH && IS_UNCOND(nx)) {
            prev = NEXTBLK(prev);
        } else {
            TUPLE* lab;
            if (LINE(nx) != 0) {
                LineOffset = LINE(nx);
                LineNumber = f->baseLine + LINE(nx);
            }
            lab = TupFindOrMakeAnAdjacentLabel(nx);
            TupMakeBranch(JMP_OPC, 0, lab, 0, 0, TupInsertBefore, prev->end);
        }
    }
    if (FPogoSeparatedCode == 0) {
        FPogoSeparatedCode = 1;
        pragma = TupAlloc(TK_PRAGMA);
        OPC(pragma) = 0x301;
        LINE(pragma) = 0;
        pragma->u.ins.x20.operand = build_septext_segm_comdat(f->entry);
        InsAfter(prev->end, pragma);
        return;
    }
    ICE(0x12ae);
}

// 10caef20  total the taken counts of the conditional branches (and a lower bound); with `what` print the change
// since the last call, without it remember the total
i64 __fastcall PogoOptTotalTaken(FUNC* f, char* what)
{
    TUPLE* t;
    i64 total;
    i64 lower;

    if (PogoLogFilename == 0 && (AT8(Module, 0x44c) & 2) == 0)
        return 0;
    total = 0;
    lower = 0;
    for (t = FIRSTBLK(f)->first; t != 0; t = NEXT(t)) {
        char* pr;
        if (K(t) == TK_BRANCH && IS_CBRANCH(t) && (pr = PR(t)) != 0) {
            i64 taken = AT64(pr, 0x20);
            i64 notTaken = AT64(pr, 0x28);
            lower += (taken < notTaken) ? taken : notTaken;
            total += taken;
        }
    }
    if (what != 0) {
        PogoPrint("OPT:\t%s  Before: %I64d  After: %I64d  (lower bound %I64d)\n", what, PogoDynBefore, total, lower);
        return total;
    }
    PogoDynBefore = total;
    return total;
}

// 10caf040  find the hot path (trace) through the SESE region r, from entry to exit, following the heaviest arcs;
// decides whether the region is worth tail-duplicating (r->flags: 4 trace covers it, 8 skip, 0x10 rebuilt)
NOINL
TRACE* __fastcall PogoOptSESETrace(FUNC* f, POGOSESEREGION* r)
{
    TRACE* tr;
    TRACEBLOCK* nd;
    BLOCK* b;
    ARC* a;
    GRNODE* gn;
    i64 entryCount;
    i64 minCount;
    int nblk;
    TRACEBLOCK* cur;
    TRACEBLOCK* prevN;
    unsigned oldFlags;

    r->flags = (r->flags & 0xffffffebu) | 8;
    if (PogoScenarioDeadFunction != 0)
        return 0;
    tr = (TRACE*)getmem(7, 0x20);
    nd = (TRACEBLOCK*)getmem(7, 8);
    tr->first = nd;
    nd->blk = r->entry;
    for (gn = f->fg->g.first; gn != 0; gn = gn->next)
        gn->flags &= ~BLK_TRACEMARK;
    for (a = (ARC*)r->entry->n.preds; a != 0; a = (ARC*)a->e.next_pred)
        if (ARC_SRC(a) != r->entry)
            ARC_SRC(a)->n.flags |= BLK_TRACEMARK;
    for (a = (ARC*)r->exit->n.succs; a != 0; a = (ARC*)a->e.next_succ)
        if (ARC_DST(a) != r->entry)
            ARC_DST(a)->n.flags |= BLK_TRACEMARK;
    b = nd->blk;
    entryCount = BLK_COUNT(b);
    minCount = entryCount;
    nblk = 1;
    prevN = nd;
    for (;;) {
        ARC* best = 0;
        TRACEBLOCK* nn;
        tr->last = prevN;
        b->n.flags |= BLK_TRACEMARK;
        for (a = (ARC*)b->n.succs; a != 0; a = (ARC*)a->e.next_succ) {
            if ((ARC_DST(a)->n.flags & BLK_TRACEMARK) == 0) {
                if (best != 0 && a->count <= best->count)
                    continue;
                best = a;
            }
        }
        if (best == 0)
            break;
        if (best->count < minCount)
            minCount = best->count;
        nn = (TRACEBLOCK*)getmem(7, 8);
        prevN->next = nn;
        nn->blk = ARC_DST(best);
        prevN = nn;
        b = nn->blk;
        if (b->number != -1)
            nblk++;
    }
    if (prevN->blk != r->exit)
        return 0;
    r->nblocks = nblk;
    if (nblk == (r->exit->number - r->entry->number) + 1) {
        r->flags |= 4;
        return tr;
    }
    if (tr->first == tr->last)
        return tr;
    oldFlags = r->flags;
    if ((oldFlags & 2) == 0) {
        r->flags = (oldFlags & ~8u) | ((PogoOptHotTrace(tr) == 0) ? 8u : 0u);
        return tr;
    }
    {
        unsigned ninstr = 0;
        unsigned nbr = 0;
        int sawSide = 0;
        BLOCK* want = 0;
        TRACEBLOCK* n2;
        unsigned instrTotal = 0;

        for (n2 = tr->first->next; ; n2 = n2->next) {
            BLOCK* nb;
            ARC* pa;
            if (n2 == 0)
                break;
            nb = n2->blk;
            for (pa = (ARC*)nb->n.preds; pa != 0; pa = (ARC*)pa->e.next_pred) {
                BLOCK* ps = ARC_SRC(pa);
                if ((ps->n.flags & BLK_TRACEMARK) == 0) {
                    if (want != 0)
                        return tr;
                    sawSide = 1;
                }
                if (nb->number <= ps->number
                    && ((nb->n.flags & BLK_BACKEDGE) != 0 || FBV_TEST(ps->dom, nb->number))) {
                    if (sawSide)
                        return tr;
                    if (want != 0)
                        return tr;
                    want = ps;
                }
            }
            if (sawSide) {
                TUPLE* t;
                for (t = NEXT(nb->first); t != nb->end; t = NEXT(t)) {
                    if (ISINS(t)) {
                        instrTotal++;
                        if (K(t) == TK_BRANCH && !IS_UNCOND(t) && BR_TARGET(t)->u.ins.x20.bb != nb)
                            nbr++;
                    }
                    ninstr = instrTotal;
                }
                if (K(PREV(nb->end)) == TK_SWITCH)
                    return tr;
            } else if (nb == want)
                want = 0;
        }
        if (sawSide) {
            i64 pct64;
            unsigned pct;
            if (ninstr > 0xf || nbr > 1 || Speed == 0 || entryCount < 0 || entryCount == 0)
                return tr;
            pct64 = (minCount * 100) / entryCount;
            pct = (unsigned)pct64;
            if (pct64 < 0x28)
                return tr;
            if (PogoOptHotTrace(tr) == 0)
                return tr;
            if (pct64 <= 0xffffffffi64 && pct < (ninstr * 200) / 0xf)
                return tr;
            r->flags = oldFlags | 0x10;
            PogoFromSplitting = 1;
            PogoOptTailDuplicate(tr->first, f, ninstr * 200);
            PogoFromSplitting = 0;
            PogoFlakyCounts = 1;
            PogoOptRemoveDeadCode(f);
            for (a = (ARC*)r->entry->n.preds; a != 0; a = (ARC*)a->e.next_pred)
                if (ARC_SRC(a) != r->entry)
                    ARC_SRC(a)->n.flags |= BLK_TRACEMARK;
            for (a = (ARC*)r->exit->n.succs; a != 0; a = (ARC*)a->e.next_succ)
                if (ARC_DST(a) != r->exit)
                    ARC_DST(a)->n.flags |= BLK_TRACEMARK;
            {
                TRACEBLOCK* pn = tr->first;
                TRACEBLOCK* nx;
                for (nx = pn->next; nx != 0; nx = nx->next) {
                    ARC* pa;
                    for (pa = (ARC*)pn->blk->n.preds; pa != 0; pa = (ARC*)pa->e.next_pred)
                        if ((ARC_SRC(pa)->n.flags & BLK_TRACEMARK) == 0)
                            return tr;
                    pn = nx;
                }
            }
        }
    }
    r->flags &= 0xfffffff7u;
    return tr;
}
INL

// 10caf520  is the trace's instruction-weighted count at least the hot threshold of the profile
int __fastcall PogoOptHotTrace(TRACE* t)
{
    TRACEBLOCK* n;
    i64 sum = 0;

    for (n = t->first; n != 0; n = n->next) {
        BLOCK* b = n->blk;
        TUPLE* x;
        for (x = NEXT(b->first); x != b->end; x = NEXT(x))
            if (ISINS(x))
                sum += *(i64*)((char*)b + 0x190);
    }
    return sum >= *(i64*)((char*)PogoFuncRec + 0x48);
}

// 10caf590  canonical form of a block that ends without a transfer: returns 1 when the block was deleted
// (an unconditional goto only), otherwise makes the fall-through explicit
int __fastcall PogoOptCanonBlock(FUNC* f, BLOCK* b)
{
    TUPLE* last = PREV(b->end);
    BLOCK* nb = NEXTBLK(b);
    TUPLE* t;

    if (ISINS(last) && TupHasFallThrough(last) == 0)
        goto zero;
    t = NEXT(nb->first);
    if (K(t) != TK_LABEL) {
        if (K(t) == TK_BRANCH && t->u.br.ccsetters == 0 && OPC(t) != 0x2c6 && IS_UNCOND(t) && OPC(t) != 0x2c8) {
            if (TupHasBranchLabel(t) != 0 && (t->u.h.iflags & 8) == 0)
                FgChangeSource((ARC*)nb->n.succs, b, f);
            TupMoveAfter(t, PREV(b->end));
            FgDeleteBlock(f, nb);
            return 1;
        }
        {
            SSR_LABEL* ls = newlabel();
            TUPLE* lt = TupAlloc(TK_LABEL);
            lt->u.ins.x24.label = ls;
            OPC(lt) = 0x2f2;
            ls->tuple = lt;
            LINE(lt) = 0;
            InsAfter(nb->first, lt);
            lt->u.ins.x20.bb = nb;
            LINE(lt) = LINE(NEXT(nb->first));
        }
    }
    if (LINE(last) != 0) {
        LineOffset = LINE(last);
        LineNumber = f->baseLine + LINE(last);
    }
    TupMakeBranch(JMP_OPC, 0, NEXT(nb->first), 0, 0, TupInsertBefore, b->end);
zero:
    return 0;
}

// 10caf6f0  canonicalise every block's end; renumber the blocks when one was deleted
void __fastcall PogoOptCanonFlowGraph(FUNC* f)
{
    BLOCK* b;
    unsigned changed = 0;
    int n;

    for (b = NEXTBLK(FIRSTBLK(f)); b != 0; b = NEXTBLK(b)) {
        if (b->n.succs != 0 && NEXTBLK(b) != LASTBLK(f)) {
            TUPLE* t = NEXT(b->first);
            if (t != 0) {
                do {
                    if (ISINS(t) || K(t) == TK_LABEL)
                        goto docall;
                    if (K(t) == TK_BLOCK)
                        goto next;
                    t = NEXT(t);
                } while (t != 0);
                goto next;
            docall:
                changed |= PogoOptCanonBlock(f, b);
            }
        }
    next:;
    }
    n = FgBlockCount;
    if (changed != 0) {
        n = 0;
        for (b = FIRSTBLK(f); b != 0; b = NEXTBLK(b))
            b->number = n++;
        if (n < 0x7fffffff) {
            FgBlockCount = n;
            return;
        }
        MultiByteToWideChar(0xfde9, 0, f->entry->name, -1, Tmp_wbufname, 0x1020);
        fatal(0x35, Tmp_wbufname);
    }
}
