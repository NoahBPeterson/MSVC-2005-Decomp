// c2.dll sizeext.obj (F:\SP\vctools\compiler\utc\src\...\sizeext.c): size extension. After register allocation a
// byte/word move into a sub-register that is the only def of its 32-bit register (movzx/movsx or a plain mov of a
// constant or memory operand into al/ax...) can instead be done on the whole 32-bit register when nothing else
// reads or writes the wider register in between: SizeextTuple finds those, SizeextRegLiveNoConflict checks
// the liveness of the wider register's other parts, SizeextExtendTupleDst widens the instruction. First draft.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"sizeext.c"

// the register SYM covering [lo, lo+size) in a's equivalence chain (sizes and offsets in bits)
__forceinline static SYM* FindRegEquiv(SYM* a, int sizeBytes, int lo)
{
    SYM* s = a->base;
    while (sizeBytes * 8 != s->size || lo * 8 - s->offset != 0)
        s = s->equivNext;
    return s;
}
// register covering both x and y (they overlap or touch)
__forceinline static SYM* UnionReg(SYM* x, SYM* y)
{
    int lo, hiSize;
    if (y->offset < x->size + x->offset && x->offset < y->size + y->offset) {   // overlap
        lo = x->offset <= y->offset ? x->offset : y->offset;
        hiSize = y->size <= x->size ? x->size : y->size;
        return FindRegEquiv(y, hiSize / 8, lo);
    }
    lo = x->offset <= y->offset ? x->offset : y->offset;                        // adjacent
    hiSize = y->size + x->size;
    return FindRegEquiv(y, hiSize / 8, lo);
}

// 10c65000: per block, count the whole-register loads of each register, then try every instruction
void __fastcall Sizeext(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        { int i; for (i = 0; i < 0x5b; i++) LdDstRegDefCount[i] = 0; }
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            u32 op = t->u.h.opcode;
            if ((op == 1 || op == 0xc2 || op == 0xc4 || op == 0xc3 || op == 0xc5)
                && t->u.instr.dst->u.h.kind == TK_REG
                && (t->u.instr.src->u.h.kind == TK_SYM || t->u.instr.src->u.h.kind == TK_INDIR)) {
                SYM* reg = t->u.instr.dst->u.reg.reg;
                if (reg->kind == SK_REG && reg->base->key >= 1 && reg->base->key <= 8)
                    LdDstRegDefCount[reg->key - 1]++;
            }
        }
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (t->u.h.kind == 0xd) {
                if (t->u.ins.line != 0) {
                    LineOffset = t->u.ins.line;
                    LineNumber = f->baseLine + t->u.ins.line;
                }
                SizeextTuple(t);
            }
        }
    }
}

// 10c650f0 regs: t eax: widen a load into a sub-register when the whole register is free
void __fastcall SizeextTuple(TUPLE* t)
{
    u32 op = t->u.h.opcode;
    TUPLE* src;
    TUPLE* dst;
    SYM* reg;
    SYM* wide;

    if (op != 1 && op != 0xc2 && op != 0xc4)
        return;
    src = t->u.instr.src;
    if (!((1 << src->u.h.kind) & TK_LEAF_MASK))
        return;
    if (src->u.h.kind != TK_INDIR && src->u.h.kind != TK_SYM)
        return;
    dst = t->u.instr.dst;
    if (src->u.h.kind == TK_SYM && src->u.sym.u.sym->kind == SK_PARAM)
        return;
    reg = dst->u.reg.reg;
    if (reg->kind != SK_REG)
        return;
    wide = reg->base;
    if (wide->key < 1 || wide->key > 8 || (RegAttrib[wide->key] & 2) != 0 || wide->key == 6 || reg->offset != 0)
        return;
    if ((reg->size == 8 || reg->size == 0x10) && LdDstRegDefCount[reg->key] > 1) {
        while (wide->size != 0x20 || wide->offset != 0)
            wide = wide->equivNext;
        if (SizeextRegLiveNoConflict(t, dst, reg, wide)) {
            SizeextExtendTupleDst(t, dst, wide);
            if (t->u.h.opcode == 1)
                t->u.h.opcode = ((src->u.h.type & 0xfff) != 1) + 0xc2;     // movzx / movsx by the source size
        }
    }
}

// 10c651f0 regs: t ebx, dst esi, wide stack: make the instruction produce the wide register
void __fastcall SizeextExtendTupleDst(TUPLE* t, TUPLE* dst, SYM* wide)
{
    int bytes = wide->size / 8;
    TY ty = (t->u.h.type & 0xf000) | (TY)bytes;
    SYM* ns;

    t->u.h.type = ty;
    ns = SymMakeEquiv(dst->u.reg.sym, ty, bytes, 0);
    dst->u.h.type = ty;
    dst->u.reg.sym = ns;
    ns->def = t;
    dst->u.reg.reg = wide;
}

// 10c65240: can the wide register `reg` take over the def at dst of the single-def temp: every other part of it that
// the temp's single use reads must be the part being replaced, and any other partial writes must be covered
int __fastcall SizeextRegLiveNoConflict(TUPLE* t, TUPLE* dst, SYM* reg, SYM* orig)
{
    SYM* tmp;
    TUPLE* u;
    TUPLE* o;
    TUPLE* d;
    SYM* acc = 0;

    if (t->u.h.kind != 0xd || dst->u.reg.sym->kind != SK_TMP || dst->u.reg.sym->def == 0)
        return 0;
    tmp = dst->u.reg.sym;
    u = TupFindUseSym(t, tmp, 0);
    if (u->u.h.kind != 0xd)
        return 0;
    for (o = u->u.instr.src; o != 0; o = o->u.h.next) {
        SYM* r;
        if (o->u.h.kind == TK_REG && (r = o->u.reg.reg)->kind == SK_REG && reg->kind == SK_REG && r->base == reg->base) {
            if (r->offset < reg->offset)
                return 0;
            if (reg->size + reg->offset < r->size + r->offset)
                return 0;
        }
    }
    for (d = u->u.instr.dst; d != 0; d = d->u.h.next) {
        SYM* r;
        if (d->u.h.kind == TK_REG && (r = d->u.reg.reg)->kind == SK_REG && reg->kind == SK_REG && r->base == reg->base) {
            acc = acc == 0 ? r : UnionReg(r, acc);
        }
    }
    if (acc != 0) {
        SYM* cover = UnionReg(reg, acc);
        if (orig->offset < cover->offset || cover->size + cover->offset < orig->size + orig->offset) {
            for (d = u->u.instr.dst; d != 0; d = d->u.h.next) {
                if (d->u.h.kind == TK_REG && d->u.reg.reg->kind == SK_REG && reg->kind == SK_REG
                    && d->u.reg.reg->base == reg->base) {
                    if (SizeextRegLiveNoConflict(u, d, cover, orig) == 0)
                        return 0;
                }
            }
        }
    }
    return 1;
}
