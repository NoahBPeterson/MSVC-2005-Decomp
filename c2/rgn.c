// c2.dll rgn.obj (F:\SP\vctools\compiler\utc\src\P2\rgn.c): exception-handling regions. RgnCreateRegionTree builds
// the region tree from the function's EH pseudo-instructions (try/except/finally/filter/catch and their ends),
// stamping each tuple's region; RgnPropagateRegionsThruFlowGraph / RgnPropagateRegionInfo fill the region of the
// tuples and blocks that have none; RgnCleanupInitialEh turns the tree into the records the EH tables are built from
// and rewrites transfers out of a region (RgnCleanupTransfer, RgnCleanupNewStates); RgnRemoveOpleave deletes the
// OPLEAVE tuples a later pass does not need.
// First draft (see rgn.md): functions in original address order, each with its VA.
#include "c2.h"
#include <string.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4005 4146 4057 4100)
#define ICE_FILE C2_SRCDIR L"rgn.c"

// NOINL/INL bracket callers into which c2 did not inline its callees (our probe has far fewer call sites,
// so LTCG's inliner has budget left and inlines e.g. RgnPushRegionChild into RgnMakeRegion).
#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

// ---- il.h: REGION fields rgn.obj uses beyond the shared overlay (REGION.begin is the per-kind running number, .end the
// opening tuple, f28 the rest)
#define RG(r, off, T)   (*(T*)((char*)(r) + (off)))
#define RG_NUM(r)       RG(r, 0x00, int)        // running number of the region among its kind (RgnMakeRegion's 3rd stack arg)
#define RG_KIND(r)      ((r)->kind)             // 2 root, 3 try, 4 except, 5 finally, 6 filter, 7 ?, 8 catch
#define RG_TUP(r)       ((r)->end)              // +0x08 the opening tuple
#define RG_FLAGS44(r)   RG(r, 0x44, u32)        // 1 has an except child, 2 has a filter child, 4 [I]
#define RG_INFO(r)      RG(r, 0x20, void*)      // the EH info record of the opening tuple
#define RG_STATES(r)    (*(int**)((char*)*(void**)((char*)RG_TUP(r) + 0x30) + 0xc))   // try info: state range
// TUPLE: raw dwords the TINSTR/TLABEL views do not name
#define TI(t, off)      (*(int*)((char*)(t) + (off)))
#define TP(t, off)      (*(TUPLE**)((char*)(t) + (off)))
#define TB(t, off)      (*(u8*)((char*)(t) + (off)))
// BLOCK: region fields of the per-pass dataflow words (rgn.obj): +0x24 region at entry, +0x28 region of the
// block's last transfer, +0x2c region at exit
#define BLK_ENT(b)      (*(REGION**)((char*)(b) + 0x24))
#define BLK_XFER(b)     (*(REGION**)((char*)(b) + 0x28))
#define BLK_EXIT(b)     (*(REGION**)((char*)(b) + 0x2c))

#define RGN_OR_ZERO(r)  (Wvm_flag != 0 ? 0 : (r))
// regions of kind 2, 3 and 7 are single-level; the others sit under an extra (handler-list) level
#define RG_FLAT(k)      ((k) == 3 || (k) == 2 || (k) == 7)
#define RG_OUTER(r)     (RG_FLAT((r)->kind) ? (r)->parent : (r)->parent->parent)
// instruction or label
#define IS_INSTR(t)     ((t)->u.h.iflags & 1)
#define IS_LABEL(t)     ((t)->u.h.kind == TK_LABEL)
// unconditional-looking branch opcodes in the machine range (OPJMP and the like), as the code tests them
#define BR_MACH_LIVE(opc) ((opc) > 0x315 && (opc) < 0x477 && (opc) != 0x381 && (opc) != 0x399 && (opc) != 0x408 && (opc) != 0x409)

/* ======================================================================================================== */

// 10bdcd90  new region of a kind under a parent; registered in FUNC.regions and the parent's child list
NOINL
REGION* __fastcall RgnMakeRegion(int kind, TUPLE* t, int num, REGION* parent)
{
    RGNLIST* node = (RGNLIST*)getmem(0, 8);
    REGION* r = (REGION*)getmem(0, 0x60);

    node->next = RgnCurFunc->regions;
    node->rgn = r;
    RgnCurFunc->regions = node;
    r->flags &= ~1u;
    r->kind = kind;
    RG_TUP(r) = (TUPLE*)t;
    RG_NUM(r) = num;
    r->parent = parent;
    r->children = 0;
    if (parent != 0)
        RgnPushRegionChild(parent, r);
    return r;
}
INL

// 10bdce00  append a child to the end of the parent's child list
void __fastcall RgnPushRegionChild(REGION* parent, REGION* child)
{
    RGNLIST* node = (RGNLIST*)getmem(0, 8);
    RGNLIST* p;

    node->rgn = child;
    p = parent->children;
    while (p != 0) {
        if (p->next == 0) {
            p->next = node;
            return;
        }
        p = p->next;
    }
    parent->children = node;
}

// 10bdce40  a try region under the current parent; the first one is remembered as the graph
void __fastcall RgnCreateAndPushTry(int num, TUPLE* t)
{
    REGION* r = RgnMakeRegion(3, t, num, RgnCurrentParent);

    RgnCurrentParent = r;
    if (RgnGraph == 0)
        RgnGraph = r;
    if (t->u.h.opcode == 0x2cf) {
        RG_INFO(r) = t->u.eh.aux;
        r->try_kind = (((TUPLE*)t->u.eh.aux)->u.h.opcode == 1);
        return;
    }
    r->try_kind = 2;
}

// 10bdce90  after the end of a try: the region of the next instruction when it is an OPSCOPEEXIT; at OPEHENDTRY
// (0x2e1) leave the try's parent
void __fastcall RgnPopTry(int unused, TUPLE* t)
{
    REGION* cur = RgnCurrentParent;
    TUPLE* p;

    for (p = t->u.h.next; p != 0; p = p->u.h.next) {
        if (IS_INSTR(p)) {
            if (p->u.h.opcode == 0x2ca)
                p->u.ins.region = RGN_OR_ZERO(RgnCurrentParent);
            break;
        }
    }
    if (t->u.h.opcode == 0x2e1)
        RgnCurrentParent = cur->parent;
}

// 10bdcee0  after the end of an except handler
void __fastcall RgnPopExcept(TUPLE* t)
{
    TUPLE* p;

    for (p = t->u.h.next; p != 0; p = p->u.h.next) {
        if (IS_INSTR(p)) {
            if (p->u.h.opcode == 0x2ca)
                p->u.ins.region = RGN_OR_ZERO(RgnCurrentParent);
            break;
        }
    }
    RgnCurrentParent = RgnCurrentParent->parent;
    if (RG_FLAGS44(RgnCurrentParent) & 2)
        RgnCurrentParent = RgnCurrentParent->parent;
}

// 10bdcf30  after the end of a finally handler
void __fastcall RgnPopFinally(TUPLE* t)
{
    TUPLE* p = t->u.h.next;

    while (p != 0) {
        if (IS_INSTR(p)) {
            if (p->u.h.opcode == 0x2c3 || p->u.h.opcode == 0x2ca)
                p->u.ins.region = RGN_OR_ZERO(RgnCurrentParent);
            break;
        }
        p = p->u.h.next;
    }
    RgnCurrentParent = RgnCurrentParent->parent->parent;
}

// 10bdcfa0  the root region (kind 2) of a function
void __fastcall RgnCreateAndPushRoot(FUNC* f)
{
    RGNLIST* node = (RGNLIST*)getmem(0, 8);
    REGION* r;

    r = (REGION*)getmem(0, 0x60);
    node->next = RgnCurFunc->regions;
    node->rgn = r;
    RgnCurFunc->regions = node;
    r->flags &= ~1u;
    RG_TUP(r) = 0;
    RG_NUM(r) = 0;
    r->parent = 0;
    r->children = 0;
    r->kind = 2;
    RgnGraph = r;
    RG_INFO(r) = f;
    RgnCurrentParent = r;
}

// 10bdd000  walk the function's tuples, opening and closing regions at the EH pseudo-instructions, and give every
// instruction and label its region (0 under -Wvm)
NOINL
void __fastcall RgnCreateRegionTree(FUNC* f)
{
    int tryNum = 0, exceptNum = 0, filterNum = 0, finallyNum = 0, catchNum = 0;
    TUPLE* t;
    REGION* cur;
    int wvm;

    RgnGraph = 0;
    RgnCurrentParent = 0;
    f->regions = 0;
    RgnCurFunc = f;
    RgnCreateAndPushRoot(f);
    t = ((BLOCK*)f->fg->g.first)->first;
    if (t == 0) {
        f->regionTree = RgnGraph;
        return;
    }
    cur = RgnCurrentParent;
    wvm = Wvm_flag;
    for (;;) {
        switch (t->u.h.opcode) {
        case 0x2cf: case 0x2df:         // OPTRY, OPEHTRY
            tryNum++;
            RgnCreateAndPushTry(tryNum, t);
            cur = RgnCurrentParent;
            wvm = Wvm_flag;
            break;
        case 0x2d0:                     // OPTRYEND
            t->u.ins.region = RGN_OR_ZERO(cur);
            RgnPopTry(0, t);
            tryNum--;
            cur = RgnCurrentParent;
            break;
        case 0x2e0: {                   // OPCATCH
            TUPLE* p;
            if (cur->kind == 8) {
                cur = cur->parent;
                RgnCurrentParent = cur;
                catchNum--;
            }
            catchNum++;
            cur = RgnMakeRegion(8, t, catchNum, cur);
            RgnCurrentParent = cur;
            p = TupFindPrevLabelOrInstr(t);
            wvm = Wvm_flag;
            if (p->u.h.kind == TK_LABEL) {
                for (;;) {
                    TUPLE* q;
                    p->u.ins.region = RGN_OR_ZERO(cur);
                    q = p->u.ins.prev;
                    while (q != 0) {
                        if (IS_INSTR(q))
                            goto catch_done;
                        if (q->u.h.kind == TK_LABEL)
                            break;
                        q = q->u.ins.prev;
                    }
                    if (q == 0)
                        goto catch_done;
                    p = q;
                }
            catch_done:;
            }
            break;
        }
        case 0x2e1: {                   // OPEHENDTRY
            REGION* outer = cur->parent->parent;
            TUPLE* p = TupFindPrevLabelOrInstr(t);
            for (;;) {
                TUPLE* q;
                if (p->u.h.kind != TK_LABEL && !(p->u.h.kind == TK_EHINSTR && p->u.h.opcode == 0x2f1))
                    break;
                p->u.ins.region = RGN_OR_ZERO(outer);
                q = p->u.ins.prev;
                while (q != 0 && !IS_INSTR(q) && q->u.h.kind != TK_LABEL)
                    q = q->u.ins.prev;
                p = q;      // [the original dereferences a null here when the stream starts with the label]
            }
            t->u.ins.region = RGN_OR_ZERO(cur);
            catchNum--;
            RgnCurrentParent = cur->parent;
            tryNum--;
            RgnPopTry(0, t);
            cur = RgnCurrentParent;
            break;
        }
        case 0x2d5:                     // OPFILTERSTART
            RG_FLAGS44(cur) |= 2;
            filterNum++;
            cur = RgnMakeRegion(6, t, filterNum, cur);
            RgnCurrentParent = cur;
            RG_INFO(cur) = t->u.eh.aux;
            wvm = Wvm_flag;
            break;
        case 0x2d7:                     // OPFILTEREND
            filterNum--;
            t->u.ins.region = RGN_OR_ZERO(cur);
            cur = cur->parent;
            RgnCurrentParent = cur;
            if (RG_FLAGS44(cur) & 1) {
                cur = cur->parent;
                RgnCurrentParent = cur;
            }
            break;
        case 0x2d3:                     // OPEXCEPT
            RG_FLAGS44(cur) |= 1;
            exceptNum++;
            cur = RgnMakeRegion(4, t, exceptNum, cur);
            RgnCurrentParent = cur;
            RG_INFO(cur) = t->u.eh.aux;
            wvm = Wvm_flag;
            break;
        case 0x2d4:                     // OPEXCEPTEND
            exceptNum--;
            t->u.ins.region = RGN_OR_ZERO(cur);
            RgnPopExcept(t);
            cur = RgnCurrentParent;
            break;
        case 0x2d1:                     // OPFINALLY
            finallyNum++;
            cur = RgnMakeRegion(5, t, finallyNum, cur);
            RgnCurrentParent = cur;
            RG_INFO(cur) = t->u.eh.aux;
            wvm = Wvm_flag;
            break;
        case 0x2d2:                     // OPFINALLYEND
            finallyNum--;
            t->u.ins.region = RGN_OR_ZERO(cur);
            RgnPopFinally(t);
            cur = RgnCurrentParent;
            break;
        default:
            break;
        }
        if (t->u.h.kind == TK_INTRINSIC &&
            (t->u.intrin.intrin == 0x6d9 || t->u.intrin.intrin == 0x6dc || t->u.intrin.intrin == 0x6da))
            cur->flags |= 1;
        if (IS_INSTR(t)) {
            switch (t->u.h.opcode) {
            case 0x2c3: case 0x2ca: case 0x2d0: case 0x2d2: case 0x2d4: case 0x2d7: case 0x2e1:
                break;
            default:
                t->u.ins.region = RGN_OR_ZERO(cur);
            }
        } else if (t->u.h.kind == TK_LABEL) {
            t->u.ins.region = RGN_OR_ZERO(cur);
        }
        t = t->u.h.next;
        if (t == 0) {
            f->regionTree = RgnGraph;
            return;
        }
    }
}
INL

// 10bdd3d0  region a is nested in (or is) region b: walk a's parents, two levels at a time for kinds that sit
// under a handler-list level
int __fastcall RgnIs1ContainedBy2(REGION* a, REGION* b)
{
    if (a == 0 || b == 0)
        return 0;
    do {
        int k;
        REGION* x;
        if (a == b)
            return 1;
        k = a->kind;
        if (RG_FLAT(k)) {
            a = a->parent;
            x = a;
        } else {
            a = a->parent;
            x = a->parent;
        }
        if (x == b)
            return 1;
        if (!RG_FLAT(k))
            a = a->parent;
    } while (a != 0);
    return 0;
}

// 10bdd420  region a is b or below it in the plain parent chain
int __fastcall RgnIs1DominatedBy2(REGION* a, REGION* b)
{
    if (a != 0 && b != 0) {
        do {
            if (a == b)
                return 1;
            a = a->parent;
            if (a == b)
                return 1;
        } while (a != 0);
    }
    return 0;
}

// region-tree meet used by the propagation: b if b is an ancestor of (or equal to) a, else a
static REGION* RgnMeet(REGION* a, REGION* b)
{
    REGION* p;

    if (a == 0)
        return b;
    if (b == 0)
        return a;
    p = a;
    while (p != b) {
        p = p->parent;
        if (p == b)
            return b;
        if (p == 0)
            return a;
    }
    return b;
}

// nearest common ancestor in the parent chain
static REGION* RgnCommonAncestor(REGION* a, REGION* b)
{
    REGION* x;
    REGION* y;

    if (b == 0)
        return a;
    for (x = a; ; x = x->parent)
        for (y = b; y != 0; y = y->parent)
            if (y == x)
                return x;
}

// 10bdd440  fill the per-block region words from the region markers in each block, then iterate entry/exit regions
// over the flow graph until stable, then stamp every instruction/label of a block that has none
void __fastcall RgnPropagateRegionsThruFlowGraph(FUNC* f)
{
    BLOCK* b;
    TUPLE* t;
    int changed;

    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        BLK_ENT(b) = 0;
        BLK_XFER(b) = 0;
        BLK_EXIT(b) = 0;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            REGION* r = t->u.ins.region;
            switch (t->u.h.opcode) {
            case 0x2c1: case 0x2c3: case 0x2c8: case 0x2ca:
                BLK_XFER(b) = r;
                BLK_EXIT(b) = RG_OUTER(r);
                break;
            case 0x2c2:
                BLK_XFER(b) = r;
                BLK_EXIT(b) = RG(r, 0x28, REGION*);
                break;
            case 0x2c5: case 0x2c7:
                if (r != 0)
                    BLK_XFER(b) = r;
                BLK_EXIT(b) = f->regionTree;
                break;
            case 0x2c6: case 0x2e3:
                if (r != 0)
                    BLK_XFER(b) = r;
                break;
            case 0x2cf: case 0x2df:
                if (BLK_XFER(b) == 0)
                    BLK_XFER(b) = r;
                BLK_ENT(b) = RG_OUTER(r);
                break;
            case 0x2d1: case 0x2d3: case 0x2d5: case 0x2e0:
                if (BLK_XFER(b) == 0)
                    BLK_XFER(b) = r;
                BLK_ENT(b) = r->parent;
                break;
            case 0x2f9:
                BLK_XFER(b) = f->regionTree;
                break;
            case 0x308: {
                REGION* x = (REGION*)t->u.ins.x20.operand;
                BLK_XFER(b) = x;
                BLK_ENT(b) = x->parent;
                break;
            }
            }
        }
    }
    BLK_ENT((BLOCK*)f->fg->g.first) = f->regionTree;
    do {
        changed = 0;
        for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
            REGION* xfer = BLK_XFER(b);
            REGION* ent = BLK_ENT(b);
            REGION* ext = BLK_EXIT(b);
            if (xfer != 0) {
                if (ent == 0)
                    BLK_ENT(b) = xfer;
                if (ext == 0)
                    BLK_EXIT(b) = xfer;
            } else {
                REGION* fromSucc = ext;
                REGION* fromPred = ent;
                REGION* a;
                GREDGE* e;

                for (e = b->n.succs; e != 0; e = e->next_succ)
                    fromSucc = RgnMeet(fromSucc, BLK_ENT((BLOCK*)e->dst));
                for (e = b->n.preds; e != 0; e = e->next_pred)
                    fromPred = RgnMeet(fromPred, BLK_EXIT((BLOCK*)e->src));
                a = fromPred;
                if (a == 0)
                    a = fromSucc;
                if (a != 0) {
                    REGION* s = fromSucc;
                    if (s != 0 && s != a) {
                        REGION* x = RgnCommonAncestor(a, s);
                        changed = 1;
                        BLK_ENT(b) = x;
                        BLK_EXIT(b) = x;
                    } else {
                        s = a;
                        if (a != ext || a != ent) {
                            REGION* x = RgnCommonAncestor(a, s);
                            changed = 1;
                            BLK_ENT(b) = x;
                            BLK_EXIT(b) = x;
                        }
                    }
                }
            }
        }
    } while (changed);
    for (b = (BLOCK*)f->fg->g.last; b != 0; b = (BLOCK*)b->n.prev) {
        REGION* r = BLK_XFER(b);
        if (r == 0)
            r = BLK_ENT(b);
        if (r == 0)
            r = f->regionTree;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
            if ((1u << t->u.h.kind) & 0x5fffe000u)
                t->u.ins.region = r;
    }
}

// 10bdd7d0  give every instruction and label without a region the region of its predecessor (or, after a
// transfer without fall-through, of the next stamped tuple / a backtracked predecessor)
NOINL
void __fastcall RgnPropagateRegionInfo(FUNC* f)
{
    REGION* r = f->regionTree;
    TUPLE* end;
    TUPLE* prev = 0;
    TUPLE* cur;
    TUPLE* t;

    if (r == 0)
        return;
    end = ((BLOCK*)f->fg->g.last)->end;
    t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    while ((cur = t) != end) {
        REGION* creg;
        t = cur->u.h.next;
        if (!IS_INSTR(cur) && cur->u.h.kind != TK_LABEL)
            continue;
        creg = cur->u.ins.region;
        if (creg == 0) {
            if (prev != 0 && prev->u.h.kind != TK_LABEL && TupHasFallThrough(prev) == 0) {
                TUPLE* p;
                for (p = t; p != 0; p = p->u.h.next) {
                    if (IS_INSTR(p) || p->u.h.kind == TK_LABEL) {
                        if (p->u.ins.region != 0) {
                            r = p->u.ins.region;
                            goto stamp;
                        }
                        if (IS_INSTR(p) && TupHasFallThrough(p) == 0)
                            break;
                    }
                }
                r = RgnBacktrackFromLabelForRgnTup(cur)->u.ins.region;
            }
        stamp:
            cur->u.ins.region = RGN_OR_ZERO(r);
        } else {
            r = creg;
            switch (cur->u.h.opcode) {
            case 0x2c1: case 0x2c2: case 0x2c3: case 0x2d0: case 0x2e1:
                r = RG_OUTER(r);
            }
        }
        prev = cur;
    }
}
INL

// 10bdd900  the instruction a label's region can be taken from: the one before it (if it falls through) or one of
// the branches to it
TUPLE* __fastcall RgnBacktrackFromLabelForRgnTup(TUPLE* label)
{
    TUPLE* p;
    TUPLE* e;

    for (p = label->u.ins.prev; p != 0; p = p->u.ins.prev) {
        if (IS_INSTR(p)) {
            TUPLE* r;
            if (TupHasFallThrough(p) != 0 && (r = RgnBacktrackFromInstrForRgnTup(p)) != 0)
                return r;
            break;
        }
    }
    for (e = label->u.label.refs; e != 0; e = e->u.h.next) {
        TUPLE* x = e->u.brl.tup;
        TUPLE* r = RgnBacktrackFromInstrForRgnTup(x->u.h.kind == TK_CASE ? x->u.cs.sw : x);
        if (r != 0)
            return r;
    }
    return 0;
}

// 10bdd970  the nearest tuple at or before t that has a region
TUPLE* __fastcall RgnBacktrackFromInstrForRgnTup(TUPLE* t)
{
    TUPLE* p;

    if (t->u.ins.region != 0)
        return t;
    for (p = t->u.ins.prev; p != 0; p = t->u.ins.prev) {    // [sic: the original re-reads t's link]
        if (IS_INSTR(p) || p->u.h.kind == TK_LABEL) {
            TUPLE* r;
            if (IS_INSTR(p) && TupHasFallThrough(p) == 0)
                return 0;
            if (p->u.ins.region != 0)
                return p;
            if (p->u.h.kind == TK_LABEL && (r = RgnBacktrackFromLabelForRgnTup(p)) != 0) {
                p->u.ins.region = RGN_OR_ZERO(r->u.ins.region);
                return r;
            }
        }
    }
    return 0;
}

// 10bdd9e0  turn each region into its EH-table record (per kind), renumber the region list in tuple order and
// rewrite the transfers and OPNEWSTATEs of the stream
void __fastcall RgnCleanupInitialEh(FUNC* f)
{
    RGNLIST* n;
    TUPLE* end;
    TUPLE* t;
    TUPLE* next;

    if (Wvm_flag != 0)
        return;
    RgnPropagateRegionInfo(f);
    for (n = f->regions; n != 0; n = n->next) {
        REGION* r = n->rgn;
        switch (r->kind) {
        case 3:
            RgnTranslateTry(r);
            break;
        case 5:
            RG(r, 0x24, REGION*) = r->parent;
            RG(r->parent, 0x28, REGION*) = r;
            RG(r, 0x30, u32) = ((RG(RG_INFO(r), 0x48, u32) >> 3) & 1) | (RG(r, 0x30, u32) & 0xfffffffc);
            break;
        case 6:
            RgnTranslateFilter(r);
            break;
        case 4:
            RgnTranslateExcept(r);
            break;
        case 8: {
            TUPLE* tup = (TUPLE*)RG_TUP(r);
            RG(r, 0x20, REGION*) = r->parent;
            RG(r, 0x28, int) = *(int*)((char*)*(void**)((char*)*(void**)((char*)tup + 0x30)) + 0xc);
            RG(r, 0x2c, int) = *(int*)((char*)*(void**)((char*)*(void**)((char*)tup + 0x30)) + 0x14);
            RG(r, 0x30, int) = *(int*)((char*)*(void**)((char*)*(void**)((char*)tup + 0x30)) + 4);
            break;
        }
        case 7:
            RG_NUM(r) = -1;
            break;
        }
    }
    n = f->regions;
    n->rgn = f->regionTree;
    end = ((BLOCK*)f->fg->g.last)->end;
    t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    while (t != end) {
        next = t->u.h.next;
        if ((1u << t->u.h.kind) & 0x140000u) {
            RgnCleanupTransfer(f, t);
        } else {
            switch (t->u.h.opcode) {
            case 0x2e1:
                t->u.ins.prev->u.h.next = next;
                t->u.h.next->u.ins.prev = t->u.ins.prev;
                TupFree(t);
                break;
            case 0x2d0: case 0x2d2: case 0x2d4: case 0x2d7:
                RgnCleanupTransfer(f, t);
                break;
            case 0x2e3:
                RgnCleanupNewStates(f, t);
                break;
            case 0x2cf: case 0x2d1: case 0x2d3: case 0x2d5: case 0x2df: case 0x2e0:
                n = n->next;
                n->rgn = t->u.ins.region;
                break;
            }
        }
        t = next;
    }
}

// new label tuple inserted after a tuple
__forceinline static TUPLE* RgnInsertLabelAfter(TUPLE* where)
{
    SSR_LABEL* l = newlabel();
    TUPLE* n = TupAlloc(TK_LABEL);

    n->u.ins.x24.label = l;
    n->u.h.opcode = OPLABEL;
    l->tuple = n;
    n->u.ins.line = 0;
    n->u.h.next = where->u.h.next;
    where->u.h.next = n;
    n->u.ins.prev = where;
    n->u.h.next->u.ins.prev = n;
    return n;
}

// an OPLEAVE (0x2c8) to a label tuple, inserted after a tuple and given that tuple's region
__forceinline static void RgnInsertLeaveAfter(TUPLE* where, TUPLE* target)
{
    TUPLE* br = TupAlloc(TK_BRANCH);
    TUPLE* leaf = target;

    br->u.h.iflags |= 1;
    *(u8*)&br->u.h.type &= 0xf0;                         // clears the condition nibble only (a bit field in the original)
    br->u.h.opcode = 0x2c8;
    if (target->u.h.kind == TK_LABEL) {
        TupAddToBranchList(target, br);
        leaf = TupAlloc(TK_CODEADDR);
        leaf->u.h.opcode = OPINTERNAL;
        leaf->u.sym.u.ssr = (SSR*)target->u.label.i.x24.label;
    }
    if ((1u << leaf->u.h.kind) & 0x1ffeu) {
        if (leaf->u.leaf.lflags & 0x10)
            leaf = TupCopy(leaf);
        leaf->u.leaf.lflags |= 0x10;
    }
    br->u.h.iflags |= 8;
    br->u.instr.src = leaf;
    TupAppendSrcInstrMemRefRegs(br);
    br->u.h.next = where->u.h.next;
    where->u.h.next = br;
    br->u.ins.prev = where;
    br->u.h.next->u.ins.prev = br;
    br->u.ins.line = (u16)LineOffset;
    br->u.ins.region = where->u.ins.region;
}

// first instruction after a label tuple's label, past an OPEHENDTRY
static TUPLE* RgnLabelTargetInstr(TUPLE* label)
{
    TUPLE* p;

    for (p = label->u.h.next; p != 0; p = p->u.h.next)
        if (IS_INSTR(p)) {
            if (p->u.h.opcode == 0x2e1)
                p = TupFindNextInstr(p);
            return p;
        }
    return 0;
}

// 10bddb80  a tuple that transfers control (branch, switch, OPLEAVE-like or an EH end marker) out of its region
// must go through an OPLEAVE (or become one) when its target lies outside the region
void __fastcall RgnCleanupTransfer(FUNC* f, TUPLE* t)
{
    u32 opc = t->u.h.opcode;
    TUPLE* sw;

    if (opc >= 0x2c1 && (opc <= 0x2c8 || opc == 0x2ca))
        return;
    if (opc == 0x2c9) {                 // OPSWITCH: every target label (default first, then the cases)
        if (t->u.ins.region == f->regionTree)
            return;
        sw = t;
        if (t->u.sw.f3c & 2)            // [I] the case list lives in a side record
            sw = t->u.sw.cases;
        while (sw != 0) {
            TUPLE* lbl = (sw->u.h.kind == TK_SWITCH) ? sw->u.sw.deflt : sw->u.cs.label;
            TUPLE* p = RgnLabelTargetInstr(lbl);
            if (p == 0 || !RgnIs1ContainedBy2(p->u.ins.region, t->u.ins.region)) {
                // the target is outside: route this case through a new label followed by an OPLEAVE
                TUPLE* n = TupAlloc(TK_LABEL);
                SSR_LABEL* l = newlabel();
                n->u.h.opcode = OPLABEL;
                n->u.ins.x24.label = l;
                l->tuple = n;
                n->u.ins.line = 0;
                RgnInsertLeaveAfter(t, lbl);
                n->u.h.next = t->u.h.next;
                t->u.h.next = n;
                n->u.ins.prev = t;
                n->u.h.next->u.ins.prev = n;
                TupReplaceSwitchCaseTarget(sw, 1, n);
            }
            if (sw->u.h.kind == TK_SWITCH)
                sw = t->u.sw.cases;
            else
                sw = sw->u.h.next;
        }
        return;
    }
    if (t->u.h.kind == TK_EHINSTR) {    // an EH end marker: add an OPLEAVE after it unless one follows
        TUPLE* p = TupFindNextLabelOrInstr(t);
        TUPLE* n;

        if (p != 0) {
            while (p->u.h.opcode == 0x2c6) {
                TUPLE* q = p->u.h.next;
                t = p;
                for (;;) {
                    if (q == 0) {
                        p = 0;
                        goto have_next;
                    }
                    if (IS_INSTR(q) || q->u.h.kind == TK_LABEL)
                        break;
                    q = q->u.h.next;
                }
                p = q;
            }
        }
    have_next:
        if (!((1u << p->u.h.kind) & 0x140000u)) {
            if (p->u.h.kind != TK_LABEL) {
                t = p->u.ins.prev;
                p = RgnInsertLabelAfter(t);
            }
            RgnInsertLeaveAfter(t, p);
            return;
        }
        switch (p->u.h.opcode) {
        case 0x2c1: case 0x2c2: case 0x2c3: case 0x2c5: case 0x2c7: case 0x2c8: case 0x2ca:
            return;
        default:
            t = p;
        }
    }
    // a branch
    if (t->u.ins.region != f->regionTree) {
        REGION* rg = t->u.ins.region;
        TUPLE* tgt = t->u.instr.src;

        if (tgt->u.h.kind == TK_CODEADDR && tgt->u.sym.u.ssr->cls == 3 &&
            ((SSR_LABEL*)tgt->u.sym.u.ssr)->tuple != 0) {
            TUPLE* lt = ((SSR_LABEL*)tgt->u.sym.u.ssr)->tuple;
            TUPLE* p;
            for (p = lt->u.h.next; p != 0; p = p->u.h.next)
                if (IS_INSTR(p)) {
                    if (p->u.h.opcode == 0x2e1)
                        p = TupFindNextInstr(p);
                    break;
                }
            if (p != 0 && RgnIs1ContainedBy2(p->u.ins.region, rg))
                return;
        }
        if (t->u.h.kind == TK_BRANCH &&
            ((t->u.br.ccsetters == 0 && t->u.h.opcode != 0x2c6 && !BR_MACH_LIVE(t->u.h.opcode)) ||
             ((t->u.br.ccsetters != 0 || t->u.h.opcode == 0x2c6 || BR_MACH_LIVE(t->u.h.opcode)) &&
              (t->u.h.type & 0xf) == 0))) {
            // an unconditional branch becomes the leave itself
            t->u.h.iflags |= 8;
            t->u.h.opcode = (rg->kind != 8 ? 7 : 0) + 0x2c1;
            return;
        }
        {
            // a conditional branch: invert it around a new leave to the old target
            TUPLE* n = RgnInsertLabelAfter(t);
            TUPLE* br = TupMakeBranch(0x2c8, 0, ((SSR_LABEL*)tgt->u.sym.u.ssr)->tuple, 0, 0, TupInsertAfter, t);

            br->u.ins.region = t->u.ins.region;
            if (PogoFlag != 0)
                PogoTupInvertCBranch(t);
            TupInvertCBranchCondCode(t);
            TupReplaceBranchTarget(t, n, 0);
        }
    }
}

// 10bde060  stamp newr over the region of t and what follows it (and the code reached through a branch whose region
// is oldr), until an unconditional transfer
void __fastcall RgnCleanupNewStatesHelper(TUPLE* t, REGION* newr, REGION* oldr)
{
    while (t != 0 && t->u.ins.region != newr) {
        t->u.ins.region = newr;
        if (((1u << t->u.h.kind) & 0x140000u) && t->u.instr.src->u.h.kind == TK_CODEADDR &&
            t->u.instr.src->u.sym.u.ssr->cls == 3 && ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple != 0 &&
            t->u.h.opcode != 0x2c6) {
            TUPLE* lt = ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple;
            TUPLE* p;
            for (p = lt->u.h.next; p != 0; p = p->u.h.next) {
                if (IS_INSTR(p)) {
                    if (p->u.h.opcode == 0x2e1) {
                        p = p->u.h.next;
                        while (p != 0 && !IS_INSTR(p))
                            p = p->u.h.next;
                    }
                    if (p != 0 && oldr == p->u.ins.region)
                        RgnCleanupNewStatesHelper(p, newr, oldr);
                    break;
                }
            }
        }
        if (IS_INSTR(t)) {
            u8 k = t->u.h.kind;
            if (k == TK_BRANCH && t->u.br.ccsetters == 0 && t->u.h.opcode != 0x2c6) {
                u32 opc = t->u.h.opcode;
                if (opc < 0x316 || opc > 0x476 || opc == 0x381 || opc == 0x399 || opc == 0x408 || opc == 0x409)
                    return;
            }
            if (k == TK_SWITCH)
                return;
            if (SdsuIsValid == 0 && k == TK_RETURN)
                return;
        }
        t = t->u.h.next;
    }
}

// 10bde170  at an OPNEWSTATE, when the new state number is outside the range of the enclosing try's states, insert a
// leave out to the outer region that does contain it and restamp what follows
void __fastcall RgnCleanupNewStates(FUNC* f, TUPLE* t)
{
    REGION* oldr = t->u.ins.region;
    int state;
    REGION* rg;
    int* rec;

    if (t->u.instr.src != 0)
        state = (int)t->u.instr.src->u.icon.value;
    else
        state = *(int*)((char*)TP(t, 0x30) + 8);
    rg = TupGetRegion(t);
    if (rg == 0 || rg == f->regionTree)
        return;
    rec = RG_STATES(rg);        // the try's state range: [4] first, [6] last
    if (!(rec[4] > state || state > rec[6]))
        return;
    do {
        rg = RG_OUTER(rg);
    } while (rg != 0 && rg != f->regionTree && (RG_STATES(rg)[4] > state || state > RG_STATES(rg)[6]));
    {
        SSR_LABEL* l = newlabel();
        TUPLE* n = TupAlloc(TK_LABEL);
        TUPLE* br;

        n->u.ins.x24.label = l;
        n->u.h.opcode = OPLABEL;
        l->tuple = n;
        n->u.ins.line = 0;
        br = TupMakeBranch(0x2c8, 0, n, 0, 0, TupInsertBefore, t);
        br->u.ins.region = TupGetRegion(t);
        n->u.ins.prev = t->u.ins.prev;
        t->u.ins.prev = n;
        n->u.h.next = t;
        n->u.ins.prev->u.h.next = n;
        if (rg != f->regionTree)
            RgnCleanupNewStatesHelper(t, rg, oldr);
    }
}

// 10bde290  an OPTRY region: copy the state range and the handler regions out of its EH info
void __fastcall RgnTranslateTry(REGION* r)
{
    int* info;
    int n = 0;
    int i;
    int* q;
    REGION** arr;

    if (r->try_kind != 2)
        goto rd_try_done;
    info = *(int**)((char*)TP(RG_TUP(r), 0x30) + 0xc);
    RG_FLAGS44(r) &= ~4u;
    for (q = (int*)info[8]; q != 0; q = (int*)*q)
        n++;
    arr = (REGION**)getmem(0, n * 4);
    RG(r, 0x28, int) = n;
    RG(r, 0x2c, REGION**) = arr;
    RG(r, 0x38, int) = info[4];
    RG(r, 0x3c, int) = info[5];
    RG(r, 0x40, int) = info[6];
    i = 0;
    for (q = (int*)info[8]; q != 0; q = (int*)*q) {
        TUPLE* p;
        REGION* h;
        for (p = ((SSR_LABEL*)q[4])->tuple->u.h.next; p != 0; p = p->u.h.next)
            if (IS_INSTR(p))
                break;
        h = TupGetRegion(p != 0 && p->u.h.opcode == 0x2e3 ? p->u.h.next : p);
        RG(r, 0x2c, REGION**)[i] = h;
        h->try_kind = i;
        i++;
    }
rd_try_done:
    ;
}

// 10bde340  a filter region: parent link, flag bits from the EH info, its paired except region
void __fastcall RgnTranslateFilter(REGION* r)
{
    RGNLIST* c;
    REGION* x;
    u32 bit1;

    RG(r, 0x24, REGION*) = r->parent;
    bit1 = (RG(RG_INFO(r), 0x48, u32) >> 4) * 2;
    RG(r, 0x2c, u32) ^= (bit1 ^ RG(r, 0x2c, u32)) & 2;
    RG(r, 0x2c, u32) ^= (RG(RG_INFO(r), 0x48, u32) ^ RG(r, 0x2c, u32)) & 1;
    if (RG(r, 0x28, REGION*) == 0) {
        x = 0;
        for (c = r->parent->children; c != 0 && (x = c->rgn, x->kind != 4); c = c->next)
            ;
        RG(r, 0x28, REGION*) = x;
        RG(x, 0x28, REGION*) = r;
        RG(RG(r, 0x24, REGION*), 0x2c, REGION*) = r;
        RG(RG(r, 0x24, REGION*), 0x28, REGION*) = x;
    }
}

// 10bde3b0  an except region: parent link, flag bit from the EH info, its paired filter region
void __fastcall RgnTranslateExcept(REGION* r)
{
    RGNLIST* c;
    REGION* x;

    RG(r, 0x24, REGION*) = r->parent;
    RG(r, 0x30, u32) = (RG(r, 0x30, u32) & ~1u) | ((RG(RG_INFO(r), 0x48, u32) >> 1) & 1);
    if (RG(r, 0x28, REGION*) == 0) {
        x = 0;
        for (c = r->parent->children; c != 0 && (x = c->rgn, x->kind != 6); c = c->next)
            ;
        RG(r, 0x28, REGION*) = x;
        RG(x, 0x28, REGION*) = r;
        RG(RG(r, 0x24, REGION*), 0x28, REGION*) = r;
        RG(RG(r, 0x24, REGION*), 0x2c, REGION*) = x;
    }
}

// 10bde400  delete the OPLEAVEs (0x2c8) that jump to the very next instruction (or merge with a preceding conditional
// branch to the same place); the others are turned into plain gotos (0x2c0)
void __fastcall RgnRemoveOpleave(FUNC* f, int unused)
{
    TUPLE* t;
    TUPLE* end;
    TUPLE* cur;
    int level = 0;

    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = t->u.h.next) {
        if (t->u.h.kind == TK_PRAGMA && t->u.h.opcode == 0x301)
            level++;
        TB(t, 0x1c) = (u8)level;
    }
    t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
    end = ((BLOCK*)f->fg->g.last)->end;
    for (;;) {
        TUPLE* lt;
        TUPLE* prevI;
        TUPLE* nextI;
        TUPLE* tgt;
        TUPLE* q;
        SSR* lssr;

        do {
            cur = t;
            if (cur == end)
                return;
            t = cur->u.h.next;
        } while (cur->u.h.opcode != 0x2c8);
        if (!(cur->u.instr.src->u.h.kind == TK_CODEADDR && (lssr = cur->u.instr.src->u.sym.u.ssr)->cls == 3 &&
              (lt = ((SSR_LABEL*)lssr)->tuple) != 0)) {
            cur->u.h.iflags &= ~8;
            cur->u.h.opcode = 0x2c0;
            continue;
        }
        // the instruction before the leave (skipping OPONERROR), if no label comes first
        for (prevI = cur->u.ins.prev; prevI != 0 && prevI->u.h.kind != TK_LABEL; prevI = prevI->u.ins.prev)
            if (IS_INSTR(prevI))
                goto have_prev;
        prevI = 0;
        goto prev_done;
    have_prev:
        while (prevI->u.h.opcode == 0x2c6) {
            prevI = prevI->u.ins.prev;
            for (;;) {
                if (prevI == 0 || prevI->u.h.kind == TK_LABEL) {
                    prevI = 0;
                    goto prev_done;
                }
                if (IS_INSTR(prevI))
                    break;
                prevI = prevI->u.ins.prev;
            }
        }
    prev_done:
        for (nextI = t; nextI != 0; nextI = nextI->u.h.next)
            if (IS_INSTR(nextI))
                break;
        if (f->regionTree->kind != 6 &&
            (cur->u.ins.region->kind != 5 || (cur->u.ins.region->flags & 1) != 0)) {
            for (tgt = lt->u.h.next; tgt != 0; tgt = tgt->u.h.next)
                if (IS_INSTR(tgt))
                    break;
            if (nextI != tgt) {
                if (prevI == 0)
                    goto scan;
                if (!IS_INSTR(prevI) || TupHasFallThrough(prevI) != 0) {
                    SSR* callee;
                    if (prevI->u.h.kind != TK_CALL || prevI->u.instr.src->u.h.kind != TK_CODEADDR ||
                        (callee = prevI->u.instr.src->u.sym.u.ssr)->cls != 4) {
                    check_branch:
                        if (prevI->u.h.kind == TK_BRANCH &&
                            (prevI->u.br.ccsetters != 0 || prevI->u.h.opcode == 0x2c6 || BR_MACH_LIVE(prevI->u.h.opcode)) &&
                            prevI->u.instr.src->u.h.kind == TK_CODEADDR &&
                            prevI->u.instr.src->u.sym.u.ssr->cls == 3 &&
                            ((SSR_LABEL*)prevI->u.instr.src->u.sym.u.ssr)->tuple != 0 &&
                            ((u8)prevI->u.h.type & 0xf) != 0 && ((u8)prevI->u.h.type & 0xf) < 0x11) {
                            TUPLE* btgt = ((SSR_LABEL*)prevI->u.instr.src->u.sym.u.ssr)->tuple;
                            if (TupFindNextInstr(lt) == TupFindNextInstr(btgt) && TB(cur, 0x1c) == TB(btgt, 0x1c)) {
                                TupInvertCBranch(prevI);
                                TupReplaceBranchTarget(prevI, lt, 0);
                                TupRemoveBranch(cur);
                                continue;
                            }
                        }
                        goto scan;
                    }
                    if (!(callee->flags & 0x80) && strcmp(callee->name, "_local_unwind") != 0)
                        goto check_branch;
                }
            }
        }
        if (((SSR_LABEL*)lssr)->refCount == 1 && !(TB(lssr, 0x43) & 1)) {
            if (t == lt)
                t = lt->u.h.next;
            lt->u.ins.prev->u.h.next = lt->u.h.next;
            lt->u.h.next->u.ins.prev = lt->u.ins.prev;
            TupFree(lt);
        }
        goto remove;
    scan:
        for (q = t; q != 0; q = q->u.h.next)
            if (IS_INSTR(q) || q->u.h.kind == TK_LABEL)
                break;
        if (q != lt || TB(cur, 0x1c) != TB(lt, 0x1c)) {
            cur->u.h.iflags &= ~8;
            cur->u.h.opcode = 0x2c0;
            continue;
        }
    remove:
        TupFreeList(cur->u.instr.src);
        cur->u.instr.src = 0;
        TupRemove(cur);
    }
}
