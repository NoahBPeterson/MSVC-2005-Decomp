// c2.dll sched.obj (F:\SP\vctools\compiler\utc\src\P2\sched.c): the instruction scheduler's driver. Per basic block a
// dependence DAG is built (dag.obj), static priorities are computed from the machine's weights (schedmd.obj), and
// SchSchedGraph issues instructions cycle by cycle from a ready list, rewriting the tuple stream in issue order.
// Functions in original address order; status in sched.md.
// FIRST DRAFT: written from the Ghidra C and the disassembly.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305 4306 4702 4189 4101)

#define AT(p, off, type) (*(type*)((char*)(p) + (off)))

// il.h PART 4: DAGNODE fields sched.obj uses that the shared struct still has as padding / f20.
#define DN_STATIC(x)    AT(x, 0x2c, unsigned)   // static priority (SchComputeStaticPriority)
#define DN_PRIO(x)      AT(x, 0x30, unsigned)   // dynamic priority: the ready list is sorted by it, descending
#define DN_READY(x)     AT(x, 0x34, unsigned)   // earliest cycle the node can issue
#define DN_HEIGHT(x)    AT(x, 0x38, unsigned short)   // longest latency path to the exit
#define DN_NEXT(x)      ((DAGNODE*)(x)->n.post_next)  // ready list links are GRNODE.post_next / u14
#define DN_PREV(x)      ((DAGNODE*)(x)->n.u14.dfo_next)
// DAGNODE.flags bits: 1 critical path, 2 sched flag a, 4 flag b, 8 flag c (weights SchmdHWT[0,3,5,6]); 0x10 issued

// c2 loads SchmdHWT[] sign-extended into a 32-bit reg and tests that reg (movsx/test/jl), not the 16-bit half.
static __forceinline unsigned schshift(unsigned v, int s)
{
    return s >= 0 ? v << s : v >> -s;
}
#define SCHSHIFT(v, s) schshift((unsigned)(v), (int)(s))
#define TUP(t) ((TUPHDR*)(t))
#define INSTR(t) ((INSTRHDR*)(t))

#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

// 10c71dc0
NOINL
void __fastcall Schedule(FUNC* f, int unused)
{
    TUPLE* head;
    TUPLE* cur;
    TUPLE* tail;
    TUPLE* nextBlock;

    preSched = 0;
    dagGraph = DagCreateGraph(0, 0);
    SchmdInitialize(f);
    if (FWvmManagedNative == 0 || Wvm_flag != 0)
        SchmdAdjustProEpi(f);

    // the stream is rebuilt behind `head`, starting after the prologue end
    head = ((BLOCK*)f->fg->g.first)->first;
    while (TUP(head)->opcode != OPPROLOGEND)
        head = TUP(head)->next;
    cur = TUP(head)->next;
    SchScheduledTupleHead = head;
    while (TUP(cur)->opcode != OPEXIT) {
        SchBeginBlockTuple = cur;
        tail = SchBlockTail(cur);
        nextBlock = cur;
        if (tail != 0) {
            nextBlock = TUP(tail)->next;
            SchEndBlockTuple = tail;
            if (SchNeedSchedule(cur, tail) == 0) {
                // nothing to reorder: relink the run as is
                TUP(head)->next = cur;
                INSTR(cur)->prev = head;
                head = tail;
                SchScheduledTupleHead = tail;
            } else {
                DagInitializeGraph(dagGraph, 1);
                DagBuildGraph(dagGraph, cur, tail);
                SchComputeStaticPriority(dagGraph);
                SchSchedGraph(dagGraph);
                head = SchScheduledTupleHead;
            }
        }
        cur = nextBlock;
    }
    TUP(head)->next = cur;
    INSTR(cur)->prev = head;
    if (FWvmManagedNative == 0 || Wvm_flag != 0)
        SchmdRestoreProEpi(f);
    freememInl(7);
}
INL

// 10c71f00
void __fastcall SchComputeStaticPriority(DAGGRAPH* g)
{
    DAGNODE* entry = (DAGNODE*)dagGraph->g.first;
    DAGNODE* exit = (DAGNODE*)dagGraph->g.last;
    DAGNODE* n;
    DAGEDGE* e;
    DAGNODE* p;

    SchmdFindCBranchDep(entry, exit);
    SchmdBuildFPTrueDep(entry, exit);
    // heights: walk back from the exit; height = max over out edges of (target height + edge latency) + 1
    p = (DAGNODE*)exit->n.prev;
    DN_HEIGHT(exit) = 0;
    if (p != entry) {
        do {
            int best = 0;
            for (e = (DAGEDGE*)p->n.succs; e; e = (DAGEDGE*)e->e.next_succ) {
                int v = DN_HEIGHT((DAGNODE*)e->e.dst) + AT(e, 0x14, unsigned short);
                if (best < v)
                    best = v;
            }
            DN_HEIGHT(p) = (unsigned short)(best + 1);
            p = (DAGNODE*)p->n.prev;
        } while (p != entry);
    }
    entry->flags |= 1;
    for (n = entry; n != exit; n = (DAGNODE*)n->n.next) {
        unsigned sa, sb, sc, sd, se, sum;
        unsigned char fl;

        if (preSched == 0)
            for (e = (DAGEDGE*)n->n.succs; e; e = (DAGEDGE*)e->e.next_succ)
                SchmdDepIsBreakable(e);
        if (n != entry && n->npred == n->nctl)
            DagMakeBackwardControlDep(n);
        if (n->flags & 1) {
            // critical-path nodes mark the successors that are on the critical path
            for (e = (DAGEDGE*)n->n.succs; e; e = (DAGEDGE*)e->e.next_succ)
                if (DN_HEIGHT(n) == DN_HEIGHT((DAGNODE*)e->e.dst) + 1 + AT(e, 0x14, unsigned short))
                    ((DAGNODE*)e->e.dst)->flags |= 1;
        }
        fl = n->flags;
        sa = SCHSHIFT((fl >> 1) & 1, SchmdHWT[0]);
        sb = SCHSHIFT(DN_HEIGHT(n), SchmdHWT[1]);
        sc = SCHSHIFT(fl & 1, SchmdHWT[3]);
        sd = SCHSHIFT((fl >> 2) & 1, SchmdHWT[5]);
        se = SCHSHIFT((unsigned short)n->nsucc, SchmdHWT[2]);
        sum = sa + se + sd + sc + sb;
        DN_STATIC(n) = sum;
        if (n->tup != 0 && (n->tup->u.h.type & 0xf000) == 0x5000)
            DN_STATIC(n) = sum + SCHSHIFT((fl >> 3) & 1, SchmdHWT[6]);
        DN_PRIO(n) = DN_STATIC(n);
    }
}

// 10c720d0
void __fastcall SchSchedGraph(DAGGRAPH* g)
{
    int i;
    DAGEDGE* e;
    TUPLE* last;

    NumOfSchedInstrs = 0;
    NumOfRemovedInstrs = 0;
    dagEntry = (DAGNODE*)dagGraph->g.first;
    SCHED_dagExit = (DAGNODE*)dagGraph->g.last;
    dagPrev = 0;
    for (i = 0; i < SchmdNumOfUnits; i++)
        SchUnit[i].busy = 0;
    dagEntry->flags |= 0x10;
    readyTail = 0;
    readyHead = 0;
    lengthOfReadyList = 0;
    for (e = (DAGEDGE*)dagEntry->n.succs; e; e = (DAGEDGE*)e->e.next_succ) {
        DAGNODE* d = (DAGNODE*)e->e.dst;
        d->npred--;
        if (d->npred == d->nctl)
            SchAddToReadyList((DAGNODE*)e->e.dst);
    }
    SCHED_ccc = 0;
    if (readyHead == 0)
        return;
    while (readyHead != SCHED_dagExit) {
        int n = SchSelectInstrs(0);
        int k;

        last = SchScheduledTupleHead;
        if ((unsigned)(n - 2) < 2) {
            // two or three issued together: clear the pairing flag (iflags bit 2) on their tuples
            for (k = 0; k < n; k++)
                issueArray[k]->tup->u.h.iflags &= 0xfb;
        }
        if (n > 0) {
            TUPLE* prevT = SchScheduledTupleHead;
            NumOfSchedInstrs += n;
            for (k = 0; k < n; k++) {
                DAGNODE* d = issueArray[k];
                TUPLE* t = d->tup;
                unsigned op;

                TUP(prevT)->next = t;
                INSTR(t)->prev = prevT;
                if (INSTR(t)->line < INSTR(prevT)->line)
                    INSTR(t)->line = INSTR(prevT)->line;
                op = TUP(d->tup)->opcode;
                if (op != 0 && op < 0x273) {
                    unsigned unit = (unsigned short)d->func_unit;
                    int lat = (d->tup == 0) ? 0 : (op < 0x273 ? OpSchedInfo[op].latency : 0);
                    if (op == 0x46)
                        multiplier = 2;
                    if (SchUnit[unit].busy < 0)
                        SchUnit[unit].busy = 0;
                    SchUnit[unit].busy += lat;
                    if (preSched != 0)
                        fpsd += LfFPRegsPressure(d->tup);
                }
                prevT = t;
            }
            last = prevT;
        }
        SchScheduledTupleHead = last;
        SCHED_ccc++;
        for (i = 0; i < SchmdNumOfUnits; i++)
            SchUnit[i].busy--;
        multiplier--;
    }
}

// 10c722c0
int __fastcall SchSelectInstrs(unsigned int a)
{
    int cycle = SCHED_ccc;
    int issued;

    SchmdComputeDynamicPriority(a, cycle);
    SchResortReadyList();
    for (issued = 0; issued < SchmdIssueRate; issued++) {
        DAGNODE* n;
        int unit = 0;
        int busy = 0;
        DAGEDGE* e;

        if (readyHead == 0)
            break;
        n = readyHead;
        do {
            if (n == SCHED_dagExit)
                return issued;
            unit = ((short (__fastcall *)(DAGNODE*, DAGNODE**, int))SchmdGetFuncUnit)(n, issueArray, issued);
            if (unit >= 0 && (Speed == 0 || SchmdBadForFPSch(n, 0, 0, 0) == 0)) {
                int b = SchUnit[unit].busy;
                busy = (b <= 0 ? 0 : b);
                if (DN_READY(n) <= busy + cycle)
                    break;
            }
            n = DN_NEXT(n);
        } while (n);
        if (n == 0)
            return issued;
        // take n off the ready list and issue it
        lengthOfReadyList--;
        if (readyHead == n)
            readyHead = DN_NEXT(n);
        else
            DN_PREV(n)->n.post_next = n->n.post_next;
        if (readyTail == n)
            readyTail = DN_PREV(n);
        else
            DN_NEXT(n)->n.u14.dfo_next = n->n.u14.dfo_next;
        n->n.post_next = 0;
        n->n.u14.dfo_next = 0;
        issueArray[issued] = n;
        n->flags |= 0x10;
        n->func_unit = unit;
        if (n->npred != 0) {
            // break the dependences still holding n back where the machine description allows it
            DAGEDGE* nx = (DAGEDGE*)n->n.preds;
            for (;;) {
                e = nx;
                if (e == 0)
                    break;
                nx = (DAGEDGE*)e->e.next_pred;
                if ((((DAGNODE*)e->e.src)->flags & 0x10) == 0) {
                    SchmdBreakDep(e);
                    if (n->npred == 0)
                        break;
                }
            }
        }
        for (e = (DAGEDGE*)n->n.succs; e; e = (DAGEDGE*)e->e.next_succ) {
            DAGNODE* d = (DAGNODE*)e->e.dst;
            unsigned r = AT(e, 0x14, unsigned short) + busy + cycle;
            short np, nc;
            if (r > DN_READY(d))
                DN_READY(d) = r;
            np = d->npred;
            nc = d->nctl;
            if (e->f16 & 0x1f)
                d->nctl = nc - 1;
            d->npred = np - 1;
            if (np != nc && d->npred == d->nctl)
                SchAddToReadyList(d);
        }
        dagPrev = n;
    }
    return issued;
}

// 10c72490
void __fastcall SchAddToReadyList(DAGNODE* n)
{
    DAGNODE* p;

    lengthOfReadyList++;
    if (readyHead == 0) {
        readyTail = n;
        readyHead = n;
        n->n.post_next = 0;
        n->n.u14.dfo_next = 0;
        return;
    }
    for (p = readyHead; p != 0; p = DN_NEXT(p)) {
        if (DN_PRIO(p) < DN_PRIO(n) || (DN_PRIO(n) == DN_PRIO(p) && (unsigned short)n->lex < (unsigned short)p->lex)) {
            // insert before p (higher priority first; ties in creation order)
            n->n.post_next = (GRNODE*)p;
            n->n.u14.dfo_next = p->n.u14.dfo_next;
            if (p->n.u14.dfo_next != 0) {
                ((DAGNODE*)p->n.u14.dfo_next)->n.post_next = (GRNODE*)n;
                p->n.u14.dfo_next = (GRNODE*)n;
                return;
            }
            readyHead = n;
            p->n.u14.dfo_next = (GRNODE*)n;
            return;
        }
    }
    readyTail->n.post_next = (GRNODE*)n;
    n->n.u14.dfo_next = (GRNODE*)readyTail;
    readyTail = n;
    n->n.post_next = 0;
}

// 10c72520
void __fastcall SchRemoveFromReadyList(DAGNODE* n)
{
    lengthOfReadyList--;
    if (readyHead == n)
        readyHead = DN_NEXT(n);
    else
        DN_PREV(n)->n.post_next = (GRNODE*)DN_NEXT(n);
    if (readyTail == n)
        readyTail = DN_PREV(n);
    else
        DN_NEXT(n)->n.u14.dfo_next = (GRNODE*)DN_PREV(n);
    n->n.post_next = 0;
    n->n.u14.dfo_next = 0;
}

// 10c72570
void __fastcall SchResortReadyList(void)
{
    DAGNODE* p = readyHead;

    if (lengthOfReadyList > 1) {
        readyTail = 0;
        readyHead = 0;
        lengthOfReadyList = 0;
        while (p != 0) {
            DAGNODE* next = DN_NEXT(p);
            SchAddToReadyList(p);
            p = next;
        }
    }
}

// 10c725c0
TUPLE* __fastcall SchBlockTail(TUPLE* begin)
{
    TUPLE* prev = 0;
    TUPLE* t = SchBeginBlockTuple;
    TUPLE* cur;
    TUPLE* ret;
    int n;

    if (TUP(t)->opcode == OPEPILOGSTART) {
        prev = t;
        t = TUP(t)->next;
    }
    cur = t;
    n = 0;
    while (cur != 0 && n <= 0x50) {
        switch (TUP(cur)->kind) {
        case 0x12:
        case 0x14:
        case 0x1b:
            ret = cur;
            goto done;
        case 0x19:
            ret = prev;
            goto done;
        case 0x17:
            if (TUP(cur)->opcode == OPEPILOGSTART) {
                ret = prev;
                goto done;
            }
        default:
            n++;
            prev = cur;
            cur = TUP(cur)->next;
            break;
        }
    }
    if (preSched != 0 && prev != 0)
        return SchmdBlockTailForPreSched(t, 0);
    ret = prev;
done:
    return ret;
}

// 10c72650
int __fastcall SchNeedSchedule(TUPLE* begin, TUPLE* end)
{
    int n = 0;
    TUPLE* t = SchBeginBlockTuple;
    TUPLE* last = SchEndBlockTuple;
    TUPLE* p;

    if ((preSched == 0 || SchmdBlockNeedPreSchedule(t, last) != 0) && TUP(t)->opcode != OPEPILOGSTART) {
        for (p = t; p != last; p = TUP(p)->next) {
            if (TUP(p)->iflags & 1)
                n++;
            if (n >= 2)
                return 1;
        }
    }
    return 0;
}

// 10c726b0
NOINL
void __fastcall SchRemoveDag(DAGNODE* n)
{
    DAGEDGE* e;

    NumOfRemovedInstrs++;
    if (n->npred == n->nctl)
        SchRemoveFromReadyList(n);
    e = (DAGEDGE*)n->n.preds;
    if (e) {
        GRAPH* g = &DagGraph->g;
        int count = Dag_EdgeCount;
        do {
            GREDGE** pp;
            // 16-bit decrements through an unsigned 16-bit lvalue keep the 0xffff constant
            *(unsigned short*)&((DAGNODE*)e->e.src)->nsucc += 0xffff;
            *(unsigned short*)&((DAGNODE*)e->e.dst)->npred += 0xffff;
            if (e->f16 & 0x1f)
                *(unsigned short*)&((DAGNODE*)e->e.dst)->nctl += 0xffff;
            // unlink from the source's out list and from the destination's in list; recycle the edge
            pp = &e->e.src->succs;
            while (*pp != 0) {
                if (*pp == &e->e)
                    break;
                pp = &(*pp)->next_succ;
            }
            *pp = e->e.next_succ;
            pp = (GREDGE**)&e->e.dst->preds;
            while (*pp != 0) {
                if (*pp == &e->e)
                    break;
                pp = &(*pp)->next_pred;
            }
            *pp = e->e.next_pred;
            e->e.next_succ = g->edge_free;
            g->edge_free = &e->e;
            count--;
        } while ((e = (DAGEDGE*)e->e.next_pred) != 0);
        Dag_EdgeCount = count;
    }
    for (e = (DAGEDGE*)n->n.succs; e; e = (DAGEDGE*)e->e.next_succ) {
        DAGNODE* d = (DAGNODE*)e->e.dst;
        short np = d->npred;
        short nc = d->nctl;
        int same = (np == nc);
        if (e->f16 & 0x1f)
            d->nctl = nc - 1;
        d->npred = np - 1;
        if (!same && d->npred == d->nctl)
            SchAddToReadyList(d);
    }
}
INL
