// c2.dll lg.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\lg.obj, source P2\lg.c): loop graph. Finds the natural
// (and irreducible) loops of the flow graph, builds the LOOP tree, fixes up loop tails, removes break blocks,
// finds exit blocks, makes zero-trip tests, landing pads and sink pads.
// First draft (see lg.md): functions in original address order, each with its VA.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"lg.c"

/* ---- il.h: tuple / block access shorthands (same as fg.c) ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define SRC(t)      ((t)->u.instr.src)
#define NEXTBLK(b)  ((BLOCK*)(b)->n.next)
#define PREVBLK(b)  ((BLOCK*)(b)->n.prev)
#define ARC_SRC(a)  ((BLOCK*)(a)->e.src)
#define ARC_DST(a)  ((BLOCK*)(a)->e.dst)
#define FOR_SUCC(a, b) for ((a) = (ARC*)(b)->n.succs; (a); (a) = (ARC*)(a)->e.next_succ)
#define FOR_PRED(a, b) for ((a) = (ARC*)(b)->n.preds; (a); (a) = (ARC*)(a)->e.next_pred)
// conditional branch: has a cc-setter list, or OPQUESTION-like 0x2c6, or one of the WVM conditional jumps
#define IS_CBRANCH(b) ((b)->u.br.ccsetters || OPC(b) == 0x2c6 \
    || (OPC(b) > 0x315 && OPC(b) < 0x477 && OPC(b) != 0x381 && OPC(b) != 0x399 && OPC(b) != 0x408 && OPC(b) != 0x409))
#define IS_GOTO(t)   (K(t) == TK_BRANCH && !IS_CBRANCH(t))           // unconditional jump
#define JMP_OPC      (Wvm_flag ? 0x2c0 : 0x10)                        // OPGOTO under WVM, x86 jmp otherwise
#define LABEL_FLAGS(s) (*(unsigned*)((char*)(s) + 0x43))          // SSR_LABEL +0x43 (il.h SSR_LABEL.rest[0]): bit2 merge target
#define BLK_LAST(b)  (PREV((b)->end))                        // last tuple of block b
#define BLK_LABEL(b) (NEXT((b)->first))                      // the TK_LABEL after the block's TK_BLOCK (if any)

/* ---- il.h: LOOP.flags bits (LOOP.flags 0x4c) ---- */
#define LOOPF_IRREDUCIBLE 0x1   // irreducible (or contains EH tail, bit 2); LOOPF_EH marks an EH block inside
#define LOOPF_EH          0x4
#define LOOPF_ZTRIP       0x2   // set by LgZtripTest1 after it made the zero-trip test

/* ---- il.h: BLOCK.n.flags bits used here (0x10d: GRNODE.flags) ---- */
#define BLKF_VISITED   0x00000001   // the search mark of LgB1ReachesB2Search
#define BLKF_LANDING   0x08000000   // block is a landing pad
#define BLKF_SINK      0x10000000   // block is a sink pad (no merge)
#define BLKF_LOOPMASK  0xe7ffffff   // cleared on every block before the pads are made

/* ---- c2.h "lg.obj" globals ---- */

/* ---- fg.obj / graph.obj (declared once in fg.c; to move to a fg.h) ---- */

/* ---- pogo*.obj ---- */

/* ---- lg.obj (this module; c2sigs lg) ---- */

/* ---- helpers (the original inlined these) ---- */
// stream links: put n before t
static __forceinline void InsBefore(TUPLE* t, TUPLE* n) { PREV(n) = PREV(t); PREV(t) = n; NEXT(n) = t; NEXT(PREV(n)) = n; }
// the arc FgAddArc just made gets the block's count when the block has one (open-coded after each FgAddArc here)
static __forceinline void ArcCopyCount(ARC* a, BLOCK* b)
{
    if (b->has_count) {
        a->count = b->count;
        a->count_valid = 1;
    }
}
// word-wise FBV ops (FbvCopy / FbvOr / FbvEq as LgFindReachableGraph inlined them)
static __forceinline int FbvWords(FBV* v) { return (v->nbits + 63) >> 6; }

// does `inner` lie in `outer` (outer == inner or one of its ancestors)? the original inlined LgIsParentLoop here
#define IN_LOOP(outer, inner) LgIsParentLoop((outer), (inner))

// 10b85e10
#pragma inline_depth(0)
void __fastcall LgBuildLoopGraphMinimal(FUNC* f, int landingPad)
{
    BLOCK* b;
    LOOP* l;

    LgMaxLoopNestLevel = 0;
    if (LgFlowGraphMayHaveLoops(f)) {
        LgFindLoops(f, 0);
        for (b = (BLOCK*)f->fg->g.first; b; b = NEXTBLK(b))
            b->n.flags &= BLKF_LOOPMASK;
        for (l = f->loops; l; l = l->next) {
            LgFindExitBlocks(l->child, f, 2);
            LgFindExitBlocks1(l, f, 1);
        }
        if (landingPad)
            LgMakeLandingPad(f->loops, f);
    } else {
        f->loops = 0;
    }
}
#pragma inline_depth()

// 10b85e90
#pragma inline_depth(0)
// FgNumberBlocksHelper's renumbering loop as c2 inlined it at two sites here
static __forceinline void LgBuildNumberBlocks(FUNC* f)
{
    BLOCK* b = (BLOCK*)f->fg->g.first;
    int n = 0;

    for (; b; b = NEXTBLK(b))
        b->number = n++;
    if (n >= 0x7fffffff) {
        MultiByteToWideChar(0xfde9, 0, f->entry->name, -1, Tmp_wbufname, 0x1020);
        fatal(0x35, Tmp_wbufname);
    }
    FgBlockCount = n;
}
void __fastcall LgBuildLoopGraph(FUNC* f, int ztrip)
{
    int changed = 0;
    int r;
    BLOCK* b;
    LOOP* l;

    LgMaxLoopNestLevel = 0;
    if (!LgFlowGraphMayHaveLoops(f))
        f->loops = 0;
    else
        changed = LgFindLoops(f, ztrip);
    for (b = (BLOCK*)f->fg->g.first; b; b = NEXTBLK(b))
        b->n.flags &= BLKF_LOOPMASK;
    FixupTailsEnum = 0;
    if (f->loops) {
        LgFixupTails(f->loops, f);
        if (FixupTailsEnum) {
            changed = 1;
            FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
            if ((f->flags & FUNCF_EH20) || (f->entry->flags & 0x1000)) {
                for (l = f->loops; l; l = l->next) {
                    for (b = l->head; b != NEXTBLK(l->tail); b = NEXTBLK(b)) {
                        if (b->eh_depth) {
                            l->flags |= LOOPF_EH;
                            break;
                        }
                    }
                }
            }
        }
    }
    if (f->loops) {
        r = 0;
        for (l = f->loops; l; l = l->next) {
            r |= LgRemoveBreakBlocks(l->child, f);
            r |= LgRemoveBreakBlocks1(l, f);
        }
        if (r) {
            changed = 1;
            LgBuildNumberBlocks(f);
        }
    }
    if (ztrip) {
        r = 0;
        for (l = f->loops; l; l = l->next) {
            r |= LgZtripTest(l->child, f);
            r |= LgZtripTest1(l, f);
        }
        changed |= r;
    }
    changed |= FgFlowOpts(f);
    if (f->loops) {
        int lp = 0, sp = 0;

        for (l = f->loops; l; l = l->next) {
            LgFindExitBlocks(l->child, f, 2);
            LgFindExitBlocks1(l, f, 1);
        }
        for (l = f->loops; l; l = l->next) {
            lp |= LgMakeLandingPad(l->child, f);
            lp |= LgMakeLandingPad1(l, f);
        }
        for (l = f->loops; l; l = l->next) {
            sp |= LgMakeSinkPad(l->child, f);
            sp |= LgMakeSinkPad1(l, f);
        }
        changed |= lp | sp;
        if (ztrip)
            FgThreadDFOAndFreeDeadCode(f);
    }
    if (changed) {
        FgFreeDomInfoGraph(f->fg);
        LgBuildNumberBlocks(f);
        FgFindDominatorsGraph(f->fg);
    }
    if (ztrip && PogoFlag == 2)
        PogoLoopRecogDone(f);
    LineOffset = 0;
}
#pragma inline_depth()

// 10b86130  1 when some block has a predecessor numbered at or after itself (a back edge)
int __fastcall LgFlowGraphMayHaveLoops(FUNC* f)
{
    BLOCK* b;
    ARC* a;

    for (b = (BLOCK*)f->fg->g.first; b; b = NEXTBLK(b))
        FOR_PRED(a, b)
            if (ARC_SRC(a)->number >= b->number)
                return 1;
    return 0;
}

// 10b86180  does b1 reach b2's... search backwards from cur through predecessors numbered between b1 and b2
int __fastcall LgB1ReachesB2Search(BLOCK* b1, BLOCK* b2, BLOCK* cur)
{
    ARC* a;

    if (cur == b1)
        return 1;
    if (cur->n.flags & BLKF_VISITED)
        return 0;
    if (cur->number < b1->number)
        return 0;
    if (cur->number > b2->number)
        return 0;
    cur->n.flags |= BLKF_VISITED;
    FOR_PRED(a, cur) {
        BLOCK* p = ARC_SRC(a);
        if ((!p->loop || p != p->loop->nrf_header) && LgB1ReachesB2Search(b1, b2, p))
            return 1;
    }
    return 0;
}

// 10b86210  builds the loop tree (f->loops); returns `changed` (x, or 1 when a header was split to make a preheader)
// FbvTestBit as c2 inlined it into LgFindLoops (BIT_masks is bitvect.obj's .rdata)
static __forceinline int LgFindTestBit(int n, FBV* v)
{
    return (int)((v->bits[(unsigned)n >> 6] & BIT_masks[n & 63]) != 0);
}
int __fastcall LgFindLoops(FUNC* f, int x)
{
    LOOP* tailp = (LOOP*)getmem(3, sizeof(LOOP));    // dummy head of the top-level list
    BLOCK* b;
    BLOCK* c;
    BLOCK* pre;
    BLOCK* h;
    BLOCK* p;
    LOOP* l;
    ARC* e;
    ARC* back;
    TUPLE* hl;      // header label tuple
    TUPLE* br;
    TUPLE* t;
    TUPLE* nt;
    int cnt;

    f->loops = tailp;
    for (b = (BLOCK*)f->fg->g.first; b; b = NEXTBLK(b))
        b->loop = 0;
    for (b = (BLOCK*)f->fg->g.first; b; b = NEXTBLK(b)) {
        h = b;
        FOR_PRED(e, b) {
            p = ARC_SRC(e);
            if (h->number < p->number && (h != b || !LgFindTestBit(b->number, p->dom))) {
                for (c = (BLOCK*)f->fg->g.first; c; c = NEXTBLK(c))
                    c->n.flags &= ~BLKF_VISITED;
                if (LgB1ReachesB2Search(b, p, p))
                    h = p;
            }
        }
        if (h != b) {
            // irreducible loop: header b, tail h
            l = (LOOP*)getmem(3, sizeof(LOOP));
            l->flags |= LOOPF_IRREDUCIBLE;
            l->nrf_header = b;
            l->head = b;
            l->tail = h;
            pre = b;
            goto attach;
        }
        // reducible: look for a back edge (b dominates the source)
        back = 0;
        FOR_PRED(e, b) {
            p = ARC_SRC(e);
            if (LgFindTestBit(b->number, p->dom) && b->number <= p->number) {
                back = e;
                break;
            }
        }
        if (!back)
            continue;
        if (!x) {
            pre = PREVBLK(b);
            if (pre->loop != b->loop)
                x = 1;
            else {
                hl = NEXT(b->first);
                FOR_PRED(e, b) {
                    int hit = 0;
                    p = ARC_SRC(e);
                    br = BLK_LAST(p);
                    if (K(hl) == TK_LABEL && ((1 << K(br)) & 0x140000)) {
                        switch (K(br)) {
                        case TK_BRANCH:
                            t = SRC(br);
                            if ((K(t) == TK_CODEADDR ? t->u.sym.u.ssr : 0) == (SSR*)hl->u.ins.x24.label)
                                hit = 1;
                            break;
                        case TK_SWITCH:
                            if (hl == br->u.sw.deflt)
                                hit = 1;
                            else
                                for (t = br->u.sw.cases; t; t = NEXT(t))
                                    if (hl == t->u.cs.label) {
                                        hit = 1;
                                        break;
                                    }
                            break;
                        }
                        if (hit && br && (!LgFindTestBit(b->number, p->dom) || p->number < b->number)) {
                            x = 1;
                            break;
                        }
                    }
                }
            }
        }
        if (x) {
            // give the loop a preheader of its own: a new empty block before the header label
            SSR_LABEL* lab;
            ARC* a;
            ARC* en;

            cnt = PogoFlag == 2 && !PogoDontAnnotateFG && PogoHaveCounts;
            lab = newlabel();
            nt = TupAlloc(TK_LABEL);
            nt->u.h.opcode = OPLABEL;
            nt->u.ins.x24.label = lab;
            lab->tuple = nt;
            nt->u.ins.line = 0;
            hl = NEXT(b->first);
            LABEL_FLAGS(hl->u.ins.x24.label) |= 4;
            InsBefore(b->first, nt);
            pre = FgSplitBlock(f, PREVBLK(b), nt);
            pre->count = 0;
            for (e = (ARC*)b->n.preds; e; e = en) {
                int redirect = 0;

                en = (ARC*)e->e.next_pred;
                p = ARC_SRC(e);
                if (LgFindTestBit(b->number, p->dom) && !(p->number < b->number))
                    continue;                       // a back edge stays
                br = BLK_LAST(p);
                if (K(br) == TK_BRANCH) {
                    t = SRC(br);
                    if ((K(t) == TK_CODEADDR ? t->u.sym.u.ssr : 0) == (SSR*)hl->u.ins.x24.label)
                        redirect = 1;
                } else if (K(br) == TK_SWITCH) {
                    if (hl == br->u.sw.deflt)
                        redirect = 1;
                    else
                        for (t = br->u.sw.cases; t; t = NEXT(t))
                            if (hl == t->u.cs.label) {
                                br = t;
                                redirect = 1;
                                break;
                            }
                }
                if (redirect) {
                    FgChangeSink(e, nt->u.ins.x20.bb, f);
                    if (K(br) == TK_BRANCH)
                        TupReplaceBranchTarget(br, nt, 0);
                    else
                        TupReplaceSwitchCaseTarget(br, 0, nt);
                } else
                    FgChangeSink(e, pre, f);
                if (cnt)
                    pre->count += e->count;
            }
            a = FgAddArc(f, pre, b);
            if (cnt) {
                a->count = pre->count;
                a->count_valid = 1;
            }
        }
        l = (LOOP*)getmem(3, sizeof(LOOP));
        l->head = b;
        l->tail = ARC_SRC(back);
        FOR_PRED(e, b)
            if (l->tail->number < ARC_SRC(e)->number)
                l->tail = ARC_SRC(e);
attach:
        if (!b->loop) {
            tailp->next = l;
            tailp = l;
        } else {
            LOOP** pp = &b->loop->child;

            while (*pp)
                pp = &(*pp)->next;
            *pp = l;
            l->parent = b->loop;
            if (x)
                pre->loop = b->loop;
        }
        if (((f->flags & FUNCF_EH20) || (f->entry->flags & 0x1000)) && l->head != NEXTBLK(l->tail)) {
            for (c = l->head; c != NEXTBLK(l->tail); c = NEXTBLK(c))
                if (c->eh_depth) {
                    l->flags |= LOOPF_EH;
                    break;
                }
        }
        if (!(l->flags & LOOPF_IRREDUCIBLE)) {
            p = l->tail;
            if (p->loop != l && p != PREVBLK(l->head)) {
                p->loop = l;
                FOR_PRED(e, p)
                    LgMarkLoopBody(l, ARC_SRC(e));
            }
        } else
            LgMarkNRFLoopBody(l, b, l->tail, l->tail);
        if (l->flags & LOOPF_EH)
            l->flags |= LOOPF_IRREDUCIBLE;
        if (l->flags & LOOPF_IRREDUCIBLE) {
            LOOP* q;
            for (q = l->parent; q; q = q->parent)
                q->flags |= LOOPF_IRREDUCIBLE;
        }
    }
    f->loops = f->loops->next;
    return x;
}

// 10b869d0  mark the blocks that reach the back edge without passing the header
void __fastcall LgMarkLoopBody(LOOP* l, BLOCK* b)
{
    ARC* a;

    if (b->loop != l && b != PREVBLK(l->head)) {
        a = (ARC*)b->n.preds;
        b->loop = l;
        for (; a; a = (ARC*)a->e.next_pred)
            LgMarkLoopBody(l, ARC_SRC(a));
    }
}

// 10b86a10  the same for an irreducible loop: blocks numbered between head and tail
void __fastcall LgMarkNRFLoopBody(LOOP* l, BLOCK* head, BLOCK* tail, BLOCK* b)
{
    ARC* a;

    if (b->loop != l && b->number >= head->number && b->number <= tail->number) {
        a = (ARC*)b->n.preds;
        b->loop = l;
        for (; a; a = (ARC*)a->e.next_pred)
            LgMarkNRFLoopBody(l, head, tail, ARC_SRC(a));
    }
}

// FbvCreate with the word array allocated in the same place (the reach sets here), as the original inlines it
static __forceinline FBV* FbvCreateWordsInl(int kind, unsigned nbits)
{
    FBV* v = (FBV*)rgbvFreeList[kind];
    unsigned __int64* p;

    if (v) {
        rgbvFreeList[kind] = (SBV*)v->bits;
    } else {
        v = (FBV*)getmem(kind, 8);
    }
    v->kind = kind;
    v->nbits = nbits;
    p = (unsigned __int64*)getmem(kind, ((nbits + 63) >> 6) * 8);
    v->bits = p;
    return v;
}

// 10b86a70  BLOCK.reach: the set of blocks that reach each block (fixed point over the predecessors)
void __fastcall LgFindReachableGraph(FGRAPH* fg)
{
    BLOCK* b;
    ARC* a;
    FBV* tmp;
    int changed;
    int i, n;

    for (b = (BLOCK*)fg->g.first; b; b = NEXTBLK(b)) {
        if (b->number != -1) {
            FBV* v;

            b->reach = v = FbvCreateWordsInl(6, FgBlockCount);
            v->bits[(unsigned)b->number >> 6] |= BIT_masks[b->number & 63];
        }
    }
    tmp = FbvCreateWordsInl(6, FgBlockCount);
    do {
        changed = 0;
        for (b = (BLOCK*)fg->g.first; b; b = NEXTBLK(b)) {
            unsigned __int64* tp;
            unsigned __int64* bp;

            if (b->number == -1)
                continue;
            n = FbvWords(b->reach);
            tp = tmp->bits;
            bp = b->reach->bits;
            i = n;
            do {
                *tp++ = *bp++;
            } while (--i);
            for (a = (ARC*)b->n.preds; a; a = (ARC*)a->e.next_pred) {
                if (ARC_SRC(a)->number != -1) {
                    FBV* r = ARC_SRC(a)->reach;
                    unsigned __int64* rp = r->bits;

                    bp = tmp->bits;
                    i = FbvWords(r);
                    do {
                        *bp++ |= *rp++;
                    } while (--i);
                }
            }
            if (tmp->nbits == b->reach->nbits) {
                unsigned __int64* rp = b->reach->bits;

                i = 0;
                for (; i < n; i++)
                    if (tmp->bits[i] != rp[i])
                        break;
                if (i == n)
                    continue;
            }
            bp = b->reach->bits;
            tp = tmp->bits;
            i = n;
            do {
                *bp++ = *tp++;
            } while (--i);
            changed = 1;
        }
    } while (changed);
}

// 10b86cc0  frees the reach sets (freemem of pool 6)
void __fastcall LgFreeReachInfoGraph(FGRAPH* fg)
{
    BLOCK* b;

    for (b = (BLOCK*)fg->g.first; b; b = NEXTBLK(b))
        b->reach = 0;
    freememInl(6);
}

// 10b86d20  runs over a list of sibling loops, depth first
int __fastcall LgRemoveBreakBlocks(LOOP* l, FUNC* f)
{
    int r = 0;

    for (; l; l = l->next) {
        r |= LgRemoveBreakBlocks(l->child, f);
        r |= LgRemoveBreakBlocks1(l, f);
    }
    return r;
}

// 10b86d60  moves blocks that do not belong to loop l (breaks) out of its layout range [head..last block of l]
int __fastcall LgRemoveBreakBlocks1(LOOP* l, FUNC* f)
{
    BLOCK* head;
    BLOCK* last;
    BLOCK* cur;
    BLOCK* nxt;
    BLOCK* run;
    BLOCK* s;
    BLOCK* after;
    BLOCK* b;
    BLOCK* end;
    int changed = 0;

    if (!l || (l->flags & LOOPF_EH))
        goto done;
    head = l->head;
    last = l->tail;
    if (l->child && l->tail->loop == l) {
        // the last block lexically that belongs to l itself (not to a child)
        end = NEXTBLK((BLOCK*)f->fg->g.last);
        for (b = l->tail; b != end; b = NEXTBLK(b))
            if (b->loop == l)
                last = b;
        if (last != l->tail) {
            // move the tail behind the last block that is in the loop
            BLOCK* t = l->tail;
            BLOCK* ln;

            FgMoveBlock(PREVBLK(t), NEXTBLK(t), f);
            ln = NEXTBLK(last);
            FgMoveBlock(last, l->tail, f);
            FgMoveBlock(l->tail, ln, f);
            last = l->tail;
        }
    }
    if (head != last) {
        cur = head;
        do {
            nxt = NEXTBLK(cur);
            if (!(nxt->loop && IN_LOOP(l, nxt->loop))) {
                // nxt is a break block: find the end of the run of non-loop blocks starting at it
                run = nxt;
                while (!(NEXTBLK(run)->loop && IN_LOOP(l, NEXTBLK(run)->loop)))
                    run = NEXTBLK(run);
                FgMoveBlock(cur, NEXTBLK(run), f);
                // find where the run goes: the first block behind the loop that is not in it and numbered after the run
                after = NEXTBLK(last);
                for (s = after; s; s = NEXTBLK(s)) {
                    int n;

                    if (s->loop && IN_LOOP(l, s->loop))
                        continue;
                    n = s->number;
                    if (nxt->number < n)
                        goto insert;
                    if (n >= 0)
                        continue;
                    for (b = s; b && b->number < 0; b = NEXTBLK(b))
                        ;
                    n = b ? b->number : 0;
                    if (nxt->number < n)
                        goto insert;
                }
                s = after;
insert:
                FgMoveBlock(PREVBLK(s), nxt, f);
                FgMoveBlock(run, s, f);
                changed = 1;
            }
            cur = NEXTBLK(cur);
        } while (cur != last);
    }
done:
    return changed;
}

// 10b86f20  b ended in a jump that FgMoveBlock turned into a fall-through break: invert it and fix the loop's tail
__declspec(noinline) void __fastcall LgInvertBreak(BLOCK* b, LOOP* l, FUNC* f)
{
    BLOCK* r = FgJumpInvert(b, f);

    NEXTBLK(b)->loop = r->loop;
    if (r->loop->tail == b)
        r->loop->tail = NEXTBLK(b);
}

// 10b86f50  makes each loop's tail the lexically last block of the loop; returns the last block of the list
// FgAddArc's body as c2 inlined it into LgFixupTails (fg.obj's edge comes off f->fg->g)
static __forceinline ARC* LgFixupAddArc(FUNC* f, BLOCK* src, BLOCK* dst)
{
    GRAPH* g = &f->fg->g;
    ARC* a = (ARC*)g->edge_free;

    if (!a)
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
BLOCK* __fastcall LgFixupTails(LOOP* l, FUNC* f)
{
    BLOCK* maxBlk = l->tail;

    do {
        BLOCK* blk;

        if (!l->child)
            blk = l->tail;
        else {
            BLOCK* ch = LgFixupTails(l->child, f);
            int num = ch->number;

            if (num >= l->tail->number) {
                // a child ends behind this loop's tail: add a new tail block [label; jmp head] after it
                ARC* a;
                ARC* back;
                SSR_LABEL* lab;
                TUPLE* nt;
                TUPLE* x;
                BLOCK* nb;

                for (a = (ARC*)l->tail->n.succs; a; a = (ARC*)a->e.next_succ)
                    if (ARC_DST(a) == l->head)
                        break;
                back = a;
                if (FgBreakFallThrough(ch, NEXTBLK(ch), BLK_LAST(ch), f)) {
                    ch = NEXTBLK(ch);
                    ch->loop = l;
                }
                lab = newlabel();
                nt = TupAlloc(TK_LABEL);
                nt->u.ins.x24.label = lab;
                nt->u.h.opcode = OPLABEL;
                lab->tuple = nt;
                nt->u.ins.line = 0;
                InsBefore(NEXTBLK(ch)->first, nt);
                nb = FgSplitBlock(f, ch, nt);
                x = FgIsTransferTarget(BLK_LAST(ARC_SRC(back)), NEXT(l->head->first));
                if (x) {
                    FgChangeSink(back, nt->u.ins.x20.bb, f);
                    TupReplaceBranchTarget(x, nt, 0);
                }
                nb->loop = l;
                l->tail = nb;
                nb->number = num;
                TupMakeBranch(JMP_OPC, 0, NEXT(l->head->first), 0, 0, TupInsertBefore, nb->end);
                LgFixupAddArc(f, nb, l->head);
                FixupTailsEnum = 1;
                blk = nb;
            } else
                blk = l->tail;
        }
        if (blk->number >= maxBlk->number)
            maxBlk = blk;
        l = l->next;
    } while (l);
    return maxBlk;
}

// 10b87140  1 when a is b or an ancestor of b (regs: a ecx, b eax)
int __fastcall LgIsParentLoop(LOOP* a, LOOP* b)
{
    for (; b; b = b->parent)
        if (b == a)
            return 1;
    return 0;
}

// 10b87160
int __fastcall LgZtripTest(LOOP* l, FUNC* f)
{
    int r = 0;

    for (; l; l = l->next) {
        r |= LgZtripTest(l->child, f);
        r |= LgZtripTest1(l, f);
    }
    return r;
}

// 10b871a0  zero-trip test: turns `head: test; jcc exit; body; jmp head` into `pre: test; jcc exit; head: body; test; jcc head`
int __fastcall LgZtripTest1(LOOP* l, FUNC* f)
{
    BLOCK* head;
    BLOCK* pre;
    BLOCK* tail;
    BLOCK* jb;          // the block that ends up holding the copied test at the bottom (tail, or a split of it)
    BLOCK* pad;
    BLOCK* eblk;
    BLOCK* nb2;
    BLOCK* nb;
    TUPLE* jcc;         // the exit branch at the end of head
    TUPLE* tj;          // the jmp that ends the tail
    TUPLE* cmp;
    TUPLE* after;       // tuples between the compare and the branch
    TUPLE* E;           // exit label
    TUPLE* X;           // label the copy of `after` goes behind (the exit pad's label or E)
    TUPLE* nl;
    TUPLE* tl;
    TUPLE* hl;
    TUPLE* jcc2;
    TUPLE* t;
    TUPLE* tt;
    TUPLE* cp;
    TUPLE* nj;
    ARC* a;
    ARC* an;
    LOOP* p;
    void* probe;

    if (!l || !Globopt_flag)
        return 0;
    head = l->head;
    if (l->flags & LOOPF_IRREDUCIBLE) {
        if (PogoFlag == 2) {
            jcc = BLK_LAST(head);
            if (K(jcc) == TK_BRANCH && IS_CBRANCH(jcc) && OPC(jcc) != 0x2c6)
                PogoProbeZeroTripTest(f, jcc, 0);
        }
        return 0;
    }
    pre = PREVBLK(head);
    tail = l->tail;
    tj = BLK_LAST(tail);
    if (!IS_GOTO(tj) || !tail->n.succs)
        return 0;
    for (a = (ARC*)tail->n.succs; a; a = (ARC*)a->e.next_succ)
        if (ARC_DST(a) == head)
            break;
    if (!a)
        return 0;
    if (!LgHasZtripTest(l, head)) {
        if (PogoFlag == 2) {
            jcc = BLK_LAST(head);
            if (K(jcc) == TK_BRANCH && IS_CBRANCH(jcc) && OPC(jcc) != 0x2c6)
                PogoProbeZeroTripTest(f, jcc, 0);
        }
        return 0;
    }
    if (!LgUsefulZtripTest(f, l, head, tail))
        return 0;
    jcc = BLK_LAST(head);
    if (LgDontDupLoopTest(head))
        return 0;
    tj = BLK_LAST(tail);
    if (PogoFlag == 1) {
        PogoPreProbeZeroTripTest(head);
        PogoProbeZeroTripTest(f, jcc, 0);
        return 0;
    }
    if (PogoFlag == 2) {
        u32* pr;

        probe = jcc->u.ins.x20.pogo;
        pr = (u32*)probe;
        if (!PogoLookupZTripBranchInfo(probe)) {
            void* info = PogoLookupBranchInfoFromData((void*)pr[0], pr[2], pr[4], ((u8*)probe)[0x14]);

            if (info && *(int*)((char*)info + 0x14) == 0 && PogoBranchStatusIsLive(PogoGetBranchStatus(probe)))
                return 0;
        }
        for (t = NEXT(head->first); t != head->end; t = tt) {
            tt = NEXT(t);
            if (K(t) == TK_EHINSTR && OPC(t) == OPPROBE)
                TupRemove(t);
        }
    }
    // jcc: src[0] = exit label target, src[1] = flags register; the compare is the flags symbol's single def
    E = ((SSR_LABEL*)SRC(jcc)->u.sym.u.ssr)->tuple;
    cmp = NEXT(SRC(jcc))->u.reg.sym->def;
    after = 0;
    X = E;
    if (NEXT(cmp) != jcc) {
        // code between the compare and the branch: detach it; it is copied to the exit and kept in the loop
        after = NEXT(cmp);
        NEXT(PREV(jcc)) = 0;
        NEXT(cmp) = jcc;
        PREV(jcc) = cmp;
        eblk = E->u.ins.x20.bb;
        pad = FgSplitBlock(f, PREVBLK(eblk), eblk->first);
        pad->loop = NEXTBLK(pad)->loop;
        nl = TupMakeLabel(newlabel());
        nl->u.ins.x20.bb = pad;
        t = pad->first;
        NEXT(nl) = NEXT(t);
        NEXT(t) = nl;
        PREV(nl) = t;
        PREV(NEXT(nl)) = nl;
        X = nl;
        TupReplaceBranchTarget(jcc, nl, 0);
        a = FgFindArc(head, NEXTBLK(pad));
        FgChangeSink(a, pad, f);
        FgAddArc(f, pad, NEXTBLK(pad));
    }
    // move the head's test (everything behind its label) to the end of the preheader
    NEXT(jcc) = 0;
    TupInsertListAfter(BLK_LAST(pre), NEXT(NEXT(head->first)));
    NEXT(NEXT(head->first)) = head->end;
    PREV(head->end) = NEXT(head->first);
    for (a = (ARC*)head->n.succs; a; a = an) {
        an = (ARC*)a->e.next_succ;
        if (ARC_DST(a) != NEXTBLK(head))
            FgChangeSource(a, pre, f);
    }
    // the label at the bottom of the tail that the copy goes behind
    tl = NEXT(tail->first);
    if (K(tl) != TK_LABEL || PREV(tj) != tl) {
        tl = TupMakeLabel(newlabel());
        InsBefore(tj, tl);
        tl->u.ins.x20.bb = tail;
    }
    jb = tail;
    if (tl != NEXT(tail->first)) {
        jb = FgSplitBlock(f, tail, tl);
        jb->loop = tail->loop;
        for (a = (ARC*)tail->n.succs; a; a = an) {
            an = (ARC*)a->e.next_succ;
            FgChangeSource(a, jb, f);
        }
        FgAddArc(f, tail, jb);
    }
    // the old unconditional jump goes; a copy of the test (inverted, back to the head) takes its place
    NEXT(PREV(tj)) = NEXT(tj);
    PREV(NEXT(tj)) = PREV(tj);
    TupFree(tj);
    NEXT(jcc) = 0;
    cp = TupCopyUniqueList(NEXT(NEXT(pre->first)));
    NEXT(jcc) = pre->end;
    TupInsertListAfter(tl, cp);
    jcc2 = PREV(jb->end);
    for (t = NEXT(jb->first); t != jb->end; t = NEXT(t))
        ItfChangeToRealIndex(t);
    TupReplaceBranchTarget(jcc2, NEXT(head->first), 0);
    if (PogoFlag)
        PogoTupInvertCBranch(jcc2);
    TupInvertCBranchCondCode(jcc2);
    jcc2->u.h.iflags |= 0x80;
    // other entries to the head (continues) now go to the bottom test
    for (a = (ARC*)head->n.preds; a; a = an) {
        an = (ARC*)a->e.next_pred;
        if (ARC_SRC(a) != jb && ARC_SRC(a) != pre) {
            TUPLE* x = FgIsTransferTarget(BLK_LAST(ARC_SRC(a)), NEXT(head->first));

            if (x) {
                FgChangeSink(a, tl->u.ins.x20.bb, f);
                TupReplaceBranchTarget(x, tl, 0);
            } else
                FgChangeSink(a, jb, f);
        }
    }
    {
        BLOCK* old = l->tail;

        p = l;
        do {
            p->tail = jb;
            p = p->parent;
        } while (p && p->tail == old);
    }
    nj = TupMakeBranch(JMP_OPC, 0, E, 0, 0, TupInsertBefore, jb->end);
    nb2 = FgSplitBlock(f, jb, nj);
    nb2->loop = l->parent;
    if (l->parent && l->parent->tail == jb) {
        BLOCK* old = l->parent->tail;

        p = l->parent;
        do {
            p->tail = nb2;
            p = p->parent;
        } while (p && p->tail == old);
    }
    FgAddArc(f, jb, nb2);
    nb = ((SSR_LABEL*)SRC(jcc)->u.sym.u.ssr)->tuple->u.ins.x20.bb;  // E's block (PREV(E) is its TK_BLOCK)
    FgAddArc(f, nb2, nb);
    if (after) {
        cp = TupCopyUniqueList(after);
        TupInsertListAfter(X, cp);
        TupInsertListAfter(NEXT(head->first), after);
    }
    if (PogoFlag)
        PogoProbeZeroTripTest(f, jcc, jcc2);
    l->flags |= LOOPF_ZTRIP;
    return 1;
}

// 10b878a0  head ends in the loop-exit conditional branch, the target is outside the loop and no deeper than its parent
int __fastcall LgHasZtripTest(LOOP* l, BLOCK* head)
{
    TUPLE* jcc = BLK_LAST(head);
    BLOCK* T;
    LOOP* lp;
    LOOP* p;
    ARC* a;
    int pogo;
    int st;

    if (K(jcc) != TK_BRANCH || !IS_CBRANCH(jcc) || (jcc->u.h.iflags & 8))
        return 0;
    pogo = PogoFlag;
    if (pogo != 2 || OPC(jcc) == 0x2c6 || ((st = PogoGetBranchStatus(jcc->u.ins.x20.pogo)) != 2 && st != 3)) {
        T = ((SSR_LABEL*)SRC(jcc)->u.sym.u.ssr)->tuple->u.ins.x20.bb;
        for (a = (ARC*)head->n.succs; a && ARC_DST(a) != T; a = (ARC*)a->e.next_succ)
            ;
        lp = T->loop;
        for (p = lp; p; p = p->parent)
            if (p == l)
                return 0;
        if (l->parent == 0 || lp == l->parent)
            return 1;
        if (pogo == 2 && PogoZTripBranchIsDead(jcc))
            return 1;
    }
    return 0;
}

// 10b879b0  is the test worth moving: the tail has real code, or the loop is just head+tail, or the blocks between are jumps
int __fastcall LgUsefulZtripTest(FUNC* f, LOOP* l, BLOCK* head, BLOCK* tail)
{
    BLOCK* cur;
    TUPLE* t;
    TUPLE* pl;
    ARC* a;
    ARC* a2;

    for (t = PREV(BLK_LAST(tail)); t; t = PREV(t)) {
        if (t->u.h.iflags & 1)
            goto yes;
        if (K(t) == TK_BLOCK)
            break;
    }
    cur = NEXTBLK(head);
    if (cur == tail) {
        tail->loop = l->parent;
        l->tail = head;
        FgJumpInvert(head, f);
        return 0;
    }
    while (IS_GOTO(BLK_LAST(cur)) && !TupFindPrevInstrBB(BLK_LAST(cur))) {
        cur = NEXTBLK(cur);
        if (cur == tail)
            return 0;
    }
    pl = PREV(tail->first);
    if (IS_CBRANCH(pl) && K(pl) == TK_BRANCH) {
        a = (ARC*)PREVBLK(tail)->n.succs;
        a2 = (ARC*)a->e.next_succ;
        if (NEXTBLK(PREVBLK(tail)) != ARC_DST(a2))
            a = a2;
        if (ARC_DST(a)->loop == tail->loop->parent)
            return 0;
    }
yes:
    return 1;
}

// 10b87ae0  runs over a list of sibling loops, depth first (depth = nesting level of the list)
void __fastcall LgFindExitBlocks(LOOP* l, FUNC* f, int depth)
{
    while (l) {
        LgFindExitBlocks(l->child, f, depth + 1);
        LgFindExitBlocks1(l, f, depth);
        l = l->next;
    }
}

// 10b87b10  BLOCK.f17e = nesting level for the blocks of l; LOOP.exits = blocks with an arc leaving l
void __fastcall LgFindExitBlocks1(LOOP* l, FUNC* f, int depth)
{
    BLOCK* b;
    ARC* a;
    LOOPEXIT* x;

    for (b = l->head; b != NEXTBLK(l->tail); b = NEXTBLK(b)) {
        if (b->loop == l) {
            b->f17e = (short)depth;
            if (LgMaxLoopNestLevel < depth)
                LgMaxLoopNestLevel = depth;
        }
        FOR_SUCC(a, b) {
            if (!LgIsParentLoop(l, ARC_DST(a)->loop)) {
                x = (LOOPEXIT*)getmem(3, sizeof(LOOPEXIT));
                x->block = b;
                x->next = l->exits;
                l->exits = x;
                break;
            }
        }
    }
}

// 10b87b90
int __fastcall LgMakeLandingPad(LOOP* l, FUNC* f)
{
    int r = 0;

    for (; l; l = l->next) {
        r |= LgMakeLandingPad(l->child, f);
        r |= LgMakeLandingPad1(l, f);
    }
    return r;
}

// 10b87bd0  makes sure the loop has a landing pad block before its header (l->pad), splitting one off when needed
int __fastcall LgMakeLandingPad1(LOOP* l, FUNC* f)
{
    BLOCK* head;
    BLOCK* pre;
    BLOCK* pad;
    BLOCK* dst;
    ARC* a;
    ARC* a1;

    if (!l || (l->flags & LOOPF_IRREDUCIBLE))
        return 0;
    head = l->head;
    pre = PREVBLK(head);
    if (NEXT(pre->first) == pre->end && PREVBLK(pre)->loop == l->parent) {
        l->prePad = PREVBLK(pre);
        l->pad = pre;
        pre->n.flags |= BLKF_LANDING;
        return 0;
    }
    dst = 0;
    for (a = (ARC*)pre->n.succs; a; a = (ARC*)a->e.next_succ)
        if (ARC_DST(a) == head)
            break;
    if (a) {
        dst = head;
        pad = FgSplitBlock(f, pre, head->first);
    } else
        pad = FgSplitBlock(f, pre, TupFindPrevInstrBB(head->first));
    pad->loop = l->parent;
    if (!dst)
        for (a = (ARC*)pre->n.succs; a; a = (ARC*)a->e.next_succ)
            if (ARC_DST(a)->loop == l)
                dst = ARC_DST(a);
    for (a = (ARC*)pre->n.succs; a; a = (ARC*)a->e.next_succ) {
        if (ARC_DST(a) == dst) {
            GrDeleteEdge(&f->fg->g, &a->e);
            break;
        }
    }
    a1 = FgAddArc(f, pre, pad);
    ArcCopyCount(a1, pad);
    a1 = FgAddArc(f, pad, dst);
    ArcCopyCount(a1, pad);
    l->pad = pad;
    pad->n.flags |= BLKF_LANDING;
    l->prePad = pre;
    return 1;
}

// 10b87d30  the same test without changing anything (it does set pad/prePad when the pad already exists)
// @ 0x10b87d30
int __fastcall LgCanMakeLandingPad(LOOP* l, FUNC* f)
{
    BLOCK* head;
    BLOCK* pre;
    ARC* a;

    if (l->flags & LOOPF_IRREDUCIBLE)
        return 0;
    head = l->head;
    pre = PREVBLK(head);
    if (NEXT(pre->first) == pre->end && PREVBLK(pre)->loop == l->parent) {
        l->prePad = PREVBLK(pre);
        l->pad = pre;
        pre->n.flags |= BLKF_LANDING;
        return 1;
    }
    for (a = (ARC*)pre->n.succs; a; a = (ARC*)a->e.next_succ)
        if (ARC_DST(a) == head)
            goto yes;
    head = 0;
    for (a = (ARC*)pre->n.succs; a; a = (ARC*)a->e.next_succ)
        if (ARC_DST(a)->loop == l)
            head = ARC_DST(a);
yes:
    if (head)
        return 1;
    return 0;
}

// 10b87db0
extern int __fastcall LgMakeSinkPad1(LOOP* l, FUNC* f);

int __fastcall LgMakeSinkPad(LOOP* l, FUNC* f)
{
    int r = 0;

    for (; l; l = l->next) {
        r |= LgMakeSinkPad(l->child, f);
        r |= LgMakeSinkPad1(l, f);
    }
    return r;
}

// 10b87df0  a loop whose only exit is its last block gets a sink pad block behind it (l->bottom)
// @ 0x10b87df0
int __fastcall LgMakeSinkPad1(LOOP* l, FUNC* f)
{
    BLOCK* tail;
    BLOCK* nxt;
    BLOCK* sp;
    ARC* a;
    LOOPEXIT* ex = l ? l->exits : 0;

    if (l && !(l->flags & LOOPF_IRREDUCIBLE) && ex && !ex->next) {
        tail = l->tail;
        if (ex->block == tail) {
            TUPLE* last = BLK_LAST(ex->block);

            if ((last->u.h.iflags & 1) && !TupHasFallThrough(last))
                return 0;
            nxt = NEXTBLK(tail);
            sp = FgSplitBlock(f, tail, nxt->first);
            sp->f17e = nxt->f17e;
            sp->loop = l->parent;
            GrDeleteEdge(&f->fg->g, &FgFindArc(tail, nxt)->e);
            a = FgAddArc(f, tail, sp);
            ArcCopyCount(a, sp);
            a = FgAddArc(f, sp, nxt);
            ArcCopyCount(a, sp);
            sp->n.flags |= BLKF_SINK;
            l->bottom = sp;
            return 1;
        }
    }
    return 0;
}

// 10b87f10  1 when the head block's test must not be duplicated (probe data, inline asm, an intrinsic, ...)
int __fastcall LgDontDupLoopTest(BLOCK* b)
{
    TUPLE* t;

    if (PogoFlag) {
        TUPLE* last = BLK_LAST(b);

        if (*(int*)((char*)last->u.ins.x20.pogo + 0x10) != 0)
            return 1;
    }
    for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
        if ((K(t) == TK_INTRINSIC && t->u.intrin.intrin == 0xde) ||
            (K(t) == TK_TUPLIST && OPC(t) == 0x2ce) ||
            (PogoFlag && !PogoAllowZeroTripTest(t)))
            return 1;
    }
    return 0;
}
