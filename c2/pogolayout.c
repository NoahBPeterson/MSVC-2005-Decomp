// c2.dll pogolayout.obj (F:\SP\vctools\compiler\utc\src\P2\pogolayout.c [I path]): profile-guided procedure layout
// (Pettis-Hansen). Every procedure is a component; call arcs between components carry call counts (i64) and are
// kept in a list per component sorted by weight, descending. PogoLayoutPlaceProcedures repeatedly takes the
// heaviest arc, merges its two components into one ordered chain (choosing the end of each chain by
// PogoLayoutAffinity), and finally numbers the procedures in layout order (SSR_FUNC +0x7e; 0 = cold).
// Functions in original address order; status in pogolayout.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4306 4702 4189 4101 4018)

#define AT(p, off, type) (*(type*)((char*)(p) + (off)))

#define SYM_LAYOUTNO(s)   AT(s, 0x7e, int)
#define SYM_CGNODE(s)     AT(s, 0x88, void*)
#define CG_FLAGS(cg)      AT(cg, 0xb3, unsigned)
#define CG_PROF(cg)       AT(cg, 0x5c, void*)
#define PROF_COUNT(p)     AT(p, 0x00, __int64)
#define PROF_NSLOTS(p)    AT(p, 0x18, unsigned)
#define PROF_CALLEES(p)   AT(p, 0x38, SYMBOL**)
#define PROF_COMP(p)      AT(p, 0x3c, struct POGOCOMP*)
#define PROF_STATE(p)     AT(p, 0x68, int)

// a component's sort key: its heaviest arc's weight (0 for none). Kept as the two halves of the weight so the
// comparisons use the original's 64-bit temporaries without a division helper.
#define KEYLO(c) ((c)->arcs == 0 ? 0 : __ALLLO(c->arcs->weight))
#define KEYHI(c) ((c)->arcs == 0 ? 0 : __ALLHI(c->arcs->weight))

#define __ALLLO(w)  ((int)(w))
#define __ALLHI(w)  (*((int*)&(w) + 1))

IL_CHK(POGOCOMP, sizeof(POGOCOMP) == 0x1c);

IL_CHK(COMPARC, sizeof(COMPARC) == 0x20);

// 10cab580
void __fastcall PogoLayoutAddArc(SYMBOL* a, SYMBOL* b, __int64 weight)
{
    POGOCOMP* ca;
    POGOCOMP* cb;
    void* cga;
    void* cgb;
    int state;

    if (weight == 0)
        return;
    if (a == b)
        return;
    cga = SYM_CGNODE(a);
    if ((CG_FLAGS(cga) & 0x20000) != 0)
        return;
    state = -1;
    if (PROF_STATE(CG_PROF(cga)) == state)
        return;
    cgb = SYM_CGNODE(b);
    if ((CG_FLAGS(cgb) & 0x20000) != 0)
        return;
    if (PROF_STATE(CG_PROF(cgb)) == state)
        return;
    ca = PogoLayoutGetComponent(cga);
    cb = PogoLayoutGetComponent(cgb);
    if (weight >= 0) {
        PogoLayoutAddComponentArc(ca, cb, weight);
        return;
    }
    weight = -weight;
    PogoLayoutSubComponentArc(ca, cb, weight);
}

// 10cab620
POGOCOMP* __fastcall PogoLayoutGetComponent(SYMBOL* s)
{
    POGOCOMP* c;

    if ((CG_FLAGS(s) & 0x20000) == 0 && PROF_STATE(CG_PROF(s)) != -1) {
        c = PROF_COMP(CG_PROF(s));
        if (c == 0) {
            c = (POGOCOMP*)getmem(4, 0x1c);
            c->sym = s;
            PROF_COMP(CG_PROF(s)) = c;
        }
    } else
        c = 0;
    return c;
}

// 10cab660
__declspec(noinline) void __fastcall PogoLayoutAddComponentArc(POGOCOMP* a, POGOCOMP* b, __int64 weight)
{
    COMPARC* arc = a->arcs;

    while (arc != 0) {
        if (arc->a == a) {
            if (arc->b == b)
                break;
            arc = arc->nextA;
        } else if (arc->a == b) {
            break;
        } else {
            arc = arc->nextB;
        }
    }
    if (arc != 0) {
        arc->weight += weight;
        PogoLayoutUnlinkArc(arc);
    } else {
        arc = PogoLayoutAllocArc(a, b, weight);
    }
    PogoLayoutInsertArcForComp(arc, 0);
    PogoLayoutInsertArcForComp(arc, 1);
}

// 10cab6d0
void __fastcall PogoLayoutSubComponentArc(POGOCOMP* a, POGOCOMP* b, __int64 weight)
{
    COMPARC* arc = a->arcs;

    if (arc == 0)
        return;
    for (;;) {
        if (arc->a == a) {
            if (arc->b == b)
                break;
            arc = arc->nextA;
        } else {
            if (arc->a == b)
                break;
            arc = arc->nextB;
        }
        if (arc == 0)
            return;
    }
    if (arc->weight >= weight)
        arc->weight -= weight;
    else
        arc->weight = 0;
    PogoLayoutUnlinkArc(arc);
    if (arc->weight == 0) {
        arc->a = (POGOCOMP*)PogoArcFree;        // an empty arc is recycled
        PogoArcFree = arc;
        return;
    }
    PogoLayoutInsertArcForComp(arc, 0);
    PogoLayoutInsertArcForComp(arc, 1);
}

// 10cab770
__declspec(noinline) void __fastcall PogoLayoutInsertArcForComp(COMPARC* arc, int which)
{
    POGOCOMP* comp;
    COMPARC* cur;
    COMPARC* prev;

    comp = which == 0 ? arc->a : arc->b;
    cur = comp->arcs;
    prev = 0;
    // keep the list sorted, heaviest first
    for (;;) {
        if (cur == 0)
            break;
        if (cur->weight <= arc->weight)
            break;
        prev = cur;
        cur = cur->a == comp ? cur->nextA : cur->nextB;
    }
    (&arc->nextA)[which] = cur;
    (&arc->prevA)[which] = prev;
    if (cur != 0) {
        if (cur->a == comp)
            cur->prevA = arc;
        else
            cur->prevB = arc;
    }
    if (prev != 0) {
        if (prev->a == comp)
            prev->nextA = arc;
        else
            prev->nextB = arc;
    } else
        comp->arcs = arc;
}

// 10cab7f0
void __fastcall PogoLayoutInline(SYMBOL* caller, SYMBOL* callee, POGODATASET* ds, __int64 count)
{
    void* cg = SYM_CGNODE(callee);
    unsigned i;

    PogoLayoutAddArc(caller, callee, -count);
    if (ds != 0) {
        // what the inlined body called now counts for the caller
        for (i = 0; ; i++) {
            void* prof = CG_PROF(cg);
            unsigned n = PROF_NSLOTS(prof);
            SYMBOL* target;
            __int64 c;

            if (i >= n)
                break;
            if ((int)i < 0 || i >= n)
                continue;
            target = PROF_CALLEES(prof)[i];
            if (target == 0)
                continue;
            if (i >= PROF_NSLOTS(CG_PROF(AT(ds, 4, SYMBOL*))))
                continue;
            c = AT(AT(ds, 0x1c, __int64*), i * 8, __int64);
            if (c == 0)
                continue;
            PogoLayoutAddArc(callee, target, -c);
            PogoLayoutAddArc(caller, target, c);
        }
        // virtual calls recorded in the data set
        {
            void* vc = AT(ds, 0x34, void*);

            if (vc != 0) {
                for (i = 0; i < AT(vc, 0x10, unsigned); i++) {
                    __int64 c = (*AT(vc, 0x14, __int64**))[i];
                    __int64 id = (*AT(vc, 0x18, __int64**))[i];
                    SYMBOL* v;

                    if (id == 0)
                        continue;
                    v = PogoGetVCallSymbol((unsigned)id - 1);
                    if (v == 0)
                        continue;
                    PogoLayoutAddArc(callee, v, -c);
                    PogoLayoutAddArc(caller, v, c);
                }
            }
        }
    }
}

// 10cab920
void __fastcall PogoLayoutPlaceProcedures(void)
{
    unsigned long n;
    POGOCOMP* head = PogoLayoutInsertComponents(&n);
    POGOCOMP* rest;
    int number;
    unsigned step;

    if (head == 0)
        return;
    step = 0;
    if (head->next != 0) {
        unsigned x = 0;
        for (;;) {
            COMPARC* arc;
            POGOCOMP* other;

            if (x / n != step)
                step = x / n;
            arc = head->arcs;
            x += 100;
            if (arc == 0 || arc->weight == 0)
                break;
            // take the head off the list, and the component at the other end of its heaviest arc
            rest = head->next;
            head->next = 0;
            rest->prev = 0;
            other = arc->b;
            if (head == other)
                other = arc->a;
            if (other->flags & 1)
                other = other->prev;
            if (other->prev == 0)
                rest = rest->next;
            else
                other->prev->next = other->next;
            if (other->next != 0)
                other->next->prev = other->prev;
            other->next = 0;
            other->prev = 0;
            head = PogoLayoutCombineComponents(&rest, other, head);
            if (rest == 0 || (head = PogoLayoutReinsert(head, rest))->next == 0)
                break;
        }
    }
    // number the procedures in layout order
    number = 0;
    if (head->next == 0) {
        if ((head->flags & 2) == 0) {
            SYM_LAYOUTNO(head->sym) = 1;
            return;
        }
    }
    for (; head != 0; head = head->next) {
        if (head->flags & 2) {
            POGOCOMP* m;
            for (m = head->first; m != 0; m = m->next) {
                number++;
                SYM_LAYOUTNO((SYMBOL*)m->sym) = number;
            }
        } else {
            SYMBOL* s = head->sym;
            void* prof = CG_PROF(s);
            if (PROF_COUNT(prof) == 0)
                SYM_LAYOUTNO(s) = 0;        // never executed
            else {
                number++;
                SYM_LAYOUTNO(s) = number;
            }
        }
    }
}

// 10caba50
POGOCOMP* __fastcall PogoLayoutInsertComponents(unsigned long* pCount)
{
    unsigned i;
    POGOCOMP* head;
    POGOCOMP* last;
    unsigned klo;
    int khi;

    if (PogoProcCount == 0)
        return 0;
    head = PogoLayoutGetComponent(PogoProcs[0]);
    if (head->arcs != 0) {
        klo = __ALLLO(head->arcs->weight);
        khi = __ALLHI(head->arcs->weight);
    } else {
        klo = 0;
        khi = 0;
    }
    *pCount = 1;
    last = head;
    for (i = 1; i < PogoProcCount; i++) {
        POGOCOMP* c = PogoLayoutGetComponent(PogoProcs[i]);
        unsigned lo = KEYLO(c);
        int hi = KEYHI(c);
        POGOCOMP* cur;
        int after;

        if ((lo | hi) != 0)
            (*pCount)++;
        if (hi < khi || (hi <= khi && lo <= klo)) {
            // c is not heavier than the last one: scan forward
            cur = last;
            for (;;) {
                after = 0;
                cur = cur->next;
                if (cur == 0)
                    break;
                if (hi < KEYHI(cur) || (hi <= KEYHI(cur) && lo >= KEYLO(cur))) {
                    after = 1;
                    break;
                }
                last = cur;
            }
        } else {
            // c is heavier: scan back
            cur = last;
            for (;;) {
                cur = cur->prev;
                if (cur == 0)
                    break;
                if (hi > KEYHI(cur) || (hi >= KEYHI(cur) && lo > KEYLO(cur)))
                    continue;
                break;
            }
            after = 0;
        }
        head = PogoLayoutInsertComponent(head, c, cur, after);
        last = c;
        klo = lo;
        khi = hi;
    }
    return head;
}

// 10cabc40
POGOCOMP* __fastcall PogoLayoutInsertComponent(POGOCOMP* head, POGOCOMP* c, POGOCOMP* ref, int after)
{
    if (after == 0) {
        // in front of ref
        if (ref != 0 && ref != head) {
            c->next = ref;
            c->prev = ref->prev;
            ref->prev = c;
            c->prev->next = c;
            return head;
        }
        c->next = head;
        head->prev = c;
        return c;
    }
    // behind ref
    if (ref->next == 0) {
        ref->next = c;
        c->prev = ref;
        return head;
    }
    c->prev = ref;
    c->next = ref->next;
    ref->next = c;
    c->next->prev = c;
    return head;
}

// 10cabca0
#pragma inline_depth(0)
POGOCOMP* __fastcall PogoLayoutReinsert(POGOCOMP* c, POGOCOMP* list)
{
    COMPARC* ac = c->arcs;
    unsigned klo;
    int khi;
    POGOCOMP* cur;

    if (ac != 0) {
        klo = __ALLLO(ac->weight);
        khi = __ALLHI(ac->weight);
    } else {
        klo = 0;
        khi = 0;
    }
    cur = list;
    for (;;) {
        COMPARC* bc = cur->arcs;
        unsigned lo;
        int hi;

        if (bc == 0) {
            lo = 0;
            hi = 0;
        } else {
            lo = __ALLLO(bc->weight);
            hi = __ALLHI(bc->weight);
        }
        if (khi > hi || (khi >= hi && klo >= lo))
            return PogoLayoutInsertComponent(list, c, cur, 0);
        if (cur->next == 0)
            return PogoLayoutInsertComponent(list, c, cur, 1);
        cur = cur->next;
    }
}
#pragma inline_depth()

// 10cabd10
POGOCOMP* __fastcall PogoLayoutCombineComponents(POGOCOMP** pRest, POGOCOMP* other, POGOCOMP* head)
{
    COMPARC* arc = head->arcs;
    POGOCOMP* comp = head;       // the component whose chain survives
    POGOCOMP* absorbed = other;
    POGOCOMP* result;
    COMPARC* a;
    COMPARC* nx;

    // the joining arc is dropped
    PogoLayoutUnlinkArc(arc);
    arc->a = (POGOCOMP*)PogoArcFree;
    PogoArcFree = arc;

    if ((head->flags & 2) == 0 && (other->flags & 2) == 0) {
        // two single procedures: a new composite holds both
        POGOCOMP* c = (POGOCOMP*)getmem(7, 0x1c);
        c->first = (POGOCOMP*)head->sym;
        c->last = other;
        c->flags |= 2;
        head->next = other;
        head->prev = c;
        other->prev = c;
        head->flags |= 1;
        other->flags |= 1;
        head->pos = 1;
        other->pos = 2;
        c->count = 2;
        for (a = head->arcs; a != 0; ) {
            if (a->a == head) {
                PogoLayoutAddComponentArc(c, a->b, a->weight);
                a = a->nextA;
            } else {
                PogoLayoutAddComponentArc(c, a->a, a->weight);
                a = a->nextB;
            }
        }
        result = c;
    } else {
        enum PPAFF aff;

        if ((head->flags & 2) == 0) {
            comp = other;
            absorbed = head;
        }
        aff = PogoLayoutAffinity(absorbed, comp);
        result = comp;
        if (absorbed->flags & 2) {
            // two composites: pick the order and orientation by affinity, then append absorbed's chain
            POGOCOMP* m;
            POGOCOMP* t;
            int cnt;

            switch (aff) {
            case PPAFF_1:
                t = comp; comp = absorbed; absorbed = t;
                break;
            case PPAFF_2: {
                POGOCOMP* r = comp;
                POGOCOMP* prevm = 0;
                int p = r->count;
                for (m = r->first; m != 0; ) {
                    POGOCOMP* nm = m->next;
                    m->pos = p;
                    m->next = prevm;
                    p--;
                    prevm = m;
                    m = nm;
                }
                t = r->first;
                r->first = r->last;
                r->last = t;
                break;
            }
            case PPAFF_3: {
                POGOCOMP* r = absorbed;
                POGOCOMP* prevm = 0;
                int p = r->count;
                for (m = r->first; m != 0; ) {
                    POGOCOMP* nm = m->next;
                    m->pos = p;
                    m->next = prevm;
                    p--;
                    prevm = m;
                    m = nm;
                }
                t = r->first;
                r->first = r->last;
                r->last = t;
                break;
            }
            case PPAFF_0:
                break;
            default:
                __assume(0);
            }
            comp->last->next = absorbed->first;
            comp->last = absorbed->last;
            cnt = comp->count;
            for (m = absorbed->first; m != 0; m = m->next) {
                cnt++;
                m->pos = cnt;
                m->prev = comp;
            }
            comp->count = cnt;
            result = comp;
        } else if (aff == PPAFF_0) {
            // append the single procedure at the end
            comp->last->next = absorbed;
            comp->count++;
            comp->last = absorbed;
            absorbed->flags |= 1;
            absorbed->pos = comp->count;
            absorbed->prev = comp;
        } else {
            // put it in front and renumber
            int p = 2;
            POGOCOMP* m = comp->first;
            absorbed->next = m;
            comp->count++;
            comp->first = absorbed;
            do {
                m->pos = p;
                m = m->next;
                p++;
            } while (m != 0);
            absorbed->flags |= 1;
            absorbed->prev = comp;
        }
    }

    // arcs of the two parts that now lie inside the composite are dropped
    for (a = comp->arcs; a != 0; a = nx) {
        POGOCOMP* e = a->b;
        if (e == comp) {
            nx = a->nextB;
            e = a->a;
        } else
            nx = a->nextA;
        if (e == comp || e == absorbed || ((e->flags & 1) && e->prev == comp)) {
            PogoLayoutUnlinkArc(a);
            a->a = (POGOCOMP*)PogoArcFree;
            PogoArcFree = a;
        }
    }
    for (a = absorbed->arcs; a != 0; a = nx) {
        POGOCOMP* e = a->b;
        if (e == absorbed) {
            nx = a->nextB;
            e = a->a;
        } else
            nx = a->nextA;
        if (e == comp || e == absorbed || ((e->flags & 1) && e->prev == comp)) {
            PogoLayoutUnlinkArc(a);
            a->a = (POGOCOMP*)PogoArcFree;
            PogoArcFree = a;
        }
    }
    // the rest of absorbed's arcs move to the result
    for (a = absorbed->arcs; a != 0; a = nx) {
        POGOCOMP* e = a->b;
        if (e == absorbed) {
            nx = a->nextB;
            e = a->a;
        } else
            nx = a->nextA;
        if (e->flags & 1)
            e = e->prev;
        if (absorbed->flags & 2) {
            PogoLayoutUnlinkArc(a);
            a->a = (POGOCOMP*)PogoArcFree;
            PogoArcFree = a;
        }
        PogoLayoutAddComponentArc(result, e, a->weight);
        *pRest = PogoLayoutResortComp(*pRest, result);
    }
    return result;
}

// 10cac000
POGOCOMP* __fastcall PogoLayoutResortComp(POGOCOMP* head, POGOCOMP* c)
{
    COMPARC* ac = c->arcs;
    unsigned klo;
    int khi;
    POGOCOMP* old = c->prev;
    POGOCOMP* it = old;

    if (ac == 0) {
        klo = 0;
        khi = 0;
    } else {
        klo = __ALLLO(ac->weight);
        khi = __ALLHI(ac->weight);
    }
    // find where c belongs: back from its predecessor while it is lighter than c
    for (; it != 0; it = it->prev) {
        COMPARC* bc = it->arcs;
        unsigned lo;
        int hi;

        if (bc == 0) {
            lo = 0;
            hi = 0;
        } else {
            lo = __ALLLO(bc->weight);
            hi = __ALLHI(bc->weight);
        }
        if (khi > hi || (khi >= hi && klo > lo))
            continue;
        break;
    }
    if (it != old) {
        old->next = c->next;
        if (c->next != 0)
            c->next->prev = c->prev;
        if (it == 0) {
            c->next = head;
            c->prev = 0;
            head->prev = c;
            return c;
        }
        c->next = it->next;
        if (it->next != 0)
            it->next->prev = c;
        c->prev = it;
        it->next = c;
    }
    return head;
}

// 10cac0a0
void __fastcall PogoLayoutUnlinkArc(COMPARC* arc)
{
    COMPARC* pa = arc->prevA;
    COMPARC* na = arc->nextA;
    POGOCOMP* cb = arc->b;
    POGOCOMP* ca = arc->a;
    COMPARC* pb;
    COMPARC* nb;

    arc->nextA = 0;
    arc->prevA = 0;
    // out of a's list
    if (pa != 0) {
        if (pa->a == ca || pa->a == cb)
            pa->nextA = na;
        else
            pa->nextB = na;
    } else
        ca->arcs = na;
    if (na != 0) {
        if (na->a == ca || na->a == cb)
            na->prevA = pa;
        else
            na->prevB = pa;
    }
    // out of b's list
    pb = arc->prevB;
    nb = arc->nextB;
    arc->nextB = 0;
    arc->prevB = 0;
    if (pb == 0)
        arc->b->arcs = nb;
    else {
        if (pb->a == arc->a || pb->a == arc->b)
            pb->nextA = nb;
        else
            pb->nextB = nb;
    }
    if (nb != 0) {
        if (nb->a == arc->a || nb->a == arc->b)
            nb->prevA = pb;
        else
            nb->prevB = pb;
    }
}

// 10cac140
enum PPAFF __fastcall PogoLayoutAffinity(POGOCOMP* a, POGOCOMP* b)
{
    int acc[8];
    POGOCOMP tmp;
    POGOCOMP* x = a;
    int best;

    memset(acc, 0, sizeof(acc));
    memset(&tmp, 0, 0x18);
    tmp.flags &= ~2;
    if ((a->flags & 2) == 0) {
        // a single procedure is treated as a one-element composite for the computation
        tmp.flags |= 2;
        a->pos = 1;
        x = &tmp;
        a->prev = &tmp;
        tmp.first = a;
        tmp.count = 1;
    }
    PogoLayoutComputeAffinity(b, x, (__int64*)acc, 0);
    PogoLayoutComputeAffinity(x, b, (__int64*)acc, 1);
    if (tmp.flags & 2)
        a->prev = 0;
    best = 0;
    if (*(__int64*)&acc[2] < *(__int64*)&acc[4])
        best = 1;
    if (*(__int64*)&acc[best * 2] < *(__int64*)&acc[4])
        best = 2;
    if (*(__int64*)&acc[best * 2] < *(__int64*)&acc[6])
        best = 3;
    return (enum PPAFF)best;
}

// 10cac230
void __fastcall PogoLayoutComputeAffinity(POGOCOMP* x, POGOCOMP* y, __int64* const acc, int which)
{
    POGOCOMP* m = x->first;

    do {
        COMPARC* a = m->arcs;

        while (a != 0) {
            POGOCOMP* e = a->a;
            COMPARC* nx;

            if (e == m) {
                nx = a->nextA;
                e = a->b;
            } else
                nx = a->nextB;
            if ((e->flags & 2) == 0 && e->prev == y) {
                int d;

                d = e->pos - 1 + m->pos;
                acc[2] += a->weight / d;
                d = ((x->count - e->pos) - m->pos) + 1 + y->count;
                acc[3] += a->weight / d;
                d = (m->pos - e->pos) + y->count;
                acc[which == 0] += a->weight / d;
                d = (x->count - m->pos) + e->pos;
                acc[which != 0] += a->weight / d;
            }
            a = nx;
        }
    } while ((m = m->next) != 0);
}

// 10cac360
COMPARC* __fastcall PogoLayoutAllocArc(POGOCOMP* a, POGOCOMP* b, __int64 weight)
{
    COMPARC* arc = PogoArcFree;

    if (PogoArcFree != 0) {
        PogoArcFree = arc->a;
        memset(arc, 0, sizeof(COMPARC));
    } else
        arc = (COMPARC*)getmem(0x13, 0x20);
    arc->a = a;
    arc->b = b;
    arc->weight = weight;
    return arc;
}
