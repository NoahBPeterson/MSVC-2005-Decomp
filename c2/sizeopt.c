// c2.dll sizeopt.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\sizeopt.obj, source P2\sizeopt.c): operand size
// optimisation. Tracks, per pseudo-register, how many high bits are known zero (SYM +0x34), how many high bits are
// garbage (SYM +0x35, nobody reads them) and whether the high bits are the sign extension of the low 8 / 16 bits
// (SYM +0x36), then shrinks 32-bit instructions to 8/16 bits (or widens 16-bit ones) when that is cheaper, drops
// converts that change nothing, and turns a 64-bit switch with 32-bit case values into a 32-bit switch.
// First draft (see sizeopt.md): functions in original address order, each with its VA.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"sizeopt.c"

/* keep c2's out-of-line calls: our probe has far fewer call sites, so LTCG inlines small callees */
#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

/* ---- il.h: tuple access shorthands (same as fg.c / lg.c) ---- */
#define K(t)        ((t)->u.h.kind)
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)
#define SRC(t)      ((t)->u.instr.src)
#define DST(t)      ((t)->u.instr.dst)
#define TYP(t)      ((t)->u.h.type)
#define TSIZE(t)    (TYP(t) & 0xfff)            // TY_SIZE of a tuple's type
#define TCLASS(t)   (TYP(t) & 0xf000)           // TY_CLASS << 12: 0x1000 signed, 0x2000 unsigned, 0x5000 float/other
#define LEAF_SYM(l) ((l)->u.reg.sym)            // TK_REG / TK_SYM leaf: back-end SYM at +0x18
#define IS_SYMLEAF(l) (((1 << K(l)) & 6) != 0)    // the original tests (1 << kind) & 6
#define HAS_DEF(l)  (IS_SYMLEAF(l) && LEAF_SYM(l)->def != 0)  // a symbol leaf whose SYM has a single definition
#define NEXTBLK(b)  ((BLOCK*)(b)->n.next)
// conditional branch: has a cc-setter list, or OPQUESTION-like 0x2c6, or one of the WVM conditional jumps (as in lg.c)
#define IS_CBRANCH(b) ((b)->u.br.ccsetters || OPC(b) == 0x2c6 \
    || (OPC(b) > 0x315 && OPC(b) < 0x477 && OPC(b) != 0x381 && OPC(b) != 0x399 && OPC(b) != 0x408 && OPC(b) != 0x409))

/* ---- il.h: SYM bytes 0x34..0x36 used by sizeopt, overlays on the `u16 f34; u16 gflags` union (cleared for every SYM by SizeOpt) ---- */
#define SYM_HIZERO(s)  (*(u8*)((char*)(s) + 0x34))  // number of high bits known to be zero
#define SYM_HIGARB(s)  (*(u8*)((char*)(s) + 0x35))  // number of high bits nobody reads
#define SYM_SXFLAGS(s) (*(u8*)((char*)(s) + 0x36))  // bit0: high 24 bits are the sign extension of the low 8; bit1: high 16 of the low 16
#define SXF_LO8  1
#define SXF_LO16 2
#define SYM_ISFRAMEREG(s) ((s)->kind == 3 || (s)->kind == 4 || (s)->kind == 5 || (s)->kind == 6)   // kinds that live in memory
#define SMALLOFF(o) (((o) > 3) ? 0 : (o))           // ((3 < o) - 1) & o: only sub-register offsets 0..3 count

/* ---- il.h: SSR (front-end symbol) fields read here ---- */
#define SSR_ATTR(s)    (*(u32*)((char*)(s) + 0x37))    // low 5 bits: storage class (6 = volatile-like), bits 5..8 another
#define SSR_ALIGNMASKSRC(s) (*(u32*)((char*)(s) + 0x18))
#define SSR_SIZE(s)    (*(int*)((char*)(s) + 0x1c))

/* ---- c2.h: globals sizeopt reads ---- */

/* ---- switch case node (pogovalop.c has the full layout; to move to il.h) ---- */

/* ---- pogovalop.c: one entry of PogoValueProbes (first fields) ---- */

/* ---- other modules' functions sizeopt calls (declared here, owner in the comment) ---- */

/* ---- sizeopt.obj (c2sigs sizeopt order) ---- */

/* line bookkeeping every pass over the tuples does (LineOffset / LineNumber globals read by the ICE and warning paths) */
#define SET_LINE(t) do { if ((t)->u.ins.line) { LineOffset = (t)->u.ins.line; LineNumber = Function->baseLine + LineOffset; } } while (0)

/* 0x10be0340 */
void __fastcall SizeOpt(FUNC* f)
{
    SYMPOOL* pool;
    SYM* s;
    BLOCK* b;

    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind != SK_FREE)
                memset((char*)s + 0x30, 0, 0x30);
        }
    }
    for (b = (BLOCK*)f->fg->g.first; b; b = NEXTBLK(b))
        SizeOptBlock(b);
}

/* 0x10be03b0 */
void __fastcall SizeOptBlock(BLOCK* b)
{
    int n = 0;
    int a, g;

    do {
        a = SzoHiZero(b);
        g = SzoHiGarbage(b);
        if (n > 0x31)
            ICE(0x37);
        n++;
    } while (a | g);
    if (Speed == 0)
        SzoShortenToWord(b);
}

/* 0x10be0400: forward pass, computes the known-zero high bits of every result and simplifies compares and converts */
int __fastcall SzoHiZero(BLOCK* b)
{
    int changed = 0;
    TUPLE* end = b->end;
    TUPLE* t = NEXT(b->first);
    TUPLE* nxt;

    if (t != end) {
    do {
        TUPLE* src;
        TUPLE* dst;
        int typechecks = 1;     // the branch kind skips the operand-type checks

        nxt = NEXT(t);
        switch (K(t)) {
        case TK_CALL:       if (DST(t) == 0) goto next; break;   // only calls with a result
        case TK_QUESTION:   break;
        case TK_BRANCH:     if (t->u.h.iflags & 8) goto next; typechecks = 0; break;
        case TK_MBINSTR: case TK_RETURN: case TK_INTRINSIC: case TK_SWITCH: case TK_EHINSTR: case TK_TUPLIST:
        case TK_PRAGMA: case TK_ENTRY: case TK_EXIT: case TK_BLOCK: case TK_LABEL: case TK_SPLITPOINT:
            goto next;
        }
        if (typechecks) {
            if (TCLASS(t) == 0x5000)
                goto next;
            if (OPC(t) == 0x2a7 && TSIZE(t) == 8)
                SmdDoI64MulPeep(t);
            if (TSIZE(t) > 4)
                goto next;
            src = SRC(t);
            if (src != 0 && (TSIZE(src) > 4 || TCLASS(src) == 0x5000))
                goto next;
        }
        if (t->u.ins.line) { LineOffset = t->u.ins.line; LineNumber = Function->baseLine + t->u.ins.line; }
        if (K(t) == TK_BRANCH || K(t) == TK_QUESTION) {
            TUPLE* cond;
            if (K(t) == TK_BRANCH) {
                if (!IS_CBRANCH(t))
                    goto next;
                cond = NEXT(SRC(t));        // second operand: the condition leaf
            } else {
                cond = SRC(t);
            }
            if (cond != 0) {
                if (!SzoResizeCmp(t, cond))
                    goto next;
                changed = 1;
                goto next;
            }
        }
        {
            int op = OPC(t);
            int rewrite = 0;
            TUPLE* tmp;

            dst = DST(t);
            src = SRC(t);
            if (op == 0x28d) {
                // memory-to-temporary assign of a narrow value into a memory-class symbol: go through a temp
                if (IS_SYMLEAF(dst)) {
                    SYM* ds = LEAF_SYM(dst);
                    if ((ds->kind == 3 || ds->kind == 4 || ds->kind == 5 || ds->kind == 6) && ds->def == 0
                        && ((1 << K(src)) & 0x60) != 0 && TSIZE(t) < 4)
                        rewrite = 1;
                }
            }
            if (!rewrite && (op == 0x2aa || op == 0x2b0)) {
                if (!(IS_SYMLEAF(src) && LEAF_SYM(src)->def != 0)) {
                    if (IS_SYMLEAF(dst) && LEAF_SYM(dst)->def != 0)
                        rewrite = 1;
                }
            }
            if (!rewrite) {
                if (IS_SYMLEAF(dst) && LEAF_SYM(dst)->def != 0) {
                    SzoSetHiZero(t, SzoInstrHiZero(t));
                    if (SzoInstrHiSignExtensionOfLo16(t))
                        SYM_SXFLAGS(LEAF_SYM(DST(t))) |= SXF_LO16;
                    if (SzoInstrHiSignExtensionOfLo8(t))
                        SYM_SXFLAGS(LEAF_SYM(DST(t))) |= SXF_LO8;
                }
                if (OPC(t) == 0x291 && SzoUnnecessaryConvert(t)) {
                    SzoRemoveOp(t);
                    changed = 1;
                }
            } else {
                tmp = TupMakeTmpUnary(0x28d, TYP(t), src, TupInsertBefore, t);
                if (TupHasVolatile(SRC(t)) == 0) {
                    TupReplaceSrc(t, SRC(t), DST(tmp));
                } else {
                    TupVolatilize(tmp, 0);
                    TupReplaceSrc(t, SRC(t), DST(tmp));
                    if (GlobMemSym != 0)
                        TupReplaceSrcVolatile(t, SRC(t), DST(tmp), 1, 0);
                }
            }
        }
    next:
        t = nxt;
    } while (t != end);
    }
    return changed;
}

/* 0x10be0710: backward pass, computes how many high bits nobody reads and narrows instructions accordingly */
int __fastcall SzoHiGarbage(BLOCK* b)
{
    TUPLE* first = b->first;
    TUPLE* t = PREV(b->end);
    TUPLE* cur;
    int changed = 0;

    for (;;) {
        TUPLE *src, *dst, *l;
        SYM *s, *e;
        int g, op, hasdef;

        if (t == first)
            return changed;
        cur = t;
        t = PREV(cur);
        if (K(cur) == TK_MBINSTR || (K(cur) > 0x11 && K(cur) <= 0x1c) || TCLASS(cur) == 0x5000 || TSIZE(cur) > 4)
            continue;
        src = SRC(cur);
        if (src != 0 && (TSIZE(src) > 4 || TCLASS(src) == 0x5000))
            continue;
        if (cur->u.ins.line) { LineOffset = cur->u.ins.line; LineNumber = Function->baseLine + cur->u.ins.line; }
        // an operand read at 8 or 16 bits: the high bits of the rest of the register are garbage-free (0x18 / 0x10 bits of garbage)
        for (l = src; l; l = NEXT(l)) {
            if (IS_SYMLEAF(l) && LEAF_SYM(l)->def != 0 && ((1 << (TCLASS(l) >> 12)) & 0x1e) != 0) {
                int sum = TSIZE(l) + LEAF_SYM(l)->offset;
                if (sum <= 2 && OPC(cur) != 0x299) {
                    for (e = LEAF_SYM(l)->base; e; e = e->equivNext) {
                        if (e->offset == 0)
                            SYM_HIGARB(e) = (u8)(sum == 1 ? 0x18 : 0x10);
                    }
                }
            }
        }
        g = SzoInstrSrc1HiGarb(cur);
        if (g != 0 && IS_SYMLEAF(SRC(cur))) {
            for (e = LEAF_SYM(SRC(cur))->base; e; e = e->equivNext)
                if (e->offset == 0)
                    SYM_HIGARB(e) = (u8)g;
        }
        op = OPC(cur);
        g = -1;
        if (op == 0x2b0 || op == 0x2a9 || (unsigned)(op - 0x29) < 3) {
            g = 0x18;                       // shift counts and the like only use the low byte
        } else if (op == 0x2aa && K(SRC(cur)) == TK_ICONST) {
            g = SzoLeafHiZero(SRC(cur));    // and with a mask: the other operand's high bits beyond the mask are garbage
            if (g == 0)
                g = -1;
        }
        if (g != -1 && IS_SYMLEAF(NEXT(SRC(cur)))) {
            for (e = LEAF_SYM(NEXT(SRC(cur)))->base; e; e = e->equivNext)
                if (e->offset == 0)
                    SYM_HIGARB(e) = (u8)g;
        }
        if (SmdRemoveHiGarbage(cur)) {
            changed = 1;
            continue;
        }
        dst = DST(cur);
        if (dst == 0)
            continue;
        if (OPC(cur) == 0x28d)
            t = PREV(cur);
        hasdef = HAS_DEF(dst);
        if (hasdef && TSIZE(cur) > 1 && SzoInstrChangeable(cur, 1) && SmdResizeWorthIt(cur, 1)) {
            SzoResizeInstr(cur, 1);
            changed = 1;
        }
        if (TSIZE(cur) < 4 && SzoInstrChangeable(cur, 4) && SmdResizeWorthIt(cur, 4)) {
            SzoResizeInstr(cur, 4);
            changed = 1;
        }
        dst = DST(cur);
        hasdef = HAS_DEF(dst);
        if (hasdef && OPC(cur) == 0x2aa) {
            TUPLE* c = NEXT(SRC(cur));
            if (K(c) == TK_ICONST) {
                // and with a constant that keeps every bit that is not garbage: the and does nothing
                int bits = 0x20 - SYM_HIGARB(LEAF_SYM(dst));
                u32 m = bits >= 32 ? 0xffffffffu : ((1u << bits) - 1);
                if (((u32)c->u.icon.value & m) == m) {
                    SzoRemoveOp(cur);
                    changed = 1;
                    continue;
                }
            }
        }
        if (hasdef && SYM_HIGARB(LEAF_SYM(dst)) != 0) {
            int gg = SzoInstrPropagatesHiGarbage(cur);
            if (gg != 0) {
                for (l = SRC(cur); l; l = NEXT(l)) {
                    if (!(l->u.leaf.lflags & 0x20) && HAS_DEF(l)) {
                        s = LEAF_SYM(l);
                        if (s->offset == 0 && SYM_HIGARB(s) < gg) {
                            for (e = s->base; e; e = e->equivNext)
                                if (e->offset == 0)
                                    SYM_HIGARB(e) = (u8)gg;
                        }
                    }
                }
            }
        }
    }
}

/* 0x10be0ae0: with /Os, shorten 32-bit instructions to 16 bits when the encoding is smaller */
void __fastcall SzoShortenToWord(BLOCK* b)
{
    TUPLE* t = PREV(b->end);
    int lineno;

    while (t != b->first) {
        TUPLE* src;
        TUPLE* dst;
        if (K(t) != TK_MBINSTR && (K(t) <= 0x11 || K(t) > 0x1c) && TCLASS(t) != 0x5000 && TSIZE(t) <= 4
            && ((src = SRC(t)) == 0 || (TSIZE(src) <= 4 && TCLASS(src) != 0x5000))) {
            lineno = t->u.ins.line;
            SET_LINE(t);
            dst = DST(t);
            if (dst != 0 && IS_SYMLEAF(dst) && LEAF_SYM(dst)->def != 0
                && TSIZE(t) > 2 && SzoInstrChangeable(t, 2) && SmdResizeWorthIt(t, 2))
                SzoResizeInstr(t, 2);
        }
        t = PREV(t);
    }
}

/* 0x10be0bf0: a compare whose operands both fit in 8 or 16 bits is done at that size; user = the branch / question */
int __fastcall SzoResizeCmp(TUPLE* user, TUPLE* cond)
{
    TUPLE* cmp;
    TUPLE* a;
    TUPLE* b;

    if (Wvm_flag != 0)
        return 0;
    cmp = LEAF_SYM(cond)->def;              // the instruction that produced the condition
    if (OPC(cmp) != 0x2b6)                  // OPCMP
        return 0;
    if (TCLASS(cmp) == 0x5000)
        return 0;
    if (TSIZE(cmp) > 4)
        return 0;
    if (SRC(cmp) != 0) {
        if (TSIZE(SRC(cmp)) > 4)
            return 0;
        if (TCLASS(SRC(cmp)) == 0x5000)
            return 0;
    }
    if (TSIZE(cmp) > 1) {
        a = SRC(cmp);
        // both operands have at most 8 significant bits and the compare is unsigned: do it in a byte
        if (TSIZE(a) * 8 - SzoLeafHiZero(a) <= 8
            && TSIZE(NEXT(SRC(cmp))) * 8 - SzoLeafHiZero(NEXT(SRC(cmp))) <= 8
            && SzoUnsignedCC(user) && SmdResizeWorthIt(cmp, 1)) {
            SzoResizeInstr(cmp, 1);
            return 1;
        }
        // signed: each operand is a sign extension of its low byte or has at most 7 significant bits
        b = NEXT(a);
        if ((SzoLeafHiSignExtensionOfLo8(a) || TSIZE(a) * 8 - SzoLeafHiZero(a) <= 7)
            && (SzoLeafHiSignExtensionOfLo8(b) || TSIZE(NEXT(SRC(cmp))) * 8 - SzoLeafHiZero(NEXT(SRC(cmp))) <= 7)
            && SmdResizeWorthIt(cmp, 1)) {
            SzoResizeInstr(cmp, 1);
            return 1;
        }
    }
    if (TSIZE(cmp) > 2) {
        a = SRC(cmp);
        if (TSIZE(a) * 8 - SzoLeafHiZero(a) <= 0x10
            && TSIZE(NEXT(SRC(cmp))) * 8 - SzoLeafHiZero(NEXT(SRC(cmp))) <= 0x10
            && SzoUnsignedCC(user) && SmdResizeWorthIt(cmp, 2)) {
            SzoResizeInstr(cmp, 2);
            return 1;
        }
        b = NEXT(a);
        if ((SzoLeafHiSignExtensionOfLo16(a) || TSIZE(a) * 8 - SzoLeafHiZero(a) <= 0xf)
            && (SzoLeafHiSignExtensionOfLo16(b) || TSIZE(NEXT(SRC(cmp))) * 8 - SzoLeafHiZero(NEXT(SRC(cmp))) <= 0xf)
            && SmdResizeWorthIt(cmp, 2)) {
            SzoResizeInstr(cmp, 2);
            return 1;
        }
    }
    // an unsigned 16-bit compare whose operands have their top half zero (or a constant under /Ot) goes to 32 bits
    if (TSIZE(cmp) == 2 && TCLASS(cmp) == 0x2000) {
        TUPLE* x = SRC(cmp);
        int bits = (4 - TSIZE(cmp)) * 8;
        if (SzoBaseLeafHiZeros(x) >= bits) {
            TUPLE* y = NEXT(x);
            if (SzoBaseLeafHiZeros(y) >= bits || (Speed != 0 && K(y) == TK_ICONST)) {
                SzoResizeInstr(cmp, 4);
                return 1;
            }
        }
    }
    return 0;
}

/* 0x10be0ed0: a convert whose extra high bits are already what the convert would make */
int __fastcall SzoUnnecessaryConvert(TUPLE* t)
{
    TUPLE* src = SRC(t);
    SYM* s;
    unsigned ssize, tsize, n, issigned;
    unsigned bits;

    if (!HAS_DEF(src))
        return 0;
    tsize = TSIZE(t);
    ssize = TSIZE(src);
    if (tsize < ssize) {
        n = (ssize > 4 ? ssize : 4) - tsize;
        issigned = (TCLASS(DST(t)) == 0x2000);
    } else {
        n = (tsize > 4 ? tsize : 4) - ssize;
        issigned = (TCLASS(src) == 0x2000);
    }
    bits = n * 8;
    if (!issigned)
        bits++;
    s = LEAF_SYM(src)->base;
    do {
        if (s->size == 4 && bits <= SYM_HIZERO(s))
            return 1;
        s = s->equivNext;
    } while (s != 0);
    return 0;
}

/* 0x10be0fb0: delete the instruction t (a no-op convert/assign); fold it into the definition of its source when possible */
void __fastcall SzoRemoveOp(TUPLE* t)
{
    TUPLE* src = SRC(t);
    TUPLE* dst;
    TUPLE* def;
    TUPLE* use;
    SYM* ssym;
    TY ty;
    unsigned op;

    if (IS_SYMLEAF(src)) {
        ssym = LEAF_SYM(src);
        def = ssym->def;
        dst = DST(t);
        if (def != 0 && IS_SYMLEAF(dst) && LEAF_SYM(dst)->def != 0) {
            SYM* hw;
            u16 savedHz;
            u8 savedSx;

            if (MdTmpregIsColored(src) == 0 || (hw = (SYM*)src->u.reg.reg, ssym->base == hw->base))
                hw = 0;
            savedHz = *(u16*)((char*)LEAF_SYM(dst) + 0x34);
            savedSx = SYM_SXFLAGS(LEAF_SYM(dst));
            if (LEAF_SYM(DST(def))->offset <= 0 && ssym->offset <= 0) {
                SYM* ns;
                TupUnlinkDst(t, dst);
                TupRemove(t);
                LEAF_SYM(dst)->def = 0;
                SzoReplace(def, DST(def), dst, TupReplaceDst);
                ns = LEAF_SYM(DST(def));
                *(u16*)((char*)ns + 0x34) = savedHz;
                SYM_SXFLAGS(ns) = savedSx;
                SzoResetLeafHiZero(DST(def));
                ns = LEAF_SYM(DST(def));
                if (ns->base->equivNext == 0)
                    ns->def = def;
                else
                    SymSetSyDef(ns, def);
                if (hw == 0)
                    return;
                DST(def)->u.reg.reg = hw;
                TupFindUseSym(def, LEAF_SYM(DST(def)), &use);
                use->u.reg.reg = hw;
                return;
            }
        }
    }
    op = OPC(t);
    if (op != 0x28d && (op < 0x291 || op > 0x293))
        TupRemoveSrc(t, NEXT(SRC(t)));          // drop the second operand
    OPC(t) = (OPC(t) == 0 || OPC(t) > 0x272) ? 0x28d : 1;   // generic OPASSIGN / x86 mov
    src = SRC(t);
    dst = DST(t);
    ty = !HAS_DEF(dst) ? TYP(dst)
       : (TSIZE(src) == 1 || !SzoLeafChangeable(src, 4)) ? TYP(src) : TYP(dst);
    SzoRetypeLeaf(SRC(t), ty, 0);
    SzoRetypeLeaf(DST(t), ty, 0);
    TYP(t) = ty;
    dst = DST(t);
    if (HAS_DEF(dst)) {
        SYM* ds = LEAF_SYM(dst);
        if (ds->base->equivNext == 0)
            ds->def = t;
        else
            SymSetSyDef(ds, t);
    }
}

/* 0x10be11e0: can every operand of t be changed to `size` bytes? */
int __fastcall SzoInstrChangeable(TUPLE* t, int size)
{
    TUPLE* dst = DST(t);
    TUPLE* leaf;
    u8 bits;
    int m;
    SYM* s;
    SYM* base;

    if (dst == 0)
        return 0;
    m = TSIZE(t);
    if (size < m)
        m = size;
    bits = (4 - m) * 8;
    if (!SzoLeafChangeable(dst, 4))
        return 0;
    dst = DST(t);
    if (IS_SYMLEAF(dst) && LEAF_SYM(dst)->def != 0) {
        if (bits > SYM_HIGARB(LEAF_SYM(dst)))
            return 0;
    } else {
        if (!IS_SYMLEAF(dst))
            return 0;
        s = LEAF_SYM(dst);
        if (s == 0)
            return 0;
        base = s->base;
        if (base == 0)
            return 0;
        if (base->size > 4)
            return 0;
        if (!SYM_ISFRAMEREG(base))
            return 0;
        if (base->ssr != 0) {
            if ((SSR_ATTR(base->ssr) & 0x1f) == 6)
                return 0;
            if (s->size < SSR_SIZE(base->ssr))
                return 0;
        }
    }
    switch (OPC(t)) {
    case 0x28d: case 0x292: case 0x293: case 0x2a9:
        return SzoLeafChangeable(SRC(t), size) != 0;
    case 0x2a5: case 0x2a6: case 0x2a7: case 0x2aa: case 0x2ab: case 0x2ac:
        if (SzoLeafChangeable(SRC(t), size) && SzoLeafChangeable(NEXT(SRC(t)), size))
            return 1;
        return 0;
    case 0x2b0:
        if (SzoLeafChangeable(SRC(t), size) && K(NEXT(SRC(t))) == TK_ICONST)
            return (int)NEXT(SRC(t))->u.icon.value + bits <= SYM_HIGARB(LEAF_SYM(DST(t)));
        return 0;
    }
    return 0;
}

/* 0x10be1360: the garbage count of the destination carries to the sources of these opcodes */
int __fastcall SzoInstrPropagatesHiGarbage(TUPLE* t)
{
    switch (OPC(t)) {
    case 0x28d: case 0x292: case 0x293:
    case 0x2a5: case 0x2a6: case 0x2a7:
    case 0x2aa: case 0x2ab: case 0x2ac:
        return SYM_HIGARB(LEAF_SYM(DST(t)));
    case 0x2a9: case 0x2ad: case 0x2b0:
        return 0;
    default:
        return 0;
    }
}

/* 0x10be13c0: can this operand be read/written at `size` bytes instead of its own size? */
int __fastcall SzoLeafChangeable(TUPLE* leaf, int size)
{
    switch (K(leaf)) {
    case TK_REG: {
        SYM* s = LEAF_SYM(leaf);

        if ((s->def == 0 || ((1 << K(leaf)) & 6) == 0) && s != 0 && EnC_build != 0)
            ICE(0x385);
        if (((1 << K(leaf)) & 6) && s->def != 0 && size < TSIZE(leaf)) {
            TUPLE* d = TupFindDstSym(s->def, s);
            if (LEAF_SYM(d)->offset >= size)
                return 0;
        } else if (s != 0 && size > TSIZE(leaf) && !(s->kind >= 3 && s->kind <= 6)) {
            SYM* base = s->base;
            SSR* ssr = base->ssr;
            int end = s->offset + size;

            if (end > base->size) {
                if (ssr != 0) {
                    unsigned c = (SSR_ATTR(ssr) >> 5) & 0xf;
                    if (c == 3 || c == 2)
                        return 0;
                }
                if (size > 4)
                    return 0;
                if ((SSR_ALIGNMASKSRC(ssr) & (size - 1)) != 0)
                    return 0;
            }
            if ((s->offset & 3) != 0 && 3 < base->size) {
                if (Speed != 0)
                    return 0;
                if (end > base->size)
                    return 0;
            }
            if (leaf->u.leaf.lflags & 0x40)
                return 0;
        }
        return 1;
    }
    case TK_SYM:
        if (OPC(leaf) != 0x27a || Wvm_flag != 0 || EnC_build != 0
            || (RTC_StackVerify != 0 && (LEAF_SYM(leaf)->fl5 & 2) != 0)) {
            if (size > TSIZE(leaf))
                return 0;
        } else if (TSIZE(leaf) <= size) {
            return 1;
        }
        return (leaf->u.leaf.lflags & 0x40) == 0;
    case TK_INDIR:
        if (size > TSIZE(leaf))
            return 0;
        return (leaf->u.leaf.lflags & 0x40) == 0;
    case TK_ICONST:
        return 1;
    default:
        return 0;
    }
}

/* 0x10be1580: make instruction t work at `size` bytes: retype its destination and the sources that are not already that size */
void __fastcall SzoResizeInstr(TUPLE* t, int size)
{
    TY oldty = TYP(t);
    TY cls = oldty & 0xf000;
    TY ty = (TY)(cls | (size & 0xffff));
    TUPLE* dst;
    TUPLE* l;
    TUPLE* nxt;

    TYP(t) = ty;
    dst = DST(t);
    if (TYP(dst) != 0x9000) {
        TUPLE* olddef = LEAF_SYM(dst)->def;
        SzoRetypeLeaf(dst, (TY)(cls | (size & 0xf000) | size), 0);
        SzoResetLeafHiZero(dst);
        if (olddef != 0)
            LEAF_SYM(DST(t))->def = t;
    }
    if (K(t) == TK_CALL)
        return;
    if (OPC(t) == 0x28d) {
        dst = DST(t);
        if (!HAS_DEF(dst) && size == 4 && (oldty & 0xfff) == 2 && K(SRC(t)) != TK_ICONST) {
            // a 16 -> 32 bit assign into a plain location becomes a convert
            TUPLE* s = SRC(t);
            OPC(t) = 0x291;
            if (TCLASS(s) == 0x1000)
                TYP(s) = (TY)((TYP(s) & 0xfff) | 0x2000);
            return;
        }
    }
    for (l = SRC(t); l; l = nxt) {
        nxt = NEXT(l);
        if (K(l) == TK_SYMSET)
            continue;
        if (l->u.leaf.lflags & 0x20)
            return;
        if (TSIZE(l) == size)
            return;
        SzoRetypeLeaf(l, ty, 0);
        if (HAS_DEF(l))
            SzoResetLeafHiZero(l);
        if (OPC(t) == 0x2b0 || OPC(t) == 0x2a9 || (unsigned)(OPC(t) - 0x29) <= 2)
            return;
    }
}

/* 0x10be16e0: the destination of t has n known-zero high bits; record it in every equivalent SYM that starts at offset 0 */
void __fastcall SzoSetHiZero(TUPLE* t, int n)
{
    SYM* s;

    for (s = LEAF_SYM(DST(t))->base; s; s = s->equivNext) {
        int d = TSIZE(DST(t)) - s->size;
        if (s->offset == 0 && d >= 0) {
            int v = n;
            v -= d * 8;
            SYM_HIZERO(s) = (u8)(v > 0 ? v : 0);
        }
    }
}

/* 0x10be1730: redistribute the base's hi-zero count over its equivalent SYMs after a retype */
void __fastcall SzoResetLeafHiZero(TUPLE* leaf)
{
    SYM* base = LEAF_SYM(leaf)->base;
    unsigned hz = SYM_HIZERO(base);
    SYM* s;

    for (s = base; s; s = s->equivNext) {
        int d = base->size - s->size;
        if (s->offset == 0 && d >= 0) {
            int v = hz;
            v -= d * 8;
            SYM_HIZERO(s) = (u8)(v > 0 ? v : 0);
        }
    }
}

/* 0x10be1780: known-zero high bits of the result of t */
NOINL
int __fastcall SzoInstrHiZero(TUPLE* t)
{
    TUPLE* a;
    TUPLE* b;
    int hz;

    switch (OPC(t)) {
    case 0x291: {                           // convert
        TUPLE* s = SRC(t);
        int h = SzoLeafHiZero(s);
        if (TSIZE(t) <= TSIZE(s)) {
            int v = h + ((int)TSIZE(t) - (int)TSIZE(s)) * 8;
            return v > 0 ? v : 0;
        }
        if (TCLASS(s) == 0x2000 || h > 0)
            return h + ((int)TSIZE(t) - (int)TSIZE(s)) * 8;
        return 0;
    }
    case 0x2aa:                             // and: the larger of the two counts
        a = SRC(t);
        b = NEXT(a);
        if (SzoLeafHiZero(b) < SzoLeafHiZero(a))
            return SzoLeafHiZero(a);
        return SzoLeafHiZero(b);
    case 0x2ab:                             // or: the smaller
        a = SRC(t);
        b = NEXT(a);
        if (SzoLeafHiZero(a) < SzoLeafHiZero(b))
            return SzoLeafHiZero(a);
        return SzoLeafHiZero(b);
    case 0x2b0:                             // shift right by a constant
        a = SRC(t);
        hz = SzoLeafHiZero(a);
        b = NEXT(a);
        if (K(b) == TK_ICONST && b->u.icon.value >= 0 && b->u.icon.value == (i64)(int)b->u.icon.value
            && (hz > 0 || TCLASS(t) == 0x2000)) {
            int n = (int)b->u.icon.value + hz;
            int m = TSIZE(t) * 8;
            return n <= m ? n : m;
        }
        return hz;
    default:
        return 0;
    }
}
INL

/* 0x10be1920: hi-zero count of the base SYM of a leaf (-1: not a defined symbol leaf) */
int __fastcall SzoBaseLeafHiZeros(TUPLE* leaf)
{
    SYM* base;
    if ((unsigned char)(K(leaf) - 1) > 1)
        return 0;
    if (LEAF_SYM(leaf)->def == 0)
        return -1;
    base = LEAF_SYM(leaf)->base;
    if (LEAF_SYM(DST(base->def)) == base)
        return SYM_HIZERO(base);
    return 0;
}

/* 0x10be1950 */
int __fastcall SzoLeafHiZero(TUPLE* leaf)
{
    unsigned k = K(leaf);

    if ((unsigned char)k <= 0)
        return 0;
    if ((unsigned char)k > 2) {
        if ((unsigned char)k == 7)
            return SzoHiZeros(leaf);
        return 0;
    }
    if (LEAF_SYM(leaf)->def != 0)
        return SYM_HIZERO(LEAF_SYM(leaf));
    return 0;
}

/* 0x10be1980: leading zero bits of a constant of its own size */
int __fastcall SzoHiZeros(TUPLE* leaf)
{
    int n = 0;
    i64 full = leaf->u.icon.value;

    switch (TSIZE(leaf)) {
    case 4: {
        unsigned v = (unsigned)full;
        if (v == 0)
            return 0x20;
        while (!(v & 0x80000000)) { v <<= 1; n++; }
        break;
    }
    case 2: {
        unsigned x = (unsigned)full & 0xffff;
        if (x == 0)
            return 0x10;
        while (!(x & 0x8000)) { x <<= 1; n++; }
        break;
    }
    case 1: {
        unsigned x = (unsigned)full & 0xff;
        if (x == 0)
            return 8;
        while (!(x & 0x80)) { x <<= 1; n++; }
        break;
    }
    }
    return n;
}

/* 0x10be1a20: how many high bits of the first source this instruction ignores (0 = none known) */
int __fastcall SzoInstrSrc1HiGarb(TUPLE* t)
{
    int op;
    TUPLE* c;

    if (TSIZE(t) > 4)
        return 0;
    op = OPC(t);
    if (op == 0x291 && TSIZE(t) < TSIZE(SRC(t)))
        return (4 - TSIZE(t)) * 8;
    if (SRC(t) != 0 && NEXT(SRC(t)) != 0) {
        c = NEXT(SRC(t));
        if (K(c) == TK_ICONST) {
            switch (op) {
            case 0x2aa:
                return SzoLeafHiZero(c) + (4 - TSIZE(t)) * 8;
            case 0x2b0: {
                int g;
                if (IS_SYMLEAF(DST(t)) && LEAF_SYM(DST(t))->def != 0 && c->u.icon.value >= 0) {
                    g = SYM_HIGARB(LEAF_SYM(DST(t)));
                    if (g > (int)c->u.icon.value)
                        return g - (int)c->u.icon.value;
                }
                break;
            }
            }
        }
    }
    return 0;
}

/* 0x10be1af0: is t's result the sign extension of a 16-bit value? */
int __fastcall SzoInstrHiSignExtensionOfLo16(TUPLE* t)
{
    unsigned op = OPC(t);
    unsigned short sty;

    if (op == 0 || op >= 0x273) {
        if (op != 0x291)
            return 0;
        sty = TYP(SRC(t));
        if (TSIZE(t) <= (sty & 0xfff))
            return 0;
        return sty == 0x1002;
    }
    if (op != 0xc4)                         // x86 movsx
        return 0;
    if (TSIZE(t) <= (TYP(SRC(t)) & 0xfff))
        return 0;
    return (TYP(SRC(t)) & 0xfff) == 2;
}

/* 0x10be1b60: ... of an 8-bit value? */
int __fastcall SzoInstrHiSignExtensionOfLo8(TUPLE* t)
{
    unsigned op = OPC(t);
    unsigned short sty;

    if (op == 0 || op >= 0x273) {
        if (op != 0x291)
            return 0;
        sty = TYP(SRC(t));
        if (TSIZE(t) <= (sty & 0xfff))
            return 0;
        return sty == 0x1001;
    }
    if (op != 0xc4)
        return 0;
    sty = TYP(SRC(t)) & 0xfff;
    if (TSIZE(t) <= sty)
        return 0;
    return sty == 1;
}

/* 0x10be1bd0 */
int __fastcall SzoLeafHiSignExtensionOfLo8(TUPLE* leaf)
{
    u8 k = K(leaf);

    if (k > 0) {
        if (k > 2) {
            if (k == 7 && (i64)(signed char)leaf->u.icon.value == TupFixIval(leaf->u.icon.value, TYP(leaf)))
                return 1;
        } else
            return SYM_SXFLAGS(LEAF_SYM(leaf)) & SXF_LO8;
    }
    return 0;
}

/* 0x10be1c30 */
int __fastcall SzoLeafHiSignExtensionOfLo16(TUPLE* leaf)
{
    u8 k = K(leaf);

    if (k > 0) {
        if (k > 2) {
            if (k == 7 && (i64)(short)leaf->u.icon.value
                == TupFixIval(leaf->u.icon.value, (TY)((TYP(leaf) & 0xffff0fff) | 0x1000)))
                return 1;
        } else
            return (SYM_SXFLAGS(LEAF_SYM(leaf)) >> 1) & 1;
    }
    return 0;
}

/* 0x10be1c90: the branch / question tests its condition unsigned */
int __fastcall SzoUnsignedCC(TUPLE* t)
{
    unsigned k = K(t);
    u8 cc;

    if (k - TK_QUESTION != 0) {
        cc = TYP(t) & 0xf;
        return cc == TupCCUnsigned[cc];
    }
    cc = t->u.q.cc;
    return cc == TupCCUnsigned[cc];
}

/* 0x10be1cd0: a copy of the leaf with another type (and offset shifted by off): the original stays untouched */
TUPLE* __fastcall SzoMakeRetypeLeaf(TUPLE* leaf, unsigned short ty, int off)
{
    unsigned size;

    if (TYP(leaf) == ty && LEAF_SYM(leaf)->offset == off)
        return leaf;
    size = ty & 0xfff;
    if (leaf->u.leaf.lflags & 0x10)
        leaf = TupCopy(leaf);
    switch (K(leaf)) {
    case TK_REG: {
        SYM* ns = SymMakeEquiv(LEAF_SYM(leaf), ty, size, off);
        LEAF_SYM(leaf) = ns;
        if (((SYM*)leaf->u.reg.reg)->kind == 1) {
            SYM* r = ((SYM*)leaf->u.reg.reg)->base;
            for (; size * 8 - r->size != 0 || SMALLOFF(ns->offset) * 8 - r->offset != 0; r = r->equivNext)
                ;
            leaf->u.reg.reg = r;
            TYP(leaf) = ty;
            return leaf;
        }
        break;
    }
    case TK_SYM:
        LEAF_SYM(leaf) = SymMakeEquiv(LEAF_SYM(leaf), ty, size, off);
        TYP(leaf) = ty;
        return leaf;
    case TK_EA: case TK_INDIR:
        leaf->u.mem.disp += off;
        break;
    case TK_DATAADDR: case TK_CODEADDR: case TK_ICONST:
        break;
    default: __assume(0);
    }
    TYP(leaf) = ty;
    return leaf;
}

/* 0x10be1db0: retype the leaf in place */
TUPLE* __fastcall SzoRetypeLeaf(TUPLE* leaf, unsigned short ty, int off)
{
    int hadHome = 0;
    int savedOff = off;

    if (TYP(leaf) == ty)
        return leaf;
    if (K(leaf) > 2) {
        if (K(leaf) > 6) {
            leaf->u.icon.value = TupFixIval(leaf->u.icon.value, ty);
            TYP(leaf) = ty;
            return leaf;
        }
        leaf->u.mem.disp += off;
        TYP(leaf) = ty;
        return leaf;
    }
    {
        SYM* base = LEAF_SYM(leaf)->base;
        TUPLE* def;
        SYM* ns;
        unsigned size = ty & 0xfff;

        // a symbol with a frame home that the new type reaches past: forget the home while we make the equivalent
        if ((base->fl5 & 0x20) != 0 && base->size < (int)(LEAF_SYM(leaf)->offset + size)) {
            base->fl5 &= ~0x20;
            if (base->kind == 3)
                savedOff = base->u28.frameOff;
            hadHome = 1;
        }
        def = LEAF_SYM(leaf)->def;
        ns = SymMakeEquiv(LEAF_SYM(leaf), ty, size, off);
        LEAF_SYM(leaf) = ns;
        ns->def = def;
        if (hadHome) {
            base = LEAF_SYM(leaf)->base;
            base->fl5 |= 0x20;
            if (base->kind == 3)
                base->u28.frameOff = savedOff - off;
        }
        if (K(leaf) == TK_REG && ((SYM*)leaf->u.reg.reg)->kind == 1) {
            SYM* r = ((SYM*)leaf->u.reg.reg)->base;
            for (; (int)(size * 8) != r->size || off * 8 != r->offset; r = r->equivNext)
                ;
            leaf->u.reg.reg = r;
        }
        TYP(leaf) = ty;
    }
    return leaf;
}

// @ 0x10be1ed0
int __fastcall SzoReplace(TUPLE* instr, TUPLE* old, TUPLE* nw, SZOREPLFN fn)
{
    TY oty = TYP(old);
    TY nty = TYP(nw);
    int oOff = 0, nOff = 0;

    if (oty != nty) {
        if (K(old) == TK_REG)
            oOff = SMALLOFF(LEAF_SYM(old)->offset);
        if (K(nw) == TK_REG)
            nOff = SMALLOFF(LEAF_SYM(nw)->offset);
        switch (K(nw)) {
        case TK_REG: {
            if (IS_SYMLEAF(nw) && LEAF_SYM(nw)->def != 0) {
                TUPLE* d;
                SYM* ds;
                if (LEAF_SYM(nw)->offset > 0 && (nty & 0xfff) == 1 && (oty & 0xfff) != 0 && (oty & 0xfff) != 1)
                    return 0;
                d = TupFindDstSym(LEAF_SYM(nw)->def, LEAF_SYM(nw));
                ds = LEAF_SYM(d);
                if (ds->offset >= (int)(oty & 0xfff)) {
                    nw = d;
                    if (((TYP(d) ^ oty) & 0xfff) != 0)
                        return 0;
                }
                if (nOff > 0 && oOff > 0 && oOff != nOff)
                    return 0;
            }
            if (K(nw) == TK_REG && (LEAF_SYM(nw)->fl7 & 0x40) != 0)
                return 0;
            if (((SYM*)nw->u.reg.reg)->kind == 1 && (oty & 0xfff) == 1
                && (unsigned)(((SYM*)nw->u.reg.reg)->base->key - 6) < 3)
                return 0;               // no byte form of this register
            break;
        }
        case TK_SYM:
            if (OPC(instr) != 0x27a)
                goto shrink;
            break;
        case TK_DATAADDR: case TK_CODEADDR:
            if (oOff > 0)
                return 0;
            if ((oty & 0xfff) != 4)
                return 0;
            break;
        case TK_INDIR:
        shrink:
            if ((nty & 0xfff) < (oty & 0xfff)) {
                if (OPC(instr) != 0x33 || !PpCanShortenTest(instr, nty & 0xfff))
                    return 0;
                SzoResizeInstr(instr, TY_SIZE(TYP(nw)));
                fn(instr, old, nw);
                return 1;
            }
            break;
        }
        nw = SzoMakeRetypeLeaf(nw, oty, oOff);
    }
    fn(instr, old, nw);
    return 1;
}

/* 0x10be20a0: is this 64-bit switch worth a 32-bit one? (64-bit assign from a global, >= 4 values, every value fits in 32 bits) */
int __fastcall SzoWantInt64Switch(struct casenode_st* cases, TUPLE* t)
{
    TUPLE* dst;
    unsigned n;
    struct casenode_st* c;

    if (OPC(t) == 0x28d && IS_SYMLEAF(dst = DST(t)) && LEAF_SYM(dst)->kind == 3
        && TSIZE(t) == 8 && cases != 0) {
        n = 0;
        for (c = cases; c; c = c->next) {
            if (!(c->flags & 1)) {
                if (c->lo < c->hi)
                    n++;
                n++;
            }
        }
        if (n >= 4) {
            int sgn = (TCLASS(dst) == 0x1000);
            for (c = cases; c; c = c->next) {
                if (sgn) {
                    if (c->lo != (i64)(int)c->lo || c->hi != (i64)(int)c->hi)
                        return 0;
                } else {
                    if (c->lo != (unsigned)c->lo || c->hi != (unsigned)c->hi)
                        return 0;
                }
            }
            return 1;
        }
    }
    return 0;
}

/* 0x10be2190: rewrite a 64-bit switch as a 32-bit one: convert the selector to 32 bits, branch to `target` if it is below the first
   case value or above the last (the range test the 64-bit compare would have done) */
int __fastcall SzoInt64Switch(struct casenode_st* cases, TUPLE* sw, TUPLE* target, __int64 v1, __int64 v2, __int64 v3, __int64 v4)
{
    i64 first = cases->lo;
    i64 last = 0;
    struct casenode_st* c;
    int sgn;
    TY ty, aty;
    SYM* s1;
    SYM* s2;
    TUPLE* loc;
    TUPLE* reg;
    TUPLE* cvt;
    TUPLE* asg;
    TUPLE* before;
    TUPLE* k;
    TUPLE* cmp;
    TUPLE* br;

    for (c = cases; c; c = c->next)
        last = c->hi;
    sgn = (TCLASS(DST(sw)) == 0x1000);
    ty = (TY)(sgn ? 0x1004 : 0x2004);
    aty = TYP(SRC(sw));
    s1 = SymMakeTmpReg(aty);
    loc = TupAlloc(TK_SYM);
    TYP(loc) = aty;
    OPC(loc) = 0x27a;                               // OPLOCAL
    LEAF_SYM(loc) = s1;
    s2 = SymMakeTmpReg(ty);
    reg = TupAlloc(TK_REG);
    LEAF_SYM(reg) = s2;
    reg->u.reg.reg = (SYM*)s2;
    OPC(reg) = 0x279;                               // OPREG
    TYP(reg) = ty;
    cvt = TupMakeUnary(0x291, ty, reg, loc, TupInsertBefore, sw);
    LEAF_SYM(reg)->def = cvt;
    {
        SYM* ds = LEAF_SYM(DST(cvt));
        SYM* e = ds->base;
        if (e->equivNext == 0) {
            ds->def = cvt;
        } else {
            for (; e; e = e->equivNext)
                if (e == ds || (e->offset < ds->size + ds->offset && ds->offset < e->size + e->offset))
                    e->def = cvt;
        }
    }
    asg = TupMakeUnary(0x28d, TYP(loc), loc, SRC(sw), TupInsertBefore, cvt);
    if (PogoFlag == 1) {
        TUPLE* p;
        SZPVP* vp;
        for (p = PREV(sw); p; p = PREV(p))
            if (OPC(p) == 0x2f1)
                break;
        for (vp = PogoValueProbes; vp->id != *(int*)((char*)p->u.ins.x20.probe + 8); vp = vp->next)
            ;
        TupReplaceSrc(p, SRC(p), loc);
        vp->tup = asg;
    }
    TupReplaceSrc(sw, SRC(sw), DST(cvt));
    TupChangeLeafType(DST(sw), ty);
    TYP(sw) = ty;
    before = NEXT(asg);                             // == cvt: the branches go in front of the convert
    if (sgn) {
        // selector < first case value: out of range
        k = TupAlloc(TK_ICONST);
        OPC(k) = 0x275;
        TYP(k) = TYP(loc);
        k->u.icon.value = TupFixIval(first, TYP(loc));
        cmp = TupMakeTmpCompare(0x2b6, TYP(loc), loc, k, TupInsertBefore, before);
        br = TupMakeBranch(0x2bf, 3, target, DST(cmp), cmp, TupInsertBefore, before);
        if (PogoFlag == 1)
            PogoSetSwitchBranchInfo(br);
        else if (PogoFlag == 2)
            PogoAnnotateValueBranch(br, v1, v2);
    }
    // selector > last case value: out of range
    k = TupAlloc(TK_ICONST);
    OPC(k) = 0x275;
    TYP(k) = TYP(loc);
    k->u.icon.value = TupFixIval(last, TYP(loc));
    cmp = TupMakeTmpCompare(0x2b6, TYP(loc), loc, k, TupInsertBefore, before);
    br = TupMakeBranch(0x2bf, 4, target, DST(cmp), cmp, TupInsertBefore, before);
    if (PogoFlag == 1) {
        char* rec = (char*)getmem(0, 0x50);
        *(void**)rec = PogoCurCallSite;
        *(int*)(rec + 4) = 0x13;
        br->u.ins.x20.pogo = rec;
        *(int*)(rec + 0x10) = 4;
        rec[0x15] = (char)(TYP(br) & 0xf);
        *(u16*)(rec + 0x16) |= 3;
    } else if (PogoFlag == 2) {
        PogoAnnotateValueBranch(br, v3, v4);
    }
    return sgn;
}
