// c2.dll fg.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\fg.obj, source P2\fg.c): the flow graph. Builds the
// block list and arcs from the tuple stream (label coalescing, basic blocks, arcs, switch arcs), numbers blocks
// (lexical and DFO), computes dominators / post-dominators, reorders blocks into DFO, and provides the edit
// primitives the other flow passes use (split/merge/move/delete block, airlock blocks, arc change, break
// fall-through, scope-goto fixup, tuple matching helpers for tail merging).
// First draft (see fg.md): functions in original address order, each with its VA. Signatures follow c2sigs fg
// (source parameter order; c2 gave most of them custom register conventions).
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"fg.c"

/* ---- il.h: tuple access shorthands (same as fgopt.c) ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define IS_INSTR(t) (((t)->u.h.iflags & 1) != 0)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define LINE(t)     ((t)->u.ins.line)
#define TBB(t)      ((BLOCK*)(t)->u.ins.x20.bb)             // TK_BLOCK / TK_LABEL: containing block
#define LBLSSR(t)   ((SSR_LABEL*)(t)->u.sym.u.ssr)          // TK_CODEADDR leaf -> label SSR
#define BR_TARGET(br)  (LBLSSR(SRC(br))->tuple)             // the TK_LABEL a branch jumps to
#define LABEL_REFS(l)  ((l)->u.label.refs)                  // TK_BRLIST chain of referencing branches / cases
#define LABEL_SSR(l)   ((SSR_LABEL*)(l)->u.ins.x24.label)
#define LABEL_FLAGS(s) (*(unsigned*)((char*)(s) + 0x43))          // SSR_LABEL +0x43: bit0 user label, bit2 merge target, bit4
#define RAW32(p, o) (*(u32*)((char*)(p) + (o)))
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)
#define LASTBLK(f)  ((BLOCK*)(f)->fg->g.last)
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
#define IS_BR_SW(t)  (((1 << K(t)) & ((1 << TK_BRANCH) | (1 << TK_SWITCH))) != 0)
#define JMP_OPC      (Wvm_flag ? 0x2c0 : 0x10)                        // OPGOTO under WVM, x86 jmp otherwise
#define PROBE_KIND(t) (*(int*)((char*)(t)->u.ins.x20.probe + 4))   // OPPROBE record +4: probe kind
#define R_FLAGS_ 117                                                  // RegSym[117]: the flags register
#define OPSCOPEGOTO_ 0x2c4
#define OPSCOPEEXITGOTO_ 0x2c5
#define OPSCOPEEXIT_ 0x2ca
#define OPSCOPEINDEX_ 0x2da

/* ---- il.h: block fields this module uses that BLOCK does not name yet ---- */
// BLOCK.f17e (0x17e) / eh_depth (0x180) exist; has_count (0x17c) and count (0x190) exist too.
// BLOCK.loop (0x16c) is a LOOP*; LOOP fields prePad (0x0c), head (0x14), tail (0x18) exist.

/* ---- c2.h "fg.obj" globals (VA in the comment) ---- */

int FgArcCount;                             // 0x10d1283c

/* ---- c2.h "graph.obj" ---- */

/* ---- c2.h "lg.obj" / "loop.obj" / "switchmd.obj" / "pogo*.obj" ---- */

/* ---- helpers (the original open-coded these) ---- */
// stream links: put n before / after t
static __forceinline void InsBefore(TUPLE* t, TUPLE* n) { PREV(n) = PREV(t); PREV(t) = n; NEXT(n) = t; NEXT(PREV(n)) = n; }
static __forceinline void InsAfter(TUPLE* t, TUPLE* n) { NEXT(n) = NEXT(t); NEXT(t) = n; PREV(n) = t; PREV(NEXT(n)) = n; }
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
// fixed bit vector words
#define FBV_WORDS(v) ((((unsigned)(v)->nbits) + 63) >> 6)
static __forceinline void FbvFreeInl(FBV* v) { *(SBV**)v = rgbvFreeList[v->kind]; rgbvFreeList[v->kind] = (SBV*)v; }
static __forceinline void FbvSetBitInl(FBV* v, unsigned n) { v->bits[n >> 6] |= BIT_masks[n & 63]; }
static __forceinline void FbvClrBitInl(FBV* v, unsigned n) { v->bits[n >> 6] &= BIT_clear_masks[n & 63]; }
static __forceinline void FbvCopyInl(FBV* dst, FBV* src)
{
    unsigned i;
    for (i = 0; i < FBV_WORDS(src); i++) dst->bits[i] = src->bits[i];
}
static __forceinline void FbvAndInl(FBV* dst, FBV* src)
{
    unsigned i;
    for (i = 0; i < FBV_WORDS(src); i++) dst->bits[i] &= src->bits[i];
}
static __forceinline void FbvOrInl(FBV* dst, FBV* src)
{
    unsigned i;
    for (i = 0; i < FBV_WORDS(src); i++) dst->bits[i] |= src->bits[i];
}
static __forceinline void FbvAnd3Inl(FBV* dst, FBV* a, FBV* b)
{
    unsigned i;
    for (i = 0; i < FBV_WORDS(dst); i++) dst->bits[i] = a->bits[i] & b->bits[i];
}
static __forceinline int FbvEqualInl(FBV* a, FBV* b)
{
    unsigned i;
    if (a->nbits != b->nbits) return 0;
    for (i = 0; i < FBV_WORDS(a); i++)
        if (a->bits[i] != b->bits[i]) return 0;
    return 1;
}
// FbvCreate of the current block count, one per block of kind 2 (dominator sets)
static __forceinline FBV* NewBlockSet(void) { return FbvCreate(2, FgBlockCount); }

/* ---- count the blocks too big for a DFO/lexical number: fatal naming the function ---- */
static void FgTooManyBlocks(FGRAPH* fg, SSR* entry)
{
    (void)fg;
    MultiByteToWideChar(0xfde9, 0, entry->name, -1, Tmp_wbufname, 0x1020);
    fatal(0x35, Tmp_wbufname);
}

// 10b26a20  heap = 3 in both callers (FgBuildFlowGraph's pool)
void __fastcall FgBuildNullFlowGraph(FUNC* f, TUPLE* first, TUPLE* end, int heap)
{
    FGRAPH* fg;
    BLOCK* b;

    FgBlockCount = 0;
    FgArcCount = 0;
    fg = (FGRAPH*)getmem(heap, 0x34);
    fg->g.heap = heap;
    fg->g.first = 0;
    fg->g.last = 0;
    fg->g.post_first = 0;
    fg->g.dfo_first = 0;
    fg->g.node_size = 0x1a0;
    fg->g.edge_size = 0x38;
    fg->g.node_free = 0;
    fg->g.edge_free = 0;
    f->fg = fg;
    b = (BLOCK*)GrAddNode(&fg->g);
    b->first = first;
    b->end = end;
    b->number = -1;
    b->f17e = 0;
    b->eh_depth = -1;
    first->u.ins.x20.bb = b;
    if (b->n.prev)
        ((BLOCK*)b->n.prev)->end = first;
}

// 10b26ab0  OPPROLOGEND pragma after the entry tuple, OPEPILOGSTART pragma before the exit tuple
void __fastcall FgInsertPragmas(FUNC* f)
{
    TUPLE* t;
    TUPLE* p;

    for (t = NEXT(FIRSTBLK(f)->first); t && K(t) != TK_ENTRY; t = NEXT(t))
        ;
    p = TupAlloc(TK_PRAGMA);
    OPC(p) = 0x2f7;
    LINE(p) = 0;
    InsAfter(t, p);
    for (t = PREV(LASTBLK(f)->end); t && K(t) != TK_EXIT; t = PREV(t))
        ;
    p = TupAlloc(TK_PRAGMA);
    OPC(p) = 0x2f9;
    LINE(p) = 0;
    InsBefore(t, p);
}

// 10b26b40
void __fastcall FgBuildFlowGraph(FUNC* f)
{
    FgFreeExistingGraph(f);
    FgIgnorePragmas = 0;
    FgCoalesceLabels(f);
    FgDeleteUnusedLabels(f);
    FgBuildBasicBlocks(f);
    FgAddAllArcs(f);
    FgSortFlow(f);
    if (PogoFlag == 2 && (PogoCountCheckFailed = 0, PogoHaveCounts != 0) && PogoDontAnnotateFG == 0) {
        if (PogoFirstAnnotation != 0)
            FIntrinsicBranchRedirection = 0;
        PogoFgAnnotationPropagation(f);
    }
}

// 10b26bc0  rebuild blocks and arcs only (no label coalescing, pragmas ignored)
void __fastcall FgBuildFlowGraphMinimal(FUNC* f)
{
    if ((f->flags & 0x10000) == 0) {
        FgFreeExistingGraph(f);
    } else {
        TUPLE* end = LASTBLK(f)->end;
        TUPLE* t = NEXT(FIRSTBLK(f)->first);
        TUPLE* blk;
        for (;;) {
            blk = t;
            if (blk == end)
                goto built;
            t = NEXT(blk);
            if (K(blk) == TK_BLOCK)
                break;
        }
        Unlink(blk);
        TupFree(blk);
    }
built:
    FgIgnorePragmas = 1;
    FgBuildBasicBlocks(f);
    FgAddAllArcs(f);
    if (PogoFlag == 2 && (PogoCountCheckFailed = 0, PogoHaveCounts != 0) && PogoDontAnnotateFG == 0) {
        if (PogoFirstAnnotation != 0)
            FIntrinsicBranchRedirection = 0;
        PogoFgAnnotationPropagation(f);
    }
}

// 10b26c80  clear every block's visited bit
__declspec(noinline) void __fastcall FgInitUnvisited(FUNC* f)
{
    GRNODE* n;
    for (n = f->fg->g.first; n; n = n->next)
        n->flags &= ~1u;
}

// 10b26ca0  DFO block order, then dominators and the loop graph (global optimizer entry)
void __fastcall FgDFOReorderLoopRecog(FUNC* f, int x)
{
    FgThreadDFOAndFreeDeadCode(f);
    FgChangeNextToDFOEx(f, x);
    if (PogoMasterFlag == 2)
        PogoFgRemoveDummyFlow(f);
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    FgFindDominatorsGraph(f->fg);
    LgBuildLoopGraph(f, 1);
}

// 10b26ce0  natural loops (warnings only)
void __fastcall FgNaturalLoopRecog(FUNC* f)
{
    FgBuildFlowGraphMinimal(f);
    GrInitDFOWalk(&f->fg->g);
    FgNumberBlocksDFO(f);
    FgFindDominatorsGraph(f->fg);
    if ((f->flags & FUNCF_EH20) == 0 && (f->entry->flags & 0x1000) == 0) {
        if (LpCanonicalizeLoops(f) == 1) {
            FgFreeDomInfoGraph(f->fg);
            GrInitDFOWalk(&f->fg->g);
            FgNumberBlocksDFO(f);
            FgFindDominatorsGraph(f->fg);
        }
        LpBuildLoopGraph(f);
    }
}

// 10b26d50  free the TK_BLOCK markers and rebuild a one-block graph
void __fastcall FgFreeExistingGraph(FUNC* f)
{
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* t = NEXT(FIRSTBLK(f)->first);
    TUPLE* first;
    TUPLE* last;

    while (t != end) {
        TUPLE* cur = t;
        t = NEXT(cur);
        if (K(cur) == TK_BLOCK) {
            Unlink(cur);
            TupFree(cur);
        }
    }
    first = FIRSTBLK(f)->first;
    last = LASTBLK(f)->end;
    if (FromInlining == 0) {
        freememInl(3);
        freememInl(2);
    }
    FgBuildNullFlowGraph(f, first, last, 3);
}

// 10b26e50  merge runs of adjacent labels into the one worth keeping (user labels first); a label that must stay
// ("pinned": FgCantCoalesceLabel, or annotation / unnamed subclass) ends the group before it
void __fastcall FgCoalesceLabels(FUNC* f)
{
    int inRun = 0;
    int allPinned = 0;        // the run holds a pinned label
    TUPLE* t = NEXT(FIRSTBLK(f)->first);
    TUPLE* runStart = 0;
    TUPLE* keep = 0;          // the label the run is merged into
    TUPLE* lastc = 0;         // last label of the run so far

    for (;;) {
        TUPLE* cur = t;
        TUPLE* prevLast = lastc;
        if (cur == 0)
            return;
        t = NEXT(cur);
        if (K(cur) == TK_PRAGMA) {
            if (!(OPC(cur) == 0x2f9 || OPC(cur) == 0x301 || (PogoFlag == 1 && OPC(cur) == 0x2f7)))
                continue;
            goto endrun;
        }
        if (K(cur) != TK_LABEL) {
endrun:
            if (inRun) {
                if (prevLast)
                    FgCoalesceLabelGroup(runStart, keep, prevLast);
                inRun = 0;
            }
            continue;
        }
        if (inRun) {
            int cant = FgCantCoalesceLabel(cur);
            if ((LABEL_FLAGS(LABEL_SSR(cur)) & 1) && !(LABEL_FLAGS(LABEL_SSR(keep)) & 1))
                keep = cur;
            lastc = cur;
            if (cant || LABEL_SSR(cur)->subcls == 'Z' || LABEL_SSR(cur)->subcls == 0) {
                if (!allPinned || !cant) {
                    allPinned = 1;
                    keep = cur;
                } else {
                    if (prevLast)
                        FgCoalesceLabelGroup(runStart, keep, prevLast);
                    lastc = 0;
                    runStart = cur;
                    keep = cur;
                }
            }
        } else {
            int cant = FgCantCoalesceLabel(cur);
            inRun = 1;
            lastc = 0;
            runStart = cur;
            keep = cur;
            allPinned = cant || LABEL_SSR(cur)->subcls == 'Z' || LABEL_SSR(cur)->subcls == 0;
        }
    }
}

// 10b26f90  1 when the label must stay (user label under SDSU, pogo-counted label, loop label kept)
int __fastcall FgCantCoalesceLabel(TUPLE* l)
{
    if ((LABEL_FLAGS(LABEL_SSR(l)) & 1) != 0 && SdsuIsValid != 0)
        return 1;
    if (PogoFlag != 0 && l->u.label.f30 != 0)
        return 1;
    switch ((signed char)LABEL_SSR(l)->subcls) {
    case 0: case 5: case 6: case 7: case 0xc: case 0x5a:
        return KeepLoopLabels;
    default:
        return 0;
    }
}

// 10b27040  fold label a into b
void __fastcall FgCoalesceLabel(TUPLE* a, TUPLE* b)
{
    if (LABEL_FLAGS(LABEL_SSR(a)) & 4) {
        LABEL_FLAGS(LABEL_SSR(b)) |= 4;
        if (LABEL_FLAGS(LABEL_SSR(a)) & 0x10)
            LABEL_FLAGS(LABEL_SSR(b)) |= 0x10;
    }
    FgTransferLabelRefsNoRemove(a, b);
    if (FgCantCoalesceLabel(a) == 0) {
        if (LABEL_FLAGS(LABEL_SSR(a)) & 1) {
            FgCoalesceNBRefs(a, b);
            return;
        }
        TupRemoveLabel(a);
    }
}

// 10b270a0  fold the labels from a (inclusive) up to c (exclusive) into b: first move b to just before a
void __fastcall FgCoalesceLabelGroup(TUPLE* a, TUPLE* b, TUPLE* c)
{
    TUPLE* t;

    if (a == b) {
        a = NEXT(a);
    } else {
        if (c == b)
            c = PREV(c);
        Unlink(b);
        InsBefore(a, b);
    }
    c = NEXT(c);
    while (a != c) {
        t = a;
        a = NEXT(t);
        if (K(t) == TK_LABEL) {
            if ((LABEL_FLAGS(LABEL_SSR(t)) & 4) && (LABEL_FLAGS(LABEL_SSR(b)) |= 4, (LABEL_FLAGS(LABEL_SSR(t)) & 0x10)))
                LABEL_FLAGS(LABEL_SSR(b)) |= 0x10;
            FgTransferLabelRefsNoRemove(t, b);
            if (FgCantCoalesceLabel(t) == 0) {
                if ((LABEL_FLAGS(LABEL_SSR(t)) & 1) == 0)
                    TupRemoveLabel(t);
                else
                    FgCoalesceNBRefs(t, b);
            }
        }
    }
}

// 10b27170  remove labels nothing refers to (and the jump-to-next-instruction a lone reference came from)
void __fastcall FgDeleteUnusedLabels(FUNC* f)
{
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* t = NEXT(FIRSTBLK(f)->first);

    while (t != end) {
        TUPLE* cur = t;
        t = NEXT(cur);
        if (K(cur) == TK_LABEL) {
            TUPLE* ref = LABEL_REFS(cur);
            if (ref && ref->u.brl.tup && ref->u.h.next == 0 && ref->u.brl.tup == PREV(cur) && OPC(ref->u.brl.tup) == 0x2c0) {
                TupUnlink(ref);
                TupFree(ref);
            }
            if (FgCanRemoveLabel(cur))
                TupRemoveLabel(cur);
        }
    }
}

// 10b271e0  a label can go when nothing refers to it and it is not a user label (pogo: not between a call probe pair)
unsigned char __fastcall FgCanRemoveLabel(TUPLE* l)
{
    if (PogoFlag == 2 && FPogoScaleBreaksBlock != 0) {
        TUPLE* p;
        for (p = PREV(l); p; p = PREV(p)) {
            if (p->u.h.iflags & 1) {
                if (K(p) == TK_EHINSTR && OPC(p) == OPPROBE && PROBE_KIND(p) == 0xf)
                    return 0;
                break;
            }
        }
        for (p = NEXT(l); p; p = NEXT(p)) {
            if (p->u.h.iflags & 1) {
                if (K(p) == TK_EHINSTR && OPC(p) == OPPROBE && PROBE_KIND(p) == 0x10)
                    return 0;
                break;
            }
        }
    }
    if (LABEL_REFS(l) == 0 && (LABEL_FLAGS(LABEL_SSR(l)) & 1) == 0)
        return 1;
    return 0;
}

// 10b27270
unsigned char __fastcall FgRemoveLabelIfUnused(TUPLE* l)
{
    TUPLE* ref = LABEL_REFS(l);
    if (ref && ref->u.brl.tup && ref->u.h.next == 0 && ref->u.brl.tup == PREV(l) && OPC(ref->u.brl.tup) == 0x2c0) {
        TUPLE* tup = ref->u.brl.tup;
        TupUnlink(tup);
        TupFree(tup);
    }
    if (FgCanRemoveLabel(l)) {
        TupRemoveLabel(l);
        return 1;
    }
    return 0;
}

// 10b272c0  cut the tuple stream into blocks: a TK_BLOCK marker before each leader, label->block links
void __fastcall FgBuildBasicBlocks(FUNC* f)
{
    BLOCK* b = FIRSTBLK(f);
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* t = NEXT(b->first);
    int startNew = 0;                 // the previous tuple ended a block
    short depth = 0;                  // SDSU scope depth

    for (;;) {
        TUPLE* next;
        int leader;
        if (t == end)
            return;
        next = NEXT(t);
        if (K(t) == TK_PRAGMA && FgHandlePragmas(t)) {
            t = next;
            continue;
        }
        if (K(t) == TK_LABEL || K(t) == TK_EXIT || OPC(t) == 0x301) {
            leader = 1;
        } else {
            leader = 0;
            if (PogoFlag == 2) {
                if (FPogoScaleBreaksBlock != 0 && K(t) == TK_EHINSTR && OPC(t) == OPPROBE)
                    leader = PROBE_KIND(t) == 0x10;
            } else if (PogoFlag == 1 && K(t) == TK_EHINSTR && OPC(t) == OPPROBE && K(PREV(t)) != TK_BLOCK) {
                leader = PROBE_KIND(t) == 5;
            }
        }
        switch (OPC(t)) {
        case 0x2cf: case 0x2d0: case 0x2d1: case 0x2d2: case 0x2d3: case 0x2d4: case 0x2d5: case 0x2d7: case 0x2df: {
            TUPLE* p = PREV(t);
            while (OPC(p) == 0x2c6)
                p = PREV(p);
            if (K(p) == TK_LABEL)
                goto dflt;
            b = FgSplitBlock(f, b, t);
            b->eh_depth = depth;
            break;
        }
        default:
dflt:
            if (startNew | leader) {
                b = FgSplitBlock(f, b, t);
                b->eh_depth = depth;
            }
        }
        startNew = 0;
        switch (K(t)) {
        case TK_RETURN:
            if (SdsuIsValid == 0) {
                startNew = 1;
                for (; K(next) == TK_PRAGMA || OPC(next) == 0xa9; next = NEXT(next))
                    ;
            }
            break;
        case TK_BRANCH: case TK_SWITCH: case TK_ENTRY:
            if ((FFgEHFlowIsSpecial == 0 || OPC(t) != 0x2c6) && (startNew = 1, OPC(t) == 0x2c1))
                b->n.flags |= 0x1000000;
            break;
        case TK_EHINSTR:
            if (PogoFlag == 2 && FPogoScaleBreaksBlock != 0 && OPC(t) == OPPROBE && PROBE_KIND(t) == 0xf) {
                startNew = 1;
            } else {
                startNew = OPC(t) == 0x2e0;
                if (SdsuIsValid != 0) {
                    switch (OPC(t)) {
                    case 0x2cf: case 0x2df:
                        depth++;
                        b->eh_depth = depth;
                        break;
                    case 0x2d1: case 0x2d3: case 0x2e8:
                        depth--;
                        break;
                    case 0x2e0:
                        if (NEXT((TUPLE*)t->u.eh.aux) == (TUPLE*)RAW32(((TUPLE**)t->u.eh.aux)[3], 0x20))
                            depth--;
                        break;
                    }
                }
            }
            break;
        case TK_PRAGMA:
            if (OPC(t) == 0x2ff)
                startNew = 1;
            break;
        case TK_LABEL:
            t->u.ins.x20.bb = b;
        }
        t = next;
    }
}

// 10b27580  pragmas the block builder drops or moves: returns 1 when t was consumed
int __fastcall FgHandlePragmas(TUPLE* t)
{
    if (FgIgnorePragmas == 0) {
        switch (OPC(t)) {
        case 0x2fa: case 0x2fb:         // OPBLKSTART / OPBLKEND
            if (t->u.ins.x20.operand == 0) {
                TupRemove(t);
                return 1;
            }
            if (IS_BR_SW(PREV(t)))
                TupMoveBefore(t, PREV(t));
            return 1;
        case 0x2f7: case 0x2f8: case 0x2f9: case 0x2fc: case 0x2fe: case 0x2ff: case 0x300: case 0x301:
        case 0x303: case 0x304: case 0x305: case 0x306: case 0x307: case 0x308: case 0x309: case 0x30a:
        case 0x30b: case 0x30c: case 0x30d: case 0x30e: case 0x30f: case 0x310: case 0x311:
            break;
        default: __assume(0);
        }
    }
    return 0;
}

// 10b27610  number the blocks in layout order; warn (0x2d9) and fail past 0x7ffffffe
int __fastcall FgNoFatalNumberBlocks(FUNC* f)
{
    BLOCK* b = FIRSTBLK(f);
    int n = 0;

    if (b) {
        do {
            b->number = n;
            b = NEXTBLK(b);
            n++;
        } while (b);
        if (n > 0x7ffffffe) {
            warning(4, 0x2d9);
            return 0;
        }
    }
    FgBlockCount = n;
    return 1;
}

// 10b27660
__declspec(noinline) int __fastcall FgNumberBlocksHelper(FGRAPH* fg, SSR* entry, int fatalIfBig)
{
    BLOCK* b = (BLOCK*)fg->g.first;
    int n = 0;

    if (b) {
        do {
            b->number = n;
            b = NEXTBLK(b);
            n++;
        } while (b);
        if (n >= 0x7fffffff) {
            if (fatalIfBig)
                FgTooManyBlocks(fg, entry);
            warning(4, 0x2d9);
            return 0;
        }
    }
    FgBlockCount = n;
    return 1;
}

// 10b276f0  DFO numbers; blocks not reached get -1
void __fastcall FgNumberBlocksDFO(FUNC* f)
{
    FGRAPH* fg = f->fg;
    BLOCK* b;
    int n = 0;

    for (b = (BLOCK*)fg->g.first; b; b = NEXTBLK(b))
        if ((b->n.flags & 1) == 0)
            b->number = -1;
    b = (BLOCK*)fg->g.dfo_first;
    if (b) {
        do {
            b->number = n;
            b = (BLOCK*)b->n.u14.dfo_next;
            n++;
        } while (b);
        if (n > 0x7ffffffe)
            FgTooManyBlocks(fg, (SSR*)f->entry);
    }
    FgBlockCount = n;
}

// 10b27770  dominator sets: entry dominates only itself, everything else starts as the full set
void __fastcall FgFindDominatorsGraph(FGRAPH* fg)
{
    BLOCK* b = (BLOCK*)fg->g.first;

    b->dom = NewBlockSet();
    b->dom->bits[0] |= 1;
    for (b = NEXTBLK(b); b; b = NEXTBLK(b)) {
        b->dom = NewBlockSet();
        FbvSetAll(b->dom, 0);
    }
    FgComputeDominatorsGraph(fg);
}

// 10b27820  recompute after the block count is unchanged (cheap), else free and rebuild
void __fastcall FgCorrectDominatorsGraph(FGRAPH* fg)
{
    BLOCK* b;
    if (((BLOCK*)fg->g.first)->dom->nbits == (unsigned)FgBlockCount) {
        for (b = NEXTBLK((BLOCK*)fg->g.first); b; b = NEXTBLK(b))
            FbvSetAll(b->dom, 0);
        FgComputeDominatorsGraph(fg);
        return;
    }
    FgFreeDomInfoGraph(fg);
    FgFindDominatorsGraph(fg);
}

// 10b27870  iterate dom(b) = {b} + intersection of dom(pred) to a fixed point
void __fastcall FgComputeDominatorsGraph(FGRAPH* fg)
{
    BLOCK* entry = (BLOCK*)fg->g.first;
    FBV* tmp = NewBlockSet();
    int changed;

    do {
        BLOCK* b = NEXTBLK(entry);
        changed = 0;
        if (b == 0)
            break;
        do {
            if (b->number != -1 && b->n.preds) {
                ARC* p = (ARC*)b->n.preds;
                ARC* p2 = (ARC*)p->e.next_pred;
                if (p2 == 0 || p2->e.next_pred != 0) {
                    FBV* first = ((BLOCK*)p->e.src)->dom;
                    ARC* e;
                    FbvCopyInl(tmp, first);
                    for (e = (ARC*)p->e.next_pred; e; e = (ARC*)e->e.next_pred)
                        FbvAndInl(tmp, ((BLOCK*)e->e.src)->dom);
                } else {
                    FbvAnd3Inl(tmp, ((BLOCK*)p2->e.src)->dom, ((BLOCK*)p->e.src)->dom);
                }
                FbvSetBitInl(tmp, b->number);
                {
                    FBV* old = b->dom;
                    if (!FbvEqualInl(tmp, old)) {
                        b->dom = tmp;
                        changed = 1;
                        tmp = old;
                    }
                }
            }
            b = NEXTBLK(b);
        } while (b);
    } while (changed);
    FbvFreeInl(tmp);
}

// 10b27a40  dominated sets: the inverse of dom
void __fastcall FgFindDominatedGraph(FGRAPH* fg)
{
    BLOCK* b;
    FBVITER it;

    for (b = (BLOCK*)fg->g.first; b; b = NEXTBLK(b))
        b->dominated = NewBlockSet();
    for (b = (BLOCK*)fg->g.first; b; b = NEXTBLK(b)) {
        unsigned n = FbvNextEx(b->dom, &it);
        BLOCK* d = b;
        while ((int)n != -1) {
            d = FgFindBlock2((int)n, d);
            FbvSetBitInl(d->dominated, b->number);
            n = FbvNextEx(0, &it);
        }
    }
}

// 10b27bb0  post-dominator sets
void __fastcall FgFindPostDominators2(FUNC* f)
{
    BLOCK* last = LASTBLK(f);
    BLOCK* b;

    last->pdom = NewBlockSet();
    FbvSetBitInl(last->pdom, last->number);
    for (b = PREVBLK(last); b; b = PREVBLK(b)) {
        b->pdom = NewBlockSet();
        FbvSetAll(b->pdom, 0);
    }
    FgCorrectPostDominators2(f);
}

// 10b27c80  iterate pdom(b) = {b} + intersection of pdom(succ) to a fixed point (backwards over the layout)
void __fastcall FgCorrectPostDominators2(FUNC* f)
{
    BLOCK* last = LASTBLK(f);
    FBV* tmp = NewBlockSet();
    int changed;

    do {
        BLOCK* b = PREVBLK(last);
        changed = 0;
        if (b == 0)
            break;
        do {
            if (b->number != -1 && b->n.succs) {
                ARC* s = (ARC*)b->n.succs;
                ARC* s2 = (ARC*)s->e.next_succ;
                if (s2 == 0 || s2->e.next_succ != 0) {
                    ARC* e;
                    FbvCopyInl(tmp, ARC_DST(s)->pdom);
                    for (e = (ARC*)s->e.next_succ; e; e = (ARC*)e->e.next_succ)
                        FbvAndInl(tmp, ARC_DST(e)->pdom);
                } else {
                    FbvAnd3Inl(tmp, ARC_DST(s2)->pdom, ARC_DST(s)->pdom);
                }
                FbvSetBitInl(tmp, b->number);
                {
                    FBV* old = b->pdom;
                    if (!FbvEqualInl(tmp, old)) {
                        b->pdom = tmp;
                        changed = 1;
                        tmp = old;
                    }
                }
            }
            b = PREVBLK(b);
        } while (b);
    } while (changed);
    FbvFreeInl(tmp);
}

// 10b27e50  post-dominators over forward arcs only (back edges ignored); the block itself is cleared at the end
void __fastcall FgFindForwardPostDominators(FUNC* f)
{
    BLOCK* last = LASTBLK(f);
    BLOCK* b;
    FBV* tmp;
    int changed;

    last->pdom = NewBlockSet();
    last->pdom->bits[0] |= 1;
    for (b = FIRSTBLK(f); b; b = NEXTBLK(b)) {
        b->pdom = NewBlockSet();
        FbvSetBitInl(b->pdom, b->number);
    }
    tmp = NewBlockSet();
    do {
        changed = 0;
        b = PREVBLK(last);
        if (b == 0)
            break;
        do {
            unsigned i;
            int firstSucc = 1;
            ARC* e;
            for (i = 0; i < FBV_WORDS(tmp); i++)
                tmp->bits[i] = 0;
            FOR_SUCC(e, b) {
                if (b->number < ARC_DST(e)->number) {
                    if (firstSucc) {
                        FbvOrInl(tmp, ARC_DST(e)->pdom);
                        firstSucc = 0;
                    } else {
                        FbvAndInl(tmp, ARC_DST(e)->pdom);
                    }
                }
            }
            FbvSetBitInl(tmp, b->number);
            if (!FbvEqualInl(tmp, b->pdom)) {
                FbvCopyInl(b->pdom, tmp);
                changed = 1;
            }
            b = PREVBLK(b);
        } while (b);
    } while (changed);
    for (b = FIRSTBLK(f); b; b = NEXTBLK(b))
        FbvClrBitInl(b->pdom, b->number);
    FbvFreeInl(tmp);
}

// 10b28170  give the dominator / post-dominator sets back
void __fastcall FgFreeDomInfoGraph(FGRAPH* fg)
{
    BLOCK* b;
    for (b = (BLOCK*)fg->g.first; b; b = NEXTBLK(b)) {
        if (b->dom) {
            FbvFreeInl(b->dom);
            b->dom = 0;
        }
        if (b->pdom) {
            FbvFreeInl(b->pdom);
            b->pdom = 0;
        }
    }
}

// 10b281e0  relink the layout list in DFO (reverse postorder), exit block last
void __fastcall FgChangeNextToDFOEx(FUNC* f, int x)
{
    FGRAPH* fg = f->fg;
    BLOCK* exit = (BLOCK*)fg->g.last;
    BLOCK* cur = (BLOCK*)fg->g.post_first;
    TUPLE* exitEnd = exit->end;

    (void)x;
    fg->g.first = 0;
    for (; cur; cur = (BLOCK*)cur->n.post_next) {
        BLOCK* prev = (BLOCK*)fg->g.first;
        if (prev == 0)
            fg->g.last = &cur->n;
        fg->g.first = &cur->n;
        FgMoveBlock(cur, prev, f);
    }
    if (exit != (BLOCK*)fg->g.last) {
        BLOCK* p = PREVBLK(exit);
        if (p && p->n.next == &exit->n) {
            TUPLE* lastT = PREV(exit->end);
            FgMoveBlock(p, NEXTBLK(exit), f);
            exit->end = exitEnd;
            NEXT(lastT) = exitEnd;
            PREV(exitEnd) = lastT;
        }
        exit->n.next = 0;
        FgMoveBlock((BLOCK*)fg->g.last, exit, f);
        fg->g.last = &exit->n;
    }
}

// 10b28270  make `next` the block after b: relink the tuple stream, then break a fall-through that no longer holds
void __fastcall FgMoveBlock(BLOCK* b, BLOCK* next, FUNC* f)
{
    BLOCK* old = NEXTBLK(b);
    TUPLE* t;
    BLOCK* nb;
    LOOP* l;

    if (old == next) {
        if (next)
            next->n.prev = &b->n;
        return;
    }
    b->n.next = next ? &next->n : 0;
    t = NEXT(b->first);
    while (K(NEXT(t)) != TK_BLOCK)
        t = NEXT(t);
    if (next) {
        TUPLE* nf = next->first;
        next->n.prev = &b->n;
        b->end = nf;
        NEXT(t) = nf;
        PREV(nf) = t;
    }
    nb = FgBreakFallThrough(b, old, t, f);
    if (nb != 0 && b->loop != 0) {
        for (l = old->loop; l; l = l->parent)
            if (l == b->loop)
                return;
        if (DST(t) == 0 && OPC(t) != 0x2c6)
            LgInvertBreak(b, b->loop, f);
    }
}

// 10b28310  b used to fall into `next` and no longer lays out before it: add a jump block between them
BLOCK* __fastcall FgBreakFallThrough(BLOCK* b, BLOCK* next, TUPLE* t, FUNC* f)
{
    TUPLE* lab;
    TUPLE* prev;
    TUPLE* jmp;
    BLOCK* nb;
    ARC* e;

    if (next == 0)
        return 0;
    switch (K(t)) {
    case TK_BRANCH:
        if (IS_GOTO(t))
            return 0;
        break;
    case TK_INTRINSIC:
        if (t->u.intrin.intrin == 0x6dd)
            return 0;
        break;
    case TK_SWITCH:
        return 0;
    case TK_EHINSTR:
        if (OPC(t) == 0x2a1)
            return 0;
    }
    if (OPC(NEXT(next->first)) != OPLABEL) {
        newlabel();
        FgMakeLabelInBlock(newlabel(), next);
    }
    lab = NEXT(next->first);
    prev = PREV(b->end);
    if (LINE(prev) != 0) {
        LineOffset = LINE(prev);
        LineNumber = f->baseLine + LINE(prev);
    }
    jmp = TupMakeBranch(JMP_OPC, 0, lab, 0, 0, TupInsertBefore, b->end);
    nb = FgSplitBlock(f, b, jmp);
    nb->loop = next->loop;
    FOR_SUCC(e, b)
        if (ARC_DST(e) == next)
            break;
    if (e)
        GrDeleteEdge(&f->fg->g, &e->e);
    FgAddArc(f, b, nb);
    FgAddArc(f, nb, next);
    return nb;
}

// 10b28470  number in DFO, then delete the tuples and then the blocks that were not reached
void __fastcall FgThreadDFOAndFreeDeadCode(FUNC* f)
{
    FGRAPH* fg = f->fg;
    BLOCK* b;

    if (PogoFlag != 0)
        FPogoFreeWheelingRemove = 1;
    GrInitDFOWalk(&fg->g);
    for (b = (BLOCK*)fg->g.first; b != (BLOCK*)fg->g.last; b = NEXTBLK(b))
        if ((b->n.flags & 1) == 0)
            FgDeleteTuples(b, 0);
    b = (BLOCK*)fg->g.first;
    while (b != (BLOCK*)fg->g.last) {
        BLOCK* cur = b;
        b = NEXTBLK(cur);
        if ((cur->n.flags & 1) == 0) {
            FgDeleteTuples(cur, 0);
            FgDeleteBlock(f, cur);
        }
    }
    if (PogoFlag != 0)
        FPogoFreeWheelingRemove = 0;
}

// 10b28500  repoint every reference of label `from` at label `to` (the label itself stays)
void __fastcall FgTransferLabelRefsNoRemove(TUPLE* from, TUPLE* to)
{
    TUPLE* ref;
    while ((ref = LABEL_REFS(from)) != 0) {
        TUPLE* t = ref->u.brl.tup;
        if (IS_GOTO(t) && !(K(SRC(t)) == TK_CODEADDR && LBLSSR(SRC(t))->cls == 3 && BR_TARGET(t) != 0))
            TupReplaceJumpTableTarget(t, from, to);
        else
            TupReplaceBranchTarget(t, to, 0);
    }
}

// 10b28590
void __fastcall FgTransferLabelRefs(TUPLE* from, TUPLE* to)
{
    FgTransferLabelRefsNoRemove(from, to);
    if (FgCantCoalesceLabel(from) == 0) {
        if (LABEL_FLAGS(LABEL_SSR(from)) & 1) {
            FgCoalesceNBRefs(from, to);
            return;
        }
        TupRemoveLabel(from);
    }
}

// 10b285c0  a user label that must stay: unlink it and chain it on `to`'s alias list
void __fastcall FgCoalesceNBRefs(TUPLE* from, TUPLE* to)
{
    TUPLE* p;
    Unlink(from);
    NEXT(from) = to->u.label.aliases;
    to->u.label.aliases = from;
    if (from->u.label.aliases) {
        for (p = from; NEXT(p); p = NEXT(p))
            ;
        NEXT(p) = from->u.label.aliases;
        from->u.label.aliases = 0;
    }
}

// 10b28610  new block starting at the new TK_BLOCK marker put before t
BLOCK* __fastcall FgSplitBlock(FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* m = TupAlloc(TK_BLOCK);
    TUPLE* end;
    BLOCK* nb;

    OPC(m) = 0x2f3;
    LINE(m) = 0;
    InsBefore(t, m);
    end = b->end;
    nb = (BLOCK*)GrInsertNode(&f->fg->g, b->n.next);
    nb->first = m;
    nb->end = end;
    nb->number = -1;
    nb->eh_depth = -1;
    nb->f17e = 0;
    m->u.ins.x20.bb = nb;
    if (nb->n.prev)
        ((BLOCK*)nb->n.prev)->end = m;
    nb->f17e = b->f17e;
    nb->eh_depth = b->eh_depth;
    if (K(t) == TK_LABEL)
        t->u.ins.x20.bb = nb;
    if (PogoFlag == 2 && b->has_count)
        PogoFgSplitBlock(b, nb, t);
    return nb;
}

// 10b286e0  delete the tuples of a block (not its marker); branches and switches free their side lists, labels only
// when removeLabels (then the user-label marker pragma behind them goes too)
void __fastcall FgDeleteTuples(BLOCK* b, unsigned char removeLabels)
{
    TUPLE* end = b->end;
    TUPLE* t = NEXT(b->first);

    while (t != end) {
        TUPLE* n = NEXT(t);
        if (K(t) == TK_BRANCH) {
            TupRemoveBranch(t);
        } else if (K(t) == TK_SWITCH) {
            TupRemoveSwitch(t);
        } else if (K(t) == TK_LABEL) {
            if (removeLabels) {
                TUPLE* p;
                TupRemoveLabel(t);
                p = PREV(n);
                if (OPC(p) == 0x300) {
                    NEXT(PREV(p)) = NEXT(p);
                    PREV(NEXT(p)) = PREV(p);
                    TupFree(p);
                }
            }
        } else {
            NEXT(PREV(t)) = n;
            PREV(n) = PREV(t);
            TupFree(t);
        }
        t = n;
    }
}

// 10b287a0  delete the block: the next block takes over its marker tuple, all arcs go, the node is recycled
// GrDeleteEdge 0x10b5cce0 as LTCG inlined it into this function: unlink from both lists, recycle the edge
static __forceinline void FgDelEdgeInl(FGRAPH* fg, GREDGE* e)
{
    GREDGE** pp;
    pp = &e->src->succs;
    while (*pp != 0 && *pp != e)
        pp = &(*pp)->next_succ;
    *pp = e->next_succ;
    pp = &e->dst->preds;
    while (*pp != 0 && *pp != e)
        pp = &(*pp)->next_pred;
    *pp = e->next_pred;
    e->next_succ = fg->g.edge_free;
    fg->g.edge_free = e;
}
void __fastcall FgDeleteBlock(FUNC* f, BLOCK* b)
{
    FGRAPH* fg = f->fg;
    TUPLE* m = b->end;
    ARC* e;
    ARC* n;

    Unlink(m);
    TupFree(m);
    for (e = (ARC*)b->n.succs; e; e = n) {
        n = (ARC*)e->e.next_succ;
        FgDelEdgeInl(fg, &e->e);
    }
    for (e = (ARC*)b->n.preds; e; e = n) {
        n = (ARC*)e->e.next_pred;
        FgDelEdgeInl(fg, &e->e);
    }
    if (b->n.next) {
        ((BLOCK*)b->n.next)->first = b->first;
        b->first->u.ins.x20.bb = (BLOCK*)b->n.next;
    }
    if (b->dom)
        FbvFreeInl(b->dom);
    if (b->n.prev == 0)
        fg->g.first = b->n.next;
    else
        b->n.prev->next = b->n.next;
    if (b->n.next) {
        b->n.next->prev = b->n.prev;
        b->n.next = fg->g.node_free;
        fg->g.node_free = &b->n;
        return;
    }
    fg->g.last = b->n.prev;
    b->n.next = fg->g.node_free;
    fg->g.node_free = &b->n;
}

// 10b28910  arcs from every label reference to the block that holds the label, plus the fall-through arc
void __fastcall FgAddAllArcs(FUNC* f)
{
    BLOCK* b;
    int fall = 0;       // the previous block can fall into this one

    for (b = FIRSTBLK(f); b; b = NEXTBLK(b)) {
        TUPLE* t;
        ARC* p;
        ARC* r;
        if (K(NEXT(b->first)) == TK_LABEL) {
            TUPLE* ref;
            for (ref = LABEL_REFS(NEXT(b->first)); ref; ref = NEXT(ref)) {
                TUPLE* br = ref->u.brl.tup;
                if (K(br) == TK_CASE)
                    br = br->u.cs.sw;
                if ((br->u.h.iflags & 2) == 0
                    && (FFgEHFlowIsSpecial == 0
                        || (OPC(br) != 0x2c1 && OPC(br) != 0x2c6 && (OPC(br) != 0x2c7 || OPC(PREV(br)) != 0x304))))
                    FgAddArc(f, (BLOCK*)TBB(NEXT(br))->n.prev, b);
            }
        }
        if (fall)
            FgAddArc(f, PREVBLK(b), b);
        // the predecessor list was built by prepending; reverse it
        r = 0;
        for (p = (ARC*)b->n.preds; p; ) {
            ARC* n = (ARC*)p->e.next_pred;
            p->e.next_pred = &r->e;
            r = p;
            p = n;
        }
        b->n.preds = r ? &r->e : 0;
        // does the block fall through into the next one?
        t = b->end;
        for (;;) {
            t = PREV(t);
            if (K(t) != TK_PRAGMA) {
                if (OPC(t) != 0xa9)
                    break;
            } else if (OPC(t) == 0x301) {
                break;
            }
        }
        switch (K(t)) {
        case TK_RETURN:
            fall = (FWvmManagedNative != 0 && Wvm_flag == 0) ? 1 : SdsuIsValid;
            break;
        case TK_BRANCH:
            fall = IS_GOTO(t) ? 0 : 1;
            break;
        case TK_SWITCH:
        case TK_EXIT:
            fall = 0;
            break;
        case TK_PRAGMA:
            fall = OPC(t) == 0x301 ? 0 : 1;
            break;
        default:
            fall = 1;
        }
    }
}

// 10b28b40  new arc src -> dst, prepended to src->succs and dst->preds (arc records come from the graph's free list)
ARC* __fastcall FgAddArc(FUNC* f, BLOCK* src, BLOCK* dst)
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

// 10b28b90  switch blocks: the default and case arcs go to the front of the successor list, in table order
void __fastcall FgSortFlow(FUNC* f)
{
    BLOCK* b;

    for (b = FIRSTBLK(f); b; b = NEXTBLK(b)) {
        TUPLE* t = PREV(b->end);
        if (K(t) == TK_SWITCH && (t->u.sw.f3c & 1)) {
            BLOCK* dflt = TBB(t->u.sw.deflt);
            ARC* e;
            FOR_SUCC(e, b)
                if (ARC_DST(e) == dflt)
                    break;
            if (e)
                GrDeleteEdge(&f->fg->g, &e->e);
            FgAddArc(f, b, dflt);
            FgCaseArcs(f, b, t->u.sw.cases);
        }
    }
}

// 10b28c70  recursive: the last case first, so the first case ends up first in the list
void __fastcall FgCaseArcs(FUNC* f, BLOCK* b, TUPLE* cases)
{
    if (cases) {
        BLOCK* tgt = TBB(cases->u.cs.label);
        ARC* e;
        FOR_SUCC(e, b)
            if (ARC_DST(e) == tgt)
                break;
        if (e)
            GrDeleteEdge(&f->fg->g, &e->e);
        FgCaseArcs(f, b, NEXT(cases));
        FgAddArc(f, b, tgt);
    }
}

// 10b28cd0
__declspec(noinline) ARC* __fastcall FgFindArc(BLOCK* src, BLOCK* dst)
{
    ARC* e;
    FOR_SUCC(e, src)
        if (ARC_DST(e) == dst)
            return e;
    return 0;
}

// 10b28cf0  replace arc a by one from newSrc to the same sink (flags and profile count carried over)
void __fastcall FgChangeSource(ARC* a, BLOCK* newSrc, FUNC* f)
{
    u32 f10 = a->f10;
    BLOCK* dst = ARC_DST(a);
    i64 count = 0;
    u8 valid = 0;
    ARC* n;

    if (PogoFlag == 2) {
        count = a->count;
        valid = a->count_valid;
    }
    GrDeleteEdge(&f->fg->g, &a->e);
    n = FgAddArc(f, newSrc, dst);
    n->f10 = f10;
    if (PogoFlag == 2) {
        n->count = count;
        n->count_valid = valid;
    }
}

// 10b28db0  replace arc a by one from the same source to newDst
void __fastcall FgChangeSink(ARC* a, BLOCK* newDst, FUNC* f)
{
    u32 f10 = a->f10;
    BLOCK* src = ARC_SRC(a);
    i64 count;
    u8 valid;
    ARC* n;

    if (PogoFlag == 2) {
        count = a->count;
        valid = a->count_valid;
    }
    GrDeleteEdge(&f->fg->g, &a->e);
    n = FgAddArc(f, src, newDst);
    n->f10 = f10;
    if (PogoFlag == 2) {
        n->count = count;
        n->count_valid = valid;
    }
}

// 10b28e70  t if t is a branch/switch/case that jumps to `label`; for a switch the matching case node
__declspec(noinline) TUPLE* __fastcall FgIsTransferTarget(TUPLE* t, TUPLE* label)
{
    if (K(t) != TK_BRANCH) {
        if (K(t) == TK_SWITCH) {
            TUPLE* c;
            if (label == t->u.sw.deflt)
                return t;
            for (c = t->u.sw.cases; c; c = NEXT(c))
                if (label == c->u.cs.label)
                    return c;
        }
        return 0;
    }
    if (K(SRC(t)) != TK_CODEADDR)
        return LABEL_SSR(label) == 0 ? t : 0;
    return SRC(t)->u.sym.u.ssr == (SSR*)LABEL_SSR(label) ? t : 0;
}

// last branch/switch of block `from` (walking back over the run of transfers) that jumps to label; 0 when none
static TUPLE* FindTransferTo(TUPLE* from, TUPLE* label)
{
    TUPLE* t = from;
    TUPLE* hit;

    while (t && !IS_BR_SW(t))
        t = PREV(t);
    if (t == 0 || !IS_BR_SW(t))
        return 0;
    do {
        hit = FgIsTransferTarget(t, label);
        if (hit)
            return hit;
        t = PREV(t);
        while (K(t) == TK_SPLITPOINT)
            t = PREV(t);
    } while (IS_BR_SW(t));
    return 0;
}

// new TK_LABEL for a fresh SSR label, inserted after b's marker (the original open-coded TupMakeLabel + insert)
static TUPLE* NewLabelAtBlock(BLOCK* b)
{
    return FgMakeLabelInBlock(newlabel(), b);
}

// 10b28ed0  new block on arc a (src -> dst), laid out just before dst; the src's transfer to dst is redirected to it
BLOCK* __fastcall FgInsertAirlockBlock(ARC* a, FUNC* f, BLOCK* src, BLOCK* dst)
{
    i64 cnt = a->count;
    i64 aircnt = PogoFlag == 2 ? PogoFgAirlockCount(a, dst) : a->count;
    TUPLE* m;
    TUPLE* end;
    BLOCK* nb;
    ARC* e;
    TUPLE* dstLabel;
    TUPLE* transfer;
    TUPLE* t;

    GrDeleteEdge(&f->fg->g, &a->e);
    m = TupAlloc(TK_BLOCK);
    OPC(m) = 0x2f3;
    LINE(m) = 0;
    InsBefore(dst->first, m);
    end = dst->first;
    nb = (BLOCK*)GrInsertNode(&f->fg->g, &dst->n);
    nb->first = m;
    nb->end = end;
    nb->number = -1;
    nb->f17e = 0;
    nb->eh_depth = -1;
    m->u.ins.x20.bb = nb;
    if (nb->n.prev)
        ((BLOCK*)nb->n.prev)->end = m;
    nb->f17e = dst->f17e;
    nb->eh_depth = dst->eh_depth;
    if (PogoFlag == 2) {
        nb->count = aircnt;
        nb->has_count = 1;
    }
    e = FgAddArc(f, src, nb);
    e->count = cnt;
    e->count_valid = 1;
    e = FgAddArc(f, nb, dst);
    e->count = cnt;
    e->count_valid = 1;
    for (dstLabel = dst->first; dstLabel && K(dstLabel) != TK_LABEL; dstLabel = NEXT(dstLabel))
        ;
    transfer = FindTransferTo(src->end, dstLabel);
    if (transfer) {
        TUPLE* nl = NewLabelAtBlock(nb);
        TupReplaceBranchTarget(transfer, nl, 0);
        if (LABEL_FLAGS(LABEL_SSR(dstLabel)) & 4) {
            LABEL_FLAGS(LABEL_SSR(dstLabel)) &= ~4;
            LABEL_FLAGS(LABEL_SSR(nl)) |= 4;
        }
        t = PREV(nb->end);
        if (LINE(t) != 0) {
            LineOffset = LINE(t);
            LineNumber = f->baseLine + LINE(t);
        }
        TupMakeBranch(JMP_OPC, 0, dstLabel, 0, 0, TupInsertBefore, nb->end);
    }
    // the block laid out before nb used to fall into dst: it needs an explicit jump now
    if (nb->first != src->end) {
        for (t = nb->first; t; t = PREV(t)) {
            if (IS_INSTR(t) || K(t) == TK_LABEL) {
                if (IS_BR_SW(t)) {
                    if (K(t) != TK_BRANCH || IS_GOTO(t))
                        return nb;
                }
                break;
            }
        }
        if (LINE(PREV(nb->first)) != 0) {
            LineOffset = LINE(PREV(nb->first));
            LineNumber = f->baseLine + LineOffset;
        }
        TupMakeBranch(JMP_OPC, 0, dstLabel, 0, 0, TupInsertBefore, nb->first);
    }
    return nb;
}

// 10b29340  airlock block; when it ends up behind "jcc; jmp", the jmp gets a block of its own
BLOCK* __fastcall FgInsertSafeAirlockBlock2(FUNC* f, ARC* a, BLOCK* src, BLOCK* dst, BLOCK** out)
{
    BLOCK* nb = FgInsertAirlockBlock(a, f, src, dst);
    BLOCK* pred = PREVBLK(nb);
    TUPLE* t = PREV(pred->end);

    if (t) {
        while ((t->u.h.iflags & 1) == 0) {
            if (K(t) == TK_BLOCK || (t = PREV(t)) == 0)
                goto none;
        }
        if (IS_GOTO(t) && K(PREV(t)) == TK_BRANCH && IS_CBRANCH(PREV(t))) {
            BLOCK* split = FgSplitBlock(f, pred, t);
            ARC* e = FgFindArc(pred, dst);
            GrDeleteEdge(&f->fg->g, &e->e);
            FgAddArc(f, pred, split);
            FgAddArc(f, split, dst);
            if (out)
                *out = NEXTBLK(pred);
            return nb;
        }
    }
none:
    if (out)
        *out = 0;
    return nb;
}

// 10b29490  TK_LABEL for `lab` right after the block marker
TUPLE* __fastcall FgMakeLabelInBlock(SSR_LABEL* lab, BLOCK* b)
{
    TUPLE* t = TupAlloc(TK_LABEL);

    OPC(t) = OPLABEL;
    t->u.ins.x24.label = lab;
    lab->tuple = t;
    LINE(t) = 0;
    InsAfter(b->first, t);
    t->u.ins.x20.bb = b;
    LINE(t) = LINE(b->first);
    return t;
}

// 10b294d0  the successor with the smallest number that is not after b (the head of the back edge), or 0
BLOCK* __fastcall FgFindBackArcDest(BLOCK* b)
{
    ARC* e;
    BLOCK* best = 0;

    FOR_SUCC(e, b) {
        BLOCK* d = ARC_DST(e);
        if (d->number <= b->number && (best == 0 || d->number < best->number))
            best = d;
    }
    return best;
}

// 10b29510  merge block a into b: a's predecessors go to b, loops that named a name b, then a is deleted
void __fastcall FgMergeBlock(FUNC* f, BLOCK* a, BLOCK* b)
{
    ARC* e;
    ARC* n;
    LOOP* l;

    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    for (e = (ARC*)a->n.preds; e; e = n) {
        n = (ARC*)e->e.next_pred;
        FgChangeSink(e, b, f);
    }
    l = a->loop;
    if (l != 0 && b->loop == l) {
        if (l->prePad == a)
            l->prePad = b;
        if (l->head == a)
            l->head = b;
        while (l && l->tail == a) {
            l->tail = b;
            l = l->parent;
        }
    }
    if (K(NEXT(a->first)) == TK_LABEL)
        NEXT(a->first)->u.ins.x20.bb = b;
    if (PogoFlag == 2 && b->has_count)
        b->count += PogoNonReturnCount(a->first, a->end);
    FgDeleteBlock(f, a);
}

// 10b295d0  jump to target inserted before `where`
TUPLE* __fastcall FgMakeGoto(TUPLE* target, TUPLE* where)
{
    return TupMakeBranch(JMP_OPC, 0, target, 0, 0, TupInsertBefore, where);
}

// the symset-merge half of FgMergeInterferenceInfo: leaves of list l1 (instruction x) missing from l2 (instruction y)
// are copied to y as symset leaves (kind 6 memory refs by PAS index, kind 0xc symsets by value)
static void MergeLeafList(TUPLE* l1, TUPLE* l2, TUPLE* y, int isDst)
{
    TUPLE* pending = 0;

    while (l1 && l2) {
        if (K(l1) == TK_INDIR) {
            if (K(l2) != TK_INDIR || l1->u.mem.pas != l2->u.mem.pas) {
                TUPLE* s = TupMakeSymSet(l1->u.mem.pas);
                NEXT(s) = pending;
                pending = s;
                if (K(l2) != TK_INDIR) {
                    l1 = NEXT(l1);
                    continue;
                }
            }
        } else if (K(l1) == TK_SYMSET) {
            if (K(l2) != TK_SYMSET || l1->u.set.value != l2->u.set.value) {
                TUPLE* s = TupMakeSymSet(l1->u.set.value);
                NEXT(s) = pending;
                pending = s;
                if (K(l2) != TK_SYMSET) {
                    l1 = NEXT(l1);
                    continue;
                }
            }
        }
        l1 = NEXT(l1);
        l2 = NEXT(l2);
    }
    while (pending) {
        TUPLE* n = NEXT(pending);
        NEXT(pending) = 0;
        if (isDst)
            TupAppendDst(y, pending);
        else
            TupAppendSrc(y, pending);
        pending = n;
    }
}

// 10b29600  two matched instruction runs (a..c and b..d, e skipped in the second): the second gets the first's PAS
// (symset) dst and src leaves that it lacks, so it interferes with everything either copy did
void __fastcall FgMergeInterferenceInfo(TUPLE* a, TUPLE* b, TUPLE* c, TUPLE* d, TUPLE* e)
{
    while (a != 0 && b != 0) {
        for (; (K(a) == TK_LABEL || K(a) == TK_PRAGMA) && a != c; a = PREV(a))
            ;
        for (; (K(b) == TK_LABEL || K(b) == TK_BLOCK || K(b) == TK_PRAGMA || b == e) && b != d; b = PREV(b))
            ;
        if (IS_INSTR(a)) {
            MergeLeafList(DST(a), DST(b), b, 1);
            MergeLeafList(SRC(a), SRC(b), b, 0);
        }
        for (; (K(a) == TK_LABEL || K(a) == TK_PRAGMA) && a != c; a = PREV(a))
            ;
        for (; (K(b) == TK_LABEL || K(b) == TK_BLOCK || K(b) == TK_PRAGMA) && b != d; b = PREV(b))
            ;
        if (a == c || b == d)
            return;
        a = PREV(a);
        b = PREV(b);
    }
}

// 10b29be0  the branch before a (skipping labels) when it is a conditional branch with the opposite condition of b
// whose target is the instruction after b
TUPLE* __fastcall FgIsInvBranch(TUPLE* a, TUPLE* b)
{
    TUPLE* t = PREV(a);
    TUPLE* tgt;

    while (K(t) == TK_LABEL)
        t = PREV(t);
    if (K(t) == TK_BRANCH && t->u.br.ccsetters != 0
        && (t->u.h.type & 0xf) == TupCCInverse[b->u.h.type & 0xf]) {
        tgt = PREV(BR_TARGET(t));
        while (K(tgt) == TK_LABEL)
            tgt = PREV(tgt);
        return tgt == b ? t : 0;
    }
    return 0;
}

// 10b29c50  the label has one reference and the code before it is a return, a goto elsewhere, or an indirect jump
unsigned char __fastcall FgOnePathToLabel(TUPLE* l)
{
    if (LABEL_SSR(l)->refCount == 1) {
        TUPLE* p = TupFindPrevLabelOrInstrBB(l);
        if (p) {
            if (K(p) == TK_RETURN)
                return 1;
            if (IS_GOTO(p)) {
                if (TupHasBranchLabel(p) == 0)
                    return 1;
                if (BR_TARGET(p) != l)
                    return 1;
            }
        }
    }
    return 0;
}

// 10b29cd0  can control fall into the label (the instruction before it is not a return or a goto elsewhere)
unsigned char __fastcall FgLabelHasFallThrough(TUPLE* l)
{
    TUPLE* t = PREV(l);

    if (t == 0)
        return 1;
    while ((t->u.h.iflags & 1) == 0 && K(t) != TK_LABEL) {
        t = PREV(t);
        if (t == 0)
            return 1;
    }
    if (K(t) != TK_RETURN) {
        if (K(t) != TK_BRANCH)
            return 1;
        if (!IS_GOTO(t))
            return 1;
        if ((t->u.h.iflags & 8) == 0 && TupHasBranchLabel(t) != 0 && BR_TARGET(t) == l)
            return 1;
    }
    return 0;
}

// 10b29d60  would moving t2 (between t1 and t3) change a condition-code setter's inputs, or touch the flags?
unsigned char __fastcall FgTupInterferesWithCCSetter(TUPLE* a, TUPLE* b, TUPLE* c)
{
    TUPLE* s;
    TUPLE* d;

    for (s = SRC(a); s; s = NEXT(s))
        if (ItfDefInRange(b, b, s))
            return 1;
    for (s = SRC(b); s; s = NEXT(s))
        if (ItfDefInRange(a, a, s))
            return 1;
    for (d = DST(a); d; d = NEXT(d)) {
        if (K(d) == TK_REG && d->u.reg.reg->base == &RegSym[R_FLAGS_]) {
            if (d->u.reg.sym->def != 0)
                return 1;
        } else if (ItfUseInRange(b, b, d)) {
            return 1;
        }
    }
    for (d = DST(c); d; d = NEXT(d))
        if (K(d) == TK_REG && d->u.reg.reg->base == &RegSym[R_FLAGS_] && d->u.reg.sym->def != 0)
            return 1;
    return 0;
}

// 10b29e20  does t write the flags that jcc reads (or a register that overlaps the one it reads)?
// (the register arguments of the Tup*Interf calls are unverified)
unsigned char __fastcall FgTupInterferesWithJcc(TUPLE* t, TUPLE* jcc)
{
    TUPLE* d;
    TUPLE* s;
    SYM* sr;
    SYM* dr;

    if (!IS_INSTR(t))
        return 0;
    d = TupFindDstRegInterf(t, &RegSym[R_FLAGS_]);
    if (d == 0)
        return 0;
    s = TupFindSrcRegInterf(jcc, &RegSym[R_FLAGS_]);
    sr = s->u.reg.reg;
    if (K(d) == TK_REGSET)
        return SbvTestBit((SBV*)d->u.set.value, sr->key);
    dr = d->u.reg.reg;
    if (sr != dr) {
        if (dr->size + dr->offset <= sr->offset || sr->size + sr->offset <= dr->offset)
            return 0;
    }
    return 1;
}

// 10b29e90  do two instructions do the same thing (kind-specific compare of operands, no register renaming)
unsigned char __fastcall FgMdInstrsMatch(TUPLE* a, TUPLE* b)
{
    if (OPC(a) != OPC(b))
        return 0;
    if (K(a) == TK_PRAGMA)
        return FgPragmasMatch(a, b);
    if (((a->u.h.iflags ^ b->u.h.iflags) & 4) && OPC(a) == 1 && K(DST(a)) == TK_REG)
        return 0;
    switch (K(a)) {
    case TK_INSTR:
    case TK_MBINSTR:
    case TK_RETURN:
        if ((a->u.h.type ^ b->u.h.type) & 0xfff)
            return 0;
        if (!TupLeafListsAreEquivalent(DST(a), DST(b)))
            return 0;
        if (!TupLeafListsAreEquivalent(SRC(a), SRC(b)))
            return 0;
        if (FCantMergeStackRef != 0 && TupHasStackSymRef(a, &RegSym[5]) != 0)
            return 0;
        return 1;
    case TK_CALL:
        if (!TupLeafListsAreEquivalent(SRC(a), SRC(b)))
            return 0;
        if (!TupLeafListsAreEquivalent(DST(a), DST(b)))
            return 0;
        if (RAW32(a, 0x30) != RAW32(b, 0x30))
            return 0;
        if (FCantMergeStackRef != 0 && TupHasStackSymRef(a, &RegSym[5]) != 0)
            return 0;
        if (OPC(a) > 0 && OPC(a) < 0x273 && OPC(b) > 0 && OPC(b) < 0x273)
            return 1;
        return a->u.call.callflags == b->u.call.callflags;
    case TK_BRANCH: {
        TUPLE* la;
        TUPLE* lb;
        if (((a->u.h.type ^ b->u.h.type) & 0xf) == 0 && TupLeafListsAreEquivalent(SRC(a), SRC(b)))
            return 1;
        la = TupHasBranchLabel(a) ? BR_TARGET(a) : 0;
        lb = TupHasBranchLabel(b) ? BR_TARGET(b) : 0;
        if ((a->u.h.type ^ b->u.h.type) & 0xf)
            return 0;
        if (la == 0 || lb == 0)
            return 0;
        if (NEXT(la) != lb && NEXT(lb) != la)
            return 0;
        return TupLeafListsAreEquivalent(NEXT(SRC(a)), NEXT(SRC(b))) ? 1 : 0;
    }
    case TK_EHINSTR:
        return OPC(a) == 0x2e2;
    case TK_SWITCH:
    case TK_TUPLIST:
        return 0;
    default:
        __assume(0);
    }
}

// 10b2a070  pragmas match when they are the same kind of marker
unsigned char __fastcall FgPragmasMatch(TUPLE* a, TUPLE* b)
{
    (void)b;
    switch (OPC(a)) {
    case 0x2f7:                         // OPPROLOGEND
        return PogoMasterFlag == 2;
    case 0x2f9: case 0x300:             // OPEPILOGSTART, OPUSERLABEL
        return 1;
    case 0x2fa: case 0x2fb: case 0x304:
        return 0;
    case 0x2fd:
        ICE(0xe46);
    default:
        __assume(0);
    }
}

// 10b2a0e0  lower every OPSWITCH into a jump table / compare tree; rescan from the tuple before it
void __fastcall FgLowerSwitches(FUNC* f)
{
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* mark = 0;                    // with profile data: the first OP 0x301 marker not yet passed
    TUPLE* t;

    if (PogoFlag == 2) {
        for (t = FIRSTBLK(f)->first; t != 0; t = NEXT(t))
            if (OPC(t) == 0x301) {
                mark = t;
                break;
            }
    }
    end = LASTBLK(f)->end;
    t = NEXT(FIRSTBLK(f)->first);
    while (t != end) {
        TUPLE* cur = t;
        t = NEXT(cur);
        if (OPC(cur) == 0x2c9) {
            if (LINE(cur) != 0) {
                LineOffset = LINE(cur);
                LineNumber = f->baseLine + LINE(cur);
            }
            t = PREV(cur);
            SwMdLowerJumpTable(mark, cur, f);
        } else if (OPC(cur) == 0x301)
            mark = 0;
    }
}

// 10b2a180  merge parallel arcs (same source and sink): counts added into the surviving one
void __fastcall FgRemoveDuplicateArcs(FUNC* f)
{
    BLOCK* b;
    ARC* e;

    for (b = FIRSTBLK(f); b; b = NEXTBLK(b)) {
        ARC* p = (ARC*)b->n.succs;
        while (p) {
            ARC* cur = p;
            ARC* q;
            p = (ARC*)cur->e.next_succ;
            for (q = p; q; q = (ARC*)q->e.next_succ)
                if (q->e.dst == cur->e.dst)
                    break;
            if (q) {
                if (PogoFlag == 2 && PogoHaveCounts != 0 && PogoDontAnnotateFG == 0)
                    q->count += cur->count;
                GrDeleteEdge(&f->fg->g, &cur->e);
            }
        }
    }
    (void)e;
}

// 10b2a250  the pass count of each branch referencing `label` (up to node `stop`): n for gotos, -1 for the others
void __fastcall FgSetBranchPassCount(TUPLE* label, TUPLE* stop, unsigned long n)
{
    TUPLE* r;
    for (r = LABEL_REFS(label); r != 0 && r != stop; r = NEXT(r)) {
        TUPLE* t = r->u.brl.tup;
        if (IS_GOTO(t))
            r->u.brl.f10 = (int)n;
        else
            r->u.brl.f10 = -1;
    }
}

// 10b2a2c0  walk the label/user-label runs of two merged streams in step and move labels of the second stream
// (c..d) to the matching position of the first (a..b); labels that became redundant are queued in FgDeadLabels
void __fastcall FgRelocateLabelsForMerge(TUPLE* a, TUPLE* b, TUPLE* c, TUPLE* d, unsigned long e, int moveAll)
{
    TUPLE* dst = NEXT(a);
    TUPLE* src = NEXT(c);

    (void)e;
    for (;;) {
        if (src == d)
            return;
        while (K(src) == TK_LABEL || OPC(src) == 0x300) {
            TUPLE* nxt = NEXT(src);
            int relocate = 0;
            if (K(dst) == TK_LABEL) {
                if (K(src) == TK_LABEL) {
                    FGDEADLABEL* dl;
                    TUPLE* stop = *(TUPLE**)((char*)src + 0x28);      // read before the label moves
                    Unlink(src);
                    InsAfter(dst, src);
                    FgTransferLabelRefsNoRemove(src, dst);
                    dl = (FGDEADLABEL*)getmem(7, 8);
                    dl->next = FgDeadLabels;
                    dl->label = src;
                    FgDeadLabels = dl;
                    FgSetBranchPassCount(src, stop, e);
                } else {
                    relocate = moveAll != 0;
                }
            } else {
                relocate = K(src) != TK_LABEL ? moveAll != 0 : 1;
            }
            if (relocate) {
                Unlink(src);
                InsBefore(dst, src);
            }
            src = nxt;
        }
        for (; K(dst) == TK_LABEL || OPC(dst) == 0x300; dst = NEXT(dst))
            if (dst == b)
                goto again;
        if (dst != b) {
            src = NEXT(src);
            dst = NEXT(dst);
        }
again:;
    }
}

// 10b2a400
void __fastcall FgRemoveDeadRelocatedLabels(void)
{
    FGDEADLABEL* d = FgDeadLabels;

    while ((FgDeadLabels = d) != 0) {
        d = d->next;
        if (FgCantCoalesceLabel(FgDeadLabels->label) == 0 && FgCanRemoveLabel(FgDeadLabels->label))
            TupRemoveLabel(FgDeadLabels->label);
    }
}

// 10b2a440  make the transfer from arc a's source go to newDst's label instead of a's sink (jump added if it fell through)
void __fastcall FgRedirectTransfer(FUNC* f, ARC* a, BLOCK* newDst)
{
    BLOCK* src = ARC_SRC(a);
    BLOCK* oldDst = ARC_DST(a);
    TUPLE* oldLabel;
    TUPLE* transfer;
    TUPLE* lab;
    TUPLE* t;

    (void)f;
    for (oldLabel = NEXT(oldDst->first); oldLabel && K(oldLabel) != TK_BLOCK; oldLabel = NEXT(oldLabel))
        if (K(oldLabel) == TK_LABEL)
            goto haveOld;
    oldLabel = 0;
haveOld:
    transfer = 0;
    t = src->end;
    while (t && !IS_BR_SW(t))
        t = PREV(t);
    if (t && IS_BR_SW(t)) {
        do {
            transfer = FgIsTransferTarget(t, oldLabel);
            if (transfer)
                break;
            t = PREV(t);
            while (K(t) == TK_SPLITPOINT)
                t = PREV(t);
        } while (IS_BR_SW(t));
    }
    for (lab = NEXT(newDst->first); lab && K(lab) != TK_BLOCK; lab = NEXT(lab))
        if (K(lab) == TK_LABEL)
            goto haveNew;
    lab = NewLabelAtBlock(newDst);
haveNew:
    if (transfer) {
        TupReplaceBranchTarget(transfer, lab, 0);
        return;
    }
    TupMakeBranch(JMP_OPC, 0, lab, 0, 0, TupInsertBefore, src->end);
}

// 10b2a630  like FgBreakFallThrough, for a block that must end in an explicit jump when it falls into `next`
void __fastcall FgBreakFallThrough2(BLOCK* b, BLOCK* next, TUPLE* t, FUNC* f)
{
    int sdsu = SdsuIsValid;
    TUPLE* p;
    TUPLE* q;

    if (b->number == -1 && NEXT(b->first) == b->end)
        return;
    p = PREV(b->end);
    q = p;
    if (SdsuIsValid == 0) {
        for (; K(q) == TK_PRAGMA || OPC(q) == 0xa9; q = PREV(q))
            ;
        if (K(q) != TK_RETURN)
            q = p;
    }
    if (IS_INSTR(q) && TupHasFallThrough(q) == 0)
        goto noJump;
    if (K(q) != TK_BRANCH || IS_GOTO(q)) {
        if (LINE(q) != 0) {
            LineOffset = LINE(q);
            LineNumber = f->baseLine + LineOffset;
        }
        if (K(NEXT(next->first)) != TK_LABEL)
            NewLabelAtBlock(next);
        TupMakeBranch(JMP_OPC, 0, NEXT(next->first), 0, 0, TupInsertBefore, b->end);
        return;
    }
noJump:
    if ((sdsu != 0 || t == 0 || K(t) != TK_RETURN)
        && FgBreakFallThrough(b, next, t, f) != 0 && b->loop != 0 && !LgIsParentLoop(b->loop, next->loop))
        LgInvertBreak(b, b->loop, f);
}

// 10b2a7a0  the block with that number, searching on from hint (blocks in layout order are in number order only
// after FgNumberBlocksHelper; otherwise fall back to a scan of the current function)
BLOCK* __fastcall FgFindBlock2(int number, BLOCK* hint)
{
    BLOCK* b;
    for (b = hint; b; b = NEXTBLK(b)) {
        if (b->number == number)
            return b;
        if (b->number > number)
            break;
    }
    for (b = FIRSTBLK(Function); b && b->number != number; b = NEXTBLK(b))
        ;
    return b;
}

// 10b2a7e0  arc numbers 0..n-1 in block order
int __fastcall FgNumberArcs(FUNC* f)
{
    BLOCK* b = FIRSTBLK(f);
    int n = 0;

    if (b) {
        do {
            ARC* e;
            FOR_SUCC(e, b)
                e->number = n++;
            b = NEXTBLK(b);
        } while (b);
        if (n > 0x7ffffffe)
            FgTooManyBlocks(f->fg, (SSR*)f->entry);
    }
    FgArcCount = n;
    return n;
}

// 10b2a850  the arc a scope goto must follow: step out of enclosing scopes until the goto's try level is reached
ARC* __fastcall FgGetScopeGotoArc(TUPLE* t)
{
    int target = SehDefaultTryLevel;
    TUPLE* p;
    int level;
    TUPLE* cur = t;
    ARC* arc = 0;

    for (p = PREV(t); p; p = PREV(p))
        if (OPC(p) == OPSCOPEINDEX_)
            break;
    level = (int)p->u.eh.aux;
    while (level != target)
        FgGetNextScopeExit(&cur, (long*)&level, &arc, 0);
    return arc;
}

// 10b2a8c0  one step out: from scope-exit label *pt follow the OPSCOPEEXIT after it to the case for *plevel;
// *pt = that case's label, *plevel = its next level, *parc = the arc from the exit's block to the label's block
TUPLE* __fastcall FgGetNextScopeExit(TUPLE** pt, long* plevel, ARC** parc, TUPLE** pcase)
{
    BLOCK* blk = TBB(*pt);
    TUPLE* t;
    TUPLE* c;

    for (t = NEXT(*pt); t; t = NEXT(t)) {
        if (IS_BR_SW(t) && OPC(t) != 0x2c6) {
            if (OPC(t) == OPSCOPEEXIT_)
                break;
            for (t = PREV(BR_TARGET(t)); t; t = PREV(t))
                if (K(t) == TK_BLOCK)
                    goto atBlock;
        }
        if (K(t) == TK_BLOCK) {
atBlock:
            blk = TBB(t);
        }
    }
    for (c = t->u.sw.cases; (long)c->u.cs.v0c != *plevel; c = NEXT(c))
        ;
    *pt = c->u.cs.label;
    *plevel = c->u.cs.v10;
    if (pcase)
        *pcase = c;
    if (parc) {
        ARC* e;
        FOR_SUCC(e, blk)
            if (e->e.dst == &TBB(*pt)->n)
                break;
        *parc = e;
    }
    return (TUPLE*)pt;
}

// 10b2a970  scope gotos become arcs to the enclosing scope exit's target; scope exits lose all arcs but their target
int __fastcall FgFixScopeGotoFlow(FUNC* f)
{
    BLOCK* b;
    int changed = 0;

    for (b = FIRSTBLK(f); b; b = NEXTBLK(b)) {
        TUPLE* t = PREV(b->end);
        if (t && (OPC(t) == OPSCOPEGOTO_ || OPC(t) == OPSCOPEEXITGOTO_)) {
            ARC* e;
            ARC* ga;
            FOR_SUCC(e, b)
                if (e->e.dst == &TBB(BR_TARGET(t))->n)
                    break;
            ga = FgGetScopeGotoArc(t);
            FgAddArc(f, b, ARC_DST(ga));
            GrDeleteEdge(&f->fg->g, &e->e);
            changed = 1;
        }
    }
    for (b = FIRSTBLK(f); b; b = NEXTBLK(b)) {
        TUPLE* t = PREV(b->end);
        if (OPC(t) == OPSCOPEEXIT_) {
            ARC* e;
            changed = 1;
            if (t->u.sw.deflt == 0) {
                while ((e = (ARC*)b->n.succs) != 0)
                    GrDeleteEdge(&f->fg->g, &e->e);
            } else {
                BLOCK* tgt = TBB(t->u.sw.deflt);
                ARC* first;
                FOR_SUCC(e, b)
                    if (e->e.dst == &tgt->n)
                        break;
                GrDeleteEdge(&f->fg->g, &e->e);
                first = FgAddArc(f, b, tgt);
                while ((e = (ARC*)first->e.next_succ) != 0)
                    GrDeleteEdge(&f->fg->g, &e->e);
            }
        }
    }
    return changed;
}

// @ 0x10b2ac10
void __fastcall FgUnFixScopeGotoFlow(FUNC* f)
{
    BLOCK* b;

    for (b = FIRSTBLK(f); b; b = NEXTBLK(b)) {
        TUPLE* t = PREV(b->end);
        if (OPC(t) == OPSCOPEGOTO_ || OPC(t) == OPSCOPEEXITGOTO_) {
            TUPLE* lab = BR_TARGET(t);
            ARC* sa = (ARC*)b->n.succs;
            TUPLE* p;
            long level;
            BLOCK* cur = b;

            for (p = PREV(t); p; p = PREV(p))
                if (OPC(p) == OPSCOPEINDEX_)
                    break;
            level = (long)p->u.eh.aux;
            while (level != SehDefaultTryLevel) {
                BLOCK* tgt = TBB(lab);
                BLOCK* stop;
                ARC* na = FgAddArc(f, cur, tgt);
                na->count_valid = 1;
                na->count = sa->count;
                FgGetNextScopeExit(&lab, &level, 0, 0);
                stop = PREVBLK(TBB(lab));
                tgt->count += sa->count;
                while (tgt != stop) {
                    ARC* e = (ARC*)tgt->n.succs;
                    if (e == 0) {
                        e = 0;
                    } else if (e->e.next_succ != 0) {
                        for (; e; e = (ARC*)e->e.next_succ)
                            if (e->e.dst == tgt->n.next)
                                break;
                    }
                    e->count += sa->count;
                    tgt = NEXTBLK(tgt);
                    tgt->count += sa->count;
                }
                cur = stop;
            }
            GrDeleteEdge(&f->fg->g, &sa->e);
        }
    }
    for (b = FIRSTBLK(f); b; b = NEXTBLK(b)) {
        TUPLE* t = PREV(b->end);
        if (OPC(t) == OPSCOPEEXIT_) {
            TUPLE* c;
            if (t->u.sw.deflt != 0) {
                ARC* e;
                FOR_SUCC(e, b)
                    if (e->e.dst == &TBB(t->u.sw.deflt)->n)
                        break;
                e->f10 |= 1;
            }
            for (c = t->u.sw.cases; c; c = NEXT(c)) {
                BLOCK* tgt = TBB(c->u.cs.label);
                ARC* e;
                FOR_SUCC(e, b)
                    if (e->e.dst == &tgt->n)
                        break;
                if (e == 0 || (e->f10 & 1) != 0) {
                    e = FgAddArc(f, b, tgt);
                    e->count_valid = b->has_count;
                    e->count = 0;
                }
                e->f10 |= 1;
            }
        }
    }
}
