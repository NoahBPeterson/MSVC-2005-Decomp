// c2.dll lower.obj (F:\SP\vctools\compiler\utc\src\x86\lower.c): lowering of the tuple IL to x86 machine instructions.
// First draft written from the Ghidra decompilation; status per function in lower.md. Functions in original address order.
// Many details (hidden register arguments, jump tables, flags) are marked [unverified].

/* the header declares these with other result/parameter types than lower.obj's own definitions: rename them there */
#define LoAttemptToChangeOpcodeFromFMOVToMOV LoAttemptToChangeOpcodeFromFMOVToMOV_hdr
#include "c2.h"
#undef LoAttemptToChangeOpcodeFromFMOVToMOV
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703)
#define ICE_FILE C2_SRCDIR L"x86\\lower.c"     // ICE(line): the original lower.c's line numbers

// accessors for TUPLE (il.h) used throughout: [il.h]
#define T_KIND(t)  ((t)->u.h.kind)
#define T_OP(t)    ((t)->u.h.opcode)
#define T_TY(t)    ((t)->u.h.type)
#define T_SRC(t)   ((t)->u.instr.src)
#define T_DST(t)   ((t)->u.instr.dst)
// a TK_REG/TK_SYM leaf whose symbol is a tmp with a def in the instruction stream [lower.c only]
#define ISTMPDEF_SYM(l) (((1 << T_KIND(l)) & 6) && (l)->u.reg.sym->def != 0)
#define ISTMPDEF(l)     ((T_KIND(l) == TK_REG || T_KIND(l) == TK_SYM) && (l)->u.reg.sym->def != 0)
// copy-like opcodes: mov and its x87/MMX/SSE forms
// a TK_REG leaf of a tmp that has a def
#define ISTMPDEF2(l) (T_KIND(l) == TK_REG && (l)->u.reg.sym->kind == SK_TMP && (l)->u.reg.sym->def != 0)
#define IS_COPY_OP_(op) ((op) == 1 || (op) == 0x11f || (op) == 0x1fd || (op) == 0x17f || (op) == 0x181 || \
                         (op) == 0x125 || (op) == 0x189)
// raw field access for fields il.h does not name yet [il.h]
#define RAW8(p, off)   (*(u8*)((char*)(p) + (off)))
#define RAW32(p, off)  (*(u32*)((char*)(p) + (off)))
#define FUNC_FB0(f)    RAW8(f, 0xb0)       // FUNC +0xb0 low byte
#define FUNC_FB2(f)    RAW8(f, 0xb2)       // FUNC +0xb2
#define FUNC_F2(f)     RAW32(f, 0xb0)      // FUNC +0xb0 flags2 (no named field yet)
#define FUNC_F48(f)    RAW32(f, 0x48)      // FUNC +0x48

#define OP_SAR 0x29
#define OP_SHL 0x2a
#define OP_SHR 0x2b
#define OP_AND 0x2e
#define OP_TEST 0x33

// every function of lower.obj, so that calls in address order see the right types: [lower.h]
int __fastcall LoAttemptToChangeOpcodeFromFMOVToMOV(TUPLE*, int);

static SYM* RegOfSize(SYM* r, unsigned bytes)       // the sub-register of `r` that is `bytes` wide
{
    SYM* e;
    for (e = r->base; bytes * 8 != (unsigned)e->size || e->offset != 0; e = e->equivNext)
        ;
    return e;
}

static int Log2Floor(unsigned v)
{
    int n = 0;
    while ((v >>= 1) != 0)
        n++;
    return n;
}

#define XMMCLS(c) ((c) == 0xd || (c) == 0xe || (c) == 0xf)
#define X87MAPPED (Module->flags44c & MODFLAG_MAPX87)

// operand `l` is an immediate: an integer/string constant or the address of a global/code symbol
#define ISIMM(l)  (T_OP(l) == OPICONST || T_OP(l) == 0x276 || (((1 << T_KIND(l)) & 0x18) && T_OP(l) != OPLOCAL))
#define ISREGL(l) (T_KIND(l) == TK_REG)
#define FA_DST 1
#define FA_SRC0 4
#define FA_SRC1 8
// 10c3e5e0 (main driver of the lowering pass)
void __fastcall Lower(FUNC* f)
{
    TUPLE *t, *next, *end, *l, *src;
    u32 sawX87 = 0, sawAsm = 0;     // local_24, local_1c: later OR-ed into FUNC.flags bit 5 (FUNCF_SSEPEEP)
    u32 u;
    BLOCK* first = (BLOCK*)f->fg->g.first;
    BLOCK* last = (BLOCK*)f->fg->g.last;

    if (Speed == 0 || Globopt_flag == 0 || FWvmSafe != 0 || (LowerIlToXmm = 1, Module->arch != 3))
        LowerIlToXmm = 0;
    memset(Fpstack, 0, sizeof Fpstack);     // [modules.h: SYM* Fpstack[8]; the draft had a scalar]
    LowerCnt[0] = LowerCnt[1] = LowerCnt[2] = LowerCnt[3] = LowerCnt[4] = LowerCnt[5] = LowerCnt[6] = 0;
    lowerGenIntSSE2Scalar = 0;
    FHasAddressTakenLocals = 0;
    Fptop = -1;
    DoubleToIntCount = 0;
    if (FUNC_FB2(f) & 1)
        LoLowerArgplace(f);
    if (f->entry->cg) {
        if (f->entry->cg->flags & 0x200000)
            FUNC_F48(f) = 8;
        else if (f->entry->cg->flags & 0x80000)
            FUNC_F48(f) = 8;
    }
    if (f->entry->cg && (f->entry->cg->flags & 0x100000)) {
        for (t = first->first->u.h.next; t; t = t->u.h.next)
            if (T_KIND(t) == TK_CALL)
                MdmAlignCallParams(t);
    }
    if (LowerIlToXmm)
        LoIdentifyXmmChain(f);
    PromoteAlignChecked = 0;
    if (Module->arch > 2 && Speed != 0 && Globopt_flag != 0 && FWvmSafe == 0) {
        MdmDeterminePromoteAlign(f);
        PromoteAlignChecked = 1;
    }
    if (f->flags & FUNCF_SSEPEEP)
        LoFltUseSdsuCC(f);

    // pass 1: lower every tuple of the function
    end = last->end;
    for (t = first->first->u.h.next; t != end; t = next) {
        next = t->u.h.next;
        if (!(t->u.h.iflags & 1))
            continue;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (Module->flags44c & MODFLAG_MAPX87) {
            if (T_OP(t) == OPARG || T_OP(t) == OPMBARG)
                continue;
            if (T_KIND(t) == TK_CALL)
                sawX87 |= (T_TY(t) & 0xf000) == 0x5000;
            next = LoLowerTuple(t);
        } else if ((T_TY(t) & 0xf000) == 0x5000 || (T_OP(t) != OPARG && T_OP(t) != OPMBARG)) {
            next = LoLowerTuple(t);
        }
    }

    // pass 2: peepholes, constant/address folding, asm side effects
    end = last->end;
    for (t = first->first->u.h.next; t != end; ) {
        next = t->u.h.next;
        if (!(t->u.h.iflags & 1)) {
            t = next;
            continue;
        }
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        LoSDSUPeep(t);
        CCSetUse(t);
        if (T_OP(t) == OPILLEGAL) {
            t->u.ins.prev->u.h.next = t->u.h.next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
            t = next;
            continue;
        }
        src = T_SRC(t);
        if (src) {
            if (T_OP(src) == OPFCONST) {
                SYM* fc = MscFloatConst(src);
                TUPLE* n = TupAlloc(TK_SYM);
                n->u.h.type = T_TY(src);
                n->u.h.opcode = OPGLOBAL;
                n->u.sym.u.sym = fc;
                src = TupReplaceSrc(t, src, n);
                if ((T_TY(src) & 0xf000) == 0xe000)
                    src->u.sym.u.sym = SymMakeEquiv(src->u.sym.u.sym, T_TY(src), T_TY(src) & 0xfff, 0);
                src->u.sym.u.sym->fl5 |= 4;
            } else if (T_OP(src) == OPBASED) {
                src = AdrFoldLea(t, src);
            }
            src = src->u.h.next;        // the second source gets the same treatment
            if (src) {
                if (T_OP(src) == OPFCONST) {
                    SYM* fc = MscFloatConst(src);
                    TUPLE* n = TupAlloc(TK_SYM);
                    n->u.h.type = T_TY(src);
                    n->u.h.opcode = OPGLOBAL;
                    n->u.sym.u.sym = fc;
                    src = TupReplaceSrc(t, src, n);
                    if ((T_TY(src) & 0xf000) == 0xe000)
                        src->u.sym.u.sym = SymMakeEquiv(src->u.sym.u.sym, T_TY(src), T_TY(src) & 0xfff, 0);
                    src->u.sym.u.sym->fl5 |= 4;
                } else if (T_OP(src) == OPBASED) {
                    AdrFoldLea(t, src);
                }
            }
        }
        if (T_DST(t) && T_OP(T_DST(t)) == OPBASED)
            AdrFoldLea(t, T_DST(t));
        if (FHasAddressTakenLocals == 0) {
            for (l = T_SRC(t); l; l = l->u.h.next)
                if ((T_KIND(l) == TK_DATAADDR && T_OP(l) == OPLOCAL) || T_OP(l) == OPLOCALSCALED) {
                    FHasAddressTakenLocals = 1;
                    break;
                }
        }
        u = T_OP(t);
        if (u != 0 && u < 0x273)
            sawX87 |= Opcode_dope[u] & 1;
        if (T_KIND(t) == TK_TUPLIST && T_OP(t) == OPASM) {
            u32 x87 = 0;
            for (l = t->u.tl.list; l; l = l->u.h.next) {
                if (l->u.h.iflags & 1) {
                    x87 |= Opcode_dope[T_OP(l)] & 1;
                    if (x87) break;
                }
            }
            sawAsm |= x87;
            for (l = T_DST(t); l; l = l->u.h.next) {
                if (T_KIND(l) == TK_REGSET) {
                    SBV* rs = (SBV*)l->u.set.value;
                    SBVNODE* h;
                    if (FASMEBXMod && (h = rs->head) != 0 && h->base == 0) {
                        h->bits &= ~(unsigned __int64)0x10;     // ebx is not clobbered
                        if (h->bits == 0)
                            SbvFreeNode(h, rs);
                    }
                    if (x87 && (Module->flags44c & MODFLAG_MAPX87)) {
                        int r;
                        for (r = 0x1f; r < 0x27; r++)           // the eight x87 stack registers
                            if (!TupFindDstRegInterf(t, &RegSym[r]))
                                SbvSetBitInl(r, rs);
                    }
                    break;
                }
            }
        }
        t = next;
    }
    u = (sawX87 << 5) | f->flags;
    FUNC_F2(f) ^= (((u >> 5) ^ FUNC_F2(f)) & 1);
    f->flags = (sawAsm << 5) | u;
}

// 10c3ebb0
TUPLE* __fastcall LoLowerTuple(TUPLE* t)
{
    TUPLE *cur, *ret;
    unsigned mapx87;
    unsigned op;

    if (!(t->u.h.iflags & 1))
        return t->u.h.next;
    mapx87 = (Module->flags44c >> 27) & 1;
    op = T_OP(t);
    if (mapx87 == 0 &&
        ((T_TY(t) & 0xf000) == 0x5000 || (op != 0 && op < 0x273 && (Opcode_dope[op] & 1)) ||
         (T_SRC(t) && (T_TY(T_SRC(t)) & 0xf000) == 0x5000))) {
        LoFixIndirections(t);
        cur = LowerFloat(t);
        ret = cur;
        if (!(((1 << (T_TY(cur) >> 12)) & 0x1e) && (T_OP(cur) == OPASSIGN || T_OP(cur) == OPCMP || T_OP(cur) == OPARG)))
            ret = cur->u.h.next;
    } else {
        if (mapx87 == 0 ||
            ((T_TY(t) & 0xf000) != 0x5000 &&
             (op == 0 || op > 0x272 || !(Opcode_dope[op] & 1)) &&
             (!T_SRC(t) || (T_TY(T_SRC(t)) & 0xf000) != 0x5000))) {
            cur = LoMapToMachine(t);
            LoFixIndirections(cur);
        } else {
            LoFixIndirections(t);
            cur = LoMapToMachine(t);
        }
        if (T_OP(cur) != OPARG || (T_TY(cur) & 0xfff) != 8)
            cur = LoLegalizeTuple(cur);
        ret = cur->u.h.next;
    }
    if (T_OP(cur) == OPILLEGAL) {
        cur->u.ins.prev->u.h.next = cur->u.h.next;
        cur->u.h.next->u.ins.prev = cur->u.ins.prev;
        TupFree(cur);
    }
    return ret;
}

// 10c3ed10: opcode -> machine-opcode table lookup (fatal if absent)
unsigned long __fastcall LoOpLook(const OPVECT* v, unsigned long op)
{
    while (op != (unsigned)v->op) {
        v++;
        if (v->op == OPILLEGAL)
            ICE(0x1ed);
    }
    return v->val;
}

// 10c3ed50: MOV (aligned/unaligned) or LEA for loading `leaf`
__declspec(noinline) unsigned long __fastcall LoMOVorLEAHelper(TUPLE* leaf, unsigned char unaligned)
{
    unsigned char kind = T_KIND(leaf);
    unsigned al;

    if ((kind == TK_DATAADDR && ((leaf->u.sym.u.sym->kind == SK_TMP) || leaf->u.sym.u.sym->kind == SK_AUTO ||
                                 leaf->u.sym.u.sym->kind == SK_PARAM || leaf->u.sym.u.sym->kind == SK_TA)) ||
        (kind == TK_EA && T_OP(leaf) != OPSYMOFF && T_OP(leaf) != OPSYMSEG))
        return OP_LEA;
    if (kind == TK_INDIR)
        al = 1u << leaf->u.mem.align;
    else
        al = T_TY(leaf) & 0xfff;
    if ((T_TY(leaf) & 0xfff) <= al && !unaligned)
        return LoMoveOpcode(T_TY(leaf));
    return LoUnalignedMoveOpcode(T_TY(leaf));
}

// 10c3ede0: move opcode for a type (regs: ty ax)
__declspec(noinline) int __fastcall LoMoveOpcode(TY ty)
{
    int sz = ty;
    switch (ty >> 12) {
    case 0xc:
        sz &= 0xfff;
        return (sz != 4) + 0x1fc;
    case 0xe:
        sz &= 0xfff;
        if (sz != 4)
            return (sz != 8 ? -0xa : 0) + 0x189;
        return 0x125;
    case 0xf:
        sz &= 0xfff;
        if (sz == 4)
            return 0x1fc;
        return (sz != 8 ? -0x7c : 0) + 0x1fd;
    case 0xd:
        sz &= 0xfff;
        if (sz != 4)
            return (sz != 8 ? -0x6a : 0) + 0x189;
        break;
    case 5:
        return ((Module->flags44c & MODFLAG_MAPX87) ? 0x245 : 0) + 1;
    default:
        return 1;
    }
    return 0x125;
}

// 10c3eec0: move opcode for a possibly unaligned memory operand
int __fastcall LoUnalignedMoveOpcode(TY ty)
{
    int sz = ty;
    switch (ty >> 12) {
    case 0xc:
        sz &= 0xfff;
        return (sz != 4) + 0x1fc;
    case 0xe:
        sz &= 0xfff;
        if (sz != 4)
            return (sz != 8) * 2 + 0x189;
        return 0x125;
    case 0xf:
        sz &= 0xfff;
        if (sz == 4)
            return 0x1fc;
        return (sz != 8 ? -0x7b : 0) + 0x1fd;
    case 0xd:
        return 0x126;
    case 5:
        return ((Module->flags44c & MODFLAG_MAPX87) ? 0x245 : 0) + 1;
    default:
        return 1;
    }
    return 0x125;
}

// 10c3ef90: load `src` of instruction `t` into a new temp (opcode: mov or a convert)
__declspec(noinline) TUPLE* __fastcall LoLdsrcTmpreg(unsigned long opcode, TUPLE* t, TUPLE* src, SYM* sym)
{
    TY ty = T_TY(src);
    TUPLE *tmp, *dst;

    switch (opcode) {
    case OP_MOV: {
        unsigned o = T_OP(t);
        opcode = LoMOVorLEAHelper(src, o == 0x182 || o == 0x126 || o == 0x18b);
        if (opcode == OP_LEA && T_OP(t) == OP_LEA)
            T_OP(t) = OP_MOV;
        break;
    }
    case 0xc4:
        ty = 0x1004;
        break;
    }
    if ((((1 << T_KIND(src)) & 0x18) || T_KIND(src) == TK_EA) && (T_TY(src) & 0xfff) < 4) {
        src = TupCopy(src);
        ty = 0x1004;
        T_TY(src) = 0x1004;
    }
    tmp = LoMakeTmp(opcode, ty, src, 0, t);
    if (opcode == 0x7f || opcode == 0x94)
        TupRemoveSrc(tmp, T_SRC(tmp));
    if ((T_TY(tmp) & 0xf000) == 0xc000)
        LoAddMMXSideEffects(tmp);
    dst = T_DST(tmp);
    if (sym->key != 0)
        dst->u.reg.reg = sym;
    if (opcode == OP_MOV && (T_TY(tmp) & 0xfff) > 4) {
        TUPLE* r = TupCopy(dst);
        LoMapI64Early(tmp, 0);
        return r;
    }
    if (T_OP(tmp) != OPILLEGAL) {
        LoFixIndir(tmp, T_DST(tmp), TupReplaceDst);
        LoFixIndir(tmp, T_SRC(tmp), TupReplaceSrc);
        if (T_SRC(tmp))
            LoFixIndir(tmp, T_SRC(tmp)->u.h.next, TupReplaceSrc);
    }
    return dst;
}

// 10c3f100: make `dst = opcode(src1 [, src2])` before `where`, linking tmp registers of address registers
__declspec(noinline) TUPLE* __fastcall LoMakeTmp(unsigned long opcode, unsigned short ty, TUPLE* src1, TUPLE* src2, TUPLE* where)
{
    TUPLE *tmp, *r1 = 0, *r2 = 0;
    SYM* s;

    if (T_KIND(src1) == TK_INDIR &&
        ((src1->u.mem.base == 0 || (r1 = LoFindLinkedAddrReg1(src1->u.mem.base, where, &s)) == 0) &&
         src1->u.mem.index != 0))
        r1 = LoFindLinkedAddrReg1(src1->u.mem.index, where, &s);
    if (src2 && T_KIND(src2) == TK_INDIR &&
        ((src2->u.mem.base == 0 || (r2 = LoFindLinkedAddrReg1(src2->u.mem.base, where, &s)) == 0) &&
         src2->u.mem.index != 0))
        r2 = LoFindLinkedAddrReg1(src2->u.mem.index, where, &s);

    if (opcode == 0x2f || opcode == 0x5c) {
        tmp = TupMakeTmpCompare(OPCMP, ty, src1, src2, TupInsertBefore, where);
        T_OP(tmp) = opcode;
        T_DST(tmp)->u.reg.reg = &RegSym[117];       // 0x10d0cb50: the flags register
    } else if (src2 == 0) {
        tmp = TupMakeTmpUnary(opcode, ty, src1, TupInsertBefore, where);
    } else {
        tmp = TupMakeTmpBinary(opcode, ty, src1, src2, TupInsertBefore, where);
    }
    if (TupReadsVolatile(src1) || (src2 && TupReadsVolatile(src2)))
        TupVolatilize(tmp, 1);
    if (r1) {
        TupAppendDst(tmp, r1);
        r1->u.reg.sym->def = tmp;
    }
    if (r2) {
        TupAppendDst(tmp, r2);
        r2->u.reg.sym->def = tmp;
    }
    return tmp;
}

// 10c3f240: a colored tmp register in an address: find its linked register leaf of `instr`'s dst list
TUPLE* __fastcall LoFindLinkedAddrReg1(TUPLE* leaf, TUPLE* instr, SYM** out)
{
    TUPLE* ret;
    SYM* s;

    if (T_KIND(leaf) != TK_REG)
        return 0;
    s = leaf->u.reg.sym;
    *out = 0;
    ret = 0;
    if (s->kind == SK_TMP && s->def != 0 && MdTmpregIsColored(leaf)) {
        TUPLE* first = T_DST(instr);
        TUPLE* r;
        *out = leaf->u.reg.reg;
        r = TupFindReg(T_DST(instr), *out);
        if (r != 0 && r != first) {
            ret = TupCopy(r);
            TupRemoveDst(instr, r);
        }
    }
    return ret;
}

// 10c3f2a0: an MMX instruction clobbers the x87 stack registers (regs 0x2f..0x36)
void __fastcall LoAddMMXSideEffects(TUPLE* t)
{
    SBV* sv;
    TUPLE* l;
    unsigned r;

    if (T_KIND(t) == TK_CALL)
        return;
    l = T_DST(t);
    if (l == 0)
        return;
    while (T_KIND(l) != TK_REG || (T_TY(l) & 0xf000) != 0xc000) {
        l = l->u.h.next;
        if (l == 0)
            return;
    }
    sv = SbvCreateInl(1);
    for (r = 0x2f; r < 0x37; r++)
        SbvSetBitInl(r, sv);
    l = TupAlloc(TK_REGSET);
    T_OP(l) = OPREGSET;
    l->u.set.value = (u32)sv;
    TupAppendDst(t, l);
}

// 10c3f3d0: legalize one lowered instruction (insert the moves its operand constraints need)
TUPLE* __fastcall LoLegalizeTuple(TUPLE* t)
{
    force_action fa;
    u32 a;
    TUPLE *tmp, *saved, *tail;
    TUPLE* sdst;

    if (!(t->u.h.iflags & 1))
        return t;
    if (T_KIND(t) == TK_TUPLIST && T_OP(t) == OPASM) {
        LoHandleAsm(t);
        return t;
    }
    memset(&fa, 0, sizeof(fa));
    LoLegalTuple(t, &fa);
    a = fa.action;
    if (a != 0) {
        if ((char)a < 0) {                      // bit 7: swap the first two sources
            TUPLE* s0 = T_SRC(t);
            TUPLE* s1 = s0->u.h.next;
            T_SRC(t) = s1;
            s0->u.h.next = s1->u.h.next;
            s1->u.h.next = s0;
        }
        if (a & 1) {
            if (!(a & 2)) {
                LoForceDst(t, &RegSym[fa.reg]);
            } else {
                TUPLE* second = T_DST(t)->u.h.next;
                T_DST(t)->u.h.next = 0;
                LoForceDst(t, &RegSym[fa.reg]);
                tmp = T_DST(t);
                T_DST(t) = second;
                LoForceDst(t, &RegSym[fa.reg]);
                second = T_DST(t);
                T_DST(t) = tmp;
                for (tail = 0; tmp; tmp = tmp->u.h.next)
                    tail = tmp;
                tail->u.h.next = second;
            }
        }
        if (a & 4)
            LoForceSrc(t, T_SRC(t), 0);
        if (a & 8)
            LoForceSrc(t, T_SRC(t)->u.h.next, 0);
        if (a & 0x10)
            LoForceSrc(t, T_SRC(t)->u.h.next->u.h.next, 0);
        if ((a & 0x20) ||
            ((T_OP(t) != 0 && T_OP(t) < 0x273 && (Opcode_dope[T_OP(t)] & 0x40)) && (a & 4)))
            LoLinkRegs(t);
        if (a & 0x40) {
            TUPLE *s0 = T_SRC(t), *s1 = s0->u.h.next, *use;
            TUPLE* br;
            T_SRC(t) = s1;
            s0->u.h.next = s1->u.h.next;
            s1->u.h.next = s0;                  // swap the operands of a compare
            if (T_OP(t) == 0x2f) {
                br = TupFindUseSym(t, T_DST(t)->u.reg.sym, &use);
                CCPChangeCC(br, TupCCReverse[CCPTupCondcode(br)]);
                if (T_OP(br->u.h.next) == 0x1cd) {
                    TUPLE* n = br->u.h.next;
                    if (TupFindSrcRegInterf(n, 0))
                        CCPChangeCC(n, TupCCReverse[CCPTupCondcode(n)]);
                }
            }
        }
    }
    if ((T_TY(t) & 0xf000) == 0xc000 && T_KIND(t) != TK_CALL)
        LoAddMMXSideEffects(t);
    return LoSpecialOpcodes(t);
}

// 10c3f5f0: add the registers a call clobbers (those the callee does not preserve) to a TK_REGSET dst
#define SCRATCH_IF(r) \
    do { if ((used == 0 || SbvTestBitCInl(used, (r))) && TupFindDstRegInterf(call, &RegSym[(r)]) == 0) \
             SbvSetBitInl((r), sv); } while (0)
void __fastcall LoAddCallScratchRegs(TUPLE* call)
{
    SBV* sv = SbvCreateInl(1);
    SBV* used = 0;          // registers the callee is known to use (interprocedural register info)
    TUPLE* target = T_SRC(call);
    SSR_FUNC* fs = 0;
    int known = 1;
    unsigned r, n;
    TUPLE* l;

    if (T_KIND(target) == TK_CODEADDR) {
        fs = (SSR_FUNC*)target->u.sym.u.ssr;
        goto check;
    } else {
        if ((((1 << T_KIND(target)) & 0x1e) != 0) && (fs = (SSR_FUNC*)target->u.sym.u.sym->base->ssr) != 0 &&
            (fs->attr & 0x400)) {
check:
            if (fs && fs->cls == 4 && (fs->attr & 0x4000) && BottomOpt && fs->cg &&
                ((SSR_FUNC*)fs->cg->entry == fs || (PogoMasterFlag == 1 && RAW32(fs, 0xac) == (u32)fs->cg->entry)) &&
                fs->cg->wpa[4] != 0) {
                used = (SBV*)fs->cg->wpa[4];
                known = 2;
            }
        } else {
            fs = 0;
        }
    }
    if ((DoCapProbes == 0 && DoFastCapProbes == 0) || T_KIND(T_SRC(call)) != TK_CODEADDR ||
        ((SSR*)T_SRC(call)->u.sym.u.ssr != CapProfilingSsr && T_SRC(call)->u.sym.u.ssr != CapStartProfilingSsr &&
         T_SRC(call)->u.sym.u.ssr != CapEndProfilingSsr)) {
        if (known == 1)
            used = 0;
        else if (known == 0)
            goto done;
        for (r = 1; r < 9; r++)
            if ((RegAttrib[r] & 0xb) == 0)
                SCRATCH_IF(r);
        for (r = 0x4c; r < 0x54; r++)
            SCRATCH_IF(r);
        for (r = 0x54; r < 0x5c; r++)
            SCRATCH_IF(r);
        if (Module->flags44c & MODFLAG_MAPX87) {
            if (fs == 0 || !(fs->flags & 0x10000)) {
                n = (T_KIND(call) == TK_INTRINSIC) ? (LoHelperX87Regs[call->u.intrin.intrin][0] & 7) : 8;
                for (r = 0x1f; r < n + 0x1f && r < 0x27; r++)
                    SCRATCH_IF(r);
            }
            LoInsertIntermediateDstTmp(call);
        }
    }
done:
    if (sv->head == 0) {
        // empty set: free the header
        *(SBV**)sv = rgbvFreeList[sv->kind];
        rgbvFreeList[sv->kind] = sv;
    } else {
        l = TupAlloc(TK_REGSET);
        T_OP(l) = OPREGSET;
        l->u.set.value = (u32)sv;
        TupAppendDst(call, l);
    }
    // 8-bit sub-register dsts: also mark the 1-byte physical register as written
    for (l = T_DST(call); l; l = l->u.h.next) {
        if (T_KIND(l) == TK_REG && l->u.reg.reg->kind == SK_REG && (T_TY(l) & 0xfff) == 1) {
            SYM* rs;
            if (l->u.reg.reg->offset == 0)
                rs = &RegSymByte[l->u.reg.reg->key];            // 0x10d0a0f0 + key*0x60
            else
                rs = &RegSym[l->u.reg.reg->key - 4];
            if (TupFindDstRegInterf(call, rs) == 0) {
                TUPLE* n2 = TupAlloc(TK_REG);
                T_OP(n2) = OPREG;
                T_TY(n2) = 0x1001;
                n2->u.reg.sym = rs;
                n2->u.reg.reg = rs;
                TupAppendDst(call, n2);
            }
        }
    }
}

// 10c3fc10: a call's colored tmp dst in a byte-less register gets an intermediate copy
void __fastcall LoInsertIntermediateDstTmp(TUPLE* call)
{
    TUPLE* d = T_DST(call);
    TUPLE *use, *tmp, *mv, *leaf;
    SYM* s;

    if (d != 0 && T_KIND(d) == TK_REG && d->u.reg.sym->kind == SK_TMP && d->u.reg.sym->def != 0 &&
        d->u.reg.reg->kind == SK_REG && (RegAttrib[d->u.reg.reg->key] & 0x30) != 0) {
        tmp = TupMakeTmpReg(T_TY(d));
        use = TupFindUseSym(call, T_DST(call)->u.reg.sym, &leaf);
        mv = TupMakeUnary(0x246, T_TY(d), tmp, d, TupInsertAfter, call);
        s = T_DST(mv)->u.reg.sym;
        if (s->base->equivNext == 0)
            s->def = mv;
        else
            SymSetSyDef(s, mv);
        TupReplaceSrc(use, leaf, T_DST(mv));
        TupFindUseSym(mv, T_DST(mv)->u.reg.sym, &leaf);
        leaf->u.leaf.lflags2 |= 0x10;
    }
}

// 10c3fcf0: add the scratch registers of a call and the esp source it uses (esp itself comes from the instruction)
__declspec(noinline) void __fastcall LoAddCallSrcDst(TUPLE* call)
{
    TUPLE* l;
    LoAddCallScratchRegs(call);
    l = TupAlloc(TK_REG);
    l->u.reg.sym = &RegSym[5];
    l->u.reg.reg = &RegSym[5];
    T_OP(l) = OPREG;
    T_TY(l) = 0x1004;
    TupAppendSrc(call, l);
}

// 10c3fd20: set up the edx:eax / eax operands of a divide or remainder
void __fastcall LoDivRem(TUPLE* t, SYM* sym, int isConst)
{
    TUPLE *lo, *hi, *cdq, *r;
    TY ty;
    TUPLE* src0;
    SYM* tmp;

    r = TupFindSrcRegInterf(t, &RegSym[1]);
    if (r == 0 || r == T_SRC(t)) {
        src0 = T_SRC(t);
        ty = T_TY(t);
        hi = src0->u.reg.sym->def;
        tmp = SymMakeTmpReg(ty);
        lo = TupAlloc(TK_REG);
        T_OP(lo) = OPREG;
        T_TY(lo) = ty;
        lo->u.reg.sym = tmp;
        lo->u.reg.reg = tmp;
        lo->u.reg.reg = LoDivSrcReg[(T_TY(t) >> 1) & 0x7ff];        // 0x10cdfe64
        if (lo->u.reg.reg != &RegSym[21])
            TupAppendSrc(t, lo);
        if (isConst == 0) {
            cdq = LoMakeCDQ(T_TY(t), hi, lo, &src0);
            TupReplaceSrc(t, T_SRC(t), src0);
        } else {
            cdq = LoLoadConst(lo, hi, 0, 1);
        }
        if (TupFindSrcRegInterf(t, &RegSym[1]) == T_SRC(t)) {
            TUPLE* nx = T_SRC(t)->u.h.next;
            TupAppendSrc(t, T_SRC(t));
            TupFree(T_SRC(t));
            T_SRC(t) = nx;
        }
        if ((T_TY(t) & 0xfff) == 1) {
            SYM* e = SymMakeEquiv(T_DST(t)->u.reg.sym, 0x1002, 2, 0);
            TUPLE* n = TupAlloc(TK_REG);
            T_OP(n) = OPREG;
            T_TY(n) = 0x1002;
            n->u.reg.sym = e;
            n->u.reg.reg = &RegSym[9];
            TupReplaceDst(t, T_DST(t), n);
            if (isConst != 0) {
                // move the constant load to just before t
                TUPLE* prev = cdq->u.ins.prev;
                if (prev) prev->u.h.next = cdq->u.h.next;
                if (cdq->u.h.next) cdq->u.h.next->u.ins.prev = cdq->u.ins.prev;
                cdq->u.ins.prev = 0;
                cdq->u.h.next = 0;
                cdq->u.ins.prev = prev->u.ins.prev;
                prev->u.ins.prev = cdq;
                cdq->u.h.next = prev;
                cdq->u.ins.prev->u.h.next = cdq;
                TupAppendSrc(t, T_DST(cdq));
            }
        } else if (TupFindDstRegInterf(t, sym) == 0) {          // the other half of the result is clobbered
            TupAppendDst(t, TupMakePhysReg(sym->key, T_TY(t)));
        }
    }
}

// 10c3fed0: edx:eax already set up by an earlier lowering of this divide?
__declspec(noinline) int __fastcall LoDivMulAlreadyLowered(TUPLE* t)
{
    TUPLE* r = TupFindSrcRegInterf(t, &RegSym[1]);
    return r != 0 && r != T_SRC(t);
}

// 10c3fef0: make the sign extension (cdq / cwd) feeding a divide
TUPLE* __fastcall LoMakeCDQ(unsigned short ty, TUPLE* where, TUPLE* dst, TUPLE** src)
{
    TUPLE *s = *src, *lo, *cdq, *d;
    unsigned idx = (ty & 0xfff) >> 1;
    unsigned op = LoCdqOpcode[idx];                 // 0x10ce2aa4
    SYM* tmp = SymMakeTmpReg(ty);

    lo = TupAlloc(TK_REG);
    T_OP(lo) = OPREG;
    T_TY(lo) = ty;
    lo->u.reg.sym = tmp;
    lo->u.reg.reg = tmp;
    cdq = TupMakeUnary(op, ty, lo, s, TupInsertAfter, where);
    lo->u.reg.sym->def = cdq;
    if (dst->u.reg.reg != &RegSym[21]) {
        dst->u.reg.reg = LoDivSrcReg[idx];
        TupAppendDst(cdq, dst);
        dst->u.reg.sym->def = cdq;
    } else {
        TY nt = (T_TY(cdq) & 0xf002) | 2;
        d = SzoRetypeLeaf(T_DST(cdq), nt, 0);    // esi = [cdq+0x2c]
        *src = d;
        d->u.reg.sym->def = cdq;
    }
    d = T_DST(cdq);
    *src = d;
    d->u.reg.reg = LoCdqDstReg[T_TY(d) >> 1 & 0x7ff];        // 0x10ce00e4
    return cdq;
}

// 10c3ffe0: if eax is the first source, move it to the end of the source list
void __fastcall LoMovSrc1ToEnd(TUPLE* t)
{
    if (TupFindSrcRegInterf(t, &RegSym[1]) == T_SRC(t)) {
        TUPLE* nx = T_SRC(t)->u.h.next;
        TupAppendSrc(t, T_SRC(t));
        TupFree(T_SRC(t));
        T_SRC(t) = nx;
    }
}

// 10c40010: lower the argument computations of a call/arg tuple
void __fastcall LoLowerArgs(TUPLE* t)
{
    TUPLE* l;
    TUPLE* def;

    l = (T_KIND(t) == TK_CALL) ? T_SRC(t)->u.h.next : T_SRC(t);
    for (; l; l = l->u.h.next) {
        unsigned char k = T_KIND(l);
        if (k != TK_SYMSET && k != TK_REGSET && !(l->u.leaf.lflags & 0x20) &&
            (k != TK_REG || l->u.reg.sym->kind != SK_REG) &&
            (def = l->u.reg.sym->def) != 0 && (T_OP(def) == OPARG || T_OP(def) == OPMBARG) &&
            ((Module->flags44c & MODFLAG_MAPX87) || (T_TY(def) & 0xf000) != 0x5000)) {
            LoLowerTuple(def);
            if ((T_KIND(T_DST(def)) != TK_REG || T_DST(def)->u.reg.reg->kind != SK_REG) &&
                (!(Module->flags44c & MODFLAG_MAPX87) || T_KIND(t) != TK_INTRINSIC || (T_TY(def) & 0xf000) != 0x5000)) {
                TupReplaceDst(def, T_DST(def), TupMakePhysReg(5, 0x1004));
                TupAppendSrc(def, TupMakePhysReg(5, 0x1004));
            }
        }
    }
}

// 10c40130: store register parameters to their homes (and give float/MMX params a second home)
static __forceinline TUPLE* LoTupAllocLocal(int kind)
{
    TUPLE* c;
    if (TupSizeFreeList[0x20]) {
        c = TupSizeFreeList[0x20];
        TupSizeFreeList[0x20] = c->u.h.next;
    } else if (TupSizeFreeList[0x24]) {
        c = TupSizeFreeList[0x24];
        TupSizeFreeList[0x24] = c->u.h.next;
    } else {
        c = (TUPLE*)getmem(0, 0x20);
        goto got;
    }
    { int z = 0; int* q = (int*)c;
      q[0]=z; q[1]=z; q[2]=z; q[3]=z; q[4]=z; q[5]=z; q[6]=z; q[7]=z; }
got:
    T_KIND(c) = kind;
    return c;
}
void __fastcall LoParameters(FUNC* f, TUPLE* entry, int conv)
{
    TUPLE *p, *ins, *mark, *fl;
    SSR_FUNC* dummy;

    if ((f->entry->flags & 0x400) == 0 &&
        ((f->flags & FUNCF_MMXWARN) || (FUNC_F2(f) & 8) || conv == 4 || conv == 0x14)) {
        p = entry;
        do {
            for (p = p->u.h.next; p && T_KIND(p) != TK_PRAGMA; p = p->u.h.next)
                ;
        } while (T_OP(p) != OPPROLOGEND);
        mark = p->u.ins.prev;
        for (fl = (TUPLE*)entry->u.entry.i.x24.formals; fl; fl = fl->u.h.next) {
            SSR* ssr = fl->u.reg.sym->base->ssr;
            if (!(ssr->flags & 0x100))
                continue;
            if (T_KIND(fl) == TK_REG && fl->u.reg.reg->kind == SK_REG) {
                TY ty = T_TY(fl);
                unsigned cls = ty >> 12;
                TUPLE *r, *s, *se;
                SYM* tmp;
                if (cls != 0xd && cls != 0xe && cls != 0xf)
                    ty = fl->u.reg.reg->ty;
                tmp = SymMakeTmpReg(ty);
                r = TupAlloc(TK_REG);
                T_OP(r) = OPREG;
                T_TY(r) = ty;
                r->u.reg.sym = tmp;
                r->u.reg.reg = &RegSym[fl->u.reg.reg->key];
                s = TupAlloc(TK_SYM);
                T_OP(s) = OPLOCAL;
                T_TY(s) = ty;
                s->u.sym.u.sym = fl->u.reg.sym->base;
                ins = TupMakeUnary(LoMoveOpcode(ty), ty, r, s, TupInsertAfter, mark);
                ins->u.ins.line = entry->u.ins.line;
                se = TupAlloc(TK_INSTR);
                se->u.h.iflags |= 1;
                T_OP(se) = OPSIDEEFFECT;
                T_TY(se) = ty;
                se->u.ins.line = LineOffset;
                TupAppendDst(se, TupCopy(T_SRC(ins)));
                se->u.h.next = mark->u.h.next;
                mark->u.h.next = se;
                se->u.ins.prev = mark;
                se->u.h.next->u.ins.prev = se;
                T_SRC(ins)->u.reg.sym->def = se;
                mark = se;
            } else {
                unsigned cls = T_TY(fl) >> 12;
                if (cls == 0xd || cls == 0xe || cls == 0xf || cls == 0xc) {
                    SSR* ns;
                    char* nm;
                    int len;
                    SYM* e;
                    TUPLE *home, *r, *mv;
                    SYM* tmp;
                    TY ty;
                    ns = dupsym(ssr, 0);
                    if (Key == 0)
                        fatal(0x37);
                    ns->key = Key++;
                    putsym(f->symtab, ns);
                    len = (int)strlen(ns->name) + 2;
                    nm = (char*)getmem(0, len);
                    sprintf_s(nm, len, "%s@", ns->name);
                    ns->name = nm;
                    ns->sym = 0;
                    fl->u.reg.sym = SymMakeUserVar(ns);
                    ssr->attr = (ssr->attr & 0xfffe7fff) | 0x4000;
                    for (e = ssr->sym->base; e; e = e->equivNext)
                        e->kind = SK_AUTO;
                    ssr->flags &= ~0x800u;
                    datalloc(ssr);
                    ty = T_TY(fl);
                    home = LoTupAllocLocal(TK_SYM);
                    T_OP(home) = OPLOCAL;
                    T_TY(home) = ty;
                    home->u.sym.u.sym = ssr->sym;
                    tmp = SymMakeTmpReg(ty);
                    r = LoTupAllocLocal(TK_REG);
                    T_OP(r) = OPREG;
                    T_TY(r) = ty;
                    r->u.reg.sym = tmp;
                    r->u.reg.reg = tmp;
                    mv = TupMakeUnary(LoUnalignedMoveOpcode(ty), ty, r, home, TupInsertAfter, mark);
                    r->u.reg.sym->def = mv;
                    mv->u.ins.line = entry->u.ins.line;
                    mv = TupMakeUnary(LoMoveOpcode(ty), ty, T_DST(mv), T_DST(mv), TupInsertAfter, mv);
                    mv->u.ins.line = entry->u.ins.line;
                }
            }
        }
    }
}

// 10c40500: x87 fmov of a plain memory value -> integer mov when nothing needs the x87 stack
int __fastcall LoAttemptToChangeOpcodeFromFMOVToMOV(TUPLE* t, int allowFloat)
{
    TUPLE* d = T_DST(t);
    TUPLE *s0 = T_SRC(t), *use, *r;
    TY ty;

    if (T_KIND(d) != TK_REG && T_KIND(s0) != TK_REG) {
        ty = T_TY(t);
        if (ty == T_TY(d) && ty == T_TY(s0) &&
            ((ty == 0x5004 && allowFloat) || (RAW8(CurFunc, 0x1e) & 1) || (Function->flags & 0x80000000))) {
            if (((1 << T_KIND(d)) & 6) && d->u.reg.sym->kind == SK_TMP && d->u.reg.sym->def == 0) {
                use = TupFindUseSym(t, d->u.reg.sym, &r);
                if (use == 0 || T_OP(use) == OPCONVERT)
                    return T_OP(t) == OP_MOV;
            }
            T_OP(t) = OP_MOV;
            ConvertFltMovToIntMov(t);
            LoFixIndirections(t);
            LoLegalizeTuple(t);
            if (ty == 0x5008)
                LoMapI64(t);
            r = TupFindDstRegInterf(t, &RegSym[0x80]);
            if (r != 0) {
                if (T_KIND(r) == TK_REGSET) {
                    SbvClrBit((SBV*)r->u.set.value, 0x80);
                    return T_OP(t) == OP_MOV;
                }
                TupRemoveDst(t, r);
            }
        }
    }
    return T_OP(t) == OP_MOV;
}

// 10c40630: lower the arguments of call `call`; returns their total size in bytes
int __fastcall LoProcessArgs(TUPLE* call, int* outBytes)
{
    TUPLE *a, *next, *def, *l;
    int total = 0;

    *outBytes = 0;
    for (a = T_SRC(call)->u.h.next; a; a = next) {
        next = a->u.h.next;
        if (T_KIND(a) == TK_SYMSET || T_KIND(a) == TK_REGSET || (a->u.leaf.lflags & 0x20) ||
            (T_KIND(a) == TK_REG && a->u.reg.sym->kind == SK_REG))
            continue;
        def = a->u.reg.sym->def;
        if (Ltcg != 0 && T_OP(def) == OP_SUB && T_SRC(def) && T_KIND(T_SRC(def)) == TK_REG &&
            T_SRC(def)->u.reg.reg == &RegSym[5]) {
            TUPLE* m = T_SRC(def);
            do {
                if (a->u.reg.sym == m->u.reg.sym)
                    break;
                m = m->u.h.next;
            } while (m);
            TupRemoveDst(def, 0);
            TupRemoveSrc(call, a);
        }
        {
            unsigned op = T_OP(def);
            if ((op != 0 && op < 0x273) ||
                ((Module->flags44c & MODFLAG_MAPX87) && (T_TY(a) & 0xf000) == 0x5000 && op == OPSIDEEFFECT))
                continue;
            if (op == OPMBARG &&
                (T_TY(def) == 0x6001 || T_TY(def) == 0x6002 || T_TY(def) == 0x6004 || T_TY(def) == 0x6008) &&
                Wvm_flag == 0) {
                TupChangeMbOpToOp(def, OPARG);
                T_DST(def)->u.h.kind = TK_REG;
                T_OP(T_DST(def)) = OPREG;
                T_DST(def)->u.reg.reg = T_DST(def)->u.reg.sym;
            }
            LoFixIndirections(def);
            op = T_OP(def);
            if (op != OPARG && op != OPMBARG && op != OPPAREN) {
                if (op == OPINLINEARGS /* 0x2cc */) {
                    TUPLE* s = (def->u.intrin.intrin == 0xdf) ? T_SRC(def) : T_SRC(def)->u.h.next;
                    total += ((u32)s->u.icon.value + 3) & ~3u;
                    TupRemove(def);
                } else if ((Module->flags44c & MODFLAG_MAPX87) && op == 0x298 && (T_TY(def) & 0xf000) == 0x5000) {
                    continue;
                }
                TupRemoveSrc(call, a);
                continue;
            }
            if (T_KIND(a) == TK_REG && T_KIND(a->u.reg.reg ? (TUPLE*)0 : (TUPLE*)0) == 0 && 0) {}
            if (T_KIND(a) == TK_REG && a->u.reg.reg->kind == SK_REG) {
                LoLoadRegArg(call, a);
                continue;
            }
            {
                unsigned aty = T_TY(def), asz, sz = T_TY(a) & 0xfff;
                TUPLE* cur = def;
                TUPLE *cnst, *chk, *mem;
                unsigned cls;
                total += (sz + 3) & ~3u;
                asz = aty & 0xfff;
                if (op == OPMBARG) {
                    asz = (asz + 3) & ~3u;
                } else if (asz < 4) {
                    LoLegalizeTuple(def);
                    asz = 4;
                    aty = ((aty & 0xf000) == 0x1000) ? 0x1004 : 0x2004;
                    T_TY(def) = aty;
                    TupChangeLeafType(def, aty);
                }
                if (asz == 8 && ((1 << (aty >> 12)) & 0x1e))
                    cur = LoProcessI64Arg(a, def);
                if (!((1 << (T_TY(def) >> 12)) & 0x1e)) {
                    cnst = TupMakeIntConst(0x1004, asz);
                    chk = LoCheckStack(cur, 0, cnst);
                    if (chk == 0) {
                        TUPLE* sub = TupMakeTmpBinary(OP_SUB, 0x1004, TupMakePhysReg(5, 0x1004), cnst,
                                                      TupInsertBefore, cur);
                        T_DST(sub)->u.reg.reg = &RegSym[5];
                        TupAppendDst(sub, TupMakePhysReg(0x75, 0x1004));
                    }
                    cls = aty >> 12;
                    if (cls != 6 && cls != 7)
                        mem = TupMakeIndir(OPBASED, aty, 0, 0, TupMakePhysReg(5, 0x1004), 0, 0, 0);
                    if (cls == 5) {
                        if ((T_TY(T_SRC(def)) & 0xf000) == 0xe000 || !(Module->flags44c & MODFLAG_MAPX87)) {
                            TupReplaceDst(def, T_DST(def), mem);
                            if ((T_TY(T_SRC(def)) & 0xf000) == 0x5000) {
                                T_OP(def) = 0x63;
                                TupAppendDst(def, TupMakePhysReg(0x2f, 0x9000));
                            } else {
                                TUPLE* d2 = T_DST(def);
                                TY nt = (aty & 0xfff) | 0xe000;
                                T_OP(def) = (asz != 8 ? -0x64 : 0) + 0x189;
                                T_TY(def) = nt;
                                T_TY(d2) = nt;
                                if (T_KIND(T_SRC(def)) != TK_REG) {
                                    TUPLE* tm = TupMakeTmpUnary(T_OP(def), nt, T_SRC(def), TupInsertBefore, def);
                                    TupReplaceSrc(def, T_SRC(def), T_DST(tm));
                                }
                            }
                        } else {
                            TupReplaceDst(def, T_DST(def), mem);
                            T_OP(def) = 0x246;
                            TupAppendDst(def, TupMakePhysReg(0x1f, 0x9000));
                            if (!LoAttemptToChangeOpcodeFromFMOVToMOV(def, 0) &&
                                (T_KIND(T_SRC(def)) != TK_REG || T_SRC(def)->u.reg.reg->kind != SK_REG ||
                                 !(RegAttrib[T_SRC(def)->u.reg.reg->key] & 0x30)))
                                LoForceSrc(def, T_SRC(def), 0);
                        }
                    } else if (cls == 6 || cls == 7) {
                        TUPLE* x = LoMbArg(def, T_DST(def));
                        TupRemove(x);
                        TupRemove(def);
                    } else {
                        unsigned uop = LoUnalignedMoveOpcode(aty);
                        T_OP(def) = LoMoveOpcode(aty);
                        TupMakeUnary(T_OP(def), aty, mem, T_SRC(def), TupInsertBefore, def);
                        if (asz == 8 && ((1 << (T_TY(def) >> 12)) & 0x1e)) {
                            TUPLE* p = def->u.ins.prev;
                            T_OP(p) = uop;
                            mem = TupCopy(mem);
                            mem->u.mem.disp = 4;
                            TupMakeUnary(T_OP(p), T_TY(p), mem, T_SRC(p), TupInsertAfter, p);
                        }
                    }
                } else {
                    if (asz == 8) {
                        TUPLE* p = def->u.ins.prev;
                        TupRemoveDst(p, T_DST(p));
                        T_OP(p) = OP_PUSH;
                        LoSpecialOpcodes(p);
                        LoLegalizeTuple(p);
                    }
                    TupRemoveDst(def, T_DST(def));
                    T_OP(def) = OP_PUSH;
                    LoSpecialOpcodes(def);
                    LoLegalizeTuple(def);
                }
                TupRemoveSrc(call, a);
            }
        }
    }
    return total;
}

// 10c40be0: split a 64-bit argument into its two words (high word pushed first) (regs: arg eax, unused on the stack)
TUPLE* __fastcall LoProcessI64Arg(TUPLE* d, TUPLE* t)
{
    TUPLE* dsts = 0;                    // destinations the high word's instruction also has to define
    TUPLE *lo, *mv, *hi;
    SYM* tmp;
    TY ty;

    T_TY(t) = (T_TY(t) & 0xf004) | 4;
    TupChangeLeafType(d, T_TY(t));
    if (T_KIND(d) == TK_REG)
        d->u.reg.reg = d->u.reg.sym;
    LoAvoidExtraSdsuOp(T_SRC(t), t);
    hi = LoI64HiWord(t, T_SRC(t), &dsts, 0);
    ty = T_TY(t);
    tmp = SymMakeTmpReg(ty);
    lo = TupAlloc(TK_REG);
    T_OP(lo) = OPREG;
    T_TY(lo) = ty;
    lo->u.reg.sym = tmp;
    lo->u.reg.reg = tmp;
    mv = TupMakeUnary(OPARG, ty, lo, hi, TupInsertBefore, t);
    lo->u.reg.sym->def = mv;
    if (dsts) {
        TupAppendDst(mv, dsts);
        dsts->u.reg.sym->def = mv;
        dsts = dsts->u.h.next;
        if (dsts) {
            TupAppendDst(mv, dsts);
            dsts->u.reg.sym->def = mv;
        }
    }
    return mv;
}

// 10c40cc0: lower a call: argument loading, stack adjust, scratch registers, esp use
void __fastcall LoLowerCall(TUPLE* call)
{
    TUPLE *target, *l, *tmp, *last, *r;
    int argBytes, n;
    TY ty;

    target = T_SRC(call);
    if (FWvmManagedNative && Wvm_flag == 0 && T_KIND(target) == TK_CODEADDR &&
        (target->u.sym.u.ssr->flags & 0xc) != 0xc && (target->u.sym.u.ssr->attr & 0x4000))
        WvmLoGetFuncDescrSym(target->u.sym.u.ssr, 0);
    target = T_SRC(call);
    if (T_KIND(target) == TK_DATAADDR) {
        unsigned op = T_OP(call), mop;
        ty = T_TY(target);
        mop = LoMOVorLEAHelper(target, op == 0x182 || op == 0x126 || op == 0x18b);
        if (mop == OP_LEA && op == OP_LEA)
            T_OP(call) = OP_MOV;
        if ((((1 << T_KIND(target)) & 0x18) || T_KIND(target) == TK_EA) && (T_TY(target) & 0xfff) < 4) {
            target = TupCopy(target);
            ty = 0x1004;
            T_TY(target) = 0x1004;
        }
        tmp = LoMakeTmp(mop, ty, target, 0, call);
        if (mop == 0x7f || mop == 0x94)
            TupRemoveSrc(tmp, T_SRC(tmp));
        if ((T_TY(tmp) & 0xf000) == 0xc000)
            LoAddMMXSideEffects(tmp);
        r = T_DST(tmp);
        if (RegSym[0].key != 0)                          // 0x10d09f8c
            r->u.reg.reg = &RegSym[0];
        if (mop == OP_MOV && (T_TY(tmp) & 0xfff) > 4) {
            r = TupCopy(r);
            LoMapI64Early(tmp, 0);
        } else if (T_OP(tmp) != OPILLEGAL) {
            LoFixIndir(tmp, r, TupReplaceDst);
            LoFixIndir(tmp, T_SRC(tmp), TupReplaceSrc);
            if (T_SRC(tmp)->u.h.next)
                LoFixIndir(tmp, T_SRC(tmp)->u.h.next, TupReplaceSrc);
        }
        TupReplaceSrc(call, T_SRC(call), r);
    }
    for (l = T_SRC(call); l; l = l->u.h.next)
        if (T_KIND(l) == TK_REG && l->u.reg.reg == &RegSym[5])
            goto after_args;
    if (RTC_StackVerify != 0 || RTC_GZFlag != 0)
        RtcMDAddCallEspCheck(call);
    argBytes = 0;
    for (l = T_SRC(call)->u.h.next; l; l = l->u.h.next)
        if (T_KIND(l) != TK_SYMSET)
            MdmAlloRegParams(0, (long*)&argBytes, l, call, call->u.call.callflags, 1);
    if (((FUNC_FB0(Function) & 8) || (Function->flags & 0x40000000)) && call->u.call.callflags != '@') {
        argBytes = 0;
        for (l = T_SRC(call)->u.h.next; l; l = l->u.h.next)
            if (T_KIND(l) != TK_SYMSET)
                MdmAlloXMMXRegParams(0, &argBytes, call, l, 0);
    }
    n = LoProcessArgs(call, &argBytes);
    MdAdjustFrame(call, call->u.call.callflags, n, argBytes);
    LoAddCallScratchRegs(call);
    r = TupAlloc(TK_REG);
    T_OP(r) = OPREG;
    T_TY(r) = 0x1004;
    r->u.reg.sym = &RegSym[5];
    r->u.reg.reg = &RegSym[5];
    TupAppendSrc(call, r);
    if ((T_KIND(T_SRC(call)) != TK_CODEADDR || !(T_SRC(call)->u.sym.u.ssr->flags & 0x10000)) && Fptop != -1)
        spill_fp_stack(call, Fptop + 1, 0);
after_args:
    if (T_KIND(T_SRC(call)) == TK_INDIR && Speed != 0) {
        SYM* s;
        TUPLE* cp = TupCopy(T_SRC(call));
        ty = T_TY(T_SRC(call));
        s = SymMakeTmpReg(ty);
        tmp = TupAlloc(TK_REG);
        tmp->u.reg.sym = s;
        tmp->u.reg.reg = s;
        T_OP(tmp) = OPREG;
        T_TY(tmp) = ty;
        r = TupMakeUnary(OP_MOV, ty, tmp, cp, TupInsertBefore, call);        // [unverified] opcode
        tmp->u.reg.sym->def = r;
        TupReplaceSrc(call, T_SRC(call), T_DST(r));
    }
    Function->flags |= 0x800;
}

// 10c41080: the source of a call has a single def: make that def's sources registers, reorder
void __fastcall LoUseSdsuCC(TUPLE* t, TUPLE* call)
{
    TUPLE *def, *l, *next, *prev, *r;
    TUPLE* leaf = t;                    // regs: eax = the register leaf

    leaf->u.reg.reg = &RegSym[117];
    def = leaf->u.reg.sym->def;
    r = TupFindDstSym(def, leaf->u.reg.sym);
    r->u.reg.reg = &RegSym[117];
    prev = call->u.ins.prev;
    while (!(prev->u.h.iflags & 1))
        prev = prev->u.ins.prev;
    if (prev != def && (T_OP(def) != 0x108 || T_OP(prev) != 0x63)) {
        for (l = T_SRC(def); l; l = next) {
            next = l->u.h.next;
            if (T_OP(l) != OPICONST && T_KIND(l) != TK_SYMSET &&
                (T_KIND(l) != TK_REG || l->u.reg.sym->kind != SK_TMP || l->u.reg.sym->def == 0 ||
                 l->u.reg.reg->base != l->u.reg.sym->base || l->u.reg.reg->offset != l->u.reg.sym->offset)) {
                TUPLE* nl = LoLdsrcTmpreg(LoMoveOpcode(T_TY(l)), def, l, &RegSym[0]);
                next = TupReplaceSrc(def, l, nl)->u.h.next;
            }
        }
        // move `def` to just before `call`'s predecessor position
        def->u.ins.prev->u.h.next = def->u.h.next;
        def->u.h.next->u.ins.prev = def->u.ins.prev;
        def->u.h.next = 0;
        def->u.ins.prev = call->u.ins.prev;
        call->u.ins.prev = def;
        def->u.h.next = call;
        def->u.ins.prev->u.h.next = def;
    }
}

// 10c41170: opcode-specific fixups after legalization (divides, shifts, calls, byte regs, ...)
TUPLE* __fastcall LoSpecialOpcodes(TUPLE* t)
{
    unsigned op = T_OP(t);
    TUPLE* l;

    if (op <= 0x1f) {
        if (op == 0x1f) {
            LoDivRem(t, LoDivSrcReg[(T_TY(t) >> 1) & 0x7ff], 1);
            return t;
        }
        switch (op) {
        case 6:
        sw6:
            LoMovSrc1ToEnd(t);
            if ((T_TY(t) & 0xfff) == 1) {
                SYM* e = SymMakeEquiv(T_DST(t)->u.reg.sym, 0x1002, 2, 0);
                TupReplaceDst(t, T_DST(t), TupMakeReg(OPREG, 0x1002, e, &RegSym[9]));
            }
            break;
        case 0xc:
        case 0xd:
            if (TupFindReg(T_SRC(t), &RegSym[5]) == 0)
                TupAppendSrc(t, TupMakePhysReg(5, 0x1004));
            if (TupFindReg(T_DST(t), &RegSym[5]) == 0) {
                l = TupMakePhysReg(5, 0x1004);
                l->u.leaf.lflags |= 0x10;
                l->u.h.next = T_DST(t);
                T_DST(t) = l;
            }
            break;
        case 0xe:
            LoLowerCall(t);
            break;
        case 0xf:
            if (T_KIND(T_SRC(t)->u.h.next) == TK_REG && T_SRC(t)->u.h.next->u.reg.sym->kind == SK_TMP &&
                T_SRC(t)->u.h.next->u.reg.sym->def != 0)
                LoUseSdsuCC(T_SRC(t)->u.h.next, t);
            break;
        }
        return t;
    }
    if (op > OPARG) {
        if (op == 0x2ae) {
            TY ty = T_TY(t);
            if ((ty & 0xf000) != 0x2000) {
                T_OP(t) = 0x20;
                LoDivRem(t, LoCdqDstReg[(ty >> 1) & 0x7ff], 0);
            } else {
                T_OP(t) = 0x1f;
                LoDivRem(t, LoCdqDstReg[(ty >> 1) & 0x7ff], 1);
            }
            return t;
        }
        if (op != OPSWITCH)
            return t;
        if ((T_TY(T_SRC(t)) & 0xfff) < 4) {
            TUPLE *tmp, *mv;
            tmp = TupMakeTmpReg(0x1004);
            mv = TupMakeUnary(0xc2, 0x1004, tmp, T_SRC(t), TupInsertBefore, t);   // movzx/movsx
            TupReplaceSrc(t, T_SRC(t), T_DST(mv));
            T_SRC(t)->u.reg.sym->def = mv;
            T_TY(t) = 0x1004;
        }
        return t;
    }
    if (op == OPARG) {
        TUPLE* d = T_DST(t);
        unsigned cls;
        if (d->u.reg.reg != &RegSym[5])
            return t;
        cls = T_TY(t) >> 12;
        if (cls == 0xd || cls == 0xe || cls == 0xf || cls == 0xc)
            return t;
        T_TY(T_SRC(t)) = (T_TY(T_SRC(t)) & 0xf004) | 4;
        l = T_SRC(t);
        T_TY(t) = (T_TY(t) & 0xf004) | 4;
        if (((1 << T_KIND(l)) & 6) == 0)
            return t;
        if (T_TY(l) == l->u.reg.sym->ty)
            return t;
        l->u.reg.sym = SymMakeEquiv(l->u.reg.sym, T_TY(l), T_TY(l) & 0xfff, 0);
        return t;
    }
    switch (op) {
    case 0x20:
        LoDivRem(t, LoDivSrcReg[(T_TY(t) >> 1) & 0x7ff], 0);
        break;
    case 0x22:
        goto sw6;
    case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b:
        l = T_SRC(t);
        if (T_KIND(l) == TK_REG && (T_TY(l) & 0xfff) != 1) {
            T_TY(l) = 0x1001;
            T_SRC(t)->u.reg.reg = &RegSym[18];     // cl
            T_SRC(t)->u.reg.sym = SymMakeEquiv(T_SRC(t)->u.reg.sym, 0x1001, 1, 0);
        }
        break;
    }
    return t;
}

// 10c41520: force the source `leaf` of `t` to be computed into the register the defining instruction chooses
#pragma inline_depth(0)
TUPLE* __fastcall LoForceSrcAtDef(TUPLE* t, TUPLE* leaf)
{
    TUPLE* def = leaf->u.reg.sym->def;
    TUPLE* dd = T_DST(def);
    SYM* sub;
    TUPLE* s0;
    SYM* r;
    unsigned op;
    TY ty;

    for (sub = leaf->u.reg.reg->base; (T_TY(dd) & 0xfff) * 8 != (unsigned)sub->size || sub->offset != 0; sub = sub->equivNext)
        ;
    if (((dd->u.reg.reg->base == dd->u.reg.sym->base && dd->u.reg.reg->offset == dd->u.reg.sym->offset) ||
         dd->u.reg.reg == sub) &&
        (def->u.h.next == t || ItfUseOrDefInRange(def->u.h.next, t->u.ins.prev, leaf) == 0)) {
        dd->u.reg.reg = sub;
        op = T_OP(def);
        if (op != 0 && op < 0x273 && (Opcode_dope[op] & 0x40))
            LoLinkTmpregs(def, 0);
        return leaf;
    }
    dd->u.reg.reg = dd->u.reg.sym;
    s0 = T_DST(def);
    ty = T_TY(s0);
    op = T_OP(t);
    {
        unsigned mop = LoMOVorLEAHelper(dd->u.reg.sym ? (TUPLE*)dd->u.reg.sym : dd, op == 0x182 || op == 0x126 || op == 0x18b);
        TUPLE *src, *tmp, *nd;
        src = s0;
        if (mop == OP_LEA && op == OP_LEA)
            T_OP(t) = OP_MOV;
        if ((((1 << T_KIND(src)) & 0x18) || T_KIND(src) == TK_EA) && (T_TY(src) & 0xfff) < 4) {
            src = TupCopy(src);
            ty = 0x1004;
            T_TY(src) = 0x1004;
        }
        tmp = LoMakeTmp(mop, ty, src, 0, t);
        if (mop == 0x7f || mop == 0x94)
            TupRemoveSrc(tmp, T_SRC(tmp));
        if ((T_TY(tmp) & 0xf000) == 0xc000)
            LoAddMMXSideEffects(tmp);
        nd = T_DST(tmp);
        if (sub->key != 0)
            nd->u.reg.reg = sub;
        if (mop == OP_MOV && (T_TY(tmp) & 0xfff) > 4) {
            nd = TupCopy(nd);
            LoMapI64Early(tmp, 0);
        } else if (T_OP(tmp) != OPILLEGAL) {
            LoFixIndir(tmp, nd, TupReplaceDst);
            LoFixIndir(tmp, nd, TupReplaceDst);
            if (T_SRC(tmp))
                LoFixIndir(tmp, T_SRC(tmp), TupReplaceSrc);
        }
        TupReplaceSrc(t, leaf, nd);
        return nd;
    }
}
#pragma inline_depth(255)

// 10c41740: load a register argument: force its source into the register, widen small types
TUPLE* __fastcall LoLoadRegArg(TUPLE* call, TUPLE* arg)
{
    TUPLE* def = arg->u.reg.sym->def;
    unsigned sz = T_TY(arg) & 0xfff;
    TUPLE* r;
    unsigned cls;
    TY nt;

    if (sz == 2 && T_KIND(T_SRC(def)) != 0) {
        unsigned k = T_KIND(T_SRC(def));
        int ok;
        if (k < 3)
            ok = SzoLeafChangeable(T_SRC(def), 4);
        else {
            ok = Speed;
            if (k != 7) goto lab;
        }
        if (ok) {
            SzoResizeInstr(def, 4);
            sz = 4;
        }
    }
lab:
    r = LoForceSrcAtDef(call, arg);
    if (sz < 4 && ((1 << T_KIND(T_SRC(def))) & 0x18)) {
        TUPLE *c = TupCopy(T_SRC(def)), *tm;
        SYM *e;
        T_TY(c) = 0x1004;
        tm = TupMakeTmpUnary(LoMOVorLEAHelper(c, 0), 0x1004, c, TupInsertBefore, def);
        e = SymMakeEquiv(T_DST(tm)->u.reg.sym, T_TY(def), sz, 0);
        c = TupMakeReg(OPREG, T_TY(def), e, T_DST(tm)->u.reg.sym);
        TupReplaceSrc(def, T_SRC(def), c);
    }
    T_OP(def) = LoMOVorLEAHelper(T_SRC(def), 0);
    if (T_KIND(call) == TK_CALL && (FUNC_FB2(Function) & 1)) {
        TUPLE* p;
        for (p = def; p != call; p = p->u.h.next) {
            if (T_OP(p) == 0x2c6) {     // 0x2c6 OPEXITGOTO? (SDSU of the call) [unverified name]
                TUPLE *tm, *old;
                TupChangeSDSUtoSDMU(def);
                old = T_DST(def);
                tm = TupMakeTmpReg(T_TY(old));
                tm->u.reg.sym->def = def;
                TupMakeUnary(OP_MOV, T_TY(tm), old, tm, TupInsertAfter, def);
                TupReplaceDst(def, old, tm);
                break;
            }
        }
    }
    cls = T_TY(r) >> 12;
    if (cls == 0xc) {
        LoLegalizeTuple(def);
        return r;
    }
    if (cls == 0xe)
        return r;
    if (cls != 5) {
        if (sz != 8)
            return r;
        {
            TUPLE* hi = LoI64HiWord(call, r, 0, 0);
            TupAppendSrc(call, hi);
            LoForceSrcAtDef(call, hi);
        }
        return r;
    }
    if (T_KIND(r) == TK_REG && r->u.reg.reg->kind == SK_REG && (RegAttrib[r->u.reg.reg->key] & 0x30))
        return r;
    nt = sz | 0xe000;
    T_TY(r) = nt;
    r->u.reg.sym->ty = nt;
    T_TY(def) = nt;
    T_TY(T_DST(def)) = nt;
    {
        TUPLE* s = T_SRC(def);
        if ((T_TY(s) & 0xf000) != 0x5000)
            return r;
        if (((1 << T_KIND(s)) & 6) && s->u.reg.sym->def != 0 &&
            T_OP(s->u.reg.sym->def) == ((Module->flags44c & MODFLAG_MAPX87) ? 0x1e6 : 0) + 0x60) {
            TUPLE* d2 = s->u.reg.sym->def;
            TUPLE* s2 = T_SRC(d2);
            if (T_KIND(s2) != TK_REG && (((T_TY(T_DST(d2)) ^ T_TY(s2)) & 0xfff) == 0)) {
                s = TupReplaceSrc(def, s, s2);
                TupRemove(d2);
            }
        }
        if (T_KIND(s) == TK_REG) {
            TUPLE* tv = TupMakeTmpVar(T_TY(s));
            unsigned cop = ((Module->flags44c & MODFLAG_MAPX87) ? 0x1e3 : 0) + 99;
            TupMakeUnary(cop, T_TY(s), tv, s, TupInsertAfter, s->u.reg.sym->def);    // [unverified] operands
            s = TupReplaceSrc(def, s, tv);
            T_TY(s) = nt;
        } else {
            T_TY(s) = nt;
            if (T_KIND(s) == TK_FCONST || T_KIND(s) != TK_SYM)
                goto done;
        }
        s->u.sym.u.sym = SymMakeEquiv(s->u.sym.u.sym, nt, sz, 0);
    }
done:
    T_OP(def) = (sz != 8 ? -0x64 : 0) + 0x189;
    return r;
}

// 10c41a90: find the instruction at/after `t` that reads tmp register `r`
__declspec(noinline) TUPLE* __fastcall LoFindTmpRegUse(TUPLE* t, TUPLE* r, TUPLE** use)
{
    TUPLE* sym = r->u.reg.sym;
    for (;; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            TUPLE* s = TupFindSrcSym(t, sym);
            if (s != 0) {
                *use = t;
                return s;
            }
        }
    }
}

// 10c41ac0: force the destination of `t` into physical register `reg` (inserting a copy when needed)
void __fastcall LoForceDst(TUPLE* t, SYM* reg)
{
    TUPLE *d = T_DST(t), *nd, *mv, *use, *tmpuse;
    SYM* s;
    TUPLE* useLeaf;                     // the leaf of tmpuse that reads d
    unsigned mop;

    if (T_KIND(d) != TK_REG || d->u.reg.sym->kind != SK_TMP || d->u.reg.sym->def == 0) {
        TY ty = T_TY(d);
        s = SymMakeTmpReg(ty);
        nd = TupAlloc(TK_REG);
        nd->u.reg.sym = s;
        nd->u.reg.reg = s;
        T_OP(nd) = OPREG;
        T_TY(nd) = ty;
        if (!(Module->flags44c & MODFLAG_MAPX87) && (T_TY(t) & 0xf000) == 0x5000) {
            nd->u.reg.reg = &RegSym[0x2f];              // 0x10d0b110
            mop = 99;
        } else {
            mop = LoMoveOpcode(ty);
        }
        mv = TupMakeUnary(mop, ty, d, nd, TupInsertAfter, t);       // [unverified] operand order
        {
            TUPLE* md = T_DST(mv);
            TupReplaceDst(t, T_DST(t), nd);
            if (((1 << T_KIND(md)) & 0x60) && (md = md->u.mem.base) != 0 && T_KIND(md) == TK_REG &&
                md->u.reg.sym->kind == SK_TMP && md->u.reg.sym->def != 0 &&
                md->u.reg.reg->base != md->u.reg.sym->base &&
                (use = TupFindDstRegInterf(t, md->u.reg.reg)) != 0) {
                TupAppendDst(mv, use);
                use->u.reg.sym->def = mv;
                TupRemoveDst(t, use);
            }
        }
        nd->u.reg.sym->def = t;
        d = nd;
    } else {
        d = T_DST(t);
    }
    tmpuse = t->u.h.next;
    while (!(tmpuse->u.h.iflags & 1) || (useLeaf = TupFindSrcSym(tmpuse, d->u.reg.sym)) == 0)
        tmpuse = tmpuse->u.h.next;
    if (reg != &RegSym[0]) {
        if ((T_TY(d) & 0xfff) < 4 && reg->offset == 0) {
            for (reg = RegSym[reg->key].base;
                 (T_TY(d) & 0xfff) * 8 != (unsigned)reg->size || reg->offset != 0; reg = reg->equivNext)
                ;
        }
        if (d->u.reg.reg != reg) {
            TUPLE* x = TupFindDstRegInterf(t, reg);
            if (x && T_KIND(x) == TK_REGSET)
                SbvClrBit((SBV*)x->u.set.value, reg->key);
            d->u.reg.reg = reg;
        }
    }
    if ((Module->flags44c & MODFLAG_MAPX87) || (T_TY(t) & 0xf000) != 0x5000) {
        TUPLE* tm;
        TY ty;
        LoMOVorLEAHelper(d, 0);
        tm = TupMakeTmpUnary(OP_MOV, T_TY(d), d, TupInsertBefore, tmpuse);    // [unverified]
        ty = T_TY(d);
        if ((ty & 0xfff) == 8 &&
            ((Module->flags44c & MODFLAG_MAPX87) == 0 || (ty & 0xf000) != 0x5000) &&
            (ty >> 12) != 0xc && (ty >> 12) != 0xd && (ty >> 12) != 0xe && (ty >> 12) != 0xf) {
            TUPLE* hi = LoI64HiWord(t, d, 0, 0);
            TupAppendDst(t, hi);
            if (T_KIND(d) == TK_REG && d->u.reg.sym->kind == SK_TMP && d->u.reg.sym->def != 0)
                hi->u.reg.sym->def = t;
        }
        if ((T_TY(tm) & 0xfff) == 8) {
            unsigned sz = T_TY(useLeaf) & 0xfff;
            if (sz < 8) {
                TUPLE* hiInstr;
                TUPLE* hiLeaf;
                if (useLeaf->u.reg.reg->size == 8) {
                    TUPLE* ex = TupMakeExcept(OPSIDEEFFECT, T_TY(useLeaf));
                    TupAppendSrc(ex, d);
                    ex->u.h.next = tm->u.h.next;
                    tm->u.h.next = ex;
                    ex->u.ins.prev = tm;
                    ex->u.h.next->u.ins.prev = ex;
                    hiInstr = ex;
                    hiLeaf = T_SRC(ex);
                } else {
                    hiLeaf = LoFindTmpRegUse(tm->u.h.next, d, &hiInstr);
                }
                {
                    TUPLE* cp = TupCopy(tm);
                    SzoReplace(hiInstr, hiLeaf, LoI64HiWord(cp, T_DST(cp), 0, 0), TupReplaceSrc);
                    TupFree(cp);
                }
            }
        }
        SzoReplace(tmpuse, useLeaf, T_DST(tm), TupReplaceSrcMemOpt);
    }
}

// 10c41e10: force source `leaf` of `t` into register `reg` through a new temp
TUPLE* __fastcall LoForceSrc(TUPLE* t, TUPLE* leaf, SYM* reg)
{
    TUPLE* nl;
    TUPLE* l;

    if (reg != &RegSym[0] && (T_TY(leaf) & 0xfff) < 4) {
        for (reg = RegSym[reg->key].base;
             (T_TY(leaf) & 0xfff) * 8 != (unsigned)reg->size || reg->offset != 0; reg = reg->equivNext)
            ;
    }
    nl = LoLdsrcTmpreg(OP_MOV, t, leaf, reg);
    if (T_KIND(leaf) == TK_INDIR) {
        l = leaf->u.mem.base;
        if (l && T_KIND(l) == TK_REG && l->u.reg.sym->kind == SK_TMP && l->u.reg.sym->def != 0 &&
            l->u.reg.reg->kind == SK_TMP) {
            TUPLE* f = RegFindInDstList(t, l);
            if (f) {
                f->u.reg.sym->def = nl->u.reg.sym->def;
                TupAppendDst(nl->u.reg.sym->def, f);
                TupRemoveDst(t, f);
            }
        }
        l = leaf->u.mem.index;
        if (l && T_KIND(l) == TK_REG && l->u.reg.sym->kind == SK_TMP && l->u.reg.sym->def != 0 &&
            l->u.reg.reg->kind == SK_TMP) {
            TUPLE* f = RegFindInDstList(t, l);
            if (f) {
                f->u.reg.sym->def = nl->u.reg.sym->def;
                TupAppendDst(nl->u.reg.sym->def, f);
                TupRemoveDst(t, f);
            }
        }
    }
    SzoReplace(t, leaf, nl, TupReplaceSrcMemOpt);
    return nl;
}

// 10c41f50: a memory operand whose base/index is not a register: load them into temps and rebuild it
void __fastcall LoFixIndir(TUPLE* t, TUPLE* leaf, TUPLE* (__fastcall* repl)(TUPLE*, TUPLE*, TUPLE*))
{
    TUPLE *base, *idx, *nl;
    int fixed = 0;

    if (leaf == 0 || !((1 << T_KIND(leaf)) & 0x60))
        return;
    idx = leaf->u.mem.index;
    base = leaf->u.mem.base;
    if (idx != 0 && T_KIND(idx) != TK_REG) {
        fixed = 1;
        idx = LoLdsrcTmpreg(OP_MOV, t, idx, &RegSym[0]);
    }
    if (base == 0 || T_KIND(base) == TK_REG) {
        if (!fixed)
            return;
    } else {
        base = LoLdsrcTmpreg(OP_MOV, t, base, &RegSym[0]);
    }
    if (T_KIND(leaf) == TK_INDIR)
        nl = TupMakeIndir(T_OP(leaf), T_TY(leaf), leaf->u.mem.sym, leaf->u.mem.disp, base, idx, leaf->u.mem.pas, 0xff);
    else
        nl = TupMakeEa(T_OP(leaf), T_TY(leaf), leaf->u.mem.sym, leaf->u.mem.disp, base, idx);
    nl->u.leaf.lflags ^= (nl->u.leaf.lflags ^ leaf->u.leaf.lflags) & 0xf;      // scale
    nl->u.leaf.lflags2 ^= (leaf->u.leaf.lflags2 ^ nl->u.leaf.lflags2) & 7;     // segment
    nl->u.leaf.lflags ^= (nl->u.leaf.lflags ^ leaf->u.leaf.lflags) & 0x40;     // volatile
    repl(t, leaf, nl);
}

// 10c42040: may `leaf` (operand `which` of `t`) stay a memory/immediate operand of t's opcode?
int __fastcall LoSrcSubsIsLegal(TUPLE* leaf, int which, TUPLE* t)
{
    unsigned op = T_OP(t);
    TUPLE *a, *b;
    unsigned c;

    if (op < 0xd1) {
        if (op == 0xd0)
            return 0;
        switch (op) {
        case 0xe: case 0x1b: case 0x1d: case 0x35: case 0x37: case 0x38: case 0x3b:
            return 0;
        }
    } else if (op < 0x26d) {
        if (op > 0x26a)
            return 0;
        if (op < 0x1a9) {
            if (op == 0x1a8)
                goto l_e0;
            switch (op) {
            case 0xfe: case 0xff: case 0x100: case 0x101: case 0x102:
            case 0x112: case 0x113: case 0x114: case 0x115: case 0x116: case 0x117:
            case 0x169: case 0x16a: case 0x16b: case 0x16c: case 0x16d: case 0x16e: case 0x16f: case 0x170:
            case 0x171: case 0x172: case 0x173: case 0x174: case 0x175: case 0x176: case 0x177: case 0x178:
            case 0x1a7:
                return 0;
            case 0x129:
                if (which != 2)
                    return 1;
                return T_KIND(leaf) == TK_REG;
            case 0x180:
            case 0x18a:
                goto l_180;
            }
        } else {
            switch (op) {
            case 0x1ab: case 0x1bf: case 0x1c0: case 0x1c2: case 0x1c3: case 0x1c4: case 0x1c5: case 0x1e3:
                return 0;
            case 0x1e6: case 0x1e7: case 0x1e8: case 0x1e9: case 0x1ea: case 0x1eb:
                if (which == 2)
                    return 1;
            l_e0:
                if (T_KIND(leaf) != TK_REG && (T_TY(leaf) & 0xf000) != 0x5000)
                    return 0;
                return 1;
            case 0x1fc:
            case 0x1fd:
            l_180:
                if (T_KIND(leaf) != TK_REG)
                    return 0;
                c = T_TY(leaf) >> 12;
                if (c != 0xd && c != 0xe && c != 0xf)
                    return 1;
                c = leaf->u.reg.reg->key;
                if (c < 0x54 || c > 0x73)
                    return 0;
                return 1;
            }
        }
    } else if (op > 0x26d) {
        if (op < 0x271)
            return 0;
        if (op == 0x272)
            return 0;
    }
    if (which == 1) {
        b = leaf;
        a = T_SRC(t)->u.h.next;
    } else {
        b = T_SRC(t);
        a = leaf;
    }
    {
        force_action fa;
        memset(&fa, 0, sizeof(fa));
        LoLegalTupleDstSrcs(t, T_DST(t), b, a, &fa);       // [unverified] argument order / use of the result
        return fa.action == 0;
    }
}

// 10c42300: what must be forced for the operands of `t` (fills `fa`)
void __fastcall LoLegalTuple(TUPLE* t, force_action* fa)
{
    unsigned op = T_OP(t);
    TUPLE* dst = T_DST(t);
    TUPLE* chk = dst;
    TUPLE *s0, *s1, *l;

    if (op != 0 && op < 0x273 && (Opcode_dope[op] & 0x40) && T_KIND(dst) == TK_REG &&
        dst->u.reg.reg->base == &RegSym[117]) {
        chk = TupCopy(T_SRC(t));
        if (T_KIND(T_SRC(t)) != TK_REG) {
            chk->u.h.next = T_DST(t);
            T_DST(t) = chk;
            chk->u.leaf.lflags |= 0x10;
        }
    }
    s0 = T_SRC(t);
    s1 = s0 ? s0->u.h.next : 0;
    LoLegalTupleDstSrcs(t, T_DST(t), s0, s1, fa);
    if (chk != 0) {
        for (l = T_DST(t); l != 0 && chk != l; l = l->u.h.next)
            ;
        if (l == 0)
            TupFree(chk);
    }
}

// 10c423a0: decide which operands of `t` must be forced into registers (fa->action bits: 1 dst, 2 hidden dst, 4 src0, 8 src1,
// 0x10 src2, 0x20 call scratch, 0x40 cmp->branch) and which physical register each needs; then LoOkInstr applies it
void __fastcall LoLegalTupleDstSrcs(TUPLE* t, TUPLE* dst, TUPLE* s0, TUPLE* s1, force_action* fa)
{
    unsigned op = T_OP(t), cls, v, k;
    int reg = 1, c;
    TUPLE *use, *x;
    SBV* sb;

    if (!((1 << T_KIND(t)) & 0x140000)) {
        if (s0 != 0 && ((1 << T_KIND(s0)) & 0x18) && (T_TY(s0) & 0xfff) < 4)
            fa->action |= 4;
        if (s1 != 0 && ((1 << T_KIND(s1)) & 0x18) && (T_TY(s1) & 0xfff) < 4)
            fa->action |= 8;
    }
    if (op <= 0x10c)
        goto L_small;
    if (op > 0x10d) {
        if (op > 0x22b) {
            switch (op) {
            case 0x22c: case 0x22d: case 0x22e: case 0x22f: case 0x230: case 0x231: case 0x264: case 0x265:
                goto L_2;
            case 0x246:
                if (LoAttemptToChangeOpcodeFromFMOVToMOV(t, 0) != 0)
                    return;
                if (T_KIND(dst) == TK_REG)
                    return;
                // fall through
            case 0x2c9:
            L_a3:
                if (T_KIND(s0) == TK_REG)
                    return;
            L_act4:
                fa->action |= 4;
                return;
            case 0x247:
                if ((T_TY(dst) & 0xf000) == 0x5000 && T_KIND(dst) != TK_REG)
                    fa->action |= 1;
                if ((T_TY(s0) & 0xf000) != 0x5000)
                    return;
                if (T_KIND(s0) == TK_REG)
                    return;
                fa->action |= 4;
                return;
            case 0x262: case 0x263:
                goto L_e8;
            case 0x268:
            L_7:
                T_TY(t) = (T_TY(t) & 0xf004) | 4;
                T_TY(T_SRC(t)) = (T_TY(T_SRC(t)) & 0xf004) | 4;
                if (T_KIND(dst) == TK_REG || T_KIND(s0) == TK_REG) {
                    if (T_OP(t) != 0x268)
                        return;
                    fa->action |= 4;
                    return;
                }
                goto L_act4;
            case 0x269:
            L_c:
                T_TY(t) = (T_TY(t) & 0xf008) | 8;
                T_TY(T_SRC(t)) = (T_TY(T_SRC(t)) & 0xf008) | 8;
                if (T_KIND(dst) == TK_REG || T_KIND(s0) == TK_REG) {
                    if (T_OP(t) != 0x269)
                        return;
                    fa->action |= 4;
                    return;
                }
                goto L_act4;
            case 0x274: case 0x29e: case 0x2ce: case 0x2d9: case 0x2db: case 0x2e3: case 0x2f1:
                return;
            case 0x28a:
                if (T_KIND(dst) == TK_REG && dst->u.reg.sym->kind == SK_TMP && dst->u.reg.sym->def != 0 &&
                    dst->u.reg.reg->kind == SK_REG)
                    return;
                goto L_d;
            case 0x298: {
                u32 lo = s0->u.icon.value & 0xffffffff, hi = s0->u.icon.value >> 32;
                u8 dk;
                if (lo == 0x6f6 && hi == 0) {
                    if (T_KIND(s1) != TK_REG)
                        fa->action |= 8;
                    if (T_KIND(dst) == TK_REG)
                        return;
                    fa->action |= 1;
                    return;
                }
                dk = T_KIND(dst);
                if (dk != TK_REG)
                    fa->action |= 1;
                if (((1 << dk) & 6) && T_TY(dst) != 0x9000 && (lo != 0x329 || hi != 0) && (lo != 0x32b || hi != 0) &&
                    (lo != 0x345 || hi != 0))
                    fa->action |= 0x20;
                if (hi - 1 + (0x11a < lo) != 0)
                    return;
                if (lo - 0x11b > 0x5c7)
                    return;
                if ((int)lo < 0x32c) {
                    if (lo != 0x32b) {
                        if ((int)lo < 0x14c) {
                            if (lo != 0x14b) {
                                switch (lo) {
                                case 0x11b: case 0x11c: case 0x11d: case 0x13e: case 0x13f:
                                    break;
                                default:
                                    return;
                                }
                            }
                            goto L_11b;
                        }
                        if (lo != 0x329)
                            return;
                    }
                } else {
                    if ((int)lo > 0x5fc) {
                        if (lo != 0x6e2)
                            return;
                        if (T_KIND(s1) == TK_REG && TupCmpLeafs(dst, *(TUPLE**)s1) == 0)
                            return;
                        fa->action |= 8;
                        return;
                    }
                    if ((int)lo > 0x5f9) {
                    L_11b:
                        x = *(TUPLE**)s1;
                        if (T_KIND(x) != TK_REG || x->u.reg.sym->kind != SK_TMP || x->u.reg.sym->def == 0)
                            fa->action |= 0x10;
                        if (T_KIND(s1) == TK_REG)
                            return;
                        fa->action |= 8;
                        return;
                    }
                    if (lo != 0x345) {
                        if (lo - 0x5e6 > 1)
                            return;
                        if (T_KIND(s1) != TK_REG)
                            fa->action |= 8;
                        x = *(TUPLE**)s1;
                        if (T_KIND(x) == TK_REG && x->u.reg.sym->kind == SK_TMP && x->u.reg.sym->def != 0)
                            return;
                        if (T_KIND(x) == TK_ICONST)
                            return;
                        fa->action |= 0x10;
                        return;
                    }
                }
                if (T_KIND(s1) != TK_REG)
                    fa->action |= 8;
                if (T_KIND(*(TUPLE**)s1) == TK_REG)
                    return;
                fa->action |= 0x10;
                return;
            }
            case 0x2ae:
                reg = (T_TY(t) & 0xfff) > 1 ? 4 : 0x15;     // [unverified] register for the 1-byte remainder
                goto L_6;
            case 0x2cc: {
                u16 in = *(u16*)((char*)t + 0x30);
                if (in == 0xdf || in == 0x6e5)
                    return;
                if ((Module->flags44c & MODFLAG_MAPX87) && (T_TY(t) & 0xf000) == 0x5000 &&
                    (T_KIND(dst) != TK_REG || dst->u.reg.reg->kind != SK_REG ||
                     !(RegAttrib[dst->u.reg.reg->key] & 0x30))) {
                    fa->action |= 1;
                    fa->reg = 0x1f;
                }
                break;
            }
            case 0x2d1: case 0x2d3: case 0x2d5: case 0x2e0:
                sb = SbvCreate(1);
                for (v = 1; v < 9; v++)
                    SbvSetBit(v, sb);                    // the physical registers a SEH setup destroys
                SbvClrBit(sb, 6);
                x = TupAlloc(TK_REGSET);
                T_OP(x) = OPREGSET;
                x->u.set.value = (u32)sb;
                TupAppendDst(t, x);
                break;
            default:
                goto L_generic;
            }
            goto L_end;
        }
        if (op > 0x221)
            goto L_8;
        if (op - 0x10e > 0x113) {
        L_generic:
            if (op == 0 || op > 0x272)
                goto L_end;
            c = LoOpClass[op];
            if (c > 2 && c <= 6 && T_KIND(dst) != TK_REG)
                fa->action |= 1;
            switch (c) {
            case 1: case 4: case 6:
                break;
            case 2: case 5:
                if (T_KIND(s1) != TK_REG)
                    fa->action |= 8;
                break;
            default:
                goto L_end;
            }
            goto L_c1;
        }
        // 0x10e..0x221: the SSE opcodes, grouped by operand class
        switch (LoSseClass[op]) {
        case 1: goto L_a3;
        case 2: goto L_2;
        case 3:
            if (T_KIND(s1) != TK_REG)
                fa->action |= 8;
            // fall through
        case 6:
        L_6:
            if (T_KIND(s0) == TK_REG)
                return;
            fa->action |= 4;
            return;
        case 5: goto L_45;
        case 7: goto L_7;
        case 8: break;
        case 9: goto L_e8;
        case 10:
            if (T_KIND(s1) != TK_REG)
                fa->action |= 8;
            // fall through
        case 0:
            if ((T_TY(t) & 0xf000) == 0xe000 && (T_TY(t) & 0xfff) < 0x10 && T_KIND(s1) != TK_REG)
                fa->action |= 8;
            break;
        case 0xb: goto L_e5;
        case 0xc: goto L_c;
        case 0xd:
            if (T_KIND(s0) != TK_REG || s0->u.reg.reg != &RegSym[1]) {
                fa->action |= 4;
                fa->regs[0] = 1;
            }
            if (T_KIND(s1) != TK_REG || s1->u.reg.reg != &RegSym[0x0d]) {      // edx:eax pair registers [unverified]
                fa->action |= 8;
                fa->regs[1] = 2;
            }
            if (T_KIND(*(TUPLE**)s1) == TK_REG && ((TUPLE*)*(TUPLE**)s1)->u.reg.reg == &RegSym[3])
                return;
            fa->action |= 0x10;
            fa->regs[2] = 3;
            return;
        case 0xe:
            if (T_KIND(s0) != TK_REG || s0->u.reg.reg != &RegSym[1]) {
                fa->action |= 4;
                fa->regs[0] = 1;
            }
            if (T_KIND(s1) == TK_REG && s1->u.reg.reg == &RegSym[0x0d])
                return;
            fa->action |= 8;
            fa->regs[1] = 2;
            return;
        case 0xf:
            return;
        case 0x10:
            if (T_KIND(dst) == TK_REG && ((1 << (T_TY(dst) >> 12)) & 0x1e)) {
                if (T_KIND(s0) != TK_REG) {
                    fa->action |= 4;
                    goto L_4;
                }
            } else if (T_KIND(s0) != TK_REG)
                goto L_4;
            if (((1 << (T_TY(s0) >> 12)) & 0x1e) && T_KIND(dst) != TK_REG)
                fa->action |= 1;
            // fall through
        case 4:
        L_4:
            if (T_KIND(dst) == TK_REG)
                return;
            if (T_KIND(s0) == TK_REG)
                return;
            fa->action |= 4;
            return;
        case 0x11:
            goto L_generic;
        }
    L_8:
        if (T_KIND(dst) != TK_REG)
            fa->action |= 1;
    L_c1:
        if (T_KIND(s0) == TK_REG)
            goto L_end;
        goto L_d8;
    }
    if (op == 0x10d)
        goto L_8;
    L_small:
    switch (op) {
    case OP_MOV:
        k = (1 << T_KIND(s0)) & 0x18;
        if (k == 0 || T_OP(s0) != OPLOCAL) {
            if (T_KIND(dst) == TK_REG)
                return;
        } else if (T_KIND(dst) == TK_REG) {
            T_OP(t) = OP_LEA;
            return;
        }
        if (T_KIND(s0) == TK_REG)
            return;
        if (T_OP(s0) == OPICONST || T_OP(s0) == 0x276)
            return;
        if (k != 0 && T_OP(s0) != OPLOCAL)
            return;
        fa->action |= 4;
        return;
    default:
        goto L_generic;
    case 6: case 0x1f: case 0x20: case 0x22:
        reg = 1;
    L_6b:
        if (T_OP(s1) == OPICONST || T_OP(s1) == 0x276 || (((1 << T_KIND(s1)) & 0x18) && T_OP(s1) != OPLOCAL))
            fa->action |= 8;
        if (LoDivMulAlreadyLowered(t) == 0)
            fa->regs[0] = 1;
        else if (!(T_OP(s0) == OPICONST || T_OP(s0) == 0x276 || (((1 << T_KIND(s0)) & 0x18) && T_OP(s0) != OPLOCAL)))
            goto L_6c;
        fa->action |= 4;
    L_6c:
        if (T_KIND(dst) != TK_REG ||
            ((dst->u.reg.sym->kind != SK_TMP || dst->u.reg.sym->def == 0 || T_KIND(dst) != TK_REG) && T_KIND(dst) != TK_REG)) {
            fa->action |= 1;
            fa->reg = reg;
        }
        x = *(TUPLE**)dst;
        if (x == 0)
            return;
        if (T_OP(t) != 0x20 && T_OP(t) != 0x1f)
            return;
        if (T_KIND(x) == TK_REG && x->u.reg.reg->kind == SK_REG)
            return;
        if (T_KIND(x) == TK_REGSET)
            return;
        fa->action |= 2;
        fa->reg2 = (u32)LoDivSrcReg[(T_TY(t) >> 1) & 0x7ff]->key;
        return;
    case 9:
        if (T_OP(s1) != OPICONST && T_OP(s1) != 0x276 &&
            !(((1 << T_KIND(s1)) & 0x18) && T_OP(s1) != OPLOCAL))
            break;
        fa->action |= 8;
        return;
    case 10:
        if (T_KIND(dst) != TK_REG || dst->u.reg.reg != &RegSym[1]) {
            fa->action |= 1;
            fa->reg = 1;
        }
        goto L_a;
    case 0xb:
        if (T_KIND(s1) != TK_REG || s1->u.reg.reg != &RegSym[1]) {
            fa->action |= 8;
            fa->regs[1] = 1;
        }
    L_a:
        if ((ISIMM(s0)) && ((u32)s0->u.icon.value & 0xff) == (u32)s0->u.icon.value)
            return;
        fa->action |= 4;
        fa->regs[0] = 3;
        return;
    case 0xd:
    L_d:
        k = T_KIND(s0);
        if (k != TK_REG || (T_TY(s0) & 0xfff) > 3 || s0->u.reg.reg->kind != SK_AUTO ||
            s0->u.reg.sym->kind == SK_TMP || s0->u.reg.sym->kind == 4 || s0->u.reg.sym->kind == 5 || s0->u.reg.sym->kind == 6) {
            if (ISIMM(s0))
                return;
            if (k == TK_REG)
                return;
            cls = T_TY(s0) >> 12;
            if (cls == 0xc || cls == 0xd || cls == 0xe || cls == 0xf)
                return;
            if (Speed != 0 || (k == 3 && T_OP(s0) == OPLOCAL))
                fa->action |= 4;
            if ((T_TY(s0) & 0xfff) > 3)
                return;
            if (T_OP(s0) == OPLOCAL)
                return;
            fa->action |= 4;
            return;
        }
        goto L_act4;
    case 0xe: {                                  // call
        SSR* callee;
        int callreg;
        if ((1 << T_KIND(s0)) & 0x380)
            fa->action |= 4;
        if (dst == 0)
            return;
        k = T_KIND(dst);
        if (!((1 << k) & 6))
            return;
        callee = 0;
        callreg = 0;
        if (T_KIND(T_SRC(t)) == TK_CODEADDR) {
            callee = T_SRC(t)->u.sym.u.ssr;
            if (callee == AllocaSsr || callee == ChkStkSsr)
                return;
            if (callee != 0)
                callreg = RAW32(callee, 0x48);
        }
        cls = T_TY(t) >> 12;
        if (cls == 0xd || cls == 0xe || cls == 0xf) {
            if (k == TK_REG && dst->u.reg.reg->kind == SK_REG && dst->u.reg.reg->key == 0x54)
                goto L_call_end;
            v = T_TY(dst) & 0xfff;
            reg = v < 9 ? (v != 8) * 8 + 100 : 0x54;
            fa->reg = reg;
        } else if (cls == 0xc) {
            if (k == TK_REG && dst->u.reg.reg->kind == SK_REG && dst->u.reg.reg->key == 0x4c)
                goto L_call_end;
            reg = 0x4c;
            fa->reg = 0x4c;
        } else {
            if ((Module->flags44c & MODFLAG_MAPX87) && cls == 5) {
                if (k != TK_REG || dst->u.reg.reg->kind != SK_REG || !(RegAttrib[dst->u.reg.reg->key] & 0x30)) {
                    reg = 0x1f;
                    fa->reg = 0x1f;
                    fa->action |= 1;
                    goto L_call_end;
                }
                goto L_call_end;
            }
            if (cls == 5)
                goto L_call_end;
            if (k != TK_REG || dst->u.reg.reg->kind != SK_REG || dst->u.reg.reg->key != 1) {
                fa->action |= 1;
                x = *(TUPLE**)dst;
                fa->reg = 1;
                if (x == 0)
                    return;
                if (!((1 << T_KIND(x)) & 6))
                    return;
                if ((T_TY(x) & 0xfff) != 8)
                    return;
                if (T_KIND(x) == TK_REG && x->u.reg.reg == &RegSym[3])
                    return;
                if (T_KIND(x) == TK_REGSET)
                    return;
                FUNC_F2(Function) |= 4;
                fa->action |= 3;
                fa->reg2 = 2;
                return;
            }
            goto L_call_end;
        }
        fa->action |= 1;
    L_call_end:
        if (callee == 0)
            return;
        if (callreg != 0)
            return;
        RAW32(callee, 0x48) = reg;
        return;
    }
    case 0x12:
        if (T_KIND(dst) == TK_REG)
            return;
        fa->action |= 4;
        return;
    case 0x1e: case 0x21:
        if (T_KIND(s1) != TK_ICONST)
            break;
        // fall through
    case 0xd8:
    L_d8:
        fa->action |= 4;
        break;
    case 0x25: case 0x26: case 0x27: case 0x28: case 0x29: case 0x2a: case 0x2b:
        if (T_KIND(s1) != TK_ICONST &&
            (T_KIND(s1) != TK_REG || (s1->u.reg.reg != &RegSym[7] && s1->u.reg.reg != &RegSym[0x17]))) {      // ecx / cl [unverified]
            fa->action |= 8;
            fa->regs[1] = 2;
        }
        break;
    case 0x2f:
        if ((ISIMM(s0)) && !(ISIMM(s1)) ) {
            use = TupFindUseSym(t, T_DST(t)->u.reg.sym, &x);
            if (CCPTupCondcode(use) != 0) {
                fa->action |= 0x40;
                break;
            }
        }
        if (!ISIMM(s0)) {
            if (T_KIND(s0) == TK_REG || ISIMM(s1))
                break;
            if (T_KIND(s1) == TK_REG)
                goto L_end;
            goto L_c1;
        }
        goto L_d8;
    case 0x33:
        k = T_KIND(s0);
        if (k == TK_ICONST || ((1 << k) & 0x18)) {
            fa->action |= 0x40;
            if (T_KIND(s1) != TK_ICONST && !((1 << T_KIND(s1)) & 0x18))
                return;
            fa->action |= 8;
            return;
        }
        if (T_KIND(s1) != TK_SYM && T_KIND(s1) != TK_INDIR)
            return;
        if (k == TK_REG) {
            fa->action |= 0x40;
            return;
        }
        fa->action |= 8;
        return;
    case 0x45: case 0x46: case 0x47: case 0x49: case 0x76: case 0x77: case 0x8c: case 0x8d:
    L_45:
        if (T_KIND(dst) != TK_REG)
            fa->action |= 1;
        goto L_6;
    case 0x5c: case 0xd1:
        if (Module->arch > 1) {
            if (T_KIND(s0) != TK_REG)
                fa->action |= 4;
            if (T_KIND(s1) == TK_REG)
                return;
            fa->action |= 8;
            return;
        }
        if (T_KIND(s0) == TK_REG)
            return;
        if (T_KIND(s1) == TK_REG)
            return;
        fa->action |= 8;
        return;
    case 0x86:
        if (T_KIND(dst) != TK_REG)
            fa->action |= 1;
        if (T_KIND(s0) != TK_REG || s0->u.reg.sym->kind != SK_TMP || s0->u.reg.sym->def == 0)
            fa->action |= 4;
        if (T_KIND(s1) == TK_REG && s1->u.reg.sym->kind == SK_TMP && s1->u.reg.sym->def != 0)
            return;
    L_a2:
        fa->action |= 8;
        return;
    case 0x99:
        if (T_KIND(s0) != TK_REG || s0->u.reg.reg != &RegSym[1]) {
            fa->action |= 4;
            fa->regs[0] = 1;
        }
        fa->action |= 1;
        fa->reg = 1;
        return;
    case 0x9f: case 0xdf:
        if (T_KIND(s0) != TK_REG || s0->u.reg.reg != &RegSym[1]) {
            fa->action |= 4;
            fa->regs[0] = 1;
        }
        if (T_KIND(dst) == TK_REG && dst->u.reg.reg == &RegSym[3])
            return;
        fa->action |= 1;
        fa->reg = 1;
        return;
    case 0xa3:
        goto L_a3;
    case 0xc1:
        goto L_c1;
    case 0xc2: case 0xc3: case 0xc4: case 0xc5:
        if (ISIMM(s0))
            fa->action |= 4;
    L_2:
        if (T_KIND(dst) != TK_REG)
            fa->action |= 1;
        break;
    case 200: case 0xc9:
        if (T_OP(s0) == OPICONST || T_OP(s0) == 0x276)
            goto L_d8;
        if (!((1 << T_KIND(s0)) & 0x18))
            break;
        if (T_OP(s0) == OPLOCAL)
            goto L_c1b;
        goto L_c1b;
    L_c1b:
        if (T_OP(s0) == OPLOCAL)
            goto L_c1;
        goto L_end;
    case 0xca: case 0xcb:
        if (T_KIND(s1) != TK_REG)
            fa->action |= 8;
        break;
    case 0xcc: case 0xcd: case 0xce: case 0xcf:
        if (ISIMM(s0))
            fa->action |= 4;
        if (!ISIMM(s1)) {
            if (T_KIND(s1) != TK_REG)
                fa->action |= 8;
            break;
        }
        {
            int hi = (int)(s1->u.icon.value >> 32);
            if (hi >= 0 && (hi == 0 && (u32)s1->u.icon.value <= (T_TY(s0) & 0xfff) * 8))
                break;
        }
        fa->action |= 8;
        break;
    case 0xe5:
    L_e5:
        sb = SbvCreate(1);
        for (v = 0x4c; v < 0x54; v++)
            SbvSetBit(v, sb);
        BvFP0ToFP7();
        SbvOr(sb, sb);                           // [unverified] second operand
        TupAppendDst(t, TupMakeRegSet(sb));
        break;
    case 0xe8: case 0xec: case 0xed: case 0xf0: case 0xf1: case 0xf2: case 0xf3: case 0xfc:
    L_e8:
        if (T_KIND(dst) != TK_REG)
            fa->action |= 1;
        if (T_KIND(s0) != TK_REG)
            fa->action |= 4;
        if ((T_TY(t) & 0xf000) == 0xf000 && (T_TY(t) & 0xfff) < 0x10 && T_KIND(s1) != TK_REG && T_KIND(s1) != TK_ICONST)
            fa->action |= 8;
        break;
    }
L_end:
    LoOkInstr(t, dst, s0, s1, fa);
}

// 10c43840: tie the destination register of a two-address instruction to the source it overwrites
void __fastcall LoLinkRegs(TUPLE* t)
{
    TUPLE *dst = T_DST(t), *src, *def;

    if ((Module->flags44c & MODFLAG_MAPX87) == 0 || T_KIND(dst) == TK_REG) {
        if (ISTMPDEF2(dst)) {
            LoLinkTmpregs(t, 0);
            return;
        }
        src = LoSrcToLink(t);
        def = src->u.reg.sym->def;
        TupReplaceSrc(t, src, dst);
        if (T_TY(dst) != T_TY(T_DST(def))) {
            if ((1 << T_KIND(dst)) & TK_LEAF_MASK) {
                if (dst->u.leaf.lflags & 0x10)
                    dst = TupCopy(dst);
                dst->u.leaf.lflags |= 0x10;
            }
            dst->u.leaf.lflags &= ~0x10;
            dst = TupChangeLeafType(dst, T_TY(T_DST(def)));
        }
        TupReplaceDst(def, T_DST(def), dst);
    }
}

// 10c43900: give the tmp registers linked through `t` the same physical register
void __fastcall LoLinkTmpregs(TUPLE* t, int srcIsFirst)
{
    TUPLE *d = T_DST(t), *s, *p, *def;
    SYM* reg;

    s = srcIsFirst ? T_SRC(t) : LoSrcToLink(t);
    if (s == 0)
        return;
    reg = s->u.reg.reg;
    if (reg->kind == SK_REG) {
        TupFindUseSym(t, d->u.reg.sym, &s);
        d = 0;
    } else {
        reg = d->u.reg.reg;
    }
    p = s;
    if (s != 0) {
        if (d != 0) {
            if (ISTMPDEF(s) && ISTMPDEF(d) && d->u.reg.reg->size < s->u.reg.reg->size) {
                SYM* e;
                TupFindUseSym(t, T_DST(t)->u.reg.sym, &s);
                e = SymMakeEquiv(d->u.reg.reg, p->u.reg.reg->ty, p->u.reg.reg->size, 0);
                e->def = t;
                d->u.reg.reg = e;
                p->u.reg.reg = e;
                reg = d->u.reg.reg;
            }
            goto first;
        }
        for (;;) {
            if (d != 0 && ISTMPDEF(d))
                d->u.reg.reg = reg;
        first:
            if (!ISTMPDEF(p))
                break;
            p->u.reg.reg = reg;
            def = p->u.reg.sym->def;
            if (T_OP(def) == 0xcb || T_OP(def) == 0xca) {
                d = TupFindDstSym(def, p->u.reg.sym);
                for (p = T_SRC(def); p && (T_KIND(p) != TK_REG || p->u.reg.reg != d->u.reg.reg); p = p->u.h.next)
                    ;
            } else {
                d = T_DST(def);
                p = LoSrcToLink(def);
            }
        }
    }
}

// 10c43a70: the source operand that shares a register with the destination (two-address form)
// CODEGEN: 0x10c43a70: writing the shared return as the fallthrough (`if (id == 0x14b || id > 0x61) return nextnext; return next;`) makes both `nextnext` returns tail-merge into one block; the inverted `if (id <= 0x61) return next; return nextnext;` leaves one inline and merges the other with `next` by pre-dereferencing.
TUPLE* __fastcall LoSrcToLink(TUPLE* t)
{
    unsigned op = T_OP(t);
    TUPLE* s;
    int id;

    if (op == 0x298) {
        s = T_SRC(t);
        id = (int)s->u.icon.value;          // intrinsic helper id
        if (id <= 0x32b) {
            if (id == 0x32b || id > 0x14b)
                return 0;
            if (id == 0x14b || id > 0x61)
                return s->u.h.next->u.h.next;
            return s->u.h.next;
        } else {
            if (id <= 0x5fc) {
                if (id >= 0x5fa)
                    return s->u.h.next->u.h.next;
                return 0;
            }
            if (id - 0x6e2 != 0)
                return 0;
            return s->u.h.next;
        }
    }
    if ((Module->flags44c & MODFLAG_MAPX87) && op == OPPAREN)
        return T_SRC(t);
    s = T_SRC(t);
    {
        TUPLE* d = T_DST(t);
        SYM* dr = d->u.reg.reg;
        if (op == OPARG || op == OPMBARG || !(Opcode_dope[op] & 0x40)) {
            for (; s && (T_KIND(s) != TK_REG || s->u.reg.reg != dr); s = s->u.h.next)
                ;
        }
    }
    return s;
}

// 10c43b20: what does t's opcode need forced, given its dst/src operands (adds to fa->action)
void __fastcall LoOkInstr(TUPLE* t, TUPLE* dst, TUPLE* src0, TUPLE* src1, force_action* fa)
{
    u32 dope;

    if (dst == 0 || src0 == 0)
        return;
    if ((Module->flags44c & MODFLAG_MAPX87) && T_OP(t) == OPPAREN) {
        fa->action |= 0x24;
        return;
    }
    dope = Opcode_dope[T_OP(t)];
    if (!(dope & 0x40)) {
        if (((1 << T_KIND(src0)) & 0x18) && T_OP(src0) == OPLOCAL)
            fa->action |= 4;
        goto tail;
    }
    if ((fa->action & 4) && T_KIND(dst) != TK_REG)
        fa->action |= 1;
    if ((dope & 0x1000) && TupCmpLeafs(dst, src1) == 0 && T_KIND(src0) == TK_REG) {
        fa->action |= 0x40;
        goto tail;
    }
    if (TupCmpLeafs(dst, src0) == 0) {
        if (T_KIND(src0) == TK_REG || src1 == 0 || (T_KIND(src1) != TK_SYM && T_KIND(src1) != TK_INDIR)) {
            if ((1 << T_KIND(dst)) & 0x60) {
                if (src1 == 0)
                    return;
                if ((1 << T_KIND(src1)) & 0x60)
                    fa->action |= 5;
            }
        } else if (!(fa->action & 4)) {
            fa->action |= 8;
        }
        goto tail;
    }
    {
        u8 dk = T_KIND(dst);
        if (dk == TK_REG && ISTMPDEF_SYM(dst) && dst->u.reg.reg->kind == SK_TMP && dst->u.reg.reg->def != 0 &&
            T_KIND(src0) == TK_REG && ISTMPDEF_SYM(src0) && src0->u.reg.reg->kind == SK_TMP &&
            src0->u.reg.reg->def != 0) {
            fa->action |= 0x20;
            goto tail;
        }
        if (!(dope & 0x1000)) {
        l_cdc:
            if (dk == TK_REG && T_KIND(src0) == TK_REG && dst->u.reg.reg == src0->u.reg.reg &&
                dst->u.reg.reg != &DummyGlobreg)
                goto tail;
        } else if (dk == TK_REG) {
            if (dst->u.reg.sym->kind == SK_TMP && dst->u.reg.sym->def != 0 && dst->u.reg.reg->kind == SK_TMP &&
                dst->u.reg.reg->def != 0 && T_KIND(src1) == TK_REG && src1->u.reg.sym->kind == SK_TMP &&
                src1->u.reg.sym->def != 0 && src1->u.reg.reg->kind == SK_TMP && src1->u.reg.reg->def != 0) {
                u8 tk = T_KIND(t);
                fa->action |= 0xa0;
                if (!((1 << tk) & 0x140000) && ((1 << T_KIND(src0)) & 0x18) &&
                    ((T_TY(src0) & 0xfff) < 4 || T_OP(src0) == OPLOCAL))
                    fa->action |= 8;
                goto tail;
            }
            goto l_cdc;
        }
        if ((Opcode_dope[T_OP(t)] & 0x1000) && T_KIND(src1) == TK_INDIR && T_KIND(src0) == TK_REG &&
            src0->u.reg.reg == &DummyGlobreg)
            fa->action |= 0x80;
        fa->action |= 4;
        if (dk != TK_REG)
            fa->action |= 1;
    }
tail:
    if (src1 != 0 && ((1 << T_KIND(src1)) & 0x18) && T_OP(src1) == OPLOCAL)
        fa->action |= 8;
}

// 10c43dc0: 64-bit mapping, then choose the machine opcode
TUPLE* __fastcall LoMapToMachine(TUPLE* t)
{
    unsigned c, op;

    if (!((1 << T_KIND(t)) & 0x4000) && T_KIND(t) != TK_BRANCH) {
        if (((T_TY(t) & 0xfff) > 4 ||
             (T_SRC(t) != 0 && (T_TY(T_SRC(t)) & 0xfff) > 4 && (T_TY(T_SRC(t)) & 0xf000) != 0xe000)) &&
            (c = T_TY(t) >> 12, c != 0xc && c != 0xd && c != 0xe && c != 0xf) &&
            (!(Module->flags44c & MODFLAG_MAPX87) ||
             (c != 5 && ((op = T_OP(t), op == 0 || op > 0x272 || !(Opcode_dope[op] & 1)) &&
                         (T_SRC(t) == 0 || (T_TY(T_SRC(t)) & 0xf000) != 0x5000)))))
            LoMapI64(t);
    }
    return LoSetOpcode(t);
}

// 10c43ea0 (original returns void; header says TUPLE*, so fall off the end)
__declspec(noinline) TUPLE* __fastcall LoMapI64(TUPLE* t)
{
    LoMapI64Early(t, 0);
}

// 10c43ec0: split a 64-bit instruction into two 32-bit ones (low and high halves) before the legalizer runs
TUPLE* __fastcall LoMapI64Early(TUPLE* t, unsigned char flag)
{
    TUPLE *res = t, *r, *src, *dst, *l, *h, *ex, *lab, *br, *cmp, *x;
    TUPLE *n_, *k_, *n2_, *use_, *a_, *b_;
    int ccA, ccB;
    unsigned op;
    SYM* s;
    int cc;

    if ((T_TY(t) & 0xfff) != 8 && (T_SRC(t) == 0 || (T_TY(T_SRC(t)) & 0xfff) < 5))
        return t;
    if (T_OP(t) != OPILLEGAL) {
        LoFixIndir(t, T_DST(t), TupReplaceDst);
        LoFixIndir(t, T_SRC(t), TupReplaceSrc);
        if (T_SRC(t) != 0)
            LoFixIndir(t, T_SRC(t)->u.h.next, TupReplaceSrc);
    }
    op = T_OP(t);
    if (op < 0x28b) {
        if (op != OPARG) {
            if (op != OP_MOV)
                return t;
            goto mov_case;
        }
        dst = T_DST(t);
        if (T_KIND(dst) != TK_REG || dst->u.reg.reg->kind != SK_REG)
            return t;
        T_TY(t) = (T_TY(t) & 0xf004) | 4;
        l = LoI64HiWord(t, T_SRC(t), 0, 0);
        LoI64HiWord(t, dst, 0, 0);
        r = TupMakeUnary(OP_MOV, T_TY(t), 0, l, TupInsertAfter, t);        // [unverified] dst: the high-word register
        goto fix_def;
    }
    if (op - 0x28d > 100)
        return t;
    switch (op) {
    case OPASSIGN:
        if (Module->arch > 1 && T_KIND(T_SRC(t)) == TK_ICONST && T_SRC(t)->u.icon.value == 0 &&
            T_KIND(T_DST(t)) == TK_SYM) {
            // clearing a 64-bit variable that is an mmx member of its equivalence class: use a pxor
            TUPLE* d = T_DST(t);
            for (s = d->u.sym.u.sym->base; s; s = s->equivNext) {
                if ((s->ty & 0xf000) == 0xc000 && s->size == d->u.sym.u.sym->size) {
                    ex = TupMakeTmpReg(s->ty);
                    cmp = TupMakeInstrNoSrc(0x1ce, s->ty, ex, TupInsertBefore, t);    // [unverified]
                    ex->u.reg.sym->def = cmp;
                    T_TY(d) = s->ty;
                    d->u.sym.u.sym = s;
                    r = TupMakeUnary(0x1fd, s->ty, d, T_DST(cmp), TupInsertBefore, t);
                    TupRemove(t);
                    return r;
                }
            }
        }
        T_OP(t) = OP_MOV;
        // fall through
    mov_case:
        T_TY(t) = (T_TY(t) & 0xf004) | 4;
        src = T_SRC(t);
        if (T_KIND(src) == TK_INDIR) {
            x = src->u.mem.base;
            if (x != 0 && T_KIND(x) == TK_REG && x->u.reg.reg->kind == SK_AUTO &&
                ItfPartialInterf(T_DST(t), x) != 0) {
                n_ = TupMakeTmpUnary(OP_MOV, T_TY(x), x, TupInsertBefore, t);
                TupReplaceSrc(t, x, T_DST(n_));
            }
            x = src->u.mem.index;
            if (x != 0 && T_KIND(x) == TK_REG && x->u.reg.reg->kind == SK_AUTO &&
                ItfPartialInterf(T_DST(t), x) != 0) {
                n_ = TupMakeTmpUnary(OP_MOV, T_TY(x), x, TupInsertBefore, t);
                TupReplaceSrc(t, x, T_DST(n_));
            }
        }
        LoAvoidExtraSdsuOp(T_SRC(t), t);
        LoAvoidExtraSdsuOp(T_DST(t), t);
        l = LoI64HiWord(t, T_SRC(t), 0, 0);
        LoI64HiWord(t, T_DST(t), 0, 0);
        r = TupMakeUnary(OP_MOV, T_TY(t), T_DST(t), l, TupInsertAfter, t);
        if ((1 << T_KIND(T_SRC(t))) & 0x7e) {
            T_SRC(r)->u.leaf.lflags ^= (T_SRC(t)->u.leaf.lflags ^ T_SRC(r)->u.leaf.lflags) & 0x40;
            TupVolatilize(r, 0);
        }
        if (((1 << T_KIND(T_DST(r))) & 6) && T_DST(r)->u.reg.sym->def != 0)
            T_DST(r)->u.reg.sym->def = r;
        res = t;
        goto done;
    case OPCONVERT:
        if ((T_TY(t) & 0xfff) != 8) {
            LoShortenInt64(t);
            return t;
        }
        if ((T_TY(T_SRC(t)) & 0xfff) != 4) {
            n_ = TupMakeTmpUnary(OPCONVERT, 4, T_SRC(t), TupInsertBefore, t);
            TupReplaceSrc(t, T_SRC(t), T_DST(n_));
            LoLowerTuple(n_);
        }
        if ((T_TY(T_SRC(t)) & 0xf000) == 0x1000) {      // signed: cdq form
            T_OP(t) = 0xdf;
            return t;
        }
        T_TY(t) = (T_TY(t) & 0xf004) | 4;
        T_OP(t) = OP_MOV;
        l = LoI64HiWord(t, T_DST(t), 0, 0);
        r = LoLoadConst(l, t, 0, 0);                    // zero the high word
        if (((1 << T_KIND(T_DST(t))) & 6) && T_DST(t)->u.reg.sym->def != 0)
            T_DST(r)->u.reg.sym->def = r;
        res = t;
        goto done;
    case 0x292: case 0x293:                          // not / neg
        T_TY(t) = (T_TY(t) & 0xf004) | 4;
        l = LoI64HiWord(t, T_SRC(t), 0, 0);
        LoI64HiWord(t, T_DST(t), 0, 0);
        r = TupMakeUnary(LoOpLook(LoI64OpHi1, T_OP(t)), T_TY(t), T_DST(t), l, TupInsertAfter, t);   // [unverified] table
        if (T_OP(t) == 0x293) {
            k_ = TupMakeIntConst(0x1004, 0);
            n_ = TupMakeTmpBinary(0x37, 0x1004, l, k_, TupInsertBefore, r);      // sbb hi, 0 [unverified]
            TupReplaceSrc(r, l, T_DST(n_));
            CgiAppendCCDst(n_);
            TupAppendSrc(n_, 0);
        }
        res = t;
        goto done;
    case 0x2a1:
        LoAvoidExtraSdsuOp(T_SRC(t), t);
        T_TY(t) = (T_TY(t) & 0xf004) | 4;
        l = LoI64HiWord(t, T_SRC(t), 0, 0);
        n_ = TupMakePhysRegTmpReg(1, (T_TY(t) & 0xf004) | 4);
        r = TupMakeUnary(OP_MOV, T_TY(t), n_, l, TupInsertAfter, t);
        T_DST(r)->u.reg.sym->def = r;
        ex = TupMakeExcept(OPSIDEEFFECT, T_TY(t));
        TupAppendSrc(ex, TupCopy(T_DST(r)));
        RAW8(ex, 0x30) |= 4;
        ex->u.h.next = r->u.h.next;
        r->u.h.next = ex;
        ex->u.ins.prev = r;
        ex->u.h.next->u.ins.prev = ex;
        return t;
    case OPADD: case 0x2a6: case OPAND: case OPOR: case 0x2ac:
        LoAvoidExtraSdsuOp(T_SRC(t), t);
        LoAvoidExtraSdsuOp(T_SRC(t)->u.h.next, t);
        T_TY(t) = (T_TY(t) & 0xf004) | 4;
        l = LoI64HiWord(t, T_SRC(t), 0, 0);
        h = LoI64HiWord(t, T_SRC(t)->u.h.next, 0, 0);
        LoI64HiWord(t, T_DST(t), 0, 0);
        r = TupMakeBinary(LoOpLook(LoI64OpHi2, T_OP(t)), T_TY(t), T_DST(t), l, h, TupInsertAfter, t);   // [unverified] table
        if (T_KIND(T_DST(t)) == TK_REG && T_DST(t)->u.reg.sym->kind == SK_TMP && T_DST(t)->u.reg.sym->def != 0)
            T_DST(r)->u.reg.sym->def = r;
        if (Opcode_dope[T_OP(r)] & 4) {
            CgiAppendCCDst(r);
            TupAppendSrc(r, 0);
        }
        res = t;
        if (Globopt_flag != 0 && FWvmSafe == 0 && (T_OP(t) == OPAND || T_OP(t) == OPOR)) {
            res = LoAndOrOpt64(t, T_OP(t));
            r = LoAndOrOpt64(r, T_OP(r));
        }
        goto done_r;
    case OPDIV: case OPREM: case 0x2af:
        x = *(TUPLE**)T_SRC(t);
        if (T_KIND(T_SRC(t)->u.h.next) == TK_ICONST && T_SRC(t)->u.h.next->u.icon.value == 0)
            warning(3, (op != OPDIV) + 0x2d3);
        // fall through
    case 0x2a7: case OPSHL: case OPSHR:
        if (T_OP(t) == OPSHR || T_OP(t) == OPSHL) {
            x = T_SRC(t)->u.h.next;
            if (T_KIND(x) == TK_ICONST) {
                T_TY(x) = 0x1001;
                x->u.icon.value = TupFixIval(x->u.icon.value, 0x1001);
            }
        }
        if (Globopt_flag == 0 || FWvmSafe != 0 || (T_OP(t) != OPSHR && T_OP(t) != OPSHL) ||
            T_KIND(T_SRC(t)->u.h.next) != TK_ICONST || (int)T_SRC(t)->u.h.next->u.icon.value < 0x20 ||
            TupQuerySideEffectInTree(t) != 0 || T_KIND(T_SRC(t)) == TK_INDIR)
            return LoI64BinaryHelper(t);
        res = LoShiftOpt64(t, T_OP(t));
        r = res;
        goto done_r;
    case OPCMP:
        x = TupFindNextInstr(t);
        if (T_KIND(x) != TK_BRANCH ||
            (RAW32(x, 0x30) == 0 && T_OP(x) != 0x2c6 &&
             (T_OP(x) < 0x316 || T_OP(x) > 0x476 || T_OP(x) == 0x381 || T_OP(x) == 0x399 || T_OP(x) == 0x408 || T_OP(x) == 0x409)))
            LoI64HoistInstr(t);
        if (flag != 0) {
            LoIndirRedef(T_SRC(t), t);
            LoIndirRedef(T_SRC(t)->u.h.next, t);
        }
        T_TY(t) = (T_TY(t) & 0xf004) | 4;
        l = LoI64HiWord(t, T_SRC(t), 0, 0);
        h = LoI64HiWord(t, T_SRC(t)->u.h.next, 0, flag);
        r = LoMakeTmp(0x2f, 0x1004, l, h, t);
        T_DST(r)->u.reg.reg = &RegSym[117];
        use_ = TupFindUseSym(t, T_DST(t)->u.reg.sym, &x);
        if ((T_TY(t) & 0xf000) == 0x2000)
            RAW8(use_, 10) = ((TupCCUnsigned[RAW8(use_, 10) & 0xf] ^ RAW8(use_, 10)) & 0xf) ^ RAW8(use_, 10);
        cc = RAW8(use_, 10) & 0xf;
        res = r;
        switch (cc) {
        case 1: case 2: {
            // equality: both halves compare equal
            TUPLE* c1 = T_SRC(T_SRC(r)) ? T_SRC(r) : 0;
            if (T_KIND(T_SRC(t)->u.h.next) == TK_ICONST) {
                u32 lo = (u32)T_SRC(r)->u.h.next->u.icon.value, hi = (u32)T_SRC(t)->u.h.next->u.icon.value;
                if ((lo == 0 && hi == 0) || (lo & hi) == 0xffffffff) {
                    TUPLE *a = TupCopy(T_SRC(r)), *b = TupCopy(T_SRC(t));
                    res = LoMakeTmp((T_SRC(t)->u.icon.value == 0) * 2 + 0x2e, 0x1004, a, b, t);
                    TupRemove(r);
                    TupReplaceSrc(t, T_SRC(t), T_DST(res));
                    r = res;
                    goto done_r;
                }
            }
            (void)c1;
            if (cc == 2)
                br = TupMakeBranch(0x2bf, 2, T_SRC(use_), T_DST(r), r, TupInsertAfter, r);
            else {
                lab = TupMakeLabel(newlabel());
                br = TupMakeBranch(0x2bf, 1, lab, T_DST(r), r, TupInsertAfter, r);
                lab->u.h.next = use_->u.h.next;
                use_->u.h.next = lab;
                lab->u.ins.prev = use_;
                lab->u.h.next->u.ins.prev = lab;
            }
            if (PogoFlag != 0)
                PogoMdProbeInt64Compare(r, use_);
            a_ = TupCopy(T_SRC(r));
            b_ = TupCopy(*(TUPLE**)T_SRC(r));
            x = *(TUPLE**)br;
            TupReplaceSrc(r, T_SRC(r), T_SRC(x));
            TupReplaceSrc(r, *(TUPLE**)T_SRC(r), *(TUPLE**)T_SRC(x));
            TupReplaceSrc(x, T_SRC(x), a_);
            TupReplaceSrc(x, *(TUPLE**)T_SRC(x), b_);
            goto done_r;
        }
        case 3: case 5: ccA = 3; ccB = 4; RAW8(use_, 10) = ((TupCCUnsigned[cc] ^ RAW8(use_, 10)) & 0xf) ^ RAW8(use_, 10); break;
        case 4: case 6: ccA = 4; ccB = 3; RAW8(use_, 10) = ((TupCCUnsigned[cc] ^ RAW8(use_, 10)) & 0xf) ^ RAW8(use_, 10); break;
        case 7: case 9:
            ccA = 7; ccB = 8;
            if (T_KIND(T_SRC(r)->u.h.next) == TK_ICONST && T_SRC(r)->u.h.next->u.icon.value == 0)
                goto lab_label;
            break;
        case 8: case 10: ccA = 8; ccB = 7; break;
        default:
            Nerrors++;
            fatal(1, ICE_FILE, 0x127c);
        }
        TupMakeBranch(0x2bf, ccA, T_SRC(use_), T_DST(r), r, TupInsertAfter, r);
        n_ = TupMakePhysReg(117, 0x9000);
        if (PogoFlag != 0)
            PogoMdProbeInt64Compare(r, use_);
        n2_ = TupMakeTmpUnary(OP_MOV, 0x9000, n_, TupInsertAfter, r);
        T_DST(n2_)->u.reg.reg = n_->u.reg.reg;
    lab_label:
        lab = TupMakeLabel(newlabel());
        br = TupMakeBranch(0x2bf, ccB, lab, 0, r, TupInsertAfter, r);
        lab->u.h.next = use_->u.h.next;
        use_->u.h.next = lab;
        lab->u.ins.prev = use_;
        lab->u.h.next->u.ins.prev = lab;
        if (PogoFlag != 0 && T_KIND(br) == TK_BRANCH)
            PogoMdProbeInt64Compare(r, use_);
        goto done_r;
    case 0x2be:
        T_TY(t) = (T_TY(t) & 0xf004) | 4;
        return t;
    case 0x2cc: {
        unsigned in = *(u16*)((char*)t + 0x30);
        if (in < 0x14f) {
            if (in == 0x14e) {
                r = CgiExpandLocked64(t);
                T_OP(t) = OPILLEGAL;
                return r;
            }
            switch (in) {
            case 0xe9: LoGenSh32(0x2a, t); T_OP(t) = OPILLEGAL; return t;
            case 0xea: LoGenSh32(0x2b, t); T_OP(t) = OPILLEGAL; return t;
            case 0xeb: LoGenSh32(0x29, t); T_OP(t) = OPILLEGAL; return t;
            case 0xec: case 0xed: {
                TUPLE *d0 = T_SRC(t)->u.reg.sym->def, *d1 = (*(TUPLE**)T_SRC(t))->u.reg.sym->def;
                r = TupMakeBinary((T_TY(t) & 0xf000) != 0x1000 ? 0x22 : 6, T_TY(t), T_SRC(d0), T_SRC(d1) ? *(TUPLE**)T_SRC(d1) : 0, 0, TupInsertBefore, t);   // [unverified] operands
                TupRemove(d0);
                TupRemove(d1);
                T_OP(t) = OPILLEGAL;
                if (T_KIND(T_DST(t)) == TK_REG && T_DST(t)->u.reg.sym->kind == SK_TMP && T_DST(t)->u.reg.sym->def != 0)
                    T_DST(t)->u.reg.sym->def = r;
                return r;
            }
            }
        } else if (in < 0x340) {
            if (in == 0x33f)
                goto rdreg;
            if (in - 0x32d < 0x11) {
                switch (in) {
                case 0x32d: case 0x32e: r = CgiExpandRot64(t); T_OP(t) = OPILLEGAL; return r;
                case 0x32f: r = CgiExpandAbs64(t); T_OP(t) = OPILLEGAL; return r;
                case 0x33d:
                rdreg:
                    r = CgiExpandRdReg(t);
                    T_OP(t) = OPILLEGAL;
                    return r;
                }
            }
        } else {
            if (in == 0x349) { r = CgiExpandBswap(t); T_OP(t) = OPILLEGAL; return r; }
            if (in == 0x5ef) goto rdreg;
            if (in == 0x6e7) { r = CgiExpandRot64Swap(t); T_OP(t) = OPILLEGAL; return r; }
        }
        {
            u32 at = *(u32*)&Intrin_attrs[in];
            if ((at & 1) || (at & 8) || (at & 2) || (at & 0x100000))
                return t;
            Nerrors++;
            fatal(1, ICE_FILE, 0x12d5);
        }
    }
    case OPSIDEEFFECT: case OPPROBE:
        src = T_SRC(t);
        if (src != 0 && ((1 << T_KIND(src)) & 6) && (x = src->u.reg.sym->def) != 0) {
            if (T_OP(x) != 0x29e) {
                T_TY(t) = (T_TY(t) & 0xf004) | 4;
                ex = TupMakeExcept(OPSIDEEFFECT, T_TY(t));
                l = LoI64HiWord(t, src, 0, 0);
                TupAppendSrc(ex, l);
                ex->u.h.next = t->u.h.next;
                t->u.h.next = ex;
                ex->u.ins.prev = t;
                ex->u.h.next->u.ins.prev = ex;
                return t;
            }
            // a struct copy feeding the side effect: shrink it to a plain mov or a rep movs
            if (!(T_SRC(x)->u.leaf.lflags & 0x40)) {
                TupChangeLeafType(T_SRC(x), 0x1004);
                TupChangeLeafType(T_DST(x), 0x1004);
                T_DST(x)->u.reg.reg = T_DST(x)->u.reg.sym;
                r = TupMakeUnary(OP_MOV, 0x1004, T_DST(x), T_SRC(x), TupInsertBefore, x);
                TupRemove(x);
                T_TY(t) = 0x1004;
                TupChangeLeafType(src, 0x1004);
                src->u.reg.reg = src->u.reg.sym;
                SymSetSyDef(src->u.reg.sym, r);
                return t;
            }
            {
                unsigned msz = T_TY(T_SRC(x)) & 0xfff;
                TUPLE *rcx = TupMakePhysRegTmpReg(0x1004, 0), *rsi = TupMakePhysReg(0, 0x1004), *rdi = TupMakePhysRegTmpReg(0x1004, 0);
                TUPLE *cnt, *m1, *m2, *rep;
                (void)rsi;
                TupChangeLeafType(T_SRC(x), 0x1004);
                cnt = TupMakeIntConst(0x1004, msz >> 2);
                m1 = TupMakeUnary(OP_MOV, 0x1004, rdi, cnt, TupInsertBefore, x);
                rdi->u.reg.sym->def = m1;
                if (T_KIND(T_SRC(x)) != TK_INDIR)
                    TupMakeUserAddr(TupGetFeSym(T_SRC(x)));
                m2 = TupMakeUnary(LoMOVorLEAHelper(T_SRC(x), 0), 0x1004, rcx, T_SRC(x), TupInsertBefore, x);
                rcx->u.reg.sym->def = m2;
                T_DST(x)->u.reg.reg = &RegSym[7];
                rep = TupMakeBinary(0x1c3, 0x1004, rcx, rdi, 0, TupInsertBefore, x);
                TupRemove(x);
                T_TY(t) = 0x1004;
                SymSetSyDef(src->u.reg.sym, rep);
                TupChangeLeafType(src, 0x1004);
                T_SRC(t)->u.reg.reg = &RegSym[7];
                TupAppendDst(rep, 0);
                TupAppendDst(rep, 0);
                if ((msz & 3) > 1) {
                    n_ = TupMakeUnary(0x37, 0x1002, 0, 0, TupInsertAfter, rep);
                    (void)n_;
                }
                if ((msz & 3) & 1)
                    TupMakeUnary(0x37, 0x1001, 0, 0, TupInsertAfter, rep);
                return t;
            }
        }
        return t;
    default:
        return t;
    }
done_r:
done:
    if (res != 0 && 0)
        ;
    if (r != 0 && T_KIND(T_DST(r)) == TK_REG && T_DST(r)->u.reg.sym->kind == SK_TMP && T_DST(r)->u.reg.sym->def != 0)
        T_DST(r)->u.reg.sym->def = r;
    return res;
fix_def:
    res = t;
    goto done_r;
}

// 10c45020: an INDIR whose base is a tmp with a def: load it into a temp first
void __fastcall LoIndirRedef(TUPLE* t, TUPLE* leaf)
{
    TUPLE *tmp, *mv, *base;
    TY ty;

    if (T_KIND(leaf) != TK_INDIR)
        return;
    base = leaf->u.mem.base;
    if (((1 << T_KIND(base)) & 6) && base->u.reg.sym->def != 0) {
        ty = T_TY(leaf);
        tmp = TupAlloc(TK_SYM);
        T_OP(tmp) = OPLOCAL;
        T_TY(tmp) = ty;
        tmp->u.sym.u.sym = SymMakeTmpReg(ty);
        mv = TupMakeUnary(OP_MOV, ty, tmp, leaf, TupInsertBefore, t);
        TupReplaceSrc(t, leaf, T_DST(mv));
        LoMapI64Early(mv, 0);
    }
}

// 10c450b0: hoist the memory/constant sources of a 64-bit instruction into temps, move the chain before it
void __fastcall LoI64HoistInstr(TUPLE* t)
{
    TUPLE *use, *s, *next, *end, *p, *pn;
    unsigned k;

    use = TupFindUseSym(t, T_DST(t)->u.reg.sym, 0);
    for (s = T_SRC(t); s; s = next) {
        next = s->u.h.next;
        k = 1u << T_KIND(s);
        if (!(k & 0x60) && (!(k & 0x1e) || ((k & 6) && s->u.reg.sym->def != 0) || (s->u.leaf.lflags & 0x20)))
            continue;
        {
            TY ty = T_TY(s);
            SYM* tmp = SymMakeTmpReg(ty);
            TUPLE *leaf, *mv;
            if (TupSizeFreeList[0x20]) {
                leaf = TupSizeFreeList[0x20];
                TupSizeFreeList[0x20] = leaf->u.h.next;
            } else if (TupSizeFreeList[0x24]) {
                leaf = TupSizeFreeList[0x24];
                TupSizeFreeList[0x24] = leaf->u.h.next;
            } else {
                leaf = (TUPLE*)getmem(0, 0x20);
                goto got_leaf;
            }
            { int z = 0; int* q = (int*)leaf;
              q[0]=z; q[1]=z; q[2]=z; q[3]=z; q[4]=z; q[5]=z; q[6]=z; q[7]=z; }
        got_leaf:
            T_KIND(leaf) = TK_REG;
            T_OP(leaf) = OPREG;
            T_TY(leaf) = ty;
            leaf->u.reg.sym = tmp;
            leaf->u.reg.reg = tmp;
            mv = TupMakeUnary(OPASSIGN, ty, leaf, s, TupInsertBefore, t);
            leaf->u.reg.sym->def = mv;
            s = TupReplaceSrc(t, s, T_DST(mv));
            next = s->u.h.next;
            LoLowerTuple(mv);
        }
    }
    end = use->u.ins.prev->u.h.next;
    for (p = t->u.h.next; p != end; p = pn) {
        pn = p->u.h.next;
        if ((p->u.h.iflags & 1) && ((T_TY(p) & 0xf000) == 0x5000 || (T_OP(p) != OPARG && T_OP(p) != OPMBARG)))
            pn = LoLowerTuple(p);
    }
    end = use->u.ins.prev->u.h.next;
    for (p = t->u.h.next; p != end; p = pn) {
        pn = p->u.h.next;
        if (p->u.h.iflags & 1) {
            // unlink p and reinsert it just before t
            if (p->u.ins.prev) p->u.ins.prev->u.h.next = pn;
            if (p->u.h.next) p->u.h.next->u.ins.prev = p->u.ins.prev;
            p->u.ins.prev = 0;
            p->u.h.next = 0;
            p->u.ins.prev = t->u.ins.prev;
            t->u.ins.prev = p;
            p->u.h.next = t;
            p->u.ins.prev->u.h.next = p;
        }
    }
}

// 10c45260: 64-bit and/or with a constant 0 / -1: one half is a copy or a constant
TUPLE* __fastcall LoAndOrOpt64(TUPLE* t, unsigned long op)
{
    TUPLE *s0, *s1, *src, *keep, *mv, *d0, *d1;
    int v;
    union { __int64 q; int i; } isConst;

    if (op == 0x2e)
        op = OPAND;
    else if (op == 0x30)
        op = OPOR;
    s0 = T_SRC(t);
    s1 = s0->u.h.next;
    if (T_KIND(s1) != TK_ICONST)
        return t;
    if (TupQuerySideEffectInTree(t))
        return t;
    if (T_KIND(s0) == TK_INDIR) {
        TUPLE* b = s0->u.mem.base;
        if (b && ((1 << T_KIND(b)) & 6) && b->u.reg.sym->def != 0 && MdTmpregIsColored(b))
            return t;
        b = s0->u.mem.index;
        if (b && ((1 << T_KIND(b)) & 6) && b->u.reg.sym->def != 0 && MdTmpregIsColored(b))
            return t;
    }
    v = (int)s1->u.icon.value;
    if (v != 0 && v != -1)
        return t;
    isConst.i = 0;
    keep = s0;
    if (op == OPAND ? v == 0 : (op == OPOR && v != 0)) {
        keep = s1;
        isConst.i = 1;
    }
    d0 = T_DST(t);
    mv = TupMakeUnary(OP_MOV, 0x1004, d0, keep, TupInsertAfter, t);
    if (T_KIND(d0) == TK_REG && d0->u.reg.sym->kind == SK_TMP && d0->u.reg.sym->def != 0)
        d0->u.reg.sym->def = mv;
    d1 = d0->u.h.next;
    if (d1 != 0) {
        TupAppendDst(mv, d1);
        if (T_KIND(d1) == TK_REG && d1->u.reg.sym->kind == SK_TMP && d1->u.reg.sym->def != 0)
            d1->u.reg.sym->def = mv;
    }
    TupFreeList(0);
    T_DST(t) = 0;
    if (!isConst.i) {
        t->u.ins.prev->u.h.next = t->u.h.next;
        t->u.h.next->u.ins.prev = t->u.ins.prev;
        TupFree(t);
        return mv;
    }
    SduRemoveNoEffect(t, 0);
    return mv;
}

// 10c45400: 64-bit shift by a constant, in halves (shl / shr / sar)
// the original builds OPICONST leaves inline (TupAlloc + field stores), not via TupMakeIntConst@16
#define LO_MKICONST(p, v) { \
    (p) = TupAlloc(TK_ICONST); \
    (p)->u.h.opcode = OPICONST; \
    (p)->u.h.type = 0x1004; \
    (p)->u.icon.value = (v); \
}
TUPLE* __fastcall LoShiftOpt64(TUPLE* t, unsigned long op)
{
    TUPLE *hiD, *hiS, *dst0, *src0, *tl, *lo, *last, *k, *res;
    int hiDIsTmp;
    unsigned count;
    SYM* ts;
    TY ty;

    count = (unsigned)T_SRC(t)->u.h.next->u.icon.value;
    T_TY(t) = (T_TY(t) & 0xf004) | 4;
    hiD = LoI64HiWord(t, T_DST(t), 0, 0);
    hiDIsTmp = ((1 << T_KIND(hiD)) & 6) && hiD->u.reg.sym->def != 0;
    hiS = LoI64HiWord(t, T_SRC(t), 0, 0);
    dst0 = T_DST(t);
    ty = T_TY(t);
    src0 = T_SRC(t);
    ts = SymMakeTmpReg(ty);
    tl = TupMakeReg(OPREG, ty, ts, ts);
    if (op == OPSHR) {
        ty = T_TY(t);
        if ((ty & 0xf000) == 0x2000) {
            last = TupMakeUnary(OP_MOV, ty, tl, hiS, TupInsertAfter, t);
            tl->u.reg.sym->def = last;
            LO_MKICONST(k, 0);
            res = TupMakeUnary(OP_MOV, T_TY(t), hiD, k, TupInsertAfter, last);
        } else {
            SYM* s2 = SymMakeTmpReg(ty);
            TUPLE* n;
            s2->fl7 |= 0x40;
            n = TupMakeReg(OPREG, ty, s2, s2);
            TupMakeUnary(OP_MOV, T_TY(t), n, hiS, TupInsertAfter, t);
            last = TupMakeUnary(OP_MOV, T_TY(t), tl, n, TupInsertAfter, t);       // [unverified]
            tl->u.reg.sym->def = last;
            LO_MKICONST(k, 0x1f);
            res = TupMakeBinary(OP_SAR, T_TY(t), hiD, n, k, TupInsertAfter, last);
            LoLegalizeTuple(res);
        }
        if (hiDIsTmp)
            hiD->u.reg.sym->def = res;
        if (count < 0x21) {
            res = TupMakeUnary(OP_MOV, T_TY(t), tl, tl, TupInsertAfter, last);
        } else {
            LO_MKICONST(k, (int)(count - 0x20));
            res = TupMakeBinary(((T_TY(t) & 0xf000) == 0x2000) * 2 + 0x29, T_TY(t), tl, tl, k, TupInsertAfter, last);
            LoLegalizeTuple(res);
        }
        if (((1 << T_KIND(dst0)) & 6) && dst0->u.reg.sym->def != 0)
            dst0->u.reg.sym->def = res;
        res = hiD ? res : res;
    } else {
        last = TupMakeUnary(OP_MOV, T_TY(t), tl, src0, TupInsertAfter, t);
        tl->u.reg.sym->def = last;
        LO_MKICONST(k, 0);
        res = TupMakeUnary(OP_MOV, T_TY(t), dst0, k, TupInsertAfter, last);
        if (((1 << T_KIND(dst0)) & 6) && dst0->u.reg.sym->def != 0)
            dst0->u.reg.sym->def = res;
        if (count < 0x21) {
            res = TupMakeUnary(OP_MOV, T_TY(t), hiD, tl, TupInsertAfter, res);
        } else {
            LO_MKICONST(k, (int)(count - 0x20));
            res = TupMakeBinary(OP_SHL, T_TY(last), hiD, tl, k, TupInsertAfter, res);
            LoLegalizeTuple(res);
        }
        if (hiDIsTmp)
            hiD->u.reg.sym->def = res;
        last = res;
    }
    T_DST(t) = 0;
    T_SRC(t) = (op != OPSHR) ? hiS : src0;
    SduRemoveNoEffect(t, 0);
    return last;
}
#undef LO_MKICONST

// 10c457d0: is the high word of 64-bit operand `leaf` known to be zero?
int __fastcall LoI64HiWordZero(TUPLE* leaf)
{
    SYM* e;

    if (T_KIND(leaf) == TK_ICONST) {
        if ((leaf->u.icon.value & 0xffffffff00000000i64) == 0)
            return 1;
    } else if (((1 << T_KIND(leaf)) & 6) && leaf->u.reg.sym->def != 0) {
        for (e = leaf->u.reg.sym->base; e; e = e->equivNext) {
            if (e->size == 4 && e->offset != 0 && T_OP(e->def) == OP_MOV) {
                TUPLE* s = T_SRC(e->def);
                if (T_KIND(s) == TK_ICONST && (u32)s->u.icon.value == 0)
                    return 1;
            }
        }
    }
    return 0;
}

// 10c45840: drop the instruction that sets the (zero) high word of `leaf` and make it 32-bit
void __fastcall LoI64RemoveHiWordZero(TUPLE* leaf)
{
    SYM* e;

    if (((1 << T_KIND(leaf)) & 6) && leaf->u.reg.sym->def != 0) {
        for (e = leaf->u.reg.sym->base; e; e = e->equivNext) {
            if (e->size == 4 && e->offset == 4) {
                TUPLE* d = e->def;
                d->u.ins.prev->u.h.next = d->u.h.next;
                d->u.h.next->u.ins.prev = d->u.ins.prev;
                TupFree(d);
                break;
            }
        }
    }
    TupChangeLeafType(leaf, (T_TY(leaf) & 0xf000) | 4);
    if (((1 << T_KIND(leaf)) & 6) && leaf->u.reg.sym->def != 0)
        leaf->u.reg.reg = leaf->u.reg.sym;
}

// 10c458d0: 64-bit add / shift whose high words are known: turn it into 32-bit operations
TUPLE* __fastcall LoI64InlineHelper(TUPLE* t)
{
    unsigned op = T_OP(t);
    TUPLE *s, *l, *r;

    switch (op) {
    case OPSHL:
    case OPSHR:
      if (Globopt_flag != 0 && FWvmSafe == 0 &&
        T_KIND(T_SRC(t)->u.h.next) == TK_ICONST && (op != OPSHR || (T_TY(t) & 0xf000) == 0x2000) &&
        (int)T_SRC(t)->u.h.next->u.icon.value < 0x20) {
        TUPLE *olds, *oldd, *d0, *d1, *lo, *hi, *tl, *th, *sh, *low, *high, *mv;
        TY ty;
        olds = T_SRC(t);
        TupUnlinkSrc(t, olds);
        oldd = T_DST(t);
        TupUnlinkDst(t, oldd);
        ty = (T_TY(t) & 0xf004) | 4;
        TupChangeLeafType(T_SRC(t), ty);
        d0 = TupMakeTmpUnary(OP_MOV, ty, olds, TupInsertBefore, t);
        lo = T_DST(d0);
        d1 = TupMakeTmpUnary(OP_MOV, ty, LoI64HiWord(d0, T_SRC(d0), 0, 0), TupInsertBefore, t);
        hi = T_DST(d1);
        if (op == OPSHR) {
            l = TupUseLeaf(lo);
            l->u.h.next = T_SRC(t);
            T_SRC(t) = l;
            TupInsertAfterLeaf(t, l, hi);
            T_OP(t) = 0xcb;                         // shrd
        } else {
            l = TupUseLeaf(hi);
            l->u.h.next = T_SRC(t);
            T_SRC(t) = l;
            TupInsertAfterLeaf(t, l, lo);
            T_OP(t) = 0xca;                         // shld
        }
        T_TY(t) = ty;
        tl = TupMakeTmpReg(ty);
        tl->u.reg.reg = T_SRC(t)->u.reg.sym;
        th = TupMakeTmpReg(ty);
        th->u.reg.reg = T_SRC(t)->u.h.next->u.reg.sym;
        TupAppendDst(t, tl);
        tl->u.reg.sym->def = t;
        TupAppendDst(t, th);
        th->u.reg.sym->def = t;
        sh = TupMakeTmpBinary((op == OPSHR) + 0x2a, ty, th, T_SRC(t)->u.h.next->u.h.next, TupInsertAfter, t);
        T_DST(sh)->u.reg.reg = T_SRC(sh)->u.reg.reg;
        low = T_DST(sh);
        high = tl;
        if (op == OPSHR) {
            low = tl;
            high = T_DST(sh);
        }
        mv = TupMakeUnary(OP_MOV, ty, oldd, low, TupInsertAfter, sh);
        if (((1 << T_KIND(oldd)) & 6) && oldd->u.reg.sym->def != 0) {
            if (oldd->u.reg.sym->base->equivNext == 0)
                oldd->u.reg.sym->def = mv;
            else
                SymSetSyDef(oldd->u.reg.sym, mv);
        }
        r = LoI64HiWord(mv, T_DST(mv), 0, 0);
        mv = TupMakeUnary(OP_MOV, ty, r, high, TupInsertAfter, mv);
        if (((1 << T_KIND(r)) & 6) && r->u.reg.sym->def != 0) {
            if (r->u.reg.sym->base->equivNext == 0)
                r->u.reg.sym->def = mv;
            else
                SymSetSyDef(r->u.reg.sym, mv);
        }
        return mv;
      }
      return 0;
    case OPADD + 2: {
        int unsig = (T_TY(t) & 0xf000) == 0x1000;
        for (s = T_SRC(t); s; s = s->u.h.next)
            if ((T_TY(s) & 0xfff) != 4 && LoI64HiWordZero(s) == 0)
                return 0;
        for (s = T_SRC(t); s; s = s->u.h.next)
            if ((T_TY(s) & 0xfff) != 4) {
                LoI64RemoveHiWordZero(s);
                unsig = 0;
            }
        T_OP(t) = unsig ? 6 : 0x22;
        return t;
    }
    default:
        return 0;
    }
}

// 10c45bd0: 64-bit binary op -> inline halves, or a call to a library helper (_allmul, _aullshr, ...)
TUPLE* __fastcall LoI64BinaryHelper(TUPLE* t)
{
    TUPLE* r = LoI64InlineHelper(t);
    const I64LIBENT* tab;
    int i;
    SSR* lib;
    TUPLE* target;

    if (r != 0)
        return r;

    tab = ((T_TY(t) & 0xf000) == 0x2000) ? LoI64LibU : LoI64LibS;
    for (i = 0; tab[i].op != OPILLEGAL && tab[i].op != (int)T_OP(t); i++)
        ;
    if (tab[i].op != OPILLEGAL) {
        lib = libentry(tab[i].name, 0, 0);
        target = TupMakeUserAddr(lib);
        lib->flags |= 0x10000;
        LoInsArgs(t, 2);
        r = TupChangeToCall(t, OPCALL, target, 0xe);
        if (tab[i].regs[0] != 0) {
            TUPLE* l;
            int k = 0;
            for (l = T_SRC(r)->u.h.next; l; l = l->u.h.next, k++) {
                if (((1 << T_KIND(l)) & 6) && l->u.reg.sym->def != 0) {
                    unsigned sz = (T_TY(l) & 0xfff) < 4 ? (T_TY(l) & 0xfff) : 4;
                    SYM* rs;
                    for (rs = RegSym[tab[i].regs[k]].base; sz * 8 != (unsigned)rs->size || rs->offset != 0; rs = rs->equivNext)
                        ;
                    l->u.reg.reg = rs;
                    T_DST(l->u.reg.sym->def)->u.reg.reg = rs;
                }
            }
        }
        LoLowerArgs(r);
        return r;
    }
    ICE(0x168b);
}

// 10c45d50
TUPLE* __fastcall LoChangeToCall(TUPLE* old, unsigned long opcode, TUPLE* target, unsigned char flags)
{
    TUPLE* c = TupChangeToCall(old, 0xe, target, flags);
    LoAddCallScratchRegs(c);
    return c;
}

// 10c45d70: 64 -> 32 bit conversion: the low word is a plain mov
void __fastcall LoShortenInt64(TUPLE* t)
{
    TUPLE *s, *hi, *d, *se;

    if (RtcConvertCheck(t) == 0) {
        s = T_SRC(t);
        T_OP(t) = OP_MOV;
        if (ISTMPDEF2(s)) {
            hi = LoI64HiWord(t, s, 0, 0);
            if (!(((1 << T_KIND(hi)) & 6) && (d = hi->u.reg.sym->def) != 0 && T_OP(d) == OP_MOV &&
                  T_KIND(T_SRC(d)) == TK_ICONST)) {
                se = TupMakeExcept(OPSIDEEFFECT, T_TY(hi));
                TupAppendSrc(se, hi);
                se->u.h.next = t->u.h.next;
                t->u.h.next = se;
                se->u.ins.prev = t;
                se->u.h.next->u.ins.prev = se;
            } else {
                TupRemove(d);
                if (T_SRC(t)->u.reg.sym->base->equivNext != 0)
                    SymSetSyDef(T_SRC(t)->u.reg.sym, 0);
            }
        }
        SzoRetypeLeaf(T_SRC(t), T_TY(t), 0);
    }
}

// 10c45e50: copy the first n sources of t into temps (before t) so they can be pushed / loaded
__declspec(noinline) TUPLE* __fastcall LoInsArgs(TUPLE* t, int n)
{
    TUPLE *s = T_SRC(t), *next, *tmp = t, *link;
    TUPLE* l;

    for (; n > 0; n--) {
        next = s->u.h.next;
        link = 0;
        if (T_KIND(s) == TK_INDIR &&
            ((s->u.mem.base == 0 || (link = LoFindLinkedAddrReg1(s->u.mem.base, t, 0)) == 0) && s->u.mem.index != 0))
            link = LoFindLinkedAddrReg1(s->u.mem.index, t, 0);
        tmp = TupMakeTmpUnary(OPARG, T_TY(s), s, TupInsertBefore, t);
        if (!((1 << T_KIND(s)) & 0x7e)) {
            int vol = 0;
            if (s->u.h.iflags & 1) {
                for (l = T_SRC(s); l && !vol; l = l->u.h.next)
                    vol = TupHasVolatile(l);
                for (l = T_DST(s); l && !vol; l = l->u.h.next)
                    vol = TupHasVolatile(l);
            }
            if (vol)
                TupVolatilize(tmp, 0);
        } else if ((s->u.leaf.lflags & 0x40)) {
            TupVolatilize(tmp, 0);
        }
        if (((1 << T_KIND(s)) & 0x60) && s->u.mem.base != 0 && TupHasVolatile(s->u.mem.base)) {
            TupVolatilize(tmp, 0);
        }
        if (link) {
            TupAppendDst(tmp, link);
            link->u.reg.sym->def = tmp;
        }
        TupReplaceSrc(t, s, T_DST(tmp));
        s = next;
    }
    return tmp;
}

// 10c45f70: lower a float -> int conversion (OPCONVERT with a float source): fistp / cvttsd2si / __ftol call
TUPLE* __fastcall LoSetFCVTOpcode(TUPLE* t)
{
    TUPLE *src = T_SRC(t), *dst, *k, *loc, *n, *use, *x, *mv, *r, *tv;
    SYM *tmp, *eq;
    TY ty, sty;
    unsigned cls, scls;
    int sseOk = 1, big, isUnsigned, mapx87, inl = 0;
    long long v;

    if (T_KIND(src) == TK_ICONST) {
        if ((T_TY(src) & 0xfff) != 8) {
            // narrow constant converted at compile time
            src->u.leaf.lflags &= ~0x10;
            T_SRC(t) = 0;
            n = const_cvt(src, T_TY(T_DST(t)), 0);
            use = TupFindUseSym(t, T_DST(t)->u.reg.sym, &x);
            TupReplaceSrc(use, x, n);
            T_OP(t) = OPILLEGAL;
            return t;
        }
        // 8-byte constant: store the two halves in a stack temp and use that as the operand
        tmp = SymMakeTmpReg(0x2008);
        v = *(long long*)&src->u.icon.value;
        k = TupAlloc(TK_ICONST);
        T_OP(k) = OPICONST;
        T_TY(k) = 0x1004;
        k->u.icon.value = (int)v;
        eq = SymMakeEquiv(tmp, 0x1004, 4, 0);
        loc = TupAlloc(TK_SYM);
        T_OP(loc) = OPLOCAL;
        T_TY(loc) = 0x1004;
        loc->u.sym.u.sym = eq;
        TupMakeUnary(OP_MOV, 0x1004, loc, k, TupInsertBefore, t);
        v >>= 32;
        k = TupAlloc(TK_ICONST);
        T_OP(k) = OPICONST;
        T_TY(k) = 0x1004;
        k->u.icon.value = (int)v;
        eq = SymMakeEquiv(tmp, 0x1004, 4, 4);
        loc = TupAlloc(TK_SYM);
        T_OP(loc) = OPLOCAL;
        T_TY(loc) = 0x1004;
        loc->u.sym.u.sym = eq;
        TupMakeUnary(OP_MOV, 0x1004, loc, k, TupInsertBefore, t);
        loc = TupAlloc(TK_SYM);
        T_OP(loc) = OPLOCAL;
        T_TY(loc) = tmp->ty;
        loc->u.sym.u.sym = tmp;
        src = TupReplaceSrc(t, src, loc);
    } else if ((1 << T_KIND(src)) & 0x18) {
        // address constant: lea/mov it into a temp first
        sty = T_TY(src);
        tmp = SymMakeTmpReg(sty);
        loc = TupAlloc(TK_SYM);
        T_OP(loc) = OPLOCAL;
        T_TY(loc) = sty;
        loc->u.sym.u.sym = tmp;
        mv = TupMakeUnary(LoMOVorLEAHelper(src, 0), sty, loc, src, TupInsertBefore, t);   // [unverified] operands
        LoLegalizeTuple(mv);
        src = TupReplaceSrc(t, src, loc);
    }

    ty = T_TY(t);
    cls = ty >> 12;
    dst = T_DST(t);
    if (cls == 5 && (T_TY(src) & 0xf000) == 0x5000) {
        // float -> float through the x87 stack: handled as a plain fld/fst
        dst = T_DST(t);
        sty = T_TY(dst);
        if ((sty & 0xfff) < (T_TY(src) & 0xfff)) {
            TUPLE* prev = t->u.h.next;
            big = 0;
            if (T_OP(prev) == OPASSIGN &&
                (T_KIND(T_DST(prev)) != TK_REG || T_DST(prev)->u.reg.sym->kind != SK_TMP || T_DST(prev)->u.reg.sym->def == 0)) {
                if (((1 << T_KIND(T_SRC(prev))) & 6) && dst->u.reg.sym == T_SRC(prev)->u.reg.sym && T_TY(prev) == sty)
                    big = 1;
            }
        } else {
            big = 1;
        }
        if (!ISTMPDEF2(src) && big) {
            T_OP(t) = 0x246;
            TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));        // [unverified] flags dst
            T_TY(t) ^= (T_TY(src) ^ T_TY(t)) & 0xfff;
            return t;
        }
        if (ISTMPDEF2(src) || !big) {
            if (ISTMPDEF2(dst)) {
                if (big) {
                    TupFindUseSym(t, dst->u.reg.sym, &x);
                    x->u.reg.sym = SymMakeEquiv(src->u.reg.sym, T_TY(x), T_TY(x) & 0xfff, 0);
                    x->u.reg.reg = src->u.reg.reg;
                    T_OP(t) = OPILLEGAL;
                    return t;
                }
                tv = TupMakeTmpVar(T_TY(src));
                TupMakeUnary(0x246, T_TY(dst), tv, src, TupInsertBefore, t);
                T_OP(t) = 0x246;
                TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
                TupReplaceSrc(t, src, tv);
                return t;
            }
            T_OP(t) = 0x246;
            TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
            return t;
        }
        T_OP(t) = 0x246;
        TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
        T_TY(t) ^= (T_TY(src) ^ T_TY(t)) & 0xfff;
        return t;
    }

    if (cls == 0xe) {
        // xmm destination
        if (T_KIND(src) == TK_REG && src->u.reg.sym->kind == SK_TMP && src->u.reg.sym->def != 0) {
            tv = TupMakeTmpVar(ty);
            TupMakeUnary(OP_MOV, ty, tv, src, TupInsertBefore, t);
            src = TupReplaceSrc(t, src, tv);
            T_TY(src) = ty;
        } else {
            T_TY(src) = ty;
            if (T_KIND(src) != TK_SYM)
                goto cvt_x;
        }
        src->u.reg.sym = SymMakeEquiv(src->u.reg.sym, ty, ty & 0xfff, 0);
    cvt_x:
        T_OP(t) = ((T_TY(t) & 0xfff) != 4 ? 100 : 0) + 0x125;
        return LoLegalizeTuple(t);
    }
    sty = T_TY(src);
    if ((sty >> 12) == 0xe) {
        // xmm source
        dst = T_DST(t);
        if (T_KIND(dst) == TK_REG && dst->u.reg.sym->kind == SK_TMP && dst->u.reg.sym->def != 0) {
            tv = TupMakeTmpVar(ty);
            mv = TupMakeUnary(OP_MOV, ty, tv, dst, TupInsertBefore, t);
            if (T_DST(t)->u.reg.sym->base->equivNext == 0)
                T_DST(t)->u.reg.sym->def = mv;
            else
                SymSetSyDef(T_DST(t)->u.reg.sym, mv);
            dst = TupReplaceDst(t, T_DST(t), tv);
            T_TY(dst) = sty;
            dst->u.reg.sym = SymMakeEquiv(dst->u.reg.sym, sty, sty & 0xfff, 0);
        } else {
            T_TY(dst) = sty;
            if (T_KIND(T_DST(t)) == TK_SYM)
                T_DST(t)->u.reg.sym = SymMakeEquiv(T_DST(t)->u.reg.sym, sty, sty & 0xfff, 0);
        }
        T_TY(t) = sty;
        T_OP(t) = ((T_TY(t) & 0xfff) != 4 ? 100 : 0) + 0x125;
        return LoLegalizeTuple(t);
    }

    // int destination from an x87 float: fistp, or an __ftol call
    isUnsigned = (sty >> 12) == 1;
    mapx87 = (Module->flags44c & 0x2000000) != 0;
    if (cls != 5) {
        if ((ty & 0xfff) < 5) {
            sseOk = 1;
            if (cls == 2 && (sseOk = 0, Speed != 0) && !mapx87)
                inl = 1;
        } else {
            sseOk = 0;
        }
        if ((isUnsigned == 0) && (cls != 5)) {
            if ((ty & 0xfff) > 4) {
                // 64-bit result: build it by hand with fistp [unverified]
                if (!ISTMPDEF2(src)) {
                    n = TupMakeTmpUnary(OP_MOV, sty & 0xfff, src, TupInsertBefore, t);
                    TupCopy(T_DST(n));
                    LoMapI64(n);
                }
                tv = TupMakeTmpVar(0x2008);
                mv = TupMakeUnary(0x246, 0x2008, tv, src, TupInsertBefore, t);
                LoMapI64(mv);
                T_OP(t) = 0x45;
                TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
                return t;
            }
            if (Globopt_flag != 0 && FWvmSafe == 0) {
                // __ftol as an intrinsic call (0x6f6)
                if (!ISTMPDEF2(src)) {
                    n = TupMakeTmpUnary(OP_MOV, sty & 0xfff, src, TupInsertBefore, t);
                    TupReplaceSrc(t, src, T_DST(n));
                }
                T_OP(t) = 0x298;
                k = TupMakeIntConst(0x6f6, 0);
                k->u.h.next = T_SRC(t);
                T_SRC(t) = k;
                k->u.leaf.lflags |= 0x10;
                tv = TupMakeTmpVar(0x1004);
                tv->u.leaf.lflags |= 0x40;
                TupAppendDst(t, tv);
                TupVolatilize(t, 1);
                TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
                if (PogoFlag != 0)
                    FPogoAnyLateIntrinsics = 1;
                return t;
            }
        }
        src = T_SRC(t);
        if (ISTMPDEF2(src)) {
            if (isUnsigned == 0) {
                sty = T_TY(T_SRC(t)) & 0xf008 | 8;
                ty = T_TY(T_SRC(t)) & 0xf004 | 4;
                tmp = SymMakeTmpReg(0);
                eq = SymMakeEquiv(tmp, ty, 0, 0);
                goto build;
            }
            sty = T_TY(T_SRC(t));
            tmp = SymMakeTmpReg(sty);
            eq = tmp;
            ty = sty;
        } else {
            if (isUnsigned != 0 || (T_TY(src) & 0xfff) > 4) {
                T_OP(t) = 0x247;
                goto setflags;
            }
            LoForceSrc(t, src, 0);
            sty = T_TY(T_SRC(t)) & 0xf008 | 8;
            ty = T_TY(T_SRC(t)) & 0xf004 | 4;
            tmp = SymMakeTmpReg(0);
            eq = SymMakeEquiv(tmp, ty, 0, 0);
        }
    build:
        loc = TupMakeSym(OPLOCAL, ty, eq);
        mv = TupMakeUnary(0x247, ty, loc, T_SRC(t), TupInsertBefore, t);
        if ((ty & 0xfff) == 8)
            LoMapI64(mv);
        if (isUnsigned == 0) {
            k = TupMakeIntConst(0x2004, 0);
            loc = TupMakeSym(OPLOCAL, 0x2004, SymMakeEquiv(eq, 0x2004, 0, 4));
            mv = TupMakeUnary(OP_MOV, 0x2004, loc, k, TupInsertBefore, t);
        }
        n = TupMakeSym(OPLOCAL, sty, tmp);
        TupReplaceSrc(t, T_SRC(t), n);
        T_OP(t) = 0x247;
        TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
        return mv;
    }

    // float -> int through a library call
    {
        TUPLE* sv = src;
        if (inl && ISTMPDEF2(T_SRC(t)))
            return LoInlineFtol(t);         // [unverified] argument
        if (!ISTMPDEF2(sv))
            LoForceSrc(t, sv, 0);
        if (mapx87 && T_TY(t) != 0x2008) {
            // mapped x87: go through a stack temp, st(0) pop
            SYM* s1 = SymMakeTmpReg(0);
            TUPLE *a = TupMakeSym(OPLOCAL, T_TY(T_DST(t)), s1);
            SYM* s2 = SymMakeEquiv(s1, T_TY(T_DST(t)), T_TY(T_DST(t)) & 0xfff, 0);
            TUPLE* b = TupMakeSym(OPLOCAL, T_TY(T_DST(t)), s2);
            a->u.leaf.lflags2 |= 8;
            b->u.leaf.lflags2 |= 8;
            mv = TupMakeUnary(0x247, T_TY(T_DST(t)), a, T_SRC(t), TupInsertBefore, t);
            n = TupMakeUnary(OPASSIGN, T_TY(b), T_DST(t), b, TupInsertAfter, mv);
            if (((1 << T_KIND(T_DST(n))) & 6) && T_DST(n)->u.reg.sym->def != 0) {
                if (T_DST(n)->u.reg.sym->base->equivNext == 0)
                    T_DST(n)->u.reg.sym->def = n;
                else
                    SymSetSyDef(T_DST(n)->u.reg.sym, n);
            }
            T_DST(t) = 0;
            TupRemove(t);
            return n->u.ins.prev;
        }
        if (!(Module->flags44c & 0x4000000)) {
            const char* name;
            TUPLE *call, *sx;
            if (sseOk == 0)
                name = "__ftol2";
            else
                name = (RAW8(CurFunc, 0x1e) & 1) ? "__ftol2_sse_excpt" : "__ftol2_sse";
            SsrFtol2 = libentry(name, 0, 0);
            k = TupMakeUserAddr(SsrFtol2);
            RAW32(k->u.sym.u.sym, 0x20) |= 0x10000;
            LoInsArgs(t, 0);
            t = LoChangeToCall(t, 0, k, 0);
            sx = T_SRC(t);
            // an exception-side-effect tuple after the call and a retyped st(0) dst
            n = TupMakeExcept(0x2d9, 0x5008);
            r = TupMakeTmpReg(0x5008);
            TupAppendDst(n, r);
            r->u.reg.sym->def = n;
            n->u.ins.prev = t->u.ins.prev;
            t->u.ins.prev = n;
            n->u.h.next = t;
            n->u.ins.prev->u.h.next = n;
            TupAppendSrc(t, n);
            if (T_KIND(sx) != TK_REG || sx->u.reg.reg->kind != SK_REG || !(RegAttrib[sx->u.reg.reg->key] & 0x30)) {
                sx->u.reg.reg = &RegSym[0x1f];
            }
            r->u.reg.reg = &RegSym[0x20];
            for (x = T_DST(t); x; x = x->u.h.next) {
                if (T_KIND(x) == TK_REGSET) {
                    SbvSetBit(x->u.set.value, 0);
                    SbvSetBit(x->u.set.value, 0);
                    break;
                }
            }
            return t;
        }
        libentry("__ftol", 0, 0);
        k = TupMakeUserAddr(0);
        RAW32(k->u.sym.u.sym, 0x20) |= 0x10000;
        return LoChangeToCall(t, 0, k, 0);
    }
setflags:
    TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
    T_TY(t) ^= (T_TY(src) ^ T_TY(t)) & 0xfff;
    return t;
}

// 10c46c70: map one IL opcode to a machine opcode (the big switch of the lowering pass); returns the tuple to continue with
TUPLE* __fastcall LoSetOpcode(TUPLE* t)
{
    PROBEINFO* pi;
    TUPLE* piStart;
    TUPLE *src = T_SRC(t), *dst = T_DST(t), *n, *k, *x, *use, *mv, *ex, *l, *cp;
    TY ty = T_TY(t), ty2;
    unsigned cls = ty >> 12, sz = ty & 0xfff, v;
    int isFlt, op, r, m;
    SYM *s, *e;

    // does the instruction work on x87 floats (the opcode's dope says so, or a float operand)?
    isFlt = (t->u.h.iflags & 1) &&
            ((ty & 0xf000) == 0x5000 ||
             ((T_OP(t) != 0 && T_OP(t) <= 0x272 && (Opcode_dope[T_OP(t)] & 1)) ||
              (src != 0 && (T_TY(src) & 0xf000) == 0x5000)));

    switch (T_OP(t)) {
    case OPASSIGN: case 0x28f: case 0x290:
        if (FWvmManagedNative != 0 && Wvm_flag == 0 && (char)t->u.h.iflags < 0 && T_KIND(dst) == TK_INDIR) {
            T_OP(t) = 0x1e3;
            if (T_KIND(src) != TK_REG || src->u.reg.sym->kind != SK_TMP || src->u.reg.sym->def == 0) {
                src = LoForceSrc(t, src, 0);
                src->u.reg.sym->fl6 |= 0x40;            // [unverified] flag byte at sym+6
                LoFixIndirections(t);
            }
            ex = TupMakeExcept(OPSIDEEFFECT, 0x1004);
            ex->u.ins.prev = t->u.ins.prev;
            t->u.ins.prev = ex;
            ex->u.h.next = t;
            ex->u.ins.prev->u.h.next = ex;
            n = TupMakeTmpReg(0x1004);
            n->u.reg.reg = &RegSym[3];
            TupAppendDst(t, TupMakePhysReg(3, 0x1004));
            TupAppendSrc(t, n);
            TupAppendDst(ex, n);
            n->u.reg.sym->def = ex;
            return t;
        }
        if (!XMMCLS(cls)) {
            T_OP(t) = LoMOVorLEAHelper(t, 6);
            return t;
        }
        x = ((1 << T_KIND(src)) & 0x60) ? src : dst;
        v = (T_KIND(x) == TK_INDIR) ? (unsigned)x->u.mem.align << 3 : sz;      // [unverified] alignment from the INDIR
        if (sz <= v)
            T_OP(t) = LoMoveOpcode(ty);
        else
            T_OP(t) = LoUnalignedMoveOpcode(ty);
        return t;
    case OPCONVERT:
        if (sz == 0x10) {
            LoFixIndirections(t);
            LoXmmxConvert(t);
            return t;
        }
        if (cls == 0xe || (T_TY(src) & 0xf000) == 0xe000) {
            LoFixIndirections(t);
            if (!X87MAPPED || ((T_TY(dst) & 0xf000) != 0x5000 && (T_TY(T_SRC(t)) & 0xf000) != 0x5000))
                return LoXmmdConvert(t);
        } else {
            unsigned sc;
            if (cls == 0xd || cls == 0xf || (sc = T_TY(src) >> 12) == 0xd || sc == 0xe || sc == 0xf) {
                T_OP(t) = ((T_TY(src) & 0xfff) != 4) + 0x1fc;
                return t;
            }
            if ((T_TY(dst) & 0xf000) == 0x5000 && ((1 << T_KIND(src)) & 6) && src->u.reg.sym->def != 0) {
                TUPLE* d = src->u.reg.sym->def;
                TY dty = T_TY(d);
                if (((1 << (dty >> 12)) & 0x1e) && (dty & 0xf000) == 0x2000 && (dty & 0xfff) == 4 &&
                    T_OP(d) == OP_AND && T_KIND(T_SRC(d)) == TK_ICONST && (T_TY(T_SRC(d)) & 0xf000) == 0x2000) {
                    u32 m = (u32)T_SRC(d)->u.icon.value;
                    if ((m == 0xff || m == 0xffff) && T_SRC(d)->u.icon.value >> 32 == 0)
                        T_TY(src) = 0x1004;
                }
            }
            if (!X87MAPPED || ((T_TY(dst) & 0xf000) != 0x5000 && (T_TY(T_SRC(t)) & 0xf000) != 0x5000)) {
                if (RtcConvertCheck(t) != 0)
                    return t;
                src = T_SRC(t);
                if (!((1 << T_KIND(src)) & 0x380)) {
                    unsigned ssz = T_TY(src) & 0xfff;
                    if ((T_TY(src) & 0xf000) != 0x2000)
                        T_OP(t) = (ssz != 1) + 0xc4;
                    else
                        T_OP(t) = (ssz != 1) + 0xc2;
                    return t;
                }
                T_OP(t) = OP_MOV;
                const_cvt(src, T_TY(t), t);
                return t;
            }
        }
        return LoSetFCVTOpcode(t);
    case 0x292:
        T_OP(t) = 0x24;
        return t;
    case 0x293:                                 // negate
        if ((ty & 0xf000) == 0xe000) {
            n = TupUseLeaf(TupMakeFloatConst(ty, (const u32*)&Flnegzero));      // the sign bit
            n->u.h.next = T_SRC(t);
            T_SRC(t) = n;
            T_OP(t) = (sz != 4 ? 0x34 : 0) + 0x233;
            return t;
        }
        if (!X87MAPPED || !isFlt) {
            T_OP(t) = 0x23;
            return t;
        }
        T_OP(t) = 0x77;
        goto flags_dst;
    case OPPAREN:
        if ((ty & 0xf000) == 0xe000) {
            T_OP(t) = (sz != 4 ? 100 : 0) + 0x125;
            return t;
        }
        break;
    case 0x29e:                                // 0x29e: structure assign
        if ((ty == 0x6001 || ty == 0x6002 || ty == 0x6004 || ty == 0x6008) && Wvm_flag == 0) {
            TupChangeMbOpToOp(t, 0);
            LoMapToMachine(t);
            return t;
        }
        x = T_DST(t);
        if (T_KIND(x) == TK_SYM) {
            s = x->u.sym.u.sym;
            if (s->kind != SK_TMP || s->def == 0) {
                if (s->kind == SK_TMP)
                    SymPromoteTmpvar(s, 1);
                if (s->def == 0) {
                    if (s->base->equivNext == 0)
                        s->base->fl5 |= 2;
                    else
                        SymSetAddrTaken(s);
                }
            }
        }
        x = T_SRC(t);
        if (T_KIND(x) == TK_SYM) {
            s = x->u.sym.u.sym;
            if (s->kind != SK_TMP || s->def == 0) {
                if (s->kind == SK_TMP)
                    SymPromoteTmpvar(s, 1);
                if (s->def == 0) {
                    if (s->base->equivNext == 0)
                        s->base->fl5 |= 2;
                    else
                        SymSetAddrTaken(s);
                }
            }
        }
        return CgiStructOp(t);
    case 0x2a1:                                 // call-like op with a returned register
        if (XMMCLS(cls))
            r = (sz < 9) ? (sz != 8) * 8 + 100 : 0x54;
        else if (cls == 0xc)
            r = 0x4c;
        else if (!X87MAPPED || cls != 5) {
            SYM* e;
            for (e = RegSym[1].base; sz * 8 != (unsigned)e->size || e->offset != 0; e = e->equivNext)
                ;
            r = e->key;
        } else
            r = 0x1f;
        FUNC_F48(Function) = r;
        n = TupMakePhysRegTmpReg(r, ty);
        mv = TupMakeUnary(LoMoveOpcode(ty), ty, n, T_SRC(t), TupInsertAfter, t);
        T_DST(mv)->u.reg.sym->def = mv;
        ex = mv->u.h.next;
        if (ex == 0 || T_OP(ex) != OPSIDEEFFECT) {
            ex = TupMakeExcept(OPSIDEEFFECT, ty);
            ex->u.h.next = mv->u.h.next;
            mv->u.h.next = ex;
            ex->u.ins.prev = mv;
            ex->u.h.next->u.ins.prev = ex;
        }
        TupAppendSrc(ex, TupCopy(T_DST(mv)));
        RAW8(ex, 0x30) |= 4;
        TupTransferSymsets(ex, t);
        for (l = T_DST(t); l; l = l->u.h.next) {
            TupAppendDst(mv, l);
            if (T_KIND(l) == TK_REG && l->u.reg.sym->kind == SK_TMP && l->u.reg.sym->def != 0)
                l->u.reg.sym->def = mv;
        }
        TupRemove(t);
        return mv;
    case OPADD:
        if (cls == 0xf) { T_OP(t) = 0x262; return t; }
        if (cls == 0xe) { T_OP(t) = (sz != 4 ? 0x26 : 0) + 0x223; return t; }
        if (!X87MAPPED || !isFlt) { T_OP(t) = 0x2d; return t; }
        T_OP(t) = 0x45;
        goto flags_dst;
    case 0x2a6:                                 // sub
        if (cls == 0xf) { T_OP(t) = 0x263; return t; }
        if (cls == 0xe) { T_OP(t) = (sz != 4 ? 0x34 : 0) + 0x233; return t; }
        if (!X87MAPPED || !isFlt) { T_OP(t) = 0x32; return t; }
        T_OP(t) = 0x47;
        goto flags_dst;
    case 0x2a7:                                 // mul
        if ((ty & 0xf000) == 0xe000) {
            T_OP(t) = (sz != 4 ? 0x36 : 0) + 0x22b;
            return t;
        }
        if (!X87MAPPED || !isFlt) {
            TUPLE* c = T_SRC(t)->u.h.next;      // second operand
            if (T_KIND(c) == TK_ICONST && (int)(c->u.icon.value >> 32) >= 0 &&
                (c->u.icon.value > 0) && ((u32)c->u.icon.value & ((u32)c->u.icon.value - 1)) == 0 &&
                (c->u.icon.value >> 32) == 0) {
                c->u.icon.value = Log2Floor((u32)c->u.icon.value);
                T_OP(t) = 0x2a;
                return t;
            }
            T_OP(t) = (sz > 1 ? 0xbb : 0) + 6;
            return t;
        }
        T_OP(t) = 0x46;
        goto flags_dst;
    case 0x2a8:                                 // high multiply
        k = LoForceSrc(t, T_SRC(t)->u.h.next, 0);
        LoFixIndirections(t);
        TupReplaceSrc(t, T_SRC(t)->u.h.next, k);
        x = T_DST(t);
        n = TupMakePhysRegTmpReg(1, T_TY(x));
        mv = TupMakeUnary(OP_MOV, T_TY(x), x, n, TupInsertAfter, t);       // [unverified] operands
        if (((1 << T_KIND(x)) & 6) && x->u.reg.sym->def != 0)
            x->u.reg.sym->def = mv;
        TupReplaceDst(t, x, n);
        n->u.reg.sym->def = t;
        TupAppendDst(t, TupMakePhysReg(9, T_TY(t)));
        T_OP(t) = ((T_TY(t) & 0xf000) != 0x2000 ? -0x1c : 0) + 0x22;
        return t;
    case OPSHL:
        if ((ty & 0xf000) != 0xf000) {
            T_OP(t) = 0x2a;
            LoRetypeShiftCount(t);
            return t;
        }
        T_OP(t) = 0x210;
        return t;
    case OPAND:
        if (cls == 0xf) { T_OP(t) = 0xec; return t; }
        if (cls != 0xe) { T_OP(t) = 0x2e; return t; }
        if (sz == 8) { T_OP(t) = 0x164; return t; }
        if (sz == 4) { T_OP(t) = 0x10e; return t; }
        break;
    case OPOR:
        if (cls == 0xf) { T_OP(t) = 0xf3; return t; }
        if (cls != 0xe) { T_OP(t) = 0x30; return t; }
        if (sz == 8) { T_OP(t) = 0x18d; return t; }
        if (sz == 4) { T_OP(t) = 0x135; return t; }
        break;
    case 0x2ac:                                 // xor
        T_OP(t) = ((ty & 0xf000) != 0xf000 ? -0xc8 : 0) + 0xfc;
        return t;
    case OPDIV: case 0x2af:
        if (T_KIND(T_SRC(t)->u.h.next) == TK_FCONST && _FMcompare(T_SRC(t)->u.h.next->u.fcon.value, 1, &Flzero) != 0)
            warning(3, 0x2d3);
        if ((ty & 0xf000) == 0xe000) {
            T_OP(t) = (sz != 4 ? 0x36 : 0) + 0x225;
            return t;
        }
        if (!X87MAPPED || !isFlt) {
            LoDivide(t);
            return t;
        }
        T_OP(t) = 0x49;
    flags_dst:
        TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
        return t;
    case OPREM:
        LoRemainder(t);
        return t;
    case OPSHR:
        if (cls != 0xf) {
            T_OP(t) = (cls == 2) * 2 + 0x29;
            LoRetypeShiftCount(t);
            return t;
        }
        T_OP(t) = 0x215;
        return t;
    case OPCMP:
        if ((ty & 0xf000) == 0xe000) {
            LoXmmCmp(t);
            return t;
        }
        if (X87MAPPED && isFlt) {
            use = TupFindUseSym(t, dst->u.reg.sym, &x);
            RAW8(use, 10) = ((TupCCUnsigned[RAW8(use, 10) & 0xf] ^ RAW8(use, 10)) & 0xf) ^ RAW8(use, 10);
            m = RAW8(use, 10) & 0xf;
            if (m == 1 || m == 2) {
                FPMNeedToStoreCmp(t);
                T_OP(t) = 0xd1;
            } else
                T_OP(t) = 0x5c;
            n = TupMakePhysRegTmpReg(0x75, 0x9000);
            n->u.reg.sym->def = t;
            TupMakeTmpUnary(OP_MOV, 0x9000, T_SRC(t), TupInsertBefore, t);       // [unverified]
            mv = TupMakeUnary(OP_MOV, 0x9000, n, T_DST(t), TupInsertAfter, t);   // [unverified]
            TupReplaceDst(t, T_DST(t), n);
            LoForceDst(t, 0);
            T_DST(T_DST(mv)->u.reg.sym->def)->u.reg.sym->def = mv;
            return t;
        }
        T_OP(t) = 0x2f;
        return t;
    case 0x2be:                                 // call
        T_OP(t) = 0xe;
        if (isFlt && X87MAPPED) {
            TUPLE *tgt = T_SRC(t), *rv = T_DST(t);
            int knownTarget = 0;
            if (T_KIND(tgt) == TK_CODEADDR && RAW8(tgt->u.sym.u.ssr, 0x30) == 4 &&
                (RAW32(tgt->u.sym.u.ssr, 0x37) & 0x4000) && (RAW8(tgt->u.sym.u.ssr, 0x8e) & 0x10))
                knownTarget = 1;
            if (rv != 0 && ((1 << T_KIND(rv)) & 6) && (T_TY(rv) & 0xf000) == 0x5000) {
                if (knownTarget) {
                    // the callee returns the value in xmm0: copy it into the x87 stack
                    SYM* xr = (T_TY(rv) & 0xfff) != 8 ? &RegSym[108] : &RegSym[100];
                    TY nty = (T_TY(t) & 0xfff) | 0xe000;
                    rv->u.reg.reg = xr;
                    use = TupFindUseSym(t, T_DST(t)->u.reg.sym, &x);
                    x->u.reg.reg = xr;
                    n = TupMakeTmpUnary(0x246, nty, x, TupInsertBefore, use);        // [unverified]
                    TupReplaceSrc(use, x, T_DST(n));
                    T_TY(t) = nty;
                    T_TY(rv) = nty;
                    rv->u.reg.sym->ty = nty;
                    T_TY(T_SRC(n)) = nty;
                    for (l = T_DST(t); l; l = l->u.h.next)
                        if (T_KIND(l) == TK_REGSET) {
                            SbvClrBit((SBV*)l->u.set.value, 0x54);
                            break;
                        }
                    tgt->u.sym.u.ssr->sym->fl5 |= 0;     // [unverified]
                    RAW32(tgt->u.sym.u.ssr, 0x48) = 100;
                } else if (T_KIND(rv) != TK_REG || rv->u.reg.sym->kind != SK_REG || !(RegAttrib[rv->u.reg.reg->key] & 0x30)) {
                    LoForceDst(t, &RegSym[0x1f]);
                    for (l = T_DST(t); l; l = l->u.h.next)
                        if (T_KIND(l) == TK_REGSET) {
                            SbvClrBit((SBV*)l->u.set.value, 0x1f);
                            break;
                        }
                    if (T_KIND(tgt) == TK_CODEADDR)
                        RAW32(tgt->u.sym.u.ssr, 0x48) = 0x1f;
                }
            }
        }
        if (RAW8(t, 0x3f) & 0x10) {
            ex = TupAlloc(TK_PRAGMA);
            ex->u.h.iflags |= 1;
            T_OP(ex) = 0x2cc;
            T_TY(ex) = 0x500a;
            *(u16*)((char*)ex + 0x30) = 0x6e6;
            TupAppendSrcInstrMemRefRegs(ex);
            ex->u.h.next = t->u.h.next;
            t->u.h.next = ex;
            ex->u.ins.prev = t;
            ex->u.h.next->u.ins.prev = ex;
            ex->u.ins.line = LineOffset;
            return t;
        }
        break;
    case 0x2bf:                                 // conditional branch
        {
            TUPLE* sl = T_SRC(t);                 // the compare's result flags leaf
            if (sl->u.reg.sym->kind == SK_TMP && (use = sl->u.reg.sym->def) != 0 && (T_TY(use) & 0xf000) == 0x2000)
                RAW8(t, 10) = ((TupCCUnsigned[RAW8(t, 10) & 0xf] ^ RAW8(t, 10)) & 0xf) ^ RAW8(t, 10);
        }
        T_OP(t) = 0xf;
        return t;
    case 0x2c0:
        T_OP(t) = 0x10;
        return t;
    case 0x2c1:                                 // return/ret: add a side-effect marker with the esp dst
        ex = TupMakeExcept(OPSIDEEFFECT, 0x1004);
        ex->u.ins.prev = t->u.ins.prev;
        t->u.ins.prev = ex;
        ex->u.h.next = t;
        ex->u.ins.prev->u.h.next = ex;
        TupAppendDst(ex, TupMakePhysReg(5, 0x1004));
        break;
    case OPSWITCH:
        if (RAW8(t, 0x3c) & 1)
            return SwMdLowerSubSwitch(t);
        if (SwMdTwoLevelJumpTable(t) != 0) {
            TUPLE* idx = T_SRC(t);
            SSR_LABEL* lab = newlabel();
            n = TupMakeLabel(lab);
            RAW32(t, 0x38) = (u32)n;
            RAW8(RAW32(n, 0x24), 0x31) = 2;
            if ((1 << T_KIND(idx)) & 0x60) {
                n = TupMakeTmpUnary(OP_MOV, T_TY(idx), idx, TupInsertBefore, t);
                idx = T_DST(n);
            }
            if ((T_TY(idx) & 0xfff) < 4) {
                mv = TupMakeTmpUnary(OPCONVERT, 0x1004, idx, TupInsertBefore, t);
                idx = T_DST(mv);
                LoLowerTuple(mv);
            }
            s = SymMakeUserVar(0);
            n = TupMakeIndir(0x27e, 0x1004, s, 0, 0, 0, 5, 0xff);        // [unverified] operands
            mv = TupMakeTmpUnary(OP_MOV, 0x1004, n, TupInsertBefore, t);
            T_TY(t) = 0x1004;
            TupReplaceSrc(t, T_SRC(t), T_DST(mv));
            LoLowerTuple(mv);
            return t;
        }
        break;
    case 0x2cb:
        return QuestionLower(t);
    case 0x2cc:                                 // intrinsic call
        if (PogoFlag != 0)
            piStart = PogoProbeIntrinsicFuncPre(&pi, t);
        t = gen_intrin(t, 1);
        if (PogoFlag != 0) {
            PogoProbeIntrinsicFunc(t, piStart, pi);
            return t;
        }
        break;
    case 0x2cf: case 0x2d0: case 0x2d1: case 0x2d3: case 0x2d4: case 0x2d5: case 0x2d6: case 0x2d7:
        return gen_seh(t);
    case 0x2dc:
        use = TupFindUseSym(t, T_DST(t)->u.reg.sym, &x);
        TupRemoveSrc(use, x);
        TupReplaceDst(t, T_DST(t), EhgStateUpdateDst(T_TY(t)));
        T_OP(t) = 0x2e3;
        return LoMapToMachine(t);
    case 0x2e0:
        return gen_ehtrycatch(t);
    case 0x2e2:
        TupMakeIntConst(0, 0);
        n = TupMakeReturn(0, 0, 0, 0, 0, 0);       // [unverified] operands
        TupRemove(*(TUPLE**)n);
        return n;
    case 0x2e3:
        if (RAW32(Function, 0xac) & 0x140000) {
            for (x = TupFindNextInstrBB(t); x != 0; x = TupFindNextInstrBB(x)) {
                if (T_OP(x) != 0x2db && T_OP(x) != OPSIDEEFFECT)
                    break;
            }
            if (x != 0 && T_OP(x) == 0x2e3) {
                if (T_TY(t) != T_TY(x) && (T_TY(x) & 0xfff) < (T_TY(t) & 0xfff)) {
                    i64 mx;
                    TupChangeLeafType(T_SRC(x), T_TY(t));
                    TupChangeLeafType(T_SRC(t), T_TY(t));
                    mx = TyMaxInt(T_TY(x));
                    T_SRC(x)->u.icon.value |= ~mx & T_SRC(t)->u.icon.value;
                    T_TY(x) = T_TY(t);
                }
                for (l = T_SRC(t); l; l = l->u.h.next)
                    if (T_KIND(l) == TK_SYMSET)
                        TupAppendSrcSymSet(x, l->u.set.value);
                for (l = T_DST(t); l; l = l->u.h.next)
                    if (T_KIND(l) == TK_SYMSET)
                        TupAppendDstSymSet(x, l->u.set.value);
                T_OP(t) = OPILLEGAL;
                return t;
            }
            mv = TupMakeUnary(OP_MOV, T_TY(t), 0, T_SRC(t), TupInsertBefore, t);
            *(TUPLE**)T_DST(mv) = *(TUPLE**)T_DST(t);
            T_DST(t) = 0;
            *(TUPLE**)T_SRC(mv) = *(TUPLE**)T_SRC(t);
            T_SRC(t) = 0;
            TupRemove(t);
            return mv;
        }
        T_OP(t) = OPILLEGAL;
        return t;
    case 0x2ef:
        TupFreeList(t);
        T_OP(t) = OPILLEGAL;
        return t;
    }
    return t;
}

// 10c48160: SSE compare: pick the comisd/ucomisd form and fix up the branch condition
void __fastcall LoXmmCmp(TUPLE* t)
{
    TUPLE *use, *cond, *tmp, *k, *r, *s0, *s1;
    unsigned cc;
    SYM* s;
    unsigned n, bits;

    T_DST(t)->u.reg.reg = &RegSym[117];
    use = TupFindUseSym(t, T_DST(t)->u.reg.sym, 0);
    cc = CCPTupCondcode(use);
    if (!(Module->flags454 & 0x10)) {
        CCPChangeCC(use, TupCCUnsigned[cc & 0xff]);
        return;
    }
    if (TupCCUnsigned[cc & 0xff] != 0 && TupCCUnsigned[cc & 0xff] < 3) {
        T_OP(t) = ((T_TY(t) & 0xfff) != 4 ? 0x5c : 0) + 0x13d;
        cond = T_SRC(use)->u.h.next;
        tmp = TupMakeTmpUnary(0xa6, 0x9000, cond, TupInsertAfter, t);
        T_SRC(tmp)->u.reg.reg = &RegSym[117];
        T_DST(tmp)->u.reg.reg = &RegSym[21];
        s = SymAlloc(SK_TMP);
        s->ty = 0x9000;
        s->size = 0;
        s->kind = SK_TMP;
        s->base = s;
        for (n = 4, bits = 0; n != 0; n >>= 1)
            bits++;
        s->alignCode = (u8)(bits + 1);
        r = TupAlloc(TK_REG);
        r->u.reg.sym = s;
        T_OP(r) = OPREG;
        T_TY(r) = 0x9000;
        r->u.reg.reg = &RegSym[117];
        k = TupMakeIntConst(0x1004, 0);                     // [unverified] constant
        s->def = TupMakeBinary(OP_AND, 0x9000, r, T_DST(tmp), k, TupInsertAfter, tmp);
        TupReplaceSrc(use, cond, r);
        CCPChangeCC(use, 0xd + (TupCCUnsigned[cc & 0xff] == 1));
        return;
    }
    T_OP(t) = ((T_TY(t) & 0xfff) != 4 ? 0x57 : 0) + 0x111;
    if (T_TY(use) & 0x100) {
        switch (cc) {
        case 7: case 9: goto swap_srcs;
        case 8: case 10: break;
        }
    } else {
        switch (cc) {
        case 7: case 9: break;
        case 8: case 10: goto swap_srcs;
        }
    }
    CCPChangeCC(use, cc);
    return;
swap_srcs:
    s0 = T_SRC(t);
    s1 = s0->u.h.next;
    T_SRC(t) = s1;
    s0->u.h.next = s1->u.h.next;
    s1->u.h.next = s0;
    CCPChangeCC(use, TupCCReverse[cc & 0xff]);
}

// 10c48340: convert between float / int types with SSE2
TUPLE* __fastcall LoXmmdConvert(TUPLE* t)
{
    TUPLE* src = T_SRC(t);
    TY dty = T_TY(t), sty = T_TY(src);
    TUPLE *r, *mv, *tmp;

    if ((1 << T_KIND(src)) & 0x380) {                      // constant source
        TY cty;
        if ((dty & 0xf000) == 0xe000)
            cty = (dty & 0xfff) | 0x5000;
        else {
            cty = (sty & 0xfff) | 0x5000;
            T_TY(src) = cty;
        }
        r = const_cvt(src, cty, t);
        if (r != 0) {
            T_TY(r) = dty;
            T_OP(t) = LoMoveOpcode(dty);
            return t;
        }
        if ((sty & 0xf000) == 0xe000)
            T_TY(src) = sty;
    }
    if ((1 << (dty >> 12)) & 0x1e) {                       // dst is an integer: float -> int
        if ((dty & 0xfff) < 4) {                           // widen the destination to 32 bits
            TY nt = (dty & 0xf004) | 4;
            SYM *tm = SymMakeTmpReg(dty), *ex = SymMakeEquiv(tm, dty, dty & 0xfff, 0);
            TUPLE *d1 = TupAlloc(TK_REG), *d2;
            T_OP(d1) = OPREG;
            T_TY(d1) = dty;
            d1->u.reg.sym = ex;
            d1->u.reg.reg = tm;
            mv = TupMakeUnary(OP_MOV, dty, d1, T_DST(t), TupInsertAfter, t);        // [unverified]
            d2 = TupAlloc(TK_REG);
            T_OP(d2) = OPREG;
            T_TY(d2) = nt;
            d2->u.reg.sym = tm;
            d2->u.reg.reg = tm;
            TupReplaceDst(t, T_DST(t), d2);
            if (tm->base->equivNext == 0)
                tm->def = t;
            else
                SymSetSyDef(tm, t);
            T_TY(t) = nt;
            if (((1 << T_KIND(T_DST(mv))) & 6) && T_DST(mv)->u.reg.sym->def != 0) {
                if (T_DST(mv)->u.reg.sym->base->equivNext == 0)
                    T_DST(mv)->u.reg.sym->def = mv;
                else
                    SymSetSyDef(T_DST(mv)->u.reg.sym, mv);
            }
        }
        if (Module->flags44c & MODFLAG_QIFIST)
            T_OP(t) = ((sty & 0xfff) != 4 ? 0x5b : 0) + 0x116;     // cvttss2si / cvttsd2si
        else
            T_OP(t) = ((sty & 0xfff) != 4 ? 0x61 : 0) + 0x117;
        return t;
    }
    if ((1 << (sty >> 12)) & 0x1e) {                       // src is an integer: int -> float
        T_OP(t) = ((dty & 0xfff) != 4 ? 0x5e : 0) + 0x115;             // cvtsi2ss / cvtsi2sd
        if ((sty & 0xf000) == 0x2000) {                    // unsigned: add 2^32 when negative
            TUPLE *tv = TupMakeTmpVar(sty), *lab, *cmp, *br, *add, *fc;
            SSR_LABEL* sl;
            mv = TupMakeUnary(OP_MOV, sty, tv, src, TupInsertBefore, t);
            LoLegalizeTuple(mv);
            TupReplaceSrc(t, src, tv);
            sl = newlabel();
            lab = TupAlloc(TK_LABEL);
            lab->u.label.i.x24.label = sl;
            T_OP(lab) = OPLABEL;
            sl->tuple = lab;
            lab->u.ins.line = 0;
            tmp = TupMakeTmpReg(0x1004);
            tmp->u.reg.reg = &RegSym[117];
            cmp = TupMakeBinary(OP_TEST, 0x2004, tmp, tv, tv, TupInsertAfter, mv);
            tmp->u.reg.sym->def = cmp;
            br = TupMakeBranch(0xf, CC_GE, lab, tmp, cmp, TupInsertAfter, cmp);
            fc = TupMakeFloatConst(dty, 0);
            add = TupMakeBinary(((dty & 0xfff) != 4 ? 0x26 : 0) + 0x223, dty, T_DST(t), T_DST(t), fc,
                                TupInsertAfter, br);
            lab->u.h.next = add->u.h.next;
            add->u.h.next = lab;
            lab->u.ins.prev = add;
            lab->u.h.next->u.ins.prev = lab;
        }
        return t;
    }
    // float -> float
    if (Globopt_flag != 0 && FWvmSafe == 0 && (!((1 << T_KIND(src)) & 6) || src->u.reg.sym->def == 0)) {
        tmp = TupMakeTmpReg(sty);
        mv = TupMakeUnary(LoMoveOpcode(sty), sty, tmp, src, TupInsertBefore, t);
        if (T_DST(mv)->u.reg.sym->base->equivNext == 0)
            T_DST(mv)->u.reg.sym->def = mv;
        else
            SymSetSyDef(T_DST(mv)->u.reg.sym, mv);
        TupReplaceSrc(t, src, T_DST(mv));
    }
    T_OP(t) = ((sty & 0xfff) < (dty & 0xfff) ? 2 : 0) + 0x172;     // cvtss2sd / cvtsd2ss
    return t;
}

// 10c48770: int <-> float register move form
void __fastcall LoXmmxConvert(TUPLE* t)
{
    TUPLE* src = T_SRC(t);

    if ((T_TY(src) & 0xf000) == 0xe000) {
        unsigned short sz = T_TY(src) & 0xfff;
        if (sz == 4)
            T_OP(t) = 0x126;
        else if (sz == 8)
            T_OP(t) = 0x18b;
    } else {
        T_OP(t) = 0x182;
    }
    if (!((1 << T_KIND(src)) & 6) || src->u.reg.sym->def == 0) {
        TY ty = T_TY(t);
        T_TY(src) = ty;
        if (T_KIND(src) == TK_SYM)
            src->u.sym.u.sym = SymMakeEquiv(src->u.sym.u.sym, ty, ty & 0xfff, 0);
    }
}

// 10c487f0: a shift count defined by a plain mov of a non-tmp operand becomes a byte (regs: t eax)
void __fastcall LoRetypeShiftCount(TUPLE* t)
{
    TUPLE* c = T_SRC(t)->u.h.next;
    SYM* s;
    TUPLE *d, *l;

    if (((1 << T_KIND(c)) & 6) && (d = c->u.reg.sym->def) != 0 &&
        T_OP(d) == OP_MOV &&
        (T_KIND((l = T_SRC(d))) != TK_REG || l->u.reg.sym->kind != SK_TMP || l->u.reg.sym->def == 0)) {
        SzoRetypeLeaf(c, 0x1001, 0);
        SzoRetypeLeaf(T_DST(d), 0x1001, 0);
        SzoRetypeLeaf(T_SRC(d), 0x1001, 0);
        T_TY(d) = 0x1001;
    }
}

// 10c48870: the high word of 64-bit operand `leaf` of `t`, as a new operand (the leaf itself becomes the low word)
TUPLE* __fastcall LoI64HiWord(TUPLE* t, TUPLE* leaf, TUPLE** pOut, int flag)
{
    TY hity;
    SYM *ns, *ns2;
    TUPLE* r;

    if (leaf == 0)
        return 0;
    hity = (T_TY(leaf) & 0xf004) | 4;
    switch (T_KIND(leaf)) {
    case TK_REG:
        if (leaf->u.reg.sym->kind != SK_TMP || leaf->u.reg.sym->def == 0 || T_OP(t) != OPCMP) {
            ns = SymMakeEquiv(leaf->u.reg.sym, hity, 0, 0);
            leaf->u.reg.sym = ns;
            if (leaf->u.reg.reg->kind != SK_REG) {
                T_KIND(leaf) = TK_REG;
                T_OP(leaf) = OPREG;
                leaf->u.reg.reg = ns;
            }
            T_TY(leaf) = hity;
            ns2 = SymMakeEquiv(ns, hity, 0, 4);
            r = TupMakeReg(T_OP(leaf), hity, ns2, ns2);
            if (T_KIND(leaf) == TK_REG && leaf->u.reg.reg->kind == SK_REG) {
                if (leaf->u.reg.reg->key == 1)
                    r->u.reg.reg = &RegSym[3];
                else
                    r->u.reg.reg = &RegSym[4];
            }
            return r;
        }
        leaf = LoLoadToTmpVar(t, leaf);
        // fall through
    case TK_SYM:
        ns = SymMakeEquiv(leaf->u.reg.sym, hity, 0, 0);
        leaf->u.reg.sym = ns;
        T_TY(leaf) = hity;
        ns2 = SymMakeEquiv(ns, hity, 0, 4);
        r = TupAlloc(TK_SYM);
        T_OP(r) = T_OP(leaf);
        r->u.reg.sym = ns2;
        T_TY(r) = hity;
        r->u.leaf.lflags2 ^= (leaf->u.leaf.lflags2 ^ r->u.leaf.lflags2) & 8;
        r->u.leaf.lflags ^= (leaf->u.leaf.lflags ^ r->u.leaf.lflags) & 0x40;
        return r;
    case TK_ICONST:
        T_TY(leaf) = hity;
        r = TupMakeIntConst(hity, leaf->u.icon.value >> 32);
        leaf->u.icon.value = TupFixIval(leaf->u.icon.value, hity);
        return r;
    case TK_INDIR: {
        TUPLE* base;
        TUPLE* index;
        TUPLE* nb;
        TUPLE* ni;

        T_TY(leaf) = hity;
        leaf->u.mem.pas = ItfNewPAS(leaf->u.mem.pas, 0, hity & 0xfff);
        base = leaf->u.mem.base;
        index = leaf->u.mem.index;
        if ((base != 0 && ((1 << T_KIND(base)) & 6) && base->u.reg.sym->def != 0) ||
            (index != 0 && ((1 << T_KIND(index)) & 6) && index->u.reg.sym->def != 0)) {
            // the address temps get a second use: copies of them, defined once more where t wants them
            if (T_OP(t) != OPCMP) {
                if (base != 0 && ((1 << T_KIND(base)) & 6) && base->u.reg.sym->def != 0) {
                    nb = CgiExtraTmpregDst(t, base->u.reg.sym, pOut == 0);
                    if (pOut != 0) {
                        TUPLE* x = nb;
                        *pOut = TupUseLeaf(x);
                        nb = TupCopy(base);
                        TupReplaceSrc(t, base, x);
                    }
                } else {
                    nb = base;
                }
                if (index != 0 && T_KIND(index) == TK_REG && index->u.reg.sym->kind == SK_TMP &&
                    index->u.reg.sym->def != 0) {
                    ni = CgiExtraTmpregDst(t, leaf->u.mem.index->u.reg.sym, pOut == 0);
                    if (pOut != 0) {
                        TUPLE* x = ni;
                        if (*pOut != 0)
                            (*pOut)->u.h.next = TupUseLeaf(x);
                        else
                            *pOut = TupUseLeaf(x);
                        ni = TupCopy(index);
                        TupReplaceSrc(t, index, x);
                    }
                } else {
                    ni = index;
                }
            } else if (flag != 0) {
                nb = base;
                ni = index;
            } else {
                nb = base != 0 ? LoLoadToTmpVar(t, base) : 0;
                ni = index != 0 ? LoLoadToTmpVar(t, index) : 0;
            }
            r = TupMakeIndir(T_OP(leaf), T_TY(leaf), leaf->u.mem.sym, leaf->u.mem.disp, nb, ni, leaf->u.mem.pas, 0xff);
        } else {
            r = TupCopy(leaf);
        }
        r->u.mem.disp += 4;
        r->u.leaf.lflags ^= (r->u.leaf.lflags ^ leaf->u.leaf.lflags) & 0xf;
        r->u.leaf.lflags ^= (r->u.leaf.lflags ^ leaf->u.leaf.lflags) & 0x40;
        r->u.mem.pas = ItfNewPAS(r->u.mem.pas, 4, T_TY(r) & 0xfff);
        return r;
    }
    default:
        __assume(0);
    }
}

// 10c48c10: 64-bit shift by a variable count with shld/shrd (op 0x2a: left)
TUPLE* __fastcall LoGenSh32(unsigned long op, TUPLE* t)
{
    __int64 dummy64 = 0;
    TUPLE *dst = T_DST(t), *cnt, *sl, *sh, *lo, *hi, *hiD, *x, *res, *p0, *p1, *cp;
    TY ty;
    (void)dummy64;

    if (T_KIND(dst) != TK_REG || dst->u.reg.sym->kind != SK_TMP || dst->u.reg.sym->def == 0) {
        TY dt = T_TY(dst);
        SYM* s = SymMakeTmpReg(dt);
        TUPLE* n = TupAlloc(TK_REG);
        T_TY(n) = dt;
        n->u.reg.sym = s;
        n->u.reg.reg = s;
        T_OP(n) = OPREG;
        TupMakeUnary(OP_MOV, dt, n, dst, TupInsertAfter, t);
        TupReplaceDst(t, dst, n);
        n->u.reg.sym->def = t;
    }
    if (T_KIND(t) == TK_INTRINSIC) {
        p0 = T_SRC(t)->u.reg.sym->def;
        p1 = T_SRC(t)->u.h.next->u.reg.sym->def;
        lo = TupReplaceSrc(t, T_SRC(t), 0);
        cnt = TupReplaceSrc(t, T_SRC(t), 0);
        p0->u.ins.prev->u.h.next = p0->u.h.next;
        p0->u.h.next->u.ins.prev = p0->u.ins.prev;
        TupFree(p0);
        p1->u.ins.prev->u.h.next = p1->u.h.next;
        p1->u.h.next->u.ins.prev = p1->u.ins.prev;
        TupFree(p1);
    } else {
        lo = T_SRC(t);
        cnt = lo->u.h.next;
    }
    if (T_KIND(lo) != TK_REG || lo->u.reg.sym->kind != SK_TMP || lo->u.reg.sym->def == 0)
        lo = LoForceSrc(t, lo, 0);
    ty = (T_TY(lo) & 0xf004) | 4;
    hi = LoI64HiWord(t, lo, 0, 0);
    hiD = LoI64HiWord(t, T_DST(t), 0, 0);
    cp = TupCopy(T_DST(t));
    if (T_KIND(cnt) != TK_ICONST)
        cnt = LoForceSrc(t, cnt, 0);
    if (op == 0x2a) {
        sh = TupMakeBinary(0xca, ty, hiD, hi, lo, TupInsertBefore, t);          // shld
        hiD->u.reg.sym->def = sh;
        TupAppendSrc(sh, cnt);
        CgiColorTmpregs(T_SRC(sh), T_DST(sh));
        x = CgiExtraTmpregDst(sh, hi->u.reg.sym, 1);
        if (((1 << T_KIND(cnt)) & 6) && cnt->u.reg.sym->def != 0)
            cnt = CgiExtraTmpregDst(sh, cnt->u.reg.sym, 1);
        res = TupMakeBinary(0x2a, ty, 0, x, cnt, TupInsertBefore, t);
    } else {
        sh = TupMakeBinary(0xcb, ty, cp, lo, hi, TupInsertBefore, t);           // shrd
        cp->u.reg.sym->def = sh;
        TupAppendSrc(sh, cnt);
        CgiColorTmpregs(T_SRC(sh), T_DST(sh));
        x = CgiExtraTmpregDst(sh, hi->u.reg.sym, 1);
        if (((1 << T_KIND(cnt)) & 6) && cnt->u.reg.sym->def != 0)
            cnt = CgiExtraTmpregDst(sh, cnt->u.reg.sym, 1);
        res = TupMakeBinary(op, ty, 0, x, cnt, TupInsertBefore, t);
    }
    T_DST(res)->u.reg.sym->def = res;
    CgiColorTmpregs(T_SRC(res), T_DST(res));
    return res;
}

// 10c48ed0: load a memory operand `leaf` of `t` into a temp (before t) and use that
TUPLE* __fastcall LoLoadToTmpVar(TUPLE* t, TUPLE* leaf)
{
    TY ty = T_TY(leaf);
    SYM* s = SymMakeTmpReg(ty);
    TUPLE *n = TupAlloc(TK_SYM), *mv;

    T_TY(n) = ty;
    n->u.sym.u.sym = s;
    T_OP(n) = OPLOCAL;
    mv = TupMakeUnary(OP_MOV, ty, n, leaf, TupInsertBefore, t);
    if ((T_TY(leaf) & 0xfff) > 4)
        LoMapI64Early(mv, 0);
    TupReplaceSrc(t, leaf, n);
    return TupCopy(n);
}

// 10c48f50: one source, one dst, memory operand with no extra registers
int __fastcall LoSDSUPeepLegal(TUPLE* t)
{
    TUPLE* s = T_SRC(t);
    TUPLE* rest = s->u.h.next;

    if (T_DST(t)->u.h.next != 0)
        return 0;
    if (rest == 0)
        return 1;
    if (((1 << T_KIND(s)) & 0x60) && !(s->u.leaf.lflags2 & 0x20)) {
        if (s->u.mem.index != 0)
            rest = rest->u.h.next;
        if (s->u.mem.base != 0)
            rest = rest->u.h.next;
    }
    return rest == 0;
}

// 10c48fa0: copy-propagation peephole on `t` (a mov between tmp registers / operands); turns t into OPILLEGAL when folded
#pragma inline_depth(0)
void __fastcall LoSDSUPeep(TUPLE* t)
{
    unsigned op = T_OP(t);
    TUPLE *dst, *s0, *p, *use, *x, *d, *def, *nx;
    int which;

    if (op == OP_MOV) {
        dst = T_DST(t);
        if (!ISTMPDEF(dst))
            return;
        s0 = T_SRC(t);
        if (ISTMPDEF(s0) && s0->u.reg.reg->kind == SK_REG) {
            if (!MdTmpregIsColored(dst) || dst->u.reg.reg == s0->u.reg.reg) {
                for (p = t->u.h.next; p; p = p->u.h.next) {
                    if ((p->u.h.iflags & 1) && T_OP(p) != OPSIDEEFFECT && (T_KIND(p) != TK_EHINSTR || T_OP(p) != OPPROBE)) {
                        if (TupFindSrcSym(p, dst->u.reg.sym) != 0) {
                            TUPLE* pd = T_DST(p);
                            if (pd != 0 && ISTMPDEF(pd) && MdTmpregIsColored(pd))
                                break;
                            if (SzoReplace(p, dst, s0, TupReplaceSrc)) {      // [unverified] arguments
                                T_OP(t) = OPILLEGAL;
                                return;
                            }
                            break;
                        }
                        if (TupFindSrcRegInterf(p, dst->u.reg.reg) != 0)
                            break;
                        if (TupFindDstRegInterf(p, dst->u.reg.reg) != 0)
                            break;
                    }
                }
            }
        }
        use = TupFindUseSym(t, T_DST(t)->u.reg.sym, &x);
        if (LoSDSUPeepLegal(t) && !MdTmpregIsColored(T_DST(t))) {
            s0 = T_SRC(t);
            if ((T_KIND(s0) != TK_ICONST || s0->u.icon.value != 0) && (use->u.h.iflags & 1)) {
                which = 0;
                if ((((T_OP(use) == 0x2f || !((1 << T_KIND(s0)) & 6) || s0->u.reg.sym->def == 0 ||
                       MdTmpregIsColored(s0)) && t->u.h.next != use)) ||
                    (which = LoFindRealSrcSym(use, T_DST(t)->u.reg.sym)) == 0) {
                    if (ISTMPDEF_SYM(s0) && !MdTmpregIsColored(s0)) {
                        SYM* ns;
                        def = s0->u.reg.sym->def;
                        d = TupFindDstSym(def, s0->u.reg.sym);
                        if (((T_TY(t) ^ T_TY(d)) & 0xfff) == 0 && TupFindReg(T_DST(t), d->u.reg.sym) == 0) {
                            ns = SymMakeEquiv(T_DST(t)->u.reg.sym, T_TY(d), T_DST(t)->u.reg.sym->size, 0);
                            T_DST(t)->u.reg.sym = ns;
                            TupReplaceTmpRegDst(def, d, T_DST(t));
                            T_OP(t) = OPILLEGAL;
                            return;
                        }
                    }
                } else {
                    if (LoSrcSubsIsLegal(s0, which, use) &&
                        (T_OP(use) != OP_MOV || ((T_TY(use) ^ T_TY(t)) & 0xfff) == 0)) {
                        TUPLE* u = T_SRC(use);
                        if (which != 1)
                            u = u->u.h.next;
                        if (SzoReplace(use, u, s0, TupReplaceSrc)) {
                            T_OP(t) = OPILLEGAL;
                            return;
                        }
                    }
                }
            }
        }
    } else if (IS_COPY_OP_(op)) {
        dst = T_DST(t);
        if (((1 << T_KIND(dst)) & 6) && dst->u.reg.sym->def != 0 && dst->u.reg.reg->kind != SK_REG &&
            LoSDSUPeepLegal(t)) {
            s0 = T_SRC(t);
            if (T_TY(s0) == T_TY(t)) {
                TUPLE* sd;
                if (!((1 << T_KIND(s0)) & 6) || (sd = s0->u.reg.sym->def) == 0) {
                    nx = t->u.h.next;
                    if (!(nx->u.h.iflags & 1) || T_OP(nx) == 0 || T_OP(nx) > 0x272)
                        return;
                    p = TupFindSrcSym(nx, dst->u.reg.sym);
                    if (p == 0 || ((T_TY(p) ^ T_TY(t)) & 0xfff) != 0)
                        return;
                    if (T_KIND(s0) == TK_REG) {
                        if (p != T_SRC(nx) && T_SRC(nx) != 0)
                            return;
                    } else if (p != T_SRC(nx)) {
                        if (T_KIND(T_DST(nx)) != TK_REG)
                            return;
                        if (T_SRC(nx) != 0)
                            return;
                    }
                    if (LoFindRealSrcSym(nx, 0) == 0)
                        return;
                    if (LoSrcSubsIsLegal(s0, 0, nx) == 0)
                        return;
                    TupReplaceSrc(nx, p, s0);
                } else {
                    int rep = 0;
                    if (((T_TY(sd) ^ T_TY(s0)) & 0xfff) != 0)
                        return;
                    if (s0->u.reg.reg->kind == SK_REG)
                        return;
                    switch (T_OP(sd)) {
                    case 0x120: case 0x121: case 0x183: case 0x184:
                        rep = 1;
                        use = TupFindUseSym(t, dst->u.reg.sym, &x);
                    }
                    x = LoSrcToLink(sd);
                    if (x != 0 && T_KIND(x) == TK_REG)
                        x->u.reg.reg = dst->u.reg.reg;
                    TupReplaceDst(sd, T_DST(sd), dst);
                    if (dst->u.reg.sym->base->equivNext == 0)
                        dst->u.reg.sym->def = sd;
                    else
                        SymSetSyDef(dst->u.reg.sym, sd);
                    LoLinkTmpregs(sd, T_OP(sd) > 0 && T_OP(sd) < 0x273 && (Opcode_dope[T_OP(sd)] & 0x40) != 0);
                    if (rep) {
                        int match = 0;
                        switch (T_OP(sd)) {                 // [unverified] jump table 0x10c49494
                        case 0x120: match = T_OP(use) == 0x121; break;
                        case 0x121: match = T_OP(use) == 0x120; break;
                        case 0x183: match = T_OP(use) == 0x184; break;
                        case 0x184: match = T_OP(use) == 0x183; break;
                        }
                        if (match) {
                            TUPLE* l = LoSrcToLink(use);
                            if (T_DST(use)->u.reg.reg == l->u.reg.reg && l->u.reg.reg == dst->u.reg.reg &&
                                ((1 << T_KIND(x)) & 6) && x->u.reg.sym->def != 0) {
                                TUPLE* xd = x->u.reg.sym->def;
                                TupRemoveSrc(sd, 0);
                                SduRemoveTree(xd);
                                T_OP(t) = OPILLEGAL;
                                return;
                            }
                        }
                    }
                }
                T_OP(t) = OPILLEGAL;
            }
        }
    }
}
#pragma inline_depth(255)

// 10c49620: load constant `v` into a new reg before/after `where` (isLabelConst: take the address of sym)
TUPLE* __fastcall LoLoadConst(TUPLE* dst, TUPLE* where, long v, int isSym)
{
    TUPLE* k;
    TUPLE* mv;
    SYM *b, *e;

    if (isSym != 0) {
        mv = TupMakeInstrNoSrc(0x1ce, T_TY(dst), dst, TupInsertAfter, where);
        b = dst->u.reg.sym;
        e = b->base;
        if (e->equivNext == 0) {
            b->def = mv;
            return mv;
        }
    } else {
        k = TupAlloc(TK_ICONST);
        T_OP(k) = OPICONST;
        T_TY(k) = T_TY(dst);
        k->u.icon.value = TupFixIval(v, T_TY(dst));
        return TupMakeUnary(OP_MOV, T_TY(dst), dst, k, TupInsertAfter, where);
    }
    for (; e; e = e->equivNext) {
        if (e == b || (e->offset < b->size + b->offset && b->offset < e->size + e->offset))
            e->def = mv;
    }
    return mv;
}

// 10c496e0: which source (1 or 2) of `t` reads sym `s` as an ordinary operand (0 = neither)
int __fastcall LoFindRealSrcSym(TUPLE* t, SYM* s)
{
    TUPLE *p = TupFindSrcSym(t, s), *second;
    unsigned op = T_OP(t);

    if (p == 0 || op == 0 || op > 0x272)
        return 0;
    if (!(Opcode_dope[op] & 0x800) && Opcode_oprnum[op] == 2)
        second = T_SRC(t)->u.h.next;
    else
        second = 0;
    if (p == T_SRC(t))
        return 1;
    return ((p != second) - 1U) & 2;
}

// 10c49740: pop `reg` (esp-based): dst = reg, src = esp
TUPLE* __fastcall LoMakePopReg(int reg, TUPLE* where)
{
    TUPLE* sp = TupAlloc(TK_REG);
    TUPLE* r = TupAlloc(TK_REG);
    TUPLE* pop;
    TUPLE* d;
    T_OP(sp) = OPREG; T_TY(sp) = 0x1004;
    sp->u.reg.sym = &RegSym[5]; sp->u.reg.reg = &RegSym[5];
    T_OP(r) = OPREG; T_TY(r) = 0x1004;
    r->u.reg.sym = &RegSym[reg]; r->u.reg.reg = &RegSym[reg];
    pop = TupMakeUnary(OP_POP, 0x1004, r, sp, TupInsertAfter, where);
    d = TupAlloc(TK_REG);
    T_OP(d) = OPREG; T_TY(d) = 0x1004;
    d->u.reg.sym = &RegSym[5]; d->u.reg.reg = &RegSym[5];
    TupAppendDst(pop, d);
    return pop;
}

// 10c497d0: push `reg`
#define LO_MKREGP(p, symv) { \
    (p) = TupAlloc(TK_REG); \
    T_OP(p) = OPREG; \
    T_TY(p) = 0x1004; \
    (p)->u.reg.sym = (symv); \
    (p)->u.reg.reg = (symv); \
}
TUPLE* __fastcall LoMakePushReg(int reg, TUPLE* where)
{
    TUPLE *sp, *r, *d;
    LO_MKREGP(sp, &RegSym[5])
    LO_MKREGP(r, &RegSym[reg])
    LO_MKREGP(d, &RegSym[5])
    return TupMakeBinary(OP_PUSH, 0x1004, d, r, sp, TupInsertAfter, where);
}
#undef LO_MKREGP

// 10c49860: inline asm: replace register operands by tmps tied to physical registers, add kill/use regsets
// the original builds OPREG leaves inline (TupAlloc + field stores), not via TupMakeReg@16
#define LO_MKREG(p, tyv, symv, regv) { \
    (p) = TupAlloc(TK_REG); \
    (p)->u.h.opcode = OPREG; \
    (p)->u.h.type = (tyv); \
    (p)->u.reg.sym = (symv); \
    (p)->u.reg.reg = (regv); \
}
void __fastcall LoHandleAsm(TUPLE* t)
{
    TUPLE *l, *next, *nl, *mv;
    SBV *kills, *uses;
    int usedEbx = 0;
    TY ty, ty2;
    SYM* tmp;

    for (l = T_DST(t); l; l = l->u.h.next)
        if (T_KIND(l) == TK_REGSET)
            return;
    kills = SbvCreateInl(1);
    uses = SbvCreateInl(1);
    InaAsmPhysregKills(t, kills, uses);
    for (l = T_DST(t); l; l = next) {
        next = l->u.h.next;
        if (!((1 << T_KIND(l)) & 6))
            continue;
        ty = T_TY(l);
        ty2 = ty;
        if ((ty & 0xf000) == 0x6000 || (ty & 0xf000) == 0x7000)
            ty2 = (ty & 0xfff) | 0x2000;
        tmp = SymMakeTmpReg(ty2);
        tmp->def = t;
        nl = 0;
        if (usedEbx) {
            LO_MKREG(nl, ty2, tmp, &RegSym[3]);
            TupMakeUnary(OP_MOV, ty2, nl, 0, TupInsertAfter, t);
            SbvClrBitInl(kills, 3);
        } else {
            unsigned cls = ty >> 12;
            if (cls == 5) {
                if (!(Module->flags44c & MODFLAG_MAPX87)) {
                    LO_MKREG(nl, ty2, tmp, &RegSym[0x2f]);
                    TupMakeUnary(0x63, ty2, nl, 0, TupInsertAfter, t);
                } else {
                    if (!SbvTestAndClrBit(0x1f, kills))
                        continue;
                    LO_MKREG(nl, ty2, tmp, &RegSym[0x1f]);
                    TupMakeUnary(0x246, ty2, nl, 0, TupInsertAfter, t);
                }
            } else if (cls == 0xc) {
                LO_MKREG(nl, ty2, tmp, &RegSym[0x4c]);
                TupMakeUnary(0x1fd, ty2, nl, 0, TupInsertAfter, t);
                SbvClrBitInl(uses, 0x40);
            } else if (cls == 0xd || cls == 0xe || cls == 0xf) {
                LO_MKREG(nl, ty2, tmp, &RegSym[0x54]);
                mv = TupMakeUnary(LoMoveOpcode(ty2), ty2, nl, 0, TupInsertAfter, t);
                SbvClrBit(kills, 0x54);
            } else {
                SYM* r;
                for (r = RegSym[1].base; (ty & 0xfff) * 8 != (unsigned)r->size || r->offset != 0; r = r->equivNext)
                    ;
                LO_MKREG(nl, ty2, tmp, r);
                mv = TupMakeUnary(OP_MOV, ty2, nl, 0, TupInsertAfter, t);
                if (((1 << T_KIND(l)) & 6) && l->u.reg.sym->def != 0)
                    l->u.reg.sym->def = mv;
                SbvClrBit(kills, 1);
                usedEbx = 1;
            }
        }
        if (nl != 0)
            TupReplaceDst(t, l, nl);
    }
    l = TupAlloc(TK_REGSET);
    T_OP(l) = OPREGSET;
    l->u.set.value = (u32)kills;
    TupAppendDst(t, l);
    l = TupAlloc(TK_REGSET);
    T_OP(l) = OPREGSET;
    l->u.set.value = (u32)uses;
    TupAppendSrc(t, l);
}
#undef LO_MKREG

// 10c49d50: divide by a constant: shift for powers of two, else the idiv form
void __fastcall LoDivide(TUPLE* t)
{
    TUPLE *d = T_SRC(t)->u.h.next, *src0, *lo, *n, *k;
    int v, av, shift;
    SYM *eax, *edx, *eaxReg;
    SYM* tmp;
    TY ty;

    if (T_KIND(d) == TK_ICONST && (u32)d->u.icon.value == 0)
        warning(3, 0x2d3);
    if (LoSpecialDivRem(t)) {
    if ((T_TY(t) & 0xf000) == 0x2000) {
        shift = Log2Floor((u32)d->u.icon.value);
        d->u.icon.value = shift;
        T_OP(t) = 0x2b;
        return;
    }
    v = (int)d->u.icon.value;
    eax = RegOfSize(&RegSym[1], T_TY(t) & 0xfff);
    edx = RegOfSize(&RegSym[3], T_TY(t) & 0xfff);
    eaxReg = &RegSym[eax->key];
    src0 = LoForceSrc(t, T_SRC(t), eaxReg);
    LoFixIndirections(t);
    ty = T_TY(t);
    tmp = SymMakeTmpReg(ty);
    lo = TupAlloc(TK_REG);
    lo->u.reg.sym = tmp;
    lo->u.reg.reg = tmp;
    T_OP(lo) = OPREG;
    T_TY(lo) = ty;
    lo->u.reg.reg = LoDivSrcReg[(T_TY(t) >> 1) & 0x7ff];
    LoMakeCDQ(T_TY(t), lo, 0, &src0);
    av = v < 0 ? -v : v;
    if (av == 2) {
        n = TupMakeTmpBinary(OP_SUB, ty, src0, src0, TupInsertBefore, t);   // [unverified] cdq-based bias
        T_DST(n)->u.reg.reg = eaxReg;
        shift = 1;
    } else {
        k = TupMakeIntConst(0x1004, av - 1);
        n = TupMakeTmpBinary(OP_AND, ty, src0, k, TupInsertBefore, t);
        T_DST(n)->u.reg.reg = &RegSym[edx->key];
        n = TupMakeTmpBinary(OP_ADD, ty, src0, T_DST(n), TupInsertBefore, t);
        T_DST(n)->u.reg.reg = eaxReg;
        shift = Log2Floor(av);
    }
    if (v > 0) {
        TupReplaceSrc(t, T_SRC(t), T_DST(n));
        T_SRC(t)->u.h.next->u.icon.value = shift;
        T_OP(t) = 0x29;                 // sar
        return;
    }
    k = TupMakeIntConst(0x1004, shift);
    n = TupMakeTmpBinary(0x29, ty, 0, k, TupInsertBefore, t);
    T_DST(n)->u.reg.reg = eaxReg;
    TupReplaceSrc(t, T_SRC(t), T_DST(n));
    TupRemoveSrc(t, T_SRC(t)->u.h.next);
    T_OP(t) = 0x23;                     // neg
    } else {
        T_OP(t) = ((T_TY(t) & 0xf000) != 0x2000) + 0x1f;
    }
}

// 10c4a000: remainder by a constant
void __fastcall LoRemainder(TUPLE* t)
{
    TUPLE *d = T_SRC(t)->u.h.next, *src0, *cdq, *n, *n2, *n3, *k, *l, *p;
    int v;
    SYM *eaxReg, *r;
    unsigned bits;

    if (T_KIND(d) == TK_ICONST && (u32)d->u.icon.value == 0)
        warning(3, 0x2d4);
    if (LoSpecialDivRem(t) == 0)
        return;
    d = T_SRC(t)->u.h.next;
    if ((int)d->u.icon.value < 0) {
        int half;
        v = -(int)d->u.icon.value;
        bits = (T_TY(t) & 0xfff) * 8;
        for (r = RegSym[1].base; bits != (unsigned)r->size || r->offset != 0; r = r->equivNext)
            ;
        eaxReg = &RegSym[r->key];
        src0 = LoForceSrc(t, T_SRC(t), eaxReg);
        LoFixIndirections(t);
        half = LoDivSrcReg[(T_TY(t) >> 1) & 0x7ff]->key;                // edx or dx
        l = TupMakePhysRegTmpReg(half, T_TY(t));
        cdq = LoMakeCDQ(T_TY(t), src0->u.reg.sym->def, l, &src0);
        n = TupMakeTmpBinary(0x34, T_TY(t), src0, l, TupInsertBefore, t);
        T_DST(n)->u.reg.reg = eaxReg;
        l = TupMakePhysRegTmpReg(half, T_TY(t));
        TupAppendDst(n, l);
        l->u.reg.sym->def = n;
        n2 = TupMakeTmpBinary(0x32, T_TY(t), T_DST(n), l, TupInsertBefore, t);
        T_DST(n2)->u.reg.reg = eaxReg;
        l = TupMakePhysRegTmpReg(half, T_TY(t));
        TupAppendDst(n2, l);
        l->u.reg.sym->def = n2;
        k = TupMakeIntConst(T_TY(t), v - 1);
        n3 = TupMakeTmpBinary(0x2e, T_TY(t), T_DST(n2), k, TupInsertBefore, t);
        T_DST(n3)->u.reg.reg = eaxReg;
        p = TupMakeTmpBinary(0x34, T_TY(t), T_DST(n3), l, TupInsertBefore, t);
        T_DST(p)->u.reg.reg = eaxReg;
        l = TupMakePhysRegTmpReg(half, T_TY(t));
        TupAppendDst(p, l);
        l->u.reg.sym->def = p;
        T_OP(t) = 0x32;
        TupReplaceSrc(t, T_SRC(t), T_DST(p));
        TupReplaceSrc(t, T_SRC(t)->u.h.next, l);
        return;
    }
    LoFixIndirections(t);
    T_OP(t) = 0x298;                    // call to the _alldvrm-style intrinsic
    k = TupAlloc(TK_ICONST);
    T_OP(k) = OPICONST;
    T_TY(k) = 0x1004;
    k->u.icon.value = 0x6e2;
    k->u.h.next = T_SRC(t);
    k->u.leaf.lflags |= 0x10;
    T_SRC(t) = k;
    l = TupAlloc(TK_REG);
    l->u.reg.sym = &RegSym[117];
    l->u.reg.reg = &RegSym[117];
    T_OP(l) = OPREG;
    T_TY(l) = 0x9000;
    TupAppendDst(t, l);
    if (PogoFlag != 0)
        FPogoAnyLateIntrinsics = 1;
}

// 10c4a270: is the constant divisor of div/rem `t` a power of two (so a shift/mask will do)?
int __fastcall LoSpecialDivRem(TUPLE* t)
{
    TUPLE* d = T_SRC(t)->u.h.next;
    int v;
    unsigned a;

    if (T_OP(t) != OPDIV) {
        if (T_OP(t) == OPREM && (Speed != 0 || PogoFlag != 2) && (T_TY(t) & 0xf000) == 0x1000 &&
            T_KIND(d) == TK_ICONST) {
            v = (int)d->u.icon.value;
            a = v < 0 ? -v : v;
            if ((int)a > 0 && (a & (a - 1)) == 0 && v != 0)
                return 1;
        }
        return 0;
    }
    if ((T_TY(t) >> 12) == 2 && T_KIND(d) == TK_ICONST && (int)d->u.icon.value > 0 &&
        ((u32)d->u.icon.value & ((u32)d->u.icon.value - 1)) == 0)
        return 1;
    if ((T_TY(t) >> 12) != 1)
        return 0;
    if (T_KIND(d) != TK_ICONST)
        return 0;
    v = (int)d->u.icon.value;
    if (Speed != 0 || PogoFlag != 2) {
        a = v < 0 ? -v : v;
        if ((int)a > 0 && (a & (a - 1)) == 0)
            goto ok;
        if (Speed != 0)
            return 0;
    }
    if (v != 2)
        return 0;
ok:
    return v != 0;
}

// 10c4a390: set the flags register of a conditional branch's compare from its condition code
void __fastcall LoCorrectCBranch(TUPLE* t, unsigned char cc)
{
    int enc = TupCCEncode[cc];
    int reg = MdCCToReg[enc];
    TUPLE* l = TupFindSrcRegInterf(t, &RegSym[117]);
    l->u.reg.reg = &RegSym[reg];
}

// 10c4a3d0: for a big stack adjustment: mov eax, size / call _chkstk / (sub esp, eax)
TUPLE* __fastcall LoCheckStack(TUPLE* where, void (__fastcall* fn)(TUPLE*, TUPLE*), TUPLE* size)
{
    TUPLE *esp, *eax, *n, *target, *call, *eax2;
    SYM* s;
    SSR* chk;

    if (StackCheck == 0 && (int)size->u.icon.value < StackThreshold)
        return 0;
    esp = TupAlloc(TK_REG);
    esp->u.reg.sym = &RegSym[5];
    esp->u.reg.reg = &RegSym[5];
    T_OP(esp) = OPREG;
    T_TY(esp) = 0x1004;
    s = SymAlloc(SK_TMP);
    s->ty = 0x1004;
    s->size = 4;
    s->kind = SK_TMP;
    s->base = s;
    s->alignCode = 3;
    eax = TupAlloc(TK_REG);
    T_OP(eax) = OPREG;
    T_TY(eax) = 0x1004;
    eax->u.reg.sym = s;
    eax->u.reg.reg = &RegSym[1];
    TupMakeUnary(OP_MOV, 0x1004, eax, size, TupInsertBefore, where);
    chk = libentry("_chkstk", 0, 0);
    ChkStkSsr = chk;
    target = TupAlloc(TK_CODEADDR);
    T_OP(target) = OPEXTERNAL;
    T_TY(target) = TyPtrType;
    target->u.sym.u.ssr = chk;
    call = TupMakeCall(0xe, 0x1004, 0, target, 4, TupInsertBefore, where);
    eax2 = TupAlloc(TK_REG);
    eax2->u.reg.sym = &RegSym[1];
    eax2->u.reg.reg = &RegSym[1];
    T_OP(eax2) = OPREG;
    T_TY(eax2) = 0x1004;
    TupAppendDst(call, eax2);
    TupAppendSrc(call, eax);
    TupAppendSrc(call, esp);
    call->u.call.f30 = -(int)size->u.icon.value;
    return call;
}

// 10c4a520: structure (memcpy-like) argument: expand through make_memcpy
TUPLE* __fastcall LoMbArg(TUPLE* t, TUPLE* sp)
{
    TUPLE *sz, *src, *def, *dst;
    int extra = 0, flag = 0;
    TY ty;

    if (T_OP(t) == OPMBARG) {
        ty = T_TY(t);
        sz = TupAlloc(TK_ICONST);
        T_OP(sz) = OPICONST;
        T_TY(sz) = 0x1004;
        sz->u.icon.value = ty & 0xfff;
        if (Globopt_flag == 0 || FWvmSafe != 0) {
            flag = 0;
            extra = 0;
            dst = map_addr(T_SRC(t), 0, 0);
        } else {
            src = T_SRC(t);
            flag = 5;
            if (T_KIND(src) == TK_INDIR) {
                extra = src->u.mem.pas;
                dst = map_addr(src, 0, 0);
            } else {
                extra = RAW32(src->u.reg.sym->base->ssr, 0x5f);
                dst = map_addr(src, 0, 0);
            }
        }
    } else {
        def = T_SRC(t)->u.reg.sym->def;
        TupReplaceSrc(t, T_SRC(t), T_SRC(def));
        def->u.ins.prev->u.h.next = def->u.h.next;
        def->u.h.next->u.ins.prev = def->u.ins.prev;
        TupFree(def);
        dst = T_SRC(t);
        if (Globopt_flag == 0 || FWvmSafe != 0) {
            flag = 0;
            extra = 0;
        } else {
            u8 k = T_KIND(dst);
            extra = 5;
            flag = 5;
            if (k == TK_INDIR) {
                extra = dst->u.mem.pas;
            } else if (k != TK_ICONST) {
                if (!((1 << k) & 6) || (def = dst->u.reg.sym->def) == 0 || T_OP(def) != OP_LEA ||
                    (extra = (int)(RAW32(T_SRC(def), 0x18))) == 0)
                    extra = 1;
                else
                    extra = RAW32(((SSR*)extra)->sym->base->ssr, 0x5f);
            }
        }
        def = dst->u.reg.sym->def;
        TupReplaceSrc(t, dst, T_SRC(def));
        def->u.ins.prev->u.h.next = def->u.h.next;
        def->u.h.next->u.ins.prev = def->u.ins.prev;
        TupFree(def);
        sz = T_SRC(t)->u.h.next;
    }
    if (sp == 0) {
        sp = TupAlloc(TK_REG);
        T_OP(sp) = OPREG;
        T_TY(sp) = 0x1004;
        sp->u.reg.sym = &RegSym[5];
        sp->u.reg.reg = &RegSym[5];
    }
    make_memcpy(0, sp, dst, sz, t, flag, extra, TupInsertAfter);
    return 0;
}

// 10c4a700: replace OPARGPLACE markers by register moves when the argument is passed in a register
void __fastcall LoLowerArgplace(FUNC* f)
{
    TUPLE *end, *p, *next, *use, *call, *a, *mv, *l;
    union { __int64 q; int i; } done;
    long state;

    if (!(FUNC_FB2(f) & 1))
        return;
    end = ((BLOCK*)f->fg->g.last)->end;
    p = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    if (p != end) {
        do {
            next = p->u.h.next;
            if (T_OP(p) == OPARGPLACE) {
                use = TupFindUseSym(p, T_DST(p)->u.reg.sym, &use);
                call = TupFindUseCallOrIntrinsic(use, &use);
                done.i = 0;
                state = 0;
                if (T_KIND(call) != TK_INTRINSIC && (a = T_SRC(call)->u.h.next) != 0) {
                    do {
                        if (T_KIND(a) != TK_SYMSET)
                            done.i = MdmAlloRegParams(0, &state, a, call, *((u8*)call + 0x3e), 0);
                    } while (a != use && (a = a->u.h.next) != 0);
                    if (done.i != 0) {
                        mv = TupMakeUnary(OPASSIGN + 0, T_TY(p), T_SRC(p), T_SRC(p), TupInsertAfter, p);   // OPARG-like copy
                        mv->u.ins.line = p->u.ins.line;
                        TupUnlinkSrc(p, T_SRC(p));
                        l = T_DST(p);
                        TupRemoveDst(p, l);
                        if ((1 << T_KIND(l)) & TK_LEAF_MASK)
                            l->u.leaf.lflags &= ~0x10;
                        p->u.ins.prev->u.h.next = p->u.h.next;
                        p->u.h.next->u.ins.prev = p->u.ins.prev;
                        TupFree(p);
                        goto cont;
                    }
                }
                EhRemoveArgplace(p, a);
            }
        cont:
            p = next;
        } while (next != end);
    }
    FUNC_F2(f) = (FUNC_F2(f) & 0xfffeffff) | 0x20000;
}

// 10c4a890: remember a stack-carried operand of an xmm chain
void __fastcall LoAddXmmChainStack(TUPLE* a, TUPLE* b, TUPLE* c)
{
    XMMCHAINSTK* n = (XMMCHAINSTK*)getmem(7, sizeof(XMMCHAINSTK));
    n->a = a;
    n->b = b;
    n->c = c;
    n->next = XmmChainHead;
    XmmChainHead = n;
    XmmChainAllocated = 1;
}

// 10c4a8d0: may `l` (operand of the xmm-chain tuple) be a legal source of the chain? *tail gets the feeding tuple
// (regs: t eax, l ecx, second ebx, tail on the stack)
int __fastcall LoXmmChainLegalSrc(TUPLE* t, TUPLE* l, TUPLE** tail, int second)
{
    TUPLE *d, *s, *cv;
    SYM* sym;
    unsigned dsz, ssz;
    int op;

    *tail = 0;
    if (second != 0) {
        if (T_OP(t) == OPSHR && (T_TY(l) & 0xf000) == 0x1000)
            return 0;
    } else if (T_KIND(l) == TK_ICONST && ((op = T_OP(t) - OPSHL) == 0 || (op -= OPSHR - OPSHL) == 0) &&
               (int)l->u.icon.value >= 0 && (int)l->u.icon.value <= 0xff)
        return 1;
    if (T_KIND(l) == TK_INDIR)
        return 1;
    if ((T_KIND(l) != TK_SYM && T_KIND(l) != TK_REG) || (l->u.leaf.lflags & 0x40))
        return 0;
    sym = l->u.reg.sym;
    if (sym->base->ssr != 0)
        return 1;
    d = sym->def;
    if (d == 0)
        return 0;
    if (T_OP(d) == OPCONVERT) {
        s = T_SRC(d);
        ssz = T_TY(s) & 0xfff;
        dsz = T_TY(d) & 0xfff;
        if (ssz < dsz) {
            if (T_KIND(s) != TK_SYM && T_KIND(s) != TK_REG)
                return 0;
            if (s->u.reg.sym->base->ssr == 0)
                return 0;
            if (ssz < 4)
                return 0;
            if (ssz == 4) {
                if ((T_TY(s) & 0xf000) != 0x2000)
                    return 0;
                if (s->u.reg.sym->size < s->u.reg.sym->base->size) {
                    u8 k = s->u.reg.sym->kind;
                    if (k == SK_TMP || k == SK_AUTO || k == SK_PARAM || k == SK_TA)
                        return 0;
                }
            }
        } else if (dsz < ssz) {
            return 0;
        }
    }
    if ((d->u.h.iflags & 1) && ((1 << (T_TY(d) >> 12)) & 0x1e) && (T_TY(d) & 0xfff) == 8) {
        if (T_OP(d) == OPCONVERT && ((1 << (T_TY(T_SRC(d)) >> 12)) & 0x1e))
            goto ok;
        if (LoOpcodeSatisfyXmmChainSeed(T_OP(d)))
            goto ok;
        if (LoOpcodeSatisfyXmmChainEle(T_OP(d)))
            goto ok;
    }
    if (second != 0 || (T_TY(d) & 0xfff) != 4)
        return 0;
ok:
    *tail = d;
    return 1;
}

// 10c4aa50: walk the dependence chain of an xmm-convertible int64/double expression, pushing each step
__declspec(noinline) void __fastcall LoAddXmmChainStack(TUPLE*, TUPLE*, TUPLE*);
void __fastcall LoWalkXmmChain(TUPLE* t)
{
    TUPLE *a = T_SRC(t), *b = a->u.h.next, *ta, *tb;
    int ok;

    for (;;) {
        ta = 0;
        tb = 0;
        if (AbortXmmChain != 0)
            return;
        ok = LoXmmChainLegalSrc(t, a, &ta, 0);
        if (!ok || !LoXmmChainLegalSrc(t, b, &tb, 1))
            break;
        LoAddXmmChainStack(t, ta, tb);
        if (ta != 0 && (T_TY(ta) & 0xfff) == 8 && T_OP(ta) != OPCONVERT)
            LoWalkXmmChain(ta);
        if (tb == 0)
            return;
        if ((T_TY(tb) & 0xfff) != 8)
            return;
        if (T_OP(tb) == OPCONVERT)
            return;
        t = tb;
        a = T_SRC(t);
        b = a->u.h.next;
        if (AbortXmmChain != 0)
            return;
    }
    AbortXmmChain = 1;
    XmmChainHead = 0;
}

// 10c4ab30: is `op` a shift (the seed of a chain)?
int __fastcall LoOpcodeSatisfyXmmChainSeed(int op)
{
    switch (op) {
    case 0x2a9:
    case 0x2b0:
        return 1;
    }
    return 0;
}

// 10c4ab50: is `op` add/sub/and/or/xor (an element of a chain)?
int __fastcall LoOpcodeSatisfyXmmChainEle(int op)
{
    switch (op) {
    case 0x2a5: case 0x2a6: case 0x2aa: case 0x2ab: case 0x2ac:
        return 1;
    }
    return 0;
}

// 10c4ab90: find int64 shift chains that end in a 32-bit/xmm consumer and rewrite them to run in xmm registers
void __fastcall LoIdentifyXmmChain(FUNC* f)
{
    BLOCK* b;
    TUPLE *t, *s, *end, *use, *tail, *chain, *x, *x1;
    unsigned cl, n;
    unsigned char flg;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        end = b->first;
        for (t = b->end->u.ins.prev; t != end; t = t->u.ins.prev) {
            if (!(t->u.h.iflags & 1) || !((1 << (T_TY(t) >> 12)) & 0x1e) || (T_TY(t) & 0xfff) != 8)
                continue;
            cl = T_TY(t) >> 12;
            if (cl == 0xd || cl == 0xe || cl == 0xf)
                continue;
            if (T_OP(t) != OPSHL && T_OP(t) != OPSHR)
                continue;
            s = T_SRC(t);
            if (T_KIND(s->u.h.next ? s : s) == TK_ICONST && 0)
                continue;
            if (T_KIND(s) == TK_ICONST)
                continue;
            if (!(((1 << T_KIND(s)) & 6) && s->u.reg.sym->def != 0) &&
                !((T_KIND(s) == TK_SYM || T_KIND(s) == TK_REG) && s->u.reg.sym->base->ssr != 0))
                continue;
            x = T_DST(t);
            if (!((1 << T_KIND(x)) & 6) || x->u.reg.sym->def == 0)
                continue;
            use = TupFindUseSym(t, x->u.reg.sym, &x1);
            tail = t;
            if ((use->u.h.iflags & 1) && ((1 << (T_TY(use) >> 12)) & 0x1e) && (T_TY(use) & 0xfff) == 8)
                LoFindXmmChainTail(t, &tail, &use);
            if (use == 0)
                continue;
            flg = use->u.h.iflags & 1;
            if (flg &&
                    ((((1 << (T_TY(use) >> 12)) & 0x1e) && ((T_TY(use) & 0xfff) == 4 || (T_TY(use) & 0xfff) == 8)) ||
                     (T_TY(use) >> 12) == 0xd || (T_TY(use) >> 12) == 0xe || (T_TY(use) >> 12) == 0xf)) {
                XmmChainHead = 0;
                AbortXmmChain = 0;
                XmmChainAllocated = 0;
                LoWalkXmmChain(tail);
                if (XmmChainHead != 0) {
                    LoChangeXmmChainToXmmType(use);
                    if (flg && ((1 << (T_TY(use) >> 12)) & 0x1e) && (T_TY(use) & 0xfff) == 4) {
                        if (T_SRC(use) != 0) {
                            cl = T_TY(T_SRC(use)) >> 12;
                            if (cl != 0xd && cl != 0xe && cl != 0xf)
                                LoChangeSrcToXmmType(T_SRC(use), 0, use);
                        }
                        LoXmmRemoveDeadConvert(use);
                    } else if (flg && ((1 << (T_TY(use) >> 12)) & 0x1e) && (T_TY(use) & 0xfff) == 8) {
                        TUPLE *u0 = T_SRC(use), *u1 = T_DST(use);
                        if (u0 != 0) {
                            cl = T_TY(u0) >> 12;
                            if (cl != 0xd && cl != 0xe && cl != 0xf)
                                LoChangeSrcToXmmType(u0, 0, use);
                        }
                        if (((T_KIND(u1) == TK_SYM && u1->u.reg.sym->def == 0) || T_KIND(u1) == TK_INDIR)) {
                            cl = T_TY(u1) >> 12;
                            if (cl != 0xd && cl != 0xe && cl != 0xf)
                                LoChangeDstToXmmType(u1, 0, use);
                        }
                    } else if (flg) {
                        cl = T_TY(use) >> 12;
                        if ((cl == 0xd || cl == 0xe || cl == 0xf) && T_SRC(use) != 0) {
                            cl = T_TY(T_SRC(use)) >> 12;
                            if (cl != 0xd && cl != 0xe && cl != 0xf)
                                LoChangeSrcToXmmType(T_SRC(use), 0, use);
                        }
                    }
                }
                if (XmmChainAllocated != 0)
                    freemem(7);
            }
        }
    }
}

// 10c4af20: retype dst leaf `l` (edi) of `t` (ecx) to xmm type `ty` (eax, returned in the upper half; the upper
// 32-bit of the 64-bit return is the walker's current node and must be preserved) (regs: l edi, ty eax, t ecx)
void __fastcall LoChangeDstToXmmType(TUPLE* l, TY ty, TUPLE* t)
{
    TUPLE* n = TupChangeLeafType(l, ty);

    if (l != n)
        TupReplaceDst(t, l, n);
    T_TY(n) = ty;
    T_TY(t) = ty;
}

// 10c4af50: retype src leaf `l` (eax) of `t` (ecx) to xmm type `ty` (edx, returned in the upper half)
// (regs: l eax, ty edx, t ecx)
void __fastcall LoChangeSrcToXmmType(TUPLE* l, TY ty, TUPLE* t)
{
    int hasDef = 0;
    TUPLE *n;
    SYM* s;
    TUPLE* d;

    if ((T_KIND(l) == TK_SYM || T_KIND(l) == TK_REG) && l->u.reg.sym->def != 0)
        hasDef = 1;
    n = TupChangeLeafType(l, ty);
    if (l != n)
        TupReplaceSrc(t, l, n);
    T_TY(n) = ty;
    if (hasDef) {
        s = n->u.reg.sym;
        d = s->def;
        n->u.reg.reg = s;
        T_DST(d)->u.reg.reg = s;
    }
}

// 10c4afb0: copy a memory source of an xmm-chain tuple into an xmm tmp first (regs: which on the stack, t ecx;
// unused: eax, edx)
void __fastcall LoTupXmmMakeSrc(TY ty, TUPLE* unused, TUPLE* t, int first)
{
    TUPLE *l, *tmp, *mv, *d;
    int isSym, isIndir;
    unsigned cl;

    l = first ? T_SRC(t) : T_SRC(t)->u.h.next;
    if (l == 0)
        return;
    cl = T_TY(l) >> 12;
    if (cl == 0xd || cl == 0xe || cl == 0xf)
        return;
    isSym = ((T_KIND(l) == TK_SYM || T_KIND(l) == TK_REG) && l->u.reg.sym->base->ssr != 0);
    isIndir = (T_KIND(l) == TK_INDIR);
    if (!(isSym | isIndir))
        return;
    tmp = TupMakeTmpReg(ty);
    T_TY(tmp) |= 0xf000;
    mv = TupMakeUnary(0x291, ty, tmp, l, TupInsertBefore, t);
    T_TY(mv) |= 0xf000;
    d = T_DST(mv);
    if (isSym)
        LoChangeSrcToXmmType(T_SRC(mv), T_TY(T_SRC(mv)) | 0xf000, mv);
    if (d->u.reg.sym->base->equivNext == 0)
        d->u.reg.sym->def = mv;
    else
        SymSetSyDef(d->u.reg.sym, mv);
    mv->u.ins.line = t->u.ins.line;
    TupReplaceSrc(t, l, TupCopy(d));
}

// 10c4b0b0: retype the dst of a convert in a chain; its src follows (regs: t ebx)
void __fastcall LoTupleChangeConvertToXmmType(TUPLE* t)
{
    TY ty = T_TY(t);
    TY nty;
    TUPLE *s = T_SRC(t), *d;
    SYM* ns;
    unsigned short cl = (unsigned short)(ty >> 12);

    nty = ty;
    nty |= 0xf000;
    if (!(t->u.h.iflags & 1) || (cl != 0xd && cl != 0xe && cl != 0xf)) {
        d = T_DST(t);
        ns = SymMakeEquiv(d->u.reg.sym, nty, ty & 0xfff, 0);
        T_TY(d) = nty;
        d->u.reg.sym = ns;
        d->u.reg.reg = ns;
        T_TY(t) = nty;
    }
    if ((T_KIND(s) == TK_SYM || T_KIND(s) == TK_REG) && s->u.reg.sym->base->ssr != 0)
        LoChangeSrcToXmmType(s, T_TY(s) | 0xf000, t);
}

// 10c4b140: retype dst of `t` to xmm class, and its first / second source if asked (regs: t edi, ty ebx,
// srcA/srcB on the stack)
void __fastcall LoTupleChangeToXmmType(TUPLE* t, TY ty, int srcA, int srcB)
{
    TUPLE *d, *l;
    SYM* ns;
    TY cl;

    if (!(t->u.h.iflags & 1) ||
        ((cl = T_TY(t) >> 12) != 0xd && cl != 0xe && cl != 0xf)) {
        d = T_DST(t);
        ns = SymMakeEquiv(d->u.reg.sym, ty, T_TY(t) & 0xfff, 0);
        d->u.reg.sym = ns;
        d->u.reg.reg = ns;
        T_TY(d) = ty;
        T_TY(t) = ty | 0xf000;
    }
    if (srcA != 0 && (l = T_SRC(t)) != 0) {
        cl = T_TY(l) >> 12;
        if (cl != 0xd && cl != 0xe && cl != 0xf)
            LoChangeSrcToXmmType(l, ty, t);
    }
    if (srcB != 0 && (l = T_SRC(t)->u.h.next) != 0) {
        cl = T_TY(l) >> 12;
        if (cl != 0xd && cl != 0xe && cl != 0xf)
            LoChangeSrcToXmmType(l, ty, t);
    }
}

// 10c4b200: apply the xmm retyping to every recorded chain element (regs: t ebx, walker node edx -> eax/edx; the
// original returns the walker node, but modules.h declares the result void: see work/fleet/lower.md)
void __fastcall LoChangeXmmChainToXmmType(TUPLE* unused)
{
    XMMCHAINSTK* n;
    TUPLE *t, *a, *b, *d, *tmp, *mv;
    TY ty, xty;
    unsigned cl;

    for (n = XmmChainHead; n != 0; n = n->next) {
        t = n->a;
        a = n->b;
        b = n->c;
        ty = T_TY(t);
        xty = ty | 0xf000;
        lowerGenIntSSE2Scalar = 1;
        if (a != 0 && (!(a->u.h.iflags & 1) || ((cl = T_TY(a) >> 12) != 0xd && cl != 0xe && cl != 0xf)))
            LoTupleChangeConvertToXmmType(a);
        if (b != 0 && (!(b->u.h.iflags & 1) || ((cl = T_TY(b) >> 12) != 0xd && cl != 0xe && cl != 0xf))) {
            if ((T_TY(b) & 0xfff) == 4) {
                if (T_OP(b) != OPCONVERT) {
                    SYM* s = SymMakeTmpReg(xty);
                    tmp = TupAlloc(TK_REG);
                    T_OP(tmp) = OPREG;
                    T_TY(tmp) = xty;
                    tmp->u.reg.sym = s;
                    tmp->u.reg.reg = s;
                    T_TY(tmp) |= 0xf000;
                    mv = TupMakeUnary(0x291, xty, tmp, b, TupInsertBefore, t);
                    T_TY(mv) |= 0xf000;
                    mv->u.ins.line = t->u.ins.line;
                    SymSetSyDef(T_DST(mv)->u.reg.sym, mv);
                    TupReplaceSrc(t, T_SRC(t), TupCopy(T_DST(mv)));
                } else {
                    SYM* ns;
                    d = T_DST(b);
                    ns = SymMakeEquiv(d->u.reg.sym, xty, ty & 0xfff, 0);
                    d->u.reg.sym = ns;
                    d->u.reg.reg = ns;
                    T_TY(d) = xty;
                    T_TY(b) = ty | 0xf000;
                }
            } else {
                LoTupleChangeConvertToXmmType(b);
            }
        }
        if (a == 0)
            LoTupXmmMakeSrc(xty, 0, t, 1);
        if (b == 0)
            LoTupXmmMakeSrc(xty, 0, t, 0);
        LoTupleChangeToXmmType(t, xty, a, b);      // the original passes the raw a/b pointers as the src flags
    }
}

// 10c4b420: follow single-use chain of 8-byte int ops from `t` to its end; outputs tail tuple / consumer
// (regs: t eax, pUse edi, pTail on the stack)
void __fastcall LoFindXmmChainTail(TUPLE* t, TUPLE** pTail, TUPLE** pUse)
{
    TUPLE *prev, *cur = t, *d;
    unsigned op;

    *pTail = 0;
    *pUse = 0;
    for (;;) {
        op = T_OP(cur);
        if (op == OPASSIGN || op == OPCONVERT) {
            *pTail = prev;
            *pUse = cur;
            return;
        }
        if (!(cur->u.h.iflags & 1) || !((1 << (T_TY(cur) >> 12)) & 0x1e) || (T_TY(cur) & 0xfff) != 8)
            return;
        d = T_DST(cur);
        if (d == 0 || !((1 << T_KIND(d)) & 6))
            return;
        if (d->u.reg.sym->def == 0)
            return;
#pragma inline_depth(0)
        if (!LoOpcodeSatisfyXmmChainSeed(op) && !LoOpcodeSatisfyXmmChainEle(op))
            return;
#pragma inline_depth()
        prev = cur;
        cur = TupFindUseSym(prev, d->u.reg.sym, &d);
        *pTail = 0;
        *pUse = 0;
    }
}

// 10c4b500: remove a convert made dead by the xmm retyping (cvt back to int then assign)
void __fastcall LoXmmRemoveDeadConvert(TUPLE* t)
{
    TUPLE *dst = T_DST(t), *src = T_SRC(t), *use, *ud, *us, *x;
    SYM* sym = dst->u.reg.sym;
    SYM* ssym = src->u.reg.sym;
    unsigned sz, cl;

    if (!((1 << T_KIND(dst)) & 6) || sym->def == 0)
        return;
    use = TupFindUseSym(t, sym, &x);
    if (T_OP(use) != OPASSIGN)
        return;
    sz = T_TY(t) & 0xfff;
    if (sz != 4 && sz != 8)
        return;
    ud = T_DST(use);
    us = T_SRC(use);
    if (!((((1 << T_KIND(ud)) & 6) && ud->u.reg.sym->def != 0) ||
          (T_KIND(ud) == TK_SYM && ud->u.reg.sym->def == 0) || T_KIND(ud) == TK_INDIR) ||
        !((1 << T_KIND(us)) & 6))
        return;
    cl = T_TY(src) >> 12;
    if (cl != 0xd && cl != 0xe && cl != 0xf)
        return;
    cl = T_TY(use) >> 12;
    if (cl == 0xd || cl == 0xe || cl == 0xf)
        return;
    if (us->u.reg.sym != sym)
        return;
    us->u.reg.sym = SymMakeEquiv(ssym, T_TY(src), T_TY(us) & 0xfff, 0);
    us->u.reg.reg = us->u.reg.sym;
    T_TY(us) = (T_TY(src) ^ T_TY(us)) & 0xfff ^ T_TY(src);
    T_TY(use) = sym->ty;
    ud = T_DST(use);
    if ((T_KIND(ud) == TK_SYM && ud->u.reg.sym->def == 0) || T_KIND(ud) == TK_INDIR)
        LoChangeDstToXmmType(ud, T_TY(use), use);
    TupRemove(t);
}

// 10c4b670: give each tmp operand of a store-like tuple its own copy so SDSU needs no extra op
__declspec(noinline) void __fastcall LoAvoidExtraSdsuOp(TUPLE* l, TUPLE* t)
{
    TUPLE *s0, *s1, *v, *mv;

    if (Globopt_flag == 0 || FWvmSafe != 0)
        return;
    if (!((1 << T_KIND(l)) & 0x60))
        return;
    s0 = l->u.mem.base;
    if (!((s0 != 0 && ((1 << T_KIND(s0)) & 6) && s0->u.reg.sym->def != 0) ||
          (l->u.mem.index != 0 && ((1 << T_KIND(l->u.mem.index)) & 6) && l->u.mem.index->u.reg.sym->def != 0)))
        return;
    s1 = l->u.mem.index;
    if (s0 != 0 && ((1 << T_KIND(s0)) & 6) && s0->u.reg.sym->def != 0) {
        v = TupMakeTmpVar(0x1004);
        T_KIND(v) = TK_REG;
        T_OP(v) = OPREG;
        v->u.reg.reg = (SYM*)&DummyGlobreg;
        mv = TupMakeUnary(OP_MOV, 0x1004, v, s0, TupInsertBefore, t);
        TupReplaceSrc(t, s0, T_DST(mv));
    }
    if (l->u.mem.index != 0 && ((1 << T_KIND(l->u.mem.index)) & 6) && l->u.mem.index->u.reg.sym->def != 0) {
        v = TupMakeTmpVar(0x1004);
        T_KIND(v) = TK_REG;
        T_OP(v) = OPREG;
        v->u.reg.reg = (SYM*)&DummyGlobreg;
        mv = TupMakeUnary(OP_MOV, 0x1004, v, s1, TupInsertBefore, t);
        TupReplaceSrc(t, s1, T_DST(mv));
    }
}

