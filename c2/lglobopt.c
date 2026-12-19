// c2.dll lglobopt.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\lglobopt.obj, source P2\lglobopt.c): the late global
// optimizer, run after register-level lowering: SSA clean-up passes, then a value-table driven dead code
// elimination (LgoDeadCode marks what is needed from the side-effecting instructions backwards, LgoDelete
// removes the rest) and the high-bits-zero tracking that picks movzx versus plain mov (LgoTrackHiZero).
// First draft from the Ghidra decompile; functions in original address order.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"lglobopt.c"

/* ---- il.h: tuple access shorthands ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TYP(t)      ((t)->u.h.type)
#define LEAF_SYM(l) ((l)->u.reg.sym)
#define LEAF_REG(l) ((l)->u.reg.reg)
#define IS_SYMLEAF(l) ((1u << K(l)) & 6)                    // (1 << kind) & 6 (kinds 1, 2)
#define LEAF_VN(l)  ((unsigned)((l)->u.leaf.f0c)) // LEAFHDR+0x0c: value-number id << 2 | 2 flag bits (set by the value-table builder); unsigned shift in c2
#define LEAF_KINDBIT(l) (1u << K(l))
#define LGO_REFKINDS 0x66                       // leaf kinds 1, 2, 5, 6: registers, symbols, EA, INDIR
#define TUP_MARK(t) (*(u8*)((char*)(t) + 0x1c)) // INSTRHDR.seqno low byte: "deleted" mark of the late global optimizer
#define SYM_FL40(s) (*(u8*)((char*)(s) + 0x40)) // SYM +0x40 byte (bit 4 under _NoCodeGenPass: tracked symbol) [I]

/* ---- c2.h: late-global-optimizer state ---- */
// modules.h declares ValTable as struct tagVALTABLEENTRY** (lvalue.obj); it is an array of 12-byte VTENT entries
// (VtInit: getmem(0xc, (ssaDefOrdinal*3+3)*4)), indexed by value number
#define VT ((VTENT*)ValTable)

/* ---- other modules' functions called here ---- */

/* TupInsertAfter (tuple.obj) as LTCG inlined it into lglobopt.obj (10cca244, 10cca936). */
__forceinline static void LgoInsertAfterInl(TUPLE* a, TUPLE* b)
{
    b->u.h.next = a->u.h.next;
    a->u.h.next = b;
    b->u.ins.prev = a;
    b->u.h.next->u.ins.prev = b;
}

/* ---- lglobopt.obj (c2sigs lglobopt order) ---- */

/* An instruction the dead-code scan looks at: a real instruction (not a call-like/return/branch the optimizer must
 * keep) that is either an OPASM tuple list or one of the kinds with a removable result. */
#define LGO_REAL_INSTR(t) \
    (((t)->u.h.iflags & 1) && (K(t) != TK_TUPLIST || OPC(t) != OPASM) && OPC(t) != 0x2c7 && OPC(t) != 0x2c5 \
     && OPC(t) != 0x2c0 && OPC(t) != 0x2c6 \
     && (OPC(t) == OPSIDEEFFECT || OPC(t) == 0x2d6 || OPC(t) == OPPROBE || OPC(t) == 0x2e5 || K(t) != TK_EHINSTR \
         || OPC(t) == 0x2d3 || OPC(t) == 0x2d1 || OPC(t) == 0x2d5))
#define LGO_ASM(t) (K(t) == TK_TUPLIST && OPC(t) == OPASM)

/* Is `l` a destination leaf whose value the value table tracks (a register, or a local/temp symbol)? */
__forceinline static int LgoTrackedDst(TUPLE* l)
{
    if (NoCodeGenPass == 0) {
        if (K(l) == TK_REG && (LEAF_REG(l)->kind != SK_REG || (TYP(l) & 0xf000) != 0x5000))
            return 1;
        if (K(l) == TK_SYM) {
            SYM* s = LEAF_SYM(l);
            if (s->base->equivNext == 0 && (s->kind == 3 || s->kind == 4 || s->kind == 5 || s->kind == 6)
                && (!(s->fl5 & 2) || !(s->fl6 & 0x80)))
                return 1;
        }
        return 0;
    }
    return K(l) == TK_REG || (K(l) == TK_SYM && (SYM_FL40(LEAF_SYM(l)) & 4));
}

/* LgoCanDeleteTup inlines the same test with the NoCodeGenPass branches laid out the other way. */
__forceinline static int LgoTrackedDstB(TUPLE* l)
{
    if (NoCodeGenPass != 0)
        return K(l) == TK_REG || (K(l) == TK_SYM && (SYM_FL40(LEAF_SYM(l)) & 4));
    if (K(l) == TK_REG && (LEAF_REG(l)->kind != SK_REG || (TYP(l) & 0xf000) != 0x5000))
        return 1;
    if (K(l) == TK_SYM) {
        SYM* s = LEAF_SYM(l);
        if (s->base->equivNext == 0 && (s->kind == 3 || s->kind == 4 || s->kind == 5 || s->kind == 6)
            && (!(s->fl5 & 2) || !(s->fl6 & 0x80)))
            return 1;
    }
    return 0;
}

// 10cc9e20 (322 bytes)
__declspec(noinline) void __fastcall LgoInitFgDead(FUNC* f);
void __fastcall LateGlobalOptimize(FUNC* f, int unused1, int unused2, int unused3)
{
    TUPLE* t;
    freememInl(7);
    LgoRebuildFlowGraph = 0;
    LgoTrackHiZero(f);
    LmdBegin(f, 0);
    LmdWantOpRhos = 1;
    LineOffset = 0;
    SsaOptimize(f, 1, 1, 0);
    LineOffset = 0;
    SsaPrunePhis(f);
    LineOffset = 0;
    PpSsaPostColor = 1;
    SsaSetContainingBlocks(f);
    SsaPeepsMd(f);
    CleanSsaBegin(f);
    CleanSsaCollectLocalInfo(f);
    CleanSsaComputeGlobalInfo(f);
    CleanSsaOpt(f);
    CleanSsaEnd(f);
    PpSsaDeadStores(f);
    LineOffset = 0;
    LgoInitValueTable(f);
    LgoInitFgDead(f);
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = NEXT(t))
        TUP_MARK(t) = 0;
    LgoDeadCode(f);
    LgoDelete(f);
    SsaOptimizeEnd(f);
    LmdEnd(f, 0);
    freememInl(7);
}

// 10cc9f70 (584 bytes)  regs: f stack.  Build the value table: for every instruction, count each source leaf's
// uses (ValTable[vn].refs) and remember each destination leaf's defining instruction (ValTable[vn].def); the
// entry block's TK_ENTRY formals define their values too.
void __fastcall LgoInitValueTable(FUNC* f)
{
    TUPLE* t;
    TUPLE* l;
    VtInit(ValTable);
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = NEXT(t)) {
        if (K(t) == TK_ENTRY) {
            for (l = (TUPLE*)t->u.entry.i.x24.formals; l; l = NEXT(l))
                if ((LEAF_KINDBIT(l) & LGO_REFKINDS) && LgoTrackedDst(l))
                    VT[LEAF_VN(l) >> 2].def = t;
        } else if (LGO_REAL_INSTR(t) || LGO_ASM(t)) {
            for (l = SRC(t); l; l = NEXT(l)) {
                if ((LEAF_KINDBIT(l) & LGO_REFKINDS) && (LEAF_VN(l) & 3) == 0 && l->u.leaf.pair) {
                    unsigned vn = *(unsigned*)((char*)l->u.leaf.pair + 0xc);
                    LEAF_VN(l) = vn & ~3u;
                    VT[vn >> 2].refs++;
                }
            }
            for (l = DST(t); l; l = NEXT(l))
                if ((LEAF_KINDBIT(l) & LGO_REFKINDS) && LgoTrackedDst(l))
                    VT[LEAF_VN(l) >> 2].def = t;
        }
    }
}

// 10cca1c0 (155 bytes)  regs: leaf edi, where stack.  Insert an OPSIDEEFFECT after `where` that reads `leaf`, so a
// value that a deleted instruction would have produced stays alive for the optimizer (only when SDSU is valid
// and leaf is a single-def symbol, or a volatile physical register).
void __fastcall LgoCreateSideEffect(TUPLE* leaf, TUPLE* where)
{
    if ((SdsuIsValid && IS_SYMLEAF(leaf) && LEAF_SYM(leaf)->def)
        || (K(leaf) == TK_REG && (LEAF_SYM(leaf)->fl7 & 0x40))) {
        unsigned short ty = TYP(leaf);
        TUPLE* se = TupAlloc(TK_EHINSTR);
        se->u.h.iflags |= 1;
        TYP(se) = ty;
        OPC(se) = OPSIDEEFFECT;
        se->u.ins.line = (unsigned short)LineOffset;
        TupAppendSrc(se, leaf);
        SRC(se)->u.leaf.f0c &= ~3u;
        SRC(se)->u.leaf.f0c &= 3;
        SRC(se)->u.leaf.pair = leaf;
        LgoInsertAfterInl(where, se);
    }
}

// 10cca260 (975 bytes)  regs: f stack.  Mark phase: every real instruction that is not special and whose
// destinations nobody reads is queued and its source trees marked deleted (LgoMarkTreeVisited), then side-effect
// uses are created for values still read by instructions that stay.
void __fastcall LgoDeadCode(FUNC* volatile f)
{
    TUPLE* t;
    TUPLE* l;
    LGOLIST* work = 0;
    int sawAsm = 0;
    DeadWorkListFree = 0;
    t = ((BLOCK*)f->fg->g.first)->first;
    if (t) {
        for (; t; t = NEXT(t)) {
            if (sawAsm == 0 && !LGO_ASM(t))
                sawAsm = 0;
            else
                sawAsm = 1;
            if (TUP_MARK(t) == 0 && LGO_REAL_INSTR(t) && K(t) != TK_BRANCH
                && !LgoIsSpecialInstr(t) && LgoCanDeleteTup(t)) {
                LGOLIST* n = (LGOLIST*)MscListNew(7, 8, (void**)&DeadWorkListFree);
                n->tup = t;
                n->next = work;
                work = n;
            }
        }
        while (work) {
            LGOLIST* n = work;
            work = n->next;
            n->next = 0;
            LgoMarkTreeVisited(n->tup, &work);
            n->next = DeadWorkListFree;
            DeadWorkListFree = n;
        }
    }
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = NEXT(t)) {
        if (TUP_MARK(t) == 0 && LGO_REAL_INSTR(t) && K(t) != TK_BRANCH && OPC(t) != 0x2a2 && OPC(t) != 0x2a3) {
            for (l = DST(t); l; l = NEXT(l)) {
                if (LgoTrackedDst(l)) {
                    unsigned bit = LEAF_KINDBIT(l);
                    unsigned sym = bit & 6;
                    unsigned vn;
                    if ((sym || (bit & 0x60)) && (vn = LEAF_VN(l) >> 2) != 0 && !(l->u.leaf.lflags & 0x40)
                        && VT[vn].refs == 0) {
                        TUPLE* use;
                        if (!SdsuIsValid || !sym || !LEAF_SYM(l)->def
                            || (use = TupFindUseSym(t, LEAF_SYM(l), 0)) == 0 || TUP_MARK(use) != 0)
                            LgoCreateSideEffect(l, t);
                    }
                }
            }
        }
    }
    if (sawAsm) {
        for (t = ((BLOCK*)f->fg->g.first)->first; t; t = NEXT(t)) {
            if (LGO_ASM(t)) {
                for (l = DST(t); l; l = NEXT(l)) {
                    TUPLE* use;
                    if (SdsuIsValid && IS_SYMLEAF(l) && LEAF_SYM(l)->def
                        && ((use = TupFindUseSym(t, LEAF_SYM(DST(t)), 0)) == 0 || TUP_MARK(use) != 0))
                        LgoCreateSideEffect(l, t);
                }
            }
        }
    }
    freememInl(7);
}

// 10cca630 (268 bytes)  regs: t stack.  Can t be deleted: every destination is a tracked, unreferenced,
// non-volatile leaf that is not a frame register or a register that fixes a partial stall.
int __fastcall LgoCanDeleteTup(TUPLE* t)
{
    TUPLE* l;
    for (l = DST(t); l; l = NEXT(l)) {
        FUNC* fn = Function;
        unsigned vn;
        if (!LgoTrackedDstB(l))
            return 0;
        if (!(LEAF_KINDBIT(l) & LGO_REFKINDS) || (vn = LEAF_VN(l) >> 2) == 0
            || (l->u.leaf.lflags & 0x40) || (l->u.leaf.lflags2 & 8)
            || (K(l) == TK_REG && ((LEAF_REG(l)->kind == SK_REG
                                    && (LEAF_REG(l) == fn->paramFrameReg
                                        || LEAF_REG(l) == *(SYM**)((char*)fn + 0x68)))
                                   || InstrFixesPartialStall(t, LEAF_REG(l))))
            || VT[vn].refs != 0)
            return 0;
    }
    return 1;
}

// 10cca740 (48 bytes)  regs: f eax.  Every block and every arc starts out marked (bit 0).
void __fastcall LgoInitFgDead(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        GREDGE* e = b->n.succs;
        b->n.flags |= 1;
        for (; e; e = e->next_succ)
            ((ARC*)e)->f10 |= 1;
    }
}

// 10cca770 (60 bytes)  regs: t eax.  Calls, OPASM lists, returns, machine-dependent special instructions and
// anything with a side effect must stay.
int __fastcall LgoIsSpecialInstr(TUPLE* t)
{
    if (K(t) == TK_CALL || (K(t) == TK_TUPLIST && OPC(t) == OPASM) || K(t) == TK_RETURN)
        return 1;
    if (LmdIsSpecialInstr(t))
        goto special;
    if (TupQuerySideEffectHelper(t, 0))
        goto special;
    return 0;
special:
    return 1;
}

// 10cca7b0 (234 bytes)  regs: t ebx.  Mark t deleted; for each source leaf whose definition is an instruction, drop
// the use and recurse; a definition left with no uses that can be deleted joins the work list.
void __fastcall LgoMarkTreeVisited(TUPLE* t, LGOLIST** work)
{
    TUPLE* l;
    if (TUP_MARK(t) == 0) {
        TUP_MARK(t) = 1;
        for (l = SRC(t); l; l = NEXT(l)) {
            unsigned vn;
            if ((LEAF_KINDBIT(l) & LGO_REFKINDS) && (LEAF_VN(l) & 3) == 0 && l->u.leaf.pair) {
                LgoMarkTreeRecurseSrc(t, l, work);
                if (work
                    && (!SdsuIsValid || !IS_SYMLEAF(l) || !LEAF_SYM(l)->def)
                    && (LEAF_KINDBIT(l) & 0x60) == 0
                    && VT[LEAF_VN(l) >> 2].refs == 0
                    && ((*(unsigned*)((char*)l->u.leaf.pair + 0xc) & 3) == 2)) {
                    TUPLE* d = VT[LEAF_VN(l) >> 2].def;
                    (void)vn;
                    if (LgoCanDeleteTup(d)) {
                        LGOLIST* n = (LGOLIST*)MscListNew(7, 8, (void**)&DeadWorkListFree);
                        n->tup = d;
                        n->next = *work;
                        *work = n;
                    }
                }
            }
        }
    }
}

// 10cca8a0 (191 bytes)  regs: t eax?, leaf, work.  One use of `leaf` in t goes away: decrement its count; if SDSU is
// valid and the leaf's single definition is special, keep the value alive with a side effect after the definition,
// else mark the definition tree visited.
void __fastcall LgoMarkTreeRecurseSrc(TUPLE* t, TUPLE* leaf, LGOLIST** work)
{
    unsigned vn;
    if ((LEAF_KINDBIT(leaf) & LGO_REFKINDS) && (vn = LEAF_VN(leaf) >> 2) != 0)
        VT[vn].refs--;
    if (OPC(t) != 0x2a2 && OPC(t) != 0x2a3 && SdsuIsValid) {
        TUPLE* def;
        if (IS_SYMLEAF(leaf) && (def = LEAF_SYM(leaf)->def) != 0) {
            if (LgoIsSpecialInstr(def)) {
                TUPLE* se = TupMakeExcept(OPSIDEEFFECT, TYP(leaf));
                TupAppendSrc(se, leaf);
                se->u.ins.line = def->u.ins.line;
                LgoInsertAfterInl(def, se);
                return;
            }
            LgoMarkTreeVisited(def, work);
        }
    }
}

// 10cca960 (209 bytes)  regs: f eax.  Delete every marked instruction; branches, switches and calls deleted force a
// flow-graph rebuild, labels go through TupRemoveLabel.
void __fastcall LgoDelete(FUNC* f)
{
    BLOCK* last = (BLOCK*)f->fg->g.last;
    TUPLE* end = last->end;
    TUPLE* t = NEXT(((BLOCK*)f->fg->g.first)->first);
    TUPLE* next;
    while (t != end) {
        next = NEXT(t);
        if (TUP_MARK(t) != 0) {
            u8 k = K(t);
            if (((1u << k) & 0x140000) || k == TK_CALL)
                LgoRebuildFlowGraph = 1;
            if (k == TK_BRANCH) {
                if (PogoFlag)
                    PogoTupCondToUncondBranch(t, 0);
                TupFreeList(t->u.br.ccsetters);
                t->u.br.ccsetters = 0;
                TupRemove(t);
            } else if (k == TK_SWITCH) {
                TupFreeList(t->u.sw.cases);
                t->u.sw.cases = 0;
                TupRemove(t);
            } else if (k == TK_LABEL) {
                TupRemoveLabel(t);
            } else {
                PREV(t)->u.h.next = next;
                NEXT(t)->u.ins.prev = PREV(t);
                TupFree(t);
            }
        }
        t = next;
    }
}

// 10ccaa40 (66 bytes)  regs: bi esi.  Push t on bi's convert list, reusing a recycled node when there is one.
void __fastcall LgoAddCvts(BLKINFO* bi, TUPLE* t)
{
    LGOLIST* n = LgoCvtRecycleList;
    if (n) {
        LgoCvtRecycleList = n->next;
        n->tup = t;
        n->next = bi->cvts;
        bi->cvts = n;
        return;
    }
    n = (LGOLIST*)getmem(7, 8);
    n->tup = t;
    n->next = bi->cvts;
    bi->cvts = n;
}

// 10ccaa90 (416 bytes)  regs: f stack.  With SSE2 (Module->arch > 2): number the blocks, then iterate the
// per-block "high bits known zero" dataflow (meet = AND over predecessors' out, transfer = LmdEvaluateHiZero) to
// a fixed point, and finally rewrite the converts LgoAddCvts collected (0x172 -> 0x16d, others -> 0x170).
void __fastcall LgoTrackHiZero(FUNC* f)
{
    int nblocks = 0;
    int any3 = 0, any4 = 0;
    BLKINFO** info;
    BLOCK* b;
    int i;
    if (Module->arch >= 3) {
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
            b->number = nblocks++;
        info = (BLKINFO**)getmem(7, nblocks * 4);
        for (i = 0; i < nblocks; i++) {
            BLKINFO* bi = (BLKINFO*)getmem(7, 0x18);
            info[i] = bi;
            bi->in = 0; bi->out = 0; bi->evaluated = 0; bi->f0c = 0; bi->f10 = 0; bi->cvts = 0;
        }
        LgoCvtRecycleList = 0;
        {
            int changed;
            do {
                changed = 0;
                for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
                    GREDGE* e = b->n.preds;
                    BLKINFO* bi = info[b->number];
                    unsigned in = 0xffffffff;
                    if (e != 0)
                        for (; e; e = e->next_pred)
                            in &= info[((BLOCK*)e->src)->number]->out;
                    else
                        in = 0;
                    if (bi->evaluated == 0 || in != bi->in) {
                        bi->in = in;
                        if (bi->evaluated == 0 || bi->f10 != 0) {
                            unsigned bits = in;
                            LmdEvaluateHiZero(b, bi, &bits);
                            in = bits;
                        }
                        if (bi->f0c != 0)
                            any3 = 1;
                        if (bi->f10 != 0)
                            any4 = 1;
                        if (bi->out != in)
                            changed = 1;
                        bi->out = in;
                        bi->evaluated = 1;
                    }
                }
            } while (any3 && any4 && changed);
        }
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
            LGOLIST* n;
            for (n = info[b->number]->cvts; n; n = n->next) {
                {
                    unsigned op = 0x170;
                    if (OPC(n->tup) == 0x172)
                        op = 0x16d;
                    OPC(n->tup) = op;
                }
            }
        }
    }
}
