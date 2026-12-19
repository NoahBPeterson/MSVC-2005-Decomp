// c2.dll sizemd.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\sizemd.obj, source P2\sizemd.c): the x86 machine
// dependent half of operand size optimisation. Fixes partial register stalls (FindPartialStall*: an instruction
// that writes a byte/word register and is followed by a read of the full register gets an xor/movzx in front),
// folds 64-bit multiplies of two zero/sign-extended 32-bit values, judges whether shrinking an instruction to
// 8/16 bits is worth it (SmdResizeWorthIt), shortens logical immediates (SmdShortenLogicalCandidate) and
// narrows byte-range switches. First draft from the Ghidra decompile; functions in original address order.
// regs: eax = the "obvious" first argument for most of these; see the per-function comments.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"sizemd.c"
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

/* ---- il.h: tuple access shorthands (same as sizeopt.c) ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TYP(t)      ((t)->u.h.type)
#define TSIZE(t)    (TYP(t) & 0xfff)
#define TCLASS(t)   (TYP(t) & 0xf000)
#define LEAF_SYM(l) ((l)->u.reg.sym)
#define LEAF_REG(l) ((l)->u.reg.reg)            // TK_REG: physical register SYM (&RegSym[n]) after allocation
#define IS_SYMLEAF(l) (((1u << K(l)) & 6) != 0)             // the original tests (1 << kind) & 6
#define HAS_DEF(l)  (IS_SYMLEAF(l) && LEAF_SYM(l)->def != 0)
#define ICLASS_INT(ty) ((1 << ((ty) >> 12)) & 0x1e)         // type classes 1..4: integer
#define SYM_HIGARB(s)  (*(u8*)((char*)(s) + 0x35))          // high bits nobody reads (sizeopt.obj)
#define SET_LINE(t) do { if ((t)->u.ins.line) { LineOffset = (t)->u.ins.line; LineNumber = Function->baseLine + LineOffset; } } while (0)

/* ---- c2.h: globals and register symbols ---- */
#define FLAGS_SYM (&RegSym[117])                // 0x10d0cb50 the condition-code pseudo register, type 0x9000
#define OP_XOR_X86 0x34                         // x86 xor / sub opcode pair 0x34 / 0x32 (InstrFixesPartialStall)

/* ---- switch case node (sizeopt.c has the same layout; to move to il.h) ---- */

/* ---- other modules' functions called here ---- */

/* ---- sizemd.obj (c2sigs sizemd order) ---- */

// 10c62ae0 (98 bytes)  regs: t eax.  Walk backwards from t: does an earlier instruction write the flags that a
// temp depends on?  1 = the first flags writer found defines a single-def temp, 0 = flags are read first or the
// register was clobbered.
int __fastcall InstrInterferesCondCode(TUPLE* t)
{
    for (; t; t = PREV(t)) {
        TUPLE* d;
        if (!(t->u.h.iflags & 1))
            continue;
        if (TupFindSrcRegInterf(t, FLAGS_SYM))
            return 0;
        d = TupFindDstRegInterf(t, FLAGS_SYM);
        if (d && K(d) == TK_REG) {
            if (LEAF_SYM(d)->kind == 3 && LEAF_SYM(d)->def)
                return 1;
            if (LEAF_REG(d) == FLAGS_SYM)
                return 0;
        }
    }
    return 0;
}

// 10c62b50 (352 bytes)  regs: t stack.  t = a * b where both operands are 32-bit values widened to 64 bits with
// the same signedness: multiply the 32-bit values directly (one-operand mul/imul, 64-bit result).
void __fastcall SmdDoI64MulPeep(TUPLE* t)
{
    TUPLE *d1, *d2;
    unsigned short t1, t2;
    int sgn;
    if (!IS_SYMLEAF(SRC(t)) || !LEAF_SYM(SRC(t))->def)
        return;
    if (!IS_SYMLEAF(NEXT(SRC(t))) || !LEAF_SYM(NEXT(SRC(t)))->def)
        return;
    d1 = LEAF_SYM(SRC(t))->def;
    d2 = LEAF_SYM(NEXT(SRC(t)))->def;
    if (OPC(d1) == 0x291 && TSIZE(d1) == 8) {
        t1 = TYP(SRC(d1));
        if (ICLASS_INT(t1) && (t1 & 0xfff) == 4 && OPC(d2) == 0x291 && TSIZE(d2) == 8) {
            t2 = TYP(SRC(d2));
            if (ICLASS_INT(t2) && (t2 & 0xfff) == 4) {
                sgn = TCLASS(t) == 0x1000;
                if (sgn == (((t1 & 0xf000) == 0x1000)) && sgn == (((t2 & 0xf000) == 0x1000))) {
                    TupReplaceSrc(t, SRC(t), SRC(d1));
                    TupReplaceSrc(t, NEXT(SRC(t)), SRC(d2));
                    TupRemove(d1);
                    TupRemove(d2);
                }
            }
        }
    }
}

// 10c62cb0 (209 bytes)  regs: s eax, t stack.  Does t, by writing a register that covers s, break the partial
// stall on s (mov r,0 / mov r,tmp-of-0 / xor r,r / sub r,r / OP 0x1ce)?
int __fastcall InstrFixesPartialStall(TUPLE* t, SYM* s)
{
    TUPLE* d = DST(t);
    SYM* r;
    if (d && K(d) == TK_REG) {
        r = LEAF_REG(d);
        if (r->base == s->base && r->offset <= s->offset && s->offset + s->size <= r->offset + r->size) {
            unsigned op = OPC(t);
            if (op == 1) {
                TUPLE* a = SRC(t);
                if (K(a) == TK_ICONST && (int)a->u.icon.value == 0)
                    return 1;
                if (K(d) == TK_REG && K(a) == TK_REG && LEAF_SYM(a)->kind == SK_COMPLEX) {
                    TUPLE* c = LEAF_SYM(a)->u28.leaf;
                    if (K(c) == TK_ICONST && c->u.icon.value == 0
                        && LEAF_REG(d)->key != LEAF_REG(a)->key)
                        return 1;
                }
            } else if (op == 0x34 || op == 0x32) {
                TUPLE* a = SRC(t);
                if (K(a) == TK_REG && K(NEXT(a)) == TK_REG && LEAF_REG(a)->key == LEAF_REG(NEXT(a))->key)
                    return 1;
            } else if (op == 0x1ce) {
                return 1;
            }
        }
    }
    return 0;
}

// 10c62d90 (648 bytes)  t is an instruction defining a temp that is read as a wider register: if it writes only part of
// the register s and nothing in between repairs the stall, widen the write (movzx/movsx or a wide mov) or insert
// `xor reg, reg` in front, then look at its own sources.
NOINL
void __fastcall FindPartialStallInExpr(TUPLE* t, SYM* s)
{
    TUPLE* d2 = DST(t);
    TUPLE* nx;
    TUPLE* r;
    TUPLE* prevInstr;
    if (d2 && NEXT(d2)) {
        nx = NEXT(d2);
        if (K(nx) == TK_REG && LEAF_SYM(nx)->kind == 3 && LEAF_SYM(nx)->def && TYP(nx) != 0x9000)
            return;
    }
    if (s) {
        r = TupFindSrcRegInterf(t, s->base);
        for (prevInstr = PREV(t); prevInstr; prevInstr = PREV(prevInstr))
            if (prevInstr->u.h.iflags & 1)
                break;
        if ((r || (OPC(t) == 1 && ((TYP(t) ^ s->ty) & 0xfff) == 0))
            && (!prevInstr || !InstrInterferesCondCode(prevInstr))
            && !InstrFixesPartialStall(t, s)
            && (!prevInstr || !InstrFixesPartialStall(prevInstr, s))
            && TupFindDstRegInterf(t, s)) {
            if (OPC(t) == 1 && (!r || SRC(t) == r || (r->u.leaf.lflags & 0x20)) && TSIZE(t) < 4) {
                TUPLE* src = SRC(t);
                unsigned k = K(src);
                if (k != TK_REG || (K(DST(t)) == TK_REG && src->u.reg.reg != DST(t)->u.reg.reg)) {
                    int wide = 0;
                    TUPLE* d;
                    SYM* b;
                    unsigned short ty;
                    if (k != TK_ICONST && k != TK_8 && k != TK_CODEADDR && (k != TK_DATAADDR || OPC(src) == 0x27a)
                        && (k != TK_EA || (OPC(src) != 0x280 && OPC(src) != 0x281)))
                        OPC(t) = (TSIZE(src) != 1) + 0xc2;          // movzx (0xc3) / movsx (0xc2)
                    d = DST(t);
                    b = LEAF_SYM(d)->base;
                    if (b->base->ssr && b->size < LEAF_SYM(d)->offset + 4)
                        wide = 1;
                    ty = (TYP(t) & 0xf004) | 4;
                    TYP(t) = ty;
                    if (wide && d->u.reg.reg && d->u.reg.reg->kind == SK_REG) {
                        SYM* e;
                        for (e = d->u.reg.reg->base; e->size != 0x20 || e->offset != 0; e = e->equivNext)
                            ;
                        d->u.reg.reg = e;
                        TYP(d) = TYP(t);
                        FindPartialStallInSrcs(t, 0);
                        return;
                    }
                    SzoRetypeLeaf(d, ty, 0);
                    FindPartialStallInSrcs(t, s);
                    return;
                }
            } else if (!r && OPC(t) == 1) {
                // break the stall: xor reg, reg in front of t
                int key = s->base->key;
                TY rty = RegSym[key].ty;
                TUPLE* x = TupMakePhysReg(key, rty);
                TUPLE* y = TupMakePhysReg(key, rty);
                TUPLE* z = TupMakePhysReg(key, rty);
                TUPLE* n = TupMakeBinary(OP_XOR_X86, rty, x, y, z, TupInsertBefore, t);
                CCSetUse(n);
            }
        }
    }
    FindPartialStallInSrcs(t, s);
}
INL

// 10c63020 (204 bytes)  regs: t eax.  Look for stalls through every register source of t that is a single-def temp
// (its defining expression), and plain physical register sources / the destination of OPCOPY-like 0x1cc.
void __fastcall FindPartialStallInSrcs(TUPLE* t, SYM* s)
{
    TUPLE* u = SRC(t);
    while (u) {
        TUPLE* next = NEXT(u);
        TUPLE* def;
        if (!IS_SYMLEAF(u) || !(def = LEAF_SYM(u)->def)) {
            if (!(t->u.h.iflags & 2) && K(u) == TK_REG)
                FindPartialStallInRegSrc(t, u, s);
        } else {
            int sz = TSIZE(u);
            if (TSIZE(DST(def)) < sz && sz == 4) {
                TUPLE* ds = TupFindDstSym(def, 0);
                FindPartialStallInExpr(def, ds->u.reg.reg);
            } else {
                FindPartialStallInExpr(def, s);
            }
        }
        u = next;
    }
    if (OPC(t) == 0x1cc) {
        TUPLE* d = DST(t);
        if (K(d) == TK_REG || (IS_SYMLEAF(d) && LEAF_SYM(d)->kind == 3 && LEAF_SYM(d)->def == 0))
            FindPartialStallInRegSrc(t, d, s);
    }
}

// 10c630f0 (249 bytes)  regs: leaf eax, t edi.  leaf is a physical-register read in t: find its definition in the
// extended block; unless more than 9 instructions or a call separate them, continue the stall search there.
void __fastcall FindPartialStallInRegSrc(TUPLE* t, TUPLE* leaf, SYM* s)
{
    int ty = TYP(leaf);
    if ((ty & 0xf000) != 0x5000) {
        SYM* reg = LEAF_REG(leaf);
        TUPLE* dl;
        TUPLE* def = TupFindRegDefExtendedBB(t, reg, &dl);
        if (def && K(dl) == TK_REG
            && (!NEXT(DST(def)) || K(NEXT(DST(def))) != TK_REG || LEAF_SYM(NEXT(DST(def)))->kind != 3
                || LEAF_SYM(NEXT(DST(def)))->def == 0)) {
            TUPLE* p = def;
            int cnt = 0;
            if (def != NEXT(t)) {
                for (; p != NEXT(t); p = NEXT(p))
                    if (p->u.h.iflags & 1)
                        cnt++;
                if (cnt > 9)
                    return;
            }
            for (p = def; p != t; p = NEXT(p))
                if (K(p) == TK_CALL) {
                    if (p != t)
                        return;
                    break;
                }
            {
                int sz = ty & 0xfff;
                if (sz > TSIZE(def) && sz == 4) {
                    FindPartialStallInExpr(def, LEAF_REG(dl));
                    return;
                }
            }
            if (s == reg)
                FindPartialStallInExpr(def, s);
        }
    }
}

// 10c631f0 (300 bytes)  regs: f stack.  Run the stall search over every instruction of the function, in order.
void __fastcall SmdFixPartialStalls(FUNC* f)
{
    BLOCK* first = (BLOCK*)f->fg->g.first;
    BLOCK* last = (BLOCK*)f->fg->g.last;
    TUPLE* volatile end = last->end;
    TUPLE* t;
    for (t = NEXT(first->first); t != end; ) {
        TUPLE* next = NEXT(t);
        if (t->u.h.iflags & 1) {
            int doit = 1;
            if (t->u.ins.line) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            switch (K(t)) {
            case TK_INSTR: case TK_MBINSTR: case TK_CALL: case TK_QUESTION: case TK_INTRINSIC: {
                TUPLE* d = DST(t);
                if (d) {
                    if (IS_SYMLEAF(d) && LEAF_SYM(d)->def) {
                        if (!(NEXT(d) && TYP(NEXT(d)) != 0x9000))
                            doit = 0;
                    } else if (NEXT(d) && K(NEXT(d)) == TK_REG && LEAF_SYM(NEXT(d))->kind == 3
                               && LEAF_SYM(NEXT(d))->def && TYP(NEXT(d)) != 0x9000) {
                        doit = 0;
                    }
                }
                break;
            }
            case TK_RETURN: case TK_BRANCH: case TK_SWITCH: case TK_EHINSTR: {
                TUPLE* d = DST(t);
                if (d && NEXT(d) && K(NEXT(d)) == TK_REG && LEAF_SYM(NEXT(d))->kind == 3
                    && LEAF_SYM(NEXT(d))->def && TYP(NEXT(d)) != 0x9000)
                    doit = 0;
                break;
            }
            default:
                doit = 0;       // TK_TUPLIST, TK_PRAGMA, TK_ENTRY: nothing to do
                __assume(0);
                break;
            }
            if (doit)
                FindPartialStallInSrcs(t, 0);
        }
        t = next;
    }
}

// 10c63320 (35 bytes)  A register can be shrunk to 8 bits unless it is one of the registers without a byte form
// (physical registers 6..8: esi, edi, ebp in c2's numbering) when `size` is 1.
__declspec(noinline) int __fastcall SmdCanResizeReg(SYM* s, int a, int size)
{
    if (s->kind == SK_REG && size == 1) {
        unsigned key = s->base->key;
        if (key >= 6 && key <= 8)
            return 0;
    }
    return 1;
}

// 10c63350 (687 bytes)  regs: t eax.  Is it worth narrowing/widening t to `size`?  16-bit ops are only widened
// when something else keeps the length-changing prefix away; 32-bit ops are narrowed for flag tests, small
// immediates and compares of values just widened from the narrow size.
int __fastcall SmdResizeWorthIt(TUPLE* t, int size)
{
    unsigned sz = TSIZE(t);
    unsigned op;
    TUPLE* a;
    int v;
    if (sz != 2) {
    if (sz != 4)
        return 0;
    op = OPC(t);
    switch (op) {
    case 0x28d:
    case 1:
        if (K(SRC(t)) != TK_ICONST)
            return 0;
        return SRC(t)->u.icon.value != 0 && (int)SRC(t)->u.icon.value != 0;
    case 0x2aa: {
        int r;
        if (size == 2) {
            TUPLE* c;
            if (Speed != 0)
                return 0;
            c = NEXT(SRC(t));
            if (K(c) != TK_ICONST)
                return 0;
            v = (int)c->u.icon.value;
            r = (char)v - v;
        } else {
            TUPLE* use;
            TUPLE* dl;
            SYM* ds;
            unsigned uv;
            if (size != 1)
                return 0;
            dl = DST(t);
            if (!IS_SYMLEAF(dl))
                return 0;
            ds = LEAF_SYM(dl);
            if (ds->def == 0)
                return 0;
            use = TupFindUseSym(t, ds, &use);
            if (OPC(use) != 0x2b6)
                return 0;
            a = NEXT(SRC(use));
            if (K(a) != TK_ICONST)
                return 0;
            v = (int)a->u.icon.value;
            if (v == 0)
                return 1;
            if (v < 1)
                return 0;
            uv = (unsigned)v;
            if (uv & (uv - 1))
                return 0;
            r = TupCmpLeafs(NEXT(SRC(t)), SRC(use));
        }
        return r != 0;
    }
    case 0x2b6:
    case 0x2f:
        break;
    default:
        return 0;
    }
    if (size == 1)
        return 1;
    if (size == 2) {
        TUPLE* p = SRC(t);
        int i;
        TUPLE* l[2];
        l[0] = p;
        l[1] = NEXT(p);
        for (i = 0; i < 2; i++) {
            TUPLE* d;
            if (IS_SYMLEAF(l[i]) && (d = LEAF_SYM(l[i])->def)) {
                unsigned short st;
                if (OPC(d) == 0x291) {
                    st = TYP(SRC(d));
                    if (ICLASS_INT(st) && (st & 0xfff) == 2)
                        return 1;
                }
                if (TSIZE(d) == 2 && OPC(d) == 0x28d)
                    return 1;
            }
        }
    }
    return 0;
    }
    if (size != 4)
        return 1;
    if (OPC(t) == 0x28d) {
        if (!IS_SYMLEAF(DST(t)) || !LEAF_SYM(DST(t))->def)
            return 1;
        if (!IS_SYMLEAF(SRC(t)) || !LEAF_SYM(SRC(t))->def)
            return 1;
    }
    a = SRC(t);
    if (!a)
        return 1;
    for (; a; a = NEXT(a))
        if (IS_SYMLEAF(a) && LEAF_SYM(a)->def && TSIZE(a) == 2 && TSIZE(LEAF_SYM(a)->def) == 2)
            return 0;
    return 1;
}

// 10c63600 (345 bytes)  `idx = (byte)x; switch (idx)` where every case value is representable in the byte type:
// turn the widening convert feeding the switch selector into a plain assignment of the narrow type.
void __fastcall SmdByteSwitch(struct casenode_st* cases, TUPLE* t, int n)
{
    TUPLE* d;
    TUPLE* def;
    TUPLE* sel;
    unsigned short ty;
    int bad = 0;
    if (OPC(t) != 0x28d)
        return;
    d = DST(t);
    if (!IS_SYMLEAF(d) || LEAF_SYM(d)->kind != 3)
        return;
    sel = SRC(t);
    if (K(sel) != TK_REG || LEAF_SYM(sel)->kind != 3)
        return;
    def = LEAF_SYM(sel)->def;
    if (!def || PREV(t) != def || OPC(def) != 0x291)
        return;
    ty = TYP(SRC(def));
    if ((ty & 0xfff) != 1)
        return;
    {
        while (n != 0 && !bad) {
            i64 v;
            n--;
            for (v = cases->lo; v <= cases->hi && !bad; v++) {
                i64 c = ((ty & 0xf000) == 0x1000) ? (i64)(signed char)v : (i64)(v & 0xff);
                if (v != c)
                    bad = 1;
            }
            cases = cases->next;
        }
    }
    if (bad)
        return;
    OPC(def) = 0x28d;
    TYP(def) = TYP(SRC(def));
    SzoRetypeLeaf(DST(def), TYP(SRC(def)), 0);
    SzoRetypeLeaf(SRC(t), TYP(SRC(def)), 0);
    SzoRetypeLeaf(DST(t), TYP(SRC(def)), 0);
    TYP(t) = TYP(SRC(def));
}

// 10c63760 (677 bytes)  regs: t eax.  Can the logical instruction t (and/or/xor/test with an immediate) work on a
// narrower part of its operand?  *size is the size wanted (0 = any); on success *size/*shift say which bytes
// (shift = byte offset of the part) and the result is 1 when the sizes agree.
unsigned char __fastcall SmdShortenLogicalCandidate(TUPLE* t, int* size, int* shift)
{
    static const struct { unsigned mask; int shift; } tab[4] = {
        { 0xffffff00, 0 }, { 0xffff00ff, 1 }, { 0xff00ffff, 2 }, { 0x00ffffff, 3 } };   // 0x10cd97e0
    int want = *size;
    TUPLE* first = SRC(t);
    TUPLE* c;
    unsigned mask;
    int found, outShift;
    int i;
    unsigned op = OPC(t);
    unsigned short ty = TYP(t);
    TUPLE* src0;
    if ((ty & 0xfff) == (unsigned)want || (want == 0 && (ty & 0xfff) == 1))
        return 0;
    c = NEXT(first);
    if (K(c) != TK_ICONST || (first->u.leaf.lflags & 0x40))
        return 0;
    if (want == 0) {
        if (op != 0x33)
            return 0;
    }
    if (want != 0 && op != 0x33) {
        TUPLE* d = TupFindDstRegInterf(t, 0);
        if (IS_SYMLEAF(d) && LEAF_SYM(d)->def)
            return 0;
    } else {
        TUPLE* u = 0;
        unsigned cc;
        TupFindUseSym(t, LEAF_SYM(DST(t)), &u);
        cc = CCPTupCondcode(u);
        if (cc == 0)
            return 0;
        if (cc > 2)
            return 0;
    }
    mask = (unsigned)c->u.icon.value;
    found = 0;
    outShift = 0;
    if (*size == 1 || *size == 0) {
        unsigned short ity = (unsigned short)((ty & 0xfff) | 0x2000);
        for (i = 0; i < 4; i++) {
            unsigned cand = (op == 0x2e) ? tab[i].mask : 0;
            unsigned alt = (unsigned)TupFixIval((i64)(int)cand, ity);
            unsigned m = tab[i].mask & mask;
            if (m == cand || m == alt) {
                if (*size != 0 || tab[i].shift == 0) {
                    found = 1;
                    outShift = tab[i].shift;
                }
                break;
            }
        }
    }
    if ((*size == 2 || *size == 0) && found == 0 && Speed == 0) {
        unsigned fill = ((op != 0x2e) - 1) & 0xffffffff;
        if ((mask & 0xffff0000) == (fill & 0xffff0000)) {
            found = 2;
            outShift = 0;
        } else if (*size != 0 && (mask & 0xffff) == (fill & 0xffff)) {
            found = 2;
            outShift = 2;
        }
    }
    src0 = SRC(t);
    if (K(src0) == TK_REG && (int)TSIZE(src0) < *size) {
        outShift = 0;
        found = *size;
    }
    if (found == 0)
        return 0;
    if (K(src0) == TK_REG) {
        if (outShift >= 2)
            return 0;
        if (!SmdCanResizeReg(LEAF_REG(src0), 1, found))
            return 0;
    } else if (K(src0) == TK_SYM) {
        SYM* b = LEAF_SYM(src0)->base;
        if ((b->fl5 & 0x20) && b->size < LEAF_SYM(src0)->offset + found)
            return 0;
    }
    if (*size == 0 && found == 1 && TSIZE(t) == 4 && outShift == 0 && (int)mask == (signed char)mask
        && !(K(src0) == TK_REG && LEAF_REG(src0) == &RegSym[1]))
        return 0;
    *shift = outShift;
    if (*size == 0)
        *size = found;
    return found == *size;
}

// 10c63a10 (212 bytes)  regs: t edi, size eax, shift stack.  Apply the shortening: shift the immediate down by
// `shift` bytes (narrowing) or extend it with the fill bits (widening), retype the immediate and the operands.
void __fastcall SmdDoShortenLogical(TUPLE* t, int size, int shift)
{
    unsigned cur = TSIZE(t);
    if (cur != (unsigned)size) {
        TUPLE* c = NEXT(SRC(t));
        unsigned short ty;
        if (size < (int)cur) {
            *(int*)&c->u.icon.value >>= (shift * 8) & 0x1f;
        } else if ((int)cur < size) {
            TUPLE* a = SRC(t);
            unsigned fill;
            if (OPC(t) == 0x2e) {
                if (TSIZE(a) == 1) {
                    int off = LEAF_REG(a)->offset;
                    fill = (-((off / 8) != 0) & 0xffff01ff) - 0x100;
                } else
                    fill = 0xffff0000;
                if (size == 2)
                    fill &= 0xffff;
            } else
                fill = 0;
            *(unsigned*)&c->u.icon.value |= fill;
        }
        ty = (unsigned short)size | 0x1000;
        TYP(c) = ty;
        c->u.icon.value = TupFixIval(c->u.icon.value, ty);
        if (TYP(DST(t)) != 0x9000)
            SzoRetypeLeaf(DST(t), ty, 0);
        SzoRetypeLeaf(SRC(t), ty, 0);
        TYP(t) = ty;
    }
}

// 10c63af0 (205 bytes)  regs: t eax.  A widening convert (16->32 or 8->32) of a temp whose upper bits nobody
// reads is useless: remove it.
int __fastcall SmdRemoveHiGarbage(TUPLE* t)
{
    if (OPC(t) == 0x291) {
        unsigned short st = TYP(SRC(t));
        if (ICLASS_INT(st) && (st & 0xfff) == 2) {
            TUPLE* d = DST(t);
            if (IS_SYMLEAF(d) && LEAF_SYM(d)->def
                && 0x20 - SYM_HIGARB(LEAF_SYM(d)) <= 0x10) {
                SzoRemoveOp(t);
                return 1;
            }
        }
    }
    if (OPC(t) == 0x291) {
        unsigned short st = TYP(SRC(t));
        if (ICLASS_INT(st) && (st & 0xfff) == 1) {
            TUPLE* d = DST(t);
            if (IS_SYMLEAF(d) && LEAF_SYM(d)->def
                && 0x20 - SYM_HIGARB(LEAF_SYM(d)) <= 8) {
                SzoRemoveOp(t);
                return 1;
            }
        }
    }
    return 0;
}
