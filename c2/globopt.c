// c2.dll globopt.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\globopt.obj): the global optimizer.
// GlobalOptimize and its Gopt* passes: canonicalization, value numbering (rehash), available expressions, CSE,
// invariant code motion, copy propagation (forward, reverse, single-use), constant folding, compare/branch folding
// and clean-up (docs/c2/opt.md). Functions are in the original's address order (0x10b49300 .. 0x10b562a2), each
// with its VA; status per function in src/c2/globopt.md. Written in six address-range parts and merged; the
// part-local macros and helpers stay next to the functions that use them.
#include "c2.h"
#define ICE_FILE C2_SRCDIR L"globopt.c"

// inline_depth brackets (docs/c2/decomp.md "Levers that worked"): the original keeps these callees out of line
#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

/* ---- module data (.data / .bss), by VA ---- */
int GoptLoopOptimizeThreshold = 100;          // 0x10d0d390
SBV* GoptAvail;                         // 0x10d0d7a0
SBV* GoptLoopAltered;                   // 0x10d0d7a4
SBV* GoptLoopLiveIn;                    // 0x10d0d7a8
SBV* GoptLoopHoisted;                   // 0x10d0d7ac
SBV* GoptLoopLiveOut;                   // 0x10d0d7b0
int GoptLoopUpdateLiveOut;              // 0x10d0d7b4
SBV* GoptLoopLandingPadAvailOut;        // 0x10d0d7b8
SBV* GoptLoopSinkPadAvailOut;           // 0x10d0d7bc
SYM* GoptReverseCopyPropList;           // 0x10d0d7c0 linked through SYM.hshIndirNext (-1 = empty)
SBV* GoptLoopDeadIn;                    // 0x10d0d7c4
GOPTLIST* GoptListNextAvail;            // 0x10d0d7c8
GOPTLIST* GoptExpressionOptimizeList;   // 0x10d0d7cc instructions queued for re-optimisation
GOPTLIST* GoptConstantCompareBlkList;   // 0x10d0d7d0 blocks whose arc GoptRedirectConstantCompareJump moved
SBV* GoptGlobalRefs;                    // 0x10d0d7d4 keys of globals whose initializer is referenced
u8 GoptDoFullRehash;                    // 0x10d0ef8f
u8 GoptAssumesRemoved;                  // 0x10d0f7ba
u8 GoptDeletedLoopLiveInVariable;       // 0x10d0f7bb
u8 GoptDeletedInductionVariableUse;     // 0x10d0f7be
u8 GoptIgnoreIncrements;                // 0x10d0f7bf
u8 GoptInSdsuForm;                      // 0x10d0f7c2
u8 GoptDoRehashEditAssigns;             // 0x10d0f7c3
u8 GoptDoIVCPROPCHECK;                  // 0x10d0f7fe
u8 GoptHasConstantReturnValues;         // 0x10d0f7ff
u8 GoptDoConstantCompare;               // 0x10d0f802
u8 GoptDoBranchFold;                    // 0x10d0f803
u8 GoptDoTMPCPROP;                      // 0x10d0f806
u8 GoptDoICM;                           // 0x10d0f807
u8 GoptDoRCE;                           // 0x10d0f83e redundant-compare elimination
u8 GoptDoCSE;                           // 0x10d0f83f
u8 GoptFlowAltered;                     // 0x10d10fff
BLOCK* GoptInstrBlock;                  // 0x10d12294 the block GoptSetInstrBlock stores
TUPLE* GoptLandingPad;                  // 0x10d12318
int GoptKillCnt;                        // 0x10d1231c bumped per GoptUpdateAvail; SYM.killStamp compares against it
int GoptPass;                           // 0x10d12320 0 simple fold, 1 first block pass, 2 loops, 3 CSE pass
GOPTLIST* GoptTupRehash;                // 0x10d12324
TUPLE* GoptNext;                        // 0x10d12328 next tuple of GoptOptimizeBlock's walk (callees may move it)
SBV* GoptSingleUseCopyPropCandidates;   // 0x10d1232c temps assigned to a user variable (GoptCanonicalize)
// not globopt's, used here: GenFiber (c2.h), UninitVars 0x10d12274 and GdfUserNonEquivBaseSyms (opt.h)

/* ================= part 1 ================= */
// globopt.obj part P1: 0x10b49300 .. 0x10b4a920 (GlobalOptimize .. GoptTrackInitializerReferenced).

/* Reset memallo's kind-k pool as LTCG inlined freemem(k) everywhere in this module. */
#define GOPT_FREEMEM(k) freememInl(k)

/* ======== 10b49300 .. 10b4a920 ======== */

// 10b49300 regs: f esi
void __fastcall GlobalOptimize(FUNC* f)
{
    BLOCK* b;
    BLOCK* next;
    LOOP* loop;

    LineOffset = 0;
    GoptInitFunc(f);
    LineOffset = 0;
    GoptPass = 0;
    GoptSimpleConstantFoldFunc(f);
    if (GoptFlowAltered)
        GoptRebuildFlowGraph(f, 0);
    LineOffset = 0;
    GoptCanonicalize(f);
    LineOffset = 0;

    // functions with __try (or EH without -EHs): give every unaliased scalar a definition at the entry with an
    // OPSIDEEFFECT, so the SSA pass sees the values the handlers can observe; removed again afterwards
    if (!Wvm_flag && ((f->entry->flags & 0x1000)
                      || ((f->flags & FUNCF_EH20) && !(f->flags & FUNCF_EHS)))) {
        TUPLE* entry;
        TUPLE* se;
        SYMPOOL* pool;

        for (entry = ((BLOCK*)f->fg->g.first)->first->u.h.next; entry && entry->u.h.kind != TK_ENTRY;
             entry = entry->u.h.next)
            ;
        se = TupAlloc(TK_EHINSTR);
        se->u.h.iflags |= 1;
        se->u.h.opcode = OPSIDEEFFECT;
        se->u.h.type = 0x8000;
        se->u.ins.line = (u16)LineOffset;
        for (pool = BESymTab->poolHead; pool; pool = pool->next) {
            SYM* s;
            for (s = pool->slot; s < pool->bump; s++) {
                if (s->kind != SK_FREE && !s->base->equivNext
                    && (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA)
                    && (!(s->fl5 & 2) || !(s->fl6 & 0x80))) {
                    TUPLE* l = TupAlloc(TK_SYM);
                    l->u.h.opcode = SymExtractOpcode[s->kind];
                    l->u.h.type = s->ty;
                    l->u.sym.u.sym = s;
                    TupAppendDst(se, l);
                }
            }
        }
        se->u.h.next = entry->u.h.next;
        entry->u.h.next = se;
        se->u.ins.prev = entry;
        se->u.h.next->u.ins.prev = se;
        SsaOptimize(f, 0, 0, 0);
        SsaPrunePhis(f);
        RgnPropagateRegionsThruFlowGraph(f);
        GdfInitFlowGraph(f, 5);
        SsaDeriveEHWriteThroughScalars(f);
        SsaOptimizeEnd(f);
        se->u.ins.prev->u.h.next = se->u.h.next;
        se->u.h.next->u.ins.prev = se->u.ins.prev;
        TupFree(se);
    }

    LineOffset = 0;
    GoptReverseCopyProp(f);
    LineOffset = 0;
    HshInit();
    memset(rgpScalarReplaceHash, 0, 0x80);
    LineOffset = 0;
    GdfInitFlowGraph(f, 1);
    GoptIgnoreIncrements = 0;
    GdfRemoveDeadStores((BLOCK*)f->fg->g.first, (BLOCK*)f->fg->g.last);
    LineOffset = 0;
    GoptSingleUseCopyProp(f);
    LineOffset = 0;
    if (LurWorthIt(f) && (unsigned)FgBlockCount < 10000) {
        SsaOptimize(f, 0, 1, 0);
        LurUnroll(f);
    }
    LineOffset = 0;
    HshInit();
    memset(rgpScalarReplaceHash, 0, 0x80);
    LineOffset = 0;
    GdfInitFlowGraph(f, 1);
    GoptIgnoreIncrements = 0;
    GdfRemoveDeadStores((BLOCK*)f->fg->g.first, (BLOCK*)f->fg->g.last);
    LineOffset = 0;
    GoptSingleUseCopyProp(f);
    LineOffset = 0;

    // fold compares against constants, last block first
    GoptListInit();
    if ((unsigned)FgBlockCount < 10000)
        for (b = (BLOCK*)f->fg->g.last; b; b = (BLOCK*)b->n.prev)
            GoptConstantFoldCompareBlk(b, f, 0);
    GoptListTerm();
    LineOffset = 0;
    if (GoptFlowAltered)
        GoptRebuildFlowGraph(f, 0);
    LineOffset = 0;
    GdfInitFlowGraph(f, 5);
    GoptIgnoreIncrements = 0;
    GdfRemoveDeadStores((BLOCK*)f->fg->g.first, (BLOCK*)f->fg->g.last);
    LineOffset = 0;
    if (f->loops) {
        GdfResetRegionConstants(f);
        GdfMarkRegionConstants(f);
        GoptSortRegionConstants(f);
        GdfResetRegionConstants(f);
    }
    GCPropogateGCRefs(f);
    LineOffset = 0;
    HshBuildTable(f);
    GoptInSdsuForm = 0;
    LineOffset = 0;
    GdfInsertArtificialAssigns(f);
    LineOffset = 0;
    GdfInsertAssertions(f);
    LineOffset = 0;
    if ((unsigned)FgBlockCount < 10000) {
        SsaOptimize(f, 0, 1, 0);
        WpaRangeGlobopt(f);
        SsaOptimizeEnd(f);
    }

    // pass 1: value numbering over the blocks in order, with constant compares and branch folding
    GOPT_FREEMEM(5);
    GoptDoConstantCompare = (unsigned)FgBlockCount < 10000;
    GoptListNextAvail = 0;
    LineOffset = 0;
    GoptPass = 1;
    GoptDoCSE = 0;
    GoptDoRCE = 1;
    GoptDoBranchFold = 1;
    GoptDoTMPCPROP = 1;
    GoptDoRehashEditAssigns = 1;
    GoptHasConstantReturnValues = 0;
    GoptDoFullRehash = 0;
    for (b = (BLOCK*)f->fg->g.first; b; b = next) {
        next = (BLOCK*)b->n.next;
        if (b->loop && b->loop->head == b)
            GoptUpdateDataFlow(b->loop, f);
        GoptOptimizeBlock(b, f);
    }
    GoptListTerm();
    GoptDoRehashEditAssigns = 0;
    GoptDoConstantCompare = 0;
    GoptDoRCE = 0;
    GdfRemoveArtificialAssigns(f);
    GdfRemoveAssertions(f);
    if (GoptFlowAltered)
        GoptRebuildFlowGraph(f, 1);
    LineOffset = 0;
    GoptRemoveAssumes(f);
    LineOffset = 0;
    GdfInitFlowGraph(f, 5);
    GoptIgnoreIncrements = 0;
    GdfRemoveDeadStores((BLOCK*)f->fg->g.first, (BLOCK*)f->fg->g.last);
    LineOffset = 0;
    if (f->loops) {
        GoptAssumesRemoved = 1;
        GoptRebuildSdsu(f);
        GoptAssumesRemoved = 0;
        GdfResetRegionConstants(f);
        GdfMarkRegionConstants(f);
        GoptSortRegionConstants(f);
        GdfResetRegionConstants(f);
        GoptRebuildHashTable(f);
    } else if (GoptDoFullRehash) {
        GoptAssumesRemoved = 1;
        GoptRebuildSdsu(f);
        GoptAssumesRemoved = 0;
        GoptRebuildHashTable(f);
    }
    LineOffset = 0;
    GdfInsertArtificialAssigns(f);
    {
        BLOCK* first = (BLOCK*)f->fg->g.first;
        BLOCK* last = (BLOCK*)f->fg->g.last;
        BLOCK* stop = (BLOCK*)last->n.next;
        LineOffset = 0;
        for (b = first; b != stop; b = (BLOCK*)b->n.next)
            GdfCalcGenKillForAvail(b);
        GdfCalcAvail(first, last);
    }

    // pass 2: the loops, innermost work inside GoptOptimizeLoop
    LineOffset = 0;
    GoptPass = 2;
    GoptDoCSE = 0;
    GoptDoTMPCPROP = 1;
    GoptDoBranchFold = 0;
    GoptLoopAltered = SbvCreateInl(8);
    GoptLoopLiveOut = SbvCreateInl(8);
    GoptLoopHoisted = SbvCreateInl(8);
    LoptInitFunc(f);
    for (loop = f->loops; loop; loop = loop->next)
        GoptOptimizeLoop(loop, f);
    GCPropogateGCRefs(f);
    LoptTermFunc(f);

    // pass 3: common subexpressions
    GoptPass = 3;
    LineOffset = 0;
    GdfInsertAssertions(f);
    {
        BLOCK* first = (BLOCK*)f->fg->g.first;
        BLOCK* last = (BLOCK*)f->fg->g.last;
        BLOCK* stop = (BLOCK*)last->n.next;
        LineOffset = 0;
        for (b = first; b != stop; b = (BLOCK*)b->n.next)
            GdfCalcGenKillForAvail(b);
        GdfCalcAvail(first, last);
    }
    LineOffset = 0;
    GOPT_FREEMEM(5);
    GoptDoConstantCompare = (unsigned)FgBlockCount < 10000;
    GoptListNextAvail = 0;
    GoptDoCSE = 1;
    GoptDoTMPCPROP = 1;
    GoptDoBranchFold = 1;
    GoptDoRehashEditAssigns = 0;
    if (f->entry->cg && (f->entry->attr & 0x1f) != 7)
        GoptHasConstantReturnValues = 0;
    for (b = (BLOCK*)f->fg->g.first; b; b = next) {
        next = (BLOCK*)b->n.next;
        if (b->loop && b->loop->head == b)
            GoptUpdateDataFlow(b->loop, f);
        GoptOptimizeBlock(b, f);
        if (b->loop && b->loop->tail == b)
            GoptLimitCsesFromLoop(b->loop);
    }
    if (GoptHasConstantReturnValues)
        f->entry->cg->flags |= 0x200;
    if (GoptFlowAltered)
        GoptRebuildFlowGraph(f, 0);
    LineOffset = 0;
    GoptListTerm();
    LineOffset = 0;
    GdfRemoveArtificialAssigns(f);
    GdfRemoveAssertions(f);

    // final dead-store passes
    LineOffset = 0;
    GoptDeletedLoopLiveInVariable = 0;
    GdfInitFlowGraph(f, 1);
    GoptIgnoreIncrements = 0;
    GdfRemoveDeadStores((BLOCK*)f->fg->g.first, (BLOCK*)f->fg->g.last);
    if (GoptFlowAltered) {
        GoptRebuildFlowGraph(f, 0);
        GdfInitFlowGraph(f, 1);
    }
    if (GoptAssumesRemoved || GoptDeletedLoopLiveInVariable) {
        LineOffset = 0;
        GdfInitFlowGraph(f, 1);
        GoptIgnoreIncrements = 0;
        GdfRemoveDeadStores((BLOCK*)f->fg->g.first, (BLOCK*)f->fg->g.last);
        if (GoptFlowAltered) {
            GoptRebuildFlowGraph(f, 0);
            GdfInitFlowGraph(f, 1);
        }
    }
    LineOffset = 0;
    GoptRebuildSdsu(f);
    LineOffset = 0;
    GoptLocalCopyPropagation(f);
    LineOffset = 0;
    GoptCleanUp(f);
    LineOffset = 0;
    GoptTermFunc(f);
    LineOffset = 0;
    GCPropogateGCRefs(f);
}

// 10b49cb0 regs: f on the stack
void __fastcall GoptInitFunc(FUNC* f)
{
    GOPT_FREEMEM(0xb);
    GOPT_FREEMEM(8);
    GOPT_FREEMEM(5);
    FTupCmpIndirPasIndex = 1;
    FTupCmpIndirAlign = 0;
    GdfInitFunc(f);
    GoptFlowAltered = 0;
    GoptAssumesRemoved = 0;
    GoptReverseCopyPropList = (SYM*)-1;
    GoptInSdsuForm = 1;
    GoptDeletedLoopLiveInVariable = 1;
}

// 10b49db0 regs: f ecx (unused), loop edx (14.00 order; 15.00 names it (LOOP*, FUNC*))
// Mark the loop irreducible (flags bit 0) when its head is not a successor of its tail (no back edge from the
// tail), or when the landing pad's first instruction is an unconditional branch that cannot be moved.
void __fastcall GoptCheckLoop(FUNC* f, LOOP* loop)
{
    GREDGE* e;
    TUPLE* t;

    for (e = loop->tail->n.succs; e; e = e->next_succ)
        if (e->dst == &loop->head->n)
            break;
    if (!e)
        loop->flags |= 1;
    for (t = loop->pad->first; t && t->u.h.kind != TK_LABEL; t = t->u.ins.prev) {
        if (t->u.h.iflags & 1) {
            if (t->u.h.kind == TK_BRANCH && !t->u.br.ccsetters && t->u.h.opcode != OPONERROR &&
                (t->u.h.opcode <= OP_FIRSTWVM || t->u.h.opcode >= OP_LASTWVM || t->u.h.opcode == 0x381 ||
                 t->u.h.opcode == 0x399 || t->u.h.opcode == 0x408 || t->u.h.opcode == 0x409))
                loop->flags |= 1;
            return;
        }
    }
}

NOINL
// 10b49e40 regs: b eax, notify on the stack
// Delete the instructions of an unreachable block (the TK_BLOCK and any TK_ENTRY/TK_EXIT stay).
void __fastcall GoptDeleteTuples(BLOCK* b, int notify)
{
    TUPLE* end = b->end;
    TUPLE* t;
    TUPLE* next;

    for (t = b->first->u.h.next; t != end; t = next) {
        next = t->u.h.next;
        if (notify && (t->u.h.iflags & 1))
            GdfNoteDeadStore(t);
        if (GoptExpressionOptimizeList && (t->u.h.iflags & 1)) {
            GOPTLIST* head = GoptExpressionOptimizeList;
            GOPTLIST* prev = 0;
            GOPTLIST* l;
            for (l = head; l; prev = l, l = l->next) {
                if (l->data == t) {
                    if (!prev)
                        head = l->next;
                    else
                        prev->next = l->next;
                    break;
                }
            }
            GoptExpressionOptimizeList = head;
        }
        switch (t->u.h.kind) {
        case TK_LABEL:
            if (!t->u.label.refs)
                TupRemoveLabel(t);
            break;
        case TK_BRANCH:
            TupFreeList(t->u.br.ccsetters);
            t->u.br.ccsetters = 0;
            TupRemove(t);
            break;
        case TK_SWITCH:
            TupFreeList(t->u.sw.cases);
            t->u.sw.cases = 0;
            TupRemove(t);
            break;
        default:
            if (t->u.h.opcode != 0x2a1) {
                t->u.ins.prev->u.h.next = t->u.h.next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
            }
            break;
        case TK_ENTRY:
        case TK_EXIT:
        case TK_BLOCK:
            break;
        }
    }
}
INL

// GrDeleteEdge 0x10b5cce0 (graph.obj) as LTCG inlined it: unlink the edge from both lists, recycle it
__forceinline static void GrDeleteEdgeInl(GRAPH* g, GREDGE* e)
{
    GREDGE** pp;
    for (pp = &e->src->succs; *pp && *pp != e; pp = &(*pp)->next_succ)
        ;
    *pp = e->next_succ;
    for (pp = &e->dst->preds; *pp && *pp != e; pp = &(*pp)->next_pred)
        ;
    *pp = e->next_pred;
    e->next_succ = g->edge_free;
    g->edge_free = e;
}

// 10b49f60 regs: from eax, to/f/notify on the stack
// Remove the arc from -> to; when `to` loses its last predecessor, delete every block it dominates (and every
// other block left without predecessors) with its out-arcs.
void __fastcall GoptDeleteFlowArc(BLOCK* from, BLOCK* to, FUNC* f, int notify)
{
    BLOCK* b;

    if (from) {
        GREDGE* e;
        if (GoptFlowAltered && !to->n.preds->next_pred)
            FgCorrectDominatorsGraph(f->fg);
        for (e = from->n.succs; e; e = e->next_succ)
            if (e->dst == &to->n)
                break;
        GrDeleteEdge(&f->fg->g, e);
    }
    if (!to->n.preds) {
        u32 n = to->number;
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
            if (b->n.flags & 0x2000000)
                continue;
            if ((b->dom->bits[n >> 6] & BIT_masks[n & 0x3f]) != 0 || (!b->n.preds && b->n.prev)) {
                b->n.flags |= 0x2000000;
                GoptDeleteTuples(b, notify);
                while (b->n.succs)
                    GrDeleteEdgeInl(&f->fg->g, b->n.succs);
            }
        }
    }
    GoptFlowAltered = 1;
}

// 10b4a0a0 regs: f eax, rehash on the stack
void __fastcall GoptRebuildFlowGraph(FUNC* f, u8 rehash)
{
    TUPLE* t;

    GOPT_FREEMEM(8);
    if (PogoFlag == 2)
        PogoDontAnnotateFG = 1;
    FgBuildFlowGraph(f);
    FgThreadDFOAndFreeDeadCode(f);
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    FgFindDominatorsGraph(f->fg);
    LgBuildLoopGraph(f, 0);
    if (PogoFlag == 2) {
        PogoDontAnnotateFG = 0;
        PogoCountCheckFailed = 0;
        if (PogoHaveCounts) {
            if (PogoFirstAnnotation)
                FIntrinsicBranchRedirection = 0;
            PogoFgAnnotationPropagation(f);
        }
    }
    if (rehash) {
        for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
            if (t->u.h.opcode == OPASSIGN)
                HshEnterAssign(t, 0);
            else if (t->u.h.opcode == OPCMP) {
                TUPLE* use;
                TUPLE* br = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &use);
                if (br && br->u.h.kind == TK_BRANCH)
                    t->u.ins.x24.hashVar = HshEnter(HshGetAssertionOpcode((u8)(br->u.h.type & 0xf)),
                                                    t->u.h.type, t->u.instr.src, t->u.instr.src->u.h.next);
            }
        }
    }
    GoptFlowAltered = 0;
}

// 10b4a1e0 regs: f on the stack
void __fastcall GoptTermFunc(FUNC* f)
{
    GOPT_FREEMEM(0xb);
    GOPT_FREEMEM(8);
    GOPT_FREEMEM(5);
    FTupCmpIndirPasIndex = 0;
    FTupCmpIndirAlign = 1;
    GoptGlobalRefs = 0;
    HshMarkFreeSyms(f);
    HshFreeSymsAndLeafTuples();
    GOPT_FREEMEM(0xc);
}

// 10b4a300 regs: f on the stack
// Re-enter every instruction in the value-numbering table after the SDSU form was rebuilt.
void __fastcall GoptRebuildHashTable(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t;
    TUPLE* next;
    TUPLE* use;

    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != end; t = next) {
        next = t->u.h.next;
        if (!(t->u.h.iflags & 1))
            continue;
        if (t->u.ins.line) {
            LineNumber = t->u.ins.line;
            LineOffset = f->baseLine + t->u.ins.line;
        }
        if (t->u.h.opcode == OPASSIGN && (TKBIT(t->u.instr.dst) & TK_SYMREF_MASK)
            && t->u.instr.dst->u.reg.sym->def && GoptLocalForwardCopyPropagation(t))
            continue;
        if (t->u.h.opcode == OPCMP) {
            if (TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &use)->u.h.kind == TK_QUESTION)
                continue;
        } else if (t->u.h.kind == TK_QUESTION)
            t = t->u.instr.src->u.reg.sym->def;
        GoptRehashLexicalHelper(t, 1, 0, GoptDoFullRehash, 0);
    }
    GoptInSdsuForm = 0;
}

// 10b4a3e0
void __fastcall GoptListAlloc(void)
{
    GOPTLIST* p;
    GOPTLIST* end;

    GoptListNextAvail = (GOPTLIST*)getmem(5, 0xff8);
    end = (GOPTLIST*)((char*)GoptListNextAvail + 0xfe0);
    for (p = GoptListNextAvail; p < end; p = (GOPTLIST*)((char*)p + 0x10))
        p->next = (GOPTLIST*)((char*)p + 0x10);
    p->next = 0;
}

// 10b4a420
void __fastcall GoptListInit(void)
{
    GOPT_FREEMEM(5);
    GoptListNextAvail = 0;
}

// 10b4a460
void __fastcall GoptListTerm(void)
{
    GOPT_FREEMEM(5);
    GoptListNextAvail = (GOPTLIST*)-1;
}

NOINL
// 10b4a4a0 regs: head, data on the stack
GOPTLIST* __fastcall GoptListPush(GOPTLIST* head, void* data)
{
    GOPTLIST* n;

    if (!GoptListNextAvail)
        GoptListAlloc();
    n = GoptListNextAvail;
    GoptListNextAvail = n->next;
    n->data = data;
    n->next = head;
    return n;
}
INL

// 10b4a4d0
__declspec(noinline) GOPTLIST* __fastcall GoptListPop(GOPTLIST* l, void** data)
{
    GOPTLIST* next;

    if (!l) {
        *data = 0;
        return 0;
    }
    next = l->next;
    *data = l->data;
    l->next = GoptListNextAvail;
    GoptListNextAvail = l;
    return next;
}

// 10b4a500 regs: head eax, data esi
// Unlink the first node holding `data` (the node is not recycled); returns the new head.
__declspec(noinline) GOPTLIST* __fastcall GoptListRemove(GOPTLIST* head, void* data)
{
    GOPTLIST* prev = 0;
    GOPTLIST* l;

    for (l = head; l; prev = l, l = l->next) {
        if (l->data == data) {
            if (!prev)
                return l->next;
            prev->next = l->next;
            return head;
        }
    }
    return head;
}

// 10b4a530 regs: pl edx
__declspec(noinline) void __fastcall GoptListFree(GOPTLIST** pl)
{
    GOPTLIST* l = *pl;
    GOPTLIST* n;

    if (l) {
        for (n = l->next; n; n = l->next)
            l = n;
        l->next = GoptListNextAvail;
        GoptListNextAvail = *pl;
        *pl = 0;
    }
}

/* GoptListPush as /LTCG inlines it: the head is an argument, so it is read before the free list is tested */
__forceinline static GOPTLIST* GoptListPushInl(GOPTLIST* head, void* data)
{
    GOPTLIST* n;

    if (!GoptListNextAvail)
        GoptListAlloc();
    n = GoptListNextAvail;
    GoptListNextAvail = n->next;
    n->data = data;
    n->next = head;
    return n;
}

/* the list with `data` on it: the head itself when it is already there, else a new head */
__forceinline static GOPTLIST* GoptListAddUnique(GOPTLIST* head, void* data)
{
    GOPTLIST* l;

    for (l = head; l; l = l->next)
        if (l->data == data)
            return head;
    return GoptListPushInl(head, data);
}

NOINL
// 10b4a560 regs: s edi, t ebx
__declspec(noinline) GOPTLIST* __fastcall GoptAddUniqueDef(SYM* s, TUPLE* t)
{
    return s->defs = GoptListAddUnique(s->defs, t);
}
INL

// 10b4a5b0 regs: s esi, t edi
__declspec(noinline) void __fastcall GoptRemoveDef(SYM* s, TUPLE* t)
{
    s->defs = GoptListRemove(s->defs, t);
}

NOINL
// 10b4a5f0 regs: s edi, t ebx
GOPTLIST* __fastcall GoptAddUniqueUse(SYM* s, TUPLE* t)
{
    return s->uses = GoptListAddUnique(s->uses, t);
}
INL

// 10b4a640 regs: s edx
// Pop the first use off the symbol's use list.
__declspec(noinline) TUPLE* __fastcall GoptGetUse(SYM* s)
{
    TUPLE* t;
    s->uses = GoptListPop(s->uses, (void**)&t);
    return t;
}

// 10b4a670 regs: s esi, t edi
__declspec(noinline) void __fastcall GoptRemoveUse(SYM* s, TUPLE* t)
{
    s->uses = GoptListRemove(s->uses, t);
}

// 10b4a6b0 regs: l eax, t ecx
__declspec(noinline) u8 __fastcall GoptIsOnList(GOPTLIST* l, TUPLE* t)
{
    for (; l; l = l->next)
        if (l->data == t)
            return 1;
    return 0;
}

// 10b4a6d0 regs: t esi
// Mark expressions too cheap to be worth a common-subexpression temp (INSTRHDR+0x1d = 3).
void __fastcall GoptCheckTooCheapCse(TUPLE* t)
{
    u32 op = t->u.h.opcode;

    if (op == OPASSIGN || TUP_GMARK(t) == 0x12)
        return;
    if (op == 0x294) {
        TUP_GMARK(t) = 3;
    } else if (op == OPCONVERT) {
        TY ty = t->u.h.type;
        TY sty;
        if (TY_CLASS(ty) == TYC_FLOAT && TY_CLASS(sty = t->u.instr.src->u.h.type) == TYC_FLOAT
            && TY_SIZE(ty) >= TY_SIZE(sty))
            TUP_GMARK(t) = 3;
        if (Wvm_flag) {
            if (((1 << TY_CLASS(ty)) & 0x1e) && TY_SIZE(ty) == 4) {
                sty = t->u.instr.src->u.h.type;
                if (((1 << TY_CLASS(sty)) & 0x1e) && TY_SIZE(sty) < 4)
                    TUP_GMARK(t) = 3;
            }
        } else {
            TUPLE* s = t->u.instr.src;
            if (s->u.h.kind == TK_SYM && s->u.sym.u.sym->ssr && (s->u.sym.u.sym->ssr->flags & 0x1000000))
                TUP_GMARK(t) = 3;
        }
    } else if (op == OPLOAD) {
        TY ty = t->u.h.type;
        if (TY_CLASS(ty) == TYC_FLOAT
            && (!(~(CurFunc->pragstat >> 7) & 1)
                || (Module->arch != 3 && (Module->arch != 2 || TY_SIZE(ty) != 4))))
            TUP_GMARK(t) = 3;
    } else if (GCAddIsInteriorPointer(t)) {
        TUP_GMARK(t) = 3;
    } else if (op == 0x299) {
        TUP_GMARK(t->u.instr.src->u.reg.sym->def) = 3;
    }
}

// 10b4a840
void __fastcall GoptCheckTooCheapCseTree(TUPLE* t)
{
    TUPLE* l;

    for (l = t->u.instr.src; l; l = l->u.h.next)
        if ((TKBIT(l) & TK_SYMREF_MASK) && l->u.reg.sym->def)
            GoptCheckTooCheapCseTree(l->u.reg.sym->def);
    GoptCheckTooCheapCse(t);
}

// 10b4a880 regs: f edx, t ebx
// Note globals whose static initializer is read by `t` (when the initializer can be trusted) in GoptGlobalRefs.
void __fastcall GoptTrackInitializerReferenced(FUNC* f, TUPLE* t)
{
    SYM* s;
    SSR* ssr;
    u32 fl;
    u32 seg;

    if (TKBIT(t) & TK_MEMREF_MASK)
        s = t->u.mem.base->u.reg.sym;
    else
        s = t->u.reg.sym;
    if ((s->kind == SK_GLOBAL || s->kind == SK_GLOBAL8) && !(f->entry->flags50 & 0x400000)) {
        ssr = s->base->ssr;
        fl = ssr->flags;
        if (((fl & 0x4000) || !(fl & 0x2000))
            && ((seg = (ssr->attr >> 5) & 0xf) == 1 || seg == 4)
            && !(fl & 0x1000000)) {
            SBV* refs = GoptGlobalRefs;
            u32 key = s->key;
            if (!SbvTestBit(refs, key) && !MscInterferesWithInitializers(t))
                SbvSetBit(key, refs);
        }
    }
}

/* ================= part 2 ================= */
// globopt.obj part 2 (0x10b4a920 .. 0x10b4d050): GoptCanonicalize and the helpers after it (dead pop-state
// rewrite, OPMBASSIGN canonicalisation, constant folds of rotates / strlen / wcslen, __assume removal,
// instruction dominance tests, GoptReferencedInFlow).

/* opcodes this part uses (il_tuple.md 7) */
#define OPVOLATILEASSIGN    0x28e
#define OPMBASSIGN          0x29e
#define OPMBVOLATILEASSIGN  0x2a0
#define OPDIV               0x2ad
#define OPREM               0x2ae
#define OPPOPSTATE          0x2dc
#define OPASSUMEEXPR        0x2f0

#define SYMF7_NONLOCAL      0x04    // SYM.fl7: temp defined or used in more than one block (GoptCanonicalize)
#define GMARK_ASSUME        0x12    // TUP_GMARK: made for / moved by an __assume

#define IS_SYMREF(l)    (TKBIT(l) & TK_SYMREF_MASK)
#define LSYM(l)         ((l)->u.sym.u.sym)
#define TY_IS_BLOCK(ty) (TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7)

/* SymSetSyDef as LTCG inlined it: a temp in an equivalence class gets the def on every overlapping member. */
__forceinline static void SymSetSyDefInl(SYM* s, TUPLE* def)
{
    SYM* m = s->base;
    if (!m->equivNext)
        s->def = def;
    else
        for (; m; m = m->equivNext)
            if (m == s || (m->offset < s->size + s->offset && s->offset < m->size + m->offset))
                m->def = def;
}

/* The first test of SymSetSyDef written at the call site, the loop left to the call. */
__forceinline static void GoptSetSyDef(SYM* s, TUPLE* def)
{
    if (!s->base->equivNext)
        s->def = def;
    else
        SymSetSyDef(s, def);
}

/* GoptListInit as inlined into GoptCanonicalize: reset the kind-5 heap and the list-node free list. */
__forceinline static void GoptListInitInl(void)
{
    freememInl(5);
    GoptListNextAvail = 0;
}

/* An OPICONST leaf built in place (no TupFixIval: the value is stored as given). */
__forceinline static TUPLE* GoptMakeIconstInl(TY ty, i64 v)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.icon.value = v;
    c->u.h.opcode = OPICONST;
    c->u.h.type = ty;
    return c;
}

/* A temp register leaf on a SymMakeTmpVar symbol. The original calls SymMakeTmpVar where it splits x % c, a
 * volatile copy, a multi-def destination and a multi-def source (10b4b17b, 10b4b284, 10b4b61f, 10b4b7ae,
 * 10b4b96f); the base register of a memory operand and the temp of a load have SymMakeTmpReg's body inline. */
__forceinline static TUPLE* GoptMakeTmpVarReg(TY ty)
{
    SYM* s = SymMakeTmpVar(ty);
    TUPLE* r = TupAlloc(TK_REG);
    r->u.reg.sym = s;
    r->u.reg.reg = s;
    r->u.h.opcode = OPREG;
    r->u.h.type = ty;
    return r;
}

/* A memory operand with a constant displacement and no base symbol becomes [t + 0]: the displacement is loaded
 * into a new temp before `t`, which is the base register from then on. */
__forceinline static void GoptBaseMemRef(TUPLE* t, TUPLE* l, int dst)
{
    TUPLE* c = GoptMakeIconstInl(0x2004, l->u.mem.disp);
    TUPLE* r = TupMakeTmpReg(0x2004);
    TUPLE* a = TupMakeUnary(OPLOAD, 0x2004, r, c, TupInsertBefore, t);
    r->u.reg.sym->def = a;
    if (dst) {
        if (TUP_GMARK(t) == GMARK_ASSUME)
            TUP_GMARK(a) = GMARK_ASSUME;
        l->u.h.opcode = OPBASED;
    } else {
        l->u.h.opcode = OPBASED;
        if (TUP_GMARK(t) == GMARK_ASSUME)
            TUP_GMARK(a) = GMARK_ASSUME;
    }
    l->u.mem.disp = 0;
    l->u.mem.base = TupCopy(a->u.instr.dst);
    l->u.mem.base->u.leaf.lflags |= 0x20;
    l->u.mem.base->u.leaf.lflags |= 0x10;
    if (l->u.mem.base) {
        l->u.mem.base->u.leaf.lflags &= ~0x10;
        TupAppendMemRefReg(t, l->u.mem.base);
    }
    if (l->u.mem.index) {
        l->u.mem.index->u.leaf.lflags &= ~0x10;
        TupAppendMemRefReg(t, l->u.mem.index);
    }
}

/* A leaf whose value is volatile, or a memory operand whose base register is. */
__forceinline static int GoptLeafVolatile(TUPLE* l)
{
    if (TupHasVolatile(l))
        return 1;
    if ((TKBIT(l) & TK_MEMREF_MASK) && l->u.mem.base && TupHasVolatile(l->u.mem.base))
        return 1;
    return 0;
}

/* Note a base sym on GoptReverseCopyPropList (once). */
#define GOPT_RCP_NOTE(b) do { if (!(b)->hshIndirNext) { (b)->hshIndirNext = GoptReverseCopyPropList; \
    GoptReverseCopyPropList = (b); } } while (0)

// 10b4a920
// Canonicalise the function's IL once before global optimisation: x / y (float, fast) becomes x * (1 / y), x % c
// becomes x - (x / c) * c, absolute memory operands get a base register, multi-def temps are copied into
// single-def ones at each def and use, volatile assigns become loads, loads from memory are given their own
// temps, calls to known side-effect-free functions with no result are deleted, some intrinsics are folded, and
// __assume expressions are attached to their OPASSUME. Also records which temps are block-local (SYM.fl7 0x04)
// and the copy relations GoptReverseCopyProp and GoptSingleUseCopyProp work from.
void __fastcall GoptCanonicalize(FUNC* f)
{
    TUPLE *t, *next, *end, *l;
    BLOCK* blk;
    int trackInit;
    u8 keepIntrinFlag;

    if (!(f->flags2 & FUNCF2_CTOR) || (Module->flags454 & MODFLAG2_CLRPURE))
        trackInit = 0;
    else
        trackInit = 1;
    keepIntrinFlag = 0;
    GoptSingleUseCopyPropCandidates = SbvCreateInl(7);
    if (trackInit)
        GoptGlobalRefs = SbvCreateInl(0xb);
    GoptListInitInl();

    end = ((BLOCK*)f->fg->g.last)->end;
    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != end; t = next) {
        next = t->u.h.next;
        if (t->u.h.kind == TK_BLOCK)
            blk = t->u.ins.x20.bb;
        if (!TUP_IS_INSTR(t) || t->u.h.opcode == OPLOAD)
            continue;

        if (t->u.h.kind == TK_INTRINSIC && (Intrin_attrs[t->u.intrin.intrin].flags & 0x2200000)) {
            LOOP* lp;
            for (lp = blk->loop; lp; lp = lp->parent)
                lp->flags |= 0x10;
        }
        if (t->u.ins.line) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }

        /* float x / y (x not the constant 1.0, so a reciprocal is left alone) -> x * (1.0 / y) when the reciprocal
         * is allowed: not when x and y are both single-def temps, not for a volatile y, not constant / constant;
         * a power-of-two constant y without pragstat bit 7, anything without pragstat bit 12 */
        if ((t->u.h.type & 0xf000) == 0x5000 && t->u.h.opcode == OPDIV
            && (t->u.instr.src->u.h.kind != TK_FCONST || !_FMcompare(&t->u.instr.src->u.fcon.value, 1, &Flone))) {
            TUPLE* a = t->u.instr.src;
            TUPLE* b;
            if (!(IS_SYMREF(a) && LSYM(a)->def && IS_SYMREF(a->u.h.next) && LSYM(a->u.h.next)->def)) {
                b = a->u.h.next;
                if ((b->u.h.kind == TK_FCONST || !(b->u.leaf.lflags & 0x40))
                    && !(a->u.h.kind == TK_FCONST && b->u.h.kind == TK_FCONST)
                    && ((b->u.h.kind == TK_FCONST && !((CurFunc->pragstat >> 7) & 1) && FPMIsPowTwo(b))
                        || !((CurFunc->pragstat >> 12) & 1))) {
                    TUPLE* one = TupMakeFloatConst(t->u.h.type, Flone.w);
                    TUPLE* rcp = TupMakeTmpBinary(OPDIV, t->u.h.type, one, t->u.instr.src->u.h.next,
                                                  TupInsertBefore, t);
                    TupReplaceSrc(t, t->u.instr.src->u.h.next, rcp->u.instr.dst);
                    t->u.h.opcode = OPMUL;
                    next = rcp;
                    continue;
                }
            }
        }

        /* source operands: absolute memory operands get a base register; note the blocks temps are used in */
        for (l = t->u.instr.src; l; l = l->u.h.next) {
            if (TKBIT(l) & TK_MEMREF_MASK) {
                if (l->u.h.opcode == OPBASED) {
                    if (trackInit)
                        GoptTrackInitializerReferenced(f, l);
                } else
                    GoptBaseMemRef(t, l, 0);
            } else if (IS_SYMREF(l) && LSYM(l)->kind == SK_TMP && !LSYM(l)->def && !(t->u.h.iflags & 0x40)) {
                SYM* s = LSYM(l);
                if (!(s->fl7 & SYMF7_NONLOCAL)) {
                    if (!s->canonUseBlk)
                        s->canonUseBlk = blk;
                    else if (t->u.h.kind != TK_SWITCH) {
                        if (s->canonUseBlk != blk)
                            s->fl7 |= SYMF7_NONLOCAL;
                        else if (s->canonDefBlk && s->canonDefBlk != blk)
                            s->fl7 |= SYMF7_NONLOCAL;
                    }
                }
            } else if (trackInit && l->u.h.kind == TK_SYM)
                GoptTrackInitializerReferenced(f, l);
        }
        /* destination operands: the same for defs */
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            if (TKBIT(l) & TK_MEMREF_MASK) {
                if (l->u.h.opcode != OPBASED)
                    GoptBaseMemRef(t, l, 1);
            } else if (IS_SYMREF(l) && LSYM(l)->kind == SK_TMP && !LSYM(l)->def && !(LSYM(l)->fl7 & SYMF7_NONLOCAL)) {
                SYM* s = LSYM(l);
                if (!s->canonDefBlk)
                    s->canonDefBlk = blk;
                else if ((t->u.h.opcode != OPASSIGN || !(TKBIT(t->u.instr.src) & 0x380))
                         && (s->canonDefBlk != blk || (s->canonUseBlk && s->canonUseBlk != blk)))
                    s->fl7 |= SYMF7_NONLOCAL;
            }
        }

        {
            TY ty = t->u.h.type;
            TUPLE *x, *c;
            /* integer x % c (c not a power of two) -> x - (x / c) * c, when the division can be strength-reduced */
            if (((1 << TY_CLASS(ty)) & 0x1e) && t->u.h.opcode == OPREM
                && (x = t->u.instr.src, !(IS_SYMREF(x) && LSYM(x)->def))
                && (c = x->u.h.next, TKBIT(c) & 0x380)) {
                i64 v = c->u.icon.value;
                i64 av = v < 0 ? -v : v;
                if (!(av > 0 && ((av - 1) & av) == 0) && !c->u.h.next) {
                    TUPLE* r = GoptMakeTmpVarReg(ty);
                    TUPLE* div = TupMakeBinary(OPDIV, ty, r, x, c, TupInsertBefore, t);
                    TUPLE *q, *r2, *mul;
                    r->u.reg.sym->def = div;
                    if (!MsIntConsiderDiv(div)) {
                        div->u.ins.prev->u.h.next = div->u.h.next;
                        div->u.h.next->u.ins.prev = div->u.ins.prev;
                        TupFree(div);
                        continue;
                    }
                    SymSetSyDefInl(LSYM(div->u.instr.dst), div);
                    next = div;
                    q = div->u.instr.dst;
                    r2 = GoptMakeTmpVarReg(ty);
                    mul = TupMakeBinary(OPMUL, ty, r2, q, c, TupInsertBefore, t);
                    r2->u.reg.sym->def = mul;
                    SymSetSyDefInl(LSYM(mul->u.instr.dst), mul);
                    t->u.h.opcode = OPSUB;
                    TupReplaceSrc(t, c, mul->u.instr.dst);
                    continue;
                }
            }
        }

        /* a temp assigned to a user variable: candidate for single-use copy propagation */
        if (t->u.h.opcode == OPASSIGN && t->u.instr.dst->u.h.kind == TK_SYM
            && LSYM(t->u.instr.dst)->base->base->ssr)
            SbvSetBitInl(LSYM(t->u.instr.dst)->base->key, GoptSingleUseCopyPropCandidates);
        if (t->u.h.opcode == OPMBASSIGN)
            GoptCanonMbAssign(t);
        if (t->u.h.opcode == OPVOLATILEASSIGN) {
            for (l = t->u.instr.src; l; l = l->u.h.next)
                if (TupHasVolatile(l))
                    break;
            if (l) {
                for (l = t->u.instr.dst; l; l = l->u.h.next)
                    if (TupHasVolatile(l))
                        break;
                if (!l)
                    t->u.h.opcode = OPLOAD;
                else {
                    /* volatile on both sides: read the source into a volatile temp first */
                    TUPLE* s = t->u.instr.src;
                    TY sty = s->u.h.type;
                    TUPLE* r = GoptMakeTmpVarReg(sty);
                    TUPLE* a = TupMakeUnary(OPLOAD, sty, r, s, TupInsertBefore, t);
                    r->u.reg.sym->def = a;
                    a = TupVolatilize(a, 0);
                    if (TUP_GMARK(t) == GMARK_ASSUME)
                        TUP_GMARK(a) = GMARK_ASSUME;
                    if (s->u.h.iflags & 0x80)
                        a->u.h.iflags |= 0x80;
                    TupReplaceSrcMemOpt(t, s, a->u.instr.dst);
                    GoptCheckTooCheapCse(a);
                }
            }
        }

        if (!TY_IS_BLOCK(t->u.h.type)) {
            TUPLE* d;
            int first;
            if (t->u.h.opcode == OPASSIGN) {
                SYM *db, *sb;
                d = t->u.instr.dst;
                if (IS_SYMREF(d) && LSYM(d)->kind == SK_TMP && IS_SYMREF(t->u.instr.src)
                    && LSYM(t->u.instr.src)->kind == SK_TMP)
                    LSYM(d)->fl7 |= LSYM(t->u.instr.src)->fl7 & SYMF7_NONLOCAL;
                if (t->u.instr.dst->u.h.kind == TK_SYM || t->u.instr.src->u.h.kind == TK_SYM) {
                    db = 0;
                    d = t->u.instr.dst;
                    if (IS_SYMREF(d) && LSYM(d)->kind == SK_TMP && !LSYM(d)->def) {
                        db = LSYM(d)->base;
                        GOPT_RCP_NOTE(db);
                        GOPT_LIST_PUSH(db->defs, t);
                    }
                    sb = 0;
                    d = t->u.instr.src;
                    if (IS_SYMREF(d) && LSYM(d)->kind == SK_TMP && !LSYM(d)->def) {
                        sb = LSYM(d)->base;
                        GOPT_RCP_NOTE(sb);
                        GOPT_LIST_PUSH(sb->uses, t);
                    }
                    if (db && sb)
                        GOPT_LIST_PUSH(sb->copyDsts, db);
                }
            } else {
                /* a multi-def temp defined by an operation: compute into a new single-def temp, then copy */
                d = t->u.instr.dst;
                if (d && IS_SYMREF(d) && !LSYM(d)->def && LSYM(d)->kind == SK_TMP) {
                    TY dty = d->u.h.type;
                    if (!TY_IS_BLOCK(dty)) {
                        TUPLE* r = GoptMakeTmpVarReg(dty);
                        TUPLE* a = TupMakeUnary(OPASSIGN, dty, d, r, TupInsertAfter, t);
                        if (TUP_GMARK(t) == GMARK_ASSUME)
                            TUP_GMARK(a) = GMARK_ASSUME;
                        TupReplaceDst(t, d, r);
                        r->u.reg.sym->def = t;
                        a->u.h.iflags |= 0x40;
                        next = a;
                    }
                }
            }

            /* multi-def temps read by `t` are first copied into single-def temps */
            first = 1;
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if ((l->u.leaf.lflags & 0x20) && GoptLeafVolatile(l))
                    continue;
                if ((t->u.h.opcode != OPASSIGN || (l->u.leaf.lflags & 0x20)) && IS_SYMREF(l) && !LSYM(l)->def
                    && LSYM(l)->kind == SK_TMP && !TY_IS_BLOCK(l->u.h.type)) {
                    TY lty = l->u.h.type;
                    TUPLE* r = GoptMakeTmpVarReg(lty);
                    TUPLE* a = TupMakeUnary(OPASSIGN, lty, r, l, TupInsertBefore, t);
                    SYM* b = LSYM(l)->base;
                    GOPT_RCP_NOTE(b);
                    GOPT_LIST_PUSH(b->uses, a);
                    if (TUP_GMARK(t) == GMARK_ASSUME)
                        TUP_GMARK(a) = GMARK_ASSUME;
                    l = TupReplaceSrc(t, l, r);
                    r->u.reg.sym->def = a;
                    if (first) {
                        first = 0;
                        next = a;
                    }
                    a->u.h.iflags |= 0x40;
                }
            }

            /* t1 = [mem] is a load; other memory reads get a temp of their own */
            if (t->u.h.opcode == OPASSIGN && IS_SYMREF(t->u.instr.dst) && LSYM(t->u.instr.dst)->def
                && t->u.instr.src->u.h.kind == TK_INDIR && !(t->u.instr.src->u.leaf.lflags & 0x40))
                t->u.h.opcode = OPLOAD;
            else
                for (l = t->u.instr.src; l; l = l->u.h.next) {
                    if (!(TKBIT(l) & TK_VOLMASK) || (l->u.leaf.lflags & 0x40))
                        continue;
                    if ((TKBIT(l) & TK_MEMREF_MASK) && l->u.mem.base && TupHasVolatile(l->u.mem.base))
                        continue;
                    if (l->u.h.kind == TK_INDIR) {
                        TY lty = l->u.h.type;
                        TUPLE* r = TupMakeTmpReg(lty);
                        TUPLE* a = TupMakeUnary(OPLOAD, lty, r, l, TupInsertBefore, t);
                        r->u.reg.sym->def = a;
                        if (TUP_GMARK(t) == GMARK_ASSUME)
                            TUP_GMARK(a) = GMARK_ASSUME;
                        if (l->u.h.iflags & 0x80)
                            a->u.h.iflags |= 0x80;
                        l = TupReplaceSrc(t, l, a->u.instr.dst);
                        GoptCheckTooCheapCse(a);
                    }
                }

            /* a call with no side effects whose result is unused: delete it (or mark it as an intrinsic) */
            if (BottomOpt && t->u.h.kind == TK_CALL && PogoFlag != 1 && !TupQueryCallSideEffect(t)) {
                SSR* callee;
                d = t->u.instr.dst;
                if (d) {
                    if (InterfIsBuilt) {
                        for (l = t->u.h.kind == TK_CALL ? t->u.instr.src->u.h.next : t->u.instr.src; l;
                             l = l->u.h.next)
                            if (l->u.h.kind == TK_SYMSET && l->u.set.value <= LastConservativeScopeIndex)
                                goto notcall;
                    }
                    if (!IS_SYMREF(d) || !LSYM(d)->def || TupQuerySideEffectHelper(d, 0)
                        || (d->u.h.kind == TK_SYM && (LSYM(d)->fl6 & 1)))
                        goto notcall;
                }
                l = t->u.instr.src;
                if (l->u.h.kind == TK_CODEADDR)
                    callee = l->u.sym.u.ssr;
                else if (!(TKBIT(l) & 0x1e) || !(callee = LSYM(l)->base->ssr) || !(callee->attr & 0x400))
                    goto notcall;
                if (callee && callee != (SSR*)f->entry && !(callee->flags & 0x80) && (callee->attr & 0x4000)) {
                    for (l = t->u.instr.dst; l; l = l->u.h.next)
                        ;
                    if (!t->u.instr.dst) {
                        if (SSR_FIELD(callee, 0x8e, u8) & 1) {
                            MultiByteToWideChar(0xfde9, 0, und_name_aux(callee, 0, 1), -1, Tmp_wbufname, 0x1020);
                            warning(4, 0x2ce, Tmp_wbufname);
                        }
                        if (Function->flags & FUNCF_CXXEH)
                            GoptRewriteDeadPopState(t);
                        SduRemoveNoEffect(t, 0);
                        continue;
                    }
                    t->u.h.kind = TK_INTRINSIC;
                    t->u.h.opcode = OPINTRINSIC;
                    t->u.intrin.intrin = 0x6eb;
                }
            }
        notcall:
            GoptCheckTooCheapCse(t);
        }

        switch (t->u.h.kind) {
        case TK_EHINSTR:
            switch (t->u.h.opcode) {
            case OPASSUME: {
                TUPLE *e, *x, *prev, *p, *m;
                int noeval, dummy;
                if (!t->u.eh.aux)
                    break;
                for (e = (TUPLE*)t->u.eh.aux; e->u.h.next; e = e->u.h.next)
                    ;
                for (; e && e->u.h.opcode != OPASSUMEEXPR; e = e->u.ins.prev)
                    ;
                x = e->u.instr.src;
                if ((IS_SYMREF(x) && LSYM(x)->kind == SK_TMP && !LSYM(x)->def) || TupQuerySideEffectHelper(x, 1))
                    goto dropassume;
                if (IS_SYMREF(x) && LSYM(x)->def) {
                    if (SduWalkTree2(LSYM(x)->def, GoptCheckAssumeNoevalExpr, &noeval) && !noeval)
                        goto dropassume;
                } else if (x->u.h.kind == TK_INDIR
                           && (!x->u.mem.base || (IS_SYMREF(x->u.mem.base) && LSYM(x->u.mem.base)->def))
                           && (!x->u.mem.index || (IS_SYMREF(x->u.mem.index) && LSYM(x->u.mem.index)->def))) {
                    if (SduWalkTree2(LSYM(x->u.mem.base)->def, GoptCheckAssumeNoevalExpr, &noeval) && !noeval)
                        goto dropassume;
                }
                prev = t->u.ins.prev;
                TUP_GMARK(t) = GMARK_ASSUME;
                if (IS_SYMREF(x) && LSYM(x)->def) {
                    SduWalkTree2(LSYM(x)->def, GoptMarkNodesDontUse4CSE, &dummy);
                    SduMoveTreeBefore(t, LSYM(x)->def);
                } else if (x->u.h.kind == TK_INDIR
                           && (!x->u.mem.base || (IS_SYMREF(x->u.mem.base) && LSYM(x->u.mem.base)->def))
                           && (!x->u.mem.index || (IS_SYMREF(x->u.mem.index) && LSYM(x->u.mem.index)->def))) {
                    SduWalkTree2(LSYM(x->u.mem.base)->def, GoptMarkNodesDontUse4CSE, &dummy);
                    SduMoveTreeBefore(t, LSYM(x->u.mem.base)->def);
                }
                /* move the expression leaf from the OPASSUMEEXPR to the OPASSUME */
                p = 0;
                for (m = e->u.instr.src; m; m = m->u.h.next) {
                    if (m == x)
                        break;
                    p = m;
                }
                if (p)
                    p->u.h.next = x->u.h.next;
                else
                    e->u.instr.src = x->u.h.next;
                x->u.h.next = 0;
                if (TKBIT(x) & TK_LEAF_MASK)
                    x->u.leaf.lflags &= ~0x10;
                if (TKBIT(x) & TK_MEMREF_MASK) {
                    TUPLE* r = x->u.mem.base;
                    if (r && !(x->u.leaf.lflags2 & 0x20)) {
                        r->u.leaf.lflags &= ~0x20;
                        TupUnlinkSrc(e, r);
                        r->u.leaf.lflags |= 0x30;
                    }
                    r = x->u.mem.index;
                    if (r && !(x->u.leaf.lflags2 & 0x20)) {
                        r->u.leaf.lflags &= ~0x20;
                        TupUnlinkSrc(e, r);
                        r->u.leaf.lflags |= 0x30;
                    }
                }
                TupAppendSrc(t, x);
                TupFreeList((TUPLE*)t->u.eh.aux);
                t->u.eh.aux = 0;
                next = prev->u.h.next;
                break;
            dropassume:
                t->u.ins.prev->u.h.next = t->u.h.next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
                continue;
            }
            case OPSIDEEFFECT: {
                TUPLE* d;
                l = t->u.instr.src;
                if (l && IS_SYMREF(l) && (d = LSYM(l)->def) != 0 && d->u.h.opcode == OPCMP)
                    d->u.h.opcode = OPSUB;
                break;
            }
            }
            break;
        case TK_INTRINSIC: {
            TUPLE* n;
            switch (t->u.intrin.intrin) {
            case 0xd8: {
                TUPLE* v = LSYM(t->u.instr.src)->def->u.instr.src;
                if (v->u.h.kind == TK_ICONST && v->u.icon.value == 0) {
                    if (t->u.instr.dst) {
                        TUPLE* a = TupMakeUnary(OPASSIGN, t->u.h.type, t->u.instr.dst, v, TupInsertAfter, t);
                        if (IS_SYMREF(a->u.instr.dst) && LSYM(a->u.instr.dst)->def)
                            SymSetSyDefInl(LSYM(a->u.instr.dst), a);
                        next = a;
                    }
                    t->u.ins.prev->u.h.next = t->u.h.next;
                    t->u.h.next->u.ins.prev = t->u.ins.prev;
                    TupFree(t);
                    continue;
                }
                keepIntrinFlag = 1;
                break;
            }
            case 0xa7:      // strlen
                if (LSYM(t->u.instr.src)->def->u.instr.src->u.h.kind == TK_DATAADDR) {
                    n = GoptFoldConstantStrlen(t);
                    if (t != n) {
                        next = n;
                        continue;
                    }
                }
                break;
            case 0xac:
            case 0xad: {
                TUPLE* c = GoptMakeIconstInl(0x1004, 0x2001);
                TupAppendSrc(t, c);
                c->u.leaf.lflags2 |= 8;
                break;
            }
            case 0x34f:     // wcslen
                if (LSYM(t->u.instr.src)->def->u.instr.src->u.h.kind == TK_DATAADDR) {
                    n = GoptFoldConstantWcslen(t);
                    if (t != n) {
                        next = n;
                        continue;
                    }
                }
                break;
            }
            break;
        }
        }

        /* a ?: right after the compare that feeds it */
        if (t->u.h.kind == TK_QUESTION) {
            TUPLE* d = LSYM(t->u.instr.src)->def;
            if (d->u.h.next != t)
                TupMoveBefore(d, t);
        }

        /* block copy through a temp:  t1 = x; v = t1  ->  v = x; t1 = v (or drop the second) */
        if (t->u.h.opcode == OPASSIGN && TY_IS_BLOCK(t->u.h.type)) {
            TUPLE* d = t->u.instr.dst;
            TUPLE* s = t->u.instr.src;
            TUPLE* p;
            if (d->u.h.kind == TK_SYM && IS_SYMREF(s) && LSYM(s)->kind == SK_TMP && !(d->u.leaf.lflags & 0x40)
                && !(d->u.leaf.lflags2 & 8) && TUP_IS_INSTR(t) && (p = t->u.ins.prev, TUP_IS_INSTR(p))
                && p->u.instr.dst && !TupCmpLeafs(p->u.instr.dst, s)
                && p->u.h.type == t->u.instr.dst->u.h.type
                && (!Wvm_flag || GoptWvmCanCopyProp(t, p))) {
                TupReplaceDst(p, p->u.instr.dst, t->u.instr.dst);
                s = t->u.instr.src;
                if (IS_SYMREF(s) && LSYM(s)->def)
                    TupRemove(t);
                else {
                    TupReplaceDst(t, t->u.instr.dst, s);
                    TupReplaceSrc(t, t->u.instr.src, p->u.instr.dst);
                }
            }
        }
    }

    /* the def/use block fields were scratch: clear them on every live SYM */
    {
        SYMPOOL* p;
        for (p = BESymTab->poolHead; p; p = p->next) {
            SYM* s;
            for (s = p->slot; s < p->bump; s++)
                if (s->kind != SK_FREE) {
                    s->canonUseBlk = 0;
                    s->canonDefBlk = 0;
                }
        }
    }
    if (!keepIntrinFlag)
        f->flags &= ~0x200;
}

// 10b4c510  regs: t stack
// A call being deleted: OPPOPSTATE instructions that defined its EH-state arguments are deleted too, with the
// state updated.
void __fastcall GoptRewriteDeadPopState(TUPLE* t)
{
    TUPLE *l, *next, *d;
    if (t->u.instr.src->u.h.next)
        for (l = t->u.instr.src->u.h.next; l; l = next) {
            next = l->u.h.next;
            if (IS_SYMREF(l) && (d = LSYM(l)->def) != 0 && d->u.h.opcode == OPPOPSTATE) {
                TUPLE* info = *(TUPLE**)((char*)d->u.eh.aux + 4);
                EhgUpdateEhState(*(int*)((char*)info + 0x14), *(int*)((char*)d->u.instr.src + 0x18), info, d);
                d->u.ins.prev->u.h.next = d->u.h.next;
                d->u.h.next->u.ins.prev = d->u.ins.prev;
                TupFree(d);
                TupRemoveSrc(t, l);
            }
        }
}

// 10b4c5a0  regs: t eax, use edi
// Step back over OPPOPSTATEs whose result `use` reads; returns the first tuple that is not one.
NOINL
TUPLE* __fastcall GoptFindPrevTupNoArgPopState(TUPLE* t, TUPLE* use)
{
    TUPLE* l;
    SYM* s;
    while (t->u.h.opcode == OPPOPSTATE) {
        l = t->u.instr.dst;
        if (!l || !IS_SYMREF(l))
            break;
        s = LSYM(l);
        if (!s->def)
            break;
        if (use != TupFindUseSym(t, s, 0))
            break;
        t = t->u.ins.prev;
    }
    return t;
}
INL

// 10b4c5f0
// OPMBASSIGN (and the OPMBVOLATILEASSIGN chain feeding it) become plain assigns; 1-, 2- and 4-byte blocks become
// unsigned integer moves, with single-def temps turned into registers.
NOINL
void __fastcall GoptCanonMbAssign(TUPLE* t)
{
    for (;;) {
        int vol, sz;
        TY nt;
        TUPLE* l;
        if ((TKBIT(t) & TK_VOLMASK) ? (t->u.leaf.lflags & 0x40) != 0
                                    : TUP_IS_INSTR(t) && (TupHasVolatileSrc(t) || TupHasVolatileDst(t)))
            vol = 1;
        else {
            TUPLE* d;
            vol = 0;
            l = t->u.instr.src;
            if (IS_SYMREF(l) && (d = LSYM(l)->def) != 0 && d->u.h.opcode == OPMBVOLATILEASSIGN)
                GoptCanonMbAssign(d);
        }
        t->u.h.kind = TK_INSTR;
        t->u.h.opcode = OPASSIGN + (vol != 0);
        sz = TY_SIZE(t->u.h.type);
        if (sz > 0 && (sz <= 2 || sz == 4) && !Wvm_flag) {
            nt = t->u.instr.dst->u.h.type;
            nt = (nt & 0xfff) | 0x2000;
            TupChangeLeafType(t->u.instr.dst, nt);
            l = t->u.instr.dst;
            if (IS_SYMREF(l) && LSYM(l)->def) {
                l->u.h.kind = TK_REG;
                l->u.h.opcode = OPREG;
                l->u.reg.reg = l->u.reg.sym;
            }
            nt = t->u.instr.src->u.h.type;
            nt = (nt & 0xfff) | 0x2000;
            TupChangeLeafType(t->u.instr.src, nt);
            l = t->u.instr.src;
            if (IS_SYMREF(l) && LSYM(l)->def) {
                l->u.h.kind = TK_REG;
                l->u.h.opcode = OPREG;
                l->u.reg.reg = l->u.reg.sym;
            }
            t->u.h.type = (t->u.h.type & 0xfff) | 0x2000;
        }
        if (vol)
            return;
        l = t->u.instr.dst;
        if (!IS_SYMREF(l) || !LSYM(l)->def)
            return;
        t = TupFindUseSym(t, LSYM(l), 0);
        if (t->u.h.opcode != OPMBVOLATILEASSIGN)
            return;
    }
}
INL

// 10b4c770  regs: t stack
// Fold a rotate intrinsic of two constants (or a rotate by 0) into an assign of the result after `t`; returns
// the assign, or 0.
TUPLE* __fastcall GoptFoldRotate(TUPLE* t)
{
    TUPLE* a = LSYM(t->u.instr.src)->def->u.instr.src;
    TUPLE* b = LSYM(t->u.instr.src->u.h.next)->def->u.instr.src;
    TUPLE *c, *d, *r;
    if (a->u.h.kind == TK_ICONST) {
        unsigned __int64 v;
        i64 n;
        if (b->u.h.kind != TK_ICONST)
            return 0;
        v = a->u.icon.value;
        n = b->u.icon.value;
        switch (t->u.intrin.intrin) {
        case 0x9f:      // _rotl
            v = _rotl((unsigned)v, (int)n);
            break;
        default:        // _rotr
            v = _rotr((unsigned)v, (int)n);
            break;
        case 0x32d:     // _rotl64
            n &= 0x3f;
            if (n)
                v = (v >> (64 - n)) | (v << n);
            break;
        case 0x32e:     // _rotr64
            n &= 0x3f;
            if (n)
                v = (v << (64 - n)) | (v >> n);
            break;
        case 0x5f5:     // _rotr8
            n &= 7;
            if (n)
                v = ((u8)v << (8 - n)) | ((u8)v >> n);
            break;
        case 0x5f6:     // _rotr16
            n &= 0xf;
            if (n)
                v = ((u16)v << (16 - n)) | ((u16)v >> n);
            break;
        case 0x5f7:     // _rotl8
            n &= 7;
            if (n)
                v = ((u8)v >> (8 - n)) | ((u8)v << n);
            break;
        case 0x5f8:     // _rotl16
            n &= 0xf;
            if (n)
                v = ((u16)v >> (16 - n)) | ((u16)v << n);
            break;
        }
        c = TupMakeIntConst(t->u.h.type, v);
    } else if (b->u.h.kind == TK_ICONST && b->u.icon.value == 0)
        c = TupCopy(a);
    else
        return 0;
    d = t->u.instr.dst;
    TupUnlinkDst(t, d);
    r = TupMakeUnary(OPASSIGN, t->u.h.type, d, c, TupInsertAfter, t);
    if (IS_SYMREF(d) && LSYM(d)->def)
        GoptSetSyDef(LSYM(d), r);
    return r;
}

/* initializer record of a read-only data symbol (SSR+0x33 -> record, +4 -> this) [I names] */
#pragma pack(push, 1)

#pragma pack(pop)

/* Bytes of a constant string initializer, or 0 when the symbol has none usable; *psize = its size. */
#define GOPT_INIT_OF(ssr) (*(GOPTINIT**)(SSR_FIELD(ssr, 0x33, char*) + 4))

// 10b4c9d0  regs: t ebx
// strlen of a constant string: replace the call by an assign of its length. Returns the assign, or `t`.
TUPLE* __fastcall GoptFoldConstantStrlen(TUPLE* t)
{
    TUPLE* a = LSYM(t->u.instr.src)->def->u.instr.src;
    SSR* s = LSYM(a)->base->ssr;
    GOPTINIT* in;
    char* p;
    int n;
    unsigned len;
    TUPLE *c, *d, *r;
    if (!(s->flags & 0x480) || (s->attr & 0x1c000) != 0x10000)
        return t;
    in = GOPT_INIT_OF(s);
    if (in->f0 != 1 || in->f1a != 1)
        return t;
    n = in->size;
    if (in->kind == 6)
        p = in->v.ptr;
    else
        switch (n) {
        case 1: p = &in->v.b; break;
        case 2: p = (char*)&in->v.w; break;
        case 4: p = (char*)&in->v.d; break;
        case 8: p = (char*)&in->v.q; break;
        default: __assume(0);
        }
    len = 0;
    p += LSYM(a)->offset;
    n -= LSYM(a)->offset;
    if (!n)
        return t;
    while (*p) {
        p++;
        len++;
        if (!--n)
            return t;
    }
    {
        TY ty = t->u.h.type;
        c = TupMakeIntConst(ty, len);
        d = t->u.instr.dst;
    TupUnlinkDst(t, d);
        r = TupMakeUnary(OPASSIGN, ty, d, c, TupInsertAfter, t);
    }
    if (IS_SYMREF(d) && LSYM(d)->def)
        GoptSetSyDef(LSYM(d), r);
    SduRemoveNoEffect(t, 0);
    return r;
}

// 10b4cb10  regs: t ebx
// wcslen of a constant wide string, as GoptFoldConstantStrlen.
TUPLE* __fastcall GoptFoldConstantWcslen(TUPLE* t)
{
    TUPLE* a = LSYM(t->u.instr.src)->def->u.instr.src;
    SSR* s = LSYM(a)->base->ssr;
    TY ty = t->u.h.type;
    GOPTINIT* in;
    unsigned short* p;
    int n;
    unsigned len;
    TUPLE *c, *d, *r;
    if (!(s->flags & 0x480) || (s->attr & 0x1c000) != 0x10000)
        return t;
    in = GOPT_INIT_OF(s);
    if (in->f0 != 1 || in->f1a != 1 || in->f4 != 0)
        return t;
    n = in->size;
    if (in->kind == 6)
        p = (unsigned short*)in->v.ptr;
    else
        switch (n) {
        case 1: p = (unsigned short*)&in->v.b; break;
        case 2: p = (unsigned short*)&in->v.w; break;
        case 4: p = (unsigned short*)&in->v.d; break;
        case 8: p = (unsigned short*)&in->v.q; break;
        default: __assume(0);
        }
    len = 0;
    n -= LSYM(a)->offset;
    p += LSYM(a)->offset;
    if (!n)
        return t;
    while (*p) {
        p++;
        len++;
        if (!(n -= 2))
            return t;
    }
    c = TupMakeIntConst(ty, len);
    d = t->u.instr.dst;
    TupUnlinkDst(t, d);
    r = TupMakeUnary(OPASSIGN, ty, d, c, TupInsertAfter, t);
    if (IS_SYMREF(d) && LSYM(d)->def)
        GoptSetSyDef(LSYM(d), r);
    SduRemoveNoEffect(t, 0);
    return r;
}

// 10b4cc60  regs: t ecx, res edx (an SduWalkTree2 callback)
u8 __fastcall GoptCheckAssumeNoevalExpr(TUPLE* t, int* res)
{
    return GoptCheckAssumeExpr(t, 0, res);
}

// 10b4cc70  regs: t esi, res edi
// An __assume expression may not be evaluated if it has side effects or reads a multi-def temp: *res = 0 and
// stop the walk (1); else *res = 1.
u8 __fastcall GoptCheckAssumeExpr(TUPLE* t, int unused, int* res)
{
    TUPLE* l;
    if (TupQuerySideEffectHelper(t, 1)) {
        *res = 0;
        return 1;
    }
    for (l = t->u.instr.src; l; l = l->u.h.next)
        if (IS_SYMREF(l) && LSYM(l)->kind == SK_TMP && !LSYM(l)->def) {
            *res = 0;
            return 1;
        }
    *res = 1;
    return 0;
}

// 10b4ccd0  regs: f eax
// Delete every OPASSUME / OPASSUMEEXPR: an assumed value assigned to a temp becomes a plain assign (and its
// OPSIDEEFFECT use goes). Sets GoptFlowAltered when that empties a block, and GoptAssumesRemoved.
NOINL
void __fastcall GoptRemoveAssumes(FUNC* f)
{
    TUPLE *t, *next, *end, *l, *use, *u, *a, *p;
    end = ((BLOCK*)f->fg->g.last)->end;
    t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    while (t != end) {
        next = t->u.h.next;
        if (t->u.h.kind != TK_EHINSTR || (t->u.h.opcode != OPASSUME && t->u.h.opcode != OPASSUMEEXPR))
            continue;
        l = t->u.instr.dst;
        if (l) {
            if (IS_SYMREF(l) && LSYM(l)->def && (u = TupFindUseSym(t, LSYM(l), &use)) != 0
                && u->u.h.opcode == OPSIDEEFFECT) {
                TupRemove(u);
                next = t->u.h.next;
                TupRemoveDst(t, l);
            } else {
                a = TupMakeUnary(OPASSIGN, t->u.h.type, t->u.instr.dst, t->u.instr.src, TupInsertBefore, t);
                l = a->u.instr.dst;
                if (IS_SYMREF(l) && LSYM(l)->def)
                    GoptSetSyDef(LSYM(l), 0);
                HshEnterAssign(a, 1);
            }
        }
        for (p = t->u.ins.prev; p; p = p->u.ins.prev) {
            if (TUP_IS_INSTR(p))
                goto unlink;
            if (p->u.h.kind == TK_BLOCK)
                break;
        }
        for (p = t->u.h.next; p; p = p->u.h.next) {
            if (TUP_IS_INSTR(p))
                goto unlink;
            if (p->u.h.kind == TK_BLOCK)
                break;
        }
        GoptFlowAltered = 1;
    unlink:
        t->u.ins.prev->u.h.next = t->u.h.next;
        t->u.h.next->u.ins.prev = t->u.ins.prev;
        TupFree(t);
        GoptAssumesRemoved = 1;
        t = next;
    }
}
INL

/* TupFindBlock as LTCG inlined it */
__forceinline static BLOCK* GoptFindBlockInl(TUPLE* t)
{
    do {
        if (t->u.h.kind == TK_BLOCK)
            return t->u.ins.x20.bb;
        t = t->u.ins.prev;
    } while (t);
    return 0;
}

#define FBV_TEST(n, v) (((v)->bits[(n) >> 6] & BIT_masks[(n) & 63]) != 0)

// 10b4ce50  regs: d ecx, u eax
// Does instruction `d` dominate instruction `u`?
u8 __fastcall GoptInstrDominates(TUPLE* d, TUPLE* u)
{
    TUPLE* t;
    BLOCK *bd, *bu;
    for (t = d; t; t = t->u.h.next) {
        if (t->u.h.kind == TK_BLOCK) {
            bd = t->u.ins.x20.bb ? (BLOCK*)t->u.ins.x20.bb->n.prev : GoptFindBlockInl(d);
            bu = GoptFindBlockInl(u);
            if (FBV_TEST((unsigned)bd->number, bu->dom) && bd != bu)
                return 1;
            return 0;
        }
        if (t == u)
            return 1;
    }
    return 0;
}

// 10b4cf00  regs: d eax, u ecx
// GoptInstrDominates from the instructions' own block fields, and only within one loop.
u8 __fastcall GoptQuickInstrDominates(TUPLE* d, TUPLE* u)
{
    BLOCK* bd = d->u.ins.x24.bb;
    BLOCK* bu = u->u.ins.x24.bb;
    TUPLE* t;
    if (bd == bu) {
        for (t = d; t && t->u.h.kind != TK_BLOCK; t = t->u.h.next)
            if (t == u)
                return 1;
        return 0;
    }
    if (FBV_TEST((unsigned)bd->number, bu->dom) && bd->loop == bu->loop)
        return 1;
    return 0;
}

// 10b4cf70  regs: a eax, b ecx
// Does `a` post-dominate `b`? Within a block by order; across blocks only along a chain of single successors.
u8 __fastcall GoptQuickInstrPostDominates(TUPLE* a, TUPLE* b)
{
    BLOCK* ba = a->u.ins.x24.bb;
    BLOCK* bb = b->u.ins.x24.bb;
    TUPLE* t;
    if (ba == bb) {
        for (t = b; t && t->u.h.kind != TK_BLOCK; t = t->u.h.next)
            if (t == a)
                return 1;
        return 0;
    }
    do {
        if (bb->number > ba->number || !bb->n.succs || bb->n.succs->next_succ)
            break;
        bb = (BLOCK*)bb->n.succs->dst;
    } while (ba != bb);
    if (ba == bb)
        return 1;
    return 0;
}

// 10b4cfd0  regs: from ecx, to stack, leaf ebx
// Is `leaf` used or defined strictly between `from` and `to`, following single successors across blocks?
u8 __fastcall GoptReferencedInFlow(TUPLE* from, TUPLE* to, TUPLE* leaf)
{
    BLOCK* bf = GoptFindBlockInl(from);
    BLOCK* bt = GoptFindBlockInl(to);
    while (bf != bt) {
        if (ItfUseOrDefInRange(from, bf->end, leaf))
            return 1;
        bf = (BLOCK*)bf->n.succs->dst;
        from = bf->first;
    }
    return (u8)(ItfUseOrDefInRange(from, to, leaf) != 0);
}

/* ================= part 3 ================= */
// globopt.obj part P3: 0x10b4d050 .. 0x10b4fa00 (GoptReverseCopyProp .. GoptSingleUseCopyPropLegal).

/* ---- inline copies of helpers LTCG inlined into this range ---------------------------------------------- */

// SymKeyToSym (sym.obj) as inlined: keyMap[key >> 5]->slot[key & 31]
__forceinline static SYM* SymKeyToSymInl(u32 key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}

// the continuation of an SbvNextEx walk (the first element comes from the real SbvNextEx call)
__forceinline static unsigned SbvNextExInl(SBVITER* it)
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

// GoptListAlloc (P1) as inlined: a 0xff8-byte block of 16-byte nodes
__forceinline static void GoptListAllocInl(void)
{
    GOPTLIST* p;
    GOPTLIST* end;
    GoptListNextAvail = (GOPTLIST*)getmem(5, 0xff8);
    end = (GOPTLIST*)((char*)GoptListNextAvail + 0xfe0);
    for (p = GoptListNextAvail; p < end; p = (GOPTLIST*)((char*)p + 0x10))
        p->next = (GOPTLIST*)((char*)p + 0x10);
    p->next = 0;
}

// GoptListFree (P1) as inlined: splice the whole list onto the free list
/* is fenv_access off (set by the pragma and by /fp:strict; /fp:precise leaves it off)? a byte result: /LTCG shows not cl; and cl, 1 */
__forceinline static u8 FenvAccessOff(void)
{
    return ~(CurFunc->pragstat >> 7) & 1;
}

/* GoptListPush with the refill inlined too */
__forceinline static GOPTLIST* GoptListPushAllocInl(GOPTLIST* head, void* data)
{
    GOPTLIST* n = GoptListNextAvail;

    if (!n) {
        GOPTLIST* p;
        GOPTLIST* end;
        n = (GOPTLIST*)getmem(5, 0xff8);
        end = (GOPTLIST*)((char*)n + 0xfe0);
        for (p = n; p < end; p = (GOPTLIST*)((char*)p + 0x10))
            p->next = (GOPTLIST*)((char*)p + 0x10);
        p->next = 0;
    }
    GoptListNextAvail = n->next;
    n->data = data;
    n->next = head;
    return n;
}

__forceinline static void GoptListFreeInl(GOPTLIST** pl)
{
    GOPTLIST* l = *pl;
    if (l) {
        GOPTLIST* n;
        for (n = l->next; n; n = n->next)
            l = n;
        l->next = GoptListNextAvail;
        GoptListNextAvail = *pl;
        *pl = 0;
    }
}

// GoptAddUniqueDef / GoptAddUniqueUse (P1) as inlined. Returns the new node, or the list head when t is already
// on the list (the original's quirk: callers then set the head's aux field).
__forceinline static GOPTLIST* GoptAddUniqueDefInl(SYM* s, TUPLE* t)
{
    GOPTLIST* head = s->defs;
    GOPTLIST* l;
    for (l = head; l; l = l->next)
        if (l->data == t)
            break;
    if (!l) {
        if (!GoptListNextAvail)
            GoptListAllocInl();
        l = GoptListNextAvail;
        GoptListNextAvail = l->next;
        l->next = head;
        l->data = t;
        head = l;
    }
    s->defs = head;
    return head;
}

__forceinline static GOPTLIST* GoptAddUniqueUseInl(SYM* s, TUPLE* t)
{
    GOPTLIST* head = s->uses;
    GOPTLIST* l;
    for (l = head; l; l = l->next)
        if (l->data == t)
            break;
    if (!l) {
        if (!GoptListNextAvail)
            GoptListAllocInl();
        l = GoptListNextAvail;
        GoptListNextAvail = l->next;
        l->next = head;
        l->data = t;
        head = l;
    }
    s->uses = head;
    return head;
}

// GoptListTerm (P1) as inlined: reset the kind-5 heap, list free list = -1
__forceinline static void GoptListTermInl(void)
{
    freememInl(5);
    GoptListNextAvail = (GOPTLIST*)-1;
}

// TupUnlink as inlined: take t out of the stream
#define TUP_UNLINK(t) do { (t)->u.ins.prev->u.h.next = (t)->u.h.next; \
    (t)->u.h.next->u.ins.prev = (t)->u.ins.prev; } while (0)

// kinds 1 and 2 (OPREG / OPLOCAL leaves): +0x18 is a SYM
#define IS_SYMREF(l) (TKBIT(l) & TK_SYMREF_MASK)
// a temp with a single def
#define SYMREF_DEF(l) (IS_SYMREF(l) && (l)->u.reg.sym->def)

// two members of one equivalence class overlap
#define SYM_OVERLAP(m, s) ((m)->offset < (s)->size + (s)->offset && (s)->offset < (m)->size + (m)->offset)

/* ======== 0x10b4d050 .. 0x10b4fa00 ======== */

NOINL
// 10b4d050  regs: func stack
// Reverse copy propagation over the SYMs queued on GoptReverseCopyPropList: a temp with one use that is a copy
// into a user variable `v = t` gets v as the destination of all its defs, and the copy goes away.
void __fastcall GoptReverseCopyProp(FUNC* func)
{
    TY ty;
    TUPLE* prev;
    TUPLE* src;
    TUPLE* tnext;
    TUPLE* end;
    TUPLE* t;
    TUPLE* use;
    GOPTLIST* l;
    SYM** link;
    SYM* next;
    SYM* s;

    if (GoptReverseCopyPropList == (SYM*)-1) {
        GoptListTerm();
        return;
    }
    TupSetInstrBlock(func);
    do {
        s = GoptReverseCopyPropList;
        GoptReverseCopyPropList = (SYM*)-1;
        if (s == (SYM*)-1)
            break;
        do {
            next = s->hshIndirNext;
            link = &s->hshIndirNext;
            for (l = s->cprop; l; l = l->next) {
                if (((SYM*)l->data)->hshIndirNext) {
                    // still waiting for a SYM on the list: requeue
                    *link = GoptReverseCopyPropList;
                    GoptReverseCopyPropList = s;
                    goto requeued;
                }
            }
            if (s->uses && !s->uses->next && s->defs && (use = (TUPLE*)s->uses->data) != 0
                && use->u.instr.dst->u.h.kind == TK_SYM && !use->u.instr.dst->u.sym.u.sym->def
                && !TupQuerySideEffectHelper(use, 1)) {
                ty = use->u.h.type;
                for (l = s->defs; l; l = l->next) {
                    TUPLE* def = (TUPLE*)l->data;
                    TY dty;
                    if (!GoptQuickInstrPostDominates(def, use))
                        goto done;
                    if (GoptReferencedInFlow(def->u.h.next, use->u.instr.dst, use->u.ins.prev))
                        goto done;
                    if (GoptReferencedInFlow(def->u.h.next, use->u.instr.src, use->u.ins.prev))
                        goto done;
                    dty = def->u.instr.dst->u.h.type;
                    if (!TyCompatible(dty, ty)) {
                        switch (def->u.instr.src->u.h.kind) {
                        case TK_REG: case TK_SYM: case TK_INDIR: case TK_ICONST:
                            if (GoptEquivable(dty, ty))
                                break;
                            goto done;
                        default:
                            goto done;
                        }
                    }
                }
                for (l = s->defs; l; l = l->next) {
                    TUPLE* def = (TUPLE*)l->data;
                    TupReplaceDst(def, def->u.instr.dst, use->u.instr.dst);
                    src = def->u.instr.src;
                    switch (src->u.h.kind) {
                    case TK_0: case TK_REG: case TK_SYM:
                        if ((1 << TY_CLASS(def->u.h.type)) & 0x1e) {
                            u16 sz = TY_SIZE(def->u.h.type);
                            if ((sz > 4 || MdmPutShorteningConverts()) && sz > TY_SIZE(ty)) {
                                prev = def->u.ins.prev;
                                RdrAddCvts(&src, ty, &prev);
                                TupReplaceSrc(def, def->u.instr.src, src);
                            }
                        }
                        def->u.instr.src->u.reg.sym = SymMakeEquiv(src->u.reg.sym, ty, 0, 0);
                        break;
                    case TK_ICONST:
                        GoptConvertConstant(ty, src);
                        break;
                    case TK_DATAADDR: case TK_CODEADDR: case TK_EA: case TK_INDIR: case TK_FCONST:
                        break;
                    default:
                        __assume(0);
                    }
                    src->u.h.type = ty;
                    def->u.h.type = ty;
                }
                TUP_UNLINK(use);
                TupFree(use);
            }
        done:
            *link = 0;
            s->uses = 0;
            s->defs = 0;
            s->cprop = 0;
        requeued:
            s = next;
        } while (next != (SYM*)-1);
    } while (GoptReverseCopyPropList != (SYM*)-1);

    // the local cases marked 0x40 by the copy-propagation passes: fold `v = t` into t's def or its use
    end = ((BLOCK*)func->fg->g.last)->end;
    for (t = ((BLOCK*)func->fg->g.first)->first->u.h.next; t != end; t = tnext) {
        u8 f = t->u.h.iflags;
        tnext = t->u.h.next;
        if (f & 1)
            t->u.ins.x24.bb = 0;
        if (f & 0x40) {
            TUPLE* dst;
            SYM* d;
            t->u.h.iflags = f & ~0x40;
            dst = t->u.instr.dst;
            if (IS_SYMREF(dst) && dst->u.reg.sym->def) {
                TUPLE* leaf;
                TUPLE* u;
                d = dst->u.reg.sym;
                u = TupFindUseSym(t, d, &leaf);
                if (d == leaf->u.reg.sym) {
                    TY lty = leaf->u.h.type;
                    leaf = TupReplaceSrc(u, leaf, t->u.instr.src);
                    leaf->u.h.type = lty;
                    TUP_UNLINK(t);
                    TupFree(t);
                    if (!d->kills && !d->killVector)
                        SymFree(d);
                }
            } else {
                src = t->u.instr.src;
                if (IS_SYMREF(src) && src->u.reg.sym->def) {
                    TUPLE* def;
                    d = src->u.reg.sym;
                    def = d->def;
                    if (def->u.h.kind != TK_CALL) {
                        TUPLE* ddst = def->u.instr.dst;
                        SYM* ds = ddst->u.reg.sym;
                        if (ds == d) {
                            TY dty = ddst->u.h.type;
                            TupReplaceDst(def, ddst, dst)->u.h.type = dty;
                            TUP_UNLINK(t);
                            TupFree(t);
                            if (!ds->kills && !ds->killVector)
                                SymFree(ds);
                        }
                    }
                }
            }
        }
    }
    GoptListTermInl();
}

INL
// 10b4d4e0  regs: func ecx, loop stack
// Available expressions at the loop head: small loops get GdfAvailableExpressions; otherwise the assignments
// and compares available at the landing pad whose operands are loop constants are added to every predecessor
// of the head.
void __fastcall GoptUpdateDataFlow(LOOP* loop, FUNC* func)
{
    BLOCK* tail = loop->tail;
    BLOCK* head = loop->head;
    SBV* avail;
    SBV* consts;
    SBVITER it;
    unsigned key;
    GREDGE* e;

    if (loop->flags & 1)
        return;
    GoptCheckLoop(func, loop);
    if (loop->flags & 1)
        return;
    if (GoptDoCSE && loop->tail->number - loop->head->number + 1 <= GoptLoopOptimizeThreshold) {
        GdfAvailableExpressions(head, tail);
        return;
    }
    avail = SbvCreateInl(7);
    consts = (SBV*)loop->f34;
    for (key = SbvNextEx(((BLOCK*)loop->head->n.prev)->availOut, &it); key != (unsigned)-1;
         key = SbvNextExInl(&it)) {
        HSH* h = SymKeyToSymInl(key)->hsh;
        if ((unsigned)h->opcode == OPASSIGN || ((unsigned)h->opcode >= OPEQ && (unsigned)h->opcode <= OPGE)) {
            TUPLE* s = h->srcs;
            u8 ok = 1;
            for (; s; s = s->u.h.next) {
                switch (s->u.h.kind) {
                case TK_REG: case TK_SYM:
                    if (!SbvTestBit(consts, s->u.reg.sym->key))
                        ok = 0;
                    break;
                case TK_DATAADDR: case TK_CODEADDR: case TK_EA: case TK_ICONST: case TK_8: case TK_FCONST:
                    break;
                default:
                    ok = 0;
                    break;
                }
            }
            if (ok)
                SbvSetBitInl(key, avail);
        }
    }
    if (avail->head)
        for (e = loop->head->n.preds; e; e = e->next_pred)
            SbvOr(avail, ((BLOCK*)e->src)->availOut);
    SbvFreeHInl(avail);
}

// 10b4d760  regs: loop edi
// GoptLoopAltered = union of the altered sets of the loop's blocks
void __fastcall GoptCalcLoopAltered(LOOP* loop)
{
    BLOCK* b;
    SbvFreeList(GoptLoopAltered);
    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
        SbvOr(b->liveOut, GoptLoopAltered);
}

// 10b4d790  regs: func stack
// Order region-constant adds: `t1 = a + c; t2 = t1 + d` with c, d both marked 0x80 (region constant) is turned
// into `t1 = a + ...` with the two region constants added first, so the constant part can be hoisted.
void __fastcall GoptSortRegionConstants(FUNC* func)
{
    TUPLE* t;
    TUPLE* next;
    TUPLE* end;
    TUPLE* leaf;

    if (!func->loops)
        return;
    end = ((BLOCK*)func->fg->g.last)->end;
    for (t = ((BLOCK*)func->fg->g.first)->first->u.h.next; t != end; t = next) {
        TUPLE* dst;
        TUPLE* use;
        next = t->u.h.next;
        if (t->u.h.opcode != OPADD || TUP_GMARK(t) == 0x12)
            continue;
        dst = t->u.instr.dst;
        if (!IS_SYMREF(dst) || !dst->u.reg.sym->def)
            continue;
        if (t->u.ins.line) {
            LineOffset = t->u.ins.line;
            LineNumber = func->baseLine + LineOffset;
        }
        use = TupFindUseSym(t, dst->u.reg.sym, &leaf);
        if (use->u.h.opcode != OPADD)
            continue;
        if (TupCmpLeafs(t->u.instr.dst, use->u.instr.src)) {
            TUPLE* a = use->u.instr.src;
            TUPLE* b = a->u.h.next;
            TUPLE* c = b->u.h.next;
            use->u.instr.src = b;
            b->u.h.next = a;
            a->u.h.next = c;
        }
        if (!TupCmpLeafs(t->u.instr.dst, use->u.instr.src)) {
            TUPLE* x;
            TUPLE* u1 = use->u.instr.src->u.h.next;
            u8 c0 = t->u.instr.src->u.leaf.lflags2 >> 7;
            u8 c1 = t->u.instr.src->u.h.next->u.leaf.lflags2 >> 7;
            if (!(u1->u.leaf.lflags2 & 0x80))
                continue;
            if (c0) {
                if (c1)
                    continue;
                x = t->u.instr.src->u.h.next;
            } else {
                if (!c1)
                    continue;
                x = t->u.instr.src;
            }
            if (x->u.h.kind != TK_SYM || GCAddIsInteriorPointer(use))
                continue;
            TupUnlinkSrc(t, x);
            TupUnlinkSrc(use, u1);
            TupAppendSrc(t, u1);
            TupAppendSrc(use, x);
            t->u.instr.dst->u.leaf.lflags2 |= 0x80;
            use->u.instr.src->u.leaf.lflags2 |= 0x80;
            for (next = t->u.h.next; next != use; next = next->u.h.next) {
                TUPLE* d = next->u.instr.dst;
                if (d && (!IS_SYMREF(d) || !d->u.reg.sym->def))
                    break;
            }
            TupMoveBefore(t, next);
            next = t->u.h.next;
        }
    }
}

// 10b4d950  regs: loop stack, set eax
// set = union of the live-in sets of the loop exits' successors outside the loop
void __fastcall GoptCalcLoopLiveOut(LOOP* loop, SBV* set)
{
    LOOPEXIT* x;
    GREDGE* e;
    SbvFreeList(set);
    for (x = loop->exits; x; x = x->next) {
        for (e = x->block->n.succs; e; e = e->next_succ) {
            BLOCK* d = (BLOCK*)e->dst;
            if (d->loop != loop)
                SbvOr(d->gLiveIn, set);
        }
    }
}

NOINL
// 10b4d9a0  regs: s eax, leaf/instr/flag stack
// Record a use of s (leaf in instr). Not merging (flag 0): it is a single-use candidate when s has one def and
// this one use, the def can be copied here (types, PGO and float rules) and dominates the use.
void __fastcall GoptSingleUseCpropUse(SYM* s, TUPLE* leaf, TUPLE* instr, u8 merge)
{
    GOPTLIST* l;
    TUPLE* def;
    TUPLE* dleaf;

    if (!TupFindSrcSym(instr, s))
        return;
    if (merge) {
        GoptAddUniqueUse(s, instr)->auxc = leaf;
        return;
    }
    s->uses = GoptListPushInl(s->uses, instr);
    s->uses->auxc = leaf;
    if (s->defs && !s->defs->next && s->uses && !s->uses->next) {
        TY dty;
        def = (TUPLE*)s->defs->data;
        dleaf = (TUPLE*)s->defs->aux8;
        if (TUP_GMARK(def) == 0xb || !ItfTotalInterf(dleaf, leaf)
            || dleaf->u.reg.sym->offset != leaf->u.reg.sym->offset)
            goto fail;
        dty = dleaf->u.h.type;
        if (TY_CLASS(dty) == TYC_BLOCK || TY_CLASS(dty) == TYC_BLOCK7)
            goto fail;
        if (TY_CLASS(leaf->u.h.type) == TYC_BLOCK || TY_CLASS(leaf->u.h.type) == TYC_BLOCK7)
            goto fail;
        if (TY_CLASS(dty) == TYC_FLOAT || TY_CLASS(leaf->u.h.type) == TYC_FLOAT) {
            if (!FenvAccessOff())
                goto fail;
            if (Wvm_flag && def->u.h.opcode == OPASSIGN && dty == 0x5004) {
                TUPLE* src = def->u.instr.src;
                if (IS_SYMREF(src) && src->u.reg.sym->def && src->u.reg.sym->def->u.h.opcode != OPCONVERT)
                    goto fail;
            }
        }
        if (PogoFlag == 1 && instr->u.h.kind == TK_CALL && leaf == instr->u.instr.src
            && def->u.instr.src->u.h.kind == TK_CODEADDR)
            goto fail;
        if (!GoptEquivable(dleaf->u.h.type, leaf->u.h.type) || TupQuerySideEffectDst(dleaf)
            || TupQuerySideEffectHelper(leaf, 1) || !GoptQuickInstrDominates(def, instr))
            goto fail;
        l = GoptListPush(s->cprop, s);
        s->cprop = l;
        l->aux8 = def;
        l->auxc = instr;
        TUP_GMARK(def) = TUP_GMARK(def) ? 0xb : 0xa;
        goto tail;
    }
fail:
    for (l = s->defs; l; l = l->next)
        TUP_GMARK((TUPLE*)l->data) = 0xb;
tail:
    if (s->uses && !s->uses->next)
        return;
    for (l = s->uses; l; l = l->next)
        ((TUPLE*)l->auxc)->u.leaf.lflags2 &= ~0x10;
}

INL
NOINL
// 10b4dbc0  regs: all stack
// Record a def of s (leaf in instr). Not merging: the new def kills the earlier ones it overlaps (marked 0xb),
// and starts s's def list afresh.
void __fastcall GoptSingleUseCpropDef(SYM* s, TUPLE* leaf, TUPLE* instr, u8 merge)
{
    GOPTLIST* l;
    GOPTLIST* n;

    if (merge) {
        GoptAddUniqueDef(s, instr)->aux8 = leaf;
        return;
    }
    for (l = s->defs; l; l = l->next) {
        TUPLE* d = (TUPLE*)l->data;
        if (!ItfTotalInterf(leaf, d->u.instr.dst))
            TUP_GMARK(d) = 0xb;
    }
    GoptListFreeInl(&s->defs);
    GoptListFreeInl(&s->uses);
    if (instr->u.h.opcode != OPASSIGN)
        TUP_GMARK(instr) = 0xb;
    s->defs = GoptListPushAllocInl(s->defs, instr);
    s->defs->aux8 = leaf;
}

INL
// 10b4dcd0  regs: pas eax
// A reference through points-at set pas: no def of a candidate in the set can be propagated past it.
void __fastcall GoptSingleUseCpropAliasRefIndex(unsigned pas)
{
    PASNODE* p;
    PASNODE* outer;
    if (pas >= (unsigned)NextPasIndex)
        pas = PASMap[pas - NextPasIndex].pas;
    p = PointsAtSets[pas];
    outer = 0;
    while (p) {
        SYM* s = p->sym;
        if (s->kind == SK_12) {
            outer = p;
            p = s->pasList;
            if (!p) {
                p = outer->next;
                continue;
            }
            s = p->sym;
        }
        if (s->gflags & 8) {
            GOPTLIST* l;
            for (l = s->defs; l; l = l->next)
                TUP_GMARK((TUPLE*)l->data) = 0xb;
        }
        p = p->next;
        if (!p && outer) {
            p = outer->next;
            outer = 0;
        }
    }
}

// remove l from instr's src list and free it (and its memref registers): the leaf-freeing loop of
// GoptSummarizeExpression and GoptSingleUseCopyPropLegal
__forceinline static void GoptFreeSummaryLeaf(TUPLE* se, TUPLE* l)
{
    if (TKBIT(l) & TK_MEMREF_MASK) {
        TUPLE* r = l->u.mem.base;
        if (r) {
            r->u.leaf.lflags &= ~0x20;
            if (l->u.leaf.lflags2 & 0x20)
                TupFree(r);
            else
                TupRemoveSrc(se, r);
            l->u.mem.base = 0;
        }
        r = l->u.mem.index;
        if (r) {
            r->u.leaf.lflags &= ~0x20;
            if (l->u.leaf.lflags2 & 0x20)
                TupFree(r);
            else
                TupRemoveSrc(se, r);
            l->u.mem.index = 0;
        }
    }
    TupFree(l);
}

__forceinline static TUPLE* GoptSummarizeExpressionInl(TUPLE* t, u8 noDsts, u8 callSrcs, u8* hasCall)
{
    TUPLE* se;
    TUPLE* l;
    TUPLE* next;
    u8 changed;

    *hasCall = t->u.h.kind == TK_CALL;
    if (!noDsts && TupQuerySideEffectHelper(t, 1))
        return 0;
    se = TupAlloc(TK_EHINSTR);
    se->u.h.iflags |= 1;
    se->u.h.opcode = OPSIDEEFFECT;
    se->u.h.type = 0x1004;
    se->u.ins.line = (u16)LineOffset;
    if (!noDsts)
        for (l = t->u.instr.dst; l; l = l->u.h.next)
            TupAppendDst(se, l);
    for (l = t->u.instr.src; l; l = l->u.h.next)
        if (!(TKBIT(l) & 0x18))
            TupAppendSrc(se, l);
    if (!noDsts)
        TupAppendSrc(se, se->u.instr.dst);
    do {
        changed = 0;
        for (l = se->u.instr.src; l; l = next) {
            next = l->u.h.next;
            if (IS_SYMREF(l) && l->u.reg.sym->def) {
                TUPLE* def = l->u.reg.sym->def;
                TUPLE* p;
                TUPLE* prev;
                u8 r;
                if (def->u.h.kind == TK_CALL) {
                    *hasCall = 1;
                    if (callSrcs)
                        r = TupQuerySideEffectHelper(def->u.instr.src, 1);
                    else {
                        r = TupQuerySideEffectHelper(def, 1);
                        r |= PogoFlag == 1 && def->u.ins.x20.pogo && (((u8*)def->u.ins.x20.pogo)[0x49] & 8);
                    }
                } else
                    r = TupQuerySideEffectHelper(def, 1);
                if (r) {
                    TupFree(se);
                    return 0;
                }
                prev = 0;
                for (p = se->u.instr.src; p; p = p->u.h.next) {
                    if (p == l)
                        break;
                    prev = p;
                }
                if (prev)
                    prev->u.h.next = l->u.h.next;
                else
                    se->u.instr.src = l->u.h.next;
                GoptFreeSummaryLeaf(se, l);
                for (p = def->u.instr.src; p; p = p->u.h.next)
                    if (!(p->u.leaf.lflags & 0x20))
                        TupAppendSrc(se, p);
                for (p = def->u.instr.dst; p; p = p->u.h.next)
                    if (!IS_SYMREF(p) || !p->u.reg.sym->def)
                        TupAppendDst(se, p);
                changed = 1;
            } else if (TKBIT(l) & TK_MEMREF_MASK) {
                if (l->u.mem.base)
                    l->u.mem.base->u.leaf.lflags &= ~0x20;
                l->u.mem.base = 0;
            }
        }
    } while (changed);
    return se;
}

NOINL
// 10b4dd50  regs: t eax, the rest stack
// Build an OPSIDEEFFECT tuple summarizing what t's whole expression tree reads and writes: single-def temps are
// replaced by their defs' operands. Returns 0 when something in the tree has a side effect.
TUPLE* __fastcall GoptSummarizeExpression(TUPLE* t, u8 noDsts, u8 callSrcs, u8* hasCall)
{
    return GoptSummarizeExpressionInl(t, noDsts, callSrcs, hasCall);
}

INL
// 10b4dfc0
// Follow single-def temps from t to the instruction that finally uses the value
TUPLE* __fastcall GoptFindTreeTop(TUPLE* t)
{
    TUPLE* leaf;
    TUPLE* d = t->u.instr.dst;
    if (d && IS_SYMREF(d)) {
        SYM* sy = d->u.reg.sym;
        if (sy->def) {
            TUPLE* u = TupFindUseSym(t, sy, &leaf);
            if (u)
                return GoptFindTreeTop(u);
        }
    }
    return t;
}

// 10b4e010
// Does a side effect of instr (or of the instructions its value flows into) cover leaf?
u8 __fastcall GoptCoveredBySideEffect(TUPLE* instr, TUPLE* leaf)
{
    u8 r = TupQuerySideEffectHelper(leaf, 1);
    TUPLE* d;
    TUPLE* l;
    if (instr->u.h.kind == TK_CALL) {
        TUPLE* save = instr->u.instr.src->u.h.next;
        instr->u.instr.src->u.h.next = 0;
        r |= TupQuerySideEffectHelper(instr, 1);
        instr->u.instr.src->u.h.next = save;
    } else if (instr->u.h.kind == TK_INTRINSIC)
        r |= TupQuerySideEffectHelper(instr, 1);
    else {
        TUPLE* save = instr->u.instr.src;
        instr->u.instr.src = 0;
        r |= TupQuerySideEffectHelper(instr, 1);
        instr->u.instr.src = save;
    }
    d = instr->u.instr.dst;
    if (d && IS_SYMREF(d)) {
        SYM* sy = d->u.reg.sym;
        if (sy->def) {
            TUPLE* u = TupFindUseSym(instr, sy, &l);
            if (u)
                r |= GoptCoveredBySideEffect(u, l);
        }
    }
    return r;
}

// 10b4e0b0
// Every leaf of t's expression tree is s or a constant/address: the tree may be re-optimised
u8 __fastcall GoptSingleUseCopyPropOptimizeExprOk(TUPLE* t, SYM* s)
{
    TUPLE* l;
    if ((u8)t->u.ins.seqno)
        return 0;
    for (l = t->u.instr.src; l; l = l->u.h.next) {
        if (IS_SYMREF(l) && l->u.reg.sym->def) {
            if (!GoptSingleUseCopyPropOptimizeExprOk(l->u.reg.sym->def, s))
                return 0;
        } else if (IS_SYMREF(l) && l->u.reg.sym != s)
            return 0;
    }
    return 1;
}

// make a temp of type ty, `tmp = op src` before where; returns the new instruction (its dst is the temp)
__forceinline static TUPLE* GoptMakeTmpUnary(unsigned op, TY ty, TUPLE* src, TUPLE* where)
{
    TUPLE* tmp = TupMakeTmpReg(ty);
    TUPLE* i = TupMakeUnary(op, ty, tmp, src, TupInsertBefore, where);
    tmp->u.reg.sym->def = i;
    return i;
}

// 10b4e110  regs: func stack
// Single-use copy propagation: a temp assigned once and used once has its value expression copied into the use
// (forward substitution) when GoptSingleUseCopyPropLegal allows it. Pass 1 walks the blocks in lexical order
// collecting defs and uses of the candidate SYMs (GoptSingleUseCpropUse/Def), merging lists along forward flow
// edges; pass 2 performs the substitutions and re-optimises the expressions that changed.
void __fastcall GoptSingleUseCopyProp(FUNC* func)
{
    SBVITER it;
    unsigned key;
    SYM* cands;
    SYM* s;
    SYM* work;
    BLOCK* b;
    BLOCK* bnext;
    GOPTLIST* newDefs;
    GOPTLIST* exprs;
    GOPTLIST* n;
    TUPLE* t;

    if (!GoptSingleUseCopyPropCandidates)
        return;
    cands = 0;
    for (key = SbvNextEx(GoptSingleUseCopyPropCandidates, &it); key != (unsigned)-1; key = SbvNextExInl(&it)) {
        u8 aliased;
        s = SymKeyToSymInl(key);
        s->gflags |= 8;
        s->u28.cpropNext = cands;
        aliased = SbvTestBitCInl(PasAliasedSyms, key);
        s->gflags ^= (((aliased != 0) << 4) ^ s->gflags) & 0x10;
        cands = s;
    }
    SbvFreeHInl(GoptSingleUseCopyPropCandidates);
    GoptSingleUseCopyPropCandidates = 0;
    if (!cands)
        return;

    // GoptListInit, inlined
    freememInl(5);
    GoptListNextAvail = 0;
    TupSetInstrBlock(func);

    /* ---- pass 1: collect defs and uses block by block ---- */
    newDefs = 0;
    for (b = (BLOCK*)func->fg->g.first; b; b = bnext) {
        GREDGE* e;
        BLOCK* lexSucc;
        int back;
        int nsucc;
        u8 found;
        SBV* liveOut;

        bnext = (BLOCK*)b->n.next;
        work = (SYM*)-1;
        // merge the lists the forward predecessors left
        for (e = b->n.preds; e; e = e->next_pred) {
            BLOCK* p = (BLOCK*)e->src;
            GOPTLIST* r;
            if (p->number >= b->number)
                continue;
            for (r = p->cpropRecs; r; r = r->next) {
                GOPTLIST* d;
                s = (SYM*)r->data;
                if (!s->hshIndirNext) {
                    s->hshIndirNext = work;
                    work = s;
                }
                for (d = (GOPTLIST*)r->aux8; d; d = d->next)
                    {
                    GOPTLIST* nextdef = (GOPTLIST*)d->aux8;
                    GoptAddUniqueDefInl(s, (TUPLE*)d->data)->aux8 = (void*)nextdef;
                }
                for (d = (GOPTLIST*)r->auxc; d; d = d->next) {
                    TUPLE* leaf = (TUPLE*)d->auxc;
                    if (TupFindSrcSym((TUPLE*)d->data, s))
                        GoptAddUniqueUseInl(s, (TUPLE*)d->data)->auxc = leaf;
                }
            }
            if (--p->cpropPending == 0) {
                for (r = p->cpropRecs; r; r = r->next) {
                    GoptListFreeInl((GOPTLIST**)&r->aux8);
                    GoptListFreeInl((GOPTLIST**)&r->auxc);
                }
                GoptListFreeInl(&p->cpropRecs);
            }
        }
        // a join (or the entry): only SYMs with exactly one def and one use keep their candidate
        if (!b->n.preds || b->n.preds->next_pred) {
            for (s = work; s != (SYM*)-1; s = s->hshIndirNext) {
                GOPTLIST* l;
                if (s->uses && !s->uses->next && s->defs && !s->defs->next)
                    continue;
                for (l = s->defs; l; l = l->next)
                    if (TUP_GMARK((TUPLE*)l->data) != 0xa)
                        TUP_GMARK((TUPLE*)l->data) = 0xb;
            }
        }
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            TUPLE* l;
            if (!(t->u.h.iflags & 1)) {
                if (t->u.h.kind == TK_ENTRY) {
                    // parameters: an assignment `p = p` after the entry stands for the incoming value
                    BLOCK* blk;
                    TUPLE* x;
                    for (x = t; x; x = x->u.ins.prev)
                        if (x->u.h.kind == TK_BLOCK)
                            break;
                    blk = x ? x->u.ins.x20.bb : 0;
                    for (s = cands; s; s = s->u28.cpropNext) {
                        TY ty;
                        TUPLE* leaf;
                        TUPLE* a;
                        if (s->kind != SK_PARAM)
                            continue;
                        ty = s->ty;
                        s->hshIndirNext = work;
                        work = s;
                        leaf = TupAlloc(TK_SYM);
                        leaf->u.h.kind = TK_SYM;
                        leaf->u.h.opcode = OPLOCAL;
                        leaf->u.h.type = ty;
                        leaf->u.sym.u.sym = s;
                        if (TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7) {
                            a = TupMakeMbUnary(OPMBASSIGN, ty, leaf, leaf, TupMakeIntConst(0x1004, TY_SIZE(ty)),
                                               TupInsertAfter, t);
                            a->u.h.kind = TK_INSTR;
                            a->u.h.opcode = OPASSIGN;
                        } else
                            a = TupMakeUnary(OPASSIGN, ty, leaf, leaf, TupInsertAfter, t);
                        GOPT_LIST_PUSH(newDefs, a);
                        GoptSingleUseCpropDef(s, a->u.instr.dst, a, 0);
                        TUP_GMARK(a) = 0xb;
                        a->u.ins.x24.bb = blk;
                    }
                }
                continue;
            }
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                switch (l->u.h.kind) {
                case TK_SYM:
                    s = l->u.sym.u.sym->base;
                    if (s->gflags & 8) {
                        SYM* bs = s->base;
                        if (bs->base->ssr && (bs->fl7 & 0x20) && bs->ssr && bs->ssr->cls == 1
                            && (bs->ssr->attr & 0x2000))
                            break;
                        if (WpaSymCanBeRestrict(s) && !(bs->ssr->attr & 0x800000))
                            break;
                        if (!s->hshIndirNext) {
                            s->hshIndirNext = work;
                            work = s;
                        }
                        GoptSingleUseCpropUse(s, l, t, 0);
                    }
                    break;
                case TK_INDIR:
                    GoptSingleUseCpropAliasRefIndex(l->u.mem.pas);
                    break;
                case TK_SYMSET:
                    GoptSingleUseCpropAliasRefIndex(l->u.set.value);
                    break;
                }
            }
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                switch (l->u.h.kind) {
                case TK_SYM:
                    s = l->u.sym.u.sym->base;
                    if (s->gflags & 8) {
                        if (!s->hshIndirNext) {
                            s->hshIndirNext = work;
                            work = s;
                        }
                        GoptSingleUseCpropDef(s, l, t, 0);
                    }
                    break;
                case TK_INDIR:
                    GoptSingleUseCpropAliasRefIndex(l->u.mem.pas);
                    break;
                case TK_SYMSET:
                    GoptSingleUseCpropAliasRefIndex(l->u.set.value);
                    break;
                }
            }
            // a barrier (EH, catch return, a PGO-instrumented call): pending defs can't cross it
            if ((t->u.h.kind == TK_EHINSTR && t->u.h.opcode != OPPROBE
                 && (t->u.h.opcode != OPSIDEEFFECT || !((u32)t->u.eh.aux & 1)))
                || t->u.h.opcode == OPCATCHRET
                || (PogoFlag == 1 && t->u.h.kind == TK_CALL && t->u.ins.x20.pogo
                    && (((u8*)t->u.ins.x20.pogo)[0x49] & 8))) {
                for (s = work; s != (SYM*)-1; s = s->hshIndirNext) {
                    GOPTLIST* d;
                    for (d = s->defs; d; d = d->next) {
                        TUPLE* x = (TUPLE*)d->data;
                        if (TUP_GMARK(x) != 0xa || SYMREF_DEF(x->u.instr.src))
                            TUP_GMARK(x) = 0xb;
                    }
                }
            }
        }
        // back edges: a value live around a loop can't be propagated
        lexSucc = 0;
        back = 0;
        found = 0;
        {
            SBV* backLive = 0;
            for (e = b->n.succs; e; e = e->next_succ) {
                if (((BLOCK*)e->dst)->number <= b->number) {
                    back++;
                    if (!found) {
                        backLive = ((BLOCK*)e->dst)->gLiveIn;
                        found = 1;
                    }
                }
            }
            liveOut = b->gSet30;
            for (s = work; s != (SYM*)-1; s = s->hshIndirNext) {
                GOPTLIST* d;
                if (SbvTestBitCInl(liveOut, s->key))
                    for (d = s->defs; d; d = d->next)
                        if (TUP_GMARK((TUPLE*)d->data) == 0xa)
                            TUP_GMARK((TUPLE*)d->data) = 0xb;
                if (s->gflags & 0x10) {
                    for (d = s->defs; d; d = d->next)
                        TUP_GMARK((TUPLE*)d->data) = 0xb;
                    GoptListFreeInl(&s->defs);
                    GoptListFreeInl(&s->uses);
                } else if (backLive) {
                    SYM* m;
                    for (m = s->base; m; m = m->equivNext) {
                        if ((m == s || SYM_OVERLAP(m, s)) && SbvTestBitCInl(backLive, m->key)) {
                            for (d = s->defs; d; d = d->next)
                                TUP_GMARK((TUPLE*)d->data) = 0xb;
                            break;
                        }
                    }
                }
            }
        }
        nsucc = 0;
        for (e = b->n.succs; e; e = e->next_succ)
            nsucc++;
        b->cpropPending = nsucc - back;
        if (nsucc - back <= 0) {
            while (work != (SYM*)-1) {
                s = work;
                work = s->hshIndirNext;
                s->hshIndirNext = 0;
                GoptListFreeInl(&s->defs);
                GoptListFreeInl(&s->uses);
            }
        } else {
            while (work != (SYM*)-1) {
                s = work;
                work = s->hshIndirNext;
                s->hshIndirNext = 0;
                if (s->uses || s->defs) {
                    if (!GoptListNextAvail)
                        GoptListAllocInl();
                    n = GoptListNextAvail;
                    GoptListNextAvail = n->next;
                    n->next = b->cpropRecs;
                    n->data = s;
                    b->cpropRecs = n;
                    n->aux8 = s->defs;
                    n->auxc = s->uses;
                    s->defs = 0;
                    s->uses = 0;
                }
            }
        }
    }

    /* ---- pass 2: the candidates whose def survived (mark 0xa) and whose use leaf is still marked 0x10 ---- */
    exprs = 0;
    do {
        s = cands;
        cands = s->u28.cpropNext;
        while ((n = s->cprop) != 0) {
            TUPLE* use;
            TUPLE* leaf;
            s->cprop = n->next;
            use = (TUPLE*)n->auxc;
            leaf = TupFindSrcSym(use, s);
            if (TUP_GMARK((TUPLE*)n->aux8) == 0xa && (leaf->u.leaf.lflags2 & 0x10)) {
                n->next = exprs;
                ((u8*)&use->u.ins.seqno)[0]++;
                exprs = n;
            }
        }
        s->cprop = 0;
        s->u28.cpropNext = 0;
    } while (cands);

    GoptExpressionOptimizeList = 0;
    while (exprs) {
        GOPTLIST* deferred = 0;
        GOPTLIST* nnext;
        for (n = exprs; n; n = nnext) {
            TUPLE* def = (TUPLE*)n->aux8;
            TUPLE* use;
            TUPLE* copy;
            TUPLE* leaf;
            TUPLE* d;
            SYM* ds;
            GOPTLIST* l;
            GOPTLIST* prev;
            TY ty;
            int dummy1, dummy2;
            nnext = n->next;
            if ((u8)def->u.ins.seqno) {
                // its own expression still has pending substitutions: next round
                n->next = deferred;
                deferred = n;
                continue;
            }
            ds = def->u.instr.dst->u.reg.sym;
            use = (TUPLE*)n->auxc;
            ((u8*)&use->u.ins.seqno)[0]--;
            if (!GoptSingleUseCopyPropLegal(def, use, ds))
                continue;
            SduMoveTreeBefore(use, def);
            if (use->u.ins.x24.bb != def->u.ins.x24.bb) {
                GoptInstrBlock = use->u.ins.x24.bb;
                SduWalkTree2(def, GoptSetInstrBlock, &dummy1);
            }
            SduWalkTree2(def, GoptSetTempvarCANT_MAKE_SDSU, &dummy2);
            copy = TupCopy(def->u.instr.src);
            leaf = TupFindSrcSym(use, ds);
            ty = leaf->u.h.type;
            if (copy->u.h.type != ty) {
                TUPLE* cvt = GoptMakeTmpUnary(OPCONVERT, ty, copy, use);
                copy = cvt->u.instr.dst;
                GoptCheckTooCheapCse(cvt);
            }
            if ((leaf->u.leaf.lflags & 0x20) && !IS_SYMREF(copy)) {
                // an address component needs a register
                TUPLE* a = GoptMakeTmpUnary(OPASSIGN, copy->u.h.type, copy, use);
                copy = a->u.instr.dst;
            }
            ty = copy->u.h.type;
            if ((ty & 0xf000) == 0x5000
                && (use->u.h.opcode != OPASSIGN || SYMREF_DEF(use->u.instr.dst))
                && use->u.h.opcode != OPARG) {
                // keep the float rounding of the store the copy replaces
                TUPLE* p = GoptMakeTmpUnary(OPPAREN, ty, copy, use);
                copy = p->u.instr.dst;
                p->u.ins.line = use->u.ins.line;
                GoptCheckTooCheapCse(p);
            }
            TupReplaceSrc(use, leaf, copy);
            TUP_UNLINK(def);
            TupFree(def);
            prev = 0;
            for (l = GoptExpressionOptimizeList; l; l = l->next) {
                if (l->data == def) {
                    if (prev)
                        prev->next = l->next;
                    else
                        GoptExpressionOptimizeList = l->next;
                    break;
                }
                prev = l;
            }
            if (GoptSingleUseCopyPropOptimizeExprOk(use, ds)) {
                switch (use->u.h.opcode) {
                case OPRET: case OPCMP: case OPBRANCH: case OPSWITCH: case OPASSUME:
                    break;
                default: {
                    u8 hadDef = 0;
                    SYM* m;
                    SYM* us;
                    d = use->u.instr.dst;
                    if (d && IS_SYMREF(d) && (us = d->u.reg.sym)->def) {
                        hadDef = 1;
                        m = us->base;
                        if (!m->equivNext)
                            us->def = 0;
                        else
                            for (; m; m = m->equivNext)
                                if (m == us || SYM_OVERLAP(m, us))
                                    m->def = 0;
                    }
                    use = OptInstrExpr(use);                // inlined by LTCG
                    if (hadDef) {
                        us = use->u.instr.dst->u.reg.sym;
                        m = us->base;
                        if (!m->equivNext)
                            us->def = use;
                        else
                            for (; m; m = m->equivNext)
                                if (m == us || SYM_OVERLAP(m, us))
                                    m->def = use;
                    }
                    break;
                }
                }
            }
            d = use->u.instr.dst;
            if (d && IS_SYMREF(d) && d->u.reg.sym->def) {
                TUPLE* u = TupFindUseSym(use, d->u.reg.sym, &leaf);
                if (u)
                    use = GoptFindTreeTop(u);
            }
            for (l = GoptExpressionOptimizeList; l; l = l->next)
                if (l->data == use)
                    break;
            if (!l)
                GOPT_LIST_PUSH(GoptExpressionOptimizeList, use);
        }
        exprs = deferred;
    }

    // re-optimise the changed expressions
    for (;;) {
        TUPLE* l;
        GOPT_LIST_POP(GoptExpressionOptimizeList, t, TUPLE*);
        if (!t)
            break;
        t = OptInstrExpr(t);                                // inlined by LTCG
        for (l = t->u.instr.src; l; l = l->u.h.next)
            if (IS_SYMREF(l) && l->u.reg.sym->def)
                GoptCheckTooCheapCseTree(l->u.reg.sym->def);
        GoptCheckTooCheapCse(t);
        if (t->u.h.kind == TK_BRANCH) {
            TUPLE* cmp = t->u.instr.src->u.h.next->u.reg.sym->def;
            TUPLE* x;
            for (x = cmp; x; x = x->u.ins.prev)
                if (x->u.h.kind == TK_BLOCK)
                    break;
            GoptConstantFold(cmp, x ? x->u.ins.x20.bb : 0, func);
        }
    }
    // the parameter copies made in pass 1
    for (;;) {
        GOPT_LIST_POP(newDefs, t, TUPLE*);
        if (!t)
            break;
        GoptRemove(t);
    }
    for (t = ((BLOCK*)func->fg->g.first)->first; t; t = t->u.h.next) {
        if (t->u.h.iflags & 1)
            t->u.ins.x24.bb = 0;
        if ((u8)(TUP_GMARK(t) - 10) < 2)
            TUP_GMARK(t) = 0;
    }
    GoptListTermInl();
}

NOINL
// 10b4f6e0  regs: all stack
// May def's value expression be moved to use (s = the temp)? Both trees are summarized into OPSIDEEFFECT tuples;
// the def's tree must be movable across the use's tree and the instructions between def and use.
u8 __fastcall GoptSingleUseCopyPropLegal(TUPLE* def, TUPLE* use, SYM* s)
{
    u8 hasCall = 0;
    u8 ok;
    TUPLE* se;
    TUPLE* e;

    if (use->u.h.kind == TK_QUESTION)
        return 0;
    se = GoptSummarizeExpressionInl(def, 0, def->u.ins.x24.bb == use->u.ins.x24.bb, &hasCall);
    if (!se)
        return 0;
    e = GoptSummarizeExpression(GoptFindTreeTop(use), 1, 1, &hasCall);
    if (!e) {
        TupFree(se);
        return 0;
    }
    TupRemoveSrc(e, TupFindSrcSym(e, s));
    ok = 0;
    if (ItfMovableInRange(e, e, se)
        && (def->u.h.next == use || ItfMovableInRange(def->u.h.next, use->u.ins.prev, se)))
        ok = 1;
    TupFree(e);
    TupFree(se);
    if (Wvm_flag) {
        TUPLE* leaf = TupFindSrcSym(use, s);
        if (!GoptWvmCanCopyProp(use, def) || !GoptWvmCanCopyPropValue(leaf->u.reg.sym, s, def->u.instr.src)
            || !GoptWvmCanCopyPropInto(def->u.instr.src, use))
            ok = 0;
    }
    return ok;
}

INL
/* ================= part 4 ================= */

/* ======== GoptSetInstrBlock .. GoptChangeSDSUtoSDMU ======== */

#define TKB(t) (1 << (t)->u.h.kind)

// 10b4fa00  SduWalkTree2 callback: give every instruction of the tree the block in GoptInstrBlock
u8 __fastcall GoptSetInstrBlock(TUPLE* t, int* unused)
{
    t->u.ins.x24.bb = GoptInstrBlock;
    return 0;
}

// 10b4fa10  SduWalkTree2 callback: multi-def temps used by the tree can't be made single-def single-use
u8 __fastcall GoptSetTempvarCANT_MAKE_SDSU(TUPLE* t, int* unused)
{
    TUPLE* l;
    for (l = t->u.instr.src; l; l = l->u.h.next) {
        if (TKB(l) & TK_SYMREF_MASK) {
            SYM* s = l->u.reg.sym;
            if (s->kind == SK_TMP && s->def == 0) {
                SYM* m;
                for (m = s->base; m; m = m->equivNext)
                    m->fl7 |= 4;
            }
        }
    }
    return 0;
}

// 10b4fa60  regs: a eax, b stack
int __fastcall GoptCCKilledInRange(TUPLE* a, TUPLE* b)
{
    return TupFindNextInstrBB(a) != b;
}

// 10b4fa90  regs: a eax, b edx
int __fastcall GoptSideEffectsInRange(TUPLE* a, TUPLE* b)
{
    TUPLE* t;
    for (t = a->u.h.next; t != b->u.ins.prev->u.h.next; t = t->u.h.next)
        if (TUP_IS_INSTR(t))
            return 1;
    return 0;
}

// 10b4fab0  regs: f stack
void __fastcall GoptRebuildSdsu(FUNC* f)
{
    FGRAPH* fg = f->fg;
    BLOCK* first;
    BLOCK* last;
    BLOCK* b;
    SBV* v;
    GoptIgnoreIncrements = 0;
    GdfUserNonEquivBaseSyms = GdfCalcUserNonEquivBaseSyms(8);
    GdfWvmRestoreSdsu(f);
    first = (BLOCK*)fg->g.first;
    last = (BLOCK*)fg->g.last;
    for (b = last; b != (BLOCK*)first->n.prev; b = (BLOCK*)b->n.prev)
        GdfCalcGenKillForLiveDead(b);
    GdfCalcLiveDead(first, last);
    GdfBuildSdsu(f, (BLOCK*)fg->g.first, (BLOCK*)fg->g.last);
    v = GdfUserNonEquivBaseSyms;
    if (v)
        SbvFreeHInl(v);
    GoptInSdsuForm = 1;
}

// 10b4fb50  regs: t stack. t is `dst = src` of temps; fold it into src's single def: def's dst becomes t's dst
u8 __fastcall GoptLocalReverseCopyPropagation(TUPLE* t)
{
    TUPLE* src = t->u.instr.src;
    TUPLE* dst;
    SYM* ds;
    SYM* ss;
    TUPLE* def;
    if (src->u.h.kind == TK_REG) {
        dst = t->u.instr.dst;
        if (TKB(dst) & TK_SYMREF_MASK) {
            ds = dst->u.reg.sym;
            if (ds->hsh || ds->def) {
                ss = src->u.reg.sym;
                def = ss->def;
                if (def) {
                    if (!ds->def && def != TupFindPrevInstrBB(t))
                        return 0;
                    if (TyCompatible(t->u.h.type, def->u.h.type) && def->u.h.kind == TK_INSTR) {
                        TUPLE* dd = def->u.instr.dst;
                        SYM* s2 = dd->u.reg.sym;
                        if ((dd->u.h.kind != TK_REG || s2 == dd->u.reg.reg) && ss == s2 && s2->base == s2) {
                            TUPLE* nl = TupReplaceDst(def, dd, dst);
                            SYM* ns = nl->u.reg.sym;
                            if (ns->def) {
                                if (ns->base->equivNext == 0)
                                    ns->def = def;
                                else
                                    SymSetSyDef(ns, def);
                            }
                            TupChangeLeafType(nl, def->u.h.type);
                            GoptRemove(t);
                            GoptSymFree(s2);
                            return 1;
                        }
                    }
                }
            }
        }
    }
    return 0;
}

// 10b4fc30  regs: t stack. t is `tmp = src`, tmp single-def used by the next instruction: substitute src there
u8 __fastcall GoptLocalForwardCopyPropagation(TUPLE* t)
{
    TUPLE* src = t->u.instr.src;
    TUPLE* dst = t->u.instr.dst;
    TUPLE* leaf;
    TUPLE* use;
    SYM* ls;
    if ((TKB(dst) & TK_SYMREF_MASK) && dst->u.reg.sym->def) {
        use = TupFindUseSym(t, dst->u.reg.sym, &leaf);
        if (use == TupFindNextInstrBB(t) && TyCompatible(t->u.h.type, leaf->u.h.type)
            && use->u.h.opcode != OPSIDEEFFECT) {
            ls = leaf->u.reg.sym;
            if ((leaf->u.h.kind != TK_REG || ls == leaf->u.reg.reg) && dst->u.reg.sym == ls && ls->base == ls
                && (!(leaf->u.leaf.lflags & 0x20) || src->u.h.kind == TK_REG)
                && (!Wvm_flag || (GoptWvmCanCopyProp(use, t) && GoptWvmCanCopyPropValue(ls, dst->u.reg.sym, src)
                                  && GoptWvmCanCopyPropInto(src, use)))) {
                TY ty = leaf->u.h.type;
                TUPLE* nl = TupReplaceSrc(use, leaf, src);
                if (nl->u.h.type != ty)
                    TupChangeLeafType(nl, ty);
                GoptRemove(t);
                GoptSymFree(ls);
                return 1;
            }
        }
    }
    return 0;
}

// 10b4fd70  regs: f eax
void __fastcall GoptLocalCopyPropagation(FUNC* f)
{
    FGRAPH* fg = f->fg;
    TUPLE* end = ((BLOCK*)fg->g.last)->end;
    TUPLE* t;
    TUPLE* next;
    for (t = ((BLOCK*)fg->g.first)->first->u.h.next; t != end; t = next) {
        next = t->u.h.next;
        if (t->u.h.opcode == OPLOAD) {
            TUPLE* l;
            TUPLE* s;
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (TKB(l) & TK_VOLMASK) {
                    if (l->u.leaf.lflags & 0x40)
                        goto vol;
                } else if (TUP_IS_INSTR(l)) {
                    TUPLE* m;
                    if (TupHasVolatileSrc(l))
                        goto vol;
                    for (m = l->u.instr.dst; m; m = m->u.h.next)
                        if (TupHasVolatile(m))
                            goto vol;
                }
            }
            t->u.h.opcode = OPASSIGN;
            goto check;
        vol:
            t->u.h.opcode = OPVOLATILEASSIGN;
        check:
            s = t->u.instr.src;
            if (s->u.h.kind == TK_ICONST || ((TKB(s) & TK_VOLMASK) && (s->u.leaf.lflags & 0x40)))
                continue;
        } else if (t->u.h.opcode == OPPAREN && (TKB(t->u.instr.dst) & TK_SYMREF_MASK)
                   && t->u.instr.dst->u.reg.sym->def && (TKB(t->u.instr.src) & TK_SYMREF_MASK)
                   && t->u.instr.src->u.reg.sym->hsh) {
            t->u.h.opcode = OPASSIGN;
        }
        if (t->u.h.opcode == OPASSIGN && !GoptLocalForwardCopyPropagation(t))
            GoptLocalReverseCopyPropagation(t);
    }
}

// 10b4fea0  regs: b eax, f edi
void __fastcall GoptOptimizeBlock(BLOCK* b, FUNC* f)
{
    GREDGE* e;
    TUPLE* end;
    TUPLE* t;
    u8 sawInstr;
    if (b->n.flags & 0x2000000)
        return;
    e = b->n.preds;
    if (e && !(b->n.flags & 0x100000)) {
        SbvCopy(((BLOCK*)e->src)->availOut, b->availIn);
        for (e = e->next_pred; e; e = e->next_pred)
            SbvAnd(((BLOCK*)e->src)->availOut, b->availIn);
    }
    {
        SBV* out = b->availOut;
        SBV* in = b->availIn;
        GoptAvail = out;
        SbvCopy(in, out);
    }
    end = b->end;
    sawInstr = 0;
    for (t = b->first->u.h.next; t != end; t = GoptNext) {
        GoptNext = t->u.h.next;
        if (TUP_IS_INSTR(t)) {
            if (t->u.ins.line) {
                _ReadWriteBarrier();
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            if (t->u.h.kind == TK_INSTR)
                sawInstr = 1;
            GoptOptimizeInstr(t, b, f);
            if (b->n.flags & 0x2000000)
                goto altered;
        }
    }
    if (GoptDoConstantCompare)
        GoptConstantFoldCompareBlk(b, f, 1);
    if (GoptHasConstantReturnValues)
        GoptConstantReturnBlk(b, f);
    if (!sawInstr)
        return;
    for (t = b->first->u.h.next; t; t = t->u.h.next) {
        if (t->u.h.kind == TK_INSTR)
            return;
        if (t->u.h.kind == TK_BLOCK)
            break;
    }
altered:
    GoptFlowAltered = 1;
}

// 10b4ffb0  regs: t ecx, b ebx, f eax
void __fastcall GoptOptimizeInstr(TUPLE* t, BLOCK* b, FUNC* f)
{
    if (GoptDoCSE || (GoptDoRCE && t->u.h.opcode == OPCMP)) {
        t = GoptCommonSubExpression(t, b, f);
        if (!t)
            return;
        GoptRehashValue(t);
    }
    if (!GoptCopyPropagation(t) && !(GoptTupRehash && GoptTupRehash->data == t)) {
        if (t->u.h.opcode == OPCMP) {
            t = GoptConstantFold(t, b, f);
            if (!t)
                return;
            GoptRehashLexicalHelper(t, 0, 0, 0, 1);
            if (!GoptDoCSE && !LoptInGlobLoopOpt) {
                GoptRangeCmpFold(t, f);
                GoptUpdateAvail(t);
                return;
            }
        } else if (t->u.h.opcode == OPSWITCH) {
            t = GoptConstantFold(t, b, f);
            if (!t)
                return;
            GoptRehashLexicalHelper(t, 0, 0, 0, 1);
            GoptUpdateAvail(t);
            return;
        }
    } else {
        if (GoptTupRehash && GoptTupRehash->data == t) {
            GOPTLIST* n = GoptTupRehash;
            GOPTLIST* nx = n->next;
            n->next = GoptListNextAvail;
            GoptListNextAvail = n;
            GoptTupRehash = nx;
        }
        t = GoptConstantFold(t, b, f);
        if (!t)
            return;
        GoptRehashLexicalHelper(t, 0, GoptDoRehashEditAssigns, 0, 1);
        if (GoptDoCSE || (GoptDoRCE && t->u.h.opcode == OPCMP)) {
            t = GoptCommonSubExpression(t, b, f);
            if (!t)
                return;
        }
    }
    GoptUpdateAvail(t);
}

// 10b50110  regs: first ecx, last eax, f stack
void __fastcall GoptOptimizeExpressionRange(TUPLE* first, TUPLE* last, FUNC* f)
{
    TUPLE* end = last->u.h.next;
    TUPLE* t;
    TUPLE* next;
    for (t = first; t != end; t = next) {
        next = t->u.h.next;
        if (t->u.ins.line != 0) {
            LineNumber = t->u.ins.line + f->baseLine;
            LineOffset = t->u.ins.line;
        }
        if (TUP_IS_INSTR(t) && TUP_GMARK(t) != 2)
            OptInstrExpr(t);
    }
    end = last->u.h.next;
    for (t = first; t != end; t = next) {
        next = t->u.h.next;
        if (t->u.h.opcode == OPASSIGN && (TKB(t->u.instr.dst) & TK_SYMREF_MASK) && t->u.instr.dst->u.reg.sym->def
            && !GoptLocalForwardCopyPropagation(t))
            GoptLocalReverseCopyPropagation(t);
    }
}

// 10b501b0  regs: loop ecx, f edx. When the loop has later siblings, the avail sets it leaves behind may shrink;
// then refresh avail over the blocks from here to the last sibling.
void __fastcall GoptOptimizeLoop(LOOP* loop, FUNC* f)
{
    LOOP* sib = loop->next;
    SBV* before = 0;
    SBV* lastOut = 0;
    if (sib) {
        before = GoptCountLoopAvailOut(loop);
        lastOut = SbvCreateFrom(LoptGetLastBlock(loop)->availOut);
    }
    GoptOptimizeLoopHelper(loop, f);
    if (sib) {
        SBV* after = GoptCountLoopAvailOut(loop);
        int changed;
        SbvMinus(after, before);
        changed = before->head != 0;
        if (!changed) {
            SbvMinus(LoptGetLastBlock(loop)->availOut, lastOut);
            changed = lastOut->head != 0;
        }
        if (after)
            SbvFreeHInl(after);
        SbvFreeHInl(before);
        if (lastOut)
            SbvFreeHInl(lastOut);
        if (changed) {
            BLOCK* from = loop->bottom ? loop->bottom : (BLOCK*)loop->tail->n.next;
            BLOCK* to;
            LOOP* l = sib;
            while (l->next)
                l = l->next;
            to = l->bottom ? l->bottom : l->tail;
            if (from->number <= to->number)
                GdfUpdateRangeAvail(from, to);
        }
    }
}

// 10b50300  regs: loop stack. Union of the loop's exit blocks' avail-out sets (a new kind-8 SBV)
SBV* __fastcall GoptCountLoopAvailOut(LOOP* loop)
{
    SBV* v = SbvCreateInl(8);
    LOOPEXIT* e;
    for (e = loop->exits; e; e = e->next)
        SbvOr(e->block->availOut, v);
    return v;
}

// 10b50360  regs: loop edi, f ebx
void __fastcall GoptOptimizeLoopHelper(LOOP* loop, FUNC* f)
{
    LOOP* c;
    BLOCK* b;
    BLOCK* pad;
    for (c = loop->child; c; c = c->next)
        GoptOptimizeLoop(c, f);
    if (!(loop->flags & 1))
        GoptCheckLoop(f, loop);
    if (loop->flags & 5)
        return;
    if (loop->tail->number - loop->head->number + 1 <= GoptLoopOptimizeThreshold) {
        LoptSimpleCopyPropagate(loop);
        GdfRemoveDeadStores(loop->head, LoptGetLastBlock(loop));
        GoptIgnoreIncrements = 0;
    }
    GdfCalcLoopAvail(loop);
    pad = (BLOCK*)loop->head->n.prev;
    GoptLoopLiveIn = pad->gSet30;
    GoptLoopDeadIn = pad->gDead3c;
    GoptCalcLoopLiveOut(loop, GoptLoopLiveOut);
    SbvFreeList(GoptLoopAltered);
    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
        SbvOr(b->liveOut, GoptLoopAltered);
    SbvFreeList(GoptLoopHoisted);
    GoptLoopLandingPadAvailOut = loop->pad->availOut;
    if (loop->bottom)
        GoptLoopSinkPadAvailOut = loop->bottom->availOut;
    else
        GoptLoopSinkPadAvailOut = 0;
    GoptLandingPad = loop->pad->end;
    GoptDoICM = 1;
    pad = (BLOCK*)loop->tail->n.next;
    for (b = loop->head; b != pad; b = (BLOCK*)b->n.next)
        if (!(b->n.flags & 0x2000000))
            GoptCodeMotionBlock(b, loop, f);
    GoptDoICM = 0;
    if (loop->tail->number - loop->head->number + 1 <= GoptLoopOptimizeThreshold)
        LoptOptimizeLoop(loop, f);
}

// 10b504c0  regs: b eax, loop and f on the stack
void __fastcall GoptCodeMotionBlock(BLOCK* b, LOOP* loop, FUNC* f)
{
    GREDGE* e = b->n.preds;
    TUPLE* end;
    TUPLE* t;
    u8 dom;
    u8 sawInstr;
    if (loop->head == b) {
        // the header: meet only over predecessors inside the loop (the original reads e->next_pred after the
        // first loop even when it ran off the end)
        for (; e; e = e->next_pred) {
            if (b->loop == ((BLOCK*)e->src)->loop) {
                SbvCopy(((BLOCK*)e->src)->icmAvailOut, b->icmAvailIn);
                break;
            }
        }
        for (e = e->next_pred; e; e = e->next_pred)
            if (b->loop == ((BLOCK*)e->src)->loop)
                SbvAnd(((BLOCK*)e->src)->icmAvailOut, b->icmAvailIn);
    } else if (e && !(b->n.flags & 0x100000)) {
        SbvCopy(((BLOCK*)e->src)->icmAvailOut, b->icmAvailIn);
        for (e = e->next_pred; e; e = e->next_pred)
            SbvAnd(((BLOCK*)e->src)->icmAvailOut, b->icmAvailIn);
    }
    GoptAvail = b->icmAvailOut;
    SbvCopy(b->icmAvailIn, b->icmAvailOut);
    dom = LoptBlockDominatesAllExits(b, loop);
    end = b->end;
    sawInstr = 0;
    for (t = b->first->u.h.next; t != end; t = GoptNext) {
        GoptNext = t->u.h.next;
        if (TUP_IS_INSTR(t)) {
            TUPLE* r;
            if (t->u.ins.line) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            if (t->u.h.kind == TK_INSTR)
                sawInstr = 1;
            r = GoptInvariantCodeMotion(t, loop, dom);
            if (r)
                GoptUpdateAvail(r);
        }
    }
    if (sawInstr) {
        for (t = b->first->u.h.next; t; t = t->u.h.next) {
            if (t->u.h.kind == TK_INSTR)
                return;
            if (t->u.h.kind == TK_BLOCK)
                break;
        }
        GoptFlowAltered = 1;
    }
}

/* HshGetKey (hash.obj 0x10b5f9b0) as LTCG inlined it into GoptRehashMemRefs's second loop, with HshGetLeafVal's
 * switch inlined too: (ty size + opcode + the value of each operand in HshSrcArray) mod 101. */
__forceinline static unsigned HshGetKeyInl(u32 opcode, TY ty)
{
    unsigned key = (ty & 0xfff) + opcode;
    TUPLE* l;
    int i = 0;
    for (l = HshSrcArray[0]; l; l = HshSrcArray[++i]) {
        unsigned v;
        switch (l->u.h.kind) {
        case TK_REG: case TK_SYM: case TK_DATAADDR: case TK_EA: case TK_INDIR:
            v = l->u.reg.sym->key;      // TMEM.hshVar is at the same offset
            break;
        case TK_CODEADDR:
            v = l->u.sym.u.ssr->key;
            break;
        case TK_ICONST:
            v = (u8)l->u.icon.value;
            break;
        case TK_FCONST: case TK_SYMSET:
            v = l->u.set.value;
            break;
        default:
            __assume(0);
        }
        key += v;
    }
    return key % 101;
}

/* Value-number one memory reference: the hash var of `[base + disp]` (OPBASED of the base leaf and the
 * displacement), stored in the INDIR leaf; a new one goes on the base symbol's kill list. */
__forceinline static void GoptRehashMemRef(TUPLE* l, int inl)
{
    TY ty = l->u.h.type;
    TUPLE* c = TupMakeIntConst(0x1004, l->u.mem.pas);
    unsigned key;
    HSH* h;
    SYM* v;
    HSHKILL* k;
    HshMakeSrcList(2, l->u.mem.base, c);
    key = inl ? HshGetKeyInl(OPBASED, ty) : HshGetKey(OPBASED, ty);
    h = HshFindEntry(key, OPBASED, ty);
    if (!h)
        h = HshInsertEntry(key, OPBASED, ty);
    v = h->var;
    if (!(c->u.leaf.lflags & 0x10))
        TupFree(c);
    if (l->u.mem.hshVar != v) {
        SYM* bs;
        l->u.mem.hshVar = v;
        bs = l->u.mem.base->u.reg.sym;
        for (k = bs->kills; k; k = k->next)
            if (k->killed == v)
                return;
        HshInsertKill(v, bs);
    }
}

// 10b50630  regs: t stack
/* TupMakeIntConst open-coded the way the original inlined it (TupAlloc + opcode/type/value stores). */
__forceinline static TUPLE* GrIConst(TY ty, int val)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = ty;
    c->u.icon.value = val;
    return c;
}

__forceinline static void GrMemRef(TUPLE* l, int inl)
{
    TY ty = l->u.h.type;
    TUPLE* c = GrIConst(0x1004, l->u.mem.pas);
    unsigned key;
    HSH* h;
    SYM* v;
    HSHKILL* k;
    HshMakeSrcList(2, l->u.mem.base, c);
    key = inl ? HshGetKeyInl(OPBASED, ty) : HshGetKey(OPBASED, ty);
    h = HshFindEntry(key, OPBASED, ty);
    if (!h)
        h = HshInsertEntry(key, OPBASED, ty);
    v = h->var;
    if (!(c->u.leaf.lflags & 0x10))
        TupFree(c);
    if (l->u.mem.hshVar != v) {
        SYM* bs;
        l->u.mem.hshVar = v;
        bs = l->u.mem.base->u.reg.sym;
        for (k = bs->kills; k; k = k->next)
            if (k->killed == v)
                return;
        HshInsertKill(v, bs);
    }
}

void __fastcall GoptRehashMemRefs(TUPLE* t)
{
    TUPLE* l;
    for (l = t->u.instr.src; l; l = l->u.h.next)
        if (TKB(l) & TK_MEMREF_MASK)
            GrMemRef(l, 0);
    for (l = t->u.instr.dst; l; l = l->u.h.next)
        if (TKB(l) & TK_MEMREF_MASK)
            GrMemRef(l, 1);
}

// 10b50900  regs: t eax, the flags on the stack. Re-enter t's value in the hash table after t changed.
void __fastcall GoptRehashLexicalHelper(TUPLE* t, u8 sdsuDst, u8 dstFlag, u8 renameAssign, u8 killOld)
{
    TUPLE* leaf = 0;
    TUPLE* dst;
    GoptRehashMemRefs(t);
    switch (t->u.h.kind) {
    case TK_INTRINSIC:
        if (((Intrin_attrs[t->u.intrin.intrin].flags & 0x20) || MscCanCSEIntrin(t->u.intrin.intrin, t))
            && MscWantToCSEIntrin(t) && t->u.instr.dst && !TupQuerySideEffectDst(t->u.instr.dst))
            GoptRehashDst(HshEnterArgList(t), t, t->u.h.type, dstFlag);
        // fall through
    case TK_MBINSTR:
    case TK_CALL:
    case TK_TUPLIST:
        dst = t->u.instr.dst;
        if (dst && (TKB(dst) & TK_SYMREF_MASK) && dst->u.reg.sym->def) {
            TupFindUseSym(t, dst->u.reg.sym, &leaf);
            if (leaf->u.leaf.lflags & 0x20)
                TupChangeSDSUtoSDMU(t);
        }
        break;
    case TK_INSTR: {
        u32 op = t->u.h.opcode;
        if (op == OPARG)
            break;
        if (op == OPASSIGN) {
            dst = t->u.instr.dst;
            if (renameAssign && (TKB(dst) & TK_SYMREF_MASK) && dst->u.reg.sym->def) {
                TUPLE* use = TupFindUseSym(t, dst->u.reg.sym, &leaf);
                TUPLE* h = TupMakeHshSym(OPHASH, t->u.h.type, HshOperand(t->u.instr.src), 0);
                SYM* old = t->u.instr.dst->u.reg.sym;
                TY ty;
                TUPLE* nl;
                TupReplaceDst(t, t->u.instr.dst, h);
                ty = leaf->u.h.type;
                nl = TupReplaceSrc(use, leaf, h);
                TupChangeLeafType(nl, ty);
                GoptSymFree(old->base);
                HshEnterAssign(t, 1);
                HshUpdateKillLists(nl->u.reg.sym);
                return;
            }
            HshEnterAssign(t, 1);
            return;
        }
        if (TupQuerySideEffectHelper(t, 1))
            break;
        if (op == OPCMP) {
            TUPLE* use;
            TUPLE* src = t->u.instr.src;
            TUPLE *s1, *s2, *u1, *u2;
            u32 uop;
            TY uty;
            if (t->u.ins.x24.hashVar) {
                u8 cc = GoptGetCondCode(t);
                t->u.ins.x24.hashVar = HshEnter(HshGetAssertionOpcode(cc), t->u.h.type, src, src->u.h.next);
                return;
            }
            use = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &leaf);
            if (TupQuerySideEffectHelper(use, 1))
                break;
            use->u.ins.x24.hashVar = HshEnter(HshGetAssertionOpcode(use->u.q.cc), t->u.h.type, src, src->u.h.next);
            uop = use->u.h.opcode;
            uty = use->u.h.type;
            s1 = HshOperand(t->u.instr.src);
            s2 = HshOperand(t->u.instr.src->u.h.next);
            u1 = HshOperand(use->u.instr.src);
            u2 = HshOperand(use->u.instr.src->u.h.next);
            GoptRehashDst(HshEnterSrcList(uop, uty, 6, s1, s2, u1, u2, TupMakeIntConst(0x1004, use->u.q.cc),
                                          TupMakeIntConst(0x1004, t->u.h.type)),
                          use, uty, dstFlag);
            return;
        } else {
            TUPLE* src;
            TUPLE* a;
            SYM* old;
            TY ty;
            dst = t->u.instr.dst;
            if ((TKB(dst) & TK_SYMREF_MASK) && dst->u.reg.sym->def && !sdsuDst)
                break;
            if (t->u.h.opcode == OPSUB && TY_CLASS(dst->u.h.type) == TYC_INT
                && t->u.instr.src->u.h.kind == TK_ICONST) {
                TUPLE* c = t->u.instr.src;
                c->u.icon.value = -c->u.icon.value;
                GoptConvertConstant(t->u.h.type, t->u.instr.src);
                op = OPADD;
                t->u.h.opcode = OPADD;
            }
            src = t->u.instr.src;
            ty = dst->u.h.type;
            a = HshOperand(src);
            old = t->u.instr.dst->u.reg.sym;
            GoptRehashDst(HshEnter(op, ty, a, a ? HshOperand(src->u.h.next) : 0), t, ty, dstFlag);
            if (killOld && t->u.instr.dst->u.reg.sym != old && old->killVector)
                GoptKillExpr(old, 0);
        }
        break;
    }
    default:
        break;
    }
}

// 10b50cd0  regs: stack. Make t compute into hash var v: t's dst becomes v, and `dst = v` follows t.
void __fastcall GoptRehashDst(SYM* v, TUPLE* t, u16 ty, u8 merge)
{
    TUPLE* dst = t->u.instr.dst;
    TUPLE* nl;
    TUPLE* where;
    TUPLE* wsrc;
    TUPLE* a;
    TUPLE *ad, *as;
    SYM* hv;
    HshUpdateKillLists(v);
    if (dst->u.reg.sym == v)
        return;
    nl = TupAlloc(TK_SYM);
    nl->u.h.type = ty;
    nl->u.h.opcode = OPLOCAL;
    nl->u.sym.u.sym = v;
    if (dst->u.reg.sym->fl6 & 0x40) {
        nl->u.h.iflags |= 0x80;
        v->fl6 |= 0x40;
    }
    if ((TKB(dst) & TK_SYMREF_MASK) && dst->u.reg.sym->def) {
        // a single-def temp: rename it to v in its one use
        SYM* base = dst->u.reg.sym->base;
        TUPLE* leaf;
        TUPLE* use = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &leaf);
        TY lty;
        TupReplaceDst(t, dst, nl);
        lty = leaf->u.h.type;
        TupChangeLeafType(TupReplaceSrc(use, leaf, nl), lty);
        if (!base->kills && !base->killVector)
            SymFree(base);
        return;
    }
    hv = nl->u.sym.u.sym;
    if ((dst->u.reg.sym->gflags & 2) && !(hv->gflags & 2) && LoptInductionVariable
        && !SbvTestBit(LoptInductionVariable, hv->key)) {
        hv->gflags |= 2;
        SbvSetBit(hv->key, LoptRegionConstant);
    } else if (LoptRegionConstant && LoptIsRegionConstant(dst) && !SbvTestBit(LoptInductionVariable, hv->key)) {
        hv->gflags |= 2;
        SbvSetBit(hv->key, LoptRegionConstant);
    }
    wsrc = nl;
    where = t;
    if (merge) {
        TUPLE* n = t->u.h.next;
        if (n->u.h.opcode == OPASSIGN && (TKB(n->u.instr.dst) & TK_SYMREF_MASK)
            && !TupCmpLeafs(dst, n->u.instr.src) && !TupQuerySideEffectDst(n->u.instr.dst)) {
            TupReplaceSrc(n, n->u.instr.src, nl);
            HshEnterAssign(n, 1);
            wsrc = n->u.instr.dst;
            where = n;
        }
    }
    a = TupMakeUnary(OPASSIGN, ty, dst, wsrc, TupInsertAfter, where);
    TupReplaceDst(t, dst, nl);
    HshEnterAssign(a, 1);
    GoptNext = t->u.h.next;
    ad = a->u.instr.dst;
    as = a->u.instr.src;
    if ((TKB(ad) & TK_SYMREF_MASK) && ad->u.reg.sym->kind == SK_TMP && !ad->u.reg.sym->def
        && (TKB(as) & TK_SYMREF_MASK) && as->u.reg.sym->kind == SK_TMP && !as->u.reg.sym->def
        && (ad->u.reg.sym->base->fl7 & 4))
        as->u.reg.sym->base->fl7 |= 4;
    if (t->u.h.opcode - OPEQ <= 5)
        TUP_GMARK(a) = 1;
    if ((TKB(ad) & TK_SYMREF_MASK) && ad->u.reg.sym->hsh && ad->u.reg.sym->killVector
        && SbvTestBit(ad->u.reg.sym->killVector, v->key) && TupFindSrcSym(t, ad->u.reg.sym))
        TUP_GMARK(a) = 0xe;
}

/* Copy `nv = old` after `where` when nv is not available yet (GoptRehashExpr, GoptRehashValue). */
__forceinline static void GoptRehashCopy(u32 op, TY ty, SYM* old, SYM* nv, TUPLE* where)
{
    TUPLE* s = TupMakeSym(OPLOCAL, ty, old);
    TUPLE* n = TupMakeUnary(OPASSIGN, ty, TupMakeSym(OPLOCAL, ty, nv), s, TupInsertAfter, where);
    GoptNext = n;
    if (TupIsOpcodeAssertion(op))
        TUP_GMARK(n) = 1;
    n->u.h.iflags |= 0x20;
    HshEnterAssign(n, 0);
}

// 10b50f60  regs: stack. leaf (a source of t, value h) was just assigned: values computed from what leaf was
// copied from are also available under leaf
void __fastcall GoptRehashExpr(TUPLE* t, HSH* h, TUPLE* leaf, TUPLE* a, TUPLE* b)
{
    HSHKILL* k;
    for (k = leaf->u.reg.sym->kills; k; k = k->next) {
        SYM* v = k->killed;
        HSH* hs;
        TUPLE* x;
        TUPLE* y;
        TUPLE* srcs;
        SYM* nv;
        if ((v->gflags >> 8) & 1)
            continue;
        hs = v->hsh;
        if (!hs || hs->opcode != OPASSIGN || v->def || !SbvTestBit(GoptAvail, v->key))
            continue;
        if (TupCmpLeafs(leaf, hs->srcs->u.h.next) || !TupCmpLeafs(hs->srcs, hs->srcs->u.h.next))
            continue;
        if (t->u.h.opcode == OPCONVERT && hs->srcs->u.h.next->u.h.type != leaf->u.h.type)
            continue;
        srcs = hs->srcs;
        y = leaf == b ? srcs : b;
        x = leaf == a ? srcs : a;
        nv = HshEnter(h->opcode, h->ty, x, y);
        HshUpdateKillLists(nv);
        if (!GoptIsSymAvail(nv) && h->var != nv)
            GoptRehashCopy(h->opcode, h->ty, h->var, nv, t);
    }
}

// 10b510c0  regs: t stack
void __fastcall GoptRehashValue(TUPLE* t)
{
    unsigned cls;
    TUPLE* dst;
    if (t->u.h.iflags & 0x20)
        return;
    cls = t->u.h.type >> 12;
    if (cls == TYC_FLOAT) {
        u8 fp = ~(CurFunc->pragstat >> 7);
        if (!(fp & 1))
            return;
        if (Module->arch != 3 && (Module->arch != 2 || TY_SIZE(t->u.h.type) != 4))
            return;
    }
    if (cls == TYC_BLOCK || cls == TYC_BLOCK7)
        return;
    dst = t->u.instr.dst;
    if (t->u.h.opcode == OPASSIGN) {
        TUPLE* src;
        HSHKILL* k;
        if (!(TKB(dst) & TK_SYMREF_MASK) || dst->u.reg.sym->def)
            return;
        src = t->u.instr.src;
        if (!(TKB(src) & TK_SYMREF_MASK))
            return;
        // dst = src: every value computed from src is also available computed from dst
        for (k = src->u.reg.sym->kills; k; k = k->next) {
            SYM* v = k->killed;
            HSH* hs;
            TUPLE* x;
            TUPLE* y;
            u8 sub;
            SYM* nv;
            u32 op;
            if (((u8*)&v->gflags)[1] & 1)
                continue;
            hs = v->hsh;
            if (!hs)
                continue;
            op = hs->opcode;
            if (op == OPASSIGN || op == OPBASED || op == OPHASH || !GoptIsSymAvail(v))
                continue;
            x = hs->srcs;
            y = x->u.h.next;
            sub = 0;
            if (!TupCmpLeafs(x, src)) {
                x = dst;
                sub = 1;
            }
            if (y && !TupCmpLeafs(y, src))
                y = dst;
            else if (!sub)
                continue;
            nv = HshEnter(op, hs->ty, x, y);
            HshUpdateKillLists(nv);
            if (!GoptIsSymAvail(nv) && v != nv)
                GoptRehashCopy(op, hs->ty, v, nv, t);
        }
    } else if (dst && (TKB(dst) & TK_SYMREF_MASK) && dst->u.reg.sym->hsh && t->u.h.opcode != OPINTRINSIC) {
        HSH* hs = dst->u.reg.sym->hsh;
        TUPLE* src;
        if (hs->srcs->u.h.next == 0) {
            src = t->u.instr.src;
            if (TKB(src) & TK_SYMREF_MASK)
                GoptRehashExpr(t, hs, src, src, src->u.h.next);
            return;
        }
        if (hs->srcs->u.h.next->u.h.next)
            return;
        if (!TupCmpLeafs(t->u.instr.src, t->u.instr.src->u.h.next)) {
            src = t->u.instr.src;
            if (TKB(src) & TK_SYMREF_MASK)
                GoptRehashExpr(t, hs, src, src, src);
            return;
        }
        src = t->u.instr.src;
        if (TKB(src) & TK_SYMREF_MASK)
            GoptRehashExpr(t, hs, src, src, src->u.h.next);
        src = t->u.instr.src->u.h.next;
        if (TKB(src) & TK_SYMREF_MASK)
            GoptRehashExpr(t, hs, src, t->u.instr.src, t->u.instr.src->u.h.next);
    }
}

// 10b513a0  regs: t ecx, src eax. `[mem] = v` where v is the available value just loaded from [mem]
u8 __fastcall GoptIsRedundantStore(TUPLE* t, TUPLE* src)
{
    TUPLE* dst = t->u.instr.dst;
    if (dst->u.h.kind == TK_INDIR && (TKB(src) & TK_SYMREF_MASK)) {
        SYM* s = src->u.reg.sym;
        HSH* h = s->hsh;
        if (h && GoptIsSymAvail(s) && h->opcode == OPLOAD && !TupCmpLeafs(dst, h->srcs))
            return 1;
    }
    return 0;
}

// 10b51400  regs: s eax (LTCG folded avail = GoptAvail). 1 = the assertion s is known true, 2 = known false,
// 3 = unknown
/* Local copy of HshGetKey for this site: the assertion leaves are all symrefs, so the switch is the
 * dense TK_REG..TK_CODEADDR range and lowers to a direct dword jump table (as in the original). */
__forceinline static unsigned HshGetKeyDet(u32 opcode, TY ty)
{
    unsigned key = (ty & 0xfff) + opcode;
    TUPLE* l;
    int i = 0;
    for (l = HshSrcArray[0]; l; l = HshSrcArray[++i]) {
        unsigned v;
        switch (l->u.h.kind) {
        case TK_REG:      v = l->u.reg.sym->key; break;
        case TK_SYM:      v = l->u.reg.sym->key; break;
        case TK_DATAADDR: v = l->u.reg.sym->key; break;
        case TK_CODEADDR: v = l->u.reg.sym->key; break;
        default:          v = l->u.reg.sym->key; break;
        }
        key += v;
    }
    return key % 101;
}

int __fastcall GoptDetermineCondition(SBV* avail, SYM* s)
{
    HSH* h;
    TUPLE* a;
    TUPLE* b;
    TY ty;
    const u32* tab;
    u32 op;
    if (SbvTestBit(avail, s->key))
        return 1;
    h = s->hsh;
    a = h->srcs;
    b = a->u.h.next;
    ty = h->ty;
    tab = HshGetTrueAssertionOpcodeTable(h->opcode);
    for (op = *tab; op; op = *tab) {
        HSH* e;
        tab++;
        HshMakeSrcList(2, a, b);
        e = HshFindEntry(HshGetKeyDet(op, ty), op, ty);
        if (e && e->var && SbvTestBitCInl(avail, e->var->key))
            return 1;
    }
    tab = HshGetFalseAssertionOpcodeTable(h->opcode);
    for (op = *tab; op; op = *tab) {
        HSH* e;
        tab++;
        HshMakeSrcList(2, a, b);
        e = HshFindEntry(HshGetKey(op, ty), op, ty);
        if (e && e->var && SbvTestBit(avail, e->var->key))
            return 2;
    }
    return 3;
}

// 10b515e0  regs: t eax, b stack, f edi. Returns t, or 0 when t was removed.
TUPLE* __fastcall GoptCommonSubExpression(TUPLE* t, BLOCK* b, FUNC* f)
{
    u32 op;
    TUPLE* dst;
    int r;
    u8 taken;
    if ((t->u.h.type & 0xf000) == 0x5000 && !(~(CurFunc->pragstat >> 7) & 1))
        return t;
    op = t->u.h.opcode;
    if (op == OPASSIGN) {
        u16 cls;
        if (!GoptIsRedundantStore(t, t->u.instr.src) || TupQuerySideEffectHelper(t, 1))
            return t;
        cls = t->u.h.type >> 12;
        if ((cls == TYC_BLOCK || cls == TYC_BLOCK7) && (TKB(t->u.instr.dst) & TK_SYMREF_MASK)
            && t->u.instr.dst->u.reg.sym->kind == SK_TMP)
            return t;
        GoptRemove(t);
        return 0;
    }
    if (op != OPCMP) {
        if (op != OPQUESTION) {
            dst = t->u.instr.dst;
            if (!dst || !(TKB(dst) & TK_SYMREF_MASK) || !dst->u.reg.sym->hsh || !GoptIsSymAvail(dst->u.reg.sym)
                || GoptCantCse(t))
                return t;
            if (TUP_GMARK(t) == 3) {
                t->u.h.iflags |= 0x10;
                return t;
            }
            GoptRemove(t);
            return 0;
        }
        dst = t->u.instr.dst;
        if ((TKB(dst) & TK_SYMREF_MASK) && dst->u.reg.sym->hsh && GoptIsSymAvail(dst->u.reg.sym)) {
            if (GoptCantCse(t))
                return t;
            GoptRemove(t);
            return 0;
        }
    }
    if (!t->u.ins.x24.hashVar)
        return t;
    r = GoptDetermineCondition(GoptAvail, t->u.ins.x24.hashVar);
    if (--r == 0)
        taken = 1;
    else if (--r == 0)
        taken = 0;
    else
        return t;
    if (t->u.h.opcode == OPQUESTION)
        return GoptRemoveRedundantCmp(t->u.instr.src->u.reg.sym->def, t, 0, b, f, taken);
    {
        TUPLE* leaf;
        TUPLE* use = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &leaf);
        return GoptRemoveRedundantCmp(t, use, leaf, b, f, taken);
    }
}

// 10b517a0  regs: use ebx, b ecx, taken eax; cmp, leaf, f on the stack. The condition cmp feeds is known
// (taken): fold the branch or the ?: that uses it.
NOINL
TUPLE* __fastcall GoptRemoveRedundantCmp(TUPLE* cmp, TUPLE* use, TUPLE* leaf, BLOCK* b, FUNC* f, int taken)
{
    if (use->u.h.kind == TK_BRANCH) {
        TUPLE* n;
        BLOCK* to;
        if (PogoFlag)
            PogoTupCondToUncondBranch(use, taken);
        n = use->u.br.ccsetters;
        if (n->u.ccl.setter == cmp) {
            use->u.br.ccsetters = n->u.h.next;
        } else {
            TUPLE* p = n;
            for (n = n->u.h.next; n->u.ccl.setter != cmp; n = n->u.h.next)
                p = n;
            n = p->u.h.next;
            p->u.h.next = n->u.h.next;
        }
        TupFree(n);
        GoptRemove(cmp);
        if (taken) {
            to = (BLOCK*)b->n.next;
            use->u.h.opcode = OPGOTO;
            TupRemoveSrc(use, leaf);
            ((u8*)&use->u.h.type)[0] &= 0xf0;
        } else {
            TUPLE* lab = ((SSR_LABEL*)use->u.instr.src->u.sym.u.ssr)->tuple;
            to = lab->u.ins.x20.bb;
            if (!to) {
                TUPLE* x;
                for (x = lab->u.ins.prev; x && x->u.h.kind != TK_BLOCK; x = x->u.ins.prev)
                    ;
                to = x->u.ins.x20.bb;
            }
            if (GoptNext == use)
                GoptNext = use->u.h.next;
            GoptRemove(use);
        }
        GoptDeleteFlowArc(b, to, f, 0);
        return 0;
    } else {
        TUPLE* x = taken ? use->u.instr.src->u.h.next : use->u.instr.src->u.h.next->u.h.next;
        TUPLE* a = TupMakeUnary(OPASSIGN, use->u.h.type, use->u.instr.dst, x, TupInsertAfter, use);
        HshEnterAssign(a, 1);
        if (TKB(a->u.instr.dst) & TK_SYMREF_MASK) {
            SYM* s = a->u.instr.dst->u.reg.sym;
            if (s->def) {
                if (s->base->equivNext == 0)
                    s->def = a;
                else
                    SymSetSyDef(s, a);
            }
        }
        GoptRemove(cmp);
        GoptRemove(use);
        GoptNext = a->u.h.next;
        return a;
    }
}

INL
// 10b518f0  regs: t esi
int __fastcall GoptCantCse(TUPLE* t)
{
    if (TupQuerySideEffectHelper(t, 1))
        return 1;
    return t->u.instr.dst->u.h.next != 0;
}

NOINL
// 10b51910  regs: loop eax. Values assigned in the loop, or killed in it, are not available at its exits.
void __fastcall GoptLimitCsesFromLoop(LOOP* loop)
{
    SBV* avail;
    SBV* killed;
    LOOPEXIT* e;
    GoptCalcLoopAltered(loop);
    avail = SbvCreateInl(8);
    SbvCopy(loop->head->availIn, avail);
    SbvOr(HshAssigns, avail);
    killed = SbvCreateInl(8);
    SbvCopy(GoptLoopAltered, killed);
    SbvMinus(HshAssigns, killed);
    for (e = loop->exits; e; e = e->next) {
        BLOCK* x = e->block;
        SbvAnd(avail, x->availOut);
        SbvMinus(killed, x->availOut);
    }
    SbvFreeHInl(avail);
    SbvFreeHInl(killed);
}
INL

// 10b51a10  regs: l eax. A source value may move to the landing pad: available there, and not changed in the
// loop (or hoisted already)
int __fastcall GoptInvariantCodeMotionOk(TUPLE* l)
{
    unsigned k = l->u.reg.sym->key;
    if (SbvTestBit(GoptLoopLandingPadAvailOut, k) && (SbvTestBit(GoptLoopHoisted, k) || !SbvTestBit(GoptLoopAltered, k)))
        return 1;
    return 0;
}

/* Move instruction d into the landing pad, before `pad`. */
#define GOPT_INSERT_BEFORE(d, pad) do { (d)->u.ins.prev = (pad)->u.ins.prev; (pad)->u.ins.prev = (d); \
    (d)->u.h.next = (pad); (d)->u.ins.prev->u.h.next = (d); } while (0)

// 10b51a60  regs: t eax, loop and dom on the stack. Hoist loop-invariant t into the landing pad; 0 when moved.
TUPLE* __fastcall GoptInvariantCodeMotion(TUPLE* t, LOOP* loop, u8 dom)
{
    TUPLE* dst = t->u.instr.dst;
    SYM* v;
    unsigned key;
    u32 op;
    TUPLE* l;
    TUPLE* pad;
    if (t->u.h.opcode == OPASSIGN) {
        int r = TKB(dst) & TK_SYMREF_MASK;
        if (r && dst->u.reg.sym->def)
            return t;
        v = t->u.ins.x24.hashVar;
        if (!r || GoptEquivClassIsLive(dst->u.reg.sym, GoptLoopLiveIn, GoptLoopDeadIn))
            return t;
    } else {
        if (!dst || !(TKB(dst) & TK_SYMREF_MASK))
            return t;
        v = dst->u.reg.sym;
        if (!v->hsh)
            return t;
    }
    key = v->key;
    if (!SbvTestBit(GoptAvail, key))
        return t;
    if (!dom && !SbvTestBit(GoptLoopLandingPadAvailOut, key)
        && (!GoptLoopSinkPadAvailOut || !SbvTestBit(GoptLoopSinkPadAvailOut, key)))
        return t;
    if (TupQuerySideEffectHelper(t, 1))
        return t;
    op = t->u.h.opcode;
    if (op == OPINTRINSIC) {
        u16 i = t->u.intrin.intrin;
        if (((Intrin_attrs[i].flags & 0x20) || MscCanCSEIntrin((unsigned short)i, t)) && MscWantToCSEIntrin(t) && PogoFlag == 1
            && (PogoMdIntrinIsCall(i) || CgiIntrinProducesFlow(i)))
            return t;
    }
    if (dst->u.h.next)
        return t;
    if ((op == OPADD || op == OPSUB) && t->u.h.next->u.h.opcode == OPASSIGN
        && !TupCmpLeafs(t->u.instr.dst, t->u.h.next->u.instr.src)
        && (!TupCmpLeafs(t->u.h.next->u.instr.dst, t->u.instr.src)
            || !TupCmpLeafs(t->u.h.next->u.instr.dst, t->u.instr.src->u.h.next)))
        return t;
    if (t->u.h.kind == TK_INTRINSIC || t->u.h.kind == TK_QUESTION) {
        for (l = v->hsh->srcs; l; l = l->u.h.next)
            if ((TKB(l) & TK_SYMREF_MASK) && l->u.reg.sym->hsh && !GoptInvariantCodeMotionOk(l))
                return t;
    } else {
        for (l = t->u.instr.src; l; l = l->u.h.next)
            if ((TKB(l) & TK_SYMREF_MASK) && l->u.reg.sym->hsh && !GoptInvariantCodeMotionOk(l))
                return t;
    }
    if (TUP_GMARK(t) == 0x12)
        return t;
    if (TUP_GMARK(t) == 3)
        t = TupCopy(t);
    else
        TupUnlink(t);
    pad = GoptLandingPad;
    if (t->u.h.kind == TK_INTRINSIC) {
        for (l = t->u.instr.src; l; l = l->u.h.next) {
            if ((TKB(l) & TK_SYMREF_MASK) && l->u.reg.sym->def) {
                TUPLE* d;
                TupUnlink(l->u.reg.sym->def);
                d = l->u.reg.sym->def;
                GOPT_INSERT_BEFORE(d, pad);
            }
        }
    }
    if (t->u.h.kind == TK_QUESTION) {
        for (l = t->u.instr.src; l; l = l->u.h.next) {
            if ((TKB(l) & TK_SYMREF_MASK) && l->u.reg.sym->def) {
                TUPLE* d;
                TupUnlink(l->u.reg.sym->def);
                d = l->u.reg.sym->def;
                GOPT_INSERT_BEFORE(d, pad);
            }
        }
    }
    GOPT_INSERT_BEFORE(t, pad);
    GoptGenSym(v);
    SbvSetBitGInl(key, loop->head->availIn);
    SbvSetBitGInl(key, GoptLoopLandingPadAvailOut);
    SbvSetBitGInl(key, GoptLoopHoisted);
    if (t->u.h.opcode == OPASSIGN) {
        if ((TKB(dst) & TK_SYMREF_MASK) && dst->u.reg.sym->hsh) {
            unsigned k2 = t->u.instr.dst->u.reg.sym->key;
            SbvSetBit(k2, loop->head->availIn);
            SbvSetBit(k2, GoptLoopLandingPadAvailOut);
            SbvSetBit(k2, GoptLoopHoisted);
        }
    } else {
        t->u.ins.line = 0;
    }
    return 0;
}

/* a pure intrinsic: equal calls give equal values (0x140 only when not compiling fiber-safe) */
__forceinline static int IntrinIsCse(u16 i)
{
    if (Intrin_attrs[i].flags & 0x20)
        return 1;
    if (i == 0x140)
        return GenFiber == 0;
    return 0;
}

/* not an intrinsic reading memory through an alias set too big to track */
__forceinline static int IntrinPasOk(TUPLE* t)
{
    if (t->u.intrin.intrin == 0x6eb || !(Intrin_attrs[t->u.intrin.intrin].flags & 0x1000000))
        return 1;
    return !TupCallReferenceTooBigPasIndex(t);
}

// 10b51e10  regs: t stack. Replace t's sources by the values they are copies of (GoptFindCopyValue).
__declspec(noinline) void __fastcall GoptListAlloc(void);
u8 __fastcall GoptCopyPropagation(TUPLE* t)
{
    TUPLE* l;
    TUPLE* next;
    u8 changed = 0;
    for (l = t->u.instr.src; l; l = next) {
        TUPLE* v;
        next = l->u.h.next;
        v = GoptFindCopyValue(t, l);
        if (!v)
            continue;
        if ((l->u.leaf.lflags & 0x20) && v->u.h.kind == TK_DATAADDR) {
            // an address register of a memory reference is a known address: fold it into the reference
            TUPLE* list;
            TUPLE* m = TupFindMemRef(t, l, &list);
            u8 vol = (m->u.leaf.lflags >> 6) & 1;
            u8 seg = (m->u.leaf.lflags2 >> 3) & 1;
            TY ty = m->u.h.type;
            if (m->u.h.kind == TK_INDIR) {
                SYM* s = v->u.sym.u.sym;
                SYM* base;
                int off, size;
                v->u.h.kind = TK_SYM;
                base = s->base;
                off = s->offset - base->offset;
                size = TY_SIZE(ty);
                if (!size)
                    size = base->size - off;
                v->u.sym.u.sym = SymMakeEquiv(base, ty, size, off);
            }
            v->u.h.type = ty;
            v->u.leaf.lflags ^= ((vol << 6) ^ v->u.leaf.lflags) & 0x40;
            v->u.leaf.lflags2 ^= ((seg << 3) ^ v->u.leaf.lflags2) & 8;
            if (list == t->u.instr.src) {
                TupReplaceSrc(t, m, v);
                next = t->u.instr.src;
            } else {
                TupReplaceDst(t, m, v);
            }
            changed = 1;
        } else {
            int tmpMark;
            TY ty;
            TUPLE* n;
            if (v->u.h.kind == TK_INDIR && (TKB(v->u.mem.base) & TK_SYMREF_MASK) && v->u.mem.base->u.reg.sym->def)
                continue;
            if ((TKB(l) & TK_SYMREF_MASK) && l->u.reg.sym->kind == SK_TMP && !l->u.reg.sym->def
                && (l->u.reg.sym->base->fl7 & 4))
                tmpMark = 1;
            else
                tmpMark = 0;
            ty = l->u.h.type;
            if (v->u.h.kind == TK_ICONST)
                v = GoptConvertConstant(ty, v);
            if (GoptLoopUpdateLiveOut && v->u.h.kind == TK_SYM && l->u.h.kind == TK_SYM) {
                SBV* live = GoptLoopLiveOut;
                unsigned k = v->u.sym.u.sym->key;
                if (SbvTestBit(live, l->u.sym.u.sym->key)) {
                    SBVNODE* node = SbvGetOrAddNode(live, k);
                    node->bits |= BIT_masks[k & 63];
                }
            }
            n = TupReplaceSrc(t, l, v);
            n->u.h.type = ty;
            if ((TKB(n) & TK_SYMREF_MASK) && n->u.reg.sym->kind == SK_TMP && !n->u.reg.sym->def && tmpMark)
                n->u.reg.sym->base->fl7 |= 4;
            changed = 1;
            if (n->u.leaf.lflags & 0x20) {
                GoptRehashMemRefs(t);
                next = t->u.instr.src;
            } else {
                next = n->u.h.next;
            }
        }
        if (t->u.h.opcode == OPLOAD) {
            TUPLE* s = t->u.instr.src;
            if (s->u.h.kind != TK_INDIR && ((TKB(s) & 0x380) || !(s->u.leaf.lflags & 0x40))) {
                t->u.h.opcode = OPASSIGN;
                if (TKB(s) & TK_SYMREF_MASK) {
                    SYM* ds = t->u.instr.dst->u.reg.sym;
                    SYM* ss = s->u.reg.sym;
                    HSH* h;
                    if (ds != ss && (h = ds->hsh) != 0 && h->srcs->u.h.kind == TK_INDIR) {
                        HshAddToKillList(ss, h->srcs->u.mem.hshVar);     // ss changes: the cached load goes
                        if (ss->fl5 & 2)
                            GoptDoFullRehash = 1;
                    }
                }
            }
        }
    }
    if (changed) {
        u32 op = t->u.h.opcode;
        if (op == OPARG || op == OPMBARG) {
            TUPLE* leaf;
            TUPLE* use = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &leaf);
            if (use->u.h.kind == TK_INTRINSIC) {
                if (IntrinIsCse(use->u.intrin.intrin) && IntrinPasOk(use)
                    && !(GoptTupRehash && GoptTupRehash->data == use))
                    GoptTupRehash = GoptListPushInl(GoptTupRehash, use);
            }
        } else if (op == OPCMP) {
        } else if (op == OPCALL) {
            if (!TupQuerySideEffectHelper(t, 1)) {
                TUPLE* d;
                TUPLE* nx;
                for (d = t->u.instr.dst; d; d = nx) {
                    nx = d->u.h.next;
                    if (d->u.h.kind == TK_SYMSET)
                        TupRemoveDst(t, d);
                }
            }
        } else if (op == OPSUB && (t->u.instr.dst->u.h.type & 0xf000) == 0x1000
                   && t->u.instr.src->u.h.next->u.h.kind == TK_ICONST) {
            GoptRehashLexicalHelper(t, 1, 0, 0, 0);
        }
    }
    return changed;
}

// 10b52230  regs: a ecx, b ax. Can a value of type b stand in for one of type a (same type, or integer of
// no greater size)
u8 __fastcall GoptEquivable(u16 a, u16 b)
{
    if (a == b)
        return 1;
    if ((1 << (a >> 12)) & 0x1e) {
        return (((1 << (b >> 12)) & 0x1e) || b >> 12 == TYC_BLOCK || b >> 12 == TYC_BLOCK7)
            && (a & 0xfff) >= (b & 0xfff);
    }
    if (a >> 12 != TYC_BLOCK && a >> 12 != TYC_BLOCK7)
        return 0;
    return (a & 0xfff) >= (b & 0xfff);
}

NOINL
// 10b522c0  regs: s edi. s stops being single-def single-use: hash sources naming it as a register become
// symbol references, then the def is changed (TupChangeSDSUtoSDMU)
void __fastcall GoptChangeSDSUtoSDMU(SYM* s)
{
    HSHKILL* k;
    for (k = s->kills; k; k = k->next) {
        HSH* h = k->killed->hsh;
        if (h) {
            TUPLE* l;
            for (l = h->srcs; l; l = l->u.h.next) {
                if (l->u.h.kind == TK_REG && l->u.reg.sym == s) {
                    l->u.reg.reg = 0;
                    l->u.h.kind = TK_SYM;
                    l->u.h.opcode = SymExtractOpcode[l->u.reg.sym->kind];
                    break;
                }
            }
        }
    }
    TupChangeSDSUtoSDMU(s->def);
}
INL

/* ================= part 5 ================= */
/* ======== P5: GoptFindCopyInitValue .. GoptRangeCmpFold (0x10b52320 .. 0x10b53f60) ======== */
/* Front-end initializer record list of a data SSR (SSR+0x33, read by GoptFindCopyInitValue): a header whose first
 * word must be 0, then records laid out in initializer order. Packed; offsets read at 0x10b52450..0x10b52638 [C],
 * meanings [I]. */
#pragma pack(push, 1)

#pragma pack(pop)

IL_CHK(INITREC_count, IL_OFF(INITREC, count) == 0x1a);

#define KBIT(t)         (1u << (t)->u.h.kind)
#define IS_BLOCKTY(ty)  (TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7)
#define IS_INTTY(ty)    ((1 << TY_CLASS(ty)) & 0x1e)                 // int, uint, ptr, uptr
#define SSR_INIT(s)     SSR_FIELD(s, 0x33, INITHDR*)                // data SSR: initializer (cls 1)

// 10b52320 regs: s ecx; f, ty, readOnly on the stack
// The initial value of `s` at offset s->offset - base->offset when its symbol is a never-written static (zero) or
// has a constant initializer: an int/float constant, or the address of the symbol it is initialized with.
TUPLE* __fastcall GoptFindCopyInitValue(FUNC* f, SYM* s, u16 ty, int readOnly)
{
    SSR* ssr = s->base->ssr;
    INITHDR* init;
    INITREC* r;
    int want, size, pos, isInt;
    u32 buf[3];
    REALT rv;

    if (!ssr)
        return 0;
    if (ssr->cls == 1 && (ssr->attr & 0x1c000) == 0x18000) {   // uninitialized static: zero
        if ((ty & 0xf000) == 0x5000)
            return TupMakeFloatConst(ty, Flzero.w);
        if (IS_INTTY(ty))
            return TupMakeIntConst(ty, 0);
        return 0;
    }
    if (!(ssr->flags & 0x480))
        return 0;
    isInt = IS_INTTY(ty);
    if (!isInt && (ty & 0xf000) != 0x5000)
        return 0;
    if (readOnly && !(s->fl7 & 0x80))
        return 0;
    init = SSR_INIT(ssr);
    if (!init || init->f0 != 0)
        return 0;
    want = s->offset - s->base->offset;
    size = s->size;
    pos = 0;
    for (r = init->list; r; r = r->next) {
        switch (r->kind) {
        case 1: {
            int n;
            for (n = r->count; n > 0; n--) {
                if (pos <= want && want + size <= r->size + pos)
                    goto found;
                pos += r->size;
            }
            break;
        }
        case 2:
            if (pos == want && s->size == r->asize) {
                SSR* t = SsrInitSymLookup(f, ssr, r->key);
                if (t->sym || !InterfIsBuilt) {
                    SYM* a;
                    if (t->cls == 4)
                        return 0;
                    a = SymMakeUserVar(t);
                    if (r->offset < 0)
                        return 0;
                    if (r->offset)
                        a = SymMakeEquiv(a, s->ty, s->size, r->offset);
                    return TupMakeDataAddr(SymAddressOpcode[a->kind], a);
                }
            }
            pos += r->asize;
            break;
        case 8:
            pos += r->skip;
            break;
        case 16:
            pos += r->size;
            break;
        case 22:
            pos += r->asize;
            break;
        default: __assume(0);
        }
    }
    return 0;

found: {
    u8* p;
    TUPLE* c;
    if (r->valKind == 6) {
        unsigned n;
        want -= pos;
        if (r->size <= want)
            ICE(0x25c9);
        n = r->size - want;
        if (n >= 8)
            n = 8;
        memcpy(buf, r->bytes + want, n);
        p = (u8*)buf;
    } else {
        switch (r->size) {
        case 1: case 2: case 4: case 8:
            p = r->inl + (want - pos);
            break;
        default: __assume(0);
        }
    }
    if (isInt)
        return TupMakeIntConst(ty, *(i64*)p);
    if ((ty & 0xfff) == 4)
        _FMr4_rt((float*)p, &rv);
    else
        _FMputrt(&rv, 8, *(double*)p);
    c = TupMakeFloatConst(ty, rv.w);
    if (s->fl7 & 0x80) {
        if (!MscFindFloatConst(c->u.fcon.value, s->size))
            MscAddFloatConstSsr(c->u.fcon.value, ssr, s->size, s->offset);
    }
    return c;
    }
}

// 10b526e0 regs: instr, leaf on the stack
// The value `leaf` (a variable or memory read by instr) holds here, if it can replace it: an available copy
// assignment to a variable covering it (SYM.assignVars), or the variable's constant initializer. 0 = none.
TUPLE* __fastcall GoptFindCopyValue(TUPLE* instr, TUPLE* leaf)
{
    int viaCmp = 0;
    SYM* s;
    SYM* m;
    TUPLE* v;
    u32 kb;
    u16 cls;

    if (!IS_SYMREF(leaf) && leaf->u.h.kind != TK_INDIR)
        return 0;
    s = leaf->u.sym.u.sym;
    if (!s)
        return 0;
    if (instr->u.h.opcode == OPSIDEEFFECT)
        return 0;
    if (TupQuerySideEffectHelper(leaf, 1))
        return 0;
    if (leaf->u.h.iflags & 8)
        return 0;
    if (Wvm_flag && instr->u.h.kind == TK_CALL)
        return 0;
    if (TUP_GMARK(instr) == 0x12)
        return 0;
    for (m = s->base; m; m = m->equivNext) {
        if (m->offset <= s->offset && s->size + s->offset <= m->size + m->offset) {
            GOPTLIST* p;
            for (p = m->assignVars; p; p = p->next) {
                SYM* hv = (SYM*)p->data;
                if (!hv->def && SbvTestBit(GoptAvail, hv->key)) {
                    v = hv->hsh->srcs->u.h.next;
                    if (TupQuerySideEffectHelper(v, 1))
                        return 0;
                    if (v->u.h.kind == TK_SYM && v->u.sym.u.sym->base == m->base) {
                        SYM* vs = v->u.sym.u.sym;
                        if (vs == m)
                            return 0;
                        if (vs->offset < m->size + m->offset && m->offset < vs->offset + vs->size)
                            return 0;
                    }
                    if (Wvm_flag) {
                        if (!GoptWvmCanCopyPropValue(s, m, v))
                            return 0;
                        if (!GoptWvmCanCopyPropInto(v, instr))
                            return 0;
                    }
                    goto check;
                }
            }
        }
    }
    if (!s->base->ssr)
        return 0;
    if (!(s->base->ssr->flags & 0x80))
        return 0;
    v = GoptFindCopyInitValue(Function, s, leaf->u.h.type, 1);
    if (!v)
        return 0;
    m = s;

check:
    if (instr->u.h.opcode == OPCMP) {
        TUPLE* l;
        for (l = instr->u.instr.src; l; l = l->u.h.next)
            if (!TupCmpLeafs(l, v)) {
                viaCmp = 1;
                goto legal;
            }
    }
    if (GoptDoIVCPROPCHECK && IS_SYMREF(v) && LoptIsInductionVariable(v) && IS_SYMREF(leaf)
        && SbvTestBit(LoptCantCopyProp, leaf->u.sym.u.sym->key))
        return 0;
    if (PogoFlag == 1 && instr->u.h.kind == TK_CALL && leaf == instr->u.instr.src && v->u.h.kind == TK_CODEADDR)
        return 0;
    cls = TY_CLASS(leaf->u.h.type);
    if ((cls == TYC_BLOCK || cls == TYC_BLOCK7) && (KBIT(v) & 0x380))
        return 0;
    if (IS_SYMREF(leaf) && leaf->u.sym.u.sym->kind == SK_TMP && (cls == TYC_BLOCK || cls == TYC_BLOCK7))
        goto take;
    if (instr->u.h.opcode == OPASSIGN) {
        if (IS_BLOCKTY(instr->u.h.type) && ItfPartialInterf(instr->u.instr.dst, v))
            return 0;
        if (instr->u.h.opcode == OPASSIGN && !IS_BLOCKTY(instr->u.h.type)
            && (!TupCmpLeafs(instr->u.instr.dst, v) || GoptIsRedundantStore(instr, v)))
            goto take;
    }
    if (IS_SYMREF(v) && v->u.sym.u.sym->kind == SK_TMP) {
        SYM* vs = v->u.sym.u.sym;
        u16 g;
        if (Wvm_flag && vs->def && vs->def->u.h.kind == TK_INTRINSIC
            && (vs->def->u.intrin.intrin == 0x6ec || vs->def->u.intrin.intrin == 0x6ed))
            return 0;
        if (GoptDoTMPCPROP && IS_SYMREF(leaf) && leaf->u.sym.u.sym->kind == SK_TMP
            && !(leaf->u.sym.u.sym->gflags & 0x81) && !((leaf->u.sym.u.sym->fl7 ^ vs->fl7) & 4))
            goto legal;
        g = vs->gflags;
        if ((g & 1) && s->offset - m->offset > 0)
            return 0;
        if ((g & 1) || (g & 0x82)) {
            if (!s->killVector || !SbvTestBit(s->killVector, vs->key))
                goto legal;
        }
        if (leaf->u.h.kind == TK_INDIR && TyAttrTab[TyGetIndex(leaf->u.h.type)][0])
            goto legal;
        if (s->hsh && s->hsh->opcode == OPLOAD)
            goto legal;
        if (instr->u.h.opcode != OPCMP)
            return 0;
        {
            TUPLE* l;
            TUPLE *a, *b;
            SYM* h;
            int r;
            for (l = instr->u.instr.src; l; l = l->u.h.next)
                if (!TupCmpLeafs(l, v))
                    goto legal;
            if (leaf->u.leaf.lflags & 0x20)
                return 0;
            if (leaf == instr->u.instr.src) {
                a = v;
                b = instr->u.instr.src->u.h.next;
            } else {
                a = instr->u.instr.src;
                b = v;
            }
            h = HshLookUp(HshGetAssertionOpcode(GoptGetCondCode(instr)), instr->u.h.type, a, b);
            if (!h)
                return 0;
            r = GoptDetermineCondition(GoptAvail, h);
            if (r <= 0 || r > 2)
                return 0;
        }
    }

legal:
    kb = KBIT(v);
    if (kb & TK_MEMREF_MASK) {
        if (!IS_BLOCKTY(v->u.h.type))
            return 0;
        if (!IS_BLOCKTY(leaf->u.h.type))
            return 0;
        if (leaf->u.leaf.lflags & 0x20)
            return 0;
        if ((v->u.h.type ^ leaf->u.h.type) & 0xfff)
            return 0;
    }
    if (!viaCmp && (kb & TK_SYMREF_MASK) && v->u.sym.u.sym->kind == SK_GLOBAL && s->kind != SK_GLOBAL) {
        SSR* ssr = s->base->ssr;
        if (!ssr)
            return 0;
        if (ssr->cls != 1)
            return 0;
        if ((ssr->attr & 0x1c000) != 0x4000)
            return 0;
        if (ssr->name)
            return 0;
    }
    if (!GoptEquivable(v->u.h.type, leaf->u.h.type))       // the value at least as wide as the use
        return 0;
    if (leaf->u.leaf.lflags & 0x20) {
        if (kb & 0x380)
            return 0;
        if (v->u.h.kind == TK_CODEADDR)
            return 0;
    }
    if (v->u.h.kind == TK_ICONST) {
        u16 c = TY_CLASS(leaf->u.h.type);
        if (c == TYC_FLOAT && TY_SIZE(v->u.h.type) > 4)
            return 0;
        if (c == TYC_BLOCK)
            return 0;
        if (c == TYC_BLOCK7)
            return 0;
    }
    if (TUP_GMARK(instr) == 2 && (kb & 0x380)) {
        if (KBIT(instr->u.instr.src) & 0x380)
            return 0;
        if (KBIT(instr->u.instr.src->u.h.next) & 0x380)
            return 0;
    }

take:
    if (IS_SYMREF(v) && v->u.sym.u.sym->def) {
        if (v->u.reg.reg && v->u.h.kind == TK_REG && v->u.reg.reg->kind == SK_REG)
            return 0;
        GoptChangeSDSUtoSDMU(v->u.sym.u.sym);
    }
    if (v->u.leaf.lflags & 0x10)
        v = TupCopy(v);
    if (IS_SYMREF(v)) {
        if (!(v->u.sym.u.sym->gflags & 1))
            v->u.sym.u.sym = SymMakeEquiv(v->u.sym.u.sym, s->ty, s->size, s->offset - m->offset);
        if (IS_SYMREF(v) && v->u.sym.u.sym->kind == SK_TMP && IS_SYMREF(leaf)
            && leaf->u.sym.u.sym->kind == SK_TMP && (leaf->u.sym.u.sym->fl7 & 4))
            v->u.sym.u.sym->fl7 |= 4;
    } else if (v->u.h.kind == TK_ICONST) {
        int d = s->offset - m->offset;
        if (d) {
            if ((s->ty & 0xf000) == 0x1000)
                v->u.icon.value = v->u.icon.value >> (d * 8);
            else
                v->u.icon.value = (unsigned __int64)v->u.icon.value >> (d * 8);
        }
    } else if ((KBIT(v) & 0x18) && ((v->u.h.type ^ leaf->u.h.type) & 0xfff)) {
        TupFree(v);
        v = 0;
    }
    return v;
}

// 10b52e90 regs: v eax, instr esi
// WVM (/clr) restrictions on copying value v into instr.
void _ReadWriteBarrier(void);
u8 __fastcall GoptWvmCanCopyPropInto(TUPLE* v, TUPLE* instr)
{
    u8 k = v->u.h.kind;
    if (k == TK_INDIR && IS_BLOCKTY(v->u.h.type) && instr->u.h.opcode != OPMBASSIGN)
        return 0;
    _ReadWriteBarrier();
    if (k == TK_SYM && v->u.sym.u.sym != v->u.sym.u.sym->base && IS_BLOCKTY(v->u.h.type)
        && instr->u.h.opcode != OPMBASSIGN)
        return 0;
    if (instr->u.h.opcode == OPASSIGN && IS_BLOCKTY(instr->u.instr.dst->u.h.type) && ((1 << k) & 0x18)
        && instr->u.instr.src->u.h.kind != TK_INDIR)
        return 0;
    return 1;
}

// 10b52f20 regs: leaf ecx, def eax
__declspec(noinline) u8 __fastcall GoptWvmCanCopyProp(TUPLE* t, TUPLE* def)
{
    if (t->u.h.kind == TK_CALL) {
        if (!def || def->u.instr.src->u.h.kind != TK_CODEADDR
            || (def->u.instr.src->u.sym.u.ssr->flags & 0x440))
            return 0;
    } else if (def && def->u.h.kind == TK_CALL)
        return (u8)!WvmSymRequiresIndir(t->u.instr.dst->u.sym.u.sym);
    return 1;
}

// 10b52f60 regs: s eax, m stack, v ebx
u8 __fastcall GoptWvmCanCopyPropValue(SYM* s, SYM* m, TUPLE* v)
{
    if (IS_BLOCKTY(s->ty) && !IS_BLOCKTY(m->ty))
        return 0;
    if (v->u.h.kind == TK_DATAADDR && (v->u.sym.u.sym->fl6 & 0x40))
        return 0;
    if ((m->fl6 & 0x40) && v->u.h.kind == TK_SYM && (v->u.sym.u.sym->fl6 & 0x40)) {
        SSR* b = m->ssr;                                   // read once: kept across the first call
        SSR* a;
        if (b && (a = v->u.sym.u.sym->ssr) != 0 && (a->flags & 0x2000000) && (b->flags & 0x2000000)
            && !IMetaIsByRefOrPinned(SSR_FIELD(a, 0x4f, void*)) && IMetaIsByRefOrPinned(SSR_FIELD(b, 0x4f, void*)))
            return 0;
    }
    if (v->u.h.kind == TK_ICONST && (v->u.h.iflags & 0x80))
        return 0;
    if (FWvmSafe && v->u.h.kind == TK_ICONST && m->ssr && SSR_FIELD(m->ssr, 0x4f, void*)
        && IMetaIsPtrOrByRef(SSR_FIELD(m->ssr, 0x4f, void*)))
        return 0;
    return 1;
}

// 10b53030 regs: b esi, f stack
void __fastcall GoptSimpleConstantFoldBlock(BLOCK* b, FUNC* f)
{
    TUPLE* t;
    TUPLE* end = b->end;
    for (t = b->first->u.h.next; t != end; t = GoptNext) {
        GoptNext = t->u.h.next;
        if (t->u.h.kind == TK_INSTR)
            GoptConstantFold(t, b, f);
    }
}

// 10b53070 regs: b eax
void __fastcall GoptRehashLexicalBlock(BLOCK* b, u8 a, u8 c)
{
    TUPLE* end = b->end;
    TUPLE* t = b->first->u.h.next;
    while (t != end) {
        if (TUP_IS_INSTR(t))
            GoptRehashLexicalHelper(t, 1, 0, 0, 0);
        t = t->u.h.next;
    }
}

// 10b530a0 regs: f stack
void __fastcall GoptSimpleConstantFoldFunc(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        if (!(b->n.flags & 0x2000000)) {
            TUPLE* t;
            TUPLE* end = b->end;
            for (t = b->first->u.h.next; t != end; t = GoptNext) {
                GoptNext = t->u.h.next;
                if (t->u.h.kind == TK_INSTR)
                    GoptConstantFold(t, b, f);
            }
        }
    }
}

// 10b53100 regs: ty ecx, c edx
// Retype integer constant c to ty: an integer type truncates/extends it (marking it 0x40 when the value
// changed); a float type makes a new float constant from its 32-bit value.
TUPLE* __fastcall GoptConvertConstant(u16 ty, TUPLE* c)
{
    REALT r;
    TUPLE* t;
    int lo;
    double d;
    if (IS_INTTY(ty)) {
        i64 old = c->u.icon.value;
        c->u.icon.value = TupFixIval(old, ty);
        if (old != c->u.icon.value)
            c->u.leaf.lflags2 |= 0x40;
        c->u.h.type = ty;
        return c;
    }
    lo = (int)c->u.icon.value;
    if ((c->u.h.type & 0xf000) == 0x1000) {
        GoptConvertConstant(0x1004, c);
        d = (double)lo;
    } else {
        GoptConvertConstant(0x2004, c);
        d = (double)(unsigned)lo;
    }
    _FMputrt(&r, 4, d);
    t = TupAlloc(TK_FCONST);
    t->u.fcon.value[0] = r.w[0];
    t->u.fcon.value[1] = r.w[1];
    t->u.h.opcode = OPFCONST;
    t->u.fcon.value[2] = r.w[2];
    t->u.h.type = ty;
    return t;
}

// 10b53200 regs: cmp eax
// Condition code the compare's result is used with (its branch, or its question).
u8 __fastcall GoptGetCondCode(TUPLE* cmp)
{
    TUPLE* use;
    SYM* s = cmp->u.instr.dst->u.sym.u.sym;
    TUPLE* u = TupFindUseSym(cmp, s, &use);
    if (u->u.h.kind == TK_QUESTION)
        return u->u.q.cc;
    return ((CCBITS*)&u->u.h.type)->cc;
}

// 10b53230 regs: t ecx
// Unlink and free instruction t, dropping it from the rehash list.
__declspec(noinline) void __fastcall GoptRemove(TUPLE* t)
{
    if (GoptTupRehash) {
        GOPTLIST* head = GoptTupRehash;
        GOPTLIST* prev = 0;
        GOPTLIST* p;
        for (p = head; p; p = p->next) {
            if (p->data == t) {
                if (!prev)
                    head = p->next;
                else
                    prev->next = p->next;
                break;
            }
            prev = p;
        }
        GoptTupRehash = head;
    }
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
}

// 10b53290 regs: t, b, f on the stack
// Constant folding and algebraic simplification of one instruction. Returns the (possibly new) instruction, or
// 0 when it was deleted.
TUPLE* __fastcall GoptConstantFold(TUPLE* t, BLOCK* b, FUNC* f)
{
    TUPLE *s1, *s2, *n, *use;
    i64 a, c2;
    u8 sgn;

    if (t->u.h.opcode != OPSWITCH && TupQuerySideEffectHelper(t, 1)) {
        if (t->u.h.opcode == OPSIDEEFFECT && t->u.instr.src->u.h.kind == TK_ICONST) {
            GoptRemove(t);
            return 0;
        }
        return t;
    }
    n = OptApplyIntArith(t, t->u.h.type, t->u.instr.src, t->u.instr.src->u.h.next);
    if (n || (n = OptApplyFloatArith(t, t->u.h.type, t->u.instr.src, t->u.instr.src->u.h.next)) != 0) {
        if (t->u.instr.src->u.h.next)
            TupRemoveSrc(t, t->u.instr.src->u.h.next);
        if (n != t->u.instr.src)
            TupReplaceSrc(t, t->u.instr.src, n);
        t->u.h.opcode = OPASSIGN;
        return t;
    }
    if (t->u.h.kind == TK_INTRINSIC) {
        switch (t->u.intrin.intrin) {
        case 0x9f: case 0xa0: case 0x32d: case 0x32e: case 0x5f5: case 0x5f6: case 0x5f7: case 0x5f8:
            n = GoptFoldRotate(t);
            if (n) {
                GoptRemove(t->u.instr.src->u.sym.u.sym->def);
                GoptRemove(t->u.instr.src->u.h.next->u.sym.u.sym->def);
                GoptRemove(t);
                return n;
            }
        }
    }
    if (!IS_INTTY(t->u.h.type) && t->u.h.opcode != OPCONVERT && t->u.h.opcode != OPCMP)
        return t;
    s1 = t->u.instr.src;
    s2 = s1->u.h.next;
    switch (t->u.h.opcode) {
    case OPADD:
        if (s1->u.h.kind == TK_ICONST) {                // constant second
            s1->u.h.next = s2->u.h.next;
            t->u.instr.src = s2;
            s2->u.h.next = s1;
            s1 = t->u.instr.src;
            s2 = s1->u.h.next;
        }
        if (s1->u.h.kind == TK_DATAADDR && !(s1->u.sym.u.sym->fl6 & 0x40)) {
            if (s2->u.h.kind != TK_ICONST)
                goto special;
            if (s1->u.sym.u.sym->offset + (int)s2->u.icon.value >= 0) {
                s1->u.sym.u.sym = SymMakeEquiv(s1->u.sym.u.sym, 0x6000, 0, (int)s2->u.icon.value);
                goto assign;
            }
        }
        if (s2->u.h.kind == TK_ICONST && s2->u.icon.value == 0)
            goto assign;
        goto special;
    case OPMUL:
        if (s1->u.h.kind == TK_ICONST) {
            s1->u.h.next = s2->u.h.next;
            t->u.instr.src = s2;
            s2->u.h.next = s1;
            s1 = t->u.instr.src;
            s2 = s1->u.h.next;
        }
        if (s2->u.h.kind != TK_ICONST)
            goto special;
        if (s2->u.icon.value == 0) {                    // x * 0: keep the 0
            s2 = s1->u.h.next;
            s1->u.h.next = s2->u.h.next;
            t->u.instr.src = s2;
            s2->u.h.next = s1;
            s2 = t->u.instr.src->u.h.next;
            goto assign;
        }
        if (s2->u.icon.value == 1)
            goto assign;
        goto special;
    case OPASSIGN:
        if (!TupCmpLeafs(t->u.instr.dst, s1)) {
            GoptRemove(t);
            return 0;
        }
        goto special;
    case OPSUB: {
        TUPLE* c;
        if (!TupCmpLeafs(s1, s2)) {
            s2 = t->u.instr.src->u.h.next;
            c = TupMakeIntConst(t->u.instr.src->u.h.type, 0);
            TupReplaceSrc(t, t->u.instr.src, c);
            goto assign;
        }
        if (s1->u.h.kind != TK_DATAADDR || s2->u.h.kind != TK_DATAADDR
            || s1->u.sym.u.sym->base != s2->u.sym.u.sym->base)
            goto special;
        c = TupMakeIntConst(t->u.h.type, s1->u.sym.u.sym->offset - s2->u.sym.u.sym->offset);
        TupReplaceSrc(t, s1, c);
        goto assign;
    }
    default:
        goto special;
    }

assign:
    if (s2)
        TupRemoveSrc(t, s2);
    t->u.h.opcode = OPASSIGN;
    t->u.instr.src->u.h.type = t->u.h.type;
    if (t->u.instr.src->u.h.kind == TK_ICONST)
        GoptConvertConstant(t->u.instr.src->u.h.type, t->u.instr.src);
    if (IS_SYMREF(t->u.instr.dst) && t->u.instr.dst->u.sym.u.sym->def)
        GCSetPtrRefTuple(t);
    return t;

special:
    if (t->u.h.opcode == OPCMP
        && GoptCompareSpecialCase(t, &a, &c2, (unsigned __int64*)&a, (unsigned __int64*)&c2, &sgn))
        goto cmpfold;
    if (s1->u.h.kind != TK_ICONST)
        return t;
    if (s2 && s2->u.h.kind != TK_ICONST)
        return t;
    a = s1->u.icon.value;
    c2 = s2 ? s2->u.icon.value : 0;
    sgn = (t->u.h.type & 0xf000) == 0x1000;
    if (t->u.h.opcode == OPCMP)
        goto cmpfold;
    if (t->u.h.opcode == OPSWITCH) {
        TUPLE* found = 0;
        TUPLE* c;
        TUPLE* target;
        for (c = t->u.sw.cases; c; c = c->u.h.next) {
            if (GoptIntCmpEval((i64)c->u.cs.v0c, a, t->u.h.type & 0xfff, sgn, CC_LE)
                && GoptIntCmpEval(a, (i64)c->u.cs.v10, t->u.h.type & 0xfff, sgn, CC_LE))
                found = c;
            else
                GoptDeleteFlowArc(b, c->u.cs.label->u.ins.x20.bb, f, 0);
        }
        if (found) {
            target = found->u.cs.label;
            GoptDeleteFlowArc(b, t->u.sw.deflt->u.ins.x20.bb, f, 0);
        } else
            target = t->u.sw.deflt;
        TupMakeBranch(OPGOTO, 0, target, 0, 0, TupInsertAfter, t);
        TupRemoveSwitch(t);
        return 0;
    }
    return t;

cmpfold: {
    TUPLE* r = TupFindUseSym(t, t->u.instr.dst->u.sym.u.sym, &use);
    BLOCK* to;
    u8 taken;
    if (r->u.h.kind == TK_QUESTION) {
        TUPLE* v = GoptIntCmpEval(a, c2, t->u.h.type & 0xfff, sgn, r->u.q.cc)
            ? r->u.instr.src->u.h.next : r->u.instr.src->u.h.next->u.h.next;
        n = TupMakeUnary(OPASSIGN, r->u.h.type, r->u.instr.dst, v, TupInsertAfter, r);
        if (IS_SYMREF(n->u.instr.dst) && n->u.instr.dst->u.sym.u.sym->def) {
            SYM* d = n->u.instr.dst->u.sym.u.sym;
            if (!d->base->equivNext)
                d->def = n;
            else
                SymSetSyDef(d, n);
        }
        GoptRemove(t);
        GoptRemove(r);
        GoptNext = n->u.h.next;
        return n;
    }
    if (!GoptDoBranchFold)
        return t;
    taken = (u8)GoptIntCmpEval(a, c2, t->u.h.type & 0xfff, sgn, r->u.h.type & 0xf);
    if (PogoFlag)
        PogoTupCondToUncondBranch(r, taken);
    TupRemoveFromCondSetterList(r, t);
    GoptRemove(t);
    if (taken) {
        to = (BLOCK*)b->n.next;
        r->u.h.opcode = OPGOTO;
        TupRemoveSrc(r, use);
        *(u8*)&r->u.h.type &= 0xf0;
    } else {
        TUPLE* lab = ((SSR_LABEL*)r->u.instr.src->u.sym.u.ssr)->tuple;
        to = lab->u.ins.x20.bb;
        if (!to) {
            TUPLE* p;
            for (p = lab->u.ins.prev; p && p->u.h.kind != TK_BLOCK; p = p->u.ins.prev)
                ;
            to = p->u.ins.x20.bb;
        }
        if (GoptNext == r)
            GoptNext = r->u.h.next;
        GoptRemove(r);
    }
    GoptDeleteFlowArc(b, to, f, 0);
    return 0;
    }
}

// 10b538e0 regs: size edx; a, b, sgn, cc on the stack
// Evaluate `a cc b` on values of `size` bytes, signed or unsigned.
int __fastcall GoptIntCmpEval(i64 a, i64 b, int size, unsigned sgn, u8 cc)
{
    unsigned __int64 ua = a, ub = b;
    if (sgn) {
        switch (size) {
        case 1: a = (s8)a; b = (s8)b; break;
        case 2: a = (short)a; b = (short)b; break;
        case 4: a = (int)a; b = (int)b; break;
        case 8: break;
        default: __assume(0);
        }
    } else {
        switch (size) {
        case 1: ua = (u8)ua; ub = (u8)ub; break;
        case 2: ua = (u16)ua; ub = (u16)ub; break;
        case 4: ua = (u32)ua; ub = (u32)ub; break;
        case 8: break;
        default: __assume(0);
        }
    }
    switch (cc) {
    case CC_EQ: return sgn ? a == b : ua == ub;
    case CC_NE: return sgn ? a != b : ua != ub;
    case CC_GT: return sgn ? a > b : ua > ub;
    case CC_GE: return sgn ? a >= b : ua >= ub;
    case CC_LT: return sgn ? a < b : ua < ub;
    case CC_LE: return sgn ? a <= b : ua <= ub;
    default: __assume(0);
    }
}

NOINL
// 10b53b40 regs: cmp, f on the stack
// Range-check fold: `x < lo` / `x > hi` branching to the same label become `(unsigned)(x - lo) > hi - lo`.
int __fastcall GoptRangeCmpFold(TUPLE* cmp, FUNC* f)
{
    int pogo = PogoFlag;
    TUPLE *s, *x, *k, *br1, *br2, *cmp2, *sub, *lab1, *lab2;
    i64 c1, c2, lo, hi;
    int swapped, swapped2;
    u8 cc1, cc2;
    void* counts;

    if (pogo == 1)
        return 0;
    if (cmp->u.h.opcode != OPCMP)
        return 0;
    if (!cmp->u.instr.dst || !IS_SYMREF(cmp->u.instr.dst) || !cmp->u.instr.dst->u.sym.u.sym->def)
        return 0;
    s = cmp->u.instr.src;
    if (s->u.h.kind == TK_ICONST) {
        c1 = s->u.icon.value;
        k = s;
        x = s->u.h.next;
        swapped = 1;
    } else {
        if (s->u.h.next->u.h.kind != TK_ICONST)
            return 0;
        c1 = s->u.h.next->u.icon.value;
        k = s->u.h.next;
        x = s;
        swapped = 0;
    }
    br1 = TupFindUseSym(cmp, cmp->u.instr.dst->u.sym.u.sym, 0);
    if (!br1 || br1->u.h.kind != TK_BRANCH)
        return 0;
    if (pogo == 2) {
        counts = br1->u.ins.x20.pogo;
        if (*(i64*)((char*)counts + 0x20) > *(i64*)((char*)counts + 0x28))
            return 0;
    }
    cc1 = swapped ? TupCCReverse[br1->u.h.type & 0xf] : (u8)(br1->u.h.type & 0xf);
    lab1 = ((SSR_LABEL*)br1->u.instr.src->u.sym.u.ssr)->tuple;
    if (!lab1)
        return 0;
    cmp2 = br1;
    do {
        cmp2 = TupFindNextLabelOrInstr(cmp2);
        if (!cmp2)
            return 0;
    } while (TupIsOpcodeAssertion(cmp2->u.h.opcode));
    if (cmp2->u.h.opcode != OPCMP)
        return 0;
    if (cmp->u.h.type != cmp2->u.h.type)
        return 0;
    if (!cmp2->u.instr.dst || !IS_SYMREF(cmp2->u.instr.dst) || !cmp2->u.instr.dst->u.sym.u.sym->def)
        return 0;
    s = cmp2->u.instr.src;
    if (s->u.h.kind == TK_ICONST) {
        if (TupCmpLeafs(s->u.h.next, x))
            return 0;
        c2 = s->u.icon.value;
        swapped2 = 1;
    } else {
        if (s->u.h.next->u.h.kind != TK_ICONST)
            return 0;
        if (TupCmpLeafs(s, x))
            return 0;
        c2 = s->u.h.next->u.icon.value;
        swapped2 = 0;
    }
    if (ItfKilledInRange(cmp, cmp2, x))
        return 0;
    br2 = TupFindUseSym(cmp2, cmp2->u.instr.dst->u.sym.u.sym, 0);
    if (!br2 || br2->u.h.kind != TK_BRANCH)
        return 0;
    cc2 = swapped2 ? TupCCReverse[br2->u.h.type & 0xf] : (u8)(br2->u.h.type & 0xf);
    lab2 = ((SSR_LABEL*)br2->u.instr.src->u.sym.u.ssr)->tuple;
    if (!lab2 || lab1 != lab2)
        return 0;
    switch (cc1) {
    case CC_LE:
        c1++;
    case CC_LT:
        if (cc2 != CC_GT) {
            if (cc2 != CC_GE)
                return 0;
            c2--;
        }
        lo = c1;
        hi = c2;
        break;
    case CC_GE:
        c1--;
    case CC_GT:
        if (cc2 != CC_LT) {
            if (cc2 != CC_LE)
                return 0;
            c2++;
        }
        lo = c2;
        hi = c1;
        break;
    default:
        return 0;
    }
    if (lo > hi)
        return 0;
    sub = TupMakeTmpBinary(OPSUB, x->u.h.type, x, TupMakeIntConst(x->u.h.type, lo), TupInsertBefore, cmp);
    TupReplaceSrc(cmp, x, sub->u.instr.dst);
    k->u.icon.value = hi - lo;
    if (swapped) {
        TUPLE* a1 = cmp->u.instr.src;
        TUPLE* a2 = a1->u.h.next;
        cmp->u.instr.src = a2;
        a1->u.h.next = a2->u.h.next;
        a2->u.h.next = a1;
    }
    if (PogoFlag == 2) {
        char* c = (char*)br2->u.ins.x20.pogo;
        *(i64*)((char*)counts + 0x20) += *(i64*)(c + 0x20);
        *(i64*)((char*)counts + 0x28) = *(i64*)(c + 0x28);
        PogoFixCBranch(br1, 4);
    }
    cmp->u.h.type = (cmp->u.h.type & 0xfff) | 0x2000;
    br1->u.h.type = (br1->u.h.type & ~0xf) | CC_GT;
    GoptDeleteFlowArc(TupFindBlock(br2), TupFindBlock(lab2), f, 0);
    TupRemove(cmp2);
    TupRemoveBranch(br2);
    GoptRehashLexicalHelper(cmp, 0, 0, 0, 0);
    GoptRehashLexicalHelper(sub, 0, 0, 0, 0);
    return 1;
}
INL

/* ================= part 6 ================= */

/* ---- P6: 0x10b53f60 .. 0x10b562a2 (GoptUpdateAvail .. GoptSymFree) ---- */

/* A branch that is not conditional: no condition-code setter list, not OPONERROR, and not one of the WVM
 * conditional-branch opcodes (OP_FIRSTWVM+1 .. OP_LASTWVM-1 except four). Written out at every use. */
#define GOPT_WVM_UNCOND(op) ((op) <= 0x315 || (op) >= 0x477 || (op) == 0x381 || (op) == 0x399 || \
                             (op) == 0x408 || (op) == 0x409)
#define GOPT_IS_JUMP(t) ((t)->u.h.kind == TK_BRANCH && (t)->u.br.ccsetters == 0 && \
                         (t)->u.h.opcode != OPONERROR && GOPT_WVM_UNCOND((t)->u.h.opcode))
#define LEAF_SYM(l)     ((l)->u.reg.sym)
#define LABEL_TUPLE(l)  (((SSR_LABEL*)(l)->u.sym.u.ssr)->tuple)     // TK_CODEADDR leaf -> its TK_LABEL tuple

/* GoptGenSym as inlined into GoptUpdateAvail */
__forceinline static void GoptGenSymInl(SYM* s)
{
    if (!GoptDoICM)
        SbvSetBitGInl(s->key, GoptAvail);
}

/* hash var of a store's address register (`*p = ...` with p a single-def temp not yet known) */
#define GOPT_INDIR_BASE_SYM(l) ((l)->u.h.kind == TK_INDIR && \
    (!(TKBIT((l)->u.mem.base) & TK_SYMREF_MASK) || !LEAF_SYM((l)->u.mem.base)->def))

// 10b53f60 regs: t stack
void GoptUpdateAvail(TUPLE* t)
{
    SYM* dstBase;
    SYM* srcBase;
    u8 dstBaseAvail, srcBaseAvail;
    u8 genAssign;
    u8 doCse;
    TUPLE* l;

    GoptKillCnt++;
    srcBase = 0;
    if (TUP_GMARK(t) == 0x12)
        return;
    dstBase = 0;
    if (t->u.h.opcode == OPASSIGN && TUP_GMARK(t) != 1) {
        if (GOPT_INDIR_BASE_SYM(t->u.instr.dst)) {
            dstBase = LEAF_SYM(t->u.instr.dst->u.mem.base);
            dstBaseAvail = GoptIsSymAvail(dstBase);
            GoptGenSym(dstBase);
        }
        if (GOPT_INDIR_BASE_SYM(t->u.instr.src)) {
            srcBase = LEAF_SYM(t->u.instr.src->u.mem.base);
            srcBaseAvail = GoptIsSymAvail(srcBase);
            GoptGenSym(srcBase);
        }
    }

    for (l = t->u.instr.dst; l; l = l->u.h.next) {
        switch (l->u.h.kind) {
        case TK_0:
        case TK_REG:
        case TK_SYM:
            if (TUP_GMARK(t) != 1) {
                SYM* s = LEAF_SYM(l);
                if (!s->hsh || (s->gflags & 1) || TUP_GMARK(t) == 0xe)
                    GoptKillExpr(s, 0);
                else
                    GoptKillAssigns(s, 0);
                s = LEAF_SYM(l);
                if (s->kind == SK_GLOBAL || s->kind == SK_GLOBAL8 || (s->fl5 & 2)) {
                    u32 pas = SSR_FIELD(s->base->ssr, 0x5f, u32);
                    SBV* v = HshAliasSymKillVector[pas];
                    HshCleanupTypedKillVectors(pas, v);
                    SbvMinus(v, GoptAvail);
                }
            }
            break;
        case TK_INDIR:
            if (TUP_GMARK(t) != 1) {
                SBV* v = HshAliasIndirKillVector[l->u.mem.pas];
                HshCleanupTypedKillVectors(l->u.mem.pas, v);
                SbvMinus(v, GoptAvail);
            }
            GoptGenSymInl(l->u.mem.hshVar);
            break;
        case TK_REGSET:
            ICE(0x2f02);
        case TK_SYMSET: {
            SBV* v = HshAliasIndirKillVector[l->u.set.value];
            HshCleanupTypedKillVectors(l->u.set.value, v);
            SbvMinus(v, GoptAvail);
            break;
        }
        default:
            __assume(0);
        }
    }

    genAssign = 1;
    l = t->u.instr.dst;
    if (l) {
        if ((TKBIT(l) & TK_SYMREF_MASK) && LEAF_SYM(l)->hsh) {
            SYM* s = LEAF_SYM(l);
            if (TUP_GMARK(t) == 1) {
                if (!(s->gflags & 1) && (TKBIT(t->u.instr.src) & TK_SYMREF_MASK) &&
                    LEAF_SYM(t->u.instr.src)->hsh && GoptIsSymAvail(LEAF_SYM(t->u.instr.src)))
                    GoptGenSym(s);
            } else if (!(s->gflags & 1))
                GoptGenSym(s);
        } else if (dstBase) {
            u8 avail;
            if (!dstBase->def && SbvTestBit(GoptAvail, dstBase->key))
                avail = 1;
            else {
                avail = 0;
                genAssign = 0;
            }
            if (!dstBaseAvail && avail)
                SbvClrBit(GoptAvail, dstBase->key);
        }
    }
    if (t->u.instr.src && srcBase) {
        u8 avail;
        if (!srcBase->def && SbvTestBit(GoptAvail, srcBase->key))
            avail = 1;
        else {
            avail = 0;
            genAssign = 0;
        }
        if (!srcBaseAvail && avail)
            SbvClrBit(GoptAvail, srcBase->key);
    }
    if (t->u.h.opcode == OPASSIGN && genAssign && t->u.ins.x24.hashVar)
        GoptGenSymInl(t->u.ins.x24.hashVar);

    doCse = GoptDoCSE;
    if (t->u.h.kind == TK_EHINSTR || t->u.h.opcode == OPCATCHRET) {
        switch (t->u.h.opcode) {
        case OPCATCHRET:
        case 0x2e9:
        case 0x2eb:
            if (Function->flags & FUNCF_B27)
                SbvFreeList(GoptAvail);
            /* fall through */
        case 0x2d1: case 0x2d2: case 0x2d3: case 0x2d5: case 0x2d7: case 0x2d8: case 0x2e0: case 0x2e8:
            if (doCse)
                SbvFreeList(GoptAvail);
            else
                SbvMinus(HshRhsTmpAssigns, GoptAvail);
            break;
        }
    }

    /* a / b: also make a % b available (and the reverse), so a later one is a CSE */
    if (!Wvm_flag && doCse && (t->u.h.opcode == OPDIV || t->u.h.opcode == OPREM) &&
        (TKBIT(t->u.instr.dst) & TK_SYMREF_MASK) && LEAF_SYM(t->u.instr.dst)->hsh &&
        ((1 << TY_CLASS(t->u.h.type)) & 0x1e)) {
        u16 size = TY_SIZE(t->u.h.type);
        if ((size == 2 || size == 4 || (size == 8 && (Module->flags454 & MODFLAG2_DIVREM64))) &&
            TUP_GMARK(t) != 3 && TUP_GMARK(t) != 0x12 && !LoSpecialDivRem(t)) {
            for (l = t->u.instr.src; l; l = l->u.h.next)
                if ((TKBIT(l) & TK_SYMREF_MASK) && LEAF_SYM(l)->def)
                    return;
            l = t->u.instr.src;
            GoptGenSym(LEAF_SYM(TupMakeHshBinary(t->u.h.opcode == OPDIV ? OPREM : OPDIV, t->u.h.type, l,
                                                 l->u.h.next, TupInsertAfter, t)->u.instr.dst));
        }
    }
}

// 10b54440 regs: s eax
u8 GoptIsSymAvail(SYM* s)
{
    if (!s->def && SbvTestBit(GoptAvail, s->key))
        return 1;
    return 0;
}

// 10b54460 regs: s eax
__declspec(noinline) void GoptGenSym(SYM* s)
{
    SBVNODE* p;
    unsigned n;

    if (GoptDoICM)
        return;
    n = s->key;
    _ReadWriteBarrier();
    p = SbvGetOrAddNode(GoptAvail, n);
    p->bits |= BIT_masks[n & 63];
}

// 10b544a0
void GoptKillExpr(SYM* s, SYM* from)
{
    SYM* base;
    SYM* m;
    int cnt = GoptKillCnt;

    if (s->killStamp == cnt)
        return;
    if (s->killVector) {
        SbvMinus(s->killVector, GoptAvail);
        s->killStamp = cnt;
    }
    base = s->base;
    if (base != from) {
        m = base;
        do {
            if (m != s && m->offset < s->offset + s->size && s->offset < m->offset + m->size)
                GoptKillExpr(m, base);
            m = m->equivNext;
        } while (m);
    }
}

// 10b54510
static void GoptKillAssigns(SYM* s, SYM* from)
{
    SYM* base;
    SYM* m;

    if (s->killAssigns)
        SbvMinus(s->killAssigns, GoptAvail);
    base = s->base;
    if (base != from) {
        m = base;
        do {
            if (m != s && m->offset < s->offset + s->size && s->offset < m->offset + m->size)
                GoptKillAssigns(m, base);
            m = m->equivNext;
        } while (m);
    }
}

/* Leaf l of instruction t takes t's type, except for converts, leas, an address component, and a shift count. */
#define GOPT_LEAF_TAKES_TYPE(t, l) ((t)->u.h.kind == TK_INSTR && (t)->u.h.opcode != OPCONVERT && \
    (!TupIsShiftOp(t) || (l) != (t)->u.instr.src))

/* GoptCleanUp's inlined callees: TupRemoveSrc (with TupRemoveMemRefRegs; its TupRemoveSrc/TupFree stay calls),
 * TupAlloc(TK_REG) and log2, so the function can sit under NOINL like the original's other callees. */
__forceinline static void TupRemoveSrcInl(TUPLE* instr, TUPLE* l)
{
    TUPLE* p = 0;
    TUPLE* s;

    for (s = instr->u.instr.src; s; s = s->u.h.next) {
        if (s == l)
            break;
        p = s;
    }
    if (p)
        p->u.h.next = l->u.h.next;
    else
        instr->u.instr.src = l->u.h.next;
    if (TKBIT(l) & TK_MEMREF_MASK) {
        if (l->u.mem.base) {
            l->u.mem.base->u.leaf.lflags &= ~0x20;
            if (l->u.leaf.lflags2 & 0x20)
                TupFree(l->u.mem.base);
            else
                TupRemoveSrc(instr, l->u.mem.base);
            l->u.mem.base = 0;
        }
        if (l->u.mem.index) {
            l->u.mem.index->u.leaf.lflags &= ~0x20;
            if (l->u.leaf.lflags2 & 0x20)
                TupFree(l->u.mem.index);
            else
                TupRemoveSrc(instr, l->u.mem.index);
            l->u.mem.index = 0;
        }
    }
    TupFree(l);
}

__forceinline static TUPLE* TupAllocRegInl(void)
{
    TUPLE* t = TupSizeFreeList[32];

    if (t) {
        TupSizeFreeList[32] = t->u.h.next;
    } else if ((t = TupSizeFreeList[36]) == 0) {
        t = getmem(0, 32);
        t->u.h.kind = TK_REG;
        return t;
    } else {
        TupSizeFreeList[36] = t->u.h.next;
    }
    memset(t, 0, 32);
    t->u.h.kind = TK_REG;
    return t;
}

__forceinline static int log2Inl(unsigned n)
{
    int r = 0;
    while (n >>= 1)
        r++;
    return r;
}

/* GoptCleanUp: an intrinsic with a constant size operand (removed) becomes block intrinsic `to`. noBlockOp is
 * the caller's (not reset per tuple). Written out once per case, as the original has two copies. */
#define GOPT_BLOCK_INTRIN(t, to) do { \
    if (Wvm_flag && (t)->u.intrin.intrin == 0xad) \
        noBlockOp = 1; \
    else { \
        TUPLE* c_; \
        u16 size_ = 0x8000; \
        for (c_ = (t)->u.instr.src; c_; c_ = c_->u.h.next) \
            if (c_->u.h.kind == TK_ICONST) \
                break; \
        if (c_) { \
            size_ = (u16)c_->u.icon.value; \
            noBlockOp = (c_->u.leaf.lflags2 >> 3) & 1; \
            TupRemoveSrcInl((t), c_); \
        } \
        if (!noBlockOp) { \
            (t)->u.intrin.intrin = (to); \
            MscHandleBlockIntrinsic((t), size_); \
        } \
    } \
} while (0)

// 10b54570 regs: f stack
NOINL
void GoptCleanUp(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t;
    TUPLE* next;
    u8 noBlockOp;

    UninitVars = 0;
    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != end; t = next) {
        TUPLE* l;
        u8 makeTmp;

        next = t->u.h.next;
        if (t->u.ins.line) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }

        if (t->u.h.opcode == OPASSIGN || t->u.h.opcode == OPVOLATILEASSIGN) {
            if (!TupCmpLeafs(t->u.instr.dst, t->u.instr.src) && !TupQuerySideEffectHelper(t, 1)) {
                GoptRemove(t);
                continue;
            }
            if (TY_CLASS(t->u.h.type) == TYC_BLOCK || TY_CLASS(t->u.h.type) == TYC_BLOCK7) {
                t->u.h.kind = TK_MBINSTR;
                t->u.h.opcode = (TupHasVolatile(t) != 0) * 2 + OPMBASSIGN;
            } else if (PogoFlag && t->u.ins.x20.pogo && ((int*)t->u.ins.x20.pogo)[1] == 0x13)
                PogoTupRemoveBranch(t);
        }

        if (TUP_IS_INSTR(t)) {
            TUPLE* ln;
            for (l = t->u.instr.src; l; l = ln) {
                ln = l->u.h.next;
                l->u.leaf.lflags2 &= 0x7f;
                if (TKBIT(l) & TK_SYMREF_MASK) {
                    SYM* s = LEAF_SYM(l);
                    TY ty;
                    if (t->u.h.kind == TK_INSTR && !(l->u.leaf.lflags & 0x20) && t->u.h.opcode != OPCONVERT &&
                        t->u.h.opcode != OPOVCONVERT && (!TupIsShiftOp(t) || l != t->u.instr.src))
                        ty = l->u.h.type = t->u.h.type;
                    else
                        ty = l->u.h.type;
                    if (l->u.h.kind == TK_REG && s->kind == SK_TMP) {
                        TUPLE* d = s->def;
                        if (d && l->u.reg.reg->kind != SK_REG &&
                            (int)TY_SIZE(l->u.h.type) < l->u.reg.reg->size &&
                            (MdmPutShorteningConverts() || l->u.reg.reg->size == 8))
                            TupReplaceSrc(t, l, TupMakeTmpUnary(OPCONVERT, l->u.h.type, d->u.instr.dst,
                                                                TupInsertBefore, t)->u.instr.dst);
                    }
                    if (!TyCompatible(s->ty, ty))
                        l->u.reg.sym = SymMakeEquiv(s, ty, TY_SIZE(ty), 0);
                } else if (l->u.h.kind == TK_ICONST) {
                    TY ty;
                    int shift;
                    i64 v;
                    if (GOPT_LEAF_TAKES_TYPE(t, l))
                        ty = t->u.h.type;
                    else
                        ty = l->u.h.type;
                    v = l->u.icon.value;
                    shift = (8 - TY_SIZE(ty)) * 8;
                    if ((ty & 0xf000) == 0x2000)
                        v &= 0xffffffffffffffffui64 >> shift;
                    else
                        v = (v << shift) >> shift;
                    l->u.icon.value = v;
                    l->u.h.type = ty;
                } else if ((TKBIT(l) & TK_MEMREF_MASK) && GOPT_LEAF_TAKES_TYPE(t, l))
                    l->u.h.type = t->u.h.type;
            }
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                l->u.leaf.lflags2 &= 0x7f;
                if (l->u.h.kind == TK_SYM) {
                    SYM* s = LEAF_SYM(l);
                    if (s->hsh && !TyCompatible(s->ty, l->u.h.type))
                        l->u.reg.sym = SymMakeEquiv(s, l->u.h.type, TY_SIZE(l->u.h.type), 0);
                }
            }
        }

        /* an x87 side effect on a temp assigned from memory: move the value as an integer of the same size */
        if (t->u.h.opcode == OPSIDEEFFECT && (t->u.h.type & 0xf000) == 0x5000) {
            l = t->u.instr.src;
            if (l && (TKBIT(l) & TK_SYMREF_MASK)) {
                TUPLE* d = LEAF_SYM(l)->def;
                if (d && d->u.h.opcode == OPASSIGN) {
                    TUPLE* v = d->u.instr.src;
                    TY ty = (v->u.h.type & 0xfff) | 0x2000;
                    SYM* s;
                    TUPLE* r;
                    TUPLE* a;
                    if (v->u.h.kind == TK_SYM)
                        v->u.reg.sym = SymMakeEquiv(v->u.reg.sym, ty, TY_SIZE(ty), 0);
                    v->u.h.type = ty;
                    s = SymMakeTmpReg(ty);
                    r = TupAlloc(TK_REG);
                    r->u.reg.sym = s;
                    r->u.reg.reg = s;
                    r->u.h.opcode = OPREG;
                    r->u.h.type = ty;
                    a = TupMakeUnary(OPASSIGN, ty, r, v, TupInsertBefore, t);
                    LEAF_SYM(r)->def = a;
                    TupReplaceSrc(t, t->u.instr.src, a->u.instr.dst);
                    t->u.h.type = ty;
                    GoptRemove(d);
                }
            }
        }

        if (BottomOpt && t->u.h.kind == TK_INTRINSIC && t->u.intrin.intrin == 0x6eb) {
            t->u.h.kind = TK_CALL;
            t->u.h.opcode = OPCALL;
        }

        /* give a ?: or a side-effecting intrinsic whose result is a multi-def temp a fresh single-def temp */
        makeTmp = 0;
        if (t->u.h.kind == TK_QUESTION && (l = t->u.instr.dst) != 0 &&
            (!(TKBIT(l) & TK_SYMREF_MASK) || !LEAF_SYM(l)->def))
            makeTmp = 1;
        if ((t->u.h.kind == TK_INTRINSIC && (l = t->u.instr.dst) != 0 && (TKBIT(l) & TK_SYMREF_MASK) &&
             !LEAF_SYM(l)->def && !Wvm_flag &&
             (TupQuerySideEffectHelper(t, 1) || t->u.intrin.intrin == 0xa2 || t->u.intrin.intrin == 0xa1 ||
              t->u.intrin.intrin == 0xa0 || t->u.intrin.intrin == 0x9f || t->u.intrin.intrin == 0x5f7 ||
              t->u.intrin.intrin == 0x5f8 || t->u.intrin.intrin == 0x5f5 || t->u.intrin.intrin == 0x5f6)) ||
            makeTmp) {
            TUPLE* dst = t->u.instr.dst;
            TY ty = dst->u.h.type;
            SYM* s = SymAlloc(SK_TMP);
            u8 align;
            TUPLE* r;
            s->ty = ty;
            s->size = TY_SIZE(ty);
            s->kind = SK_TMP;
            s->base = s;
            if (TY_SIZE(ty))
                align = (u8)(log2Inl(TY_SIZE(ty) * 2 - 1) + 1);
            else
                align = (u8)(log2Inl(8) + 1);
            if ((TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7) && ((i64)1 << (align - 1)) > 8)
                align = (u8)(log2Inl(8) + 1);
            s->alignCode = align;
            r = TupAllocRegInl();
            r->u.h.type = ty;
            r->u.h.opcode = OPREG;
            r->u.reg.sym = s;
            r->u.reg.reg = s;
            next = TupMakeUnary(OPASSIGN, dst->u.h.type, dst, r, TupInsertAfter, t);
            TupReplaceDst(t, dst, r);
            LEAF_SYM(r)->def = t;
            if (t->u.h.iflags & 0x80)
                LEAF_SYM(r)->fl6 |= 0x40;
        }

        /* memset / memcpy intrinsics with a constant size become block moves */
        if (t->u.h.kind == TK_INTRINSIC) {
            switch (t->u.intrin.intrin) {
            case 0xac:
                GOPT_BLOCK_INTRIN(t, 0x96);
                break;
            case 0xad:
                GOPT_BLOCK_INTRIN(t, 0x97);
                break;
            }
        }

        /* a / b followed by a % b (or the reverse) on the same operands: one OPDIVREM */
        if (!Wvm_flag) {
            TUPLE* n = t->u.h.next;
            if (((t->u.h.opcode == OPREM && n->u.h.opcode == OPDIV) ||
                 (t->u.h.opcode == OPDIV && n->u.h.opcode == OPREM)) &&
                t->u.h.type == n->u.h.type &&
                (TY_SIZE(t->u.h.type) != 8 || (Module->flags454 & MODFLAG2_DIVREM64)) &&
                !TupCmpLeafs(t->u.instr.src, n->u.instr.src) &&
                !TupCmpLeafs(t->u.instr.src->u.h.next, n->u.instr.src->u.h.next)) {
                TUPLE* quo;
                TUPLE* rem;
                if (t->u.h.opcode == OPREM) {
                    rem = t->u.instr.dst;
                    quo = t->u.h.next->u.instr.dst;
                } else {
                    quo = t->u.instr.dst;
                    rem = t->u.h.next->u.instr.dst;
                }
                if ((TKBIT(quo) & TK_SYMREF_MASK) && LEAF_SYM(quo)->def)
                    TupChangeSDSUtoSDMU(LEAF_SYM(quo)->def);
                else
                    LEAF_SYM(quo)->fl7 |= 4;
                if ((TKBIT(rem) & TK_SYMREF_MASK) && LEAF_SYM(rem)->def)
                    TupChangeSDSUtoSDMU(LEAF_SYM(rem)->def);
                else
                    LEAF_SYM(rem)->fl7 |= 4;
                t->u.h.opcode = OPDIVREM;
                t->u.instr.dst = quo;
                quo->u.h.next = rem;
                rem->u.h.next = 0;
                next = t->u.h.next->u.h.next;
                t->u.h.next->u.instr.dst = 0;
                n = t->u.h.next;
                n->u.ins.prev->u.h.next = n->u.h.next;
                n->u.h.next->u.ins.prev = n->u.ins.prev;
                TupFree(n);
            }
        }
    }
}

INL

// 10b54f80 regs: s eax (live = GoptLoopLiveIn, dead = GoptLoopDeadIn folded by LTCG)
int GoptEquivClassIsLive(SYM* s, SBV* live, SBV* dead)
{
    SYM* base;
    SYM* m;

    if (SbvTestBit(live, s->key))
        return 1;
    base = s->base;
    m = base;
    do {
        if (m != s && m->offset < s->offset + s->size && s->offset < m->offset + m->size &&
            SbvTestBit(live, m->key)) {
            /* a live overlapping member: live unless dead-in covers every byte of the class */
            int size = base->size;
            if (size <= 32) {
                u32 bytes = 0xffffffff;
                for (m = base; m; m = m->equivNext) {
                    if (SbvTestBitInl(dead, m->key)) {
                        int i;
                        for (i = m->offset; i < m->offset + m->size; i++)
                            bytes &= ~(1 << i);
                    }
                }
                if (!(bytes & ((1 << size) - 1)))
                    return 0;
            }
            return 1;
        }
        m = m->equivNext;
    } while (m);
    return 0;
}

// 10b55080 regs: stack (5 arguments; the 15.00 signature has 6, one unused)
u8 GoptCompareSpecialCase(TUPLE* cmp, i64* pb2, i64* pa, unsigned __int64* pb, unsigned __int64* unused,
                          u8* pSigned)
{
    TUPLE* s0 = cmp->u.instr.src;
    TUPLE* s1 = s0->u.h.next;
    u8 found = 0;
    u8 sgn;
    i64 a, b, c;
    TUPLE* use;
    TUPLE* dummy;
    u8 cc;

    if (((cmp->u.h.type & 0xf000) != 0x5000 || !(Module->flags454 & MODFLAG2_B4)) && !TupCmpLeafs(s0, s1)) {
        /* x cmp x */
        a = 1;
        b = 1;
        c = 1;
        sgn = TY_CLASS(cmp->u.h.type) == TYC_FLOAT ? 1 : TY_CLASS(cmp->u.h.type) == TYC_INT;
        found = 1;
        goto out;
    }
    if (s0->u.h.kind == TK_FCONST && s1->u.h.kind == TK_FCONST) {
        int r;
        use = TupFindUseSym(cmp, LEAF_SYM(cmp->u.instr.dst), &dummy);
        cc = use->u.h.kind == TK_QUESTION ? use->u.q.cc : use->u.h.type & 0xf;
        sgn = 0;
        switch (cc) {
        case CC_EQ:
        case CC_NE:
            a = _FMcompare(s0->u.fcon.value, 1, s1->u.fcon.value);
            b = 1;
            c = 1;
            found = 1;
            goto out;
        case CC_LT:
            r = _FMcompare(s0->u.fcon.value, 2, s1->u.fcon.value);
            a = r;
            b = c = (r == 0);
            found = 1;
            goto out;
        case CC_GT:
            r = _FMcompare(s0->u.fcon.value, 5, s1->u.fcon.value);
            b = c = r;
            a = r == 0;
            found = 1;
            goto out;
        case CC_LE:
            r = _FMcompare(s0->u.fcon.value, 4, s1->u.fcon.value);
            b = c = r;
            a = r == 0;
            found = 1;
            goto out;
        case CC_GE:
            r = _FMcompare(s0->u.fcon.value, 3, s1->u.fcon.value);
            a = r;
            b = c = (r == 0);
            found = 1;
            goto out;
        }
    }

    s0 = cmp->u.instr.src;
    if (s0->u.h.kind == TK_DATAADDR) {
        if (s1->u.h.kind == TK_ICONST && s1->u.icon.value == 0) {
            /* &x cmp 0 */
            sgn = 0;
            GoptGetCondCode(cmp);
            a = 1;
            b = 0;
            c = 0;
            found = 1;
            goto out;
        }
        if (s0->u.h.next->u.h.kind == TK_DATAADDR) {
            SYM* x = LEAF_SYM(s0);
            SYM* y = LEAF_SYM(s0->u.h.next);
            if (x->base == y->base) {
                /* &x.f cmp &x.g */
                sgn = 0;
                GoptGetCondCode(cmp);
                a = x->offset;
                b = y->offset;
                c = y->offset;
                found = 1;
                goto out;
            }
            if ((x->kind == SK_TMP || x->kind == SK_AUTO || x->kind == SK_PARAM || x->kind == SK_TA ||
                 y->kind == SK_TMP || y->kind == SK_AUTO || y->kind == SK_PARAM || y->kind == SK_TA) &&
                x->base->offset <= x->offset && x->offset + x->size <= x->base->offset + x->base->size &&
                x->offset != x->base->size &&
                y->base->offset <= y->offset && y->offset + y->size <= y->base->offset + y->base->size &&
                y->offset != y->base->size) {
                /* two different frame objects: never equal */
                cc = GoptGetCondCode(cmp);
                if (cc == CC_EQ || cc == CC_NE) {
                    sgn = 0;
                    a = 0;
                    b = 1;
                    c = 1;
                    found = 1;
                    goto out;
                }
            }
        }
    }

    /* unsigned x < 0, x >= 0, 0 > x, 0 <= x */
    if ((cmp->u.h.type & 0xf000) != 0x2000)
        return found;
    sgn = 0;
    use = TupFindUseSym(cmp, LEAF_SYM(cmp->u.instr.dst), &dummy);
    cc = use->u.h.kind == TK_QUESTION ? use->u.q.cc : use->u.h.type & 0xf;
    switch (cc) {
    case CC_LT:
    case CC_GE:
        if (s1->u.h.kind != TK_ICONST || s1->u.icon.value != 0)
            return found;
        a = 1;
        b = 0;
        c = 0;
        break;
    case CC_GT:
        if (s0->u.h.kind != TK_ICONST || s0->u.icon.value != 0)
            return found;
        a = 0;
        b = 1;
        c = 1;
        break;
    case CC_LE:
        if (s0->u.h.kind != TK_ICONST || s0->u.icon.value != 0)
            return found;
        a = 0;
        b = 1;
        c = 1;
        break;
    default:
        return found;
    }
    found = 1;
out:
    *pa = a;
    *pb = b;
    *pb2 = c;
    *pSigned = sgn;
    return found;
}
// 10b55460 regs: stack
NOINL
void GoptConstantFoldCompareBlk(BLOCK* b, FUNC* f, int doCprop)
{
    int needConstAssign = 1;
    int cmpBranch;
    int folded;
    TUPLE* last;
    TUPLE* lastCmp;
    GREDGE* e;
    GREDGE* enext;

    if (PogoFlag == 1)
        return;
    cmpBranch = 0;
    if (!(f->flags & 0x100) && !(f->entry->flags & 0x1000))
        needConstAssign = 0;
    folded = 0;
    last = TupFindPrevLabelOrInstrBB(b->end);
    if (!last) {
        if (needConstAssign)
            return;
    } else {
        u32 op = last->u.h.opcode;
        if (op == OPONERROR)
            return;
        if (last->u.h.kind == TK_BRANCH && (last->u.br.ccsetters || !GOPT_WVM_UNCOND(op)) &&
            TupHasBranchLabel(last)) {
            if (PogoFlag == 2 && !PogoBranchIsLive(last))
                return;
            lastCmp = LEAF_SYM(last->u.instr.src->u.h.next)->def;
            if (lastCmp && lastCmp->u.h.opcode == OPCMP && lastCmp->u.instr.src->u.h.kind != TK_INDIR &&
                lastCmp->u.instr.src->u.h.next->u.h.kind != TK_INDIR)
                cmpBranch = 1;
        }
        if (needConstAssign) {
            if (op != OPASSIGN) {
                if (op != OPGOTO)
                    return;
                last = last->u.ins.prev;
                if (last->u.h.opcode != OPASSIGN)
                    return;
            }
            if (last->u.instr.dst->u.h.kind != TK_SYM)
                return;
            if (!(TKBIT(last->u.instr.src) & 0x380))
                return;
        }
    }
    if (!cmpBranch && !doCprop)
        return;

    for (e = b->n.succs; e; e = enext) {
        GREDGE* arc = e;
        BLOCK* dst = (BLOCK*)e->dst;
        TUPLE* load;
        TUPLE* cmp;
        TUPLE* s0;
        TUPLE* s1;
        TUPLE* use;
        TUPLE* nc;
        TUPLE* br;
        enext = e->next_succ;
        if ((BLOCK*)b->n.next == dst && !Speed)
            continue;
        cmp = GoptFindNextCompareInstr(&dst, &load, 0);
        if (!cmp || cmp->u.h.opcode != OPCMP || dst->number < b->number)
            continue;
        if (b->loop != dst->loop && (!b->loop || LgIsParentLoop(b->loop, dst->loop)))
            continue;
        s0 = cmp->u.instr.src;
        s1 = s0->u.h.next;
        if (needConstAssign && (s0->u.h.kind != TK_SYM || !(TKBIT(s1) & 0x380) ||
                                LEAF_SYM(s0) != LEAF_SYM(last->u.instr.dst)))
            continue;
        if (s0->u.h.kind == TK_SYM && (s0->u.leaf.lflags & 0x40))
            continue;
        if (s1->u.h.kind == TK_SYM && (s1->u.leaf.lflags & 0x40))
            continue;
        use = TupFindUseSym(cmp, LEAF_SYM(cmp->u.instr.dst), 0);
        if (!use || GoptSideEffectsInRange(cmp, use) || use->u.h.kind == TK_QUESTION)
            continue;
        if (load) {
            TUPLE* ld = load->u.instr.dst;
            if (!(TKBIT(ld) & TK_SYMREF_MASK) || !LEAF_SYM(ld)->hsh || TupCmpLeafs(ld, cmp->u.instr.src))
                continue;
            s0 = load->u.instr.src;
        }

        /* a scratch copy of the compare and its branch, to fold or match */
        nc = TupMakeTmpCompare(OPCMP, cmp->u.h.type, s0, s1, 0, 0);
        br = TupMakeBranch(OPBRANCH, use->u.h.type & 0xf, LABEL_TUPLE(use->u.instr.src), nc->u.instr.dst, nc, 0, 0);
        nc->u.h.next = br;
        br->u.ins.prev = nc;
        ((u8*)&br->u.h.type)[1] ^= (((u8*)&use->u.h.type)[1] ^ ((u8*)&br->u.h.type)[1]) & 1;

        if (doCprop && GoptCopyPropagation(nc)) {
            u32 ab[6];              /* r0=ab[0..1], x=ab[2..3], y=ab[4..5]: 4-byte aligned */
            u8 sgn;
            folded = 1;
            if (!GoptCompareSpecialCase(nc, (i64*)&ab[0], (i64*)&ab[2], (u64*)&ab[4], 0, &sgn)) {
                TUPLE* c = nc->u.instr.src;
                if (c->u.h.kind != TK_ICONST || (c->u.h.next && c->u.h.next->u.h.kind != TK_ICONST))
                    goto notConst;
                *(i64*)&ab[2] = c->u.icon.value;
                *(i64*)&ab[0] = *(i64*)&ab[2];
                *(i64*)&ab[4] = c->u.h.next ? c->u.h.next->u.icon.value : 0;
                sgn = (nc->u.h.type & 0xf000) == 0x1000;
            }
            enext = (GREDGE*)GoptRedirectConstantCompareJump(f, (ARC*)arc, use,
                GoptIntCmpEval(*(i64*)&ab[0], *(i64*)&ab[4], cmp->u.h.type & 0xfff, sgn, use->u.h.type & 0xf), dst, load);
        } else {
            if (folded) {
notConst:
                if (load && SbvTestBit(dst->availOut, LEAF_SYM(load->u.instr.dst)->key))
                    goto done;
            }
            if (cmpBranch && !GoptSideEffectsInRange(lastCmp, last)) {
                int match = 0;
                u32 inv = ((u8*)&br->u.h.type)[1] & 1;
                u8 cc = br->u.h.type & 0xf;
                if (nc->u.h.type == lastCmp->u.h.type || cc == CC_NE || cc == CC_EQ) {
                    if (!TupCmpLeafs(nc->u.instr.src, lastCmp->u.instr.src) &&
                        !TupCmpLeafs(nc->u.instr.src->u.h.next, lastCmp->u.instr.src->u.h.next))
                        goto same;
                    if (!TupCmpLeafs(nc->u.instr.src, lastCmp->u.instr.src->u.h.next) &&
                        !TupCmpLeafs(nc->u.instr.src->u.h.next, lastCmp->u.instr.src))
                        goto reversed;
                }
                if (load) {
                    if (!TupCmpLeafs(cmp->u.instr.src, lastCmp->u.instr.src) &&
                        !TupCmpLeafs(cmp->u.instr.src->u.h.next, lastCmp->u.instr.src->u.h.next))
                        goto same;
                    if (!TupCmpLeafs(cmp->u.instr.src, lastCmp->u.instr.src->u.h.next) &&
                        !TupCmpLeafs(cmp->u.instr.src->u.h.next, lastCmp->u.instr.src))
                        goto reversed;
                }
                goto check;
reversed:
                cc = TupCCReverse[cc];
same:
                match = 1;
check:
                if (PogoFlag == 2 && !PogoBranchIsLive(last))
                    return;
                if (match) {
                    u8 taken;
                    u8 lcc = last->u.h.type & 0xf;
                    TUPLE* lab;
                    if (cc == lcc && ((cmp->u.h.type & 0xf000) != 0x5000 || cc == CC_NE || cc == CC_EQ ||
                                      inv == (((u8*)&last->u.h.type)[1] & 1u)))
                        taken = 1;
                    else {
                        if (cc != TupCCInverse[lcc] ||
                            ((cmp->u.h.type & 0xf000) == 0x5000 && cc != CC_NE && cc != CC_EQ &&
                             inv == (((u8*)&last->u.h.type)[1] & 1u)))
                            goto done;
                        taken = 0;
                    }
                    lab = ((BLOCK*)arc->dst)->first->u.h.next;
                    if (lab->u.h.kind != TK_LABEL || LABEL_TUPLE(last->u.instr.src) != lab)
                        taken = !taken;
                    enext = (GREDGE*)GoptRedirectConstantCompareJump(f, (ARC*)arc, use, taken, dst, 0);
                }
            }
        }
done:
        TupFree(nc);
        TupFree(br);
    }

    if (GoptConstantCompareBlkList) {
        FgCorrectDominatorsGraph(f->fg);
        while (GoptConstantCompareBlkList) {
            GOPTLIST* n = GoptConstantCompareBlkList;
            BLOCK* blk = (BLOCK*)n->data;
            GoptConstantCompareBlkList = n->next;
            n->next = GoptListNextAvail;
            GoptListNextAvail = n;
            GoptDeleteFlowArc(0, blk, f, 0);
        }
    }
}

INL

/* FgAddArc as inlined here */
__forceinline static ARC* FgAddArcInl(FUNC* f, BLOCK* src, BLOCK* dst)
{
    FGRAPH* fg = f->fg;
    ARC* a = (ARC*)fg->g.edge_free;
    if (!a)
        a = (ARC*)getmem(fg->g.heap, fg->g.edge_size);
    else
        fg->g.edge_free = a->e.next_succ;
    a->e.next_succ = src->n.succs;
    a->e.next_pred = dst->n.preds;
    a->e.dst = &dst->n;
    a->e.src = &src->n;
    src->n.succs = &a->e;
    dst->n.preds = &a->e;
    a->f10 = 0;
    a->count_valid = 0;
    a->count = 0;
    a->number = -1;
    return a;
}

// 10b55b20 regs: stack
NOINL
ARC* GoptRedirectConstantCompareJump(FUNC* f, ARC* arc, TUPLE* br, int taken, BLOCK* blk, TUPLE* load)
{
    BLOCK* src = (BLOCK*)arc->e.src;
    BLOCK* old = (BLOCK*)arc->e.dst;
    TUPLE* oldLabel = old->first->u.h.next;
    TUPLE* lab;
    TUPLE* end;
    TUPLE* p;
    int isSwitch;
    ARC* a;
    u8 retarget = 1;

    /* the label the folded branch goes to */
    if (taken)
        lab = LABEL_TUPLE(br->u.instr.src);
    else {
        TUPLE* nx = br->u.h.next;
        if (GOPT_IS_JUMP(nx))
            lab = LABEL_TUPLE(nx->u.instr.src);
        else {
            lab = nx->u.h.next;
            if (lab->u.h.kind != TK_LABEL) {
                SSR_LABEL* s;
                if (br->u.ins.line) {
                    LineOffset = br->u.ins.line;
                    LineNumber = f->baseLine + LineOffset;
                }
                s = newlabel();
                lab = TupAlloc(TK_LABEL);
                lab->u.h.opcode = OPLABEL;
                lab->u.ins.x24.label = s;
                s->tuple = lab;
                lab->u.ins.line = 0;
                nx = br->u.h.next;
                lab->u.h.next = nx->u.h.next;
                nx->u.h.next = lab;
                lab->u.ins.prev = nx;
                lab->u.h.next->u.ins.prev = lab;
                lab->u.ins.x20.bb = (BLOCK*)blk->n.next;
            }
        }
    }

    /* the jump at the end of src to change, or a new one */
    end = src->end;
    p = TupFindPrevLabelOrInstrBB(end);
    isSwitch = 0;
    if (!p)
        goto makeJump;
    if (GOPT_IS_JUMP(p)) {
        TUPLE* q = TupFindPrevInstrBB(p);
        if (LABEL_TUPLE(p->u.instr.src) != oldLabel) {
            if (q->u.h.opcode == OPLOAD)
                q = TupFindPrevInstrBB(q);
            p = q;
        } else if (q && q->u.h.kind == TK_BRANCH && !GOPT_IS_JUMP(q) && LABEL_TUPLE(q->u.instr.src) == oldLabel)
            p = q;
    } else if (TKBIT(p) & ((1 << TK_BRANCH) | (1 << TK_SWITCH))) {
        if (p->u.h.kind == TK_BRANCH && !GOPT_IS_JUMP(p) && LABEL_TUPLE(p->u.instr.src) != oldLabel)
            goto makeJump;
        if (p->u.h.kind == TK_SWITCH) {
            isSwitch = 1;
            if (load) {
                TUPLE* c = TupCopy(load);
                c->u.ins.prev = p->u.ins.prev;
                p->u.ins.prev = c;
                c->u.h.next = p;
                c->u.ins.prev->u.h.next = c;
                load = 0;
            }
            if (p->u.sw.deflt != oldLabel) {
                TUPLE* cs;
                for (cs = p->u.sw.cases; cs && cs->u.cs.label != oldLabel; cs = cs->u.h.next)
                    ;
            }
        }
    } else {
        TUPLE* q;
makeJump:
        for (q = end->u.h.next; q && !TUP_IS_INSTR(q); q = q->u.h.next)
            ;
        if (q->u.ins.line) {
            LineOffset = q->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        p = TupMakeBranch(Wvm_flag ? OPGOTO : 0x10, 0, lab, 0, 0, TupInsertBefore, end);
        retarget = 0;
    }

    if (PogoFlag == 2)
        PogoFgFixRedirectedCompare(br, p, retarget == 0, lab == LABEL_TUPLE(br->u.instr.src));
    if (load) {
        TUPLE* c = TupCopy(load);
        c->u.ins.prev = p->u.ins.prev;
        p->u.ins.prev = c;
        c->u.h.next = p;
        c->u.ins.prev->u.h.next = c;
    }
    if (retarget)
        TupReplaceBranchTarget(p, lab, 1);
    if (old == lab->u.ins.x20.bb)
        return (ARC*)arc->e.next_succ;

    /* move the flow arc(s) src -> old to src -> the label's block */
    for (a = FgFindArc(src, old); a; a = FgFindArc(src, old)) {
        GrDeleteEdgeInl(&f->fg->g, &a->e);
        a = FgAddArcInl(f, src, lab->u.ins.x20.bb);
        {
            GOPTLIST* n;
            if (!GoptListNextAvail)
                GoptListAllocInl();
            n = GoptListNextAvail;
            GoptListNextAvail = n->next;
            n->data = old;
            n->next = GoptConstantCompareBlkList;
            GoptConstantCompareBlkList = n;
        }
        if (!isSwitch)
            break;
    }
    return a;
}

INL

// 10b55fe0 regs: pb edi, rest stack
TUPLE* GoptFindNextCompareInstr(BLOCK** pb, TUPLE** pload, i64 count)
{
    TUPLE* t = (*pb)->first;
    unsigned jumps = 0;

    *pload = 0;
    for (;;) {
        for (t = t->u.h.next; t; t = t->u.h.next) {
            if (TUP_IS_INSTR(t))
                goto instr;
            if (t->u.h.kind == TK_BLOCK)
                break;
        }
        /* fall into the next block */
        if (count && (*pb)->count >= count)
            (*pb)->count -= count;
        *pb = (BLOCK*)(*pb)->n.next;
        if (!*pb)
            return 0;
        t = (*pb)->first;
        continue;
instr:
        if (GOPT_IS_JUMP(t) && t->u.instr.src->u.h.kind == TK_CODEADDR &&
            t->u.instr.src->u.sym.u.ssr->cls == 3 && LABEL_TUPLE(t->u.instr.src)) {
            if (!(t->u.h.iflags & 8)) {
                /* follow the jump */
                if (count && (*pb)->count >= count)
                    (*pb)->count -= count;
                t = LABEL_TUPLE(t->u.instr.src);
                *pb = t->u.ins.x20.bb;
                if (++jumps > 10)
                    return t;
            }
        } else if (t->u.h.opcode == OPLOAD) {
            if (*pload)
                return t;
            *pload = t;
        } else if (TUP_GMARK(t) != 1 && TUP_GMARK(t) != 2 && TUP_GMARK(t) != 0x12)
            return t;
    }
}

// 10b56150 regs: b eax
NOINL
void GoptConstantReturnBlk(BLOCK* b, FUNC* f)
{
    TUPLE* t = TupFindPrevLabelOrInstrBB(b->end);
    TUPLE* v;
    GREDGE* e;

    if (!t)
        return;
    if (GOPT_IS_JUMP(t))
        t = TupFindPrevLabelOrInstrBB(t);
    if (!t || t->u.h.kind != TK_RETURN)
        return;
    v = t->u.instr.src;
    if (TKBIT(v) & 0x380)
        return;
    if (TY_CLASS(v->u.h.type) != TYC_BLOCK && TY_CLASS(v->u.h.type) != TYC_BLOCK7 &&
        !ItfKilledInRange(b->first, t->u.ins.prev, v)) {
        /* is the returned value the same constant on every incoming path? */
        for (e = b->n.preds; e; e = e->next_pred) {
            TUPLE* a;
            GoptAvail = ((BLOCK*)e->src)->availOut;
            a = TupMakeTmpUnary(OPASSIGN, v->u.h.type, v, 0, 0);
            if (!GoptCopyPropagation(a) || !(TKBIT(a->u.instr.src) & 0x380)) {
                TupFree(a);
                break;
            }
            TupFree(a);
        }
        if (!e)
            return;
    }
    GoptHasConstantReturnValues = 0;
}
INL

// 10b56280
u8 GoptMarkNodesDontUse4CSE(TUPLE* t, int* unused)
{
    if (TUP_GMARK(t) == 0x12)
        return 1;
    TUP_GMARK(t) = 0x12;
    return 0;
}

// 10b56290 regs: s eax
__declspec(noinline) void GoptSymFree(SYM* s)
{
    if (!s->kills && !s->killVector)
        SymFree(s);
}
