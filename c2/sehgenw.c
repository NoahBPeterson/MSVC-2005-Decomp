// c2.dll sehgenw.obj (F:\SP\vctools\compiler\utc\src\p2\wvm\sehgenw.c): C++ EH / SEH generation for the managed (WVM)
// path: SEH post-processing (scope exits), try/catch/finally transform into funclet markers, EH state numbering
// and try/fault creation, return stubs. FIRST DRAFT written from the Ghidra decompilation and the disassembly;
// per-function status in sehgenw.md. Functions in original address order. [I] marks inferred places.
#include "c2.h"
#include <malloc.h>
#include <stdio.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4028 4142 4244 4267 4101 4005 4113 4029 4311 4312)
#define ICE_FILE L"F:\\SP\\vctools\\compiler\\utc\\src\\p2\\wvm\\sehgenw.c"
// NOINL/INL bracket functions in which c2 called every callee out of line (our probe's LTCG inlines them).
#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

// ---- types (il.h / opt.h) -----------------------------------------------------------------------------------

// il.h MODULE +0x444: bit 2 = [I] no funclet EH (-EHs-/unmanaged)
#define MOD_NOEHFUNC(m) ((*(u8*)((char*)(m) + 0x444)) & 4)

#define TF(p, off, type) (*(type*)((char*)(p) + (off)))
// ---- tuple accessors (il.h) ----------------------------------------------------------------------------------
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
#define T_STATE(t)  (*(int*)&(t)->u.ins.x24)        // +0x24 of an instruction: its EH state number [I]
#define T_MARK(t)   (*(u8*)&(t)->u.ins.seqno)       // +0x1c low byte: this module's "already made" mark
#define LBL_STATE(l) (*(int*)(l)->f37)              // SSR_LABEL +0x37: EH state of the label
#define LBL_FLAGS(l) (*(u32*)&(l)->rest[0])         // SSR_LABEL +0x43 bit0 EH label, bit3 scope-exit label
#define SET_LINE(f, off) (LineOffset = (off), LineNumber = (f)->baseLine + LineOffset)
#define LINE_FROM(f, t) do { if (T_LINE(t)) SET_LINE(f, T_LINE(t)); } while (0)
#define EH_FIRST(f) (((BLOCK*)(f)->fg->g.first)->first)             // first tuple of the stream (the TK_BLOCK)
#define EH_END(f)   (((BLOCK*)(f)->fg->g.last)->end)                // the exit block's end marker
#define DEFOF(r)    ((r)->u.reg.sym->def)           // the defining instruction of a temporary register leaf
// a REG/SYM leaf's SYM: set the single def (SymSetSyDef as LTCG inlined it)
#define SET_SYDEF(s, d) do { if ((s)->base->equivNext == 0) (s)->def = (d); else SymSetSyDef((s), (d)); } while (0)

// ---- other modules' functions (c2.h "other modules") --------------------------------------------------------------

/* ---- sehgenw.obj's own functions: prototypes from c2sigs.py, with the registers read from the disassembly ---- */

#define TY_I4 0x1004        // the 4-byte integer type word every marker/temporary here uses [I]
#define OPASSIGN_ 0x28d
#define OPADDR_   0x28a     // address-of [I]
// OPEHRET 0x2e2, OPCOMOBJECT 0x2ea (marker), OPCORRETHROW 0x2e7: see il.h

#define EXCEPTION_POP() do { EXNODE* n_ = (EXNODE*)Exception_Stack; Exception_Stack = (TCF*)n_->next; \
                             n_->next = (EXNODE*)Exception_free; Exception_free = (SEHINFO*)n_; } while (0)

NOINL
// 0x10c89880 SEH post-processing: after ComEhRecalcStates numbered the states, rewrite __try/__except/__finally
// markers; every jump/scope exit out of a __try gets its scope-exit case (ExceptInsertScopeExit); the
// GetExceptionCode/Pointers/_abnormal_termination intrinsics become variable reads or Marshal calls.
void __fastcall WvmPostProcessSEH(FUNC* f)
{
    int inHandler = 0;      // __finally/__except bodies we are inside
    TUPLE* end;
    TUPLE* t;
    TUPLE* next;
    SEHINFO* try_;

    ComEhRecalcStates(f);
    end = EH_END(f);
    Exception_free = 0;
    Exception_Stack = 0;
    for (t = T_NEXT(EH_FIRST(f)); t != end; t = next) {
        next = T_NEXT(t);
        LINE_FROM(f, t);
        switch (T_OP(t)) {
        case OPTRY: {           // 0x2cf: push the try; the abnormal-termination variable starts at 1
            SEHINFO* r = (SEHINFO*)t->u.eh.aux;
            except_push(r);
            if (r->flags48 & 8) {
                TUPLE* v;
                SYM* s;
                SYM* p;
                r->var = newnametab(Symtab, 3, TyPtrType & 0xfff, 1, 0, 4, 0, 0);
                v = TupMakeUserVar(r->var);
                s = v->u.sym.u.sym;
                if (s->base->equivNext == 0)
                    s->fl5 |= 2;
                else
                    for (p = s->base; p; p = p->equivNext)
                        p->fl5 |= 2;
                TupMakeUnary(OPASSIGN_, TyPtrType, v, TupMakeIntConst(TyPtrType, 1), TupInsertBefore, t);
            }
            if (r->kind != 2)
                r->var6c = newnametab(Symtab, 0xc, TyPtrType & 0xfff, 1, 0, 4, 0, 0);
            TupMakeBranch(0x2c6, 0, r->begin->tuple, 0, 0, TupInsertAfter, t);
            break;
        }
        case OPGOTO:            // 0x2c0
        case OPEXITGOTO:        // 0x2c7
            try_ = current_try();
            if (try_ && try_->state != LBL_STATE((SSR_LABEL*)T_SRC(t)->u.sym.u.ssr)) {
                TUPLE* scope;
                if (!(try_->flags & 8)) {
                    if (try_->flags & 4) {
                        TupRemove(t);
                        break;
                    }
                    scope = try_->scopeExit2;
                    if (try_->kind == 2) {
                        ExceptInsertScopeExit(t, 0, scope, try_->scopeExit);
                        break;
                    }
                } else
                    scope = try_->scopeExit;
                ExceptInsertScopeExit(t, 0, scope, 0);
            }
            break;
        case OPFINALLYCALL:     // 0x2c2: unlink and free
            T_PREV(t)->u.h.next = next;
            T_PREV(next) = T_PREV(t);
            TupFree(t);
            break;
        case OPSCOPEEXIT:       // 0x2ca: one case per label the scope exit can leave to (t+0x34 list)
            try_ = current_try();
            if (try_) {
                TUPLE* cs;
                for (cs = TF(t, 0x34, TUPLE*); cs; cs = T_NEXT(cs)) {
                    if (try_->state != LBL_STATE((SSR_LABEL*)cs->u.cs.label->u.ins.x24.label)) {
                        TUPLE* scope = (try_->flags & 8) ? try_->scopeExit : try_->scopeExit2;
                        TUPLE* scope2 = (!(try_->flags & 8) && try_->kind == 2) ? try_->scopeExit : 0;
                        ExceptInsertScopeExit(t, cs, scope, scope2);
                    }
                }
            }
            break;
        case OPINTRINSIC: {     // 0x2cc
            unsigned intr = t->u.intrin.intrin;
            if (intr < 0xdb) {
                if (intr == 0xda) {         // GetExceptionPointers
                    WvmEhMakeComCall(T_DST(t), L"GetExceptionPointers", TupInsertBefore, t);
                } else {
                    if (intr != 0xd7) {
                        if (intr == 0xd9) { // GetExceptionCode: from the enclosing handler's try
                            for (try_ = current_try(); try_ && !(try_->flags & 0xc); ) {
                                int s = try_->parentState;
                                if (s <= try_->handlerState)
                                    s = try_->handlerState;
                                try_ = find_ti((SEHINFO*)s, 0);
                            }
                            WvmEhMakeComCall(T_DST(t), L"GetExceptionCode", TupInsertBefore, t);
                            T_PREV(t)->u.h.next = next;
                            T_PREV(next) = T_PREV(t);
                            TupFree(t);
                        }
                        break;
                    }
                    // _abnormal_termination: the flag variable inside a __finally, else 0
                    {
                        TUPLE* leaf;
                        TUPLE* dst = T_DST(t);
                        try_ = current_try();
                        if (!try_ || !(try_->flags & 8) || try_->kind != 2)
                            leaf = TupMakeIntConst(t->u.h.type, 0);
                        else
                            leaf = TupUseLeaf(TupMakeUserVar(try_->var));
                        if (dst) {
                            TUPLE* i;
                            TUPLE* d;
                            if (leaf->u.h.type != dst->u.h.type)
                                TupChangeLeafType(leaf, dst->u.h.type);
                            i = TupMakeUnary(OPASSIGN_, T_DST(t)->u.h.type, T_DST(t), leaf, TupInsertBefore, t);
                            d = T_DST(i);
                            if ((1 << d->u.h.kind) & 6) {
                                SYM* s = d->u.sym.u.sym;
                                if (s->def) {
                                    if (s->base->equivNext == 0)
                                        s->def = i;
                                    else
                                        SymSetSyDef(s, i);
                                }
                            }
                        }
                    }
                }
            } else {
                if (intr != 0x6d9 && intr != 0x6dc)
                    break;
                if (T_OP(next) == OPRET)
                    next = TupFindNextInstr(next);
                if (inHandler) {
                    try_ = current_try();
                    if (!(try_->flags & 8) && try_->handlerState >= 0)
                        try_ = find_ti((SEHINFO*)try_->handlerState, 0);
                    TF(t, 0x34, SEHINFO*) = try_;
                }
                TupRemove(((SYM*)T_SRC(t)->u.sym.u.sym)->def);
            }
            TupRemove(t);
            break;
        }
        case OPTRYEND:          // 0x2d0: flag back to 0, jump to the try's end label, pop
            try_ = current_try();
            if (try_->flags48 & 8) {
                TUPLE* p = ExceptPrevInstrOrLab(t);
                if (T_KIND(p) == TK_LABEL && (LBL_FLAGS(T_LABEL(p)) & 8))
                    p = T_PREV(p);
                TupMakeUnary(OPASSIGN_, TyPtrType, TupMakeUserVar(try_->var), TupMakeIntConst(TyPtrType, 0),
                             TupInsertAfter, p);
            }
            TF(t, 0x30, SEHINFO*) = try_;
            TupMakeBranch(0x2c6, 0, try_->begin->tuple, 0, 0, TupInsertBefore, t);
            EXCEPTION_POP();
            break;
        case OPFINALLY: {       // 0x2d1
            SEHINFO* r = (SEHINFO*)t->u.eh.aux;
            except_push(r);
            inHandler++;
            r->flags |= 8;
            break;
        }
        case OPFINALLYEND:      // 0x2d2
            inHandler--;
            ((SEHINFO*)t->u.eh.aux)->flags &= ~8u;
            EXCEPTION_POP();
            break;
        case OPEXCEPT: {       // 0x2d3
            SEHINFO* r = (SEHINFO*)t->u.eh.aux;
            r->flags |= 8;
            if (!MOD_NOEHFUNC(Module)) {
                TUPLE* m = TupMakeExcept(0x2ea, TyPtrType);
                TupInsertAfter(t, m);
                m->u.eh.aux = r;
            }
            break;
        }
        case OPEXCEPTEND: {     // 0x2d4: a scope-exit label before the end, the final goto, pop
            SEHINFO* r = (SEHINFO*)t->u.eh.aux;
            TUPLE* where = T_PREV(t);
            TUPLE* br;
            if (T_KIND(where) != TK_LABEL) {
                int s;
                where = TupMakeLabel(newlabel());
                s = r->parentState;
                if (s <= r->handlerState)
                    s = r->handlerState;
                LBL_STATE(T_LABEL(where)) = s;
                TupInsertBefore(t, where);
            }
            br = TupMakeBranch(0x2c0, 0, r->end->tuple, 0, 0, TupInsertBefore, where);
            try_ = current_try();
            ExceptInsertScopeExit(br, 0, try_->scopeExit, 0);
            try_->flags &= ~8u;
            EXCEPTION_POP();
            break;
        }
        case OPFILTERSTART: {   // 0x2d5
            SEHINFO* r = (SEHINFO*)t->u.eh.aux;
            r->flags |= 4;
            except_push(r);
            if (!MOD_NOEHFUNC(Module)) {
                TUPLE* m = TupMakeExcept(0x2ea, TyPtrType);
                TupInsertAfter(t, m);
                m->u.eh.aux = r;
            }
            break;
        }
        case OPFILTEREND:       // 0x2d7
            current_try()->flags &= ~4u;
            break;
        case 0x2ea:             // OPCOMOBJECT marker: bind to the current try
            TF(t, 0x30, SEHINFO*) = current_try();
            break;
        }
    }
}

// 0x10c89f00 turn one catch handler into the funclet markers: two OPEHTRY after the catch, and OPCATCH / OPEHENDTRY /
// OPEHFINALLY / OPEHENDTRY before `before`. before is edi in 14.00; the first parameter is unused here.
void __fastcall WvmEHTransformCatch(TUPLE* unused, TUPLE* before, TUPLE* catchT, int depth)
{
    EHAUX* ca = T_AUX(catchT);
    EHAUX* aux;
    TUPLE* n;
    TUPLE* p;

    if ((ca->f04 == 0 || !(((SSR*)ca->f04)->flags & 0x1000000)) && !MOD_NOEHFUNC(Module)) {
        LINE_FROM(Function, catchT);
        n = TupAlloc(TK_EHINSTR);
        n->u.h.iflags |= 1;
        T_OP(n) = OPEHTRY;
        n->u.h.type = TY_I4;
        T_LINE(n) = (u16)LineOffset;
        T_MARK(n) = 1;
        n->u.eh.aux = getmem(0, 0x18);
        T_AUX(n)->f14 |= 1;
        T_NEXT(n) = T_NEXT(catchT);
        T_NEXT(catchT) = n;
        T_PREV(n) = catchT;
        T_PREV(T_NEXT(n)) = n;
        n = TupAlloc(TK_EHINSTR);
        n->u.h.iflags |= 1;
        T_OP(n) = OPEHTRY;
        n->u.h.type = TY_I4;
        T_LINE(n) = (u16)LineOffset;
        T_MARK(n) = 1;
        n->u.eh.aux = getmem(0, 0x18);
        T_AUX(n)->f14 |= 1;
        T_NEXT(n) = T_NEXT(catchT);
        T_NEXT(catchT) = n;
        T_PREV(n) = catchT;
        T_PREV(T_NEXT(n)) = n;
        p = T_PREV(before);
        while (p && !T_ISINSTR(p))
            p = T_PREV(p);
        LINE_FROM(Function, p);
        n = TupAlloc(TK_EHINSTR);
        n->u.h.iflags |= 1;
        T_OP(n) = OPCATCH;
        n->u.h.type = TY_I4;
        T_LINE(n) = (u16)LineOffset;
        T_MARK(n) = 1;
        aux = (EHAUX*)getmem(0, 0x18);
        n->u.eh.aux = aux;
        aux->f04 = 0;
        aux->f00 = (void*)-1;
        T_AUX(catchT)->f10 = depth;
        aux->f10 = depth;
        aux->f14 |= 1;
        T_PREV(n) = T_PREV(before);
        T_PREV(before) = n;
        T_NEXT(n) = before;
        T_NEXT(T_PREV(n)) = n;
        n = TupAlloc(TK_EHINSTR);
        n->u.h.iflags |= 1;
        T_OP(n) = OPEHENDTRY;
        n->u.h.type = TY_I4;
        T_LINE(n) = (u16)LineOffset;
        T_MARK(n) = 1;
        n->u.eh.aux = getmem(0, 0x18);
        T_AUX(n)->f14 |= 1;
        T_PREV(n) = T_PREV(before);
        T_PREV(before) = n;
        T_NEXT(n) = before;
        T_NEXT(T_PREV(n)) = n;
        n = TupAlloc(TK_EHINSTR);
        n->u.h.iflags |= 1;
        T_OP(n) = OPEHFINALLY;
        n->u.h.type = TY_I4;
        T_LINE(n) = (u16)LineOffset;
        T_MARK(n) = 1;
        n->u.eh.aux = getmem(0, 0x18);
        T_AUX(n)->f14 |= 1;
        T_PREV(n) = T_PREV(before);
        T_PREV(before) = n;
        T_NEXT(n) = before;
        T_NEXT(T_PREV(n)) = n;
        n = TupAlloc(TK_EHINSTR);
        n->u.h.iflags |= 1;
        T_OP(n) = OPEHENDTRY;
        n->u.h.type = TY_I4;
        T_LINE(n) = (u16)LineOffset;
        T_MARK(n) = 1;
        n->u.eh.aux = getmem(0, 0x18);
        T_AUX(n)->f14 |= 1;
        T_PREV(n) = T_PREV(before);
        T_PREV(before) = n;
        T_NEXT(n) = before;
        T_NEXT(T_PREV(n)) = n;
        if (MaxDepth < depth)
            MaxDepth = depth;
        C2_ASSERT(MaxDepth < 0x1000, 0x187);
    }
}

// 0x10c8a1b0 number the try nesting and give every catch its marker tuples; then size the per-depth variable tables
void __fastcall ComEHTryCatchFinallyTransform(FUNC* f)
{
    TUPLE* t;
    TRYSTK* cur = 0;            // innermost open try
    TRYSTK* freeStk = 0;
    int depth = 0;

    MaxDepth = 0;
    for (t = EH_FIRST(f); t; t = T_NEXT(t))
        T_MARK(t) = 0;
    for (t = EH_FIRST(f); t; t = T_NEXT(t)) {
        TRYSTK* nc = cur;
        if (T_MARK(t) == 0 && T_OP(t) - 0x2df <= 0xe) {
            switch (T_OP(t)) {
            case OPEHTRY:       // 0x2df
                if (freeStk == 0)
                    nc = (TRYSTK*)_alloca(sizeof(TRYSTK));
                else {
                    nc = freeStk;
                    freeStk = freeStk->next;
                }
                nc->next = cur;
                nc->tuple = t;
                nc->catchT = 0;
                depth++;
                T_AUX(t)->f10 = depth;
                break;
            case OPCATCH:       // 0x2e0
                if (cur->catchT)
                    WvmEHTransformCatch(0, t, cur->catchT, depth);
                cur->catchT = t;
                break;
            case OPEHENDTRY:    // 0x2e1
                if (cur->catchT)
                    WvmEHTransformCatch(0, t, cur->catchT, depth);
                nc = cur->next;
                cur->next = freeStk;
                depth--;
                freeStk = cur;
                break;
            case OPEHFINALLY:   // 0x2e8
            case OPEHFAULT:     // 0x2ed
                if (cur->catchT) {
                    TUPLE* n;
                    WvmEHTransformCatch(0, t, cur->catchT, depth);
                    LINE_FROM(f, t);
                    n = TupMakeExcept(OPEHENDTRY, TY_I4);
                    n->u.eh.aux = getmem(0, 0x18);
                    TupInsertBefore(t, n);
                    LINE_FROM(f, cur->tuple);
                    n = TupMakeExcept(OPEHTRY, TY_I4);
                    n->u.eh.aux = getmem(0, 0x18);
                    T_AUX(n)->f10 = T_AUX(cur->tuple)->f10;
                    TupInsertAfter(cur->tuple, n);
                    cur->catchT = 0;
                }
                break;
            }
        }
        cur = nc;
    }
    FInitialized = 0;
    if (MaxDepth == 0) {
        SymExCode = 0;
        SymStorage = 0;
        SymRethrow = 0;
    } else {
        SymRethrow = (SYM**)getmem(0, MaxDepth * 4);
        SymStorage = (SYM**)getmem(0, MaxDepth * 4);
        SymExCode = (SYM**)getmem(0, MaxDepth * 4);
    }
}

// 0x10c8a430 a named compiler variable "_<name>$<idx>" in the current symbol table (name <= 8 chars)
SYM* __fastcall WvmEHMakeVar(const char* name, int sclass, int ty, int idx)
{
    SSR* ssr;
    SYM* s;

    if (strlen(name) <= 8) {
        ssr = newnametab(Symtab, sclass, ty, 1, 0, 4, 0, 0);
        s = SymMakeUserVar(ssr);
        s->ssr->name = (char*)getmem(4, 0x14);
        sprintf_s(s->ssr->name, 0x14, "_%s$%x", name, idx);
        return s;
    }
    ICE(500);
}

// 0x10c8a4c0 call System.Runtime.InteropServices.Marshal.<name>() into dst, inserted by `insert` at `where`
// (name == "GetExceptionPointers" returns an IntPtr: signature element 0x18 instead of 8)
TUPLE* __fastcall WvmEhMakeComCall(TUPLE* dst, const unsigned short* name, TUPINSERTFN insert, TUPLE* where)
{
    unsigned char* sig = (unsigned char*)getmem(0, 5);
    SSR* m;
    TUPLE* target;
    TUPLE* call;

    sig[4] = 8;
    *(int*)sig = 1;
    if (wcscmp(name, L"GetExceptionPointers") == 0) {
        sig[4] = 0x18;
        *(int*)sig = 1;
    }
    m = GetCorMethodSym(name, L"System.Runtime.InteropServices.Marshal", 3, 0, (CORSIG*)sig, 0);
    target = TupAlloc(TK_CODEADDR);
    target->u.h.opcode = OPEXTERNAL;
    target->u.h.type = TyPtrType;
    target->u.sym.u.ssr = m;
    call = TupMakeCall(OPCALL, dst->u.h.type, dst, target, 0xc, insert, where);
    if (dst->u.h.kind == TK_REG) {
        SYM* s = dst->u.sym.u.sym;
        SYM* p = s->base;
        if (p->equivNext == 0)
            s->def = call;
        else
            for (; p; p = p->equivNext) {
                if (p == s || (p->offset < s->size + s->offset && s->offset < p->size + p->offset))
                    p->def = call;
            }
    }
    return call;
}

// 0x10c8a5c0 call the CRT/EH helper ssrCxxEHTokens[idx] (dst may be 0: void); insert is always TupInsertAfter
TUPLE* __fastcall WvmEhMakeCrtCall(TUPLE* dst, int idx, TUPINSERTFN insert, TUPLE* where)
{
    TY ty = dst ? dst->u.h.type : 0x8000;
    int token = ssrCxxEHTokens[idx];
    TUPLE* target = TupAlloc(TK_CODEADDR);
    TUPLE* call;

    target->u.h.opcode = OPEXTERNAL;
    target->u.h.type = TyPtrType;
    target->u.sym.u.ssr = (SSR*)token;
    call = TupMakeCall(OPCALL, ty, dst, target, 0, TupInsertAfter, where);
    if (dst && dst->u.h.kind == TK_REG) {
        SYM* s = dst->u.sym.u.sym;
        if (s->base->equivNext == 0)
            s->def = call;
        else
            SymSetSyDef(s, call);
    }
    return call;
}

#define OPADDR_ 0x28a   // [I] "pass the operand as an outgoing argument / take its address"
// a call argument: tmp = OPADDR_ src, inserted before the call, its destination appended to the call's sources
#define CALLARG(call, src) do { TUPLE* r_ = TupMakeTmpReg(TY_I4); TUPLE* i_ = TupMakeUnary(OPADDR_, TY_I4, r_, (src), \
        TupInsertBefore, (call)); DEFOF(r_) = i_; TupAppendSrc((call), T_DST(i_)); } while (0)
#define LOCALLEAF(sym) TupMakeSym(OPLOCAL, TyPtrType, (sym))

// 0x10c8a650 an unmanaged (C++ catch) handler on the managed path: build the funclet that reads the exception
// through the CRT helpers. t = the OPCATCH tuple, try_ = its EHTRY, c = the EHCATCH. First (once per function):
// "fr_size" and the deepest "storage" variable, and the storage allocation (intrinsic 0xd8) at function entry.
// The call sequences are [I]: the decompilation lost most arguments, they were reconstructed from the disassembly.
void __fastcall WvmEHTransformUnmanagedHandler(TUPLE* t, EHTRY* try_, EHCATCH* c)
{
    int idx = T_AUX(t)->f10 - 1;        // iVar9: this handler's nesting level
    int noObj, catchAllObj;             // bVar26, bVar2
    FUNC* f = Function;
    TUPLE* L;                           // the funclet's entry label
    TUPLE* marker;                      // local_20: OPCOMOBJECT in the funclet
    TUPLE* p;
    SYM* rethrow;
    SYM* storage;
    SYM* excode;
    FUNC* funclet;
    unsigned short lineEH;
    TUPLE* e;

    if (FInitialized == 0) {
        TUPLE* first = EH_FIRST(f);
        TUPLE* fi;
        TUPLE* ins;
        TUPLE* sz;
        TUPLE* crt;
        TUPLE* mul;
        TUPLE* adr;
        TUPLE* leaf;
        TUPLE* intr;

        SymSize = WvmEHMakeVar("fr_size", 2, TyPtrType & 0xfff, 0);
        SymStorage[MaxDepth - 1] = WvmEHMakeVar("storage", 3, 4, MaxDepth - 1);
        fi = TupFindNextInstr(first);
        LINE_FROM(f, fi);
        for (ins = T_NEXT(first); ins != fi && (T_KIND(ins) != TK_LABEL || T_SRC(ins) == 0); ins = T_NEXT(ins))
            ;
        // fr_size = <runtime helper 3>(); storage = alloc(fr_size * MaxDepth)
        crt = WvmEhMakeCrtCall(LOCALLEAF(SymSize), 3, TupInsertAfter, T_PREV(ins));
        sz = TupMakeIntConst(TyPtrType, MaxDepth);
        mul = TupMakeTmpBinary(OPMUL, TyPtrType, T_DST(crt), sz, TupInsertAfter, crt);
        adr = TupMakeTmpUnary(OPADDR_, TyPtrType, T_DST(mul), TupInsertAfter, mul);
        leaf = LOCALLEAF(SymStorage[MaxDepth - 1]);
        intr = TupMakeIntrinsic(OPINTRINSIC, TY_I4, leaf, T_DST(adr), 0, 0, 0, 0xd8, TupInsertAfter, adr);
        FInitialized = 1;
    }
    noObj = 0;
    if (c->type == 0) {
        noObj = (c->obj == 0);
        c->obj = 0;
        catchAllObj = !noObj;
    } else
        catchAllObj = 0;

    // the handler's funclet and its entry label
    L = TupMakeLabel(newlabel());
    c->handlerLabel = L;
    T_LABEL(L)->subcls = 0x54;
    LBL_FLAGS(T_LABEL(L)) |= 1;
    funclet = EhMakeFunclet(Function->entry, Function->symtab);
    c->funclet = funclet;
    TupInsertAfter(EH_FIRST(funclet), L);
    LINE_FROM(f, L);
    marker = TupMakeExcept(0x2ea, TyPtrType);
    TupInsertAfter(L, marker);

    if (noObj && SymExCode[idx] == 0)
        SymExCode[idx] = WvmEHMakeVar("excode", 2, 4, idx);
    if (SymRethrow[idx] == 0) {
        SymRethrow[idx] = WvmEHMakeVar("rethrow", 2, 4, idx);
        if (idx != MaxDepth - 1)
            SymStorage[idx] = WvmEHMakeVar("storage", 3, 4, idx);
    }
    rethrow = SymRethrow[idx];
    storage = SymStorage[idx];
    excode = SymExCode[idx];

    if (catchAllObj) {
        // __except-style: the state is negated, the handler asks the CRT for the exception pointers and rethrows
        TUPLE* tryT = try_->tuple;
        TUPLE* before = T_PREV(tryT);
        TUPLE* after2 = T_NEXT(T_NEXT(t));
        TUPLE* n1;
        TUPLE* r1;
        TUPLE* ptrs;
        TUPLE* crt;
        TUPLE* call;
        TUPLE* ptrs2;
        TUPLE* crt2;
        TUPLE* cmp;
        TUPLE* lab;
        TUPLE* br;
        TUPLE* rt;

        T_AUX(t)->f10 = -1 - idx;
        LINE_FROM(f, before);
        n1 = TupMakeExcept(0x2ea, TyPtrType);
        TupInsertBefore(before, n1);
        r1 = TupMakeTmpReg(TY_I4);
        ptrs = WvmEhMakeComCall(r1, L"GetExceptionPointers", TupInsertAfter, n1);
        crt = WvmEhMakeCrtCall(TupMakeTmpVar(TY_I4), 1, TupInsertAfter, ptrs);
        CALLARG(crt, r1);
        CALLARG(crt, LOCALLEAF(storage));
        TupMakeUnary(OPASSIGN_, TY_I4, LOCALLEAF(rethrow), TupMakeIntConst(TY_I4, 0), TupInsertBefore, crt);
        lineEH = T_LINE(after2);
        LINE_FROM(f, after2);
        {
            TUPLE* target = TupAlloc(TK_CODEADDR);
            target->u.h.opcode = OPEXTERNAL;
            target->u.h.type = TyPtrType;
            target->u.sym.u.ssr = (SSR*)ssrCxxEHTokens[4];
            call = TupMakeCall(OPCALL, 0x8000, 0, target, 0, TupInsertAfter, after2);
        }
        CALLARG(call, LOCALLEAF(storage));
        CALLARG(call, LOCALLEAF(rethrow));
        ptrs2 = WvmEhMakeComCall(TupMakeTmpReg(TY_I4), L"GetExceptionPointers", TupInsertAfter, marker);
        crt2 = WvmEhMakeCrtCall(LOCALLEAF(rethrow), 2, TupInsertAfter, ptrs2);
        CALLARG(crt2, T_DST(ptrs2));
        rt = TupMakeExcept(0x2e2, TY_I4);       // OPEHRET
        TupAppendSrc(rt, TupUseLeaf(T_DST(crt2)));
        TupInsertAfter(crt2, rt);
        cmp = TupMakeTmpCompare(OPCMP, TY_I4, LOCALLEAF(rethrow), TupMakeIntConst(TY_I4, 0), TupInsertBefore, after2);
        lab = TupMakeLabel(newlabel());
        TupInsertAfter(cmp, lab);
        br = TupMakeBranch(OPBRANCH, CC_EQ, lab, T_DST(cmp), cmp, TupInsertAfter, cmp);
        e = TupMakeExcept(0x2e7, 0x8000);       // OPCORRETHROW
        TupInsertAfter(br, e);
    } else {
        // ordinary catch: pass (exception pointers, type, object offsets) to the CRT catch helper
        TUPLE* tryT = try_->tuple;
        TUPLE* ptrs;
        TUPLE* crt;
        TUPLE* r1;
        TUPLE* arg;
        TUPLE* ret;

        if (((EHAUX*)tryT->u.eh.aux)->f10 > 0) {
            int n = MaxDepth - 1 - idx;
            LINE_FROM(f, tryT);
            ((EHAUX*)tryT->u.eh.aux)->f10 = -1 - idx;
            if (n != 0) {
                TUPLE* off;
                TUPLE* sizeLeaf = LOCALLEAF(SymSize);
                if (n == 1)
                    off = sizeLeaf;
                else
                    off = T_DST(TupMakeTmpBinary(OPMUL, TyPtrType, sizeLeaf, TupMakeIntConst(TyPtrType, n),
                                                 TupInsertAfter, tryT));
                // storage[idx] = storage[MaxDepth - 1] + off
                TupMakeBinary(OPADD, TyPtrType, LOCALLEAF(storage), LOCALLEAF(SymStorage[MaxDepth - 1]), off,
                              TupInsertAfter, tryT);
            }
        }
        lineEH = T_LINE(t);
        r1 = TupMakeTmpReg(TY_I4);
        ptrs = WvmEhMakeComCall(r1, L"GetExceptionPointers", TupInsertAfter, marker);
        crt = WvmEhMakeCrtCall(TupMakeTmpReg(TY_I4), 0, TupInsertAfter, ptrs);
        CALLARG(crt, r1);                                           // exception pointers
        if (c->type == 0)
            arg = TupMakeIntConst(TyPtrType, 0);
        else
            arg = TupMakeSym(OPGLOBAL, TyPtrType, SymMakeUserVar(c->type));    // the catch type's descriptor
        CALLARG(crt, arg);
        CALLARG(crt, TupMakeIntConst(TyPtrType, (int)c->f04));      // [I] c->f04: the handler's state / offset
        if (c->obj == 0)
            arg = TupMakeIntConst(TyPtrType, 0);
        else
            arg = TupMakeUserAddr(c->obj);
        CALLARG(crt, arg);
        if (noObj)
            WvmEhMakeComCall(LOCALLEAF(excode), L"GetExceptionCode", TupInsertAfter, marker);
        ret = TupMakeExcept(0x2e2, TY_I4);                          // OPEHRET
        TupAppendSrc(ret, T_DST(crt));
        TupInsertAfter(crt, ret);
    }
    // every tuple of the funclet gets the handler's line
    for (p = T_NEXT(EH_FIRST(funclet)); p != EH_END(funclet); p = T_NEXT(p))
        T_LINE(p) = lineEH;
}
INL

// ---- the TCF stack (try / catch / finally / SEH nesting), getmem(7, 0xc) nodes, kinds 0..3 ----------------------
// 0x10c8b8f0
EHTRY* __fastcall TCFinTry(void)
{
    if (TCFstack && TCFstack->kind == 0)
        return (EHTRY*)TCFstack->rec;
    return 0;
}

// 0x10c8b910
EHAUX* __fastcall TCFinCatch(void)
{
    if (TCFstack && TCFstack->kind == 1)
        return (EHAUX*)TCFstack->rec;
    return 0;
}

// 0x10c8b930 the innermost enclosing catch
EHAUX* __fastcall TCFgetCatch(void)
{
    TCF* p;

    for (p = TCFstack; p; p = p->next)
        if (p->kind == 1)
            break;
    return p ? (EHAUX*)p->rec : 0;
}

// 0x10c8b960
EHFINALLY* __fastcall TCFinFinally(void)
{
    if (TCFstack && TCFstack->kind == 2)
        return (EHFINALLY*)TCFstack->rec;
    return 0;
}

#define TCF_PUSH(rec_, kind_) do { TCF* n_; \
        if (TCFfree != 0) { n_ = TCFfree; TCFfree = n_->next; } \
        else n_ = (TCF*)getmem(0xc - 5, 0xc); \
        n_->next = TCFstack; TCFstack = n_; n_->kind = (kind_); n_->rec = (rec_); } while (0)

NOINL
// 0x10c8b980
void __fastcall TCFpushTry(EHTRY* rec)
{
    TCF_PUSH(rec, 0);
}
INL

NOINL
// 0x10c8b9c0
void __fastcall TCFpushCatch(EHAUX* rec)
{
    TCF_PUSH(rec, 1);
}
INL

NOINL
// 0x10c8ba00
void __fastcall TCFpushFinally(EHFINALLY* rec)
{
    TCF_PUSH(rec, 2);
}
INL

NOINL
// 0x10c8ba40
void __fastcall TCFpushSEH(SEHINFO* rec)
{
    TCF_PUSH(rec, 3);
}
INL

// 0x10c8ba80 the innermost SEH record that is a __try (not yet in its handler: flags bit 3 clear)
SEHINFO* __fastcall TCFenclosingSEHTry(void)
{
    TCF* p;

    for (p = TCFstack; p; p = p->next)
        if (p->kind == 3 && !(((SEHINFO*)p->rec)->flags & 8))
            break;
    return p ? (SEHINFO*)p->rec : 0;
}

// 0x10c8bab0 the innermost SEH record, try or handler
SEHINFO* __fastcall TCFenclosingSEHTryOrHandler(void)
{
    TCF* p;

    for (p = TCFstack; p; p = p->next)
        if (p->kind == 3)
            break;
    return p ? (SEHINFO*)p->rec : 0;
}

NOINL
// 0x10c8bae0 C++ EH post-processing: after the states are numbered (ComEhRecalcStates), every jump / catch return /
// scope exit that leaves a state range gets its scope-exit case; catch handlers get their OPCOMOBJECT marker; and a
// destructor-flag variable is set in the funclet of every unwind state a OPNEWSTATE reaches.
void __fastcall ComEhPostprocess(FUNC* f)
{
    EHAUX* cat = 0;             // local_18: the innermost enclosing catch
    EHFINALLY* fin = 0;         // local_c
    EHTRY* tr = 0;              // local_14
    TUPLE* end;
    TUPLE* t;
    TUPLE* next;

    ComEhRecalcStates(f);
    end = EH_END(f);
    TCFfree = 0;
    TCFstack = 0;
    for (t = T_NEXT(EH_FIRST(f)); t != end; t = next) {
        next = T_NEXT(t);
        LINE_FROM(f, t);
        if (!T_ISINSTR(t))
            continue;
        switch (T_OP(t)) {
        case OPGOTO:            // 0x2c0
        case OPEXITGOTO:        // 0x2c7
        case OPLEAVE:           // 0x2c8
        case OPSCOPEEXIT: {     // 0x2ca
            int lo, hi;
            TUPLE* scope;
            TUPLE* outer;
            if (tr == 0) {
                if (cat == 0) {
                    if (fin == 0)
                        break;
                    lo = fin->stateLow;
                    hi = fin->stateHigh;
                    scope = fin->scopeExit;
                } else {
                    EHCATCH* c = (EHCATCH*)cat->f00;
                    lo = c->stateLow;
                    hi = c->stateHigh;
                    scope = c->scopeExit;
                }
            } else {
                lo = tr->tryLow;
                hi = tr->tryHigh;
                scope = tr->scopeExit;
            }
            outer = (tr == 0 || tr->finally == 0) ? 0 : tr->finally->scopeExit;
            if (T_OP(t) == OPSCOPEEXIT) {
                TUPLE* cs;
                for (cs = t->u.sw.cases; cs; cs = T_NEXT(cs)) {
                    int st = LBL_STATE((SSR_LABEL*)cs->u.cs.label->u.ins.x24.label);
                    if (hi < st || st < lo)
                        ExceptInsertScopeExit(t, cs, scope, outer);
                }
            } else {
                int st = LBL_STATE((SSR_LABEL*)T_SRC(t)->u.sym.u.ssr);
                if (hi < st || st < lo)
                    ExceptInsertScopeExit(t, 0, scope, outer);
            }
            break;
        }
        case OPEHTRY:           // 0x2df
            tr = (EHTRY*)T_AUX(t)->f0c;
            cat = 0;
            fin = 0;
            TCFpushTry(tr);
            break;
        case OPCATCH:           // 0x2e0
            cat = T_AUX(t);
            tr = 0;
            fin = 0;
            TCFpushCatch(cat);
            if (!MOD_NOEHFUNC(Module)) {
                TUPLE* n = TupFindNextInstr(t);
                EHCATCH* c;
                while (T_OP(n) == 0x2c6)
                    n = TupFindNextInstr(n);
                if (T_OP(n) != 0x2ea) {
                    TUPLE* m = TupMakeExcept(0x2ea, 0x8000);
                    LINE_FROM(f, t);
                    T_NEXT(m) = T_NEXT(t);
                    T_NEXT(t) = m;
                    T_PREV(m) = t;
                    T_PREV(T_NEXT(m)) = m;
                    c = (EHCATCH*)cat->f00;
                    if (c->obj != 0 && c->handlerLabel == 0) {
                        TUPLE* v = TupMakeUserVar(c->obj);
                        TupAppendDst(m, v);
                        m->u.h.type = T_DST(m)->u.h.type;
                        if ((m->u.h.type & 0xf000) == 0x7000)
                            TupAppendSrc(m, TupMakeUserVar(c->obj));
                    }
                }
            }
            break;
        case OPEHENDTRY:        // 0x2e1
        case OPEHFINALLYEND:    // 0x2e9
        case OPEHENDCATCH:      // 0x2eb
        case OPEHFAULTEND: {    // 0x2ee: pop the TCF stack, re-derive the innermost try / catch / finally
            TCF* top = TCFstack;
            TCFstack = top->next;
            top->next = TCFfree;
            TCFfree = top;
            fin = TCFinFinally();
            tr = TCFinTry();
            cat = TCFinCatch();
            break;
        }
        case OPNEWSTATE: {      // 0x2e3: set the destructor flag in every unwind funclet this state change reaches
            EHINFO* e;
            if (fin != 0)
                break;
            if (tr == 0) {
                if (cat == 0)
                    break;
                e = (EHINFO*)cat->f04;
            } else
                e = tr->state;
            while (e) {
                i64 v = T_SRC(t)->u.icon.value;
                u32 kf;
                if (v < -1 || e->parentState < (int)v)
                    break;
                kf = e->kindFlags;
                if ((kf & 0xff) != 6 && (kf & 0xff) != 7 && !(kf & 0x2000)) {
                    TUPLE* p;
                    TUPLE* first;
                    TUPLE* var;
                    TUPLE* ins;
                    FUNC* fl = e->funclet;
                    e->kindFlags = kf | 0x2000;
                    p = TupFindPrevLabelOrInstr(TupFindPrevInstr(EH_END(fl)));
                    if (T_KIND(p) != TK_LABEL) {
                        TUPLE* l = TupMakeLabel(newlabel());
                        T_NEXT(l) = T_NEXT(p);
                        T_NEXT(p) = l;
                        T_PREV(l) = p;
                        T_PREV(T_NEXT(l)) = l;
                        p = l;
                    }
                    first = TupFindNextInstr(EH_FIRST(fl));
                    var = TupMakeUserVar(newnametab(Symtab, 2, 1, 1, 0, 4, 0, 0));
                    ins = TupMakeUnaryNoDst(0x322, 0x2001, var, TupInsertBefore, first);
                    TupMakeBranch(0x383, 2, p, 0, 0, TupInsertAfter, ins);
                    for (p = EH_FIRST(fl); p != EH_END(fl); p = T_NEXT(p))
                        T_LINE(p) = 0;
                }
                if (e->parentState < 0)
                    break;
                e = get_ehinfo(e->parentState);
            }
            break;
        }
        case OPEHFINALLY:       // 0x2e8
        case OPEHFAULT:         // 0x2ed
            fin = (EHFINALLY*)T_AUX(t)->f08;
            tr = 0;
            cat = 0;
            TCFpushFinally(fin);
            break;
        }
    }
}

// 0x10c8bfb0 the current EH state (innermost open state, or the default try level)
int __fastcall ComEHState(void)
{
    if (CSstack != 0)
        return CSstack->state;
    return SehDefaultTryLevel;
}

// 0x10c8bfd0 open a new state: numbered CShighstate + 1, and the high-water mark of every open state raised to it
NOINL
int __fastcall ComEHStatePush(void)
{
    CSNODE* p;
    CSNODE* n;

    if (CSfree != 0) {
        n = CSfree;
        CSfree = n->next;
    } else
        n = (CSNODE*)getmem(0xc - 5, 0xc);
    n->state = ++CShighstate;
    n->next = CSstack;
    CSstack = n;
    for (p = n; p; p = p->next)
        p->high = n->state;
    return n->state;
}
INL

// 0x10c8c020 renumber the EH states of the function: label states from the open-state stack, OPTRY / OPEHTRY /
// OPCATCH / OPEHFINALLY records get their low / high state numbers. First, catch-return jumps that fall out of a catch
// are moved to after the last handler.
void __fastcall ComEhRecalcStates(FUNC* f)
{
    TUPLE* end;
    TUPLE* t;
    TUPLE* next;
    TUPLE* n;

    CShighstate = SehDefaultTryLevel;
    end = EH_END(f);
    CSstack = 0;
    CSfree = 0;
    TCFfree = 0;
    TCFstack = 0;
    for (t = T_NEXT(EH_FIRST(f)); t != end; t = next) {
        next = T_NEXT(t);
        if (T_OP(t) == OPCATCHRET) {            // 0x2c1
            int depth = 0;
            TUPLE* p;
            SSR_LABEL* lbl;
            for (n = next; n; n = T_NEXT(n))
                if (T_ISINSTR(n) || T_KIND(n) == TK_LABEL)
                    break;
            lbl = (SSR_LABEL*)T_SRC(t)->u.sym.u.ssr;
            if (n == lbl->tuple) {
                EHAUX* a;
                EHCATCH* c;
                TUPLE* anchor;
                TUPLE* nl;
                for (p = T_NEXT(n); p; p = T_NEXT(p)) {
                    if (T_KIND(p) == TK_PRAGMA) {
                        if (T_OP(p) == 0x305)
                            depth++;
                        else if (T_OP(p) == 0x306)
                            depth--;
                    } else if (T_ISINSTR(p)) {
                        if (T_OP(p) == OPGOTO && depth == 0)
                            break;
                        if (T_OP(p) == OPCATCHRET) {
                            SSR_LABEL* l2 = (SSR_LABEL*)T_SRC(p)->u.sym.u.ssr;
                            if (TupFindNextLabelOrInstr(p) != l2->tuple)
                                break;
                        }
                    }
                }
                a = TCFgetCatch();
                c = (EHCATCH*)a->f00;
                while (c->next)
                    c = c->next;
                for (anchor = T_NEXT(c->scopeExit); anchor; anchor = T_NEXT(anchor))
                    if (T_ISINSTR(anchor) || T_KIND(anchor) == TK_LABEL)
                        break;
                {
                    SSR_LABEL* lab = newlabel();
                    nl = TupSizeFreeList[0x38];
                    if (nl) {
                        TupSizeFreeList[0x38] = T_NEXT(nl);
                    } else if ((nl = TupSizeFreeList[0x39]) != 0) {
                        TupSizeFreeList[0x39] = T_NEXT(nl);
                    } else {
                        nl = (TUPLE*)getmem(0, 0x38);
                        goto made_lbl;
                    }
                    memset(nl, 0, 0x38);
                made_lbl:
                    nl->u.h.kind = TK_LABEL;
                    nl->u.h.opcode = 0x2f2;
                    T_LABEL(nl) = lab;
                    lab->tuple = nl;
                    T_LINE(nl) = 0;
                    T_PREV(nl) = T_PREV(anchor);
                    T_PREV(anchor) = nl;
                    T_NEXT(nl) = anchor;
                    T_NEXT(T_PREV(nl)) = nl;
                }
                TupReplaceBranchTarget(t, nl, 0);
                // move the chain [n .. p] in front of the anchor
                if (T_PREV(n))
                    T_PREV(n)->u.h.next = T_NEXT(p);
                if (T_NEXT(p))
                    T_PREV(T_NEXT(p)) = T_PREV(n);
                T_PREV(n) = T_PREV(anchor);
                T_PREV(anchor) = p;
                T_NEXT(p) = anchor;
                T_PREV(n)->u.h.next = n;
            }
            T_OP(t) = OPGOTO;
        } else if (T_OP(t) == OPCATCH) {        // 0x2e0: the TCF stack (kind 1) is kept for TCFgetCatch
            TCFpushCatch(T_AUX(t));
        } else if (T_OP(t) == OPEHENDCATCH) {   // 0x2eb
            TCF* top = TCFstack;
            TCFstack = top->next;
            top->next = TCFfree;
            TCFfree = top;
        }
    }
    // pass 2: numbers
    for (t = EH_FIRST(f); t; t = T_NEXT(t)) {
        if (T_KIND(t) == TK_LABEL) {
            LBL_STATE(T_LABEL(t)) = ComEHState();
        } else if (T_KIND(t) == TK_EHINSTR) {
            switch (T_OP(t)) {
            case OPTRY: {               // 0x2cf
                SEHINFO* r = (SEHINFO*)T_AUX(t);
                SEHINFO* e;
                r->state = ComEHStatePush();
                e = TCFenclosingSEHTry();
                r->parentState = e ? e->state : SehDefaultTryLevel;
                e = TCFenclosingSEHTryOrHandler();
                r->handlerState = e ? e->state : SehDefaultTryLevel;
                TCFpushSEH(r);
                r->flags &= ~8u;
                break;
            }
            case OPTRYEND: {            // 0x2d0
                TCF* top = TCFstack;
                TCFstack = top->next;
                top->next = TCFfree;
                TCFfree = top;
                ((SEHINFO*)T_AUX(t))->flags |= 8;
                break;
            }
            case OPFINALLYEND:          // 0x2d2
            case OPEXCEPTEND: {         // 0x2d4
                CSNODE* top = CSstack;
                ((SEHINFO*)T_AUX(t))->flags &= ~8u;
                CSstack = top->next;
                top->next = CSfree;
                CSfree = top;
                break;
            }
            case OPEHTRY:               // 0x2df
                ((EHTRY*)T_AUX(t)->f0c)->tryLow = ComEHStatePush();
                break;
            case OPCATCH:               // 0x2e0
                ((EHCATCH*)T_AUX(t)->f00)->stateLow = ComEHStatePush();
                break;
            case OPEHENDTRY: {          // 0x2e1
                CSNODE* top = CSstack;
                CSstack = top->next;
                top->next = CSfree;
                CSfree = top;
                ((EHTRY*)T_AUX(t)->f0c)->tryHigh = top->high;
                break;
            }
            case OPEHFINALLY:           // 0x2e8
            case OPEHFAULT:             // 0x2ed
                ((EHFINALLY*)T_AUX(t)->f08)->stateLow = ComEHStatePush();
                break;
            case OPEHFINALLYEND:        // 0x2e9
            case OPEHFAULTEND: {        // 0x2ee
                CSNODE* top = CSstack;
                CSstack = top->next;
                top->next = CSfree;
                CSfree = top;
                ((EHFINALLY*)T_AUX(t)->f08)->stateHigh = top->high;
                break;
            }
            case OPEHENDCATCH: {        // 0x2eb
                CSNODE* top = CSstack;
                CSstack = top->next;
                top->next = CSfree;
                CSfree = top;
                ((EHCATCH*)T_AUX(t)->f00)->stateHigh = top->high;
                break;
            }
            }
        }
    }
}

// 0x10c8c4b0 the nearest earlier instruction (other than OPONERROR 0x2c6) or label
TUPLE* __fastcall ExceptPrevInstrOrLab(TUPLE* t)
{
    TUPLE* p;

    for (p = T_PREV(t); p && ((!T_ISINSTR(p) || T_OP(p) == 0x2c6) && T_KIND(p) != TK_LABEL); p = T_PREV(p))
        ;
    return p;
}

// 0x10c8c4e0 make the branch / switch case `t` / `cs` leave its scope through the scope exit `scope` (a TK_SWITCH, case
// per target label; `scope2` is the enclosing finally's exit that gets the same case): finds or makes a scope-exit
// label before the scope exit, adds a case for the target if there is none, then retargets the branch to the label
// and tags it with the case index (OPSCOPEINDEX).
void __fastcall ExceptInsertScopeExit(TUPLE* t, TUPLE* cs, TUPLE* scope, TUPLE* scope2)
{
    TUPLE* b;
    TUPLE* p;
    TUPLE* L;
    TUPLE* target;
    TUPLE* c;
    TUPLE* h;
    int value;
    int seh = SehDefaultTryLevel;

    b = ExceptPrevInstrOrLab(scope);
    p = ExceptPrevInstrOrLab(b);
    if (T_KIND(p) != TK_LABEL || !(LBL_FLAGS(T_LABEL(p)) & 8)) {
        SSR_LABEL* nl_ = newlabel();
        L = TupAlloc(TK_LABEL);
        T_OP(L) = 0x2f2;
        T_LABEL(L) = nl_;
        TF(nl_, 0x33, TUPLE*) = L;
        T_LINE(L) = 0;
        TupInsertAfter(p, L);
        LBL_FLAGS(T_LABEL(L)) |= 8;
    } else
        L = p;
    target = cs ? cs->u.cs.label : ((SSR_LABEL*)T_SRC(t)->u.sym.u.ssr)->tuple;
    for (; b != t; b = T_PREV(b))
        ;
    h = scope->u.sw.cases;
    for (c = h; c; c = T_NEXT(c)) {
        if (c->u.cs.label == target) {
            value = c->u.cs.v0c;
            goto have_case;
        }
    }
    value = h ? h->u.cs.v0c + 1 : 0;
    c = TupSizeFreeList[0x20];
    if (c) {
        TupSizeFreeList[0x20] = T_NEXT(c);
    } else if ((c = TupSizeFreeList[0x21]) != 0) {
        TupSizeFreeList[0x21] = T_NEXT(c);
    } else {
        c = (TUPLE*)getmem(0, 0x20);
        goto made_case;
    }
    memset(c, 0, 0x20);
made_case:
    c->u.h.kind = TK_CASE;
    c->u.cs.v0c = value;
    c->u.cs.v10 = seh;
    c->u.cs.label = target;
    c->u.cs.sw = scope;
    T_NEXT(c) = h;
    scope->u.sw.cases = c;
    {
        TUPLE* bl = TupSizeFreeList[0x18];
        if (bl) {
            TupSizeFreeList[0x18] = T_NEXT(bl);
        } else if ((bl = TupSizeFreeList[0x19]) != 0) {
            TupSizeFreeList[0x19] = T_NEXT(bl);
        } else {
            bl = (TUPLE*)getmem(0, 0x18);
            goto made_br1;
        }
        memset(bl, 0, 0x18);
    made_br1:
        bl->u.h.kind = TK_BRLIST;
        TF(bl, 0xc, TUPLE*) = c;
        if (TF(target, 0x28, TUPLE*))
            TF(TF(TF(target, 0x28, TUPLE*), 0x14, TUPLE*), 0, TUPLE*) = bl;
        else
            TF(target, 0x28, TUPLE*) = bl;
        TF(TF(target, 0x28, TUPLE*), 0x14, TUPLE*) = bl;
        TF(TF(target, 0x24, SSR_LABEL*), 0x3b, u32)++;
    }
    if (scope2) {
        TUPLE* h2 = scope2->u.sw.cases;
        TUPLE* c2 = TupSizeFreeList[0x20];
        if (c2) {
            TupSizeFreeList[0x20] = T_NEXT(c2);
        } else if ((c2 = TupSizeFreeList[0x21]) != 0) {
            TupSizeFreeList[0x21] = T_NEXT(c2);
        } else {
            c2 = (TUPLE*)getmem(0, 0x20);
            goto made_case2;
        }
        memset(c2, 0, 0x20);
    made_case2:
        c2->u.h.kind = TK_CASE;
        c2->u.cs.v0c = value;
        c2->u.cs.v10 = seh;
        c2->u.cs.label = target;
        c2->u.cs.sw = scope2;
        T_NEXT(c2) = h2;
        scope2->u.sw.cases = c2;
        {
            TUPLE* bl = TupSizeFreeList[0x18];
            if (bl) {
                TupSizeFreeList[0x18] = T_NEXT(bl);
            } else if ((bl = TupSizeFreeList[0x19]) != 0) {
                TupSizeFreeList[0x19] = T_NEXT(bl);
            } else {
                bl = (TUPLE*)getmem(0, 0x18);
                goto made_br2;
            }
            memset(bl, 0, 0x18);
        made_br2:
            bl->u.h.kind = TK_BRLIST;
            TF(bl, 0xc, TUPLE*) = c2;
            if (TF(target, 0x28, TUPLE*))
                TF(TF(TF(target, 0x28, TUPLE*), 0x14, TUPLE*), 0, TUPLE*) = bl;
            else
                TF(target, 0x28, TUPLE*) = bl;
            TF(TF(target, 0x28, TUPLE*), 0x14, TUPLE*) = bl;
            TF(TF(target, 0x24, SSR_LABEL*), 0x3b, u32)++;
        }
    }
have_case:
    if (T_KIND(t) == TK_BRANCH) {
    TupReplaceBranchTarget(t, L, 0);
    t->u.h.iflags |= 8;
    T_OP(t) = (T_OP(t) == 0x2c7) + 0x2c4;
    {
        TUPLE* m = TupSizeFreeList[0x34];
        if (m) {
            TupSizeFreeList[0x34] = T_NEXT(m);
        } else if ((m = TupSizeFreeList[0x35]) != 0) {
            TupSizeFreeList[0x35] = T_NEXT(m);
        } else {
            m = (TUPLE*)getmem(0, 0x34);
            goto made_ex;
        }
        memset(m, 0, 0x34);
    made_ex:
        m->u.h.iflags |= 1;
        m->u.h.kind = TK_EHINSTR;
        T_OP(m) = 0x2da;                             // OPSCOPEINDEX
        m->u.h.type = TY_I4;
        T_LINE(m) = (u16)LineOffset;
        T_PREV(m) = T_PREV(t);
        T_PREV(t) = m;
        T_NEXT(m) = t;
        T_NEXT(T_PREV(m)) = m;
        TF(m, 0x30, int) = value;
    }
    } else {
        cs->u.cs.v10 = value;
        TupReplaceSwitchCaseTarget(cs, 0, L);
    }
}

// 0x10c8c8c0 a scope exit (OPSCOPEEXIT, a switch tuple) whose default is `label`; inserted by `insert` at `where`
TUPLE* __fastcall ExceptMakeScopeExit(TUPINSERTFN insert, TUPLE* where, TUPLE* label)
{
    TUPLE* t = TupAlloc(TK_SWITCH);

    t->u.h.iflags |= 1;
    t->u.h.opcode = OPSCOPEEXIT;
    t->u.h.type = TY_I4;
    t->u.sw.deflt = label;
    t->u.sw.cases = 0;
    if (label)
        TupAddToBranchList(label, t);
    TupAppendSrcInstrMemRefRegs(t);
    if (insert)
        insert(where, t);
    t->u.ins.line = (u16)LineOffset;
    return t;
}

// 0x10c8c930 reset the per-function EH lowering state
void __fastcall WvmEHLoInit(void)
{
    WvmEHClauseCount = 0;
    WVM_eh_tail = 0;
    WVM_eh_head = 0;
    hiTry = SehDefaultTryLevel;
    CurTry = 0;
    stateStack = 0;
    if (Function->flags & 0x140000) {
        tryOpen = (int*)getmem(0, EH_StateCount * 4);
        memset(tryOpen, 0, EH_StateCount * 4);
    }
}

// 0x10c8c9a0 is state `target` an ancestor of (or equal to) state `state`?
int __fastcall WvmEhReachable(int state, int target)
{
    while (state > target) {
        EHINFO* e;
        for (e = EHInfo_Hash[state % 32]; e && (int)e->state != state; e = e->hashNext)
            ;
        state = e->parentState;
    }
    return target == state;
}

#define NEXT_INSTR(t) TupFindNextInstr(t)
#define T_TRYOF(t) TF(t, 0x24, TUPLE*)      // after WvmEhStatesToTryFaults the +0x24 of an instruction is the open fault try tuple

static EHINFO* ehinfo_lookup(int state)
{
    EHINFO* e;
    for (e = EHInfo_Hash[state % 32]; e && (int)e->state != state; e = e->hashNext)
        ;
    return e;
}

// 0x10c8c9e0 a fault (OPEHFAULT-style 0x2ec marker) that closes the try tuple `where` (edi) for state record `param`
__declspec(noinline) TUPLE* __fastcall WvmEhMakeFault(FUNC* f, TUPLE* where, TUPLE* param)
{
    TUPLE* t = TupAlloc(TK_EHINSTR);

    t->u.h.iflags |= 1;
    T_OP(t) = 0x2ec;
    t->u.h.type = TY_I4;
    T_LINE(t) = (u16)LineOffset;
    TF(t, 0x30, int*) = (int*)getmem(7, 0x18);
    TF(TF(t, 0x30, char*), 4, int*) = (int*)getmem(7, 0x44);
    TF(TF(TF(t, 0x30, char*), 4, char*), 0x34, TUPLE*) = param;
    TF(TF(TF(t, 0x30, char*), 4, char*), 0x1c, TUPLE*) = where;
    TF(TF(TF(where, 0x30, char*), 0xc, char*), 0x38, TUPLE*) = t;
    T_STATE(t) = T_STATE(where);
    return t;
}

// 0x10c8ca60 an OPEHTRY marker for a fault try of state `state`
__declspec(noinline) TUPLE* __fastcall WvmEhMakeTryForFault(int state)
{
    TUPLE* t = TupAlloc(TK_EHINSTR);

    t->u.h.iflags |= 1;
    T_OP(t) = 0x2df;
    t->u.h.type = TY_I4;
    T_LINE(t) = (u16)LineOffset;
    TF(t, 0x30, void*) = getmem(0, 0x18);
    TF(TF(t, 0x30, char*), 0xc, void*) = getmem(0, 0x4c);
    T_STATE(t) = state;
    return t;
}

// 0x10c8cac0 set (value != 0) / clear the destructor flag of state record e (eax) at `where`
__declspec(noinline) TUPLE* __fastcall WvmEhSetDtorFlag(EHINFO* e, int value, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* p;
    TUPLE* t;
    TUPLE* u;
    int cur;

    for (p = T_NEXT(EH_FIRST(e->funclet)); p && !T_ISINSTR(p); p = T_NEXT(p))
        ;
    cur = CurTry ? (int)CurTry->tuple : 0;     // [I]
    t = TupMakeInstr((value != 0) + 0x352, TY_I4, insert, where);
    T_STATE(t) = cur;
    u = TupMakeUnaryNoDst((value != 0) + 0x352, TY_I4, T_DST(t), insert, where);
    T_STATE(u) = cur;
    return T_PREV(u);
}

// 0x10c8cb50 close the fault try of `state` before `where`; returns the parent state
int __fastcall WvmEhCloseState(int state, TUPLE* where)
{
    EHINFO* e = ehinfo_lookup(state);
    EHTRY* d = e->tryDtor;

    if (d != 0 && !(e->kindFlags & 0x400)) {
        TUPLE* p = TupFindPrevLabelOrInstr(where);
        TUPLE* f;

        while (T_KIND(p) == TK_LABEL) {
            TUPLE* q;
            for (q = T_PREV(p); q; q = T_PREV(q))
                if (T_ISINSTR(q) || T_KIND(q) == TK_LABEL)
                    break;
            p = q;
        }
        if (T_LINE(p)) {
            LineOffset = T_LINE(p);
            LineNumber = Function->baseLine + LineOffset;
        }
        if (e->kindFlags & 0x2000) {
            int top = stateStack ? stateStack->state : -1;
            if (e->parentState < top) {
                WvmEhSetDtorFlag(e, 1, TupInsertAfter, p);
                return e->parentState;
            }
        }
        CurTry = CurTry->next;
        f = WvmEhMakeFault(0, (TUPLE*)CurTry, (TUPLE*)d);
        T_NEXT(f) = T_NEXT(p);
        T_NEXT(p) = f;
        T_PREV(f) = p;
        T_PREV(T_NEXT(f)) = f;
        tryOpen[state] = 0;
    }
    return e->parentState;
}

// 0x10c8cc70 move from state `from` (eax) to state `to` (ecx) at tuple t (edx): close the fault tries that are left,
// open (OPEHTRY for fault) the ones that are entered. Returns the innermost open try tuple, or 0.
TUPLE* __fastcall WvmEhStateChange(int from, TUPLE* t, int to)
{
    int s;

    if (WvmEhReachable(from, to)) {
        for (s = from; s != to; )
            s = WvmEhCloseState(s, t);
    } else {
        EHINFO* e;
        TUPLE* anchor = t;
        int c;

        for (s = from; s != to; ) {
            for (c = to; c > s; )
                c = ehinfo_lookup(c)->parentState;
            if (c == s)
                break;
            s = WvmEhCloseState(s, t);
        }
        if (s != to) {
            if (T_KIND(t) == TK_LABEL) {
                TUPLE* p;
                for (p = T_NEXT(t); p; p = T_NEXT(p))
                    if (T_ISINSTR(p))
                        break;
                if (p == 0) {
                    anchor = TupMakeExcept(0x274, 0x8000);     // placeholder instruction, removed below
                    T_NEXT(anchor) = T_NEXT(t);
                    T_NEXT(t) = anchor;
                    T_PREV(anchor) = t;
                    T_PREV(T_NEXT(anchor)) = anchor;
                } else
                    anchor = p;
            }
            e = get_ehinfo(to);
            c = e->state;
            while (c != s) {
                if (e->tryDtor != 0 && tryOpen[e->state] == 0 && !(e->kindFlags & 0x400)) {
                    TUPLE* nt = WvmEhMakeTryForFault(CurTry ? T_STATE(CurTry->tuple) : 0);
                    TRYNODE* n;
                    T_PREV(nt) = T_PREV(anchor);
                    T_PREV(anchor) = nt;
                    T_NEXT(nt) = anchor;
                    T_NEXT(T_PREV(nt)) = nt;
                    if (e->kindFlags & 0x2000)
                        WvmEhSetDtorFlag(e, 0, TupInsertBefore, nt);
                    tryOpen[e->state] = 1;
                    n = (TRYNODE*)getmem(7, 0xc);
                    n->next = CurTry;
                    n->tuple = nt;
                    CurTry = n;
                }
                c = e->parentState;
                if (c == -1)
                    break;
                e = ehinfo_lookup(c);
                c = e->state;
            }
            if (T_OP(anchor) == 0x274)
                TupRemove(anchor);
        }
    }
    return CurTry ? CurTry->tuple : 0;
}

// 0x10c8ce60 turn the EH state numbers of the instructions into fault try / fault markers (WVM EH lowering)
NOINL
void __fastcall WvmEhStatesToTryFaults(FUNC* f)
{
    TUPLE* t;
    TUPLE* next;
    TUPLE* end;
    int state = 0;              // uVar12
    int cur;                    // local_c: the state of the last instruction seen
    struct LNODE { struct LNODE* next; TUPLE* t; } *list = 0;
    TRYNODE* labels = 0;        // local_14: list of labels to check for splitting (alloca nodes {next, tuple})
    int curTry = 0;             // local_10

    WvmEhRealignClauses(f);
    WvmEhgSetUnknownEhState(f);
    if (f->flags & 0x40000)
        WvmEhgPropagateEhState(f);
    cur = -1;
    end = ((BLOCK*)f->fg->g.last)->end ? EH_END(f) : 0;
    t = T_NEXT(EH_FIRST(f));
    if (t != end) {
        do {
            next = T_NEXT(t);
            switch (T_OP(t)) {
            case 0x2f2: {
                TUPLE* nx;
                TUPLE* pv;
                for (nx = next; nx && !T_ISINSTR(nx); nx = T_NEXT(nx))
                    ;
                for (pv = T_PREV(t); pv && !T_ISINSTR(pv); pv = T_PREV(pv))
                    ;
                if (nx && pv && T_STATE(pv) != 0) {
                    struct LNODE* n = (struct LNODE*)_alloca(8);
                    n->next = list;
                    n->t = t;
                    list = n;
                }
                break;
            }
            case 0x2c6:
                TupFreeList(TF(t, 0x30, TUPLE*));
                TF(t, 0x30, TUPLE*) = 0;
                TupRemove(t);
                break;
            case 0x2e3:
                TupRemove(t);
                break;
            case 0x2db:
                T_STATE(t) = state;
                break;
            case 0x2df: {
                STATENODE* n;
                if (T_STATE(t) != cur && (f->flags & 0x40000) && T_STATE(t) != -2) {
                    curTry = (int)WvmEhStateChange(cur, t, T_STATE(t));
                    cur = T_STATE(t);
                }
                state = ((EHTRY*)T_AUX(t)->f0c)->state->parentState;
                n = (STATENODE*)getmem(7, 8);
                n->state = state;
                n->next = stateStack;
                stateStack = n;
                T_STATE(t) = curTry;
                state = curTry;
                break;
            }
            case 0x2e0: {
                STATENODE* n;
                TUPLE* p;
                state = ((EHINFO*)T_AUX(t)->f04)->parentState;
                n = (STATENODE*)getmem(7, 8);
                n->state = state;
                n->next = stateStack;
                T_STATE(t) = curTry;
                for (p = T_NEXT(t); p && !T_ISINSTR(p); p = T_NEXT(p))
                    ;
                while (T_OP(p) == 0x2c6)
                    for (p = T_NEXT(p); p && !T_ISINSTR(p); p = T_NEXT(p))
                        ;
                stateStack = n;
                T_STATE(p) = curTry;
                for (p = T_NEXT(p); p && !T_ISINSTR(p); p = T_NEXT(p))
                    ;
                next = T_NEXT(p);
                T_STATE(p) = curTry;
                state = curTry;
                break;
            }
            default:
                if (T_ISINSTR(t)) {
                    if (T_STATE(t) != cur && (f->flags & 0x40000) && T_STATE(t) != -2) {
                        state = (int)WvmEhStateChange(cur, t, T_STATE(t));
                        cur = T_STATE(t);
                        curTry = state;
                    }
                    T_STATE(t) = state;
                    if (T_OP(t) == 0x2e1 || T_OP(t) == 0x2eb) {
                        TUPLE* p;
                        stateStack = stateStack->next;
                        T_STATE(t) = state;
                        for (p = T_NEXT(t); p && !T_ISINSTR(p); p = T_NEXT(p))
                            ;
                        next = T_NEXT(p);
                        T_STATE(p) = state;
                    }
                }
                break;
            }
            t = next;
        } while (next != end);
        if (cur != -1) {
            TUPLE* p;
            for (p = T_PREV(EH_END(f)); p; p = T_PREV(p))
                if (T_ISINSTR(p) || T_KIND(p) == TK_LABEL)
                    break;
            WvmEhStateChange(cur, p, -1);
        }
    }
    {
        int again;
        do {
            struct LNODE* l;
            again = 0;
            for (l = list; l; l = l->next) {
                TUPLE* lab = l->t;
                TUPLE* p = lab;
                int st;
                TUPLE* br;
                struct { struct { void* next; void* x; void* y; TUPLE* tuple; }* x; } * dummy = 0;
                void** bl;
                (void)dummy;
                for (p = T_PREV(lab); p && !T_ISINSTR(p); p = T_PREV(p))
                    ;
                while (T_OP(p) == 0x2db)
                    for (p = T_PREV(p); p && !T_ISINSTR(p); p = T_PREV(p))
                        ;
                st = T_STATE(p);
                for (bl = (void**)TF(lab, 0x28, void*); bl && st; bl = (void**)*bl) {
                    br = (TUPLE*)bl[3];
                    if (T_KIND(br) == TK_CASE)
                        br = TF(br, 0x18, TUPLE*);
                    if (T_OP(br) != 0x2c6 && T_OP(br) != 0x2c5) {
                        TUPLE* s;
                        for (s = T_TRYOF(br); s; s = T_TRYOF(s))
                            if (s == (TUPLE*)st)
                                break;
                        if (s == 0 || s != (TUPLE*)st) {
                            WvmSplitTryFault(br, (TUPLE*)bl, lab);
                            again = 1;
                            p = TupFindPrevInstr(br);
                            while (T_OP(p) == 0x2db)
                                for (p = T_PREV(p); p && !T_ISINSTR(p); p = T_PREV(p))
                                    ;
                            st = T_STATE(p);
                        }
                    }
                }
            }
        } while (again);
    }
}
INL

// 0x10c8d2a0 regs: first ecx, before edx, after eax. Move the code from `before` up to `first` behind `after`.
static __forceinline void WvmEhMoveCodeOutInl(TUPLE* first, TUPLE* before, TUPLE* after)
{
    TUPLE* l = T_NEXT(after);
    TUPLE* q = T_PREV(first);
    TUPLE* p;

    for (p = q; p && !T_ISINSTR(p) && T_KIND(p) != TK_LABEL; p = T_PREV(p))
        ;
    if (T_PREV(before))
        T_NEXT(T_PREV(before)) = T_NEXT(q);
    if (T_NEXT(q))
        T_PREV(T_NEXT(q)) = T_PREV(before);
    T_PREV(before) = T_PREV(l);
    T_PREV(l) = q;
    T_NEXT(q) = l;
    T_NEXT(T_PREV(before)) = before;
}

__declspec(noinline) void __fastcall WvmEhMoveCodeOut(TUPLE* first, TUPLE* before, TUPLE* after)
{
    WvmEhMoveCodeOutInl(first, before, after);
}

// the first instruction or label after t
static __forceinline TUPLE* WvmEhNextInstrOrLabel(TUPLE* t)
{
    for (t = T_NEXT(t); t && !T_ISINSTR(t) && T_KIND(t) != TK_LABEL; t = T_NEXT(t))
        ;
    return t;
}

// 0x10c8d2f0 make sure each catch / finally block sits right after the try it belongs to
void __fastcall WvmEhRealignClauses(FUNC* f)
{
    TUPLE* t;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = T_NEXT(t)) {
        if (T_OP(t) == 0x2df) {
            EHTRY* tr = (EHTRY*)T_AUX(t)->f0c;
            TUPLE* h = WvmEhNextInstrOrLabel(tr->scopeExit);
            if (tr->finally != 0) {
                TUPLE* lab = tr->finally->label->tuple;
                if (h != lab)
                    WvmEhMoveCodeOut(lab, h, tr->finally->scopeExit);
            } else {
                EHCATCH* c = tr->catches;
                EHCATCH* lc = c;
                TUPLE* after;
                while (lc->next)
                    lc = lc->next;
                after = lc->scopeExit;
                do {
                    TUPLE* lab = c->label->tuple;
                    if (h != lab)
                        WvmEhMoveCodeOutInl(lab, h, after);
                    if (c->next)
                        h = WvmEhNextInstrOrLabel(c->scopeExit);
                    c = c->next;
                } while (c);
            }
        }
    }
}

// 0x10c8d420 split the try fault so branch `br` (a branch into `lab`'s state, branch-list node `node`) is covered:
// makes a new OPEHTRY 0x2df for the outer state, re-stamps the states of the tuples between, and repositions
// the fault. Loops up through the enclosing tries until the branch's state is reached.
void __fastcall WvmSplitTryFault(TUPLE* tryT, TUPLE* br, TUPLE* lab)
{
    for (;;) {
        TUPLE* flt = TF(TF(TF(tryT, 0x30, char*), 0xc, char*), 0x38, TUPLE*);
        int st = T_STATE(tryT);
        TUPLE* nt;
        TUPLE* p;
        TUPLE* a;
        TUPLE* b;

        nt = TupSizeFreeList[0x34];
        if (nt) {
            TupSizeFreeList[0x34] = nt->u.h.next;
        } else if ((nt = TupSizeFreeList[0x35]) != 0) {
            TupSizeFreeList[0x35] = nt->u.h.next;
        } else {
            nt = (TUPLE*)getmem(0, 0x34);
            goto made;
        }
        memset(nt, 0, 0x34);
    made:
        nt->u.h.kind = TK_EHINSTR;
        nt->u.h.iflags |= 1;
        T_LINE(nt) = (u16)LineOffset;
        T_OP(nt) = 0x2df;
        nt->u.h.type = TY_I4;
        TF(nt, 0x30, void*) = getmem(0, 0x18);
        TF(TF(nt, 0x30, char*), 0xc, void*) = getmem(0, 0x4c);
        T_STATE(nt) = st;
        flt = WvmEhMakeFault(TF(TF(TF(flt, 0x30, char*), 4, char*), 0x1c, FUNC*), TF(TF(TF(flt, 0x30, char*), 4, char*), 0x34, TUPLE*), TF(TF(TF(flt, 0x30, char*), 4, char*), 0x34, TUPLE*));
        for (p = T_PREV(lab); p != tryT; p = T_PREV(p)) {
            if (T_OP(p) == 0x2ec) {
                T_STATE(p) = (int)nt;
                p = TF(TF(TF(p, 0x30, char*), 4, char*), 0x1c, TUPLE*);
            }
            if (T_ISINSTR(p))
                T_STATE(p) = (int)nt;
        }
        // nt goes before tryT; tryT is unlinked and relinked after the (new) fault; the new fault after the old position
        T_PREV(nt) = T_PREV(tryT);
        T_PREV(tryT) = nt;
        T_NEXT(nt) = tryT;
        T_NEXT(T_PREV(nt)) = nt;
        if (T_PREV(tryT))
            T_NEXT(T_PREV(tryT)) = T_NEXT(tryT);
        if (T_NEXT(tryT))
            T_PREV(T_NEXT(tryT)) = T_PREV(tryT);
        T_PREV(tryT) = 0;
        T_NEXT(tryT) = 0;
        a = TupFindNextInstr(flt);
        T_PREV(tryT) = T_PREV(a);
        T_PREV(a) = tryT;
        T_NEXT(tryT) = a;
        T_NEXT(T_PREV(tryT)) = tryT;
        b = TupFindPrevInstr(flt);
        T_NEXT(flt) = T_NEXT(b);
        T_NEXT(b) = flt;
        T_PREV(flt) = b;
        T_PREV(T_NEXT(flt)) = flt;
        tryT = (TUPLE*)T_STATE(tryT);
        if (tryT == 0)
            return;
        {
            TUPLE* s = T_TRYOF(lab);
            if (s == 0)
                continue;
            for (; s; s = T_TRYOF(s))
                if (s == tryT)
                    return;
        }
    }
}

// 0x10c8d5b0 every instruction and label starts with the state "unknown" (-2)
void __fastcall WvmEhgSetUnknownEhState(FUNC* f)
{
    TUPLE* t;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = T_NEXT(t)) {
        if (T_ISINSTR(t))
            T_STATE(t) = -2;
        if (T_KIND(t) == TK_LABEL)
            LBL_STATE(T_LABEL(t)) = -2;
    }
}

// 0x10c8d5e0 propagate the known EH states over the control flow until nothing changes
void __fastcall WvmEhgPropagateEhState(FUNC* f)
{
    TUPLE* t;
    int changed;
    int st = -1;

    WvmEhgPropagateEhStateTup((TUPLE*)st, ((BLOCK*)f->fg->g.first)->first);   // [I] seed: state -1 at entry
    do {
        changed = 0;
        for (t = ((BLOCK*)f->fg->g.first)->first; t; t = T_NEXT(t)) {
            switch (T_OP(t)) {
            case 0x2dc:
                T_OP(t) = 0x2e3;
                if (st != -2 && WvmEhgPropagateEhStateTup((TUPLE*)((EHTRY*)T_AUX(t)->f0c)->state->state, t))
                    changed = 1;
                break;
            case 0x2e3:
                if (st != -2 && WvmEhgPropagateEhStateTup((TUPLE*)TF(T_AUX(t), 8, int), t))   // [I]
                    changed = 1;
                break;
            case 0x2df: case 0x2e0: case 0x2e1: case 0x2e8: case 0x2e9: case 0x2eb: case 0x2ed: case 0x2ee:
                if (WvmEhgPropagateEhStateTup((TUPLE*)((EHTRY*)T_AUX(t)->f0c)->state, t))
                    changed = 1;
                break;
            default:
                if (T_KIND(t) == TK_LABEL) {
                    TUPLE* n;
                    TUPLE* b;
                    for (n = T_NEXT(t); n && !T_ISINSTR(n); n = T_NEXT(n))
                        ;
                    while (T_OP(n) == 0x2c6)
                        for (n = T_NEXT(n); n && !T_ISINSTR(n); n = T_NEXT(n))
                            ;
                    switch (T_OP(n)) {
                    case 0x2df: case 0x2e0: case 0x2e1: case 0x2e3: case 0x2e8: case 0x2e9: case 0x2eb:
                    case 0x2ed: case 0x2ee:
                        break;
                    default:
                        st = T_STATE(n);
                        for (b = (TUPLE*)TF(t, 0x28, void*); b; b = (TUPLE*)*(void**)b) {
                            TUPLE* br = ((TUPLE**)b)[3];
                            if (T_KIND(br) == TK_CASE)
                                br = TF(br, 0x18, TUPLE*);
                            if (T_OP(br) != 0x2c6 && T_STATE(br) > st)
                                st = T_STATE(br);
                        }
                        if (st != -2 && WvmEhgPropagateEhStateTup(0, t))
                            changed = 1;
                        break;
                    }
                }
                break;
            }
        }
    } while (changed);
}

// 0x10c8d780 stamp `state` (eax) on t and its fall-through successors until one already has an equal or higher state;
// returns whether anything changed
int __fastcall WvmEhgPropagateEhStateTup(TUPLE* sref, TUPLE* t)
{
    int state = (int)sref;
    int changed = 0;

    for (; t; t = T_NEXT(t)) {
        if (T_ISINSTR(t)) {
            if (T_OP(t) == 0x2e3 || T_OP(t) == 0x2dc)
                state = TF(T_AUX(t), 8, int);
            if (T_STATE(t) != state) {
                if (T_STATE(t) > state)
                    return changed;
                T_STATE(t) = state;
                changed = 1;
            }
            if (!TupHasFallThrough(t))
                return changed;
        }
    }
    return changed;
}

// 0x10c8d7e0 give each return its own stub: all returns of a void function branch to one OPRET-like tuple (0x37b)
// at the end; otherwise a return-value variable is made, each stub's value copy goes there, and the stub branches
// to the common return (0x408 = branch)
void __fastcall WvmEhCreateRetStubs(RETSTUB* first, FUNC* f, RETSTUB* stubs)
{
    TUPLE* L;

    if (stubs->tuple->u.h.type == (short)0x8000) {
        if (first == 0) {
            TUPLE* ex = TupFindPrevLabelOrInstr(((BLOCK*)f->fg->g.last)->end);
            TUPLE* r;
            L = TupFindOrMakeAnAdjacentLabel(ex);
            r = TupAlloc(TK_INSTR);
            r->u.h.iflags |= 1;
            T_OP(r) = 0x37b;
            r->u.h.type = (short)0x8000;
            TupAppendSrcInstrMemRefRegs(r);
            T_NEXT(r) = T_NEXT(L);
            T_NEXT(L) = r;
            T_PREV(r) = L;
            T_PREV(T_NEXT(r)) = r;
            T_LINE(r) = (u16)LineOffset;
            L = TupFindOrMakeAnAdjacentLabel(r);
        } else
            L = TupFindOrMakeAnAdjacentLabel(TupFindPrevLabelOrInstr(first->tuple));
        for (; stubs; stubs = stubs->next) {
            TUPLE* nx;
            for (nx = T_NEXT(stubs->tuple); nx && !T_ISINSTR(nx); nx = T_NEXT(nx))
                ;
            TupReplaceBranchTarget(nx, L, 0);
            TupRemove(stubs->tuple);
        }
        return;
    } else {
        void* sig = WvmGetNontrivialRetTypeFromSig(TF(stubs->tuple, 0x28, SSR*));   // [I] arg
        SYM* rs = newnametab(Symtab, 0, stubs->tuple->u.h.type & 0xfff, 1, 0, 4, 0, 0);
        TUPLE* rv;
        TUPLE* anchor;
        TUPLE* r;
        RETSTUB* s;

        SYM* v;
        TUPLE* mv;

        TF(rs, 0x4f, void*) = sig;
        if (sig)
            TF(rs, 0x20, u32) |= 0x2000000;
        v = (SYM*)SymMakeUserVar((SSR*)rs);
        for (anchor = T_PREV(((BLOCK*)f->fg->g.last)->end); anchor; anchor = T_PREV(anchor))
            if (T_ISINSTR(anchor) || T_KIND(anchor) == TK_LABEL)
                break;
        if (T_ISINSTR(anchor)) {
            SSR_LABEL* nl = (SSR_LABEL*)newlabel();
            TUPLE* lt = TupAlloc(TK_LABEL);
            T_OP(lt) = 0x2f2;
            T_LABEL(lt) = nl;
            TF(nl, 0x33, TUPLE*) = lt;
            T_LINE(lt) = 0;
            T_NEXT(lt) = T_NEXT(anchor);
            T_NEXT(anchor) = lt;
            T_PREV(lt) = anchor;
            T_PREV(T_NEXT(lt)) = lt;
            anchor = lt;
        }
        r = TupAlloc(TK_INSTR);
        r->u.h.iflags |= 1;
        T_OP(r) = 0x37b;
        r->u.h.type = TF(v, 0x10, u16);
        TupAppendSrcInstrMemRefRegs(r);
        T_NEXT(r) = T_NEXT(anchor);
        T_NEXT(anchor) = r;
        T_PREV(r) = anchor;
        T_PREV(T_NEXT(r)) = r;
        T_LINE(r) = (u16)LineOffset;
        // the return value is read from the variable at the common return
        mv = TupMakeUnaryNoDst((v->kind != 5) ? 0x322 : 0x32f, TF(v, 0x10, u16), TupMakeSym(SymExtractOpcode[v->kind], TF(v, 0x10, u16), v),
                               TupInsertAfter, anchor);
        (void)mv;
        for (s = stubs; s; s = s->next) {
            TUPLE* st = s->tuple;
            TUPLE* prev;
            TUPLE* nx;
            for (prev = T_PREV(st); prev && !T_ISINSTR(prev) && T_KIND(prev) != TK_LABEL; prev = T_PREV(prev))
                ;
            for (nx = T_NEXT(st); nx && !T_ISINSTR(nx) && T_KIND(nx) != TK_LABEL; nx = T_NEXT(nx))
                ;
            if (v->kind == 5) {
                if (T_OP(prev) == 0x32f)
                    TupRemove(prev);
                else
                    TupMakeUnaryNoDst(0x335, st->u.h.type, TupMakeSym(OPLOCAL, TF(v, 0x10, u16), v), TupInsertAfter, prev);
            } else {
                if (T_OP(prev) == 0x322)
                    TupRemove(prev);
                else
                    TupMakeUnaryNoDst(0x328, st->u.h.type, TupMakeSym(SymExtractOpcode[v->kind], TF(v, 0x10, u16), v),
                                      TupInsertAfter, prev);
            }
            TupRemove(st);
            if (T_OP(nx) == 0x408)
                TupReplaceBranchTarget(anchor, nx, 0);
            else
                TupMakeBranch(0x408, 0, nx, 0, 0, TupInsertBefore, nx);
        }
    }
}
INL
