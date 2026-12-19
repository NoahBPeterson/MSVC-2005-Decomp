// c2.dll ssa_core.obj (F:\SP\vctools\compiler\utc\src\P2\ssa_core.c [I path]): the core of SSA construction. The
// dominator tree is derived from the dominator sets (SsaDeriveDomTree), dominance frontiers are built bottom-up
// (SsaConstructIDF), phi/rho sites are propagated along them (SsaInsertVirtualDominanceFrontier), and unused phis
// and rhos are pruned (SsaPrunePhis). Functions in original address order; status in ssa_core.md.
// FIRST DRAFT: written from the Ghidra C and the disassembly.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4306 4702 4189 4101 4018)

#define AT(p, off, type) (*(type*)((char*)(p) + (off)))

// il.h (next to BLOCK): the SSA fields in BLOCK's unmapped 0x64..0x158 and 0x18c ranges. [C]
#define BLK_DF(b)         AT(b, 0x130, SBV*)            // dominance frontier, bit = BLOCK.number (SBV kind 0x15)
#define BLK_NCHILD(b)     AT(b, 0x134, int)             // dominator-tree children not yet processed
#define BLK_IDOM(b)       AT(b, 0x138, BLOCK*)          // immediate dominator
#define BLK_PHI_CODE(b)   AT(b, 0x148, SBV*)            // phi sites by family (kind passed as 4)
#define BLK_PHI_ALIASED_HSH(b) AT(b, 0x14c, SBV*)       // kind 1
#define BLK_PHI_ALIASED(b)     AT(b, 0x150, SBV*)       // kind 2
#define BLK_PHI_MACHOPS(b)     AT(b, 0x154, SBV*)       // other kinds
#define BLK_PHIMARK(b)    AT(b, 0x188, unsigned)        // ((def block number | n << 14) << 2) | kind of the last queued request
// il.h (next to TUPHDR/INSTRHDR): OPPHI 0x2a2 and OPRHO 0x2a3 carry a "reached" mark in byte +0x1c.
#define TUP_PHIMARK(t)    AT(t, 0x1c, unsigned char)
#define TUP_SSAWORD(t)    AT(t, 0x0c, unsigned)
// SYM +0x54: cleared by SsaColor (SYM.f50 padding)
#define SYM_AT54(s)       AT(s, 0x54, int)

#define BLKOF(e) ((BLOCK*)(e)->dst)

// 10be24c0
void __fastcall SsaDeriveDomTree(BLOCK* b)
{
    GREDGE* e;
    int i;
    BLOCK** pdl;

    ssaBlockUniv[b->number] = b;
    BLK_IDOM(b) = 0;
    BLK_NCHILD(b) = 0;
    BLK_DF(b) = SbvCreateInl(0x15);
    b->n.flags |= 1;
    AT(b, 0x140, int) = 0;
    AT(b, 0x144, int) = 0;
    pdl = ssapdl;
    if (ssatos != 0) {
        // the nearest enclosing block on the walk's stack that dominates b is its immediate dominator
        for (i = ssatos - 1; i >= 0; i--) {
            BLOCK* d = pdl[i];
            unsigned n = d->number;
            if ((b->dom->bits[n >> 6] & BIT_masks[n & 63]) != 0) {
                SSABLKLIST* node;
                BLOCK* p;
                BLK_IDOM(b) = d;
                BLK_NCHILD(pdl[i])++;
                p = pdl[i];
                node = (SSABLKLIST*)getmem(0x15, 12);
                node->block = b;
                node->next = (SSABLKLIST*)ssaDomTreeChildren[p->number];
                ssaDomTreeChildren[p->number] = node;
                pdl = ssapdl;
                break;
            }
        }
    }
    for (e = b->n.succs; e; e = e->next_succ) {
        if ((BLKOF(e)->n.flags & 1) == 0) {
            pdl[ssatos] = b;
            ssatos++;
            SsaDeriveDomTree(BLKOF(e));
            pdl = ssapdl;
            ssatos--;
            ssaBlockUniv[b->number] = b;
        }
    }
}

// inlined continuation of SbvNextEx (v == 0): the original folds the v branch away and inlines this
__forceinline static unsigned SsaSbvNextExCont(SBVITER* it)
{
    unsigned bit;
    unsigned r;
    SBVNODE* n;
    if (it->bits == 0) {
        if (!it->node)
            return -1;
        n = it->node->next;
        it->node = n;
        if (!n)
            return -1;
        it->bits = n->bits;
    }
    {
        unsigned lo = (unsigned)it->bits, hi = (unsigned)(it->bits >> 32);
        unsigned long i;
        bit = 0;
        if (lo == 0) { bit = 32; lo = hi; }
        if (!_BitScanForward(&i, lo))
            return -1;
        bit += i;
    }
    r = it->node->base + bit;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}

// 10be2630
void __fastcall SsaConstructIDF(FUNC* f, int n)
{
    BLOCK** work = ssapdl;
    int i;

    for (i = 0; i < n; i++) {
        BLOCK* b = work[i];
        GREDGE* e;
        SSABLKLIST* c;
        BLOCK* parent;

        // local part: successors this block does not immediately dominate
        for (e = b->n.succs; e; e = e->next_succ) {
            if (BLK_IDOM(BLKOF(e)) != b && BLK_DF(b) != 0)
                SbvSetBitInl(BLKOF(e)->number, BLK_DF(b));
        }
        // up part: members of the children's frontiers that b does not immediately dominate
        for (c = (SSABLKLIST*)ssaDomTreeChildren[b->number]; c != 0 && c->block != 0; c = c->next) {
            SBVITER it;
            unsigned bit;
            for (bit = SbvNextEx(BLK_DF(c->block), &it); bit != (unsigned)-1; bit = SsaSbvNextExCont(&it)) {
                BLOCK* w = ssaBlockUniv[bit];
                if (BLK_IDOM(w) != b && BLK_DF(b) != 0)
                    SbvSetBitInl(w->number, BLK_DF(b));
            }
        }
        parent = BLK_IDOM(b);
        if (parent != 0 && (parent->n.flags & 1) != 0 && BLK_NCHILD(parent) != 0) {
            BLK_NCHILD(parent)--;
            if (BLK_NCHILD(BLK_IDOM(b)) == 0) {
                BLK_IDOM(b)->n.flags &= ~1u;
                work[n] = BLK_IDOM(b);
                n++;
            }
        }
    }
    // the original walks the block list once more with an empty body
    {
        BLOCK* b;
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
            ;
    }
}

// 10be28a0
void __fastcall SsaInsertVirtualDominanceFrontier(int kind, BLOCK* b, int n)
{
    SSABLKLIST* cur = 0;
    SSABLKLIST* nxt = 0;
    BLOCK* x = b;

    for (;;) {
        if (BLK_DF(x) != 0) {
            SBVITER it;
            unsigned bit;
            for (bit = SbvNextEx(BLK_DF(x), &it); bit != (unsigned)-1; bit = SsaSbvNextExCont(&it)) {
                BLOCK* y = ssaBlockUniv[bit];
                SBV* set;
                unsigned base = n & ~63u;
                SBVNODE* p;

                if (kind == 1)
                    set = BLK_PHI_ALIASED_HSH(y);
                else if (kind == 2)
                    set = BLK_PHI_ALIASED(y);
                else if (kind == 4)
                    set = BLK_PHI_CODE(y);
                else
                    set = BLK_PHI_MACHOPS(y);
                if (set == 0) {
                    set = SbvCreateInl(0x16);
                    if (kind == 1)
                        BLK_PHI_ALIASED_HSH(y) = set;
                    else if (kind == 2)
                        BLK_PHI_ALIASED(y) = set;
                    else if (kind == 4)
                        BLK_PHI_CODE(y) = set;
                    else
                        BLK_PHI_MACHOPS(y) = set;
                }
                // already a phi site for this variable on y?
                for (p = set->head; p; p = p->next) {
                    if (p->base >= base) {
                        if (p->base == base && (p->bits & BIT_masks[n & 63]) != 0)
                            goto next_bit;
                        break;
                    }
                }
                SbvSetBitInl(n, set);
                SsaOptPhiCnt++;
                if (BLK_PHIMARK(y) != (((unsigned)b->number | ((unsigned)n << 14)) * 4 | kind)) {
                    SSABLKLIST* node = (SSABLKLIST*)getmem(0x18, 12);
                    node->block = y;
                    node->next = nxt;
                    BLK_PHIMARK(y) = ((unsigned)b->number | ((unsigned)n << 14)) * 4 | kind;
                    nxt = node;
                }
            next_bit:;
            }
        }
        // next block: the rest of the current worklist, then the one built meanwhile
        if (cur == 0 || (cur = cur->next) == 0) {
            if (nxt != 0) {
                x = nxt->block;
                cur = nxt;
                nxt = 0;
            }
            if (cur == 0)
                return;
        } else
            x = cur->block;
    }
}

// 10be2b30
void __fastcall SsaColor(FUNC* f)
{
    SYMPOOL* pool;
    BLOCK* b;

    SsaFormIsValid = 0;
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        SYM* s;
        for (s = pool->slot; (void*)s < (void*)pool->bump; s++)
            if (s->kind != 0x10)
                SYM_AT54(s) = 0;
    }
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* end = b->end;
        TUPLE* t = b->first->u.h.next;
        TUPLE* nx;
        while (t != end) {
            nx = t->u.h.next;
            if ((t->u.h.iflags & 1) && (t->u.h.opcode == OPPHI || t->u.h.opcode == OPRHO)) {
                t->u.ins.prev->u.h.next = nx;       // unlink the phi/rho
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
            }
            t = nx;
        }
        b->n.flags &= ~2u;
    }
}

// 10be2be0
void __fastcall SsaSetContainingBlocks(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t = b->first->u.h.next;
        if (t != b->end) {
            do {
                if (t->u.h.iflags & 1)
                    t->u.ins.x24.bb = b;
                t = t->u.h.next;
            } while (t != b->end);
        }
    }
}

// 10be2c20
void __fastcall SsaClearContainingBlocks(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t = b->first->u.h.next;
        if (t != b->end) {
            do {
                if (t->u.h.iflags & 1)
                    t->u.ins.x24.bb = 0;
                t = t->u.h.next;
            } while (t != b->end);
        }
    }
}

// is op a phi or rho?
#define ISPHI(t) ((t)->u.h.opcode == OPPHI || (t)->u.h.opcode == OPRHO)

// 10be2c60
void __fastcall SsaPrunePhis(FUNC* f)
{
    TUPLE* t;
    SSATUPLIST* work = 0;
    SSATUPLIST* recycled = 0;
    BLOCK* b;
    int changed;
    volatile __int64 align_a = 0, align_b = 0;

    SsaClearPhiVisited(f);
    t = ((BLOCK*)f->fg->g.first)->first;
    if (t != 0) {
        // seed: phis and rhos reached from the operands of real instructions
        do {
            unsigned op = t->u.h.opcode;
            if ((t->u.h.iflags & 1) &&
                !(t->u.h.kind == 0x16 && op == 0x2ce) && op != 0x2c7 && op != 0x2c5 && op != 0x2c0 && op != 0x2c6 &&
                (op == 0x2d9 || op == 0x2d6 || op == 0x2f1 || op == 0x2e5 || t->u.h.kind != 0x15 ||
                 op == 0x2d3 || op == 0x2d1 || op == 0x2d5) &&
                op != 0x2a2 && op != 0x2a3) {
                TUPLE* s;
                unsigned w;
                for (s = t->u.instr.src; s; s = s->u.h.next) {
                    if ((1 << (s->u.h.kind & 0x1f)) & 0x66) {
                        if ((TUP_SSAWORD(s) & 3) == 0 && s->u.leaf.pair != 0 && (TUP_SSAWORD(s->u.leaf.pair) & 3) == 2) {
                            TUPLE* d = s->u.leaf.pair->u.leaf.pair;
                            if (d != 0 && ISPHI(d) && TUP_PHIMARK(d) == 0) {
                                SSATUPLIST* node;
                                TUP_PHIMARK(d) = 1;
                                node = (SSATUPLIST*)getmem(0x18, 8);    // MscListNew
                                node->next = work;
                                node->t = d;
                                work = node;
                            }
                        }
                    }
                }
                w = TUP_SSAWORD(t);
                if ((w & 3) == 0 && w != 0 && (TUP_SSAWORD((TUPLE*)w) & 3) == 2) {
                    TUPLE* d = ((TUPLE*)w)->u.leaf.pair;
                    if (TUP_PHIMARK(d) == 0) {
                        SSATUPLIST* node;
                        TUP_PHIMARK(d) = 1;
                        node = (SSATUPLIST*)getmem(0x18, 8);
                        node->next = work;
                        node->t = d;
                        work = node;
                    }
                }
            }
            align_a++;
            align_b++;
            t = t->u.h.next;
        } while (t != 0);

        // propagate: a reached phi reaches the phis and rhos behind its own operands
        while (work != 0) {
            SSATUPLIST* n = work;
            TUPLE* s;
            work = n->next;
            n->next = recycled;
            recycled = n;
            for (s = n->t->u.instr.src; s; s = s->u.h.next) {
                TUPLE* def = s->u.leaf.pair;
                if (def != 0 && (TUP_SSAWORD(def) & 3) == 2) {
                    TUPLE* d = def->u.leaf.pair;
                    if (ISPHI(d) && TUP_PHIMARK(d) == 0) {
                        SSATUPLIST* node;
                        TUP_PHIMARK(d) = 1;
                        if (recycled == 0)
                            node = (SSATUPLIST*)getmem(0x18, 8);
                        else {
                            node = recycled;
                            recycled = node->next;
                            node->next = 0;
                            node->t = 0;
                        }
                        node->t = d;
                        node->next = work;
                        work = node;
                    }
                }
            }
        }
    }

    // unreached phis (at the top of a block) and rhos (at the bottom) lose their uses ...
    changed = 0;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* e = b->end;
        TUPLE* p;
        for (t = b->first; t != e; ) {
            TUPLE* nx = t->u.h.next;
            if (t->u.h.opcode == OPPHI) {
                if (TUP_PHIMARK(t) == 0) {
                    SsaRemoveAllUses(t);
                    changed = 1;
                }
                t = nx;
            } else if (t->u.h.kind == 0x1b)
                t = nx;
            else
                break;
        }
        for (p = e->u.ins.prev; p != b->first; ) {
            TUPLE* pv = p->u.ins.prev;
            if (p->u.h.opcode == OPRHO && TUP_PHIMARK(p) == 0) {
                SsaRemoveAllUses(p);
                changed = 1;
            }
            p = pv;
        }
    }
    // ... and then are unlinked
    if (changed) {
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
            TUPLE* e = b->end;
            TUPLE* p;
            for (t = b->first; t != e; ) {
                TUPLE* nx = t->u.h.next;
                if (t->u.h.opcode == OPPHI) {
                    if (TUP_PHIMARK(t) == 0) {
                        t->u.ins.prev->u.h.next = nx;
                        t->u.h.next->u.ins.prev = t->u.ins.prev;
                        TupFree(t);
                    }
                    t = nx;
                } else if (t->u.h.kind == 0x1b)
                    t = nx;
                else
                    break;
            }
            for (p = e->u.ins.prev; p != b->first; ) {
                TUPLE* pv = p->u.ins.prev;
                if (p->u.h.opcode == OPRHO && TUP_PHIMARK(p) == 0) {
                    pv->u.h.next = p->u.h.next;
                    p->u.h.next->u.ins.prev = pv;
                    TupFree(p);
                }
                p = pv;
            }
        }
    }
    freememInl(0x18);
}

// 10be3010
void __fastcall SsaClearPhiVisited(FUNC* f)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t = b->first->u.h.next;
        if (t != b->end) {
            do {
                if (t->u.h.opcode == OPPHI || t->u.h.opcode == OPRHO)
                    TUP_PHIMARK(t) = 0;
                else if (t->u.h.kind != 0x1b)
                    break;
                t = t->u.h.next;
            } while (t != b->end);
        }
    }
}
