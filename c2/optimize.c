// c2.dll optimize.obj (F:\SP\vctools\compiler\utc\src\common\optimize.c): the expression-tree optimizer (OptFuncExpr and friends).
// First draft written from the Ghidra decompilation; status per function in optimize.md. Functions in original address order.
// Many details (hidden register arguments, float constant layout, peephole conditions) are marked [unverified].

#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4146 4305 4307 4020 4029)
#define ICE_FILE C2_SRCDIR L"optimize.c"     // ICE(line): the original optimize.c's line numbers

// accessors for TUPLE (il.h) used throughout: [il.h]
#define T_KIND(t)    ((t)->u.h.kind)
#define T_OP(t)      ((t)->u.h.opcode)
#define T_TY(t)      ((t)->u.h.type)
#define T_NEXT(t)    ((t)->u.h.next)
#define T_PREV(t)    ((t)->u.ins.prev)
#define T_SRC(t)     ((t)->u.instr.src)
#define T_DST(t)     ((t)->u.instr.dst)
#define T_ISLEAF(t)  (((1 << T_KIND(t)) & 0x1ffe) != 0)
#define T_ISSYMREF(t) (((1 << T_KIND(t)) & 6) != 0)          // TK_REG or TK_SYM
#define T_ISMEM(t)   (((1 << T_KIND(t)) & 0x60) != 0)        // TK_EA or TK_INDIR
#define T_SYM(t)     ((t)->u.reg.sym)
#define T_DEF(t)     ((t)->u.reg.sym->def)                   // the defining tuple of a tmp leaf
#define T_MARK(t)    RAW8(t, 0x1c)                           // OptBuildTree mark: 1 = end of pure expression, 2 = pure expression
#define T_BASE(t)    (*(TUPLE**)((char*)(t) + 0x2c))          // TK_EA/TK_INDIR base leaf [il.h: mem.base]
#define T_INDEX(t)   (*(TUPLE**)((char*)(t) + 0x30))          // TK_EA/TK_INDIR index leaf [il.h: mem.index]
// raw field access for fields il.h does not name yet [il.h]
#define RAW8(p, off)   (*(u8*)((char*)(p) + (off)))
#define RAW16(p, off)  (*(u16*)((char*)(p) + (off)))
#define RAW32(p, off)  (*(u32*)((char*)(p) + (off)))

// [unverified] c2 does float constant folding through _FMcompare/_FMdiv/_flt_fn_tab on 10-byte long doubles;
// this draft converts them to double instead. [c2.h]
static REALT OptFlOneBuf;                            // scratch result of OptFconstInvert (c2: a stack temp)
static double OptFcGet(TUPLE* l)
{
    const u32* w = l->u.fcon.value;
    u32 hi = w[1], lo = w[0];
    int e = w[2] & 0x7fff;
    int sign = (w[2] >> 15) & 1;
    double m, r;
    int k;

    if (e == 0 && hi == 0 && lo == 0)
        return sign ? -0.0 : 0.0;
    m = (double)hi * 4294967296.0 + (double)lo;      // 64-bit mantissa, integer bit included
    r = m;
    for (k = e - 16383 - 63; k > 0; k--)
        r *= 2.0;
    for (; k < 0; k++)
        r *= 0.5;
    return sign ? -r : r;
}
static void OptFcSet(TUPLE* l, double d)
{
    u32* w = l->u.fcon.value;
    int sign = d < 0.0;
    int e = 0;
    double m;

    if (d == 0.0) {
        w[0] = w[1] = 0;
        w[2] = sign ? 0x8000 : 0;
        return;
    }
    m = sign ? -d : d;
    while (m >= 2.0) {
        m *= 0.5;
        e++;
    }
    while (m < 1.0) {
        m *= 2.0;
        e--;
    }
    m *= 2147483648.0;                               // 2^31: top mantissa dword
    w[1] = (u32)m;
    m = (m - (double)(u32)m) * 4294967296.0;
    w[0] = (u32)m;
    w[2] = (u32)(e + 16383) | (sign ? 0x8000 : 0);
}
static int OptFconstIsZero(TUPLE* a)
{
    return _FMcompare(a->u.fcon.value, 1, &Flzero) != 0;   // non-zero: the compare holds
}
static int OptFconstEq(TUPLE* a, TUPLE* b)
{
    return _FMcompare(a->u.fcon.value, 1, b->u.fcon.value) != 0;
}
static void OptFconstInvert(TUPLE* a)               // OptFlOneBuf = 1 / a
{
    TUPLE tmp;
    tmp.u.fcon.value[0] = 0;
    OptFcSet(&tmp, 1.0 / OptFcGet(a));
    OptFlOneBuf.w[0] = tmp.u.fcon.value[0];
    OptFlOneBuf.w[1] = tmp.u.fcon.value[1];
    OptFlOneBuf.w[2] = tmp.u.fcon.value[2];
}

// 10baf600 optimize.obj: the expression optimizer driver. regs: pass in eax, f on the stack
// (14.00 stores eax into OptPass first; 15.00's name has FUNC* first)
void __fastcall OptFuncExpr(int pass, FUNC* f)
{
    TUPLE* t;
    TUPLE* nx;
    TUPLE* end;
    TUPLE* use;

    OptPass = pass;
    end = ((BLOCK*)f->fg->g.last)->end;
    t = T_NEXT(((BLOCK*)f->fg->g.first)->first);
    while (t != end) {
        nx = T_NEXT(t);
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (T_OP(t) == OPPAREN) {
            TUPLE* r = TupFindUseSym(t, T_DST(t)->u.reg.sym, &use);
            // a paren whose value is never used as a real operand is dropped
            if (!T_ISSYMREF(T_DST(t)) || T_DEF(T_DST(t)) == 0 ||
                !T_ISSYMREF(T_SRC(t)) || T_DEF(T_SRC(t)) == 0 || T_OP(r) == OPARG) {
                SduRemoveTuple(t);
                t = nx;
                continue;
            }
        }
        OptInstrExpr(t);
        t = nx;
    }
    OptPass = 0;
}

// 10baf6e0
TUPLE* __fastcall OptInstrExpr(TUPLE* t)
{
    OptWarning756Emitted = 0;
    switch (T_KIND(t)) {                    // no range check: every other kind is impossible here
    case TK_INSTR: case TK_MBINSTR: case TK_CALL: case TK_QUESTION: case TK_INTRINSIC: case TK_EHINSTR:
        if (T_DST(t) != 0 && T_ISSYMREF(T_DST(t)) && T_DEF(T_DST(t)) != 0)
            break;                          // its value is used once: optimized with the tree that uses it
    case TK_RETURN: case TK_BRANCH: case TK_SWITCH:
        t = OptExpr(t);
        break;
    case 22: case 23: case 24:
        break;
    default:
        __assume(0);
    }
    return t;
}

// 10baf750
TUPLE* __fastcall OptExpr(TUPLE* t)
{
    TUPLE* tree;
    TUPLE* l;
    TUPLE* last;
    unsigned op;
    int flag = 0;

    op = T_OP(t) - OPRET;
    if (op == 0) {
        /* OPRET */
        l = T_SRC(t);
        if (T_KIND(l) == TK_INDIR) {
            l = T_BASE(l);
            flag = 1;
        }
        if (!T_ISSYMREF(l))
            return t;
        tree = T_DEF(l);
        if (tree == 0)
            return t;
        TuRoot = t;
    } else if (op == 0x1e) {
        /* OPBRANCH */
        tree = T_DEF(T_SRC(T_SRC(t)));
        TuRoot = t;
    } else if (op == 0x30) {
        /* OPASSUME */
        l = t->u.eh.aux;
        if (l == 0)
            return t;
        do {
            last = l;
            l = T_NEXT(last);
        } while (l != 0);
        while (!(last->u.h.iflags & 1) || T_OP(last) != OPASSUMEEXPR)
            last = (TUPLE*)T_PREV(last);
        if (!T_ISSYMREF(T_SRC(last)))
            return t;
        if (T_DEF(T_SRC(last)) == 0)
            return t;
        OptExpr(T_DEF(T_SRC(last)));
        return t;
    } else {
        TuRoot = 0;
        tree = t;
    }
    if (T_SRC(tree) == 0)
        return tree;
    Cur_tuple = T_NEXT(tree);
    return OptTreeToTuples(OptExpr2(tree, flag));
}

// 10baf850
TUPLE* __fastcall OptTreeToTuples(TUPLE* tree)
{
    TUPLE* w = OptRebuildTuples(OptLeftWeightTree(tree));
    TUPLE* r = w;
    TUPLE* use = 0;

    if (T_ISLEAF(w)) {
        r = T_DEF(w);
        TupFindUseSym(r, T_DST(r)->u.reg.sym, &use);
        use->u.reg.reg = w->u.reg.reg;
        TupFree(w);
    }
    return r;
}

// 10baf8b0
TUPLE* __fastcall OptExpr2(TUPLE* t, int isMem)
{
    TUPLE* l;
    TUPLE* nx;
    TUPLE* r;
    TUPLE* z;

    switch (T_KIND(t)) {
    case TK_INSTR + 1:      // 0x0e
    case TK_CALL:
    case TK_RETURN:
    case TK_BRANCH:
    case TK_INTRINSIC:
    case TK_SWITCH:
    case TK_EHINSTR:
        T_MARK(t) = 1;
        break;
    default:
        OptEndOfPureExpr(t, 0);
    }
    if (T_MARK(t) == 1) {
        // unlink t from the stream
        if (T_PREV(t) != 0)
            T_NEXT(T_PREV(t)) = T_NEXT(t);
        if (T_NEXT(t) != 0)
            T_PREV(T_NEXT(t)) = T_PREV(t);
        T_PREV(t) = 0;
        T_NEXT(t) = 0;
        for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
            if (T_ISSYMREF(l) && T_DEF(l) != 0)
                OptExpr2(T_DEF(l), (l->u.leaf.lflags >> 5) & 1);
        }
        TupDetachInstrMemRefRegs(t);
        return t;
    }
    OptFindPureExpr(t);
    for (l = T_DST(t); l != 0; l = nx) {
        nx = T_NEXT(l);
        if (T_ISMEM(l) && T_BASE(l) != 0 && T_ISSYMREF(T_BASE(l)) && T_DEF(T_BASE(l)) != 0) {
            r = OptExpr2(T_DEF(T_BASE(l)), 1);
            if (T_OP(r) == OPASSIGN || T_OP(r) == OPLOAD) {
                z = OptZapDummyAssign(l, 0);
                if (z != l)
                    TupReplaceDst(t, l, z);
            }
        }
    }
    r = OptPureExpr(t, isMem);
    if (T_OP(r) == OPPAREN && T_TY(r) == 0x5008 && Wvm_flag == 0)
        r = OptPopParenConvert(r);
    return r;
}

// 10bafa20
void __fastcall OptFindPureExpr(TUPLE* t)
{
    TUPLE* l;
    TUPLE* d;

    for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
        if (l->u.leaf.lflags & 0x20)
            continue;
        if (T_ISSYMREF(l) && (d = T_DEF(l)) != 0) {
            if (OptEndOfPureExpr(d, l) != 0)
                OptExpr2(d, (l->u.leaf.lflags >> 5) & 1);
            else
                OptFindPureExpr(d);
        } else if (T_ISMEM(l)) {
            TUPLE* ix = T_INDEX(l);
            if (ix != 0 && T_ISSYMREF(ix) && (d = T_DEF(ix)) != 0)
                OptExpr2(d, 1);
            {
                TUPLE* bs = T_BASE(l);
                if (bs != 0 && T_ISSYMREF(bs) && (d = T_DEF(bs)) != 0)
                    OptExpr2(d, 1);
            }
        }
    }
    if (T_PREV(t) != 0)
        T_NEXT(T_PREV(t)) = T_NEXT(t);
    if (T_NEXT(t) != 0)
        T_PREV(T_NEXT(t)) = T_PREV(t);
    T_PREV(t) = 0;
    T_NEXT(t) = 0;
    TupDetachInstrMemRefRegs(t);
}

// 10bafb10: a use of a temp whose only def is a plain copy of a leaf: replace the use by that leaf
TUPLE* __fastcall OptZapDummyAssign(TUPLE* leaf, TUPLE* parent)
{
    TUPLE* reg;
    TUPLE* def;
    TUPLE* s;
    SYM* tsym;
    unsigned ismem = (1u << T_KIND(leaf)) & 0x60;
    TY ty;
    unsigned sk, lk;

    reg = ismem ? T_BASE(leaf) : leaf;
    tsym = reg->u.reg.sym;
    def = tsym->def;
    s = T_SRC(def);
    if (T_KIND(s) == TK_CODEADDR)
        return leaf;
    if (T_MARK(def) == 1)
        return leaf;
    if (T_NEXT(s) != 0)
        return leaf;
    if (ismem && ((1u << T_KIND(s)) & 0x1e) == 0)
        return leaf;
    if ((T_TY(reg) ^ T_TY(s)) & 0xfff)
        return leaf;
    if (s->u.h.iflags & 1) {
        if (OptEndOfPureExpr(s, 0) != 0)
            return leaf;
    }
    sk = 1u << T_KIND(s);
    lk = 1u << T_KIND(leaf);
    ty = (sk & 0x18) ? T_TY(leaf) : T_TY(reg);
    if ((sk & 6) == 0) {
        if ((sk & 0x18) && (lk & 0x60))
            goto equiv;
        if ((s->u.h.iflags & 1) && T_TY(leaf) != T_TY(s))
            s = OptInsertConvert(s, def, T_TY(leaf));
    } else {
equiv:
        {
            SYM* ssym = s->u.reg.sym;
            if (ssym->base->size < ssym->offset + (int)(ty & 0xfff))
                return leaf;
            s->u.reg.sym = SymMakeEquiv(ssym, ty, ty & 0xfff, tsym->offset);
        }
    }
    TupUnlinkSrc(def, s);
    if (T_ISLEAF(s)) {
        T_TY(s) = ty;
        if (T_KIND(s) == TK_ICONST)
            s->u.icon.value = TupFixIval(s->u.icon.value, ty);
    }
    if (lk & 0x60) {
        if (T_KIND(s) == TK_DATAADDR) {
            T_KIND(s) = TK_SYM;
        } else {
            T_BASE(leaf) = s;
            s->u.leaf.lflags |= 0x30;
            TupFree(reg);
            s = leaf;
        }
    }
    if (parent != 0)
        TupReplaceSrc(parent, leaf, s);
    SymFree(T_DST(def)->u.reg.sym->base);
    TupFree(def);
    OptChanged = 1;
    return s;
}

// 10bafce0: nonzero when t ends a pure expression (it has to be computed into a temp). leaf = the use, or 0
int __fastcall OptEndOfPureExpr(TUPLE* t, TUPLE* leaf)
{
    TUPLE* dst = T_DST(t);
    TUPLE* l;
    TY cls;

    if (!(T_OP(t) == 0 || T_OP(t) > OP_MACH_LAST)) {
mark1:
        T_MARK(t) = 1;
        return 1;
    }
    if (T_KIND(t) == TK_CALL)
        goto mark1;
    if (TupQuerySideEffectHelper(t, 1) != 0)
        goto mark1;
    if (T_KIND(dst) == TK_REG && dst->u.reg.sym->kind == SK_TMP && dst->u.reg.sym->def != 0 &&
        MdTmpregIsColored(dst) != 0)
        goto mark1;
    if (T_KIND(t) == TK_INTRINSIC)
        goto mark1;
    if (T_ISMEM(t)) {
        if (T_INDEX(t) != 0 && T_ISSYMREF(T_INDEX(t)) && T_DEF(T_INDEX(t)) != 0)
            goto mark1;
        if (T_BASE(t) == 0)
            goto mark1;
    }
    cls = T_TY(t) >> 12;
    T_MARK(t) = 2;
    if (cls != 6 && cls != 7 && T_NEXT(dst) == 0) {
        if (OptPass == 0) {
            for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
                if (T_ISSYMREF(l) && l->u.reg.sym->def != 0 && l->u.reg.sym->offset != 0)
                    goto mark1;
            }
        }
        if (T_ISSYMREF(dst) && dst->u.reg.sym->def != 0 && dst->u.reg.sym->base != dst->u.reg.sym &&
            (leaf == 0 || (T_TY(leaf) & 0xfff) > (T_TY(dst) & 0xfff))) {
            switch (T_OP(t)) {
            case OPNOT - 6:     // 0x28c
            case OPPAREN:
            case 0x299:
            case 0x29a:
            case OPQUESTION + 1:    // 0x2cc
                break;
            default:
                return 0;
            }
        }
    }
    return 1;
}

// 10bafe90: optimize one pure expression: build the tree, run the three phases, rebuild
TUPLE* __fastcall OptPureExpr(TUPLE* t, int flag)
{
    TUPLE* copy;
    TUPLE* leaf;
    TUPLE* tree;
    SYM* tmp;
    SYM* s;
    SYM* e;
    TY ty;
    int n;

    copy = TupCopy(T_DST(t));
    ty = T_TY(T_DST(t));
    tmp = SymMakeTmpReg(ty);
    leaf = TupAlloc(TK_REG);
    T_OP(leaf) = OPREG;
    T_TY(leaf) = ty;
    leaf->u.reg.sym = tmp;
    leaf->u.reg.reg = tmp;
    TupReplaceDst(t, T_DST(t), leaf);
    s = T_DST(t)->u.reg.sym;
    if (s->base->equivNext == 0) {
        s->def = t;
    } else {
        for (e = s->base; e != 0; e = e->equivNext) {
            if (e == s)
                e->def = t;
            else if (e->offset < s->size + s->offset && s->offset < e->size + e->offset)
                e->def = t;
        }
    }
    tree = OptBuildTree(t);
    if (T_OP(t) == OPASSIGN)
        OptBitfieldStores(tree, &copy);
    n = 0;
    OptPhase = 1;
    do {
        if (++n > 100)
            ICE(0x25a);
        OptChanged = 0;
        tree = OptTdCanonTree(OptTree(tree, 0), 0);
    } while (OptChanged != 0 && !T_ISLEAF(tree));
    n = 0;
    OptPhase = 2;
    while (!T_ISLEAF(tree)) {
        if (++n > 100)
            ICE(0x26e);
        OptChanged = 0;
        tree = OptTree(tree, 0);
        if (OptChanged == 0)
            break;
    }
    n = 0;
    OptPhase = 3;
    while (!T_ISLEAF(tree)) {
        if (++n > 100)
            ICE(0x281);
        OptChanged = 0;
        tree = OptCleanupHelper(tree, 0, flag);
        if (OptChanged == 0)
            break;
    }
    OptPhase = 0;
    if (!T_ISLEAF(tree)) {
        tree = OptFinalPeeps(tree, 0);
        FactCanonSort(tree);
    }
    if (!T_ISLEAF(tree)) {
        SymFree(T_DST(tree)->u.reg.sym->base);
        TupReplaceDst(tree, T_DST(tree), copy);
    } else {
        tree = TupMakeUnary(OPASSIGN, T_TY(copy), copy, tree, 0, 0);
        if (!T_ISLEAF(tree)) {
            TupDetachInstrMemRefRegs(tree);
            T_MARK(tree) = 2;
        }
    }
    if (T_ISSYMREF(copy)) {
        s = copy->u.reg.sym;
        if (s->def != 0) {
            if (s->base->equivNext == 0) {
                s->def = tree;
                return tree;
            }
            SymSetSyDef(s, tree);
        }
    }
    return tree;
}

// 10bb0140: flatten a pure expression into a tree: the defs of the temps in its sources become its operands
__declspec(noinline) TUPLE* __fastcall OptTupMakeTmpUnary(unsigned long opcode, TY ty, TUPLE* src);
TUPLE* __fastcall OptBuildTree(TUPLE* t)
{
    TUPLE* l;
    TUPLE* nx;
    TUPLE* c;
    TUPLE* d;
    int negNext;
    int isFloat = (TY_CLASS(T_TY(t)) == TYC_FLOAT);

    l = T_SRC(t);
    negNext = 0;
    T_SRC(t) = 0;
    while (l != 0) {
        TY lty, cty;
        l->u.leaf.lflags &= 0xef;
        nx = T_NEXT(l);
        T_NEXT(l) = 0;
        c = l;
        if (T_ISSYMREF(l)) {
            d = T_DEF(l);
            if (d != 0 && T_MARK(d) == 2 && OptEndOfPureExpr(d, l) == 0) {
                c = OptBuildTree(d);
                if (c != l) {
                    lty = T_TY(l);
                    if (T_OP(t) == OPCONVERT)
                        cty = T_TY(l);
                    else
                        cty = T_TY(t);
                    if (cty != T_TY(c) && T_OP(c) != OPCMP && cty != lty)
                        c = OptTupMakeTmpUnary(OPCONVERT, T_TY(c), c);
                    if (c != l)
                        TupFree(l);
                }
            }
        }
        if (T_OP(t) == OPADD) {
            if (negNext != 0) {
                c = OptTupMakeTmpUnary(OPNEG, T_TY(c), c);      /* a - b became a + (-b) */
                negNext = 0;
            }
        } else if (T_OP(t) == OPSUB && !isFloat) {
            T_OP(t) = OPADD;
            negNext = 1;
        }
        l = nx;
        if (T_OP(t) == T_OP(c)) {
            if (isFloat) {
                if (FPMIsTupAssociative(T_OP(t)) != 0)
                    goto splice;
            } else {
                switch (T_OP(c)) {
                case OPADD: case OPMUL: case OPAND: case OPOR: case OPXOR: case OPEQ: case OPNE:
                    goto splice;
                }
            }
        }
        TupAppendSrc(t, c);
        continue;
splice:
        /* same associative operator: splice c's operands into t */
        if (T_SRC(t) != 0) {
            d = T_SRC(t);
            while (T_NEXT(d) != 0)
                d = T_NEXT(d);
            T_NEXT(d) = T_SRC(c);
        } else {
            T_SRC(t) = T_SRC(c);
        }
        T_SRC(c) = 0;
        TupFree(c);
    }
    return t;
}

// 10bb0300: top-down canonicalization: lift trivial assigns, push converts, distribute
TUPLE* __fastcall OptTdCanonTree(TUPLE* t, TUPLE* parent)
{
    TUPLE* c;
    TUPLE* nx;
    TUPLE* s;
    int changed;

    for (;;) {
        switch (T_KIND(t)) {
        case TK_REG:
        case TK_SYM:
            if (T_ISSYMREF(t) && T_DEF(t) != 0 && (T_OP(T_DEF(t)) == OPASSIGN || T_OP(T_DEF(t)) == OPLOAD))
                t = OptZapDummyAssign(t, parent);
            break;
        case TK_EA:
        case TK_INDIR:
            c = T_BASE(t);
            if (c != 0 && T_ISSYMREF(c) && T_DEF(c) != 0 &&
                (T_OP(T_DEF(c)) == OPASSIGN || T_OP(T_DEF(c)) == OPLOAD)) {
                t = OptZapDummyAssign(t, parent);
                if (parent != 0 && !T_ISMEM(t) && T_OP(parent) == OPLOAD)
                    T_OP(parent) = OPASSIGN;
            }
            break;
        case TK_INSTR:
            s = T_SRC(t);
            switch (T_OP(t)) {
            case OPASSIGN:
                if (parent != 0) {
                    t = OptLiftSrc(t, parent);
                    OptChanged = 1;
                }
                break;
            case OPCONVERT:
                t = OptPushShortConvert(t, parent);
                break;
            case OPNEG:
                if (T_OP(s) == OPADD) {
                    t = OptLiftSrc(t, parent);
                    for (c = T_SRC(t); c != 0; c = nx) {
                        nx = T_NEXT(c);
                        OptInsertUnary(c, t, 0);
                    }
                    OptChanged = 1;
                }
                break;
            case OPMUL:
            case OPAND:
            case OPSHL:
            case OPOR:
            case OPSHR:
            {
                unsigned dop = 0;
                if (T_OP(s) == OPADD && (T_OP(t) == OPMUL || T_OP(t) == OPAND)) {
                    if (OptDistrib(&t, OPADD, parent))
                        break;
                } else if (T_OP(s) == OPAND && OptHasConst(s) == 0) {
                    dop = OPAND;
                } else if (T_OP(s) == OPOR) {
                    dop = OPOR;
                } else if (T_OP(s) == OPXOR) {
                    dop = OPXOR;
                }
                if (dop != 0)
                    OptDistrib(&t, dop, parent);
                break;
            }
            default:
                break;
            }
            break;
        }
        if (T_ISLEAF(t))
            return t;
        changed = 0;
        c = T_SRC(t);
        while (c != 0) {
            nx = T_NEXT(c);
            if (OptTdCanonTree(c, t) != c)
                changed = 1;
            c = nx;
        }
        if (!changed)
            return t;
    }
}

// 10bb0610: push a shortening convert down into its operand
TUPLE* __fastcall OptPushShortConvert(TUPLE* t, TUPLE* parent)
{
    TUPLE* c = T_SRC(t);
    TY tyC = T_TY(c);
    TY tyT = T_TY(t);
    unsigned szC = tyC & 0xfff;
    unsigned szT = tyT & 0xfff;
    TUPLE* l;
    TUPLE* nx;
    TUPLE* r;
    TUPLE* sh;
    TY cty;

    if (szC < szT)
        return t;
    if (((1u << (tyC >> 12)) & 0x1e) == 0)
        return t;
    if (((1u << (tyT >> 12)) & 0x1e) == 0)
        return t;
    switch (T_KIND(c)) {
    case TK_REG:
    case TK_SYM:
    case TK_DATAADDR:
    case TK_CODEADDR:
        if (MdmPutShorteningConverts() != 0 && szT < szC)
            return t;
        if (Wvm_flag != 0 && szT == szC && szT < 4 &&
            ((tyT & 0xf000) == 0x1000) != ((tyC & 0xf000) == 0x1000))
            return t;
        if (T_KIND(c) == TK_REG && c->u.reg.sym->kind == SK_TMP && c->u.reg.sym->def != 0 &&
            (T_TY(c) & 0xfff) > 4)
            return t;
        t = OptLiftSrc(t, parent);
        OptChangeSrcType(t, tyT);
        break;
    case TK_INDIR:
        if (MdmPutShorteningConverts() != 0 && szT < szC)
            return t;
        if (Wvm_flag != 0 && szT == szC && szT < 4 &&
            ((tyT & 0xf000) == 0x1000) != ((tyC & 0xf000) == 0x1000))
            return t;
        t = OptLiftSrc(t, parent);
        T_TY(t) = tyT;
        break;
    case TK_ICONST:
    case TK_8:
    case TK_FCONST:
        return OptConstFold(t, parent);
    case TK_INSTR:
        switch (T_OP(c)) {
        default:
            return t;
        case OPADD:
        case OPSUB:
        case OPMUL:
            if (Wvm_flag != 0 && szT < szC)
                return t;
            // fall through
        case OPNOT:
        case OPNEG:
        case OPAND:
        case OPOR:
        case OPXOR:
            t = OptLiftSrc(t, parent);
            T_TY(t) = tyT;
            OptChangeDstType(T_DST(t), tyT);
            for (l = T_SRC(t); l != 0; l = nx) {
                nx = T_NEXT(l);
                r = OptInsertConvert(l, t, tyT);
                if (!T_ISLEAF(r)) {
                    TupDetachInstrMemRefRegs(r);
                    T_MARK(r) = 2;
                }
            }
            break;
        case OPSHL:
            if (Wvm_flag != 0 && szT < szC)
                return t;
            if (szC > 4 && szT < 5) {
                sh = T_NEXT(T_SRC(c));      // the shift count must be a constant < the result's bit size
                if (T_KIND(sh) != TK_ICONST)
                    return t;
                if (sh->u.icon.value >= (i64)(szT * 8))
                    return t;
            }
            t = OptLiftSrc(t, parent);
            T_TY(t) = tyT;
            OptChangeDstType(T_DST(t), tyT);
            r = OptInsertConvert(T_SRC(t), t, tyT);
            if (!T_ISLEAF(r)) {
                TupDetachInstrMemRefRegs(r);
                T_MARK(r) = 2;
            }
            if (szC > 4 && szT < 5) {
                cty = ((tyT & 0xf000) == 0x1000) ? 0x1004 : 0x2004;
                r = OptInsertConvert(T_NEXT(T_SRC(t)), t, cty);
                if (!T_ISLEAF(r)) {
                    TupDetachInstrMemRefRegs(r);
                    T_MARK(r) = 2;
                }
            }
            break;
        }
        break;
    case TK_QUESTION:
        t = OptLiftSrc(t, parent);
        T_TY(t) = tyT;
        OptChangeDstType(T_DST(t), tyT);
        r = OptInsertConvert(T_NEXT(T_SRC(t)), t, tyT);
        if (!T_ISLEAF(r)) {
            TupDetachInstrMemRefRegs(r);
            T_MARK(r) = 2;
        }
        r = OptInsertConvert(T_NEXT(T_NEXT(T_SRC(t))), t, tyT);
        if (!T_ISLEAF(r)) {
            TupDetachInstrMemRefRegs(r);
            T_MARK(r) = 2;
        }
        break;
    default:
        return t;
    }
    OptChanged = 1;
    return t;
}

// 10bb09d0: push a lengthening convert down into its operand (only to sizes below 5)
TUPLE* __fastcall OptPushLengthConvert(TUPLE* t, TUPLE* parent, int unused)
{
    TUPLE* c = T_SRC(t);
    TY tyT = T_TY(t);
    TY tyC = T_TY(c);
    unsigned szT = tyT & 0xfff;
    TY nty;
    TUPLE* lifted;
    TUPLE* l;
    TUPLE* nx;
    TUPLE* r;

    if ((tyC & 0xfff) < szT && ((1u << (tyC >> 12)) & 0x1e) != 0 && ((1u << (tyT >> 12)) & 0x1e) != 0 &&
        szT < 5) {
        nty = (tyC & 0xf000) | szT;
        switch (T_OP(c)) {
        case OPAND:
        case OPOR:
        case OPXOR:
            break;
        default:
            return t;
        case OPSHR:
            if ((tyC & 0xf000) == 0x1000 && (tyT & 0xf000) == 0x2000)
                return t;
            break;
        case OPQUESTION:
            if (T_KIND(T_NEXT(T_SRC(c))) != TK_ICONST)
                return t;
            if (T_KIND(T_NEXT(T_NEXT(T_SRC(c)))) != TK_ICONST)
                return t;
        }
        if (szT != 2) {
            lifted = OptLiftSrc(t, parent);
            T_TY(lifted) = nty;
            OptChangeDstType(T_DST(lifted), nty);
            t = lifted;
            if (nty != tyT) {
                t = OptInsertConvert(lifted, parent, tyT);
                if (!T_ISLEAF(t)) {
                    TupDetachInstrMemRefRegs(t);
                    T_MARK(t) = 2;
                }
            }
            for (l = T_SRC(lifted); l != 0; l = nx) {
                nx = T_NEXT(l);
                if (T_OP(lifted) == OPQUESTION && l == T_SRC(lifted))
                    continue;       // the condition keeps its type
                r = OptInsertConvert(l, lifted, nty);
                if (!T_ISLEAF(r)) {
                    TupDetachInstrMemRefRegs(r);
                    T_MARK(r) = 2;
                }
            }
            OptChanged = 1;
        }
    }
    return t;
}

// 10bb0ba0
TUPLE* __fastcall OptPushShortConvertWayDown(TUPLE* t, TUPLE* parent)
{
    TUPLE* l;
    TUPLE* nx;

    t = OptPushShortConvert(t, parent);
    if (T_ISLEAF(t))
        return t;
    for (l = T_SRC(t); l != 0; l = nx) {
        nx = T_NEXT(l);
        if (T_OP(l) == OPCONVERT)
            OptPushShortConvertWayDown(l, t);
    }
    return t;
}

// original inlines TupAlloc(TK_REG) here (like globopt.c's TupAllocRegInl)
__forceinline static TUPLE* OptTupAllocRegInl(void)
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

// 10bb0bf0: distribute t over the operand nodes whose operator is op: (a op b) * c => a*c op b*c
int __fastcall OptDistrib(TUPLE** pt, unsigned long op, TUPLE* parent)
{
    TUPLE* t;
    TUPLE* l;
    TUPLE* found;
    TUPLE* inner;
    TUPLE* list;
    TUPLE* nx;
    TUPLE* copy;
    TUPLE* leaf;
    TUPLE* ni;
    SYM* tmp;
    TY ty;

    if (NoCodeGenPass != 0 && OptPass == 1)
        return 0;
    t = *pt;
    found = 0;
    for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
        if (T_OP(l) != op) {
            if (((1u << T_KIND(l)) & 0x380) == 0)
                return 0;
            if (found != 0)
                return 0;
            found = l;
        }
    }
    if (found == 0)
        return 0;
    if (op == OPADD && OptIsLegalDistrib(found, t) == 0)
        return 0;
    TupUnlinkSrc(t, found);
    inner = T_SRC(t);
    list = T_SRC(inner);
    T_SRC(inner) = 0;
    for (l = list; l != 0; l = nx) {
        nx = T_NEXT(l);
        if (T_ISLEAF(l))
            l->u.leaf.lflags &= 0xef;
        T_NEXT(l) = 0;
        copy = TupCopy(found);
        ty = T_TY(t);
        tmp = SymMakeTmpReg(ty);
        leaf = OptTupAllocRegInl();
        leaf->u.reg.sym = tmp;
        leaf->u.reg.reg = tmp;
        T_OP(leaf) = OPREG;
        T_TY(leaf) = ty;
        ni = TupMakeBinary(T_OP(t), ty, leaf, l, copy, 0, 0);
        tmp->def = ni;
        T_MARK(ni) = 2;
        TupAppendSrc(inner, ni);
        ni = OptPeeps(ni, inner);
        OptConstFold(ni, inner);
    }
    TupFree(found);
    OptChanged = 1;
    *pt = OptPeeps(t, parent);
    return 1;
}

// 10bb0de0: is distributing t over the constant leaf exact for the constants of the other operand
int __fastcall OptIsLegalDistrib(TUPLE* k, TUPLE* t)
{
    TUPLE* l;
    unsigned __int64 v;

    if (T_KIND(k) != TK_ICONST || (T_OP(t) != OPMUL && T_OP(t) != OPSHL))
        return 1;
    l = T_SRC(t);
    if (l == k)
        l = T_NEXT(l);
    for (l = T_SRC(l); l != 0; l = T_NEXT(l)) {
        if (T_KIND(l) != TK_ICONST || (T_TY(l) & 0xf000) == 0x1000)
            continue;
        if (T_OP(t) == OPMUL) {
            if (k->u.icon.value == 0)
                return 0;
            v = TupFixIval(k->u.icon.value * l->u.icon.value, T_TY(t));
            v = ((unsigned __int64)v) / (unsigned __int64)k->u.icon.value;
        } else {
            v = TupFixIval(l->u.icon.value << (int)k->u.icon.value, T_TY(t));
            v = ((unsigned __int64)v) >> (int)k->u.icon.value;
        }
        v = TupFixIval(v, T_TY(t));
        if (v != (unsigned __int64)l->u.icon.value)
            return 0;
    }
    return 1;
}

// 10bb0f10: optimize a tree bottom-up (Factoring, converts, peepholes, constant folding)
TUPLE* __fastcall OptTree(TUPLE* t, TUPLE* parent)
{
    TUPLE* c;
    TUPLE* nx;
    TUPLE* r;
    TUPLE* r2;
    int phase2;

    for (;;) {
        phase2 = (OptPhase == 2) && ((T_TY(t) & 0xf000) != 0x5000 || (~(CurFunc->pragstat >> 12) & 1) != 0);
        FactCanonSort(t);
        if (phase2 || T_OP(t) == OPCMP) {
            t = Factoring(t, parent);
            FactCanonSort(t);
        }
        if (T_ISLEAF(t))
            break;
        c = T_SRC(t);
        r2 = 0;
        for (;;) {
            // next operand that is an optimized convert node
            for (;;) {
                if (c == 0)
                    goto done;
                nx = T_NEXT(c);
                if (!T_ISLEAF(c)) {
                    r = OptTree(c, t);
                    if (T_OP(r) == OPCONVERT)
                        break;
                }
                c = nx;
            }
            if (phase2 && (r2 = OptPopLengthConvert(t, r, parent)) != 0)
                break;
            if (T_TY(r) == 0x5008 && T_TY(T_SRC(r)) == 0x5004 && (~(CurFunc->pragstat >> 12) & 1) != 0 &&
                (r2 = OptPopFloatConvert(t, parent, r)) != 0)
                return r2;
            c = nx;
        }
        if (r2 != t) {
            OptTree(t, r2);
            return r2;
        }
    }
done:
    OptPeeps(t, parent);
    return OptConstFold(t, parent);
}

// 10bb1060: pop float<->double converts out of float arithmetic. regs: t in edi
TUPLE* __fastcall OptPopFloatConvert(TUPLE* t, TUPLE* parent, TUPLE* r)
{
    TUPLE* s;
    TUPLE* tmp;

    switch (T_OP(t)) {
    case OPCONVERT:
        if (T_TY(t) == 0x5004) {
            s = T_SRC(r);
            OptPopOpr(parent, t, s);
            T_SRC(r) = 0;
            TupFree(r);
            T_SRC(t) = 0;
            TupFree(t);
            return s;
        }
        break;
    case OPNEG:
        OptRetypeOp(t, 0x5004);
        OptPopOpr(parent, t, r);
        tmp = T_SRC(r);
        T_SRC(r) = t;
        T_SRC(t) = tmp;
        return r;
    case OPADD:
    case OPSUB:
    case OPMUL:
    case OPDIV:
        s = T_SRC(t);
        if (T_NEXT(T_NEXT(s)) != 0 /* *(int*)*puVar5 == 0 */)
            break;
        if (s == r)
            s = T_NEXT(r);
        if (T_OP(s) == OPCONVERT) {
            if (T_TY(T_SRC(s)) != 0x5004)
                break;
            OptRetypeOp(t, 0x5004);
            OptPopOpr(parent, t, r);
            tmp = T_SRC(r);
            T_SRC(r) = t;
            if (T_SRC(t) == r) {
                T_SRC(t) = tmp;
                T_NEXT(tmp) = T_SRC(s);
                T_SRC(s) = 0;
                TupFree(s);
            } else {
                T_SRC(t) = T_SRC(s);
                T_NEXT(T_SRC(s)) = tmp;
                T_SRC(s) = 0;
                TupFree(s);
            }
            return r;
        }
        if (T_OP(s) == OPFCONST && OptDoubleConstMakeSingle(s) != 0) {
            OptRetypeOp(t, 0x5004);
            OptPopOpr(parent, t, r);
            tmp = T_SRC(r);
            T_SRC(r) = t;
            if (T_SRC(t) == r) {
                T_SRC(t) = tmp;
                T_NEXT(tmp) = s;
            } else {
                T_SRC(t) = s;
                T_NEXT(s) = tmp;
            }
            return r;
        }
        break;
    case OPCMP:
        s = T_SRC(t);
        if (s == r)
            s = T_NEXT(r);
        if (T_OP(s) == OPCONVERT) {
            if (T_TY(T_SRC(s)) == 0x5004) {
                T_TY(t) = 0x5004;
                OptRemoveCvt(t, r);
                OptRemoveCvt(t, s);
                return t;
            }
        } else if (T_OP(s) == OPFCONST && OptDoubleConstMakeSingle(s) != 0) {
            T_TY(t) = 0x5004;
            OptRemoveCvt(t, r);
            return t;
        }
    }
    return 0;
}

// 10bb12a0: a double constant exactly representable as a float becomes a float constant
int __fastcall OptDoubleConstMakeSingle(TUPLE* k)
{
    float f;
    double d = *(double*)&k->u.fcon.value[0];

    if (d > -3.4028234663852886e+38 && d < 3.4028234663852886e+38) {
        f = (float)d;
        if ((double)f == d) {
            *(double*)&k->u.fcon.value[0] = (double)f;
            T_TY(k) = 0x5004;
            return 1;
        }
    }
    return 0;
}

// 10bb1380: replace old in parent's operand list by nw. regs: parent in esi, nw in ebx
void __fastcall OptPopOpr(TUPLE* parent, TUPLE* old, TUPLE* nw)
{
    TUPLE* prev;
    TUPLE* l;

    if (parent != 0) {
        prev = 0;
        for (l = T_SRC(parent); l != 0; l = T_NEXT(l)) {
            if (l == old)
                break;
            prev = l;
        }
        TupUnlinkSrc(parent, old);
        if (prev != 0) {
            TupInsertAfterLeaf(parent, prev, nw);
            return;
        }
        T_NEXT(nw) = T_SRC(parent);
        T_SRC(parent) = nw;
    }
}

// 10bb13c0: replace node in parent's operands by node's own operand. regs: parent ebx, node esi
void __fastcall OptRemoveCvt(TUPLE* parent, TUPLE* node)
{
    TUPLE* prev = 0;
    TUPLE* l;
    TUPLE* s;

    for (l = T_SRC(parent); l != 0 && l != node; l = T_NEXT(l))
        prev = l;
    TupUnlinkSrc(parent, node);
    s = T_SRC(node);
    T_SRC(node) = 0;
    if (prev != 0) {
        TupInsertAfterLeaf(parent, prev, s);
        TupFree(node);
        return;
    }
    T_NEXT(s) = T_SRC(parent);
    T_SRC(parent) = s;
    TupFree(node);
}

// 10bb1420: give an operation and its result temp the type 0x5004 (every caller passes it, so c2's code has the
// constant folded in and never reads ty)
void __fastcall OptRetypeOp(TUPLE* t, TY ty)
{
    TUPLE* d;
    SYM* s;

    T_TY(t) = 0x5004;
    d = T_DST(t);
    T_TY(d) = 0x5004;
    s = d->u.reg.sym;
    s->ty = 0x5004;
    s->size = 4;
}

// 10bb1440: paren(convert(float x)) => the paren is done in float
TUPLE* __fastcall OptPopParenConvert(TUPLE* t)
{
    TUPLE* c = T_SRC(t);
    TUPLE* d1;
    TUPLE* d2;
    TUPLE* tmp;
    TUPLE* r = t;

    if (T_OP(c) == OPCONVERT && T_TY(T_SRC(c)) == 0x5004) {
        T_TY(t) = 0x5004;
        d2 = T_DST(c);
        d1 = T_DST(t);
        T_DST(t) = d2;
        T_DST(c) = d1;
        d2->u.reg.sym->def = t;
        d1->u.reg.sym->def = c;
        T_TY(d2) = 0x5004;
        d2->u.reg.sym->ty = 0x5004;
        d2->u.reg.sym->size = 4;
        tmp = T_SRC(c);
        T_SRC(c) = d2;
        T_SRC(t) = tmp;
        r = c;
    }
    return r;
}

// 10bb14a0: pop the convert r (an operand of t) above t; returns the new tree or 0
TUPLE* __fastcall OptPopLengthConvert(TUPLE* t, TUPLE* r, TUPLE* parent)
{
    TY tyC = T_TY(T_SRC(r));
    TY tyT = T_TY(t);
    unsigned szT = tyT & 0xfff;
    unsigned szC = tyC & 0xfff;
    u16 clsC;
    unsigned cc;
    TUPLE* c;
    TUPLE* k;
    TUPLE* res;

    if (szC <= szT && ((1u << (tyC >> 12)) & 0x1e) != 0 && ((1u << (tyT >> 12)) & 0x1e) != 0) {
        switch (T_OP(t)) {
        case OPAND:
        case OPOR:
        case OPXOR:
            return OptTryBinPopCvt(t, r, tyC, parent);
        case OPSHR:
            clsC = tyC >> 12;
            if ((((clsC == 1) == ((tyT & 0xf000) == 0x1000)) || (clsC == 2 && szC != szT)) && r == T_SRC(t)) {
                if (szT <= 4) {
pop:
                    k = OptInsertConvert(T_SRC(t), t, tyC);
                    if (!T_ISLEAF(k)) {
                        TupDetachInstrMemRefRegs(k);
                        T_MARK(k) = 2;
                    }
                    return OptPopCvt(t, r, tyC, parent);
                }
                c = T_NEXT(T_SRC(t));       // the shift count
                if (T_KIND(c) == TK_ICONST) {
                    int hi = ((int*)&c->u.icon.value)[1];
                    if (hi >= 0 && (hi > 0 || szC * 8 <= (unsigned)c->u.icon.value) && clsC == 2) {
                        TUPLE* z = TupMakeIntConst(tyC, 0);
                        OptHoistOutSideEffect(T_SRC(r));
                        TupReplaceSrc(r, T_SRC(r), z);
                        return 0;
                    }
                    if (hi < 1 && (hi < 0 || (unsigned)c->u.icon.value < 0x20))
                        goto pop;
                }
            }
            break;
        case OPCMP:
            if (parent == 0) {
                if (TuRoot == 0)
                    return 0;
                cc = *(u8*)((char*)TuRoot + 10) & 0xf;
            } else {
                cc = parent->u.q.cc;
            }
            if (cc != 2 && cc != 1) {
                if (szT == szC)
                    return 0;
                if ((tyT & 0xf000) == 0x2000 && (tyC & 0xf000) == 0x1000)
                    tyC = (tyC & 0xfff) | 0x2000;
            }
            c = T_SRC(t);
            if (T_OP(c) == OPCONVERT && T_OP(T_NEXT(c)) == OPCONVERT) {
                TUPLE* o = (c == r) ? T_NEXT(c) : c;
                if ((TY_CLASS(tyC) == 1) != ((T_TY(T_SRC(o)) & 0xf000) == 0x1000)) {
                    if (TY_CLASS(tyC) == 2)
                        return 0;
                    if ((tyC & 0xfff) <= (T_TY(T_SRC(o)) & 0xfff))
                        return 0;
                }
            }
            res = OptTryBinPopCvt(t, r, tyC, parent);
            if (res == 0)
                return 0;
            if (res != t) {
                OptLiftSrc(res, parent);
                return t;
            }
            return res;
        }
    }
    return 0;
}

// 10bb1760: pop converts through a binary operator whose other operands are constants or converts
TUPLE* __fastcall OptTryBinPopCvt(TUPLE* t, TUPLE* r, TY ty, TUPLE* parent)
{
    TUPLE* l;
    TUPLE* d;
    TUPLE* n;
    SYM* s;
    TY tyy;
    TY ct;

    for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
        if (l == r)
            continue;
        if (T_KIND(l) != TK_ICONST) {
            if (T_OP(l) != OPCONVERT)
                continue;
            ct = T_TY(T_SRC(l));
            if (TyIsLessPrecise(ct, ty) != 0)
                continue;
            if ((TY_CLASS(ct) == 1) != (TY_CLASS(ty) == 1))
                continue;
        }
        tyy = ty;
        if (T_KIND(l) != TK_ICONST) {
            if (T_OP(l) == OPCONVERT) {
                ct = T_TY(T_SRC(l));
                if (TyIsLessPrecise(ct, ty) == 0) {
                    if (ct == tyy) {
                        l = OptLiftSrc(l, t);
                    } else {
                        d = T_DST(l);
                        T_TY(l) = tyy;
                        SymFree(d->u.reg.sym->base);
                        s = SymMakeTmpReg(tyy);
                        d->u.reg.sym = s;
                        T_TY(d) = tyy;
                        if (s->base->equivNext == 0)
                            s->def = l;
                        else
                            SymSetSyDef(s, l);
                        l = OptPushShortConvertWayDown(l, t);
                    }
                    goto fixed;
                }
            }
            ICE(0x849);
        }
        if (T_OP(t) == OPAND && TY_CLASS(T_TY(t)) == 1) {
            if ((__int64)TupFixIval(l->u.icon.value, T_TY(t)) != l->u.icon.value)
                tyy = (tyy & 0xfff) | 0x2000;
        }
        if ((__int64)TupFixIval(l->u.icon.value, tyy) == l->u.icon.value) {
            T_TY(l) = tyy;
fixed:
            if (T_NEXT(T_NEXT(T_SRC(t))) != 0) {
                TupUnlinkSrc(t, l);
                TupUnlinkSrc(t, r);
                n = TupMakeTmpBinary(T_OP(t), T_TY(t), l, r, 0, 0);
                if (!T_ISLEAF(n)) {
                    TupDetachInstrMemRefRegs(n);
                    T_MARK(n) = 2;
                }
                TupAppendSrc(t, n);
                OptPopCvt(t, n, ty, parent);
                return t;
            }
            return OptPopCvt(t, r, ty, parent);
        }
    }
    return 0;
}

// 10bb19a0: remove the convert r under t, retyping t to ty
TUPLE* __fastcall OptPopCvt(TUPLE* t, TUPLE* r, TY ty, TUPLE* parent)
{
    TUPLE* d;
    TUPLE* k;
    TUPLE* res;
    SYM* s;
    SYM* e;
    TY oldty = T_TY(t);

    if (ty == T_TY(T_SRC(r))) {
        OptLiftSrc(r, t);
    } else {
        d = T_DST(r);
        T_TY(r) = ty;
        SymFree(d->u.reg.sym->base);
        s = SymMakeTmpReg(ty);
        d->u.reg.sym = s;
        T_TY(d) = ty;
        if (s->base->equivNext == 0) {
            s->def = r;
        } else {
            for (e = s->base; e != 0; e = e->equivNext) {
                if (e == s)
                    e->def = r;
                else if (e->offset < s->size + s->offset && s->offset < e->size + e->offset)
                    e->def = r;
            }
        }
        OptPushShortConvertWayDown(r, t);
    }
    T_TY(t) = ty;
    if (T_OP(t) != OPCMP) {
        k = T_DST(t);
        if (T_TY(k) != ty) {
            TupChangeLeafType(k, ty);
            if (T_KIND(k) == TK_REG && k->u.reg.sym->def != 0)
                k->u.reg.reg = k->u.reg.sym;
        }
    }
    res = OptInsertConvert(t, parent, oldty);
    if (!T_ISLEAF(res)) {
        TupDetachInstrMemRefRegs(res);
        T_MARK(res) = 2;
    }
    OptChanged = 1;
    return res;
}

// 10bb1ab0: phase 3 of the pure-expression optimizer: lengthen/shorten fixups, peepholes, constant folding
__declspec(noinline) TUPLE* __fastcall OptFixup(TUPLE* t, TUPLE* parent);
__declspec(noinline) TUPLE* __fastcall OptLiftSrc(TUPLE* instr, TUPLE* parent);
TUPLE* __fastcall OptCleanupHelper(TUPLE* t, TUPLE* parent, int flag)
{
    TUPLE* c;
    TUPLE* nx;
    TUPLE* r;
    int sub = 0;

    if (T_OP(t) == OPCONVERT)
        t = OptPushLengthConvert(t, parent, 0);
    if (!T_ISLEAF(t) && flag != 0) {
        switch (T_OP(t)) {
        case OPCONVERT:
        case OPNEG:
        case OPADD:
        case OPSUB:
        case OPMUL:
            sub = 1;
        }
    }
    for (c = T_SRC(t); c != 0; c = nx) {
        nx = T_NEXT(c);
        if (!T_ISLEAF(c))
            OptCleanupHelper(c, t, sub);
        else if (Wvm_flag != 0)
            OptLengthenShorten(t, c);
    }
    t = OptFixup(t, parent);
    if (Wvm_flag == 0 || T_OP(t) != OPCONVERT)
        t = OptPeeps(t, parent);
    r = OptConstFold(t, parent);
    if (Wvm_flag != 0 && !T_ISLEAF(r)) {
        for (c = T_SRC(r); c != 0; c = nx) {
            nx = T_NEXT(c);
            if (T_OP(c) == OPCONVERT && T_OP(T_SRC(c)) == OPCONVERT &&
                (T_TY(c) & 0xfff) < (T_TY(T_SRC(c)) & 0xfff) && T_TY(c) == T_TY(T_SRC(T_SRC(c)))) {
                OptLiftSrc(T_SRC(c), c);
                OptLiftSrc(c, r);
            }
        }
    }
    return r;
}

// 10bb1c20: collapse convert(convert(x))
TUPLE* __fastcall OptFoldConvert(TUPLE* t, TUPLE* parent)
{
    TUPLE* c;
    TY ty;
    TY ty2;
    TUPLE* d;

    if (T_OP(t) == OPCONVERT) {
        for (;;) {
            TY tyc;
            c = T_SRC(t);
            ty = T_TY(t);
            tyc = T_TY(c);
            if (ty == tyc) {
                OptLiftSrc(t, parent);
                OptChanged = 1;
                return c;
            }
            if (((1u << (ty >> 12)) & 0x1e) == 0)
                return t;
            if ((tyc & 0xfff) < (ty & 0xfff))
                return t;
            if (T_OP(c) != OPCONVERT)
                return t;
            ty2 = T_TY(T_SRC(c));
            if (((1u << (ty2 >> 12)) & 0x1e) == 0)
                return t;
            if ((tyc & 0xfff) <= (ty2 & 0xfff) && (ty2 & 0xfff) < 5)
                break;
            if ((tyc & 0xfff) < (ty2 & 0xfff))
                return t;
            if (ty2 != ty)
                return t;
            if (T_ISLEAF(T_SRC(c)))
                return t;
            d = T_DST(c);
            d->u.reg.sym = SymMakeEquiv(d->u.reg.sym, ty, ty & 0xfff, 0);
            T_TY(d) = ty;
            T_TY(c) = ty;
            OptLiftSrc(t, parent);
            OptChanged = 1;
            t = c;
            if (T_OP(c) != OPCONVERT)
                return c;
        }
        OptLiftSrc(c, t);       // [unverified] which node is lifted
        OptChanged = 1;
    }
    return t;
}

// 10bb1da0: widen a sub-int operand of t to 32 bits (WVM). regs: t in eax, leaf in edi
TUPLE* __fastcall OptLengthenShorten(TUPLE* t, TUPLE* leaf)
{
    TY ty = T_TY(leaf);

    if (((1u << (ty >> 12)) & 0x1e) != 0) {
        switch (T_OP(t)) {
        case OPCONVERT:
            if ((T_TY(t) & 0xfff) == 4)
                return leaf;
            break;
        case OPNOT:
        case OPNEG:
        case OPADD:
        case OPMUL:
        case OPAND:
        case OPOR:
        case OPXOR:
        case OPCMP:
            break;
        default:
            return leaf;
        case OPSHL:
            if (leaf == T_SRC(t))
                return leaf;
        }
        if (T_ISLEAF(leaf) && (ty & 0xfff) < 4) {
            OptInsertConvert(leaf, t, (TY)((ty & 0xf004) | 4));
            if (T_OP(t) != OPCONVERT)
                return OptInsertConvert(t, 0, ty);     // [unverified] parent of t is not available here
        }
    }
    return leaf;
}

// 10bb1e70: convert(x) op convert(y) of a shortening convert: do the operation at the wider type
TUPLE* __fastcall OptPopShortenConvert(TUPLE* t, TUPLE* parent)
{
    TUPLE* c;
    TUPLE* l;
    TUPLE* nx;
    TUPLE* s;
    TUPLE* r;
    TUPLE* d;
    SYM* sy;
    TY tyc;
    TY tyx;
    TY tyn;
    unsigned szx;

    switch (T_OP(t)) {
    case OPNOT:
    case OPADD:
    case OPMUL:
    case OPAND:
    case OPOR:
    case OPXOR:
        c = T_SRC(t);
        if (T_OP(c) == OPCONVERT) {
            tyc = T_TY(c);
            szx = T_TY(T_SRC(c)) & 0xfff;
            if ((tyc & 0xfff) < szx && ((1u << (T_TY(T_SRC(c)) >> 12)) & 0x1e) != 0 &&
                ((1u << (tyc >> 12)) & 0x1e) != 0 && (tyc & 0xfff) < 4) {
                for (l = T_NEXT(c); l != 0; l = T_NEXT(l)) {
                    if (T_OP(l) != OPCONVERT)
                        return t;
                    if (szx != (T_TY(T_SRC(l)) & 0xfff))
                        return t;
                    if (tyc != T_TY(l))
                        return t;
                }
                tyn = (tyc & 0xf000) | szx;
                for (l = T_SRC(t); l != 0; l = nx) {
                    nx = T_NEXT(l);
                    s = T_SRC(l);
                    T_SRC(l) = 0;
                    if (T_ISLEAF(s))
                        s->u.leaf.lflags &= 0xef;
                    SymFree(T_DST(l)->u.reg.sym->base);
                    r = TupReplaceSrc(t, l, s);
                    if (T_TY(r) != tyn)
                        OptInsertConvert(r, t, tyn);
                }
                d = T_DST(t);
                T_TY(t) = tyn;
                sy = SymMakeEquiv(d->u.reg.sym, tyn, szx, 0);
                d->u.reg.sym = sy;
                if (T_KIND(d) == TK_REG && sy->def != 0)
                    d->u.reg.reg = sy;
                T_TY(d) = tyn;
                t = OptInsertConvert(t, parent, tyc);
                OptChanged = 1;
            }
        }
        break;
    case OPNEG:
    case OPSHL:
        c = T_SRC(t);
        if (T_OP(c) == OPCONVERT) {
            tyc = T_TY(c);
            tyx = T_TY(T_SRC(c));
            szx = tyx & 0xfff;
            if ((tyc & 0xfff) < szx && ((1u << (tyx >> 12)) & 0x1e) != 0 && ((1u << (tyc >> 12)) & 0x1e) != 0 &&
                (tyc & 0xfff) < 4) {
                tyn = (tyc & 0xf000) | szx;
                OptLiftSrc(c, t);
                d = T_DST(t);
                T_TY(t) = tyn;
                sy = SymMakeEquiv(d->u.reg.sym, tyn, szx, 0);
                d->u.reg.sym = sy;
                if (T_KIND(d) == TK_REG && sy->def != 0)
                    d->u.reg.reg = sy;
                T_TY(d) = tyn;
                if (tyn != T_TY(T_SRC(t)))
                    OptInsertConvert(T_SRC(t), t, tyn);
                r = OptInsertConvert(t, parent, tyc);
                OptChanged = 1;
                return r;
            }
        }
    }
    return t;
}

// 10bb2120
TUPLE* __fastcall OptFixup(TUPLE* t, TUPLE* parent)
{
    if (Wvm_flag != 0)
        t = OptPopShortenConvert(t, parent);
    switch (T_OP(t)) {
    case OPADD:
        return FactUnary(t, parent, 0);
    case OPSHR:
        if (T_OP(T_SRC(t)) == OPAND) {
            OptDistrib(&t, OPAND, parent);
            return t;
        }
        break;
    case OPCONVERT:
        if (Wvm_flag != 0)
            return OptFoldConvert(t, parent);
        break;
    case OPCMP:
        return t;
    default:
        break;
    }
    return t;
}

// 10bb21d0: make the memory reference leaf address bytes [off, off+size) of what it addressed
void __fastcall OptModifyAddr(TUPLE* leaf, int size, long off)
{
    TUPLE* b;
    TUPLE* d;
    TUPLE* k;
    TUPLE* n;
    TUPLE* s;
    TY bt;
    int savedPhase;
    unsigned low;
    int al;

    switch (T_KIND(leaf)) {
    case TK_SYM:
        leaf->u.sym.u.sym = SymMakeEquiv(leaf->u.sym.u.sym, (TY)((T_TY(leaf) & 0xf000) | size), size, off);
        break;
    case TK_INDIR:
        b = T_BASE(leaf);
        bt = T_TY(b);
        if (!T_ISSYMREF(b) || (d = T_DEF(b)) == 0 || T_MARK(d) != 2) {
            k = TupAlloc(TK_ICONST);
            T_OP(k) = OPICONST;
            T_TY(k) = bt;
            k->u.icon.value = TupFixIval((__int64)off, bt);
            n = TupMakeTmpBinary(OPADD, bt, b, k, 0, 0);
            if (!T_ISLEAF(n)) {
                TupDetachInstrMemRefRegs(n);
                T_MARK(n) = 2;
            }
        } else {
            if (T_OP(d) == OPASSIGN) {
                s = T_SRC(d);
                TupUnlinkSrc(d, s);
                k = TupMakeIntConst(bt, (__int64)off);
                n = TupMakeTmpBinary(OPADD, bt, s, k, 0, 0);
                if (!T_ISLEAF(n)) {
                    TupDetachInstrMemRefRegs(n);
                    T_MARK(n) = 2;
                }
                TupAppendSrc(d, n);
            } else {
                k = TupMakeIntConst(bt, (__int64)off);
                d = TupMakeTmpBinary(OPADD, bt, d, k, 0, 0);
                if (!T_ISLEAF(d)) {
                    TupDetachInstrMemRefRegs(d);
                    T_MARK(d) = 2;
                }
            }
            savedPhase = OptPhase;
            OptPhase = 3;
            n = OptCleanupHelper(d, 0, 1);
            OptPhase = savedPhase;
        }
        if (!T_ISLEAF(n)) {
            d = T_DST(n);
            if (T_ISLEAF(d)) {
                if (d->u.leaf.lflags & 0x10)
                    d = TupCopy(d);
                d->u.leaf.lflags |= 0x10;
            }
            n = d;
        }
        leaf->u.mem.pas = ItfNewPAS(leaf->u.mem.pas, off, size);
        n->u.leaf.lflags |= 0x20;
        T_BASE(leaf) = n;
        low = (1u << (leaf->u.mem.align - 1)) | off;
        low = ~(low - 1) & low;
        al = 0;
        while ((low >>= 1) != 0)
            al++;
        leaf->u.mem.align = al + 1;
        break;
    }
    TupChangeLeafType(leaf, (TY)((T_TY(leaf) & 0xf000) | size));
}

// 10bb2410
int __fastcall OptIsDataRef(TUPLE* l)
{
    unsigned char k;

    if (T_KIND(l) == TK_INDIR)
        return 1;
    if (T_KIND(l) != TK_SYM)
        return 0;
    k = l->u.sym.u.sym->kind;
    if (k == SK_TMP || k == SK_AUTO || k == SK_PARAM || k == SK_TA)
        return 0;
    return 1;
}

// 10bb2440: (mem >> 8*k) of a size 1 or 2 piece: read just that piece at offset k
TUPLE* __fastcall OptShiftRightByOffset(TUPLE* t, int size)
{
    TUPLE* m = T_SRC(t);
    TUPLE* k = T_NEXT(m);
    __int64 sh;
    int avail;
    int byteoff;

    if (OptIsDataRef(m) && T_KIND(k) == TK_ICONST) {
        sh = k->u.icon.value;
        if (sh % 8 == 0 && (T_KIND(m) != TK_SYM || (m->u.sym.u.sym->fl7 & 4) == 0)) {
            avail = (T_TY(t) & 0xfff) - (int)(sh / 8);
            if (size == 0 || avail < size)
                size = avail;
            byteoff = (int)sh / 8;
            if (size == 1 || (size == 2 && (byteoff & 1) == 0)) {
                OptModifyAddr(m, size, byteoff);
                T_OP(t) = OPCONVERT;
                TupRemoveSrc(t, k);
                return t;
            }
        }
    }
    return 0;
}

// 10bb2530: (x >> n) & 0xff / 0xffff: extract the byte or word directly
TUPLE* __fastcall OptExtractUnsigned(TUPLE* t, TUPLE* parent)
{
    TUPLE* x = T_SRC(t);
    TUPLE* mask = T_NEXT(x);
    TUPLE* r;
    int size;

    if (T_KIND(mask) == TK_ICONST && (T_TY(mask) & 0xf000) != 0x1000) {
        if (mask->u.icon.value == 0xff) {
            size = 1;
        } else {
            if (mask->u.icon.value != 0xffff)
                return 0;
            size = 2;
        }
        r = OptShiftRightByOffset(x, size);
        if (r != 0) {
            TupRemoveSrc(t, mask);
            OptPeeps(t, parent);
            return r;
        }
    }
    return 0;
}

// 10bb25a0: recognise (old & ~mask) | (new << k) stores to a bitfield-like piece of memory and narrow the store
TUPLE* __fastcall OptBitfieldStores(TUPLE* t, TUPLE** pdst)
{
    TUPLE* dst = *pdst;
    TUPLE* s;
    TUPLE* old;
    TUPLE* mask;
    TUPLE* nv = 0;
    TUPLE* z;
    TUPLE* sh;
    int nbits = 0;
    int pat;
    __int64 mv;
    TY oty;
    int size;
    int i;
    unsigned sz;

    if (T_KIND(dst) != TK_INDIR) {
        if (T_KIND(dst) != TK_SYM)
            return 0;
        if (dst->u.sym.u.sym->kind == SK_TMP || dst->u.sym.u.sym->kind == SK_AUTO ||
            dst->u.sym.u.sym->kind == SK_PARAM || dst->u.sym.u.sym->kind == SK_TA)
            return 0;
    }
    s = T_SRC(t);
    if (T_OP(s) == OPAND) {
        old = T_SRC(s);
        mask = T_NEXT(old);
    } else {
        if (T_OP(s) != OPOR)
            return 0;
        old = T_SRC(s);
        nv = T_NEXT(old);
        if (nv == 0 || T_NEXT(nv) != 0)
            return 0;
        if (T_OP(old) != OPAND)
            return 0;
        old = T_SRC(old);
        mask = T_NEXT(old);
        if (mask == 0 || T_NEXT(mask) != 0)
            return 0;
        nbits = ~0ULL;
        if (T_KIND(nv) == TK_ICONST) {
            nbits = nv->u.icon.value;
        } else if (T_OP(nv) == OPAND) {
            TUPLE* q = T_SRC(nv);
            if (T_KIND(q) == TK_ICONST)
                nbits = q->u.icon.value;
        } else if (T_OP(nv) == OPSHL) {
            TUPLE* q = T_SRC(nv);
            TUPLE* c;
            if (T_KIND(q) == TK_ICONST) {
                c = T_NEXT(q);
                if (T_KIND(c) == TK_ICONST)
                    nbits = (unsigned __int64)q->u.icon.value << (int)c->u.icon.value;
            }
        }
    }
    if (TupCmpInstrs(dst, old) != 0 || TupQuerySideEffectHelper(dst, 1) != 0 || SduTreeQuerySideEffect2(dst) != 0 ||
        T_KIND(mask) != TK_ICONST)
        return 0;
    oty = T_TY(old);
    size = oty & 0xfff;
    mv = mask->u.icon.value;
    if (((unsigned __int64)mv & nbits) != 0)
        return 0;
    // the preserved bits must be everything but one aligned 1, 2 or 4 byte piece
    pat = 0xff;
    for (i = 0; i < size; i++) {
        if (TupFixIval(~pat, oty) == mv)
            goto found1;
        pat = pat << 8;
    }
    pat = 0xffff;
    for (i = 0; i < size; i += 2) {
        if (TupFixIval(~pat, oty) == mv)
            goto found2;
        pat = pat << 16;
    }
    i = 0;
    pat = 0xffffffff;
    for (; i < size; i += 4) {
        unsigned cls = oty >> 12;
        unsigned __int64 pp;
        if (cls == 2)
            pp = ~pat >> ((8 - (oty & 0xfff)) * 8);
        else
            pp = (unsigned __int64)~pat >> ((8 - (oty & 0xfff)) * 8);
        if (pp == (unsigned __int64)mv)
            goto found4;
        pat = pat << 8;
    }
    return 0;
found1:
    sz = 1;
    goto narrow;
found2:
    sz = 2;
    goto narrow;
found4:
    sz = 4;
narrow:
    if (nv == 0) {
        z = TupAlloc(TK_ICONST);
        T_OP(z) = OPICONST;
        T_TY(z) = T_TY(t);
        z->u.icon.value = TupFixIval(0, T_TY(t));
        nv = z;
    } else {
        sh = s;
        if (T_KIND(nv) == TK_ICONST) {
            nv->u.icon.value = TupFixIval(nv->u.icon.value >> (8 * i), T_TY(nv));
        } else if (i != 0) {
            TUPLE* cnt;
            if (T_OP(nv) != OPSHL)
                return 0;
            cnt = T_SRC(nv);
            if (T_KIND(cnt) != TK_ICONST)
                return 0;
            if (cnt->u.icon.value != (__int64)i * 8)
                return 0;
            sh = nv;
            nv = cnt;
        }
        TupUnlinkSrc(sh, nv);
    }
    TupReplaceSrc(t, s, nv);
    OptModifyAddr(dst, sz, i);
    T_TY(t) = (TY)((T_TY(t) & 0xf000) | sz);
    {
        TUPLE* d = T_DST(t);
        if (T_TY(d) != T_TY(t)) {
            TupChangeLeafType(d, T_TY(t));
            if (T_KIND(d) == TK_REG && d->u.reg.sym->def != 0)
                d->u.reg.reg = d->u.reg.sym;
        }
    }
    OptInsertConvert(T_SRC(t), t, (TY)((T_TY(t) & 0xf000) | sz));
    return t;
}

__forceinline static TUPLE* OptZeroConst(TY ty)
{
    return (ty & 0xf000) == 0x5000 ? TupMakeFloatConst(ty, Flzero.w) : TupMakeIntConst(ty, 0);
}

// 10bb29f0: the peephole optimizer for one tree node t (parent = the node holding it, or 0 at the root)
TUPLE* __fastcall OptPeeps(TUPLE* t, TUPLE* parent)
{
    TUPLE* l;
    TUPLE* nx;
    TUPLE* c;       // first operand
    TUPLE* d;       // second operand
    TUPLE* k;
    TUPLE* m;
    TUPLE* w;
    TUPLE* prevkeep;
    TUPLE* r;
    unsigned op;
    int identity, degenerate;
    TY ty;

    if (T_ISLEAF(t))
        return t;
    for (;;) {
        for (l = T_SRC(t); l != 0; l = nx) {
            nx = T_NEXT(l);
            if (T_SRC(t) == l && nx == 0)
                break;
            if (((1u << T_KIND(l)) & 0x380) != 0 && (l != T_SRC(t) || TupIsCommutative(t) != 0)) {
                /* identity / degenerate constant */
                k = OptIdentityCst(T_OP(t), T_TY(t));
                if ((T_TY(t) & 0xf000) == 0x5000)
                    identity = k != 0 && _FMcompare(k->u.fcon.value, 1, l->u.fcon.value) != 0;
                else
                    identity = k != 0 && l->u.icon.value == k->u.icon.value;
                if (k != 0)
                    TupFree(k);
                k = OptDegenerateCst(T_OP(t), T_TY(t));
                if ((T_TY(t) & 0xf000) == 0x5000)
                    degenerate = k != 0 && _FMcompare(k->u.fcon.value, 1, l->u.fcon.value) != 0;
                else
                    degenerate = k != 0 && l->u.icon.value == k->u.icon.value;
                if (k != 0)
                    TupFree(k);
                if (identity) {
                    OptHoistOutSideEffect(l);
                    TupRemoveSrc(t, l);
                    OptChanged = 1;
                    continue;
                }
                if (degenerate) {
                    TupUnlinkSrc(t, l);
                    OptHoistOutSideEffect(t);
                    if (T_SRC(t) != 0)
                        TupFreeList(T_SRC(t));
                    T_SRC(t) = l;
                    OptLiftSrc(t, parent);
                    OptChanged = 1;
                    return l;
                }
            } else if (T_OP(l) == T_OP(t) && T_TY(t) == T_TY(l) &&
                       (((T_TY(l) & 0xf000) == 0x5000) ? FPMIsTupAssociative(T_OP(t)) != 0 : TupIsCommutative(t) != 0)) {
                /* nested operator of the same kind: merge the operands */
                if (nx == 0)
                    nx = T_SRC(l);
                TupTransferSrcs(t, l);
                TupRemoveSrc(t, l);
            }
        }
        c = T_SRC(t);
        if (T_NEXT(c) == 0 && TupIsOpcodeUnary(T_OP(t)) == 0) {
            t = OptLiftSrc(t, parent);
            goto relift;
        }
        d = T_NEXT(c);
        op = T_OP(t);
        switch (op) {
        case OPCONVERT:
        {   /* shrink convert(convert(x)) */
            while (T_OP(c) == OPCONVERT) {
                TY cty = T_TY(c);
                TY sty = T_TY(T_SRC(c));
                TY tty = T_TY(t);
                if (TyIsLessPrecise(cty, sty) != 0 && TyIsLessPrecise(cty, tty) != 0)
                    break;
                if (((1u << (cty >> 12)) & 0x1e) != 0 && ((1u << (sty >> 12)) & 0x1e) != 0 &&
                    ((TY_CLASS(cty) == 2 && (sty & 0xf000) == 0x1000) ||
                     (((sty ^ cty) & 0xfff) == 0 && TY_CLASS(cty) == 1 && (sty & 0xf000) == 0x2000)))
                    break;
                if ((tty & 0xf000) == 0x5000 && cty == 0x1008 && sty == 0x2008)
                    break;
                if (TY_CLASS(sty) == 5 &&
                    ((((1u << (cty >> 12)) & 0x1e) != 0 && (cty & 0xfff) == 8 && ((1u << (tty >> 12)) & 0x1e) != 0 &&
                      (tty & 0xfff) < 8) ||
                     (cty == 0x2004 && tty == 0x1004)))
                    break;
                c = OptLiftSrc(c, t);
                OptChanged = 1;
            }
            if (T_TY(t) != T_TY(c))
                return t;
            t = OptLiftSrc(t, parent);
            break;
        }
        case 0x293:     /* OPNEG */
            if (OptTryNeg(c, t, (OptPhase == 3) + 2) != 0) {
                r = OptLiftSrc(t, parent);
                OptChanged = 1;
                return r;
            }
            return t;
        case 0x294:     /* OPPAREN */
            if ((T_KIND(c) == TK_ICONST && (c->u.leaf.lflags2 & 0x40) == 0) || T_KIND(c) == TK_FCONST) {
                r = OptLiftSrc(t, parent);
                OptChanged = 1;
                return r;
            }
            return t;
        case 0x2a5:     /* OPADD */
        {   /* x + (-y) with x == y: 0;  two data addresses of one base: the difference */
            for (l = T_SRC(t); l != 0; l = nx) {
                nx = T_NEXT(l);
                if (T_OP(l) == OPNEG) {
                    TUPLE* nxm;
                    for (m = T_SRC(t); m != 0; m = nxm) {
                        nxm = T_NEXT(m);
                        if (m == l)
                            continue;
                        if (TupCmpInstrs(m, T_SRC(l)) == 0 && TupQuerySideEffectHelper(m, 1) == 0 &&
                            SduTreeQuerySideEffect2(m) == 0) {
                            OptHoistOutSideEffect(m);
                            TupRemoveSrc(t, m);
                            OptHoistOutSideEffect(l);
                            k = OptZeroConst(T_TY(l));
                            TupReplaceSrc(t, l, k);
                            OptChanged = 1;
                            goto relift;
                        }
                        if (T_KIND(m) == TK_DATAADDR && T_KIND(T_SRC(l)) == TK_DATAADDR &&
                            m->u.sym.u.sym->base == T_SRC(l)->u.sym.u.sym->base) {
                            int diff = m->u.sym.u.sym->offset - T_SRC(l)->u.sym.u.sym->offset;
                            k = TupMakeIntConst(T_TY(t), diff);
                            if (nx == m)
                                nx = nxm;
                            TupRemoveSrc(t, m);
                            TupReplaceSrc(t, l, k);
                            OptChanged = 1;
                            break;
                        }
                    }
                }
            }
        }
        /* fall through */
        default:
            if (T_TY(t) == T_TY(c))
                t = OptLiftSrc(t, parent);
            break;
        case 0x2a6:     /* OPSUB */
        if (TupCmpInstrs(c, d) == 0 && OptAreEqualTrees(c, d) != 0 &&
            ((T_TY(c) & 0xf000) != 0x5000 || (~(CurFunc->pragstat >> 12) & 1) != 0)) {
            OptHoistOutSideEffect(t);
            k = OptZeroConst(T_TY(t));
            if (parent != 0)
                TupReplaceSrc(parent, t, k);
            OptChanged = 1;
            return k;
        }
        if ((T_KIND(c) == TK_ICONST && c->u.icon.value == 0) ||
            (T_KIND(c) == TK_FCONST && (~(CurFunc->pragstat >> 12) & 1) != 0 && OptFconstIsZero(c))) {
            OptInsertUnary(d, t, 0);        // 0 - x => -x
            TupRemoveSrc(t, c);
            r = OptLiftSrc(t, parent);
            OptChanged = 1;
            return r;
        }
        if (T_KIND(c) == TK_DATAADDR && T_KIND(d) == TK_DATAADDR && c->u.sym.u.sym->base == d->u.sym.u.sym->base) {
            int diff = c->u.sym.u.sym->offset - d->u.sym.u.sym->offset;
            k = TupMakeIntConst(T_TY(t), diff);
            if (parent != 0)
                TupReplaceSrc(parent, t, k);
            OptChanged = 1;
            return k;
        }
        return t;
        case OPDIV:
            if ((T_TY(t) & 0xf000) != 0x5000)
                goto mulcase;
            if (d == 0 || T_NEXT(d) != 0)
                goto mulcase;
            {
                TUPLE* rd = T_NEXT(T_SRC(t));
                if (T_KIND(rd) != TK_FCONST)
                    goto mulcase;
                if (_FMcompare(rd->u.fcon.value, 1, &Flzero) != 0)
                    goto mulcase;
                if (!(((~(CurFunc->pragstat >> 7) & 1) != 0 && FPMIsPowTwo(T_SRC(t))) ||
                      (~(CurFunc->pragstat >> 12) & 1) != 0))
                    goto mulcase;
                // x / c  =>  x * (1 / c)
                T_OP(t) = OPMUL;
                OptFconstInvert(rd);
                k = TupMakeFloatConst(T_TY(rd), OptFlOneBuf.w);
                TupReplaceSrc(t, rd, k);
                break;
            }
        /* fall through */
        case OPMUL:
mulcase:
            l = T_SRC(t);
            prevkeep = 0;
            for (; l != 0; l = T_NEXT(l)) {
                if (T_OP(t) == OPMUL) {
                    unsigned op2 = T_OP(l);
                    if (op2 == OPSHL || op2 == OPSHR) {
                        for (m = T_SRC(t); m != 0; m = T_NEXT(m)) {
                            if (T_KIND(m) == TK_ICONST || T_KIND(m) == TK_FCONST) {
                                if (op2 == OPSHL && OptShlToMul(l) != 0) {
                                    TupTransferSrcs(t, l);
                                    TupRemoveSrc(t, l);
                                    return OptConstFold(t, parent);
                                }
                                goto neglift;
                            }
                        }
                    }
                    if (OptPass != 0 && (T_TY(l) & 0xf000) == 0x5000 && op2 == OPDIV &&
                        T_NEXT(T_NEXT(T_SRC(l))) == 0 && T_KIND(T_SRC(l)) == TK_FCONST && _FMcompare(T_SRC(l)->u.fcon.value, 1, &Flone) != 0 &&
                        ((T_KIND(T_NEXT(T_SRC(t))) == TK_FCONST && (~(CurFunc->pragstat >> 7) & 1) != 0 &&
                          FPMIsPowTwo(T_NEXT(T_SRC(t)))) ||
                         (~(CurFunc->pragstat >> 12) & 1) != 0)) {
                        // c * (1 / y)  =>  c / y
                        r = prevkeep != 0 ? prevkeep : T_NEXT(l);
                        TupUnlinkSrc(t, r);
                        TupReplaceSrc(l, T_SRC(l), r);
                        if (T_NEXT(T_SRC(t)) == 0) {
                            TupUnlinkSrc(t, l);
                            if (parent == 0) {
                                TupFree(t);
                                return l;
                            }
                            TupInsertAfterLeaf(parent, t, l);
                            TupRemoveSrc(parent, t);
                            return l;
                        }
                        return t;
                    }
neglift:
                    if (T_OP(l) == OPNEG) {
                        OptLiftSrc(l, t);
                        OptChanged = 1;
negwrap:
                        OptPeeps(t, parent);
                        t = OptInsertUnary(t, parent, 0);
                        goto relift;
                    }
                    if (T_KIND(l) == TK_ICONST) {
                        if (TupCmpIval(l, -1) == 0 && (T_OP(t) == OPMUL || l != T_SRC(t))) {
                            TupRemoveSrc(t, l);
                            goto negwrap;
                        }
                        if (TY_CLASS(T_TY(l)) == 2) {
                            __int64 v = -l->u.icon.value;
                            unsigned __int64 f = TupFixIval(v, T_TY(l));
                            if (f < (unsigned __int64)l->u.icon.value) {
                                TupUnlinkSrc(t, l);
                                if (OptTryNeg(t, parent, 1) == 0) {
                                    TupAppendSrc(t, l);
                                    return t;
                                }
                                TupAppendSrc(t, l);
                                goto negdone;
                            }
                        }
                        if (TY_CLASS(T_TY(l)) == 1 && OptTryNeg(t, parent, 0) != 0) {
negdone:
                            OptInsertUnary(t, parent, 0);
                            return OptConstFold(t, parent);
                        }
                    }
                } else {
                    // division: a constant power of two divisor becomes a shift
                    if (T_NEXT(T_SRC(t)) == l && T_KIND(l) == TK_ICONST) {
                        unsigned lo = (unsigned)l->u.icon.value;
                        int hi = (int)(l->u.icon.value >> 32);
                        if (hi >= 0 && (hi > 0 || lo != 0) && (l->u.icon.value & (l->u.icon.value - 1)) == 0 &&
                            ((T_TY(t) & 0xf000) == 0x2000 || OptIsPositive(T_SRC(t)) != 0)) {
                            ty = T_TY(t);
                            if ((ty & 0xfff) > 4)
                                ty = ((ty & 0xf000) != 0x1000) ? 0x2004 : 0x1004;
                            k = T_NEXT(T_SRC(t));
                            l->u.icon.value = TupFixIval(OptLog2(l->u.icon.value), ty);
                            l->u.h.type = ty;
                            T_OP(t) = OPSHR;
                            T_NEXT(t) = k;
                            T_NEXT(k) = 0;
                            OptChanged = 1;
                            return t;
                        }
                    }
                    if ((T_TY(t) & 0xf000) != 0x2000)
                        goto neglift;
                }
                prevkeep = l;
            }
            return t;
        case OPSHL:
            if (T_OP(c) == OPMUL && OptHasConst(c) != 0 && OptShlToMul(t) != 0) {
                TupTransferSrcs(t, c);
                TupRemoveSrc(t, c);
                OptChanged = 1;
                return OptConstFold(t, parent);
            }
            goto shifts;
        case OPAND:
            if (T_OP(c) == OPSHR && T_NEXT(T_NEXT(T_SRC(t))) == 0 && OptExtractUnsigned(t, parent) != 0) {
                OptChanged = 1;
                return t;
            }
            /* fall through */
        case OPOR:
            for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
                if (!T_ISLEAF(l)) {
                    for (m = T_SRC(t); m != 0; m = T_NEXT(m)) {
                        if (T_KIND(m) == TK_ICONST) {
                            unsigned __int64 mask;
                            if (T_OP(t) == OPAND)
                                mask = m->u.icon.value;
                            else
                                mask = TupFixIval(~m->u.icon.value, T_TY(m));
                            OptPushCstMask(t, l, mask);
                        }
                    }
                }
            }
            OptRotatePeep(t, parent, OPSHL);
            return OptRotatePeep(t, parent, OPSHR);
        case OPXOR:
            for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
                if (T_KIND(l) == TK_ICONST && TupCmpIval(l, -1) == 0 && T_SRC(t) != l) {
                    TupRemoveSrc(t, l);
                    TupUnlinkSrc(t, T_SRC(t));
                    k = TupMakeTmpUnary(OPNOT, T_TY(t), T_SRC(t), 0, 0);
                    if (!T_ISLEAF(k)) {
                        TupDetachInstrMemRefRegs(k);
                        T_MARK(k) = 2;
                    }
                    T_NEXT(k) = T_SRC(t);
                    T_SRC(t) = k;
                    goto relift;
                }
            }
            return t;
        case OPREM:
            if (T_KIND(d) == TK_ICONST) {
                if (d->u.icon.value == 0)
                    return t;
                if (d->u.icon.value == 1) {
                    OptHoistOutSideEffect(t);
                    ty = T_TY(t);
                    if (parent == 0) {
                        TupFree(t);
                        OptChanged = 1;
                        return OptZeroConst(ty);
                    }
                    k = OptZeroConst(ty);
                    TupReplaceSrc(parent, t, k);
                    OptChanged = 1;
                    return k;
                }
            }
            if (((T_TY(t) & 0xf000) == 0x1000 && OptTryNeg(d, t, 0) != 0) || (T_TY(t) & 0xf000) != 0x2000 ||
                T_KIND(d) != TK_ICONST)
                return t;
            {
                unsigned __int64 v = d->u.icon.value;
                if ((__int64)v < 0 || v == 0 || (v & (v - 1)) != 0)
                    return t;
                T_OP(t) = OPAND;
                d->u.icon.value = TupFixIval(v - 1, T_TY(d));
            }
            break;
        case OPSHR:
            if (OptPass == 2 && OptShiftRightByOffset(t, 0) != 0) {
                OptChanged = 1;
                return t;
            }
shifts:
            // (x << a) << b  =>  x << (a + b)
            if (T_OP(c) == T_OP(t)) {
                if (T_KIND(d) != TK_ICONST)
                    return t;
                m = T_NEXT(T_SRC(c));
                if (T_KIND(m) == TK_ICONST) {
                    T_SRC(t) = T_SRC(c);
                    T_NEXT(T_SRC(c)) = c;
                    T_NEXT(c) = 0;
                    T_OP(c) = OPADD;
                    if ((T_TY(c) & 0xfff) > 4) {
                        T_TY(c) = 0x1004;
                        TupChangeLeafType(T_DST(c), 0x1004);
                        T_DST(c)->u.reg.reg = T_DST(c)->u.reg.sym;
                    }
                    TupChangeLeafType(m, T_TY(c));
                    TupChangeLeafType(d, T_TY(c));
                    T_SRC(c) = m;
                    T_NEXT(m) = d;
                    T_NEXT(d) = 0;
                    OptChanged = 1;
                    return OptConstFold(m, c);
                }
            }
            if (T_KIND(d) != TK_ICONST)
                return t;
            {
                unsigned width = (T_TY(t) & 0xfff) * 8;
                int hi = (int)(d->u.icon.value >> 32);
                if (hi >= 0 && (hi > 0 || width <= (unsigned)d->u.icon.value)) {
                    if (T_OP(t) == OPSHR && (T_TY(t) & 0xf000) == 0x1000) {
                        TupReplaceSrc(t, d, TupMakeIntConst(T_TY(d), (__int64)width - 1));
                        OptChanged = 1;
                        return t;
                    }
                    k = TupMakeIntConst(T_TY(t), 0);
                    OptHoistOutSideEffect(t);
                    if (parent == 0)
                        TupFree(t);
                    else
                        TupReplaceSrc(parent, t, k);
                    OptChanged = 1;
                    return k;
                }
            }
            r = OptFoldShifts(c, 0, t, parent);
            if (r == 0) {
                OptPushCstMask(t, c, (unsigned __int64)OptAndMask(t));
                return t;
            }
            t = r;
            break;
        case OPCMP:
            {
                TUPLE* q = c;
                TUPLE* other = d;
                if (T_OP(c) == OPQUESTION || (q = d, other = c, T_OP(d) == OPQUESTION)) {
                    TUPLE* inner = T_SRC(q);
                    if (T_OP(inner) == OPCMP && T_KIND(other) == TK_ICONST) {
                        unsigned cc;
                        TUPLE* qa = T_NEXT(inner);
                        TUPLE* qb = T_NEXT(qa);
                        unsigned char ncc;
                        cc = (parent == 0) ? (*(u8*)((char*)TuRoot + 10) & 0xf) : parent->u.q.cc;
                        if ((cc == 1 || cc == 2) && T_KIND(qa) == TK_ICONST && T_KIND(qb) == TK_ICONST &&
                            qa->u.icon.value != qb->u.icon.value) {
                            if (other->u.icon.value == qb->u.icon.value) {
                                ncc = q->u.q.cc;
                                if (cc == 1)
                                    ncc = TupCCInverse[ncc];
                            } else if (other->u.icon.value == qa->u.icon.value) {
                                ncc = q->u.q.cc;
                                if (cc == 2)
                                    ncc = TupCCInverse[ncc];
                            } else {
                                goto cmpfloat;
                            }
                            if (parent != 0) {
                                SYM* ds = T_DST(inner)->u.reg.sym;
                                if (ds->base->equivNext == 0)
                                    ds->def = inner;
                                else
                                    SymSetSyDef(ds, inner);
                                w = T_NEXT(T_SRC(parent));
                                if (!T_ISLEAF(w) || !T_ISLEAF(T_NEXT(w)) ||
                                    MscIsQuestionable(T_NEXT(w), 0, T_TY(parent), inner, w, TupCCInverse[ncc]) == 0)
                                    return t;
                            }
                            if (PogoFlag != 0 && parent == 0)
                                PogoFixCBranch(TuRoot, ncc);
                            TupUnlinkSrc(q, inner);
                            if (parent == 0) {
                                *(u8*)((char*)TuRoot + 10) = (*(u8*)((char*)TuRoot + 10) & ~0xf) | (ncc & 0xf);
                                TupRemoveFromCondSetterList(TuRoot, t);
                                TupMakeCondSetterList(TuRoot, inner);
                                TupFree(t);
                            } else {
                                parent->u.q.cc = ncc;
                                TupReplaceSrc(parent, t, inner);
                            }
                            t = inner;
                        }
                    }
                }
            }
cmpfloat:
            c = T_SRC(t);
            if (T_OP(t) != OPCMP || T_TY(c) != 0x5008 || T_KIND(T_NEXT(c)) != TK_FCONST ||
                (~(CurFunc->pragstat >> 7) & 1) == 0)
                return t;
            w = c;
            if (T_ISSYMREF(c) && T_DEF(c) != 0)
                w = T_DEF(c);
            {
                TUPLE* u = w;
                while (T_OP(w) == OPPAREN)
                    w = T_SRC(w);
                if (T_OP(w) != OPCONVERT || T_TY(T_SRC(w)) != 0x5004 || OptDoubleConstMakeSingle(T_NEXT(c)) == 0)
                    return t;
                if (T_OP(u) == OPPAREN) {
                    do {
                        OptRetypeOp(u, 0x5004);
                        u = T_SRC(u);
                    } while (T_OP(u) == OPPAREN);
                }
            }
            OptLiftSrc(w, 0);
            T_TY(t) = 0x5004;
            T_TY(T_SRC(t)) = 0x5004;
            break;
        case OPQUESTION:
            r = OptSimpleQopPeeps(t, parent);
            if (r == 0)
                r = OptSingleBitQop(t, parent);
            if (r == 0)
                return t;
            t = r;
            break;
        }
        OptChanged = 1;
relift:
        if (T_ISLEAF(t))
            return t;
    }
}

// 10bb4200: last peephole pass: a + (-b) => a - b, narrow converts before stores
TUPLE* __fastcall OptFinalPeeps(TUPLE* t, TUPLE* parent)
{
    TUPLE* l;
    TUPLE* nx;
    TUPLE* x;
    TUPLE* acc;
    TUPLE* pend;
    TUPLE* keep;
    TUPLE* sub;
    TUPLE* leaf;
    SYM* s;
    TY ty;
    int intmode;

    for (l = T_SRC(t); l != 0; l = nx) {
        nx = T_NEXT(l);
        if (l->u.h.iflags & 1)
            OptFinalPeeps(l, t);
    }
    switch (T_OP(t)) {
    case OPASSIGN:
        if (Wvm_flag != 0 && T_OP(T_SRC(t)) == OPCONVERT && ((1u << T_KIND(T_DST(t))) & 0x7e) != 0 &&
            ((1u << (T_TY(t) >> 12)) & 0x1e) != 0 && (T_TY(t) & 0xfff) < 4) {
            x = T_SRC(T_SRC(t));
            if (((1u << (T_TY(x) >> 12)) & 0x1e) != 0 && (T_TY(x) & 0xfff) == 4) {
                if (!T_ISLEAF(x)) {
                    for (l = T_SRC(x); l != 0; l = T_NEXT(l)) {
                        if (!T_ISLEAF(l)) {
                            if (T_OP(l) != OPCONVERT)
                                return t;
                            x = T_SRC(l);
                            if (T_TY(x) != T_TY(T_DST(t)))
                                return t;
                            if (!T_ISLEAF(x))
                                return t;
                        }
                    }
                }
                T_SRC(t) = OptPushShortConvert(T_SRC(t), t);
            }
        }
        break;
    case OPADD:
        intmode = (T_TY(t) & 0xf000) != 0x5000;
        acc = 0;
        pend = 0;
        for (l = T_SRC(t); l != 0; l = nx) {
            nx = T_NEXT(l);
            keep = acc;
            if (T_OP(t) != OPADD)
                goto next;
            if (OptTryNeg(l, t, intmode) == 0)
                goto next;
            if (acc == 0) {
                /* put the negated operand first */
                for (; T_OP(l) == OPNEG; l = T_NEXT(l)) {
                    if (l == 0) {
                        l = T_NEXT(T_SRC(t));
                        break;
                    }
                }
                TupUnlinkSrc(t, l);
                T_NEXT(l) = T_SRC(t);
                T_SRC(t) = l;
                if (T_ISLEAF(l))
                    l->u.leaf.lflags |= 0x10;
                nx = T_NEXT(T_NEXT(T_SRC(t)));
            }
            if (intmode == 0 && nx == 0) {
                T_OP(t) = OPSUB;
                keep = 0;
                goto next;
            }
            {
                TUPLE* after = T_NEXT(l);
                TupUnlinkSrc(t, after);
                ty = T_TY(t);
                s = SymMakeTmpReg(ty);
                leaf = TupAlloc(TK_REG);
                leaf->u.reg.sym = s;
                leaf->u.reg.reg = s;
                T_OP(leaf) = OPREG;
                T_TY(leaf) = ty;
                sub = TupMakeUnary(OPSUB, ty, leaf, after, 0, 0);
                s->def = sub;
                if (!T_ISLEAF(sub)) {
                    TupDetachInstrMemRefRegs(sub);
                    T_MARK(sub) = 2;
                }
            }
            if (keep != 0) {
                TUPLE* add;
                TupUnlinkSrc(t, l);
                ty = T_TY(t);
                s = SymMakeTmpReg(ty);
                leaf = TupAlloc(TK_REG);
                leaf->u.reg.sym = s;
                leaf->u.reg.reg = s;
                T_OP(leaf) = OPREG;
                T_TY(leaf) = ty;
                add = TupMakeUnary(OPADD, ty, leaf, l, 0, 0);
                s->def = add;
                if (!T_ISLEAF(add)) {
                    TupDetachInstrMemRefRegs(add);
                    T_MARK(add) = 2;
                }
                T_NEXT(keep) = l;
                T_NEXT(l) = 0;
                T_SRC(add) = T_SRC(t);
                l = add;
            }
            T_NEXT(l) = T_SRC(sub);
            T_SRC(sub) = l;
            T_SRC(t) = sub;
            T_NEXT(sub) = nx;
            pend = 0;
            keep = 0;
            l = sub;
next:
            pend = keep;
            acc = l;
        }
        x = T_SRC(t);
        if (T_NEXT(x) != 0)
            return t;
        T_SRC(t) = 0;
        if (T_ISLEAF(x))
            x->u.leaf.lflags &= 0xef;
        SymFree(T_DST(t)->u.reg.sym->base);
        if (parent != 0) {
            TupReplaceSrc(parent, t, x);
            return x;
        }
        TupFree(t);
        return x;
    }
    return t;
}

// 10bb45b0: can t be negated in place (mode 0..3 allows progressively more); does it if so. regs: t in esi, parent in edx
__pragma(inline_depth(0))
int __fastcall OptTryNeg(TUPLE* t, TUPLE* parent, int mode)
{
    TUPLE* l;
    __int64 v;

    for (;;) {
        switch (T_OP(t)) {
        case OPICONST:
        {
            TY tt = T_TY(t);
            unsigned c1;
            if (T_OP(t) - OPICONST > 0x38)
                return 0;
            if (TY_CLASS(tt) != 1 && (tt & 0xfff) > 7)
                return 0;
            c1 = (unsigned)TY_CLASS(tt);
            v = t->u.icon.value;
            {
                __int64 nv = TupFixIval(-v, tt);
                if (mode < 3 && (mode < 2 || c1 != 1) && (mode < 1 || nv <= v)) {
                    if (mode < 0)
                        return 0;
                    if (c1 != 2)
                        return 0;
                    if (nv <= v)
                        return 0;
                }
                t->u.icon.value = nv;
            }
            OptChanged = 1;
            return 1;
        }
        case 0x277:     /* OPFCONST */
            if (mode < 1 && _FMcompare(t->u.fcon.value, 4, &Flzero) != 0)
                return 0;
            OptInsertUnary(t, parent, 0);
            OptConstFold(t, parent);
            OptChanged = 1;
            return 1;
        case OPCONVERT:
        {
            TY ty = T_TY(t);
            if (((1u << TY_CLASS(ty)) & 0x1e) != 0 && (T_TY(T_SRC(t)) & 0xfff) < (ty & 0xfff))
                return 0;
            if (TY_CLASS(ty) == 5) {
                TUPLE* c = T_SRC(t);
                __int64 m;
                if ((T_TY(c) & 0xf000) == 0x2000)
                    return 0;
                if (T_KIND(c) == TK_ICONST) {
                    if (c->u.icon.value == 0)
                        return 0;
                    m = (__int64)TupMinValForType(ty);
                    if (c->u.icon.value == m)
                        return 0;
                }
            }
            t = T_SRC(t);
            continue;
        }
        case 0x2a9:     /* OPSHL */
            t = T_SRC(t);
            continue;
        case 0x292:     /* OPNOT */
            if (mode != 3)
                return 0;
            T_OP(t) = OPADD;
            TupAppendSrc(t, TupMakeIntConst(T_TY(t), 1));
            OptChanged = 1;
            return 1;
        case 0x293:     /* OPNEG */
            OptLiftSrc(t, parent);
            OptChanged = 1;
            return 1;
        case OPSUB:
            if (OptTryNeg(T_SRC(t), t, mode) == 0)
                return 0;
            T_OP(t) = OPADD;
            OptChanged = 1;
            return 1;
        case OPDIV:
            if ((T_TY(t) & 0xf000) == 0x2000)
                return 0;
            /* fall through */
        case OPMUL:
            for (l = T_SRC(t); l != 0; l = T_NEXT(l))
                if (OptTryNeg(l, t, 0) != 0)
                    return 1;
            if (mode >= 1) {
                for (l = T_SRC(t); l != 0; l = T_NEXT(l))
                    if (OptTryNeg(l, t, 1) != 0)
                        return 1;
                if (mode >= 2) {
                    for (l = T_SRC(t); l != 0; l = T_NEXT(l))
                        if (OptTryNeg(l, t, 2) != 0)
                            return 1;
                    if (mode >= 3) {
                        for (l = T_SRC(t); l != 0; l = T_NEXT(l))
                            if (OptTryNeg(l, t, 3) != 0)
                                return 1;
                    }
                }
            }
            return 0;
        default:
            return 0;
        }
    }
}

// 10bb4950: x << const => x * (1 << const) (the shift count operand is rewritten in place). regs: t in edi
int __fastcall OptShlToMul(TUPLE* t)
{
    TUPLE* p = T_SRC(t);
    TUPLE* k = T_NEXT(p);
    unsigned __int64 m;
    TY ty;

    if (T_OP(t) != OPSHL || T_KIND(k) != TK_ICONST)
        return 0;
    ty = T_TY(t);
    if (k->u.icon.value < (__int64)((ty & 0xfff) * 8) && (int)(k->u.icon.value >> 32) < 1)
        m = 1ULL << (int)k->u.icon.value;
    else
        m = 0;
    k->u.icon.value = TupFixIval(m, ty);
    k->u.h.type = ty;
    T_OP(t) = OPMUL;
    return 1;
}

// 10bb49d0: combine a shift pair, or a shift pair that only moves whole bytes (a convert)
TUPLE* __fastcall OptFoldShifts(TUPLE* c, TUPLE* cp, TUPLE* t, TUPLE* parent)
{
    TUPLE* p;
    TUPLE* k;
    TUPLE* sh;
    TUPLE* n;
    TUPLE* r;
    __int64 cv, tv, diff;
    unsigned avail;
    TY ty;

    if (T_OP(t) == OPSHR || T_OP(c) != OPMUL) {
        if (T_OP(c) != ((T_OP(t) != OPSHR) ? OPSHR : OPSHL))
            return 0;
        sh = T_NEXT(T_SRC(c));
        if (T_KIND(sh) != TK_ICONST)
            return 0;
        cv = sh->u.icon.value;
        for (k = T_SRC(t); k != 0 && T_KIND(k) != TK_ICONST; k = T_NEXT(k))
            ;
        tv = k->u.icon.value;
        if (tv < 0)
            return 0;
        if (T_OP(t) != OPSHR || (T_TY(t) & 0xf000) != 0x1000) {
            OptAndMask(t);
            if (T_OP(t) == OPMUL) {
                unsigned __int64 low = (unsigned __int64)tv & (unsigned __int64)-tv;
                if (OptLog2(low) < cv)
                    return 0;
                k->u.icon.value = TupFixIval(tv >> cv, T_TY(k));        // [unverified]
            } else {
                diff = cv - tv;
                if (diff < 0)
                    diff = -diff;
                if (tv <= cv && (tv < cv || 0))
                    T_OP(t) = T_OP(c);
                k->u.icon.value = TupFixIval(diff, T_TY(k));
            }
            sh->u.icon.value = TupFixIval((__int64)OptAndMask(c), T_TY(sh));
            T_TY(sh) = T_TY(c);
            T_OP(c) = OPAND;
            if (cp != 0) {
                TupUnlinkSrc(cp, c);
                n = TupMakeTmpUnary(T_OP(cp), T_TY(cp), c, 0, 0);       // [unverified]
                if (!T_ISLEAF(n)) {
                    TupDetachInstrMemRefRegs(n);
                    T_MARK(n) = 2;
                }
                TupUnlinkSrc(t, cp);
                T_NEXT(T_SRC(n)) = T_SRC(t);
                TupAppendSrc(cp, n);
                T_SRC(t) = cp;
                TupAppendSrc(t, OptIdentityCst(T_OP(t), T_TY(t)));
            }
            return t;
        }
        // signed >> of a << of whole bytes: a sign-extending convert of a smaller piece
        if (tv % 8 != 0)
            return 0;
        avail = (T_TY(t) & 0xfff) - (unsigned)(tv / 8);
        if ((int)avail < 1)
            return 0;
        if ((avail & (avail - 1)) != 0)
            return 0;
        if (tv - cv - 1 < 0x1f && ((tv - cv) % 8) == 0) {
            p = T_SRC(c);
            if (OptIsDataRef(p) != 0 && (avail == 1 || avail == 2)) {
                OptModifyAddr(p, avail, (long)((tv - cv) / 8));
                goto fold;
            }
        }
        if (tv == cv) {
fold:
            TupRemoveSrc(t, T_NEXT(T_SRC(t)));
            r = OptLiftSrc(t, parent);
            TupRemoveSrc(r, T_NEXT(T_SRC(r)));
            r = OptLiftSrc(r, 0);
            ty = (T_TY(r) & 0xf000) | (TY)avail;
            OptInsertConvert(r, 0, ty);
            return OptInsertConvert(r, 0, T_TY(t));
        }
    } else {
        for (p = T_SRC(c); p != 0; p = T_NEXT(p)) {
            r = OptFoldShifts(p, c, t, parent);
            if (r != 0)
                return r;
        }
    }
    return 0;
}

// 10bb4d00: the operand c of t is only used under the bit mask: tighten constants, drop dead operands
void __fastcall OptPushCstMask(TUPLE* t, TUPLE* c, unsigned __int64 mask)
{
    TUPLE* p;
    TUPLE* q;
    TUPLE* k;
    unsigned __int64 v;
    unsigned __int64 nv;
    unsigned __int64 m2;
    TY ty;
    unsigned cnt;

    for (;;) {
        if (mask == 0 && ((1u << T_KIND(c)) & 0x380) == 0)
            break;
        t = c;
        switch (T_OP(c)) {
        case OPICONST:
            v = c->u.icon.value;
            nv = v & mask;
            if (TupFixIval(mask & ~v, T_TY(c)) < nv)
                nv = v | TupFixIval(~mask, T_TY(c));        // [unverified]
            if ((unsigned __int64)c->u.icon.value != nv) {
                c->u.icon.value = nv;
                OptChanged = 1;
            }
            return;
        default:
            return;
        case OPNOT:
            c = T_SRC(c);
            continue;
        case OPADD:
        case OPSUB:
            m2 = (2ULL << (int)OptLog2(mask)) - 1;
            for (p = T_SRC(c); p != 0; p = T_NEXT(p)) {
                OptPushCstMask(c, p, m2);
                if (T_NEXT(T_SRC(c)) != 0 && T_NEXT(T_NEXT(T_SRC(c))) == 0) {
                    TUPLE* kk = (T_OP(p) == OPAND || T_OP(p) == OPSHL) ? T_NEXT(T_SRC(p)) : p;
                    if (T_KIND(kk) == TK_ICONST) {
                        unsigned __int64 kv;
                        if (T_OP(p) == OPSHL) {
                            kv = 0;
                            if ((int)(kk->u.icon.value >> 32) < 1 &&
                                ((int)(kk->u.icon.value >> 32) < 0 ||
                                 (unsigned)kk->u.icon.value < (T_TY(p) & 0xfff) * 8))
                                kv = 1ULL << (int)kk->u.icon.value;
                        } else {
                            kv = kk->u.icon.value;
                        }
                        mask |= kv;
                        m2 &= -(mask & -mask);
                    }
                }
            }
            return;
        case OPMUL:
            m2 = (2ULL << (int)OptLog2(mask)) - 1;
            for (p = T_SRC(c); p != 0; p = T_NEXT(p))
                OptPushCstMask(c, p, m2);
            return;
        case OPAND:
        case OPOR:
        case OPXOR:
            for (p = T_SRC(c); p != 0; p = T_NEXT(p))
                OptPushCstMask(c, p, mask);
            return;
        case OPSHL:
            k = T_NEXT(T_SRC(c));
            if (T_KIND(k) != TK_ICONST)
                return;
            mask = (unsigned __int64)OptAndMask(c) & (mask >> (int)k->u.icon.value);
            c = T_SRC(c);
            continue;
        case OPSHR:
            k = T_NEXT(T_SRC(c));
            if (T_KIND(k) != TK_ICONST)
                return;
            ty = T_TY(c);
            if ((int)(k->u.icon.value >> 32) < 1 &&
                ((int)(k->u.icon.value >> 32) < 0 || (unsigned)k->u.icon.value < (ty & 0xfff) * 8))
                mask <<= (int)k->u.icon.value;
            else
                mask = 0;
            if ((ty & 0xf000) == 0x1000)
                mask |= (unsigned __int64)OptAdjustLongVal(c, 0);   // [unverified]
            mask = TupFixIval(mask, ty);
            c = T_SRC(c);
            continue;
        }
    }
    OptHoistOutSideEffect(c);
    k = TupAlloc(TK_ICONST);
    T_OP(k) = OPICONST;
    T_TY(k) = T_TY(c);
    k->u.icon.value = TupFixIval(0, T_TY(c));
    TupReplaceSrc(t, c, k);
    OptChanged = 1;
}

// 10bb50c0: floor(log2(x)), 0 for x <= 1
__int64 __fastcall OptLog2(unsigned __int64 x)
{
    int n = 0;

    x >>= 1;
    while (x != 0) {
        x >>= 1;
        n++;
    }
    return n;
}

// 10bb50f0: the bits of the result of t that can be nonzero (a shift count operand at T_SRC(t)->next is read)
__int64 __fastcall OptAndMask(TUPLE* t)
{
    __int64 c = T_NEXT(T_SRC(t))->u.icon.value;
    unsigned __int64 m;

    if (T_OP(t) == OPMUL)                               // bits of the operand a left shift by c keeps
        return (unsigned __int64)TupFixIval(-1, (TY)((T_TY(t) & 0xfff) | 0x2000)) >> (int)c;
    m = TupFixIval((__int64)-1 << (int)c, T_TY(t));
    if (T_OP(t) == OPSHR && (T_TY(t) & 0xf000) == 0x1000)
        m |= TupFixIval(1i64 << ((T_TY(t) & 0xfff) * 8 - 1), T_TY(t));
    return m;
}

// 10bb51b0: fold constant operands of t
TUPLE* __fastcall OptConstFold(TUPLE* t, TUPLE* parent)
{
    TUPLE* p;
    TUPLE* nx;
    TUPLE* prev;
    TUPLE* addr;
    TUPLE* s;
    TUPLE* r;
    SYM* sy;
    int off;

    switch (T_OP(t)) {
    case OPADD:
    case OPMUL:
    case OPAND:
    case OPOR:
    case OPXOR:
    case OPEQ:
    case OPNE:
        if (((1u << (T_TY(t) >> 12)) & 0x1e) != 0) {
            prev = 0;
            addr = 0;
            for (p = T_SRC(t); p != 0; p = nx) {
                nx = T_NEXT(p);
                if (T_KIND(p) == TK_ICONST) {
                    if (prev != 0 && OptApplyIntArith(t, T_TY(t), prev, p) != 0) {
                        TupRemoveSrc(t, p);
                        OptChanged = 1;
                    } else {
                        prev = p;
                    }
                } else if (T_KIND(p) == TK_DATAADDR && T_OP(t) == OPADD) {
                    addr = p;
                }
            }
            if (addr != 0 && prev != 0 && (addr->u.sym.u.sym->fl6 & 0x40) == 0) {
                sy = addr->u.sym.u.sym;
                off = (int)prev->u.icon.value;
                if (sy->offset + off >= 0) {
                    TY sty = sy->ty >> 12;
                    if (sty == 6 || sty == 7 || off < (int)(sy->ty & 0xfff) || OptPass > 0) {
                        addr->u.sym.u.sym = SymMakeEquiv(sy, 0x6000, 0, off);
                        TupRemoveSrc(t, prev);
                    }
                }
            }
        } else {
            if ((T_TY(t) & 0xf000) == 0x5000) {
                prev = 0;
                for (p = T_SRC(t); p != 0; p = nx) {
                    nx = T_NEXT(p);
                    if (T_KIND(p) == TK_FCONST) {
                        if (prev != 0 && OptApplyFloatArith(t, T_TY(t), prev, p) != 0) {
                            TupRemoveSrc(t, p);
                            OptChanged = 1;
                        } else {
                            prev = p;
                        }
                    }
                }
            }
        }
        s = T_SRC(t);
        if (T_NEXT(s) != 0)
            return t;
        T_SRC(t) = 0;
        if (T_ISLEAF(s))
            s->u.leaf.lflags &= 0xef;
        SymFree(T_DST(t)->u.reg.sym->base);
        if (parent != 0)
            return TupReplaceSrc(parent, t, s);
        TupFree(t);
        return s;
    }
    if (TupIsOpcodeUnary(T_OP(t)) == 0) {
        if (TupIsBinary(t) == 0)
            return t;
        p = T_SRC(t);
        if (T_KIND(p) == TK_ICONST && T_KIND(T_NEXT(p)) == TK_ICONST)
            r = OptApplyIntArith(t, T_TY(t), p, T_NEXT(p));
        else if (T_KIND(p) == TK_FCONST && T_KIND(T_NEXT(p)) == TK_FCONST)
            r = OptApplyFloatArith(t, T_TY(t), p, T_NEXT(p));
        else
            return t;
        if (r == 0)
            return t;
        TupRemoveSrc(t, T_NEXT(T_SRC(t)));
    } else {
        p = T_SRC(t);
        if (T_KIND(p) == TK_ICONST)
            r = OptApplyIntArith(t, T_TY(t), p, 0);
        else if (T_KIND(p) == TK_FCONST)
            r = OptApplyFloatArith(t, T_TY(t), p, 0);
        else
            return t;
        if (r == 0)
            return t;
    }
    r = OptLiftSrc(t, parent);
    OptChanged = 1;
    return r;
}

// the const_cvt tail shared by OptApplyIntArith: normalize the constant to its type
static TUPLE* OptConstCvt(TUPLE* a, TY ty)
{
    a->u.icon.value = TupFixIval(a->u.icon.value, ty);
    T_TY(a) = ty;
    return a;
}

// 10bb5480: apply t's operation to the integer constants a (result stored in a) and b. regs: ty in bx, a in esi
TUPLE* __fastcall OptApplyIntArith(TUPLE* t, TY ty, TUPLE* a, TUPLE* b)
{
    __int64 bv = 0;

    if (((1u << (ty >> 12)) & 0x1e) == 0 && T_OP(t) != OPCONVERT)
        return 0;
    if (T_KIND(a) != TK_ICONST)
        return 0;
    if (b != 0) {
        if (T_KIND(b) != TK_ICONST)
            return 0;
        bv = b->u.icon.value;
    }
    switch (T_OP(t)) {
    case OPCONVERT:
        break;
    case OPNOT:
        a->u.icon.value = ~a->u.icon.value;
        break;
    case OPNEG:
        a->u.icon.value = -a->u.icon.value;
        break;
    case OPADD:
        a->u.icon.value += bv;
        break;
    case OPSUB:
        a->u.icon.value -= bv;
        break;
    case OPMUL:
        a->u.icon.value *= bv;
        break;
    case OPSHL:
        a->u.icon.value <<= (int)bv;
        break;
    case OPAND:
        a->u.icon.value &= bv;
        break;
    case OPOR:
        a->u.icon.value |= bv;
        break;
    case OPXOR:
        a->u.icon.value ^= bv;
        break;
    case OPDIV:
        if (bv == 0)
            return 0;
        a->u.icon.value = (ty & 0xf000) != 0x2000 ? a->u.icon.value / bv : (__int64)((unsigned __int64)a->u.icon.value / (unsigned __int64)bv);
        break;
    case OPREM:
        if (bv == 0)
            return 0;
        a->u.icon.value = (ty & 0xf000) != 0x2000 ? a->u.icon.value % bv : (__int64)((unsigned __int64)a->u.icon.value % (unsigned __int64)bv);
        break;
    case OPSHR:
        a->u.icon.value = (ty & 0xf000) != 0x2000 ? a->u.icon.value >> (int)bv : (__int64)((unsigned __int64)a->u.icon.value >> (int)bv);
        break;
    case OPRNGCHECK:
        if (bv <= a->u.icon.value)
            return 0;
        break;
    case 0x28a: case 0x28d: case 0x28f: case 0x299: case 0x29a: case 0x2a1: case OPMULHI: case OPDIVREM:
    case OPCMP: case 0x2c9: case 0x2cc:
        return 0;
    default: __assume(0);
    }
    return const_cvt(a, ty, t);
}

// 10bb5730: apply t's operation to the float constants a (result stored in a) and b. regs: t in ebx, a in edi
// The 10-byte constants are handled as doubles here [unverified: c2 calls its _flt_fn_tab helpers].
typedef int (__cdecl* FLTFN)(const REALT* a, const REALT* b, REALT* dst, int check);
static const struct { unsigned op; FLTFN fn; } flt_fn_tab[] = {     // 0x10ceccf0
    { OPADD, _FMadd }, { OPSUB, _FMsub }, { OPMUL, _FMmul }, { OPDIV, _FMdiv },
};

TUPLE* __fastcall OptApplyFloatArith(TUPLE* t, TY ty, TUPLE* a, TUPLE* b)
{
    REALT r;
    TUPLE* k;
    int i;

    if (!((ty >> 12) == 5 || (ty >> 12) == 0xd || (ty >> 12) == 0xe || (ty >> 12) == 0xf || T_OP(t) == OPCONVERT))
        return 0;
    if (T_KIND(a) != TK_FCONST || (b != 0 && T_KIND(b) != TK_FCONST))
        return 0;
    switch (T_OP(t)) {
    case OPCONVERT:
        return const_cvt(a, ty, t);
    case OPPAREN:
        return const_cvt(a, ty, t);
    case OPNEG:
        _FMneg((REALT*)a->u.fcon.value, &r, (unsigned char)(CurFunc ? (CurFunc->pragstat >> 12) & 1 : 1));
        k = TupMakeFloatConst(ty, r.w);
        TupReplaceSrc(t, a, k);
        return const_cvt(k, ty, t);
    case OPDIV:
        if (_FMcompare(b->u.fcon.value, 1, &Flzero) != 0)
            return 0;
        // fall through
    case OPADD:
    case OPSUB:
    case OPMUL:
        if ((CurFunc->pragstat >> 7) & 1)
            return 0;
        if ((CurFunc->pragstat >> 12) & 1) {
            if (_FMcompare(a->u.fcon.value, 1, &Flzero) != 0 || _FMcompare(b->u.fcon.value, 1, &Flzero) != 0)
                return 0;
        }
        for (i = 0; flt_fn_tab[i].op != T_OP(t) && flt_fn_tab[i].op != 0; i++)
            ;
        if (flt_fn_tab[i].fn((REALT*)a->u.fcon.value, (REALT*)b->u.fcon.value, &r, (unsigned char)((CurFunc->pragstat >> 12) & 1)) != 0) {
            if (OptPass == 2 && OptWarning756Emitted == 0) {
                warning(2, 0x2f4);
                OptWarning756Emitted = 1;
            }
            return 0;
        }
        k = TupMakeFloatConst(ty, r.w);
        TupReplaceSrc(t, a, k);
        return const_cvt(k, ty, t);
    }
    return 0;
}

// a leaf operand whose temp has a def (directly, or through its memref registers)
#define OPT_HASDEF(l) (T_ISSYMREF(l) && T_DEF(l) != 0)
#define OPT_MEMHASDEF(l) (T_ISMEM(l) && ((T_BASE(l) != 0 && OPT_HASDEF(T_BASE(l))) || (T_INDEX(l) != 0 && OPT_HASDEF(T_INDEX(l)))))

// OptRebuildTuples' operand fixup (inlined at each of its two call sites in c2)
// The call-argument order reversal both halves of OptRebuildTuples apply to calls and some intrinsics
static void OptReverseCallArgs(TUPLE* t)
{
    TUPLE* l = T_SRC(t);
    TUPLE* r = 0;
    TUPLE* nx;

    if (T_KIND(t) == TK_CALL ||
        (T_KIND(t) == TK_INTRINSIC && (Intrin_attrs[t->u.intrin.intrin].flags & 3) == 0 &&
         (Intrin_attrs[t->u.intrin.intrin].flags & 0x100000) == 0)) {
        if ((RAW8(Module, 0x444) & 4) == 0 || (T_KIND(t) == TK_CALL && (t->u.call.callflags & 0xc) == 0)) {
            for (; l != 0; l = nx) {
                nx = T_NEXT(l);
                T_NEXT(l) = r;
                r = l;
            }
            T_SRC(t) = r;
        }
    }
}

// insert t in the stream before Cur_tuple
static void OptInsertBeforeCur(TUPLE* t)
{
    T_PREV(t) = T_PREV(Cur_tuple);
    T_PREV(Cur_tuple) = t;
    T_NEXT(t) = Cur_tuple;
    T_NEXT(T_PREV(t)) = t;
}

__forceinline static void OptRebuildOperand(TUPLE* t, TUPLE* l)
{
    TUPLE* r;

    if (!OPT_HASDEF(l)) {
        if (OPT_MEMHASDEF(l)) {
            if (T_INDEX(l) != 0 && OPT_HASDEF(T_INDEX(l)) && T_ISLEAF(r = OptRebuildTuples(T_DEF(T_INDEX(l))))) {
                TupFree(T_INDEX(l));
                T_INDEX(l) = r;
                TupAppendSrcMemRefRegs(t, l);
            }
            if (T_BASE(l) != 0 && OPT_HASDEF(T_BASE(l)) && T_ISLEAF(r = OptRebuildTuples(T_DEF(T_BASE(l))))) {
                TupFree(T_BASE(l));
                T_BASE(l) = r;
                TupAppendSrcMemRefRegs(t, l);
            }
        }
    } else {
        r = OptRebuildTuples(T_DEF(l));
        if (T_ISLEAF(r)) {
            if (T_TY(l) != T_TY(r))
                OptChangeSrcType(r, T_TY(l));
            TupReplaceSrc(t, l, r);
        }
    }
}

// 10bb59c0: turn a tree back into tuples in the stream before Cur_tuple (Sethi-Ullman order); returns the root
__forceinline static void OptReverseCallArgs(TUPLE* t);
__forceinline static void OptInsertBeforeCur(TUPLE* t);
TUPLE* __fastcall OptRebuildTuples(TUPLE* t)
{
    TUPLE* origdst;
    TUPLE* nl;
    TUPLE* d2;
    TUPLE* a;
    TUPLE* b;
    TUPLE* l;
    TUPLE* nx;
    TUPLE* r;
    TUPLE* list;
    SYM* s;
    SYM* e;
    unsigned op;
    int n;
    int count;
    TY ty;
    volatile __int64 frame_align64 = 0;

    if (frame_align64)
        return t;
    if (T_MARK(t) == 1) {
        /* an instruction: just rebuild its operands */
        T_MARK(t) = 0;
        TupAttachInstrMemRefRegs(t);
        OptReverseCallArgs(t);
        if (TupIsBinary(t) != 0 ||
            (T_KIND(t) == TK_INTRINSIC && (Intrin_attrs[t->u.intrin.intrin].flags & 0x400000) != 0)) {
            a = T_SRC(t);
            b = T_NEXT(a);
            if (RAW32(a, 0x10) < RAW32(b, 0x10) && (T_TY(t) & 0xf000) != 0x5000) {
                OptRebuildOperand(t, b);
                OptRebuildOperand(t, a);
                goto done1;
            }
        }
        for (l = T_SRC(t); l != 0; l = nx) {
            nx = T_NEXT(l);
            if (T_ISSYMREF(l) && T_DEF(l) != 0 && T_ISLEAF(r = OptRebuildTuples(T_DEF(l)))) {
                if (T_TY(l) != T_TY(r))
                    TupChangeLeafType(l, T_TY(r));
                TupReplaceSrc(t, l, r);
            }
        }
done1:
        OptReverseCallArgs(t);
        OptInsertBeforeCur(t);
        return t;
    }
    /* t is a tree node: give it a fresh result temp and emit it */
    origdst = T_DST(t);
    T_MARK(t) = 0;
    d2 = T_NEXT(origdst);
    origdst->u.leaf.lflags &= 0xef;
    if (d2 != 0) {
        d2->u.leaf.lflags &= 0xef;
        T_NEXT(origdst) = 0;
    }
    ty = T_TY(origdst);
    s = SymMakeTmpReg(ty);
    nl = TupAlloc(TK_REG);
    T_OP(nl) = OPREG;
    T_TY(nl) = ty;
    nl->u.reg.sym = s;
    nl->u.reg.reg = s;
    if (T_ISLEAF(nl)) {
        if (nl->u.leaf.lflags & 0x10)
            nl = TupCopy(nl);
        nl->u.leaf.lflags |= 0x10;
    }
    T_DST(t) = nl;
    s = nl->u.reg.sym;
    if (s->base->equivNext == 0) {
        s->def = t;
    } else {
        for (e = s->base; e != 0; e = e->equivNext) {
            if (e == s)
                e->def = t;
            else if (e->offset < s->size + s->offset && s->offset < e->size + e->offset)
                e->def = t;
        }
    }
    op = T_OP(t);
    if (op == OPQUESTION + 1) {         // 0x2cc: n-ary
        n = 0;
        for (l = T_SRC(t); l != 0; l = T_NEXT(l))
            n++;
    } else if (op == OPQUESTION) {
        n = 3;
    } else {
        n = 2 - (TupIsOpcodeUnary(op) != 0);
    }
    list = T_SRC(t);
    T_SRC(t) = 0;
    switch (op) {
    case OPADD: case OPSUB: case OPMUL: case OPMULHI: case OPSHL: case OPAND: case OPOR: case OPXOR: case OPDIV:
    case OPREM: case OPDIVREM: case OPSHR: case OPRNGCHECK: case OPIVADD: case OPIVSUB: case OPIVMUL:
    case OPIVCONVERT: case OPCMP: case OPEQ: case OPNE: case OPLT: case OPGT: case OPLE: case OPGE:
        goto binop;
    default:
        if (T_KIND(t) == TK_INTRINSIC && (Intrin_attrs[t->u.intrin.intrin].flags & 0x400000) != 0) {
binop:
            if (RAW32(list, 0x10) < RAW32(T_NEXT(list), 0x10) && (T_TY(t) & 0xf000) != 0x5000) {
                a = OptRebuildSrc(T_NEXT(list));
                b = OptRebuildSrc(list);
                T_NEXT(a) = 0;
                T_NEXT(b) = 0;
                TupAppendSrc(t, b);
                TupAppendSrc(t, a);
                goto done2;
            }
        }
    }
    for (count = 0; list != 0; ) {
        nx = T_NEXT(list);
        T_NEXT(list) = 0;
        if (count == n) {
            TupAttachInstrMemRefRegs(t);
            OptInsertBeforeCur(t);
        }
        r = OptRebuildSrc(list);
        if (count == n) {
            /* more operands than the node takes: chain a new binary node over the previous result */
            TUPLE* prevdst = T_DST(t);
            SYM* ts;
            ty = T_TY(t);
            ts = SymMakeTmpReg(ty);
            nl = TupAlloc(TK_REG);
            T_OP(nl) = OPREG;
            T_TY(nl) = ty;
            nl->u.reg.sym = ts;
            nl->u.reg.reg = ts;
            t = TupMakeBinary(op, ty, nl, prevdst, r, 0, 0);
            ts->def = t;
            count = 2;
        } else if (op == OPCONVERT) {
            /* the operand goes through RdrAddCvts: on success the convert node takes over,
               on failure it becomes a detached tree node */
            TUPLE* cv;
            TupAttachInstrMemRefRegs(t);
            T_NEXT(r) = 0;
            cv = RdrAddCvts(&r, T_TY(t), &T_PREV(Cur_tuple));
            if (cv != 0)
                cv->u.h.iflags = t->u.h.iflags;
            TupFree(t);
            if (cv != 0) {
                t = T_DST(cv)->u.reg.sym->def;
            } else {
                TupDetachInstrMemRefRegs(r);
                T_MARK(r) = 2;
                t = r;
            }
            count++;
        } else {
            TupAppendSrc(t, r);
            count++;
        }
        list = nx;
    }
done2:
    SymFree(T_DST(t)->u.reg.sym->base);
    TupReplaceDst(t, T_DST(t), origdst);
    if (!OPT_HASDEF(origdst)) {
        if (OPT_MEMHASDEF(origdst)) {
            OptRebuildSrc(origdst);
            origdst->u.leaf.lflags |= 0x10;
        }
    } else {
        s = origdst->u.reg.sym;
        if (s->base->equivNext == 0) {
            s->def = t;
        } else {
            for (e = s->base; e != 0; e = e->equivNext) {
                if (e == s)
                    e->def = t;
                else if (e->offset < s->size + s->offset && s->offset < e->size + e->offset)
                    e->def = t;
            }
        }
    }
    if (d2 != 0)
        TupAppendDst(t, d2);
    TupAttachInstrMemRefRegs(t);
    OptInsertBeforeCur(t);
    return t;
}

// 10bb63b0: rebuild one operand: a tree node becomes the result leaf of its rebuilt tuple
TUPLE* __fastcall OptRebuildSrc(TUPLE* l)
{
    TUPLE* r;

    if (T_ISLEAF(l)) {
        l->u.leaf.lflags &= 0xef;
        if (T_ISSYMREF(l) && T_DEF(l) != 0) {
            OptRebuildTuples(T_DEF(l));
            return l;
        }
        if (T_ISMEM(l)) {
            if ((T_BASE(l) != 0 && T_ISSYMREF(T_BASE(l)) && T_DEF(T_BASE(l)) != 0) ||
                (T_INDEX(l) != 0 && T_ISSYMREF(T_INDEX(l)) && T_DEF(T_INDEX(l)) != 0)) {
                if (T_INDEX(l) != 0 && T_ISSYMREF(T_INDEX(l)) && T_DEF(T_INDEX(l)) != 0)
                    OptRebuildTuples(T_DEF(T_INDEX(l)));
                if (T_BASE(l) != 0 && T_ISSYMREF(T_BASE(l)) && T_DEF(T_BASE(l)) != 0)
                    OptRebuildTuples(T_DEF(T_BASE(l)));
            }
        }
        return l;
    }
    r = OptRebuildTuples(l);
    if (r->u.h.iflags & 1)
        r = T_DST(r);
    return r;
}

// 10bb6490: sort comparison on the weight word (heavier first)
int __fastcall OptCmpHashVal(TUPLE* a, TUPLE* b)
{
    unsigned x = RAW32(a, 0x10);
    unsigned y = RAW32(b, 0x10);

    if (x < y)
        return 1;
    return (x == y) ? 0 : -1;
}

// 10bb64b0: compute the Sethi-Ullman weight (+0x10) of every node of the tree, sorting commutative operands
TUPLE* __fastcall OptLeftWeightTree(TUPLE* t)
{
    TUPLE* l;
    TUPLE* w;

    l = T_SRC(t);
    if (l == 0)
        return t;
    do {
        if (OPT_HASDEF(l)) {
            w = OptLeftWeightTree(T_DEF(l));
            RAW32(l, 0x10) = RAW32(w, 0x10);
        } else if (T_ISMEM(l) && T_BASE(l) != 0 && OPT_HASDEF(T_BASE(l))) {
            w = OptLeftWeightTree(T_DEF(T_BASE(l)));
            RAW32(l, 0x10) = RAW32(w, 0x10);
        } else if (T_ISMEM(l) && T_INDEX(l) != 0 && OPT_HASDEF(T_INDEX(l))) {
            w = OptLeftWeightTree(T_DEF(T_INDEX(l)));
            RAW32(l, 0x10) = RAW32(w, 0x10);
        } else if (T_ISLEAF(l)) {
            RAW32(l, 0x10) = OptNodeComplexity(l);
        } else {
            OptLeftWeightTree(l);
        }
        l = T_NEXT(l);
    } while (l != 0);
    for (l = T_DST(t); l != 0; l = T_NEXT(l)) {
        if (T_ISMEM(l) && T_BASE(l) != 0 && OPT_HASDEF(T_BASE(l))) {
            w = OptLeftWeightTree(T_DEF(T_BASE(l)));
            RAW32(l, 0x10) = RAW32(w, 0x10);
        } else if (T_ISMEM(l) && T_INDEX(l) != 0 && OPT_HASDEF(T_INDEX(l))) {
            w = OptLeftWeightTree(T_DEF(T_INDEX(l)));
            RAW32(l, 0x10) = RAW32(w, 0x10);
        }
    }
    switch (T_OP(t)) {
    case OPADD: case OPMUL: case OPAND: case OPOR: case OPXOR: case OPEQ: case OPNE:
        break;
    default:
        if (T_KIND(t) != TK_INTRINSIC || (Intrin_attrs[t->u.intrin.intrin].flags & 0x800000) == 0)
            goto weigh;
    }
    T_SRC(t) = MscMergeSort(T_SRC(t), OptCmpHashVal);
weigh:
    RAW32(t, 0x10) = OptHashNode(t) | OptNodeComplexity(t);
    return t;
}

// 10bb6670: complexity word of a node: hash in the low 16 bits, (depth << 8 | count) << 16 above
int __fastcall OptNodeComplexity(TUPLE* t)
{
    unsigned k = 1u << T_KIND(t);
    TUPLE* l;
    unsigned depth;
    unsigned cnt;

    if (k & 0x1ffe)
        return (OptHashNode(t) & 0xffff) | (((((k & 0x380) == 0) & 0xff)) << 16);
    l = T_SRC(t);
    depth = RAW8(l, 0x13);
    cnt = RAW8(l, 0x12) + 1;
    l = T_NEXT(l);
    while (l != 0) {
        TUPLE* nx = T_NEXT(l);
        cnt += RAW8(l, 0x12);
        if (RAW8(l, 0x13) > depth) {
            depth = RAW8(l, 0x13);
            depth++;
        } else if (RAW8(l, 0x13) == depth)
            depth++;
        l = nx;
    }
    if (T_KIND(t) == TK_CALL)
        depth += 7;
    else if (T_KIND(t) == TK_INTRINSIC)
        depth += 5;
    return (OptHashNode(t) & 0xffff) | (((cnt & 0xff) | depth << 8) << 16);
}

// 10bb6720: 16-bit hash of a node, by kind
unsigned __fastcall OptHashNode(TUPLE* t)
{
    unsigned char k = T_KIND(t);
    unsigned h;
    unsigned sum;
    int sh;
    TUPLE* l;

    switch (k) {
    case TK_ICONST:
        h = (unsigned)(t->u.icon.value >> 32) ^ (unsigned)t->u.icon.value;
        return (((int)h >> 16) ^ (h & 0xffff)) & 0xffff;
    case TK_8:
        h = *(unsigned*)t->u.sym.u.sym->offset;     // [unverified]
        return (((int)h >> 16) ^ (h & 0xffff)) & 0xffff;
    case TK_FCONST:
        h = t->u.fcon.value[0];
        return (((int)h >> 16) ^ (h & 0xffff)) & 0xffff;
    case TK_REG:
    case TK_SYM:
    case TK_DATAADDR:
        if (((1u << k) & 6) && T_DEF(t) != 0) {
            h = OptHashNode(T_DEF(t));
            return h & 0xffff;
        }
        if (((1u << k) & 6) && t->u.reg.sym->kind == SK_TMP) {
            h = t->u.reg.reg->offset;
            return (h << 6) & 0xffff;
        }
        h = t->u.reg.sym->key;
        h = (h >> 16) ^ (h & 0xffff);
        if (k == TK_DATAADDR)
            return h & 0xffff;
        return ((int)(h << 5) >> 16) ^ ((h & 0x7ff) << 5);
    case TK_EA:
    case TK_INDIR:
        h = (unsigned)((int)t->u.mem.disp >> 16) ^ (unsigned)((int)t->u.mem.disp & 0xffff);
        sum = h + (u16)T_OP(t) - 0x274;
        l = T_INDEX(t);
        if (l != 0) {
            h = OptHashNode(l);
            return (sum + (h << 8)) & 0xffff;
        }
        return sum & 0xffff;
    case TK_CODEADDR:
        l = t->u.sym.u.sym;
        if (SSR_FIELD(l, 0x08, u8) == 4 && (SSR_FIELD(l, 0x37, u32) & 0x4000) != 0) {
            h = SSR_FIELD(l, 0x54, u16);
            return h & 0xffff;
        }
        return 0;
    case TK_TEXT:
    case TK_REGSET:
    case TK_SYMSET:
        return 0;
    case TK_INSTR: case TK_MBINSTR: case TK_CALL: case TK_RETURN: case TK_QUESTION: case TK_BRANCH: case TK_INTRINSIC:
    case TK_SWITCH: case TK_EHINSTR: case TK_TUPLIST:
        sum = 0;
        sh = 0;
        for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
            sum += (RAW32(l, 0x10) & 0xffff) << sh;
            sh = (sh + 1) & 7;
        }
        return (sum + (u16)(T_OP(t) - 0x274)) & 0xffff;
    default: __assume(0);
    }
}

// 10bb68f0: wrap leaf (an operand of parent) in a negation. regs: leaf in eax, parent in ebx
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())
NOINL
TUPLE* __fastcall OptInsertUnary(TUPLE* leaf, TUPLE* parent, TUPLE* prev)
{
    TUPLE* l;
    TUPLE* n;

    if (parent != 0) {
        prev = 0;
        for (l = T_SRC(parent); l != 0 && l != leaf; l = T_NEXT(l))
            prev = l;
        TupUnlinkSrc(parent, leaf);
    }
    n = OptTupMakeTmpUnary(OPNEG, T_TY(leaf), leaf);
    if (parent != 0) {
        if (prev != 0) {
            TupInsertAfterLeaf(parent, prev, n);
            return n;
        }
        T_NEXT(n) = T_SRC(parent);
        T_SRC(parent) = n;
    }
    return n;
}

// 10bb6960: convert leaf (an operand of parent) to ty. regs: leaf in eax, parent in esi
NOINL
TUPLE* __fastcall OptInsertConvert(TUPLE* leaf, TUPLE* parent, TY ty)
{
    TUPLE* prev;
    TUPLE* l;
    TUPLE* n;

    if (T_TY(leaf) == ty)
        return leaf;
    if (parent != 0) {
        prev = 0;
        for (l = T_SRC(parent); l != 0 && l != leaf; l = T_NEXT(l))
            prev = l;
        TupUnlinkSrc(parent, leaf);
    }
    n = OptTupMakeTmpUnary(OPCONVERT, ty, leaf);
    if (parent != 0) {
        if (prev != 0) {
            TupInsertAfterLeaf(parent, prev, n);
            return n;
        }
        T_NEXT(n) = T_SRC(parent);
        T_SRC(parent) = n;
    }
    return n;
}
INL

// 10bb69e0: a new tree node opcode(src) with a fresh result temp of type ty. regs: ty in ax
TUPLE* __fastcall OptTupMakeTmpUnary(unsigned long opcode, TY ty, TUPLE* src)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* leaf = TupAlloc(TK_REG);
    TUPLE* n;

    T_OP(leaf) = OPREG;
    T_TY(leaf) = ty;
    leaf->u.reg.sym = s;
    leaf->u.reg.reg = s;
    n = TupMakeTmpUnary(opcode, ty, leaf, 0, 0);
    TupReplaceSrc(n, T_SRC(n), src);
    T_MARK(n) = 2;
    return n;
}

// 10bb6a40: replace instr (an operand of parent) by its own operand. regs: instr in esi, parent in ebx
TUPLE* __fastcall OptLiftSrc(TUPLE* instr, TUPLE* parent)
{
    TUPLE* s = T_SRC(instr);

    T_SRC(instr) = 0;
    if (T_ISLEAF(s))
        s->u.leaf.lflags &= 0xef;
    SymFree(T_DST(instr)->u.reg.sym->base);
    if (parent != 0)
        return TupReplaceSrc(parent, instr, s);
    TupFree(instr);
    return s;
}

// 10bb6a90: a subtree that is dropped must still execute its side effects: emit them as statements.
// Returns 0 when t had side effects (hoisted), 1 when it is pure.
int __fastcall OptHoistOutSideEffect(TUPLE* t)
{
    TUPLE* r;
    TUPLE* u;
    TUPLE* l;
    TUPLE* s;
    int safe;

    if (T_ISLEAF(t)) {
        if (OPT_MEMHASDEF(t)) {
            if (T_INDEX(t) != 0 && OPT_HASDEF(T_INDEX(t)) && OptHoistOutSideEffect(T_DEF(T_INDEX(t))) != 0)
                TupFree(T_DEF(T_INDEX(t)));
            t = T_BASE(t);
        }
        if (t != 0 && OPT_HASDEF(t) && OptHoistOutSideEffect(T_DEF(t)) != 0) {
            TupFree(T_DEF(t));
            return 1;
        }
    } else {
        if (TupQuerySideEffectHelper(t, 1) != 0) {
            safe = SduCheckSafeToRemove(t, T_BASE(t));
            RAW32(t, 0x10) = 0;
            r = SduRemoveNoEffect(t, 0);
            T_MARK(r) = 1;
            OptTreeToTuples(r);
            if (safe == 0 && T_KIND(t) == TK_CALL && (s = T_SRC(r)) != 0 && T_ISSYMREF(s) &&
                (u = T_DEF(s)) != 0 && (T_TY(s) & 0xf000) == 0x5000 && u == t) {
                for (u = T_DST(t); u != 0 && (u->u.reg.sym == 0 ||
                                              s->u.reg.sym->base->key != u->u.reg.sym->base->key);
                     u = T_NEXT(u))
                    ;
                TupRemoveDst(t, u);
                TupRemove(r);
            }
            return 0;
        }
        for (l = T_SRC(t); l != 0; l = T_NEXT(l))
            OptHoistOutSideEffect(l);
    }
    return 1;
}

// 10bb6c40: is t a tree of pure (mark 2) nodes down to its leaves
int __fastcall OptIsPureTree(TUPLE* t)
{
    TUPLE* d;
    TUPLE* l;

    for (;;) {
        if (!T_ISLEAF(t)) {
            if (T_MARK(t) != 2)
                return 0;
            d = T_DST(t);
            if (!T_ISMEM(d) || (!(T_BASE(d) != 0 && OPT_HASDEF(T_BASE(d))) && !(T_INDEX(d) != 0 && OPT_HASDEF(T_INDEX(d))))) {
                for (l = T_SRC(t); l != 0; l = T_NEXT(l))
                    if (OptIsPureTree(l) == 0)
                        return 0;
                return 1;
            }
            return 0;
        }
        if (OPT_HASDEF(t)) {
            t = T_DEF(t);
        } else if (T_ISMEM(t) && T_BASE(t) != 0 && OPT_HASDEF(T_BASE(t))) {
            t = T_DEF(T_BASE(t));
        } else {
            break;
        }
    }
    return 1;
}

// 10bb6d20
TUPLE* __fastcall OptDupPureTree(TUPLE* t)
{
    TUPLE* c = TupCopy(t);

    if (c->u.h.iflags & 1)
        OptRenameTmpRegs(c);
    else
        OptRenameLeafTmpRegs(c);
    return c;
}

// 10bb6d50
void __fastcall OptRenameTmpRegs(register TUPLE* t)
{
    TUPLE* d = T_DST(t);
    TUPLE* leaf;
    TUPLE* l;
    SYM* s;
    register TY ty;

    if (T_ISSYMREF(d) && T_DEF(d) != 0) {
        ty = T_TY(d);
        s = SymMakeTmpReg(ty);
        leaf = TupAlloc(TK_REG);
        T_OP(leaf) = OPREG;
        T_TY(leaf) = ty;
        leaf->u.reg.sym = s;
        leaf->u.reg.reg = s;
        TupReplaceDst(t, T_DST(t), leaf);
        s = leaf->u.reg.sym;
        if (s->base->equivNext == 0)
            s->def = t;
        else
            SymSetSyDef(s, t);
    }
    for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
        if (l->u.h.iflags & 1)
            OptRenameTmpRegs(l);
        else
            OptRenameLeafTmpRegs(l);
    }
}

// 10bb6df0
__declspec(noinline) TUPLE* __fastcall OptDupPureTree(TUPLE* t);
void __fastcall OptRenameLeafTmpRegs(TUPLE* l)
{
    TUPLE* dup;
    TUPLE* cp;
    SYM* ns;
    TUPLE** bp = &T_BASE(l);

    if (T_ISMEM(l)) {
        if ((T_BASE(l) != 0 && T_ISSYMREF(T_BASE(l)) && T_DEF(T_BASE(l)) != 0) ||
            (T_INDEX(l) != 0 && T_ISSYMREF(T_INDEX(l)) && T_DEF(T_INDEX(l)) != 0)) {
            l = T_INDEX(l);
            if (l != 0 && T_ISSYMREF(l) && T_DEF(l) != 0) {
                dup = OptDupPureTree(T_DEF(l));
                cp = TupCopy(T_DST(dup));
                ns = SymMakeEquiv(cp->u.reg.sym, T_TY(l), T_TY(l) & 0xfff, l->u.reg.sym->offset);
                l->u.reg.sym = ns;
                l->u.reg.reg = ns;
                T_TY(l) = T_TY(cp);
            }
            l = *bp;
        }
    }
    if (l != 0 && T_ISSYMREF(l) && T_DEF(l) != 0) {
        dup = OptDupPureTree(T_DEF(l));
        cp = TupCopy(T_DST(dup));
        ns = SymMakeEquiv(cp->u.reg.sym, T_TY(l), T_TY(l) & 0xfff, l->u.reg.sym->offset);
        l->u.reg.sym = ns;
        l->u.reg.reg = ns;
        T_TY(l) = T_TY(cp);
    }
}

// 10bb6f00: the constant c with x op c == x (0 for add/sub/shift/or/xor, 1 for mul/div, -1 for and), or 0
TUPLE* __fastcall OptIdentityCst(unsigned long op, TY ty)
{
    switch (op) {
    case OPADD:
    case OPSUB:
    case OPSHL:
    case OPOR:
    case OPXOR:
    case OPSHR:
        if (((1u << (ty >> 12)) & 0x1e) != 0)
            return TupMakeIntConst(ty, 0);
        if ((ty & 0xf000) == 0x5000 && (~(CurFunc->pragstat >> 12) & 1) != 0)
            return TupMakeFloatConst(ty, Flzero.w);
        break;
    case OPMUL:
    case OPDIV:
        if (((1u << (ty >> 12)) & 0x1e) != 0)
            return TupMakeIntConst(ty, 1);
        if ((ty & 0xf000) == 0x5000)
            return TupMakeFloatConst(ty, Flone.w);
        break;
    case OPAND:
        if (((1u << (ty >> 12)) & 0x1e) != 0)
            return TupMakeIntConst(ty, TupFixIval(~0ULL, ty));
        break;
    }
    return 0;
}

// 10bb7080: the constant c with x op c == c (0 for mul/and, -1 for or), or 0
TUPLE* __fastcall OptDegenerateCst(unsigned long op, TY ty)
{
    TUPLE* k;

    switch (op) {
    case OPMUL:
    case OPAND:
        if (((1u << (ty >> 12)) & 0x1e) != 0) {
            k = TupAlloc(TK_ICONST);
            T_OP(k) = OPICONST;
            T_TY(k) = ty;
            k->u.icon.value = TupFixIval(0, ty);
            return k;
        }
        break;
    case OPOR:
        return TupMakeIntConst(ty, TupFixIval(~0ULL, ty));
    }
    return 0;
}

// 10bb70f0: the first constant operand in the list l, or 0
__declspec(noinline) TUPLE* __fastcall OptHasConst(TUPLE* l)
{
    while (l != 0) {
        if (T_KIND(l) == TK_ICONST || T_KIND(l) == TK_FCONST)
            return l;
        l = T_NEXT(l);
    }
    return 0;
}

// 10bb7110: is the value of t known to be nonnegative
int __fastcall OptIsPositive(TUPLE* t)
{
    TUPLE* c;
    TUPLE* c2;
    TY ty;
    unsigned sz;
    unsigned __int64 m;

    if ((t->u.h.iflags & 1) == 0) {
        if (T_OP(t) != OPICONST)
            return 0;
        m = (unsigned __int64)OptAdjustLongVal(t, 0);
        if ((m & (unsigned __int64)t->u.icon.value) != 0)
            return 0;
        return 1;
    }
    c = T_SRC(t);
    c2 = T_NEXT(c);
    if (T_OP(t) == OPCONVERT) {
        ty = T_TY(c);
        if (((1u << (ty >> 12)) & 0x1e) == 0)
            return 0;
        sz = T_TY(t) & 0xfff;
        if (sz < (ty & 0xfff))
            return 0;
        if ((ty & 0xf000) == 0x2000 && (ty & 0xfff) < sz)
            return 1;
    } else {
        if (T_OP(t) == OPAND) {
            if (OptIsPositive(c) != 0)
                return 1;
            if (OptIsPositive(c2) != 0)
                return 1;
            return 0;
        }
        if (T_OP(t) != OPSHR)
            return 0;
        if ((T_TY(t) & 0xf000) == 0x2000 && T_KIND(c2) == TK_ICONST)
            return 1;
    }
    return OptIsPositive(c) != 0;
}

// 10bb71e0: the most negative value of t's type (sign-extended to 64 bits)
__declspec(noinline) __int64 __fastcall OptAdjustLongVal(TUPLE* t, long unused)
{
    TY sz = T_TY(t) & 0xfff;
    long low = 0x80000000;
    __int64 v;
    int n;

    if (sz == 4)
        return low;
    if (sz < 4)
        return low >> ((4 - sz) * 8);
    v = low;
    for (n = sz - 4; n != 0; n--)
        v <<= 8;
    return v;
}

// 10bb7240: are the trees a and b free of side effects (so equal trees may be merged)
__declspec(noinline) int __fastcall OptAreEqualTrees(TUPLE* a, TUPLE* b)
{
    return !TupQuerySideEffectHelper(a, 1) && !SduTreeQuerySideEffect2(a);
}

// 10bb7270: (cmp ? a : b) peepholes: both arms equal, or (x != 0) ? x : 0
TUPLE* __fastcall OptSimpleQopPeeps(TUPLE* t, TUPLE* parent)
{
    TUPLE* c = T_SRC(t);
    TUPLE* a;
    TUPLE* b;
    TUPLE* x;
    unsigned cc;

    if (T_OP(c) == OPCMP) {
        cc = t->u.q.cc;
        if (cc == 2) {
            a = T_NEXT(c);
            b = T_NEXT(a);
        } else {
            b = T_NEXT(c);
            a = T_NEXT(b);
        }
        // here a = the arm taken when the compare is false, b the other
        if (TupCmpInstrs(a, b) == 0) {
            OptHoistOutSideEffect(t);
            goto pick;
        }
        if (cc == 2 || cc == 1) {
            x = T_SRC(c);
            if (T_KIND(x) == TK_ICONST && x->u.icon.value == 0) {
                x = T_NEXT(x);
            } else {
                if (T_KIND(T_NEXT(x)) != TK_ICONST)
                    return 0;
                if (T_NEXT(x)->u.icon.value != 0)
                    return 0;
                x = T_SRC(c);
            }
            {
                TUPLE* d = (T_KIND(a) == TK_ICONST && a->u.icon.value == 0) ? b : a;
                if (((T_KIND(a) == TK_ICONST && a->u.icon.value == 0) ||
                     (T_KIND(b) == TK_ICONST && b->u.icon.value == 0)) &&
                    TupCmpInstrs(x, d) == 0 && OptAreEqualTrees(x, d) != 0) {
                    a = d;
pick:
                    TupUnlinkSrc(t, a);
                    if (parent != 0) {
                        TupReplaceSrc(parent, t, a);
                        return a;
                    }
                    TupFree(t);
                    return a;
                }
            }
        }
    }
    return 0;
}

// 10bb7380: (x & single-bit ? a : b) with a and b differing in one bit: compute it with shifts and masks
TUPLE* __fastcall OptSingleBitQop(TUPLE* t, TUPLE* parent)
{
    TUPLE* c = T_SRC(t);
    TUPLE* a;
    TUPLE* b;
    TUPLE* x;
    TUPLE* andn;
    TUPLE* m;
    TUPLE* r;
    unsigned __int64 diff;
    int mv;
    int base;
    TY ty;
    TY wide;

    if (T_OP(c) != OPCMP)
        return 0;
    if (((1u << (T_TY(c) >> 12)) & 0x1e) == 0)
        return 0;
    if (t->u.q.cc == 2) {
        a = T_NEXT(c);
        b = T_NEXT(a);
    } else {
        if (t->u.q.cc != 1)
            return 0;
        b = T_NEXT(c);
        a = T_NEXT(b);
    }
    if (((1u << T_KIND(a)) & 0x380) == 0 || ((1u << T_KIND(b)) & 0x380) == 0)
        return 0;
    diff = (unsigned __int64)(a->u.icon.value ^ b->u.icon.value);
    if (diff != 0) {
        if ((__int64)diff < 0 || (diff & (diff - 1)) != 0)
            return 0;
    }
    x = T_SRC(c);
    if (((1u << T_KIND(x)) & 0x380) == 0 || x->u.icon.value != 0) {
        if (((1u << T_KIND(T_NEXT(x))) & 0x380) == 0 || T_NEXT(x)->u.icon.value != 0)
            return 0;
    } else {
        x = T_NEXT(x);
    }
    if (T_OP(x) != OPAND)
        return 0;
    andn = T_SRC(x);
    if (((1u << T_KIND(andn)) & 0x380) != 0 && andn->u.icon.value > 0 &&
        ((unsigned __int64)andn->u.icon.value & ((unsigned __int64)andn->u.icon.value - 1)) == 0) {
        m = andn;
    } else {
        m = T_NEXT(andn);
        if (((1u << T_KIND(m)) & 0x380) == 0 || m->u.icon.value <= 0 ||
            ((unsigned __int64)m->u.icon.value & ((unsigned __int64)m->u.icon.value - 1)) != 0)
            return 0;
        andn = T_SRC(x);
    }
    mv = (unsigned __int64)m->u.icon.value;
    if (mv == 0)
        return 0;
    TupUnlinkSrc(c, x);
    if (a->u.icon.value < b->u.icon.value) {
        r = TupMakeTmpBinary(OPXOR, T_TY(x), x, TupMakeIntConst(T_TY(x), (__int64)mv), 0, 0);   // [unverified]
        if (!T_ISLEAF(r)) {
            TupDetachInstrMemRefRegs(r);
            T_MARK(r) = 2;
        }
        x = r;
    }
    ty = T_TY(c);
    wide = ((T_TY(t) & 0xfff) <= (ty & 0xfff)) ? ty : T_TY(t);
    wide = (wide & 0xfff) | 0x2000;
    if (wide != ty && T_TY(x) != wide)
        x = OptTupMakeTmpUnary(OPCONVERT, wide, x);
    if (diff != mv) {
        int sh;
        if (diff > mv) {
            sh = (int)OptLog2(diff) - (int)OptLog2(mv);
            r = TupMakeTmpBinary(OPSHL, T_TY(x), x, TupMakeIntConst(T_TY(x), sh), 0, 0);
        } else {
            sh = (int)OptLog2(mv) - (int)OptLog2(diff);
            r = TupMakeTmpBinary(OPSHR, T_TY(x), x, TupMakeIntConst(T_TY(x), sh), 0, 0);
        }
        if (!T_ISLEAF(r)) {
            TupDetachInstrMemRefRegs(r);
            T_MARK(r) = 2;
        }
        x = r;
    }
    if (T_TY(x) != T_TY(t))
        x = OptTupMakeTmpUnary(OPCONVERT, T_TY(t), x);
    base = (unsigned __int64)(a->u.icon.value & b->u.icon.value);
    if (base != 0) {
        r = TupMakeTmpBinary(OPOR, T_TY(x), x, TupMakeIntConst(T_TY(x), (__int64)base), 0, 0);
        if (!T_ISLEAF(r)) {
            TupDetachInstrMemRefRegs(r);
            T_MARK(r) = 2;
        }
        x = r;
    }
    if (parent != 0) {
        TupReplaceSrc(parent, t, x);
        return x;
    }
    TupFree(t);
    return x;
}

// 10bb7730: (x << a) | (x >> (w - a)) is a rotate; intr = the rotate intrinsic (0x9f or 0xa0)
TUPLE* __fastcall OptRotatePeep(TUPLE* t, TUPLE* parent, unsigned short intr)
{
    TUPLE* a;
    TUPLE* b;
    TUPLE* xa;
    TUPLE* ca;
    TUPLE* cb;
    TUPLE* addn = 0;
    TUPLE* neg = 0;
    TUPLE* v;
    TUPLE* r;
    TUPLE* t1;
    TUPLE* t2;
    unsigned e1, e2;
    int sum = 0;
    TY ty;
    unsigned sz;

    if ((T_TY(t) & 0xfff) < 5 && T_OP(t) == OPOR && Wvm_flag == 0) {
        if (intr == 0x9f) {
            e1 = OPSHR;
            e2 = OPSHL;
        } else {
            e1 = OPSHL;
            e2 = OPSHR;
        }
        a = T_SRC(t);
        if (T_OP(a) != e1)
            return t;
        b = T_NEXT(a);
        if (b == 0 || T_OP(b) != e2 || T_NEXT(b) != 0)
            return t;
        xa = T_SRC(a);
        ca = T_NEXT(xa);
        if (T_OP(ca) == OPADD)
            addn = ca;
        else if (T_OP(ca) == OPCONVERT && T_OP(T_SRC(ca)) == OPADD)
            addn = T_SRC(ca);
        if (addn == 0 || T_OP(T_SRC(addn)) != OPNEG || T_NEXT(T_SRC(addn)) == 0 ||
            T_KIND(T_NEXT(T_SRC(addn))) != TK_ICONST || T_NEXT(T_NEXT(T_SRC(addn))) != 0) {
            // both shift counts constants
            if (T_KIND(ca) != TK_ICONST)
                return t;
            cb = T_NEXT(T_SRC(b));
            if (T_KIND(cb) != TK_ICONST)
                return t;
            sum = cb->u.icon.value + ca->u.icon.value;
            v = xa;
            if (cb->u.icon.value < ca->u.icon.value) {
                intr = (intr == 0x9f) + 0x9f;
                v = xa;
            }
        } else {
            neg = T_SRC(addn);
            sum = T_NEXT(neg)->u.icon.value;
            v = T_SRC(neg);
            if (TupCmpInstrs(v, T_NEXT(T_SRC(b))) != 0 || OptAreEqualTrees(v, T_NEXT(T_SRC(b))) == 0) {
                if (T_OP(v) == OPCONVERT)
                    v = T_SRC(v);
                if (TupCmpInstrs(v, T_NEXT(T_SRC(b))) != 0)
                    return t;
                if (OptAreEqualTrees(v, T_NEXT(T_SRC(b))) == 0)
                    return t;
            }
        }
        if (sum != 0) {
            ty = T_TY(xa);
            if ((T_TY(t) & 0xf000) != 0x2000 || sum != (__int64)(ty & 0xfff) * 8) {
                if (T_OP(xa) != OPCONVERT)
                    return t;
                ty = T_TY(T_SRC(xa));
                if ((ty & 0xf000) != 0x2000)
                    return t;
                if ((T_TY(xa) & 0xfff) <= (ty & 0xfff))
                    return t;
                if (sum != (__int64)(ty & 0xfff) * 8)
                    return t;
                if (parent == 0)
                    return t;
                if ((T_TY(parent) ^ ty) & 0xfff)
                    return t;
            }
            sz = ty & 0xfff;
            if (sz == 1)
                intr = (intr == 0x9f) * 2 + 0x5f5;
            else if (sz == 2)
                intr = (intr == 0x9f) * 2 + 0x5f6;
            else if (sz == 8)
                intr = (intr != 0x9f) + 0x32d;
            if (TupCmpInstrs(xa, T_SRC(T_SRC(b))) == 0 && OptAreEqualTrees(xa, T_SRC(T_SRC(b))) != 0) {
                // [unverified] the replacement is built from the two operand trees
                TupUnlinkSrc(a, xa);
                t1 = OptTupMakeTmpUnary(OPASSIGN, T_TY(xa), xa);
                if (!T_ISLEAF(t1)) {
                    TupDetachInstrMemRefRegs(t1);
                    T_MARK(t1) = 2;
                }
                TupUnlinkSrc(a, ca);
                t2 = OptTupMakeTmpUnary(OPASSIGN, T_TY(ca), ca);
                if (!T_ISLEAF(t2)) {
                    TupDetachInstrMemRefRegs(t2);
                    T_MARK(t2) = 2;
                }
                r = TupMakeTmpIntrinsic(OPINTRINSIC, ty, T_DST(t1), T_DST(t2), 0, 0, intr, 0, 0);
                if (!T_ISLEAF(r)) {
                    TupDetachInstrMemRefRegs(r);
                    T_MARK(r) = 2;
                }
                T_MARK(r) = 1;
                if (ty != T_TY(t) && T_TY(r) != T_TY(t))
                    r = OptTupMakeTmpUnary(OPCONVERT, T_TY(t), r);
                if (parent == 0)
                    TupFree(t);
                else
                    TupReplaceSrc(parent, t, r);
                OptChanged = 1;
                return r;
            }
        }
    }
    return t;
}

// 10bb7ba0: change the type of leaf l to ty. regs: ty in ax
__declspec(noinline) void __fastcall OptChangeSrcType(TUPLE* l, TY ty)
{
    if (T_TY(l) == ty)
        return;
    TupChangeLeafType(l, ty);
}

// 10bb7bc0: change the type of the result leaf l to ty. regs: ty in ax
void __fastcall OptChangeDstType(TUPLE* l, TY ty)
{
    if (T_TY(l) == ty)
        return;
    TupChangeLeafType(l, ty);
    if (T_KIND(l) == TK_REG && l->u.reg.sym->def != 0)
        l->u.reg.reg = l->u.reg.sym;
}

