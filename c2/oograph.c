// c2.dll oograph.obj (F:\SP\vctools\compiler\utc\src\P2\oograph.cpp): the managed-code inheritance graph. For
// /clr modules c2 builds a graph of every type (typedef / typeref / typespec token) of the metadata scope with an
// edge per base class, and answers queries about it (is token A an ancestor of B, does the type have a static
// constructor, might it be remoted, is it System.Void / a value type). First draft; status in oograph.md.
#include "c2.h"
#include <wchar.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4102)
#define ICE_FILE C2_SRCDIR L"oograph.cpp"

IL_CHK(OONODE, sizeof(OONODE) == 0x38);

IL_CHK(OOGRAPH, sizeof(OOGRAPH) == 0x3c);
#define OO_BUCKETS 1000

#define MODULE_METASCOPE(m) ((OOSCOPE*)((char*)(m) + 0x2dc))     // MODULE.metaView (0x2dc), the scope itself
#define MODULE_IMD(m)       (*(IMDI**)((char*)(m) + 0x2f4))
#define MODULE_OOGRAPH(m)   (*(OOHASH**)((char*)(m) + 0x310))

#define MD_ENUMTYPEDEFS(i)  ((PFN_ENUM)(i)->vt[6])
#define MD_ENUMTYPEREFS(i)  ((PFN_ENUM)(i)->vt[8])
#define MD_ENUMTYPESPECS(i) ((PFN_ENUM)(i)->vt[50])
#define MD_CLOSEENUM(i)     ((PFN_CLOSEENUM)(i)->vt[3])
#define MD_GETTYPEDEFPROPS(i) ((PFN_TYPEDEFPROPS)(i)->vt[12])
#define MD_GETTYPESPEC(i)   ((PFN_TYPESPEC)(i)->vt[44])

static OONODE* __fastcall ooAddTypeFull(OOHASH* h, OOSCOPE* scope, unsigned token);   // 0x10c05090
static void __fastcall ooFixRoots(OOGRAPH* g);                              // 0x10c04c70
static void __declspec(noinline) __fastcall ooPropagateFlags(OONODE* n, int hasCCtor, int mightRemote);   // 0x10c04f20

// the node of a token, or 0
#define OO_FIND(h, tok, n) \
    for ((n) = (h)->bucket[(tok) % OO_BUCKETS]; (n) != 0 && (n)->token != (tok); (n) = (n)->hashNext) ;

// a node/edge from the graph's free lists (as graph.obj's allocators, inlined here)
__forceinline static void* OoAllocNode(GRAPH* g)
{
    GRNODE* n = g->node_free;
    if (n == 0)
        return getmem(g->heap, g->node_size);
    g->node_free = *(GRNODE**)n;
    memset(n, 0, g->node_size);
    return n;
}
__forceinline static GREDGE* OoAllocEdge(GRAPH* g)
{
    GREDGE* e = g->edge_free;
    if (e == 0)
        return (GREDGE*)getmem(g->heap, g->edge_size);
    g->edge_free = e->next_succ;
    return e;
}
// edge from -> to
__forceinline static void OoLink(GRAPH* g, GRNODE* from, GRNODE* to)
{
    GREDGE* e = OoAllocEdge(g);
    e->next_succ = from->succs;
    e->next_pred = to->preds;
    e->src = from;
    e->dst = to;
    from->succs = e;
    to->preds = e;
}
// unlink edge e from its source's succs and its target's preds, onto the free list
__forceinline static void OoUnlink(GRAPH* g, GREDGE* e)
{
    GREDGE** pp = &e->src->succs;
    while (*pp != 0 && *pp != e)
        pp = &(*pp)->next_succ;
    *pp = e->next_succ;
    pp = &e->dst->preds;
    while (*pp != 0 && *pp != e)
        pp = &(*pp)->next_pred;
    *pp = e->next_pred;
    e->next_succ = g->edge_free;
    g->edge_free = e;
}

// 10c047d0: enumerate every typeref, typedef and typespec of the module's metadata scope into the graph
void __fastcall ooBuildInheritanceGraph(MODULE* m)
{
    OOSCOPE* scope = MODULE_METASCOPE(m);
    IMDI* imd = MODULE_IMD(m);
    struct ASSEMBLY { char f00[0xc]; int f0c; char f10[0x38]; struct ASSEMBLY* next; } *a;
    OOHASH* h;
    unsigned long henum;
    unsigned long cnt;
    unsigned toks[20];
    unsigned long i;

    for (a = (struct ASSEMBLY*)AssemblyList; a != 0; a = a->next)
        a->f0c = 0;
    h = ooCreateGraph();
    MODULE_OOGRAPH(m) = h;
    ooAddTypeFull(h, scope, 0x2000000);
    ooAddTypeFull(h, scope, 0x2000001);

    henum = 0;
    if (MD_ENUMTYPEREFS(imd)(imd, &henum, toks, 20, &cnt) < 0)
        ICE(0x72);
    for (;;) {
        if (cnt == 0)
            break;
        for (i = 0; i < cnt; i++)
            ooAddTypeFull(h, scope, toks[i]);
        if (MD_ENUMTYPEREFS(imd)(imd, &henum, toks, 20, &cnt) < 0)
            ICE(0x78);
    }
    MD_CLOSEENUM(imd)(imd, henum);

    henum = 0;
    if (MD_ENUMTYPEDEFS(imd)(imd, &henum, toks, 20, &cnt) < 0)
        ICE(0x7f);
    for (;;) {
        if (cnt == 0)
            break;
        for (i = 0; i < cnt; i++)
            ooAddTypeFull(h, scope, toks[i]);
        if (MD_ENUMTYPEDEFS(imd)(imd, &henum, toks, 20, &cnt) < 0)
            ICE(0x85);
    }
    MD_CLOSEENUM(imd)(imd, henum);

    henum = 0;
    if (MD_ENUMTYPESPECS(imd)(imd, &henum, toks, 20, &cnt) < 0)
        ICE(0x8c);
    for (;;) {
        if (cnt == 0)
            break;
        for (i = 0; i < cnt; i++)
            ooAddTypeFull(h, scope, toks[i]);
        if (MD_ENUMTYPESPECS(imd)(imd, &henum, toks, 20, &cnt) < 0)
            ICE(0x92);
    }
    MD_CLOSEENUM(imd)(imd, henum);

    ooFixRoots(h->graph);
    ooPropagateFlags(h->graph->root, 0, 0);
}

// 10c04a70 regs: h ebx, a esi, b edi: is a on the first-base chain above b?
int __fastcall ooIsAncestorToken(OOHASH* h, unsigned a, unsigned b)
{
    OONODE *na, *nb;
    GREDGE* e;
    OO_FIND(h, a, na);
    OO_FIND(h, b, nb);
    e = nb->n.preds;
    for (;;) {
        if (e == 0)
            return 0;
        if (e->src == &na->n)
            break;
        e = e->src->preds;
    }
    return 1;
}

// 10c04af0 regs: tok ecx, h stack
int __fastcall ooTypeHasCCtor(OOHASH* h, unsigned tok)
{
    OONODE* n;
    OO_FIND(h, tok, n);
    return n->fl & 1;
}

// 10c04b30: typespecs (0x1b......) have no shortcut
int __fastcall ooTypeHasShortcut(OOHASH* h, unsigned tok, unsigned* etype)
{
    OONODE* n;
    if ((tok & 0xff000000) != 0x1b000000) {
        OO_FIND(h, tok, n);
        if (n->fl & 4) {
            *etype = n->etype;
            return 1;
        }
    }
    return 0;
}

// 10c04b90
int __fastcall ooTypeMightRemote(OOHASH* h, unsigned tok)
{
    OONODE* n;
    OO_FIND(h, tok, n);
    return n->fl >> 3 & 1;
}

// 10c04bd0
int __fastcall ooTypeIsVoid(OOHASH* h, unsigned tok)
{
    OONODE* n;
    if ((tok & 0xff000000) != 0x1b000000) {
        OO_FIND(h, tok, n);
        if ((n->fl & 4) && n->etype == 1)
            return 1;
    }
    return 0;
}

// 10c04c30
int __fastcall ooTypeIsValueType(OOHASH* h, unsigned tok)
{
    OONODE* n;
    OO_FIND(h, tok, n);
    return n->fl >> 1 & 1;
}

// 10c04c70 (static, no index name): make System.ValueType a child of System.Object and re-parent: every node that
// was a direct child of the root and is System.ValueType keeps that role; the other root children that are
// value types move under it. Creates the System.Object / System.ValueType nodes when the metadata lacks them.
// @ 0x10c04c70 ooFixRoots
static void __fastcall ooFixRoots(OOGRAPH* g)
{
    GREDGE *e, *next;
    OONODE *obj = 0, *vt = 0, *c;

    for (e = g->root->n.succs; e != 0; e = next) {
        next = e->next_succ;
        c = (OONODE*)e->dst;
        if (wcscmp(c->name, L"System.ValueType") == 0) {
            OoUnlink(&g->g, e);                 // detach it from the root; re-attached below
            vt = c;
        } else if (wcscmp(c->name, L"System.Object") == 0) {
            obj = c;
        }
    }
    if (obj != 0) {
        obj->fl &= ~3u;
    } else {
        obj = (OONODE*)GrInsertNode(&g->g, 0);
        obj->fl &= ~3u;
        obj->token = 0;
        obj->name = L"System.Object";
        OoLink(&g->g, &g->root->n, &obj->n);
    }
    if (vt == 0) {
        vt = (OONODE*)GrInsertNode(&g->g, 0);
        vt->token = 0;
        vt->name = L"System.ValueType";
    }
    vt->fl = (vt->fl & ~1u) | 2;
    OoLink(&g->g, &obj->n, &vt->n);
    for (e = g->root->n.succs; e != 0; e = next) {
        c = (OONODE*)e->dst;
        next = e->next_succ;
        if (!(c->fl & 2)) {
            if (c != obj && c != vt)
                c->fl |= 9;                     // root-level reference types: has cctor + might remote
        } else {
            OoUnlink(&g->g, e);                 // value types hang under System.ValueType
            OoLink(&g->g, &vt->n, &c->n);
        }
    }
}

// 10c04f20 (static): flags flow down to derived types: bit 0 (has cctor) and bit 3 (might remote)
// @ 0x10c04f20 ooPropagateFlags
static void __declspec(noinline) __fastcall ooPropagateFlags(OONODE* n, int hasCCtor, int mightRemote)
{
    GREDGE* e;
    for (e = n->n.succs; e != 0; e = e->next_succ) {
        OONODE* c = (OONODE*)e->dst;
        unsigned b0 = hasCCtor == 0 ? (c->fl & 1) : 1;
        c->fl = (c->fl & ~1u) | b0;
        {
            unsigned b3 = mightRemote == 0 ? (c->fl >> 3 & 1) : 1;
            c->fl = (c->fl & ~8u) | (b3 << 3);
        }
        ooPropagateFlags(c, c->fl & 1, c->fl >> 3 & 1);
    }
}

// 10c04fa0: the parent token of a generic-instance typespec. Returns 0 when the parent is a typedef/typeref
// (usable), 1 when the spec is not a generic instance or has no such parent, negative on COM failure.
#pragma optimize("y", off)
long __fastcall ooParentFromTypeSpec(IMDI* imd, unsigned token, unsigned long* flagsOut, unsigned* parent)
{
    const unsigned char* sig;
    unsigned long cb;
    unsigned long off = 0;
    unsigned kind;

    MD_GETTYPESPEC(imd)(imd, token, &sig, &cb);
    if (IMetaPeekElementType(sig, cb, &off) == 0x15) {         // ELEMENT_TYPE_GENERICINST
        IMetaPeekElementType(sig + off, cb - off, &off);
        CorSigUncompressToken(sig + off + 2, parent);
        if ((*parent & 0xff000000) == 0x1000000) {
            *flagsOut = 0;
        } else if (MD_GETTYPEDEFPROPS(imd)(imd, *parent, 0, 0, 0, flagsOut, 0) < 0) {
            ICE(0x22d);
        }
        kind = *parent & 0xff000000;
        if (kind == 0x1000000 || kind == 0x2000000)
            return 0;
    }
    return 1;
}
#pragma optimize("", on)

// 10c05090 (static): the node for a token, creating it (and its base classes, recursively) from the metadata
// @ 0x10c05090 ooAddTypeFull
static OONODE* __fastcall ooAddTypeFull(OOHASH* h, OOSCOPE* scope, unsigned token)
{
    OOGRAPH* g = h->graph;
    IMDI* imd = scope->imd;
    OONODE *n, *pn;
    unsigned parent = 0;
    unsigned scopeTok = 0;          // pwVar8: the typedef a typeref resolved to
    unsigned long flags = 0;
    int idx = -1;
    void* scopeOut = 0;
    const wchar_t* owner;
    const wchar_t* name;
    long hr;

    OO_FIND(h, token, n);
    if (n != 0)
        return n;
    if ((token & 0xffffff) == 0) {
        flags = 0;
        if (token == 0x1000000) {
            parent = 0;
            name = L"<Global Def>";
            goto add;
        }
        name = L"<Global Ref>";
        parent = 0x1000000;
    } else if ((token & 0xff000000) == 0x1000000) {            // typeref
        int ok = IMetaResolveTypeRefImport(scope, token, &name, &scopeOut, &owner, &idx, &scopeTok);
        if (ok == 0) {
            if (ExpectAssemblyLocations != 0)
                error(0x243, name, token, owner);
            flags = 0;
        } else if (scopeTok != 0x2000000) {
            flags = IMetaGetTypeDefFlags(scopeOut, idx, scopeTok);
        } else {
            flags = 0;
        }
        parent = 0x1000000;
    } else if ((token & 0xff000000) == 0x2000000) {            // typedef
        unsigned long cch;
        wchar_t* buf;
        if (MD_GETTYPEDEFPROPS(imd)(imd, token, 0, 0, &cch, &flags, &parent) < 0)
            ICE(0x29d);
        buf = (wchar_t*)getmem(4, cch * 2);
        MD_GETTYPEDEFPROPS(imd)(imd, token, buf, cch, &cch, 0, 0);
        name = buf;
        scopeTok = token;
    } else {                                                    // typespec
        hr = ooParentFromTypeSpec(imd, token, &flags, &parent);
        if (hr < 0)
            ICE(0x279);
        if (hr == 1)
            return 0;
        if ((parent & 0xff000000) == 0x2000000) {
            idx = -1;
            name = L"<Type Spec>";
            scopeTok = parent;
            scopeOut = scope;
        } else {
            int ok = IMetaResolveTypeRefImport(scope, parent, &name, &scopeOut, &owner, &idx, &scopeTok);
            if (ok == 0) {
                if (ExpectAssemblyLocations != 0)
                    error(0x243, name, token, owner);
                flags = 0;
            } else if (scopeTok != 0x2000000) {
                flags = IMetaGetTypeDefFlags(scopeOut, idx, scopeTok);
            } else {
                flags = 0;
            }
            parent = 0x1000000;
            name = L"<Type Spec>";
        }
    }
add:
    n = ooAddType(h, token);
    n->tdFlags = flags;
    n->name = name;
    if ((token & 0xff000000) == 0x1000000)
        n->scopeTok = scopeTok;
    if ((scopeTok & 0xffffff) != 0 && scopeTok != 0x2000001)
        IMetaSetTypeProperties(n, scopeTok, scopeOut, idx);
    if (ExpectAssemblyLocations == 0 || scopeTok == 0)
        n->fl |= 1;
    else if (scopeTok == 0x2000000)
        n->fl &= ~1u;
    else
        n->fl = (n->fl & ~1u) | (IMetaTypeHasCCTor(scopeOut, idx, scopeTok) & 1);
    if (wcsncmp(name, L"System.MarshalByRefObject", 0x1a) == 0)
        n->fl |= 8;
    if ((parent & 0xffffff) == 0)
        pn = g->root;
    else
        pn = ooAddTypeFull(h, scope, parent);
    OoLink(&g->g, &pn->n, &n->n);
    return n;
}

// 10c05450: a new graph with its hash table and the root node
OOHASH* __fastcall ooCreateGraph(void)
{
    OOGRAPH* g = (OOGRAPH*)getmem(4, 0x3c);
    OOHASH* h;
    OONODE *root, *first;
    int i;

    g->g.first = 0;
    g->g.last = 0;
    g->g.post_first = 0;
    g->g.dfo_first = 0;
    g->g.heap = 4;
    g->g.node_size = 0x38;
    g->g.edge_size = 0x10;
    g->g.node_free = 0;
    g->g.edge_free = 0;
    h = (OOHASH*)getmem(4, 0xfa4);
    for (i = 0; i < OO_BUCKETS; i++)
        h->bucket[i] = 0;
    g->table = h->bucket;
    h->graph = g;
    {
        GRAPH* gg = &g->g;
        GRNODE* p = gg->node_free;              // first node (root)
        if (p == 0)
            p = (GRNODE*)getmem(gg->heap, gg->node_size);
        else {
            gg->node_free = *(GRNODE**)p;
            memset(p, 0, gg->node_size);
        }
        root = (OONODE*)p;
        p = gg->node_free;                      // second node (first)
        if (root == 0) {
            if (p == 0)
                p = (GRNODE*)getmem(gg->heap, gg->node_size);
            else {
                gg->node_free = *(GRNODE**)p;
                memset(p, 0, gg->node_size);
            }
            first = (OONODE*)p;
            first->n.prev = gg->last;
            if (gg->first == 0) {
                gg->first = &first->n;
                gg->last = &first->n;
            } else {
                gg->last->next = &first->n;
                gg->last = &first->n;
            }
        } else {
            if (p == 0)
                p = (GRNODE*)getmem(gg->heap, gg->node_size);
            else {
                gg->node_free = *(GRNODE**)p;
                memset(p, 0, gg->node_size);
            }
            first = (OONODE*)p;
            first->n.next = &root->n;
            first->n.prev = root->n.prev;
            if (root->n.prev == 0) {
                gg->first = &first->n;
                root->n.prev = &first->n;
            } else {
                root->n.prev->next = &first->n;
                root->n.prev = &first->n;
            }
        }
    }
    g->root = root;
    root->token = 0;
    return h;
}

// 10c055a0 regs: h esi, token stack: the node of a token, made if missing
OONODE* __fastcall ooAddType(OOHASH* h, unsigned token)
{
    unsigned b = token % OO_BUCKETS;
    OONODE* n = h->bucket[b];
    if (n != 0) {
        do {
            if (n->token == token)
                break;
            n = n->hashNext;
        } while (n != 0);
        if (n != 0)
            return n;
    }
    // the original allocates a node from the free list / getmem, then passes it to GrInsertNode
    {
        GRAPH* g = &h->graph->g;
        GRNODE* p = g->node_free;
        if (p == 0)
            p = (GRNODE*)getmem(g->heap, g->node_size);
        else {
            g->node_free = *(GRNODE**)p;
            memset(p, 0, g->node_size);
        }
        n = (OONODE*)GrInsertNode(&h->graph->g, p);
    }
    n->token = token;
    n->hashNext = h->bucket[b];
    h->bucket[b] = n;
    return n;
}
