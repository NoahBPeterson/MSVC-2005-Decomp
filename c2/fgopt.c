// c2.dll fgopt.obj (x86\fgopt.c): flow-graph optimizations on the tuple stream: tail recursion elimination, early tail
// duplication, return-value merging, label/branch coalescing, jump-to-jump and jcc fixes, dead code after branches,
// tail/head merging (common code hoisting and sinking through small DAGs), loop inversion, compare merging,
// code motion of single-use blocks, simple compare folding and epilog merging.
// First draft (see fgopt.md): functions are in the original's address order; each carries its VA.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"fgopt.c"

/* ---- il.h: tuple access shorthands used throughout this module ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define IS_INSTR(t) (((t)->u.h.iflags & 1) != 0)
#define IS_NONLOCAL(t) (((t)->u.h.iflags & 8) != 0)         // iflags bit3: non-local branch
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TCC(t)      (((CCBITS*)&(t)->u.h.type)->cc)         // TK_BRANCH condition code
#define LINE(t)     ((t)->u.ins.line)
#define TBLK(t)     ((t)->u.ins.x24.bb)                     // instruction: owning block
#define LBLSSR(t)   ((SSR_LABEL*)(t)->u.sym.u.ssr)          // TK_CODEADDR leaf -> label SSR
#define BR_TARGET(br)  (LBLSSR(SRC(br))->tuple)             // the TK_LABEL a branch jumps to
#define LABEL_REFS(l)  ((l)->u.label.refs)                  // TK_BRLIST chain of referencing branches
#define LABEL_SSR_(l)  ((l)->u.ins.x24.label)
#define LABEL_FLAGS(s) SSR_FIELD(s, 0x43, u32)               // SSR_LABEL +0x43: bit0 user label, bit2 (merge target)
#define R_FLAGS_ 117                                         // RegSym[117]: the flags register
#define LABEL_SUBCLS(s) SSR_FIELD(s, 0x31, u8)
#define LABEL_USER 1
#define LABEL_FLAG4 4
#define LBL_NREFS(l)   (LABEL_SSR_(l)->refCount)
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)
#define LASTBLK(f)  ((BLOCK*)(f)->fg->g.last)
#define NEXTBLK(b)  ((BLOCK*)(b)->n.next)
#define PREVBLK(b)  ((BLOCK*)(b)->n.prev)
#define BLK_LABEL_START(b) ((b)->first)                    // [first, end) as in BLOCK
// the four WVM branch opcodes that stay unconditional: 0x381, 0x399, 0x408, 0x409 (see globlopt.c IS_CBRANCH)
#define IS_CBRANCH(b) ((b)->u.br.ccsetters || OPC(b) == 0x2c6 \
    || (OPC(b) > 0x315 && OPC(b) < 0x477 && OPC(b) != 0x381 && OPC(b) != 0x399 && OPC(b) != 0x408 && OPC(b) != 0x409))
// unconditional jump (OPGOTO and the WVM gotos)
#define IS_GOTO(t)   (K(t) == TK_BRANCH && !IS_CBRANCH(t))
// goto whose target is an ordinary label with a tuple
#define GOTO_TO_LABEL(t) (K(SRC(t)) == TK_CODEADDR && LBLSSR(SRC(t))->cls == 3 && BR_TARGET(t) != 0)
// probes and non-significant pragmas the flow code steps over (OPPROBE; pragma other than 0x2fa/0x2fb)
#define SKIPPABLE(t) ((K(t) == TK_EHINSTR && OPC(t) == OPPROBE) || (K(t) == TK_PRAGMA && OPC(t) != 0x2fa && OPC(t) != 0x2fb))
// kinds: call 0xf, return 0x10, switch 0x14, entry 0x18, exit 0x19, block 0x1a, label 0x1b
#define ENDS_RUN_COND(t) (K(t) == TK_BRANCH && IS_CBRANCH(t))
#define KMASK_BRANCH_SWITCH 0x140000u                        // (1 << kind) test: TK_BRANCH | TK_SWITCH [C]
// FUNC fields (il.h)
#define FUNCF_NORECURSE 0x00000100u                          // FUNC.flags bit 8 [I meaning]
#define FUNC_ENTRYFLAGS(f) ((f)->entry->flags)               // SSR_FUNC.flags (0x20): 0x1000 __try
#define SSRF_TRY 0x1000
// the unconditional jump opcode: OPGOTO (0x2c0) under WVM, the x86 jmp (0x10) otherwise
#define JMP_OPC (Wvm_flag ? 0x2c0 : 0x10)
/* ---- c2.h "fgopt.obj" block: globals (VA in the comment) ---- */

// ---- c2.h misc

/* file statics (fgopt.obj data) */
int FChangeExitGotos;
int FCantMergeStackRef;
TUPLE* FgFixJccToJcc_tupJccLast;
TUPLE* FgFixJccToJcc_tupTargLast;

// unlink t from the stream, leaving it floating (the original's inline delink; TupUnlink)
#define FG_UNLINK(t) do { TUPLE *p_ = PREV(t), *n_ = NEXT(t); if (p_) NEXT(p_) = n_; if (n_) PREV(n_) = p_; NEXT(t) = 0; PREV(t) = 0; } while (0)
// delink t and free it (the stream keeps its neighbours' links)
#define FG_DELETE(t) do { NEXT(PREV(t)) = NEXT(t); PREV(NEXT(t)) = PREV(t); TupFree(t); } while (0)

/* ---- the ready list of a merge DAG (DAGNODE.n.post_next = next, n.u14.dfo_next = prev; head/tail in the graph) ---- */
#define DNEXT(x) ((DAGNODE*)(x)->n.post_next)
#define DPREV(x) ((DAGNODE*)(x)->n.u14.dfo_next)
#define DHEAD(x) ((DAGNODE*)(x)->g.post_first)
#define DTAIL(x) ((DAGNODE*)(x)->g.dfo_first)
// take a node out of a graph's ready list
static __forceinline void DagReadyRemove(FGDAGGRAPH* g, DAGNODE* n)
{
    if ((DAGNODE*)g->g.post_first == n)
        g->g.post_first = n->n.post_next;
    else
        DPREV(n)->n.post_next = n->n.post_next;
    if ((DAGNODE*)g->g.dfo_first == n)
        g->g.dfo_first = n->n.u14.dfo_next;
    else
        DNEXT(n)->n.u14.dfo_next = n->n.u14.dfo_next;
}
// the pair of statements the original repeats for every tuple it moves out of a DAG: put the node's tuple before the
// anchor (or `deflt` the first time), remember it as the new anchor, carry its user labels along
static __forceinline int DagMoveOut(FGDAGGRAPH* g, DAGNODE* n, TUPLE* deflt)
{
    TUPLE* t = n->tup;
    TUPLE* oldprev = PREV(t);
    TupMoveBefore(t, g->anchor ? g->anchor : deflt);
    g->anchor = n->tup;
    return FgDagMoveUserLabels(oldprev, n->tup, 0);
}

// 10b2aed0: tail recursion elimination for the whole function
unsigned char __fastcall FgEliminateTailRecursions(FUNC* f)
{
    if (f->retSym == 0 && !(f->flags & FUNCF_NORECURSE)
        && ((f->flags & FUNCF_EHS) || !(f->flags & FUNCF_EH20))
        && !(FUNC_ENTRYFLAGS(f) & SSRF_TRY))
        return FgEliminateTailRecursionsInPredecessors(f, LASTBLK(f));
    return 0;
}

// 10b2af10: does the block hold nothing but a label and/or a goto (probes and pragmas aside)?
unsigned char __fastcall FgBlockHasOnlyFlow(BLOCK* b)
{
    TUPLE* first;
    TUPLE* last;

    for (first = NEXT(b->first); first && SKIPPABLE(first); first = NEXT(first))
        ;
    for (last = PREV(b->end); last && SKIPPABLE(last); last = PREV(last))
        ;
    if (first == last) {
        if (K(first) == TK_LABEL)
            return 1;
    } else if (K(first) == TK_LABEL && K(last) == TK_BRANCH && IS_GOTO(last)) {
        for (first = NEXT(first); first && SKIPPABLE(first); first = NEXT(first))
            ;
        if (first == last)
            return 1;
    }
    return 0;
}

// 10b2b030: try every predecessor of the block (the exit block first)
unsigned char __fastcall FgEliminateTailRecursionsInPredecessors(FUNC* f, BLOCK* b)
{
    GREDGE* e = b->n.preds;
    unsigned r = 0;

    while (e != 0) {
        GREDGE* next = e->next_pred;
        r |= FgEliminateTailRecursionInBlock(f, (BLOCK*)e->src);
        e = next;
    }
    return r & 1;
}

// 10b2b070: a block ending in `call self; [ret]; [goto exit]` becomes a jump to the top of the function
#pragma inline_depth(0)
unsigned char __fastcall FgEliminateTailRecursionInBlock(FUNC* f, BLOCK* b)
{
    TUPLE* jmp = 0;         // the goto to the exit block, removed afterwards
    TUPLE* retTup = 0;      // the return tuple following the call, removed afterwards
    TUPLE* t;
    TUPLE* call;

    if (FgBlockHasOnlyFlow(b))
        return FgEliminateTailRecursionsInPredecessors(f, b);
    for (t = PREV(b->end); t && SKIPPABLE(t); t = PREV(t))
        ;
    call = t;
    if (K(call) == TK_BRANCH && !IS_CBRANCH(call)) {
        jmp = call;
        for (call = PREV(call); call && SKIPPABLE(call); call = PREV(call))
            ;
    }
    if (K(call) != TK_CALL) {
        TUPLE* d;
        TUPLE* s;

        if (K(call) != TK_RETURN)
            return 0;
        for (t = PREV(call); t && SKIPPABLE(t); t = PREV(t))
            ;
        if (K(t) != TK_CALL)
            return 0;
        // the return must hand back exactly what the call produced
        d = DST(t);
        if (d == 0)
            return 0;
        s = SRC(call);
        if (s == 0)
            return 0;
        if (!((1 << K(d)) & TK_SYMREF_MASK) || !((1 << K(s)) & TK_SYMREF_MASK))
            return 0;
        if (d->u.reg.sym != s->u.reg.sym)
            return 0;
        if (d->u.reg.sym->kind != SK_TMP)
            return 0;
        retTup = call;
        call = t;
    } else
        call = t;
    if (K(SRC(call)) == TK_CODEADDR && (SSR*)SRC(call)->u.sym.u.ssr == (SSR*)f->entry
        && FgConvertTailRecursionToLoop(f, b, call) == 1) {
        if (retTup) {
            FG_DELETE(retTup);
        }
        if (jmp) {
            TupFreeList(jmp->u.br.ccsetters);
            jmp->u.br.ccsetters = 0;
            TupRemove(jmp);
        }
        return 1;
    }
    return 0;
}

// 10b2b270: replace the self-call by assignments to the formals and a jump to the first block after the prolog
// TupAlloc with the size fixed per call site and FgAddArc, inlined here as in the original.
#define FG_TUPALLOC32(k) TupAllocInl32(k)
#define FG_TUPALLOC48(k) TupAllocInl48(k)
#define FG_TUPALLOC56(k) TupAllocInl56(k)
__forceinline static TUPLE* TupAllocInl32(unsigned char kind)
{
    TUPLE* t = TupSizeFreeList[32];
    if (t) {
        TupSizeFreeList[32] = t->u.h.next;
    } else if ((t = TupSizeFreeList[36]) != 0) {
        TupSizeFreeList[36] = t->u.h.next;
        memset(t, 0, 32);
    } else {
        t = (TUPLE*)getmem(0, 32);
        t->u.h.kind = kind;
        return t;
    }
    t->u.h.kind = kind;
    return t;
}
__forceinline static TUPLE* TupAllocInl48(unsigned char kind)
{
    TUPLE* t = TupSizeFreeList[48];
    if (t) {
        TupSizeFreeList[48] = t->u.h.next;
    } else if ((t = TupSizeFreeList[52]) != 0) {
        TupSizeFreeList[52] = t->u.h.next;
        memset(t, 0, 48);
    } else {
        t = (TUPLE*)getmem(0, 48);
        t->u.h.kind = kind;
        return t;
    }
    t->u.h.kind = kind;
    return t;
}
__forceinline static TUPLE* TupAllocInl56(unsigned char kind)
{
    TUPLE* t = TupSizeFreeList[56];
    if (t) {
        TupSizeFreeList[56] = t->u.h.next;
    } else if ((t = TupSizeFreeList[60]) != 0) {
        TupSizeFreeList[60] = t->u.h.next;
        memset(t, 0, 56);
    } else {
        t = (TUPLE*)getmem(0, 56);
        t->u.h.kind = kind;
        return t;
    }
    t->u.h.kind = kind;
    return t;
}
__forceinline static TUPLE* TupAllocInl60(unsigned char kind)
{
    TUPLE* t = TupSizeFreeList[60];
    if (t) {
        TupSizeFreeList[60] = t->u.h.next;
    } else if ((t = TupSizeFreeList[64]) != 0) {
        TupSizeFreeList[64] = t->u.h.next;
        memset(t, 0, 60);
    } else {
        t = (TUPLE*)getmem(0, 60);
        t->u.h.kind = kind;
        return t;
    }
    t->u.h.kind = kind;
    return t;
}
__forceinline static TUPLE* TupAllocInl24(unsigned char kind)
{
    TUPLE* t = TupSizeFreeList[24];
    if (t) {
        TupSizeFreeList[24] = t->u.h.next;
    } else if ((t = TupSizeFreeList[28]) != 0) {
        TupSizeFreeList[28] = t->u.h.next;
        memset(t, 0, 24);
    } else {
        t = (TUPLE*)getmem(0, 24);
        t->u.h.kind = kind;
        return t;
    }
    t->u.h.kind = kind;
    return t;
}
// TupMakeBranch with its TupAlloc/TupAddToBranchList/TupFinishInstr/TupInsertBefore all inlined.
__forceinline static TUPLE* TupMakeBranchInl(unsigned opcode, unsigned char cc, TUPLE* target, TUPLE* where)
{
    TUPLE* t = TupAllocInl60(TK_BRANCH);
    ((CCBITS*)&t->u.h.type)->cc = cc;
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    if (target->u.h.kind == TK_LABEL) {
        TUPLE* n = TupAllocInl24(TK_BRLIST);
        n->u.brl.tup = t;
        if (!target->u.label.refs)
            target->u.label.refs = n;
        else
            target->u.label.refs->u.brl.tail->u.h.next = n;
        target->u.label.refs->u.brl.tail = n;
        target->u.ins.x24.label->refCount++;
        n = TupAllocInl32(TK_CODEADDR);
        n->u.h.opcode = OPINTERNAL;
        n->u.sym.u.ssr = (SSR*)target->u.ins.x24.label;
        target = n;
    }
    if (TKBIT(target) & TK_LEAF_MASK) {
        if (target->u.leaf.lflags & 0x10)
            target = TupCopy(target);
        target->u.leaf.lflags |= 0x10;
    }
    t->u.instr.src = target;
    if (opcode >= 0x2c1 && (opcode <= 0x2c8 || opcode == 0x408))
        t->u.h.iflags |= 8;
    TupAppendSrcInstrMemRefRegs(t);
    {   // TupInsertBefore(where, t)
        TUPLE* a = where;
        t->u.ins.prev = a->u.ins.prev;
        a->u.ins.prev = t;
        t->u.h.next = a;
        t->u.ins.prev->u.h.next = t;
    }
    t->u.ins.line = LineOffset;
    return t;
}
__forceinline static ARC* FgAddArcInl(FUNC* f, BLOCK* src, BLOCK* dst)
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
#pragma inline_depth(255)
unsigned char __fastcall FgConvertTailRecursionToLoop(FUNC* f, BLOCK* b, TUPLE* call)
{
    TUPLE* entry;
    TUPLE* formal;          // current formal parameter leaf (the TK_ENTRY's list)
    TUPLE* arg;             // current argument leaf of the call
    BLOCK* nb;              // the block after the entry block
    TUPLE* lab;
    TUPLE* fm;

    for (entry = NEXT(FIRSTBLK(f)->first); entry && K(entry) != TK_ENTRY; entry = NEXT(entry))
        ;
    formal = (TUPLE*)entry->u.ins.x24.formals;
    // the argument leaves are the call's sources after the target; they must match the formals one for one
    fm = formal;
    for (arg = NEXT(SRC(call)); arg != 0; arg = NEXT(arg)) {
        if (fm == 0)
            break;
        if (K(arg) == TK_SYMSET)
            break;
        if (FWvmSafe != 0 && (fm->u.sym.u.sym->fl5 & 1) != 0)
            return 0;
        if ((arg->u.leaf.lflags & 0x20) == 0) {
            TY ty = arg->u.h.type;

            if ((ty >> 12) == 6 || (ty >> 12) == 7) {
                // a block argument produced by intrinsic 0xdf cannot be assigned in place
                TUPLE* v = SRC(arg->u.reg.sym->def);
                TUPLE* d;

                if (((1 << K(v)) & TK_SYMREF_MASK) && (d = v->u.reg.sym->def) != 0
                    && K(d) == TK_INTRINSIC && d->u.intrin.intrin == 0xdf)
                    break;
            }
            fm = NEXT(fm);
        }
    }
    if (arg == 0 || fm != 0) {
        if (fm != 0)
            return 0;
    }
    // leftover arguments must be memory sets; a local or parameter that a pointer may point at blocks the transform
    if (arg != 0) {
        if (K(arg) != TK_SYMSET)
            return 0;
        for (; arg != 0; arg = NEXT(arg)) {
            if (K(arg) == TK_SYMSET) {
                unsigned pas = arg->u.set.value;
                PASNODE* n;
                PASNODE* outer = 0;

                if (pas >= NextPasIndex)
                    pas = PASMap[pas - NextPasIndex].pas;
                n = PointsAtSets[pas];
                while (n != 0) {
                    PASNODE* cur = n;
                    SYM* s = n->sym;

                    if (s->kind == SK_12) {          // a nested list
                        cur = (PASNODE*)s->pasList;
                        outer = n;
                        if (cur == 0) {
                            n = n->next;
                            continue;
                        }
                        s = cur->sym;
                    }
                    if (s->kind == SK_AUTO || s->kind == SK_PARAM)
                        return 0;
                    n = cur->next;
                    if (n == 0 && outer != 0) {
                        n = outer->next;
                        outer = 0;
                    }
                }
            }
        }
    }
    if (PogoFlag != 0) {
        int* p = (int*)call->u.ins.x20.pogo;        // the call site's counts record
        u32* cnt;

        if (p == 0)
            return 0;
        PogoCurCallSite = (void*)p[0];
        cnt = (u32*)SSR_FIELD(PogoCurCallSite, 0x1c, char*) + (p[2] + *((u8*)p + 0x48) * 2) * 2;
        if ((cnt[0] & cnt[1]) == 0xffffffffu
            || ((*((u8*)p + 0x4a) & 0x10) != 0 && ((u32)p[0x10] & (u32)p[0x11]) == 0xffffffffu)) {
            PogoPrint(0, "WRN:\tTail recursion elimination suppressed for call number %d\n", p[2]);
            return 0;
        }
    }
    if (LINE(call) != 0) {
        LineOffset = LINE(call);
        LineNumber = f->baseLine + LineOffset;
    }
    // each argument: tmp = value; later (before the call) formal = tmp, so all values are read before any formal changes
    for (arg = NEXT(SRC(call)); arg != 0 && K(arg) != TK_SYMSET; arg = NEXT(arg)) {
        if ((arg->u.leaf.lflags & 0x20) == 0) {
            TY ty = formal->u.h.type;
            TUPLE* def = arg->u.reg.sym->def;       // the assignment that produced the argument value
            SYM* tmp = SymMakeTmpReg(ty);
            TUPLE* tl = FG_TUPALLOC32(TK_SYM);

            tl->u.h.opcode = OPLOCAL;
            tl->u.h.type = ty;
            tl->u.sym.u.sym = tmp;
            tmp->fl7 |= 4;
            if ((ty >> 12) == 6 || (ty >> 12) == 7) {
                TUPLE* sz = FG_TUPALLOC32(TK_ICONST);   // the block's size as a constant leaf

                sz->u.leaf.lflags |= 0x10;
                sz->u.h.opcode = OPICONST;
                sz->u.h.type = 0x1004;
                sz->u.icon.value = formal->u.h.type & 0xfff;
                if (Wvm_flag == 0) {
                    TupMakeMbUnary(OPMBASSIGN, ty, tl, SRC(def), sz, TupInsertBefore, def);
                    TupMakeMbUnary(OPMBASSIGN, ty, formal, tl, sz, TupInsertBefore, call);
                } else {
                    TUPLE* v = SRC(def);
                    TUPLE* d;

                    if ((SSR_FIELD(formal->u.sym.u.sym->base->ssr, 0x20, u32) & 0x2000000) != 0)
                        WvmPromoteStructTemp(tl, SSR_FIELD(formal->u.sym.u.sym->base->ssr, 0x4f, CORSIG*));
                    if (((1 << K(v)) & TK_SYMREF_MASK) && (d = v->u.reg.sym->def) != 0 && K(d) == TK_INTRINSIC
                        && d->u.intrin.intrin == 0x21b) {
                        // the struct temp comes from a helper intrinsic: pass its address instead
                        TUPLE* al = FG_TUPALLOC32(TK_SYM);

                        al->u.h.opcode = OPLOCAL;
                        al->u.h.type = TyPtrType;
                        al->u.sym.u.sym = tl->u.sym.u.sym;
                        al = TupMakeTmpUnary(OPARG, TyPtrType, al, TupInsertBefore, d);
                        TupInsertBeforeSrc(d, SRC(d), DST(al));
                        d->u.intrin.intrin = 0x21c;
                        TupRemoveDst(d, DST(d));
                    } else
                        TupMakeMbUnary(OPMBASSIGN, ty, tl, v, sz, TupInsertBefore, def);
                    TupMakeMbUnary(OPMBASSIGN, ty, formal, tl, sz, TupInsertBefore, call);
                }
                TupFree(sz);
            } else {
                TupMakeUnary(ty != arg->u.h.type ? OPCONVERT : OPASSIGN, ty, tl, SRC(def), TupInsertBefore, def);
                TupMakeUnary(OPASSIGN, ty, formal, tl, TupInsertBefore, call);
            }
            FG_DELETE(def);
            formal = NEXT(formal);
        }
    }
    // the call block no longer reaches the exit block
    GrDeleteEdge(&f->fg->g, b->n.succs);
    // the block after the entry block starts at a label, made here if it has none
    nb = (BLOCK*)((GREDGE*)FIRSTBLK(f)->n.succs)->dst;
    lab = NEXT(nb->first);
    if (K(lab) != TK_LABEL) {
        SSR_LABEL* ls = newlabel();

        lab = FG_TUPALLOC56(TK_LABEL);
        lab->u.h.opcode = OPLABEL;
        lab->u.ins.x24.label = ls;
        ls->tuple = lab;
        LINE(lab) = 0;
        TupInsertAfter(nb->first, lab);
        lab->u.ins.x20.bb = nb;
        LINE(lab) = LINE(nb->first);
    }
    // pragmas following the call move before it, so they precede the new jump
    while (K(NEXT(call)) == TK_PRAGMA)
        TupMoveBefore(NEXT(call), call);
    TupMakeBranchInl(0x2c0, 0, lab, call);
    PREV(call)->u.ins.line = (u16)LineOffset;
    if (PogoFlag != 0)
        PogoFgHandleTRE(call, 0, (TUPLE*)FIRSTBLK(f)->n.next);
    FG_DELETE(call);
    FgAddArcInl(f, b, nb);
    return 1;
}
#pragma inline_depth(0)

// 10b2bad0: copy a tiny return block into every predecessor (speed only)
void __fastcall FgEarlyTailDup(FUNC* f)
{
    BLOCK* retb;
    TUPLE* lab;
    TUPLE* t;
    TUPLE* scan;
    GREDGE* e;
    int n = 0;          // instructions in the code to copy
    int npreds;
    TUPLE* tail;
    TUPLE* lastT;
    int limit;

    if (Speed == 0)
        return;
    retb = PREVBLK(LASTBLK(f));
    lab = TupFindPrevLabelOrInstrBB(LASTBLK(f)->first);
    if (lab != 0) {
        TUPLE* r;

        for (r = lab->u.label.refs; r != 0; r = NEXT(r))
            if (OPC(r->u.brl.tup) != 0x2c6)
                return;
    }
    // the first instruction or label of the block before the exit
    t = NEXT(retb->first);
    if (t == 0)
        return;
    while (!IS_INSTR(t) && K(t) != TK_LABEL) {
        if (K(t) == TK_BLOCK)
            return;
        t = NEXT(t);
        if (t == 0)
            return;
    }
    if (K(t) != TK_LABEL)
        return;
    if ((1 << K(TupFindPrevLabelOrInstrBB(t))) & KMASK_BRANCH_SWITCH)
        return;
    while (K(t) == TK_LABEL)
        t = NEXT(t);
    scan = t;
    if (K(scan) == TK_BLOCK)
        return;
    // count the instructions up to the end of the block; calls, asm and PGO probes stop the copy
    while (K(scan) != TK_CALL && !(K(scan) == TK_TUPLIST && OPC(scan) == OPASM)
           && !(PogoFlag != 0 && K(scan) == TK_EHINSTR && OPC(scan) == OPPROBE)) {
        if (IS_INSTR(scan) && OPC(scan) != OPSIDEEFFECT)
            n++;
        scan = NEXT(scan);
        if (K(scan) == TK_BLOCK)
            goto found;
    }
    return;
found:
    if (n == 0 || n > 2)
        return;
    // empty predecessor blocks are merged away first
    for (e = retb->n.preds; e != 0;) {
        GREDGE* nx = e->next_pred;
        BLOCK* sb = (BLOCK*)e->src;

        if (NEXT(sb->first) == sb->end)
            FgMergeBlock(f, sb, NEXTBLK(sb));
        e = nx;
    }
    npreds = 0;
    for (e = retb->n.preds; e != 0; e = e->next_pred) {
        BLOCK* sb = (BLOCK*)e->src;
        TUPLE* l = PREV(sb->end);

        if (l != 0) {
            while (!IS_INSTR(l) && K(l) != TK_LABEL) {
                if (K(l) == TK_BLOCK || (l = PREV(l)) == 0)
                    goto counted;
            }
            if (IS_NONLOCAL(l) || K(l) == TK_SWITCH)
                return;
        }
counted:
        sb->n.flags &= ~1u;
        npreds++;
    }
    limit = (Speed != 0) + 1;
    if (npreds * n > limit * 4)
        return;
    // cut the code [t .. before the block's last tuple] out as a list
    lastT = PREV(retb->end);
    NEXT(PREV(t)) = lastT;
    NEXT(PREV(lastT)) = 0;
    tail = PREV(lastT);
    PREV(lastT) = PREV(t);
    PREV(t) = 0;
    (void)tail;
    for (;;) {
        TUPLE* at;
        TUPLE* copy;
        TUPLE* after;
        BLOCK* sb;
        TUPLE* l;

        e = retb->n.preds;
        while (e != 0 && (((BLOCK*)e->src)->n.flags & 1))
            e = e->next_pred;
        if (e == 0)
            return;
        sb = (BLOCK*)e->src;
        l = PREV(sb->end);
        while (l != 0 && !IS_INSTR(l) && K(l) != TK_LABEL && K(l) != TK_BLOCK)
            l = PREV(l);
        if (sb == PREVBLK(retb)) {
            if (l != 0 && K(l) == TK_BRANCH && IS_CBRANCH(l))
                sb = FgInsertAirlockBlock((ARC*)e, f, sb, retb);
            at = PREV(sb->end);
        } else if (l != 0 && K(l) == TK_BRANCH && !IS_CBRANCH(l)) {
            at = PREV(l);
        } else {
            BLOCK* ab = FgInsertSafeAirlockBlock2(f, (ARC*)e, sb, retb, 0);

            sb = ab;
            at = NEXT(ab->first);
            if (K(at) != TK_LABEL)
                at = PREV(at);
        }
        npreds--;
        copy = (npreds != 0) ? TupCopyUniqueList(t) : t;
        after = NEXT(at);
        NEXT(at) = copy;
        PREV(copy) = at;
        if (after != 0) {
            TUPLE* last = copy;

            while (NEXT(last) != 0)
                last = NEXT(last);
            NEXT(last) = after;
            PREV(after) = last;
        }
        sb->n.flags |= 1;
    }
}

// 10b2be20: when several `return expr; goto L` pairs end in the same instructions, share the common tail through one
// temp (`tmp = expr` in each, one `return tmp` after the shared code). Non-speed only.
void __fastcall FgReturnValueMerge(FUNC* f)
{
    unsigned short ty;
    TUPLE* t;

    if (PogoFlag == 1)
        return;
    ty = SSR_FIELD(f->entry, 0x37, u32) & 0x1f;      // the function's FE base type
    if (ty == 7)
        ty = 0x8000;
    else if (ty == 0xc)
        ty = 0x3004;
    else
        ty = p2type(ty, SSR_FIELD(f->entry, 0x3c, u32)) & 0xffff;
    if (!(((ty >> 12) != 6 && (ty >> 12) != 7)
          || ((ty == 0x6001 || ty == 0x6002 || ty == 0x6004 || ty == 0x6008) && Wvm_flag == 0)))
        return;
    if (Speed != 0)
        return;
    t = PREV(PREV(LASTBLK(f)->end));
    if (t == 0)
        return;
    // find the label at the end of the stream that the returns jump to
    for (; !IS_INSTR(t); t = PREV(t)) {
        TBRLIST* ref;
        TUPLE* prevInstr;

        if (K(t) != TK_LABEL) {
            if (PREV(t) == 0)
                return;
            continue;
        }
        if (t->u.label.refs == 0)
            return;
        FTupCmpPasIndex = 0;
        FTupCmpIndirPasIndex = 1;
        prevInstr = TupFindPrevInstr(t);
        if (K(prevInstr) == TK_RETURN) {
            if (LINE(prevInstr) != 0) {
                LineOffset = LINE(prevInstr);
                LineNumber = f->baseLine + LineOffset;
            }
            TupMakeBranch(0x2c0, 0, t, 0, 0, TupInsertAfter, prevInstr);
        }
        for (ref = (TBRLIST*)t->u.label.refs; ref != 0; ref = (TBRLIST*)NEXT((TUPLE*)ref)) {
            TUPLE* ret = ref->tup;
            TUPLE* val;
            TBRLIST* other;
            TUPLE* tmpVar = 0;              // the temp the shared value goes through, made on the first merge

            if (OPC(ret) != 0x2c0)
                continue;
            do
                ret = PREV(ret);
            while (!IS_INSTR(ret));
            if (K(ret) != TK_RETURN)
                continue;
            val = SRC(ret);
            if ((((1 << K(val)) & TK_SYMREF_MASK) && val->u.reg.sym->def) || K(val) == TK_INDIR)
                continue;
            for (other = (TBRLIST*)NEXT((TUPLE*)ref); other != 0; other = (TBRLIST*)NEXT((TUPLE*)other)) {
                TUPLE* oret = other->tup;
                TUPLE* p1;
                TUPLE* p2;
                TUPLE* assign = 0;          // an existing `tmp = value` before the shared tail
                int shared = 0;

                if (OPC(oret) != 0x2c0)
                    break;
                do
                    oret = PREV(oret);
                while (!IS_INSTR(oret));
                if (K(oret) != TK_RETURN)
                    break;
                if ((((1 << K(SRC(oret))) & TK_SYMREF_MASK) && SRC(oret)->u.reg.sym->def) || K(SRC(oret)) == TK_INDIR)
                    break;
                if (!TupCmpInstrs(ret, oret))
                    break;
                // walk both paths backwards over identical instructions
                p1 = PREV(ret);
                p2 = PREV(oret);
                if (IS_INSTR(p2)) {
                    do {
                        if (K(p1) == TK_LABEL && ((SSR*)LABEL_SSR_(p1))->subcls == 'X' && OPC(PREV(p1)) == OPASSIGN) {
                            p1 = PREV(p1);
                            if (!TupCmpLeafs(DST(p1), tmpVar)) {
                                val = SRC(p1);
                                assign = p1;
                                p1 = PREV(p1);
                            }
                        }
                        if (!IS_INSTR(p1))
                            break;
                        if (DST(p1) == 0 || !((1 << K(DST(p1))) & TK_SYMREF_MASK) || DST(p1)->u.reg.sym->def == 0)
                            if (TupCmpInstrs(p1, p2))
                                break;
                        if (ItfDefInRange(p1, p1, val) || ItfDefInRange(p2, p2, SRC(oret)))
                            break;
                        p2 = PREV(p2);
                        p1 = PREV(p1);
                        shared++;
                    } while (IS_INSTR(p2));
                    if (shared != 0 && DbCheckSdsuRange(NEXT(p1), PREV(ret))) {
                        TUPLE* lab;

                        FgMergeInterferenceInfo(PREV(oret), PREV(ret), NEXT(p2), NEXT(p1), assign);
                        if (PogoFlag == 2)
                            PogoFgFixMerge(p1, NEXT(p2), oret, ret, assign);
                        p1 = NEXT(p1);
                        if (tmpVar == 0) {
                            tmpVar = TupMakeTmpVar(val->u.h.type);
                            LineOffset = 0;
                            TupMakeUnary(OPASSIGN, val->u.h.type, tmpVar, val, TupInsertBefore, p1);
                            TupReplaceSrc(ret, SRC(ret), tmpVar);
                            lab = TupMakeLabel(newlabel());
                            LABEL_SSR_(lab)->subcls = 'X';
                            TupInsertAfter(PREV(p1), lab);
                        } else if (assign == 0 || assign == p1) {
                            if (K(p1) != TK_LABEL && p1 != assign) {
                                lab = TupMakeLabel(newlabel());
                                LABEL_SSR_(lab)->subcls = 'X';
                                TupInsertBefore(p1, lab);
                            }
                        } else {
                            TupMoveBefore(assign, p1);
                            lab = TupMakeLabel(newlabel());
                            LABEL_SSR_(lab)->subcls = 'X';
                            TupInsertAfter(assign, lab);
                        }
                        if (LINE(p2) != 0) {
                            LineOffset = LINE(p2);
                            LineNumber = f->baseLine + LineOffset;
                        }
                        TupMakeUnary(OPASSIGN, tmpVar->u.h.type, tmpVar, SRC(oret), TupInsertAfter, p2);
                        FgMakeGoto(p2, lab);                     // jump the other path to the shared tail
                        TupRemoveRange(NEXT(p2), oret);
                        val = SRC(ret);
                        other = ref;
                    }
                }
            }
        }
        FTupCmpPasIndex = 1;
        FTupCmpIndirPasIndex = 0;
        return;
    }
}

// 10b2c310: coalesce a goto's target label with the label right after the goto
void __fastcall FgOptimizeLabelBranch(FUNC* f)
{
    TUPLE* t;

    for (t = LASTBLK(f)->end; t != 0; t = PREV(t)) {
        TUPLE* tl;
        TUPLE* next;

        if (IS_GOTO(t) && !IS_NONLOCAL(t)) {
            FgRemoveDeadCodeAfterBranchOrReturn(f, t);
            if (!IS_NONLOCAL(t) && K(SRC(t)) == TK_CODEADDR && LBLSSR(SRC(t))->cls == 3 && (tl = BR_TARGET(t)) != 0
                && K(next = PREV(t)) == TK_LABEL && tl != next) {
                if (FgCantCoalesceLabel(next))
                    TupMoveBefore(next, tl);
                FgCoalesceLabel(tl, next);
            }
        }
    }
}

// 10b2c3f0: dead code after every branch/return in the function, repeated while something changed
void __fastcall FgRemoveAllDeadCodeAfterBranchOrReturn(FUNC* f)
{
    for (;;) {
        TUPLE* end = LASTBLK(f)->end;
        TUPLE* t = NEXT(FIRSTBLK(f)->first);
        unsigned changed = 0;

        if (t == end)
            return;
        do {
            TUPLE* next = NEXT(t);
            TUPLE* cont = next;

            switch (K(t)) {
            case TK_LABEL: {
                TUPLE* refs = t->u.label.refs;

                // a label whose only reference is the goto right before it: remove that goto
                if (refs != 0 && refs->u.brl.tup != 0 && NEXT(refs) == 0 && refs->u.brl.tup == PREV(t)
                    && OPC(PREV(t)) == 0x2c0) {
                    TUPLE* g = PREV(t);

                    TupUnlink(g);
                    TupFree(g);
                }
                if (FgCanRemoveLabel(t)) {
                    TUPLE* q;

                    TupRemoveLabel(t);
                    // resume at the next instruction after the label
                    cont = t;
                    for (q = next; q != 0; q = NEXT(q)) {
                        cont = q;
                        if (IS_INSTR(q))
                            break;
                    }
                }
                break;
            }
            case TK_BRANCH:
                if (IS_GOTO(t))
                    goto dead_after;
                break;
            case TK_PRAGMA:
                if (OPC(t) == 0x301) {              // OPSEGMENT: dropped when nothing follows in the segment
                    TUPLE* q;

                    for (q = next; q != 0; q = NEXT(q))
                        if (IS_INSTR(q))
                            goto keep;
                    FG_DELETE(t);
                    FPogoSeparatedCode = 0;
                }
            keep:
                break;
            case TK_RETURN:
            case TK_SWITCH:
            dead_after:
                if (FgRemoveDeadCodeAfterBranchOrReturn(f, t))
                    cont = t;
                if (OPC(t) == 0x2c7 || OPC(t) == 0x2c5)
                    changed |= FgPretendToRemoveExitGoto(t);
                break;
            }
            t = cont;
        } while (t != end);
        if (changed == 0)
            return;
    }
}

// 10b2c5a0: would the exit goto before the next label be removable? Drops the branches and cases that reference it.
int __fastcall FgPretendToRemoveExitGoto(TUPLE* t)
{
    TUPLE* l = t;
    TBRLIST* r;

    for (;;) {
        for (l = PREV(l); l != 0 && !IS_INSTR(l) && K(l) != TK_LABEL; l = PREV(l))
            ;
        if (l == 0)
            return 0;
        // probes of kind 5 and OPSPADJUST-like 0x2bd are transparent
        if ((K(l) == TK_EHINSTR && OPC(l) == OPPROBE && OPC((TUPLE*)l->u.ins.x20.probe) == 5) || OPC(l) == 0x2bd)
            continue;
        break;
    }
    if (K(l) != TK_LABEL)
        return 0;
    r = (TBRLIST*)l->u.label.refs;
    while (r != 0) {
        TUPLE* br = r->tup;
        TBRLIST* next = (TBRLIST*)NEXT((TUPLE*)r);

        r = next;
        if (!IS_GOTO(br)) {
            if (K(br) == TK_SWITCH) {
                br->u.sw.f3c |= 2;              // SWF_NODEFAULT: the default label is no longer needed
                TupRemoveFromBranchList(br, l);
                br->u.sw.deflt = 0;
            } else if (K(br) == TK_CASE && OPC(br->u.cs.sw) != 0x2ca) {
                TUPLE* sw = br->u.cs.sw;
                TUPLE* c = sw->u.sw.cases;

                if (c == br)
                    sw->u.sw.cases = NEXT(br);
                else {
                    while (NEXT(c) != br)
                        c = NEXT(c);
                    NEXT(c) = NEXT(br);
                }
                TupFree(br);
            }
        }
    }
    return FgCanRemoveLabel(l);
}

// 10b2c6c0: the early flow pass: coalesce labels, drop dead code after branches/returns, jump-to-next
unsigned int __fastcall FgDoEarlyLateFlowOptsOnce(FUNC* f)
{
    unsigned n = 0;
    BLOCK* b = NEXTBLK(FIRSTBLK(f));

    while (b != 0) {
        TUPLE* lab = NEXT(b->first);
        BLOCK* nextb = NEXTBLK(b);
        unsigned changed = 0;
        TUPLE* last;

        if (K(lab) == TK_LABEL) {
            int cantCoalesce = FgCantCoalesceLabel(lab);

            if (!cantCoalesce) {
                TBRLIST* refs = (TBRLIST*)lab->u.label.refs;

                if (refs != 0 && refs->tup != 0 && NEXT((TUPLE*)refs) == 0 && refs->tup == PREV(lab) && OPC(refs->tup) == 0x2c0) {
                    TUPLE* g = PREV(lab);

                    TupUnlink(g);
                    TupFree(g);
                }
                if (FgCanRemoveLabel(lab)) {
                    TupRemoveLabel(lab);
                    changed = 1;
                    goto labeldone;
                }
            }
            // a label that stays: if it is followed by a goto elsewhere, forward its references there
            if (lab->u.label.refs != 0) {
                TUPLE* p;

                for (p = NEXT(lab); p != 0; p = NEXT(p)) {
                    if (IS_INSTR(p)) {
                        if (IS_GOTO(p) && TupHasBranchLabel(p)) {
                            TUPLE* tgt = BR_TARGET(p);
                            TBRLIST* r;

                            if (tgt != lab && !IS_NONLOCAL(p)) {
                                for (r = (TBRLIST*)tgt->u.label.refs; r != 0; r = (TBRLIST*)NEXT((TUPLE*)r))
                                    if (IS_NONLOCAL(r->tup))
                                        goto labeldone;
                                if ((LABEL_FLAGS(LABEL_SSR_(lab)) & LABEL_USER) == 0) {
                                    FgTransferLabelRefs(lab, tgt);
                                    changed = 1;
                                } else if (!FgCantCoalesceLabel(tgt)) {
                                    TupMoveBefore(tgt, lab);
                                    FgTransferLabelRefs(lab, tgt);
                                    changed = 1;
                                }
                            }
                        }
                        break;
                    }
                }
            }
        }
labeldone:
        last = PREV(b->end);
        if (K(last) == TK_BRANCH) {
            if (IS_CBRANCH(last) || FgRemoveDeadCodeAfterBranchOrReturn(f, last) == 0) {
                if (!GOTO_TO_LABEL(last) || IS_NONLOCAL(last))
                    goto next;
                if (FgRemoveJumpToNextInstr(last, 0) == 0) {
                    int r;

                    if (Globopt_flag == 0 || FWvmSafe != 0 || IS_GOTO(last))
                        goto next;
                    r = FgRemoveChainCondUncondBranches(last);
                    if (r == 0)
                        r = FgFixInvertedBranches(last);
                    if (r == 0)
                        goto next;
                }
            }
        } else {
            if (K(last) != TK_SWITCH)
                goto next;
            if (FgRemoveDeadCodeAfterBranchOrReturn(f, last) == 0)
                goto next;
        }
        changed++;
next:
        if (changed != 0) {
            n += changed;
            nextb = b;              // run the same block again
        }
        b = nextb;
    }
    return n;
}

// 10b2c950: the late flow passes (mode: 0 early, 1 epilog-only, 2 full merging), repeated up to 16 times
void __fastcall FgDoLateFlowOpts(FUNC* f, enum FG_MERGE_ENUM mode)
{
    u32 ga_words[16], gb_words[16];
    FGDAGGRAPH* ga = (FGDAGGRAPH*)ga_words;
    FGDAGGRAPH* gb = (FGDAGGRAPH*)gb_words;
    int init = 1;
    int passes = 0;
    int r;

    FChangeExitGotos = 0;
    FgFixJccToJcc_tupTargLast = 0;
    FgFixJccToJcc_tupJccLast = 0;
    if (mode != 0)
        SchmdInitialize(f);
    r = FgDoLateFlowOptsOnce(f, mode, ga, gb, &init);
    while (r != 0 && ++passes <= 16)
        r = FgDoLateFlowOptsOnce(f, mode, ga, gb, &init);
    if (FChangeExitGotos) {
        TUPLE* end = LASTBLK(f)->end;
        TUPLE* t = NEXT(FIRSTBLK(f)->first);

        while (t != end) {
            TUPLE* cur = t;

            t = NEXT(t);
            if (IS_GOTO(cur) && IS_NONLOCAL(cur) && OPC(cur) == 0x2c0) {
                TUPLE* p;

                OPC(cur) = JMP_OPC;
                cur->u.h.iflags &= ~8;
                p = TupFindPrevLabelOrInstr(cur);
                if (K(p) == TK_BRANCH && IS_CBRANCH(p) && !IS_NONLOCAL(p))
                    FgFixInvertedBranches(p);
            }
        }
    }
}

// 10b2cae0: make the backward branch of a jcc/goto pair the conditional one
void __fastcall FgSimpleBranchPredict(FUNC* f)
{
    BLOCK* b;

    for (b = FIRSTBLK(f); b != 0; b = NEXTBLK(b)) {
        TUPLE* last = PREV(b->end);
        TUPLE* jcc;
        TUPLE* go;

        if (!(K(last) == TK_BRANCH && K(SRC(last)) == TK_CODEADDR && LBLSSR(SRC(last))->cls == 3
              && BR_TARGET(last) != 0 && !IS_NONLOCAL(last)))
            continue;
        if (IS_GOTO(last)) {
            // `jcc L1; goto L2`
            jcc = PREV(last);
            if (!(K(jcc) == TK_BRANCH && IS_CBRANCH(jcc)))
                continue;
            go = last;
        } else {
            // a jcc at the end of the block whose fall-through block starts with a goto
            go = NEXT(NEXTBLK(b)->first);
            if (!(IS_GOTO(go) && TupHasBranchLabel(go)))
                continue;
            jcc = last;
        }
        if (!IS_NONLOCAL(jcc) && DST(jcc) == 0) {
            int gnum = BR_TARGET(go)->u.ins.x20.bb->number;     // the goto's target block
            int jnum = BR_TARGET(jcc)->u.ins.x20.bb->number;    // the jcc's target block

            if (gnum <= b->number && (b->number < jnum || jnum < gnum))
                FgInvertAndSwapBranches(jcc, go);
        }
    }
}

// 10b2cca0: invert the jcc and exchange the two targets
void __fastcall FgInvertAndSwapBranches(TUPLE* jcc, TUPLE* go)
{
    TUPLE* jt = BR_TARGET(jcc);
    TUPLE* gt = BR_TARGET(go);

    if (PogoFlag != 0)
        PogoTupInvertCBranch(jcc);
    TupInvertCBranchCondCode(jcc);
    TupReplaceBranchTarget(jcc, gt, 0);
    TupReplaceBranchTarget(go, jt, 0);
}

// 10b2ccf0: one late flow pass over the stream; returns nonzero when it changed something
int __fastcall FgDoLateFlowOptsOnce(FUNC* f, enum FG_MERGE_ENUM mode, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init)
{
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* t = NEXT(FIRSTBLK(f)->first);
    TUPLE* next;
    int sawExitGoto = 0;            // a goto with a non-label target was kept for the final cleanup
    int changed = 0;

    if (t != end) {
        do {
            TUPLE* restart = 0;     // where to resume after a change
            TUPLE* cur;

            next = NEXT(t);
            cur = next;
            if (LINE(t) != 0) {
                LineOffset = LINE(t);
                LineNumber = f->baseLine + LineOffset;
            }
            switch (K(t)) {
            case TK_CALL:
                if ((FWvmManagedNative == 0 || Wvm_flag != 0) && mode == 0) {
                    TUPLE* r = PpCallRetToJmp(t, f);

                    if (r != 0)
                        cur = NEXT(r);
                }
                break;
            case TK_RETURN:
                if ((mode == 2 || Wvm_flag != 0) && OPC(next) != 0x2c7)
                    goto dead_after;
                break;
            case TK_BRANCH: {
                int removed = 0;
                int r = 0;

                if (IS_GOTO(t)) {
                    if (Globopt_flag == 0 || TupHasBranchLabel(t) != 0 || K(SRC(t)) != TK_CODEADDR) {
                        if (FgRemoveDeadCodeAfterBranchOrReturn(f, t)) {
                            next = NEXT(t);
                            removed = 1;
                        }
                    } else
                        sawExitGoto = 1;
                }
                if (!GOTO_TO_LABEL(t) || IS_NONLOCAL(t)) {
                    r = removed;
                    if (r == 0)
                        break;
                    restart = next;
                    goto changed_;
                }
                if (FgRemoveJumpToNextInstr(t, &next) || FgAdjustJumpToExitGoto(t)) {
                    restart = next;
                    goto changed_;
                }
                if (Globopt_flag == 0 || FWvmSafe != 0) {
                    r = removed;
                    if (r == 0)
                        break;
                    restart = next;
                    goto changed_;
                }
                if (IS_GOTO(t)) {
                    if (mode != 2) {
                        if (removed) { restart = next; goto changed_; }
                        break;
                    }
                    if (FgTryTailMerge(t, ga, gb, init)) {
                        restart = t;
                        goto changed_;
                    }
                    restart = FgCrossJumpRemove(t);
                    if (restart == 0) {
                        if (removed) { restart = next; goto changed_; }
                        break;
                    }
                    goto changed_;
                } else {
                    TUPLE* rj = FgRemoveRedundantJcc(t);

                    if (rj != 0) {
                        restart = rj;
                        goto changed_;
                    }
                    if (FgFixInvertedBranches(t) || FgFixJccToJcc(t)) {
                        changed = 1;
                        break;
                    }
                    if (mode == 2) {
                        TUPLE* cmp;

                        if (FgTryHeadMerge(t, ga, gb, init) || FgTryLoopInversion(f, t, ga, gb, init)) {
                            restart = next;
                            goto changed_;
                        }
                        cmp = FgFindCompare(t, TupFindPrevLabelOrInstr);
                        if (cmp != 0 && (OPC(cmp) == 0x2f || OPC(cmp) == 0x33 || OPC(cmp) == 0x30)) {
                            TUPLE* nx = next;

                            if (FgCompareMerge(cmp, t, &nx)) {
                                restart = nx;
                                goto changed_;
                            }
                            next = nx;
                        }
                    }
                    if (removed) { restart = next; goto changed_; }
                }
                break;
            }
            case TK_SWITCH:
            dead_after:
                if (FgRemoveDeadCodeAfterBranchOrReturn(f, t)) {
                    restart = cur;
                    goto changed_;
                }
                break;
            case TK_LABEL: {
                TUPLE* nxi;

                if (!FgCantCoalesceLabel(t)) {
                    if (!FgRemoveLabelIfUnused(t)) {
                        TUPLE* nn = FgNextTupleNonPragma(next);
                        TUPLE* pp;

                        if (K(nn) == TK_LABEL) {
                            unsigned sub = LABEL_SSR_(nn)->subcls;

                            if (sub != 'Z' && sub != 0 && (LABEL_FLAGS(LABEL_SSR_(nn)) & LABEL_USER) == 0) {
                                if (t != PREV(nn))
                                    TupMoveBefore(t, nn);
                                FgCoalesceLabel(t, nn);
                                changed = 1;
                                cur = nn;
                                break;
                            }
                        }
                        pp = FgPrevTupleNonPragma(PREV(t));
                        if (pp != 0 && K(pp) == TK_LABEL) {
                            if ((LABEL_FLAGS(LABEL_SSR_(t)) & LABEL_USER) == 0) {
                                FgCoalesceLabel(t, pp);
                                changed = 1;
                                cur = pp;
                            } else {
                                if (t != NEXT(pp))
                                    TupMoveRangeBefore(t, t, NEXT(pp));
                                FgCoalesceLabel(pp, t);
                                changed = 1;
                                cur = pp;
                            }
                            break;
                        }
                    } else {
                        changed = 1;
                        cur = PREV(next);
                        break;
                    }
                }
                // the label stays
                if (Globopt_flag == 0 || t->u.label.refs == 0)
                    break;
                nxi = TupFindNextInstr(t);
                if (nxi == 0 || !GOTO_TO_LABEL(nxi) || !TupHasBranchLabel(nxi) || BR_TARGET(nxi) == t || IS_NONLOCAL(nxi)) {
tailmerge:
                    if (mode == 2) {
                        if (FgTryCommonTailMerge(f, t)) {
                            restart = cur;
                            goto changed_;
                        }
                        if (FgTryCommonHeadMerge(t) == 0)
                            break;
                    } else if (mode == 1) {
                        if (FgTryEpilogMerge(f, t, ga, gb, init) == 0)
                            break;
                    } else
                        break;
                    restart = t;
                    goto changed_;
                } else {
                    TBRLIST* r;

                    for (r = (TBRLIST*)t->u.label.refs; r != 0; r = (TBRLIST*)NEXT((TUPLE*)r))
                        if (IS_NONLOCAL(r->tup))
                            goto tailmerge;
                    if ((LABEL_FLAGS(LABEL_SSR_(t)) & LABEL_USER) == 0) {
                        FgTransferLabelRefs(t, BR_TARGET(nxi));
                        restart = cur;
                    } else {
                        TupMoveBefore(BR_TARGET(nxi), t);
                        if (BR_TARGET(nxi) == cur)
                            cur = t;
                        FgTransferLabelRefs(t, BR_TARGET(nxi));
                        restart = cur;
                    }
                    goto changed_;
                }
            }
            }
            t = cur;
            continue;
changed_:
            changed = 1;
            FgRemoveDeadRelocatedLabels();
            cur = restart;
            // resume at the nearest preceding branch or label
            if (restart != 0) {
                TUPLE* q;

                for (q = PREV(restart); q != 0 && K(q) != TK_BRANCH && K(q) != TK_LABEL; q = PREV(q))
                    cur = q;
                if (q != 0)
                    cur = q;
                else
                    cur = restart;
            }
            t = cur;
        } while (t != end);
    }
    if (mode != 0 && changed == 0 && sawExitGoto) {
        TUPLE* tt = NEXT(FIRSTBLK(f)->first);
        TUPLE* e2 = LASTBLK(f)->end;

        changed = 0;
        while (tt != e2) {
            TUPLE* cur = tt;

            tt = NEXT(tt);
            if (IS_GOTO(cur) && K(SRC(cur)) == TK_CODEADDR
                && (LBLSSR(SRC(cur))->cls != 3 || BR_TARGET(cur) == 0)
                && FgRemoveDeadCodeAfterBranchOrReturn(f, cur) != 0) {
                changed = 1;
                tt = NEXT(cur);
            }
        }
    }
    return changed;
}

// 10b2d360: the next tuple that is not a (non-significant) pragma
TUPLE* __fastcall FgNextTupleNonPragma(TUPLE* t)
{
    int advance;

    while (t != 0) {
        int pogo = PogoFlag;

        if (K(t) != TK_PRAGMA)
            return t;
        switch (OPC(t)) {
        case 0x2f7:
        case 0x2f9:
            advance = (SdsuIsValid == 0);
            break;
        case 0x301:
            advance = (pogo != 2);
            break;
        default:
            advance = 1;
            break;
        }
        if (!advance)
            return t;
        t = NEXT(t);
    }
    return t;
}

// 10b2d3b0: the previous tuple that is not a (non-significant) pragma
TUPLE* __fastcall FgPrevTupleNonPragma(TUPLE* t)
{
    int advance;

    while (t != 0) {
        int pogo = PogoFlag;

        if (K(t) != TK_PRAGMA)
            return t;
        switch (OPC(t)) {
        case 0x2f7:
        case 0x2f9:
            advance = (SdsuIsValid == 0);
            break;
        case 0x301:
            advance = (pogo != 2);
            break;
        default:
            advance = 1;
            break;
        }
        if (!advance)
            return t;
        t = PREV(t);
    }
    return t;
}

// 10b2d400: a goto to the label that follows it (only exit-goto markers and labels in between) is removed
int __fastcall FgRemoveJumpToNextInstr(TUPLE* br, TUPLE** pnext)
{
    int sawRef = 0;
    int sawExitGoto = 0;
    TUPLE* first;
    TUPLE* p;

    if (IS_NONLOCAL(br))
        return 0;
    first = NEXT(br);
    for (p = first; p != 0; p = NEXT(p)) {
        if (sawRef == 0 && (OPC(p) == 0x2c7 || OPC(p) == 0x2c5))
            sawExitGoto = 1;
        else if (IS_INSTR(p))
            return 0;
        if (K(p) == TK_PRAGMA && OPC(p) == 0x301)
            return 0;
        if (K(p) == TK_LABEL) {
            if (p == BR_TARGET(br)) {
                if (PogoFlag != 0 && IS_CBRANCH(br))
                    PogoTupCondToUncondBranch(br, 0);
                FgRemoveBranch(br);
                if (sawExitGoto) {
                    // the exit-goto markers between the branch and its target go too
                    TUPLE* q = first;

                    while (q != p) {
                        TUPLE* nx = NEXT(q);

                        if (OPC(q) == 0x2c7 || OPC(q) == 0x2c5) {
                            if (pnext != 0 && *pnext == q)
                                *pnext = NEXT(*pnext);
                            FG_DELETE(q);
                        }
                        q = nx;
                    }
                }
                return 1;
            }
            if (LBL_NREFS(p) != 0)
                sawRef = 1;
        }
    }
    return 0;
}

// 10b2d530: a branch to an exit goto becomes that exit goto (or is removed, for a jcc)
int __fastcall FgAdjustJumpToExitGoto(TUPLE* br)
{
    TUPLE* t = NEXT(BR_TARGET(br));
    int op;

    while (t != 0 && !IS_INSTR(t))
        t = NEXT(t);
    if (t == 0)
        return 0;
    if (K(t) == TK_EHINSTR && OPC(t) == OPPROBE && OPC((TUPLE*)t->u.ins.x20.probe) == 5)
        t = TupFindNextInstr(t);
    if (t == 0)
        return 0;
    while (OPC(t) == 0x2bd) {
        t = NEXT(t);
        if (t == 0)
            return 0;
        while (!IS_INSTR(t)) {
            t = NEXT(t);
            if (t == 0)
                return 0;
        }
    }
    op = OPC(t);
    if (op != 0x2c7 && op != 0x2c5)
        return 0;
    if (K(br) == TK_BRANCH && IS_CBRANCH(br)) {
        if (PogoFlag != 0)
            PogoTupCondToUncondBranch(br, 0);
        FgRemoveBranch(br);
        return 1;
    }
    if (op == 0x2c5) {
        TUPLE* c = TupCopy(PREV(t));            // the scope-exit marker before the goto

        TupInsertBefore(br, c);
        TupMakeBranch(0x2c5, 0, SRC(t), 0, 0, TupInsertBefore, br);
    } else {
        TUPLE* nb = TupMakeBranch(0x2c7, 0, SRC(t), 0, 0, TupInsertBefore, br);

        nb->u.ins.region = (Wvm_flag == 0) ? TupGetRegion(br) : 0;
    }
    FG_DELETE(br);
    return 1;
}

// 10b2d6c0: a jcc whose target is another jcc: retarget it (jump threading), or skip a mutually exclusive one
int __fastcall FgFixJccToJcc(TUPLE* br)
{
    TUPLE* p;
    TUPLE* tgt = 0;
    int budget;
    unsigned cc1;

    if (Wvm_flag != 0 || PogoFlag == 1)
        return 0;
    for (p = NEXT(BR_TARGET(br)); p != 0; p = NEXT(p))
        if (IS_INSTR(p))
            break;
    if (K(p) != TK_BRANCH)
        return 0;
    if (p->u.br.ccsetters == 0)
        return 0;
    if (br == p)
        return 0;
    cc1 = TCC(br);
    if ((TupCCExclude[cc1] & (1u << TCC(p))) == 0) {
        budget = 4;
        for (;;) {
            if (K(p) != TK_BRANCH || (!IS_CBRANCH(p) && p->u.br.ccsetters == 0 && 1)
                || (TupCCChain[cc1] & (1u << TCC(p))) == 0 || p->u.br.ccsetters == 0 || br == p)
                break;
            if (!TupHasBranchLabel(p)) {
                tgt = SRC(p);
                break;
            }
            tgt = BR_TARGET(p);
            p = TupFindNextInstr(BR_TARGET(p));
            if (--budget == 0)
                break;
        }
        if (tgt == 0)
            return 0;
        if (tgt == FgFixJccToJcc_tupTargLast && br == FgFixJccToJcc_tupJccLast)
            return 0;
        if (PogoFlag == 2)
            PogoFgFixJccToJcc(br, p, 0);
        TupReplaceBranchTarget(br, tgt, 0);
        if (budget > 0) {
            FgFixJccToJcc_tupTargLast = tgt;
            FgFixJccToJcc_tupJccLast = br;
            return 1;
        }
        FgFixJccToJcc_tupTargLast = tgt;
        FgFixJccToJcc_tupJccLast = br;
        return 0;
    }
    if (PogoFlag == 2) {
        // the taken count of the second jcc loses what the first one took
        u32* bc = (u32*)br->u.ins.x20.pogo;
        u32* pc = (u32*)p->u.ins.x20.pogo;

        if (PogoFlakyCounts != 0 && (*(i64*)(pc + 10)) < (*(i64*)(bc + 8)))
            *(i64*)(pc + 10) = 0;
        else
            *(i64*)(pc + 10) -= *(i64*)(bc + 8);
    }
    TupReplaceBranchTarget(br, TupFindOrMakeAnAdjacentLabel(p), 0);
    return 1;
}

// 10b2d890: a jcc followed (without flag-clobbering code) by a branch to the same place, an exit goto, or an
// implied/inverse jcc is redundant
TUPLE* __fastcall FgRemoveRedundantJcc(TUPLE* br)
{
    int sawInstr = 0;
    TUPLE* p = br;

    for (;;) {
        for (p = NEXT(p); p != 0; p = NEXT(p))
            if (IS_INSTR(p) || K(p) == TK_LABEL)
                break;
        if (p == 0)
            return 0;
        {
            unsigned char kp = K(p);

            if (kp == TK_LABEL && !FgCanRemoveLabel(p))
                return 0;
            if (((1 << kp) & KMASK_BRANCH_SWITCH) || kp == TK_RETURN)
                break;
        }
        if (IS_INSTR(p)) {
            if (TupFindDstRegInterf(p, &RegSym[R_FLAGS_]))
                return 0;
            sawInstr = 1;
        }
    }
    if (!sawInstr) {
        if (IS_GOTO(p) && TupHasBranchLabel(p) && OPC(p) != 0x2c7 && OPC(p) != 0x2c5
            && BR_TARGET(p) == BR_TARGET(br)) {
            TUPLE* next = NEXT(br);

            if (PogoFlag != 0)
                PogoTupCondToUncondBranch(br, 0);
            FgRemoveBranch(br);
            return next;
        }
        if (OPC(p) == 0x2c7 || OPC(p) == 0x2c5) {
            TUPLE* g = TupMakeBranch(JMP_OPC, 0, SRC(br), 0, 0, TupInsertBefore, NEXT(br));

            if (PogoFlag != 0)
                PogoTupCondToUncondBranch(br, 0);
            FgRemoveBranch(br);
            return g;
        }
    }
    if (K(p) == TK_BRANCH && p->u.br.ccsetters != 0) {
        unsigned char c1 = TCC(br);
        unsigned char c2 = TCC(p);

        if (TupCCChain[c2] & (1u << c1)) {
            // the later jcc is implied by the first
            if (PogoFlag == 2)
                PogoTupCondToUncondBranch(p, 1);
            FgRemoveBranch(p);
            return br;
        }
        if (TupCCInverse[c2] == c1) {
            // the later jcc is the exact inverse: it is always taken
            TUPLE* g = FgMakeGoto(BR_TARGET(p), p);

            if (PogoFlag != 0)
                PogoTupCondToUncondBranch(p, 0);
            FgRemoveBranch(p);
            return g;
        }
    }
    return 0;
}

// 10b2dab0: delete a branch (and the compare feeding only it)
void __fastcall FgRemoveBranch(TUPLE* br)
{
    if (IS_CBRANCH(br))
        FgRemoveDeadCodeBeforeBranch(br);
    TupFreeList(br->u.br.ccsetters);
    br->u.br.ccsetters = 0;
    TupRemove(br);
}

// 10b2db10: before deleting a branch, delete the flag-setting instruction before it when nothing else needs it
void __fastcall FgRemoveDeadCodeBeforeBranch(TUPLE* br)
{
    TUPLE* t;
    TUPLE* s;

    for (t = PREV(br); t != 0 && !IS_INSTR(t); t = PREV(t))
        ;
    if (t == 0)
        return;
    if (SdsuIsValid == 0) {
        TUPLE* d;

        if (K(br) == TK_SWITCH) {
            if (Wvm_flag != 0)
                WvmDeleteExpression(PREV(br), 0x3c8);
            return;
        }
        if (Wvm_flag != 0) {
            WvmDeleteExpression(PREV(br), OPC(br));
            return;
        }
        d = TupFindDstRegInterf(t, &RegSym[R_FLAGS_]);
        if (d == 0)
            return;
        if (NEXT(DST(t)) != 0)
            return;
        if (d->u.h.type != 0x9000)
            return;
        TupRemove(t);
        return;
    }
    if (OPC(t) == OPSIDEEFFECT && (t->u.h.iflags & 0x10) && SRC(t) != 0 && SRC(t)->u.reg.reg != 0) {
        SYM* v = SRC(t)->u.reg.reg;                     // the value the side effect hands on
        TUPLE* q = PREV(t);
        TUPLE* r = 0;

        while (q != 0 && (r = TupFindReg(DST(q), v)) == 0)
            q = PREV(q);
        if (v->kind == SK_REG) {
            r->u.reg.sym = v;
            TupRemove(t);
        } else if (v->kind != SK_GR && !TupQuerySideEffectHelper(q, 1)) {
            for (s = DST(q); s != 0; s = NEXT(s))
                if (K(s) != TK_REG)
                    goto srcs;
            TupRemoveDst(q, r);
            TupRemove(t);
        }
    }
srcs:
    s = SRC(br);
    while (s != 0) {
        TUPLE* nx = NEXT(s);

        if (((1 << K(s)) & TK_SYMREF_MASK) && s->u.reg.sym->def != 0) {
            SduRemoveNoEffectDef(s);
            TupRemoveSrc(br, s);
        }
        s = nx;
    }
}

// 10b2dc70: after a branch/return/switch, delete everything up to the next label (the dead code); returns the count
unsigned int __fastcall FgRemoveDeadCodeAfterBranchOrReturn(FUNC* f, TUPLE* anchor)
{
    unsigned n = 0;
    TUPLE* seg = 0;             // an OPSEGMENT pragma met on the way (dropped afterwards if nothing follows it)
    TUPLE* t;

    if (Wvm_flag == 0 && Globopt_flag == 0)
        return 0;
    for (t = NEXT(anchor); t != 0;) {
        TUPLE* next = NEXT(t);
        switch (K(t)) {
        case TK_INSTR: case TK_MBINSTR: case TK_CALL: case TK_RETURN: case TK_INTRINSIC:
            FG_DELETE(t);
            break;
        case TK_BRANCH:
            if (K(anchor) != TK_RETURN
                || (((f->flags & FUNCF_EH20) == 0 && (FUNC_ENTRYFLAGS(f) & SSRF_TRY) == 0) || seg != 0)) {
                TupFreeList(t->u.br.ccsetters);
                t->u.br.ccsetters = 0;
                TupRemove(t);
                break;
            }
            goto keep;
        case TK_SWITCH:
            TupFreeList(t->u.sw.cases);
            t->u.sw.cases = 0;
            TupRemove(t);
            break;
        case TK_EHINSTR:
            if (Wvm_flag != 0
                && (OPC(t) == 0x2cf || OPC(t) == 0x2df
                    || ((SSR_FIELD(Module, 0x444, u8) & 4) && (OPC(t) == 0x2d0 || OPC(t) == 0x2e1))))
                goto stop;
            FG_DELETE(t);
            break;
        case TK_PRAGMA:
            if (PogoFlag == 2 && K(anchor) == TK_RETURN && OPC(t) != 0x301) {
                TupRemove(t);
            } else {
                if (OPC(t) != 0x300) {
                    if (OPC(t) == 0x301)
                        seg = t;
                    goto keep;
                }
                TupRemove(t);
            }
            break;
        case TK_BLOCK:
            goto keep;
        case TK_TUPLIST: case TK_EXIT: case TK_LABEL:
            goto stop;
        default: __assume(0);
        }
        n++;
keep:
        t = next;
    }
stop:
    if (seg != 0) {
        TUPLE* q;

        for (q = NEXT(seg); q != 0; q = NEXT(q))
            if (IS_INSTR(q))
                return n;
        FG_DELETE(seg);
        FPogoSeparatedCode = 0;
    }
    return n;
}

// 10b2de40: delete the code after an unused label, following it into branch targets that become unreachable
void __fastcall FgRemoveUnusedCodeBlock(FUNC* f, TUPLE* lab)
{
    if (!FgCanRemoveLabel(lab))
        return;
    for (;;) {
        TUPLE* p;
        TUPLE* t;

        for (p = PREV(lab); p != 0 && !IS_INSTR(p); p = PREV(p))
            ;
        if (TupHasFallThrough(p))
            return;
        t = NEXT(lab);
        TupRemoveLabel(lab);
        for (;;) {
            TUPLE* next;

            if (t == 0)
                return;
            next = NEXT(t);
            switch (K(t)) {
            case TK_RETURN:
                FG_DELETE(t);
                return;
            case TK_BLOCK:
                t = next;
                continue;
            case TK_BRANCH: {
                TUPLE* tgt = 0;
                int wasGoto;

                if (K(SRC(t)) == TK_CODEADDR && LBLSSR(SRC(t))->cls == 3)
                    tgt = BR_TARGET(t);
                wasGoto = IS_GOTO(t);
                TupFreeList(t->u.br.ccsetters);
                t->u.br.ccsetters = 0;
                TupRemove(t);
                if (tgt != 0 && next != tgt)
                    FgRemoveUnusedCodeBlock(f, tgt);
                t = next;
                if (wasGoto)
                    return;
                continue;
            }
            case TK_SWITCH:
                TupFreeList(t->u.sw.cases);
                t->u.sw.cases = 0;
                TupRemove(t);
                t = next;
                continue;
            case TK_EXIT:
                return;
            case TK_LABEL:
                lab = t;
                if (!FgCanRemoveLabel(lab))
                    return;
                goto restart;
            default:
                FG_DELETE(t);
                t = next;
                continue;
            }
        }
restart:
        ;
    }
}

// 10b2dff0: `jcc L; goto M; L:` becomes `jncc M; L:`
int __fastcall FgFixInvertedBranches(TUPLE* jcc)
{
    TUPLE* g = NEXT(jcc);
    TUPLE* p;

    if (g == 0)
        return 0;
    while (!(K(g) == TK_BRANCH && IS_GOTO(g) && GOTO_TO_LABEL(g) && !IS_NONLOCAL(g))) {
        if (IS_INSTR(g) || K(g) == TK_LABEL)
            return 0;
        g = NEXT(g);
        if (g == 0)
            return 0;
    }
    for (p = NEXT(g); p != 0; p = NEXT(p)) {
        if (K(p) == TK_LABEL && p == BR_TARGET(jcc)) {
            if (PogoFlag != 0)
                PogoTupInvertCBranch(jcc);
            TupInvertCBranchCondCode(jcc);
            TupReplaceBranchTarget(jcc, BR_TARGET(g), 0);
            LINE(jcc) = LINE(g);
            TupFreeList(g->u.br.ccsetters);
            g->u.br.ccsetters = 0;
            TupRemove(g);
            return 1;
        }
        if (IS_INSTR(p) || OPC(p) == 0x301)
            break;
    }
    return 0;
}

// 10b2e100: `jcc L; goto L` : the jcc is redundant
static int __fastcall FgRemoveChainCondUncondBranches(TUPLE* jcc)
{
    TUPLE* t;

    for (t = NEXT(jcc); t != 0 && K(t) != TK_LABEL; t = NEXT(t)) {
        if (IS_GOTO(t) && GOTO_TO_LABEL(t) && !IS_NONLOCAL(t) && BR_TARGET(jcc) == BR_TARGET(t)) {
            if (PogoFlag != 0)
                PogoTupCondToUncondBranch(jcc, 0);
            FgRemoveBranch(jcc);
            return 1;
        }
        if (IS_INSTR(t))
            return 0;
    }
    return 0;
}

static TUPLE* TupUnlinkRet(TUPLE* t)
{
    TupUnlink(t);
    return t;
}

// does any operand of list a partially interfere with any operand of list b?
static __forceinline int AnyPartialInterf(TUPLE* a, TUPLE* b)
{
    TUPLE* x;
    TUPLE* y;

    for (x = a; x != 0; x = NEXT(x))
        for (y = b; y != 0; y = NEXT(y))
            if (ItfPartialInterf(x, y))
                return 1;
    return 0;
}

// 10b2e1b0: tail merge: `A...; jmp L` and `B...; L:` end in the same instructions; keep one copy before L
int __fastcall FgTryTailMerge(TUPLE* jmp, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init)
{
    TUPLE* label;
    TUPLE* startA;
    TUPLE* startB;
    int matched = 0;
    int progress;

    if (PogoFlag == 1)
        return 0;
    label = BR_TARGET(jmp);
    startA = FgDagFindStartTuple(jmp, label);
    if (startA == jmp)
        return 0;
    startB = FgDagFindStartTuple(label, jmp);
    if (startB == label)
        return 0;
    // A: the straight-line code before the jmp; B: the code before the label
    FgDagInitializeGraphHelper(ga, *init);
    DagBuildGraph(ga, startA, PREV(jmp));
    FgDagRemoveUserLabelNodes(ga);
    FgDagUseTailNode(ga, (DAGNODE*)ga->g.last);
    FgDagInitializeGraphHelper(gb, *init);
    DagBuildGraph(gb, startB, PREV(label));
    FgDagRemoveUserLabelNodes(gb);
    FgDagUseTailNode(gb, (DAGNODE*)gb->g.last);
    *init = 0;
    do {
        DAGNODE* nb;

        progress = 0;
        for (nb = DHEAD(gb); nb != 0; nb = DNEXT(nb)) {
            TUPLE* tb = nb->tup;

            if (K(tb) == TK_LABEL) {
                // a label of B moves out ahead of the merged run
                DagMoveOut(gb, nb, label);
                FgDagMoveUserLabels(PREV(tb), tb, &gb->anchor);       // [oldprev read before the move in the original]
                progress = 1;
                DagReadyRemove(gb, nb);
                FgDagUseTailNode(gb, nb);
            } else {
                DAGNODE* na;

                for (na = DHEAD(ga); na != 0; na = DNEXT(na)) {
                    TUPLE* ta = na->tup;

                    if (K(ta) == TK_LABEL) {
                        TUPLE* oldprev = PREV(ta);

                        TupMoveBefore(ta, ga->anchor ? ga->anchor : jmp);
                        ga->anchor = na->tup;
                        progress = 1;
                        FgDagMoveUserLabels(oldprev, na->tup, &ga->anchor);
                        DagReadyRemove(ga, na);
                        FgDagUseTailNode(ga, na);
                        ga->moved |= 1;
                    } else if (FgMdInstrsMatch(ta, tb)) {
                        TUPLE* oldprev;

                        matched = 1;
                        // B's copy of the instruction goes before the run in front of the label
                        oldprev = PREV(tb);
                        TupMoveBefore(tb, gb->anchor ? gb->anchor : label);
                        gb->anchor = nb->tup;
                        FgDagMoveUserLabels(oldprev, nb->tup, &gb->anchor);
                        DagReadyRemove(gb, nb);
                        FgDagUseTailNode(gb, nb);
                        // and A's goes before the jmp
                        oldprev = PREV(ta);
                        TupMoveBefore(ta, ga->anchor ? ga->anchor : jmp);
                        ga->anchor = na->tup;
                        ga->moved |= FgDagMoveUserLabels(oldprev, na->tup, &ga->anchor) & 1;
                        DagReadyRemove(ga, na);
                        FgDagUseTailNode(ga, na);
                        progress = 1;
                        break;
                    }
                }
            }
        }
    } while (progress);
    if (matched) {
        TUPLE* tA = PREV(ga->anchor);       // the tuple before A's merged run
        TUPLE* tB = PREV(gb->anchor);       // the tuple before B's merged run
        TUPLE* nl;

        if (PogoFlag == 2)
            PogoFgFixMerge(tB, NEXT(tA), jmp, label, 0);
        if (ga->moved & 1) {
            FgRelocateLabelsForMerge(tB, label, tA, jmp, (unsigned long)-1, 1);
            FgRemoveDeadRelocatedLabels();
        }
        FgMergeInterferenceInfo(PREV(jmp), PREV(label), NEXT(tA), NEXT(tB), 0);
        nl = TupFindOrMakeAnAdjacentLabel(tB);
        TupReplaceBranchTarget(jmp, nl, 0);
        TupRemoveRange(NEXT(tA), jmp);
        return 1;
    }
    return 0;
}

// 10b2e700: cross jumping: `jcc Lx; i1; jmp L; Lx: i2; L:` where i1 and i2 write the same thing: hoist one of them
TUPLE* __fastcall FgCrossJumpRemove(TUPLE* jmp)
{
    int independent = 1;
    TUPLE* i1 = TupFindPrevLabelOrInstrBB(jmp);
    TUPLE* L;
    TUPLE* i2;
    TUPLE* lx;
    TUPLE* jcc;

    if (!(K(SRC(jmp)) == TK_CODEADDR && LBLSSR(SRC(jmp))->cls == 3 && (L = BR_TARGET(jmp)) != 0))
        return 0;
    i2 = TupFindPrevLabelOrInstrBB(L);
    if (i1 == 0 || i2 == 0 || K(i1) != TK_INSTR || K(i2) != TK_INSTR)
        return 0;
    if (DST(i1) == 0 || SRC(i1) == 0 || DST(i2) == 0 || SRC(i2) == 0)
        return 0;
    if (K(DST(i1)) == TK_SYMSET || K(DST(i2)) == TK_SYMSET || OPC(i1) == 0x298 || OPC(i2) == 0x298)
        return 0;
    if (!TupAreSameFinalLeaf(DST(i1), DST(i2)))
        return 0;
    {
        unsigned short t1 = i1->u.h.type >> 12, t2 = i2->u.h.type >> 12;

        if (t1 == 5 || t2 == 5 || t1 == 0xd || t1 == 0xe || t1 == 0xf || t2 == 0xd || t2 == 0xe || t2 == 0xf)
            return 0;
    }
    // memory operands on both sides make the two instructions dependent
    if ((K(DST(i1)) == TK_INDIR || K(SRC(i1)) == TK_INDIR) && (K(DST(i2)) == TK_INDIR || K(SRC(i2)) == TK_INDIR))
        independent = 0;
    else if (!((K(DST(i1)) != TK_INDIR && K(SRC(i1)) != TK_INDIR) || (K(DST(i2)) != TK_INDIR && K(SRC(i2)) != TK_INDIR)))
        independent = 0;
    lx = TupFindPrevLabelOrInstrBB(i2);
    if (lx == 0 || K(lx) != TK_LABEL || TupFindPrevLabelOrInstrBB(lx) != jmp)
        return 0;
    jcc = TupFindPrevLabelOrInstrBB(i1);
    if (jcc == 0 || K(jcc) != TK_BRANCH || jcc->u.br.ccsetters == 0 || BR_TARGET(jcc) != lx)
        return 0;
    if (PogoFlag == 2 && Speed != 0 && PogoBiasedBranch(jcc, 0))
        return 0;
    if (independent) {
        // i1 can move above the jcc when its destination does not feed the jcc and i2 does not read it
        if (AnyPartialInterf(SRC(jcc), DST(i1)))
            independent = 0;
        else if (AnyPartialInterf(DST(i1), SRC(i2)))
            return 0;
        if (independent) {
            TupRemoveBranch(jmp);
            TupMoveBefore(TupUnlinkRet(i1), jcc);       // i1 before the jcc
            TupInvertCBranch(jcc);
            TupReplaceBranchTarget(jcc, L, 0);
            return L;
        }
    }
    if (AnyPartialInterf(SRC(jcc), DST(i2)))
        return 0;
    // an `xor r,r` i1 (all operands the same register) is exempt from the next check
    {
        TUPLE* s0 = SRC(i1);
        int xorSelf = OPC(i1) == 0x34 && K(s0) == TK_REG && NEXT(s0) != 0 && K(NEXT(s0)) == TK_REG
                      && DST(i1)->u.reg.sym == s0->u.reg.sym && s0->u.reg.sym == NEXT(s0)->u.reg.sym;

        if (!xorSelf && AnyPartialInterf(DST(i2), SRC(i1)))
            return 0;
    }
    // Lx must be referenced by the jcc only
    {
        TBRLIST* r;

        for (r = (TBRLIST*)lx->u.label.refs; r != 0; r = (TBRLIST*)NEXT((TUPLE*)r))
            if (r->tup != jcc)
                return 0;
    }
    TupRemoveBranch(jmp);
    TupMoveBefore(TupUnlinkRet(i2), jcc);               // i2 before the jcc
    TupInsertAfter(jcc, TupUnlinkRet(i1));              // i1 after it: executes only when the jcc falls through
    TupReplaceBranchTarget(jcc, L, 0);
    return L;
}

// 10b2eb00: head merge: `cmp; jcc L; X...` and `L: X...` start with the same instructions: hoist one copy above the cmp
int __fastcall FgTryHeadMerge(TUPLE* jcc, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init)
{
    TUPLE* label;
    TUPLE* endA;
    TUPLE* endB;
    TUPLE* insertAt;        // the flag setter before the jcc when merged code may go above it, else the jcc
    int beforeCmp;
    int merged = 0;

    if (PogoFlag == 1)
        return 0;
    label = BR_TARGET(jcc);
    if (!FgOnePathToLabel(label))
        return 0;
    endA = FgDagFindEndTuple(jcc, 0);
    if (endA == jcc)
        return 0;
    endB = FgDagFindEndTuple(label, jcc);
    if (endB == label)
        return 0;
    FgDagInitializeGraphHelper(ga, *init);
    DagBuildGraph(ga, NEXT(jcc), endA);
    FgDagRemoveUserLabelNodes(ga);
    FgDagUseHeadNode(ga, (DAGNODE*)ga->g.first);
    FgDagInitializeGraphHelper(gb, *init);
    DagBuildGraph(gb, NEXT(label), endB);
    FgDagRemoveUserLabelNodes(gb);
    FgDagUseHeadNode(gb, (DAGNODE*)gb->g.first);
    *init = 0;
    insertAt = PREV(jcc);
    beforeCmp = IS_INSTR(insertAt) && FgTupInterferesWithJcc(insertAt, jcc) && !TupFindSrcRegInterf(insertAt, &RegSym[R_FLAGS_]);
    if (!beforeCmp)
        insertAt = jcc;
    for (;;) {
        int progress = 0;
        int blocked = 0;
        DAGNODE* na;

        for (na = DHEAD(ga); na != 0 && !progress && !blocked; na = DNEXT(na)) {
            DAGNODE* nb;

            for (nb = DHEAD(gb); nb != 0; nb = DNEXT(nb)) {
                TUPLE* ta = na->tup;
                TUPLE* tb = nb->tup;
                TUPLE* at;

                if (!FgMdInstrsMatch(ta, tb))
                    continue;
                if (beforeCmp) {
                    if (EhTupIsAsyncStateUpdate(ta))
                        goto settle;
                    if (FgTupInterferesWithCCSetter(ta, insertAt, jcc)) {
                        blocked = 1;
                        break;
                    }
                } else if (FgTupInterferesWithJcc(ta, jcc)) {
                    // cannot move above the jcc: drop both nodes from the ready lists
                    DagReadyRemove(ga, na);
                    DagReadyRemove(gb, nb);
                    break;
                }
                // A's instruction goes right after the jcc (behind the previous one), B's right after the label
                at = ga->anchor ? ga->anchor : jcc;
                {
                    TUPLE* oldprev = PREV(ta);

                    FG_UNLINK(ta);
                    NEXT(ta) = NEXT(at);
                    NEXT(at) = ta;
                    PREV(ta) = at;
                    PREV(NEXT(ta)) = ta;
                    ga->anchor = na->tup;
                    FgDagMoveUserLabels(oldprev, na->tup, 0);
                }
                DagReadyRemove(ga, na);
                FgDagUseHeadNode(ga, na);
                at = gb->anchor ? gb->anchor : label;
                {
                    TUPLE* oldprev = PREV(tb);

                    FG_UNLINK(tb);
                    NEXT(tb) = NEXT(at);
                    NEXT(at) = tb;
                    PREV(tb) = at;
                    PREV(NEXT(tb)) = tb;
                    gb->anchor = nb->tup;
                    gb->moved |= FgDagMoveUserLabels(oldprev, nb->tup, 0) & 1;
                }
                DagReadyRemove(gb, nb);
                FgDagUseHeadNode(gb, nb);
                progress = 1;
                break;
            }
        }
settle:
        if (beforeCmp) {
            if (!progress) {
                if (!blocked)
                    break;
                // the flag setter is in the way: merge what we have above it and carry on below the jcc
                if (ga->anchor != 0 && gb->anchor != 0) {
                    FgDoHeadMerge(ga, gb, insertAt, jcc, label);
                    gb->anchor = 0;
                    ga->anchor = 0;
                    merged = 1;
                }
            }
            beforeCmp = 0;
            insertAt = jcc;
            continue;
        }
        if (!progress)
            break;
    }
    if (ga->anchor != 0 && gb->anchor != 0) {
        FgDoHeadMerge(ga, gb, insertAt, jcc, label);
        merged = 1;
    }
    return merged;
}

// tuple.c's TupMoveBefore, inlined here as it is in the original (LTCG across modules)
static __forceinline void FgMoveBeforeInline(TUPLE* t, TUPLE* a)
{
    if (PREV(t))
        NEXT(PREV(t)) = NEXT(t);
    if (NEXT(t))
        PREV(NEXT(t)) = PREV(t);
    PREV(t) = 0;
    NEXT(t) = 0;
    PREV(t) = PREV(a);
    PREV(a) = t;
    NEXT(t) = a;
    NEXT(PREV(t)) = t;
}

// 10b2ef20: finish a head merge: the merged run (after the jcc) now precedes the flag setter and the jcc
void __fastcall FgDoHeadMerge(FGDAGGRAPH* ga, FGDAGGRAPH* gb, TUPLE* cmp, TUPLE* jcc, TUPLE* label)
{
    TUPLE* after = NEXT(ga->anchor);

    if (PogoFlag == 2)
        PogoFgFixMerge(jcc, NEXT(label), NEXT(gb->anchor), after, 0);
    if (gb->moved & 1) {
        FgRelocateLabelsForMerge(jcc, after, label, NEXT(gb->anchor), (unsigned long)-1, 1);
        FgRemoveDeadRelocatedLabels();
    }
    if (cmp != jcc)
        FgMoveBeforeInline(cmp, after);
    FgMoveBeforeInline(jcc, after);
    TupRemoveRange(NEXT(label), NEXT(gb->anchor));
}

// 10b2eff0: loop inversion for size: `top: body; test; jcc top` shares the test with the entry jump
int __fastcall FgTryLoopInversion(FUNC* f, TUPLE* jmp, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init)
{
    TUPLE* label;
    TUPLE* a;               // the branch found by FgIsInvBranch
    TUPLE* tgt = 0;
    TUPLE* startA;          // the run before the jump
    TUPLE* startB;          // the run before the inverted branch
    TBRLIST* r;
    int matched = 0;
    int progress;

    if (PogoFlag == 1 || Speed != 0)
        return 0;
    label = BR_TARGET(jmp);
    a = FgIsInvBranch(jmp, label);
    if (a == 0) {
        // look through the other branches to the label for one that is an inverted-test jump
        for (r = (TBRLIST*)label->u.label.refs; r != 0; r = (TBRLIST*)NEXT((TUPLE*)r)) {
            TUPLE* br = r->tup;

            if (IS_GOTO(br) && (a = FgIsInvBranch(jmp, br)) != 0) {
                tgt = NEXT(br);
                break;
            }
        }
        if (r == 0)
            return 0;
    } else
        tgt = 0;
    if (tgt != 0) {
        TUPLE* p;

        for (p = NEXT(a); p != tgt; p = NEXT(p))
            if (K(p) != TK_BRANCH)
                return 0;
    }
    startA = FgDagFindStartTuple(jmp, a);
    if (startA == a)
        return 0;
    startB = FgDagFindStartTuple(a, label);
    if (startB == label)
        return 0;
    FgDagInitializeGraphHelper(ga, *init);
    DagBuildGraph(ga, startA, PREV(jmp));
    FgDagRemoveUserLabelNodes(ga);
    FgDagUseTailNode(ga, (DAGNODE*)ga->g.last);
    FgDagInitializeGraphHelper(gb, *init);
    DagBuildGraph(gb, startB, PREV(a));
    FgDagRemoveUserLabelNodes(gb);
    FgDagUseTailNode(gb, (DAGNODE*)gb->g.last);
    *init = 0;
    do {
        DAGNODE* na;

        progress = 0;
        for (na = DHEAD(ga); na != 0; na = DNEXT(na)) {
            TUPLE* ta = na->tup;

            if (K(ta) == TK_LABEL) {
                ga->moved |= 1;
                ga->anchor = ta;
                progress = 1;
                FgDagMoveUserLabels(PREV(ta), ta, &ga->anchor);
                DagReadyRemove(ga, na);
                FgDagUseTailNode(ga, na);
            } else {
                DAGNODE* nb;

                for (nb = DHEAD(gb); nb != 0; nb = DNEXT(nb)) {
                    TUPLE* tb = nb->tup;

                    if (K(tb) == TK_LABEL) {
                        gb->moved |= 1;
                        gb->anchor = tb;
                        progress = 1;
                        FgDagMoveUserLabels(PREV(tb), tb, &gb->anchor);
                        DagReadyRemove(gb, nb);
                        FgDagUseTailNode(gb, nb);
                    } else if (FgMdInstrsMatch(ta, tb)) {
                        TUPLE* oldprev = PREV(ta);

                        TupMoveBefore(ta, ga->anchor ? ga->anchor : jmp);
                        ga->anchor = na->tup;
                        FgDagMoveUserLabels(oldprev, na->tup, 0);
                        DagReadyRemove(ga, na);
                        FgDagUseHeadNode(ga, na);
                        oldprev = PREV(tb);
                        TupMoveBefore(tb, gb->anchor ? gb->anchor : a);
                        gb->anchor = nb->tup;
                        gb->moved |= FgDagMoveUserLabels(oldprev, nb->tup, 0) & 1;
                        DagReadyRemove(gb, nb);
                        FgDagUseHeadNode(gb, nb);
                        matched = 1;
                        progress = 1;
                        break;
                    }
                }
            }
        }
    } while (progress);
    if (matched) {
        TUPLE* pa = PREV(ga->anchor);
        TUPLE* pb = PREV(gb->anchor);
        TUPLE* lab;

        if (PogoFlag == 2) {
            // move the counts of the removed jump onto the inverted one
            u32* c1 = (u32*)a->u.ins.x20.pogo;
            u32* c0 = (u32*)jmp->u.ins.x20.pogo;

            PogoFgFixMerge(pb, NEXT(pa), jmp, a, 0);
            *(i64*)(c1 + 10) += *(i64*)(c0 + 8);
            *(i64*)(c1 + 8) += *(i64*)(c0 + 10);
        }
        if (ga->moved & 1) {
            FgRelocateLabelsForMerge(pb, a, pa, jmp, (unsigned long)-1, 1);
            FgRemoveDeadRelocatedLabels();
        }
        TupRemoveRange(NEXT(pa), NEXT(jmp));
        if (LINE(pb) != 0) {
            LineOffset = LINE(pb);
            LineNumber = f->baseLine + LineOffset;
        }
        lab = TupMakeLabel(newlabel());
        TupInsertAfter(pb, lab);
        LINE(lab) = 0;
        if (LINE(pa) != 0) {
            LineOffset = LINE(pa);
            LineNumber = f->baseLine + LineOffset;
        }
        TupMakeBranch(JMP_OPC, 0, lab, 0, 0, TupInsertBefore, NEXT(pa));
        return 1;
    }
    return 0;
}

// 10b2f560: walk back from t (step finds the previous label or instruction) to the instruction that sets the flags
TUPLE* __fastcall FgFindCompare(TUPLE* t, TUPLE* (__fastcall *step)(TUPLE*))
{
    for (;;) {
        do {
            t = step(t);
            if (t == 0)
                return 0;
        } while (IS_INSTR(t) && !((1 << K(t)) & KMASK_BRANCH_SWITCH) && K(t) != TK_RETURN
                 && TupFindDstRegInterf(t, &RegSym[R_FLAGS_]) == 0);
        if (K(t) != TK_LABEL)
            break;
        if (!FgCanRemoveLabel(t))
            return t;
    }
    return t;
}

#define IFL_SETSCC 4        // INSTRHDR iflags bit2: the instruction sets the condition codes [I]

// 10b2f5c0: can the compare `cmp` (the one found before a second jcc) be reused for the jcc `br`? Returns the tuple
// after it (the second jcc, or a label/instruction) when so.
TUPLE* __fastcall FgCompareMergeHelper(TUPLE* cmp, TUPLE* cmp0, TUPLE* br, int useTarget)
{
    unsigned bit;
    TUPLE* anchor;
    TUPLE* pc;
    TUPLE* nxt;
    TUPLE* flagsLeaf;
    TUPLE* s;

    if (cmp == 0 || !(OPC(cmp) == 0x2f || OPC(cmp) == 0x33 || OPC(cmp) == 0x30))
        return 0;
    if (cmp0 == cmp || !FgAreSameCompare(br, cmp, cmp0, 0))
        return 0;
    bit = (cmp0->u.h.iflags >> 2) & 1;
    if (bit != ((cmp->u.h.iflags >> 2) & 1))
        return 0;
    anchor = br;
    if (useTarget)
        anchor = BR_TARGET(br);
    while (K(NEXT(anchor)) == TK_PRAGMA)
        anchor = NEXT(anchor);
    pc = cmp;
    if (bit != 0) {
        pc = PREV(cmp);
        if (((PREV(cmp0)->u.h.iflags ^ pc->u.h.iflags) & IFL_SETSCC) != 0)
            return 0;
    }
    if (pc != NEXT(anchor)) {
        for (s = SRC(cmp); s != 0; s = NEXT(s))
            if (ItfKilledInRange(s, NEXT(anchor), pc))
                return 0;
    }
    nxt = TupFindNextLabelOrInstr(cmp);
    if (K(nxt) == TK_BRANCH && nxt->u.br.ccsetters != 0)
        flagsLeaf = SRC(nxt);
    else
        flagsLeaf = TupMakePhysReg(R_FLAGS_, 0x9000);
    if (anchor == PREV(pc) || !ItfKilledInRange(flagsLeaf, PREV(pc), anchor))
        return nxt;
    if (!(K(nxt) == TK_BRANCH && nxt->u.br.ccsetters != 0))
        TupFree(flagsLeaf);
    return 0;
}

// 10b2f700: two jccs on the same compare (cmp; jcc A; ...; cmp; jcc B): drop the second compare
int __fastcall FgCompareMerge(TUPLE* cmp, TUPLE* br, TUPLE** pnext)
{
    TUPLE* s;
    TUPLE* tf;              // first non-pragma tuple at the branch target
    TUPLE* c1;
    TUPLE* r;
    TUPLE* found;
    unsigned char merged;
    volatile i64 alignpad = 0;      // force an 8-byte-aligned frame

    (void)alignpad;
    if (PogoFlag == 1)
        return 0;
    if (NEXT(cmp) != br) {
        for (s = SRC(cmp); s != 0; s = NEXT(s))
            if (ItfKilledInRange(s, NEXT(cmp), br))
                return 0;
    }
    tf = NEXT(BR_TARGET(br));
    while (K(tf) == TK_PRAGMA)
        tf = NEXT(tf);
    c1 = tf;
    if ((cmp->u.h.iflags & IFL_SETSCC) && (tf->u.h.iflags & IFL_SETSCC)) {
        TUPLE* pc = PREV(cmp);
        TUPLE* nx = NEXT(tf);

        c1 = nx;
        if (!(IS_INSTR(pc) && IS_INSTR(nx) && (pc->u.h.iflags & IFL_SETSCC) && (nx->u.h.iflags & IFL_SETSCC))
            || pc == tf || !FgMdInstrsMatch(pc, nx))
            c1 = 0;
    }
    r = FgCompareMergeHelper(c1, cmp, br, 1);
    merged = r != 0;
    if (merged)
        TupReplaceBranchTarget(br, TupFindOrMakeAnAdjacentLabel(r), 0);
    found = FgFindCompare(br, TupFindNextLabelOrInstr);
    if (found != 0 && (cmp->u.h.iflags & IFL_SETSCC) && (found->u.h.iflags & IFL_SETSCC)) {
        TUPLE* pc = PREV(cmp);
        TUPLE* pf = PREV(found);

        if (!(IS_INSTR(pc) && IS_INSTR(pf) && (pc->u.h.iflags & IFL_SETSCC) && (pf->u.h.iflags & IFL_SETSCC)))
            found = 0;
        else if (!FgMdInstrsMatch(pc, pf))
            return merged;
    }
    r = FgCompareMergeHelper(found, cmp, br, 0);
    if (r == 0)
        return merged;
    FgAreSameCompare(br, found, cmp, 1);
    if (K(r) == TK_BRANCH && r->u.br.ccsetters != 0) {
        unsigned c1cc = TCC(br);
        unsigned c2cc = TCC(r);

        if (c1cc != c2cc) {
            if (!(TupCCChain[c2cc] & (1u << c1cc))) {
                if ((TupCCChain[c1cc] & (1u << c2cc)) && BR_TARGET(br) == BR_TARGET(r)
                    && TupFindNextLabelOrInstr(br) == found) {
                    if (PogoFlag == 2) {
                        i64* dst = (i64*)((char*)r->u.ins.x20.pogo + 0x20);
                        i64* src = (i64*)((char*)br->u.ins.x20.pogo + 0x20);

                        *dst += *src;
                    }
                    TupRemoveBranch(br);
                }
                goto out;
            }
        }
        TupFreeList(r->u.br.ccsetters);
        r->u.br.ccsetters = 0;
        TupRemove(r);
    }
out:
    if (*pnext == found)
        *pnext = NEXT(found);
    FG_DELETE(found);
    return 1;
}

// 10b2f940: how does the instruction treat the condition codes when the branch that reads them is inverted?
// 1 = barrier (nothing after it matters), 2 = reads them and *newOp is its inverse opcode (0 = same), 0 = unrelated
int __fastcall FgCheckConditionalInversion(TUPLE* t, unsigned long* newOp)
{
    unsigned op;

    if (K(t) == TK_BLOCK || K(t) == TK_CALL || K(t) == TK_RETURN || K(t) == TK_EXIT || K(t) == TK_SWITCH)
        return 1;
    if (K(t) == TK_LABEL)
        goto zero;
    if (!IS_INSTR(t))
        goto zero;
    op = OPC(t);
    if (op == 0 || op > 0x272)
        goto zero;
    if ((Opcode_dope[op] & 4) == 0)
        return (Opcode_dope[op] >> 1) & 1;
    if (K(t) == TK_BRANCH) {
        if (t->u.br.ccsetters == 0 && !IS_CBRANCH(t))
            return 1;
        return 2;
    }
    if (op == 0x31 || op == 0x2c)
        return 2;
    switch (op) {
    case 0x1d3: *newOp = 0x1d4; return 2;
    case 0x18:  *newOp = 0x19; return 2;
    case 0x19:  *newOp = 0x18; return 2;
    case 0x1d4: *newOp = 0x1d3; return 2;
    case 0x1d5: *newOp = 0x1d6; return 2;
    case 0x1d6: *newOp = 0x1d5; return 2;
    case 0x1d7: *newOp = 0x1d8; return 2;
    case 0x1d8: *newOp = 0x1d7; return 2;
    case 0x1d9: *newOp = 0x1da; return 2;
    case 0x1da: *newOp = 0x1d9; return 2;
    case 0x1db: *newOp = 0x1dc; return 2;
    case 0x1dc: *newOp = 0x1db; return 2;
    case 0x1dd: *newOp = 0x1de; return 2;
    case 0x1de: *newOp = 0x1dd; return 2;
    case 0x1df: *newOp = 0x1e0; return 2;
    case 0x1e0: *newOp = 0x1df; return 2;
    case 0x1e1: *newOp = 0x1e2; return 2;
    case 0x1e2: *newOp = 0x1e1; return 2;
    case 0x1e4: case 0x1e5: *newOp = 0x1e5; return 2;
    case 0x1e6: case 0x1e7: *newOp = 0x1e7; return 2;
    case 0x1e8: *newOp = 0x1e9; return 2;
    case 0x1e9: *newOp = 0x1e8; return 2;
    case 0x1ea: case 0x1eb: *newOp = 0x1eb; return 2;
    case 0x1ec: case 0x1ed: *newOp = 0x1ec; return 2;
    case 0x1ee: *newOp = 0x1ef; return 2;
    case 0x1ef: *newOp = 0x1ee; return 2;
    case 0x1f0: *newOp = 0x1f1; return 2;
    case 0x1f1: *newOp = 0x1f0; return 2;
    case 0x1f2: case 0x1f3: *newOp = 0x1f3; return 2;
    case 0x1f4: *newOp = 0x1f8; return 2;
    case 0x1f5: *newOp = 0x1f9; return 2;
    case 0x1f6: *newOp = 0x1fa; return 2;
    case 0x1f7: *newOp = 0x1fb; return 2;
    case 0x1f8: *newOp = 0x1f4; return 2;
    case 0x1f9: *newOp = 0x1f5; return 2;
    case 0x1fa: *newOp = 0x1f6; return 2;
    case 0x1fb: *newOp = 0x1f7; return 2;
    }
zero:
    return 0;
}

// 10b2fcc0: invert the opcodes of the flag readers after a compare whose operands are being swapped
int __fastcall FgInvertConditional(TUPLE* t)
{
    TUPLE* t0 = NEXT(t);
    TUPLE* p = t0;
    unsigned long newOp;
    int n = 0;
    int r;

    if (p != 0) {
        while ((r = FgCheckConditionalInversion(p, &newOp)) != 1) {
            switch (r) {
            case 2:
                n++;
                break;
            }
            if ((IS_INSTR(p) && OPC(p) != 0 && OPC(p) < 0x273 && (Opcode_dope[OPC(p)] & 2)) || (p = NEXT(p)) == 0)
                break;
        }
        if (n != 0) {
            for (; t0 != 0; t0 = NEXT(t0)) {
                newOp = 0;
                r = FgCheckConditionalInversion(t0, &newOp);
                if (r != 0) {
                    if (r == 2 && newOp != 0)
                        OPC(t0) = newOp;
                    if (IS_INSTR(t0) && (Opcode_dope[OPC(t0)] & 2))
                        return 1;
                }
            }
        }
    }
    return 1;
}

// 10b2fd70: is cmpY the same compare as cmpX (equal, or with the operands swapped when brA can be reversed)?
int __fastcall FgAreSameCompare(TUPLE* brA, TUPLE* cmpX, TUPLE* cmpY, int doInvert)
{
    if (FgMdInstrsMatch(cmpY, cmpX))
        return 1;
    if (OPC(cmpY) == OPC(cmpX) && ((cmpY->u.h.type ^ cmpX->u.h.type) & 0xfff) == 0
        && TupAreSameFinalLeaf(SRC(cmpY), NEXT(SRC(cmpX)))
        && TupAreSameFinalLeaf(NEXT(SRC(cmpY)), SRC(cmpX))
        && TupAreSameFinalLeaf(DST(cmpY), DST(cmpX))) {
        if (OPC(cmpY) != 0x2f)
            return 1;
        if (TupFindPrevLabelOrInstrBB(brA) == cmpY) {
            TUPLE* n1 = TupFindNextInstr(brA);

            FTupCmpPasIndex++;          // [DAT_10d09f6c: a TupListUsesReg call counter]
            if (TupListUsesRegInternal(n1, SRC(NEXT(SRC(brA)))->u.reg.sym) == 0) {
                TUPLE* n2 = TupFindNextInstr(n1);

                FTupCmpPasIndex++;
                if (TupListUsesRegInternal(n2, SRC(NEXT(SRC(brA)))->u.reg.sym) == 0 && TupCCReverse[TCC(brA)] != 0) {
                    if (doInvert) {
                        TUPLE* a;
                        TUPLE* b;

                        if (FgInvertConditional(brA) == 0)
                            return 0;
                        // swap the compare's two operands and reverse the branch
                        a = SRC(cmpY);
                        b = NEXT(a);
                        SRC(cmpY) = b;
                        NEXT(b) = a;
                        NEXT(a) = 0;
                        TupReverseCBranch(brA);
                    }
                    return 1;
                }
            }
        }
    }
    return 0;
}

// 10b2fe90: does the block contain an EH/scope marker?
int __fastcall FgBlockHasEhMarker(BLOCK* b)
{
    TUPLE* t;

    for (t = NEXT(b->first); t != b->end; t = NEXT(t)) {
        switch (OPC(t)) {
        case 0x2c1: case 0x2c3: case 0x2ca: case 0x2cf: case 0x2d0: case 0x2d1: case 0x2d2: case 0x2d3:
        case 0x2d4: case 0x2d5: case 0x2d7: case 0x2df: case 0x2e0: case 0x2e8: case 0x2e9: case 0x2eb:
            return 1;
        }
    }
    return 0;
}

// 10b2ff00: block-level flow clean-up: implied gotos, branch/goto pairs, label runs, merging fall-through blocks
int __fastcall FgFlowOpts(FUNC* f)
{
    int changed = 0;
    BLOCK* b = NEXTBLK(FIRSTBLK(f));
    BLOCK* nextb;

    while (b != 0) {
        for (;;) {
            TUPLE* lab;
            TUPLE* e;

            nextb = NEXTBLK(b);
            if (FgRemoveImpliedGoto(b, f)) {
                changed = 1;
                continue;
            }
            if (FgSimplifyBranchGotoPairs(b, f)) {
                changed = 1;
                continue;
            }
            if (FgCoalesceLabelsBlks(b, f))
                goto back;
            lab = NEXT(b->first);
            if (K(lab) == TK_LABEL) {
                TBRLIST* refs = (TBRLIST*)lab->u.label.refs;

                if (refs != 0 && refs->tup != 0 && NEXT((TUPLE*)refs) == 0 && refs->tup == PREV(lab) && OPC(refs->tup) == 0x2c0) {
                    TUPLE* g = PREV(lab);

                    TupUnlink(g);
                    TupFree(g);
                }
                if (FgCanRemoveLabel(lab)) {
                    TupRemoveLabel(lab);
                    goto back;
                }
            }
            if (nextb != 0 && nextb->loop != 0 && nextb->loop->head == nextb)
                break;
            e = b->end;
            if (NEXT(b->first) != e) {
                // a non-empty block: merge the next one into it when it only falls through
                TUPLE* l2;
                TUPLE* pe;

                if (FgBlockHasEhMarker(b) || nextb == 0 || FgBlockHasEhMarker(nextb)
                    || b == FIRSTBLK(f) || nextb == LASTBLK(f))
                    break;
                l2 = NEXT(nextb->first);
                if (K(l2) == TK_LABEL || nextb->n.preds == 0 || (BLOCK*)nextb->n.preds->src != b || b->n.succs->next_succ != 0)
                    break;
                pe = PREV(e);
                if (K(pe) == TK_EHINSTR && OPC(pe) == OPPROBE && OPC((TUPLE*)pe->u.ins.x20.probe) == 0xf)
                    break;
                if (K(l2) == TK_EHINSTR && OPC(l2) == OPPROBE) {
                    unsigned pk = OPC((TUPLE*)l2->u.ins.x20.probe);

                    if (pk == 0x10 || pk == 5)
                        break;
                }
                FgMergeBlock(f, b, nextb);
                changed = 1;
                break;
            }
            if (b->n.flags & 0x10000000)
                break;
            FgMergeBlock(f, b, nextb);          // an empty block merges into its successor
back:
            if (b->n.prev != 0)
                b = PREVBLK(b);
            changed = 1;
        }
        b = nextb;
    }
    return changed;
}

// 10b300a0: a run of blocks that hold nothing but labels collapses onto one label
int __fastcall FgCoalesceLabelsBlks(BLOCK* b, FUNC* f)
{
    int sawKeeper = 0;
    BLOCK* cur = b;
    BLOCK* last = b;        // the last block of the run
    BLOCK* keeper = b;      // the block whose label survives

    if (b == 0)
        return 0;
    for (;;) {
        BLOCK* bk = cur;
        TUPLE* lab = NEXT(bk->first);
        TUPLE* t;

        if (K(lab) != TK_LABEL || (bk->loop != 0 && bk->loop->head == bk))
            break;
        cur = NEXTBLK(bk);
        if (cur != 0 && cur->loop != 0 && cur->loop->head == cur)
            break;
        if (FgCantCoalesceLabel(lab)) {
            if (sawKeeper)
                break;
            sawKeeper = 1;
            keeper = bk;
        }
        if (LABEL_FLAGS(LABEL_SSR_(lab)) & LABEL_USER)
            keeper = bk;
        last = bk;
        for (t = NEXT(lab); t != bk->end; t = NEXT(t))
            if (K(t) != TK_PRAGMA || OPC(t) == 0x2f9)
                goto done;
        if (cur == 0)
            break;
    }
done:
    if (last == b)
        return 0;
    FgCoalesceLabelGroupBlks(NEXT(b->first), last->first, NEXT(keeper->first), f);
    return 1;
}

// 10b30170: fold the labels in [start .. last block tuple] into `keeper`: redirect their referrers, move the rest
void __fastcall FgCoalesceLabelGroupBlks(TUPLE* start, TUPLE* lastBlk, TUPLE* keeper, FUNC* f)
{
    TUPLE* stop = NEXT(lastBlk);
    TUPLE* t = start;
    int seenKeeper = 0;

    while (t != stop) {
        TUPLE* next = NEXT(t);

        if (t == keeper)
            seenKeeper = 1;
        else if (K(t) == TK_LABEL) {
            GREDGE* e = t->u.ins.x20.bb->n.preds;

            while (e != 0) {
                GREDGE* nx = e->next_pred;
                TUPLE* br = FgIsTransferTarget(t, keeper);

                if (br != 0) {
                    FgChangeSink((ARC*)e, keeper->u.ins.x20.bb, f);
                    TupReplaceBranchTarget(br, keeper, 0);
                }
                e = nx;
            }
            if (LABEL_FLAGS(LABEL_SSR_(t)) & LABEL_FLAG4)
                LABEL_FLAGS(LABEL_SSR_(keeper)) |= LABEL_FLAG4;
            if (!seenKeeper) {
                FG_UNLINK(t);
                NEXT(t) = NEXT(keeper);
                NEXT(keeper) = t;
                PREV(t) = keeper;
                PREV(NEXT(t)) = t;
            }
            if ((LABEL_FLAGS(LABEL_SSR_(t)) & LABEL_USER) == 0)
                TupRemoveLabel(t);
            else {
                // a user label stays reachable: hang it on the keeper's alias list
                TUPLE* q;

                FG_UNLINK(t);
                NEXT(t) = keeper->u.label.aliases;
                keeper->u.label.aliases = t;
                q = t;
                if (t->u.label.aliases != 0) {
                    while (NEXT(q) != 0)
                        q = NEXT(q);
                    NEXT(q) = t->u.label.aliases;
                    t->u.label.aliases = 0;
                }
            }
        } else if (OPC(t) == 0x300 && !seenKeeper) {
            FG_UNLINK(t);
            NEXT(t) = NEXT(keeper);
            NEXT(keeper) = t;
            PREV(t) = keeper;
            PREV(NEXT(t)) = t;
        }
        t = next;
    }
}

// 10b302f0: a block whose branch only goes to the next block: drop the branch
int __fastcall FgRemoveImpliedGoto(BLOCK* b, FUNC* f)
{
    BLOCK* next = NEXTBLK(b);
    GREDGE* e;
    TUPLE* last = PREV(b->end);
    GRAPH* g = &f->fg->g;

    if (next == 0 || b->n.succs == 0)
        return 0;
    for (e = b->n.succs; e != 0; e = e->next_succ)
        if ((BLOCK*)e->dst != next)
            return 0;
    if (K(last) == TK_BRANCH && !IS_NONLOCAL(last)) {
        if (IS_CBRANCH(last)) {
            GrDeleteEdge(g, b->n.succs);
            if (PogoFlag == 1)
                PogoTupCondToUncondBranch(last, 0);
        }
        FgRemoveBranch(last);
        return 1;
    }
    if (K(last) == TK_SWITCH && OPC(last) != 0x2ca) {
        ARC* a;

        while ((a = FgFindArc(b, next)) != 0)
            GrDeleteEdge(g, &a->e);
        FgAddArc(f, b, next);
        FgRemoveDeadCodeBeforeBranch(last);
        TupFreeList(last->u.sw.cases);
        last->u.sw.cases = 0;
        TupRemove(last);
        return 1;
    }
    return 0;
}

// 10b30420: `b: ...; jcc L` falling into `goto M`: make it `jncc M` falling into `goto L`
int __fastcall FgSimplifyBranchGotoPairs(BLOCK* b, FUNC* f)
{
    BLOCK* next = NEXTBLK(b);
    TUPLE* last = PREV(b->end);
    TUPLE* g;

    if (next != 0 && K(last) == TK_BRANCH && IS_CBRANCH(last) && GOTO_TO_LABEL(last) && !IS_NONLOCAL(last)) {
        g = TupFindNextLabelOrInstrBB(last);
        if (g != 0 && K(g) == TK_BRANCH && IS_GOTO(g) && TupHasBranchLabel(g) && !IS_NONLOCAL(g)) {
            GREDGE* e = b->n.succs;

            if (((BLOCK*)e->dst == next || (e = e->next_succ, (BLOCK*)e->dst == next)) && LBLSSR(SRC(g)) != LBLSSR(SRC(last))) {
                LOOP* lp = next->loop;

                // if the next block was the tail of b's loop, b becomes the tail
                if (lp != 0 && next == lp->tail && b->loop == lp) {
                    lp->tail = b;
                    next->loop = lp->parent;                // the original copies the enclosing loop here
                }
                FgJumpInvert(b, f);
                if (PogoFlag == 2) {
                    TUPLE* gt = (TUPLE*)((char*)g->u.ins.x20.pogo);

                    b->count = *(i64*)((char*)gt + 0x28);       // [uncertain: the arc counts of the swapped edges]
                }
                return 1;
            }
        }
    }
    return 0;
}

// 10b305d0: swap the two out-edges and targets of a jcc/goto block pair
BLOCK* __fastcall FgJumpInvert(BLOCK* b, FUNC* f)
{
    BLOCK* next = NEXTBLK(b);
    TUPLE* jcc = PREV(b->end);
    TUPLE* g;
    TUPLE* oldLab;
    GREDGE* eNext;          // b's edge to the old fall-through (becomes the one to the goto target)
    GREDGE* eOther;         // b's edge to the jcc's old target
    BLOCK* oldTarget;
    GREDGE* ng;

    for (g = NEXT(next->first); g != 0; g = NEXT(g)) {
        if (IS_INSTR(g))
            goto found;
        if (K(g) == TK_BLOCK)
            break;
    }
    g = 0;
found:
    eNext = b->n.succs;
    if ((BLOCK*)eNext->dst == next)
        eNext = eNext->next_succ;           // eNext: the edge to the jcc's old target block
    oldTarget = (BLOCK*)eNext->dst;
    oldLab = NEXT(oldTarget->first);
    if (PogoFlag != 0)
        PogoTupInvertCBranch(jcc);
    TupInvertCBranchCondCode(jcc);
    TupReplaceBranchTarget(jcc, BR_TARGET(g), 0);
    TupReplaceBranchTarget(g, oldLab, 0);
    ng = next->n.succs;
    FgChangeSink((ARC*)eNext, (BLOCK*)ng->dst, f);
    FgChangeSink((ARC*)ng, oldTarget, f);
    eOther = 0;
    (void)eOther;
    if (PogoFlag == 2) {
        ARC* a1 = (ARC*)b->n.succs;
        ARC* a2 = (ARC*)eNext;
        i64 c1 = a2->count;

        if (a1 == a2)
            a1 = (ARC*)a1->e.next_succ;
        a2->count = a1->count;
        a1->count = c1;
    }
    return oldTarget;
}

#define ENDS_RUN(t) (K(t) == TK_CALL || (K(t) == TK_BRANCH && IS_CBRANCH(t)))
#define ENDS_FLOW(t) (K(t) == TK_RETURN || IS_GOTO(t) || K(t) == TK_SWITCH)

// 10b306c0: common tail merge over all the plain gotos that branch to the label
int __fastcall FgTryCommonTailMerge(FUNC* f, TUPLE* label)
{
    unsigned pass = 0;
    int merged = 0;
    int again;
    TBRLIST* r;
    TBRLIST* r2;
    TUPLE* base;

    if (PogoFlag == 1)
        return 0;
    // f10 marks: 0 = plain goto still to try; -1 = not a candidate
    for (r = (TBRLIST*)label->u.label.refs; r != 0; r = (TBRLIST*)NEXT((TUPLE*)r)) {
        if (IS_GOTO(r->tup)) {
            r->f10 = 0;
            *(short*)((char*)r->tup + 0x1c) = 0;
        } else
            r->f10 = -1;
    }
    for (;;) {
        for (r = (TBRLIST*)label->u.label.refs; r != 0 && r->f10 == -1; r = (TBRLIST*)NEXT((TUPLE*)r))
            ;
        if (r == 0)
            return merged;
        base = r->tup;
        pass++;
        for (;;) {
            r2 = (TBRLIST*)NEXT((TUPLE*)r);
            for (;; r2 = (TBRLIST*)NEXT((TUPLE*)r2)) {
                if (r2 == 0) {
                    r->f10 = -1;
                    goto next_base;
                }
                if ((unsigned)r2->f10 < pass) {
                    if (FgDoCommonTailMerge(f, r2->tup, base, pass, &again))
                        break;
                    FCantMergeStackRef = 0;
                    r2->f10 = pass;
                }
            }
            merged = 1;
            if (label->u.label.refs != 0)
                FgRemoveDeadRelocatedLabels();
            FCantMergeStackRef = 0;
            if (again)
                goto next_base;
        }
next_base:
        ;
    }
}

// 10b307e0: merge the common instructions that precede branches a0 and b0 (plain gotos to the same place).
// Sets *swapped when the roles of the two were exchanged and the caller should continue with the other one.
int __fastcall FgDoCommonTailMerge(FUNC* f, TUPLE* a0, TUPLE* b0, unsigned long pass, int* swapped)
{
    TUPLE* pa = a0;
    TUPLE* pb = b0;
    TUPLE* aLabel;              // the label a0 jumps to
    TUPLE* endA = 0;            // where the run stopped at a return/goto/switch
    TUPLE* endB = 0;
    TUPLE* runB;
    TUPLE* t;
    char sawEnd = 0; int aLabels = 0, bLabels = 0;
    int whoHitLabel = 0;
    int n = 0, depth = 0;
    int limit;

    if (((a0->u.h.iflags | b0->u.h.iflags) & 8) == 0) {
        if (OPC(a0) <= 0 || OPC(a0) > 0x272 || OPC(b0) <= 0 || OPC(b0) > 0x272)
            return 0;
    } else if (SSR_FIELD(Function, 0x64, SYM*) == &RegSym[5])    // the frame is addressed from esp
        FCantMergeStackRef = 1;
    aLabel = BR_TARGET(a0);
    for (;;) {
        pa = PREV(pa);
        pb = PREV(pb);
        if (!sawEnd && ENDS_RUN(pa)) {
            sawEnd = 1;
            if (aLabels && bLabels) {
                FgRelocateLabelsForMerge(pb, b0, pa, a0, pass, 0);
                FgRemoveDeadRelocatedLabels();
                aLabels = 0;
            }
        }
        for (; K(pa) == TK_LABEL || OPC(pa) == 0x300; pa = PREV(pa)) {
            if (pa == aLabel)
                whoHitLabel = 1;
            aLabels = 1;
        }
        for (; K(pb) == TK_LABEL || OPC(pb) == 0x300; pb = PREV(pb)) {
            bLabels = 1;
            if (pa == aLabel)
                whoHitLabel = 2;
        }
        if (pa == b0 || pb == a0)
            break;
        if (depth != 0 && ENDS_FLOW(pa)) {
            endA = pa;
            endB = pb;
            break;
        }
        if (!FgMdInstrsMatch(pb, pa))
            break;
        if (OPC(pa) == 0x2bd)
            depth--;
        if (FWvmManagedNative != 0 && Wvm_flag == 0 && (OPC(pa) == 0xd || OPC(pa) == 0xe))
            break;
        depth++;
    }
    *swapped = 0;
    runB = pb;
    n = depth;
    if (n == 0)
        return 0;
    if (Speed != 0 && n == 1) {
        for (t = PREV(a0); t != 0 && !IS_INSTR(t); t = PREV(t))
            ;
        if (K(t) == TK_BRANCH && IS_CBRANCH(t))
            return 0;
    }
    limit = (Speed ? 0x12 : 0) + 2;
    if (whoHitLabel != 1) {
        if (Speed == 0 || FgTailMergeWithoutCheck(TupFindPrevLabelOrInstr(a0), a0))
            goto domerge;
    }
    if (whoHitLabel == 2 || !FgTailMergeWithoutCheck(TupFindPrevLabelOrInstr(b0), b0)) {
        // not free: allow it only when the code that moves is small
        int bytes = 0;
        unsigned sa = *(unsigned short*)((char*)a0 + 0x1c);
        unsigned sb = *(unsigned short*)((char*)b0 + 0x1c);
        unsigned big = sa > sb ? sa : sb;
        unsigned char scratch[68];

        for (t = NEXT(pa); bytes < limit; t = NEXT(t)) {
            if (t->u.h.iflags & 1)
                bytes += OPC(t) == 0x1e3 ? 8 : decode(0, t, scratch, 0, 0);
            if (t == a0)
                break;
        }
        if (bytes + (int)big <= limit) {
            if (endA == 0)
                return 0;
            runB = endB;
            pa = endA;
        }
        {
            int total = bytes + big + sb;

            *(unsigned short*)((char*)b0 + 0x1c) = total < limit ? total : limit;
        }
        if (whoHitLabel != 1)
            goto domerge;
    }
    // swap roles: merge into b0's copy and let the caller continue with the other branch
    *swapped = 1;
    t = a0; a0 = b0; b0 = t;
    {
        int tl = aLabels; aLabels = bLabels; bLabels = tl;
    }
    t = pa; pa = runB; runB = t;
domerge:
    if (PogoFlag == 2)
        PogoFgFixMerge(runB, NEXT(pa), a0, b0, 0);
    if (aLabels) {
        FgRelocateLabelsForMerge(runB, b0, pa, a0, pass, 1);
        FgRemoveDeadRelocatedLabels();
    }
    FgMergeInterferenceInfo(PREV(a0), PREV(b0), NEXT(pa), NEXT(runB), 0);
    t = runB;
    if (IS_INSTR(t))
        t = NEXT(t);
    while (K(t) == TK_BLOCK)
        t = NEXT(t);
    if (K(t) != TK_LABEL) {
        TUPLE* lab = TupMakeLabel(newlabel());

        TupInsertAfter(runB, lab);          // the merged code needs a label to be jumped to
        t = lab;
    }
    TupReplaceBranchTarget(a0, t, 0);
    TupRemoveRange(NEXT(pa), a0);
    if (OPC(a0) == 0x2c7 && K(PREV(b0)) != TK_RETURN) {
        OPC(a0) = 0x2c0;
        FChangeExitGotos = 1;
    }
    if (IS_GOTO(pa) || K(pa) == TK_SWITCH)
        FgRemoveDeadCodeAfterBranchOrReturn(Function, pa);
    return 1;
}

// 10b30d90: can the code before `t` be merged for free? (t is a return/goto, or a jcc over a chain of gotos to an OPSEG)
int __fastcall FgTailMergeWithoutCheck(TUPLE* t, TUPLE* p)
{
    if (IS_GOTO(t) || K(t) == TK_RETURN)
        return 1;
    if (K(t) == TK_BRANCH && IS_CBRANCH(t) && !IS_NONLOCAL(t)
        && NEXT(p) != 0 && K(NEXT(p)) == TK_LABEL && BR_TARGET(t) == NEXT(p)) {
        int hops = 0;

        do {
            if (IS_GOTO(p)) {
                if (!TupHasBranchLabel(p))
                    return 0;
                if (++hops > 7)
                    return 0;
                p = BR_TARGET(p);
            } else {
                if ((1 << K(p)) & KMASK_BRANCH_SWITCH)
                    return 0;
                if (OPC(p) == 0x2f9)
                    return 1;
            }
            p = NEXT(p);
        } while (p != 0);
    }
    return 0;
}

// 10b30f00: head-merge candidates: the code before the label ends in a goto/return; try each pair of plain gotos
int __fastcall FgTryCommonHeadMerge(TUPLE* label)
{
    TUPLE* p;
    TBRLIST* r;

    if (PogoFlag == 1)
        return 0;
    for (p = PREV(label); p != 0; p = PREV(p)) {
        if (!IS_INSTR(p))
            continue;
        if (!(IS_GOTO(p) || K(p) == TK_RETURN))
            return 0;
        for (r = (TBRLIST*)label->u.label.refs; r != 0; r = (TBRLIST*)NEXT((TUPLE*)r)) {
            TBRLIST* r2;

            if (!IS_GOTO(r->tup))
                continue;
            for (r2 = (TBRLIST*)NEXT((TUPLE*)r); r2 != 0; r2 = (TBRLIST*)NEXT((TUPLE*)r2))
                if (IS_GOTO(r2->tup) && FgDoCommonHeadMerge(0, label, r->tup, r2->tup))
                    return 1;
        }
        return 0;
    }
    return 0;
}

// 10b31050: like the tail merge, for a pair of gotos found through the label's reference list
int __fastcall FgDoCommonHeadMerge(TUPLE* unused1, TUPLE* label, TUPLE* a0, TUPLE* b0)
{
    TUPLE* pa = a0;
    TUPLE* pb = b0;
    TUPLE* t;
    TUPLE* lab;
    unsigned char sawEnd = 0, aLabels = 0, bLabels = 0, n = 0;

    if (OPC(a0) == 0 || OPC(a0) > 0x272 || OPC(b0) == 0 || OPC(b0) > 0x272)
        return 0;
    for (;;) {
        pa = PREV(pa);
        pb = PREV(pb);
        if (!sawEnd && ENDS_RUN(pa)) {
            sawEnd = 1;
            if (aLabels && bLabels) {
                FgRelocateLabelsForMerge(pb, b0, pa, a0, 0, 0);
                FgRemoveDeadRelocatedLabels();
                aLabels = 0;
            }
        }
        if (K(pa) == TK_LABEL) {
            aLabels = 1;
            do pa = PREV(pa); while (K(pa) == TK_LABEL);
        }
        if (K(pb) == TK_LABEL) {
            bLabels = 1;
            do pb = PREV(pb); while (K(pb) == TK_LABEL);
        }
        if (pa == b0 || pb == a0 || !FgMdInstrsMatch(pb, pa) || (FWvmManagedNative != 0 && Wvm_flag == 0 && (OPC(pa) == 0xd || OPC(pa) == 0xe)))
            break;
        n++;
    }
    if (n == 0)
        return 0;
    if (PogoFlag == 2)
        PogoFgFixMerge(pb, NEXT(pa), a0, b0, 0);
    if (aLabels) {
        FgRelocateLabelsForMerge(pb, b0, pa, a0, 0, 1);
        FgRemoveDeadRelocatedLabels();
    }
    FgMergeInterferenceInfo(PREV(a0), PREV(b0), NEXT(pa), NEXT(pb), 0);
    t = NEXT(pb);
    {
        TUPLE* anchor = BR_TARGET(a0);          // the label in front of the code the goto skips to

        if (K(t) != TK_LABEL) {
            lab = TupMakeLabel(newlabel());
            TupInsertBefore(anchor, lab);
        } else
            lab = t;
        // move b's copy of the run in front of the target, delete a's, and send both gotos to it
        TupMoveRangeBefore(NEXT(pb), PREV(b0), anchor);
        TupRemoveRange(NEXT(pa), a0);
        TupReplaceBranchTarget(a0, lab, 0);
        TupReplaceBranchTarget(b0, lab, 0);
    }
    return 1;
}

// 10b312c0: code motion: a goto whose target code can be moved here replaces the goto; small blocks reached by a goto
// are copied in place of it; `jcc L; goto M; L:` shapes are inverted
void __fastcall FgCodeMotion(FUNC* f)
{
    int sawKeepLabel = 0;
    TUPLE* end = NEXT(LASTBLK(f)->end) ? LASTBLK(f)->end : LASTBLK(f)->end;
    TUPLE* t;
    TUPLE* next;

    if (PogoFlag == 2)
        PogoFgSetSegmentLoc(f);
    else if (PogoFlag == 1)
        return;
    end = LASTBLK(f)->end;
    // pass 1: move the target code of gotos (and of the goto behind a jcc) over the goto
    for (t = NEXT(FIRSTBLK(f)->first); t != end; t = next) {
        TUPLE* lab;

        next = NEXT(t);
        if (K(t) != TK_BRANCH || !GOTO_TO_LABEL(t) || IS_NONLOCAL(t))
            continue;
        lab = BR_TARGET(t);
        if (lab == 0)
            continue;
        if (IS_GOTO(t)) {
            TUPLE* where = FgCanMoveCode(t, lab, f);

            if (where == 0)
                continue;
            TupMoveRangeBefore(lab, where, t);
            TupRemove(t);
        } else if (K(next) == TK_BRANCH && IS_GOTO(next) && !IS_NONLOCAL(next) && TupHasBranchLabel(next)) {
            TUPLE* lab2 = BR_TARGET(next);
            TUPLE* where = FgCanMoveCode(next, lab2, f);

            if (where != 0) {
                // the goto's target code moves up here
                TupMoveRangeBefore(lab2, where, next);
                TupRemove(next);
                lab = lab2;
            } else {
                where = FgCanMoveCode(t, lab, f);
                if (where == 0)
                    continue;
                FgInvertAndSwapBranches(t, next);
                TupMoveRangeBefore(lab, where, t);
                TupRemove(t);
                next = NEXT(lab);
            }
            if (K(PREV(lab)) == TK_LABEL && !FgCantCoalesceLabel(PREV(lab))) {
                if (LABEL_FLAGS(LABEL_SSR_(PREV(lab))) & LABEL_USER) {
                    FgCoalesceLabelGroup(lab, lab, lab);
                    lab = PREV(lab);
                } else
                    FgCoalesceLabelGroup(lab, lab, lab);
            }
            next = NEXT(lab);
        }
    }
    // pass 2: remove gotos to the next instruction, copy short blocks over the goto that reaches them
    for (t = NEXT(FIRSTBLK(f)->first); t != end; t = next) {
        TUPLE* lab;
        TUPLE* p;
        TUPLE* flow = 0;        // the goto/return/switch that ends the code after the label
        int size = 0;
        int hasLabel = 0;
        int tooHard = 0;

        next = NEXT(t);
        if (K(t) != TK_BRANCH || !GOTO_TO_LABEL(t) || IS_NONLOCAL(t))
            continue;
        if (!IS_GOTO(t)) {
            if (FgFixInvertedBranches(t))
                next = NEXT(t);
            continue;
        }
        if (FgRemoveJumpToNextInstr(t, &next))
            continue;
        lab = BR_TARGET(t);
        for (p = NEXT(lab); p != 0; p = NEXT(p)) {
            if (OPC(p) == 0x294)
                continue;
            if (IS_INSTR(p) && (OPC(p) == 0 || OPC(p) > 0x272)) {
                tooHard = 1;
                break;
            }
            if (K(p) == TK_RETURN || K(p) == TK_BRANCH) {
                flow = p;
                break;
            }
            if (K(p) == TK_SWITCH || K(p) == TK_EXIT) {
                tooHard = 1;
                break;
            }
            if (K(p) == TK_LABEL) {
                hasLabel = 1;
                if (LABEL_SUBCLS(LABEL_SSR_(p)) == 'S' || LABEL_SUBCLS(LABEL_SSR_(p)) == 'V') {
                    sawKeepLabel = 1;
                    tooHard = 1;
                    break;
                }
            }
        }
        if (tooHard || sawKeepLabel || flow == 0 || flow == t)
            continue;
        if (K(flow) == TK_BRANCH) {
            if (IS_CBRANCH(flow) || !GOTO_TO_LABEL(flow))
                continue;
            if (IS_GOTO(flow) && TupHasBranchLabel(flow) && BR_TARGET(flow) == lab)
                continue;
        }
        // the goto is right after a plain goto: move the code instead of copying it
        {
            TUPLE* pv = TupFindPrevLabelOrInstrBB(t);

            if (!hasLabel && pv != 0 && IS_GOTO(pv) && (!TupHasBranchLabel(pv) || BR_TARGET(pv) != lab)
                && (PogoFlag != 2 || LBLSSR(SRC(lab)) == LBLSSR(SRC(t)))) {
                TUPLE* n2 = NEXT(flow);

                NEXT(PREV(lab)) = n2;
                PREV(n2) = PREV(lab);
                NEXT(flow) = 0;
                TupInsertListAfter(t, lab);
                TupRemove(t);
                next = NEXT(t);
                continue;
            }
        }
        // count the bytes of the code to copy
        for (p = NEXT(lab); PogoFlag != 1; p = NEXT(p)) {
            if (PogoFlag == 2 && K(p) == TK_CALL && p->u.ins.x20.pogo != 0
                && (((u32*)p->u.ins.x20.pogo)[10] | ((u32*)p->u.ins.x20.pogo)[11]) != 0) {
                tooHard = 1;
                break;
            }
            if (p->u.h.iflags & 1)
                size += csize(p);
            if (p == flow || size > (Speed ? 0x12 : 0) + 2)
                break;
        }
        if (PogoFlag == 1 || (K(p) == TK_EHINSTR && OPC(p) == OPPROBE) || K(p) == TK_CALL || OPC(p) == 0x2f7)
            tooHard = 1;
        if (size <= (Speed ? 0x12 : 0) + 2 && !tooHard) {
            TUPLE* where = t;
            TUPLE* c = 0;

            for (p = NEXT(lab);; p = NEXT(p)) {
                c = where;
                if (K(p) != TK_LABEL) {
                    c = TupCopy(p);
                    TupInsertAfter(where, c);
                }
                if (p == flow)
                    break;
                where = c;
            }
            next = (IS_GOTO(c)) ? c : next;
            TupUnlink(t);
            TupFree(t);
        }
    }
}

// 10b319b0: can the code after `lab` (up to its flow end) be moved to follow `br`? Returns the last tuple to move
TUPLE* __fastcall FgCanMoveCode(TUPLE* br, TUPLE* lab, FUNC* f)
{
    TUPLE* p;
    TUPLE* prev;

    for (prev = PREV(lab); prev != 0 && !IS_INSTR(prev); prev = PREV(prev))
        ;
    if (!(K(NEXT(br)) == TK_LABEL && NEXT(br) != lab && prev != 0 && FgSafeLocation(prev)))
        return 0;
    if (PogoFlag == 2 && LBLSSR(SRC(br)) != LBLSSR(SRC(lab)))
        return 0;
    for (p = prev; p != 0; p = NEXT(p))
        if (p == lab)
            break;
    if (p == 0)
        return 0;
    for (p = NEXT(lab);; p = NEXT(p)) {
        if (p == 0) {
            if (SdsuIsValid != 0)
                return 0;
            p = PREV(LASTBLK(f)->end);
            if (K(p) == TK_LABEL) {
                if (p == lab)
                    return 0;
                p = PREV(p);
            }
            goto done;
        }
        if (IS_INSTR(p) && (!IS_NONLOCAL(p) || OPC(p) == 0x2c7 || OPC(p) == 0x2c5 || OPC(p) == 0x2c1)
            && OPC(p) != 0x2ca && !TupHasFallThrough(p))
            goto done;
        if (OPC(p) == 0x301)
            return 0;
    }
done:
    return OPC(p) != 0x301 ? p : 0;
}

// 10b31aa0: can control not fall through the instruction t (so code may be inserted after it)?
int __fastcall FgSafeLocation(TUPLE* t)
{
    if ((!IS_NONLOCAL(t) || OPC(t) == 0x2c7 || OPC(t) == 0x2c5 || OPC(t) == 0x2c1)
        && OPC(t) != 0x2ca && TupHasFallThrough(t) == 0)
        return 1;
    return 0;
}

// 10b31ae0: (re)initialise a merge DAG
void __fastcall FgDagInitializeGraphHelper(FGDAGGRAPH* g, int firstTime)
{
    if (firstTime) {
        g->g.first = 0;
        g->g.last = 0;
        g->g.post_first = 0;
        g->g.dfo_first = 0;
        g->g.heap = 7;
        g->g.node_size = 0x44;
        g->g.edge_size = 0x18;
        g->g.node_free = 0;
        g->g.edge_free = 0;
    }
    DagInitializeGraph((FGDAGGRAPH*)&g->g, 0);
    g->moved &= ~1;
    g->anchor = 0;
}

// 10b31b30: walk back from t to the start of the straight-line run that may be merged (at most 30 tuples)
TUPLE* __fastcall FgDagFindStartTuple(TUPLE* t, TUPLE* stop)
{
    int n = 0;

    for (;;) {
        t = PREV(t);
        if ((K(t) == TK_PRAGMA && OPC(t) != 0x300) || t == stop || K(t) == TK_ENTRY || K(t) == TK_BLOCK || K(t) == TK_RETURN)
            return NEXT(t);
        if (ENDS_RUN_COND(t) && Speed != 0) {
            if (PogoFlag != 2)
                return t;
            if (t->u.ins.x20.pogo != 0) {
                i64* c = (i64*)((char*)t->u.ins.x20.pogo + 0x20);

                if (c[0] >= c[1])           // taken count no higher than the fall-through count
                    return NEXT(t);
                return t;
            }
            return NEXT(t);
        }
        if (FWvmManagedNative != 0 && Wvm_flag == 0 && (OPC(t) == 0xd || OPC(t) == 0xe))
            return NEXT(t);
        if (++n >= 0x1e)
            return t;
    }
}

// 10b31c30: walk forward from t to the end of the run that may be merged (at most 30 tuples)
TUPLE* __fastcall FgDagFindEndTuple(TUPLE* t, TUPLE* stop)
{
    int n = 0;

    t = NEXT(t);
    while (K(t) != TK_LABEL && !((K(t) != TK_PRAGMA || OPC(t) == 0x300) && t != stop && K(t) != TK_EXIT && K(t) != TK_BLOCK)
           == 0 ? 0 : 1) {
        break;
    }
    for (;;) {
        if (K(t) == TK_LABEL || (K(t) == TK_PRAGMA && OPC(t) != 0x300) || t == stop || K(t) == TK_EXIT || K(t) == TK_BLOCK
            || (FWvmManagedNative != 0 && Wvm_flag == 0 && (OPC(t) == 0xd || OPC(t) == 0xe)))
            return PREV(t);
        if (++n >= 0x1e)
            return t;
        t = NEXT(t);
    }
}

// tuple.c's TupUnlink, inlined here as it is in the original (LTCG across modules)
static __forceinline void FgUnlinkInline(TUPLE* t)
{
    if (PREV(t))
        NEXT(PREV(t)) = NEXT(t);
    if (NEXT(t))
        PREV(NEXT(t)) = PREV(t);
    PREV(t) = 0;
    NEXT(t) = 0;
}

// 10b31ca0: user labels (OPLABEL 0x300) right before `from` follow it: move them before `to`; *anchor is the new first
int __fastcall FgDagMoveUserLabels(TUPLE* from, TUPLE* to, TUPLE** anchor)
{
    int moved = 0;

    while (from != 0 && !IS_INSTR(from) && K(from) != TK_LABEL) {
        TUPLE* prev = PREV(from);

        if (OPC(from) == 0x300) {
            FgUnlinkInline(from);
            PREV(from) = PREV(to);
            PREV(to) = from;
            NEXT(from) = to;
            NEXT(PREV(from)) = from;
            to = from;
            moved = 1;
        }
        from = prev;
    }
    if (moved && anchor != 0)
        *anchor = to;
    return moved;
}

// take an edge out of both end nodes' lists and put it on the graph's free list
static void __forceinline DagDropEdge(FGDAGGRAPH* g, GREDGE* e)
{
    GREDGE** pp;

    ((DAGNODE*)e->src)->nsucc--;
    ((DAGNODE*)e->dst)->npred--;
    for (pp = &e->src->succs; *pp != 0 && *pp != e; pp = &(*pp)->next_succ)
        ;
    *pp = e->next_succ;
    for (pp = &e->dst->preds; *pp != 0 && *pp != e; pp = &(*pp)->next_pred)
        ;
    *pp = e->next_pred;
    e->next_succ = g->g.edge_free;
    g->g.edge_free = e;
}

// 10b31d20: delete the DAG nodes of user labels
void __fastcall FgDagRemoveUserLabelNodes(FGDAGGRAPH* g)
{
    GRNODE* n = g->g.first;

    while (n != 0) {
        DAGNODE* d = (DAGNODE*)n;

        n = n->next;
        if (d->tup != 0 && K(d->tup) == TK_PRAGMA && OPC(d->tup) == 0x300) {
            while (d->n.succs != 0) {
                GREDGE* e = d->n.succs;
                short old = 0;
                ((DAGNODE*)e->src)->nsucc--;
                ((DAGNODE*)e->dst)->npred--;
                old = ((DAGNODE*)e->src)->nsucc;
                old += ((DAGNODE*)e->dst)->npred;
                GrDeleteEdge(&g->g, e);
                (void)old;
            }
            while (d->n.preds != 0)
                DagDropEdge(g, d->n.preds);
            if (d->n.prev == 0)
                g->g.first = d->n.next;
            else
                d->n.prev->next = d->n.next;
            if (d->n.next == 0)
                g->g.last = d->n.prev;
            else
                d->n.next->prev = d->n.prev;
            d->n.next = g->g.node_free;
            g->g.node_free = &d->n;
        }
    }
}

// put the node onto the ready list (a node without a tuple is released straight away)
static void DagMakeReady(FGDAGGRAPH* g, DAGNODE* d, void (__fastcall *release)(FGDAGGRAPH*, DAGNODE*))
{
    if (d->tup == 0)
        release(g, d);
    else if (g->g.post_first == 0) {
        d->n.u14.dfo_next = 0;
        g->g.post_first = &d->n;
        d->n.post_next = 0;
        g->g.dfo_first = &d->n;
    } else {
        g->g.dfo_first->post_next = &d->n;
        d->n.u14.dfo_next = g->g.dfo_first;
        d->n.post_next = 0;
        g->g.dfo_first = &d->n;
    }
}

// 10b31e40: node n is placed at the head of the merged code: its successors lose a predecessor and may become ready
void __fastcall FgDagUseHeadNode(FGDAGGRAPH* g, DAGNODE* n)
{
    GREDGE* e = n->n.succs;

    while (e != 0) {
        GREDGE* nx = e->next_succ;
        DAGNODE* d = (DAGNODE*)e->dst;

        DagDropEdge(g, e);
        e = nx;
        if (d->npred == 0)
            DagMakeReady(g, d, FgDagUseHeadNode);
    }
}

// 10b31f00: the tail-end counterpart: n's predecessors lose a successor
void __fastcall FgDagUseTailNode(FGDAGGRAPH* g, DAGNODE* n)
{
    GREDGE* e = n->n.preds;

    while (e != 0) {
        DAGNODE* s = (DAGNODE*)e->src;
        GREDGE* nx = e->next_pred;

        DagDropEdge(g, e);
        if (s->nsucc == 0) {
            if (s->tup != 0) {
                if (g->g.post_first == 0) {
                    s->n.u14.dfo_next = 0;
                    g->g.post_first = &s->n;
                } else {
                    g->g.dfo_first->post_next = &s->n;
                    s->n.u14.dfo_next = g->g.dfo_first;
                }
                s->n.post_next = 0;
                g->g.dfo_first = &s->n;
            } else {
                FgDagUseTailNode(g, s);
            }
        }
        e = nx;
    }
}

// 10b31fc0: fold compares of two constants into the jcc: the jcc becomes a goto or is deleted
void __fastcall FgSimpleFoldCmps(FUNC* f)
{
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* t = NEXT(FIRSTBLK(f)->first);
    TUPLE* next;

    for (; t != end; t = next) {
        next = NEXT(t);
        if (K(t) != TK_BRANCH || IS_NONLOCAL(t))
            continue;
        if (LINE(t) != 0) {
            LineOffset = LINE(t);
            LineNumber = f->baseLine + LineOffset;
        }
        if (!IS_CBRANCH(t)) {
            if (K(SRC(t)) == TK_CODEADDR && LBLSSR(SRC(t))->cls == 3 && BR_TARGET(t) != 0
                && BR_TARGET(t) == TupFindNextLabelOrInstr(t)) {
                TupRemove(t);
                next = PREV(next);
            }
        } else {
            TUPLE* cmp = t->u.br.ccsetters->u.brl.tup;          // the compare that sets the flags
            TUPLE* ops = SRC(cmp);

            if (OPC(cmp) == 0x2b6 && K(ops) == TK_ICONST && K(NEXT(ops)) == TK_ICONST
                && (PogoFlag != 2 || t->u.ins.x20.pogo == 0 || (((u16*)t->u.ins.x20.pogo)[0xb] & 0x1000) == 0)) {
                int taken = GoptIntCmpEval(ops->u.icon.value, NEXT(ops)->u.icon.value, cmp->u.h.type & 0xfff,
                                           (cmp->u.h.type & 0xf000) == 0x1000, TCC(t));

                if (PogoFlag != 0)
                    PogoTupCondToUncondBranch(t, 0);
                TupRemoveFromCondSetterList(t, cmp);
                TupUnlink(cmp);
                TupFree(cmp);
                if (!taken)
                    TupRemove(t);
                else {
                    if (PogoFlag == 2 && FPogoHasScaledInlinee) {
                        TUPLE* g = TupMakeBranch(0x2c6, 0, TupFindOrMakeAnAdjacentLabel(t), 0, 0, TupInsertBefore, t);

                        g->u.h.iflags &= ~8;
                    }
                    OPC(t) = 0x2c0;
                    TupRemoveSrc(t, SRC(t));
                    *(u8*)&t->u.h.type &= 0xf0;      // [uncertain: clears the condition code]
                }
            }
        }
    }
    LineOffset = 0;
}

// 10b321e0: epilog merge: merge the common tails in front of a return and in front of every goto to it
int __fastcall FgTryEpilogMerge(FUNC* f, TUPLE* label, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init)
{
    TUPLE* t = label;
    TBRLIST* r;
    int merged;

    if (LBL_NREFS(label) > 0x64)
        return 0;
    while ((t = NEXT(t)) != 0) {
        while (!IS_INSTR(t) && K(t) != TK_LABEL) {
            t = NEXT(t);
            if (t == 0)
                return 0;
        }
        if ((1 << K(t)) & KMASK_BRANCH_SWITCH)
            return 0;
        if (K(t) == TK_RETURN) {
            if (FgTryCommonTailMerge(f, label))
                merged = 1;
            for (r = (TBRLIST*)label->u.label.refs; r != 0; r = (TBRLIST*)NEXT((TUPLE*)r))
                if (IS_GOTO(r->tup) && !IS_NONLOCAL(r->tup) && FgTryTailMerge(r->tup, ga, gb, init))
                    merged = 1;
            return merged;
        }
    }
    return 0;
}
