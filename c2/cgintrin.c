// c2.dll cgintrin.obj (F:\SP\vctools\compiler\utc\src\P2\x86\cgintrin.c): intrinsic expansion.
// FIRST DRAFT: every function is written from Ghidra's output and spot-checked disassembly; many bodies are condensed or
// skeletons (marked in the comments). Status per function in cgintrin.md. Functions in original address order.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189)
#define ICE_FILE C2_SRCDIR L"x86\\cgintrin.c"     // ICE(line): the original cgintrin.c's line numbers

// ---- il.h: TINTRIN overlay (the two halves of f34 are separate fields) ----

#define INTR(t) ((TINTRIN2*)&(t)->u.intrin)
// ---- helpers local to this file (accessors for the shared tuple layout) ----
#define SRC(t)  ((t)->u.instr.src)
#define DST(t)  ((t)->u.instr.dst)
#define NEXT(t) ((t)->u.h.next)
#define OPC(t)  ((t)->u.h.opcode)
#define KIND(t) ((t)->u.h.kind)
#define TYP(t)  ((t)->u.h.type)
#define ISREGSYM(l) (KIND(l) == TK_REG || KIND(l) == TK_SYM)
#define LDEF(l) ((l)->u.reg.sym->def)
#define LVAL(l) (SRC(LDEF(l)))
// Opcodes not in the OP enum of il.h
#define OPASSUME_x298 0x298

// ---- local helpers: allocation idioms LTCG inlined (il.h/tuple.h candidates) ----
// register leaf of type ty on sym, physical register reg (TupMakeReg without the opcode argument)
__forceinline static int log2_inl(unsigned n)
{
    int k = 0;
    while ((n >>= 1) != 0)
        k++;
    return k;
}

static __forceinline void SetSymDef(SYM* s, TUPLE* def)
{
    if (s->base->equivNext == 0)
        s->def = def;
    else
        SymSetSyDef(s, def);
}

static TUPLE* NewRegLeaf(TY ty, SYM* sym, SYM* reg)
{
    TUPLE* r = TupAlloc(TK_REG);
    OPC(r) = OPREG;
    TYP(r) = ty;
    r->u.reg.sym = sym;
    r->u.reg.reg = reg;
    return r;
}

// an OPSIDEEFFECT instruction tuple of type ty carrying the current line (not linked into the stream)
static TUPLE* NewSideEffect(TY ty)
{
    TUPLE* t = TupAlloc(TK_INSTR);
    t->u.h.iflags |= 1;
    t->u.ins.line = (u16)LineOffset;
    OPC(t) = OPSIDEEFFECT;
    TYP(t) = ty;
    return t;
}

// CgiRemoveEspUse's pattern: turn an OPARG/OPMBARG def into a plain mov by dropping its esp (RegSym[5]) source leaf
// and its dst, then re-attaching the dst
static void ArgToRegDef(TUPLE* def)
{
    TUPLE* d = DST(def);
    TUPLE* l;

    OPC(def) = OP_MOV;
    TupRemoveDst(def, d);
    for (l = SRC(def); l != 0; l = NEXT(l))
        if (KIND(l) == TK_REG && l->u.reg.reg == &RegSym[5])
            break;
    TupRemoveSrc(def, l);
    TupAppendDst(def, d);
}
#define MODFLAGS450 (*(u32*)((u8*)Module + 0x450))   // il.h: MODULE.flags450 (not yet a named field)

#define ICE_AT_MISC(line) C2_ICE(C2_SRCDIR L"misc.c", line)   // c2.h: ICEs raised from misc.obj's inlined helpers (lines 0x17b0, 0x17bf)
#define ISKIND_LEAF(l) ((1u << KIND(l)) & TK_LEAF_MASK)
// the accumulator (al/ax/eax) for an access of `bits` bits
static SYM* AccumulatorFor(int bits) { return &RegSym[1]; }

// sym.obj SymSetSyDef 10bf0060 as LTCG inlined it: the def of s and of every overlapping member of its equivalence class
__forceinline static void SymSetSyDefInl(SYM* s, TUPLE* def)
{
    SYM* m = s->base;

    if (m->equivNext == 0) {
        s->def = def;
        return;
    }
    for (; m; m = m->equivNext)
        if (m == s || (m->offset < s->size + s->offset && s->offset < m->size + m->offset))
            m->def = def;
}

// ---- forward declarations of this module (prototypes of the definitions below) ----

// NOINL: brackets of functions whose original keeps every callee out of line (our probe has fewer call sites).
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

// 0x10c0ba70 regs: t (param_1) unused; call tuple edx. Removes the constant 3rd-argument tmp `arg` and its OPASSIGN.
NOINL
void __fastcall CgiRemoveConstArg(TUPLE* t, TUPLE* arg)
{
    TUPLE* def = LDEF(arg);
    TupRemoveSrc(t, arg);
    def->u.ins.prev->u.h.next = def->u.h.next;
    def->u.h.next->u.ins.prev = def->u.ins.prev;
    TupFree(def);
}
INL

// 0x10c0baa0 regs: t edx. 1 = the two memory operands cannot be proven apart (ItfPartialInterf)
int __fastcall blkmovOverlap(TUPLE* t)
{
    if (INTR(t)->w36 == 0) {
        TUPLE* a;
        TUPLE* b;
        // first address operand of the first arg (kind 0xc = SYMSET: the first one in the dst list)
        a = 0;
        for (b = NEXT(NEXT(NEXT(SRC(t)))); b != 0; b = NEXT(b))
            if (KIND(b) == TK_SYMSET) { a = b; break; }
        for (b = DST(t); b != 0; b = NEXT(b)) {
            if (KIND(b) == TK_SYMSET) {
                if (a == 0)
                    return 1;
                return ItfPartialInterf(a, b);
            }
        }
    }
    return 1;
}

// 0x10c0bb00 regs: t edx, intrin bx. Turns _memcpy/_memset-like block intrinsics into real calls when small
// blocks are not better inline. Returns the call or 0.
TUPLE* __fastcall generateCall(TUPLE* t, unsigned short intrin, int unused)
{
    int allow = 1;                  // bVar1 (ebp)
    unsigned bytes;
    TUPLE* sizeLeaf;

    if (LibSrchFlg == 0 && (Module->flags454 & 0x80) && (intrin == 0x97 || intrin == 0x96))
        allow = 0;
    if ((intrin != 0x97 && intrin != 0x96) ||
        ((short)(INTR(t)->w34) <= 1 && (intrin != 0x96 || blkmovOverlap(t) == 0))) {
        // never expand _memcpy inside _memcpy itself, nor _memset inside _memset
        switch (intrin) {
        case 0x97:
            if (strcmp(Entry->name, "_memset") == 0)
                return 0;
            break;
        case 0x96:
            if (strcmp(Entry->name, "_memcpy") == 0)       // repe cmpsb of 8 bytes
                return 0;
            break;
        }
        {
            unsigned doubleCost = (intrin == 0x97 || intrin == 0xad) ? 1 : 0;
            // third argument value (the byte count)
            sizeLeaf = LVAL(NEXT(NEXT(SRC(t))));
            bytes = 0;
            if (KIND(sizeLeaf) == TK_ICONST)
                bytes = sizeLeaf->u.icon.value & 0xffffffff;
            if (allow && (bytes == 0 || (int)(((bytes >> 1) & 1) + (bytes >> 2) + (bytes & 1)) > (int)((doubleCost != 0) * 4 + 6)))
                return intrinsicToCall(t);
        }
    }
    return 0;
}

// 0x10c0bc30 regs: t = instr, reg esi; adds a side-effect tmp (fp, type 0x5008) to the src list of `use`
void __fastcall addSrcTmpViaSideEffect(TUPLE* t, unsigned short unused, unsigned long reg)
{
    TUPLE* se = TupAlloc(TK_EHINSTR);
    SYM* tmp;
    TUPLE* r;

    se->u.h.iflags |= 1;
    OPC(se) = OPSIDEEFFECT;
    TYP(se) = 0x5008;
    se->u.ins.line = LineOffset;
    tmp = SymMakeTmpReg(0x5008);
    r = TupAlloc(TK_REG);
    OPC(r) = OPREG;
    TYP(r) = 0x5008;
    r->u.reg.sym = tmp;
    r->u.reg.reg = tmp;
    TupAppendDst(se, r);
    r->u.reg.sym->def = se;
    // insert se before t
    se->u.ins.prev = t->u.ins.prev;
    t->u.ins.prev = se;
    se->u.h.next = t;
    se->u.ins.prev->u.h.next = se;
    r->u.reg.reg = &RegSym[reg];
    DST(r->u.reg.sym->def)->u.reg.reg = &RegSym[reg];       // the dst leaf of the side effect
    TupAppendSrc(t, r);
}

// 0x10c0bcd0 regs: t = instr
void __fastcall addDstTmpViaSideEffect(TUPLE* t, unsigned short unused, unsigned long reg)
{
    TUPLE* se = TupAlloc(TK_EHINSTR);
    SYM* tmp;
    TUPLE* r;

    se->u.h.iflags |= 1;
    OPC(se) = OPSIDEEFFECT;
    TYP(se) = 0x5008;
    se->u.ins.line = LineOffset;
    tmp = SymMakeTmpReg(0x5008);
    r = TupAlloc(TK_REG);
    OPC(r) = OPREG;
    TYP(r) = 0x5008;
    r->u.reg.sym = tmp;
    r->u.reg.reg = tmp;
    TupAppendSrc(se, r);
    se->u.h.next = t->u.h.next;
    t->u.h.next = se;
    se->u.ins.prev = t;
    se->u.h.next->u.ins.prev = se;
    r->u.reg.reg = &RegSym[0x20];      // DAT_10d0ab70: the x87 top-of-stack register
    r->u.reg.sym->def = t;
    TupAppendDst(t, r);
}

// 0x10c0bd60 regs: t edx(param_3), opcode ... Replaces `t` by a unary instr with opcode `opc` that keeps its source
TUPLE* __fastcall intrinsicOpcodeWithGFx(TUPLE* t, unsigned long opc)
{
    u8 srcFlags = SRC(t)->u.leaf.lflags2;    // byte +0x15 of the first source (bit 4 is carried over)
    TUPLE* dst = DST(t);
    TUPLE* n = TupMakeUnary(opc, TYP(t), dst, SRC(t), 0, 0);
    TUPLE* v;

    SRC(n)->u.leaf.lflags2 ^= (((srcFlags >> 4) & 1) << 4 ^ SRC(n)->u.leaf.lflags2) & 0x10;
    if (KIND(dst) == TK_REG && (v = (TUPLE*)dst->u.reg.sym, ((SYM*)v)->kind == SK_TMP) && ((SYM*)v)->def != 0) {
        if (((SYM*)v)->base->equivNext == 0)
            ((SYM*)v)->def = n;
        else
            SymSetSyDef((SYM*)v, n);
    }
    // replace t by n in the stream: TupInsertBefore(t, n) + TupRemove(t), inlined
    {
        TUPLE* prev = t->u.ins.prev;
        n->u.ins.prev = prev;
        t->u.ins.prev = n;
        n->u.h.next = t;
        prev->u.h.next = n;
        n->u.h.next = t->u.h.next;
        t->u.h.next->u.ins.prev = n;
    }
    TupFree(t);
    return n;
}

// 0x10c0be10 regs: reg ecx, leaf edx, instr esi. Pins the def tmp of `leaf` to hardware register `reg`
NOINL
void __fastcall setSrcAndDefReg(unsigned long reg, TUPLE* leaf, TUPLE* instr)
{
    TUPLE* def = LDEF(leaf);

    leaf->u.reg.reg = &RegSym[reg];
    DST(def)->u.reg.reg = &RegSym[reg];
    // move def (the tmp's assignment) right before `instr`: TupUnlink(def) (10bf0e70) then TupInsertBefore
    if (def->u.ins.prev != 0)
        def->u.ins.prev->u.h.next = def->u.h.next;
    if (def->u.h.next != 0)
        def->u.h.next->u.ins.prev = def->u.ins.prev;
    def->u.ins.prev = 0;
    def->u.h.next = 0;
    def->u.ins.prev = instr->u.ins.prev;
    instr->u.ins.prev = def;
    def->u.h.next = instr;
    def->u.ins.prev->u.h.next = def;
}
INL

// 0x10c0be60 regs: t = param_1, allowCall = param_2. The intrinsic dispatcher: expands OPINTRINSIC tuple `t`
// (intrin number at +0x30) to machine code / calls. Returns the replacement tuple (t itself, retyped OPILLEGAL,
// when the expansion was done in place).
TUPLE* __fastcall gen_intrin(TUPLE* t, int allowCall)
{
    unsigned short intrin = INTR(t)->intrin;
    TUPLE* a[8];                    // local_24: the argument leaves (src list up to the SYMSET)
    TUPLE* tmp;
    TUPLE* l;
    TUPLE* n;
    TUPLE* v;
    TUPLE* leaf;
    int isMemset = 0;               // local_30
    unsigned attr;
    unsigned lenTmp;
    int i;
    unsigned u;

    // strcmp against a constant string: turn it into a memcmp with a known length
    if (Globopt_flag != 0 && FWvmSafe == 0 && intrin == 0xa5 && SRC(t) != 0) {
        for (l = SRC(t); l != NEXT(SRC(t)); l = NEXT(l)) {
            TUPLE* val = LVAL(l);
            if (KIND(val) == TK_DATAADDR && (val->u.sym.u.sym->fl7 & 0x80) && val->u.sym.u.sym->ssr != 0) {
                unsigned long len;
                if (GetCachedString((SYM*)val->u.sym.u.sym->ssr, 0, &len) != 0) {
                    INTR(t)->w36 = 1;
                    n = TupMakeTmpUnary(OPARG, 0x1004, TupMakeIntConst(0x1004, len), TupInsertBefore, t);
                    INTR(t)->intrin = intrin = 0xaa;
                    leaf = DST(n);
                    if (NEXT(NEXT(SRC(t))) == 0)
                        TupAppendSrc(t, leaf);
                    else
                        TupInsertBeforeSrc(t, NEXT(NEXT(SRC(t))), leaf);
                    break;
                }
            }
            if (NEXT(l) == 0)
                break;
        }
    }

    // ---- early dispatch on the intrinsic number (SSE expansions, calls to library helpers, ...) ----
    if (intrin < 0x211) {
        if (intrin == 0x210)
            return CgiExpandKNISetCSR(t);
        if (intrin > 0xe8) {
            if (intrin == 0x20b)
                return CgiExpandMMPrefetch(t);
            if (intrin == 0x20f)
                return CgiExpandKNIGetCSR(t);
            goto libm_check;
        }
        if (intrin == 0xe8)
            goto floor_case;
        switch (intrin) {
        case 0x10: case 0x11:
            if ((TYP(t) & 0xf000) == 0xe000)
                return CgiExpandAbs(t);
            break;
        default:
            goto libm_check;
        case 0x5c: case 0x5d:
            if ((TYP(t) & 0xf000) == 0xe000)
                return CgiExpandSqrt(t);
            break;
        case 0xc4:
        floor_case:
            if (Globopt_flag != 0 && FWvmSafe == 0 && (TYP(t) & 0xf000) == 0xe000)
                return CgiSseExpandFloor(t);
            goto to_call;
        }
    } else {
        if (intrin < 0x6fa) {
            if (intrin == 0x6f9)
                goto to_call;
            if (intrin > 0x239) {
                if (intrin < 0x23c)
                    return CgiExpandMMPrefetch(t);
                if (intrin == 0x5fd)
                    goto to_call;
            }
        } else {
            if (intrin == 0x6fd)
                return CgiOverflowCheck(t);
            if (intrin == 0x6fe)
                { CgiAdjustThis(t); return 0; }
        }
    libm_check:
        if (KIND(t) == TK_INTRINSIC) {
            if ((TYP(t) & 0xf000) == 0xe000 && (TYP(t) & 0xfff) < 9 && SseGetLibmFuncName(INTR(t)->intrin) != 0) {
            to_call:
                return intrinsicToCall(t);
            }
        }
    }

    switch (intrin) {
    case 0x96: case 0xac:
        l = NEXT(SRC(t));
        if (l != 0 && ((1u << KIND(l)) & 6) != 0 && LDEF(l) != 0 && KIND(SRC(LDEF(l))) == TK_ICONST && NEXT(l) != 0) {
            leaf = NEXT(l);
            if (((1u << KIND(leaf)) & 6) != 0 && LDEF(leaf) != 0 && KIND(SRC(LDEF(leaf))) == TK_ICONST)
                CgiRemoveConstArg(t, leaf);
        }
        // fall through
    case 0x97: case 0xad:
        leaf = NEXT(NEXT(SRC(t)));
        MscMemCpyWarning(t, LVAL(leaf));
        if (leaf != 0 && ((1u << KIND(leaf)) & 6) != 0 && LDEF(leaf) != 0 && KIND(SRC(LDEF(leaf))) == TK_ICONST)
            CgiRemoveConstArg(t, leaf);
        if (allowCall != 0 && (n = generateCall(t, intrin, 0)) != 0)
            return n;
    }

    attr = Intrin_attrs[intrin].flags;
    if ((attr & 0xb) == 0 && (attr & 0x1100000) == 0) {
        IntrinRegarg(t);
        LoLowerArgs(t);
        i = 0;
        for (l = SRC(t); l != 0 && KIND(l) != TK_SYMSET; l = NEXT(l))
            a[i++] = l;
    }

    if (intrin < 0x11e) {
        if (intrin > 0x11a)
            goto locked;
        switch (intrin) {
        case 0xd: case 0xe: case 0xf:
            return CgiExpandIABS(t, a);
        case 0x97:
            isMemset = 1;
            // fall through
        case 0x96:
            do_blkmov(t, a, INTR(t)->w34, isMemset, 0);
            goto done;
        case 0x9f: case 0xa0: case 0xa1: case 0xa2:
        arith_op:
            n = TupMakeBinary(LfInumToOp(TYP(t)), TYP(t), LVAL(a[0]), LVAL(a[1]), 0, TupInsertAfter, t);
            // (dst, src1, src2 as read from the two argument tmps)
            if (KIND(DST(t)) == TK_REG && DST(t)->u.reg.sym->kind == SK_TMP && DST(t)->u.reg.sym->def != 0) {
                SYM* s = DST(t)->u.reg.sym;
                if (s->base->equivNext == 0) {
                    s->def = n;
                    MscUnlinkAndFreeArgs(t);
                    goto done;
                }
                SymSetSyDef(s, n);
            }
            MscUnlinkAndFreeArgs(t);
            goto done;
        case 0xa5:
            do_strcmp(t, a, 0);
            goto done;
        case 0xa6:
            do_strcat(t, a, 0);
            goto done;
        case 0xa7:
            n = do_strlen2(t, a[0], a, 0, 0, 0, 1);
            n = TupMakeUnary(OPASSIGN, TYP(DST(t)), DST(t), n, TupInsertAfter, t);
            if (((1u << KIND(DST(t))) & 6) != 0 && DST(t)->u.reg.sym->def != 0) {
                if (DST(t)->u.reg.sym->base->equivNext == 0)
                    DST(t)->u.reg.sym->def = n;
                else
                    SymSetSyDef(DST(t)->u.reg.sym, n);
            }
            goto done;
        case 0xa8: case 0xaf: case 0xe0:
        inp_case:
            CgiExpandINP(t, a);
            goto done;
        case 0xa9: case 0xb0: case 0xe1:
        outp_case:
            CgiExpandOUTP(t, a);
            goto done;
        case 0xaa:
            do_memcmp(t);
            goto done;
        case 0xac:
            do_blkmov(t, a, 1, 0, 0);
            goto done;
        case 0xad:
            do_blkmov(t, a, 1, 1, 0);
            goto done;
        case 0xb1: case 0xb2:
            n = TupMakeInstrNoSrc(intrin != 0xb1 ? 0xb2 : 0x9c, 0x9000, TupMakePhysReg(0x75, 0x9000), TupInsertAfter, t);
            if (Globopt_flag != 0 && FWvmSafe == 0) {
                TupAppendSrc(n, TupMakeSymSet(MscGetSrcPasIndex(t)));
                TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
            }
            MscUnlinkAndFreeArgs(t);
            goto done;
        case 0xd7: case 0xd9: case 0xda:
        seh_case:
            return gen_seh(t);
        case 0xd8:
            return do_alloca(t);
        case 0xdb:
            return CgiExpandSETJMP(t, a);
        case 0xdc: {
            // __alloca-like pair: copy the argument and build [tmp] stores (cgintrin.c:0x3c9)
            unsigned pas;
            TUPLE* base;
            TUPLE* sz;
            if (!(((1u << KIND(SRC(t))) & 6) != 0 && SRC(t)->u.reg.sym->def != 0))
                ICE(0x3c9);
            pas = (Globopt_flag == 0 || FWvmSafe != 0) ? 0 : MscGetSrcPasIndex(t);
            base = TupMakeTmpVar(0x1004);
            TupUseLeaf(SRC(t));
            n = TupMakeUnary(OPASSIGN, 0x1004, base, TupUseLeaf(SRC(t)), TupInsertBefore, t);
            if (DST(t) != 0 && KIND(DST(t)) != TK_SYMSET) {
                TUPLE* ind = TupMakeIndir(OPBASED, 0x1004, 0, 0, DST(TupMakeTmpUnary(OPARG, 0x1004, TupUseLeaf(base), TupInsertBefore, t)), 0, pas, 0xff);
                n = TupMakeUnaryNoDst(OPASSIGN, 0x1004, DST(TupMakeTmpUnary(OPARG, 0x1004, TupUseLeaf(ind), TupInsertBefore, t)), TupInsertBefore, t);
                n->u.instr.dst = DST(t);
                DST(t) = 0;
                for (l = DST(n); l != 0; l = NEXT(l))
                    if (((1u << KIND(l)) & 6) != 0 && l->u.reg.sym->def != 0) {
                        if (l->u.reg.sym->base->equivNext == 0)
                            l->u.reg.sym->def = n;
                        else
                            SymSetSyDef(l->u.reg.sym, n);
                    }
            }
            // aligned size = round up the constant size to 4
            {
                int size = LVAL(SRC(t))->u.icon.value & 0xffffffff;       // the first argument's constant
                int rsize = size + (-size & 3);
                TUPLE* ea = DST(TupMakeTmpUnary(OPARG, 0x1004, TupUseLeaf(base), TupInsertBefore, t));
                TUPLE* sum = LoLegalizeTuple(TupMakeTmpBinary(OPADD, 0x1004, TupUseLeaf(ea), TupMakeIntConst(0x1004, rsize), TupInsertBefore, t));
                TUPLE* ind2 = TupMakeIndir(OPBASED, 0x1004, 0, 0, DST(TupMakeTmpUnary(OPARG, 0x1004, TupUseLeaf(DST(sum)), TupInsertBefore, t)), 0, pas, 0xff);
                n = TupMakeUnary(OPASSIGN, 0x1004, TupUseLeaf(DST(sum)), TupUseLeaf(ind2), TupInsertBefore, t);
            }
            // drop the original argument tmps
            l = SRC(t);
            TupRemove(LDEF(l)); l = NEXT(l);
            TupRemove(LDEF(l)); l = NEXT(l);
            TupRemove(LDEF(l)); l = NEXT(l);
            TupRemove(LDEF(l)); l = NEXT(l);
            if (l != 0 && KIND(l) != TK_SYMSET) {
                if (LDEF(l)->u.instr.src->u.reg.sym->def != 0)
                    TupRemove(LVAL(l));
                TupRemove(LDEF(l));
            }
            TupRemove(t);
            return n;
        }
        case 0xdd: {
            TUPLE* sum;
            if (!(((1u << KIND(SRC(t))) & 6) != 0 && SRC(t)->u.reg.sym->def != 0))
                ICE(0x36c);
            TupUseLeaf(SRC(t));
            tmp = DST(TupMakeTmpUnary(OPARG, 0x1004, TupUseLeaf(SRC(t)), TupInsertBefore, t));
            {
                int size = LVAL(NEXT(SRC(t)))->u.icon.value & 0xffffffff;
                int rsize = size + (-size & 3);
                sum = LoLegalizeTuple(TupMakeTmpBinary(OPADD, 0x1004, TupUseLeaf(tmp), TupMakeIntConst(0x1004, rsize), TupInsertBefore, t));
            }
            if (((1u << KIND(SRC(t))) & 6) != 0 && SRC(t)->u.reg.sym->def != 0) {
                u64 pas;
                if (SRC(t)->u.reg.sym->def->u.instr.src->u.h.kind != TK_FCONST)
                    tmp = DST(TupMakeTmpUnary(OPARG, 0x1004, TupUseLeaf(SRC(t)), TupInsertBefore, t));
                pas = (Globopt_flag == 0 || FWvmSafe != 0) ? 0 : MscGetDstPasIndex(t);
                n = TupMakeUnary(OPASSIGN, 0x1004, TupMakeIndir(OPBASED, 0x1004, 0, 0, TupUseLeaf(DST(sum)), 0, (unsigned)pas, 0xff),
                                 TupUseLeaf(DST(sum)), TupInsertBefore, t);
                l = SRC(t);
                TupRemove(LDEF(l)); l = NEXT(l);
                TupRemove(LDEF(l)); l = NEXT(l);
                TupRemove(LDEF(l)); l = NEXT(l);
                TupRemove(LDEF(l)); l = NEXT(l);
                TupRemove(LDEF(l)); l = NEXT(l);
                if (l != 0 && KIND(l) != TK_SYMSET) {
                    if (LDEF(l)->u.instr.src->u.reg.sym->def != 0)
                        TupRemove(LVAL(l));
                    TupRemove(LDEF(l));
                }
                TupRemove(t);
                return n;
            }
            ICE(0x37b);
        }
        case 0xde:
            CgiExpandMBALLO(t, a);
            goto done;
        case 0xdf:
            return CgiExpandMBARG(t, a);
        case 0xe5:
        retaddr_case:
            if ((Function->flags2 & 0x10) == 0) {
                SSR* s = newnametab(Symtab0, iltype(TYP(t)), TYP(t) & 0xfff, 3, 0, 1, 0, 0);
                ReturnAddr = s;
                s->name = "__$ReturnAddr";
                s->offset = 4;
                SymMakeUserVar(s)->fl6 |= 4;
                SymMakeUserVar(s)->fl5 |= 0x20;
            }
            if (INTR(t)->intrin == 0xe5)
                v = TupMakeUserVar(ReturnAddr);
            else
                v = TupMakeDataAddr(OPLOCAL + 0, SymMakeUserVar(ReturnAddr));
            n = TupMakeUnary(OPASSIGN, TYP(DST(t)), DST(t), v, TupInsertAfter, t);
            if (KIND(DST(t)) == TK_REG && DST(t)->u.reg.sym->kind == SK_TMP && DST(t)->u.reg.sym->def != 0) {
                if (DST(t)->u.reg.sym->base->equivNext == 0) {
                    DST(t)->u.reg.sym->def = n;
                    Function->flags2 |= 0x10;
                    goto done;
                }
                SymSetSyDef(DST(t)->u.reg.sym, n);
            }
            Function->flags2 |= 0x10;
            goto done;
        }
        goto generic;
    }

    if (intrin < 0x325) {
        if (intrin == 0x324) {
            n = TupMakeInstr(0x17a, TYP(t), TupInsertBefore, t);
            TupAppendDst(n, TupMakeSymSet(1));
            goto done;
        }
        if (intrin - 0x13e < 0xe9) {
            switch (intrin) {
            case 0x13e: case 0x13f: case 0x14b:
            locked:
                CgiExpandLocked(t, a);
                OPC(t) = OPILLEGAL;
                return t;
            case 0x153:
                goto retaddr_case;
            case 0x177:
                n = TupMakeInstr(0x72, TYP(t), TupInsertBefore, t);
                if ((TYP(a[0]) >> 12) == 6 || (TYP(a[0]) >> 12) == 7)
                    v = TupMakeUnary(OPMBASSIGN, TYP(a[0]), DST(n), LVAL(a[0]), TupInsertAfter, n);
                else
                    v = TupMakeUnary(OPASSIGN, TYP(a[0]), DST(n), LVAL(a[0]), TupInsertAfter, n);
                if (KIND(DST(v)) == TK_REG && DST(v)->u.reg.sym->kind == SK_TMP && DST(v)->u.reg.sym->def != 0) {
                    if (DST(v)->u.reg.sym->base->equivNext == 0)
                        DST(v)->u.reg.sym->def = v;
                    else
                        SymSetSyDef(DST(v)->u.reg.sym, v);
                }
                if (((1u << KIND(SRC(v))) & 6) != 0 && SRC(v)->u.reg.sym->def != 0)
                    SduRemoveTuple(v);
                MscUnlinkAndFreeArgs(t);
                goto done;
            case 0x17f:
                TupMakeInstr(0xe5, TYP(t), TupInsertAfter, t);
                goto done;
            case 0x20e:
                n = TupMakeInstr(0x138, TYP(t), TupInsertBefore, t);
            symset_src:
                TupAppendSrc(n, TupMakeSymSet(1));
                goto done;
            case 0x218: case 0x219:
            case_218:
                Function->flags |= 0x10000000;
                n = TupMakeUnaryNoDst(OPASSUME + 0x9, TYP(t), TupMakeIntConst(0x1004, 0), TupInsertBefore, t);
                n->u.ins.line = t->u.ins.line;
                if (DST(t) != 0) {
                    TupUnlinkDst(t, DST(t));
                    TupAppendDst(n, DST(t));
                }
                if (SRC(t) != 0) {
                    TupUnlinkSrc(t, SRC(t));
                    TupAppendSrc(n, SRC(t));
                    goto done;
                }
                goto mm_done;
            case 0x21f:
                v = (TUPLE*)3;
            const_dst:
                n = TupMakeUnaryNoDst(OPASSIGN, 0x8000, TupMakeIntConst(0x1004, (int)v), TupInsertAfter, t);
                TupAppendDst(n, TupMakePhysReg(0x75, 0x9000));
                goto done;
            case 0x221: {
                if (!(((1u << KIND(SRC(t))) & 6) != 0 && SRC(t)->u.reg.sym->def != 0))
                    ICE(0x436);
                if (SRC(t)->u.reg.sym->def->u.instr.src->u.h.kind != TK_ICONST)
                    tmp = DST(TupMakeTmpUnary(OPARG, 0x1004, TupUseLeaf(SRC(t)), TupInsertBefore, t));
                if (Globopt_flag != 0 && FWvmSafe == 0)
                    MscGetDstPasIndex(t);
                n = TupMakeUnary(OPASSIGN, 0x1004, TupMakeIndir(OPBASED, 0x1004, 0, 0, TupUseLeaf(tmp), 0, 0, 0xff), TupMakeIntConst(0x1004, 0), TupInsertBefore, t);
                l = SRC(t);
                TupRemove(LDEF(l));
                if (NEXT(l) != 0 && KIND(NEXT(l)) != TK_SYMSET) {
                    if (LDEF(NEXT(l))->u.instr.src->u.reg.sym->def != 0)
                        TupRemove(LVAL(NEXT(l)));
                    TupRemove(LDEF(NEXT(l)));
                }
                TupRemove(t);
                return n;
            }
            case 0x226:
                TupMakeInstr(0x146, TYP(t), TupInsertAfter, t);
                goto done;
            }
        }
    } else if (intrin < 0x4a9) {
        if (intrin == 0x4a8) {
            CgiReadWriteFS(t, a, 0x2001, 0);
            goto done;
        }
        if (intrin - 0x325 < 0xe8) {
            unsigned char x = (intrin < 0x325 + 0xe8) ? 0 : 0;        // BYTE_10c0e093 table: per-intrinsic constant
            (void)x;
            switch (intrin) {
            case 0x325:
                n = TupMakeInstr(0x17d, TYP(t), TupInsertBefore, t);
                TupAppendDst(n, TupMakeSymSet(1));
                goto symset_src;
            case 0x327:
                goto case_218;
            case 0x329: case 0x32b: case 0x345:
                goto locked_logical;
            case 0x332: CgiReadCR(t, 0x37); goto done;
            case 0x333: CgiReadCR(t, 0x38); goto done;
            case 0x334: CgiReadCR(t, 0x39); goto done;
            case 0x335: CgiReadCR(t, 0x3a); goto done;
            case 0x336: CgiReadCR(t, 0x3b); goto done;
            case 0x337: CgiWriteCR(t, 0x37); goto done;
            case 0x338: CgiWriteCR(t, 0x39); goto done;
            case 0x339: CgiWriteCR(t, 0x3a); goto done;
            case 0x33a: CgiWriteCR(t, 0x3b); goto done;
            case 0x33b:
                TupMakeInstr(0xdc, TYP(t), TupInsertBefore, t);
                MscUnlinkAndFreeArgs(t);
                goto done;
            case 0x33c: CgiExpandInvlpg(t); goto done;
            case 0x33e: CgiExpandWriteMsr(t); goto done;
            case 0x341: CgiMovs(t, 0x2001); goto done;
            case 0x342: CgiMovs(t, 0x2002); goto done;
            case 0x343: CgiMovs(t, 0x2004); goto done;
            case 0x347: case 0x348: case 0x349:
                CgiExpandBswap(t);
                goto done;
            case 0x34d:
                do_strcmp(t, a, 1);
                goto done;
            case 0x34e:
                do_strcat(t, a, 1);
                goto done;
            case 0x34f:
                n = do_strlen2(t, a[0], a, 0, 1, 1, 1);
                n = TupMakeUnary(OPASSIGN, TYP(DST(t)), DST(t), n, TupInsertAfter, t);
                if (((1u << KIND(DST(t))) & 6) != 0 && DST(t)->u.reg.sym->def != 0) {
                    if (DST(t)->u.reg.sym->base->equivNext == 0)
                        DST(t)->u.reg.sym->def = n;
                    else
                        SymSetSyDef(DST(t)->u.reg.sym, n);
                    goto done;
                }
                goto mm_done;
            case 0x3ea: CgiSimpleIntrinsicMemoryBarrier(t, 0x8000, 0xa9); goto done;
            case 0x3eb: CgiSimpleIntrinsicMemoryBarrier(t, 0x2001, 0xa2); goto done;
            case 0x405: goto inp_case;
            case 0x406: goto outp_case;
            case 0x407: CgiExpandREP_INOUT(t, 0x2001, a, 0x1c5); goto done;
            case 0x408: CgiExpandREP_INOUT(t, 0x2002, a, 0x1c5); goto done;
            case 0x409: CgiExpandREP_INOUT(t, 0x2004, a, 0x1c5); goto done;
            case 0x40a: CgiExpandREP_INOUT(t, 0x2001, a, 0x1c4); goto done;
            case 0x40b: CgiExpandREP_INOUT(t, 0x2002, a, 0x1c4); goto done;
            case 0x40c: CgiExpandREP_INOUT(t, 0x2004, a, 0x1c4); goto done;
            }
        }
    } else if (intrin < 0x539) {
        if (intrin == 0x538) {
        bitscan_case:
            CgiBitScan(t, a);
            goto done;
        }
        switch (intrin) {
        case 0x4a9: CgiReadWriteFS(t, a, 0x2002, 0); goto done;
        case 0x4aa: CgiReadWriteFS(t, a, 0x2004, 0); goto done;
        case 0x4ac: CgiReadWriteFS(t, a, 0x2001, 1); goto done;
        case 0x4ad: CgiReadWriteFS(t, a, 0x2002, 1); goto done;
        case 0x4ae: CgiReadWriteFS(t, a, 0x2004, 1); goto done;
        case 0x4b0: CgiCallersEflags(t); goto done;
        }
    } else {
        if (intrin > 0x68a) {
            unsigned long width;
            TUPLE* val;
            switch (intrin) {
            case 0x68e: case 0x692: case 0x696: case 0x69a: case 0x69e:
            locked_logical:
                CgiExpandLockedLogical(t, a);
                goto done;
            default:
                goto generic;
            case 0x6b9: CgiLowerIncAddFS(0x2001, LVAL(a[0]), t, 0); goto done;
            case 0x6ba: width = 0x2002; val = 0; goto lower_fs;
            case 0x6bb: CgiLowerIncAddFS(0x2004, LVAL(a[0]), t, 0); goto done;
            case 0x6bc:
                CgiLowerIncAddFS(0x2001, LVAL(a[0]), t, LVAL(a[1]));
                goto done;
            case 0x6bd: width = 0x2002; val = LVAL(a[1]); goto lower_fs;
            case 0x6be:
                CgiLowerIncAddFS(0x2004, LVAL(a[0]), t, LVAL(a[1]));
                goto done;
            case 0x6c0: CgiReadDR(t); goto done;
            case 0x6c1: CgiWriteDR(t); goto done;
            case 0x6c2: CgiReadEflags(t); goto done;
            case 0x6c3: CgiWriteEflags(t); goto done;
            case 0x6c7: CgiLidtSidt(t, 0x272, 0x2004); goto done;
            case 0x6cb: CgiSimpleIntrinsicMemoryBarrier(t, 0x8000, 0x271); goto done;
            case 0x6cd: CgiSimpleIntrinsicMemoryBarrier(t, 0x8000, 0x26a); goto done;
            case 0x6ce: CgiInvlpga(t); goto done;
            case 0x6cf: CgiVmInstr(t, 0x26c); goto done;
            case 0x6d0: CgiSimpleIntrinsicMemoryBarrier(t, 0x8000, 0x26d); goto done;
            case 0x6d1: CgiVmInstr(t, 0x26e); goto done;
            case 0x6d2: CgiVmInstr(t, 0x26f); goto done;
            case 0x6d3: CgiVmInstr(t, 0x270); goto done;
            case 0x6d4: case 0x6d5: {
                unsigned long op = (intrin != 0x6d5) * 2 + 0x1b;
                CgiLidtSidt(t, op, 0x2004);
                goto done;
            }
            case 0x6d6: CgiSimpleIntrinsicMemoryBarrier(t, 0x8000, 0x103); goto done;
            case 0x6d9: case 0x6da: case 0x6dc:
                goto seh_case;
            case 0x6e5: {
                TUPLE* use;
                TUPLE* d;
                TUPLE* ins;
                d = TupFindUseSym(DST(t)->u.reg.sym->def, DST(t)->u.reg.sym, &use);   // uses of the result tmp
                ins = TupFindUseSym(DST(d)->u.reg.sym->def, DST(d)->u.reg.sym, &use);
                TupReplaceSrc(ins, use, DST(t));
                TupReplaceDst(t, DST(t), DST(d));
                SymSetSyDef(DST(t)->u.reg.sym, t);
                TupRemove(d);
                CgiStructOp(t);
                return t;
            }
            case 0x6e8:
                if (CapProfilingSsr == 0)
                    CapProfilingSsr = libentry("__CAP_Profiling", 0, 0x10);
                return TupChangeToCall(t, 0x2be, TupMakeUserAddr(CapProfilingSsr), 0x10);
            case 0x6e9:
                if (CapStartProfilingSsr == 0)
                    CapStartProfilingSsr = libentry("__CAP_Start_Profiling", 0, 0x10);
                return TupChangeToCall(t, 0x2be, TupMakeUserAddr(CapStartProfilingSsr), 0x10);
            case 0x6ea:
                if (CapEndProfilingSsr == 0)
                    CapEndProfilingSsr = libentry("__CAP_End_Profiling", 0, 0x10);
                return TupChangeToCall(t, 0x2be, TupMakeUserAddr(CapEndProfilingSsr), 0x10);
            case 0x6f5:
                n = TupFindUseSym(DST(t)->u.reg.sym->def, DST(t)->u.reg.sym, &v);
                TupReplaceSrc(n, v, TupMakePhysReg(5, TYP(v)));
                goto done;
            }
        lower_fs:
            // 0x6ba/0x6bd: CgiLowerIncAddFS on the first argument's value
            CgiLowerIncAddFS((unsigned short)width, LVAL(a[0]), t, val);
            goto done;
        }
        if (intrin == 0x68a)
            goto locked_logical;
        switch (intrin) {
        case 0x53a:
            goto bitscan_case;
        case 0x5d8: {
            // 4-register string op (rep movs-like): bind the three pointer args to esi/edi/ecx-class regs
            TUPLE* d0 = LDEF(SRC(t));
            TUPLE* d1 = LDEF(NEXT(SRC(t)));
            TUPLE* d2 = LDEF(NEXT(NEXT(SRC(t))));
            TupMakePhysReg(1, 0x1004);
            n = TupMakeUnaryNoDst(0x1a7, 0x8000, TupMakePhysReg(1, 0x1004), TupInsertAfter, t);
            TupAppendSrc(n, TupMakePhysReg(2, 0x1004));
            TupAppendSrc(n, TupMakePhysReg(3, 0x1004));
            TupAppendSrc(n, TupMakeSymSet(1));
            TupAppendDst(n, TupMakeSymSet(1));
            TupReplaceDst(d0, DST(d0), TupMakePhysReg(1, 0x1004));
            OPC(d0) = OPREG + 0 - 0x278;       // 1: OP_MOV
            TupReplaceDst(d1, DST(d1), TupMakePhysReg(2, 0x1004));
            OPC(d1) = 1;
            TupReplaceDst(d2, DST(d2), TupMakePhysReg(3, 0x1004));
            OPC(d2) = 1;
            goto done;
        }
        case 0x5dd: {
            TUPLE* d0 = LDEF(SRC(t));
            TUPLE* d1 = LDEF(NEXT(SRC(t)));
            TupMakePhysReg(1, 0x1004);
            n = TupMakeUnaryNoDst(0x1ab, 0x8000, TupMakePhysReg(1, 0x1004), TupInsertAfter, t);
            TupAppendSrc(n, TupMakePhysReg(2, 0x1004));
            TupAppendSrc(n, TupMakeSymSet(1));
            TupAppendDst(n, TupMakeSymSet(1));
            TupReplaceDst(d0, DST(d0), TupMakePhysReg(2, 0x1004));
            OPC(d0) = 1;
            TupReplaceDst(d1, DST(d1), TupMakePhysReg(1, 0x1004));
            OPC(d1) = 1;
            goto done;
        }
        case 0x5de: CgiStos(t, 0x2001); goto done;
        case 0x5df: CgiStos(t, 0x2002); goto done;
        case 0x5e0: CgiStos(t, 0x2004); goto done;
        case 0x5e2: case 0x5e3: case 0x5e4: case 0x5e5: case 0x5e6: case 0x5e7:
            CgiBitTest(t, a);
            goto done;
        case 0x5ee:
            CgiCpuid(t);
            goto done;
        case 0x5f5: case 0x5f6: case 0x5f7: case 0x5f8:
            goto arith_op;
        case 0x5f9:
            goto case_218;
        case 0x5fa: case 0x5fb: case 0x5fc:
            goto locked;
        case 0x610:
            v = (TUPLE*)0x2c;
            goto const_dst;
        case 0x61e:
            CgiSegmentLimit(t);
            goto done;
        }
    }

generic:
    attr = Intrin_attrs[intrin].flags;
    if ((attr & 9) != 0) {
        // any MMX/XMM-class operand makes this an MM intrinsic
        int dsts = 0;
        l = SRC(t);
        for (;;) {
            if (l == 0) {
                if (dsts)
                    goto mm_intrin;
                l = DST(t);
                dsts = 1;
                if (l == 0)
                    goto mm_intrin;
            }
            if ((TYP(l) & 0xf000) == 0xd000)
                goto mm_intrin;
            l = NEXT(l);
        }
    }
    if ((attr & 2) != 0 || (attr & 0x100000) != 0 || (attr & 0x1000000) != 0) {
    mm_intrin:
        CgiExpandMMIntrin(t);
    mm_done:
    done:
        OPC(t) = OPILLEGAL;
        return t;
    }

    if ((Module->flags44c & 0x8000000) == 0)
        ICE(0x6d5);
    for (l = SRC(t); l != 0; l = NEXT(l)) {
        TUPLE* d = LDEF(l);
        if (OPC(d) == OPARG || OPC(d) == OPMBARG - 0x4 + 0)  // 0x28a, 0x29d
            OPC(d) = 0x246;
    }
    intrin = INTR(t)->intrin;
    if (intrin > 0x6e6)
        goto lowering_done;
    if (intrin == 0x6e6) {
        n = TupMakeInstr(0x1cb, TYP(t), TupInsertBefore, t);
        TupRemove(t);
        return n;
    }
    switch (intrin) {
    case 0x10: case 0x11:
        goto fabs_case;
    case 0x5c: case 0x5d: case 0x6a: case 0x6b: case 0x6e: case 0x6f: case 0xe6:
        if (Globopt_flag == 0 || FWvmSafe != 0 || (~(CurFunc->pragstat >> 12) & 1) == 0)
            break;
        goto fabs_case;
    case 0x60: case 0x61:
        if (Speed != 0 && Globopt_flag != 0 && FWvmSafe == 0 && (~(CurFunc->pragstat >> 12) & 1) != 0) {
            TUPLE* b = TupMakeBinary(INTR(t)->intrin, TYP(t), DST(t), SRC(t), TupMakeIntConst(0x1004, 0), TupInsertBefore, t);
            TupRemove(t);
            if (!(((1u << KIND(DST(b))) & 6) != 0 && DST(b)->u.reg.sym->def != 0)) {
                SYM* s = TupMakeTmpReg(TYP(DST(b)))->u.reg.sym;
                TupMakeUnary(OPASSIGN, TYP(DST(b)), DST(b), s, TupInsertAfter, b);
                TupReplaceDst(b, DST(b), TupMakeTmpReg(0)); // the old dst moves to the unary
                s->def = b;
            } else if (DST(b)->u.reg.sym->base->equivNext != 0) {
                SymSetSyDef(DST(b)->u.reg.sym, b);
                goto fp_regs;
            } else
                DST(b)->u.reg.sym->def = b;
        fp_regs:
            setSrcAndDefReg(0x1f, LVAL(SRC(b)), b);
            addSrcTmpViaSideEffect(b, 0, 0x20);
            addSrcTmpViaSideEffect(b, 0, 0x21);
            LoForceDst(b, &RegSym[0x1f]);
            return b;
        }
        break;
    case 100: case 0x65: case 0x68: case 0x69:
        if (Globopt_flag == 0 || FWvmSafe != 0 || (~(CurFunc->pragstat >> 12) & 1) == 0)
            break;
        n = intrinsicOpcodeWithGFx(t, 0x91);
        tmp = TupMakeTmpUnary(0x94, TYP(n), TupMakeIntConst(0x1004, 0), TupInsertBefore, n);
        TupRemoveSrc(tmp, SRC(tmp));
        TupAppendSrc(n, DST(tmp));
        SRC(n)->u.leaf.lflags2 |= 0x10;
        LoInsertIntermediateDstTmp(n);
        setSrcAndDefReg(0x1f, SRC(n), n);
        setSrcAndDefReg(0x20, NEXT(SRC(n)), n);
        LoForceDst(n, &RegSym[0x1f]);
        return n;
    case 0x72: case 0x73:
        if (Globopt_flag != 0 && FWvmSafe == 0 && (~(CurFunc->pragstat >> 12) & 1) != 0) {
            n = intrinsicOpcodeWithGFx(t, 0x88);
            setSrcAndDefReg(0x1f, SRC(n), n);
            LoForceDst(n, &RegSym[0x1f]);
            return n;
        }
        break;
    case 0x82: case 0x83:
        if (Globopt_flag != 0 && FWvmSafe == 0 && (~(CurFunc->pragstat >> 12) & 1) != 0) {
            n = intrinsicOpcodeWithGFx(t, 0x86);
            tmp = TupMakeTmpUnary(0x94, TYP(n), TupMakeIntConst(0x1004, 0), TupInsertBefore, n);
            TupRemoveSrc(tmp, SRC(tmp));
            TupPrependSrc(n, DST(tmp));
            setSrcAndDefReg(0x1f, SRC(n), n);
            setSrcAndDefReg(0x20, NEXT(SRC(n)), n);
            LoForceDst(n, &RegSym[0x1f]);
            addDstTmpViaSideEffect(n, 0, 0x20);
            return n;
        }
        break;
    case 0x84: case 0x85:
        if (Globopt_flag != 0 && FWvmSafe == 0 && (~(CurFunc->pragstat >> 12) & 1) != 0) {
            TUPLE* first = SRC(t);
            SRC(t) = 0;                                  // keep the first arg out of the rewrite
            n = intrinsicOpcodeWithGFx(t, 0x86);
            SRC(n) = first;
            setSrcAndDefReg(0x1f, SRC(n), n);
            setSrcAndDefReg(0x20, NEXT(SRC(n)), n);
            LoForceDst(n, &RegSym[0x1f]);
            addDstTmpViaSideEffect(n, 0, 0x20);
            return n;
        }
        break;
    }
lowering_done:
    if ((Intrin_attrs[intrin].flags & 0xb) != 0)
        return LoMapToMachine(t);
    if (SRC(t) != 0) {
        setSrcAndDefReg(0x1f, SRC(t), t);
        if (NEXT(SRC(t)) != 0) {
            setSrcAndDefReg(0x20, NEXT(SRC(t)), t);
            if (NEXT(NEXT(SRC(t))) != 0)
                ICE(0x6b4);
        }
    }
    if ((TYP(t) & 0xf000) == 0x5000) {
        leaf = DST(t);
        if (leaf == 0) {
            leaf = TupMakeTmpReg(TYP(t));
            TupAppendDst(t, leaf);
            leaf->u.reg.sym->def = t;
            n = TupMakeExcept(OPSIDEEFFECT, TYP(t));
            TupInsertAfter(t, n);
            TupAppendSrc(n, leaf);
        }
        if (KIND(leaf) != TK_REG || leaf->u.reg.reg->kind != SK_REG || leaf->u.reg.reg->key != 0x1f)
            LoForceDst(t, &RegSym[0x1f]);
    }
    n = CgiChangeToCall(t);
    LoForceDst(n, &RegSym[0x1f]);
    return n;

fabs_case:
    n = intrinsicOpcodeWithGFx(t, LfInumToOp(TYP(t)));
    setSrcAndDefReg(0x1f, SRC(n), n);
    LoForceDst(n, &RegSym[0x1f]);
    return n;
}

// 0x10c0e7c0 regs: t = param_3, args param_4: LOCK-prefixed logical op on memory: builds `lock <op> [mem], imm/reg`
// from the OPINTRINSIC's arguments (arg0 = address, arg1 = value)
void __fastcall CgiExpandLockedLogical(TUPLE* t, TUPLE** args)
{
    TUPLE* c;
    TUPLE* n;
    TUPLE* def;
    TUPLE* v;
    unsigned short ty = TYP(t);

    Function->flags |= 0x10000000;
    c = TupAlloc(TK_ICONST);                // the opcode selector constant (+0x30 number of t)
    c->u.icon.value = INTR(t)->intrin;      // low dword = number, high dword = 0
    OPC(c) = OPICONST;
    TYP(c) = 0x1004;
    n = TupMakeUnaryNoDst(0x298, ty, c, TupInsertBefore, t);
    n->u.ins.line = t->u.ins.line;
    TupUnlinkSrc(t, args[0]);
    TupAppendSrc(n, args[0]);
    def = LDEF(args[0]);
    ArgToRegDef(def);
    TupUnlinkSrc(t, args[1]);
    TupAppendSrc(n, args[1]);
    def = LDEF(args[1]);
    ArgToRegDef(def);
    v = DST(t);
    if (v != 0 && KIND(v) != TK_SYMSET) {
        TupUnlinkDst(t, v);
        TupAppendDst(n, v);
        if (ISREGSYM(v) && v->u.reg.sym->def != 0) {
            if (v->u.reg.sym->base->equivNext == 0)
                v->u.reg.sym->def = n;
            else
                SymSetSyDef(v->u.reg.sym, n);
        }
        // a side effect after n clobbering a tmp (the old dst value) and one defining the flags result
        {
            TUPLE* se = NewSideEffect(0x1004);
            SYM* s;
            TupInsertBefore(n, se);
            s = SymMakeTmpReg(0x1004);
            v = NewRegLeaf(0x1004, s, &RegSym[1]);
            s->def = se;
            TupAppendDst(se, v);
            TupAppendSrc(n, v);
            se = NewSideEffect(TYP(t));
            TupInsertBefore(n, se);
            s = SymMakeTmpReg(TYP(t));
            v = NewRegLeaf(TYP(t), s, s);
            s->def = se;
            TupAppendDst(se, v);
            TupAppendSrc(n, v);
        }
    }
    v = NewRegLeaf(0x9000, (SYM*)&FlagsSym, &FlagsSym);
    TupAppendDst(n, v);
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        TupAppendSrc(n, TupMakeSymSet(MscGetSrcPasIndex(t)));
        TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
    }
}

// 0x10c0eae0 regs: t = param_3, args = param_4: LOCK xadd/inc/dec/cmpxchg-style expansion of an interlocked intrinsic
void __fastcall CgiExpandLocked(TUPLE* t, TUPLE** args)
{
    unsigned short ty = TYP(t);
    TUPLE* n;
    TUPLE* v;
    TUPLE* def;
    TUPLE* se;
    unsigned short in;
    long long konst;

    Function->flags |= 0x10000000;
    c_alloc:
    v = TupAlloc(TK_ICONST);
    OPC(v) = OPICONST;
    TYP(v) = ty;
    v->u.icon.value = TupFixIval(INTR(t)->intrin, ty);
    n = TupMakeUnaryNoDst(0x298, ty, v, TupInsertBefore, t);
    n->u.ins.line = t->u.ins.line;
    v = DST(t);
    if (v != 0 && ((1u << KIND(v)) & 6) != 0 && v->u.reg.sym->def != 0) {
        TupUnlinkDst(t, v);
        TupAppendDst(n, v);
        if (v->u.reg.sym->base->equivNext == 0)
            v->u.reg.sym->def = n;
        else
            SymSetSyDef(v->u.reg.sym, n);
    }
    TupUnlinkSrc(t, args[0]);
    TupAppendSrc(n, args[0]);
    ArgToRegDef(LDEF(args[0]));
    if (DST(n) == 0) {
        SYM* s = SymMakeTmpReg(ty);
        TupAppendDst(n, NewRegLeaf(ty, s, s));
        DST(n)->u.reg.sym->def = n;
        se = NewSideEffect(ty);
        TupAppendSrc(se, DST(n));
        TupInsertAfter(n, se);
    }
    in = INTR(t)->intrin;
    if (in < 0x14c) {
        if (in != 0x14b) {
            switch (in) {
            case 0x11d: case 0x13e: case 0x13f:
                break;
            default:
                __assume(0);      // byte table at 0x10c0efd5: 0 = increment, 1 = decrement
            case 0x11b: goto lock_inc;
            case 0x11c: goto lock_dec;
            }
        }
    } else {
        if (in == 0x5fa)
            goto lock_inc;
        if (in == 0x5fb)
            goto lock_dec;
    }
    goto lock_binary;

lock_dec:
    konst = -1;
    goto lock_const;
lock_inc:
    konst = 1;
lock_const:
    v = TupAlloc(TK_ICONST);
    OPC(v) = OPICONST;
    TYP(v) = ty;
    v->u.icon.value = TupFixIval(konst, ty);
    TupAppendSrc(n, DST(TupMakeTmpUnary(OPARG, ty, v, TupInsertBefore, t)));
    if (DST(n) == 0) {
        SYM* s = SymMakeTmpReg(ty);
        TupAppendDst(n, NewRegLeaf(ty, s, s));
        if (s->base->equivNext == 0)
            s->def = n;
        else
            SymSetSyDef(s, n);
        se = NewSideEffect(ty);
        TupAppendSrc(se, DST(n));
        TupInsertAfter(n, se);
    }
    NEXT(SRC(n))->u.leaf.pair = (TUPLE*)0;       // placeholder line kept for layout
    NEXT(SRC(n))->u.reg.reg = DST(n)->u.reg.reg;
    LDEF(NEXT(SRC(n)))->u.instr.dst->u.reg.reg = DST(n)->u.reg.reg;
    goto pas_info;

lock_binary:
    TupUnlinkSrc(t, args[1]);
    if (INTR(t)->intrin == 0x13f || INTR(t)->intrin == 0x5fc) {
        // exchange-add: the old value comes back in a separate tmp
        TUPLE* old = DST(n);
        SYM* s;
        TUPLE* nl;
        TupUnlinkDst(n, old);
        s = SymMakeTmpReg(ty);
        TupAppendDst(n, NewRegLeaf(ty, s, s));
        DST(n)->u.reg.sym->def = n;
        DST(n)->u.reg.reg = &RegSym[1];
        v = TupMakeUnary(OPASSIGN, TYP(DST(n)), old, DST(n), TupInsertAfter, n);
        if (old->u.reg.sym->base->equivNext == 0)
            old->u.reg.sym->def = v;
        else
            SymSetSyDef(old->u.reg.sym, v);
        s = SymMakeTmpReg(ty);
        nl = NewRegLeaf(ty, s, s);
        nl->u.leaf.lflags |= 0x10;
        NEXT(nl) = DST(n);
        DST(n) = nl;
        s->def = n;
        se = NewSideEffect(ty);
        TupAppendSrc(se, nl);
        TupInsertAfter(n, se);
        args[1]->u.reg.reg = nl->u.reg.reg;
    } else {
        args[1]->u.reg.reg = DST(n)->u.reg.reg;
    }
    TupAppendSrc(n, args[1]);
    ArgToRegDef(LDEF(args[1]));
    in = INTR(t)->intrin;
    if (in == 0x13f || in == 0x5fc) {
        TUPLE* d2;
        TupUnlinkSrc(t, args[2]);
        TupAppendSrc(n, args[2]);
        d2 = LDEF(args[2]);
        OPC(d2) = 1;
        TupRemoveDst(d2, DST(d2));
        CgiRemoveEspUse(d2);
        TupAppendDst(d2, DST(d2));
        args[2]->u.reg.reg = &RegSym[1];
        TupMoveBefore(d2, n);
        DST(LDEF(args[2]))->u.reg.reg = &RegSym[1];
    } else if (in == 0x11d && (Module->flags454 & 0x200)) {
        se = TupMakeExcept(OPSIDEEFFECT, ty);
        TupInsertBefore(n, se);
        v = TupMakeTmpReg(ty);
        v->u.reg.reg = &RegSym[1];
        v->u.reg.sym->def = se;
        TupAppendDst(se, v);
        TupAppendSrc(n, v);
    }
pas_info:
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
        TupAppendSrc(n, TupMakeSymSet(MscGetSrcPasIndex(t)));
    }
    if (INTR(t)->intrin != 0x11d || (Module->flags454 & 0x200)) {
        v = NewRegLeaf(0x9000, (SYM*)&FlagsSym, &FlagsSym);
        TupAppendDst(n, v);
    }
}

// 0x10c0f120 regs: t = param_3. 64-bit interlocked intrinsic (cmpxchg8b form): the three arguments are pinned to
// edi/esi-class register pairs, an OPINTRINSIC-carrying `lock cmpxchg8b` instruction (opcode 0x298 with the
// selector constant) is built before `t`, and the 64-bit result is split into the two halves.
// [condensed from the Ghidra output: the freelist/SymSetSyDef inlines are written as calls]
TUPLE* __fastcall CgiExpandLocked64(TUPLE* t)
{
    TUPLE* l;
    TUPLE* n;
    TUPLE* a;                   // the first arg's moved def
    TUPLE* b;
    TUPLE* prev = t;
    unsigned short ty = TYP(t);
    unsigned intrin = INTR(t)->intrin;
    TUPLE* firstDef = 0;
    TUPLE* secondDef = 0;
    int i;
    TUPLE* c;

    Function->flags2 |= 4;
    // every argument's defining tuple must sit directly before t; 64-bit memory/frame sources are first loaded into tmps
    for (l = SRC(t); l != 0; l = NEXT(l)) {
        if (ISREGSYM(l)) {
            TUPLE* d = LDEF(l);
            if (d != 0 && NEXT(d) != prev) {
                TUPLE* s = SRC(d);
                if (KIND(s) == TK_SYM || KIND(s) == TK_INDIR) {
                    TUPLE* tmp = TupMakeTmpUnary(OPASSIGN, TYP(l), s, TupInsertBefore, d);
                    TupReplaceSrc(d, s, DST(tmp));
                    LoMapI64Early(tmp, 0);
                }
                TupMoveBefore(d, prev);
            }
            if (d != 0) prev = d;
        }
    }
    Function->flags |= 0x10000000;
    c = TupAlloc(TK_ICONST);
    OPC(c) = OPICONST;
    TYP(c) = 0x2004;
    c->u.icon.value = intrin;
    n = TupMakeUnaryNoDst(0x298, 0x2004 & 0, c, TupInsertBefore, t);
    n->u.ins.line = t->u.ins.line;

    for (i = 0; i < 3; i++) {
        TUPLE* arg = SRC(t);
        TUPLE* d;
        TUPLE* v;
        int bits;
        TupUnlinkSrc(t, arg);       // detach the head argument leaf from t
        d = LDEF(arg);
        v = SRC(d);
        if (KIND(v) == TK_DATAADDR && (v->u.sym.u.sym->kind == 3 || v->u.sym.u.sym->kind == 4 ||
                                       v->u.sym.u.sym->kind == 5 || v->u.sym.u.sym->kind == 6) ||
            (KIND(v) == TK_EA && OPC(v) != OPSYMOFF && OPC(v) != OPSYMSEG))
            OPC(d) = OP_LEA;
        else {
            bits = (KIND(v) == TK_INDIR) ? 8 * (TYP(v) & 0xfff) : (TYP(v) & 0xfff);
            OPC(d) = (bits < (int)(TYP(v) & 0xfff)) ? LoUnalignedMoveOpcode(TYP(v)) : LoMoveOpcode(TYP(v));
        }
        if (i != 0) {
            LoMapI64Early(d, 0);
            d = LDEF(arg);
            if (i == 1) {
                a = d;
                secondDef = NEXT(a);
                DST(NEXT(d) ? d : d);       // hi/lo halves: lo -> RegSym[3] (ebx), hi -> RegSym[6]
                NEXT(d)->u.reg.reg = &RegSym[3];
                DST(d)->u.reg.reg = &RegSym[2];
            } else {
                NEXT(d)->u.reg.reg = &RegSym[4];
                DST(d)->u.reg.reg = &RegSym[1];
            }
            TupAppendSrc(n, arg);
        }
        TupAppendSrc(n, arg);
    }
    // move the two def groups next to n so their registers are live across the cmpxchg8b
    if (!ItfMovableInRange(NEXT(secondDef), n->u.ins.prev, secondDef)) {
        TupMakeUnary(OPASSIGN, TYP(secondDef), TupMakeTmpReg(TYP(secondDef)), SRC(secondDef), TupInsertAfter, secondDef);
        TupReplaceDst(secondDef, DST(secondDef), SRC(secondDef));
    }
    TupMoveBefore(secondDef, n);
    if (SRC(secondDef) != 0 && KIND(SRC(secondDef)) == TK_SYM) {
        SYM* s = SRC(secondDef)->u.sym.u.sym->ssr ? (SYM*)SRC(secondDef)->u.sym.u.sym : 0;
        (void)s;
    }
    // result: edx:eax -> the 64-bit dst split into low/high via LoI64HiWord
    {
        TUPLE* r;
        c = TupAlloc(TK_ICONST);
        OPC(c) = OPICONST;
        TYP(c) = 0x1004;
        c->u.icon.value = 0x219;
        TupMakeUnaryNoDst(0x298, 0x1008, c, TupInsertBefore, prev);
        r = DST(t);
        if (r != 0 && ISREGSYM(r) && r->u.reg.sym->def != 0) {
            TupUnlinkDst(t, r);
            TupAppendDst(n, r);
            r->u.reg.sym->def = n;
        }
        if (DST(n) == 0) {
            TupAppendDst(n, NewRegLeaf(ty, SymMakeTmpReg(ty), 0));
            DST(n)->u.reg.sym->def = n;
            {
                TUPLE* se = NewSideEffect(ty);
                TupAppendSrc(se, DST(n));
                TupInsertAfter(n, se);
            }
        }
        // widen the result tmp to the full 64-bit type and unpack the high word
        {
            SYM* s = SymMakeTmpReg(ty);
            TUPLE* old = DST(n);
            TUPLE* nl = NewRegLeaf(ty, s, s);
            TupUnlinkDst(n, old);
            TupAppendDst(n, nl);
            s->def = n;
            TupMakeUnary(OPASSIGN, ty, nl, old, TupInsertAfter, n);
            LoMapI64Early(NEXT(n), 0);
            r = LoI64HiWord(n, DST(n), 0, 0);
            r->u.reg.sym->def = n;
            TupAppendDst(n, r);
            DST(n)->u.reg.reg = &RegSym[4];
            r->u.reg.reg = &RegSym[1];
        }
    }
    // flags + PAS side effects
    TupAppendDst(n, NewRegLeaf(0x1004, (SYM*)&RegSym[0x3e], &RegSym[0x3e]));
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        TUPLE* x;
        for (x = DST(t); x != 0 && KIND(x) != TK_SYMSET; x = NEXT(x)) ;
        if (x == 0) ICE_AT_MISC(0x17b0);
        TupAppendDst(n, TupMakeSymSet(x->u.set.value));
        for (x = SRC(t); x != 0 && KIND(x) != TK_SYMSET; x = NEXT(x)) ;
        if (x == 0) ICE_AT_MISC(0x17bf);
        TupAppendSrc(n, TupMakeSymSet(x->u.set.value));
    }
    TYP(n) = (TYP(n) & 0xf008) | 8;
    return n;
}

// 0x10c0ff90 regs: t = param_3, args = param_4: _MBARG intrinsic. Collapses the arg tmp chain and makes the
// OPMBARG a size-constant (aligned to 4) argument.
TUPLE* __fastcall CgiExpandMBARG(TUPLE* t, TUPLE** args)
{
    TUPLE* use;
    TUPLE* d;
    TUPLE* user;
    TUPLE* v;
    TUPLE* sz;
    unsigned size;
    TUPLE* conv;

    d = TupFindUseSym(t, DST(t)->u.reg.sym, &use);
    if (OPC(d) == OPASSIGN) {
        TUPLE* copy = d;
        d = TupFindUseSym(d, DST(d)->u.reg.sym, &use);
        copy->u.ins.prev->u.h.next = NEXT(copy);
        NEXT(copy)->u.ins.prev = copy->u.ins.prev;
        TupFree(copy);
    }
    user = TupFindUseSym(d, DST(d)->u.reg.sym, &use);
    TupReplaceSrc(user, use, DST(t));
    d->u.ins.prev->u.h.next = NEXT(d);
    NEXT(d)->u.ins.prev = d->u.ins.prev;
    TupFree(d);

    // the allocation tmp behind the first argument
    d = LDEF(args[0]);
    v = SRC(d);
    if ((ISREGSYM(v) && v->u.reg.sym->def != 0) ||
        (ISREGSYM(v) && v->u.reg.sym->kind == SK_TMP && v->u.reg.sym->def == 0 && (v->u.reg.sym->fl7 & 4) != 0)) {
        TUPLE* vd;
        TUPLE* pd;
        if (v->u.reg.sym->def != 0)
            vd = v->u.reg.sym->def;
        else {
            vd = TupFindDefSym(d, v->u.reg.sym, &use);
            if (ISREGSYM(SRC(vd)) && (pd = SRC(vd)->u.reg.sym->def) != 0 && SRC(vd)->u.reg.reg == SRC(vd)->u.reg.sym) {
                TupRemove(vd);
                vd = pd;
            }
        }
        if (ISREGSYM(SRC(vd)) && (pd = SRC(vd)->u.reg.sym->def) != 0) {
            if (KIND(SRC(vd)) == TK_REG && SRC(vd)->u.reg.reg == &RegSym[1]) {
                TupRemove(vd);
                TupReplaceDst(pd, DST(pd), TupMakePhysReg(1, 0x1004));
            } else {
                TupRemove(pd);
                TupRemove(vd);
            }
        } else {
            vd->u.ins.prev->u.h.next = NEXT(vd);
            NEXT(vd)->u.ins.prev = vd->u.ins.prev;
            TupFree(vd);
        }
    }
    // size = align4(second argument's constant)
    size = (unsigned)(LVAL(args[1])->u.icon.value + 3) & ~3u;
    conv = TupAlloc(TK_ICONST);
    OPC(conv) = OPICONST;
    TYP(conv) = 0x1004;
    conv->u.icon.value = (int)size;
    MscUnlinkAndFreeArgs(t);
    TupFree(args[0]);
    TupFree(args[1]);
    SRC(t) = conv;
    return t;
}

// 0x10c101a0 regs: t = param_3, args = param_4: _MBALLO: stack-allocate a multibyte (alloca-like) block. Looks the
// OPMBALLO up in the _MBAlloMap, subtracts the aligned size from esp (with a stack probe when LoCheckStack asks)
// and replaces the allocation tuple by `mov tmp, esp`.
void __fastcall CgiExpandMBALLO(TUPLE* t, TUPLE** args)
{
    TUPLE* pos = DetermineMBAlloPos(t);
    TUPLE* sizeConst = TupMakeIntConst(0x1004, (*(int*)&LVAL(args[0])->u.icon.value + 3) & ~3);
    TUPLE *sub, *leaf, *mov, *l, *u, *v;
    MBALLOMAP* m;

    sub = LoCheckStack(pos, 0, sizeConst);
    if (sub == 0) {
        TUPLE* esp = NewRegLeaf(0x1004, &RegSym[5], &RegSym[5]);
        sub = TupMakeBinary(0x32, 0x1004, esp, esp, sizeConst, TupInsertBefore, pos);     // sub esp, size
    }
    for (m = MBAlloMap; m != 0 && m->t != t; m = m->next) ;
    m->pos = sub;
    leaf = DST(t);
    DST(t) = 0;
    leaf->u.leaf.lflags &= ~0x10;
    mov = TupMakeUnary(OP_MOV, 0x1004, leaf, NewRegLeaf(0x1004, &RegSym[5], &RegSym[5]), TupInsertAfter, sub);
    if (((1 << KIND(leaf)) & 6) != 0 && LDEF(leaf) != 0)
        SetSymDef(leaf->u.reg.sym, mov);
    // when a branch or label comes before the use, the temporary has to live in memory
    v = DST(mov);
    u = TupFindUseSym(mov, v->u.reg.sym, &leaf);
    for (l = mov; l != u; l = NEXT(l))
        if (KIND(l) == TK_BRANCH || KIND(l) == TK_LABEL) {
            v->u.reg.sym->def = 0;
            v->u.reg.reg = 0;
            KIND(v) = TK_SYM;
            OPC(v) = SymExtractOpcode[v->u.reg.sym->kind];
            KIND(leaf) = TK_SYM;
            leaf->u.reg.reg = 0;
            OPC(leaf) = SymExtractOpcode[leaf->u.reg.sym->kind];
            break;
        }
    if (NEXT(SRC(t)) != 0) {
        TUPLE* d = LVAL(args[1]);
        if (((1 << KIND(d)) & 6) != 0 && LDEF(d) != 0) {
            TUPLE* def = LDEF(d);
            d = SRC(def);
            TupUnlinkSrc(def, d);
            def->u.ins.prev->u.h.next = NEXT(def);
            NEXT(def)->u.ins.prev = def->u.ins.prev;
            TupFree(def);
        }
        TupMakeUnary(OP_MOV, 0x1004, d, NewRegLeaf(0x1004, &RegSym[5], &RegSym[5]), TupInsertAfter, mov);
    }
    MscUnlinkAndFreeArgs(t);
}

// 0x10c10530 regs: args eax, t = param_3. __setjmp3-style intrinsic: appends the EH/SEH registration info to the
// argument list and changes the intrinsic into a call of the CRT helper (libentry "_setjmp3"-like).
TUPLE* __fastcall CgiExpandSETJMP(TUPLE* t, TUPLE** args)
{
    void* ehinfo = 0;
    void* ehinfo2 = 0;
    int flag = 0;
    TUPLE* c;
    TUPLE* tmp;
    TUPLE* copy;
    SSR* lib;
    TUPLE* addr;
    int hasTry;

    if ((Function->entry->flags & 0x1000) == 0) {           // not __try
        if ((Function->flags & 0x140000) != 0) {              // C++ EH function
            TUPLE* d = LDEF(args[0]);
            cxxeh_setjmp(d, &ehinfo, &ehinfo2, &flag);
            c = TupAlloc(TK_ICONST);
            OPC(c) = OPICONST;
            TYP(c) = 0x1004;
            c->u.icon.value = 3;
            tmp = 0;
        }
    } else {
        TUPLE* d = LDEF(args[0]);
        TUPLE* ic = TupMakeIntConst(0x1004, 0);
        tmp = TupMakeTmpUnary(OPARG, TYP(args[0]), ic, TupInsertBefore, d);
        seh_setjmp(d, &ehinfo, &ehinfo2, &flag);
        c = TupAlloc(TK_ICONST);
        OPC(c) = OPICONST;
        TYP(c) = 0x1004;
        c->u.icon.value = (flag != 0) + 2;
        tmp = TupMakeTmpUnary(OPARG, 0x1004, c, TupInsertAfter, d);
    }
    copy = TupCopy(DST(tmp));
    NEXT(copy) = SRC(t);
    SRC(t) = copy;
    LoLowerTuple(tmp);
    lib = libentry(0, 0, 0);
    addr = TupMakeUserAddr(lib);
    hasTry = (Function->entry->flags & 0x1000) == 0;
    if (hasTry) {
        if ((Function->flags & 0x140000) != 0) {
            TupAppendSrc(t, 0);
            TupAppendSrc(t, 0);
            TupAppendSrc(t, 0);
            TupAppendSrc(t, 0);
            if (flag == 0)
                goto tail;
        } else
            goto tail;
    }
    TupAppendSrc(t, 0);
tail:
    if ((Function->entry->flags & 0x1000) != 0 || (Function->flags & 0x100000) != 0)
        ExceptUpdateEsp(t);
    return TupChangeToCall(t, OPCALL, addr, 0xe);
}

// 0x10c10710 regs: t = ebx. OUT instruction (opcode found in the table at 0x10ce2bb0 by intrinsic number)
void __fastcall CgiExpandOUTP(TUPLE* t, TUPLE** args)
{
    INTRINTAB* e = IntrinOpTab;
    TUPLE* n;
    TUPLE* r;
    TUPLE* d;
    TUPLE* s2;
    TUPLE* s1;
    unsigned opc;

    while (INTR(t)->intrin != e->intrin)
        e++;
    opc = e->opcode;
    s1 = SzoRetypeLeaf(LVAL(args[1]), TYP(args[1]), 0);
    s2 = SzoRetypeLeaf(LVAL(args[0]), 0x1002, 0);
    n = TupMakeBinary(opc, TYP(args[1]), DST(LDEF(args[0])), s2, s1, TupInsertAfter, t);
    TupFree(DST(n));
    DST(n) = 0;
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        TupAppendSrc(n, TupMakeSymSet(MscGetSrcPasIndex(t)));
        TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
    }
    if (DST(t) != 0 && KIND(DST(t)) != TK_SYMSET) {
        TUPLE* v = NEXT(SRC(n));
        TUPLE* tr = v;
        if (((1 << KIND(v)) & 6) != 0 && v->u.reg.sym->def != 0) {
            tr = TupMakeTmpReg(TYP(v));
            tr->u.reg.sym->def = n;
            DST(n) = tr;
            tr->u.leaf.lflags |= 0x10;
            // the part of eax that has the operand's size
            for (tr->u.reg.reg = RegSym[1].base; tr->u.reg.reg->size != (TYP(tr) & 0xfff) * 8 || tr->u.reg.reg->offset != 0; tr->u.reg.reg = tr->u.reg.reg->equivNext)
                ;
        }
        {
            if (((TYP(tr) ^ TYP(DST(t))) & 0xfff) != 0) {
                TUPLE* cv = TupMakeUnary(OPCONVERT, TYP(DST(t)), TupMakeTmpReg(TYP(DST(t))), tr, TupInsertAfter, n);
                tr = DST(cv);
                tr->u.reg.sym->def = cv;
                n = cv;
            }
            n = TupMakeUnary(OP_MOV, TYP(DST(t)), DST(t), tr, TupInsertAfter, n);
            if (DST(t)->u.reg.sym->base->equivNext == 0) {
                DST(t)->u.reg.sym->def = n;
                MscUnlinkAndFreeArgs(t);
                return;
            }
            SymSetSyDef(DST(t)->u.reg.sym, n);
        }
    }
    MscUnlinkAndFreeArgs(t);
}

// 0x10c108d0 regs: t = param_3. IN instruction
void __fastcall CgiExpandINP(TUPLE* t, TUPLE** args)
{
    INTRINTAB* e = IntrinOpTab;
    unsigned opc;
    TUPLE* n;

    while (INTR(t)->intrin != e->intrin)
        e++;
    opc = e->opcode;
    if (DST(t) != 0 && KIND(DST(t)) != TK_SYMSET) {
        SYM* d;
        n = TupMakeUnary(opc, TYP(t), DST(t), SzoRetypeLeaf(LVAL(args[0]), 0x1002, 0), TupInsertAfter, t);
        d = DST(t)->u.reg.sym;
        if (d->base->equivNext == 0)
            d->def = n;
        else
            SymSetSyDef(d, n);
    } else {
        // result unused: read into the accumulator register of the right size anyway
        unsigned short ty = TYP(t);
        SYM* r = AccumulatorFor((ty & 0xfff) * 8);
        TUPLE* leaf = NewRegLeaf(ty, r, r);
        n = TupMakeUnary(opc, TYP(t), leaf, SzoRetypeLeaf(LVAL(args[0]), 0x1002, 0), TupInsertAfter, t);
    }
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        TupAppendSrc(n, TupMakeSymSet(MscGetSrcPasIndex(t)));
        TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
    }
    MscUnlinkAndFreeArgs(t);
}

// 0x10c10a40 regs: t = param_3 (esi/edi/ecx convention). `rep ins` / `rep outs`: pins the port (dx), the buffer
// (edi/esi) and the count (ecx) and emits the string instruction `opcode` (0x1c4 / 0x1c5) with type `ty`.
void __fastcall CgiExpandREP_INOUT(TUPLE* t, unsigned short ty, TUPLE** args, unsigned long opcode)
{
    SYM* bufReg = (opcode == 0x1c4) ? &RegSym[7] : &RegSym[8];       // DAT_10d0a210 / DAT_10d0a270
    TUPLE* port;
    TUPLE* buf;
    TUPLE* cnt;
    TUPLE* n;
    TUPLE* l;
    TUPLE* r;
    SYM* s;

    port = TupMakeUnary(LoMoveOpcode(0x2002), 0x2002, SzoRetypeLeaf(args[0], 0x2002, 0), 0, TupInsertBefore, t);
    s = SymMakeTmpReg(0x2002);
    port = TupMakeUnary(LoMoveOpcode(0x2002), 0x2002, NewRegLeaf(0x2002, s, s), SzoRetypeLeaf(args[0], 0x2002, 0), TupInsertBefore, t);
    DST(port)->u.reg.sym->def = port;
    DST(port)->u.reg.reg = &RegSym[11];         // dx (DAT_10d0a390)
    buf = LVAL(args[1]);
    s = SymMakeTmpReg(0x2004);
    r = TupMakeUnary(LoMoveOpcode(0x2004), 0x2004, NewRegLeaf(0x2004, s, s), buf, TupInsertBefore, t);
    DST(r)->u.reg.sym->def = r;
    DST(r)->u.reg.reg = bufReg;
    l = DST(r);
    LoMoveOpcode(0x2004);
    s = SymMakeTmpReg(0x2004);
    cnt = TupMakeUnary(0, 0x2004, NewRegLeaf(0x2004, s, s), 0, TupInsertBefore, t);
    DST(cnt)->u.reg.sym->def = cnt;
    DST(cnt)->u.reg.reg = &RegSym[2];           // ecx
    n = TupMakeMultiSrc(opcode, 0x2004, 0, port, l, DST(cnt), 0, TupInsertBefore, t);
    TupAppendDst(n, NewRegLeaf(0x2004, (SYM*)&RegSym[2], &RegSym[2]));
    TupAppendDst(n, NewRegLeaf(0x2004, (SYM*)&RegSym[bufReg->key], &RegSym[bufReg->key]));
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        for (l = SRC(t); l != 0; l = NEXT(l))
            if (KIND(l) == TK_SYMSET) {
                TupAppendSrc(n, l);
                break;
            }
        for (l = DST(t); l != 0; l = NEXT(l))
            if (KIND(l) == TK_SYMSET) {
                TupAppendDst(n, l);
                break;
            }
    }
    MscUnlinkAndFreeArgs(t);
}

// 0x10c10d20 regs: t = param_3. abs() for integers (cdq; xor; sub): returns the expansion's last tuple
TUPLE* __fastcall CgiExpandIABS(TUPLE* t, TUPLE** args)
{
    unsigned short ty;
    SYM* s;
    TUPLE* sign;
    TUPLE* x;
    TUPLE* r;

    switch (INTR(t)->intrin) {
    case 0xd: ty = 0x1001; break;
    case 0xe: ty = 0x1002; break;
    default:  ty = 0x1004; break;
    }
    {
        TUPLE* def = LDEF(args[0]);
        TUPLE* src = LVAL(args[0]);
        s = SymMakeTmpReg(ty);
        sign = LoMakeCDQ(ty, def, NewRegLeaf(ty, s, s), &src);
    }
    x = TupMakeTmpBinary(0x34 + 0, ty, sign, sign, TupInsertAfter, t);          // xor
    r = CgiExtraTmpregDst(x, sign->u.reg.sym, 1);
    r = TupMakeBinary(0x32, ty, DST(x), DST(x), r, TupInsertAfter, x);          // sub
    if (ISREGSYM(DST(t)) && DST(t)->u.reg.sym->def != 0) {
        if (DST(t)->u.reg.sym->base->equivNext == 0)
            DST(t)->u.reg.sym->def = r;
        else
            SymSetSyDef(DST(t)->u.reg.sym, r);
    }
    DST(t)->u.reg.reg = &RegSym[1];
    MscUnlinkAndFreeArgs(t);
    OPC(t) = OPILLEGAL;
    return sign;
}

// 0x10c10e30 regs: stack. Builds the scalar store/load of one piece of an inline block move.
// size (eax) selects the move: 8 = x87/SSE double, 16 = SSE (movaps/movups/movdqa), else an integer move of that size.
void __fastcall make_stinst(TUPLE* where, int size, TUPLE** src, TUPLE** dst, int direct, int off, int last,
                            unsigned pasDst, unsigned pasSrc, int useExtraTmp, enum BLKMOVXMMCOPY kind)
{
    unsigned opc;                                           // the load
    unsigned opc2;                                          // the store
    unsigned ty;
    TUPLE* tmp;
    TUPLE* st;
    TUPLE* o;
    TUPLE* l;

    if (size != 8) {
        if (size != 0x10) {
            ty = (unsigned short)(size | 0x1000);
            opc = OP_MOV;
        } else if (kind == 1) {
            opc = 0x181; ty = 0xf010;
        } else if (kind == 2) {
            opc = 0x182; ty = 0xf010;
        } else {
            if (direct != 0)
                ICE(0xb6b);
            opc = 0x11f; ty = 0xd010;
        }
        opc2 = opc;
    } else if (MODFLAGS450 < 3) {
        if (useExtraTmp == 0)
            ICE(0xb4e);
        ty = 0x5008;                                        // x87 double: fld / fstp
        if ((Module->flags44c & 0x8000000) == 0) {
            opc = 0x60; opc2 = 0x63;
        } else
            opc = opc2 = 0x246;
    } else {
        ty = 0xf008;                                        // SSE2 movq
        lowerGenIntSSE2Scalar = 1;
        opc = opc2 = 0x1fd;
    }
    if (direct == 0) {
        // load into a temporary, then store it
        tmp = TupMakeTmpUnary(opc, ty, MakeStinstOpr(*src, ty, off, pasSrc), TupInsertBefore, where);
        if ((ty >> 12) == 5)
            DST(tmp)->u.reg.reg = (Module->flags44c & 0x8000000) == 0 ? &RegSym[0x2f] : &RegSym[0x1f];
        o = MakeStinstOpr(*dst, ty, off, pasDst);
        st = TupMakeUnary(opc2, ty, o, DST(tmp), TupInsertAfter, tmp);
        if ((ty >> 12) == 5 && (Module->flags44c & 0x8000000) == 0)
            TupAppendDst(st, TupMakePhysReg(0x2f, ty));
        if (((1 << KIND(o)) & 6) != 0 && o->u.reg.sym->kind == SK_TMP) {
            if (o->u.reg.sym->base->equivNext == 0)
                o->u.reg.sym->def = st;
            else
                SymSetSyDef(o->u.reg.sym, st);
        }
        LoLegalizeTuple(tmp);
        LoLegalizeTuple(st);
    } else {
        // the value to store needs no load
        o = MakeStinstOpr(*dst, ty, off, pasDst);
        st = TupMakeUnary(opc2, ty, o, *src, TupInsertBefore, where);
        SRC(st)->u.h.type = ty;
        if (kind != 0)
            SseRetypeOpr(SRC(st), ty >> 12);
        else if (KIND(SRC(st)) != TK_CODEADDR && SRC(st)->u.sym.u.sym->ty != ty)
            SRC(st)->u.sym.u.sym = SymMakeEquiv(SRC(st)->u.sym.u.sym, ty, ty & 0xfff, 0);
        tmp = st;
    }
    if (last != 0) {
        l = *src;
        if (KIND(l) == TK_REG && l->u.reg.sym->def != 0 && (kind == 0 || OPC(l->u.reg.sym->def) != 0x1cf))
            *src = CgiExtraTmpregDst(tmp, l->u.reg.sym, 1);
        l = *dst;
        if (KIND(l) == TK_REG && l->u.reg.sym->def != 0)
            *dst = CgiExtraTmpregDst(st, l->u.reg.sym, 1);
    }
}

// 0x10c11100 regs: (instr eax?, leaf, def). Makes a fresh tmp of the type of the src sym `use` found in the
// instruction and (when `define`) makes `def` its defining tuple; colours it like the original with CgiColorTmpregs.
__declspec(noinline) TUPLE* __fastcall CgiExtraTmpregDst(TUPLE* instr, SYM* sym, int define)
{
    TUPLE* use = TupFindSrcSym(instr, sym);
    unsigned short ty = TYP(use);
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* r = NewRegLeaf(ty, s, s);

    if (define != 0) {
        TupAppendDst(instr, r);
        if (s->base->equivNext == 0)
            s->def = instr;
        else
            SymSetSyDef(s, instr);
    }
    CgiColorTmpregs(use, r);
    return r;
}

// 0x10c111b0 regs: use eax-ish, r = param_2. Gives `r` the same physical register as the leaf `use`
void __fastcall CgiColorTmpregs(TUPLE* use, TUPLE* r)
{
    SYM* reg = use->u.reg.reg;
    TUPLE* l;

    if (reg->kind == SK_REG) {
        // a hard register: pick the physical register of the same width/offset
        int off = use->u.reg.sym->offset;
        int sh = ((off >= 4) - 1) & off;
        SYM* base;
        for (base = reg->base; ((TYP(r) & 0xfff) * 8 != base->size) || (sh * 8 - base->offset != 0); base = base->equivNext)
            ;
        r->u.reg.reg = base;
        return;
    }
    // follow the chain of leaves carrying the same pseudo register
    {
        TUPLE* x = use;
        do {
            if (KIND(x) == TK_REG && x->u.reg.reg == reg) {
                SYM* nr = r->u.reg.reg;
                x->u.reg.reg = nr;
                CgiColorTmpregsDst(x, r, r, reg);
                break;
            }
            x = NEXT(x);
        } while (x != 0);
    }
}

// 0x10c11230 regs: instr eax, oldReg ebp (stack), y/r on the stack. Propagates register r's colour to the destination
// of the instruction defining `instr` and then to the src leaves of that def carrying oldReg.
void __fastcall CgiColorTmpregsDst(TUPLE* instr, TUPLE* y, TUPLE* r, SYM* oldReg)
{
    TUPLE* def = LDEF(instr);
    TUPLE* d = TupFindDstSym(def, oldReg);
    SYM* nr = r->u.reg.reg;
    TUPLE* x;

    d->u.reg.reg = nr;
    if (nr->kind == SK_TMP && nr->def == 0) {
        if (nr->base->equivNext != 0) {
            SymSetSyDef(nr, def);
        } else {
            nr->def = def;
            goto walk;
        }
    }
walk:
    for (x = SRC(def); x != 0; x = NEXT(x))
        if (KIND(x) == TK_REG && x->u.reg.reg == oldReg)
            return CgiColorTmpregs(x, d);
}

// 0x10c112b0 regs: stack. Emits one string-op instruction `opcode` (movs/stos/cmps/scas/lods) with its fixed
// registers: esi/edi/ecx in/out through tmps unless the allocator already has them (mask `regsHeld`).
TUPLE* __fastcall make_string_instr(unsigned long opcode, int type, TUPLE** dstLeaf, TUPLE** srcLeaf, TUPLE** cnt,
                                    TUPLE* where, unsigned keep, unsigned pasDst, unsigned pasSrc)
{
    // keep: bit (1 << register) set = the register is used again after this instruction, so it gets a new tmp
    unsigned reg = (*dstLeaf)->u.reg.reg->key;
    TUPLE* r;
    TUPLE* n;
    SYM* s;

    if (keep & (1u << reg)) {
        s = SymMakeTmpReg(0x1004);
        r = NewRegLeaf(0x1004, s, &RegSym[reg]);
    } else
        r = NewRegLeaf(0x1004, &RegSym[8], &RegSym[8]);
    n = TupMakeBinary(opcode, (TY)(type | 0x1000), r, *srcLeaf, *dstLeaf, TupInsertAfter, where);
    if (keep & (1u << (*dstLeaf)->u.reg.reg->key)) {
        *dstLeaf = r;
        SetSymDef(r->u.reg.sym, n);
    }
    if (cnt != 0) {
        TupAppendSrc(n, *cnt);
        reg = (*cnt)->u.reg.reg->key;
        if (keep & (1u << reg)) {
            s = SymMakeTmpReg(0x1004);
            *cnt = NewRegLeaf(0x1004, s, &RegSym[reg]);
            TupAppendDst(n, *cnt);
            SetSymDef((*cnt)->u.reg.sym, n);
        } else
            TupAppendDst(n, NewRegLeaf(0x1004, &RegSym[2], &RegSym[2]));
    }
    reg = (*srcLeaf)->u.reg.reg->key;
    if (keep & (1u << reg)) {
        s = SymMakeTmpReg(0x1004);
        *srcLeaf = NewRegLeaf(0x1004, s, &RegSym[reg]);
        TupAppendDst(n, *srcLeaf);
        SetSymDef((*srcLeaf)->u.reg.sym, n);
    } else if (opcode != 0x1c2 && opcode != 0x1c1 && opcode != 0x3b && opcode != 0x3a)
        TupAppendDst(n, TupMakePhysReg(7, 0x1004));
    if (pasDst != 0)
        TupAppendDst(n, TupMakeSymSet(pasDst));
    if (pasSrc != 0)
        TupAppendSrc(n, TupMakeSymSet(pasSrc));
    return n;
}

// 0x10c115f0 regs: size eax (1 = byte), value leaf param_4. Block memset: replicates the fill byte/word into a dword
// constant when the value is constant, otherwise multiplies by 0x01010101 (0x6e1 is the intrinsic's id).
TUPLE* __fastcall do_blksetval(TUPLE* where, TUPLE* valueLeaf, int size, unsigned long count, SYM* sym)
{
    TUPLE* def = LDEF(valueLeaf);
    TUPLE *c, *v, *tmp, *n, *se, *d, *last;
    TY ty;
    SYM* s;

    if (OPC(SRC(def)) == OPICONST) {
        unsigned k = *(unsigned*)&SRC(def)->u.icon.value;
        if (size == 1)
            k = (k << 8) | (u8)k;
        TYP(def) = 0x1004;
        SzoRetypeLeaf(SRC(def), 0x1004, 0);
        SzoRetypeLeaf(DST(def), 0x1004, 0);
        SzoRetypeLeaf(valueLeaf, 0x1004, 0);
        SzoRetypeLeaf(valueLeaf, 0x1004, 0);
        c = SRC(def);
        c->u.icon.value = TupFixIval((k << 16) | (u16)k, TYP(c));
        return force_regarg(valueLeaf, where, sym);
    }
    ty = (TY)((size != 1) + 0x1001);
    v = force_regarg(valueLeaf, where, sym);
    s = SymMakeTmpReg(0x1004);
    tmp = NewRegLeaf(0x1004, s, s);
    se = NewSideEffect(0x1004);
    TupAppendDst(se, tmp);
    tmp->u.reg.sym->def = se;
    TupInsertBefore(where, se);
    // intrinsic 0x6e1 replicates the byte or word through the register
    n = TupMakeTmpBinary(0x298, ty, TupMakeIntConst(0x1004, 0x6e1), TupMakeIntConst(0x1004, (int)count), TupInsertAfter, se);
    TupAppendDst(n, NewRegLeaf(0x9000, &RegSym[0x75], &RegSym[0x75]));
    if (PogoFlag != 0)
        n->u.ins.x20.pogo = where->u.ins.x20.pogo;
    d = DST(n);
    SzoRetypeLeaf(d, 0x1004, 0);
    last = TupAppendSrc(n, v);
    TupAppendSrc(n, NewRegLeaf(ty, SymMakeEquiv(tmp->u.reg.sym, ty, ty & 0xfff, 0), tmp->u.reg.sym));
    CgiColorTmpregs(last, d);
    if (sym != 0)
        return SzoMakeRetypeLeaf(d, sym->ty, 0);
    return d;
}

// 0x10c11890 regs: leaf eax. Makes sure the arg tmp `leaf` is loaded into the register `reg` (0 = any)
TUPLE* __fastcall force_regarg(TUPLE* leaf, TUPLE* where, SYM* reg)
{
    if (((1u << KIND(leaf)) & TK_SYMREF_MASK) != 0) {
        TUPLE* d = leaf->u.reg.sym->def;
        if (d != 0 && OPC(d) == OPARG) {
            TUPLE* src;
            if (reg != 0)
                return LoLoadRegArg(where, leaf);
            src = DST(d);
            src->u.reg.reg = leaf->u.reg.sym;
            leaf->u.reg.reg = leaf->u.reg.sym;
            OPC(d) = LoMOVorLEAHelper(SRC(d), 0);
            return leaf;
        }
    }
    if (leaf->u.reg.reg != reg && reg != 0) {
        TUPLE* n = TupMakePhysRegTmpReg(reg->key, 0x1004);
        tmpreg_mov(0x1004, where->u.ins.prev, n, leaf);
        leaf = n;
    }
    return leaf;
}

// 0x10c11920 regs: edi = type, eax = ?. Builds the memory operand for a block-move piece
__declspec(noinline) TUPLE* __fastcall MakeStinstOpr(TUPLE* base, unsigned short ty, int disp, unsigned pas)
{
    SYM* eq;
    TUPLE* n;

    if (KIND(base) == TK_REG)
        return TupMakeIndir(OPBASED, ty, 0, disp, base, 0, pas, 0xff);
    eq = SymMakeEquiv(base->u.sym.u.sym, ty, ty & 0xfff, disp);
    n = TupAlloc(TK_SYM);
    OPC(n) = OPC(base);
    n->u.sym.u.sym = eq;
    TYP(n) = ty;
    return n;
}

// 0x10c11970 regs: t eax. Turn an intrinsic into a call of the library function (floor, memcpy, memset, libm, ...)
TUPLE* __fastcall intrinsicToCall(TUPLE* t)
{
    unsigned short in = INTR(t)->intrin;
    int libm = 0;
    char* name;
    TUPLE* res;
    TUPLE* addr;
    SSR* lib;
    TUPLE* r;
    TUPLE* c;

    switch (in) {
    case 0x96: case 0xac:
        name = "_memcpy";
        break;
    case 0x97: case 0xad:
        name = "_memset";
        break;
    case 0xc4:
        return LoLowerTuple(TupChangeToCall(t, OPCALL, TupMakeUserAddr(libentry("_floor", 0, 0)), 0));
    case 0x5fd:
        return LoLowerTuple(TupChangeToCall(t, OPCALL, TupMakeUserAddr(libentry("__vcomp_fork", 0, 0)), 0));
    case 0x6f9:
        return LoLowerTuple(TupChangeToCall(t, OPCALL, TupMakeUserAddr(libentry("__vcomp_flush", 0, 0)), 0));
    default:
        name = CgiGetLibmName(t);
        libm = 1;
        break;
    }
    res = DST(t);
    if (res != 0 && ISREGSYM(res)) {
        if (libm) {
            TUPLE* args = SRC(t);
            Function->flags2 |= 8;
            r = TupMakeTmpReg((TYP(res) & 0xfff) | 0xe000);
            r->u.reg.reg = &RegSym[((TYP(res) & 0xfff) != 8) * 8 + 100];       // x87/xmm result register
            if (NEXT(SRC(t)) != 0)
                SRC(t) = MscRevList(args);
        } else {
            r = TupMakeTmpReg(0x1004);
            r->u.reg.reg = &RegSym[1];
        }
        r->u.reg.sym->def = t;
        TupUnlinkDst(t, res);
        TupPrependDst(t, r);
        if (libm) {
            r = TupMakeUnary(LoMoveOpcode(TYP(res)), TYP(res), res, r, TupInsertAfter, t);
            if (ISREGSYM(res) && res->u.reg.sym->def != 0)
                res->u.reg.sym->def = r;
        } else {
            r = TupMakeUnary(OP_MOV, 0x1004, res, r, TupInsertAfter, t);
            res->u.reg.sym->def = r;
        }
    }
    lib = libentry(name, 0, 0);
    addr = TupAlloc(TK_CODEADDR);
    OPC(addr) = OPEXTERNAL;
    TYP(addr) = TyPtrType;
    addr->u.sym.u.ssr = lib;
    c = TupChangeToCall(t, 0xe, addr, 0);
    LoAddCallScratchRegs(c);
    return c;
}

// 0x10c11b70 regs: chunk eax(param_1), bytes esi, isMem edi. Is unrolling a block move of `bytes` in `chunk`-sized moves
// cheaper than the rep-movs form (move count + remainder moves <= 6 or 4+1, /Os)?
__declspec(noinline) int __fastcall CgiBlkMovUnrollWorthIt(unsigned long bytes, unsigned long chunk, int hasTail)
{
    unsigned moves = bytes / chunk;
    int rem;
    int limit;
    int c;

    if ((int)moves > 0) {
        rem = 0;
        for (c = (int)chunk >> 1; c > 0; c >>= 1)
            if (bytes & c)
                rem++;
        moves += rem;
        if (Speed != 0)
            limit = (hasTail != 0) * 4 + 6;
        else
            limit = (hasTail != 0) + 4;
        if ((int)moves <= limit)
            return 1;
    }
    return 0;
}

// 0x10c11bc0 regs: leaf eax. Makes sure the SDSU (single-def, single-use) operand `leaf` can be reused for a block
// move: when its def can't be reused it is copied through a new tmp inserted before `where`.
void __fastcall CgiBlkMovLegalizeSdsu(TUPLE* leaf, TUPLE* where, TUPLE** out, int mode)
{
    SYM* sym = leaf->u.reg.sym;
    TUPLE* def = sym->def;
    TUPLE* cp;
    TUPLE* u;
    unsigned short ty;
    SYM* s;
    TUPLE* nl;

    if (mode < 2 && sym == leaf->u.reg.reg) {
        if (TupFindSrcSym(def, sym) != 0)
            return;
        for (u = SRC(def); ; u = NEXT(u)) {
            if (u == 0)
                return;
            if (KIND(u) == TK_REG && u->u.reg.reg == sym)
                break;
        }
    }
    ty = TYP(leaf);
    if (mode > 1) {
        nl = TupMakeSym(0x27a, ty, SymMakeTmpReg(ty));
        KIND(nl) = TK_REG;
        OPC(nl) = OPREG;
        nl->u.reg.reg = (SYM*)&DummyGlobreg;
    } else {
        s = SymMakeTmpReg(ty);
        nl = NewRegLeaf(ty, s, s);
    }
    cp = TupMakeUnary(OP_MOV, ty, nl, leaf, TupInsertBefore, where);
    if (mode == 1) {
        SYM* d = DST(cp)->u.reg.sym;
        if (d->base->equivNext == 0)
            d->def = cp;
        else
            SymSetSyDef(d, cp);
    }
    *out = DST(cp);
}

// 0x10c11ce0 regs: opr eax. Legalizes one operand of a block move (registers/sdsu stay, EA/INDIR addresses are loaded
// into a fresh tmp, kind 6 gets a copy)
void __fastcall CgiBlkMovLegalizeOpr(TUPLE* opr, TUPLE* where, TUPLE** out, int mode)
{
    unsigned kind = KIND(opr);
    TUPLE* cp;
    SYM* s;

    if (((1u << kind) & 0x18) == 0) {           // not a code/data address
        if (kind == 5) {
            // an EA operand: turn the output leaf into a symbol and copy the address into a tmp
            (*out)->u.h.kind = (KIND(*out) != TK_SYM) * 2 + 3;
            s = SymMakeTmpReg(0x1004);
            cp = TupMakeUnary(OP_LEA, 0x1004, NewRegLeaf(0x1004, s, s), *out, TupInsertBefore, where);
            if (cp->u.instr.dst->u.reg.sym->base->equivNext == 0)
                cp->u.instr.dst->u.reg.sym->def = cp;
            else
                SymSetSyDef(cp->u.instr.dst->u.reg.sym, cp);
            if (mode > 1) {
                TUPLE* v = TupMakeTmpVar(0x1004);
                v->u.h.kind = TK_REG;
                OPC(v) = OPREG;
                v->u.reg.reg = (SYM*)&DummyGlobreg;
                cp = TupMakeUnary(OP_MOV, 0x1004, v, DST(cp), TupInsertAfter, cp);
            }
            *out = DST(cp);
            return;
        }
        if (kind == 6) {
            TUPLE* tr = TupMakeTmpReg(TYP(opr));
            cp = TupMakeUnary(OP_MOV, TYP(opr), tr, opr, TupInsertBefore, where);
            if (DST(cp)->u.reg.sym->base->equivNext == 0)
                DST(cp)->u.reg.sym->def = cp;
            else
                SymSetSyDef(DST(cp)->u.reg.sym, cp);
            if (mode > 1) {
                TUPLE* v = TupMakeTmpVar(0x1004);
                v->u.h.kind = TK_REG;
                OPC(v) = OPREG;
                v->u.reg.reg = (SYM*)&DummyGlobreg;
                cp = TupMakeUnary(OP_MOV, 0x1004, v, DST(cp), TupInsertAfter, cp);
            }
            *out = DST(cp);
            return;
        }
        if (((1u << kind) & 6) != 0 && opr->u.reg.sym->def != 0)
            CgiBlkMovLegalizeSdsu(opr, where, out, mode);
    }
}

// 0x10c11ed0 regs: stack. Decides whether an inline block move should use 16-byte (movups/movaps) or 8-byte
// (movq) chunks. Returns 0 (no), 1 (16-byte chunks, *chunk = 0x10), 3 (8-byte chunks, *chunk = 8).
enum BLKMOVXMMCOPY __fastcall CgiBlkMovUseXmm(TUPLE* instr, TUPLE* dstArg, TUPLE* srcArg, int bytes, int fixedSize,
                                              int* chunk, int* count, int noAlign)
{
    int isSet = 0;
    TUPLE* d;
    TUPLE* s;
    int dstSimple;
    int srcSimple;
    unsigned k;

    *chunk = 0;
    *count = 0;
    if (MODFLAGS450 < 3 || Speed == 0 || Globopt_flag == 0 || FWvmSafe != 0)
        return 0;
    if (KIND(instr) == TK_INTRINSIC) {
        switch (INTR(instr)->intrin) {
        case 0x97:
        case 0xad:
            isSet = 1;
            break;
        case 0xac:
            break;
        default:
            return 0;
        }
        if (fixedSize == 0) {
            TUPLE* sz = LVAL(NEXT(NEXT(SRC(instr))));        // **(src)
            if (KIND(sz) != TK_ICONST)
                return 0;
            dstArg = SRC(instr);
            srcArg = NEXT(SRC(instr));
            bytes = (TYP(srcArg) & 0xfff) * (int)sz->u.icon.value;
        }
        s = LVAL(srcArg);
        d = LVAL(dstArg);
    } else {
        if (OPC(instr) != OPMBASSIGN)
            return 0;
        d = DST(instr);
        s = SRC(instr);
        bytes = TYP(instr) & 0xfff;
    }
    if (bytes != 0) {
        int dOK = 0;
        int sOK = 0;
        int dProm = 0;
        int sProm = 0;
        if (KIND(s) == TK_ICONST && *(int*)&s->u.icon.value == 0) {
            sOK = 1;
        } else {
            if (isSet)
                return 0;
            k = 1u << KIND(s);
            if ((k & 0xe) == 0) {
                if ((k & 0x60) == 0)
                    return 0;
            } else if ((k & 6) == 0 || s->u.reg.sym->def == 0) {
                SYM* ss = s->u.sym.u.sym;
                if (ss->alignCode == 5 && ((ss->fl7 & 0x10) != 0 || (ss->kind != 3 && ss->kind != 4 && ss->kind != 5 && ss->kind != 6)))
                    sOK = 1;
            }
        }
        k = 1u << KIND(d);
        if ((k & 0xe) == 0) {
            if ((k & 0x60) == 0)
                return 0;
        } else if ((k & 6) == 0 || d->u.reg.sym->def == 0) {
            SYM* ds = d->u.sym.u.sym;
            if (ds->alignCode == 5 && ((ds->fl7 & 0x10) != 0 || (ds->kind != 3 && ds->kind != 4 && ds->kind != 5 && ds->kind != 6)))
                dOK = 1;
        }
        if (CgiBlkMovUnrollWorthIt(bytes, 0x10, isSet)) {
            if (!sOK && MdmCanPromoteTupSym(0, s))
                sProm = 1;
            if (!dOK && MdmCanPromoteTupSym(0, d))
                dProm = 1;
            if ((sOK || sProm) && (dOK || dProm)) {
                *chunk = 0x10;
                if (sProm || dProm)
                    *count = (bytes + ((bytes >> 31) & 0xf)) >> 4;
                if (noAlign == 0) {
                    if (sProm)
                        MdmChangeTupSymAlign(s, 0x10);
                    if (dProm)
                        MdmChangeTupSymAlign(d, 0x10);
                }
                return 1;
            }
        }
        if (CgiBlkMovUnrollWorthIt(bytes, 8, isSet)) {
            *chunk = 8;
            return 3;
        }
    }
    return 0;
}

// 0x10c121b0 regs: stack. The body of an inline block move/set/compare: given the byte count (or element count), the
// element shift, the dst/src leaves and flags, emits either an unrolled sequence of moves (make_string_instr /
// make_stinst), xmm copies, or `mov ecx,count; rep movs/stos` with a word/byte tail.
// [condensed: structure follows the original; counts/regs are computed as in the Ghidra output]
static __forceinline TUPLE* BmGlobregTmp(TY ty)
{
    TUPLE* r = TupMakeTmpVar(ty);
    r->u.h.kind = TK_REG;
    OPC(r) = OPREG;
    r->u.reg.reg = (SYM*)&DummyGlobreg;
    return r;
}

// keep the address in a register candidate when it is used more than once
static __forceinline TUPLE* BmCopyToGlobreg(TUPLE* leaf, TUPLE* def)
{
    TY ty = TYP(leaf);
    return DST(TupMakeUnary(LoMoveOpcode(ty), ty, BmGlobregTmp(ty), leaf, TupInsertAfter, def));
}

void __fastcall blkmovbody(unsigned long nbytes, TUPLE* cntLeaf, TUPLE* cntVal, TUPLE* dst, TUPLE* src, int constCount,
                           int scaled, int elem, int isSet, TUPLE* t, int rem, int unused1, int unused2, int unused3)
{
    int useStinst = Speed;      // separate loads and stores instead of string instructions
    int off = 0;
    int stinst = 0;
    int xmm = 0;
    int xmmCount = 0;
    int big = 0;
    TUPLE* n = 0;               // the last string instruction
    TUPLE* k;
    TUPLE* fill = 0;            // the constant fill value, for the pieces of 4 bytes and less
    TUPLE* v;
    TUPLE* def;
    int chunk = 0;              // bytes per move
    unsigned moves = 0;
    unsigned cost;
    unsigned total = nbytes * elem;
    int c, unrolled, regIdx, op, opRep, more;
    unsigned i, keep;
    unsigned pasDst = 0, pasSrc = 0;

    // a whole variable that is also accessed in 8-byte pieces is copied in such pieces
    if (constCount != 0 && isSet == 0 && (nbytes & 7) == 0 && nbytes - 1 <= 0x2f) {
        v = LVAL(dst);
        if (KIND(v) == TK_DATAADDR && v->u.sym.u.sym->size == (int)nbytes)
            big = CgiCheckForLargeTypeCoverage(v->u.sym.u.sym, &stinst);
        if (big == 0) {
            v = LVAL(src);
            if (KIND(v) == TK_DATAADDR && v->u.sym.u.sym->size == (int)nbytes)
                big = CgiCheckForLargeTypeCoverage(v->u.sym.u.sym, &stinst);
        }
        if ((int)MODFLAGS450 < 3) {
            if (stinst == 0)
                goto standard;
        } else if (stinst != 0 && (((u8*)CurFunc)[0x1e] & 1) != 0)
            goto standard;
        if (big == 0)
            goto standard;
        if (big < 0)
            goto noxmm;
        chunk = big;
        moves = nbytes / big;
        useStinst = 1;
    } else {
standard:
        xmm = CgiBlkMovUseXmm(t, dst, src, total, 1, &chunk, &xmmCount, 0);
        if (xmm != 0) {
            moves = ((constCount != 0 ? nbytes >> (elem ^ 3) : nbytes) * 4) / chunk;
            useStinst = 1;
        } else {
noxmm:
            if (constCount != 0) {
                chunk = 4;
                moves = nbytes >> (elem ^ 3);
            } else {
                chunk = elem;
                moves = nbytes;
            }
        }
    }
    cost = moves;
    for (c = chunk >> 1; c > 0; c >>= 1)
        if (total & c)
            cost++;

    if (chunk > 4)
        unrolled = 1;
    else if (Speed != 0)
        unrolled = nbytes != 0 && (int)(((nbytes >> 1) & 1) + (nbytes >> 2) + (nbytes & 1)) <= (isSet != 0 ? 4 : 0) + 6;
    else
        unrolled = nbytes != 0 && moves <= (unsigned)((isSet != 0) + 4);

    if (isSet != 0) {
        op = 0x3b;              // stos
        opRep = 0x1c2;
        regIdx = 1;
        if (Globopt_flag != 0 && FWvmSafe == 0)
            pasDst = MscGetDstPasIndex(t);
    } else {
        op = 0x38;              // movs
        opRep = 0x1bf;
        regIdx = 7;
        if (Globopt_flag != 0 && FWvmSafe == 0) {
            pasDst = MscGetDstPasIndex(t);
            pasSrc = (INTR(t)->intrin == 0xa6 || INTR(t)->intrin == 0x34e) ? MscGetSrc2PasIndex(t) : MscGetSrcPasIndex(t);
        }
    }
    if (unrolled != 0 && useStinst != 0)
        regIdx = 0;             // any register will do
    if (isSet != 0 && (constCount != 0 || scaled != 0))
        src = do_blksetval(t, src, TYP(src) & 0xfff, nbytes, regIdx != 0 ? &RegSym[regIdx] : 0);

    // the source: use its value or address directly where the pieces can, else load the register
    def = ISREGSYM(src) ? LDEF(src) : 0;
    if (def != 0 && regIdx == 0
        && ((OPC(def) == OPARG
             && (KIND(SRC(def)) == TK_CODEADDR
                 || ((KIND(SRC(def)) == TK_DATAADDR
                      || (Globopt_flag != 0 && FWvmSafe == 0 && CgiCanLegalizeBlkMovOperand(SRC(def)) != 0))
                     && isSet == 0)))
            || xmm != 0)) {
        v = SRC(def);
        src = TupCopy(v);
        if (xmm != 0 && KIND(v) == TK_ICONST) {
            TY ty = (TY)(chunk | 0xf000);
            TUPLE* m;
            fill = TupCopy(v);
            m = TupMakeInstrNoSrc(0x1cf, ty, TupMakeTmpReg(ty), TupInsertBefore, def);      // xorps
            SetSymDef(DST(m)->u.reg.sym, m);
            if (moves != 1 || (chunk > 8 && (total & 8) != 0))
                m = TupMakeUnary(LoMoveOpcode(ty), ty, BmGlobregTmp(ty), DST(m), TupInsertAfter, m);
            src = DST(m);
        } else
            CgiBlkMovLegalizeOpr(v, def, &src, cost);
        TupRemove(def);
    } else {
        src = force_regarg(src, t, regIdx != 0 ? &RegSym[regIdx] : 0);
        if (Globopt_flag != 0 && FWvmSafe == 0 && xmm == 0 && ISREGSYM(src) && def != 0 && regIdx == 0
            && OPC(def) != OPARG && cost > 1)
            src = BmCopyToGlobreg(src, def);
    }

    // the destination likewise
    def = ISREGSYM(dst) ? LDEF(dst) : 0;
    if (def != 0 && regIdx == 0 && OPC(def) == OPARG
        && (KIND(SRC(def)) == TK_DATAADDR || KIND(SRC(def)) == TK_CODEADDR || xmm != 0
            || (Globopt_flag != 0 && FWvmSafe == 0 && CgiCanLegalizeBlkMovOperand(SRC(def)) != 0))) {
        dst = TupCopy(SRC(def));
        CgiBlkMovLegalizeOpr(SRC(def), def, &dst, cost);
        TupRemove(def);
    } else
        dst = force_regarg(dst, t, def != 0 && regIdx == 0 ? 0 : &RegSym[8]);
    dst = CgiHandleIntrinsicReturn(t, dst, 0);
    if (Globopt_flag != 0 && FWvmSafe == 0 && ISREGSYM(dst) && def != 0 && regIdx == 0 && OPC(def) != OPARG && cost > 1)
        dst = BmCopyToGlobreg(dst, def);

    if (unrolled != 0) {
        int tail = chunk;       // the size of the last piece
        def = LDEF(cntLeaf);
        TupUnlink(def);
        TupFree(def);
        if (xmm != 0)
            for (c = chunk >> 1; c > 0; c >>= 1)
                if (total & c)
                    tail = c;
        for (;;) {
            int cursor = off;
            for (i = 0; i < moves; i++) {
                if (xmm != 0)
                    more = chunk > tail;
                else
                    more = (constCount != 0 && chunk <= 4 && (moves << (elem ^ 3)) != nbytes) || i != moves - 1;
                keep = more != 0 ? (1u << regIdx) | 0x100 : 0;
                if (useStinst != 0)
                    make_stinst(t, chunk, &src, &dst, isSet, cursor, more, pasDst, pasSrc, stinst, xmm);
                else
                    n = make_string_instr(op, chunk, &dst, &src, 0, t->u.ins.prev, keep, pasDst, pasSrc);
                cursor += chunk;
            }
            if (chunk == 8 && (int)MODFLAGS450 < 3 && stinst == 0)
                LoLegalizeTuple(TupMakeInstr(0xe5, 0x8000, TupInsertBefore, t));       // emms
            if (useStinst != 0)
                off += i * chunk;
            else
                off = 0;
            if (xmm == 0 || chunk <= 4)
                break;
            chunk >>= 1;
            moves = (total & chunk) != 0;
            if (chunk == 4 && fill != 0)
                src = fill;
        }
    } else {
        // rep form: ecx = the count
        cntLeaf = force_regarg(cntLeaf, t, &RegSym[2]);
        if (constCount != 0 && nbytes == 0) {
            k = TupMakeIntConst(0x1004, elem ^ 3);
            tmpreg_instr(0x2b, &cntLeaf, &k, t->u.ins.prev);
            keep = (1u << regIdx) | (elem == 2 ? 0x104 : 0x100);
        } else {
            keep = 0;
            if (rem != 0) {
                k = TupMakeIntConst(0x1004, rem);
                tmpreg_instr(0x2b, &cntLeaf, &k, t->u.ins.prev);
            } else if (constCount != 0 && (moves << (elem ^ 3)) != nbytes)
                keep = (1u << regIdx) | 0x100;
        }
        n = make_string_instr(opRep, chunk, &dst, &src, &cntLeaf, t->u.ins.prev, keep, pasDst, pasSrc);
    }

    // the bytes left over
    if (constCount == 0)
        return;
    if (elem == 1) {
        if (nbytes == 0) {
            SYM* s = SymMakeTmpReg(0x1004);
            TUPLE* m;
            cntLeaf = NewRegLeaf(0x1004, s, &RegSym[2]);
            m = tmpreg_mov(0x1004, t->u.ins.prev, cntLeaf, cntVal);
            k = TupMakeIntConst(0x1004, 3);
            m = tmpreg_instr(0x2e, &cntLeaf, &k, m);
            make_string_instr(opRep, 1, &dst, &src, &cntLeaf, m, 0, pasDst, pasSrc);
            return;
        }
        if (nbytes & 2) {
            if (useStinst != 0 && unrolled != 0) {
                make_stinst(t, 0x1002, &src, &dst, isSet, off, nbytes & 1, pasDst, pasSrc, 0, xmm);
                off += 2;
            } else
                make_string_instr(op, 2, &dst, &src, 0, t->u.ins.prev, (nbytes & 1) ? (1u << regIdx) | 0x100 : 0, pasDst, pasSrc);
        }
        if (nbytes & 1) {
            if (useStinst != 0 && unrolled != 0)
                make_stinst(t, 1, &src, &dst, isSet, off, 0, pasDst, pasSrc, 0, xmm);
            else
                make_string_instr(op, 1, &dst, &src, 0, t->u.ins.prev, 0, pasDst, pasSrc);
        }
    } else if (nbytes == 0) {
        k = CgiAppendCCDst(n->u.ins.prev);
        tmpreg_instr(0x1cb, &cntLeaf, &k, t->u.ins.prev);       // adc ecx, ecx: the bit shifted out of the count
        make_string_instr(opRep, 2, &dst, &src, &cntLeaf, t->u.ins.prev, 0, pasDst, pasSrc);
    } else if (nbytes & 1) {
        if (useStinst != 0 && unrolled != 0)
            make_stinst(t, 2, &src, &dst, isSet, off, 0, pasDst, pasSrc, 0, xmm);
        else
            make_string_instr(op, 2, &dst, &src, 0, t->u.ins.prev, 0, pasDst, pasSrc);
    }
}

// 0x10c12e20 regs: instr eax. Makes sure the intrinsic's return value (dst) is produced in a real temp: if the dst is not
// a defined tmp, a MOV through a new tmp is inserted and the dst replaced.
TUPLE* __fastcall CgiHandleIntrinsicReturn(TUPLE* instr, TUPLE* ret, int unused)
{
    TUPLE* d = DST(instr);

    if (d != 0 && KIND(d) != TK_SYMSET) {
        if (!(ISREGSYM(d) && d->u.reg.sym->def != 0)) {
            SYM* s = SymMakeTmpReg(0x1004);
            TUPLE* r = TupAlloc(TK_REG);
            TUPLE* mv;
            OPC(r) = OPREG + 1;             // 0x27a
            TYP(r) = 0x1004;
            r->u.reg.sym = s;
            mv = TupMakeUnary(LoMOVorLEAHelper(ret, 0), 0x1004, d, r, TupInsertAfter, instr);
            (void)mv;
            TupReplaceDst(instr, d, r);
            if (s->base->equivNext == 0)
                s->def = instr;
            else
                SymSetSyDef(s, instr);
        }
        make_2dst(LoMOVorLEAHelper(ret, 0), 0x1004, DST(instr), &ret, instr->u.ins.prev);
        TupRemoveDst(instr, DST(instr));
    }
    return ret;
}

// 0x10c12f20 regs: t esi/edi, args = param_3. strcat: if the source is a constant string, its length is known: copy
// strlen(dst) + constant bytes; otherwise strlen both and copy the sum (the `rep movs` form of blkmovbody).
static __forceinline void CgiMoveArgBefore(TUPLE* arg, TUPLE* t)
{
    TUPLE* v = LVAL(arg);
    if (((1 << KIND(v)) & 6) != 0 && LDEF(v) != 0 && SduTreeHasSideEffect(LDEF(v))) {
        TUPLE* h = LDEF(LVAL(arg));
        SduHoistTuple(h);
        LoLegalizeTuple(h);
        TupMoveBefore(LDEF(arg), t);
    } else
        SduMoveTreeBefore(t, LDEF(arg));
}

void __fastcall do_strcat(TUPLE* t, TUPLE** args, int isWide)
{
    unsigned long len = 0;
    TUPLE *end = 0;                     // where the copy goes, and the start of the source string
    TUPLE *srcStart = 0;
    TUPLE *count, *cnt, *src, *n;
    TUPLE* v = LVAL(args[1]);

    if (KIND(v) == TK_DATAADDR && (v->u.sym.u.sym->fl7 & 0x80) && v->u.sym.u.sym->ssr != 0
        && GetCachedString((SYM*)v->u.sym.u.sym->ssr, 0, &len) != 0) {
        count = TupMakeIntConst(0x1004, (int)len);
    } else {
        len = 0;
        count = do_strlen2(t, args[1], &end, 2, isWide, 2, 0);
        n = TupMakeUnary(OP_MOV, 0x1004, TupMakeSym(OPLOCAL, 0x1004, SymMakeTmpReg(0x1004)), end, TupInsertBefore, t);
        srcStart = DST(n);
        n = TupMakeUnary(OP_MOV, 0x1004, TupMakeSym(OPLOCAL, 0x1004, SymMakeTmpReg(0x1004)), count, TupInsertAfter, n);
        count = DST(n);
        CgiMoveArgBefore(args[0], t);
    }
    do_strlen2(t, args[0], &end, 1, isWide, 1, 0);
    if (len == 0) {
        SYM* s;
        n = TupMakeTmpUnary(OP_MOV, 0x1004, srcStart, TupInsertBefore, t);
        src = DST(n);
        count = DST(TupMakeTmpUnary(OP_MOV, 0x1004, count, TupInsertAfter, n));
        s = SymMakeTmpReg(0x1004);
        cnt = NewRegLeaf(0x1004, s, &RegSym[2]);
        make_2dst(OP_MOV, 0x1004, cnt, &count, t->u.ins.prev);
    } else {
        cnt = DST(TupMakeTmpUnary(OPARG, 0x1004, TupMakeIntConst(0x1004, (int)(len >> 2)), TupInsertBefore, t));
        cnt->u.reg.reg = &RegSym[2];
        TupAppendSrc(t, cnt);
        args[2] = cnt;
        CgiMoveArgBefore(args[1], t);
        src = args[1];
        src->u.reg.reg = &RegSym[7];
    }
    blkmovbody(len, cnt, count, end, src, 1, 0, 1, 0, t, 0, 0, 0, 0);
}

// 0x10c132c0 regs: stack. strlen / wcslen of the string `strLeaf` as a scan loop (repne scasb-less compare loop):
// mode 0 = result is the length, 1 = result is the end pointer, 2 = used by strcat (end pointer, dst kept)
__forceinline static TUPLE* CgiCopyToTmp(TUPLE* leaf, TUPLE* where)
{
    TY ty = TYP(leaf);
    TUPLE* owner = 0;
    SYM* dummy;
    TUPLE* v;

    if (KIND(leaf) == TK_INDIR) {
        if ((leaf->u.mem.base == 0 || (owner = LoFindLinkedAddrReg1(leaf->u.mem.base, where, &dummy)) == 0) && leaf->u.mem.index != 0)
            owner = LoFindLinkedAddrReg1(leaf->u.mem.index, where, &dummy);
    }
    v = TupMakeTmpUnary(OP_MOV, ty, leaf, TupInsertBefore, where);
    if (TupReadsVolatile(leaf))
        TupVolatilize(v, 0);
    if (owner != 0) {
        TupAppendDst(v, owner);
        owner->u.reg.sym->def = v;
    }
    return v;
}

TUPLE* __fastcall do_strlen2(TUPLE* t, TUPLE* strLeaf, TUPLE** out, enum STRLEN_MODE mode, int isWide, int pasKind,
                             int unused)
{
    TY ety;                     // type of a character
    int esize;
    unsigned pas;
    TUPLE* defn;
    TUPLE* base;
    TUPLE* cur;
    TUPLE* p;                   // variable: the scan pointer
    TUPLE* start;               // variable: what the length is measured from
    TUPLE* ch;                  // variable: the character just read
    TUPLE* lbl;
    TUPLE* leaf;
    TUPLE* ins;
    TUPLE* cmp;
    TUPLE* res;
    SSR_LABEL* lab;

    if (isWide != 0) {
        ety = 0x1002;
        esize = 2;
    } else {
        ety = 0x1001;
        esize = 1;
    }
    if (Globopt_flag != 0 && FWvmSafe == 0)
        pas = pasKind == 1 ? MscGetSrcPasIndex(t) : MscGetSrc2PasIndex(t);
    else
        pas = 0;
    defn = LDEF(strLeaf);
    base = SRC(defn);
    TupUnlinkSrc(defn, base);
    TupUnlink(defn);
    TupFree(defn);
    {
        int op = LoMOVorLEAHelper(base, 0);
        SYM* s = SymMakeTmpReg(TYP(base));
        leaf = NewRegLeaf(TYP(base), s, s);
        ins = TupMakeUnary(op, TYP(base), leaf, base, TupInsertBefore, t);
        leaf->u.reg.sym->def = ins;
    }
    cur = DST(ins);
    if (mode == 1) {
        ins = TupMakeTmpBinary(OP_ADD, TYP(cur), cur, TupMakeIntConst(TYP(cur), -esize), TupInsertBefore, t);
        LoLinkTmpregs(ins, 0);
        cur = DST(ins);
    }
    p = TupMakeSym(OPLOCAL, TYP(cur), SymMakeTmpReg(TYP(cur)));
    TupMakeUnary(OP_MOV, TYP(cur), p, cur, TupInsertBefore, t);
    start = strLeaf;
    if (mode != 1 || (DST(t) != 0 && KIND(DST(t)) != TK_SYMSET)) {
        cur = DST(TupMakeTmpUnary(OP_MOV, TYP(base), p, TupInsertBefore, t));
        if (mode != 2) {
            TUPLE* ea = TupAlloc(TK_EA);
            OPC(ea) = OPBASED;
            TYP(ea) = TYP(base);
            ea->u.mem.sym = 0;
            ea->u.mem.disp = esize;
            if (cur != 0) {
                if (ISKIND_LEAF(cur)) {
                    if (cur->u.leaf.lflags & 0x10)
                        cur = TupCopy(cur);
                    cur->u.leaf.lflags |= 0x10;
                }
                cur->u.leaf.lflags |= 0x20;
                ea->u.mem.base = cur;
            }
            cur = DST(TupMakeTmpUnary(OP_LEA, TYP(base), ea, TupInsertBefore, t));
        }
        start = TupMakeSym(OPLOCAL, TYP(base), SymMakeTmpReg(TYP(base)));
        TupMakeUnary(OP_MOV, TYP(cur), start, cur, TupInsertBefore, t);
    }
    // loop: ch = *p; p += size; if (ch != 0) goto loop
    lab = newlabel();
    lbl = TupAlloc(TK_LABEL);
    lbl->u.label.i.x24.label = lab;
    OPC(lbl) = OPLABEL;
    lab->tuple = lbl;
    lbl->u.ins.line = 0;
    lab->flags |= 4;
    TupInsertBefore(t, lbl);
    {
        SYM* s = SymMakeTmpReg(TYP(p));
        TUPLE* opr;
        leaf = NewRegLeaf(TYP(p), s, s);
        ins = TupMakeUnary(OP_MOV, TYP(p), leaf, p, TupInsertBefore, t);
        leaf->u.reg.sym->def = ins;
        opr = MakeStinstOpr(DST(ins), ety, mode == 1 ? esize : 0, pas);
        s = SymMakeTmpReg(ety);
        leaf = NewRegLeaf(ety, s, s);
        ins = TupMakeUnary(OP_MOV, ety, leaf, opr, TupInsertBefore, t);
        leaf->u.reg.sym->def = ins;
    }
    cur = DST(ins);
    ch = TupMakeSym(OPLOCAL, TYP(cur), SymMakeTmpReg(TYP(cur)));
    TupMakeUnary(OP_MOV, ety, ch, cur, TupInsertBefore, t);
    if (isWide != 0)
        ins = TupMakeBinary(OP_ADD, TYP(p), p, p, TupMakeIntConst(TYP(p), esize), TupInsertBefore, t);
    else
        ins = TupMakeUnary(0x21, TYP(p), p, p, TupInsertBefore, t);        // inc
    res = DST(ins);
    cmp = LoMakeTmp(0x2f, ety, ch, TupMakeIntConst(ety, 0), t);
    TupMakeBranch(0xf, CC_NE, lbl, DST(cmp), cmp, TupInsertBefore, t);
    if (mode != 1) {
        cur = DST(TupMakeTmpUnary(OP_MOV, TYP(p), p, TupInsertBefore, t));
        ins = LoMakeTmp(OP_SUB, TYP(cur), cur, start, t);
        LoLinkTmpregs(ins, 0);
        res = DST(ins);
        if (mode == 0) {
            if (isWide != 0) {
                ins = LoMakeTmp(0x29, TYP(res), res, TupMakeIntConst(TYP(res), 1), t);     // bytes to characters
                LoLinkTmpregs(ins, 0);
                return DST(ins);
            }
            return res;
        }
    }
    if (mode == 2) {
        *out = DST(CgiCopyToTmp(start, t));
    } else if (mode == 1) {
        *out = force_regarg(DST(CgiCopyToTmp(p, t)), t, &RegSym[8]);
        if (DST(t) != 0 && KIND(DST(t)) != TK_SYMSET) {
            ins = CgiCopyToTmp(start, t);
            ins = TupMakeUnary(OP_MOV, TYP(start), DST(t), DST(ins), TupInsertBefore, t);
            if (ISREGSYM(DST(ins)) && DST(ins)->u.reg.sym->def != 0) {
                if (DST(ins)->u.reg.sym->base->equivNext == 0)
                    DST(ins)->u.reg.sym->def = ins;
                else
                    SymSetSyDef(DST(ins)->u.reg.sym, ins);
            }
            TupRemoveDst(t, DST(t));
        }
    }
    return res;
}

// 0x10c13a60 regs: instr in eax (TUPLE** where). `reg = reg <op> k`: a new tmp coloured like *leaf, defined by a
// unary (when `other` is 0) or binary instruction `opcode` inserted after `where`
TUPLE* __fastcall tmpreg_instr(unsigned long opcode, TUPLE** leaf, TUPLE** other, TUPLE* where)
{
    TUPLE* old = *leaf;
    TUPLE* src = other != 0 ? *other : 0;
    SYM* s = SymMakeTmpReg(0x1004);
    TUPLE* r = NewRegLeaf(0x1004, s, &RegSym[old->u.reg.reg->key]);
    TUPLE* n;

    *leaf = r;
    if (src != 0)
        n = TupMakeBinary(opcode, 0x1004, r, old, src, TupInsertAfter, where);
    else
        n = TupMakeUnary(opcode, 0x1004, r, old, TupInsertAfter, where);
    SetSymDef(r->u.reg.sym, n);
    return n;
}

// 0x10c13b50 regs: where eax. mov `dst`, src after `where`, recording the def
TUPLE* __fastcall tmpreg_mov(unsigned short ty, TUPLE* where, TUPLE* dst, TUPLE* src)
{
    TUPLE* n = TupMakeUnary(OP_MOV, 0x1004, dst, src, TupInsertAfter, where);
    SYM* s = dst->u.reg.sym;

    if (s->base->equivNext == 0)
        s->def = n;
    else
        SymSetSyDef(s, n);
    return n;
}

// 0x10c13bb0 regs: func eax, t edi. Entry point of the cgintrin pass for one OPINTRINSIC: string functions under /Wvm go to
// the Msc* routines; MB allocation bookkeeping; pointer-argument fixups; FP args moved to XMM.
TUPLE* __fastcall CgiIntrin(FUNC* f, TUPLE* t)
{
    if ((TYP(t) & 0xf000) == 0x5000)
        return t;
    switch (INTR(t)->intrin) {
    case 0xa3:
        return MscStringSet(f, t, 0);
    case 0xa4:
        return MscStringCopy(f, t, 0);
    case 0x34b:
        return MscStringSet(f, t, 1);
    case 0x34c:
        return MscStringCopy(f, t, 1);
    case 0xa5: case 0xaa: case 0x34d:
        if (Wvm_flag != 0)
            return MscCompare(f, t);
        break;
    case 0xa6: case 0x34e:
        if (Wvm_flag != 0)
            return MscStringCat(f, t);
        break;
    case 0xa7: case 0x34f:
        if (Wvm_flag != 0)
            return MscStringLen(f, t);
        break;
    case 0x32d: case 0x32e:
        return CgiReaderRot64(f, t);
    case 0xa8:
        SzoRetypeLeaf(SRC(t), 0x2001, 0);
        TYP(t) = 0x2001;
        break;
    case 0xdf: {
        // _MBARG: note the OPMBALLO position in MBAlloMap, drop the size operand and fold the copy chain
        TUPLE* d = LDEF(NEXT(SRC(t)));
        TUPLE* pos = LDEF(SRC(d));
        MBALLOMAP* m = (MBALLOMAP*)getmem(0, 0xc);
        TUPLE* use;
        TUPLE* a;
        TUPLE* l;
        TUPLE* sz;
        SYM* sizeSym;

        m->next = MBAlloMap;
        m->t = pos;
        m->pos = t;
        MBAlloMap = m;
        sz = LDEF(NEXT(SRC(pos)));
        sizeSym = SRC(sz)->u.reg.sym;
        if ((f->flags & 0x40000) == 0) {
            TupRemove(sz);
            SymFree(NEXT(SRC(pos))->u.reg.sym);
            TupRemoveSrc(pos, NEXT(SRC(pos)));
        }
        a = LDEF(SRC(t));
        l = SRC(a);
        if (ISREGSYM(l) && l->u.reg.sym->def != 0)
            a = l->u.reg.sym->def;
        else {
            a = TupFindDefSym(a, l->u.reg.sym, &use);
            if (OPC(a) == OPASSIGN) {
                l = SRC(a);
                if (ISREGSYM(l) && l->u.reg.sym->def != 0)
                    a = l->u.reg.sym->def;
            }
        }
        if (OPC(a) == 0x2db)
            a = LDEF(SRC(a));
        for (l = NEXT(SRC(a)); l != 0; l = NEXT(l))
            if (ISREGSYM(l) && l->u.reg.sym->def != 0) {
                use = l->u.reg.sym->def;
                if ((OPC(use) == 0x28a || OPC(use) == 0x29d) && KIND(SRC(use)) == TK_SYM &&
                    SRC(use)->u.reg.sym == sizeSym)
                    break;
            }
        TupReplaceSrc(use, SRC(use), SRC(d));
        d->u.ins.prev->u.h.next = NEXT(d);
        NEXT(d)->u.ins.prev = d->u.ins.prev;
        TupFree(d);
        SymFree(NEXT(SRC(t))->u.reg.sym);
        TupRemoveSrc(t, NEXT(SRC(t)));
        TupMoveBefore(LDEF(SRC(t)), t);
        break;
    }
    }
    if ((unsigned short)(TYP(t) >> 12) == 0xd || (unsigned short)(TYP(t) >> 12) == 0xe ||
        (unsigned short)(TYP(t) >> 12) == 0xf) {
        if ((IntrinOpcodeMap[INTR(t)->intrin].f4 & 0x80) != 0 && INTR(t)->intrin != 0x5d7)
            CgiProcessPtrArg(SRC(t), t);
        if (MODFLAGS450 != 2 && MODFLAGS450 != 3) {
            TUPLE* l;
            int any = 0;
            int dbl = 0;
            for (l = SRC(t); l != 0; l = NEXT(l))
                if ((TYP(l) & 0xf000) == 0x5000) {
                    any = 1;
                    if ((TYP(l) & 0xfff) == 8)
                        dbl = 1;
                }
            if (any)
                SseExprFloatToXmm(t, dbl);
        }
    }
    return t;
}

// 0x10c13f90 regs: t eax. For intrinsics listed in _Intrin_regarg (0x44-byte rows, 5 dwords), pins each argument
// tmp to the listed register (by size), unless it already has a register or is a SYMSET/REGSET
void __fastcall IntrinRegarg(TUPLE* t)
{
    unsigned row;
    TUPLE* l;
    int* rg;

    for (row = 0; row < sizeof(Intrin_regarg) / sizeof(Intrin_regarg[0]); row++)
        if (Intrin_regarg[row].intrin == INTR(t)->intrin)
            goto found;
    return;
found:
    rg = Intrin_regarg[row].reg;
    for (l = SRC(t); l != 0; l = NEXT(l), rg++) {
        int reg = *rg;
        SYM* p;
        TUPLE* d;
        if (KIND(l) == TK_SYMSET || KIND(l) == TK_REGSET || (l->u.leaf.lflags & 0x20) != 0 ||
            (KIND(l) == TK_REG && l->u.reg.sym->kind == SK_REG))
            continue;
        if ((Module->flags44c & 0x8000000) != 0 && (RegAttrib[reg] & 0x30) != 0)
            continue;
        for (p = RegSym[reg].base; (TYP(l) & 0xfff) * 8 != p->size || p->offset != 0; p = p->equivNext)
            ;
        l->u.reg.reg = p;
        d = DST(l->u.reg.sym->def);
        for (p = RegSym[reg].base; (TYP(d) & 0xfff) * 8 != p->size || p->offset != 0; p = p->equivNext)
            ;
        d->u.reg.reg = p;
    }
}

// 0x10c14100 regs: leaf eax. Inserts an OPSIDEEFFECT consuming `leaf` right after the leaf's def, and retypes the def's
// opcode through LoMOVorLEAHelper
void __fastcall CgiInsertSideEffect(TUPLE* leaf)
{
    TY ty = TYP(leaf);
    TUPLE* se = TupAlloc(TK_EHINSTR);
    TUPLE* d;

    se->u.h.iflags |= 1;
    se->u.ins.line = LineOffset;
    OPC(se) = OPSIDEEFFECT;
    TYP(se) = ty;
    TupAppendSrc(se, leaf);
    d = leaf->u.reg.sym->def;
    se->u.h.next = d->u.h.next;      // TupInsertAfter inlined
    d->u.h.next = se;
    se->u.ins.prev = d;
    se->u.h.next->u.ins.prev = se;
    OPC(d) = LoMOVorLEAHelper(SRC(d), 0);
}

// 0x10c14170 regs: sym eax(param_3), out ecx. Does the set of equivalent syms (SYM chain through equivNext) cover the whole
// of the base with 8-byte pieces of fp/xmm type? Returns 8 when so (and sets *flag), else 0.
int __fastcall CgiCheckForLargeTypeCoverage(SYM* base, int* flag)
{
    FBV* bv = FbvCreate(8, base->size);
    char align = base->alignCode;
    int cover = 0;
    int allX87 = 1;
    SYM* s = base;
    int alignMask = 2 << (align - 1);

    if (base->base != base)
        return 0;
    do {
        if (s->size == base->size &&
            (((int)MODFLAGS450 >= 3 && (s->ty & 0xf000) == 0xd000) || ((int)MODFLAGS450 >= 2 && (s->ty & 0xf000) == 0xc000))) {
            if (flag != 0)
                *flag = 0;
            { int k = (signed char)bv->kind; *(SBV**)bv = rgbvFreeList[k]; rgbvFreeList[k] = (SBV*)bv; }
            return s->size;
        }
        if (s->size == 8 && (s->ty >> 12) != 6 && (s->ty >> 12) != 7 && ((s->offset + alignMask) & 7) == 0) {
            int o;
            if ((s->ty >> 12) != 5)
                allX87 = 0;
            cover++;
            for (o = s->offset; o < s->offset + 8; o++)
                bv->bits[(unsigned)o >> 6] |= BIT_masks[o & 63];
        }
        s = s->equivNext;
    } while (s != 0);
    if (cover > 0 && base->size > 0) {
        int o;
        for (o = 0; o < base->size; o++)
            if (!(bv->bits[(unsigned)o >> 6] & BIT_masks[o & 63])) {
                cover = 0;
                break;
            }
    }
    if (flag != 0)
        *flag = allX87;
    { int k = (signed char)bv->kind; *(SBV**)bv = rgbvFreeList[k]; rgbvFreeList[k] = (SBV*)bv; }
    return -(cover != 0) & 8;
}

// 0x10c14330 regs: t = param_3, args = param_4. Inline block move/set (_memcpy/_memset/_memmove-class intrinsics and
// OPMBASSIGN): picks the element size (1/2/4) from the constant length and alignment, legalizes both operands and
// emits it with blkmovbody.
// [condensed from the Ghidra output]
static __forceinline int BmLog2(unsigned n)
{
    int k = 0;
    while ((n >>= 1) != 0)
        k++;
    return k;
}

// A non-constant count known to be a multiple of 4 bytes (from `lea [i*4+d]` or `shl`): the count in dwords.
// Returns the leaf to count with, or 0.
static __forceinline TUPLE* BmCountInDwords(TUPLE* arg, TUPLE* s, int elem)
{
    TUPLE* w = LDEF(arg);
    TUPLE *p, *q, *l, *m, *c;

    for (p = w->u.ins.prev; p != 0 && KIND(p) != TK_BLOCK; p = p->u.ins.prev)
        if ((p->u.h.iflags & 1) != 0 && TupFindDstSym(p, s->u.reg.sym) != 0)
            break;
    if (p == 0 || KIND(p) == TK_BLOCK)
        return 0;
    q = p;
    if (OPC(p) == OP_MOV && ISREGSYM(SRC(p)) && LDEF(SRC(p)) != 0)
        q = LDEF(SRC(p));
    if (OPC(q) == OP_LEA) {
        l = SRC(q);
        if (OPC(l) != 0x27f || (l->u.leaf.lflags & 0xf) != (4 >> elem) || (l->u.mem.disp % 4) != 0)
            return 0;
    } else if (OPC(q) == 0x2a) {
        l = NEXT(SRC(q));
        if (KIND(l) != TK_ICONST || l->u.icon.value < 2)
            return 0;
    } else
        return 0;
    m = TupMakeTmpUnary(OP_MOV, 0x1004, s, TupInsertBefore, w);
    SetSymDef(DST(m)->u.reg.sym, m);
    c = TupMakeTmpBinary(0x2b, 0x1004, DST(m), TupMakeIntConst(0x1004, 2), TupInsertBefore, w);
    SetSymDef(DST(c)->u.reg.sym, c);
    DST(c)->u.reg.reg = DST(m)->u.reg.reg;
    TupReplaceSrc(w, s, DST(c));
    return DST(c);
}

void __fastcall do_blkmov(TUPLE* t, TUPLE** args, int elem, int isSet, int unusedFlag)
{
    TUPLE* sizeVal = LVAL(args[2]);
    TUPLE* cntLeaf = args[2];
    TUPLE *d, *s, *m, *useDef;
    unsigned nbytes = 0;
    int constCount = 0;         // the byte count is turned into dwords here, with a tail
    int scaled = 0;             // the count is already in elements of 4 bytes
    int rem = 0;

    if (KIND(sizeVal) == TK_ICONST) {
        nbytes = *(unsigned*)&sizeVal->u.icon.value;
        if (nbytes == 0) {
            CgiInsertSideEffect(args[1]);
            CgiInsertSideEffect(args[2]);
            if (DST(t) != 0 && KIND(DST(t)) != TK_SYMSET) {
                d = LDEF(args[0]);
                OPC(d) = LoMOVorLEAHelper(SRC(d), 0);
                TupReplaceDst(d, DST(d), DST(t));
                if (ISREGSYM(DST(d)) && LDEF(DST(d)) != 0)
                    LDEF(DST(d)) = d;
                return;
            }
            CgiInsertSideEffect(args[0]);
            return;
        }
        sizeVal->u.icon.value = nbytes;
    }
    if (isSet != 0 && elem == 1) {
        d = LDEF(args[1]);
        if ((TYP(d) & 0xfff) != 1) {
            s = SRC(d);
            if (KIND(s) == TK_DATAADDR || KIND(s) == TK_CODEADDR) {
                m = TupMakeTmpUnary(LoMOVorLEAHelper(s, 0), TYP(s), s, TupInsertBefore, LDEF(args[2]));
                TupReplaceSrc(d, s, DST(m));
            }
            SzoResizeInstr(d, 1);
        }
        SzoRetypeLeaf(args[1], 0x1001, 0);
    } else if (elem == 4)
        goto emit;
    if (INTR(t)->w36 != 0)
        goto emit;
    if (OPC(sizeVal) == OPICONST) {
        constCount = nbytes != 0;
        sizeVal->u.icon.value >>= elem ^ 3;
        goto emit;
    }
    {
        int isRS = ISREGSYM(sizeVal);
        if (isRS && LDEF(sizeVal) != 0 && OPC(LDEF(sizeVal)) == OP_MOV) {
            useDef = LDEF(sizeVal);
            s = SRC(useDef);
        } else {
            s = sizeVal;
            useDef = LDEF(args[2]);
        }
        if (ISREGSYM(s)) {
            d = LDEF(s);
            if (d != 0 && OPC(d) == OP_LEA && OPC(SRC(d)) == 0x27f) {
                TUPLE* ea = SRC(d);
                unsigned scale = ea->u.leaf.lflags & 0xf;
                int disp = ea->u.mem.disp;
                if ((int)scale == (4 >> elem) && disp % 4 == 0) {
                    TUPLE* idx = ea->u.mem.index;
                    TUPLE* k = disp != 0 ? TupMakeIntConst(0x1004, disp / 4) : 0;
                    OPC(d) = OP_MOV;
                    scaled = 1;
                    elem = 4;
                    TupReplaceSrc(d, ea, TupMakeReg(OPREG, TYP(idx), idx->u.reg.sym, idx->u.reg.reg));
                    if (k != 0) {
                        m = TupMakeTmpBinary(0x2d, 0x1004, DST(d), k, TupInsertAfter, d);
                        DST(m)->u.reg.reg = SRC(m)->u.reg.reg;
                        TupReplaceSrc(useDef, s, DST(m));
                        sizeVal = DST(m);
                    }
                    goto emit;
                }
                if ((1 << scale) > elem && disp == 0) {
                    int n = elem << scale;
                    if (Speed == 0 || n >= 4) {
                        scaled = 1;
                        elem = n < 4 ? n : 4;
                        ea->u.leaf.lflags ^= (ea->u.leaf.lflags ^ (scale - BmLog2(elem))) & 0xf;
                        goto emit;
                    }
                }
            } else if (d == 0 && s->u.reg.sym->kind == SK_TMP) {
                m = BmCountInDwords(args[2], s, elem);
                if (m != 0) {
                    sizeVal = m;
                    elem = 4;
                    scaled = 1;
                    goto emit;
                }
            }
        }
        if (isRS && (d = LDEF(sizeVal)) != 0 && OPC(d) == 0x2e && KIND(NEXT(SRC(d))) == TK_ICONST
            && (*(unsigned*)&NEXT(SRC(d))->u.icon.value & 3) == 0) {
            rem = elem ^ 3;             // and n, ~3: shift the count, no tail
            elem = 4;
            scaled = 1;
            goto emit;
        }
        cntLeaf = LoLoadRegArg(t, args[2]);
        constCount = 1;
        if (elem == 1) {
            TUPLE* tmp = TupMakeTmpReg(0x1004);
            make_2dst(OP_MOV, 0x1004, tmp, &cntLeaf, t->u.ins.prev);
            sizeVal = tmp;
        }
    }
emit:
    blkmovbody(nbytes, cntLeaf, sizeVal, args[0], args[1], constCount, scaled, elem, isSet, t, rem, 0, 0, 0);
}

// 0x10c14920 regs: t eax. Struct (block) operation: OPMBASSIGN -> struct_mov, otherwise struct_arg
TUPLE* __fastcall CgiStructOp(TUPLE* t)
{
    if (OPC(t) == OPMBASSIGN)
        return struct_mov(t);
    return struct_arg(t);
}

// 0x10c14950 regs: t esi. OPMBASSIGN of an aggregate: becomes a call of the memcpy intrinsic (make_memcpy), unless the
// destination is a block-typed defined tmp (nothing to do)
TUPLE* __fastcall struct_mov(TUPLE* t)
{
    TUPLE* d = DST(t);
    TUPLE* s;
    TUPLE* sz;
    TUPLE* n;
    TUPLE* dstAddr;
    unsigned pasD, pasS;
    TUPLE* a;
    TUPLE* b;

    if (((1u << KIND(d)) & 6) && d->u.reg.sym->def != 0 && ((TYP(d) >> 12) == 6 || (TYP(d) >> 12) == 7))
        return t;
    s = SRC(t);
    if (((1u << KIND(s)) & 6) && s->u.reg.sym->def != 0 && ((TYP(s) & 0xf000) == 0x6000 || (TYP(s) & 0xf000) == 0x7000) &&
        OPC(s->u.reg.sym->def) == OPMBASSIGN) {
        TupReplaceSrc(t, s, SRC(s->u.reg.sym->def));
        TupRemove(s->u.reg.sym->def);
    }
    dstAddr = DST(t);
    if (NEXT(dstAddr) != 0 && KIND(NEXT(dstAddr)) != TK_SYMSET)
        ;
    sz = TupAlloc(TK_ICONST);
    sz->u.icon.value = TYP(t) & 0xfff;
    OPC(sz) = OPICONST;
    TYP(sz) = 0x1004;
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        pasD = 0;
        pasS = 0;
        if (KIND(dstAddr) == TK_INDIR) {
            pasD = dstAddr->u.mem.pas;
            pasD = *(unsigned*)((char*)*(void**)dstAddr->u.mem.hshVar + 0x5f);
        }
        s = SRC(t);
        if (KIND(s) == TK_INDIR) {
            pasS = s->u.mem.pas;
            if (s->u.mem.base != 0 && ItfPartialInterf(s->u.mem.base, dstAddr) != 0) {
                SYM* tmp = SymMakeTmpReg(0x1004);
                TupMakeUnary(OP_MOV, 0x1004, TupMakeReg(OPREG, 0x1004, tmp, tmp), s->u.mem.base, TupInsertBefore, t);
                TupReplaceSrc(t, s->u.mem.base, 0);
            }
        }
    }
    a = map_addr(dstAddr, 0, 0);
    b = map_addr(SRC(t), 0, 0);
    n = make_memcpy(dstAddr, a, b, sz, t, pasD, pasS, TupInsertBefore);
    t->u.ins.prev->u.h.next = t->u.h.next;   // TupUnlink 10bf0e70 inlined (no null tests used here)
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
    return n;
}

// 0x10c14b60 regs: t. A struct argument pushed on the stack: allocates its aligned size on the stack (sub esp, size when
// the stack probe isn't needed) and hands the pieces to LoMbArg
TUPLE* __fastcall struct_arg(TUPLE* t)
{
    int len = MscAlignedDataLength(t);
    TUPLE* sz = TupAlloc(TK_ICONST);

    OPC(sz) = OPICONST;
    TYP(sz) = 0x1004;
    sz->u.icon.value = len;
    if (LoCheckStack(t, 0, sz) == 0) {
        TUPLE* esp = NewRegLeaf(0x1004, (SYM*)&RegSym[5], &RegSym[5]);
        TupMakeBinary(0x32, 0x1004, esp, esp, sz, TupInsertBefore, t);
    }
    return LoMbArg(t, TupFindSrcRegInterf(t, &RegSym[5]));
}

// 0x10c14bf0 regs: stack. Builds `memcpy(dst, src, size)` as an OPINTRINSIC 0xac before `where` and expands it
TUPLE* __fastcall make_memcpy(TUPLE* dstAddr, TUPLE* a, TUPLE* b, TUPLE* size, TUPLE* where, unsigned pasD,
                              unsigned pasS, void (__fastcall* insert)(TUPLE*, TUPLE*))
{
    TUPLE* n = TupMakeIntrinsic(OPINTRINSIC, 0x1004, dstAddr, a, b, size, 0, 0xac, insert, where);

    LoInsArgs(n, 0);
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        TupAppendDst(n, TupMakeSymSet(pasD));
        TupAppendSrc(n, TupMakeSymSet(pasS));
    }
    return gen_intrin(n, 0);
}

// 0x10c14c70 regs: t eax. Maps an address operand to a plain pointer-typed operand: SYM -> same sym as a pointer-typed
// address leaf, INDIR(OPBASED) -> a copy of its base register, otherwise an integer constant of the displacement.
TUPLE* __fastcall map_addr(TUPLE* t, TUPLE* unused, TUPLE* (__fastcall* fn)(TUPLE*, TUPLE*, TUPLE*))
{
    if (KIND(t) - TK_SYM != 0) {
        if (OPC(t) == OPBASED)
            return TupCopy(t->u.mem.base);
        return TupMakeIntConst(0x1004, t->u.mem.disp);
    }
    {
        SYM* s = t->u.sym.u.sym;
        unsigned op = OPC(t);
        TUPLE* n = TupAlloc(TK_DATAADDR);
        OPC(n) = op;
        n->u.sym.u.sym = s;
        TYP(n) = TyPtrType;
        return n;
    }
}

// 0x10c14cd0 regs: opcode eax. `dst = src` (unary `opcode`) after the current instruction with a fresh tmp as the dst,
// colouring the new dst with CgiColorTmpregs; replaces *src by the new tmp when the old one was a defined tmp
TUPLE* __fastcall make_2dst(unsigned long opcode, unsigned short ty, TUPLE* dstOrg, TUPLE** src, TUPLE* where)
{
    TUPLE* n = TupMakeUnary(opcode, 0x1004, dstOrg, *src, TupInsertAfter, where);
    SYM* s = dstOrg->u.reg.sym;

    {
        SYM* m = s->base;
        if (m->equivNext == 0)
            s->def = n;
        else
            for (; m; m = m->equivNext)
                if (m == s || (m->offset < s->size + s->offset && s->offset < m->size + m->offset))
                    m->def = n;
    }
    if (((1u << KIND(*src)) & TK_SYMREF_MASK) != 0 && (*src)->u.reg.sym->def != 0) {
        SYM* t2 = SymMakeTmpReg(0x1004);
        TUPLE* r;
        if (t2->base->equivNext == 0)
            t2->def = n;
        else
            SymSetSyDef(t2, n);
        r = NewRegLeaf(0x1004, t2, t2);
        TupAppendDst(n, r);
        CgiColorTmpregs(SRC(n), r);
        *src = r;
    }
    return n;
}

// 0x10c14db0 regs: t esi/edi, args = param_3. strcmp/strncmp-class intrinsic expanded inline: loads both string
// pointers into tmps, runs make_str_cmp twice (the byte loop and its tail), and produces -1/0/1 with CgiGenSBBs.
// [skeleton from the call sequence; operand wiring condensed]
void __fastcall do_strcmp(TUPLE* t, TUPLE** args, int isWide)
{
    TY ety;
    int esize;
    TUPLE *p1, *p2, *ind1, *ind2, *d, *prev, *loop, *differ, *equal, *done, *c, *k, *cmp, *br, *n, *r;
    SSR_LABEL* lab;
    __int64 zero;

    if (isWide) {
        ety = 0x1002;
        esize = 2;
    } else {
        ety = 0x1001;
        esize = 1;
    }
    p1 = TupMakeSym(OPLOCAL, TyPtrType, SymMakeTmpReg(TyPtrType));
    d = LDEF(args[0]);
    LoLowerTuple(TupMakeUnary(OP_MOV, TyPtrType, p1, SRC(d), TupInsertBefore, d));
    ind1 = TupMakeIndir(OPBASED, ety, 0, 0, p1, 0, (Globopt_flag != 0 && FWvmSafe == 0) ? MscGetSrcPasIndex(t) : 0, 0xff);
    p2 = TupMakeSym(OPLOCAL, TyPtrType, SymMakeTmpReg(TyPtrType));
    d = LDEF(args[1]);
    LoLowerTuple(TupMakeUnary(OP_MOV, TyPtrType, p2, SRC(d), TupInsertBefore, d));
    ind2 = TupMakeIndir(OPBASED, ety, 0, 0, p2, 0, (Globopt_flag != 0 && FWvmSafe == 0) ? MscGetSrc2PasIndex(t) : 0, 0xff);
    d = LDEF(args[0]);
    d->u.ins.prev->u.h.next = NEXT(d);
    NEXT(d)->u.ins.prev = d->u.ins.prev;
    TupFree(d);
    d = LDEF(args[1]);
    d->u.ins.prev->u.h.next = NEXT(d);
    NEXT(d)->u.ins.prev = d->u.ins.prev;
    TupFree(d);

    // loop: two characters a turn; `equal` when both end, `differ` when they differ
    prev = t->u.ins.prev;
    lab = newlabel();
    loop = TupMakeLabel(lab);
    lab->flags |= 4;
    TupInsertAfter(prev, loop);
    differ = TupMakeLabel(newlabel());
    n = make_str_cmp(ind1, ety, ind2, 0, differ, NEXT(prev), &c);
    zero = TupFixIval(0, ety);
    k = TupAlloc(TK_ICONST);
    OPC(k) = OPICONST;
    TYP(k) = ety;
    k->u.icon.value = zero;
    cmp = LoMakeTmp(0x2f, ety, c, k, NEXT(n));
    equal = TupMakeLabel(newlabel());
    br = TupMakeBranch(0xf, 1, equal, DST(cmp), cmp, TupInsertAfter, cmp);
    n = make_str_cmp(ind1, ety, ind2, esize, differ, br, &c);
    n = TupMakeBinary(0x2d, 0x1004, p1, p1, TupMakeIntConst(0x1004, esize * 2), TupInsertAfter, n);
    n = TupMakeBinary(0x2d, 0x1004, p2, p2, TupMakeIntConst(0x1004, esize * 2), TupInsertAfter, n);
    k = TupAlloc(TK_ICONST);
    OPC(k) = OPICONST;
    TYP(k) = ety;
    k->u.icon.value = zero;
    cmp = LoMakeTmp(0x2f, ety, c, k, NEXT(n));
    br = TupMakeBranch(0xf, 2, loop, DST(cmp), cmp, TupInsertAfter, cmp);
    TupInsertAfter(br, equal);
    r = TupMakeSym(OPLOCAL, 0x1004, SymMakeTmpReg(0x1004));
    n = LoLoadConst(r, NEXT(br), 0, 0);
    done = TupMakeLabel(newlabel());
    br = TupMakeBranch(0x10, 0, done, 0, 0, TupInsertAfter, n);
    TupInsertAfter(br, differ);
    n = CgiGenSBBs(NEXT(br));
    n = TupMakeUnary(OP_MOV, 0x1004, r, DST(n), TupInsertAfter, n);
    TupInsertAfter(n, done);
    n = TupMakeUnary(OP_MOV, 0x1004, DST(t), r, TupInsertAfter, NEXT(n));
    if (((1 << KIND(DST(t))) & 6) != 0 && LDEF(DST(t)) != 0)
        SetSymDef(DST(t)->u.reg.sym, n);
    else
        LoLowerTuple(n);
}

// 0x10c152e0 regs: stack. One step of a string compare: loads *(a + off) and *(b + off) into tmps and compares them
// (optionally branching to `target` on the condition); returns the compare tuple
TUPLE* __fastcall make_str_cmp(TUPLE* a, TY ty, TUPLE* b, long off, TUPLE* target, TUPLE* where, TUPLE** cmpOut)
{
    int track = (Globopt_flag != 0 && FWvmSafe == 0);
    TUPLE* ia = TupCopy(a);
    TUPLE *n, *x;
    SYM* s;

    ia->u.mem.disp += off;
    s = SymMakeTmpReg(ty);
    n = TupMakeUnary(OP_MOV, ty, NewRegLeaf(ty, s, s), ia, TupInsertAfter, where);
    DST(n)->u.reg.sym->def = n;
    if (OPC(n) != OPILLEGAL) {
        LoFixIndir(n, DST(n), TupReplaceDst);
        LoFixIndir(n, SRC(n), TupReplaceSrc);
        if (SRC(n) != 0)
            LoFixIndir(n, NEXT(SRC(n)), TupReplaceSrc);
    }
    x = TupMakeSym(OPLOCAL, ty, SymMakeTmpReg(ty));
    *cmpOut = x;
    if (track) {
        KIND(x) = TK_REG;
        OPC(x) = OPREG;
        x->u.reg.reg = (SYM*)&DummyGlobreg;
    }
    n = TupMakeUnary(OP_MOV, ty, x, DST(n), TupInsertAfter, n);
    if (track)
        x = *cmpOut;
    else
        x = CgiExtraTmpregDst(n, SRC(n)->u.reg.sym, 1);
    n = LoMakeTmp(0x2f, ty, x, TupCopy(b), NEXT(n));
    NEXT(SRC(n))->u.mem.disp += off;
    if (OPC(n) != OPILLEGAL) {
        LoFixIndir(n, DST(n), TupReplaceDst);
        LoFixIndir(n, SRC(n), TupReplaceSrc);
        if (SRC(n) != 0)
            LoFixIndir(n, NEXT(SRC(n)), TupReplaceSrc);
    }
    if (target != 0)
        return TupMakeBranch(0xf, 2, target, DST(n), n, TupInsertAfter, n);
    return n;
}

// 0x10c154a0 regs: t param_3. _alloca(n): small constant sizes with a known frame become `sub esp, n` (done in
// the MBAlloc path); otherwise a call to _alloca_probe/_chkstk-class helper (libentry "__alloca_probe_16"/"_alloca_probe_8"
// by required alignment)
TUPLE* __fastcall do_alloca(TUPLE* t)
{
    FUNC* f = Function;
    SSR_FUNC* e = f->entry;
    int align;
    SSR* lib;
    TUPLE* c;
    TUPLE* sz;
    char* name;
    unsigned n;

    align = 4;
    if (e->cg != 0 && (e->cg->flags & 0x100000) != 0) {
        if (align < 8)
            align = 8;
    } else {
        if (align < 4)
            align = 4;
    }
    f->flags |= 0x8000;
    if ((e->flags & 0x1000) != 0 || (f->flags2 & 0x100000) != 0)
        ExceptUpdateEsp(t);
    sz = LVAL(SRC(t));
    if (KIND(sz) == TK_ICONST) {
        unsigned m = (unsigned)align - 1;
        n = (unsigned)sz->u.icon.value;
        {
            unsigned r = (n + m) & ~m;
            sz->u.icon.value = r >= n ? (__int64)r : -1;
        }
    }
    name = align >= 16 ? "__alloca_probe_16" : align == 8 ? "__alloca_probe_8" : "__alloca_probe";
    AllocaSsr = lib = libentry(name, 0, 0);
    c = TupChangeToCall(t, OPCALL, TupMakeUserAddr(lib), 0xe);
    if (DST(c) == 0) {
        TUPLE* r = TupMakeTmpReg(0x1004);
        TupAppendDst(c, r);
        return c;
    }
    LoForceDst(c, &RegSym[5]);
    return c;
}

// 0x10c15620 regs: t eax. memcmp(a, b, n): constant small n compares word/byte pieces inline; otherwise `repe cmps`
// with ecx = n, then CgiGenSBBs turns the flags into -1/0/1 (or the caller's branch consumes the flags directly)
void __fastcall do_memcmp(TUPLE* t)
{
    TUPLE* size = LVAL(NEXT(NEXT(SRC(t))));
    TUPLE* res = DST(t);
    TUPLE *u, *u2 = 0, *use, *use2 = 0, *c, *fl, *lab, *tmp = 0;
    int onlyEq = 0;             // the result is only tested for (in)equality with 0 by the next two instructions
    TY ty = 0x1001;
    unsigned char cc;

    if ((ISREGSYM(res) && LDEF(res) != 0)
        || (ISREGSYM(res) && res->u.reg.sym->kind == SK_TMP && LDEF(res) == 0 && (res->u.reg.sym->fl7 & 4) != 0
            && (KIND(size) != TK_ICONST || size->u.icon.value != 0))) {
        u = TupFindUseSym(t, res->u.reg.sym, &use);
        if (u != 0 && u == TupFindNextInstrBB(t) && OPC(u) == OPCMP && KIND(NEXT(SRC(u))) == TK_ICONST
            && NEXT(SRC(u))->u.icon.value == 0) {
            u2 = TupFindUseSym(u, DST(u)->u.reg.sym, &use2);
            cc = CCPTupCondcode(u2);
            if (u2 == TupFindNextInstrBB(u) && (cc == 1 || cc == 2)) {
                onlyEq = 1;
                TupRemove(u);
            }
        }
    }
    if (onlyEq != 0 && KIND(size) == TK_ICONST && INTR(t)->w36 == 0) {
        // only equality matters, so compare in the widest unit the length is a multiple of
        int n = *(int*)&size->u.icon.value;
        if (n != 0) {
            if ((n & 3) == 0) {
                n /= 4;
                ty = 0x1004;
            } else if ((n & 1) == 0) {
                n /= 2;
                ty = 0x1002;
            }
            *(int*)&size->u.icon.value = n;
        }
        if (n == 1) {
            int i;
            for (i = 0; i < 2; i++) {
                TUPLE* l = i != 0 ? NEXT(SRC(t)) : SRC(t);
                TUPLE* d;
                l->u.reg.reg = l->u.reg.sym;
                d = LDEF(l);
                DST(d)->u.reg.reg = DST(d)->u.reg.sym;
                OPC(d) = LoMOVorLEAHelper(SRC(d), 0);
            }
            u = LDEF(NEXT(NEXT(SRC(t))));
            TupUnlink(u);
            TupFree(u);
            u = TupMakeTmpUnary(OP_MOV, ty,
                                TupMakeIndir(OPBASED, ty, 0, 0, SRC(t), 0,
                                             Globopt_flag != 0 && FWvmSafe == 0 ? MscGetSrcPasIndex(t) : 0, 0xff),
                                TupInsertBefore, t);
            fl = TupMakeIndir(OPBASED, ty, 0, 0, NEXT(SRC(t)), 0,
                              Globopt_flag != 0 && FWvmSafe == 0 ? MscGetSrc2PasIndex(t) : 0, 0xff);
            c = TupMakeUnaryNoDst(0x2f, ty, DST(u), TupInsertAfter, u);
            TupAppendSrc(c, fl);
            goto compared;
        }
    }
    {
        TUPLE *a, *b, *n, *zero, *c0, *m;
        SYM* s;
        a = LoLoadRegArg(t, SRC(t));
        b = LoLoadRegArg(t, NEXT(SRC(t)));
        n = LoLoadRegArg(t, NEXT(NEXT(SRC(t))));
        lab = TupMakeLabel(newlabel());
        zero = TupMakeTmpReg(0x1004);
        c0 = LoLoadConst(zero, t->u.ins.prev, 0, 1);
        fl = CgiAppendCCDst(c0);            // the xor sets "equal" for a length of 0
        if (onlyEq == 0) {
            s = SymMakeTmpReg(0x1004);
            tmp = TupMakeSym(OPLOCAL, 0x1004, s);
            m = TupMakeUnary(OP_MOV, 0x1004, tmp, zero, TupInsertAfter, c0);
        } else {
            m = TupMakeExcept(OPSIDEEFFECT, 0x1004);
            TupAppendSrc(m, zero);
            TupInsertAfter(c0, m);
        }
        c = make_string_instr(0x1c0, ty, &a, &b, &n, m, 0, 0,
                              Globopt_flag != 0 && FWvmSafe == 0 ? MscGetSrcPasIndex(t) : 0);
        TupAppendSrc(c, fl);
        if (Globopt_flag != 0 && FWvmSafe == 0)
            TupAppendSrc(c, TupMakeSymSet(MscGetSrc2PasIndex(t)));
    }
compared:
    fl = CgiAppendCCDst(c);
    if (onlyEq != 0) {
        TupReplaceSrc(u2, use2, fl);
        return;
    }
    TupUseLeaf(fl)->u.reg.reg = &RegSym[0x7d];
    c = CgiGenSBBs(TupMakeBranch(0xf, CC_EQ, lab, fl, c, TupInsertAfter, c));
    c = TupMakeUnary(OP_MOV, 0x1004, tmp, DST(c), TupInsertAfter, c);
    TupInsertAfter(c, lab);
    c = TupMakeUnary(OP_MOV, 0x1004, DST(t), tmp, TupInsertAfter, lab);
    if (ISREGSYM(DST(t)) && LDEF(DST(t)) != 0)
        SetSymDef(DST(t)->u.reg.sym, c);
    else
        LoLowerTuple(c);
}

// 0x10c15b90 regs: t eax. sbb tmp,tmp; (or) neg: builds the "-1/0/+1 from flags" sequence after `t`
static __forceinline SYM* CgiSbbTmpReg(TY ty)
{
    SYM* s = SymAlloc(SK_TMP);
    unsigned size = ty & 0xfff;
    unsigned v;
    int k = 0;
    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    if (size != 0) {
        v = size * 2 - 1;
        while ((v >>= 1) != 0) k++;
    } else {
        v = 4;
        do {
            k++;
            v >>= 1;
        } while (v != 0);
    }
    {
        unsigned a = 0, w = (unsigned)(k + 1);
        while (w != 0) {
            a++;
            w >>= 1;
        }
        s->alignCode = (unsigned char)(a + 1);
    }
    return s;
}

TUPLE* __fastcall CgiGenSBBs(TUPLE* t)
{
    TUPLE* cfl = NewRegLeaf(0x9000, (SYM*)&FlagsSym, &FlagsSym);
    SYM* s1 = CgiSbbTmpReg(0x1004);
    TUPLE* sbb = TupMakeUnary(0x1cc, 0x1004, cfl, NewRegLeaf(0x1004, s1, s1), TupInsertAfter, t);
    TUPLE* r2;
    SYM* s2;
    TUPLE* n;

    if (s1->base->equivNext == 0)
        s1->def = sbb;
    else
        SymSetSyDef(s1, sbb);
    CgiAppendCCDst(sbb);
    r2 = TupAlloc(TK_ICONST);
    r2->u.icon.value = -1;
    OPC(r2) = OPICONST;
    TYP(r2) = 0x1004;
    s2 = CgiSbbTmpReg(0x1004);
    n = TupMakeBinary(0x31, 0x1004, NewRegLeaf(0x1004, s2, s2), r2, 0, TupInsertAfter, sbb);
    if (s2->base->equivNext == 0)
        s2->def = n;
    else
        SymSetSyDef(s2, n);
    TupAppendSrc(n, DST(sbb));
    CgiColorTmpregs(SRC(n), DST(n));
    return n;
}

// 0x10c15d00 regs: t. Appends a fresh flags (CC) pseudo-register as an extra dst of `t`; returns the leaf
__declspec(noinline) TUPLE* __fastcall CgiAppendCCDst(TUPLE* t)
{
    SYM* s = SymAlloc(SK_TMP);
    TUPLE* r = TupAlloc(TK_REG);

    OPC(r) = OPREG;
    r->u.reg.sym = s;
    r->u.reg.reg = (SYM*)&FlagsSym;
    TupAppendDst(t, r);
    s->def = t;
    return r;
}

// 0x10c15d70 regs: t eax. Change a floating-point OPINTRINSIC with no inline expansion into a call of its library
// function (libm name via CgiGetLibmName)
TUPLE* __fastcall CgiChangeToCall(TUPLE* t)
{
    typedef struct { char* suffix; u8 flags; u8 pad[11]; } LIBMFN;   // 16 bytes
    static LIBMFN libmfns[0x100];
    static char nmbuf[0x14];
    unsigned short intr = INTR(t)->intrin;
    unsigned short k;
    SSR* lib;
    TUPLE* c;
    char und = '_';

    nmbuf[0] = und;
    nmbuf[1] = und;
    nmbuf[2] = 'C';
    nmbuf[3] = 'I';
    strcpy_s(nmbuf + 4, 0x10, libmfns[intr].suffix);
    k = 0;
    if ((TYP(t) & 0xf000) == 0x5000) {
        if (libmfns[intr].flags & 8) k = 1;
        if (libmfns[intr].flags & 0x10) k = 2;
    }
    lib = libentry(nmbuf, 0, 0);
    c = TupChangeToCall(t, OPCALL, TupMakeUserAddr(lib), 0xe);
    LoAddCallScratchRegs(c);
    c->u.call.f3c = k;
    return c;
}

// 0x10c15e10 regs: t eax. Finds the instruction before which the OPMBALLO's stack adjustment must be placed: follows
// the arg tmp chain back to the OPMBARG/allocation tuple, skipping over argument setup tuples
TUPLE* __fastcall DetermineMBAlloPos(TUPLE* t)
{
    TUPLE* use;
    TUPLE* u = TupFindUseSym(t, DST(t)->u.reg.sym, &use);
    TUPLE* p;
    TUPLE* l;
    TUPLE* arg;
    MBALLOMAP* m;

    if (OPC(u) == OPASSIGN && ISREGSYM(DST(u)) && DST(u)->u.reg.sym->kind == SK_TMP &&
        DST(u)->u.reg.sym->def == 0 && (DST(u)->u.reg.sym->fl7 & 8) != 0)
        u = TupFindUseSym(u, DST(u)->u.reg.sym, &use);
    if (OPC(u) != OPARG && OPC(u) != 0x29d)
        return NEXT(t);
    p = TupFindUseSym(u, DST(u)->u.reg.sym, &use);
    if (KIND(p) == TK_INTRINSIC && INTR(p)->intrin == 0xdf)
        return t;
    for (l = NEXT(SRC(p)); l != 0; l = NEXT(l))
        if (ISREGSYM(l) && l->u.reg.sym->def != 0 && (l->u.leaf.lflags & 0x20) == 0)
            arg = l;
    p = LDEF(arg);
    l = SRC(p);
    if (ISREGSYM(l) && l->u.reg.sym->kind == SK_TMP && l->u.reg.sym->def == 0 && (l->u.reg.sym->fl7 & 8) != 0)
        p = TupFindDefSym(p, l->u.reg.sym, &use);
    if ((OPC(p) == 0x29d && ISREGSYM(SRC(p)) && LDEF(SRC(p)) != 0 && KIND(LDEF(SRC(p))) == TK_INTRINSIC &&
         INTR(LDEF(SRC(p)))->intrin == 0xdf) ||
        (KIND(p) == TK_INTRINSIC && INTR(p)->intrin == 0xdf)) {
        if (OPC(p) == 0x29d)
            p = LDEF(SRC(p));
        for (m = (MBALLOMAP*)MBAlloMap; m != 0 && m->pos != p; m = m->next)
            ;
        l = m->t;
        if (KIND(l) == 0xf) {
            for (p = l->u.ins.prev; p != 0; p = p->u.ins.prev)
                if (TupFindDstRegInterf(p, &RegSym[1]) != 0)
                    break;
        } else if (OPC(l) == 0x32)
            p = l;
        else
            p = DetermineMBAlloPos(l);
    }
    if ((OPC(p) == OPARG || OPC(p) == 0x29d) && (TYP(p) & 0xf000) == 0x5000 && KIND(SRC(p)) == TK_REG &&
        SRC(p)->u.reg.reg == &RegSym[47]) {
        p = p->u.ins.prev;
        switch (OPC(p)) {
        case 0x56: case 0x60: case 0x7f: case 0x80: case 0x81: case 0x82: case 0x83: case 0x84: case 0x94:
            break;
        default:
            p = NEXT(p);
            break;
        }
    }
    return p;
}

// 0x10c16070 regs: intrin ax. Does the (not yet expanded) intrinsic produce condition flags / need a flow-aware lowering?
__declspec(noinline) int __fastcall CgiIntrinProducesFlow(unsigned short intrin)
{
    switch (intrin) {
    case 0xa3: case 0xa4: case 0xa5: case 0xa6: case 0xa7: case 0xaa: case 0xd8:
    case 0x32d: case 0x32e:
    case 0x34b: case 0x34c: case 0x34d: case 0x34e: case 0x34f:
        return 1;
    }
    return 0;
}

// 0x10c160e0 regs: t param_3. Hard (post-lowering) intrinsic expansion: a switch on intrin that handles the bit-test family
// (0x5e2..0x5e7 -> CgiExpandHardBitTestIntrin), 0x14e (push/pop of esp-relative data around a stack-adjusting op) and the
// locked/interlocked ops by operand size (switch on the size byte: 1/2/4/8 -> lock op on [mem] with an optional retry
// loop and result copy). [skeleton: the case bodies repeat the TupMakeIndir/TupMakeBinary/TupVolatilize shape]
static __forceinline TUPLE* CgiLockPrefix(TUPLE* t)
{
    if ((Module->flags454 & 0x200) == 0)
        return TupMakeInstr(0xb6, 0x1004, TupInsertAfter, t);
    return t;
}

static __forceinline TUPLE* CgiHardMemOpr(TUPLE* t, TUPLE* addr, TY ty)
{
    TUPLE* ind = TupMakeIndir(OPBASED, ty, 0, 0, addr, 0, (Globopt_flag != 0 && FWvmSafe == 0) ? MscGetSrcPasIndex(t) : 0, 0xff);
    ind->u.leaf.lflags |= 0x40;
    return ind;
}

void __fastcall CgiExpandHardIntrin(FUNC* f, TUPLE* t)
{
    int in = *(int*)&SRC(t)->u.icon.value;
    TUPLE *addr, *val, *ind, *n, *at, *d, *lab, *cc, *u, *lf;
    TY ty;
    int i;

    switch (in) {
    case 0x11b: case 0x11c: case 0x5fa: case 0x5fb:
        ty = TYP(t);
        addr = NEXT(SRC(t));
        val = NEXT(addr);
        at = CgiLockPrefix(t);
        ind = CgiHardMemOpr(t, addr, ty);
        n = TupVolatilize(TupMakeBinary(0xd9, ty, ind, TupCopy(ind), val, TupInsertAfter, at), 0);      // xadd
        TupAppendDst(n, val);
        if (DST(t) != 0 && KIND(DST(t)) == TK_REG) {
            in = *(unsigned*)&SRC(t)->u.icon.value;
            n = TupMakeUnary(in == 0x5fa || in == 0x11b ? 0x21 : 0x1e, ty, val, val, TupInsertAfter, n);  // inc / dec
            if (val->u.reg.reg != DST(t)->u.reg.reg)
                TupMakeUnary(OP_MOV, ty, DST(t), val, TupInsertAfter, n);
        }
        return;
    case 0x11d:
        addr = NEXT(SRC(t));
        val = NEXT(addr);
        ty = TYP(val);
        ind = CgiHardMemOpr(t, addr, ty);
        if ((Module->flags454 & 0x200) == 0) {
            n = TupVolatilize(TupMakeBinary(9, ty, ind, TupCopy(ind), val, TupInsertAfter, t), 0);      // xchg
            TupAppendDst(n, val);
            if (DST(t) != 0 && KIND(DST(t)) == TK_REG && val->u.reg.reg != DST(t)->u.reg.reg)
                TupMakeUnary(OP_MOV, ty, DST(t), val, TupInsertAfter, n);
            return;
        }
        n = TupVolatilize(TupMakeUnary(OP_MOV, ty, TupMakeReg(OPREG, ty, &RegSym[1], &RegSym[1]), ind, TupInsertAfter, t), 0);
        lab = TupMakeLabel(newlabel());
        TupInsertAfter(n, lab);
        n = TupVolatilize(TupMakeBinary(0xda, ty, ind, TupCopy(ind), val, TupInsertAfter, lab), 0);     // cmpxchg
        TupAppendDst(n, TupMakeReg(OPREG, ty, &RegSym[1], &RegSym[1]));
        cc = TupMakeTmpReg(0x9000);
        cc->u.reg.reg = &RegSym[0x75];
        TupAppendDst(n, cc);
        cc->u.reg.sym->def = n;
        n = TupMakeBranch(0xf, 2, lab, cc, n, TupInsertAfter, n);
        d = DST(t);
        if (d != 0 && KIND(d) == TK_REG && d->u.reg.reg != &RegSym[1])
            TupMakeUnary(OP_MOV, ty, DST(t), TupMakeReg(OPREG, ty, &RegSym[1], &RegSym[1]), TupInsertAfter, n);
        return;
    case 0x13e:
        at = CgiLockPrefix(t);
        addr = NEXT(SRC(t));
        val = NEXT(addr);
        ty = TYP(val);
        ind = CgiHardMemOpr(t, addr, ty);
        n = TupVolatilize(TupMakeBinary(0xd9, ty, ind, TupCopy(ind), val, TupInsertAfter, at), 0);
        TupAppendDst(n, val);
        if (DST(t) != 0 && KIND(DST(t)) == TK_REG && val->u.reg.reg != DST(t)->u.reg.reg)
            TupMakeUnary(OP_MOV, ty, DST(t), val, TupInsertAfter, n);
        return;
    case 0x13f: case 0x5fc:
        addr = NEXT(SRC(t));
        val = NEXT(addr);
        ty = TYP(val);
        at = CgiLockPrefix(t);
        ind = CgiHardMemOpr(t, addr, ty);
        n = TupVolatilize(TupMakeBinary(0xda, ty, ind, TupCopy(ind), val, TupInsertAfter, at), 0);
        TupAppendDst(n, TupMakeReg(OPREG, ty, &RegSym[1], &RegSym[1]));
        d = NEXT(DST(t));
        if (d != 0 && KIND(d) == TK_REG && d->u.reg.reg != &RegSym[1])
            TupMakeUnary(OP_MOV, ty, d, TupMakeReg(OPREG, ty, &RegSym[1], &RegSym[1]), TupInsertAfter, n);
        return;
    case 0x14b:
        // a 64-bit add to memory in two halves
        addr = NEXT(SRC(t));
        val = NEXT(addr);
        ty = TYP(val);
        ind = CgiHardMemOpr(t, addr, ty);
        at = CgiLockPrefix(t);
        n = TupVolatilize(TupMakeBinary(0x2d, ty, ind, TupCopy(ind), val, TupInsertAfter, at), 0);
        lab = 0;
        if ((Module->flags454 & 0x200) == 0) {
            cc = TupMakeTmpReg(0x9000);
            cc->u.reg.reg = &RegSym[0x75];
            TupAppendDst(n, cc);
            cc->u.reg.sym->def = n;
            lab = TupMakeLabel(newlabel());
            n = TupMakeBranch(0xf, 0xa, lab, cc, n, TupInsertAfter, n);
            n = TupMakeInstr(0xb6, 0x1004, TupInsertAfter, n);
        }
        ind = TupCopy(ind);
        ind->u.mem.disp = 4;
        n = TupVolatilize(TupMakeBinary(0x2c, ty, ind, TupCopy(ind), TupMakeIntConst(ty, 0), TupInsertAfter, n), 0);
        if ((Module->flags454 & 0x200) == 0)
            TupInsertAfter(n, lab);
        return;
    case 0x14e:
        // cmpxchg8b: ebx is saved around it when it is the frame register
        if (*(SYM**)((char*)f + 0x60) == &RegSym[4]) {
            lf = 0;
            u = TupFindUseSym(t, &RegSym[4], &lf);
            if (OPC(u) == 0xc || OPC(u) == 0xb9)
                u = TupFindUseSym(u, &RegSym[5], &lf);
            LoMakePushReg(4, u->u.ins.prev);
        }
        addr = NEXT(SRC(t));
        ty = TYP(t);
        at = CgiLockPrefix(t);
        ind = CgiHardMemOpr(t, addr, ty);
        n = TupVolatilize(TupMakeUnary(0xfd, 0x1004, ind, TupCopy(ind), TupInsertAfter, at), 0);
        for (i = 2; i != 0; i--) {
            d = DST(t);
            TupUnlinkDst(t, d);
            TupAppendDst(n, d);
        }
        for (i = 4; i != 0; i--) {
            d = NEXT(NEXT(SRC(t)));
            TupUnlinkSrc(t, d);
            TupAppendSrc(n, d);
        }
        if (*(SYM**)((char*)f + 0x60) == &RegSym[4])
            LoMakePopReg(4, n);
        return;
    case 0x5e6:
        CgiExpandHardBitTestIntrin(0xcd, t);
        return;
    case 0x5e7:
        CgiExpandHardBitTestIntrin(0xce, t);
        return;
    case 0x32b: case 0x681: case 0x685:
        CgiLogicalHardIntrin(0x2e, t);
        return;
    case 0x329: case 0x689: case 0x68d:
        CgiLogicalHardIntrin(0x30, t);
        return;
    case 0x32d: case 0x691: case 0x695:
        CgiLogicalHardIntrin(0x34, t);
        return;
    case 0x21a:
        n = TupMakeInstr(0x10b, TYP(t), TupInsertAfter, t);
        if (Globopt_flag != 0 && FWvmSafe == 0) {
            TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
            TupAppendSrc(n, TupMakeSymSet(MscGetSrcPasIndex(t)));
        }
        return;
    case 0x5f9:
        return;
    default:
        return;
    }
}

// 0x10c16b00 regs: t. Final lowering of the hard intrinsics after register allocation hints are in: mapped by the
// IntrinOpTab opcode and the operand size; sets the opcode and appends the flags dst when the op sets flags
// [skeleton]
int __fastcall CgiFinalLowerHardIntrin(TUPLE* t)   // 1 = lowered (the original returns 0 on some paths)
{
    unsigned short in = INTR(t)->intrin;
    unsigned opc = IntrinOpTab[in].opcode;
    TUPLE* l;

    OPC(t) = opc;
    if (CgiIntrinProducesFlow(in))
        CgiAppendCCDst(t);
    l = SRC(t);
    while (l != 0 && ISREGSYM(l) && l->u.reg.sym->def != 0 && OPC(l->u.reg.sym->def) == OPILLEGAL)
        l = NEXT(l);
    if (CgiIsUnalignedIntrin(t))
        t->u.intrin.f3c |= 1;
    CgiExpandIntrinPeep(t);
    return 1;
}

// 0x10c174e0 regs: stack. Makes the MMX/XMM operand `src` of `user` come from a register of type `ty`: a constant def is
// folded into the user, anything else gets a new tmp defined by the original def (retyped, opcode 0x1fc = movq)
void __fastcall CgiForceMMXSource(TUPLE* user, TUPLE* src, unsigned short ty)
{
    TUPLE* d = src->u.reg.sym->def;

    if (KIND(SRC(d)) == TK_ICONST) {
        TupReplaceSrc(user, src, SRC(d));
        d->u.ins.prev->u.h.next = d->u.h.next;   // TupUnlink 10bf0e70 inlined (no null tests used here)
        d->u.h.next->u.ins.prev = d->u.ins.prev;
        TupFree(d);
        return;
    } else {
        SYM* s = SymMakeTmpReg(ty);
        TUPLE* r = NewRegLeaf(ty, s, s);
        TupReplaceDst(d, DST(d), r);
        r->u.reg.sym->def = d;
        TupReplaceSrc(user, src, r);
        TYP(d) = ty;
        OPC(d) = 0x1fc;
    }
}

// 0x10c17590 regs: t esi. The MMX/SSE/KNI intrinsic expander: one big switch on the intrinsic number that maps each
// _mm_* / __m128 intrinsic to its machine opcode (IntrinOpcodeMap), converting pointer arguments (CgiProcessPtrArg),
// forcing MMX sources (CgiForceMMXSource), handling prefetch / get/setcsr (CgiExpandMMPrefetch, CgiExpandKNI*CSR), and
// retyping the result to the xmm/mmx class. [skeleton: the per-intrinsic cases are not individually transcribed]
TUPLE* __fastcall CgiExpandMMIntrin(TUPLE* t)
{
    unsigned short in = INTR(t)->intrin;
    unsigned attrs = Intrin_attrs[in].flags;
    TUPLE* l;

    switch (in) {
    case 0x23a: case 0x23b:
        return CgiExpandMMPrefetch(t);
    case 0x24a:
        return CgiExpandKNIGetCSR(t);
    case 0x24b:
        return CgiExpandKNISetCSR(t);
    }
    if (attrs & 0x80)
        for (l = SRC(t); l != 0; l = NEXT(l))
            if (KIND(l) == TK_REG && (TYP(l) & 0xf000) == 0x1000 && (TYP(l) & 0xfff) == 4)
                CgiProcessPtrArg(l, t);
    for (l = SRC(t); l != 0; l = NEXT(l))
        if (ISREGSYM(l) && l->u.reg.sym->def != 0 && (TYP(t) & 0xf000) == 0xd000)
            CgiForceMMXSource(t, l, TYP(t));
    OPC(t) = IntrinOpcodeMap[in].opcode;
    CgiExpandIntrinPeep(t);
    return t;
}

// 0x10c1a8c0 regs: t esi. _mm_prefetch / prefetch intrinsics: the address operand is folded into a memory reference
// and the prefetch instruction (0x147 = prefetchnta-class, 0x148 = prefetch-class) is emitted
TUPLE* __fastcall CgiExpandMMPrefetch(TUPLE* t)
{
    TUPLE* d = LDEF(SRC(t));
    TUPLE* v = SRC(d);
    TUPLE* n;
    unsigned opc;
    unsigned pas = 1;
    int gopt = Globopt_flag != 0 && FWvmSafe == 0;

    if (OPC(d) == OPARG || OPC(d) == OPMBARG)
        TupChangeSDSUtoSDMU(d);
    else if (KIND(v) == TK_REG) {
        v->u.reg.reg = 0;
        v->u.h.kind = TK_SYM;
        OPC(v) = SymExtractOpcode[v->u.reg.sym->kind];
    }
    OPC(d) = OP_MOV;
    LoLegalizeTuple(d);
    if ((Intrin_attrs[INTR(t)->intrin].flags & 8) == 0) {
        TUPLE* a1 = NEXT(SRC(t));
        TUPLE* hd = LDEF(a1);
        int hint = *(int*)&SRC(hd)->u.icon.value;
        if (gopt)
            pas = *(unsigned*)&NEXT(a1)->u.icon.value;
        switch (hint) {
        case 0: opc = 0x133; break;
        case 1: opc = 0x130; break;
        case 2: opc = 0x131; break;
        case 3: opc = 0x132; break;
        default: __assume(0);
        }
        hd->u.ins.prev->u.h.next = NEXT(hd);
        NEXT(hd)->u.ins.prev = hd->u.ins.prev;
        TupFree(hd);
    } else {
        if (gopt)
            pas = *(unsigned*)&NEXT(SRC(t))->u.icon.value;
        opc = INTR(t)->intrin == 0x23a ? 0x147 : 0x148;
        TYP(t) = 0x2001;
    }
    n = TupMakeInstr(opc, TYP(t), TupInsertBefore, t);
    TupAppendSrc(n, TupMakeIndir(OPBASED, 0x2001, 0, 0, SRC(t), 0, pas, 0xff));
    TupUnlink(t);
    TupFree(t);
    return n;
}

// 0x10c1aa30 regs: t param_3. _mm_getcsr: stmxcsr [tmp] (0x13b) through a volatile tmp, then OPASSIGN into the result
TUPLE* __fastcall CgiExpandKNIGetCSR(TUPLE* t)
{
    unsigned short ty = TYP(t);
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* r = TupAlloc(TK_SYM);
    TUPLE* mem;
    TUPLE* n;
    TUPLE* res;
    TUPLE* dst;

    OPC(r) = OPREG + 1;                 // 0x27a
    TYP(r) = ty;
    r->u.reg.sym = s;
    r->u.leaf.lflags |= 0x40;
    mem = NewRegLeaf(0x1004, (SYM*)&MxcsrSym, &MxcsrSym);
    n = TupVolatilize(TupMakeUnary(0x13b, ty, mem, mem, TupInsertBefore, t), 0);
    n = TupMakeUnaryNoDst(OPASSIGN, ty, mem, TupInsertBefore, t);
    res = TupVolatilize(n, 0);
    dst = DST(t);
    res->u.instr.dst = dst;
    DST(t) = 0;
    if (ISREGSYM(dst) && dst->u.reg.sym->def != 0) {
        if (dst->u.reg.sym->base->equivNext == 0)
            dst->u.reg.sym->def = res;
        else
            SymSetSyDef(dst->u.reg.sym, res);
    }
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
    return res;
}

// 0x10c1ab40 regs: t param_3. _mm_setcsr: ldmxcsr (0x11b) of the argument memory operand; marks MXCSR (SYMSET bits 0x54..0x5b)
TUPLE* __fastcall CgiExpandKNISetCSR(TUPLE* t)
{
    TUPLE* d = LDEF(SRC(t));
    TUPLE* n;
    TUPLE* mem;
    SBV* sbv;
    unsigned i;
    TUPLE* set;

    OPC(d) = OP_MOV;
    TupChangeSDSUtoSDMU(d);
    DST(d)->u.leaf.lflags |= 0x40;
    mem = DST(d);
    n = TupVolatilize(TupMakeUnary(0x11b, TYP(t), NewRegLeaf(0x1004, (SYM*)&MxcsrSym, &MxcsrSym), mem, TupInsertBefore, t), 0);
    sbv = SbvCreate(1);
    for (i = 0x54; i < 0x5c; i++)
        SbvSetBitInl(i, sbv);
    set = TupAlloc(TK_REGSET);
    OPC(set) = OPREGSET;
    set->u.set.value = (u32)sbv;
    TupAppendDst(n, set);
    SRC(t) = 0;
    TupUnlink(t);
    TupFree(t);
    LoLegalizeTuple(d);
    return n;
}

// 0x10c1ace0 regs: t param_3, arg param_4. Detaches an MMX argument from `t` and returns its operand: a defined
// symbol operand is used directly (copied when attached), otherwise a [base] memory reference of t's type
TUPLE* __fastcall CgiPrepMMXArgument(TUPLE* t, TUPLE* arg)
{
    TUPLE* d;
    TUPLE* v;

    TupUnlinkSrc(t, arg);
    d = arg->u.reg.sym->def;
    if (KIND(SRC(d)) == TK_DATAADDR) {
        SRC(d)->u.h.kind = TK_SYM;
        TupChangeLeafType(SRC(d), TYP(SRC(d)));
    }
    v = SRC(d);
    if (KIND(v) == TK_SYM) {
        if ((1u << KIND(v)) & TK_LEAF_MASK) {
            if (v->u.leaf.lflags & 0x10)
                v = TupCopy(v);
            v->u.leaf.lflags |= 0x10;
        }
        d->u.ins.prev->u.h.next = d->u.h.next;
        d->u.h.next->u.ins.prev = d->u.ins.prev;
        TupFree(d);
        return v;
    }
    return TupMakeIndir(OPBASED, TYP(t), 0, 0, 0, 0, 1, 0xff);
}

// 0x10c1ada0 regs: ty param_1, t eax. Builds `fld`-style load (opcode 0x63 or 0x1e3 for SSE-enabled) of a volatile tmp
// of type `ty` from the instruction's dst and canonicalizes it for x87
TUPLE* __fastcall CgiMakeFLDTemp(unsigned short ty, TUPLE* t)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* r = TupAlloc(TK_SYM);
    unsigned opc;
    TUPLE* n;

    OPC(r) = OPREG + 1;
    TYP(r) = ty;
    r->u.reg.sym = s;
    r->u.leaf.lflags |= 0x40;
    opc = (Module->flags44c & 0x8000000) ? (99 + 0x1e3) : 99;
    n = TupVolatilize(TupMakeUnary(opc, ty, r, DST(t), TupInsertAfter, t), 1);
    LfFPCanonicalFormSrc(n);
    LfFPCanonicalFormDst(n);
    return n;
}

// 0x10c1ae20 regs: t eax, opcode param_3. bt/bts/btr/btc on memory: builds `[base]` indir (volatile) + the 2-source bit-test
__declspec(noinline) void __fastcall CgiExpandHardBitTestIntrin(unsigned long opcode, TUPLE* t)
{
    TUPLE* src = SRC(t);
    TUPLE* base = NEXT(src);
    TUPLE* nextSrc = NEXT(base);
    unsigned short ty = TYP(t);
    unsigned pas = 0;
    TUPLE* ind;
    TUPLE* n;

    if (Globopt_flag != 0 && FWvmSafe == 0)
        pas = MscGetSrcPasIndex(t);
    ind = TupMakeIndir(OPBASED, ty, 0, 0, base, 0, pas, 0xff);
    ind->u.leaf.lflags |= 0x40;
    n = TupMakeInstr(0xb6, 0x1004, TupInsertAfter, t);
    n = TupMakeBinary(opcode, ty, ind, ind, nextSrc, TupInsertAfter, n);
    TupVolatilize(n, 0);
}

// 0x10c1aeb0 regs: t param_3. _bittest/_bittestandset/_bittestandreset/_bittestandcomplement (+64 forms), 0x5e2..0x5e7:
// dispatched by a jump table (PTR_LAB_10c1b55c) on intrin - 0x5e2 to CgiExpandHardBitTestIntrin-style bodies
// (0x1aeb0..0x1b57f: bt/bts/btr/btc on register or memory operand, setc into the result).
// [skeleton: the six case bodies share one shape]
TUPLE* __fastcall CgiBitTest(TUPLE* t, TUPLE** args)
{
    static const unsigned op[6] = { 0x23, 0x24, 0x25, 0x26, 0x27, 0x28 };   // bt, bts, btr, btc (+ forms); [unverified]
    unsigned idx = INTR(t)->intrin - 0x5e2;
    TUPLE* base = args[0];
    TUPLE* bit = args[1];
    TUPLE* n;
    TUPLE* cc;
    TUPLE* res;

    n = TupMakeInstr(op[idx], TYP(t), TupInsertBefore, t);
    TupAppendSrc(n, base);
    TupAppendSrc(n, bit);
    cc = CgiAppendCCDst(n);
    if (DST(t) != 0 && KIND(DST(t)) != TK_SYMSET) {
        // result = carry flag
        res = TupMakeUnary(0x9c, TYP(DST(t)), DST(t), cc, TupInsertAfter, n);       // setc
        if (ISREGSYM(DST(t)) && DST(t)->u.reg.sym->def != 0)
            DST(t)->u.reg.sym->def = res;
    }
    MscUnlinkAndFreeArgs(t);
    return n;
}

// 0x10c1b580 regs: t param_3. bswap (0x347 = _byteswap_ushort, 0x348 = ulong, 0x349 = uint64): ushort is `xchg al,ah`
// done through two byte equivalents (SymMakeEquiv at offsets 0 and 1 with swapped moves); ulong is the bswap instruction;
// uint64 swaps the halves and bswaps each (LoMapI64Early)
TUPLE* __fastcall CgiExpandBswap(TUPLE* t)
{
    TUPLE* d = DST(t);
    TUPLE* src;
    TUPLE* srcDef;
    SYM* s;
    SYM* e0;
    SYM* e1;
    TUPLE* n;
    TUPLE* r;
    unsigned short in = INTR(t)->intrin;

    if (!(KIND(d) == TK_REG && d->u.reg.sym->kind == SK_TMP && d->u.reg.sym->def != 0)) {
        // dst is not a defined tmp: route it through a fresh tmp
        SYM* ns = SymMakeTmpReg(TYP(d));
        TUPLE* nr = NewRegLeaf(TYP(d), ns, ns);
        TupMakeUnary(OP_MOV, TYP(d), d, nr, TupInsertAfter, t);
        TupReplaceDst(t, d, nr);
        SymSetSyDef(ns, t);
        d = nr;
    }
    srcDef = LDEF(SRC(t));
    src = SRC(srcDef);
    if (in == 0x347) {
        // 16-bit: copy to a tmp, swap its two byte halves
        TUPLE* tmp = TupMakeTmpUnary(OP_MOV, 0x2002, src, TupInsertBefore, t);
        SYM* base = DST(tmp)->u.reg.sym;
        SYM* hi = SymAlloc(SK_TMP);
        SYM* lo = SymAlloc(SK_TMP);
        TUPLE* a;
        TUPLE* b;
        hi->ty = 0x2002; hi->size = 2; hi->base = hi; hi->alignCode = 2;
        lo->ty = 0x2002; lo->size = 2; lo->base = lo; lo->alignCode = 2;
        e0 = SymMakeEquiv(base, 0x2001, 1, 0);
        e1 = SymMakeEquiv(hi, 0x2001, 1, 1);
        a = NewRegLeaf(0x2001, e0, base);
        b = NewRegLeaf(0x2001, e1, d->u.reg.sym);
        n = TupMakeUnary(OP_MOV, 0x2001, b, a, TupInsertBefore, t);
        TupAppendDst(n, NewRegLeaf(0x2002, hi, hi));
        SymSetSyDef(hi, n);
        SymSetSyDef(lo, n);
        MscUnlinkAndFreeArgs(t);
        return n;
    }
    if (in == 0x349)
        LoMapI64Early(t, 0);
    r = TupMakeUnary(0x15, TYP(t), d, src, TupInsertBefore, t);          // bswap
    if (d->u.reg.sym->base->equivNext == 0)
        d->u.reg.sym->def = r;
    else
        SymSetSyDef(d->u.reg.sym, r);
    MscUnlinkAndFreeArgs(t);
    return r;
}

// 0x10c1baf0 regs: f eax, t param_3. Reader-side lowering of _rotl64/_rotr64 with a constant count: builds the
// shld/shrd pair (or the swap form when the count is 32) with a branch on count & 32, using TupMakeTmpCompare
TUPLE* __fastcall CgiReaderRot64(FUNC* f, TUPLE* t)
{
    SYM* s;
    TUPLE* a = SRC(t);
    TUPLE* cnt = NEXT(a);
    TUPLE* cmp;
    TUPLE* lab = TupMakeLabel(newlabel());
    TUPLE* br;
    TUPLE* lo;
    TUPLE* hi;
    TUPLE* n;

    s = SymMakeTmpReg(TYP(a));
    {
        TUPLE* nr = TupAlloc(TK_REG);
        OPC(nr) = OPREG;
        TYP(nr) = TYP(a);
        nr->u.reg.sym = s;
        nr->u.reg.reg = s;
        lo = TupMakeUnary(OP_MOV, TYP(a), nr, a, TupInsertBefore, t);
    }
    cmp = TupMakeTmpCompare(OPCMP, 0x1004, cnt, TupMakeIntConst(0x1004, 32), TupInsertBefore, t);
    br = TupMakeBranch(OPBRANCH, CC_NE, lab, DST(cmp), 0, TupInsertBefore, t);
    hi = TupMakeBinary(0x2ae + 0, TYP(a), DST(lo), DST(lo), cnt, TupInsertBefore, t);
    TupInsertBefore(t, lab);
    n = TupMakeBinary(0x2b0, TYP(a), DST(t), DST(lo), cnt, TupInsertBefore, t);
    TupAppendSrcInstrMemRefRegs(n);
    TupAppendDst(n, DST(hi));
    TupReplaceSrc(n, SRC(n), DST(hi));
    MscUnlinkAndFreeArgs(t);
    return n;
}

// 0x10c1c170 regs: t eax. 64-bit rotate by exactly 32: swaps the two halves (`mov lo,hi; mov hi,lo` through equivalents)
TUPLE* __fastcall CgiExpandRot64Swap(TUPLE* t)
{
    SYM* s = SymAlloc(SK_TMP);
    TUPLE* r = TupAlloc(TK_REG);
    TUPLE* n;

    OPC(r) = OPREG;
    r->u.reg.sym = s;
    n = TupMakeUnary(OP_MOV, 0x1008, DST(t), SRC(t), TupInsertBefore, t);
    LoMapI64Early(n, 0);
    {
        SYM* lo = SymMakeEquiv(DST(n)->u.reg.sym, 0x2004, 4, 0);
        SYM* hi = SymMakeEquiv(DST(n)->u.reg.sym, 0x2004, 4, 4);
        CgiColorTmpregs(NewRegLeaf(0x2004, lo, lo), NewRegLeaf(0x2004, hi, hi));
    }
    MscUnlinkAndFreeArgs(t);
    return n;
}

// 0x10c1c3f0 regs: t eax. _rotl64/_rotr64 with a variable count: both halves go through shld/shrd (TupMakeTernary), then
// `test cl,32; cmovne`-style fix-up for counts >= 32
TUPLE* __fastcall CgiExpandRot64(TUPLE* t)
{
    TUPLE* a = SRC(t);
    TUPLE* cnt = NEXT(a);
    SYM* s = SymMakeTmpReg(0x2004);
    TUPLE* lo;
    TUPLE* hi;
    TUPLE* n;
    TUPLE* sh1;
    TUPLE* sh2;

    lo = TupMakeTmpUnary(OP_MOV, 0x2004, a, TupInsertBefore, t);
    LoMapI64Early(lo, 0);
    hi = TupMakeTmpUnary(OP_MOV, 0x2004, NEXT(a), TupInsertBefore, t);
    sh1 = TupMakeTernary(0xec, 0x2004, DST(lo), DST(lo), DST(hi), cnt, TupInsertBefore, t);      // shld
    sh2 = TupMakeTernary(0xed, 0x2004, DST(hi), DST(hi), DST(lo), cnt, TupInsertBefore, t);      // shrd
    CgiColorTmpregs(SRC(sh1), DST(sh1));
    CgiColorTmpregs(SRC(sh2), DST(sh2));
    n = TupMakeUnary(OP_MOV, 0x1008, DST(t), DST(sh1), TupInsertBefore, t);
    MscUnlinkAndFreeArgs(t);
    return n;
}

// 0x10c1caf0 regs: t eax. 64-bit abs: `mov hi; sar/cdq; xor; sub; sbb` on the two halves with an explicit CC dst
TUPLE* __fastcall CgiExpandAbs64(TUPLE* t)
{
    SYM* s;
    TUPLE* v = SRC(t);
    TUPLE* lo;
    TUPLE* hi;
    TUPLE* sign;
    TUPLE* sub;
    TUPLE* sbb;

    lo = TupMakeUnary(OP_MOV, 0x1008, NewRegLeaf(0x1008, SymMakeTmpReg(0x1008), 0), v, TupInsertBefore, t);
    LoMapI64Early(lo, 0);
    s = SymMakeEquiv(DST(lo)->u.reg.sym, 0x1004, 4, 4);
    hi = NewRegLeaf(0x1004, s, 0);
    sign = TupMakeBinary(0x2e, 0x1004, hi, hi, TupMakeIntConst(0x1004, 31), TupInsertBefore, t);   // sar 31
    sub = TupMakeBinary(0x2c, 0x1004, DST(lo), DST(lo), DST(sign), TupInsertBefore, t);             // xor
    TupAppendDst(sub, 0);
    CgiAppendCCDst(sub);
    sbb = TupMakeBinary(0x32, 0x1004, DST(lo), DST(lo), DST(sign), TupInsertBefore, t);
    TupAppendSrc(sbb, DST(sub));
    CgiColorTmpregs(SRC(sbb), DST(sbb));
    MscUnlinkAndFreeArgs(t);
    return sbb;
}

// 0x10c1d210 regs: opcode param_3, t eax. Interlocked logical op on an indir (lock and/or/xor) done as an inline loop
// with a label and a `lock cmpxchg` retry branch when the result value is needed
void __fastcall CgiLogicalHardIntrin(unsigned long opcode, TUPLE* t)
{
    TUPLE* base = NEXT(SRC(t));
    TUPLE* val = NEXT(base);
    TY ty = TYP(val);
    unsigned sz = ty & 0xfff;
    unsigned pas = (Globopt_flag != 0 && FWvmSafe == 0) ? MscGetSrcPasIndex(t) : 0;
    TUPLE* ind = TupMakeIndir(OPBASED, ty, 0, 0, base, 0, pas, 0xff);
    TUPLE* n;

    ind->u.leaf.lflags |= 0x40;
    if (TYP(DST(t)) != 0x9000 && KIND(DST(t)) != TK_SYMSET) {
        // the old value is wanted: old = [mem]; L: new = old; new op= val; lock cmpxchg [mem], new; jne L
        SYM* acc = &RegSym[sz == 1 ? sz + 0x10 : (sz == 2) * 8 + 1];
        TUPLE* old = NewRegLeaf(ty, acc, acc);
        SYM* ret = sz == 1 ? &RegSym[0x11] : sz == 2 ? &RegSym[9] : &RegSym[1];
        SYM* ns = &RegSym[NEXT(NEXT(val))->u.reg.reg->key];
        TUPLE* nw = NewRegLeaf(ty, ns, ns);
        TUPLE *lab, *cc;
        SYM* s;

        n = TupVolatilize(TupMakeUnary(OP_MOV, ty, old, ind, TupInsertAfter, t), 0);
        lab = TupMakeLabel(newlabel());
        TupInsertAfter(n, lab);
        n = TupMakeUnary(OP_MOV, ty, nw, TupCopy(old), TupInsertAfter, lab);
        n = TupMakeBinary(opcode, ty, TupCopy(nw), TupCopy(nw), val, TupInsertAfter, n);
        if ((Module->flags454 & 0x200) == 0)
            n = TupMakeInstr(0xb6, 0x1004, TupInsertAfter, n);        // lock
        n = TupMakeBinary(0xda, ty, TupCopy(ind), TupCopy(ind), TupCopy(nw), TupInsertAfter, n);
        n = TupVolatilize(n, 0);
        TupAppendDst(n, TupCopy(old));
        s = SymMakeTmpReg(0x9000);
        cc = NewRegLeaf(0x9000, s, &RegSym[0x75]);
        TupAppendDst(n, cc);
        cc->u.reg.sym->def = n;
        n = TupMakeBranch(0xf, 2, lab, cc, n, TupInsertAfter, n);
        if (DST(t)->u.reg.reg != ret)
            TupMakeUnary(OP_MOV, ty, DST(t), TupCopy(old), TupInsertAfter, n);
    } else {
        n = t;
        if ((Module->flags454 & 0x200) == 0)
            n = TupMakeInstr(0xb6, 0x1004, TupInsertAfter, t);
        n = TupMakeBinary(opcode, ty, ind, TupCopy(ind), val, TupInsertAfter, n);
        TupVolatilize(n, 0);
    }
}

// 0x10c1d540 regs: def eax. Drops the esp (RegSym[5]) leaf from the def's sources
__declspec(noinline) void __fastcall CgiRemoveEspUse(TUPLE* def)
{
    TUPLE* l;

    for (l = SRC(def); l != 0 && (KIND(l) != TK_REG || l->u.reg.reg != &RegSym[5]); l = NEXT(l))
        ;
    TupRemoveSrc(def, l);
}

// 0x10c1d570 regs: args param_4, t. Segment-relative (fs:) read/write of 1/2/4 bytes at a constant offset: a SEGOFF indir
// with segment override (fs) of the access type; `write` selects store; warns when the offset is not aligned
void __fastcall CgiReadWriteFS(TUPLE* t, TUPLE** args, unsigned short ty, int write)
{
    TUPLE* off = LVAL(args[0]);
    TUPLE *mem, *n;

    if (KIND(off) == TK_ICONST) {
        int o = *(int*)&off->u.icon.value;
        mem = TupAlloc(TK_EA);
        OPC(mem) = OPSEGOFF;
        TYP(mem) = ty;
        mem->u.mem.sym = 0;
        mem->u.mem.disp = o;
        mem->u.mem.pas = 5;
        mem->u.mem.align = (u8)MscRestrictAlign(ty, log2_inl(TY_SIZE(ty) ? 2 * TY_SIZE(ty) - 1 : 8) + 1);
    } else {
        n = TupMakeTmpUnary(OP_MOV, TYP(off), off, TupInsertBefore, t);
        mem = TupMakeIndir(OPBASED, ty, 0, 0, DST(n), 0, 5, 0xff);
    }
    mem->u.leaf.lflags |= 0x40;
    mem->u.leaf.lflags2 = (mem->u.leaf.lflags2 & ~2) | 5;           // segment override fs
    if (write != 0) {
        if (KIND(off) == TK_ICONST && *(int*)&off->u.icon.value == 0)
            warning(1, 0x2dd);                                      // writing fs:0
        n = TupMakeTmpUnary(OP_MOV, ty, LVAL(args[1]), TupInsertBefore, t);
        TupVolatilize(TupMakeUnary(OP_MOV, ty, mem, DST(n), TupInsertBefore, t), 0);
    } else {
        n = TupVolatilize(TupMakeTmpUnary(OP_MOV, ty, mem, TupInsertBefore, t), 0);
        n = TupMakeUnary(OP_MOV, ty, DST(t), DST(n), TupInsertBefore, t);
        if (((1 << KIND(DST(n))) & 6) != 0 && LDEF(DST(n)) != 0)
            SetSymDef(DST(n)->u.reg.sym, n);
    }
    MscUnlinkAndFreeArgs(t);
}

// 0x10c1d760 regs: width eax, mem ecx(param_2), t param_3. Hard form of fs: increment/add: `inc`/`add` into the memory
// operand with the flags dst
void __fastcall CgiLowerHardIncAddFS(unsigned short ty, TUPLE* mem, TUPLE* addend, TUPLE* where)
{
    TUPLE* n;

    if (addend == 0)
        n = TupMakeUnary(0x21, ty, mem, mem, TupInsertBefore, where);               // inc
    else
        n = TupMakeBinary(0x2d, ty, mem, mem, addend, TupInsertBefore, where);    // add
    TupAppendDst(n, NewRegLeaf(0x9000, (SYM*)&FlagsSym, &FlagsSym));
}

// 0x10c1d7c0 regs: width param_1(eax), t. lock-free fs: inc/add: builds the SEGOFF indir (volatile, fs segment) and the
// 0x298 pseudo-instruction carrying the intrinsic number; the optional addend is made a register/immediate source
// misc.obj log2 10b98820, inlined by LTCG at the original's MscRestrictAlign argument
void __fastcall CgiLowerIncAddFS(unsigned short ty, TUPLE* offLeaf, TUPLE* t, TUPLE* addend)
{
    TUPLE* mem;
    TUPLE* n;
    TUPLE* c;

    Function->flags |= 0x10000000;
    if (KIND(offLeaf) != TK_ICONST) {
        n = TupMakeTmpUnary(OP_MOV, TYP(offLeaf), offLeaf, TupInsertBefore, t);
        mem = TupMakeIndir(OPBASED, ty, 0, 0, DST(n), 0, 5, 0xff);
    } else {
        TUPLE* ea = TupAlloc(TK_INDIR);
        OPC(ea) = OPSEGOFF;
        TYP(ea) = ty;
        ea->u.mem.sym = 0;
        ea->u.mem.disp = (int)offLeaf->u.icon.value;
        ea->u.mem.pas = 5;
        ea->u.mem.align = (u8)MscRestrictAlign(ty, log2_inl(TY_SIZE(ty) ? 2 * TY_SIZE(ty) - 1 : 8) + 1);
        mem = ea;
    }
    mem->u.leaf.lflags |= 0x40;
    mem->u.leaf.lflags2 = (mem->u.leaf.lflags2 & 0xfd) | 5;
    c = TupAlloc(TK_ICONST);
    OPC(c) = OPICONST;
    TYP(c) = 0x1004;
    c->u.icon.value = INTR(t)->intrin;
    n = TupMakeUnaryNoDst(0x298, ty, c, TupInsertBefore, t);
    TupAppendSrc(n, mem);
    if (addend != 0) {
        if (KIND(addend) != TK_ICONST)
            addend = DST(TupMakeTmpUnary(OPARG, ty, addend, TupInsertBefore, t));
        TupAppendSrc(n, addend);
    }
    TupAppendDst(n, NewRegLeaf(0x9000, (SYM*)&FlagsSym, &FlagsSym));
    MscUnlinkAndFreeArgs(t);
}

// 0x10c1d950 regs: t param_3, args = param_4. _BitScanForward/_BitScanReverse (0x538/0x53a): bsf/bsr into a tmp, setnz
// into the return value, and the tmp stored through the pointer argument (indir); builds the 'index' PAS set
void __fastcall CgiBitScan(TUPLE* t, TUPLE** args)
{
    int fwd = INTR(t)->intrin == 0x538;
    TUPLE* v = LVAL(args[1]);
    TUPLE *n, *d, *mv, *l, *res, *cc;
    SYM* s;

    if (KIND(v) == TK_ICONST)
        v = DST(TupMakeTmpUnary(OP_MOV, 0x1004, v, TupInsertBefore, t));
    s = SymMakeTmpReg(0x1004);
    n = TupMakeUnary(fwd ? 0xc8 : 0xc9, 0x1004, NewRegLeaf(0x1004, s, s), v, TupInsertBefore, t);      // bsf / bsr
    s->def = n;
    d = LVAL(args[0]);
    if (KIND(d) == TK_DATAADDR)
        KIND(d) = TK_SYM;
    else {
        if (((1 << KIND(d)) & 6) == 0)
            d = DST(TupMakeTmpUnary(OP_MOV, 0x1004, d, TupInsertBefore, t));
        d = TupMakeIndir(OPBASED, 0x1004, 0, 0, d, 0, 5, 0xff);
    }
    mv = TupMakeUnary(OP_MOV, 0x1004, d, DST(n), TupInsertBefore, t);
    res = 0;
    for (l = DST(t); l != 0; l = NEXT(l)) {
        if (KIND(l) == TK_SYMSET) {
            if (((1 << KIND(d)) & 6) == 0)
                TupAppendDst(mv, l);
        } else
            res = l;
    }
    if (res != 0) {
        s = SymMakeTmpReg(0x9000);
        cc = NewRegLeaf(0x9000, s, &RegSym[0x75]);
        TupAppendDst(n, cc);
        cc->u.reg.sym->def = n;
        mv = TupMakeUnary(0x1d8, TYP(res), res, cc, TupInsertBefore, t);             // setne
        if (((1 << KIND(res)) & 6) != 0 && LDEF(res) != 0)
            SetSymDef(res->u.reg.sym, mv);
    } else
        TupAppendDst(n, NewRegLeaf(0x9000, &RegSym[0x75], &RegSym[0x75]));
    MscUnlinkAndFreeArgs(t);
}

// 0x10c1dcc0 regs: t param_3. SSE sqrt: sqrtss/sqrtsd (0x265/0x299 by size) into a tmp, then the scalar move 0x189/0x1a8
TUPLE* __fastcall CgiExpandSqrt(TUPLE* t)
{
    TUPLE* d = LDEF(SRC(t));
    unsigned short ty = TYP(t);
    TUPLE* src;
    SYM* s;
    TUPLE* r;
    TUPLE* sq;
    TUPLE* mv;

    if (OPC(d) != OPILLEGAL) {
        LoFixIndir(d, DST(d), TupReplaceDst);
        LoFixIndir(d, SRC(d), TupReplaceSrc);
        if (NEXT(SRC(d)) != 0)
            LoFixIndir(d, NEXT(SRC(d)), TupReplaceSrc);
    }
    src = SRC(d);
    s = SymMakeTmpReg(ty);
    r = NewRegLeaf(ty, s, s);
    sq = TupMakeUnary((((((ty & 0xfff) - 8) != 0) ? 0xffffffffu : 0u) & 0xffffffcc) + 0x265, ty, r, src, TupInsertBefore, t);
    r->u.reg.sym->def = sq;
    mv = TupMakeUnary((((((ty & 0xfff) - 8) != 0) ? 0xffffffffu : 0u) & 0xffffff9c) + 0x189, ty, DST(t), DST(sq), TupInsertBefore, t);
    if ((((1 << KIND(DST(mv))) & 6) != 0) && DST(mv)->u.reg.sym->def != 0) {
        if (DST(mv)->u.reg.sym->base->equivNext == 0)
            DST(mv)->u.reg.sym->def = mv;
        else
            SymSetSyDef(DST(mv)->u.reg.sym, mv);
    }
    MscUnlinkAndFreeArgs(t);
    TupUnlink(t);
    TupFree(t);
    return mv;
}

// 0x10c1de10 regs: t param_3. SSE fabs: andps/andpd with a sign-mask constant (a module data item __real@...)
static __forceinline SSR* CgiMakeAbsMask(int signByte)
{
    SSR* m = newnametab(Symtab0, 6, 0x10, 4, 4, 1, 0x1a0, 0);
    char *rec, *it;
    unsigned char* p;

    *(unsigned*)((char*)m + 0x37) = (*(unsigned*)((char*)m + 0x37) & 0xe9ffffff) | 0x8000000;
    *(unsigned*)((char*)m + 0x3b) |= 0x10;
    if (signByte == 7) {
        SSEAbsDoubleMask = m;
        *(const char**)((char*)m + 4) = "__mask@@AbsDouble@";
    } else {
        SSEAbsFloatMask = m;
        *(const char**)((char*)m + 4) = "__mask@@AbsFloat@";
    }
    *(int*)((char*)m + 0xc) = 0;
    SsrSegmap(m);
    rec = (char*)new_init((enum INIT_TYPE)0);
    *(int*)(rec + 0xc) = 0;
    *(int*)(rec + 0x10) = *(int*)((char*)m + 0x28);
    it = (char*)new_init((enum INIT_TYPE)1);
    *(char**)(rec + 4) = it;
    *(int*)(it + 0x1a) = 1;
    *(int*)(it + 8) = 6;
    *(short*)(it + 0xc) = 0x10;
    p = (unsigned char*)getmem(4, 0x10);
    *(unsigned char**)(it + 0xe) = p;
    memset(p, 0xff, 0x10);
    (*(unsigned char**)(it + 0xe))[signByte] = 0x7f;
    (*(unsigned char**)(it + 0xe))[15] = 0x7f;
    put_init((INITIL*)rec);
    return m;
}

TUPLE* __fastcall CgiExpandAbs(TUPLE* t)
{
    TY ty = TYP(t);
    TUPLE *d, *src, *m, *r, *n;
    SYM* mask;
    unsigned andOp, movOp;

    // the 16-byte mask constants are created once per module
    if ((ty & 0xfff) == 8) {
        if (SSEAbsDoubleMask == 0)
            CgiMakeAbsMask(7);
        mask = SymMakeUserVar(SSEAbsDoubleMask);
        andOp = 0x164;
        movOp = 0x189;
    } else {
        if (SSEAbsFloatMask == 0)
            CgiMakeAbsMask(3);
        mask = SymMakeUserVar(SSEAbsFloatMask);
        andOp = 0x10e;
        movOp = 0x125;
    }
    d = LDEF(SRC(t));
    if (OPC(d) != OPILLEGAL) {
        LoFixIndir(d, DST(d), TupReplaceDst);
        LoFixIndir(d, SRC(d), TupReplaceSrc);
        if (SRC(d) != 0)
            LoFixIndir(d, NEXT(SRC(d)), TupReplaceSrc);
    }
    src = SRC(d);
    m = TupMakeTmpBinary(andOp, ty, src, TupMakeSym(0x27b, ty, SymMakeEquiv(mask, ty, ty & 0xfff, 0)), TupInsertBefore, t);
    r = DST(m);
    if (((1 << KIND(src)) & 6) != 0 && LDEF(src) != 0)
        r->u.reg.reg = src->u.reg.reg;
    else {
        TUPLE* c = TupMakeTmpUnary(movOp, ty, src, TupInsertBefore, m);
        TupReplaceSrc(m, SRC(m), DST(c));
        r->u.reg.reg = DST(c)->u.reg.reg;
    }
    n = TupMakeUnary(movOp, ty, DST(t), r, TupInsertBefore, t);
    if (((1 << KIND(DST(t))) & 6) != 0 && LDEF(DST(t)) != 0)
        SetSymDef(DST(t)->u.reg.sym, n);
    MscUnlinkAndFreeArgs(t);
    t->u.ins.prev->u.h.next = NEXT(t);
    NEXT(t)->u.ins.prev = t->u.ins.prev;
    TupFree(t);
    return n;
}

// 0x10c1e160 regs: t param_3 (arg list param_2). MMX/XMM intrinsics taking a pointer argument (flag 0x80 in the attrs): the
// pointer operand becomes a memory operand of the access type CgiGetIntrinMemOpType picks, loaded/stored through a tmp
void __fastcall CgiProcessPtrArg(TUPLE* arg, TUPLE* t)
{
    TUPLE* def = LDEF(arg);
    TUPLE* v = SRC(def);
    TUPLE *mem, *r;
    TY mty, ty;
    SYM *s, *eq;
    unsigned in;

    if ((TYP(arg) >> 12) != 3 && (TYP(arg) >> 12) != 4)
        return;
    if ((TYP(v) >> 12) != 3 && (TYP(v) >> 12) != 4)
        return;
    mty = CgiGetIntrinMemOpType(t);
    ty = mty;
    if (KIND(v) == TK_INDIR || KIND(v) == TK_ICONST) {
        r = TupMakeTmpUnary(OPASSIGN, TYP(v), v, TupInsertBefore, def);
        TupReplaceSrc(def, v, DST(r));
        v = SRC(def);
    }
    in = INTR(t)->intrin;
    if (KIND(v) == TK_DATAADDR) {
        s = v->u.sym.u.sym;
        if (in == 0x205 || in == 0x2a7 || in == 0x30a || in == 0x5d7) {
            if ((mty & 0xfff) != s->size) {
                if ((s->ty & 0xf000) == 0x5000)
                    ty = (TY)(s->size | 0xe000);
                else if ((1 << (s->ty >> 12)) & 0x1e)
                    ty = (TY)(s->size | 0xf000);
            }
        }
        eq = SymMakeEquiv(s, ty, ty & 0xfff, 0);
        if (s->kind == 3 || s->kind == 4 || s->kind == 5 || s->kind == 6)
            mem = TupMakeSym(OPLOCAL, ty, eq);
        else
            mem = TupMakeSym(0x27b, ty, eq);
    } else {
        if (in == 0x205 || in == 0x2a7 || in == 0x30a || in == 0x5d7)
            return;
        mem = TupMakeIndir(OPBASED, mty, 0, 0, v, 0, 0, 0xff);
    }
    if (mem == 0)
        return;
    s = SymMakeTmpReg(mty);
    TupUnlinkSrc(def, v);
    TupAppendSrc(def, mem);
    r = NewRegLeaf(mty, s, s);
    SetSymDef(s, def);
    TupReplaceDst(def, DST(def), r);
    TYP(def) = mty;
    if (ty != mty) {
        OPC(def) = OPCONVERT;
        r = DST(TupMakeTmpUnary(OPARG, mty, DST(def), TupInsertListAfter, def));
    }
    TupReplaceSrc(t, arg, r);
}

// 0x10c1e3e0 regs: t eax. The memory operand type of an MM intrinsic: class | 4 for movd-like (0x125, 0x1fc), class | 8 for
// movq-like (0x189, 0x1a8, 0x1fd), else the tuple's own type
unsigned short __fastcall CgiGetIntrinMemOpType(TUPLE* t)
{
    unsigned short c = TYP(t);
    unsigned cls;
    c >>= 12;
    cls = c;

    switch (IntrinOpcodeMap[INTR(t)->intrin].opcode) {
    case 0x189: case 0x1a8: case 0x1fd:
        return cls << 12 | 8;
    case 0x125: case 0x1fc:
        return cls << 12 | 4;
    default:
        return TYP(t);
    }
}

// 0x10c1e520 regs: t eax. Intrinsics whose memory operand may be unaligned (loadu/storeu-class)
int __fastcall CgiIsUnalignedIntrin(TUPLE* t)
{
    int in = INTR(t)->intrin;

    if (in <= 0x30a) {
        if (in == 0x30a || in == 0x205 || in == 0x2a7)
            goto yes;
    } else if (in == 0x5d7)
        goto yes;
    goto no;
yes:
    return 1;
no:
    return 0;
}

// 0x10c1e550 regs: t param_3. Peephole on an MM instruction's sources: a source defined by a reversible move (movaps/movups
// pairs, 0x11f<->0x126, 0x17f<->0x18b, 0x181<->0x182) that doesn't change the type is folded into the user
void __fastcall CgiExpandIntrinPeep(TUPLE* t)
{
    TUPLE* l = SRC(t);

    for (;;) {
        TUPLE* d;
        int foldable = 0;

        if (l == 0 || (((1 << KIND(l)) & 6) == 0) || (d = l->u.reg.sym->def) == 0)
            return;
        if (OPC(t) != OPC(d)) {
            if ((((1 << KIND(SRC(d))) & 6) != 0) && SRC(d)->u.reg.sym->def != 0) {
                switch (OPC(d)) {
                case 0x11f: foldable = (OPC(t) == 0x126); break;
                case 0x126: foldable = (OPC(t) == 0x11f); break;
                case 0x182: foldable = (OPC(t) == 0x181); break;
                case 0x181: foldable = (OPC(t) == 0x182); break;
                case 0x17f: foldable = (OPC(t) == 0x18b); break;
                case 0x18b: foldable = (OPC(t) == 0x17f); break;
                }
                if (foldable)
                    goto fold;
            }
            if (OPC(t) != 0x1a8 || OPC(d) != 0x189)
                return;
        }
    fold:
        if (((TYP(d) ^ TYP(l)) & 0xfff) != 0)
            return;
        TupReplaceSrc(t, l, SRC(d));
        if (!(((1 << KIND(SRC(d))) & 6) != 0 && SRC(d)->u.reg.sym->def != 0) && OPC(t) != 0x1a8)
            OPC(t) = OPC(d);
        if (d->u.ins.prev)
            d->u.ins.prev->u.h.next = d->u.h.next;
        if (d->u.h.next)
            d->u.h.next->u.ins.prev = d->u.ins.prev;
        d->u.h.next = 0;
        d->u.ins.prev = 0;
        OPC(d) = OPILLEGAL;
        l = SRC(t);
    }
}

// 0x10c1e740 regs: t. The libm function name for a floating intrinsic (0 when it has none)
// (header note: 15.00 gives SseGetLibmFuncName three parameters (int, TUPLE*, int); 14.00 0x10c66880 takes only the
// intrinsic number -- see work/fleet/cgintrin.md.)
char* __fastcall CgiGetLibmName(TUPLE* t)
{
    char* name;

    name = 0;
    if (KIND(t) == TK_INTRINSIC && (TYP(t) & 0xf000) == 0xe000 && (TYP(t) & 0xfff) <= 8)
        name = SseGetLibmFuncName(INTR(t)->intrin);
    return name;
}

// 0x10c1e780 regs: t. SSE floor/ceil with SSE2 only: round via the magic-constant trick (add 2^52, sub 2^52, fix up with
// a compare + and-mask), using constants from CgiGetFlConstTup
TUPLE* __fastcall CgiSseExpandFloor(TUPLE* t)
{
    TY ty = TYP(t);
    TUPLE* d = LDEF(SRC(t));
    TUPLE *x, *sign, *big, *one, *round, *n, *c;
    SYM* s;

    if (OPC(d) != OPILLEGAL) {
        LoFixIndir(d, DST(d), TupReplaceDst);
        LoFixIndir(d, SRC(d), TupReplaceSrc);
        if (SRC(d) != 0)
            LoFixIndir(d, NEXT(SRC(d)), TupReplaceSrc);
    }
    x = TupMakeUnary((TYP(t) & 0xfff) == 8 ? 0x189 : 0x125, ty, TupMakeSym(0x27a, ty, SymMakeTmpReg(ty)), SRC(d), TupInsertBefore, t);

    c = CgiGetFlConstTup(TYP(t) & 0xfff, -0.0, -0.0f);                  // the sign bit of x
    SseRetypeOpr(c, 0xe);
    s = SymMakeTmpReg(ty);
    n = TupMakeUnary(0x28d, ty, NewRegLeaf(ty, s, s), c, TupInsertBefore, t);
    SymSetSyDefInl(DST(n)->u.reg.sym, n);
    sign = TupMakeBinary(OPAND, ty, TupMakeSym(0x27a, ty, SymMakeTmpReg(ty)), DST(n), DST(x), TupInsertBefore, t);

    c = CgiGetFlConstTup(TYP(t) & 0xfff, 4503599627370496.0, 8388608.0f);   // 2^52, 2^23
    SseRetypeOpr(c, 0xe);
    s = SymMakeTmpReg(ty);
    big = TupMakeUnary(0x28d, ty, NewRegLeaf(ty, s, s), c, TupInsertBefore, t);
    SymSetSyDefInl(DST(big)->u.reg.sym, big);
    c = CgiGetFlConstTup(TYP(t) & 0xfff, 1.0, 1.0f);
    SseRetypeOpr(c, 0xe);
    s = SymMakeTmpReg(ty);
    one = TupMakeUnary(0x28d, ty, NewRegLeaf(ty, s, s), c, TupInsertBefore, t);
    SymSetSyDefInl(DST(one)->u.reg.sym, one);

    big = TupMakeBinary(OPOR, ty, TupMakeSym(0x27a, ty, SymMakeTmpReg(ty)), DST(big), DST(sign), TupInsertBefore, t);
    s = SymMakeTmpReg(ty);                                              // round = (x + big) - big
    n = TupMakeBinary(OPADD, ty, NewRegLeaf(ty, s, s), DST(x), DST(big), TupInsertBefore, t);
    SymSetSyDefInl(DST(n)->u.reg.sym, n);
    round = TupMakeBinary(OPSUB, ty, TupMakeSym(0x27a, ty, SymMakeTmpReg(ty)), DST(n), DST(big), TupInsertBefore, t);
    s = SymMakeTmpReg(ty);                                              // round - x > 0 ? 1 : 0
    n = TupMakeBinary(OPSUB, ty, NewRegLeaf(ty, s, s), DST(round), DST(x), TupInsertBefore, t);
    SymSetSyDefInl(DST(n)->u.reg.sym, n);
    {
        unsigned op = (TYP(t) & 0xfff) == 8 ? 0x258 : 0x242;
        s = SymMakeTmpReg(ty);
        n = TupMakeBinary(op, ty, NewRegLeaf(ty, s, s), DST(n), DST(sign), TupInsertBefore, t);
        SymSetSyDefInl(DST(n)->u.reg.sym, n);
    }
    s = SymMakeTmpReg(ty);
    n = TupMakeBinary(OPAND, ty, NewRegLeaf(ty, s, s), DST(n), DST(one), TupInsertBefore, t);
    SymSetSyDefInl(DST(n)->u.reg.sym, n);
    s = SymMakeTmpReg(ty);
    n = TupMakeBinary(OPSUB, ty, NewRegLeaf(ty, s, s), DST(round), DST(n), TupInsertBefore, t);
    SymSetSyDefInl(DST(n)->u.reg.sym, n);

    n = TupMakeUnary(0x28d, ty, DST(t), DST(n), TupInsertBefore, t);
    if (((1 << KIND(DST(t))) & 6) && DST(t)->u.reg.sym->def != 0)
        SymSetSyDef(DST(n)->u.reg.sym, n);
    MscUnlinkAndFreeArgs(t);
    t->u.ins.prev->u.h.next = NEXT(t);
    NEXT(t)->u.ins.prev = t->u.ins.prev;
    TupFree(t);
    return x;
}

// 0x10c1ee60 regs: t. invlpg [mem]: the address argument (indir of its pointer) with PAS sets
TUPLE* __fastcall CgiExpandInvlpg(TUPLE* t)
{
    TUPLE* def = LDEF(SRC(t));
    TY ty = TYP(SRC(def));
    unsigned spas = 0;
    unsigned dpas = 0;
    SYM* s;
    TUPLE *r, *mv, *n;

    if (Globopt_flag != 0 && FWvmSafe == 0) {
        dpas = MscGetDstPasIndex(t);
        spas = MscGetSrcPasIndex(t);
    }
    {
        TUPLE* v = SRC(def);
        unsigned op = LoMoveOpcode(ty);
        s = SymMakeTmpReg(ty);
        r = NewRegLeaf(ty, s, s);
        mv = TupMakeUnary(op, ty, r, v, TupInsertBefore, t);
    }
    r->u.reg.sym->def = mv;
    n = TupMakeInstr(0xdd, ty, TupInsertBefore, t);
    TupAppendSrc(n, TupMakeIndir(OPBASED, ty, 0, 0, DST(mv), 0, spas, 0xff));
    if (Globopt_flag != 0 && FWvmSafe == 0)
        TupAppendDst(n, TupMakeSymSet(dpas));
    MscUnlinkAndFreeArgs(t);
    return t;
}

// 0x10c1ef80 regs: t. wrmsr: ecx = msr, edx:eax = the 64-bit value split with LoI64HiWord
TUPLE* __fastcall CgiExpandWriteMsr(TUPLE* t)
{
    TUPLE* d0 = LDEF(SRC(t));
    TUPLE* d1 = LDEF(NEXT(SRC(t)));
    TY ty = TYP(d0);
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* msr;
    TUPLE* lo;
    TUPLE* n;

    msr = TupMakeUnary(OPASSIGN, ty, NewRegLeaf(ty, s, s), SRC(d0), TupInsertBefore, t);
    DST(msr)->u.reg.sym->def = msr;
    DST(msr)->u.reg.reg = &RegSym[2];                 // ecx
    ty = TYP(d1);
    s = SymMakeTmpReg(ty);
    lo = TupMakeUnary(OPASSIGN, ty, NewRegLeaf(ty, s, s), SRC(d1), TupInsertBefore, t);
    DST(lo)->u.reg.sym->def = lo;
    n = TupMakeMultiSrc(0x100, TYP(msr), 0, DST(msr), DST(lo), 0, 0, TupInsertBefore, t);
    LoLowerTuple(msr);
    LoLowerTuple(lo);
    TupAppendSrc(n, DST(lo));
    TupAppendSrc(n, LoI64HiWord(n, NEXT(SRC(n)), 0, 0));
    TupRemoveSrc(n, NEXT(SRC(n)));
    NEXT(SRC(n))->u.reg.reg = &RegSym[1];             // eax
    NEXT(NEXT(SRC(n)))->u.reg.reg = &RegSym[3];       // edx
    DST(LDEF(NEXT(SRC(n))))->u.reg.reg = &RegSym[1];
    DST(LDEF(NEXT(NEXT(SRC(n)))))->u.reg.reg = &RegSym[3];
    if (Globopt_flag != 0 && FWvmSafe == 0)
        TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
    MscUnlinkAndFreeArgs(t);
    OPC(t) = OPILLEGAL;
    return t;
}

// 0x10c1f130 regs: t. rdtsc / rdmsr / rdpmc style register reads: result in edx:eax (or eax): reuse an identical
// earlier read when the leaf compares equal (SduRemoveNoEffect + TupCmpLeafs), else emit the instruction
TUPLE* __fastcall CgiExpandRdReg(TUPLE* t)
{
    unsigned opc;
    TUPLE *cx, *mv, *n, *d, *lo, *hi, *rlo, *rhi;
    SYM *s, *slo, *shi;

    if (DST(t) == 0) {
        TUPLE* a = SRC(t);
        if (a != 0 && KIND(a) != TK_SYMSET) {
            TUPLE* def = LDEF(a);
            TUPLE* c = TupCopy(SRC(def));
            if (Globopt_flag != 0 && FWvmSafe == 0 && SduCheckSafeToRemove(def, DST(def)) == 0) {
                OPC(def) = OPASSIGN;
                SduRemoveNoEffect(def, 0);
            } else
                def = SduRemoveNoEffect(def, 0);
            if (OPC(def) == OPASSIGN && TupCmpLeafs(SRC(def), c) == 0)
                LoLowerTuple(def);
            TupFree(c);
        }
        return t;
    }
    if (Globopt_flag != 0 && FWvmSafe == 0)
        MscGetSrcPasIndex(t);
    switch (INTR(t)->intrin) {
    case 0x33d:
        opc = 0xff;
        cx = TupMakeTmpReg(0x2004);
        cx->u.reg.reg = &RegSym[2];
        mv = TupMakeUnary(OPASSIGN, 0x2004, cx, LVAL(SRC(t)), TupInsertBefore, t);
        LoLowerTuple(mv);
        SetSymDef(cx->u.reg.sym, mv);
        break;
    case 0x33f:
        opc = 0x101;
        cx = 0;
        break;
    default:
        opc = 0x102;
        cx = TupMakeTmpReg(0x2004);
        cx->u.reg.reg = &RegSym[2];
        mv = TupMakeUnary(OPASSIGN, 0x2004, cx, LVAL(SRC(t)), TupInsertBefore, t);
        LoLowerTuple(mv);
        SetSymDef(cx->u.reg.sym, mv);
        break;
    }
    s = SymMakeTmpReg(0x2004);
    rhi = NewRegLeaf(0x2004, s, s);
    s = SymMakeTmpReg(0x2004);
    rlo = NewRegLeaf(0x2004, s, s);
    rhi->u.reg.reg = &RegSym[3];
    rlo->u.reg.reg = &RegSym[1];
    n = TupMakeInstrNoSrc(opc, 0x2004, rhi, TupInsertBefore, t);
    TupAppendDst(n, rlo);
    SetSymDef(rhi->u.reg.sym, n);
    SetSymDef(rlo->u.reg.sym, n);
    if (cx != 0)
        TupAppendSrc(n, cx);
    d = DST(t);
    s = d->u.reg.sym;
    slo = SymMakeEquiv(s, 0x2004, 4, 0);
    shi = SymMakeEquiv(s, 0x2004, 4, 4);
    if (((1 << KIND(d)) & 6) != 0 && LDEF(d) != 0) {
        lo = TupMakeReg(OPREG, 0x2004, slo, slo);
        hi = TupMakeReg(OPREG, 0x2004, shi, shi);
    } else {
        lo = TupMakeSym(SymExtractOpcode[s->kind], 0x2004, slo);
        hi = TupMakeSym(SymExtractOpcode[s->kind], 0x2004, shi);
    }
    mv = TupMakeUnary(LoMoveOpcode(0x2004), 0x2004, lo, rlo, TupInsertBefore, t);
    SetSymDef(lo->u.reg.sym, mv);
    mv = TupMakeUnary(LoMoveOpcode(0x2004), 0x2004, hi, rhi, TupInsertBefore, t);
    SetSymDef(hi->u.reg.sym, mv);
    MscUnlinkAndFreeArgs(t);
    return t;
}

// 0x10c1f4f0 regs: t param_3, type param_4. movs[b/w/d]: esi/edi/ecx pinned from the three args, `rep movs` (opcode 0x1bf)
TUPLE* __fastcall CgiMovs(TUPLE* t, unsigned short ty)
{
    TUPLE* l = SRC(t);
    TUPLE* dstV = LVAL(l);
    TUPLE* srcV = LVAL(NEXT(l));
    TUPLE* cntV = LVAL(NEXT(NEXT(l)));
    TUPLE* n;
    SYM* s;
    TUPLE* r1;
    TUPLE* r2;
    TUPLE* r3;
    TY vt;
    unsigned op;

    vt = TYP(dstV);
    op = LoMoveOpcode(vt);
    s = SymMakeTmpReg(vt);
    r1 = TupMakeUnary(op, vt, NewRegLeaf(vt, s, s), dstV, TupInsertBefore, t);
    DST(r1)->u.reg.sym->def = r1;
    r1 = DST(r1);
    r1->u.reg.reg = &RegSym[8];                  // edi
    vt = TYP(srcV);
    op = LoMoveOpcode(vt);
    s = SymMakeTmpReg(vt);
    r2 = TupMakeUnary(op, vt, NewRegLeaf(vt, s, s), srcV, TupInsertBefore, t);
    DST(r2)->u.reg.sym->def = r2;
    r2 = DST(r2);
    r2->u.reg.reg = &RegSym[7];                  // esi
    vt = TYP(cntV);
    op = LoMoveOpcode(vt);
    s = SymMakeTmpReg(vt);
    r3 = TupMakeUnary(op, vt, NewRegLeaf(vt, s, s), cntV, TupInsertBefore, t);
    DST(r3)->u.reg.sym->def = r3;
    r3 = DST(r3);
    r3->u.reg.reg = &RegSym[2];                  // ecx
    n = TupMakeMultiSrc(0x1bf, ty, 0, r1, r2, r3, 0, TupInsertBefore, t);
    TupAppendDst(n, NewRegLeaf(0x2004, &RegSym[2], &RegSym[2]));
    TupAppendDst(n, NewRegLeaf(0x2004, &RegSym[8], &RegSym[8]));
    TupAppendDst(n, NewRegLeaf(0x2004, &RegSym[7], &RegSym[7]));
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
        TupAppendSrc(n, TupMakeSymSet(MscGetSrcPasIndex(t)));
    }
    MscUnlinkAndFreeArgs(t);
    return t;
}

// 0x10c1f730 regs: t param_3, type param_4. stos[b/w/d]: eax = value, edi = dest, ecx = count; `rep stos` (opcode 0x1c2)
TUPLE* __fastcall CgiStos(TUPLE* t, unsigned short ty)
{
    TUPLE* l = SRC(t);
    TUPLE* dstV = LVAL(l);
    TUPLE* valV = LVAL(NEXT(l));
    TUPLE* cntV = LVAL(NEXT(NEXT(l)));
    TUPLE* n;
    TUPLE* r1;
    TUPLE* r2;
    TUPLE* r3;
    SYM* s;
    TY vt;
    unsigned op;

    vt = TYP(dstV);
    op = LoMoveOpcode(vt);
    s = SymMakeTmpReg(vt);
    r1 = TupMakeUnary(op, vt, NewRegLeaf(vt, s, s), dstV, TupInsertBefore, t);
    DST(r1)->u.reg.sym->def = r1;
    r1 = DST(r1);
    r1->u.reg.reg = &RegSym[8];                  // edi
    vt = TYP(valV);
    op = LoMoveOpcode(vt);
    s = SymMakeTmpReg(vt);
    r2 = TupMakeUnary(op, vt, NewRegLeaf(vt, s, s), valV, TupInsertBefore, t);
    DST(r2)->u.reg.sym->def = r2;
    r2 = DST(r2);
    // the part of eax that has the value's size
    for (s = RegSym[1].base; s->size != (TYP(valV) & 0xfff) * 8 || s->offset != 0; s = s->equivNext)
        ;
    r2->u.reg.reg = s;
    vt = TYP(cntV);
    op = LoMoveOpcode(vt);
    s = SymMakeTmpReg(vt);
    r3 = TupMakeUnary(op, vt, NewRegLeaf(vt, s, s), cntV, TupInsertBefore, t);
    DST(r3)->u.reg.sym->def = r3;
    r3 = DST(r3);
    r3->u.reg.reg = &RegSym[2];                  // ecx
    n = TupMakeMultiSrc(0x1c2, ty, 0, r1, r2, r3, 0, TupInsertBefore, t);
    TupAppendDst(n, NewRegLeaf(0x2004, &RegSym[2], &RegSym[2]));
    TupAppendDst(n, NewRegLeaf(0x2004, &RegSym[8], &RegSym[8]));
    if (Globopt_flag != 0 && FWvmSafe == 0)
        TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
    MscUnlinkAndFreeArgs(t);
    return t;
}

// 0x10c1f950 regs: t edi, reg eax. mov dst, crN (register `reg` = RegSym index of the control register)
void __fastcall CgiReadCR(TUPLE* t, unsigned long reg)
{
    TUPLE* n;
    TUPLE* r;

    if (DST(t) != 0) {
        r = TupAlloc(TK_REG);
        TYP(r) = 0x2004;
        r->u.reg.sym = &RegSym[reg];
        r->u.reg.reg = &RegSym[reg];
        n = TupMakeUnary(0xd0, 0x2004, DST(t), r, TupInsertBefore, t);
        if (((1u << KIND(DST(t))) & 6) && DST(t)->u.reg.sym->def != 0)
            DST(t)->u.reg.sym->def = n;
        if (Globopt_flag != 0 && FWvmSafe == 0)
            TupAppendSrc(n, TupMakeSymSet(MscGetSrcPasIndex(t)));
        MscUnlinkAndFreeArgs(t);
    }
}

// 0x10c1f9f0 regs: t (stack), reg stack. mov crN, src
void __fastcall CgiWriteCR(TUPLE* t, unsigned long reg)
{
    TUPLE* src = LVAL(SRC(t));
    SYM* s = SymAlloc(SK_TMP);
    TUPLE* tmp;
    TUPLE* r;
    TUPLE* n;
    int a;
    unsigned c;

    s->ty = 0x2004;
    s->size = 4;
    s->kind = SK_TMP;
    s->base = s;
    a = 0;
    c = 3;
    while (c != 0) { a++; c >>= 1; }
    s->alignCode = (u8)(a + 1);
    tmp = TupAlloc(TK_REG);
    TYP(tmp) = 0x2004;
    tmp->u.reg.sym = s;
    tmp->u.reg.reg = s;
    n = TupMakeUnary(OP_MOV, 0x2004, tmp, src, TupInsertBefore, t);
    s->def = n;
    r = TupAlloc(TK_REG);
    TYP(r) = 0x2004;
    r->u.reg.sym = &RegSym[reg];
    r->u.reg.reg = &RegSym[reg];
    n = TupMakeUnary(0xd0, 0x2004, r, DST(n), TupInsertBefore, t);
    if (Globopt_flag != 0 && FWvmSafe == 0)
        TupAppendDst(n, TupMakeSymSet(MscGetDstPasIndex(t)));
    MscUnlinkAndFreeArgs(t);
}

// 0x10c1fb00 regs: t edi. __readeflags: pushfd; pop dst (opcodes 0x2d/0x0d through TupMakeBinary + TupMakeUnary)
void __fastcall CgiReadEflags(TUPLE* t)
{
    TUPLE* flags;
    TUPLE* esp1;
    TUPLE* esp2;
    TUPLE* push;
    TUPLE* esp3;
    TUPLE* pop;

    if (DST(t) != 0) {
        flags = TupAlloc(TK_REG);
        OPC(flags) = OPREG;
        TYP(flags) = 0x9000;
        flags->u.reg.sym = (SYM*)&FlagsSym;
        flags->u.reg.reg = (SYM*)&FlagsSym;
        esp1 = TupAlloc(TK_REG);
        OPC(esp1) = OPREG;
        TYP(esp1) = 0x2004;
        esp1->u.reg.sym = &RegSym[5];
        esp1->u.reg.reg = &RegSym[5];
        esp2 = TupAlloc(TK_REG);
        OPC(esp2) = OPREG;
        TYP(esp2) = 0x2004;
        esp2->u.reg.sym = &RegSym[5];
        esp2->u.reg.reg = &RegSym[5];
        push = TupMakeBinary(0xad, 0x2004, esp2, esp1, flags, TupInsertBefore, t);
        esp3 = TupAlloc(TK_REG);
        OPC(esp3) = OPREG;
        TYP(esp3) = 0x2004;
        esp3->u.reg.sym = &RegSym[5];
        esp3->u.reg.reg = &RegSym[5];
        pop = TupMakeUnary(OP_POP, 0x2004, DST(t), esp3, TupInsertBefore, t);
        TupAppendDst(pop, NewRegLeaf(0x2004, &RegSym[5], &RegSym[5]));
        if (((1u << KIND(DST(t))) & 6) != 0 && DST(t)->u.reg.sym->def != 0)
            DST(t)->u.reg.sym->def = pop;
        if (Globopt_flag != 0 && FWvmSafe == 0)
            TupAppendSrc(pop, TupMakeSymSet(MscGetSrcPasIndex(t)));
        MscUnlinkAndFreeArgs(t);
    }
}

// 0x10c1fc30 regs: t. __writeeflags: push src; popfd
void __fastcall CgiWriteEflags(TUPLE* t)
{
    TUPLE* src = LVAL(SRC(t));
    SYM* s = SymAlloc(SK_TMP);
    TUPLE* tmp;
    TUPLE* n;
    TUPLE* esp1;
    TUPLE* esp2;
    TUPLE* esp3;
    TUPLE* esp4;
    TUPLE* popfd;
    int a;
    unsigned c;

    s->ty = 0x2004;
    s->size = 4;
    s->kind = SK_TMP;
    s->base = s;
    a = 0;
    c = 3;
    while (c != 0) { a++; c >>= 1; }
    s->alignCode = (u8)(a + 1);

    tmp = TupAlloc(TK_REG);
    OPC(tmp) = OPREG;
    TYP(tmp) = 0x2004;
    tmp->u.reg.sym = s;
    tmp->u.reg.reg = s;
    n = TupMakeUnary(OP_PUSH, 0x2004, tmp, src, TupInsertBefore, t);
    s->def = n;

    esp1 = TupAlloc(TK_REG);
    OPC(esp1) = OPREG; TYP(esp1) = 0x2004;
    esp1->u.reg.sym = &RegSym[5]; esp1->u.reg.reg = &RegSym[5];
    esp2 = TupAlloc(TK_REG);
    OPC(esp2) = OPREG; TYP(esp2) = 0x2004;
    esp2->u.reg.sym = &RegSym[5]; esp2->u.reg.reg = &RegSym[5];
    n = TupMakeBinary(OP_PUSH, 0x2004, esp2, esp1, DST(n), TupInsertBefore, t);

    esp3 = TupAlloc(TK_REG);
    OPC(esp3) = OPREG; TYP(esp3) = 0x2004;
    esp3->u.reg.sym = &RegSym[5]; esp3->u.reg.reg = &RegSym[5];
    esp4 = TupAlloc(TK_REG);
    OPC(esp4) = OPREG; TYP(esp4) = 0x2004;
    esp4->u.reg.sym = &RegSym[5]; esp4->u.reg.reg = &RegSym[5];
    popfd = TupMakeUnary(0xab, 0x2004, esp4, esp3, TupInsertBefore, t);
    {
        TUPLE* fl = TupAlloc(TK_REG);
        OPC(fl) = OPREG; TYP(fl) = 0x9000;
        fl->u.reg.sym = (SYM*)&FlagsSym; fl->u.reg.reg = (SYM*)&FlagsSym;
        TupAppendDst(popfd, fl);
    }
    if (Globopt_flag != 0 && FWvmSafe == 0)
        TupAppendDst(popfd, TupMakeSymSet(MscGetDstPasIndex(t)));
    MscUnlinkAndFreeArgs(t);
}

// 0x10c1fdc0 regs: t eax. __readdr(n): n must be a constant 0..7 (error 0x349 otherwise); then the same as mov dst, drN
void __fastcall CgiReadDR(TUPLE* t)
{
    TUPLE* d = LDEF(SRC(t));
    TUPLE* v = SRC(d);
    unsigned dr = 0x3c;                 // stays dr0 after the error, as in the original

    if (KIND(v) == TK_ICONST && v->u.icon.value >= 0 && v->u.icon.value < 8)
        dr = (unsigned)v->u.icon.value + 0x3c;
    else
        error(0x349);
    SduRemoveTree(d);
    TupRemoveSrc(t, SRC(t));
    CgiReadCR(t, dr);
}

// 0x10c1fe30 regs: t eax. __writedr(n, v)
void __fastcall CgiWriteDR(TUPLE* t)
{
    TUPLE* d = LDEF(SRC(t));
    TUPLE* v = SRC(d);
    unsigned dr = 0x3c;                 // stays dr0 after the error, as in the original

    if (KIND(v) == TK_ICONST && v->u.icon.value >= 0 && v->u.icon.value < 8)
        dr = (unsigned)v->u.icon.value + 0x3c;
    else
        error(0x349);
    SduRemoveTree(d);
    TupRemoveSrc(t, SRC(t));
    CgiWriteCR(t, dr);
}

// 0x10c1fea0 regs: t. __cpuid(int info[4], int fn): `cpuid` with eax = fn, results in eax/ebx/ecx/edx stored through the info
// array (four stores at +0/4/8/12 of the pointer argument) [skeleton: the four-register result copy is repeated]
void __fastcall CgiCpuid(TUPLE* t)
{
    TUPLE* arr = LVAL(SRC(t));
    TUPLE* fn = LVAL(NEXT(SRC(t)));
    TUPLE* n;
    TUPLE* mv;
    int i;
    unsigned dpas = (Globopt_flag != 0 && FWvmSafe == 0) ? MscGetDstPasIndex(t) : 0;
    static SYM* const regs[4] = { &RegSym[1], &RegSym[4], &RegSym[3], &RegSym[2] };   // eax, ebx, ecx, edx

    LoMOVorLEAHelper(fn, 0);
    n = TupMakeUnary(OP_MOV, 0x1004, NewRegLeaf(0x1004, &RegSym[1], &RegSym[1]), fn, TupInsertBefore, t);
    n = TupMakeInstrNoSrc(0xc4, 0x8000, 0, TupInsertBefore, t);                // cpuid
    for (i = 0; i < 4; i++) {
        TupAppendDst(n, NewRegLeaf(0x1004, regs[i], regs[i]));
    }
    for (i = 0; i < 4; i++) {
        TUPLE* ind = TupMakeIndir(OPBASED, 0x1004, 0, 4 * i, TupCopy(arr), 0, dpas, 0xff);
        mv = TupMakeUnary(LoMoveOpcode(0x1004), 0x1004, ind, NewRegLeaf(0x1004, regs[i], regs[i]), TupInsertBefore, t);
        (void)mv;
    }
    MscUnlinkAndFreeArgs(t);
}

// 0x10c20420 (CgiExpandRdReg's neighbors) CgiLidtSidt's sibling: placeholder-free; see CgiExpandRdReg

// 0x10c204e0 regs: t edi. _AddressOfReturnAddress-class: __$Eflags user variable created lazily (flag 0x20 of Function->flags2)
// and mov'd into the result [Eflags created with newnametab and an OPSIDEEFFECT tuple pinning it to its phys reg]
void __fastcall CgiCallersEflags(TUPLE* t)
{
    if (DST(t) != 0 && KIND(DST(t)) != TK_SYMSET) {
        SYM* v;
        TUPLE* n;
        TUPLE* r;
        unsigned short ty;

        if ((Function->flags2 & 0x20) == 0) {
            ty = TYP(t);
            Eflags = newnametab(Symtab0, iltype(ty), ty & 0xfff, 3, 0, 1, 0, 0);
            Eflags->name = "__$Eflags";
            v = SymMakeUserVar(Eflags);
            Eflags->offset = 4;
            v->fl6 |= 4;
            v->fl5 |= 0x22;
            Function->flags2 |= 0x20;
            r = TupAlloc(TK_EHINSTR);
            r->u.h.iflags |= 1;
            r->u.ins.line = LineOffset;
            OPC(r) = OPSIDEEFFECT;
            TYP(r) = 0x1004;
            TupAppendDst(r, TupMakePhysReg(4, 0x1004));
            TupInsertBefore(t, r);
        }
        v = SymMakeUserVar(Eflags);
        r = TupAlloc(TK_REG);
        OPC(r) = SymExtractOpcode[v->kind];
        TYP(r) = v->ty;
        r->u.reg.sym = v;
        n = TupMakeUnary(OP_MOV, v->ty, DST(t), r, TupInsertBefore, t);
        if ((((1 << KIND(DST(t))) & 6) != 0) && DST(t)->u.reg.sym->def != 0)
            DST(t)->u.reg.sym->def = n;
    }
    MscUnlinkAndFreeArgs(t);
    OPC(t) = OPILLEGAL;
}

// 0x10c20640 regs: t param_3. __segmentlimit(sel): lsl dst, sel (opcode 0x15) via a tmp; result optionally pinned with a side effect
void __fastcall CgiSegmentLimit(TUPLE* t)
{
    SYM* s;
    TUPLE* res = 0;
    TUPLE* src;
    TUPLE* sd;
    TUPLE* n;
    TUPLE* se;
    TUPLE* arg;
    unsigned long mop;

    if (DST(t) == 0) {
        s = SymMakeTmpReg(TYP(t));
        res = NewRegLeaf(TYP(t), s, s);
        res = TupCopy(res);
    }
    sd = LDEF(SRC(t));
    src = SRC(sd);
    mop = LoMOVorLEAHelper(src, 0);
    s = SymMakeTmpReg(TYP(src));
    arg = NewRegLeaf(TYP(src), s, s);
    n = TupMakeUnary(mop, TYP(src), arg, src, TupInsertBefore, t);
    arg->u.reg.sym->def = n;
    n = TupMakeUnary(0x15, TYP(t), DST(t), DST(n), TupInsertBefore, t);
    if ((((1 << KIND(SRC(n))) & 6) != 0) && SRC(n)->u.reg.sym->def != 0)
        SRC(n)->u.reg.sym->def = n;
    if (DST(t) == 0) {
        res->u.reg.sym->def = n;
        se = TupAlloc(TK_EHINSTR);
        se->u.h.iflags |= 1;
        se->u.ins.line = LineOffset;
        OPC(se) = OPSIDEEFFECT;
        TYP(se) = TYP(t);
        TupInsertAfter(n, se);
        TupAppendSrc(se, res);
    }
    MscUnlinkAndFreeArgs(t);
    OPC(t) = OPILLEGAL;
}

// 0x10c20780 regs: size esi, value param_3..5. Makes an OPFCONST (0x277) leaf holding a float/double constant, formatted
// through __FMputrt from the 8-byte value; type 0x5008 for esi == 8 else 0x5004
TUPLE* __fastcall CgiGetFlConstTup(int size, double d, float f)
{
    REALT r;
    TUPLE* c;

    if (size == 8)
        _FMputrt(&r, 8, d);
    else
        _FMputrt(&r, 4, f);
    c = TupAlloc(TK_FCONST);
    c->u.fcon.value[0] = r.w[0];
    OPC(c) = OPFCONST;
    TYP(c) = (size == 8) * 4 + 0x5004;
    c->u.fcon.value[1] = r.w[1];
    c->u.fcon.value[2] = r.w[2];
    return c;
}

// 0x10c20820 regs: opnd edx. Can the blkmov operand be legalized to an addressable form: an EA/INDIR leaf, or a
// reg leaf on a user (SK 3) sym with no def
int __fastcall CgiCanLegalizeBlkMovOperand(TUPLE* l)
{
    unsigned k = 1u << KIND(l);

    if ((k & 0x60) != 0)
        goto ret1;
    if (KIND(l) != TK_REG)
        goto ret0;
    if ((k & 6) != 0 && l->u.reg.sym->kind == 3 && l->u.reg.sym->def == 0)
        goto ret1;
    if (l->u.reg.sym->base->ssr != 0)
        goto ret1;
ret0:
    return 0;
ret1:
    return 1;
}

// 0x10c20860 regs: t. _addcarry / signed add overflow check intrinsics: add (0x2d) with CC dst, then seto/setc into the
// result (via TupMakeTmpBinary and an equivalent byte sym) [skeleton]
TUPLE* __fastcall CgiOverflowCheck(TUPLE* t)
{
    TY ty = TYP(t);
    TUPLE* d0 = LDEF(SRC(t));
    TUPLE* d1 = LDEF(NEXT(SRC(t)));
    TUPLE* d2 = LDEF(NEXT(NEXT(SRC(t))));            // the operation, as a constant
    TUPLE *r, *zero, *n, *cc, *q, *b, *set, *e, *m, *res;
    SYM* s;
    unsigned op;

    s = SymMakeTmpReg(ty);
    r = NewRegLeaf(ty, s, s);
    zero = TupMakeInstrNoSrc(0x1ce, ty, r, TupInsertBefore, t);
    SetSymDef(r->u.reg.sym, zero);
    n = TupMakeTmpBinary(*(int*)&SRC(d2)->u.icon.value, ty, SRC(d0), SRC(d1), TupInsertBefore, t);
    if ((ty & 0xf000) == 0x2000 && OPC(n) == 0x2a7) {
        OPC(n) = 0x22;                               // unsigned multiply also writes edx
        TupAppendDst(n, NewRegLeaf(ty, &RegSym[3], &RegSym[3]));
    }
    s = SymAlloc(SK_TMP);
    s->ty = 0x9000;
    s->size = 0;
    s->base = s;
    s->alignCode = (u8)(log2_inl(8) + 1);
    cc = NewRegLeaf(0x9000, s, &RegSym[0x75]);
    TupAppendDst(n, cc);
    cc->u.reg.sym->def = n;
    op = 0x1d3 + 2 * (OPC(n) == 0x2a5);
    q = TupChangeLeafType(TupCopy(r), 0x1001);
    s = SymMakeTmpReg(0x1001);
    b = NewRegLeaf(0x1001, s, s);
    set = TupMakeBinary(op, 0x1001, b, cc, q, TupInsertBefore, t);
    b->u.reg.sym->def = set;
    DST(zero)->u.reg.reg = DST(set)->u.reg.sym;
    NEXT(SRC(set))->u.reg.reg = DST(set)->u.reg.sym;
    q = TupChangeLeafType(TupCopy(DST(set)), ty);
    s = SymMakeTmpReg(ty);
    e = NewRegLeaf(ty, s, s);
    m = TupMakeUnary(0x23, ty, e, q, TupInsertBefore, t);
    e->u.reg.sym->def = m;
    res = TupMakeBinary(0x30, ty, DST(t), DST(m), DST(n), TupInsertBefore, t);
    if (((1 << KIND(DST(res))) & 6) != 0 && LDEF(DST(res)) != 0)
        SetSymDef(DST(res)->u.reg.sym, res);
    LoLowerTuple(n);
    MscUnlinkAndFreeArgs(t);
    OPC(t) = OPILLEGAL;
    return res;
}

// 0x10c20b60 regs: t edi. __adjustthis-style: folds the constant offset of the first arg's def into the second and
// rewrites as [base + c] add, then retires `t`
void __fastcall CgiAdjustThis(TUPLE* t)
{
    TUPLE* d = *(TUPLE**)SRC(t);                // the first argument's operand (a constant-offset base)
    TUPLE* c = *(TUPLE**)d;
    TUPLE* cc = *(TUPLE**)c;
    TUPLE* ind;

    d->u.icon.value += cc->u.icon.value;
    ind = TupMakeIndir(OPBASED, 0x1004, 0, 0, (TUPLE*)(unsigned)c->u.icon.value, 0, 0, 0xff);
    TupMakeBinary(OP_ADD, 0x1004, ind, ind, d, TupInsertBefore, t);
    TupMakeBinary(OP_ADD, 0x1004, ind, ind, d, TupInsertBefore, t);
    OPC(t) = OPILLEGAL;
}

// 0x10c20be0 regs: t eax, type param_1, opcode param_2. Memory-barrier-like intrinsic: an instruction with the opcode and
// the full memory set as src and dst (so nothing is moved across it)
void __fastcall CgiSimpleIntrinsicMemoryBarrier(TUPLE* t, unsigned short ty, unsigned long opcode)
{
    TUPLE* n = TupMakeInstr(opcode, ty, TupInsertAfter, t);

    if (Globopt_flag != 0 && FWvmSafe == 0) {
        TupAppendSrc(n, TupMakeSymSet(1));
        TupAppendDst(n, TupMakeSymSet(1));
    }
    MscUnlinkAndFreeArgs(t);
}

// 0x10c20c40 regs: t. lidt/sidt (and lgdt/sgdt): the descriptor-table pointer is taken from a 6-byte sym (aligned 2) via
// an equivalent sym at offset 0 / 2; a [mem] operand carries the limit+base with 0x27c-class indir
void __fastcall CgiLidtSidt(TUPLE* t, unsigned long op, TY ty)
{
    TUPLE* leaf = LVAL(SRC(t));
    TUPLE* def;
    TUPLE* sy;
    TUPLE* ind;
    TUPLE* n;
    SYM* s;

    if (((1u << KIND(leaf)) & 6) != 0) {
        def = LDEF(leaf);
        if (def != 0 && OPC(def) == OP_LEA && KIND(SRC(def)) == TK_DATAADDR) {
            sy = TupMakeSymSimple(SymMakeEquiv(SRC(def)->u.sym.u.sym, ty, 4, 0));
            TupRemove(def);
            goto have_sym;
        }
    }
    s = SymAlloc(SK_TMP);
    s->ty = 0x1004;
    s->size = 4;
    s->kind = SK_TMP;
    s->base = s;
    s->alignCode = (u8)(log2_inl(2 * 4 - 1) + 1);
    {
        TUPLE* r = NewRegLeaf(0x1004, s, s);
        n = TupMakeUnary(OP_MOV, 0x1004, r, leaf, TupInsertBefore, t);
        s->def = n;
        sy = DST(n);
        if (((1u << KIND(sy)) & TK_LEAF_MASK) != 0) {
            if ((sy->u.leaf.lflags & 0x10) != 0)
                sy = TupCopy(sy);
            sy->u.leaf.lflags |= 0x10;
        }
    }
    ind = TupMakeIndir(OPBASED, ty, 0, 0, sy, 0, 1, 0xff);
    sy = ind;
have_sym:
    sy->u.leaf.lflags |= 0x40;
    n = TupMakeInstr(op, ty, TupInsertBefore, t);
    if (op == 0x1b)
        TupAppendSrc(n, sy);
    else
        TupAppendDst(n, sy);
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        TupAppendSrc(n, TupMakeSymSet(1));
        TupAppendDst(n, TupMakeSymSet(1));
    }
    MscUnlinkAndFreeArgs(t);
}

// 0x10c20df0 regs: t eax, opcode param_3. vmcall/vmrun/vmload/vmsave: eax-pinned instruction (cc dst for opcode 0x26c),
// the argument def retargeted to a mov into eax
void __fastcall CgiVmInstr(TUPLE* t, unsigned long opcode)
{
    TUPLE* d = LDEF(SRC(t));
    TUPLE* n;

    n = TupMakeUnaryNoDst(opcode, 0x8000, NewRegLeaf(0x1004, &RegSym[1], &RegSym[1]), TupInsertAfter, t);
    if (opcode == 0x26c)
        TupAppendDst(n, NewRegLeaf(0x9000, (SYM*)&FlagsSym, &FlagsSym));
    TupAppendSrc(n, TupMakeSymSet(1));
    TupAppendDst(n, TupMakeSymSet(1));
    TupReplaceDst(d, DST(d), NewRegLeaf(0x1004, &RegSym[1], &RegSym[1]));
    OPC(d) = OP_MOV;
}

// 0x10c20ec0 regs: t param_3. invlpga: eax = address, ecx = asid
void __fastcall CgiInvlpga(TUPLE* t)
{
    TUPLE* d2 = LDEF(NEXT(SRC(t)));
    TUPLE* d1 = LDEF(SRC(t));
    TUPLE* n;
    TUPLE* cl = NewRegLeaf(0x1004, &RegSym[2], &RegSym[2]);

    n = TupMakeUnaryNoDst(0x26b, 0x8000, NewRegLeaf(0x1004, &RegSym[1], &RegSym[1]), TupInsertAfter, t);
    TupAppendSrc(n, cl);
    TupAppendSrc(n, TupMakeSymSet(1));
    TupAppendDst(n, TupMakeSymSet(1));
    TupReplaceDst(d2, DST(d2), NewRegLeaf(0x1004, &RegSym[1], &RegSym[1]));
    OPC(d2) = OP_MOV;
    TupReplaceDst(d1, DST(d1), NewRegLeaf(0x1004, &RegSym[2], &RegSym[2]));
    OPC(d1) = OP_MOV;
}
