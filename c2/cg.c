// c2.dll cg.obj (F:\SP\vctools\compiler\utc\src\P2\cg.c): the call graph (CgNode/edge lists built from the callee
// records c1 wrote), recursion detection, bottom-up function ordering, unreferenced-function removal and the
// double-align (frame alignment) decision propagated over the graph. Functions in original address order; status per
// function in cg.md. First draft: written from the disassembly and Ghidra C, compiled, not tuned.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700)
#define ICE_FILE C2_SRCDIR L"cg.c"     // ICE(line): the original cg.c's line numbers
#pragma inline_depth(0)   // c2's cg.obj keeps its helpers out of line

// il.h: per-node lists hanging off CGNODE (15.00 tagCALLGRAPHCALLEE / CALLGRAPHCALLER / CALLGRAPHCALLSITE).
// getmem(4, 0xd) / free list 0x10d0ef20
#pragma pack(push, 1)

#pragma pack(pop)
// il.h: CGWEDGE (the weighted graph CgDoubleAlignInit builds, getmem(0x11, 0x19)); one per callee arc
#pragma pack(push, 1)

#pragma pack(pop)
// il.h: CGNODE.virtCallees (0x4c) and the SSR_FUNC fields cg.obj touches
#define CGN_VIRTCALLEES(n)  (*(CGCALLEE**)((char*)(n) + 0x4c))
#define CGN_FLAGS70(n)      (*(u8*)((char*)(n) + 0x70))
#define CGN_PRAGSTAT(n)     (*(u32*)((char*)(n) + 0xb0))      // PGO flags: 1 recursive arc, 0x100 not inlinable
#define CGNF_PLACED 0x10
#define CGNF_TRANSIENT 0x20
#define SSRN_CG(s)          (((SSR_FUNC*)(s))->cg)
#define SSRN_CALLCNT(s)     (*(int*)((char*)(s) + 0x90))      // SSR_FUNC: number of callers recorded (saturating)
#define SSRN_REFCNT16(s)    (*(u16*)((char*)(s) + 0x58))      // SSR (data/function): reference count
#define SSRN_CLONEOF(s)     (*(SSR**)((char*)(s) + 0xac))     // SSR_FUNC: function this one was cloned from

/* ---- data cg.obj owns ---- */
static CGCALLSITE* CgFreeSites;         // 0x10d0ef18
static CGCALLER* CgFreeCallers;         // 0x10d0ef1c
static CGCALLEE* CgFreeCallees;         // 0x10d0ef20
static CGNODE* CgFreeNodes;             // 0x10d0ef24
static int CgEdgeCount;                 // 0x10d0ef08
static int CgNodeCount;                 // 0x10d0ef0c
static CGINFO** CgInfo;                 // 0x10d0ef10 by CGNODE.index
static CGNODE** CgNodeByIndex;          // 0x10d0ef14 by CGNODE.index (enumeration order)
static int CgAlignThreshold;            // 0x10d0ef04 (5)
static int CgGraphValid;                // 0x10d0ddd0

// 0x10b05240
__declspec(noinline) CGNODE* __fastcall CgFindNode(SSR* s)
{
    CGNODE* n;
    for (n = CGnodes; n != 0 && (SSR*)n->entry != s; n = n->next)
        ;
    return n;
}

// 0x10b05260 regs: s edi
CGNODE* __fastcall CgAddNode(SSR* s)
{
    CGNODE* n = CgFreeNodes;
    if (n != 0) {
        CgFreeNodes = n->next;
        memset(n, 0, 0xb7);
    }
    else
        n = (CGNODE*)getmem(4, 0xb7);
    n->entry = (SSR_FUNC*)s;
    ((SSR_FUNC*)s)->cg = n;
    n->next = CGnodes;
    CGnodes = n;
    return n;
}

// 0x10b052b0 regs: n esi
void __fastcall CgRemoveNode(CGNODE* n)
{
    CGNODE* p;
    if (CgNodeByIndex != 0)
        CgNodeByIndex[n->index] = 0;
    n->index = -1;
    CgRemoveCallees(n);
    if (n->orderPrev != 0) {
        *(void**)n->orderPrev = n->orderNext;
        if (n->orderNext != 0)
            ((CGNODE*)n->orderNext)->orderPrev = n->orderPrev;
    }
    n->orderNext = 0;
    n->orderPrev = 0;
    if (n == CGnodes) {
        CGnodes = n->next;
        goto done;
    }
    for (p = CGnodes; p->next != n; p = p->next)
        ;
    p->next = n->next;
done:
    n->next = 0;
    n->next = CgFreeNodes;
    CgFreeNodes = n;
}

// 0x10b05340 regs: n ebx, callee/count stack
void __fastcall CgAddCallee(CGNODE* n, SSR* callee, unsigned count)
{
    CGNODE* cn = ((SSR_FUNC*)callee)->cg;
    CGCALLEE* c;
    CGCALLSITE* site;
    int cnt;
    if (cn == 0)
        return;
    for (c = (CGCALLEE*)n->callees; c != 0; c = c->next)
        if (c->node == cn)
            break;
    if (c == 0) {
        c = CgFreeCallees;
        if (c == 0)
            c = (CGCALLEE*)getmem(4, 0xd);
        else {
            CgFreeCallees = c->next;
            c->next = 0;
            c->node = 0; c->sites = 0; c->flags = 0;
        }
        c->node = cn;
        c->next = (CGCALLEE*)n->callees;
        n->callees = c;
    }
    CgAddCaller((SSR*)n->entry, cn);
    site = CgFreeSites;
    if (site == 0)
        site = (CGCALLSITE*)getmem(4, 0xe);
    else {
        CgFreeSites = site->next;
        site->next = 0;
        site->f4 = 0; site->f8 = 0; site->count = 0;
    }
    site->next = c->sites;
    c->sites = site;
    site->count = (u16)count;
    cnt = SSRN_CALLCNT(callee) + 1;
    if (cnt != 0)
        SSRN_CALLCNT(callee) = cnt;
}

// 0x10b05410 regs: callee eax, n edi
void __fastcall CgAddCaller(SSR* callee, CGNODE* n)
{
    CGNODE* cn = ((SSR_FUNC*)callee)->cg;
    CGCALLER* c;
    if (cn == 0)
        return;
    for (c = (CGCALLER*)n->callers; c != 0; c = c->next)
        if (c->node == cn)
            return;
    c = CgFreeCallers;
    if (c != 0) {
        CgFreeCallers = c->next;
        memset(c, 0, 8);
    } else {
        c = (CGCALLER*)getmem(4, 8);
    }
    c->node = cn;
    c->next = (CGCALLER*)n->callers;
    n->callers = c;
}

// 0x10b05470 regs: callee eax, n ebx
void __fastcall CgAddVirtualCallee(CGNODE* n, SSR* callee)
{
    CGNODE* cn = ((SSR_FUNC*)callee)->cg;
    CGCALLEE* c;
    CGCALLSITE* site;
    if (cn == 0)
        return;
    for (c = CGN_VIRTCALLEES(n); c != 0; c = c->next)
        if (c->node == cn)
            return;
    c = CgFreeCallees;
    if (c != 0) {
        CGCALLEE** ppc = &CgFreeCallees;
        *ppc = c->next;
        memset(c, 0, 0xd);
        goto gotCallee;
    }
    c = (CGCALLEE*)getmem(4, 0xd);
gotCallee:
    c->node = cn;
    c->next = CGN_VIRTCALLEES(n);
    CGN_VIRTCALLEES(n) = c;
    _ReadWriteBarrier();
    site = CgFreeSites;
    if (site != 0) {
        CgFreeSites = site->next;
        memset(site, 0, 0xe);
        c->sites = site;
        return;
    }
    c->sites = (CGCALLSITE*)getmem(4, 0xe);
}

// 0x10b05510 regs: n stack
void __fastcall CgRemoveCallees(CGNODE* n)
{
    CGCALLEE* c = (CGCALLEE*)n->callees;
    while (c != 0) {
        CGCALLEE* cur = c;
        CGNODE* cn = cur->node;
        CGCALLER* prev = (CGCALLER*)&cn->callers;
        CGCALLER* p;
        CGCALLSITE* s;
        CGCALLSITE* t;
        c = cur->next;
        for (p = (CGCALLER*)cn->callers; p != 0; p = p->next) {
            if (p->node->entry == n->entry) {
                prev->next = p->next;       // unlink (prev may be &cn->callers: its next field is at +0)
                CgRemoveCaller(p->node, (SSR*)cn->entry);
                p->next = CgFreeCallers;
                CgFreeCallers = p;
                break;
            }
            prev = p;
        }
        // splice the whole site list onto the free list
        s = cur->sites;
        _ReadWriteBarrier();
        t = CgFreeSites;
        do {
            CgFreeSites = s;
            s = s->next;
            CgFreeSites->next = t;
            t = CgFreeSites;
        } while (s != 0);
        cur->sites = 0;
        cur->next = CgFreeCallees;
        CgFreeCallees = cur;
    }
    n->callees = 0;
}

// 0x10b055c0
void __fastcall CgRemoveCallee(CGNODE* n, SSR* callee)
{
    CGCALLEE* prev = (CGCALLEE*)&n->callees;
    CGCALLEE* c = (CGCALLEE*)n->callees;
    CGNODE* cn;
    SSR* nentry;
    CGCALLER* cprev;
    CGCALLER* p;
    CGCALLSITE* s;
    CGCALLSITE* t;
    CGCALLSITE* next;
    if (c == 0)
        return;
    while (c != 0) {
        if ((SSR*)c->node->entry == callee)
            break;
        prev = c;
        c = c->next;
    }
    if (c == 0)
        return;
    prev->next = c->next;
    nentry = n->entry;
    cn = c->node;
    cprev = (CGCALLER*)&cn->callers;
    for (p = (CGCALLER*)cn->callers; p != 0; p = p->next) {
        if (p->node->entry == nentry) {
            cprev->next = p->next;
            CgRemoveCaller(p->node, (SSR*)cn->entry);
            p->next = CgFreeCallers;
            CgFreeCallers = p;
            break;
        }
        cprev = p;
    }
    s = c->sites;
    t = CgFreeSites;
    do {
        next = s->next;
        s->next = t;
        t = s;
        CgFreeSites = s;
        s = next;
    } while (s != 0);
    c->sites = 0;
    c->next = CgFreeCallees;
    CgFreeCallees = c;
}

// 0x10b05660
void __fastcall CgRemoveCaller(CGNODE* n, SSR* caller)
{
    CGCALLER* prev = (CGCALLER*)&n->callers;
    CGCALLER* c;
    for (c = (CGCALLER*)n->callers; c != 0; c = c->next) {
        if ((SSR*)c->node->entry == caller)
            break;
        prev = c;
    }
    if (c == 0)
        return;
    prev->next = c->next;
    CgRemoveCaller(c->node, (SSR*)n->entry);
    c->next = CgFreeCallers;
    CgFreeCallers = c;
}

// the symbol lookup LTCG inlined into CgBuildCallGraph: a callee key to its SSR
__forceinline static SSR* CgLookupKey(unsigned key, MODULE* m)
{
    SSR* s = symlookglobal(key, m);
    if (s == 0) {
        if (Ltcg == 0 || (key != 0 && (Entry == 0 || Entry->module == m))) {
            if (Symtab != 0) {
                for (s = Symtab[key & 0x3ff]; s != 0; s = s->hashNext) {
                    if (s->key == key) {
                        if (s->cls == 0x21)
                            s = symlook(((SSR*)s)->aliasKey, m);
                        return s;
                    }
                }
            }
            s = 0;
        }
        else
            s = 0;
    }
    return s;
}

// 0x10b056b0
void __fastcall CgBuildCallGraph(void)
{
    CGNODE* n;
    BottomOpt = 1;
    for (n = CGnodes; n != 0; n = n->next) {
        MODULE* m = n->entry->module;
        CGCALL* c;
        if (*(int*)((char*)m + 0x450) >= 3)
            FHasMustAlign = 1;
        Module = m;
        Modulename = m->name;
        for (c = n->rawCalls; c != 0; c = c->next) {
            SSR* s = (SSR*)c->keyOrSym;
            if (s == 0 || (unsigned)s < 0x20) {
                n->flags |= 0x100;
                continue;
            }
            if ((c->flags & 1) == 0) {
                s = CgLookupKey((unsigned)s, m);
                c->keyOrSym = s;
                if (s == 0) {
                    n->flags |= 0x100;
                    continue;
                }
                c->flags |= 1;
            }
            if (s == 0) {
                n->flags |= 0x100;
                continue;
            }
            if (s->cls == 4 && (s->attr & 0x4000) != 0) {
                unsigned k;
                for (k = c->count; k != 0; k--)
                    CgAddCallee(n, s, 0);
            }
            else {
                c->keyOrSym = s;
                if (s->cls == 1 && Ltcg == 0) {
                    u16 v = (u16)(SSRN_REFCNT16(s) + c->count);
                    if (v < SSRN_REFCNT16(s) || v < c->count)
                        SSRN_REFCNT16(s) = 0xffff;
                    else
                        SSRN_REFCNT16(s) = v;
                }
                if ((s->attr & 0x400) == 0)
                    n->flags |= 0x100;
            }
        }
    }
    if (OptRef == 0)
        CgPropagateInstantiate();
    else
        CgRemoveUnreachable();
    if (PogoMasterFlag != 0)
        PogoCgInitCallGraph();
    CgIdentifyRecursion();
    CgBottomUpOrder(PogoMasterFlag == 0);
    if (PogoMasterFlag != 0) {
        SSR_FUNC* e;
        CGNODE** link = &CGnodes;
        CGnodes = 0;
        Entry = Eentry_list;
        for (e = Eentry_list; e != 0; e = e->entryNext) {
            CGNODE* c = e->cg;
            SSRN_CALLCNT(e) = 0;
            *link = c;
            link = &c->next;
        }
        if (Eentry_list != 0)
            Entry = 0;
        *link = 0;
    }
}

// 0x10b058c0
void __fastcall CgIdentifyNodeRecursion(CGNODE* n, CGCSTACK* st)
{
    CGCALLEE* c;
    n->flags = (n->flags & ~0x10u) | 0x20;
    for (c = (CGCALLEE*)n->callees; c != 0; c = c->next) {
        if ((c->flags & 1) != 0) {
            if (PogoMasterFlag != 0) {
                CGCALLSITE* s;
                for (s = c->sites; s != 0; s = s->next)
                    s->f8 = -1;
            }
        }
        else {
            CGNODE* cn = c->node;
            unsigned state = (cn->flags >> 4) & 3;
            if (state == 2) {
                c->flags |= 1;
                if (Ltcg != 0) {
                    if (cn == n)
                        CGN_FLAGS70(n) |= 1;
                    else {
                        CGCALLEE** p;
                        CGN_FLAGS70(cn) |= 2;
                        for (p = CgCalleeStackTop(st);
                             p != 0 && (*p)->node != c->node && ((CGN_FLAGS70((*p)->node) |= 2), st->v != p);
                             p--)
                            ;
                    }
                }
                if (PogoMasterFlag != 0) {
                    CGCALLSITE* s;
                    for (s = c->sites; s != 0; s = s->next)
                        s->f8 = -1;
                    CGN_PRAGSTAT(c->node->entry) |= 1;
                    PogoWriteLog("%s -> ", und_name_aux((SSR*)n->entry, 0, 1));
                    PogoWriteLog("%s is a recursive arc\n", und_name_aux((SSR*)c->node->entry, 0, 1));
                }
            }
            else if (state == 0) {
                CgCalleeStackPush(st, c);
                CgIdentifyNodeRecursion(c->node, st);
                st->top--;
            }
        }
    }
    n->flags = (n->flags & ~0x20u) | 0x10;
}

// 0x10b05a20
CGCALLEE** __fastcall CgCalleeStackTop(CGCSTACK* st)
{
    if (st->top == -1)
        return 0;
    return st->v + st->top;
}

// 0x10b05a40 regs: st esi, c stack
void __fastcall CgCalleeStackPush(CGCSTACK* st, CGCALLEE* c)
{
    int cap;
    st->top++;
    cap = st->cap;
    if (st->top == cap) {
        CGCALLEE** nv;
        int cap2 = cap * 2;
        st->cap = cap2;
        nv = (CGCALLEE**)getmem(7, cap2 * 4);
        memcpy(nv, st->v, st->top * 4);
        st->v = nv;
    }
    st->v[st->top] = c;
}

// 0x10b05a90
#pragma pack(push,1)
struct CGCSTACK4b { int pad; CGCALLEE** v; int top; int cap; };
#pragma pack(pop)
void __fastcall CgIdentifyRecursion(void)
{
    struct CGCSTACK4b s4;
    CGNODE* n;
    s4.cap = 0x10;
    s4.v = (CGCALLEE**)getmem(7, 0x40);
    s4.top = -1;
    for (n = CGnodes; n != 0; n = n->next)
        if ((n->flags & 0x30) == 0)
            CgIdentifyNodeRecursion(n, (CGCSTACK*)&s4.v);
}

// 0x10b05ae0
void __fastcall CgMarkInstantiateAndPropagate(SSR* s0, int ltcgAll)
{
    SSR_FUNC* s = (SSR_FUNC*)s0;
    if ((s->flags50 & 0x20) != 0)
        return;
    if (Ltcg == 0 || ltcgAll != 0) {
        s->flags50 |= 0x20;
        if (CGnodes != 0 && s->cg != 0) {
            CGCALLEE* c;
            for (c = (CGCALLEE*)s->cg->callees; c != 0; c = c->next) {
                SSR_FUNC* e = c->node->entry;
                if ((e->attr & 0x400) == 0 && (e->flags50 & 0x20) == 0)
                    CgMarkInstantiateAndPropagate((SSR*)e, ltcgAll);
            }
        }
    }
    else if (*(int*)((char*)s + 0x4c) != 0 && ((*(u8*)((char*)s + 0x39)) & 1) != 0)
        s->flags50 |= 0x20;
}

// 0x10b05b60
void __fastcall CgPropagateInstantiate(void)
{
    int again;
    do {
        CGNODE* n;
        again = 0;
        if (CGnodes == 0)
            return;
        for (n = CGnodes; n != 0; n = n->next) {
            if ((n->entry->flags50 & 0x20) != 0) {
                CGCALLEE* c;
                for (c = (CGCALLEE*)n->callees; c != 0; c = c->next) {
                    if ((c->node->entry->attr & 0x400) == 0 && (c->node->entry->flags50 & 0x20) == 0) {
                        c->node->entry->flags50 |= 0x20;
                        again = 1;
                    }
                }
            }
        }
    } while (again);
}

// 0x10b05bd0
void __fastcall CgBottomUpOrder(int sortInit)
{
    SSR_FUNC* e;
    SSR_FUNC* ordHead = 0;      // local_c
    SSR_FUNC* ordTail = 0;      // iVar5
    SSR_FUNC* dynHead = 0;      // local_8
    SSR_FUNC* dynTail = 0;      // local_4
    SSR_FUNC** link = &Eentry_list;
    for (e = Eentry_list; e != 0; e = e->entryNext) {
        if ((e->flags50 & 0x40000) != 0)
            FHasMustAlign = 1;
        if (e->cg == 0) {
            *link = e->entryNext;
            if (ordTail == 0) {
                e->entryPprev = &ordHead;
                ordTail = e;
                ordHead = e;
            }
            else {
                ordTail->entryNext = e;
                e->entryPprev = &ordTail->entryNext;
                ordTail = e;
            }
        }
        else {
            e->cg->flags &= 0xffffffcf;
            link = &e->entryNext;
        }
    }
    do {
        link = &Eentry_list;
        e = Eentry_list;
        if (e == 0)
            break;
        do {
            CGNODE* cg = e->cg;
            CGCALLEE* c;
            for (c = (CGCALLEE*)cg->callees; c != 0; c = c->next) {
                if ((c->flags & 1) == 0 && (c->node->flags & 0x30) == 0) {
                    link = &e->entryNext;
                    goto next;
                }
            }
            *link = e->entryNext;
            cg->flags = (cg->flags & 0xffffffdf) | 0x10;
            if ((e->flags & 0x400000) == 0) {
                if (ordTail == 0) {
                    e->entryPprev = &ordHead;
                    ordTail = e;
                    ordHead = e;
                }
                else {
                    ordTail->entryNext = e;
                    e->entryPprev = &ordTail->entryNext;
                    ordTail = e;
                }
            }
            else if (dynTail == 0) {
                e->entryPprev = &dynHead;
                dynHead = e;
                dynTail = e;
            }
            else {
                dynTail->entryNext = e;
                e->entryPprev = &dynTail->entryNext;
                dynTail = e;
            }
next:
            e = e->entryNext;
        } while (e != 0);
    } while (Eentry_list != 0);
    if (ordTail != 0)
        ordTail->entryNext = 0;
    Eentry_list = ordHead;
    if (ordHead != 0)
        ordHead->entryPprev = &Eentry_list;
    if (dynTail != 0)
        dynTail->entryNext = 0;
    if (dynHead != 0) {
        if (sortInit != 0) {
            SsrSortInitializerEvalOrder((SSR*)dynHead, (SSR*)ordTail);
            return;
        }
        if (Eentry_list != 0) {
            ordTail->entryNext = dynHead;
            dynHead->entryPprev = &ordTail->entryNext;
            return;
        }
        Eentry_list = dynHead;
        dynHead->entryPprev = &Eentry_list;
    }
}

// 0x10b05de0
void __fastcall CgRemoveUnreachable(void)
{
    CGNODE* n;
    unsigned changed;
    int probe = UserProbe_Flag;
    do {
        changed = 0;
        n = CGnodes;
        if (n == 0)
            break;
        do {
            SSR_FUNC* e = n->entry;
            CGNODE* cg;
            if (probe != 0 && (*(u8*)((char*)e + 0x3b) & 8) != 0)
                e->flags |= 0x2000;
            if ((e->flags & 0x2000) != 0) {
                if (BottomOpt != 0) {
                    cg = e->cg;
                    if (cg != 0 && (e == cg->entry || (PogoMasterFlag == 1 && SSRN_CLONEOF(e) == (SSR*)cg->entry)))
                        cg->flags |= 4;
                    goto check;
                }
                goto prop;
            }
check:
            cg = e->cg;
            if (BottomOpt == 0 || cg == 0 || (e != cg->entry && (PogoMasterFlag != 1 || SSRN_CLONEOF(e) != (SSR*)cg->entry)) ||
                ((cg->flags >> 2) & 1) != 0) {
prop:
                changed |= CgPropagateReferenced(n);
            }
            n = n->next;
        } while (n != 0);
        n = CGnodes;
    } while (changed != 0);
    for (; n != 0; n = n->next) {
        SSR_FUNC* e = n->entry;
        CGNODE* cg;
        CGCALL* c;
        if (BottomOpt == 0)
            continue;
        cg = e->cg;
        if (cg == 0)
            continue;
        if (!((e == cg->entry || (PogoMasterFlag == 1 && SSRN_CLONEOF(e) == (SSR*)cg->entry)) && ((cg->flags >> 2) & 1) == 0))
            continue;
        for (c = n->rawCalls; c != 0; c = c->next) {
            SSR* s;
            if ((c->flags & 1) == 0) {
                MODULE* m = e->module;
                unsigned key = (unsigned)c->keyOrSym;
                if (Ltcg == 0) {
                    for (s = Symtab0[key & 0x3ff]; s != 0; s = s->hashNext)
                        if (s->key == key)
                            goto found;
                    goto trysym;
                }
                if (key == 0)
                    goto none;
                if (key < (unsigned)LtcgMods) {
                    s = ModSymLook(key, m);
                    if (s != 0)
                        goto found;
                    goto none;
                }
                for (s = L2Symtab[((key >> 16) ^ key) & 0x3fff]; s != 0; s = s->hashNext)
                    if (s->key == key)
                        goto found;
                s = 0;
                goto found;
none:
                if (Ltcg != 0 && !(key != 0 && (Entry == 0 || Entry->module == m))) {
                    s = 0;
                    goto found;
                }
trysym:
                s = 0;
                if (Symtab != 0) {
                    for (s = Symtab[key & 0x3ff]; s != 0; s = s->hashNext) {
                        if (s->key == key) {
                            if (s->cls == 0x21)
                                s = symlook(((SSR*)s)->aliasKey, m);
                            break;
                        }
                    }
                }
found:
                c->flags |= 1;
                c->keyOrSym = s;
            }
            if (c->keyOrSym != 0 && ((SSR*)c->keyOrSym)->cls == 1)
                SSRN_REFCNT16(c->keyOrSym) -= c->count;
        }
        e->flags50 &= 0xffffffdf;
        if (PogoFlag != 0) {
            CGN_PRAGSTAT(cg) |= 0x100;
            PogoPrint("INF:\t%s not allowed to be inlined (globally unreferenced)\n", und_name_aux((SSR*)e, 0, 1));
        }
    }
}

// 0x10b060a0
int __fastcall CgPropagateReferenced(CGNODE* n)
{
    int r = 0;
    int pogo = PogoMasterFlag;
    CGCALLEE* c;
    for (c = (CGCALLEE*)n->callees; c != 0; c = c->next) {
        SSR_FUNC* e = c->node->entry;
        CGNODE* cg;
        int f;
        if (BottomOpt != 0 && (cg = e->cg) != 0 &&
            (e == cg->entry || (pogo == 1 && SSRN_CLONEOF(e) == (SSR*)cg->entry)) &&
            (f = (cg->flags >> 2) & 1, f == 0)) {
            r = f + 1;
            if (e == cg->entry || (pogo == 1 && SSRN_CLONEOF(e) == (SSR*)cg->entry))
                e->cg->flags |= 4;
            CgPropagateReferenced(c->node);
            pogo = PogoMasterFlag;
        }
    }
    return r;
}

// 0x10b06130 regs: f stack
unsigned char __fastcall CgCanForceDoubleAlign(FUNC* f)
{
    SSR_FUNC* e;
    if (Wvm_flag != 0 || Globopt_flag == 0 || FWvmSafe != 0)
        return 0;
    e = f->entry;
    if ((MdmIsFPOLegal(f) != 0 && MdmCanDoubleAlign(f) != 0 && (e->flags50 & 0x2000) == 0) ||
        (e->flags50 & 0x40000) != 0)
        return 1;
    return 0;
}

// 0x10b06190
void __fastcall CgPropagateCannotForceDoubleAlign(CGNODE* n)
{
    CGCALLEE* c;
    for (c = (CGCALLEE*)n->callees; c != 0; c = c->next) {
        if ((c->node->flags & 0x880000) == 0) {
            c->node->flags |= 0x800000;
            CgPropagateCannotForceDoubleAlign(c->node);
        }
    }
}

// 0x10b061d0 regs: call eax, caller ecx
void __fastcall CgAnnotateEdgeWeight(CGNODE* caller, TUPLE* call, int depth)
{
    TUPLE* tgt;
    SSR_FUNC* s;
    CGWEDGE* edge;
    if (caller == 0)
        return;
    tgt = call->u.instr.src;
    if (tgt->u.h.kind == TK_CODEADDR)
        s = (SSR_FUNC*)tgt->u.sym.u.ssr;
    else {
        if (((1 << tgt->u.h.kind) & 0x1e) == 0)     // kinds 1..4
            return;
        s = (SSR_FUNC*)tgt->u.sym.u.sym->base->ssr;
        if (s == 0)
            return;
        if ((s->attr & 0x400) == 0)
            return;
    }
    if (s != 0 && s->cls == 4 && (s->attr & 0x4000) != 0 && (s->attr & 0x2000) == 0) {
        edge = CgGetCallGraphEdge(s->cg, caller);
        if (edge != 0)
            edge->weight += MscPow(depth, 5);
    }
}

// 0x10b06250
void __fastcall CgEnumCallGraph(CGNODE* n)
{
    if ((n->flags & 0x30) == 0) {
        CGCALLEE* c = (CGCALLEE*)n->callees;
        n->flags = (n->flags & 0xffffffdf) | 0x10;
        for (; c != 0; c = c->next)
            if ((c->node->flags & 0x30) == 0 && (c->flags & 1) == 0)
                CgEnumCallGraph(c->node);
        n->index = CgNodeCount;
        CgNodeCount++;
    }
}

// 0x10b062b0 regs: n eax
CGWEDGE* __fastcall CgGetCallerEdge(CGNODE* n)
{
    if (n->index >= 0 && n->index < CgNodeCount)
        return CgInfo[n->index]->in;
    return 0;
}

// 0x10b062d0 regs: n eax
CGWEDGE* __fastcall CgGetCalleeEdge(CGNODE* n)
{
    if (n->index >= 0 && n->index < CgNodeCount)
        return CgInfo[n->index]->out;
    return 0;
}

// 0x10b062f0 regs: callee eax, caller esi
CGWEDGE* __fastcall CgGetCallGraphEdge(CGNODE* callee, CGNODE* caller)
{
    CGWEDGE* e;
    if (caller->index >= 0 && caller->index < CgNodeCount && callee->index >= 0 && callee->index < CgNodeCount) {
        for (e = CgGetCallerEdge(callee); e != 0; e = e->nextIn)
            if (e->caller == caller)
                return e;
    }
    return 0;
}

// 0x10b06330 regs: caller edi, callee esi, rec bx
void __fastcall CgAddCallGraphEdge(CGNODE* caller, CGNODE* callee, int x, unsigned short rec)
{
    CGWEDGE* e;
    do {
        if (!(caller->index >= 0 && caller->index < CgNodeCount && callee->index >= 0 && callee->index < CgNodeCount))
            break;
        e = (CGWEDGE*)getmem(0x11, 0x19);
        e->id = CgEdgeCount;
        CgEdgeCount++;
        e->flags = (e->flags & 0xf8) | ((rec & 1) * 2);
        e->caller = caller;
        e->callee = callee;
        e->weight = 0;
        if (rec != 0) {
            CGINFO* ci = CgInfo[callee->index];
            if (caller == callee)
                ci->flags |= 1;
            else
                ci->flags |= 2;
        }
        e->nextIn = CgInfo[callee->index]->in;
        CgInfo[callee->index]->in = e;
        e->nextOut = CgInfo[caller->index]->out;
        CgInfo[caller->index]->out = e;
    } while (0);
}

// 0x10b063f0
void __fastcall CgDoubleAlignInit(void)
{
    CGNODE* n;
    int i;
    CgEdgeCount = 0;
    CgNodeCount = 0;
    CgAlignThreshold = 5;
    for (n = CGnodes; n != 0; n = n->next) {
        n->index = -1;
        n->flags &= 0xff87ffcf;
    }
    for (n = CGnodes; n != 0; n = n->next)
        if ((n->entry->flags & 0x2040) != 0)
            CgEnumCallGraph(n);
    if (CgNodeCount > 0) {
        CgNodeByIndex = (CGNODE**)getmem(0x11, CgNodeCount * 4);
        CgInfo = (CGINFO**)getmem(0x11, CgNodeCount * 4);
        for (i = 0; i < CgNodeCount; i++) {
            CGINFO* ci = (CGINFO*)getmem(0x11, 0x15);
            ci->flags &= 0xf8;
            ci->local = 0;
            ci->accum = 0;
            ci->callWeight = 0;
            ci->in = 0;
            ci->out = 0;
            CgInfo[i] = ci;
        }
    }
    else {
        CgNodeByIndex = 0;
        CgInfo = 0;
    }
    for (n = CGnodes; n != 0; n = n->next)
        if (n->index >= 0 && n->index < CgNodeCount && (n->entry->flags & 0x200000) == 0)
            CgNodeByIndex[n->index] = n;
    for (n = CGnodes; n != 0; n = n->next) {
        CGCALLEE* c;
        for (c = (CGCALLEE*)n->callees; c != 0; c = c->next)
            CgAddCallGraphEdge(n, c->node, 0, (unsigned short)(c->flags & 1));
    }
    CgGraphValid = 1;
}

// 0x10b06560 regs: f stack
int __fastcall CgDoubleAlignCollectInfo(FUNC* f)
{
    SSR_FUNC* entry = f->entry;
    CGNODE* node = entry->cg;
    TUPLE* t;
    int depth = -1;         // local_14
    int pw = 0;             // local_20: 5^depth
    int pw3 = 0;            // local_1c: 3 * 5^depth
    int total = 0;          // local_28
    int fpTotal = 0;        // local_18
    f->flags2 &= 0xfffbffff;
    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = t->u.h.next) {
        if (t->u.h.kind == TK_BLOCK && t->u.ins.x20.bb != 0) {
            depth = (short)t->u.ins.x20.bb->f17e;
            pw = 1;
            if (depth < 0)
                pw = 0;
            else if (depth > 0) {
                int k = depth;
                do { k--; pw *= 5; } while (k != 0);
            }
            pw3 = pw * 3;
        }
        if ((t->u.h.iflags & 1) != 0) {
            TUPLE* o;
            int second = 0;
            if (t->u.h.kind == TK_CALL && PogoMasterFlag != 1) {
                CgAnnotateEdgeWeight(node, t, depth);
                continue;
            }
            if (t->u.h.opcode == OPPUSHSTATE && (f->flags & 0x40000) != 0) {
                int r = EhgCheckFuncletForParamRef(f);
                f->flags2 = (f->flags2 & ~0x40000u) | ((r & 1) ? 0x40000u : 0);
            }
            o = t->u.instr.dst;
            for (;;) {
                unsigned short ty;
                SYM* sym;
                if (o == 0) {
                    if (second)
                        break;
                    o = t->u.instr.src;
                    second = 1;
                    if (o == 0)
                        break;
                }
                switch (o->u.h.kind) {
                case TK_SYM:
                case TK_DATAADDR:
                    sym = o->u.sym.u.sym;
                    goto havesym;
                default:
                    if ((t->u.h.opcode == OPARG || t->u.h.opcode == 0x29d) && o == t->u.instr.dst) {
                        ty = o->u.h.type;
                        if ((ty & 0xfff) == 8) {
                            total += pw3;
                            fpTotal += pw3;
                            o = o->u.h.next;
                            break;
                        }
                        if ((TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7) && (ty & 0xfff) > 7 && (ty & 7) == 0) {
                            o = o->u.h.next;
                            total += ((ty >> 3) & 0x1ff) * pw3;
                            break;
                        }
                    }
                    o = o->u.h.next;
                    break;
                case TK_EA:
                case TK_INDIR:
                    sym = o->u.mem.sym;
                    if (sym == 0) {
                        TUPLE* b = o->u.mem.base;
                        if (b != 0 && b->u.h.kind == TK_REG) {
                            SYM* r = b->u.reg.reg;
                            if (r->kind == SK_REG &&
                                (r == f->localFrameReg || r == f->paramFrameReg || r == &RegSym[5]) &&
                                (o->u.h.type & 0xfff) == 8)
                                total += pw;
                        }
                    }
                    if (sym != 0)
                        goto havesym;
                    ty = o->u.h.type;
                    if (sym == 0) {
                        o = o->u.h.next;
                    }
                    break;
                }
                continue;
havesym:
                {
                    SYM* base = sym->base;
                    SYM* alt = 0;
                    SSR* ssr;
                    int fp = 0;
                    if (base->kind != SK_AUTO) {
                        o = o->u.h.next;
                        continue;
                    }
                    if ((base->fl7 & 0x20) != 0 && NoCodeGenPass != 0)
                        alt = *(SYM**)((char*)base + 0x3c);
                    if (alt != 0)
                        base = alt;
                    if (o->u.h.kind == TK_DATAADDR || alt != 0) {
                        int isFp = 0;
                        ssr = base->ssr;
                        if (ssr != 0 && ssr->cls == 1 && (ssr->attr & 0x40000) != 0)
                            isFp = 1;
                        ty = base->ty;
                        if (TY_CLASS(ty) == 5 || TY_CLASS(ty) == 0xe)
                            goto sizecheck;
                        if (isFp) {
                            if (*(int*)((char*)ssr + 99) == 8) {
                                ty = 0x5008;
                                goto sizecheck;
                            }
                        }
                        else if ((TY_CLASS(ty) == 6 || TY_CLASS(ty) == 7) && base->size > 7 && (base->size & 7) == 0)
                            total += (base->size / 8) * pw;
                        o = o->u.h.next;
                        continue;
                    }
                    ty = o->u.h.type;
sizecheck:
                    if ((ty & 0xfff) == 8) {
                        total += pw;
                    }
                    (void)fp;
                    o = o->u.h.next;
                }
            }
        }
    }
    if (Speed == 0)
        total = total / 3;
    if (fpTotal > 0 && Globopt_flag != 0 && FWvmSafe == 0 && Speed != 0)
        node->flags |= 0x400000;
    if ((entry->flags50 & 0x40000) != 0 && total < 7)
        total = 7;
    return total;
}

// 0x10b06930 regs: f edi
void __fastcall CgAnnotateCallGraph(FUNC* f)
{
    CGNODE* node = f->entry->cg;
    int idx = node->index;
    if (idx >= 0 && idx < CgNodeCount) {
        if (Wvm_flag != 0 || Globopt_flag == 0 || FWvmSafe != 0) {
            node->flags |= 0x800000;
            return;
        }
        CgInfo[idx]->local = CgDoubleAlignCollectInfo(f);
        {
            int cannot = (CgCanForceDoubleAlign(f) == 0);
            node->flags ^= (node->flags ^ ((unsigned)cannot << 23)) & 0x800000;
        }
        if (PogoMasterFlag == 2 && (node->flags & 0x20000) == 0 && (node->flags & 0x4000) != 0 &&
            PogoFuncInfo != 0 && PogoFuncInfo->align != -1 &&
            ((f->entry->flags50 & 0x40000) == 0 || PogoFuncInfo->align > 6))
            CgInfo[node->index]->local = PogoFuncInfo->align;
    }
}

// 0x10b06a10
void __fastcall CgComputeAccumWeight(void)
{
    int i;
    for (i = 0; i < CgNodeCount; i++) {
        CGNODE* n = CgNodeByIndex[i];
        CGINFO* info;
        int local;
        if (n == 0)
            continue;
        info = CgInfo[n->index];
        local = info->local > 0;
        if (n->index >= 0 && n->index < CgNodeCount) {
            CGWEDGE* e;
            for (e = info->out; e != 0; e = e->nextOut) {
                if ((e->flags & 2) == 0) {
                    CGINFO* ci = CgInfo[n->index];
                    int cur = ci->accum;
                    int v = CgInfo[e->callee->index]->accum * (int)e->weight + cur;
                    if (v < cur) {
                        CgInfo[n->index]->accum = 0x7fffffff;
                        break;
                    }
                    ci->accum = v;
                }
            }
        }
        info = CgInfo[n->index];
        if (info->accum + info->local < info->accum)
            info->accum = 0x7fffffff;
        else
            info->accum += info->local;
        if (!local)
            CgInfo[n->index]->accum--;
        if (CgInfo[n->index]->accum < 0)
            CgInfo[n->index]->accum = 0;
    }
}

// 0x10b06b00: the second half of CgHoistForceAlign (c2 reaches it by a jump from the end of 0x10b06d90)
void __fastcall CgFinalDoubleAlignDecision(void)
{
    int i;
    for (i = CgNodeCount - 1; i >= 0; i--) {
        CGNODE* n = CgNodeByIndex[i];
        int rec = 0, undecided = 0;
        CGINFO* info;
        CGWEDGE* e;
        if (n == 0)
            continue;
        info = CgInfo[n->index];
        if (info->in != 0 && n->index >= 0 && n->index < CgNodeCount) {
            for (e = info->in; e != 0; e = e->nextIn) {
                if ((CgInfo[e->caller->index]->flags & 4) == 0)
                    undecided = 1;
                else if ((e->flags & 1) != 0)
                    rec = 1;
            }
            if (rec != 0 && undecided == 0) {
                for (e = info->in; e != 0; e = e->nextIn) {
                    n->flags = (n->flags & 0xfff7ffff) | 0x200000;
                    e->caller->flags |= 0x100000;
                    e->flags |= 4;
                }
                CgInfo[n->index]->flags |= 4;
            }
        }
        info = CgInfo[n->index];
        if (info->callWeight >= CgAlignThreshold && (info->flags & 4) == 0) {
            int hasBig = 0, sumNonRec = 0, sumRec = 0;
            for (e = CgGetCalleeEdge(n); e != 0; e = e->nextOut) {
                int r = e->flags & 1;
                if (r && e->weight >= 5)
                    hasBig = 1;
                if (!r)
                    sumNonRec += e->weight;
                else
                    sumRec += e->weight;
            }
            if (hasBig) {
                int hoist = 0;
                if (sumNonRec <= sumRec)
                    hoist = 1;
                else if (info->callWeight == sumRec) {
                    if (sumRec <= 0)
                        ICE(0x7f3);
                    if ((double)(sumNonRec / (double)sumRec) <= 3.0)
                        hoist = 1;
                }
                if (hoist) {
                    n->flags |= 0x80000;
                    CgInfo[n->index]->flags |= 4;
                    for (e = CgGetCallerEdge(n); e != 0; e = e->nextIn) {
                        CGNODE* c = e->caller;
                        CGWEDGE* x;
                        e->flags &= 0xfb;
                        for (x = CgGetCalleeEdge(c); x != 0; x = x->nextOut)
                            if ((x->flags & 4) != 0)
                                break;
                        if (x == 0)
                            c->flags &= 0xffefffff;
                    }
                }
            }
        }
        if ((n->flags & 0x80000) != 0 && CgInfo[n->index]->in != 0 && undecided == 0 &&
            (CgInfo[n->index]->flags & 3) == 0 && (n->entry->flags & 0x2040) == 0) {
            n->flags = (n->flags & 0xfff7ffff) | 0x200000;
            for (e = CgGetCallerEdge(n); e != 0; e = e->nextIn) {
                e->caller->flags |= 0x100000;
                e->flags |= 4;
            }
        }
        if ((n->flags & 0x400000) != 0 && (n->flags & 0x200000) != 0 &&
            (CgInfo[n->index]->flags & 4) == 0 && (n->flags & 0x800000) == 0) {
            n->flags |= 0x80000;
            CgInfo[n->index]->flags |= 4;
        }
    }
}

// 0x10b06d90
void __fastcall CgHoistForceAlign(void)
{
    int i;
    for (i = 0; i < CgNodeCount; i++) {
        CGNODE* n = CgNodeByIndex[i];
        CGINFO* info;
        if (n == 0 || (n->entry->flags & 0x2040) != 0)
            continue;
        info = CgInfo[n->index];
        if ((info->flags & 3) != 0 || info->in == 0)
            continue;
        if ((n->flags & 0x80000) == 0 && info->callWeight <= 0)
            continue;
        {
            int cnt = 0, ok = 1;
            CGWEDGE* e;
            for (e = CgGetCallerEdge(n); e != 0; e = e->nextIn) {
                CGINFO* ci = CgInfo[e->caller->index];
                if ((ci->flags & 4) == 0) {
                    if ((e->caller->flags & 0x800000) == 0 && (e->flags & 2) == 0) {
                        e->flags |= 1;
                        cnt++;
                        if (cnt > 1) { ok = 0; break; }
                    }
                    else {
                        ok = 0;
                        break;
                    }
                }
            }
            if (cnt > 0) {
                if (ok) {
                    CGINFO* ni = CgInfo[n->index];
                    int w = ni->callWeight;
                    if (w < 1)
                        w = 1;
                    ni->callWeight = w;
                }
                for (e = CgGetCallerEdge(n); e != 0; e = e->nextIn) {
                    if (ok && (e->flags & 1) != 0)
                        CgInfo[e->caller->index]->callWeight += CgInfo[n->index]->callWeight * e->weight;
                    else
                        e->flags &= 0xfe;
                }
            }
        }
    }
    CgFinalDoubleAlignDecision();
}

// 0x10b06ee0 regs: n edx
void __fastcall CgRecursiveNodeDoubleAlign(CGNODE* n)
{
    CGINFO** slot = &CgInfo[n->index];
    CGWEDGE* e;
    if ((*slot)->accum == 0)
        return;
    if (((*slot)->flags & 1) != 0 && ((*slot)->flags & 2) == 0) {
        for (e = CgGetCallerEdge(n); e != 0; e = e->nextIn)
            if (e->caller != n && (CgInfo[e->caller->index]->flags & 4) == 0)
                goto nodecide;
        n->flags |= 0x200000;
        (*slot)->flags |= 4;
        for (e = CgGetCallerEdge(n); e != 0; e = e->nextIn) {
            e->caller->flags |= 0x100000;
            e->flags |= 4;
        }
        return;
    }
nodecide:
    if ((n->flags & 0x800000) == 0) {
        n->flags |= 0x80000;
        (*slot)->flags |= 4;
    }
}

// 0x10b06f90
void __fastcall CgNewDoubleAlignDecision(void)
{
    int i;
    for (i = CgNodeCount - 1; i >= 0; i--) {
        CGNODE* n = CgNodeByIndex[i];
        CGINFO* info;
        CGWEDGE* e;
        int sumNeg = 0, sumPos = 0, ok = 1, want;
        if (n == 0)
            continue;
        info = CgInfo[n->index];
        if ((info->flags & 3) != 0) {
            CgRecursiveNodeDoubleAlign(n);
            continue;
        }
        for (e = CgGetCalleeEdge(n); e != 0; e = e->nextOut) {
            if (CgInfo[e->callee->index]->local > 0) {
                sumPos += e->weight;
                if (e->weight >= 2)
                    ok = 0;
            }
            else
                sumNeg += e->weight;
        }
        if ((info->local == 0 && (sumPos < 2 || (ok && (double)sumNeg > (double)sumPos * 5.0))) ||
            (n->flags & 0x800000) != 0)
            want = 0;
        else
            want = 1;
        if (info->accum > 6 && want) {
            int hit = 0;
            if (info->in != 0 && (n->entry->flags & 0x2040) == 0) {
                for (e = CgGetCallerEdge(n); e != 0; e = e->nextIn)
                    if ((CgInfo[e->caller->index]->flags & 4) == 0) {
                        hit = 1;
                        break;
                    }
                if (!hit) {
                    n->flags |= 0x200000;
                    for (e = CgGetCallerEdge(n); e != 0; e = e->nextIn) {
                        e->caller->flags |= 0x100000;
                        e->flags |= 4;
                    }
                }
            }
            else
                hit = 1;
            if (hit)
                n->flags |= 0x80000;
            if ((n->flags & 0x280000) != 0) {
                CgInfo[n->index]->flags |= 4;
                continue;
            }
        }
        if (CgInfo[n->index]->in != 0) {
            int all = 1, d;
            for (e = CgGetCallerEdge(n); e != 0; e = e->nextIn) {
                CGNODE* c = e->caller;
                if ((c->flags & 0x280000) != 0 && CgInfo[n->index]->accum >= 1) {
                    c->flags |= 0x100000;
                    n->flags |= 0x200000;
                    e->flags |= 4;
                }
                if ((CgInfo[c->index]->flags & 4) == 0 || (c->flags & 0x100000) == 0)
                    all = 0;
            }
            d = (all != 0 && (n->entry->flags & 0x2040) == 0) ? 1 : 0;
            CgInfo[n->index]->flags ^= (u8)((d << 2) ^ CgInfo[n->index]->flags) & 4;
        }
    }
}

// 0x10b071e0 regs: s eax
void __fastcall CgAddToOrderList(SSR* s)
{
    if ((((SSR_FUNC*)s)->flags & 0x20) != 0) {
        CGNODE* n = ((SSR_FUNC*)s)->cg;
        n->orderNext = EntryOrderList;
        n->orderPrev = &EntryOrderList;
        if (EntryOrderList != 0)
            EntryOrderList->orderPrev = &n->orderNext;
        EntryOrderList = n;
    }
}

// 0x10b07220
void __fastcall CgReverseOrderList(void)
{
    CGNODE* prev = 0;
    CGNODE* cur = EntryOrderList;
    CGNODE* nx;
    if (cur != 0) {
        do {
            nx = (CGNODE*)cur->orderNext;
            cur->orderNext = prev;
            if (nx != 0)
                cur->orderPrev = &nx->orderNext;
            else
                cur->orderPrev = &EntryOrderList;
            prev = cur;
            cur = nx;
        } while (nx != 0);
    }
    EntryOrderList = prev;
}

// 0x10b07260 regs: to eax, from stack
void __fastcall CgMoveCallees(CGNODE* from, CGNODE* to)
{
    CGCALLEE* c;
    CGCALLER* r;
    if (NoCodeGenPass != 0) {
        CGWEDGE* e;
        if (from->index >= 0 && from->index < CgNodeCount) {
            e = CgInfo[from->index]->in;
            while (e != 0) {
                CGWEDGE* nx = e->nextIn;
                e->callee = to;
                e->nextIn = CgInfo[to->index]->in;
                CgInfo[to->index]->in = e;
                e = nx;
            }
        }
        if (from->index >= 0 && from->index < CgNodeCount) {
            e = CgInfo[from->index]->out;
            while (e != 0) {
                CGWEDGE* nx = e->nextOut;
                e->caller = to;
                e->nextOut = CgInfo[to->index]->out;
                CgInfo[to->index]->out = e;
                e = nx;
            }
        }
    }
    c = (CGCALLEE*)from->callees;
    while (c != 0) {
        CGCALLEE* cur = c;
        CGCALLEE* p;
        CGCALLER* q;
        c = c->next;
        if (cur->node == to)
            continue;
        for (p = (CGCALLEE*)to->callees; p != 0; p = p->next)
            if (p->node == cur->node)
                break;
        if (p != 0)
            continue;
        cur->next = (CGCALLEE*)to->callees;
        to->callees = cur;
        for (q = (CGCALLER*)cur->node->callers; q != 0; q = q->next)
            if (q->node == from) {
                q->node = to;
                break;
            }
    }
    r = (CGCALLER*)from->callers;
    while (r != 0) {
        CGCALLER* cur = r;
        CGCALLER* p;
        CGCALLEE* q;
        r = r->next;
        if (cur->node == to)
            continue;
        for (p = (CGCALLER*)to->callers; p != 0; p = p->next)
            if (p->node == cur->node)
                break;
        if (p != 0)
            continue;
        cur->next = (CGCALLER*)to->callers;
        to->callers = cur;
        for (q = (CGCALLEE*)cur->node->callees; q != 0; q = q->next)
            if (q->node == from) {
                q->node = to;
                break;
            }
    }
}

// Hand-written stand-in caller (not original code). Removing the generated forwarder lets
// LTCG pick CgGetCallGraphEdge's convention from CgAnnotateEdgeWeight's call site, where the
// original passes callee in eax and caller in esi.
#pragma inline_depth(0)
void __fastcall stub_CgGetCallGraphEdge(CGNODE* callee, CGNODE* caller)
{
    probe_use((int)CgGetCallGraphEdge(callee, caller));
}
#pragma inline_depth()
