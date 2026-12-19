// c2.dll factor.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\factor.obj): factoring of expression trees.
// a*b + a*c -> a*(b+c), (a|b)&(a|c) -> a|(b&c), (x<<n)+(y<<n) and the constant forms of those, plus (x&m)^(y&~m).
// A term is an operand of the tree node being factored; `Opfactor` is the operation whose operand is the factor and
// `Uopskip` a unary operation (OPNEG / OPILLEGAL = none) looked through first. First draft: see factor.md.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"factor.c"

// c2.h "misc.obj" (shifts: the CRT's 64-bit helpers are used through the C operators)

#define OP_NEGU        OPNEG
#define T_OP(t)        ((t)->u.h.opcode)
#define T_KIND(t)      ((t)->u.h.kind)
#define T_SRC(t)       ((t)->u.instr.src)
#define T_DST(t)       ((t)->u.instr.dst)
#define T_NEXT(t)      ((t)->u.h.next)
#define T_MARK(t)      (*(u8*)((char*)(t) + 0x1c))            // 2 = pure expression
#define T_KEY(t)       (*(u32*)((char*)(t) + 0x10))           // sort key written by FactCanonSort
#define T_VAL(t)       ((t)->u.icon.value)
#define IS_LEAF(t)     ((1 << (T_KIND(t) & 0x1f)) & TK_LEAF_MASK)
#define IS_SHIFT(op)   ((op) == OPSHL || (op) == OPSHR)

// factor.obj statics
static unsigned Uopskip;                // 0x10d12840 unary operation skipped over a term
static unsigned Opfactor;               // 0x10d12844 operation whose operand is the factor
static FACTHASH* FactHash[16];          // 0x10d12848 use counts of the terms

// The factor of a term: look through the unary op, then through the factored op to its (first, or for shifts
// second) operand, and through the unary op again. The original open-codes this at every use.
static TUPLE* FactFactorOf(TUPLE* t, unsigned opf, unsigned uskip)
{
    if (T_OP(t) == uskip)
        t = T_SRC(t);
    if (T_OP(t) == opf) {
        if (IS_SHIFT(opf))
            t = T_NEXT(T_SRC(t));
        else
            t = T_SRC(t);
        if (T_OP(t) == uskip)
            t = T_SRC(t);
    }
    return t;
}
#define FACTOR(t) FactFactorOf((t), Opfactor, Uopskip)

// Mark a fresh temporary tree node (not a leaf) as a pure expression.
#define MARK_TMP(x) do { if (!IS_LEAF(x)) { TupDetachInstrMemRefRegs(x); T_MARK(x) = 2; } } while (0)

// 10b251b0 regs: t ebp, parent stack
TUPLE* __fastcall Factoring(TUPLE* t, TUPLE* parent)
{
    switch (T_OP(t)) {
    case OPADD: {
        TUPLE* l;
        for (l = T_SRC(t); l; l = T_NEXT(l)) {
            if (T_OP(l) == OPSHL && OptShlToMul(l))
                FactCanonSort(l);
        }
        if (FactVar(t, OPMUL, OPNEG))
            return OptPeeps(t, parent);
        break;
    }
    case OPAND:
        if (FactVar(t, OPOR, OPILLEGAL))
            return OptPeeps(t, parent);
        if (FactIsCandidate(t, OPSHL, OPILLEGAL) && FactVar(t, OPSHL, OPILLEGAL))
            return OptPeeps(t, parent);
        if (FactIsCandidate(t, OPSHR, OPILLEGAL)) {
            if (FactVar(t, OPSHR, OPILLEGAL))
                return OptPeeps(t, parent);
        }
        break;
    case OPOR:
    case OPXOR:
        if (FactVar(t, OPAND, OPILLEGAL))
            return OptPeeps(t, parent);
        if (FactIsCandidate(t, OPSHL, OPILLEGAL) && FactVar(t, OPSHL, OPILLEGAL))
            return OptPeeps(t, parent);
        if (FactIsCandidate(t, OPSHR, OPILLEGAL) && FactVar(t, OPSHR, OPILLEGAL))
            return OptPeeps(t, parent);
        if (OptPass != 2)
            break;
        if (FactXor(t, parent))
            return OptPeeps(t, parent);
        break;
    case OPCMP: {
        unsigned char cc;
        TUPLE *b, *c;
        if (OptPass != 2)
            break;
        cc = parent ? parent->u.q.cc : (unsigned char)(TuRoot->u.h.type & 0xf);
        if ((FactIsCandidate(t, OPSHR, OPILLEGAL) && FactConst(t, OPSHR, OPILLEGAL))
            || (((t->u.h.type & 0xf000) != 0x1000 || cc == 1 || cc == 2)
                && FactIsCandidate(t, OPSHL, OPILLEGAL) && FactConst(t, OPSHL, OPILLEGAL))) {
            TUPLE* tmp;
            if (T_NEXT(T_SRC(t))) {
                TupFree(T_NEXT(T_SRC(t)));
                T_NEXT(T_SRC(t)) = 0;
            }
            b = T_SRC(t);
            c = T_SRC(b);
            T_SRC(t) = T_SRC(c);
            T_SRC(c) = 0;
            if (parent) {
                TupInsertAfterLeaf(parent, t, b);
                TupUnlinkSrc(parent, t);
            }
            TupReplaceSrc(b, c, t);
            {
                __int64 m = OptAndMask(b);
                T_VAL(T_NEXT(T_SRC(b))) = TupFixIval(m, b->u.h.type);
            }
            T_NEXT(T_SRC(b))->u.h.type = b->u.h.type;
            b->u.h.opcode = OPAND;
            tmp = b;
            OptDistrib(&tmp, OPCMP, parent);
            return tmp;
        }
        if ((cc == 1 || cc == 2) && T_OP(T_SRC(t)) == OPAND && T_OP(T_NEXT(T_SRC(t))) == OPAND
            && FactConst(t, OPAND, OPILLEGAL)) {
            TUPLE* x;
            TUPLE* zero = TupMakeIntConst(t->u.h.type, 0);
            TupAppendSrc(t, zero);
            x = T_NEXT(T_SRC(T_SRC(t)));
            x->u.h.opcode = OPXOR;
            TupReplaceDst(x, T_DST(x), TupMakeTmpReg(x->u.h.type));
            SymSetSyDef(T_DST(x)->u.reg.sym, x);
        }
        break;
    }
    default:
        break;
    }
    return t;
}

// 10b254f0 regs: t eax, opf ecx. Does the term list of t hold a term of operation opf (through uskip)?
int __fastcall FactIsCandidate(TUPLE* t, unsigned long opf, unsigned long uskip)
{
    TUPLE* l = T_SRC(t);
    while (l) {
        if (T_OP(l) == OPILLEGAL)   // the 14.00 code compares with the constant OPILLEGAL
            l = T_SRC(l);
        if (T_OP(l) == opf)
            return 1;
        l = T_NEXT(l);
    }
    return 0;
}

// 10b25520 regs: t stack, parent stack. -a op -b -> -(a op b): when every term is a negation, strip them and
// negate the result.
TUPLE* __fastcall FactUnary(TUPLE* t, TUPLE* parent, unsigned long op)
{
    TUPLE* l;
    for (l = T_SRC(t); l; l = T_NEXT(l))
        if (T_OP(l) != OPNEG)
            return t;
    for (l = T_SRC(t); l; ) {
        TUPLE* inner = T_SRC(l);
        TUPLE* next = T_NEXT(l);
        T_SRC(l) = 0;
        if ((1 << T_KIND(inner)) & TK_LEAF_MASK)
            inner->u.leaf.lflags &= ~0x10;
        SymFree(T_DST(l)->u.reg.sym->base);
        TupReplaceSrc(t, l, inner);
        l = next;
    }
    {
        TUPLE* r = OptInsertUnary(t, parent, 0);
        OptChanged = 1;
        return OptPeeps(r, parent);
    }
}

// 10b255c0 regs: t edi, saved ecx. (x & m) << c  ->  (x << c) & (m << c); *saved = m.
int __fastcall FactPullMaskUp(TUPLE* t, __int64* saved)
{
    if (T_OP(t) == OPSHL || (T_OP(t) == OPSHR && (t->u.h.type & 0xf000) == 0x2000)) {
        TUPLE* node = T_SRC(t);
        TUPLE* count = T_NEXT(node);
        if (T_KIND(count) == TK_ICONST && T_OP(node) == OPAND) {
            TUPLE* mask = T_NEXT(T_SRC(node));
            if (T_NEXT(mask) == 0 && T_KIND(mask) == TK_ICONST) {
                *saved = T_VAL(mask);
                TupUnlinkSrc(t, count);
                TupUnlinkSrc(node, mask);
                if (T_OP(t) == OPSHL)
                    T_VAL(mask) = TupFixIval(T_VAL(mask) << (int)T_VAL(count), mask->u.h.type);
                else
                    T_VAL(mask) = TupFixIval(T_VAL(mask) >> (int)T_VAL(count), mask->u.h.type);
                TupAppendSrc(t, mask);
                TupAppendSrc(node, T_NEXT(node));
                node->u.h.opcode = T_OP(t);
                t->u.h.opcode = OPAND;
                return 1;
            }
        }
    }
    return 0;
}

// 10b25690 regs: t ebx. Undo FactPullMaskUp: t = AND(SHx(x, c), m') -> SHx(AND(x, m), c).
void __fastcall FactPushDownMask(TUPLE* t, __int64 mask)
{
    TUPLE* node = T_SRC(t);
    TUPLE* count = T_NEXT(T_SRC(node));
    TUPLE* m = T_NEXT(node);
    TupUnlinkSrc(t, m);
    TupUnlinkSrc(node, count);
    T_VAL(m) = mask;
    TupAppendSrc(t, count);
    TupAppendSrc(node, m);
    t->u.h.opcode = T_OP(node);
    node->u.h.opcode = OPAND;
}

// 10b256f0 regs: t ebp. (x & m) ^ (y & ~m) -> ((x ^ y) & m) ^ y
#define MARK_TMP_X(x) do { if (!((1 << T_KIND(x)) & TK_LEAF_MASK)) { TupDetachInstrMemRefRegs(x); T_MARK(x) = 2; } } while (0)
int __fastcall FactXor(TUPLE* t, TUPLE* parent)
{
    TUPLE* s0 = T_SRC(t);
    TUPLE* s1 = T_NEXT(s0);
    __int64 m0, m1;
    int p0 = FactPullMaskUp(s0, &m0);
    int p1 = FactPullMaskUp(s1, &m1);

    if (T_OP(s0) == OPAND && s1 && T_OP(s1) == OPAND) {
        TUPLE* c0;
        for (c0 = T_SRC(s0); c0; c0 = T_NEXT(c0)) {
            TUPLE* c1;
            if (T_KIND(c0) != TK_ICONST)
                continue;
            for (c1 = T_SRC(s1); c1; c1 = T_NEXT(c1)) {
                if (T_KIND(c1) != TK_ICONST)
                    continue;
                if (TupFixIval(-1, t->u.h.type) == (T_VAL(c1) ^ T_VAL(c0))) {
                    int swap;
                    TUPLE *u, *v, *keep, *drop, *x, *y, *z;
                    if ((unsigned __int64)T_VAL(c0) < (unsigned __int64)T_VAL(c1)) {
                        swap = 1;
                        x = s1;
                    } else {
                        swap = 0;
                        x = s0;
                    }
                    if (!OptIsPureTree(x))
                        goto no;
                    OptChanged = 1;
                    TupUnlinkSrc(s0, c0);
                    u = OptPeeps(s0, t);
                    TupUnlinkSrc(t, u);
                    TupUnlinkSrc(s1, c1);
                    v = OptPeeps(s1, t);
                    TupUnlinkSrc(t, v);
                    drop = c0;
                    keep = c1;
                    if (swap) {
                        TUPLE* tmp = u; u = v; v = tmp;
                        drop = c1;
                        keep = c0;
                    }
                    TupFree(drop);
                    y = TupMakeTmpBinary(OPXOR, t->u.h.type, u, v, 0, 0);
                    MARK_TMP_X(y);
                    z = TupMakeTmpBinary(OPAND, t->u.h.type, y, keep, 0, 0);
                    MARK_TMP_X(z);
                    x = TupMakeTmpBinary(OPXOR, t->u.h.type, z, OptDupPureTree(u), 0, 0);
                    MARK_TMP_X(x);
                    TupAppendSrc(t, x);
                    return 1;
                }
            }
        }
    }
no:
    if (p0)
        FactPushDownMask(s0, m0);
    if (p1)
        FactPushDownMask(s1, m1);
    return 0;
}

// 10b25940 regs: t ecx, opf eax, uskip stack. Factor common terms out of t's operands.
int __fastcall FactVar(TUPLE* t, unsigned long opf, unsigned long uskip)
{
    TUPLE* first;
    TUPLE* cur;
    int changed;

    Uopskip = uskip;
    Opfactor = opf;
    first = T_SRC(t);
    cur = T_NEXT(first);
    changed = 0;
    if (T_NEXT(cur) != 0 || T_OP(first) == opf || T_OP(cur) == opf
        || (T_OP(first) == uskip && T_OP(T_SRC(first)) == opf)
        || (T_OP(cur) == uskip && T_OP(T_SRC(cur)) == opf)) {
        FactCanonSort(t);
        FactHashInit();
        FactUseCounts(t, opf, uskip);
        FactVarSort(t, opf, uskip);
    }
    first = T_SRC(t);
    {
        TUPLE* f = FACTOR(first);
        if (OptPass == 2 || !((1 << T_KIND(f)) & 0x380)) {
            cur = T_NEXT(first);
            while (cur) {
                TUPLE* next = T_NEXT(cur);
                TUPLE *f1, *f2;
                if (!((opf != OPSHL && opf != OPSHR) || (T_OP(T_SRC(t)) == opf && T_OP(cur) == opf)))
                    break;
                f1 = FACTOR(cur);
                f2 = FACTOR(T_SRC(t));
                if (TupCmpInstrs(f2, f1) != 0 || TupQuerySideEffectHelper(f2, 1)
                    || SduTreeQuerySideEffect2(f2) != 0)
                    break;
                OptChanged = 1;
                changed = 1;
                FactMergeFact(t, T_SRC(t), cur, opf, uskip);
                cur = next;
            }
        }
    }
    freememInl(7);
    if (!changed)
        return FactConst(t, opf, uskip);
    return 1;
}

// 10b25b90 regs: t esi. Replace the terms a and b of t by one term: common * (rem(a) op rem(b)).
#define MARK_TMP_M(x) do { if (!((1 << T_KIND(x)) & TK_LEAF_MASK)) { TupDetachInstrMemRefRegs(x); T_MARK(x) = 2; } } while (0)
void __fastcall FactMergeFact(TUPLE* t, TUPLE* a, TUPLE* b, unsigned long opf, unsigned long uskip)
{
    TUPLE* common = FactGetCommonFactor(a, b, opf);
    TUPLE *ra, *rb, *sum, *res;

    TupUnlinkSrc(t, a);
    TupUnlinkSrc(t, b);
    ra = FactGetRem(a, common, opf, uskip);
    rb = FactGetRem(b, common, opf, uskip);
    if (T_OP(t) == OPCMP)
        sum = TupMakeTmpCompare(OPCMP, t->u.h.type, ra, rb, 0, 0);
    else
        sum = TupMakeTmpBinary(T_OP(t), t->u.h.type, ra, rb, 0, 0);
    MARK_TMP_M(sum);
    sum = OptConstFold(sum, 0);
    if (IS_SHIFT(opf))
        res = TupMakeTmpBinary(opf, t->u.h.type, sum, common, 0, 0);
    else
        res = TupMakeTmpBinary(opf, t->u.h.type, common, sum, 0, 0);
    T_NEXT(res) = T_SRC(t);
    T_SRC(t) = res;
    MARK_TMP_M(res);
}

// 10b25c90 regs: term eax, common ecx, opf ebx. What is left of a term once the common factor is removed.
TUPLE* __fastcall FactGetRem(TUPLE* term, TUPLE* common, unsigned long opf, unsigned long uskip)
{
    TUPLE* rem = FactRemConst(term, common, opf);
    TUPLE* cur = term;
    TUPLE* holder = 0;

    if (T_OP(term) == uskip) {
        cur = T_SRC(term);
        holder = term;
    }
    if (T_OP(cur) == opf) {
        TUPLE* inner = IS_SHIFT(opf) ? T_NEXT(T_SRC(cur)) : T_SRC(cur);
        holder = cur;
        cur = inner;
        if (T_OP(inner) == uskip) {
            holder = inner;
            cur = T_SRC(inner);
        }
    }
    if (holder) {
        TupReplaceSrc(holder, cur, rem);
        return OptPeeps(term, 0);
    }
    TupFree(cur);
    return OptPeeps(rem, 0);
}

// 10b25d20 regs: term eax, common ecx, opf ebx. The constant that remains of the term's constant factor.
TUPLE* __fastcall FactRemConst(TUPLE* term, TUPLE* common, unsigned long opf)
{
    TUPLE* x = FACTOR(term);

    if (T_KIND(x) == TK_ICONST) {
        __int64 a = T_VAL(x);
        __int64 b = T_VAL(common);
        if (a != b || (T_KIND(term) == TK_ICONST && IS_SHIFT(opf))) {
            unsigned ty = x->u.h.type;
            __int64 r;
            switch (opf) {
            case OPMUL:
                r = ((ty & 0xf000) == 0x2000) ? (__int64)((unsigned __int64)a / (unsigned __int64)b) : a / b;
                break;
            case OPSHL:
                if (T_KIND(term) == TK_ICONST) { r = a >> (int)b; break; }
                goto diff;
            case OPAND:
                r = a;
                break;
            case OPOR:
                r = a ^ b;
                break;
            case OPSHR:
                if (T_KIND(term) == TK_ICONST) { r = a << (int)b; break; }
                // fall through
            diff:
                r = a - b;
                if (r < 0)
                    r = b - a;
                break;
            default: __assume(0);
            }
            {
                TUPLE* c = TupAlloc(TK_ICONST);
                c->u.h.opcode = OPICONST;
                c->u.h.type = (TY)ty;
                T_VAL(c) = TupFixIval(r, (TY)ty);
                return c;
            }
        }
    }
    return OptIdentityCst(x->u.h.type, (unsigned short)opf);
}

// 10b25e90 regs: a edi, b ebx. The factor two terms share, as a new constant leaf (a copy).
TUPLE* __fastcall FactGetCommonFactor(TUPLE* a, TUPLE* b, unsigned long opf)
{
    TUPLE* fa = FACTOR(a);
    TUPLE* fb = FACTOR(b);

    if (T_KIND(fa) == TK_ICONST) {
        switch (opf) {
        case OPMUL: {                   // |factor of b|
            TUPLE* c = TupCopy(fb);
            if ((c->u.h.type & 0xf000) == 0x1000) {
                __int64 v = T_VAL(c);
                if (v < 0)
                    v = -v;
                T_VAL(c) = TupFixIval(v, c->u.h.type);
            }
            return c;
        }
        case OPSHL: case OPSHR:         // the smaller, preferring the non-constant term's
            if (T_KIND(a) == TK_ICONST)
                return TupCopy(fb);
            if (T_KIND(b) == TK_ICONST)
                return TupCopy(fa);
            return TupCopy(T_VAL(fa) < T_VAL(fb) ? fa : fb);
        case OPAND:
            return TupCopy(fa);
        case OPOR:
            return TupCopy(fb);
        default: __assume(0);
        }
    }
    return TupCopy(fa);
}

// 10b25fb0 regs: a eax, b stack, t stack. Can the constant factor of b be taken out of a (a and b being terms of
// the tree t that is factored with operation opf)?
int __fastcall FactIsConstFactor(TUPLE* a, TUPLE* b, TUPLE* t, unsigned long opf)
{
    __int64 va, vb;

    if (IS_SHIFT(opf)) {
        TUPLE* x = a;
        if (T_KIND(b) == TK_ICONST) {
            x = b;
            b = a;
            if (T_KIND(a) == TK_ICONST)
                return 0;
        }
        if (T_KIND(x) == TK_ICONST) {
            __int64 cnt = T_VAL(x);
            __int64 sh = T_VAL(T_NEXT(T_SRC(b)));
            __int64 r;
            int ok = sh >= 0 ? sh < 0x20 : 1;
            if (opf == OPSHL) {
                if (T_OP(t) == OPAND)
                    return 1;
                r = ok ? ((cnt >> (int)sh) << (int)sh) : 0;
                return r == cnt;
            } else {
                r = ok ? (cnt << (int)sh) : 0;
                r = TupFixIval(r, b->u.h.type);
                if ((b->u.h.type & 0xf000) == 0x1000)
                    r = r >> (int)sh;
                else {
                    if (T_OP(t) == OPAND)
                        return 1;
                    r = (__int64)((unsigned __int64)r >> (int)sh);
                }
                return r == cnt;
            }
        }
    }
    va = T_VAL(FACTOR(a));
    vb = T_VAL(FACTOR(b));
    switch (opf) {
    case OPMUL:
        if (T_KIND(b) == TK_ICONST)
            return 0;
        if (vb == 0 || vb == 1)
            return 0;
        if ((b->u.h.type >> 12) == 2)
            return (unsigned __int64)va % (unsigned __int64)vb == 0;
        return va % vb == 0;
    case OPSHL:
    case OPSHR:
        return 1;
    case OPAND:
        return (vb & va) == vb;
    case OPOR:
        return (vb | va) == va;
    default:
        ICE(0x25c);
    }
    return 0;
}

// 10b26280 regs: t ebx, opf eax, uskip stack. Merge terms of t whose constant factors divide each other.
int __fastcall FactConst(TUPLE* t, unsigned long opf, unsigned long uskip)
{
    TUPLE* l;
    int n = 0;

    Uopskip = uskip;
    Opfactor = opf;
    for (l = T_SRC(t); l; l = T_NEXT(l)) {
        TUPLE* x = l;
        if (T_OP(x) == uskip)
            x = T_SRC(x);
        if (T_KIND(x) == TK_ICONST) {
            n++;
        } else if (T_OP(x) == opf) {
            if (IS_SHIFT(opf)) {
                if (T_KIND(T_NEXT(T_SRC(x))) == TK_ICONST)
                    n++;
            } else {
                TUPLE* y;
                for (y = T_SRC(x); y; y = T_NEXT(y))
                    if (T_KIND(y) == TK_ICONST) { n++; break; }
            }
        }
        if (n >= 2) {
            TUPLE* cur;
            FactCanonSort(t);
            FactConstSort(t, opf, uskip);
            for (cur = T_SRC(t); cur; cur = T_NEXT(cur)) {
                TUPLE* o;
                TUPLE* f = FACTOR(cur);
                if (T_KIND(f) != TK_ICONST || (T_OP(t) == OPOR && opf == OPAND && f == cur))
                    break;
                for (o = T_NEXT(cur); o; o = T_NEXT(o)) {
                    TUPLE* g = FACTOR(o);
                    if (T_KIND(g) != TK_ICONST || (T_OP(t) == OPOR && opf == OPAND && g == o))
                        break;
                    if (FactIsConstFactor(cur, o, t, opf)) {
                        OptChanged = 1;
                        FactMergeFact(t, cur, o, opf, uskip);
                        return 1;
                    }
                }
            }
            return 0;
        }
    }
    return 0;
}

// 10b26440 regs: t stack. Count the uses of every term of the tree (FactHash).
void __fastcall FactUseCounts(TUPLE* t, unsigned long opf, unsigned long uskip)
{
    TUPLE* l;
    for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
        TUPLE* x = (T_OP(l) == uskip) ? T_SRC(l) : l;
        if (T_OP(x) == opf)
            FactUseCounts(x, OPILLEGAL, uskip);
        else
            FactHashAdd(x);
    }
}

// 10b26490 regs: t stack. Sort the operands of each node of the tree by use count (most used first).
void __fastcall FactVarSort(TUPLE* t, unsigned long opf, unsigned long uskip)
{
    TUPLE* l;
    for (l = T_SRC(t); l; l = T_NEXT(l)) {
        TUPLE* x = (T_OP(l) == uskip) ? T_SRC(l) : l;
        if (T_OP(x) == opf)
            FactVarSort(x, OPILLEGAL, uskip);
    }
    Uopskip = uskip;
    Opfactor = opf;
    switch (T_OP(t)) {
    case OPADD: case OPMUL: case OPAND: case OPOR: case OPXOR: case OPEQ: case OPNE:
        T_SRC(t) = (TUPLE*)MscMergeSort(T_SRC(t), (int (__fastcall*)(void*, void*))FactCmpUseCount);
    }
}

// 10b26520 regs: t stack. Sort the operands of each node of the tree by constant factor.
void __fastcall FactConstSort(TUPLE* t, unsigned long opf, unsigned long uskip)
{
    TUPLE* l;
    for (l = T_SRC(t); l; l = T_NEXT(l)) {
        TUPLE* x = (T_OP(l) == uskip) ? T_SRC(l) : l;
        if (T_OP(x) == opf)
            FactConstSort(x, OPILLEGAL, uskip);
    }
    switch (T_OP(t)) {
    case OPADD: case OPMUL: case OPAND: case OPOR: case OPXOR: case OPEQ: case OPNE:
        T_SRC(t) = (TUPLE*)MscMergeSort(T_SRC(t), (int (__fastcall*)(void*, void*))FactCmpConst);
    }
}

static FACTHASH* FactHashFind(TUPLE* t)
{
    FACTHASH* e = FactHash[((T_KEY(t) >> 8) ^ T_KEY(t)) & 0xf];
    while (TupCmpInstrs(t, e->term) != 0)
        e = e->next;
    return e;
}

// 10b265b0 regs: a ecx, b edx. Order the terms of a node by how often their factor is used.
int __fastcall FactCmpUseCount(TUPLE* a, TUPLE* b)
{
    FACTHASH *ea, *eb;
    int wa, wb;

    a = FACTOR(a);
    b = FACTOR(b);
    ea = FactHashFind(a);
    eb = FactHashFind(b);
    wa = (ea->count - 1) * ea->weight;
    wb = (eb->count - 1) * ea->weight;
    if (wa > wb)
        return -1;
    return wa != wb;
}

// 10b266a0 regs: a ecx, b edx. Order the terms of a node by the magnitude of their constant factor.
int __fastcall FactCmpConst(TUPLE* a, TUPLE* b)
{
    a = FACTOR(a);
    b = FACTOR(b);
    if (T_KIND(b) != TK_ICONST)
        return (T_KIND(a) != TK_ICONST) - 1;
    if (T_KIND(a) == TK_ICONST) {
        __int64 va, vb;
        va = T_VAL(a);
        if (va < 0)
            va = -va;
        vb = T_VAL(b);
        if (vb < 0)
            vb = -vb;
        if ((unsigned __int64)vb <= (unsigned __int64)va && ((unsigned __int64)va != (unsigned __int64)vb || (u32)vb < (u32)va))
            return -1;
        if (va == vb)
            return 0;
    }
    return 1;
}

// 10b26790 regs: none
__declspec(noinline) void __fastcall FactHashInit(void)
{
    int i;
    for (i = 0; i < 16; i++)
        FactHash[i] = 0;
}

// 10b267f0 regs: t ebx. Count one more use of the term.
void __fastcall FactHashAdd(TUPLE* t)
{
    unsigned h = ((T_KEY(t) >> 8) ^ T_KEY(t)) & 0xf;
    FACTHASH* e = FactHash[h];
    while (1) {
        if (e == 0) {
            e = (FACTHASH*)getmem(7, 0x10);
            e->count = 1;
            e->weight = *((u8*)t + 0x12) + 1;
            e->term = t;
            e->next = FactHash[h];
            FactHash[h] = e;
            return;
        }
        if (TupCmpInstrs(t, e->term) == 0)
            break;
        e = e->next;
    }
    e->count++;
}

// 10b26860 regs: t ecx. Give every operand of the tree its sort key (the key of the defining expression of a
// register / the complexity of a leaf or subtree), then sort the operands of commutative nodes.
void __fastcall FactCanonSort(TUPLE* t)
{
    TUPLE* l;

    if ((1 << T_KIND(t)) & TK_LEAF_MASK)
        return;
    for (l = T_SRC(t); l; l = T_NEXT(l)) {
        unsigned m = 1u << T_KIND(l);
        TUPLE* def;
        TUPLE* base;
        TUPLE* index;
        if ((m & 6) && (def = l->u.reg.sym->def) != 0) {
            if (T_MARK(def) == 2)
                T_KEY(l) = T_KEY(def);
            else
                T_KEY(l) = 0;
        } else if ((m & 0x60)
                   && (((base = l->u.mem.base) != 0 && ((1u << T_KIND(base)) & 6)
                        && base->u.reg.sym->def != 0)
                       || ((index = l->u.mem.index) != 0 && ((1u << T_KIND(index)) & 6)
                           && index->u.reg.sym->def != 0))) {
            T_KEY(l) = 0;
            base = l->u.mem.base;
            if (base && ((1u << T_KIND(base)) & 6) && base->u.reg.sym->def)
                T_KEY(l) = T_KEY(base->u.reg.sym->def);
            index = l->u.mem.index;
            if (index && ((1u << T_KIND(index)) & 6) && index->u.reg.sym->def)
                T_KEY(l) |= T_KEY(index->u.reg.sym->def);
        } else if (!((1 << T_KIND(l)) & TK_LEAF_MASK)) {
            FactCanonSort(l);
        } else {
            T_KEY(l) = OptNodeComplexity(l);
        }
    }
    for (l = T_DST(t); l; l = T_NEXT(l)) {
        TUPLE* base;
        if (((1u << T_KIND(l)) & 0x60) && (base = l->u.mem.base) != 0
            && ((1u << T_KIND(base)) & 6) && base->u.reg.sym->def != 0)
            T_KEY(l) = T_KEY(base->u.reg.sym->def);
    }
    switch (T_OP(t)) {
    case OPADD: case OPMUL: case OPAND: case OPOR: case OPXOR: case OPEQ: case OPNE:
        T_SRC(t) = (TUPLE*)MscMergeSort(T_SRC(t), (int (__fastcall*)(void*, void*))OptCmpHashVal);
    }
    T_KEY(t) = OptNodeComplexity(t);
}
