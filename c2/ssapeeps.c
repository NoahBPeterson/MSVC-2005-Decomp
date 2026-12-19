// c2.dll ssapeeps.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\ssapeeps.obj): the x86-specific half of the
// SSA peepholes. SsaPeepsMd walks a function's tuples backwards and applies the shared SSA peepholes (indirect
// load / store forwarding, rematerialization, register copy, dummy-assign removal: ssapeepscommon.obj); the CleanSsa
// "Md" callbacks tell the shared "CleanSsa" value-equivalence pass (redundant load / copy removal) how to
// substitute a register or constant into an x86 instruction, whether that is worth it, and how an x86 instruction
// changes the equivalence sets. FIRST DRAFT: written from Ghidra's output and the disassembly (argument order read
// from the asm); byte matching not attempted. Status per function in ssapeeps.md. Functions in original address order.
#include "c2.h"
#include <intrin.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4703 4146 4020 4028 4029 4098 4113 4054 4055 4056 4306 4996 4715 4313 4100)

// ---- field overlays (-> il.h next to LEAFHDR / TMEM / BLOCK / SYM) ----
#define SSA_WORD(t)   ((t)->u.leaf.f0c)         // leaf +0x0c: (ordinal << 2) | tag (1 use, 2 def); instructions too
#define SSA_LVAL(t)   ((t)->u.leaf.pair)        // leaf +0x10: use -> its def leaf; def -> its instruction
#define KIND(t)     ((t)->u.h.kind)
#define KBIT(t)     (1u << KIND(t))
#define OPC(t)      ((t)->u.h.opcode)
#define NEXT(t)     ((t)->u.h.next)
#define PREV(t)     ((t)->u.ins.prev)           // INSTRHDR +0x10
#define SRC(t)      ((t)->u.instr.src)          // +0x28
#define DST(t)      ((t)->u.instr.dst)          // +0x2c
#define TYPE(t)     ((t)->u.h.type)             // +0x0a
#define TSIZE(t)    (TYPE(t) & 0xfff)
#define TCLS(t)     ((unsigned)TYPE(t) >> 12)
#define LREG(t)     ((t)->u.reg.reg)            // +0x1c
#define LSYM(t)     ((t)->u.reg.sym)            // +0x18
#define ISREF(t)    ((KBIT(t) & 0x66) != 0)     // REG, SYM, EA, INDIR: leaves with an SSA word
#define ISMEMREF(t) ((KBIT(t) & 0x60) != 0)     // EA, INDIR
#define ISFLTC(c)   ((c) == 0xd || (c) == 0xe || (c) == 0xf)
// the use vector of the definition a leaf's SSA word names
#define UV(ord)     (SsaUseVector[(unsigned)(ord) >> 2])
#define UVOF_DEF(l) UV(SSA_WORD(l))
// SSA word with the ordinal extracted as an unsigned value (the original uses shr, not sar)
#define SSA_ORD(t)  ((unsigned)SSA_WORD(t) >> 2)
#define SEQLO(t)    (*(u8*)&(t)->u.ins.seqno)   // INSTRHDR +0x1c low byte: "visited" mark in CleanSsaDependsOnRiscified
// the "plain move" opcode groups the peepholes test (OP_MOV 1, 0x11f, 0x125, 0x17f, 0x181, 0x189, 0x1fd, 0x268, 0x269)
#define IS_MOVOP(o)  ((o) == 1 || (o) == 0x125 || (o) == 0x268 || (o) == 0x189 || (o) == 0x269)
#define IS_MOVOP2(o) ((o) == 1 || (o) == 0x125 || (o) == 0x1fd || (o) == 0x189)
#define IS_MOVOP3(o) ((o) == 1 || (o) == 0x11f || (o) == 0x1fd || (o) == 0x17f || (o) == 0x181 || (o) == 0x125 || (o) == 0x189)
#define IS_MOVOP4(o) ((o) == 1 || (o) == 0x125 || (o) == 0x1fd || (o) == 0x189)
// SYM+0x24 as bytes: the offset of a REG/SYM operand inside its base register / variable
#define SYMOFF(s)   ((s)->offset)
// the register SYM &RegSym[1] (0x10d09fd0, the base of the register PpSsaMd*SubstWorthIt singles out)
#define REGSYM1     (&RegSym[1])

// ---- prototypes of this module (-> opt.h) ----

// the register `leaf` (a TK_REG operand) names, as an index into the per-register CleanSsa tables
#define REGIDX(leaf)   RegnumToCleanSsaIndex[LREG(leaf)->base->key]
#define ISPLAINREG(leaf)  (KIND(leaf) == TK_REG && LREG(leaf)->kind == SK_REG)

static __forceinline void makeSubsetInl(unsigned parent, unsigned sub, TUPLE* leaf)
{
    unsigned ps = CleanSsaDefToSet[parent];
    unsigned n = CleanSsaNumSets;
    if (ps == 0) {
        CleanSsaDefToSet[parent] = CleanSsaNumSets;
        n = CleanSsaNumSets + 1;
        ps = CleanSsaNumSets;
    }
    CleanSsaNumSets = n + 1;
    CleanSsaDefToSet[sub] = n;
    CleanSsaParentSet[n] = ps;
    if (leaf != 0) {
        TUPLE* c = TupCopy(leaf);
        NEXT(c) = CleanSsaSetData[n];
        CleanSsaSetData[n] = c;
    }
}

// 0x10ccf200: no destination of t interferes with ebp/esp/the frame registers
int __fastcall PpSsaMdCanDelete(TUPLE* t)
{
    if (TupFindDstRegInterf(t, &RegSym[5]))
        return 0;
    {
        FUNC* f = Function;
        if (TupFindDstRegInterf(t, f->paramFrameReg))
            return 0;
        return TupFindDstRegInterf(t, f->localFrameReg) == 0;
    }
}

// 0x10ccf250: the integer constant fits an 8-bit immediate (unchanged by TupFixIval at the 1-byte type)
int __fastcall PpSsaLeafIsImm8(TUPLE* leaf)
{
    if (KIND(leaf) == TK_ICONST) {
        __int64 value = leaf->u.icon.value;
        TY ty = (TYPE(leaf) & 0xf000) | 8;
        return TupFixIval(value, ty) == value;
    }
    return 0;
}

// 0x10ccf290: is substituting the constant leaf into instr worth it? (an ALU op whose first operand is the
// stack/frame register, or a shift by 1 / by an imm8 are not)
static __declspec(noinline) int __fastcall leafImm8Out(TUPLE* leaf) { return PpSsaLeafIsImm8(leaf); }
int __fastcall PpSsaMdConstSubstWorthIt(TUPLE* instr, TUPLE* leaf, TUPLE* def)
{
    TUPLE* s;
    switch (OPC(instr)) {
    case 0x2c: case 0x2d: case 0x2e: case 0x30: case 0x31: case 0x32: case 0x33: case 0x34:
        s = SRC(instr);
        if (KIND(s) == TK_REG && LREG(s)->kind == SK_REG && LREG(s)->base == REGSYM1) {
            if (leaf == s)
                return 0;
            if (leaf == NEXT(s)) {
                if (leafImm8Out(leaf))
                    return 0;
                if (UVOF_DEF(def).count == 0)
                    return 0;
            }
        }
        break;
    case 0xd:                                                   // push
        if (leafImm8Out(leaf) || UVOF_DEF(def).count == 0)
            return 0;
        return 1;
    case 0x2f:
        s = SRC(instr);
        if (leaf == NEXT(s)) {
            if (KIND(s) != TK_REG)
                return 1;
            if (KIND(leaf) == TK_ICONST && leaf->u.icon.value == 1)
                return 0;
        }
        if (KIND(s) == TK_REG && LREG(s)->kind == SK_REG && LREG(s)->base == REGSYM1) {
            if (leaf == s)
                return 0;
            if (leaf == NEXT(s) && (leafImm8Out(leaf) || UVOF_DEF(def).count == 0))
                return 0;
        }
        break;
    default:
        return 1;
    }
    return 1;
}
// 0x10ccf3d0
int __fastcall PpSsaMdSubstWorthIt(TUPLE* instr, TUPLE* leaf, TUPLE* def)
{
    if (PpSsaMdSubstPreventsTailMerge(instr, 0))
        return 0;
    if (OPC(instr) - 0x2c <= 8) {
        TUPLE* s = SRC(instr);
        if (KIND(s) == TK_REG && LREG(s)->kind == SK_REG && LREG(s)->base == REGSYM1) {
            if (leaf == s)
                return 0;
            if (leaf == NEXT(s)) {
                if (PpSsaLeafIsImm8(leaf))
                    return 0;
                if (UVOF_DEF(def).count == 0)
                    return 0;
            }
        }
    }
    return 1;
}

// 0x10ccf440: instr's result has exactly one use, a PHI (0x2a2), and every other source of the PHI is a tail-merge
// candidate for instr: then substituting into instr would block the merge. (1 in every other case, as in the original.)
int __fastcall PpSsaMdSubstPreventsTailMerge(TUPLE* instr, TUPLE* unused)
{
    TUPLE* d = DST(instr);
    TUPLE* phi;
    TUPLE* p;
    if (d != 0 && ISREF(d) && SSA_LVAL(d) != 0 && UVOF_DEF(d).count == 1) {
        phi = UVOF_DEF(d).uses[0].instr;
        if (OPC(phi) == 0x2a2) {
            for (p = SRC(phi); p != 0; p = NEXT(p)) {
                TUPLE* l = SSA_LVAL(p);
                TUPLE* x = (l != 0 && 2 == (SSA_WORD(l) & 3)) ? SSA_LVAL(l) : 0;
                if (!PpSsaIsTailMergeCand(instr, x))
                    return 1;
            }
            return 0;
        }
    }
    return 1;
}

// 0x10ccf4d0: do a and b have the same opcode and (every source of b against a's first source) match?
// (a->src does not advance in the original: a's first source is compared against each of b's)
int __fastcall PpSsaIsTailMergeCand(TUPLE* a, TUPLE* b)
{
    TUPLE* s;
    TUPLE* p;
    TUPLE* na;
    TUPLE* nb;
    if (OPC(a) == OPC(b)) {
        s = SRC(a);
        for (p = SRC(b); p != 0; p = NEXT(p)) {
            if (s == 0)
                return 0;
            if (KIND(s) == TK_REG && LREG(s)->kind == SK_REG && KIND(p) == TK_REG && LREG(p)->kind == SK_REG &&
                LREG(p)->base == LREG(s)->base)
                continue;
            if (KIND(s) == TK_ICONST && KIND(p) == TK_ICONST && s->u.icon.value == p->u.icon.value)
                continue;
            if (KIND(s) == TK_SYM && KIND(p) == TK_SYM && s->u.sym.u.sym->base == p->u.sym.u.sym->base)
                continue;
            return 0;
        }
        na = NEXT(a);
        nb = NEXT(b);
        if (na != 0 && nb != 0) {
            if (!((na->u.h.iflags & 1) && (nb->u.h.iflags & 1) && OPC(na) != OPC(nb)))
                return 1;
        }
    }
    return 0;
}

// 0x10ccf590: up to four backward sweeps of the shared SSA peepholes over the function
void __fastcall SsaPeepsMd(FUNC* f)
{
    int changed = 0;
    int pass = 0;
    int zero = 0;
    for (;;) {
        TUPLE* first = ((BLOCK*)f->fg->g.first)->first;
        TUPLE* t = ((BLOCK*)f->fg->g.last)->end->u.ins.prev;
        while (t != first) {
            TUPLE* prev = PREV(t);
            if (t->u.h.iflags & 1) {
                TUPLE* next = 0;
                if (t->u.ins.line != zero) {
                    LineOffset = t->u.ins.line;
                    LineNumber = f->baseLine + LineOffset;
                }
                if (IS_MOVOP2(OPC(t)) && KIND(DST(t)) == TK_REG &&
                    (KIND(SRC(t)) == TK_SYM || KIND(SRC(t)) == TK_INDIR) && KIND(SRC(t)) == TK_INDIR &&
                    PpSsaIndirLoad(t, &next) != zero)
                    goto done;
                if (IS_MOVOP(OPC(t)) && KIND(SRC(t)) == TK_REG &&
                    (KIND(DST(t)) == TK_SYM || KIND(DST(t)) == TK_INDIR) && KIND(DST(t)) == TK_INDIR &&
                    PpSsaIndirStore(t, &next) != zero)
                    goto done;
                if (IS_MOVOP(OPC(t)) && KIND(SRC(t)) == TK_REG &&
                    (KIND(DST(t)) == TK_SYM || KIND(DST(t)) == TK_INDIR) && KIND(DST(t)) == TK_SYM &&
                    PpSsaRematerialize(t, &next) != zero)
                    goto done;
                if (IS_MOVOP3(OPC(t)) && KIND(DST(t)) == TK_REG && KIND(SRC(t)) == TK_REG && PpSsaRegCopy(t, &next) != zero)
                    goto done;
                if (OPC(t) == 0x2b7 && PpSsaRemoveDummyAssign(t, &next) != zero)
                    goto done;
                t = prev;
                continue;
            done:
                changed = 1;
                if ((int)next != zero)
                    prev = next;
            }
            t = prev;
        }
        pass++;
        if (pass >= 4 || changed == zero)
            return;
    }
}

// 0x10ccf780: replace the memory operand leaf of t by a register that provably holds the same value (some in[i])
int __fastcall CleanSsaMdSubstMem(TUPLE* t, BLOCK* b, TUPLE* leaf, unsigned int* in)
{
    TUPLE* d;
    unsigned ord;
    int i;
    if (!MdmCanReplaceMemWithReg(t, leaf, 0))
        return 0;
    if (OPC(t) == 0x1fc || OPC(t) == 0x1fd)
        return 0;
    if (!ISREF(leaf) || (d = SSA_LVAL(leaf)) == 0 || 2 != (SSA_WORD(d) & 3) || SSA_LVAL(d) == 0)
        return 0;
    ord = SSA_ORD(d);
    if (CleanSsaDefTable[ord]->u.sym.u.sym->offset != leaf->u.sym.u.sym->offset)
        return 0;
    for (i = 0; i < 16; i++) {
        unsigned def = in[i];
        if (def != 0xffffffff && def != 0) {
            unsigned size = TSIZE(leaf);
            if (CleanSsaProveDef1Eq2(size, def, ord, 0)) {
                TUPLE* src = CleanSsaDefTable[def];
                if (MdmCanResizeRegisterToSize(LREG(src), size)) {
                    unsigned short c1 = TYPE(leaf) >> 12;
                    unsigned short c2 = TYPE(src) >> 12;
                    TUPLE* cp;
                    if ((c1 == 5) != (c2 == 5))
                        return 0;
                    if (ISFLTC(c1) != ISFLTC(c2))
                        return 0;
                    cp = TupCopy(src);
                    SSA_WORD(cp) = 0;
                    SSA_LVAL(cp) = CleanSsaDefTable[def];
                    PpSsaTupReplaceSrc(t, cp, leaf);
                    return 1;
                }
            }
        }
    }
    return 0;
}

// 0x10ccf900: replace the integer constant leaf of t by a register that provably holds it
int __fastcall CleanSsaMdSubstConst(TUPLE* t, BLOCK* b, TUPLE* leaf, unsigned int* in)
{
    int i;
    for (i = 0; i < 16; i++) {
        unsigned def = in[i];
        if (def != 0xffffffff && def != 0) {
            if (CleanSsaProveDef1EqLeaf(CleanSsaDefToSet[def], def, TSIZE(leaf), leaf)) {
                TUPLE* src = CleanSsaDefTable[def];
                if (MdmCanReplaceImmedWithReg(t, LREG(src), leaf) && PpSsaMdConstSubstWorthIt(t, leaf, src)) {
                    TUPLE* cp = TupCopy(src);
                    SSA_WORD(cp) = 0;
                    SSA_LVAL(cp) = src;
                    PpSsaTupReplaceSrc(t, cp, leaf);
                    return 1;
                }
            }
        }
    }
    return 0;
}

// 0x10ccf9a0: is t (a copy / xor-zero / load of a known value) redundant given the registers' current definitions in[]?
int __fastcall CleanSsaMdIsRedundantLoad(TUPLE* t, BLOCK* b, unsigned int* in)
{
#define op OPC(t)
    int i;
    TUPLE* dst;
    TUPLE* src;
    _ReadWriteBarrier();
    switch (op) {
    case 1:
        goto mov_reg;
    case 0x34:
        break;
    case 0x125: case 0x189:
        goto high_half;
    default:
        return 0;
    }
    {
        // xor r,r (0x34) of a register that provably already holds 0
        unsigned x;
        TUPLE* zero;
        src = SRC(t);
                if (KIND(src) != TK_REG || LREG(src)->kind != SK_REG)
                    return 0;
                if (KIND(NEXT(src)) != TK_REG || LREG(NEXT(src))->kind != SK_REG)
                    return 0;
                if (LREG(SRC(t)) != LREG(NEXT(SRC(t))))
                    return 0;
                dst = DST(t);
                if (InstrFixesPartialStall(t, LREG(dst)))
                    return 0;
                x = in[REGIDX(src)];
                if (x == 0xffffffff || x == 0)
                    return 0;
                zero = TupMakeIntConst((TYPE(dst) & 0x0fff) | 0x2000, 0);
                for (i = 0; i < 8; i++)
                    if (in[i] != 0xffffffff && in[i] != 0 &&
                        CleanSsaProveDef1EqLeaf(CleanSsaDefToSet[in[i]], x, TSIZE(DST(t)), zero))
                        break;
                if (i >= 8) {
                    TupFree(zero);
                    return 0;
                }
                TupFree(zero);
        return CleanSsaHandleRedundantLoad(t, x);
    }
mov_reg:
    // mov (op 1)
            if (IS_MOVOP3(op) && KIND(DST(t)) == TK_REG && KIND(SRC(t)) == TK_REG) {
                TUPLE* s = SRC(t);
                TUPLE* d = DST(t);
                SYM* sreg = LREG(s);
                SYM* dreg = LREG(d);
                unsigned ddef = in[REGIDX(d)];
                unsigned sdef = in[REGIDX(s)];
                if (ddef == 0xffffffff || ddef == 0 || sdef == 0xffffffff || sdef == 0)
                    return 0;
                for (i = 0; i < 8; i++) {
                    if (in[i] != 0xffffffff && in[i] != 0 && CleanSsaProveDef1Eq2(TSIZE(d), sdef, ddef, 0)) {
                        int o = CleanSsaDefTable[ddef]->u.reg.reg->offset;
                        if (dreg->offset == o && sreg->offset == o)
                            return CleanSsaHandleRedundantLoad(t, ddef);
                    }
                }
                return 0;
            }
            // mov of a constant into a register
            src = SRC(t);
            if (KIND(src) != TK_ICONST)
                return 0;
            dst = DST(t);
            if (KIND(dst) != TK_REG || LREG(dst)->kind != SK_REG)
                return 0;
            {
                unsigned ddef = in[REGIDX(dst)];
                if (ddef == 0xffffffff || ddef == 0)
                    return 0;
                for (i = 0; i < 8; i++)
                    if (in[i] != 0xffffffff && in[i] != 0 &&
                        CleanSsaProveDef1EqLeaf(CleanSsaDefToSet[in[i]], ddef, TSIZE(dst), src))
                        return CleanSsaHandleRedundantLoad(t, ddef);
                return 0;
            }
high_half:
    // op 0x125 / 0x189: reg-to-reg copy of the high half
    if (IS_MOVOP3(op) && KIND(DST(t)) == TK_REG && KIND(SRC(t)) == TK_REG) {
        TUPLE* d = DST(t);
        TUPLE* s = SRC(t);
        unsigned ddef = in[REGIDX(d)];
        unsigned sdef = in[REGIDX(s)];
        if (ddef != 0xffffffff && ddef != 0 && sdef != 0xffffffff && sdef != 0) {
            for (i = 8; i < 16; i++)
                if (in[i] != 0xffffffff && in[i] != 0 && CleanSsaProveDef1Eq2(TSIZE(d), sdef, ddef, 0))
                    return CleanSsaHandleRedundantLoad(t, ddef);
            return 0;
        }
    }
#undef op
    return 0;
}

// 0x10ccfd70: how instruction t changes the value-equivalence sets
void __fastcall CleanSsaMdUpdateSets(TUPLE* t)
{
    TUPLE* dst = DST(t);
    TUPLE* src;
    unsigned op;
    unsigned sk, skbit;
    int srcref;
    if (dst == 0)
        return;
    if (CleanSsaDependsOnRiscified(t))
        return;
    op = OPC(t);
    switch (op) {
    case 0x2b7:                                                     // opcode 0x2b7: dst = (src0 == src1)-style test
        src = SRC(t);
        if (!ISREF(dst) || SSA_LVAL(dst) == 0)
            return;
        if (KIND(src) == TK_ICONST) {
            CleanSsaMakeSubset(SSA_ORD(SSA_LVAL(NEXT(src))), (unsigned)(int)src,
                               (TUPLE*)(int)SSA_ORD(dst));
            return;
        }
        if (!ISREF(src) || SSA_LVAL(src) == 0)
            return;
        makeSubsetInl(SSA_ORD(SSA_LVAL(src)), SSA_ORD(dst), 0);
        return;
    case 0x2b8:
        if (!ISREF(dst) || SSA_LVAL(dst) == 0)
            return;
        makeSubsetInl(SSA_ORD(SSA_LVAL(NEXT(SRC(t)))), SSA_ORD(dst), 0);
        return;
    case 0x189: case 1: case 0x125:
        break;
    case 0x34:                                                      // xor r,r: the register becomes 0
        {
            TUPLE* s0;
            TUPLE* s1;
            TY ty;
            if (!ISREF(dst) || SSA_LVAL(dst) == 0)
                return;
            s0 = SRC(t);
            if (KIND(s0) != TK_REG || LREG(s0)->kind != SK_REG)
                return;
            s1 = NEXT(s0);
            if (KIND(s1) != TK_REG || LREG(s1)->kind != SK_REG)
                return;
            if (LREG(SRC(t)) != LREG(NEXT(SRC(t))))
                return;
            ty = (TYPE(dst) & 0x0fff) | 0x2000;
            CleanSsaMakeSet(TupMakeIntConst(ty, 0), SSA_ORD(dst));
            return;
        }
    default:
        return;
    }
    src = SRC(t);
    sk = KIND(src);
    skbit = 1u << sk;
    srcref = (skbit & 6) != 0;
    if (!srcref)
        srcref = (skbit & 0x60) != 0;
    if (srcref && SSA_LVAL(src) != 0) {
        SYM* a;
        SYM* bb;
        if (sk == TK_REG) {
            a = LREG(SSA_LVAL(src));
            bb = LREG(src);
        } else if (sk == TK_SYM) {
            a = SSA_LVAL(src)->u.sym.u.sym;
            bb = src->u.sym.u.sym;
        } else
            goto afterchk;
        if (bb->offset != a->offset)
            return;
    }
afterchk:
    if (IS_MOVOP3(op) && KIND(DST(t)) == TK_REG && KIND(src) == TK_REG) {
        if (!ISREF(dst) || SSA_LVAL(dst) == 0)
            return;
        if (!srcref)
            return;
        if (SSA_LVAL(src) == 0)
            return;
        CleanSsaAddToSet(SSA_ORD(SSA_LVAL(src)), SSA_ORD(dst), 0);
        return;
    }
    if (IS_MOVOP4(op) && KIND(DST(t)) == TK_REG && KIND(src) == TK_SYM) {
        if (srcref && SSA_LVAL(src) != 0) {
            unsigned ord;
            TUPLE* d;
            if (!ISREF(dst) || SSA_LVAL(dst) == 0)
                return;
            ord = SSA_ORD(SSA_LVAL(src));
            d = CleanSsaDefTable[ord];
            if (d == 0)
                return;
            if (d->u.sym.u.sym->offset != src->u.sym.u.sym->offset)
                return;
            CleanSsaAddToSet(ord, SSA_ORD(dst), 0);
            return;
        }
        goto constset;
    }
    if (IS_MOVOP(op) && KIND(src) == TK_REG && KIND(DST(t)) == TK_SYM) {
        if (ISREF(dst) && SSA_LVAL(dst) != 0) {
            if (!srcref)
                return;
            if (SSA_LVAL(src) == 0)
                return;
            CleanSsaAddToSet(SSA_ORD(SSA_LVAL(src)), SSA_ORD(dst), 0);
            return;
        }
        if (!srcref)
            return;
        if (SSA_LVAL(src) == 0)
            return;
        {
            unsigned s = SSA_ORD(SSA_LVAL(src));
            unsigned set = CleanSsaDefToSet[s];
            if (set == 0) {
                CleanSsaMakeSet(dst, s);
            } else {
                TUPLE* c = TupCopy(dst);
                NEXT(c) = CleanSsaSetData[set];
                CleanSsaSetData[set] = c;
            }
            return;
        }
    }
    if (KIND(src) != TK_ICONST)
        return;
constset:
    if (!ISREF(dst) || SSA_LVAL(dst) == 0)
        return;
    CleanSsaMakeSet(src, SSA_ORD(dst));
}

// 0x10cd0200: does t read a value that depends on a "riscified" load (a load split by the x86 expansion)? Marks t
// (and its defining instruction) when so. Byte +0x1c of an instruction doubles as the "visited" flag
int __fastcall CleanSsaDependsOnRiscified(TUPLE* t)
{
    TUPLE* s;
    SEQLO(t) = 1;
    if (!(t->u.h.iflags & 4) && OPC(t) != 0x2a2)
        goto normal;
depends:
    CleanSsaMarkDependsOnRiscified(t);
    return 1;
normal:
    for (s = SRC(t); s != 0; s = NEXT(s)) {
        if (ISREF(s) && SSA_LVAL(s) != 0) {
            TUPLE* ins = SSA_LVAL(SSA_LVAL(s));
            if (SEQLO(ins) == 0) {
                CleanSsaMarkDependsOnRiscified(t);
                if (ins->u.h.iflags & 1)
                    CleanSsaMarkDependsOnRiscified(ins);
                return 1;
            }
            if (SbvTestBit(CleanSsaDefDependsOnRiscifiedLoadBv, SSA_ORD(SSA_LVAL(s))))
                goto depends;
        }
    }
    return 0;
}

// 0x10cd02a0: every destination definition of t depends on a riscified load
void __fastcall CleanSsaMarkDependsOnRiscified(TUPLE* t)
{
    TUPLE* d;
    for (d = DST(t); d != 0; d = NEXT(d)) {
        if (ISREF(d) && SSA_LVAL(d) != 0) {
            unsigned n = SSA_ORD(d);
            SBVNODE* p = SbvGetOrAddNode(CleanSsaDefDependsOnRiscifiedLoadBv, n);
            p->bits |= BIT_masks[n & 63];
        }
    }
}
