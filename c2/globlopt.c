// c2.dll globlopt.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\globlopt.obj): the loop optimizer.
// Induction variables, strength reduction, linear-function test replacement, counted loops, block-move init,
// scalar replacement and address-mode building, run per loop by GoptOptimizeLoop (docs/c2/loopopt.md).
// Functions are in the original's address order; each has its VA.
#include "c2.h"

// NOINL marks functions the original kept out of line but our /LTCG link would inline into their only caller.
// It only steers the probe build; the original source had no such marker (its callees differed in size).
#define NOINL __declspec(noinline)

/* ---- module data (.data / .bss) ---- */
POOL LoptPool;                                 // 0x10d0ed1c = Pools[5] (memallo's kind-5 pool); own copy for the probe
u8 LoptRemoveArtificialSideEffects;            // 0x10d06a27
u8 LoptInGlobLoopOpt;                          // 0x10d07497
u32 LoptMustBeInductionVariable;               // 0x10d0d750 SYM key, -1 = none
SBV* LoptInductionVariable;                    // 0x10d0d754
SBV* LoptIrregularInductionVariableBases;      // 0x10d0d758
SBV* LoptRegionConstant;                       // 0x10d0d75c
SBV* LoptScalarReplacement;                    // 0x10d0d760
SBV* LoptNonInductionVariable;                 // 0x10d0d764
SBV* LoptCantCopyProp;                         // 0x10d0d768
SBV* LoptInductionVariableWidenOk;             // 0x10d0d76c
SBV* LoptInitializedWithInductionVariable;     // 0x10d0d770
SBV* LoptAvail;                                // 0x10d0d774
SBV* LoptInitAssign;                           // 0x10d0d778
SBV* LoptEquivInductionVariables;              // 0x10d0d77c
SBV* LoptScratch;                              // 0x10d0d780
SBV* LoptSymReferenced;                        // 0x10d0d784
GOPTLIST* LoptCandidateList;                   // 0x10d0d788
GOPTLIST* LoptScratchList;                     // 0x10d0d78c
GOPTLIST* LoptDeleteList;                      // 0x10d0d790
GOPTLIST* LoptInitList;                        // 0x10d0d794
SYM* LoptSymWorkListHead;                      // 0x10d0d798 linked through SYM.hshIndirNext
SYM* LoptSymWorkListTail;                      // 0x10d0d79c
u8 LoptKeepDeadStoredIrregularInductiveVars;   // 0x10d12330
u16 LoptCounterType;                           // 0x10d12334
TUPLE* LoptFinalValueLoopControl;              // 0x10d12338 the loop-control final-value assign
TUPLE* LoptLoopCountTemp;                      // 0x10d1233c
TUPLE* LoptScratchBufferTail;                  // 0x10d12340
TUPLE* LoptScratchBufferHead;                  // 0x10d12344
TUPLE* LoptCalcBufferTail;                     // 0x10d12348
TUPLE* LoptCalcBufferHead;                     // 0x10d1234c

/* ======== LoptOptimizeLoop .. LoptFindIncrementAddSub ======== */
/* --- part 1 (P1): 0x10b39c50 .. 0x10b3c730 --- */

/* Kinds of leaf the region-constant tests accept outright: constants (7, 8, 9) and addresses (3, 4). */
#define LOPT_CONST_KINDS 0x380
#define LOPT_ADDR_KINDS  0x18

/* Reset the kind-5 heap the loop optimizer allocates its lists and bit vectors from: free the pool, then drop the
 * kind-5 bit-vector free lists that pointed into it (LoptInit / LoptTerm). */
#define LOPT_RESET_HEAP() do {                                                                                  \
    freelst(&LoptPool);                                                                                         \
    LoptPool.head = 0; LoptPool.f08 = 0; LoptPool.f04 = 0; LoptPool.f10 = 0; LoptPool.f0c = 0;                  \
    rgsbvFreeList[5] = 0; rgsbvFreeLast[5] = 0; rgbvFreeList[5] = 0;                                            \
} while (0)

/* Mark every member of every symbol in points-at set `pas_` in `set_` (one level of nested sets: a SYM of kind
 * SK_12 stands for the list at SYM+0x34). Written out twice in LoptFindNonInductionVariables. */
#define LOPT_MARK_PAS(pas_, set_) do {                                                                          \
    u32 pas = (pas_);                                                                                           \
    PASNODE *p, *outer;                                                                                         \
    if (pas >= (u32)NextPasIndex)                                                                               \
        pas = ((PASMAPENT*)PASMap)[pas - NextPasIndex].pas;                                                     \
    outer = 0;                                                                                                  \
    for (p = ((PASNODE**)PointsAtSets)[pas]; p; ) {                                                             \
        SYM* s = p->sym;                                                                                        \
        SYM* m;                                                                                                 \
        if (s->kind == SK_12) {                                                                                 \
            outer = p;                                                                                          \
            p = SYM_PASLIST(s);                                                                                 \
            if (!p) { p = outer->next; outer = 0; continue; }                                                   \
            s = p->sym;                                                                                         \
        }                                                                                                       \
        for (m = s->base; m; m = m->equivNext)                                                                  \
            SbvSetBit(m->key, (set_));                                                                          \
        p = p->next;                                                                                            \
        if (!p && outer) { p = outer->next; outer = 0; }                                                        \
    }                                                                                                           \
} while (0)

/* Do two members of one equivalence class overlap in memory? */
#define SYM_OVERLAP(a, b) ((a)->offset < (b)->size + (b)->offset && (b)->offset < (a)->size + (a)->offset)

// 0x10b39c50: optimize one loop (called per loop, innermost first, by GoptOptimizeLoop): find the induction
// variables, then strength reduction, test replacement, address modes, counted loops; see docs/c2/loopopt.md
void __fastcall LoptOptimizeLoop(GLOOP* loop, FUNC* func)
{
    int changed, removed;

    if (loop->prePad->n.flags & 0x2000000)
        return;
    LoptInit(loop);
    LoptFindNonInductionVariables(loop);
    changed = (u8)LoptFindInductionVariables(loop);
    LoptCalcDefUse(loop);
    LoptCheckEquivClassVars(loop);
    if (LoptCalcLoopCount(loop, func)) {
        GoptDoIVCPROPCHECK = 1;
        changed |= LoptCombineInductionVariables(loop, func);
        changed |= LoptScalarReplace(loop, func);
        LoptKeepDeadStoredIrregularInductiveVars = 1;
        SbvFreeList(LoptIrregularInductionVariableBases);
        LoptStrengthReduce(loop, func, changed);
        LoptOptimizeLandingPadPhase1(loop, func);
        LoptSaveInitInfo(loop);
        LoptEliminateInductionVariables(loop, func);
        LoptBlockMoveInit(loop, func);
        LoptCalcDefUse(loop);
        LoptCombineInductionVariables(loop, func);
        LoptCalcDefUse(loop);
        LoptLinearFunctionTestReplace(loop, func);
        LoptEliminateInductionVariables(loop, func);
        LoptCalcDefUse(loop);
        LoptBuildAddressModes(loop);
        LoptKeepDeadStoredIrregularInductiveVars = 0;
        LoptCalcDefUse(loop);
        LoptCountedLoop(loop, func);
        LoptCalcDefUse(loop);
        LoptHoistFinalValues(loop, func);
        LoptSaveSubsumeInductionVariableInfo(loop);
        LoptSubsumeInductionVariables(loop, func);
        removed = LoptRemoveEmptyLoop(loop, func);
        GoptSimpleConstantFoldBlock(loop->pad, func);
        GoptRehashLexicalBlock(loop->pad, 1, 0);    // the callee ignores its flags; values not recoverable
        GoptDoCSE = 0;
        GoptDoRehashEditAssigns = 0;
        GoptOptimizeBlock(loop->pad, func);
        if (removed) {
            LoptOptimizeBlocks(loop, func, 5);
            GoptIgnoreIncrements = 1;
            GdfRemoveDeadStores(loop->pad, LoptGetLastBlock(loop));
            GoptIgnoreIncrements = 0;
        }
        LoptCleanUpLoop(loop, func);
        GoptDoIVCPROPCHECK = 0;
        LoptTerm(loop);
        return;
    }
    LoptOptimizeBlocks(loop, func, 0);
    GdfRemoveDeadStores(loop->head, LoptGetLastBlock(loop));
    GoptIgnoreIncrements = 0;
    LoptTerm(loop);
}

// 0x10b39df0: per-function setup: clear the optimizer's per-SYM state and make the loop optimizer's sets
void __fastcall LoptInitFunc(FUNC* func)
{
    SYMPOOL* pool;
    SYM* s;

    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind != SK_FREE) {
                SYMX(s)->gflags &= 0xffd9;
                SYMX(s)->uses = 0;
                SYMX(s)->defs = 0;
            }
        }
    }
    // SbvCreate is inlined by LTCG in the original (pop rgbvFreeList[8], or getmem(8, 8))
    LoptInductionVariable = SbvCreateInl(8);
    LoptInductionVariableWidenOk = SbvCreateInl(8);
    LoptRegionConstant = SbvCreateInl(8);
    LoptScalarReplacement = SbvCreateInl(8);
    LoptNonInductionVariable = SbvCreateInl(8);
    LoptCantCopyProp = SbvCreateInl(8);
    LoptAvail = SbvCreateInl(8);
    LoptScratch = SbvCreateInl(8);
    LoptInitializedWithInductionVariable = SbvCreateInl(8);
    LoptInitAssign = SbvCreateInl(8);
    LoptEquivInductionVariables = SbvCreateInl(8);
    LoptSymReferenced = SbvCreateInl(8);
    LoptIrregularInductionVariableBases = SbvCreateInl(8);
    LoptRemoveArtificialSideEffects = 0;
}

// 0x10b3a040: per-loop setup: canonicalize `-x` and `rc - x` into multiplies by -1 (so x's IV-ness shows),
// reset the per-loop state and make the two scratch tuple buffers
void __fastcall LoptInit(GLOOP* loop)
{
    BLOCK* blk;
    TUPLE *t, *next, *end;

    LoptInGlobLoopOpt = 1;
    LOPT_RESET_HEAP();
    GoptListNextAvail = 0;
    for (blk = loop->head; blk != (BLOCK*)loop->tail->n.next; blk = (BLOCK*)blk->n.next) {
        end = blk->end;
        for (t = blk->first->u.h.next; t != end; t = next) {
            next = t->u.h.next;
            t->u.h.iflags &= 0xbb;
            if (TUP_GMARK(t) == 7 || TUP_GMARK(t) == 8 || TUP_GMARK(t) == 10 || TUP_GMARK(t) == 11)
                TUP_GMARK(t) = 0;
            if (t->u.h.opcode == 0x293 && (t->u.h.type & 0xf000) == 0x1000 && !TupQuerySideEffectHelper(t, 1)) {
                // x = -a  ->  t = a * -1 ; x = t  (TupMakeIntConst and TupMakeHshBinary inlined in the original)
                TY ty = t->u.h.type;
                TUPLE* src = t->u.instr.src;
                TUPLE* mul = TupMakeHshBinary(OPMUL, ty, src, TupMakeIntConst(ty, -1), TupInsertBefore, t);
                mul->u.ins.line = t->u.ins.line;
                TupReplaceSrc(t, t->u.instr.src, mul->u.instr.dst);
            } else if (t->u.h.opcode == OPSUB && (t->u.h.type & 0xf000) == 0x1000) {
                // x = rc - a  ->  t1 = a * -1 ; t2 = t1 + rc ; x = t2   (rc region constant, a not)
                TUPLE* a = t->u.instr.src;
                TUPLE *c, *mul, *add;
                u32 bit = 1 << a->u.h.kind;
                if (!(bit & LOPT_CONST_KINDS) && !(bit & LOPT_ADDR_KINDS)) {
                    SYM* s;
                    if (a->u.h.kind != TK_SYM)
                        continue;
                    s = a->u.reg.sym;
                    if (!(SYMX(s)->gflags & 2)) {
                        if (s->def || SbvTestBit(GoptLoopAltered, s->key))
                            continue;
                        if (s->kind == SK_TMP && !SbvTestBit(GoptLoopLandingPadAvailOut, s->key))
                            continue;
                    }
                }
                if (LoptIsRegionConstant(a->u.h.next) || TupQuerySideEffectHelper(t, 1))
                    continue;
                c = TupAlloc(TK_ICONST);
                c->u.h.opcode = OPICONST;
                c->u.h.type = t->u.h.type;
                c->u.icon.value = TupFixIval(-1, t->u.h.type);
                mul = TupMakeHshBinary(OPMUL, t->u.h.type, t->u.instr.src->u.h.next, c, TupInsertBefore, t);
                mul->u.ins.line = t->u.ins.line;
                add = TupMakeHshBinary(OPADD, t->u.h.type, mul->u.instr.dst, t->u.instr.src, TupInsertBefore, t);
                add->u.ins.line = t->u.ins.line;
                TupReplaceSrc(t, t->u.instr.src, add->u.instr.dst);
                TupRemoveSrc(t, t->u.instr.src->u.h.next);
            } else
                continue;
            t->u.h.opcode = OPASSIGN;
            HshEnterAssign(t, 1);
        }
    }
    loop->count = 0;
    loop->countCmp = 0;
    loop->subsume = 0;
    LoptFinalValueLoopControl = 0;
    LoptCounterType = 0x2004;
    // two empty buffers [OPBLOCK, OPBLOCK] for computed (calc) and scratch tuples (TupAlloc inlined)
    LoptCalcBufferHead = TupAlloc(TK_BLOCK);
    LoptCalcBufferHead->u.ins.line = 0;
    LoptCalcBufferHead->u.h.kind = TK_BLOCK;
    LoptCalcBufferHead->u.h.opcode = OPBLOCK;
    LoptCalcBufferTail = TupAlloc(TK_BLOCK);
    LoptCalcBufferTail->u.h.kind = TK_BLOCK;
    LoptCalcBufferTail->u.h.opcode = OPBLOCK;
    LoptCalcBufferTail->u.ins.line = 0;
    LoptCalcBufferTail->u.ins.prev = LoptCalcBufferHead;
    LoptCalcBufferHead->u.h.next = LoptCalcBufferTail;
    LoptScratchBufferHead = TupAlloc(TK_BLOCK);
    LoptScratchBufferHead->u.h.kind = TK_BLOCK;
    LoptScratchBufferHead->u.h.opcode = OPBLOCK;
    LoptScratchBufferHead->u.ins.line = 0;
    LoptScratchBufferTail = TupAlloc(TK_BLOCK);
    LoptScratchBufferTail->u.h.kind = TK_BLOCK;
    LoptScratchBufferTail->u.h.opcode = OPBLOCK;
    LoptScratchBufferTail->u.ins.prev = LoptScratchBufferHead;
    LoptScratchBufferTail->u.ins.line = 0;
    LoptScratchBufferHead->u.h.next = LoptScratchBufferTail;
}

// 0x10b3a670: per-loop teardown: undo the per-SYM marks, empty the sets, free the heap and the buffers
#include <intrin.h>
#pragma intrinsic(_BitScanForward)
// SbvNextEx(0, ...) and SymKeyToSym are inlined in the original; both live in other objects, so spell them here.
__forceinline static u32 LoptNextEx0(SBVITER* it)
{
    u32 lo = (u32)it->bits, hi = (u32)(it->bits >> 32);
    unsigned long i;
    int add;
    SBVNODE* n;
    u32 r;
    if ((lo | hi) == 0) {
        n = it->node;
        if (!n) return (u32)-1;
        n = n->next;
        it->node = n;
        if (!n) return (u32)-1;
        lo = (u32)n->bits;
        hi = (u32)(n->bits >> 32);
        it->bits = n->bits;
    }
    if (lo == 0) { add = 32; lo = hi; } else add = 0;
    if (!_BitScanForward(&i, lo)) return (u32)-1;
    r = it->node->base + (i + (u32)add);
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
void __fastcall LoptTerm(GLOOP* loop)
{
    SBVITER it;
    u32 k;

    HshRemoveInductionVariables();
    for (k = SbvNextEx(LoptRegionConstant, &it); k != (u32)-1; k = LoptNextEx0(&it))
        BESymTab->keyMap[k >> 5]->slot[k & 31].gflags &= 0xfff9;
    for (k = SbvNextEx(LoptInductionVariable, &it); k != (u32)-1; k = LoptNextEx0(&it)) {
        SYM* s = &BESymTab->keyMap[k >> 5]->slot[k & 31];
        SYMX(s)->uses = 0;
        SYMX(s)->defs = 0;
    }
    SbvFreeListInl(LoptInductionVariable);
    SbvFreeListInl(LoptInductionVariableWidenOk);
    SbvFreeListInl(LoptRegionConstant);
    SbvFreeListInl(LoptScalarReplacement);
    SbvFreeListInl(LoptAvail);
    SbvFreeListInl(LoptScratch);
    SbvFreeListInl(LoptNonInductionVariable);
    SbvFreeListInl(LoptCantCopyProp);
    SbvFreeListInl(LoptInitializedWithInductionVariable);
    SbvFreeListInl(LoptInitAssign);
    SbvFreeListInl(LoptEquivInductionVariables);
    SbvFreeListInl(LoptSymReferenced);
    SbvFreeListInl(LoptIrregularInductionVariableBases);
    LOPT_RESET_HEAP();
    GoptListNextAvail = (GOPTLIST*)-1;      // poisoned until the next LoptInit
    if (LoptLoopCountTemp) {
        TupFree(LoptLoopCountTemp);
        LoptLoopCountTemp = 0;
    }
    LoptCalcClear();
    TupFree(LoptCalcBufferHead);
    TupFree(LoptCalcBufferTail);
    LoptCalcBufferHead = 0;
    LoptCalcBufferTail = 0;
    LoptScratchClear();
    TupFree(LoptScratchBufferHead);
    TupFree(LoptScratchBufferTail);
    LoptScratchBufferHead = 0;
    LoptScratchBufferTail = 0;
    LoptInGlobLoopOpt = 0;
}

// 0x10b3ace0: per-function teardown: drop the artificial side-effect markers, free the sets
void __fastcall LoptTermFunc(FUNC* func)
{
    if (LoptRemoveArtificialSideEffects) {
        TUPLE* end = ((BLOCK*)func->fg->g.last)->end;
        TUPLE *t, *next;
        for (t = ((BLOCK*)func->fg->g.first)->first->u.h.next; t != end; t = next) {
            next = t->u.h.next;
            if (t->u.h.opcode == OPSIDEEFFECT && TUP_GMARK(t) == 0xf) {
                // TupRemove inlined by LTCG: unlink prev/next, then TupFree
                t->u.ins.prev->u.h.next = t->u.h.next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
            }
        }
    }
    // SbvFree is inlined in the original (SbvFreeList, then push the header on rgbvFreeList[kind])
    if (LoptInductionVariable) SbvFreeHInl(LoptInductionVariable);
    if (LoptInductionVariableWidenOk) SbvFreeHInl(LoptInductionVariableWidenOk);
    if (LoptRegionConstant) SbvFreeHInl(LoptRegionConstant);
    if (LoptScalarReplacement) SbvFreeHInl(LoptScalarReplacement);
    if (LoptAvail) SbvFreeHInl(LoptAvail);
    if (LoptScratch) SbvFreeHInl(LoptScratch);
    if (LoptNonInductionVariable) SbvFreeHInl(LoptNonInductionVariable);
    if (LoptCantCopyProp) SbvFreeHInl(LoptCantCopyProp);
    if (LoptInitializedWithInductionVariable) SbvFreeHInl(LoptInitializedWithInductionVariable);
    if (LoptInitAssign) SbvFreeHInl(LoptInitAssign);
    if (LoptEquivInductionVariables) SbvFreeHInl(LoptEquivInductionVariables);
    if (LoptSymReferenced) SbvFreeHInl(LoptSymReferenced);
    if (LoptIrregularInductionVariableBases) SbvFreeHInl(LoptIrregularInductionVariableBases);
    LoptInductionVariable = 0;
    LoptInductionVariableWidenOk = 0;
    LoptRegionConstant = 0;
    LoptScalarReplacement = 0;
    LoptAvail = 0;
    LoptScratch = 0;
    LoptNonInductionVariable = 0;
    LoptCantCopyProp = 0;
    LoptInitializedWithInductionVariable = 0;
    LoptInitAssign = 0;
    LoptEquivInductionVariables = 0;
    LoptSymReferenced = 0;
    LoptIrregularInductionVariableBases = 0;
}

// 0x10b3af50: is the leaf a register/symbol that is a known induction variable?
u8 __fastcall LoptIsInductionVariable(TUPLE* t)
{
    if ((1 << t->u.h.kind) & TK_SYMREF_MASK) {
        if (SbvTestBit(LoptInductionVariable, t->u.reg.sym->key))
            return 1;
    }
    return 0;
}

// 0x10b3af80: the saved subsume info (copied assignment) whose destination is leaf t, or 0
TUPLE* __fastcall LoptGetSubsumeInfo(TUPLE* t, GLOOP* loop)
{
    GOPTLIST* n;
    TUPLE* a;
    for (n = loop->subsume; n; n = n->next) {
        a = (TUPLE*)n->data;
        if (TupCmpLeafs(t, a->u.instr.src) == 0)
            break;
    }
    if (!n)
        return 0;
    return a;
}

// 0x10b3afc0: is the variable (or any member of its class that overlaps it) live out of the loop?
u8 __fastcall LoptIsLoopLiveOut(TUPLE* t)
{
    u8 r = 0;
    if ((1 << t->u.h.kind) & TK_SYMREF_MASK) {
        SYM* s = t->u.reg.sym;
        SYM* m;
        for (m = s->base; m; m = m->equivNext) {
            if ((s == m || SYM_OVERLAP(s, m)) && SbvTestBitInl(GoptLoopLiveOut, m->key)) {
                r = 1;
                break;
            }
        }
    }
    return r;
}

// 0x10b3b050: is the variable live into the loop?
__declspec(noinline) u8 __fastcall LoptIsLoopLiveIn(TUPLE* t)
{
    if ((1 << t->u.h.kind) & TK_SYMREF_MASK)
        return SbvTestBit(GoptLoopLiveIn, t->u.reg.sym->key);
    return 0;
}

// 0x10b3b080: is the leaf constant over the loop (a constant, an address, a region-constant symbol, a
// single-def or unaltered symbol, a temp available out of the landing pad)?
u8 __fastcall LoptIsRegionConstant(TUPLE* t)
{
    u32 bit = 1 << t->u.h.kind;
    if (bit & (LOPT_CONST_KINDS | LOPT_ADDR_KINDS))
        return 1;
    if (t->u.h.kind == TK_SYM) {
        SYM* s = t->u.reg.sym;
        if (SYMX(s)->gflags & 2)
            return 1;
        if (!s->def && !SbvTestBit(GoptLoopAltered, s->key)) {
            if (s->kind != SK_TMP || SbvTestBit(GoptLoopLandingPadAvailOut, s->key))
                return 1;
        }
    }
    return 0;
}

// 0x10b3b0e0: would using this region constant need a register (i.e. it is not an immediate or a global's
// address, nor a region-constant symbol kept in memory)?
u8 __fastcall LoptRegionConstRequiresReg(TUPLE* t)
{
    if (t->u.h.kind == TK_ICONST)
        return 0;
    if (t->u.h.kind == TK_DATAADDR) {
        u8 sk = t->u.sym.u.sym->kind;
        if (sk == SK_GLOBAL)
            return 0;
        if (sk == SK_GLOBAL8)
            return 0;
    }
    if (t->u.h.kind == TK_SYM && (SYMX(t->u.reg.sym)->gflags & t->u.h.kind) && !(SYMX(t->u.reg.sym)->gflags & 4))
        return 0;
    return 1;
}

// 0x10b3b120: is the variable ever widened by a conversion inside the loop (a use in an OPCONVERT to a larger type)?
u8 __fastcall LoptIsLengthened(TUPLE* t)
{
    GOPTLIST* n;
    for (n = SYMX(t->u.reg.sym)->uses; n; n = n->next) {
        TUPLE* u = (TUPLE*)n->data;
        if (u->u.h.opcode == OPCONVERT
            && TY_SIZE(u->u.instr.dst->u.h.type) > TY_SIZE(u->u.instr.src->u.h.type))
            return 1;
    }
    return 0;
}

// 0x10b3b170: collect the variables that cannot be induction variables: anything reachable through memory
// references or symbol sets, defs with side effects, defs in nested loops, block moves, ?: operands, and
// variables whose class members overlap at different offsets
void __fastcall LoptFindNonInductionVariables(GLOOP* loop)
{
    BLOCK* blk;
    TUPLE *t, *o;
    SBVITER it;
    u32 k;

    for (blk = loop->head; blk != (BLOCK*)loop->tail->n.next; blk = (BLOCK*)blk->n.next) {
        u8 nested = (GLOOP*)blk->loop != loop;
        for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
            SYM* syms[3];
            SYM** ps;
            SYM* s;
            if (!(t->u.h.iflags & 1) || TUP_GMARK(t) == 0x12)
                continue;
            for (o = t->u.instr.src; o; o = o->u.h.next) {
                if (o->u.h.kind == TK_INDIR)
                    LOPT_MARK_PAS(o->u.mem.pas, LoptNonInductionVariable);
                else if (o->u.h.kind == TK_SYMSET)
                    LOPT_MARK_PAS(o->u.set.value, LoptNonInductionVariable);
                else if (((1 << o->u.h.kind) & TK_SYMREF_MASK) && o->u.reg.sym->base->ssr) {
                    k = o->u.reg.sym->key;
                    SbvSetBitGInl(k, LoptSymReferenced);
                    if (TupQuerySideEffectHelper(o, 1))
                        SbvSetBitGInl(k, LoptNonInductionVariable);
                }
            }
            for (o = t->u.instr.dst; o; o = o->u.h.next) {
                if (!((1 << o->u.h.kind) & TK_SYMREF_MASK)) {
                    if (o->u.h.kind == TK_INDIR)
                        LOPT_MARK_PAS(o->u.mem.pas, LoptNonInductionVariable);
                    else if (o->u.h.kind == TK_SYMSET)
                        LOPT_MARK_PAS(o->u.set.value, LoptNonInductionVariable);
                } else if (!o->u.reg.sym->def) {
                    k = o->u.reg.sym->key;
                    if (TupQuerySideEffectHelper(o, 0) || (o->u.h.kind == TK_SYM && (o->u.reg.sym->fl6 & 1)))
                        SbvSetBitInl(k, LoptNonInductionVariable);
                    if (nested)             // defined in a nested loop
                        SbvSetBitInl(k, LoptNonInductionVariable);
                }
            }
            // block moves and opcode 0x29d: the memory symbols they touch (and overlapping members)
            ps = syms;
            if (t->u.h.opcode == OPASSIGN && (TY_CLASS(t->u.h.type) == TYC_BLOCK || TY_CLASS(t->u.h.type) == TYC_BLOCK7)) {
                if (t->u.instr.src->u.h.kind == TK_SYM)
                    *ps++ = t->u.instr.src->u.reg.sym;
                if (t->u.instr.dst->u.h.kind == TK_SYM)
                    *ps++ = t->u.instr.dst->u.reg.sym;
            } else if (t->u.h.opcode == 0x29d && t->u.instr.src->u.h.kind == TK_SYM)
                *ps++ = t->u.instr.src->u.reg.sym;
            *ps = 0;
            for (ps = syms; (s = *ps) != 0; ps++) {
                SYM* m;
                for (m = s->base; m; m = m->equivNext) {
                    if (m == s || SYM_OVERLAP(m, s)) {
                        SbvSetBitInl(m->key, LoptNonInductionVariable);
                        SbvSetBitInl(m->key, LoptCantCopyProp);
                    }
                }
            }
            if (t->u.h.kind == TK_QUESTION) {       // the two value operands of a ?:
                o = t->u.instr.src->u.h.next;
                if (o->u.h.kind == TK_SYM)
                    SbvSetBitInl(o->u.reg.sym->key, LoptNonInductionVariable);
                o = o->u.h.next;
                if (o->u.h.kind == TK_SYM)
                    SbvSetBitInl(o->u.reg.sym->key, LoptNonInductionVariable);
            }
        }
    }
    // referenced user variables whose class has 8-byte members, or members at other offsets that overlap
    for (k = SbvNextEx(LoptSymReferenced, &it); k != (u32)-1; k = LoptNextEx0(&it)) {
        SYM* s = &BESymTab->keyMap[k >> 5]->slot[k & 31];
        SYM* base = s->base;
        SYM* m = base;
        int wide = base->ty == 0x1008 || base->ty == 0x2008;
        do {
            if (wide) {
                SbvSetBitInl(k, LoptNonInductionVariable);
                SbvSetBitInl(m->key, LoptNonInductionVariable);
            } else if ((s == m || SYM_OVERLAP(s, m)) && s->offset != m->offset) {
                SbvSetBitInl(k, LoptNonInductionVariable);
                SbvSetBitInl(k, LoptCantCopyProp);
                if (TyAttrTab[TyGetIndex(m->ty)][0]) {
                    SYM* n;
                    SbvSetBitInl(m->key, LoptNonInductionVariable);
                    SbvSetBitInl(m->key, LoptCantCopyProp);
                    for (n = base; n; n = n->equivNext) {
                        if (m == n || SYM_OVERLAP(m, n)) {
                            if (TyAttrTab[TyGetIndex(n->ty)][0]) {
                                SbvSetBitInl(n->key, LoptNonInductionVariable);
                                SbvSetBitInl(n->key, LoptCantCopyProp);
                            }
                        }
                    }
                }
            }
            m = m->equivNext;
        } while (m);
    }
}

// 0x10b3bc90: drop the assignment's destination (and its whole class) from the IV set, unless it was an IV
// before this round (LoptScratch); returns 1 when dropped
NOINL int __fastcall LoptClearInductionVariable(TUPLE* t)
{
    SYM* s = t->u.instr.dst->u.reg.sym;
    SYM* m;
    if (SbvTestBit(LoptScratch, s->key))    // an IV of the previous round stays
        return 0;
    for (m = s->base; m; m = m->equivNext)
        SbvClrBitInl(LoptInductionVariable, m->key);   // inlined in the original
    return 1;
}

// 0x10b3bd20: find the basic induction variables: integer/pointer variables of this loop assigned only as
// `v = iv`, `v = iv +- rc` or `v = rc + iv`; iterate to a fixed point, then canonicalize the references
__forceinline static u8 LFI_IsRegionConstantInl(TUPLE* t)
{
    u32 bit = 1 << t->u.h.kind;
    if (bit & (LOPT_CONST_KINDS | LOPT_ADDR_KINDS))
        return 1;
    if (t->u.h.kind == TK_SYM) {
        SYM* s = t->u.reg.sym;
        if (SYMX(s)->gflags & 2)
            return 1;
        if (!s->def && !SbvTestBit(GoptLoopAltered, s->key)) {
            if (s->kind != SK_TMP || SbvTestBit(GoptLoopLandingPadAvailOut, s->key))
                return 1;
        }
    }
    return 0;
}
int __fastcall LoptFindInductionVariables(GLOOP* loop)
{
    BLOCK* blk;
    TUPLE* t;
    int changed;

    SbvCopy(LoptInductionVariable, LoptScratch);    // keep last round's set
    for (blk = loop->head; blk != (BLOCK*)loop->tail->n.next; blk = (BLOCK*)blk->n.next) {
        if ((GLOOP*)blk->loop != loop)
            continue;
        for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
            TUPLE* d;
            if (t->u.h.opcode == OPASSIGN) {
                if (TUP_GMARK(t) == 1 || TUP_GMARK(t) == 0xe)
                    continue;
            } else if (t->u.h.opcode <= 0x2a4 || t->u.h.opcode > OPSUB)
                continue;
            if (TUP_GMARK(t) == 0x12)
                continue;
            if (!((1 << TY_CLASS(t->u.h.type)) & 0x1e))     // int, uint, ptr, uptr
                continue;
            if (GCAddIsInteriorPointer(t))
                continue;
            d = t->u.instr.dst;
            if (d->u.h.kind == TK_SYM && !(d->u.leaf.lflags2 & 0x80) && !(SYMX(d->u.reg.sym)->gflags & 2))
                SbvSetBit(d->u.reg.sym->key, LoptInductionVariable);
        }
    }
    SbvMinus(LoptInductionVariable, LoptNonInductionVariable);
    for (;;) {
        do {
            changed = 0;
            for (blk = loop->head; blk != (BLOCK*)loop->tail->n.next; blk = (BLOCK*)blk->n.next) {
                for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
                    TUPLE* d = t->u.instr.dst;
                    if (t->u.h.opcode == OPASSIGN) {
                        TUPLE* a;
                        if (!((1 << d->u.h.kind) & TK_SYMREF_MASK)
                            || !SbvTestBitCInl(LoptInductionVariable, d->u.reg.sym->key))
                            continue;
                        a = t->u.instr.src;     // iv = a: a must be an IV too
                        if (((1 << a->u.h.kind) & TK_SYMREF_MASK)
                            && SbvTestBitCInl(LoptInductionVariable, a->u.reg.sym->key))
                            continue;
                    } else if (t->u.h.opcode - OPADD < 2) {
                        TUPLE *a, *b;
                        u8 aIV, aRC, bIV, bRC;
                        if (!((1 << d->u.h.kind) & TK_SYMREF_MASK)
                            || !SbvTestBitCInl(LoptInductionVariable, d->u.reg.sym->key))
                            continue;
                        a = t->u.instr.src;
                        b = a->u.h.next;
                        aIV = ((1 << a->u.h.kind) & TK_SYMREF_MASK) && SbvTestBitCInl(LoptInductionVariable, a->u.reg.sym->key);
                        aRC = LFI_IsRegionConstantInl(a);  // inlined in the original
                        bIV = ((1 << b->u.h.kind) & TK_SYMREF_MASK) && SbvTestBitCInl(LoptInductionVariable, b->u.reg.sym->key);
                        bRC = LFI_IsRegionConstantInl(b);
                        // exactly one IV and one region constant; for a subtract the IV must come first
                        if ((aIV || aRC) && (bIV || bRC) && !(aRC && bRC) && !(aIV && bIV)
                            && (t->u.h.opcode != OPSUB || aIV))
                            continue;
                    } else {
                        // any other def of a multi-def variable kills it
                        if ((t->u.h.iflags & 1) && d && d->u.h.kind == TK_SYM && !d->u.reg.sym->def
                            && SbvTestAndClrBit(d->u.reg.sym->key, LoptInductionVariable))
                            changed = 1;
                        continue;
                    }
                    changed |= (u8)LoptClearInductionVariable(t);
                }
            }
        } while (changed);
        if (!LoptCheckEquivClassVars(loop))
            break;
    }
    return LoptCanonInductionVariables(loop);
}

// 0x10b3c210: at most one member of an equivalence class may stay an induction variable; drop the others
// (keeping the one with more uses). Returns nonzero when something was dropped.
int __fastcall LoptCheckEquivClassVars(GLOOP* loop)
{
    SBVITER it;
    u32 k;
    int changed = 0;

    LoptMustBeInductionVariable = (u32)-1;
    k = SbvNextEx(LoptInductionVariable, &it);
    for (;;) {
        if (k == (u32)-1)
            break;
        {
            SYM* s = &BESymTab->keyMap[k >> 5]->slot[k & 31];
            BLOCK* blk;
            for (blk = loop->head; blk != (BLOCK*)loop->tail->n.next; blk = (BLOCK*)blk->n.next) {
                TUPLE *t, *o;
                for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
                    if (!(t->u.h.iflags & 1))
                        continue;
                    for (o = t->u.instr.src; o; o = o->u.h.next)
                        if (changed || LoptCheckEquivClassVarsHelper(o, s, k))
                            changed = 1;
                    for (o = t->u.instr.dst; o; o = o->u.h.next)
                        if (changed || LoptCheckEquivClassVarsHelper(o, s, k))
                            changed = 1;
                }
            }
        }
        // inlined SbvNextEx continuation (the original inlines every walk but the first)
        {
            unsigned lo, add;
            unsigned long bit;
            if (it.bits == 0) {
                if (!it.node || !(it.node = it.node->next))
                    break;
                it.bits = it.node->bits;
            }
            lo = (unsigned)it.bits;
            add = 0;
            if (lo == 0) {
                add = 32;
                lo = (unsigned)(it.bits >> 32);
            }
            if (!_BitScanForward(&bit, lo))
                break;
            k = it.node->base + bit + add;
            it.bits &= BIT_clear_masks[k & 63];
        }
    }
    return changed;
}

// 0x10b3c390: operand o is another member of s's class at the same offset: keep one IV of the two
int __fastcall LoptCheckEquivClassVarsHelper(TUPLE* o, SYM* s, u32 key)
{
    int r = 0;
    SYM* os;
    if (o->u.h.kind == TK_SYM && (os = o->u.reg.sym) != 0 && s->base == os->base && s != os
        && s->offset == os->offset) {
        u32 must = LoptMustBeInductionVariable;
        SYM* other;
        GOPTLIST* n;
        int nUses, nOther;
        if (must == (u32)-1 || must == key) {
            LoptMustBeInductionVariable = key;
            return r;
        }
        r = 1;
        other = SymKeyToSym(must);
        nUses = 0;
        for (n = SYMX(s)->uses; n; n = n->next)
            nUses++;
        nOther = 0;
        for (n = SYMX(other)->uses; n; n = n->next)
            nOther++;
        if (nUses > nOther) {
            SbvClrBit(LoptInductionVariable, must);
            LoptMustBeInductionVariable = key;
        } else
            SbvClrBit(LoptInductionVariable, key);
    }
    return r;
}

// 0x10b3c440: if operand o refers to part of an induction variable (a member of its class that contains it),
// rewrite it to use the IV itself (converted to o's type through a hashed OPCONVERT before instr)
u8 __fastcall LoptCanonInductionVariableRef(TUPLE* o, TUPLE* instr)
{
    SYM* s = o->u.reg.sym;
    SYM* m;
    for (m = s->base; m; m = m->equivNext) {
        if (m->offset <= s->offset && s->size + s->offset <= m->size + m->offset
            && SbvTestBit(LoptInductionVariable, m->key) && s != m) {
            TUPLE* c = TupCopy(o);
            TY mty = m->ty;
            TupChangeLeafType(c, mty);
            if (s->size != m->size) {
                TY ty;
                TUPLE *r, *cv;
                HSH* h;
                unsigned key;
                SYM* var;
                if (TY_CLASS(mty) == TYC_BLOCK || TY_CLASS(mty) == TYC_BLOCK7) {
                    TY nty = (TY)(m->size | 0x2000);
                    c->u.reg.sym = SymMakeEquiv(c->u.reg.sym, nty, m->size, 0);
                    TupChangeLeafType(c, nty);
                }
                ty = o->u.h.type;
                HshMakeSrcList(2, c, 0);
                key = HshGetKey(OPCONVERT, ty);
                h = HshFindEntry(key, OPCONVERT, ty);
                if (!h)
                    h = HshInsertEntry(key, OPCONVERT, ty);
                var = h->var;
                r = TupAlloc(TK_SYM);
                r->u.h.opcode = OPLOCAL;
                r->u.h.type = ty;
                r->u.reg.sym = var;
                HshUpdateKillLists(var);
                cv = TupMakeUnary(OPCONVERT, ty, r, c, TupInsertBefore, instr);
                o->u.reg.sym = cv->u.instr.dst->u.reg.sym;
                cv->u.ins.line = instr->u.ins.line;
            }
            return 1;
        }
    }
    return 0;
}

// 0x10b3c590: canonicalize every symbol operand in the loop body against the IVs; rehash changed instructions
u8 __fastcall LoptCanonInductionVariables(GLOOP* loop)
{
    BLOCK* blk;
    TUPLE *t, *o;
    u8 any = 0;

    for (blk = loop->head; blk != (BLOCK*)loop->tail->n.next; blk = (BLOCK*)blk->n.next) {
        for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
            u8 changed;
            if (!(t->u.h.iflags & 1))
                continue;
            o = t->u.instr.src;
            changed = 0;
            if (!o)
                continue;
            do {
                if (o->u.h.kind == TK_SYM && o->u.reg.sym)
                    changed |= LoptCanonInductionVariableRef(o, t);
                o = o->u.h.next;
            } while (o);
            if (changed) {
                GoptRehashLexicalHelper(t, 0, 0, 0, 0);
                any = 1;
            }
        }
    }
    return any;
}

// 0x10b3c630: first TK_SYMSET leaf in an operand list
TUPLE* __fastcall LoptFindSymSet(TUPLE* t)
{
    while (t && t->u.h.kind != TK_SYMSET)
        t = t->u.h.next;
    return t;
}

// 0x10b3c650: the first source of the single definition of instr's n-th source operand (n = 1..5)
TUPLE* __fastcall LoptGetArg(int n, TUPLE* instr)
{
    switch (n) {
    case 1: return instr->u.instr.src->u.reg.sym->def->u.instr.src;
    case 2: return instr->u.instr.src->u.h.next->u.reg.sym->def->u.instr.src;
    case 3: return instr->u.instr.src->u.h.next->u.h.next->u.reg.sym->def->u.instr.src;
    case 4: return instr->u.instr.src->u.h.next->u.h.next->u.h.next->u.reg.sym->def->u.instr.src;
    case 5: return instr->u.instr.src->u.h.next->u.h.next->u.h.next->u.h.next->u.reg.sym->def->u.instr.src;
    default: __assume(0);
    }
}

// 0x10b3c6d0: for a variable with a single def `v = t` right after `t = v +- x`, return that add/sub
TUPLE* __fastcall LoptFindIncrementAddSub(SYM* v)
{
    GOPTLIST* defs = SYMX(v)->defs;
    TUPLE *a, *e;
    if (defs->next == 0) {
        a = (TUPLE*)defs->data;
        if (a->u.h.opcode == OPASSIGN) {
            e = a->u.ins.prev;
            if ((e->u.h.opcode == OPADD || e->u.h.opcode == OPSUB)
                && TupCmpLeafs(e->u.instr.dst, a->u.instr.src) == 0
                && TupCmpLeafs(a->u.instr.dst, e->u.instr.src) == 0)
                return e;
        }
    }
    return 0;
}

/* ======== LoptFindCandidates .. LoptConsistentTypes ======== */
/* ---- P2 local helpers (merge into globlopt.c's prologue or the decls header) ---- */
#ifndef IS_SYMREF
#define IS_SYMREF(t)  ((1 << (t)->u.h.kind) & TK_SYMREF_MASK)   // TK_REG or TK_SYM: +0x18 is a SYM*
#endif
#define IS_MEMREF(t)  ((1 << (t)->u.h.kind) & TK_MEMREF_MASK)   // TK_EA or TK_INDIR
#define IS_INTLIKE(ty) ((1 << TY_CLASS(ty)) & 0x1e)              // int, uint, ptr, uptr
#define IS_SIGNED(ty) (((ty) & 0xf000) == 0x1000)
#define LEAF_SYM(t)   ((t)->u.reg.sym)
#define TUP_LINE(t)   ((t)->u.ins.line)
/* "constant-like" step: an integer constant, the address of a global, or a read-only (region-constant, not
 * re-evaluated) symbol. SYMX gflags bit1 = region constant, bit2 = region constant that needs a register. */
#define IS_CONSTLIKE(t) ((t)->u.h.kind == TK_ICONST                                                          \
    || ((t)->u.h.kind == TK_DATAADDR && (LEAF_SYM(t)->kind == SK_GLOBAL || LEAF_SYM(t)->kind == SK_GLOBAL8))  \
    || ((t)->u.h.kind == TK_SYM && (SYMX(LEAF_SYM(t))->gflags & 2) && !(SYMX(LEAF_SYM(t))->gflags & 4)))
/* the internal-assert of globlopt.c: count an error and stop (the original passes __FILEW__ and the line) */
#define LOPT_FATAL(line) (Nerrors++, fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\globlopt.c", line))

// 0x10b3c730: collect the loop's tuples of one kind on LoptCandidateList (mode 1 strength reduction,
// 2 exit compares for test replacement, 3 stores/intrinsics through an IV address, 4 pad inits of IVs,
// 5 subsumable pad assignments, 6 pad assignments of dead derived IVs); returns the list
GOPTLIST* __fastcall LoptFindCandidates(GLOOP* loop, int mode)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* s;
    SYM* sym;
    GOPTLIST* n;
    SBVITER it;
    unsigned key;

    if (!LoptInductionVariable->head)
        return 0;
    switch (mode) {
    case 1:
        // clear the "IV increment" marks, then mark `x = y +- z; y = x` pairs of each IV's defs again
        for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
                if (TUP_GMARK(t) == 4)
                    TUP_GMARK(t) = 0;
        for (key = SbvNextEx(LoptInductionVariable, &it); key != (unsigned)-1; key = LoptNextEx0(&it)) {
            sym = &BESymTab->keyMap[key >> 5]->slot[key & 31];
            for (n = SYMX(sym)->defs; n; n = n->next) {
                TUPLE* d = (TUPLE*)n->data;
                TUPLE* p;
                if (d->u.h.opcode != OPASSIGN)
                    continue;
                p = d->u.ins.prev;
                if ((p->u.h.opcode == OPADD || p->u.h.opcode == OPSUB)
                    && !TupCmpLeafs(d->u.instr.src, p->u.instr.dst) && !TupCmpLeafs(d->u.instr.dst, p->u.instr.src)) {
                    TUP_GMARK(d) = 4;
                    TUP_GMARK(p) = 4;
                }
            }
        }
        for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
                if ((TUP_GMARK(t) && TUP_GMARK(t) <= 2) || TUP_GMARK(t) == 0x12)
                    continue;
                if ((t->u.h.iflags & 0x40) || !IS_INTLIKE(t->u.h.type))
                    continue;
                switch (t->u.h.opcode) {
                case OPCONVERT:
                    // widening an IV: only to 4 bytes, from a full-size use, and when widening is known safe
                    if (TY_SIZE(t->u.h.type) != 4)
                        break;
                    s = t->u.instr.src;
                    if (!IS_SYMREF(s) || !SbvTestBit(LoptInductionVariable, LEAF_SYM(s)->key))
                        break;
                    if ((int)TY_SIZE(s->u.h.type) < LEAF_SYM(s)->size)
                        break;
                    if (!SbvTestBit(LoptInductionVariableWidenOk, LEAF_SYM(s)->key))
                        break;
                    goto add;
                case OPSUB:
                    // an unsigned "iv - c" that was lengthened: only when the IV starts at or above c
                    if ((t->u.h.type & 0xf000) == 0x2000 && LoptIsLengthened(t->u.instr.dst)) {
                        TUPLE* init = LoptGetInitValue(t->u.instr.src, loop);
                        if (init->u.h.kind != TK_ICONST || t->u.instr.src->u.h.next->u.h.kind != TK_ICONST
                            || init->u.icon.value < t->u.instr.src->u.h.next->u.icon.value) {
                            TupFree(init);
                            break;
                        }
                        TupFree(init);
                    }
                    /* fall through */
                case OPADD:
                    s = t->u.instr.src;
                    if (!(IS_SYMREF(s) && SbvTestBit(LoptInductionVariable, LEAF_SYM(s)->key)
                          && LoptIsRegionConstant(s->u.h.next))) {
                        TUPLE* s1;
                        if (t->u.h.opcode != OPADD || !LoptIsRegionConstant(s))
                            break;
                        s1 = s->u.h.next;
                        if (!IS_SYMREF(s1) || !SbvTestBit(LoptInductionVariable, LEAF_SYM(s1)->key))
                            break;
                        // commute so the IV is the first source
                        t->u.instr.src = s1;
                        s->u.h.next = s1->u.h.next;
                        s1->u.h.next = s;
                    }
                    if (GCAddIsInteriorPointer(t) || TUP_GMARK(t) == 4)
                        break;
                    s = t->u.instr.src;
                    for (n = SYMX(LEAF_SYM(s))->defs; n; n = n->next)
                        if (TUP_GMARK((TUPLE*)n->data) != 4)
                            goto next;
                    if (!LoptIsLoopLiveIn(s))
                        break;
                    if (!TyCompatible(LEAF_SYM(s)->ty, s->u.h.type))
                        break;
                    goto add;
                case OPMUL:
                    s = t->u.instr.src;
                    if (IS_SYMREF(s) && SbvTestBit(LoptInductionVariable, LEAF_SYM(s)->key)
                        && LoptIsRegionConstant(s->u.h.next)) {
                        if (LoptSymIsBadSRCandidateMul(LEAF_SYM(s)))
                            break;
                        s = t->u.instr.src;
                        if (LoptSrcIsBadSRCandidateMul(s) || SbvTestBit(GoptLoopHoisted, LEAF_SYM(s)->key)
                            || SbvTestBit(GoptLoopHoisted, LEAF_SYM(t->u.instr.dst)->key))
                            break;
                        goto add;
                    }
                    if (LoptIsRegionConstant(s)) {
                        TUPLE* s1 = s->u.h.next;
                        if (!IS_SYMREF(s1) || !SbvTestBit(LoptInductionVariable, LEAF_SYM(s1)->key)
                            || LoptSymIsBadSRCandidateMul(LEAF_SYM(s1)))
                            break;
                        s = t->u.instr.src;
                        s1 = s->u.h.next;
                        if (LoptSrcIsBadSRCandidateMul(s1))
                            break;
                        if (SbvTestBit(GoptLoopHoisted, LEAF_SYM(s1)->key)
                            || SbvTestBit(GoptLoopHoisted, LEAF_SYM(t->u.instr.dst)->key))
                            break;
                        t->u.instr.src = s1;
                        s->u.h.next = s1->u.h.next;
                        s1->u.h.next = s;
                        goto add;
                    }
                    break;
                }
                continue;
            add:
                LoptAddCandidate(t);
                t->u.h.iflags |= 0x40;
            next:;
            }
        }
        return LoptCandidateList;

    case 2:
        // compares of an IV against a region constant in a block that exits the loop
        for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
                GREDGE* e;
                if (t->u.h.opcode != OPCMP || !IS_INTLIKE(t->u.h.type))
                    continue;
                s = t->u.instr.src;
                if (!(IS_SYMREF(s) && SbvTestBit(LoptInductionVariable, LEAF_SYM(s)->key)
                      && LoptIsRegionConstant(s->u.h.next))) {
                    if (!LoptIsRegionConstant(s))
                        continue;
                    s = s->u.h.next;
                    if (!IS_SYMREF(s) || !SbvTestBit(LoptInductionVariable, LEAF_SYM(s)->key))
                        continue;
                }
                for (e = b->n.succs; e; e = e->next_succ)
                    if (((BLOCK*)e->dst)->loop != (LOOP*)loop) {
                        GOPT_LIST_PUSH(LoptCandidateList, t);
                        break;
                    }
            }
        }
        return LoptCandidateList;

    case 3:
        // stores (and block moves/sets) through an IV-based address
        for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
                if (t->u.h.opcode == OPASSIGN) {
                    TUPLE* d = t->u.instr.dst;
                    TUPLE* p;
                    if (d->u.h.kind != TK_INDIR || !IS_SYMREF(d->u.mem.base)
                        || !SbvTestBit(LoptInductionVariable, LEAF_SYM(d->u.mem.base)->key)
                        || TupQuerySideEffectHelper(t, 1))
                        continue;
                    s = t->u.instr.src;
                    if (LoptIsRegionConstant(s))
                        goto add3;
                    p = t->u.ins.prev;
                    if (p->u.h.opcode == OPLOAD && p->u.instr.src->u.h.kind == TK_INDIR
                        && !TupCmpLeafs(p->u.instr.dst, s) && LoptIsInductionVariable(p->u.instr.src->u.mem.base)
                        && !TupQuerySideEffectHelper(p, 1)) {
                        if (ItfPartialInterf(t->u.instr.dst, p->u.instr.src))
                            continue;
                        goto add3;
                    }
                    if (TY_CLASS(t->u.h.type) != TYC_BLOCK && TY_CLASS(t->u.h.type) != TYC_BLOCK7)
                        continue;
                    s = t->u.instr.src;
                    if (s->u.h.kind != TK_INDIR || !LoptIsInductionVariable(s->u.mem.base)
                        || TupQuerySideEffectHelper(s, 1))
                        continue;
                    if (ItfPartialInterf(t->u.instr.dst, t->u.instr.src))
                        continue;
                    goto add3;
                }
                if (t->u.h.kind != TK_INTRINSIC)
                    continue;
                if (t->u.intrin.intrin == 0xad) {
                    // memset-like: IV destination, region-constant value and length
                    s = LoptGetArg(1, t);
                    if (!IS_SYMREF(s) || !SbvTestBit(LoptInductionVariable, LEAF_SYM(s)->key)
                        || !LoptIsRegionConstant(LoptGetArg(2, t)) || !LoptIsRegionConstant(LoptGetArg(3, t)))
                        continue;
                    goto add3;
                }
                if (t->u.intrin.intrin == 0xac) {
                    // memcpy-like: IV destination and source, region-constant length
                    if (!LoptIsInductionVariable(LoptGetArg(1, t)) || !LoptIsInductionVariable(LoptGetArg(2, t))
                        || !LoptIsRegionConstant(LoptGetArg(3, t)))
                        continue;
                    if (ItfPartialInterf(LoptFindSymSet(t->u.instr.src), LoptFindSymSet(t->u.instr.dst)))
                        continue;
                    goto add3;
                }
                continue;
            add3:
                LoptAddCandidate(t);
            }
        }
        return LoptCandidateList;

    case 4: {
        // re-materialise in the pad the available hashed values that IVs feed, then take the pad's IV inits
        BLOCK* pad = loop->pad;
        TUPLE* first = pad->first->u.h.next;
        for (key = SbvNextEx(LoptInductionVariable, &it); key != (unsigned)-1; key = LoptNextEx0(&it)) {
            sym = &BESymTab->keyMap[key >> 5]->slot[key & 31];
            if (!SbvTestBit(*(SBV**)((u8*)pad + 0x2c), key))
                continue;
            for (n = *(GOPTLIST**)((u8*)sym + 0x40); n; n = n->next) {
                SYM* hv = (SYM*)n->data;
                HSH* h = hv->hsh;
                TUPLE* s1;
                if (!SbvTestBit(BLK_AVAILOUT(pad), hv->key))
                    continue;
                s1 = h->srcs->u.h.next;
                if (IS_SYMREF(s1) && LEAF_SYM(s1)->def)
                    continue;
                TUP_GMARK(TupMakeUnary(OPASSIGN, h->ty, h->srcs, h->srcs->u.h.next, TupInsertBefore, first)) = 9;
                break;
            }
        }
        for (key = SbvNextEx(LoptInductionVariable, &it); key != (unsigned)-1; key = LoptNextEx0(&it)) {
            sym = &BESymTab->keyMap[key >> 5]->slot[key & 31];
            for (n = SYMX(sym)->defs; n; n = n->next) {
                TUPLE* d = (TUPLE*)n->data;
                TUPLE* p;
                if (d->u.h.opcode != OPASSIGN)
                    continue;
                p = d->u.ins.prev;
                if ((p->u.h.opcode == OPADD || p->u.h.opcode == OPSUB)
                    && !TupCmpLeafs(d->u.instr.src, p->u.instr.dst) && !TupCmpLeafs(d->u.instr.dst, p->u.instr.src)) {
                    TUP_GMARK(d) = 4;
                    TUP_GMARK(p) = 4;
                }
            }
        }
        for (t = pad->first->u.h.next; t != pad->end; t = t->u.h.next) {
            TUPLE* d;
            if (t->u.h.opcode != OPASSIGN || TUP_GMARK(t) == 1)
                continue;
            if (Wvm_flag && t->u.instr.src->u.h.kind == TK_DATAADDR)
                return LoptCandidateList;
            d = t->u.instr.dst;
            if (!IS_SYMREF(d) || !SbvTestBit(LoptInductionVariable, LEAF_SYM(d)->key))
                continue;
            n = SYMX(LEAF_SYM(d))->defs;
            // the IV has a single def in the loop, and it is a marked increment
            if (n && !n->next && ((TUPLE*)n->data)->u.h.opcode == OPASSIGN && TUP_GMARK((TUPLE*)n->data) == 4)
                LoptAddCandidate(t);
        }
        return LoptCandidateList;
    }

    case 5: {
        // pad copies of an IV that can be subsumed; dropped again when something later reads the IV
        BLOCK* pad = loop->pad;
        for (t = pad->first->u.h.next; t != pad->end; t = t->u.h.next) {
            TUPLE* u;
            TUPLE* stop;
            if (t->u.h.opcode != OPASSIGN)
                continue;
            s = t->u.instr.src;
            if (!IS_SYMREF(s) || !SbvTestBit(LoptInductionVariable, LEAF_SYM(s)->key))
                continue;
            if (!LoptGetSubsumeInfo(t->u.instr.dst, loop))
                continue;
            sym = LEAF_SYM(s);
            n = SYMX(sym)->defs;
            if (!n || n->next || TUP_GMARK((TUPLE*)n->data) != 4 || !GoptInstrDominates(t, (TUPLE*)n->data))
                continue;
            LoptAddCandidate(t);
            stop = loop->countCmp->u.h.next;
            for (u = t->u.h.next; u != stop; u = u->u.h.next)
                if ((u->u.h.iflags & 1) && TupFindSrcSym(u, sym)) {
                    LoptGetCandidate();
                    break;
                }
        }
        return LoptCandidateList;
    }

    case 6: {
        // pad inits of derived IVs (iv + c, iv - c, iv * 2^k) that are dead after the loop
        BLOCK* pad = loop->pad;
        for (t = pad->first->u.h.next; t != pad->end; t = t->u.h.next) {
            TUPLE* d;
            HSH* h;
            TUPLE* c;
            if (t->u.h.opcode != OPASSIGN)
                continue;
            d = t->u.instr.dst;
            if (!IS_SYMREF(d))
                continue;
            sym = LEAF_SYM(d);
            if (!SbvTestBit(LoptInductionVariable, sym->key) || LoptIsLoopLiveOut(d))
                continue;
            if (!(SYMX(sym)->gflags & 1) || !SYMX(sym)->uses || !(h = sym->hsh))
                continue;
            c = h->srcs->u.h.next;
            switch (h->opcode) {
            case 0x2b2:     // IV add
                break;
            case 0x2b3:     // IV sub
                if (c->u.h.kind != TK_ICONST)
                    continue;
                break;
            case 0x2b4:     // IV mul by a positive power of two
                if (c->u.h.kind != TK_ICONST || c->u.icon.value <= 0 || (c->u.icon.value & (c->u.icon.value - 1)))
                    continue;
                break;
            default:
                continue;
            }
            LoptAddCandidate(t);
        }
        return LoptCandidateList;
    }
    default:
        __assume(0);
    }
}

// 0x10b3d480: push a tuple on the candidate list
void __fastcall LoptAddCandidate(TUPLE* t)
{
    GOPTLIST* old = LoptCandidateList;
    GOPTLIST* n;
    if (!GoptListNextAvail)
        GoptListAlloc();
    n = GoptListNextAvail;
    GoptListNextAvail = n->next;
    n->next = old;
    n->data = t;
    LoptCandidateList = n;
}

// 0x10b3d4c0: pop the candidate list (0 when empty)
TUPLE* __fastcall LoptGetCandidate(void)
{
    GOPTLIST* n = LoptCandidateList;
    GOPTLIST* next;
    TUPLE* t;
    if (!n) {
        LoptCandidateList = n;      // the original stores the empty head back
        return 0;
    }
    next = n->next;
    t = (TUPLE*)n->data;
    n->next = GoptListNextAvail;
    GoptListNextAvail = n;
    LoptCandidateList = next;
    return t;
}

// 0x10b3d4f0: push a tuple on the scratch list
NOINL void __fastcall LoptAddScratch(TUPLE* t)
{
    GOPTLIST* old = LoptScratchList;
    GOPTLIST* n;
    if (!GoptListNextAvail)
        GoptListAlloc();
    n = GoptListNextAvail;
    GoptListNextAvail = n->next;
    n->next = old;
    n->data = t;
    LoptScratchList = n;
}

// 0x10b3d530: queue an instruction for deletion once; 1 if it was not queued yet
u8 __fastcall LoptAddDeleteList(TUPLE* t)
{
    GOPTLIST* n;
    GOPTLIST* head = LoptDeleteList;
    GOPTLIST* n_;
    for (n = head; n; n = n->next)
        if (n->data == t)
            return 0;
    if (!GoptListNextAvail)
        GoptListAlloc();
    n_ = GoptListNextAvail;
    GoptListNextAvail = n_->next;
    n_->next = head;
    n_->data = t;
    LoptDeleteList = n_;
    return 1;
}

// 0x10b3d580: delete the queued instructions, dropping them from their IVs' use and def lists
void __fastcall LoptPurgeDeleteList(void)
{
    TUPLE* t;
    TUPLE* l;
    SYM* s;
    GOPTLIST* p;
    GOPTLIST* prev;
    GOPTLIST* head;
    for (;;) {
        GOPT_LIST_POP(LoptDeleteList, t, TUPLE*);
        if (!t)
            return;
        for (l = t->u.instr.src; l; l = l->u.h.next)
            if (IS_SYMREF(l) && SbvTestBitInl(LoptInductionVariable, LEAF_SYM(l)->key)) {
                // GoptRemoveUse inlined by LTCG
                s = LEAF_SYM(l);
                p = s->uses;
                head = p;
                prev = 0;
                while (p) {
                    if (p->data == t) {
                        if (!prev)
                            head = p->next;
                        else
                            prev->next = p->next;
                        break;
                    }
                    prev = p;
                    p = p->next;
                }
                s->uses = head;
            }
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            // a single-def temp defined here and copied by the next instruction is now defined there
            if (IS_SYMREF(l) && LEAF_SYM(l)->def && LEAF_SYM(l) == LEAF_SYM(t->u.h.next->u.instr.dst))
                LEAF_SYM(l)->def = t->u.h.next;
            if (IS_SYMREF(l) && SbvTestBitInl(LoptInductionVariable, LEAF_SYM(l)->key)) {
                // GoptRemoveDef inlined by LTCG
                s = LEAF_SYM(l);
                p = s->defs;
                head = p;
                prev = 0;
                while (p) {
                    if (p->data == t) {
                        if (!prev)
                            head = p->next;
                        else
                            prev->next = p->next;
                        break;
                    }
                    prev = p;
                    p = p->next;
                }
                s->defs = head;
            }
        }
        t->u.ins.prev->u.h.next = t->u.h.next;
        t->u.h.next->u.ins.prev = t->u.ins.prev;
        TupFree(t);
    }
}

// 0x10b3d730: hash `s1 op s2` into a hash var and classify it as a new IV or region constant; returns its leaf
TUPLE* __fastcall LoptMakeIVorRC(u16 ty, u32 op, TUPLE* s1, TUPLE* s2)
{
    SYM* sym;
    TUPLE* leaf;
    op = LoptTranslateOpcode(op);
    sym = HshEnter(op, ty, s1, s2);
    leaf = TupAlloc(TK_SYM);
    leaf->u.h.opcode = OPLOCAL;
    leaf->u.h.type = ty;
    LEAF_SYM(leaf) = sym;
    if (!(SYMX(sym)->gflags & 3)) {
        // new: queue it for initialisation in the landing pad
        if (LoptSymWorkListHead == (SYM*)-1)
            LoptSymWorkListHead = sym;
        else
            LoptSymWorkListTail->hshIndirNext = sym;
        LoptSymWorkListTail = sym;
        sym->hshIndirNext = (SYM*)-1;
        if (LoptIsRegionConstant(s1) && (!s2 || LoptIsRegionConstant(s2))) {
            unsigned reg;
            SYMX(sym)->gflags |= 2;
            reg = LoptRegionConstRequiresReg(s1) || (s2 && LoptRegionConstRequiresReg(s2));
            SYMX(sym)->gflags = SYMX(sym)->gflags & ~4 | (reg << 2);
            SbvSetBitGInl(sym->key, LoptRegionConstant);
        } else {
            SYMX(sym)->gflags |= 1;
            SbvSetBitGInl(sym->key, LoptInductionVariable);
            SbvSetBitGInl(sym->key, GoptLoopAltered);
            sym->fl7 |= 4;
        }
        if (IS_SYMREF(s1))
            HshAddToKillList(LEAF_SYM(s1), sym);
        if (s2 && IS_SYMREF(s2))
            HshAddToKillList(LEAF_SYM(s2), sym);
    }
    return leaf;
}

// 0x10b3d8c0: rebuild the value of a (hashed) leaf as code before `where` (the landing pad); returns the leaf
// holding it, converted to `ty`
TUPLE* __fastcall LoptGenExpression(u16 ty, TUPLE* t, TUPLE* where, u8 force)
{
    unsigned m;
    SYM* sym;
    if (!t)
        return 0;
    m = 1 << t->u.h.kind;
    if ((m & TK_SYMREF_MASK) && (sym = LEAF_SYM(t), sym->hsh || SYMX(sym)->gflags & 0x80)) {
        HSH* h = sym->hsh;
        u32 op;
        TUPLE* s;
        if (!h) {
            // a scalar-replaced field: its hash entry is kept in rgpScalarReplaceHash by the base's key
            void** e;
            for (e = (void**)rgpScalarReplaceHash[sym->base->key & 0x1f]; e; e = (void**)e[2])
                if (e[0] == sym->base) {
                    h = (HSH*)e[1];
                    break;
                }
        }
        op = h->opcode;
        switch (op) {
        case OPLOAD:
            if (!SbvTestBit(GoptLoopLandingPadAvailOut, sym->key))
                goto done;
            /* fall through */
        default:
            // the value must be available in the pad: not live into the loop, or region constant
            if (!force && LoptIsLoopLiveIn(t) && !(SYMX(sym)->gflags & 2))
                goto done;
            for (s = h->srcs; s; s = s->u.h.next) {
                unsigned sm = 1 << s->u.h.kind;
                if ((sm & TK_SYMREF_MASK) && LEAF_SYM(s)->def)
                    goto done;
                if (sm & TK_MEMREF_MASK) {
                    TUPLE* r = s->u.mem.base;
                    if (r && IS_SYMREF(r) && LEAF_SYM(r)->def)
                        goto done;
                    r = s->u.mem.index;
                    if (r && IS_SYMREF(r) && LEAF_SYM(r)->def)
                        goto done;
                }
            }
            break;
        case 0x297:
        case OPQUESTION:
        case OPINTRINSIC:
            goto done;
        case 0x2b2:
        case 0x2b3:
        case 0x2b4:
        case 0x2b5:
            op = LoptTranslateOpcode(op);
            break;
        }
        {
            u16 ety = ty;
            TUPLE* a;
            TUPLE* b;
            TUPLE* s1;
            if (!TyCompatible(ty, h->ty)
                || IS_INTLIKE(ty) && TupIsOpcodeSignSensitive(op) && IS_SIGNED(h->ty) != IS_SIGNED(ty))
                ety = h->ty;
            s1 = h->srcs->u.h.next;
            a = LoptGenExpression(ety, h->srcs, where, force);
            b = LoptGenExpression(ety, s1, where, force);
            if (b)
                t = TupMakeTmpBinary(op, ety, a, b, TupInsertBefore, where)->u.instr.dst;
            else
                t = TupMakeTmpUnary(op, ety, a, TupInsertBefore, where)->u.instr.dst;
        }
    } else if (m & TK_MEMREF_MASK) {
        // rebuild the address register of a memory reference
        HSH* h = ((SYM*)t->u.mem.f18)->hsh;
        u32 op = h->opcode;
        TUPLE* a = h->srcs;
        u32 pas = t->u.mem.pas;
        u8 align = t->u.mem.align;
        u16 ety = ty;
        if (!TyCompatible(ty, h->ty))
            ety = h->ty;
        a = LoptGenExpression(a->u.h.type, a, where, force);
        t = TupMakeIndir(op, ety, 0, t->u.mem.disp, a, 0, pas, align);
        if (ty != t->u.h.type && TyCompatible(ty, t->u.h.type))
            t->u.h.type = ty;
    } else if (m & TK_SYMREF_MASK) {
        if (ty != t->u.h.type && TyCompatible(ty, t->u.h.type)) {
            t = TupCopy(t);
            LEAF_SYM(t) = SymMakeEquiv(LEAF_SYM(t), ty, 0, 0);
            t->u.h.type = ty;
        }
    } else if (t->u.h.kind == TK_ICONST && ty != t->u.h.type && TyCompatible(ty, t->u.h.type)) {
        t = TupCopy(t);
        LoptChangeLeafType(t, ty);
    }
done:
    if (ty != t->u.h.type)
        t = TupMakeTmpUnary(OPCONVERT, ty, t, TupInsertBefore, where)->u.instr.dst;
    return t;
}

// 0x10b3dc70: is a multiply by this IV a bad strength-reduction candidate? (the IV has a non-increment def
// whose hashed value is blocked, and no `x = x +- c` increment)
int __fastcall LoptSymIsBadSRCandidateMul(SYM* sym)
{
    GOPTLIST* n;
    int inc = 0, other = 0, blocked = 0;
    for (n = SYMX(sym)->defs; n; n = n->next) {
        TUPLE* d = (TUPLE*)n->data;
        u32 op = d->u.h.opcode;
        if (op == OPASSIGN) {
            TUPLE* p = d->u.ins.prev;
            if ((p->u.h.opcode == OPADD || p->u.h.opcode == OPSUB)
                && !TupCmpLeafs(p->u.instr.dst, d->u.instr.src) && !TupCmpLeafs(d->u.instr.dst, p->u.instr.src)) {
                inc = 1;
            } else {
                other = 1;
                if (IS_SYMREF(d->u.instr.src) && LEAF_SYM(d->u.instr.src)->hsh)
                    blocked = blocked || LoptSymHasSRBlockingHshDefs(LEAF_SYM(d->u.instr.src));
            }
        } else if (op == OPADD || op == OPSUB) {
            inc = 1;
        }
        if (inc && other)
            break;
    }
    if (!inc && other)
        return blocked;
    return 0;
}

// 0x10b3dd70: does this hash var's value come from something other than an IV-based add/sub/mul/convert?
int __fastcall LoptSymHasSRBlockingHshDefs(SYM* sym)
{
    HSH* h = sym->hsh;
    TUPLE* s;
    switch (h->opcode) {
    case OPADD:
    case OPSUB:
    case 0x2b3:
        s = h->srcs;
        if (IS_SYMREF(s) && SbvTestBit(LoptInductionVariable, LEAF_SYM(s)->key))
            return 0;
        return 1;
    case OPCONVERT:
    case 0x2b2:
    case 0x2b4:
    case 0x2b5:
        return 0;
    default:
        __assume(0);
    }
}

// 0x10b3ddf0: an unsigned multiply source narrower than one of its variable's defs
int __fastcall LoptSrcIsBadSRCandidateMul(TUPLE* s)
{
    GOPTLIST* n;
    if ((s->u.h.type & 0xf000) == 0x2000)
        for (n = SYMX(LEAF_SYM(s))->defs; n; n = n->next)
            if (TY_SIZE(((TUPLE*)n->data)->u.h.type) > TY_SIZE(s->u.h.type))
                return 1;
    return 0;
}

// 0x10b3de40: map an arithmetic opcode to its IV pseudo-opcode (0x2b2..0x2b5) and back
u32 __fastcall LoptTranslateOpcode(u32 op)
{
    switch (op) {
    case OPADD:     return 0x2b2;
    case OPSUB:     return 0x2b3;
    case OPMUL:     return 0x2b4;
    case OPCONVERT: return 0x2b5;
    case 0x2b2:     return OPADD;
    case 0x2b3:     return OPSUB;
    case 0x2b4:     return OPMUL;
    case 0x2b5:     return OPCONVERT;
    default:        __assume(0);
    }
}

// 0x10b3ded0: is the leaf's variable (or an overlapping member of its equivalence class) used anywhere but
// in `t`, or live out of the loop?
int __fastcall LoptHasMoreUses(TUPLE* leaf, TUPLE* t)
{
    SYM* sym;
    SYM* e;
    GOPTLIST* n;
    if (LoptIsLoopLiveOut(leaf))
        return 1;
    sym = LEAF_SYM(leaf);
    for (e = sym->base; e; e = e->equivNext)
        if (sym == e || (sym->offset < e->size + e->offset && e->offset < sym->size + sym->offset))
            for (n = SYMX(e)->uses; n; n = n->next)
                if (n->data != t)
                    return 1;
    return 0;
}

// 0x10b3df40: queue an instruction (and the computation feeding it, when that has no other use) for deletion
void __fastcall LoptDeleteExpression(TUPLE* t)
{
    TUPLE* p;
    TUPLE* pdst;
    TUPLE* s;
    if (t->u.h.opcode == OPASSIGN || !LoptAddDeleteList(t))
        return;
    p = t->u.ins.prev;
    pdst = p->u.h.kind == TK_INSTR ? p->u.instr.dst : 0;
    for (s = t->u.instr.src; s; s = s->u.h.next) {
        if (IS_SYMREF(s) && SbvTestBit(LoptInductionVariable, LEAF_SYM(s)->key)) {
            SYM* lk = LEAF_SYM(s);
            GOPTLIST* h = lk->uses;
            GOPTLIST* prev = 0;
            GOPTLIST* l;
            for (l = h; l; l = l->next) {
                if (l->data == t) {
                    if (!prev)
                        h = l->next;
                    else
                        prev->next = l->next;
                    break;
                }
                prev = l;
            }
            lk->uses = h;
        }
        if (pdst && !TupCmpLeafs(pdst, s) && !LoptHasMoreUses(pdst, t))
            LoptDeleteExpression(p);
    }
}

// 0x10b3e000: strength reduction: in rounds, replace IV-based multiplies/adds/widenings by new induction
// variables initialised in the landing pad and stepped after each def of their base (docs/c2/loopopt.md 2)
void __fastcall LoptStrengthReduce(GLOOP* loop, FUNC* func, u8 reopt)
{
    TUPLE* t;
    u16 padLine;
    int round;

    GoptLandingPad = loop->pad->end;
    for (t = loop->prePad->first->u.h.next; t; t = t->u.h.next)
        if (t->u.h.iflags & 1)
            break;
    padLine = TUP_LINE(t);
    if (reopt) {
        LoptOptimizeBlocks(loop, func, 0);
        GdfRemoveDeadStores(loop->head, LoptGetLastBlock(loop));
        GoptIgnoreIncrements = 0;
        LoptUpdateLoopAltered(loop);
        LoptFindInductionVariables(loop);
        LoptCalcDefUse(loop);
        LoptCheckEquivClassVars(loop);
    }
    round = 0;
    for (;;) {
        TUPLE* cand;
        SYM* iv;
        SBVITER it;
        unsigned key;

        LoptCandidateList = 0;
        LoptScratchList = 0;
        LoptDeleteList = 0;
        LoptInitList = 0;
        LoptSymWorkListHead = LoptSymWorkListTail = (SYM*)-1;
        if (!LoptFindCandidates(loop, 1))
            break;

        // 1. replace each candidate `d = iv op c` by `d = t` with t a new IV (or region constant)
        for (;;) {
            TUPLE* leaf;
            TUPLE* asg;
            SYM* dsym;
            GOPT_LIST_POP(LoptCandidateList, cand, TUPLE*);
            if (!cand)
                break;
            if (cand->u.h.opcode == OPCONVERT) {
                SYM* s = LEAF_SYM(cand->u.instr.src);
                if (s->size > (int)TY_SIZE(cand->u.instr.src->u.h.type)
                    || !SbvTestBit(LoptInductionVariableWidenOk, s->key))
                    continue;
            }
            if (TUP_LINE(cand)) {
                LineOffset = TUP_LINE(cand);
                LineNumber = func->baseLine + LineOffset;
            }
            if (LoptIsIrregularIV(LEAF_SYM(cand->u.instr.src)))
                SbvSetBitInl(LEAF_SYM(cand->u.instr.src)->key, LoptIrregularInductionVariableBases);
            leaf = LoptMakeIVorRC(cand->u.h.type, cand->u.h.opcode, cand->u.instr.src, cand->u.instr.src->u.h.next);
            iv = LEAF_SYM(leaf);
            dsym = LEAF_SYM(cand->u.instr.dst);
            asg = TupMakeUnary(OPASSIGN, cand->u.h.type, cand->u.instr.dst, leaf, TupInsertAfter, cand);
            GoptRehashLexicalHelper(asg, 0, 0, 0, 0);
            GOPT_LIST_PUSH(SYMX(iv)->uses, asg);
            if (SbvTestBit(GoptLoopHoisted, dsym->key)) {
                if (!SbvTestAndSetBit(dsym->key, LoptInitializedWithInductionVariable))
                    SbvSetBitInl(asg->u.ins.x24.hashVar->key, LoptInitAssign);   // the assign's hash var
            }
            LoptDeleteExpression(cand);
        }

        // 2. initialise each new variable in the landing pad and step it after every def of its base
        for (iv = LoptSymWorkListHead; iv != (SYM*)-1; iv = iv->hshIndirNext) {
            HSH* h;
            u16 ty;
            u32 ivop;
            TUPLE* base;
            TUPLE* step;
            TUPLE* init;
            TUPLE* tmp;
            TUPLE* ivleaf;
            GOPTLIST* n;

            if (padLine) {
                LineOffset = padLine;
                LineNumber = func->baseLine + padLine;
            }
            h = iv->hsh;
            ty = h->ty;
            ivop = LoptTranslateOpcode(h->opcode);
            if (IS_SYMREF(h->srcs) && SbvTestBit(LoptInductionVariable, LEAF_SYM(h->srcs)->key)
                || ivop == OPSUB || ivop == OPCONVERT) {
                base = h->srcs;
                step = base->u.h.next;
            } else {
                step = h->srcs;
                base = step->u.h.next;
            }
            init = LoptGenExpression(ty, base, GoptLandingPad, 0);
            if (ivop == OPCONVERT) {
                tmp = TupMakeTmpReg(ty);
                LEAF_SYM(tmp)->def = TupMakeUnary(OPCONVERT, ty, tmp, init, TupInsertBefore, GoptLandingPad);
            } else {
                TUPLE* s2 = LoptGenExpression(ty, step, GoptLandingPad, 0);
                tmp = TupMakeTmpReg(ty);
                LEAF_SYM(tmp)->def = TupMakeBinary(ivop, ty, tmp, init, s2, TupInsertBefore, GoptLandingPad);
            }
            t = LEAF_SYM(tmp)->def;
            ivleaf = TupAlloc(TK_SYM);
            ivleaf->u.h.opcode = OPLOCAL;
            ivleaf->u.h.type = ty;
            LEAF_SYM(ivleaf) = iv;
            TupMakeUnary(OPASSIGN, ty, ivleaf, t->u.instr.dst, TupInsertBefore, GoptLandingPad);
            if (base->u.h.kind != TK_SYM)
                continue;
            for (n = SYMX(LEAF_SYM(base))->defs; n; n = n->next) {
                TUPLE* inc = (TUPLE*)n->data;
                TUPLE* where;
                TUPLE* a;
                TUPLE* b;
                TUPLE* asg;
                u32 hop;

                ty = inc->u.h.type & 0xf000 | ty & 0xfff;
                ivleaf = TupCopy(ivleaf);
                ivleaf->u.h.type = ty;
                where = inc;
                if ((inc->u.h.opcode == OPADD || inc->u.h.opcode == OPSUB) && inc->u.h.next->u.h.opcode == OPASSIGN
                    && !TupCmpLeafs(inc->u.instr.dst, inc->u.h.next->u.instr.src)
                    && !TupCmpLeafs(inc->u.h.next->u.instr.dst, inc->u.instr.src))
                    where = inc->u.h.next;
                if (TUP_LINE(where)) {
                    LineOffset = TUP_LINE(where);
                    LineNumber = func->baseLine + LineOffset;
                }
                if (inc->u.h.opcode == OPASSIGN && IS_SYMREF(inc->u.instr.src) && LEAF_SYM(inc->u.instr.src)->hsh) {
                    HSH* sh = LEAF_SYM(inc->u.instr.src)->hsh;
                    hop = sh->opcode;
                    switch (hop) {
                    case OPCONVERT:
                    case 0x2b4:
                    case 0x2b5:
                        goto direct;
                    case 0x2b2:
                    case 0x2b3:
                        hop = LoptTranslateOpcode(hop);
                        /* fall through */
                    case OPADD:
                    case OPSUB:
                        if (IS_SYMREF(sh->srcs) && SbvTestBit(LoptInductionVariable, LEAF_SYM(sh->srcs)->key)
                            || hop == OPSUB) {
                            a = sh->srcs;
                            b = a->u.h.next;
                        } else {
                            b = sh->srcs;
                            a = b->u.h.next;
                        }
                        goto binary;
                    default:
                        LOPT_FATAL(0x11e4);
                    }
                }
                if (inc->u.h.opcode == OPASSIGN && IS_SYMREF(inc->u.instr.src) && LEAF_SYM(inc->u.instr.src)->def) {
                    // the source is a single-def temp: step its two operands
                    TUPLE* d = LEAF_SYM(inc->u.instr.src)->def;
                    hop = d->u.h.opcode;
                    a = d->u.instr.src;
                    if (ivop != OPCONVERT && !TyCompatible(a->u.h.type, ty)) {
                        a = TupCopy(a);
                        if (a->u.h.kind == TK_ICONST)
                            a->u.icon.value = TupFixIval(a->u.icon.value, ty);
                        a->u.h.type = ty;
                    }
                    b = d->u.instr.src->u.h.next;
                    if (ivop != OPCONVERT && !TyCompatible(b->u.h.type, ty)) {
                        b = TupCopy(b);
                        if (b->u.h.kind == TK_ICONST)
                            b->u.icon.value = TupFixIval(b->u.icon.value, ty);
                        b->u.h.type = ty;
                    }
                    goto binary;
                }
                if (inc->u.h.opcode == OPADD || inc->u.h.opcode == OPSUB) {
                    HSH* dh = LEAF_SYM(inc->u.instr.dst)->hsh;
                    hop = dh->opcode;
                    if (IS_SYMREF(dh->srcs) && SbvTestBit(LoptInductionVariable, LEAF_SYM(dh->srcs)->key)) {
                        a = dh->srcs;
                        b = a->u.h.next;
                    } else {
                        b = dh->srcs;
                        a = b->u.h.next;
                    }
                    goto binary;
                }
                if (inc->u.h.opcode != OPASSIGN)
                    LOPT_FATAL(0x120d);
                {
                    // a plain copy: the new value of iv is (copied value) ivop step
                    TUPLE* v = inc->u.instr.src;
                    if (ivop != OPCONVERT && !TyCompatible(v->u.h.type, ty)) {
                        v = TupCopy(v);
                        if (v->u.h.kind == TK_ICONST)
                            v->u.icon.value = TupFixIval(v->u.icon.value, ty);
                        v->u.h.type = ty;
                    }
                    asg = TupMakeUnary(OPASSIGN, ty, ivleaf, LoptMakeIVorRC(ty, ivop, v, step), TupInsertAfter, where);
                    HshEnterAssign(asg, 1);
                    goto push;
                }
            direct:
                asg = TupMakeUnary(OPASSIGN, ty, ivleaf, LoptMakeIVorRC(ty, ivop, inc->u.instr.src, step),
                                   TupInsertAfter, where);
                HshEnterAssign(asg, 1);
                goto push;
            binary:
                {
                    // iv = (a ivop step) hop (b ivop step), each part an IV or region constant
                    TUPLE* ra = LoptMakeIVorRC(ty, ivop, a, step);
                    TUPLE* rb;
                    TUPLE* bin;
                    if (ivop == OPMUL)
                        rb = LoptMakeIVorRC(ty, OPMUL, b, step);
                    else if (ivop == OPCONVERT) {
                        if ((b->u.h.type & 0xf000) == 0x2000)
                            TupChangeLeafType(b, b->u.h.type & 0xfff | 0x1000);
                        rb = LoptMakeIVorRC(ty, OPCONVERT, b, step);
                    } else
                        rb = b;
                    tmp = TupMakeTmpReg(ty);
                    bin = TupMakeBinary(hop, ty, tmp, ra, rb, TupInsertAfter, where);
                    LEAF_SYM(tmp)->def = bin;
                    asg = TupMakeUnary(OPASSIGN, ty, ivleaf, bin->u.instr.dst, TupInsertAfter, bin);
                }
            push:
                GOPT_LIST_PUSH(SYMX(iv)->defs, asg);
            }
        }

        LoptPurgeDeleteList();
        LoptOptimizeBlocks(loop, func, 0);
        GdfRemoveDeadStores(loop->head, LoptGetLastBlock(loop));
        GoptIgnoreIncrements = 0;
        LoptCalcDefUse(loop);
        // drop IVs that lost all their defs
        for (key = SbvNextEx(LoptInductionVariable, &it); key != (unsigned)-1; key = LoptNextEx0(&it)) {
            SYM* s = &BESymTab->keyMap[key >> 5]->slot[key & 31];
            if (!SYMX(s)->defs) {
                SYMX(s)->uses = 0;
                SbvClrBitInl(LoptInductionVariable, s->key);
            }
        }
        LoptFindInductionVariables(loop);
        LoptCalcDefUse(loop);
        if (++round >= 32)
            break;
    }
    LoptCandidateList = 0;
    LoptScratchList = 0;
    LoptDeleteList = 0;
    LoptInitList = 0;
    LoptSymWorkListHead = LoptSymWorkListTail = (SYM*)-1;
}

// 0x10b3ed70: an IV with both an `x +-= c` increment and some other def
int __fastcall LoptIsIrregularIV(SYM* sym)
{
    GOPTLIST* n;
    int inc = 0, other = 0;
    for (n = SYMX(sym)->defs; n; n = n->next) {
        TUPLE* d = (TUPLE*)n->data;
        u32 op = d->u.h.opcode;
        if (op == OPASSIGN) {
            TUPLE* p = d->u.ins.prev;
            if ((p->u.h.opcode == OPADD || p->u.h.opcode == OPSUB)
                && !TupCmpLeafs(p->u.instr.dst, d->u.instr.src) && !TupCmpLeafs(d->u.instr.dst, p->u.instr.src))
                inc = 1;
            else
                other = 1;
        } else if (op == OPADD || op == OPSUB) {
            inc = 1;
        }
        if (inc && other)
            break;
    }
    return inc && other;
}

// 0x10b3ee20: change a leaf's type, keeping its variable's IV / region-constant status and its bits in the
// loop's dataflow sets when the type change makes an equivalent variable
void __fastcall LoptChangeLeafType(TUPLE* t, u16 ty)
{
    SYM* old = 0;
    int wasIV = 0, wasRC = 0;
    unsigned ok, nk;
    if (IS_SYMREF(t)) {
        old = LEAF_SYM(t);
        wasIV = SYMX(old)->gflags & 1;
        wasRC = SYMX(old)->gflags >> 1 & 1;
    }
    TupChangeLeafType(t, ty);
    if (wasRC && IS_SYMREF(t))
        SYMX(LEAF_SYM(t))->gflags |= 2;
    if (wasIV && IS_SYMREF(t))
        LEAF_SYM(t) = old;
    if (!old || old == LEAF_SYM(t))
        return;
    ok = old->key;
    nk = LEAF_SYM(t)->key;
    if (SbvTestBit(LoptRegionConstant, ok))
        SbvSetBitGInl(nk, LoptRegionConstant);
    if (SbvTestBit(GoptLoopAltered, ok))
        SbvSetBitGInl(nk, GoptLoopAltered);
    if (SbvTestBit(GoptLoopLandingPadAvailOut, ok))
        SbvSetBitGInl(nk, GoptLoopLandingPadAvailOut);
    if (SbvTestBit(GoptLoopHoisted, ok))
        SbvSetBitGInl(nk, GoptLoopHoisted);
    if (SbvTestBit(GoptLoopLiveOut, ok))
        SbvSetBitGInl(nk, GoptLoopLiveOut);
    if (SbvTestBit(GoptLoopLiveIn, ok))
        SbvSetBitGInl(nk, GoptLoopLiveIn);
    if (GoptLoopSinkPadAvailOut && SbvTestBit(GoptLoopSinkPadAvailOut, ok))
        SbvSetBit(nk, GoptLoopSinkPadAvailOut);
}

// 0x10b3f010: chain of derived IVs from `sym`, each the deepest usable derivation of the previous one
INDUCT* __fastcall LoptFindBestIV(SYM* sym, TUPLE* init, GLOOP* loop, u16 ty, int lo, int hi)
{
    INDUCT* first;
    INDUCT* p;
    INDUCT* q;
    first = LoptFindNextIV(loop, 0, sym, &init, ty, lo, hi);
    if (!first)
        return 0;
    for (p = first; p; p = q) {
        q = LoptFindNextIV(loop, p, p->iv, &init, ty, lo, hi);
        if (q)
            p->next = q;
    }
    return first;
}

// 0x10b3f070: among the IVs derived from `base` (base + c or base * c), the one with the deepest derivation
// whose value stays in range; *pinit becomes its initial value
INDUCT* __fastcall LoptFindNextIV(GLOOP* loop, INDUCT* prev, SYM* base, TUPLE** pinit, u16 ty, int lo, int hi)
{
    HSHKILL* k;
    SYM* best = base;
    TUPLE* bestInit;
    int bestDepth = -1;

    for (k = SYM_KILLS(base); k; k = k->next) {
        SYM* d = k->killed;
        HSH* h = d->hsh;
        TUPLE* step;
        u32 op;
        int depth;
        TUPLE* r;
        if (!h || h->opcode != 0x2b2 && h->opcode != 0x2b4 || LEAF_SYM(h->srcs) != base)
            continue;
        op = LoptTranslateOpcode(h->opcode);
        step = h->srcs;
        if (IS_SYMREF(step) && LEAF_SYM(step) == base)
            step = step->u.h.next;
        depth = LoptDerivationDepth(d, base, 1);
        if (depth <= bestDepth)
            continue;
        if (!IS_CONSTLIKE(step) && IS_CONSTLIKE(*pinit))
            continue;
        if ((op == OPMUL || op == OPADD && (ty & 0xf000) == 0x2000)
            && step->u.h.kind == TK_ICONST && IS_SIGNED(step->u.h.type) && step->u.icon.value < 0)
            lo = hi = 1;
        if (lo) {
            TUPLE* tmp;
            TUPLE* v;
            if (!LoptBoundOk(ty, op, *pinit, step, loop))
                continue;
            if (IS_SIGNED(ty) != IS_SIGNED(d->ty)) {
                if (!LoptBoundOk(d->ty, op, *pinit, step, loop))
                    continue;
                tmp = TupMakeSym(OPLOCAL, d->ty, d);
                tmp->u.leaf.lflags |= 0x10;
                v = LoptGetInitInfo(tmp, loop);
                if (!v)
                    v = LoptGetInitValue(tmp, loop);
                TupFree(tmp);
                if (v->u.h.kind != TK_ICONST)
                    continue;
            }
        }
        if (hi) {
            TUPLE* tmp = TupMakeSym(OPLOCAL, base->ty, base);
            TUPLE* v;
            tmp->u.leaf.lflags |= 0x10;
            v = LoptGetInitInfo(tmp, loop);
            if (!v)
                v = LoptGetInitValue(tmp, loop);
            TupFree(tmp);
            if (!LoptIsRegionConstant(v) || !LoptBoundOk(ty, op, v, step, loop))
                continue;
        }
        r = LoptCalcBinary(*pinit, TupCopy(LoptCalcRegionConstantValue(step, loop)), op);
        if (r->u.h.opcode == OPASSIGN) {
            bestDepth = depth;
            best = d;
            bestInit = TupCopy(r->u.instr.src);
        }
    }
    if (best != base) {
        HSH* h = best->hsh;
        TUPLE* step = h->srcs;
        INDUCT* iv;
        u32 op;
        if (IS_SYMREF(step) && LEAF_SYM(step) == base)
            step = step->u.h.next;
        op = LoptTranslateOpcode(h->opcode);
        iv = (INDUCT*)getmem(5, sizeof(INDUCT));
        iv->base = base;
        iv->iv = best;
        iv->step = step;
        iv->opcode = op;
        *pinit = TupCopy(bestInit);
        return iv;
    }
    return 0;
}

// 0x10b3f3e0: how many derivation levels hang below `sym` (derived from `base`) that still have uses
// outside the loop increments; -1 when none or when its step is not constant-like
int __fastcall LoptDerivationDepth(SYM* sym, SYM* base, int depth)
{
    TUPLE* step = sym->hsh->srcs;
    GOPTLIST* n;
    HSHKILL* k;
    int best;
    if (IS_SYMREF(step) && LEAF_SYM(step) == base)
        step = step->u.h.next;
    if (!IS_CONSTLIKE(step))
        return -1;
    best = -1;
    for (n = SYMX(sym)->uses; n; n = n->next)
        if (TUP_GMARK((TUPLE*)n->data) != 4) {
            best = depth;
            break;
        }
    for (k = SYM_KILLS(sym); k; k = k->next) {
        HSH* h = k->killed->hsh;
        int d;
        if (h && ((h->opcode - 0x2b2) == 0 || (h->opcode - 0x2b2) == 2) && LEAF_SYM(h->srcs) == sym) {
            d = LoptDerivationDepth(k->killed, sym, depth + 1);
            if (d > best)
                best = d;
        }
    }
    return best;
}

// 0x10b3f4b0: linear-function test replacement of one exit compare `iv cmp bound`: compare a derived IV
// against the bound carried through the same derivation instead
void __fastcall LoptLFTRCmp(TUPLE* cmp, GLOOP* loop, FUNC* func)
{
    TUPLE* ivs;
    TUPLE* bound;
    SYM* sym;
    GOPTLIST* n;
    TUPLE* step = 0;
    u32 incop = 0;
    u8 any = 0;
    int up, down;
    INDUCT* iv;

    LoptCalcClear();
    ivs = cmp->u.instr.src;
    if (IS_SYMREF(ivs) && SbvTestBit(LoptInductionVariable, LEAF_SYM(ivs)->key)) {
        bound = ivs->u.h.next;
    } else {
        bound = ivs;
        ivs = ivs->u.h.next;
    }
    sym = LEAF_SYM(ivs);
    // every def must be a marked `x = x +- step` increment, all with one opcode and step
    for (n = SYMX(sym)->defs; n; n = n->next) {
        TUPLE* d = (TUPLE*)n->data;
        TUPLE* p;
        if (TUP_GMARK(d) != 4)
            return;
        p = d->u.ins.prev;
        if (TUP_GMARK(p) != 4 || p->u.h.opcode != OPADD && p->u.h.opcode != OPSUB)
            return;
        if (!step) {
            step = p->u.instr.src->u.h.next;
            incop = p->u.h.opcode;
            any = 1;
        } else if (incop != p->u.h.opcode || TupCmpLeafs(step, p->u.instr.src->u.h.next))
            return;
    }
    if (!any)
        return;
    // the direction of the IV: a known positive step can only overflow upward, a negative one downward
    down = up = 1;
    if (step && LoptIsRegionConstant(step)) {
        TUPLE* v = LoptCalcRegionConstantValue(step, loop);
        if (v->u.h.kind == TK_ICONST) {
            int c = (int)v->u.icon.value;
            if (incop == OPSUB)
                c = -c;
            if (c < 0)
                up = 0;
            else if (c > 0)
                down = 0;
        }
    }
    if (LoptOverflowIV(ivs, cmp, bound, loop, up, down))
        return;
    iv = LoptFindBestIV(sym, bound, loop, cmp->u.h.type, up, down);
    if (!iv)
        return;
    do {
        SYM* d = iv->iv;
        u16 ty = cmp->u.h.type;
        TUPLE* leaf;
        TUPLE* nb;
        TUPLE* newStep;
        TUPLE* oldIv;
        u32 op;

        if (IS_SIGNED(d->ty)) {
            // a signed derived IV that starts out negative keeps its own type
            TUPLE* tmp = TupAlloc(TK_SYM);
            TUPLE* v;
            GOPTLIST* in;
            tmp->u.leaf.lflags |= 0x10;
            tmp->u.h.opcode = OPLOCAL;
            tmp->u.h.type = d->ty;
            LEAF_SYM(tmp) = d;
            // LoptGetInitInfo (inlined)
            for (in = loop->initInfo; in; in = in->next)
                if (!TupCmpLeafs(tmp, ((TUPLE*)in->data)->u.instr.dst))
                    break;
            if (!in || !(v = ((TUPLE*)in->data)->u.instr.src))
                v = LoptGetInitValue(tmp, loop);
            if (v->u.h.kind == TK_ICONST && v->u.icon.value < 0)
                ty = d->ty;
            TupFree(tmp);
        }
        ty = ty & 0xf000 | d->ty & 0xfff;
        leaf = TupAlloc(TK_SYM);
        leaf->u.h.opcode = OPLOCAL;
        leaf->u.h.type = ty;
        LEAF_SYM(leaf) = d;
        op = iv->opcode;
        // the new bound: bound op step, initialised in the landing pad unless it is new or already there
        nb = LoptMakeIVorRC(ty, op, bound, iv->step);
        if (LEAF_SYM(nb) != LoptSymWorkListTail
            && !LoptUseOrDefInRange(nb, loop->pad->first, loop->pad->end)) {
            u16 nty = nb->u.h.type;
            TupMakeUnary(OPASSIGN, nty, nb, LoptGenExpression(nty, nb, GoptLandingPad, 0), TupInsertBefore, GoptLandingPad);
        }
        cmp->u.h.type = ty;
        oldIv = TupReplaceSrc(cmp, ivs, leaf);
        bound = TupReplaceSrc(cmp, bound, nb);
        newStep = 0;
        if (step) {
            if (op == OPMUL) {
                newStep = LoptMakeIVorRC(step->u.h.type, OPMUL, step, iv->step);
                if (LEAF_SYM(newStep) != LoptSymWorkListTail
                    && !LoptUseOrDefInRange(newStep, loop->pad->first, loop->pad->end)) {
                    u16 sty = newStep->u.h.type;
                    TupMakeUnary(OPASSIGN, sty, newStep, LoptGenExpression(sty, newStep, GoptLandingPad, 0),
                                 TupInsertBefore, GoptLandingPad);
                }
            } else
                newStep = TupCopy(step);
        }
        if (op == OPMUL && iv->step->u.h.kind == TK_ICONST
            && (TY_SIZE(iv->step->u.h.type) == 4 ? (__int64)(int)iv->step->u.icon.value : iv->step->u.icon.value) < 0) {
            // multiplying by a negative step reverses the comparison
            TUPLE* where;
            TupReverseCBranch(TupFindUseSym(cmp, LEAF_SYM(cmp->u.instr.dst), &where));
            ty = d->ty;
            if ((cmp->u.h.type & 0xf000) == 0x2000 && IS_SIGNED(ty)) {
                TUPLE* br = TupFindUseSym(cmp, LEAF_SYM(cmp->u.instr.dst), &where);
                u8 cc = br->u.h.kind == TK_QUESTION ? br->u.q.cc : br->u.h.type & 0xf;
                if (cc == CC_GE) {
                    // unsigned `x >= 0` is always true: compare signed instead
                    TUPLE* v = LoptCalcRegionConstantValue(bound, loop);
                    if (v->u.h.kind == TK_ICONST
                        && (TY_SIZE(v->u.h.type) == 4 ? (__int64)(int)v->u.icon.value : v->u.icon.value) == 0) {
                        cmp->u.h.type = ty;
                        cmp->u.instr.src->u.h.type = ty;
                        cmp->u.instr.src->u.h.next->u.h.type = ty;
                    }
                }
            }
        }
        if (!ItfKilledInRange(loop->pad->first, loop->pad->end, oldIv)) {
            GoptAvail = LoptEquivInductionVariables;
            GoptCopyPropagation(cmp);
            if (TupFindSrcSym(cmp, d)) {
                // the derived IV must be defined on the way to the compare; else rebuild it from the old one
                for (n = SYMX(d)->defs; n; n = n->next)
                    if (GoptInstrDominates((TUPLE*)n->data, cmp))
                        goto next;
                if (!newStep)
                    LOPT_FATAL(0x1562);
                LoptRegenIV(oldIv, ty, newStep, incop, sym, 0, loop, func);
            }
        }
    next:
        GoptRehashLexicalHelper(cmp, 0, 0, 0, 0);
        ivs = oldIv;
        step = newStep;
        iv = iv->next;
    } while (iv);
    LoptCalcClear();
}

// 0x10b3faa0: could the IV overflow on its way to the bound? (asked only in the directions it can move)
int __fastcall LoptOverflowIV(TUPLE* ivs, TUPLE* cmp, TUPLE* bound, GLOOP* loop, int up, int down)
{
    TUPLE* br;
    TUPLE* init;
    u8 cc;
    if (!up && !down)
        return 0;
    br = TupFindUseSym(cmp, LEAF_SYM(cmp->u.instr.dst), &cmp);
    cc = br->u.h.kind == TK_QUESTION ? br->u.q.cc : br->u.h.type & 0xf;
    if (cc == CC_EQ || cc == CC_NE)
        return 0;
    init = LoptGetInitInfo(ivs, loop);
    if (!init)
        init = LoptGetInitValue(ivs, loop);
    if (init->u.h.kind != TK_ICONST)
        return 0;
    if (up && !LoptBoundOk(cmp->u.h.type, OPADD, init, bound, loop))
        return 1;
    if (down && !LoptBoundOk(cmp->u.h.type, OPSUB, init, bound, loop))
        return 1;
    return 0;
}

// 0x10b3fb60: the value a leaf has on loop entry: copy-propagate `leaf = leaf` through the pad's avail set
TUPLE* __fastcall LoptGetInitValue(TUPLE* leaf, GLOOP* loop)
{
    TUPLE* blk;
    TUPLE* asg;
    TUPLE* v;
    blk = TupAlloc(TK_BLOCK);
    blk->u.h.opcode = OPBLOCK;
    blk->u.ins.line = 0;
    asg = TupMakeUnary(OPASSIGN, leaf->u.h.type, leaf, leaf, TupInsertListAfter, blk);
    GoptAvail = BLK_AVAILIN(loop->pad);
    GoptCopyPropagation(asg);
    v = TupCopy(asg->u.instr.src);
    TupFree(blk);
    TupFree(asg);
    return v;
}

// 0x10b3fbd0: the integer compare feeding the conditional branch that ends `b`; *pbr = that branch
TUPLE* __fastcall LoptLoopTailCompare(BLOCK* b, TUPLE** pbr)
{
    TUPLE* t;
    TUPLE* l;
    int n;
    for (t = b->end->u.ins.prev; t; t = t->u.ins.prev) {
        if (t->u.h.iflags & 1)
            break;
        if (t->u.h.kind == TK_BLOCK) {
            t = 0;
            break;
        }
    }
    if (t->u.h.kind == TK_BRANCH) {
        l = t->u.br.ccsetters;
        if (l) {
            TUPLE* c;
            for (n = 0, c = l; c; c = c->u.h.next)
                n++;
            if (n == 1) {
                c = l->u.ccl.setter;
                if (c->u.h.opcode == OPCMP && IS_INTLIKE(c->u.h.type)) {
                    *pbr = t;
                    return c;
                }
            }
        }
    }
    return 0;
}

// 0x10b3fc50: do all variables connected to the IV through copies and arithmetic agree on signedness?
// (a worklist of up to 16 variables)
int __fastcall LoptConsistentTypes(TUPLE* leaf)
{
    SYM* work[16];
    int nwork, i;
    work[0] = LEAF_SYM(leaf);
    nwork = 1;
    i = 0;
    do {
        SYM* s = work[i];
        GOPTLIST* n;
        for (n = SYMX(s)->uses; n; n = n->next) {
            TUPLE* u = (TUPLE*)n->data;
            u32 op = u->u.h.opcode;
            switch (op) {
            case OPCONVERT: {
                TUPLE* sl = u->u.instr.src;
                if (sl->u.h.kind == TK_SYM && s == LEAF_SYM(sl) && IS_SIGNED(leaf->u.h.type) != IS_SIGNED(sl->u.h.type))
                    return 0;
                break;
            }
            case OPASSIGN:
            case 0x293:
            case OPADD:
            case OPSUB:
            case OPMUL: {
                TUPLE* d = u->u.instr.dst;
                TUPLE* l;
                int j;
                if (d->u.h.kind != TK_SYM)
                    break;
                for (l = u->u.instr.src; l; l = l->u.h.next) {
                    int sg = IS_SIGNED(l->u.h.type);
                    if (sg != IS_SIGNED(d->u.h.type))
                        return 0;
                    if (l->u.h.kind == TK_SYM) {
                        SYM* ls = LEAF_SYM(l);
                        if (IS_SIGNED(ls->ty) != sg)
                            return 0;
                        if (s != ls) {
                            for (j = 0; j < nwork; j++)
                                if (work[j] == ls)
                                    goto seen;
                            if (nwork == 16)
                                return 0;
                            work[nwork++] = ls;
                        }
                    }
                seen:;
                }
                if (op != OPMUL && s != LEAF_SYM(d)) {
                    for (j = 0; j < nwork; j++)
                        if (work[j] == LEAF_SYM(d))
                            goto done;
                    if (nwork == 16)
                        return 0;
                    work[nwork++] = LEAF_SYM(d);
                }
                break;
            }
            }
        done:;
        }
        i++;
    } while (i < nwork);
    return 1;
}

/* ======== LoptCalcLoopCount .. DisamCalcBinary ======== */
/* ---- P3: 0x10b3fe50 .. 0x10b42f50 (loop counts, LFTR, IV elimination, the calc buffer) ---- */

#define P3_SYMREF(t)  ((1 << (t)->u.h.kind) & TK_SYMREF_MASK)     // kinds 1, 2: +0x18 is a SYM*
#define P3_ISLEAF(t)  ((1 << (t)->u.h.kind) & TK_LEAF_MASK)
#define P3_SYM(t)     ((t)->u.reg.sym)
// the hash var an instruction's value was entered as (HshEnterAssign / HshEnterAssertion store it at +0x24)
#define P3_HSHSYM(t)  (*(SYM**)((u8*)(t) + 0x24))
#define P3_SET_LINE(t, func) do { if ((t)->u.ins.line) { LineOffset = (t)->u.ins.line; \
    LineNumber = (func)->baseLine + LineOffset; } } while (0)
// pointer-like type classes (6, 7)
#define P3_PTRCLASS(ty) (TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7)

// 0x10b3fe50: work out the trip count of a bottom-tested loop: the tail must be the only exit and the head's only
// other predecessor the landing pad; the tail compare must test an induction variable against a region constant
// (swapped into that order if needed). The count goes to loop->count, the compare to loop->countCmp. A loop found
// to run at most once loses its back edge (compare and branch removed) and 0 is returned.
__declspec(noinline) u8 __fastcall LoptIsRegionConstant(TUPLE* t);
u8 __fastcall LoptCalcLoopCount(GLOOP* loop, FUNC* func)
{
    LOOPEXIT* x = loop->exits;
    BLOCK* tail = loop->tail;
    BLOCK* head = loop->head;
    int n = 0;
    GREDGE* e;
    TUPLE* cmp = 0;
    TUPLE* branch = 0;
    TUPLE* iv;
    TUPLE* t;
    TUPLE* limit;
    TUPLE* count;
    u8 ok = 1;

    for (; x; x = x->next) {
        if (x->block != tail)
            goto fail;
        n++;
    }
    if (n != 1)
        goto fail;
    n = 0;
    for (e = head->n.preds; e; e = e->next_pred) {
        if ((BLOCK*)e->src != loop->pad && (BLOCK*)e->src != tail)
            goto fail;
        n++;
    }
    if (n != 2)
        goto fail;
    cmp = LoptLoopTailCompare(tail, &branch);
    if (!cmp)
        goto fail;
    iv = cmp->u.instr.src;
    if (!LoptIsInductionVariable(iv) || !LoptIsRegionConstant(iv->u.h.next)) {
        if (!LoptIsInductionVariable(iv->u.h.next) || !LoptIsRegionConstant(iv))
            goto fail;
        // put the induction variable first and reverse the branch to match
        t = iv->u.h.next;
        cmp->u.instr.src = t;
        iv->u.h.next = t->u.h.next;
        t->u.h.next = iv;
        TupReverseCBranch(branch);
    }
    iv = cmp->u.instr.src;
    limit = TupCopy(iv->u.h.next);
    if (!LoptIsRegionConstant(limit) || !((1 << TY_CLASS(limit->u.h.type)) & 0x1e))
        goto fail;
    count = LoptFinishLoopCount(loop, iv, cmp, limit, branch);
    if (!count)
        goto fail;
    if (count->u.h.kind == TK_ICONST && (count->u.icon.value == 0 || count->u.icon.value == 1)) {
        TupFree(count);
        ok = 0;
        goto fail;
    }
    loop->count = TupUseLeaf(count);
    if (TY_SIZE(iv->u.h.type) < 4 && LoptConsistentTypes(iv))
        SbvSetBit(P3_SYM(iv)->key, LoptInductionVariableWidenOk);
    goto done;

fail:
    loop->count = 0;
    if (!ok) {
        // runs at most once: drop the compare, the branch and the back edge
        cmp->u.ins.prev->u.h.next = cmp->u.h.next;
        cmp->u.h.next->u.ins.prev = cmp->u.ins.prev;
        TupFree(cmp);
        if (PogoFlag)
            PogoTupCondToUncondBranch(branch, 0);
        TupFreeList(branch->u.br.ccsetters);
        branch->u.br.ccsetters = 0;
        TupRemove(branch);
        GoptDeleteFlowArc(tail, head, func, 0);
        loop->exits = 0;
        return 0;
    }
done:
    loop->countCmp = cmp;
    return ok;
}

// 0x10b400f0: finish LoptCalcLoopCount: the IV must have one def, in this loop, executed every iteration, of the
// form iv = iv +/- step (step an integer constant); with its initial value the trip count is built by
// LoptCalcLoopLength. LTCG gave it a custom convention.
TUPLE* __fastcall LoptFinishLoopCount(GLOOP* loop, TUPLE* iv, TUPLE* cmp, TUPLE* limit, TUPLE* branch)
{
    GOPTLIST* defs = SYMX(P3_SYM(iv))->defs;
    TUPLE* def;
    TUPLE* incr;
    TUPLE* s;
    TUPLE* t;
    TUPLE* step;
    TUPLE* init;
    BLOCK* block;
    u32 op;
    u8 dom;

    if (!defs || defs->next)
        return 0;
    def = (TUPLE*)defs->data;
    block = TupFindBlock(def);      // inlined by LTCG: walk back to the TK_BLOCK
    if ((GLOOP*)block->loop != loop) {
        Nerrors++;
        fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\globlopt.c", 0x18c3);
    }
    if (!FbvTestBit(block->number, loop->tail->dom))
        return 0;
    incr = def->u.ins.prev;
    op = incr->u.h.opcode;
    if (op != OPADD && op != OPSUB)
        return 0;
    s = incr->u.instr.src;
    if (!LoptIsInductionVariable(s) || !LoptIsRegionConstant(s->u.h.next)) {
        if (op != OPADD)
            return 0;
        if (!LoptIsRegionConstant(s) || !LoptIsInductionVariable(s->u.h.next))
            return 0;
        t = s->u.h.next;
        incr->u.instr.src = t;
        s->u.h.next = t->u.h.next;
        t->u.h.next = s;
    }
    dom = GoptInstrDominates(incr, branch);
    if (TupCmpLeafs(incr->u.instr.dst, def->u.instr.src) || TupCmpLeafs(def->u.instr.dst, incr->u.instr.src))
        return 0;
    step = TupCopy(incr->u.instr.src->u.h.next);
    if (step->u.h.kind != TK_ICONST)
        return 0;
    if (incr->u.h.opcode == OPSUB)
        step->u.icon.value = -step->u.icon.value;
    init = LoptGetInitValue(iv, loop);
    if (!init)
        return 0;
    if (!((1 << TY_CLASS(init->u.h.type)) & 0x1e) || !TyCompatible(init->u.h.type, limit->u.h.type)
        || TY_SIZE(init->u.h.type) > 4 || TY_SIZE(limit->u.h.type) > 4 || TY_SIZE(step->u.h.type) > 4)
        return 0;
    return LoptCalcLoopLength(loop, init, limit, step, dom, branch);
}

// 0x10b402c0: the loop-count temporary: reuse LoptLoopCountTemp when the landing pad already assigns it, else
// make a new temp (an IV, gflags bit 0), assign it the trip count at the end of the landing pad and remember it.
TUPLE* __fastcall LoptMakeLoopCountTemp(GLOOP* loop, FUNC* func)
{
    TUPLE* t;
    TUPLE* leaf;
    SYM* sym;
    u16 ctype = LoptCounterType;

    if (LoptLoopCountTemp) {
        for (t = loop->pad->first->u.h.next; t != loop->pad->end; t = t->u.h.next)
            if ((t->u.h.iflags & 1) && t->u.h.opcode == OPASSIGN && t->u.instr.dst->u.h.kind == TK_SYM
                && P3_SYM(t->u.instr.dst) == P3_SYM(LoptLoopCountTemp))
                return LoptLoopCountTemp;
    }
    sym = SymMakeTmpReg(ctype);
    leaf = TupSizeFreeList[0x20];                         // inlined TupMakeSym/TupAlloc
    if (leaf)
        TupSizeFreeList[0x20] = leaf->u.h.next;
    else if ((leaf = TupSizeFreeList[0x24]) != 0)
        TupSizeFreeList[0x24] = leaf->u.h.next;
    else {
        leaf = (TUPLE*)getmem(0, 0x20);
        leaf->u.h.kind = TK_SYM;
        goto haveLeaf;
    }
    memset(leaf, 0, 0x20);
    leaf->u.h.kind = TK_SYM;
haveLeaf:
    leaf->u.h.opcode = OPLOCAL;
    leaf->u.h.type = ctype;
    leaf->u.sym.u.sym = sym;
    SYMX(sym)->gflags |= 1;
    SbvSetBitInl(sym->key, LoptInductionVariable);        // inlined by LTCG
    GoptLandingPad = loop->pad->end;
    for (t = loop->prePad->first->u.h.next; t; t = t->u.h.next)
        if (t->u.h.iflags & 1)
            break;
    P3_SET_LINE(t, func);
    TupMakeUnary(OPASSIGN, ctype, leaf, LoptGenExpression(ctype, loop->count, GoptLandingPad, 0),
                 TupInsertBefore, GoptLandingPad);
    if ((1 << leaf->u.h.kind) & 0x1ffe) {    // inlined TupUseLeaf
        if (leaf->u.leaf.lflags & 0x10)
            leaf = TupCopy(leaf);
        leaf->u.leaf.lflags |= 0x10;
    }
    LoptLoopCountTemp = leaf;
    return leaf;
}

// 0x10b404b0: the loop-count temp converted to type ty (conversions placed before the landing pad's last tuple).
TUPLE* __fastcall LoptConvertLoopCount(GLOOP* loop, u16 ty, FUNC* func)
{
    TUPLE* t;
    TUPLE* where;

    LoptMakeLoopCountTemp(loop, func);
    t = LoptLoopCountTemp;
    where = GoptLandingPad->u.ins.prev;
    RdrAddCvts(&t, ty, &where);
    return t;
}

// 0x10b404f0: turn a counted loop's exit test into a down-counter: tmp = count in the landing pad, then
// `tmp = tmp - 1; cmp tmp, 0; jgt` at the tail, when the IV's only uses are the compare (and loop-optimizer
// increments) and it has one def. Skipped when the loop already counts down by 1 to 0.
void __fastcall LoptCountedLoop(GLOOP* loop, FUNC* func)
{
    TUPLE* cmp;
    TUPLE* c;
    TUPLE* inc;
    TUPLE* tmp;
    TUPLE* t;
    TUPLE* br;
    TUPLE* x;
    SYM* ivs;
    GOPTLIST* n;

    if (!loop->count)
        return;
    cmp = loop->countCmp;
    ivs = P3_SYM(cmp->u.instr.src);
    c = cmp->u.instr.src->u.h.next;
    if (c->u.h.kind == TK_ICONST && c->u.icon.value == 0 && (inc = LoptFindIncrementAddSub(ivs)) != 0) {
        if (inc->u.h.opcode == OPADD) {
            c = inc->u.instr.src->u.h.next;
            if (c->u.h.kind == TK_ICONST && c->u.icon.value == -1)
                return;
        } else if (inc->u.h.opcode == OPSUB) {
            c = inc->u.instr.src->u.h.next;
            if (c->u.h.kind == TK_ICONST && c->u.icon.value == 1)
                return;
        }
    }
    for (n = SYMX(ivs)->uses; n; n = n->next)
        if (TUP_GMARK((TUPLE*)n->data) != 4 && (TUPLE*)n->data != cmp)
            return;
    if (!SYMX(ivs)->defs || SYMX(ivs)->defs->next)
        return;
    tmp = LoptMakeLoopCountTemp(loop, func);
    P3_SET_LINE(cmp, func);
    c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = LoptCounterType;
    c->u.icon.value = TupFixIval(1, LoptCounterType);
    t = TupMakeTmpBinary(OPSUB, LoptCounterType, tmp, c, TupInsertBefore, cmp);
    TUP_GMARK(t) = 4;
    GOPT_LIST_PUSH(SYMX(ivs)->uses, t);
    t = TupMakeUnary(OPASSIGN, LoptCounterType, tmp, t->u.instr.dst, TupInsertBefore, cmp);
    TUP_GMARK(t) = 4;
    GOPT_LIST_PUSH(SYMX(ivs)->defs, t);
    cmp->u.h.type = LoptCounterType;
    TupReplaceSrc(cmp, cmp->u.instr.src, tmp);
    c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = LoptCounterType;
    c->u.icon.value = TupFixIval(0, LoptCounterType);
    TupReplaceSrc(cmp, cmp->u.instr.src->u.h.next, c);
    br = TupFindUseSym(cmp, P3_SYM(cmp->u.instr.dst), &x);
    if (PogoFlag)
        PogoFixCBranch(br, CC_GT);
    *(u8*)&br->u.h.type = (u8)((*(u8*)&br->u.h.type & 0xf4) | CC_GT);
    P3_HSHSYM(cmp) = HshEnterAssertion(0x2ba, LoptCounterType, cmp->u.instr.src, cmp->u.instr.src->u.h.next);
    GoptIgnoreIncrements = 1;
    GdfRemoveDeadStores(loop->pad, LoptGetLastBlock(loop));
    GoptIgnoreIncrements = 0;
}

// 0x10b40760: can `a op b` (op ADD, SUB or MUL, values as region constants in loop) be computed in type ty without
// overflow? Non-constant (address) operands of ADD/SUB are allowed; MUL checks (a + 1) * b.
u8 __fastcall LoptBoundOk(u16 ty, u32 op, TUPLE* a, TUPLE* b, GLOOP* loop)
{
    TUPLE* x = TupCopy(LoptCalcRegionConstantValue(a, loop));
    TUPLE* y = TupCopy(LoptCalcRegionConstantValue(b, loop));
    i64 n;

    if (!TyCompatible(ty, x->u.h.type) || !TyCompatible(ty, y->u.h.type))
        goto bad;
    if (op == OPADD) {
        if ((x->u.h.kind != TK_ICONST && x->u.h.kind != TK_DATAADDR)
            || (y->u.h.kind != TK_ICONST && y->u.h.kind != TK_DATAADDR))
            goto bad;
        if (x->u.h.kind == TK_ICONST && y->u.h.kind == TK_ICONST
            && OvAddOverflowed(x->u.icon.value, y->u.icon.value, ty))
            goto bad;
    } else if (op == OPSUB) {
        if ((x->u.h.kind != TK_ICONST && x->u.h.kind != TK_DATAADDR)
            || (y->u.h.kind != TK_ICONST && y->u.h.kind != TK_DATAADDR))
            goto bad;
        if (x->u.h.kind == TK_ICONST && y->u.h.kind == TK_ICONST
            && OvSubtractOverflowed(x->u.icon.value, y->u.icon.value, ty))
            goto bad;
    } else if (op == OPMUL) {
        if (x->u.h.kind != TK_ICONST || y->u.h.kind != TK_ICONST)
            goto bad;
        if (TY_SIZE(ty) != 8) {
            if (OvAddOverflowed(x->u.icon.value, 1, ty))
                goto bad;
            if (OvMultiplyOverflowed(y->u.icon.value, x->u.icon.value + 1, ty))
                goto bad;
        } else if ((ty & 0xf000) == 0x2000) {
            n = x->u.icon.value + 1;
            if (n != 0 && (unsigned __int64)n * (unsigned __int64)y->u.icon.value / (unsigned __int64)n
                != (unsigned __int64)y->u.icon.value)
                goto bad;
        } else {
            n = x->u.icon.value + 1;
            if (n != 0 && n * y->u.icon.value / n != y->u.icon.value)
                goto bad;
        }
    }
    TupFree(x);
    TupFree(y);
    return 1;
bad:
    TupFree(x);
    TupFree(y);
    return 0;
}

// 0x10b40960: linear function test replacement: for each candidate whose value feeds the loop's branch, rewrite
// the compare (LoptLFTRCmp); the hash vars that queued on the SYM work list get their values computed in the
// landing pad, then the landing pad is cleaned up.
void __fastcall LoptLinearFunctionTestReplace(GLOOP* loop, FUNC* func)
{
    TUPLE* t;
    TUPLE* x;
    TUPLE* e1;
    TUPLE* e2;
    TUPLE* reg;
    TUPLE* b;
    SYM* s;
    HSH* h;
    u16 line;
    u16 ty;

    GoptLandingPad = loop->pad->end;
    for (t = loop->prePad->first->u.h.next; t; t = t->u.h.next)
        if (t->u.h.iflags & 1)
            break;
    line = t->u.ins.line;
    LoptCandidateList = 0;
    LoptScratchList = 0;
    LoptDeleteList = 0;
    LoptInitList = 0;
    LoptSymWorkListHead = (SYM*)-1;
    LoptSymWorkListTail = (SYM*)-1;
    if (!LoptFindCandidates(loop, 2))
        return;
    for (;;) {                                       // LoptGetCandidate inlined by LTCG
        GOPTLIST* cn;
        cn = LoptCandidateList;
        if (!cn) {
            t = 0;
        } else {
            t = (TUPLE*)cn->data;
            LoptCandidateList = cn->next;
            cn->next = GoptListNextAvail;
            GoptListNextAvail = cn;
        }
        if (!t)
            break;
        if (TupFindUseSym(t, P3_SYM(t->u.instr.dst), &x)->u.h.kind == TK_BRANCH) {
            P3_SET_LINE(t, func);
            LoptLFTRCmp(t, loop, func);
        }
    }
    for (s = LoptSymWorkListHead; s != (SYM*)-1; s = s->hshIndirNext) {
        if (line) {
            LineNumber = func->baseLine + line;
            LineOffset = line;
        }
        h = s->hsh;
        ty = h->ty;
        e1 = LoptGenExpression(ty, h->srcs, GoptLandingPad, 0);
        e2 = LoptGenExpression(ty, h->srcs->u.h.next, GoptLandingPad, 0);
        reg = TupMakeTmpReg(ty);                          // inlined by LTCG
        b = TupMakeBinary(LoptTranslateOpcode(h->opcode), ty, reg, e1, e2, TupInsertBefore, GoptLandingPad);
        P3_SYM(reg)->def = b;
        TupMakeUnary(OPASSIGN, ty, TupMakeSym(OPLOCAL, ty, s), b->u.instr.dst, TupInsertBefore, GoptLandingPad);
    }
    LoptOptimizeLandingPadPhase1(loop, func);
}

// 0x10b40c00: optimize the loop body with assignment rehashing, marking `t = iv +/- rc; iv = t` increment pairs
// (mark 4) so dead-store removal ignores them, then remove dead stores until no IV use is deleted.
void __fastcall LoptEliminateInductionVariables(GLOOP* loop, FUNC* func)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* next;
    TUPLE* end;
    TUPLE* s;

    if (!LoptInductionVariable->head)
        return;
    GoptDoCSE = 0;
    GoptDoRehashEditAssigns = 1;
    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
        GoptOptimizeBlock(b, func);
        end = b->end;
        for (t = b->first->u.h.next; t != end; t = next) {
            next = t->u.h.next;
            if ((t->u.h.opcode == OPADD || t->u.h.opcode == OPSUB) && P3_SYMREF(s = t->u.instr.src)
                && SbvTestBitCInl(LoptInductionVariable, P3_SYM(s)->key) && LoptIsRegionConstant(s->u.h.next)
                && next->u.h.opcode == OPASSIGN && !TupCmpLeafs(t->u.instr.dst, next->u.instr.src)
                && !TupCmpLeafs(next->u.instr.dst, t->u.instr.src)) {
                TUP_GMARK(t) = 4;
                TUP_GMARK(t->u.h.next) = 4;
                next = t->u.h.next->u.h.next;
                continue;
            }
            if (TUP_GMARK(t) == 4)
                TUP_GMARK(t) = 0;
        }
    }
    GoptDoRehashEditAssigns = 0;
    do {
        BLOCK* last;
        BLOCK* next;
        GREDGE* e;
        int n;
        GoptDeletedInductionVariableUse = 0;
        last = loop->bottom;
        if (!last)
            last = loop->tail;
        next = (BLOCK*)last->n.next;
        for (e = last->n.succs; e; e = e->next_succ)
            if ((BLOCK*)e->dst == next)
                break;
        if (e) {
            n = 0;
            for (e = last->n.succs; e; e = e->next_succ)
                n++;
            if (n == 1) {
                n = 0;
                for (e = next->n.preds; e; e = e->next_pred)
                    n++;
                if (n == 1)
                    last = next;
            }
        }
        GoptIgnoreIncrements = 1;
        GdfRemoveDeadStores(loop->pad, last);
        GoptIgnoreIncrements = 0;
    } while (GoptDeletedInductionVariableUse);
}

// 0x10b40dd0: for each inner loop with saved subsume info, an IV `v = v + c` whose step equals the inner loop's
// trip count times the saved step is replaced by the saved increment's destination (its own increment deleted).
void __fastcall LoptSubsumeInductionVariables(GLOOP* loop, FUNC* func)
{
    GLOOP* l;
    TUPLE* t;
    TUPLE* dst;
    TUPLE* info;
    TUPLE* asg;
    TUPLE* inc;
    TUPLE* c;
    TUPLE* rc;
    TUPLE* k;
    GOPTLIST* n;
    GOPTLIST* defs;
    SYM* sym;
    i64 prod;

    for (l = loop->child; l; l = l->next) {
        if (!l->subsume)
            continue;
        LoptCandidateList = 0;
        LoptScratchList = 0;
        LoptDeleteList = 0;
        LoptInitList = 0;
        LoptSymWorkListHead = (SYM*)-1;
        LoptSymWorkListTail = (SYM*)-1;
        LoptFindCandidates(l, 5);
        while ((t = LoptGetCandidate()) != 0) {     // inlined by LTCG
            dst = t->u.instr.dst;
            for (n = l->subsume; n; n = n->next) {
                info = (TUPLE*)n->data;
                if (!TupCmpLeafs(dst, info->u.instr.src))
                    break;
            }
            if (!n)
                info = 0;
            sym = P3_SYM(t->u.instr.src);
            defs = SYMX(sym)->defs;
            if (defs->next)
                continue;
            asg = (TUPLE*)defs->data;
            if (asg->u.h.opcode != OPASSIGN)
                continue;
            inc = asg->u.ins.prev;
            if (inc->u.h.opcode != OPADD && inc->u.h.opcode != OPSUB)
                continue;
            if (TupCmpLeafs(inc->u.instr.dst, asg->u.instr.src) || TupCmpLeafs(asg->u.instr.dst, inc->u.instr.src))
                continue;
            if (info->u.h.opcode != inc->u.h.opcode)
                continue;
            c = info->u.instr.src->u.h.next;
            rc = LoptGetRegionConstantValue(inc->u.instr.src->u.h.next, loop);
            if (c->u.h.kind != TK_ICONST || rc->u.h.kind != TK_ICONST)
                continue;
            k = l->count;
            prod = k->u.icon.value * c->u.icon.value;
            if (k->u.h.kind != TK_ICONST || prod != rc->u.icon.value)
                continue;
            asg = inc->u.h.next;
            TupReplaceSrc(asg, asg->u.instr.src, dst);
            GoptRemoveUse(sym, inc);
            inc->u.ins.prev->u.h.next = inc->u.h.next;
            inc->u.h.next->u.ins.prev = inc->u.ins.prev;
            TupFree(inc);
            GoptRehashLexicalHelper(asg, 0, 0, 0, 0);
        }
    }
}

// 0x10b40fe0: for a counted loop, save copies of the IV increments (`iv +/- rc`, made by the loop optimizer and
// dominating the count compare) whose IVs are assigned in the landing pad, for LoptSubsumeInductionVariables.
void __fastcall LoptSaveSubsumeInductionVariableInfo(GLOOP* loop)
{
    BLOCK* pad;
    TUPLE* t;
    TUPLE* d;
    TUPLE* inc;
    TUPLE* c;
    TUPLE* rc;
    SYM* s;
    GOPTLIST* defs;
    GOPTLIST* n;

    if (!loop->count)
        return;
    pad = loop->pad;
    for (t = pad->first->u.h.next; t != pad->end; t = t->u.h.next) {
        if (t->u.h.opcode != OPASSIGN || !P3_SYMREF(d = t->u.instr.dst))
            continue;
        s = P3_SYM(d);
        if (!SbvTestBit(LoptInductionVariable, s->key))
            continue;
        defs = SYMX(s)->defs;
        if (!defs || defs->next || TUP_GMARK((TUPLE*)defs->data) != 4)
            continue;
        inc = ((TUPLE*)defs->data)->u.ins.prev;
        if (TUP_GMARK(inc) != 4 || (inc->u.h.opcode != OPADD && inc->u.h.opcode != OPSUB)
            || !GoptInstrDominates(inc, loop->countCmp))
            continue;
        n = (GOPTLIST*)getmem(0xb, 8);
        c = TupCopy(inc);
        rc = LoptGetRegionConstantValue(c->u.instr.src->u.h.next, loop);
        if (rc != c->u.instr.src->u.h.next)
            TupReplaceSrc(c, c->u.instr.src->u.h.next, rc);
        n->data = c;
        n->next = loop->subsume;
        loop->subsume = n;
    }
}

// 0x10b410e0: forward `tmp = v; x = tmp` (tmp a single-def temp of kind 3, no side effects) to `x = v`.
void __fastcall LoptSimpleCopyPropagate(GLOOP* loop)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* d;
    TUPLE* n;

    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.opcode == OPASSIGN && P3_SYMREF(d = t->u.instr.dst) && P3_SYM(d)->kind == 3
                && P3_SYMREF(t->u.instr.src) && P3_SYM(t->u.instr.src)->def == 0
                && (n = t->u.h.next)->u.h.opcode == OPASSIGN && !TupCmpLeafs(d, n->u.instr.src)
                && !TupQuerySideEffectHelper(t->u.instr.src, 1) && !TupQuerySideEffectHelper(n->u.instr.src, 1)) {
                TupReplaceSrc(n, n->u.instr.src, t->u.instr.src);
                HshEnterAssign(n, 1);
            }
        }
    }
}

// 0x10b411c0: add (set) or remove (!set) the landing-pad assignments LoptInitAssign to / from the available-out
// sets of every nested loop's back-edge sources.
void __fastcall LoptNestedInit(GLOOP* loop, int set)
{
    GREDGE* e;

    for (; loop; loop = loop->next) {
        LoptNestedInit(loop->child, set);
        for (e = loop->head->n.preds; e; e = e->next_pred) {
            if ((GLOOP*)((BLOCK*)e->src)->loop == loop) {
                if (set)
                    SbvOr(LoptInitAssign, BLK_AVAILOUT((BLOCK*)e->src));
                else
                    SbvMinus(LoptInitAssign, BLK_AVAILOUT((BLOCK*)e->src));
            }
        }
    }
}

// 0x10b41230: run the global block optimizer over the loop (from the landing pad when flags & 1), with the
// landing-pad assignments made available around the back edges; flags & 4 = CSE against what is available out
// of the block before. Afterwards IV assignments recorded as hash vars mark those vars equivalent IVs.
void __fastcall LoptOptimizeBlocks(GLOOP* loop, FUNC* func, int flags)
{
    BLOCK* start = (flags & 1) ? loop->pad : loop->head;
    BLOCK* last = LoptGetLastBlock(loop);
    BLOCK* stop;
    BLOCK* b;
    GREDGE* e;
    TUPLE* t;

    if (LoptInitAssign->head) {
        for (e = loop->head->n.preds; e; e = e->next_pred)
            SbvOr(LoptInitAssign, BLK_AVAILOUT((BLOCK*)e->src));
        LoptNestedInit(loop->child, 1);
    }
    flags &= 4;
    if (flags) {
        SbvAnd(HshAssigns, BLK_AVAILOUT((BLOCK*)start->n.prev));
        GoptDoCSE = 1;
    } else
        GoptDoRehashEditAssigns = 1;
    stop = (BLOCK*)last->n.next;
    for (b = start; b != stop; b = (BLOCK*)b->n.next) {
        GoptLoopUpdateLiveOut = (GLOOP*)last->loop != loop && b == last;
        GoptOptimizeBlock(b, func);
        GoptLoopUpdateLiveOut = 0;
    }
    if (flags)
        GoptDoCSE = 0;
    else
        GoptDoRehashEditAssigns = 0;
    stop = (BLOCK*)last->n.next;
    for (b = start; b != stop; b = (BLOCK*)b->n.next)
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
            if (t->u.h.opcode == OPASSIGN && P3_HSHSYM(t) && P3_SYMREF(t->u.instr.dst)
                && SbvTestBitInl(LoptInductionVariable, P3_SYM(t->u.instr.dst)->key))
                SbvSetBitInl(P3_HSHSYM(t)->key, LoptEquivInductionVariables);
    if (LoptInitAssign->head) {
        for (e = loop->head->n.preds; e; e = e->next_pred)
            SbvMinus(LoptInitAssign, BLK_AVAILOUT((BLOCK*)e->src));
        LoptNestedInit(loop->child, 0);
    }
}

// 0x10b414a0: the loop's last block: bottom (or tail), or the block lexically after it when that is its only
// successor and has no other predecessor.
BLOCK* __fastcall LoptGetLastBlock(GLOOP* loop)
{
    BLOCK* b = loop->bottom;
    BLOCK* next;
    GREDGE* e;
    int n;

    if (!b)
        b = loop->tail;
    next = (BLOCK*)b->n.next;
    for (e = b->n.succs; e; e = e->next_succ)
        if ((BLOCK*)e->dst == next)
            break;
    if (!e)
        return b;
    n = 0;
    for (e = b->n.succs; e; e = e->next_succ)
        n++;
    if (n == 1) {
        n = 0;
        for (e = next->n.preds; e; e = e->next_pred)
            n++;
        if (n == 1)
            b = next;
    }
    return b;
}

// 0x10b41500: rebuild the def / use lists (SYM +0x58 / +0x5c) of every induction variable from the loop body,
// skipping instructions marked 1, 2 or 0x12.
__forceinline static SYM* LCDU_SymKeyToSymInl(u32 key)
{
    return BESymTab->keyMap[key >> 5]->slot[key & 31].base;
}
__forceinline static unsigned LCDU_SbvNextExInl(SBVITER* it)
{
    unsigned lo, add;
    unsigned long i;
    unsigned r;
    if (it->bits == 0) {
        if (!it->node || !(it->node = it->node->next))
            return (unsigned)-1;
        it->bits = it->node->bits;
    }
    lo = (unsigned)it->bits;
    add = 0;
    if (lo == 0) {
        add = 32;
        lo = (unsigned)(it->bits >> 32);
    }
    if (!_BitScanForward(&i, lo))
        return (unsigned)-1;
    r = it->node->base + i + add;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
void __fastcall LoptCalcDefUse(GLOOP* loop)
{
    SBVITER it;
    unsigned k;
    SYM* s;
    BLOCK* b;
    TUPLE* t;
    TUPLE* o;
    u8 m;

    if (!LoptInductionVariable->head)
        return;
    // SbvNextEx and SymKeyToSym inlined by LTCG
    for (k = SbvNextEx(LoptInductionVariable, &it); k != (unsigned)-1; k = LCDU_SbvNextExInl(&it)) {
        s = LCDU_SymKeyToSymInl(k);
        SYMX(s)->uses = 0;
        SYMX(s)->defs = 0;
    }
    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;
            m = TUP_GMARK(t);
            if (m != 0 && (m <= 2 || m == 0x12))
                continue;
            for (o = t->u.instr.src; o; o = o->u.h.next)
                if (P3_SYMREF(o) && SbvTestBitCInl(LoptInductionVariable, P3_SYM(o)->key))
                    GOPT_LIST_PUSH(SYMX(P3_SYM(o))->uses, t);
            for (o = t->u.instr.dst; o; o = o->u.h.next)
                if (P3_SYMREF(o) && SbvTestBitCInl(LoptInductionVariable, P3_SYM(o)->key))
                    GOPT_LIST_PUSH(SYMX(P3_SYM(o))->defs, t);
        }
    }
}

// 0x10b417c0: empty the calc buffer (scratch stream between LoptCalcBufferHead and LoptCalcBufferTail).
void __fastcall LoptCalcClear(void)
{
    TUPLE* t = LoptCalcBufferHead;
    TUPLE* next;

    while (t) {
        next = t->u.h.next;
        if (t->u.h.kind != TK_BLOCK) {
            t->u.ins.prev->u.h.next = next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
        }
        t = next;
    }
}

// 0x10b41800: empty the scratch buffer.
__declspec(noinline) void __fastcall LoptScratchClear(void)
{
    TUPLE* t = LoptScratchBufferHead;
    TUPLE* next;

    while (t) {
        next = t->u.h.next;
        if (t->u.h.kind != TK_BLOCK) {
            t->u.ins.prev->u.h.next = next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
        }
        t = next;
    }
}

// 0x10b41840: a loop-invariant difference as a region constant: `x = rc` gives rc; `x = a - b` of region
// constants becomes a hashed `a + (-b)` (or `a - b`) moved to the landing pad, its new destination returned.
TUPLE* __fastcall LoptDiffToConst(TUPLE* t)
{
    TUPLE* s;
    TUPLE* b;
    TUPLE* d;
    SYM* old;
    u32 op;
    i64 neg;

    if (t->u.h.opcode == OPASSIGN) {
        s = t->u.instr.src;
        if (LoptIsRegionConstant(s))
            return s;
    } else if (t->u.h.opcode == OPSUB) {
        s = t->u.instr.src;
        if (LoptIsRegionConstant(s)) {
            b = s->u.h.next;
            if (LoptIsRegionConstant(b)) {
                if (b->u.h.kind == TK_ICONST) {
                    t->u.h.opcode = OPADD;
                    b = s->u.h.next;
                    neg = -b->u.icon.value;
                    b->u.icon.value = TupFixIval(neg, t->u.h.type);
                    op = OPADD;
                } else
                    op = OPSUB;
                old = P3_SYM(t->u.instr.dst);
                SymFree(old);
                d = TupReplaceDst(t, t->u.instr.dst,
                                  TupMakeHshSym(op, t->u.h.type, t->u.instr.src, t->u.instr.src->u.h.next));
                TupUnlink(t);
                TupInsertBefore(t, GoptLandingPad);     // inlined by LTCG
                SYMX(P3_SYM(d))->gflags |= 6;
                SbvSetBit(P3_SYM(d)->key, LoptRegionConstant);
                SbvSetBit(P3_SYM(d)->key, GoptLoopLandingPadAvailOut);
                return d;
            }
        }
    }
    return 0;
}

// 0x10b41950: the trip count of `for (v = init; v cc limit; v += step)` as a tuple (0 = unknown or unsafe),
// computed in the calc buffer: address operands of one base become offsets; when both bounds are constant the
// first test is folded (dom = the increment dominates the test); a test that could wrap is rewritten against
// the type's limit; down-counting loops are turned around. The result is checked by recomputing with the
// count (NE) or the limit it implies (LoptCountLimitCalculator). LTCG: init in ecx, branch in eax, loop unused.
TUPLE* __fastcall LoptCalcLoopLength(GLOOP* loop, TUPLE* init, TUPLE* limit, TUPLE* step, u8 dom, TUPLE* branch)
{
    u16 stepTy = step->u.h.type;
    u8 cc = (u8)(branch->u.h.type & 0xf);
    u8 sgn = (u8)(~(branch->u.h.iflags >> 7) & 1);
    u8 swapped = 0;
    u8 wraps = 0;
    u8 bothConst;
    u8 upward;
    u16 ty;
    TUPLE* a;
    TUPLE* b;
    TUPLE* tmp;
    TUPLE* f1;
    TUPLE* f2;
    TUPLE* f3;
    TUPLE* r;
    TUPLE* next;
    TUPLE* v;
    i64 lim;
    i64 stepVal;
    u8 k;

    ty = type_aryth(type_aryth(init->u.h.type, limit->u.h.type), stepTy);
    if (init->u.h.kind == TK_DATAADDR && limit->u.h.kind == TK_DATAADDR
        && P3_SYM(init)->base == P3_SYM(limit)->base) {
        a = TupMakeIntConst(init->u.h.type, P3_SYM(init)->offset);
        if ((ty & 0xf000) == 0x2000 && (a->u.icon.value <= a->u.icon.value) != (step->u.icon.value >= 0)) {
            TupFree(a);
            return 0;
        }
    } else
        a = TupCopy(init);
    if (limit->u.h.kind == TK_DATAADDR && init->u.h.kind == TK_DATAADDR
        && P3_SYM(init)->base == P3_SYM(limit)->base)
        b = TupMakeIntConst(limit->u.h.type, P3_SYM(limit)->offset);
    else
        b = TupCopy(limit);
    bothConst = a->u.h.kind == TK_ICONST && b->u.h.kind == TK_ICONST;
    LoptCalcClear();
    if (dom || bothConst) {
        if (!dom)
            a->u.icon.value = TupFixIval(step->u.icon.value + a->u.icon.value, ty);
        // the first test: when it fails the body runs once
        r = LoptFoldCmp(TupCopy(a), TupCopy(b), cc);
        if (r) {
            if (r->u.icon.value == 0) {
                TupFree(b);
                b = TupCopy(a);
                cc = CC_NE;
                dom = 1;
            }
            TupFree(r);
        }
    }
    k = (cc == CC_LT || cc == CC_GE) ? CC_LE : CC_LT;
    f1 = LoptFoldCmp(TupCopy(b), TupCopy(a), k);
    if ((ty & 0xf000) == 0x1000)
        f2 = LoptFoldCmp(TupCopy(step), TupMakeIntConst(ty, 0), CC_LT);
    else
        f2 = LoptFoldCmp(TupCopy(step), TupMakeIntConst(ty, TyMaxInt((u16)((ty & 0xfff) | 0x1000))), CC_GT);
    if (f1 && f2)
        f3 = LoptFoldCmp(TupCopy(f1), TupCopy(f2), CC_NE);
    else
        f3 = 0;
    upward = 0;
    switch (cc) {
    case CC_NE:
        upward = 1;
        break;
    case CC_LT:
        upward = 1;
        goto up;
    case CC_LE:
        if (b->u.h.kind == TK_ICONST && b->u.icon.value == TyMaxInt(stepTy))
            goto none;
    up:
        if (bothConst) {
            if (f3->u.icon.value == 1) {
                lim = TyMinInt(stepTy);
                r = LoptFoldCmp(TupMakeIntConst(ty, TupFixIval(b->u.icon.value - lim, ty)), TupCopy(step), cc);
                if (r->u.icon.value == 1)
                    wraps = 1;
                TupFree(r);
                b->u.icon.value = lim;
                cc = CC_GE;
                upward = 0;
            }
        } else if (step->u.icon.value <= 0)
            goto none;
        break;
    case CC_GT:
        upward = 1;
        goto down;
    case CC_GE:
        if (b->u.h.kind == TK_ICONST && b->u.icon.value == TyMinInt(stepTy))
            goto none;
    down:
        if (bothConst) {
            if (f3->u.icon.value == 1) {
                lim = TyMaxInt(stepTy);
                r = LoptFoldCmp(TupMakeIntConst(ty, TupFixIval(lim - b->u.icon.value, ty)), TupCopy(step), cc);
                if (r->u.icon.value == 1)
                    wraps = 1;
                TupFree(r);
                b->u.icon.value = lim;
                cc = CC_LE;
                upward = 0;
            }
        } else if (step->u.icon.value >= 0)
            goto none;
        break;
    default:
        goto none;
    }
    if (f2) {
        if (f2->u.h.kind == TK_ICONST && (int)f2->u.icon.value == 1) {
            // counting down: negate the step and swap the bounds
            step->u.icon.value = TupFixIval(-step->u.icon.value, ty);
            tmp = a;
            a = b;
            b = tmp;
            cc = TupCCReverse[cc];
            swapped = 1;
        }
        TupFree(f2);
    }
    if (f1)
        TupFree(f1);
    stepVal = step->u.icon.value;
    TupChangeLeafType(a, ty);
    TupChangeLeafType(b, ty);
    TupChangeLeafType(step, ty);
    r = LoptCountCalculator(TupCopy(a), TupCopy(b), TupCopy(step), 0, ty, upward, dom, bothConst, sgn);
    next = r->u.h.next;
    if (r->u.h.opcode == OPASSIGN && (r->u.instr.src->u.h.kind == TK_SYM || r->u.instr.src->u.h.kind == TK_DATAADDR
                                      || r->u.instr.src->u.h.kind == TK_ICONST))
        v = TupCopy(r->u.instr.src);
    else {
        for (tmp = LoptCalcBufferHead->u.h.next; tmp != LoptCalcBufferTail; tmp = tmp->u.h.next)
            if (tmp->u.h.opcode != OPASSIGN)
                GoptRehashLexicalHelper(tmp, 1, 0, 0, 0);
        tmp = next->u.ins.prev;
        tmp->u.ins.prev->u.h.next = tmp->u.h.next;
        tmp->u.h.next->u.ins.prev = tmp->u.ins.prev;
        TupFree(tmp);
        v = TupCopy(next->u.ins.prev->u.instr.dst);
    }
    if (v->u.h.kind == TK_ICONST && !f3)
        goto fail;
    if (sgn) {
        if (v->u.h.kind != TK_ICONST || v->u.icon.value == 0)
            goto fail;
        goto check;
    }
    if (v->u.h.kind == TK_ICONST) {
check:
        if ((v->u.icon.value == 1 && sgn) || v->u.icon.value == 0)
            goto done;
    }
    if (cc == CC_NE && stepVal != 1) {
        if (v->u.h.kind != TK_ICONST)
            goto fail;
        // recompute with the count as an offset: must reproduce it
        r = LoptCountCalculator(a, b, step, TupMakeIntConst(ty, 1 - step->u.icon.value), ty, upward, dom, bothConst,
                                sgn);
        if (r->u.instr.src->u.icon.value == v->u.icon.value)
            goto done;
    } else {
        if (wraps || (stepVal == 1 && upward) || v->u.h.kind != TK_ICONST || b->u.h.kind == TK_DATAADDR)
            goto done;
        if (swapped) {
            step->u.icon.value = TupFixIval(-step->u.icon.value, ty);
            tmp = b;
            b = a;
            a = tmp;
            cc = TupCCReverse[cc];
        }
        // the limit the count implies must still satisfy the test
        r = LoptCountLimitCalculator(TupCopy(b), TupCopy(step), TupMakeIntConst(ty, v->u.icon.value + 1), ty, upward,
                                     dom, bothConst, swapped);
        if (r->u.h.opcode == OPASSIGN && r->u.instr.src->u.h.kind == TK_ICONST) {
            r = LoptFoldCmp(TupCopy(b), TupCopy(r->u.instr.src), cc);
            if (r->u.icon.value == 1)
                goto done;
        }
    }
fail:
    TupFree(v);
none:
    v = 0;
done:
    LoptCalcClear();
    if (f3)
        TupFree(f3);
    return v;
}

// 0x10b421d0: build the trip count `(b - a [- 1] [+ step] [+ extra]) / step [+ 1]` in the calc buffer (unsigned
// when ty is signed; the quotient widened to unsigned int), replicate it as a pure tree and simplify; returns the
// buffer's last tuple. LTCG: ty in eax.
TUPLE* __fastcall LoptCountCalculator(TUPLE* a, TUPLE* b, TUPLE* step, TUPLE* extra, u16 ty, u8 upward, u8 dom,
                                      u8 bothConst, u8 sgn)
{
    TUPLE* where;
    TUPLE* reg;
    TUPLE* cur;
    TUPLE* r;
    TUPLE* first;
    TUPLE* last;
    TUPLE* t;
    TUPLE* next;
    TUPLE* leaf;
    TUPLE* d;
    u8 simple;

    LoptCalcClear();
    where = LoptCalcBufferTail;
    simple = !sgn && !upward && !dom && !bothConst && !extra && a->u.h.kind == TK_ICONST;
    reg = TupMakeTmpReg(ty);                                  // inlined by LTCG
    cur = TupMakeBinary(OPSUB, ty, reg, b, a, TupInsertBefore, where);
    P3_SYM(reg)->def = cur;
    if (upward)
        cur = TupMakeTmpBinary(OPSUB, ty, cur->u.instr.dst, TupMakeIntConst(ty, 1), TupInsertBefore, where);
    if (dom || bothConst)
        cur = TupMakeTmpBinary(OPADD, ty, cur->u.instr.dst, step, TupInsertBefore, where);
    if (extra)
        cur = TupMakeTmpBinary(OPADD, ty, cur->u.instr.dst, extra, TupInsertBefore, where);
    r = cur->u.instr.dst;
    if ((ty & 0xf000) == 0x1000) {
        ty = (u16)((ty & 0xfff) | 0x2000);
        RdrAddCvts(&r, ty, &cur);
    }
    if (simple) {
        cur = TupMakeTmpBinary(OPADD, ty, r, step, TupInsertBefore, where);
        r = cur->u.instr.dst;
    }
    reg = TupMakeTmpReg(ty);                                  // inlined by LTCG
    cur = TupMakeBinary(0x2ad, ty, reg, r, step, TupInsertBefore, where);
    P3_SYM(reg)->def = cur;
    r = cur->u.instr.dst;
    if (!simple && !sgn) {
        cur = TupMakeTmpBinary(OPADD, ty, r, TupMakeIntConst(ty, 1), TupInsertBefore, where);
        r = cur->u.instr.dst;
    }
    if (ty != 0x2004) {
        if (TY_SIZE(ty) > 4 && ((1 << TY_CLASS(ty)) & 0x1e)) {
            u16 nt = (u16)((ty & 0xfff) | 0x2000);
            if (ty != nt)
                RdrAddCvts(&r, nt, &cur);
        } else
            RdrAddCvts(&r, 0x2004, &cur);
    }
    if (sgn)
        cur = TupMakeTmpBinary(OPADD, 0x2004, r, TupMakeIntConst(0x2004, 1), TupInsertBefore, where);
    SduReplicatePureTree(P3_SYM(cur->u.instr.dst), &first, &last);
    LoptCalcClear();
    for (t = first; t; t = next) {
        next = t->u.h.next;
        TupInsertBefore(t, where);                            // inlined by LTCG
    }
    cur = where->u.ins.prev;
    d = cur->u.instr.dst;
    leaf = TupMakeSym(OPLOCAL, d->u.h.type, P3_SYM(d));       // inlined by LTCG
    P3_SYM(leaf)->def = 0;
    TupReplaceDst(cur, cur->u.instr.dst, leaf);
    OptInstrExpr(cur);
    return where->u.ins.prev;
}

// 0x10b425a0: the bound the loop reaches after n iterations, `b + (n - 1) * step - step [+/- 1] [+ step]`, in the
// calc buffer, replicated and simplified; returns the buffer's last tuple. LTCG: ty in eax.
TUPLE* __fastcall LoptCountLimitCalculator(TUPLE* b, TUPLE* step, TUPLE* n, u16 ty, u8 upward, u8 dom, u8 bothConst,
                                           u8 swapped)
{
    TUPLE* where;
    TUPLE* one;
    TUPLE* reg;
    TUPLE* x;
    TUPLE* cur;
    TUPLE* c;
    TUPLE* first;
    TUPLE* last;
    TUPLE* t;
    TUPLE* next;
    TUPLE* leaf;
    TUPLE* d;
    SYM* tmpSym;
    i64 oneVal;

    LoptCalcClear();
    where = LoptCalcBufferTail;
    TupChangeLeafType(n, ty);
    one = TupAlloc(TK_ICONST);
    one->u.h.opcode = OPICONST;
    one->u.h.type = ty;
    one->u.icon.value = oneVal = TupFixIval(1, ty);
    tmpSym = SymMakeTmpReg(ty);                                 // inlined TupMakeTmpReg
    reg = TupAlloc(TK_REG);
    reg->u.h.opcode = OPREG;
    reg->u.h.type = ty;
    reg->u.reg.sym = tmpSym;
    reg->u.reg.reg = tmpSym;
    cur = TupMakeBinary(OPSUB, ty, reg, n, one, TupInsertBefore, where);
    P3_SYM(reg)->def = cur;
    x = cur->u.instr.dst;
    tmpSym = SymMakeTmpReg(ty);
    reg = TupAlloc(TK_REG);
    reg->u.h.opcode = OPREG;
    reg->u.h.type = ty;
    reg->u.reg.sym = tmpSym;
    reg->u.reg.reg = tmpSym;
    cur = TupMakeBinary(OPMUL, ty, reg, x, step, TupInsertBefore, where);
    P3_SYM(reg)->def = cur;
    x = cur->u.instr.dst;
    tmpSym = SymMakeTmpReg(ty);
    reg = TupAlloc(TK_REG);
    reg->u.h.opcode = OPREG;
    reg->u.h.type = ty;
    reg->u.reg.sym = tmpSym;
    reg->u.reg.reg = tmpSym;
    cur = TupMakeBinary(OPADD, ty, reg, x, b, TupInsertBefore, where);
    P3_SYM(reg)->def = cur;
    b = cur->u.instr.dst;
    tmpSym = SymMakeTmpReg(ty);
    reg = TupAlloc(TK_REG);
    reg->u.h.opcode = OPREG;
    reg->u.h.type = ty;
    reg->u.reg.sym = tmpSym;
    reg->u.reg.reg = tmpSym;
    cur = TupMakeBinary(OPSUB, ty, reg, b, step, TupInsertBefore, where);
    P3_SYM(reg)->def = cur;
    if (upward) {
        c = TupAlloc(TK_ICONST);
        c->u.h.opcode = OPICONST;
        c->u.h.type = ty;
        c->u.icon.value = oneVal;
        cur = TupMakeTmpBinary(swapped ? OPSUB : OPADD, ty, cur->u.instr.dst, c, TupInsertBefore, where);
    }
    if (!dom && !bothConst)
        cur = TupMakeTmpBinary(OPADD, ty, cur->u.instr.dst, step, TupInsertBefore, where);
    SduReplicatePureTree(P3_SYM(cur->u.instr.dst), &first, &last);
    LoptCalcClear();
    for (t = first; t; t = next) {
        next = t->u.h.next;
        t->u.ins.prev = where->u.ins.prev;                     // inlined TupInsertBefore
        where->u.ins.prev = t;
        t->u.h.next = where;
        t->u.ins.prev->u.h.next = t;
    }
    cur = where->u.ins.prev;
    d = cur->u.instr.dst;
    leaf = TupSizeFreeList[0x20];                              // inlined TupMakeSym/TupAlloc
    if (leaf)
        TupSizeFreeList[0x20] = leaf->u.h.next;
    else if ((leaf = TupSizeFreeList[0x24]) != 0)
        TupSizeFreeList[0x24] = leaf->u.h.next;
    else {
        leaf = (TUPLE*)getmem(0, 0x20);
        leaf->u.h.kind = TK_SYM;
        goto haveLeaf;
    }
    memset(leaf, 0, 0x20);
    leaf->u.h.kind = TK_SYM;
haveLeaf:
    leaf->u.h.opcode = OPLOCAL;
    leaf->u.h.type = d->u.h.type;
    leaf->u.sym.u.sym = P3_SYM(d);
    P3_SYM(leaf)->def = 0;
    TupReplaceDst(cur, cur->u.instr.dst, leaf);
    OptInstrExpr(cur);
    return where->u.ins.prev;
}

// 0x10b42880: fold `x cc y` to a constant 0 / 1 in the calc buffer (compare, ?: 1 : 0, constant fold); returns a
// copy of the folded value, or 0 when it does not fold.
TUPLE* __fastcall LoptFoldCmp(TUPLE* x, TUPLE* y, u8 cc)
{
    TUPLE* c1;
    TUPLE* c0;
    TUPLE* where;
    TUPLE* cmp;
    TUPLE* t;

    LoptCalcClear();
    where = LoptCalcBufferTail;
    cmp = TupMakeTmpCompare(OPCMP, type_aryth(x->u.h.type, y->u.h.type), x, y, TupInsertBefore, where);
    // TupMakeIntConst inlined by LTCG at this site: TupAlloc stays a call
    c0 = TupAlloc(TK_ICONST);
    c0->u.h.opcode = OPICONST;
    c0->u.h.type = 0x1004;
    c0->u.icon.value = 0;
    c1 = TupAlloc(TK_ICONST);
    c1->u.h.opcode = OPICONST;
    c1->u.h.type = 0x1004;
    c1->u.icon.value = 1;
    TupMakeTmpQuestion(OPQUESTION, 0x1004, cmp->u.instr.dst, c1, c0, cc, TupInsertBefore, where);
    GoptConstantFold(cmp, 0, 0);
    t = LoptCalcBufferTail->u.ins.prev;
    if (t->u.h.opcode == OPASSIGN)
        return TupCopy(t->u.instr.src);
    return 0;
}

// 0x10b42940: `a op b` built and simplified in the calc buffer (pointer operands as unsigned ints of their size);
// a `c - &x` of a constant and an address becomes an address. Returns the buffer's last tuple.
TUPLE* __fastcall LoptCalcBinary(TUPLE* a, TUPLE* b, u32 op)
{
    TUPLE* where;
    TUPLE* t;
    TUPLE* s;
    TUPLE* first;
    TUPLE* last;
    TUPLE* next;
    SYM* sym;
    SYM* e;
    u16 ty;

    LoptCalcClear();
    where = LoptCalcBufferTail;
    a = TupCopy(a);
    b = TupCopy(b);
    if (P3_PTRCLASS(a->u.h.type)) {
        if (P3_PTRCLASS(b->u.h.type)) {
            ty = (u16)((a->u.h.type & 0xfff) | 0x2000);
            LoptChangeLeafType(a, ty);
            LoptChangeLeafType(b, ty);
        } else
            LoptChangeLeafType(a, b->u.h.type);
    } else
        LoptChangeLeafType(b, a->u.h.type);
    ty = a->u.h.type;
    t = TupMakeTmpBinary(op, ty, a, b, TupInsertBefore, where);
    SduReplicatePureTree(P3_SYM(t->u.instr.dst), &first, &last);
    LoptCalcClear();
    for (t = first; t; t = next) {
        next = t->u.h.next;
        TupInsertBefore(t, where);                            // inlined by LTCG
    }
    t = where->u.ins.prev;
    for (s = t->u.instr.src; s; s = s->u.h.next)
        LoptChangeLeafType(s, ty);
    // forget the definitions of the destination and of every overlapping member of its equivalence class
    sym = P3_SYM(t->u.instr.dst);
    e = sym->base;
    if (!e->equivNext)
        sym->def = 0;
    else
        for (; e; e = e->equivNext)
            if (e == sym || (e->offset < sym->size + sym->offset && sym->offset < e->size + e->offset))
                e->def = 0;
    OptInstrExpr(t);                                          // inlined by LTCG
    t = where->u.ins.prev;
    if (t->u.h.opcode == OPSUB && (s = t->u.instr.src)->u.h.kind == TK_ICONST && s->u.h.next->u.h.kind == TK_DATAADDR
        && P3_SYM(s->u.h.next)->offset >= (int)s->u.icon.value) {
        sym = SymMakeEquiv(P3_SYM(s->u.h.next)->base, 0x6000, 0, P3_SYM(s->u.h.next)->offset - (int)s->u.icon.value);
        TupRemoveSrc(t, t->u.instr.src);
        t->u.h.opcode = 0x293;
        P3_SYM(t->u.instr.src) = sym;
    }
    return t;
}

// 0x10b42b30: in a calc-buffer list, a conversion between non-class-5 types becomes an assignment when its source
// has no single def; else later uses of its destination read the source's definition directly. (LTCG
// const-propagated the list: always LoptCalcBufferHead.)
void __fastcall DisamRemoveConvert(TUPLE* list)
{
    TUPLE* t;
    TUPLE* next;
    TUPLE* d;
    TUPLE* s;
    TUPLE* def;
    TUPLE* u;
    TUPLE* o;
    TUPLE* onext;

    for (t = LoptCalcBufferHead; t; t = next) {
        next = t->u.h.next;
        if (t->u.h.opcode != OPCONVERT)
            continue;
        d = t->u.instr.dst;
        if ((d->u.h.type & 0xf000) == 0x5000)
            continue;
        s = t->u.instr.src;
        if ((s->u.h.type & 0xf000) == 0x5000)
            continue;
        if (!P3_SYMREF(s) || !(def = P3_SYM(s)->def)) {
            t->u.h.opcode = OPASSIGN;
            continue;
        }
        if (!P3_SYMREF(d) || !P3_SYM(d)->def)
            continue;
        for (u = t; u; u = u->u.h.next) {
            if (!(u->u.h.iflags & 1))
                continue;
            for (o = u->u.instr.src; o; o = onext) {
                onext = o->u.h.next;
                if (P3_SYMREF(o) && P3_SYM(o)->def && P3_SYM(o) == P3_SYM(d)) {
                    TupReplaceSrc(u, o, TupCopy(def->u.instr.dst));
                    TupUnlink(t);
                }
            }
        }
    }
}

// 0x10b42c50: `a - b` in the calc buffer for disambiguation: operands retyped to a's type (constants truncated to
// it), unrenamable IVs of the loop marked volatile while simplifying, conversions removed. Returns the last tuple.
TUPLE* __fastcall DisamCalcBinary(TUPLE* a, TUPLE* b, u32 op, GLOOP* loop)
{
    TUPLE* where;
    TUPLE* t;
    TUPLE* s;
    TUPLE* first;
    TUPLE* last;
    TUPLE* next;
    SYM* sym;
    SYM* e;
    u16 ty;
    int pass;
    int sh;

    LoptCalcClear();
    where = LoptCalcBufferTail;
    ty = a->u.h.type;
    a = TupCopy(a);
    b = TupCopy(b);
    LoptChangeLeafType(b, ty);
    t = TupMakeTmpBinary(op, ty, a, b, TupInsertBefore, where);
    SduReplicatePureTree(P3_SYM(t->u.instr.dst), &first, &last);
    LoptCalcClear();
    for (t = first; t; t = next) {
        next = t->u.h.next;
        TupInsertBefore(t, where);                            // inlined by LTCG
    }
    for (t = first; t != last; t = t->u.h.next) {
        for (s = t->u.instr.src; s; s = s->u.h.next)
            if (s->u.h.kind == TK_SYM && !P3_SYM(s)->def && LurIsUnrenamableIV(s, loop))
                s->u.leaf.lflags |= 0x40;
        // retype every operand, sources then destinations
        s = t->u.instr.src;
        pass = 0;
        for (;;) {
            if (!s) {
                if (pass++)
                    break;
                s = t->u.instr.dst;
                if (!s)
                    break;
            }
            if (s->u.h.kind == TK_ICONST) {
                sh = (8 - TY_SIZE(ty)) * 8;
                if ((ty & 0xf000) == 0x2000)
                    s->u.icon.value &= (i64)(0xffffffffffffffffui64 >> sh);
                else
                    s->u.icon.value = (s->u.icon.value << sh) >> sh;
                s->u.h.type = ty;
            } else if ((s->u.h.type & 0xf000) != 0x5000)
                s->u.h.type = ty;
            s = s->u.h.next;
        }
        if ((t->u.h.type & 0xf000) != 0x5000)
            t->u.h.type = ty;
    }
    t = where->u.ins.prev;
    sym = P3_SYM(t->u.instr.dst);
    e = sym->base;
    if (!e->equivNext)
        sym->def = 0;
    else
        for (; e; e = e->equivNext)
            if (e == sym || (e->offset < sym->size + sym->offset && sym->offset < e->size + e->offset))
                e->def = 0;
    DisamRemoveConvert(LoptCalcBufferHead);
    OptInstrExpr(t);                                        // inlined by LTCG
    t = where->u.ins.prev;
    if (t->u.h.opcode == OPSUB && (s = t->u.instr.src)->u.h.kind == TK_ICONST && s->u.h.next->u.h.kind == TK_DATAADDR
        && P3_SYM(s->u.h.next)->offset >= (int)s->u.icon.value) {
        sym = SymMakeEquiv(P3_SYM(s->u.h.next)->base, 0x6000, 0, P3_SYM(s->u.h.next)->offset - (int)s->u.icon.value);
        TupRemoveSrc(t, t->u.instr.src);
        t->u.h.opcode = 0x293;
        P3_SYM(t->u.instr.src) = sym;
    }
    for (first = LoptCalcBufferHead; first; first = first->u.h.next)
        if (first->u.h.iflags & 1)
            for (s = first->u.instr.src; s; s = s->u.h.next)
                if (s->u.h.kind == TK_SYM)
                    s->u.leaf.lflags &= ~0x40;
    return t;
}

/* ======== LoptReplaceInductionVariable .. LoptUpdateLoopAltered ======== */
/* NOINL: probe only. Every function here is out of line in c2.dll; in the probe their one caller would
 * otherwise absorb them, so the in-part callees are marked noinline and built with --internal. */

/* ---- P4: 0x10b42f50 .. 0x10b461b0 ---- */

// 0x10b42f50: rewrite every use of the old induction variable (oldDef's destination) in terms of the new one
// (newDef's destination): a use becomes `new` when the addend is 0, else `new + addend` (a hashed add made just
// before the use). The uses move to the new variable's use list; then the old variable's defs inside the loop are
// dropped, and oldDef itself if its value is not used in the landing pad. LTCG gave it a custom convention (newDef
// in ecx, loop / oldDef / addend / count on the stack, edx unused).
void __fastcall LoptReplaceInductionVariable(GLOOP* loop, TUPLE* newDef, TUPLE* oldDef, TUPLE* addend, int* count)
{
    TUPLE* newDst = newDef->u.instr.dst;
    SYM* oldSym = oldDef->u.instr.dst->u.reg.sym;
    SYM* newSym = newDst->u.reg.sym;
    TUPLE* use;
    TUPLE* src;
    TUPLE* def;

    if (newSym == oldSym)
        return;
    for (;;) {
        GOPT_LIST_POP(SYMX(oldSym)->uses, use, TUPLE*);
        if (!use)
            break;
        if (TUP_GMARK(use) == 4) {
            // a use made for the counted loop: just unlink and free it
            use->u.ins.prev->u.h.next = use->u.h.next;
            use->u.h.next->u.ins.prev = use->u.ins.prev;
            TupFree(use);
        } else if (addend->u.h.kind == TK_ICONST && addend->u.icon.value == 0) {
            while ((src = TupFindSrcSym(use, oldSym)) != 0) {
                TUPLE* leaf = TupCopy(newDst);
                LoptChangeLeafType(leaf, src->u.h.type);
                TupReplaceSrc(use, src, leaf);
                GoptRehashLexicalHelper(use, 0, 0, 0, 0);
                GOPT_LIST_PUSH(SYMX(newSym)->uses, use);
                (*count)++;
                if (use->u.h.opcode == 0x28a)
                    GoptRehashLexicalHelper(TupFindUseSym(use, use->u.instr.dst->u.reg.sym, 0), 0, 0, 0, 0);
            }
        } else {
            while ((src = TupFindSrcSym(use, oldSym)) != 0) {
                TY ty = src->u.h.type;
                TUPLE* a = TupCopy(newDst);
                TUPLE* b;
                LoptChangeLeafType(a, ty);
                b = TupCopy(addend);
                LoptChangeLeafType(b, ty);
                // TupMakeHshBinary is inlined here (hash lookup, hash var, OPLOCAL leaf, TupMakeBinary)
                def = TupMakeHshBinary(OPADD, ty, a, b, TupInsertBefore, use);
                SbvSetBitInl(def->u.instr.dst->u.reg.sym->key, LoptInductionVariable);
                def->u.ins.line = use->u.ins.line;
                TupReplaceSrc(use, src, def->u.instr.dst);
                GoptRehashLexicalHelper(use, 0, 0, 0, 0);
                GOPT_LIST_PUSH(SYMX(newSym)->uses, def);
                (*count)++;
                if (use->u.h.opcode == 0x28a)
                    GoptRehashLexicalHelper(TupFindUseSym(use, use->u.instr.dst->u.reg.sym, 0), 0, 0, 0, 0);
            }
        }
    }
    for (;;) {
        GOPT_LIST_POP(SYMX(oldSym)->defs, def, TUPLE*);
        if (!def)
            break;
        def->u.ins.prev->u.h.next = def->u.h.next;
        def->u.h.next->u.ins.prev = def->u.ins.prev;
        TupFree(def);
    }
    if (oldSym->def && (SYMX(oldSym)->gflags & 1)
        && !ItfUseInRange(loop->pad->first, loop->pad->end, oldDef->u.instr.dst))
        TupRemove(oldDef);
}

// 0x10b434d0: would turning `move` (a store to dstMem, reading srcMem; srcMem 0 for a fill) into one block move
// before the loop change what the rest of the loop body sees? Returns 1 on interference; sets *partial when the
// move's own load partially overlaps its store. Pointer-value sensitivity is off except for that one check.
NOINL u8 __fastcall LoptCheckBlockMoveInitInterf(TUPLE* srcMem, TUPLE* dstMem, TUPLE* move, GLOOP* loop, u8* partial)
{
    u8 saved = PtrValueSensitivity;
    BLOCK* b;
    BLOCK* stop;
    TUPLE* t;
    TUPLE* end;
    TUPLE* o;

    PtrValueSensitivity = 0;
    if (!move) {
        stop = (BLOCK*)loop->tail->n.next;
        for (b = loop->head; b != stop; b = (BLOCK*)b->n.next) {
            end = b->end;
            for (t = b->first->u.h.next; t != end; t = t->u.h.next) {
                if (!(t->u.h.iflags & 1))
                    continue;
                for (o = t->u.instr.src; o; o = o->u.h.next)
                    if (ItfPartialInterf(dstMem, o)) {
                        PtrValueSensitivity = saved;
                        return 1;
                    }
                if (t != move)
                    for (o = t->u.instr.dst; o; o = o->u.h.next)
                        if (ItfPartialInterf(dstMem, o)) {
                            PtrValueSensitivity = saved;
                            return 1;
                        }
            }
        }
    } else {
        stop = (BLOCK*)loop->tail->n.next;
        for (b = loop->head; b != stop; b = (BLOCK*)b->n.next) {
            end = b->end;
            for (t = b->first->u.h.next; t != end; t = t->u.h.next) {
                if (!(t->u.h.iflags & 1))
                    continue;
                for (o = t->u.instr.src; o; o = o->u.h.next) {
                    if (o == srcMem && o->u.h.kind == TK_INDIR) {
                        // the move's own load: only an overlap with full pointer sensitivity counts
                        if (ItfPartialInterf(dstMem, o))
                            *partial = 1;
                        PtrValueSensitivity = saved;
                        if (ItfPartialInterf(dstMem, o)) {
                            PtrValueSensitivity = saved;
                            return 1;
                        }
                        PtrValueSensitivity = 0;
                    } else if (ItfPartialInterf(dstMem, o)) {
                        PtrValueSensitivity = saved;
                        return 1;
                    }
                    // a register loaded in the loop that feeds the move's address
                    if (t != move && ((1 << o->u.h.kind) & TK_SYMREF_MASK) && o->u.reg.sym->def
                        && o->u.reg.sym->def->u.h.opcode == OPLOAD
                        && ItfPartialInterf(o, move->u.instr.src)) {
                        PtrValueSensitivity = saved;
                        return 1;
                    }
                }
                if (t != move)
                    for (o = t->u.instr.dst; o; o = o->u.h.next)
                        if (ItfPartialInterf(srcMem, o) || ItfPartialInterf(dstMem, o)) {
                            PtrValueSensitivity = saved;
                            return 1;
                        }
            }
        }
    }
    PtrValueSensitivity = saved;
    return 0;
}

/* FbvTestBit (bitvect.obj) as LTCG inlines it into its callers here */
#define FBV_TEST(n, v) (((v)->bits[(unsigned)(n) >> 6] & BIT_masks[(n) & 0x3f]) != 0)

// 0x10b436e0: does block b dominate every exit block of the loop?
NOINL u8 __fastcall LoptBlockDominatesAllExits(BLOCK* b, GLOOP* loop)
{
    LOOPEXIT* e;
    for (e = loop->exits; e; e = e->next)
        if (!FBV_TEST(b->number, e->block->dom))   // FbvTestBit, inlined by LTCG
            return 0;
    return 1;
}

// 0x10b43740: the byte length moved by the loop: (loop count) * n, as a constant when the count is constant,
// else as a shift or multiply of the loop-count temp made in the landing pad.
NOINL TUPLE* __fastcall LoptCalcBlockLength(GLOOP* loop, i64 n, FUNC* func)
{
    TUPLE* cnt = loop->count;
    TUPLE* at;
    TUPLE* c;

    if (cnt->u.h.kind == TK_ICONST)
        return TupMakeIntConst(0x2004, (int)(cnt->u.icon.value * n));   // TupMakeIntConst inlined
    LoptMakeLoopCountTemp(loop, func);
    cnt = LoptLoopCountTemp;
    at = GoptLandingPad->u.ins.prev;
    RdrAddCvts(&cnt, 0x2004, &at);
    if (n > 0 && ((n - 1) & n) == 0)
        return TupMakeTmpBinary(0x2a9, 0x2004, cnt, TupMakeIntConst(0x2004, log2((unsigned)n)), TupInsertBefore,
                                GoptLandingPad)->u.instr.dst;   // shift left by log2(n)
    c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = 0x2004;
    c->u.icon.value = (unsigned)n;
    return TupMakeTmpBinary(OPMUL, 0x2004, cnt, c, TupInsertBefore, GoptLandingPad)->u.instr.dst;
}

// 0x10b43880: append the block-move element type to the intrinsic's sources as an int constant; bit 3 of its
// lflags2 carries the flag.
NOINL void __fastcall LoptAppendBlockMoveInitType(TUPLE* call, u16 ty, u8 flag)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.icon.value = ty;
    c->u.h.opcode = OPICONST;
    c->u.h.type = 0x1004;
    TupAppendSrc(call, c);
    c->u.leaf.lflags2 ^= (flag << 3 ^ c->u.leaf.lflags2) & 8;
}

// 0x10b438e0: read back what LoptAppendBlockMoveInitType stored (0x8000 = none)
NOINL unsigned __fastcall LoptGetBlockMoveInitType(TUPLE* call, u8* flag)
{
    TUPLE* s;
    unsigned ty = 0x8000;

    for (s = call->u.instr.src; s; s = s->u.h.next) {
        if (s->u.h.kind == TK_ICONST) {
            ty = (u16)s->u.icon.value;
            *flag = (s->u.leaf.lflags2 >> 3) & 1;
            break;
        }
    }
    return ty;
}

// 0x10b43920: emit the block move / fill intrinsic before `where`: count, value and destination address are
// copied to temps, then intrinsic 0xac (copy from the address in `value`) or 0xad (fill with the region-constant
// `value`) with the alignments as constant sources and the alias sets as symsets. The 15.00 name orders the
// parameters (value, pas, align, dstAddr, ...); the 14.00 uses below read stack slot 1 as the address.
NOINL TUPLE* __fastcall LoptGenerateBlockMoveInit(TUPLE* value, TUPLE* dstAddr, unsigned dstPas, u8 dstAlign,
                                            unsigned srcPas, u8 srcAlign, u16 ty, u8 flag, TUPLE* count,
                                            TUPLE* where)
{
    TY vty;
    u16 intrin;
    TUPLE* at;
    TUPLE* reg;
    TUPLE* cntAsg;
    TUPLE* valAsg;
    TUPLE* addrAsg;
    TUPLE* call;
    TUPLE* c;
    TUPLE* asg;
    SYM* sym;

    if (LoptIsRegionConstant(value)) {
        intrin = 0xad;
        vty = Wvm_flag ? 0x1001 : ty;
    } else {
        vty = TyPtrType;
        intrin = 0xac;
    }
    at = where->u.ins.prev;
    RdrAddCvts(&count, 0x2004, &at);
    at = where->u.ins.prev;
    RdrAddCvts(&value, vty, &at);
    at = where->u.ins.prev;
    RdrAddCvts(&dstAddr, TyPtrType, &at);

    reg = TupMakeTmpReg(0x2004);   // inlined
    cntAsg = TupMakeUnary(0x28a, 0x2004, reg, count, TupInsertBefore, where);
    reg->u.reg.sym->def = cntAsg;
    if (TY_CLASS(vty) == TYC_BLOCK || TY_CLASS(vty) == TYC_BLOCK7) {
        reg = TupMakeTmpReg(vty);
        valAsg = TupMakeMbUnary(0x29d, vty, reg, value, TupMakeIntConst(0x1004, TY_SIZE(vty)), TupInsertBefore,
                                where);
        reg->u.reg.sym->def = valAsg;
    } else {
        valAsg = TupMakeTmpUnary(0x28a, vty, value, TupInsertBefore, where);
    }
    reg = TupMakeTmpReg(TyPtrType);
    addrAsg = TupMakeUnary(0x28a, TyPtrType, reg, dstAddr, TupInsertBefore, where);
    reg->u.reg.sym->def = addrAsg;
    call = TupMakeIntrinsic(OPINTRINSIC, 0x1004, 0, addrAsg->u.instr.dst, valAsg->u.instr.dst, cntAsg->u.instr.dst,
                            0, intrin, TupInsertBefore, where);

    // destination alignment, in a fresh 4-byte temp
    c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = 0x1004;
    c->u.icon.value = (int)((i64)1 << (u8)(dstAlign - 1));
    sym = SymAlloc(SK_TMP);
    sym->ty = 0x1004;
    sym->size = 4;
    sym->kind = SK_TMP;
    sym->base = sym;
    sym->alignCode = (u8)(log2(sym->size) + 1);
    reg = TupMakeReg(OPREG, 0x1004, sym, sym);
    asg = TupMakeUnary(0x28a, 0x1004, reg, c, TupInsertBefore, cntAsg);
    reg->u.reg.sym->def = asg;
    TupAppendSrc(call, asg->u.instr.dst);
    if (intrin == 0xac) {
        c = TupAlloc(TK_ICONST);
        c->u.h.opcode = OPICONST;
        c->u.h.type = 0x1004;
        c->u.icon.value = (int)((i64)1 << (u8)(srcAlign - 1));
        TupAppendSrc(call, TupMakeTmpUnary(0x28a, 0x1004, c, TupInsertBefore, asg)->u.instr.dst);
        TupAppendSrc(call, TupMakeSymSet(srcPas));
    }
    TupAppendDst(call, TupMakeSymSet(dstPas));
    LoptAppendBlockMoveInitType(call, ty, flag);
    return call;
}

// 0x10b43c90: the constant a region-constant leaf is assigned in the landing pad, or the leaf itself
NOINL TUPLE* __fastcall LoptGetRegionConstantValue(TUPLE* leaf, GLOOP* loop)
{
    TUPLE* result = leaf;
    BLOCK* pad;
    TUPLE* t;

    if (!((1 << leaf->u.h.kind) & 0x380)) {
        pad = loop->pad;
        for (t = pad->first->u.h.next; t != pad->end; t = t->u.h.next) {
            if (t->u.h.opcode == OPASSIGN && !TupCmpLeafs(t->u.instr.dst, leaf)) {
                if ((1 << t->u.instr.src->u.h.kind) & 0x380)
                    result = t->u.instr.src;
                goto done;
            }
        }
    }
done:
    return result;
}

// 0x10b43d00: compute a region constant's value: regenerate its expression in the calc buffer, copy-propagate it
// under the landing pad's available set, fold it with OptInstrExpr, and return the folded source.
NOINL TUPLE* __fastcall LoptCalcRegionConstantValue(TUPLE* leaf, GLOOP* loop)
{
    TUPLE* tail;
    TUPLE* t;
    TUPLE* asg;
    SBV* avail;
    SYM* sym;
    SYM* s;
    TY ty;

    ty = leaf->u.h.type;
    if (((1 << leaf->u.h.kind) & 0x380) || leaf->u.h.kind == TK_DATAADDR)
        return leaf;
    LoptCalcClear();
    tail = LoptCalcBufferTail;
    TupMakeTmpUnary(OPASSIGN, ty, LoptGenExpression(ty, leaf, tail, 0), TupInsertBefore, tail);
    avail = SbvCreate(8);   // inlined
    SbvCopy(BLK_AVAILIN(loop->pad), avail);
    GoptAvail = avail;
    for (t = LoptCalcBufferHead; t != LoptCalcBufferTail->u.h.next; t = t->u.h.next)
        if (t->u.h.iflags & 1) {
            GoptCopyPropagation(t);
            GoptUpdateAvail(t);
        }
    GoptTupRehash = 0;
    if (GoptAvail)
        SbvFree(GoptAvail);   // inlined
    // the temp's value is no longer single-def for it and every overlapping member of its equivalence class
    asg = tail->u.ins.prev;
    sym = asg->u.instr.dst->u.reg.sym;
    s = sym->base;
    if (!s->equivNext)
        sym->def = 0;
    else
        for (; s; s = s->equivNext)
            if (s == sym || (s->offset < sym->size + sym->offset && sym->offset < s->size + s->offset))
                s->def = 0;
    OptInstrExpr(asg);
    asg = tail->u.ins.prev;
    SymFree(asg->u.instr.dst->u.reg.sym);
    return asg->u.instr.src;
}

#ifndef TUP_INTRIN_FLAGS
// u16 at +0x36 of a TK_INTRINSIC (high half of TINTRIN.f34): the block move's "volatile/overlap" flag written by
// LoptBlockMoveInit [C]. MERGE into il.h TINTRIN.
#define TUP_INTRIN_FLAGS(t) (*(u16*)((u8*)(t) + 0x36))
#endif

// 0x10b43e60: block-move initialization. A loop whose only effect on a memory range is `[p] = v` (or `[p] = [q]`,
// or an existing 0xac/0xad block intrinsic) with p (and q) stepping by the element size is replaced by one fill
// (0xad) or copy (0xac) intrinsic in the landing pad, of length count * element size, when nothing else in the
// loop sees the memory (LoptCheckBlockMoveInitInterf). Candidates are mode 3 of LoptFindCandidates.
/* TupFindBlock as LTCG inlined it */
__forceinline static BLOCK* LoptFindBlockInl(TUPLE* t)
{
    do {
        if (t->u.h.kind == TK_BLOCK)
            return t->u.ins.x20.bb;
        t = t->u.ins.prev;
    } while (t);
    return 0;
}
void __fastcall LoptBlockMoveInit(GLOOP* loop, FUNC* func)
{
    TUPLE* cand;
    TUPLE* store;           // the candidate when it is an assignment
    TUPLE* call;            // the candidate when it is a block intrinsic
    TUPLE* load;            // the load feeding the store (scalar copy)
    TUPLE* value;           // fill value (region constant)
    TUPLE* dstAddr;
    TUPLE* srcAddr;
    TUPLE* dstMem;
    TUPLE* srcMem;
    TUPLE* dstInc;
    TUPLE* srcInc;
    TUPLE* dstStep;
    TUPLE* srcStep;
    TUPLE* len;
    TUPLE* t;
    TUPLE* mem;
    TUPLE* cnt;
    TUPLE* a;
    BLOCK* dstIncBlk;
    BLOCK* srcIncBlk;
    SYM* dstSym;
    SYM* srcSym;
    u32 dstIncOp, srcIncOp;
    unsigned dstPas, srcPas;
    u8 dstAlign = 1, srcAlign = 1;
    u8 flag, vol, isFill;
    TY ty, srcTy;
    u16 elemTy;
    i64 elemSize, step;
    int off;

    if ((Wvm_flag && FWvmSafe) || !loop->count)
        return;
    LoptCandidateList = 0;
    LoptScratchList = 0;
    LoptDeleteList = 0;
    LoptInitList = 0;
    LoptSymWorkListHead = (SYM*)-1;
    LoptSymWorkListTail = (SYM*)-1;
    if (!LoptFindCandidates(loop, 3))
        return;
    for (;;) {
        GOPT_LIST_POP(LoptCandidateList, cand, TUPLE*);
        if (!cand)
            return;
        if (cand->u.ins.line) {
            LineOffset = cand->u.ins.line;
            LineNumber = func->baseLine + LineOffset;
        }
        if (!LoptBlockDominatesAllExits(LoptFindBlockInl(cand), loop))   // TupFindBlock inlined
            continue;
        flag = 0;
        if (cand->u.h.opcode == OPASSIGN) {
            // [dstAddr] = value or [dstAddr] = load [srcAddr]
            mem = cand->u.instr.dst;
            dstPas = mem->u.mem.pas;
            dstAddr = mem->u.mem.base;
            dstAlign = mem->u.mem.align;
            ty = cand->u.instr.dst->u.h.type;
            elemTy = ty;
            elemSize = TY_SIZE(ty);
            dstSym = dstAddr->u.reg.sym;
            store = cand;
            call = 0;
            dstInc = LoptFindIncrementAddSub(dstSym);
            if (!dstInc)
                continue;
            dstIncOp = dstInc->u.h.opcode;
            dstStep = LoptGetRegionConstantValue(dstInc->u.instr.src->u.h.next, loop);
            dstIncBlk = LoptFindBlockInl(dstInc);
            value = cand->u.instr.src;
            if (LoptIsRegionConstant(value)) {
                isFill = 1;
                load = 0;
                srcAddr = 0;
                srcPas = dstPas;
                srcSym = dstSym;
                srcIncOp = dstIncOp;
                srcInc = dstInc;
                srcStep = dstStep;
                srcIncBlk = dstIncBlk;
                srcTy = ty;
            } else {
                if (TY_CLASS(cand->u.h.type) == TYC_BLOCK || TY_CLASS(cand->u.h.type) == TYC_BLOCK7) {
                    // block-typed copy: the source memref is the operand itself
                    srcTy = value->u.h.type;
                    mem = value;
                    load = 0;
                } else {
                    load = cand->u.ins.prev;
                    mem = load->u.instr.src;
                    srcTy = load->u.instr.src->u.h.type;
                }
                srcAddr = mem->u.mem.base;
                srcPas = mem->u.mem.pas;
                srcAlign = mem->u.mem.align;
                isFill = 0;
                value = 0;
                srcSym = srcAddr->u.reg.sym;
                srcInc = LoptFindIncrementAddSub(srcSym);
                if (!srcInc)
                    continue;
                srcIncOp = srcInc->u.h.opcode;
                srcStep = LoptGetRegionConstantValue(srcInc->u.instr.src->u.h.next, loop);
                srcIncBlk = TupFindBlock(srcInc);
            }
            if (Wvm_flag && isFill && TY_SIZE(srcTy) != 1
                && !(value->u.h.kind == TK_ICONST && value->u.icon.value == 0))
                continue;
        } else {
            // an existing block intrinsic: args 1 dst, 2 src or value, 3 length, 4/5 alignments
            call = cand;
            store = 0;
            load = 0;
            dstAddr = LoptGetArg(1, call);
            cnt = LoptGetRegionConstantValue(LoptGetArg(3, call), loop);
            elemTy = LoptGetBlockMoveInitType(call, &flag);
            if (cnt->u.h.kind != TK_ICONST)
                continue;
            elemSize = cnt->u.icon.value;
            dstPas = LoptFindSymSet(call->u.instr.dst)->u.set.value;
            a = call->u.instr.src->u.h.next->u.h.next->u.h.next;
            if (a->u.h.next && ((1 << a->u.h.kind) & TK_SYMREF_MASK) && a->u.reg.sym->def)
                dstAlign = (u8)(log2((unsigned)LoptGetArg(4, call)->u.icon.value) + 1);
            ty = dstAddr->u.h.type;
            dstSym = dstAddr->u.reg.sym;
            dstInc = LoptFindIncrementAddSub(dstSym);
            if (!dstInc)
                continue;
            dstIncOp = dstInc->u.h.opcode;
            dstStep = LoptGetRegionConstantValue(dstInc->u.instr.src->u.h.next, loop);
            dstIncBlk = TupFindBlock(dstInc);
            if (call->u.intrin.intrin == 0xad) {
                isFill = 1;
                value = LoptGetArg(2, call);
                srcSym = dstSym;
                srcIncOp = dstIncOp;
                srcTy = ty;
                srcInc = dstInc;
                srcStep = dstStep;
                srcPas = dstPas;
                srcAddr = 0;
                srcIncBlk = dstIncBlk;
            } else {
                isFill = 0;
                value = 0;
                srcAddr = LoptGetArg(2, call);
                srcPas = LoptFindSymSet(call->u.instr.src)->u.set.value;
                a = call->u.instr.src->u.h.next->u.h.next->u.h.next->u.h.next;
                if (a && ((1 << a->u.h.kind) & TK_SYMREF_MASK) && a->u.reg.sym->def)
                    srcAlign = (u8)(log2((unsigned)LoptGetArg(5, call)->u.icon.value) + 1);
                srcSym = srcAddr->u.reg.sym;
                srcTy = srcAddr->u.h.type;
                srcInc = LoptFindIncrementAddSub(srcSym);
                if (!srcInc)
                    continue;
                srcIncOp = srcInc->u.h.opcode;
                srcStep = LoptGetRegionConstantValue(srcInc->u.instr.src->u.h.next, loop);
                srcIncBlk = TupFindBlock(srcInc);
            }
        }

        // both pointers must step together by a positive constant equal to the element size, in a block that
        // dominates the exits and after the move
        if (!TyCompatible(ty, srcTy) || TupCmpLeafs(dstStep, srcStep) || dstIncOp != srcIncOp
            || dstIncBlk != srcIncBlk || dstStep->u.h.kind != TK_ICONST
            || !LoptBlockDominatesAllExits(dstIncBlk, loop)
            || !GoptInstrDominates(cand, dstInc) || !GoptInstrDominates(cand, srcInc))
            continue;
        dstMem = store ? store->u.instr.dst : LoptFindSymSet(call->u.instr.dst);
        if (isFill)
            srcMem = 0;
        else if (load)
            srcMem = load->u.instr.src;
        else if (store)
            srcMem = store->u.instr.src;
        else
            srcMem = LoptFindSymSet(call->u.instr.src);
        if (Wvm_flag) {
            if (isFill) {
                if (TY_CLASS(value->u.h.type) == TYC_BLOCK || TY_CLASS(value->u.h.type) == TYC_BLOCK7)
                    continue;
            } else if (ItfInterferenceOffset(dstMem, srcMem, &off) > 0)
                continue;
            vol = 1;
        } else
            vol = call ? (u8)TUP_INTRIN_FLAGS(call) : 0;
        if (LoptCheckBlockMoveInitInterf(srcMem, dstMem, cand, loop, &vol))
            continue;
        step = dstStep->u.icon.value;
        if ((step < 0 ? -step : step) != elemSize || dstIncOp != OPADD || step <= 0)
            continue;

        len = LoptCalcBlockLength(loop, elemSize, func);
        if (isFill)
            t = LoptGenerateBlockMoveInit(value, dstAddr, dstPas, dstAlign, 0, 0, elemTy, flag, len, GoptLandingPad);
        else {
            t = LoptGenerateBlockMoveInit(srcAddr, dstAddr, dstPas, dstAlign, srcPas, srcAlign, elemTy, flag, len,
                                          GoptLandingPad);
            if (load) {
                GoptRemoveUse(srcSym, load);
                TupRemove(load);
            }
        }
        if (PogoFlag == 2 && CgiIntrinProducesFlow(t->u.intrin.intrin))
            FPogoAnyIntrinsics = 1;
        TUP_INTRIN_FLAGS(t) = vol;
        if (store) {
            GoptRemoveUse(dstSym, store);
            TupRemove(store);
        } else {
            // the intrinsic's argument temps die with it
            TupRemove(call->u.instr.src->u.h.next->u.h.next->u.reg.sym->def);
            a = call->u.instr.src->u.h.next->u.reg.sym->def;
            if (!isFill)
                GoptRemoveUse(srcSym, a);
            TupRemove(a);
            a = call->u.instr.src->u.reg.sym->def;
            GoptRemoveUse(dstSym, a);
            TupRemove(a);
            TupRemove(call);
        }
    }
}

// 0x10b44660: hoist the final value of an induction variable whose only def is `v = v + step` (made for the counted
// loop) and that is live out: the landing pad gets `v = v + count * step`, and the in-loop def / use go away. A
// variable whose second use is the loop-control compare keeps its def; the hoisted value is remembered in
// LoptFinalValueLoopControl. Then the landing pad is re-optimized. Both args on the stack (ret 8).
// SymKeyToSym / the continuation of an SbvNextEx walk, as LTCG inlined them in the original (codegen 11)
__forceinline static SYM* LHV_SymKeyToSymInl(u32 key)
{
    return BESymTab->keyMap[key >> 5]->slot[key & 31].base;
}
__forceinline static unsigned LHV_SbvNextExInl(SBVITER* it)
{
    unsigned lo, add;
    unsigned long i;
    unsigned r;
    if (it->bits == 0) {
        if (!it->node || !(it->node = it->node->next))
            return (unsigned)-1;
        it->bits = it->node->bits;
    }
    lo = (unsigned)it->bits;
    add = 0;
    if (lo == 0) {
        add = 32;
        lo = (unsigned)(it->bits >> 32);
    }
    if (!_BitScanForward(&i, lo))
        return (unsigned)-1;
    r = it->node->base + i + add;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}
void __fastcall LoptHoistFinalValues(GLOOP* loop, FUNC* func)
{
    SBVITER it;
    u32 k;
    u8 changed;

    if (!loop->count)
        return;
    GoptLandingPad = loop->pad->end;
    LoptCandidateList = 0;
    LoptScratchList = 0;
    LoptDeleteList = 0;
    LoptInitList = 0;
    LoptSymWorkListHead = (SYM*)-1;
    LoptSymWorkListTail = (SYM*)-1;
    changed = 0;
    // SbvNextEx(0, ...) and SymKeyToSym are inlined in the original
    for (k = SbvNextEx(LoptInductionVariable, &it); k != (u32)-1; k = LHV_SbvNextExInl(&it)) {
        SYM* s = LHV_SymKeyToSymInl(k);
        GOPTLIST* defs = SYMX(s)->defs;
        GOPTLIST* uses = SYMX(s)->uses;
        TUPLE* def;
        TUPLE* use;
        TUPLE* val;
        TUPLE* step;
        TUPLE* t;
        TY ty;

        if (!defs || defs->next || !uses)
            continue;
        if (!uses->next) {
            use = (TUPLE*)uses->data;
            def = (TUPLE*)defs->data;
            if (TUP_GMARK(use) != 4 || TUP_GMARK(def) != 4 || use->u.h.opcode != OPADD || def->u.h.opcode != OPASSIGN)
                continue;
            val = def->u.instr.dst;
            if (!LoptIsLoopLiveOut(val) || !GoptInstrDominates(def, loop->countCmp) || LoptMustBeInductionVariable == k)
                continue;
            ty = def->u.h.type;
            step = use->u.instr.src->u.h.next;
            LoptChangeLeafType(step, ty);
            t = TupMakeTmpBinary(OPMUL, ty, LoptConvertLoopCount(loop, ty, func), step, TupInsertBefore, GoptLandingPad);
            t = TupMakeTmpBinary(use->u.h.opcode, ty, val, t->u.instr.dst, TupInsertBefore, GoptLandingPad);
            TupMakeUnary(def->u.h.opcode, ty, val, t->u.instr.dst, TupInsertBefore, GoptLandingPad);
            changed = 1;
            GoptRemoveDef(s, def);
            GoptRemoveUse(s, use);
            LoptAddDeleteList(use);
            LoptAddDeleteList(def);
        } else if (!uses->next->next && GoptIsOnList(uses, loop->countCmp)) {
            // two uses, one of them the loop-control compare
            use = (TUPLE*)uses->data;
            def = (TUPLE*)defs->data;
            if (use == loop->countCmp)
                use = (TUPLE*)uses->next->data;
            if (TUP_GMARK(use) != 4 || TUP_GMARK(def) != 4 || use->u.h.opcode != OPADD || def->u.h.opcode != OPASSIGN)
                continue;
            val = def->u.instr.dst;
            if (!LoptIsLoopLiveOut(val) || !GoptInstrDominates(def, loop->countCmp))
                continue;
            ty = def->u.h.type;
            step = use->u.instr.src->u.h.next;
            LoptChangeLeafType(step, ty);
            t = TupMakeTmpBinary(OPMUL, ty, LoptConvertLoopCount(loop, ty, func), step, TupInsertBefore, GoptLandingPad);
            t = TupMakeTmpBinary(use->u.h.opcode, ty, val, t->u.instr.dst, TupInsertBefore, GoptLandingPad);
            LoptFinalValueLoopControl =
                (int)TupMakeUnary(def->u.h.opcode, ty, val, t->u.instr.dst, TupInsertBefore, GoptLandingPad);
            changed = 1;
        }
    }
    LoptPurgeDeleteList();
    if (changed)
        LoptOptimizeLandingPadPhase1(loop, func);
}

/* LoptScalarReplace's per-variable reference node: the shared 16-byte GOPTLIST node (getmem(5, 0xff8) pool) with
 * all four words in use. On SYMX(v)->uses: instr = the load, srcLeaf = the memory operand; on ->defs: instr = the
 * store, dstLeaf = the memory operand. [C] */

#define TMEM_HSHVAR(t) ((SYM*)(t)->u.mem.f18)            // TK_INDIR +0x18: the hash var naming the memory value [C]
#define TUP_ASSIGNVAR(t) (*(SYM**)((u8*)(t) + 0x24))     // an assignment's value var (keyed in SinkPadAvailOut) [C]
#define BLK_LIVEIN(b) (*(SBV**)((u8*)(b) + 0x2c))       // loop->bottom's set the scalar temps are added to [C]
#define BLK_SET30(b) (*(SBV**)((u8*)(b) + 0x30))
/* return a whole GOPTLIST-pool list to the free list (inlined as a find-last + splice) */
#define SR_LIST_FREE(head) do { if (head) { SRREF* l_ = (SRREF*)(head); while (l_->next) l_ = l_->next; \
    l_->next = (SRREF*)GoptListNextAvail; GoptListNextAvail = (GOPTLIST*)(head); (head) = 0; } } while (0)
/* drop variable v from the candidate set (gflags 0x20 = still a candidate) */
#define SR_DROP(v, set) do { SYMX(v)->gflags &= ~0x20; SbvClrBit((set), (v)->key); } while (0)

// 0x10b449d0: scalar replacement of memory values in a loop. Candidates are `x = load [p]` / `[p] = x` memory
// operands whose address is region-constant and whose type is register-able; a candidate is dropped when it is
// referenced any other way (a register / symbol reference to it or to a value it kills, or a load / store with side
// effects). For each survivor whose refs all dominate the loop end and can move across the loop, the refs become a
// new temp: the landing pad loads it (through a hashed OPLOAD temp) and, if the loop stores it, the loop bottom
// stores it back. Returns whether anything was replaced. Both args on the stack (ret 8).
u8 __fastcall LoptScalarReplace(GLOOP* loop, FUNC* func)
{
    SBV* set;
    SBVITER it;
    TUPLE* first;
    TUPLE* end;
    TUPLE* t;
    TUPLE* leaf;
    u32 k;
    u8 changed = 0;
    u8 noStores = 0;
    u8 hasCall;

    if (!loop->pad || !loop->bottom)
        return 0;
    first = loop->head->first;
    end = loop->tail->end;
    set = SbvCreate(8);   // inlined
    // 1. candidates: memory operands of loads / stores whose address is region constant
    for (t = first; t != end->u.h.next; t = t->u.h.next) {
        TUPLE* mem;
        SYM* v;
        if (!(t->u.h.iflags & 1))
            continue;
        if (t->u.h.opcode == OPASSIGN && t->u.instr.dst->u.h.kind == TK_INDIR)
            mem = t->u.instr.dst;
        else if (t->u.h.opcode == OPLOAD && t->u.instr.src->u.h.kind == TK_INDIR)
            mem = t->u.instr.src;
        else
            continue;
        v = TMEM_HSHVAR(mem);
        if (v && LoptIsRegionConstant(((HSH*)v->hsh)->srcs) && TyAttrTab[TyGetIndex(v->ty)][0]) {
            SYM* addr = ((HSH*)v->hsh)->srcs->u.reg.sym;
            SbvSetBit(addr->key, set);
            SbvSetBit(v->key, set);
            SYMX(v)->defs = 0;
            SYMX(v)->uses = 0;
            SYMX(addr)->defs = 0;
            SYMX(addr)->uses = 0;
        }
    }
    if (set->head) {
        for (k = SbvNextEx(set, &it); k != (u32)-1; k = LoptNextEx0(&it))
            (&BESymTab->keyMap[k >> 5]->slot[k & 31])->gflags |= 0x20;
        // 2. drop candidates referenced other than by a simple load / store; collect the loads and stores
        hasCall = 0;
        for (t = first; t != end->u.h.next; t = t->u.h.next) {
            TUPLE* l;
            if (t->u.h.kind == TK_BLOCK || !(t->u.h.iflags & 1))
                continue;
            if (t->u.h.kind == TK_CALL || (t->u.h.kind == TK_INTRINSIC && t->u.intrin.intrin == 0x6eb))
                hasCall = 1;
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (!l->u.h.kind)
                    continue;
                if (l->u.h.kind < TK_DATAADDR) {
                    SYM* v = l->u.reg.sym;
                    if ((SYMX(v)->gflags & 0x20) && !(l->u.leaf.lflags & 0x20)) {
                        HSHKILL* kn;
                        SR_DROP(v, set);
                        for (kn = SYM_KILLS(v); kn; kn = kn->next) {
                            SYM* w = kn->killed;
                            if (SYMX(w)->gflags & 0x20) {
                                SR_DROP(w, set);   // SbvClrBit inlined
                                SR_LIST_FREE(SYMX(w)->uses);
                                SR_LIST_FREE(SYMX(w)->defs);
                            }
                        }
                    }
                } else if (l->u.h.kind == TK_INDIR) {
                    SYM* v = TMEM_HSHVAR(l);
                    if (SYMX(v)->gflags & 0x20) {
                        if (t->u.h.opcode == OPLOAD && !TupQuerySideEffectHelper(t, 1)) {
                            SRREF* n;
                            if (!GoptListNextAvail)
                                GoptListAlloc();
                            n = (SRREF*)GoptListNextAvail;
                            GoptListNextAvail = (GOPTLIST*)n->next;
                            n->instr = t;
                            n->next = (SRREF*)SYMX(v)->uses;
                            SYMX(v)->uses = (GOPTLIST*)n;
                            n->srcLeaf = l;
                        } else {
                            SR_DROP(v, set);
                            SR_LIST_FREE(SYMX(v)->uses);
                            SR_LIST_FREE(SYMX(v)->defs);
                        }
                    }
                }
            }
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (!l->u.h.kind)
                    continue;
                if (l->u.h.kind < TK_DATAADDR) {
                    SYM* v = l->u.reg.sym;
                    if ((SYMX(v)->gflags & 0x20) && !(l->u.leaf.lflags & 0x20)) {
                        HSHKILL* kn;
                        SR_DROP(v, set);   // SbvClrBit inlined
                        for (kn = SYM_KILLS(v); kn; kn = kn->next) {
                            SYM* w = kn->killed;
                            if (SYMX(w)->gflags & 0x20) {
                                SR_DROP(w, set);
                                SR_LIST_FREE(SYMX(w)->uses);
                                SR_LIST_FREE(SYMX(w)->defs);
                            }
                        }
                    }
                } else if (l->u.h.kind == TK_INDIR) {
                    SYM* v = TMEM_HSHVAR(l);
                    if (SYMX(v)->gflags & 0x20) {
                        if (t->u.h.opcode == OPASSIGN && !TupQuerySideEffectHelper(t, 1)) {
                            SRREF* n;
                            if (!GoptListNextAvail)
                                GoptListAlloc();   // inlined: getmem(5, 0xff8) + link loop
                            n = (SRREF*)GoptListNextAvail;
                            GoptListNextAvail = (GOPTLIST*)n->next;
                            n->next = (SRREF*)SYMX(v)->defs;
                            n->instr = t;
                            SYMX(v)->defs = (GOPTLIST*)n;
                            n->dstLeaf = l;
                        } else {
                            SR_DROP(v, set);
                            SR_LIST_FREE(SYMX(v)->uses);
                            SR_LIST_FREE(SYMX(v)->defs);
                        }
                    }
                }
            }
        }
        // 3. replace each surviving memory value
        for (k = SbvNextEx(set, &it); k != (u32)-1; k = LoptNextEx0(&it)) {
            SYM* v = &BESymTab->keyMap[k >> 5]->slot[k & 31];
            HSH* h;
            SRREF* n;
            TUPLE* probe = 0;
            TUPLE* firstUse = 0;
            TUPLE* firstDef = 0;
            TUPLE* savedSrc = 0;
            SYM* r;
            TY ty;
            u8 ok = 0;

            SYMX(v)->gflags &= ~0x20;
            h = (HSH*)v->hsh;
            if (!h || h->opcode != OPBASED)
                continue;
            // a probe assignment `[p] = [p]` stands in for every ref while testing dominance and movability;
            // the memory operands are turned into addresses for the test (INDIR -> EA, SYM -> DATAADDR)
            for (n = (SRREF*)SYMX(v)->uses; n; n = n->next) {
                TUPLE* ins = n->instr;
                TUPLE* ml = n->srcLeaf;
                if (!probe) {
                    TY ity = ins->u.h.type;
                    if ((ity >> 12 == 6 || ity >> 12 == 7) &&
                        ((ity != 0x6001 && ity != 0x6002 && ity != 0x6004 && ity != 0x6008) || Wvm_flag))
                        probe = TupMakeMbUnary(0x29e, ity, ml, ml, TupMakeIntConst(0x1004, ity & 0xfff), 0, 0);
                    else
                        probe = TupMakeUnary(OPASSIGN, ity, ml, ml, 0, 0);
                }
                ml->u.h.kind = ml->u.h.kind != TK_SYM ? TK_EA : TK_DATAADDR;
                if (!ok)
                    ok = GoptInstrDominates(ins, end);
            }
            for (n = (SRREF*)SYMX(v)->defs; n; n = n->next) {
                TUPLE* ins = n->instr;
                TUPLE* ml = n->dstLeaf;
                if (!probe) {
                    TY ity = ins->u.h.type;
                    if ((ity >> 12 == 6 || ity >> 12 == 7) &&
                        ((ity != 0x6001 && ity != 0x6002 && ity != 0x6004 && ity != 0x6008) || Wvm_flag))
                        probe = TupMakeMbUnary(0x29e, ity, ml, ml, TupMakeIntConst(0x1004, ity & 0xfff), 0, 0);
                    else
                        probe = TupMakeUnary(OPASSIGN, ity, ml, ml, 0, 0);
                }
                ml->u.h.kind = ml->u.h.kind != TK_SYM ? TK_EA : TK_DATAADDR;
                if (!ok)
                    ok = GoptInstrDominates(ins, end);
            }
            if (ok) {
                if ((probe->u.h.type & 0xf000) == 0x5000) {
                    if ((CurFunc->pragstat >> 12) & 1)
                        ok = 0;
                    if (hasCall) {
                        ok = 0;
                        goto tested;
                    }
                }
                if (ok)
                    ok = (u8)ItfMovableInRange(first, end, probe);
            }
        tested:
            TupFree(probe);
            for (n = (SRREF*)SYMX(v)->uses; n; n = n->next)
                n->srcLeaf->u.h.kind = n->srcLeaf->u.h.kind != TK_DATAADDR ? TK_INDIR : TK_SYM;
            for (n = (SRREF*)SYMX(v)->defs; n; n = n->next)
                n->dstLeaf->u.h.kind = n->dstLeaf->u.h.kind != TK_DATAADDR ? TK_INDIR : TK_SYM;
            if (!ok) {
                SR_LIST_FREE(SYMX(v)->uses);
                SR_LIST_FREE(SYMX(v)->defs);
                continue;
            }
            if (!SYMX(v)->defs)
                noStores = 1;
            // the scalar temp (SymAlloc(SK_TMP) + the SymMakeTmpReg field setup, inlined)
            ty = h->ty;
            r = SymMakeTmpReg(ty);
            SYMX(r)->gflags |= 0x80;
            SbvSetBit(r->key, LoptScalarReplacement);   // inlined
            r->fl7 |= 4;
            for (n = (SRREF*)SYMX(v)->uses; n; n = n->next) {
                changed = 1;
                if (!firstUse)
                    firstUse = TupCopy(n->srcLeaf);
                TupReplaceSrc(n->instr, n->srcLeaf, TupMakeSym(OPLOCAL, n->srcLeaf->u.h.type, r));   // TupAlloc inlined
                n->instr->u.h.opcode = OPASSIGN;
                HshEnterAssign(n->instr, 1);
            }
            SR_LIST_FREE(SYMX(v)->uses);
            if (!SYMX(v)->defs) {
                SYMX(r)->gflags |= 2;
                SbvSetBit(r->key, LoptRegionConstant);   // inlined
            }
            for (n = (SRREF*)SYMX(v)->defs; n; n = n->next) {
                changed = 1;
                if (!firstDef)
                    firstDef = TupCopy(n->dstLeaf);
                if (SbvTestBit(GoptLoopSinkPadAvailOut, TUP_ASSIGNVAR(n->instr)->key) && !savedSrc) {   // inlined
                    leaf = n->instr->u.instr.src;
                    if (((1 << leaf->u.h.kind) & 6) && ((SYM*)leaf->u.reg.sym)->hsh)
                        savedSrc = TupCopy(leaf);
                }
                TupReplaceDst(n->instr, n->dstLeaf, TupMakeSym(OPLOCAL, n->dstLeaf->u.h.type, r));
                HshEnterAssign(n->instr, 1);
            }
            SR_LIST_FREE(SYMX(v)->defs);
            if (firstUse) {
                // landing pad: hv = load [p] (a hashed OPLOAD temp, recorded in rgpScalarReplaceHash); r = hv
                TUPLE* pad = loop->pad->end;
                TY uty = firstUse->u.h.type;
                unsigned key;
                HSH* lh;
                void** node;
                GoptLandingPad = pad;
                HshMakeSrcList(2, firstUse, 0);
                key = HshGetKey(OPLOAD, uty);                 // inlined
                lh = HshFindEntry(key, OPLOAD, uty);
                if (!lh)
                    lh = HshInsertEntry(key, OPLOAD, uty);   // inlined
                leaf = TupMakeSym(OPLOCAL, uty, lh->var);     // TupAlloc inlined
                HshUpdateKillLists(lh->var);
                t = TupMakeUnary(OPLOAD, uty, leaf, firstUse, TupInsertBefore, pad);
                t->u.ins.line = 0;
                node = (void**)getmem(0xc, 0xc);
                node[0] = r->base;
                node[1] = t->u.instr.dst->u.reg.sym->hsh;
                node[2] = rgpScalarReplaceHash[r->base->key & 0x1f];
                rgpScalarReplaceHash[r->base->key & 0x1f] = node;
                HshEnterAssign(TupMakeUnary(OPASSIGN, uty, TupMakeSym(OPLOCAL, uty, r), t->u.instr.dst,
                                            TupInsertBefore, pad), 1);
                changed = 1;
                SbvSetBit(r->key, BLK_SET30(loop->pad));
                if (noStores)
                    SbvSetBit(r->key, BLK_AVAILOUT(loop->pad));
                SbvSetBit(r->key, GoptLoopLiveIn);
            }
            if (firstDef) {
                // loop bottom: [p] = r (and the saved source var too, kept by an artificial side effect)
                TUPLE* where = loop->bottom->end;
                TY dty = firstDef->u.h.type;
                TUPLE* rl = TupMakeSym(OPLOCAL, dty, r);
                SYM* base;
                t = TupMakeUnary(OPASSIGN, dty, firstDef, rl, TupInsertBefore, where);
                t->u.ins.line = 0;
                HshEnterAssign(t, 1);
                changed = 1;
                if (savedSrc) {
                    TUPLE* se;
                    t = TupMakeUnary(OPASSIGN, dty, savedSrc, rl, TupInsertBefore, where);
                    t->u.ins.line = 0;
                    HshEnterAssign(t, 1);
                    se = TupAlloc(TK_EHINSTR);   // inlined
                    se->u.h.iflags |= 1;
                    se->u.ins.line = (u16)LineOffset;
                    se->u.h.opcode = OPSIDEEFFECT;
                    se->u.h.type = dty;
                    TUP_GMARK(se) = 0xf;
                    TupAppendSrc(se, savedSrc);
                    se->u.ins.prev = where->u.ins.prev;
                    where->u.ins.prev = se;
                    se->u.h.next = where;
                    se->u.ins.prev->u.h.next = se;
                    se->u.instr.src->u.h.iflags |= 8;
                    LoptRemoveArtificialSideEffects = 1;
                }
                base = firstDef->u.mem.base->u.reg.sym;
                SbvSetBit(base->key, BLK_LIVEIN(loop->bottom));
                SbvSetBit(r->key, BLK_LIVEIN(loop->bottom));
                SbvSetBit(base->key, GoptLoopLiveOut);
                SbvSetBit(r->key, GoptLoopLiveOut);
            }
        }
        GoptDoCSE = 0;
        GoptDoRehashEditAssigns = 0;
        GoptOptimizeBlock(loop->bottom, func);
    }
    SbvFree(set);   // inlined
    return changed;
}

// 0x10b460a0: for each scalar-replacement temp in loop->bottom's set, add its kill set (SYM +0x44) to
// GoptLoopAltered. loop in eax.
void __fastcall LoptUpdateLoopAltered(GLOOP* loop)
{
    BLOCK* b = loop->bottom;
    SBVITER it;
    u32 k;

    if (!b)
        return;
    k = SbvNextEx(LoptScalarReplacement, &it);
    for (;;) {
        if (k == (u32)-1)
            break;
        {
            SYM* s = &BESymTab->keyMap[k >> 5]->slot[k & 31];
            if (SbvTestBitCInl(BLK_LIVEIN(b), s->key))   // inlined
                SbvOr(*(SBV**)((u8*)s + 0x44), GoptLoopAltered);
        }
        // inlined SbvNextEx continuation (the original inlines every walk but the first)
        {
            unsigned lo, add;
            unsigned long bit;
            if (it.bits == 0) {
                if (!it.node || !(it.node = it.node->next))
                    break;
                it.bits = it.node->bits;
            }
            lo = (unsigned)it.bits;
            add = 0;
            if (lo == 0) {
                add = 32;
                lo = (unsigned)(it.bits >> 32);
            }
            if (!_BitScanForward(&bit, lo))
                break;
            k = it.node->base + bit + add;
            it.bits &= BIT_clear_masks[k & 63];
        }
    }
}

/* ======== LoptRemoveEmptyLoop .. LoptGetInitInfo ======== */
/* ---- part 5: LoptRemoveEmptyLoop .. LoptGetInitInfo (0x10b461b0 ..) ---- */
#define IS_SYMREF(t)  ((1 << (t)->u.h.kind) & TK_SYMREF_MASK)
#define IS_MEMREF(t)  ((1 << (t)->u.h.kind) & TK_MEMREF_MASK)
#define NEXT_BLOCK(b) ((BLOCK*)(b)->n.next)
#define FINALCTL      LoptFinalValueLoopControl
// unlink an instruction from the stream without clearing its links (the original's inline delink)
#define TUP_DELINK(t) ((t)->u.ins.prev->u.h.next = (t)->u.h.next, (t)->u.h.next->u.ins.prev = (t)->u.ins.prev)
// conditional branch: has condition-code setters, is OP 0x2c6, or a WVM branch opcode other than four exceptions
#define IS_CBRANCH(b) ((b)->u.br.ccsetters || (b)->u.h.opcode == 0x2c6 \
    || ((b)->u.h.opcode > 0x315 && (b)->u.h.opcode < 0x477 && (b)->u.h.opcode != 0x381 && (b)->u.h.opcode != 0x399 \
        && (b)->u.h.opcode != 0x408 && (b)->u.h.opcode != 0x409))

// 0x10b461b0: delete a loop whose body only steps induction variables toward a region-constant bound
u8 __fastcall LoptRemoveEmptyLoop(GLOOP* loop, FUNC* func)
{
    BLOCK* head = loop->head;
    BLOCK* tail = loop->tail;
    BLOCK* b;
    TUPLE* t = 0;
    TUPLE* src;
    TUPLE* br;
    TUPLE* n;
    TUPLE* u;
    GREDGE* e;
    SYM* sym;

    if (!LoptInductionVariable->head)
        return 0;
    // every instruction in the body must be a loop-optimizer IV update whose value is dead after the loop,
    // up to the loop's compare
    for (b = head; b != NEXT_BLOCK(tail); b = NEXT_BLOCK(b)) {
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;
            if (TUP_GMARK(t) != 4 && TUP_GMARK(t) != 1 && TUP_GMARK(t) != 2 && TUP_GMARK(t) != 0x12)
                goto found;
            if (t->u.instr.dst && LoptIsLoopLiveOut(t->u.instr.dst)) {
                if (t->u.h.opcode != OPASSIGN)
                    goto fail;
                if (!FINALCTL)
                    return 0;
                if (TupCmpLeafs(FINALCTL->u.instr.dst, t->u.instr.dst))
                    goto fail;
            }
        }
    }
found:
    if (t->u.h.opcode != OPCMP)
        goto fail;
    src = t->u.instr.src;
    if (!IS_SYMREF(src) || !SbvTestBit(LoptInductionVariable, src->u.reg.sym->key))
        goto fail;
    if (!LoptIsRegionConstant(src->u.h.next))
        goto fail;
    br = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &br);
    if (br->u.h.kind != TK_BRANCH)
        goto fail;
    for (n = t->u.h.next; TUP_GMARK(n) == 4 && !LoptIsLoopLiveOut(n->u.instr.dst); n = n->u.h.next)
        ;
    if (n != br)
        goto fail;
    for (n = br->u.h.next; n; n = n->u.h.next) {
        if (n->u.h.iflags & 1)
            goto fail;
        if (n->u.h.kind == TK_BLOCK)
            break;
    }
    if (b != tail)
        goto fail;

    // the loop is empty: drop the back edge, the IV update, the compare and the branch
    for (e = tail->n.succs; e; e = e->next_succ)
        if (e->dst == &head->n)
            break;
    GrDeleteEdge(&func->fg->g, e);
    sym = src->u.reg.sym;
    GoptRemoveUse(sym, t);
    GOPT_LIST_POP(SYMX(sym)->uses, u, TUPLE*);
    TUP_DELINK(u);
    TupFree(u);
    GOPT_LIST_POP(SYMX(sym)->defs, u, TUPLE*);
    TUP_DELINK(u);
    TupFree(u);
    TUP_DELINK(t);
    TupFree(t);
    if (PogoFlag)
        PogoTupCondToUncondBranch(br, 0);
    TupFreeList(br->u.br.ccsetters);
    br->u.br.ccsetters = 0;
    TupRemove(br);
    GoptFlowAltered = 1;
    b = NEXT_BLOCK(tail);
    for (n = b->first->u.h.next; n != b->end; n = n->u.h.next)
        if (TUP_GMARK(n) == 1 && n->u.instr.dst->u.reg.sym == sym)
            TUP_GMARK(n) = 0;
    if (loop->count)
        TupFree(loop->count);
    loop->count = 0;
    loop->countCmp = 0;
    loop->subsume = 0;
    // the header's label is no longer a loop target
    *(u32*)((u8*)head->first->u.h.next->u.ins.x24.label + 0x43) &= ~4u;
    return 1;

fail:
    if (FINALCTL) {
        src = FINALCTL->u.instr.src;
        if (IS_SYMREF(src) && src->u.reg.sym->def)
            SduRemoveNoEffectDef(src);
        TUP_DELINK(FINALCTL);
        TupFree(FINALCTL);
    }
    return 0;
}

// 0x10b464d0: nearest value on a's hash-definition chain that is also on b's chain (0 if none)
TUPLE* __fastcall LoptFindCommonBase(TUPLE* a, TUPLE* b)
{
    SBV* sa = SbvCreateInl(8);  // inlined free-list pop (rgbvFreeList[8])
    SBV* sb;
    SYM* sym;

    for (sym = a->u.reg.sym; sym; sym = sym->hsh->srcs->u.reg.sym) {
        SbvSetBitInl(sym->key, sa);
        if (!sym->hsh)
            break;
    }
    sb = SbvCreateInl(8);
    for (sym = b->u.reg.sym; sym; sym = sym->hsh->srcs->u.reg.sym) {
        SbvSetBitInl(sym->key, sb);
        if (!sym->hsh)
            break;
    }
    SbvAnd(sa, sb);
    do {
        if (SbvTestBitCInl(sa, a->u.reg.sym->key))
            break;
        if (!a->u.reg.sym->hsh) {
            a = 0;
            break;
        }
        a = a->u.reg.sym->hsh->srcs;
    } while (a);
    SbvFreeHInl(sa);            // inlined: SbvFreeList call + push on rgbvFreeList[kind]
    SbvFreeHInl(sb);
    return a;
}

// 0x10b466d0: rebuild x's hash expression on top of the common base, folding the parts that differ from t
TUPLE* __fastcall LoptBuildNewCommonBase(TUPLE* common, TUPLE* x, TUPLE* t)
{
    HSH* hsh;
    TUPLE* r;
    TUPLE* other;
    TY ty;

    if (!TupCmpLeafs(common, x))
        return common;
    hsh = x->u.reg.sym->hsh;
    r = LoptBuildNewCommonBase(common, hsh->srcs, t);
    if (!TupCmpLeafs(t, hsh->srcs->u.h.next))
        return r;
    ty = hsh->ty;
    if (!hsh->srcs->u.h.next) {
        other = 0;
    } else if (t->u.h.kind == TK_DATAADDR && hsh->srcs->u.h.next->u.h.kind == TK_DATAADDR
               && t->u.sym.u.sym->base == hsh->srcs->u.h.next->u.sym.u.sym->base) {
        // two addresses in the same object: the difference is a constant
        other = TupMakeIntConst(ty, hsh->srcs->u.h.next->u.sym.u.sym->offset - t->u.sym.u.sym->offset);
    } else if (HshDependsOn(hsh->srcs->u.h.next, t)) {
        other = TupMakeHshSym(OPSUB, ty, hsh->srcs->u.h.next, t);
        SYMX(other->u.reg.sym)->gflags |= 2;
        SbvSetBit(other->u.reg.sym->key, LoptRegionConstant);
    } else {
        other = hsh->srcs->u.h.next;
    }
    return LoptMakeIVorRC(ty, LoptTranslateOpcode(hsh->opcode), r, other);
}

// 0x10b467d0: find (or regenerate in the landing pad) an IV on a common base for the difference expression e
TUPLE* __fastcall LoptGetCommonBase(TUPLE* e, TUPLE* cand, TUPLE* x, TUPLE* step, u32 op, GLOOP* loop, FUNC* func)
{
    TUPLE* nb;
    TUPLE* t;
    SYM* sym;
    TY ty;
    int k;

    switch (e->u.h.opcode) {
    case OPASSIGN:
        k = e->u.instr.src->u.h.kind;
        break;
    case 0x293:
        if (!((1 << e->u.instr.src->u.h.kind) & 0x18))
            return 0;
        if (!HshDependsOn(x, cand))
            return 0;
        ty = cand->u.h.type;
        sym = cand->u.reg.sym;
        nb = cand;
        goto have;
    case OPSUB:
        if (!((1 << e->u.instr.src->u.h.kind) & 0x18))
            return 0;
        k = e->u.instr.src->u.h.next->u.h.kind;
        break;
    default:
        return 0;
    }
    if (!((1 << k) & 0x18))
        return 0;
    t = LoptFindCommonBase(cand, x);
    if (!t)
        return 0;
    nb = LoptBuildNewCommonBase(t, cand, e->u.instr.src);
    sym = nb->u.reg.sym;
    ty = nb->u.h.type;
have:
    if (!sym)
        return 0;
    if (!SYMX(sym)->defs)
        return LoptRegenIV(nb, ty, step, op, cand->u.reg.sym, 1, loop, func);
    for (t = loop->pad->first->u.h.next; t != loop->pad->end; t = t->u.h.next)
        if (t->u.h.opcode == OPASSIGN && !TupCmpLeafs(nb, t->u.instr.dst))
            return t;
    return 0;
}

// 0x10b468f0: materialize nb in the landing pad and give it an increment beside each def of sym
TUPLE* __fastcall LoptRegenIV(TUPLE* nb, u16 ty, TUPLE* step, u32 op, SYM* sym, int addCand, GLOOP* loop, FUNC* func)
{
    SYM* nbsym = nb->u.reg.sym;
    TUPLE* init = 0;
    TUPLE* m1;
    TUPLE* m2;
    TUPLE* r;
    TUPLE* inc;
    TUPLE* d;
    SYM* tmpSym;
    GOPTLIST* n;

    // bracket the new code with two block markers so it can be optimized as a range
    m1 = TupAlloc(TK_BLOCK);                                   // inlined TupMakeBlock
    m1->u.h.opcode = OPBLOCK;
    m1->u.ins.line = 0;
    m1->u.ins.prev = GoptLandingPad->u.ins.prev;               // inlined TupInsertBefore
    GoptLandingPad->u.ins.prev = m1;
    m1->u.h.next = GoptLandingPad;
    m1->u.ins.prev->u.h.next = m1;
    TupMakeUnary(OPASSIGN, ty, nb, LoptGenExpression(ty, nb, GoptLandingPad, 0), TupInsertBefore, GoptLandingPad);
    m2 = TupAlloc(TK_BLOCK);
    m2->u.h.opcode = OPBLOCK;
    m2->u.ins.line = 0;
    m2->u.ins.prev = GoptLandingPad->u.ins.prev;
    GoptLandingPad->u.ins.prev = m2;
    m2->u.h.next = GoptLandingPad;
    m2->u.ins.prev->u.h.next = m2;
    LoptOptimizeLandingPadRange(m1, m2, loop, func);
    if (addCand) {
        init = m2->u.ins.prev;
        LoptAddCandidate(init);
        nb = init->u.instr.dst;
    }
    if (m1->u.ins.prev)                                       // inlined TupUnlink
        m1->u.ins.prev->u.h.next = m1->u.h.next;
    if (m1->u.h.next)
        m1->u.h.next->u.ins.prev = m1->u.ins.prev;
    m1->u.ins.prev = 0;
    m1->u.h.next = 0;
    TupFree(m1);
    if (m2->u.ins.prev)
        m2->u.ins.prev->u.h.next = m2->u.h.next;
    if (m2->u.h.next)
        m2->u.h.next->u.ins.prev = m2->u.ins.prev;
    m2->u.ins.prev = 0;
    m2->u.h.next = 0;
    TupFree(m2);
    for (n = SYMX(sym)->defs; n; n = n->next) {
        d = (TUPLE*)n->data;
        tmpSym = SymMakeTmpReg(ty);                            // inlined TupMakeTmpReg/TupAlloc
        r = TupSizeFreeList[0x20];
        if (r)
            TupSizeFreeList[0x20] = r->u.h.next;
        else if ((r = TupSizeFreeList[0x24]) != 0)
            TupSizeFreeList[0x24] = r->u.h.next;
        else {
            r = (TUPLE*)getmem(0, 0x20);
            r->u.h.kind = TK_REG;
            goto haveReg;
        }
        memset(r, 0, 0x20);
        r->u.h.kind = TK_REG;
    haveReg:
        r->u.h.type = ty;
        r->u.reg.sym = tmpSym;
        r->u.reg.reg = tmpSym;
        r->u.h.opcode = OPREG;
        inc = TupMakeBinary(op, ty, r, nb, step, TupInsertAfter, d);
        r->u.reg.sym->def = inc;
        TUP_GMARK(inc) = 4;
        if (!GoptListNextAvail) {                              // inlined GoptListAlloc
            GOPTLIST* p;
            GOPTLIST* end;
            GoptListNextAvail = (GOPTLIST*)getmem(5, 0xff8);
            end = (GOPTLIST*)((char*)GoptListNextAvail + 0xfe0);
            for (p = GoptListNextAvail; p < end; p = (GOPTLIST*)((char*)p + 0x10))
                p->next = (GOPTLIST*)((char*)p + 0x10);
            p->next = 0;
        }
        {
            GOPTLIST* n_;
            n_ = GoptListNextAvail;
            GoptListNextAvail = n_->next;
            n_->data = (void*)inc;
            n_->next = SYMX(nbsym)->uses;
            SYMX(nbsym)->uses = n_;
        }
        inc = TupMakeUnary(OPASSIGN, ty, nb, inc->u.instr.dst, TupInsertAfter, inc);
        TUP_GMARK(inc) = 4;
        if (!GoptListNextAvail) {
            GOPTLIST* p;
            GOPTLIST* end;
            GoptListNextAvail = (GOPTLIST*)getmem(5, 0xff8);
            end = (GOPTLIST*)((char*)GoptListNextAvail + 0xfe0);
            for (p = GoptListNextAvail; p < end; p = (GOPTLIST*)((char*)p + 0x10))
                p->next = (GOPTLIST*)((char*)p + 0x10);
            p->next = 0;
        }
        {
            GOPTLIST* n_;
            n_ = GoptListNextAvail;
            GoptListNextAvail = n_->next;
            n_->data = (void*)inc;
            n_->next = SYMX(nbsym)->defs;
            SYMX(nbsym)->defs = n_;
        }
    }
    return init;
}

// 0x10b46bc0: is a use or def of x between the two increments (whichever comes first, exclusive)?
NOINL u8 __fastcall LoptCombineInterf(TUPLE* a, TUPLE* b, TUPLE* x)
{
    TUPLE* lo;
    TUPLE* hi;
    if (GoptInstrDominates(b, a)) {
        lo = b;
        hi = a;
    } else {
        lo = a;
        hi = b;
    }
    lo = lo->u.h.next->u.h.next;
    if (lo == hi)
        return 0;
    return (u8)(ItfUseOrDefInRange(lo, hi->u.ins.prev, x) != 0);
}

// 0x10b46c00: merge induction variables that step together (same step, opcode and block) into one
// Inlined GoptListAlloc refill + push, as the original emits at each push site.
#define LOPT_PUSH_INL(head, x) do {                                                        \
    if (!GoptListNextAvail) {                                                              \
        GOPTLIST* p_; GOPTLIST* end_;                                                      \
        GoptListNextAvail = (GOPTLIST*)getmem(5, 0xff8);                                    \
        end_ = (GOPTLIST*)((char*)GoptListNextAvail + 0xfe0);                               \
        for (p_ = GoptListNextAvail; p_ < end_; p_ = (GOPTLIST*)((char*)p_ + 0x10))          \
            p_->next = (GOPTLIST*)((char*)p_ + 0x10);                                       \
        p_->next = 0;                                                                       \
    }                                                                                       \
    { GOPTLIST* n_ = GoptListNextAvail; GoptListNextAvail = n_->next;                       \
      n_->data = (void*)(x); n_->next = (head); (head) = n_; }                              \
} while (0)

u8 __fastcall LoptCombineInductionVariables(GLOOP* loop, FUNC* func)
{
    u8 changed = 0;
    int dummy = 0;
    TUPLE *c1, *c2, *inc1, *inc2, *step1, *step2, *cb, *x1, *x2, *d, *t, *next;
    SYM *s1, *s2;
    BLOCK *blk1, *blk2;
    u32 op1, op2;
    int nuses1, nuses2, done;
    u8 nostep1, nostep2, live1, live2;
    GOPTLIST* n;

    LoptSymWorkListHead = (SYM*)-1;
    LoptSymWorkListTail = (SYM*)-1;
    LoptCandidateList = 0;
    LoptScratchList = 0;
    LoptDeleteList = 0;
    LoptInitList = 0;
    LoptFindCandidates(loop, 4);
    LoptCalcClear();
    for (;;) {
        GOPT_LIST_POP(LoptCandidateList, c1, TUPLE*);
        if (!c1)
            break;
        s1 = c1->u.instr.dst->u.reg.sym;
        inc1 = ((TUPLE*)SYMX(s1)->defs->data)->u.ins.prev;
        nostep1 = !((((TUPLE*)SYMX(s1)->defs->data)->u.instr.src->u.leaf.lflags2 >> 4) & 1);
        op1 = inc1->u.h.opcode;
        step1 = inc1->u.instr.src->u.h.next;
        blk1 = TupFindBlock(inc1);
        nuses1 = 0;
        for (n = SYMX(s1)->uses; n; n = n->next)
            nuses1++;
        live1 = LoptIsLoopLiveOut(c1->u.instr.dst);

        for (;;) {
            GOPT_LIST_POP(LoptCandidateList, c2, TUPLE*);
            if (!c2)
                break;
            s2 = c2->u.instr.dst->u.reg.sym;
            inc2 = ((TUPLE*)SYMX(s2)->defs->data)->u.ins.prev;
            nostep2 = !((((TUPLE*)SYMX(s2)->defs->data)->u.instr.src->u.leaf.lflags2 >> 4) & 1);
            op2 = inc2->u.h.opcode;
            step2 = inc2->u.instr.src->u.h.next;
            done = 0;
            blk2 = TupFindBlock(inc2);
            live2 = LoptIsLoopLiveOut(c2->u.instr.dst);
            if (!TyCompatible(c1->u.h.type, c2->u.h.type) || TupCmpLeafs(step1, step2) || op1 != op2 || blk1 != blk2
                || (live1 && live2) || (nostep1 && nostep2))
                goto reject;
            nuses2 = 0;
            for (n = SYMX(s2)->uses; n; n = n->next)
                nuses2++;
            if ((nuses1 > nuses2 || live1 || nostep1) && LoptMustBeInductionVariable != s2->key) {
                // keep c1, express c2 through it
                cb = LoptGetCommonBase(LoptCalcBinary(c2->u.instr.src, c1->u.instr.src, OPSUB), c2->u.instr.dst,
                                       c1->u.instr.dst, step2, op2, loop, func);
                if (cb && !live1 && !live2 && !nostep1 && !nostep2)
                    goto common;
                d = LoptDiffToConst(LoptCalcBinary(c2->u.instr.src, c1->u.instr.src, OPSUB));
                if (!d || live2 || nostep2 || LoptCombineInterf(inc2, inc1, c2->u.instr.dst))
                    goto reject;
                LoptReplaceInductionVariable(loop, c1, c2, d, &nuses1);
                changed = 1;
                continue;
            }
            if (LoptMustBeInductionVariable == s1->key)
                goto reject;
            // keep c2, express c1 through it
            cb = LoptGetCommonBase(LoptCalcBinary(c1->u.instr.src, c2->u.instr.src, OPSUB), c1->u.instr.dst,
                                   c2->u.instr.dst, step1, op1, loop, func);
            if (cb && !live1 && !live2 && !nostep1 && !nostep2)
                goto common;
            d = LoptDiffToConst(LoptCalcBinary(c1->u.instr.src, c2->u.instr.src, OPSUB));
            if (!d || live1 || nostep1 || LoptCombineInterf(inc2, inc1, c1->u.instr.dst))
                goto reject;
            LoptReplaceInductionVariable(loop, c2, c1, d, &nuses2);
            changed = 1;
            // c1 is gone: park c2 and the rest and start over
            LOPT_PUSH_INL(LoptScratchList, c2);
            for (;;) {
                GOPT_LIST_POP(LoptCandidateList, c2, TUPLE*);
                if (!c2)
                    break;
                LOPT_PUSH_INL(LoptScratchList, c2);
            }
            break;

        common:
            // both are rebased on the common IV cb
            x1 = TupCopy(LoptCalcBinary(c1->u.instr.src, cb->u.instr.src, OPSUB));
            x2 = TupCopy(LoptCalcBinary(c2->u.instr.src, cb->u.instr.src, OPSUB));
            if ((x1->u.h.opcode == OPASSIGN || x1->u.h.opcode == 0x293)
                && (x2->u.h.opcode == OPASSIGN || x2->u.h.opcode == 0x293)) {
                if (x1->u.h.opcode == OPASSIGN) {
                    LoptReplaceInductionVariable(loop, cb, c1, x1->u.instr.src, &dummy);
                    changed = 1;
                    done = 1;
                }
                if (x2->u.h.opcode == OPASSIGN) {
                    LoptReplaceInductionVariable(loop, cb, c2, x2->u.instr.src, &dummy);
                    done = 1;
                    changed = 1;
                }
                while ((t = LoptGetCandidate()) != 0)
                    LoptAddScratch(t);
            }
            TupFree(x1);
            TupFree(x2);
            if (done)
                break;
            LoptAddScratch(c2);
            continue;

        reject:
            LOPT_PUSH_INL(LoptScratchList, c2);
        }
        // put the parked candidates back for the next c1
        for (;;) {
            GOPT_LIST_POP(LoptScratchList, c2, TUPLE*);
            if (!c2)
                break;
            LOPT_PUSH_INL(LoptCandidateList, c2);
        }
    }
    LoptCalcClear();
    // drop the scratch computations (mark 9) left in the landing pad
    for (t = loop->pad->first->u.h.next; t != loop->pad->end; t = next) {
        next = t->u.h.next;
        if (TUP_GMARK(t) == 9) {
            TUP_DELINK(t);
            TupFree(t);
        }
    }
    return changed;
}

// 0x10b47420: in leaf's use list, replace the use by `old` with `new`
void __fastcall LoptUpdateUseInAddressMode(TUPLE* leaf, TUPLE* old, TUPLE* new_)
{
    GOPTLIST* n;
    if (leaf && leaf->u.h.kind == TK_SYM) {
        for (n = SYMX(leaf->u.reg.sym)->uses; n; n = n->next) {
            if (n->data == old) {
                n->data = new_;
                return;
            }
        }
    }
}

// 0x10b47450: expand an address-mode memref back into explicit adds/multiplies before `where`
__declspec(noinline) void __fastcall LoptUpdateUseInAddressMode(TUPLE* leaf, TUPLE* old, TUPLE* new_);
TUPLE* __fastcall LoptGenAddressModeExpression(TUPLE* mem, TUPLE* where)
{
    TUPLE* t = 0;
    TUPLE* c;
    TUPLE* base;
    TUPLE* idx;
    TY ty;

    switch (mem->u.h.opcode) {
    case OPBASED:
        base = mem->u.mem.base;
        ty = base->u.h.type;
        c = LoptGenAddressModeExpressionCommon(where, mem, ty);
        if (c) {
            t = TupMakeHshBinary(OPADD, ty, base, c, TupInsertBefore, where);
            LoptUpdateUseInAddressMode(base, where, t);
            if (base->u.leaf.lflags & 0x40)
                TupVolatilize(t, 0);
            base = t->u.instr.dst;
        }
        return TupCopy(base);
    case OPINDEXED:
        idx = mem->u.mem.index;
        ty = idx->u.h.type;
        base = mem->u.mem.base;
        c = LoptGenAddressModeExpressionCommon(where, mem, ty);
        if (c) {
            t = TupMakeHshBinary(OPADD, ty, base, c, TupInsertBefore, where);
            LoptUpdateUseInAddressMode(base, where, t);
            if (base->u.leaf.lflags & 0x40)
                TupVolatilize(t, 0);
            base = t->u.instr.dst;
        }
        if (mem->u.leaf.lflags & 0xf) {
            t = TupMakeHshBinary(OPMUL, ty, idx, TupMakeIntConst(ty, (i64)1 << (mem->u.leaf.lflags & 0xf)),
                                 TupInsertBefore, where);
            LoptUpdateUseInAddressMode(idx, where, t);
            if (TupHasVolatile(idx))
                TupVolatilize(t, 0);
            idx = t->u.instr.dst;
        }
        t = TupMakeHshBinary(OPADD, ty, idx, base, TupInsertBefore, where);
        LoptUpdateUseInAddressMode(idx, where, t);
        LoptUpdateUseInAddressMode(base, where, t);
        return TupCopy(t->u.instr.dst);
    case OPSCALED:
        idx = mem->u.mem.index;
        ty = idx->u.h.type;
        c = LoptGenAddressModeExpressionCommon(where, mem, ty);
        if (mem->u.leaf.lflags & 0xf) {
            t = TupMakeHshBinary(OPMUL, ty, idx, TupMakeIntConst(ty, (i64)1 << (mem->u.leaf.lflags & 0xf)),
                                 TupInsertBefore, where);
            LoptUpdateUseInAddressMode(idx, where, t);
            if (idx->u.leaf.lflags & 0x40)
                TupVolatilize(t, 0);
            idx = t->u.instr.dst;
        }
        if (!c)
            return TupCopy(t->u.instr.dst);     // (t is 0 when the scale is 1 too: never happens)
        t = TupMakeHshBinary(OPADD, ty, idx, c, TupInsertBefore, where);
        LoptUpdateUseInAddressMode(idx, where, t);
        return TupCopy(t->u.instr.dst);
    default:
        Nerrors++;
        fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\globlopt.c", 0x2f45);
        return 0;
    }
}

// 0x10b476a0: the symbol + displacement part of a memref as one region-constant temp (0 if neither)
TUPLE* __fastcall LoptGenAddressModeExpressionCommon(TUPLE* where, TUPLE* mem, u16 ty)
{
    TUPLE* a = 0;
    TUPLE* c = 0;
    TUPLE* t;
    SYM* sym = mem->u.mem.sym;

    if (sym) {
        // open-coded TupMakeDataAddr
        a = TupAlloc(TK_DATAADDR);
        a->u.h.opcode = SymAddressOpcode[sym->kind];
        a->u.h.type = TyPtrType;
        a->u.sym.u.sym = sym;
    }
    if (mem->u.mem.disp) {
        // open-coded TupMakeIntConst (TupAlloc(7) + TupFixIval)
        c = TupAlloc(TK_ICONST);
        c->u.h.opcode = OPICONST;
        c->u.h.type = ty;
        c->u.icon.value = TupFixIval(mem->u.mem.disp, ty);
    }
    if (!a)
        return c;
    if (!c)
        return a;
    t = TupMakeHshBinary(OPADD, ty, a, c, TupInsertBefore, where)->u.instr.dst;
    SYMX(t->u.reg.sym)->gflags |= 2;
    SbvSetBitGInl(t->u.reg.sym->key, LoptRegionConstant);
    return t;
}

// 0x10b477a0: can the IV use `leaf` (= base op other) fold into memref mem? With doit, rewrite it
u8 __fastcall LoptFoldIntoAddressMode(TUPLE* instr, TUPLE* mem, TUPLE* leaf, u32 op, TUPLE* base, TUPLE* other,
                                      u8 doit)
{
    TUPLE* idx;
    int scale, n;

    if (mem->u.h.opcode == OPINDEXED) {
        if (op == OPADD) {
            if (other->u.h.kind == TK_ICONST) {
                if (doit) {
                    scale = 1;
                    if (mem->u.mem.index->u.reg.sym == leaf->u.reg.sym)
                        scale = 1 << (mem->u.leaf.lflags & 0xf);
                    TupReplaceSrc(instr, leaf, base);
                    mem->u.mem.disp += (int)other->u.icon.value * scale;
                    GoptAddUniqueUse(base->u.reg.sym, instr);
                }
                return 1;
            }
            if (other->u.h.kind == TK_DATAADDR && !mem->u.mem.sym
                && (mem->u.mem.index->u.reg.sym != leaf->u.reg.sym || !(mem->u.leaf.lflags & 0xf))) {
                if (doit) {
                    TupReplaceSrc(instr, leaf, base);
                    mem->u.mem.sym = other->u.sym.u.sym;
                    GoptAddUniqueUse(base->u.reg.sym, instr);
                }
                return 1;
            }
        } else if (op == OPMUL && other->u.h.kind == TK_ICONST) {
            idx = mem->u.mem.base;
            if (leaf->u.reg.sym != idx->u.reg.sym || !(mem->u.leaf.lflags & 0xf)) {
                n = (int)((i64)1 << (mem->u.leaf.lflags & 0xf)) * (int)other->u.icon.value;
                if (n == 1 || n == 2 || n == 4 || n == 8) {
                    if (doit) {
                        if (leaf->u.reg.sym == idx->u.reg.sym) {
                            // the IV is the base register: swap it into the index slot
                            mem->u.mem.base = mem->u.mem.index;
                            mem->u.mem.index = idx;
                        }
                        TupReplaceSrc(instr, leaf, base);
                        mem->u.leaf.lflags ^= (mem->u.leaf.lflags ^ (n < 8 ? n >> 1 : 3)) & 0xf;
                        GoptAddUniqueUse(base->u.reg.sym, instr);
                    }
                    return 1;
                }
            }
        }
    } else if (mem->u.h.opcode == OPBASED) {
        if (op == OPADD) {
            if (IS_SYMREF(other)) {
                // [leaf] -> [other + base]
                if (doit) {
                    TupReplaceSrc(instr, leaf, other);
                    idx = TupAppendSrc(instr, base);
                    mem->u.mem.index = idx;
                    idx->u.leaf.lflags |= 0x20;
                    mem->u.h.opcode = OPINDEXED;
                    GoptAddUniqueUse(idx->u.reg.sym, instr);
                }
                return 1;
            }
            if (other->u.h.kind == TK_ICONST) {
                if (doit) {
                    TupReplaceSrc(instr, leaf, base);
                    mem->u.mem.disp += (int)other->u.icon.value;
                    GoptAddUniqueUse(base->u.reg.sym, instr);
                }
                return 1;
            }
            if (other->u.h.kind == TK_DATAADDR && !mem->u.mem.sym) {
                if (doit) {
                    TupReplaceSrc(instr, leaf, base);
                    mem->u.mem.sym = other->u.sym.u.sym;
                    GoptAddUniqueUse(base->u.reg.sym, instr);
                }
                return 1;
            }
        } else if (op == OPMUL && other->u.h.kind == TK_ICONST) {
            n = (int)other->u.icon.value;
            if (n == 1 || n == 2 || n == 4 || n == 8) {
                if (doit) {
                    TupReplaceSrc(instr, leaf, base);
                    mem->u.leaf.lflags ^= (mem->u.leaf.lflags ^ (n < 8 ? n >> 1 : 3)) & 0xf;
                    mem->u.h.opcode = OPSCALED;
                    mem->u.mem.index = mem->u.mem.base;
                    mem->u.mem.base = 0;
                    GoptAddUniqueUse(base->u.reg.sym, instr);
                }
                return 1;
            }
        }
    }
    return 0;
}

/* rebuild a memref whose base or index register is an induction variable as one computed base register
 * (written twice inline in LoptBuildAddressModes's second phase) */
#define LOPT_REBUILD_MEM(m, where)                                                                           \
    do {                                                                                                      \
        TUPLE* b_ = (m)->u.mem.base;                                                                          \
        TUPLE* i_ = (m)->u.mem.index;                                                                         \
        if ((b_ && IS_SYMREF(b_) && SbvTestBit(LoptInductionVariable, b_->u.reg.sym->key))                    \
            || (i_ && IS_SYMREF(i_) && SbvTestBit(LoptInductionVariable, i_->u.reg.sym->key))) {              \
            TUPLE* e_ = LoptGenAddressModeExpression((m), (where));                                           \
            (m)->u.h.opcode = OPBASED;                                                                        \
            e_->u.leaf.lflags |= 0x20;                                                                        \
            (m)->u.mem.sym = 0;                                                                               \
            if ((m)->u.mem.base)                                                                              \
                TupFree((m)->u.mem.base);                                                                     \
            if ((1 << e_->u.h.kind) & TK_LEAF_MASK) {                                                         \
                if (e_->u.leaf.lflags & 0x10)                                                                 \
                    e_ = TupCopy(e_);                                                                         \
                e_->u.leaf.lflags |= 0x10;                                                                    \
            }                                                                                                 \
            (m)->u.mem.base = e_;                                                                             \
            if ((m)->u.mem.index)                                                                             \
                TupFree((m)->u.mem.index);                                                                    \
            (m)->u.leaf.lflags &= 0xf0;                                                                       \
            (m)->u.mem.index = 0;                                                                             \
            (m)->u.mem.disp = 0;                                                                              \
        }                                                                                                     \
    } while (0)

// 0x10b47a90: fold derived induction variables (iv = base op rc) back into the address modes that use them
void __fastcall LoptBuildAddressModes(GLOOP* loop)
{
    TUPLE *c, *base, *rc, *u, *l, *other, *ea, *mem, *assignUse, *cmpUse, *v, *b, *t, *n2;
    TUPLE *canonIV, *canonScale, *canonAdd;
    SYM *ivsym, *basesym, *hv, *rs;
    HSH* hsh;
    HSH* he;
    GOPTLIST *n, *prev;
    u32 op;
    u8 canon, ok;
    TY ty;

    LoptCandidateList = 0;
    LoptScratchList = 0;
    LoptDeleteList = 0;
    LoptInitList = 0;
    LoptSymWorkListHead = (SYM*)-1;
    LoptSymWorkListTail = (SYM*)-1;
    LoptCalcClear();
    LoptFindCandidates(loop, 6);
    for (;;) {
        GOPT_LIST_POP(LoptCandidateList, c, TUPLE*);
        if (!c)
            break;
        ivsym = c->u.instr.dst->u.reg.sym;
        hsh = ivsym->hsh;
        base = hsh->srcs;
        basesym = base->u.reg.sym;
        rc = LoptGetRegionConstantValue(base->u.h.next, loop);
        op = LoptTranslateOpcode(hsh->opcode);
        if (SYMX(basesym)->uses && IS_SYMREF(base) && SbvTestBit(GoptLoopLiveIn, base->u.reg.sym->key)) {
            canon = 0;
        } else {
            // the base is not live into the loop: only a canonical (iv * {1,2,4,8}) + rc form qualifies
            canon = 1;
            if (!LoptGetCanonIV(loop, ivsym, &canonIV, &canonScale, &canonAdd))
                continue;
            if (!IS_SYMREF(canonIV) || !SbvTestBit(GoptLoopLiveIn, canonIV->u.reg.sym->key)
                || !SYMX(canonIV->u.reg.sym)->uses || canonScale->u.h.kind != TK_ICONST)
                continue;
            n2 = (TUPLE*)(int)canonScale->u.icon.value;
            if (n2 != (TUPLE*)1 && n2 != (TUPLE*)2 && n2 != (TUPLE*)4 && n2 != (TUPLE*)8)
                continue;
            canonAdd = LoptCalcRegionConstantValue(canonAdd, loop);
            if (canonAdd->u.h.kind != TK_ICONST && canonAdd->u.h.kind != TK_DATAADDR && IS_SYMREF(canonAdd)
                && (t = canonAdd->u.reg.sym->def) != 0) {
                if (t->u.h.opcode != OPADD)
                    continue;
                l = t->u.instr.src;
                if (!((1 << l->u.h.kind) & 0x1e) || l->u.h.next->u.h.kind != TK_ICONST) {
                    if (!((1 << l->u.h.next->u.h.kind) & 0x1e) || l->u.h.kind != TK_ICONST)
                        continue;
                }
            }
        }

        // every use of the IV must fold: at most one copy out, at most one compare, the rest address modes
        assignUse = 0;
        cmpUse = 0;
        ok = 1;
        if (SYMX(ivsym)->uses) {
            for (n = SYMX(ivsym)->uses; n && ok; n = n->next) {
                u = (TUPLE*)n->data;
                if (TUP_GMARK(u) == 4)
                    continue;
                if ((u->u.h.opcode == OPASSIGN || u->u.h.opcode == 0x28a) && IS_SYMREF(u->u.instr.src)
                    && u->u.instr.src->u.reg.sym == ivsym) {
                    if (assignUse || (SYMX(basesym)->gflags & 1)
                        || (IS_MEMREF(u->u.instr.dst) && u->u.instr.dst->u.mem.index
                            && u->u.instr.dst->u.mem.index->u.reg.sym == ivsym))
                        ok = 0;
                    assignUse = u;
                    continue;
                }
                if (u->u.h.opcode == OPCMP) {
                    l = u->u.instr.src;
                    if (LoptIsRegionConstant(l->u.h.next)) {
                        v = LoptCalcRegionConstantValue(l->u.h.next, loop);
                        if (v->u.h.kind == TK_ICONST && rc->u.h.kind == TK_ICONST) {
                            t = TupFindUseSym(u, u->u.instr.dst->u.reg.sym, 0);
                            if (LoptCompareFoldable(u, v, rc, op,
                                                    t->u.h.kind == TK_BRANCH ? t->u.h.type & 0xf : t->u.q.cc))
                                continue;
                        }
                        if (op == OPADD && v->u.h.kind == TK_DATAADDR && rc->u.h.kind == TK_DATAADDR
                            && v->u.sym.u.sym->base == rc->u.sym.u.sym->base)
                            continue;
                    }
                    if (IS_SYMREF(l) && l->u.reg.sym == ivsym) {
                        if (cmpUse || (SYMX(basesym)->gflags & 1))
                            ok = 0;
                        cmpUse = u;
                        continue;
                    }
                }
                if (TY_CLASS(u->u.h.type) == TYC_BLOCK || TY_CLASS(u->u.h.type) == TYC_BLOCK7) {
                    ok = 0;
                    break;
                }
                if (u->u.h.opcode == OPADD && TY_SIZE(u->u.h.type) == 4) {
                    // iv + x: turn it into a lea of an effective address
                    for (l = u->u.instr.src; l; l = l->u.h.next) {
                        if (IS_SYMREF(l) && l->u.reg.sym == ivsym && !(l->u.leaf.lflags & 0x20)) {
                            other = u->u.instr.src;
                            if (other == l)
                                other = other->u.h.next;
                            ea = LoptFoldToEa(l, other);
                            if (ea) {
                                u->u.h.opcode = 0x29b;
                                TupRemoveSrc(u, l);
                                TupReplaceSrc(u, other, ea);
                            }
                            break;
                        }
                    }
                }
                for (l = u->u.instr.src; l; l = l->u.h.next) {
                    if (IS_SYMREF(l) && l->u.reg.sym == ivsym) {
                        if (l->u.leaf.lflags & 0x20) {
                            TupFindMemRef(u, l, &mem);
                            if (LoptFoldIntoAddressMode(u, mem, l, op, base, rc, 0))
                                continue;
                        }
                        ok = 0;
                    }
                }
            }
            if ((cmpUse && (!assignUse || cmpUse->u.ins.prev != assignUse
                            || TupCmpLeafs(assignUse->u.instr.src, cmpUse->u.instr.src)))
                || !ok) {
                LoptUndoOplea(ivsym);
                continue;
            }
        }

        // rewrite every use
        for (;;) {
            GOPT_LIST_POP(SYMX(ivsym)->uses, u, TUPLE*);
            if (!u)
                break;
            if (TUP_GMARK(u) == 4) {
                // the IV's own increment pair: drop it and its def record
                prev = 0;
                for (n = SYMX(ivsym)->defs; n; prev = n, n = n->next) {
                    if (n->data == u->u.h.next) {
                        if (prev)
                            prev->next = n->next;
                        else
                            SYMX(ivsym)->defs = n->next;
                        break;
                    }
                }
                t = u->u.h.next;
                TUP_DELINK(t);
                TupFree(t);
                TUP_DELINK(u);
                TupFree(u);
            } else if ((u->u.h.opcode == OPASSIGN || u->u.h.opcode == 0x28a) && IS_SYMREF(l = u->u.instr.src)
                       && l->u.reg.sym == ivsym) {
                // copy out: recompute base op rc in place
                ty = assignUse->u.h.type;
                if (op < 0x2b7 || op > 0x2bc) {
                    HshMakeSrcList(2, base, rc);
                    {
                        unsigned key = HshGetKey(op, ty);
                        he = HshFindEntry(key, op, ty);
                        if (!he)
                            he = HshInsertEntry(key, op, ty);
                    }
                    hv = he->var;
                } else {
                    hv = HshEnterAssertion(op, ty, base, rc);
                }
                t = TupMakeSym(OPLOCAL, ty, hv);    // inlined TupAlloc(2)
                HshUpdateKillLists(hv);
                t = TupMakeBinary(op, ty, t, base, rc, TupInsertBefore, assignUse);
                TupReplaceSrc(assignUse, l, t->u.instr.dst);
                GOPT_LIST_PUSH(SYMX(basesym)->uses, t);
                GOPT_LIST_PUSH(LoptScratchList, u);
            } else if (u->u.h.opcode == OPCMP) {
                if (cmpUse == u) {
                    TupReplaceSrc(u, u->u.instr.src, assignUse->u.instr.dst);
                    l = assignUse->u.instr.dst;
                    if (IS_SYMREF(l) && SbvTestBit(LoptInductionVariable, l->u.reg.sym->key))
                        GOPT_LIST_PUSH(SYMX(l->u.reg.sym)->uses, u);
                    GOPT_LIST_PUSH(LoptScratchList, u);
                } else {
                    // compare against a region constant: fold the IV's derivation into the bound
                    v = LoptCalcRegionConstantValue(u->u.instr.src->u.h.next, loop);
                    b = base;
                    if ((TY_CLASS(u->u.h.type) == TYC_INT) != (TY_CLASS(base->u.h.type) == TYC_INT)) {
                        b = TupCopy(base);
                        b->u.h.type = ((base->u.h.type ^ u->u.h.type) & 0x0fff) ^ u->u.h.type;
                    }
                    LoptCompareFold(u, v, rc, op, b);
                }
            } else {
                for (l = u->u.instr.src; l; l = t) {
                    t = l->u.h.next;
                    if (IS_SYMREF(l) && l->u.reg.sym == ivsym) {
                        TupFindMemRef(u, l, &mem);
                        LoptFoldIntoAddressMode(u, mem, l, op, base, rc, 1);
                        GOPT_LIST_PUSH(LoptScratchList, u);
                    }
                }
            }
        }
        SduRemoveNoEffect(c, 1);

        // make sure the region constant (and, for the canonical form, the base) is computed in the landing pad
        if (rc->u.h.kind == TK_SYM && (rs = rc->u.reg.sym) != 0
            && ((SYMX(rs)->gflags & 2) || SbvTestBit(GoptLoopHoisted, rs->key))) {
            for (t = loop->pad->first; t != loop->pad->end->u.h.next; t = t->u.h.next)
                if ((t->u.h.iflags & 1) && (TupFindSrcSym(t, rs) || TupFindDstSym(t, rs)))
                    goto rcDone;
            TupMakeUnary(OPASSIGN, rc->u.h.type, rc, LoptGenExpression(rc->u.h.type, rc, GoptLandingPad, 0),
                         TupInsertBefore, GoptLandingPad);
        }
    rcDone:
        if (canon) {
            for (t = loop->pad->first; t != loop->pad->end->u.h.next; t = t->u.h.next)
                if ((t->u.h.iflags & 1) && (TupFindSrcSym(t, basesym) || TupFindDstSym(t, basesym)))
                    goto baseDone;
            t = TupMakeUnary(OPASSIGN, base->u.h.type, base,
                             LoptGenExpression(base->u.h.type, base, GoptLandingPad, 0), TupInsertBefore,
                             GoptLandingPad);
        baseDone:
            GOPT_LIST_PUSH(LoptCandidateList, t);
        }
    }

    // second phase: turn the rewritten memrefs back into plain based addressing where an IV remains
    for (;;) {
        GOPT_LIST_POP(LoptScratchList, t, TUPLE*);
        if (!t)
            break;
        TupDetachInstrMemRefRegs(t);
        switch (t->u.h.opcode) {
        case 0x28a:
        case OPASSIGN:
        case 0x28e:
            mem = t->u.instr.dst;
            if (IS_MEMREF(mem))
                LOPT_REBUILD_MEM(mem, t);
            if (!IS_MEMREF(t->u.instr.src))
                break;
            /* fall through */
        case OPLOAD:
            mem = t->u.instr.src;
            LOPT_REBUILD_MEM(mem, t);
            break;
        case 0x29b:
            TupReplaceSrc(t, t->u.instr.src, LoptGenAddressModeExpression(t->u.instr.src, t));
            t->u.h.opcode = OPASSIGN;
            break;
        case OPCMP:
            break;
        default:
            Nerrors++;
            fatal(1, L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\globlopt.c", 0x3237);
        }
        TupAttachInstrMemRefRegs(t);
        GoptRehashLexicalHelper(t, 1, 0, 0, 0);
    }
    GdfRemoveDeadStores(loop->pad, LoptGetLastBlock(loop));
    GoptIgnoreIncrements = 0;
    LoptCalcClear();
}
#undef LOPT_REBUILD_MEM

// 0x10b48940: is sym = (iv << k | iv * k) + rc with iv a plain IV? Returns its iv, scale and addend
NOINL int __fastcall LoptGetCanonIV(GLOOP* loop, SYM* sym, TUPLE** iv, TUPLE** scale, TUPLE** add)
{
    HSH* h = sym->hsh;
    TUPLE* s;
    TUPLE* ivsrc;
    HSH* h2;
    if ((h->opcode == 0x2b2 || h->opcode == 0x2b3) && IS_SYMREF(h->srcs)
        && SbvTestBit(LoptInductionVariable, h->srcs->u.reg.sym->key)) {
        s = h->srcs;
        h2 = h->srcs->u.reg.sym->hsh;
        *add = s->u.h.next;
        if (h2 && !h2->srcs->u.reg.sym->hsh && h2->opcode == 0x2b4) {
            ivsrc = h2->srcs;
            *iv = ivsrc;
            *scale = ivsrc->u.h.next;
            return 1;
        }
    }
    return 0;
}

// 0x10b489d0: first instruction in [from, to] that uses or defines leaf's symbol (0 if none)
NOINL TUPLE* __fastcall LoptUseOrDefInRange(TUPLE* leaf, TUPLE* from, TUPLE* to)
{
    SYM* sym = leaf->u.reg.sym;
    TUPLE* end = to->u.h.next;
    for (; from != end; from = from->u.h.next) {
        if (from->u.h.iflags & 1) {
            if (TupFindSrcSym(from, sym))
                return from;
            if (TupFindDstSym(from, sym))
                return from;
        }
    }
    return 0;
}

// 0x10b48a10: undo the lea folding (opcode 0x29b) on every use of sym
void __fastcall LoptUndoOplea(SYM* sym)
{
    GOPTLIST* n = SYMX(sym)->uses;
    TUPLE* t;
    while (n) {
        GOPTLIST* p = n;
        n = n->next;
        t = (TUPLE*)p->data;
        if (!t)
            return;
        if (t->u.h.opcode == 0x29b) {
            TupReplaceSrc(t, t->u.instr.src, LoptGenAddressModeExpression(t->u.instr.src, t));
            t->u.h.opcode = OPASSIGN;
        }
    }
}

// 0x10b48a50: can compare `cmp` (iv against constant a) be rewritten on the base after undoing (op, b)?
int __fastcall LoptCompareFoldable(TUPLE* cmp, TUPLE* a, TUPLE* b, u32 op, u8 cc)
{
    int av, bv, v;
    TY ty;
    u8 kind;

    av = (int)a->u.icon.value;
    bv = (int)b->u.icon.value;
    ty = a->u.h.type;
    kind = a->u.h.kind;
    // unsigned compare of a signed operand under a signed condition: no
    if ((cmp->u.h.type & 0xf000) == 0x2000 && (cmp->u.instr.src->u.h.type & 0xf000) == 0x1000 && cc >= CC_LT
        && cc <= CC_GE)
        return 0;
    switch (op) {
    case OPADD:
        if (!((1 << kind) & 0x18)) {
            v = (int)TupFixIval(av - bv, ty);
            // an ordered compare must not wrap when the addend is taken off
            if (cc >= CC_LT && cc <= CC_GE) {
                if ((ty & 0xf000) == 0x1000) {
                    if (bv > 0)
                        return v < av;
                    return v > av;
                }
                if (bv > 0)
                    return (unsigned)v < (unsigned)av;
                return (unsigned)av < (unsigned)v;
            }
        }
        break;
    case OPMUL:
        if (av % bv) {
            if (cc < CC_LT)
                return 0;
            if (cc > CC_GE)
                return 0;
        }
        break;
    default:
        return 0;
    }
    return 1;
}

// 0x10b48b50: rewrite `cmp iv, a` as `cmp newsrc, a undone by (op, b)`
void __fastcall LoptCompareFold(TUPLE* cmp, TUPLE* a, TUPLE* b, u32 op, TUPLE* newsrc)
{
    int av, bv, v;
    u8 cc;
    TUPLE* br;
    TUPLE* c;
    TY ty;

    if (a->u.h.kind == TK_ICONST) {
        av = (int)a->u.icon.value;
        bv = (int)b->u.icon.value;
    } else {
        av = a->u.sym.u.sym->offset;
        bv = b->u.sym.u.sym->offset;
    }
    br = TupFindUseSym(cmp, cmp->u.instr.dst->u.reg.sym, 0);
    cc = br->u.h.kind == TK_BRANCH ? br->u.h.type & 0xf : br->u.q.cc;
    if (op == OPADD) {
        v = av - bv;
    } else {
        // round the quotient so that the compare keeps its outcome
        v = av / bv;
        if (av % bv) {
            if (cc != CC_LT && cc <= CC_LE)
                v = v - 1;
            else
                v = v + 1;
        }
    }
    ty = cmp->u.instr.src->u.h.next->u.h.type;
    c = TupMakeIntConst(ty, v);     // inlined TupAlloc(7) + TupFixIval
    TupReplaceSrc(cmp, cmp->u.instr.src->u.h.next, c);
    TupReplaceSrc(cmp, cmp->u.instr.src, newsrc);
    cmp->u.h.type = ((newsrc->u.h.type ^ cmp->u.h.type) & 0x0fff) ^ newsrc->u.h.type;
    GoptAddUniqueUse(newsrc->u.reg.sym, cmp);
}

// 0x10b48c40: an effective address for x + leaf (0 when leaf is of no foldable kind)
TUPLE* __fastcall LoptFoldToEa(TUPLE* x, TUPLE* leaf)
{
    u32 op = OPBASED;
    SYM* sym = 0;
    int disp = 0;
    TUPLE* base = x;
    TUPLE* index = 0;
    switch (leaf->u.h.kind) {
    case TK_REG:
    case TK_SYM:
        op = OPINDEXED;
        base = leaf;
        index = x;
        break;
    case TK_DATAADDR:
        sym = leaf->u.sym.u.sym;
        break;
    case TK_ICONST:
        disp = (int)leaf->u.icon.value;
        break;
    default:
        return 0;
    }
    return TupMakeEa(op, 0x1004, sym, disp, base, index);
}

// 0x10b48cc0: copy-propagate and re-optimize the landing pad
void __fastcall LoptOptimizeLandingPadPhase1(GLOOP* loop, FUNC* func)
{
    BLOCK* pad = loop->pad;
    TUPLE* t;
    SBV* avail = SbvCreateInl(8);      // inlined
    SbvCopy(BLK_AVAILIN(pad), avail);
    GoptAvail = avail;
    for (t = pad->first->u.h.next; t != pad->end; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            GoptCopyPropagation(t);
            GoptUpdateAvail(t);
            GoptTupRehash = 0;
        }
    }
    if (GoptAvail)
        SbvFreeHInl(GoptAvail);         // inlined
    GoptOptimizeExpressionRange(pad->first, pad->end, func);
}

// 0x10b48d70: copy-propagate and re-optimize the landing-pad tuples first .. last
void __fastcall LoptOptimizeLandingPadRange(TUPLE* first, TUPLE* last, GLOOP* loop, FUNC* func)
{
    TUPLE* t;
    SBV* avail;
    BLOCK* pad = loop->pad;
    GoptAvail = BLK_AVAILIN(pad);
    avail = SbvCreateInl(8);        // inlined
    SbvCopy(BLK_AVAILIN(pad), avail);
    GoptAvail = avail;
    for (t = first; t != last->u.h.next; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            GoptCopyPropagation(t);
            GoptUpdateAvail(t);
        }
    }
    if (GoptAvail)
        SbvFreeHInl(GoptAvail);     // inlined
    GoptOptimizeExpressionRange(first, last, func);
}

// 0x10b48e20: after the loop passes: share the zero-trip and bottom tests' bound, then rehash the loop
void __fastcall LoptCleanUpLoop(GLOOP* loop, FUNC* func)
{
    BLOCK* pre = loop->prePad;
    BLOCK* b;
    TUPLE *t, *next, *br, *cmp1, *cmp2, *s, *r, *l;
    SYM *dsym, *ssym;
    HSH* h;
    HSHKILL* k;
    SBVITER it;
    unsigned key;

    // the zero-trip test (last instruction before the landing pad) against a nonzero constant: reuse a
    // variable that holds the same value and is the bottom test's operand
    t = pre->end->u.ins.prev;
    if (!t)
        goto ivs;
    while (!(t->u.h.iflags & 1)) {
        if (t->u.h.kind == TK_BLOCK)
            goto ivs;
        t = t->u.ins.prev;
        if (!t)
            goto ivs;
    }
    if (t->u.h.kind != TK_BRANCH || !IS_CBRANCH(t) || (t->u.h.iflags & 8))
        goto ivs;
    cmp1 = t->u.instr.src->u.h.next->u.reg.sym->def;
    if (!cmp1 || cmp1->u.h.opcode != OPCMP)
        goto ivs;
    br = TupFindPrevInstrBB(loop->tail->end);
    if (!br || br->u.h.kind != TK_BRANCH || !IS_CBRANCH(br))
        goto ivs;
    cmp2 = br->u.instr.src->u.h.next->u.reg.sym->def;
    if (!cmp2 || cmp2->u.h.opcode != OPCMP || !TyCompatible(cmp1->u.h.type, 0x1008))
        goto ivs;
    GoptAvail = BLK_AVAILOUT(pre);
    r = 0;
    for (s = cmp1->u.instr.src; s; s = next) {
        next = s->u.h.next;
        if (s->u.h.kind != TK_ICONST || !s->u.icon.value)
            continue;
        for (key = SbvNextEx(GoptAvail, &it); key != (unsigned)-1; key = SbvNextEx(0, &it)) {
            h = SymKeyToSym(key)->hsh;
            if (h->opcode == OPASSIGN) {
                l = h->srcs;
                if (l->u.h.kind == TK_SYM && !TupCmpLeafs(s, l->u.h.next) && LoptIsLoopLiveIn(l)
                    && (!TupCmpLeafs(l, cmp2->u.instr.src) || !TupCmpLeafs(l, cmp2->u.instr.src->u.h.next))) {
                    r = l;
                    break;
                }
                r = 0;
            }
        }
        if (r) {
            t = TupReplaceSrc(cmp1, s, r);
            GoptRehashLexicalHelper(cmp1, 0, 0, 0, 0);
            t->u.h.iflags |= 8;
            break;
        }
    }

ivs:
    if (!LoptInductionVariable->head)
        return;
    {   // codegen 11: inline SbvCreate(8) as LTCG did in the original
        SBV* v_ = rgbvFreeList[8];
        if (v_) {
            rgbvFreeList[8] = *(SBV**)v_;
            *(SBV**)v_ = 0;
        } else
            v_ = (SBV*)getmem(8, 8);
        v_->kind = 8;
        GoptAvail = v_;
    }
    // region-constant assigns in the landing pad become available (constants) or loop region constants
    for (t = loop->pad->first->u.h.next; t != loop->pad->end; t = next) {
        next = t->u.h.next;
        if (t->u.h.opcode == OPASSIGN && LoptIsRegionConstant(t->u.instr.dst)) {
            if (t->u.instr.src->u.h.kind == TK_ICONST)
                GoptUpdateAvail(t);
            else
                SbvSetBit(t->u.instr.dst->u.reg.sym->key, (SBV*)loop->f34);
        }
    }
    for (b = loop->head; b != NEXT_BLOCK(loop->tail); b = NEXT_BLOCK(b))
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
            if (t->u.h.iflags & 1)
                GoptCopyPropagation(t);
    for (b = loop->head; b != NEXT_BLOCK(loop->tail); b = NEXT_BLOCK(b)) {
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.opcode == OPASSIGN && t->u.instr.dst->u.h.kind == TK_SYM
                && t->u.instr.src->u.h.kind == TK_SYM
                && (SYMX(ssym = t->u.instr.src->u.reg.sym)->gflags & 1)) {
                dsym = t->u.instr.dst->u.reg.sym;
                if (SYMX(dsym)->gflags & 1) {
                    dsym->fl7 |= 4;
                } else if (dsym->hsh) {
                    for (k = SYM_KILLS(ssym); k; k = k->next)
                        if (k->killed == dsym)
                            goto killed;
                    HshInsertKill(dsym, ssym);
                }
            }
        killed:
            if (TUP_GMARK(t) == 4) {
                GoptRehashLexicalHelper(t, 1, 0, 0, 0);
                TUP_GMARK(t) = 0;
            } else if (t->u.h.opcode == OPASSIGN && !t->u.ins.x24.hashVar) {
                GoptRehashLexicalHelper(t, 1, 0, 0, 0);
            }
        }
    }
}

// 0x10b49240: remember the landing pad's IV initializations (copies) on the loop
void __fastcall LoptSaveInitInfo(GLOOP* loop)
{
    BLOCK* pad = loop->pad;
    TUPLE* t;
    GOPTLIST* n;
    for (t = pad->first->u.h.next; t != pad->end; t = t->u.h.next) {
        if (t->u.h.opcode == OPASSIGN && IS_SYMREF(t->u.instr.dst)
            && SbvTestBit(LoptInductionVariable, t->u.instr.dst->u.reg.sym->key)) {
            n = (GOPTLIST*)getmem(0xb, 8);
            n->data = TupCopy(t);
            n->next = loop->initInfo;
            loop->initInfo = n;
        }
    }
}

// 0x10b492c0: saved initial value of IV leaf (0 if none)
TUPLE* __fastcall LoptGetInitInfo(TUPLE* leaf, GLOOP* loop)
{
    GOPTLIST* n;
    TUPLE* t;
    for (n = loop->initInfo; n; n = n->next) {
        t = (TUPLE*)n->data;
        if (!TupCmpLeafs(leaf, t->u.instr.dst))
            return t->u.instr.src;
    }
    return 0;
}

#undef IS_SYMREF
#undef IS_MEMREF
#undef NEXT_BLOCK
#undef FINALCTL
#undef TUP_DELINK
#undef IS_CBRANCH

/* ---- not original code ----------------------------------------------------------------------------------------
 * Stand-in caller for the functions other modules call (GlobalOptimize, GoptOptimizeLoopHelper, GoptFindCopyValue,
 * GoptRehashDst, GoptCodeMotionBlock, LurUnroll*, LurProcessIndirInterf), so a tools/ltcg.py build can mark every
 * function --internal and let LTCG pick conventions from real callers. Remove when those modules are linked in. */

#pragma inline_depth(0)
void probe_globlopt(GLOOP* l, FUNC* f, TUPLE* t, BLOCK* b)
{
    LoptInitFunc(f);
    LoptSimpleCopyPropagate(l);
    LoptOptimizeLoop(l, f);
    probe_use((int)LoptGetLastBlock(l));
    probe_use(LoptIsInductionVariable(t));
    probe_use(LoptIsRegionConstant(t));
    probe_use(LoptBlockDominatesAllExits(b, l));
    LoptScratchClear();
    probe_use((int)DisamCalcBinary(t, t, OPSUB, l));
    LoptTermFunc(f);
}
#pragma inline_depth()
