// c2.dll ehexcept.obj (F:\SP\vctools\compiler\utc\src\P2\ehexcept.c): C++ EH canonicalisation, state numbering and
// funclet generation. First draft; per-function status in ehexcept.md. Functions in original address order.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4028 4142 4244 4267 4101 4005 4113 4029)
#define ICE_FILE C2_SRCDIR L"ehexcept.c"

// ---- tuple accessors (il.h): names for the offsets this module uses -------------------------------------------
#define T_NEXT(t)   ((t)->u.h.next)
#define T_PREV(t)   ((t)->u.ins.prev)
#define T_OP(t)     ((t)->u.h.opcode)
#define T_KIND(t)   ((t)->u.h.kind)
#define T_ISINSTR(t) ((t)->u.h.iflags & 1)
#define T_SRC(t)    ((t)->u.instr.src)
#define T_DST(t)    ((t)->u.instr.dst)
#define T_AUX(t)    ((EHAUX*)(t)->u.eh.aux)
#define T_LINE(t)   ((t)->u.ins.line)
#define T_LABEL(t)  ((t)->u.ins.x24.label)
#define T_SYM(l)    ((l)->u.sym.u.sym)
#define T_SSR(l)    ((l)->u.sym.u.ssr)
#define T_INTRIN(t) ((t)->u.intrin.intrin)
#define LBL_STATE(l) (*(int*)(l)->f37)          // SSR_LABEL +0x37: EH state of the label (il.h f37)
#define LBL_FLAGS(l) (*(u32*)&(l)->rest[0])     // SSR_LABEL +0x43 (il.h rest[0]): bit0 EH label
#define LBL_COUNT(l) ((l)->refCount)            // SSR_LABEL +0x3b
#define LBL_TUPLE(l) ((l)->tuple)               // SSR_LABEL +0x33
#define SET_LINE(f, off) (LineOffset = (off), LineNumber = (f)->baseLine + LineOffset)
#define EH_FIRST(f) (((BLOCK*)(f)->fg->g.first)->first)             // first tuple of the stream (the TK_BLOCK)
#define EH_END(f)   (((BLOCK*)(f)->fg->g.last)->end)                // the exit block's end marker
#define TRY_POPPED(t) (*(int*)&(t)->lastCatch)                    // EHTRY +0x24 reused after preprocess_EH: 0 open, -1 popped
// FUNC +0x58 (il.h f58): users of a funclet FUNC
#define FUNC_USERS(f) (*(int*)((char*)(f) + 0x58))
// the "this function is EH-opt'd and may not throw" test CxxEH_canons and EhSyncWalk repeat
#define EH_NOTHROW(f) (((f)->flags & FUNCF_EHS) && ((((f)->entry->flags & 0x800) && !((f)->flags & 0x100000)) || \
                       (Function != (f) && (Function->entry->flags & 0x800) && !(Function->flags & 0x100000))))

// ---- prototypes of other modules this one calls (c2.h "other modules") ------------------------------------------

static void EhSetAlign(SSR* s, int lg)      // newnametab'd table: alignment log2 in SSR.attr bits 25-28
{
    s->attr = (s->attr & ~0x1e000000u) | (((u32)lg << 25) & 0x1e000000u);
    if (s->sym)
        SymChangeAlignment(s->sym->base, lg);
}

// the funclet-building helpers below pass an extra "insert-before-this" convention: TupInsertBefore(where, t)
#define INS_BEFORE(where, t) TupInsertBefore((where), (t))
#define INS_AFTER(where, t)  TupInsertAfter((where), (t))
#define INS_LIST_AFTER(where, l) TupInsertListAfter((where), (l))
// EH funclet pieces: an OPONERROR goto to a label tuple (TupMakeBranch with the non-local bit), line = LineOffset
static __forceinline TUPLE* EhEmitOnError(TUPLE* label, TUPINSERTFN ins, TUPLE* where)
{
    TUPLE* g = TupMakeBranch(OPONERROR, 0, label, 0, 0, ins, where);
    T_LINE(g) = (u16)LineOffset;
    return g;
}
// tuple.obj 10bf4bb0 TupMakeLabel, inlined by LTCG at these call sites
static __forceinline TUPLE* EhMakeLabelTuple(SSR_LABEL* s)
{
    TUPLE* t = TupAlloc(TK_LABEL);
    t->u.ins.x24.label = s;
    t->u.h.opcode = OPLABEL;
    s->tuple = t;
    t->u.ins.line = 0;
    return t;
}
#define UNLINK_FREE(t) (TupUnlink(t), TupFree(t))
// a fresh 32-bit temp register leaf, as c2 inlined it (SymAlloc kind 3 + TupAlloc(OPREG)); TupMakeTmpReg
#define NEW_TMP() TupMakeTmpReg(0x1004)
// 32-bit constant leaf (TupAlloc(OPICONST), +0x18 = value, +0x1c = sign)
#define NEW_ICON(v) TupMakeIntConst(0x1004, (int)(v))
// local-variable leaf (TupAlloc(OPLOCAL) with the SYM at +0x18)
#define NEW_LOCAL(s) TupMakeSym(OPLOCAL, 0x1004, (s))

/* ---- functions ---------------------------------------------------------------------------------------------- */

// 0x10c66d40 regs: f ecx, flag stack
__declspec(noinline) void __fastcall precanon_CxxEH(FUNC* f, int arg, int doit)
{
    if (doit) {
        if (!(Function->flags & 0x800000) && !(Function->entry->flags & 0x1000)) {
            init_ehinfo();
            preprocess_EH(Function, 0);
        }
        if (arg)
            EH_SaveFlagInits = EH_FlagInits;
        reinit_ehinfo();
        preprocess_EH(f, !arg);
        return;
    }
    EH_CondVar = 0;
    init_ehinfo();
    preprocess_EH(f, 0);
}

// 0x10c66dc0 regs: f stack
void __fastcall preprocess_EH(FUNC* f, int param_4)
{
    TUPLE* t;
    TUPLE* nextT;
    TUPLE* s;
    int i;
    int tokens[2];
    EHTRY* try_;

    tokens[0] = 0;
    f->flags |= 0x800000;
    if ((f->flags & 0x8000000) || ((f->flags & FUNCF_EH20) && Wvm_flag))
        ComEHTryCatchFinallyTransform(f);
    ssrCxxEHTokens[0] = 0; ssrCxxEHTokens[1] = 0; ssrCxxEHTokens[2] = 0;
    ssrCxxEHTokens[3] = 0; ssrCxxEHTokens[4] = 0;
    EH_TryStack = 0;
    for (t = EH_FIRST(f); t; t = nextT) {
        nextT = T_NEXT(t);
        if (T_LINE(t) != 0)
            SET_LINE(f, T_LINE(t));
        switch (T_KIND(t)) {
        case TK_BRANCH:
            if (T_OP(t) == OPGOTO) {
                s = T_SRC(t);
                if (T_SSR(s)->subcls == 'G')
                    nextT = move_na_unwind(t, (TUPLE**)tokens);
            }
            break;
        case TK_INTRINSIC:
            if (T_INTRIN(t) == 0x328) {            // collects the CxxEH token arguments, then deletes the call
                i = 0;
                for (s = T_SRC(t); s; s = T_NEXT(s)) {
                    TUPLE* def = T_SYM(s)->def;
                    ssrCxxEHTokens[i++] = (int)T_SRC(def)->u.icon.value;
                    UNLINK_FREE(def);
                }
                UNLINK_FREE(t);
            }
            break;
        case TK_EHINSTR:
            if ((f->flags & FUNCF_EH20) && (unsigned)(T_OP(t) - OPEHTRY) < 0xf) {
                switch (T_OP(t)) {
                case OPEHTRY:
                    if (EH_TryStack && EH_TryStack->lastCatch)
                        EH_TryStack->lastCatch->isLast = 1;
                    try_ = new_ehtry();
                    T_AUX(t)->f0c = try_;
                    try_->tuple = t;
                    try_->outer = EH_TryStack;
                    EH_TryStack = try_;
                    break;
                case OPCATCH:
                    T_AUX(t)->f00 = new_catch(t, EH_TryStack, (SSR*)T_AUX(t)->f04, (SYM*)T_AUX(t)->f08, (SYM*)T_AUX(t)->f00);
                    T_AUX(t)->f0c = EH_TryStack;
                    break;
                case OPEHENDTRY:
                    try_ = EH_TryStack;
                    EH_TryStack = try_->outer;
                    if (try_->finally) {
                        TUPLE* x = TupMakeExcept(try_->finally->isFault ? 0x2ee : 0x2e9, 0x1004);
                        x->u.eh.aux = getmem(0, 0x18);
                        T_AUX(x)->f0c = try_;
                        T_AUX(x)->f08 = try_->finally;
                        TupInsertBefore(t, x);
                    }
                    T_AUX(t)->f0c = try_;
                    if (EH_TryList == 0)
                        EH_TryList = EH_TryListEnd = try_;
                    else {
                        EH_TryListEnd->next = try_;
                        EH_TryListEnd = try_;
                    }
                    T_LINE(t) = 0;
                    break;
                case OPEHFINALLY:
                case OPEHFAULT:
                    T_AUX(t)->f08 = new_finally();
                    EH_TryStack->finally = (EHFINALLY*)T_AUX(t)->f08;
                    EH_TryStack->finally->isFault = (T_OP(t) == OPEHFAULT);
                    EH_TryStack->flags |= 1;
                    T_AUX(t)->f0c = EH_TryStack;
                    break;
                }
            }
            break;
        case TK_ENTRY:
            if (param_4 == 0)
                EH_FlagInits = t;
            break;
        case TK_LABEL: {
            SSR_LABEL* lab = T_LABEL(t);
            int state = -1;
            const char* fmt;
            char* name;
            size_t n;
            for (try_ = EH_TryStack; try_; try_ = try_->outer) {
                if (try_->lastCatch == 0 && (try_->finally == 0 || !(try_->flags & 1))) {
                    state = try_->id;
                    break;
                }
            }
            LBL_STATE(lab) = state;
            if (lab->subcls == 'G')
                fmt = "__unwind$%s$%d";
            else if (lab->subcls == 'H')
                fmt = "__tryend$%s$%d";
            else
                break;
            n = strlen(Function->entry->name) + 0x16;
            name = (char*)getmem(4, n);
            sprintf_s(name, n, fmt, Function->entry->name, nextId++);
            lab->name = name;
            break;
        }
        }
    }
}

// 0x10c671d0
EHTRY* __fastcall new_ehtry(void)
{
    EHTRY* e = (EHTRY*)getmem(0, 0x4c);
    SSR_LABEL* lab;
    TUPLE* lt;

    e->flags &= ~1u;
    e->id = EH_TryCount++;
    e->next = 0;
    e->ncatch = 0;
    e->catches = 0;
    e->lastCatch = 0;
    lab = newlabel();
    e->label = lab;
    lt = EhMakeLabelTuple(lab);
    (void)lt;
    return e;
}

// 0x10c67230 regs: try edi, type ebx, t/a/b on the stack
EHCATCH* __fastcall new_catch(TUPLE* t, EHTRY* try_, SSR* type, SYM* a, SYM* b)
{
    EHCATCH* c = (EHCATCH*)getmem(0, 0x34);

    c->next = 0;
    c->f04 = a;
    c->type = type;
    c->label = EhNewCatchLabel();
    c->f14 = b;
    if (try_->ncatch == 0)
        try_->catches = c;
    else
        try_->lastCatch->next = c;
    try_->ncatch++;
    try_->lastCatch = c;
    if (Wvm_flag && (type == 0 || !(type->flags & 0x1000000)) && !(Module->flags444 & 4)) {
        WvmEHTransformUnmanagedHandler(t, try_, c);
        return c;
    }
    c->f24 = 0;
    return c;
}

// 0x10c672c0
EHFINALLY* __fastcall new_finally(void)
{
    EHFINALLY* e = (EHFINALLY*)getmem(0, 0x1c);
    SSR_LABEL* lab = EhNewCatchLabel();

    e->label = lab;
    EhMakeLabelTuple(lab);
    return e;
}

// 0x10c67300 the "__catch$<func>$<n>" label of a handler
SSR_LABEL* __fastcall EhNewCatchLabel(void)
{
    SSR_LABEL* lab = newlabel();
    char* name;
    size_t n;

    LBL_FLAGS(lab) |= 1;
    lab->subcls = 'V';
    n = strlen(Function->entry->name) + 0x15;
    name = (char*)getmem(4, n);
    sprintf_s(name, n, "__catch$%s$%d", Function->entry->name, nextId++);
    lab->name = name;
    return lab;
}

// 0x10c67380 regs: t ecx, others stack; the 15.00 signature is (TUPLE*, TUPLE*, int, int, FUNC*)
TUPLE* __fastcall fix_function_popstate_early_ivmbarg(TUPLE* t, TUPLE* from, int a, int b, FUNC* f)
{
    int n = *(int*)T_AUX(t)->f00 - b;
    TUPLE* p;

    for (p = T_PREV(from); p; p = T_PREV(p)) {
        int flag;
        if (RdrProcessPushState(p, &flag, f) && flag && t)
            n--;
    }
    if (n == 0) {
        TupFree(t);
        return 0;
    }
    *(int*)T_AUX(t)->f00 = n;
    return t;
}

// 0x10c673f0 regs: blk edx, popstate/f on the stack. Counts down the OPPOPSTATE for every OPPUSHSTATE it finds
// already folded into an argument block (the 14.00 Ghidra drops the unused first parameter)
TUPLE* __fastcall fix_function_popstate(TUPLE* blk, TUPLE* pop, FUNC* f)
{
    FUNC* fn = Function;
    int n = (int)T_AUX(pop)->f00;
    TUPLE* l;

    for (l = T_NEXT(T_SRC(blk)); l; l = T_NEXT(l)) {
        TUPLE* d;
        if ((l->u.leaf.lflags & 0x20) || T_SYM(l)->def->u.h.opcode != OPMBARG)
            continue;
        d = T_SRC(T_SYM(l)->def);
        if (!(TKBIT(d) & 6) || !(d = T_SYM(d)->def))
            continue;
        if (Wvm_flag) {
            if (T_KIND(d) != TK_INTRINSIC)
                continue;
            if (T_INTRIN(d) == 0x21b)
                d = T_SYM(T_SRC(T_SYM(T_SRC(d))->def))->def;
        }
        if (T_KIND(d) == TK_INTRINSIC && T_INTRIN(d) == 0xdf) {
            d = T_SYM(T_SRC(T_SYM(T_SRC(d))->def))->def;
            if (d && T_OP(d) == OPPUSHSTATE) {
                EHAUX* a = T_AUX(d);
                if (!(a->flags08 & 0x10)) {
                    if ((f->flags & 8) &&
                        (((f->entry->flags & 0x800) && !(f->flags & 0x100000)) ||
                         (fn && (fn->entry->flags & 0x800) && !(fn->flags & 0x100000)))) {
                        n--;
                        a->flags08 |= 0x10;
                    }
                } else
                    n--;
            }
        }
    }
    if (n == 0) {
        TupFree(pop);
        return 0;
    }
    T_AUX(pop)->f00 = (void*)n;
    return pop;
}

// an OPINTRINSIC 0x6e6 (fwait) marker, as CxxEH_canons plants around FP operations inside a try
static void EhPlantFwait(TUPINSERTFN ins, TUPLE* where)
{
    TUPLE* x = TupMakeIntrinsic(OPINTRINSIC, 0x500a, 0, 0, 0, 0, 0, 0x6e6, ins, where);
    T_LINE(x) = (u16)LineOffset;
}

// 0x10c67540 regs: f stack
void __fastcall CxxEH_canons(FUNC* f, int arg)
{
    int hoist = 0;              // local_10: some OPPUSHSTATE hoisted args
    int anyPush = 0;            // local_c
    int callDepth = 0;          // local_20: OPINTRINSIC 0xde/0xdf nesting
    int tryDepth = 0;           // local_18
    int inTry = 0;              // bVar1
    EHTRY* lastTry = 0;         // local_1c
    int fwaitSlot;              // local_8
    TUPLE* t;
    TUPLE* nextT;

    for (t = EH_FIRST(f); t; t = nextT) {
        nextT = T_NEXT(t);
        if (!T_ISINSTR(t))
            continue;
        if (T_LINE(t) != 0)
            SET_LINE(f, T_LINE(t));
        if ((Module->flags444 & 4) && T_KIND(t) == TK_BRANCH && !(t->u.h.iflags & 8)) {
            int cur = EH_TryStack ? EH_TryStack->id : -1;
            SSR_LABEL* tl = (SSR_LABEL*)T_SSR(T_SRC(t));
            int st = LBL_STATE(tl);
            if (st < cur) {
                TUPLE* p = LBL_TUPLE(tl);
                int skip = 0;
                do {
                    p = T_NEXT(p);
                    if (T_OP(p) == OPEHTRY)
                        st = ((EHTRY*)T_AUX(p)->f0c)->id;
                    else if (T_ISINSTR(p) && T_OP(p) != OPEHFINALLY) {
                        if (cur != st)
                            skip = 1;
                        break;
                    }
                } while (cur != st);
                if (!skip) {
                    SSR_LABEL* nl = newlabel();
                    TUPLE* lt = TupMakeLabel(nl);
                    LBL_STATE(nl) = st;
                    TupInsertAfter(p, lt);
                    TupReplaceBranchTarget(t, lt, 0);
                }
            }
        }
        if ((unsigned)(T_OP(t) - 0x28d) >= 0x62)
            continue;
        switch (T_OP(t)) {
        case OPASSIGN:
        case OPVOLATILEASSIGN:
        case OPCMP:
            if (!(f->flags & 8) && (f->flags & 0x20) && (CurFunc->pragstat & 0x10000) && inTry) {
                if (!FPMShouldFWait(t, &fwaitSlot)) {
                    TUPLE* l;
                    for (l = T_SRC(t); l; l = T_NEXT(l)) {
                        if ((TKBIT(l) & 6) && T_SYM(l)->def && SduWalkTree2(T_SYM(l)->def, FPMShouldFWait, &fwaitSlot))
                            break;
                    }
                    if (!l)
                        break;
                }
                if (fwaitSlot != -1)
                    EhPlantFwait(TupInsertAfter, t);
            }
            break;
        case OPCALL:
            if (!(f->flags & 8) && (CurFunc->pragstat & 0x10000) && inTry && TupCallHasIEEE(t))
                t->u.call.callflags |= 0x10;
            break;
        case OPGOTO:
            lastTry = EH_TryStack;
            if (EH_TryStack && LBL_STATE((SSR_LABEL*)T_SSR(T_SRC(t))) != EH_TryStack->id) {
                SSR_LABEL* tl = (SSR_LABEL*)T_SSR(T_SRC(t));
                TUPLE* nx;
                TUPLE* pv;
                if (!(f->flags & 8) && (f->flags & 0x20))
                    EhPlantFwait(TupInsertBefore, t);
                nx = TupFindNextInstr(LBL_TUPLE(tl));
                pv = TupFindPrevInstr(LBL_TUPLE(tl));
                if (nx && T_OP(nx) != OPEHENDTRY && (!pv || T_OP(pv) != OPEHENDTRY)) {
                    TUPLE* x = TupMakeExcept(OPSETSTATE, 0x1004);
                    TUPLE* c = TupCopy(T_SRC(t));
                    x->u.instr.src = c;
                    c->u.leaf.lflags |= 0x10;
                    x->u.eh.aux = getmem(0, 0x18);
                    T_AUX(x)->f04 = EH_Stack;
                    TupInsertBefore(t, x);
                }
            }
            break;
        case OPINTRINSIC:
            if (T_INTRIN(t) == 0xde)
                callDepth++;
            else if (T_INTRIN(t) == 0xdf) {
                TUPLE* src0 = T_SRC(T_SYM(T_SRC(t))->def);      // *(*(*(src+0x18)+0x14)+0x28)
                TUPLE* use;
                callDepth--;
                if ((TKBIT(src0) & 6) && T_SYM(src0)->kind == SK_TMP && T_SYM(src0)->def == 0) {
                    TUPLE* u;
                    TUPLE* l2 = t;
                    if (Wvm_flag) {
                        u = TupFindUseSym(t, T_SYM(T_DST(t)), &use);
                        l2 = TupFindUseSym(u, T_SYM(T_DST(u)), &use);
                    }
                    u = TupFindUseSym(l2, T_SYM(T_DST(l2)), &use);
                    u = TupFindUseSym(u, T_SYM(T_DST(u)), &use);
                    {
                        TUPLE* d = T_DST(u);
                        if (d && (TKBIT(d) & 6) && T_SYM(d)->def)
                            SduHoistTuple(u);
                    }
                }
            }
            break;
        case OPPUSHSTATE:
            if (EH_NOTHROW(f))
                T_AUX(t)->flags08 |= 0x10;
            if (!(T_AUX(t)->flags08 & 0x10) && callDepth != 0 && SduHasMballo(t, 0)) {
                TUPLE* root = SduTreeRoot(t);
                TUPLE* top = SduTreeTop(root);
                TupNumberTuplesInRange(top, root);
                hoist |= SduHoistArgs(root, t);
            }
            anyPush |= canon_OPPUSHSTATE(f, t, arg);
            break;
        case OPPOPSTATE:
            if (!EH_NOTHROW(f) || (T_AUX(t)->flags08 & 7) != 2)
                canon_OPPOPSTATE(t);
            else
                TupRemove(t);
            break;
        case OPDTORACTION:
            canon_OPDTORACTION(t);
            break;
        case OPEHTRY:
            lastTry = (EHTRY*)T_AUX(t)->f0c;
            lastTry->outer = EH_TryStack;
            EH_TryStack = lastTry;
            canon_OPEHTRYCATCH(t);
            if (!(f->flags & 8) && (f->flags & 0x20))
                EhPlantFwait(TupInsertAfter, t);
            tryDepth++;
            inTry = 1;
            break;
        case OPCATCH:
            if (lastTry == (EHTRY*)T_AUX(t)->f0c) {
                if (!(f->flags & 8) && (f->flags & 0x20))
                    EhPlantFwait(TupInsertBefore, t);
                EH_TryStack = EH_TryStack->outer;
                lastTry = EH_TryStack;
            }
            canon_OPEHTRYCATCH(t);
            inTry = 0;
            break;
        case OPEHENDTRY:
            canon_OPEHTRYCATCH(t);
            if (--tryDepth == 0)
                inTry = 0;
            break;
        case OPEHFINALLY:
        case OPEHFAULT:
            lastTry = EH_TryStack->outer;
            EH_TryStack = lastTry;
            canon_OPEHTRYCATCH(t);
            break;
        }
    }
    f->flags2 |= (hoist & 1) << 16;
    if (anyPush == 0)
        f->flags &= ~0x40000u;
    if (EH_Stack)
        ICE(0x3cb);
}

// 0x10c67cc0 regs: t eax. The jump table (bytes at 0x10c67d58, indexed by opcode - 0x2df) maps OPEHTRY to case 0,
// OPCATCH to 1, OPEHFINALLY and OPEHFAULT to 3, everything else to no-op
void __fastcall canon_OPEHTRYCATCH(TUPLE* t)
{
    EHTRY* try_ = (EHTRY*)T_AUX(t)->f0c;
    EHINFO* e;

    switch (T_OP(t)) {
    case OPEHTRY:
        e = (EHINFO*)getmem(0, 0x44);
        e->kindFlags = (e->kindFlags & ~0xffu) | 6;
        e->kindFlags &= ~0x300u;
        e->rootNext = EH_Root;
        EH_Root = e;
        ehstate_push(e);
        e->list = (TUPLE*)try_;
        try_->state = e;
        TRY_POPPED(try_) = 0;
        return;
    case OPEHFINALLY:
    case OPEHFAULT:
        EH_Stack = EH_Stack->outer;
        return;
    case OPCATCH:
        if (TRY_POPPED(try_) == 0) {
            EH_Stack = EH_Stack->outer;
            TRY_POPPED(try_) = -1;
        }
        break;
    default:
        __assume(0);
    }
}

// 0x10c67d70 regs: f stack, t stack. Turns an OPPUSHSTATE (the construction of an object with a destructor)
// into the EH state push, and outlines its destructor calls into an "__unwindfunclet$" funclet.
int __fastcall canon_OPPUSHSTATE(FUNC* f, TUPLE* t, int arg)
{
    EHAUX* a = T_AUX(t);
    TUPLE* list = (TUPLE*)a->f00;
    TUPLE* l;
    TUPLE* copy;
    TUPLE* tail;
    TUPLE* endMark;
    TUPLE* lt;
    SSR_LABEL* nameLab;
    FUNC* funclet;
    EHINFO* e = 0;
    unsigned kind;
    unsigned fl;
    int needFlag;               // bVar26 / bVar7
    char* name;
    size_t n;

    a->f00 = 0;
    kind = a->flags08 & 7;
    for (l = list; l; l = T_NEXT(l))
        T_LINE(l) = 0;
    for (l = list; l; l = T_NEXT(l)) {
        if (T_KIND(l) != TK_CALL)
            continue;
        if (NoCodeGenPass) {
            TUPLE* target = T_SRC(l);
            SSR_FUNC* s = 0;
            if (T_KIND(target) == TK_CODEADDR)
                s = (SSR_FUNC*)T_SSR(target);
            else if (TKBIT(target) & 0x1e) {
                SSR* ss = T_SYM(target)->base->ssr;
                if (ss && (ss->attr & 0x400))
                    s = (SSR_FUNC*)ss;
            }
            if (s && (s->attr & 0x4000) && BottomOpt && s->cg &&
                ((SSR_FUNC*)s->cg->entry == s || (PogoMasterFlag == 1 && s->attr2 == (u32)s->cg->entry)))
                SSR_FIELD(s->cg, 0xb3, u32) &= ~0x400u;
        }
        if (Globopt_flag && !FWvmSafe && (!NoCodeGenPass || !PogoFlag) && kind != 2 && !TupQueryCallSideEffect(l))
            a->flags08 |= 0x10;
    }
    fl = a->flags08;
    needFlag = ((kind == 4 && !(fl & 0x10)) || (fl & 0x40));

    if (fl & 0x100) {
        e = (EHINFO*)getmem(0, 0x44);
        e->kindFlags = (e->kindFlags & ~0xffu) | 7;
        e->kindFlags &= ~0x300u;
        e->rootNext = EH_Root;
        EH_Root = e;
        ehstate_push(e);
        UNLINK_FREE(t);
        return Wvm_flag == 0;
    }
    if (fl & 0x10) {
        if (kind == 2 || kind == 4)
            TupFreeList(list);
        else {
            e = new_ehinfo((fl & 0x20) != 0, needFlag, kind);
            e->list = list;
            ehstate_push(e);
            if (needFlag) {         // flag |= bit
                TUPLE* ins = TupMakeBinary(OPOR, 0x1004, NEW_LOCAL(e->flagSym), NEW_LOCAL(e->flagSym),
                                           NEW_ICON(e->flagBit), TupInsertBefore, t);
                (void)ins;
            }
        }
        if (PogoFlag && !((SSR_FIELD(f->entry, 0xb0, u32) >> 11) & 1)) {
            T_OP(t) = OPILLEGAL;
            return 0;
        }
        SduRemoveTuple(t);
        return 0;
    }
    if (kind == 4) {
        if (EH_ReturnUDT) {
            e = EH_ReturnUDT;
            FUNC_USERS(e->funclet)++;
            a->f00 = 0;
            goto flagpart;
        }
    } else {
        e = new_ehinfo((fl & 0x20) != 0, needFlag, kind);
        if (kind != 2) {
            ehstate_push(e);
            e->list = list;
        }
    }

    copy = TupCopyUniqueList(list);
    for (tail = copy; T_NEXT(tail); tail = T_NEXT(tail))
        ;
    if (Wvm_flag) {         // rewrite a single `operator delete(p, ...)` call to the sized/array form
        TUPLE* p;
        for (p = copy; p && T_KIND(p) != TK_CALL; p = T_NEXT(p))
            ;
        if (p) {
            TUPLE* callee = T_SRC(p);
            TUPLE* nx = T_NEXT(callee);
            TUPLE* d;
            if (!nx || (!(nx->u.h.iflags & 0x80) &&
                        (!(TKBIT(callee) & 6) || !(d = T_SYM(callee)->def) ||
                         (!(d->u.h.iflags & 0x80) && !(T_SRC(d)->u.h.iflags & 0x80))))) {
                char* un;
                TupCopy(callee);
                un = cxx_undname_aux((char*)((SSR*)(void*)T_SYM(callee))->name, 0, 1);
                if (strcmp(un, "operator delete") != 0 && strcmp(un, "operator delete[]") != 0) {
                    int ok;
                    if (T_NEXT(T_NEXT(callee)) == 0)
                        ok = strstr(un, "::operator delete") != 0;
                    else {
                        TUPLE* n2 = T_NEXT(callee);
                        TUPLE* n3 = T_NEXT(n2);
                        ok = (T_NEXT(n2) != 0 && T_NEXT(n3) != 0 && T_NEXT(T_NEXT(n3)) == 0);
                    }
                    if (ok) {       // [I] the replacement callee's arguments were not recovered
                        TUPLE* addr = TupMakeCodeAddr(OPEXTERNAL, 0);
                        TupReplaceSrc(p, callee, addr);
                        addr = T_DST(TupMakeTmpUnary(OPARG, addr->u.h.type, addr, TupInsertBefore, p));
                        TupInsertBeforeSrc(p, T_NEXT(T_SRC(p)), addr);
                    }
                }
            }
        }
    }
    endMark = TupMakeExcept(OPEHRET, 0x1004);
    T_LINE(endMark) = (u16)LineOffset;
    TupInsertListAfter(tail, endMark);
    nameLab = newlabel();
    lt = TupMakeLabel(nameLab);
    nameLab->subcls = 'T';
    LBL_FLAGS(nameLab) |= 1;
    TupInsertListAfter(lt, copy);
    n = strlen(Function->entry->name) + 0x1d;
    name = (char*)getmem(4, n);
    sprintf_s(name, n, "__unwindfunclet$%s$%d", Function->entry->name, nextId++);
    nameLab->name = name;
    funclet = EhMakeFunclet((SYMBOL*)Function->entry, (SYMTAB*)Function->symtab);
    TupInsertListAfter(((BLOCK*)funclet->fg->g.first)->first, lt);
    EhRemoveExitGotos(funclet);
    if (needFlag) {
        TUPLE* lab2;
        TUPLE* tmp;
        TUPLE* ins;
        TUPLE* cmp;
        TUPLE* br;
        LineOffset = 0;
        if (kind == 4) {
            e = (EHINFO*)getmem(0, 0x44);
            e->kindFlags = (e->kindFlags & ~0xffu) | 4 | 0x100;
            e->rootNext = EH_Root;
            EH_Root = e;
            allocate_ehflag((unsigned long*)&e->flagBit, &e->flagSym);
            e->kindFlags &= ~0x200u;
            if (arg == 0)
                EH_ReturnUDT = e;
        }
        lab2 = TupMakeLabel(newlabel());
        TupInsertBefore(endMark, lab2);
        tmp = NEW_TMP();
        ins = TupMakeBinary(OPAND, 0x1004, tmp, NEW_LOCAL(e->flagSym), NEW_ICON(e->flagBit), TupInsertBefore, copy);
        T_SYM(tmp)->def = ins;
        cmp = TupMakeTmpCompare(OPCMP, 0x1004, T_DST(ins), NEW_ICON(0), TupInsertAfter, ins);
        br = TupMakeBranch(OPBRANCH, CC_EQ, lab2, 0, cmp, TupInsertAfter, cmp);
        TupMakeBinary(OPAND, 0x1004, NEW_LOCAL(e->flagSym), NEW_LOCAL(e->flagSym), NEW_ICON(~e->flagBit),
                      TupInsertAfter, br);
    }
    e->funcletLabel = T_LABEL(lt);
    for (l = ((BLOCK*)funclet->fg->g.first)->first; l != ((BLOCK*)funclet->fg->g.last)->end; l = T_NEXT(l))
        T_LINE(l) = 0;
    list = 0;
    e->funclet = funclet;
    FUNC_USERS(funclet) = 1;
flagpart:
    if (needFlag) {                 // flag |= bit after the push
        TUPLE* tmp = NEW_TMP();
        TUPLE* ins = TupMakeBinary(OPOR, 0x1004, tmp, NEW_LOCAL(e->flagSym), NEW_ICON(e->flagBit), TupInsertAfter, t);
        T_SYM(tmp)->def = ins;
        TupMakeUnary(OPASSIGN, 0x1004, NEW_LOCAL(e->flagSym), tmp, TupInsertAfter, ins);
    }
    if (list)
        TupFreeList(list);
    a->f04 = e;
    if (T_DST(t) && (TKBIT(T_DST(t)) & 6) && T_SYM(T_DST(t))->def)
        SduHoistTuple(t);
    return 1;
}

// append a getmem'd EHLIST node holding `data` to the circular-tail list `head` (node.last at +8 of the head)
static EHLIST* EhListAppend(EHLIST* head, void* data)
{
    EHLIST* n = (EHLIST*)getmem(0, 0x10);
    n->data = data;
    if (!head) {
        n->last = n;
        return n;
    }
    head->last->next = n;
    n->prev = head->last;
    head->last = n;
    return head;
}

// close the group of OPNEWSTATE tuples collected so far into an OPDTORACTION (inserted before the group's first
// tuple, `first`) and its OPDTOREND (after `tail`)
static TUPLE* EhCloseGroup(TUPLE* first, TUPLE* tail, TUPLE* groups, EHLIST* states, int count, u32 flags,
                           EHNODE* nodes, TUPLE** pEnd)
{
    TUPLE* x = TupMakeExcept(OPDTORACTION, 0x1004);
    TUPLE* y;
    T_LINE(x) = (u16)LineOffset;
    TupInsertBefore(first, x);
    x->u.eh.aux = getmem(0, 0x18);
    T_AUX(x)->f04 = groups;
    T_AUX(x)->flags08 = flags;
    T_AUX(x)->f00 = (void*)count;
    T_AUX(x)->f0c = nodes;
    y = TupMakeExcept(OPDTOREND, 0x1004);
    T_LINE(y) = (u16)LineOffset;
    TupInsertAfter(tail, y);
    y->u.eh.aux = getmem(0, 0x18);
    T_AUX(y)->f00 = x;
    *pEnd = y;
    return x;
}

// 0x10c686b0 regs: t eax. Expands an OPDTORACTION (run the destructors of the states it names) into OPNEWSTATE /
// OPDTORACTION groups, flag tests and the leave/catch-return that ends the scope.
void __fastcall canon_OPDTORACTION(TUPLE* t)
{
    EHAUX* a = T_AUX(t);
    int left = (int)a->f00;                 // local_24: states still to unwind
    u32 flags = a->flags08;
    int unwindOnly = (flags & 0x20) != 0;   // uVar8
    TUPLE* tail = 0;                        // piVar21
    EHINFO* catchState = 0;                 // local_10
    int groupCount = 0;                     // local_30
    EHLIST* states = 0;                     // local_34
    TUPLE* groups = 0;                      // local_38: chain of OPDTORACTION tuples through aux->f04
    TUPLE* first = 0;                       // local_2c: first OPNEWSTATE of the group
    EHNODE* nodes = 0;                      // local_28: list of the OPNEWSTATEs
    EHNODE* nodeTail = 0;
    EHINFO* st;
    EHINFO* cur;

    if (!EH_Stack)
        ICE(0x5ad);
    st = EH_Stack;
    cur = unwindOnly ? EH_Stack->outer : EH_Stack;
    for (;;) {
        u32 fl;
        EH_Stack = cur;
        if (!st)
            ICE(0x5b1);
        fl = st->kindFlags;
        if ((fl & 0xff) == (flags & 7)) {
            if (!(fl & 0x200)) {                    // add the state to the group
                TUPLE* x;
                states = EhListAppend(states, st);
                st->f2c++;
                groupCount++;
                x = TupMakeExcept(OPNEWSTATE, 0x1004);
                T_LINE(x) = (u16)LineOffset;
                x->u.eh.aux = getmem(0, 0x18);
                T_AUX(x)->f04 = st;
                if (tail)
                    TupInsertListAfter(tail, x);
                if (!first)
                    first = x;
                {
                    EHNODE* nd = (EHNODE*)getmem(0, 8);
                    if (nodes)
                        nodeTail->next = nd;
                    else
                        nodes = nd;
                    nd->data = x;
                    nodeTail = nd;
                }
                tail = x;
            } else if (groupCount != 0) {                    // a flagged state ends the group
                TUPLE* y;
                TUPLE* x = EhCloseGroup(first, tail, groups, states, groupCount, flags, nodes, &y);
                nodes = 0;
                groupCount = 0;
                first = 0;
                for (;;) {                                    // point every group of the chain at the state list
                    TUPLE* nx = (TUPLE*)T_AUX(x)->f04;
                    T_AUX(x)->f04 = states;
                    if (!nx)
                        break;
                    x = nx;
                }
                groups = 0;
                states = 0;
                tail = y;
            }
            if (!(st->kindFlags & 0x100)) {                  // plain: splice in the state's tuple list
                TUPLE* list = unwindOnly ? st->list : TupCopyUniqueList(st->list);
                TUPLE* p;
                if (unwindOnly)
                    st->list = 0;
                for (p = list; p; p = T_NEXT(p))
                    T_LINE(p) = (u16)LineOffset;
                if (tail)
                    TupInsertListAfter(tail, list);
                for (tail = list; T_NEXT(tail); tail = T_NEXT(tail))
                    ;
            } else {                                         // flag variable: if (flag & bit) { flag &= ~bit; list }
                TUPLE* prevTail = tail;
                TUPLE* lt = TupMakeLabel(newlabel());
                TUPLE* tmp = NEW_TMP();
                TUPLE* ins;
                TUPLE* cmp;
                TUPLE* br;
                TUPLE* clr;
                TUPLE* list;
                TUPLE* p;
                // [I] the insertion point of the first piece was not recovered; assumed `prevTail`
                ins = TupMakeBinary(OPAND, 0x1004, tmp, NEW_LOCAL(st->flagSym), NEW_ICON(st->flagBit),
                                    prevTail ? TupInsertListAfter : 0, prevTail);
                T_SYM(tmp)->def = ins;
                cmp = TupMakeTmpCompare(OPCMP, 0x1004, T_DST(ins), NEW_ICON(0), TupInsertListAfter, ins);
                br = TupMakeBranch(OPBRANCH, CC_EQ, lt, 0, cmp, TupInsertListAfter, cmp);
                clr = TupMakeBinary(OPAND, 0x1004, NEW_LOCAL(st->flagSym), NEW_LOCAL(st->flagSym),
                                    NEW_ICON(~st->flagBit), TupInsertListAfter, br);
                list = unwindOnly ? st->list : TupCopyUniqueList(st->list);
                if (unwindOnly)
                    st->list = 0;
                for (p = list; p; p = T_NEXT(p))
                    T_LINE(p) = (u16)LineOffset;
                TupInsertListAfter(clr, list);
                for (p = list; T_NEXT(p); p = T_NEXT(p))
                    ;
                TupInsertListAfter(p, lt);
                tail = lt;
            }
        } else if ((fl & 0xff) == 1) {
            left++;
            catchState = st;
        } else {
            TUPLE* x;
            TUPLE* prevTail = tail;
            int skip = 0;
            if ((fl & 0xff) == 6) {
                left++;
                if (!((EHTRY*)st->list)->finally ||
                    (((EHAUX*)((EHTRY*)st->list)->tuple->u.eh.aux)->f14 & 1) ||
                    (tail && T_OP(tail) == OPCATCHRET))
                    skip = 1;
            }
            if (!skip) {
                if (groupCount != 0) {
                    TUPLE* y;
                    x = EhCloseGroup(first, tail, groups, states, groupCount, flags, nodes, &y);
                    if (!tail)
                        tail = x;
                    nodes = 0;
                    groupCount = 0;
                    first = 0;
                    groups = x;
                    tail = y;
                    prevTail = tail;
                }
                while (groups) {
                    TUPLE* nx = (TUPLE*)T_AUX(groups)->f04;
                    T_AUX(groups)->f04 = states;
                    groups = nx;
                }
                states = 0;
                x = TupMakeUnaryNoDst((fl & 0xff) == 6 ? OPLEAVE : OPCATCHRET, 0, NEW_TMP(),
                                      prevTail ? TupInsertListAfter : 0, prevTail);
                x->u.h.iflags |= 8;
                T_LINE(x) = (u16)LineOffset;
                tail = x;
            }
        }
        if (--left < 1) {
            if (catchState)
                ehstate_push(catchState);
            if (tail) {
                TUPLE* head;
                TUPLE* y;
                if (groupCount != 0) {
                    TUPLE* g = TupMakeExcept(OPDTORACTION, 0x1004);
                    TupInsertBefore(first, g);
                    g->u.eh.aux = getmem(0, 0x18);
                    T_AUX(g)->f04 = groups;
                    T_AUX(g)->flags08 = flags;
                    T_AUX(g)->f00 = (void*)groupCount;
                    T_AUX(g)->f0c = nodes;
                    y = TupMakeExcept(OPDTOREND, 0x1004);
                    TupInsertListAfter(tail, y);
                    y->u.eh.aux = getmem(0, 0x18);
                    T_AUX(y)->f00 = g;
                    groups = g;
                    tail = y;
                }
                while (groups) {
                    TUPLE* nx = (TUPLE*)T_AUX(groups)->f04;
                    T_AUX(groups)->f04 = states;
                    groups = nx;
                }
                for (head = tail; T_PREV(head); head = T_PREV(head))
                    ;
                TupInsertListAfter(t, head);
                y = TupMakePragma(0x309);
                T_LINE(y) = 0;
                TupInsertAfter(t, y);
                y = TupMakePragma(0x30a);
                T_LINE(y) = 0;
                TupInsertAfter(tail, y);
                TupRemove(t);
                return;
            }
            T_AUX(t)->f04 = states;
            return;
        }
        if (!unwindOnly) {
            st = st->outer;
            cur = EH_Stack;
        } else {
            cur = EH_Stack->outer;
            st = EH_Stack;
        }
    }
}

// 0x10c69080 regs: t ebx
void __fastcall canon_OPPOPSTATE(TUPLE* t)
{
    EHAUX* a = T_AUX(t);
    int left = (int)a->f00;
    EHLIST* states = 0;
    int count = 0;
    EHINFO* s;

    if ((a->flags08 & 7) == 2) {
        if (T_DST(t)) {
            TUPLE* u = TupFindUseSym(t, T_SYM(T_DST(t)), 0);
            TUPLE* d = T_DST(u);
            if (d && (TKBIT(d) & 6) && T_SYM(d)->def) {
                TUPLE* root = T_NEXT(SduTreeRoot(u));
                if (u != root) {
                    while (T_OP(u) != OPPOPSTATE || T_DST(u) == 0) {
                        u = T_NEXT(u);
                        if (u == root)
                            return;
                    }
                    SduHoistTuple(u);
                    return;
                }
            }
        }
        return;
    }
    do {
        s = EH_Stack;
        EH_Stack = s->outer;
        if ((s->kindFlags & 0xff) != 7) {
            TupFreeList(s->list);
            s->list = 0;
            if (!(s->kindFlags & 0x200)) {
                EHLIST* nn = (EHLIST*)getmem(0, 0x10);
                nn->data = s;
                if (!states) {
                    nn->last = nn;
                    states = nn;
                } else {
                    states->last->next = nn;
                    nn->prev = states->last;
                    states->last = nn;
                }
                s->f2c++;
                count++;
            }
        }
        left--;
    } while (left > 0);
    if (count == 0) {
        if (t->u.ins.prev) t->u.ins.prev->u.h.next = t->u.h.next;
        if (t->u.h.next) t->u.h.next->u.ins.prev = t->u.ins.prev;
        TupFree(t);
        return;
    }
    a->f00 = (void*)count;
    a->f04 = states;
}

// 0x10c691d0 regs: t eax
int __fastcall TupIsReturnFromCatch(TUPLE* t)
{
    TUPLE* p;
    if (!T_ISINSTR(t))
        return 0;
    if (T_OP(t) == OPRET)
        return 1;
    if (T_OP(t) != OPGOTO)
        return 0;
    p = T_NEXT(LBL_TUPLE((SSR_LABEL*)T_SSR(T_SRC(t))));
    while (T_KIND(p) == TK_LABEL)
        p = T_NEXT(p);
    return T_KIND(p) == TK_EXIT;
}

// 0x10c69220 regs: f stack. Second walk: lays the try/catch/finally/fault structure out as labels and scope exits
void __fastcall postprocess_CxxEH(FUNC* f, int arg)
{
    TUPLE* t;
    TUPLE* nextT;
    EHINFO* e;

    EH_TryStack = 0;
    for (t = EH_FIRST(f); t; t = nextT) {
        nextT = T_NEXT(t);
        if (T_LINE(t) != 0)
            SET_LINE(f, T_LINE(t));
        if (!T_ISINSTR(t) || (unsigned)(T_OP(t) - OPCATCHRET) > 0x2d)
            continue;
        switch (T_OP(t)) {
        case OPCATCHRET:
        case OPLEAVE: {
            EHTRY* cur = EH_TryStack;
            TUPLE* p9 = 0;
            TUPLE* p11;
            TUPLE* limit;
            TUPLE* g;
            TUPLE* lab1;
            TUPLE* lab2;
            TUPLE* where;
            TUPLE* tgt;
            if (T_OP(t) == OPCATCHRET)
                while (TRY_POPPED(cur) == 0)
                    cur = cur->outer;
            if (!(TKBIT(T_SRC(t)) & 6) || T_SYM(T_SRC(t))->kind != SK_TMP)
                break;
            for (p11 = nextT; p11; p11 = T_NEXT(p11)) {
                p9 = p11;
                if (TupIsReturnFromCatch(p11) || T_OP(p11) == OPGOTO)
                    goto found;
            }
            goto retarget;
        found:
            do {                                    // the OPEHENDTRY that closes `cur`
                for (p9 = T_NEXT(p9); p9; p9 = T_NEXT(p9))
                    if (T_OP(p9) == OPEHENDTRY)
                        break;
            } while (cur != (EHTRY*)T_AUX(p9)->f0c);
            if (T_OP(p11) != OPGOTO) {
                for (p11 = T_NEXT(p11); p11; p11 = T_NEXT(p11))
                    if (T_ISINSTR(p11))
                        break;
            }
            limit = p11;
            if (T_OP(p11) == OPINTRINSIC) {
                for (limit = T_NEXT(p11); limit; limit = T_NEXT(limit))
                    if (T_ISINSTR(limit))
                        break;
            }
            for (where = T_NEXT(p9);
                 where && !T_ISINSTR(where) &&
                 (T_KIND(where) != TK_PRAGMA || (T_OP(where) != 0x2f9 && T_OP(where) != 0x2fa)) &&
                 T_KIND(where) != TK_EXIT &&
                 (T_KIND(where) != TK_LABEL || (T_LABEL(where)->subcls != 0 && where != LBL_TUPLE((SSR_LABEL*)T_SSR(T_SRC(limit)))));
                 where = T_NEXT(where))
                ;
            if (T_LINE(where) != 0)
                SET_LINE(f, T_LINE(where));
            lab1 = TupMakeLabel(newlabel());
            g = TupMakeBranch(OPGOTO, 0, lab1, 0, 0, TupInsertBefore, where);
            T_LINE(g) = (u16)LineOffset;
            TupInsertBefore(where, lab1);
            lab2 = TupMakeLabel(newlabel());
            TupInsertAfter(lab1, lab2);
            TupMoveRangeBefore(T_NEXT(t), limit, lab1);
            g = TupMakeBranch(OPGOTO, 0, lab2, 0, 0, TupInsertAfter, t);
            T_LINE(g) = (u16)LineOffset;
            nextT = T_NEXT(t);
        retarget:
            p11 = nextT;
            for (;;) {
                if (p11) {
                    switch (T_KIND(p11)) {
                    case TK_INSTR: case TK_MBINSTR: case TK_CALL: case TK_RETURN: case TK_QUESTION:
                    case TK_BRANCH: case TK_INTRINSIC: case TK_SWITCH: case TK_EHINSTR: case TK_TUPLIST:
                        if (T_OP(p11) != OPGOTO)
                            break;
                        /* fall through */
                    case TK_LABEL:
                        if (T_ISINSTR(p11)) {        // a goto: follow it to its label and drop it
                            TUPLE* dest = LBL_TUPLE((SSR_LABEL*)T_SSR(T_SRC(p11)));
                            UNLINK_FREE(p11);
                            nextT = T_NEXT(t);
                            p11 = dest;
                        }
                        goto have_label;
                    case TK_PRAGMA:
                        if (T_OP(p11) == 0x2fb && (p11 = T_NEXT(p11)) != 0)
                            continue;
                        break;
                    }
                }
                p11 = TupMakeLabel(newlabel());
                TupInsertAfter(t, p11);
                break;
            }
        have_label:
            TupAddToBranchList(p11, t);
            tgt = TupMakeCodeAddr(OPINTERNAL, (SSR*)T_LABEL(p11));
            TupReplaceSrc(t, T_SRC(t), tgt);
            break;
        }
        case OPDTORACTION: {
            TUPLE* end = nextT;
            TUPLE* p9;
            while (T_OP(end) != OPDTOREND)
                end = T_NEXT(end);
            for (p9 = T_NEXT(end); p9;) {
                TUPLE* n2 = T_NEXT(p9);
                if (!T_ISINSTR(p9) || T_OP(p9) != OPDTORACTION) {
                    if (T_KIND(p9) != TK_PRAGMA || T_OP(p9) != 0x2fb)
                        break;
                    p9 = n2;
                } else {
                    EHAUX* ta = T_AUX(t);
                    EHAUX* pa = T_AUX(p9);
                    TUPLE* lastNode;
                    EHLIST* last;
                    TUPLE* q;
                    if (ta->f08 != pa->f08)
                        break;
                    ta->f00 = (void*)((int)ta->f00 + (int)pa->f00);
                    for (lastNode = (TUPLE*)ta->f0c; T_NEXT(lastNode); lastNode = T_NEXT(lastNode))
                        ;
                    T_NEXT(lastNode) = (TUPLE*)pa->f0c;
                    last = ((EHLIST*)ta->f04)->last;
                    last->next = (EHLIST*)pa->f04;
                    ((EHLIST*)pa->f04)->prev = last;
                    ((EHLIST*)ta->f04)->last = ((EHLIST*)pa->f04)->last;
                    UNLINK_FREE(end);
                    for (q = n2; T_OP(q) != OPDTOREND; q = T_NEXT(q))
                        ;
                    T_AUX(q)->f00 = t;
                    nextT = T_NEXT(q);
                    UNLINK_FREE(p9);
                    p9 = nextT;
                    end = q;
                }
            }
            break;
        }
        case OPEHTRY: {
            EHTRY* s = (EHTRY*)T_AUX(t)->f0c;
            if (!(T_AUX(t)->f14 & 1)) {
                s->outer = EH_TryStack;
                EH_TryStack = s;
            }
            TRY_POPPED(s) = 0;
            break;
        }
        case OPCATCH: {
            EHTRY* try_ = (EHTRY*)T_AUX(t)->f0c;
            EHCATCH* c = (EHCATCH*)T_AUX(t)->f00;
            if (c == try_->catches) {
                TUPLE* g = TupMakeBranch(OPGOTO, 0, LBL_TUPLE(try_->label), 0, 0, TupInsertBefore, t);
                (void)g;
                if (FWvmManagedNative || Wvm_flag) {
                    TUPLE* lt = TupMakeLabel(newlabel());
                    try_->endLabel = lt;
                    TupInsertBefore(t, lt);
                    try_->scopeExit = ExceptMakeScopeExit(TupInsertBefore, t, LBL_TUPLE(try_->label));
                }
            } else if (FWvmManagedNative || Wvm_flag) {
                EHCATCH* prev = try_->lastCatch;
                TUPLE* lt = TupMakeLabel(newlabel());
                TUPLE* x;
                prev->endLabel = lt;
                TupInsertBefore(t, lt);
                x = TupMakeExcept(OPEHENDCATCH, 0x1004);
                x->u.eh.aux = getmem(0, 0x18);
                T_AUX(x)->f04 = T_AUX(t)->f04;
                T_AUX(x)->f00 = prev;
                T_AUX(x)->f0c = try_;
                TupInsertBefore(t, x);
                prev->scopeExit = ExceptMakeScopeExit(TupInsertBefore, t, LBL_TUPLE(try_->label));
            }
            {
                TUPLE* cl = TupMakeLabel(c->label);
                TupInsertBefore(t, cl);
            }
            try_->lastCatch = c;
            break;
        }
        case OPEHENDTRY: {
            EHTRY* try_ = (EHTRY*)T_AUX(t)->f0c;
            TUPLE* where;
            if ((FWvmManagedNative || Wvm_flag) && try_->lastCatch) {
                EHCATCH* lc = try_->lastCatch;
                TUPLE* lt = TupMakeLabel(newlabel());
                TUPLE* x;
                lc->endLabel = lt;
                TupInsertBefore(t, lt);
                x = TupMakeExcept(OPEHENDCATCH, 0x1004);
                x->u.eh.aux = getmem(0, 0x18);
                T_AUX(x)->f04 = T_AUX(t)->f04;
                T_AUX(x)->f00 = lc;
                T_AUX(x)->f0c = try_;
                TupInsertBefore(t, x);
                lc->scopeExit = ExceptMakeScopeExit(TupInsertBefore, t, LBL_TUPLE(try_->label));
            }
            for (where = T_NEXT(t);
                 where && !T_ISINSTR(where) && (T_KIND(where) != TK_PRAGMA || T_OP(where) != 0x2f9) &&
                 T_KIND(where) != TK_EXIT && (T_KIND(where) != TK_LABEL || T_LABEL(where)->subcls != 0);
                 where = T_NEXT(where))
                ;
            nextT = where;
            TupUnlink(t);
            TupInsertBefore(where, LBL_TUPLE(try_->label));
            TupInsertBefore(where, t);
            if (!(T_AUX(t)->f14 & 1))
                EH_TryStack = EH_TryStack->outer;
            break;
        }
        case OPEHFINALLY:
        case OPEHFAULT: {
            EHTRY* try_ = (EHTRY*)T_AUX(t)->f0c;
            EHFINALLY* fin = (EHFINALLY*)T_AUX(t)->f08;
            TUPLE* lt = TupMakeLabel(newlabel());
            try_->endLabel = lt;
            TupInsertBefore(t, lt);
            try_->scopeExit = ExceptMakeScopeExit(TupInsertBefore, t, LBL_TUPLE(fin->label));
            TupInsertBefore(t, LBL_TUPLE(fin->label));
            break;
        }
        case OPEHFINALLYEND:
        case OPEHFAULTEND: {
            EHTRY* try_ = (EHTRY*)T_AUX(t)->f0c;
            EHFINALLY* fin = (EHFINALLY*)T_AUX(t)->f08;
            TUPLE* lt = TupMakeLabel(newlabel());
            fin->f08 = (int)lt;
            TupInsertBefore(t, lt);
            fin->f10 = (int)ExceptMakeScopeExit(TupInsertAfter, t, LBL_TUPLE(try_->label));
            break;
        }
        }
    }
    for (e = EH_Root; e; e = e->rootNext) {
        if (e->list && (e->kindFlags & 0xff) != 6 && (e->kindFlags & 0xff) != 7) {
            TupFreeList(e->list);
            e->list = 0;
        }
    }
}

// 0x10c69df0
SSR_LABEL* __fastcall get_handler_thunk_label(void)
{
    if (!EH_HandlerThunk) {
        size_t n;
        char* name;
        EH_HandlerThunk = newlabel();
        LBL_FLAGS(EH_HandlerThunk) |= 1;
        EH_HandlerThunk->subcls = 'U';
        n = strlen(Function->entry->name) + 0xd;
        name = (char*)getmem(4, n);
        sprintf_s(name, n, "__ehhandler$%s", Function->entry->name);
        EH_HandlerThunk->name = name;
    }
    return EH_HandlerThunk;
}

// 0x10c69e70
void __fastcall init_ehinfo(void)
{
    EH_FlagInits = 0;
    EH_HandlerThunk = 0;
    EH_ReturnUDT = 0;
    EH_FlagsRoot = 0;
    EH_StateCount = 0;
    EH_TryCount = 0;
    funcletCount = 0;
    nextId = 0;
    EH_TryListEnd = 0;
    EH_TryList = 0;
    EH_Root = 0;
    EH_Stack = 0;
    EHInfo_Hash[0] = 0;   EHInfo_Hash[1] = 0;   EHInfo_Hash[2] = 0;   EHInfo_Hash[3] = 0;
    EHInfo_Hash[4] = 0;   EHInfo_Hash[5] = 0;   EHInfo_Hash[6] = 0;   EHInfo_Hash[7] = 0;
    EHInfo_Hash[8] = 0;   EHInfo_Hash[9] = 0;   EHInfo_Hash[10] = 0;  EHInfo_Hash[11] = 0;
    EHInfo_Hash[12] = 0;  EHInfo_Hash[13] = 0;  EHInfo_Hash[14] = 0;  EHInfo_Hash[15] = 0;
    EHInfo_Hash[16] = 0;  EHInfo_Hash[17] = 0;  EHInfo_Hash[18] = 0;  EHInfo_Hash[19] = 0;
    EHInfo_Hash[20] = 0;  EHInfo_Hash[21] = 0;  EHInfo_Hash[22] = 0;  EHInfo_Hash[23] = 0;
    EHInfo_Hash[24] = 0;  EHInfo_Hash[25] = 0;  EHInfo_Hash[26] = 0;  EHInfo_Hash[27] = 0;
    EHInfo_Hash[28] = 0;  EHInfo_Hash[29] = 0;  EHInfo_Hash[30] = 0;  EHInfo_Hash[31] = 0;
}

// 0x10c69f50
void __fastcall reinit_ehinfo(void)
{
    EH_StateCount = 0;
    EH_Stack = 0;
    EHInfo_Hash[0] = 0;   EHInfo_Hash[1] = 0;   EHInfo_Hash[2] = 0;   EHInfo_Hash[3] = 0;
    EHInfo_Hash[4] = 0;   EHInfo_Hash[5] = 0;   EHInfo_Hash[6] = 0;   EHInfo_Hash[7] = 0;
    EHInfo_Hash[8] = 0;   EHInfo_Hash[9] = 0;   EHInfo_Hash[10] = 0;  EHInfo_Hash[11] = 0;
    EHInfo_Hash[12] = 0;  EHInfo_Hash[13] = 0;  EHInfo_Hash[14] = 0;  EHInfo_Hash[15] = 0;
    EHInfo_Hash[16] = 0;  EHInfo_Hash[17] = 0;  EHInfo_Hash[18] = 0;  EHInfo_Hash[19] = 0;
    EHInfo_Hash[20] = 0;  EHInfo_Hash[21] = 0;  EHInfo_Hash[22] = 0;  EHInfo_Hash[23] = 0;
    EHInfo_Hash[24] = 0;  EHInfo_Hash[25] = 0;  EHInfo_Hash[26] = 0;  EHInfo_Hash[27] = 0;
    EHInfo_Hash[28] = 0;  EHInfo_Hash[29] = 0;  EHInfo_Hash[30] = 0;  EHInfo_Hash[31] = 0;
}

// 0x10c6a000 regs: bit/sym out parameters; hands out one bit of the function's EH flag word (a new flag variable
// per 32 bits)
void __fastcall allocate_ehflag(unsigned long* bit, SYM** sym)
{
    EHFLAGS* r = EH_FlagsRoot;

    if (!r || r->bits * 2 == 0) {
        TUPLE* init;
        r = (EHFLAGS*)getmem(0, 0xc);
        r->next = EH_FlagsRoot;
        r->bits = 1;
        EH_CondVar = (int)SymMakeUserVar(newnametab(Symtab, 2, 4, 1, 0, 4, 0, 0));    // modules.h: int EH_CondVar (a SYM*)
        r->sym = (SYM*)EH_CondVar;
        if ((Function->flags & 0x40000) && !(Function->flags & 8))
            ((SYM*)EH_CondVar)->fl6 |= 5;
        EH_FlagsRoot = r;
        init = TupMakeUnary(OPASSIGN, 0x1004, NEW_LOCAL(r->sym), NEW_ICON(0), TupInsertAfter, EH_FlagInits);
        EH_FlagInits = init;
        T_LINE(init) = 0;
        T_DST(init)->u.leaf.lflags2 |= 8;
    } else
        r->bits *= 2;
    *bit = r->bits;
    *sym = r->sym;
}

// 0x10c6a110 regs: bit9 eax, wantFlag ebx, kind on the stack
EHINFO* __fastcall new_ehinfo(unsigned bit9, unsigned wantFlag, unsigned kind)
{
    EHINFO* e = (EHINFO*)getmem(0, 0x44);

    e->kindFlags = (e->kindFlags & ~0xffu) | (u8)kind;
    e->rootNext = EH_Root;
    e->kindFlags = (e->kindFlags & ~0x100u) | ((wantFlag & 1) << 8);
    EH_Root = e;
    if (wantFlag)
        allocate_ehflag((unsigned long*)&e->flagBit, &e->flagSym);
    e->kindFlags = (e->kindFlags & ~0x200u) | ((bit9 & 1) << 9);
    return e;
}

// 0x10c6a170 regs: src edi (c2.h declares the result as TUPLE*; it is an EHINFO*)
TUPLE* __fastcall new_copy_ehinfo(void* srcp)
{
    EHINFO* src = (EHINFO*)srcp;
    u32 fl = src->kindFlags;
    unsigned char lo = (unsigned char)fl;
    unsigned bit9 = (fl >> 9) & 1;
    unsigned k = lo;
    EHINFO* e = (EHINFO*)getmem(0, 0x44);

    e->kindFlags = (e->kindFlags & ~0xffu) | lo;
    e->rootNext = EH_Root;
    e->kindFlags = (bit9 << 9) | (e->kindFlags & ~0x300u);
    e->orig = src->orig ? src->orig : src;
    EH_Root = e;
    if (k - 6 <= 1) {
        e->list = src->list;
        return (TUPLE*)e;
    }
    e->funcletLabel = src->funcletLabel;
    e->funclet = src->funclet;
    FUNC_USERS(e->funclet)++;
    e->f2c = src->f2c;
    e->f30 = src->f30;
    e->kindFlags ^= (e->kindFlags ^ src->kindFlags) & 0x100;
    if (src->kindFlags & 0x100) {
        e->flagBit = src->flagBit;
        e->flagSym = src->flagSym;
    }
    return (TUPLE*)e;
}

// 0x10c6a220 regs: e eax
__declspec(noinline) void __fastcall ehstate_push(EHINFO* e)
{
    u32 n = EH_StateCount++;

    e->state = n;
    e->parentState = EH_Stack == 0 ? (u32)-1 : EH_Stack->state;
    e->hashNext = EHInfo_Hash[(int)n % 32];
    EHInfo_Hash[(int)n % 32] = e;
    e->outer = EH_Stack;
    EH_Stack = e;
}

// 0x10c6a280 regs: state ecx; returns the record in eax
__declspec(noinline) EHINFO* __fastcall get_ehinfo(int state)
{
    EHINFO* e;

    for (e = EHInfo_Hash[state % 32]; e && e->state != (u32)state; e = e->hashNext)
        ;
    return e;
}

// 0x10c6a2b0 regs: f stack. Walks the function once, syncing the EH states with the pushes, pops and destructor
// actions that are still there; returns whether anything may throw
int __fastcall EhSyncWalk(FUNC* f, int arg)
{
    u32 mayThrow = 0;           // local_24
    u32 sawDead = 0;            // uVar8
    int depth = 0;              // local_20
    int first = 1;              // bVar1
    int noCall = 0;             // local_1c
    u32 ret = 0;                // uVar7
    EHINFO* udt;
    TUPLE* p;
    TUPLE* nextT;
    TUPLE* end;

    reinit_ehinfo();
    end = EH_END(f);
    p = T_NEXT(EH_FIRST(f));
    udt = EH_ReturnUDT;
    if (p != end) {
        do {
            nextT = T_NEXT(p);
            switch (T_OP(p)) {
            case OPRET:
                if (depth != 0) {
                    depth--;
                    if (--udt->f30 == 0) {
                        if (arg == 0) {
                            if (!(udt->kindFlags & 0x800))
                                mayThrow = 1;
                            else {
                                sawDead = 1;
                                udt->kindFlags &= ~0x400u;
                            }
                        } else if (udt->kindFlags & 0x400) {
                            EH_ReturnUDT = 0;
                            udt = 0;
                        }
                    }
                }
                break;
            case OPCALL:
                if (arg == 0 && noCall == 0) {
                    SSR* callee = TupGetCallFeSym(p);
                    if (!callee || !(callee->flags & 0x800)) {
                        EHINFO* e;
                        for (e = EH_Stack; e && !(e->kindFlags & 0x800); e = e->outer)
                            e->kindFlags |= 0x800;
                        if (udt)
                            udt->kindFlags |= 0x800;
                    }
                }
                break;
            case OPPUSHSTATE: {
                EHINFO* e = (EHINFO*)T_AUX(p)->f04;
                if ((e->kindFlags & 0xff) == 4) {
                    if (first) {
                        e->f30 = FUNC_USERS(e->funclet);
                        first = 0;
                    }
                    depth++;
                } else {
                    ehstate_push(e);
                    e->f30 = e->f2c;
                }
                if (arg == 0)
                    e->kindFlags = (e->kindFlags & ~0x800u) | 0x400;
                else if (e->kindFlags & 0x400) {
                    SduRemoveTuple(p);
                    udt = EH_ReturnUDT;
                }
                break;
            }
            case OPDTOREND:
            case OPPOPSTATE:
            case OPDTORACTION: {
                int r;
                if (T_OP(p) == OPDTOREND)
                    p = (TUPLE*)T_AUX(p)->f00;
                if ((T_AUX(p)->flags08 & 7) == 2)
                    r = NumOPPOPSTATE(p, arg, 0);
                else
                    r = NumOPDTORACTION(p, 0, arg);
                udt = EH_ReturnUDT;
                if (r != -1) {
                    if (arg == 0) {
                        mayThrow |= r & 1;
                        sawDead |= ((unsigned)r >> 1) & 1;
                    }
                    if (T_AUX(p)->f00 == 0) {
                        if (T_OP(p) == OPDTORACTION) {
                            TUPLE* q;
                            for (q = T_NEXT(p); T_OP(q) != OPDTOREND || T_AUX(q)->f00 != p; q = T_NEXT(q))
                                ;
                            UNLINK_FREE(q);
                        }
                        if (T_DST(p)) {
                            TUPLE* use;
                            TUPLE* u = TupFindUseSym(p, T_SYM(T_DST(p)), &use);
                            TupRemoveSrc(u, use);
                            TupRemoveDst(p, T_DST(p));
                        }
                        UNLINK_FREE(p);
                        udt = EH_ReturnUDT;
                    }
                }
                break;
            }
            case OPNEWSTATE:
                if (arg == 0) {
                    EHINFO* e = (EHINFO*)T_AUX(p)->f04;
                    if (!(e->kindFlags & 0x800))
                        mayThrow = 1;
                    else {
                        e->kindFlags &= ~0x400u;
                        sawDead = 1;
                    }
                }
                break;
            case OPINLINESTART:
                if (((SSR*)p->u.ins.x20.operand)->flags & 0x800)
                    noCall++;
                break;
            case OPINLINEEND:
                if (((SSR*)p->u.ins.x20.operand)->flags & 0x800)
                    noCall--;
                break;
            }
            p = nextT;
            ret = mayThrow;
        } while (nextT != end);
    }
    if (arg == 0 && sawDead == 0)
        f->flags &= ~0x40000u;
    return ret;
}

// 0x10c6a640 regs: t esi. Removes `state`'s OPNEWSTATE from the OPDTORACTION group `t`, and `node` from its list
void __fastcall EhSyncCleanDtor(TUPLE* t, EHINFO* state, EHLIST* node)
{
    EHAUX* a = T_AUX(t);

    if (state->orig)
        state = state->orig;
    if (T_OP(t) == OPDTORACTION) {
        EHNODE* n;
        EHNODE* prev = 0;
        EHINFO* s;
        if (!(state->kindFlags & 0x400))
            return;
        n = (EHNODE*)a->f0c;
        s = (EHINFO*)T_AUX(n->data)->f04;
        while (state != s) {
            EHNODE* nx = n->next;
            s = (EHINFO*)T_AUX(nx->data)->f04;
            prev = n;
            n = nx;
        }
        UNLINK_FREE(n->data);
        if (prev == 0)
            a->f0c = n->next;
        else
            prev->next = n->next;
        if (a->f0c) {
            TUPLE* first = ((EHNODE*)a->f0c)->data;
            if (t->u.ins.prev) t->u.ins.prev->u.h.next = t->u.h.next;
            if (t->u.h.next) t->u.h.next->u.ins.prev = t->u.ins.prev;
            t->u.ins.prev = 0;
            t->u.h.next = 0;
            t->u.ins.prev = first->u.ins.prev;
            first->u.ins.prev = t;
            t->u.h.next = first;
            t->u.ins.prev->u.h.next = t;
        }
    }
    if ((state->kindFlags & 0x400) && ((*(int*)&a->f00)--, node != 0)) {
        EHLIST* fix;
        if (node->prev == 0) {
            a->f04 = node->next;
            if (node->next == 0)
                return;
            node->next->prev = 0;
            fix = node->last;
        } else {
            node->prev->next = node->next;
            fix = node->prev;
            if (node->next) {
                node->next->prev = fix;
                return;
            }
        }
        ((EHLIST*)a->f04)->last = fix;
    }
}

// 0x10c6a770 regs: f stack. Numbers the EH states (OPPUSHSTATE/OPNEWSTATE/OPEHTRY...), turns state changes into
// EhgUpdateEhState calls and adds the OPONERROR edges from calls and exits to their handlers.
void __fastcall EhStateNumbering(FUNC* f)
{
    int udtDepth = 0;           // local_3c
    int wvmCatchDepth = 0;      // local_34
    int finallyDepth = 0;       // local_30
    int callDepth = 0;          // local_2c
    u32 hoist = 0;              // local_1c
    int needMove = 0;           // bVar4
    int sawSetState = 0;        // bVar3
    int inlineDepth = 0;        // local_38
    EHTRY* lastTry = 0;         // local_10
    EHTRY* curTry;              // local_40
    TUPLE* cur;
    TUPLE* nextT;
    TUPLE* end;
    EHINFO* e;
    TUPLE* p;

    EhInitEhCodegen(f);
    if (!(f->flags & 0x140000))
        return;
    for (p = EH_FIRST(f); p; p = T_NEXT(p))
        if (T_OP(p) == OPLABEL)
            p->u.ins.seqno &= ~0xff;
    end = EH_END(f);
    cur = T_NEXT(EH_FIRST(f));
    EH_TryStack = 0;
    EhOutOfScopeCalls = 0;
    if (cur != end) {
        do {
            EHINFO* top = EH_Stack;
            nextT = T_NEXT(cur);
            if (T_LINE(cur) != 0)
                SET_LINE(f, T_LINE(cur));
            switch (T_OP(cur)) {
            case OPRET:
                udtDepth--;
                break;
            case OPCALL: {
                SSR* callee;
                if ((f->flags & 8) && (callee = TupGetCallFeSym(cur), callee == 0 || !(callee->flags & 0x800))) {
                    if (Globopt_flag && !FWvmSafe)
                        goto note_out_of_scope;
                    goto after_note;
                }
                break;
            }
            case OPGOTO:
                if (LBL_TUPLE((SSR_LABEL*)T_SSR(T_SRC(cur)))->u.ins.seqno & 0xff) {    // backward goto: label already seen
                    if (EH_TryStack) {
                        if ((wvmCatchDepth || finallyDepth) && Wvm_flag && !(Module->flags444 & 4)) {
                            TUPLE* q = cur;
                            while (T_OP(q) != OPCATCH && T_OP(q) != OPEHFINALLY) {
                                if (T_OP(q) == OPEHFAULT || !(q = T_PREV(q)))
                                    break;
                            }
                            // [I] the target of this extra edge was not recovered; the try's end label is assumed
                            EhEmitOnError(LBL_TUPLE(((EHTRY*)T_AUX(q)->f0c)->label), TupInsertAfter, q);
                        }
                        goto exit_edges;
                    }
                } else {
                    curTry = EH_TryStack;
                    if (!(f->flags & 8) && EH_TryStack &&
                        LBL_STATE((SSR_LABEL*)T_SSR(T_SRC(cur))) != EH_TryStack->id)
                        goto exit_edges;
                }
                break;
            case OPCATCHRET:
                if (!Wvm_flag) {
                    e = get_ehinfo(lastTry->tryLow);
                    EhgUpdateEhState(-2, e->parentState, e, T_PREV(cur));
                }
                break;
            case OPEXITGOTO:
            exit_edges:
                curTry = EH_TryStack;
                if (!(f->flags & 8) && EH_TryStack) {
                    EHCATCH* c;
                    for (c = EH_TryStack->catches; c; c = c->next)
                        EhEmitOnError(LBL_TUPLE(c->label), TupInsertBefore, cur);
                    if (EH_TryStack->finally)
                        EhEmitOnError(LBL_TUPLE(EH_TryStack->finally->label), TupInsertBefore, cur);
                }
                if (!(f->flags & 8) && Globopt_flag && !FWvmSafe && T_OP(cur) == OPEXITGOTO) {
                    for (e = EH_Stack; e; e = e->outer)
                        e->kindFlags |= 0x1000;
                note_out_of_scope: {
                        EHINFO* o;
                        EHNODE* nd;
                        for (o = EH_Stack; o; o = o->outer)
                            if (o->funclet)
                                break;
                        if (!o && udtDepth != 0)
                            o = EH_ReturnUDT;
                        nd = (EHNODE*)getmem(0, 8);
                        nd->data = cur;
                        if (o == 0) {
                            nd->next = (EHNODE*)EhOutOfScopeCalls;
                            EhOutOfScopeCalls = nd;
                        } else {
                            nd->next = (EHNODE*)(*(EHNODE**)&o->f38);
                            *(EHNODE**)&o->f38 = nd;
                        }
                    }
                after_note:
                    {
                        EHTRY* tr = EH_TryStack;
                        curTry = tr;
                        if (T_KIND(cur) == TK_CALL && tr != 0) {
                            TUPLE* d = T_DST(cur);
                            if (d && (TKBIT(d) & 6) && T_SYM(d)->def) {
                                if (callDepth != 0 && SduHasMballo(cur, 0)) {
                                    TUPLE* root = SduTreeRoot(cur);
                                    TUPLE* top2 = SduTreeTop(root);
                                    TupNumberTuplesInRange(top2, root);
                                    hoist |= SduHoistArgs(root, cur);
                                }
                                SduHoistTuple(cur);
                            }
                            do {
                                EHCATCH* c;
                                if (0 < inlineDepth)
                                    break;
                                for (c = tr->catches; c; c = c->next)
                                    EhEmitOnError(LBL_TUPLE(c->label), TupInsertAfter, cur);
                                tr = tr->outer;
                            } while (tr != 0);
                            needMove = 1;
                        }
                    }
                }
                break;
            case OPINTRINSIC:
                if (T_INTRIN(cur) == 0xde)
                    callDepth++;
                else if (T_INTRIN(cur) == 0xdf)
                    callDepth--;
                break;
            case OPPUSHSTATE:
                if (T_SRC(cur) != 0 && NumOPPUSHSTATE(cur, 0, 1))
                    udtDepth++;
                break;
            case OPPOPSTATE:
                NumOPPOPSTATE(cur, 0, 1);
                break;
            case OPDTORACTION: {
                TUPLE* prev = T_PREV(cur);
                NumOPDTORACTION(cur, 1, 0);
                nextT = T_NEXT(prev);
                break;
            }
            case OPDTOREND:
                EH_Stack = (EHINFO*)T_AUX(cur)->f04;
                UNLINK_FREE(cur);
                break;
            case OPEHTRY: {
                EHTRY* tr = (EHTRY*)T_AUX(cur)->f0c;
                EHINFO* es;
                TUPLE* mark;
                curTry = tr;
                tr->outer = EH_TryStack;
                EH_TryStack = tr;
                es = tr->state;
                ehstate_push(es);
                tr->tryLow = es->state;
                EhgUpdateEhState(es->parentState, es->state, 0, cur);
                if (!(f->flags & 8)) {
                    EHCATCH* c;
                    TUPLE* stop;
                    TUPLE* l;
                    for (c = tr->catches; c; c = c->next)
                        EhEmitOnError(LBL_TUPLE(c->label), TupInsertAfter, cur);
                    if (Wvm_flag && !(Module->flags444 & 4)) {
                        for (mark = T_NEXT(cur); mark && T_OP(mark) != OPNEWSTATE; mark = T_NEXT(mark))
                            ;
                        // [I] target not recovered
                        EhEmitOnError(LBL_TUPLE(tr->label), TupInsertAfter, mark);
                    }
                    if (tr->finally) {
                        EhEmitOnError(LBL_TUPLE(tr->finally->label), TupInsertAfter, cur);
                        stop = LBL_TUPLE(tr->finally->label);
                        for (l = cur; l != T_NEXT(stop); l = T_NEXT(l))
                            if (T_ISINSTR(l)) {
                                TUPLE* d;
                                for (d = T_DST(l); d; d = T_NEXT(d))
                                    if (!(TKBIT(d) & 6) || T_SYM(d)->kind != SK_TMP)
                                        d->u.leaf.lflags2 |= 8;
                            }
                    }
                    if (!(f->flags & 0x8000000) && (!(f->flags & 0x100000) || !Wvm_flag))
                        stop = LBL_TUPLE(tr->catches->label);
                    else
                        stop = tr->catches ? LBL_TUPLE(tr->catches->label) : LBL_TUPLE(tr->finally->label);
                    for (l = cur; l != T_NEXT(stop); l = T_NEXT(l))
                        if (T_ISINSTR(l)) {
                            TUPLE* d;
                            for (d = T_DST(l); d; d = T_NEXT(d))
                                if (!(TKBIT(d) & 6) || T_SYM(d)->kind != SK_TMP)
                                    d->u.leaf.lflags2 |= 8;
                        }
                }
                break;
            }
            case OPCATCH:
                if (Wvm_flag)
                    wvmCatchDepth++;
                if (!(f->flags & 8) && T_AUX(cur)->f00 == (void*)((EHTRY*)T_AUX(cur)->f0c)->catches) {
                    TUPLE* pv = TupFindPrevInstr(cur);
                    EHCATCH* c;
                    for (c = curTry->catches; c; c = c->next)
                        EhEmitOnError(LBL_TUPLE(c->label), TupInsertBefore, pv);
                }
                lastTry = (EHTRY*)T_AUX(cur)->f0c;
                if (curTry == lastTry) {
                    EH_TryStack = EH_TryStack->outer;
                    curTry = EH_TryStack;
                }
                NumOPCATCH(cur);
                break;
            case OPEHENDTRY:
                NumOPEHENDTRY(cur, f);
                if (!FWvmManagedNative && !Wvm_flag)
                    UNLINK_FREE(cur);
                else {
                    TupUnlink(cur);
                    TupInsertBefore(((EHTRY*)T_AUX(cur)->f0c)->scopeExit, cur);
                }
                break;
            case OPNEWSTATE:
                if (T_AUX(cur)->f00 != 0)
                    EH_Stack = (EHINFO*)T_AUX(cur)->f0c;
                break;
            case OPSETSTATE:
                sawSetState = 1;
                break;
            case OPEHFINALLY:
            case OPEHFAULT: {
                EHINFO* ne;
                curTry = EH_TryStack->outer;
                finallyDepth++;
                EH_Stack = EH_Stack->outer;
                EH_TryStack = curTry;
                ((EHTRY*)T_AUX(cur)->f0c)->tryHigh = EH_StateCount - 1;
                ne = (EHINFO*)getmem(0, 0x44);
                ne->kindFlags = (ne->kindFlags & ~0xffu) | 6;
                ne->kindFlags &= ~0x300u;
                ne->rootNext = EH_Root;
                EH_Root = ne;
                ehstate_push(ne);
                T_AUX(cur)->f04 = EH_Stack;
                break;
            }
            case OPEHFINALLYEND:
            case OPEHFAULTEND:
                finallyDepth--;
                break;
            case OPEHENDCATCH:
                wvmCatchDepth--;
                break;
            case OPLABEL:
                cur->u.ins.seqno = (cur->u.ins.seqno & ~0xff) | 1;
                LBL_STATE(T_LABEL(cur)) = top ? (int)top->state : -1;
                break;
            case 0x2f4:
                if (EH_ReturnUDT && (f->flags2 & 0x100000))
                    EhgUpdateEhState(EH_ReturnUDT->parentState, EH_ReturnUDT->state, EH_ReturnUDT, cur);
                break;
            case OPINLINESTART:
                if (((SSR*)cur->u.ins.x20.operand)->flags & 0x800)
                    inlineDepth++;
                break;
            case OPINLINEEND:
                if (((SSR*)cur->u.ins.x20.operand)->flags & 0x800)
                    inlineDepth--;
                break;
            }
            cur = nextT;
        } while (nextT != end);
        if (sawSetState) {
            for (p = T_NEXT(EH_FIRST(f)); p != end;) {
                TUPLE* nx = T_NEXT(p);
                if (T_OP(p) == OPSETSTATE) {
                    SSR_LABEL* lab = (SSR_LABEL*)T_SSR(T_SRC(p));
                    EhgUpdateEhState(((EHINFO*)T_AUX(p)->f04)->state, LBL_STATE(lab), 0, p);
                    UNLINK_FREE(p);
                }
                p = nx;
            }
        }
    }
    for (e = EH_Root; e; e = e->rootNext)
        if ((e->kindFlags & 0xff) != 6 && (e->kindFlags & 0xff) != 7 && e->funclet)
            e->funclet->flags &= ~0x20000u;
    f->flags2 |= (hoist & 1) << 16;
    if (needMove) {
        for (p = T_NEXT(EH_FIRST(f)); p; p = T_NEXT(p)) {
            TUPLE* d;
            if (!T_ISINSTR(p))
                continue;
            if (T_DST(p) && (TKBIT(T_DST(p)) & 6) && T_SYM(T_DST(p))->def)
                continue;
            if (T_OP(p) == OPRET) {
                if (!(TKBIT(T_SRC(p)) & 6) || !(d = T_SYM(T_SRC(p))->def))
                    continue;
            } else {
                d = p;
                if (T_OP(p) == OPBRANCH)
                    d = T_SYM(T_NEXT(T_SRC(p)))->def;
            }
            SduMoveExpr(d);
        }
    }
    if ((f->flags & 0x8000000) || ((f->flags & 0x100000) && Wvm_flag))
        ComEhPostprocess(f);
}

// 0x10c6b7b0 regs: t eax. Moves OPARG sources defined by an OPARGPLACE onto the placed argument; `first` is the
// caller's cursor, kept valid when the argplace is deleted
TUPLE* __fastcall EhLowerArgplaceArgs(TUPLE* t, TUPLE* first)
{
    TUPLE* l;
    TUPLE* use;

    for (l = T_SRC(t); l; l = T_NEXT(l)) {
        TUPLE* d;
        if ((TKBIT(l) & 6) && (d = T_SYM(l)->def) != 0 && (T_OP(d) == OPARG || T_OP(d) == OPMBARG)) {
            TUPLE* s = T_SRC(d);
            if ((TKBIT(s) & 6) && T_SYM(s)->kind == SK_TMP && T_SYM(s)->def == 0 && (T_SYM(s)->fl7 & 4)) {
                TUPLE* ap = TupFindDefSym(d, T_SYM(s), &use);
                if (T_OP(ap) == OPARGPLACE) {
                    if (ap == first)
                        first = T_PREV(first);
                    EhRemoveArgplace(d, ap);
                }
            }
        }
    }
    return first;
}

// 0x10c6b850 regs: d esi (the OPARG), ap edi (the OPARGPLACE). The argument takes the placeholder's source and
// its slot in the stream
void __fastcall EhRemoveArgplace(TUPLE* d, TUPLE* ap)
{
    TUPLE* src = T_SRC(ap);

    TupUnlinkSrc(ap, src);
    TupReplaceSrc(d, T_SRC(d), src);
    TupUnlink(d);
    TupInsertAfter(ap, d);
    UNLINK_FREE(ap);
}

// 0x10c6b8c0 regs: f eax
void __fastcall EhInitEhCodegen(FUNC* f)
{
    SSR* s;
    size_t n;
    char* name;

    if (!(f->flags & 0x8000000) || !FWvmManagedNative || Wvm_flag)
        EhgStartupEhCodegen(f);
    else
        COMEH_rec = (void*)MDCanonLocal(4, 0, "__COMEH_rec");
    reinit_ehinfo();
    if (EH_ReturnUDT)
        ehstate_push(EH_ReturnUDT);
    s = newnametab(Symtab, 6, 0x24, 7, 0, 4, 0x80, 0);
    GEH_funcinfo = (int)s;
    n = strlen(Function->entry->name) + 0xe;
    name = (char*)getmem(4, n);
    sprintf_s(name, n, "__ehfuncinfo$%s", Function->entry->name);
    s->name = name;
    {
        /* inlined EhSetAlign(s, 2) with the counted-loop lever */
        unsigned lg = 2;
        int cnt = 0;
        while (lg) { cnt++; lg >>= 1; }
        s->attr = (s->attr & ~0x1e000000u) | ((u32)cnt << 25);
        if (s->sym)
            SymChangeAlignment(s->sym->base, cnt + 1);
    }
}

// 0x10c6b9d0 regs: f eax
void __fastcall EhRemoveExitGotos(FUNC* f)
{
    TUPLE* end = EH_END(f);
    TUPLE* p = T_NEXT(EH_FIRST(f));

    while (p != end) {
        TUPLE* nx = T_NEXT(p);
        if (T_OP(p) == OPEXITGOTO) {
            p->u.ins.prev->u.h.next = p->u.h.next;
            p->u.h.next->u.ins.prev = p->u.ins.prev;
            TupFree(p);
        }
        p = nx;
    }
}

// 0x10c6ba20 regs: t ebx; mode 1 = state numbering, 0 = sync. Returns 1 when the push is a funclet user
int __fastcall NumOPPUSHSTATE(TUPLE* t, int unused, int mode)
{
    EHINFO* e = (EHINFO*)T_AUX(t)->f04;
    int notFunclet = (e->kindFlags & 0xff) != 4;
    TUPLE* src;
    TUPLE* mv;

    if (notFunclet)
        ehstate_push(e);
    if (mode == 0) {
        if (notFunclet) {
            e->f30 = e->f2c;
            return 0;
        }
        return !notFunclet;
    }
    if (notFunclet || EH_Stack == e)
        EhgUpdateEhState(e->parentState, e->state, e, t);
    src = T_SRC(t);
    if (T_DST(t) == 0) {
        if (src && (TKBIT(src) & 6) && T_SYM(src)->def)
            SduRemoveNoEffectDef(src);
    } else {
        TY ty = t->u.h.type;
        TUPLE* d = T_DST(t);
        if ((TKBIT(src) & 6) && T_SYM(src)->def)
            SduHoistTuple(t);
        if ((ty >> 12) == 6 || (ty >> 12) == 7)
            mv = TupMakeMbUnary(OPMBASSIGN, ty, d, src, TupMakeIntConst(ty >> 12, ty & 0xfff), TupInsertAfter, t);
        else
            mv = TupMakeUnary(OPASSIGN, ty, d, src, TupInsertAfter, t);
        d = T_DST(t);
        if ((TKBIT(d) & 6) && T_SYM(d)->def) {
            if (T_SYM(d)->base->equivNext == 0) {
                T_SYM(d)->def = mv;
                TupRemoveDst(t, d);
                goto tail;
            }
            SymSetSyDef(T_SYM(d), mv);
        }
        TupRemoveDst(t, d);
    }
tail:
    if (e->funclet && EhGenFunclet(t)) {
        TupRemoveSrc(t, T_SRC(t));
        t->u.h.type = 0x1004;
        return !notFunclet;
    }
    if (e->funclet) {
        FUNC_USERS(e->funclet)--;
        T_AUX(t)->f04 = 0;
    }
    UNLINK_FREE(t);
    return !notFunclet;
}

// 0x10c6bc00 regs: f eax. Runs the simple register assigner on a funclet (no colouring), forcing ebp as a local
// register when the function needs it
void __fastcall EhgColor(FUNC* f)
{
    NoColoring = 1;
    preRegAssignEBPUsed = CalleeUsedEbp;
    if (MdmMustUseEbpForLocalReg(f))
        CalleeUsedEbp = 1;
    RegSimpleAssignBody(f);
    if (MdmMustUseEbpForLocalReg(f))
        CalleeUsedEbp = preRegAssignEBPUsed;
}

// 0x10c6bc50 regs: t eax. Compiles the funclet of an OPCATCH / OPPUSHSTATE through the back end once; returns 0 if
// it was already compiled
int __fastcall EhGenFunclet(TUPLE* t)
{
    FUNC* fn;
    int vol;

    if (T_OP(t) == OPCATCH) {
        EHCATCH* c = (EHCATCH*)T_AUX(t)->f00;
        TUPLE* p;
        u32 off;
        fn = c->funclet;
        LinSetLinenum(0xfeefee);
        if ((unsigned)LineNumber < (unsigned)(fn->baseLine + 0x10000))
            off = (u16)(LineNumber - Function->baseLine);
        else
            off = 0xffff;
        LineOffset = off;
        for (p = ((BLOCK*)fn->fg->g.first)->first; p; p = T_NEXT(p))
            T_LINE(p) = (u16)off;
    } else {
        EHINFO* e = (EHINFO*)T_AUX(t)->f04;
        LineNumber = 0;
        LineOffset = 0;
        if (e->funclet->flags & 0x20000)
            return 0;
        e->funclet->flags |= 0x20000;
        fn = e->funclet;
    }
    if (!NoCodeGenPass)
        MscRemoveDeadArguments(fn);
    vol = VolatileOpsConverted;
    MscConvertVolatileOps(fn);
    VolatileOpsConverted = 1;
    if (!Wvm_flag) {
        if (!NoCodeGenPass) {
            AddrModes(fn);
            Lower(fn);
            EhgColor(fn);
            if (Module->flags44c & 0x8000000)
                X87MapGFxToSTx(fn);
            FgDoLateFlowOpts(fn, 0);
            LoFinalLower(fn);
        }
    } else {
        WvmFuncInit(fn);
        WvmCanon(fn);
        WvmTypeTmps(fn);
        WvmLower(fn);
        if (!NoCodeGenPass)
            WvmCalculateStackLevels(fn);
    }
    VolatileOpsConverted = vol;
    return 1;
}

// 0x10c6bdb0 regs: t stack. Numbers (numbering = 1) or syncs (sync = 1) the states a destructor action unwinds
int __fastcall NumOPDTORACTION(TUPLE* t, int numbering, int sync)
{
    EHAUX* a = T_AUX(t);
    u32 flags = a->flags08;
    u32 kind = flags & 7;                  // hoisted: the original keeps this in a stack slot
    EHNODE* nodes = (EHNODE*)a->f0c;        // local_14: the OPNEWSTATE tuples of the group
    EHLIST* lst;                            // local_28
    TUPLE* end = 0;                         // local_20
    EHINFO* top;                            // puVar8
    EHINFO* st = 0;                         // local_c
    int onTop = 1;                          // bVar3
    u32 sawNum = 0, sawUnnum = 0;           // local_18, local_1c
    TUPLE* p;

    lst = analyze_dtorlist((EHLIST*)a->f04, (int)a->f00);
    if (!numbering)
        a->f04 = lst;
    else {
        for (p = t; p; p = T_NEXT(p))
            if (T_OP(p) == OPDTOREND && T_AUX(p)->f00 == t) {
                end = p;
                break;
            }
        UNLINK_FREE(t);
    }
    if (lst == 0) {
        if (numbering)
            T_AUX(end)->f04 = EH_Stack;
        return -1;
    }
    top = EH_Stack;
    do {
        EHINFO* key;
        for (;;) {
            for (;;) {
                st = onTop ? top : st->outer;
                if (!st)
                    ICE(0xefa);
                if ((st->kindFlags & 0xff) != 6)
                    break;
                onTop = 0;
            }
            key = st->orig ? st->orig : st;
            if ((EHINFO*)lst->data == key)
                break;
            if (kind != (st->kindFlags & 0xff)) {
                // the state on the stack is not the one the list names: pop down to it and, when numbering,
                // push copies back so the destructor runs in the right state
                EHINFO* s0 = top;
                EHLIST* popped = 0;
                u32 before = s0->state;
                top = top->outer;
                do {
                    EHINFO* nx = top->outer;
                    EH_Stack = nx;
                    if (!numbering) {
                        top->f30--;
                        if (!sync) {
                            if (T_OP(t) == OPPOPSTATE && top->f2c < 2 && (top->kindFlags & 0x800))
                                top->kindFlags &= ~0x400u;
                            if (!(top->kindFlags & 0x400))
                                sawUnnum = 1;
                            else
                                sawNum = 1;
                        } else
                            EhSyncCleanDtor(t, top, lst);
                    } else
                        top->f2c--;
                    lst = lst->next;
                    popped = (EHLIST*)EhListAppend(popped, top);
                    top = EH_Stack;
                } while (lst);
                if (numbering) {
                    EHINFO* copy = (EHINFO*)new_copy_ehinfo(s0);
                    TUPLE* push = TupMakeExcept(OPPUSHSTATE, 0x1004);
                    EHLIST* r;
                    EHLIST* prevR = 0;
                    TUPLE* x;
                    TUPLE* prevX;
                    TUPLE* res;
                    int n = 0;
                    T_LINE(push) = (u16)LineOffset;
                    push->u.eh.aux = getmem(0, 0x18);
                    T_AUX(push)->f04 = copy;
                    TupInsertAfter(T_PREV(nodes->data), push);
                    ehstate_push(copy);
                    for (r = popped; r;) {                  // reverse the popped list
                        EHLIST* nx = r->next;
                        r->next = prevR;
                        prevR = r;
                        r = nx;
                    }
                    for (r = prevR; r->next;) {
                        EHINFO* c2;
                        TUPLE* pp;
                        r = r->next;
                        c2 = (EHINFO*)new_copy_ehinfo(r->data);
                        pp = TupMakeExcept(OPPUSHSTATE, 0x1004);
                        T_LINE(pp) = (u16)LineOffset;
                        pp->u.eh.aux = getmem(0, 0x18);
                        T_AUX(pp)->f04 = c2;
                        TupInsertAfter(T_PREV(nodes->data), pp);
                        ehstate_push(c2);
                        n++;
                    }
                    x = nodes->data;
                    prevX = T_PREV(x);
                    UNLINK_FREE(x);
                    nodes = nodes->next;
                    res = EhgUpdateEhState(before, EH_Stack->state, EH_Stack, prevX);
                    T_AUX(res)->f00 = (void*)1;
                    T_AUX(res)->f0c = EH_Stack;
                    top = EH_Stack;
                    for (; n != 0; n--) {
                        EHINFO* e2 = top;
                        x = nodes->data;
                        prevX = T_PREV(x);
                        EH_Stack = e2->outer;
                        UNLINK_FREE(x);
                        nodes = nodes->next;
                        res = EhgUpdateEhState(e2->state, e2->parentState, e2, prevX);
                        T_AUX(res)->f00 = (void*)1;
                        T_AUX(res)->f0c = e2->outer;
                        top = EH_Stack;
                    }
                    EH_Stack = top;
                    T_AUX(end)->f04 = top;
                    return -1;
                }
                ehstate_push(top);
                return sawUnnum * 2 | sawNum;
            }
            onTop = 0;
        }
        {                                                   // the state matches the head of the list
            int cnt = (numbering ? st->f2c : st->f30) - 1;
            if (cnt == 0) {
                if (onTop) {
                    top = top->outer;
                    EH_Stack = top;
                } else {
                    top = st->outer;
                    onTop = 1;
                    EH_Stack = top;
                }
            } else
                onTop = 0;
            if (!numbering) {
                st->f30 = cnt;
                if (!sync) {
                    if (T_OP(t) == OPPOPSTATE && st->f2c < 2 && (st->kindFlags & 0x800))
                        st->kindFlags &= ~0x400u;
                    if (!(st->kindFlags & 0x400))
                        sawUnnum = 1;
                    else
                        sawNum = 1;
                } else {
                    EhSyncCleanDtor(t, st, lst);
                    top = EH_Stack;
                }
            } else {
                TUPLE* x = nodes->data;
                TUPLE* prevX = T_PREV(x);
                TUPLE* res;
                st->f2c = cnt;
                UNLINK_FREE(x);
                nodes = nodes->next;
                res = EhgUpdateEhState(st->state, st->parentState, st, prevX);
                top = EH_Stack;
                T_AUX(res)->f00 = (void*)1;
                T_AUX(res)->f0c = st->outer;
            }
            lst = lst->next;
        }
    } while (lst);
    if (numbering) {
        T_AUX(end)->f04 = top;
        return -1;
    }
    return sawUnnum * 2 | sawNum;
}

// 0x10c6c360 regs: t esi. sync: ecx, numbering: edx
int __fastcall NumOPPOPSTATE(TUPLE* t, int sync, int numbering)
{
    EHLIST* l;
    EHINFO* e;

    if ((T_AUX(t)->flags08 & 7) == 2)
        return pop_mbargs(t, sync, numbering);
    T_OP(t) = OPILLEGAL;
    if (T_DST(t)) {
        TUPLE* use;
        TUPLE* u = TupFindUseSym(t, T_SYM(T_DST(t)), &use);
        TupRemoveSrc(u, use);
        TupRemoveDst(t, T_DST(t));
    }
    T_OP(t) = OPILLEGAL;
    l = analyze_dtorlist((EHLIST*)T_AUX(t)->f04, (int)T_AUX(t)->f00);
    if (l == 0) {
        UNLINK_FREE(t);
        return -1;
    }
    do {
        e = EH_Stack;
        l = l->next;
        EH_Stack = e->outer;
    } while (l);
    if (!(T_AUX(t)->flags08 & 0x80))
        EhgUpdateEhState(e->state, e->parentState, e, t);
    UNLINK_FREE(t);
    return -1;
}

// 0x10c6c440 regs: t esi
void __fastcall NumOPCATCH(TUPLE* t)
{
    if ((EHCATCH*)T_AUX(t)->f00 == ((EHTRY*)T_AUX(t)->f0c)->catches) {
        EHINFO* ne;
        EH_Stack = EH_Stack->outer;
        ((EHTRY*)T_AUX(t)->f0c)->tryHigh = EH_StateCount - 1;
        ne = (EHINFO*)getmem(0, 0x44);
        ne->kindFlags = (ne->kindFlags & ~0xffu) | 6;
        ne->kindFlags &= ~0x300u;
        ne->rootNext = EH_Root;
        EH_Root = ne;
        ehstate_push(ne);
    }
    T_AUX(t)->f04 = EH_Stack;
    if (((EHCATCH*)T_AUX(t)->f00)->f14) {
        SYM* v = SymMakeUserVar(((EHCATCH*)T_AUX(t)->f00)->f14);
        SYM* m = v->base;
        if (m->equivNext == 0)
            v->fl5 |= 2;
        else
            for (; m; m = m->equivNext)
                m->fl5 |= 2;
        v->fl6 |= 4;
    }
    if (((EHCATCH*)T_AUX(t)->f00)->f24 != 0)
        EhGenFunclet(t);
}

// 0x10c6c500 regs: t ecx
void __fastcall NumOPEHENDTRY(TUPLE* t, FUNC* f)
{
    EHTRY* try_ = (EHTRY*)T_AUX(t)->f0c;
    TUPLE* p;

    EH_Stack = EH_Stack->outer;
    if (f->flags & 0x8000000) {
        try_->catchHigh = EH_StateCount - (try_->finally != 0) - 1;
        return;
    }
    try_->catchHigh = EH_StateCount - 1;
    for (p = T_NEXT(t); p; p = T_NEXT(p)) {
        if (T_ISINSTR(p)) {
            if (T_LINE(p) != 0)
                SET_LINE(f, T_LINE(p));
            break;
        }
    }
    EhgUpdateEhState(-2, try_->outer->state, 0, t);
}

// 0x10c6c5c0 regs: t edi. Drops the funclet user count of an OPPUSHSTATE that is being deleted, and when every
// state is numbered turns the EH-funclet function flag off
void __fastcall EhFreeOPPUSHSTATE(TUPLE* t)
{
    u32 allNumbered = 1;
    EHINFO* e = (EHINFO*)T_AUX(t)->f04;
    EHINFO* r;

    if (FWvmInLoTerm == 0 && e != 0 && e->funclet != 0) {
        if (--FUNC_USERS(e->funclet) == 0)
            TupFreeList(*(TUPLE**)(**(char***)((char*)e->funclet + 8) + 0x1c));   // its first block's tuples
        for (r = EH_Root; r; r = r->rootNext) {
            if ((r->kindFlags & 0xff) == 6 || (r->kindFlags & 0xff) == 7 || r != e)
                allNumbered &= (r->kindFlags >> 10) & 1;
            else
                r->kindFlags |= 0x400;
        }
        if (EH_Root != 0 && allNumbered == 0)
            return;
        Function->flags &= ~0x40000u;
        if (!(Function->flags & 0x100000)) {
            CanonLocal = 0;
            CanonLocalManual = 0;
        }
    }
}

// 0x10c6c670 regs: label ecx. A catch/finally label is gone: marks the owning try's state numbered and removes its
// scope-exit; when no state is left unnumbered the whole EH flag of the function is cleared
struct EhFreeLabelArg { SSR_LABEL* p; };
void __fastcall EhFreeLabel(struct EhFreeLabelArg arg)
{
    SSR_LABEL* label = arg.p;
    u32 allNumbered = 1;
    EHINFO* r;

    if (FWvmInLoTerm)
        return;
    for (r = EH_Root; r; r = r->rootNext) {
        EHTRY* tr;
        EHCATCH* c;
        if ((r->kindFlags & 0xff) != 6 || (tr = (EHTRY*)r->list) == 0)
            continue;
        for (c = tr->catches; c; c = c->next)
            if (c->label == label)
                break;
        if (c) {
            if (!(r->kindFlags & 0x400)) {
                r->kindFlags |= 0x400;
                if (tr->tuple) {
                    if (Wvm_flag || FWvmManagedNative)
                        ComEHCleanupDeadTuples(tr);
                    TupRemove(tr->tuple);
                }
            }
            continue;
        }
        if (tr->finally == 0 || tr->finally->label != label)
            allNumbered &= (r->kindFlags >> 10) & 1;
        else if (!(r->kindFlags & 0x400)) {
            TUPLE* pe = tr->tuple;
            r->kindFlags |= 0x400;
            if (Wvm_flag || FWvmManagedNative)
                ComEHCleanupDeadTuples(tr);
            if (pe)
                TupRemove(pe);
        }
    }
    if (EH_Root != 0 && allNumbered == 0)
        return;
    Function->flags &= ~0x100000u;
    if (GEH_opt != 0) {
        GEH_opt = 0;
        if (CanonLocal != 0) {
            int* g;
            CanonLocal->size = 0xc;
            ((int*)GEH_rec)[8] = 0xc;          // GEH_rec is a SYM (modules.h types it GEHREC*)
            for (g = (int*)GEH_rec; g; g = (int*)g[3])
                if (g[9] != 0)
                    g[9] -= 4;
        }
    }
    Function->flags &= ~0x8000000u;
    if (!(Function->flags & 0x40000)) {
        CanonLocal = 0;
        CanonLocalManual = 0;
    }
}

// 0x10c6c7f0 regs: t eax. An OPEHTRY is gone: unlinks its try record from the list and frees its labels
void __fastcall EhFreeOPEHTRY(TUPLE* t)
{
    EHTRY* tr = (EHTRY*)T_AUX(t)->f0c;
    EHINFO* st = tr->state;
    EHTRY* p;

    if (FWvmInLoTerm)
        return;
    EH_TryCount--;
    tr->tuple = 0;
    if (tr == EH_TryList)
        EH_TryList = tr->next;
    else {
        for (p = EH_TryList; p->next != tr && p->next; p = p->next)
            ;
        p->next = p->next->next;
    }
    if (!(st->kindFlags & 0x400)) {
        struct EhFreeLabelArg a;
        a.p = tr->finally == 0 ? tr->label : tr->finally->label;
        EhFreeLabel(a);
    }
}

// 0x10c6c860 regs: try ecx. Deletes the tuples a dead managed try leaves behind: the scope exit tuple, the first
// real instruction after it, and the same pair for each catch (or the finally)
void __fastcall ComEHCleanupDeadTuples(EHTRY* tr)
{
    TUPLE* se = tr->scopeExit;
    TUPLE* q;
    EHCATCH* c;

    for (q = T_PREV(se); q && (!T_ISINSTR(q) || T_OP(q) == OPONERROR) && T_KIND(q) != 0x1b; q = T_PREV(q))
        ;
    TupFreeList(se);
    se->u.eh.aux = 0;
    TupRemove(se);
    TupRemove(q);
    if (tr->finally != 0) {
        TUPLE* fl = LBL_TUPLE(tr->finally->label);
        TUPLE* pv = ExceptPrevInstrOrLab(fl);
        TupFreeList(fl);
        fl->u.eh.aux = 0;
        TupRemove(fl);
        TupRemove(pv);
        return;
    }
    for (c = tr->catches; c; c = c->next) {
        TUPLE* x = c->scopeExit;
        TUPLE* y = T_PREV(x);
        if (y)
            while (!T_ISINSTR(y) || T_OP(y) == OPONERROR) {
                if (T_KIND(y) == 0x1b || (y = T_PREV(y)) == 0)
                    break;
            }
        TupFreeList(x);
        x->u.eh.aux = 0;
        TupRemove(x);
        TupRemove(y);
    }
}

// 0x10c6c940 regs: list ecx, count edx. Filters the destructor-state list down to the entries that are really on
// EH_Stack (matched by original record, innermost first) and returns the head of the filtered, re-linked list
EHLIST* __fastcall analyze_dtorlist(EHLIST* list, int count)
{
    EHINFO* top = EH_Stack;
    EHLIST* head = list;
    EHLIST* n;
    EHINFO* s;

    // pass 1: drop the entries whose state is not on the stack at all
    for (n = list; n; n = n->next) {
        int found = 0;
        for (s = top; s; s = s->outer)
            if ((EHINFO*)n->data == (s->orig ? s->orig : s)) {
                found = 1;
                break;
            }
        if (!found) {
            if (n->prev)
                n->prev->next = n->next;
            else
                head = n->next;
            if (n->next)
                n->next->prev = n->prev;
            else if (head)
                head->last = n->prev;
            count--;
        }
    }
    // pass 2: re-order the survivors by stack order, innermost state first
    if (head) {
        EHLIST* out = 0;
        EHLIST* tail = 0;
        for (s = top; s && count; s = s->outer) {
            for (n = head; n; n = n->next) {
                if ((EHINFO*)n->data == (s->orig ? s->orig : s)) {
                    if (n->prev)
                        n->prev->next = n->next;
                    else
                        head = n->next;
                    if (n->next)
                        n->next->prev = n->prev;
                    else if (head)
                        head->last = n->prev;
                    if (out) {
                        tail->next = n;
                        n->prev = tail;
                    } else
                        out = n;
                    out->last = n;
                    tail = n;
                    count--;
                    break;
                }
            }
        }
        tail->next = 0;
        out->prev = 0;
        return out;
    }
    return 0;
}

// 0x10c6ca70 regs: t esi, sync ecx, numbering edx. OPPOPSTATE of a multi-state (managed-array) group: pops
// `count` states off EH_Stack; numbering rebuilds them as pushes with fresh states
int __fastcall pop_mbargs(TUPLE* t, int sync, int numbering)
{
    EHNODE* held = 0;               // local_20/iVar13: popped kind-3 records, to push again afterwards
    EHNODE* heldTail = 0;
    u32 sawNum = 0, sawUnnum = 0;
    int cnt = *(int*)T_AUX(t)->f00;
    EHINFO* savedTop = EH_Stack;
    EHINFO* cur = EH_Stack;
    EHINFO* e;

    do {
        EHINFO* nx = cur->outer;
        e = cur;
        EH_Stack = nx;
        while ((e->kindFlags & 0xff) == 3) {            // kind 3 records are held back
            EHNODE* nd = (EHNODE*)getmem(0, 0x10);
            nd->data = (TUPLE*)e;
            if (held == 0)
                held = heldTail = nd;
            else {
                heldTail->next = nd;
                heldTail = nd;
            }
            nx = EH_Stack->outer;
            e = EH_Stack;
            EH_Stack = nx;
        }
        cur = nx;
        if (!numbering) {
            if (!sync) {
                if (T_OP(t) == OPPOPSTATE && e->f2c < 2 && (e->kindFlags & 0x800))
                    e->kindFlags &= ~0x400u;
                if (!(e->kindFlags & 0x400))
                    sawUnnum = 1;
                else
                    sawNum = 1;
            } else {
                EhSyncCleanDtor(t, (EHINFO*)T_AUX(t)->f04, (EHLIST*)e);
                cur = EH_Stack;
            }
        } else if (Globopt_flag && !FWvmSafe && !(Function->flags & 8)) {
            TUPLE* pop = TupMakeExcept(OPPOPSTATE, 0x1004);
            T_LINE(pop) = (u16)LineOffset;
            TupInsertBefore(t, pop);
            pop->u.eh.aux = getmem(0, 0x18);
            T_AUX(pop)->f04 = e;
            cur = EH_Stack;
        }
    } while (--cnt > 0);
    if (numbering) {
        int st;
        if (held == 0)
            st = e->parentState;
        else {
            TUPLE* where = t;
            EHNODE* h;
            EHINFO* c2 = 0;
            for (h = held; h; h = h->next) {
                c2 = (EHINFO*)new_copy_ehinfo(h->data);
                {
                    TUPLE* ps = TupMakeExcept(OPPUSHSTATE, 0x1004);
                    T_LINE(ps) = (u16)LineOffset;
                    ps->u.eh.aux = getmem(0, 0x18);
                    T_AUX(ps)->f04 = c2;
                    TupInsertAfter(where, ps);
                    where = ps;
                }
                ehstate_push(c2);
            }
            st = c2->state;
        }
        {
            TUPLE* up = EhgUpdateEhState(savedTop->state, 0, (void*)st, t);
            if (T_DST(t)) {
                T_AUX(t)->f04 = T_AUX(up)->f04;
                T_AUX(t)->f08 = T_AUX(up)->f08;
                if (up->u.h.type != (TY)0x8000) {
                    TupChangeLeafType(T_DST(t), up->u.h.type);
                    t->u.h.type = up->u.h.type;
                }
                if (T_SRC(up)) {
                    TupUnlinkSrc(up, T_SRC(up));
                    TupAppendSrc(t, T_SRC(up));
                }
                UNLINK_FREE(up);
                return sawUnnum * 2 | sawNum;
            }
        }
        UNLINK_FREE(t);
        return sawUnnum * 2 | sawNum;
    }
    if (held) {
        EHNODE* h;
        for (h = held->next; h; h = h->next) {          // push the held records back
            EH_Stack = (EHINFO*)h->data;
            EH_Stack->state = EH_StateCount;
            EH_Stack->parentState = cur ? cur->state : -1;
            EH_Stack->hashNext = EHInfo_Hash[EH_StateCount & 31];
            EHInfo_Hash[EH_StateCount & 31] = EH_Stack;
            EH_Stack->outer = cur;
            cur = EH_Stack;
            EH_StateCount++;
        }
    }
    return sawUnnum * 2 | sawNum;
}

// 0x10c6ce60 regs: f eax
void __fastcall EhFuncletStackAlloc(FUNC* f)
{
    BLOCK* b = (BLOCK*)f->fg->g.first;
    TUPLE* p;

    for (p = b->first; p; p = T_NEXT(p))
        if (T_OP(p) == OPPUSHSTATE) {
            EHINFO* e = (EHINFO*)T_AUX(p)->f04;
            if (e->funclet)
                StkAllocateLocals(e->funclet, Globopt_flag != 0 && FWvmSafe == 0);
        }
}

// 0x10c6cec0 regs: f stack. Gives each catch object (the exception variable) its frame slot
void __fastcall EhCatchObjectAlloc(FUNC* f)
{
    EHTRY* tr = EH_TryList;

    while (tr && (tr->state->kindFlags & 0x400))
        tr = tr->next;
    while (tr) {
        EHCATCH* c;
        for (c = tr->catches; c; c = c->next) {
            SSR* v = c->f14;
            if (v && !(v->flags & 0x800)) {
                int off = allotemp(v->size, 1 << ((v->attr >> 25) & 0xf));
                if (*(int*)((char*)f + 0x4c) != 0 && *(int*)((char*)Function + 0x4c) != 0) {
                    int fb = *(int*)((char*)Function + 0x4c);
                    if (CanonLocal && off < 1 && CanonLocal->offset - AlignPad <= fb + off)
                        fb = CanonLocal->size + fb + AlignPad;
                    off = fb + off;
                }
                v->flags |= 0x800;
                v->offset = off;
            }
        }
        tr = tr->next;
        while (tr && (tr->state->kindFlags & 0x400))
            tr = tr->next;
    }
}

// 0x10c6cfd0 regs: sym ecx, symtab edx. A fresh funclet FUNC with an empty two-tuple stream
FUNC* __fastcall EhMakeFunclet(SYMBOL* sym, SYMTAB* symtab)
{
    FUNC* f = (FUNC*)getmem(0, 0xc4);
    TUPLE* a;
    TUPLE* b;

    f->flags |= 0x14000;
    f->entry = (SYM*)sym;
    f->symtab = (SSR**)symtab;
    a = TupAlloc(0);
    T_OP(a) = 0x2f3;
    T_LINE(a) = 0;
    b = TupAlloc(0);
    T_OP(b) = 0x2f3;
    T_LINE(b) = 0;
    TupInsertAfter(a, b);
    FgBuildNullFlowGraph(f, a, b, 0);
    return f;
}

// 0x10c6d060 regs: f stack. Splices the compiled funclets into the main stream after the function's exit and
// removes the EH pseudo-tuples
void __fastcall EhMainstreamFunclet(FUNC* f)
{
    if (f->flags & 0x140000) {
        TUPLE* endT = (TUPLE*)((BLOCK*)f->fg->g.last)->end;
        TUPLE* exitT;
        TUPLE* p;
        for (exitT = T_PREV(endT); exitT && T_KIND(exitT) != 0x19; exitT = T_PREV(exitT))
            ;
        for (p = ((BLOCK*)f->fg->g.first)->first->u.h.next; p != endT;) {
            TUPLE* nx = T_NEXT(p);
            switch (T_OP(p)) {
            case OPPUSHSTATE: {
                EHINFO* e = (EHINFO*)T_AUX(p)->f04;
                FUNC* fn = e->funclet;
                if (fn && !(fn->flags & 0x20000)) {
                    if ((f->f52[0] & 1) && f->paramFrameReg != (SYM*)RegSymEsp)
                        EhgAddEHAlignCodeFunclet(fn);
                    EhgSetFuncletStackLevels(fn, f);
                    TupInsertListAfter(T_PREV(exitT), ((BLOCK*)fn->fg->g.first)->first);
                    ((EHINFO*)T_AUX(p)->f04)->funclet->flags |= 0x20000;
                }
                ((EHINFO*)T_AUX(p)->f04)->funclet = 0;
                TupUnlink(p);
                TupFree(p);
                if (PogoFlag == 2)
                    PogoHaveCounts = 0;
                break;
            }
            case OPEHTRY:
                T_OP(p) = OPILLEGAL;
                // fall through
            case OPONERROR:
            case OPCATCH:
                TupUnlink(p);
                TupFree(p);
                break;
            }
            p = nx;
        }
    }
    EhEmitFuncinfo(f);
}

// 0x10c6d1f0 regs: f stack. Emits the read-only EH tables (the _s_FuncInfo, unwind map, try-block map, catch and
// ES-type tables, ip-to-state map) as init chains on the __ehfuncinfo$ symbol. CONDENSED first draft: the table
// symbols and the FuncInfo header are made as in the original; the per-state and per-try entry lists are
// approximated (see ehexcept.md)
static SSR* EhNamedTable(const char* fmt, FUNC* f, int size, int a, int b)
{
    SSR* s = newnametab(Symtab, 6, size, 7, 0, 4, 0x80, 0);
    size_t n = strlen(f->entry->name) + a;
    char* nm = (char*)getmem(4, n);
    sprintf_s(nm, n, fmt, f->entry->name);
    s->name = nm;
    EhSetAlign(s, 2);
    return s;
}

// init-chain items (init.obj 0x1e-byte nodes, c2.h "init"): head {kind 0, +0x10 = target symbol key}, then a
// chain through +4 of items {kind 1 constant: +8 type, +0xc u16 size 4, +0xe/+0x12 value lo/hi, +0x1a repeat count}
// or {kind 2 symbol ref: +8 = symbol key, +0x10 u8 = 4}. The original open-codes the node free list at each use.
#define DI_AT(n, off, T) (*(T*)((char*)(n) + (off)))
#define SSRKEY(s) (*(u32*)((char*)(s) + 0x28))

static void DiBegin(DILIST* d, SSR* target)
{
    INITNODE* h = new_init(0);
    DI_AT(h, 0, u32) = 0;
    DI_AT(h, 0x10, u32) = SSRKEY(target);
    d->head = h;
    d->slot = (INITNODE**)((char*)h + 4);
}
static void DiPutConst(DILIST* d, int type, int v, int repeat)
{
    INITNODE* n = new_init(1);
    DI_AT(n, 0, u32) = 1;
    DI_AT(n, 0x1a, u32) = repeat;
    DI_AT(n, 0xc, u16) = 4;
    DI_AT(n, 8, u32) = type;
    DI_AT(n, 0xe, int) = v;
    DI_AT(n, 0x12, int) = v >> 31;
    *d->slot = n;
    d->slot = (INITNODE**)((char*)n + 4);
}
static void DiPutSym(DILIST* d, SSR* s)
{
    INITNODE* n = new_init(2);
    DI_AT(n, 0, u32) = 2;
    DI_AT(n, 0xc, u32) = 0;
    DI_AT(n, 0x10, u8) = 4;
    DI_AT(n, 8, u32) = SSRKEY(s);
    *d->slot = n;
    d->slot = (INITNODE**)((char*)n + 4);
}
static void DiPutSymOrZero(DILIST* d, SSR* s, int type, int repeat)
{
    if (s)
        DiPutSym(d, s);
    else
        DiPutConst(d, type, 0, repeat);
}
static void DiEmit(DILIST* d, SSR* target)
{
    put_init((INITIL*)d->head);
}

void __fastcall EhEmitFuncinfo(FUNC* f)
{
    int nStates = EH_StateCount;
    SSR* unwind = 0;
    SSR* tryTab = 0;
    SSR* esTab = 0;
    int* esList = 0;
    int nTry = 0;
    DILIST d;
    EHTRY* tr;
    EHINFO* e;
    int i;

    if (nStates > 0)
        unwind = EhNamedTable("__unwindtable$%s", f, nStates * 8, 0xf, 0);
    if (Function->flags & 0x100000) {
        nTry = EH_TryCount;
        tryTab = EhNamedTable("__tryblocktable$%s", f, EH_TryCount * 0x14, 0x11, 0);
    }
    // _s_FuncInfo: magic, maxState, unwind map, try-block count + map (zero: one 2-word item), ip-to-state map
    // (EhgIpToStateMap), ES type list, flags
    DiBegin(&d, (SSR*)GEH_funcinfo);
    DiPutConst(&d, 2, 0x19930522, 1);
    if (f->flags & 0x400000) {
        esList = (int*)((void**)f)[0xd];
        esTab = EhNamedTable("__estypeinfo$%s", f, 8, 0xe, 0);
    }
    DiPutConst(&d, 2, nStates, 1);
    DiPutSymOrZero(&d, unwind, 2, 1);
    if (!nTry)
        DiPutConst(&d, 2, 0, 2);
    else {
        DiPutConst(&d, 2, nTry, 1);
        DiPutSym(&d, tryTab);
    }
    EhgIpToStateMap(0, 0);
    DiPutSymOrZero(&d, esTab, 2, 1);
    DiPutConst(&d, 2, (f->flags & 8) != 0, 1);
    DiEmit(&d, (SSR*)GEH_funcinfo);

    // unwind map: {toState, action funclet label} per state, in state order
    if (nStates) {
        DiBegin(&d, unwind);
        for (i = 0; i < nStates; i++) {
            SSR_LABEL* lbl;
            for (e = EHInfo_Hash[i & 31]; e && (int)e->state != i; e = e->hashNext)
                ;
            DiPutConst(&d, 1, e ? (int)e->parentState : -1, 1);
            if (!e || (e->kindFlags & 0xff) == 6 || !(lbl = e->funcletLabel) || (e->kindFlags & 0x400))
                DiPutConst(&d, 1, 0, 1);
            else {
                if (!DI_AT(lbl, 0xc, int))
                    DI_AT(lbl, 0xc, int) = DI_AT(f->entry, 0xc, int);
                DiPutSym(&d, (SSR*)lbl);
            }
        }
        DiEmit(&d, unwind);
        to_be_emitted_aux(unwind, 1);
    }
    if (nTry) {
        // try-block map: {tryLow, tryHigh, catchHigh, nCatches, catch table} per live try; each gets a
        // __catchsym$ table of {flags, type, object offset, handler label}
        int lg = log2(4);
        DiBegin(&d, tryTab);
        for (tr = EH_TryList; tr; tr = tr->next) {
            if (tr->state->kindFlags & 0x400)
                continue;
            tr->catchTable = newnametab(Symtab, 6, tr->ncatch << 4, 7, 0, 4, 0x80, 0);
            {
                size_t n = strlen(Function->entry->name) + 0x18;
                char* nm = (char*)getmem(4, n);
                sprintf_s(nm, n, "__catchsym$%s$%d", Function->entry->name, nextId++);
                tr->catchTable->name = nm;
            }
            EhSetAlign(tr->catchTable, lg);
            DiPutConst(&d, 1, tr->tryLow, 1);
            DiPutConst(&d, 1, tr->tryHigh, 1);
            DiPutConst(&d, 1, tr->catchHigh, 1);
            DiPutConst(&d, 2, tr->ncatch, 1);
            DiPutSym(&d, tr->catchTable);
        }
        DiEmit(&d, tryTab);
        for (tr = EH_TryList; tr; tr = tr->next) {
            EHCATCH* c;
            if (tr->state->kindFlags & 0x400)
                continue;
            DiBegin(&d, tr->catchTable);
            for (c = tr->catches; c; c = c->next) {
                DiPutConst(&d, 2, (int)c->f04, 1);
                DiPutSymOrZero(&d, c->type, 1, 1);
                if (c->f14)
                    DiPutConst(&d, 1, DI_AT(c->f14, 0x18, int), 1);
                else
                    DiPutConst(&d, 1, 0, 1);
                DiPutSym(&d, (SSR*)c->label);
            }
            DiEmit(&d, tr->catchTable);
            to_be_emitted_aux(tr->catchTable, 1);
        }
        to_be_emitted_aux(tryTab, 1);
    }
    if (esList) {
        // ES type list: {count, table of {type id, type symbol, 0, 0}}
        SSR* tab = newnametab(Symtab, 6, *esList << 4, 7, 0, 4, 0x80, 0);
        size_t n = strlen(Function->entry->name) + 0x1a;
        char* nm = (char*)getmem(4, n);
        DiBegin(&d, esTab);
        DiPutConst(&d, 2, *esList, 1);
        DiPutSym(&d, tab);
        sprintf_s(nm, n, "__estypeinfo$%s$%d", Function->entry->name, nextId++);
        tab->name = nm;
        EhSetAlign(tab, 2);
        DiEmit(&d, esTab);
        DiBegin(&d, tab);
        for (i = 0; i < *esList; i++) {
            SSR* ty = symtablook(Symtab, ((u32*)f)[5]);
            DiPutConst(&d, 2, ((short*)esList[2])[i], 1);
            DiPutSym(&d, ty);
            DiPutConst(&d, 1, 0, 2);
        }
        DiEmit(&d, tab);
        to_be_emitted_aux(tab, 1);
        to_be_emitted_aux(esTab, 1);
    }
    to_be_emitted_aux((SSR*)GEH_funcinfo, 1);
}
