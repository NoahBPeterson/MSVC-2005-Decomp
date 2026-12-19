// c2.dll graph.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\graph.obj): the generic graph (flow graph, DAG)
// node/edge allocation and the depth-first-order walk. First draft: see graph.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

// 10b5cbc0 GrAddNode: new node appended at the end of the lexical list
GRNODE* __fastcall GrAddNode(GRAPH* g)
{
    GRNODE* n;
    if (g->node_free == 0) {
        n = (GRNODE*)getmem(g->heap, g->node_size);
    } else {
        n = g->node_free;
        g->node_free = n->next;
        memset(n, 0, g->node_size);
    }
    n->prev = g->last;
    if (g->first == 0) {
        g->first = n;
        g->last = n;
    } else {
        g->last->next = n;
        g->last = n;
    }
    return n;
}

// 10b5cc10 GrInsertNode: new node inserted before `before` (0 = append)
// c2 calls GrAddNode out of line from the `before == 0` branch; our probe has far fewer
// call sites, so keep LTCG from inlining it (docs/c2/decomp.md, "inline_depth brackets").
#pragma inline_depth(0)
GRNODE* __fastcall GrInsertNode(GRAPH* g, GRNODE* before)
{
    GRNODE* n;
    GRNODE* p;
    if (before == 0) {
        n = GrAddNode(g);
    } else {
        if (g->node_free == 0) {
            n = (GRNODE*)getmem(g->heap, g->node_size);
        } else {
            n = g->node_free;
            g->node_free = n->next;
            memset(n, 0, g->node_size);
        }
        n->next = before;
        p = before->prev;
        n->prev = p;
        if (p == 0) {
            g->first = n;
            before->prev = n;
        } else {
            p->next = n;
            before->prev = n;
        }
    }
    return n;
}
#pragma inline_depth()

// 10b5cc70 GrAddEdge2: new edge src->dst appended to src's successor list and dst's predecessor list.
// The original ignores its GRAPH* argument and reads the DAG graph global 0x10d14f0c directly
// (every c2 caller passes &DagGraph->g, so this is the same graph).
GREDGE* __fastcall GrAddEdge2(GRAPH* g, GRNODE* src, GRNODE* dst)
{
    GRAPH* gp = &DagGraph->g;   // c2: mov ecx,[DagGraph]; the incoming g is dead
    GREDGE* e = gp->edge_free;
    GREDGE* t;
    (void)g;
    if (e == 0) {
        e = (GREDGE*)getmem(gp->heap, gp->edge_size);
    } else {
        gp->edge_free = e->next_succ;
        e->next_succ = 0;
        e->next_pred = 0;
    }
    e->src = src;
    e->dst = dst;
    t = src->succs;
    if (t == 0) {
        src->succs = e;
    } else {
        // c2 rotates the load of next_succ into the bottom of the loop.
        GREDGE* next = t->next_succ;
        while (next != 0) {
            t = next;
            next = t->next_succ;
        }
        t->next_succ = e;
    }
    t = dst->preds;
    if (t == 0) {
        dst->preds = e;
    } else {
        GREDGE* next = t->next_pred;
        while (next != 0) {
            t = next;
            next = t->next_pred;
        }
        t->next_pred = e;
    }
    return e;
}

// 10b5cce0 GrDeleteEdge: unlink the edge from its source's successors and its sink's predecessors; free-list it
__declspec(noinline) void __fastcall GrDeleteEdge(GRAPH* g, GREDGE* e)
{
    GREDGE** pp = &e->src->succs;
    GREDGE** qq;
    while (*pp != 0 && *pp != e)
        pp = &(*pp)->next_succ;
    *pp = e->next_succ;
    qq = &e->dst->preds;
    while (*qq != 0 && *qq != e)
        qq = &(*qq)->next_pred;
    *qq = e->next_pred;
    e->next_succ = g->edge_free;
    g->edge_free = e;
}

// 10b5cd30 GrInitDFOWalk: iterative depth-first walk from the first node; builds the postorder list (post_next,
// post_first) and the DFO list (dfo_first, dfo_next)
void __fastcall GrInitDFOWalk(GRAPH* g)
{
    GRNODE* n;
    GRNODE* cur;
    GRNODE* parent;
    GREDGE* it;
    GRNODE* s;

    g->dfo_first = 0;
    for (n = g->first; n != 0; n = n->next)
        n->flags &= ~1u;
    cur = g->first;
    cur->flags |= 1;
    cur->post_next = 0;
    cur->u14.dfs_iter = cur->succs;
    for (;;) {
        // c2 advances a local iterator past visited successors and only stores back
        // cur->dfs_iter once it finds an unvisited one (LAB_10b5cd60). The visited
        // skip is the inner loop's continue, so its back-edge lands on the it!=0 test.
        it = cur->u14.dfs_iter;
        while (it != 0) {
            s = it->dst;
            it = it->next_succ;
            if (s->flags & 1)
                continue;
            goto descend;
        }
        goto postorder;
    descend:
        cur->u14.dfs_iter = it;
        s->flags |= 1;
        s->post_next = cur;
        s->u14.dfs_iter = s->succs;
        cur = s;
        continue;
    postorder:
        parent = cur->post_next;
        if (g->dfo_first == 0) {
            g->post_first = cur;
            cur->u14.dfo_next = 0;
        } else {
            g->dfo_first->post_next = cur;
            cur->u14.dfo_next = g->dfo_first;
        }
        g->dfo_first = cur;
        cur = parent;
        if (parent == 0)
            break;
    }
}
