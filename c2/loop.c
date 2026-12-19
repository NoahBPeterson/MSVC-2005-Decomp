// c2.dll loop.obj (F:\SP\vctools\compiler\utc\src\...\loop.c): the "Lp" natural-loop finder. LpBuildLoopGraph
// finds every back edge (an edge whose source is dominated by its target), builds one LPLOOP per back edge with
// LpFindNaturalLoop (a backwards walk from the latch over predecessors, members kept in DFO order by
// LpAddBlockToBlockListInDFO, worklist in a recycled stack), and LpCanonicalizeLoops gives loops with several
// back edges a block per extra edge. First draft; status in loop.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"loop.c"

IL_CHK(BLOCKSTACK, sizeof(BLOCKSTACK) == 8);

// c2 inlines FbvTestBit at these call sites; the out-of-line helper is noinline in bitvect.c
__forceinline static int LpTestDom(unsigned n, FBV* v)
{
    return (v->bits[n >> 6] & BIT_masks[n & 63]) != 0;
}

// is block `inner` dominated by block `outer` (outer's number is a bit of inner's dominator set)
#define DOMINATES(outer, inner) (LpTestDom((unsigned)(outer)->number, (inner)->dom))

// 10b87f90: build FUNC.lploops: one natural loop per back edge
void __fastcall LpBuildLoopGraph(FUNC* f)
{
    BLOCK* b;
    GREDGE* e;
    FGRAPH* g = f->fg;

    for (b = (BLOCK*)g->g.first; b != 0; b = (BLOCK*)b->n.next)
        b->lploop = 0;
    f->lploops = 0;
    for (b = (BLOCK*)g->g.dfo_first; b != 0; b = (BLOCK*)b->n.u14.dfo_next) {
        if (b->number == -1)
            continue;
        for (e = b->n.preds; e != 0; e = e->next_pred) {
            BLOCK* p = (BLOCK*)e->src;
            if (p->number != -1 && DOMINATES(b, p))
                LpFindNaturalLoop(b, f, p);     // back edge p -> b
        }
    }
    BlockStackRecycleList = 0;
}

// 10b88040: a loop with several back edges gets a block for each extra back edge, so each loop has one latch;
// returns 1 if the graph changed
#define LP_PREV(t) ((t)->u.ins.prev)
#define LP_NEXT(t) ((t)->u.h.next)
static __forceinline void LpInsBefore(TUPLE* t, TUPLE* n)
{
    LP_PREV(n) = LP_PREV(t);
    LP_PREV(t) = n;
    LP_NEXT(n) = t;
    LP_NEXT(LP_PREV(n)) = n;
}
static __forceinline ARC* LpFgAddArc(FUNC* f, BLOCK* src, BLOCK* dst)
{
    GRAPH* g = &f->fg->g;
    ARC* a = (ARC*)g->edge_free;
    if (a == 0)
        a = (ARC*)getmem(g->heap, g->edge_size);
    else
        g->edge_free = a->e.next_succ;
    a->e.next_succ = src->n.succs;
    a->e.next_pred = dst->n.preds;
    a->e.src = &src->n;
    a->e.dst = &dst->n;
    src->n.succs = &a->e;
    dst->n.preds = &a->e;
    a->f10 = 0;
    a->count_valid = 0;
    a->count = 0;
    a->number = -1;
    return a;
}
int __fastcall LpCanonicalizeLoops(FUNC* f)
{
    BLOCK* h;
    int changed = 0;

    for (h = (BLOCK*)f->fg->g.dfo_first; h != 0; h = (BLOCK*)h->n.u14.dfo_next) {
        GREDGE *e, *enext;
        int nback = 0;
        BLOCK* cur = h;                         // the block created last (or h)
        BLOCK* last = 0;

        if (h->number == -1)
            continue;
        {
            TUPLE* t = h->first->u.h.next;
            while (t != 0 && t->u.h.kind != 0x1a && t->u.h.kind != 0x1b)
                t = t->u.h.next;
        }
        for (e = h->n.preds; e != 0; e = enext) {
            BLOCK* p;
            enext = e->next_pred;
            p = (BLOCK*)e->src;
            if (p->number != -1 && DOMINATES(h, p) && ++nback > 1) {
                TUPLE* m;
                BLOCK* nb;
                TUPLE* oldfirst = cur->first;
                GREDGE *e2, *ne;
                int all = 1;
                __int64 sum = 0;
                ARC* arc;

                changed = 1;
                m = TupAlloc(TK_BLOCK);
                m->u.h.opcode = 0x2f3;
                m->u.ins.line = oldfirst->u.ins.line;
                LpInsBefore(oldfirst, m);
                nb = (BLOCK*)GrInsertNode(&f->fg->g, &cur->n);
                nb->end = oldfirst;
                nb->first = m;
                nb->number = -1;
                nb->f17e = 0;
                nb->eh_depth = -1;
                m->u.ins.x20.bb = nb;
                if (nb->n.prev != 0)
                    ((BLOCK*)nb->n.prev)->end = m;
                for (e2 = h->n.preds; e2 != 0; e2 = e2->next_pred) {
                    BLOCK* q = (BLOCK*)e2->src;
                    if (q->number != -1 && !DOMINATES(h, q)) {      // an entry edge
                        ARC* a2 = (ARC*)e2;
                        if (a2->count_valid == 0)
                            all = 0;
                        sum += a2->count;
                    }
                }
                nb->has_count = h->has_count ? all : 0;
                nb->count = sum + ((ARC*)e)->count;
                FgRedirectTransfer(f, (ARC*)e, nb);
                FgChangeSink((ARC*)e, nb, f);
                arc = LpFgAddArc(f, nb, cur);
                cur = nb;
                last = nb;
            }
        }
        if (nback > 1) {
            for (e = h->n.preds; e != 0; e = enext) {
                BLOCK* p = (BLOCK*)e->src;
                enext = e->next_pred;
                if (p->number != -1 && !DOMINATES(h, p)) {
                    if (cur->n.prev != &p->n)
                        FgRedirectTransfer(f, (ARC*)e, last);
                    FgChangeSink((ARC*)e, cur, f);
                }
            }
        }
    }
    return changed;
}

// 10b88370 regs: header ecx, latch eax, f stack: the natural loop of the back edge latch -> header: all blocks
// that reach the latch without passing through the header
LPLOOP* __fastcall LpFindNaturalLoop(BLOCK* header, FUNC* f, BLOCK* latch)
{
    BLOCKSTACK* stack = 0;
    LPLOOP* lp = (LPLOOP*)getmem(3, 0x18);
    LPLOOP* outer = header->lploop;             // the loop that held the header until now
    LPBLK* nb = (LPBLK*)getmem(3, 0xc);
    LPLOOP** slot;
    LPLOOP* x;

    nb->block = header;
    lp->blocks = nb;
    lp->latch = latch;
    header->lploop = lp;
    for (x = latch->lploop; x != 0; x = x->outer) {
        if (x == lp)
            goto done;                          // the latch already belongs to this loop (it is the header)
    }
    LpAddBlockToBlockListInDFO(lp, latch);
#pragma inline_depth(0)
    LpPushOntoBlockStack(&stack, latch);
#pragma inline_depth()
    while (stack != 0) {
        BLOCKSTACK* top = stack;
        GREDGE* e;
        BLOCK* b = top->block;

        stack = top->next;
        top->next = BlockStackRecycleList;
        BlockStackRecycleList = top;
        for (e = b->n.preds; e != 0; e = e->next_pred) {
            BLOCK* p = (BLOCK*)e->src;
            if (p->number == -1)
                continue;
            for (x = p->lploop; x != 0; x = x->outer) {
                if (x == lp)
                    break;
            }
            if (x == 0) {
                LpAddBlockToBlockListInDFO(lp, p);
                LpPushOntoBlockStack(&stack, p);
            }
        }
    }
done:
    lp->outer = outer;
    slot = outer == 0 ? &f->lploops : &outer->child;
    if (*slot != 0) {
        LPLOOP* t = *slot;
        while (t != 0 && t->sibling != 0)
            t = t->sibling;
        if (t != 0) {
            t->sibling = lp;
            return lp;
        }
    }
    *slot = lp;
    return lp;
}

// 10b884e0 regs: top esi, b stack: push b on the worklist, reusing a recycled cell if there is one
void __fastcall LpPushOntoBlockStack(BLOCKSTACK** top, BLOCK* b)
{
    BLOCKSTACK* s = BlockStackRecycleList;
    if (s != 0) {
        memset(s, 0, sizeof(*s));
        BlockStackRecycleList = s->next;
        s->block = b;
        s->next = *top;
        *top = s;
        return;
    }
    s = (BLOCKSTACK*)getmem(7, 8);
    s->block = b;
    s->next = *top;
    *top = s;
}

// 10b88530 regs: lp esi, b edi: insert b into the loop's member list, ordered by DFO number (the header, first,
// has the smallest); sets b->lploop = lp
void __fastcall LpAddBlockToBlockListInDFO(LPLOOP* lp, BLOCK* b)
{
    LPBLK* n = (LPBLK*)getmem(3, 0xc);
    LPBLK* c = lp->blocks;
    LPBLK* nx = c->next;

    n->block = b;
    if (b->number < c->block->number) {         // before the first member
        n->next = c;
        lp->blocks->prev = n;
        n->prev = 0;
        lp->blocks = n;
        b->lploop = lp;
        return;
    }
    if (nx == 0) {
        c->next = n;
        n->next = 0;
        n->prev = c;
        b->lploop = lp;
        return;
    }
    do {
        if (b->number < nx->block->number) {
            n->next = nx;
            n->prev = c;
            c->next = n;
            nx->prev = n;
            b->lploop = lp;
            return;
        }
        c = nx;
        nx = nx->next;
    } while (nx != 0);
    c->next = n;
    n->prev = c;
    b->lploop = lp;
}
