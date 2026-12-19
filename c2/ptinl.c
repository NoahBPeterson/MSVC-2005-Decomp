// c2.dll ptinl.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\ptinl.obj): partial inlining.
// Splits a function into an "inlinee" (the hot entry part up to the first conditional exit) and a "remainder":
// PtInlInitialTest/GetPartialInlineeShape pick the shape bottom-up, PtInlGetInlinee/GetRemainder cut the
// function into the two halves, PtInlGenCall builds the call of the remainder, PtInlCodeMotion hoists
// parameter-independent code. First draft written from the Ghidra output and the disassembly: every function is
// present and faithful in structure, not tuned for the byte match. Status: ptinl.md.
// Built as C, /O2 /Gr (__fastcall default), /GL + /LTCG.
#define ICE_FILE C2_SRCDIR L"ptinl.c"
#include "c2.h"

#define AT(p, off, T) (*(T*)((char*)(p) + (off)))     // field not yet named in il.h: read at that offset

// c2 LTCG inlined SbvCreateFrom/SbvDup at these sites: header of the source's kind, then SbvCopy
static __forceinline int PtInlFbvTestInl(unsigned n, FBV* v);
__forceinline static unsigned PtInlSbvNextExInl(SBVITER* it);
__forceinline static SBV* PtInlSbvDup(SBV* src)
{
    SBV* v = SbvCreateInl(src->kind);
    SbvCopy(src, v);
    return v;
}

// ---- types ------------------------------------------------------------------------------------------------------

// il.h: CGNODE overlays used here (CGNODE.wpa[] +0x50): +0x44 shape set, +0x58 PTINLBU
#define CG_SHAPE(cg)  AT(cg, 0x44, SBV*)    // successor-edge bits of the chosen inlinee shape (PtInlEncodeDecodeShape)
#define CG_BU(cg)     AT(cg, 0x58, PTINLBU*)
// il.h: TLABEL +0x34: the label of the copy a label is mapped to while a stream is duplicated
#define T_LABEL_ALIAS(l) AT(l, 0x34, TUPLE*)
// a TK_BRANCH that is not a plain jump (has condition setters, is OPJCC-like or a machine conditional)
#define PTINL_COND_BRANCH(t) ((t)->u.br.ccsetters != 0 || (t)->u.h.opcode == 0x2c6 \
    || ((t)->u.h.opcode > 0x315 && (t)->u.h.opcode < 0x477 && (t)->u.h.opcode != 0x381 && (t)->u.h.opcode != 0x399 \
        && (t)->u.h.opcode != 0x408 && (t)->u.h.opcode != 0x409))

// ---- prototypes of other modules (c2.h "other modules" block) -------------------------------------------------------------

/* ===== functions ===== */

// 10bc1510 regs: f eax
void __fastcall PtInlInitialTest(FUNC* f)
{
    CGNODE* cg;
    TUPLE* t;
    int ok = 0;
    SBV* shape;

    if (Globopt_flag != 0 && FWvmSafe == 0 && PogoMasterFlag != 1 && PogoIncrementalAllowed == 0
        && (PogoMasterFlag == 0 || ((f->entry->cg->flags & 0x20000) == 0 && (f->flags2 & 1) == 0))
        && (f->entry->flags & 0x3440) == 0
        && (f->entry->flags50 & 0x40) != 0 && (f->entry->flags50 & 0x82000) == 0
        && (f->flags & 0x10) == 0 && (f->flags & 0x100000) == 0 && (f->flags2 & 0x400000) == 0
        && PtInlHasBigStack(f) == 0) {
        int udt;
        for (t = f->fg->g.first ? ((BLOCK*)f->fg->g.first)->first->u.h.next : 0;
             t != 0 && t->u.h.kind != TK_ENTRY; t = t->u.h.next)
            ;
        udt = EntryHasReturnUDT(t) != 0;
        if ((f->flags & 0x140000) == 0 || !udt) {
            if (Wvm_flag == 0)
                ok = 1;
        } else if (NoCodeGenPass == 0 && PogoFlag == 2) {
            PogoInlineWarn(f, t, 0);
        }
    }
    if (BottomOpt != 0) {
        cg = f->entry->cg;
        if (cg != 0 && (f->entry == cg->entry || (PogoMasterFlag == 1 && AT(f->entry, 0xac, void*) == (void*)cg->entry)))
            cg->flags ^= ((ok << 10) ^ cg->flags) & 0x400;
    }
    shape = SbvCreateInl(4);
    CG_SHAPE(f->entry->cg) = shape;
    if (PogoMasterFlag == 0 && ok == 1)
        PtInlGetPartialInlineeShape(f);
}

// 10bc16e0 regs: f edi
void __fastcall PtInlGetPartialInlineeShape(FUNC* f)
{
    SSR_FUNC* entry = f->entry;
    CGNODE* cg;
    int hadExitGotos;
    BLOCKLIST* list;
    unsigned long mask;
    int dummy;

    if (BottomOpt != 0 && PogoMasterFlag == 0) {
        hadExitGotos = PtInlRemoveExitGotos(f);
        FgBuildFlowGraphMinimal(f);
        FgRemoveDuplicateArcs(f);
        FgNumberBlocksHelper(f->fg, (SSR*)entry, 1);
        FgFindDominatorsGraph(f->fg);
        LgFindReachableGraph((FGRAPH*)f->fg);
        CG_SHAPE(f->entry->cg) = SbvCreateInl(4);
        if (PtInlFindInitialPartialInlinee(f, &dummy) == 0 || (list = PtInlEnumRmdrEntries(f)) == 0) {
            if (BottomOpt != 0) {
                cg = entry->cg;
                if (cg != 0 && (entry == cg->entry || (PogoMasterFlag == 1 && AT(entry, 0xac, void*) == (void*)cg->entry)))
                    cg->flags &= ~0x400u;
            }
            if (hadExitGotos)
                PtInlReplaceExitGotos(f);
            return;
        }
        cg = entry->cg;
        if (BottomOpt != 0 && cg != 0
            && (entry == cg->entry || (PogoMasterFlag == 1 && AT(entry, 0xac, void*) == (void*)cg->entry))
            && (cg->flags >> 10 & 1) != 0) {
            if ((cg->wpa70 & 2) != 0)
                PtInlMarkInlinedCallees(f);
        } else {
            SbvFreeList(CG_SHAPE(cg));
        }
        PtInlEncodeDecodeShape(f, &list, &mask);
        PtInlCollectBUInfo(f, list, (int)mask);
        LgFreeReachInfoGraph((FGRAPH*)f->fg);
        FgFreeDomInfoGraph((FGRAPH*)f->fg);
        FgFreeExistingGraph(f);
        if (hadExitGotos)
            PtInlReplaceExitGotos(f);
    } else {
        if (BottomOpt != 0 && PogoMasterFlag != 0) {
            cg = entry->cg;
            if (cg != 0 && (entry == cg->entry || (PogoMasterFlag == 1 && AT(entry, 0xac, void*) == (void*)cg->entry)))
                cg->flags &= ~0x400u;
        }
        CG_SHAPE(entry->cg) = SbvCreateInl(4);
    }
}

// 10bc18f0 regs: f eax
void __fastcall PtInlCollectBUInfo(FUNC* f, BLOCKLIST* list, int mask)
{
    CGNODE* cg = f->entry->cg;
    PTINLBU* bu;
    SBV* a;
    SBV* b;
    TUPLE* tail;
    TUPLE* head;

    bu = (PTINLBU*)getmem(0x11, sizeof(PTINLBU));
    CG_BU(cg) = bu;
    CG_BU(cg)->mask = (unsigned)mask;
    a = SbvCreateInl(8);
    b = SbvCreateInl(8);
    if (PogoFlag == 0)
        FgWeightFlowGraph(f);
    PtInlBUParamInfo(f, list, a, b);
    head = (TUPLE*)list; tail = (TUPLE*)(int)mask;
    PtInlMakeInlineeCopy(f, &head, &tail, a, b);
    InlCollectInfo(f);
    PtInlRestoreOrigFunc(f, head, tail);
    SbvFreeHInl(a);
    SbvFreeHInl(b);
}

// 10bc1a00: f = stack arg 1, shape list, bv a, bv b
void __fastcall PtInlBUParamInfo(FUNC* f, BLOCKLIST* shape, SBV* a, SBV* b)
{
    GRNODE* g;
    ARC* arc;
    BLOCK* inlRoot = 0;
    SBV* c;
    TUPLE* entryT;
    TUPLE* fm;
    int nparams = 0;
    int* counts;
    BLOCK* blk;
    int rmdr = 0;
    int cost;
    SBV* params;
    SBVITER it;
    unsigned k;
    PTINLBU* bu = CG_BU(f->entry->cg);

    for (g = f->fg->g.first; g != 0; g = g->next)
        if (g->flags & 1)
            g->flags &= ~4u;
    for (arc = (ARC*)shape->block->n.preds; arc != 0; arc = (ARC*)arc->e.next_pred) {
        inlRoot = (BLOCK*)arc->e.src;
        if ((inlRoot->n.flags & 1) == 0)
            break;
    }
    c = SbvCreateInl(8);
    for (entryT = ((BLOCK*)f->fg->g.first)->first->u.h.next; entryT != 0 && entryT->u.h.kind != TK_ENTRY;
         entryT = entryT->u.h.next)
        ;
    for (fm = (TUPLE*)entryT->u.ins.x24.formals; fm != 0; fm = fm->u.h.next) {
        SYM* base = fm->u.sym.u.sym->base;
        if (TY_CLASS(base->ty) == 6 || TY_CLASS(base->ty) == 7) {
            SbvSetBit(base->key, b);
        } else {
            SYM* m;
            for (m = base; m != 0; m = m->equivNext)
                SbvSetBit(m->key, c);
        }
        nparams++;
    }
    if (f->retSym != 0) {
        SbvSetBit(((SSR*)f->retSym)->sym->key, c);
        nparams++;
    }
    if (nparams < 1) {
        counts = 0;
    } else {
        counts = (int*)getmem(0x11, nparams * 4);
        memset(counts, 0, nparams * 4);
    }
    PtInlProcessInlBlockForBenefit(inlRoot, c, b, entryT, counts);
    bu->weights = (unsigned*)counts;
    for (blk = (BLOCK*)f->fg->g.first; ; ) {
        BLOCKLIST* s;
        if (((c->head == 0) && (b->head == 0)) || blk == (BLOCK*)f->fg->g.last)
            break;
        for (s = shape; s != 0; s = s->next) {
            if (PtInlFbvTestInl(s->block->number, (FBV*)blk->reach)) {
                rmdr += PtInlProcessRmdrBlockForBenefit(blk, a, c, b);
                break;
            }
        }
        blk = (BLOCK*)blk->n.next;
    }
    cost = SbvCount(a);
    bu->cost = cost * PtInlParamCost + 1 + rmdr;
    params = SbvCreate(0x11);
    for (k = SbvNextEx(b, &it); k != (unsigned)-1; k = SbvNextEx(0, &it)) {
        SYM* s = SymKeyToSym(k);
        if (s->kind == SK_PARAM) {
            unsigned idx = 0;
            for (fm = (TUPLE*)entryT->u.ins.x24.formals; fm != 0; fm = fm->u.h.next, idx++)
                if (fm->u.sym.u.sym->base == (SYM*)s->def)
                    break;
            SbvSetBit(idx, params);
        }
    }
    bu->params = params;
    SbvFreeHInl(c);
}

// 10bc1f10: blk, set a (params still needed), set b, entry tuple, counts
void __fastcall PtInlProcessInlBlockForBenefit(BLOCK* blk, SBV* a, SBV* b, TUPLE* entryT, int* const counts)
{
    ARC* arc;
    TUPLE* t;

    blk->n.flags |= 4;
    for (arc = (ARC*)blk->n.preds; arc != 0; arc = (ARC*)arc->e.next_pred) {
        BLOCK* p = (BLOCK*)arc->e.src;
        if ((p->n.flags & 1) != 0 && (p->n.flags & 4) == 0)
            PtInlProcessInlBlockForBenefit(p, a, b, entryT, counts);
    }
    for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
        TUPLE* l;
        int cur;
        if ((t->u.h.iflags & 1) == 0)
            continue;
        cur = 0;
        for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
            if (l->u.h.kind == TK_DATAADDR) {
                SYM* s = l->u.sym.u.sym;
                if (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM
                    || s->kind == SK_TA)
                    SbvSetBit(s->base->key, b);
            } else {
                unsigned bit = 1u << (l->u.h.kind & 0x1f);
                if (t->u.h.opcode != OPCMP && t->u.h.opcode != OPARG && t->u.h.opcode != OPMBARG
                    && (bit & 0x380) == 0 && (bit & 0x18) == 0) {
                    if ((bit & 6) != 0 && (cur == 0 || (l->u.leaf.lflags & 0x20) != 0)) {
                        SYM* sym = 0;
                        SBV* ps = 0;
                        if (InlParamBasedLeafHelper(l, t, &sym, (int*)&ps) != 0 && sym != 0
                            && SbvTestBit(ps, sym->key) == 0) {
                            if (cur == 0) {
                                cur = InlGetSymParamNumber(entryT, sym);
                            } else {
                                counts[InlGetSymParamNumber(entryT, sym) - 1]++;
                            }
                            continue;
                        }
                    }
                    cur = -1;
                }
            }
        }
        if (cur != 0 && cur != -1)
            counts[cur - 1]++;
        for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
            if (l->u.h.kind == TK_SYM) {
                SYM* s = l->u.sym.u.sym;
                if ((s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM
                     || s->kind == SK_TA) && s->def == 0 && PtInlIsConstantExpr(t) == 0) {
                    if (TY_CLASS(s->ty) == 6 || TY_CLASS(s->ty) == 7) {
                        SbvSetBit(s->base->key, b);
                    } else {
                        SYM* m;
                        for (m = s->base; m != 0; m = m->equivNext)
                            if (s->offset <= m->offset && m->offset + m->size <= s->offset + s->size)
                                SbvSetBit(m->key, a);
                    }
                }
            }
        }
    }
}

// 10bc2280: blk, A = enclosing-sym set, B = syms still to clear, C = aggregate set
__declspec(noinline) static int __fastcall PtInlClrOvNoInline(SYM* s, SBV* bv)
{
    return PtInlClrOverlappedSyms(s, bv);
}
#define PtInlClrOv(s, bv) PtInlClrOvNoInline((s), (bv))
unsigned int __fastcall PtInlProcessRmdrBlockForBenefit(BLOCK* blk, SBV* A, SBV* B, SBV* C)
{
    TUPLE* t;
    int n = 0;

    for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
        TUPLE* l;
        if ((t->u.h.iflags & 1) == 0)
            continue;
        for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
            SYM* s;
            if ((1 << l->u.h.kind & 0xc) == 0)
                continue;
            s = l->u.sym.u.sym;
            if (s->kind != SK_TMP && s->kind != SK_AUTO && s->kind != SK_PARAM
                && s->kind != SK_TA)
                continue;
            if (l->u.h.kind == TK_DATAADDR)
                s = s->base;
            if (SbvTestBitInl(C, s->base->key)) {
                PtInlSetEnclosingSym(A, s);
                n++;
                PtInlClrOv(s, B);
            } else if (PtInlClrOv(s, B) != 0) {
                SYM* e = PtInlGetEnclosingSym(A, s);
                if (TY_CLASS(e->ty) == 6 || TY_CLASS(e->ty) == 7)
                    SbvSetBitGInl(e->base->key, C);
                PtInlSetEnclosingSym(A, e);
            }
        }
        for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
            SYM* s;
            if (l->u.h.kind != TK_SYM)
                continue;
            s = l->u.sym.u.sym;
            if (s->kind != SK_TMP && s->kind != SK_AUTO && s->kind != SK_PARAM
                && s->kind != SK_TA)
                continue;
            if (SbvTestBitInl(C, s->base->key)) {
                n++;
                PtInlSetEnclosingSym(A, s);
                PtInlClrOv(s, B);
            }
        }
    }
    return n;
}

// 10bc24b0 regs: sym edi, bv stack
int __fastcall PtInlClrOverlappedSyms(SYM* sym, SBV* bv)
{
    SYM* m;
    int r = 0;
    for (m = sym->base; m != 0; m = m->equivNext) {
        if (sym->offset <= m->offset && sym->offset + sym->size >= m->offset + m->size)
            r |= SbvTestAndClrBit(m->key, bv);
    }
    return r;
}

// 10bc2500: builds a stream that calls the original function for every entry arc of the selected blocks,
// splices it in place of f's body (*head/*tail receive the original first/last tuple, see PtInlRestoreOrigFunc)
__forceinline static SYM* PtInlSymKeyToSymK(u32 key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}
void __fastcall PtInlMakeInlineeCopy(FUNC* f, TUPLE** head, TUPLE** tail, SBV* a, SBV* b)
{
    SSR_FUNC* entry = f->entry;
    FGRAPH* fg = f->fg;
    GRNODE* g;
    TUPLE* blkHead;
    TUPLE* blkTail;
    TUPLE* lab;
    BLOCK* blk;
    BLOCK* lastBlk;

    for (g = fg->g.first; g != 0; g = g->next) {
        TUPLE* first = ((BLOCK*)g)->first->u.h.next;
        if (first->u.h.kind == TK_LABEL)
            T_LABEL_ALIAS(first) = 0;
    }
    blkHead = TupMakeBlock();
    blkTail = TupMakeBlock();
    blkHead->u.h.next = blkTail;
    blkTail->u.ins.prev = blkHead;
    lab = TupMakeLabel(newlabel());
    lab->u.ins.prev = blkTail->u.ins.prev;
    blkTail->u.ins.prev = lab;
    lab->u.h.next = blkTail;
    lab->u.ins.prev->u.h.next = lab;
    ((BLOCK*)fg->g.last)->n.flags |= 1;

    for (blk = (BLOCK*)fg->g.first; blk != 0; blk = (BLOCK*)blk->n.next) {
        if ((blk->n.flags & 1) == 0) {
            ARC* arc;
            for (arc = (ARC*)blk->n.preds; arc != 0; arc = (ARC*)arc->e.next_pred) {
                TUPLE* first;
                TY ty;
                TUPLE* call;
                TUPLE* leaf;
                unsigned k;
                SBVITER it;
                if ((((BLOCK*)arc->e.src)->n.flags & 1) == 0)
                    continue;
                // an entry arc: the original function is called from the new stream
                first = blk->first->u.h.next;
                if (first->u.h.kind == TK_LABEL) {
                    TUPLE* al = PtInlCopyInlineeLabel(first);
                    al->u.ins.prev = lab->u.ins.prev;
                    lab->u.ins.prev = al;
                    al->u.h.next = lab;
                    al->u.ins.prev->u.h.next = al;
                }
                ty = p2type(entry->attr & 0x1f, AT(entry, 0x3c, int));
                if (MscHasStructParam(AT(entry, 0x3c, int), entry->flags & 0x1c, ty))
                    ty = 0x3004;
                if ((entry->attr & 0x1f) == 7) {
                    TUPLE* target = TupMakeUserAddr((SSR*)entry);
                    call = TupMakeCall(OPCALL, 0x8000, 0, target, 0, TupInsertBefore, lab);
                    call->u.ins.line = (u16)LineOffset;
                    leaf = 0;
                } else {
                    TUPLE* target = TupMakeUserAddr((SSR*)entry);
                    leaf = TupMakeTmpReg(ty);
                    call = TupMakeCall(OPCALL, ty, leaf, target, 0, TupInsertBefore, lab);
                    leaf->u.reg.sym->def = call;
                }
                for (k = SbvNextEx(a, &it); k != (unsigned)-1; k = SbvNextEx(0, &it)) {
                    SYM* s = PtInlSymKeyToSymK(k);
                    TUPLE* arg;
                    TUPLE* tmp;
                    TUPLE* asg;
                    if (SbvTestBitInl(b, k))
                        arg = TupMakeDataAddr(SymAddressOpcode[s->kind], s), arg->u.h.type = TyPtrType;
                    else
                        arg = TupMakeSym(SymExtractOpcode[s->kind], s->ty, s);
                    tmp = TupMakeTmpReg(arg->u.h.type);
                    asg = TupMakeUnary(OPASSIGN, arg->u.h.type, tmp, arg, TupInsertBefore, call);
                    tmp->u.reg.sym->def = asg;
                    TupAppendSrc(call, tmp);
                }
                if ((entry->attr & 0x1f) != 7) {
                    TUPLE* ret = TupMakeReturn(OPRET, ty, 0, call->u.instr.dst, TupInsertAfter, call);
                    ret->u.ins.line = (u16)LineOffset;
                    call = ret;
                }
                {
                    TUPLE* target;
                    TUPLE* br;
                    if (lab->u.h.kind == TK_LABEL)
                        target = TupMakeCodeAddr(OPINTERNAL, (SSR*)lab->u.ins.x24.label);
                    else
                        target = lab;
                    br = TupMakeBranch(OPGOTO, 0, target, 0, 0, TupInsertAfter, call);
                    br->u.ins.line = (u16)LineOffset;
                }
                CG_BU(entry->cg)->count += blk->count;
            }
        } else {
            TUPLE* t;
            for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
                TUPLE* cur;
                if (t->u.h.kind == TK_LABEL) {
                    cur = PtInlCopyInlineeLabel(t);
                } else {
                    cur = TupCopyOneUnique(t, 0);
                    if ((1u << (t->u.h.kind & 0x1f)) & 0x140000)
                        PtInlRetargetInlineeTransfer(cur);
                }
                if (cur->u.h.kind == TK_EXIT) {
                    cur->u.h.next = lab->u.h.next;
                    lab->u.h.next = cur;
                    cur->u.ins.prev = lab;
                    cur->u.h.next->u.ins.prev = cur;
                } else {
                    cur->u.ins.prev = lab->u.ins.prev;
                    lab->u.ins.prev = cur;
                    cur->u.h.next = lab;
                    cur->u.ins.prev->u.h.next = cur;
                }
            }
        }
    }
    FgFreeExistingGraph(f);
    fg = f->fg;
    lastBlk = (BLOCK*)fg->g.last;
    *head = ((BLOCK*)fg->g.first)->first->u.h.next;
    *tail = lastBlk->end->u.ins.prev;
    ((BLOCK*)fg->g.first)->first = blkHead;
    lastBlk->end = blkTail;
    FgBuildFlowGraphMinimal(f);
}

// 10bc3100 regs: lab edi: the label tuple a copy of `lab` is mapped to (made on first use)
static TUPLE* __fastcall PtInlCopyInlineeLabel(TUPLE* lab)
{
    if (T_LABEL_ALIAS(lab) == 0) {
        SSR_LABEL* s = newlabel();
        TUPLE* l = TupAlloc(TK_LABEL);
        l->u.h.opcode = OPLABEL;
        l->u.ins.x24.label = s;
        s->tuple = l;
        l->u.ins.line = 0;
        T_LABEL_ALIAS(lab) = l;
    }
    return T_LABEL_ALIAS(lab);
}

// 10bc3140
void __fastcall PtInlRetargetInlineeTransfer(TUPLE* t)
{
    if (t->u.h.kind == TK_BRANCH) {
        TUPLE* target = t->u.instr.src;
        if (target->u.h.kind == TK_CODEADDR && ((SSR_LABEL*)target->u.sym.u.ssr)->tuple != 0)
            TupReplaceBranchTarget(t, PtInlCopyInlineeLabel(((SSR_LABEL*)target->u.sym.u.ssr)->tuple), 1);
    } else {
        TUPLE* c;
        TupReplaceBranchTarget(t, PtInlCopyInlineeLabel(t->u.sw.deflt), 1);
        for (c = t->u.sw.cases; c != 0; c = c->u.h.next)
            TupReplaceBranchTarget(c, PtInlCopyInlineeLabel(AT(c, 0x34, TUPLE*)), 1);   // [I] case label read at +0x34 as in the original
    }
}

// 10bc3210 regs: f esi, head stack, tail edi: undo PtInlMakeInlineeCopy, putting the original stream back
void __fastcall PtInlRestoreOrigFunc(FUNC* f, TUPLE* head, TUPLE* tail)
{
    TUPLE* t;
    TUPLE* b1;
    TUPLE* b2;
    FgFreeExistingGraph(f);
    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != 0 && t->u.h.kind != TK_ENTRY; t = t->u.h.next)
        ;
    TupFreeList(t->u.h.next);
    b1 = TupAlloc(TK_BLOCK);
    b1->u.h.opcode = OPBLOCK;
    b1->u.ins.line = 0;
    ((BLOCK*)f->fg->g.first)->first = b1;
    b2 = TupAlloc(TK_BLOCK);
    b2->u.h.opcode = OPBLOCK;
    b2->u.ins.line = 0;
    ((BLOCK*)f->fg->g.last)->end = b2;
    b1->u.h.next = head;
    head->u.ins.prev = ((BLOCK*)f->fg->g.first)->first;
    ((BLOCK*)f->fg->g.last)->end->u.ins.prev = tail;
    tail->u.h.next = ((BLOCK*)f->fg->g.last)->end;
}

// 10bc32b0: blocks outside the selected part that are entered from it, as a list
BLOCKLIST* __fastcall PtInlEnumRmdrEntries(FUNC* f)
{
    GRNODE* g;
    BLOCKLIST* list = 0;
    for (g = f->fg->g.first; g != 0; g = g->next) {
        GREDGE* e;
        if ((g->flags & 1) == 0)
            continue;
        for (e = ((BLOCK*)g)->n.succs; e != 0; e = e->next_succ) {
            BLOCK* dst = (BLOCK*)e->dst;
            if ((dst->n.flags & 1) == 0 && dst != (BLOCK*)f->fg->g.last) {
                BLOCKLIST* l;
                for (l = list; l != 0; l = l->next)
                    if (l->block == dst)
                        break;
                if (l == 0) {
                    l = (BLOCKLIST*)getmem(7, sizeof(BLOCKLIST));
                    l->next = list;
                    l->block = dst;
                    list = l;
                }
            }
        }
    }
    return list;
}

// 10bc3330 regs: stack: nonzero when the locals' total size passes 8K
int __fastcall PtInlHasBigStack(FUNC* f)
{
    PtInlHasBigStackAllocAccum = 0;
    walk_syms_with_context(WALK_EACH, 1, PtInlHasBigStackHelper);   // 0x10bbec50 callback, ctx 1
    return PtInlHasBigStackAllocAccum > 0x2000;
}

// 10bc3360 regs: s ecx: adds the size of every auto (stack) data symbol
void __fastcall PtInlHasBigStackHelper(SSR* s)
{
    if (s->cls == 1 && (s->attr & 0x1c000) == 0x4000)
        PtInlHasBigStackAllocAccum += s->size;
}

// 10bc3380 regs: f eax, list stack, count ebx: encode (NoCodeGenPass) or decode the entry shape into
// FUNC.entry.cg's shape set (bit per successor edge of a conditional transfer)
void __fastcall PtInlEncodeDecodeShape(FUNC* f, BLOCKLIST** list, unsigned long* count)
{
    SBV* shape = CG_SHAPE(f->entry->cg);
    GRNODE* g;
    unsigned n = 0;

    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* b = (BLOCK*)g;
        int inlFlag = b->n.flags & 1;
        TUPLE* last = b->end->u.ins.prev;
        if (((last->u.h.kind == TK_BRANCH && PTINL_COND_BRANCH(last)) || last->u.h.kind == TK_SWITCH)
            && (last->u.h.iflags & 8) == 0) {
            GREDGE* e;
            for (e = b->n.succs; e != 0; e = e->next_succ, n++) {
                BLOCK* dst = (BLOCK*)e->dst;
                if (NoCodeGenPass != 0) {
                    if (inlFlag != 0 && (dst->n.flags & 1) == 0)
                        SbvSetBitGInl(n, shape);
                } else if (SbvTestBitInl(shape, n) && (dst->n.flags & 2) == 0) {
                    BLOCKLIST* l;
                    dst->n.flags |= 2;
                    (*count)++;
                    l = (BLOCKLIST*)getmem(7, sizeof(BLOCKLIST));
                    l->block = dst;
                    l->next = *list;
                    *list = l;
                }
            }
        }
    }
}

// 10bc3500: out receives the instruction estimate bookkeeping of the Aux walk
int __fastcall PtInlFindInitialPartialInlinee(FUNC* f, int* out)
{
    FBV* seen = FbvCreate(7, FgBlockCount);
    int r = PtInlFindInitialPartialInlineeAux(f, (SBV*)seen, out);
    *(SBV**)seen = rgbvFreeList[seen->kind];
    rgbvFreeList[seen->kind] = (SBV*)seen;
    return r;
}

static __forceinline int PtInlFbvTestInl(unsigned n, FBV* v)
{
    return (v->bits[n >> 6] & BIT_masks[n & 63]) != 0;
}

static __forceinline void PtInlFbvSetInl(unsigned n, FBV* v)
{
    v->bits[n >> 6] |= BIT_masks[n & 63];
}

// 10bc3540: walk the single-successor chain from the entry block, collecting the part to inline
int __fastcall PtInlFindInitialPartialInlineeAux(FUNC* f, SBV* seenBv, int* out)
{
    FBV* seen = (FBV*)seenBv;
    BLOCK* b;
    unsigned est = 0;

    BpComputeFlowgraphProbabilities(f);
    b = (BLOCK*)f->fg->g.first;
    *out = 0;
    while (b != 0) {
        TUPLE* t;
        GREDGE* succ;
        if (PtInlFbvTestInl(b->number, seen))
            return 0;
        PtInlFbvSetInl(b->number, seen);
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (PtInlThwartedTup(f, t, out))
                return 0;
            if ((t->u.h.iflags & 1) != 0
                && (t->u.h.kind != TK_BRANCH || PTINL_COND_BRANCH(t)) && t->u.h.kind != TK_RETURN) {
                est += PtInlEstInstrCount(t);
                if (est > 10)
                    return 0;
            }
        }
        succ = b->n.succs;
        b->n.flags |= 1;
        if (succ == 0 || succ->next_succ != 0)
            break;
        b = (BLOCK*)succ->dst;
    }
    if (b != (BLOCK*)f->fg->g.last && PtInlFindInlineeTail(f, b, out) != 0 && PtInlFindRmdrEntry(f) != 0) {
        GREDGE* e;
        for (e = b->n.preds; e != 0; e = e->next_pred) {
            BLOCK* src = (BLOCK*)e->src;
            if (FbvTestBit(b->number, src->dom) && (src->n.flags & 1) == 0)
                return 0;
        }
        return 1;
    }
    return 0;
}

// 10bc3720 regs: f ecx?, t eax, flag ebx: nonzero when t makes the partial-inline shape impossible; *flag
// is set when a later step must be conservative
int __fastcall PtInlThwartedTup(FUNC* f, TUPLE* t, int* flag)
{
    SSR_FUNC* entry = f->entry;
    CGNODE* cg;
    unsigned intrin;

    switch (t->u.h.kind) {
    case TK_BRANCH:
        if (t->u.h.opcode == 0x2c7)
            return 1;
        break;
    case TK_CALL:
        if (PogoMasterFlag != 0)
            break;
        if ((entry->cg->wpa70 & 3) != 0 && InlIsNormalCall(t) != 0) {
            SSR_FUNC* callee = (SSR_FUNC*)GetCandidateEntry(t);
            CGNODE* ccg;
            if (entry == callee)
                return 1;
            cg = entry->cg;
            if (BottomOpt != 0 && cg != 0
                && (entry == cg->entry || (PogoMasterFlag == 1 && AT(entry, 0xac, void*) == (void*)cg->entry))
                && (cg->flags >> 10 & 1) != 0 && (ccg = callee->cg) != 0
                && (callee == ccg->entry || (PogoMasterFlag == 1 && AT(callee, 0xac, void*) == (void*)ccg->entry))
                && (ccg->flags >> 10 & 1) != 0 && PtInlCGCycle(cg, ccg, ccg) != 0)
                return 1;
        }
        *flag = 1;
        return 0;
    case TK_INTRINSIC:
        intrin = t->u.intrin.intrin;
        *flag |= ~(Intrin_attrs[intrin].flags >> 2) & 1;
        switch (intrin) {
        case 0xd8: case 0xdb: case 0x11e: case 0x14c:
            return 1;
        }
        break;
    case TK_SWITCH:
        return 1;
    case TK_EHINSTR:
        if (t->u.h.opcode == 0x2cf || t->u.h.opcode == 0x2df || t->u.h.opcode == 0x2db || t->u.h.opcode == 0x2dd)
            return 1;
        break;
    case TK_TUPLIST:
        if (t->u.h.opcode == 0x2ce)
            return 1;
        *flag = 1;
        return 0;
    }
    if (*flag == 0 && (t->u.h.iflags & 1) != 0 && t->u.instr.dst != 0) {
        TUPLE* d = t->u.instr.dst;
        while ((d->u.h.kind != TK_SYM
                || d->u.sym.u.sym->kind == SK_TMP || d->u.sym.u.sym->kind == SK_AUTO
                || d->u.sym.u.sym->kind == SK_PARAM || d->u.sym.u.sym->kind == SK_TA)
               && ((1 << (d->u.h.kind & 0x1f)) & 0x60) == 0) {
            d = d->u.h.next;
            if (d == 0)
                return 0;
        }
        *flag = 1;
    }
    return 0;
}

// 10bc39b0: is a (the function being partially inlined) reachable from b's callees through flagged edges
int __fastcall PtInlCGCycle(CGNODE* a, CGNODE* b, CGNODE* c)
{
    CGCALLEE* e;
    for (e = (CGCALLEE*)b->callees; e != 0; e = e->next) {
        CGNODE* n = e->node;
        if (n == a || ((n->flags & 0x400) != 0 && (e->flags & 2) != 0 && (n == c || PtInlCGCycle(a, n, c) != 0)))
            return 1;
    }
    return 0;
}

// 10bc3a10 regs: f ebx, b stack
int __fastcall PtInlFindInlineeTail(FUNC* f, BLOCK* b, int* flag)
{
    GRNODE* g;
    GREDGE* e;
    unsigned r;
    for (g = f->fg->g.first; g != 0; g = g->next)
        g->flags &= ~2u;
    r = 0;
    for (e = b->n.succs; e != 0; e = e->next_succ) {
        ARC* a = (ARC*)e;
        if (*(i64*)&a->f28 >= 10000000)
            r |= PtInlFindOneInlineeTail(f, (BLOCK*)e->dst, flag);
    }
    return r;
}

// 10bc3a70: walk the hot single-successor chain from blk; blocks that lead to the exit or to a selected block
// are selected too
int __fastcall PtInlFindOneInlineeTail(FUNC* f, BLOCK* blk, int* flag)
{
    unsigned est = 0;
    int thwarted = 0;
    BLOCK* cur = blk;
    BLOCK* exitBlk;
    unsigned curFlags;

    if (blk != 0) {
        while (cur->eh_depth < 1 && (cur->n.flags & 2) == 0) {
            TUPLE* t;
            GREDGE* succ;
            for (t = cur->first->u.h.next; t != cur->end; t = t->u.h.next) {
                if ((t->u.h.iflags & 1) != 0) {
                    if (PtInlThwartedTup(f, t, flag) != 0) {
                        thwarted = 1;
                        break;
                    }
                    if (t->u.h.kind != TK_RETURN && (t->u.h.kind != TK_BRANCH || PTINL_COND_BRANCH(t))) {
                        est += PtInlEstInstrCount(t);
                        if (est > 5) {
                            thwarted = 1;
                            break;
                        }
                    }
                }
            }
            succ = cur->n.succs;
            if (succ == 0 || succ->next_succ != 0 || thwarted)
                break;
            cur->n.flags |= 2;
            cur = (BLOCK*)succ->dst;
            if (cur == 0)
                break;
        }
    }
    exitBlk = (BLOCK*)f->fg->g.last;
    curFlags = cur->n.flags;
    while (blk != 0 && (blk->n.flags & 2) != 0) {
        if (cur == exitBlk || (curFlags & 1) != 0)
            blk->n.flags |= 1;
        blk->n.flags &= ~2u;
        if (blk->n.succs == 0)
            return 0;
        blk = (BLOCK*)blk->n.succs->dst;
    }
    return 0;
}

// 10bc3ba0 regs: t eax: rough instruction count of t (args are counted at the call)
unsigned int __fastcall PtInlEstInstrCount(TUPLE* t)
{
    static int argcount;
    int n = argcount;
    switch (t->u.h.kind) {
    case TK_CALL: {
        SSR* s;
        unsigned c;
        argcount = 0;
        s = TupGetCallFeSym(t);
        if (s == 0 || s->cls != 4 || (s->attr & 0x4000) == 0 || InlMightInlineEntry(s, 0) == 0)
            return n + 1;
        c = n + 1;
        if (c < 8)
            return 8;
        return c;
    }
    case TK_EHINSTR:
    case TK_PRAGMA:
        return 0;
    case TK_INTRINSIC:
        argcount = 0;
        return n + 1;
    default:
        if (t->u.h.opcode != OPARG && t->u.h.opcode != OPMBARG)
            return 1;
        argcount++;
        return 0;
    }
}

// 10bc3c60 regs: f eax: is there a selected block with an unselected successor (all arcs but the last, as c2 loops)
int __fastcall PtInlFindRmdrEntry(FUNC* f)
{
    GRNODE* g;
    for (g = f->fg->g.first; g != 0; g = g->next) {
        GREDGE* e;
        if ((g->flags & 1) == 0)
            continue;
        e = ((BLOCK*)g)->n.succs;
        if (e != 0 && e->next_succ != 0) {
            do {
                if ((e->dst->flags & 1) == 0)
                    return 1;
                e = e->next_succ;
            } while (e != 0);
        }
    }
    return 0;
}

// 10bc3ca0 regs: f stack
void __fastcall PtInlMarkInlinedCallees(FUNC* f)
{
    GRNODE* g;
    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* b = (BLOCK*)g;
        TUPLE* t;
        if ((g->flags & 1) == 0)
            continue;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.kind == TK_CALL && InlIsNormalCall(t) != 0) {
                TUPLE* tgt = t->u.instr.src;
                SSR* s;
                CGCALLEE* e;
                if (tgt->u.h.kind == TK_CODEADDR)
                    s = tgt->u.sym.u.ssr;
                else
                    s = tgt->u.sym.u.sym->base->ssr;
                for (e = (CGCALLEE*)f->entry->cg->callees; e != 0; e = e->next) {
                    if (e->node == ((SSR_FUNC*)s)->cg) {
                        e->flags |= 2;
                        break;
                    }
                }
            }
        }
    }
}

// 10bc3d30 regs: f stack: decides whether the callee of `call` stays a partial-inline candidate
void __fastcall PtInlProcessCallSite(FUNC* f, BLOCK* blk, TUPLE* call)
{
    TUPLE* tgt = call->u.instr.src;
    SSR_FUNC* callee;
    CGNODE* ccg;

    if (tgt->u.h.kind == TK_CODEADDR) {
        callee = (SSR_FUNC*)tgt->u.sym.u.ssr;
    } else {
        if (((1 << tgt->u.h.kind) & 0x1e) == 0)
            return;
        callee = (SSR_FUNC*)tgt->u.sym.u.sym->base->ssr;
        if (callee == 0)
            return;
        if ((callee->attr & 0x400) == 0)
            return;
    }
    if (callee != 0 && (callee->attr & 0x4000) != 0 && (ccg = callee->cg) != 0 && (ccg->flags & 0x400) != 0) {
        CGNODE* cg = f->entry->cg;
        if ((cg->wpa70 & 0x10) == 0 && InlCallTupleIsPtInlCandidate(call, f, (SSR*)callee, 0) != 0
            && ValidateInlineeSwitches((MODULE*)f->entry->module, (SSR*)callee) != 0
            && PtInlCGPathMixesSegments(ccg, cg) == 0 && PtInlCGPathMixesPrecision(cg, ccg) == 0) {
            unsigned char* wpa = (unsigned char*)&ccg->wpa70;
            if ((*wpa & 8) == 0 && blk->f17e != 0 && InlInvariantArgs(call) != 0) {
                *wpa |= 8;
                return;
            }
        } else {
            ccg->flags &= ~0x400u;
        }
    }
}

static int PtInlWcsEq(const unsigned char* a, const unsigned char* b)
{
    for (; *a == *b; a++, b++)
        if (*a == 0)
            return 1;
    return 0;
}

// 10bc3e30 regs: a eax, b stack: nonzero when inlining b into a would mix code segments
int __fastcall PtInlCGPathMixesSegments(CGNODE* a, CGNODE* b)
{
    void* sb;
    void* sa;
    if ((a->entry->flags50 & 0x2080) != 0)
        return 0;
    sb = AT(b, 0x60, void*);
    if (sb != (void*)-1) {
        sa = AT(a, 0x60, void*);
        if (sa != (void*)-1) {
            if (sb == 0)
                return 0;
            if (sa != 0 && PtInlWcsEq(AT(sb, 4, const unsigned char*), AT(sa, 4, const unsigned char*)))
                return 0;
        }
    }
    return 1;
}

// 10bc3e90 regs: a eax, b stack: floating point precision mixes (a's flags 0x20/0x40 vs b's pragstat 0x40000)
__declspec(noinline) int __fastcall PtInlCGPathMixesPrecision(CGNODE* a, CGNODE* b)
{
    unsigned char fl = AT(a, 0x70, u8) >> 5;
    if (((fl & 2) == 0 || (b->pragstat & 0x40000) != 0) && ((fl & 1) == 0 || (b->pragstat & 0x40000) == 0))
        return 0;
    return 1;
}

// 10bc3ec0 regs: f eax: estimate, per call site of a partial-inline candidate, the benefit of inlining its
// hot part and accumulate it in the callee's PTINLBU
void __fastcall PtInlComputeBenefit(FUNC* f)
{
    GRNODE* g;

    if (PogoFlag == 0) {
        BpComputeFlowgraphProbabilities(f);
        LgFindReachableGraph((FGRAPH*)f->fg);
        BpProcessLoop(f, f->loops);
        BpMarkReachedFrom(f, (BLOCK*)f->fg->g.first);
        propagate_freq((BLOCK*)f->fg->g.first, (BLOCK*)f->fg->g.first);
        LgFreeReachInfoGraph((FGRAPH*)f->fg);
    }
    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* blk = (BLOCK*)g;
        TUPLE* t;
        for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
            TUPLE* tgt;
            SSR_FUNC* callee;
            CGNODE* cg;
            if ((t->u.h.iflags & 1) == 0 || t->u.h.kind != TK_CALL)
                continue;
            tgt = t->u.instr.src;
            if (tgt->u.h.kind == TK_CODEADDR) {
                callee = (SSR_FUNC*)tgt->u.sym.u.ssr;
            } else {
                if (((1 << tgt->u.h.kind) & 0x1e) == 0)
                    continue;
                callee = (SSR_FUNC*)tgt->u.sym.u.sym->base->ssr;
                if (callee == 0 || (callee->attr & 0x400) == 0)
                    continue;
            }
            if (callee != 0 && (callee->attr & 0x4000) != 0 && BottomOpt != 0 && (cg = callee->cg) != 0
                && (callee == cg->entry || (PogoMasterFlag == 1 && AT(callee, 0xac, void*) == (void*)cg->entry))
                && (cg->flags >> 10 & 1) != 0) {
                INLSAVINGS* sav = InlBenefit(cg, t, f, 0);
                int nAddr = sav->nCodeAddr;       // counters of what the arguments still need
                int nLocal = sav->nDataAddr;
                int nConst = sav->nConst;
                int benefit = sav->b0;
                int work = sav->argCost;
                unsigned cost = (unsigned)CG_BU(cg)->cost;
                TUPLE* arg = t->u.instr.src->u.h.next;
                int idx = 0;
                SBVITER it;
                unsigned k;
                unsigned char constParam;
                int mult;
                i64 total, diff;

                for (k = SbvNextEx(CG_BU(cg)->params, &it); k != (unsigned)-1; k = SbvNextEx(0, &it)) {
                    if (WpaWpaParamIsConst(k, (SSR*)callee, &constParam) == 0) {
                        TUPLE* def;
                        while (idx != (int)k) {
                            arg = arg->u.h.next;
                            idx++;
                            if (arg == 0)
                                goto done;
                            if (((1 << arg->u.h.kind) & 6) == 0 || arg->u.sym.u.sym->def == 0
                                || (arg->u.sym.u.sym->def->u.h.opcode != OPARG
                                    && arg->u.sym.u.sym->def->u.h.opcode != OPMBARG))
                                break;
                        }
                        if (arg == 0 || ((1 << arg->u.h.kind) & 6) == 0
                            || (def = arg->u.sym.u.sym->def) == 0
                            || (def->u.h.opcode != OPARG && def->u.h.opcode != OPMBARG))
                            break;
                        switch (def->u.instr.src->u.h.kind) {
                        case TK_DATAADDR:
                            nLocal--;
                            benefit += CG_BU(cg)->weights[k];
                            work += PtInlParamCost - InlWeightArgConst;
                            break;
                        case TK_CODEADDR:
                            nAddr--;
                            benefit += CG_BU(cg)->weights[k];
                            work += PtInlParamCost - InlWeightArgConst;
                            break;
                        case TK_ICONST:
                        case TK_8:
                        case TK_FCONST:
                            nConst--;
                            benefit += CG_BU(cg)->weights[k];
                            work += PtInlParamCost - InlWeightArgConst;
                            break;
                        }
                    } else {
                        cost -= PtInlParamCost;
                    }
                }
done:
                mult = cg->fae;
                if (mult == 0)
                    mult = 1;
                benefit = InlWeightLocalAddr * nAddr + InlWeightAddr * nLocal + benefit + sav->nPure * mult * InlWeightLoop
                          + sav->b3 * InlWeightCall + sav->ncmp * InlWeightCompare + InlWeightConst * nConst + work;
                total = (i64)benefit + (((i64)50000000 - CG_BU(cg)->count) * 20) / 100000000;
                diff = total - (i64)(int)cost;
                if (diff > 0 && AT(callee, 0x90, int) > 0x28)
                    diff = diff / (AT(callee, 0x90, int) - 0x28);
                CG_BU(cg)->benefit += blk->count * diff;
            }
        }
    }
}

// 10bc4370 regs: f eax, call stack: cut the entry part of f into the inlinee (first draft: returns nothing, as c2)
void __fastcall PtInlGetInlinee(FUNC* f, TUPLE* call)
{
    SSR_FUNC* entry = f->entry;
    BLOCKLIST* list;
    unsigned long mask;
    u32 savedFlags;
    FUNC* savedFunction;
    int hadGotos;
    GRNODE* g;

    if (CG_SHAPE(entry->cg)->head != 0 || PogoFlag != 0) {
        list = 0;
        mask = 0;
        savedFlags = entry->flags50;
        savedFunction = Function;
        entry->flags50 = savedFlags & ~4u;
        WpaGenConstParamInfoUse(f);
        entry->flags50 = savedFlags;
        hadGotos = PtInlRemoveExitGotos(f);
        FgBuildFlowGraphMinimal(f);
        FgRemoveDuplicateArcs(f);
        FgNumberBlocksHelper(f->fg, (SSR*)entry, 1);
        LgFindReachableGraph((FGRAPH*)f->fg);
        for (g = f->fg->g.first; g != 0; g = g->next)
            g->flags &= ~1u;
        for (g = f->fg->g.first; g != 0; g = g->next)
            g->flags &= ~2u;
        if (PogoFlag == 2) {
            PogoInlineDecodeAllEntries(f, &list, &mask);
            for (g = f->fg->g.first; g != 0; g = g->next)
                if (FbvTestBit(((BLOCK*)f->fg->g.first)->number, ((BLOCK*)g)->reach))
                    g->flags |= 1;
        } else {
            PtInlEncodeDecodeShape(f, &list, &mask);
            PtInlDoInlineeClosure(f, (BLOCK*)f->fg->g.first);
        }
        PtInlDoRemainderClosure(f, list);
        PtInlFinishInlinee(f, list, mask, call);
        LgFreeReachInfoGraph((FGRAPH*)f->fg);
        FgFreeExistingGraph(f);
        if (hadGotos)
            PtInlReplaceExitGotos(f);
        Function = savedFunction;
    }
}

// 10bc4500 regs: f eax: cut the remainder (everything after the inlinee) out of f
__forceinline static unsigned char PtInlFbvTestBitInl(unsigned n, FBV* v)
{
    return (v->bits[n >> 6] & BIT_masks[n & 63]) != 0;
}
void __fastcall PtInlGetRemainder(FUNC* f)
{
    SSR_FUNC* entry = f->entry;
    BLOCKLIST* list = 0;
    unsigned long mask = 0;
    int hadGotos = 0;
    GRNODE* g;

    FgBuildFlowGraphMinimal(f);
    InlCollectInfo(f);
    if (CG_SHAPE(entry->cg)->head != 0 || PogoFlag != 0) {
        hadGotos = PtInlRemoveExitGotos(f);
        if (hadGotos != 0)
            FgBuildFlowGraphMinimal(f);
        FgRemoveDuplicateArcs(f);
        FgNumberBlocksHelper(f->fg, (SSR*)entry, 1);
        LgFindReachableGraph((FGRAPH*)f->fg);
        for (g = f->fg->g.first; g != 0; g = g->next)
            g->flags &= ~1u;
        for (g = f->fg->g.first; g != 0; g = g->next)
            g->flags &= ~2u;
        if (PogoFlag == 2) {
            PogoInlineDecodeAllEntries(f, &list, &mask);
            for (g = f->fg->g.first; g != 0; g = g->next)
                if (PtInlFbvTestBitInl(((BLOCK*)f->fg->g.first)->number, ((BLOCK*)g)->reach))
                    g->flags |= 1;
        } else {
            PtInlEncodeDecodeShape(f, &list, &mask);
            PtInlDoInlineeClosure(f, (BLOCK*)f->fg->g.first);
        }
        PtInlDoRemainderClosure(f, list);
        PtInlFinishRemainder(f, list, mask);
        LgFreeReachInfoGraph((FGRAPH*)f->fg);
        if (hadGotos != 0)
            PtInlReplaceExitGotos(f);
        if ((entry->flags & 0x80) == 0) {
            CGNODE* cg;
            if (hadGotos != 0)
                FgBuildFlowGraphMinimal(f);
            if (MscCheckNoReturnBlock((BLOCK*)f->fg->g.last) != 0 && BottomOpt != 0
                && (cg = entry->cg) != 0
                && (entry == cg->entry || (PogoMasterFlag == 1 && AT(entry, 0xac, void*) == (void*)cg->entry)))
                cg->wpa70 |= 0x10;
        }
        FgFreeExistingGraph(f);
    }
}

// 10bc46c0 regs: f ecx: mark (flag 1) the blocks reachable from blk that belong to the inlinee, following
// fall-through-like gotos to 'G' labels into the next block
void __fastcall PtInlDoInlineeClosure(FUNC* f, BLOCK* blk)
{
    if (blk == 0)
        return;
    if (blk == 0)
        return;
again:
    if ((blk->n.flags & 1) != 0 || ((blk->n.flags & 2) != 0 && blk != (BLOCK*)f->fg->g.first->next))
        return;
    {
        GREDGE* e;
        TUPLE* last;
        blk->n.flags |= 1;
        for (e = blk->n.succs; e != 0; e = e->next_succ)
            PtInlDoInlineeClosure(f, (BLOCK*)e->dst);
        last = blk->end->u.ins.prev;
        if (FromInlining == 0)
            return;
        if ((Function->flags & 0x800000) != 0)
            return;
        if (last->u.h.kind != TK_BRANCH || PTINL_COND_BRANCH(last))
            return;
        if (last->u.instr.src->u.h.kind != TK_CODEADDR)
            return;
        if (last->u.instr.src->u.sym.u.ssr->subcls != 'G')
            return;
        blk = (BLOCK*)blk->n.next;
        if (blk != 0)
            goto again;
    }
}

// 10bc47a0 regs: f stack, blk stack: put a duplicate of blk (wrapped in OPINLINE markers 0x309/0x30a) in front of it
void __fastcall PtInlDupInlineeBlock(FUNC* f, BLOCK* blk)
{
    TUPLE* nb;
    TUPLE* oldFirst;
    BLOCK* dup;
    TUPLE* last;
    TUPLE* start;
    TUPLE* copy = 0;
    GREDGE* e;

    nb = TupMakeBlock();
    TupInsertBefore(blk->first, nb);
    nb->u.ins.line = 0;
    oldFirst = blk->first;
    dup = (BLOCK*)GrInsertNode(&f->fg->g, (GRNODE*)blk);
    dup->number = -1;
    dup->eh_depth = -1;
    dup->first = nb;
    dup->end = oldFirst;
    dup->f17e = 0;
    nb->u.blk.i.x20.bb = dup;
    if (dup->n.prev != 0)
        ((BLOCK*)dup->n.prev)->end = nb;

    last = blk->end->u.ins.prev;
    last->u.h.next = 0;
    start = blk->first->u.h.next;
    if (start->u.h.kind == TK_LABEL)
        start = start->u.h.next;
    if (start != 0) {
        TUPLE* m1;
        TUPLE* m2;
        TUPLE* p;
        TUPLE* prevP = 0;
        TUPLE* tail;
        TUPLE* ins;
        TUPLE* x;

        copy = TupCopyUniqueList(start);
        // start marker after the leading pragmas
        m1 = TupAlloc(TK_PRAGMA);
        m1->u.h.opcode = 0x309;
        m1->u.ins.line = 0;
        for (p = copy; p != 0 && p->u.h.kind == TK_PRAGMA; p = p->u.h.next)
            prevP = p;
        if (prevP == 0) {
            m1->u.h.next = copy;
            copy->u.ins.prev = m1;
            copy = m1;
        } else {
            TupInsertAfter(prevP, m1);
        }
        // end marker before the trailing pragmas / branches
        m2 = TupAlloc(TK_PRAGMA);
        m2->u.h.opcode = 0x30a;
        m2->u.ins.line = 0;
        for (tail = copy; tail->u.h.next != 0; tail = tail->u.h.next)
            ;
        ins = 0;
        for (x = tail; x != 0 && (x->u.h.kind == TK_PRAGMA || x->u.h.kind == TK_BRANCH); x = x->u.ins.prev) {
            ins = x;
            if (x == m1)
                break;
        }
        if (ins == m1) {
            TupInsertAfter(ins, m2);
        } else if (ins == 0) {
            TupInsertListAfter(tail, m2);
        } else {
            TupInsertBefore(ins, m2);
        }
        // splice the copy between the new block marker and the original first tuple
        {
            TUPLE* after = dup->first->u.h.next;
            TUPLE* ct = copy;
            dup->first->u.h.next = copy;
            copy->u.ins.prev = dup->first;
            if (after != 0) {
                while (ct->u.h.next != 0)
                    ct = ct->u.h.next;
                ct->u.h.next = after;
                after->u.ins.prev = ct;
            }
        }
    }
    blk->end->u.ins.prev->u.h.next = blk->end;
    dup->n.flags |= 2;
    blk->n.flags &= ~2u;
    if (FromInlining == 0) {
        TUPLE* t;
        TUPLE* end = blk->end;
        PtInlDeleteBlockStartEnd(blk);
        t = blk->first->u.h.next;
        while (t != end) {
            TUPLE* next = t->u.h.next;
            if (t->u.h.opcode == 0x2dc) {           // OPPOPSTATE
                TupUnlink(t);
                TupFree(t);
                t = next;
                continue;
            }
            if (t->u.h.opcode == 0x2dd) {           // OPDTORACTION .. OPDTOREND (0x2de): drop the whole run
                TUPLE* m = t;
                do {
                    t = m->u.h.next;
                    TupUnlink(m);
                    TupFree(m);
                    if (t == 0)
                        break;
                    m = t;
                } while (t->u.h.opcode != 0x2de);
                next = t->u.h.next;
                TupUnlink(t);
                TupFree(t);
            }
            t = next;
        }
    } else {
        PtInlDeleteBlockStartEnd(blk);
    }
    for (e = blk->n.succs; e != 0; e = e->next_succ)
        FgAddArc(f, dup, (BLOCK*)e->dst);
}

// 10bc4a80 regs: f stack, blk stack: repair fall-through around the duplicate made by PtInlDupInlineeBlock
void __fastcall PtInlFixDupBlockFlow(FUNC* f, BLOCK* blk)
{
    BLOCK* prev = (BLOCK*)blk->n.prev;
    GREDGE* e;
    GRNODE* g;
    BLOCK* r;

    if ((((BLOCK*)prev->n.prev)->n.flags & 1) != 0) {
        BLOCK* pp = (BLOCK*)prev->n.prev;
        for (e = pp->n.succs; e != 0; e = e->next_succ) {
            if (e->dst == (GRNODE*)blk) {
                r = FgBreakFallThrough(pp, blk, pp->end, f);
                if (r != 0)
                    r->n.flags |= 1;
                break;
            }
        }
    }
    for (g = blk->n.next; g != 0; g = g->next) {
        if (((BLOCK*)g)->number != -1) {
            for (e = blk->n.succs; e != 0; e = e->next_succ) {
                if (e->dst == g) {
                    r = FgBreakFallThrough(prev, (BLOCK*)g, prev->end, f);
                    if (r != 0) {
                        r->n.flags |= 2;
                        PtInlRedirectDeadCondBranches(prev, r, (BLOCK*)g);
                    }
                    goto redirect;
                }
            }
            goto redirect;
        }
    }
redirect:
    for (e = blk->n.preds; e != 0; ) {
        ARC* a = (ARC*)e;
        e = e->next_pred;
        if ((a->e.src->flags & 2) != 0)
            PtInlRedirect(f, a, blk);
    }
}

// 10bc4b50 regs: b eax: remove the OPBLKSTART/OPBLKEND markers of a block
void __fastcall PtInlDeleteBlockStartEnd(BLOCK* b)
{
    TUPLE* end = b->end;
    TUPLE* t = b->first->u.h.next;
    while (t != end) {
        TUPLE* next = t->u.h.next;
        if (t->u.h.opcode == 0x2fa || t->u.h.opcode == 0x2fb) {
            t->u.ins.prev->u.h.next = next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
        }
        t = next;
    }
}

// 10bc4ba0 regs: f stack, list stack: close the selected set over everything the entries reach, duplicating the
// blocks that are shared with the inlinee
void __fastcall PtInlDoRemainderClosure(FUNC* f, BLOCKLIST* list)
{
    BLOCK* b;
    BLOCKLIST* dups = 0;
    BLOCKLIST* d;

    ((BLOCK*)f->fg->g.last)->n.flags |= 2;
    for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
        unsigned fl = b->n.flags;
        BLOCKLIST* l;
        if ((fl & 2) != 0 || list == 0)
            continue;
        for (l = list; l != 0; l = l->next) {
            if (PtInlFbvTestInl(l->block->number, (FBV*)b->reach)) {
                TUPLE* last;
                b->n.flags = fl | 2;
                if (PogoFlag == 0 && b->n.succs != 0 && (fl & 1) != 0) {
                    d = (BLOCKLIST*)getmem(7, sizeof(BLOCKLIST));
                    d->block = b;
                    d->next = dups;
                    dups = d;
                }
                last = b->end->u.ins.prev;
                if (FromInlining == 0 && (f->flags & 0x800000) == 0 && last->u.h.kind == TK_BRANCH
                    && !PTINL_COND_BRANCH(last) && last->u.instr.src->u.h.kind == TK_CODEADDR
                    && last->u.instr.src->u.sym.u.ssr->subcls == 'G' && b->n.next != 0)
                    b->n.next->flags |= 2;
                break;
            }
        }
    }
    if (dups != 0) {
        GRNODE* g;
        int n;
        LgFreeReachInfoGraph((FGRAPH*)f->fg);
        for (d = dups; d != 0; d = d->next)
            PtInlDupInlineeBlock(f, d->block);
        for (d = dups; d != 0; d = d->next)
            PtInlFixDupBlockFlow(f, d->block);
        n = 0;
        for (g = f->fg->g.first; g != 0; g = g->next)
            ((BLOCK*)g)->number = n++;
        if (n < 0x7fffffff) {
            FgBlockCount = n;
            LgFindReachableGraph((FGRAPH*)f->fg);
            return;
        }
        MultiByteToWideChar(0xfde9, 0, f->entry->name, -1, Tmp_wbufname, 0x1020);
        fatal(0x35, Tmp_wbufname);
    }
}

// the first label of a block (made if the block starts with none): the target of a goto into it
static TUPLE* PtInlBlockLabel(BLOCK* b)
{
    TUPLE* first = b->first;
    TUPLE* t = first;
    if ((first->u.h.iflags & 1) != 0)
        t = first->u.h.next;
    while (t->u.h.kind == TK_BLOCK)
        t = t->u.h.next;
    if (t->u.h.kind != TK_LABEL) {
        t = TupMakeLabel(newlabel());
        TupInsertAfter(first, t);
    }
    return t;
}

// the argument leaf of a call made from the remainder: tmp = src (OPARG)
static TUPLE* PtInlMakeArg(TUPLE* newcall, TY ty, TUPLE* src)
{
    TUPLE* tmp = TupMakeTmpReg(ty);
    TUPLE* asg = TupMakeUnary(OPARG, ty, tmp, src, TupInsertBefore, newcall);
    tmp->u.reg.sym->def = asg;
    asg->u.instr.dst->u.reg.sym->fl7 |= 0x20;
    return tmp;
}

// 10bc4da0 regs: f stack, list stack, mask stack, call stack: replace the body of f by the inlinee (entry part
// only), with a call of the remainder at every exit of the shape
__declspec(noinline) void __fastcall PtInlFinishInlinee(FUNC* f, BLOCKLIST* list, unsigned long mask, TUPLE* call)
{
    SBV* a;
    SBV* b;
    CGNODE* cg;
    BLOCKLIST* e;
    BLOCKLIST* decoded = 0;
    GRNODE* g;
    int idx;
    TUPLE* pending;
    BLOCK* last;
    BLOCK* blk;

    if (PogoFlag == 0)
        PtInlCodeMotion(f, &list, &mask);
    a = SbvCreateInl(8);
    b = SbvCreateInl(8);
    cg = f->entry->cg;
    if (BottomOpt != 0 && cg != 0
        && (f->entry == cg->entry || (PogoMasterFlag == 1 && AT(f->entry, 0xac, void*) == (void*)cg->entry))
        && (cg->flags >> 10 & 1) != 0) {
        PtInlFindRemainderParams(f, list, a, b);
    } else {
        TUPLE* entryT;
        TUPLE* fm;
        if (f->retSym != 0)
            SbvSetBit(((SSR*)f->retSym)->sym->key, a);
        for (entryT = ((BLOCK*)f->fg->g.first)->first->u.h.next; entryT != 0 && entryT->u.h.kind != TK_ENTRY;
             entryT = entryT->u.h.next)
            ;
        for (fm = (TUPLE*)entryT->u.ins.x24.formals; fm != 0; fm = fm->u.h.next)
            SbvSetBit(fm->u.sym.u.sym->key, a);
    }
    if (PogoFlag == 2) {
        unsigned long cnt;
        LgFreeReachInfoGraph((FGRAPH*)f->fg);
        for (g = f->fg->g.first; g != 0; g = g->next)
            g->flags &= ~1u;
        for (g = f->fg->g.first; g != 0; g = g->next)
            g->flags &= ~2u;
        FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
        LgFindReachableGraph((FGRAPH*)f->fg);
        cnt = 0;
        PogoInlineDecodeInlineeShape(f, (void*)call->u.ins.x20.pogo, &decoded, &cnt);
    }
    idx = 0;
    {
        BLOCKLIST* dec = decoded;
        for (e = list; e != 0; e = e->next) {
            int gen = 1;
            if (PogoFlag == 2) {
                gen = 0;
                if (dec == 0)
                    break;
                if (e->block == dec->block) {
                    e->f08 = dec->f08;
                    dec = dec->next;
                    gen = 1;
                } else {
                    BLOCKLIST* p;
                    for (p = dec; p->next != 0; p = p->next) {
                        if (e->block == p->next->block) {
                            e->f08 = p->next->f08;
                            p->next = p->next->next;
                            gen = 1;
                            break;
                        }
                    }
                }
            }
            if (gen) {
                BLOCK* nb = PtInlNewEntryBlock(f, e);
                nb->n.flags |= 1;
                PtInlGenCall(f, nb, call, a, b, e->f08, mask, idx);
            }
            idx++;
        }
    }
    if (FromInlining != 0)
        f->flags &= 0xffdbffff;
    f->flags &= 0x1fffeccf;
    f->flags2 &= 0xfffeffb6;
    last = (BLOCK*)f->fg->g.last;
    pending = 0;
    for (blk = (BLOCK*)f->fg->g.first->next; blk != last; ) {
        BLOCK* next = (BLOCK*)blk->n.next;
        if ((blk->n.flags & 1) == 0) {
            PtInlDeleteBlock(f, blk, &pending, 0);
        } else {
            PtInlKeepBlock(f, blk, pending, a, b);
            pending = 0;
        }
        blk = next;
    }
    SbvFreeHInl(a);
    SbvFreeHInl(b);
}

// 10bc5180 regs: f stack, list stack, mask stack: replace the body of f by the remainder; the entry arcs are
// reached through a switch on the entry number the caller passes
void __fastcall PtInlFinishRemainder(FUNC* f, BLOCKLIST* list, unsigned long mask)
{
    TUPLE* entryT;
    TUPLE* fl;
    SBV* a;
    SBV* b;
    SBV* c;
    TUPLE* sel;
    TUPLE* where;
    GRNODE* g;
    TUPLE* pending;
    BLOCK* last;
    BLOCK* blk;
    EHFLAG* ef;

    for (entryT = ((BLOCK*)f->fg->g.first)->first->u.h.next; entryT != 0 && entryT->u.h.kind != TK_ENTRY;
         entryT = entryT->u.h.next)
        ;
    for (ef = EH_FlagsRoot; ef != 0; ef = ef->next) {
        TUPLE* t;
        for (t = entryT->u.h.next; t != 0; t = t->u.h.next) {
            if ((t->u.h.iflags & 1) != 0 && TupFindDstSym(t, ef->sym) != 0) {
                TupUnlink(t);
                TupFree(t);
                break;
            }
        }
    }
    if (PogoFlag == 0)
        PtInlCodeMotion(f, &list, &mask);
    a = SbvCreateInl(8);
    b = SbvCreateInl(8);
    PtInlFindRemainderParams(f, list, a, b);
    c = SbvCreateInl(8);
    sel = PtInlUpdateEntryParamList(f, entryT, a, b, c, mask);
    SbvFreeInl(a);
    if (FromInlining != 0)
        f->flags &= 0xffdbffff;
    f->flags &= 0x1fffeccf;
    f->flags2 &= 0xfffeffb6;
    last = (BLOCK*)f->fg->g.last;
    pending = 0;
    for (blk = (BLOCK*)f->fg->g.first->next; blk != last; ) {
        BLOCK* next = (BLOCK*)blk->n.next;
        if ((blk->n.flags & 2) == 0) {
            PtInlDeleteBlock(f, blk, &pending, 1);
        } else {
            PtInlKeepBlock(f, blk, pending, b, c);
            pending = 0;
        }
        blk = next;
    }
    SbvFreeInl(b);
    SbvFreeInl(c);
    // the flag variables of EH regions start cleared
    where = entryT;
    for (ef = EH_FlagsRoot; ef != 0; ef = ef->next) {
        TUPLE* zero = TupMakeIntConst(0x1004, 0);
        TUPLE* dst = TupMakeSym(OPLOCAL, 0x1004, ef->sym);
        where = TupMakeUnary(OPASSIGN, 0x1004, dst, zero, TupInsertAfter, where);
        where->u.ins.line = 0;
        where->u.instr.dst->u.leaf.lflags2 |= 8;
    }
    EH_FlagInits = where;

    if (mask > 1) {
        if (PogoFlag != 2) {
            CASENODE* head = 0;
            CASENODE* prev = 0;
            int n = 0;
            BLOCKLIST* e;
            SYM* tmp;
            TUPLE* leaf;
            for (e = list; e != 0; e = e->next, n++) {
                CASENODE* cn = (CASENODE*)getmem(7, sizeof(CASENODE));
                cn->prev = prev;
                if (prev != 0)
                    prev->next = cn;
                else
                    head = cn;
                cn->lo = cn->hi = n;
                cn->label = PtInlBlockLabel(e->block);
                cn->next = 0;
                prev = cn;
            }
            tmp = SymMakeTmpReg(0x1004);
            leaf = TupMakeSym(OPLOCAL, 0x1004, tmp);
            TupMakeUnary(OPASSIGN, 0x1004, sel, leaf, TupInsertBefore, ((BLOCK*)f->fg->g.first)->end);
            SwGenSwitch(head, sel);
            return;
        } else {
            // profile path: a chain of compares of the entry number, each branch carrying the entry's count
            i64* cnt = AT(PogoCurCallSite, 0x1c, i64*);
            i64 remaining = (cnt[0] != -1) ? cnt[0] : 0;
            BLOCKLIST* e;
            TUPLE* after = ((BLOCK*)f->fg->g.first)->end->u.ins.prev;
            int n = 0;
            PogoFlag = 2;
            for (e = list; e != 0; e = e->next, n++) {
                i64 cnt_e = e->f08;
                PogoFlag = 2;
                if (e->next == 0) {
                    TUPLE* lab = PtInlBlockLabel(e->block);
                    TUPLE* br = TupMakeBranch(OPGOTO, 0, TupMakeCodeAddr(OPINTERNAL, (SSR*)lab->u.ins.x24.label), 0, 0,
                                              TupInsertAfter, after);
                    br->u.ins.line = (u16)LineOffset;
                    after = br;
                } else {
                    TUPLE* nconst = TupMakeIntConst(0x1004, n);
                    TUPLE* cmp = TupMakeTmpCompare(OPCMP, 0x1004, sel, nconst, TupInsertAfter, after);
                    TUPLE* lab = PtInlBlockLabel(e->block);
                    TUPLE* br = TupMakeBranch(OPBRANCH, CC_EQ, TupMakeCodeAddr(OPINTERNAL, (SSR*)lab->u.ins.x24.label),
                                              cmp->u.instr.dst, cmp, TupInsertAfter, cmp);
                    char* rec = (char*)getmem(0, 0x50);
                    AT(rec, 0, void*) = PogoCurCallSite;
                    AT(rec, 4, int) = 0x13;
                    br->u.ins.x20.pogo = rec;
                    AT(rec, 0x10, int) = 3;
                    AT(rec, 0x15, u8) = (u8)(br->u.h.kind == TK_BRANCH ? (br->u.h.type & 0xf) : 0);
                    AT(rec, 0x20, i64) = cnt_e;
                    AT(rec, 0x16, u16) |= 0x10;
                    remaining -= cnt_e;
                    AT(rec, 0x28, i64) = remaining;
                    after = br;
                }
            }
            return;
        }
    } else {
        TUPLE* lab = PtInlBlockLabel(list->block);
        TUPLE* br = TupMakeBranch(OPGOTO, 0, TupMakeCodeAddr(OPINTERNAL, (SSR*)lab->u.ins.x24.label), 0, 0,
                                  TupInsertBefore, ((BLOCK*)f->fg->g.first)->end);
        br->u.ins.line = (u16)LineOffset;
    }
}

// 10bc5ea0 regs: pogoCount eax, call ecx: in the entry block nb, call the remainder (a copy of `call` made
// from the inlinee), passing the formals still needed, address-taken locals as addresses, the entry number
__forceinline static SYM* PtInlSymKeyToSymL(u32 key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}
void __fastcall PtInlGenCall(FUNC* f, BLOCK* nb, TUPLE* call, SBV* a, SBV* b, unsigned long pogoCount,
                             unsigned long mask, int idx)
{
    TUPLE* nc;
    SBV* need;
    TUPLE* entryT;
    TUPLE* fm;
    unsigned k;
    SBVITER it;
    CGNODE* cg;
    TUPLE* sorted = 0;
    int flag;
    BLOCK* last;

    if (PogoFlag == 2 && (int)pogoCount != -1) {
        TUPLE* probe = TupMakeProbe(0xc);
        AT(probe->u.ins.x20.probe, 0x18, i64) = (i64)(int)pogoCount;
        TupInsertBefore(nb->end, probe);
    }
    nc = TupMakeCall(call->u.h.opcode, call->u.h.type, 0, call->u.instr.src, call->u.call.callflags, TupInsertBefore,
                     nb->end);
    if (PogoFlag != 0) {
        char* rec = (char*)getmem(0, 0x50);
        AT(rec, 0, void*) = PogoCurCallSite;
        AT(rec, 4, int) = 0x12;
        nc->u.ins.x20.pogo = rec;
        AT(rec, 0x4a, u8) |= 0x10;
        AT(rec, 0x49, u8) = (AT(rec, 0x49, u8) & 0xfe) | 0x20;
        AT(rec, 0x40, i64) = (i64)(int)pogoCount;
    }
    nc->u.call.f30 |= 1;
    if (call->u.instr.dst != 0) {
        TUPLE* d = call->u.instr.dst;
        TUPLE* leaf;
        TY ty = d->u.h.type;
        if (((1 << (d->u.h.kind & 0x1f)) & 6) == 0 || d->u.sym.u.sym->def == 0) {
            SYM* s = SymMakeTmpReg(ty);
            leaf = TupMakeSym(OPLOCAL, ty, s);
            TupAppendDst(nc, leaf);
        } else {
            leaf = TupMakeTmpReg(ty);
            TupAppendDst(nc, leaf);
            leaf->u.reg.sym->def = nc;
        }
        TupMakeReturn(OPRET, ty, 0, leaf, TupInsertAfter, nc);
    }
    need = PtInlSbvDup(a);
    if (f->retSym != 0) {
        SSR* rs = (SSR*)f->retSym;
        if (SbvTestBitInl(need, rs->sym->key)) {
            SYM* s = SymMakeUserVar(rs);
            TUPLE* leaf = TupMakeSym(SymExtractOpcode[s->kind], s->ty, s);
            TUPLE* asg = TupMakeTmpUnary(OPARG, s->ty, leaf, TupInsertBefore, nc);
            asg->u.instr.dst->u.reg.sym->fl7 |= 0x20;
            TupAppendSrc(nc, asg->u.instr.dst);
            SbvClrBitInl(need, rs->sym->key);
        }
    }
    for (entryT = ((BLOCK*)f->fg->g.first)->first->u.h.next; entryT != 0 && entryT->u.h.kind != TK_ENTRY;
         entryT = entryT->u.h.next)
        ;
    for (fm = (TUPLE*)entryT->u.ins.x24.formals; fm != 0; fm = fm->u.h.next) {
        SYM* s = fm->u.sym.u.sym;
        TUPLE* arg;
        if (!SbvTestAndClrBit(s->key, need))
            continue;
        if (SbvTestBitInl(b, s->key)) {
            TUPLE* addr = TupMakeDataAddr(SymAddressOpcode[s->kind], s);
            addr->u.h.type = TyPtrType;
            arg = PtInlMakeArg(nc, TyPtrType, addr);
        } else if (mask < 2 || PtInlArgNeededAtEntry(nb, s) != 0) {
            TUPLE* tmp = TupMakeTmpReg(fm->u.h.type);
            TUPLE* asg = TupMakeUnary(OPARG, fm->u.h.type, tmp, fm, TupInsertBefore, nc);
            tmp->u.reg.sym->def = asg;
            asg->u.instr.dst->u.reg.sym->fl7 ^= (s->fl7 ^ asg->u.instr.dst->u.reg.sym->fl7) & 0x20;
            arg = tmp;
        } else if (TY_CLASS(fm->u.h.type) == 5) {
            TUPLE* c = TupMakeFloatConst(fm->u.h.type, (const u32*)&Flzero);
            arg = TupMakeTmpUnary(OPARG, fm->u.h.type, c, TupInsertBefore, nc)->u.instr.dst;
        } else {
            TUPLE* c = TupMakeIntConst(fm->u.h.type, 0);
            arg = TupMakeTmpUnary(OPARG, fm->u.h.type, c, TupInsertBefore, nc)->u.instr.dst;
        }
        TupAppendSrc(nc, arg);
    }
    cg = f->entry->cg;
    if (BottomOpt != 0 && cg != 0
        && (f->entry == cg->entry || (PogoMasterFlag == 1 && AT(f->entry, 0xac, void*) == (void*)cg->entry))
        && (cg->flags >> 10 & 1) != 0) {
        if (mask > 1) {
            TUPLE* c = TupMakeIntConst(0x1004, idx);
            TUPLE* tmp = TupMakeTmpReg(0x1004);
            TUPLE* asg = TupMakeUnary(OPARG, 0x1004, tmp, c, TupInsertBefore, nc);
            tmp->u.reg.sym->def = asg;
            TupAppendSrc(nc, tmp);
        }
        // the remaining needed variables, ordered by (symbol key, offset)
        for (k = SbvNextEx(need, &it); k != (unsigned)-1; k = PtInlSbvNextExInl(&it)) {
            SYM* s = PtInlSymKeyToSymL(k);
            TUPLE* leaf;
            TUPLE* p;
            TUPLE* pp;
            if (SbvTestBitInl(b, k)) {
                SYM* m;
                leaf = TupMakeDataAddr(SymAddressOpcode[s->kind], s);
                leaf->u.h.type = TyPtrType;
                if (s->base->equivNext == 0) {
                    s->fl5 |= 2;
                } else {
                    for (m = s->base; m != 0; m = m->equivNext)
                        m->fl5 |= 2;
                }
            } else {
                leaf = TupMakeSym(SymExtractOpcode[s->kind], s->ty, s);
            }
            pp = 0;
            for (p = sorted; p != 0; pp = p, p = p->u.h.next) {
                SYM* ps = p->u.sym.u.sym;
                if (!(((SSR*)ps->base->ssr)->key <= ((SSR*)s->base->ssr)->key
                      && (s->base != ps->base || !(s->offset - s->base->offset < ps->offset - ps->base->offset))))
                    continue;
            }
            // insertion sort as c2 does (key of the base's SSR, then offset in the base)
            for (pp = 0, p = sorted; p != 0; pp = p, p = p->u.h.next) {
                SYM* ps = p->u.sym.u.sym;
                if (((SSR*)s->base->ssr)->key < ((SSR*)ps->base->ssr)->key
                    || (s->base == ps->base && s->offset - s->base->offset < ps->offset - ps->base->offset))
                    break;
            }
            leaf->u.h.next = p;
            if (pp == 0)
                sorted = leaf;
            else
                pp->u.h.next = leaf;
        }
        while (sorted != 0) {
            TUPLE* leaf = sorted;
            SYM* s = leaf->u.sym.u.sym;
            TY ty = leaf->u.h.type;
            TUPLE* arg;
            sorted = leaf->u.h.next;
            leaf->u.h.next = 0;
            if (SbvTestBitInl(b, s->key) || PtInlArgNeededAtEntry(nb, s) != 0) {
                SYM* t = SymMakeTmpReg(ty);
                TUPLE* tmp = TupMakeReg(OPREG, ty, t, t);
                TUPLE* asg = TupMakeUnary(OPARG, ty, tmp, leaf, TupInsertBefore, nc);
                tmp->u.reg.sym->def = asg;
                if ((leaf->u.h.kind == TK_SYM && (s->fl7 & 0x20) != 0) || ((1 << (leaf->u.h.kind & 0x1f)) & 0x18) != 0)
                    asg->u.instr.dst->u.reg.sym->fl7 |= 0x20;
                arg = tmp;
            } else if (TY_CLASS(ty) == 5) {
                arg = TupMakeTmpUnary(OPARG, ty, TupMakeFloatConst(ty, (const u32*)&Flzero), TupInsertBefore, nc)->u.instr.dst;
            } else {
                arg = TupMakeTmpUnary(OPARG, ty, TupMakeIntConst(ty, 0), TupInsertBefore, nc)->u.instr.dst;
            }
            TupAppendSrc(nc, arg);
        }
    }
    SbvFreeInl(need);
    if (BottomOpt != 0 && (cg = f->entry->cg) != 0
        && (f->entry == cg->entry || (PogoMasterFlag == 1 && AT(f->entry, 0xac, void*) == (void*)cg->entry)))
        flag = (cg->wpa70 >> 4) & 1;
    else
        flag = 0;
    last = (BLOCK*)f->fg->g.last;
    {
        TUPLE* lab = PtInlBlockLabel(last);
        TupMakeBranch(flag ? 0x2c7 : 0x2c0, 0, TupMakeCodeAddr(OPINTERNAL, (SSR*)lab->u.ins.x24.label), 0, 0,
                      TupInsertBefore, nb->end);
    }
    FgChangeSink((ARC*)nb->n.succs, last, f);
}

// 10bc6b90 regs: blk eax: does a symbol overlapping s (same base) live into the block
__forceinline static SYM* PtInlSymKeyToSymInl(unsigned key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}
__forceinline static unsigned PtInlSbvNextExInl(SBVITER* it)
{
    unsigned lo, add;
    unsigned long i;
    if (((unsigned)it->bits | (unsigned)(it->bits >> 32)) == 0) {
        if (!it->node)
            return (unsigned)-1;
        it->node = it->node->next;
        if (!it->node)
            return (unsigned)-1;
        it->bits = it->node->bits;
    }
    if ((unsigned)it->bits) {
        add = 0;
        lo = (unsigned)it->bits;
    } else {
        add = 32;
        lo = (unsigned)(it->bits >> 32);
    }
    if (_BitScanForward(&i, lo)) {
        lo = it->node->base + i + add;
        it->bits &= BIT_clear_masks[lo & 63];
    } else
        lo = (unsigned)-1;
    return lo;
}
int __fastcall PtInlArgNeededAtEntry(BLOCK* blk, SYM* s)
{
    SBVITER it;
    unsigned k;
    for (k = SbvNextEx(blk->liveIn, &it); k != (unsigned)-1; k = PtInlSbvNextExInl(&it)) {
        SYM* m = PtInlSymKeyToSymInl(k);
        if (m->base == s->base) {
            if (m == s)
                return 1;
            if (m->offset < s->size + s->offset && s->offset < m->size + m->offset)
                return 1;
        }
    }
    return 0;
}

// 10bc6c90 regs: blk eax: delete a block that is not part of the kept set. OPBLKSTART/OPBLKEND markers are
// matched up through *pending; EH state markers move to the previous block
static __forceinline void PtInlTupUnlinkInl(TUPLE* t)
{
    if (t->u.ins.prev)
        t->u.ins.prev->u.h.next = t->u.h.next;
    if (t->u.h.next)
        t->u.h.next->u.ins.prev = t->u.ins.prev;
    t->u.ins.prev = 0;
    t->u.h.next = 0;
}
static __forceinline void PtInlTupInsertBeforeInl(TUPLE* a, TUPLE* b)
{
    b->u.ins.prev = a->u.ins.prev;
    a->u.ins.prev = b;
    b->u.h.next = a;
    b->u.ins.prev->u.h.next = b;
}
void __fastcall PtInlDeleteBlock(FUNC* f, BLOCK* blk, TUPLE** pending, int moveEh)
{
    TUPLE* end = blk->end;
    TUPLE* t = blk->first->u.h.next;
    TUPLE* stack = *pending;
    BLOCK* prev = (BLOCK*)blk->n.prev;

    while (t != end) {
        TUPLE* next = t->u.h.next;
        unsigned op = t->u.h.opcode;
        if (op == 0x2fa) {                  // OPBLKSTART: push
            PtInlTupUnlinkInl(t);
            t->u.h.next = stack;
            t->u.ins.prev = 0;
            stack = t;
        } else if (op == 0x2fb) {           // OPBLKEND: pop its start, or move to the previous block
            if (stack == 0) {
                PtInlTupUnlinkInl(t);
                PtInlTupInsertBeforeInl(prev->end, t);
            } else {
                TUPLE* s = stack->u.h.next;
                TupFree(stack);
                stack = s;
            }
        } else if (moveEh != 0) {
            if (op == 0x2dc || op == 0x309 || op == 0x30a) {
                PtInlTupUnlinkInl(t);
                PtInlTupInsertBeforeInl(prev->end, t);
            } else if (op == 0x2dd) {       // OPDTORACTION .. OPDTOREND: move the run
                TUPLE* m = t;
                while (m != 0) {
                    TUPLE* nx = m->u.h.next;
                    TupMoveBefore(m, prev->end);
                    if (m->u.h.opcode == 0x2de)
                        break;
                    m = nx;
                }
                next = m != 0 ? m->u.h.next : 0;
            }
        }
        t = next;
    }
    *pending = stack;
    FgDeleteTuples(blk, 1);
    FgDeleteBlock(f, blk);
}

// 10bc6db0 regs: f eax, blk stack, pending stack: keep a block: process its instructions and put the pending
// OPBLKSTART markers at its start
void __fastcall PtInlKeepBlock(FUNC* f, BLOCK* blk, TUPLE* pending, SBV* a, SBV* c)
{
    TUPLE* end = blk->end;
    TUPLE* t = blk->first->u.h.next;
    TUPLE* at;
    if (f != 0 && f->entry != 0)
        WpaBUEnterFunc(f, 2);
    while (t != end) {
        TUPLE* cur = t;
        t = t->u.h.next;
        if ((cur->u.h.iflags & 1) != 0)
            PtInlProcessInstr(f, cur, a, c, 0);
    }
    at = blk->first;
    if (at->u.h.kind == TK_LABEL)
        at = at->u.h.next;
    while (pending != 0) {
        TUPLE* next = pending->u.h.next;
        TupUnlink(pending);
        pending->u.h.next = at->u.h.next;
        at->u.h.next = pending;
        pending->u.ins.prev = at;
        pending->u.h.next->u.ins.prev = pending;
        pending = next;
    }
}

// 10bc6e50 regs: f ecx?, t stack, a stack, b stack, nested stack: scan one instruction of a kept block: sets the
// FUNC flags its opcode implies and rewrites local variable operands the remainder receives from its caller
// (a: symbols turned into pointers to the caller's object, b: symbols replaced by another symbol)
void __fastcall PtInlProcessInstr(FUNC* f, TUPLE* t, SBV* a, SBV* b, int nested)
{
    TUPLE* l;
    int inDst;

    switch (t->u.h.opcode) {
    case 0x2c9:                                     // OPSWITCH
        f->flags |= 0x1000;
        break;
    case 0x2cc: {                                   // OPINTRINSIC
        unsigned n = t->u.intrin.intrin;
        if (n < 0x11f) {
            if (n != 0x11e) {
                if (n == 0xd8) {
                    f->flags |= 0x200;
                    break;
                }
                if (n != 0xdb)
                    break;
            }
        } else if (n != 0x14c) {
            if (n - 0x6c2 < 2)
                f->flags2 |= 0x40;
            break;
        }
        f->flags |= 0x100;
        break;
    }
    case 0x2ce: {                                   // OPASM: scan the nested stream
        TUPLE* s;
        f->flags |= 0x10;
        for (s = t->u.tl.list; s != 0; ) {
            TUPLE* next = s->u.h.next;
            if ((s->u.h.iflags & 1) != 0)
                PtInlProcessInstr(f, s, a, b, 1);
            s = next;
        }
        break;
    }
    case 0x2dc:                                     // OPPOPSTATE
        if (FromInlining != 0) {
            TupRemove(t);
            return;
        }
        break;
    case 0x2dd:                                     // OPDTORACTION
        if (FromInlining != 0)
            ICE(0xa99);
        break;
    case 0x2e5:
        f->flags2 |= 0x10000;
        break;
    }
    if (t->u.h.kind == TK_CALL && FromInlining != 0 && InlIsNormalCall(t) != 0) {
        TUPLE* tgt = t->u.instr.src;
        SSR_FUNC* callee;
        CGCALLEE* e;
        if (tgt->u.h.kind == TK_CODEADDR)
            callee = (SSR_FUNC*)tgt->u.sym.u.ssr;
        else
            callee = (SSR_FUNC*)tgt->u.sym.u.sym->base->ssr;
        for (e = (CGCALLEE*)f->entry->cg->callees; e != 0; e = e->next) {
            if (e->node == callee->cg) {
                e->flags |= 2;
                break;
            }
        }
    }
    if (nested != 0) {
        u32 dope = Opcode_dope[t->u.h.opcode];
        if ((dope & 1) != 0)
            f->flags |= 0x20;
        if ((dope & 0x12000) != 0)
            f->flags |= 0x40000000;
        if ((dope & 0x84000) != 0
            || ((dope & 0x800000) != 0 && t->u.h.opcode != 0x1a5 && t->u.h.opcode != 0x1a7 && t->u.h.opcode != 0x1ab))
            f->flags2 |= 8;
    }
    l = t->u.instr.src;
    inDst = 0;
    for (;;) {
        TUPLE* next;
        if (l == 0) {
            if (inDst)
                return;
            l = t->u.instr.dst;
            inDst = 1;
            if (l == 0)
                return;
        }
        if (((1 << (l->u.h.kind & 0x1f)) & 0x7e) != 0) {
            unsigned cls = TY_CLASS(l->u.h.type);
            if (cls == 5)
                f->flags |= 0x20;
            if (cls == 0xc)
                f->flags |= 0xc0000000;
            if (cls == 0xd || cls == 0xe || cls == 0xf)
                f->flags2 |= 8;
            if (l->u.h.kind == TK_SYM || l->u.h.kind == TK_DATAADDR) {
                SYM* s = l->u.sym.u.sym;
                if (s->kind >= SK_TMP && s->kind <= SK_TA) {
                    if (a != 0 && SbvTestBit(a, s->base->key)) {
                        SYM* rs = AT(s->base, 0x30, SYM*);
                        TY ty = (l->u.h.kind == TK_SYM) ? rs->ty : l->u.h.type;
                        TUPLE* nl = TupMakeSym(SymExtractOpcode[rs->kind], ty, rs);
                        int off = s->offset - s->base->offset;
                        if (off != 0) {
                            TUPLE* c = TupMakeIntConst(ty, TupFixIval(off, ty));
                            TupMakeTmpBinary(OPADD, ty, nl, c, TupInsertBefore, t);
                            nl = t->u.ins.prev->u.instr.dst;
                        }
                        if (l->u.h.kind == TK_SYM) {
                            unsigned v = (l->u.h.type >> 1) & 0x7ff;
                            unsigned bits = 0, w = v;
                            u8 align;
                            while (w) { bits++; w >>= 1; }
                            align = s->alignCode;
                            if ((u8)(bits + 1) <= align)
                                align = (u8)(bits + 1);
                            nl = TupMakeIndir(OPBASED, l->u.h.type, 0, 0, nl, 0, 0, align);
                            if ((l->u.leaf.lflags & 0x20) != 0) {
                                TupMakeTmpUnary(OPLOAD, l->u.h.type, nl, TupInsertBefore, t);
                                nl = t->u.ins.prev->u.instr.dst;
                            }
                        }
                        if (inDst) {
                            l = TupReplaceDst(t, l, nl);
                        } else {
                            SSR* rssr = rs->ssr;
                            l = TupReplaceSrc(t, l, nl);
                            if (((1 << (l->u.h.kind & 0x1f)) & 0x1e) != 0 && (rssr->attr & 0x2000) != 0) {
                                WpaBUProcessUses(f, t, 2, 0);
                                if ((rssr->attr & 0x800000) != 0)
                                    rssr->attr &= ~0x2000u;
                            }
                        }
                        goto after;
                    }
                    if (b != 0 && SbvTestBit(b, s->key))
                        l->u.sym.u.sym = AT(s, 0x30, SYM*);
                }
            }
after:
            if ((l->u.h.kind == TK_SYM || l->u.h.kind == TK_DATAADDR) && (l->u.sym.u.sym->fl7 & 0x10) != 0
                && l->u.sym.u.sym->kind >= SK_TMP && l->u.sym.u.sym->kind <= SK_TA
                && (1 << (l->u.sym.u.sym->alignCode - 1)) > 4)
                f->flags |= 0x20000000;
        }
        next = l->u.h.next;
        l = next;
    }
}

// 10bc73f0 regs: f eax: drop OPEXITGOTOs that follow a normal call (re-added by PtInlReplaceExitGotos)
int __fastcall PtInlRemoveExitGotos(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    volatile int removed = 0;
    while (t != end) {
        TUPLE* next = t->u.h.next;
        if (t->u.h.opcode == 0x2c7 && t->u.ins.prev->u.h.kind == TK_CALL && InlIsNormalCall(t->u.ins.prev) != 0) {
            t->u.ins.prev->u.h.next = t->u.h.next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            removed = 1;
            TupFree(t);
        }
        t = next;
    }
    return removed;
}

// 10bc7470 regs: f eax: put an exit goto after every call to a noreturn function
void __fastcall PtInlReplaceExitGotos(FUNC* f)
{
    TUPLE* p;
    TUPLE* lab;
    TUPLE* t;

    for (p = ((BLOCK*)f->fg->g.last)->end->u.ins.prev; p != 0; p = p->u.ins.prev)
        if ((p->u.h.iflags & 1) != 0 || p->u.h.kind == TK_LABEL)
            break;
    lab = p;
    if (p->u.h.kind != TK_LABEL) {
        SSR_LABEL* s = newlabel();
        lab = TupAlloc(TK_LABEL);
        lab->u.h.opcode = OPLABEL;
        lab->u.ins.x24.label = s;
        s->tuple = lab;
        lab->u.ins.line = 0;
        lab->u.h.next = p->u.h.next;
        p->u.h.next = lab;
        lab->u.ins.prev = p;
        lab->u.h.next->u.ins.prev = lab;
    }
    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = t->u.h.next) {
        if (t->u.h.kind == TK_CALL && InlIsNormalCall(t) != 0) {
            TUPLE* tgt = t->u.instr.src;
            SSR_FUNC* callee;
            TUPLE* pos;
            TUPLE* br;
            if (tgt->u.h.kind == TK_CODEADDR)
                callee = (SSR_FUNC*)tgt->u.sym.u.ssr;
            else
                callee = (SSR_FUNC*)tgt->u.sym.u.sym->base->ssr;
            if ((callee->flags & 0x80) == 0)
                continue;
            pos = t;
            if (t->u.instr.dst != 0 && t->u.h.next != 0 && t->u.h.next->u.h.opcode == OPASSIGN
                && t->u.h.next->u.instr.src->u.h.kind == TK_SYM
                && t->u.instr.dst->u.sym.u.sym == t->u.h.next->u.instr.src->u.sym.u.sym)
                pos = t->u.h.next;
            br = TupAlloc(TK_BRANCH);
            br->u.h.iflags |= 1;
            AT(br, 0xa, u8) &= 0xf0;
            br->u.h.opcode = 0x2c7;
            tgt = lab;
            if (tgt->u.h.kind == TK_LABEL) {
                TupAddToBranchList(tgt, br);
                tgt = TupAlloc(TK_CODEADDR);
                tgt->u.h.opcode = OPINTERNAL;
                tgt->u.sym.u.ssr = (SSR*)lab->u.ins.x24.label;
            }
            if (((1u << tgt->u.h.kind) & TK_LEAF_MASK) != 0) {
                if ((tgt->u.leaf.lflags & 0x10) != 0)
                    tgt = TupCopy(tgt);
                tgt->u.leaf.lflags |= 0x10;
            }
            br->u.h.iflags |= 8;
            br->u.instr.src = tgt;
            TupAppendSrcInstrMemRefRegs(br);
            br->u.h.next = pos->u.h.next;
            pos->u.h.next = br;
            br->u.ins.prev = pos;
            br->u.h.next->u.ins.prev = br;
            br->u.ins.line = (u16)LineOffset;
        }
    }
}

// turn a front-end parameter symbol into a plain local (auto) of the remainder / inlinee: attr sclass 1
static void PtInlParamToAuto(SSR* ssr, SYM* base)
{
    SYM* m;
    ssr->attr = (ssr->attr & 0xfffe7fff) | 0x4000;
    for (m = base; m != 0; m = m->equivNext)
        m->kind = SK_AUTO;
}

// a new parameter symbol of type ft/size (the remainder's extra parameters)
static SYM* PtInlNewParam(int ft, int size, int pointer)
{
    SSR* ssr = newnametab(Symtab0, ft, size, 3, 0, 4, 0, 0);
    if (pointer)
        ssr->attr |= 0x2000;
    return SymMakeUserVar(ssr);
}

// 10bc7630 regs: f ecx, entryT stack, a, b, c stack, mask stack: rewrite the OPENTRY formal list of the remainder.
// Formals no longer needed become locals, address-taken ones become pointers, needed locals of the inlinee
// become new trailing formals (sorted by symbol key and offset), and with several entries a selector formal is
// added. Returns the selector leaf (or 0).
__forceinline static SYM* PtInlSymKeyToSymJ(u32 key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}
TUPLE* __fastcall PtInlUpdateEntryParamList(FUNC* f, TUPLE* entryT, SBV* a, SBV* b, SBV* c, unsigned long mask)
{
    TUPLE* fm;
    TUPLE* prev;
    TUPLE* next;
    TUPLE* sel;
    TUPLE* begin;
    TUPLE* endMark;
    unsigned n = 0;
    SSR** saved;
    unsigned i;
    SBVITER it;
    unsigned k;
    SYM* sortedHead;
    SYM* s;

    if (f->retSym != 0) {
        SSR* rs = (SSR*)f->retSym;
        if (SbvTestAndClrBit(rs->sym->key, a) == 0) {
            PtInlParamToAuto(rs, rs->sym->base);
            f->retSym = 0;
        }
    }
    for (fm = (TUPLE*)entryT->u.ins.x24.formals; fm != 0; fm = fm->u.h.next)
        n++;
    saved = (SSR**)_alloca((n + 1) * sizeof(SSR*));
    for (i = 0, fm = (TUPLE*)entryT->u.ins.x24.formals; fm != 0; fm = fm->u.h.next)
        saved[i++] = fm->u.sym.u.sym->base->ssr;

    prev = 0;
    // the OPBLKSTART pragma that records the formals dropped here, and its OPBLKEND
    for (begin = ((BLOCK*)f->fg->g.first)->first->u.h.next; begin != 0; begin = begin->u.h.next)
        if (begin->u.h.kind == TK_PRAGMA && begin->u.h.opcode == 0x2fa)
            break;
    endMark = 0;
    if (begin != 0) {
        for (endMark = ((BLOCK*)f->fg->g.last)->end->u.ins.prev; endMark != 0; endMark = endMark->u.ins.prev)
            if (endMark->u.h.kind == TK_PRAGMA && endMark->u.h.opcode == 0x2fb)
                break;
    }
    for (fm = (TUPLE*)entryT->u.ins.x24.formals; fm != 0; fm = next) {
        SYM* sym = fm->u.sym.u.sym;
        next = fm->u.h.next;
        if (SbvTestAndClrBit(sym->key, a) == 0) {
            SSR* ssr = sym->base->ssr;
            PtInlParamToAuto(ssr, sym->base);
            if (prev == 0)
                entryT->u.ins.x24.formals = next;
            else
                prev->u.h.next = next;
            TupFree(fm);
            if (begin != 0) {
                PTINLSSRLIST* nd = (PTINLSSRLIST*)getmem(0, sizeof(PTINLSSRLIST));
                nd->ssr = ssr;
                nd->next = (PTINLSSRLIST*)begin->u.ins.x20.operand;
                begin->u.ins.x20.operand = nd;
                endMark->u.ins.x20.operand = nd;
            }
        } else if (SbvTestBitInl(b, sym->key)) {
            SYM* rs = PtInlNewParam(3, TyPtrType & 0xfff, 1);
            TUPLE* nl;
            AT(sym, 0x30, SYM*) = rs;
            TupFree(fm);
            nl = TupMakeSym(SymExtractOpcode[rs->kind], rs->ty, rs);
            if (prev == 0)
                entryT->u.ins.x24.formals = nl;
            else
                prev->u.h.next = nl;
            nl->u.leaf.lflags |= 0x10;
            nl->u.h.next = next;
            prev = nl;
        } else {
            prev = fm;
        }
    }
    sel = 0;
    if (mask >= 2) {
        SYM* ss = PtInlNewParam(iltype(0x1004), 4, 0);
        sel = TupMakeSym(SymExtractOpcode[ss->kind], ss->ty, ss);
        sel->u.leaf.lflags |= 0x10;
        if (prev == 0)
            entryT->u.ins.x24.formals = sel;
        else
            prev->u.h.next = sel;
        prev = sel;
    }
    // the remaining needed locals of the inlinee, sorted by (key of the base's SSR, offset in the base)
    sortedHead = 0;
    for (k = SbvNextEx(a, &it); k != (unsigned)-1; k = PtInlSbvNextExInl(&it)) {
        SYM* p;
        SYM* pp = 0;
        SYM* m;
        s = PtInlSymKeyToSymJ(k);
        for (m = s->base; m != 0; m = m->equivNext)
            m->kind = SK_PARAM;
        s->base->ssr->attr = (s->base->ssr->attr & 0xfffeffff) | 0xc000;
        s->base->ssr->flags &= 0xfffff7ff;
        for (p = sortedHead; p != 0; pp = p, p = AT(p, 0x30, SYM*)) {
            if (s->base->ssr->key < p->base->ssr->key
                || (s->base == p->base && s->offset - s->base->offset < p->offset - p->base->offset))
                break;
        }
        AT(s, 0x30, SYM*) = p;
        if (pp == 0)
            sortedHead = s;
        else
            AT(pp, 0x30, SYM*) = s;
    }
    for (s = sortedHead; s != 0; ) {
        SYM* nextS = AT(s, 0x30, SYM*);
        SYM* rs;
        TUPLE* nl;
        if (s == s->base) {
            if (SbvTestBitInl(b, s->key))
                rs = PtInlNewParam(3, TyPtrType & 0xfff, 1), AT(s, 0x30, SYM*) = rs;
            else
                rs = s;
        } else {
            SYM* m;
            rs = PtInlNewParam(iltype(s->ty), s->size, 0);
            for (m = s->base; m != 0; m = m->equivNext) {
                if (s->offset <= m->offset && m->offset + m->size <= s->offset + s->size) {
                    SbvSetBitInl(m->key, c);
                    AT(m, 0x30, SYM*) = SymMakeEquiv(rs, m->ty, m->size, m->offset - s->offset);
                }
            }
        }
        nl = TupMakeSym(SymExtractOpcode[rs->kind], rs->ty, rs);
        nl->u.leaf.lflags |= 0x10;
        if (prev == 0)
            entryT->u.ins.x24.formals = nl;
        else
            prev->u.h.next = nl;
        prev = nl;
        s = nextS;
    }
    for (i = 0; i < n; i++) {
        for (fm = (TUPLE*)entryT->u.ins.x24.formals; fm != 0; fm = fm->u.h.next)
            if (saved[i] == fm->u.sym.u.sym->base->ssr)
                break;
        if (fm == 0)
            saved[i]->attr = (saved[i]->attr & 0xfffe7fff) | 0x4000;
    }
    return sel;
}

// BLOCK sets of the parameter dataflow (PtInlFindRemainderParams..PtInlGetMinParamSets); the same words the
// register allocator / global optimizer use in other passes
#define PB_INL_USE(b)   AT(b, 0x2c, SBV*)   // selected (flag 1) blocks: symbols defined here
#define PB_INL_ADDR(b)  AT(b, 0x44, SBV*)   // selected blocks: symbols whose address is taken
#define PB_RMD_USE(b)   AT(b, 0x30, SBV*)   // remainder (flag 2) blocks: upward-exposed uses
#define PB_RMD_DEF(b)   AT(b, 0x34, SBV*)   // remainder blocks: symbols defined
#define PB_RMD_OUT(b)   AT(b, 0x40, SBV*)   // remainder blocks: enclosing symbols touched

// 10bc7e10 regs: f stack, list stack, a, b stack: which symbols the remainder needs as parameters
void __fastcall PtInlFindRemainderParams(FUNC* f, BLOCKLIST* list, SBV* a, SBV* b)
{
    GRNODE* g;
    SBV* t;

    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* bl = (BLOCK*)g;
        if ((g->flags & 1) != 0) {
            PB_INL_USE(bl) = SbvCreateInl(8);
            if (PB_INL_ADDR(bl) != 0)
                SbvFreeList(PB_INL_ADDR(bl));
            else
                PB_INL_ADDR(bl) = SbvCreateInl(8);
        }
        if ((g->flags & 2) != 0) {
            PB_RMD_USE(bl) = SbvCreateInl(8);
            PB_RMD_OUT(bl) = SbvCreateInl(8);
            PB_RMD_DEF(bl) = SbvCreateInl(8);
        }
    }
    t = SbvCreateInl(8);
    PtInlParamsGenKill(f, t);
    PtInlIterateParamSets(f);
    PtInlGetMinParamSets(f, list, t, a, b);
    SbvOr(t, a);
    SbvFreeList(t);
    SbvFreeHInl(t);
}

// add `m` and every symbol equivalent to it that lies within it to set
static void PtInlSetWithin(SYM* s, SBV* set)
{
    SYM* m;
    for (m = s->base; m != 0; m = m->equivNext)
        if (s->offset <= m->offset && m->offset + m->size <= s->offset + s->size)
            SbvSetBit(m->key, set);
}

// 10bc7f90 regs: f stack, enclosing set stack: per block, the symbols defined / used (gen) and the parameters
// and the return value, scanning the blocks backwards
// local copy of PtInlSetWithin using the inlined bit-set (bitvect.h SbvSetBitInl)
__forceinline static void PtInlSetWithinI(SYM* s, SBV* set)
{
    SYM* m;
    for (m = s->base; m != 0; m = m->equivNext)
        if (s->offset <= m->offset && s->offset + s->size >= m->offset + m->size)
            SbvSetBitInl(m->key, set);
}
void __fastcall PtInlParamsGenKill(FUNC* f, SBV* enclosing)
{
    TUPLE* entryT;
    TUPLE* fm;
    GRNODE* g;
    SBV* entrySet = PB_INL_USE((BLOCK*)f->fg->g.first);

    for (entryT = ((BLOCK*)f->fg->g.first)->first->u.h.next; entryT != 0 && entryT->u.h.kind != TK_ENTRY;
         entryT = entryT->u.h.next)
        ;
    if (f->retSym != 0)
        SbvSetBitGInl(((SSR*)f->retSym)->sym->key, entrySet);
    for (fm = (TUPLE*)entryT->u.ins.x24.formals; fm != 0; fm = fm->u.h.next) {
        SYM* s = fm->u.sym.u.sym;
        PtInlSetWithinI(s, entrySet);
    }
    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* bl = (BLOCK*)g;
        int isRm = g->flags & 2;
        int isInl = g->flags & 1;
        SBV* inlUse = PB_INL_USE(bl);
        SBV* inlAddr = PB_INL_ADDR(bl);
        SBV* rmdUse = PB_RMD_USE(bl);
        SBV* rmdDef = PB_RMD_DEF(bl);
        SBV* rmdOut = PB_RMD_OUT(bl);
        TUPLE* t;
        for (t = bl->end->u.ins.prev; t != bl->first; t = t->u.ins.prev) {
            TUPLE* l;
            if ((t->u.h.iflags & 1) == 0)
                continue;
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                SYM* s;
                SYM* m;
                if (l->u.h.kind != TK_SYM)
                    continue;
                s = l->u.sym.u.sym;
                if (s->kind != SK_TMP && s->kind != SK_AUTO && s->kind != SK_PARAM && s->kind != SK_TA)
                    continue;
                for (m = s->base; m != 0; m = m->equivNext) {
                    if (s->offset <= m->offset && s->offset + s->size >= m->offset + m->size) {
                        if (isInl) {
                            if (s->kind == SK_TMP && s->def == 0)
                                SymPromoteTmpvar(s, 0);
                            SbvSetBitInl(m->key, inlUse);
                        }
                        if (isRm) {
                            SbvSetBitInl(m->key, rmdDef);
                            SbvClrBitInl(rmdUse, m->key);
                        }
                    }
                }
                if (isRm) {
                    PtInlSetEnclosingSym(enclosing, s);
                    SbvSetBitInl(s->base->key, rmdOut);
                }
            }
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                SYM* s;
                if ((1 << l->u.h.kind & 0xc) == 0)
                    continue;
                s = l->u.sym.u.sym;
                if (s->kind < SK_TMP || s->kind > SK_TA)
                    continue;
                if (l->u.h.kind == TK_DATAADDR) {
                    s = s->base;
                    if (isInl)
                        SbvSetBitInl(s->key, inlAddr);
                }
                if (isRm) {
                    PtInlSetEnclosingSym(enclosing, s);
                    SbvSetBitInl(s->base->key, rmdOut);
                    PtInlSetWithinI(s, rmdUse);
                }
            }
        }
    }
}

// 10bc84f0 regs: s ebx, set stack: add s to the set of "enclosing" symbols, merging overlapping equivalents
void __fastcall PtInlSetEnclosingSym(SBV* set, SYM* s)
{
    SYM* m;
    if (SbvTestAndSetBit(s->key, set) != 0)
        return;
    for (m = s->base; m != 0; m = m->equivNext) {
        if (s == m)
            continue;
        if (s->offset > m->offset || s->offset + s->size < m->offset + m->size) {   // m is not within s
            if (SbvTestBit(set, m->key)) {
                if (m->offset > s->offset || m->offset + m->size < s->offset + s->size) {   // s not within m
                    if (s->offset < m->offset + m->size && m->offset < s->offset + s->size) {  // partial overlap
                        SbvClrBit(set, s->key);
                        SbvClrBit(set, m->key);
                        SbvSetBitGInl(s->base->key, set);
                    }
                } else {
                    SbvClrBit(set, s->key);
                }
            }
        } else {
            SbvClrBit(set, m->key);
        }
    }
}

// 10bc85e0 regs: set eax, s stack: the symbol of set that encloses s (s itself, an enclosing equivalent, or the base)
SYM* __fastcall PtInlGetEnclosingSym(SBV* set, SYM* s)
{
    SYM* m;
    if (SbvTestBit(set, s->key))
        return s;
    for (m = s->base; m != 0; m = m->equivNext) {
        if (s == m)
            continue;
        if ((s->offset > m->offset || s->offset + s->size < m->offset + m->size) && SbvTestBit(set, m->key)) {
            if (m->offset > s->offset || m->offset + m->size < s->offset + s->size) {
                if (s->offset < m->offset + m->size && m->offset < s->offset + s->size)
                    return s->base;
            } else {
                return m;
            }
        }
    }
    return s;
}

// 10bc8680 regs: f stack: iterate the four dataflow problems of the partial inliner to a fixpoint
// (remainder liveness backwards, inlinee-side reach forwards, then the address-taken sets)
// c2 inlines SbvEqual at each fixpoint test of this function (4-byte base + 8-byte bits per node).
__forceinline static int PtInlSbvEqualInl(SBV* a, SBV* b)
{
    SBVNODE* x = a->head;
    SBVNODE* y = b->head;
    while (x != 0 && y != 0) {
        if (x->base != y->base || x->bits != y->bits)
            break;
        x = x->next;
        y = y->next;
    }
    return x == 0 && y == 0;
}
void __fastcall PtInlIterateParamSets(FUNC* f)
{
    GRNODE* g;
    SBV* tmp;
    int changed;
    GREDGE* e;

    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* bl = (BLOCK*)g;
        if ((g->flags & 2) != 0)
            AT(bl, 0x48, SBV*) = PtInlSbvDup(PB_RMD_USE(bl));
        if ((g->flags & 1) != 0)
            AT(bl, 0x3c, SBV*) = PtInlSbvDup(PB_INL_USE(bl));
    }
    tmp = SbvCreate(8);
    do {                                                            // remainder: in = use | (out - def)
        changed = 0;
        for (g = f->fg->g.last; g != 0; g = g->prev) {
            if ((g->flags & 2) == 0)
                continue;
            SbvFreeListInl(tmp);
            for (e = g->succs; e != 0; e = e->next_succ)
                SbvOr(tmp, AT(e->dst, 0x48, SBV*));
            SbvMinus(tmp, PB_RMD_DEF((BLOCK*)g));
            SbvOr(tmp, PB_RMD_USE((BLOCK*)g));
            if (PtInlSbvEqualInl(tmp, AT(g, 0x48, SBV*)) == 0) {
                SbvCopy(AT(g, 0x48, SBV*), tmp);
                changed = 1;
            }
        }
    } while (changed);
    do {                                                            // inlinee: forward over selected predecessors
        changed = 0;
        for (g = f->fg->g.first; g != 0; g = g->next) {
            GREDGE* p;
            if ((g->flags & 1) == 0)
                continue;
            SbvFreeListInl(tmp);
            for (p = g->preds; p != 0; p = p->next_pred)
                if ((p->src->flags & 1) != 0)
                    SbvOr(tmp, AT(p->src, 0x3c, SBV*));
            SbvMinus(tmp, PB_RMD_OUT((BLOCK*)g));
            SbvOr(tmp, PB_INL_USE((BLOCK*)g));
            if (PtInlSbvEqualInl(tmp, AT(g, 0x3c, SBV*)) == 0) {
                SbvCopy(AT(g, 0x3c, SBV*), tmp);
                changed = 1;
            }
        }
    } while (changed);
    do {                                                            // address-taken: forward
        changed = 0;
        for (g = f->fg->g.first; g != 0; g = g->next) {
            GREDGE* p;
            if ((g->flags & 1) == 0)
                continue;
            SbvFreeListInl(tmp);
            for (p = g->preds; p != 0; p = p->next_pred)
                if ((p->src->flags & 1) != 0)
                    SbvOr(tmp, AT(p->src, 0x3c, SBV*));
            SbvOr(tmp, PB_INL_ADDR((BLOCK*)g));
            if (PtInlSbvEqualInl(tmp, PB_INL_ADDR((BLOCK*)g)) == 0) {
                SbvCopy(PB_INL_ADDR((BLOCK*)g), tmp);
                changed = 1;
            }
        }
    } while (changed);
    do {                                                            // remainder: out = union of successors
        changed = 0;
        for (g = f->fg->g.last; g != 0; g = g->prev) {
            if ((g->flags & 2) == 0)
                continue;
            SbvFreeListInl(tmp);
            for (e = g->succs; e != 0; e = e->next_succ)
                SbvOr(tmp, PB_RMD_OUT((BLOCK*)e->dst));
            SbvOr(tmp, PB_RMD_OUT((BLOCK*)g));
            if (PtInlSbvEqualInl(tmp, PB_RMD_OUT((BLOCK*)g)) == 0) {
                SbvCopy(PB_RMD_OUT((BLOCK*)g), tmp);
                changed = 1;
            }
        }
    } while (changed);
    SbvFreeInl(tmp);
}

// 10bc8b60 regs: list eax, a, b, c stack: reduce the symbols live across the cut to a minimal set of
// parameters: drops symbols contained in another selected one, and records overlapping (union)
// symbols a (parameters by value / by address) b and c
__forceinline static SYM* PtInlSymKeyToSymI(u32 key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}
void __fastcall PtInlGetMinParamSets(FUNC* f, BLOCKLIST* list, SBV* a, SBV* b, SBV* c)
{
    SBV* tmp = SbvCreateInl(8);
    SBVITER it, it2;
    unsigned k, k2;
    SYM* s;
    SYM* o = 0;

    for (; list != 0; list = list->next) {
        GREDGE* e;
        SbvFreeListInl(tmp);
        for (e = list->block->n.succs; e != 0; e = e->next_succ) {
            if ((e->dst->flags & 1) != 0) {
                SbvCopy(tmp, PB_INL_ADDR((BLOCK*)e->dst));
                SbvAnd(tmp, AT(list->block, 0x40, SBV*));
                SbvOr(c, tmp);
                SbvCopy(tmp, AT(e->dst, 0x3c, SBV*));
                SbvAnd(tmp, AT(list->block, 0x48, SBV*));
                SbvOr(b, tmp);
            }
        }
    }
    for (k = SbvNextEx(c, &it); k != (unsigned)-1; k = PtInlSbvNextExInl(&it)) {   // the by-address symbols are not by value
        SYM* m;
        for (m = PtInlSymKeyToSymI(k); m != 0; m = m->equivNext)
            SbvClrBitInl(b, m->key);
    }
    SbvCopy(tmp, b);
    for (k = SbvNextEx(tmp, &it); k != (unsigned)-1; k = PtInlSbvNextExInl(&it)) {
        s = PtInlSymKeyToSymI(k);
        for (k2 = SbvNextEx(a, &it2); k2 != (unsigned)-1; k2 = PtInlSbvNextExInl(&it2)) {
            o = PtInlSymKeyToSymI(k2);
            if (s->base == o->base && o->offset <= s->offset && s->offset + s->size <= o->offset + o->size)
                break;                                  // s lies within o
            o = 0;
        }
        if (o != 0 && o != s) {
            SbvClrBitInl(b, s->key);
            SbvSetBitInl(o->key, b);
            s = o;
        }
        if (TY_CLASS(s->ty) == 6 || TY_CLASS(s->ty) == 7) {   // aggregates: replaced by their whole object
            SYM* base = s->base;
            if (s != base) {
                SYM* m;
                for (m = base; m != 0; m = m->equivNext) {
                    SbvClrBitInl(b, m->key);
                    SbvClrBitInl(a, m->key);
                }
                SbvSetBitInl(base->key, a);
                s = base;
            }
            SbvClrBitInl(b, s->key);
            SbvSetBitInl(s->key, c);
        }
    }
    SbvFreeInl(tmp);
}

// 10bc91e0 regs: f ecx?, entries stack, count stack: hoist expressions that every path into the inlinee cut
// computes identically up into the predecessors outside the cut (remainder entry blocks), "code motion"
void __fastcall PtInlCodeMotion(FUNC* f, BLOCKLIST** entries, unsigned long* count)
{
    GRNODE* g;
    SBV* gen;
    SBV* kill;
    BLOCKLIST* el;

    PtInlCreateUniqueEntries(f, entries, count);
    PtInlComputeReachingAddresses(f);
    for (g = f->fg->g.first; g != 0; g = g->next)
        if ((g->flags & 1) != 0)
            g->flags &= ~4u;
    gen = SbvCreateInl(8);
    kill = SbvCreateInl(8);
    for (el = *entries; el != 0; el = el->next) {
        BLOCK* ent = el->block;
        GREDGE* e;
        BLOCK* pred;
        BLOCK* b;
        if ((ent->n.flags & 1) != 0)
            continue;
        for (e = ent->n.preds; e != 0; e = e->next_pred)
            if ((e->src->flags & 1) != 0)
                break;
        if (e == 0)
            continue;
        pred = 0;
        for (e = ent->n.preds; e != 0; e = e->next_pred)
            if ((e->src->flags & 1) != 0)
                pred = (BLOCK*)e->src;
        for (e = pred->n.succs; e != 0; e = e->next_succ)       // all of the pred's targets must be entries of the cut
            if (e->dst->preds == 0 || e->dst->preds->next_pred == 0)
                break;
        if (e != 0)
            continue;
        SbvFreeList(gen);
        SbvFreeList(kill);
        for (b = pred; b != 0;) {
            BLOCK* nextb;
            TUPLE* t;
            if ((b->n.flags & 4) != 0)
                break;
            nextb = PtInlCodeMotionPred(b);
            b->n.flags |= 4;
            for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
                if (t->u.h.opcode == OPCMP)
                    PtInlPropAssertion(t, gen, b, pred);
                if (PtInlCodeMotionCand(t) == 0) {
                    PtInlGetInstrEffect(t, gen, kill);
                } else if (PtInlMovableExpr(t, gen, kill) != 0) {
                    TUPLE* nt = t->u.h.next;
                    PtInlCopyExprToAllSuccs(t, b, pred);
                    SduMoveExpr(t);
                    t->u.h.next = nt;
                    SduRemoveTree(t);
                    t = nt;
                } else {
                    TUPLE* l;
                    for (l = t->u.instr.src; l != 0; l = l->u.h.next)
                        if (((1 << l->u.h.kind) & 0x398) == 0)
                            break;
                    if (l != 0 || PtInlRedefdExpr(t, kill) != 0) {
                        PtInlGetInstrEffect(t, gen, kill);
                    } else {
                        PtInlGetInstrEffect(t, gen, kill);
                        PtInlCopyExprToAllSuccs(t, b, pred);
                    }
                }
            }
            b = nextb;
        }
    }
    PtInlCollapseEntryPoints(f, entries, count);
    PtInlCodeMotionEnd(f, *entries);
    SbvFreeList(kill);
    SbvFree(kill);
    SbvFreeList(gen);
    SbvFree(gen);
}

// 10bc95c0 regs: f eax: free the per-block sets built by the code motion passes
void __fastcall PtInlCodeMotionEnd(FUNC* f, BLOCKLIST* entries)
{
    GRNODE* g;
    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* bl = (BLOCK*)g;
        TUPLE* t;
        if ((g->flags & 1) == 0)
            continue;
        {
            SBV* v = AT(bl, 0x34, SBV*);
            if (v != 0) SbvFreeHInl(v);
        }
        AT(bl, 0x34, SBV*) = 0;
        {
            SBV* v = AT(bl, 0x30, SBV*);
            if (v != 0) SbvFreeHInl(v);
        }
        AT(bl, 0x30, SBV*) = 0;
        {
            SBV* v = AT(bl, 0x48, SBV*);
            if (v != 0) SbvFreeHInl(v);
        }
        AT(bl, 0x48, SBV*) = 0;
        for (t = bl->first->u.h.next; t != bl->end; t = t->u.h.next) {
            if ((t->u.h.iflags & 1) != 0 && AT(t, 0x24, SBV*) != 0) {
                SBV* v = AT(t, 0x24, SBV*);
                SbvFreeHInl(v);
                AT(t, 0x24, SBV*) = 0;
            }
        }
    }
}

// 10bc9690 regs: b edi: the single predecessor block outside the cut, or 0
BLOCK* __fastcall PtInlCodeMotionPred(BLOCK* b)
{
    GREDGE* e = b->n.preds;
    BLOCK* r = 0;
    while (e != 0) {
        GREDGE* s;
        if (r != 0)
            return 0;
        r = (BLOCK*)e->src;
        for (s = r->n.succs; s != 0; s = s->next_succ) {
            if ((GRNODE*)b != s->dst && (s->dst->flags & 1) != 0) {
                r = 0;
                break;
            }
        }
        e = e->next_pred;
    }
    return r;
}

// 10bc96e0 regs: f stack, entries stack, count stack: give each remainder entry block outside the cut one
// predecessor inside it, by splitting blocks and redirecting arcs
void __fastcall PtInlCreateUniqueEntries(FUNC* f, BLOCKLIST** entries, unsigned long* count)
{
    BLOCKLIST* el;
    int changed = 0;

    for (el = *entries; el != 0; el = el->next) {
        BLOCK* ent = el->block;
        GREDGE* e;
        if ((ent->n.flags & 1) != 0)
            continue;
        for (e = ent->n.preds; e != 0; e = e->next_pred) {
            if ((e->src->flags & 1) == 0)
                continue;
            if (ent->n.preds != 0 && ent->n.preds->next_pred != 0) {
                if (FgLabelHasFallThrough(ent->first) != 0 && (ent->n.prev->flags & 1) != 0) {
                    BLOCK* nb;
                    GREDGE* arc;
                    changed = 1;
                    for (arc = ent->n.prev->succs; arc != 0 && arc->dst != &ent->n; arc = arc->next_succ)
                        ;
                    nb = FgSplitBlock(f, (BLOCK*)ent->n.prev, ent->first);
                    nb->n.flags |= 2;
                    PtInlRedirect(f, (ARC*)arc, nb);
                    nb->n.flags |= 0x10;
                    FgAddArc(f, (BLOCK*)ent->n.prev, nb);
                    el->block = nb;
                }
                e = ent->n.preds;
                while (e != 0) {
                    GREDGE* nx = e->next_pred;
                    BLOCK* nb;
                    GREDGE* ne;
                    if ((e->src->flags & 1) != 0) {
                        if (e->src != ent->n.prev && FgLabelHasFallThrough(ent->first) != 0) {
                            BLOCK* br = FgBreakFallThrough((BLOCK*)e->src, ent, ent->first, f);
                            if (br != 0) {
                                br->n.flags |= 0x10;
                                if ((br->n.prev->flags & 1) != 0)
                                    br->n.flags |= 1;
                                if ((br->n.prev->flags & 2) != 0)
                                    br->n.flags |= 2;
                            }
                        }
                        changed = 1;
                        nb = FgSplitBlock(f, (BLOCK*)e->src, ent->first);
                        nb->n.flags |= 2;
                        PtInlRedirect(f, (ARC*)e, nb);
                        nb->n.flags |= 0x10;
                        ne = f->fg->g.edge_free;
                        if (ne != 0)
                            f->fg->g.edge_free = ne->next_succ;
                        else
                            ne = (GREDGE*)GrNewEdge(&f->fg->g);
                        ne->next_succ = nb->n.succs;
                        ne->next_pred = ent->n.preds;
                        ne->src = &nb->n;
                        ne->dst = &ent->n;
                        nb->n.succs = ne;
                        ent->n.preds = ne;
                        ((ARC*)ne)->count_valid = 0;
                        ((ARC*)ne)->number = -1;
                        if (ent == el->block) {
                            el->block = nb;
                        } else {
                            BLOCKLIST* nl = (BLOCKLIST*)getmem(7, sizeof(BLOCKLIST));
                            nl->block = nb;
                            nl->next = *entries;
                            *entries = nl;
                            (*count)++;
                        }
                    }
                    e = nx;
                }
            }
            break;
        }
    }
    if (changed) {
        GRNODE* g;
        int n = 0;
        LgFreeReachInfoGraph(f->fg);
        for (g = f->fg->g.first; g != 0; g = g->next)
            AT(g, 0x178, int) = n++;
        if (n >= 0x7fffffff) {
            MultiByteToWideChar(0xfde9, 0, f->entry->name, -1, Tmp_wbufname, 0x1020);
            fatal(0x35, Tmp_wbufname);
        }
        FgBlockCount = n;
        LgFindReachableGraph(f->fg);
    }
}

// 10bc9950 regs: f stack, entries stack, count stack: with several entries, merge entry blocks that are
// just a jump back into the cut
void __fastcall PtInlCollapseEntryPoints(FUNC* f, BLOCKLIST** entries, unsigned long* count)
{
    BLOCKLIST* el;
    BLOCKLIST* prevEl;
    BLOCKLIST* next;

    if (*count < 2)
        return;
    for (el = *entries, prevEl = 0; el != 0; el = next) {
        BLOCK* ent = el->block;
        TUPLE* t;
        BLOCK* target;
        BLOCKLIST* q;
        next = el->next;
        if ((ent->n.flags & 0x10) == 0)
            continue;
        t = ent->first->u.h.next;
        while (t != 0 && (t->u.h.iflags & 1) == 0) {
            if (t->u.h.kind == TK_BLOCK) { t = 0; break; }
            t = t->u.h.next;
        }
        if (t != 0 && t->u.h.kind == TK_BRANCH && AT(t, 0x30, void*) == 0) {
            unsigned op = t->u.h.opcode;
            if (op == 0x2c6)
                continue;
            if (op <= 0x315)
                goto collapse;
            if (op >= 0x477)
                goto collapse;
            if (op != 0x381 && op != 0x399 && op != 0x408 && op != 0x409)
                continue;
        }
    collapse:
        ent->n.flags &= ~2u;
        target = (BLOCK*)ent->n.succs->dst->succs;
        target = (BLOCK*)ent->n.succs->dst;
        PtInlRedirect(f, (ARC*)ent->n.succs, target);
        GrDeleteEdge(&f->fg->g, ent->n.succs);
        for (q = *entries; q != 0; q = q->next)
            if (q->block == target)
                break;
        if (q != 0) {
            if (prevEl == 0)
                *entries = next;
            else
                prevEl->next = next;
            (*count)--;
        } else {
            el->block = target;
            prevEl = el;
        }
        FgDeleteTuples(ent, 1);
        FgDeleteBlock(f, ent);
        if (q == 0)
            continue;
    }
}

// 10bc9aa0 regs: f stack: per selected block, the addresses (by symbol key) that reach it and, per call, the
// address-taken variables visible at it
void __fastcall PtInlComputeReachingAddresses(FUNC* f)
{
    GRNODE* g;
    SBV* tmp;
    int changed;

    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* bl = (BLOCK*)g;
        TUPLE* t;
        SBV* s;
        if ((g->flags & 1) == 0)
            continue;
        s = SbvCreate(8);
        for (t = bl->first; t != bl->end; t = t->u.h.next) {
            TUPLE* l;
            if ((t->u.h.iflags & 1) == 0)
                continue;
            for (l = t->u.instr.src; l != 0; l = l->u.h.next)
                if (l->u.h.kind == TK_DATAADDR
                    && (l->u.sym.u.sym->kind == SK_TMP || l->u.sym.u.sym->kind == SK_AUTO
                        || l->u.sym.u.sym->kind == SK_PARAM || l->u.sym.u.sym->kind == SK_TA))
                    SbvSetBit(l->u.sym.u.sym->base->key, s);
        }
        AT(bl, 0x44, SBV*) = s;
    }
    tmp = SbvCreate(8);
    do {
        changed = 0;
        for (g = f->fg->g.first; g != 0; g = g->next) {
            GREDGE* p;
            if ((g->flags & 1) == 0)
                continue;
            SbvFreeList(tmp);
            for (p = g->preds; p != 0; p = p->next_pred)
                if ((g->flags & 1) != 0)
                    SbvOr(tmp, AT(p->src, 0x44, SBV*));
            SbvOr(tmp, AT(g, 0x44, SBV*));
            if (PtInlSbvEqualInl(tmp, AT(g, 0x44, SBV*)) == 0) {
                SbvCopy(AT(g, 0x44, SBV*), tmp);
                changed = 1;
            }
        }
    } while (changed);
    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* bl = (BLOCK*)g;
        GREDGE* p;
        TUPLE* t;
        if ((g->flags & 1) == 0)
            continue;
        SbvFreeList(tmp);
        for (p = g->preds; p != 0; p = p->next_pred)
            if ((p->src->flags & 1) != 0)
                SbvOr(tmp, AT(p->src, 0x44, SBV*));
        for (t = bl->first; t != bl->end; t = t->u.h.next) {
            TUPLE* l;
            if ((t->u.h.iflags & 1) == 0)
                continue;
            if (t->u.h.kind == TK_CALL)
                AT(t, 0x24, SBV*) = PtInlSbvDup(tmp);
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_DATAADDR) {
                    if (l->u.sym.u.sym->kind == SK_TMP || l->u.sym.u.sym->kind == SK_AUTO
                        || l->u.sym.u.sym->kind == SK_PARAM || l->u.sym.u.sym->kind == SK_TA)
                        SbvSetBit(l->u.sym.u.sym->base->key, tmp);
                } else if ((l->u.h.kind == 5 || l->u.h.kind == 6) && AT(t, 0x24, SBV*) == 0) {
                    AT(t, 0x24, SBV*) = PtInlSbvDup(tmp);
                }
            }
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next)
                if ((l->u.h.kind == 5 || l->u.h.kind == 6) && AT(t, 0x24, SBV*) == 0)
                    AT(t, 0x24, SBV*) = PtInlSbvDup(tmp);
        }
    }
    SbvFreeList(tmp);
    SbvFree(tmp);
}

// 10bc9fc0 regs: t ecx: an instruction is a candidate for hoisting if it is a pure, call-free expression of
// unaliased locals
int __fastcall PtInlCodeMotionCand(TUPLE* t)
{
    TUPLE* l;
    unsigned long seen = 0;

    if ((t->u.h.iflags & 1) == 0 || t->u.h.kind == TK_CALL)
        return 0;
    for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
        SYM* s;
        if (l->u.h.kind != TK_SYM)
            return 0;
        s = l->u.sym.u.sym;
        if (s->kind != SK_TMP && s->kind != SK_AUTO && s->kind != SK_PARAM && s->kind != SK_TA)
            return 0;
        if (s->def != 0)
            return 0;
    }
    return PtInlCodeMotionCandTree(t, &seen) != 0;
}

// 10bca030 regs: t ecx, seen edx: the source tree of t has no side effects, calls or volatile reads, and at
// most one local is read
int __fastcall PtInlCodeMotionCandTree(TUPLE* t, unsigned long* seen)
{
    TUPLE* l;
    if (t->u.h.kind == TK_CALL)
        return 0;
    if (TupQuerySideEffectHelper(t, 1) != 0)
        return 0;
    for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == 1)
            return 0;
        if (((1 << l->u.h.kind) & 6) != 0 && l->u.sym.u.sym->def != 0
            && PtInlCodeMotionCandTree(l->u.sym.u.sym->def, seen) == 0)
            return 0;
        if (((1 << l->u.h.kind) & 0x60) != 0 && AT(l, 0x2c, TUPLE*) != 0 && AT(AT(l, 0x2c, TUPLE*), 8, u8) == TK_SYM) {
            SYM* s = AT(l, 0x2c, TUPLE*)->u.sym.u.sym;
            if (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA)
                return 0;
        }
        if (l->u.h.kind == TK_SYM) {
            SYM* s = l->u.sym.u.sym;
            if (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA) {
                unsigned long prev = (*seen)++;
                if (prev > 0)
                    return 0;
            }
        }
    }
    return 1;
}

// 10bca100 regs: t eax: all source leaves are constants or addresses
int __fastcall PtInlIsConstantExpr(TUPLE* t)
{
    TUPLE* l;
    for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
        unsigned bit = 1 << l->u.h.kind;
        if ((bit & 0x380) == 0 && (bit & 0x18) == 0)
            return 0;
    }
    return 1;
}

#define PTINL_MEMKEY ((unsigned)-2)     /* pseudo-symbol standing for all of memory in the use/def sets */

// set bit for sym s and every equivalent symbol of its object that overlaps it
static void PtInlSetOverlapping(SYM* s, SBV* set)
{
    SYM* m;
    for (m = s->base; m != 0; m = m->equivNext) {
        if (m == s || (s->offset < m->offset + m->size && m->offset < s->offset + s->size))
            SbvSetBit(m->key, set);
    }
}

// 10bca140 regs: t stack, use stack, def stack: add what instruction t reads to `use` and writes to `def`
// (dereferences and calls read/write PTINL_MEMKEY and every address-taken symbol)
__forceinline static void PtInlSetOverlappingI(SYM* s, SBV* set)
{
    SYM* m;
    for (m = s->base; m != 0; m = m->equivNext)
        if (m == s || (s->offset < m->offset + m->size && m->offset < s->offset + s->size))
            SbvSetBitInl(m->key, set);
}
void __fastcall PtInlGetInstrEffect(TUPLE* t, SBV* use, SBV* def)
{
    TUPLE* l;
    SBVITER it;
    unsigned k;

    if ((t->u.h.iflags & 1) == 0) {
        if (t->u.h.opcode == 0x2fb) {
            LISTNODE* n;
            for (n = AT(t, 0x20, LISTNODE*); n != 0; n = n->next) {
                SYM* m;
                for (m = AT(n->item, 0x10, SYM*)->base; m != 0; m = m->equivNext)
                    SbvSetBitInl(m->key, use);
            }
        }
        return;
    }
    for (l = AT(t, 0x2c, TUPLE*); l != 0; l = l->u.h.next) {
        if (l->u.h.kind == TK_SYM) {
            PtInlSetOverlappingI(l->u.sym.u.sym, use);
        } else if (l->u.h.kind == 5 || l->u.h.kind == 6) {
            for (k = SbvNextEx(AT(t, 0x24, SBV*), &it); k != (unsigned)-1; k = PtInlSbvNextExInl(&it)) {
                SYM* m;
                for (m = PtInlSymKeyToSymI(k); m != 0; m = m->equivNext)
                    SbvSetBitInl(m->key, use);
            }
            SbvSetBitGInl(PTINL_MEMKEY, use);
        }
    }
    for (l = AT(t, 0x28, TUPLE*); l != 0; l = l->u.h.next) {
        if (l->u.h.kind == TK_SYM) {
            PtInlSetOverlappingI(l->u.sym.u.sym, def);
        } else if (l->u.h.kind == 5 || l->u.h.kind == 6) {
            for (k = SbvNextEx(AT(t, 0x24, SBV*), &it); k != (unsigned)-1; k = PtInlSbvNextExInl(&it)) {
                SYM* m;
                for (m = PtInlSymKeyToSymI(k); m != 0; m = m->equivNext)
                    SbvSetBitInl(m->key, def);
            }
            SbvSetBitInl(PTINL_MEMKEY, def);
        }
    }
    if (t->u.h.kind == TK_CALL) {
        for (k = SbvNextEx(AT(t, 0x24, SBV*), &it); k != (unsigned)-1; k = PtInlSbvNextExInl(&it)) {
            SYM* m;
            for (m = PtInlSymKeyToSymI(k); m != 0; m = m->equivNext) {
                SbvSetBitInl(m->key, use);
                SbvSetBitInl(m->key, def);
            }
        }
        SbvSetBitInl(PTINL_MEMKEY, use);
        SbvSetBitInl(PTINL_MEMKEY, def);
    }
}

// 10bca800 regs: t ecx, defs stack: no symbol the expression reads is in `defs` (killed before here) and
// nothing in it is redefined
int __fastcall PtInlMovableExpr(TUPLE* t, SBV* a, SBV* defs)
{
    TUPLE* l;
    if (t->u.h.kind == TK_CALL)
        return 0;
    for (l = AT(t, 0x2c, TUPLE*); l != 0; l = l->u.h.next) {
        SYM* s = l->u.sym.u.sym;
        SYM* m;
        for (m = s->base; m != 0; m = m->equivNext) {
            if (m == s || (m->offset < s->offset + s->size && s->offset < m->offset + m->size))
                if (SbvTestBitCInl(a, m->key))
                    return 0;
        }
    }
    return PtInlRedefdExpr(t, defs) == 0;
}

// 10bca8c0 regs: t stack, defs edx: does the expression read something in `defs`?
int __fastcall PtInlRedefdExpr(TUPLE* t, SBV* defs)
{
    TUPLE* l;
    if (t->u.h.kind == TK_CALL)
        return 1;
    for (l = AT(t, 0x2c, TUPLE*); l != 0; l = l->u.h.next) {
        SYM* s = l->u.sym.u.sym;
        SYM* m;
        for (m = s->base; m != 0; m = m->equivNext) {
            if (m == s || (m->offset < s->offset + s->size && s->offset < m->offset + m->size))
                if (SbvTestBitInl(defs, m->key))
                    return 1;
        }
    }
    return PtInlRedefdTree(t, defs);
}

// 10bca970 regs: t ecx, defs edx: the same test over the nested operand trees
__forceinline static SYM* PtInlSymKeyToSymT(u32 key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}
int __fastcall PtInlRedefdTree(TUPLE* t, SBV* defs)
{
    TUPLE* l;
    if (t->u.h.kind == TK_CALL)
        return 1;
    for (l = AT(t, 0x28, TUPLE*); l != 0; l = l->u.h.next) {
        if (((1 << l->u.h.kind) & 6) != 0 && l->u.sym.u.sym->def != 0) {
            if (PtInlRedefdTree(l->u.sym.u.sym->def, defs) != 0)
                return 1;
            continue;
        }
        switch (l->u.h.kind) {
        case TK_REG:
            if (AT(AT(l, 0x18, void*), 4, u8) == 1)
                return 1;
            break;
        case TK_SYM: {
            SYM* s = l->u.sym.u.sym;
            SYM* m;
            if (s->kind != SK_TMP && s->kind != SK_AUTO && s->kind != SK_PARAM && s->kind != SK_TA
                && SbvTestBit(defs, PTINL_MEMKEY))
                return 1;
            for (m = s->base; m != 0; m = m->equivNext)
                if (m == s || (m->offset < s->offset + s->size && s->offset < m->offset + m->size))
                    if (SbvTestBit(defs, m->key))
                        return 1;
            break;
        }
        case 5:
        case 6: {
            SBVITER it;
            unsigned q;
            if (SbvTestBit(defs, PTINL_MEMKEY))
                return 1;
            for (q = SbvNextEx(AT(t, 0x24, SBV*), &it); q != (unsigned)-1; q = PtInlSbvNextExInl(&it)) {
                SYM* m;
                for (m = PtInlSymKeyToSymT(q); m != 0; m = m->equivNext)
                    if (SbvTestBitInl(defs, m->key))
                        return 1;
            }
            break;
        }
        }
    }
    return 0;
}

// 10bcabe0 regs: t ecx, blk edx, stop stack: copy expression t into the first block along each path out of blk
// that is either outside the cut (flag 2) or is the cut's boundary block
void __fastcall PtInlCopyExprToAllSuccs(TUPLE* t, BLOCK* blk, BLOCK* stop)
{
    GREDGE* e;
    __int64 pad;
    pad = 0;
    (void)pad;
    for (e = blk->n.succs; e != 0; e = e->next_succ) {
        unsigned fl = e->dst->flags;
        if ((fl & 2) == 0 && ((fl & 1) == 0 || blk != stop)) {
            if ((fl & 1) != 0)
                PtInlCopyExprToAllSuccs(t, (BLOCK*)e->dst, stop);
        } else {
            PtInlCopyExprOneBlock(t, (BLOCK*)e->dst);
        }
    }
}

// 10bcac40 regs: t eax, blk ebx: insert a unique copy of t's expression tree at the top of blk
void __fastcall PtInlCopyExprOneBlock(TUPLE* t, BLOCK* blk)
{
    TUPLE* saved;
    TUPLE* copy;
    TUPLE* c;
    TUPLE* anchor;
    TUPLE* after;

    SduMoveExpr(t);
    {
        TUPLE* top = SduTreeTop(t);
        saved = t->u.h.next;
        t->u.h.next = 0;
        copy = TupCopyUniqueList(*(TUPLE**)top);
        t->u.h.next = saved;
    }
    for (c = copy; c != 0; c = c->u.h.next)
        if ((c->u.h.iflags & 1) != 0 && AT(c, 0x24, SBV*) != 0)
            if ((blk->n.flags & 1) != 0)
                AT(c, 0x24, SBV*) = SbvCreateFrom(AT(c, 0x24, SBV*));
            else
                AT(c, 0x24, SBV*) = 0;
    anchor = blk->first;
    if (anchor->u.h.next->u.h.kind == TK_LABEL)
        anchor = anchor->u.h.next;
    after = anchor->u.h.next;
    c = copy;
    anchor->u.h.next = copy;
    copy->u.ins.prev = anchor;
    if (after != 0) {
        for (; c->u.h.next != 0; c = c->u.h.next)
            ;
        c->u.h.next = after;
        after->u.ins.prev = c;
    }
}

// 10bcace0 regs: cmp eax, assertSet edx, blk stack, pred stack: after a compare of a local against a
// constant/local that decides a two-way branch out of the cut, assert the outcome at the top of each target
void __fastcall PtInlPropAssertion(TUPLE* cmp, SBV* set, BLOCK* blk, BLOCK* pred)
{
    unsigned dummy;
    TUPLE* br = TupFindUseSym(cmp, AT(AT(cmp, 0x2c, TUPLE*), 0x18, SYM*), &dummy);
    TUPLE* a;
    TUPLE* lhs;
    TUPLE* other;
    SYM* s;
    GREDGE* e;
    GREDGE* e1;
    GREDGE* e2;
    BLOCK* tTrue;
    BLOCK* tFalse;
    TUPLE* nt;

    if (br->u.h.kind != TK_BRANCH)
        return;
    if (AT(br, 0x30, void*) == 0 && br->u.h.opcode != 0x2c6) {
        unsigned op = br->u.h.opcode;
        if (op < 0x316 || op > 0x476 || op == 0x381 || op == 0x399 || op == 0x408 || op == 0x409)
            return;
    }
    if (blk->n.succs == 0 || blk->n.succs->next_succ == 0)
        return;
    a = AT(cmp, 0x28, TUPLE*);
    other = a->u.h.next;
    *(unsigned char*)&dummy = AT(br, 0xa, u8) & 0xf;
    if (a->u.h.kind == TK_SYM && a->u.sym.u.sym->def == 0 && (((1 << (other->u.h.kind & 0x1f)) & 0x398) != 0)) {
        lhs = a;
    } else {
        if (((1 << (a->u.h.kind & 0x1f)) & 0x398) == 0 || other->u.h.kind != TK_SYM)
            return;
        lhs = other;
        other = a;
        *(unsigned char*)&dummy = TupCCReverse[*(unsigned char*)&dummy];
    }
    s = lhs->u.sym.u.sym;
    if (SbvTestBit(set, s->key) != 0)
        return;
    if (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA
        || SbvTestBit(set, PTINL_MEMKEY) == 0) {
        SYM* m;
        for (m = s->base; m != 0; m = m->equivNext)
            if (m == s || (s->offset < m->offset + m->size && m->offset < s->offset + s->size))
                SbvSetBit(m->key, set);
        e1 = blk->n.succs;
        e2 = e1->next_succ;
        if (e2->dst != blk->n.next)
            { GREDGE* x = e1; e1 = e2; e2 = x; }                // e1: the other side, e2: toward blk
        tFalse = (BLOCK*)e1->dst;
        tTrue = (BLOCK*)e2->dst;
        if ((tFalse->n.flags & 1) == 0 && (tFalse->n.preds == 0 || tFalse->n.preds->next_pred == 0)) {
            TUPLE* p;
            nt = PtInlAssertExpr(lhs, other, *(unsigned char*)&dummy, blk);
            p = tFalse->first->u.h.next;
            nt->u.h.next = p;
            tFalse->first->u.h.next = nt;
            nt->u.ins.prev = tFalse->first;
            nt->u.h.next->u.ins.prev = nt;
        }
        if ((tTrue->n.flags & 1) == 0 && (tTrue->n.preds == 0 || tTrue->n.preds->next_pred == 0)) {
            TUPLE* p;
            nt = PtInlAssertExpr(lhs, other, TupCCInverse[*(unsigned char*)&dummy], blk);
            p = tTrue->first->u.h.next;
            if (p->u.h.kind == TK_LABEL) {
                nt->u.h.next = p->u.h.next;
                p->u.h.next = nt;
                nt->u.ins.prev = p;
                nt->u.h.next->u.ins.prev = nt;
            } else {
                nt->u.h.next = p;
                tTrue->first->u.h.next = nt;
                nt->u.ins.prev = tTrue->first;
                nt->u.h.next->u.ins.prev = nt;
            }
        }
    }
}

// 10bcaf20 regs: lhs eax, rhs stack, cc stack: build the assertion "lhs cc rhs" at a block head: an
// assignment when cc is "=="; otherwise a guarded compare that traps on the false case
__forceinline static TUPLE* PtInlIntConstInl(TY ty, int val)
{
    TUPLE* t = TupAlloc(7);
    t->u.h.opcode = 0x275;
    t->u.h.type = ty;
    AT(t, 0x18, int) = val;
    AT(t, 0x1c, int) = 0;
    return t;
}
TUPLE* __fastcall PtInlAssertExpr(TUPLE* lhs, TUPLE* rhs, unsigned char cc, BLOCK* blk)
{
    TUPLE* endt;
    TUPLE* guard;
    TUPLE* cmp;
    TUPLE* zero;
    TUPLE* one;
    TUPLE* q;
    TUPLE* br;
    TUPLE* br0;
    TY ty;

    if (cc == 1) {
        SYM* s = lhs->u.sym.u.sym;
        if (s->kind == SK_TMP || s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TA)
            return TupMakeUnary(OPASSIGN, lhs->u.h.type, lhs, rhs, (TUPINSERTFN)0, 0);
    }
    endt = TupAlloc(TK_BLOCK);
    endt->u.h.opcode = 0x2f3;
    AT(endt, 0x14, u16) = 0;
    ty = lhs->u.h.type;
    guard = TupAlloc(TK_EHINSTR);
    guard->u.h.iflags |= 1;
    guard->u.h.opcode = 0x2f0;
    guard->u.h.type = ty;
    AT(guard, 0x14, u16) = LineOffset;
    endt->u.h.next = guard;
    guard->u.ins.prev = endt;
    cmp = TupMakeTmpCompare(OPCMP, lhs->u.h.type, lhs, rhs, TupInsertBefore, guard);
    zero = PtInlIntConstInl(0x1004, 0);
    one = PtInlIntConstInl(0x1004, 1);
    q = TupMakeTmpQuestion(cc, 0x1004, cmp->u.instr.dst, one, zero, cc, TupInsertAfter, cmp);
    TupAppendSrc(br, q->u.instr.dst);
    br = TupAlloc(TK_EHINSTR);
    br0 = br;
    br->u.h.iflags |= 1;
    AT(br, 0x30, TUPLE*) = endt;
    br->u.h.opcode = 0x2ef;
    br->u.h.type = 0x1004;
    AT(br, 0x14, u16) = LineOffset;
    return br;
}

// 10bcb060 regs: entries eax, blk stack, f stack: a fresh block in front of an entry block of the remainder
// that collects the arcs coming from the cut
__forceinline static GREDGE* PtInlGrNewEdgeInl(GRAPH* g)
{
    GREDGE* ne = g->edge_free;
    if (ne == 0)
        return (GREDGE*)getmem(g->heap, g->edge_size);
    g->edge_free = ne->next_succ;
    return ne;
}
BLOCK* __fastcall PtInlNewEntryBlock(FUNC* f, BLOCKLIST* el)
{
    BLOCK* ent = el->block;
    BLOCK* nb;
    SBV* tmp;
    GREDGE* e;
    GREDGE* ne;
    GREDGE* nx;

    if (AT(ent->first, 0x14, u16) != 0) {
        LineOffset = AT(ent->first, 0x14, u16);
        LineNumber = f->baseLine + LineOffset;
    }
    nb = FgSplitBlock(f, (BLOCK*)ent->n.prev, ent->first);
    AT(nb, 0x48, SBV*) = SbvCreateFrom(AT(ent, 0x48, SBV*));
    SbvOr(AT(nb, 0x48, SBV*), AT(ent, 0x48, SBV*));
    tmp = SbvCreateInl(8);
    for (e = ent->n.preds; e != 0; e = nx) {
        nx = e->next_pred;
        if ((e->src->flags & 1) != 0) {
            PtInlRedirect(f, (ARC*)e, nb);
            SbvOr(tmp, AT(e->src, 0x3c, SBV*));
            SbvOr(tmp, AT(e->src, 0x44, SBV*));
        }
    }
    SbvAnd(AT(nb, 0x48, SBV*), tmp);
    SbvFreeList(tmp);
    SbvFree(tmp);
    ne = PtInlGrNewEdgeInl(&f->fg->g);
    ne->next_succ = nb->n.succs;
    ne->src = &nb->n;
    ne->dst = &ent->n;
    ne->next_pred = ent->n.preds;
    nb->n.succs = ne;
    ent->n.preds = ne;
    ((ARC*)ne)->count_valid = 0;
    ((ARC*)ne)->number = -1;
    return nb;
}

// 10bcb1a0 regs: blk ecx, a, b stack: when blk ends in a conditional branch both of whose arcs now lead to the
// same place, retarget the branch at the label of the other block
__declspec(noinline) void __fastcall PtInlRedirectDeadCondBranches(BLOCK* blk, BLOCK* a, BLOCK* b)
{
    TUPLE* t;
    TUPLE* prev;
    TUPLE* lab;

    if (blk->n.succs == 0 || blk->n.succs->next_succ != 0)
        return;
    for (t = b->first->u.h.next; t != 0 && t->u.h.kind != TK_BLOCK; t = t->u.h.next) {
        if (t->u.h.kind == TK_LABEL) {
            prev = TupFindPrevInstrBB(blk->end);
            if (prev == 0)
                return;
            if (((1 << prev->u.h.kind) & 0x140000) == 0)
                return;
            prev = FgIsTransferTarget(t, prev);
            if (prev == 0)
                return;
            lab = TupFindNextBB(a->first, TK_LABEL);
            if (lab == 0) {
                lab = FgMakeLabelInBlock((SSR*)newlabel(), a);
            }
            TupReplaceBranchTarget(prev, lab, 1);
            return;
        }
    }
}

// 10bcb240 regs: f stack, e stack, nb stack: make arc e (src -> dst) leave src for nb instead, rewriting the
// branch that reaches dst (or inserting a jump when src fell through)
void __fastcall PtInlRedirect(FUNC* f, ARC* e, BLOCK* nb)
{
    BLOCK* dst = (BLOCK*)e->e.dst;
    BLOCK* src;
    TUPLE* t;
    TUPLE* p;
    TUPLE* br;

    for (t = dst->first->u.h.next; t != 0 && t->u.h.kind != TK_BLOCK; t = t->u.h.next)
        if (t->u.h.kind == TK_LABEL) {
            src = (BLOCK*)e->e.src;
            for (p = src->end->u.ins.prev; p != 0; p = p->u.ins.prev) {
                if ((p->u.h.iflags & 1) != 0) {
                    if (((1 << p->u.h.kind) & 0x140000) != 0 && (br = FgIsTransferTarget(p, t)) != 0)
                        goto have_branch;
                    break;
                }
                if (p->u.h.kind == TK_BLOCK)
                    break;
            }
            if (src->n.succs != &nb->n) {
                BLOCK* ft = FgBreakFallThrough(src, dst, src->end->u.ins.prev, f);
                if ((e->e.src->flags & 1) != 0)
                    ft->n.flags |= 1;
                if ((e->e.src->flags & 2) != 0)
                    ft->n.flags |= 2;
                br = FgIsTransferTarget(TupFindPrevInstrBB(ft->end), t);
have_branch:
                for (t = nb->first->u.h.next; t != 0 && t->u.h.kind != TK_BLOCK; t = t->u.h.next)
                    if (t->u.h.kind == TK_LABEL)
                        goto have_label;
                t = FgMakeLabelInBlock((SSR*)newlabel(), nb);
have_label:
                TupReplaceBranchTarget(br, t, 1);
            }
            break;
        }
    FgChangeSink(e, nb, f);
}

