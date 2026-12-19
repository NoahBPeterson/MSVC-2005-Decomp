// c2.dll sse.obj (F:\SP\vctools\compiler\utc\src\P2\sse.c): x87 -> SSE conversion of float/double code.
// SseFloatToXmm decides, per expression tree of floating-point tuples, whether the tree can be computed in XMM
// registers: SseInitTup marks candidate tuples, SseBuildExprList groups them into trees (EXPRTREE), SseTypeExpr
// classifies each tree (state 0 undecided, 1 stay x87, 2 convert, 3 forced x87), SseFindNearbyMix bumps counters for
// trees interleaved with others, SseMarkXfyTup propagates the decision to the tuples, and SseXfyTup / SseDoXfyTup
// rewrite the operand types (0x5000 float class -> 0xe000 xmm class) and insert OPCONVERT (0x291) tuples where a
// value crosses between the two. SsePeep turns x87-zero compares into xmm forms; SseElimIntrinConverts removes
// float->xmm->float round trips around the sqrt/abs-like intrinsics (0x10/0x11, 0x5c/0x5d, 0xc4/0xe8).
// First draft (see sse.md): functions in original address order, each with its VA.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4005 4146 4057 4100)
#define ICE_FILE C2_SRCDIR L"sse.c"
// c2 calls every helper of the module out of line (no inlining in sse.obj).
#pragma inline_depth(0)

// ---- c2.h: callees in other modules and globals (sse.obj .data / .bss)

// raw field access (the TUPLE/SYM views do not name every byte sse.obj touches)
#define XB(p, off)  (*(u8*)((char*)(p) + (off)))
#define XH(p, off)  (*(u16*)((char*)(p) + (off)))
#define XW(p, off)  (*(int*)((char*)(p) + (off)))
#define XP(p, off)  (*(void**)((char*)(p) + (off)))
#define XT(p, off)  (*(TUPLE**)((char*)(p) + (off)))
#define XS(p, off)  (*(SYM**)((char*)(p) + (off)))
#define T_KINDB(t)  XB(t, 8)
#define T_FLAGS9(t) XB(t, 9)
#define T_TYH(t)    XH(t, 10)
#define T_OPW(t)    XW(t, 4)
#define T_SRC1(t)   XT(t, 0x28)
#define T_SRC2(t)   XT(t, 0x2c)
#define T_LSYM(t)   XS(t, 0x18)
#define IS_INSTR(t) ((T_FLAGS9(t) & 1) != 0)
#define KIND_BIT(k) (1 << (k))
#define FLCLASS(ty) ((u16)(ty) & 0xf000)
#define XMM_FIX(h)  (((h) & 0xfff) | 0xe000)

// 10c654d0: convert the float tuples of f to XMM form where profitable
void __fastcall SseFloatToXmm(FUNC* f)
{
    EXPRTREE* chain;
    EXPRTREE* e;
    int ok;
    int mode3;

    if (!(XB(f, 0xac) & 0x20))
        return;
    if (!SseInitTup(f))
        return;
    if (Globopt_flag && !FWvmSafe && !(XW(*(void**)f, 0x20) & 0x2400) && !(XB(*(void**)f, 0x50) & 4))
        ok = (MscInlineAsmAssumesCallingConvention(f, *(SSR**)f) == 0);
    else
        ok = 0;
    chain = SseBuildExprList(f, ok);
    mode3 = (XW(Module, 0x450) == 3);
    for (e = ExprList->first; e; e = e->next)
        SseTypeExpr(e, ok, mode3, 0);
    if (Globopt_flag && !FWvmSafe)
        SseFindNearbyMix();
    SseMarkXfyTup(f, chain);
    if (!((XW(CurFunc, 0x1c) >> 12) & 1))
        SseElimIntrinConverts(f);
    SseXfyTup(f);
    freemem(7);
}

// 10c655c0: reset the per-tuple marks of f and note which float instructions are candidates
int __fastcall SseInitTup(FUNC* f)
{
    TUPLE* t;
    int mode = (XW(Module, 0x450) == 3);
    int any = 0;

    t = ((BLOCK*)f->fg->g.first)->first;
    ExprList = 0;
    NumToExpr = 0;
    SymList = 0;
    for (; t; t = *(TUPLE**)t) {
        TUPLE* opr;
        int second;

        if (!IS_INSTR(t))
            continue;
        XB(t, 0x1c) = 0;
        XB(t, 0x1d) = 0;
        second = 0;
        // walk the destination (+0x2c) first, then the source list (+0x28)
        for (opr = (TUPLE*)XP(t, 0x2c); ; opr = *(TUPLE**)opr) {
            if (!opr) {
                if (second++)
                    break;
                opr = (TUPLE*)XP(t, 0x28);
                if (!opr)
                    break;
            }
            if (FLCLASS(T_TYH(opr)) == 0x5000 && ((T_TYH(opr) & 0xfff) == 4 || mode)) {
                XB(t, 0x1d) = 1;
                if (KIND_BIT(T_KINDB(opr)) & 6)
                    XW(T_LSYM(opr), 0x34) = 0;
                any = 1;
            }
        }
        if (T_KINDB(t) == 0xf && FLCLASS(T_TYH(t)) == 0x5000 && XB(T_SRC1(t), 8) == 4) {
            SYM* s = (SYM*)XP(T_SRC1(t), 0x18);

            if (s != 0 && (XW(s, 0x37) & 0x4000) && (XB(s, 0x8e) & 0x10)) {
                XB(t, 0x1d) = 1;
                any = 1;
            }
        }
    }
    return any;
}

// 10c656d0: group the marked float tuples of f into expression trees; with `mix` also chain the 0x2a1 trees
EXPRTREE* __fastcall SseBuildExprList(FUNC* f, int mix)
{
    EXPRLIST* l = (EXPRLIST*)getmem(7, 8);
    TUPLE* t;
    int num = 0;
    int marker = 0;
    EXPRTREE* chain = 0;

    l->first = 0;
    l->last = 0;
    ExprList = l;
    for (t = ((BLOCK*)f->fg->g.last)->end; t; t = (TUPLE*)XP(t, 0x10)) {
        if (T_KINDB(t) == 0x1a) {
            marker = XW(t, 0x20);
        } else if (IS_INSTR(t) && XB(t, 0x1d) && !XB(t, 0x1c)) {
            EXPRTREE* e = (EXPRTREE*)getmem(7, 0x20);

            e->state = 0;
            if (!l->first)
                l->first = e;
            else
                l->last->next = e;
            l->last = e;
            e->num = num;
            e->marker = marker;
            SseAddSym((TUPLE*)XP(t, 0x2c), 1, num);
            num++;
            SseExprSearch(t, e, 1);
            if (mix && T_OPW(t) == 0x2a1) {
                e->link = chain;
                chain = e;
            }
        }
    }
    if (Globopt_flag && !FWvmSafe) {
        EXPRTREE* e;
        NumToExpr = (EXPRTREE**)getmem(7, num * 4);
        for (e = ExprList->first; e; e = e->next)
            NumToExpr[e->num] = e;
    }
    return chain;
}

// 10c65800: add t to tree e and recurse into the single-use operand chains; top = record the symbol uses
void __fastcall SseExprSearch(TUPLE* t, EXPRTREE* e, int top)
{
    EXPRTUP* n = (EXPRTUP*)getmem(7, 8);
    TUPLE* opr;

    n->t = t;
    n->next = e->tups;
    e->tups = n;
    XB(t, 0x1c) = 1;
    if (T_KINDB(t) == 0xf)
        return;
    if (T_OPW(t) == 0x291 && XW(Module, 0x450) == 2 && XH(T_SRC1(t), 10) == 0x5008) {
        e->state = 1;
        return;
    }
    for (opr = T_SRC1(t); opr; opr = *(TUPLE**)opr) {
        u8 k;
        TUPLE* def;

        if (FLCLASS(T_TYH(opr)) == 0x5000 && (KIND_BIT(T_KINDB(opr)) & 0x7e) && (XB(opr, 0x14) & 0x40))
            e->state = 1;
        if (FLCLASS(T_TYH(opr)) == 0x5000 || (top == 0 && !(XB(opr, 0x14) & 0x20))) {
            k = T_KINDB(opr);
            if ((KIND_BIT(k) & 6) && (def = (TUPLE*)XP(T_LSYM(opr), 0x14)) != 0) {
                SseExprSearch(def, e, top);
            } else if (top) {
                SseAddSym(opr, 0, e->num);
            }
        }
    }
}

// 10c658f0: for syms used by several trees close together, count the mixed neighbours
void __fastcall SseFindNearbyMix(void)
{
    SYM* s;

    for (s = SymList; s; s = XS(s, 0x30)) {
        SSESYMUSE* u;

        for (u = (SSESYMUSE*)XP(s, 0x34); u; u = u->next) {
            EXPRTREE* a;

            if (u->flags & 1) {
                SSESYMUSE* v;
                int num = u->num;

                a = NumToExpr[num];
                for (v = u->next; v && (v->flags & 2) && (unsigned)(num - v->num) <= 0xa
                     && NumToExpr[v->num]->marker == a->marker; v = v->next) {
                    EXPRTREE* b = NumToExpr[v->num];

                    a->near1++;
                    b->near1++;
                    if ((a->state == 1 || b->state == 1) && a->state != b->state) {
                        a->near2++;
                        b->near2++;
                    }
                }
            }
        }
    }
}

// 10c659a0: propagate each tree's decision to its tuples (+0x1c = keep x87); chain = the 0x2a1 trees
void __fastcall SseMarkXfyTup(FUNC* f, EXPRTREE* chain)
{
    EXPRTREE* e;
    EXPRTREE* c;

    for (e = ExprList->first; e; e = e->next) {
        EXPRTUP* n;
        int keep = (e->state != 1);

        if (keep && e->state == 0 && e->near1 == e->near2 && e->near1 > 0) {
            keep = 0;
            e->state = 1;
        }
        for (n = e->tups; n; n = n->next)
            XB(n->t, 0x1c) = (u8)keep;
    }
    if (!chain)
        return;
    for (c = chain; c; c = c->link) {
        if (c->state == 1) {
            // one of the 0x2a1 trees stays x87: all of them do
            for (c = chain; c; c = c->link) {
                if (c->state != 1) {
                    EXPRTUP* n;

                    c->state = 1;
                    for (n = c->tups; n; n = n->next)
                        XB(n->t, 0x1c) = 0;
                }
            }
            return;
        }
    }
    XB(*(void**)f, 0x8e) |= 0x10;
}

// 10c65a50: rewrite the operand and result types of t to xmm; all = also retype integer-class operands
void __fastcall SseDoXfyTup(TUPLE* t, int all)
{
    TUPLE* opr;
    TUPLE* dst;

    if (T_KINDB(t) != 0xf) {
        for (opr = T_SRC1(t); opr; opr = *(TUPLE**)opr) {
            if (FLCLASS(T_TYH(opr)) == 0x5000) {
                TUPLE* def;

                SseRetypeOpr(opr, 0xe);
                if ((KIND_BIT(T_KINDB(opr)) & 6) && (def = (TUPLE*)XP(T_LSYM(opr), 0x14)) != 0
                    && FLCLASS(T_TYH(def)) == 0x5000)
                    SseInsertConvert(t, opr);
            } else if ((KIND_BIT(T_TYH(t) >> 12) & 0x1e) && all && T_OPW(t) != 0x291 && T_KINDB(opr) != 7) {
                SseRetypeOpr(opr, 0xf);
            }
        }
    }
    dst = T_SRC2(t);
    if (dst) {
        if (T_OPW(t) == 0x2b6) {
            T_TYH(t) = XMM_FIX(T_TYH(t));
        } else if (FLCLASS(T_TYH(dst)) == 0x5000) {
            if (T_OPW(t) != 0x28a || T_KINDB(TupFindUseSym(t, T_LSYM(dst), 0)) == 0x13)
                T_TYH(t) = SseRetypeOpr(dst, 0xe);
        } else if ((KIND_BIT(T_TYH(t) >> 12) & 0x1e) && all) {
            T_TYH(t) = SseRetypeOpr(dst, 0xf);
        }
    } else if (T_OPW(t) == 0x2a1) {
        T_TYH(t) = XMM_FIX(T_TYH(t));
    }
    if (T_KINDB(t) == 0xf && FLCLASS(T_TYH(t)) == 0x5000 && XB(T_SRC1(t), 8) == 4) {
        void* s = XP(T_SRC1(t), 0x18);
        if (s && (XW(s, 0x37) & 0x4000) && (XB(s, 0x8e) & 0x10))
            T_TYH(t) = XMM_FIX(T_TYH(t));
    }
}

// 10c65bf0: retype every marked tuple of f
void __fastcall SseXfyTup(FUNC* f)
{
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first;
    TUPLE* next;

    while (t) {
        next = *(TUPLE**)t;
        if (IS_INSTR(t) && XB(t, 0x1c))
            SseDoXfyTup(t, 0);
        t = next;
    }
}

// 10c65c20: give leaf opr the type class cls (size kept); sym operands get an equivalent sym of the new type
u16 __fastcall SseRetypeOpr(TUPLE* opr, u16 cls)
{
    u16 ty = (u16)((T_TYH(opr) & 0xfff) | (cls << 12));

    T_TYH(opr) = ty;
    if (KIND_BIT(T_KINDB(opr)) & 6) {
        if (T_KINDB(opr) == 1 && XB(T_LSYM(opr), 4) == 3 && XP(T_LSYM(opr), 0x14)) {
            XH(T_LSYM(opr), 0x10) = ty;
            XH(XP(opr, 0x1c), 0x10) = ty;
            return ty;
        }
        T_LSYM(opr) = SymMakeEquiv(T_LSYM(opr), ty, ty & 0xfff, 0);
    }
    return ty;
}

// 10c65c90: operand opr of t is defined by an x87 tuple: put the value through a fresh temp and an OPCONVERT
void __fastcall SseInsertConvert(TUPLE* t, TUPLE* opr)
{
    TUPLE* def = (TUPLE*)XP(T_LSYM(opr), 0x14);
    TUPLE* olddst = T_SRC2(def);
    TY dty = XH(olddst, 10);
    SYM* tmp = SymMakeTmpReg(dty);
    TUPLE* nd = TupAlloc(1);
    TUPLE* cv;
    SYM* s;
    SYM* p;

    T_OPW(nd) = 0x279;
    T_TYH(nd) = dty;
    T_LSYM(nd) = tmp;
    XS(nd, 0x1c) = tmp;
    TupReplaceDst(def, olddst, nd);
    XP(T_LSYM(nd), 0x14) = def;
    if (FLCLASS(T_TYH(opr)) == 0x5000) {
        cv = TupMakeUnary(0x291, T_TYH(opr), opr, nd, TupInsertBefore, t);
        XH(cv, 0x14) = XH(t, 0x14);
    } else {
        cv = TupMakeUnary(0x291, T_TYH(opr), opr, nd, TupInsertAfter, def);
        XH(cv, 0x14) = XH(def, 0x14);
    }
    s = T_LSYM(opr);
    p = (SYM*)XP(s, 8);
    if (XW(p, 0xc) == 0) {
        XP(s, 0x14) = cv;
        return;
    }
    for (; p; p = (SYM*)XP(p, 0xc)) {
        if (p == s || (XW(p, 0x24) < XW(s, 0x20) + XW(s, 0x24) && XW(s, 0x24) < XW(p, 0x20) + XW(p, 0x24)))
            XP(p, 0x14) = cv;
    }
}

// 10c65d90: record that tree `num` defines (isDef) or uses the float temp opr (global optimizer only).
// modules.h names the parameters (num, isDef); c2's real 14.00 order is the reverse (isDef is pushed last).
void __fastcall SseAddSym(TUPLE* opr, int isDef, unsigned num)
{
    SYM* s;
    SSESYMUSE* u;

    if (!opr || FLCLASS(T_TYH(opr)) != 0x5000)
        return;
    if (!(KIND_BIT(T_KINDB(opr)) & 6))
        return;
    s = T_LSYM(opr);
    if (XP(s, 0x14) != 0)
        return;
    if (TyAttrTab[TyGetIndex(XH(s, 0x10))][0] == 0 || !Globopt_flag || FWvmSafe)
        return;
    if (XW(s, 0x34) == 0) {
        XS(s, 0x30) = SymList;
        SymList = s;
    }
    u = (SSESYMUSE*)getmem(7, 0xc);
    u->next = (SSESYMUSE*)XP(s, 0x34);
    XP(s, 0x34) = u;
    u->num = num;
    u->flags = (isDef == 0) + 1;
}

// 10c65e30: rewrite xmm compare/sub-with-zero tuples (opcodes 0x125 / 0x189) against the x87 zero constant
void __fastcall SsePeep(FUNC* f)
{
    TUPLE* t;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = *(TUPLE**)t) {
        unsigned op = T_OPW(t);
        u16 size;
        TUPLE* a;
        TUPLE* b;

        if (!(op <= 0x189 && (op == 0x189 || op == 0x125) && FLCLASS(T_TYH(t)) == 0xe000))
            continue;
        size = T_TYH(t) & 0xfff;
        if (size > 8)
            continue;
        a = T_SRC1(t);
        if ((XH(a, 10) & 0xfff) != size)
            continue;
        b = T_SRC2(t);
        if ((XH(b, 10) & 0xfff) != size)
            continue;
        if (T_KINDB(a) == 2) {
            void* gs = XP(a, 0x18);
            void* base = *(void**)XP(gs, 8);
            u8* fv;

            if (base && (XB(base, 0x20) & 0x80) && (XW(base, 0x37) & 0x1c000) == 0x10000
                && (fv = (u8*)MscFindFloatValue((SSR*)base, XW(gs, 0x20), XW(gs, 0x24))) != 0) {
                if (memcmp(fv, &Flzero, 10) == 0) {
                    T_OPW(t) = 0x140;
                    T_TYH(t) = 0xd010;
                    XH(b, 10) = 0xd010;
                    XP(b, 0x18) = XP(b, 0x1c) = XP(XP(b, 0x1c), 8);
                    TupReplaceSrc(t, a, b);
                    TupAppendSrc(t, b);
                }
            }
        } else if (T_KINDB(a) == 1 && T_KINDB(b) == 1) {
            XH(t, 10) = 0xd010;
            T_OPW(t) = (size != 8) ? 0x11f : 0x17f;
            XH(a, 10) = 0xd010;
            XP(a, 0x18) = XP(a, 0x1c) = XP(XP(a, 0x1c), 8);
            XH(b, 10) = 0xd010;
            XP(b, 0x18) = XP(b, 0x1c) = XP(XP(b, 0x1c), 8);
        }
    }
}

// 10c66020: classify tree e (state 1 keep x87, 2 convert, 3 forced x87)
void __fastcall SseTypeExpr(EXPRTREE* e, int inlineAsmOk, int mode3, int flag)
{
    EXPRTUP* n;
    int sawArg = 0;
    int sawLibm = 0;

    for (n = e->tups; ; n = n->next) {
        TUPLE* t;
        TUPLE* tail;

        if (!n) {
            if (e->state == 0) {
                if (sawLibm)
                    e->state = 2;
                else if (sawArg)
                    e->state = 1;
            }
            return;
        }
        t = n->t;
        if (!IS_INSTR(t))
            continue;
        if (flag) {
            unsigned cb = KIND_BIT(T_TYH(t) >> 12);

            if (cb & 0x1e) {
                if ((T_TYH(t) & 0xfff) != 8) {
                    e->state = 3;
                    return;
                }
                if (T_KINDB(t) == 0xd) {
                    unsigned okop = LoOpcodeSatisfyXmmChainEle(T_OPW(t));

                    if (okop || T_OPW(t) == 0x2a9 || T_OPW(t) == 0x2b0) {
                        TUPLE* s2 = *(TUPLE**)T_SRC1(t);

                        if (LoXmmChainLegalSrc(t, T_SRC1(t), &tail, 1)
                            && LoXmmChainLegalSrc(t, s2, &tail, 0))
                            continue;
                    }
                }
                if (T_OPW(t) != 0x28d || !LoXmmChainLegalSrc(t, T_SRC1(t), &tail, 1)) {
                    e->state = 3;
                    return;
                }
            }
        }
        switch (T_OPW(t)) {
        case 0x2be: {
            void* s = XP(T_SRC1(t), 0x18);

            if (XB(T_SRC1(t), 8) != 4 || XB(s, 0x30) != 4 || !(XW(s, 0x37) & 0x4000) || !(XB(s, 0x8e) & 0x10))
                e->state = 1;
            else
                sawLibm = 1;
            break;
        }
        case 0x2cc: {
            int in = XH(t, 0x30);
            int libm = 0;      // 1: test the libm name; 2: the 0xe8/0xc4 path

            if (in <= 0xe8) {
                if (in == 0xe8) {
                    libm = 2;
                } else {
                    switch (in) {
                    case 0x10: case 0x11: case 0x5c: case 0x5d:
                        break;
                    case 0xc4:
                        if (mode3 == 0) {
                            e->state = 1;
                            break;
                        }
                        libm = 2;
                        break;
                    default:
                        libm = 1;
                        break;
                    }
                }
            } else {
                switch (in) {
                case 0x1fc: case 0x1fd: case 0x1fe: case 0x1ff:
                case 0x2ab: case 0x2ac: case 0x2ad: case 0x2ae:
                    break;
                default:
                    libm = 1;
                    break;
                }
            }
            if (libm == 1) {
                if (SseGetLibmFuncName((u16)in) == 0)
                    e->state = 1;
            } else if (!Globopt_flag || FWvmSafe) {
                e->state = 1;
            } else {
                sawLibm = 1;
            }
            break;
        }
        case 0x291: {
            u16 ty = T_TYH(t);

            if ((ty >> 12) == 5) {
                u16 st = XH(T_SRC1(t), 10);

                if ((KIND_BIT(st >> 12) & 0x1e) == 0) {
                    if (FLCLASS(st) != 0x5000)
                        break;
                    if (mode3 == 0)
                        e->state = 1;
                } else {
                    if ((st & 0xfff) == 8) {
                        e->state = 1;
                    } else if (FLCLASS(st) == 0x2000) {
                        e->state = 1;
                    }
                }
                break;
            }
            if ((KIND_BIT(ty >> 12) & 0x1e) && FLCLASS(XH(T_SRC1(t), 10)) == 0x5000) {
                if ((ty & 0xfff) == 8 || ((ty >> 12) == 2 && (ty & 0xfff) == 4)) {
                    e->state = 1;
                } else {
                    sawLibm = 1;
                }
            }
            break;
        }
        case 0x28a: {
            TUPLE* u = TupFindUseSym(t, T_LSYM(T_SRC2(t)), 0);

            if (T_KINDB(u) == 0xf) {
                SYM* callee;

                if (XB(T_SRC1(u), 8) == 4 && XB(callee = (SYM*)XP(T_SRC1(u), 0x18), 0x30) == 4
                    && (XW(callee, 0x37) & 0x4000) && XW(callee, 0xb8) != 0) {
                    unsigned pn = MdmParamNum(u, T_SRC2(t), 0);

                    if (pn < 8 && (XW(callee, 0xb8) & (0xf << (pn * 4)))) {
                        sawLibm = 1;
                        break;
                    }
                }
                {
                    u8 k2 = XB(T_SRC1(t), 8);

                    if (k2 == 9 || !(KIND_BIT(k2) & 6) || XP(T_LSYM(T_SRC1(t)), 0x14) == 0)
                        sawArg = 1;
                }
            }
            break;
        }
        case 0x28d:
            if (XB(T_SRC1(t), 8) == 6 && XB(T_SRC2(t), 8) == 6)
                e->state = 1;
            break;
        case 0x293: case 0x294: case 0x2a5: case 0x2a6: case 0x2a7: case 0x2ad: case 0x2b6:
            break;
        case 0x2a1:
            if (inlineAsmOk == 0)
                e->state = 1;
            break;
        default:
            e->state = 1;
            break;
        }
        if (e->state != 0)
            return;
    }
}

// 10c66590: operand t's use list; if all uses agree on an xmm-class type, retype the whole expression
void __fastcall SseXfyCheckUses(TUPLE* t, TUPLIST* uses)
{
    TUPLE* s2 = T_SRC2(t);
    TUPLE* s1 = T_SRC1(t);
    int anyMix = 0;
    int allSame = 1;
    int anyXmm = 0;
    int first = 1;
    unsigned tty;
    unsigned tcls;
    unsigned firstTy = 0;
    u8 k1;
    XNODE* n;

    if (!uses)
        return;
    tty = T_TYH(t);
    tcls = tty >> 12;
    if (tcls == 0xd || tcls == 0xe || tcls == 0xf)
        return;
    k1 = T_KINDB(s1);
    for (n = (XNODE*)uses; n; n = n->next) {
        TUPLE* u = n->t;
        TUPLE* op = TupFindSrcSym(u, (SYM*)T_LSYM(s2));
        unsigned c;

        if (first) {
            firstTy = T_TYH(op);
            first = 0;
        }
        if ((KIND_BIT(k1) & 0x380) && T_OPW(u) == 0x291 && (T_TYH(u) & 0xfff) == 0x10)
            return;
        if (((KIND_BIT(tcls) & 0x1e) && FLCLASS(T_TYH(op)) == 0xf000)
            || (tcls == 5 && FLCLASS(T_TYH(op)) == 0xe000 && ((T_TYH(op) ^ tty) & 0xfff) == 0))
            anyMix = 1;
        c = T_TYH(op) >> 12;
        if (c == 0xd || c == 0xe || c == 0xf)
            anyXmm = 1;
        if (T_TYH(op) != (u16)firstTy)
            allSame = 0;
    }
    if (anyXmm && allSame) {
        EXPRTREE* e = (EXPRTREE*)getmem(7, 0x20);

        SseExprSearch(t, e, 0);
        if (e->tups->next == 0 && T_TYH(s1) == T_TYH(s2) && (T_TYH(s1) & 0xfff) == (firstTy & 0xfff)
            && (!(KIND_BIT(T_KINDB(s1)) & 0x380) || (T_KINDB(s1) != 7 && (firstTy & 0xfff) < 0x10))) {
            T_TYH(s2) = (u16)firstTy;
            T_LSYM(s2) = SymMakeEquiv(T_LSYM(s2), (u16)firstTy, firstTy & 0xfff, 0);
            T_TYH(t) = (u16)firstTy;
            T_TYH(s1) = (u16)firstTy;
            if (T_KINDB(s1) == 2)
                T_LSYM(s1) = SymMakeEquiv(T_LSYM(s1), (u16)firstTy, firstTy & 0xfff, 0);
            return;
        }
        if (anyMix || ((KIND_BIT(T_TYH(t) >> 12) & 0x1e) && (T_TYH(t) & 0xfff) > 4)) {
            int m3 = (XW(Module, 0x450) == 3);

            if (!m3)
                m3 = ((firstTy >> 12) == 0xe && (firstTy & 0xfff) == 8) || (firstTy >> 12) == 0xf;
            SseXfyExpr(e, m3, 1);
        }
    }
}

// 10c66830: after inlining: clear the marks back to the function start, then check the uses of every listed operand
void __fastcall SseInlXfy(SYM* syms, TUPLE* start)
{
    TUPLE* t;
    SYM* s = syms;
    TUPLIST* uses;

    for (t = XT(start, 0x10); t && T_KINDB(t) != 0x1a; t = XT(t, 0x10))
        XB(t, 0x1c) = 0;
    for (; s; s = XS(s, 0x34)) {
        XNODE* n;

        uses = (TUPLIST*)XP(s, 0x3c);
        for (n = (XNODE*)XP(s, 0x38); n; n = n->next)
            SseXfyCheckUses(n->t, uses);
    }
}

// 10c66880: the libm sse2 entry point for intrinsic `in`, or 0 (needs a function, not x87-only, and Module mode != 2)
char* __fastcall SseGetLibmFuncName(u16 in)
{
    char* name = 0;

    if (Function && !(XW(Function, 0x1c) & 0x1000) && XW(Module, 0x450) != 2) {
        switch (in) {
        case 0x60:  name = "___libm_sse2_expf"; break;
        case 0x61:  name = "___libm_sse2_exp"; break;
        case 100:   name = "___libm_sse2_logf"; break;
        case 0x65:  name = "___libm_sse2_log"; break;
        case 0x68:  name = "___libm_sse2_log10f"; break;
        case 0x69:  name = "___libm_sse2_log10"; break;
        case 0x6a:  name = "___libm_sse2_sinf"; break;
        case 0x6b:  name = "___libm_sse2_sin"; break;
        case 0x6e:  name = "___libm_sse2_cosf"; break;
        case 0x6f:  name = "___libm_sse2_cos"; break;
        case 0x72:  name = "___libm_sse2_tanf"; break;
        case 0x73:  name = "___libm_sse2_tan"; break;
        case 0x7e:  name = "___libm_sse2_asinf"; break;
        case 0x7f:  name = "___libm_sse2_asin"; break;
        case 0x80:  name = "___libm_sse2_acosf"; break;
        case 0x81:  name = "___libm_sse2_acos"; break;
        case 0x82:  name = "___libm_sse2_atanf"; break;
        case 0x83:  name = "___libm_sse2_atan"; break;
        case 0x85:  name = "___libm_sse2_atan2"; break;
        case 0xae:  name = "___libm_sse2_pow"; break;
        case 0x150: name = "___libm_sse2_powf"; break;
        }
        return name;
    }
    return 0;
}

// 10c66ad0: classify tree e and, unless it must stay x87, retype all its tuples
void __fastcall SseXfyExpr(EXPRTREE* e, int mode3, int flag)
{
    EXPRTUP* n;

    e->state = 0;
    SseTypeExpr(e, 0, mode3, flag);
    if (e->state != 1 && e->state != 3) {
        for (n = e->tups; n; n = n->next)
            SseDoXfyTup(n->t, 1);
    }
}

// 10c66b20: convert the tree rooted at t (tuple inserted late, e.g. by inlining)
void __fastcall SseExprFloatToXmm(TUPLE* t, int mode3)
{
    EXPRTREE* e = (EXPRTREE*)getmem(7, 0x20);
    TUPLE* p;

    for (p = t; p && T_KINDB(p) != 0x1a; p = XT(p, 0x10))
        XB(p, 0x1c) = 0;
    SseExprSearch(t, e, 1);
    SseXfyExpr(e, mode3, 0);
}

// 10c66b70: look for float->xmm->float conversion chains around the sqrt/abs-like intrinsics
void __fastcall SseElimIntrinConverts(FUNC* f)
{
    TUPLE* t;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = *(TUPLE**)t) {
        if (T_KINDB(t) == 0x13 && T_TYH(t) == 0x5008 && XB(t, 0x1c))
            SseElimOneIntrinConverts(t);
    }
}

// 10c66bb0: intrinsic t (0x11/0x5d/0xc4) whose operands all come from 0x5004 -> 0x5008 converts: drop the converts
void __fastcall SseElimOneIntrinConverts(TUPLE* t)
{
    unsigned short nin;
    TUPLE* opr;
    TUPLE* d;
    TUPLE* use;

    switch (XH(t, 0x30)) {
    case 0x11: nin = 0x10; break;
    case 0x5d: nin = 0x5c; break;
    case 0xc4: nin = 0xe8; break;
    default: return;
    }
    for (opr = T_SRC1(t); opr; opr = *(TUPLE**)opr) {
        TUPLE* def = XT(T_LSYM(opr), 0x14);
        TUPLE* x = T_SRC1(def);
        TUPLE* cv;

        if (!(KIND_BIT(T_KINDB(x)) & 6))
            return;
        cv = XT(T_LSYM(x), 0x14);
        if (!cv)
            return;
        if (T_OPW(cv) != 0x291)
            return;
        if (T_TYH(T_SRC1(cv)) != 0x5004)
            return;
    }
    d = T_SRC2(t);
    if (!d || !(KIND_BIT(T_KINDB(d)) & 6) || XP(T_LSYM(d), 0x14) == 0)
        return;
    {
        TUPLE* u2 = TupFindUseSym(t, (SYM*)T_LSYM(d), &use);

        if (T_OPW(u2) != 0x291 || T_TYH(u2) != 0x5004)
            return;
        T_TYH(d) = 0x5004;
        XH(T_LSYM(d), 0x10) = 0x5004;
        XW(T_LSYM(d), 0x20) = 4;
        T_TYH(use) = 0x5004;
        T_OPW(u2) = 0x28d;
        T_TYH(t) = 0x5004;
        XH(t, 0x30) = nin;
        for (opr = T_SRC1(t); opr; opr = *(TUPLE**)opr) {
            TUPLE* def = XT(T_LSYM(opr), 0x14);
            TUPLE* cv = XT(T_LSYM(T_SRC1(def)), 0x14);

            TupReplaceSrc(def, T_SRC1(def), T_SRC1(cv));
            *(TUPLE**)XP(cv, 0x10) = *(TUPLE**)cv;
            XP(*(TUPLE**)cv, 0x10) = XP(cv, 0x10);
            TupFree(cv);
            T_TYH(def) = 0x5004;
            T_TYH(T_SRC2(def)) = 0x5004;
            T_TYH(opr) = 0x5004;
            XH(T_LSYM(opr), 0x10) = 0x5004;
            XW(T_LSYM(opr), 0x20) = 4;
        }
    }
}
