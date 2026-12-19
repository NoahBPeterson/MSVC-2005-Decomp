// c2.dll opeq.obj (F:\SP\vctools\compiler\utc\src\P2\opeq.c): the "op-equals" pass. Rewrites `t = a op b; x = t`
// pairs into the two-address form `x = x op b` when one operand of the defining operation is the destination
// itself (x = x + y written through a temp), so the encoder can use `add [x], y`. Opeq walks the function's tuple
// stream; opeq_tuple handles one OPASSIGN; deep_opeq searches the defining expression for the destination.
// Per-function status in opeq.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"opeq.c"

// opeq.obj file-scope state (no publics): the OPASSIGN being rewritten and what deep_opeq found
static TUPLE* Opeq_info;        // 0x10d439e0 the assignment `x = t`
static TUPLE* Opeq_dst;         // 0x10d439e4 its destination leaf x
static TUPLE* Opeq_found;       // 0x10d439e8 the operation in whose operands x was found
static TUPLE* Opeq_leaf;        // 0x10d439ec the operand leaf that equals x
static int    Opeq_flag;        // 0x10d439f0 1 when the path to it went through an OPADD
static int    Opeq_op;          // 0x10d439f4 the defining operation's opcode (OPSUB is searched as OPADD)

#define TYCLASS(t)    ((t)->u.h.type & 0xf000)
#define TYCLASS_FP    0x5000
#define SYMOF(l)      ((l)->u.reg.sym)                                // SYM* of a TK_REG/TK_SYM leaf
#define ISTMP(l)      ((l)->u.h.kind == TK_REG && SYMOF(l)->kind == SK_TMP)
#define IS_SYMLEAF(l) ((1 << (l)->u.h.kind) & TK_SYMREF_MASK)
#define FP_STRICT     ((~(CurFunc->pragstat >> 12) & 1) == 0)         // pragma bit 12: fp semantics must be kept

// 10c715f0 regs: f edi
void __fastcall Opeq(FUNC* f)
{
    TUPLE* t;
    TUPLE* next;
    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = next) {
        next = t->u.h.next;
        if (t->u.ins.line != 0) {
            LineOffset = t->u.ins.line;
            LineNumber = f->baseLine + t->u.ins.line;
        }
        if (t->u.h.opcode == OPASSIGN || t->u.h.opcode == OPVOLATILEASSIGN) {
            TUPLE* s = t->u.instr.dst;
            if (s->u.h.kind != TK_REG || SYMOF(s)->kind != SK_TMP || SYMOF(s)->def == 0)
                opeq_tuple(t);
        }
    }
}

// 10c71660 regs: t on the stack
void __fastcall opeq_tuple(TUPLE* t)
{
    TUPLE *src, *def, *d;

    if (TYCLASS(t) == TYCLASS_FP)
        return;
    for (;;) {
        src = t->u.instr.src;
        if (src->u.h.kind == TK_REG && SYMOF(src)->kind == SK_TMP && SYMOF(src)->def != 0) {
            def = SYMOF(src)->def;                  // the temp's single definition
        } else {
            def = t->u.ins.prev;                    // or the instruction just before
            if (!((1 << src->u.h.kind) & TK_SYMREF_MASK))
                return;
            if (!(def->u.h.iflags & 1))
                return;
            d = def->u.instr.dst;
            if (d == 0 || !((1 << d->u.h.kind) & TK_SYMREF_MASK))
                return;
            if (SYMOF(d) != SYMOF(src))
                return;
        }
        Opeq_info = t;
        switch (def->u.h.opcode) {
        case OPXOR:
            d = def->u.instr.src;
            if (TyCompatible(t->u.h.type, d->u.h.next->u.h.type) && TupCmpLeafs(t->u.instr.dst, d->u.h.next) == 0) {
                opeq_xform(t, def, d->u.h.next, d);         // x = (a ^ x): x ^= a
                return;
            }
            // fall through to the shift-style check on the first operand
        case OPSHL:
        case OPSHR:
            d = def->u.instr.src;
            if (TyCompatible(t->u.h.type, d->u.h.type)
                && (def->u.h.opcode != OPSHR || t->u.h.type == d->u.h.type)
                && TupCmpLeafs(t->u.instr.dst, d) == 0) {
                if ((t->u.h.type & 0xfff) == 8 && def->u.h.opcode != OPXOR)
                    return;
                opeq_xform(t, def, d, d->u.h.next);         // x = (x op b): x op= b
                return;
            }
            break;
        case OPADD:
        case OPAND:
        case OPOR:
            Opeq_op = def->u.h.opcode;
            break;
        case OPSUB:
            Opeq_op = OPADD;
            break;
        default:
            return;
        }
        Opeq_dst = t->u.instr.dst;
        Opeq_flag = 0;
        if (deep_opeq(def, 0)) {
            src = t->u.instr.src;
            if (!(src->u.h.kind == TK_REG && SYMOF(src)->kind == SK_TMP && SYMOF(src)->def != 0)) {
                // the source is not a plain temp: copy it into a new one first
                TUPLE* nr = TupMakeTmpReg(def->u.instr.dst->u.h.type);
                TUPLE* cp = TupCopy(t->u.instr.dst);
                cp = TupChangeLeafType(cp, def->u.h.type);
                TupMakeUnary(OPASSIGN, def->u.h.type, nr, cp, TupInsertAfter, t);
                TupReplaceDstMemOpt(def, def->u.instr.dst, nr);
                SymSetSyDef(SYMOF(nr), def);
                src = nr;
            }
            {
                TUPLE* nw = TupMakeBinary(def->u.h.opcode, t->u.h.type, t->u.instr.dst,
                                          t->u.instr.dst, src, 0, 0);
                if (TupReadsVolatile(t->u.instr.dst))
                    TupVolatilize(nw, 0);
                TupReplace(t, nw);
                if (def->u.h.opcode == OPSUB || Opeq_flag != 0)
                    nw->u.h.opcode = OPADD;
                if (TYCLASS(Opeq_found) == TYCLASS_FP && Opeq_found->u.h.opcode == OPADD
                    && (((unsigned char)(~(CurFunc->pragstat >> 12)) & 1) == 0))
                    Opeq_found->u.h.opcode = OPMUL;
                nw = nop_const(Opeq_found);
                TupReplaceSrcMemOpt(Opeq_found, Opeq_leaf, nw);
                opeq_optimize(Opeq_found);
                return;
            }
        }
        if (opeq_tryToCreateOpeq(def, t) == 0)
            return;
        if (TYCLASS(t) == TYCLASS_FP)
            return;
    }
}

// 10c71950: look for the destination Opeq_dst among the operands of the expression x (descending through temps'
// single definitions); records the operation and operand in Opeq_found/Opeq_leaf
int __fastcall deep_opeq(TUPLE* x, int flag)
{
    int op;
    TUPLE* d;

    if ((1 << x->u.h.kind) & TK_LEAF_MASK) {
        if (!(x->u.h.kind == TK_REG && SYMOF(x)->kind == SK_TMP))
            return 0;
        x = SYMOF(x)->def;
        if (x == 0 || x->u.instr.src == 0 || x->u.instr.src->u.h.next == 0)
            return 0;
    }
    op = x->u.h.opcode;
    if (op == OPADD)
        flag = 1;
    if (Opeq_op != op && !(Opeq_op == OPADD && op == OPSUB))
        return 0;
    if (op != OPDIV && op != OPSUB) {
        d = x->u.instr.src->u.h.next;
        if (TyCompatible(Opeq_info->u.h.type, d->u.h.type) && TupCmpLeafs(Opeq_dst, d) == 0) {
            Opeq_leaf = x->u.instr.src->u.h.next;
            Opeq_found = x;
            Opeq_flag = flag;
            return 1;
        }
    }
    d = x->u.instr.src;
    if (TyCompatible(Opeq_info->u.h.type, d->u.h.type) && TupCmpLeafs(Opeq_dst, d) == 0) {
        Opeq_leaf = x->u.instr.src;
        Opeq_found = x;
        Opeq_flag = flag;
        return 1;
    }
    if (TYCLASS(x) == TYCLASS_FP
        && (((unsigned char)(~(CurFunc->pragstat >> 12)) & 1) == 0))
        return 0;
    if (deep_opeq(x->u.instr.src, flag))
        return 1;
    if (x->u.h.opcode == OPDIV || x->u.h.opcode == OPSUB)
        return 0;
    return deep_opeq(x->u.instr.src->u.h.next, flag) != 0;
}

// 10c71ac0 regs: def ebx, t stack. `def` reads a temp that the instruction before it assigned from the
// destination: fold that assignment into def (def's temp operand becomes the assignment's source).
int __fastcall opeq_tryToCreateOpeq(TUPLE* def, TUPLE* t)
{
    TUPLE* opnd0 = def->u.instr.src;
    TUPLE* opnd;
    TUPLE* as;
    TUPLE* srcl;

    if (ISTMP(opnd0)) {
        opnd = opnd0;
    } else {
        opnd = opnd0->u.h.next;
        if (!ISTMP(opnd))
            goto fail;
    }
    if (opnd == 0)
        goto fail;
    as = SYMOF(opnd)->def;
    if (def->u.ins.prev != as)
        goto fail;
    if (as->u.h.opcode != OPASSIGN && as->u.h.opcode != OPVOLATILEASSIGN)
        goto fail;
    srcl = as->u.instr.src;
    if (((1 << srcl->u.h.kind) & TK_SYMREF_MASK) && SYMOF(srcl)->kind == SK_TMP)
        goto fail;
    if (TupCmpLeafs(t->u.instr.dst, srcl) != 0)
        goto fail;
    if (((1 << srcl->u.h.kind) & TK_MEMREF_MASK) && (srcl->u.leaf.lflags & 0x40)) {   // volatile memory
        if (def->u.ins.prev != as)
            goto fail;
        if (t->u.ins.prev != def)
            goto fail;
    }
    TupReplaceSrcMemOpt(def, opnd, as->u.instr.src);
    TupRemove(as);
    return 1;
fail:
    return 0;
}

// 10c71b90 regs: t esi, def ebx, a/b stack. Replace `t: x = temp` and its definition `def: temp = ...` by one
// instruction `x = a op b` (op = def's opcode) placed where t was.
void __fastcall opeq_xform(TUPLE* t, TUPLE* def, TUPLE* a, TUPLE* b)
{
    TUPLE* nw;
    TUPLE* s = t->u.instr.src;

    if (!(s->u.h.kind == TK_REG && SYMOF(s)->kind == SK_TMP && SYMOF(s)->def != 0))
        TupMakeUnary(OPASSIGN, def->u.h.type, def->u.instr.dst, t->u.instr.dst, TupInsertAfter, t);
    nw = TupMakeBinary(def->u.h.opcode, t->u.h.type, t->u.instr.dst, a, b, 0, 0);
    if ((((1 << nw->u.h.kind) & TK_VOLMASK) && (nw->u.leaf.lflags & 0x40))
        || (!((1 << nw->u.h.kind) & TK_VOLMASK) && (nw->u.h.iflags & 1)
            && (TupHasVolatileSrc(nw) || TupHasVolatileDst(nw))))
        TupVolatilize(nw, 0);
    // insert nw before t, then unlink and free t and def
    nw->u.ins.prev = t->u.ins.prev;
    t->u.ins.prev = nw;
    nw->u.h.next = t;
    nw->u.ins.prev->u.h.next = nw;
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
    def->u.ins.prev->u.h.next = def->u.h.next;
    def->u.h.next->u.ins.prev = def->u.ins.prev;
    TupFree(def);
}

// 10c71c70 regs: t eax: the identity element of t's operation (0 for + - | ^ << , 1 for * /, all ones for &)
__int64 __fastcall nop_val(TUPLE* t)
{
    switch (t->u.h.opcode) {
    case OPAND:
        return -1;
    case OPADD:
    case OPSUB:
    case OPSHL:
    case OPSHR:
    case OPOR:
    case OPXOR:
        return 0;
    case OPMUL:
    case OPDIV:
        return 1;
    default:
        __assume(0);
    }
}

// 10c71cc0 regs: t eax: an integer constant of t's type holding nop_val(t)
#pragma inline_depth(0)
TUPLE* __fastcall nop_const(TUPLE* t)
{
    volatile __int64 v = nop_val(t);
    TY ty = t->u.h.type;
    TUPLE* c = TupAlloc(TK_ICONST);
    c->u.h.opcode = OPICONST;
    c->u.h.type = ty;
    c->u.icon.value = TupFixIval(v, ty);
    return c;
}
#pragma inline_depth()

// 10c71d10 regs: t edi: after the rewrite, fold a copy or negation feeding t's second operand into t
TUPLE* __fastcall opeq_optimize(TUPLE* t)
{
    TUPLE* b = t->u.instr.src->u.h.next;
    TUPLE* e;
    unsigned eop;

    if (IS_SYMLEAF(b) && SYMOF(b)->def != 0) {
        e = OptExpr(SYMOF(b)->def);
        eop = e->u.h.opcode;
        if (eop == OPASSIGN) {
            if (TyCompatible(b->u.h.type, e->u.h.type)) {
                TupReplaceSrcMemOpt(t, b, e->u.instr.src);
                TupRemove(e);
                return t;
            }
        }
        if (t->u.h.opcode == OPADD && eop == OPNEG) {
            if (TyCompatible(b->u.h.type, e->u.h.type)) {
                TupReplaceSrcMemOpt(t, b, e->u.instr.src);
                TupRemove(e);
                t->u.h.opcode = OPSUB;
            }
        }
    }
    return t;
}
