// c2.dll gc.obj (F:\SP\vctools\compiler\utc\src\...\gc.c): the managed-pointer ("GC ref") dataflow for /clr code.
// Tuples (iflags 0x80) and symbols (SYM.fl6 0x40) carry a "holds a GC pointer" mark; GCPropogateGCRefs alternates a
// forward and a backward pass over the function's instructions, spreading the mark along single-def temp chains
// (SDSU: single def, single use) until nothing changes. GCAddIsInteriorPointer answers whether a pointer add
// produces an interior pointer. First draft; status in gc.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"gc.c"

// il.h: bits this module sets
#define TIF_GCREF   0x80        // TUPHDR.iflags: the value is a managed pointer
#define SFL6_GCREF  0x40        // SYM.fl6: the symbol holds a managed pointer
#define LF_ADDRCOMP 0x20        // LEAFHDR.lflags: address component of a memref

#define KIND(o)    ((o)->u.h.kind)
#define IFL(o)     ((o)->u.h.iflags)
#define OPSYM(o)   ((o)->u.reg.sym)
// a symbol operand whose SYM, or its equivalence root, is marked (the original tests (kind - 1) <= 1: TK_REG, TK_SYM)
#define SYMREF_GC(o) (OP_SYM(o) && (OPSYM(o)->fl6 & SFL6_GCREF))
// the shape the original gives the interior-pointer tests: a shift by the kind and "and 6" (== TK_SYMREF_MASK)
#define OP_SYM(o)  ((1u << KIND(o)) & TK_SYMREF_MASK)
#define OP_GC(o)   (OP_SYM(o) && (OPSYM(o)->fl6 & SFL6_GCREF))
// the same, with the equivalence-root test the instruction walkers also make
#define SYMROOT_GC(o) (((unsigned char)(KIND(o) - TK_REG) <= TK_SYM - TK_REG) \
                       && ((OPSYM(o)->fl6 & SFL6_GCREF) || (OPSYM(o)->base->fl6 & SFL6_GCREF)))
// TupFindUseSym (tuple.obj 10bf5f40): the last src operand of t (in the temp's live range) that uses s; the
// original inlines it at the two holders' call sites. Returns the holder's single-def use, or 0.
__forceinline TUPLE* __fastcall GcFindUseSym(TUPLE* t, SYM* s, TUPLE** use)
{
    TUPLE* p;
    TUPLE* q;

    if (t == 0)
        return 0;
    for (p = t->u.instr.src; p != 0; p = p->u.h.next) {
        if ((p->u.h.iflags & 1) != 0) {
            q = TupFindSrcSym(p, s);
            if (q != 0) {
                if (use != 0)
                    *use = q;
                return p;
            }
        } else if ((1u << KIND(p)) & 0x1ffe) {
            if ((1u << KIND(p)) & 0x6) {
                SYM* qs = OPSYM(p);
                if (qs == s
                    || (qs->base == s->base && qs->offset < s->offset + s->size
                        && s->offset < qs->offset + qs->size)) {
                    if (use != 0)
                        *use = p;
                    return 0;
                }
            }
        }
    }
    return 0;
}

// 10c73e30: forward and backward sweeps, alternating, until a sweep changes nothing
void __fastcall GCPropogateGCRefs(FUNC* f)
{
    int forward = 1;
    int changed;
    do {
        TUPLE* t;
        changed = 0;
        if (forward) {
            for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = t->u.h.next) {
                if ((IFL(t) & 1) && (GCPropogateInstrGCRefs(t) != 0 || changed))
                    changed = 1;
            }
        } else {
            for (t = ((BLOCK*)f->fg->g.last)->end; t != 0; t = t->u.ins.prev) {
                if ((IFL(t) & 1) && (GCPropogateInstrGCRefs(t) != 0 || changed))
                    changed = 1;
            }
        }
        forward = !forward;
    } while (changed);
}

// 10c73eb0 regs: t esi: propagate across one instruction (sources -> instruction -> destination, and back)
int __fastcall GCPropogateInstrGCRefs(TUPLE* t)
{
    int r = 0;
    TUPLE* o;
    int marked;
    int sawGc;
    TUPLE* s;

    if (KIND(t) != 0x12 && (IFL(t) & TIF_GCREF)) {
        r = GCSetGCPtrRefonSDSUChainDownwards(t);
    } else {
        sawGc = 0;
        s = t->u.instr.src;
        for (o = s; o != 0; o = o->u.h.next) {
            if (!(o->u.leaf.lflags & LF_ADDRCOMP)) {
                if (KIND(o) == TK_INDIR && (IFL(o) & TIF_GCREF))
                    sawGc = 1;
                if (SYMROOT_GC(o))
                    sawGc = 1;
            }
        }
        if (s != 0 && sawGc
            && (t->u.h.opcode == 0x28d || t->u.h.opcode == 0x28f || t->u.h.opcode == 0x290)) {
            if (!(IFL(t) & TIF_GCREF)) {
                r = 1;
                IFL(t) |= TIF_GCREF;
            }
            if (GCSetGCPtrRefonSDSUChainDownwards(t) || r)
                r = 1;
        }
    }
    marked = IFL(t) >> 7;
    for (o = t->u.instr.dst; o != 0; o = o->u.h.next) {
        if (KIND(o) == TK_INDIR && (IFL(o) & TIF_GCREF))
            marked = 1;
        if (SYMROOT_GC(o))
            marked = 1;
    }
    if (marked) {
        if (!(IFL(t) & TIF_GCREF)) {
            r = 1;
            IFL(t) |= TIF_GCREF;
        }
        r = GCSetGCPtrRefonSDSUChainUpwards(t) || r;
    }
    return r;
}

// 10c73fe0: mark the single-def temps feeding a marked instruction, recursively through their defining tuples
int __fastcall GCSetGCPtrRefonSDSUChainUpwards(TUPLE* t)
{
    TUPLE* o;
    int changed = 0;

#pragma warning(suppress: 4715)
    switch (t->u.h.opcode) {
    case 0x28a:
    case 0x28d: {
        TUPLE* src = t->u.instr.src;
        if (KIND(src) == TK_ICONST && src->u.icon.value == 0)
            IFL(src) |= TIF_GCREF;
        break;
    }
    case 0x28f:
    case 0x290:
    case 0x2b6:
        break;
    default:
        return 0;
    }
    o = t->u.instr.src;
    while (o != 0) {
        if (KIND(o) == TK_REG) {
            if (OPSYM(o)->kind == SK_TMP && OPSYM(o)->def != 0 && !(o->u.leaf.lflags & LF_ADDRCOMP)) {
                if (!(OPSYM(o)->fl6 & SFL6_GCREF)) {
                    OPSYM(o)->fl6 |= SFL6_GCREF;
                    changed = 1;
                }
                if (!(IFL(OPSYM(o)->def) & TIF_GCREF)) {
                    IFL(OPSYM(o)->def) |= TIF_GCREF;
                    changed = 1;
                }
                if (OP_SYM(OPSYM(o)->def->u.instr.dst)
                    && (GCSetGCPtrRefonSDSUChainUpwards(OPSYM(o)->def) || changed))
                    changed = 1;
            }
        }
        o = o->u.h.next;
    }
    return changed;
}

// 10c740e0: from a marked instruction's destination, mark the symbol and follow its single use downwards
int __fastcall GCSetGCPtrRefonSDSUChainDownwards(TUPLE* t)
{
    int kind;
    SYM* s;
    int n = 0;
    TUPLE* dst;

    if ((dst = t->u.instr.dst) == 0)
        return 0;
    kind = KIND(dst);
    if (kind == TK_REG && OPSYM(dst)->kind == SK_TMP && OPSYM(dst)->def != 0) {
        TUPLE* u;
        TUPLE* use;

        s = OPSYM(dst);
        if (dst->u.h.type == 0x9000)
            return 0;
        if (!(s->fl6 & SFL6_GCREF)) {
            s->fl6 |= SFL6_GCREF;
            n = 1;
        }
        if (!(IFL(t) & TIF_GCREF)) {
            IFL(t) |= TIF_GCREF;
            n = 1;
        }
        u = TupFindUseSym(t, s, &use);
        if (u->u.h.opcode != 0x28d && u->u.h.opcode != 0x28a && u->u.h.opcode != 0x28f && u->u.h.opcode != 0x290)
            return n;
        if (KIND(u->u.instr.src) == TK_INDIR || KIND(u->u.instr.src) == TK_EA)
            return n;
        if (!(IFL(u) & TIF_GCREF)) {
            IFL(u) |= TIF_GCREF;
            n = 1;
        }
        if (GCSetGCPtrRefonSDSUChainDownwards(u) || n)
            n = 1;
    } else if ((((1u << kind) & TK_SYMREF_MASK) && OPSYM(dst)->kind == SK_TMP && OPSYM(dst)->def == 0) ||
               kind == TK_SYM) {
        s = OPSYM(dst);
        if (!(s->fl6 & SFL6_GCREF)) {
            s->fl6 |= SFL6_GCREF;
            n = 1;
        }
    }
    return n;
}

// 10c741f0: is the pointer add (opcode 0x2a5) an interior pointer, i.e. does either operand carry a GC ref
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())
NOINL unsigned char __fastcall GCAddIsInteriorPointer(TUPLE* t)
{
    TUPLE* a;
    SYM* s;

    if (t->u.h.opcode != 0x2a5)
        return 0;
    a = t->u.instr.src;
    if (OP_GC(a) || OP_GC(a->u.h.next))
        return 1;
    if (OP_SYM(a)) {
        s = OPSYM(a);
        if (s->def != 0) {
            if ((IFL(s->def) & TIF_GCREF) || GCAddIsInteriorPointer(s->def))
                return 1;
        } else if (s->hsh != 0) {
            return GCHashEntryIsInteriorPointer((HASHENTRY*)s->hsh);
        }
    }
    if (OP_SYM(t->u.instr.src->u.h.next)) {
        s = OPSYM(t->u.instr.src->u.h.next);
        if (s->def != 0) {
            if ((IFL(s->def) & TIF_GCREF) || GCAddIsInteriorPointer(s->def))
                return 1;
        } else if (s->hsh != 0) {
            return GCHashEntryIsInteriorPointer((HASHENTRY*)s->hsh);
        }
    }
    return 0;
}
INL

// 10c742d0 regs: e ecx: the same question for a value-numbered add
unsigned char __fastcall GCHashEntryIsInteriorPointer(HASHENTRY* e)
{
    TUPLE* a;
    TUPLE* b;

    if (e->opcode != 0x2a5)
        return 0;
    a = e->operands;
    b = a->u.h.next;
    if (OP_GC(a) || OP_GC(b))
        return 1;
    if (OP_SYM(a) && OPSYM(a)->hsh != 0 && GCHashEntryIsInteriorPointer((HASHENTRY*)OPSYM(a)->hsh))
        return 1;
    if (OP_SYM(b) && OPSYM(b)->hsh != 0 && GCHashEntryIsInteriorPointer((HASHENTRY*)OPSYM(b)->hsh))
        return 1;
    return 0;
}

// 10c74360: initial marks from one tuple's operands (assign 0x28d, 1, 0x28f, 0x2f, 0xe, 0x2b6, 0x2be, 0x2cc)
void __fastcall GCSetPtrRefTuple(TUPLE* t)
{
    TUPLE* d;
    TUPLE* s;

    switch (t->u.h.opcode) {
    case 1:
    case 0x28d:
    case 0x28f:
        s = t->u.instr.src;
        if (SYMREF_GC(s))
            IFL(t) |= TIF_GCREF;
        if (IFL(s) & TIF_GCREF)
            IFL(t) |= TIF_GCREF;
        /* fall through */
    case 0xe:
    case 0x2be:
    case 0x2cc:
        d = t->u.instr.dst;
        if (OP_SYM(d)) {
            if (IFL(t) & TIF_GCREF)
                OPSYM(d)->fl6 |= SFL6_GCREF;
            d = t->u.instr.dst;
            if (OPSYM(d)->fl6 & SFL6_GCREF) {
                IFL(t) |= TIF_GCREF;
                return;
            }
        }
        return;
    case 0x2f:
    case 0x2b6:
        s = t->u.instr.src;
        if (!SYMREF_GC(s))
            return;
        IFL(t) |= TIF_GCREF;
        return;
    default:
        return;
    }
}
