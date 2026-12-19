// c2.dll fgweight.obj (F:\SP\vctools\compiler\utc\src\P2\fgweight.c): static estimation of flow-graph arc and block
// execution counts when there is no profile data. Loop entry blocks and back arcs are found, loop exit arcs are
// recorded per loop, and counts are spread over the arcs from a count of 100,000,000 at the entry (x10 on loop
// headers, 10% for the zero-trip test's exit). Functions in original address order; status in fgweight.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305 4306 4702 4189 4101)

#define WG_COUNT0 100000000     // 0x5f5e100 count at the function entry

// 10b322d0  regs: f eax
void __fastcall FgWeightFlowGraph(FUNC* f)
{
    ARC** arcs = (ARC**)getmem(5, FgNumberArcs(f) * 4);
    ARC* a;
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
        for (a = (ARC*)b->n.succs; a; a = (ARC*)a->e.next_succ)
            arcs[a->number] = a;
    FgWeightGraph(f, arcs, 0);
    freememInl(5);
}

// 10b32360
void __fastcall FgWeightGraph(FUNC* f, ARC** arcs, int zerotrip)
{
    BLOCK* b;
    ARC* a;

    LoopEntryBlock = (unsigned char*)getmem(5, FgBlockCount);
    if (zerotrip != 0)
        LoopZeroTrip = (unsigned char*)getmem(5, FgBlockCount);
    LoopBackArc = (LOOP**)getmem(5, FgArcCount * 4);
    LoopExit = (unsigned char*)getmem(5, FgArcCount);
    LoopExits = 0;
    WGIdentifyLoops(f, zerotrip);
    WGIdentifyBackArcs(f);
    WGWeightFG(f, zerotrip);
    if (PogoFlag == 1) {
        // profile counts are doubled on arcs whose source has a single successor and whose target is not a split
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
            for (a = (ARC*)b->n.succs; a; a = (ARC*)a->e.next_succ)
                if ((b->n.succs == 0 || b->n.succs->next_succ != 0) &&
                    (((BLOCK*)a->e.dst)->n.preds == 0 || ((BLOCK*)a->e.dst)->n.preds->next_pred != 0))
                    a->count = a->count * 2;
    }
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        unsigned __int64 sum = 0;
        for (a = (ARC*)b->n.preds; a; a = (ARC*)a->e.next_pred)
            sum += a->count;
        b->count = sum;
    }
    freememInl(5);
}

// 10b324c0  regs: f esi, zerotrip edi
// An arc whose source and destination are in different loops enters a loop (destination nested in the source, or
// unrelated loops) and/or leaves one. A leaving arc walks from the loop after `from` down to `to` (or from `from` to
// its outermost parent when the arc leaves every loop): that loop is `top`. Every block's visited bit is cleared
// and the arc is handed to WGIdentifyLoopExits.
void __fastcall WGIdentifyLoops(FUNC* f, int zerotrip)
{
    BLOCK* b;
    ARC* a;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        for (a = (ARC*)b->n.succs; a; a = (ARC*)a->e.next_succ) {
            LOOP* from = ((BLOCK*)a->e.src)->loop;
            LOOP* to = ((BLOCK*)a->e.dst)->loop;
            LOOP* l;
            BLOCK* g;
            int entry = 0;
            LOOP* top;

            if (from == to)
                continue;
            top = from;
            if (from != 0) {
                if (to != 0) {
                    for (l = to; l != 0; l = l->parent)
                        if (l == from) {
                            entry = 1;
                            break;
                        }
                    if (!entry) {
                        for (l = from; l != 0; l = l->parent)
                            if (l == to)
                                break;
                        if (l == 0)
                            entry = 1;
                    }
                }
            }
            if (from == 0 || entry) {
                LoopEntryBlock[((BLOCK*)a->e.dst)->number] = 1;
                if (zerotrip != 0 && (to->flags & 1) == 0)
                    WGIdentifyZeroTripTest(a, from);
                continue;
            }
            if (to != 0) {
                for (l = from->parent; l != 0; l = l->parent) {
                    top = l;
                    if (l->parent == to)
                        break;
                }
            } else {
                for (l = from; l != 0; l = l->parent) {
                    top = l;
                    if (l->parent == 0)
                        break;
                }
            }
            for (g = (BLOCK*)f->fg->g.first; g; g = (BLOCK*)g->n.next)
                g->n.flags &= ~1u;
            WGIdentifyLoopExits(a, from, top);
        }
    }
}

// 10b325d0  regs: f eax
// For each loop entry block, walk back through the block's predecessors for an arc from a block numbered at or
// after the header; that arc and every arc along a chain of single-successor / single-predecessor blocks is a back
// arc of the header's loop. A header with no back arc is not a loop entry.
void __fastcall WGIdentifyBackArcs(FUNC* f)
{
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        LOOP** backarc = LoopBackArc;
        int num = b->number;
        if (LoopEntryBlock[num] != 0) {
            BLOCK* cur = b;
            int found = 0;
            do {
                ARC* a;
                for (a = (ARC*)cur->n.preds; a; a = (ARC*)a->e.next_pred) {
                    if (((BLOCK*)a->e.src)->number >= b->number) {
                        ARC* p = a;
                        backarc[a->number] = b->loop;
                        found = 1;
                        while (((BLOCK*)p->e.dst)->n.succs != 0 &&
                               ((BLOCK*)p->e.dst)->n.succs->next_succ == 0 &&
                               ((BLOCK*)p->e.src)->n.preds != 0 &&
                               ((BLOCK*)p->e.src)->n.preds->next_pred == 0) {
                            backarc[p->number] = b->loop;
                            p = (ARC*)((BLOCK*)p->e.dst)->n.succs;
                            if (p == a)
                                break;
                        }
                    }
                }
                if (found)
                    break;
                cur = (BLOCK*)cur->n.prev;
            } while (cur != 0 && cur->loop == b->loop);
            if (found == 0)
                LoopEntryBlock[num] = 0;
        }
    }
}

// 10b326e0  regs: a eax, l ecx
// The arc out of a block that tests the loop count before entering the loop: skip single-predecessor blocks back to
// the test, take the arc that does not fall into the block after the test, and mark the test block when that arc
// stays in the loop, reaches a block at or after the loop tail, and is not itself a loop exit (10% count).
__declspec(noinline) void __fastcall WGIdentifyZeroTripTest(ARC* a, LOOP* l)
{
    GRNODE* n = a->e.src;
    GREDGE* e;
    GREDGE* e2;

    if (n->succs != 0 && n->succs->next_succ == 0) {
        GREDGE* p = n->preds;
        if (p == 0)
            return;
        if (p->next_pred != 0)
            return;
        n = p->src;
    }
    e = n->succs;
    if (e->next_succ != 0 && (e2 = e->next_succ)->next_succ == 0) {
        if (e2->dst != n->next)
            e = e2;
        if (l == ((BLOCK*)e->dst)->loop &&
            (l == 0 || ((BLOCK*)e->dst)->number >= l->tail->number) &&
            LoopExit[((ARC*)e)->number] == 0)
            LoopZeroTrip[((BLOCK*)n)->number] = 1;
    }
}

// 10b32760  regs: f esi, zerotrip stack
// Three passes over the blocks: each block whose predecessors are all known gets their count (a loop header x10,
// plus the counts of its loop's exits), and that count is split evenly over its arcs that have no count yet; a
// back arc's block chain to the loop header gets the same count. Whatever is still unknown after the third pass
// gets the entry count.
void __fastcall WGWeightFG(FUNC* f, int zerotrip)
{
    BLOCK* b;
    ARC* a;
    ARC* ea;
    __int64 total;
    int unknownIn;
    int pass;
    unsigned n;
    WGEXITS* ex;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        b->has_count = 0;
        for (a = (ARC*)b->n.succs; a; a = (ARC*)a->e.next_succ)
            a->count_valid = 0;
    }
    b = (BLOCK*)f->fg->g.first;
    b->has_count = 1;
    b->count = WG_COUNT0;
    ea = (ARC*)b->n.succs;
    ea->count = WG_COUNT0;
    ea->count_valid = 1;

    pass = 0;
    for (;;) {
        BLOCK* bb;

        if (pass >= 3) {
            if (!unknownIn)
                break;
            // give up: everything still unknown gets the entry count
            for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
                if (b->has_count == 0) {
                    b->has_count = 1;
                    b->count = WG_COUNT0;
                }
                for (a = (ARC*)b->n.succs; a; a = (ARC*)a->e.next_succ)
                    if (a->count_valid == 0) {
                        a->count_valid = 1;
                        a->count = WG_COUNT0;
                    }
            }
            break;
        }
        pass++;
        unknownIn = 0;
        for (bb = (BLOCK*)f->fg->g.first; bb; bb = (BLOCK*)bb->n.next) {
            total = 0;
            ex = 0;
            for (a = (ARC*)bb->n.preds; a; a = (ARC*)a->e.next_pred)
                if (a->count_valid)
                    total += a->count;
                else
                    unknownIn = 1;
            if (LoopEntryBlock[bb->number] != 0) {
                // loop header: x10, plus what leaves the loop through its exits
                for (ex = LoopExits; ex != 0; ex = ex->next)
                    if (ex->loop == bb->loop)
                        break;
                if (ex != 0 && (bb->loop->flags & 1) == 0) {
                    // spread what comes in over the exit arcs that have no count yet
                    WGEXITARC* x;
                    __int64 rest;
                    __int64 share;
                    unsigned nx;

                    rest = total;
                    nx = 0;
                    for (x = ex->list; x; x = x->next) {
                        if (x->last != 0) {
                            if (x->arc->count_valid)
                                rest -= x->arc->count;
                        } else {
                            if (x->arc->count_valid == 0)
                                nx++;
                        }
                    }
                    if (rest < 0)
                        rest = 0;
                    if (nx != 0) {
                        share = rest / nx;
                        for (x = ex->list; x; x = x->next) {
                            if (x->last == 0 && x->arc->count_valid == 0) {
                                if (nx == 1)
                                    share = rest;
                                x->arc->count = share;
                                x->arc->count_valid = 1;
                                rest -= share;
                                nx--;
                            }
                        }
                    }
                }
                if ((unsigned __int64)(total - 1) < 0x7fffffffffffffi64)
                    total = total * 10;
                if (ex != 0 && (bb->loop->flags & 1) == 0) {
                    WGEXITARC* x;
                    for (x = ex->list; x; x = x->next)
                        if (x->last != 0 && x->arc->count_valid)
                            total += x->arc->count;
                }
            } else if (unknownIn) {
                unknownIn = 1;
                continue;
            }
            // distribute what is left of the block's count over its out arcs
            n = 0;
            for (a = (ARC*)bb->n.succs; a; a = (ARC*)a->e.next_succ)
                if (a->count_valid)
                    total -= a->count;
                else
                    n++;
            bb->has_count = 1;
            if (n == 0)
                continue;
            if (total < 0)
                total = 0;
            if (zerotrip == 0 || LoopZeroTrip[bb->number] == 0) {
                __int64 share = total / n;
                for (a = (ARC*)bb->n.succs; a; a = (ARC*)a->e.next_succ) {
                    if (a->count_valid == 0) {
                        if (n == 1)
                            share = total;
                        a->count = share;
                        a->count_valid = 1;
                        if (LoopBackArc[a->number] != 0 && ((BLOCK*)a->e.dst)->n.succs != 0) {
                            // a back arc's block chain to the header gets the same count
                            ARC* p = a;
                            while ((p = (ARC*)((BLOCK*)p->e.dst)->n.succs, p->e.next_succ == 0) &&
                                   LoopBackArc[p->number] != 0) {
                                p->count = share;
                                p->count_valid = 1;
                                if (p == a)
                                    break;
                            }
                        }
                        total -= share;
                        n--;
                    }
                }
            } else {
                // zero-trip test: 10% of the count to the arc that skips the loop
                ARC* first = (ARC*)bb->n.succs;
                ARC* skip = first;
                ARC* body = (ARC*)first->e.next_succ;
                __int64 tenth;
                if (body->e.dst != bb->n.next) {
                    skip = body;
                    body = first;
                }
                tenth = total * 10 / 100;
                skip->count = tenth;
                skip->count_valid = 1;
                body->count = total - tenth;
                body->count_valid = 1;
            }
        }
        if (!unknownIn)
            break;
    }
}

// 10b32b90  regs: a eax, l ecx, top stack
// Marks the blocks reachable from the arc's target that leave it (bit 0 in flags), clears LoopExit on the arcs that
// do not, and records the arc as a loop exit of l and of each loop between l and top (x->last on the top one);
// follows the predecessors of a block with no leaving arc.
void __fastcall WGIdentifyLoopExits(ARC* a, LOOP* l, LOOP* top)
{
    GREDGE* head;
    GREDGE* e;
    GREDGE* p;

    a->e.dst->flags |= 1;
    e = a->e.src->succs;
    for (; e != 0; e = e->next_succ)
        if ((e->dst->flags & 1) == 0)
            break;
    if (e == 0) {
        for (head = a->e.src->succs; head != 0; head = head->next_succ)
            LoopExit[((ARC*)head)->number] = 0;
        for (p = a->e.src->preds; p != 0; p = p->next_pred)
            WGIdentifyLoopExits((ARC*)p, l, top);
        return;
    }
    for (;;) {
        WGEXITS* r;
        WGEXITARC* x;
        for (r = LoopExits; r != 0; r = r->next) {
            if (r->loop == l)
                break;
        }
        if (r == 0) {
            r = (WGEXITS*)getmem(5, sizeof(WGEXITS));
            r->next = LoopExits;
            r->loop = l;
            r->list = 0;
            LoopExits = r;
        }
        x = (WGEXITARC*)getmem(5, sizeof(WGEXITARC));
        x->next = r->list;
        x->arc = a;
        x->last = 0;
        r->list = x;
        if (l == top) {
            x->last = 1;
            LoopExit[a->number] = 1;
            return;
        }
        l = l->parent;
    }
}
