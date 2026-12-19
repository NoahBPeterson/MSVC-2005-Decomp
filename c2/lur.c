// c2.dll lur.obj (F:\SP\vctools\compiler\utc\src\P2\lur.c): loop unrolling. First draft; per-function status in lur.md.
// Spec: docs/c2/loopopt.md (the loop optimiser; no lur spec yet). Functions in original address order.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4028 4142 4244 4267 4101)
#define ICE_FILE C2_SRCDIR L"lur.c"

// ---- types (il.h / opt.h) -----------------------------------------------------------------------------------

#define LOOP_LUR(l)     (*(LUR**)&(l)->f40)         // il.h LOOP.f40 [C]
#define LOOP_SECIV(l)   (*(CONS_CELL**)&(l)->f44)   // il.h LOOP.f44 [C]
#define LOOP_LIMIT(l)   (*(TUPLE**)&(l)->f48)       // il.h LOOP.f48 [C] loop-limit leaf (LurLoopIsOneIfIteration)
// il.h FUNC: pragstat is already named; flags is FUNC.flags. LOOP.flags bit1 = single-entry natural loop [I]

// ---- added with the second half of the module (opt.h / lur.obj) --------------------------------------------------

static TUPLE* lurBackEdge;
static TUPLE* lurExitLabelTup;

// ---- lur.obj prototypes (opt.h) ----------------------------------------------------------------------------------

// 10b8d670
void __fastcall LurUnroll(FUNC* f)
{
    int changed;

    if (PogoFlag == 2) {
        LurPogoMinTotalCount = *(i64*)((char*)PogoDbHdr + 0x48) / 3;
        if (LurPogoMinTotalCount > 1000000)
            LurPogoMinTotalCount = 1000000;
    } else {
        LurPogoMinTotalCount = 0;
    }
    LurLoopLevel = 0;
    FgFindForwardPostDominators(f);
    SsaSetContainingBlocks(f);
    changed = LurClassifyNests(f, f->loops);
    if (!changed) {
        LurEndUnroll(f, 0);
        SsaClearContainingBlocks(f);
        return;
    }
    LurIntermediateInterfInfo(f->loops);
    LurBlockMoveInit(f->loops);
    LurNullOutIvInformation(f->loops);
    SsaColor(f);
    LurClearVisited(f);
    if (PogoFlag == 2)
        PogoLurPrep(f);
    LurUnrollNests(f, f->loops);
    LurEndUnroll(f, 1);
    LineOffset = 0;
}

// 10b8d750: after unrolling, rebuild the flow graph
// the original's inlined loop clears u28.cpropNext on every live SYM at this point.
static __forceinline void LurSymClearCprop(void)
{
    SYMPOOL* p;
    SYM* s;

    for (p = BESymTab->poolHead; p; p = p->next)
        for (s = p->slot; s < p->bump; s++)
            if (s->kind != SK_FREE)
                s->u28.cpropNext = 0;
}

void __fastcall LurEndUnroll(FUNC* f, int changed)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* nxt;
    TUPLE* stop;
    int n;

    if (changed) {
        LurSymClearCprop();
        if (PogoFlag == 2)
            PogoDontAnnotateFG = 1;
        FgBuildFlowGraph(f);
        FgThreadDFOAndFreeDeadCode(f);
        n = 0;
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
            b->number = n++;
        if (n > 0x7ffffffe) {
            MultiByteToWideChar(0xfde9, 0, *(char**)((char*)f->entry + 4), -1, Tmp_wbufname, 0x1020);
            fatal(0x35, Tmp_wbufname);
        }
        FgBlockCount = n;
        FgFindDominatorsGraph(f->fg);
        LgBuildLoopGraph(f, 0);
        if (PogoFlag == 2) {
            PogoDontAnnotateFG = 0;
            PogoFlakyCounts = 1;
            PogoCountCheckFailed = 0;
            if (PogoHaveCounts) {
                if (PogoFirstAnnotation)
                    FIntrinsicBranchRedirection = 0;
                PogoFgAnnotationPropagation(f);
            }
        }
        stop = ((BLOCK*)f->fg->g.last)->end;
        for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != stop; t = nxt) {
            nxt = t->u.h.next;
            if (t->u.ins.line) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            OptInstrExpr(t);
        }
        freelst(&Pools[7]);
        GoptSingleUseCopyPropCandidates = SbvCreateInl(7);
        for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t; t = t->u.h.next) {
            if (t->u.h.opcode == OPASSIGN && t->u.instr.dst->u.h.kind == TK_SYM) {
                SYM* base = t->u.instr.dst->u.sym.u.sym->base;
                if (base->base->ssr)
                    SbvSetBitInl(base->key, GoptSingleUseCopyPropCandidates);
            }
        }
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
                if (t->u.h.iflags & 1)
                    t->u.ins.x24.hashVar = 0;
    }
    {
        SBV* v = LurSsaHoldingInitValues;
        if (v)
            SbvFreeInl(v);
    }
    LurSsaHoldingInitValues = 0;
    SsaOptimizeEnd(f);
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
            ((u8*)t)[0x1c] = 0;
    freememInl(0x15);
    freememInl(0x16);
    freememInl(0x17);
}

// 10b8db00: should the loop unroller run (regs: f edx)
int __fastcall LurWorthIt(FUNC* f)
{
    if (!(Module->flags454 & 8) && PogoFlag != 1 && Speed != 0 && f->loops != 0) {
        LurPeelCnt = 0;
        LurFixedCnt = 0;
        LurModuloDoCnt = 0;
        LurCompletelyCnt = 0;
        LurUnrollCompletely = 1;
        LurUnrollFixedAmount = 1;
        LurUnrollReductions = 0;
        LurUnrollDoWhileLoops = 0;
        LurUnrollWhileLoops = 0;
        LurPerformPreProcessDoWhile = 0;
        LurMultipleExitLoops = 1;
        LurPerformIvRenaming = 1;
        LurPeelLoops = 0;
        LurUnrollModuloDoLoops = 1;
        return 1;
    }
    return 0;
}

// 10b8db80: clear the per-tuple mark byte (+0x1c) of every tuple in the function
void __fastcall LurClearVisited(FUNC* f)
{
    BLOCK* b;
    TUPLE* t;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
            ((u8*)t)[0x1c] = 0;
}

// 10b8dbc0: innermost loops: mark their IV symbols (gflags bit 0) for the interference builder
void __fastcall LurIntermediateInterfInfo(LOOP* loop)
{
    CONS_CELL* c;
    TUPLE* iv;

    for (; loop; loop = loop->next) {
        LurIntermediateInterfInfo(loop->child);
        if (!loop->child && LOOP_LUR(loop) && (iv = LOOP_LUR(loop)->iv) != 0) {
            iv->u.reg.sym->gflags |= 1;
            iv->u.reg.sym->base->gflags |= 1;
            for (c = LOOP_SECIV(loop); c; c = c->next)
                c->iv->u.reg.sym->gflags |= 1;
        }
    }
}

// 10b8dc20
void __fastcall LurBlockMoveInit(LOOP* loop)
{
    for (; loop; loop = loop->next) {
        LurBlockMoveInit(loop->child);
        if (LOOP_LUR(loop) && LurPreferBlockMoveIntrinsics(loop))
            LOOP_LUR(loop)->cls = 0x10;
    }
}

// 10b8dc50
void __fastcall LurNullOutIvInformation(LOOP* lp)
{
    LUR* lur;
    CONS_CELL* c;

    if (lp != 0) {
        lur = LOOP_LUR(lp);
        if (lur != 0) {
            do {
                LurNullOutIvInformation(lp->child);
                {
                    TUPLE* iv = lur->iv;
                    if (iv != 0)
                        iv->u.reg.sym->gflags &= ~1;
                }
                for (c = LOOP_SECIV(lp); c != 0; c = c->next)
                    c->iv->u.reg.sym->gflags &= ~1;
                lp = lp->next;
            } while (lp != 0);
        }
    }
}

// 10b8dca0: the loop tail only updates the IVs and compares
int __fastcall LurLoopTailIsTrivial(LOOP* loop)
{
    TUPLE* t;
    TUPLE* d;
    SYM* base;
    TUPLE* iv;
    CONS_CELL* c;

    for (t = loop->tail->first->u.h.next; t != loop->tail->end; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            switch (t->u.h.opcode) {
            case OPASSIGN:
            case OPADD:
            case OPSUB:
                d = t->u.instr.dst;
                if (!(TKBIT(d) & 6))
                    return 0;
                if (!(TKBIT(d) & 6) || d->u.reg.sym->def == 0) {
                    iv = LOOP_LUR(loop)->iv;
                    base = d->u.reg.sym->base;
                    if (iv == 0 || iv->u.reg.sym->base != base) {
                        c = LOOP_SECIV(loop);
                        if (c == 0)
                            return 0;
                        while (c->iv->u.reg.sym->base != base) {
                            c = c->next;
                            if (c == 0)
                                return 0;
                        }
                    }
                }
                break;
            default:
                return 0;
            case OPPHI:
                break;
            case OPCMP:
                return 1;
            }
        }
    }
    return 0;
}

// 10b8dd90: do { if (cond) body } while (once): the loop body runs at most one iteration
int __fastcall LurLoopIsOneIfIteration(LOOP* loop)
{
    LUR* lur;
    TUPLE* br;
    TUPLE* cmp;
    TUPLE* s0;
    SYM* ivsym;
    GREDGE* e;
    int n, seen;
    BLOCK* head;
    TUPLE* step;

    if (loop->child)
        return 0;
    lur = LOOP_LUR(loop);
    if (!lur)
        return 0;
    step = lur->step;
    if ((step->u.icon.value != 1) && ((u32)(step->u.icon.value >> 32) & (u32)step->u.icon.value) != 0xffffffff)
        return 0;
    head = loop->head;
    br = TupFindPrevInstrBB(head->end);
    if (!br)
        return 0;
    if (br->u.h.kind != TK_BRANCH)
        return 0;
    for (cmp = head->first; cmp != head->end; cmp = cmp->u.h.next)
        if ((cmp->u.h.iflags & 1) && cmp->u.h.opcode != OPPHI)
            break;
    if (!(cmp->u.h.iflags & 1))
        return 0;
    if (cmp->u.h.opcode != OPCMP)
        return 0;
    if (!(1 << (cmp->u.h.type >> 12) & 0x1e))
        return 0;
    if ((((u8*)br)[10] & 0xf) != 2)
        return 0;
    if (br->u.instr.src->u.h.next->u.reg.sym->def != cmp)     // the branch's condition was set by this compare
        return 0;
    ivsym = lur->iv ? lur->iv->u.reg.sym : 0;
    s0 = cmp->u.instr.src;
    if ((TKBIT(s0) & 6) && ivsym == s0->u.reg.sym && LurTupIsRegionConst(loop, s0->u.h.next)) {
        LOOP_LIMIT(loop) = s0->u.h.next;
    } else {
        if (!(TKBIT(s0->u.h.next) & 6))
            return 0;
        if (ivsym != s0->u.h.next->u.reg.sym)
            return 0;
        if (!(TKBIT(s0) & 6)) {
            if (!(TKBIT(s0) & 0x60))
                return 0;
        }
        if (!LurTupIsRegionConst(loop, s0))
            return 0;
        LOOP_LIMIT(loop) = s0;
    }
    if (loop->tail == ((SSR_LABEL*)br->u.instr.src->u.sym.u.ssr)->tuple->u.ins.x20.bb) {   // branch target is the tail
        n = 0;
        seen = 0;
        for (e = loop->head->n.succs; e; e = e->next_succ) {
            if (seen || e->dst == (GRNODE*)loop->tail)
                seen = 1;
            n++;
        }
        if (n == 2 && seen)
            return LurLoopTailIsTrivial(loop);
    }
    return 0;
}

// 10b8df50
int __fastcall LurIsInstrInLoop(LOOP* loop, TUPLE* t)
{
    LOOP* l;

    if (t->u.h.kind != TK_ENTRY)
        for (l = t->u.ins.x24.bb->loop; l; l = l->parent)
            if (l == loop)
                return 1;
    return 0;
}

// 10b8df80
int __fastcall LurIsDoubleIndirLoad(LOOP* loop, TUPLE* leaf)
{
    TUPLE* def;
    TUPLE* s;
    TUPLE* b;

    if ((TKBIT(leaf) & 6) && (def = leaf->u.reg.sym->def) != 0) {
        switch (def->u.h.opcode) {
        case OPLOAD:
            if (def->u.instr.src->u.h.kind == TK_INDIR) {
                b = def->u.instr.src->u.mem.base;
                if ((TKBIT(b) & 6) && b->u.reg.sym->def != 0)
                    return LurInvariantTree(loop, b, 0) == 0;
                if ((!(TKBIT(b) & 6) && !(TKBIT(b) & 0x60)) || b->u.leaf.pair == 0)
                    return 1;
                if ((b->u.leaf.pair->u.leaf.f0c & 3) != 1)
                    return LurIsInstrInLoop(loop, b->u.leaf.pair);
            }
            break;
        case OPASSIGN:
        case 0x291:
        case OPADD:
        case 0x2a7:
            for (s = def->u.instr.src; s; s = s->u.h.next)
                if (LurIsDoubleIndirLoad(loop, s))
                    return 1;
            break;
        }
    }
    return 0;
}

// 10b8e090: count tuples of the loop body (regs: all on the stack); returns 0 if a tuple is not admissible
int __fastcall LurCountTuples(LOOP* loop, int* nTuples, int* nBlocks, int* nLoads, int* nStores, int* nSrcRegs,
                              int* nDstRegs, int* nBranches, int* nMuls, int* nDivs, int* nCmps, int* nDouble,
                              int* nCmpBr)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* o;
    int tuples = 0, blocks = 0, loads = 0, stores = 0, srcRegs = 0, dstRegs = 0, br = 0, mul = 0, div = 0,
        cmp = 0, dbl = 0, cmpbr = 0;

    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
        blocks++;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.kind == TK_SWITCH || !LurAdmissibleTuple(loop, t))
                return 0;
            if (t->u.h.iflags & 1) {
                u32 op = t->u.h.opcode;
                if ((t->u.h.type & 0xf000) == 0x5000) {
                    br++;
                    if (op == OPCMP)
                        cmpbr++;
                } else if (op == 0x2a7 && !(TKBIT(t->u.instr.src) & 0x380) &&
                           !(TKBIT(t->u.instr.src->u.h.next) & 0x380)) {
                    mul++;
                }
                if ((op == OPDIV || op == OPREM) && !LurCheapDivision(loop, t))
                    div++;
                for (o = t->u.instr.src; o; o = o->u.h.next) {
                    if (TKBIT(o) & 0x7e)
                        srcRegs++;
                    if (o->u.h.kind == TK_INDIR) {
                        loads++;
                        if (LurIsDoubleIndirLoad(loop, o->u.mem.base))
                            dbl++;
                    }
                }
                for (o = t->u.instr.dst; o; o = o->u.h.next) {
                    if (TKBIT(o) & 0x7e)
                        dstRegs++;
                    if (o->u.h.kind == TK_INDIR)
                        stores++;
                }
            }
            tuples++;
        }
    }
    *nTuples = tuples;
    *nBlocks = blocks;
    *nLoads = loads;
    *nStores = stores;
    *nSrcRegs = srcRegs;
    *nDstRegs = dstRegs;
    *nBranches = br;
    *nMuls = mul;
    *nDivs = div;
    *nCmps = cmpbr;
    *nDouble = dbl;
    *nCmpBr = tuples;
    return 1;
}

// 10b8e2c0: unroll amount for a loop with reductions (outs: blocks, tuples, branches, full-unroll count)
int __fastcall LurDetermineReductionUnrollAmount(LOOP* loop, i64 a, i64 c, int* outBlocks, int* outTuples,
                                                 int* outBranches, int* outFull)
{
    LUR* lur = LOOP_LUR(loop);
    int tuples, blocks, loads, stores, srcRegs, dstRegs, br, muls, divs, cmps, dbl, cmpbr;
    int r, k;

    if (!LurCountTuples(loop, &tuples, &blocks, &loads, &stores, &srcRegs, &dstRegs, &br, &muls, &divs, &cmps,
                        &dbl, &cmpbr)) {
        lur->cls = 0x13;
        return 0;
    }
    *outTuples = tuples;
    *outBlocks = blocks;
    *outBranches = br;
    *outFull = 0;
    if (c != 0 && (r = LurCompletelyUnroll(loop, c)) != 0) {
        *outFull = r;
        return r;
    }
    if (tuples <= 0x80) {
        if (blocks < 0x10 && c > 1) {
            k = tuples < 0x1c ? 4 : (tuples < 0x38) + 2;
            while (k >= 2) {
                if (c % k == 0)
                    return k;
                k--;
            }
        }
        lur->cls = 0x1b;
        if (PogoFlag != 2 || a > 1)
            return 2;
    }
    return 0;
}

// 10b8e420: pull an invariant instruction up to the insertion point (stack of at most 64)
void __fastcall LurPullInvariantInstr(LOOP* loop, TUPLE* t)
{
    int tos = LurInvariantTOS;
    SYM* sym;
    SYM* other;
    int i;
    TUPLE* ip;
    TUPLE* s;

    if (tos < 0x40) {
        for (s = t->u.instr.src; s; s = s->u.h.next) {
            if ((TKBIT(s) & 6) && (sym = s->u.reg.sym)->def != 0) {
                for (i = 0; i < tos; i++) {
                    TUPLE* d = LurInvariantStack[i].instr->u.instr.dst;
                    if ((TKBIT(d) & 6) && (other = d->u.reg.sym)->def != 0 && sym->base == other->base &&
                        sym->offset == other->offset) {
                        LurInvariantStack[i].dup = 1;
                        break;
                    }
                }
            }
        }
        LurInvariantStack[tos].instr = t;
        LurInvariantStack[tos].dup = 0;
        ip = t->u.ins.prev;
        tos++;
        LurInvariantTOS = tos;
        if (ip)
            ip->u.h.next = t->u.h.next;
        if (t->u.h.next)
            t->u.h.next->u.ins.prev = t->u.ins.prev;
        ip = LurInsertionPoint;
        t->u.ins.prev = 0;
        t->u.h.next = 0;
        t->u.ins.prev = ip->u.ins.prev;
        ip->u.ins.prev = t;
        t->u.h.next = ip;
        t->u.ins.prev->u.h.next = t;
    }
}

// 10b8e510: is b one of the loops of the nest list a (or nested in them)
int __fastcall LurContainedInNests(LOOP* a, LOOP* b)
{
    for (; a; a = a->next)
        if (a == b || LurContainedInNests(a->child, b))
            return 1;
    return 0;
}

// 10b8e550
int __fastcall LurContainedInLoop(LOOP* loop, TUPLE* t)
{
    BLOCK* bb;

    if (t->u.h.kind == TK_ENTRY)
        return 0;
    while (t->u.h.kind != TK_BLOCK)
        t = t->u.ins.prev;
    bb = t->u.ins.x20.bb;
    if (bb != 0 && bb->loop == loop)
        return 1;
    if (bb->loop != 0)
        return LurContainedInNests(loop, bb->loop) != 0;
    return 0;
}

// 10b8e5a0
#pragma inline_depth(0)
int __fastcall LurInvariantDef(LOOP* loop, TUPLE* t)
{
    BLOCK* bb;
    LOOP* l;

    if (t->u.h.opcode == OPPHI) {
        do {
            if (t->u.h.kind == TK_BLOCK)
                break;
            t = t->u.ins.prev;
        } while (t);
        bb = t ? t->u.ins.x20.bb : 0;
        if (bb != loop->head) {
            l = bb->loop;
            if (l == loop)
                goto zero;
            for (; l; l = l->parent) {
                if (l == loop)
                    goto zero;
            }
        }
        return 1;
    } else {
        if (LurContainedInLoop(loop, t))
            goto zero;
        return 1;
    }
zero:
    return 0;
}
#pragma inline_depth()

// 10b8e600: no instruction in the loop (other than `skip`) interferes with the leaf
int __fastcall LurInvariantLeaf(LOOP* loop, TUPLE* unused, TUPLE* leaf, int skip)
{
    BLOCK* b;
    BLOCK* end;
    TUPLE* t;
    TUPLE* d;
    TUPLE* bend;

    b = loop->head;
    end = (BLOCK*)loop->tail->n.next;
    for (; b != end; b = (BLOCK*)b->n.next) {
        t = b->first->u.h.next;
        bend = b->end;
        for (; t != bend; t = t->u.h.next)
            if ((t->u.h.iflags & 1) && t != (TUPLE*)skip && t->u.h.opcode != OPPHI)
                for (d = t->u.instr.dst; d; d = d->u.h.next)
                    if (ItfPartialInterf(d, leaf))
                        return 0;
    }
    return 1;
}

// 10b8e680
int __fastcall LurDefPulled(TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    int i;

    for (i = 0; i < LurInvariantTOS; i++) {
        TUPLE* s = LurInvariantStack[i].instr;
        if ((u32)s->u.instr.dst->u.leaf.f0c >> 2 == ((u32)d->u.leaf.f0c >> 2))
            return 1;
    }
    return 0;
}

// 10b8e6d0
int __fastcall LurIndirBasePulled(TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    SYM* sym;
    TUPLE* p;
    int i;

    if (NoCodeGenPass != 0) {
        if (d->u.h.kind != TK_REG) {
            if (d->u.h.kind != TK_SYM)
                return 0;
            if (!(((u8*)d->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (d->u.h.kind != TK_REG ||
            (d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000)) {
            if (d->u.h.kind != TK_SYM)
                return 0;
            sym = d->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    p = d->u.leaf.pair;
    if (p == 0)
        return 0;
    if (p->u.leaf.pair->u.h.kind == TK_ENTRY)
        return 1;
    for (i = 0; i < LurInvariantTOS; i++)
        if (((u32)LurInvariantStack[i].instr->u.instr.dst->u.leaf.f0c >> 2) == ((u32)p->u.leaf.f0c >> 2))
            return 1;
    return 0;
}

// 10b8e7a0: is the source leaf of `instr` invariant in the loop (SSA form)
int __fastcall LurSsaInvariantSrc(LOOP* loop, TUPLE* leaf, TUPLE* instr, BLOCK* blk)
{
    u8 k = leaf->u.h.kind;
    int skip;
    SYM* sym;

    if (TKBIT(leaf) & 0x380)
        return 1;
    if (k == TK_DATAADDR)
        return 1;
    if (NoCodeGenPass != 0) {
        skip = (k != TK_REG) && (k != TK_SYM || !(((u8*)leaf->u.sym.u.sym)[0x40] & 4));
    } else {
        skip = 0;
        if (k != TK_REG || (leaf->u.reg.reg->kind == SK_REG && (leaf->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                skip = 1;
            else {
                sym = leaf->u.sym.u.sym;
                if (sym->base->equivNext != 0 ||
                    (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA) ||
                    ((sym->fl5 & 2) && (sym->fl6 & 0x80)))
                    skip = 1;
            }
        }
    }
    if (!skip && leaf->u.leaf.pair != 0) {
        if (leaf->u.leaf.pair->u.leaf.pair->u.h.kind == TK_ENTRY)
            return 1;
        if (LurDefPulled(leaf->u.leaf.pair))
            return 1;
        return LurInvariantDef(loop, leaf->u.leaf.pair) != 0;
    }
    if (k == TK_INDIR) {
        if (LurIndirBasePulled(leaf) && LurInvariantLeaf(loop, leaf, leaf, (int)instr))
            return LurBlockDominatesAllExits(blk, loop) != 0;
    } else if (LurInvariantLeaf(loop, leaf, leaf, (int)instr)) {
        return 1;
    }
    return 0;
}

// 10b8e8d0: does a use of leaf (reached from block b without an intervening redefinition) exist
int __fastcall LurSearchUse(TUPLE* leaf, BLOCK* b, SBV* visited)
{
    TUPLE* t;
    TUPLE* o;
    GREDGE* e;

    if (!SbvTestBit(visited, b->number)) {
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.iflags & 1) {
                for (o = t->u.instr.src; o; o = o->u.h.next)
                    if ((TKBIT(o) & 0x66) && leaf == o->u.leaf.pair)
                        return 1;
                for (o = t->u.instr.dst; o; o = o->u.h.next)
                    if (o->u.h.kind == TK_SYM) {
                        if (leaf->u.reg.sym->base == o->u.sym.u.sym->base &&
                            leaf->u.reg.sym->offset == o->u.sym.u.sym->offset)
                            return 0;
                    }
            }
        }
        {
            unsigned n = b->number;
            unsigned base = n & ~63u;
            SBVNODE** pp = &visited->head;
            SBVNODE* p = *pp;
            while (p) {
                if (p->base >= base)
                    break;
                pp = &p->next;
                p = *pp;
            }
            if (!p || p->base != base) {
                p = SbvAlloc(visited);
                p->base = base;
                p->next = *pp;
                *pp = p;
            }
            p->bits |= BIT_masks[n & 63];
        }
        for (e = b->n.succs; e; e = e->next_succ)
            if (LurSearchUse((TUPLE*)leaf, (BLOCK*)e->dst, visited))
                return 1;
    }
    return 0;
}

// 10b8ea00: does the loop-carried cycle `instr` (dst = leaf `dst`) dominate: the dst's last value is not read later
int __fastcall LurDominatingCycle(LOOP* loop, TUPLE* dst, TUPLE* instr)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* o;
    TUPLE* defInstr;
    LOOPEXIT* e;
    GREDGE* ed;
    SBV* seen;
    int n;
    SYM* ds;

    for (t = loop->head->first->u.h.next; t != loop->head->end; t = t->u.h.next) {
        if (t->u.h.opcode == OPPHI) {
            if (dst->u.reg.sym->base == t->u.instr.dst->u.reg.sym->base &&
                dst->u.reg.sym->offset == t->u.instr.dst->u.reg.sym->offset) {
                if (instr->u.h.opcode != OPASSIGN)
                    return 0;
                if (!(TKBIT(instr->u.instr.src) & 0x66))
                    return 0;
                if (instr->u.instr.src->u.leaf.pair == 0)
                    return 0;
                defInstr = instr->u.instr.src->u.leaf.pair->u.leaf.pair;
                ds = dst->u.reg.sym;
                for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
                    TUPLE* u;
                    for (u = b->first->u.h.next; u != b->end; u = u->u.h.next) {
                        if (u->u.h.kind == TK_INSTR && u->u.h.opcode != OPPHI && !LurDefPulled(u)) {
                            for (o = u->u.instr.src; o; o = o->u.h.next)
                                if (o->u.h.kind == TK_SYM && ds->base == o->u.sym.u.sym->base &&
                                    ds->offset == o->u.sym.u.sym->offset && u != defInstr)
                                    return 0;
                        }
                    }
                }
                while (instr->u.h.kind != TK_BLOCK)
                    instr = instr->u.ins.prev;
                if (LurBlockDominatesAllExits(instr->u.ins.x20.bb, loop)) {
                    e = loop->exits;
                    n = 0;
                    if (e == 0)
                        return 1;
                    while (++n < 2) {
                        e = e->next;
                        if (e == 0)
                            return 1;
                    }
                }
                seen = SbvCreateInl(7);
                for (e = loop->exits; e; e = e->next) {
                    for (ed = e->block->n.succs; ed; ed = ed->next_succ) {
                        if (((BLOCK*)ed->dst)->loop != loop && LurSearchUse(t->u.instr.dst, (BLOCK*)ed->dst, seen)) {
                            SbvFreeHInl(seen);
                            return 0;
                        }
                    }
                }
                SbvFreeHInl(seen);
                return 1;
            }
        }
        if ((t->u.h.iflags & 1) && t->u.h.opcode != OPPHI)
            return 0;
    }
    return 0;
}

// 10b8ec30: is the destination `dst` of `instr` invariant (SSA)
int __fastcall SsaInvariantDst(LOOP* loop, TUPLE* dst, TUPLE* instr)
{
    u8 k;
    SYM* sym;

    if (dst == 0)
        return 0;
    k = dst->u.h.kind;
    if ((TKBIT(dst) & 6) && dst->u.reg.sym->def != 0)
        return 1;
    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)dst->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (dst->u.reg.reg->kind == SK_REG && (dst->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = dst->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    if ((dst->u.leaf.f0c & ~3) != 0 && instr->u.h.opcode == OPASSIGN && LurDominatingCycle(loop, dst, instr))
        return 1;
    return 0;
}

// 10b8ed00: first instruction of the block that reads a single-def SYM equivalent to leaf's
TUPLE* __fastcall LurFindSdsuUseInstr(BLOCK* b, TUPLE* leaf, TUPLE** pinstr)
{
    TUPLE* t;
    TUPLE* o;
    SYM* s;

    for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            for (o = t->u.instr.src; o; o = o->u.h.next) {
                if ((TKBIT(o) & 6) && (s = o->u.reg.sym)->def != 0 && s->base == leaf->u.reg.sym->base &&
                    s->offset == leaf->u.reg.sym->offset) {
                    *pinstr = t;
                    return o;
                }
            }
        }
    }
    *pinstr = 0;
    return 0;
}

// 10b8ed80: is it worth moving the instruction out of the loop
int __fastcall LurWorthMoving(TUPLE* t)
{
    u8 k;
    u32 op;

    if ((t->u.h.iflags & 1) && (k = t->u.h.kind) != TK_EHINSTR && k != TK_BRANCH && k != TK_CALL &&
        (k != TK_TUPLIST || t->u.h.opcode != OPASM) && k != TK_RETURN && t->u.h.opcode != 0x298 &&
        t->u.h.opcode != 0x2cc) {
        if (TupQuerySideEffectHelper(t, 1) == 0) {
            op = t->u.h.opcode;
            if (op != OPDIV && op != OPREM && op != OPARG && op != 0x29d && op != 0x293 && op != OPCMP && op != OPPHI)
                return 1;
        }
    }
    return 0;
}

// 10b8ee10: move the invariant instructions of block b (that dominates the loop's tail path) to the insertion point
void __fastcall LurOptimizeBlock(LOOP* loop, BLOCK* b)
{
    TUPLE* t;
    TUPLE* nxt;
    TUPLE* s;
    TUPLE* dst;
    TUPLE* leaf;
    TUPLE* use;
    TUPLE* useInstr;
    TUPLE* cp;
    SYM* sym;
    SYM* q;
    SYM* tmp;
    TY ty;
    int i;

    if (b->loop == loop &&
        ((b->dom)->bits[(unsigned)loop->head->number >> 6] & BIT_masks[loop->head->number & 0x3f])) {
        LurInvariantTOS = 0;
        for (t = b->first->u.h.next; t != b->end; t = nxt) {
            nxt = t->u.h.next;
            if (!LurWorthMoving(t))
                continue;
            for (s = t->u.instr.src; s; s = s->u.h.next)
                if (!LurSsaInvariantSrc(loop, s, t, b))
                    break;
            if (s != 0)
                continue;
            if (!SsaInvariantDst(loop, t->u.instr.dst, t))
                break;
            if (loop->head != 0)
                LurPullInvariantInstr(loop, t);
        }
        for (i = 0; i < LurInvariantTOS; i++) {
            if (!LurInvariantStack[i].dup) {
                t = LurInvariantStack[i].instr;
                dst = t->u.instr.dst;
                if ((TKBIT(dst) & 6) && dst->u.reg.sym->def != 0) {
                    ty = dst->u.h.type;
                    tmp = SymMakeTmpReg(ty);
                    leaf = TupAlloc(TK_SYM);
                    leaf->u.h.opcode = OPLOCAL;
                    leaf->u.h.type = ty;
                    leaf->u.reg.sym = tmp;
                    SymPromoteTmpvar(tmp, 1);
                    use = LurFindSdsuUseInstr(b, dst, &useInstr);
                    sym = dst->u.reg.sym;
                    q = sym->base;
                    if (q->equivNext == 0) {
                        sym->def = 0;
                    } else {
                        for (; q; q = q->equivNext) {
                            if (q == sym)
                                q->def = 0;
                            else if (q->offset < sym->size + sym->offset && sym->offset < q->size + q->offset)
                                q->def = 0;
                        }
                    }
                    cp = TupCopy(leaf);
                    TupReplaceSrc(useInstr, use, cp);
                    cp = TupCopy(leaf);
                    TupReplaceDst(t, dst, cp);
                }
            }
        }
    }
}

// 10b8f010: is the tree of the single-def leaf invariant
int __fastcall LurInvariantTree(LOOP* loop, TUPLE* leaf, int noIndir)
{
    TUPLE* def = leaf->u.reg.sym->def;
    TUPLE* s;
    u32 bit;

    if (def->u.instr.dst->u.h.next == 0 && TupQuerySideEffectHelper(def, 1) == 0) {
        for (s = def->u.instr.src; s; s = s->u.h.next) {
            bit = TKBIT(s);
            if (((bit & 0x60) || s->u.h.kind == TK_SYM) && ((s->u.leaf.lflags & 0x40) || (s->u.leaf.lflags2 & 8)))
                return 0;
            if ((bit & 6) && s->u.reg.sym->def != 0) {
                if (!LurInvariantTree(loop, s, noIndir))
                    return 0;
            } else if ((bit & 0x380) == 0) {
                if (noIndir && s->u.h.kind == TK_INDIR)
                    return 0;
                if (!LurInvariantLeaf(loop, s, s, 0))
                    return 0;
            }
        }
        if (s == 0)
            return 1;
    }
    return 0;
}

// 10b8f0b0: copy the source of instr that matches leaf's definition into a new temp
TUPLE* __fastcall LurChangeToTempVar(TUPLE* leaf, TUPLE* instr)
{
    TUPLE* s;
    TUPLE* nl;
    TY ty;
    SYM* tmp;

    for (s = instr->u.instr.src; s; s = s->u.h.next)
        if ((TKBIT(s) & 6) && s->u.reg.sym->def != 0 && TupCmpInstrs(s->u.reg.sym->def, leaf->u.reg.sym->def) == 0)
            break;
    if (s == 0)
        return 0;
    ty = s->u.h.type;
    tmp = SymMakeTmpReg(ty);
    nl = TupAlloc(TK_SYM);
    nl->u.h.opcode = OPLOCAL;
    nl->u.h.type = ty;
    nl->u.reg.sym = tmp;
    SymPromoteTmpvar(tmp, 1);
    TupMakeUnary(OPASSIGN, ty, nl, s, TupInsertBefore, instr);
    TupReplaceSrc(instr, s, nl);
    return nl;
}

// 10b8dca0: the loop tail only updates the IVs and compares: a branch that has a cc setter or a WVM compare opcode
#define LUR_BR_HAS_CMP(t) ((t)->u.br.ccsetters != 0 || (t)->u.h.opcode == 0x2c6 || \
    ((t)->u.h.opcode > 0x315 && (t)->u.h.opcode < 0x477 && (t)->u.h.opcode != 0x381 && \
     (t)->u.h.opcode != 0x399 && (t)->u.h.opcode != 0x408 && (t)->u.h.opcode != 0x409))

// 10b8f150
void __fastcall LurPreprocessFor(LOOP* loop, BLOCK* b, TUPLE* br)
{
    TUPLE* cmp;
    TUPLE* padbr;
    TUPLE* s;
    TUPLE* nx;
    TUPLE* nl;

    if (LUR_BR_HAS_CMP(br)) {
        cmp = br->u.br.ccsetters->u.ccl.setter;
        padbr = ((BLOCK*)loop->pad->n.preds->src)->end->u.ins.prev;
        if (padbr->u.h.kind == TK_BRANCH && LUR_BR_HAS_CMP(padbr)) {
            for (s = cmp->u.instr.src; s; s = nx) {
                nx = s->u.h.next;
                if ((TKBIT(s) & 6) && s->u.reg.sym->def != 0) {
                    if (LurInvariantTree(loop, s, 0) && (nl = LurChangeToTempVar(s, padbr->u.ins.prev)) != 0) {
                        SduRemoveTree(s->u.reg.sym->def);
                        TupReplaceSrc(cmp, s, nl);
                    }
                }
            }
        }
    }
}

// 10b8f290
void __fastcall LurPreProcessDoWhile(LOOP* loop, BLOCK* b)
{
    GREDGE* e;
    GREDGE* p;
    LOOPEXIT* q;
    BLOCK* x;
    int n;

    LurOptimizeBlock(loop, b);
    e = b->n.preds;
    n = 0;
    for (p = e; p; p = p->next_pred)
        n++;
    if (n != 1)
        return;
    while (e) {
        x = (BLOCK*)e->src;
        for (q = loop->exits; q; q = q->next) {
            if (q->block == x)
                break;
        }
        if (q != 0)
            LurPreProcessDoWhile(loop, x);
        e = e->next_pred;
    }
}

// 10b8f2f0: the first non-OPRET instruction of the loop header (where invariants are inserted); 0 if > 2 preds
TUPLE* __fastcall LurFindInsertionPoint(LOOP* loop)
{
    TUPLE* t;
    int n = 0;
    GREDGE* e = loop->head->n.preds;

    if (e != 0) {
        for (; e; e = e->next_pred)
            n++;
        if (n > 2)
            return 0;
    }
    t = loop->head->first->u.h.next;
    for (;;) {
        if (t == 0)
            return 0;
        if (t->u.h.iflags & 1)
            break;
        if (t->u.h.kind == TK_BLOCK)
            return 0;
        t = t->u.h.next;
    }
    do {
        if (t->u.h.opcode != OPPHI)
            break;
        if (t->u.h.kind == TK_BLOCK)
            break;
        t = t->u.h.next;
    } while (t != 0);
    return t;
}

// 10b8f360: do-loops dividing/remaining by a loop-invariant positive constant IV: retype to unsigned
void __fastcall LurSimplePreprocessDo(LOOP* lp)
{
    LUR* lur = LOOP_LUR(lp);
    TUPLE* iv;
    BLOCK* b;
    TUPLE* t;
    TY ty;
    TUPLE* c;

    if (lur == 0)
        return;
    if (!(lp->flags & 2))
        return;
    iv = lur->iv;
    if ((iv->u.h.type & 0xf000) != 0x1000)
        return;
    if (!(lur->init->u.h.kind == TK_ICONST && lur->init->u.icon.value >= 0 &&
          lur->step->u.icon.value > 0)) {
        if (lur->limit->u.h.kind != TK_ICONST)
            return;
        if (lur->limit->u.icon.value < 0)
            return;
        if (lur->step->u.icon.value >= 0)
            return;
    }
    ty = (iv->u.h.type & 0xfff) | 0x2000;
    for (b = lp->head; b != (BLOCK*)lp->tail->n.next; b = (BLOCK*)b->n.next) {
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if ((t->u.h.iflags & 1) && (t->u.h.opcode == 0x2ad || t->u.h.opcode == 0x2ae) &&
                (t->u.h.type & 0xf000) == 0x1000 && ((iv->u.h.type ^ t->u.h.type) & 0xfff) == 0) {
                c = t->u.instr.src;
                if ((TupCmpLeafs(c, iv) == 0 && c->u.h.kind == TK_ICONST && c->u.icon.value > 0) ||
                    (TupCmpLeafs(c->u.h.next, iv) == 0 && c->u.h.kind == TK_ICONST && c->u.icon.value > 0)) {
                    t->u.h.type = ty;
                    t->u.instr.dst->u.h.type = ty;
                    c->u.h.type = ty;
                    c->u.h.next->u.h.type = ty;
                }
            }
        }
    }
}

// 10b8f4f0
int __fastcall LurClassifyDo(LOOP* loop, i64 a, i64 b, i64 c)
{
    int amt, peel;
    volatile int keep;
    int n1 = 0, n2 = 0, n3 = 0, n4 = 0;

    LurSimplePreprocessDo(loop);
    amt = LurDetermineDoUnrollAmount(loop, a, b, c, &n3, &n2, &n1, &n4);
    keep = (amt > 0 && (i64)amt == c) ? amt : 0;
    if (amt < 2) {
        LurCacheUnrollInfo(loop, 0x14, keep, amt, c, a, b, n2, n1, n3);
        return 0;
    }
    LurCacheUnrollInfo(loop, 1, keep, amt, c, a, b, n2, n1, n3);
    if (LurPeelLoops != 0) {
        peel = 3;
        if (PogoFlag == 2) {
            peel = (int)LOOP_LUR(loop)->f18;
            if (peel > 6 && (LOOP_LUR(loop)->f28 > 0x1c || peel >= 0xc))
                peel = 0;
        }
    } else {
        peel = 0;
    }
    LOOP_LUR(loop)->peel = peel;
    return 1;
}

// 10b8f5e0
int __fastcall LurClassifyWhile(LOOP* loop, i64 a, i64 b, i64 c)
{
    int amt;
    int o1, o2, o3;

    amt = LurDetermineWhileUnrollAmount(loop, a, &o2, &o1, &o3);
    if (amt < 2) {
        LurCacheUnrollInfo(loop, 0x12, 0, amt, c, a, b, o2, o1, o3);
        return 0;
    }
    LurCacheUnrollInfo(loop, 2, 0, amt, c, a, b, o2, o1, o3);
    return 1;
}

// 10b8f690
int __fastcall LurClassifyDoWhile(LOOP* loop, i64 a, i64 b, i64 c)
{
    int amt;
    int o1 = 0, o2 = 0, o3 = 0;

    amt = LurDetermineWhileUnrollAmount(loop, a, &o3, &o2, &o1);
    if (amt < 2) {
        LurCacheUnrollInfo(loop, 0x12, 0, amt, c, a, b, o2, o1, o3);
        return 0;
    }
    if (amt == 0 && a == 0)
        return 0;
    LurCacheUnrollInfo(loop, 3, 0, amt, c, a, b, o2, o1, o3);
    return 1;
}

// 10b8f760
int __fastcall LurClassifyReduction(LOOP* loop, i64 a, i64 b, i64 c)
{
    int outv = 0;
    int amt, keep, cls = 4;
    int f, g, h;

    amt = LurDetermineReductionUnrollAmount(loop, a, c, &f, &g, &h, &outv);
    keep = (amt > 0 && (i64)amt == c) ? amt : outv;
    if (amt < 2) {
        LurCacheUnrollInfo(loop, 0x14, keep, amt, c, a, b, f, g, h);
        return 0;
    }
    if (amt == 0 && a == 0)
        return 0;
    if (keep != 0)
        cls = 1;
    LurCacheUnrollInfo(loop, cls, keep, amt, c, a, b, f, g, h);
    return 1;
}

// 10b8f850: classify every loop of the nest list (innermost first); returns 1 if any loop will be unrolled
#pragma inline_depth(0)
int __fastcall LurClassifyNests(FUNC* f, LOOP* loop)
{
    int saveLevel = LurLoopLevel;
    int changed = 0;
    int cls;
    i64 tc, cnt, tc3;
    TUPLE* br;
    LUR* lur;

    LurLoopLevel++;
    if (loop == 0) {
        LurLoopLevel = saveLevel;
        return 0;
    }
    do {
        if (Speed == 0 || LurPerformPreProcessDoWhile == 0 || (loop->flags & 2) != 0 || loop->child == 0) {
            if (loop->flags & 2) {
                if (!(Function->entry->flags & 0x1000) && !(Function->flags & 0x140000) &&
                    (br = loop->tail->end->u.ins.prev, br->u.h.kind == TK_BRANCH))
                    LurPreprocessFor(loop, 0, br);
            }
        } else {
            LurInsertionPoint = LurFindInsertionPoint(loop);
            if (LurInsertionPoint != 0 && !(Function->entry->flags & 0x1000) && !(Function->flags & 0x140000))
                LurPreProcessDoWhile(loop, loop->tail);
        }
        changed |= LurClassifyNests(f, loop->child);
        if (Speed != 0) {
            tc = 0;
            cnt = 0;
            if (PogoFlag == 2) {
                tc = LurPogoBasedTripCount(loop, &cnt);
                if (tc * cnt < 100)
                    goto next;
            }
            cls = LurClassifyLoop(loop, &tc3);
            switch (cls) {
            case 1:
                changed |= LurClassifyDo(loop, tc, cnt, tc3);
                lur = LOOP_LUR(loop);
                if (lur != 0 && LurLoopIsOneIfIteration(loop)) {
                    lur->cls = 6;
                    changed = 1;
                }
                break;
            case 2:
                changed |= LurClassifyWhile(loop, tc, cnt, tc3);
                break;
            case 3:
                changed |= LurClassifyDoWhile(loop, tc, cnt, tc3);
                break;
            case 4:
                changed |= LurClassifyReduction(loop, tc, cnt, tc3);
                break;
            default:
                tc3 = 0;
                LurCacheUnrollInfo(loop, cls, 0, 0, tc3, tc, cnt, 0, 0, 0);
            }
            lur = LOOP_LUR(loop);
            if (lur->amount != 0 || lur->f08 != 0 || lur->peel != 0)
                LurCollectModified(loop);
        }
next:
        loop = loop->next;
    } while (loop != 0);
    LurLoopLevel--;
    return changed;
}
#pragma inline_depth()

// 10b8fab0: find the secondary induction variables of the loop (regs: loop esi)
void __fastcall LurObtainSecondaryIvs(LOOP* loop)
{
    BLOCK* h = loop->head;
    TUPLE* t;
    BLOCK* b;
    TUPLE* u;

    for (t = h->first->u.h.next; t != h->end; t = t->u.h.next) {
        if (t->u.h.opcode == 0x2a2 &&
            (LOOP_LUR(loop) == 0 ||
             (LOOP_LUR(loop)->iv != 0 && t->u.instr.dst->u.reg.sym != LOOP_LUR(loop)->iv->u.reg.sym))) {
            for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
                for (u = b->first->u.h.next; u != b->end; u = u->u.h.next)
                    ((u8*)u)[0x1c] = 0;
            LurClassifySecondaryLinearCycle(loop, t);
        }
    }
}

// 10b8fb30: the stride instruction `instr` (writing leaf's variable) post-dominates the loop's uses
int __fastcall LurStridePostDominatesFullAnalysis(LOOP* loop, TUPLE* instr, TUPLE* leaf)
{
    TUPLE* tb = instr;
    BLOCK* xb;
    LOOPEXIT* e;
    BLOCK* b;
    TUPLE* t;
    TUPLE* o;
    int seen;

    while (tb->u.h.kind != TK_BLOCK)
        tb = tb->u.ins.prev;
    xb = tb->u.ins.x20.bb;
    for (e = loop->exits; e; e = e->next) {
        if (e->block != loop->tail &&
            (e->block == xb || !((xb->dom)->bits[(unsigned)e->block->number >> 6] & BIT_masks[e->block->number & 0x3f])))
            return 0;
    }
    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
        if (b == xb) {
            seen = 0;
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
                if (t == instr) {
                    seen = 1;
                } else if ((t->u.h.iflags & 1) && t->u.h.opcode != OPPHI) {
                    for (o = t->u.instr.src; o; o = o->u.h.next)
                        if (o->u.h.kind == TK_SYM && o->u.sym.u.sym->base == leaf->u.reg.sym->base && seen)
                            return 0;
                }
            }
        } else {
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
                if ((t->u.h.iflags & 1) && t->u.h.opcode != OPPHI && t != instr) {
                    for (o = t->u.instr.src; o; o = o->u.h.next) {
                        if (o->u.h.kind == TK_SYM && o->u.sym.u.sym->base == leaf->u.reg.sym->base) {
                            if (!((b->pdom)->bits[(unsigned)xb->number >> 6] & BIT_masks[xb->number & 0x3f]))
                                return 0;
                            goto next_block;
                        }
                    }
                }
            }
        }
next_block:;
    }
    return 1;
}

// 10b8fce0: the stride instruction dominates the loop's uses
int __fastcall LurStrideDominates(LOOP* loop, TUPLE* instr, TUPLE* leaf)
{
    TUPLE* tb = instr;
    BLOCK* xb;
    LOOPEXIT* e;
    BLOCK* b;
    TUPLE* t;
    TUPLE* o;
    int seen;

    while (tb->u.h.kind != TK_BLOCK)
        tb = tb->u.ins.prev;
    xb = tb->u.ins.x20.bb;
    for (e = loop->exits; e; e = e->next) {
        if (e->block != loop->tail &&
            !(e->block->dom->bits[(unsigned)xb->number >> 6] & BIT_masks[xb->number & 0x3f]))
            return 0;
    }
    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next) {
        if (b == xb) {
            seen = 0;
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
                if (t == instr) {
                    seen = 1;
                } else if ((t->u.h.iflags & 1) && t->u.h.opcode != OPPHI) {
                    for (o = t->u.instr.src; o; o = o->u.h.next)
                        if (o->u.h.kind == TK_SYM && o->u.sym.u.sym->base == leaf->u.reg.sym->base && !seen)
                            return 0;
                }
            }
        }
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if ((t->u.h.iflags & 1) && t != instr) {
                for (o = t->u.instr.src; o; o = o->u.h.next) {
                    if (o->u.h.kind == TK_SYM && o->u.sym.u.sym->base == leaf->u.reg.sym->base) {
                        if (!(b->dom->bits[(unsigned)xb->number >> 6] & BIT_masks[xb->number & 0x3f]))
                            return 0;
                        goto next_block;
                    }
                }
            }
        }
next_block:;
    }
    return 1;
}

// 10b8fe80: is the cycle ending at instr (an OPRET of a symbol) a secondary linear IV; if so record it
int __fastcall LurClassifySecondaryLinearCycle(LOOP* loop, TUPLE* instr)
{
    SCCNODE* p;
    TUPLE* t;
    TUPLE* q;
    TUPLE* ivInstr = 0;
    TUPLE* init = 0;
    TUPLE* stepT;
    CONS_CELL* c;
    LOOP* lp;
    i64 initVal = 0, stepVal = 0;
    int initOk = 0;
    int cnt1 = 0, cnt2 = 0;
    u32 op;

    LurSccTop = 0;
    LurSccBot = 0;
    LurGatherCycle(loop, instr);
    p = LurSccTop;
    if (p == 0)
        return 0;
    do {
        t = p->instr;
        op = t->u.h.opcode;
        if (op != OPADD && op != OPSUB && op != OPPHI && op != OPASSIGN)
            return 0;
        if (op == OPASSIGN && TupCmpLeafs(t->u.instr.dst, instr->u.instr.dst) != 0)
            return 0;
        if (p->instr->u.h.opcode == OPPHI) {
            init = 0;
            for (q = p->instr->u.ins.prev; q; q = q->u.ins.prev) {
                if (q->u.h.kind == TK_BLOCK) {
                    lp = q->u.ins.x20.bb->loop;
                    if (lp != 0 && lp->head == q->u.ins.x20.bb) {
                        init = LurCalculateConstInit(lp, p->instr, &initVal, &initOk, 0);
                        break;
                    }
                }
            }
            cnt1++;
            if (cnt1 > 2)
                return 0;
        }
        t = p->instr;
        if (t->u.h.opcode == OPADD || t->u.h.opcode == OPSUB) {
            if (!LurTmpRestrictToSi32(t))
                return 0;
            cnt2++;
            if (cnt2 > 1)
                return 0;
            if (!LurAdmissibleConstIvInc(t))
                return 0;
            ivInstr = t;
        }
        p = p->next;
    } while (p);
    if (cnt1 != 0 && init != 0 && ivInstr != 0 && (instr == 0 || instr == LurSccTop->instr)) {
        stepT = LurDeriveStep((CONS_CELL*)LurSccTop, &stepVal);
        if (initVal != 0 && TyCompatible((TY)initVal, ivInstr->u.h.type)) {
            c = (CONS_CELL*)getmem(0x15, sizeof(CONS_CELL));
            c->iv = TupCopy(instr->u.instr.dst);
            c->step = TupCopy(stepT);
            c->instr = ivInstr;
            if ((c->iv->u.h.type >> 12) == 6 || (c->iv->u.h.type >> 12) == 7)
                c->iv->u.h.type = ivInstr->u.h.type;
            c->next = LOOP_SECIV(loop);
            LOOP_SECIV(loop) = c;
            return 1;
        }
    }
    return 0;
}

// 10b900b0: store the classification of the loop (regs: loop esi)
void __fastcall LurCacheUnrollInfo(LOOP* loop, int cls, int a, int b, i64 c, i64 d, i64 e, int f, int g, int h)
{
    LUR* lur = LOOP_LUR(loop);

    if (lur == 0) {
        lur = (LUR*)getmem(0x15, 0x58);
        LOOP_LUR(loop) = lur;
    }
    lur->cls = cls;
    lur->f0c = h;
    lur->f08 = a;
    lur->amount = b;
    lur->f18 = (int)d;
    lur->f1c = (int)e;
    lur->f24 = f;
    lur->f28 = g;
    *(int*)&lur->tc = (int)c;
    lur->peel = 0;
    ((int*)&lur->tc)[1] = ((int*)&c)[1];
    lur->level = LurLoopLevel;
}

// 10b90120
void __fastcall LurSecondaryIvPositions(LOOP* loop)
{
    CONS_CELL* c;
    int pd;
    int dom;

    for (c = LOOP_SECIV(loop); c; c = c->next) {
        dom = 0;
        pd = LurStridePostDominatesFullAnalysis(loop, c->instr, c->iv);
        if (!pd)
            dom = LurStrideDominates(loop, c->instr, c->iv);
        c->dom = dom;
        c->postdom = pd;
    }
}

// 10b90180: leaf's variable is only read by `except` (regs: loop eax, leaf edi)
int __fastcall LurReductionOnlyInStride(LOOP* loop, TUPLE* leaf, SYM* sym)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* o;

    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
            if ((t->u.h.iflags & 1) && t->u.h.opcode != OPPHI)
                for (o = t->u.instr.src; o; o = o->u.h.next)
                    if (o->u.h.kind == TK_SYM && o->u.sym.u.sym->base == sym->base &&
                        o->u.sym.u.sym->offset == sym->offset && t != leaf)
                        return 0;
    return 1;
}

// does the SYM-or-register leaf pass the "simple variable" test the unroller repeats everywhere (NoCodeGenPass
// variants); 1 = leaf is acceptable
static int LurSimpleVarLeaf(TUPLE* d)
{
    u8 k = d->u.h.kind;
    SYM* sym;

    if (NoCodeGenPass == 0) {
        if (k != TK_REG || (d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = d->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    } else if (k != TK_REG) {
        if (k != TK_SYM)
            return 0;
        if (!(((u8*)d->u.sym.u.sym)[0x40] & 4))
            return 0;
    }
    return 1;
}

// 10b90200: is the instruction a reduction step (acc = acc op x in the loop); returns the defining instruction
TUPLE* __fastcall LurDeriveReduction(TUPLE* instr, LOOP* loop, TUPLE** outDef, TUPLE** outInit)
{
    TUPLE* dst0 = instr->u.instr.dst;
    TUPLE* s;
    TUPLE* d;
    TUPLE* d2;
    TUPLE* cand = 0;
    TUPLE* p;
    TUPLE* blk;
    TUPLE* s2;
    u8 k;
    int n = 0, idx;
    int inLoop, inc, found;
    u32 bit;

    if ((dst0->u.h.type & 0xf000) == 0x5000 && !((CurFunc->pragstat >> 12) & 1))
        return 0;
    for (s = instr->u.instr.src; s; s = s->u.h.next)
        if (++n > 2)
            return 0;
    *outDef = 0;
    for (s = instr->u.instr.src; s; s = s->u.h.next) {
        p = s->u.leaf.pair;
        if (p != 0) {
            d = p->u.leaf.pair;
            if (d != 0 && d->u.h.kind != TK_ENTRY) {
                for (blk = d; blk->u.h.kind != TK_BLOCK; blk = blk->u.ins.prev)
                    ;
                if (blk->u.ins.x20.bb != 0 && blk->u.ins.x20.bb->loop == loop) {
                    cand = d;
                    continue;
                }
            }
            if (p->u.leaf.pair != 0) {
                *outInit = p->u.leaf.pair;
                inLoop = 1;
            }
        }
    }
    if (inLoop && cand != 0 && (cand->u.h.opcode == OPASSIGN || cand->u.h.opcode == OPPAREN)) {
        s = cand->u.instr.src;
        k = s->u.h.kind;
        if (!LurSimpleVarLeaf(s))
            return 0;
        if (s->u.leaf.pair != 0 && k != TK_CODEADDR) {
            d2 = s->u.leaf.pair->u.leaf.pair;
            *outDef = d2;
            if (d2 == 0 || (d2->u.h.opcode != OPADD && d2->u.h.opcode != OPSUB))
                return 0;
            inc = 0;
            found = 0;
            idx = 0;
            for (s2 = d2->u.instr.src; s2; s2 = s2->u.h.next) {
                bit = TKBIT(s2);
                if (s2->u.leaf.pair == dst0) {
                    if (d2->u.h.opcode == OPSUB && idx > 0)
                        return 0;
                    if (!found)
                        found = 1;
                    idx++;
                    continue;
                }
                if ((bit & 6) && s2->u.reg.sym->def != 0) {
                    inc = 1;
                    idx++;
                    continue;
                }
                if (s2->u.h.kind == TK_SYM) {
                    if (!(bit & 6))
                        return 0;
                    if (!LurSimpleVarLeaf(s2))
                        return 0;
                    if (s2->u.sym.u.sym->def == 0)
                        return 0;
                    if (s2->u.sym.u.sym->kind != SK_TMP)
                        return 0;
                } else if (bit & 6) {
                    return 0;
                }
                idx++;
            }
            if (!found || !inc)
                return 0;
            return LurReductionOnlyInStride(loop, cand->u.instr.dst, d2->u.instr.dst->u.reg.sym) ? cand : 0;
        }
    }
    return 0;
}

// 10b90550: collect the reductions of the loop into the LUR's work list
int __fastcall LurReductionsPresent(LOOP* loop)
{
    BLOCK* h = loop->head;
    TUPLE* t;
    TUPLE* def;
    TUPLE* outDef;
    TUPLE* outInit = 0;
    LURRED* r;
    int any = 0;
    TUPLE* end = h->end;

    for (t = h->first->u.h.next; t != end; t = t->u.h.next) {
        if (t->u.h.opcode == OPPHI && (def = LurDeriveReduction(t, loop, &outDef, &outInit)) != 0) {
            LUR* lur = LOOP_LUR(loop);
            r = (LURRED*)getmem(0x15, sizeof(LURRED));
            r->next = 0;
            r->def = outDef;
            r->instr = def;
            r->init = outInit;
            if (lur->reductions)
                r->next = lur->reductions;
            lur->reductions = r;
            any = 1;
            if (++TupReductionWorkListTos >= 0x20)
                return 0;
        }
    }
    return any;
}

// 10b90620
int __fastcall LurNothingToRename(LOOP* loop)
{
    CONS_CELL* c;

    if (LOOP_LUR(loop) != 0 && LOOP_LUR(loop)->iv != 0)
        return 0;
    for (c = LOOP_SECIV(loop); c; c = c->next)
        if (c->dom != 0 || c->postdom != 0)
            return 0;
    return 1;
}

// 10b90650: returns the loop class (lurClassTag) and, through out, a zeroed 64-bit trip count
enum lurClassTag __fastcall LurClassifyLoop(LOOP* loop, i64* out)
{
    u32 fl = loop->flags;
    TUPLE* br;
    TUPLE* cmp;

    *out = 0;
    if (fl & 1)
        return (enum lurClassTag)12;
    if (fl & 4)
        return (enum lurClassTag)13;
    if (loop->child != 0)
        return (enum lurClassTag)14;
    if (!(fl & 2))
        return (enum lurClassTag)15;
    br = loop->tail->end->u.ins.prev;
    if (LurCanonicalBottomTested(loop, br)) {
        cmp = LurDeriveTestFromSsa(br);
        if (cmp != 0 && br->u.ins.prev == cmp) {
            if (LurLinearTest(loop, br, cmp, out)) {
                LurObtainSecondaryIvs(loop);
                LurSecondaryIvPositions(loop);
                if (!LurMultipleExits(loop) && LurUnrollReductions != 0) {
                    if (LurReductionsPresent(loop))
                        return (enum lurClassTag)4;
                }
                return (enum lurClassTag)1;
            }
        }
    }
    LurObtainSecondaryIvs(loop);
    LurSecondaryIvPositions(loop);
    return LurNothingToRename(loop) ? (enum lurClassTag)5 : (enum lurClassTag)2;
}

// 10b90750: unroll every loop of the nest list, innermost first
int __fastcall LurUnrollNests(FUNC* fun, LOOP* loop)
{
    int changed = 0;

    LoptCalcBufferHead = TupAlloc(TK_BLOCK);
    LoptCalcBufferHead->u.h.opcode = OPBLOCK;
    LoptCalcBufferHead->u.ins.line = 0;
    LoptCalcBufferTail = TupAlloc(TK_BLOCK);
    LoptCalcBufferTail->u.h.opcode = OPBLOCK;
    LoptCalcBufferTail->u.ins.line = 0;
    LoptCalcBufferTail->u.ins.prev = LoptCalcBufferHead;
    LoptCalcBufferHead->u.h.next = LoptCalcBufferTail;
    LoptScratchBufferHead = TupAlloc(TK_BLOCK);
    LoptScratchBufferHead->u.h.opcode = OPBLOCK;
    LoptScratchBufferHead->u.ins.line = 0;
    LoptScratchBufferTail = TupAlloc(TK_BLOCK);
    LoptScratchBufferTail->u.h.opcode = OPBLOCK;
    LoptScratchBufferTail->u.ins.line = 0;
    LoptScratchBufferTail->u.ins.prev = LoptScratchBufferHead;
    LoptScratchBufferHead->u.h.next = LoptScratchBufferTail;
    for (; loop; loop = loop->next) {
        changed |= LurUnrollNests(fun, loop->child);
        changed |= LurUnrollLoop(fun, loop);
        LoptScratchClear();
    }
    return changed;
}

// 10b90800: trip count when init, limit and step are constants
i64 __fastcall LurFixedTripCount(LOOP* loop, LUR* lur)
{
    TUPLE* init = lur->init;
    TUPLE* limit = lur->limit;
    TUPLE* step = lur->step;
    i64 r = 0;
    u8 cc;

    if (init && init->u.h.kind == TK_ICONST && limit && limit->u.h.kind == TK_ICONST && step &&
        step->u.h.kind == TK_ICONST) {
        cc = ((u8*)loop->tail->end->u.ins.prev)[10] & 0xf;
        if (cc == 5) {
            TUPLE* t1 = limit;
            i64 a = step->u.icon.value - init->u.icon.value;
            r = (a + t1->u.icon.value) / step->u.icon.value;
        } else if (cc == 3)
            r = (limit->u.icon.value - init->u.icon.value) / step->u.icon.value;
    }
    return r;
}

// 10b908a0 (regs: loop edi): the one block outside the loop that all exits lead to; 0 if several
BLOCK* __fastcall LurMultiExitSingleTarget(LOOP* loop)
{
    LOOPEXIT* e;
    GREDGE* ed;
    BLOCK* target = 0;
    BLOCK* d;

    for (e = loop->exits; e; e = e->next) {
        for (ed = e->block->n.succs; ed; ed = ed->next_succ) {
            d = (BLOCK*)ed->dst;
            if (d->loop != loop) {
                if (target == 0) {
                    target = d;
                    continue;
                }
                if (target != d)
                    return 0;
            }
        }
    }
    return target;
}

// 10b908f0
int __fastcall LurUnrollDoWhileLoop(LOOP* loop, FUNC* f)
{
    LUR* lur = LOOP_LUR(loop);
    i64 tc;
    int amt;

    if (lur == 0)
        return 0;
    if (LurMultiExitSingleTarget(loop) != 0) {
        tc = LurFixedTripCount(loop, lur);
        if (tc != 0) {
            if (LurCompletelyUnroll(loop, tc)) {
                LurCompletelyUnrollLoop(loop, tc);
                LurCompletelyCnt++;
                return 1;
            }
            amt = lur->amount;
            if (amt < 2)
                return 0;
            if (tc % amt != 0) {
                amt++;
                while (amt > 1 && tc % amt != 0)
                    amt--;
                if (amt == 1)
                    return 0;
            }
            LurUnrollDoFixedAmount(loop, amt, 0);
            return 1;
        }
    }
    if (LOOP_SECIV(loop) == 0)
        return 0;
    LurUnrollWhileLoop(loop, lur, f);
    return 1;
}

// 10b909f0
void __fastcall LurUnrollReduction(FUNC* f, LOOP* loop)
{
    LUR* lur = LOOP_LUR(loop);
    int amt = lur->amount;
    TUPLE* t;

    for (t = loop->prePad->first->u.h.next; t != 0 && !(t->u.h.iflags & 1); t = t->u.h.next)
        ;
    if ((lur->tc != 0 || (int)(lur->tc >> 32) != 0) && lur->tc % amt == 0) {
        LurUnrollDoFixedAmount(loop, amt, 1);
        return;
    }
    LurUnrollModuloDoLoop(f, loop, 1, amt);
}

// 10b90a60: do { if (a < n) body } while (once): turn the loop into a guarded straight-line body
int __fastcall LurTransformDoLoopWithOneIfIteration(LOOP* loop)
{
    TUPLE* br = loop->prePad->end->u.ins.prev;     // [approximate] the branch ending the block before the pad
    TUPLE* cmp;
    TUPLE* cmp2;
    TUPLE* ivleaf;
    TUPLE* prev;
    TUPLE* lim;
    TUPLE* oldSrc;
    LUR* lur;
    TUPLE* first;
    TUPLE* tgt;
    CONS_CELL* s;
    TY uty;
    int one;
    CONS_CELL* c;
    TBRLIST* l;
    int n;

    if (br == 0)
        return 0;
    while (!(br->u.h.iflags & 1)) {
        if (br->u.h.kind == TK_BLOCK)
            return 0;
        br = br->u.ins.prev;
        if (br == 0)
            return 0;
    }
    if (br->u.h.kind != TK_BRANCH)
        return 0;
    l = (TBRLIST*)br->u.br.ccsetters;
    if (l == 0)
        return 0;
    for (n = 0, c = (CONS_CELL*)l; c; c = (CONS_CELL*)c->iv)     // count the list nodes
        n++;
    if (n != 1)
        return 0;
    cmp = ((TCCLIST*)l)->setter;
    if (cmp == 0 || cmp->u.h.opcode != OPCMP)
        return 0;
    if (!((1 << ((cmp->u.h.type >> 12) & 0x1f)) & 0x1e))
        return 0;
    ivleaf = LOOP_LUR(loop)->iv;
    prev = TupFindPrevInstrBB(cmp);
    if (prev == 0)
        return 0;
    while (prev->u.instr.dst == 0 || TupCmpLeafs(ivleaf, prev->u.instr.dst) != 0) {
        TUPLE* d;
        for (d = prev->u.instr.dst; d; d = d->u.h.next)
            if (ItfPartialInterf(ivleaf, d))
                return 0;
        prev = prev->u.ins.prev;
        if (prev == 0)
            return 0;
        while (!(prev->u.h.iflags & 1)) {
            if (prev->u.h.kind == TK_BLOCK)
                return 0;
            prev = prev->u.ins.prev;
            if (prev == 0)
                return 0;
        }
    }
    if (prev->u.h.opcode != OPASSIGN)
        return 0;
    // find which compare operand is the IV (or the IV's source)
    if (TupCmpLeafs(ivleaf, cmp->u.instr.src) == 0)
        oldSrc = cmp->u.instr.src;
    else if (TupCmpLeafs(ivleaf, cmp->u.instr.src->u.h.next) == 0)
        oldSrc = cmp->u.instr.src->u.h.next;
    else if (TupCmpLeafs(prev->u.instr.src, cmp->u.instr.src) == 0)
        oldSrc = cmp->u.instr.src;
    else if (TupCmpLeafs(prev->u.instr.src, cmp->u.instr.src->u.h.next) == 0)
        oldSrc = cmp->u.instr.src->u.h.next;
    else
        return 0;
    if (ItfDefInRange(prev->u.h.next, cmp->u.ins.prev, prev->u.instr.src))
        return 0;
    lim = LOOP_LIMIT(loop);
    TupReplaceSrc(cmp, oldSrc, lim);
    // skip the loop when the limit is already reached
    n = 3;
    cmp2 = TupMakeTmpCompare(OPCMP, type_aryth(lim->u.h.type, prev->u.instr.src->u.h.type), lim, prev->u.instr.src, TupInsertBefore, cmp);
    lur = LOOP_LUR(loop);
    one = lur->step->u.icon.value == 1;
    if (!one)
        n = 4;
    br = TupMakeBranch(OPBRANCH, (unsigned char)n, *(TUPLE**)((char*)br->u.instr.src->u.sym.u.ssr + 0x33), cmp2->u.instr.dst, cmp2, TupInsertBefore, cmp);
    if (PogoFlag == 2)
        PogoHandleLateIntrinsicBranch(br, 0, 0);
    // in the pad: iv = limit, and each secondary iv += (limit - init) * its step
    TupMakeUnary(OPASSIGN, ivleaf->u.h.type, ivleaf, lim, TupInsertAfter, loop->pad->first)->u.ins.line = 0;
    uty = (TY)((ivleaf->u.h.type & 0xfff) | 0x2000);
    for (s = (CONS_CELL*)LOOP_SECIV(loop); s; s = s->next) {
        TUPLE* d;
        first = loop->pad->first;
        lur = LOOP_LUR(loop);
        if (lur->step->u.icon.value == 1)
            d = TupMakeTmpBinary(OPSUB, uty, lim, lur->init, TupInsertAfter, first);
        else
            d = TupMakeTmpBinary(OPSUB, uty, lur->init, lim, TupInsertAfter, first);
        d->u.ins.line = 0;
        if ((uty & 0xfff) != (s->iv->u.h.type & 0xfff)) {
            d = TupMakeTmpUnary(OPCONVERT, s->iv->u.h.type, d->u.instr.dst, TupInsertAfter, d);
            d->u.ins.line = 0;
        }
        d = TupMakeTmpBinary(OPMUL, s->iv->u.h.type, d->u.instr.dst, s->step, TupInsertAfter, d);
        d->u.ins.line = 0;
        d = TupMakeTmpBinary(OPADD, s->iv->u.h.type, d->u.instr.dst, s->iv, TupInsertAfter, d);
        d->u.ins.line = 0;
        TupMakeUnary(OPASSIGN, s->iv->u.h.type, s->iv, d->u.instr.dst, TupInsertAfter, d)->u.ins.line = 0;
    }
    // the latch branch goes away with its compare
    br = loop->tail->end->u.ins.prev;
    tgt = *(TUPLE**)((char*)br->u.instr.src->u.sym.u.ssr + 0x33);
    cmp = ((TCCLIST*)br->u.br.ccsetters)->setter;
    TupUnlink(cmp);
    TupFree(cmp);
    TupFreeList((TUPLE*)br->u.br.ccsetters);
    br->u.br.ccsetters = 0;
    TupRemove(br);
    if (PogoFlag == 2 && *(int*)((char*)tgt + 0x28) == 0)
        *(int*)((char*)tgt + 0x30) = 0;
    return 1;
}

// 10b90e40
int __fastcall LurUnrollLoop(FUNC* f, LOOP* lp)
{
    LUR* lur;
    int r = 0;
    LURTUP* n;

    if (lp->child == 0 && (lur = LOOP_LUR(lp)) != 0) {
        if (lur->cls != 7) {
            switch (lur->cls - 1) {
            case 0:
                r = LurUnrollDoLoop(lp, lur, f);
                break;
            case 1:
                if (LurUnrollWhileLoops != 0) {
                    LurUnrollWhileLoop(lp, lur, f);
                    r = 1;
                }
                break;
            case 2:
                if (LurUnrollDoWhileLoops != 0) {
                    r = LurUnrollDoWhileLoop(lp, f);
                }
                break;
            case 3:
                if (LurUnrollReductions != 0) {
                    LurUnrollReduction(f, lp);
                }
                break;
            case 5:
                r = LurTransformDoLoopWithOneIfIteration(lp);
            }
        }
        lur = LOOP_LUR(lp);
        if (lur != 0) {
            for (n = lur->freeList; n; n = n->next)
                TupFree(n->tup);
            lur->freeList = 0;
        }
    }
    return r;
}

// 10b90f10: trip count from the profile: back-edge count / entry count + 1; *out = the entry count
i64 __fastcall LurPogoBasedTripCount(LOOP* loop, i64* out)
{
    int n = 0;
    ARC* e;
    ARC* back;
    ARC* entry = 0;
    BLOCK* h = loop->head;

    for (e = (ARC*)h->n.preds; e; e = (ARC*)e->e.next_pred) {
        if (((BLOCK*)e->e.src)->number >= h->number)
            back = e;
        else
            entry = e;
        n++;
    }
    if (n == 2 && entry != 0 && entry->count != 0) {
        *out = entry->count;
        return back->count / entry->count + 1;
    }
    return 0;
}

// 10b90f90: division by a loop-invariant divisor that is cheap enough to keep in the unrolled body
static __forceinline int LurCheapSimpleLeaf(TUPLE* d)
{
    u8 k = d->u.h.kind;
    SYM* sym;

    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)d->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = d->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    return 1;
}

int __fastcall LurCheapDivision(LOOP* loop, TUPLE* t)
{
    TUPLE* dv;
    TUPLE* blk;

    if (((t->u.h.type & 0xf000) != 0x5000 || (~(u8)(CurFunc->pragstat >> 12) & 1))) {
        dv = t->u.instr.src->u.h.next;
        if (TKBIT(dv) & 0x380)
            return 1;
        if (!LurCheapSimpleLeaf(dv))
            return 0;
        blk = dv->u.leaf.pair;
        if (blk != 0) {
            blk = blk->u.leaf.pair;
            while (blk->u.h.kind != TK_BLOCK) {
                blk = blk->u.ins.prev;
                if (blk == 0)
                    return loop != blk->u.ins.x20.bb->loop;
            }
            return loop != blk->u.ins.x20.bb->loop;
        }
    }
    return 0;
}

// 10b91090 (regs: t esi)
int __fastcall LurAdmissibleTuple(LOOP* loop, TUPLE* t)
{
    short in;

    if (t->u.h.kind != TK_CALL && (t->u.h.kind != TK_TUPLIST || t->u.h.opcode != OPASM) && t->u.h.opcode != 0x298 &&
        (t->u.h.opcode != OPINTRINSIC || (in = t->u.intrin.intrin) == 0x11 || in == 0x10 || in == 0x9f ||
         in == 0xa0 || in == 0xa1 || in == 0xa2 || in == 0x5f7 || in == 0x5f8 || in == 0x5f5 || in == 0x5f6 ||
         in == 0xf)) {
        if ((TupQuerySideEffectHelper(t, 1) == 0 || t->u.h.kind == TK_BRANCH) && t->u.h.kind != TK_RETURN &&
            t->u.h.kind != TK_ENTRY &&
            (t->u.h.opcode != 0x291 || (t->u.h.type & 0xf000) == 0x5000 ||
             (t->u.instr.src->u.h.type & 0xf000) != 0x5000))
            return 1;
    }
    return 0;
}

// 10b91160: how often to unroll a counted do loop (0 = not at all); outs: blocks, tuples, branches
int __fastcall LurDetermineDoUnrollAmount(LOOP* loop, i64 a, i64 b, i64 c, int* outBlocks, int* outTuples,
                                          int* outBranches, int* outFull)
{
    int tuples, blocks, loads, stores, srcRegs, dstRegs, br, muls, divs, cmps, dbl, cmpbr;
    int r, k;
    union { i64 q; struct { int lo, hi; } w; } ua;
    int pa, pahi;

    ua.q = a;
    pa = ua.w.lo;
    pahi = ua.w.hi;

    if (!LurCountTuples(loop, &tuples, &blocks, &loads, &stores, &srcRegs, &dstRegs, &br, &muls, &divs, &cmps,
                        &dbl, &cmpbr)) {
        LOOP_LUR(loop)->cls = 0x13;
        return 0;
    }
    *outTuples = tuples;
    *outBlocks = blocks;
    *outBranches = br;
    *outFull = 0;
    if (c != 0 && (r = LurCompletelyUnroll(loop, c)) != 0) {
        *outFull = r;
        return r;
    }
    if (tuples > 0x80)
        return 0;
    if (stores != 0 && loads == 0)
        return 0;
    if (br == 0) {
        if (srcRegs == 0 && loads == 0)
            return 0;
        if (dstRegs == 0 && stores == 0)
            return 0;
    }
    if (stores == loads && br == 0)
        return 0;
    *outBranches = br;
    if (br == 0 && tuples > 0x32) {
        if (c >= 0 && (c > 0 || (u32)c != 0)) {
            if (c % 5 == 0)
                return 5;
            if (c % 4 == 0)
                return 4;
            if (c % 3 == 0)
                return 3;
            if (c % 2 == 0)
                return 2;
        }
        if (pahi < 0)
            return 0;
        if (pahi < 1 && pa < 0x4b)
            return 0;
        return 2;
    }
    if (blocks > 0xf)
        return 0;
    if (c >= 0 && (c > 0 || (u32)c > 1)) {
        k = (br == 0 || cmps != 0) ? 6 : 10;
        do {
            if (c % k == 0)
                return k;
            k--;
        } while (k > 1);
    }
    if (br > 0 && loads == 0 && stores == 0 && tuples < 0x55)
        return 8;
    if (pa != 0 || pahi != 0) {
        k = (br == 0 || cmps != 0) ? 6 : 10;
        do {
            if (a % k == 0)
                return k;
            k--;
        } while (k > 1);
    }
    if (PogoFlag == 2 && pahi < 1) {
        if (pahi < 0)
            return 0;
        if (pa < 2)
            return 0;
    }
    if (c == 0)
        return 4;
    return 8;
}

// 10b91410: unroll amount for while / do-while loops
int __fastcall LurDetermineWhileUnrollAmount(LOOP* loop, i64 a, int* outTuples, int* outBlocks, int* outBranches)
{
    int tuples, blocks, loads, stores, srcRegs, dstRegs, br, muls, divs, cmps, dbl, cmpbr;
    int k;

    if (!LurCountTuples(loop, &tuples, &blocks, &loads, &stores, &srcRegs, &dstRegs, &br, &muls, &divs, &cmps,
                        &dbl, &cmpbr)) {
        if (LOOP_LUR(loop) != 0)
            LOOP_LUR(loop)->cls = 0xb;
    } else {
        *outBlocks = tuples;
        *outBranches = br;
        *outTuples = blocks;
        if (tuples <= 0x60) {
            if (PogoFlag == 2) {
                if (a > 0x40) {
                    if (a > 1000)
                        return 0x10;
                    if (a > 500)
                        return 8;
                    if (a > 200)
                        return 4;
                    k = 10;
                    do {
                        if (a % k == 0)
                            return k;
                        k--;
                    } while (k > 2);
                }
                return (tuples < 0xc) * 2 + 2;
            }
            if (br > 0 && cmpbr == 0)
                return (tuples < 0x18) * 4 + 4;
            if (tuples < 0xc)
                return 4;
            return (cmpbr != 0 ? -2 : 0) + 2;
        }
    }
    return 0;
}

// 10b91590: may the loop be completely unrolled (returns the trip count if so)
int __fastcall LurCompletelyUnroll(LOOP* loop, i64 tc)
{
    BLOCK* b;
    TUPLE* t;
    int n = 0;
    int r = 0;

    if (tc <= 10) {
        for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
            n++;
        if (n >= 5)
            return 0;
        n = 0;
        for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
                n++;
        if (n < 0x2d)
            r = (int)tc;
    }
    return r;
}

// 10b91600: copy the loop's pad-side compare block for a peel guard (regs: loop edi); *last = last tuple copied
TUPLE* __fastcall LurCreatePeelGuard(BLOCK* b, TUPLE** last)
{
    TUPLE* br = b->end->u.ins.prev;
    TUPLE* savedFirst = 0;
    TUPLE* savedPrev = 0;
    TUPLE* s;
    TUPLE* copy;
    TUPLE* cl;

    if (b->first->u.h.next != br) {
        savedPrev = br->u.ins.prev;
        savedFirst = b->first->u.h.next;
        for (s = br->u.instr.src; s; s = s->u.h.next)
            if ((TKBIT(s) & 6) && s->u.reg.sym->def != 0)
                TupChangeSDSUtoSDMU(s->u.reg.sym->def);
        b->first->u.h.next = br;
        br->u.ins.prev = b->first;
    }
    cl = b->end->u.ins.prev->u.h.next;           // terminator of the copied range
    b->end->u.ins.prev->u.h.next = 0;
    copy = TupCopyUniqueList(b->first);
    b->end->u.ins.prev->u.h.next = cl;
    if (savedFirst != 0) {
        b->first->u.h.next = savedFirst;
        br->u.ins.prev = savedPrev;
    }
    for (cl = copy; cl->u.h.next; cl = cl->u.h.next)
        ;
    *last = cl;
    return copy;
}

// 10b916c0: does the branch leave the loop (regs: br eax)
__declspec(noinline) int __fastcall LurEarlyExit(LOOP* loop, TUPLE* br)
{
    TUPLE* t = ((SSR_LABEL*)br->u.instr.src->u.sym.u.ssr)->tuple->u.ins.prev;

    for (;;) {
        if (t == 0)
            ICE(0x21b9);
        if (t->u.h.kind == TK_BLOCK)
            break;
        t = t->u.ins.prev;
    }
    return t->u.ins.x20.bb->loop != loop;
}

// 10b91710: final-value code on the exit path of a multi-exit loop
void __fastcall LurGenFinalValueCode(LOOP* loop, TUPLE* br, TUPLE* where, TUPLE* val, int n)
{
    SSR_LABEL* lab;
    TUPLE* lt;
    TUPLE* node;
    TUPLE* last;
    TUPLE* t;
    TUPLE* c;
    CONS_CELL* cc;

    if (n != 0 || LOOP_SECIV(loop) != 0) {
        lab = newlabel();
        lt = TupMakeLabel(lab);
        TupInsertBefore(where, lt);
        lt->u.ins.line = where->u.ins.line;
        TupRemoveFromBranchList(br, ((SSR_LABEL*)br->u.instr.src->u.sym.u.ssr)->tuple);
        br->u.instr.src->u.sym.u.ssr = (SSR*)lab;
        TupAddToBranchList(lt, br);
        last = lt;
        if (val != 0 && n > 0) {
            c = TupMakeIntConst(0, (i64)n * LOOP_LUR(loop)->step->u.icon.value);
            t = TupMakeTmpBinary(OPADD, val->u.h.type, TupCopy(val), c, TupInsertAfter, last);
            t->u.ins.line = br->u.ins.line;
            last = TupMakeUnary(OPASSIGN, t->u.instr.dst->u.h.type, TupCopy(val), TupCopy(t->u.instr.dst),
                                TupInsertAfter, t);
            last->u.ins.line = t->u.ins.line;
        }
        for (cc = LOOP_SECIV(loop); cc; cc = cc->next) {
            if (cc->dom == 0 && cc->postdom == 0)
                continue;
            {
                TUPLE* iv = cc->iv;
                i64 k = (cc->postdom == 0 ? n + 1 : n) * cc->step->u.icon.value;
                TUPLE* kc = TupAlloc(TK_ICONST);
                SYM* tmp;
                TUPLE* tr;

                kc->u.h.type = iv->u.h.type;
                kc->u.h.opcode = OPICONST;
                kc->u.icon.value = TupFixIval(k, iv->u.h.type);
                tmp = SymMakeTmpReg(iv->u.h.type);
                tr = TupAlloc(TK_REG);
                tr->u.h.opcode = OPREG;
                tr->u.h.type = iv->u.h.type;
                tr->u.reg.sym = tmp;
                tr->u.reg.reg = tmp;
                t = TupMakeBinary(OPADD, iv->u.h.type, tr, TupCopy(iv), kc, TupInsertAfter, last);
                tmp->def = t;
                t->u.ins.line = last->u.ins.line;
                last = TupMakeUnary(OPASSIGN, t->u.instr.dst->u.h.type, TupCopy(iv), TupCopy(t->u.instr.dst),
                                    TupInsertAfter, t);
                last->u.ins.line = t->u.ins.line;
            }
        }
        TupMakeBranch(OPGOTO, 0, 0, 0, 0, TupInsertAfter, last);
    }
}

// 10b91a20
int __fastcall LurMultipleExits(LOOP* loop)
{
    LOOPEXIT* e = loop->exits;
    int n = 0;

    for (; e; e = e->next)
        if (++n > 1)
            return 1;
    return 0;
}

// 10b91a50: the label of the block outside the loop that the exits go to, creating it if the block has none
TUPLE* __fastcall LurDeriveExitLabel(LOOP* loop)
{
    LOOPEXIT* e;
    GREDGE* ed;
    TUPLE* first = 0;
    BLOCK* dstb = 0;
    BLOCK* d;
    TUPLE* lt;
    SSR_LABEL* sl;

    for (e = loop->exits; e; e = e->next)
        for (ed = e->block->n.succs; ed; ed = ed->next_succ) {
            d = (BLOCK*)ed->dst;
            if (d->loop != loop) {
                first = d->first->u.h.next;
                dstb = d;
            }
        }
    if (first->u.h.kind != TK_LABEL) {
        // the original inlines TupAlloc(TK_LABEL), TupMakeLabel and TupInsertBefore
        sl = newlabel();
        lt = TupSizeFreeList[0x38];
        if (lt != 0) {
            TupSizeFreeList[0x38] = lt->u.h.next;
            memset(lt, 0, 0x38);
        } else if ((lt = TupSizeFreeList[0x3c]) != 0) {
            TupSizeFreeList[0x3c] = lt->u.h.next;
            memset(lt, 0, 0x38);
        } else {
            lt = getmem(0, 0x38);
        }
        lt->u.h.kind = TK_LABEL;
        lt->u.h.opcode = OPLABEL;
        lt->u.ins.x24.label = sl;
        sl->tuple = lt;
        lt->u.ins.line = 0;
        lt->u.ins.x20.bb = dstb;
        lt->u.ins.prev = first->u.ins.prev;
        first->u.ins.prev = lt;
        lt->u.h.next = first;
        lt->u.ins.prev->u.h.next = lt;
        return lt;
    }
    return first;
}

// 10b91b30: copy the loop body in front of the pad (regs: loop esi, where edi); *last = last tuple copied
TUPLE* __fastcall LurPeelBody(LOOP* loop, TUPLE* t, TUPLE** last, TUPLE* where, int n)
{
    TUPLE* saved;
    TUPLE* copy;
    TUPLE* p;

    // unlink t, copy the body list, relink t after the head's first tuple
    if (t->u.ins.prev)
        t->u.ins.prev->u.h.next = t->u.h.next;
    if (t->u.h.next)
        t->u.h.next->u.ins.prev = t->u.ins.prev;
    t->u.ins.prev = 0;
    t->u.h.next = 0;
    saved = where->u.h.next;
    where->u.h.next = 0;
    copy = TupCopyUniqueList(loop->head->first);
    where->u.h.next = saved;
    p = loop->head->first;
    t->u.h.next = p->u.h.next;
    p->u.h.next = t;
    t->u.ins.prev = p;
    t->u.h.next->u.ins.prev = t;
    for (p = copy; p->u.h.next; p = p->u.h.next)
        ;
    *last = p;
    return copy;
}

// 10b91bb0: a new empty block after the loop's first block (regs: f edi)
BLOCK* __fastcall LurNewBlock(FUNC* f, BLOCK* after, BLOCK* like)
{
    TUPLE* t = TupAlloc(TK_BLOCK);
    TUPLE* p = after->first->u.ins.prev;
    BLOCK* nb;
    TUPLE* e = after->first;
    TUPLE* q = p->u.h.next;

    t->u.h.opcode = OPBLOCK;
    t->u.ins.line = 0;
    t->u.h.next = q;
    p->u.h.next = t;
    t->u.ins.prev = p;
    q->u.ins.prev = t;
    nb = (BLOCK*)GrInsertNode(&f->fg->g, (GRNODE*)after);
    nb->number = -1;
    nb->eh_depth = -1;
    nb->first = t;
    nb->end = e;
    nb->f17e = 0;
    t->u.ins.x20.bb = nb;
    if (nb->n.prev != 0)
        ((BLOCK*)nb->n.prev)->end = t;
    nb->f17e = like->f17e;
    nb->eh_depth = like->eh_depth;
    nb->loop = like->loop;
    return nb;
}

// 10b91c50: dst = a op b; consts are retyped to the operation's int/non-int class (regs: a eax, b ebx)
__declspec(noinline) TUPLE* __fastcall LurGenBinary(unsigned long op, TUPLE* dst, TUPLE* a, TUPLE* b, TUPLE* where)
{
    TY ty = dst ? dst->u.h.type : b->u.h.type;
    TUPLE* r;

    if (a->u.h.kind == TK_ICONST && ((a->u.h.type & 0xf000) == 0x1000) != ((ty & 0xf000) == 0x1000))
        a = TupMakeIntConst(ty, a->u.icon.value);
    if (b->u.h.kind == TK_ICONST && ((b->u.h.type & 0xf000) == 0x1000) != ((ty & 0xf000) == 0x1000))
        b = TupMakeIntConst(ty, b->u.icon.value);
    if (dst != 0) {
        r = TupMakeBinary(op, ty, dst, a, b, TupInsertBefore, where);
        if (dst->u.h.kind == TK_REG && dst->u.reg.sym->kind == SK_TMP)
            dst->u.reg.sym->def = r;
        return r;
    }
    return TupMakeTmpBinary(op, ty, a, b, TupInsertBefore, where);
}

// a new temporary register leaf of type ty (the SymMakeTmpReg + TupAlloc(TK_REG) pattern the unroller repeats)
static TUPLE* LurNewTmpLeaf(TY ty)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* l = TupAlloc(TK_REG);

    l->u.h.opcode = OPREG;
    l->u.h.type = ty;
    l->u.reg.sym = s;
    l->u.reg.reg = s;
    return l;
}

// 10b91d40: emit the trip-count computation ((limit - init) / step with the compare's adjustment) in block `pad`
TUPLE* __fastcall LurInsertTripCountCode(LOOP* loop, BLOCK* pad)
{
    TUPLE* br = loop->tail->end->u.ins.prev;
    LUR* lur = LOOP_LUR(loop);
    TUPLE* init = lur->init;
    TUPLE* limit = lur->limit;
    TUPLE* step = lur->step;
    TUPLE* ins;
    TUPLE* tmp;
    TUPLE* cv;
    TUPLE* d;
    TUPLE* kc;
    TY ty;
    u8 c0, c1, c2, c3, cc;

    ty = (((step->u.h.type & 0xfff) > 4) ? 8 : 4) | 0x1000;
    ins = pad->end->u.ins.prev->u.ins.prev;
    if (TupCmpLeafs(lur->iv, ins->u.instr.src) == 0) {
        c0 = 5; c1 = 3; c2 = 6; c3 = 4;
    } else {
        c0 = 6; c1 = 4; c2 = 5; c3 = 3;
    }
    tmp = LurNewTmpLeaf(ty);
    if (init->u.h.type != ty) {
        cv = TupMakeTmpUnary(0x291, ty, init, TupInsertBefore, ins);
        init = cv->u.instr.dst;
    }
    if (limit->u.h.type != ty) {
        cv = TupMakeTmpUnary(0x291, ty, limit, TupInsertBefore, ins);
        limit = cv->u.instr.dst;
    }
    cc = ((u8*)br)[10] & 0xf;
    if (cc == c0) {
        d = LurGenBinary(OPSUB, 0, limit, init, ins)->u.instr.dst;
    } else if (cc == c1) {
        d = LurGenBinary(OPSUB, 0, limit, init, ins)->u.instr.dst;
        d = LurGenBinary(OPADD, 0, d, TupMakeIntConst(ty, step->u.icon.value + ((step->u.icon.value <= 0) ? 1 : -1)), ins)->u.instr.dst;
    } else if (cc == c2) {
        d = LurGenBinary(OPSUB, 0, TupMakeIntConst(ty, -step->u.icon.value), init, ins)->u.instr.dst;
        d = LurGenBinary(OPADD, 0, d, limit, ins)->u.instr.dst;
    } else if (cc == c3) {
        kc = TupMakeIntConst(ty, -step->u.icon.value);
        d = LurGenBinary(OPSUB, 0, kc, init, ins)->u.instr.dst;
        d = LurGenBinary(OPADD, 0, d, TupMakeIntConst(ty, kc->u.icon.value - 1), ins)->u.instr.dst;
    } else {
        return 0;
    }
    return LurGenBinary(OPDIV, tmp, d, step, ins)->u.instr.dst;
}

// 10b91f90: update the profile counts for a peeled loop (regs: loop eax)
void __fastcall LurPeelLoop(FUNC* f, LOOP* loop, int n)
{
    BLOCK* pre;
    TUPLE* from;
    TUPLE* to;
    TUPLE* last;

    *PogoLurGuardAndPeel_li += (i64)PogoLurGuardAndPeel_peelAmount * -100000000;
    pre = loop->pad ? loop->pad : loop->prePad;
    from = *(TUPLE**)((char*)pre->end + 0x10);
    to = loop->tail->end;
    last = *(TUPLE**)to;
    if (last->u.h.kind == 0x1b)
        to = last;
    PogoPlaceScaleProbes(from, to);
    PogoLurUpdateLoopBranch(*(TUPLE**)loop->head->first);
}

// 10b91ff0: instr uses operand (an IV or a memory ref based on it); add amt to the IV right before it
TUPLE* __fastcall LurInsertIntermediateIv(TUPLE* instr, TUPLE* iv, TUPLE* operand, i64 amt)
{
    TY ty;
    TUPLE* a = iv;
    TUPLE* cv;
    TUPLE* c;
    TUPLE* t;
    TUPLE* nb;

    ty = (operand->u.h.kind == TK_INDIR || operand->u.h.kind == TK_EA)
             ? operand->u.mem.base->u.h.type : operand->u.h.type;
    if (!TyCompatible(operand->u.h.type, ty)) {
        cv = TupMakeTmpUnary(0x291, ty, TupCopy(iv), TupInsertBefore, instr);
        cv->u.ins.line = instr->u.ins.line;
        ty = cv->u.instr.dst->u.h.type;
        a = cv->u.instr.dst;
    }
    c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = ty;
    c->u.icon.value = TupFixIval(amt, ty);
    t = LurGenBinary(amt < 0 ? OPSUB : OPADD, 0, a, c, instr);
    t->u.ins.line = instr->u.ins.line;
    if (operand->u.h.kind != TK_INDIR && operand->u.h.kind != TK_EA) {
        TupReplaceSrc(instr, operand, TupCopy(t->u.instr.dst));
        return t;
    }
    nb = TupCopy(t->u.instr.dst);
    c = TupMakeIndir(OPBASED, operand->u.h.type, operand->u.mem.sym, operand->u.mem.disp, nb, 0,
                     operand->u.mem.pas, operand->u.mem.align);
    TupReplaceSrc(instr, operand, c);
    return t;
}

// 10b92160: rename the use of the IV's variable in `instr` by inserting an intermediate IV (regs: iv ebx)
static __forceinline int LurRenameSimpleLeaf(TUPLE* d)
{
    u8 k = d->u.h.kind;
    SYM* sym;

    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)d->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = d->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    return 1;
}

TUPLE* __fastcall LurRenameInstr(TUPLE* iv, TUPLE* instr, int n, i64 stride)
{
    SYM* ivs = iv->u.reg.sym;
    TUPLE* result = 0;
    TUPLE* o;

    for (o = instr->u.instr.src; o; o = o->u.h.next) {
        u8 k = o->u.h.kind;

        if (k == TK_INDIR || k == TK_EA) {
            if (o->u.mem.base->u.reg.sym->base == ivs->base && o->u.mem.base->u.reg.sym->offset == ivs->offset) {
                if (result != 0)
                    ICE(0x249f);
                return LurInsertIntermediateIv(instr, iv, o, (i64)n * stride);
            }
        } else if (LurRenameSimpleLeaf(o) || k == TK_SYM) {
            if (o->u.reg.sym->base == ivs->base && o->u.reg.sym->offset == ivs->offset)
                result = LurInsertIntermediateIv(instr, iv, o, (i64)n * stride);
        }
    }
    return result;
}

// unlink t from the instruction stream
static void LurUnlink(TUPLE* t)
{
    if (t->u.ins.prev)
        t->u.ins.prev->u.h.next = t->u.h.next;
    if (t->u.h.next)
        t->u.h.next->u.ins.prev = t->u.ins.prev;
    t->u.ins.prev = 0;
    t->u.h.next = 0;
}

// 10b922d0: remove the IV increments (regs: loop ebx)
void __fastcall LurRemoveIvStride(LOOP* loop)
{
    CONS_CELL* c;
    TUPLE* t;
    TUPLE* nx;

    for (c = LOOP_SECIV(loop); c; c = c->next) {
        if (c->dom != 0 || c->postdom != 0) {
            t = c->instr;
            nx = t->u.h.next;
            if (nx->u.h.opcode == OPASSIGN && nx->u.instr.src != 0)
                LurUnlink(nx);
            LurUnlink(t);
        }
    }
    if (LOOP_LUR(loop) != 0 && (t = *(TUPLE**)((char*)LOOP_LUR(loop) + 0x48)) != 0) {
        nx = t->u.h.next;
        if (nx->u.h.opcode == OPASSIGN && nx->u.instr.src != 0)
            LurUnlink(nx);
        LurUnlink(t);
    }
}

// 10b923b0: rename the IV uses in the copy `list` of the loop body for iteration n
void __fastcall LurRenameIvs(LOOP* loop, TUPLE* list, int n)
{
    LUR* lur = LOOP_LUR(loop);
    CONS_CELL* c;
    TUPLE* t;
    i64 stride;

    if (lur != 0 && n > 0 && lur->iv != 0) {
        stride = lur->step->u.icon.value;
        for (t = list; t; t = t->u.h.next)
            if (t->u.h.iflags & 1)
                LurRenameInstr(lur->iv, t, n, stride);
    }
    for (c = LOOP_SECIV(loop); c; ) {
        if ((c->dom == 0 && c->postdom == 0) || (c->postdom != 0 && n == 0)) {
            c = c->next;
        } else {
            stride = c->step->u.icon.value;
            for (t = list; t; t = t->u.h.next)
                if (t->u.h.iflags & 1) {
                    if (c->dom != 0)
                        LurRenameInstr(c->iv, t, n + 1, stride);
                    else
                        LurRenameInstr(c->iv, t, n, stride);
                }
            c = c->next;
        }
    }
}

// 10b92490: after complete unrolling, set the IV and secondary IVs to their final values before `where`
void __fastcall LurCalculateFinalValues(LOOP* loop, u8 cc, TUPLE* where)
{
    LUR* lur = LOOP_LUR(loop);
    TUPLE* limit = lur->limit;
    TUPLE* init = lur->init;
    TUPLE* step = lur->step;
    TUPLE* d;
    TUPLE* t;
    TUPLE* last;
    TUPLE* cnt;
    CONS_CELL* c;
    TY ty = where->u.ins.line;       // [approximate] type of the compare is read from the instruction
    i64 sv = step->u.icon.value;

    if (cc == 5) {
        d = LurGenBinary(OPSUB, 0, limit, init, where);
        d = LurGenBinary(OPADD, 0, d->u.instr.dst, step, where);
        cnt = LurGenBinary(OPDIV, 0, d->u.instr.dst, step, where);
    } else {
        if (cc == 3) {
            d = LurGenBinary(OPSUB, 0, limit, init, where);
            d = LurGenBinary(OPADD, 0, d->u.instr.dst, TupMakeIntConst(0, sv - 1), where);
        } else if (cc == 6) {
            d = LurGenBinary(OPSUB, 0, TupMakeIntConst(0, -sv), init, where);
            d = LurGenBinary(OPADD, 0, d->u.instr.dst, limit, where);
        } else {
            d = LurGenBinary(OPSUB, 0, TupMakeIntConst(0, -sv), init, where);
            d = LurGenBinary(OPADD, 0, d->u.instr.dst, TupMakeIntConst(0, sv + 1), where);
        }
        cnt = LurGenBinary(OPDIV, 0, d->u.instr.dst, step, where);
    }
    t = LurGenBinary(OPMUL, 0, cnt->u.instr.dst, step, where);
    t = LurGenBinary(OPADD, 0, t->u.instr.dst, init, where);
    TupChangeSDSUtoSDMU(t->u.instr.dst);
    last = TupMakeUnary(OPASSIGN, t->u.instr.dst->u.h.type, TupCopy(lur->iv), TupCopy(t->u.instr.dst),
                        TupInsertAfter, t);
    last->u.ins.line = t->u.ins.line;
    for (c = LOOP_SECIV(loop); c; c = c->next) {
        TUPLE* m;
        TUPLE* a;
        TUPLE* tl;

        if (c->dom == 0 && c->postdom == 0)
            continue;
        m = cnt->u.instr.dst;
        if (m->u.h.type != c->iv->u.h.type) {
            TUPLE* nl = LurNewTmpLeaf(c->iv->u.h.type);
            TUPLE* cv = TupMakeUnary(0x291, c->iv->u.h.type, nl, m, TupInsertAfter, last);
            nl->u.reg.sym->def = cv;
            m = cv->u.instr.dst;
        }
        tl = LurNewTmpLeaf(m->u.h.type);
        a = TupMakeBinary(OPMUL, m->u.h.type, tl, TupCopy(m), TupCopy(c->step), TupInsertAfter, last);
        tl->u.reg.sym->def = a;
        a->u.ins.line = t->u.ins.line;
        tl = LurNewTmpLeaf(c->iv->u.h.type);
        t = TupMakeBinary(OPADD, c->iv->u.h.type, tl, TupCopy(c->iv), TupCopy(a->u.instr.dst), TupInsertAfter, a);
        tl->u.reg.sym->def = t;
        t->u.ins.line = a->u.ins.line;
        last = TupMakeUnary(OPASSIGN, t->u.instr.dst->u.h.type, TupCopy(c->iv), TupCopy(t->u.instr.dst),
                            TupInsertAfter, t);
        last->u.ins.line = t->u.ins.line;
    }
}

// 10b92990: replace the loop by tc copies of its body
void __fastcall LurCompletelyUnrollLoop(LOOP* loop, i64 tc)
{
    TUPLE* br = loop->tail->end->u.ins.prev;
    u8 cc = ((u8*)br)[10] & 0xf;
    TUPLE* tailEnd = br->u.ins.prev;
    LOOPEXIT* e;
    TUPLE* last;
    TUPLE* body;
    TUPLE* copy;
    TUPLE* p;
    TUPLE* q;
    TUPLE* r;
    TUPLE* saved;
    int n, count;

    n = 0;
    for (e = loop->exits; e; e = e->next)
        if (++n > 1)
            return;
    LurDeriveExitLabel(loop);
    if (LurPerformIvRenaming != 0 && tc >= 0 && (tc > 0 || (u32)tc > 1))
        LurRemoveIvStride(loop);
    last = tailEnd->u.ins.prev;
    if (PogoFlag == 2) {
        PogoLurUnrollFixed(loop, (int)tc, 0);
        ((SSR_LABEL*)br->u.instr.src->u.sym.u.ssr)->tuple->u.label.f30 = 0;
    }
    TupFreeList(br->u.br.ccsetters);
    br->u.br.ccsetters = 0;
    TupRemove(br);
    last->u.h.next = tailEnd->u.h.next;
    tailEnd->u.h.next->u.ins.prev = last;
    TupFree(tailEnd);
    saved = last->u.h.next;
    count = 0;
    p = last;
    if (tc - (tc == 0) >= 0 && (tc - (tc == 0) != 0 || tc != 1)) {
        do {
            r = last->u.h.next;
            last->u.h.next = 0;
            copy = TupCopyUniqueList(loop->head->first);
            for (q = copy; q->u.h.next; ) q = q->u.h.next;
            last->u.h.next = r;
            {
                TUPLE* w = loop->head->first;
                TUPLE* c2 = copy;
                for (; c2; c2 = c2->u.h.next, w = w->u.h.next)
                    if (c2->u.h.iflags & 1)
                        c2->u.ins.x24.bb = w->u.ins.x24.bb;
            }
            if (LurPerformIvRenaming != 0 && tc >= 0 && (tc > 0 || (u32)tc > 1)) {
                LurRenameIvs(loop, copy, count + 1);
                LurModifyInterf(loop, copy);
            }
            p->u.h.next = copy;
            copy->u.ins.prev = p;
            saved->u.ins.prev = q;
            q->u.h.next = saved;
            count++;
            p = q;
        } while (count < tc - (tc == 0) && (u32)count < (u32)tc - 1);
    }
    if (LurPerformIvRenaming != 0 && tc >= 0 && (tc > 0 || (u32)tc > 1))
        LurCalculateFinalValues(loop, cc, saved);
    r = last->u.h.next;
    last->u.h.next = 0;
    LurRenameIvs(loop, last, 0);
    last->u.h.next = r;
}

// 10b92b90: a = x - (n-1)*step upper bound check value
TUPLE* __fastcall LurGenUpperCheck(TUPLE** where, TUPLE* ref, i64 step, int n)
{
    TY ty = ref->u.h.type;
    TUPLE* c = TupAlloc(TK_ICONST);
    TUPLE* tl;
    TUPLE* t;

    c->u.h.opcode = OPICONST;
    c->u.h.type = ty;
    c->u.icon.value = TupFixIval((i64)(n - 1) * step, ty);
    tl = LurNewTmpLeaf(ty);
    t = TupMakeBinary(OPSUB, ty, tl, TupCopy(ref), c, TupInsertAfter, *where);
    tl->u.reg.sym->def = t;
    *where = t;
    return t->u.instr.dst;
}

// 10b92c50: put the removed IV strides back (at the loop tail / after the branch's label) as `iv = iv +- step`
void __fastcall LurRestoreIvStrides(LOOP* loop)
{
    CONS_CELL* c = LOOP_SECIV(loop);
    TUPLE* br = loop->tail->end->u.ins.prev;
    TUPLE* instr;
    TUPLE* where;
    TUPLE* lc;
    TUPLE* a;
    TY ty;
    LUR* lur;

    for (; c; c = c->next) {
        if (c->dom == 0 && c->postdom == 0)
            continue;
        instr = c->instr;
        if (instr->u.h.opcode != OPADD && instr->u.h.opcode != OPSUB)
            ICE(0x2881);
        if (c->dom == 0)
            where = br->u.ins.prev->u.ins.prev;
        else
            where = ((SSR_LABEL*)br->u.instr.src->u.sym.u.ssr)->tuple;
        TupInsertAfter(where, instr);
        ty = instr->u.instr.dst->u.h.type;
        lc = TupCopy(c->iv);
        if (lc->u.h.kind != TK_DATAADDR && lc->u.h.kind != TK_CODEADDR)
            lc->u.reg.sym = SymMakeEquiv(lc->u.reg.sym, ty, 0, 0);
        TupChangeLeafType(lc, ty);
        a = TupMakeUnary(OPASSIGN, instr->u.instr.dst->u.h.type, lc, TupCopy(instr->u.instr.dst), TupInsertAfter, instr);
        a->u.ins.line = instr->u.ins.line;
    }
    lur = LOOP_LUR(loop);
    instr = *(TUPLE**)((char*)lur + 0x48);
    if (instr->u.h.opcode != OPADD && instr->u.h.opcode != OPSUB)
        ICE(0x289c);
    where = br->u.ins.prev->u.ins.prev;
    TupInsertAfter(where, instr);
    lc = TupChangeLeafType(TupCopy(lur->iv), instr->u.instr.dst->u.h.type);
    TupMakeUnary(OPASSIGN, instr->u.instr.dst->u.h.type, instr->u.instr.dst, lc, TupInsertAfter, instr);
}

// 10b92e10: emit `iv = iv + n*step` (and the secondary IVs' updates) at `where`
TUPLE* __fastcall LurGenerateNewStrideCode(LOOP* loop, int n, TUPLE* unused1, TUPLE* unused2, TUPLE* where)
{
    LUR* lur;
    TUPLE* iv;
    TUPLE* c;
    TUPLE* tl;
    TUPLE* t;
    TUPLE* asg;
    CONS_CELL* cc;
    TY ty;

    LurRestoreIvStrides(loop);
    lur = LOOP_LUR(loop);
    iv = lur->iv;
    ty = iv->u.h.type;
    c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = ty;
    c->u.icon.value = TupFixIval((i64)n * lur->step->u.icon.value, ty);
    tl = LurNewTmpLeaf(ty);
    t = TupMakeBinary(OPADD, ty, tl, TupCopy(iv), c, TupInsertAfter, where);
    tl->u.reg.sym->def = t;
    t->u.ins.line = where->u.ins.line;
    asg = TupMakeUnary(OPASSIGN, t->u.instr.dst->u.h.type, TupCopy(iv), TupCopy(t->u.instr.dst), TupInsertAfter, t);
    asg->u.ins.line = t->u.ins.line;
    for (cc = LOOP_SECIV(loop); cc; cc = cc->next) {
        if (cc->dom == 0 && cc->postdom == 0)
            continue;
        ty = cc->iv->u.h.type;
        c = TupAlloc(TK_ICONST);
        c->u.h.opcode = OPICONST;
        c->u.h.type = ty;
        c->u.icon.value = TupFixIval((i64)n * cc->step->u.icon.value, ty);
        tl = LurNewTmpLeaf(cc->iv->u.h.type);
        t = TupMakeBinary(OPADD, ty, tl, TupCopy(cc->iv), c, TupInsertBefore, asg->u.ins.prev);
        tl->u.reg.sym->def = t;
        t->u.ins.line = asg->u.ins.line;
        asg = TupMakeUnary(OPASSIGN, t->u.instr.dst->u.h.type, TupCopy(cc->iv), TupCopy(t->u.instr.dst),
                           TupInsertAfter, t);
        asg->u.ins.line = t->u.ins.line;
    }
    return asg;
}

// ---- Disam*: linearisation of an address expression into  sum(coef * var) + constant (opt.h, globlopt-adjacent)

static TY DisamFinalType;

// 10b93140
TUPLE* __fastcall DisamFinalValue(void)
{
    PTERM* p;
    PTERM* end = &PtermVector[16];

    for (p = PtermVector; p < end; p++) {
        if (p->sym != 0 || p->coef != 0 || p->var != 0 || p->coef2 != 0 || p->w8 != 0)
            return 0;
    }
    if (PtermIndep.indep == 0 && PtermIndep.c0 == 0 && PtermIndep.d8 == 0 && PtermIndep.sym == 0 &&
        PtermIndep.k != 0)
        return TupMakeIntConst(0x1008, PtermIndep.k);
    return 0;
}

// 10b931c0 (regs: leaf esi)
int __fastcall DisamParseTerminal(TUPLE* leaf)
{
    if (TKBIT(leaf) & 0x380) {
        if (PTermParseIsNegative != 0)
            PtermIndep.k += leaf->u.icon.value * PTermParseIsNegative;
        else
            PtermIndep.k += leaf->u.icon.value;
        return 1;
    }
    if (leaf->u.h.kind == TK_SYM) {
        if (PtermIndep.sym != 0) {
            if (PTermParseIsNegative == 0)
                return 0;
            if (PtermIndep.sym->u.sym.u.sym == leaf->u.sym.u.sym) {
                PtermIndep.sym = 0;
                return 1;
            }
        } else {
            PtermIndep.sym = TupCopy(leaf);
        }
        return 1;
    }
    return 0;
}

// 10b93260 (regs: p eax, leaf edx): fold a constant or the multiplier symbol into the term's coefficient
int __fastcall DisamMultiplierResolution(PTERM* p, TUPLE* leaf)
{
    if (TKBIT(leaf) & 0x380) {
        if (PTermParseIsNegative == -1)
            p->coef -= leaf->u.icon.value;
        else
            p->coef += leaf->u.icon.value;
        if (p->coef == 0 && p->sym == 0)
            p->var = 0;
        return 1;
    } else if (leaf->u.h.kind == TK_SYM) {
        if (PTermParseIsNegative != 0) {
            if (p->sym != leaf->u.sym.u.sym)
                return 0;
            p->sym = 0;
        } else {
            if (p->sym != leaf->u.sym.u.sym)
                return 0;
        }
    } else {
        return 0;
    }
    if (p->coef == 0 && p->sym == 0)
        p->var = 0;
    return 1;
}

// 10b932f0 (regs: var ebx): add coef * var to the term vector
int __fastcall DisamParseMultTerms(TUPLE* var, TUPLE* coef)
{
    int i, free = -1;
    PTERM* p = 0;

    for (i = 0; i < 16; i++) {
        p = &PtermVector[i];
        if (p->var == 0) {
            free = i;
        } else if (p->var == var->u.sym.u.sym) {
            goto found;
        }
    }
    if (free < 0)
        return 0;
    p = (PTERM*)&PtermIndep;            // the original falls through to the slot after the vector
found:
    if (p->var == 0) {
        p->var = var->u.sym.u.sym;
        if (coef == 0) {
            p->coef = 1;
            return 1;
        }
        if (!(TKBIT(coef) & 0x380)) {
            if (coef->u.h.kind == TK_SYM)
                p->sym = coef->u.sym.u.sym;
            return 1;
        }
        p->coef = coef->u.icon.value;
        return 1;
    }
    return DisamMultiplierResolution(p, coef);
}

// 10b933a0: parse a multiply by a constant (or by a symbol)
int __fastcall DisamParseMultiply(TUPLE* t)
{
    TUPLE* s0 = t->u.instr.src;
    TUPLE* s1;

    if (((TKBIT(s0) & 6) && s0->u.reg.sym->def != 0) ||
        ((TKBIT(s0->u.h.next) & 6) && s0->u.h.next->u.reg.sym->def != 0))
        return 0;
    s0 = t->u.instr.src;
    s1 = s0->u.h.next;
    if (((TKBIT(s0) & 0x380) || (s1->u.h.kind == TK_SYM && (s1->u.sym.u.sym->base->gflags & 1))) &&
        DisamParseMultTerms(s1, s0))
        return 1;
    if (((TKBIT(s1) & 0x380) || (s0->u.h.kind == TK_SYM && (s0->u.sym.u.sym->base->gflags & 1))) &&
        DisamParseMultTerms(s0, s1))
        return 1;
    return 0;
}

#define DISAM_PARSE(leaf) (((TKBIT(leaf) & 6) && (leaf)->u.reg.sym->def != 0) ? DisamParseExpr((leaf)->u.reg.sym->def) \
                                                                              : DisamParseTerminal(leaf))

// 10b93460
int __fastcall DisamParseExpr(TUPLE* t)
{
    TUPLE* s0 = t->u.instr.src;

    switch (t->u.h.opcode) {
    case 0x293:                 // negate
        PTermParseIsNegative = ~PTermParseIsNegative;
        if (!DISAM_PARSE(s0))
            return 0;
        PTermParseIsNegative = ~PTermParseIsNegative;
        return 0;
    case OPADD:
        if (!DISAM_PARSE(s0))
            return 0;
        if (DISAM_PARSE(s0->u.h.next))
            return 1;
        break;
    case OPSUB:
        if (!DISAM_PARSE(s0))
            return 0;
        PTermParseIsNegative = ~PTermParseIsNegative;
        if (DISAM_PARSE(s0->u.h.next))
            return 1;
        PTermParseIsNegative = ~PTermParseIsNegative;
        return 0;
    case OPMUL:
        if (DisamParseMultiply(t))
            return 1;
    }
    return 0;
}

// 10b93630
TUPLE* __fastcall DisamLinearizedLevelZero(TUPLE* t, unsigned ty)
{
    PTERM* p;
    int i;

    PTermParseIsNegative = 0;
    i = 16;
    p = PtermVector;
    do {
        p->coef = 0;
        p->sym = 0;
        p->var = 0;
        p->coef2 = 0;
        p->w8 = 0;
        p++;
    } while (--i);
    PtermIndep.c0 = 0;
    PtermIndep.indep = 0;
    PtermIndep.d8 = 0;
    PtermIndep.k = 0;
    PtermIndep.sym = 0;
    if (DisamParseExpr(LoptCalcBufferTail->u.ins.prev))
        return DisamFinalValue();
    return 0;
}

// 10b936b0: does the leaf's tree read something the unroller cannot rename
int __fastcall LurHasUnknownLeaf(TUPLE* leaf, LOOP* loop)
{
    u32 bit = TKBIT(leaf);
    TUPLE* def;
    TUPLE* s;
    LURTUP* n;

    if (!(bit & 0x380) && !(bit & 0x18)) {
        if (!(bit & 6) || (def = leaf->u.reg.sym->def) == 0) {
            if (!LurTupIsPrimaryOrRenamableSecondary(leaf, loop) && (n = LOOP_LUR(loop)->freeList) != 0) {
                do {
                    if (ItfPartialInterf(n->tup, leaf))
                        return 1;
                    n = n->next;
                } while (n);
                return 0;
            }
        } else {
            for (s = def->u.instr.src; s; s = s->u.h.next)
                if (LurHasUnknownLeaf(s, loop))
                    return 1;
        }
    }
    return 0;
}

// the assignment in front of t that loads the bare temporary `base`: its source, or 0 (real: fall back to the real PAS
// index; otherwise to the conservative one)
static __forceinline int LurBaseValue(TUPLE* t, TUPLE** base)
{
    TUPLE* p = t->u.ins.prev;

    if ((p->u.h.iflags & 1) == 0 || p->u.h.opcode != OPASSIGN)
        return 1;
    if ((TKBIT(p->u.instr.src) & 6) == 0 || p->u.instr.src->u.reg.sym->def == 0 || TupCmpLeafs(*base, p->u.instr.dst) != 0)
        return 2;
    *base = p->u.instr.src;
    return 0;
}

// 10b93740: give the copied indirect reference a PAS (alias set) index: the distance between its address and the
// original's, when that is a constant, names the new set.
// regs: op ebx, origOp eax, newInstr, origInstr and loop on the stack; pas is not read
void __fastcall LurProcessIndirInterf(unsigned pas, TUPLE* op, TUPLE* origOp, TUPLE* newInstr, TUPLE* origInstr,
                                      LOOP* loop)
{
    TUPLE* ob = origOp->u.mem.base;
    TUPLE* nb = op->u.mem.base;
    TUPLE* r;
    void* save;
    int k;

    if ((TKBIT(nb) & 6) && nb->u.reg.sym->def != 0)
        ;
    else if ((TKBIT(nb) & 6) && nb->u.reg.sym->kind == SK_TMP && nb->u.reg.sym->def == 0) {
        if ((TKBIT(ob) & 6) && ob->u.reg.sym->kind == SK_TMP && ob->u.reg.sym->def == 0 && nb->u.reg.sym == ob->u.reg.sym)
            return;
        k = LurBaseValue(newInstr, &nb);
        if (k == 1)
            goto conservative;
        if (k == 2)
            goto realIndex;
    }
    if ((TKBIT(ob) & 6) && ob->u.reg.sym->def != 0)
        ;
    else {
        if ((TKBIT(ob) & 6) && ob->u.reg.sym->kind == SK_TMP && ob->u.reg.sym->def == 0) {
            k = LurBaseValue(origInstr, &ob);
            if (k == 1)
                goto conservative;
            if (k == 2)
                goto realIndex;
        }
        if (ob->u.h.kind == TK_SYM && nb->u.h.kind == TK_SYM && ob->u.reg.sym == nb->u.reg.sym)
            return;
    }
    if (LurHasUnknownLeaf(ob, loop))
        goto conservative;
    if ((TKBIT(nb) & 6) && nb->u.reg.sym->def != 0) {
        save = nb->u.reg.sym->def->u.ins.x24.hashVar;
        nb->u.reg.sym->def->u.ins.x24.hashVar = 0;
    }
    r = DisamCalcBinary(nb, ob, OPSUB, (GLOOP*)loop);
    if (r->u.h.opcode != OPASSIGN || (TKBIT(r->u.instr.src) & 0x380) == 0)
        r = DisamLinearizedLevelZero(r, 0x1004);
    if (r == 0)
        goto unknown;
    if ((TKBIT(r) & 0x1ffe) && (TKBIT(r) & 0x380)) {
        op->u.mem.pas = ItfNewPAS(op->u.mem.pas, *(long*)&r->u.icon.value, TY_SIZE(op->u.h.type));
    } else {
        r = r->u.instr.src;
        if ((TKBIT(r) & 0x380) && r->u.icon.value != 0)
            op->u.mem.pas = ItfNewPAS(op->u.mem.pas, *(long*)&r->u.icon.value, TY_SIZE(op->u.h.type));
        else if ((TKBIT(r) & 0x380) == 0)
unknown:
            ItfUpdatePasIndex(op, ItfNewValuePas(op->u.mem.pas));
    }
    if ((TKBIT(nb) & 6) && nb->u.reg.sym->def != 0)
        nb->u.reg.sym->def->u.ins.x24.hashVar = save;
    return;

realIndex:
    op->u.mem.pas = ItfGetRealIndex(op->u.mem.pas);
    return;
conservative:
    pas = op->u.mem.pas;
    if (NextPasIndex <= pas)
        pas = PASMap[pas - NextPasIndex].pas;
    op->u.mem.pas = pas;
}

// 10b93a00 (regs: loop eax): t is the loop's primary IV, or a secondary IV that was not renamed
__declspec(noinline) int __fastcall LurIsUnrenamableIV(TUPLE* t, LOOP* loop)
{
    CONS_CELL* c;

    if (LOOP_LUR(loop)->iv == 0 || TupCmpLeafs(t, LOOP_LUR(loop)->iv) != 0) {
        for (c = LOOP_SECIV(loop); c; c = c->next)
            if (TupCmpLeafs(t, c->iv) == 0 && c->dom == 0 && c->postdom == 0)
                return 1;
    }
    return 0;
}

// 10b93a50: fix the alias sets of the indirect references of the copied tuples
void __fastcall LurModifyInterf(LOOP* loop, TUPLE* list)
{
    TUPLE* t;
    TUPLE* o;
    TUPLE* oo;

    for (t = list; t; t = t->u.h.next) {
        if ((t->u.h.iflags & 1) && t->u.ins.x24.hashVar != 0) {
            TUPLE* orig = (TUPLE*)t->u.ins.x24.hashVar;     // the instruction this one was copied from

            for (o = t->u.instr.src, oo = orig->u.instr.src; o; o = o->u.h.next, oo = oo->u.h.next)
                if (o->u.h.kind == TK_INDIR && (int)NextPasIndex <= (int)o->u.mem.pas)
                    LurProcessIndirInterf(o->u.mem.pas, o, oo, t, orig, loop);
            for (o = t->u.instr.dst, oo = orig->u.instr.dst; o; o = o->u.h.next, oo = oo->u.h.next)
                if (o->u.h.kind == TK_INDIR && (int)NextPasIndex <= (int)o->u.mem.pas)
                    LurProcessIndirInterf(o->u.mem.pas, o, oo, t, orig, loop);
        }
    }
}

// 10b93ae0: before the modulo loop, initialise each renamed accumulator copy to zero
void __fastcall LurInitialModuloReductionCode(LOOP* loop, BLOCK* blk)
{
    TUPLE* where = blk->first;
    TUPLE* nx;
    LURRED* r;
    SCCNODE* n;
    SCCNODE** wl = TupReductionWorkList;
    TUPLE* zero;
    TY ty;

    for (nx = where->u.h.next; nx != 0 && nx->u.h.kind != TK_BLOCK; nx = nx->u.h.next)
        if (nx->u.h.kind == TK_LABEL)
            where = nx;                                 // behind the block's last label
    for (r = LOOP_LUR(loop)->reductions; r; r = r->next, wl++) {
        for (n = *wl; n; n = n->next) {
            ty = r->instr->u.instr.dst->u.h.type;
            if ((ty & 0xf000) == 0x5000) {
                zero = TupAlloc(TK_FCONST);
                zero->u.h.opcode = OPFCONST;
                zero->u.h.type = ty;
                zero->u.fcon.value[0] = Flzero.w[0];
                zero->u.fcon.value[1] = Flzero.w[1];
                zero->u.fcon.value[2] = Flzero.w[2];
            } else {
                zero = TupMakeIntConst(ty, 0);
            }
            TupMakeUnary(OPASSIGN, ty, TupCopy(n->instr), zero, TupInsertAfter, where);
        }
    }
}

// 10b93d00: guard the loop with a trip-count test and peel `count` iterations in front of it. Returns the last
// tuple of the peeled code; *outBr = the loop-entry branch the guard re-targets
TUPLE* __fastcall LurGuardAndPeel(FUNC* f, LOOP* loop, int count, TUPLE** outBr, int reductions)
{
    TUPLE* exitLabel;
    BLOCK* predBlk;
    TUPLE* tc;
    TUPLE* guard;
    TUPLE* guardLast;
    TUPLE* lab;
    TUPLE* br;
    TUPLE* cmp;
    TUPLE* c;
    TUPLE* cursor;
    TUPLE* copy;
    TUPLE* copyLast = 0;
    TUPLE* stop;
    TUPLE* hd;
    TUPLE* first;
    TUPLE* o;
    TUPLE* t;
    LOOPEXIT* e;
    u8 a, b;
    int i, n;

    exitLabel = LurDeriveExitLabel(loop);
    if (PogoFlag == 2)
        PogoLurGuardAndPeel(loop, count, 0);
    if (LurPerformIvRenaming != 0) {
        n = 0;
        for (e = loop->exits; e; e = e->next) {
            if (++n > 1) {
                TupMakeBranch(OPGOTO, 0, 0, 0, 0, TupInsertAfter, loop->tail->end);
                break;
            }
        }
    }
    predBlk = (BLOCK*)loop->pad->n.preds->src;
    tc = LurInsertTripCountCode(loop, predBlk);
    guard = LurCreatePeelGuard(predBlk, &guardLast);
    guard->u.ins.prev = predBlk->end->u.ins.prev;
    predBlk->end->u.ins.prev->u.h.next = guard;
    loop->pad->first->u.ins.prev = guardLast;
    guardLast->u.h.next = loop->pad->first;
    predBlk->end = guard;
    lab = TupMakeLabel(newlabel());
    lab->u.ins.line = 0;
    lab->u.ins.x20.bb = 0;
    *(u32*)((u8*)lab->u.ins.x24.label + 0x43) |= 0x10;      // SSR_LABEL flags (il.h SSR_LABEL.rest)
    TupInsertAfter(guard, lab);
    br = predBlk->end->u.ins.prev;
    cmp = br->u.ins.prev;
    *outBr = br;
    if (PogoFlag != 0) {
        u8* pg = (u8*)br->u.ins.x20.pogo;

        a = pg[0x15];
        b = ((u8*)br)[10] & 0xf;
        if (TupCCUnsigned[a] != 0)
            a = TupCCUnsigned[a];
        if (TupCCUnsigned[b] != 0)
            b = TupCCUnsigned[b];
        pg[0x15] = (((a == b) - 1U) & 3) + 3;
    }
    ((u8*)br)[10] = (((u8*)br)[10] & 0xf3) | 3;
    TupReplaceSrc(cmp, cmp->u.instr.src, TupCopy(tc));
    TupReplaceSrc(cmp, cmp->u.instr.src->u.h.next, TupMakeIntConst(tc->u.h.type, count));
    cmp->u.h.type = tc->u.h.type;
    TupRemoveFromBranchList(br, ((SSR_LABEL*)br->u.instr.src->u.sym.u.ssr)->tuple);
    br->u.instr.src->u.sym.u.ssr = (SSR*)lab->u.ins.x24.label;
    TupAddToBranchList(lab, br);
    cursor = guard->u.ins.prev;                 // == br: the peeled copies go after it, in front of the guard
    if (LurPerformIvRenaming != 0)
        LurRemoveIvStride(loop);
    stop = loop->tail->end->u.ins.prev->u.ins.prev->u.ins.prev;
    for (i = 0; i < count; i++) {
        hd = loop->head->first;
        first = hd->u.h.next;
        if (first == stop) {
            first->u.h.next = 0;
            copy = first;
            copyLast = first;
        } else {
            copy = LurPeelBody(loop, first, &copyLast, stop, 0);
        }
        if (LurPerformIvRenaming != 0) {
            // remember each copied instruction's original (x24)
            for (o = loop->head->first->u.h.next; o; o = o->u.h.next)
                if (o->u.h.iflags & 1)
                    break;
            for (c = copy->u.h.next; c; c = c->u.h.next)
                if (c->u.h.iflags & 1)
                    break;
            for (; c; c = c->u.h.next) {
                if (c->u.h.iflags & 1)
                    c->u.ins.x24.bb = (BLOCK*)o;
                o = o->u.h.next;
            }
            if (LurMultipleExitLoops != 0) {
                TUPLE* iv = LOOP_LUR(loop)->iv;

                if (LurMultipleExits(loop)) {
                    for (t = copy; t; t = t->u.h.next)
                        if (t->u.h.kind == TK_BRANCH && LurEarlyExit(loop, t))
                            LurGenFinalValueCode(loop, t, exitLabel, iv, i);
                }
            }
            if (LurPerformIvRenaming != 0) {
                LurRenameIvs(loop, copy, i);
                LurModifyInterf(loop, copy);
            }
        }
        if (reductions != 0)
            LurRenameReductions(loop, 0, copy);
        cursor->u.h.next = copy;
        copy->u.ins.prev = cursor;
        guard->u.ins.prev = copyLast;
        copyLast->u.h.next = guard;
        cursor = copyLast;
    }
    if (reductions != 0) {
        TUPLE* tgt = ((SSR_LABEL*)guardLast->u.instr.src->u.sym.u.ssr)->tuple;
        TUPLE* where = tgt;
        BLOCK* exitBlk;
        BLOCK* nb;
        TUPLE* nl;

        if (guardLast != tgt->u.label.refs->u.brl.tup || tgt->u.label.refs->u.h.next != 0) {
            // the label is shared: give the reduction code a block of its own in front of the exit
            for (t = exitLabel; t; t = t->u.ins.prev)
                if (t->u.h.kind == TK_BLOCK)
                    break;
            exitBlk = t->u.ins.x20.bb;
            nb = LurNewBlock(f, exitBlk, exitBlk);
            nl = TupMakeLabel(newlabel());
            nl->u.ins.line = 0;
            nl->u.ins.x20.bb = 0;
            TupInsertAfter(nb->first, nl);
            TupReplaceBranchTarget(guardLast, nl, 0);
            where = nl;
        }
        LurFinalReductionCode(loop, where);
        LurInitialModuloReductionCode(loop, predBlk);
    }
    if (LurPerformIvRenaming == 0)
        return cursor;
    return LurGenerateNewStrideCode(loop, count, cursor, 0, copyLast);
}

// 10b94190
void __fastcall LurRenameResetReductionRenaming(void)
{
    int i;

    TupReductionWorkListTos = 0;
    for (i = 0; i < 32; i++)
        TupReductionWorkList[i] = 0;
}

// 10b94240: unroll a do-loop by `amount` when the trip count is not a known multiple: guard + modulo prologue
// (regs: flag edx...). reductions != 0: rename the reductions of the copies
void __fastcall LurUnrollModuloDoLoop(FUNC* f, LOOP* loop, int reductions, int amount)
{
    TUPLE* br;                  // the loop-entry branch GuardAndPeel returns
    TUPLE* cursor;
    TUPLE* upper;
    TUPLE* lab;
    TUPLE* bb;                  // the loop's back-edge branch
    TUPLE* cmp;
    TUPLE* nbr;
    TUPLE* hdr;
    TUPLE* t;
    TUPLE* o;
    TUPLE* nx;
    TUPLE* end;
    LUR* lur;
    unsigned oldPas[1024];
    unsigned newPas[1024];
    int nPas = 0;
    int pass;

    if (reductions != 0)
        LurRenameResetReductionRenaming();
    cursor = LurGuardAndPeel(f, loop, amount, &br, reductions);
    lur = LOOP_LUR(loop);
    upper = LurGenUpperCheck(&cursor, lur->limit, lur->step->u.icon.value, amount);
    lab = TupMakeLabel(newlabel());
    lab->u.ins.line = 0;
    lab->u.ins.x20.bb = 0;
    TupInsertAfter(br->u.h.next, lab);
    lab->u.ins.line = br->u.ins.line;
    *(u32*)((u8*)lab->u.ins.x24.label + 0x43) |= 4;         // SSR_LABEL flags
    bb = loop->tail->end->u.ins.prev;
    cmp = TupMakeTmpCompare(OPCMP, upper->u.h.type, TupCopy(upper), TupCopy(lur->iv), TupInsertAfter, cursor);
    cmp->u.ins.line = cursor->u.ins.line;
    nbr = TupMakeBranch(OPBRANCH, 0, 0, TupCopy(cmp->u.instr.dst), 0, TupInsertAfter, cmp);
    nbr->u.h.iflags = (nbr->u.h.iflags & 0x7f) | (bb->u.h.iflags & 0x80);
    nbr->u.ins.line = cmp->u.ins.line;
    if (PogoFlag == 2)
        PogoLurGuardAndPeel(loop, 0, nbr);
    // give the memory references of the loop body value-numbered PAS indexes of their own
    hdr = ((SSR_LABEL*)bb->u.instr.src->u.sym.u.ssr)->tuple;
    end = bb->u.h.next;
    for (t = hdr; t != end; t = nx) {
        nx = t->u.h.next;
        if (!(t->u.h.iflags & 1))
            continue;
        if (t->u.h.kind == TK_INTRINSIC && t->u.intrin.intrin == 0) {
            SduRemoveTree(t);
            continue;
        }
        pass = 0;
        {
            for (o = t->u.instr.src; ; o = o->u.h.next) {
                PASMAPENT* e;
                PASMAPENT* x;
                unsigned pas, np;
                int k;

                if (o == 0) {
                    if (pass++ != 0)
                        break;
                    o = t->u.instr.dst;
                    if (o == 0)
                        break;
                }
                if (o->u.h.kind != TK_INDIR || o->u.mem.pas < NextPasIndex)
                    continue;
                pas = o->u.mem.pas;
                e = &PASMap[pas - NextPasIndex];
                for (k = 0; k < nPas; k++) {
                    unsigned ov = oldPas[k] < NextPasIndex ? 0 : PASMap[oldPas[k] - NextPasIndex].valnum;

                    if (ov == e->valnum)
                        break;
                }
                if (k < nPas) {
                    np = newPas[k];
                    if (np < NextPasIndex)
                        continue;
                    if (Globopt_flag != 0 && FWvmSafe == 0 && InterfIsBuilt != 0) {
                        x = &PASMap[np - NextPasIndex];
                        np = ItfNewPASAux(x->valnum, (e->offset - x->offset) + x->offset, o->u.h.type & 0xfff,
                                          x->pas, np, 0);
                    }
                } else {
                    oldPas[nPas] = pas;
                    MaxGlobalValueNum++;
                    np = ItfNewPASAux(MaxGlobalValueNum, e->offset, e->size, e->pas, pas, e->valnum);
                    newPas[nPas] = np;
                    nPas++;
                }
                o->u.mem.pas = np;
            }
        }
    }
    if (amount == 2) {
        if (PogoFlag != 0)
            PogoTupCondToUncondBranch(bb, 0);
        if (LUR_BR_HAS_CMP(bb))
            FgRemoveDeadCodeBeforeBranch(bb);
        TupFreeList(bb->u.br.ccsetters);
        bb->u.br.ccsetters = 0;
        TupRemove(bb);
        if (hdr->u.label.refs == 0) {
            hdr->u.label.f30 = 0;
            return;
        }
    } else {
        *(u32*)((u8*)hdr->u.ins.x24.label + 0x43) |= 0x10;  // SSR_LABEL flags
    }
}

// 10b94610: is t one of the IV stride instructions (primary one at LUR+0x48, or a secondary IV's)
int __fastcall LurLinearStrideOverhead(TUPLE* t, LOOP* loop)
{
    TUPLE* prim = *(TUPLE**)((char*)LOOP_LUR(loop) + 0x48);
    CONS_CELL* c;

    if (TupCmpInstrs(t, prim) != 0 && TupCmpInstrs(t, prim->u.h.next) != 0) {
        for (c = LOOP_SECIV(loop); c; c = c->next)
            if (TupCmpInstrs(t, c->instr) == 0 || TupCmpInstrs(t, c->instr->u.h.next) == 0)
                return 1;
        return 0;
    }
    return 1;
}

// 10b94680: every instruction between the first body tuple and the branch is stride overhead
int __fastcall LurCanRemoveEntireLoop(LOOP* loop)
{
    TUPLE* first = loop->head->first->u.h.next;
    TUPLE* br = loop->tail->end->u.ins.prev;
    TUPLE* prev = br->u.ins.prev;
    TUPLE* t;

    for (t = first; t != br; t = t->u.h.next) {
        if (t != first && t != prev && !LurLinearStrideOverhead(t, loop))
            return 0;
        if (t->u.h.next == 0)
            break;
    }
    return 1;
}

// 10b946e0: rename the reduction accumulator (instr->src[1]'s register) to a fresh temp in a copied tuple list
TUPLE* __fastcall LurRenameReductionInstrs(TUPLE* instr, TUPLE* list)
{
    TY ty = instr->u.instr.dst->u.h.type;
    SYM* sym = instr->u.instr.dst->u.reg.sym;
    SYM* tmp = SymMakeTmpReg(ty);
    TUPLE* leaf = TupAlloc(2); // original's TK_REG kind byte is 2 (our header says 1)
    TUPLE* t;
    TUPLE* o;
    TUPLE* nx;

    leaf->u.h.opcode = OPREG + 1; // c2 14.00's OPREG is 0x27a (our header says 0x279)
    leaf->u.h.type = ty;
    leaf->u.reg.sym = tmp;
    SymPromoteTmpvar(tmp, 1); // original passes 1 here (our C2_MISSING_ARG is 0)
    for (t = list; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        for (o = t->u.instr.src; o; o = nx) {
            nx = o->u.h.next;
            if (o->u.h.kind == TK_SYM && o->u.sym.u.sym->base == sym->base && o->u.sym.u.sym->offset == sym->offset)
                TupReplaceSrc(t, o, TupCopy(leaf));
        }
        for (o = t->u.instr.dst; o; o = nx) {
            nx = o->u.h.next;
            if (o->u.h.kind == TK_SYM && o->u.sym.u.sym->base == sym->base && o->u.sym.u.sym->offset == sym->offset)
                TupReplaceDst(t, o, TupCopy(leaf));
        }
    }
    return leaf;
}

// 10b947d0: rename every reduction of the loop in the copied tuple list, remembering the new accumulator
TUPLE* __fastcall LurRenameReductions(LOOP* loop, TUPLE* unused, TUPLE* list)
{
    LURRED* r;
    SCCNODE** wl = (SCCNODE**)TupReductionWorkList;
    TUPLE* leaf = 0;
    SCCNODE* n;

    for (r = LOOP_LUR(loop)->reductions; r; r = r->next, wl++) {
        TUPLE* instr = r->instr;

        leaf = LurRenameReductionInstrs(instr, list);
        n = getmem(0x15, 0x0c);
        if (instr)
            n->f04 = (int)TupCopy(instr);
        n->instr = leaf;
        n->next = *wl;
        *wl = n;
    }
    return leaf;
}

static TUPLE* LurZeroConst(TY ty)
{
    TUPLE* z;

    if ((ty & 0xf000) == 0x5000) {
        z = TupAlloc(TK_FCONST);
        z->u.h.opcode = OPFCONST;
        z->u.h.type = ty;
        z->u.fcon.value[0] = Flzero.w[0];
        z->u.fcon.value[1] = Flzero.w[1];
        z->u.fcon.value[2] = Flzero.w[2];
    } else {
        z = TupMakeIntConst(ty, 0);
    }
    return z;
}

// 10b94850: before the unrolled loop, initialise each renamed accumulator copy to zero
void __fastcall LurInitialReductionCode(LOOP* loop)
{
    LURRED* r;
    SCCNODE** wl = (SCCNODE**)TupReductionWorkList;
    SCCNODE* n;

    for (r = LOOP_LUR(loop)->reductions; r; r = r->next, wl++) {
        for (n = *wl; n; n = n->next) {
            TY ty = r->instr->u.instr.dst->u.h.type;
            TUPLE* z = LurZeroConst(ty);

            TupMakeUnary(OPASSIGN, ty, TupCopy(n->instr), z, TupInsertBefore, loop->pad->end);
        }
    }
}

// 10b94a40: after the unrolled loop, sum the accumulator copies and add them into the original
void __fastcall LurFinalReductionCode(LOOP* loop, TUPLE* where)
{
    LURRED* r;
    SCCNODE** wl = (SCCNODE**)TupReductionWorkList;

    for (r = LOOP_LUR(loop)->reductions; r; r = r->next, wl++) {
        TUPLE* dst = r->instr->u.instr.dst;
        SCCNODE* n = *wl;
        TUPLE* a = TupCopy(n->instr);
        TUPLE* b = TupCopy(dst);
        TUPLE* tl = LurNewTmpLeaf(dst->u.h.type);
        TUPLE* sum = TupMakeBinary(OPADD, dst->u.h.type, tl, b, a, TupInsertAfter, where);

        tl->u.reg.sym->def = sum;
        for (n = n->next; n; n = n->next) {
            TUPLE* a2 = TupCopy(n->instr);
            TUPLE* b2 = TupCopy(sum->u.instr.dst);
            TUPLE* tl2 = LurNewTmpLeaf(dst->u.h.type);

            sum = TupMakeBinary(OPADD, dst->u.h.type, tl2, b2, a2, TupInsertAfter, sum);
            tl2->u.reg.sym->def = sum;
        }
        TupMakeUnary(OPASSIGN, dst->u.h.type, TupCopy(dst), TupCopy(sum->u.instr.dst), TupInsertAfter, sum);
    }
}

// the unroller's quirk of testing a leaf for "simple variable": an SYM leaf always passes, a register leaf passes
// unless it is a physical float register (before code generation); used by LurAdmissibleConstIvInc,
// LurGatherCycle and LurTmpRestrictToSi32, where the failing SYM tests of LurSimpleVarLeaf fall through
static int LurQuirkVarLeaf(TUPLE* d)
{
    u8 k = d->u.h.kind;

    if (k == TK_SYM)
        return 1;
    if (k != TK_REG)
        return 0;
    return NoCodeGenPass != 0 || !(d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000);
}

// copy the original's x24 into the copy's instructions (the copy list starts at `copy`, the original after the head)
static void LurMapCopyToOriginal(LOOP* loop, TUPLE* copy)
{
    TUPLE* o;
    TUPLE* c;

    for (o = loop->head->first->u.h.next; o; o = o->u.h.next)
        if (o->u.h.iflags & 1)
            break;
    for (c = copy->u.h.next; c; c = c->u.h.next)
        if (c->u.h.iflags & 1)
            break;
    for (; c; c = c->u.h.next) {
        if (c->u.h.iflags & 1)
            c->u.ins.x24.bb = (BLOCK*)o;
        o = o->u.h.next;
    }
}

// the add-and-assign pair `iv = iv + k` after `where`; returns the assignment
static TUPLE* LurAddAssign(TUPLE* iv, TUPLE* k, unsigned op, TUPLE* where)
{
    TY ty = iv->u.h.type;
    TUPLE* tl = LurNewTmpLeaf(ty);
    TUPLE* t = TupMakeBinary(op, ty, tl, TupCopy(iv), k, TupInsertAfter, where);
    TUPLE* a;

    tl->u.reg.sym->def = t;
    t->u.ins.line = where->u.ins.line;
    a = TupMakeUnary(OPASSIGN, t->u.instr.dst->u.h.type, TupCopy(iv), TupCopy(t->u.instr.dst), TupInsertAfter, t);
    a->u.ins.line = t->u.ins.line;
    return a;
}

// 10b94d00: unroll a do-loop `amount` times, no guard (the trip count is a known multiple); reductions != 0: split
// the reductions into one accumulator per copy
void __fastcall LurUnrollDoFixedAmount(LOOP* loop, int amount, int reductions)
{
    TUPLE* exitLabel;
    TUPLE* br;                  // the back-edge branch
    TUPLE* cmp;                 // the instruction before it
    TUPLE* cursor;
    TUPLE* endT;                // the tuple after the loop's last block
    TUPLE* stop;
    TUPLE* copy;
    TUPLE* copyLast;
    TUPLE* hd;
    TUPLE* first;
    TUPLE* t;
    TUPLE* saved;
    TUPLE* iv;
    LOOPEXIT* e;
    CONS_CELL* c;
    LUR* lur;
    int i, n;

    exitLabel = LurDeriveExitLabel(loop);
    if (PogoFlag == 2)
        PogoLurUnrollFixed(loop, amount, 0);
    if (LurPerformIvRenaming != 0)
        LurRemoveIvStride(loop);
    br = loop->tail->end->u.ins.prev;
    cmp = br->u.ins.prev;
    cursor = cmp->u.ins.prev;
    stop = loop->tail->end->u.ins.prev->u.ins.prev->u.ins.prev;
    endT = br->u.h.next;
    if (reductions != 0)
        LurRenameResetReductionRenaming();
    for (i = 0; i < amount - 1; i++) {
        LoptScratchClear();
        hd = loop->head->first;
        first = hd->u.h.next;
        if (first == stop) {
            first->u.h.next = 0;
            copy = first;
            copyLast = first;
        } else {
            copy = LurPeelBody(loop, first, &copyLast, stop, 0);
        }
        if (LurPerformIvRenaming != 0) {
            LurMapCopyToOriginal(loop, copy);
            if (LurMultipleExitLoops != 0) {
                iv = LOOP_LUR(loop)->iv;
                if (LurMultipleExits(loop))
                    for (t = copy; t; t = t->u.h.next)
                        if (t->u.h.kind == TK_BRANCH && LurEarlyExit(loop, t))
                            LurGenFinalValueCode(loop, t, exitLabel, iv, i + 1);
            }
            LurRenameIvs(loop, copy, i + 1);
            if (reductions != 0)
                LurRenameReductions(loop, 0, copy);
            LurModifyInterf(loop, copy);
        }
        cursor->u.h.next = copy;
        copy->u.ins.prev = cursor;
        endT->u.ins.prev = copyLast;
        copyLast->u.h.next = endT;
        cursor = copyLast;
    }
    if (LurPerformIvRenaming != 0) {
        lur = LOOP_LUR(loop);
        iv = lur->iv;
        cursor = LurAddAssign(iv, TupMakeIntConst(iv->u.h.type, (i64)amount * lur->step->u.icon.value), OPADD, cursor);
        for (c = LOOP_SECIV(loop); c; c = c->next) {
            if (c->dom != 0 || c->postdom != 0) {
                cursor = LurAddAssign(c->iv, TupMakeIntConst(c->iv->u.h.type, (i64)amount * c->step->u.icon.value),
                                      OPADD, cursor);
            }
        }
    }
    // put the back-edge compare and branch after the copies again
    br->u.ins.prev = endT->u.ins.prev;
    endT->u.ins.prev = br;
    br->u.h.next = endT;
    br->u.ins.prev->u.h.next = br;
    cmp->u.ins.prev = br->u.ins.prev;
    br->u.ins.prev = cmp;
    cmp->u.h.next = br;
    cmp->u.ins.prev->u.h.next = cmp;
    if (reductions != 0) {
        LurFinalReductionCode(loop, br);
        LurInitialReductionCode(loop);
    }
    if (LurPerformIvRenaming != 0) {
        n = 0;
        for (e = loop->exits; e; e = e->next)
            if (++n > 1) {
                TupMakeBranch(OPGOTO, 0, 0, 0, 0, TupInsertAfter, br);
                break;
            }
    }
    saved = stop->u.h.next;
    stop->u.h.next = 0;
    LurRenameIvs(loop, loop->head->first, 0);
    for (t = loop->head->first; t; t = t->u.h.next)
        if (t->u.h.kind == TK_BRANCH && ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple == exitLabel)
            LurGenFinalValueCode(loop, t, exitLabel, LOOP_LUR(loop)->iv, 0);
    stop->u.h.next = saved;
    if (PogoFlag == 2) {
        PogoLurUpdateLoopBranch(loop->head->first->u.h.next);
        PogoLurUnrollFixed_li = 0;
    }
}

// 10b953d0: does the address expression only combine induction variables by add / multiply / shift
// (sets LurAddressInvolvesIv when one of them is a loop IV)
static __forceinline int LurGatherSimpleLeaf(TUPLE* d)
{
    u8 k = d->u.h.kind;
    SYM* sym;

    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)d->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = d->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    return 1;
}

int __fastcall LurGatherLinearAddressExpression(LOOP* loop, TUPLE* t)
{
    u32 op = t->u.h.opcode;
    TUPLE* s;
    TUPLE* d;

    if (op == OPPHI) {
        if (t->u.instr.dst->u.reg.sym->gflags & 1) {
            LurAddressInvolvesIv = 1;
            return 1;
        }
        return 0;
    }
    if (t->u.h.kind == TK_ENTRY)
        return 1;
    if (op != OPADD && op != OPMUL && op != OPSHL)
        return 0;
    for (s = t->u.instr.src; s; s = s->u.h.next) {
        if (LurGatherSimpleLeaf(s) && s->u.leaf.pair != 0 && (d = s->u.leaf.pair->u.leaf.pair) != 0 &&
            LurStillInLoop(loop, d) && !LurGatherLinearAddressExpression(loop, d))
            return 0;
    }
    return 1;
}

// 10b954e0: is the leaf a linear function of the loop's induction variables
__declspec(noinline) int __fastcall LurIsLinearAddress(LOOP* loop, TUPLE* leaf)
{
    u8 k;
    SYM* sym;

    if (LOOP_LUR(loop) == 0)
        return 0;
    LurAddressInvolvesIv = 0;
    k = leaf->u.h.kind;
    // the original inlines LurSimpleVarLeaf here, with the NoCodeGenPass != 0 arm falling through
    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)leaf->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (leaf->u.reg.reg->kind == k && (leaf->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = leaf->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    if (leaf->u.leaf.pair != 0 && LurGatherLinearAddressExpression(loop, leaf->u.leaf.pair->u.leaf.pair) != 0 &&
        LurAddressInvolvesIv != 0)
        return 1;
    return 0;
}

// 10b95590: `tmp = *addr` defining the source of the assignment: returns the load's indirection operand
TUPLE* __fastcall LurTempDefIsMoveCandidate(LOOP* loop, TUPLE* instr)
{
    TUPLE* s = instr->u.instr.src;
    TUPLE* d;
    TUPLE* m;
    u8 k = s->u.h.kind;
    SYM* sym;

    // the original inlines LurSimpleVarLeaf here, with the NoCodeGenPass != 0 arm falling through
    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)s->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (s->u.reg.reg->kind == k && (s->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = s->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    if (s->u.leaf.pair != 0) {
        d = s->u.leaf.pair->u.leaf.pair;
        if (d->u.h.opcode == OPLOAD && (m = d->u.instr.src) != 0 && m->u.h.kind == TK_INDIR &&
            LurIsLinearAddress(loop, m->u.mem.base))
            return m;
    }
    return 0;
}

// 10b95650: is the leaf constant over the whole loop (a constant, defined outside, or not written in it)
static __forceinline int LurRegionConstSimpleLeaf(TUPLE* d)
{
    u8 k = d->u.h.kind;
    SYM* sym;

    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)d->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = d->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    return 1;
}

int __fastcall LurTupIsRegionConst(LOOP* loop, TUPLE* leaf)
{
    u32 bit;
    BLOCK* b;
    TUPLE* t;
    TUPLE* o;

    if (LurRegionConstSimpleLeaf(leaf)) {
        if (leaf->u.leaf.pair != 0 && leaf->u.leaf.pair->u.leaf.pair != 0 &&
            !LurStillInLoop(loop, leaf->u.leaf.pair->u.leaf.pair))
            return 1;
    }
    bit = TKBIT(leaf);
    if ((bit & 6) && leaf->u.sym.u.sym->def == 0 && !(leaf->u.sym.u.sym->fl5 & 2)) {
        for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
                if (t->u.h.iflags & 1)
                    for (o = t->u.instr.dst; o; o = o->u.h.next)
                        if (ItfPartialInterf(o, leaf))
                            return 0;
        return 1;
    }
    return bit & 0x380;
}

// 10b957d0: remember an assignment that may become a block move
void __fastcall LurPushBMoveCandidate(TUPLE* instr, BLOCK* blk)
{
    LURMOVE* n = (LURMOVE*)getmem(0x15, sizeof(LURMOVE));

    n->blk = blk;
    n->instr = instr;
    n->next = *(LURMOVE* volatile*)&LurBlockMoveCandidates;      // loaded after the two stores in the original
    LurBlockMoveCandidates = n;
}

// 10b95800: is `*a = *b` / `*a = tmp` a block-move candidate
void __fastcall LurQualifyAssign(LOOP* loop, TUPLE* instr, BLOCK* blk)
{
    TUPLE* s;
    TUPLE* m;
    u32 ty;

    if (instr->u.instr.dst->u.h.kind == TK_INDIR && LurIsLinearAddress(loop, instr->u.instr.dst->u.mem.base) &&
        !TupQuerySideEffectHelper(instr->u.instr.src, 1)) {
        s = instr->u.instr.src;
        if (LurTupIsRegionConst(loop, s)) {
            LurPushBMoveCandidate(instr, blk);
            return;
        }
        if ((TKBIT(s) & 6) && s->u.sym.u.sym->kind == SK_TMP && (m = LurTempDefIsMoveCandidate(loop, instr)) != 0) {
            if (ItfPartialInterf(instr->u.instr.dst, m))
                return;
            LurPushBMoveCandidate(instr, blk);
            return;
        }
        ty = instr->u.h.type >> 12;
        if ((ty == 6 || ty == 7) && instr->u.instr.src->u.h.kind == TK_INDIR &&
            LurIsLinearAddress(loop, instr->u.instr.src->u.mem.base) &&
            !TupQuerySideEffectHelper(instr->u.instr.src, 1) &&
            !ItfPartialInterf(instr->u.instr.dst, instr->u.instr.src))
            LurPushBMoveCandidate(instr, blk);
    }
}

// 10b95900: does block b dominate every exit block of the loop
int __fastcall LurBlockDominatesAllExits(BLOCK* b, LOOP* loop)
{
    LOOPEXIT* e;

    for (e = loop->exits; e; e = e->next)
        if (!(e->block->dom->bits[(unsigned)b->number >> 6] & BIT_masks[b->number & 63]))
            return 0;
    return 1;
}

// 10b95960: drop candidates until one is valid
int __fastcall LurGenerateBlockMoves(LOOP* loop)
{
    while (LurBlockMoveCandidates != 0) {
        if (LurBlockCandidateValid(LurBlockMoveCandidates->instr, loop))
            return 1;
        LurBlockMoveCandidates = LurBlockMoveCandidates->next;
    }
    return 0;
}

// 10b959a0: can the candidate assignment `*a = *b` become a block move (the two ranges must not overlap)
int __fastcall LurBlockCandidateValid(TUPLE* instr, LOOP* loop)
{
    LUR* lur = LOOP_LUR(loop);
    TUPLE* step = lur->step;
    TUPLE* srcM;
    TUPLE* dstB;
    TUPLE* srcB;
    TUPLE* d;
    TUPLE* blk;
    TUPLE* la;
    TUPLE* lb;
    TUPLE* outA;
    TUPLE* outB;
    TUPLE* last;
    TUPLE* sub;
    TUPLE* r;
    TUPLE* p;
    TUPLE* s0;
    TUPLE* s1;

    if (step == 0 || step->u.icon.value < 1 ||
        (lur->f08 != 0 && loop->parent == 0 && (instr->u.h.type & 0xfff) >= 4))
        return 0;
    srcM = instr->u.instr.src;
    if ((TKBIT(srcM) & 6) && (d = srcM->u.sym.u.sym->def) != 0 && d->u.h.opcode == OPLOAD &&
        d->u.instr.src->u.h.kind == TK_INDIR) {
        dstB = instr->u.instr.dst->u.mem.base;
        srcB = d->u.instr.src->u.mem.base;
        if ((TKBIT(dstB) & 6) && dstB->u.sym.u.sym->def != 0 && (TKBIT(srcB) & 6) && srcB->u.sym.u.sym->def != 0) {
            blk = TupMakeBlock();
            SduReplicatePureTree(dstB->u.sym.u.sym, &la, &outA);
            TupInsertListAfter(blk, la);
            SduReplicatePureTree(srcB->u.sym.u.sym, &lb, &outB);
            TupInsertListAfter(blk, lb);
            TupMakeTmpVar(dstB->u.h.type);
            last = 0;
            for (p = lb; p; p = p->u.h.next)
                last = p;
            sub = TupMakeBinary(OPSUB, dstB->u.h.type, TupMakeTmpVar(dstB->u.h.type), outA->u.instr.dst,
                                outB->u.instr.dst, TupInsertListAfter, last);
            TupInsertListAfter(sub, TupMakeBlock());
            SsaFormIsValid = 0;
            r = OptExpr(sub);
            SsaFormIsValid = 1;
            s0 = r->u.instr.src;
            s1 = s0->u.h.next;
            if (r->u.h.opcode != OPSUB || ((TKBIT(s0) & 6) && s0->u.sym.u.sym->def != 0) ||
                ((TKBIT(s1) & 6) && s1->u.sym.u.sym->def != 0)) {
                TupFreeList(blk);
                return 0;
            }
            TupFreeList(blk);
        }
    }
    return 1;
}

// 10b95b80: find assignments that can become block moves in the loop body
int __fastcall LurPreferBlockMoveIntrinsics(LOOP* loop)
{
    BLOCK* b;
    TUPLE* t;

    LurBlockMoveCandidates = 0;
    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
            if (t->u.h.opcode == OPASSIGN)
                LurQualifyAssign(loop, t, b);
    if (LurBlockMoveCandidates != 0 && LurGenerateBlockMoves(loop))
        return 1;
    return 0;
}

// 10b95bf0: unroll a do-loop (lur->cls 1): completely, by a fixed amount, peeled, or modulo
int __fastcall LurUnrollDoLoop(LOOP* loop, LUR* lur, FUNC* f)
{
    i64 step = lur->step->u.icon.value;
    int amount, keep;
    int multiple;
    TUPLE* br;

    if (step == 1 || step == -1 || (lur->iv->u.reg.sym->fl7 & 0x20)) {
        if (LurCanRemoveEntireLoop(loop)) {
            lur->cls = 10;
            return 0;
        }
        lur = LOOP_LUR(loop);
        keep = lur->f08;
        amount = lur->amount;
        multiple = !(lur->tc == 0 || lur->tc % amount != 0);
        if (keep != 0 && LurUnrollCompletely != 0) {
            TUPLE* t = loop->nrf_header->first->u.h.next;
            while (t && !(t->u.h.iflags & 1))
                t = t->u.h.next;
            LurCompletelyUnrollLoop(loop, keep);
            LurCompletelyCnt++;
            return 1;
        }
        if (LurUnrollFixedAmount != 0 && multiple) {
            LurUnrollDoFixedAmount(loop, amount, 0);
            LurFixedCnt++;
            return 1;
        }
        if (Wvm_flag == 0) {
            if (lur->peel > 0) {
                LurGuardAndPeel(f, loop, lur->peel, &br, 0);
                if (PogoFlag == 2)
                    LurPeelLoop(f, loop, lur->peel);
                LurPeelCnt++;
                return 1;
            }
            if (LurUnrollModuloDoLoops != 0 && lur->amount != 0) {
                if (lur->f0c != 0) {
                    LurUnrollModuloDoLoop(f, loop, 0, amount);
                    LurModuloDoCnt++;
                    return 1;
                }
                lur->cls = 0x11;
                return 0;
            }
        }
    } else {
        lur->cls = 9;
    }
    return 0;
}

// 10b95da0: turn the loop's back edge around: the branch now leaves the loop (exitBlk) and falls into the head
void __fastcall LurInvertBackEdge(LOOP* loop, FUNC* f, TUPLE* br, TUPLE* label, BLOCK* exitBlk)
{
    TUPLE* lt = exitBlk->first->u.h.next;
    GREDGE* ed;
    GREDGE* edge = 0;

    if (lt->u.h.kind != TK_LABEL) {
        lt = TupMakeLabel(newlabel());
        lt->u.ins.line = 0;
        lt->u.ins.x20.bb = exitBlk;
        TupInsertAfter(exitBlk->first, lt);
    }
    lurExitLabelTup = lt;
    if (br->u.h.opcode != 0x10 && br->u.h.opcode != OPGOTO) {
        if (PogoFlag != 0)
            PogoTupInvertCBranch(br);
        TupInvertCBranchCondCode(br);
        TupRemoveFromBranchList(br, label);
        br->u.instr.src->u.sym.u.ssr = (SSR*)lt->u.ins.x24.label;
        TupAddToBranchList(lt, br);
    } else {
        TupRemoveFromBranchList(br, label);
        br->u.ins.prev->u.h.next = br->u.h.next;
        br->u.h.next->u.ins.prev = br->u.ins.prev;
    }
    for (ed = loop->tail->n.succs; ed; ed = ed->next_succ)
        if (ed->dst == (GRNODE*)loop->head)
            edge = ed;
    GrDeleteEdge(&f->fg->g, edge);
    FgAddArc(f, loop->tail, exitBlk);
}

// 10b95f70: the loop's single back edge must be the only way back to the head; returns the head label and
// *outBlk = the common block the exits leave to; *outIsBranch = the back edge is a conditional branch
TUPLE* __fastcall LurUndoBackEdge(LOOP* loop, FUNC* f, BLOCK** outBlk, int* outIsBranch)
{
    TUPLE* br = loop->tail->end->u.ins.prev;
    TUPLE* label = ((SSR_LABEL*)br->u.instr.src->u.sym.u.ssr)->tuple;
    LOOPEXIT* e;
    GREDGE* ed;
    BLOCK* found;

    lurBackEdge = br;
    *outBlk = 0;
    for (e = loop->exits; e; e = e->next) {
        found = 0;
        for (ed = e->block->n.succs; ed; ed = ed->next_succ)
            if (((BLOCK*)ed->dst)->loop != loop) {
                found = (BLOCK*)ed->dst;
                break;
            }
        if (*outBlk == 0)
            *outBlk = found;
        else if (found != *outBlk)
            return 0;
    }
    LurInvertBackEdge(loop, f, br, label, *outBlk);
    *outIsBranch = br->u.h.opcode == OPBRANCH;
    return label;
}

// 10b96030: on the exit path of copy n of a while loop, bring the IVs up to date; returns the new label
TUPLE* __fastcall LurWhileGenFinalValues(LOOP* loop, TUPLE* br, TUPLE* where, int n)
{
    LUR* lur = LOOP_LUR(loop);
    TUPLE* lab = TupMakeLabel(newlabel());
    TUPLE* last;
    TUPLE* t;
    CONS_CELL* c;

    TupInsertBefore(where, lab);
    lab->u.ins.line = where->u.ins.line;
    TupRemoveFromBranchList(br, ((SSR_LABEL*)br->u.instr.src->u.sym.u.ssr)->tuple);
    br->u.instr.src->u.sym.u.ssr = (SSR*)lab->u.ins.x24.label;
    TupAddToBranchList(lab, br);
    last = lab;
    if (lur != 0 && lur->iv != 0) {
        t = TupMakeTmpBinary(OPADD, lur->iv->u.h.type, TupCopy(lur->iv),
                             TupMakeIntConst(lur->iv->u.h.type, (i64)n * lur->step->u.icon.value),
                             TupInsertAfter, last);
        t->u.ins.line = br->u.ins.line;
        last = TupMakeUnary(OPASSIGN, t->u.instr.dst->u.h.type, TupCopy(lur->iv), TupCopy(t->u.instr.dst),
                            TupInsertAfter, t);
        last->u.ins.line = t->u.ins.line;
    }
    for (c = LOOP_SECIV(loop); c; c = c->next) {
        if (c->dom != 0 || c->postdom != 0) {
            if (c->step->u.icon.value >= 0)
                last = LurAddAssign(c->iv, TupMakeIntConst(c->iv->u.h.type, (i64)n * c->step->u.icon.value), OPADD, last);
            else
                last = LurAddAssign(c->iv, TupMakeIntConst(c->iv->u.h.type, -((i64)n * c->step->u.icon.value)), OPSUB, last);
        }
    }
    TupMakeBranch(OPGOTO, 0, where, 0, 0, TupInsertAfter, last);
    return lab;
}

// 10b96360: does the loop's head label have a single reference (the back edge)
#pragma warning(disable: 4716)
__declspec(noinline) int __fastcall LurLoopWithOneBackEdge(LOOP* loop)
{
    TUPLE* br = loop->tail->end->u.ins.prev;
    TUPLE* refs = ((SSR_LABEL*)br->u.instr.src->u.sym.u.ssr)->tuple->u.label.refs;
    int n = 0;

    for (; refs; refs = refs->u.h.next)
        n++;
    if (n > 1)
        return 0;
    return 1;
}

// 10b963a0: unroll a while loop (lur->cls 2): undo the back edge, copy the body, add exit paths
void __fastcall LurUnrollWhileLoop(LOOP* loop, LUR* lur, FUNC* f)
{
    LOOPEXIT* e;
    TUPLE* exitLabel;
    TUPLE* endT;
    TUPLE* br;
    TUPLE* stop;
    TUPLE* cursor;
    TUPLE* copy;
    TUPLE* copyLast;
    TUPLE* first;
    TUPLE* t;
    TUPLE* saved;
    CONS_CELL* c;
    BLOCK* exitBlk;
    int isBranch;
    int amount, n, k, budget;

    n = 0;
    for (e = loop->exits; e; e = e->next)
        if (++n > 1)
            return;
    budget = LurUnrollWhileLoopMaxCnt - LurUnrollWhileLoopCnt;
    LurUnrollWhileLoopCnt++;
    if (budget <= 0)
        return;
    amount = lur->amount;
    if (!LurLoopWithOneBackEdge(loop) || (exitLabel = LurUndoBackEdge(loop, f, &exitBlk, &isBranch)) == 0)
        return;
    exitLabel = LurDeriveExitLabel(loop);
    if (PogoFlag == 2)
        PogoLurUnrollFixed(loop, amount, 0);
    if (lur->step != 0)
        LurRenameInstr(lur->iv, loop->tail->end->u.ins.prev->u.ins.prev, 1, lur->step->u.icon.value);
    if (LurPerformIvRenaming != 0)
        LurRemoveIvStride(loop);
    endT = loop->tail->end;
    br = endT->u.ins.prev;
    stop = br;
    cursor = br;
    for (k = 1; k < amount; k++) {
        LoptScratchClear();
        first = loop->head->first->u.h.next;
        if (first == stop) {
            first->u.h.next = 0;
            copy = first;
            copyLast = first;
        } else {
            copy = LurPeelBody(loop, first, &copyLast, stop, 0);
        }
        if (LurPerformIvRenaming != 0) {
            LurMapCopyToOriginal(loop, copy);
            LurRenameIvs(loop, copy, k);
            LurModifyInterf(loop, copy);
            for (t = copy; t; t = t->u.h.next)
                if (t->u.h.kind == TK_BRANCH && ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple == exitLabel)
                    LurWhileGenFinalValues(loop, t, exitLabel, k + 1);
        }
        cursor->u.h.next = copy;
        copy->u.ins.prev = cursor;
        endT->u.ins.prev = copyLast;
        copyLast->u.h.next = endT;
        cursor = copyLast;
    }
    if (LurPerformIvRenaming != 0) {
        if (lur != 0 && lur->iv != 0)
            cursor = LurAddAssign(lur->iv, TupMakeIntConst(lur->iv->u.h.type, (i64)amount * lur->step->u.icon.value),
                                  OPADD, cursor);
        for (c = LOOP_SECIV(loop); c; c = c->next) {
            if (c->dom != 0 || c->postdom != 0) {
                i64 kk = (i64)amount * c->step->u.icon.value;

                cursor = LurAddAssign(c->iv, TupMakeIntConst(c->iv->u.h.type, kk), kk < 0 ? OPSUB : OPADD, cursor);
            }
        }
    }
    TupMakeBranch(OPGOTO, 0, loop->head->first->u.h.next, 0, 0, TupInsertAfter, cursor);   // [I] target
    saved = br->u.h.next;
    br->u.h.next = 0;
    LurRenameIvs(loop, loop->head->first, 0);
    for (t = loop->head->first; t; t = t->u.h.next)
        if (t->u.h.kind == TK_BRANCH && ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple == exitLabel)
            LurWhileGenFinalValues(loop, t, exitLabel, 1);
    br->u.h.next = saved;
}

// 10b96840: is the instruction `iv = iv + positive constant`
static __forceinline int LurAdmissibleSimpleLeaf(TUPLE* d)
{
    u8 k = d->u.h.kind;
    SYM* sym;

    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)d->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = d->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    return 1;
}

int __fastcall LurAdmissibleConstIvInc(TUPLE* instr)
{
    TUPLE* a = instr->u.instr.src;
    TUPLE* b = a->u.h.next;

    if (LurAdmissibleSimpleLeaf(b) && b->u.leaf.pair != 0 && a->u.h.kind == TK_ICONST && a->u.icon.value > 0)
        return 1;
    if (LurAdmissibleSimpleLeaf(a) && a->u.leaf.pair != 0 && b->u.h.kind == TK_ICONST && b->u.icon.value > 0)
        return 1;
    return 0;
}

// 10b96980: the constant (or leaf) the IV starts with: the one phi operand defined outside the loop
TUPLE* __fastcall LurCalculateConstInit(LOOP* loop, TUPLE* phi, i64* val, int* isConst, int unused)
{
    TUPLE* s;
    TUPLE* d;
    TUPLE* t;
    TUPLE* initDef = 0;
    TUPLE* defLeaf = 0;
    TUPLE* r;
    BLOCK* bb;

    for (s = phi->u.instr.src; s; s = s->u.h.next) {
        d = s->u.leaf.pair;
        if (d == 0)
            return 0;
        for (t = d->u.leaf.pair->u.ins.prev; t; t = t->u.ins.prev) {
            if (t->u.h.kind == TK_BLOCK) {
                bb = t->u.ins.x20.bb;
                if (bb->loop == 0 || bb->loop != loop) {
                    int had = initDef != 0;

                    defLeaf = d;
                    initDef = d->u.leaf.pair;
                    if (had)
                        return 0;
                }
                break;
            }
        }
    }
    if (initDef == 0)
        return 0;
    r = defLeaf;
    if (initDef->u.h.opcode == OPASSIGN) {
        r = initDef->u.instr.src;
        if (r->u.h.kind == TK_ICONST) {
            *val = r->u.icon.value;
            *isConst = 1;
            return r;
        }
        if (r->u.h.kind == TK_SYM || r->u.h.kind == TK_DATAADDR) {
            r = initDef->u.instr.dst;
            *isConst = 0;
        } else if (!(TKBIT(r) & 6) || r->u.reg.sym->def == 0) {
            *val = 0;
            *isConst = 0;
            return 0;
        } else {
            TupChangeSDSUtoSDMU(initDef);
            if (initDef->u.h.opcode != OPASSIGN)
                ICE(0x37d3);
            r = initDef->u.instr.src;
            *isConst = 0;
        }
    } else {
        *isConst = 0;
    }
    *val = 0;
    return r;
}

// 10b96ac0: the initial value of the phi's IV, found through the loop containing the phi
TUPLE* __fastcall LurDeriveInitial(TUPLE* phi, i64* val, int* isConst, int flag)
{
    TUPLE* t;
    BLOCK* bb;

    for (t = phi->u.ins.prev; t; t = t->u.ins.prev) {
        if (t->u.h.kind == TK_BLOCK) {
            LOOP* loop;
            bb = t->u.ins.x20.bb;
            loop = bb->loop;
            if (loop != 0 && loop->head == bb)
                return LurCalculateConstInit(loop, phi, val, isConst, flag);
        }
    }
    return 0;
}

// 10b96b10: the negated integer constant
TUPLE* __fastcall LurNegate(TUPLE* c)
{
    i64 val = -c->u.icon.value;
    TY ty = c->u.h.type;
    TUPLE* r = TupAlloc(TK_ICONST);

    r->u.h.opcode = OPICONST;
    r->u.h.type = ty;
    r->u.icon.value = TupFixIval(val, ty);
    return r;
}

// 10b96b60: the IV's step from the gathered cycle (sum of its add / sub constants); returns the constant leaf
TUPLE* __fastcall LurDeriveStep(CONS_CELL* unused, i64* out)
{
    SCCNODE* n;
    TUPLE* t;
    TUPLE* a;
    TUPLE* b;
    TUPLE* cst = 0;
    TUPLE* inc = 0;
    i64 sub;
    int nPhi = 0;

    *out = 0;
    for (n = LurSccTop; n; n = n->next) {
        t = n->instr;
        if (t->u.h.opcode != OPADD && t->u.h.opcode != OPSUB && t->u.h.opcode != OPPHI &&
            t->u.h.opcode != OPASSIGN)
            return 0;
        if (t->u.h.opcode == OPPHI && ++nPhi > 2)
            return 0;
        if (t->u.h.opcode == OPADD || t->u.h.opcode == OPSUB) {
            if (inc != 0) {
                *out = 0;
                return 0;
            }
            if (!LurAdmissibleConstIvInc(t))
                break;
            inc = t;
            a = t->u.instr.src;
            b = a->u.h.next;
            if (t->u.h.opcode == OPADD) {
                if (a->u.h.kind == TK_ICONST) {
                    *out += a->u.icon.value;
                    cst = a;
                } else if (b->u.h.kind == TK_ICONST) {
                    *out += b->u.icon.value;
                    cst = b;
                }
            } else {
                if (b->u.h.kind != TK_ICONST)
                    return 0;
                if (a->u.h.kind == TK_ICONST) {
                    sub = a->u.icon.value;
                    cst = a;
                } else if (b->u.h.kind == TK_ICONST) {
                    sub = b->u.icon.value;
                    cst = b;
                } else {
                    sub = 0;
                }
                *out -= sub;
            }
        }
    }
    if (n == 0 && LurSccTop != 0 && *out != 0 && *out == (int)*out) {
        if (inc->u.h.opcode != OPADD)
            return LurNegate(cst);
        return cst;
    }
    *out = 0;
    return 0;
}

// 10b96d00: the constant retyped to ty
TUPLE* __fastcall LurMakeConstWithType(TUPLE* c, u16 ty)
{
    TUPLE* r;
    i64 val;

    if (!TyCompatible(c->u.h.type, ty)) {
        val = c->u.icon.value;
        r = TupAlloc(TK_ICONST);
        r->u.h.opcode = OPICONST;
        r->u.h.type = ty;
        r->u.icon.value = TupFixIval(val, ty);
        return r;
    }
    return c;
}

// 10b96d60: follow single-def copies / widening converts of the leaf to a constant
TUPLE* __fastcall LurDemandDrivenConstProp(TUPLE* leaf, i64* val, int* isConst)
{
    TY ty = leaf->u.h.type;
    TUPLE* d;
    TUPLE* def;
    TUPLE* s;

    for (;;) {
        if (TKBIT(leaf) & 0x380) {
            *val = leaf->u.icon.value;
            *isConst = 1;
            return LurMakeConstWithType(leaf, ty);
        }
        if (!LurSimpleVarLeaf(leaf))
            break;
        d = leaf->u.leaf.pair;
        if (d == 0 || (d->u.leaf.f0c & 3) != 2)
            break;
        def = d->u.leaf.pair;
        if (def->u.h.opcode == OPASSIGN) {
            leaf = def->u.instr.src;
        } else {
            if (def->u.h.opcode == 0x291) {
                s = def->u.instr.src;
                if (((1 << (s->u.h.type >> 12)) & 0x1e) && (s->u.h.type & 0xfff) < (d->u.h.type & 0xfff)) {
                    leaf = s;
                    continue;
                }
            }
            break;
        }
    }
    *isConst = 0;
    *val = -1;
    return 0;
}

// 10b96ec0: the final value (limit) of the IV in the compare: the operand that is not the IV
static __forceinline int LurDeriveFinalSimpleLeaf(TUPLE* d)
{
    u8 k = d->u.h.kind;
    SYM* sym;

    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)d->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = d->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    return 1;
}

TUPLE* __fastcall LurDeriveFinal(LOOP* loop, TUPLE* cmp, SYM* sym, i64* val, int* isConst)
{
    TUPLE* a = cmp->u.instr.src;
    TUPLE* b = a->u.h.next;
    TUPLE* r;

    *val = 0;
    *isConst = 0;
    if (LurDeriveFinalSimpleLeaf(a) && a->u.leaf.pair != 0 && a->u.reg.sym == sym) {
        if (b->u.h.kind == TK_ICONST) {
            *val = b->u.icon.value;
            *isConst = 1;
            return b;
        }
        r = LurDemandDrivenConstProp(b, val, isConst);
        return r == 0 ? b : r;
    }
    if (!LurDeriveFinalSimpleLeaf(b) || b->u.leaf.pair == 0 || b->u.reg.sym != sym)
        return 0;
    if (a->u.h.kind == TK_ICONST) {
        *val = a->u.icon.value;
        *isConst = 1;
        return a;
    }
    r = LurDemandDrivenConstProp(a, val, isConst);
    return r == 0 ? a : r;
}

// the compare's type is one the unroller can keep in 32 bits
static int LurTypeIsSi32(TY ty)
{
    return ty == 0x1004 || ty == 0x2004 || ty == 0x1008 || ty == 0x2008;
}

// 10b97080: one compare operand is an IV with a definition and the other has a 32/64-bit integer type
int __fastcall LurTmpRestrictToSi32(TUPLE* cmp)
{
    TUPLE* a = cmp->u.instr.src;
    TUPLE* b = a->u.h.next;

    if ((LurQuirkVarLeaf(a) && a->u.leaf.pair != 0) || (LurQuirkVarLeaf(b) && b->u.leaf.pair != 0)) {
        if (LurQuirkVarLeaf(a) && a->u.leaf.pair != 0 && LurTypeIsSi32(b->u.h.type))
            return 1;
        if (LurQuirkVarLeaf(b) && b->u.leaf.pair != 0 && LurTypeIsSi32(a->u.h.type))
            return 1;
    }
    return 0;
}

// 10b97300: is the increment after the compared use within the loop tail (no use of the IV between)
int __fastcall LurPostIncremented(TUPLE* inc, TUPLE* phi, LOOP* loop)
{
    TUPLE* t = inc->u.ins.prev;
    TUPLE* s;
    TUPLE* pd;

    while (t->u.h.kind != TK_BLOCK)
        t = t->u.ins.prev;
    if (t->u.ins.x20.bb == loop->tail) {
        pd = phi->u.instr.dst;
        for (t = inc->u.h.next;; t = t->u.h.next) {
            if (t->u.h.kind == TK_BLOCK || t->u.h.opcode == OPCMP)
                return 1;
            if (t->u.h.iflags & 1)
                for (s = t->u.instr.src; s; s = s->u.h.next)
                    if (s->u.h.kind == TK_SYM && s->u.sym.u.sym->base == pd->u.reg.sym->base)
                        return 0;
        }
    } else
        return 0;
}

// 10b97390: classify the gathered cycle as a linear IV (init, step, final); *count = the trip count when known
int __fastcall LurClassifyLinearCycle(LOOP* loop, TUPLE* cmp, i64* count)
{
    SCCNODE* n;
    TUPLE* t;
    TUPLE* asg = 0;
    TUPLE* phi = 0;
    TUPLE* inc = 0;
    TUPLE* initT = 0;
    TUPLE* last = 0;
    TUPLE* stepT;
    TUPLE* finT;
    TUPLE* br;
    i64 initVal = 0, step, fin, tc, num;
    int initOk = 0, finOk, nPhi = 0, nInc = 0;
    u8 cc;
    CONS_CELL* unusedc = 0;
    LUR* lur;

    if (!LurTmpRestrictToSi32(cmp))
        return 0;
    *count = 0;
    if (LurSccTop == 0)
        return 0;
    for (n = LurSccTop; n; n = n->next) {
        t = n->instr;
        if (t->u.h.opcode != OPADD && t->u.h.opcode != OPSUB && t->u.h.opcode != OPPHI &&
            t->u.h.opcode != OPASSIGN)
            return 0;
        last = t;
        if (t->u.h.opcode == OPASSIGN) {
            if (asg != 0 && asg != t)
                return 0;
            asg = t;
        } else if (t->u.h.opcode == OPPHI) {
            initT = LurDeriveInitial(t, &initVal, &initOk, 0);
            phi = t;
            if (++nPhi > 2)
                return 0;
        }
        if (t->u.h.opcode == OPADD || t->u.h.opcode == OPSUB) {
            if (++nInc > 1)
                return 0;
            if (!LurAdmissibleConstIvInc(t))
                return 0;
            inc = t;
        }
    }
    if (nPhi == 0 || initT == 0 || inc == 0)
        return 0;
    if (last != 0 && last != LurSccTop->instr)
        return 0;
    if (!LurPostIncremented(inc, phi, loop))
        return 0;
    if (asg == 0 || TupCmpLeafs(asg->u.instr.dst, phi->u.instr.dst) != 0)
        return 0;
    stepT = LurDeriveStep(unusedc, &step);
    if (stepT == 0)
        return 0;
    finT = LurDeriveFinal(loop, cmp, phi->u.instr.dst->u.reg.sym, &fin, &finOk);
    if (finT == 0)
        return 0;
    if (cmp == 0 && !LurTupIsRegionConst(loop, finT))
        return 0;
    br = cmp->u.h.next;
    cc = ((u8*)br)[10] & 0xf;
    if (step < 0) {
        if (cc != 6 && cc != 4)
            return 0;
    } else if (cc != 5 && cc != 3) {
        return 0;
    }
    if (initOk != 0 && step != 0 && cmp != 0) {
        if (step < 0) {
            if (initVal > fin) {
                num = fin - initVal + step + (cc == 4 ? 1 : 0);
                *count = num / step;
            }
        } else if (fin > initVal) {
            tc = fin - initVal;
            num = tc + step - (cc == 3 ? 1 : 0);
            *count = num / step;
        }
    }
done:
    lur = (LUR*)getmem(0x15, 0x58);
    LOOP_LUR(loop) = lur;
    lur->iv = TupCopy(phi->u.instr.dst);
    lur->init = TupCopy(initT);
    lur->limit = TupCopy(finT);
    lur->step = TupCopy(stepT);
    lur->f48 = (int)inc;
    return 1;
}

// 10b976c0: is the instruction inside the loop
int __fastcall LurStillInLoop(LOOP* loop, TUPLE* t)
{
    if (t->u.h.kind != TK_ENTRY) {
        while (t->u.h.kind != TK_BLOCK)
            t = t->u.ins.prev;
        if (t->u.ins.x20.bb != 0 && t->u.ins.x20.bb->loop == loop)
            return 1;
    }
    return 0;
}

// 10b97700: push the instruction on the cycle stack
void __fastcall LurPushInstr(TUPLE* instr)
{
    SCCNODE* n = (SCCNODE*)getmem(0x15, sizeof(SCCNODE));

    n->instr = instr;
    if (LurSccTop == 0 && LurSccBot == 0) {
        n->next = 0;
        LurSccBot = n;
        LurSccTop = n;
        return;
    }
    n->next = LurSccTop;
    LurSccTop = n;
}

// 10b97740: collect the instructions of the dependence cycle through `instr`
void __fastcall LurGatherCycle(LOOP* loop, TUPLE* instr)
{
    TUPLE* s;
    TUPLE* d;

    if (((u8*)instr)[0x1c] == 0) {
        ((u8*)instr)[0x1c] = 1;
#pragma inline_depth(0)
        LurPushInstr(instr);
#pragma inline_depth()
        for (s = instr->u.instr.src; s; s = s->u.h.next) {
            if (LurQuirkVarLeaf(s) && s->u.leaf.pair != 0 && (d = s->u.leaf.pair->u.leaf.pair) != 0 &&
                LurStillInLoop(loop, d))
                LurGatherCycle(loop, d);
        }
    } else {
#pragma inline_depth(0)
        LurPushInstr(instr);
#pragma inline_depth()
    }
}

// 10b97820: is the leaf (the def side of a use) defined by a linear IV cycle of the loop
int __fastcall LurTupIsLinearIv(LOOP* loop, TUPLE* leaf, TUPLE* cmp, i64* out)
{
    TUPLE* def = leaf->u.leaf.pair;
    TUPLE* t;

    if (def->u.h.kind != TK_ENTRY) {
        for (t = def; t->u.h.kind != TK_BLOCK; t = t->u.ins.prev)
            ;
        if (t->u.ins.x20.bb != 0 && t->u.ins.x20.bb->loop == loop) {
            LurSccTop = 0;
            LurSccBot = 0;
            LurGatherCycle(loop, def);
            if (LurClassifyLinearCycle(loop, cmp, out))
                return 1;
        }
    }
    return 0;
}

// 10b97890: is the compare of a linear IV against something constant over the loop
static __forceinline int LurLinearTestSimpleLeaf(TUPLE* d)
{
    u8 k = d->u.h.kind;
    SYM* sym;

    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)d->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (d->u.reg.reg->kind == SK_REG && (d->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = d->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    return 1;
}

int __fastcall LurLinearTest(LOOP* loop, TUPLE* br, TUPLE* cmp, i64* out)
{
    TUPLE* a = cmp->u.instr.src;
    TUPLE* b = a->u.h.next;

    if (a->u.h.kind == TK_ICONST && a->u.icon.value != (int)a->u.icon.value)
        return 0;
    if (b->u.h.kind == TK_ICONST && b->u.icon.value != (int)b->u.icon.value)
        return 0;
    if (LurLinearTestSimpleLeaf(b) && b->u.leaf.pair != 0 && LurTupIsLinearIv(loop, b->u.leaf.pair, cmp, out))
        return 1;
    if (LurLinearTestSimpleLeaf(a) && a->u.leaf.pair != 0 && LurTupIsLinearIv(loop, a->u.leaf.pair, cmp, out))
        return 1;
    return 0;
}

// 10b97a20: is the branch a bottom test (<, <=, >, >=) whose exits all leave to one block
int __fastcall LurCanonicalBottomTested(LOOP* loop, TUPLE* br)
{
    BLOCK* common;
    int n;
    LOOPEXIT* e;
    GREDGE* ed;
    BLOCK* d;
    u8 cc;

    if (br == 0 || br->u.h.kind != TK_BRANCH || !LUR_BR_HAS_CMP(br))
        return 0;
    cc = ((u8*)br)[10] & 0xf;
    if (cc == 2 || cc == 1 || (cc != 5 && cc != 6 && cc != 4 && cc != 3) || !(loop->flags & 2))
        return 0;
    n = 0;
    for (e = loop->exits; e; e = e->next)
        n++;
    if (n == 1)
        return 1;
    common = 0;
    for (e = loop->exits; e; e = e->next)
        for (ed = e->block->n.succs; ed; ed = ed->next_succ) {
            d = (BLOCK*)ed->dst;
            if (d->loop != loop) {
                if (common == 0)
                    common = d;
                else if (common != d)
                    return 0;
            }
        }
    return 1;
}

// 10b97b10: the compare feeding the branch, through its SSA definition
TUPLE* __fastcall LurDeriveTestFromSsa(TUPLE* br)
{
    TUPLE* c = br->u.instr.src->u.h.next;
    TUPLE* d;
    u8 k = c->u.h.kind;
    SYM* sym;

    // the original inlines LurSimpleVarLeaf here, with the NoCodeGenPass != 0 arm falling through
    if (NoCodeGenPass != 0) {
        if (k != TK_REG) {
            if (k != TK_SYM)
                return 0;
            if (!(((u8*)c->u.sym.u.sym)[0x40] & 4))
                return 0;
        }
    } else {
        if (k != TK_REG || (c->u.reg.reg->kind == c->u.h.kind && (c->u.h.type & 0xf000) == 0x5000)) {
            if (k != TK_SYM)
                return 0;
            sym = c->u.sym.u.sym;
            if (sym->base->equivNext != 0)
                return 0;
            if (sym->kind != SK_TMP && sym->kind != SK_AUTO && sym->kind != SK_PARAM && sym->kind != SK_TA)
                return 0;
            if ((sym->fl5 & 2) && (sym->fl6 & 0x80))
                return 0;
        }
    }
    if (c->u.leaf.pair != 0) {
        d = c->u.leaf.pair->u.leaf.pair;
        if (d->u.h.opcode == OPCMP)
            return d;
    }
    return 0;
}

// 10b97ba0: is the source leaf invariant in the loop
int __fastcall LurInvariantSrc(LOOP* loop, TUPLE* leaf)
{
    u32 bit = TKBIT(leaf);
    TUPLE* p;

    if (!(bit & 0x380) && !(bit & 0x18)) {
        if (((bit & 0x60) || leaf->u.h.kind == TK_SYM) && ((leaf->u.leaf.lflags & 0x40) || (leaf->u.leaf.lflags2 & 8)))
            return 0;
        if (bit & 6) {
            p = leaf->u.leaf.pair;
            if (p != 0) {
                if ((p->u.leaf.f0c & 3) == 1)
                    return 1;
                return LurInvariantDst(loop, p);
            }
        }
        if (!LurInvariantLeaf(loop, 0, leaf, 0))
            return 0;
    }
    return 1;
}

// 10b97c10: is the definition behind the leaf invariant (defined outside, or a pure expression of invariants)
int __fastcall LurInvariantDst(LOOP* loop, TUPLE* d)
{
    u32 bit = TKBIT(d);
    TUPLE* def;
    TUPLE* s;

    if (((bit & 0x60) || d->u.h.kind == TK_SYM) && ((d->u.leaf.lflags & 0x40) || (d->u.leaf.lflags2 & 8)))
        return 0;
    if (!(bit & 6) || (def = d->u.leaf.pair) == 0)
        return 0;
    if (LurIsInstrInLoop(loop, def)) {
        if (def->u.h.opcode == OPPHI)
            return 0;
        if (def->u.instr.dst->u.h.next != 0)
            return 0;
        if (TupQuerySideEffectHelper(def, 1))
            return 0;
        for (s = def->u.instr.src; s; s = s->u.h.next)
            if (!LurInvariantSrc(loop, s))
                return 0;
    }
    return 1;
}

// 10b97ca0: is the leaf the loop's primary IV or a renamable secondary one
int __fastcall LurTupIsPrimaryOrRenamableSecondary(TUPLE* leaf, LOOP* loop)
{
    SYM* sym;
    LUR* lur;
    CONS_CELL* c;

    if (leaf->u.h.kind == TK_SYM) {
        sym = leaf->u.sym.u.sym;
        lur = LOOP_LUR(loop);
        if (lur != 0 && lur->iv != 0 && SymCmpSym(sym, lur->iv->u.sym.u.sym) == 0)
            return 1;
        for (c = LOOP_SECIV(loop); c; c = c->next)
            if ((c->dom != 0 || c->postdom != 0) && SymCmpSym(sym, c->iv->u.sym.u.sym) == 0)
                return 1;
    }
    return 0;
}

// 10b97d00: the leaves written in the loop that are not invariant
void __fastcall LurCollectModified(LOOP* loop)
{
    LURTUP* list = 0;
    LURTUP* p;
    LURTUP* n;
    BLOCK* b;
    TUPLE* t;
    TUPLE* d;

    if (loop->head == (BLOCK*)loop->tail->n.next) {
        LOOP_LUR(loop)->freeList = 0;
        return;
    }
    for (b = loop->head; b != (BLOCK*)loop->tail->n.next; b = (BLOCK*)b->n.next)
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
            if (t->u.h.iflags & 1)
                for (d = t->u.instr.dst; d; d = d->u.h.next) {
                    if (((TKBIT(d) & 6) && d->u.sym.u.sym->def != 0) || LurInvariantDst(loop, d))
                        continue;
                    for (p = list; p; p = p->next)
                        if (TupCmpLeafs(p->tup, d) == 0)
                            break;
                    if (p != 0)
                        continue;
                    n = (LURTUP*)getmem(0x15, sizeof(LURTUP));
                    n->tup = TupCopy(d);
                    n->next = list;
                    list = n;
                }
    LOOP_LUR(loop)->freeList = list;
}
