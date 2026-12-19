// c2.dll fppeeps.obj (F:\SP\vctools\compiler\utc\src\P2\x86\fppeeps.c): the x87 peepholes run after register
// allocation (FPPeeps: fld/fstp and fxch elimination, reversed operand forms, fop/pop forms, fld + fop folding) and
// the x87 stack tracker they use (FpTrackFPStack, FpAssignStackLevelAndFxch). Functions in original address order;
// status per function in fppeeps.md. First draft: written from the disassembly and Ghidra C, compiled, not tuned.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701)
#define ICE_FILE C2_SRCDIR L"x86\\fppeeps.c"     // ICE(line): the original fppeeps.c's line numbers

// il.h tuple accessors (this module's shorthand)
#define SRC(t)   ((t)->u.instr.src)
#define DST(t)   ((t)->u.instr.dst)
#define NXT(t)   ((t)->u.h.next)
#define PRV(t)   ((t)->u.ins.prev)
#define OPC(t)   ((t)->u.h.opcode)
#define KD(t)    ((t)->u.h.kind)
#define TYP(t)   ((t)->u.h.type)
#define REGSYM(l) ((l)->u.reg.reg)
#define RNUM(l)  (REGSYM(l)->key)                   // register number (ST0 = 0x2f)
#define ISFTY(t) (TY_CLASS(TYP(t)) == 5)
#define ST0 (&RegSym[0x2f])
#define ST1 (&RegSym[0x30])
#define ST2 (&RegSym[0x31])
#define OPX_FXCH 0x5f
#define OPX_FLD  0x60
#define OPX_FMOV 0x63
// unlink a tuple from the stream and free it (as the original inlines it)
#define UNLINKFREE(x) do { if (PRV(x) != 0) *(TUPLE**)PRV(x) = NXT(x); if (NXT(x) != 0) PRV(NXT(x)) = PRV(x); \
                           PRV(x) = 0; NXT(x) = 0; TupFree(x); } while (0)
#define INSTR_IS_FP(t) ((t)->u.h.iflags & 1)
#define IS_REG_LEAF(l) ((l)->u.h.kind == TK_REG)
#define FLD_OPS(l)     ((TUPLE**)((char*)(l) + 0x28))
#define FST_OPS(l)     ((TUPLE**)((char*)(l) + 0x2c))
// an instruction the stack tracker treats as touching the x87 stack
#define FPSTK_INSTR(t) ((((t)->u.h.iflags & 1) != 0) && (ISFTY(t) || KD(t) == TK_CALL || OPC(t) == 0x1a5 || \
                        OPC(t) == 0x5b || OPC(t) == 0x5a))
// ST0..ST7 stack refill (the 8 entries 7..0 numbered 0..7, FPPEEPS_id = 8 afterwards)
__forceinline static void FpResetStack(void)
{
    int* p = &FpStack[7];
    int id = 0;
    do {
        *p-- = id++;
    } while ((int)p >= (int)FpStack);
    FPPEEPS_id = id;
}

// 0x10c2bdc0 regs: t ebx
TUPLE* __fastcall try_op_pop_peep(TUPLE* t)
{
    TUPLE* next = NXT(t);
    TUPLE* prev = PRV(t);
    TUPLE* pp = PRV(prev);
    int idx;
    TUPLE* s;
    for (idx = 0;; idx++) {
        if (f_opc_p_table[idx] == (int)OPC(t))
            break;
        if (idx > 5)
            return next;
    }
    if (KD(prev) == TK_INSTR && ISFTY(prev)) {
        int pop = OPC(prev);
        if ((pop == OPX_FLD || pop == 0x56) &&
            (TYP(prev) == 0x5004 || (TYP(prev) == 0x5008 && pop != 0x56)) &&
            KD(DST(prev)) == TK_REG && RNUM(DST(prev)) == 0x2f &&
            KD(SRC(prev)) != TK_REG &&
            (pop == OPX_FLD || ((1 << TY_CLASS(TYP(SRC(prev)))) & 0x1e) == 0 || TY_SIZE(TYP(SRC(prev))) != 8) &&
            (s = SRC(t), KD(s) == TK_REG && RNUM(s) == 0x30 && KD(NXT(s)) == TK_REG && RNUM(NXT(s)) == 0x2f) &&
            KD(DST(t)) == TK_REG) {
            if (pop == OPX_FLD)
                OPC(prev) = f_opc_table[idx];
            else
                OPC(prev) = f_opc_m_table[idx];
            TupInsertAfterLeaf(prev, FLD_OPS(prev), NXT(SRC(t)));
            {
                TUPLE* a = *FLD_OPS(prev);
                TUPLE* b = NXT(a);
                TUPLE* c;
                *FLD_OPS(prev) = b;             // swap the first two operands
                c = NXT(b);
                NXT(b) = a;
                NXT(a) = c;
            }
            TupRemove(t);
            return next;
        }
    }
    {
        unsigned v = OPC(t) - 0x45u;
        if (v <= 5 && v != 0xffffffffu && KD(pp) == TK_INSTR && ISFTY(pp) && SRC(pp) != 0) {
        int ppop = OPC(pp);
        if (is_load(ppop) && KD(prev) == TK_INSTR && ISFTY(prev) &&
            (SRC(prev) == 0 || KD(SRC(prev)) != TK_REG || RNUM(SRC(prev)) != 0x2f) &&
            is_load(OPC(prev)) &&
            (TYP(pp) == 0x5004 || (TYP(pp) == 0x5008 && ppop != 0x56)) &&
            KD(DST(pp)) == TK_REG && RNUM(DST(pp)) == 0x2f &&
            KD(SRC(pp)) != TK_REG &&
            (s = SRC(t), KD(s) == TK_REG && RNUM(s) == 0x30 && KD(NXT(s)) == TK_REG && RNUM(NXT(s)) == 0x2f) &&
            KD(DST(t)) == TK_REG) {
            if (ppop == OPX_FLD) {
                int op = f_opc_table[idx];
                if (s != 0)
                    OPC(t) = op;
            }
            else
                OPC(t) = f_opc_m_table[idx];
            TupReplaceSrc(t, *FLD_OPS(t), SRC(pp));
            {
                TUPLE* a = *FLD_OPS(t);
                TUPLE* b = NXT(a);
                TUPLE* c;
                *FLD_OPS(t) = b;
                c = NXT(b);
                NXT(b) = a;
                NXT(a) = c;
            }
            TupRemove(pp);
            return next;
        }
        }
    }
    if (Speed != 0 && KD(*FLD_OPS(t)) == TK_REG && RNUM(*FLD_OPS(t)) == 0x30 && KD(NXT(*FLD_OPS(t))) == TK_REG &&
        RNUM(NXT(*FLD_OPS(t))) == 0x2f)
        return try_fld_fopp_peep(t, idx);
    return next;
}

// 0x10c2c0d0 regs: t esi
TUPLE* __fastcall try_rev_op_peep(TUPLE* t)
{
    int op = OPC(t);
    TUPLE* next = NXT(t);
    TUPLE* prev = PRV(t);
    if ((unsigned)(op - 0x45) <= 5 && op - 0x45 >= 0) {
        TUPLE* s = SRC(t);
        if (OPC(next) == OPX_FMOV && KD(SRC(next)) == TK_REG && RNUM(SRC(next)) == 0x2f && KD(DST(next)) == TK_REG &&
            KD(s) == TK_REG && RNUM(s) == 0x2f && KD(NXT(s)) == TK_REG &&
            RNUM(DST(next)) == RNUM(NXT(s))) {
            TUPLE* a;
            TUPLE* b;
            TUPLE* c;
            OPC(t) = f_opc_r_p_table[op - 0x45];
            TupRemove(next);
            a = *FLD_OPS(t);
            b = NXT(a);
            *FLD_OPS(t) = b;
            c = NXT(b);
            NXT(b) = a;
            NXT(a) = c;
            if (ISFTY(prev))
                return prev;
            if ((unsigned)OPC(prev) <= 0 || (unsigned)OPC(prev) >= 0x273)
                return next;
            if ((Opcode_dope[OPC(prev)] & 1) != 0)
                return prev;
            return next;
        }
        if (Speed != 0)
            next = try_rev_op_peep2(t, op - 0x45);
    }
    return next;
}

// 0x10c2c1b0 regs: op eax
int __fastcall is_load(unsigned long op)
{
    switch (op) {
    case 0x56:
    case 0x60:
    case 0x7f:
    case 0x80:
    case 0x81:
    case 0x82:
    case 0x83:
    case 0x84:
    case 0x94:
        return 1;
    default:
        return 0;
    }
}

// 0x10c2c220 regs: t stack
TUPLE* __fastcall try_fxch_peep(TUPLE* t)
{
    TUPLE* next = NXT(t);
    TUPLE* prev = PRV(t);
    TUPLE* pp = PRV(prev);
    int op;
    int idx;
    int rev = 1;
    if (is_load(OPC(prev)) && is_load(OPC(pp)) &&
        (SRC(prev) == 0 || KD(SRC(prev)) != TK_REG) &&
        (SRC(pp) == 0 || KD(SRC(pp)) != TK_REG) &&
        RNUM(SRC(t)) == 0x30) {
        TupMoveAfter(pp, prev);
        TupRemove(t);
        return next;
    }
    op = OPC(next);
    if (op == OPX_FMOV && KD(SRC(next)) == TK_REG && RNUM(SRC(next)) == 0x2f && KD(DST(next)) == TK_REG &&
        RNUM(DST(next)) == 0x2f) {
        REGSYM(DST(next)) = &RegSym[RNUM(SRC(t))];
        LfFPCanonicalFormDst(next);
        TupRemove(t);
    }
    else {
        for (idx = 0; idx < 6; idx++)
            if (f_opc_r_p_table[idx] == op)
                break;
        if (idx >= 6) {
            for (idx = 0; idx < 6; idx++)
                if (f_opc_p_table[idx] == op)
                    break;
            if (idx > 5)
                return next;
            rev = 0;
        }
        {
            TUPLE* s = SRC(next);
            if (KD(s) != TK_REG || KD(NXT(s)) != TK_REG || RNUM(NXT(s)) != 0x2f || RNUM(s) != RNUM(SRC(t)))
                return next;
            if (rev)
                OPC(next) = f_opc_p_table[idx];
            else
                OPC(next) = f_opc_r_p_table[idx];
            TupRemove(t);
        }
    }
    if ((TY_CLASS(TYP(prev)) == 5 || ((unsigned)OPC(prev) > 0 && OPC(prev) < 0x273 && (Opcode_dope[OPC(prev)] & 1) != 0)) &&
        ((unsigned)OPC(prev) <= 0 || OPC(prev) >= 0x273 || (Opcode_dope[OPC(prev)] & 2) == 0))
        return prev;
    return next;
}

// 0x10c2c410 regs: f stack
void __fastcall FPPeeps(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = NXT(((BLOCK*)f->fg->g.first)->first);
    for (;;) {
        TUPLE* next;
        if (t == end)
            return;
        next = NXT(t);
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (KD(t) == TK_INSTR) {
            LfFPCanonicalFormSrc(t);
            LfFPCanonicalFormDst(t);
            switch (OPC(t)) {
            case 99:
                if ((Module->flags44c & 0x8000000) == 0 && TY_SIZE(TYP(t)) != 8) {
                    TUPLE* p = PRV(t);
                    TUPLE* src;
                    TUPLE* dst;
                    TUPLE* mv;
                    if (!((CurFunc->pragstat & 0x1000) == 0 &&
                          KD(p) == TK_INSTR && OPC(p) == OPX_FLD &&
                          (src = SRC(p), KD(src) != TK_REG) &&
                          (dst = DST(t), KD(dst) != TK_REG && TYP(dst) == TYP(src)) &&
                          (Speed != 0 || TYP(p) == 0x5004) &&
                          (KD(src) != TK_INDIR || src->u.mem.index == 0) &&
                          (KD(dst) != TK_INDIR || dst->u.mem.index == 0))) {
                        if ((CurFunc->pragstat & 0x1000) != 0 || (mv = try_int_move(t)) == 0)
                            break;
                    }
                    else
                        mv = p;
                    OPC(mv) = OP_MOV;
                    TupReplaceDst(mv, DST(mv), DST(t));
                    ConvertFltMovToIntMov(mv);
                    if (KD(SRC(mv)) == TK_REG)
                        TupChangeToSym(SRC(mv));
                    if (KD(DST(mv)) == TK_REG)
                        TupChangeToSym(DST(mv));
                    next = NXT(t);
                    TupRemove(t);
                    LoFixIndirections(mv);
                    LoLegalizeTuple(mv);
                    if (TYP(mv) == 0x1008)
                        LoMapI64(mv);
                }
                break;
            case 0x5c: case 0x5d: case 0x5e: case 0x107: case 0x108: {
                TUPLE* p = PRV(t);
                if (KD(p) == TK_INSTR) {
                    int pop;
                    while ((pop = OPC(p), pop == 0x76 || pop == 0x75 || pop == 0x77 || pop == 0x89 || pop == 0x8c ||
                            pop == 0xd7 || pop == 0xd6)) {
                        if (DST(p)->u.reg.sym != SRC(NXT(p))->u.reg.sym)
                            break;
                        p = PRV(p);
                        if (KD(p) != TK_INSTR)
                            break;
                    }
                    if (KD(p) == TK_INSTR && KD(NXT(t)) == TK_INSTR && OPC(p) == OPX_FLD && OPC(NXT(t)) == OPX_FMOV &&
                        KD(SRC(p)) == TK_REG && REGSYM(SRC(p)) == ST0 &&
                        KD(DST(next)) == TK_REG && REGSYM(DST(next)) == ST0 &&
                        KD(SRC(t)) == TK_REG &&
                        (SRC(t)->u.reg.sym == DST(p)->u.reg.sym || PRV(t) != p) &&
                        (KD(NXT(SRC(t))) != TK_REG || NXT(SRC(t))->u.reg.sym != SRC(p)->u.reg.sym || PRV(t) == p)) {
                        TUPLE* nr;
                        TupReplaceSrc(NXT(p), FLD_OPS(NXT(p)), SRC(p));
                        nr = TupMakeReg(OPREG, TYP(t), ST0, ST0);
                        TupAppendDst(t, nr);
                        if (KD(SRC(t)) == TK_REG)
                            REGSYM(SRC(t)) = &RegSym[RNUM(SRC(t))];
                        next = NXT(next);
                        TupRemove(p);
                        TupRemove(NXT(t));
                    }
                }
                break;
            }
            case 0x5f:
                if (REGSYM(SRC(t)) == ST0) {
                    TUPLE* def = SRC(t)->u.reg.sym->def;
                    if (def != 0) {
                        TupReplaceDst(def, DST(def), DST(t));
                        TupRemove(t);
                    }
                }
                break;
            case 0x45: case 0x46: case 0x47: case 0x48: case 0x49: case 0x4a:
                {
                    TUPLE* op2;
                    TUPLE* prevop;
                    if (REGSYM(SRC(t)) == ST0 && REGSYM(DST(t)) == ST0 &&
                        (op2 = NXT(SRC(t)), NXT(op2) == 0) &&
                        (prevop = LfFindPrevFPOpInBlock(t)) != 0 && OPC(prevop) == OPX_FLD &&
                        KD(SRC(prevop)) == TK_REG && REGSYM(SRC(prevop)) == ST0 && NXT(SRC(prevop)) == 0) {
                        if (KD(op2) == TK_SYM || KD(op2) == TK_INDIR)
                            FldFp0FopMemPeep(t, prevop);
                        else if (REGSYM(op2) == ST0)
                            REGSYM(op2) = ST1;
                    }
                }
                break;
            case 0x8e: {
                TUPLE* n2;
                for (n2 = NXT(t); n2 != 0; n2 = NXT(n2))
                    if (INSTR_IS_FP(n2))
                        break;
                if (OPC(n2) == 0x8e) {
                    *(TUPLE**)PRV(t) = NXT(t);
                    PRV(NXT(t)) = PRV(t);
                    TupFree(t);
                }
                break;
            }
            }
        }
        t = next;
    }
}

// 0x10c2c930 regs: fop esi, fld ebx
void __fastcall FldFp0FopMemPeep(TUPLE* fop, TUPLE* fld)
{
    int idx = ((unsigned)(OPC(fop) - 0x45) <= 5) ? (int)(OPC(fop) - 0x45) : -1;
    TUPLE* leaf = SRC(fld);
    TupUnlinkSrc(fld, leaf);
    TupAppendSrc(fld, NXT(SRC(fop)));
    TYP(fld) = TYP(SRC(fld));
    leaf->u.reg.reg = ST1;
    TYP(leaf) = TYP(fop);
    TupReplaceSrc(fop, NXT(SRC(fop)), leaf);
    OPC(fop) = f_opc_r_table[idx];
}

// 0x10c2c9a0 regs: v esi
int __fastcall findFPDepth(int v)
{
    int d = 0;
    int* p;
    if (fpd >= 0) {
        p = &FpStack[fpd];
        do {
            if (*p == v)
                return d;
            d++;
            p--;
        } while (d <= fpd);
    }
    return 0;
}

// 0x10c2c9d0 regs: n eax
__declspec(noinline) void __fastcall FPexchange(int n)
{
    int top = FpStack[fpd];
    if (n < 8) {
        int* p = &FpStack[fpd - n];
        FpStack[fpd] = *p;
        *p = top;
        return;
    }
    ICE(0x294);
}

// 0x10c2ca20 regs: n eax, t stack
__declspec(noinline) void __fastcall fppFPXchToTop(TUPLE* t, int n)
{
    TUPLE* where;
    TUPLE* a;
    TUPLE* b;
    if (n == 0)
        return;
    FPexchange(n);
    where = PRV(t);
    while (where != 0) {
        if (((ISFTY(where) || KD(where) == TK_CALL || KD(where) == TK_BRANCH || KD(where) == TK_LABEL ||
              KD(where) == TK_SWITCH || KD(where) == TK_INTRINSIC || KD(where) == TK_BLOCK || OPC(where) == 0x1a5 ||
              OPC(where) == 0x5b || OPC(where) == 0x5a) && OPC(where) != 0x294))
            break;
        where = PRV(where);
    }
    if (where == 0)
        ICE(0x2c8);
    if (KD(t) == TK_CALL) {
        SSR* tgt;
        TUPLE* s = SRC(t);
        if (KD(s) == TK_CODEADDR)
            tgt = (SSR*)s->u.sym.u.ssr;
        else if (((1u << KD(s)) & 0x1e) == 0 || (tgt = s->u.sym.u.sym->base->ssr) == 0 ||
                 (tgt->attr & 0x400) == 0)
            tgt = 0;
        if (tgt == SsrFtol2) {
            n--;
            if (n == 0)
                return;
            where = PRV(where);
        }
    }
    {
        SYM* r = &RegSym[0x2f + n];
        a = TupAlloc(TK_REG);
        OPC(a) = OPREG;
        TYP(a) = 0x500a;
        a->u.reg.sym = r;
        a->u.reg.reg = r;
    }
    b = TupAlloc(TK_REG);
    OPC(b) = OPREG;
    TYP(b) = 0x500a;
    b->u.reg.sym = ST0;
    b->u.reg.reg = ST0;
    TupMakeUnary(OPX_FXCH, 0x500a, b, a, TupInsertAfter, where);
}

// 0x10c2cb50
void __fastcall SaveFPStack(void)
{
    int i;
    for (i = 0; i < 16; i++)
        fpStackSave[i] = FpStack[i];
    fpdSave = fpd;
}

// 0x10c2cc20 regs: first stack
void __fastcall CheckFPStack(TUPLE* first)
{
    int i;
    for (i = 0; i <= fpd; i++) {
        if (FpStack[i] != fpStackSave[i]) {
            int d = findFPDepth(fpStackSave[i]);
            fppFPXchToTop(first, d);
            fppFPXchToTop(first, fpd - i);
        }
    }
}

// 0x10c2cc90 regs: t stack
TUPLE* __fastcall try_fld_fstp_peep(TUPLE* t)
{
    TUPLE* p;
    TUPLE* before;
    unsigned st;
    if (Speed == 0)
        return NXT(t);
    st = RNUM(SRC(t)) - 0x2e;
    for (p = NXT(t); p != 0; p = NXT(p)) {
        unsigned pop;
        switch (KD(p)) {
        case TK_BRANCH: case TK_PRAGMA: case TK_ENTRY: case TK_EXIT: case TK_LABEL:
            return NXT(t);
        }
        pop = OPC(p);
        if (pop == OPX_FXCH) {
            unsigned n = RNUM(SRC(p)) - 0x2f;
            if (st == n)
                st = 0;
            else if (st == 0)
                st = n;
        }
        else if (INSTR_IS_FP(p) && (ISFTY(p) || KD(p) == TK_CALL || pop == 0x1a5 || pop == 0x5b || pop == 0x5a)) {
            TUPLE* o;
            if (st == 0) {
                if (pop == OPX_FMOV && IS_REG_LEAF(DST(p)) && REGSYM(DST(p))->kind == SK_REG &&
                    RNUM(DST(p)) == 0x2f)
                    break;
            }
            if (pop == OPX_FMOV && IS_REG_LEAF(DST(p)) && REGSYM(DST(p))->kind == SK_REG &&
                (unsigned)(RNUM(DST(p)) - 0x2f) == (st & 0xffff))
                break;
            for (o = SRC(p); o != 0; o = NXT(o))
                if (IS_REG_LEAF(o) && TY_CLASS(TYP(o)) == 5 && (unsigned)(RNUM(o) - 0x2f) == (st & 0xffff))
                    return NXT(t);
            st += LfFPRegsPressure(p);
            if ((int)st < 0)
                return NXT(t);
        }
    }
    FpResetStack();
    FpStack[8] = RNUM(SRC(t)) - 0x2f;
    fpd = 8;
    if (FpTrackFPStack(PRV(p), NXT(t)) != -1) {
        int d = fpd - RNUM(DST(p));
        int* top = &FpStack[fpd];
        fpd--;
        FpStack[d + 0x2f] = *top;                        // (0x10d0fa64 + d*4: the slot the popped value lands in)
        SaveFPStack();
        fpd = 7;
        {
            int* q = &FpStack[7];
            int id = 0;
            do { *q-- = id++; } while ((int)q >= (int)FpStack);
        }
        FpAssignStackLevelAndFxch(PRV(p), NXT(t));
        CheckFPStack(p);
        before = PRV(t);
        UNLINKFREE(t);
        UNLINKFREE(p);
        return NXT(before);
    }
    return NXT(t);
}

// 0x10c2cef0 regs: t eax, idx stack
TUPLE* __fastcall try_fld_fopp_peep(TUPLE* t, int idx)
{
    TUPLE* p = PRV(t);
    volatile int fromfld = 0;
    unsigned st = 0;
    for (;;) {
        unsigned pop;
        if (p == 0)
            goto track;
        switch (KD(p)) {
        case TK_BRANCH: case TK_PRAGMA: case TK_ENTRY: case TK_EXIT: case TK_LABEL:
            return NXT(t);
        }
        pop = OPC(p);
        if (pop == OPX_FXCH) {
            unsigned n = RNUM(SRC(p)) - 0x2f;
            if (st == n)
                st = 0;
            else if (st == 0)
                st = n;
        }
        else if (INSTR_IS_FP(p) && (ISFTY(p) || KD(p) == TK_CALL || pop == 0x1a5 || pop == 0x5b || pop == 0x5a) &&
                 pop != 0x294) {
            TUPLE* o;
            if (st == 0 && pop == OPX_FLD) {
                TUPLE* src = SRC(p);
                TUPLE* q;
                if (KD(src) == TK_REG) {
                    st = RNUM(src) - 0x2e;
                    fromfld = 1;
                    for (q = NXT(p); q != t; q = NXT(q)) {
                        for (o = DST(q); o != 0; o = NXT(o))
                            if (IS_REG_LEAF(o) && TY_CLASS(TYP(o)) == 5 && (unsigned)(RNUM(o) - 0x2f) == (st & 0xffff))
                                return NXT(t);
                        if (OPC(q) == OPX_FXCH && (unsigned)(RNUM(SRC(q)) - 0x2f) == (st & 0xffff))
                            st = RNUM(DST(q)) - 0x2f;
                        st += LfFPRegsPressure(q);
                    }
                }
                else {
                    if (TYP(src) == 0x500a)
                        return NXT(t);
                    if (KD(src) == TK_INDIR) {
                        int b = src->u.mem.base ? RNUM(src->u.mem.base) : 0;
                        int x = src->u.mem.index ? RNUM(src->u.mem.index) : 0;
                        for (q = NXT(p); q != t; q = NXT(q))
                            for (o = DST(q); o != 0; o = NXT(o))
                                if (IS_REG_LEAF(o) && (RNUM(o) == b || RNUM(o) == x))
                                    return NXT(t);
                    }
                    for (q = NXT(p); q != t; q = NXT(q))
                        for (o = DST(q); o != 0; o = NXT(o))
                            if (ItfPartialInterf(o, src) != 0)
                                return NXT(t);
                    fromfld = 0;
                }
track:
                LfFPCanonicalFormSrc(t);
                LfFPCanonicalFormDst(t);
                {
                    int* q = &FpStack[7];
                    int id = 0;
                    do { *q-- = id++; } while ((int)q >= (int)FpStack);
                    FpStack[8] = 0;
                    id = 0;
                    FPPEEPS_id = 8;
                    fpd = 8;
                }
                if (fromfld) {
                    FPPEEPS_id = FpStack[8];
                    FpStack[8] = RNUM(SRC(p)) - 0x2f;
                }
                else
                    FPPEEPS_id = FpStack[8] + 2;
                if (FpTrackFPStack(PRV(p), NXT(p)) != -1) {
                    SaveFPStack();
                    if (OPC(p) == OPX_FLD)
                        OPC(t) = f_opc_table[idx];
                    else
                        OPC(t) = f_opc_m_table[idx];
                    REGSYM(SRC(t)) = ST0;
                    REGSYM(DST(t)) = ST0;
                    if (fromfld)
                        REGSYM(NXT(SRC(t))) = ST2;
                    else
                        TupReplaceSrc(t, NXT(SRC(t)), SRC(p));
                    TYP(t) = TYP(p);
                    LfFPCanonicalFormSrc(t);
                    LfFPCanonicalFormDst(t);
                    fpd = 7;
                    {
                        int* q = &FpStack[7];
                        int id = 0;
                        do { *q-- = id++; } while ((int)q >= (int)FpStack);
                    }
                    FpAssignStackLevelAndFxch(PRV(p), NXT(p));
                    CheckFPStack(NXT(p));
                    UNLINKFREE(p);
                }
                return NXT(t);
            }
            st -= LfFPRegsPressure(p);
            if ((int)st < 0)
                return NXT(t);
            for (o = SRC(p); o != 0; o = NXT(o))
                if (IS_REG_LEAF(o) && TY_CLASS(TYP(o)) == 5 && (unsigned)(RNUM(o) - 0x2f) == (st & 0xffff))
                    return NXT(t);
        }
        p = PRV(p);
    }
}

// 0x10c2d2b0 regs: t eax, idx stack
TUPLE* __fastcall try_rev_op_peep2(TUPLE* t, int idx)
{
    TUPLE* p;
    unsigned s1, s2 = 0;
    int r;
    TUPLE* op1 = *FLD_OPS(t);
    if (KD(op1) != TK_REG || RNUM(op1) == 0x2f)
        return NXT(t);
    s1 = RNUM(op1) - 0x2f;
    for (p = NXT(t); p != 0; p = NXT(p)) {
        unsigned pop;
        TUPLE* o;
        switch (KD(p)) {
        case TK_BRANCH: case TK_PRAGMA: case TK_ENTRY: case TK_EXIT: case TK_LABEL:
            return NXT(t);
        }
        pop = OPC(p);
        if (pop == OPX_FXCH) {
            unsigned n = RNUM(SRC(p)) - 0x2f;
            if (s1 == n)
                s1 = 0;
            else if (s1 == 0)
                s1 = n;
            if (s2 == n)
                s2 = 0;
            else if (s2 == 0)
                s2 = n;
        }
        else if (INSTR_IS_FP(p) && (ISFTY(p) || KD(p) == TK_CALL || pop == 0x1a5 || pop == 0x5b || pop == 0x5a) &&
                 pop != 0x294) {
            if (s2 == 0 && pop == OPX_FMOV && IS_REG_LEAF(DST(p)) && (unsigned)(RNUM(DST(p)) - 0x2f) == (s1 & 0xffff))
                break;
            for (o = SRC(p); o != 0; o = NXT(o))
                if (IS_REG_LEAF(o) && TY_CLASS(TYP(o)) == 5 && (unsigned)(RNUM(o) - 0x2f) == (s1 & 0xffff))
                    return NXT(t);
            r = LfFPRegsPressure(p);
            s1 += r;
            s2 += r;
            if ((int)s1 < 0)
                return NXT(t);
            if ((int)s2 < 0)
                return NXT(t);
        }
    }
    fpd = 7;
    FpResetStack();
    if (FpTrackFPStack(PRV(p), NXT(t)) != -1) {
        int regn;
        FpStack[fpd - s1] = FpStack[fpd];
        fpd--;
        SaveFPStack();
        {
            int* q = &FpStack[7];
            int id = 0;
            do { *q-- = id++; } while ((int)q >= (int)FpStack);
        }
        regn = RNUM(NXT(*FLD_OPS(t))) - 0x2f;
        FpStack[7 - regn] = 0;
        OPC(t) = f_opc_r_p_table[idx];
        {
            TUPLE* a = *FLD_OPS(t);
            TUPLE* b = NXT(a);
            TUPLE* c = NXT(b);
            *FLD_OPS(t) = b;
            NXT(b) = a;
            NXT(a) = c;
        }
        fpd = 6;
        REGSYM(DST(t)) = &RegSym[0x2f + regn];
        LfFPCanonicalFormSrc(t);
        LfFPCanonicalFormDst(t);
        FpAssignStackLevelAndFxch(PRV(p), NXT(t));
        CheckFPStack(p);
        UNLINKFREE(p);
        return t;
    }
    return NXT(t);
}

// 0x10c2d540 regs: t stack
TUPLE* __fastcall try_int_move(TUPLE* t)
{
    TUPLE* dst = DST(t);
    TUPLE* srcl = SRC(t);
    SYM* sym;
    TUPLE* def;
    if (KD(dst) != TK_REG && KD(srcl) == TK_REG && (sym = srcl->u.reg.sym, sym->kind == SK_TMP) &&
        (def = sym->def) != 0 && TYP(t) == 0x5004 && KD(dst) != TK_INDIR && OPC(def) == OPX_FLD) {
        TUPLE* s2 = SRC(def);
        if (KD(s2) != TK_REG && TYP(s2) == TYP(dst) && (KD(s2) != TK_INDIR || s2->u.mem.index == 0)) {
            TUPLE* q = NXT(def);
            if (q != t) {
                TUPLE* stop = NXT(PRV(t));
                int count = 0;
                for (; q != stop; q = NXT(q)) {
                    if (INSTR_IS_FP(q)) {
                        TUPLE* o;
                        if (count++ > 10)
                            return 0;
                        for (o = SRC(q); o != 0; o = NXT(o))
                            if (ItfPartialInterf(o, dst) != 0)
                                return 0;
                        for (o = DST(q); o != 0; o = NXT(o))
                            if (ItfPartialInterf(o, dst) != 0)
                                return 0;
                    }
                }
            }
            fpd = 7;
            FpResetStack();
            if (FpTrackFPStack(PRV(def), NXT(def)) != -1) {
                SaveFPStack();
                {
                    int* q = &FpStack[7];
                    int id = 0;
                    do { *q-- = id++; } while ((int)q >= (int)FpStack);
                }
                fpd = 6;
                FpAssignStackLevelAndFxch(PRV(def), NXT(def));
                CheckFPStack(NXT(def));
                return def;
            }
        }
    }
    return 0;
}

// 0x10c2d6e0 regs: f eax
void __fastcall FpEliminateFxch(FUNC* f)
{
    TUPLE* blk;
    if (Speed == 0 || (f->flags & 0x20) == 0)
        return;
    for (blk = f->fg->g.first; blk != 0; blk = *(TUPLE**)blk) {
        TUPLE* first = ((BLOCK*)blk)->first;
        TUPLE* end = ((BLOCK*)blk)->end;
        fpd = 7;
        FpResetStack();
        if (FpTrackFPStack(end, first) >= 0) {
            SaveFPStack();
            fpd = 7;
            FpResetStack();
            FpAssignStackLevelAndFxch(end, first);
            /* the scan reuses the (freed) fxch tuples to find the last stack instruction */
            {
                TUPLE* e = end;
                while (e != 0 && e != first && !ISFTY(e) && KD(e) != TK_CALL && KD(e) != TK_INTRINSIC &&
                       OPC(e) != 0x1a5 && OPC(e) != 0x5b && OPC(e) != 0x5a)
                    e = PRV(e);
                CheckFPStack(NXT(e));
            }
        }
    }
}

// 0x10c2d7d0 regs: last eax, first edx
int __fastcall FpTrackFPStack(TUPLE* last, TUPLE* first)
{
    TUPLE* sentinel = NXT(last);
    int swapped = 0;        // bVar7
    int lastWasXch = 0;     // bVar8
    TUPLE* t = first;
    while (t != sentinel) {
        int d = fpd;
        int n = 0;
        TUPLE* dst;
        TUPLE* o;
        int cls;
        TUPLE* next = NXT(t);
        if (!INSTR_IS_FP(t) || !(ISFTY(t) || KD(t) == TK_CALL || OPC(t) == 0x1a5 || OPC(t) == 0x5b || OPC(t) == 0x5a))
            goto cont;
        if ((unsigned)OPC(t) <= 0x294) {
            int k = OPC(t) - 0x5f;
            if (OPC(t) != 0x294) {
                if (k == 0) {
                    FPexchange(RNUM(SRC(t)) - 0x2f);
                    if (swapped || (swapped = 0, lastWasXch))
                        swapped = 1;
                    lastWasXch = 1;
                    d = fpd;
                    goto cont;
                }
                if (k != 0x2f)
                    goto general;
            }
            goto cont;
        }
        if (OPC(t) == 0x298)
            return -1;
general:
        dst = DST(t);
        lastWasXch = 0;
        for (o = SRC(t); o != 0; o = NXT(o))
            if (IS_REG_LEAF(o) && TY_CLASS(TYP(o)) == 5)
                o->u.leaf.globId = FpStack[d - (RNUM(o) - 0x2f)];
        cls = KD(dst);
        if (cls == TK_REG && TY_CLASS(TYP(dst)) == 5)
            n = RNUM(dst) - 0x2f;
        switch (LfFPRegsPressure(t)) {
        case 1:
            if (d > 0xf)
                ICE(0x571);
            d++;
            FpStack[d] = FPPEEPS_id + 1;
            fpd = d;
            FPPEEPS_id++;
            break;
        case 0:
            if (cls == TK_REG && TY_CLASS(TYP(dst)) == 5) {
                FpStack[d - n] = FPPEEPS_id + 1;
                FPPEEPS_id++;
            }
            break;
        case -2:
            FpStack[d - n] = FPPEEPS_id + 1;
            d -= 2;
            fpd = d;
            FPPEEPS_id++;
            break;
        case -1:
            FpStack[d - n] = FPPEEPS_id + 1;
            d -= 1;
            fpd = d;
            FPPEEPS_id++;
            break;
        default:
            goto cont;
        }
        if (KD(dst) == TK_REG && TY_CLASS(TYP(dst)) == 5)
            dst->u.leaf.globId = FPPEEPS_id;
cont:
        t = next;
    }
    if (swapped)
        return 1;
    return -2;
}

// 0x10c2da20 regs: last eax, first ecx
void __fastcall FpAssignStackLevelAndFxch(TUPLE* last, TUPLE* first)
{
    TUPLE* sentinel = NXT(last);
    TUPLE* t = first;
    int d = fpd;
    while (t != sentinel) {
        TUPLE* next = NXT(t);
        TUPLE* dst;
        TUPLE* o;
        int dreg;
        int need1;
        if (!INSTR_IS_FP(t) || !(ISFTY(t) || KD(t) == TK_CALL || OPC(t) == 0x1a5 || OPC(t) == 0x5b || OPC(t) == 0x5a) ||
            OPC(t) == 0x294)
            goto cont;
        if (OPC(t) == OPX_FXCH) {
            UNLINKFREE(t);
            d = fpd;
            goto cont;
        }
        dst = DST(t);
        if (KD(dst) == TK_REG && TY_CLASS(TYP(dst)) == 5)
            dreg = RNUM(dst) - 0x2f;
        else
            dreg = 0;
        need1 = LfFPNeedSrc1AtST1(t);
        if (need1 != 0) {
            TUPLE* src0 = SRC(t);
            int r1, r2, depthDiff;
            if (src0 == 0)
                ICE(0x5c2);
            if (KD(src0) != TK_REG)
                ICE(0x5c3);
            r1 = RNUM(src0);
            r2 = RNUM(NXT(src0));
            depthDiff = r1 - 0x2f;
            if (r2 == 0x2f) {
                if (depthDiff < 1)
                    ICE(0x5c7);
                if (findFPDepth(depthDiff) != depthDiff) {
                    fppFPXchToTop(t, findFPDepth(depthDiff));
                    fppFPXchToTop(t, 1);
                }
            }
            else {
                if (r1 != 0x2f)
                    ICE(0x5cb);
                if (findFPDepth(r2 - 0x2f) != r2 - 0x2f) {
                    fppFPXchToTop(t, findFPDepth(r2 - 0x2f));
                    fppFPXchToTop(t, 1);
                }
            }
            fppFPXchToTop(t, findFPDepth(0));
            d = fpd;
        }
        for (o = SRC(t); o != 0; o = NXT(o)) {
            int rn, want, cur;
            d = fpd;
            if (need1 != 0)
                break;
            if (!IS_REG_LEAF(o) || TY_CLASS(TYP(o)) != 5)
                continue;
            rn = RNUM(o);
            want = rn - 0x2f;
            cur = findFPDepth(want);
            if (rn == 0x2f) {
                fppFPXchToTop(t, cur);
            }
            else if (KD(t) == TK_CALL) {
                if (want != cur) {
                    fppFPXchToTop(t, cur);
                    fppFPXchToTop(t, want);
                    fppFPXchToTop(t, cur);
                }
            }
            else {
                if (cur == 0) {
                    TUPLE* nx = NXT(o);
                    if (nx != 0) {
                        if (KD(nx) != TK_REG)
                            ICE(0x5e3);
                        if (REGSYM(nx)->kind != SK_REG || RNUM(nx) != 0x7f) {
                            cur = findFPDepth(want);
                            if (cur < 1)
                                ICE(0x5e5);
                            fppFPXchToTop(t, cur);
                            REGSYM(NXT(o)) = ST0;
                            goto assign;
                        }
                    }
                    cur = 0;
                }
assign:
                REGSYM(o) = &RegSym[0x2f + cur];
                if (dreg == want) {
                    REGSYM(dst) = &RegSym[0x2f + cur];
                    dreg = cur;
                }
            }
        }
        d = fpd;
        {
            int pr = LfFPRegsPressure(t);
            switch (pr) {
            case 0:
                if (KD(dst) == TK_REG && TY_CLASS(TYP(dst)) == 5)
                    FpStack[d - dreg] = dst->u.leaf.globId;
                break;
            case 1:
                if (d >= 0x10)
                    ICE(0x5fd);
                d++;
                FpStack[d] = DST(t)->u.leaf.globId;
                fpd = d;
                break;
            case -2:
            case -1:
                FpStack[d - dreg] = dst->u.leaf.globId;
                d += pr;
                fpd = d;
                break;
            }
        }
cont:
        t = next;
    }
}
