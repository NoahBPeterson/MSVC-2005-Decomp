// c2.dll half.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\half.obj): byte-half optimisation. Finds 16-bit
// operations whose operands are "halves" (the low or high byte of a 16-bit value, reached through `x & 0xff`,
// `x >> 8`, `x & 0xff00` or a byte-sized register of the same SYM) and rewrites them as byte operations
// (HalfTuple, HalfGen, LoadByteToByte). Functions in original address order; bodies checked against the
// original's disassembly (each has its entry register convention in the comment).
#include "c2.h"

/* ---- il.h: tuple access shorthands ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TYP(t)      ((t)->u.h.type)
#define TSIZE(t)    (TYP(t) & 0xfff)
#define TCLASS(t)   (TYP(t) & 0xf000)           // 0x1000 signed, 0x2000 unsigned, 0x5000 float
#define LEAF_SYM(l) ((l)->u.reg.sym)
#define IS_SYMLEAF(l) ((1 << K(l)) & TK_SYMREF_MASK)    // TK_REG or TK_SYM
#define LEAF_DEF(l) (LEAF_SYM(l)->def)          // single defining tuple of a symbol leaf
#define ICONST(t)   ((t)->u.icon.value)
/* IsHalf / IsHalfShr result: bits 8..15 (signed) say which byte is the half: 0 none, 1 the high byte, -1 the low
 * byte / mask form; bits 0..7 are a flag (1 = the half is the byte-size form) */
#define HALF_WHICH(r) ((int)(signed char)((unsigned)(r) >> 8))

// 10c3aa80 (84 bytes)  regs: f in ebx.  Walks every block backwards, every tuple backwards.
void __fastcall Half(FUNC* f)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* end;
    for (b = (BLOCK*)f->fg->g.last; b; b = (BLOCK*)b->n.prev) {
        end = b->end;
        for (t = end->u.ins.prev; t != b->first; t = t->u.ins.prev) {
            if (t->u.ins.line != 0) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + (int)t->u.ins.line;
            }
            HalfTuple(t);
        }
    }
}

// 10c3aae0 (982 bytes)  regs: t on the stack.  Per instruction: for every small-typed source that is a
// pseudo-register with a definition of a recognised shape (add/or of two halves, shl/shr by 8, and with a mask,
// 16-bit compare of halves), rewrite the definition with byte operations.
void __fastcall HalfTuple(TUPLE* t)
{
    TUPLE* s;
    TUPLE* next;
    if (!(t->u.h.iflags & 1) || ((1 << K(t)) & 0x4000) || TCLASS(t) == 0x5000
        || (K(t) != TK_BRANCH && TSIZE(t) > 4))
        return;
    for (s = SRC(t); s && TSIZE(s) <= 4; s = next) {
        TUPLE* def;
        TUPLE* a;
        TUPLE* b;
        next = NEXT(s);
        if (K(s) != TK_REG || LEAF_SYM(s)->kind != SK_TMP || !(def = LEAF_DEF(s)))
            continue;
        a = SRC(def);
        switch (OPC(def)) {
        case OPADD:     // 0x2a5
        case OPOR:      // 0x2ab
            b = NEXT(a);
            if (IS_SYMLEAF(a) && LEAF_DEF(a) && IS_SYMLEAF(b) && LEAF_DEF(b)) {
                unsigned ha = IsHalf(0, a, 0);
                unsigned hb;
                TUPLE* p;
                TUPLE* q;
                if (HALF_WHICH(ha) == 0 || HALF_WHICH(hb = IsHalf(0, b, 0)) != -HALF_WHICH(ha))
                    break;
                p = LEAF_DEF(a);
                for (q = LEAF_DEF(b); q != p; q = NEXT(q))
                    if (q == def)
                        break;
                if (q == def) {
                    p = a;
                    a = b;
                    b = p;
                    hb = ha;
                    ha = IsHalf(0, b, 0);
                }
                p = HalfGen(a, 0, TYP(def), 1, hb);
                p = HalfGen(b, p, TYP(def), 1, ha);
                TupRemove(def);
                SzoReplace(t, s, p, TupReplaceSrc);
            }
            break;
        case OPSHL:     // 0x2a9
        case OPSHR:     // 0x2b0
        {
            unsigned h = IsHalf(0, s, 1);
            if (OPC(def) == OPSHL) {
                TUPLE* use = 0;
                TupFindUseSym(t, LEAF_SYM(DST(def)), &use);
                if (use && TSIZE(use) == 1)
                    break;
            }
            if ((h & 0xff00) != 0)
                goto gen;
        }
        break;
        case OPAND:     // 0x2aa
        {
            int w = HALF_WHICH(IsHalf(1, s, 0));
            b = NEXT(a);
            if (w != 0 && IS_SYMLEAF(b) && LEAF_DEF(b)) {
                if (w != 1 || OPC(LEAF_DEF(a)) != OPSHL || !is_const(SRC(LEAF_DEF(a)), 8)) {
                    int n;
                    TUPLE* shr;
                    if ((IsHalfAndShr(s, &n, &shr) & 0xff00) == 0)
                        break;
                }
            gen:
                TupReplace(s, HalfGen(s, 0, TYP(def), 1, 0));
            }
        }
        break;
        case OPCMP:     // 0x2b6
            b = NEXT(a);
            if (IS_SYMLEAF(a) && LEAF_DEF(a) && IS_SYMLEAF(b) && LEAF_DEF(b) && TSIZE(def) > 8) {
                unsigned ha = IsHalf(0, a, 0);
                unsigned hb = IsHalf(0, b, 0);
                if ((ha & 0xff00) && (hb & 0xff00)) {
                    TUPLE* r1 = HalfGen(a, 0, 0x1001, 0, ha);
                    TUPLE* r2 = HalfGen(b, 0, 0x1001, 0, hb);
                    TupReplaceSrc(def, SRC(def), r1);
                    TupReplaceSrc(def, SRC(def), r2);
                    TYP(def) = 0x2001;
                }
            }
        }
    }
}

// 10c3aec0 (544 bytes)  regs: leaf in eax, skipFlags in edx, noSrcRetry on the stack.  Classify a leaf: is it a
// byte-sized "half" of a wider value?  Returns bits 8..15 = which half (HALF_WHICH), bits 0..7 flag.
unsigned __fastcall IsHalf(int skipFlags, TUPLE* leaf, int noSrcRetry)
{
    unsigned r = noSrcRetry & 0xffff0000;
    TUPLE* l;
    TUPLE* def;
    int nb;
    TUPLE* shr;
    TUPLE* lo;
    if (!IS_SYMLEAF(leaf) || !LEAF_DEF(leaf))
        return r;
    l = SkipLenCvt(leaf, skipFlags);
    if (noSrcRetry == 0) {
        if ((lo = HalfSrcIsLoByte(l)) != 0) {
            r |= 0xff00;
            if (IsHalfAndShr(l, &nb, &shr) != 0)
                return r;
            if (TSIZE(l) != 1)
                return r;
            return r | 1;
        }
    }
    if (!IS_SYMLEAF(l) || !(def = LEAF_DEF(l)))
        return r;
    if ((unsigned)(OPC(def) - 0x275) > 0x3b)
        return r;
    switch (OPC(def)) {
    case OPICONST:  // 0x275
        if ((unsigned char)def->u.icon.value == 0)
            goto hi;
        if ((def->u.icon.value & 0xff00) != 0)
            return r;
        break;
    case OPSHL:     // 0x2a9
        if (!is_const(SRC(def), 8))
            return r;
        if (TSIZE(def) == 2)
            goto hi;
        if (TSIZE(def) != 4)
            return r;
        if (!IS_SYMLEAF(SRC(def)) || !LEAF_DEF(SRC(def)))
            return r;
        l = SkipLenCvt(SRC(def), 0);
        if (HalfSrcIsLoByte(l) == 0)
            return r;
        goto hi;
    case OPAND:     // 0x2aa
        if (K(SRC(def)) != TK_ICONST)
            return r;
        if (TupCmpIval(SRC(def), 0xff)) {
            if (TupCmpIval(SRC(def), 0xff00))
                return r;
            goto hi;
        }
        break;
    case OPSHR:     // 0x2b0
        return IsHalfShr(def, &nb, &shr);
    default:
        return r;
    }
    r |= 0xff00;
    return r;
hi:
    r = (r & 0xffff01ff) | 0x100;
    return r;
}

// 10c3b0e0 (322 bytes)  regs: t in eax.  t is a shift right of a register by a constant multiple of 8: report how
// many bytes are shifted out (*nbytes) and the shift tuple (*shr); bits 8..15 of the result say which half is left.
unsigned __fastcall IsHalfShr(TUPLE* t, int* nbytes, TUPLE** shr)
{
    TUPLE* s = SRC(t);
    TUPLE* a = NEXT(s);
    unsigned r = 0;
    unsigned sh;
    if (K(a) != TK_ICONST
        || (K(s) == TK_SYM && (LEAF_SYM(s)->fl7 & 4) && ICONST(a) != 8))
        return r;
    sh = (unsigned)ICONST(a);
    if ((sh & 7) != 0)
        return r;
    if (sh == 8 && TSIZE(t) == 2 && TCLASS(t) == 0x2000) {
        *shr = t;
        *nbytes = 1;
        return r | 0xff00;
    }
    if (TSIZE(t) != 4)
        return r;
    if (!IS_SYMLEAF(s) || !LEAF_DEF(s))
        return r;
    {
        TUPLE* d = LEAF_DEF(s);
        unsigned mask;
        unsigned m;
        int w = 0;
        int n;
        if (OPC(d) != OPAND || K(SRC(d)) != TK_ICONST)
            return r;
        mask = (unsigned)ICONST(SRC(d));
        m = mask >> (sh & 0x1f);
        if (m == 0xff)
            w = -1;
        else if (m == 0xff00)
            w = 1;
        *shr = d;
        n = ((w + 1) >> 1) + (int)(sh >> 3);
        *nbytes = n;
        if ((n > 1 && K(SRC(d)) == TK_REG) || (TCLASS(t) != 0x2000 && (int)mask < 0))
            w = 0;
        r ^= (unsigned)(w & 0xff) << 8;
        return r;
    }
}

// 10c3b230 (383 bytes)  regs: leaf in eax.  leaf = (x >> n) & 0xff / 0xff00 pattern: returns -1 / 0 / 1 and fills
// *nbytes with the byte offset and *shr with the shift tuple.
int __fastcall IsHalfAndShr(TUPLE* leaf, int* nbytes, TUPLE** shr)
{
    TUPLE* def;
    TUPLE* lo;
    int mask;
    int w;
    TUPLE* d2;
    if (!IS_SYMLEAF(leaf) || !(def = LEAF_DEF(leaf)))
        return 0;
    if ((lo = HalfSrcIsLoByte(leaf)) != 0) {
        if (IS_SYMLEAF(lo) && LEAF_DEF(lo) && OPC(LEAF_DEF(lo)) == OPSHR
            && (IsHalfShr(lo, nbytes, shr) & 0xff00) == 0xff00)
            return -1;
        mask = 0xff;
    } else {
        TUPLE* a;
        if (OPC(def) != OPAND || TSIZE(def) != 4)
            return 0;
        a = SRC(def);
        if (K(a) != TK_ICONST)
            return 0;
        mask = (int)ICONST(a);
        if (mask != 0xff) {
            if (mask != 0xff00)
                return 0;
            w = 1;
            goto have_mask;
        }
        lo = a;
    }
    w = -1;
have_mask:
    if (IS_SYMLEAF(lo) && (d2 = LEAF_DEF(lo)) && OPC(d2) == OPSHR) {
        TUPLE* s = SRC(d2);
        TUPLE* a = NEXT(s);
        unsigned sh;
        sh = (unsigned)ICONST(a);
        if (K(a) != TK_ICONST)
            return 0;
        if (!IS_SYMLEAF(s) && K(s) != TK_INDIR)
            return 0;
        if (K(s) == TK_SYM && (LEAF_SYM(s)->fl7 & 4) && sh != 8)
            return 0;
        if ((sh & 7) != 0 || (mask << (sh & 0x1f)) == 0)
            return 0;
        {
            int n = (int)(sh >> 3) + ((w + 1) >> 1);
            *nbytes = n;
            *shr = d2;
            if (n > 1 && K(s) == TK_REG)
                w = 0;
            return w;
        }
    }
    return 0;
}

// 10c3b3b0 (216 bytes)  regs: leaf in eax, flags on the stack.  Look through length-extending converts
// (OPCONVERT, 0x291) of a symbol leaf's single definition: flags bit0 = also through signed types, bit1 = remove
// the convert.
TUPLE* __fastcall SkipLenCvt(TUPLE* leaf, int flags)
{
    if (IS_SYMLEAF(leaf) && LEAF_DEF(leaf)) {
        TUPLE* d;
        TUPLE* src;
        TY st;
        for (;;) {
            d = LEAF_DEF(leaf);
            if (!d || OPC(d) != 0x291)
                break;
            src = SRC(d);
            st = TYP(src);
            if (TSIZE(d) <= TSIZE(src))
                return leaf;
            if (!(flags & 1) && (st & 0xf000) != 0x2000)
                return leaf;
            if (!((1 << (st >> 12)) & 0x1e))
                return leaf;
            if (flags & 2) {
                src = TupCopy(src);
                {
                    TUPLE* dl = LEAF_DEF(leaf);
                    dl->u.ins.prev->u.h.next = NEXT(dl);
                    NEXT(dl)->u.ins.prev = dl->u.ins.prev;
                    TupFree(dl);
                }
            }
            leaf = src;
            if (!IS_SYMLEAF(src))
                return src;
        }
    }
    return leaf;
}

// 10c3b490 (682 bytes)  regs: leaf in eax (stack: dst, ty, keep, code).  Emit the byte operations that produce one
// half of `leaf` (via LoadByteToByte), picking the shape from the leaf's definition: constant and of a shl, shl,
// shr, and-mask or a lo byte.  Returns the new register leaf.
TUPLE* __fastcall HalfGen(TUPLE* leaf, TUPLE* dst, TY ty, int keep, int code)
{
    TUPLE* l;
    TUPLE* def;
    TUPLE* a;
    TUPLE* b;
    TUPLE* in;
    TUPLE* shrOut;
    int n;
    TUPLE* ret;
    l = SkipLenCvt(leaf, 1);
    if (!IS_SYMLEAF(l) || !LEAF_DEF(l) || (code != 0 && l != leaf))
        return LoadByteToByte(leaf, dst, ty, LEAF_DEF(leaf), 0, keep & 1);
    l = SkipLenCvt(LEAF_DEF(l), 3);
    in = l;
    def = LEAF_DEF(l);
    a = SRC(def);
    b = NEXT(a);
    shrOut = def;
    if (OPC(def) == OPAND && K(b) == TK_ICONST && ICONST(b) == TupFixIval(0xff00, TYP(b))
        && IS_SYMLEAF(a) && LEAF_DEF(a) && OPC(LEAF_DEF(a)) == OPSHL) {
        if (is_const(SRC(LEAF_DEF(a)), 0)) {
            n = 1;
            in = LEAF_DEF(a);
            ret = LoadByteToByte(leaf, dst, ty, in, n, keep & 1);
            goto done;
        }
        a = SRC(def);
        b = NEXT(a);
    }
    if (OPC(def) == OPSHL) {
        n = 0;
        if (is_const(a, 8)) {
            if (TSIZE(def) != 2) {
                l = SkipLenCvt(a, 0);
                if (HalfSrcIsLoByte(l) == 0) {
                    ret = dst;
                    goto done;
                }
                in = LEAF_DEF(a);
                n = 1;
                ret = LoadByteToByte(leaf, dst, ty, in, n, keep & 1);
                goto done;
            }
        } else if (TSIZE(def) != 2) {
            goto other;
        }
        n = 1;
        in = shrOut;
        ret = LoadByteToByte(leaf, dst, ty, in, n, keep & 1);
        goto done;
    }
other:
    n = IsHalfAndShr(l, &keep, &shrOut);
    if (n == 0) {
        if (HalfSrcIsLoByte(l) == 0) {
            if (OPC(def) != OPSHR) {
                if (OPC(def) != OPAND) {
                    ret = dst;
                    goto done;
                }
                ret = LoadByteToByte(leaf, dst, ty, def, 1, keep & 1);
                goto done;
            }
        } else if (OPC(def) != OPSHR) {
            ret = LoadByteToByte(leaf, dst, ty, def, 0, keep & 1);
            goto done;
        }
        n = HALF_WHICH(IsHalfShr(def, &keep, &shrOut));
        n = (n + 1) >> 1;
        in = shrOut;
        ret = LoadByteToByte(leaf, dst, ty, in, n, keep & 1);
        goto done;
    }
    n = (n + 1) >> 1;
    in = shrOut;
    ret = LoadByteToByte(leaf, dst, ty, in, n, keep & 1);
done:
    if (in != def)
        TupRemove(def);
    return ret;
}

// 10c3b740 (547 bytes)  regs: leaf in eax (stack: dst, ty, instr, n, keep).  Build `tmp = unary(byte of leaf)`:
// either replace `instr` by a byte move of the half (keep == 0) or splice a new byte-typed register and its
// assignment in front of `instr`.  Returns the new register leaf.
TUPLE* __fastcall LoadByteToByte(TUPLE* leaf, TUPLE* dst, TY ty, TUPLE* instr, int n, int keep)
{
    TUPLE* l;
    TUPLE* r;
    TUPLE* u;
    TUPLE* nl;
    TUPLE* mv;
    TUPLE* bind;
    SYM* s;
    TY sz;
    sz = ty & 0xfff;
    if (sz == 1)
        keep = 0;
    l = SkipLenCvt(SRC(instr), 3);
    if (keep == 0) {
        r = byteopr(l, n, 0);
        instr->u.ins.prev->u.h.next = instr->u.h.next;
        instr->u.h.next->u.ins.prev = instr->u.ins.prev;
        TupFree(instr);
        return r;
    }
    if (dst == 0) {
        s = SymMakeTmpReg(ty);
        dst = TupAlloc(TK_REG);
        dst->u.reg.sym = s;
        dst->u.reg.reg = s;
        OPC(dst) = OPREG;
        TYP(dst) = ty;
        if (sz > 1) {
            if (n == 0) {
                u = TupMakeUnary(OPCONVERT, ty, dst, byteopr(l, n, 0), 0, 0);
                if (s->base->def == 0)
                    s->def = u;
                else
                    SymSetSyDef(s, u);
                TYP(SRC(u)) = 0x2001;
                TupReplace(instr, dst);
                return dst;
            }
            bind = SzoMakeRetypeLeaf(TupMakeIntConst(0x1004, 0), 0x1004, 0);
            mv = TupMakeUnary(OPASSIGN, 0x1004, bind, 0, 0, 0);
            s = LEAF_SYM(DST(mv));
            if (s->base->def == 0)
                s->def = mv;
            else
                SymSetSyDef(s, mv);
            s = dst->u.reg.sym;
        }
    }
    r = byteopr(dst, n, 1);
    u = TupMakeUnary(OPASSIGN, 0x1001, r, byteopr(l, n, 0), 0, 0);
    if (LEAF_SYM(dst)->def)
        TupAppendSrc(u, LEAF_SYM(dst)->def);
    s = LEAF_SYM(r)->base;
    LEAF_SYM(r)->def = u;
    s->def = u;
    u->u.ins.prev = instr->u.ins.prev;
    instr->u.ins.prev = u;
    u->u.h.next = instr;
    u->u.ins.prev->u.h.next = u;
    instr->u.ins.prev->u.h.next = instr->u.h.next;
    instr->u.h.next->u.ins.prev = instr->u.ins.prev;
    TupFree(instr);
    nl = TupAlloc(TK_REG);
    nl->u.reg.sym = SymMakeEquiv(s, ty, sz, 0);
    nl->u.reg.reg = dst->u.reg.reg;
    OPC(nl) = OPREG;
    TYP(nl) = ty;
    return nl;
}

// 10c3b970 (174 bytes)  regs: off in eax, leaf in ecx (stack: mk).  A byte-typed copy of `leaf` at byte offset
// `off`: a register (new temp when mk and the SYM has a def) or a memory/symbol reference displaced by `off`.
TUPLE* __fastcall byteopr(TUPLE* leaf, int off, int mk);

TUPLE* __fastcall byteopr(TUPLE* leaf, int off, int mk)
{
    TUPLE* r;
    SYM* s;
    SYM* m;
    switch (K(leaf)) {
    case TK_REG:
        if (mk == 0 || LEAF_SYM(leaf)->def == 0)
            s = LEAF_SYM(leaf);
        else
            s = SymMakeTmpReg(0x1004);
        s = SymMakeEquiv(s, 0x1001, 1, off);
        m = leaf->u.reg.reg;
        r = TupAlloc(TK_REG);
        r->u.reg.reg = m;
        OPC(r) = OPREG;
        r->u.reg.sym = s;
        TYP(r) = 0x1001;
        return r;
    case TK_SYM:
        s = SymMakeEquiv(LEAF_SYM(leaf), 0x1001, 1, off);
        r = TupAlloc(TK_SYM);
        OPC(r) = OPC(leaf);
        r->u.sym.u.sym = s;
        TYP(r) = 0x1001;
        return r;
    default:
        r = TupCopy(leaf);
        r->u.mem.disp += off;
        TYP(r) = 0x1001;
        return r;
    }
}

// 10c3ba20 (32 bytes)  regs: leaf in esi, v in eax.  leaf is the integer constant `v`.
int __fastcall is_const(TUPLE* leaf, int v)
{
    return K(leaf) == TK_ICONST && (int)leaf->u.icon.value == (int)TupFixIval(v, leaf->u.h.type);
}

// 10c3ba40 (120 bytes)  regs: leaf in edi.  If leaf is a register (or the result of `x & 0xff`) whose value is just
// the low byte of its source, return the leaf that holds it; else 0.
TUPLE* __fastcall HalfSrcIsLoByte(TUPLE* leaf)
{
    unsigned char k;
    TUPLE* a;
    k = K(leaf);
    if (k == TK_REG && LEAF_SYM(leaf)->kind == SK_TMP && LEAF_DEF(leaf)
        && OPC(LEAF_DEF(leaf)) == OPAND) {
        a = SRC(LEAF_DEF(leaf));
        if (is_const(NEXT(a), 0xff))
            return a;
    }
    if (TSIZE(leaf) <= 1 && k > 0) {
        if (k > 2) {
            if (k == 6)
                return leaf;
        } else
            return LEAF_SYM(leaf)->offset != 0 ? 0 : leaf;     // register / local at offset 0
    }
    return 0;
}
