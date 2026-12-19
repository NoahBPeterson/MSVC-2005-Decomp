// c2.dll pogosb.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\pogosb.obj)
// PGO "SB" optimizations: hot-trace definition pushing ("HCO Def Push") and copy elimination / dead store removal
// (PogoSbCopyElim), with the block-level liveness they need over registers and symbols.
#include "c2.h"
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <stdarg.h>
#include <string.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146)
#define ICE_FILE C2_SRCDIR L"pogosb.c"

// raw field access for fields il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)

// tuple field shorthands [il.h]
#define OPC(t)   ((t)->u.h.opcode)
#define KIND(t)  ((t)->u.h.kind)
#define SRC(t)   ((t)->u.instr.src)
#define DST(t)   ((t)->u.instr.dst)
#define PREV(t)  ((t)->u.ins.prev)
#define NEXT(t)  ((t)->u.h.next)
#define ISINS(t) (((t)->u.h.iflags & 1) != 0)
#define LREG(l)  ((l)->u.reg.reg)           // TK_REG leaf: physical register SYM (+0x1c)
#define LBASE(l) (LREG(l)->base)            // its base register
#define LTY(l)   ((l)->u.h.type)
#define LFL2(l)  ((l)->u.leaf.lflags2)      // +0x15: 0x10 = this register reference is a last use / killed here [I]
#define LFL(l)   ((l)->u.leaf.lflags)       // +0x14: 0x20 = address component (memref register)
// the copy-like opcodes (mov and its variants) PogoSb treats as register-to-register moves [opt.h]
#define ISMOVOP(o) ((o) == 1 || (o) == 0x11f || (o) == 0x1fd || (o) == 0x17f || (o) == 0x181 || (o) == 0x125 || (o) == 0x189)
#define BLK_FIRSTTUP(b) ((b)->first)
#define BLK_ENDTUP(b)   ((b)->end)
#define BLK_LIVEIN(b)   (*(SBV**)((char*)(b) + 0x2c))   // PogoSb liveness: live at entry [il.h BLOCK 0x2c]
#define BLK_LIVEOUT(b)  (*(SBV**)((char*)(b) + 0x30))   // live at exit [il.h BLOCK 0x30]
#define BLK_FLAGS(b)    ((b)->n.flags)
#define BLK_TRACEMARK   0x20000000u                       // GRNODE.flags: block is on the current trace
#define BLK_VISITED     0x00000001u
#define BLKSUCC(b)      ((ARC*)(b)->n.succs)
#define BLKPRED(b)      ((ARC*)(b)->n.preds)
#define BVMASK_TEST(fbv, n) (((FBV*)(fbv))->bits[(unsigned)(n) >> 6] & BIT_masks[(unsigned)(n) & 63])
// "block a dominates block b" through FBV dom sets (bit = block number)
#define BLK_DOMINATES(a, b) ((a)->number != -1 && (a)->number <= (b)->number && BVMASK_TEST((b)->dom, (a)->number) != 0)
#define SBV_HAS(v, n) SbvTestBitInl((v), (n))

// a register's sub-register with the given size (bytes) and byte offset; walks the base's equivalence chain [regalloc.h]
static int PogoSbUndoRiscifyChanged;     // 0x10d0fe90 PogoMdSbUndoRiscify's 'changed' out-flag for PogoSbPushDefs

// (inlined everywhere in the original; not a function of pogosb.obj)
__forceinline static SYM* PogoSbFindSubReg(int regNum, int bytes, int off)
{
    SYM* s;
    for (s = RegSym[regNum].base; s != 0; s = s->equivNext)
        if (bytes * 8 == s->size && (off / 8) * 8 == s->offset)
            break;
    return s;
}
__forceinline static SYM* PogoSbSymByKey(unsigned key)
{
    if (key < 0x200)
        return &RegSym[key];
    key -= 0x200;
    return (SYM*)((char*)BESymTab->keyMap[key >> 5] + (key & 31) * 0x60 + 0xc);
}
// bit number of a member m of s's equivalence class in the liveness sets: registers 0.., symbols 0x200..
// m->key + (s->kind == 1 ? 0 : 0x200); a packed stack symbol goes through its pseudo-stack symbol at +0x34 [regalloc.h]
// (the original computes <<28>>28 of PogoSbBit's value wherever the sum is not needed as a number)
#define POGOSBBIT(s, m)   \
    (unsigned)((m)->key + (((s)->kind == 1) ? 0u : (PostStackPack ? (unsigned)AT32((m), 0x34) - (unsigned)(m) + 0x200 \
                                                                  : 0x200u)))
#define POGOSBBIT0(s, m)  ((s)->kind == 1 ? (unsigned)(m)->key : POGOSBBIT(s, m))
#define SBV_TEST(s, m, v) SbvTestBitInl((v), POGOSBBIT0(s, m))
// s and the members overlapping it
#define EC_PARTIAL(s, m)  ((s) == (m) || ((s)->offset < (m)->size + (m)->offset && (m)->offset < (s)->size + (s)->offset))
// m lies completely inside s
#define EC_COMPLETE(s, m) ((m)->size != 0 && (s)->offset <= (m)->offset && (m)->offset + (m)->size <= (s)->size + (s)->offset)
#define SBV_CLR(v, n)   SbvClrBitInl((v), (n))      // SbvClrBit with SbvFreeNode a call (the Clear* helpers)
// SbvSetBit with SbvGetOrAddNode and SbvAlloc inlined (set-the-whole-vector calls)
__forceinline static void SbvSetBitAllocInl(unsigned n, SBV* v)
{
    SBVNODE** pp = &v->head;
    SBVNODE* p;
    while ((p = *pp) != 0 && p->base < (n & ~63u))
        pp = &p->next;
    if (p == 0 || p->base != (n & ~63u)) {
        p = SbvAlloc(v);
        p->base = n & ~63u;
        p->next = *pp;
        *pp = p;
    }
    p->bits |= BIT_masks[n & 63];
}

#define SBV_FOR(v, it, n) for ((n) = SbvNextEx((v), &(it)); (n) != (unsigned)-1; (n) = SbvNextEx(0, &(it)))
#define ENDNEXT(b) ((b)->end->u.h.next)
#define ISMOVLEA(o) (ISMOVOP(o) || (o) == 0x12)
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

// 10cb4be0  regs: f eax
__declspec(noinline) void __fastcall PogoSbPrepFG(FUNC* f, int x)
{
    (void)x;
    FgFreeExistingGraph(f);
    FgOptimizeLabelBranch(f);
    FgBuildFlowGraphMinimal(f);
    PogoFgCodeMotion(f);
    FgFlowOpts(f);
    FgRemoveDuplicateArcs(f);
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    FgFindDominatorsGraph(f->fg);
}

// 10cb4c30  def push driver: only under -LTCG:PGO (PogoFlag 2), not for dead scenarios or EH/asm functions; regs: f eax
void __fastcall PogoSbDefPush(FUNC* f)
{
    if (PogoFlag == 2 && PogoScenarioDeadFunction == 0 && (f->flags & 0x140000) == 0) {
        PogoSbPrepFG(f, 0);
        PogoMdSbInit(f);
        PogoSbPushDefs(f, PogoSbFindSESE(f));
        FgFreeDomInfoGraph(f->fg);
        PogoMdSbUnInit(f);
    }
}

// 10cb4c80  copy elimination driver; regs: f edi
void __fastcall PogoSbCopyElim(FUNC* f)
{
    BLOCK* b;

    if ((f->flags & 0x140000) == 0 && (f->entry->flags & 0x1000) == 0) {
        FgBuildFlowGraphMinimal(f);
        if (PogoFlag != 0) {
            GoptListInit();
            PogoSbCalculateLiveness(f, 1, 1);
            PogoFgDynInstrDelta_dynBefore = PogoFgDynamicInstrCount(f);
            PogoSbCopyElimination(f);
            for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next)
                PogoMdCleanCalleeSaved(f, b);
            PogoFgDynInstrDelta(f, "Copy Elimination");
            PogoSbFreeLiveness(f);
            GoptListTerm();
            FgFreeExistingGraph(f);
        }
    }
}

// 10cb4d10  push definitions down every trace; regs: f esi, regions stack
int __fastcall PogoSbPushDefs(FUNC* f, POGOSESEREGION* regions)
{
    BLOCK* b;
    TUPLE* x;
    POGOSESEREGION* t = regions;
    TRACE* ok;
    unsigned changed;
    unsigned r;
    int n;

    FPogoSbRecomputeCallees = 0;
    freelst(&SbDat_ed1c);
    SbDat_ed1c = 0; SbDat_ed24 = 0; SbDat_ed20 = 0; SbDat_ed2c = 0; SbDat_ed28 = 0;
    SbDat_d4c4 = 0; SbDat_d534 = 0; SbDat_d5a4 = 0;
    GoptListNextAvail = 0;
    PogoSbCalculateLiveness(f, 0, 1);
    for (x = FIRSTBLK(f)->first; x; x = NEXT(x)) {
        if (KIND(x) == TK_SWITCH)
            AT8(x, 0x1c) = 0;
    }
    PogoFgDynInstrDelta_dynBefore = PogoFgDynamicInstrCount(f);
    changed = 0;
    for (;;) {
        if (t == 0)
            break;
        ok = PogoOptSESETrace(f, t);
        if (t->flags & 0x10) {
            FgFreeDomInfoGraph(f->fg);
            n = 0;
            for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next)
                b->number = n++;
            if (n >= 0x7fffffff) {
                MultiByteToWideChar(65001, 0, (const char*)f->entry->name, -1, Tmp_wbufname, 0x1020);
                fatal(0x35, Tmp_wbufname);
            }
            FgBlockCount = n;
            FgFindDominatorsGraph(f->fg);
            PogoSbFreeLiveness(f);
            PogoSbCalculateLiveness(f, 0, 0);
        }
        if (ok != 0 && (t->flags & 8) == 0 && ((t->flags & 4) == 0 || (t->flags & 1) != 0) &&
            ((t->flags & 0x10) != 0 || PogoOptHotTrace(ok) != 0)) {
            r = PogoSbPushDefsTrace(f, ok);
            if (r != 0 && t->next != 0) {
                FgFreeDomInfoGraph(f->fg);
                FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
                FgFindDominatorsGraph(f->fg);
            }
            changed |= r;
        }
        PogoMdSbUndoRiscify(f, ok, &PogoSbUndoRiscifyChanged);
        t = t->next;
    }
    r = PogoSbPushDefsIfThenElse(f);
    PogoWriteLog("OPT:\t%s  Before: %I64d  After: %I64d\n", "HCO Def Push", PogoFgDynInstrDelta_dynBefore, PogoFgDynamicInstrCount(f));
    PogoSbFreeLiveness(f);
    freelst(&SbDat_ed1c);
    SbDat_ed1c = 0; SbDat_ed24 = 0; SbDat_ed20 = 0; SbDat_ed2c = 0; SbDat_ed28 = 0;
    SbDat_d4c4 = 0; SbDat_d534 = 0; SbDat_d5a4 = 0;
    GoptListNextAvail = (GOPTLIST*)-1;
    if (FPogoSbRecomputeCallees != 0)
        PogoSbComputeCalleesUsed(f);
    return changed | r;
}

// 10cb4f40  push the definitions of one trace towards their uses; regs: f ecx, t eax
int __fastcall PogoSbPushDefsTrace(FUNC* f, TRACE* t)
{
    BLOCK* b;
    TRACEBLOCK* nd;
    GREDGE* e;
    SBV* avail;
    SBV* work;
    PSBP_WORKLIST w;
    int changed = 0;
    int which;

    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next)
        BLK_FLAGS(b) &= ~BLK_TRACEMARK;
    for (nd = (TRACEBLOCK*)t->first; nd; nd = nd->next)
        BLK_FLAGS(nd->blk) |= BLK_TRACEMARK;
    avail = SbvCreateInl(8);
    work = SbvCreateInl(8);
    w.f = f;
    w.avail = avail;
    w.work = work;
    w.cands = 0;
    for (nd = (TRACEBLOCK*)t->first; nd; nd = nd->next) {
        b = nd->blk;
        if (nd->next == 0 && b->n.succs != 0 && b->n.succs->next_succ == 0)
            break;
        w.cands = PogoSbBlockCandidates(nd, avail, w.cands);
        SbvFreeListInl(work);
        for (e = b->n.succs; e; e = e->next_succ) {
            if (BLK_FLAGS((BLOCK*)e->dst) & BLK_TRACEMARK)
                SbvOr(BLK_LIVEIN((BLOCK*)e->dst), work);
        }
        for (e = b->n.preds; e; e = e->next_pred) {
            BLOCK* p = (BLOCK*)e->src;
            if (BLK_DOMINATES(b, p))
                SbvMinus(work, BLK_LIVEOUT(b));
        }
        w.blk = b;
        w.node = nd;
        for (which = 1; which < 3; which++)
            PogoSbDefPushWorkList(&w, which, &changed);
    }
    if (w.cands != 0) {
        GOPTLIST* last = w.cands;
        while (last->next)
            last = last->next;
        last->next = GoptListNextAvail;
        GoptListNextAvail = w.cands;
    }
    SbvFreeInl(avail);
    SbvFreeInl(work);
    return changed;
}

// 10cb51c0  collect the definitions of a block that can move down; regs: node ecx, avail edx, list stack
GOPTLIST* __fastcall PogoSbBlockCandidates(TRACEBLOCK* node, SBV* avail, GOPTLIST* list)
{
    SBV* defs = SbvCreateInl(8);
    SBV* uses = SbvCreateInl(8);
    SBV* kills = SbvCreateInl(8);
    TUPLE* stop;
    TUPLE* next;
    TUPLE* t;
    BLOCK* b = node->blk;

    SbvAnd(BLK_LIVEIN(b), avail);
    stop = b->end;
    for (t = NEXT(b->first); t != stop; t = next) {
        TUPLE* d;
        unsigned id;
        next = NEXT(t);
        if (!ISINS(t))
            continue;
        if (ISMOVOP(OPC(t)) && KIND(DST(t)) == TK_REG && KIND(SRC(t)) == TK_REG &&
            LREG(DST(t)) == LREG(SRC(t))) {
            // mov r, r: a no-op copy
            PogoTupChangeSDSUtoSDMU(t);
            PREV(t)->u.h.next = NEXT(t);
            NEXT(t)->u.ins.prev = PREV(t);
            TupFree(t);
            continue;
        }
        PogoSbInstrEffect(t, defs, uses, kills);
        SbvMinus(uses, avail);
        if (defs->head == 0 || OPC(t) == 0x298 || (t->u.h.iflags & 4) != 0 || PogoMdSbDontMoveOpcode(OPC(t)) != 0 ||
            PogoSbTupQuerySideEffect(t) != 0)
            continue;
        SbvOr(defs, avail);
        d = DST(t);
        if (d == 0)
            continue;
        if (KIND(d) == TK_REG) {
            id = LREG(d)->key;
        } else if (KIND(d) == TK_SYM) {
            id = d->u.sym.u.sym->key + 0x200;
        } else
            continue;
        if (id == 0)
            continue;
        list = GoptListPush(list, t);
        t->u.ins.x24.bb = (BLOCK*)node;
        t->u.ins.seqno = (unsigned short)id;
    }
    SbvFreeHInl(defs);
    SbvFreeHInl(uses);
    SbvFreeHInl(kills);
    return list;
}

// 10cb5400  try to push each candidate definition; w->cands is the work list; which = 1 (copies) or 2 (any move)
void __fastcall PogoSbDefPushWorkList(PSBP_WORKLIST* w, int which, int* changed)
{
    GOPTLIST* c;
    GOPTLIST* nextc;
    GOPTLIST* p;
    BLOCK* b = w->node->blk;
    SBV* avail = w->avail;
    SBV* work = w->work;

    for (c = w->cands; c != 0; c = nextc) {
        TUPLE* t = (TUPLE*)c->data;
        unsigned id = t->u.ins.seqno;
        SYM* s = PogoSbSymByKey(id);
        int hasUse;
        int remove;
        PSBP_RANGE r;
        TRACEBLOCK* defNode;

        nextc = c->next;
        if (PogoSbPartialOverlapECMembersSet(avail, s) == 0)
            goto drop;
        if (PogoSbPartialOverlapECMembersSet(work, s) != 0)
            continue;
        if (KIND(t) == TK_TUPLIST || (Opcode_dope[OPC(t)] & 0x40) == 0) {
            hasUse = 0;
            if (s->kind == 1) {
                TUPLE* l;
                for (l = SRC(t); l; l = NEXT(l)) {
                    if (KIND(l) == TK_REG && LREG(l)->base == s->base) {
                        hasUse = 1;
                        break;
                    }
                }
            }
        } else
            hasUse = 1;
        defNode = (TRACEBLOCK*)t->u.ins.x24.bb;
        remove = (BVMASK_TEST(b->dom, defNode->blk->number) != 0 && !hasUse) ? 1 : 0;
        r.f = w->f;
        r.startTup = NEXT(t);
        r.tup = t;
        r.node = defNode;
        r.end = w->node;
        if (PogoSbMovableInRange(&r, s) != 0 && (Speed != 0 || PogoSbPushDefCopies(&r, t->u.ins.seqno) <= 1)) {
            PogoTupChangeSDSUtoSDMU(t);
            *changed |= PogoSbPushDef(&r, s);
            goto drop;
        }
        if (remove && ISMOVLEA(OPC(t)) && KIND(DST(t)) == TK_REG) {
            unsigned attr = RegAttrib[LREG(DST(t))->base->key];
            TUPLE* m = PogoSbRewriteIfMovable(&r, w->node,
                                              ((((attr & 1) == 0) | (which == 1)) | ((which == 2) * 2)) * 2);
            if (m != 0) {
                if (attr & 1)
                    FPogoSbRecomputeCallees = 1;
                if (((1 << KIND(DST(t))) & 6) == 0 || DST(t)->u.reg.sym->def == 0) {
                    PogoTupChangeSDSUtoSDMU(m);
                    r.tup = m;
                    *changed |= PogoSbPushDef(&r, s);
                } else if (t == m) {
                    PogoTupChangeSDSUtoSDMU(m);
                    TupRemove(m);
                } else {
                    if (((1 << KIND(SRC(m))) & 6) != 0 && SRC(m)->u.reg.sym->def != 0) {
                        TUPLE* use;
                        TUPLE* o = TupFindUseSym((TUPLE*)SRC(m)->u.reg.sym->def, DST(m)->u.reg.sym, &use);
                        TUPLE* l;
                        TupReplaceSrc(o, use, SRC(m));
                        if (NEXT(SRC(m)) != 0) {
                            l = o->u.instr.src;
                            while (NEXT(l) != 0)
                                l = NEXT(l);
                            NEXT(l) = NEXT(SRC(m));
                            NEXT(SRC(m)) = 0;
                        }
                    }
                    TupRemove(m);
                }
                goto drop;
            }
        }
        if (which != 2)
            continue;
        if (!hasUse)
            PogoSbClearAllPartialOverlap(avail, s);
        if (which != 2)
            continue;
drop:
        // take the candidate off the work list (by its tuple)
        p = 0;
        c = w->cands;
        if (c == 0)
            goto nextcand;
        do {
            if (c->data == (void*)t) {
                if (p == 0)
                    c = c->next;
                else
                    p->next = c->next;
                break;
            }
            p = c;
            c = c->next;
        } while (c != 0);
        w->cands = c;
nextcand:   ;
    }
}

// 10cb57c0  how many successor blocks off the trace have the register live in; regs: r eax
int __fastcall PogoSbPushDefCopies(PSBP_RANGE* r, unsigned reg)
{
    TRACEBLOCK* const start = r->node;
    TRACEBLOCK* nd = start;
    TRACEBLOCK* end = r->end;
    GREDGE* e;
    int count;

    for (; nd != end->next; nd = nd->next) {
        for (e = nd->blk->n.succs; e; e = e->next_succ)
            BLK_FLAGS((BLOCK*)e->dst) &= ~2u;
    }
    count = 0;
    for (nd = start; nd != end->next; nd = nd->next) {
        for (e = nd->blk->n.succs; e; e = e->next_succ) {
            BLOCK* d = (BLOCK*)e->dst;
            if (BLK_FLAGS(d) & BLK_TRACEMARK)
                continue;
            if (BLK_FLAGS(d) & 2)
                continue;
            if (SbvTestBitInl(BLK_LIVEIN(d), reg)) {
                count++;
                BLK_FLAGS(d) |= 2;
            }
        }
    }
    return count;
}

// 10cb58a0  move the definition into the off-trace successors that need it; regs: r eax
int __fastcall PogoSbPushDef(PSBP_RANGE* r, SYM* sym)
{
    FUNC* f = r->f;
    TUPLE* tup = r->tup;
    TRACEBLOCK* node = r->node;
    TRACEBLOCK* end = r->end;
    TRACEBLOCK* nd;
    SBV* defs = SbvCreateInl(8);
    SBV* uses = SbvCreateInl(8);
    SBV* kills = SbvCreateInl(8);
    int changed = 0;
    GREDGE* e;

    PogoSbInstrEffect(tup, defs, uses, kills);
    (void)f;
    for (nd = node; nd != end->next; nd = nd->next) {
        BLOCK* b = nd->blk;
        for (e = b->n.succs; e; e = e->next_succ) {
            BLK_FLAGS((BLOCK*)e->dst) &= ~2u;
            ((ARC*)e)->f10 &= ~1u;
        }
        PogoSbClearAllCompleteOverlap(BLK_LIVEOUT(b), sym);
        SbvOr(BLK_LIVEOUT(b), uses);
        for (e = b->n.succs; e; e = e->next_succ) {
            BLOCK* d = (BLOCK*)e->dst;
            if (PogoSbPartialOverlapECMembersSet(BLK_LIVEIN(d), sym) != 0) {
                int needCopy = 1;
                if (BLK_FLAGS(d) & BLK_TRACEMARK) {
                    // an on-trace successor within the range already sees the value
                    if (needCopy && (nd->next == 0 || d != nd->next->blk)) {
                        TRACEBLOCK* q;
                        for (q = node; q != end->next; q = q->next)
                            if (d == q->blk)
                                break;
                        if (q != end->next)
                            needCopy = 0;
                    } else
                        needCopy = 0;
                }
                if (needCopy) {
                    if ((BLK_FLAGS(d) & 2) == 0) {
                        TUPLE* at;
                        TUPLE* nx;
                        TUPLE* c;
                        BLOCK* made = 0;
                        if (d->n.preds == 0 || d->n.preds->next_pred != 0) {
                            d = FgInsertSafeAirlockBlock2(f, (ARC*)e, d, 0, &made);
                            PogoSbInitLive(d, 0);
                            if (made != 0)
                                PogoSbInitLive(made, 0);
                            if (PogoSbAnyECMembersSet(BLK_LIVEOUT(d), sym) == 0)
                                PogoSbClearAllCompleteOverlap(BLK_LIVEIN(d), sym);
                            changed = 1;
                        } else
                            PogoSbClearAllCompleteOverlap(BLK_LIVEIN(d), sym);
                        BLK_FLAGS(d) |= 2;
                        at = d->first;
                        nx = NEXT(at);
                        if (KIND(nx) == TK_LABEL)
                            at = nx;
                        nx = NEXT(at);
                        if (ISINS(nx) && TupFindSrcRegInterf(nx, sym) != 0)
                            at = nx;
                        c = TupCopy(tup);
                        NEXT(c) = NEXT(at);
                        NEXT(at) = c;
                        PREV(c) = at;
                        PREV(NEXT(c)) = c;
                        SbvOr(BLK_LIVEIN(d), uses);
                    }
                } else
                    SbvOr(BLK_LIVEIN(d), uses);
            }
        }
    }
    PREV(tup)->u.h.next = NEXT(tup);
    NEXT(tup)->u.ins.prev = PREV(tup);
    TupFree(tup);
    SbvFreeHInl(defs);
    SbvFreeHInl(uses);
    SbvFreeHInl(kills);
    return changed;
}

// 10cb5bd0  can the definition be moved across the range without touching what it reads or writes; regs: r eax
int __fastcall PogoSbMovableInRange(PSBP_RANGE* r, SYM* reg)
{
    TUPLE* def = r->tup;
    TRACEBLOCK* end = r->end;
    TRACEBLOCK* nd = r->node;
    TUPLE* p = r->startTup;
    BLOCK* defBlk = nd->blk;
    BLOCK* b = defBlk;
    TUPLE* l;
    TUPLE* x;
    GREDGE* e;
    TUPLE* stop = ENDNEXT(defBlk);

    for (;;) {
        while (p != stop) {
            if (ISINS(p)) {
                for (l = DST(p); l; l = NEXT(l)) {
                    for (x = SRC(def); x; x = NEXT(x))
                        if (ItfPartialInterf(l, x))
                            return 0;
                    for (x = DST(def); x; x = NEXT(x)) {
                        if (ItfPartialInterf(l, x)) {
                            if (KIND(x) != TK_REG)
                                return 0;
                            if (LREG(x)->kind != 1)
                                return 0;
                            if ((LFL2(x) & 0x10) == 0)
                                return 0;
                            if (PogoSbAnyECMembersSet(BLK_LIVEOUT(b), LREG(x)) != 0)
                                return 0;
                        }
                    }
                }
                for (l = SRC(p); l; l = NEXT(l)) {
                    for (x = DST(def); x; x = NEXT(x)) {
                        if (ItfPartialInterf(l, x)) {
                            if (KIND(x) != TK_REG)
                                return 0;
                            if (LREG(x)->kind != 1)
                                return 0;
                            if ((LFL2(x) & 0x10) == 0)
                                return 0;
                        }
                    }
                }
            }
            p = NEXT(p);
        }
        for (x = DST(def); x; x = NEXT(x)) {
            if (KIND(x) == TK_REG && LREG(x)->kind == 1 && (LFL2(x) & 0x10) != 0 &&
                PogoSbAnyECMembersSet(BLK_LIVEOUT(b), LREG(x)) != 0)
                return 0;
        }
        for (e = b->n.succs; e; e = e->next_succ) {
            BLOCK* d = (BLOCK*)e->dst;
            TUPLE* q;
            if (BLK_DOMINATES(d, b))
                return 0;
            q = NEXT(d->first);
            if (q != 0) {
                while (!ISINS(q)) {
                    if (KIND(q) == TK_BLOCK || (q = NEXT(q)) == 0)
                        goto nextedge;
                }
                if (KIND(q) == TK_EHINSTR && PogoSbPartialOverlapECMembersSet(BLK_LIVEIN(d), reg) != 0)
                    return 0;
            }
nextedge:   ;
        }
        if (nd == end)
            return 1;
        nd = nd->next;
        b = nd->blk;
        p = b->first;
        if (BVMASK_TEST(b->dom, defBlk->number) == 0)
            return 0;
    }
}

// 10cb5e60  rewrite a copy `dst = src` so that the definition can move; returns the rewritten tuple or 0; regs: r eax
TUPLE* __fastcall PogoSbRewriteIfMovable(PSBP_RANGE* r, TRACEBLOCK* node, PSBP_FLAGS flags)
{
    FUNC* f = r->f;
    TUPLE* start = r->startTup;
    TUPLE* tup = r->tup;
    TRACEBLOCK* defNode = r->node;
    TRACEBLOCK* endNode = r->end;
    PSBP_RANGE r2;
    TUPLE* src;
    TUPLE* srcLeaf = 0;
    BLOCK* nb;
    unsigned dstReg;
    unsigned srcReg = 0;
    int isLea;
    unsigned char kd;
    unsigned sflags;

    flags = (flags & ~0x200u) | ((OPC(tup) == 0x12) << 9);
    flags = (flags & ~0x100u) | ((flags >> 1) & 0x100);
    if ((flags & 0x100) != 0) {
        src = SRC(tup);
        if (OPC(src) == 0x27d)
            return 0;
        if (OPC(src) != 0x27a) {
            if (OPC(src) == 0x27f || OPC(src) == 0x27e)
                srcLeaf = (TUPLE*)AT32(src, 0x30);
            else
                srcLeaf = (TUPLE*)AT32(src, 0x2c);
            if (srcLeaf != 0)
                goto have;
        }
        flags &= ~0x100u;
    }
have:
    isLea = (flags >> 8) & 1;
    if (!isLea)
        srcLeaf = SRC(tup);
    src = DST(tup);
    nb = node->blk;
    dstReg = LREG(src)->base->key;
    if (SbvTestBit(BLK_LIVEIN(nb), dstReg)) {
        GREDGE* e;
        GREDGE* p;
        if ((flags & 2) == 0)
            return 0;
        if (nb->n.preds == 0 || nb->n.preds->next_pred != 0) {
            for (e = nb->n.preds; e; e = e->next_pred)
                if (BLK_DOMINATES(nb, (BLOCK*)e->src))
                    return 0;
        }
        p = nb->n.succs;
        if (p != 0 && p->next_succ != 0) {
            for (; p; p = p->next_succ)
                if (BLK_DOMINATES((BLOCK*)p->dst, nb))
                    return 0;
        }
    }
    kd = KIND(srcLeaf);
    if ((kd == 1 && (RegAttrib[LREG(srcLeaf)->base->key] & 1) == 0) || kd == 7 || kd == 8 || ((1 << kd) & 0x18) ||
        kd == 2 || isLea) {
        if (kd == 1 && (srcReg = LREG(srcLeaf)->base->key, !isLea) && srcReg == dstReg)
            return tup;
        r2.f = f;
        r2.startTup = start;
        r2.tup = tup;
        r2.node = node;
        r2.end = endNode;
        sflags = flags & 0x301;
        if (flags & 1)
            sflags |= 0x40;
        if (PogoSbSubstitutionPossible(&r2, &sflags)) {
            if ((sflags & 8) && (flags & 4) == 0)
                return 0;
            if (Speed == 0 && PogoSbPushDefCopies(&r2, dstReg) > 1)
                return 0;
            PogoSbRewriteTraceRange(&r2, sflags);
            kd = KIND(srcLeaf);
            sflags = (sflags & ~1u) | (flags & 1);
            sflags = (sflags & ~0x10u) | ((kd == 7 || kd == 8 || ((1 << kd) & 0x18) || kd == 2) << 4);
            PogoSbUpdateTraceDataFlow(&r2, dstReg, srcReg, sflags);
            return tup;
        }
    }
    // the plain substitution failed: try renaming through a free register of the same class
    if ((flags & 2) == 0 && RegClass[LTY(srcLeaf) >> 12] == 0) {
        SBV* na = SbvCreateInl(8);
        SBV* exclude;
        unsigned i;
        unsigned freeReg = 0;
        SYM* dstSym = &RegSym[dstReg];

        r2.f = f;
        r2.startTup = start;
        r2.tup = tup;
        r2.node = node;
        r2.end = endNode;
        if (PogoSbComputeNotAvail(&r2, na, 1, dstSym) != 0) {
            exclude = SbvCreate(8);
            for (i = 1; i < 9; i++) {
                if ((RegAttrib[i] & 0xb) == 0 && PogoSbAnyECMembersSet(na, &RegSym[i]) == 0) {
                    SbvFreeList(exclude);
                    PogoSbBlockAppearances(nb, exclude, 0);
                    if (PogoSbAnyECMembersSet(exclude, &RegSym[i]) == 0) {
                        freeReg = i;
                        break;
                    }
                }
            }
            SbvFreeHInl(exclude);
            if (freeReg != 0) {
                SYM* fr;
                TUPLE* nu;
                TUPLE* c;
                if (endNode != node) {
                    PSBP_RANGE r3;
                    r3.f = f;
                    r3.startTup = 0;
                    r3.tup = tup;
                    r3.node = endNode->next;
                    r3.end = node;
                    PogoSbComputeNotAvail(&r3, na, 0, 0);
                    if (PogoSbAnyECMembersSet(na, &RegSym[freeReg]) != 0) {
                        SbvFreeHInl(na);
                        return 0;
                    }
                }
                r2.node = node;
                if (Speed != 0 || PogoSbPushDefCopies(&r2, dstReg) < 2) {
                    TUPLE* oldDst = DST(tup);
                    TY ty = LTY(oldDst);
                    SYM* nr = &RegSym[freeReg];
                    for (fr = nr->base; (LTY(oldDst) & 0xfff) * 8 != fr->size ||
                                        (oldDst->u.reg.reg->offset / 8) * 8 != fr->offset; fr = fr->equivNext)
                        ;
                    if (((1 << KIND(oldDst)) & 6) != 0 && oldDst->u.reg.sym->def != 0) {
                        if (oldDst->u.reg.sym->base->equivNext == 0)
                            oldDst->u.reg.sym->def = 0;
                        else
                            SymSetSyDef(oldDst->u.reg.sym, 0);
                    }
                    c = TupAlloc(TK_REG);
                    c->u.reg.sym = fr;
                    c->u.reg.reg = fr;
                    OPC(c) = OPC(oldDst);
                    LTY(c) = ty;
                    LoMoveOpcode(LTY(tup));
                    nu = TupMakeUnary(OPC(tup), LTY(tup), c, srcLeaf, TupInsertAfter, tup);
                    r2.tup = nu;
                    sflags = (flags & 1) | 0x60;
                    r2.end = endNode;
                    if (PogoSbSubstitutionPossible(&r2, &sflags) == 0) {
                        PREV(nu)->u.h.next = NEXT(nu);
                        NEXT(nu)->u.ins.prev = PREV(nu);
                        TupFree(nu);
                        nu = 0;
                    } else {
                        SYM* s2;
                        for (s2 = nr->base; (LTY(oldDst) & 0xfff) * 8 != s2->size ||
                                            (oldDst->u.reg.reg->offset / 8) * 8 != s2->offset; s2 = s2->equivNext)
                            ;
                        oldDst->u.reg.reg = s2;
                        PogoSbRewriteTraceRange(&r2, sflags);
                        PogoSbUpdateTraceDataFlow(&r2, dstReg, freeReg, 0);
                    }
                    SbvFreeHInl(na);
                    return nu;
                }
            }
        }
        SbvFreeHInl(na);
    }
    return 0;
}

// 10cb6550  registers the range makes unavailable (everything defined or used in it, as bits of bv); regs: r eax
int __fastcall PogoSbComputeNotAvail(PSBP_RANGE* r, SBV* bv, int checkDom, SYM* reg)
{
    TUPLE* p = r->startTup;
    TRACEBLOCK* end = r->end;
    TRACEBLOCK* nd = r->node;
    BLOCK* b = nd->blk;
    GREDGE* e;

    if (p == 0) {
        SbvFreeList(bv);
    } else {
        SBV* defs;
        SBV* uses;
        SBV* kills;
        SbvFreeList(bv);
        defs = SbvCreateInl(8);
        uses = SbvCreateInl(8);
        kills = SbvCreateInl(8);
        for (; p != b->first; p = PREV(p)) {
            if (ISINS(p)) {
                PogoSbInstrEffect(p, defs, uses, kills);
                SbvOr(defs, bv);
                SbvOr(uses, bv);
                SbvOr(kills, bv);
            }
        }
        SbvFreeHInl(defs);
        SbvFreeHInl(uses);
        SbvFreeHInl(kills);
    }
    for (;;) {
        BLOCK* pb;
        if (checkDom != 0 && b->n.preds != 0 && b->n.preds->next_pred != 0) {
            for (e = b->n.preds; e; e = e->next_pred) {
                pb = (BLOCK*)e->src;
                if (pb->number < b->number && BVMASK_TEST(pb->dom, b->number) && b != pb)
                    return 0;
            }
        }
        if (b->end->u.ins.prev != b->first) {
            PogoSbBlockAppearances(b, bv, reg);
            return 1;
        }
        if (nd == end)
            break;
        nd = nd->next;
        b = nd->blk;
    }
    PogoSbBlockAppearances(b, bv, 0);
    return 1;
}

// 10cb6790  after a substitution fix the live sets of the blocks in the range; regs: r eax
__declspec(noinline) void __fastcall PogoSbInitLive(BLOCK*, SBV*);
int __fastcall PogoSbUpdateTraceDataFlow(PSBP_RANGE* r, unsigned regA, unsigned regB, PSBP_FLAGS flags)
{
    FUNC* f = r->f;
    TUPLE* tup = r->tup;
    TRACEBLOCK* nd0 = r->node;
    TRACEBLOCK* end = r->end;
    TRACEBLOCK* nd;
    int changed = 0;
    unsigned isConst = (flags >> 4) & 1;

    if (nd0 == end->next)
        return 0;
    for (nd = nd0; nd != end->next; nd = nd->next) {
        BLOCK* b = nd->blk;
        GREDGE* e;
        TUPLE* pp;
        if ((flags & 1) == 0 && b != nd0->blk) {
            int again;
            for (e = b->n.preds; e; e = e->next_pred) {
                if (BLK_FLAGS((BLOCK*)e->src) & BLK_TRACEMARK)
                    ((ARC*)e)->f10 |= 1;
                else
                    ((ARC*)e)->f10 &= ~1u;
            }
            do {
                again = 0;
                for (e = b->n.preds; e; ) {
                    GREDGE* nxe = e->next_pred;
                    if ((((ARC*)e)->f10 & 1) == 0) {
                        BLOCK* pb = (BLOCK*)e->src;
                        TUPLE* at;
                        TUPLE* nw;
                        BLOCK* made = 0;
                        if (pb->n.succs == 0 || pb->n.succs->next_succ != 0) {
                            pb = FgInsertSafeAirlockBlock2(f, (ARC*)e, pb, 0, &made);
                            PogoSbInitLive(pb, 0);
                            if (made != 0)
                                PogoSbInitLive(made, 0);
                            e = pb->n.succs;
                        }
                        ((ARC*)e)->f10 |= 1;
                        at = pb->end->u.ins.prev;
                        if ((1 << KIND(at)) & 0x140000)
                            ;
                        else
                            at = pb->end;
                        pp = at;
                        nw = TupCopy(DST(tup));
                        TupCopy(SRC(tup));
                        TupMakeUnary(OPC(tup), LTY(tup), nw, 0, TupInsertBefore, pp);
                        changed = 1;
                        PogoSbSetAllCompleteOverlap(BLK_LIVEOUT(pb), &RegSym[regB]);
                        PogoSbClearAllPartialOverlap(BLK_LIVEOUT(pb), &RegSym[regA]);
                        again = 1;
                    }
                    e = nxe;
                }
            } while (again);
        }
        if (isConst == 0) {
            if (SbvTestBit(BLK_LIVEOUT(b), regA))
                PogoSbSetAllCompleteOverlap(BLK_LIVEOUT(b), &RegSym[regB]);
            for (e = b->n.succs; e; e = e->next_succ)
                if (SbvTestBit(BLK_LIVEIN((BLOCK*)e->dst), regA))
                    PogoSbSetAllCompleteOverlap(BLK_LIVEIN(b), &RegSym[regB]);
        }
    }
    return changed;
}

// 10cb6a20  can the copy be substituted into every use along the range; regs: r eax, flags stack
int __fastcall PogoSbSubstitutionPossible(PSBP_RANGE* r, PSBP_FLAGS* flagsp)
{
    TUPLE* def = r->tup;
    TUPLE* srcAll = SRC(def);
    TRACEBLOCK* nd = r->node;
    TUPLE* p = r->startTup;
    TRACEBLOCK* end = r->end;
    unsigned fl = *flagsp;
    unsigned isLea = (fl >> 8) & 1;
    TUPLE* srcLeaf = srcAll;
    TUPLE* dstLeaf = DST(def);
    BLOCK* b;
    SBV* tmpbv = 0;
    int srcIsConst, dstFlag13;
    int sawUse = 0, sawClobber = 0;
    unsigned char kd;
    TUPLE* l;
    TUPLE* d;

    if (isLea) {
        srcLeaf = 0;
        if (OPC(srcAll) != 0x27d && OPC(srcAll) != 0x27a) {
            if (OPC(srcAll) == 0x27f || OPC(srcAll) == 0x27e)
                srcLeaf = (TUPLE*)AT32(srcAll, 0x30);
            else
                srcLeaf = (TUPLE*)AT32(srcAll, 0x2c);
        }
    }
    kd = KIND(srcLeaf);
    srcIsConst = (kd == 7 || kd == 8 || ((1 << kd) & 0x18) != 0 || kd == 2);
    b = nd->blk;
    for (;;) {
        dstFlag13 = 0;
        if (!srcIsConst && KIND(dstLeaf) == TK_REG && PogoSbAnyECMembersSet(BLK_LIVEOUT(b), LREG(dstLeaf)) == 0) {
            dstFlag13 = 1;
            if (!isLea) {
                if (ISMOVOP(OPC(def)) && KIND(DST(def)) == TK_REG && KIND(SRC(def)) == TK_REG &&
                    PogoSbAnyECMembersSet(BLK_LIVEIN(b), LREG(srcLeaf)) != 0)
                    goto checkpreds;
            }
            goto scan;
        }
checkpreds:
        {
            GREDGE* e = b->n.preds;
            if (e != 0 && e->next_pred != 0) {
                for (; e; e = e->next_pred) {
                    if ((BLK_FLAGS((BLOCK*)e->src) & BLK_TRACEMARK) == 0) {
                        if (srcIsConst)
                            return 0;
                        if (isLea)
                            return 0;
                        if (PogoSbAnyECMembersSet(BLK_LIVEIN(b), LREG(srcLeaf)) != 0)
                            return 0;
                        break;
                    }
                }
            }
        }
scan:
        for (; p != ENDNEXT(b); p = NEXT(p)) {
            if (!ISINS(p))
                continue;
            if (p->u.ins.line != 0) {
                LineOffset = p->u.ins.line;
                LineNumber = Function->baseLine + LineOffset;
            }
            for (l = SRC(p); l; l = NEXT(l)) {
                if (ItfPartialInterf(l, dstLeaf)) {
                    if (sawClobber)
                        return 0;
                    if (KIND(srcLeaf) == 2 && ((LTY(l) ^ LTY(srcLeaf)) & 0xfff) != 0)
                        return 0;
                    if (PogoMdCanSubstitute(p, srcLeaf, l) == 0)
                        return 0;
                    if (srcIsConst) {
                        if ((p->u.h.iflags & 4) && KIND(srcLeaf) != 7 && KIND(srcLeaf) != 8 &&
                            ((1 << KIND(srcLeaf)) & 0x18) == 0)
                            return 0;
                        if (LFL2(l) & 0x20)
                            return 0;
                        if (NEXT(SRC(p)) != l) {
                            if (SRC(p) != l)
                                return 0;
                            if (NEXT(SRC(p)) != 0 && (LFL2(NEXT(SRC(p))) & 0x20) == 0)
                                return 0;
                            if (OPC(p) == 0x2d9)
                                return 0;
                            if (DST(p) != 0 && KIND(DST(p)) != TK_REG)
                                return 0;
                        } else if (KIND(SRC(p)) != TK_REG)
                            return 0;
                    } else if (!isLea) {
                        if (KIND(l) == TK_REG && (LTY(srcLeaf) & 0xfff) < (LTY(l) & 0xfff))
                            return 0;
                        if (KIND(l) == TK_REG && (LTY(l) & 0xfff) < (LTY(srcLeaf) & 0xfff) &&
                            PogoSbFindSubReg(LREG(srcLeaf)->base->key, LTY(l) & 0xfff, LREG(l)->offset) == 0)
                            return 0;
                    } else {
                        if ((LFL2(l) & 0x20) == 0)
                            return 0;
                        if (PogoMdFoldLEA(l, p, DST(def), SRC(def), 1) == 0)
                            return 0;
                    }
                }
                if (sawUse && ItfPartialInterf(l, srcLeaf)) {
                    if ((p->u.h.iflags & 4) == 0)
                        return 0;
                    if ((LFL2(l) & 0x20) != 0)
                        return 0;
                }
            }
            for (d = DST(p); d; d = NEXT(d)) {
                if (ItfPartialInterf(d, srcLeaf)) {
                    if ((p->u.h.iflags & 4) == 0) {
                        TUPLE* s0;
                        if ((*flagsp & 0x40) == 0 && ISMOVOP(OPC(p)) && KIND(DST(p)) == TK_REG &&
                            KIND((s0 = SRC(p))) == TK_REG && (LFL2(s0) & 0x10) != 0 && s0->u.reg.reg == dstLeaf->u.reg.reg &&
                            nd == end) {
                            *flagsp |= 0x80;
                            return 1;
                        }
                        if (!dstFlag13)
                            return 0;
                        sawClobber = 1;
                    } else
                        *flagsp |= 8;
                }
                if (ItfPartialInterf(d, dstLeaf)) {
                    if (((fl >> 5) & 1) == 0)
                        return 0;
                    sawUse = 1;
                }
            }
        }
        if (nd == end)
            return 1;
        nd = nd->next;
        b = nd->blk;
        p = NEXT(b->first);
    }
}

// 10cb6f10  rewrite the copy's uses in every block of the range; regs: r eax
void __fastcall PogoSbRewriteTraceRange(PSBP_RANGE* r, PSBP_FLAGS flags)
{
    TRACEBLOCK* end = r->end;
    TRACEBLOCK* nd = r->node;
    TUPLE* start = r->startTup;
    TUPLE* srcLeaf = SRC(r->tup);
    TUPLE* dstLeaf = DST(r->tup);
    PSBP_REWRITE rw;
    unsigned char kd = KIND(srcLeaf);
    int isConst = (kd == 7 || kd == 8 || ((1 << kd) & 0x18) != 0 || kd == 2);

    flags = (flags & ~0x400u) | (isConst << 10);
    for (;;) {
        if ((flags >> 3) & 1) {
            TUPLE* leaf = srcLeaf;
            if (flags & 0x100) {
                leaf = 0;
                if (OPC(srcLeaf) != 0x27d && OPC(srcLeaf) != 0x27a) {
                    if (OPC(srcLeaf) == 0x27f || OPC(srcLeaf) == 0x27e)
                        leaf = (TUPLE*)AT32(srcLeaf, 0x30);
                    else
                        leaf = (TUPLE*)AT32(srcLeaf, 0x2c);
                }
            }
            start = PogoMdSbUndoRiscifyRange(start, nd->blk->end, leaf);
        }
        rw.start = start;
        rw.end = nd->blk->end->u.ins.prev;
        rw.srcInstr = dstLeaf;
        rw.srcLeaf = srcLeaf;
        PogoSbRewriteTupleRange(&rw, flags);
        if (nd == end)
            break;
        nd = nd->next;
        start = NEXT(nd->blk->first);
    }
}

// 10cb7020  rewrite the uses (and defs) of the copy's destination in a tuple range; regs: r eax
void __fastcall PogoSbRewriteTupleRange(PSBP_REWRITE* r, PSBP_FLAGS flags)
{
    TUPLE* p = r->start;
    TUPLE* end = r->end;
    TUPLE* dstLeaf = r->srcInstr;           // the register being replaced
    TUPLE* newLeaf = r->srcLeaf;            // what replaces it
    SYM* oldBase = LREG(dstLeaf)->base;
    TUPLE* l;
    TUPLE* nl;

    for (; p != NEXT(end); p = NEXT(p)) {
        if (!ISINS(p))
            continue;
        if ((flags & 0x800) != 0)
            flags &= ~0x800u;
        else {
            for (l = SRC(p); l; ) {
                TUPLE* nx = NEXT(l);
                if (KIND(l) == TK_REG && LREG(l)->base == oldBase) {
                    if ((flags & 0x100) != 0) {
                        // LEA form: fold the address into the memory operand
                        TUPLE* mr = TupFindMemRef(p, l, &l);
                        TUPLE* tail = l;
                        TUPLE* more;
                        TUPLE* last = l;
                        while ((more = NEXT(last)) != 0 && (LFL(more) & 0x20) != 0 && TupFindMemRef(p, more, &l) == mr)
                            last = more;
                        more = NEXT(last);
                        NEXT(last) = 0;
                        PogoMdFoldLEA(tail, p, dstLeaf, newLeaf, 0);
                        if (more != 0) {
                            TUPLE* q = SRC(p);
                            for (; NEXT(q); q = NEXT(q))
                                ;
                            NEXT(q) = more;
                        }
                        nx = more;
                    } else {
                        if ((flags & 0x400) != 0) {
                            PogoMdSubstituting((flags >> 9) & 1, l, p, newLeaf);
                            TupReplaceSrc(p, l, newLeaf);
                            TupChangeLeafType(newLeaf, LTY(l));
                        } else {
                            TY ty = LTY(l);
                            SYM* reg;
                            if (((LTY(newLeaf) ^ ty) & 0xfff) == 0)
                                reg = LREG(newLeaf);
                            else
                                reg = PogoSbFindSubReg(LREG(newLeaf)->base->key, ty & 0xfff, LREG(l)->offset);
                            if (LREG(l) == l->u.reg.sym) {
                                nl = TupAlloc(TK_REG);
                                OPC(nl) = 0x279;
                                LTY(nl) = ty;
                                nl->u.reg.sym = reg;
                                nl->u.reg.reg = reg;
                                TupReplaceSrc(p, l, nl);
                            } else
                                l->u.reg.reg = reg;
                            if ((flags & 0x80) != 0 && ISMOVOP(OPC(p)) && KIND(DST(p)) == TK_REG && KIND(SRC(p)) == TK_REG &&
                                LREG(DST(p))->base == LREG(newLeaf)->base)
                                return;
                        }
                    }
                }
                l = nx;
            }
        }
        if ((flags & 0x1000) != 0 && p == end)
            return;
        for (l = DST(p); l; ) {
            TUPLE* nx = NEXT(l);
            if (KIND(l) == TK_REG && LREG(l)->base == oldBase) {
                TY ty = LTY(l);
                SYM* reg;
                if (((LTY(newLeaf) ^ ty) & 0xfff) == 0)
                    reg = LREG(newLeaf);
                else
                    reg = PogoSbFindSubReg(LREG(newLeaf)->base->key, ty & 0xfff, LREG(l)->offset);
                if (LREG(l) == l->u.reg.sym) {
                    nl = TupAlloc(TK_REG);
                    OPC(nl) = 0x279;
                    LTY(nl) = ty;
                    nl->u.reg.sym = reg;
                    nl->u.reg.reg = reg;
                    TupReplaceDst(p, l, nl);
                } else
                    l->u.reg.reg = reg;
            } else if (ItfPartialInterf(l, dstLeaf))
                return;
            l = nx;
        }
    }
}

// 10cb73d0  registers touched in a block, as bits of bv, from the point a register is killed; regs: b ecx, bv edx
void __fastcall PogoSbBlockAppearances(BLOCK* b, SBV* bv, SYM* reg)
{
    SBV* defs = SbvCreateInl(8);
    SBV* kills = SbvCreateInl(8);
    SBV* uses = SbvCreateInl(8);
    TUPLE* t;

    if (reg != 0 && PogoSbAnyECMembersSet(BLK_LIVEOUT(b), reg) != 0)
        reg = 0;
    for (t = b->end->u.ins.prev; t != b->first; t = PREV(t)) {
        if (!ISINS(t))
            continue;
        PogoSbInstrEffect(t, defs, uses, kills);
        if (reg != 0) {
            if (PogoSbAnyECMembersSet(defs, reg) != 0)
                reg = 0;
        } else {
            SbvOr(defs, bv);
            SbvOr(kills, bv);
            SbvOr(uses, bv);
        }
    }
    SbvFreeHInl(defs);
    SbvFreeHInl(uses);
    SbvFreeHInl(kills);
}

// 10cb7540  push definitions out of the arms of an if-then-else diamond; regs: f eax
int __fastcall PogoSbPushDefsIfThenElse(FUNC* f)
{
    BLOCK* b;
    GOPTLIST* cands = 0;
    TRACEBLOCK* node;
    SBV* bv;
    volatile unsigned changed = 0;

    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next)
        BLK_FLAGS(b) &= ~BLK_TRACEMARK;
    node = (TRACEBLOCK*)getmem(7, 8);
    bv = SbvCreateInl(8);
    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next) {
        GREDGE* e = b->n.succs;
        BLOCK* arm;
        BLOCK* s;
        GREDGE* e2;

        if (e == 0 || e->next_succ == 0 || e->next_succ->next_succ != 0)
            continue;
        arm = 0;
        for (; e; e = e->next_succ) {
            s = (BLOCK*)e->dst;
            if (!(s->number == -1 || (s->n.preds != 0 && s->n.preds->next_pred == 0) || s->number > b->number ||
                  !FbvTestBit(s->number, b->dom))) {
                arm = s;
                if (s == b)
                    goto nextblock;
                continue;
            }
            {
                TUPLE* first = NEXT(s->first);
                if (KIND(first) == TK_BRANCH && first->u.br.ccsetters == 0 && OPC(first) != 0x2c6 &&
                    ((unsigned)OPC(first) - 0x316 > (0x476 - 0x316) || OPC(first) == 0x381 || OPC(first) == 0x399 ||
                     OPC(first) == 0x408 || OPC(first) == 0x409)) {
                    BLOCK* t2 = (BLOCK*)s->n.succs->dst;
                    if (t2->number != -1 && (t2->n.preds == 0 || t2->n.preds->next_pred != 0) &&
                        t2->number <= b->number && FbvTestBit(t2->number, b->dom) &&
                        s->count * 2 >= b->count) {
                        if (arm != 0)
                            goto nextblock;
                        arm = s;
                        continue;
                    }
                }
            }
            if (s == b)
                goto nextblock;
        }
        if (arm == 0)
            continue;
        BLK_FLAGS(b) |= BLK_TRACEMARK;
        node->blk = b;
        cands = PogoSbBlockCandidates(node, bv, 0);
        {
            GOPTLIST* c = cands;
            while (c != 0) {
                TUPLE* t = (TUPLE*)c->data;
                SYM* sym = PogoSbSymByKey(t->u.ins.seqno);
                GOPTLIST* cn = c->next;

                if (SBV_TEST(sym, sym->base, bv)) {
                    for (e2 = b->n.succs; e2; e2 = e2->next_succ) {
                        BLOCK* d = (BLOCK*)e2->dst;
                        if (arm != d) {
                            if (PogoSbPartialOverlapECMembersSet(BLK_LIVEIN(d), sym) == 0)
                                PogoSbClearAllPartialOverlap(bv, sym);
                            continue;
                        }
                        if (PogoSbPartialOverlapECMembersSet(BLK_LIVEIN(d), sym) != 0)
                            break;
                        BLK_FLAGS(d) |= BLK_TRACEMARK;
                        {
                            TUPLE* start = NEXT(t);
                            TUPLE* cst;
                            TRACEBLOCK* defNode = (TRACEBLOCK*)t->u.ins.x24.bb;
                            int isHeavy = 0;
                            PSBP_RANGE rg;
                            if (b->count > 0 && (u32)((d->count * 100) / b->count) > 0x61) {
                                cst = PogoMdGetConstantSource(t);
                                if (cst != 0) {
                                    TUPLE* q;
                                    for (q = start; q != b->end; q = NEXT(q)) {
                                        TUPLE* l;
                                        if (!ISINS(q))
                                            continue;
                                        for (l = SRC(q); l; l = NEXT(l)) {
                                            if (TupCmpLeafs(l, cst) == 0) {
                                                isHeavy = 1;
                                                if (OPC(q) != 0x1ce &&
                                                    ((!ISMOVLEA(OPC(q)) && OPC(q) != 0x2f) || KIND(cst) != TK_ICONST ||
                                                     cst->u.icon.value != 0))
                                                    isHeavy = 0;
                                                goto heavydone;
                                            }
                                        }
                                    }
                                }
                            }
heavydone:
                            if (!isHeavy) {
                                rg.f = f;
                                rg.startTup = start;
                                rg.tup = t;
                                rg.node = defNode;
                                rg.end = node;
                                if (PogoSbMovableInRange(&rg, sym) != 0) {
                                    PogoTupChangeSDSUtoSDMU(t);
                                    changed |= PogoSbPushDef(&rg, sym);
                                } else if (ISMOVLEA(OPC(t)) && KIND(DST(t)) == TK_REG) {
                                    unsigned attr = RegAttrib[LREG(DST(t))->base->key];
                                    if (PogoSbRewriteIfMovable(&rg, node, 7) != 0) {
                                        if (attr & 1)
                                            FPogoSbRecomputeCallees = 1;
                                        PogoTupChangeSDSUtoSDMU(t);
                                        changed |= PogoSbPushDef(&rg, sym);
                                    }
                                } else
                                    PogoSbClearAllPartialOverlap(bv, sym);
                            }
                        }
                        BLK_FLAGS(d) &= ~BLK_TRACEMARK;
                        break;
                    }
                }
                // drop the candidate
                {
                    GOPTLIST* q = 0;
                    GOPTLIST* x;
                    for (x = cands; x; x = x->next) {
                        if (x->data == t) {
                            if (q == 0)
                                cands = x->next;
                            else
                                q->next = x->next;
                            break;
                        }
                        q = x;
                    }
                }
                c = cn;
            }
        }
        BLK_FLAGS(b) &= ~BLK_TRACEMARK;
nextblock:  ;
    }
    if (cands != 0) {
        GOPTLIST* last = cands;
        while (last->next)
            last = last->next;
        last->next = GoptListNextAvail;
        GoptListNextAvail = cands;
    }
    SbvFreeHInl(bv);
    return changed;
}

// 10cb7b10  a definition of a symbol sets its bits in the def set; regs: s eax, defs ecx, kills edx stack
void __fastcall PogoSbSymDefEffect(SYM* s, SBV* defs, SBV* kills)
{
    if (s->kind != 7 && s->kind != 8 && s->base != PogoSbEHStateSym) {
        PogoSbSetAllCompleteOverlap(defs, s);
        if ((unsigned char)(s->kind - 3) <= 2)
            PogoMdAddStackRefReg(kills, s);
    }
}

// 10cb7b50  give a (new) block its two live sets, copies of the set handed in; regs: b esi, any edi
void __fastcall PogoSbInitLive(BLOCK* b, SBV* any)
{
    BLK_LIVEIN(b) = SbvCreateInl(8);
    BLK_LIVEOUT(b) = SbvCreateInl(8);
    SbvCopy(any, BLK_LIVEIN(b));
    SbvCopy(any, BLK_LIVEOUT(b));
}

// 10cb7bc0  can the substitution in the range be legalised (register sizes, byte registers); r in ecx, sawSub edx
int __fastcall PogoSbRewriteLegal(PSBP_REWRITE* r, int* sawSub)
{
    PSBP_REWRITE* volatile rr = r;
    TUPLE* p = rr->start;
    TUPLE* end = rr->end;
    TUPLE* from = rr->srcInstr;
    TUPLE* to = rr->srcLeaf;
    SYM* toReg = LREG(to);
    int toBase = toReg->base->key;
    int base5 = (toBase == 5);
    int a, c;
    TUPLE* l;

    rr->count = 0;
    *sawSub = 0;
    a = (KIND(from) == TK_REG && LREG(from)->key >= 0x54 && LREG(from)->key <= 0x73);
    c = (KIND(to) == TK_REG && toReg->key >= 0x54 && toReg->key <= 0x73);
    if (a != c)
        return 0;
    for (; p != NEXT(end); p = NEXT(p)) {
        int hit;
        if (!ISINS(p))
            continue;
        hit = 0;
        for (l = DST(p); l; l = NEXT(l)) {
            if (ItfPartialInterf(l, from)) {
                SYM* q;
                if (KIND(l) == TK_REGSET)
                    return 0;
                for (q = RegSym[toBase].base; (LTY(l) & 0xfff) * 8 != q->size || (l->u.reg.reg->offset / 8) * 8 != q->offset; ) {
                    q = q->equivNext;
                    if (q == 0)
                        return 0;
                }
                if (PogoMdCanSubstitute(p, to, l) == 0)
                    return 0;
                if (base5)
                    return 0;
                hit = 1;
                *sawSub = 1;
                rr->count++;
            }
        }
        for (l = SRC(p); l; l = NEXT(l)) {
            if (ItfPartialInterf(l, from)) {
                SYM* q;
                if (KIND(l) == TK_REGSET)
                    return 0;
                for (q = RegSym[toBase].base; (LTY(l) & 0xfff) * 8 != q->size || (l->u.reg.reg->offset / 8) * 8 != q->offset; ) {
                    q = q->equivNext;
                    if (q == 0)
                        return 0;
                }
                if (PogoMdCanSubstitute(p, to, l) == 0)
                    return 0;
                hit = 1;
                rr->count++;
            }
        }
        if (hit && PogoSbTupQuerySideEffect(p) != 0)
            return 0;
    }
    return 1;
}

// 10cb7e00  copy elimination over the whole function: coalesce `x = y` into the instruction defining y (backward
// pass), then forward-propagate remaining copies (second pass); regs: f eax
void __fastcall PogoSbCopyElimination(FUNC* f)
{
    SBV* defs = SbvCreateInl(8);
    SBV* uses = SbvCreateInl(8);
    SBV* kills = SbvCreateInl(8);
    SBV* live = SbvCreateInl(8);
    GOPTLIST* copies = 0;       // records {copy tuple, [4] (unused), src base reg, dst base reg}; data of each node
    BLOCK* b;
    TUPLE* t;
    GOPTLIST* c;
    GOPTLIST* cn;

    // pass 1, backward: a later copy `x = y` is removed when the instruction defining y can define x instead
    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next) {
        SbvCopy(BLK_LIVEOUT(b), live);
        for (t = b->end->u.ins.prev; t != b->first; t = PREV(t)) {
            if (!ISINS(t))
                continue;
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            PogoSbInstrEffect(t, defs, uses, kills);
            SbvMinus(defs, live);
            SbvMinus(kills, live);
            for (c = copies; c; c = cn) {
                unsigned* rec = (unsigned*)c->data;
                SYM* ysym = &RegSym[rec[2]];
                SYM* xsym = &RegSym[rec[3]];
                TUPLE* cp = (TUPLE*)rec[0];
                int drop = 0;
                cn = c->next;
                if (PogoSbAnyECMembersSet(uses, xsym) != 0 || PogoSbAnyECMembersSet(kills, xsym) != 0)
                    drop = 1;
                else if (PogoSbAnyECMembersSet(defs, ysym) != 0) {
                    // t defines y: rewrite its destination to x and delete the copy
                    PSBP_REWRITE rw;
                    int sawSub;
                    rw.start = NEXT(t);
                    rw.end = cp->u.ins.prev;
                    rw.srcInstr = DST(cp);
                    rw.srcLeaf = SRC(cp);
                    if (PogoSbAnyECMembersSet(live, xsym) == 0 && PogoSbRewriteLegal(&rw, &sawSub) != 0 &&
                        PogoSbDefinesByteRegister(t) == 0) {
                        PogoSbRewriteTupleRange(&rw, 0);
                        PREV(cp)->u.h.next = NEXT(cp);
                        NEXT(cp)->u.ins.prev = PREV(cp);
                        TupFree(cp);
                    }
                    drop = 1;
                } else if (PogoSbAnyECMembersSet(defs, xsym) != 0 && PogoMdCantSubstituteOpcode(OPC(t)) == 0)
                    drop = 1;
                else if (PogoSbAnyECMembersSet(live, xsym) != 0 && PogoSbAnyECMembersSet(uses, ysym) != 0)
                    drop = 1;
                if (drop)
                    copies = GoptListRemove(copies, rec);
            }
            if (ISMOVOP(OPC(t)) && KIND(DST(t)) == TK_REG && KIND(SRC(t)) == TK_REG) {
                unsigned srcKey = LREG(SRC(t))->base->key;
                SYM* dstBase = LREG(DST(t))->base;
                unsigned dstKey = dstBase->key;
                if (PogoSbAnyECMembersSet(defs, dstBase) == 0 && PogoSbAnyECMembersSet(uses, dstBase) == 0 &&
                    PogoSbAnyECMembersSet(live, dstBase) == 0) {
                    unsigned* rec = (unsigned*)getmem(7, 0x10);
                    rec[0] = (unsigned)t;
                    rec[2] = srcKey;
                    rec[3] = dstKey;
                    GOPT_LIST_PUSH(copies, rec);
                }
            }
            for (c = (GOPTLIST*)0, cn = (GOPTLIST*)SRC(t); cn; cn = (GOPTLIST*)NEXT((TUPLE*)cn)) {
                TUPLE* l = (TUPLE*)cn;
                if (KIND(l) == TK_REG) {
                    SYM* base = LREG(l)->base;
                    unsigned lastUse = (PogoSbAnyECMembersSet(live, base) == 0);
                    if (lastUse && PogoSbAnyECMembersSet(uses, base) != 0) {
                        TUPLE* o;
                        for (o = NEXT(l); o; o = NEXT(o))
                            if (KIND(o) == TK_REG && LREG(o)->base == base) {
                                lastUse = 0;
                                break;
                            }
                    } else
                        lastUse = 0;
                    LFL2(l) = (LFL2(l) & ~0x10) | (lastUse << 4);
                }
            }
            SbvOr(uses, live);
        }
        if (copies != 0) {
            GOPTLIST* last = copies;
            while (last->next)
                last = last->next;
            last->next = GoptListNextAvail;
            GoptListNextAvail = copies;
            copies = 0;
        }
    }
    // pass 2, forward: propagate `x = y` into later uses of x while neither is redefined
    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next) {
        SbvCopy(BLK_LIVEOUT(b), live);
        for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
            int stop = 0;
            TUPLE* l;
            if (!ISINS(t))
                continue;
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            PogoSbInstrEffect(t, defs, uses, kills);
            if (OPC(t) != 0x294 && OPC(t) != 0x244 && !(OPC(t) >= 0xb9 && OPC(t) <= 0xba)) {
                for (l = SRC(t); l; ) {
                    TUPLE* nx = NEXT(l);
                    if (KIND(l) == TK_REG && ((LFL2(l) & 0x10) != 0 ||
                        (ISMOVOP(OPC(t)) && KIND(DST(t)) == TK_REG && KIND(SRC(t)) == TK_REG))) {
                        unsigned key = LREG(l)->base->key;
                        if (PogoSbAnyECMembersSet(kills, LREG(l)) != 0) {
                            for (c = copies; c; c = c->next) {
                                unsigned* rec = (unsigned*)c->data;
                                if (rec[3] == key) {
                                    PSBP_REWRITE rw;
                                    TUPLE* cp = (TUPLE*)rec[0];
                                    int sawSub;
                                    TUPLE* nl;
                                    rw.start = NEXT(cp);
                                    rw.end = t;
                                    rw.srcInstr = DST(cp);
                                    rw.srcLeaf = SRC(cp);
                                    nl = TupAlloc(TK_REG);
                                    OPC(nl) = 0x279;
                                    LTY(nl) = 0x1004;
                                    nl->u.reg.sym = &RegSym[rec[2]];
                                    nl->u.reg.reg = &RegSym[rec[2]];
                                    if (PogoSbRewriteLegal(&rw, &sawSub) == 0)
                                        TupFree(nl);
                                    else {
                                        PogoSbRewriteTupleRange(&rw, 0);
                                        TupRemove(cp);
                                        copies = GoptListRemove(copies, rec);
                                    }
                                    break;
                                }
                            }
                        }
                    }
                    l = nx;
                }
            }
            if (!stop && ISMOVOP(OPC(t)) && KIND(DST(t)) == TK_REG && KIND(SRC(t)) == TK_REG) {
                TUPLE* l2;
                int wide = 0;
                for (l2 = DST(t); l2; l2 = NEXT(l2))
                    if (KIND(l2) == TK_REG && l2->u.reg.reg->size == 8) {
                        wide = 1;
                        break;
                    }
                if (!wide) {
                    unsigned dstKey = LREG(DST(t))->base->key;
                    unsigned srcKey = LREG(SRC(t))->base->key;
                    if (PogoSbAnyECMembersSet(defs, LREG(SRC(t))->base) == 0 &&
                        PogoSbNonOverlapECMembersSet(defs, LREG(DST(t))->base) == 0) {
                        unsigned* rec = (unsigned*)getmem(7, 0x10);
                        rec[0] = (unsigned)t;
                        rec[1] = (unsigned)SRC(t);
                        rec[2] = dstKey;
                        rec[3] = srcKey;
                        GOPT_LIST_PUSH(copies, rec);
                    }
                }
            }
            // a def of x or y ends the propagation of copies involving them
            for (l = SRC(t); l; l = NEXT(l)) {
                if (KIND(l) == TK_REG && (LFL2(l) & 0x10) != 0) {
                    SYM* m;
                    for (m = LREG(l)->base; m; m = m->equivNext)
                        SbvClrBitInl(live, m->key);
                }
            }
            SbvMinus(kills, live);
            SbvOr(defs, live);
            for (c = copies; c; c = cn) {
                unsigned* rec = (unsigned*)c->data;
                cn = c->next;
                if (PogoSbAnyECMembersSet(defs, &RegSym[rec[2]]) != 0 || PogoSbAnyECMembersSet(kills, &RegSym[rec[3]]) != 0 ||
                    PogoSbAnyECMembersSet(kills, &RegSym[rec[2]]) != 0)
                    copies = GoptListRemove(copies, rec);
            }
        }
        if (copies != 0) {
            GOPTLIST* last = copies;
            while (last->next)
                last = last->next;
            last->next = GoptListNextAvail;
            GoptListNextAvail = copies;
            copies = 0;
        }
    }
    SbvFreeInl(defs);
    SbvFreeInl(uses);
    SbvFreeInl(kills);
    SbvFreeInl(live);
}

// 10cb8da0  dead store elimination from the liveness sets, iterated to a fixed point; regs: f eax
void __fastcall PogoSbDeadStores(FUNC* f)
{
    SBV* defs;
    SBV* uses;
    SBV* kills;
    SBV* tmp;
    SBV* live;
    BLOCK* b;
    int changed;

    PogoSbEHStateSym = GEH_rec;
    if (f->localFrameReg == &LocalFrameRegSym || (AT32(Module, 0x44c) & 0x800000) != 0)
        FPogoSbMakeStackAdjust = 1;
    else
        FPogoSbMakeStackAdjust = 0;
    defs = SbvCreateInl(8);
    uses = SbvCreateInl(8);
    kills = SbvCreateInl(8);
    tmp = SbvCreateInl(8);
    live = SbvCreateInl(8);
    do {
        changed = 0;
        for (b = (BLOCK*)f->fg->g.post_first; b != 0; b = (BLOCK*)b->n.post_next) {
            TUPLE* t;
            TUPLE* nx;
            GREDGE* e;

            SbvCopy(BLK_LIVEOUT(b), live);
            e = b->n.succs;
            if (e != 0) {
                SbvCopy(BLK_LIVEIN((BLOCK*)e->dst), BLK_LIVEOUT(b));
                for (e = e->next_succ; e; e = e->next_succ)
                    SbvOr(BLK_LIVEIN((BLOCK*)e->dst), BLK_LIVEOUT(b));
            }
            for (t = b->end->u.ins.prev; t != b->first; t = nx) {
                nx = PREV(t);
                if (!ISINS(t))
                    continue;
                if (PogoSbInstrEffect(t, defs, uses, kills) != 0) {
                    int calleeSaved = 0;
                    unsigned n;
                    SBVITER it;
                    int isLive = 0;
                    SBV_FOR(defs, it, n) {
                        if (SbvTestBitCInl(live, n)) {
                            isLive = 1;
                            break;
                        }
                        if (n < 0x200 && (RegAttrib[n] & 1) != 0)
                            calleeSaved = 1;
                    }
                    if (!isLive && PogoMdSbDontMoveOpcode(OPC(t)) == 0) {
                        SBV_FOR(kills, it, n) {
                            if (n < 0x200 && (RegAttrib[n] & 1) != 0) {
                                calleeSaved = 1;
                                break;
                            }
                        }
                        if (calleeSaved)
                            FPogoSbRecomputeCallees = 1;
                        PogoSbRemove(t);
                        continue;
                    }
                }
                {
                    TUPLE* l;
                    for (l = DST(t); l; l = NEXT(l)) {
                        if (KIND(l) == TK_REG && LREG(l)->kind == 1)
                            LFL2(l) = (LFL2(l) & ~0x10) | ((PogoSbAnyECMembersSet(live, LREG(l)) == 0) << 4);
                    }
                    SbvMinus(defs, live);
                    SbvMinus(kills, live);
                    for (l = SRC(t); l; l = NEXT(l)) {
                        if (KIND(l) == TK_REG) {
                            SYM* base;
                            LFL2(l) &= ~0x10;
                            base = LREG(l)->base;
                            if (PogoSbAnyECMembersSet(defs, base) == 0 && PogoSbAnyECMembersSet(live, base) != 0 &&
                                PogoSbAnyECMembersSet(kills, base) == 0) {
                                TUPLE* o;
                                for (o = NEXT(l); o; o = NEXT(o))
                                    if (KIND(o) == TK_REG && LREG(o)->base == base)
                                        goto notlast;
                                LFL2(l) |= 0x10;
                            }
                        }
notlast:                ;
                    }
                    SbvOr(uses, live);
                }
            }
            {
                // did the live-in of the block change?
                SBVNODE* a = live->head;
                SBVNODE* c2 = BLK_LIVEIN(b)->head;
                for (; c2 != 0; c2 = c2->next) {
                    if (a == 0 || a->base != c2->base || a->bits != c2->bits)
                        goto differs;
                    a = a->next;
                }
                if (a != 0) {
differs:
                    SbvCopy(live, BLK_LIVEIN(b));
                    changed = 1;
                }
            }
        }
    } while (changed);
    SbvFreeInl(defs);
    SbvFreeInl(kills);
    SbvFreeInl(uses);
    SbvFreeInl(tmp);
    SbvFreeInl(live);
}

// 10cb94d0  delete a dead instruction (an `add/sub esp, n` becomes OPSPADJUST when stack adjusts must stay); regs: t esi
void __fastcall PogoSbRemove(TUPLE* t)
{
    if (FPogoSbMakeStackAdjust != 0 && (OPC(t) == 0x2d || OPC(t) == 0x32) && KIND(DST(t)) == TK_REG) {
        TUPLE* s0 = SRC(t);
        if (LREG(s0)->key == 5) {
            if (OPC(t) == 0x32) {
                TUPLE* c = NEXT(s0);
                i64 v = c->u.icon.value;
                c->u.icon.value = -v;
            }
            OPC(t) = 0x2bd;
            return;
        }
    }
    if (SdsuIsValid != 0)
        PogoTupChangeSDSUtoSDMU(t);
    PREV(t)->u.h.next = NEXT(t);
    NEXT(t)->u.ins.prev = PREV(t);
    TupFree(t);
}

// 10cb9550  iterate the liveness equations over the loop starting at block b; regs: f ecx, b stack
BLOCK* __fastcall PogoSbIterateLiveness(FUNC* f, BLOCK* b)
{
    BLOCK* top = b;
    BLOCK* low = b;
    BLOCK* cur = b;
    GREDGE* e;
    SBV* tmp;
    int changed;

    for (;;) {
        for (e = cur->n.succs; e; e = e->next_succ) {
            BLOCK* s = (BLOCK*)e->dst;
            if ((BLK_FLAGS(s) & BLK_VISITED) == 0 && s->number < top->number) {
                top = s;
                low = s;
            }
        }
        if (cur == top)
            break;
        cur = (BLOCK*)cur->n.post_next;
    }
    tmp = SbvCreateInl(8);
    do {
        BLOCK* stop = (BLOCK*)top->n.post_next;
        changed = 0;
        cur = b;
        if (b == stop)
            break;
        do {
            e = cur->n.succs;
            BLK_FLAGS(cur) |= BLK_VISITED;
            if (e != 0) {
                SbvCopy(BLK_LIVEIN((BLOCK*)e->dst), BLK_LIVEOUT(cur));
                for (e = e->next_succ; e; e = e->next_succ)
                    SbvOr(BLK_LIVEIN((BLOCK*)e->dst), BLK_LIVEOUT(cur));
            }
            SbvCopy(BLK_LIVEOUT(cur), tmp);
            PogoSbBlockLiveness(cur, tmp);
            {
                SBVNODE* a = tmp->head;
                SBVNODE* c2 = BLK_LIVEIN(cur)->head;
                for (; c2 != 0; c2 = c2->next) {
                    if (a == 0 || c2->base != a->base || c2->bits != a->bits)
                        goto differs;
                    a = a->next;
                }
                if (a != 0) {
differs:
                    SbvCopy(tmp, BLK_LIVEIN(cur));
                    changed = 1;
                }
            }
            cur = (BLOCK*)cur->n.post_next;
        } while (cur != stop);
        top = low;
    } while (changed);
    SbvFreeInl(tmp);
    return top;
}

// 10cb96f0  block-level liveness of registers and symbols for the whole function; regs: f esi, others stack
void __fastcall PogoSbCalculateLiveness(FUNC* f, int regsLive, int deadStores)
{
    BLOCK* b;
    SBV* exit;
    SBV* ret;
    unsigned n;
    SBVITER it;
    int i;
    unsigned lastNum;

    if (PostStackPack != 0)
        StkGenPseudoStackSyms();
    GrInitDFOWalk(&f->fg->g);
    FgNumberBlocksDFO(f);
    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next) {
        BLK_LIVEIN(b) = SbvCreateInl(8);
        BLK_LIVEOUT(b) = SbvCreateInl(8);
    }
    exit = SbvCreateInl(8);
    if (regsLive != 0) {
        // the callee-saved registers are live at the exit
        for (i = 1; i < 9; i++) {
            if ((RegAttrib[i] & 3) == 1) {
                SYM* m;
                for (m = &RegSym[i]; m; m = m->equivNext)
                    SbvSetBitInl(m->key, exit);
            }
        }
    }
    SbvSetBitInl(5, exit);          // esp
    SbvSetBitInl(13, exit);
    if (regsLive == 0) {
        f->paramFrameReg = &RegSym[5];
        f->localFrameReg = &RegSym[5];
    }
    ret = PogoMdGetReturnRegs((SYM*)f->entry);
    SBV_FOR(ret, it, n) {
        SYM* m;
        for (m = &RegSym[n]; m; m = m->equivNext)
            SbvSetBitInl(m->key, exit);
    }
    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next)
        if (b->n.succs == 0)
            SbvOr(exit, BLK_LIVEOUT(b));
    SbvFreeInl(exit);
    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next)
        BLK_FLAGS(b) &= ~BLK_VISITED;
    b = (BLOCK*)f->fg->g.post_first;
    for (;;) {
        GREDGE* e;
        if (b == 0) {
            if (deadStores != 0)
                PogoSbDeadStores(f);
            lastNum = 0;
            for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next)
                b->number = lastNum++;
            if (lastNum > 0x7ffffffe) {
                MultiByteToWideChar(65001, 0, (const char*)f->entry->name, -1, Tmp_wbufname, 0x1020);
                fatal(0x35, Tmp_wbufname);
            }
            FgBlockCount = lastNum;
            return;
        }
        for (e = b->n.succs; e; e = e->next_succ) {
            if ((BLK_FLAGS((BLOCK*)e->dst) & BLK_VISITED) == 0) {
                b = PogoSbIterateLiveness(f, (BLOCK*)e->dst);
                goto advance;
            }
        }
        e = b->n.succs;
        if (e != 0) {
            SbvCopy(BLK_LIVEIN((BLOCK*)e->dst), BLK_LIVEOUT(b));
            for (e = e->next_succ; e; e = e->next_succ)
                SbvOr(BLK_LIVEIN((BLOCK*)e->dst), BLK_LIVEOUT(b));
        }
        SbvCopy(BLK_LIVEOUT(b), BLK_LIVEIN(b));
        PogoSbBlockLiveness(b, BLK_LIVEIN(b));
        BLK_FLAGS(b) |= BLK_VISITED;
advance:
        b = (BLOCK*)b->n.post_next;
    }
}

// 10cb9b60  transfer function of one block: walk it backward from the live-out set in `live`; regs: b esi
void __fastcall PogoSbBlockLiveness(BLOCK* b, SBV* live)
{
    SBV* defs = SbvCreateInl(8);
    SBV* uses = SbvCreateInl(8);
    SBV* kills = SbvCreateInl(8);
    TUPLE* t;

    for (t = b->end->u.ins.prev; t != b->first; t = PREV(t)) {
        if (!ISINS(t))
            continue;
        PogoSbInstrEffect(t, defs, uses, kills);
        SbvMinus(defs, live);
        SbvMinus(kills, live);
        SbvOr(uses, live);
    }
    SbvFreeHInl(defs);
    SbvFreeHInl(uses);
    SbvFreeHInl(kills);
}

// 10cb9c90  free the live sets of every block; regs: f eax (callers read g.first without a null test)
void __fastcall PogoSbFreeLiveness(FUNC* f)
{
    BLOCK* b;
    for (b = FIRSTBLK(f); b; b = (BLOCK*)b->n.next) {
        if (BLK_LIVEIN(b) != 0)
            SbvFreeHInl(BLK_LIVEIN(b));
        if (BLK_LIVEOUT(b) != 0)
            SbvFreeHInl(BLK_LIVEOUT(b));
    }
}


// 10cb9cf0  registers and symbols an instruction defines (defs), uses (uses) and clobbers (kills); returns 1 when it
// has no side effects beyond register/symbol defs; regs: t esi
// a symbol the instruction reads: it and the members it partially overlaps
static __forceinline void PogoSbSymUseEffect(SYM* s, SBV* uses)
{
    PogoSbSetAllCompleteOverlap(uses, s);
    PogoSbSetAllStrictPartialOverlap(uses, s);
    if ((unsigned char)(s->kind - 3) < 3)
        PogoMdAddStackRefReg(uses, s);
}
int __fastcall PogoSbInstrEffect(TUPLE* t, SBV* defs, SBV* uses, SBV* kills)
{
    int ok = (PogoSbTupQuerySideEffect(t) == 0);
    TUPLE* l;
    unsigned n;
    SBVITER it;

    SbvFreeList(defs);
    SbvFreeList(uses);
    SbvFreeList(kills);
    for (l = DST(t); l; l = NEXT(l)) {
        switch (KIND(l)) {
        case TK_REG:
            if (l->u.reg.reg != &DummyGlobreg) {
                PogoSbSetAllCompleteOverlap(defs, l->u.reg.reg);
                break;
            }
        case TK_SYM: {
            SYM* s = l->u.reg.sym;
            if (s->kind == 7 || s->kind == 8 || s->base == PogoSbEHStateSym)
                ok = 0;
            else
                PogoSbSymDefEffect(s, defs, kills);
            break;
        }
        case TK_INDIR:
        case TK_EA:
            ok = 0;
            break;
        case TK_REGSET:
            SBV_FOR((SBV*)l->u.set.value, it, n)
                PogoSbSetAllPartialOverlap(kills, &RegSym[n]);
            break;
        }
    }
    for (l = SRC(t); l; l = NEXT(l)) {
        unsigned k = KIND(l);
        if (k - 1 >= 0xc)
            continue;
        switch (k) {
        case TK_REG:
            if (l->u.reg.reg != &DummyGlobreg) {
                PogoSbSetAllCompleteOverlap(uses, l->u.reg.reg);
                break;
            }
        case TK_SYM: {
            SYM* s = l->u.reg.sym;
            if (s->kind != 7 && s->kind != 8 && s->base != PogoSbEHStateSym)
                PogoSbSymUseEffect(s, uses);
            break;
        }
        case TK_INDIR:
        case TK_SYMSET: {
            unsigned pas = (k == TK_INDIR) ? l->u.mem.pas : l->u.set.value;
            PASNODE* nd;
            PASNODE* outer = 0;
            if (pas >= NextPasIndex)
                pas = PASMap[pas - NextPasIndex].pas;
            nd = PointsAtSets[pas];
            while (nd != 0) {
                SYM* s = (SYM*)ATP(nd, 4);
                PASNODE* cur = nd;
                if (s->kind == 0xc) {
                    cur = (PASNODE*)s->pasList;
                    outer = nd;
                    if (cur == 0) {
                        nd = (PASNODE*)ATP(nd, 0);
                        continue;
                    }
                    s = (SYM*)ATP(cur, 4);
                }
                if (s->kind != 7 && s->kind != 8 && s->base != PogoSbEHStateSym)
                    PogoSbSymUseEffect(s, uses);
                nd = (PASNODE*)ATP(cur, 0);
                if (nd == 0 && outer != 0) {
                    nd = (PASNODE*)ATP(outer, 0);
                    outer = 0;
                }
            }
            break;
        }
        case TK_REGSET:
            SbvOr((SBV*)l->u.set.value, uses);
            break;
        }
    }
    if (PogoFromSplitting == 0)
        ok &= PogoMdInstrIdiom(t, defs, kills, 0);
    return ok;
}

// 10cba010  which callee-saved registers the function really uses; drop the unused push/pop pairs; regs: f eax
void __fastcall PogoSbComputeCalleesUsed(FUNC* f)
{
    TUPLE* pushes[9] = {0};
    union { TUPLE* p[9]; __int64 a; } pops = {0};
    SBV* tmp;
    TUPLE* t;
    unsigned i;

    EbxModified = 0; CalleeUsedEbp = 0; CalleeUsedEsi = 0; CalleeUsedEdi = 0;
    tmp = SbvCreateInl(8);
    for (t = FIRSTBLK(f)->first; t; t = NEXT(t)) {
        TUPLE* l;
        if (!ISINS(t))
            continue;
        if (OPC(t) == 0xba || (OPC(t) == 0x244 && KIND(SRC(t)) == TK_REG)) {
            pushes[LREG(SRC(t))->base->key] = t;
        } else if (OPC(t) == 0xb9 || (OPC(t) == 0x244 && KIND(DST(t)) == TK_REG)) {
            pops.p[LREG(DST(t))->base->key] = t;
        } else {
            for (l = DST(t); l; l = NEXT(l)) {
                if (KIND(l) == TK_REG) {
                    SYM* base = LREG(l)->base;
                    if ((RegAttrib[base->key] & 2) == 0) {
                        RegUsed[base->key] = 1;
                        continue;
                    }
                }
                if (KIND(l) == TK_REGSET)
                    SbvOr((SBV*)l->u.set.value, tmp);
            }
        }
    }
    for (i = 1; i <= 8; i++) {
        if ((RegAttrib[i] & 3) == 1) {
            if (SbvTestBitInl(tmp, i)) {
                RegUsed[i] = 1;
                continue;
            }
            if (RegUsed[i] == 0 && pushes[i] != 0) {
                TUPLE* p = pushes[i];
                PREV(p)->u.h.next = NEXT(p);
                NEXT(p)->u.ins.prev = PREV(p);
                TupFree(p);
                p = pops.p[i];
                PREV(p)->u.h.next = NEXT(p);
                NEXT(p)->u.ins.prev = PREV(p);
                TupFree(p);
            }
        }
    }
    SbvFreeInl(tmp);
}

// 10cba290  does the instruction define a byte register; regs: t eax
int __fastcall PogoSbDefinesByteRegister(TUPLE* t)
{
    TUPLE* l;
    for (l = DST(t); l; l = NEXT(l))
        if (KIND(l) == TK_REG && l->u.reg.reg->size == 8)
            return 1;
    return 0;
}

// 10cba2c0  is any member of the register/symbol's equivalence class set in bv; regs: s eax
int __fastcall PogoSbAnyECMembersSet(SBV* bv, SYM* s)
{
    SYM* m;
    int pack, add;
    if (s->kind == 1) {
        add = 0;
        pack = 0;
    } else {
        pack = PostStackPack;
        add = 0x200;
    }
    for (m = s->base; m; m = m->equivNext) {
        SYM* k = pack ? (SYM*)AT32(m, 0x34) : m;
        if (SbvTestBitInl(bv, (unsigned)k->key + add))
            return 1;
    }
    return 0;
}

// 10cba350  as above, for the symbol itself and the members that overlap it; regs: s edi
int __fastcall PogoSbPartialOverlapECMembersSet(SBV* bv, SYM* s)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext) {
        if (!EC_PARTIAL(s, m))
            continue;
        if (SBV_TEST(s, m, bv))
            return 1;
    }
    return 0;
}

// 10cba410  the members other than s that overlap it; regs: s edi
int __fastcall PogoSbAnyOverlapECMembersSet(SBV* bv, SYM* s)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext) {
        if (m == s || !EC_PARTIAL(s, m))
            continue;
        if (SBV_TEST(s, m, bv))
            return 1;
    }
    return 0;
}

// 10cba4d0  the members that do not lie inside s (or have size 0); regs: s edi
int __fastcall PogoSbNonOverlapECMembersSet(SBV* bv, SYM* s)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext) {
        if (m->size != 0 && s->offset <= m->offset && m->offset + m->size <= s->size + s->offset)
            continue;
        if (SBV_TEST(s, m, bv))
            return 1;
    }
    return 0;
}

// 10cba580  set the bits of s and the members overlapping it; regs: s stack
void __fastcall PogoSbSetAllPartialOverlap(SBV* bv, SYM* s)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext) {
        if (!EC_PARTIAL(s, m))
            continue;
        SbvSetBitAllocInl(POGOSBBIT(s, m), bv);
    }
}

// 10cba650  clear the same bits; regs: bv eax, s ebx
void __fastcall PogoSbClearAllPartialOverlap(SBV* bv, SYM* s)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext) {
        if (!EC_PARTIAL(s, m))
            continue;
        SBV_CLR(bv, POGOSBBIT(s, m));
    }
}

// 10cba700  set the members that overlap s without one containing the other; regs: s stack
void __fastcall PogoSbSetAllStrictPartialOverlap(SBV* bv, SYM* s)
{
    SYM* m;
    int pack;
    int extra;
    if (s->kind == 1) { pack = 0; extra = 0; }
    else { extra = 0x200; pack = PostStackPack; }
    for (m = s->base; m; m = m->equivNext) {
        int mo, mend, so, send;
        if (m == s)
            continue;
        mo = m->offset;
        mend = m->size + mo;
        so = s->offset;
        if (so >= mend)
            continue;
        send = so + s->size;
        if (mo >= send)
            continue;
        if (m->size != 0 && !(so > mo || send < mend))
            continue;
        if (s->size != 0 && !(mo > so || mend < send))
            continue;
        {
            SYM* k = pack ? (SYM*)AT32(m, 0x34) : m;
            SbvSetBitGInl(k->key + extra, bv);
        }
    }
}

// 10cba7c0  set the members lying completely inside s; regs: bv ecx stack, s ebx
void __fastcall PogoSbSetAllCompleteOverlap(SBV* bv, SYM* s)
{
    SYM* m;
    int pack;
    int extra;
    if (s->kind == 1) { pack = 0; extra = 0; }
    else { extra = 0x200; pack = PostStackPack; }
    for (m = s->base; m; m = m->equivNext) {
        if (m->size == 0 || s->offset > m->offset || s->size + s->offset < m->offset + m->size)
            continue;
        {
            SYM* k = pack ? (SYM*)AT32(m, 0x34) : m;
            SbvSetBitGInl(k->key + extra, bv);
        }
    }
}

// 10cba850  clear them; regs: bv eax stack, s edi
void __fastcall PogoSbClearAllCompleteOverlap(SBV* bv, SYM* s)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext) {
        if (!EC_COMPLETE(s, m))
            continue;
        SbvClrBit(bv, POGOSBBIT(s, m));
    }
}

// 10cba8c0  find the single-entry single-exit regions: returns the list; regs: f ecx (PogoSbDefPush pushes it)
POGOSESEREGION* __fastcall PogoSbFindSESE(FUNC* f)
{
    BLOCK* b = FIRSTBLK(f);
    POGOSESEREGION* first = 0;
    POGOSESEREGION* last = 0;

    while (b != 0) {
        GREDGE* e;
        BLOCK* hi;
        BLOCK* scan;
        int multi;
        int seen = 0;
        int n = b->number;

        if (b->n.preds == 0)
            continue;
        for (e = b->n.preds; e; e = e->next_pred) {
            if (((BLOCK*)e->src)->number >= n)
                continue;
            if (seen)
                goto nextb;
            seen = 1;
        }
        if (!seen)
            continue;
        hi = b;
        scan = b;
        e = b->n.preds;
        if (e == 0 || e->next_pred != 0) {
            multi = 1;
            for (; e; e = e->next_pred) {
                BLOCK* p = (BLOCK*)e->src;
                if (p->number > hi->number)
                    hi = p;
            }
        } else
            multi = 0;
        for (;;) {
            for (e = scan->n.succs; e; e = e->next_succ) {
                BLOCK* s = (BLOCK*)e->dst;
                if (s->number < n)
                    goto bad;
                if (s->number > hi->number && (scan != hi || (BLOCK*)scan->n.next != s))
                    hi = s;
            }
            if (scan != b) {
                for (e = scan->n.preds; e; e = e->next_pred) {
                    BLOCK* p = (BLOCK*)e->src;
                    if (p->number < n)
                        goto bad;
                    if (p->number > hi->number)
                        hi = p;
                }
            }
            goto converge;
bad:
            scan = 0;
converge:
            if (scan == hi) {
                int other = 0;
                for (e = hi->n.succs; e; e = e->next_succ) {
                    if ((BLOCK*)e->dst == b)
                        continue;
                    if (other)
                        goto advance;
                    other = 1;
                }
                if (other && (!multi || b != hi))
                    goto found;
advance:
                hi = (BLOCK*)hi->n.next;
                if (hi != 0)
                    goto nextscan;
found:
                if (scan == 0 || hi == 0)
                    goto nextb;
                if (multi) {
                    e = b->n.preds;
                    if (e != 0) {
                        do {
                            scan = (BLOCK*)e->src;
                            if (scan == hi)
                                break;
                            e = e->next_pred;
                        } while (e != 0);
                    }
                    multi = (scan == hi);
                }
                if (b != hi) {
                    POGOSESEREGION* r = (POGOSESEREGION*)getmem(7, 0x14);
                    r->flags = (r->flags & ~1u) | (unsigned)multi | 2;
                    r->entry = b;
                    r->exit = hi;
                    if (first != 0) {
                        last->next = r;
                        last = r;
                    } else {
                        last = r;
                        first = r;
                    }
                }
                goto nextb;
            }
nextscan:
            if (scan == 0)
                goto nextb;
            scan = (BLOCK*)scan->n.next;
        }
nextb:  ;
    }
    return first;
}

// 10cbaab0  does the tuple have a side effect (calls, asm, stores through pointers); regs: t eax
int __fastcall PogoSbTupQuerySideEffect(TUPLE* t)
{
    TUPLE* l;

    if (KIND(t) == TK_CALL) {
        if (t->u.call.f30 != 0 || (t->u.call.callflags & 0x20) != 0)
            return 1;
        return TupQueryCallSideEffect(t) != 0;
    }
    if (KIND(t) != TK_TUPLIST)
        return TupQuerySideEffectHelper(t, 0);
    if (OPC(t) == 0x2ce)
        return 1;
    for (l = t->u.tl.list; l; l = NEXT(l)) {
        if (KIND(t) == TK_CALL) {
            if (TupQueryCallSideEffect(l) != 0)
                break;
        } else if (TupQuerySideEffectHelper(l, 1) != 0)
            break;
    }
    return l != 0;
}

// 10cbab30  drop the dead extra destinations (register class 1..4 results that are never read); regs: f eax
void __fastcall PogoSbRemoveDummyDests(FUNC* f)
{
    TUPLE* t;

    for (t = FIRSTBLK(f)->first; t; t = NEXT(t)) {
        int remaining;
        TUPLE* l;
        TUPLE* nx;

        if (!ISINS(t))
            continue;
        if (*(volatile unsigned short*)&t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if ((unsigned)OPC(t) > 0 && OPC(t) < 0x273)
            remaining = (int)(unsigned char)Opcode_numdsts[OPC(t)];
        else
            remaining = 100;
        remaining--;
        for (l = DST(t); l; l = nx) {
            nx = NEXT(l);
            if (!(KIND(l) == TK_REG && LREG(l)->kind == 1 && ((1 << (RegSym[LREG(l)->key].ty >> 12)) & 0x1e) != 0))
                continue;
            if (remaining != 0) {
                remaining--;
                continue;
            }
            if (l->u.reg.sym->def != 0) {
                if (l->u.reg.sym->base->equivNext == 0)
                    l->u.reg.sym->def = 0;
                else
                    SymSetSyDef(l->u.reg.sym, 0);
            }
            TupRemoveDst(t, l);
        }
    }
}
