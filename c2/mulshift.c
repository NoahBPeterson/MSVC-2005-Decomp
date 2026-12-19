// c2.dll mulshift.obj (F:\SP\vctools\compiler\utc\src\P2\mulshift.c): multiplication and division by constants.
// Multiplies become shift/lea/add sequences found by a cost search (MsFindSequence, memoised in a 0x1ff-bucket
// hash of msnode); divides by a constant become a multiply-high by a "magic number" plus shifts (Hacker's
// Delight). Mul2Shift runs once per function after lowering. Functions in original address order; status per
// function in mulshift.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305)
#define ICE_FILE C2_SRCDIR L"mulshift.c"
#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

smag MsGetSignedMagic_smag;             // 0x10d11048 (static local of MsGetSignedMagic)
umag MsGetUnsignedMagic_umag;           // 0x10d11028 (static local of MsGetUnsignedMagic)

/* ---- helpers shared by the bodies ---- */
#define MS_SRC(t)   ((t)->u.instr.src)
#define MS_DST(t)   ((t)->u.instr.dst)
#define MS_SRC1(t)  (MS_SRC(t)->u.h.next)               // the second source operand (the constant of a mul/div)
#define MS_ICLO(l)  ((int)(l)->u.icon.value)
#define MS_ICHI(l)  (((int*)&(l)->u.icon.value)[1])
#define MS_BIG      0x7fffffff                          // "no profitable sequence"
#define MS_UNSEARCHED 500

// The original inlined MsEstimateLeaCost into MsInit; keep an out-of-line copy for the cost estimator itself.
__forceinline static unsigned int MsEstimateLeaCostInl(MulOp op, int flag)
{
    unsigned cost = 4;
    int mult, sh;

    switch (op) {
    case MO_LEA2: case MO_LEA4: case MO_LEA8: break;
    case MO_LEA3: case MO_LEA5: case MO_LEA9: return 6;
    default: ICE(0xaf);
    }
    if (flag != 0) {
        mult = MsFindMultiple(op);
        MsMakeOdd(mult, &sh);
        sh = MsEstimateShiftCost(sh);
        if (sh < 4)
            cost = sh;
    }
    return cost;
}

// A fresh integer constant leaf the way the original open-coded it (TupMakeIntConst inlined)
__forceinline static TUPLE* MsIntConst(TY ty, int lo, int hi)
{
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = ty;
    c->u.icon.value = ((i64)hi << 32) | (unsigned)lo;
    return c;
}

// A fresh physical-register-style leaf (OPREG) of a new temp: SymMakeTmpReg + TupAlloc(TK_REG), sym == reg
__forceinline static TUPLE* MsRegLeaf(TY ty)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* l = TupAlloc(TK_REG);
    l->u.reg.sym = s;
    l->u.reg.reg = s;
    l->u.h.opcode = OPREG;
    l->u.h.type = ty;
    return l;
}

// TupMakeTmpReg as inlined into MsCreateRealCopy: OPLOCAL initially (0x27a), promoted to OPREG with
// DummyGlobreg when the type is enregisterable and /Ot globopt is on.
__forceinline static TUPLE* MsRealCopyLeaf(TY ty)
{
    TUPLE* l;
    SYM* s = SymMakeTmpReg(ty);

    l = TupAlloc(TK_SYM);
    l->u.reg.sym = s;
    l->u.h.opcode = OPLOCAL;
    l->u.h.type = ty;
    if (TyAttrTab[TyGetIndex(ty)][0] != 0 && Globopt_flag != 0 && FWvmSafe == 0) {
        l->u.h.kind = TK_REG;
        l->u.h.opcode = OPREG;
        l->u.reg.reg = (SYM*)&DummyGlobreg;
    }
    return l;
}

// The result tuple's destination leaf is a tmp: record its single definition (SymSetSyDef inlined when the
// temp has no equivalence chain)
__forceinline static void MsSetDef(SYM* s, TUPLE* def)
{
    if (s->base->equivNext == 0)
        s->def = def;
    else
        SymSetSyDef(s, def);
}

// Unlink t from the stream and free it (the divide tuple is replaced by the sequence)
__forceinline static void MsDeleteTuple(TUPLE* t)
{
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
}

// Convert the final quotient leaf `q` to the divide tuple's own result type and define the divide's destination
// as that value (the tail shared by MsSignedDivide and MsUnsignedDivide). `tmpTy` is 0x1004 / 0x2004.
__forceinline static void MsStoreQuotient(TUPLE* t, TUPLE* q, TY tmpTy)
{
    TUPLE* dst = MS_DST(t);
    TY dty = dst->u.h.type;
    TUPLE* def;

    if (TY_SIZE(dty) == 4) {
        def = TupMakeUnary(OPASSIGN, tmpTy, dst, q, TupInsertBefore, t);
    } else if (Wvm_flag == 0 && RTC_ShorteningConvert == 0) {
        TUPLE* cp = TupCopy(q);
        TUPLE* r = SzoRetypeLeaf(cp, dty, 0);
        def = TupMakeUnary(OPASSIGN, dty, dst, r, TupInsertBefore, t);
    } else {
        def = TupMakeUnary(OPCONVERT, dty, dst, q, TupInsertBefore, t);
    }
    if ((1 << dst->u.h.kind) & TK_SYMREF_MASK) {
        SYM* s = dst->u.reg.sym;
        if (s->def != 0)
            MsSetDef(s, def);
    }
}

// 10ba8b10  n > 0 shift counts cost n; (a dead /Ot and globopt test precedes the return in the original)
__declspec(noinline) unsigned int __fastcall MsEstimateShiftCost(int n)
{
    C2_ASSERT(n > 0, 0x65);
    return n;
}

NOINL
// 10ba8b50  cost of a lea-based step; flag: the lea also adds the copy of x
unsigned int __fastcall MsEstimateLeaCost(MulOp op, int flag)
{
    unsigned cost;
    int mult, sh;

    switch (op) {
    case MO_LEA2:
    case MO_LEA4:
    case MO_LEA8:
        break;
    case MO_LEA3:
    case MO_LEA5:
    case MO_LEA9:
        return 6;
    default:
        ICE(0xaf);
    }
    cost = 4;
    if (flag != 0) {
        mult = MsFindMultiple(op);
        MsMakeOdd(mult, &sh);
        sh = MsEstimateShiftCost(sh);
        if (sh < 4)
            cost = sh;
    }
    return cost;
}
INL

// 10ba8bd0  the lea that multiplies by 3, 4, 5, 8 or 9 (0 when none)
MulOp __fastcall MsFindEquivLeaOpcode(int mult, int unused)
{
    // The probe's LTCG peels off the first `if` of this function; a harmless dummy keeps the real checks.
    if (mult == -1)
        return MO_NONE;
    if (mult == 3)
        return MO_LEA3;
    if (mult == 4)
        return MO_LEA4;
    if (mult == 5)
        return MO_LEA5;
    if (mult == 8)
        return MO_LEA8;
    if (mult == 9)
        return MO_LEA9;
    return MO_NONE;
}

NOINL
// 10ba8c10  cost of building a node with operator `op` (shift: log2 count of the shifted part)
unsigned int __fastcall MsEstimateOpcodeCost(MulOp op, int shift)
{
    MulOp lea;
    int m;

    switch (op) {
    case MO_NEG:
        return MsOpCost[op];
    case MO_ADDSH:
        m = shift * 2 + 1;
        if (m == 2)
            return MsEstimateLeaCost(MO_LEA2, 1);
        __assume(m != -1);
        lea = MsFindEquivLeaOpcode(m, 0);
        if (lea != MO_NONE)
            return MsEstimateLeaCost(lea, 1);
        return MsEstimateShiftCost(shift) + 2;
    case MO_SUBSH:
        m = shift * 2;
        if (m == 2)
            return MsEstimateLeaCost(MO_LEA2, 0) + 1;
        __assume(m != -1);
        lea = MsFindEquivLeaOpcode(m, 0);
        if (lea != MO_NONE)
            return MsEstimateLeaCost(lea, 0) + 1;
        return MsEstimateShiftCost(shift) + 2;
    case MO_RSUBSH:
        m = shift * 2;
        if (m == 2)
            return MsEstimateLeaCost(MO_LEA2, 0) + 2;
        __assume(m != -1);
        lea = MsFindEquivLeaOpcode(m, 0);
        if (lea != MO_NONE)
            return MsEstimateLeaCost(lea, 0) + 2;
        return MsEstimateShiftCost(shift) + 3;
    case 5:
        return MsEstimateShiftCost(shift) + 2;
    case 6:
        return MsEstimateShiftCost(shift) + 2;
    case 7:
        return MsEstimateShiftCost(shift) + 2;
    case MO_LEA2:
        return MsEstimateLeaCost(op, 1);
    case MO_LEA3:
        return MsEstimateLeaCost(op, 1);
    case MO_LEA4:
        return MsEstimateLeaCost(op, 1);
    case MO_LEA5:
        return MsEstimateLeaCost(op, 1);
    case MO_LEA8:
        return MsEstimateLeaCost(op, 1);
    case MO_LEA9:
        return MsEstimateLeaCost(op, 1);
    default:
        ICE(0x115);
    }
}
INL

// 10ba8d10  *pp is a tmp that is used again: make a second copy `*out` of it (and re-point *pp at a fresh copy so
// both stay live); when the tmp is itself a single copy of a multi-def temp, copy that temp instead
void __fastcall MsCreateRealCopy(TUPLE** pp, TUPLE** out, int unused)
{
    TUPLE* src = *pp;
    TUPLE* def = src->u.reg.sym->def;
    TUPLE* a;
    TUPLE* b;
    TUPLE* c;
    TUPLE* leaf;

    if (def->u.h.opcode == OPASSIGN) {
        TUPLE* dsrc = MS_SRC(def);
        if (((1 << dsrc->u.h.kind) & TK_SYMREF_MASK) && dsrc->u.reg.sym->kind == SK_TMP &&
            dsrc->u.reg.sym->def == 0 && src->u.h.type == dsrc->u.h.type) {
            *out = MS_DST(TupMakeTmpUnary(OPASSIGN, src->u.h.type, dsrc, TupInsertAfter, def));
            return;
        }
    }
    leaf = MsRealCopyLeaf(src->u.h.type);
    a = TupMakeUnary(OPASSIGN, src->u.h.type, leaf, *pp, TupInsertAfter, def);
    b = TupMakeTmpUnary(OPASSIGN, src->u.h.type, leaf, TupInsertAfter, a);
    *pp = MS_DST(b);
    c = TupMakeTmpUnary(OPASSIGN, leaf->u.h.type, leaf, TupInsertAfter, b);
    *out = MS_DST(c);
}

NOINL
// 10ba8e40  emit *pp = base-shifted-to-n: n is base << k; k < 4 reuses the memoised lea/shift sequence for 1<<k
void __fastcall MsEmitShift(int n, int base, TUPLE** pp, TUPLE* t)
{
    unsigned k = 0;
    int v = base;
    TUPLE* c;
    int hi = 0;

    do {
        v = v * 2;
        k++;
    } while (n != v);
    if (k <= 3) {
        MsEmitCode(MsLookup(mulshift_hash_table, 1 << k), pp, t);
        return;
    }
    c = MsIntConst(0x2004, k, hi);
    *pp = MS_DST(TupMakeTmpBinary(OPSHL, t->u.h.type, *pp, c, TupInsertBefore, t));
}
INL

// 10ba8ee0  multiplier of a lea operator: 8..13 -> 2,3,4,5,8,9
int __fastcall MsFindMultiple(MulOp lea)
{
    switch (lea) {
    case MO_LEA2: return 2;
    case MO_LEA3: return 3;
    case MO_LEA4: return 4;
    case MO_LEA5: return 5;
    case MO_LEA8: return 8;
    case MO_LEA9: return 9;
    default: __assume(0);
    }
}

// 10ba8f30  lea operator for a multiplier 2..9 (2,3,4,5,8,9 only)
MulOp __fastcall MsFindLea(int mult)
{
    switch (mult) {
    case 2: return MO_LEA2;
    case 3: return MO_LEA3;
    case 4: return MO_LEA4;
    case 5: return MO_LEA5;
    case 8: return MO_LEA8;
    case 9: return MO_LEA9;
    default: __assume(0);
    }
}

// 10ba8f80  emit the instructions for sequence node n applied to *pp (inserted before t); returns n->val
int __fastcall MsEmitCode(msnode* n, TUPLE** pp, TUPLE* t)
{
    int val = n->val;
    TUPLE* copy;
    TUPLE* c;
    int mult, r;

    switch (n->op) {
    case MO_NONE:
        break;
    case MO_NEG:
        MsEmitCode(n->prev, pp, t);
        *pp = MS_DST(TupMakeTmpUnary(OPNEG, t->u.h.type, *pp, TupInsertBefore, t));
        break;
    case MO_ADDSH:
        MsCreateRealCopy(pp, &copy, 0);
        r = MsEmitCode(n->prev, pp, t);
        MsEmitShift(val - 1, r, pp, t);
        *pp = MS_DST(TupMakeTmpBinary(OPADD, t->u.h.type, *pp, copy, TupInsertBefore, t));
        break;
    case MO_SUBSH:
        MsCreateRealCopy(pp, &copy, 0);
        r = MsEmitCode(n->prev, pp, t);
        MsEmitShift(val + 1, r, pp, t);
        *pp = MS_DST(TupMakeTmpBinary(OPSUB, t->u.h.type, *pp, copy, TupInsertBefore, t));
        break;
    case MO_RSUBSH:
        MsCreateRealCopy(pp, &copy, 0);
        r = MsEmitCode(n->prev, pp, t);
        MsEmitShift(1 - val, r, pp, t);
        *pp = MS_DST(TupMakeTmpBinary(OPSUB, t->u.h.type, *pp, copy, TupInsertBefore, t));
        *pp = MS_DST(TupMakeTmpUnary(OPNEG, t->u.h.type, *pp, TupInsertBefore, t));
        break;
    case MO_LEA2:
    case MO_LEA4:
    case MO_LEA8:
        mult = MsFindMultiple(n->op);
        MsEmitCode(n->prev, pp, t);
        {
            int sign = mult >> 31;
            c = MsIntConst(0x1004, mult, sign);
        }
        *pp = MS_DST(TupMakeTmpBinary(OPMUL, t->u.h.type, *pp, c, TupInsertBefore, t));
        break;
    case MO_LEA3:
    case MO_LEA5:
    case MO_LEA9:
        mult = MsFindMultiple(n->op);
        MsEmitCode(n->prev, pp, t);
        MsCreateRealCopy(pp, &copy, 0);
        {
            int odd = mult - 1;
            int sign = odd >> 31;
            c = MsIntConst(0x1004, odd, sign);
        }
        c = TupMakeTmpBinary(OPMUL, t->u.h.type, *pp, c, TupInsertBefore, t);
        *pp = MS_DST(TupMakeTmpBinary(OPADD, t->u.h.type, copy, MS_DST(c), TupInsertBefore, t));
        break;
    default:
        __assume(0);
    }
    return val;
}

// 10ba9200  try operator `op` (applied to a sequence for n): keep it if cheaper than node's current best
void __fastcall MsTryOption(int n, msnode* node, MulOp op, int unused)
{
    int opcost = MsEstimateOpcodeCost(op, unused);
    int budget = node->cost - opcost;
    msnode* s;

    if (budget > 0) {
        s = MsFindSequence(n, budget);
        if (s->prev != 0 && s->cost < (unsigned)budget) {
            node->prev = s;
            node->op = op;
            node->cost = s->cost + opcost;
        }
    }
}

// 10ba9250  cheapest sequence for multiplier n within `budget`; memoised (prev == 0 && cost == 500: not yet searched;
// afterwards cost 500 again if nothing was found)
NOINL
msnode* __fastcall MsFindSequence(int n, unsigned budget)
{
    msnode* node = MsLookup(mulshift_hash_table, n);
    unsigned s;
    int k, m, c, b;
    unsigned lim;
    msnode* seq;
    MulOp lea;

    if (node->prev != 0 || node->cost != MS_UNSEARCHED)
        return node;
    node->cost = budget;
    if (n <= 0) {
        // multiples of the lea strides (9, 5, 3)
        for (s = 8; (int)s >= 2; s = (int)s >> 1) {
            if ((int)s >= n && n % (int)(s + 1) == 0)
                MsTryOption(n / (int)(s + 1), node, MsFindLea(s + 1), 0);
        }
        // n = 1 - (m << k)
        m = 1 - n;
        k = 0;
        do { m = m / 2; k++; } while ((m & 1) == 0);
        if (k * 2 == 2)
            c = MsEstimateLeaCost(MO_LEA2, 0) + 2;
        else if ((lea = MsFindEquivLeaOpcode(k * 2, 0)) != MO_NONE)
            c = MsEstimateLeaCost(lea, 0) + 2;
        else
            c = MsEstimateShiftCost(k) + 3;
        lim = node->cost - c;
        if ((int)lim > 0) {
            seq = MsFindSequence(m, lim);
            if (seq->prev != 0 && seq->cost < lim) {
                node->prev = seq;
                node->op = MO_RSUBSH;
                node->cost = seq->cost + c;
            }
        }
        // n = (m << k) - 1
        m = n + 1;
        k = 0;
        do { m = m / 2; k++; } while ((m & 1) == 0);
        if (k * 2 == 2)
            c = MsEstimateLeaCost(MO_LEA2, 0) + 1;
        else if ((lea = MsFindEquivLeaOpcode(k * 2, 0)) != MO_NONE)
            c = MsEstimateLeaCost(lea, 0) + 1;
        else
            c = MsEstimateShiftCost(k) + 2;
        lim = node->cost - c;
        if ((int)lim > 0) {
            seq = MsFindSequence(m, lim);
            if (seq->prev != 0 && seq->cost < lim) {
                node->prev = seq;
                node->op = MO_SUBSH;
                node->cost = seq->cost + c;
            }
        }
    } else {
        for (s = 8; (int)s >= 2; s = (int)s >> 1) {
            if ((int)s <= n && n % (int)(s + 1) == 0)
                MsTryOption(n / (int)(s + 1), node, MsFindLea(s + 1), 0);
        }
        // n = (m << k) + 1
        m = n - 1;
        k = 0;
        do { m = m / 2; k++; } while ((m & 1) == 0);
        if (k * 2 + 1 == 2)
            c = MsEstimateLeaCost(MO_LEA2, 1);
        else if ((lea = MsFindEquivLeaOpcode(k * 2 + 1, 0)) != MO_NONE)
            c = MsEstimateLeaCost(lea, 1);
        else
            c = MsEstimateShiftCost(k) + 2;
        lim = node->cost - c;
        if ((int)lim > 0) {
            seq = MsFindSequence(m, lim);
            if (seq->prev != 0 && seq->cost < lim) {
                node->prev = seq;
                node->op = MO_ADDSH;
                node->cost = seq->cost + c;
            }
        }
        // n = (m << k) - 1
        m = n + 1;
        k = 0;
        do { m = m / 2; k++; } while ((m & 1) == 0);
        if (k * 2 == 2)
            c = MsEstimateLeaCost(MO_LEA2, 0) + 1;
        else if ((lea = MsFindEquivLeaOpcode(k * 2, 0)) != MO_NONE)
            c = MsEstimateLeaCost(lea, 0) + 1;
        else
            c = MsEstimateShiftCost(k) + 2;
        lim = node->cost - c;
        if ((int)lim > 0) {
            seq = MsFindSequence(m, lim);
            if (seq->prev != 0 && seq->cost < lim) {
                node->prev = seq;
                node->op = MO_SUBSH;
                node->cost = seq->cost + c;
            }
        }
    }
    if (node->prev == 0)
        node->cost = MS_UNSEARCHED;
    return node;
}
INL

// 10ba9550  turn t (x * constant) into a shift/lea/add sequence when it costs less than a multiply; returns the
// cost, MS_BIG when it declined
int __fastcall MsGenMulShift(TUPLE* t)
{
    unsigned m = MS_ICLO(MS_SRC1(t));            // the constant is the second source (MsOpmul put it there)
    unsigned budget;
    msnode* seq;
    TUPLE* local;
    TUPLE* s;
    TUPLE* tmp;
    int cost;

    if (m == 0 || TY_SIZE(t->u.h.type) != 4)
        return MS_BIG;
    budget = (Speed != 0 ? 7 : 0) + 2;
    if ((m & 1) != 0) {
        seq = MsFindSequence(m, budget);
        if (seq->prev == 0 || seq->cost >= budget)
            return MS_BIG;
        s = MS_SRC(t);
        if (s->u.h.kind != TK_REG || s->u.reg.sym->kind != SK_TMP || s->u.reg.sym->def == 0) {
            tmp = TupMakeTmpUnary(OPASSIGN, s->u.h.type, s, TupInsertBefore, t);
            if (MS_SRC(t)->u.leaf.lflags & 0x40)
                TupVolatilize(tmp, 0);
            TupReplaceSrc(t, MS_SRC(t), MS_DST(tmp));
        }
        local = MS_SRC(t);
        MsEmitCode(seq, &local, t);
        TupRemoveSrc(t, MS_SRC(t)->u.h.next);
        if (MS_SRC(t) != local)
            TupReplaceSrc(t, MS_SRC(t), local);
        cost = seq->cost;
    } else {
        unsigned odd = m;
        int k = 0, c;
        do { odd = (int)odd / 2; k++; } while ((odd & 1) == 0);
        c = MsEstimateShiftCost(k);
        if ((int)(budget - c) <= 0)
            return MS_BIG;
        seq = MsFindSequence(odd, budget - c);
        if (seq == 0 || seq->prev == 0 || seq->cost >= budget)
            return MS_BIG;
        s = MS_SRC(t);
        if (s->u.h.kind != TK_REG || s->u.reg.sym->kind != SK_TMP || s->u.reg.sym->def == 0) {
            tmp = TupMakeTmpUnary(OPASSIGN, s->u.h.type, s, TupInsertBefore, t);
            if (MS_SRC(t)->u.leaf.lflags & 0x40)
                TupVolatilize(tmp, 0);
            TupReplaceSrc(t, MS_SRC(t), MS_DST(tmp));
        }
        local = MS_SRC(t);
        {
            int r = MsEmitCode(seq, &local, t);
            MsEmitShift(m, r, &local, t);
        }
        TupRemoveSrc(t, MS_SRC(t)->u.h.next);
        TupReplaceSrc(t, MS_SRC(t), local);
        cost = seq->cost;
    }
    t->u.h.opcode = OPASSIGN;
    return cost;
}

// 10ba9730  strip factors of two: *shift = number of halvings until odd; returns the odd part
int __fastcall MsMakeOdd(int v, int* shift)
{
    int k = 0;

    do {
        v = v / 2;
        k++;
    } while ((v & 1) == 0);
    *shift = k;
    return v;
}

// 10ba9750  build the table and seed it with the identity (1), negation (-1) and the six lea multipliers
msnode** __fastcall MsInit(void)
{
    msnode** tab = (msnode**)getmem(0, 0x7fc);
    msnode* one;
    msnode* n;
    int i;

    for (i = 0; i < 0x1ff; i++)
        tab[i] = 0;
    one = MsLookup(tab, 1);
    one->prev = one;
    one->op = MO_NONE;
    one->cost = 0;

    n = MsLookup(tab, -1);
    n->prev = one;
    n->op = MO_NEG;
    n->cost = MsOpCost[1];

    n = MsLookup(tab, 2);
    n->prev = one;
    n->op = MO_LEA2;
    n->cost = MsEstimateLeaCostInl(MO_LEA2, 1);

    n = MsLookup(tab, 4);
    n->prev = one;
    n->op = MO_LEA4;
    n->cost = MsEstimateLeaCostInl(MO_LEA4, 1);

    n = MsLookup(tab, 8);
    n->prev = one;
    n->op = MO_LEA8;
    n->cost = MsEstimateLeaCostInl(MO_LEA8, 1);

    n = MsLookup(tab, 3);
    n->prev = one;
    n->op = MO_LEA3;
    n->cost = 6;

    n = MsLookup(tab, 5);
    n->prev = one;
    n->op = MO_LEA5;
    n->cost = 6;

    n = MsLookup(tab, 9);
    n->prev = one;
    n->op = MO_LEA9;
    n->cost = 6;
    return tab;
}

// 10ba9a60  find (or create, unsearched) the node for `key`
msnode* __fastcall MsLookup(msnode** table, int key)
{
    msnode* p;
    int h;
    if (key < 0)
        h = -key;
    else
        h = key;
    h %= 0x1ff;

    for (p = table[h]; p != 0; p = p->next)
        if (p->val == key)
            break;
    if (p == 0) {
        p = (msnode*)getmem(0, 0x14);
        p->val = key;
        p->prev = 0;
        p->cost = MS_UNSEARCHED;
        p->next = table[h];
        table[h] = p;
    }
    return p;
}

// 10ba9ad0  x / constant: replace by the magic-number sequence unless the divisor is 0 or a power of two; 1 if done
int __fastcall MsIntDivide(TUPLE* t)
{
    int d = MS_ICLO(MS_SRC1(t));
    int a, b;

    if (d == 0)
        return 0;
    a = d < 0 ? -d : d;
    if (a > 0) {
        b = a;
        if ((b & (a - 1)) == 0)
            return 0;
    }
    if ((t->u.h.type & 0xf000) == 0x1000) {
        MsSignedDivide(t);
        return 1;
    }
    MsUnsignedDivide(t);
    return 1;
}

// 10ba9b30  dst = mulhi(a, b) inserted before `where`; dst == 0 makes a fresh temp (whose single def is the result)
TUPLE* __fastcall MsCreateMulHi(unsigned short ty, TUPLE* dst, TUPLE* a, TUPLE* b, TUPLE* where)
{
    int fresh = (dst == 0);
    TUPLE* i;

    if (fresh)
        dst = MsRegLeaf(ty);
    i = TupMakeBinary(OPMULHI, ty, dst, a, b, TupInsertBefore, where);
    if (fresh)
        dst->u.reg.sym->def = i;
    return i;
}

// 10ba9ba0  signed divide by a constant: q = mulhi(n, M) (+/- n) >> s, plus the sign bit
void __fastcall MsSignedDivide(TUPLE* t)
{
    int dlo = MS_ICLO(MS_SRC1(t));
    int dhi = MS_ICHI(MS_SRC1(t));
    smag* mg = MsGetSignedMagic(dlo);
    int m = mg->m, mhi = m >> 31;
    int sh = mg->s;
    TUPLE* x = MS_SRC(t);
    TUPLE* c;
    TUPLE* tmp;
    TUPLE* n;
    TUPLE* hi;
    TUPLE* r;
    TUPLE* q;
    TUPLE* sign;
    TUPLE* sum;
    TUPLE* qt;
    TUPLE* dstLeaf;
    TUPLE* k31;
    TUPLE* tq;

    // n = x (copied to a temp)
    tmp = TupMakeTmpUnary(OPASSIGN, 0x1004, x, TupInsertBefore, t);
    if (x->u.leaf.lflags & 0x40)
        TupVolatilize(tmp, 0);
    n = MS_DST(tmp);
    // hi = mulhi(n, M)
    c = MsIntConst(0x1004, 0, 0);
    c->u.icon.value = TupFixIval((i64)m, 0x1004);
    dstLeaf = MsRegLeaf(0x1004);
    hi = TupMakeBinary(OPMULHI, 0x1004, dstLeaf, n, c, TupInsertBefore, t);
    dstLeaf->u.reg.sym->def = hi;
    q = MS_DST(hi);
    // correct for a magic number of the opposite sign
    if (dhi >= 0) {
        if ((dhi > 0 || dlo != 0) && mhi < 0)
            q = MS_DST(TupMakeTmpBinary(OPADD, 0x1004, q, n, TupInsertBefore, t));
    } else if (mhi >= 0 && (mhi > 0 || m != 0)) {
        q = MS_DST(TupMakeTmpBinary(OPSUB, 0x1004, q, n, TupInsertBefore, t));
    }
    if (sh != 0) {
        c = MsIntConst(0x1004, sh, sh >> 31);
        q = MS_DST(TupMakeTmpBinary(OPSHR, 0x1004, q, c, TupInsertBefore, t));
    }
    // q += (unsigned)q >> 31
    tmp = TupMakeTmpUnary(OPASSIGN, 0x1004, q, TupInsertBefore, t);
    if (q->u.leaf.lflags & 0x40)
        TupVolatilize(tmp, 0);
    tq = MS_DST(tmp);
    k31 = MsIntConst(0x1004, 0x1f, 0);
    dstLeaf = MsRealCopyLeaf(0x2004);
    r = TupMakeBinary(OPSHR, 0x2004, dstLeaf, tq, k31, TupInsertBefore, t);
    dstLeaf->u.reg.sym->def = r;
    sign = MS_DST(r);
    dstLeaf = MsRegLeaf(0x1004);
    sum = TupMakeBinary(OPADD, 0x1004, dstLeaf, tq, sign, TupInsertBefore, t);
    dstLeaf->u.reg.sym->def = sum;
    MsStoreQuotient(t, MS_DST(sum), 0x1004);
    MsDeleteTuple(t);
}

// 10baa000  signed magic number for divisor d (Hacker's Delight magic): 3..12 are tabulated
smag* __fastcall MsGetSignedMagic(long d)
{
    unsigned ad, t, anc, q1, r1, q2, r2, delta;
    int p;

    if (d >= 3 && (unsigned)d < 13)
        return (smag*)&MsSmagTab[d];
    ad = d < 0 ? -d : d;
    t = 0x80000000u + ((unsigned)d >> 31);
    anc = t - 1 - t % ad;
    p = 31;
    q1 = 0x80000000u / anc;
    r1 = 0x80000000u - q1 * anc;
    q2 = 0x80000000u / ad;
    r2 = 0x80000000u - q2 * ad;
    do {
        p++;
        q1 = 2 * q1;
        r1 = 2 * r1;
        if (r1 >= anc) {
            q1++;
            r1 -= anc;
        }
        q2 = 2 * q2;
        r2 = 2 * r2;
        if (r2 >= ad) {
            q2++;
            r2 -= ad;
        }
        delta = ad - r2;
    } while (q1 < delta || (q1 == delta && r1 == 0));
    MsGetSignedMagic_smag.m = q2 + 1;
    if (d < 0)
        MsGetSignedMagic_smag.m = -MsGetSignedMagic_smag.m;
    MsGetSignedMagic_smag.s = p - 32;
    return &MsGetSignedMagic_smag;
}

// 10baa0d0  unsigned divide by a constant (magic number, with the add fix-up when the magic needs 33 bits)
void __fastcall MsUnsignedDivide(TUPLE* t)
{
    umag* mg = MsGetUnsignedMagic(MS_ICLO(MS_SRC1(t)));
    int sh = mg->s;
    TUPLE* x = MS_SRC(t);
    TUPLE* c;
    TUPLE* tmp;
    TUPLE* hiInstr;
    TUPLE* q;               // the instruction whose destination holds the running quotient
    TUPLE* a;
    TUPLE* dstLeaf;
    TUPLE* x2;
    TUPLE* h;

    if (mg->add == 0) {
        if (x->u.h.type != 0x2004)
            x = MS_DST(TupMakeTmpUnary(OPCONVERT, 0x2004, x, TupInsertBefore, t));
        c = MsIntConst(0x2004, 0, 0);
        c->u.icon.value = TupFixIval((i64)mg->m, 0x2004);
        dstLeaf = MsRealCopyLeaf(0x2004);
        q = TupMakeBinary(OPMULHI, 0x2004, dstLeaf, x, c, TupInsertBefore, t);
        dstLeaf->u.reg.sym->def = q;
    } else {
        // x2 = x; hi = mulhi(x2, M); q = ((x2 - hi) >> 1) + hi
        tmp = TupMakeTmpUnary(OPASSIGN, 0x2004, x, TupInsertBefore, t);
        if (x->u.leaf.lflags & 0x40)
            TupVolatilize(tmp, 0);
        x2 = MS_DST(tmp);
        dstLeaf = MsRealCopyLeaf(0x2004);
        c = MsIntConst(0x2004, 0, 0);
        c->u.icon.value = TupFixIval((i64)mg->m, 0x2004);
        hiInstr = MsCreateMulHi(0x2004, dstLeaf, x2, c, t);
        h = MS_DST(hiInstr);
        a = TupMakeTmpBinary(OPSUB, 0x2004, x2, h, TupInsertBefore, t);
        c = MsIntConst(0x2004, 1, 0);
        a = TupMakeTmpBinary(OPSHR, 0x2004, MS_DST(a), c, TupInsertBefore, t);
        q = TupMakeTmpBinary(OPADD, 0x2004, MS_DST(a), h, TupInsertBefore, t);
        sh = sh - 1;
    }
    if (sh > 0) {
        c = MsIntConst(0x2004, sh, 0);
        q = TupMakeTmpBinary(OPSHR, 0x2004, MS_DST(q), c, TupInsertBefore, t);
    }
    MsStoreQuotient(t, MS_DST(q), 0x2004);
    MsDeleteTuple(t);
}

// 10baa4a0  unsigned magic number for divisor d (Hacker's Delight magicu): 3..12 are tabulated
umag* __fastcall MsGetUnsignedMagic(unsigned long d)
{
    unsigned nc, q1, r1, q2, r2, delta;
    int p;

    if (d - 3 <= 9)
        return (umag*)&MsUmagTab[d - 3];
    MsGetUnsignedMagic_umag.add = 0;
    p = 31;
    nc = -(-d % d) - 1;
    q1 = 0x80000000u / nc;
    r1 = 0x80000000u - q1 * nc;
    q2 = 0x7fffffffu / d;
    r2 = 0x7fffffffu - q2 * d;
    do {
        p++;
        if (r1 >= nc - r1) {
            q1 = 2 * q1 + 1;
            r1 = 2 * r1 - nc;
        } else {
            q1 = 2 * q1;
            r1 = 2 * r1;
        }
        if (r2 + 1 >= d - r2) {
            if (q2 >= 0x7fffffffu)
                MsGetUnsignedMagic_umag.add = 1;
            q2 = 2 * q2 + 1;
            r2 = 2 * r2 + 1 - d;
        } else {
            if (q2 >= 0x80000000u)
                MsGetUnsignedMagic_umag.add = 1;
            q2 = 2 * q2;
            r2 = 2 * r2 + 1;
        }
        delta = d - 1 - r2;
    } while (p < 64 && (q1 < delta || (q1 == delta && r1 == 0)));
    MsGetUnsignedMagic_umag.m = q2 + 1;
    MsGetUnsignedMagic_umag.s = p - 32;
    return &MsGetUnsignedMagic_umag;
}

// 10baa5c0  is t (x / constant) one MsIntDivide can handle (only when optimising for speed)
int __fastcall MsIntConsiderDiv(TUPLE* t)
{
    TY ty;
    TUPLE* s0;
    TUPLE* s1;

    if (Speed != 0) {
        ty = t->u.h.type;
        if ((1 << TY_CLASS(ty)) & 0x1e) {
            s0 = MS_SRC(t);
            s1 = s0->u.h.next;
            if (s1->u.h.kind == TK_ICONST && s0->u.h.kind != TK_ICONST) {
                i64 value = s1->u.icon.value;
                int lo = *(int*)&value;
                int hi = ((int*)&value)[1];
                if ((hi == 0 ||
                     (TY_CLASS(ty) == 1 && ((unsigned)lo & 0x80000000u) == 0x80000000u && hi == -1)) &&
                    TY_SIZE(ty) != 8)
                    return 1;
            }
        }
    }
    return 0;
}

// 10baa640  is t a multiply by a constant MsGenMulShift may take (a 32-bit-representable or power-of-two constant)
int __fastcall MsIntConsiderMul(TUPLE* t)
{
    TY ty = t->u.h.type;

    if ((1 << TY_CLASS(ty)) & 0x1e) {
        TUPLE* s1 = MS_SRC1(t);
        if (s1->u.h.kind == TK_ICONST) {
            i64 value = s1->u.icon.value;
            int lo = MS_ICLO(s1), hi = MS_ICHI(s1);
            if ((hi == 0 ||
                 (TY_CLASS(ty) == 1 && (lo & 0x80000000u) == 0x80000000u && hi == (unsigned)-1) ||
                 ((value & (value - 1)) == 0)) &&
                ty != 0x1008)
                return 1;
        }
    }
    return 0;
}

// 10baa6d0  x * constant: put the constant second and try a shift/add sequence
int __fastcall MsOpmul(TUPLE* t)
{
    int cost = MS_BIG;

    if (MsIntConsiderMul(t)) {
        TUPLE* s0 = MS_SRC(t);
        if (s0->u.h.next->u.h.kind == TK_ICONST && s0->u.h.kind != TK_ICONST) {
            cost = MsGenMulShift(t);
        } else if (s0->u.h.kind == TK_ICONST && s0->u.h.next->u.h.kind != TK_ICONST) {
            TUPLE* s1 = s0->u.h.next;                       // the constant second
            TUPLE* rest = s1->u.h.next;
            MS_SRC(t) = s1;
            s1->u.h.next = s0;
            s0->u.h.next = rest;
            cost = MsGenMulShift(t);
        }
    }
    return cost;
}

NOINL
// 10baa730  run over the function: multiplies by constants become sequences, divides by constants magic multiplies
void __fastcall Mul2Shift(FUNC* f)
{
    TUPLE* t;
    TUPLE* next;

    mulshift_hash_table = MsInit();
    t = ((BLOCK*)f->fg->g.first)->first;
    while (t != 0) {
        next = t->u.h.next;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        if (t->u.h.iflags & 1) {
            switch (t->u.h.opcode) {
            case OPMUL:
                MsOpmul(t);
                break;
            case OPDIV:
                if (MsIntConsiderDiv(t))
                    MsIntDivide(t);
                break;
            }
        }
        t = next;
    }
}
INL
