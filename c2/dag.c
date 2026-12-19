// c2.dll dag.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\dag.obj): the instruction dependence graph the
// scheduler (schedmd) and tail merging build per basic block. One DAGNODE per tuple, one DAGEDGE per dependence
// (edge kind bits below). First draft: see dag.md. Functions are in original address order.
#include "c2.h"

#define ICE_FILE C2_SRCDIR L"dag.c"

// Keep c2's out-of-line callees out of line (our probe has far fewer call sites than c2 did).
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

IL_CHK(DAGGRAPH, sizeof(DAGGRAPH) == 0x38);

// il.h (DAGEDGE.kind bits; Dag* functions) [C]
#define DEP_TRUE      0x00000001    // flow: reader after writer (symbols and registers)
#define DEP_ANTI      0x00000002    // reader before writer (register)
#define DEP_OUTPUT    0x00000004    // writer after writer (register)
#define DEP_SYMOUT    0x00000020    // a store and a later load of memory or of a symbol not in a register
#define DEP_MEMANTI   0x00000040    // anti dependence through memory / non-register symbol
#define DEP_MEMOUT    0x00000080    // output dependence through memory / non-register symbol
#define DEP_VOLATILE  0x00002000    // ordering of volatile references
#define DEP_CONTROL   0x00080000    // ordering around a control point

// Inlined helpers (defined below, used from DagBuildGraph onward).
static DAGEDGE* DagFindDep(DAGNODE* src, DAGNODE* dst);
static DAGEDGE* DagMakeDepInl(DAGNODE* src, DAGNODE* dst, unsigned kind);
static void DagOrUpdDepBothInl(DAGNODE* src, DAGNODE* dst, unsigned kind);
static DAGEDGE* DagFindDepInl(DAGNODE* src, DAGNODE* dst);
static void DagMakeOrUpdateDepSearchInl(DAGNODE* src, DAGNODE* dst, unsigned kind);

// c2.h "dag.obj" block: prototypes follow the definitions below.

/* ---- module data (.data / .bss) ---- */
static DAGREF* DagDefSymListHead;       // 0x10d14ed8
static DAGREF* DagDefSymListTail;
static DAGREF* DagUseSymListHead;
static DAGREF* DagUseSymListTail;
static DAGREF* DagFreeSymList;
static DAGREF* DagDefTupListHead;
static DAGREF* DagDefTupListTail;
static DAGREF* DagUseTupListHead;       // 0x10d14ecc
static DAGREF* DagUseTupListTail;       // 0x10d14ec8
static DAGREF* DagFreeTupList;          // 0x10d14ed0
static DAGGRAPH* DagGraph;
static DAGNODE* Dag_Entry;
static DAGNODE* Dag_Exit;
static DAGNODE* Dag_ControlPoint;       // last control point: every later node is ordered after it
static DAGNODE* Dag_LastVolatileRef;
static int Dag_LexicalOrder;            // 0x10d14ef8
static int Dag_NodeCount;
static int Dag_EdgeCount;               // 0x10d14ef0
static DAGNODECTOR Dag_NodeCtor;        // 0x10d14eec
static DAGEDGECTOR Dag_EdgeCtor;        // 0x10d14ee8
static int (__fastcall *DagGetFuncUnitID)(TUPLE* t);    // 0x10d14ebc
static int (__fastcall *DagGetLatency)(DAGNODE* n);     // 0x10d14eb8

// The edge src -> dst, if any (walks dst's in-edges).
static DAGEDGE* DagFindDep(DAGNODE* src, DAGNODE* dst)
{
    GREDGE* e = dst->n.preds;
    while (e) {
        if (e->src == &src->n)
            break;
        e = e->next_pred;
    }
    return (DAGEDGE*)e;
}

// Pop a list node off the shared free list or allocate one.
__forceinline static DAGREF* DagNewRef(DAGREF** freelist)
{
    DAGREF* r = *freelist;
    if (r)
        *freelist = r->next;
    else
        r = (DAGREF*)getmem(4, 0xc);
    r->next = 0;
    return r;
}

// 10b1bc70 regs: stack
DAGGRAPH* __fastcall DagCreateGraph(DAGNODECTOR nodeCtor, DAGEDGECTOR edgeCtor)
{
    DAGGRAPH* g = (DAGGRAPH*)getmem(7, 0x38);
    g->g.first = 0;
    g->g.last = 0;
    g->g.post_first = 0;
    g->g.dfo_first = 0;
    g->g.heap = 7;
    g->g.node_size = 0x44;
    g->g.edge_size = 0x18;
    g->g.node_free = 0;
    g->g.edge_free = 0;
    Dag_NodeCtor = 0;           // 14.00 stores 0: every caller passes 0, LTCG folded it
    Dag_EdgeCtor = 0;
    return g;
}

// 10b1bcc0 regs: g esi. Give every node and edge of the graph back to its free lists and empty it.
void __fastcall DagInitializeGraph(DAGGRAPH* g, int schedule)
{
    GRNODE* first = g->g.first;
    GRNODE* last = g->g.last;
    GRNODE* n;

    for (n = last; n != first; n = n->prev) {
        GREDGE* e;
        for (e = n->preds; e; e = e->next_pred) {
            // unlink the edge from its source's out-list and its sink's in-list
            GREDGE** pp = &e->src->succs;
            while (*pp && *pp != e)
                pp = &(*pp)->next_succ;
            *pp = e->next_succ;
            pp = &e->dst->preds;
            while (*pp && *pp != e)
                pp = &(*pp)->next_pred;
            *pp = e->next_pred;
            e->next_succ = g->g.edge_free;
            g->g.edge_free = e;
        }
    }
    {
        GRNODE* q;
        for (q = last; q != first; q = q->prev) {
            if (q->prev == 0) g->g.first = q->next; else q->prev->next = q->next;
            if (q->next == 0) g->g.last = q->prev; else q->next->prev = q->prev;
            q->next = g->g.node_free;
            g->g.node_free = q;
        }
    }
    if (first) {
        if (first->prev == 0) g->g.first = first->next; else first->prev->next = first->next;
        if (first->next == 0) g->g.last = first->prev; else first->next->prev = first->prev;
        first->next = g->g.node_free;
        g->g.node_free = first;
    }
    g->g.first = 0;
    g->g.last = 0;
    g->g.post_first = 0;
    g->g.dfo_first = 0;
    if (schedule != 0) {
        DagGetFuncUnitID = SchmdInstrFuncUnitID;
        DagGetLatency = SchmdDagLatency;
    } else {
        DagGetFuncUnitID = (int (__fastcall *)(TUPLE*))DagGetNoFuncUnit;
        DagGetLatency = DagGetNoLatency;
    }
}

// Add a tuple's use of a register leaf/symbol or memory reference to the right list (DagBuildGraph, uses).
// 10b1be00 regs: g eax. Builds the dependence graph of the tuples [first, end).
void __fastcall DagBuildGraph(DAGGRAPH* g, TUPLE* first, TUPLE* last)
{
    DAGNODE* entry;
    DAGNODE* exitn;
    TUPLE* t;

    DagGraph = g;
    DagDefSymListHead = 0;
    DagDefSymListTail = 0;
    DagUseSymListHead = 0;
    DagUseSymListTail = 0;
    Dag_LexicalOrder = 0;
    Dag_NodeCount = 0;
    Dag_EdgeCount = 0;

    entry = (DAGNODE*)GrAddNode(&g->g);
    entry->lex = (short)Dag_LexicalOrder++;
    entry->tup = 0;
    entry->latency = 0;
    entry->nsucc = 0;
    entry->npred = 0;
    entry->nctl = 0;
    entry->f20 = 0;
    if (Dag_NodeCtor)
        Dag_NodeCtor(entry);
    Dag_NodeCount++;
    entry->flags |= 0x20;               // a control point
    Dag_LastVolatileRef = 0;
    Dag_ControlPoint = entry;
    Dag_Entry = entry;

    for (t = first; t != last->u.h.next; t = t->u.h.next) {
        DAGNODE* n = DagCreateNode(t);

        switch (t->u.h.kind) {
        case TK_RETURN: case TK_BRANCH: case TK_SWITCH: case TK_EHINSTR:
        case TK_ENTRY: case TK_EXIT: case TK_BLOCK: case TK_LABEL:
            if (t->u.h.kind == TK_EHINSTR && t->u.h.opcode == 0x2f1)
                break;
            if (t->u.h.opcode != 0x2d9)
                DagMakeControlPoint(n, 0);
            break;
        case TK_PRAGMA:
            if (t->u.h.opcode != 0x300 || TupIsAnnotation(t))
                DagMakeControlPoint(n, 0);
            break;
        case TK_TUPLIST:
            DagMakeControlPoint(n, 0);
            break;
        }

        if (t->u.h.opcode == 0x298 || t->u.h.opcode == 0x9c || t->u.h.opcode == 0xb2) {
            DagMakeControlPoint(n, 0);
        } else if (t->u.h.iflags & 1) {
            TUPLE* l;
            unsigned vol = 0;

            if (!SchmdNeedToCheckTrueDep(t)) {
                DagMakeAntiOutputDeps(n, t, last);
            } else {
                DagMakeTrueDeps(n, t);
                DagMakeAntiOutputDeps(n, t, last);
            }
            if (t->u.h.kind == TK_CALL) {
                DagMakeControlPoint(n, 0);
            } else {
                switch (t->u.h.opcode) {
                case 7: case 0x8e: case 0xad: case 0xe5: case 0x2bd:
                    DagMakeControlPoint(n, 0);
                }
            }

            // uses
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                switch (l->u.h.kind) {
                case TK_REG:
                    if (l->u.reg.reg && l->u.reg.reg->kind != SK_GR) {
                        DagAddSymRef(l->u.reg.reg, n);
                        break;
                    }
                    // fall into the symbol case
                case TK_SYM: {
                    SYM* s;
                    vol |= (l->u.leaf.lflags >> 6) & 1;
                    s = l->u.reg.sym;
                    if ((s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TMP) && !(s->fl5 & 2)
                        && (!PostStackPack || !StkIsOverlayedWithAddrTakenSyms(s))) {
                        DagAddSymRef(s, n);
                        break;
                    }
                }
                    // fall into the memory reference case
                case TK_INDIR:
                    vol |= (l->u.leaf.lflags >> 6) & 1;
                    // a points-at set joins here: its volatile bit is not counted
                case TK_SYMSET: {
                    DAGREF* r;
                    r = DagNewRef(&DagFreeTupList);
                    r->node = n;
                    r->leaf = l;
                    r->next = DagUseTupListHead;
                    DagUseTupListHead = r;
                    if (DagUseTupListTail == 0)
                        DagUseTupListTail = r;
                    break;
                }
                case TK_REGSET:
                    DagAddRegsetRef((SBV*)l->u.set.value, n);
                    break;
                case TK_DATAADDR: case TK_CODEADDR: case TK_EA: case TK_ICONST: case 8: case TK_FCONST:
                    break;
                default:
                    __assume(0);
                }
            }
            // defs
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                switch (l->u.h.kind) {
                case TK_REG:
                    if (l->u.reg.reg && l->u.reg.reg->kind != SK_GR) {
                        DagAddSymDef(l->u.reg.reg, n);
                        break;
                    }
                    // fall into the symbol case
                case TK_SYM: {
                    SYM* s = l->u.reg.sym;
                    vol |= (l->u.leaf.lflags >> 6) & 1;
                    if ((s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TMP) && !(s->fl5 & 2)) {
                        int ok = 1;
                        if (PostStackPack) {
                            SYMLIST* o;
                            for (o = StkGetOverlayedSyms(s); o; o = o->next)
                                if (o->sym->fl5 & 2) { ok = 0; break; }
                        }
                        if (ok) {
                            DagAddSymDef(s, n);
                            break;
                        }
                    }
                }
                    // fall into the memory reference case
                case TK_INDIR:
                    vol |= (l->u.leaf.lflags >> 6) & 1;
                    // a points-at set joins here: its volatile bit is not counted
                case TK_SYMSET: {
                    DAGREF* r;
                    r = DagNewRef(&DagFreeTupList);
                    r->node = n;
                    r->leaf = l;
                    r->next = DagDefTupListHead;
                    DagDefTupListHead = r;
                    if (DagDefTupListTail == 0)
                        DagDefTupListTail = r;
                    break;
                }
                case TK_REGSET:
                    DagAddRegsetDef((SBV*)l->u.set.value, n);
                    break;
                case TK_DATAADDR: case TK_CODEADDR: case TK_EA: case TK_ICONST: case 8: case TK_FCONST:
                    break;
                default:
                    __assume(0);
                }
            }

            // a write of the EH state variable is a control point
            l = t->u.instr.dst;
            if (l && l->u.h.kind == TK_SYM) {
                SYM* base = l->u.sym.u.sym->base;
                if ((Function->flags & (FUNCF_CXXEH | FUNCF_EH20)) && !(Module->flags44c & 0x8000)) {
                    if (base == (SYM*)GEH_rec)
                        DagMakeControlPoint(n, 0);
                } else if ((Function->entry->flags & 0x1000) && base == (SYM*)SEH_rec) {
                    DagMakeControlPoint(n, 0);
                }
            }

            if (n->n.preds == 0)
                DagMakeDep(Dag_ControlPoint, n, DEP_CONTROL);

            if (vol) {
                if (Dag_LastVolatileRef)
                    DagOrUpdDepBothInl(Dag_LastVolatileRef, n, DEP_VOLATILE);
                Dag_LastVolatileRef = n;
            }
        }
    }

    exitn = (DAGNODE*)GrAddNode(&DagGraph->g);
    exitn->lex = (short)Dag_LexicalOrder++;
    exitn->tup = 0;
    exitn->latency = 0;
    exitn->nsucc = 0;
    exitn->npred = 0;
    exitn->nctl = 0;
    exitn->f20 = 0;
    if (Dag_NodeCtor)
        Dag_NodeCtor(exitn);
    Dag_NodeCount++;
    Dag_Exit = exitn;
    DagMakeControlPoint(exitn, 0);
    DagGraph->g.first = &Dag_Entry->n;
    DagGraph->g.last = &Dag_Exit->n;
    DagGraph->nnodes = Dag_NodeCount;
    DagGraph->nedges = Dag_EdgeCount;
}

// 10b1c3f0 regs: n eax, t ebp. True (flow) dependences of the instruction's sources.
void __fastcall DagMakeTrueDeps(DAGNODE* n, TUPLE* t)
{
    TUPLE* l;
    for (l = t->u.instr.src; l; l = l->u.h.next) {
        switch (l->u.h.kind) {
        case TK_REG:
            if (l->u.reg.reg && l->u.reg.reg->kind != SK_GR) {
                DagChkSymDefs(l->u.reg.reg, n, DEP_TRUE, t);
                break;
            }
            // fall into the symbol case
        case TK_SYM: {
            SYM* s = l->u.reg.sym;
            if ((s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TMP) && !(s->fl5 & 2)
                && (!PostStackPack || !StkIsOverlayedWithAddrTakenSyms(s))) {
                DagChkSymDefs(s, n, DEP_SYMOUT, t);
                break;
            }
        }
            // fall into the memory reference case
        case TK_INDIR:
        case TK_SYMSET:
            DagChkMemrefDefs(l, n, DEP_SYMOUT, t);
            break;
        case TK_REGSET:
            DagChkRegsetDefs((SBV*)l->u.set.value, n, DEP_TRUE, t);
            break;
        case TK_DATAADDR: case TK_CODEADDR: case TK_EA: case TK_ICONST: case TK_8: case TK_FCONST:
            break;
        default: __assume(0);
        }
    }
}

// 10b1c4d0 regs: n edi, t esi (via ebp). Anti and output dependences of the instruction's destinations.
void __fastcall DagMakeAntiOutputDeps(DAGNODE* n, TUPLE* t, TUPLE* last)
{
    TUPLE* l;
    for (l = t->u.instr.dst; l; l = l->u.h.next) {
        switch (l->u.h.kind) {
        case TK_REG:
            if (l->u.reg.reg && l->u.reg.reg->kind != SK_GR) {
                if (!SchmdPseudoCCDef(l, last, t))
                    DagChkSymDefs(l->u.reg.reg, n, DEP_OUTPUT, t);
                DagChkSymRefs(l->u.reg.reg, n, DEP_ANTI, t);
                break;
            }
            // fall into the symbol case
        case TK_SYM: {
            SYM* s = l->u.reg.sym;
            if ((s->kind == SK_AUTO || s->kind == SK_PARAM || s->kind == SK_TMP) && !(s->fl5 & 2)
                && (!PostStackPack || !StkIsOverlayedWithAddrTakenSyms(s))) {
                DagChkSymDefs(s, n, DEP_MEMOUT, t);
                DagChkSymRefs(l->u.reg.sym, n, DEP_MEMANTI, t);
                break;
            }
        }
            // fall into the memory reference case
        case TK_INDIR:
        case TK_SYMSET:
            DagChkMemrefDefs(l, n, DEP_MEMOUT, t);
            DagChkMemrefRefs(l, n, DEP_MEMANTI, t);
            break;
        case TK_REGSET:
            DagChkRegsetDefs((SBV*)l->u.set.value, n, DEP_OUTPUT, t);
            DagChkRegsetRefs((SBV*)l->u.set.value, n, DEP_ANTI, t);
            break;
        case TK_DATAADDR: case TK_CODEADDR: case TK_EA: case TK_ICONST: case TK_8: case TK_FCONST:
            break;
        default: __assume(0);
        }
    }
}

// 10b1c5f0 regs: none. Return both symbol lists to the free list.
__declspec(noinline) void __fastcall DagFreeSymbolLists(void)
{
    DAGREF* defhead = DagDefSymListHead;
    DAGREF* free = DagFreeSymList;
    DAGREF* r = DagUseSymListHead;
    while (r) {
        DAGREF* next = r->next;
        r->next = free;
        free = r;
        r = next;
    }
    DagFreeSymList = free;
    DagUseSymListHead = 0;
    r = defhead;
    while (r) {
        DAGREF* next = r->next;
        r->next = DagFreeSymList;
        DagFreeSymList = r;
        r = next;
    }
    DagDefSymListHead = 0;
}

// 10b1c650 regs: t ebp. A node for the tuple: operand classes, functional unit and latency.
DAGNODE* __fastcall DagCreateNode(TUPLE* t)
{
    DAGNODE* n = (DAGNODE*)GrAddNode(&DagGraph->g);
    n->lex = (short)Dag_LexicalOrder++;
    n->tup = t;
    if (t == 0 || !(t->u.h.iflags & 1)) {
        n->latency = 0;
    } else {
        TUPLE* l;
        int found = 0;
        for (l = t->u.instr.src; l; l = l->u.h.next)
            if (l->u.h.kind == TK_INDIR || l->u.h.kind == TK_SYM) { found = 1; break; }
        n->flags = (u8)((n->flags & ~4) | (found << 2));
        found = 0;
        for (l = t->u.instr.dst; l; l = l->u.h.next)
            if (l->u.h.kind == TK_INDIR || l->u.h.kind == TK_SYM) { found = 1; break; }
        n->flags = (u8)((n->flags & ~8) | (found << 3));
        n->func_unit = (short)DagGetFuncUnitID(t);
        n->latency = (u8)DagGetLatency(n);
        n->flags &= ~0x10;
    }
    n->nsucc = 0;
    n->npred = 0;
    n->nctl = 0;
    n->f20 = 0;
    if (Dag_NodeCtor)
        Dag_NodeCtor(n);
    Dag_NodeCount++;
    return n;
}

// 10b1c740 regs: dst eax, src ecx. Add the dependence src -> dst.
DAGEDGE* __fastcall DagMakeDep(DAGNODE* src, DAGNODE* dst, unsigned kind)
{
    DAGEDGE* e = (DAGEDGE*)GrAddEdge2(&DagGraph->g, &src->n, &dst->n);
    e->f16 &= 0xa0;
    Dag_EdgeCount++;
    e->kind = kind;
    e->f14 = 0;
    src->nsucc++;
    dst->npred++;
    if (Dag_EdgeCtor)
        Dag_EdgeCtor(src, dst, e, kind);
    return e;
}

// DagMakeDep's body, inlined at the sites where c2 inlined it.
__forceinline static DAGEDGE* DagMakeDepInl(DAGNODE* src, DAGNODE* dst, unsigned kind)
{
    DAGEDGE* e = (DAGEDGE*)GrAddEdge2(&DagGraph->g, &src->n, &dst->n);
    e->f16 &= 0xa0;
    Dag_EdgeCount++;
    e->kind = kind;
    e->f14 = 0;
    src->nsucc++;
    dst->npred++;
    if (Dag_EdgeCtor)
        Dag_EdgeCtor(src, dst, e, kind);
    return e;
}

// DagMakeOrUpdateDep with the edge search and DagMakeDep both inlined.
__forceinline static void DagOrUpdDepBothInl(DAGNODE* src, DAGNODE* dst, unsigned kind)
{
    DAGEDGE* e = DagFindDep(src, dst);
    if (e) {
        e->kind |= kind;
        return;
    }
    DagMakeDepInl(src, dst, kind);
}

// Search inlined, but the edge itself made by the out-of-line DagMakeDep (c2's shape in DagChkSymDefs / DagChkMemrefDefs).
__forceinline static DAGEDGE* DagFindDepInl(DAGNODE* src, DAGNODE* dst)
{
    GREDGE* e = dst->n.preds;
    while (e) {
        if (e->src == &src->n)
            break;
        e = e->next_pred;
    }
    return (DAGEDGE*)e;
}
__forceinline static void DagMakeOrUpdateDepSearchInl(DAGNODE* src, DAGNODE* dst, unsigned kind)
{
    DAGEDGE* e = DagFindDepInl(src, dst);
    if (e) {
        e->kind |= kind;
        return;
    }
    DagMakeDep(src, dst, kind);
}

// 10b1c790 regs: e eax
void __fastcall DagRemoveDep(DAGEDGE* e)
{
    ((DAGNODE*)e->e.src)->nsucc--;
    ((DAGNODE*)e->e.dst)->npred--;
    if (e->f16 & 0x1f)
        ((DAGNODE*)e->e.dst)->nctl--;
    GrDeleteEdge(&DagGraph->g, &e->e);
    Dag_EdgeCount--;
}

// 10b1c7d0 regs: src ecx, dst eax, kind esi. Add kind bits to the dependence src -> dst, making it if needed.
NOINL
void __fastcall DagMakeOrUpdateDep(DAGNODE* src, DAGNODE* dst, unsigned kind)
{
    GREDGE* e = dst->n.preds;
    while (e) {
        if (e->src == &src->n)
            break;
        e = e->next_pred;
    }
    if (e) {
        ((DAGEDGE*)e)->kind |= kind;
        return;
    }
    DagMakeDep(src, dst, kind);
}
INL

// 10b1c800 regs: n eax. Make n a control point: every sink of the previous control point onward gets an edge
// into n, and the symbol and memory-reference lists start over.
void __fastcall DagMakeControlPoint(DAGNODE* n, int unused)
{
    GRNODE* p;
    for (p = &Dag_ControlPoint->n; p; p = p->next) {
        if (p->succs == 0 && p != &n->n)
            DagMakeDep((DAGNODE*)p, n, DEP_CONTROL);
    }
    if (n->tup && n->tup->u.h.kind == TK_LABEL && Dag_ControlPoint->tup
        && Dag_ControlPoint->tup->u.h.kind == TK_LABEL) {
        DagMakeOrUpdateDepSearchInl(Dag_ControlPoint, n, DEP_CONTROL);
    }
    n->flags |= 0x20;
    Dag_ControlPoint = n;
    DagFreeSymbolLists();
    if (DagUseTupListHead) {
        DagUseTupListTail->next = DagFreeTupList;
        DagFreeTupList = DagUseTupListHead;
    }
    DagUseTupListTail = 0;
    DagUseTupListHead = 0;
    if (DagDefTupListHead) {
        DagDefTupListTail->next = DagFreeTupList;
        DagFreeTupList = DagDefTupListHead;
    }
    DagDefTupListHead = 0;
    DagDefTupListTail = 0;
}

// 10b1c920 regs: n eax. Order n after the closest earlier control point.
void __fastcall DagMakeBackwardControlDep(DAGNODE* n)
{
    GRNODE* p = n->n.prev;
    while (1) {
        if (p == 0)
            ICE(0x3e9);
        if (((DAGNODE*)p)->flags & 0x20)
            break;
        p = p->prev;
    }
    DagOrUpdDepBothInl((DAGNODE*)p, n, DEP_CONTROL);
}

// 10b1c9c0 regs: n eax. Order the closest later control point after n.
void __fastcall DagMakeForwardControlDep(DAGNODE* n)
{
    GRNODE* p = n->n.next;
    while (1) {
        if (p == 0)
            ICE(0x3fa);
        if (((DAGNODE*)p)->flags & 0x20)
            break;
        p = p->next;
    }
    DagOrUpdDepBothInl(n, (DAGNODE*)p, DEP_CONTROL);
}

// 10b1ca60 regs: stack
void __fastcall DagAddSymRef(SYM* sym, DAGNODE* n)
{
    DAGREF* r = DagNewRef(&DagFreeSymList);
    DAGREF** head = &DagUseSymListHead;
    r->next = *head;
    *head = r;
    r->node = n;
    r->sym = sym;
}

// 10b1cab0 regs: stack
void __fastcall DagAddSymDef(SYM* sym, DAGNODE* n)
{
    DAGREF* r = DagNewRef(&DagFreeSymList);
    DAGREF** head = &DagDefSymListHead;
    r->next = *head;
    *head = r;
    r->node = n;
    r->sym = sym;
}

// 10b1cb00 regs: set eax. Every register of the set is used by n.
void __fastcall DagAddRegsetRef(SBV* set, DAGNODE* n)
{
    unsigned b;
    for (b = SbvNext(set); b != 0xffffffff; b = SbvNextInl(0)) {
        DAGREF* r = DagNewRef(&DagFreeSymList);
        r->next = DagUseSymListHead;
        DagUseSymListHead = r;
        r->node = n;
        r->sym = &RegSym[b];
    }
}

// 10b1cc10 regs: set eax. Every register of the set is defined by n.
void __fastcall DagAddRegsetDef(SBV* set, DAGNODE* n)
{
    unsigned b;
    for (b = SbvNext(set); b != 0xffffffff; b = SbvNextInl(0)) {
        DAGREF* r = DagNewRef(&DagFreeSymList);
        r->next = DagDefSymListHead;
        DagDefSymListHead = r;
        r->node = n;
        r->sym = &RegSym[b];
    }
}

// 10b1cd20 regs: sym eax, n ebx. A def of sym after earlier uses: dependence use -> n of the given kind.
void __fastcall DagChkSymRefs(SYM* sym, DAGNODE* n, unsigned kind, TUPLE* t)
{
    DAGREF* r;
    for (r = DagUseSymListHead; r; r = r->next) {
        if (ItfSymsPartialInterf(r->sym, sym))
            DagOrUpdDepBothInl(r->node, n, kind);
    }
}

// 10b1cdd0 regs: sym eax, n ebx. A use or def of sym after earlier defs: dependence def -> n of the given kind,
// with the stall the dependence carries (DAGEDGE.f14).
NOINL
void __fastcall DagChkSymDefs(SYM* sym, DAGNODE* n, unsigned kind, TUPLE* t)
{
    DAGREF* r;
    for (r = DagDefSymListHead; r; r = r->next) {
        if (ItfSymsPartialInterf(r->sym, sym)) {
            DAGNODE* src = r->node;
            DAGEDGE* e;
            if (kind == DEP_TRUE) {
                int stall, total;
                e = DagFindDepInl(src, n);
                if (e)
                    e->kind |= DEP_TRUE;
                else
                    e = DagMakeDep(src, n, DEP_TRUE);
                stall = (r->sym->size < sym->size) ? SchDefStall[SchPId] : 0;
                total = ((DAGNODE*)e->e.src)->latency + stall;
                if (((DAGNODE*)e->e.src)->tup->u.h.opcode == 0x294)
                    e->f14 = 0;
                else if (e->f14 < total)
                    e->f14 = (short)total;
            } else if (kind == DEP_OUTPUT) {
                e = DagFindDepInl(src, n);
                if (e)
                    e->kind |= DEP_OUTPUT;
                else
                    e = DagMakeDep(src, n, DEP_OUTPUT);
                SchmdAdjustRegOutputDepStall(sym, e);
                if (sym->base == &RegSym[117])      // 0x10d0cb50
                    continue;
            } else if (kind == DEP_SYMOUT) {
                e = DagFindDepInl(src, n);
                if (e)
                    e->kind |= DEP_SYMOUT;
                else
                    e = DagMakeDep(src, n, DEP_SYMOUT);
                e->f14 = 1;
            } else {
                DagMakeOrUpdateDepSearchInl(src, n, kind);
            }
            if (sym->ty == 0x9000 || sym->ty == 0xb000) {
                if (t->u.h.kind == TK_BRANCH || t->u.h.kind == TK_RETURN)
                    return;
            }
            if (ItfSymsTotalInterf(r->sym, sym))
                return;
        }
    }
}
INL

// 10b1cf60 regs: set eax. DagChkSymDefs for every register of the set.
void __fastcall DagChkRegsetDefs(SBV* set, DAGNODE* n, unsigned kind, TUPLE* t)
{
    unsigned b;
    for (b = SbvNext(set); b != 0xffffffff; b = SbvNextInl(0))
        DagChkSymDefs(&RegSym[b], n, kind, t);
}

// 10b1d030 regs: set eax. DagChkSymRefs for every register of the set.
NOINL
void __fastcall DagChkRegsetRefs(SBV* set, DAGNODE* n, unsigned kind, TUPLE* t)
{
    TUPLE** pt = &t;
    unsigned b;
    for (b = SbvNext(set); b != 0xffffffff; b = SbvNextInl(0))
        DagChkSymRefs(&RegSym[b], n, kind, *pt);
}
INL

#define LEAF_IS_MEMKIND(t)  ((1 << ((t)->u.h.kind & 0x1f)) & TK_VOLMASK)
#define LEAF_VOL(t)         (((t)->u.leaf.lflags & 0x40) != 0)

// Does any operand of the earlier instruction node `e` carry a volatile reference (srcs, then their dst lists)?
static int DagInstrSrcsVolatile(TUPLE* tup)
{
    TUPLE* s;
    for (s = tup->u.instr.src; s; s = s->u.h.next) {
        if (!LEAF_IS_MEMKIND(s)) {
            if (s->u.h.iflags & 1) {
                TUPLE* u;
                if (TupHasVolatileSrc(s))
                    return 1;
                for (u = s->u.instr.dst; u; u = u->u.h.next)
                    if (TupHasVolatile(u))
                        return 1;
            }
        } else if (LEAF_VOL(s))
            return 1;
    }
    return 0;
}

// 10b1d0f0 regs: leaf (stack), n ebx. A def of leaf after earlier memory uses: dependence use -> n of `kind`
// when the references may overlap.
void __fastcall DagChkMemrefRefs(TUPLE* leaf, DAGNODE* n, unsigned kind, TUPLE* t)
{
    DAGREF* r;
    for (r = DagUseTupListHead; r; r = r->next) {
        TUPLE* rl = r->leaf;
        int dep = 0;
        if (!(leaf->u.leaf.lflags2 & 8) || (rl->u.h.kind == TK_INDIR && rl->u.mem.pas == 3)) {
            if (rl->u.h.kind == TK_SYMSET && LEAF_VOL(rl) && (leaf->u.h.kind != TK_SYMSET || !LEAF_VOL(leaf))) {
                dep = DagInstrSrcsVolatile(r->node->tup) && ItfPartialInterf(rl, leaf);
            } else if (leaf->u.h.kind == TK_SYMSET && LEAF_VOL(leaf)
                       && (rl->u.h.kind != TK_SYMSET || !LEAF_VOL(rl))) {
                TUPLE* s;
                for (s = t->u.instr.dst; s; s = s->u.h.next) {
                    if (!LEAF_IS_MEMKIND(s)) {
                        if (s->u.h.iflags & 1) {
                            TUPLE* u;
                            for (u = s->u.instr.src; u; u = u->u.h.next)
                                if (TupHasVolatile(u)) { dep = 1; break; }
                            if (!dep && TupHasVolatileDst(s))
                                dep = 1;
                        }
                    } else if (LEAF_VOL(s))
                        dep = 1;
                    if (dep)
                        break;
                }
                if (dep)
                    dep = ItfPartialInterf(rl, leaf) != 0;
            } else {
                dep = ItfPartialInterf(rl, leaf) != 0;
            }
        } else {
            dep = 1;
        }
        if (dep)
            DagOrUpdDepBothInl(r->node, n, DEP_MEMANTI);
    }
}

// 10b1d2d0 regs: leaf (stack), n ebx. A use or def of leaf after earlier memory defs: dependence def -> n of
// `kind` when the references may overlap.
NOINL
void __fastcall DagChkMemrefDefs(TUPLE* leaf, DAGNODE* n, unsigned kind, TUPLE* t)
{
    DAGREF* r = DagDefTupListHead;
    if (r == 0)
        return;
    do {
        TUPLE* rl;
        if (leaf->u.h.kind == TK_INDIR && leaf->u.mem.pas == 2)
            return;
        if (leaf->u.h.kind == TK_SYM) {
            rl = r->leaf;
            if (rl->u.h.kind == TK_SYMSET && LEAF_VOL(rl)) {
                if (DagInstrSrcsVolatile(r->node->tup) && ItfTotalInterf(rl, leaf)) {
                    DagMakeOrUpdateDepSearchInl(r->node, n, kind);
                    return;
                }
            } else if (ItfTotalInterf(rl, leaf)) {
                DagMakeOrUpdateDepSearchInl(r->node, n, kind);
                return;
            }
        }
        rl = r->leaf;
        if (!(rl->u.leaf.lflags2 & 8) || (leaf->u.h.kind == TK_INDIR && leaf->u.mem.pas == 3)) {
            int interf;
            if (rl->u.h.kind == TK_SYMSET && LEAF_VOL(rl) && (leaf->u.h.kind != TK_SYMSET || !LEAF_VOL(leaf)))
                interf = DagInstrSrcsVolatile(r->node->tup);
            else
                interf = leaf->u.h.kind != TK_SYMSET || !LEAF_VOL(leaf)
                         || (rl->u.h.kind == TK_SYMSET && LEAF_VOL(rl)) || TupHasVolatileDst(t);
            if (interf && ItfPartialInterf(rl, leaf))
                DagMakeOrUpdateDepSearchInl(r->node, n, kind);
        } else {
            DagMakeOrUpdateDepSearchInl(r->node, n, kind);
        }
        r = r->next;
    } while (r);
}
INL

// 10b1d500: the three are one folded stub (xor eax,eax; ret 4)
int __fastcall DagGetNoFuncUnit(DAGNODE* n) { return 0; }
int __fastcall DagGetNoLatency(DAGNODE* n) { return 0; }
int __fastcall LiMdWvmPrintSegEnd(DAGNODE* n) { return 0; }
