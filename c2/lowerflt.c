// c2.dll lowerflt.obj (F:\SP\vctools\compiler\utc\src\P2\x86\lowerflt.c): lowering of x87 floating point IL tuples
// ("_Fpstack" mode). LowerFloat walks the tuples of a function and gives every x87 operation machine form: it
// models the x87 register stack in _Fpstack/_Fptop (the SYM held in each slot), forces operands to ST(0)/ST(1)
// with fld/fxch, spills the stack when it would overflow (spill_fp_stack), turns float<->int converts into
// fld/fild/fist(p)/_ftol calls, expands float intrinsics (float_intrin) and emits the fcomi form of compares.
// It is only used when -QImapX87 is off (LoLowerTuple, lower.obj): by default the x87 tuples go through
// LoMapToMachine and fpreg.obj maps the GF registers. See docs/c2/x87.md and docs/c2/isel.md.
// FIRST DRAFT, written from the Ghidra decompilation and the disassembly; status per function in lowerflt.md.
// Functions are in the original address order, each with its VA. Built as C, /O2 /Gr, /GL + /LTCG.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4761 4047)

#define ICE_FILE C2_SRCDIR L"x86\\lowerflt.c"      // ICE(line): the original lowerflt.c's line numbers

/* ---- accessors for TUPLE [il.h; the same names lower.c / lowerw.c use] ---- */
#define T_KIND(t)  ((t)->u.h.kind)
#define T_OP(t)    ((t)->u.h.opcode)
#define T_TY(t)    ((t)->u.h.type)
#define T_SRC(t)   ((t)->u.instr.src)       // 0x28
#define T_DST(t)   ((t)->u.instr.dst)       // 0x2c
#define T_NEXT(t)  ((t)->u.h.next)          // 0x00
#define T_PREV(t)  ((t)->u.ins.prev)        // 0x10
#define L_SYM(l)   ((l)->u.reg.sym)         // TK_REG/TK_SYM leaf: SYM at 0x18
#define L_REG(l)   ((l)->u.reg.reg)         // TK_REG leaf: register SYM at 0x1c (== sym before allocation)
#define RAW8(p, off)   (*(u8*)((char*)(p) + (off)))      // fields il.h does not name yet [il.h]
#define RAW32(p, off)  (*(u32*)((char*)(p) + (off)))     // (may be unaligned: SSR_FUNC bytes 0x37..0x3a)
#define TKB(t) (1u << T_KIND(t))                         // kind bit: 6 = TK_REG | TK_SYM

/* ---- x87 machine opcodes [il.h; names from Opcode_name 0x10cdf220] ---- */
enum {
    OPX_FADD = 0x45, OPX_FMUL = 0x46, OPX_FSUB = 0x47, OPX_FSUBR = 0x48, OPX_FDIV = 0x49, OPX_FDIVR = 0x4a,
    OPX_FADDP = 0x4b, OPX_FMULP = 0x4c, OPX_FSUBP = 0x4d, OPX_FSUBRP = 0x4e, OPX_FDIVP = 0x4f, OPX_FDIVRP = 0x50,
    OPX_FILD = 0x56, OPX_FIST = 0x5a, OPX_FISTP = 0x5b, OPX_FCOM = 0x5c, OPX_FCOMP = 0x5d, OPX_FCOMPP = 0x5e,
    OPX_FXCH = 0x5f, OPX_FLD = 0x60, OPX_FST = 0x62, OPX_FSTP = 0x63, OPX_FNSTSW = 0x6e,
    OPX_FABS = 0x76, OPX_FCHS = 0x77, OPX_FLDZ = 0x7f, OPX_FLDLG2 = 0x83, OPX_FLDLN2 = 0x84,
    OPX_FPATAN = 0x86, OPX_FPTAN = 0x88, OPX_FLD1 = 0x94, OPX_SAHF = 0xae, OPX_LAHF = 0xa6, OPX_TEST = 0x33,
    OPX_FUCOMPP = 0xd3, OPX_FCOMI = 0x107, OPX_FCOMIP = 0x108, OPX_FUCOMIP = 0x10a, OPX_FISTTP = 0x1a5,
    OPX_FYL2X = 0x91, OPX_FYL2XP1 = 0x92, OPX_FPREM = 0x87, OPX_FSCALE = 0x8a, OPX_FPREM1 = 0xd4,
    OPX_MOVSS = 0x125
};
#define OP_AND 0x2e         // x86 machine and / or (Opcode_name)
#define OP_OR  0x30
#define OP_NOP_TUPLE  0x274         // OPILLEGAL: the tuple is dead (the caller removes it)

/* ---- registers [regalloc.h]: RegSym[0x2f..] are ST0.., 0x75 the flags, 0x15 ah (lahf result), 9 ax ---- */
#define RS_ANY   (&RegSym[0])
#define RS_EAX   (&RegSym[1])
#define RS_ST(i) (&RegSym[0x2f + (i)])
#define ST0 RS_ST(0)
#define ST1 RS_ST(1)
#define ST2 RS_ST(2)
#define RS_FLAGS (&RegSym[0x75])    // 0x10d0cb50
#define RS_AH    (&RegSym[0x15])    // 0x10d0a750
#define RS_AX    (&RegSym[9])       // 0x10d0a2d0

/* ---- globals [c2.h] ---- */

#define F_INTRIN_OK(f) ((f)->pragstat & 0x1000)       // FUNC.pragstat bit 12 [il.h]: set = no inline intrinsics

/* ---- types [il.h / lowerw.c] ---- */

/* ---- prototypes of other modules, argument lists as the callers use them [c2.h] ---- */

/* lower.c's CONST_CVT call shape: the type is both in edx and on the stack in the original */
#define CONST_CVT(c, ty) const_cvt((c), (ty), 0)

/* a TK_REG leaf whose symbol is a temp with a defining tuple: its value lives on the x87 stack */
#define ISST(l)  (T_KIND(l) == TK_REG && L_SYM(l)->kind == SK_TMP && L_SYM(l)->def != 0)
/* the same test, kinds 1/2 */
#define ISTMPDEF(l) (((1u << T_KIND(l)) & 6) && L_SYM(l)->def != 0)
/* SYM.def for a symbol with an equivalence chain goes through SymSetSyDef */
#define SET_DEF(s, i) do { if ((s)->base->equivNext == 0) (s)->def = (i); else SymSetSyDef((s), (i)); } while (0)
/* swap the first two source operands of t */
#define SWAP_SRCS(t) do { TUPLE* a_ = T_SRC(t); TUPLE* b_ = T_NEXT(a_); T_SRC(t) = b_; T_NEXT(a_) = T_NEXT(b_); T_NEXT(b_) = a_; } while (0)
/* replace the retyped size field of t's type with that of leaf l */
#define SIZE_FROM(t, l) (T_TY(t) = (T_TY(t) & 0xf000) | (T_TY(l) & 0xfff))
/* the instruction before/after hooks of the TupMake* constructors */
/* allocate ST0 for the result of `i`: spill when the stack is full, then push its destination (ICE `line` on overflow) */
#define FP_ALLOC_DST(i, line) do {                                                                          \
    if (Fptop == 7) spill_fp_stack((i), 1, 0);                                                              \
    if (T_KIND(T_DST(i)) == TK_REG) {                                                                       \
        if (Fptop > 6) ICE(line);                                                                           \
        Fptop++; Fpstack[Fptop] = L_SYM(T_DST(i)); L_REG(T_DST(i)) = ST0;                                   \
    } else LoForceDst((i), ST0);                                                                            \
} while (0)
/* the first source of t is consumed from the top of the stack: it is already there, or fld it */
#define FP_SRC_TO_ST0(t) do {                                                                               \
    if (ISST(T_SRC(t))) { Fpstack[Fptop] = 0; L_REG(T_SRC(t)) = ST0; }                                      \
    else force_src1_to_st0(t);                                                                              \
} while (0)

/* every function of lowerflt.obj, so that calls in address order see the right types [lower.h or c2.h].
   regs: = the register convention LTCG gave it in c2.dll */

/* x87 IL opcode -> x87 machine opcode (LfFpOpTab): the original scans until it matches */
static int LfFpOpcode(int op)
{
    const int* p = LfFpOpTab;
    int k = OPADD;
    while (op != k) {
        p += 2;
        k = p[0];
    }
    return p[1];
}

// SymMakeTmpReg (sym.obj 10bef6c0) with SymAlloc(SK_TMP)'s no-free-list case inlined (TupMakeTmpReg in tuple.obj
// leaves it as a call; here c2 has the whole allocation inline)
__forceinline static SYM* LfMakeTmpInl(TY ty)
{
    BESYMTAB* t = BESymTab;
    SYM* s = t->freeTmp;
    u32 size = ty & 0xfff;
    u32 v;
    u32 key;
    int n = 0;

    if (s != 0) {
        t->freeTmp = s->u28.freeNext;
        key = s->key;
        memset(s, 0, sizeof(SYM));
        s->key = key;
    } else {
        if (t->curTmp == 0 || t->curTmp->bump >= t->curTmp->end) {
            t->curTmp = SymAllocPool();
            t = BESymTab;
        }
        s = t->curTmp->bump;
        t->curTmp->bump = s + 1;
    }
    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    v = size != 0 ? size * 2 - 1 : 4;
    while ((v >>= 1) != 0)
        n++;
    s->alignCode = MscRestrictAlign(ty, n + 1);
    return s;
}

// 0x10c4b7b0: machine opcode of intrinsic/IL opcode `inum` (LfInumTab, scanned until it matches)
unsigned long __fastcall LfInumToOp(int inum)
{
    const int* p = LfInumTab;
    int k = 0x28d;
    while (k != inum) {
        p += 2;
        k = p[0];
    }
    return p[1];
}

// 0x10c4b7d0: load t's first source into a new ST0 temp (fld; fldz/fld1 for the constants 0.0/1.0 when optimizing
// for size) and make that temp the source
void __fastcall force_src1_to_st0(TUPLE* t)
{
    TUPLE* nl;
    TUPLE* prev;

    if (Speed == 0 && T_KIND(T_SRC(t)) == TK_FCONST) {
        if (_FMcompare(&T_SRC(t)->u.fcon.value[0], 1, &Flzero) != 0)
            nl = LoLdsrcTmpreg(OPX_FLDZ, t, T_SRC(t), ST0);
        else if (_FMcompare(&T_SRC(t)->u.fcon.value[0], 1, &Flone) != 0)
            nl = LoLdsrcTmpreg(OPX_FLD1, t, T_SRC(t), ST0);
        else
            nl = LoLdsrcTmpreg(OPX_FLD, t, T_SRC(t), ST0);
    } else
        nl = LoLdsrcTmpreg(OPX_FLD, t, T_SRC(t), ST0);
    if (Fptop == 7)
        spill_fp_stack(T_PREV(t), 1, 0);
    prev = T_PREV(t);
    if (T_KIND(T_DST(prev)) != TK_REG)
        LoForceDst(prev, ST0);
    else {
        if (Fptop < 7) {
            Fptop++;
            Fpstack[Fptop] = L_SYM(nl);
            L_REG(nl) = ST0;
        } else {
            ICE(0x85);
        }
    }
    TupReplaceSrc(t, T_SRC(t), nl);
    Fpstack[Fptop] = 0;
}

// 0x10c4b8e0: make room on the x87 stack: spill n values (counting down from slot Fptop - skip). If `t` is an fld whose
// next instruction already uses the top value, spill just the slot below it
void __fastcall spill_fp_stack(TUPLE* t, int n, int skip)
{
    int top = Fptop;
    int i = 0;
    int pos;

    if (T_OP(t) == OPX_FLD && (T_NEXT(t)->u.h.iflags & 1) != 0 && TupFindSrcSym(T_NEXT(t), Fpstack[top]) != 0) {
        spill_fp_stackreg(t, top - 1);
        return;
    }
    for (pos = top - skip; pos >= 0; pos--) {
        spill_fp_stackreg(t, pos);
        if (++i == n)
            break;
    }
}

// 0x10c4b940: spill the value in x87 slot `pos`: close the gap in Fpstack, make a temp memory home for it, `fstp` it
// after its definition and make its next use (after t) read the home instead
// the original inlines SymMakeTmpReg's simple SymAlloc case for the spill home
static __forceinline SYM* LfSpillTmp(TY ty)
{
    SYM* s = SymAlloc(SK_TMP);
    u32 size = ty & 0xfff;
    u32 v = size != 0 ? size * 2 - 1 : 4;
    int n = 0;
    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    while ((v >>= 1) != 0)
        n++;
    s->alignCode = MscRestrictAlign(ty, n + 1);
    return s;
}
// TupAlloc(TK_SYM) inlined: the original opens the free-list fast path here
static __forceinline TUPLE* LfSpillSymLeaf(TY ty, SYM* home)
{
    unsigned size = TupKindSize[TK_SYM];
    TUPLE* t = TupSizeFreeList[size];
    if (t) {
        TupSizeFreeList[size] = t->u.h.next;
    } else if ((t = TupSizeFreeList[size + 4]) != 0) {
        TupSizeFreeList[size + 4] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, size);
        t->u.h.kind = TK_SYM;
    }
    memset(t, 0, size);
    t->u.h.kind = TK_SYM;
    T_OP(t) = OPLOCAL;
    T_TY(t) = ty;
    L_SYM(t) = home;
    return t;
}
void __fastcall spill_fp_stackreg(TUPLE* t, int pos)
{
    SYM* stsym = Fpstack[pos];
    TUPLE* use;
    TUPLE* found = 0;
    TUPLE* nl;
    TUPLE* def;
    TUPLE* st;
    SYM* home;
    TY ty;

    Fpstack[pos] = 0;
    if (pos < Fptop)
        memmove(&Fpstack[pos], &Fpstack[pos + 1], (Fptop - pos) * sizeof(SYM*));
    use = T_NEXT(t);
    Fptop--;
    while (use != 0) {
        if ((use->u.h.iflags & 1) != 0) {
            found = TupFindSrcSym(use, stsym);
            if (found != 0)
                break;
        }
        use = T_NEXT(use);
    }
    ty = T_TY(found);
    home = LfSpillTmp(ty);
    nl = LfSpillSymLeaf(ty, home);
    def = stsym->def;
    if (T_OP(def) == 0x88)          // fptan: its result follows the extra fld1
        def = T_NEXT(def);
    st = TupMakeUnary(OPX_FSTP, ty, nl, found, TupInsertAfter, def);
    L_REG(T_SRC(st)) = ST0;
    if (ty != T_TY(T_SRC(st))) {
        T_TY(T_SRC(st)) = ty;
        L_SYM(T_SRC(st)) = SymMakeEquiv(L_SYM(T_SRC(st)), ty, ty & 0xfff, 0);
    }
    TupReplaceSrc(use, found, nl);
}

// 0x10c4bb50: a two-operand arithmetic op (t's opcode is fadd/fmul/fsub/fdiv): pick the pop form and the operand order from
// which of the sources are on the stack and which is on top; the result goes in ST0 of the stack
void __fastcall handle_binary_fp(TUPLE* t)
{
    TUPLE* s0 = T_SRC(t);
    TUPLE* s1;

    if (ISST(s0)) {
        s1 = T_NEXT(s0);
        if (ISST(s1)) {
            int onTop = (Fpstack[Fptop]->base == L_SYM(s1)->base);
            Fpstack[Fptop] = 0;
            if (onTop) {      // src1 is on top: fxxxp st(1), st(0) computes src0 op src1
                L_REG(s1) = ST0;
                L_REG(T_SRC(t)) = ST1;
                Fpstack[Fptop - 1] = 0;
                Fptop--;
                switch (T_OP(t)) {
                case OPX_FADD:  T_OP(t) = OPX_FADDP; break;
                case OPX_FMUL:  T_OP(t) = OPX_FMULP; break;
                case OPX_FSUB:  T_OP(t) = OPX_FSUBP; break;
                case OPX_FDIV:  T_OP(t) = OPX_FDIVP; break;
                default: __assume(0);
                }
            } else {                                    // src0 is on top: swap the operands and use the reversed pop form
                L_REG(T_SRC(t)) = ST0;
                Fpstack[Fptop] = 0;
                L_REG(T_NEXT(T_SRC(t))) = ST1;
                Fpstack[Fptop - 1] = 0;
                Fptop--;
                switch (T_OP(t)) {
                case OPX_FADD:  T_OP(t) = OPX_FADDP; break;
                case OPX_FMUL:  T_OP(t) = OPX_FMULP; break;
                case OPX_FSUB:  T_OP(t) = OPX_FSUBRP; break;
                case OPX_FDIV:  T_OP(t) = OPX_FDIVRP; break;
                default: __assume(0);
                }
                { TUPLE* a_ = T_SRC(t); TUPLE* b_ = T_NEXT(a_); TUPLE* c_ = T_NEXT(b_); T_SRC(t) = b_; T_NEXT(b_) = a_; T_NEXT(a_) = c_; }
            }
        } else {                                        // src1 in memory: fop mem
            Fpstack[Fptop] = 0;
            L_REG(T_SRC(t)) = ST0;
        }
    } else {
        s1 = T_NEXT(s0);
        if (T_KIND(s1) == TK_REG && L_SYM(s1)->kind == SK_TMP && L_SYM(s1)->def != 0) {     // only src1 on the stack
            Fpstack[Fptop] = 0;
            L_REG(T_NEXT(T_SRC(t))) = ST0;
            switch (T_OP(t)) {                          // memory first: swap, reversed forms for the non-commutative ops
            case OPX_FADD: case OPX_FMUL: break;
            case OPX_FSUB: T_OP(t) = OPX_FSUBR; break;
            case OPX_FDIV: T_OP(t) = OPX_FDIVR; break;
            default: __assume(0);
            }
            { TUPLE* a_ = T_SRC(t); TUPLE* b_ = T_NEXT(a_); TUPLE* c_ = T_NEXT(b_); T_SRC(t) = b_; T_NEXT(b_) = a_; T_NEXT(a_) = c_; }
        } else {
            force_src1_to_st0(t);
        }
    }
    if (T_KIND(T_DST(t)) != TK_REG) {
        LoForceDst(t, ST0);
        Fptop--;
        return;
    }
    L_REG(T_DST(t)) = ST0;
    Fpstack[Fptop] = L_SYM(T_DST(t));
}

// 0x10c4bda0: lower one x87 tuple (the driver, LoLowerTuple, calls it for opcodes with Opcode_dope bit 0). Returns the
// tuple to continue from.
TUPLE* __fastcall LowerFloat(TUPLE* t)
{
    TUPLE *s0, *s1, *d, *u, *c, *n, *p, *q, *nl;
    TUPLE* leaf = 0;
    TUPLE* leaf2 = 0;
    SYM* tmp;
    SYM* sy;
    int top, i;
    TY ty, sty, dty;
    unsigned cls, scls, size, ssize;
    int isInt, narrow, needSpill;
    int inl, qifist, small;

    if (FindFltMov(t) != 0 && Speed != 0)
        return t;
    switch (T_OP(t)) {      // commutative ops: a memory operand goes second
    case OPADD: case OPMUL: case 0x2aa: case 0x2ab: case 0x2ac: case OPEQ: case OPNE:
        s0 = T_SRC(t);
        if (((1u << T_KIND(s0)) & 0x60) != 0 && ((1u << T_KIND(T_NEXT(s0))) & 0x1e) != 0) {
            TupUnlinkSrc(t, s0);
            TupAppendSrc(t, s0);
        }
    }
    switch (T_OP(t)) {
    case OPARG:                                         // 0x28a: push an x87 argument on the stack
        s0 = T_SRC(t);
        if ((T_TY(s0) & 0xf000) != 0xe000) {
            if (ISST(s0)) {
                Fpstack[Fptop] = 0;
                L_REG(T_SRC(t)) = ST0;
            } else
                force_src1_to_st0(t);
            u = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
            if (T_OP(u) == OPINTRINSIC && u->u.intrin.intrin != 0xc4) {
                Fpstack[Fptop] = L_SYM(T_SRC(t));
                L_REG(T_SRC(t)) = ST0;
                L_SYM(leaf) = L_SYM(T_SRC(t));
                T_OP(t) = OP_NOP_TUPLE;
                return t;
            }
            Fptop--;
            return t;
        }
        break;
    case OPASSIGN:                                      // 0x28d
        if ((Module->flags44c & MODFLAG_MAPX87) != 0) {
            T_OP(t) = LfFpOpcode(T_OP(t));
            handle_binary_fp(t);
            return t;
        }
        d = T_DST(t);
        if (!ISST(d)) {                                 // store to memory: fstp
            T_OP(t) = OPX_FSTP;
            top = Fptop;
            if (ISST(T_SRC(t))) {
                Fptop--;
                Fpstack[top] = 0;
                L_REG(T_SRC(t)) = ST0;
                return t;
            }
            force_src1_to_st0(t);
            Fptop--;
            return t;
        }
        T_OP(t) = OPX_FLD;
        if (ISST(T_SRC(t))) {                           // stack temp to stack temp: rename the use
            u = TupFindUseSym(t, L_SYM(d), &leaf);
            TupReplaceSrc(u, leaf, T_SRC(t));
            T_OP(t) = OP_NOP_TUPLE;
            return t;
        }
        if (Fptop == 7)
            spill_fp_stack(t, 1, 0);
        if (T_KIND(T_DST(t)) == TK_REG) {
            if (Fptop > 6) ICE(0x166);
            Fptop++;
            Fpstack[Fptop] = L_SYM(T_DST(t));
            L_REG(T_DST(t)) = ST0;
            return t;
        }
        LoForceDst(t, ST0);
        return t;
    case OPCONVERT:                                     // 0x291
        s0 = T_SRC(t);
        if (T_KIND(s0) == TK_ICONST) {
            if (TY_SIZE(T_TY(s0)) != 8) {               // narrow integer constant: fold the conversion
                s0->u.leaf.lflags &= 0xef;
                T_SRC(t) = 0;
                c = CONST_CVT(s0, T_TY(T_DST(t)));
                u = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
                TupReplaceSrc(u, leaf, c);
                T_OP(t) = OP_NOP_TUPLE;
                return t;
            }
            // 64-bit constant: store the two halves into a temp and convert from memory
            tmp = SymMakeTmpReg(0x1008);
            c = TupMakeIntConst(0x1004, s0->u.icon.value);
            TupMakeUnary(OPASSIGN, 0x1004, TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(tmp, 0x1004, 4, 0)), c,
                         TupInsertBefore, t);
            c = TupMakeIntConst(0x1004, s0->u.icon.value >> 32);
            TupMakeUnary(OPASSIGN, 0x1004, TupMakeSym(OPLOCAL, 0x1004, SymMakeEquiv(tmp, 0x1004, 4, 4)), c,
                         TupInsertBefore, t);
            TupReplaceSrc(t, T_SRC(t), TupMakeSym(OPLOCAL, 0x1008, tmp));
        }
        ty = T_TY(t);
        cls = ty >> 12;
        if (cls == 5 && (T_TY(T_SRC(t)) & 0xf000) == 0x5000) {      // float -> float
            dty = T_TY(T_DST(t));
            ssize = T_TY(T_SRC(t)) & 0xfff;
            narrow = 0;
            if ((dty & 0xfff) < ssize) {                // narrowing: free when the result is stored right away
                n = T_NEXT(t);
                narrow = 1;
                if (T_OP(n) == OPASSIGN && !ISST(T_DST(n))) {
                    if (((1u << T_KIND(T_SRC(n))) & 6) != 0 && L_SYM(T_DST(t)) == L_SYM(T_SRC(n)) && T_TY(n) == dty)
                        narrow = 1;
                    else
                        narrow = 0;
                } else
                    narrow = 0;
            } else
                narrow = 1;
            s0 = T_SRC(t);
            if (!ISST(s0)) {
                if (narrow) {                           // fld the source in the destination's size
                    T_OP(t) = OPX_FLD;
                    SIZE_FROM(t, s0);
                    FP_ALLOC_DST(t, 0x2b0);
                    return t;
                }
                force_src1_to_st0(t);
                Fpstack[Fptop] = L_SYM(T_SRC(t));
                L_REG(T_SRC(t)) = ST0;
            }
            top = Fptop;
            if (!ISST(T_DST(t))) {                      // result goes to memory: fstp
                if (narrow) {
                    T_OP(t) = OPX_FSTP;
                    Fpstack[top] = 0;
                    Fptop = top - 1;
                    L_REG(T_SRC(t)) = ST0;
                    return t;
                }
            } else if (narrow) {                        // result is a stack temp: its uses read the source's slot
                TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
                L_SYM(leaf) = SymMakeEquiv(L_SYM(T_SRC(t)), T_TY(leaf), T_TY(leaf) & 0xfff, 0);
                L_REG(leaf) = L_REG(T_SRC(t));
                T_OP(t) = OP_NOP_TUPLE;
                return t;
            }
            if (!narrow || ISST(T_DST(t)) ) {
                // narrowing with a stack result: round through a memory temp (fstp tmp; fld tmp)
                Fpstack[top] = 0;
                L_REG(T_SRC(t)) = ST0;
                c = TupMakeTmpVar(T_TY(T_DST(t)));
                TupMakeUnary(OPX_FSTP, T_TY(T_DST(t)), c, T_SRC(t), TupInsertBefore, t);
                T_OP(t) = OPX_FLD;
                TupReplaceSrc(t, T_SRC(t), c);
                d = T_DST(t);
                if (T_KIND(d) != TK_REG) {
                    LoForceDst(t, ST0);
                    Fptop--;
                    return t;
                }
                L_REG(d) = ST0;
                Fpstack[Fptop] = L_SYM(T_DST(t));
                return t;
            }
        }
        s0 = T_SRC(t);
        if (cls == 0xe) {                               // float -> SSE class (movss/movsd)
            if (ISST(s0)) {
                Fpstack[Fptop] = 0;
                Fptop--;
                L_REG(s0) = ST0;
                c = TupMakeTmpVar(ty);
                TupMakeUnary(OPX_FSTP, ty, c, s0, TupInsertBefore, t);
                s0 = TupReplaceSrc(t, s0, c);
                T_TY(s0) = ty;
            } else {
                T_TY(s0) = ty;
                if (T_KIND(s0) != TK_SYM)
                    goto cvt_sse_done;
            }
            L_SYM(s0) = SymMakeEquiv(L_SYM(s0), ty, ty & 0xfff, 0);
cvt_sse_done:
            T_OP(t) = ((T_TY(t) & 0xfff) != 4 ? 100 : 0) + OPX_MOVSS;
            return LoLegalizeTuple(t);
        }
        sty = T_TY(s0);
        scls = sty >> 12;
        if (scls == 0xe) {                              // SSE class -> float
            d = T_DST(t);
            if (ISST(d)) {
                c = TupMakeTmpVar(T_TY(t));
                u = TupMakeUnary(OPASSIGN, T_TY(t), c, d, TupInsertAfter, t);
                SET_DEF(L_SYM(d), u);
                d = TupReplaceDst(t, d, c);
                T_TY(d) = sty;
            } else {
                T_TY(d) = sty;
                if (T_KIND(d) != TK_SYM)
                    goto cvt_from_sse_done;
            }
            L_SYM(d) = SymMakeEquiv(L_SYM(d), sty, sty & 0xfff, 0);
cvt_from_sse_done:
            ty = T_TY(t);
            T_TY(t) = sty;
            T_OP(t) = ((ty & 0xfff) != 4 ? 100 : 0) + OPX_MOVSS;
            return LoLegalizeTuple(t);
        }
        isInt = (scls == 1);
        if (cls == 5) {                                 // int -> float
            if (!isInt) {
                ssize = sty & 0xfff;
                if (ssize < 5) {                        // unsigned <= 32 bit: helper intrinsic 0x6f6 (when optimizing)
                    if (Globopt_flag != 0 && FWvmSafe == 0) {
                        if (!ISST(s0)) {
                            c = TupMakeTmpUnary(OP_MOV, T_TY(s0), s0, TupInsertBefore, t);
                            TupReplaceSrc(t, s0, T_DST(c));
                        }
                        T_OP(t) = OPHARDINTRIN;
                        c = TupMakeIntConst(0x1004, 0x6f6);
                        T_NEXT(c) = T_SRC(t);
                        T_SRC(t) = c;
                        c->u.leaf.lflags |= 0x10;
                        d = TupMakeTmpVar(0x2004);
                        d->u.leaf.lflags |= 0x40;
                        TupAppendDst(t, d);
                        TupAppendDst(t, TupMakePhysReg(0x75, 0x9000));
                        TupVolatilize(t, 1);
                        FP_ALLOC_DST(t, 0x382);
                        if (Precision_flag != 0
                            && ((((1u << T_KIND(T_DST(t))) & 6) == 0 || L_SYM(T_DST(t))->def == 0
                                 || T_OP(TupFindUseSym(t, L_SYM(T_DST(t)), &leaf)) != OPASSIGN)
                                && Fptop >= 0))
                            spill_fp_stack(t, 1, 0);
                        if (PogoFlag != 0)
                            FPogoAnyLateIntrinsics = 1;
                        return t;
                    }
                    goto cvt_int_to_float;
                }
                // unsigned 64 bit: fild as signed, then add 2^64 when the sign bit was set
                if (!ISST(s0)) {
                    c = TupMakeTmpUnary(OP_MOV, 0x2008, s0, TupInsertBefore, t);
                    nl = TupCopy(T_DST(c));
                    LoMapI64(c);
                } else
                    nl = s0;
                tmp = 0;
                d = TupMakeTmpVar(0x2008);                  // first temp: value with the sign bit cleared
                u = TupMakeUnary(OP_MOV, 0x2008, d, nl, TupInsertBefore, t);
                p = TupCopy(d);
                LoMapI64(u);
                q = TupMakeTmpVar(0x2008);                  // second temp: the sign bit alone in the high word
                leaf = TupMakeSym(OPLOCAL, 0x2004, SymMakeEquiv(L_SYM(p), 0x2004, 4, 4));
                leaf2 = TupMakeSym(OPLOCAL, 0x2004, SymMakeEquiv(L_SYM(q), 0x2004, 4, 4));
                c = TupMakeTmpUnary(OP_MOV, 0x2004, leaf, TupInsertBefore, t);
                TupMakeUnary(OP_MOV, 0x2004, leaf2, T_DST(c), TupInsertBefore, t);
                TupMakeBinary(OP_AND, 0x2004, leaf, leaf, TupMakeIntConst(0x2004, 0x7fffffff), TupInsertBefore, t);
                n = TupMakeTmpUnary(OPX_FILD, T_TY(t), p, TupInsertBefore, t);
                FP_ALLOC_DST(n, 0x348);
                TupMakeBinary(OP_AND, 0x2004, leaf2, leaf2, TupMakeIntConst(0x2004, 0x80000000), TupInsertBefore, t);
                TupMakeUnary(OP_MOV, 0x2004, TupMakeSym(OPLOCAL, 0x2004, SymMakeEquiv(L_SYM(q), 0x2004, 4, 0)),
                             TupMakeIntConst(0x2004, 0), TupInsertBefore, t);
                c = TupMakeTmpUnary(OPX_FILD, T_TY(t), q, TupInsertBefore, t);
                FP_ALLOC_DST(c, 0x351);
                u = TupMakeTmpUnary(OPX_FCHS, T_TY(t), T_DST(c), TupInsertBefore, t);
                Fpstack[Fptop] = 0;
                L_REG(T_SRC(u)) = ST0;
                if (T_KIND(T_DST(u)) == TK_REG) {
                    L_REG(T_DST(u)) = ST0;
                    Fpstack[Fptop] = L_SYM(T_DST(u));
                } else {
                    LoForceDst(u, ST0);
                    Fptop--;
                }
                T_OP(t) = OPX_FADD;
                TupReplaceSrc(t, T_SRC(t), T_DST(u));
                TupAppendSrc(t, T_DST(n));
                handle_binary_fp(t);
                if (Precision_flag == 0)
                    return t;
                top = Fptop;
                if (((1u << T_KIND(T_DST(t))) & 6) == 0 || L_SYM(T_DST(t))->def == 0)
                    goto cvt_spill_check;
                u = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
                if (T_OP(u) == OPASSIGN)
                    return t;
cvt_spill_check:
                if (Fptop < 0)
                    return t;
                spill_fp_stack(t, 1, 0);
                return t;
            }
cvt_int_to_float:
            // signed (or small unsigned) integer: fild from memory
            needSpill = 0;
            if (Precision_flag != 0) {
                needSpill = 1;
                if (((1u << T_KIND(T_DST(t))) & 6) != 0 && L_SYM(T_DST(t))->def != 0) {
                    u = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
                    if (T_OP(u) == OPASSIGN)
                        needSpill = 0;
                }
            }
            s0 = T_SRC(t);
            if (!ISST(s0)) {
                if (isInt || (T_TY(s0) & 0xfff) > 4) {  // fild reads the operand directly
                    T_OP(t) = OPX_FILD;
                    SIZE_FROM(t, s0);
                    if (Fptop == 7)
                        spill_fp_stack(t, 1, 0);
                    if (T_KIND(T_DST(t)) == TK_REG) {
                        if (Fptop > 6) ICE(0x3ac);
                        Fptop++;
                        Fpstack[Fptop] = L_SYM(T_DST(t));
                        L_REG(T_DST(t)) = ST0;
                    } else
                        LoForceDst(t, ST0);
                    if (Precision_flag != 0 && needSpill && Fptop >= 0)
                        spill_fp_stack(t, 1, 0);
                    return t;
                }
                LoForceSrc(t, s0, RS_ANY);              // 32 bit unsigned: into a register first
            }
            FP_ALLOC_DST(t, 0x3ba);
            // the value is stored to a memory temp (zero extended to 64 bit when unsigned) and fild reads it
            if (!isInt) {
                ty = (T_TY(T_SRC(t)) & 0xf004) | 4;
                size = (T_TY(T_SRC(t)) & 0xf008) | 8;
                tmp = SymMakeTmpReg(size);
                sy = SymMakeEquiv(tmp, ty, 0, 0);
            } else {
                ty = T_TY(T_SRC(t));
                size = ty;
                tmp = SymMakeTmpReg(ty);
                sy = tmp;
            }
            c = TupMakeUnary(OP_MOV, ty, TupMakeSym(OPLOCAL, ty, sy), T_SRC(t), TupInsertBefore, t);
            if ((ty & 0xfff) == 8)
                LoMapI64(c);
            if (!isInt)
                TupMakeUnary(OP_MOV, 0x2004, TupMakeSym(OPLOCAL, 0x2004, SymMakeEquiv(tmp, 0x2004, 4, 4)),
                             TupMakeIntConst(0x2004, 0), TupInsertBefore, t);
            TupReplaceSrc(t, T_SRC(t), TupMakeSym(OPLOCAL, size, tmp));
            T_OP(t) = OPX_FILD;
            if (Precision_flag == 0 || needSpill == 0)
                return c;
            if (Fptop < 0)
                return c;
            spill_fp_stack(t, 1, 0);
            return c;
        }
        // float -> integer
        ty = T_TY(t);
        size = ty & 0xfff;
        qifist = (Module->flags44c & MODFLAG_QIFIST) != 0;
        small = (size < 5 && (ty >> 12) != 2);
        inl = 0;
        if (size < 5 && (ty >> 12) == 2 && Speed != 0 && !qifist)
            inl = 1;
        if (!inl && (!qifist || ty == 0x2008))
            LoForceDst(t, RS_EAX);
        FP_SRC_TO_ST0(t);
        Fptop--;
        if (qifist && T_TY(t) != 0x2008) {              // /QIfist: fist(p) to a memory temp, then reload
            tmp = SymMakeTmpReg(0x1008);
            nl = TupMakeSym(OPLOCAL, 0x1008, tmp);
            c = TupMakeSym(OPLOCAL, T_TY(T_DST(t)), SymMakeEquiv(tmp, T_TY(T_DST(t)), T_TY(T_DST(t)) & 0xfff, 0));
            nl->u.leaf.lflags2 |= 8;
            c->u.leaf.lflags2 |= 8;
            u = TupMakeUnary(((~(Module->flags44c >> 27)) & 1) | OPX_FIST, 0x1008, nl, T_SRC(t), TupInsertAfter, t);
            TupAppendDst(u, TupMakePhysReg(0x2f, T_TY(T_SRC(t))));
            p = TupMakeUnary(OPASSIGN, T_TY(c), T_DST(t), c, TupInsertAfter, u);
            if (((1u << T_KIND(T_DST(p))) & 6) != 0 && L_SYM(T_DST(p))->def != 0)
                SET_DEF(L_SYM(T_DST(p)), p);
            T_DST(t) = 0;
            TupRemove(t);
            return p;
        }
        if (inl && ((1u << T_KIND(T_SRC(t))) & 6) != 0 && L_SYM(T_SRC(t))->def != 0)
            return LoInlineFtol(t);
        if ((Module->flags44c & MODFLAG_QIFTOL) != 0) {
            c = TupMakeUserAddr(libentry("__ftol", 0, 0));
            c->u.sym.u.ssr->flags |= 0x10000;
            return LoChangeToCall(t, 0, c, 0);
        }
        SsrFtol2 = libentry(small ? ((CurFunc->pragstat & 0x10000) ? "__ftol2_sse_excpt" : "__ftol2_sse") : "__ftol2", 0, 0);
        c = TupMakeUserAddr(SsrFtol2);
        c->u.sym.u.ssr->flags |= 0x10000;
        p = LoChangeToCall(t, 0, c, 0);
        n = TupMakeExcept(OPSIDEEFFECT, 0x5008);        // the x87 result placeholder in front of the call
        d = TupMakeTmpReg(0x5008);
        TupAppendDst(n, d);
        L_SYM(d)->def = n;
        T_PREV(n) = T_PREV(p);
        T_PREV(p) = n;
        T_NEXT(n) = p;
        T_NEXT(T_PREV(n)) = n;
        FP_ALLOC_DST(n, 0x475);
        u = TupAppendSrc(p, d);
        L_REG(T_NEXT(T_SRC(p))) = ST1;
        Fpstack[Fptop] = 0;
        L_REG(u) = ST0;
        Fptop--;
        return p;
    case OPNOT: case OPNEG:                             // 0x293 / 0x294 as listed in the switch: fchs and a no-op paren
        // (0x293 OPNEG -> fchs, 0x294 OPPAREN stays)
        T_OP(t) = LfFpOpcode(T_OP(t));
        if (ISST(T_SRC(t))) {
            Fpstack[Fptop] = 0;
            s0 = T_SRC(t);
            L_REG(s0) = ST0;
        } else
            force_src1_to_st0(t);
        d = T_DST(t);
        if (T_KIND(d) != TK_REG) {
            LoForceDst(t, ST0);
            Fptop--;
            return t;
        }
        top = Fptop;
        L_REG(d) = ST0;
        Fpstack[top] = L_SYM(T_DST(t));
        return t;
    case OPRET:                                         // 0x2a1: the return value goes in ST0
        s0 = T_SRC(t);
        if (ISST(s0)) {
            d = TupFindDstSym(L_SYM(s0)->def, L_SYM(s0));
            Fptop--;
            L_SYM(d) = ST0;
            T_OP(t) = OP_NOP_TUPLE;
            Fpstack[0] = 0;
            return t;
        }
        TupMakeUnary(OPX_FLD, T_TY(t), TupMakePhysReg(0x2f, 0x5008), s0, TupInsertAfter, t);
        T_OP(t) = OP_NOP_TUPLE;
        return t;
    case OPADD: case OPSUB: case OPMUL:                 // 0x2a5..0x2a7 (and OPDIV below)
        goto binary_op;
    case OPDIV:                                         // 0x2ad
        if (T_KIND(T_NEXT(T_SRC(t))) == TK_FCONST && _FMcompare(&T_NEXT(T_SRC(t))->u.fcon.value[0], 1, &Flzero) != 0)
            warning(3, 0x2d3);                             // division by zero
        goto binary_op;
    case OPCMP:                                         // 0x2b6
        u = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
        u->u.h.type = (u->u.h.type & 0xfff0) | TupCCUnsigned[u->u.h.type & 0xf];     // fcom sets the unsigned flags
        if (Module->arch == 2 || Module->arch == 3) {
            EmitFcomiCompare(t);
            return t;
        }
        i = 1;
        if ((u->u.h.type & 0xf) == CC_NE || (u->u.h.type & 0xf) == CC_EQ) {
            i = 0;                                      // == / != : both sources must be registers (fucom)
            p = t;
            if (T_KIND(T_SRC(t)) != TK_REG) {
                p = TupMakeTmpUnary(OPASSIGN, T_TY(T_SRC(t)), T_SRC(t), TupInsertBefore, t);
                TupReplaceSrc(t, T_SRC(t), T_DST(p));
            }
            if (T_KIND(T_NEXT(T_SRC(t))) != TK_REG) {
                p = TupMakeTmpUnary(OPASSIGN, T_TY(T_NEXT(T_SRC(t))), T_NEXT(T_SRC(t)), TupInsertBefore, p);
                TupReplaceSrc(t, T_NEXT(T_SRC(t)), T_DST(p));
            }
            if (t != p)
                return T_PREV(p);
        }
        s0 = T_SRC(t);
        if (ISST(s0)) {
            s1 = T_NEXT(s0);
            if (ISST(s1)) {                             // both on the stack: fcompp / fucompp
                if (Fpstack[Fptop]->base == L_SYM(s1)->base) {
                    T_OP(t) = i ? OPX_FCOMPP : OPX_FUCOMPP;
                    Fpstack[Fptop] = 0;
                    L_REG(T_NEXT(T_SRC(t))) = ST0;
                    Fpstack[Fptop - 1] = 0;
                    L_REG(T_SRC(t)) = ST1;
                    Fptop -= 2;
                    p = T_SRC(t);                       // swap the sources and reverse the branch
                    q = T_NEXT(p);
                    T_SRC(t) = q;
                    T_NEXT(p) = T_NEXT(q);
                    T_NEXT(q) = p;
                    TupReverseCBranch(u);
                } else {
                    T_OP(t) = i ? OPX_FCOMPP : OPX_FUCOMPP;
                    Fpstack[Fptop] = 0;
                    L_REG(T_SRC(t)) = ST0;
                    Fpstack[Fptop - 1] = 0;
                    Fptop -= 2;
                    L_REG(T_NEXT(T_SRC(t))) = ST1;
                }
            } else {                                    // src1 in memory
                T_OP(t) = OPX_FCOMP;
                Fpstack[Fptop] = 0;
                Fptop--;
                L_REG(T_SRC(t)) = ST0;
            }
        } else {
            force_src1_to_st0(t);
            if (ISST(T_NEXT(T_SRC(t)))) {
                T_OP(t) = OPX_FCOMPP;
                Fpstack[Fptop - 1] = 0;
                Fptop -= 2;
                L_REG(T_NEXT(T_SRC(t))) = ST1;
            } else {
                Fptop--;
                T_OP(t) = OPX_FCOMP;
            }
        }
        // fnstsw ax; sahf: the condition codes come from the status word
        leaf = TupMakePhysRegTmpReg(0x80, 0x9000);
        L_SYM(leaf)->def = t;
        c = TupMakeTmpUnary(OPX_FNSTSW, 0x2002, leaf, TupInsertAfter, t);
        p = TupMakeUnary(OPX_SAHF, 0x2001, T_DST(t), T_DST(c), TupInsertAfter, c);
        TupReplaceDst(t, T_DST(t), leaf);
        LoForceDst(c, RS_AX);
        L_SYM(T_DST(p))->def = p;
        return t;
    case OPCALL:                                        // 0x2be
        T_OP(t) = 0xe;
        LoLowerCall(t);
        if (T_OP(T_SRC(t)) == OPICONST)
            LoForceSrc(t, T_SRC(t), RS_ANY);
        ty = 4;
        // callee returns its float in xmm0 (SSE calling convention flag of the function record)
        {
            TUPLE* tg = T_SRC(t);
            inl = (T_KIND(tg) == TK_CODEADDR && RAW8(tg->u.sym.u.ssr, 0x30) == 4 && (RAW32(tg->u.sym.u.ssr, 0x37) & 0x4000) != 0
                   && (RAW8(tg->u.sym.u.ssr, 0x8e) & 0x10) != 0);
        }
        d = T_DST(t);
        if (d != 0) {
            ty = T_KIND(d);
            if (((1u << T_KIND(d)) & 6) != 0) {
                sty = T_TY(d);
                ty = sty & 0xf000;
                if (ty == 0x5000) {
                    if (inl) {                          // result comes back in xmm0: wrap it as an SSE value
                        L_REG(d) = &RegSym[(TY_SIZE(sty) != 8) * 8 + 100];
                        u = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
                        L_REG(leaf) = &RegSym[(TY_SIZE(sty) != 8) * 8 + 100];
                        c = TupMakeTmpUnary(OPASSIGN, sty, leaf, TupInsertBefore, u);
                        TupReplaceSrc(u, leaf, T_DST(c));
                        dty = (T_TY(t) & 0xfff) | 0xe000;
                        T_TY(t) = dty;
                        T_TY(d) = dty;
                        L_SYM(d)->ty = dty;
                        T_TY(T_SRC(c)) = dty;
                        p = T_DST(t);
                        while (T_KIND(p) != TK_REGSET)
                            p = T_NEXT(p);
                        SbvClrBit((SBV*)p->u.set.value, 0x54);
                        return t;
                    }
                    if (Fptop == 7)
                        spill_fp_stack(t, 1, 0);
                    if (T_KIND(T_DST(t)) == TK_REG) {
                        if (Fptop > 6) ICE(0x256);
                        Fptop++;
                        Fpstack[Fptop] = L_SYM(d);
                        L_REG(d) = ST0;
                        return t;
                    }
                    LoForceDst(t, ST0);
                    return t;
                }
            }
        }
        if (!inl) {
            pop_st0(t);
            return t;
        }
        break;
    case OPINTRINSIC:                                   // 0x2cc
        return float_intrin(t);
    case OPSIDEEFFECT:                                  // 0x2d9: a stack temp used as a side-effect operand is popped
        s0 = T_SRC(t);
        if (s0 == 0 || T_KIND(s0) != TK_REG || L_SYM(s0)->kind != SK_TMP || L_SYM(s0)->def == 0)
            return t;
        Fpstack[Fptop] = 0;
        L_REG(T_SRC(t)) = ST0;
        Fptop--;
        TupMakeUnary(OPX_FSTP, T_TY(t), TupMakeReg(OPREG, T_TY(t), ST0, ST0), T_SRC(t), TupInsertBefore, t);
        T_OP(t) = OP_NOP_TUPLE;
        return t;
    }
    return t;
binary_op:
    T_OP(t) = LfFpOpcode(T_OP(t));
    handle_binary_fp(t);
    return t;
}

// 0x10c4d8b0: x87 intrinsics (fabs, sqrt, sin, cos, atan, log, ...): the operands are put on the stack, then the
// intrinsic becomes the x87 instruction (inline) or a call to the library routine
TUPLE* __fastcall float_intrin(TUPLE* t)
{
    unsigned inum = t->u.intrin.intrin;
    int excess = ((unsigned char)IntrinNameTab[inum].f4 & 7) - 7 + Fptop;      // stack slots to free for the operands
    int nsrc = 0;
    int idx;
    TUPLE *l, *next, *nl, *n, *x, *p, *b, *leaf;
    TUPLE* ex;
    SYM* tmp;
    unsigned op;
    u16 c;

    if (inum == 0xc4)
        return intrinsicToCall(t);
    idx = Fptop;
    for (l = T_SRC(t); l != 0; l = next) {          // every operand must be on the stack
        next = T_NEXT(l);
        nsrc++;
        if (!ISST(l)) {
            nl = LoLdsrcTmpreg(OPX_FLD, t, l, ST0);
            if (Fptop == 7)
                spill_fp_stack(T_PREV(t), 1, 0);
            p = T_PREV(t);
            if (T_KIND(T_DST(p)) != TK_REG)
                LoForceDst(p, ST0);
            else {
                if (Fptop > 6) ICE(0x4f4);
                Fptop++;
                Fpstack[Fptop] = L_SYM(nl);
                L_REG(nl) = ST0;
            }
            TupReplaceSrc(t, l, nl);
            idx = Fptop;
        }
    }
    if (excess > 0) {
        spill_fp_stack(t, excess, nsrc);
        idx = Fptop;
    }
    l = T_SRC(t);
    if (l != 0 && T_NEXT(l) != 0 && (c = T_TY(t) >> 12) != 0xd && c != 0xe && c != 0xf && Fpstack[idx] != L_SYM(l)) {
        LfMakeFxch(t, 0x5008);
        idx = Fptop;
    }
    if (inum > 0x6e6)
        goto generic;
    if (inum == 0x6e6) {                            // replace by a nop-like instruction (opcode 0x8e)
        n = TupMakeInstr(0x8e, 0x500a, TupInsertBefore, t);
        T_NEXT(T_PREV(t)) = T_NEXT(t);
        T_PREV(T_NEXT(t)) = T_PREV(t);
        TupFree(t);
        return n;
    }
    switch (inum) {
    case 0x5c: case 0x5d: case 0x6a: case 0x6b: case 0x6e: case 0x6f: case 0xe6:    // sqrt, sin, cos, ...: inline
        if (Globopt_flag == 0 || FWvmSafe != 0 || F_INTRIN_OK(CurFunc) == 0)
            break;
        // fall through
    case 0x10: case 0x11:                           // fabs
        n = intrin_opcode(t, LfInumToOp(inum));
        Fpstack[Fptop] = 0;
        l = T_SRC(n);
        idx = Fptop;
        goto result_one;
    case 0x60: case 0x61:                           // fscale-like helper (only when optimizing for speed)
        if (Speed != 0 && Globopt_flag != 0 && FWvmSafe == 0 && F_INTRIN_OK(CurFunc) != 0) {
            b = TupMakeBinary(OPHARDINTRIN, T_TY(t), T_DST(t), TupMakeIntConst(0x1004, (i64)inum), T_SRC(t),
                              TupInsertBefore, t);
            TupRemove(t);
            if (((1u << T_KIND(T_DST(b))) & 6) != 0 && L_SYM(T_DST(b))->def != 0) {
                SET_DEF(L_SYM(T_DST(b)), b);
            } else {
                nl = TupMakeTmpUnary(OPASSIGN, T_TY(b), T_DST(b), TupInsertAfter, b);
                TupReplaceDst(b, T_DST(b), T_DST(nl));
                L_SYM(T_DST(nl))->def = b;
            }
            Fpstack[Fptop] = 0;
            L_REG(T_NEXT(T_SRC(b))) = ST0;
            Fptop--;
            ex = TupMakeExcept(OPSIDEEFFECT, 0x5008);   // two scratch x87 values the helper clobbers
            tmp = (SYM*)TupMakeTmpReg(0x5008);
            TupAppendDst(ex, (TUPLE*)tmp);
            L_SYM((TUPLE*)tmp)->def = ex;
            T_PREV(ex) = T_PREV(b);
            T_PREV(b) = ex;
            T_NEXT(ex) = b;
            T_NEXT(T_PREV(ex)) = ex;
            TupAppendSrc(b, (TUPLE*)tmp);
            FP_ALLOC_DST(ex, 0x574);
            ex = TupMakeExcept(OPSIDEEFFECT, 0x5008);
            tmp = (SYM*)TupMakeTmpReg(0x5008);
            TupAppendDst(ex, (TUPLE*)tmp);
            L_SYM((TUPLE*)tmp)->def = ex;
            T_PREV(ex) = T_PREV(b);
            T_PREV(b) = ex;
            T_NEXT(ex) = b;
            T_NEXT(T_PREV(ex)) = ex;
            TupAppendSrc(b, (TUPLE*)tmp);
            FP_ALLOC_DST(ex, 0x57b);
            l = T_NEXT(T_NEXT(T_SRC(b)));
            Fpstack[Fptop] = 0;
            L_REG(T_NEXT(l)) = ST0;
            Fpstack[Fptop - 1] = 0;
            L_REG(l) = ST1;
            Fptop -= 2;
            L_REG(T_NEXT(l)) = ST2;
            FP_ALLOC_DST(b, 0x583);
            return b;
        }
        break;
    case 100: case 0x65: case 0x68: case 0x69:     // log, log10 (fyl2x with fldln2 / fldlg2)
        if (Globopt_flag != 0 && FWvmSafe == 0 && F_INTRIN_OK(CurFunc) != 0) {
            op = (inum == 100 || inum == 0x65) ? OPX_FLDLN2 : OPX_FLDLG2;
            n = intrin_opcode(t, OPX_FYL2X);
            x = TupMakeTmpUnary(op, T_TY(n), TupMakeIntConst(0x1004, 0), TupInsertBefore, n);
            TupRemoveSrc(x, T_SRC(x));
            TupAppendSrc(n, T_DST(x));
            FP_ALLOC_DST(x, 0x552);
            LfMakeFxch(n, T_TY(n));
            Fpstack[Fptop] = 0;
            L_REG(T_SRC(n)) = ST0;
            Fpstack[Fptop - 1] = 0;
            L_REG(T_NEXT(T_SRC(n))) = ST1;
            Fptop--;
            if (T_KIND(T_DST(n)) == TK_REG) {
                L_REG(T_DST(n)) = ST0;
                Fpstack[Fptop] = L_SYM(T_DST(n));
                return n;
            }
            LoForceDst(n, ST0);
            Fptop--;
            return n;
        }
        break;
    case 0x72: case 0x73:                           // fptan: its result is followed by a pop
        if (Globopt_flag != 0 && FWvmSafe == 0 && F_INTRIN_OK(CurFunc) != 0) {
            n = intrin_opcode(t, OPX_FPTAN);
            idx = Fptop;
            Fpstack[idx] = 0;
            L_REG(T_SRC(n)) = ST0;
            if (T_KIND(T_DST(n)) != TK_REG) {
                LoForceDst(n, ST0);
                Fptop--;
                return pop_st0(n);
            }
            L_REG(T_DST(n)) = ST0;
            Fpstack[idx] = L_SYM(T_DST(n));
            return pop_st0(n);
        }
        break;
    case 0x82: case 0x83:                           // atan (fpatan with fld1)
        if (Globopt_flag == 0 || FWvmSafe != 0 || F_INTRIN_OK(CurFunc) == 0)
            break;
        n = intrin_opcode(t, OPX_FPATAN);
        x = TupMakeTmpUnary(OPX_FLD1, T_TY(n), TupMakeIntConst(0x1004, 0), TupInsertBefore, n);
        TupRemoveSrc(x, T_SRC(x));
        TupAppendSrc(n, T_DST(x));
        FP_ALLOC_DST(x, 0x52f);
        Fpstack[Fptop - 1] = 0;
        L_REG(T_SRC(n)) = ST1;
        Fpstack[Fptop] = 0;
        l = T_NEXT(T_SRC(n));
        Fptop--;
        idx = Fptop;
        goto result_one;
    case 0x84: case 0x85:                           // atan2 (fpatan on the two operands)
        if (Globopt_flag != 0 && FWvmSafe == 0 && F_INTRIN_OK(CurFunc) != 0) {
            next = T_NEXT(T_SRC(t));
            T_NEXT(T_SRC(t)) = 0;
            n = intrin_opcode(t, OPX_FPATAN);
            T_NEXT(T_SRC(n)) = next;
            Fpstack[Fptop] = 0;
            L_REG(T_SRC(n)) = ST0;
            Fpstack[Fptop - 1] = 0;
            L_REG(T_NEXT(T_SRC(n))) = ST1;
            Fptop--;
            if (T_KIND(T_DST(n)) != TK_REG) {
                LoForceDst(n, ST0);
                Fptop--;
                return n;
            }
            L_REG(T_DST(n)) = ST0;
            Fpstack[Fptop] = L_SYM(T_DST(n));
            return n;
        }
        break;
    }
generic:
    idx = Fptop;
    if ((Intrin_attrs[inum].flags & 0xb) != 0 || (Intrin_attrs[inum].flags & 0x100000) != 0) {   // a real call: the operands are dead
        for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
            if ((T_TY(l) & 0xf000) == 0x5000) {
                Fpstack[idx] = 0;
                idx--;
            }
            Fptop = idx;
        }
        return LoMapToMachine(t);
    }
    Fpstack[idx] = 0;
    L_REG(T_SRC(t)) = ST0;
    if (T_NEXT(T_SRC(t)) != 0) {
        Fpstack[idx - 1] = 0;
        L_REG(T_NEXT(T_SRC(t))) = ST1;
    }
    n = CgiChangeToCall(t);
    if (n->u.call.f3c != 0)
        Fptop -= n->u.call.f3c;
    if (T_KIND(T_DST(n)) == TK_REG) {
        L_REG(T_DST(n)) = ST0;
        Fpstack[Fptop] = L_SYM(T_DST(n));
        return n;
    }
    LoForceDst(n, ST0);
    Fptop--;
    return n;
result_one:                                         // the one-result instruction `n` consumed the operands: its source `l`
    L_REG(l) = ST0;                                 // is ST0 and its result replaces the top slot idx
    if (T_KIND(T_DST(n)) == TK_REG) {
        L_REG(T_DST(n)) = ST0;
        Fpstack[idx] = L_SYM(T_DST(n));
        return n;
    }
    LoForceDst(n, ST0);
    Fptop--;
    return n;
}

// 0x10c4e3f0: a float move (OPARG / OPASSIGN / OPCMP in the x87 class) that can be done in the integer unit instead:
// returns 1 after rewriting t with ConvertFltMovToIntMov (the caller then skips t)
int __fastcall FindFltMov(TUPLE* t)
{
    TUPLE *s, *s0, *s1, *u, *tg, *l, *leaf;
    SSR* callee;
    unsigned mask, n, op;
    int a, b;
    u8 cc;
    int ssym0, ssym1;

    if (((1u << T_KIND(t)) & 0x4000) != 0 || (T_TY(t) & 0xf000) != 0x5000)
        return 0;
    op = T_OP(t);
    switch (op) {
    case OPARG:
        s = T_SRC(t);
        if ((T_TY(t) & 0xfff) != 8 && !ISST(s) && (T_TY(s) & 0xf000) != 0xe000) {
            u = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
            if (T_KIND(u) == TK_CALL) {
                tg = T_SRC(u);
                if (T_KIND(tg) != TK_CODEADDR || (callee = tg->u.sym.u.ssr, RAW8(callee, 0x30) != 4)
                    || (RAW32(callee, 0x37) & 0x4000) == 0 || (mask = RAW32(callee, 0xb8)) == 0
                    || (n = MdmParamNum(u, T_DST(t), 0)) > 7 || (mask & (0xf << (n * 4))) == 0) {
                    ConvertFltMovToIntMov(t);
                    return 1;
                }
            }
        }
        break;
    case OPASSIGN:
        s0 = T_DST(t);
        s1 = T_SRC(t);
        if (!ISST(s0)) {
            if (!ISST(s1) && (T_TY(t) & 0xfff) != 8
                && (Globopt_flag == 0 || FWvmSafe != 0 || Precision_flag != 0
                    || (T_KIND(s0) != TK_SYM && T_KIND(s1) != TK_SYM) || (Function->flags & 0x80000000) != 0)) {
                ConvertFltMovToIntMov(t);
                return 1;
            }
        }
        break;
    case OPCMP:
        u = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
        a = Precision_flag;
        b = Globopt_flag;
        cc = u->u.h.type & 0xf;
        if (cc == CC_NE || cc == CC_EQ) {
            s0 = T_SRC(t);
            for (l = s0; l != 0; l = T_NEXT(l)) {
                if (T_KIND(l) == TK_REG && L_SYM(l)->kind == SK_TMP && L_SYM(l)->def != 0 && T_OP(L_SYM(l)->def) != OPASSIGN)
                    return 0;
            }
            ssym0 = (TKB(s0) & 0x380) != 0;              // constant operand?
            ssym1 = (TKB(T_NEXT(s0)) & 0x380) != 0;
            if ((!ssym0 || !ssym1) && (ssym0 || ssym1)
                && (!ssym0 || (_FMcompare(&s0->u.fcon.value[0], 1, &Flzero) == 0
                              && (b == 0 || FWvmSafe != 0 || a != 0 || T_KIND(T_NEXT(s0)) != TK_SYM)))) {
                if (ssym1) {
                    if (_FMcompare(&T_NEXT(s0)->u.fcon.value[0], 1, &Flzero) != 0)
                        return 0;
                    if (b != 0 && FWvmSafe == 0 && a == 0 && T_KIND(s0) == TK_SYM)
                        return 0;
                }
                ConvertFltMovToIntMov(t);
                return 1;
            }
        }
        break;
    }
    return 0;
}

// 0x10c4e6d0: inline form of the float->int convert (a /QIfist-less _ftol): fnstcw / fldcw around fistp when the rounding
// control word must change; the control-word temps and the stores are made here
// the original inlines SymMakeTmpReg's simple SymAlloc case at each site (no free list)
static __forceinline SYM* LfTmpSimple(TY ty)
{
    SYM* s = SymAlloc(SK_TMP);
    u32 size = ty & 0xfff;
    u32 v = size != 0 ? size * 2 - 1 : 4;
    int n = 0;
    s->ty = ty;
    s->size = size;
    s->kind = SK_TMP;
    s->base = s;
    while ((v >>= 1) != 0)
        n++;
    s->alignCode = MscRestrictAlign(ty, n + 1);
    return s;
}
static __forceinline TUPLE* LfCwReg(void)
{
    return TupMakeReg(OPREG, 0xa002, &RegSym[127], &RegSym[127]);       // the x87 control word
}

static __forceinline void LfMarkVolatile(TUPLE* leaf, TUPLE* instr)
{
    leaf->u.leaf.lflags |= 0x40;
    TupVolatilize(instr, 1);
}

__declspec(noinline) TUPLE* __fastcall LoInlineFtol(TUPLE* t)
{
    int merge = 0;
    TUPLE* use = 0;
    TUPLE* leaf = 0;
    TUPLE *cwsave, *m, *n, *ld, *fist, *restore, *res, *cwreg, *ret;
    TUPLE* val = L_SYM(T_SRC(t))->def;          // the instruction that computes the value
    TY dty;
    int op;

    if (((1u << T_KIND(T_DST(t))) & 6) != 0 && L_SYM(T_DST(t))->def != 0)
        use = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
    // the result goes straight to memory of the same size: fistp can write it there
    if (use != 0 && T_OP(use) == OPASSIGN && ((1u << T_KIND(T_SRC(use))) & 6) != 0 && L_SYM(T_SRC(use))->kind == SK_TMP
        && L_SYM(T_SRC(use)) == L_SYM(T_DST(t)) && L_SYM(T_DST(t))->base == L_SYM(T_DST(t))
        && (T_TY(t) & 0xf000) == 0x1000 && (T_TY(use) & 0xf000) == 0x1000) {
        TUPLE* r = T_DST(use);
        u8 rk = T_KIND(r);
        if (((rk == TK_SYM || rk == TK_REG) && L_SYM(r)->base->ssr != 0) || rk == TK_INDIR) {
            if ((T_TY(t) & 0xfff) >= 2 && (T_TY(r) & 0xfff) == (T_TY(t) & 0xfff) && T_NEXT(t) == use) {
                merge = 1;
                if (rk == TK_INDIR) {
                    if (r->u.mem.base != 0 && T_KIND(r->u.mem.base) != TK_REG)
                        merge = 0;
                    if (r->u.mem.index != 0 && T_KIND(r->u.mem.index) != TK_REG)
                        merge = 0;
                }
            }
        }
    }
    // save the control word, set rounding to "truncate" in a copy and load that
    cwsave = TupMakeUnary(0x6d /* fnstcw */, 0x2002, TupMakeSym(OPLOCAL, 0x2002, LfTmpSimple(0x2002)), LfCwReg(),
                          TupInsertBefore, t);
    m = TupMakeUnary(0xc3 /* movzx */, 0x1004, TupMakeReg(OPREG, 0x1004, LfTmpSimple(0x1004), RS_EAX), T_DST(cwsave),
                     TupInsertAfter, cwsave);
    SET_DEF(L_SYM(T_DST(m)), m);
    LfMarkVolatile(T_SRC(m), m);
    n = TupMakeReg(OPREG, 0x1004, LfTmpSimple(0x1004), RS_EAX);
    n = TupMakeBinary(0x30 /* or */, 0x1004, n, T_DST(m), TupMakeIntConst(0x1004, 0xc00), TupInsertAfter, m);
    SET_DEF(L_SYM(T_DST(n)), n);
    n = TupMakeUnary(OP_MOV, 0x1004, TupMakeSym(OPLOCAL, 0x1004, LfTmpSimple(0x1004)), T_DST(n), TupInsertAfter, n);
    LfMarkVolatile(T_DST(n), n);
    ld = TupMakeSym(OPLOCAL, 0x2002, SymMakeEquiv(L_SYM(T_DST(n)), 0x2002, 2, 0));
    ld = TupMakeUnary(0x65 /* fldcw */, 0xa002, LfCwReg(), ld, TupInsertAfter, n);
    // the conversion
    if ((T_TY(t) & 0xf000) == 0x1000 || (T_TY(t) & 0xfff) < 4)
        dty = 0x1004;
    else
        dty = 0x1008;
    res = TupMakeSym(OPLOCAL, dty, LfTmpSimple(dty));
    cwreg = LfCwReg();
    op = ((~(Module->flags44c >> 27)) & 1) | 0x5a;      // fist / fistp
    if (merge)
        fist = TupMakeBinary(op, T_TY(res), res, T_DST(val), cwreg, TupInsertBefore, use);
    else
        fist = TupMakeBinary(op, T_TY(res), res, T_DST(val), cwreg, TupInsertAfter, ld);
    restore = TupMakeUnary(0x65, 0xa002, LfCwReg(), T_DST(cwsave), TupInsertAfter, fist);
    if (merge) {
        TUPLE* d = T_DST(use);
        TupReplaceDst(fist, T_DST(fist), d);
        T_TY(fist) ^= (T_TY(d) ^ T_TY(fist)) & 0xfff;
        if (T_KIND(T_DST(fist)) == TK_REG) {
            L_REG(T_DST(fist)) = 0;
            T_KIND(T_DST(fist)) = TK_SYM;
            T_OP(T_DST(fist)) = SymExtractOpcode[L_SYM(T_DST(fist))->kind];
        }
        T_NEXT(T_PREV(use)) = T_NEXT(use);
        T_PREV(T_NEXT(use)) = T_PREV(use);
        TupFree(use);
        ret = T_NEXT(t);
    } else {
        TUPLE* d = T_DST(t);
        TUPLE* src = TupMakeSym(OPLOCAL, T_TY(d), SymMakeEquiv(L_SYM(T_DST(fist)), T_TY(d), T_TY(d) & 0xfff, 0));
        ret = TupMakeUnary(OP_MOV, T_TY(d), d, src, TupInsertAfter, restore);
        if (((1u << T_KIND(d)) & 6) != 0 && L_SYM(d)->def != 0)
            SET_DEF(L_SYM(T_DST(ret)), ret);
        LfMarkVolatile(T_SRC(ret), ret);
    }
    T_NEXT(T_PREV(t)) = T_NEXT(t);
    T_PREV(T_NEXT(t)) = T_PREV(t);
    TupFree(t);
    return ret;
}

// 0x10c4ede0: the long double value of an FCONST leaf, or of an OPGLOBAL leaf that names a float constant; else 0
__declspec(noinline) SSR* __fastcall IsFloatConstant(TUPLE* l)
{
    if (T_KIND(l) == TK_FCONST)
        return (SSR*)&l->u.fcon.value[0];
    if (((1u << T_KIND(l)) & 6) != 0 && (L_SYM(l)->kind == SK_GLOBAL || L_SYM(l)->kind == SK_GLOBAL8))
        return (SSR*)MscFindFloatValue((SSR*)L_SYM(l)->ssr, L_SYM(l)->size, L_SYM(l)->offset);
    return 0;
}

// 0x10c4ee20: change a float move/compare into the same operation on integer registers (dword / qword): retypes the
// operands, turns constants into integer constants and charges the loop-weighted cost to DoubleToIntCount
void __fastcall ConvertFltMovToIntMov(TUPLE* t)
{
    TY oldty = T_TY(t);
    TY newty;
    TUPLE *p, *l;
    struct s_realt* v;
    int depth, w;

    if ((oldty & 0xfff) == 4) {
        newty = 0x1004;
    } else {
        newty = 0x1008;
        if (Globopt_flag != 0 && FWvmSafe == 0 && Speed != 0) {
            p = t;
            if (T_KIND(p) != TK_BLOCK) {
                for (p = T_PREV(t); p != 0 && T_KIND(p) != TK_BLOCK; p = T_PREV(p))
                    ;
            }
            depth = (short)(*(short*)((char*)p->u.ins.x20.bb + 0x17e));
            if (depth < 0)
                w = 0;
            else
                w = MscPow(depth, 5);
            DoubleToIntCount += w;
        }
    }
    T_TY(t) = newty;
    {
        TUPLE* s0 = T_SRC(t);
        if (T_KIND(s0) == TK_FCONST)
            v = (struct s_realt*)&s0->u.fcon.value[0];
        else if (((1u << T_KIND(s0)) & 6) != 0 && (L_SYM(s0)->kind == SK_GLOBAL || L_SYM(s0)->kind == SK_GLOBAL8))
            v = (struct s_realt*)MscFindFloatValue((SSR*)L_SYM(s0)->ssr, L_SYM(s0)->size, L_SYM(s0)->offset);
        else
            v = 0;
    }
    if (v != 0)
        TupReplaceSrc(t, T_SRC(t), float_const_to_int_const(v, newty));
    else if ((v = (struct s_realt*)IsFloatConstant(T_NEXT(T_SRC(t)))) != 0)
        TupReplaceSrc(t, T_NEXT(T_SRC(t)), float_const_to_int_const(v, newty));
    for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
        if (T_TY(l) == oldty && (TKB(l) & 0x380) == 0)
            TupChangeLeafType(l, newty);
    }
    for (l = T_DST(t); l != 0; l = T_NEXT(l)) {
        if (T_TY(l) == oldty) {
            switch (T_KIND(l) - TK_REG) {
            case 0:
            case 1:
                L_SYM(l) = SymMakeEquiv(L_SYM(l), newty, 0, 0);
                T_TY(l) = newty;
                break;
            case TK_ICONST - TK_REG:
                l->u.icon.value = TupFixIval(l->u.icon.value, newty);
                T_TY(l) = newty;
                break;
            case TK_DATAADDR - TK_REG:
            case TK_CODEADDR - TK_REG:
            case TK_INDIR - TK_REG:
                T_TY(l) = newty;
                break;
            default:
                __assume(0);
            }
        }
    }
}

// 0x10c4efd0: an integer constant leaf holding the bits of the float constant `v` (as float for a 4 byte type)
TUPLE* __fastcall float_const_to_int_const(struct s_realt* v, unsigned short ty)
{
    union { double d; float f; i64 bits; } u;
    TUPLE* c;

    {
        double d;
        if ((ty & 0xfff) == 4) {
            _FMget(&d, v);
            u.f = (float)d;
        } else {
            _FMget(&d, v);
            u.d = d;
        }
    }
    c = TupAlloc(TK_ICONST);
    T_OP(c) = OPICONST;
    T_TY(c) = ty;
    c->u.icon.value = TupFixIval(u.bits, ty);
    return c;
}

// 0x10c4f040: exchange ST(0) and ST(1): insert fxch before t and swap the top two Fpstack slots
void __fastcall LfMakeFxch(TUPLE* t, unsigned short ty)
{
    SYM* tmp;
    TUPLE* src = TupAlloc(TK_REG);
    TUPLE* dst;

    T_OP(src) = 0x279;
    T_TY(src) = ty;
    L_SYM(src) = ST1;
    L_REG(src) = ST1;
    dst = TupAlloc(TK_REG);
    T_OP(dst) = 0x279;
    T_TY(dst) = ty;
    L_SYM(dst) = ST0;
    L_REG(dst) = ST0;

    TupMakeUnary(OPX_FXCH, ty, dst, src, TupInsertBefore, t);
    tmp = Fpstack[Fptop];
    Fpstack[Fptop] = Fpstack[Fptop - 1];
    Fpstack[Fptop - 1] = tmp;
}

// 0x10c4f0c0: replace the intrinsic tuple t by the x87 instruction `op` with its operands (dst, src list); returns the new tuple
TUPLE* __fastcall intrin_opcode(TUPLE* t, unsigned long op)
{
    TUPLE* n = TupMakeUnary(op, T_TY(t), T_DST(t), T_SRC(t), 0, 0);
    TUPLE* d = T_DST(t);

    if (T_KIND(d) == TK_REG && L_SYM(d)->kind == SK_TMP && L_SYM(d)->def != 0)
        SET_DEF(L_SYM(d), n);
    T_PREV(n) = T_PREV(t);
    T_PREV(t) = n;
    T_NEXT(n) = t;
    T_NEXT(T_PREV(n)) = n;
    T_NEXT(T_PREV(t)) = T_NEXT(t);
    T_PREV(T_NEXT(t)) = T_PREV(t);
    TupFree(t);
    return n;
}

// 0x10c4f140: give the result leaf of instruction t the stack slot ST0 (spilling when the stack is full)
void __fastcall LfAllocAndDefST0(TUPLE* t, TUPLE* leaf)
{
    if (Fptop == 7)
        spill_fp_stack(t, 1, 0);
    if (T_KIND(T_DST(t)) != TK_REG) {
        LoForceDst(t, ST0);
    } else {
        if (Fptop < 7) {
            Fptop++;
            Fpstack[Fptop] = L_SYM(leaf);
            L_REG(leaf) = ST0;
            return;
        }
        ICE(0x7ec);
    }
}

// 0x10c4f1b0: pop ST0 after t: t gets an extra dead ST0 result (a new x87 temp, defined by t) and `fstp st(0)` follows
TUPLE* __fastcall pop_st0(TUPLE* t)
{
    SYM* sy;
    TUPLE *d, *s, *st;
    u32 v = 15;
    int n = 0;

    sy = SymAlloc(SK_TMP);
    sy->ty = 0x5008;
    sy->size = 8;
    sy->kind = SK_TMP;
    sy->base = sy;
    while ((v >>= 1) != 0)
        n++;
    sy->alignCode = n + 1;
    sy->def = t;
    d = TupAlloc(TK_REG);
    T_OP(d) = 0x279;
    T_TY(d) = 0x5008;
    L_SYM(d) = sy;
    L_REG(d) = ST0;
    TupAppendDst(t, d);
    s = TupAlloc(TK_REG);
    T_OP(s) = 0x279;
    T_TY(s) = 0x5008;
    L_SYM(s) = sy;
    L_REG(s) = ST0;
    st = TupAlloc(TK_REG);
    T_OP(st) = 0x279;
    T_TY(st) = 0x5008;
    L_SYM(st) = ST0;
    L_REG(st) = ST0;
    return TupMakeUnary(OPX_FSTP, 0x5008, st, s, TupInsertAfter, t);
}
// 0x10c4f270: the nearest earlier instruction (stopping at a non-instruction or an OPPAREN) that has an x87 register operand
TUPLE* __fastcall LfFindPrevFPOpInBlock(TUPLE* t)
{
    TUPLE* p = T_PREV(t);
    TUPLE* l;
    int inDst;

    while ((p->u.h.iflags & 1) != 0 && T_OP(p) != OPPAREN) {
        l = T_SRC(p);
        inDst = 0;
        for (;;) {
            if (l == 0) {
                if (inDst++)
                    break;
                l = T_DST(p);
                if (l == 0)
                    break;
            }
            if (T_KIND(l) == TK_REG && (T_TY(l) & 0xf000) == 0x5000)
                return p;
            l = T_NEXT(l);
        }
        p = T_PREV(p);
    }
    return 0;
}

// 0x10c4f2d0: bring the implicit x87 source operands of t into canonical form (register operands present for every
// implicit ST(i) the instruction reads)
void __fastcall LfFPCanonicalFormSrc(TUPLE* t)
{
    TUPLE *s, *l, *c;

    switch (T_OP(t)) {
    case OPX_FST: case OPX_FSTP:                       // fst st(i): ST(i) is also read
        if (T_KIND(T_DST(t)) == TK_REG && (T_TY(T_DST(t)) & 0xf000) == 0x5000 && L_REG(T_DST(t))->key > 0x2f) {
            for (l = T_SRC(t); l != 0; l = T_NEXT(l)) {
                if (T_KIND(l) == TK_REG && L_REG(l)->key == L_REG(T_DST(t))->key)
                    return;
            }
            c = TupCopy(T_DST(t));
            TupAppendSrc(t, c);
        }
        break;
    case OPX_FPATAN: case OPX_FYL2X: case OPX_FYL2XP1: // two sources, result replaces ST(1)
        s = T_SRC(t);
        if (T_KIND(T_DST(t)) != TK_REG) ICE(0x86c);
        if (T_KIND(s) != TK_REG) ICE(0x86d);
        if (T_NEXT(s) == 0 || T_KIND(T_NEXT(s)) != TK_REG) ICE(0x86e);
        if (T_NEXT(T_DST(t)) == 0)
            TupAppendDst(t, TupMakePhysReg(0x2f, T_TY(T_DST(t))));
        L_REG(T_DST(t)) = ST1;
        L_REG(T_NEXT(T_DST(t))) = ST0;
        s = T_SRC(t);
        if (L_REG(s)->key == 0x2f) {
            T_SRC(t) = T_NEXT(s);
            T_NEXT(T_SRC(t)) = s;
            T_NEXT(s) = 0;
        }
        break;
    case OPX_FPREM: case OPX_FSCALE: case OPX_FPREM1: // two sources: ST(1) is implicit
        if (T_NEXT(T_SRC(t)) == 0)
            TupAppendSrc(t, TupMakePhysReg(0x30, T_TY(T_DST(t))));
        break;
    }
    switch (T_OP(t)) {
    case OPX_FST: case OPX_FSTP:
    case OPX_FPATAN: case OPX_FYL2X: case OPX_FYL2XP1:
    case OPX_FPREM: case OPX_FSCALE: case OPX_FPREM1:
        LfFPCanonicalFormDst(t);
        break;
    }
}

// 0x10c4f4b0: canonical form of t's x87 destination operands (ST0 is always a destination of the pushing ops; a pop
// removes it from compares; the popping arithmetic forms write the register of their first source)
void __fastcall LfFPCanonicalFormDst(TUPLE* t)
{
    int pressure = LfFPRegsPressure(t);
    unsigned op = T_OP(t);
    TUPLE *d, *l;

    if (pressure >= 0) {
        switch (op) {
        case OPX_FCOM: case OPX_FST: case OPX_FCOMI:
            d = T_NEXT(T_DST(t));
            if (d == 0 || T_KIND(d) != TK_REG || L_REG(d)->key != 0x2f)
                return;
            TupUnlinkDst(t, d);
            TupFree(d);
            return;
        }
        return;
    }
    if (op > 0x86) {
        if (op >= 0x91 && op <= 0x92)
            goto fix_dst;
        if (op == OPX_FISTTP)
            return;
        goto add_st0;
    } else if (op == OPX_FPATAN) {
        goto fix_dst;
    } else {
        switch (op) {
        case OPX_FADDP: case OPX_FMULP: case OPX_FSUBP: case OPX_FSUBRP: case OPX_FDIVP: case OPX_FDIVRP:
            if (L_REG(T_DST(t))->key == 0x2f)
                L_REG(T_DST(t)) = &RegSym[L_REG(T_SRC(t))->key];
            break;
        case OPX_FIST: case OPX_FISTP:
            return;
        default:
            goto add_st0;
        }
    }
fix_dst:
    if (L_REG(T_DST(t))->key == 0x2f)
        L_REG(T_DST(t)) = ST1;
add_st0:
    for (l = T_DST(t); l != 0; l = T_NEXT(l)) {
        if (T_KIND(l) == TK_REG && L_REG(l) == ST0)
            return;
    }
    TupAppendDst(t, TupMakeReg(OPREG, 0x5008, ST0, ST0));
}

// 0x10c4f5e0: does the x87 opcode of t need its first source at ST(1)?
int __fastcall LfFPNeedSrc1AtST1(TUPLE* t)
{
    switch (T_OP(t)) {
    case OPX_FCOMPP: case OPX_FPATAN: case OPX_FPREM: case OPX_FSCALE: case OPX_FYL2X: case OPX_FYL2XP1:
    case OPX_FUCOMPP: case OPX_FPREM1:
        return 1;
    default:
        return 0;
    }
}

// 0x10c4f690: net change of the x87 stack depth caused by t (positive = pushes)
int __fastcall LfFPRegsPressure(TUPLE* t)
{
    unsigned op;
    TUPLE* l;
    int n;

    if (T_KIND(t) == TK_CALL || (T_KIND(t) == TK_TUPLIST && T_OP(t) == OPASM) || (op = T_OP(t)) == OPSIDEEFFECT
        || op == OPHARDINTRIN) {
        n = 0;
        for (l = T_DST(t); l != 0; l = T_NEXT(l))
            if (T_KIND(l) == TK_REG && (T_TY(l) & 0xf000) == 0x5000)
                n++;
        for (l = T_SRC(t); l != 0; l = T_NEXT(l))
            if (T_KIND(l) == TK_REG && (T_TY(l) & 0xf000) == 0x5000)
                n--;
        return n;
    }
    op = T_OP(t);
    if ((T_TY(t) & 0xf000) != 0x5000) {
        if (op == OPX_FISTTP)
            return -1;
        if (op != OPX_FISTP)
            return 0;
    }
    if (op <= OPX_FISTTP) {
        if (op == OPX_FISTTP)
            return -1;
        for (;;) {
            switch (op) {
            case OPX_FADDP: case OPX_FMULP: case OPX_FSUBP: case OPX_FSUBRP: case OPX_FDIVP: case OPX_FDIVRP:
            case 0x53: case OPX_FISTP: case OPX_FCOMP: case 99: case 0x69:
            case OPX_FPATAN: case OPX_FYL2X: case OPX_FYL2XP1: case 0xd2: case OPX_FCOMIP: case OPX_FUCOMIP:
                return -1;
            case OPX_FCOMPP: case OPX_FUCOMPP:
                return -2;
            case OPX_FILD: case OPX_FLD: case 100: case OPX_FLDZ: case 0x80: case 0x81: case 0x82: case OPX_FLDLG2:
            case OPX_FLDLN2: case OPX_FPTAN: case 0x90: case OPX_FLD1:
                return 1;
            }
            break;
        }
    }
    return 0;
}

// 0x10c4f830: the compare t as fcomi/fcomip (-arch:SSE or later: the flags are set directly, no fnstsw/sahf). The branch
// `u` reading the flags gets its condition adapted; == and != also test the parity flag (unordered)
void __fastcall EmitFcomiCompare(TUPLE* t)
{
    TUPLE* leaf = 0;
    TUPLE* u = TupFindUseSym(t, L_SYM(T_DST(t)), &leaf);
    u8 cc = u->u.h.type & 0xf;
    TUPLE *cond, *lf, *ah, *ts, *b;
    SYM *fs, *tsym;
    int swap;

    L_REG(T_DST(t)) = RS_FLAGS;
    if (cc > 0 && cc < 3) {
        T_OP(t) = OPX_FUCOMIP;
    } else {
        T_OP(t) = OPX_FCOMIP;
        swap = 0;
        if ((RAW8(u, 0xb) & 1) != 0) {
            switch (cc) {
            case CC_ULT: case CC_ULE: swap = 1; break;
            case CC_UGT: case CC_UGE: break;
            default: __assume(0);
            }
        } else {
            switch (cc) {
            case CC_ULT: case CC_ULE: break;
            case CC_UGT: case CC_UGE: swap = 1; break;
            default: __assume(0);
            }
        }
        if (swap) {
            { TUPLE* a_ = T_SRC(t); TUPLE* b_ = T_NEXT(a_); TUPLE* c_ = T_NEXT(b_); T_SRC(t) = b_; T_NEXT(b_) = a_; T_NEXT(a_) = c_; }
            TupReverseCBranch(u);
            cc = u->u.h.type & 0xf;
        }
    }
    if (!ISST(T_NEXT(T_SRC(t)))) {                  // src1 must be on the stack first
        { TUPLE* a_ = T_SRC(t); TUPLE* b_ = T_NEXT(a_); TUPLE* c_ = T_NEXT(b_); T_SRC(t) = b_; T_NEXT(b_) = a_; T_NEXT(a_) = c_; }
        force_src1_to_st0(t);
        { TUPLE* a_ = T_SRC(t); TUPLE* b_ = T_NEXT(a_); TUPLE* c_ = T_NEXT(b_); T_SRC(t) = b_; T_NEXT(b_) = a_; T_NEXT(a_) = c_; }
        Fpstack[Fptop] = L_SYM(T_NEXT(T_SRC(t)));
        L_REG(T_NEXT(T_SRC(t))) = ST0;
    }
    if (!ISST(T_SRC(t))) {
        force_src1_to_st0(t);
        Fpstack[Fptop] = L_SYM(T_SRC(t));
        L_REG(T_SRC(t)) = ST0;
    }
    if (Fpstack[Fptop]->base == L_SYM(T_NEXT(T_SRC(t)))->base) {     // src1 is on top
        if (cc == CC_EQ || cc == CC_NE)
            { TUPLE* a_ = T_SRC(t); TUPLE* b_ = T_NEXT(a_); TUPLE* c_ = T_NEXT(b_); T_SRC(t) = b_; T_NEXT(b_) = a_; T_NEXT(a_) = c_; }
        else
            LfMakeFxch(t, T_TY(t));
    }
    Fpstack[Fptop] = 0;
    L_REG(T_SRC(t)) = ST0;
    Fpstack[Fptop - 1] = 0;
    Fptop--;
    L_REG(T_NEXT(T_SRC(t))) = ST1;
    pop_st0(t);
    Fptop--;
    if (cc == CC_EQ || cc == CC_NE) {
        // unordered operands set PF: lahf; test ah,0x44 and branch on parity instead
        cond = T_NEXT(T_SRC(u));
        fs = SymMakeTmpReg(0x2001);
        lf = TupMakeReg(OPREG, 0x2001, fs, fs);
        ah = TupMakeUnary(OPX_LAHF, 0x2001, lf, cond, TupInsertBefore, u);
        L_SYM(T_DST(ah)) = L_SYM(lf);
        fs->def = ah;
        L_REG(T_SRC(ah)) = RS_FLAGS;
        L_REG(T_DST(ah)) = RS_AH;
        tsym = SymMakeTmpReg(0x9000);
        ts = TupMakeReg(OPREG, 0x9000, tsym, RS_FLAGS);
        b = TupMakeBinary(OPX_TEST, 0x2001, ts, T_DST(ah), TupMakeIntConst(0x2001, 0x44), TupInsertBefore, u);
        tsym->def = b;
        TupReplaceSrc(u, cond, ts);
        CCPChangeCC(u, (cc == CC_EQ) + 0xd);
    }
}

// 0x10c4fb40: -arch:SSE and later: move every x87 compare directly in front of the branch that reads its flags
// (fcomi needs the compare adjacent), copying its operands into temps so that nothing is clobbered in between
void __fastcall LoFltUseSdsuCC(FUNC* f)
{
    TUPLE *cur, *next, *end, *br, *c;

    if (Module->arch == 2 || Module->arch == 3) {
        BLOCK* last = (BLOCK*)f->fg->g.last;
        BLOCK* first = (BLOCK*)f->fg->g.first;

        end = last->end;
        cur = T_NEXT(first->first);
        while (cur != end) {
            next = T_NEXT(cur);
            if ((cur->u.h.iflags & 1) != 0 && T_OP(cur) == OPBRANCH) {
                br = L_SYM(T_NEXT(T_SRC(cur)))->def;        // the compare that sets the branch's condition
                if ((T_TY(br) & 0xf000) == 0x5000 && T_OP(br) == OPCMP && br != T_PREV(cur)) {
                    c = TupMakeTmpUnary(OPASSIGN, T_TY(br), T_SRC(br), TupInsertBefore, br);
                    TupReplaceSrc(br, T_SRC(br), T_DST(c));
                    c = TupMakeTmpUnary(OPASSIGN, T_TY(br), T_NEXT(T_SRC(br)), TupInsertBefore, br);
                    TupReplaceSrc(br, T_NEXT(T_SRC(br)), T_DST(c));
                    if (T_PREV(br) != 0)
                        T_NEXT(T_PREV(br)) = T_NEXT(br);
                    if (T_NEXT(br) != 0)
                        T_PREV(T_NEXT(br)) = T_PREV(br);
                    T_PREV(br) = 0;
                    T_NEXT(br) = 0;
                    T_PREV(br) = T_PREV(cur);
                    T_PREV(cur) = br;
                    T_NEXT(br) = cur;
                    T_NEXT(T_PREV(br)) = br;
                }
            }
            cur = next;
        }
    }
}
