// c2.dll ssa_seh.obj (F:\SP\vctools\compiler\utc\src\P2\ssa_seh.c): SSA and structured exception handling. A scalar
// that is assigned in a __try and used in the handler (or after it) is "written through": its stores may not be
// removed or kept in registers across the region. These functions find the try region that holds a definition,
// decide whether a use can see it asynchronously, and mark the regions (REGION +0x58, an SBV of SYM keys) and
// the EH write-through scalars. Functions in original address order; status in ssa_seh.md.
// Argument registers read from the original's entry (see the per-function comments):
//   SsaReachesThroughHandler(a eax, h esi, c ecx), SsaTryRegionLCA(def eax, handler ebx, tryRgn esi),
//   SsaOptimizeWriteThru(t ebx, handler ecx, tryRgn ebp, force stack), SsaBasedGnarlyEhDefTD(0 ebx, instr eax,
//   leaf stack), SsaDefReachesAsynchronously(def eax, use ecx, stack).
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4306 4702 4189 4101 4018)

#define ICE_FILE C2_SRCDIR L"ssa_seh.c"

#define AT(p, off, type) (*(type*)((char*)(p) + (off)))
#define ORD(t) (LEAF_SSAWORD(t) >> 2)

// il.h (REGION padding 0x28..0x60): the SBV of SYM keys written through in the region (SsaSehMarkWriteThru) [C]
#define RGN_WRITETHRU(r)   AT(r, 0x58, SBV*)
// il.h: REGION.kind values seen here: 2 root, 3 try, 4 except handler, 5 finally/handler, 8 catch-like child
// il.h (LEAFHDR): +0x0c SSA word (ordinal << 2 | tag, tag 2 = def); +0x10 pair (the def tuple / def-use link);
// TSYM +0x18 the SYM; lflags2 (+0x15) bit 3 = "written through"
#define LEAF_SSAWORD(t)    AT(t, 0x0c, unsigned)
#define LEAF_SYM(t)        AT(t, 0x18, SYM*)
#define LEAF_WT 8
// SYM.fl5 0x02 address taken, fl6 0x80 volatile-like, fl6 bit 0 "no write through needed", fl6 bit 2 set here

// a leaf that names a plain scalar: a register-class leaf (kind 2), or kind 1/2 of a SYM of kind 3 with no def
#define IS_SCALAR_LEAF(d) \
    ((d)->u.h.kind == 2 || \
     ((((1 << ((d)->u.h.kind & 0x1f)) & 6) != 0) && LEAF_SYM(d)->kind == 3 && LEAF_SYM(d)->def == 0))
// the SYM is a single-member equivalence class of kind 3..6 that is not (address taken and volatile)
#define IS_WT_SYM(s) \
    ((s)->base->equivNext == 0 && ((s)->kind == 3 || (s)->kind == 4 || (s)->kind == 5 || (s)->kind == 6) && \
     (((s)->fl5 & 2) == 0 || ((s)->fl6 & 0x80) == 0))

// 10be3060 regs: t eax
REGION* __fastcall SsaFindContainingSehTry(TUPLE* t)
{
    REGION* r;

    if (t->u.h.kind != 0x18) {
        r = t->u.instr.i.region;
        if (r == 0)
            return 0;
        if (r->kind > 3) {
            r = r->parent->parent;
            if (r == 0)
                return 0;
            do {
                if (r->kind == 3)
                    break;
                r = r->parent;
            } while (r != 0);
        }
        if (r == 0)
            return 0;
        switch (r->kind) {
        case 2:
            break;
        case 3:
            return r;
        default:
            ICE(0xcc);
            break;
        }
    }
    return 0;
}

// 10be30c0 regs: def ecx, list edx, visited/count stacked (ret 8)
#define IS_SCALAR_LEAF_NOMASK(d) \
    ((d)->u.h.kind == 2 || (((1 << (d)->u.h.kind) & 6) != 0 && LEAF_SYM(d)->kind == 3 && LEAF_SYM(d)->def == 0))
int __fastcall SsaSehCollectUseFromDef(TUPLE* def, SSAUSENODE** list, SBV* visited, int* count)
{
    unsigned ord = ORD(def);
    int result = 0;
    unsigned i;

    if (SbvTestBit(visited, ord) != 0)
        return 1;
    SbvSetBitGInl(ord, visited);
    for (i = 0; i < (unsigned)SsaUseVector[ord].count; i++) {
        TUPLE* use = SsaUseVector[ord].uses[i].instr;

        if (use->u.h.opcode == OPPHI) {
            result |= SsaSehCollectUseFromDef(use->u.instr.dst, list, visited, count);
        } else {
            SSAUSENODE* n;

            for (n = *list; n != 0; n = n->next) {
                if (n->t == use)
                    break;
            }
            if (n == 0) {
                (*count)++;
                n = (SSAUSENODE*)getmem(8, sizeof(SSAUSENODE));
                n->next = 0;
                n->t = use;
                if (*list != 0)
                    n->next = *list;
                *list = n;
            }
            // a copy of the value into another scalar leaf of the same SYM carries the write-through along
            use = use->u.instr.dst;
            if (use != 0 && ((1 << use->u.h.kind) & 0x66) != 0) {
                unsigned j;

                for (j = 0; j < (unsigned)SsaUseVector[ORD(use)].count; j++) {
                    TUPLE* u2 = SsaUseVector[ORD(use)].uses[j].instr;

                    if (u2->u.h.opcode == 0x28d || u2->u.h.opcode == 0x29e) {
                        TUPLE* d2 = u2->u.instr.dst;

                        if (IS_SCALAR_LEAF_NOMASK(d2) && LEAF_SYM(d2) == LEAF_SYM(def))
                            result |= SsaSehCollectUseFromDef(d2, list, visited, count);
                    }
                }
            }
        }
    }
    return result;
}

// 10be32c0 regs: r eax
int __fastcall SsaDefIsTryWithExcept(REGION* r, REGION** except)
{
    RGNLIST* c;

    for (c = r->children; c != 0; c = c->next) {
        if (c->rgn->kind == 4) {
            *except = c->rgn;
            return 1;
        }
    }
    return 0;
}

// 10be3300 regs: a eax, h esi, c ecx: does a use in region c of handler h see the definition in a?
int __fastcall SsaReachesThroughHandler(REGION* a, REGION* h, REGION* c)
{
    REGION* r;

    for (r = c; r != 0 && r->kind == 3; r = r->parent)
        ;
    if (r == h) {
        if (c == 0)
            return 0;
        if (h == 0)
            return 0;
        while (a != h) {
            if ((a = a->parent) == h)
                break;
            if (a == 0)
                return 1;
        }
        while (c != h) {
            if ((c = c->parent) == h)
                break;
            if (c == 0)
                return 0;
        }
        return 0;
    }
    return 1;
}

// 10be3350 regs: def eax, use ecx, stacked
#pragma inline_depth(0)
int __fastcall SsaDefReachesAsynchronously(TUPLE* def, TUPLE* use, TUPLE* x)
{
    REGION* useRgn;
    volatile int found = 0;
    REGION* volatile exc = 0;
    REGION* r;

    def = def->u.leaf.pair;
    useRgn = use->u.instr.i.region;
    r = SsaFindContainingSehTry(def);

    do {
        switch (r->kind) {
        case 3:
            {
                RGNLIST* c = r->children;
                REGION* foundRgn = (REGION*)(r->kind - 2);

                found = (int)foundRgn;
                for (; c != 0; c = c->next) {
                    foundRgn = c->rgn;
                    found = (int)foundRgn;
                    if (foundRgn->kind == 5)
                        break;
                }
                if (c != 0) {
                    REGION* u = useRgn;

                    while (u != 0) {
                        if (u == r || (u = u->parent) == r)
                            return SsaReachesThroughHandler(def->u.instr.i.region, foundRgn, useRgn);
                    }
                    if ((foundRgn->flags & 1) != 0)
                        return 1;
                } else {
                    RGNLIST* k;

                    if (SsaDefIsTryWithExcept(r, &exc) != 0) {
                        if (RgnIs1DominatedBy2(useRgn, r) == 0)
                            return 1;
                        if (SsaReachesThroughHandler(def->u.instr.i.region, exc, useRgn) != 0)
                            return 1;
                        return 0;
                    }
                    if (RgnIs1DominatedBy2(useRgn, r) == 0)
                        return 1;
                    if (r->children == 0)
                        return 0;
                    for (k = r->children; k != 0; k = k->next) {
                        if (k->rgn->kind == 8 && SsaReachesThroughHandler(def->u.instr.i.region, k->rgn, useRgn) != 0)
                            return 1;
                    }
                    return 0;
                }
            }
            break;
        case 2: case 4: case 5: case 6: case 8:
            break;
        default: __assume(0);
        }
        r = r->parent;
        if (r == 0)
            return found == 0;
    } while (1);
}
#pragma inline_depth()

// 10be3490 regs: def eax, handler ebx, tryRgn esi
int __fastcall SsaTryRegionLCA(TUPLE* def, REGION* handler, REGION* tryRgn)
{
    REGION* r = def->u.instr.i.region;
    REGION* p;
    TUPLE* blk;

    if (tryRgn == r)
        return 1;
    if (r->kind == 3) {
        // the TK_BLOCK that starts the region's last block
        for (blk = r->end->u.ins.prev; blk != 0 && blk->u.h.kind != 0x1a; blk = blk->u.ins.prev)
            ;
        if (blk->u.ins.x20.bb->loop == 0) {
            for (p = r->parent; p != 0; p = p->parent) {
                switch (p->kind) {
                case 3:
                    if (p == tryRgn)
                        return 1;
                    break;
                case 2: case 4: case 5: case 6: case 8:
                    return 0;
                default: __assume(0);
                }
            }
        }
    }
    return 0;
}

// 10be3510 regs: t ebx, handler ecx, leaf ebp (3rd argument), force stacked (ret 8)
static int (* const pSsaOptimizeWriteThruRef)(void) = (int (*)(void))SsaOptimizeWriteThru;
static int (* const pSsaTryRegionLCARef)(TUPLE*, REGION*, REGION*) = SsaTryRegionLCA;
int __fastcall SsaOptimizeWriteThru(TUPLE* t, REGION* handler, TUPLE* leaf, int force)
{
    TUPLE* defInstr = leaf->u.leaf.pair;
    REGION* r;
    REGION* target;
    TUPLE* blk;

    if (force == 0) {
        if (defInstr->u.instr.i.region != 0 &&
            SsaTryRegionLCA(t, handler, defInstr->u.instr.i.region) != 0)
            return 0;
        if (SsaDefReachesAsynchronously(leaf, t, (TUPLE*)handler) == 0)
            return 0;
    }
    leaf->u.leaf.lflags2 |= LEAF_WT;
    LEAF_SYM(leaf)->base->fl6 |= 4;
    r = SsaFindContainingSehTry(defInstr);
    if (r == 0)
        r = defInstr->u.instr.i.region;
    do {
        target = r;
        for (blk = target->end->u.ins.prev; blk != 0 && blk->u.h.kind != 0x1a; blk = blk->u.ins.prev)
            ;
        r = target->parent;
    } while (blk->u.ins.x20.bb->loop != 0 && r->kind != 2);
    SsaSehMarkWriteThru(LEAF_SYM(leaf)->key, target);
    return 1;
}

// 10be35c0 regs: key ecx, r edx
void __fastcall SsaSehMarkWriteThru(unsigned key, REGION* r)
{
    RGNLIST* c;

    if (RGN_WRITETHRU(r) == 0) {
        SBV* set = SbvCreateInl(0);

        RGN_WRITETHRU(r) = set;
    } else if (SbvTestBit(RGN_WRITETHRU(r), key) != 0)
        return;
    SbvSetBitGInl(key, RGN_WRITETHRU(r));
    for (c = r->children; c != 0; c = c->next)
        SsaSehMarkWriteThru(key, c->rgn);
}

// 10be3660 regs: a ebx (0 from SsaDeriveWriteThroughScalarsTD), instr eax, leaf stacked (ret 4)
void __fastcall SsaBasedGnarlyEhDefTD(TUPLE* a, TUPLE* instr, TUPLE* leaf)
{
    int count = 0;
    SSAUSENODE* uses = 0;
    SSAUSENODE* p;
    REGION* r;

    r = SsaFindContainingSehTry(instr);
    if (r == 0) {
        EHFLAGSNODE* f;

        for (f = EH_FlagsRoot; f != 0; f = f->next) {
            if (f->sym == LEAF_SYM(leaf))
                return;
        }
        if ((LEAF_SYM(leaf)->fl6 & 1) == 0)
            goto no_write_through;
    } else {
        SYM* s = LEAF_SYM(leaf);

        if ((leaf->u.h.type & 0xf000) == 0x5000 && ((~AT(CurFunc, 0x1e, unsigned char) & 1) == 0) ||
            (s->fl5 & 2) != 0 && (s->fl6 & 0x80) != 0) {
            SsaOptimizeWriteThru(0, r, leaf, 1);
        } else {
            SBV* visited = SbvCreateInl(7);
            int force;

            force = SsaSehCollectUseFromDef(leaf, &uses, visited, &count);
            SbvFreeHInl(visited);
            if (uses == 0)
                goto no_write_through;
            for (p = uses; p != 0; p = p->next) {
                if (SsaOptimizeWriteThru(p->t, r, leaf, force) != 0)
                    break;
            }
            if (p == 0)
                goto no_write_through;
        }
        // the write-through region is the innermost one that contains every use
        for (p = uses; p != 0; p = p->next) {
            for (;;) {
                REGION* u = p->t->u.instr.i.region;

                while (u != 0) {
                    if (u == r)
                        break;
                    u = u->parent;
                }
                if (u != 0)
                    break;
                if (r->kind == 2)
                    break;
                r = r->parent;
            }
        }
        SsaSehMarkWriteThru(LEAF_SYM(leaf)->key, r);
        return;
    }
no_write_through:
    leaf->u.leaf.lflags2 &= ~LEAF_WT;
}

// 10be37f0 regs: f eax
void __fastcall SsaDeriveWriteThroughScalarsTD(FUNC* f)
{
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t = b->end->u.ins.prev;

        while (t != b->first) {
            if ((t->u.h.iflags & 1) && t->u.h.opcode != OPPHI && t->u.h.opcode != 0x2d9 && t->u.h.kind != 0x18) {
                TUPLE* d;

                for (d = t->u.instr.dst; d != 0; d = d->u.h.next) {
                    if (IS_SCALAR_LEAF(d) && IS_WT_SYM(LEAF_SYM(d)) &&
                        (LEAF_SSAWORD(d) & 3) == 2 && t->u.h.opcode != 0x2d9) {
                        unsigned key;

                        SsaBasedGnarlyEhDefTD(0, t, d);
                        key = LEAF_SYM(d)->key;
                        SbvSetBitGInl(key, AT(b, 0x28, SBV*));
                        SbvClrBit(AT(b, 0x24, SBV*), key);
                    }
                }
                for (d = t->u.instr.src; d != 0; d = d->u.h.next) {
                    if (IS_SCALAR_LEAF(d) && IS_WT_SYM(LEAF_SYM(d)))
                        SbvSetBitInl(LEAF_SYM(d)->key, AT(b, 0x24, SBV*));
                }
            }
            t = t->u.ins.prev;
        }
    }
}

// 10be3a10 regs: f eax
void __fastcall SsaDeriveEHWriteThroughScalars(FUNC* f)
{
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next)
        b->n.flags &= ~2u;
    SsaDeriveWriteThroughScalarsTD(f);
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;

        for (t = b->first; t != b->end; t = t->u.h.next) {
            TUPLE* d;
            SBV* set;

            if (!(t->u.h.iflags & 1) || (d = t->u.instr.dst) == 0 || t->u.instr.i.region == 0)
                continue;
            set = RGN_WRITETHRU(t->u.instr.i.region);
            if (t->u.h.kind == 0x15) {
                // a symbol-set destination: drop the write-through scalars from the points-at set
                for (; d != 0; d = d->u.h.next) {
                    unsigned idx;
                    SBVNODE* p;
                    PASNODE* n;
                    PASNODE* outer;

                    if (d->u.h.kind != 0xc)
                        continue;
                    idx = d->u.set.value;
                    if (!SbvTestBit(BvExceptDst, idx))
                        continue;
                    if (NextPasIndex <= idx)
                        idx = PASMap[idx - NextPasIndex].pas;
                    n = PointsAtSets[idx];
                    outer = 0;
                    for (;;) {
                        while (n != 0) {
                            SYM* s = n->sym;
                            PASNODE* cont = n;

                            if (s->kind == 0xc) {
                                cont = s->pasList;
                                outer = n;
                                if (cont == 0) {
                                    n = n->next;
                                    continue;
                                }
                                s = cont->sym;
                            }
                            if (IS_WT_SYM(s) && (set == 0 || !SbvTestBit(set, s->key)))
                                ItfRemoveSymFromPasIndex(idx, s);
                            n = cont->next;
                        }
                        if (outer == 0)
                            break;
                        n = outer->next;
                        outer = 0;
                    }
                }
            } else if (d->u.h.kind == 2 && set != 0 && SbvTestBit(set, LEAF_SYM(d)->key)) {
                d->u.leaf.lflags2 |= LEAF_WT;
            }
        }
    }
}
