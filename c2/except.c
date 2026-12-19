// c2.dll except.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\except.obj, source P2\except.c): structured exception
// handling (__try/__except/__finally). Pre-processes the OPTRY/OPEXCEPT/OPFINALLY tuples into labelled state
// (preprocess_SEH, process_SEH), adds the optimiser constraints for variables a filter touches (SehAddOptConstraints),
// removes the markers (SehRemoveExceptNodes), builds the _local_unwind / _resetsp / trylevel intrinsics (iv_*) and
// keeps the try-record list (Trylist) and the exception stack.
// First draft (see except.md): functions in original address order, each with its VA.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146 4003)
#define ICE_FILE C2_SRCDIR L"except.c"

// tuple shorthands [il.h]
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define ISINS(t)    (((t)->u.h.iflags & 1) != 0)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TTY(t)      ((t)->u.h.type)
#define LFL(l)      ((l)->u.leaf.lflags)
#define LFL2(l)     ((l)->u.leaf.lflags2)
#define LSYM(l)     ((l)->u.sym.u.sym)                      // TK_SYM / TK_DATAADDR leaf: the SYM
#define MSYM(l)     ((l)->u.mem.sym)                        // TK_EA / TK_INDIR leaf: the base SYM
#define FIRSTBLK(f) ((BLOCK*)(f)->fg->g.first)
#define LASTBLK(f)  ((BLOCK*)(f)->fg->g.last)
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define JMP_OPC     (Wvm_flag ? 0x2c0 : 0x10)               // OPGOTO under WVM, x86 jmp otherwise
#define OPONERROR_  0x2c6
#define BRANCH_LABEL(t) (((SSR_LABEL*)SRC(t)->u.sym.u.ssr)->tuple)   // the TK_LABEL a branch jumps to
#define LBL_LEVEL(ssr) (*(int*)((char*)(ssr) + 0x37))       // SSR_LABEL +0x37: the try level the label is in (SSR_LABEL.attr)
#define LBL_FLAGS(ssr) (*(unsigned*)((char*)(ssr) + 0x43))  // SSR_LABEL +0x43: bit0 kept label (not removable)
#define LBL_SUBCLS(ssr) (((SSR_LABEL*)(ssr))->subcls)       // 'S' SEH label, 'G' unwind label

// the try record for `level` (ICE except.c line 0x8b2 when none), as LTCG inlined find_ti in several callers
static __forceinline SEHINFO* FindTiInl(int level)
{
    SEHINFO* r = Trylist;
    for (;; r = r->next) {
        if (r == 0)
            ICE(0x8b2);
        if (r->level == level)
            return r;
    }
}
// put n after t in the stream / before t (Ghidra's open-coded TupInsertAfter / TupInsertBefore)
static __forceinline void InsAfter(TUPLE* t, TUPLE* n)
{
    NEXT(n) = NEXT(t); NEXT(t) = n; PREV(n) = t; PREV(NEXT(n)) = n;
}
static __forceinline void InsBefore(TUPLE* t, TUPLE* n)
{
    PREV(n) = PREV(t); PREV(t) = n; NEXT(n) = t; NEXT(PREV(n)) = n;
}
// take t out of the stream and free it
static __forceinline void DropTuple(TUPLE* t)
{
    NEXT(PREV(t)) = NEXT(t);
    PREV(NEXT(t)) = PREV(t);
    TupFree(t);
}
// a new label tuple for a new label SSR
static __forceinline TUPLE* NewLabelTuple(void)
{
    return TupMakeLabel(newlabel());
}
// the OPONERROR branch the exception edges are made of: to `label`, inserted after `where` (or before when !after);
// c2 open-coded TupMakeBranch(0x2c6, 0, label, ...) plus the region of the tuple it follows
static TUPLE* MakeOnError(TUPLE* label, TUPLE* where, int after)
{
    TUPLE* br = TupMakeBranch(OPONERROR_, 0, label, 0, 0, after ? TupInsertAfter : TupInsertBefore, where);
    br->u.ins.region = (Wvm_flag == 0) ? TupGetRegion(where) : 0;
    return br;
}

// 10c6e5e0  does the function have scope-exit (goto out of a __try) flow: an SEH function, or WVM code with EH
int __fastcall FuncHasScopeExitFlow(FUNC* f)
{
    if ((f->entry->flags & 0x1000) != 0) {
        if (Wvm_flag != 0 || FWvmManagedNative != 0)
            return 1;
    } else {
        if (Wvm_flag == 0 && FWvmManagedNative == 0)
            return 0;
        if ((f->flags & 0x140000) != 0)
            return 1;
    }
    return 0;
}

// 10c6e630  canonicalise __try: reset the try bookkeeping, pick the default try level, run preprocess and process
void __fastcall canon_SEH(FUNC* f)
{
    Trylevel = 0;
    Finallylevel = 0;
    Trylist = 0;
    Exit_labeltu = 0;
    SehDefaultTryLevel = -1;
    if (Wvm_flag == 0 && UseOldHandlers == 0) {
        if (Module != 0) {
            if ((Module->flags44c & 0x20000) != 0)
                SehDefaultTryLevel = -2;
        } else {
            if ((~((unsigned)MainMod.flags44c >> 0x11) & 1) == 0)
                SehDefaultTryLevel = -2;
        }
    }
    Exception_free = 0;
    Exception_Stack = 0;
    preprocess_SEH(f);
    Exception_free = 0;
    Exception_Stack = 0;
    process_SEH(f);
}

// 10c6e6d0  after lowering: give every label the try level it sits in, run the target's post-processing, publish
// the try list in FUNC.f18 (the register allocator reads it) and release the pool
void __fastcall postprocess_SEH(FUNC* f)
{
    TUPLE* t;
    SEHINFO* ti;
    int kind;

    t = FIRSTBLK(f)->first;
    for (; t != 0; t = NEXT(t)) {
        kind = K(t);
        switch (kind) {
        case TK_PRAGMA:
            continue;
        case TK_EHINSTR:
            switch (OPC(t)) {
            case 0x2cf: {
                EXCNODE* n;
                ti = (SEHINFO*)t->u.eh.aux;
                n = Exception_free;
                if (n == 0)
                    n = (EXCNODE*)getmem(0, 8);
                else
                    Exception_free = n->next;
                n->next = Exception_Stack;
                n->ti = ti;
                Exception_Stack = n;
                break;
            }
            case 0x2d2:
            case 0x2d4: {
                EXCNODE* n;
                n = Exception_Stack;
                Exception_Stack = n->next;
                n->next = Exception_free;
                Exception_free = n;
                break;
            }
            }
            break;
        case TK_LABEL:
            ti = current_try();
            if (ti == 0)
                LBL_LEVEL(t->u.ins.x24.label) = SehDefaultTryLevel;
            else
                LBL_LEVEL(t->u.ins.x24.label) = ti->level;
            break;
        }
    }
    if (Wvm_flag == 0 && FWvmManagedNative == 0)
        EhgMdPostProcessSEH(f);
    else
        WvmPostProcessSEH(f);
    f->f18 = (int)Trylist;
    for (ti = Trylist; ti != 0; ti = ti->next)
        ti->filterDefs = 0;
    freememInl(7);
}

// 10c6e810  forget label s in every try record
void __fastcall free_seh_label(SSR_LABEL* s, int unused)
{
    SEHINFO* ti;

    for (ti = (SEHINFO*)Function->f18; ti != 0; ti = ti->next) {
        if (ti->lblFilter == s) ti->lblFilter = 0;
        if (ti->lblFilterEnd == s) ti->lblFilterEnd = 0;
        if (ti->lblFinally == s) ti->lblFinally = 0;
        if (ti->lbl20 == s) ti->lbl20 = 0;
        if (ti->lbl24 == s) ti->lbl24 = 0;
        if (ti->lblEnd == s) ti->lblEnd = 0;
        if (ti->lbl34 == s) ti->lbl34 = 0;
    }
}

// 10c6e860  first pass: allocate a try record for every OPTRY, note the finally nesting, stamp every label with its try
// level, move the non-abnormal unwind code of a goto to the label's unwind code, and add the exit label at the end
void __fastcall preprocess_SEH(FUNC* f)
{
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* t = NEXT(FIRSTBLK(f)->first);
    TUPLE* lastExit = 0;
    TUPLE* pending = 0;
    TUPLE* nx;
    __declspec(noinline) void __fastcall except_pop(void);

    for (;;) {
        if (t == end) {
            TUPLE* lt = TupMakeLabel(newlabel());
            LBL_LEVEL(lt->u.ins.x24.label) = SehDefaultTryLevel;
            InsBefore(lastExit, lt);
            Exit_labeltu = lt;
            return;
        }
        nx = NEXT(t);
        switch (K(t)) {
        case TK_EHINSTR:
            switch (OPC(t)) {
            case 0x2cf:
                t->u.eh.aux = new_tryinfo();
                break;
            case 0x2ec:
                current_try()->flags |= 0x10;
                OPC(t) = 0x2d1;
                // fall through
            case 0x2d1:
                t->u.eh.aux = current_try();
                Finallylevel++;
                ((SEHINFO*)t->u.eh.aux)->kind = 2;
                break;
            case 0x2d0:
                t->u.eh.aux = current_try();
                except_pop();
                if (((SEHINFO*)t->u.eh.aux)->kind == 2)
                    Finallylevel--;
                break;
            case 0x2d5:
                t->u.eh.aux = current_try();
                ((SEHINFO*)t->u.eh.aux)->kind = 1;
                break;
            case 0x2d6:
                t->u.eh.aux = current_try();
                break;
            }
            break;
        case TK_EXIT:
            lastExit = t;
            break;
        case TK_BRANCH:
            if (((SSR_LABEL*)SRC(t)->u.sym.u.ssr)->subcls == 'G' && (f->flags & 0x200000) == 0)
                nx = move_na_unwind(t, &pending);
            break;
        case TK_LABEL: {
            SEHINFO* ti = current_try();
            LBL_LEVEL(t->u.ins.x24.label) = ti ? ti->level : SehDefaultTryLevel;
            break;
        }
        }
        t = nx;
    }
}

// 10c6ea80  a goto whose target is an unwind label ('G'): move the label's unwind code (up to its OPGOTO, which is
// freed) in front of the goto; *pending remembers where the first such label is. Returns the tuple after the goto
TUPLE* __fastcall move_na_unwind(TUPLE* t, TUPLE** pending)
{
    TUPLE* p;
    TUPLE* lab;
    TUPLE* g;
    TUPLE* gprev;
    TUPLE* old;

    if (*pending == 0) {
        p = t;
        do {
            if (K(p) == TK_LABEL && ((SSR_LABEL*)p->u.ins.x24.label)->subcls == 'G')
                break;
            p = NEXT(p);
        } while (p != 0);
        *pending = p;
    }
    lab = *pending;
    for (;; lab = NEXT(lab)) {
        if (lab == 0)
            return NEXT(t);
        if (K(lab) == TK_LABEL && (SSR*)lab->u.ins.x24.label == SRC(t)->u.sym.u.ssr)
            break;
    }
    for (g = NEXT(lab); g != 0 && (!ISINS(g) || OPC(g) != 0x2c0); g = NEXT(g))
        ;
    gprev = PREV(g);
    PREV(NEXT(g)) = PREV(g);
    NEXT(gprev) = NEXT(g);
    TupFree(g);
    NEXT(PREV(lab)) = NEXT(gprev);
    PREV(NEXT(gprev)) = PREV(lab);
    PREV(lab) = 0;
    NEXT(gprev) = 0;
    old = NEXT(t);
    NEXT(t) = lab;
    PREV(lab) = t;
    if (old != 0) {
        TUPLE* tl;
        for (tl = lab; NEXT(tl) != 0; tl = NEXT(tl))
            ;
        NEXT(tl) = old;
        PREV(old) = tl;
    }
    return NEXT(t);
}

// make the labels of a try record's tuple (TupMakeLabel of a fresh SSR) 'S'-class kept labels at level `lvl`
static __forceinline TUPLE* NewSehLabel(SSR_LABEL** slot, int lvl)
{
    TUPLE* lt;
    *slot = newlabel();
    lt = TupMakeLabel(*slot);
    (*slot)->subcls = 'S';
    LBL_FLAGS(*slot) |= 1;
    LBL_LEVEL(*slot) = lvl;
    return lt;
}

// 10c6eb60  second pass: wraps return values, inserts the exception-region and state markers, and creates the labels /
// OPEXCEPTEND-like tuples each try needs (finally entry, filter, end); out-of-scope gotos and returns get their unwinds
#pragma inline_depth(0)
void __fastcall process_SEH(FUNC* f)
{
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* t = NEXT(FIRSTBLK(f)->first);
    TUPLE* nextT;
    SEHINFO* ti = 0;
    int fwait;
    TUPLE* oos;

    if (t == end)
        return;
    do {
        nextT = NEXT(t);
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        switch (K(t)) {
        case TK_RETURN:
            if ((oos = out_of_scope(f, t, LBL_LEVEL(Exit_labeltu->u.ins.x24.label), Exit_labeltu)) != 0) {
                TUPLE* rv = EhgMakeEHRetVar(SRC(t));
                TUPLE* top = SduTreeTop(oos);       // push edi = out_of_scope's result
                TY ty = TTY(t);
                unsigned cls = ty >> 12;
                TUPLE* nx;
                if ((cls == 6 || cls == 7) && (ty != 0x6001 && ty != 0x6002 && ty != 0x6004 && ty != 0x6008 || Wvm_flag != 0)) {
                    TUPLE* sz = TupMakeIntConst(ty, ty & 0xfff);
                    TupMakeMbUnary(0x29e, ty, TupCopy(rv), SRC(t), sz, TupInsertAfter, top);
                } else
                    TupMakeUnary(0x28d, ty, TupCopy(rv), SRC(t), TupInsertAfter, top);
                TupReplaceSrc(t, SRC(t), rv);
                nx = TupFindNextLabelOrInstrBB(t);
                if (nx != 0) {
                    nextT = nx;
                    if (OPC(nx) == 0x2c0)
                        nextT = NEXT(nx);
                }
            }
            break;
        default:
            if ((CurFunc->pragstat & 0x10000) != 0 && ti != 0 && (ti->flags & 0xc) == 0) {     // [I] CurFunc +0x1e bit0: function is x87-sensitive
                switch (OPC(t)) {
                case 0x28d:
                case 0x28e:
                case 0x2b6:
                    if ((f->flags & 0x20) != 0) {
                        TUPLE* l;
                        fwait = 0;
                        if (!FPMShouldFWait(t, &fwait)) {
                            for (l = SRC(t); l != 0; l = NEXT(l)) {
                                if (((1 << K(l)) & 6) == 0 || LSYM(l)->def == 0)
                                    continue;
                                if (SduWalkTree2(LSYM(l)->def, FPMShouldFWait, &fwait) != 0)
                                    break;
                            }
                        }
                        if (fwait != -1) {
                            TUPLE* in = TupAlloc(TK_INTRINSIC);
                            in->u.h.iflags |= 1;
                            OPC(in) = 0x2cc;
                            TTY(in) = 0x500a;
                            in->u.intrin.intrin = 0x6e6;
                            TupAppendSrcInstrMemRefRegs(in);
                            InsAfter(t, in);
                            in->u.ins.line = LineOffset;
                        }
                    }
                    break;
                case 0x2be:
                    if (TupCallHasIEEE(t) != 0)
                        AT8(t, 0x3f) |= 0x10;
                    break;
                }
            }
            break;
        case TK_BRANCH:
            if ((t->u.h.iflags & 8) == 0) {
                if ((Module->flags444 & 4) != 0) {
                    int cur = SehDefaultTryLevel;
                    int tgt;
                    TUPLE* lab = BRANCH_LABEL(t);
                    if (current_try() != 0)
                        cur = current_try()->level;
                    tgt = LBL_LEVEL(lab->u.ins.x24.label);
                    if (tgt < cur) {
                        TUPLE* p = lab;
                        TUPLE* nl;
                        do {
                            p = NEXT(p);
                            if (OPC(p) == 0x2cf) {
                                tgt = (tgt == SehDefaultTryLevel) ? 0 : tgt + 1;
                            } else if (ISINS(p)) {
                                if (cur != tgt)
                                    goto noinsert;
                                break;
                            }
                        } while (cur != tgt);
                        nl = TupMakeLabel(newlabel());
                        LBL_LEVEL(nl->u.ins.x24.label) = tgt;
                        InsBefore(NEXT(p), nl);
                        TupReplaceBranchTarget(t, nl, 0);
                    }
                }
            noinsert:
                if (t->u.br.ccsetters == 0 && OPC(t) != 0x2c6
                    && (OPC(t) < 0x316 || OPC(t) > 0x476 || OPC(t) == 0x381 || OPC(t) == 0x399 || OPC(t) == 0x408
                        || OPC(t) == 0x409)) {
                    TUPLE* lab = BRANCH_LABEL(t);
                    out_of_scope(f, t, LBL_LEVEL(lab->u.ins.x24.label), lab);
                }
            }
            break;
        case TK_INTRINSIC: {
            short in = t->u.intrin.intrin;
            SEHINFO* p = ti;
            if (in == 0xd7) {
                while (p != 0 && (p->flags & 8) == 0) {
                    int lv = (p->enclosingLevel > p->outerLevel) ? p->enclosingLevel : p->outerLevel;
                    p = find_ti(p, lv);
                }
                p->handlerKinds |= 8;
                p->flags |= 1;
            } else if (in == 0xd9) {
                do {
                    int lv;
                    if ((p->flags & 0xc) != 0)
                        break;
                    lv = (p->outerLevel > p->enclosingLevel) ? p->outerLevel : p->enclosingLevel;
                    p = find_ti(p, lv);
                } while (p != 0);
                p->handlerKinds |= ((p->flags & 8) != 0) + 1;
                p->flags |= 1;
            } else if (in == 0xda && (Wvm_flag != 0 || FWvmManagedNative != 0)) {
                ti->handlerKinds |= 0x10;
                ti->flags |= 1;
            }
            break;
        }
        case TK_EHINSTR:
            switch (OPC(t)) {
            case 0x2cf:
                ti = (SEHINFO*)t->u.eh.aux;
                except_push(ti);
                ti->openTup = t;
                ti->marker = 0x2cf;
                if (ti->kind == 1)
                    NewSehLabel(&ti->lblFilter, ti->level);
                NewSehLabel(&ti->lblFinally, ti->level);
                if (FWvmManagedNative != 0 || Wvm_flag != 0) {
                    ti->tup70 = TupMakeLabel(newlabel());
                    LBL_LEVEL(ti->tup70->u.ins.x24.label) = ti->level;
                    ti->tup74 = TupMakeLabel(newlabel());
                    LBL_LEVEL(ti->tup74->u.ins.x24.label) = ti->level;
                }
                NewSehLabel(&ti->lbl34, ti->level);
                if (ti->kind == 2) {
                    ti->lbl24 = newlabel();
                    ti->lbl24->subcls = 'S';
                    LBL_FLAGS(ti->lbl24) |= 1;
                    LBL_LEVEL(ti->lbl24) = ti->level;
                    TupMakeLabel(ti->lbl24);
                }
                ti->lblEnd = newlabel();
                TupMakeLabel(ti->lblEnd);
                LBL_LEVEL(ti->lblEnd) = (ti->outerLevel > ti->enclosingLevel) ? ti->outerLevel : ti->enclosingLevel;
                if (ti->kind == 2 || Wvm_flag != 0 || FWvmManagedNative != 0) {
                    ti->lblEnd->subcls = 'S';
                    LBL_FLAGS(ti->lblEnd) |= 1;
                }
                break;
            case 0x2d0: {
                TUPLE* x;
                TUPLE* lt;
                ti = (SEHINFO*)t->u.eh.aux;
                if (ti->kind == 2) {
                    lt = (Wvm_flag == 0 && FWvmManagedNative == 0) ? ti->lbl34->tuple : ti->tup74;
                    InsBefore(t, lt);
                    x = TupMakeExcept(0x2d2, 0x1004);
                    InsBefore(t, x);
                    x->u.eh.aux = ti;
                    nextT = x;
                    if (Wvm_flag != 0 || FWvmManagedNative != 0) {
                        ti->scopeExit54 = ExceptMakeScopeExit(TupInsertAfter, x, ti->lblEnd->tuple);
                        if (Wvm_flag != 0 || FWvmManagedNative != 0)
                            goto place_end;
                    }
                    ti->finallyRet = TupMakeBranch(0x2c1, 0, ti->lblEnd->tuple, 0, 0, TupInsertBefore, x);
                } else {
                    if (Wvm_flag != 0 || FWvmManagedNative != 0)
                        InsBefore(t, ti->tup74);
                    x = TupMakeExcept(0x2d4, 0x1004);
                    InsBefore(t, x);
                    x->u.eh.aux = ti;
                    if (Wvm_flag != 0 || FWvmManagedNative != 0)
                        ti->scopeExit54 = ExceptMakeScopeExit(TupInsertAfter, x, ti->lblEnd->tuple);
                    nextT = x;
                }
            place_end:
                InsBefore(t, ti->lblEnd->tuple);
                except_pop();
                TupRemove(t);
                ti->flags &= ~8u;
                break;
            }
            case 0x2d1: {
                TUPLE* x;
                ti = (SEHINFO*)t->u.eh.aux;
                ti->flags |= 8;
                ti->marker = 0x2d1;
                if (Wvm_flag != 0 || FWvmManagedNative != 0) {
                    InsBefore(t, ti->tup70);
                    TupMakeBranch(0x2c6, 0, ti->tup70, 0, 0, TupInsertAfter, t);
                }
                x = TupMakeExcept(0x2d0, 0x1004);
                InsBefore(t, x);
                x->u.eh.aux = ti;
                if (Wvm_flag != 0 || FWvmManagedNative != 0) {
                    ti->scopeExit58 = ExceptMakeScopeExit(TupInsertAfter, x, ti->lblFinally->tuple);
                    if (FWvmManagedNative != 0 || Wvm_flag != 0) {
                        InsBefore(t, ti->lblFinally->tuple);
                        break;
                    }
                }
                InsBefore(t, ti->lblFinally->tuple);
                InsAfter(t, ti->lbl24->tuple);
                {
                    TUPLE* lf = ti->lblFinally->tuple;
                    TUPLE* br = TupMakeBranch(0x2c2, 0, lf, 0, 0, TupInsertBefore, lf);
                    SEHCALLS* c = (SEHCALLS*)getmem(0, 8);
                    c->call = br;
                    ti->finallyCalls = c;
                }
                break;
            }
            case 0x2d5: {
                TUPLE* x;
                ti = (SEHINFO*)t->u.eh.aux;
                ti->flags |= 4;
                ti->marker = 0x2d3;
                LineOffset = TupFindPrevLineOffset(t);
                if (Wvm_flag != 0 || FWvmManagedNative != 0)
                    InsBefore(t, ti->tup70);
                x = TupMakeExcept(0x2d0, 0x1004);
                InsBefore(t, x);
                x->u.eh.aux = ti;
                if (FWvmManagedNative == 0 && Wvm_flag == 0)
                    TupMakeBranch(0x2c0, 0, x, 0, 0, TupInsertBefore, t);
                else
                    ti->scopeExit58 = ExceptMakeScopeExit(TupInsertAfter, x, ti->lblEnd->tuple);
                InsBefore(t, ti->lblFilter->tuple);
                break;
            }
            case 0x2d6: {
                TUPLE* x;
                TUPLE* e = nextT;
                InsBefore(e, ti->lbl34->tuple);
                x = TupMakeExcept(0x2d7, 0x1004);
                InsBefore(e, x);
                x->u.eh.aux = ti;
                TupMakeBranch(0x2c6, 0, x, 0, 0, TupInsertBefore, e);
                InsBefore(e, ti->lblFinally->tuple);
                x = TupMakeExcept(0x2d3, 0x1004);
                InsBefore(e, x);
                x->u.eh.aux = ti;
                if (!(FWvmManagedNative == 0 && Wvm_flag == 0))
                    TupMakeBranch(0x2c6, 0, x, 0, 0, TupInsertAfter, e);
                if (Wvm_flag == 0 && FWvmManagedNative == 0) {
                    iv_resetsp(ti->finallyLevel, e);
                    f->flags |= 0x8000;
                }
                ti->flags = (ti->flags & 0xfffffffbu) | 8;
                break;
            }
            }
            break;
        }
        t = nextT;
    } while (nextT != end);
}
#pragma inline_depth()

// 10c6f5c0  a new try record: takes the next try level (the default level when it is the outermost under SEH4),
// records the enclosing levels, pushes it on the exception stack and appends it to Trylist
SEHINFO* __fastcall new_tryinfo(void)
{
    SEHINFO* ti = (SEHINFO*)getmem(0, 0x7c);
    int outer = SehDefaultTryLevel;
    int enclosing = SehDefaultTryLevel;
    EXCNODE* top = Exception_Stack;
    EXCNODE* n;
    EXCNODE* p;
    SEHINFO** link;

    ti->kind = 0;
    if (Trylevel == SehDefaultTryLevel) {
        ti->level = 0;
    } else {
        ti->level = Trylevel++;
    }
    ti->finallyLevel = Finallylevel;
    for (p = top; p != 0; p = p->next) {
        if (p->ti->kind == 0) {
            if (p->ti != 0)
                outer = p->ti->level;
            break;
        }
    }
    ti->outerLevel = outer;
    if (top != 0) {
        if (top->ti != 0)
            enclosing = top->ti->level;
    }
    ti->enclosingLevel = enclosing;
    if (Exception_free) {
        n = Exception_free;
        Exception_free = n->next;
    } else {
        n = (EXCNODE*)getmem(0, 8);
    }
    n->next = top;
    n->ti = ti;
    link = &Trylist;
    while (*link != 0)
        link = &(*link)->next;
    Exception_Stack = n;
    *link = ti;
    return ti;
}

// 10c6f6a0  code at `where` jumps out of the try scopes between the current one and the target level: mark the
// finallys that are left, then emit the unwinding (_local_unwind to a __finally, _resetsp, or a trylevel reset)
TUPLE* __fastcall out_of_scope(FUNC* f, TUPLE* where, int level, TUPLE* label)
{
    SEHINFO* inner;
    SEHINFO* cur;
    SEHINFO* ti;

    if (Exception_Stack == 0 || (inner = Exception_Stack->ti) == 0 || inner->level == level)
        return 0;
    cur = inner;
    do {
        if (cur->level <= level)
            break;
        if ((cur->flags & 8) == 0 && cur->kind == 2)
            cur->flags |= 2;
#pragma inline_depth(0)
        cur = find_ti(cur, cur->outerLevel);
#pragma inline_depth()
    } while (cur != 0);
    if (inner->marker == 0x2d1 && Wvm_flag == 0 && FWvmManagedNative == 0) {
        TUPLE* r = iv_resetsp(0, where);
        f->flags |= 0x8000;
        if (inner->outerLevel == SehDefaultTryLevel)
            return r;
        inner = find_ti(inner, inner->outerLevel);
    }
    while (inner->level != level) {
        int lv;
        if (inner->kind == 2)
            return iv_local_unwind(level, label, where);
        lv = inner->outerLevel;
        if (lv == SehDefaultTryLevel)
            break;
        inner = find_ti(inner, lv);
    }
    return iv_reset_trylevel(level, where);
}

// the register leaf and size leaf a volatile store / load of a filter variable goes through (open-coded in c2)
static TUPLE* MakeRegLeaf(SYM* tmp, TY ty)
{
    TUPLE* r = TupAlloc(TK_REG);
    OPC(r) = 0x279;
    TTY(r) = ty;
    r->u.reg.sym = tmp;
    r->u.reg.reg = tmp;
    return r;
}
static TUPLE* MakeSizeLeaf(TY ty)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    OPC(c) = 0x275;
    TTY(c) = 0x1004;
    c->u.icon.value = ty & 0xfff;
    return c;
}
// a block-copy volatile assignment for multi-byte classes 6/7 types, else a plain volatile assignment
static TUPLE* MakeVolatileAssign(TUPLE* dst, TUPLE* src, TY ty, TUPINSERTFN ins, TUPLE* where, TY tupTy)
{
    if ((ty >> 12) == 6 || (ty >> 12) == 7) {
        TUPLE* sz = MakeSizeLeaf(tupTy);
        return TupMakeMbUnary(0x2a0, ty, TupCopy(dst), src, sz, ins, where);
    }
    return TupMakeUnary(0x28e, ty, TupCopy(dst), src, ins, where);
}
// an ICE-style log2 + 1 for the SYM alignment code as c2 computed it inline (sizes 1, 2, 4 and the 6/7 class special case)
static unsigned char AlignCodeForSize(unsigned size, int bigClass)
{
    unsigned v;
    unsigned char c;
    if (size == 0) {
        v = 4;
        c = 0;
        do { v >>= 1; c++; } while (v != 0);
        return (unsigned char)(c + 1);
    }
    v = size * 2 - 1;
    c = 0;
    while ((v >>= 1) != 0)
        c++;
    c++;
    if (bigClass && (1i64 << c) > 8) {
        v = 4;
        c = 0;
        do { v >>= 1; c++; } while (v != 0);
        c++;
    }
    return c;
}

// 10c6f7b0  walk the tuples keeping the try/finally/filter depth: mark references to memory inside try and filters,
// make volatile copies of the variables a filter defines, add the OPONERROR exception edges (to the handler of every
// try the tuples are inside, to the filter / finally on the way out of a scope) and bookkeep the unwind labels
void __fastcall SehAddOptConstraints(FUNC* f)
{
    TUPLE* t;
    int nTry = 0;           // local_10: open __try bodies
    int nFilter = 0;        // local_18: open filters
    int nFin = 0;           // local_14: open __finally bodies
    int bal = 0;            // local_4
    TUPLE* g;               // local_8: the scope goto being handled
    TUPLE* tgt;             // local_20: its target label tuple

    for (t = FIRSTBLK(f)->first; t != 0; t = NEXT(t))
        if (OPC(t) == 0x2f2)
            AT8(t, 0x1c) = 0;
    for (t = FIRSTBLK(f)->first; t != 0; t = NEXT(t)) {
        switch (OPC(t)) {
        case 0x2bf:
            tgt = BRANCH_LABEL(t);
            goto scope_exit_label;
        case 0x2c0:
        case 0x2c7:
            goto scope_goto;
        default:
            if (ISINS(t) && OPC(t) != 0x2a4) {
                TUPLE* l;
                for (l = SRC(t); l != 0; l = NEXT(l)) {
                    SYM* s = 0;
                    if (K(l) == TK_DATAADDR)
                        s = LSYM(l);
                    else if (K(l) == TK_EA)
                        s = MSYM(l);
                    else
                        continue;
                    if (s != 0 && s->kind != 3)
                        s->fl6 |= 0x80;
                }
                if (nTry != 0 || nFilter != 0) {
                    for (l = DST(t); l != 0; l = NEXT(l))
                        if (((1 << K(l)) & 6) == 0 || LSYM(l)->kind != 3)
                            LFL2(l) |= 8;
                    for (l = DST(t); l != 0; l = NEXT(l)) {
                        SYM* s = 0;
                        if (K(l) == TK_SYM)
                            s = LSYM(l);
                        else if (K(l) == TK_INDIR)
                            s = MSYM(l);
                        else
                            continue;
                        if (s != 0 && s->kind != 3 && SehSymIsFilterDef(s) != 0) {
                            TY lty = TTY(l);
                            SYM* tmp;
                            TUPLE* rl;
                            TUPLE* ni;
                            LFL(l) |= 0x40;
                            TupVolatilize(t, 0);    // eax = 0
                            if (OPC(t) != 0x28e && OPC(t) != 0x2a0 && OPC(t) != 0x2a4) {
                                tmp = SymMakeTmpReg(lty);
                                rl = MakeRegLeaf(tmp, lty);
                                ni = MakeVolatileAssign(l, rl, lty, TupInsertAfter, t, TTY(t));
                                l = TupReplaceDst(t, l, rl);
                                LSYM(rl)->def = t;
                                t = NEXT(t);
                                (void)ni;
                            }
                        }
                    }
                    for (l = SRC(t); l != 0; l = NEXT(l)) {
                        SYM* s = 0;
                        if (K(l) == TK_SYM)
                            s = LSYM(l);
                        else if (K(l) == TK_INDIR)
                            s = MSYM(l);
                        else
                            continue;
                        if (s != 0 && s->kind != 3 && SehSymIsFilterDef(s) != 0) {
                            TY lty = TTY(l);
                            SYM* tmp = SymAlloc(3);
                            TUPLE* rl;
                            TUPLE* ni;
                            tmp->ty = lty;
                            tmp->size = lty & 0xfff;
                            tmp->base = tmp;
                            tmp->alignCode = AlignCodeForSize(lty & 0xfff, (lty >> 12) == 6 || (lty >> 12) == 7);
                            rl = TupAlloc(TK_REG);
                            rl->u.reg.sym = tmp;
                            rl->u.reg.reg = tmp;
                            OPC(rl) = 0x279;
                            TTY(rl) = lty;
                            LFL(l) |= 0x40;
                            TupVolatilize(t, 0);    // eax = 0
                            if (OPC(t) != 0x28e && OPC(t) != 0x2a0 && OPC(t) != 0x2a4) {
                                if ((lty >> 12) == 6 || (lty >> 12) == 7) {
                                    TUPLE* sz = MakeSizeLeaf(TTY(t));
                                    ni = TupMakeMbUnary(0x2a0, lty, TupCopy(rl), TupCopy(l), sz, TupInsertBefore, t);
                                } else
                                    ni = TupMakeUnary(0x28e, lty, TupCopy(rl), TupCopy(l), TupInsertBefore, t);
                                l = TupReplaceSrc(t, l, rl);
                                LSYM(l)->def = ni;
                            }
                        }
                    }
                }
                if (PogoFlag == 2 && nFin != 0 && K(t) == TK_INTRINSIC && t->u.intrin.intrin == 0x6d9) {
                    char* rec = (char*)t->u.ins.x20.pogo;
                    int lv = (int)SRC(LSYM(SRC(t))->def)->u.icon.value;
                    EXCNODE* n;
                    for (n = Exception_Stack->next; n != 0 && n->ti->level != lv; n = n->next) {
                        SEHCALLS* c = (SEHCALLS*)getmem(0, 8);
                        c->call = n->ti->lbl24->tuple;
                        c->next = (SEHCALLS*)AT32(rec, 0x38);
                        AT32(rec, 0x38) = (unsigned)c;
                    }
                }
            }
            break;
        case 0x2cf: {
            SEHINFO* ti = (SEHINFO*)t->u.eh.aux;
            EXCNODE* n = Exception_free;
            nTry++;
            ti->flags &= ~0xcu;
            if (n == 0)
                n = (EXCNODE*)getmem(0, 8);
            else
                Exception_free = n->next;
            n->next = Exception_Stack;
            n->ti = ti;
            Exception_Stack = n;
            MakeOnError(ti->lblFinally->tuple, t, 1);
            if (ti->kind == 1) {
                SehLookAssignsInFilter(ti->lblFilter->tuple);
                MakeOnError(ti->lblFilter->tuple, t, 1);
            }
            if (FWvmManagedNative != 0 || Wvm_flag != 0)
                MakeOnError(ti->tup70, t, 1);
            break;
        }
        case 0x2d0: {
            SEHINFO* ti = (SEHINFO*)t->u.eh.aux;
            nTry--;
            MakeOnError(ti->lblFinally->tuple, t, 1);
            if (ti->kind == 1)
                MakeOnError(ti->lblFilter->tuple, t, 1);
            break;
        }
        case 0x2d1:
            current_try()->flags |= 8;
            nFin++;
            break;
        case 0x2d2:
            current_try()->flags &= ~8u;
            nFin--;
            except_pop();
            break;
        case 0x2d3:
            current_try()->flags |= 8;
            break;
        case 0x2d4:
            current_try()->flags &= ~8u;
            except_pop();
            break;
        case 0x2d5:
            current_try()->flags |= 4;
            nFilter++;
            break;
        case 0x2d7:
            current_try()->flags &= ~4u;
            nFilter--;
            break;
        case 0x2da:
            for (g = NEXT(t); g != 0 && K(g) != TK_BLOCK; g = NEXT(g))
                if (K(g) == TK_BRANCH)
                    goto scope_goto;
            g = 0;
        scope_goto:
            if (OPC(t) != 0x2da)
                g = t;
            tgt = BRANCH_LABEL(g);
            {
                SEHINFO* ti = current_try();
                if (ti != 0) {
                    int level;
                    if (OPC(g) == 0x2c4 || OPC(g) == 0x2c5)
                        level = LBL_LEVEL(SehGetScopeGotoLabel(g, 0, ti->level, 0)->u.ins.x24.label);
                    else
                        level = LBL_LEVEL(tgt->u.ins.x24.label);
                    if (ti->level != level || AT8(tgt, 0x1c) != 0) {
                        while (level < ti->level || (ti->level == level && AT8(tgt, 0x1c) != 0)) {
                            if ((ti->flags & 0xc) == 0) {
                                if (ti->kind == 1)
                                    MakeOnError(ti->lblFilterEnd->tuple, t, 0);
                                else if (ti->kind == 2)
                                    MakeOnError(ti->lblFinally->tuple, t, 0);
                            }
                            if (ti->outerLevel == SehDefaultTryLevel)
                                break;
                            ti = find_ti(ti, ti->outerLevel);
                        }
                    }
                }
            }
            if (nFilter == 0) {
            scope_exit_label:
                if (AT8(tgt, 0x1c) != 0 && Wvm_flag != 0 && nFin != 0) {
                    TUPLE* p = t;
                    TUPLE* lab;
                    while (p = NEXT(p), 0 < bal || OPC(p) != 0x2d2)
                        bal += (OPC(p) == 0x2d1) - (OPC(p) == 0x2d2);
                    lab = TupFindOrMakeAnAdjacentLabel(p);
                    {
                        TUPLE* br = TupMakeBranch(OPONERROR_, 0, lab, 0, 0, TupInsertAfter, tgt);
                        br->u.ins.region = (Wvm_flag == 0) ? TupGetRegion(t) : 0;
                    }
                    AT8(lab, 0x1c) = 0;
                }
            } else if (AT8(tgt, 0x1c) != 0 || OPC(g) == 0x2c7 || OPC(g) == 0x2c5) {
                TUPLE* e;
                TUPLE* before;
                TUPLE* lab;
                for (e = NEXT(t); e != 0; e = NEXT(e))
                    if (OPC(e) == 0x2d7)
                        break;
                before = PREV(e);
                lab = ISINS(before) ? NEXT(before) : before;
                while (K(lab) == TK_BLOCK)
                    lab = NEXT(lab);
                if (K(lab) != TK_LABEL) {
                    TUPLE* nl = TupMakeLabel(newlabel());
                    InsAfter(before, nl);
                    lab = nl;
                }
                {
                    TUPLE* br = TupMakeBranch(OPONERROR_, 0, lab, 0, 0, TupInsertBefore, t);
                    br->u.ins.region = (Wvm_flag == 0) ? TupGetRegion(t) : 0;
                }
                AT8(lab, 0x1c) = 0;
            }
            break;
        case 0x2f2:
            AT8(t, 0x1c) = 1;
            break;
        }
    }
    freememInl(7);
}

// 10c707b0  scan a filter from its start label to OPFILTEREND, registering the variables its instructions define
void __fastcall SehLookAssignsInFilter(TUPLE* t)
{
    TUPLE* l;
    SYM* s;
    SYM* s2;

    for (; OPC(t) != 0x2d7; t = NEXT(t)) {
        if (ISINS(t) && OPC(t) != 0x2d5) {
            TUPLE* l2;
            for (l = DST(t); l != 0; l = NEXT(l)) {
                switch (K(l)) {
                case TK_SYM:
                    s = LSYM(l);
                    break;
                case TK_INDIR:
                    s = MSYM(l);
                    break;
                default:
                    continue;
                }
                if (s != 0 && s->kind != 3)
                    SehSymAddFilterDef(s);
            }
            if ((OPC(t) == 0x28a || OPC(t) == 0x29d) && K(SRC(t)) == TK_DATAADDR) {
                l2 = SRC(t);
                s2 = LSYM(l2);
                if (s2 != 0 && s2->kind != 3)
                    SehSymAddFilterDef(s2);
            }
        }
    }
}

// 10c70850  forget one OPFINALLYCALL tuple in the finally records' call lists
void __fastcall SehFreeOPFINALLYCALL(TUPLE* t)
{
    SEHINFO* ti;
    SEHCALLS* c;

    if ((Function->flags & 0x8000000) != 0)
        return;
    for (ti = Trylist;; ti = ti->next) {
        if (ti->kind == 2) {
            for (c = ti->finallyCalls; c != 0; c = c->next) {
                if (c->call == t) {
                    c->call = 0;
                    return;
                }
            }
        }
    }
}

// 10c70890  a copy `to` of OPFINALLYCALL `from`: record it next to the original
void __fastcall SehCopyOPFINALLYCALL(TUPLE* from, TUPLE* to)
{
    SEHINFO* ti;
    SEHCALLS* c;

    if ((Function->flags & 0x8000000) != 0)
        return;
    ti = Trylist;
    for (;; ti = ti->next) {
        if (ti->kind == 2) {
            for (c = ti->finallyCalls; c != 0; c = c->next) {
                if (c->call == from) {
                    SEHCALLS* n = (SEHCALLS*)getmem(0, 8);
                    n->call = to;
                    n->next = c->next;
                    c->next = n;
                    return;
                }
            }
        }
    }
}

// 10c708f0  forget the OPFINALLYRET tuple t of its finally
void __fastcall SehFreeOPFINALLYRET(TUPLE* t)
{
    SEHINFO* ti = Trylist;

    if ((Function->flags & 0x8000000) == 0) {
        for (ti = Trylist;; ti = ti->next)
            if (ti->kind == 2 && ti->finallyRet == t)
                break;
        ti->finallyRet = 0;
    }
}

// 10c70930  give every finally a way back: a jump from each recorded OPFINALLYCALL to its OPFINALLYRET's target (or the
// call's return label), then lower the remaining OPILLEGAL / OPFINALLYCALL / OPFINALLYRET tuples
void __fastcall SehFixFinallyFlow(FUNC* f)
{
    SEHINFO* ti;
    TUPLE* end;
    TUPLE* t;
    TUPLE* nx;

    for (ti = Trylist; ti != 0; ti = ti->next) {
        if (ti->kind == 2) {
            SEHCALLS* c;
            TUPLE* ret = ti->finallyRet;
            if (ret == 0) {
                for (c = ti->finallyCalls; c != 0; c = c->next)
                    if (c->call != 0)
                        TupMakeBranch(JMP_OPC, 0, c->call->u.ins.x20.bb->first, 0, 0, TupInsertBefore, NEXT(c->call));
            } else {
                for (c = ti->finallyCalls; c != 0; c = c->next)
                    if (c->call != 0)
                        TupMakeBranch(JMP_OPC, 0, BRANCH_LABEL(ret), 0, 0, TupInsertBefore, NEXT(c->call));
            }
        }
    }
    end = LASTBLK(f)->end;
    for (t = NEXT(FIRSTBLK(f)->first); t != end; t = nx) {
        nx = NEXT(t);
        if (OPC(t) == 0x274)
            goto drop;
        if ((OPC(t) - 0x2c2u) <= 1)
            gen_seh(t);
drop:
        DropTuple(t);
    }
}

// 10c70a60  a label that keeps the non-block references of `where` alive (only under -Zi debug info); 0 otherwise
SSR_LABEL* __fastcall SehAddNBRefLabel(TUPLE* where)
{
    TUPLE* lt;

    if ((Module->flags44c & 0x800000) == 0)
        return 0;
    lt = TupMakeLabel(newlabel());
    LBL_FLAGS(lt->u.ins.x24.label) |= 1;
    lt->u.ins.x24.label->subcls = 'S';
    InsBefore(where, lt);
    return lt->u.ins.x24.label;
}

// 10c70ac0  remove the SEH marker tuples once the edges exist: OPONERROR / OPTRY / OPTRYEND / OPEXCEPTEND are freed,
// OPFINALLY / OPEXCEPT / OPFILTERSTART / OPFILTEREND each record a non-block label, and unreferenced scope labels go
void __fastcall SehRemoveExceptNodes(FUNC* f)
{
    TUPLE* end = LASTBLK(f)->end;
    TUPLE* t = NEXT(FIRSTBLK(f)->first);
    TUPLE* nx;

    for (; t != end; t = nx) {
        nx = NEXT(t);
        switch (OPC(t)) {
        case 0x2d1:
            AT32(t->u.eh.aux, 0x20) = (unsigned)SehAddNBRefLabel(t);
            DropTuple(t);
            break;
        case 0x2d2:
            AT32(t->u.eh.aux, 0x2c) = (unsigned)SehAddNBRefLabel(t);
            DropTuple(t);
            break;
        case 0x2d5:
            AT32(t->u.eh.aux, 0x1c) = (unsigned)SehAddNBRefLabel(t);
            DropTuple(t);
            break;
        case 0x2d7:
            AT32(t->u.eh.aux, 0x28) = (unsigned)SehAddNBRefLabel(t);
            DropTuple(t);
            break;
        case 0x2c6:
        case 0x2cf:
        case 0x2d0:
        case 0x2d3:
        case 0x2d4:
            DropTuple(t);
            break;
        case 0x2ca:
            TupFreeList((TUPLE*)AT32(t, 0x34));
            AT32(t, 0x34) = 0;
            TupRemove(t);
            break;
        case 0x2f2:
            if (Globopt_flag != 0 && FWvmSafe == 0) {
                TUPLE* p = PREV(t);
                while (p != 0 && !(K(p) == TK_PRAGMA && OPC(p) == 0x301)) {
                    if (ISINS(p)) {
                        if (K(p) == TK_BRANCH && (p->u.h.iflags & 8) == 0 && TupHasBranchLabel(p) != 0) {
                            TUPLE* lab = BRANCH_LABEL(p);
                            if (lab != 0 && lab->u.ins.x24.label == t->u.ins.x24.label
                                && (LBL_FLAGS(t->u.ins.x24.label) & 1) == 0 && t->u.ins.x24.label->refCount == 1) {
                                TupRemoveBranch(p);
                                TupRemoveLabel(t);
                            }
                        }
                        break;
                    }
                    p = PREV(p);
                }
            }
            break;
        }
    }
}

// 10c70c80  remember that variable s is defined in a filter of the innermost enclosing __except/__finally (a 16-bucket hash by key)
void __fastcall SehSymAddFilterDef(SYM* s)
{
    SEHINFO* ti;
    FILTERNODE** tab;
    FILTERNODE* n;

    if (Exception_Stack == 0 || (ti = Exception_Stack->ti) == 0)
        return;
    do {
        int lv = ti->outerLevel;
        if (lv == SehDefaultTryLevel)
            return;
        ti = FindTiInl(lv);
    } while (ti->marker != 0x2d3 && ti->marker != 0x2d1);
    if (ti->filterDefs == 0) {
        ti->filterDefs = getmem(7, 0x40);
        memset(ti->filterDefs, 0, 0x40);
    }
    tab = (FILTERNODE**)ti->filterDefs;
    for (n = tab[s->key & 0xf]; n != 0; n = n->next) {
        if (n->sym->key == s->key) {
            if (n->sym != 0)
                return;
            break;
        }
    }
    n = (FILTERNODE*)getmem(7, 8);
    n->sym = s;
    n->next = tab[s->key & 0xf];
    tab[s->key & 0xf] = n;
    s->fl6 |= 4;
}

// 10c70d60  is s a variable defined in a filter of an enclosing try
int __fastcall SehSymIsFilterDef(SYM* s)
{
    SEHINFO* ti;
    FILTERNODE* n;

    if (Exception_Stack == 0 || (ti = Exception_Stack->ti) == 0)
        return 0;
    for (;;) {
        if (ti->filterDefs != 0) {
            for (n = ((FILTERNODE**)ti->filterDefs)[s->key & 0xf]; n != 0; n = n->next) {
                if (n->sym->key == s->key) {
                    if (n->sym != 0)
                        return 1;
                    break;
                }
            }
        }
        if (ti->outerLevel == SehDefaultTryLevel)
            return 0;
        ti = FindTiInl(ti->outerLevel);
    }
}

// the 3-instruction helper call sequence the iv_* functions build: arg = (const or sym) -> OPARG into a fresh int
// temp; then an OPINTRINSIC `intrin` (the _local_unwind / _resetsp / _reset_trylevel runtime helpers) reading it
static TUPLE* MakeIvIntrinsic(TUPLE* arg, unsigned short intrin, TUPLE* where)
{
    TUPLE* in = TupAlloc(TK_INTRINSIC);
    TUPLE* a = arg;
    in->u.h.iflags |= 1;
    OPC(in) = 0x2cc;
    TTY(in) = 0x1004;
    in->u.intrin.intrin = intrin;
    if (a != 0) {
        if (((1 << K(a)) & TK_LEAF_MASK) != 0) {
            if ((LFL(a) & 0x10) != 0)
                a = TupCopy(a);
            LFL(a) |= 0x10;
        }
        SRC(in) = a;
    }
    TupAppendSrcInstrMemRefRegs(in);
    InsBefore(where, in);
    in->u.ins.line = LineOffset;
    return in;
}
// an int temp register leaf `tmp`, assigned `value` before `where` as OPARG; returns the assignment (its dst is the arg)
static TUPLE* MakeIvArg(TUPLE* value, TUPLE* where)
{
    SYM* tmp = SymAlloc(3);
    TUPLE* rl;
    TUPLE* as;
    tmp->ty = 0x1004;
    tmp->size = 4;
    tmp->base = tmp;
    tmp->alignCode = 3;
    rl = TupAlloc(TK_REG);
    OPC(rl) = 0x279;
    TTY(rl) = 0x1004;
    rl->u.reg.sym = tmp;
    rl->u.reg.reg = tmp;
    as = TupMakeUnary(0x28a, 0x1004, rl, value, TupInsertBefore, where);
    tmp->def = as;
    return as;
}

// the intrinsic tuple of an iv_* emitter (`intrin` 0x6d9/0x6da/0x6dc), whose OPARG source is `arg`, inserted before
// `where` and line-stamped; the open code c2 has (TupAlloc / TupAppendSrcInstrMemRefRegs / TupInsertBefore inlined)
static __forceinline TUPLE* MkIvInstr(TUPLE* arg, unsigned short intrin, TUPLE* where)
{
    TUPLE* in;

    in = TupAlloc(TK_INTRINSIC);
    in->u.h.iflags |= 1;
    OPC(in) = 0x2cc;
    TTY(in) = 0x1004;
    in->u.intrin.intrin = intrin;
    if (arg != 0) {
        if (((1 << K(arg)) & TK_LEAF_MASK) != 0) {
            if (LFL(arg) & 0x10)
                arg = TupCopy(arg);
            LFL(arg) |= 0x10;
        }
        SRC(in) = arg;
    }
    TupAppendSrcInstrMemRefRegs(in);
    if (where != 0) {
        InsBefore(where, in);
    }
    in->u.ins.line = LineOffset;
    return in;
}

// 10c70df0  emit a call to _local_unwind(level) before `where` (via SEH4 intrinsic 0x6d9); `label` is a finally entry
// whose label SSR is kept
TUPLE* __fastcall iv_local_unwind(int level, TUPLE* label, TUPLE* volatile where)
{
    TUPLE* leaf;
    TUPLE* rl;
    TUPLE* as;
    SYM* tmp;

    if (Wvm_flag == 0 && FWvmManagedNative == 0) {
        leaf = TupAlloc(TK_ICONST);
        leaf->u.icon.value = level;
        OPC(leaf) = 0x275;
        TTY(leaf) = 0x1004;
        as = TupMakeTmpUnary(0x28a, 0x1004, leaf, TupInsertBefore, where);
    } else {
        LBL_FLAGS(label->u.ins.x24.label) |= 1;
        leaf = TupAlloc(TK_CODEADDR);
        OPC(leaf) = 0x284;
        leaf->u.sym.u.ssr = (SSR*)label->u.ins.x24.label;
        tmp = SymAlloc(3);
        tmp->ty = 0x1004;
        tmp->size = 4;
        tmp->base = tmp;
        {
            unsigned c = 0, v = 3;
            do { c++; v >>= 1; } while (v != 0);
            tmp->alignCode = (unsigned char)(c + 1);
        }
        rl = TupAlloc(TK_REG);
        rl->u.reg.sym = tmp;
        rl->u.reg.reg = tmp;
        OPC(rl) = 0x279;
        TTY(rl) = 0x1004;
        as = TupMakeUnary(0x28a, 0x1004, rl, leaf, TupInsertBefore, where);
        tmp->def = as;
    }
    return MkIvInstr(DST(as), 0x6d9, where);
}

// 10c70f80  emit _resetsp (intrinsic 0x6da): the stack pointer of `level` (level * 4 bytes in the registration)
TUPLE* __fastcall iv_resetsp(int level, TUPLE* where)
{
    SYM* tmp;
    TUPLE* leaf;
    TUPLE* rl;
    TUPLE* as;

    leaf = TupAlloc(TK_ICONST);
    leaf->u.icon.value = level * 4;
    OPC(leaf) = 0x275;
    TTY(leaf) = 0x1004;
    tmp = SymAlloc(3);
    tmp->ty = 0x1004;
    tmp->size = 4;
    tmp->base = tmp;
    tmp->alignCode = AlignCodeForSize(4, 0);
    rl = TupAlloc(TK_REG);
    rl->u.reg.sym = tmp;
    rl->u.reg.reg = tmp;
    OPC(rl) = 0x279;
    TTY(rl) = 0x1004;
    as = TupMakeUnary(0x28a, 0x1004, rl, leaf, TupInsertBefore, where);
    tmp->def = as;
    return MkIvInstr(DST(as), 0x6da, where);
}

// 10c710d0  emit the trylevel reset (intrinsic 0x6dc) to `level`
TUPLE* __fastcall iv_reset_trylevel(int level, TUPLE* where)
{
    SYM* tmp;
    TUPLE* c;
    TUPLE* rl;
    TUPLE* as;

    c = TupAlloc(TK_ICONST);
    c->u.icon.value = level;
    OPC(c) = 0x275;
    TTY(c) = 0x1004;
    tmp = SymAlloc(3);
    tmp->ty = 0x1004;
    tmp->size = 4;
    tmp->base = tmp;
    tmp->alignCode = AlignCodeForSize(4, 0);
    rl = TupAlloc(TK_REG);
    rl->u.reg.sym = tmp;
    rl->u.reg.reg = tmp;
    OPC(rl) = 0x279;
    TTY(rl) = 0x1004;
    as = TupMakeUnary(0x28a, 0x1004, rl, c, TupInsertBefore, where);
    tmp->def = as;
    return MkIvInstr(DST(as), 0x6dc, where);
}

// 10c71220  the try record at `level` (0 for the default level); ICE (line 0x8b2) when missing
SEHINFO* __fastcall find_ti(SEHINFO* from, int level)
{
    SEHINFO* r;
    int lv = (int)(size_t)from;   /* the original's first (ecx) argument is the level */

    r = Trylist;
    if (lv == SehDefaultTryLevel)
        return 0;
    for (;; r = r->next) {
        if (r == 0)
            ICE(0x8b2);
        if (r->level == lv)
            return r;
    }
}

// 10c71260  push a try record on the exception stack
void __fastcall except_push(SEHINFO* ti)
{
    EXCNODE* n;

    if (Exception_free) {
        n = Exception_free;
        Exception_free = n->next;
    } else
        n = (EXCNODE*)getmem(0, 8);
    n->next = Exception_Stack;
    n->ti = ti;
    Exception_Stack = n;
}

// 10c712a0  pop the exception stack
void __fastcall except_pop(void)
{
    EXCNODE* n;
    EXCNODE* nx;

    n = Exception_Stack;
    nx = n->next;
    n->next = Exception_free;
    Exception_free = n;
    Exception_Stack = nx;
}

// 10c712c0  the innermost open try record
SEHINFO* __fastcall current_try(void)
{
    if (Exception_Stack == 0)
        return 0;
    return Exception_Stack->ti;
}

// 10c712d0  does t write the exception-state variable (the SEH / GEH record's state field)
int __fastcall EhTupIsAsyncStateUpdate(TUPLE* t)
{
    TUPLE* d = DST(t);

    if (d != 0 && K(d) == TK_SYM) {
        SYM* base = LSYM(d)->base;
        if ((Function->flags & 0x140000) == 0 || (Module->flags44c & 0x8000) != 0) {
            if ((Function->entry->flags & 0x1000) != 0 && base == SEH_rec)
                return 1;
        } else if (base == GEH_rec)
            return 1;
    }
    return 0;
}

// 10c71340  emit the FPO records for the try scopes (line ranges of each __try / __finally body)
void __fastcall emit_SEH_debug(FUNC* f)
{
    SEHINFO* ti;

    for (ti = (SEHINFO*)f->f18; ti != 0; ti = ti->next) {
        TUPLE* first = (TUPLE*)ti->lblFinally;       // [I] the first line-bearing label of the range
        if (first != 0) {
            unsigned lo;
            unsigned hi;
            if (ti->kind == 1) {
                if (ti->lblEnd != 0 && (first = (TUPLE*)ti->lblFilter) != 0 && (hi = ti->lblEnd->offset, ti->lblFilter->offset <= hi)) {
                    lo = ti->lblFilter->offset;
                    emit_fpo_record(lo - f->entry->offset, (hi - lo) + 1, 0, 0, 0, 0, 1, 0, 0, (SSR*)f->entry);
                }
            } else {
                if (ti->kind != 2)
                    ICE(0x933);
                if (ti->lblEnd != 0 && ti->lblFinally->offset <= (hi = ti->lblEnd->offset)) {
                    lo = ti->lblFinally->offset;
                    emit_fpo_record(lo - f->entry->offset, (hi - lo) + 1, 0, 0, 0, 0, 1, 0, 0, (SSR*)f->entry);
                }
            }
        }
    }
}

// 10c713e0  walk out through the scopes from `from` to the try at level `level`, copying the unwinding tuples
// (everything except the SEH markers) in front of `where` and calling `each` for each scope left; returns the
// label of the outermost scope reached
TUPLE* __fastcall SehGetScopeGotoLabel(TUPLE* from, TUPLE* where, int level, void (__fastcall* each)(TUPLE*))
{
    for (;;) {
        TUPLE* t;
        TUPLE* u;
        SEHINFO* ti;

        for (t = NEXT(from); t != 0; t = NEXT(t)) {
            if (((1 << K(t)) & 0x140000) != 0 && OPC(t) != 0x2c6) {
                if (OPC(t) == 0x2ca)
                    break;
                t = BRANCH_LABEL(t);
            }
        }
        if (each != 0)
            each(t);
        for (u = NEXT(from); u != t; u = NEXT(u)) {
            unsigned char k = K(u);
            if (k != TK_LABEL && k != TK_BLOCK && (k != TK_PRAGMA || (OPC(u) != 0x2fb && OPC(u) != 0x2fa))) {
                if (((1 << k) & 0x140000) != 0) {
                    if (OPC(u) != 0x2c6)
                        u = BRANCH_LABEL(u);
                } else {
                    switch (OPC(u)) {
                    case 0x2d0: case 0x2d1: case 0x2d2: case 0x2d4:
                    case 0x2e1: case 0x2e8: case 0x2e9: case 0x2eb:
                        break;
                    default:
                        if (where != 0) {
                            TUPLE* c = TupCopy(u);
                            InsBefore(where, c);
                        }
                    }
                }
            }
        }
        for (ti = (SEHINFO*)AT32(t, 0x34); ti->level != level; ti = ti->next)
            ;
        level = ti->finallyLevel;
        if (level == SehDefaultTryLevel)
            return (TUPLE*)ti->outerLevel;      // [I] the label tuple stored in the record
        from = (TUPLE*)ti->outerLevel;
    }
}

// 10c71530  the temporary that carries the return value across the unwinding: a register temp, or (EnC) a user variable
TUPLE* __fastcall EhgMakeEHRetVar(TUPLE* t)
{
    TY ty = TTY(t);
    TUPLE* leaf;

    if (EnC_build == 0 && EnC_rebuild == 0) {
        SYM* s = SymMakeTmpReg(ty);
        leaf = TupAlloc(TK_SYM);
        OPC(leaf) = 0x27a;
        TTY(leaf) = ty;
        LSYM(leaf) = s;
        LSYM(leaf)->fl7 |= 4;
        return leaf;
    } else {
        int cls = iltype(ty);
        SSR* ssr = newnametabwithname(0, Function->symtab, cls, ty & 0xfff, 1, 0, 4, 0, 0);    // regs: segclass 4 ecx, pool 0 edx, name 0 eax
        SYM* s = SymMakeUserVar(ssr);
        leaf = TupAlloc(TK_SYM);
        OPC(leaf) = SymExtractOpcode[s->kind];
        TTY(leaf) = s->ty;
        LSYM(leaf) = s;
        LSYM(leaf)->fl7 |= 4;
        return leaf;
    }
}
