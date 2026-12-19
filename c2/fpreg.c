// c2.dll fpreg.obj (F:\SP\vctools\compiler\utc\src\P2\x86\fpreg.c): the x87 stack mapping pass (-QImapX87:
// GFx virtual registers -> ST0..ST7) and the x87 part of the register allocator (FP* functions).
// First draft: every function written from the decompilation, address order, VA on each.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4146 4244 4018 4101 4700 4701)
#define ICE_FILE C2_SRCDIR L"x86\\fpreg.c"     // ICE(line): the original fpreg.c's line numbers

/* ---- regalloc.h: the x87 stack model (X87STK, 0x70 bytes) -----------------------------------------------------
 * GFx = the virtual x87 registers GF0..GF7 (RegSym 0x1f..0x26; 0x27..0x2e are their FP aliases, RegAttrib 0x10),
 * STx = ST0..ST7 (RegSym 0x2f..0x36, RegAttrib 0x40). RegAttrib & 0x30: a GF register; & 0x40: an ST register.
 * ST n is addressed as register 0x2f + n; the model keeps the depth and a circular map slot -> GFx.         */

IL_CHK(X87STK, sizeof(X87STK) == 0x70);
#define STK_SLOT(stk, st)  ((((unsigned)(st) - (unsigned)(stk)->top) + 1) & 7)
#define STK_ST0SLOT(stk)   ((8u - (unsigned)(stk)->top) & 7)

/* ---- il.h: BLOCK fields used by the x87 mapping pass (BLOCK.f64.. / 0x24..0x4c are reused here) -------------- */

IL_CHK(FPBLK, sizeof(FPBLK) == 0x130);
#define FB(b) ((FPBLK*)(b))

#define FUNCF_FGBUILT   0x00010000u     // il.h FUNC.flags: the flow graph is built [C use at 10c2eb00]

/* ---- il.h: opcodes of the x87 instructions the mapper rewrites (machine opcode numbers) ---- */
enum {
    OPX_FXCH = 0x5f, OPX_FLD = 0x60, OPX_FST = 0x62, OPX_FSTP = 0x63, OPX_FLDZ = 0x7f, OPX_FLD1 = 0x94,
    OPX_FMOV = 0x246        // pseudo move between GFx / ST / memory (mapped to fld / fst / fstp)
};

/* ---- il.h: operand tests (leaf kinds and register classes) ---- */
#define LEAF_PHYS(l)   ((l)->u.h.kind == TK_REG && (l)->u.reg.reg->kind == SK_REG)
#define LEAF_REGNO(l)  ((int)(l)->u.reg.reg->key)
#define LEAF_GF(l)     (LEAF_PHYS(l) && (RegAttrib[LEAF_REGNO(l)] & 0x30))
#define LEAF_ST(l)     (LEAF_PHYS(l) && (RegAttrib[LEAF_REGNO(l)] & 0x40))
#define IS_INTCLASS(l) (((l)->u.h.type >> 12) >= 0xc)          // type class 0xc..0xf
#define IS_BRANCH_OR_SWITCH(t) ((1u << (t)->u.h.kind) & 0x140000u)   // TK_BRANCH, TK_SWITCH
#define RSYM(n)        (&RegSym[n])      // &RegSym[n] (regalloc.h RS() is a plain cast)

#define ST0            0x2f

/* ---- regalloc.h: x87 allocator (FPColor family) helpers ---- */

#define RS_ST0         (&RegSym[ST0])   // the marker colour of a coloured x87 web
#define TDEPTH(t)      (((u8*)(t))[0x1c])   // il.h INSTRHDR.seqno low byte: x87 values on the stack at the instruction
#define TTEMPS(t)      (((u8*)(t))[0x1d])   // ... and how many of them are temporaries (FPInitialRegPressure)
#define AFTER_MARKER(t)  ((t)->u.h.next->u.h.opcode == 0x296 ? (t)->u.h.next : (t))   // split-point marker after t
#define BEFORE_MARKER(t) ((t)->u.h.opcode == 0x296 ? (t) : (t)->u.ins.prev)
// a call whose target is not a direct call of a function known to leave the x87 stack alone (sym+0x20 & 0x10000)
#define CALL_NOT_X87FREE(t) ((t)->u.instr.src->u.h.kind != TK_CODEADDR || \
                             !(*(u32*)((char*)(t)->u.instr.src->u.sym.u.ssr + 0x20) & 0x10000))
#define OPENTERLOAD    0x295                // a web loaded from memory (dst)
#define OPLEAVESTORE   0x296                // a web written back to memory (src)
#define X87_GR_LEAF(l) (((l)->u.h.type & 0xf000) == 0x5000 && (l)->u.h.kind == TK_REG && (l)->u.reg.reg->kind == SK_GR)
#define GDEFS(g)       (*(DEFLIST**)&(g)->prefs)    // GLOBREG +0x38 in this pass: list of defining tuples
#define GENDS(g)       (*(DEFLIST**)&(g)->lastDef)  // GLOBREG +0x3c in this pass: list of end tuples
#define LOOP_SBV38(l)  ((l)->varsRef)
#define OPX_UNUSED     0
static DEFLIST* NewDefNode(TUPLE* t, DEFLIST* next)
{
    DEFLIST* n = (DEFLIST*)FreeDefListNodes;

    if (n != 0)
        FreeDefListNodes = n->next;
    else
        n = (DEFLIST*)getmem(7, 8);
    n->tup = t;
    n->next = next;
    return n;
}
// a float (4 bytes), a constant, or at /Gr..: a "single" memory operand for the cost model
static int FpIsSingle(SYM* s, FUNC* f)
{
    int flags2 = f->flags2;
    return s->size == 4 || s->kind == 7 || s->kind == 8 || (((flags2 & 0x100) || (signed char)flags2 < 0) && s->kind != 5);
}
static int FpMemCost(SYM* s, FUNC* f, int single, int dbl)   // the per-web cost of a load / store / def
{
    if (!Speed)
        return (s->kind >= SK_TMP && s->kind <= 6) ? 3 : 6;
    return FpIsSingle(s, f) ? single : dbl;
}

/* ---- il.h / c2.h globals ---- */

static SBV* BvGfCache;              // 0x10d08fe4 BvGF0ToGF7's cached set
static SBV* BvStCache;              // 0x10d099b8 BvST0ToST7's cached set

/* per-opcode handler of the mapper: processEgFLD, processEgFST ... (0 = not an x87 opcode) */

/* ---- c2.h "other modules": callees whose headers do not exist yet ---- */

/* forward declarations (the file is in address order, callees may come later) */

static int __fastcall qualifyAndCountFMOVsAndGFxSrcs(TUPLE* t, int* nFmov, u32* mask, int* nGfx);
static TUPLE* __fastcall dstInterferesInInterval(TUPLE* from, TUPLE* mover, TUPLE* to);

static __forceinline TUPLE* __fastcall processEgFArith(X87STK* stk, TUPLE* t, const FPARITHTAB* tab);

/* ---- local helpers (not in the original: it inlined them) ---- */
static __forceinline int GfNum(int reg)        // register number -> GFx index 0..7 (the 0x10 bank maps onto 0x1f..)
{
    return reg - ((RegAttrib[reg] & 0x10) ? 0x27 : 0x1f);
}
static TUPLE* RegLeafOf(SYM* sym, SYM* reg, TY ty)   // a TK_REG leaf
{
    TUPLE* l = TupAlloc(TK_REG);

    l->u.h.opcode = OPREG;
    l->u.h.type = ty;
    l->u.reg.sym = sym;
    l->u.reg.reg = reg;
    return l;
}
static TUPLE* PhysLeaf(int reg, TY ty)         // leaf of physical register `reg`
{
    return RegLeafOf(RSYM(reg), RSYM(reg), ty);
}
static TUPLE* EmitFstpST0After(TUPLE* where)   // fstp st0 after `where`
{
    TUPLE* src = PhysLeaf(ST0, 0x5008);
    TUPLE* dst = PhysLeaf(ST0, 0x5008);

    return TupAddImplicitDstsSrcs(TupMakeUnary(OPX_FSTP, 0x5008, dst, src, TupInsertAfter, where));
}
#define processEgFTST  processEgFNOP
#define processEgFXCH  processEgFNOP
#define processFMOV_Mem_Mem processFMOV_STd_Mem
#define processFMOV_Mem_STs processFMOV_STd_STs
#define X87StkRaiseGFxToST0 PrependFxchGFx

/* ======================================================================================================== */
/* fpreg.obj: x87 stack mapping (-QImapX87): GFx virtual registers -> ST0..ST7, and the x87 register allocator */
/* ======================================================================================================== */

// 10c2eb00
void __fastcall X87MapGFxToSTx(FUNC* f)
{
    BLOCK* b;
    BLOCK* next;
    u32 fl = f->flags;

    f->flags2 |= 2;
    if ((fl & 0x20) || (fl & FUNCF_FGBUILT)) {
        if (!(fl & FUNCF_FGBUILT))
            FgBuildFlowGraph(f);
        FgRemoveDuplicateArcs(f);
        if (Globopt_flag != 0 && FWvmSafe == 0)
            FgThreadDFOAndFreeDeadCode(f);
        FgNumberBlocksHelper(f->fg, (void*)f->entry, 1);
        PerformPreMappingPeepholes(f);
        BuildLiveOnEntryAndExitSets(f);
        SetGFxLifeAndDeath(f);
        if ((PogoFlag != 2 || PogoHaveCounts == 0) && !(f->flags & FUNCF_FGBUILT))
            FgWeightFlowGraph(f);
        b = InitializeFunctionBlockList(f);
        while (b != 0) {
            next = (BLOCK*)FB(b)->wlNext;
            FB(b)->wlNext = 0;
            X87StkCopy(&FB(b)->entry, &FB(b)->stk);
            FB(b)->stk.mapped = (FB(b)->hasFP == 0);
            if (FB(b)->hasFP != 0)
                ProcessBlock(f, b);
            b = FinalizeBlock(f, b, next);
        }
        if (!(f->flags & FUNCF_FGBUILT)) {
            FgBuildFlowGraph(f);
            FgNumberBlocksHelper(f->fg, (void*)f->entry, 1);
        }
        PerformPostMappingPeepholes(f);
        FPPeeps(f);
    }
}

// 10c2ec10
TUPLE* __fastcall TupAddImplicitDstsSrcs(TUPLE* t)
{
    unsigned op;

    if ((t->u.h.iflags & 1) && (t->u.h.type & 0xf000) == 0x5000 &&
        ((op = t->u.h.opcode) <= 0 ? 0 : (op < 0x273 && FpOpHandler[op] != 0))) {
        if (op < 0x107 || op > 0x10a)
            TupAppendDst(t, TupMakePhysReg(0x80, 0x9000));      // the FP status word
        LfFPCanonicalFormSrc(t);
        LfFPCanonicalFormDst(t);
    }
    return t;
}

// 10c2ec80  fld 0: a new GFx at the end of the block
void __fastcall AppendFldZeroToBlock(BLOCK* b, u32 reg)
{
    TUPLE* dst = PhysLeaf(reg, 0x5008);
    TUPLE* where = b->end->u.ins.prev;
    TUPLE* src;
    TUPLE* r;

    if (IS_BRANCH_OR_SWITCH(where))
        where = where->u.ins.prev;
    src = TupAlloc(TK_FCONST);
    src->u.h.opcode = OPFCONST;
    src->u.h.type = 0x5008;
    memcpy(src->u.fcon.value, &Flzero, 12);
    r = TupMakeUnary(OPX_FLDZ, 0x5008, dst, src, TupInsertAfter, where);
    TupAddImplicitDstsSrcs(r);
    X87StkPushGFx(&FB(b)->stk, dst);
}

// 10c2ed30  fstp ST(i): store the top into the register's slot and pop
void __fastcall AppendFstpGFxToBlock(BLOCK* b, u32 reg)
{
    X87STK* pstk = &FB(b)->stk;
    TUPLE* where = b->end->u.ins.prev;
    int st = pstk->gfToSt[GfNum(reg)];
    TUPLE* src;
    TUPLE* dst;
    TUPLE* r;

    if (IS_BRANCH_OR_SWITCH(where))
        where = where->u.ins.prev;
    src = PhysLeaf(ST0, 0x5008);
    dst = PhysLeaf(st, 0x5008);
    r = TupMakeUnary(OPX_FSTP, 0x5008, dst, src, TupInsertAfter, where);
    TupAddImplicitDstsSrcs(r);
    X87StkSwap(pstk, st);
    X87StkPop(pstk);
    pstk->wantMask &= ~(1u << GfNum(reg));
}

// 10c2ee30  fxch ST(i) at the end of the block
void __fastcall AppendFxchSTxToBlock(BLOCK* b, u32 st)
{
    X87STK* pstk = &FB(b)->stk;
    TUPLE* where;
    TUPLE* dst;
    TUPLE* src;
    TUPLE* r;

    if (st == ST0)
        return;
    where = b->end->u.ins.prev;
    dst = PhysLeaf(ST0, 0x5008);
    src = PhysLeaf(st, 0x5008);
    if (IS_BRANCH_OR_SWITCH(where))
        where = where->u.ins.prev;
    r = TupMakeUnary(OPX_FXCH, src->u.h.type, dst, src, TupInsertAfter, where);
    TupAddImplicitDstsSrcs(r);
    X87StkSwap(pstk, st);
}

// 10c2eef0  make pred's exit stack equal succ's entry stack: fxch in an airlock block on the edge
void __fastcall BalanceBlockWithConstraint(FUNC* f, BLOCK* b, ARC* a, BLOCK* succ)
{
    BLOCK* air;
    u32 st;

    if (!X87StkEQ(&FB(succ)->entry, &FB(b)->stk)) {
        air = InsertExitToEntryAdjustments(f, b, a, succ);
        for (st = FB(air)->stk.top + 0x2e; st >= 0x2f; st--) {
            int want = FB(succ)->entry.stToGf[STK_SLOT(&FB(succ)->entry, st)];
            int have = FB(air)->stk.stToGf[STK_SLOT(&FB(air)->stk, st)];
            if (RegSym[have].base != RegSym[want].base) {
                AppendFxchSTxToBlock(air, FB(air)->stk.gfToSt[GfNum(want)]);
                AppendFxchSTxToBlock(air, st);
            }
        }
    }
}

// 10c2efb0  per block: GFx live on entry (genMask) and killed (killMask), then propagate to a fixpoint
void __fastcall BuildLiveOnEntryAndExitSets(FUNC* f)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* l;
    int changed;

    BlockNumberMax = -1;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        FPBLK* p = FB(b);
        if (BlockNumberMax < b->number)
            BlockNumberMax = b->number;
        p->wlNext = 0;
        p->hasFP = 0;
        p->f2c = 0;
        p->f28 = 0;
        memset(&p->entry, 0, sizeof(p->entry));
        memset(&p->stk, 0, sizeof(p->stk));
        p->genMask = 0;
        p->killMask = 0;
        p->and3c = p->and40 = p->and44 = p->and48 = p->and4c = 0;
        for (t = b->end->u.ins.prev; t != b->first; t = t->u.ins.prev) {
            if (!(t->u.h.iflags & 1))
                continue;
            p->hasFP |= ((t->u.h.type & 0xf000) == 0x5000);
            if (t->u.h.opcode == 0 || t->u.h.opcode > 0x272 || !X87InstrRefsMmxReg(t) || p->genMask == 0)
                t->u.ins.seqno = 0;
            else
                t->u.ins.seqno = 1;
            // dsts: a GFx defined here is not live on entry
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG && (RegAttrib[l->u.reg.reg->key] & 0x30)) {
                    SYM* r = l->u.reg.reg->base;
                    p->genMask &= ~(1u << GfNum(r->key));
                    p->hasFP |= 1;
                    p->killMask |= 1u << GfNum(r->key);
                    l->u.leaf.lflags2 &= ~0x10;
                }
                else if (l->u.h.kind == TK_REGSET) {
                    SBVITER it;
                    unsigned n;
                    for (n = SbvNextEx((SBV*)l->u.set.value, &it); n != (unsigned)-1; n = SbvNextEx(0, &it)) {
                        SYM* r = RegSym[n].base;
                        if (RegAttrib[r->key] & 0x30) {
                            p->genMask &= ~(1u << GfNum(r->key));
                            p->killMask |= 1u << GfNum(r->key);
                            p->hasFP |= 1;
                        }
                    }
                }
            }
            // srcs: a GFx read before it is defined is live on entry
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG && (RegAttrib[l->u.reg.reg->key] & 0x30)) {
                    p->genMask |= 1u << GfNum(l->u.reg.reg->base->key);
                    l->u.leaf.lflags2 &= ~0x10;
                    p->hasFP |= 1;
                }
            }
        }
    }
    for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev)
        FB(b)->entry.wantMask = FB(b)->genMask;
    do {
        changed = 0;
        for (b = (BLOCK*)f->fg->g.last->prev; b != 0; b = (BLOCK*)b->n.prev) {
            u32 m = 0;
            GREDGE* e;
            for (e = b->n.succs; e != 0; e = e->next_succ)
                m |= FB(e->dst)->entry.wantMask;
            if (m != FB(b)->stk.wantMask) {
                FB(b)->stk.wantMask = m;
                FB(b)->entry.wantMask = (~FB(b)->killMask & m) | FB(b)->genMask;
                changed = 1;
            }
        }
    } while (changed);
}

// 10c2f380
__declspec(noinline) SBV* __fastcall BvFP0ToFP7(void)
{
    if (Module->flags44c & MODFLAG_MAPX87)
        return BvGF0ToGF7();
    return BvST0ToST7();
}

// 10c2f3a0  the set {GF0..GF7}, built once
SBV* __fastcall BvGF0ToGF7(void)
{
    unsigned n;

    if (BvGfCache == 0) {
        BvGfCache = SbvCreateInl(4);
        for (n = 0x1f; n <= 0x26; n++)
            SbvSetBitInl(n, BvGfCache);
    }
    return BvGfCache;
}

// 10c2f440  the set {ST0..ST7}, built once
SBV* __fastcall BvST0ToST7(void)
{
    unsigned n;

    if (BvStCache == 0) {
        BvStCache = SbvCreateInl(4);
        for (n = 0x2f; n <= 0x36; n++)
            SbvSetBitInl(n, BvStCache);
    }
    return BvStCache;
}

// 10c2f4e0  end of a block: make it provide every GFx a successor wants, then reconcile the successors' stacks.
// Returns the worklist of blocks still to process.
BLOCK* __fastcall FinalizeBlock(FUNC* f, BLOCK* b, BLOCK* next)
{
    FPBLK* p = FB(b);
    u32 need = (p->stk.liveMask ^ p->stk.wantMask) & p->stk.wantMask;
    GREDGE* e;
    u32 reg;

    if (need != 0) {
        reg = 0x1f;
        do {
            if (need & (1u << GfNum(reg))) {
                AppendFldZeroToBlock(b, reg);
                p->stk.liveMask |= 1u << GfNum(reg);
                need &= ~(1u << GfNum(reg));
            }
            reg++;
        } while (need != 0);
    }
    p->stk.mapped = 1;
    p->f2c = 1;
    for (e = b->n.succs; e != 0; e = e->next_succ)
        if (FB(e->dst)->entry.mapped != 0)
            BalanceBlockWithConstraint(f, b, (ARC*)e, (BLOCK*)e->dst);
    for (e = b->n.succs; e != 0; e = e->next_succ)
        if (FB(e->dst)->entry.mapped == 0)
            next = PropagateBlocksLiveOnExit(f, b, next);
    if (p->stk.wantMask != p->stk.liveMask)
        ICE(0x3b8);
    return next;
}

// 10c2f620  every block (last to first) whose entry stack is already known goes on the worklist; sets the
// per-block gen/kill style masks
BLOCK* __fastcall InitializeFunctionBlockList(FUNC* f)
{
    BLOCK* head = 0;
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
        FPBLK* p = FB(b);
        u32 E;
        u32 X;
        u32 both;

        p->stk.mapped = (p->f28 == 0 && p->stk.wantMask == 0);
        p->entry.mapped = (b->n.preds == 0 || (p->f28 == 0 && p->entry.wantMask == 0));
        if (p->entry.mapped) {
            p->wlNext = (FPBLK*)head;
            head = b;
        }
        X = p->stk.wantMask;
        E = p->entry.wantMask;
        both = E & X;
        p->and3c = both;
        p->and40 = ~p->genMask & both;
        p->and44 = p->genMask & both;
        p->and48 = ~X & E;
        p->and4c = ~E & X;
    }
    return head;
}

// 10c2f6c0  make sure the block ends in an explicit jump to its lexical successor, which starts with a label
void __fastcall FgCanonicalizeBlock(FUNC* f, BLOCK* b)
{
    TUPLE* last = b->end->u.ins.prev;
    TUPLE* lbl = b->end->u.h.next;
    BLOCK* nb;

    if ((last->u.h.iflags & 1) && !TupHasFallThrough(last))
        return;
    if (lbl->u.h.kind != TK_LABEL) {
        SSR_LABEL* ssr;

        nb = (BLOCK*)b->n.next;
        ssr = newlabel();
        lbl = TupAlloc(TK_LABEL);
        lbl->u.h.opcode = OPLABEL;
        lbl->u.ins.x24.label = ssr;
        ssr->tuple = lbl;
        lbl->u.ins.line = 0;
        // insert after the next block's TK_BLOCK tuple
        lbl->u.h.next = nb->first->u.h.next;
        nb->first->u.h.next = lbl;
        lbl->u.ins.prev = nb->first;
        lbl->u.h.next->u.ins.prev = lbl;
        lbl->u.ins.x20.bb = nb;
        lbl->u.ins.line = nb->first->u.ins.line;
    }
    if (last->u.ins.line != 0) {
        LineOffset = last->u.ins.line;
        LineNumber = f->baseLine + LineOffset;
    }
    TupMakeBranch(Wvm_flag ? OPGOTO : 0x10, 0, lbl, 0, 0, TupInsertBefore, b->end);
}

// 10c2f790  a new block on the edge pred->succ that adjusts the x87 stack from pred's exit to succ's entry
BLOCK* __fastcall InsertConstraintAirLockBlockBetween(FUNC* f, BLOCK* pred, ARC* a, BLOCK* succ)
{
    BLOCK* air;

    FgCanonicalizeBlock(f, pred);
    air = FgInsertAirlockBlock(a, f, pred, succ);
    X87StkCopy(&FB(pred)->stk, &FB(air)->entry);
    X87StkCopy(&FB(air)->entry, &FB(air)->stk);
    FB(air)->entry.wantMask = FB(pred)->stk.wantMask;
    FB(air)->stk.wantMask = FB(succ)->entry.wantMask;
    air->number = ++BlockNumberMax;
    FB(air)->f28 = 1;
    FB(air)->f2c = 1;
    return air;
}

// 10c2f810  airlock block that fstp's what succ does not want and fld0's what it wants but pred lacks
BLOCK* __fastcall InsertExitToEntryAdjustments(FUNC* f, BLOCK* pred, ARC* a, BLOCK* succ)
{
    u32 E = FB(succ)->entry.wantMask;
    u32 X = FB(pred)->stk.wantMask;
    u32 toStore = (X ^ E) & X;
    u32 toLoad = (X ^ E) & E;
    u32 reg;
    BLOCK* air = InsertConstraintAirLockBlockBetween(f, pred, a, succ);

    if (toStore != 0 && FB(air)->stk.mapped != 0) {
        for (reg = 0x1f; reg <= 0x26; reg++)
            if (toStore & (1u << GfNum(reg)))
                AppendFstpGFxToBlock(air, reg);
    }
    if (toLoad != 0) {
        for (reg = 0x1f; reg <= 0x26; reg++)
            if (toLoad & (1u << GfNum(reg)))
                AppendFldZeroToBlock(air, reg);
    }
    return air;
}

// 10c2f8d0  after mapping: `fld st0 ; fstp tmp` becomes `fst tmp`
void __fastcall PerformPostMappingPeepholes(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    TUPLE* next;
    TUPLE* leaf;
    TUPLE* use;
    unsigned op;

    while (t != end) {
        next = t->u.h.next;
        if ((t->u.h.iflags & 1) && (op = t->u.h.opcode) != 0 && op < 0x273 && FpOpHandler[op] != 0) {
            TUPLE* s0;
            TUPLE* d0;

            LfFPCanonicalFormSrc(t);
            LfFPCanonicalFormDst(t);
            s0 = t->u.instr.src;
            d0 = t->u.instr.dst;
            if (op == OPX_FLD && s0->u.h.kind == TK_REG && s0->u.reg.reg->key == ST0 &&
                d0->u.h.kind == TK_REG && d0->u.reg.sym->kind == SK_TMP && d0->u.reg.sym->def != 0 &&
                (use = TupFindUseSym(t, d0->u.reg.sym, &leaf))->u.h.opcode == OPX_FSTP) {
                TupReplaceSrc(use, leaf, s0);
                use->u.h.opcode = OPX_FST;
                TupRemove(t);
            }
        }
        t = next;
    }
}

// 10c2f9a0  is t an `fmov GFx -> non-register`? counts them and the distinct GFx sources
static int __fastcall qualifyAndCountFMOVsAndGFxSrcs(TUPLE* t, int* nFmov, u32* mask, int* nGfx)
{
    TUPLE* s0 = t->u.instr.src;
    int reg;
    u32 attr;

    if (t->u.h.opcode == OPX_FMOV && s0->u.h.kind == TK_REG && s0->u.reg.reg->kind == SK_REG) {
        reg = s0->u.reg.reg->key;
        attr = RegAttrib[reg];
        if ((attr & 0x30) && t->u.instr.dst->u.h.kind != TK_REG) {
            int g1, g2;

            (*nFmov)++;
            g1 = reg - 8;
            if (!(attr & 0x10)) g1 = reg;
            g2 = reg - 8;
            if (!(attr & 0x10)) g2 = reg;
            if (!(*mask & (1u << GfNum(g1)))) {
                *mask |= 1u << GfNum(g2);
                (*nGfx)++;
            }
            return 1;
        }
    }
    return 0;
}

// 10c2fa80  first instruction in [to, from) whose destination may overlap mover's destination, else 0
static TUPLE* __fastcall dstInterferesInInterval(TUPLE* from, TUPLE* mover, TUPLE* to)
{
    TUPLE* d = mover->u.instr.dst;
    int dvol = (d->u.leaf.lflags & 0x40) != 0;
    TUPLE* p;

    for (p = from->u.ins.prev; p != to->u.ins.prev; p = p->u.ins.prev) {
        if (p->u.h.iflags & 1) {
            TUPLE* dx = p->u.instr.dst;

            if (TupCmpLeafs(d, dx) == 0 ||
                ((!(TKBIT(d) & TK_SYMREF_MASK) || d->u.reg.sym->kind != SK_TMP || d->u.reg.sym->def != 0) &&
                 (!(TKBIT(dx) & TK_SYMREF_MASK) || dx->u.reg.sym->kind != SK_TMP || dx->u.reg.sym->def != 0) &&
                 ItfPartialInterf(mover->u.instr.dst, p->u.instr.dst) != 0) ||
                (dvol && (dx->u.leaf.lflags & 0x40)))
                return p;
        }
    }
    return 0;
}

// 10c2fb40  before mapping: forward a GFx copy into its single use, and group stores by source GFx
void __fastcall PerformPreMappingPeepholes(FUNC* f)
{
    BLOCK* b;
    volatile __int64 a8, b8;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* end = b->end;
        TUPLE* t;
        TUPLE* next;
        int nMoved;

        a8 = (__int64)(int)b;
        b8 = a8 + 1;

        // pass 1: fmov tmp <- GFx ; ... ; use of tmp  ==>  use of GFx (when the GFx is not redefined between)
        for (t = b->first->u.h.next; t != end; t = next) {
            int op;

            next = t->u.h.next;
            if (!(t->u.h.iflags & 1))
                continue;
            op = t->u.h.opcode - OPX_FMOV;
            if (op == 0) {
                TUPLE* d0 = t->u.instr.dst;
                TUPLE* s0 = t->u.instr.src;

                if (d0->u.h.kind == TK_REG && d0->u.reg.sym->kind == SK_TMP && d0->u.reg.sym->def != 0 &&
                    d0->u.reg.reg->kind == SK_REG && (RegAttrib[d0->u.reg.reg->key] & 0x30) &&
                    s0->u.h.kind == TK_REG && s0->u.reg.reg->kind == SK_REG) {
                    int sreg = s0->u.reg.reg->key;

                    if (RegAttrib[sreg] & 0x30) {
                        TUPLE* leaf;
                        TUPLE* use;
                        TUPLE* p;
                        TUPLE* repl;
                        int sg = sreg;

                        if (RegAttrib[sreg] & 0x10)
                            sg -= 8;
                        use = TupFindUseSym(t, d0->u.reg.sym, &leaf);

                        for (p = next; p != use; p = p->u.h.next) {
                            if ((p->u.h.iflags & 1) && p->u.instr.dst != 0 && p->u.instr.dst->u.h.kind == TK_REG) {
                                int dr = p->u.instr.dst->u.reg.reg->key;

                                if (RegAttrib[dr] & 0x10)
                                    dr -= 8;
                                if (dr == sg)
                                    goto nextTuple1;
                            }
                        }
                        if (use->u.h.opcode == OPX_FMOV && use->u.instr.dst->u.h.kind != TK_REG)
                            repl = t->u.instr.src;
                        else if (use->u.h.opcode == 0x5c)
                            repl = t->u.instr.src;
                        else
                            goto nextTuple1;
                        TupReplaceSrc(use, leaf, repl);
                        TupRemove(t);
                    }
                }
            }
            else if (op - (OPILLEGAL - OPX_FMOV) == 0) {
                t->u.ins.prev->u.h.next = next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
            }
nextTuple1:;
        }

        // pass 2: a run of `fmov mem <- GFx` stores: bring the stores of one GFx next to each other
        nMoved = 0;
        end = b->end;
        for (t = b->first->u.h.next; t != end; t = next) {
            TUPLE* runEnd;
            TUPLE* s0;

            next = t->u.h.next;
            if (!(t->u.h.iflags & 1) || t->u.h.opcode != OPX_FMOV)
                continue;
            s0 = t->u.instr.src;
            if (s0->u.h.kind == TK_REG && s0->u.reg.reg->kind == SK_REG && (RegAttrib[s0->u.reg.reg->key] & 0x30) &&
                t->u.instr.dst->u.h.kind != TK_REG) {
                int found = 0;
                u32 mask = 0;
                int nFmov = 0;
                int nGfx = 0;
                int sreg = s0->u.reg.reg->key;
                int vol = 0;
                int first;
                TUPLE* q;

                if (RegAttrib[sreg] & 0x10)
                    sreg -= 8;
                runEnd = t;
                if (t != end) {
                    do {
                        int keepVol = vol;

                        if (runEnd->u.h.iflags & 1) {
                            int r;

                            if (!qualifyAndCountFMOVsAndGFxSrcs(runEnd, &nFmov, &mask, &nGfx) ||
                                ((runEnd->u.instr.dst->u.leaf.lflags & 0x40) && (keepVol = vol + 1, vol != 0)))
                                break;
                            r = runEnd->u.instr.src->u.reg.reg->key;
                            if (RegAttrib[r] & 0x10)
                                r -= 8;
                            if (!(sreg == r || !(mask & (1u << GfNum(r)))))
                                found |= 1;
                        }
                        runEnd = runEnd->u.h.next;
                        vol = keepVol;
                    } while (runEnd != end);
                    if (found && nFmov >= 3 && nGfx >= 2) {
                        TUPLE* cand;
                        TUPLE* cnext;
                        int gfA;
                        int gfB;
                        TUPLE* scan;
reorder:
                        gfA = t->u.instr.src->u.reg.reg->key;   // t is the (possibly re-based) first store
                        if (RegAttrib[gfA] & 0x10)
                            gfA -= 8;
                        scan = t->u.h.next;
                        while ((q = scan) != runEnd) {
                            scan = q->u.h.next;
                            if (!(q->u.h.iflags & 1))
                                continue;
                            gfB = q->u.instr.src->u.reg.reg->key;
                            if (RegAttrib[gfB] & 0x10)
                                gfB -= 8;
                            cand = q;
                            if (gfA != gfB) {
                                do {
                                    unsigned g;

                                    cnext = cand->u.h.next;
                                    if (cand->u.h.iflags & 1) {
                                        g = cand->u.instr.src->u.reg.reg->key;
                                        if (RegAttrib[g] & 0x10)
                                            g -= 8;
                                        if ((unsigned)gfA == g) {
                                            if (dstInterferesInInterval(cand, cand, q) != 0) {
                                                t = cand;
                                                goto reorder;
                                            }
                                            // move cand to just before q
                                            if (cand->u.ins.prev != 0)
                                                cand->u.ins.prev->u.h.next = cand->u.h.next;
                                            if (cand->u.h.next != 0)
                                                cand->u.h.next->u.ins.prev = cand->u.ins.prev;
                                            nMoved++;
                                            cand->u.ins.prev = 0;
                                            cand->u.h.next = 0;
                                            cand->u.ins.prev = q->u.ins.prev;
                                            q->u.ins.prev = cand;
                                            cand->u.h.next = q;
                                            cand->u.ins.prev->u.h.next = cand;
                                            scan = q;
                                        }
                                    }
                                    cand = cnext;
                                } while (cnext != runEnd);
                                gfA = gfB;
                            }
                        }
                    }
                }
                next = runEnd;
            }
        }
    }
}

// 10c2ff30
unsigned long __fastcall PrependFxchSrc(X87STK* stk, TUPLE* before, TUPLE* leaf)
{
    int st = leaf->u.reg.reg->key;
    unsigned long r = ST0;

    if (st != ST0) {
        PrependFxchSTx(stk, before, st);
        leaf->u.reg.reg = RSYM(ST0);
        r = st;
    }
    return r;
}

// 10c2ff60  also X87StkRaiseGFxToST0 (identical code, folded)
void __fastcall PrependFxchGFx(X87STK* stk, TUPLE* before, TUPLE* leaf)
{
    int reg = leaf->u.reg.reg->key;
    int st;

    if (RegAttrib[reg] & 0x10)
        reg -= 8;
    st = stk->gfToSt[GfNum(reg)];
    if (st != ST0)
        PrependFxchSTx(stk, before, st);
    leaf->u.reg.reg = RSYM(ST0);
}

// 10c2ffb0  fxch ST(st) before an instruction
void __fastcall PrependFxchSTx(X87STK* stk, TUPLE* before, u32 st)
{
    TUPLE* src = PhysLeaf(st, 0x5008);
    TUPLE* dst = PhysLeaf(ST0, 0x5008);
    TUPLE* r = TupMakeUnary(OPX_FXCH, 0x5008, dst, src, TupInsertBefore, before);

    TupAddImplicitDstsSrcs(r);
    X87StkSwap(stk, st);
}

// 10c30030  a GFx whose last use is this leaf: fxch it to the top if needed and fstp st0 (kill it) before the instruction
void __fastcall PrependKillGFx(X87STK* stk, TUPLE* before, TUPLE* leaf)
{
    int reg = leaf->u.reg.reg->key;
    int st;
    TUPLE* src;
    TUPLE* dst;
    TUPLE* r;

    if (RegAttrib[reg] & 0x10)
        reg += -8;
    st = stk->gfToSt[GfNum(reg)];
    if (st != 0) {
        if (st != ST0) {
            TY ty = leaf->u.h.type;

            src = PhysLeaf(st, ty);
            dst = PhysLeaf(ST0, ty);
            r = TupMakeUnary(OPX_FXCH, ty, dst, src, TupInsertBefore, before);
            TupAddImplicitDstsSrcs(r);
            X87StkSwap(stk, st);
        }
        src = PhysLeaf(ST0, 0x5008);
        dst = PhysLeaf(ST0, 0x5008);
        r = TupMakeUnary(OPX_FSTP, before->u.h.type, dst, src, TupInsertBefore, before);
        TupAddImplicitDstsSrcs(r);
        X87StkPop(stk);
    }
}

// 10c30170  map every FP instruction of the block onto the x87 stack
void __fastcall ProcessBlock(FUNC* f, BLOCK* b)
{
    X87STK* stk = &FB(b)->stk;
    TUPLE* end = b->end;
    TUPLE* t = b->first->u.h.next;
    TUPLE* cur;
    TUPLE* r;
    unsigned op;

    for (;;) {
        do {
            cur = t;
            if (cur == end)
                return;
            t = cur->u.h.next;
        } while (!(cur->u.h.iflags & 1));
        op = cur->u.h.opcode;
        if (cur->u.ins.line != 0) {
            LineOffset = cur->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (op == OPILLEGAL) {
            cur->u.ins.prev->u.h.next = t;
            cur->u.h.next->u.ins.prev = cur->u.ins.prev;
            TupFree(cur);
            continue;
        }
        if (op - 1 <= 0x271 && FpOpHandler[op] != 0) {
            r = FpOpHandler[op](stk, f, b, cur);
            if (r != 0)
                TupAddImplicitDstsSrcs(r);
            continue;
        }
        if (op == 0 || op > 0x272 || !(Opcode_dope[op] & 0x2000)) {
            r = cur;
            switch (op) {
            case 0x294: r = processFMOV(stk, f, b, cur); break;
            case 0x298: r = processCALL(stk, f, b, cur); break;
            case 0x2c5:
            case 0x2c7: r = processEXITGOTO(stk, f, b, cur); break;
            case 0x2ce: r = processASM(stk, f, b, cur); break;
            case 0x2d9: r = processSIDEEFFECT(stk, f, b, cur); break;
            }
            if (r != 0)
                TupAddImplicitDstsSrcs(r);
            continue;
        }
        // an MMX instruction: the x87 stack must be empty (emms) unless it is a call-like sequence
        if (X87InstrRefsMmxReg(cur)) {
            if (cur->u.ins.seqno == 0) {
                while (stk->top > 0)
                    X87StkPop(stk);
            }
            else
                MdmEmitWarning(f, cur, 0x2da);
        }
    }
}

// 10c30350  does the MMX instruction name an MM0..MM7 register?
int __fastcall X87InstrRefsMmxReg(TUPLE* t)
{
    TUPLE* l;
    int dsts;

    if (!(Opcode_dope[t->u.h.opcode] & 0x2000))
        return 0;
    dsts = 0;
    l = t->u.instr.src;
    for (;;) {
        if (l == 0) {
            int was_dst = dsts;
            dsts = dsts + 1;
            if (was_dst)
                return 0;
            l = t->u.instr.dst;
            if (l == 0)
                return 0;
        }
        if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG && l->u.reg.reg->key >= 0x4c && l->u.reg.reg->key <= 0x53)
            return 1;
        l = l->u.h.next;
    }
}

// 10c303b0  inline asm: a GF0 result is pushed; the fp instructions inside get explicit ST operands
TUPLE* __fastcall processASM(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* l;
    TUPLE* u;

    for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG && l->u.reg.reg == RSYM(0x1f)) {
            X87StkPushGFx(stk, l);
            break;
        }
    }
    for (u = t->u.tl.list; u != 0; u = u->u.h.next) {
        if (u->u.h.opcode == 0x86 || u->u.h.opcode - 0x91 < 2) {
            TUPLE* s0 = u->u.instr.src;

            if (s0->u.h.next == 0) {
                int one = (s0->u.h.kind == TK_REG && s0->u.reg.reg->kind == SK_REG && (RegAttrib[s0->u.reg.reg->key] & 0x40) &&
                           s0->u.reg.reg->key == ST0);
                TUPLE* n = PhysLeaf(ST0 + one, 0x5008);

                TupAppendSrc(u, n);
            }
            s0 = u->u.instr.src;
            if (s0->u.h.kind == TK_REG && s0->u.reg.reg->kind == SK_REG && (RegAttrib[s0->u.reg.reg->key] & 0x40) &&
                s0->u.reg.reg->key == ST0) {
                TUPLE* s1 = s0->u.h.next;
                TUPLE* s2 = s1->u.h.next;

                u->u.instr.src = s1;
                s1->u.h.next = s0;
                s0->u.h.next = s2;
            }
        }
        TupAddImplicitDstsSrcs(u);
    }
    return t;
}

// 10c30510  emms: the mmx registers become free, the x87 stack must be empty
TUPLE* __fastcall processEMMS(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* r = TupFindDstRegInterf(t, RSYM(0x1f));

    if (r != 0) {
        SBV* gf0 = BvGF0ToGF7();
        SBV* st0;
        SbvMinus(gf0, (SBV*)r->u.set.value);
        if (t->u.ins.seqno != 0) {
            MdmEmitWarning(f, t, 0x2da);
            return t;
        }
        st0 = BvST0ToST7();
        SbvOr(st0, (SBV*)r->u.set.value);
        while (stk->top > 0)
            X87StkPop(stk);
    }
    return t;
}

// 10c30590  fld: push the destination GFx
TUPLE* __fastcall processEgFLD(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    X87StkPushGFx(stk, t->u.instr.dst);
    return t;
}

// 10c305b0  fsin/fcos-style unary op on ST0: the source GFx moves to ST0, the result renames it
TUPLE* __fastcall processEgFSIN(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* s0 = t->u.instr.src;
    int reg = s0->u.reg.reg->key;
    int st;

    if (RegAttrib[reg] & 0x10)
        reg -= 8;
    st = stk->gfToSt[GfNum(reg)];
    if (st != ST0)
        PrependFxchSTx(stk, t, st);
    s0->u.reg.reg = RSYM(ST0);
    X87StkRenameGFxToST0(stk, t->u.instr.dst);
    return t;
}

// 10c30610  fst/fstp to memory or to another GFx
__declspec(noinline) void __fastcall PrependFxchGFx(X87STK*, TUPLE*, TUPLE*);
TUPLE* __fastcall processEgFST(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* d;
    TUPLE* s;
    TUPLE* src;
    TUPLE* dst;
    unsigned op;

    if (validateInstructionIsMapped(t))
        return t;
    d = t->u.instr.dst;
    op = t->u.h.opcode;
    s = t->u.instr.src;
    PrependFxchGFx(stk, t, s);
    if (s->u.leaf.lflags2 & 0x10) {                         // last use: the value is popped
        if (d->u.h.kind == TK_REG && d->u.reg.reg->kind == SK_REG && (RegAttrib[d->u.reg.reg->key] & 0x30)) {
            X87StkMapGFxToSTx(stk, d);
            return t;
        }
        if (OpPopCount[op] == 0) {
            unsigned pop = OpPopForm[op];

            if (pop != 0) {
                t->u.h.opcode = pop;
                X87StkPop(stk);
                return t;
            }
            src = TupMakePhysReg(ST0, 0x5008);
            dst = TupMakePhysReg(ST0, 0x5008);
            TupAddImplicitDstsSrcs(TupMakeUnary(OPX_FSTP, 0x5008, dst, src, TupInsertAfter, t));
        }
        X87StkPop(stk);
    }
    return t;
}

// fadd / fsub families share the operand-form table walk
static __forceinline TUPLE* __fastcall processEgFArith(X87STK* stk, TUPLE* t, const FPARITHTAB* tab)
{
    TUPLE* s0;
    TUPLE* s1;
    TUPLE* d;
    int swapped = X87StkRaiseAndMapSrcsToST0X(stk, t, 1);
    int differ;
    int idx;
    int act;
    unsigned op;
    unsigned newop;

    s0 = t->u.instr.src;
    s1 = s0->u.h.next;
    d = t->u.instr.dst;
    if (LEAF_ST(s0) && LEAF_ST(s1))
        differ = LEAF_REGNO(s0) != LEAF_REGNO(s1);
    else
        differ = 1;
    op = t->u.h.opcode;
    idx = swapped ? 8 : 0;
    if (LEAF_ST(s1))
        idx += 4;
    if (s0->u.h.kind == TK_REG && (s0->u.leaf.lflags2 & 0x10))
        idx += 2;
    if (s1->u.h.kind == TK_REG && (s1->u.leaf.lflags2 & 0x10))
        idx += 1;
    if (tab[idx].swap != 0) {
        TUPLE* n = s1->u.h.next;

        t->u.instr.src = s1;
        s1->u.h.next = s0;
        s0->u.h.next = n;
        s0 = t->u.instr.src;
    }
    act = tab[idx].action;
    newop = op;
    if (act == 2) {
        if (differ)
            newop = OpPopForm[op];
    }
    else if (act == 3) {
        if (OpReverseForm[op] != 0)
            newop = OpReverseForm[op];
    }
    else if (act == 4) {
        if (OpReverseForm[op] != 0)
            newop = OpReverseForm[op];
        if (differ)
            newop = OpPopForm[newop];
    }
    t->u.h.opcode = newop;
    X87StkMapSTxToGFxAndPop(stk, t, s0, d);
    return t;
}

// 10c30700
TUPLE* __fastcall processEgFADD(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    return processEgFArith(stk, t, FaddTab);
}

// 10c30870
TUPLE* __fastcall processEgFSUB(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    return processEgFArith(stk, t, FsubTab);
}

// 10c309e0  fcom/fcomp/fucom...: compare the two sources and rewrite the compare and the branch that reads its flags
TUPLE* __fastcall processEgFCOM(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    int popped = 0;
    int mode = 1;
    TUPLE* br;
    TUPLE* leaf;
    TUPLE* s1;
    int idx;
    const FCOMFORM* form;
    int n;

    // the branch consuming the compare's flags, possibly through copies
    br = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &leaf);
    while (br != 0 && br->u.h.kind != TK_BRANCH)
        br = TupFindUseSym(br, br->u.instr.dst->u.reg.sym, &leaf);
    if (Module->arch >= 2) {
        unsigned cc = *(u8*)&br->u.h.type & 0xf;
        int bit0 = ((u8*)&br->u.h.type)[1] & 1;

        if (!bit0) {
            mode = (cc == 8 || cc == 10) ? 3 : 2;
        }
        else {
            mode = (cc == 7 || cc == 9) ? 3 : 2;
        }
    }
    if (X87StkRaiseAndMapSrcsToST0X(stk, t, mode))
        TupReverseCBranch(br);
    s1 = t->u.instr.src->u.h.next;
    idx = (Module->arch < 2) ? 0 : 0x20;
    if (t->u.h.opcode == 0xd1)
        idx += 0x10;
    if (s1->u.h.kind == TK_REG) {
        if (LEAF_ST(s1))
            idx += 8;
        if (LEAF_ST(s1) && LEAF_REGNO(s1) == 0x30)
            idx += 4;
    }
    if (t->u.instr.src->u.h.kind == TK_REG && (t->u.instr.src->u.leaf.lflags2 & 0x10))
        idx += 2;
    if (s1->u.h.kind == TK_REG && (s1->u.leaf.lflags2 & 0x10))
        idx += 1;
    if (FcomTab[idx].opcode == OPILLEGAL)
        idx &= ~0x20;
    form = &FcomTab[idx];
    if (form->fnstsw == 0) {
        // fcomi-less form: the compare writes ax (fnstsw) and the intermediate flag copies are deleted
        TUPLE* copy;
        SYM* sym;

        br = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &leaf);
        while (br != 0) {
            if (br->u.h.kind == TK_BRANCH)
                break;
            br->u.h.opcode = OPILLEGAL;
            br = TupFindUseSym(br, br->u.instr.dst->u.reg.sym, &leaf);
        }
        copy = TupCopy(br->u.instr.src->u.h.next);
        copy->u.reg.reg = RSYM(0x75);
        TupReplaceDst(t, t->u.instr.dst, copy);
        sym = copy->u.reg.sym;
        if (sym->base->equivNext == 0)
            sym->def = t;
        else
            SymSetSyDef(sym, t);
    }
    if (form->needTest != 0) {
        // the branch needs a parity test: fnstsw ax ; test ah, 0x44
        u8 cc = (((*(u8*)&br->u.h.type) & 0xf) == 1) + 0xd;
        TUPLE* flagSrc = br->u.instr.src->u.h.next;
        SYM* tmp1;
        SYM* tmp2;
        TUPLE* l1;
        TUPLE* l2;
        TUPLE* k;
        TUPLE* n1;
        TUPLE* n2;
        TUPLE* tl;

        tmp1 = SymAlloc(SK_TMP);
        tmp1->ty = 0x2001;
        tmp1->size = 1;
        tmp1->kind = SK_TMP;
        tmp1->base = tmp1;
        tmp1->alignCode = 1;
        l1 = RegLeafOf(tmp1, tmp1, 0x2001);
        n1 = TupMakeUnary(0xa6, 0x2001, l1, flagSrc, TupInsertBefore, br);
        l1->u.reg.sym->def = n1;
        n1->u.instr.src->u.reg.reg = RSYM(0x75);
        tl = n1->u.instr.dst;
        tl->u.reg.reg = RSYM(0x15);
        tmp2 = SymAlloc(SK_TMP);
        tmp2->ty = 0x9000;
        tmp2->size = 0;
        tmp2->kind = SK_TMP;
        tmp2->base = tmp2;
        tmp2->alignCode = 4;
        l2 = RegLeafOf(tmp2, RSYM(0x75), 0x9000);
        k = TupAlloc(TK_ICONST);
        k->u.h.opcode = OPICONST;
        k->u.h.type = 0x2001;
        k->u.icon.value = 0x44;
        n2 = TupMakeBinary(0x33, 0x2001, l2, tl, k, TupInsertBefore, br);
        l2->u.reg.sym->def = n2;
        TupReplaceSrc(br, flagSrc, l2);
        if (PogoFlag != 0) {
            u8* pg = (u8*)br->u.ins.x20.pogo;
            u8 a = pg[0x15];
            u8 c = *(u8*)&br->u.h.type & 0xf;

            if (TupCCUnsigned[a] != 0)
                a = TupCCUnsigned[a];
            if (TupCCUnsigned[c] != 0)
                c = TupCCUnsigned[c];
            if (a == c)
                pg[0x15] = cc;
            else
                pg[0x15] = TupCCInverse[cc];
        }
        *(u8*)&br->u.h.type = (u8)((*(u8*)&br->u.h.type & ~0xf) | cc);
    }
    t->u.h.opcode = form->opcode;
    n = popped;
    if (OpPopCount[form->opcode] == 1) {
        X87StkPop(stk);
        n++;
    }
    else if (OpPopCount[form->opcode] == 2) {
        X87StkPop(stk);
        X87StkPop(stk);
        n = 2;
    }
    if (form->extraPop == 0)
        return t;
    {
        TUPLE* l = TupCopy(s1);
        int st = s1->u.reg.reg->key;
        TUPLE* p;
        TUPLE* r;
        int st2;

        if (st != st - n)
            l->u.reg.reg = RSYM(st - n);
        for (p = t->u.h.next;
             p != 0 && p->u.h.kind != TK_BRANCH && p->u.h.opcode != 0xae && p->u.h.opcode != 0xa6 &&
             (p->u.h.opcode == 0x6e || p->u.h.opcode == OPILLEGAL);
             p = p->u.h.next)
            ;
        st2 = l->u.reg.reg->key;
        if (st2 != ST0) {
            PrependFxchSTx(stk, p, st2);
            l->u.reg.reg = RSYM(ST0);
        }
        r = TupMakeUnary(OPX_FSTP, 0x5008, PhysLeaf(ST0, 0x5008), PhysLeaf(ST0, 0x5008), TupInsertBefore, p);
        TupAddImplicitDstsSrcs(r);
        X87StkPop(stk);
    }
    return t;
}

// 10c310d0  call: the arguments are popped; an x87 result is pushed as a GFx or discarded
TUPLE* __fastcall processCALL(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* res = t->u.instr.dst;
    int n = X87StkOrderGFxSrc(stk, t);

    for (; n > 0; n--)
        X87StkPop(stk);
    if ((t->u.h.type & 0xf000) == 0x5000) {
        TUPLE* src;
        TUPLE* dst;
        if (res != 0 && (res->u.h.type & 0xf000) == 0x5000 && res->u.h.kind == TK_REG && LEAF_GF(res)) {
            X87StkPushGFx(stk, res);
            return t;
        }
        src = TupMakePhysReg(ST0, 0x5008);
        dst = TupMakePhysReg(ST0, 0x5008);
        TupAddImplicitDstsSrcs(TupMakeUnary(OPX_FSTP, 0x5008, dst, src, TupInsertAfter, t));
    }
    return t;
}

// 10c31190  function exit by goto: fstp the whole x87 stack
// LTCG inlined TupAlloc/RegLeafOf here in the original; write that inline shape out so a
// single-module /GL link (which cannot see tuple.obj) emits the same code.
#define ST0_LEAF(lv) do {                                                   \
    (lv) = TupSizeFreeList[0x20];                                           \
    if (lv) {                                                               \
        TupSizeFreeList[0x20] = (lv)->u.h.next;                             \
        memset((lv), 0, 0x20);                                              \
    } else if ((lv) = TupSizeFreeList[0x24]) {                              \
        TupSizeFreeList[0x24] = (lv)->u.h.next;                             \
        memset((lv), 0, 0x20);                                              \
    } else {                                                                \
        (lv) = (TUPLE*)getmem(0, 0x20);                                     \
    }                                                                       \
    (lv)->u.h.kind = TK_REG;                                                \
    (lv)->u.h.type = 0x5008;                                                \
    (lv)->u.h.opcode = OPREG;                                               \
    (lv)->u.reg.sym = RSYM(ST0);                                            \
    (lv)->u.reg.reg = RSYM(ST0);                                            \
} while (0)
TUPLE* __fastcall processEXITGOTO(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    while (stk->top > 0) {
        TUPLE* dst, *src, *r;

        ST0_LEAF(dst);
        ST0_LEAF(src);
        r = TupMakeUnary(OPX_FSTP, 0x5008, dst, src, TupInsertBefore, t);

        TupAddImplicitDstsSrcs(r);
        X87StkPop(stk);
    }
    return t;
}
#undef ST0_LEAF

// 10c31330  fmov: dispatch on the operand classes
TUPLE* __fastcall processFMOV(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    TUPLE* s = t->u.instr.src;

#define IS_IC(l) ((l)->u.h.type >> 12 >= 0xc && (l)->u.h.type >> 12 <= 0xf)

    if (d->u.h.kind == TK_REG) {
        if (d->u.leaf.lflags2 & 0x10) {                     // dead destination: drop the move
            t->u.ins.prev->u.h.next = t->u.h.next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
            return 0;
        }
        if (d->u.h.kind == TK_REG) {
            if (LEAF_GF(d)) {
                if (s->u.h.kind == TK_REG) {
                    if (LEAF_GF(s))
                        return processFMOV_GFd_GFs(stk, t);
                    if (LEAF_ST(s))
                        return processFMOV_GFd_STs(stk, t);
                }
                if (IS_IC(s))
                    return t;
                if (s->u.h.kind == TK_REG)
                    return t;
                return processFMOV_GFd_Mem(stk, t);
            }
            if (LEAF_ST(d)) {
                if (s->u.h.kind == TK_REG) {
                    if (LEAF_GF(s))
                        return processFMOV_STd_GFs(stk, t);
                    if (LEAF_ST(s))
                        return processFMOV_STd_STs(stk, t);
                }
                if (IS_IC(s))
                    return t;
                if (s->u.h.kind == TK_REG)
                    return t;
                return processFMOV_STd_Mem(stk, t);
            }
        }
    }
    else {
        if (IS_IC(d)) {
            if (s->u.h.kind == TK_REG && LEAF_GF(s))
                return t;
            if (s->u.h.kind == TK_REG && LEAF_ST(s))
                return t;
            return t;
        }
        if (s->u.h.kind == TK_REG) {
            if (LEAF_GF(s))
                return processFMOV_Mem_GFs(stk, t);
            if (LEAF_ST(s))
                return processFMOV_STd_STs(stk, t);
        }
        if (!IS_IC(s) && s->u.h.kind != TK_REG)
            return processFMOV_STd_Mem(stk, t);
    }
    return t;
#undef IS_IC
}

// 10c31650  fmov GFd <- GFs
TUPLE* __fastcall processFMOV_GFd_GFs(X87STK* stk, TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    TUPLE* s = t->u.instr.src;
    int dreg = d->u.reg.reg->key;
    int sreg;
    int dst_st;
    int src_st;

    if (RegAttrib[dreg] & 0x10)
        dreg -= 8;
    dst_st = stk->gfToSt[GfNum(dreg)];
    sreg = s->u.reg.reg->key;
    if (RegAttrib[sreg] & 0x10)
        sreg -= 8;
    src_st = stk->gfToSt[GfNum(sreg)];
    if (RegSym[dreg].base != RegSym[sreg].base) {
        if (!(s->u.leaf.lflags2 & 0x10)) {                  // source stays alive: a real copy
            if (!(RegAttrib[dst_st] & 0x40)) {              // destination not on the stack: fld
                X87StkMapGFxToSTx(stk, s);
                X87StkPushGFx(stk, d);
                t->u.h.opcode = OPX_FLD;
                t->u.h.type = s->u.h.type;
                return t;
            }
            PrependFxchGFx(stk, t, s);                      // destination on the stack: fst into it
            X87StkMapGFxToSTx(stk, d);
            t->u.h.opcode = OPX_FST;
            t->u.h.type = d->u.h.type;
            return t;
        }
        // the source dies here
        if (!(RegAttrib[dst_st] & 0x40)) {                  // destination not on the stack: rename the register
            TUPLE* def;
            TUPLE* leaf;
            TUPLE* use;
            TUPLE* dcopy = d;

            if (!(TKBIT(s) & TK_SYMREF_MASK) || s->u.reg.sym->kind != SK_TMP || (def = s->u.reg.sym->def) == 0) {
                if (d->u.h.kind == TK_REG && d->u.reg.sym->kind == SK_TMP && d->u.reg.sym->def != 0 &&
                    (use = TupFindUseSym(t, d->u.reg.sym, &leaf)) != 0) {
                    dcopy = TupCopy(s);
                    dcopy->u.leaf.lflags2 = (u8)((dcopy->u.leaf.lflags2 & ~0x10) | (leaf->u.leaf.lflags2 & 0x10));
                    dcopy->u.reg.reg = RSYM(dreg);
                    TupReplaceSrc(use, leaf, dcopy);
                }
                stk->stToGf[STK_SLOT(stk, src_st)] = dreg;
                stk->gfToSt[GfNum(dreg)] = src_st;
                stk->gfLeaf[GfNum(dreg)] = TupCopy(dcopy);
                stk->liveMask |= 1u << GfNum(dreg);
                stk->gfToSt[GfNum(sreg)] = 0;
                stk->gfLeaf[GfNum(sreg)] = 0;
            }
            else {
                int defreg = def->u.instr.dst->u.reg.reg->key;
                TUPLE* nd = TupCopy(d);
                SYM* sym;

                nd->u.reg.reg = RSYM(defreg);
                TupReplaceDst(def, def->u.instr.dst, nd);
                sym = nd->u.reg.sym;
                if (sym->def != 0) {
                    if (sym->base->equivNext == 0)
                        sym->def = def;
                    else
                        SymSetSyDef(sym, def);
                }
                stk->stToGf[STK_SLOT(stk, src_st)] = dreg;
                stk->gfToSt[GfNum(dreg)] = src_st;
                stk->gfLeaf[GfNum(dreg)] = TupCopy(d);
                stk->liveMask |= 1u << GfNum(dreg);
                stk->gfToSt[GfNum(sreg)] = 0;
                stk->gfLeaf[GfNum(sreg)] = 0;
            }
            stk->liveMask &= ~(1u << GfNum(sreg));
            t->u.ins.prev->u.h.next = t->u.h.next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
            return 0;
        }
        // the destination is on the stack: store the source into its slot and pop
        PrependFxchGFx(stk, t, s);
        X87StkPop(stk);
        stk->gfLeaf[GfNum(dreg)] = TupCopy(d);
        d->u.reg.reg = RSYM(stk->gfToSt[GfNum(dreg)]);
        t->u.h.opcode = OPX_FSTP;
        t->u.h.type = d->u.h.type;
        TupAppendDst(t, TupMakePhysReg(ST0, 0x5008));
        return t;
    }
    // same register: the move is redundant
    {
        TUPLE* def;
        TUPLE* leaf;
        TUPLE* use;

        if (!(TKBIT(s) & TK_SYMREF_MASK) || s->u.reg.sym->kind != SK_TMP || (def = s->u.reg.sym->def) == 0) {
            if (d->u.h.kind == TK_REG && d->u.reg.sym->kind == SK_TMP && d->u.reg.sym->def != 0 &&
                (use = TupFindUseSym(t, d->u.reg.sym, &leaf)) != 0) {
                TUPLE* c = TupCopy(s);

                c->u.leaf.lflags2 = (u8)((c->u.leaf.lflags2 & ~0x10) | (leaf->u.leaf.lflags2 & 0x10));
                if (use->u.h.opcode == OPSIDEEFFECT)
                    c->u.reg.sym->fl7 |= 4;
                TupReplaceSrc(use, leaf, c);
                goto remove;
            }
        }
        else {
            int defreg = def->u.instr.dst->u.reg.reg->key;
            TUPLE* nd = TupCopy(d);
            SYM* sym;

            nd->u.reg.reg = RSYM(defreg);
            TupReplaceDst(def, def->u.instr.dst, nd);
            sym = nd->u.reg.sym;
            if (sym->def != 0) {
                if (sym->base->equivNext == 0)
                    sym->def = def;
                else
                    SymSetSyDef(sym, def);
            }
        }
        stk->gfLeaf[GfNum(sreg)] = TupCopy(d);
remove:
        t->u.ins.prev->u.h.next = t->u.h.next;
        t->u.h.next->u.ins.prev = t->u.ins.prev;
        TupFree(t);
        return 0;
    }
}

// 10c31c60  fmov GFd <- STs
TUPLE* __fastcall processFMOV_GFd_STs(X87STK* stk, TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    TUPLE* s = t->u.instr.src;
    int reg = d->u.reg.reg->key;

    if (RegAttrib[reg] & 0x10)
        reg -= 8;
    if (RegAttrib[stk->gfToSt[GfNum(reg)]] & 0x40)
        PrependKillGFx(stk, t, d);
    X87StkPushGFx(stk, d);
    t->u.h.opcode = OPX_FLD;
    t->u.h.type = s->u.h.type;
    return t;
}

// 10c31cd0  fmov GFd <- memory: fld, or fld1/fldz when the memory is a known constant
TUPLE* __fastcall processFMOV_GFd_Mem(X87STK* stk, TUPLE* t)
{
    TUPLE* s = t->u.instr.src;
    TUPLE* d = t->u.instr.dst;
    int reg = d->u.reg.reg->key;

    if (RegAttrib[reg] & 0x10)
        reg -= 8;
    if (RegAttrib[stk->gfToSt[GfNum(reg)]] & 0x40)
        PrependKillGFx(stk, t, d);
    X87StkPushGFx(stk, d);
    if (s->u.h.kind == TK_SYM && s->u.h.opcode == OPGLOBAL && !(s->u.leaf.lflags & 0x40)) {
        SSR* ssr = s->u.sym.u.ssr;
        void* fv = MscFindFloatValue(*(SSR**)ssr, *(int*)((char*)ssr + 0x20), *(int*)((char*)ssr + 0x24));

        if (fv != 0) {
            if (_FMcompare(fv, 1, &Flzero) != 0) {
                if (!(~(CurFunc->pragstat >> 12) & 1) == 0 || !_FMexact_match(&Flnegzero, fv))
                    t->u.h.opcode = OPX_FLDZ;
            }
            else if (_FMcompare(fv, 1, &Flone) != 0)
                t->u.h.opcode = OPX_FLD1;
        }
    }
    if (t->u.h.opcode == OPX_FMOV)
        t->u.h.opcode = OPX_FLD;
    t->u.h.type = s->u.h.type;
    if ((TKBIT(d) & TK_SYMREF_MASK) && d->u.reg.sym->def != 0 && (s->u.leaf.lflags & 0x40)) {
        TUPLE* leaf;
        TUPLE* use = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &leaf);

        if (use->u.h.opcode == OPSIDEEFFECT && !(((u8*)use)[0x30] & 4)) {
            TUPLE* r = EmitFstpST0After(t);

            X87StkPop(stk);
            return r;
        }
    }
    return t;
}

// 10c31e70  fmov STd <- GFs
TUPLE* __fastcall processFMOV_STd_GFs(X87STK* stk, TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    TUPLE* s = t->u.instr.src;
    int reg = s->u.reg.reg->key;

    if (RegAttrib[reg] & 0x10)
        reg -= 8;
    if (d->u.reg.reg->key == stk->gfToSt[GfNum(reg)]) {     // already there: drop the move
        t->u.ins.prev->u.h.next = t->u.h.next;
        t->u.h.next->u.ins.prev = t->u.ins.prev;
        TupFree(t);
        return 0;
    }
    PrependFxchGFx(stk, t, s);
    if (s->u.leaf.lflags2 & 0x10) {
        t->u.h.opcode = OPX_FSTP;
        X87StkPop(stk);
        TupAppendDst(t, PhysLeaf(ST0, 0x5008));
        t->u.h.type = d->u.h.type;
        return t;
    }
    t->u.h.opcode = OPX_FST;
    t->u.h.type = d->u.h.type;
    return t;
}

// 10c31f50  fmov STd <- memory, fmov memory <- memory (same code): fld the source, fstp into the destination
TUPLE* __fastcall processFMOV_STd_Mem(X87STK* stk, TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    TUPLE* s = t->u.instr.src;
    TY ty = t->u.h.type;
    TUPLE* r;

    r = TupMakeUnary(OPX_FLD, s->u.h.type, PhysLeaf(ST0, ty), s, TupInsertBefore, t);
    TupAddImplicitDstsSrcs(r);
    TupReplaceSrc(t, s, PhysLeaf(ST0, t->u.h.type));
    t->u.h.opcode = OPX_FSTP;
    t->u.h.type = d->u.h.type;
    TupAppendDst(t, PhysLeaf(ST0, 0x5008));
    return t;
}

// 10c32000  fmov memory <- GFs
TUPLE* __fastcall processFMOV_Mem_GFs(X87STK* stk, TUPLE* t)
{
    TUPLE* s = t->u.instr.src;
    int reg = s->u.reg.reg->key;
    int st;

    if (RegAttrib[reg] & 0x10)
        reg -= 8;
    st = stk->gfToSt[GfNum(reg)];
    if (st != ST0)
        PrependFxchSTx(stk, t, st);
    s->u.reg.reg = RSYM(ST0);
    if (s->u.leaf.lflags2 & 0x10) {
        t->u.h.opcode = OPX_FSTP;
        X87StkPop(stk);
        TupAppendDst(t, PhysLeaf(ST0, 0x5008));
        t->u.h.type = t->u.instr.dst->u.h.type;
        return t;
    }
    t->u.h.opcode = OPX_FST;
    t->u.h.type = t->u.instr.dst->u.h.type;
    return t;
}

// 10c320c0  fmov STd <- STs, fmov memory <- STs (same code)
TUPLE* __fastcall processFMOV_STd_STs(X87STK* stk, TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    TUPLE* s = t->u.instr.src;
    int st = s->u.reg.reg->key;

    if (st != ST0)
        PrependFxchSTx(stk, t, st);
    if (s->u.leaf.lflags2 & 0x10) {
        t->u.h.opcode = OPX_FSTP;
        X87StkPop(stk);
        TupAppendDst(t, PhysLeaf(ST0, 0x5008));
        t->u.h.type = d->u.h.type;
        return t;
    }
    t->u.h.opcode = OPX_FST;
    t->u.h.type = d->u.h.type;
    return t;
}

// 10c32140  float <-> integer conversions
TUPLE* __fastcall processFCVT(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* s = t->u.instr.src;
    TUPLE* d = t->u.instr.dst;

    if (((1 << (d->u.h.type >> 12)) & 0x1e) != 0) {         // FP destination
        __pragma(inline_depth(0))
        PrependFxchGFx(stk, t, s);
        __pragma(inline_depth())
        if (s->u.leaf.lflags2 & 0x10) {
            t->u.h.opcode = 0x5b;
            X87StkPop(stk);
            TupAppendDst(t, PhysLeaf(ST0, 0x5008));
            return t;
        }
        t->u.h.opcode = 0x5a;
        return t;
    }
    if ((1 << (s->u.h.type >> 12)) & 0x1e) {
        X87StkPushGFx(stk, d);
        t->u.h.opcode = 0x56;
        s->u.leaf.lflags &= ~0x40;
    }
    return t;
}

// 10c321f0  fsincos-style op (0x91): two sources in ST0/ST1, two results; GFx dst0 takes ST0, ST1 is an implicit dst
TUPLE* __fastcall processMiscFP(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* s0;
    TUPLE* d0;

    if (t->u.h.opcode != 0x91)
        return t;
    s0 = t->u.instr.src;
    d0 = t->u.instr.dst;
    X87StkRaiseGFxyToST01(stk, t, s0, s0->u.h.next);
    X87StkPop(stk);
    TupAppendDst(t, PhysLeaf(ST0, 0x5008));
    if (d0->u.h.kind == TK_REG) {
        X87StkRenameGFxToST0(stk, d0);
        return t;
    }
    TupAddImplicitDstsSrcs(TupMakeUnary(OPX_FSTP, t->u.h.type, d0, PhysLeaf(ST0, 0x5008), TupInsertAfter, t));
    X87StkPop(stk);
    TupAppendDst(t, PhysLeaf(0x30, 0x5008));
    return t;
}

// 10c322d0  an artificial side effect that names a GFx: pop it, or drop the use when the GFx is not on the stack
TUPLE* __fastcall processSIDEEFFECT(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;

    if (d != 0) {
        if (d->u.h.kind == TK_REG && d->u.reg.reg->kind == SK_REG) {
            int reg = d->u.reg.reg->key;

            if (RegAttrib[reg] & 0x30) {
                TUPLE* leaf;
                TUPLE* use;

                if (RegAttrib[reg] & 0x10)
                    reg -= 8;
                if (!(RegAttrib[stk->gfToSt[GfNum(reg)]] & 0x40)) {
                    use = TupFindUseSym(t, d->u.reg.sym, &leaf);
                    TupRemoveSrc(use, leaf);
                    TupRemove(t);
                    return 0;
                }
            }
        }
    }
    else {
        TUPLE* s = t->u.instr.src;
        TUPLE* def;

        if (s != 0 && s->u.h.kind == TK_REG && LEAF_GF(s) &&
            (((u8*)t)[0x30] & 4 || (def = s->u.reg.sym->def) == 0 || def->u.h.opcode != OPX_FLD ||
             !(def->u.instr.src->u.leaf.lflags & 0x40)))
            X87StkPop(stk);
    }
    return t;
}

// 10c323b0  fnop, ftst, fxch: nothing to do (three names, one body)
TUPLE* __fastcall processEgFNOP(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    return t;
}

// 10c323c0  fpatan: pops both sources, pushes the result
TUPLE* __fastcall processEgFATAN(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* d1 = t->u.instr.dst;
    TUPLE* d2 = d1->u.h.next;
    TUPLE* leaf;

    X87StkOrderGFxSrc(stk, t);
    X87StkPop(stk);
    X87StkPop(stk);
    X87StkPushGFx(stk, d1);
    TupFindUseSym(t, d2->u.reg.sym, &leaf);
    d2->u.reg.reg = RSYM(ST0);
    leaf->u.reg.reg = RSYM(ST0);
    return t;
}

// 10c32410  fptan: the result is st0 with 1.0 pushed after it; the pushed 1.0 is popped again
__forceinline static TUPLE* EmitFstpST0AfterFTAN(TUPLE* where)
{
    TUPLE* src = PhysLeaf(ST0, 0x5008);
    TUPLE* dst = PhysLeaf(ST0, 0x5008);

    return TupAddImplicitDstsSrcs(TupMakeUnary(OPX_FSTP, 0x5008, dst, src, TupInsertAfter, where));
}
TUPLE* __fastcall processEgFTAN(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    TUPLE* s = t->u.instr.src;
    int reg = s->u.reg.reg->key;
    int st;

    if (RegAttrib[reg] & 0x10)
        reg -= 8;
    st = stk->gfToSt[GfNum(reg)];
    s->u.reg.reg = RSYM(ST0);
    if (st != ST0)
        PrependFxchSTx(stk, t, st);
    ProcessAnST0Result(stk, d, EmitFstpST0AfterFTAN(t));
    return t;
}

// 10c324d0  the instruction left its result in st0 as GFx d: rename it, or pop it into d's home
TUPLE* __fastcall ProcessAnST0Result(X87STK* stk, TUPLE* d, TUPLE* after)
{
    TUPLE* r;

    if (d->u.h.kind == TK_REG && LEAF_GF(d)) {
        X87StkRenameGFxToST0(stk, d);
        return 0;
    }
    X87StkPop(stk);
    r = TupMakeUnary(OPX_FSTP, d->u.h.type, d, PhysLeaf(ST0, 0x5008), TupInsertAfter, after);
    return TupAddImplicitDstsSrcs(r);
}

// 10c32550  successors that are not mapped yet take b's exit stack as their entry stack and join the worklist
BLOCK* __fastcall PropagateBlocksLiveOnExit(FUNC* f, BLOCK* b, BLOCK* next)
{
    GREDGE* e;

    for (e = b->n.succs; e != 0; e = e->next_succ) {
        BLOCK* s = (BLOCK*)e->dst;

        if (FB(s)->f28 == 0) {
            if (FB(s)->entry.mapped != 0) {
                if (b == s) {
                    if (X87StkEQ(&FB(b)->stk, &FB(s)->entry) == 0)
                        goto adjust;
                }
                goto check;
            }
adjust:
            {
                BLOCK* air = InsertExitToEntryAdjustments(f, b, (ARC*)e, s);

                X87StkCopy(&FB(air)->stk, &FB(s)->entry);
                FB(s)->entry.wantMask = FB(air)->stk.wantMask;
                FB(s)->entry.mapped = 1;
                if (FB(s)->f2c == 0) {
                    FB(s)->wlNext = (FPBLK*)next;
                    next = s;
                }
            }
        }
        else {
check:
            if (X87StkEQ(&FB(b)->stk, &FB(s)->entry) == 0)
                ICE(0x1646);
        }
    }
    return next;
}

// 10c32630  per block, walking backwards: mark each GFx source that is its last use (lflags2 & 0x10)
void __fastcall SetGFxLifeAndDeath(FUNC* f)
{
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        u32 live;

        if (FB(b)->hasFP == 0)
            continue;
        live = FB(b)->stk.wantMask;
        for (t = b->end->u.ins.prev; t != b->first; t = t->u.ins.prev) {
            TUPLE* l;

            if (!(t->u.h.iflags & 1))
                continue;
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_REG && LEAF_GF(l)) {
                    int g = l->u.reg.reg->base->key;

                    if (live & (1u << GfNum(g))) {
                        l->u.leaf.lflags2 &= ~0x10;
                        live &= ~(1u << GfNum(g));
                    }
                    else
                        l->u.leaf.lflags2 |= 0x10;
                }
            }
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_REG && LEAF_GF(l)) {
                    int g = l->u.reg.reg->base->key;

                    if (live & (1u << GfNum(g)))
                        l->u.leaf.lflags2 &= ~0x10;
                    else {
                        live |= 1u << GfNum(g);
                        l->u.leaf.lflags2 |= 0x10;
                    }
                }
            }
        }
    }
}

// 10c32780  is every operand of the instruction already mapped to an ST register?
int __fastcall validateInstructionIsMapped(TUPLE* t)
{
    unsigned op = t->u.h.opcode;
    int ok = (op != OPX_FMOV);
    TUPLE* l;
    TUPLE* dsts;

    for (l = t->u.instr.src; l != 0; l = l->u.h.next)
        if (!validateSrcIsMapped(l, t))
            ok = 0;
    dsts = t->u.instr.dst;
    for (l = dsts; l != 0; l = l->u.h.next) {
        if ((l->u.h.type & 0xf000) == 0x5000 && l->u.h.kind == TK_REG) {
            int bad = (LEAF_GF(l) && op != OPSIDEEFFECT);

            if (bad)
                ok = 0;
        }
    }
    if (op != 0 && op < 0x273 && FpOpHandler[op] == processEgFLD &&
        (dsts->u.h.kind != TK_REG || !LEAF_PHYS(dsts) || !(RegAttrib[LEAF_REGNO(dsts)] & 0x40) || LEAF_REGNO(dsts) != ST0))
        return 0;
    return ok;
}

// 10c32850  an x87 source operand that is a GFx (not ST) and not a side-effect's operand is unmapped
__declspec(noinline) int __fastcall validateSrcIsMapped(TUPLE* l, TUPLE* t)
{
    TUPLE* def;

    if ((l->u.h.type & 0xf000) == 0x5000 && l->u.h.kind == TK_REG && LEAF_PHYS(l) &&
        !(RegAttrib[LEAF_REGNO(l)] & 0x40) && (RegAttrib[LEAF_REGNO(l)] & 0x30) && t->u.h.opcode != OPSIDEEFFECT &&
        (l->u.reg.sym->kind != SK_TMP || (def = l->u.reg.sym->def) == 0 || def->u.h.opcode != OPSIDEEFFECT))
        return 0;
    return 1;
}

// 10c328d0  copy a stack model; the leaf copies are made afresh
void __fastcall X87StkCopy(X87STK* src, X87STK* dst)
{
    int i;

    dst->mapped = src->mapped;
    dst->liveMask = src->liveMask;
    dst->top = src->top;
    for (i = 0; i < 8; i++) {
        dst->gfToSt[i] = src->gfToSt[i];
        dst->gfLeaf[i] = src->gfLeaf[i] ? TupCopy(src->gfLeaf[i]) : 0;
        dst->stToGf[i] = src->stToGf[i];
    }
}

// 10c32920  same depth and the same GFx in every slot, with equal leaves?
int __fastcall X87StkEQ(X87STK* a, X87STK* b)
{
    unsigned st;

    if (a->top != b->top)
        return 0;
    for (st = ST0; st < (unsigned)(a->top + ST0); st++) {
        int ga = a->stToGf[STK_SLOT(a, st)];
        int gb = b->stToGf[STK_SLOT(b, st)];
        int ia;
        int ib;

        if (ga != gb)
            return 0;
        ib = GfNum(gb);
        ia = GfNum(ga);
        if (a->gfToSt[ia] != b->gfToSt[ib])
            return 0;
        if (TupCmpLeafs(a->gfLeaf[ia], b->gfLeaf[ib]) != 0)
            return 0;
    }
    return 1;
}

// 10c329c0  rewrite a GFx leaf to the ST register it is mapped to
void __fastcall X87StkMapGFxToSTx(X87STK* stk, TUPLE* l)
{
    if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG) {
        int reg = l->u.reg.reg->key;

        if (RegAttrib[reg] & 0x30) {
            if (RegAttrib[reg] & 0x10)
                reg -= 8;
            l->u.reg.reg = RSYM(stk->gfToSt[GfNum(reg)]);
        }
    }
}

// 10c32a20  the op consumed its sources (popping 0, 1 or 2 slots) and left its result in dst's GFx
void __fastcall X87StkMapSTxToGFxAndPop(X87STK* stk, TUPLE* t, TUPLE* src, TUPLE* dst)
{
    int st = src->u.reg.reg->key;
    int old = stk->stToGf[STK_SLOT(stk, st)];
    int dreg = dst->u.reg.reg->key;
    int slot = st;
    int pop = OpPopCount[t->u.h.opcode] - 1;

    if (RegAttrib[dreg] & 0x10)
        dreg -= 8;
    if (pop == 0) {
        X87StkPop(stk);
        slot = st - 1;
    }
    else if (pop - 1 == 0) {
        X87StkPop(stk);
        X87StkPop(stk);
        slot = st - 2;
    }
    stk->gfToSt[GfNum(old)] = 0;
    stk->gfLeaf[GfNum(old)] = 0;
    stk->liveMask &= ~(1u << GfNum(old));
    stk->stToGf[STK_SLOT(stk, slot)] = dreg;
    stk->gfToSt[GfNum(dreg)] = slot;
    stk->gfLeaf[GfNum(dreg)] = TupCopy(dst);
    stk->liveMask |= 1u << GfNum(dreg);
    dst->u.reg.reg = RSYM(st);
}

// 10c32b80  reorder the stack (with fxch before t) so the GFx sources of t sit in ST0, ST1, ... in operand order;
// returns how many sources are on the stack
int __fastcall X87StkOrderGFxSrc(X87STK* stk, TUPLE* t)
{
    X87STK tmp;
    int count = 0;
    int swaps = 0;
    TUPLE* l;
    unsigned st;

    X87StkCopy(stk, &tmp);
    l = t->u.instr.src;
    if (l != 0) {
        st = ST0;
        do {
            if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG) {
                int reg = l->u.reg.reg->key;

                if (RegAttrib[reg] & 0x30) {
                    unsigned cur;

                    if (RegAttrib[reg] & 0x10)
                        reg -= 8;
                    cur = tmp.gfToSt[GfNum(reg)];
                    if (RegAttrib[cur] & 0x40) {
                        if (st < cur) {
                            unsigned a = STK_SLOT(&tmp, st);
                            int other = tmp.stToGf[a];

                            tmp.stToGf[a] = tmp.stToGf[STK_SLOT(&tmp, cur)];
                            tmp.stToGf[STK_SLOT(&tmp, cur)] = other;
                            tmp.gfToSt[GfNum(reg)] = st;
                            swaps++;
                            tmp.gfToSt[GfNum(other)] = cur;
                        }
                        count++;
                        st++;
                    }
                }
            }
            l = l->u.h.next;
        } while (l != 0);
        if (swaps != 0 && (st = stk->top + 0x2e) >= 0x2f) {
            unsigned k = (st - tmp.top) + 1;

            do {
                int want = tmp.stToGf[k & 7];

                if (RegSym[stk->stToGf[STK_SLOT(stk, st)]].base != RegSym[want].base) {
                    int wst = stk->gfToSt[GfNum(want)];

                    if (wst != ST0)
                        PrependFxchSTx(stk, t, wst);
                    if (st != ST0)
                        PrependFxchSTx(stk, t, st);
                }
                st--;
                k--;
            } while (st >= ST0);
        }
    }
    for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG) {
            int reg = l->u.reg.reg->key;

            if (RegAttrib[reg] & 0x30) {
                if (RegAttrib[reg] & 0x10)
                    reg -= 8;
                l->u.reg.reg = RSYM(stk->gfToSt[GfNum(reg)]);
            }
        }
    }
    return count;
}

// 10c32db0  pop the top of the model
void __fastcall X87StkPop(X87STK* stk)
{
    int reg = stk->stToGf[(8 - stk->top) % 8];
    int i;

    stk->gfLeaf[GfNum(reg)] = 0;
    stk->gfToSt[GfNum(reg)] = 0;
    stk->stToGf[(8 - stk->top) % 8] = 0;
    stk->liveMask &= ~(1u << GfNum(reg));
    stk->top--;
    for (i = 0; i < 8; i++)
        if (stk->gfToSt[i] != 0)
            stk->gfToSt[i]--;
}

// 10c32ec0  push the GFx of leaf l: it becomes ST0 and every mapped ST number goes up by one
void __fastcall X87StkPushGFx(X87STK* stk, TUPLE* l)
{
    int reg;
    unsigned r;
    int* pst;
    TUPLE* gf;

    stk->top++;
    for (r = 0x1f; r <= 0x26; r++) {
        pst = &stk->gfToSt[GfNum(r)];
        if (RegAttrib[*pst] & 0x40)
            (*pst)++;
    }
    reg = l->u.reg.reg->key;
    if (RegAttrib[reg] & 0x10)
        reg -= 8;
    stk->stToGf[(8 - stk->top) % 8] = reg;
    stk->gfToSt[GfNum(reg)] = ST0;
    gf = TupCopy(l);
    stk->gfLeaf[GfNum(reg)] = gf;
    stk->liveMask |= 1u << GfNum(reg);
    l->u.reg.reg = RSYM(ST0);
}

// 10c33030  get leaves x and y into ST0 and ST1 (fxch as needed), rewriting both leaves
void __fastcall X87StkRaiseGFxyToST01(X87STK* stk, TUPLE* before, TUPLE* x, TUPLE* y)
{
    int rx = x->u.reg.reg->key;
    int ry = y->u.reg.reg->key;
    int stx;
    int sty;

    if (RegAttrib[rx] & 0x10)
        rx -= 8;
    if (RegAttrib[ry] & 0x10)
        ry -= 8;
    stx = stk->gfToSt[GfNum(rx)];
    sty = stk->gfToSt[GfNum(ry)];
    if (stx == ST0) {
        if (sty == 0x30) {
            X87StkMapGFxToSTx(stk, x);
            X87StkMapGFxToSTx(stk, y);
            return;
        }
    }
    else if (sty == 0x30) {
        PrependFxchGFx(stk, before, x);
        X87StkMapGFxToSTx(stk, y);
        return;
    }
    PrependFxchGFx(stk, before, y);
    PrependFxchSTx(stk, before, 0x30);
    y->u.reg.reg = RSYM(0x30);
    PrependFxchGFx(stk, before, x);
}

// 10c33100  put the two sources of t on the top of the stack in the order mode asks for (0 as is, 1 either,
// 2 .., 3 swap the operands first); returns whether the operands ended up swapped
int __fastcall X87StkRaiseAndMapSrcsToST0X(X87STK* stk, TUPLE* t, int mode)
{
    TUPLE* s0 = 0;
    TUPLE* s1 = 0;
    TUPLE* p;
    int st0;
    int st1;
    int same;

    if (mode == 3) {
        TUPLE* a = t->u.instr.src;
        TUPLE* b2 = a->u.h.next;
        TUPLE* c = b2->u.h.next;

        t->u.instr.src = b2;
        b2->u.h.next = a;
        a->u.h.next = c;
    }
    X87StkMapSrcsToSTxy(stk, t);
    p = t->u.instr.src;
    if (p->u.h.kind == TK_REG && LEAF_ST(p))
        s0 = p;
    if (p->u.h.next != 0 && p->u.h.next->u.h.kind == TK_REG && LEAF_ST(p->u.h.next))
        s1 = p->u.h.next;
    if (s0 == 0) {
        if (s1 == 0)
            return 0;
        st1 = LEAF_REGNO(s1);
        if (st1 != ST0) {
            PrependFxchSTx(stk, t, st1);
            s1->u.reg.reg = RSYM(ST0);
            p = t->u.instr.src;
        }
        goto swap;
    }
    if (s1 == 0) {
        if (LEAF_REGNO(s0) != ST0)
            PrependFxchSrc(stk, t, s0);
        return mode == 3;
    }
    st0 = LEAF_REGNO(s0);
    st1 = LEAF_REGNO(s1);
    same = (st0 == st1);
    if (st0 == ST0) {
        if (mode == 0 && !(s0->u.leaf.lflags2 & 0x10) && (s1->u.leaf.lflags2 & 0x10)) {
            PrependFxchSrc(stk, t, s1);
            if (same)
                s1->u.reg.reg = s0->u.reg.reg;
            p = t->u.instr.src;
            goto swap;
        }
        return mode == 3;
    }
    if (st1 == ST0) {
        if (mode != 1) {
            unsigned r = PrependFxchSrc(stk, t, s0);

            s1->u.reg.reg = RSYM(r);
            return mode == 3;
        }
        p = t->u.instr.src;
        goto swap;
    }
    if (mode == 1 && !(s0->u.leaf.lflags2 & 0x10) && (s1->u.leaf.lflags2 & 0x10)) {
        PrependFxchSrc(stk, t, s1);
        if (same)
            s1->u.reg.reg = s0->u.reg.reg;
        p = t->u.instr.src;
        goto swap;
    }
    PrependFxchSrc(stk, t, s0);
    if (same)
        s1->u.reg.reg = s0->u.reg.reg;
    return mode == 3;
swap:
    {
        TUPLE* q = p->u.h.next;
        TUPLE* r = q->u.h.next;

        t->u.instr.src = q;
        q->u.h.next = p;
        p->u.h.next = r;
    }
    return 1;
}

// 10c332e0  rewrite every GFx source of t to the ST register it is mapped to
void __fastcall X87StkMapSrcsToSTxy(X87STK* stk, TUPLE* t)
{
    TUPLE* l;

    for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG && (RegAttrib[l->u.reg.reg->key] & 0x30)) {
            int st = X87StkWhichStxDoesSrcMapTo(stk, l);

            l->u.reg.reg = RSYM(st);
        }
    }
}

// 10c33330  the ST register a GFx leaf is mapped to (0 if it is not a GFx)
__declspec(noinline) unsigned long __fastcall X87StkWhichStxDoesSrcMapTo(X87STK* stk, TUPLE* l)
{
    if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG) {
        int reg = l->u.reg.reg->key;

        if (RegAttrib[reg] & 0x30) {
            if (RegAttrib[reg] & 0x10)
                reg -= 8;
            return stk->gfToSt[GfNum(reg)];
        }
    }
    return 0;
}

// 10c33390  the GFx of leaf l now lives in ST0 (replacing whatever was in ST0)
void __fastcall X87StkRenameGFxToST0(X87STK* stk, TUPLE* l)
{
    int reg = l->u.reg.reg->key;

    if (RegAttrib[reg] & 0x10)
        reg += -8;
    if (stk->stToGf[(8 - stk->top) % 8] != 0) {
        int old = stk->stToGf[(8 - stk->top) % 8];

        stk->stToGf[(8 - stk->top) % 8] = 0;
        stk->gfToSt[GfNum(old)] = 0;
        stk->gfLeaf[GfNum(old)] = 0;
        stk->liveMask &= ~(1u << GfNum(old));
    }
    stk->stToGf[(8 - stk->top) % 8] = reg;
    stk->gfToSt[GfNum(reg)] = ST0;
    stk->gfLeaf[GfNum(reg)] = TupCopy(l);
    stk->liveMask |= 1u << GfNum(reg);
    l->u.reg.reg = RSYM(ST0);
}

// 10c334c0  exchange ST0 and ST(st) in the model
void __fastcall X87StkSwap(X87STK* stk, unsigned long st)
{
    int* p = &stk->stToGf[STK_SLOT(stk, st)];
    int a = *p;
    int b = stk->stToGf[(8 - stk->top) % 8];

    *p = b;
    stk->stToGf[(8 - stk->top) % 8] = a;
    stk->gfToSt[GfNum(b)] = st;
    stk->gfToSt[GfNum(a)] = ST0;
}

// 10c33550  colour the x87 webs by stack discipline: pop the best web, test that it nests (LIFO) with the coloured
// ones, split it when it does not, and rewrite the coloured webs as real x87 stack code
void __fastcall FPColor(FUNC* f)
{
    SBV* colored;                       // webs coloured so far
    SBV* all;                           // copy of the web set (grows with every split round)
    SBV* splits;                        // webs to split this round
    GLOBREG* head;                      // the priority list: next at +0x14, prev at +0x18

    InFpColor = 1;
    colored = SbvCreateInl(8);
    all = SbvCreateFrom(FpWebSet);
    splits = FPInitialRegPressure(f, FpWebSet);
    FPSpillcosts(f, FpWebSet);
    head = (GLOBREG*)FPSpillWorthless(f, FPAddToPriorityList(FpWebSet, 0), splits);
    while (head != 0) {
        GLOBREG* next;

        if (splits != 0) {
            head = (GLOBREG*)FPRemoveSplitGlobregs((SYM*)splits, (SBV*)head);
            ColProcessSplitGlobregs(f, splits, 1);
            SbvOr(FpWebSet, all);
            FPSpillcosts(f, FpWebSet);
            head = (GLOBREG*)FPSpillWorthless(f, FPAddToPriorityList(FpWebSet, (SYM*)head), 0);
            if (head == 0)
                break;
        }
        next = head->next;
        if (next != 0)
            next->u18.prev = 0;
        if (FPCheckColorability(f, (SYM*)head, colored) == 0) {
            head->next = next;                              // not colourable: the split set is {head}
            if (next != 0)
                next->u18.prev = head;
            splits = SbvCreateInl(8);
            SbvSetBitInl(head->id, splits);
        }
        else {
            head->color = RS_ST0;                           // coloured (the colour is only a marker)
            SbvSetBitInl(head->id, colored);
            splits = FPUpdateRegisterPressure(f, (SYM*)head, colored, all);
            head = next;
        }
    }
    FPSinkIndirStores();
    FPRewriteAsReal(f, all, colored);
    SbvFreeHInl(colored);
    if (all != 0)
        SbvFreeHInl(all);
    FPPeeps(f);
    InFpColor = 0;
}

// 10c337d0  walk every block backwards counting the x87 temporaries on the stack at each instruction; returns the
// webs to split (those live across a call, or when 8 temporaries are on the stack), 0 if none
SBV* __fastcall FPInitialRegPressure(FUNC* f, SBV* set)
{
    SBV* live = SbvCreateInl(8);
    SBV* splits = SbvCreateInl(8);
    int depth = 0;
    int splitNext = 0;                  // split at the next instruction that has no temporaries
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;

        b->icmAvailOut = (SBV*)getmem(7, 0x20);             // the block's 8-entry stack image (FPUpdateRegisterPressure)
        SbvCopy(b->liveOut, live);
        SbvAnd(set, live);
        for (t = b->end->u.ins.prev; ; t = t->u.ins.prev) {
            TUPLE* l;

            if (splitNext && depth == 0) {
                TUPLE* p;

                splitNext = 0;
                if (live->head != 0) {
                    ColMakeSplitPoint(AFTER_MARKER(t), 0, 0, live);
                    SbvOr(live, splits);
                    b->n.flags |= 0x40000;
                }
                for (p = t->u.h.next; p->u.h.kind != TK_BLOCK; p = p->u.h.next) {
                    int pass;

                    if (!(p->u.h.iflags & 1))
                        continue;
                    for (pass = 0; (unsigned)pass < 2; pass++) {
                        if (pass == 0) {
                            if (TDEPTH(p) == 0)
                                continue;
                            l = p->u.instr.dst;
                        }
                        else
                            l = p->u.instr.src;
                        for (; l != 0; l = l->u.h.next) {
                            if ((l->u.h.type & 0xf000) == 0x5000 && l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_GR) {
                                SBV* one = SbvCreateInl(8);

                                SbvSetBitInl(((GLOBREG*)l->u.reg.reg)->id, one);
                                ColMakeSplitPoint(AFTER_MARKER(p), 0, 0, one);
                                ColMakeSplitPoint(BEFORE_MARKER(p), 0, 0, one);
                                SbvFreeList(one);
                                SbvFreeInl(one);
                                SbvSetBitInl(((GLOBREG*)l->u.reg.reg)->id, splits);
                                b->n.flags |= 0x40000;
                            }
                        }
                    }
                    if (TDEPTH(p) == 0)
                        break;
                }
            }
            if (!(t->u.h.iflags & 1)) {
                if (t->u.h.kind == TK_BLOCK)
                    break;
                continue;
            }
            if (depth != 0 && t->u.h.kind == TK_CALL && CALL_NOT_X87FREE(t))
                splitNext = 1;
            if (((t->u.h.kind == TK_CALL && CALL_NOT_X87FREE(t)) || (t->u.h.kind == TK_EHINSTR && t->u.h.opcode == 0x2ce) ||
                 t->u.h.opcode == 0x2c6 || (t->u.h.type & 0xf000) == 0xc000) && live->head != 0) {
                ColMakeSplitPoint(AFTER_MARKER(t), 0, 0, live);
                SbvOr(live, splits);
                b->n.flags |= 0x40000;
            }
            TDEPTH(t) = (u8)depth;
            TTEMPS(t) = (u8)depth;
            if (depth == 8)
                splitNext = 1;
            l = t->u.instr.dst;
            if (l != 0 && (l->u.h.type & 0xf000) == 0x5000 && l->u.h.kind == TK_REG) {
                if (l->u.reg.reg->kind == SK_GR) {          // a def ends the web's life
                    u32 id = ((GLOBREG*)l->u.reg.reg)->id;

                    SbvClrBitInl(live, id);
                    SbvSetBitInl(id, b->present);
                }
                else if (l->u.reg.sym->kind == SK_REG && t->u.h.opcode != OPX_FSTP && t->u.h.opcode != OPX_FXCH) {
                    // a physical x87 result: store it to a new temporary right after (fst tmp, st0)
                    SYM* tmp = SymMakeTmpReg(l->u.h.type);
                    TUPLE* dleaf;
                    TUPLE* sleaf;
                    TUPLE* st;

                    tmp->def = t;
                    dleaf = RegLeafOf(tmp, RS_ST0, l->u.h.type);
                    sleaf = PhysLeaf(ST0, l->u.h.type);
                    st = TupMakeUnary(OPX_FST, l->u.h.type, dleaf, sleaf, TupInsertAfter, t);
                    TDEPTH(st) = (u8)depth;
                    TTEMPS(st) = (u8)depth;
                    TupReplaceDst(t, l, st->u.instr.src);
                    depth++;
                    TDEPTH(t) = (u8)depth;
                    TTEMPS(t) = (u8)depth;
                }
            }
            if (t->u.h.opcode == 0x5d)
                TryToReverseFCOMP(t);
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_REG) {
                    l->u.leaf.globId = 0;
                    if ((l->u.h.type & 0xf000) == 0x5000 && l->u.reg.reg->kind == SK_GR) {
                        u32 id = ((GLOBREG*)l->u.reg.reg)->id;

                        if (SbvTestBitInl(live, id))
                            l->u.leaf.lflags2 &= ~0x10;     // not the last use
                        else {
                            SbvSetBitInl(id, live);
                            l->u.leaf.lflags2 |= 0x10;      // last use: the value dies here
                        }
                    }
                }
                else if (l->u.h.kind == TK_SYM)
                    l->u.leaf.globId = 0;
            }
            depth -= LfFPRegsPressure(t);
        }
    }
    SbvFreeHInl(live);
    if (splits->head != 0)
        return splits;
    SbvFreeHInl(splits);
    return 0;
}

// 10c33f00  an fcom whose operand order would save an fxch: swap the loads of the two operands and reverse the branch
void __fastcall TryToReverseFCOMP(TUPLE* t)
{
    TUPLE* s0 = t->u.instr.src;
    TUPLE* s1 = s0->u.h.next;
    TUPLE* def0;
    TUPLE* p;
    TUPLE* q;
    TUPLE* ld0;
    TUPLE* ld1;
    TUPLE* a;
    TUPLE* b;

    if (s0->u.reg.reg->kind != SK_REG || s1->u.h.kind != TK_REG || s1->u.reg.reg->kind != SK_GR)
        return;
    def0 = s0->u.reg.sym->def;                              // the fld that loaded the first operand
    if (def0->u.h.opcode != OPX_FLD || def0->u.instr.src->u.h.kind != TK_REG ||
        def0->u.instr.src->u.reg.reg->kind != SK_GR || def0->u.h.next != t)
        return;
    a = def0->u.instr.src;                                  // the web the fld reads
    p = t->u.ins.prev;
    if (!(p->u.h.iflags & 1))
        return;
    do {                                                    // the instruction that defines the second operand's web
        if (p->u.instr.dst != 0 && p->u.instr.dst->u.h.kind == TK_REG && p->u.instr.dst->u.reg.reg == s1->u.reg.reg)
            break;
        p = p->u.ins.prev;
    } while (p->u.h.iflags & 1);
    if (!(p->u.h.iflags & 1) || p->u.h.opcode != 0x63)
        return;
    ld0 = p->u.instr.src->u.reg.sym->def;
    if (ld0->u.h.opcode != OPX_FLD || ld0->u.instr.src->u.h.kind != TK_REG ||
        ld0->u.instr.src->u.reg.reg->kind != SK_GR)
        return;
    q = t->u.ins.prev;
    if (!(q->u.h.iflags & 1))
        return;
    do {
        if (q->u.instr.dst != 0 && q->u.instr.dst->u.h.kind == TK_REG && q->u.instr.dst->u.reg.reg == a->u.reg.reg)
            break;
        q = q->u.ins.prev;
    } while (q->u.h.iflags & 1);
    if (!(q->u.h.iflags & 1) || q->u.h.opcode != 0x63 ||
        q->u.instr.src->u.reg.sym->def->u.instr.src->u.reg.sym->def->u.h.opcode == OPX_FLD)
        return;
    b = ld0->u.instr.src;
    if (b->u.reg.sym->kind == SK_TMP) {
        for (ld1 = def0->u.h.next; ld1 != t; ld1 = ld1->u.h.next) {   // is b's register redefined in between?
            TUPLE* l;

            for (l = ld1->u.instr.dst; l != 0; l = l->u.h.next)
                if ((TKBIT(l) & 6) && l->u.reg.sym->base == b->u.reg.sym->base)
                    goto skip;
        }
        TupReplaceSrc(t->u.ins.prev, t->u.ins.prev->u.instr.src, b);
    }
skip:
    {
        TUPLE* copy = TupCopy(t->u.ins.prev->u.instr.src);

        TupReplaceSrc(t->u.ins.prev, t->u.ins.prev->u.instr.src, t->u.instr.src->u.h.next);
        TupReplaceSrc(t, t->u.instr.src->u.h.next, copy);
    }
    for (p = t->u.h.next; p->u.h.opcode != 0xf; p = p->u.h.next)
        ;
    TupReverseCBranch(p);
}

// 10c340d0  price every web in `set` per block: defs, uses, enterloads (0x295), leave-stores (0x296) and the pops at
// block edges; fills GLOBREG.benefit / prio and the def (+0x38) and end (+0x3c) lists
void __fastcall FPSpillcosts(FUNC* f, SBV* set)
{
    SBV* refd = SbvCreateInl(8);        // webs referenced (and still live) in the current block
    SBV* edge = SbvCreateInl(8);
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        TUPLE* nextt;
        int w;
        unsigned id;

        if (b->icmAvailOut == 0) {                          // the block's stack image starts as its first predecessor's
            b->icmAvailOut = (SBV*)getmem(7, 0x20);
            memcpy(b->icmAvailOut, ((BLOCK*)b->n.preds->src)->icmAvailOut, 0x20);
        }
        if (!SbvAnyCommon(b->present, set))
            continue;
        SbvCopy(set, refd);
        SbvAnd(b->liveIn, refd);
        for (id = SbvNext(refd); id != 0xffffffff; id = SbvNextInl(0)) {
            GLOBREG* g = ColGetGlobregInl(id);

            if (g->firstBlk == 0)
                g->firstBlk = b;
            g->lastBlk = b;
        }
        w = Speed ? 1 << b->f17e : 1;
        for (t = b->first; t != b->end; t = nextt) {
            TUPLE* l;
            int pass;

            nextt = t->u.h.next;
            if (!(t->u.h.iflags & 1) ||
                !((t->u.h.type & 0xf000) == 0x5000 || t->u.h.opcode == 0x5b ||
                  ((Module->flags44c & 0x8000000) && t->u.h.opcode == 0x5a)))
                continue;
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                GLOBREG* g;
                int c;

                if (!X87_GR_LEAF(l) || !(((GLOBREG*)l->u.reg.reg)->fl5 & 1))
                    continue;
                g = (GLOBREG*)l->u.reg.reg;
                if (t->u.h.opcode == OPLEAVESTORE) {        // the web is written back to memory
                    SYM* s = l->u.reg.sym;

                    if (!Speed || b->loop == 0 || s->vinfo == 0 || SbvTestBit(LOOP_SBV38(b->loop), *s->vinfo)) {
                        c = FpMemCost(s, f, 2, 4);
                        g->benefit -= c * w;
                        g->prio -= c * w;
                    }
                }
                else {
                    int dies = (l->u.leaf.lflags2 >> 4) & 1;

                    if (!dies || CanFoldPop(t)) {
                        if (t->u.h.opcode == OPX_FLD && dies)
                            c = FLDCost(l->u.reg.sym, f);
                        else
                            c = FOPCostDif(l->u.reg.sym, f);
                        g->benefit += c * w;
                        g->prio += c * w;
                    }
                }
                if (l->u.leaf.lflags2 & 0x10) {             // the web's last use: record where its life ends
                    TUPLE* p = t;
                    int sunk = 0;

                    if (t->u.h.opcode != OPLEAVESTORE) {
                        do {
                            if (p->u.h.iflags & 1) {
                                if (p->u.h.opcode == 0x63 && p->u.instr.dst->u.h.kind == TK_REG &&
                                    p->u.instr.dst->u.reg.reg == (SYM*)g) {
                                    l->u.leaf.lflags2 &= ~0x10;
                                    sunk = 1;
                                }
                                if (TTEMPS(p) == 0 && p->u.h.opcode != OPENTERLOAD && p->u.h.opcode != OPLEAVESTORE)
                                    break;
                            }
                            p = p->u.h.next;
                        } while (p != 0);
                        if (sunk)
                            continue;
                    }
                    GENDS(g) = NewDefNode(p, GENDS(g));
                    SbvClrBit(refd, g->id);
                }
            }
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                GLOBREG* g;
                int c;

                if (!X87_GR_LEAF(l) || !(((GLOBREG*)l->u.reg.reg)->fl5 & 1))
                    continue;
                g = (GLOBREG*)l->u.reg.reg;
                c = 0;
                if (t->u.h.opcode == OPENTERLOAD) {         // the web is loaded from memory
                    TUPLE* p;

                    c = FpMemCost(l->u.reg.sym, f, 1, 2);
                    g->benefit -= c * w;
                    g->prio -= c * w;
                    // move the enterload to just before the first x87 instruction that needs a value
                    p = t->u.ins.prev;
                    while (p->u.h.kind != TK_BLOCK &&
                           (!(p->u.h.iflags & 1) || p->u.h.opcode == OPENTERLOAD || p->u.h.opcode == OPLEAVESTORE))
                        p = p->u.ins.prev;
                    if (p->u.h.iflags & 1) {
                        TUPLE* q;

                        do {
                            if (TTEMPS(p) == 0 && p->u.h.opcode != OPENTERLOAD && p->u.h.opcode != OPLEAVESTORE)
                                break;
                            p = p->u.ins.prev;
                        } while (p->u.h.iflags & 1);
                        q = p->u.h.next->u.h.opcode == OPLEAVESTORE ? p->u.h.next : p;
                        if (t->u.ins.prev != 0)
                            t->u.ins.prev->u.h.next = t->u.h.next;
                        if (t->u.h.next != 0)
                            t->u.h.next->u.ins.prev = t->u.ins.prev;
                        t->u.h.next = q->u.h.next;
                        q->u.h.next = t;
                        t->u.ins.prev = q;
                        t->u.h.next->u.ins.prev = t;
                    }
                }
                else {
                    c = FpMemCost(l->u.reg.sym, f, 2, 4);
                    g->benefit += c * w;
                    g->prio += c * w;
                }
                if (!SbvTestBitInl(refd, g->id)) {
                    GDEFS(g) = NewDefNode(t, GDEFS(g));
                    if (g->firstBlk == 0)
                        g->firstBlk = b;
                    g->lastBlk = b;
                    SbvSetBitInl(g->id, refd);
                }
            }
        }
        if (refd->head != 0) {                              // webs popped on the edge to a successor that does not need them
            GREDGE* e;

            for (e = b->n.succs; e != 0; e = e->next_succ) {
                BLOCK* s = (BLOCK*)e->dst;

                SbvCopy(refd, edge);
                SbvMinus(s->liveIn, edge);
                if (edge->head != 0) {
                    if (Speed)
                        w = 1 << s->f17e;
                    for (id = SbvNext(edge); id != 0xffffffff; id = SbvNext(0)) {
                        GLOBREG* g = ColGetGlobregInl(id);
                        DEFLIST* d;

                        g->benefit -= w;
                        g->prio -= w;
                        for (d = GENDS(g); d != 0; d = d->next)
                            if (d->tup == s->first)
                                break;
                        if (d == 0)
                            GENDS(g) = NewDefNode(s->first, GENDS(g));
                    }
                }
            }
        }
    }
    SbvFreeList(refd);
    SbvFreeInl(refd);
    SbvFreeList(edge);
    SbvFreeInl(edge);
}

// 10c34a40  insert every web of `set` into the priority list (prio descending, then defOrd descending) starting at
// head; returns the new head
SYM* __fastcall FPAddToPriorityList(SBV* set, SYM* head0)
{
    GLOBREG* head = (GLOBREG*)head0;
    SBVITER it;
    unsigned id;

    if (set->head != 0) {
        for (id = SbvNext(set); id != 0xffffffff; id = SbvNextInl(0)) {
            GLOBREG* g = ColGetGlobregInl(id);

            g->fl5 &= ~1;
            if (GENDS(g) == 0)
                GENDS(g) = NewDefNode(g->lastBlk->end, 0);
            if (head == 0) {
                g->next = 0;
                g->u18.prev = 0;
                head = g;
            }
            else if (head->prio < g->prio || (head->prio == g->prio && head->defOrd <= g->defOrd)) {
                g->next = head;                             // better than the head: new head
                g->u18.prev = 0;
                head->u18.prev = g;
                head = g;
            }
            else {
                GLOBREG* cur = head;

                while (cur->next != 0 && !(cur->prio <= g->prio && (cur->prio != g->prio || cur->defOrd <= g->defOrd)))
                    cur = cur->next;
                if (cur->prio <= g->prio && (cur->prio != g->prio || cur->defOrd <= g->defOrd)) {
                    // insert before cur
                    g->next = cur;
                    g->u18.prev = cur->u18.prev;
                    cur->u18.prev->next = g;
                    cur->u18.prev = g;
                }
                else {                                      // fell off the end: append
                    cur->next = g;
                    g->u18.prev = cur;
                    g->next = 0;
                }
            }
        }
    }
    SbvFreeList(set);
    return (SYM*)head;
}

// 10c34c20  drop every web with benefit <= 0 (except those in `splits`): its blocks forget it and its operands
// go back to memory
SYM* __fastcall FPSpillWorthless(FUNC* f, SYM* list, SBV* splits)
{
    GLOBREG* head = (GLOBREG*)list;
    GLOBREG* g = head;

    while (g != 0) {
        GLOBREG* next = g->next;
        BLOCK* b;

        if (g->benefit > 0 || (splits != 0 && SbvTestBit(splits, g->id))) {
            g = next;
            continue;
        }
        if (g == head) {                                    // unlink
            head = next;
            if (next != 0)
                next->u18.prev = 0;
        }
        else {
            g->u18.prev->next = next;
            if (next != 0)
                next->u18.prev = g->u18.prev;
        }
        for (b = g->firstBlk; b != 0; b = (BLOCK*)b->n.next) {
            TUPLE* t;
            TUPLE* nextt;

            if (SbvTestBit(b->present, g->id)) {
                SbvClrBitInl(b->present, g->id);
                SbvClrBitInl(b->liveIn, g->id);
                SbvClrBitInl(b->liveOut, g->id);
                for (t = b->first; t != b->end; t = nextt) {
                    nextt = t->u.h.next;
                    if (!(t->u.h.iflags & 1) ||
                        !((t->u.h.type & 0xf000) == 0x5000 || t->u.h.opcode == 0x5b ||
                          ((Module->flags44c & 0x8000000) && t->u.h.opcode == 0x5a)))
                        continue;
                    if (t->u.ins.line) {                            // SETLINE(t, f)
                        LineOffset = t->u.ins.line;
                        LineNumber = f->baseLine + LineOffset;
                    }
                    if (t->u.h.opcode == OPENTERLOAD) {
                        if (t->u.instr.dst->u.reg.reg == (SYM*)g) {
                            t->u.ins.prev->u.h.next = nextt;
                            t->u.h.next->u.ins.prev = t->u.ins.prev;
                            TupFree(t);
                        }
                    }
                    else if (t->u.h.opcode == OPLEAVESTORE) {
                        if (t->u.instr.src->u.reg.reg == (SYM*)g) {
                            t->u.ins.prev->u.h.next = nextt;
                            t->u.h.next->u.ins.prev = t->u.ins.prev;
                            TupFree(t);
                        }
                    }
                    else {
                        int pass;

                        for (pass = 0; pass < 2; pass++) {
                            TUPLE* l = pass == 0 ? t->u.instr.dst : t->u.instr.src;

                            for (; l != 0; l = l->u.h.next) {
                                if (l->u.h.kind == TK_REG && l->u.reg.reg == (SYM*)g) {
                                    l->u.reg.reg = 0;       // back to a plain symbol operand
                                    l->u.h.kind = TK_SYM;
                                    l->u.h.opcode = SymExtractOpcode[l->u.reg.sym->kind];
                                    if (pass == 0 && TTEMPS(t) != 0)
                                        MoveEndPoints(t);
                                }
                            }
                        }
                    }
                }
            }
            if (b == g->lastBlk)
                break;
        }
        {   // the web's def and end lists go back to the free list
            DEFLIST* d = GDEFS(g);
            DEFLIST* e = GENDS(g);
            DEFLIST* p;

            for (p = d; p->next != 0; p = p->next)
                ;
            p->next = (DEFLIST*)FreeDefListNodes;
            FreeDefListNodes = e;
            for (p = e; p->next != 0; p = p->next)
                ;
            p->next = d;
            ColRemoveGlobregFromHashTable(g, 0);
        }
        g = next;
    }
    return (SYM*)head;
}

// 10c34f80  can web W (g) be coloured given the coloured set S?  The x87 stack is LIFO: for every def d and end e of
// W, a coloured web that ends while W is above it (or starts above it and outlives it) forces a split.
// Returns 1 when W nests with everything coloured; 0 when it was split (the caller then takes W out)
int __fastcall FPCheckColorability(FUNC* f, SYM* w, SBV* S)
{
    GLOBREG* g = (GLOBREG*)w;
    DEFLIST* defs = GDEFS(g);
    DEFLIST* ends = GENDS(g);
    DEFLIST* ldList = 0;                // per def (reversed): {next, bv} live coloured webs before it
    DEFLIST* defTups = 0;               // per def (reversed): {next, tup}
    DEFLIST* leList = 0;                // the same for the ends
    DEFLIST* endTups = 0;
    DEFLIST* n;
    DEFLIST* ld;
    DEFLIST* dt;
    SBV* tmp;
    UNDOINFO undo;
    int split = 0;
    TUPLE* extended = 0;                // the dummy tuple CanExtendLifetime added
    unsigned id;

    undo.from = undo.to = undo.copy = 0;
    for (n = defs; n != 0; n = n->next) {
        ldList = NewDefNode((TUPLE*)GetLiveColoredAtInstr(n->tup, S), ldList);
        defTups = NewDefNode(n->tup, defTups);
    }
    for (n = ends; n != 0; n = n->next) {
        leList = NewDefNode((TUPLE*)GetLiveColoredAtInstr(n->tup, S), leList);
        endTups = NewDefNode(n->tup, endTups);
    }
    tmp = SbvCreateInl(8);
    dt = defTups;
    for (ld = ldList; ld != 0; ld = ld->next, dt = dt->next) {
        DEFLIST* le;
        DEFLIST* et = endTups;
        SBV* Ld = (SBV*)ld->tup;
        TUPLE* d = dt->tup;

        for (le = leList; le != 0; le = le->next, et = et->next) {
            SBV* Le = (SBV*)le->tup;
            TUPLE* e = et->tup;

            // end rule: X = Ld - Le, coloured webs below W at d that are gone at e
            SbvCopy(Ld, tmp);
            SbvMinus(Le, tmp);
            if (tmp->head != 0) {
                for (id = SbvNext(tmp); id != 0xffffffff; id = SbvNext(0)) {
                    GLOBREG* c = ColGetGlobregInl(id);
                    DEFLIST* x;

                    for (x = GENDS(c); x != 0; x = x->next)
                        if (x->tup == e)
                            break;
                    if (x != 0)
                        continue;                           // C ends at e as well
                    for (x = GENDS(c); x != 0; x = x->next)
                        if (InsertColoredLifetimeEndSplit(x->tup, w, (SYM*)c, &undo))
                            split = 1;
                }
            }
            // start rule: Y = Le - Ld, coloured webs pushed above W after d that are still there at e
            SbvCopy(Le, tmp);
            SbvMinus(Ld, tmp);
            if (tmp->head != 0) {
                if (d->u.h.opcode == OPENTERLOAD) {         // W's enterload may move below the coloured ones that follow
                    TUPLE* p = d->u.h.next;

                    while (!(p->u.h.iflags & 1) && p->u.h.kind != TK_LABEL)
                        p = p->u.h.next;
                    while (p->u.h.opcode == OPENTERLOAD) {
                        GLOBREG* c = (GLOBREG*)p->u.instr.dst->u.reg.reg;

                        if (c->color != 0 && SbvTestBit(tmp, c->id)) {
                            SbvClrBit(tmp, c->id);
                            SbvSetBitInl(c->id, Ld);
                            TupRemove(d);
                            d->u.h.next = p->u.h.next;
                            p->u.h.next = d;
                            d->u.ins.prev = p;
                            d->u.h.next->u.ins.prev = d;
                            p = d;
                        }
                        p = p->u.h.next;
                    }
                }
                if (tmp->head != 0) {
                    if (le->next == 0 && e == ends->tup) {  // W's first end: try to extend W's lifetime instead
                        TUPLE* z = 0;
                        int ok = 1;

                        for (id = SbvNext(tmp); id != 0xffffffff && ok; id = SbvNext(0)) {
                            GLOBREG* c = ColGetGlobregInl(id);

                            if (GENDS(c)->next != 0)
                                ok = 0;
                            else if (z == 0)
                                z = GENDS(c)->tup;
                            else if (z != GENDS(c)->tup)
                                ok = 0;
                        }
                        if (ok && z != e) {
                            extended = CanExtendLifetime(w, e, z, tmp);
                            if (extended) {
                                et->tup = z;
                                ends->tup = z;
                                SbvFreeList(tmp);
                                continue;
                            }
                        }
                    }
                    for (id = SbvNext(tmp); id != 0xffffffff; id = SbvNext(0)) {
                        GLOBREG* c = ColGetGlobregInl(id);
                        DEFLIST* x;

                        for (x = GENDS(c); x != 0; x = x->next)
                            if (x->tup == et->tup)
                                break;
                        if (x != 0)
                            continue;
                        for (x = GDEFS(c); x != 0; x = x->next)
                            if (InsertColoredLifetimeEndSplit(x->tup, w, 0, &undo))
                                split = 1;
                    }
                }
            }
        }
        // after all ends of d: every end of every C in Ld, again without the skip
        for (id = SbvNext(Ld); id != 0xffffffff; id = SbvNext(0)) {
            GLOBREG* c = ColGetGlobregInl(id);
            DEFLIST* x;

            for (x = GENDS(c); x != 0; x = x->next)
                if (InsertColoredLifetimeEndSplit(x->tup, w, (SYM*)c, &undo))
                    split = 1;
        }
    }
    SbvFreeList(tmp);
    SbvFreeInl(tmp);
    for (n = ldList; n != 0; n = n->next)
        if (n->tup != 0) {
            SbvFreeList((SBV*)n->tup);
            SbvFreeInl((SBV*)n->tup);
        }
    for (n = leList; n != 0; n = n->next)
        if (n->tup != 0) {
            SbvFreeList((SBV*)n->tup);
            SbvFreeInl((SBV*)n->tup);
        }
    // the four scratch lists go back to the node free list
    {
        DEFLIST* p;

        for (p = ldList; p->next != 0; p = p->next)
            ;
        p->next = (DEFLIST*)FreeDefListNodes;
        for (p = defTups; p->next != 0; p = p->next)
            ;
        p->next = ldList;
        for (p = leList; p->next != 0; p = p->next)
            ;
        p->next = defTups;
        for (p = endTups; p->next != 0; p = p->next)
            ;
        p->next = leList;
        FreeDefListNodes = endTups;
    }
    if (split) {
        if (extended)
            UndoDummy(extended);
        if (undo.copy != 0) {                               // undo the copy sinking
            TUPLE* p;

            for (p = undo.from;; p = p->u.h.next) {
                if (p->u.h.iflags & 1)
                    TDEPTH(p)--;
                if (p == undo.to)
                    break;
            }
            if (undo.copy->u.ins.prev != 0)
                undo.copy->u.ins.prev->u.h.next = undo.copy->u.h.next;
            if (undo.copy->u.h.next != 0)
                undo.copy->u.h.next->u.ins.prev = undo.copy->u.ins.prev;
            undo.copy->u.ins.prev = undo.from->u.ins.prev;
            undo.from->u.ins.prev = undo.copy;
            undo.copy->u.h.next = undo.from;
            undo.copy->u.ins.prev->u.h.next = undo.copy;
            GENDS(((GLOBREG*)undo.copy->u.instr.src->u.reg.reg))->tup = undo.from;
        }
        return 0;
    }
    // join rule: all defs must leave W at the same stack depth
    if (GDEFS(g)->next != 0) {
        int level = GetFPStackLevel(GDEFS(g)->tup);

        for (n = GDEFS(g)->next; n != 0; n = n->next) {
            if (level != GetFPStackLevel(n->tup)) {
                if (SplitAtMismatchedFlowJoinPoints(f, w) != 0) {
                    if (extended)
                        UndoDummy(extended);
                    return 0;
                }
                break;
            }
        }
    }
    // post-def rule
    if (GENDS(g) != 0) {
        int any = 0;

        for (n = GENDS(g); n != 0; n = n->next)
            if (SplitAtPostDefEndPoints(w, n->tup))
                any = 1;
        if (any) {
            if (extended)
                UndoDummy(extended);
            return 0;
        }
    }
    return 1;
}

// 10c35ac0  the x87 stack depth at t: its recorded depth minus its temporaries; for an enterload / leave-store,
// the depth of the nearest earlier real instruction plus the enterloads in between
int __fastcall GetFPStackLevel(TUPLE* t)
{
    TUPLE* p;
    int extra;
    int n;

    if (t->u.h.opcode != OPENTERLOAD && t->u.h.opcode != OPLEAVESTORE)
        return TDEPTH(t) - TTEMPS(t);
    extra = 0;
    p = t->u.ins.prev;
    for (;;) {
        if (p->u.h.kind == TK_BLOCK && p->u.ins.x20.bb != 0)
            break;
        if ((p->u.h.iflags & 1) &&
            ((p->u.h.type & 0xf000) == 0x5000 || p->u.h.opcode == 0x5b ||
             ((Module->flags44c & 0x8000000) && p->u.h.opcode == 0x5a) || p->u.h.kind == TK_CALL ||
             (p->u.h.kind == TK_TUPLIST && p->u.h.opcode == 0x2ce))) {
            if (p->u.h.opcode == OPENTERLOAD) {
                if (((GLOBREG*)p->u.instr.dst->u.reg.reg)->color != 0) {     // a coloured enterload counts
                    p = p->u.ins.prev;
                    extra++;
                    continue;
                }
            }
            else if (p->u.h.opcode != OPLEAVESTORE)
                break;
        }
        p = p->u.ins.prev;
    }
    if (p->u.h.iflags & 1)
        return TDEPTH(p) + extra;
    {
        GLOBREG** img;

        if (p->u.ins.x20.bb->n.preds == 0)
            return extra;
        img = (GLOBREG**)((BLOCK*)p->u.ins.x20.bb->n.preds->src)->icmAvailOut;    // the first predecessor's stack image
        for (n = 0; n < 8 && *img != 0; n++, img++)
            ;
        return n + extra;
    }
}

// 10c35bb0  W's position on the stack at the end of every block of its range must agree among the predecessors of a
// block it is live into; where they do not, W is split at the start of that block.  Returns whether it split
int __fastcall SplitAtMismatchedFlowJoinPoints(FUNC* f, SYM* w)
{
    GLOBREG* g = (GLOBREG*)w;
    BLKLIST* head = 0;
    BLKLIST* tail = 0;
    BLKLIST* n;
    BLOCK* b;
    int split = 0;
    SBV* one;

    // the blocks of W's range where it is live out, in order
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        if (SbvTestBit(b->liveOut, g->id)) {
            n = (BLKLIST*)FreeBlockListNodes;
            if (n != 0)
                FreeBlockListNodes = n->next;
            else
                n = (BLKLIST*)getmem(7, 0x14);
            n->block = b;
            n->next = 0;
            if (tail != 0)
                tail->next = n;
            else
                head = n;
            tail = n;
        }
        if (b == g->lastBlk)
            break;
    }
    while (head != 0) {                                     // simulate the stack at the end of each (a predecessor first)
        GLOBREG* img[8];
        int top;
        TUPLE* t;
        GREDGE* e;

        n = head;
        head = n->next;
        if (head == 0)
            tail = 0;
        b = n->block;
        n->next = (BLKLIST*)FreeBlockListNodes;
        FreeBlockListNodes = n;
        if (SbvTestBit(b->liveIn, g->id)) {                 // W comes in: place it in a predecessor's image
            for (e = b->n.preds; e != 0; e = e->next_pred)
                if (((BLOCK*)e->src)->spX != 0)
                    break;
            if (e == 0) {                                   // no predecessor done yet: try again later
                n = (BLKLIST*)FreeBlockListNodes;
                FreeBlockListNodes = n->next;
                n->block = b;
                n->next = 0;
                if (tail != 0)
                    tail->next = n;
                else
                    head = n;
                tail = n;
                continue;
            }
            {
                BLOCK* p = (BLOCK*)e->src;
                int pos = (int)p->spX - 1;
                GLOBREG** pimg = (GLOBREG**)p->icmAvailOut;
                int i;

                for (i = 0; i < pos; i++)
                    img[i] = pimg[i];
                img[pos] = g;
                for (i = pos + 1; i < 8; i++)
                    img[i] = pimg[i - 1];
            }
        }
        else if (b->n.preds == 0)
            memset(img, 0, sizeof(img));
        else
            memcpy(img, ((BLOCK*)b->n.preds->src)->icmAvailOut, sizeof(img));
        for (top = 0; top < 8 && img[top] != 0; top++)
            ;
        top--;
        for (t = b->first; t != b->end; t = t->u.h.next) {
            TUPLE* l;

            if (!(t->u.h.iflags & 1) ||
                !((t->u.h.type & 0xf000) == 0x5000 || t->u.h.opcode == 0x5b ||
                  ((Module->flags44c & 0x8000000) && t->u.h.opcode == 0x5a)))
                continue;
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                GLOBREG* r;

                if (l->u.h.kind != TK_REG || !(l->u.leaf.lflags2 & 0x10) || l->u.reg.reg->kind != SK_GR)
                    continue;
                r = (GLOBREG*)l->u.reg.reg;
                if (r->color == 0) {                        // uncoloured: only W itself can be on the stack
                    int i;

                    if (r != g)
                        continue;
                    if (img[top] != g) {                    // W dies below the top: close the gap
                        for (i = 0; i < top && img[i] != g; i++)
                            ;
                        for (; i < top; i++)
                            img[i] = img[i + 1];
                    }
                }
                img[top] = 0;                               // a dying coloured web pops
                top--;
            }
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                GLOBREG* r;
                int i;

                if (l->u.h.kind != TK_REG || l->u.reg.reg->kind != SK_GR)
                    continue;
                r = (GLOBREG*)l->u.reg.reg;
                if (r->color == 0 && r != g)
                    continue;
                for (i = 0; i <= top; i++)
                    if (img[i] == r)
                        break;
                if (i > top)
                    img[++top] = r;                         // a def pushes
            }
        }
        for (top = 0; top < 8 && img[top] != g; top++)
            ;
        b->spX = top + 1;                                   // W's position at the end of b (1 = bottom)
    }
    one = SbvCreateInl(8);
    SbvSetBitInl(g->id, one);
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        if (SbvTestBit(b->liveIn, g->id) && b->n.preds != 0) {
            GREDGE* e;

            for (e = b->n.preds->next_pred; e != 0; e = e->next_pred) {      // do the predecessors agree?
                if (((BLOCK*)e->src)->spX != ((BLOCK*)b->n.preds->src)->spX) {
                    ColMakeSplitPoint(AFTER_MARKER(b->first), 0, 0, one);
                    b->n.flags |= 0x40000;
                    split = 1;
                    break;
                }
            }
        }
        if (b == g->lastBlk)
            break;
    }
    SbvFreeList(one);
    SbvFreeInl(one);
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        b->spX = 0;
        if (b == g->lastBlk)
            break;
    }
    return split;
}

// 10c360a0  back from end e to W's last use: if an instruction in between (that has temporaries on the stack)
// writes another web, W is split at its last use; returns whether it split
int __fastcall SplitAtPostDefEndPoints(SYM* w, TUPLE* e)
{
    if (!(e->u.h.iflags & 1))
        return 0;
    for (;;) {
        TUPLE* l;

        if (!(e->u.h.iflags & 1)) {
            e = e->u.ins.prev;
            continue;
        }
        for (l = e->u.instr.src; l != 0; l = l->u.h.next) {
            if (l->u.h.kind == TK_REG && l->u.reg.reg == w) {
                TUPLE* p = e->u.ins.prev;
                SBV* one;
                BLOCK* b;

                if (!(p->u.h.iflags & 1))
                    return 0;
                for (;;) {
                    TUPLE* d;

                    if (TTEMPS(p) == 0 && p->u.h.opcode != OPENTERLOAD && p->u.h.opcode != OPLEAVESTORE)
                        return 0;
                    d = p->u.instr.dst;
                    if (d != 0 && (d->u.h.type & 0xf000) == 0x5000 && d->u.h.kind == TK_REG &&
                        d->u.reg.reg->kind == SK_GR && p->u.h.opcode != OPENTERLOAD && d->u.reg.reg != w)
                        break;
                    p = p->u.ins.prev;
                    if (!(p->u.h.iflags & 1))
                        return 0;
                }
                for (; p->u.h.kind != TK_BLOCK || p->u.ins.x20.bb == 0; p = p->u.ins.prev)
                    ;
                p->u.ins.x20.bb->n.flags |= 0x40000;
                one = SbvCreateInl(8);
                SbvSetBitGInl(((GLOBREG*)w)->id, one);
                ColMakeSplitPoint(AFTER_MARKER(e), 0, 0, one);
                ColMakeSplitPoint(AFTER_MARKER(e->u.ins.prev), 0, 0, one);
                SbvFreeHInl(one);
                return 1;
            }
        }
        e = e->u.ins.prev;
    }
}

// 10c36210  the coloured webs live just before t: S, restricted to the block's live-in, then the block walked to t
// (a dying coloured source leaves, a coloured destination enters)
SBV* __fastcall GetLiveColoredAtInstr(TUPLE* t, SBV* S)
{
    SBV* v = SbvCreateFrom(S);
    TUPLE* p = t;
    BLOCK* b;

    if (t->u.h.kind == TK_BLOCK) {
        SbvAnd(t->u.ins.x20.bb->liveIn, v);
        return v;
    }
    for (; p->u.h.kind != TK_BLOCK || p->u.ins.x20.bb == 0; p = p->u.ins.prev)
        ;
    b = p->u.ins.x20.bb;
    SbvAnd(b->liveIn, v);
    for (p = b->first; p != t; p = p->u.h.next) {
        TUPLE* l;

        if (!(p->u.h.iflags & 1) ||
            !((p->u.h.type & 0xf000) == 0x5000 || p->u.h.opcode == 0x5b ||
              ((Module->flags44c & 0x8000000) && p->u.h.opcode == 0x5a)))
            continue;
        for (l = p->u.instr.src; l != 0; l = l->u.h.next)
            if (l->u.h.kind == TK_REG && (l->u.leaf.lflags2 & 0x10) && l->u.reg.reg->kind == SK_GR &&
                ((GLOBREG*)l->u.reg.reg)->color != 0)
                SbvClrBit(v, ((GLOBREG*)l->u.reg.reg)->id);
        for (l = p->u.instr.dst; l != 0; l = l->u.h.next)
            if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_GR && ((GLOBREG*)l->u.reg.reg)->color != 0)
                SbvSetBitInl(((GLOBREG*)l->u.reg.reg)->id, v);
    }
    return v;
}

// 10c363b0  C (a coloured web) ends at P while W (g) is above it: either sink the copy that precedes P down to W's
// end (no split), or split W at P.  Returns 1 when W was split.  undo records a sunk copy for FPCheckColorability
int __fastcall InsertColoredLifetimeEndSplit(TUPLE* P, SYM* w, SYM* c, UNDOINFO* undo)
{
    GLOBREG* g = (GLOBREG*)w;
    GLOBREG* cg = (GLOBREG*)c;
    TUPLE* p;
    BLOCK* b;
    int live;
    SBV* one;

    for (p = P; p->u.h.kind != TK_BLOCK || p->u.ins.x20.bb == 0; p = p->u.ins.prev)
        ;
    b = p->u.ins.x20.bb;
    if (!SbvTestBit(b->present, g->id))
        return 0;
    live = SbvTestBit(b->liveIn, g->id);                    // is W live just before P (P's own operands included)?
    for (p = b->first;; p = p->u.h.next) {
        if (p->u.h.iflags & 1) {
            TUPLE* l;

            if (live) {
                for (l = p->u.instr.src; l != 0; l = l->u.h.next)
                    if (l->u.h.kind == TK_REG && l->u.reg.reg == w) {
                        if (l->u.leaf.lflags2 & 0x10)
                            live = 0;
                        break;
                    }
            }
            else {
                for (l = p->u.instr.dst; l != 0; l = l->u.h.next)
                    if (l->u.h.kind == TK_REG && l->u.reg.reg == w) {
                        live = 1;
                        break;
                    }
            }
        }
        if (p == P)
            break;
    }
    if (!live)
        return 0;
    if (undo->copy == 0 && cg != 0 && GENDS(cg)->next == 0 && GENDS(g)->next == 0) {
        TUPLE* e = GENDS(g)->tup;                           // W's end

        if (e->u.h.kind != TK_BLOCK && P->u.h.kind != TK_BLOCK && P->u.ins.prev->u.h.opcode == 0x63 &&
            P->u.ins.prev->u.instr.src->u.reg.reg == c) {
            TUPLE* q = P;
            TUPLE* ok = P;
            TUPLE* copy;

            // from P to e: no copy of a web, depth under 7, no write of a coloured web or of a register
            while ((q->u.h.iflags & 1) &&
                   ((q->u.h.opcode != 0x63 || q->u.instr.src->u.reg.reg->kind != SK_GR) && TDEPTH(q) < 7) &&
                   (q->u.instr.dst == 0 || (q->u.instr.dst->u.h.type & 0xf000) != 0x5000 || q->u.instr.dst->u.h.kind != TK_REG ||
                    ((q->u.instr.dst->u.reg.reg->kind != SK_GR || ((GLOBREG*)q->u.instr.dst->u.reg.reg)->color == 0) &&
                     q->u.instr.dst->u.reg.sym->kind != SK_REG))) {
                if (q == e)
                    goto sink;
                q = q->u.h.next;
            }
            ok = q;
            if (ok == e) {
sink:
                for (q = P; q != e; q = q->u.h.next)
                    TDEPTH(q)++;
                copy = P->u.ins.prev;
                if (copy->u.ins.prev != 0)
                    copy->u.ins.prev->u.h.next = copy->u.h.next;
                if (copy->u.h.next != 0)
                    copy->u.h.next->u.ins.prev = copy->u.ins.prev;
                copy->u.ins.prev = 0;
                copy->u.h.next = 0;
                if (e->u.instr.dst == 0 || (e->u.instr.dst->u.h.type & 0xf000) != 0x5000) {
                    TDEPTH(e)++;                            // put the copy after e
                    copy->u.h.next = e->u.h.next;
                    e->u.h.next = copy;
                    copy->u.ins.prev = e;
                    copy->u.h.next->u.ins.prev = copy;
                    undo->to = e;
                }
                else {                                      // ... or just before it
                    TUPLE* before = e->u.ins.prev;

                    copy->u.ins.prev = before;
                    e->u.ins.prev = copy;
                    undo->to = before;
                    copy->u.h.next = e;
                    copy->u.ins.prev->u.h.next = copy;
                }
                GENDS(cg)->tup = e;                         // C now ends where W ends
                undo->from = P;
                undo->copy = copy;
                return 0;
            }
        }
    }
    one = SbvCreateInl(8);
    SbvSetBitGInl(g->id, one);
    ColMakeSplitPoint(AFTER_MARKER(P), 0, 0, one);
    if (P->u.h.opcode == 0x63 && P->u.instr.dst->u.h.kind == TK_REG && P->u.instr.dst->u.reg.reg->kind == SK_GR &&
        TTEMPS(P) != 0) {
        for (p = P->u.h.next; p->u.h.kind != TK_BLOCK; p = p->u.h.next) {
            if ((p->u.h.iflags & 1) && p->u.h.opcode != OPENTERLOAD && p->u.h.opcode != OPLEAVESTORE) {
                TUPLE* l;

                if (TTEMPS(p) == 0)
                    break;
                for (l = p->u.instr.src; l != 0; l = l->u.h.next)
                    if (l->u.h.kind == TK_REG && l->u.reg.reg == w)
                        break;
                if (l != 0) {
                    FPMakeSplitPoint(p, one);
                    FPMakeSplitPoint(p->u.ins.prev, one);
                }
            }
        }
    }
    SbvFreeHInl(one);
    b->n.flags |= 0x40000;
    return 1;
}

// 10c366f0  W (g) has been coloured: make its pops explicit (fstp st0 copies after its last uses), add 1 to the stack
// depth of every x87 instruction it lives over, and when a depth reaches 8 split the uncoloured webs live there.
// Returns the webs to split (0 if none); keeps each block's stack image (BLOCK.icmAvailOut)
SBV* __fastcall FPUpdateRegisterPressure(FUNC* f, SYM* w, SBV* colored, SBV* all)
{
    GLOBREG* g = (GLOBREG*)w;
    TY ty = g->sym->ty;
    SBV* live = SbvCreate(8);           // uncoloured webs live at the point being walked
    SBV* splits = SbvCreate(8);
    BLKLIST* head = 0;
    BLKLIST* tail = 0;
    BLKLIST* n;
    DEFLIST* e;
    BLOCK* b;

    // Part A: every end of W becomes an explicit pop
    for (e = GENDS(g); e != 0; e = e->next) {
        TUPLE* p = e->tup;
        TUPLE* use;
        TUPLE* at;
        TUPLE* l;
        TUPLE* copy;

        if (p->u.h.kind == TK_BLOCK)
            continue;
        for (use = p;; use = use->u.ins.prev) {             // the instruction whose source is W's dying use
            if (use->u.h.iflags & 1)
                for (l = use->u.instr.src; l != 0; l = l->u.h.next)
                    if (l->u.h.kind == TK_REG && l->u.reg.reg == w)
                        goto haveuse;
        }
haveuse:
        l->u.leaf.lflags2 &= ~0x10;
        at = use;
        if (use != e->tup) {                                // skip forward over instructions that write no web
            at = use->u.h.next;
            while (at != e->tup && !((at->u.h.iflags & 1) && at->u.instr.dst != 0 &&
                                     (at->u.instr.dst->u.h.type & 0xf000) == 0x5000 && at->u.instr.dst->u.h.kind == TK_REG &&
                                     at->u.instr.dst->u.reg.reg->kind == SK_GR))
                at = at->u.h.next;
        }
        if (at->u.instr.dst != 0 && (at->u.instr.dst->u.h.type & 0xf000) == 0x5000) {
            at = at->u.ins.prev;
            while (at->u.h.opcode == 0x63 && at->u.instr.src->u.reg.reg->kind == SK_GR)
                at = at->u.ins.prev;
        }
        if (use->u.h.opcode == 0x2d9) {                     // the dummy use from CanExtendLifetime goes away
            if (at == use)
                at = at->u.ins.prev;
            use->u.ins.prev->u.h.next = use->u.h.next;
            use->u.h.next->u.ins.prev = use->u.ins.prev;
            TupFree(use);
        }
        copy = TupMakeUnary(OPX_FSTP, ty, PhysLeaf(ST0, ty), RegLeafOf(g->sym, w, ty), TupInsertAfter, at);
        {
            TUPLE* ref = copy->u.ins.prev;

            while (!((ref->u.h.type & 0xf000) == 0x5000 || ref->u.h.opcode == 0x5b ||
                     ((Module->flags44c & 0x8000000) && ref->u.h.opcode == 0x5a) || ref->u.h.kind == TK_CALL ||
                     (ref->u.h.kind == TK_EHINSTR && ref->u.h.opcode == 0x2ce)))
                ref = ref->u.ins.prev;
            TDEPTH(copy) = TDEPTH(ref);
            TTEMPS(copy) = TTEMPS(ref);
        }
        copy->u.instr.src->u.leaf.lflags2 |= 0x10;
    }
    // Part B: the blocks where W is present, walked in order (a block waits for a predecessor's image)
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        if (SbvTestBit(b->present, g->id)) {
            n = (BLKLIST*)FreeBlockListNodes;
            if (n != 0)
                FreeBlockListNodes = n->next;
            else
                n = (BLKLIST*)getmem(7, 0x14);
            n->block = b;
            n->next = 0;
            if (tail != 0)
                tail->next = n;
            else
                head = n;
            tail = n;
        }
        if (b == g->lastBlk)
            break;
    }
    while (head != 0) {
        GLOBREG* img[8];
        int top;
        int wlive = 0;                  // W is on the stack at the point being walked
        int full = 0;                   // the stack hit 8 deep: split at the next point without temporaries
        TUPLE* t;
        TUPLE* tnext;
        GREDGE* ed;

        n = head;
        head = n->next;
        if (head == 0)
            tail = 0;
        b = n->block;
        n->next = (BLKLIST*)FreeBlockListNodes;
        FreeBlockListNodes = n;
        if (SbvTestBit(b->liveIn, g->id)) {                 // W comes in: take a predecessor's image with W put in
            for (ed = b->n.preds; ed != 0; ed = ed->next_pred)
                if (((BLOCK*)ed->src)->spX != 0) {
                    BLOCK* pb = (BLOCK*)ed->src;
                    int pos = (int)pb->spX - 1;
                    GLOBREG** pimg = (GLOBREG**)pb->icmAvailOut;
                    int i;

                    for (i = 0; i < pos; i++)
                        img[i] = pimg[i];
                    img[pos] = g;
                    for (i = pos + 1; i < 8; i++)
                        img[i] = pimg[i - 1];
                    wlive = 1;
                    break;
                }
            if (ed == 0) {                                  // no predecessor done yet: later
                n = (BLKLIST*)FreeBlockListNodes;
                FreeBlockListNodes = n->next;
                n->block = b;
                n->next = 0;
                if (tail != 0)
                    tail->next = n;
                else
                    head = n;
                tail = n;
                continue;
            }
        }
        else if (b->n.preds == 0)
            memset(img, 0, sizeof(img));
        else
            memcpy(img, ((BLOCK*)b->n.preds->src)->icmAvailOut, sizeof(img));
        for (top = 0; top < 8 && img[top] != 0; top++)
            ;
        top--;
        SbvCopy(b->liveIn, live);
        SbvMinus(colored, live);
        SbvAnd(all, live);
        for (t = b->first; t != b->end; t = tnext) {
            TUPLE* l;

            tnext = t->u.h.next;
            if (!(t->u.h.iflags & 1) ||
                !((t->u.h.type & 0xf000) == 0x5000 || t->u.h.opcode == 0x5b ||
                  ((Module->flags44c & 0x8000000) && t->u.h.opcode == 0x5a) || t->u.h.kind == TK_CALL ||
                  (t->u.h.kind == TK_EHINSTR && t->u.h.opcode == 0x2ce)))
                continue;
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                GLOBREG* r;

                if (!X87_GR_LEAF(l) || !(l->u.leaf.lflags2 & 0x10))
                    continue;
                r = (GLOBREG*)l->u.reg.reg;
                if (r != g) {
                    if (r->color == 0)
                        SbvClrBit(live, r->id);             // an uncoloured web dies
                    else {
                        img[top] = 0;                       // a coloured web pops
                        top--;
                    }
                    continue;
                }
                if (img[top] == g) {                        // W dies on top
                    top--;
                    img[top + 1] = 0;
                    if (TTEMPS(t) == 0)
                        wlive = 0;
                    else {
                        TUPLE* q;

                        for (q = t->u.h.next; TTEMPS(q) != 0 || !((q->u.h.type & 0xf000) == 0x5000 || q->u.h.opcode == 0x5b ||
                                                                    q->u.h.kind == TK_CALL) ||
                                              q->u.h.opcode == OPENTERLOAD || q->u.h.opcode == OPLEAVESTORE;
                             q = q->u.h.next)
                            ;
                        if (q == t)
                            wlive = 0;
                    }
                }
                else {                                      // W dies below the top: move its copy up to where it is on top
                    int i;
                    TUPLE* q = t->u.h.next;

                    for (i = top; img[i] != g; i--)
                        q = q->u.h.next;
                    t->u.ins.prev->u.h.next = t->u.h.next;
                    t->u.h.next->u.ins.prev = t->u.ins.prev;
                    t->u.h.next = q->u.h.next;
                    q->u.h.next = t;
                    t->u.ins.prev = q;
                    t->u.h.next->u.ins.prev = t;
                }
            }
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                GLOBREG* r;
                int i;

                if (!X87_GR_LEAF(l))
                    continue;
                r = (GLOBREG*)l->u.reg.reg;
                if (r->color == 0) {
                    if (r != g)
                        SbvSetBitInl(r->id, live);          // an uncoloured web is born
                    continue;
                }
                for (i = 0; i <= top; i++)
                    if (img[i] == r)
                        break;
                if (i > top) {
                    top++;
                    img[top] = r;
                    if (r == g)
                        wlive = 1;
                }
            }
            if (wlive) {
                TDEPTH(t)++;
                if (TDEPTH(t) == 8)
                    full = 1;
            }
            if (full && TTEMPS(t) == 0 && t->u.h.opcode != OPENTERLOAD && t->u.h.opcode != OPLEAVESTORE) {
                TUPLE* q;

                full = 0;
                if (live->head != 0) {                      // split every uncoloured web live here
                    ColMakeSplitPoint(AFTER_MARKER(t), 0, 0, live);
                    SbvOr(live, splits);
                    b->n.flags |= 0x40000;
                }
                for (q = t->u.ins.prev; q->u.h.kind != TK_BLOCK; q = q->u.ins.prev) {   // and those the expression before it uses
                    int pass;

                    if (!(q->u.h.iflags & 1) || q->u.h.opcode == OPENTERLOAD || q->u.h.opcode == OPLEAVESTORE)
                        continue;
                    for (pass = 0; pass < 2; pass++) {
                        TUPLE* l;

                        if (pass == 0 && TTEMPS(q) == 0)
                            continue;
                        for (l = pass == 0 ? q->u.instr.dst : q->u.instr.src; l != 0; l = l->u.h.next) {
                            if (X87_GR_LEAF(l) && ((GLOBREG*)l->u.reg.reg)->color == 0 && l->u.reg.reg != w) {
                                SBV* one = SbvCreate(8);

                                SbvSetBitInl(((GLOBREG*)l->u.reg.reg)->id, one);
                                ColMakeSplitPoint(AFTER_MARKER(q), 0, 0, one);
                                ColMakeSplitPoint(AFTER_MARKER(q->u.ins.prev), 0, 0, one);
                                SbvFreeList(one);
                                SbvFreeInl(one);
                                SbvSetBitInl(((GLOBREG*)l->u.reg.reg)->id, splits);
                                b->n.flags |= 0x40000;
                            }
                        }
                    }
                    if (TTEMPS(q) == 0)
                        break;
                }
            }
        }
        // W leaves the block on the stack: hand the image to every successor (an airlock if it has other preds)
        if (wlive) {
            GREDGE* se;

            for (se = b->n.succs; se != 0; se = se->next_succ) {
                BLOCK* s = (BLOCK*)se->dst;

                if (!SbvTestBit(s->liveIn, g->id))
                    continue;
                if (s->n.preds->next_pred == 0) {           // only b comes in: the successor takes the image as is
                    memcpy(s->icmAvailOut, img, sizeof(img));
                }
                else {                                      // otherwise an airlock block holds W's pop
                    BLOCK* air = (BLOCK*)FgInsertAirlockBlock((ARC*)se, f, b, s);
                    TUPLE* at = air->first->u.h.next->u.h.kind == TK_LABEL ? air->first->u.h.next : air->first;
                    TUPLE* pop;

                    air->liveIn = SbvCreateFrom(s->liveIn);
                    air->liveOut = SbvCreateFrom(s->liveIn);
                    air->present = SbvCreateFrom(s->liveIn);
                    air->regsIn = SbvCreate(1);
                    air->regsOut = SbvCreate(1);
                    air->regsTaken = SbvCreate(8);
                    air->f17e = s->f17e;
                    air->loop = s->loop;
                    air->icmAvailOut = (SBV*)getmem(7, 0x20);
                    memcpy(air->icmAvailOut, img, sizeof(img));
                    pop = TupMakeUnary(OPX_FSTP, ty, RegLeafOf(g->sym, w, ty), PhysLeaf(ST0, ty), TupInsertAfter, at);
                    pop->u.instr.src->u.leaf.lflags2 |= 0x10;
                    SbvSetBitInl(g->id, air->liveIn);
                    SbvSetBitInl(g->id, air->present);
                }
            }
        }
        memcpy(b->icmAvailOut, img, sizeof(img));
        for (top = 0; top < 8 && img[top] != g; top++)
            ;
        b->spX = top + 1;
    }
    for (b = g->firstBlk;; b = (BLOCK*)b->n.next) {
        b->spX = 0;
        if (b == g->lastBlk)
            break;
    }
    SbvFreeList(live);
    SbvFreeInl(live);
    if (splits->head == 0) {
        SbvFreeInl(splits);
        return 0;
    }
    return splits;
}

// 10c377a0  rewrite the coloured webs as real ST registers: walk every block with a model of the stack (the
// predecessor's image), give each web operand its ST(top - slot), turn first-defs into fld, pops into fstp, and
// finally release the webs.  [The fxch / pop-folding corner cases of the original are simplified here]
void __fastcall FPRewriteAsReal(FUNC* f, SBV* all, SBV* colored)
{
    BLOCK* b;
    SBVITER it;
    unsigned id;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        GLOBREG* img[8];
        int top;
        TUPLE* t;
        TUPLE* tnext;
        int extra = 0;                  // pops already folded into earlier instructions

        if (b->n.preds == 0)
            memset(img, 0, sizeof(img));
        else
            memcpy(img, ((BLOCK*)b->n.preds->src)->icmAvailOut, sizeof(img));
        for (top = 0; top < 8 && img[top] != 0; top++)
            ;
        top--;
        for (t = b->first; t != b->end; t = tnext) {
            TUPLE* l;
            int delta;

            tnext = t->u.h.next;
            TDEPTH(t) = 0;
            if (!(t->u.h.iflags & 1) ||
                !((t->u.h.type & 0xf000) == 0x5000 || t->u.h.opcode == 0x5b ||
                  ((Module->flags44c & 0x8000000) && t->u.h.opcode == 0x5a) || t->u.h.kind == TK_CALL ||
                  (t->u.h.kind == TK_EHINSTR && t->u.h.opcode == 0x2ce)))
                continue;
            if (TTEMPS(t) != 0x13) {
                for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                    GLOBREG* r;
                    int i;

                    if (!X87_GR_LEAF(l))
                        continue;
                    r = (GLOBREG*)l->u.reg.reg;
                    for (i = 0; i <= top && img[i] != r; i++)
                        ;
                    if (!(l->u.leaf.lflags2 & 0x10)) {          // a plain use: it stays on the stack
                        if (i <= top)
                            l->u.reg.reg = RSYM(ST0 + (top - i) + extra);
                        continue;
                    }
                    if (i > top)
                        continue;
                    if (t->u.h.opcode != 0x63 && t->u.h.opcode != OPX_FLD) {
                        l->u.reg.reg = i == top ? RS_ST0 : RSYM(ST0 + (top - i) + extra);
                        if (i == top) {
                            img[top] = 0;
                            top--;                              // it pops
                        }
                        else {                                  // closes the gap, the pop becomes a later fstp
                            int j;

                            for (j = i; j < top; j++)
                                img[j] = img[j + 1];
                            img[top] = 0;
                            top--;
                            extra++;
                        }
                    }
                    else {                                      // an fld / fstp of the web itself
                        l->u.reg.reg = RSYM(ST0 + (top - i) + extra);
                        if (t->u.h.opcode == 0x63) {
                            for (; i < top; i++)
                                img[i] = img[i + 1];
                            img[top] = 0;
                            top--;
                        }
                    }
                }
            }
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                GLOBREG* r;
                int i;

                if (!X87_GR_LEAF(l))
                    continue;
                r = (GLOBREG*)l->u.reg.reg;
                for (i = 0; i <= top && img[i] != r; i++)
                    ;
                if (i <= top)
                    l->u.reg.reg = RSYM(0x30 + (top - i - 1));  // already on the stack: its slot
                else {                                          // first def: it is pushed
                    top++;
                    img[top] = r;
                    l->u.reg.reg = RS_ST0;
                    t->u.h.opcode = t->u.h.opcode == 0x63 ? 0x62 : OPX_FLD;
                }
            }
            delta = LfFPRegsPressure(t);                        // pops the instruction itself performs
            if (delta < 0) {
                img[top] = 0;
                top--;
                if (delta == -2) {
                    img[top] = 0;
                    top--;
                }
            }
        }
        memcpy(b->icmAvailOut, img, sizeof(img));
    }
    // the webs are real registers now: release their lists
    for (id = SbvNext(all); id != 0xffffffff; id = SbvNextInl(0)) {
        GLOBREG* g = ColGetGlobregInl(id);
        DEFLIST* d = GDEFS(g);
        DEFLIST* e = GENDS(g);
        DEFLIST* p;

        for (p = d; p->next != 0; p = p->next)
            ;
        p->next = (DEFLIST*)FreeDefListNodes;
        FreeDefListNodes = e;
        for (p = e; p->next != 0; p = p->next)
            ;
        p->next = d;
        ColRemoveGlobregFromHashTable(g, 0);
    }
}

// 10c38530  take the webs of `splits` out of the priority list, marking them split (fl5 & 2) and freeing their lists
SYM* __fastcall FPRemoveSplitGlobregs(SYM* splitsSym, SYM* head0)
{
    SBV* splits = (SBV*)splitsSym;
    GLOBREG* head = (GLOBREG*)head0;
    unsigned id;

    for (id = SbvNext(splits); id != 0xffffffff; id = SbvNextInl(0)) {
        GLOBREG* g = ColGetGlobregInl(id);
        DEFLIST* d = GDEFS(g);
        DEFLIST* e;
        DEFLIST* p;

        g->fl5 |= 2;
        for (p = d; p->next != 0; p = p->next)
            ;
        p->next = (DEFLIST*)FreeDefListNodes;
        e = GENDS(g);
        for (p = e; p->next != 0; p = p->next)
            ;
        p->next = d;
        FreeDefListNodes = e;
        if (g == head) {
            head = g->next;
            if (head != 0)
                head->u18.prev = 0;
        }
        else {
            g->u18.prev->next = g->next;
            if (g->next != 0)
                g->next->u18.prev = g->u18.prev;
        }
    }
    return (SYM*)head;
}

// 10c38690  a split point before t (before the marker that follows it if there is one)
__declspec(noinline) TUPLE* __fastcall FPMakeSplitPoint(TUPLE* t, SBV* plus)
{
    TUPLE* before = t;

    if (before->u.h.next->u.h.opcode == 0x296)
        before = before->u.h.next;
    return ColMakeSplitPoint(before, 0, 0, plus);
}

// 10c386b0  cost of an fld of a dying value: 1 float / 2 double (3 / 6 at /Os)
int __fastcall FLDCost(SYM* s, FUNC* f)
{
    if (Speed) {
        if (!FpIsSingle(s, f))
            return 2;
        else
            return 1;
    }
    if (s->kind == SK_TMP || s->kind == 4 || s->kind == 5 || s->kind == 6)
        return 3;
    else
        return 6;
}

// 10c38710  cost difference of a use: 0 float, 1 double (1 / 4 at /Os)
__declspec(noinline) int __fastcall FOPCostDif(SYM* s, FUNC* f)
{
    if (Speed) {
        if (FpIsSingle(s, f))
            return 0;
        return 1;
    }
    if (s->kind == SK_TMP || s->kind == 4 || s->kind == 5 || s->kind == 6)
        return 1;
    return 4;
}

// 10c38770  hoist t (an enterload of `sym`) out of the loop: put a copy at the start of every block the loop exits to
// (an airlock block when that block has other predecessors), then delete t
void __fastcall FPHoistOutOfLoop(LOOP* loop, TUPLE* t, SYM* sym, SBV* unused, FUNC* f)
{
    LOOP* outer = loop;
    LOOPEXIT* x;

    // the outermost enclosing loop that still references the variable
    if (loop->parent != 0) {
        LOOP* l = loop;

        do {
            outer = l;
            if (!SbvTestBit(LOOP_SBV38(outer), *sym->vinfo))
                break;
            l = outer->parent;
        } while (l != 0);
    }
    for (x = outer->exits; x != 0; x = x->next) {
        BLOCK* eb = x->block;
        GREDGE* se;

        for (se = eb->n.succs; se != 0; se = se->next_succ) {
            BLOCK* s = (BLOCK*)se->dst;
            BLOCK* at = s;
            TUPLE* p;
            TUPLE* copy;
            GLOBREG** img = (GLOBREG**)eb->icmAvailOut;
            GLOBREG* g = (GLOBREG*)t->u.instr.dst->u.reg.reg;
            int slot = 0;
            int top;
            int i;

            if (s->loop == outer)
                continue;
            if (s->n.preds->next_pred != 0) {               // other predecessors: put the copy in an airlock block
                at = (BLOCK*)FgInsertAirlockBlock((ARC*)se, f, eb, s);
                at->liveIn = SbvCreateInl(s->liveIn->kind);
                SbvCopy(s->liveIn, at->liveIn);
                SbvMinus(s->liveIn, at->liveIn);
                at->liveOut = SbvCreateInl(s->liveIn->kind);
                SbvCopy(s->liveIn, at->liveOut);
                SbvMinus(s->liveIn, at->liveOut);
                at->present = SbvCreateInl(s->liveIn->kind);
                SbvCopy(s->liveIn, at->present);
                SbvMinus(s->liveIn, at->present);
                at->regsIn = SbvCreateInl(1);
                at->regsOut = SbvCreateInl(1);
                at->regsTaken = SbvCreateInl(8);
                at->f17e = s->f17e;
                at->loop = s->loop;
                at->icmAvailOut = (SBV*)getmem(7, 0x20);
                memcpy(at->icmAvailOut, eb->icmAvailOut, 0x20);
            }
            // the first real instruction of the block that does not already use the web
            for (p = at->first; p != at->end; p = p->u.h.next) {
                TUPLE* l;

                if (!(p->u.h.iflags & 1))
                    continue;
                for (l = p->u.instr.src; l != 0; l = l->u.h.next)
                    if (l->u.h.kind == TK_REG && l->u.reg.sym == sym)
                        goto used;
                continue;
used:
                break;
            }
            if (p->u.h.opcode != OPX_FST && p->u.h.opcode != 0x63)
                ;
            for (top = 0; img[top] != g && top < 7; top++)
                ;
            slot = top;
            for (i = slot + 1; i < 8 && img[i] != 0; i++)
                ;
            i--;
            for (p = at->first; !(p->u.h.iflags & 1) && p->u.h.kind != TK_EXIT && p != at->end; p = p->u.h.next)
                ;
            copy = TupCopy(t);
            copy->u.ins.prev = p->u.ins.prev;
            p->u.ins.prev = copy;
            copy->u.h.next = p;
            copy->u.ins.prev->u.h.next = copy;
            if (i != slot) {                                // the value is not on top: bring it up with an fxch
                TUPLE* xch = TupMakeUnary(OPX_FXCH, copy->u.h.type, PhysLeaf(ST0, copy->u.h.type),
                                          PhysLeaf(ST0 + (i - slot), copy->u.h.type), TupInsertBefore, copy);
                TupCopy(xch);
            }
        }
    }
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
}

// 10c38ce0  can the pop of the value defined by t be folded into the next instruction?
int __fastcall CanFoldPop(TUPLE* t)
{
    SYM* s = t->u.instr.dst->u.reg.sym;
    TUPLE* n;

    if (s->kind == SK_TMP && s->def != 0) {
        n = t->u.h.next;
        if ((n->u.h.iflags & 1) && n->u.instr.src != 0 && n->u.instr.src->u.h.kind == TK_REG &&
            n->u.instr.src->u.reg.sym == s) {
            switch (n->u.h.opcode) {
            case 0x5c: case 0x5d: case 0x5e: case 0x62: case 0x63:
                return 1;
            }
        }
    }
    return 0;
}

// 10c38d40  t's temporary result sits between a copy chain and its use: move t down past the copies that carry
// it to the first instruction that needs it
void __fastcall MoveEndPoints(TUPLE* t)
{
    TUPLE* prev = t->u.ins.prev;
    TUPLE* p = prev;
    TUPLE* after;
    TUPLE* q;

    if (p->u.h.opcode == 0x63) {
        TUPLE* s;
        TUPLE* d;
        do {
            s = p->u.instr.src;
            if (s->u.h.kind != TK_REG || s->u.reg.reg->kind != SK_GR)
                break;
            d = p->u.instr.dst;
            if (d->u.h.kind != TK_REG || d->u.reg.sym->kind != SK_REG)
                break;
            p = p->u.ins.prev;
        } while (p->u.h.opcode == 0x63);
    }
    after = p->u.h.next;
    if (after == t)
        return;
    q = t->u.h.next;
    while (!((q->u.instr.dst != 0 && (q->u.instr.dst->u.h.type & 0xf000) == 0x5000 && q->u.instr.dst->u.h.kind == TK_REG &&
              q->u.instr.dst->u.reg.reg->kind == SK_GR)) &&
           (TTEMPS(q) != 0 || q->u.h.opcode == OPENTERLOAD || q->u.h.opcode == OPLEAVESTORE) &&
           !(q->u.h.opcode == 0x63 && q->u.instr.src->u.h.kind == TK_REG && q->u.instr.src->u.reg.reg->kind == SK_GR &&
             q->u.instr.dst->u.h.kind == TK_REG && q->u.instr.dst->u.reg.reg->kind == SK_REG))
        q = q->u.h.next;
    if (q->u.instr.dst == 0 || (q->u.instr.dst->u.h.type & 0xf000) != 0x5000)
        q = q->u.h.next;
    // splice the run [prev .. t) in front of q
    if (after->u.ins.prev != 0)
        after->u.ins.prev->u.h.next = prev->u.h.next ? prev->u.h.next : 0;
    if (prev->u.h.next != 0)
        prev->u.h.next->u.ins.prev = after->u.ins.prev;
    after->u.ins.prev = q->u.ins.prev;
    q->u.ins.prev = prev;
    prev->u.h.next = q;
    after->u.ins.prev->u.h.next = after;
}

// 10c38e40  can W's life be stretched from its dying use (before e) down to Z?  Nothing in between may write a web,
// let a coloured web outside Y die, or be 8 deep, and at most one block start may be crossed.  On success W's use
// stops dying and a dummy dying use (0x2d9) is put before Z; returns the dummy, 0 if not possible
// tuple.obj's TupAlloc with the constant kind, inlined here as LTCG inlines it at this site
__forceinline static TUPLE* TupAllocAt(unsigned size, unsigned char kind)
{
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
TUPLE* __fastcall CanExtendLifetime(SYM* w, TUPLE* e, TUPLE* z, SBV* Y)
{
    GLOBREG* g = (GLOBREG*)w;
    TUPLE* use;
    TUPLE* p;
    BLOCK* crossed = 0;
    TUPLE* dummy;
    TUPLE* l;

    // W's dying use: back from e
    for (use = e; use != 0;) {
        if (use->u.h.iflags & 1)
            for (l = use->u.instr.src; l != 0; l = l->u.h.next)
                if (l->u.h.kind == TK_REG && (l->u.leaf.lflags2 & 0x10) && l->u.reg.reg == w)
                    goto found;
        use = use->u.ins.prev;
        if (use == 0)
            break;
        if (use->u.h.kind == TK_BLOCK)
            return 0;
    }
found:
    p = use;
    if (p != 0) {
        while (p != z) {
            if (!(p->u.h.iflags & 1)) {
                if (p->u.h.kind == TK_BLOCK && p->u.ins.x20.bb != 0) {
                    GREDGE* ed;

                    if (crossed != 0)
                        return 0;                           // two block starts
                    crossed = p->u.ins.x20.bb;
                    for (ed = crossed->n.preds; ed != 0; ed = ed->next_pred)
                        if (!SbvTestBit(((BLOCK*)ed->src)->liveOut, g->id))
                            return 0;                       // W must be live out of every predecessor
                }
            }
            else {
                TUPLE* d = p->u.instr.dst;

                if (d != 0 && (d->u.h.type & 0xf000) == 0x5000 && d->u.h.kind == TK_REG && d->u.reg.reg->kind == SK_GR)
                    return 0;                               // writes a web
                for (l = p->u.instr.src; l != 0; l = l->u.h.next)
                    if ((l->u.h.type & 0xf000) == 0x5000 && l->u.h.kind == TK_REG && (l->u.leaf.lflags2 & 0x10) &&
                        l->u.reg.reg->kind == SK_GR && ((GLOBREG*)l->u.reg.reg)->color != 0 &&
                        !SbvTestBit(Y, ((GLOBREG*)l->u.reg.reg)->id))
                        return 0;                           // a coloured web outside Y dies
                if (TDEPTH(p) == 8)
                    return 0;
            }
            p = p->u.h.next;
            if (p == 0)
                break;
        }
        if (p == 0 && z != 0)
            return 0;
    }
    else if (z != 0)
        return 0;
    if (crossed != 0) {                                     // W is now live through the crossed block
        SbvSetBitInl(g->id, crossed->liveIn);
        SbvSetBitInl(g->id, crossed->present);
        g->lastBlk = crossed;
    }
    // W's use stops dying ...
    for (p = use; p != 0; p = p->u.ins.prev)
        if (p->u.h.iflags & 1) {
            for (l = p->u.instr.src; l != 0; l = l->u.h.next)
                if (l->u.h.kind == TK_REG && l->u.reg.reg == w) {
                    l->u.leaf.lflags2 &= ~0x10;
                    goto cleared;
                }
        }
cleared:
    // ... and a dummy dying use goes before Z
    {
        TUPLE* leaf;

        dummy = TupAllocAt(0x34, TK_EHINSTR);
        dummy->u.h.iflags |= 1;
        dummy->u.h.opcode = 0x2d9;
        dummy->u.h.type = 0x5008;
        dummy->u.ins.line = LineOffset;
        leaf = TupAllocAt(0x20, TK_REG);
        leaf->u.h.iflags |= 1;
        leaf->u.h.opcode = OPREG;
        leaf->u.h.type = 0x5008;
        leaf->u.reg.sym = g->sym;
        leaf->u.reg.reg = w;
        TupAppendSrc(dummy, leaf);
    }
    dummy->u.instr.src->u.leaf.lflags2 |= 0x10;
    dummy->u.ins.prev = z->u.ins.prev;
    z->u.ins.prev = dummy;
    dummy->u.h.next = z;
    dummy->u.ins.prev->u.h.next = dummy;
    if (use != 0 && (use->u.h.iflags & 1))
        dummy->u.h.iflags |= 0x10;                          // remembers that the use was a real instruction
    return dummy;
}

// 10c39200  take the dummy dying use back out; the use it was standing in for dies again
void __fastcall UndoDummy(TUPLE* dummy)
{
    __int64 align_pad = 0;
    (void)align_pad;
    if (dummy->u.h.iflags & 0x10) {
        TUPLE* p = dummy->u.ins.prev;
        SYM* want = dummy->u.instr.src->u.reg.reg;

        for (;; p = p->u.ins.prev) {
            TUPLE* l;

            if (!(p->u.h.iflags & 1))
                continue;
            for (l = p->u.instr.src; l != 0; l = l->u.h.next)
                if (l->u.h.kind == TK_REG && l->u.reg.reg == want) {
                    l->u.leaf.lflags2 |= 0x10;
                    goto done;
                }
        }
    }
done:
    dummy->u.ins.prev->u.h.next = dummy->u.h.next;
    dummy->u.h.next->u.ins.prev = dummy->u.ins.prev;
    TupFree(dummy);
}

// 10c39270  in a one-block loop, keep a loop-invariant indirect store's value on the x87 stack: load it in the landing
// pad into a new coloured web, and drop the stack copies of webs that end in the loop
void __fastcall FPSinkIndirStores(void)
{
    LOOP* lp;

    for (lp = (LOOP*)SingleBlockLoops; lp != 0; lp = (LOOP*)*(void**)((char*)lp + 0x30)) {
        BLOCK* b = lp->head;
        BLOCK* pad = (BLOCK*)b->n.prev;
        BLOCK* after = (BLOCK*)b->n.next;
        GLOBREG** img;
        TUPLE* endt;
        int nimg = 0;
        TUPLE* t;

        // the shape: pad -> b -> (b | after), nothing else
        if (b->n.succs->next_succ == 0 || ((GREDGE*)pad->n.succs)->dst != (GRNODE*)b || ((GREDGE*)pad->n.succs)->next_succ != 0)
            continue;
        if (after->n.preds->src != (GRNODE*)b || after->n.preds->next_pred != 0)
            continue;
        if (!((GREDGE*)b->n.succs)->dst == 0 &&
            !(((GREDGE*)b->n.succs)->dst == (GRNODE*)b || ((GREDGE*)b->n.succs)->dst == (GRNODE*)after))
            continue;
        if (!(((GREDGE*)b->n.succs->next_succ)->dst == (GRNODE*)b || ((GREDGE*)b->n.succs->next_succ)->dst == (GRNODE*)after))
            continue;
        img = (GLOBREG**)b->icmAvailOut;
        endt = b->end;
        if (img[0] != 0) {                                  // webs that end in the loop: drop the copy that feeds them
            int skip = 0;

            for (nimg = 0; nimg < 8 && img[nimg] != 0; nimg++) {
                GLOBREG* g = img[nimg];
                DEFLIST* e;

                for (e = GENDS(g); e != 0; e = e->next) {
                    TUPLE* at = e->tup;
                    TUPLE* copy;
                    TUPLE* firstdef;
                    TUPLE* q;

                    for (; at->u.h.kind != TK_BLOCK || at->u.ins.x20.bb == 0; at = at->u.ins.prev)
                        ;
                    if (at->u.ins.x20.bb != b)
                        continue;
                    if (e->tup->u.h.kind == TK_BLOCK) {
                        skip = 1;
                        break;
                    }
                    // the dying copy (fstp) of the web, and its first write in the block
                    for (copy = b->first; copy != endt &&
                                          !(copy->u.h.opcode == 0x63 && copy->u.instr.src->u.h.kind == TK_REG &&
                                            copy->u.instr.src->u.reg.reg == (SYM*)g && (copy->u.instr.src->u.leaf.lflags2 & 0x10));
                         copy = copy->u.h.next)
                        ;
                    for (firstdef = b->first; firstdef != endt; firstdef = firstdef->u.h.next)
                        if ((firstdef->u.h.iflags & 1) && firstdef->u.instr.dst != 0 && firstdef->u.instr.dst->u.h.kind == TK_REG &&
                            firstdef->u.instr.dst->u.reg.reg == (SYM*)g)
                            break;
                    if (firstdef->u.h.opcode == OPENTERLOAD) {
                        skip = 1;
                        break;
                    }
                    for (q = copy->u.h.next; q != firstdef; q = q->u.h.next)    // no call or full stack in between
                        if ((q->u.h.iflags & 1) &&
                            ((q->u.h.kind == TK_CALL && CALL_NOT_X87FREE(q)) ||
                             (q->u.h.kind == TK_EHINSTR && q->u.h.opcode == 0x2ce) || TDEPTH(q) == 8)) {
                            skip = 1;
                            break;
                        }
                    if (skip)
                        break;
                    for (q = copy->u.h.next; q != firstdef; q = q->u.h.next)
                        if (q->u.h.iflags & 1)
                            TDEPTH(q)++;
                    copy->u.ins.prev->u.h.next = copy->u.h.next;
                    copy->u.h.next->u.ins.prev = copy->u.ins.prev;
                    TupFree(copy);
                }
                if (skip)
                    break;
            }
            if (skip || nimg > 6)
                continue;
        }
        for (t = b->first; t != endt; t = t->u.h.next) {
            TUPLE* st;

            if (!(t->u.h.iflags & 1) || (st = t->u.instr.dst) == 0 || st->u.h.kind != TK_INDIR ||
                (st->u.h.type & 0xf000) != 0x5000 || st->u.h.opcode != 0x27c)
                continue;
            {
                // st is a store through a loop-invariant pointer web; the value must be loop-invariant too and
                // nothing in the loop may alias it
                SYM* base = ((TUPLE*)st->u.mem.base)->u.reg.reg;
                GLOBREG* bg;
                TUPLE* q;
                int clash = 0;

                if (base->kind != SK_GR)
                    continue;
                bg = (GLOBREG*)base;
                if (!SbvTestBit(bg->avail, bg->id) || !SbvTestBit((SBV*)b, bg->id))
                    continue;
                for (q = b->first; q != endt && !clash; q = q->u.h.next) {
                    TUPLE* l;

                    if (!(q->u.h.iflags & 1))
                        continue;
                    if ((q->u.h.kind == TK_CALL && CALL_NOT_X87FREE(q)) || (q->u.h.kind == TK_EHINSTR && q->u.h.opcode == 0x2ce) ||
                        TDEPTH(q) == 8) {
                        clash = 1;
                        break;
                    }
                    for (l = q->u.instr.dst; l != 0; l = l->u.h.next)
                        if ((l->u.h.kind == TK_REG && l->u.reg.reg == base) ||
                            (l->u.h.kind == TK_SYM && ItfIsMemberOfPas(l->u.sym.u.sym, 0)) ||
                            ((l->u.h.kind == TK_INDIR || l->u.h.kind == TK_SYMSET) && l != st && ItfPasInterf(0, 0)))
                            clash = 1;
                    for (l = q->u.instr.src; l != 0 && !clash; l = l->u.h.next) {
                        if (l->u.h.kind == TK_SYM && ItfIsMemberOfPas(l->u.sym.u.sym, 0))
                            clash = 1;
                        else if (l->u.h.kind == TK_INDIR && ItfPasInterf(0, 0)) {
                            // another load of the same cell is fine, anything else may alias
                            if (!(l->u.h.opcode == 0x27c && (l->u.h.type & 0xf000) == 0x5000))
                                clash = 1;
                        }
                    }
                }
                if (clash)
                    continue;
                // a new coloured web for the cell: fld in the pad, the loop uses it, and the exit stores it
                {
                    SYM* tmp = SymMakeTmpReg(st->u.h.type);
                    GLOBREG* nw = GrgNewGlobreg(tmp);
                    TUPLE* leaf;
                    TUPLE* ld;

                    nw->fl5 &= ~1;
                    nw->color = RS_ST0;
                    leaf = RegLeafOf(tmp, (SYM*)nw, st->u.h.type);
                    ld = TupMakeTmpUnary(OPX_FLD, st->u.h.type, st, TupInsertBefore, pad->end);
                    ld->u.instr.dst->u.reg.reg = RS_ST0;
                    TDEPTH(ld) = (u8)nimg;
                    TTEMPS(ld) = 1;
                    img[nimg] = nw;
                    ((GLOBREG**)pad->icmAvailOut)[nimg] = nw;
                    TupReplaceDst(t, st, leaf);
                    for (q = b->first; q != endt; q = q->u.h.next)
                        if (q->u.h.iflags & 1)
                            TDEPTH(q)++;
                    SbvSetBit(nw->id, after->liveIn);
                    SbvSetBit(nw->id, after->present);
                    nw->lastBlk = after;
                    nimg++;
                    if (nimg > 6)
                        break;
                }
            }
        }
    }
}
