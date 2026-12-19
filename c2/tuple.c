// c2.dll tuple.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\tuple.obj): the IL tuple primitives.
// Built as C, /O2 /Gr (__fastcall default), /GL + /LTCG. Most functions here got LTCG custom register
// conventions in the original (noted per function as "regs: ..."); per-function status is in tuple.md.
#include "c2.h"

// c2's assert in tuple.c: bump the error count and stop with "internal compiler error" at the original
// tuple.c's line (passed literally so the constants match).
#define ICE_FILE C2_SRCDIR L"tuple.c"
#define TUP_ASSERT(e, line) C2_ASSERT(e, line)

// 0x10cec5b8: allocation size per kind (TK_*)
const int TupKindSize[TK_COUNT] = {
    12, 32, 32, 32, 32, 52, 52, 32, 28, 36, 28, 28, 28, 48, 48, 64,
    52, 52, 60, 64, 64, 52, 56, 40, 44, 36, 44, 56, 44, 24, 32, 16
};
static int TupCopyStamp;        // 0x10d09f6c (no public): marks the labels of one TupCopyUniqueList call

// NOINL / INL bracket functions in which the original inlines no tuple.c callee. Not original source: our probe
// has far fewer call sites than c2, so LTCG's inliner has budget left and inlines callees (TupAlloc above all,
// inlined at only 3 of its ~100 sites in the original) that the original calls. __declspec(noinline) on the
// callee would do it too, but then LTCG gives the callee a standard convention instead of its custom one.
#define NOINL __pragma(inline_depth(0))
#define NOINL1 __pragma(inline_depth(1))
#define INL __pragma(inline_depth())

// 10bf0a00 regs: kind in bl
TUPLE* TupAlloc(unsigned char kind)
{
    unsigned size = TupKindSize[kind];
    TUPLE* t = TupSizeFreeList[size];

    if (t) {
        TupSizeFreeList[size] = t->u.h.next;
    } else if (size + 4 > 0x40 || (t = TupSizeFreeList[size + 4]) == 0) {
        t = getmem(0, size);
        t->u.h.kind = kind;
        return t;
    } else {
        TupSizeFreeList[size + 4] = t->u.h.next;
    }
    memset(t, 0, size);
    t->u.h.kind = kind;
    return t;
}

// 10bf0a60
void TupFree(TUPLE* t)
{
    unsigned char kind = t->u.h.kind;
    unsigned size;
    TUPLE* p;

    if (PogoFlag)
        PogoTupRemove(t);
    switch (kind) {
    case TK_EA:
    case TK_INDIR:
        if (t->u.mem.base)
            TupFree(t->u.mem.base);
        if (t->u.mem.index)
            TupFree(t->u.mem.index);
        break;
    case TK_ENTRY:
        TupFreeList((TUPLE*)t->u.ins.x24.formals);
        break;
    case TK_TUPLIST:
        if (PogoFlag == 2) {
            for (p = t->u.tl.list; p; p = p->u.h.next)
                PogoTupRemove(p);
        }
        goto free_aux;
    case TK_CASE:
        TupRemoveFromBranchList(t, t->u.cs.label);
        break;
    case TK_SWITCH:
        if (t->u.sw.deflt)
            TupRemoveFromBranchList(t, t->u.sw.deflt);
        TupFreeList(t->u.sw.cases);
        goto free_ops;
    case TK_EHINSTR:
        switch (t->u.h.opcode) {
        case OPPUSHSTATE:
            EhFreeOPPUSHSTATE(t);
            break;
        case OPEHTRY:
            EhFreeOPEHTRY(t);
            break;
        case OPASSUME:
            goto free_aux;
        }
        goto free_ops;
    case TK_LABEL:
        TupFreeList(t->u.label.refs);
        t->u.ins.x24.label->tuple = 0;
        if (t->u.label.aliases)
            TupFreeList(t->u.label.aliases);
        break;
    case TK_INTRINSIC:
        if (t->u.intrin.intrin == 0x6eb) {
            t->u.h.kind = TK_CALL;
            t->u.h.opcode = OPCALL;
        }
        goto free_ops;
    case TK_BRANCH:
        switch (t->u.h.opcode) {
        case 0x2c2:
            SehFreeOPFINALLYCALL(t);
            break;
        case 0x2c3:
            SehFreeOPFINALLYRET(t);
            break;
        }
        if (TupHasBranchLabel(t))
            TupRemoveFromBranchList(t, ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple);
    free_aux:
        TupFreeList((TUPLE*)t->u.eh.aux);
        goto free_ops;
    case TK_INSTR:
    case TK_MBINSTR:
    case TK_CALL:
    case TK_RETURN:
    case TK_QUESTION:
    free_ops:
        TupFreeList(t->u.instr.src);
        TupFreeList(t->u.instr.dst);
        break;
    case TK_SPLITPOINT:
        if (t->u.ins.x20.split)
            SbvFree(t->u.ins.x20.split);
        break;
    case TK_REG: case TK_SYM: case TK_DATAADDR: case TK_CODEADDR: case TK_ICONST: case TK_8: case TK_FCONST:
    case TK_TEXT: case TK_REGSET: case TK_SYMSET: case TK_PRAGMA: case TK_EXIT: case TK_BLOCK: case TK_BRLIST:
    case TK_CCLIST:
        break;
    default:
        __assume(0);
    }
    size = TupKindSize[kind];
    t->u.h.next = TupSizeFreeList[size];
    TupSizeFreeList[size] = t;
}

// 10bf0c40 regs: t in esi
#pragma inline_depth(0)
int TupReadsVolatile(TUPLE* t)
{
    if (TKBIT(t) & TK_VOLMASK) {
        if (t->u.leaf.lflags & 0x40)
            goto yes;
    } else if (TUP_IS_INSTR(t)) {
        if (TupHasVolatileSrc(t) || TupHasVolatileDst(t))
            goto yes;
    }
    if ((TKBIT(t) & TK_MEMREF_MASK) && t->u.mem.base && TupHasVolatile(t->u.mem.base))
        goto yes;
    return 0;
yes:
    return 1;
}
#pragma inline_depth(254)

NOINL
// 10bf0ca0
__declspec(noinline) int TupHasVolatile(TUPLE* t)
{
    if (TKBIT(t) & TK_VOLMASK)
        return (t->u.leaf.lflags >> 6) & 1;
    if (TUP_IS_INSTR(t) && (TupHasVolatileSrc(t) || TupHasVolatileDst(t)))
        return 1;
    return 0;
}
INL

NOINL
// 10bf0cf0 regs: t in eax
__declspec(noinline) int TupHasVolatileSrc(TUPLE* t)
{
    TUPLE* l;
    for (l = t->u.instr.src; l; l = l->u.h.next)
        if (TupHasVolatile(l))
            return 1;
    return 0;
}
INL

// 10bf0d20 regs: t in eax
__declspec(noinline) int TupHasVolatileDst(TUPLE* t)
{
    TUPLE* l;
    for (l = t->u.instr.dst; l; l = l->u.h.next)
        if (TupHasVolatile(l))
            return 1;
    return 0;
}

// 10bf0d50 regs: t in edi, src flag on the stack
void TupRemoveVolatilePASes(TUPLE* t, int src)
{
    TUPLE* l;
    TUPLE* next;

    if (!GlobMemSym)
        return;
    if (src) {
        for (l = t->u.instr.src; l; l = next) {
            next = l->u.h.next;
            if (l->u.h.kind == TK_SYMSET && (l->u.leaf.lflags & 0x40))
                TupRemoveSrc(t, l);
        }
    } else {
        for (l = t->u.instr.dst; l; l = next) {
            next = l->u.h.next;
            if (l->u.h.kind == TK_SYMSET && (l->u.leaf.lflags & 0x40))
                TupRemoveDst(t, l);
        }
    }
}

// the two above as TupVolatilize has them inlined: TupHasVolatile inside, TupRemoveVolatilePASes with src == 0
__forceinline static int TupHasVolatileInl(TUPLE* t)
{
    if (TKBIT(t) & TK_VOLMASK)
        return (t->u.leaf.lflags & 0x40) != 0;
    if (TUP_IS_INSTR(t)) {
        TUPLE* l;
        for (l = t->u.instr.src; l; l = l->u.h.next)
            if (TupHasVolatile(l))
                return 1;
        return TupHasVolatileDst(t);
    }
    return 0;
}

__forceinline static int TupHasVolatileDstInl(TUPLE* t)
{
    TUPLE* l;
    for (l = t->u.instr.dst; l; l = l->u.h.next)
        if (TupHasVolatileInl(l))
            return 1;
    return 0;
}

__forceinline static void TupRemoveVolatileDstInl(TUPLE* t)
{
    if (GlobMemSym) {
        TUPLE* l;
        TUPLE* next;
        for (l = t->u.instr.dst; l; l = next) {
            next = l->u.h.next;
            if (l->u.h.kind == TK_SYMSET && (l->u.leaf.lflags & 0x40))
                TupRemoveDst(t, l);
        }
    }
}

// 10bf0dc0 regs: list in eax
__declspec(noinline) void TupFreeList(TUPLE* list)
{
    TUPLE* t = list;
    while (list) {
        list = list->u.h.next;
        if ((TKBIT(t) & TK_LEAF_MASK) && (TKBIT(t) & TK_MEMREF_MASK) && !(t->u.leaf.lflags2 & 0x20)) {
            t->u.mem.base = 0;
            t->u.mem.index = 0;
        }
        TupFree(t);
        t = list;
    }
}

// 10bf0e10
__forceinline void TupInsertAfter(TUPLE* a, TUPLE* b)
{
    b->u.h.next = a->u.h.next;
    a->u.h.next = b;
    b->u.ins.prev = a;
    b->u.h.next->u.ins.prev = b;
}

// 10bf0e20
__forceinline void TupInsertBefore(TUPLE* a, TUPLE* b)
{
    b->u.ins.prev = a->u.ins.prev;
    a->u.ins.prev = b;
    b->u.h.next = a;
    b->u.ins.prev->u.h.next = b;
}

// 10bf0e40
void TupInsertListAfter(TUPLE* t, TUPLE* list)
{
    TUPLE* n = t->u.h.next;
    t->u.h.next = list;
    list->u.ins.prev = t;
    if (n) {
        TUPLE* l = list->u.h.next;
        while (l) {
            list = l;
            l = l->u.h.next;
        }
        list->u.h.next = n;
        n->u.ins.prev = list;
    }
}

// 10bf0e70 regs: t in eax
void TupUnlink(TUPLE* t)
{
    if (t->u.ins.prev)
        t->u.ins.prev->u.h.next = t->u.h.next;
    if (t->u.h.next)
        t->u.h.next->u.ins.prev = t->u.ins.prev;
    t->u.ins.prev = 0;
    t->u.h.next = 0;
}

// 10bf0ea0 regs: t in eax, after in edx
void TupMoveAfter(TUPLE* t, TUPLE* after)
{
    TupUnlink(t);
    TupInsertAfter(after, t);
}

// 10bf0ee0 regs: t in eax, before in edx
void TupMoveBefore(TUPLE* t, TUPLE* before)
{
    if (t->u.ins.prev)
        t->u.ins.prev->u.h.next = t->u.h.next;
    if (t->u.h.next)
        t->u.h.next->u.ins.prev = t->u.ins.prev;
    t->u.ins.prev = 0;
    t->u.h.next = 0;
    TupInsertBefore(before, t);
}

// 10bf0f20 regs: first in eax, last in edx, before in esi
void TupMoveRangeBefore(TUPLE* first, TUPLE* last, TUPLE* before)
{
    if (first->u.ins.prev)
        first->u.ins.prev->u.h.next = last->u.h.next;
    if (last->u.h.next)
        last->u.h.next->u.ins.prev = first->u.ins.prev;
    first->u.ins.prev = before->u.ins.prev;
    before->u.ins.prev = last;
    last->u.h.next = before;
    first->u.ins.prev->u.h.next = first;
}

// 10bf0f50 regs: leaf in edi, instr on the stack
void TupUnlinkMemRefRegs(TUPLE* instr, TUPLE* leaf)
{
    TUPLE* r = leaf->u.mem.base;
    if (r && !(leaf->u.leaf.lflags2 & 0x20)) {
        r->u.leaf.lflags &= ~0x20;
        TupUnlinkSrc(instr, r);
        r->u.leaf.lflags |= 0x30;
    }
    r = leaf->u.mem.index;
    if (r && !(leaf->u.leaf.lflags2 & 0x20)) {
        r->u.leaf.lflags &= ~0x20;
        TupUnlinkSrc(instr, r);
        r->u.leaf.lflags |= 0x30;
    }
}

// 10bf0fa0
NOINL
__declspec(noinline) void TupUnlinkSrc(TUPLE* instr, TUPLE* leaf)
{
    TUPLE* p = 0;
    TUPLE* l;
    int m;

    for (l = instr->u.instr.src; l; l = l->u.h.next) {
        if (l == leaf)
            break;
        p = l;
    }
    if (p)
        p->u.h.next = leaf->u.h.next;
    else
        instr->u.instr.src = leaf->u.h.next;
    m = TKBIT(leaf);
    leaf->u.h.next = 0;
    if (m & TK_LEAF_MASK)
        leaf->u.leaf.lflags &= ~0x10;
    if (m & TK_MEMREF_MASK)
        TupUnlinkMemRefRegs(instr, leaf);
}
INL

// 10bf1000
void TupUnlinkDst(TUPLE* instr, TUPLE* leaf)
{
    TUPLE* p = 0;
    TUPLE* l;

    for (l = instr->u.instr.dst; l; l = l->u.h.next) {
        if (l == leaf)
            break;
        p = l;
    }
    if (p)
        p->u.h.next = leaf->u.h.next;
    else
        instr->u.instr.dst = leaf->u.h.next;
    leaf->u.h.next = 0;
    if (TKBIT(leaf) & TK_LEAF_MASK)
        leaf->u.leaf.lflags &= ~0x10;
}

// 10bf1050
__declspec(noinline) void TupRemove(TUPLE* t)
{
    t->u.ins.prev->u.h.next = t->u.h.next;
    t->u.h.next->u.ins.prev = t->u.ins.prev;
    TupFree(t);
}

// release an EH/SEH label's side data (inlined twice into TupRemoveLabel)
__forceinline static void FreeEhLabel(SSR_LABEL* s)
{
    if (s->subcls != 'G') {
        if (s->subcls == 'S')
            free_seh_label(s, 0);
        else if (s->subcls == 'V')
            EhFreeLabel(s);
    }
}

// 10bf1070 regs: lab on the stack
void TupRemoveLabel(TUPLE* lab)
{
    SSR_LABEL* s = lab->u.ins.x24.label;
    TUPLE* p;
    TUPLE* n;

    if (s->subcls == 0 || s->subcls == 'Z') {
        if (s->subcls == 'Z' && s->name == 0)
            s->name = pstrdup(namestring2((SSR*)s, 0), 0);
        p = TupAlloc(TK_PRAGMA);
        p->u.h.opcode = OPUSERLABEL;
        p->u.ins.line = 0;
        p->u.ins.x20.operand = s;
        for (n = lab->u.h.next; n; n = n->u.h.next)
            if (TUP_IS_INSTR(n))
                break;
        if (!n)
            n = lab;
        TupInsertBefore(n, p);
    }
    if (s->rest[0] & 1)             // SSR_LABEL +0x43 bit0: has EH side data
        FreeEhLabel(lab->u.ins.x24.label);
    for (n = lab->u.label.aliases; n; n = n->u.h.next)
        FreeEhLabel(n->u.ins.x24.label);
    NOINL
    TupRemove(lab);
    INL
    _ReadWriteBarrier();   // keep TupRemove as a call, not a tail jmp
}

NOINL
// 10bf1150 regs: t in esi
__declspec(noinline) void TupRemoveBranch(TUPLE* t)
{
    TupFreeList(t->u.br.ccsetters);
    t->u.br.ccsetters = 0;
    TupRemove(t);
}
INL

NOINL
// 10bf1170 regs: t in esi
void TupRemoveSwitch(TUPLE* t)
{
    TupFreeList(t->u.sw.cases);
    t->u.sw.cases = 0;
    TupRemove(t);
}
INL

// 10bf1190 regs: first in eax, end in ebx
void TupRemoveRange(TUPLE* first, TUPLE* end)
{
    TUPLE* t = first;
    TUPLE* next;

    while (t != end) {
        next = t->u.h.next;
        switch (t->u.h.kind) {
        case TK_LABEL:
            TupRemoveLabel(t);
            break;
        case TK_BRANCH:
            TupFreeList(t->u.br.ccsetters);
            t->u.br.ccsetters = 0;
            TupRemove(t);
            break;
        case TK_SWITCH:
            TupFreeList(t->u.sw.cases);
            t->u.sw.cases = 0;
            TupRemove(t);
            break;
        default:
            TupRemove(t);
            break;
        }
        t = next;
    }
}

// 10bf1240 regs: old in ecx, t in eax
void TupReplace(TUPLE* old, TUPLE* t)
{
    TupInsertBefore(old, t);
    TupRemove(old);
}

// 10bf1270
NOINL
TUPLE* TupCopy(TUPLE* t)
{
    unsigned char kind = t->u.h.kind;
    TUPLE* n = TupAlloc(kind);
    TUPLE* l;
    TUPLE* d;
    TUPLE* c;
    TUPLE* head;
    TUPLE* last;
    char memref;

    memcpy(n, t, TupKindSize[kind]);
    n->u.h.next = 0;
    switch (kind) {
    case TK_DATAADDR: case TK_CODEADDR: case TK_ICONST: case TK_8: case TK_FCONST: case TK_REGSET: case TK_SYMSET:
        n->u.leaf.lflags &= ~0x10;
        break;
    case TK_REG:
    case TK_SYM:
        n->u.leaf.lflags2 &= ~0x10;
        n->u.leaf.lflags &= ~0x30;
        break;
    case TK_EA:
    case TK_INDIR:
        if (t->u.mem.base) {
            n->u.mem.base = TupCopy(t->u.mem.base);
            n->u.mem.base->u.leaf.lflags |= 0x10;
            n->u.mem.base->u.leaf.lflags |= 0x20;
        }
        if (t->u.mem.index) {
            n->u.mem.index = TupCopy(t->u.mem.index);
            n->u.mem.index->u.leaf.lflags |= 0x10;
            n->u.mem.index->u.leaf.lflags |= 0x20;
        }
        n->u.leaf.lflags &= ~0x10;
        n->u.mem.align = t->u.mem.align;
        break;
    case TK_INSTR: case TK_MBINSTR: case TK_CALL: case TK_RETURN: case TK_QUESTION: case TK_BRANCH:
    case TK_INTRINSIC: case TK_SWITCH: case TK_EHINSTR: case TK_TUPLIST:
        if (t->u.h.kind == TK_TUPLIST) {
            n->u.tl.list = TupCopyUniqueTupleList(t->u.tl.list);
        } else if (t->u.h.kind == TK_EHINSTR) {
            if (t->u.h.opcode == OPPUSHSTATE) {
                if (((EHSTATE*)t->u.eh.aux)->ehinfo)
                    ((EHSTATE*)n->u.eh.aux)->ehinfo = new_copy_ehinfo(((EHSTATE*)t->u.eh.aux)->ehinfo);
            } else if (t->u.h.opcode == OPASSUME && t->u.eh.aux) {
                n->u.eh.aux = TupCopyUniqueList(t->u.eh.aux);
            }
        } else if (t->u.h.opcode == 0x2c2) {
            SehCopyOPFINALLYCALL(t, n);
        }
        memref = 0;
        if ((l = t->u.instr.src) != 0) {
            d = n->u.instr.src = TupCopy(l);
            if (TKBIT(d) & TK_LEAF_MASK)
                d->u.leaf.lflags |= 0x10;
            for (l = l->u.h.next; l; l = l->u.h.next) {
                if ((TKBIT(l) & TK_LEAF_MASK) && (l->u.leaf.lflags & 0x20)) {
                    memref = 1;         // memref registers: re-attached below
                } else {
                    d->u.h.next = TupCopy(l);
                    d = d->u.h.next;
                    if (TKBIT(d) & TK_LEAF_MASK)
                        d->u.leaf.lflags |= 0x10;
                }
            }
        }
        if ((l = t->u.instr.dst) != 0) {
            d = n->u.instr.dst = TupCopy(l);
            if (TKBIT(d) & TK_LEAF_MASK)
                d->u.leaf.lflags |= 0x10;
            for (l = l->u.h.next; l; l = l->u.h.next) {
                d->u.h.next = TupCopy(l);
                d = d->u.h.next;
                if (TKBIT(d) & TK_LEAF_MASK)
                    d->u.leaf.lflags |= 0x10;
            }
        }
        if (memref)
            TupAppendSrcInstrMemRefRegs(n);
        if (n->u.h.kind == TK_BRANCH && n->u.instr.src->u.h.kind == TK_CODEADDR
            && n->u.instr.src->u.sym.u.ssr->cls == 3 && ((SSR_LABEL*)n->u.instr.src->u.sym.u.ssr)->tuple) {
            TupAddToBranchList(((SSR_LABEL*)n->u.instr.src->u.sym.u.ssr)->tuple, n);
        } else if (n->u.h.kind == TK_SWITCH) {
            TupAddToBranchList(n->u.sw.deflt, n);
            head = 0;
            last = 0;
            for (c = n->u.sw.cases; c; c = c->u.h.next) {
                d = TupMakeCaseListNext(n, c->u.cs.v10, c->u.cs.v0c, c->u.cs.label, 0);
                if (!head)
                    head = d;
                else
                    last->u.h.next = d;
                last = d;
            }
            n->u.sw.cases = head;
        }
        if (n->u.h.kind == TK_BRANCH && n->u.br.ccsetters)
            n->u.br.ccsetters = TupCopyCondSetterList(n);
        // fall through
    case TK_PRAGMA: case TK_ENTRY: case TK_EXIT: case TK_BLOCK: case TK_LABEL: case TK_SPLITPOINT:
        n->u.ins.prev = 0;
        break;
    default:
        __assume(0);
    }
    if (PogoFlag && TUP_IS_INSTR(t))
        PogoTupCopy(0, n, t);
    return n;
}
INL

// 10bf1530 regs: list in eax
TUPLE* TupCopyList(TUPLE* list)
{
    TUPLE* head = TupCopy(list);
    TUPLE* d = head;
    TUPLE* t;

    for (t = list->u.h.next; t; t = t->u.h.next) {
        d->u.h.next = TupCopy(t);
        d->u.h.next->u.ins.prev = d;
        d = d->u.h.next;
    }
    return head;
}

// the copy in newList of t, which is in oldList (inlined into TupCopyUniqueList)
__forceinline static TUPLE* TupCorresponding(TUPLE* oldList, TUPLE* newList, TUPLE* t)
{
    TUPLE* o;
    TUPLE* n = newList;

    for (o = oldList; o != t && o; o = o->u.h.next)
        n = n->u.h.next;
    TUP_ASSERT(n->u.h.kind == TK_LABEL, 0x842);
    return n;
}

// 10bf1560 regs: list on the stack
TUPLE* TupCopyUniqueList(TUPLE* list)
{
    int stamp = ++TupCopyStamp;
    TUPLE* t;
    TUPLE* head;
    TUPLE* d;
    TUPLE* lab;
    TUPLE* c;

    t = list;
    do {
        if (TUP_IS_INSTR(t))
            TupClearRenameTmpSyms(t);
        else if (t->u.h.kind == TK_LABEL)
            t->u.label.f34 = stamp;
        t = t->u.h.next;
    } while (t);

    head = TupCopyOneUnique(list, 0);
    d = head;
    for (t = list->u.h.next; t; t = t->u.h.next) {
        d->u.h.next = TupCopyOneUnique(t, 0);
        d->u.h.next->u.ins.prev = d;
        d = d->u.h.next;
    }

    for (t = head; t; t = t->u.h.next) {
        if (t->u.h.kind == TK_BRANCH) {
            if (t->u.instr.src->u.h.kind == TK_CODEADDR && t->u.instr.src->u.sym.u.ssr->cls == 3
                && (lab = ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple) != 0) {
                TUP_ASSERT(lab->u.h.kind == TK_LABEL, 1999);
                if (lab->u.label.f34 == stamp)
                    TupReplaceBranchTarget(t, TupCorresponding(list, head, lab), 0);
            }
        } else if (t->u.h.kind == TK_SWITCH) {
            TupRemoveFromBranchList(t, t->u.sw.deflt);
            t->u.sw.deflt = TupCorresponding(list, head, t->u.sw.deflt);
            TupAddToBranchList(t->u.sw.deflt, t);
            for (c = t->u.sw.cases; c; c = c->u.h.next) {
                TupRemoveFromBranchList(c, c->u.cs.label);
                c->u.cs.label = TupCorresponding(list, head, c->u.cs.label);
                TupAddToBranchList(c->u.cs.label, c);
            }
        }
    }
    return head;
}

// 10bf1860 regs: list in eax
TUPLE* TupCopyUniqueTupleList(TUPLE* list)
{
    TUPLE* head = TupCopyOneUnique(list, 0);
    TUPLE* d = head;
    TUPLE* t;

    for (t = list->u.h.next; t; t = t->u.h.next) {
        d->u.h.next = TupCopyOneUnique(t, 0);
        d->u.h.next->u.ins.prev = d;
        d = d->u.h.next;
    }
    return head;
}

// a renamed symbol's copy: the base's rename, or an equivalence of it at the same place
#define RENAMED_SYM(s) ((s)->size ? SymMakeEquiv(SYM_RENAME((s)->base), (s)->ty, (s)->size, \
                                                 (s)->offset - (s)->base->offset) \
                                  : SYM_RENAME(s))

// set s's defining tuple (SymSetSyDef walks the equivalence class)
__forceinline static void TupSetSyDef(SYM* s, TUPLE* t)
{
    if (!s->base->equivNext)
        s->def = t;
    else
        SymSetSyDef(s, t);
}

// 10bf1890 regs: t on the stack (the second parameter is unused)
// hand-written inlined SymSetSyDef walk: the original inlines it at the first dst site and in src, calls it at the 2nd dst site
#define SETSYDEF_WALK(sym, newdef) do {                                                \
        if (!(sym)->base->equivNext) (sym)->def = (newdef);                            \
        else { SYM* m; for (m = (sym)->base; m; m = m->equivNext)                     \
            if (m == (sym) || (m->offset < (sym)->size + (sym)->offset &&            \
                              (sym)->offset < m->size + m->offset)) m->def = (newdef);\
        }                                                                            \
    } while (0)
NOINL
TUPLE* TupCopyOneUnique(TUPLE* t, int unused)
{
    TUPLE* n = TupCopy(t);
    TUPLE* l;
    SYM* old;
    SYM* s;
    SYM* r;

    if (t->u.h.kind == TK_LABEL) {
        n->u.ins.x24.label = newlabel();
        n->u.ins.x24.label->tuple = n;
        n->u.label.refs = 0;
    }
    if (!TUP_IS_INSTR(n))
        return n;
    for (l = n->u.instr.dst; l; l = l->u.h.next) {
        if ((TKBIT(l) & TK_SYMREF_MASK) && (old = l->u.reg.sym)->def) {
            s = TupSetRenameTmpSym(old);
            l->u.reg.sym = s;
            SETSYDEF_WALK(s, n);
            if (l->u.h.kind == TK_REG) {
                r = l->u.reg.reg;
                if (r->kind == SK_TMP && r->def) {
                    if (r == old) {
                        l->u.reg.reg = l->u.reg.sym;
                    } else {
                        r = TupSetRenameTmpSym(r);
                        l->u.reg.reg = r;
                        SymSetSyDef(r, n);
                    }
                } else {
                    TUP_ASSERT(r->kind == SK_REG, 0x877);
                }
            }
        } else if (l->u.h.kind == TK_REG && (l->u.reg.sym->fl7 & 0x40)) {
            s = TupSetRenameTmpSym(l->u.reg.sym);
            l->u.reg.sym = s;
            if (l->u.h.kind == TK_REG) {
                if (l->u.reg.reg->fl7 & 0x40)
                    l->u.reg.reg = s;
                else
                    TUP_ASSERT(l->u.reg.reg->kind == SK_REG, 0x888);
            }
        }
    }
    for (l = n->u.instr.src; l; l = l->u.h.next) {
        if ((TKBIT(l) & TK_SYMREF_MASK) && (old = l->u.reg.sym)->def) {
            s = RENAMED_SYM(old);
            l->u.reg.sym = s;
            if (l->u.h.kind == TK_REG) {
                r = l->u.reg.reg;
                if (r->kind == SK_TMP && r->def) {
                    if (r == old)
                        l->u.reg.reg = s;
                    else
                        l->u.reg.reg = RENAMED_SYM(r);
                } else {
                    TUP_ASSERT(r->kind == SK_REG, 0x89c);
                }
            }
        } else if (l->u.h.kind == TK_REG && ((old = l->u.reg.sym)->fl7 & 0x40)) {
            s = RENAMED_SYM(old);
            l->u.reg.sym = s;
            if (l->u.h.kind == TK_REG) {
                if (l->u.reg.reg->fl7 & 0x40)
                    l->u.reg.reg = s;
                else
                    TUP_ASSERT(l->u.reg.reg->kind == SK_REG, 0x8ab);
            }
        }
    }
    if (n->u.h.kind == TK_BRANCH && n->u.br.ccsetters) {
        n->u.br.ccsetters = 0;
        TupMakeCondSetterList(n, n->u.instr.src->u.h.next->u.reg.sym->def);
    }
    if (PogoFlag == 1 && TUP_IS_INSTR(t))
        PogoTupCopy(1, n, t);
    return n;
}

// 10bf1be0 regs: t on the stack. Clears the rename of every single-def temp t defines or uses.
void TupClearRenameTmpSyms(TUPLE* t)
{
    TUPLE* l = t->u.instr.dst;
    int pass = 0;
    SYM* s;

    for (;;) {
        if (!l) {
            if (pass++)
                return;
            l = t->u.instr.src;
            if (!l)
                return;
        }
        if (((TKBIT(l) & TK_SYMREF_MASK) && (s = l->u.reg.sym)->def)
            || (l->u.h.kind == TK_REG && ((s = l->u.reg.sym)->fl7 & 0x40))) {
            SYM_RENAME(s->base) = 0;
            if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_TMP && l->u.reg.reg->def
                && l->u.reg.reg != l->u.reg.sym)
                SYM_RENAME(l->u.reg.reg->base) = 0;
        }
        l = l->u.h.next;
    }
}

// 10bf1c60 regs: s on the stack
SYM* TupSetRenameTmpSym(SYM* s)
{
    SYM* b = s->base;

    if (!SYM_RENAME(b)) {
        if (s->fl7 & 0x40) {
            SYM_RENAME(b) = SymMakeTmpReg(b->ty);
            SYM_RENAME(b)->fl7 |= 0x40;
        } else {
            SYM_RENAME(b) = SymMakeTmpReg(b->ty);
        }
    }
    if (!s->size)
        return SYM_RENAME(b);
    return SymMakeEquiv(SYM_RENAME(b), s->ty, s->size, s->offset - s->base->offset);
}

// 10bf1cd0 regs: l in eax
TUPLE* TupUseLeaf(TUPLE* l)
{
    if (TKBIT(l) & TK_LEAF_MASK) {
        if (l->u.leaf.lflags & 0x10)
            l = TupCopy(l);
        l->u.leaf.lflags |= 0x10;
    }
    return l;
}

NOINL
// 10bf1d00 regs: ty in edi, value on the stack
TUPLE* TupMakeIntConst(TY ty, __int64 value)
{
    TUPLE* t = TupAlloc(TK_ICONST);
    t->u.h.opcode = OPICONST;
    t->u.h.type = ty;
    t->u.icon.value = TupFixIval(value, ty);
    return t;
}
INL

NOINL
// 10bf1d40 regs: value on the stack
__declspec(noinline) TUPLE* TupMakeRegSet(unsigned value)
{
    TUPLE* t = TupAlloc(TK_REGSET);
    t->u.h.opcode = OPREGSET;
    t->u.set.value = value;
    return t;
}
INL

NOINL
// 10bf1d60 regs: pas in eax
TUPLE* TupMakeSymSet(unsigned pas)
{
    TUPLE* t = TupAlloc(TK_SYMSET);
    t->u.h.opcode = OPSYMSET;
    t->u.h.type = 0x8000;
    t->u.set.value = pas;
    if (PasReferencedByIndirOrSymset) {
        SBVNODE* node = SbvGetOrAddNode(PasReferencedByIndirOrSymset, pas);
        unsigned __int64 mask = BIT_masks[pas & 63];

        node->bits |= mask;
    }
    return t;
}
INL

NOINL
// 10bf1db0 regs: value in esi, ty on the stack
__declspec(noinline) TUPLE* TupMakeFloatConst(TY ty, const u32* value)
{
    TUPLE* t = TupAlloc(TK_FCONST);
    t->u.h.opcode = OPFCONST;
    t->u.h.type = ty;
    t->u.fcon.value[0] = value[0];
    t->u.fcon.value[1] = value[1];
    t->u.fcon.value[2] = value[2];
    return t;
}
INL

NOINL
// 10bf1de0 regs: all on the stack
TUPLE* TupMakeReg(unsigned opcode, TY ty, SYM* sym, SYM* reg)
{
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.reg.sym = sym;
    t->u.reg.reg = reg;
    return t;
}
INL

NOINL
// 10bf1e10 regs: all on the stack
TUPLE* TupMakeDataAddr(unsigned opcode, SYM* sym)
{
    TUPLE* t = TupAlloc(TK_DATAADDR);
    t->u.h.opcode = opcode;
    t->u.h.type = TyPtrType;
    t->u.sym.u.sym = sym;
    return t;
}
INL

NOINL
// 10bf1e40 regs: all on the stack
__forceinline TUPLE* TupMakeCodeAddr(unsigned opcode, SSR* ssr)
{
    TUPLE* t = TupAlloc(TK_CODEADDR);
    t->u.h.opcode = opcode;
    t->u.h.type = TyPtrType;
    t->u.sym.u.ssr = ssr;
    return t;
}
INL

NOINL
// 10bf1e70 regs: all on the stack
TUPLE* TupMakeSym(unsigned opcode, TY ty, SYM* sym)
{
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.sym.u.sym = sym;
    return t;
}
INL

NOINL
// 10bf1ea0 regs: sym in esi
TUPLE* TupMakeSymSimple(SYM* sym)
{
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.opcode = SymExtractOpcode[sym->kind];
    t->u.h.type = sym->ty;
    t->u.sym.u.sym = sym;
    return t;
}
INL

// 10bf1ed0 regs: base in eax, the rest on the stack
NOINL
TUPLE* TupMakeEa(unsigned opcode, TY ty, SYM* sym, int disp, TUPLE* base, TUPLE* index)
{
    TUPLE* t = TupAlloc(TK_EA);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.mem.sym = sym;
    t->u.mem.disp = disp;
    if (base) {
        if (TKBIT(base) & TK_LEAF_MASK) {
            if (base->u.leaf.lflags & 0x10)
                base = TupCopy(base);
            base->u.leaf.lflags |= 0x10;
        }
        base->u.leaf.lflags |= 0x20;
        t->u.mem.base = base;
    }
    if (index) {
        if (TKBIT(index) & TK_LEAF_MASK) {
            if (index->u.leaf.lflags & 0x10)
                index = TupCopy(index);
            index->u.leaf.lflags |= 0x10;
        }
        index->u.leaf.lflags |= 0x20;
        t->u.mem.index = index;
    }
    return t;
}
INL

// 10bf1f70 regs: base in eax, the rest on the stack
__declspec(noinline) TUPLE* TupMakeIndir(unsigned opcode, TY ty, SYM* sym, int disp, TUPLE* base, TUPLE* index, unsigned pas,
                    unsigned char align)
{
    TUPLE* t = TupAlloc(TK_INDIR);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.mem.sym = sym;
    t->u.mem.disp = disp;
    t->u.mem.pas = pas;
    if (base) {
        base = TupUseLeaf(base);
        base->u.leaf.lflags |= 0x20;
        t->u.mem.base = base;
    }
    if (index) {
        index = TupUseLeaf(index);
        index->u.leaf.lflags |= 0x20;
        t->u.mem.index = index;
    }
    if (align == 0xff || (TY_SIZE(ty) && ((__int64)1 << (align - 1)) > TY_SIZE(ty)))
        t->u.mem.align = MscRestrictAlign(ty, log2(TY_SIZE(ty) ? 2 * TY_SIZE(ty) - 1 : 8) + 1);
    else
        t->u.mem.align = align;
    return t;
}

// 10bf20c0 regs: l in eax
__declspec(noinline) void TupChangeToSym(TUPLE* l)
{
    l->u.reg.reg = 0;
    l->u.h.kind = TK_SYM;
    l->u.h.opcode = SymExtractOpcode[l->u.reg.sym->kind];
}

// clear s's defining tuple (inlined SymSetSyDef(s, 0) when s has no equivalences)
__forceinline static void TupClearSyDef(SYM* s)
{
    if (!s->base->equivNext)
        s->def = 0;
    else
        SymSetSyDef(s, 0);
}

// 10bf20e0 regs: t in eax. A single-def temp (t's dst) gets a second def: make it a memory variable.
// SymSetSyDef(s, 0) as LTCG inlined it here (clear the def of s and of the overlapping members of its class).
__forceinline static void ChangeSDSUClearDef(SYM* s)
{
    SYM* e = s->base;

    if (!e->equivNext) {
        s->def = 0;
        return;
    }
    for (; e; e = e->equivNext)
        if (e == s || (e->offset < s->offset + s->size && s->offset < e->offset + e->size))
            e->def = 0;
}
void TupChangeSDSUtoSDMU(TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    TUPLE* use;

    TupFindUseSym(t, d->u.reg.sym, &use);
    if (d->u.h.kind != TK_SYM) {
        d->u.reg.reg = 0;
        d->u.h.kind = TK_SYM;
        d->u.h.opcode = SymExtractOpcode[(*(SYM* volatile*)&d->u.reg.sym)->kind];
    }
    if (use->u.h.kind != TK_SYM) {
        use->u.reg.reg = 0;
        use->u.h.kind = TK_SYM;
        use->u.h.opcode = SymExtractOpcode[use->u.reg.sym->kind];
    }
    ChangeSDSUClearDef(d->u.reg.sym);
}

// 10bf2180
TUPLE* TupChangeSDSULeafToBLT(TUPLE* l)
{
    SYM* s;

    if (l->u.h.kind == TK_INDIR) {
        if (l->u.mem.base && (TKBIT(l->u.mem.base) & TK_SYMREF_MASK) && l->u.mem.base->u.reg.sym->def)
            TupChangeSDSULeafToBLT(l->u.mem.base);
        if (l->u.mem.index && (TKBIT(l->u.mem.index) & TK_SYMREF_MASK) && l->u.mem.index->u.reg.sym->def)
            TupChangeSDSULeafToBLT(l->u.mem.index);
        return l;
    }
    if (((TKBIT(l) & TK_SYMREF_MASK) && (s = l->u.reg.sym)->def)
        || (l->u.h.kind == TK_REG && ((s = l->u.reg.sym)->fl7 & 0x40))) {
        if (!(s->fl7 & 0x40)) {
            TupClearSyDef(s);
            s->fl7 |= 0x40;
        }
    }
    return l;
}

// 10bf2230 regs: l in esi, ty in edi
__declspec(noinline) TUPLE* TupChangeLeafType(TUPLE* l, TY ty)
{
    switch (l->u.h.kind) {
    case TK_REG:
    case TK_SYM:
        l->u.reg.sym = SymMakeEquiv(l->u.reg.sym, ty, 0, 0);
        break;
    case TK_DATAADDR:
    case TK_CODEADDR:
    case TK_INDIR:
        break;
    case TK_ICONST:
        l->u.icon.value = TupFixIval(l->u.icon.value, ty);
        break;
    default:
        __assume(0);
    }
    l->u.h.type = ty;
    return l;
}

// 10bf2290 regs: br in esi, setter on the stack
NOINL
void TupMakeCondSetterList(TUPLE* br, TUPLE* setter)
{
    TUPLE* c = TupAlloc(TK_CCLIST);
    c->u.ccl.setter = setter;
    c->u.h.next = br->u.br.ccsetters;
    br->u.br.ccsetters = c;
}
INL

// 10bf22b0 regs: br in eax
TUPLE* TupCopyCondSetterList(TUPLE* br)
{
    TUPLE* s = br->u.br.ccsetters;
    TUPLE* head;
    TUPLE* d;
    TUPLE* c;

    if (!s)
        return 0;
    head = d = TupAlloc(TK_CCLIST);
    d->u.ccl.setter = s->u.ccl.setter;
    for (s = s->u.h.next; s; s = s->u.h.next) {
        c = TupAlloc(TK_CCLIST);
        c->u.ccl.setter = s->u.ccl.setter;
        d->u.h.next = c;
        d = c;
    }
    d->u.h.next = 0;
    return head;
}

// 10bf2350 regs: label in eax, the rest on the stack
NOINL
TUPLE* TupMakeCaseListNext(TUPLE* sw, int v10, int v0c, TUPLE* label, TUPLE* next)
{
    TUPLE* c = TupAlloc(TK_CASE);
    TUPLE* n;

    c->u.cs.label = label;
    c->u.cs.v10 = v10;
    c->u.cs.v0c = v0c;
    c->u.cs.sw = sw;
    c->u.h.next = next;
    sw->u.sw.cases = c;
    n = TupAlloc(TK_BRLIST);
    n->u.brl.tup = c;
    if (!label->u.label.refs)
        label->u.label.refs = n;
    else
        label->u.label.refs->u.brl.tail->u.h.next = n;
    label->u.label.refs->u.brl.tail = n;
    label->u.ins.x24.label->refCount++;
    return c;
}
INL

// 10bf23c0 regs: l in eax, instr in esi, before in edi
__declspec(noinline) void TupInsertBeforeSrc(TUPLE* instr, TUPLE* before, TUPLE* l)
{
    TUPLE* p;
    TUPLE* s;

    l = TupUseLeaf(l);
    if (instr->u.instr.src == before) {
        l->u.h.next = before;
        instr->u.instr.src = l;
        return;
    }
    p = 0;
    for (s = instr->u.instr.src; s && s != before; s = s->u.h.next)
        p = s;
    l->u.h.next = before;
    p->u.h.next = l;
}

// 10bf2410
TUPLE* TupReverseList(TUPLE* t)
{
    TUPLE* r = 0;
    while (t) {
        TUPLE* p = t;
        t = t->u.h.next;
        p->u.h.next = r;
        r = p;
    }
    return r;
}

#define IS_VOLATILE_PAS(s) ((s)->u.h.kind == TK_SYMSET && ((s)->u.leaf.lflags & 0x40))

// 10bf2430 regs: instr in ecx, l in eax. Appends before the trailing volatile PASes; returns the last added.
TUPLE* TupAppendSrc(TUPLE* instr, TUPLE* l)
{
    TUPLE* p;
    TUPLE* first;
    TUPLE* s;

    l = TupUseLeaf(l);
    first = instr->u.instr.src;
    if (first && !IS_VOLATILE_PAS(first))
        for (p = first; p; p = p->u.h.next) {
            if (!p->u.h.next || IS_VOLATILE_PAS(p->u.h.next)) {
                s = p->u.h.next;
                p->u.h.next = l;
                goto linked;
            }
        }
    s = first;
    instr->u.instr.src = l;
linked:
    if ((TKBIT(l) & TK_MEMREF_MASK) && !(l->u.leaf.lflags2 & 0x20))
        TupAppendSrcMemRefRegs(instr, l);
    if (s) {
        while (l->u.h.next)
            l = l->u.h.next;
        l->u.h.next = s;
    }
    return l;
}

// 10bf24f0 regs: instr in ecx, l in eax
TUPLE* TupPrependSrc(TUPLE* instr, TUPLE* l)
{
    l = TupUseLeaf(l);
    l->u.h.next = instr->u.instr.src;
    instr->u.instr.src = l;
    if ((TKBIT(l) & TK_MEMREF_MASK) && !(l->u.leaf.lflags2 & 0x20))
        TupAppendSrcMemRefRegs(instr, l);
    return l;
}

// 10bf2560 regs: instr in ecx, l in eax
__declspec(noinline) TUPLE* TupAppendDst(TUPLE* instr, TUPLE* l)
{
    TUPLE* p;
    TUPLE* first;
    TUPLE* s;

    l = TupUseLeaf(l);
    first = instr->u.instr.dst;
    if (first && !IS_VOLATILE_PAS(first))
        for (p = first; p; p = p->u.h.next) {
            if (!p->u.h.next || IS_VOLATILE_PAS(p->u.h.next)) {
                s = p->u.h.next;
                p->u.h.next = l;
                goto linked;
            }
        }
    s = first;
    instr->u.instr.dst = l;
linked:
    if ((TKBIT(l) & TK_MEMREF_MASK) && !(l->u.leaf.lflags2 & 0x20))
        TupAppendSrcMemRefRegs(instr, l);
    GCSetPtrRefTuple(instr);
    if (s) {
        while (l->u.h.next)
            l = l->u.h.next;
        l->u.h.next = s;
    }
    return l;
}

// 10bf2620 regs: instr in ecx, l in eax
TUPLE* TupPrependDst(TUPLE* instr, TUPLE* l)
{
    l = TupUseLeaf(l);
    l->u.h.next = instr->u.instr.dst;
    instr->u.instr.dst = l;
    if ((TKBIT(l) & TK_MEMREF_MASK) && !(l->u.leaf.lflags2 & 0x20))
        TupAppendSrcMemRefRegs(instr, l);
    GCSetPtrRefTuple(instr);
    return l;
}

// 10bf26a0 regs: instr in edi, l in eax
void TupAppendTmpregDst(TUPLE* instr, TUPLE* l)
{
    SYM* s;
    SYM* e;
    TupAppendDst(instr, l);
    s = l->u.reg.sym;
    if (s->base->equivNext == 0) {
        s->def = instr;
        return;
    }
    for (e = s->base; e; e = e->equivNext)
        if (e == s || (e->offset < s->offset + s->size && s->offset < e->offset + e->size))
            e->def = instr;
}

// 10bf26f0 regs: instr in edi, r in eax. Adds a memref's register to instr's sources unless already there.
TUPLE* TupAppendMemRefReg(TUPLE* instr, TUPLE* r)
{
    TUPLE* p;
    TUPLE* s;
    TUPLE* l;

    if (TKBIT(r) & TK_LEAF_MASK) {
        l = (r->u.leaf.lflags & 0x10) ? TupCopy(r) : r;
        l->u.leaf.lflags |= 0x10;
        r = l;
    }
    if (!instr->u.instr.src) {
        instr->u.instr.src = r;
    } else {
        p = 0;
        for (s = instr->u.instr.src; s; s = s->u.h.next) {
            if (s == r)
                goto added;
            p = s;
        }
        if (p)
            p->u.h.next = r;
    }
added:
    if ((TKBIT(r) & TK_MEMREF_MASK) && !(r->u.leaf.lflags2 & 0x20))
        TupAppendSrcMemRefRegs(instr, r);
    return r;
}

// 10bf2760
void TupAppendSrcMemRefRegs(TUPLE* instr, TUPLE* l)
{
    TUPLE* r;

    r = l->u.mem.base;
    if (r) {
        r->u.leaf.lflags &= ~0x10;
        TupAppendMemRefReg(instr, r);
    }
    r = l->u.mem.index;
    if (r) {
        r->u.leaf.lflags &= ~0x10;
        TupAppendMemRefReg(instr, r);
    }
}

// 10bf2790 regs: instr in eax
void TupAppendSrcInstrMemRefRegs(TUPLE* instr)
{
    TUPLE* l;

    for (l = instr->u.instr.src; l; l = l->u.h.next)
        if ((TKBIT(l) & TK_MEMREF_MASK) && !(l->u.leaf.lflags2 & 0x20))
            TupAppendSrcMemRefRegs(instr, l);
    for (l = instr->u.instr.dst; l; l = l->u.h.next)
        if ((TKBIT(l) & TK_MEMREF_MASK) && !(l->u.leaf.lflags2 & 0x20))
            TupAppendSrcMemRefRegs(instr, l);
}

// 10bf2820 returns the (new or existing) symset leaf for pas in instr's sources
TUPLE* TupAppendSrcSymSet(TUPLE* instr, unsigned pas)
{
    TUPLE* p = 0;
    TUPLE* s;
    TUPLE* n;
    SBVNODE* q;
    SBVNODE** pp;

    for (s = instr->u.instr.src; s; s = s->u.h.next) {
        if (s->u.h.kind == TK_SYMSET && s->u.set.value == pas)
            return s;
        p = s;
    }
    /* TupMakeSymSet with TupAlloc and SbvSetBit fully inlined */
    {
        unsigned size = 0x1c;
        n = TupSizeFreeList[size];
        if (n) {
            TupSizeFreeList[size] = n->u.h.next;
        } else if ((n = TupSizeFreeList[size + 4]) != 0) {
            TupSizeFreeList[size + 4] = n->u.h.next;
        } else {
            n = (TUPLE*)getmem(0, size);
            goto made;
        }
        memset(n, 0, size);
    made:
        n->u.h.kind = TK_SYMSET;
        n->u.h.opcode = OPSYMSET;
        n->u.h.type = 0x8000;
        n->u.set.value = pas;
        if (PasReferencedByIndirOrSymset) {
            unsigned b = pas & ~63u;
            pp = &PasReferencedByIndirOrSymset->head;
            q = *pp;
            while (q) {
                if (q->base >= b) {
                    if (q->base == b)
                        goto found;
                    break;
                }
                pp = &q->next;
                q = *pp;
            }
            q = SbvAlloc(PasReferencedByIndirOrSymset);
            q->base = b;
            q->next = *pp;
            *pp = q;
        found:
            q->bits |= BIT_masks[pas & 63];
        }
    }
    n->u.leaf.lflags |= 0x10;
    if (p)
        p->u.h.next = n;
    else
        instr->u.instr.src = n;
    return n;
}

// 10bf2940
TUPLE* TupAppendDstSymSet(TUPLE* instr, unsigned pas)
{
    TUPLE* p = 0;
    TUPLE* s;
    TUPLE* n;
    SBVNODE* q;
    SBVNODE** pp;

    for (s = instr->u.instr.dst; s; s = s->u.h.next) {
        if (s->u.h.kind == TK_SYMSET && s->u.set.value == pas)
            return s;
        p = s;
    }
    /* TupMakeSymSet with TupAlloc and SbvSetBit fully inlined */
    {
        unsigned size = 0x1c;
        n = TupSizeFreeList[size];
        if (n) {
            TupSizeFreeList[size] = n->u.h.next;
        } else if ((n = TupSizeFreeList[size + 4]) != 0) {
            TupSizeFreeList[size + 4] = n->u.h.next;
        } else {
            n = (TUPLE*)getmem(0, size);
            goto made;
        }
        memset(n, 0, size);
    made:
        n->u.h.kind = TK_SYMSET;
        n->u.h.opcode = OPSYMSET;
        n->u.h.type = 0x8000;
        n->u.set.value = pas;
        if (PasReferencedByIndirOrSymset) {
            unsigned b = pas & ~63u;
            pp = &PasReferencedByIndirOrSymset->head;
            q = *pp;
            while (q) {
                if (q->base >= b) {
                    if (q->base == b)
                        goto found;
                    break;
                }
                pp = &q->next;
                q = *pp;
            }
            q = SbvAlloc(PasReferencedByIndirOrSymset);
            q->base = b;
            q->next = *pp;
            *pp = q;
        found:
            q->bits |= BIT_masks[pas & 63];
        }
    }
    n->u.leaf.lflags |= 0x10;
    if (p)
        p->u.h.next = n;
    else
        instr->u.instr.dst = n;
    return n;
}

// 10bf2a60 regs: instr in eax. Marks memrefs' registers detached and takes them out of the source list.
void TupDetachInstrMemRefRegs(TUPLE* instr)
{
    TUPLE* l;
    TUPLE* p;
    TUPLE* next;

    for (l = instr->u.instr.dst; l; l = l->u.h.next)
        if (TKBIT(l) & TK_MEMREF_MASK)
            l->u.leaf.lflags2 |= 0x20;
    p = 0;
    for (l = instr->u.instr.src; l; l = next) {
        next = l->u.h.next;
        if (TKBIT(l) & TK_MEMREF_MASK)
            l->u.leaf.lflags2 |= 0x20;
        if ((TKBIT(l) & TK_LEAF_MASK) && (l->u.leaf.lflags & 0x20)) {
            p->u.h.next = next;
            l->u.h.next = 0;
        } else {
            p = l;
        }
    }
}

// 10bf2ad0 regs: instr in edi
void TupAttachInstrMemRefRegs(TUPLE* instr)
{
    int any = 0;
    TUPLE* l;

    for (l = instr->u.instr.dst; l; l = l->u.h.next)
        if (TKBIT(l) & TK_MEMREF_MASK) {
            l->u.leaf.lflags2 &= ~0x20;
            any = 1;
        }
    for (l = instr->u.instr.src; l; l = l->u.h.next)
        if (TKBIT(l) & TK_MEMREF_MASK) {
            l->u.leaf.lflags2 &= ~0x20;
            any = 1;
        }
    if (any)
        TupAppendSrcInstrMemRefRegs(instr);
}

// 10bf2b30 regs: instr in esi, l in edx. -n for instr's nth dst, n for its nth src, 0 if absent.
int TupQueryLeafLocation(TUPLE* instr, TUPLE* l)
{
    TUPLE* s;
    int i = 0;

    for (s = instr->u.instr.dst; s; s = s->u.h.next) {
        i--;
        if (s == l)
            return i;
    }
    i = 0;
    for (s = instr->u.instr.src; s; s = s->u.h.next) {
        i++;
        if (s == l)
            return i;
    }
    return 0;
}

// 10bf2b70 regs: instr in edi, l in esi
__declspec(noinline) void TupRemoveMemRefRegs(TUPLE* instr, TUPLE* l)
{
    TUPLE* b;
    TUPLE* ix;
    b = l->u.mem.base;
    if (b) {
        b->u.leaf.lflags &= ~0x20;
        if (l->u.leaf.lflags2 & 0x20)
            TupFree(b);
        else
            TupRemoveSrc(instr, b);
        l->u.mem.base = 0;
    }
    ix = l->u.mem.index;
    if (ix) {
        ix->u.leaf.lflags &= ~0x20;
        if (l->u.leaf.lflags2 & 0x20)
            TupFree(ix);
        else
            TupRemoveSrc(instr, ix);
        l->u.mem.index = 0;
    }
}

// 10bf2bd0
NOINL
__declspec(noinline) void TupRemoveSrc(TUPLE* instr, TUPLE* l)
{
    TUPLE* p = 0;
    TUPLE* s;

    for (s = instr->u.instr.src; s; s = s->u.h.next) {
        __int64 a = 0, b = 0;
        if (a && b) p = s;
        if (s == l)
            break;
        p = s;
    }
    if (p)
        p->u.h.next = l->u.h.next;
    else
        instr->u.instr.src = l->u.h.next;
    if (TKBIT(l) & TK_MEMREF_MASK)
        TupRemoveMemRefRegs(instr, l);
    TupFree(l);
}
INL

// 10bf2c30
NOINL
void TupRemoveDst(TUPLE* instr, TUPLE* l)
{
    TUPLE* p = 0;
    TUPLE* s;

    for (s = instr->u.instr.dst; s; s = s->u.h.next) {
        if (s == l)
            break;
        p = s;
    }
    if (p)
        p->u.h.next = l->u.h.next;
    else
        instr->u.instr.dst = l->u.h.next;
    if (TKBIT(l) & TK_MEMREF_MASK)
        TupRemoveMemRefRegs(instr, l);
    TupFree(l);
}
INL

// 10bf2c80 regs: label in eax, br on the stack
NOINL
void TupAddToBranchList(TUPLE* label, TUPLE* br)
{
    TUPLE* n = TupAlloc(TK_BRLIST);
    n->u.brl.tup = br;
    if (!label->u.label.refs)
        label->u.label.refs = n;
    else
        label->u.label.refs->u.brl.tail->u.h.next = n;
    label->u.label.refs->u.brl.tail = n;
    label->u.ins.x24.label->refCount++;
}
INL

// 10bf2cd0 regs: br in ecx, label in esi
void TupRemoveFromBranchList(TUPLE* br, TUPLE* label)
{
    TUPLE* n = label->u.label.refs;
    TUPLE* next = n->u.h.next;
    TUPLE* p;

    if (n->u.brl.tup == br) {
        label->u.label.refs = next;
        if (next)
            next->u.brl.tail = n->u.brl.tail;
    } else {
        for (p = n; p->u.h.next->u.brl.tup != br; p = p->u.h.next)
            ;
        n = p->u.h.next;
        p->u.h.next = n->u.h.next;
        if (n == label->u.label.refs->u.brl.tail)
            label->u.label.refs->u.brl.tail = p;
    }
    TupFree(n);
    label->u.ins.x24.label->refCount--;
}

// 10bf2d30 regs: br in eax, setter in ecx
void TupRemoveFromCondSetterList(TUPLE* br, TUPLE* setter)
{
    TUPLE* c = br->u.br.ccsetters;
    TUPLE* p;

    if (c->u.ccl.setter == setter) {
        br->u.br.ccsetters = c->u.h.next;
        TupFree(c);
        return;
    }
    for (p = c; p->u.h.next->u.ccl.setter != setter; p = p->u.h.next)
        ;
    c = p->u.h.next;
    p->u.h.next = c->u.h.next;
    TupFree(c);
}

// 10bf2d70 regs: reg in edi, instr on the stack, list in edx. The memref using reg as base or index;
// *list = the operand list it is in.
TUPLE* TupFindMemRef(TUPLE* instr, TUPLE* reg, TUPLE** list)
{
    TUPLE* l;

    for (l = instr->u.instr.src; l; l = l->u.h.next)
        if ((TKBIT(l) & TK_MEMREF_MASK) && (l->u.mem.base == reg || l->u.mem.index == reg)) {
            *list = instr->u.instr.src;
            return l;
        }
    for (l = instr->u.instr.dst; ; l = l->u.h.next)
        if ((TKBIT(l) & TK_MEMREF_MASK) && (l->u.mem.base == reg || l->u.mem.index == reg)) {
            *list = instr->u.instr.dst;
            return l;
        }
}

// 10bf2de0
TUPLE* TupReplaceDstMemOpt(TUPLE* instr, TUPLE* old, TUPLE* n)
{
    int a;
    int b;
    if (GlobMemSym) {
        a = TupReadsVolatile(old);
        b = TupReadsVolatile(n);
        if (a || b)
            return TupReplaceDstVolatile(instr, old, n, 0, 0);
    }
    return TupReplaceDst(instr, old, n);
}

// 10bf2e40
TUPLE* TupReplaceDst(TUPLE* instr, TUPLE* old, TUPLE* n)
{
    n = TupUseLeaf(n);
    n->u.h.next = old->u.h.next;
    old->u.h.next = n;
    TupRemoveDst(instr, old);
    if ((TKBIT(n) & TK_MEMREF_MASK) && !(n->u.leaf.lflags2 & 0x20))
        TupAppendSrcMemRefRegs(instr, n);
    GCSetPtrRefTuple(instr);
    return n;
}

// 10bf2ed0 regs: instr in ecx, old in eax, n on the stack (the last two parameters are unused)
TUPLE* TupReplaceDstVolatile(TUPLE* instr, TUPLE* old, TUPLE* n, int unused1, int unused2)
{
    int oldVol;
    int newVol;
    TUPLE* l;
    TUPLE* next;

    if (!GlobMemSym) {
        TupReplaceDst(instr, old, n);
        return n;
    }
    oldVol = TupHasVolatile(old);
    newVol = TupHasVolatile(n);
    TupReplaceDst(instr, old, n);
    if (!TupHasVolatile(instr)) {
        if (GlobMemSym) {
            for (l = instr->u.instr.dst; l; l = next) {
                next = l->u.h.next;
                if (l->u.h.kind == TK_SYMSET && (l->u.leaf.lflags & 0x40))
                    TupRemoveDst(instr, l);
            }
        }
        if (oldVol)
            TupRemoveVolatilePASes(instr, 1);
    } else {
        if (newVol)
            TupAppendSrcSymSet(instr, GlobMemSymIndex)->u.leaf.lflags |= 0x40;
        else
            TupRemoveVolatilePASes(instr, 1);
        TupAppendDstSymSet(instr, GlobMemSymIndex)->u.leaf.lflags |= 0x40;
    }
    return n;
}
INL

// 10bf2fb0 regs: old in eax, instr and n on the stack
// SymSetSyDef as LTCG inlined it here: set the def of s and of the members of its equivalence class that overlap it
__forceinline static void ReplaceTmpRegDstSetDef(SYM* s, TUPLE* t)
{
    SYM* e = s->base;

    if (!e->equivNext) {
        s->def = t;
        return;
    }
    for (; e; e = e->equivNext)
        if (e == s || (e->offset < s->offset + s->size && s->offset < e->offset + e->size))
            e->def = t;
}
void TupReplaceTmpRegDst(TUPLE* instr, TUPLE* old, TUPLE* n)
{
    if ((TKBIT(old) & TK_SYMREF_MASK) && old->u.reg.sym->def)
        TupClearSyDef(old->u.reg.sym);
    n = TupReplaceDst(instr, old, n);
    ReplaceTmpRegDstSetDef(n->u.reg.sym, instr);
}

// 10bf3050
__declspec(noinline) TUPLE* TupReplaceSrcMemOpt(TUPLE* instr, TUPLE* old, TUPLE* n)
{
    int oldVol;

    if (GlobMemSym) {
        oldVol = TupReadsVolatile(old);
        if ((oldVol ^ TupReadsVolatile(n)) != 0) {
            TupReplaceSrc(instr, old, n);
            if (GlobMemSym)
                return TupReplaceSrcVolatile(instr, old, n, oldVol, 0);
            return n;
        }
    }
    return TupReplaceSrc(instr, old, n);
}

// 10bf30c0
TUPLE* TupReplaceSrc(TUPLE* instr, TUPLE* old, TUPLE* n)
{
    int keep = 0;
    TUPLE* list;
    TUPLE* m;

    if (old->u.h.kind == TK_INDIR && n->u.h.kind == TK_INDIR && (old->u.h.iflags & 0x80))
        keep = 1;
    if (TKBIT(n) & TK_LEAF_MASK) {
        TUPLE* p = (n->u.leaf.lflags & 0x10) ? TupCopy(n) : n;
        p->u.leaf.lflags |= 0x10;
        n = p;
    }
    n->u.h.next = old->u.h.next;
    old->u.h.next = n;
    if ((TKBIT(old) & TK_LEAF_MASK) && (old->u.leaf.lflags & 0x20)) {
        m = TupFindMemRef(instr, old, &list);
        if (m->u.mem.base == old)
            m->u.mem.base = n;
        else
            m->u.mem.index = n;
        old->u.leaf.lflags &= ~0x20;
        n->u.leaf.lflags |= 0x20;
    }
    NOINL
    TupRemoveSrc(instr, old);
    INL
    if ((TKBIT(n) & TK_LEAF_MASK) && (TKBIT(n) & TK_MEMREF_MASK) && !(n->u.leaf.lflags2 & 0x20)) {
        NOINL
        TupAppendSrcMemRefRegs(instr, n);
        INL
    }
    if (keep)
        n->u.h.iflags |= 0x80;
    return n;
}

// 10bf31a0 regs: instr in edi, oldVol and n on the stack (old and newVol unused)
TUPLE* TupReplaceSrcVolatile(TUPLE* instr, TUPLE* old, TUPLE* n, int oldVol, int newVol)
{
    TUPLE* l;
    TUPLE* next;

    if (oldVol) {
        if (!TupHasVolatile(instr) && GlobMemSym) {
            for (l = instr->u.instr.dst; l; l = next) {
                next = l->u.h.next;
                if (l->u.h.kind == TK_SYMSET && (l->u.leaf.lflags & 0x40))
                    TupRemoveDst(instr, l);
            }
        }
    } else {
        TUPLE* sym = TupAppendDstSymSet(instr, GlobMemSymIndex);
        sym->u.leaf.lflags |= 0x40;
    }
    return n;
}
INL

// 10bf3210 regs: label in ecx, all in eax, br on the stack. label is a TK_LABEL or a ready target leaf.
__declspec(noinline) void TupReplaceBranchTarget(TUPLE* br, TUPLE* label, int all)
{
    TUPLE* tgt;
    TUPLE* n;

    if (br->u.h.kind != TK_BRANCH) {
        TupReplaceSwitchCaseTarget(br, all, label);
        return;
    }
    tgt = br->u.instr.src;
    if (tgt->u.h.kind == TK_CODEADDR)
        TupRemoveFromBranchList(br, ((SSR_LABEL*)tgt->u.sym.u.ssr)->tuple);
    if (label->u.h.kind == TK_LABEL) {
        TupAddToBranchList(label, br);
        n = TupAlloc(TK_CODEADDR);
        n->u.h.opcode = OPINTERNAL;
        n->u.sym.u.ssr = (SSR*)label->u.ins.x24.label;
        label = n;
    }
    TupReplaceSrc(br, tgt, label);
}

// 10bf3290 regs: t and all on the stack, label in edi. t is a switch (its default) or a case node; with
// all, every later case with the same target is retargeted too.
void TupReplaceSwitchCaseTarget(TUPLE* t, int all, TUPLE* label)
{
    TUPLE** pl = t->u.h.kind == TK_SWITCH ? &t->u.sw.deflt : &t->u.cs.label;
    TUPLE* old = *pl;
    TUPLE* c;

    NOINL
    TupRemoveFromBranchList(t, old);
    INL
    *pl = label;
    TupAddToBranchList(label, t);
    if (all) {
        for (c = t->u.h.kind == TK_SWITCH ? t->u.sw.cases : t->u.h.next; c; c = c->u.h.next) {
            if (c->u.cs.label == old) {
                NOINL
                TupRemoveFromBranchList(c, old);
                INL
                c->u.cs.label = label;
                TupAddToBranchList(label, c);
            }
        }
    }
}

// 10bf3340 regs: jmp and oldLabel on the stack, newLabel in ebx. Retargets the jump table entries (opcode
// 0xbb data entries after the table's label) of an indirect jump.
void TupReplaceJumpTableTarget(TUPLE* jmp, TUPLE* oldLabel, TUPLE* newLabel)
{
    TUPLE* l;
    TUPLE* e;
    TUPLE* n;

    for (l = jmp->u.h.next; l; l = l->u.h.next)
        if (l->u.h.kind == TK_LABEL && (SSR*)l->u.ins.x24.label == jmp->u.instr.src->u.mem.sym->ssr)
            break;
    for (e = l->u.h.next; e->u.h.opcode == 0xbb; e = e->u.h.next) {
        if (e->u.instr.src->u.sym.u.ssr == (SSR*)oldLabel->u.ins.x24.label) {
            TupRemoveFromBranchList(jmp, oldLabel);
            TupFree(e->u.instr.src);
            n = TupAlloc(TK_CODEADDR);
            n->u.h.opcode = OPINTERNAL;
            n->u.sym.u.ssr = (SSR*)newLabel->u.ins.x24.label;
            e->u.instr.src = n;
            {
                TUPLE* br = TupAlloc(TK_BRLIST);
                br->u.brl.tup = jmp;
                if (!newLabel->u.label.refs)
                    newLabel->u.label.refs = br;
                else
                    newLabel->u.label.refs->u.brl.tail->u.h.next = br;
                newLabel->u.label.refs->u.brl.tail = br;
                newLabel->u.ins.x24.label->refCount++;
            }
        }
    }
}

// 10bf34e0 regs: l in eax, after in edi, instr on the stack
__declspec(noinline) TUPLE* TupInsertAfterLeaf(TUPLE* instr, TUPLE* after, TUPLE* l)
{
    if (TKBIT(l) & TK_LEAF_MASK) {
        TUPLE* p = (l->u.leaf.lflags & 0x10) ? TupCopy(l) : l;
        p->u.leaf.lflags |= 0x10;
        l = p;
    }
    l->u.h.next = after->u.h.next;
    after->u.h.next = l;
    if ((TKBIT(l) & TK_LEAF_MASK) && (TKBIT(l) & TK_MEMREF_MASK) && !(l->u.leaf.lflags2 & 0x20))
        TupAppendSrcMemRefRegs(instr, l);
    return l;
}

// common tail of the instruction constructors: attach memref registers, insert at where, stamp the line
// TupUseLeaf as the TupMake* constructors inline it (TupUseLeaf 10bf1cd0 itself stays a function)
__forceinline static TUPLE* TupUseLeafInl(TUPLE* l)
{
    if (TKBIT(l) & TK_LEAF_MASK) {
        if (l->u.leaf.lflags & 0x10)
            l = TupCopy(l);
        l->u.leaf.lflags |= 0x10;
    }
    return l;
}

__forceinline static TUPLE* TupFinishInstr(TUPLE* t, TUPINSERTFN insert, TUPLE* where)
{
    TupAppendSrcInstrMemRefRegs(t);
    if (insert) {
        insert(where, t);
        t->u.ins.line = LineOffset;
        return t;
    }
    t->u.ins.line = LineOffset;
    return t;
}

NOINL
// 10bf3540 regs: insert in edi, the rest on the stack
TUPLE* TupMakeInstr(unsigned opcode, TY ty, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_INSTR);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.instr.dst = 0;
    t->u.instr.src = 0;
    return TupFinishInstr(t, insert, where);
}
INL

NOINL
// 10bf35a0 regs: dst in eax, the rest on the stack
TUPLE* TupMakeInstrNoSrc(unsigned opcode, TY ty, TUPLE* dst, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_INSTR);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    if (TKBIT(dst) & TK_LEAF_MASK) {
        TUPLE* p = (dst->u.leaf.lflags & 0x10) ? TupCopy(dst) : dst;
        p->u.leaf.lflags |= 0x10;
        dst = p;
    }
    t->u.instr.dst = dst;
    return TupFinishInstr(t, insert, where);
}
INL

NOINL
// 10bf3630 regs: src in eax, the rest on the stack
TUPLE* TupMakeUnaryNoDst(unsigned opcode, TY ty, TUPLE* src, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_INSTR);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.instr.dst = 0;
    if (TKBIT(src) & TK_LEAF_MASK) {
        TUPLE* p = (src->u.leaf.lflags & 0x10) ? TupCopy(src) : src;
        p->u.leaf.lflags |= 0x10;
        src = p;
    }
    t->u.instr.src = src;
    return TupFinishInstr(t, insert, where);
}
INL

// 10bf36d0 regs: t in ecx, flag in eax. Marks t volatile: volatile PASes on its operands (PAS 4 with flag).
TUPLE* TupVolatilize(TUPLE* t, int flag)
{
    if (!VolatileOpsConverted) {
        if (t->u.h.opcode == OPASSIGN)
            t->u.h.opcode = 0x28e;
        else if (t->u.h.opcode == 0x29e)
            t->u.h.opcode = 0x2a0;
    }
    if (!GlobMemSym)
        return t;
    if (TupHasVolatileDstInl(t)) {
        TUPLE* l = TupAppendDstSymSet(t, flag ? 4 : GlobMemSymIndex);
        l->u.leaf.lflags |= 0x40;
        l = TupAppendSrcSymSet(t, flag ? 4 : GlobMemSymIndex);
        l->u.leaf.lflags |= 0x40;
    } else if (TupHasVolatileSrc(t)) {
        TUPLE* l = TupAppendDstSymSet(t, flag ? 4 : GlobMemSymIndex);
        l->u.leaf.lflags |= 0x40;
        NOINL
        TupRemoveVolatilePASes(t, 1);
        INL
    } else {
        TupRemoveVolatileDstInl(t);
        NOINL
        TupRemoveVolatilePASes(t, 1);
        INL
    }
    return t;
}

NOINL
// 10bf3810 regs: dst in eax, the rest on the stack
__declspec(noinline) TUPLE* TupMakeUnary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_INSTR);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    dst = TupUseLeafInl(dst);
    t->u.instr.dst = dst;
    src = TupUseLeafInl(src);
    t->u.instr.src = src;
    TupFinishInstr(t, insert, where);
    GCSetPtrRefTuple(t);
    return t;
}
INL

NOINL
// 10bf38c0 regs: dst in eax, the rest on the stack. size is freed unless attached somewhere.
TUPLE* TupMakeMbUnary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPLE* size, TUPINSERTFN insert,
                      TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_MBINSTR);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    if (TKBIT(dst) & TK_LEAF_MASK) {
        TUPLE* d = (dst->u.leaf.lflags & 0x10) ? TupCopy(dst) : dst;
        d->u.leaf.lflags |= 0x10;
        dst = d;
    }
    t->u.instr.dst = dst;
    if (TKBIT(src) & TK_LEAF_MASK) {
        TUPLE* s = (src->u.leaf.lflags & 0x10) ? TupCopy(src) : src;
        s->u.leaf.lflags |= 0x10;
        src = s;
    }
    t->u.instr.src = src;
    if (!(size->u.leaf.lflags & 0x10))
        TupFree(size);
    return TupFinishInstr(t, insert, where);
}
INL

// 10bf3990 regs: opcode in eax, t on the stack
void TupChangeMbOpToOp(TUPLE* t, unsigned opcode)
{
    TY ty;
    TUPLE* l;

    t->u.h.kind = TK_INSTR;
    t->u.h.opcode = opcode;
    t->u.h.type = ty = (TY)((t->u.h.type & 0xfff) | 0x2000);
    l = t->u.instr.src;
    if (!(l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG))
        TupChangeLeafType(l, ty);
    l = t->u.instr.dst;
    if (!(l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG))
        TupChangeLeafType(l, ty);
}

NOINL
// 10bf39f0 regs: dst in eax, the rest on the stack
TUPLE* TupMakeBinary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert,
                     TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_INSTR);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    if (TKBIT(dst) & TK_LEAF_MASK) {
        TUPLE* d = (dst->u.leaf.lflags & 0x10) ? TupCopy(dst) : dst;
        d->u.leaf.lflags |= 0x10;
        dst = d;
    }
    t->u.instr.dst = dst;
    if (TKBIT(src1) & TK_LEAF_MASK) {
        TUPLE* a = (src1->u.leaf.lflags & 0x10) ? TupCopy(src1) : src1;
        a->u.leaf.lflags |= 0x10;
        src1 = a;
    }
    t->u.instr.src = src1;
    if (TKBIT(src2) & TK_LEAF_MASK) {
        TUPLE* b = (src2->u.leaf.lflags & 0x10) ? TupCopy(src2) : src2;
        b->u.leaf.lflags |= 0x10;
        src2 = b;
    }
    t->u.instr.src->u.h.next = src2;
    return TupFinishInstr(t, insert, where);
}
INL

NOINL
// 10bf3ae0 regs: dst in eax, the rest on the stack. LTCG propagated ty (always 0x2004) and insert (always
// TupInsertBefore) from the callers; see probe_tuple_ext.c.
TUPLE* TupMakeTernary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPLE* src3,
                      TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_INSTR);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    dst = TupUseLeafInl(dst);
    t->u.instr.dst = dst;
    src1 = TupUseLeafInl(src1);
    t->u.instr.src = src1;
    t->u.instr.src->u.h.next = TupUseLeafInl(src2);
    t->u.instr.src->u.h.next->u.h.next = TupUseLeafInl(src3);
    return TupFinishInstr(t, insert, where);
}
INL

NOINL
// 10bf3c00 regs: src1 in eax, the rest on the stack. dst and src4 are always 0 and insert always
// TupInsertBefore in the callers (propagated by LTCG).
TUPLE* TupMakeMultiSrc(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPLE* src3, TUPLE* src4,
                       TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_INSTR);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    if (dst) {
        dst = TupUseLeafInl(dst);
        t->u.instr.dst = dst;
    }
    if (src1) {
        if (TKBIT(src1) & TK_LEAF_MASK) {
            if (src1->u.leaf.lflags & 0x10)
                src1 = TupCopy(src1);
            src1->u.leaf.lflags |= 0x10;
        }
        t->u.instr.src = src1;
        if (src2) {
            if (TKBIT(src2) & TK_LEAF_MASK) {
                if (src2->u.leaf.lflags & 0x10)
                    src2 = TupCopy(src2);
                src2->u.leaf.lflags |= 0x10;
            }
            src1->u.h.next = src2;
            if (src3) {
                if (TKBIT(src3) & TK_LEAF_MASK) {
                    if (src3->u.leaf.lflags & 0x10)
                        src3 = TupCopy(src3);
                    src3->u.leaf.lflags |= 0x10;
                }
                src2->u.h.next = src3;
                if (src4)
                    src3->u.h.next = TupUseLeafInl(src4);
            }
        }
    }
    return TupFinishInstr(t, insert, where);
}
INL

NOINL
// 10bf3d00 regs: dst in eax, the rest on the stack (opcode is always OPQUESTION)
TUPLE* TupMakeQuestion(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPLE* src3,
                       unsigned char cc, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_QUESTION);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    dst = TupUseLeafInl(dst);
    t->u.instr.dst = dst;
    src1 = TupUseLeafInl(src1);
    t->u.instr.src = src1;
    t->u.instr.src->u.h.next = TupUseLeafInl(src2);
    t->u.instr.src->u.h.next->u.h.next = TupUseLeafInl(src3);
    t->u.q.cc = cc;
    return TupFinishInstr(t, insert, where);
}
INL

// 10bf3e20 regs: a in eax, n in edx, b in ebx
int TupSameArgsInCallSignature(CALLARG* a, int n, CALLARG* b)
{
    int i;

    for (i = 0; i < n; i++)
        if (a[i].ty != b[i].ty || a[i].info != b[i].info)
            return 0;
    return 1;
}

// 10bf3e60 regs: hash in eax, nargs in edx, the rest on the stack. Moves a hit to the front of its bucket.
CALLSIG* TupLookUpCallSignature(unsigned hash, int nargs, unsigned char conv, TY rty, int rinfo, CALLARG* args)
{
    CALLSIG** head = &TupCallSignatureList[hash];
    CALLSIG** pprev = head;
    CALLSIG* s;

    for (s = *head; s; pprev = &s->next, s = s->next) {
        if (s->nargs == nargs && s->rty == rty && s->rinfo == rinfo && s->conv == conv
            && TupSameArgsInCallSignature(s->args, nargs, args)) {
            if (pprev != head) {
                *pprev = s->next;
                s->next = *head;
                *head = s;
            }
            return s;
        }
    }
    return 0;
}

// 10bf3ef0 regs: nargs in edi, args in ebx, the rest on the stack
CALLSIG* TupEnterCallSignature(unsigned char conv, TY rty, int rinfo, int nargs, CALLARG* args)
{
    unsigned h = rty;
    unsigned v;
    int i;
    CALLSIG* s;

    h ^= h >> 8;
    for (i = 0; i < nargs; i++) {
        v = args[i].ty;
        v ^= v >> 8;
        h = ((h >> 3) & 7 | h << 3) ^ v;
    }
    h = (h ^ nargs) & 0x7f;
    s = TupLookUpCallSignature(h, nargs, conv, rty, rinfo, args);
    if (!s) {
        s = getmem(4, nargs * 8 + 0x18);
        s->conv = conv;
        s->rty = rty;
        s->nargs = nargs;
        s->rinfo = rinfo;
        memcpy(s->args, args, nargs * 8);
        s->f4 = 0;
        s->next = TupCallSignatureList[h];
        TupCallSignatureList[h] = s;
    }
    return s;
}

// widen an argument/return type the way calls pass it: unsigned -> signed int class, small ints to 4 bytes,
// blocks rounded up to 4 bytes (with their size in info)
__forceinline static void TupCallArgType(unsigned* ty, unsigned* info)
{
    if ((*ty & 0xf000) == 0x2000)
        *ty = (*ty & 0xfff) | 0x1000;
    if ((*ty & 0xf000) == 0x1000 && (*ty & 0xfff) < 4)
        *ty = (*ty & 0xf004) | 4;
    if (TY_CLASS(*ty) == TYC_BLOCK || TY_CLASS(*ty) == TYC_BLOCK7) {
        *info = (*info + 3) & ~3u;
        *ty = (*ty & 0xf000) | ((*ty + 3) & 0xffc);
    }
}

// 10bf3fb0 regs: t on the stack. The signature (return type, argument types) of a call, intrinsic or entry.
CALLSIG* TupGetCallSignature(TUPLE* t)
{
    CALLARG args[0x401];
    unsigned info = 0;
    int cls;
    int n;
    unsigned ty;
    unsigned aty;
    unsigned ainfo;
    TUPLE* d;
    TUPLE* l;
    TUPLE* def;
    TUPLE* d2;
    SSR* s;
    SYM* sym;
    int token;
    signed char c;

    if (t->u.h.kind == TK_CALL) {
        d = t->u.instr.dst;
        l = t->u.instr.src->u.h.next;
        if (d && (TKBIT(d) & TK_SYMREF_MASK))
            goto have_dst;
        if (t->u.h.iflags & 0x80) {
            ty = 0x3004;
            goto have_ty;
        }
        s = (SSR*)t->u.call.descr;
        if (t->u.instr.src->u.h.kind == TK_CODEADDR && !s) {
            s = t->u.instr.src->u.sym.u.ssr;
            token = SSR_FIELD(SSR_FIELD(s, 0x4c, char*), 0x10, int);
        } else {
            token = SSR_FIELD(s, 0x47, int);
        }
        IMetaGetCallSiteInfo((char*)s->module + 0x2dc, token, 0, &cls, &info, 0, 0, 0, 0, 0, 0);
        if (cls != 7) {
            if ((TY_CLASS(t->u.h.type) == TYC_BLOCK || TY_CLASS(t->u.h.type) == TYC_BLOCK7) && cls == 6 && info == 1)
                info = TY_SIZE(t->u.h.type);
            ty = p2type(cls, info);
            goto have_ty;
        }
    } else if (t->u.h.kind == TK_INTRINSIC) {
        d = t->u.instr.dst;
        l = t->u.instr.src;
        if (d && (TKBIT(d) & TK_SYMREF_MASK))
            goto have_dst;
    } else {
        TUP_ASSERT(t->u.h.kind == TK_ENTRY, 0x1713);
        s = *(SSR**)t->u.ins.x20.entryInfo;
        l = (TUPLE*)t->u.ins.x24.formals;
        if ((s->flags & 0x200000) && (c = SSR_FIELD(SSR_FIELD(s, 0x4c, char*), 0x14, signed char)) >= 0
            && (c <= 2 || c == 4))
            l = l->u.h.next;        // skip the hidden this/return parameter
        if ((SSR_FIELD(s, 0x37, unsigned) & 0x1f) != 7) {
            if ((SSR_FIELD(s, 0x37, unsigned) & 0x1f) == 0xc) {
                ty = 0x3004;
            } else {
                ty = p2type(SSR_FIELD(s, 0x37, unsigned) & 0x1f, SSR_FIELD(s, 0x3c, int));
                if (TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7)
                    info = SSR_FIELD(s, 0x3c, int);
            }
            goto have_ty;
        }
    }
    ty = 0x8000;
    goto have_ty;
have_dst:
    ty = d->u.h.type;
    if (TY_CLASS(ty) == TYC_BLOCK || TY_CLASS(ty) == TYC_BLOCK7)
        info = d->u.h.kind == TK_SYM ? d->u.reg.sym->size : TY_SIZE(ty);
have_ty:
    TupCallArgType(&ty, &info);
    n = 0;
    for (; l; l = l->u.h.next) {
        if ((TKBIT(l) & TK_SYMREF_MASK) && !(l->u.leaf.lflags & 0x20)) {
            sym = l->u.reg.sym;
            def = sym->def;
            if (!def || def->u.h.opcode != OPINTRINSIC) {
                ainfo = 0;
                TUP_ASSERT(n <= 0x400, 0x1758);
                if (!(sym->fl6 & 0x40)) {
                    aty = l->u.h.type;
                    if (TY_CLASS(aty) == TYC_BLOCK || TY_CLASS(aty) == TYC_BLOCK7)
                        ainfo = TY_SIZE(aty);
                    if (t->u.h.kind == TK_ENTRY)
                        ainfo = sym->size;
                    else if (def->u.h.opcode == 0x28a && (TKBIT(def->u.instr.src) & TK_SYMREF_MASK)
                             && (d2 = def->u.instr.src->u.reg.sym->def) != 0 && d2->u.h.kind == TK_INTRINSIC
                             && d2->u.intrin.intrin == 0x6e5)
                        ainfo = d2->u.instr.src->u.reg.sym->def->u.instr.src->u.set.value;
                } else {
                    aty = 0x3004;
                }
                TupCallArgType(&aty, &ainfo);
                args[n].ty = (TY)aty;
                args[n].info = ainfo;
                n++;
            }
        }
    }
    return TupEnterCallSignature(0, (TY)ty, info, n, args);
}

// 10bf4390 regs: both on the stack
CALLDESCR* TupGetCallDescr(void* a, void* b)
{
    CALLDESCR* d = getmem(0, sizeof(CALLDESCR));
    d->a = a;
    d->b = b;
    return d;
}

NOINL
// 10bf43b0 regs: dst in eax, the rest on the stack
TUPLE* TupMakeCall(unsigned opcode, TY ty, TUPLE* dst, TUPLE* target, unsigned char flags, TUPINSERTFN insert,
                   TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_CALL);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.call.callflags = flags;
    if (dst)
        dst = TupUseLeafInl(dst);
        t->u.instr.dst = dst;
    target = TupUseLeafInl(target);
    t->u.instr.src = target;
    return TupFinishInstr(t, insert, where);
}
INL

NOINL
// 10bf4480 regs: target in eax, the rest on the stack. Replaces old (an intrinsic) by a call to target that
// takes over its operands.
__forceinline static void TupSetSyDefChangeCall(SYM* s, TUPLE* def)
{
    SYM* m;

    if (!s->base->equivNext) {
        s->def = def;
        return;
    }
    for (m = s->base; m; m = m->equivNext)
        if (m == s || (m->offset < s->size + s->offset && s->offset < m->size + m->offset))
            m->def = def;
}
TUPLE* TupChangeToCall(TUPLE* old, unsigned opcode, TUPLE* target, unsigned char flags)
{
    volatile __int64 pad;
    TY ty = old->u.h.type;
    TUPLE* t = TupAlloc(TK_CALL);
    TUPLE* l;

    (void)pad;

    t->u.h.iflags |= 1;
    t->u.h.type = ty;
    t->u.h.opcode = opcode;
    t->u.call.callflags = flags;
    {
        TUPLE* tgt = TupUseLeafInl(target);
        t->u.instr.src = tgt;
    }
    TupFinishInstr(t, 0, 0);
    t->u.ins.line = old->u.ins.line;
    if (Wvm_flag && (target->u.sym.u.ssr->flags & 0x40))
        t->u.call.descr = (void*)old->u.intrin.f38;
    t->u.instr.src->u.h.next = old->u.instr.src;
    t->u.instr.dst = old->u.instr.dst;
    old->u.instr.src = 0;
    old->u.instr.dst = 0;
    for (l = t->u.instr.dst; l; l = l->u.h.next)
        if ((TKBIT(l) & TK_SYMREF_MASK) && l->u.reg.sym->def)
            TupSetSyDefChangeCall(l->u.reg.sym, t);
    if (PogoFlag && old->u.ins.x20.pogo) {
        t->u.ins.x20.pogo = old->u.ins.x20.pogo;
        old->u.ins.x20.pogo = 0;
    }
    t->u.ins.prev = old->u.ins.prev;
    old->u.ins.prev = t;
    t->u.h.next = old;
    t->u.ins.prev->u.h.next = t;
    if (old->u.ins.prev)
        old->u.ins.prev->u.h.next = old->u.h.next;
    if (old->u.h.next)
        old->u.h.next->u.ins.prev = old->u.ins.prev;
    old->u.ins.prev = 0;
    old->u.h.next = 0;
    TupFree(old);
    return t;
}
INL

NOINL
// 10bf4610 regs: dst in eax, the rest on the stack
__declspec(noinline) TUPLE* TupMakeReturn(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_RETURN);
    TUPLE* d;
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    if (dst) {
        if (TKBIT(dst) & TK_LEAF_MASK) {
            if (dst->u.leaf.lflags & 0x10)
                d = TupCopy(dst);
            else
                d = dst;
            d->u.leaf.lflags |= 0x10;
            dst = d;
        }
    }
    t->u.instr.dst = dst;
    _ReadWriteBarrier();
    if (src) {
        if (TKBIT(src) & TK_LEAF_MASK) {
            if (src->u.leaf.lflags & 0x10)
                d = TupCopy(src);
            else
                d = src;
            d->u.leaf.lflags |= 0x10;
            src = d;
        }
    }
    t->u.instr.src = src;
    _ReadWriteBarrier();
    TupAppendSrcInstrMemRefRegs(t);
    if (insert) {
        insert(where, t);
        t->u.ins.line = LineOffset;
        _ReadWriteBarrier();
        return t;
    }
    t->u.ins.line = LineOffset;
    return t;
}
INL

NOINL
// 10bf46e0 regs: dst in eax, the rest on the stack (opcode is always OPINTRINSIC)
TUPLE* TupMakeIntrinsic(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPLE* src3, TUPLE* src4,
                        unsigned short intrin, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_INTRINSIC);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.intrin.intrin = intrin;
    if (dst)
        t->u.instr.dst = TupUseLeafInl(dst);
    if (src1)
        t->u.instr.src = TupUseLeafInl(src1);
    if (src2)
        t->u.instr.src->u.h.next = TupUseLeafInl(src2);
    if (src3)
        t->u.instr.src->u.h.next->u.h.next = TupUseLeafInl(src3);
    if (src4)
        t->u.instr.src->u.h.next->u.h.next->u.h.next = TupUseLeafInl(src4);
    return TupFinishInstr(t, insert, where);
}
INL

NOINL
// 10bf4850 regs: target in eax, the rest on the stack. target is a TK_LABEL or a ready target leaf.
__declspec(noinline) TUPLE* TupMakeBranch(unsigned opcode, unsigned char cc, TUPLE* target, TUPLE* cond, TUPLE* setter,
                     TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_BRANCH);
    TUPLE* n;

    ((CCBITS*)&t->u.h.type)->cc = cc;
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    if (target->u.h.kind == TK_LABEL) {
        TupAddToBranchList(target, t);
        n = TupAlloc(TK_CODEADDR);
        n->u.h.opcode = OPINTERNAL;
        n->u.sym.u.ssr = (SSR*)target->u.ins.x24.label;
        target = n;
    }
    target = TupUseLeafInl(target);
    t->u.instr.src = target;
    if (cond) {
        t->u.instr.src->u.h.next = TupUseLeafInl(cond);
        TupMakeCondSetterList(t, setter);
    }
    if (opcode >= 0x2c1 && (opcode <= 0x2c8 || opcode == 0x408))
        t->u.h.iflags |= 8;         // non-local (OPCATCHRET..OPLEAVE, leave)
    return TupFinishInstr(t, insert, where);
}
INL

NOINL
// 10bf4980 regs: deflt in edi, the rest on the stack (cases is always 0)
TUPLE* TupMakeSwitch(unsigned opcode, TY ty, TUPLE* sel, TUPLE* deflt, TUPLE* cases, TUPINSERTFN insert,
                     TUPLE* where)
{
    TUPLE* t = TupAlloc(TK_SWITCH);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.sw.deflt = deflt;
    t->u.sw.cases = cases;
    if (deflt)
        TupAddToBranchList(deflt, t);
    if (sel)
        sel = TupUseLeafInl(sel);
    t->u.instr.src = sel;
    _ReadWriteBarrier();
    return TupFinishInstr(t, insert, where);
}
INL

NOINL
// 10bf4a30 regs: both on the stack
__declspec(noinline) TUPLE* TupMakeTupList(unsigned opcode, TY ty)
{
    TUPLE* t = TupAlloc(TK_TUPLIST);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.ins.line = LineOffset;
    return t;
}
INL

NOINL
// 10bf4a60 regs: first in esi, last in edi (opcode OPTUPLIST and ty 0x8000 are propagated constants).
// Moves first..last out of the stream into a new TK_TUPLIST put where first was.
TUPLE* TupMakeTupListFromStream(unsigned opcode, TY ty, TUPLE* first, TUPLE* last)
{
    TUPLE* t = TupAlloc(TK_TUPLIST);
    t->u.h.iflags |= 1;
    t->u.ins.line = LineOffset;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.ins.prev = first->u.ins.prev;
    first->u.ins.prev = t;
    t->u.h.next = first;
    t->u.ins.prev->u.h.next = t;
    if (first->u.ins.prev)
        first->u.ins.prev->u.h.next = last->u.h.next;
    if (last->u.h.next)
        last->u.h.next->u.ins.prev = first->u.ins.prev;
    first->u.ins.prev = 0;
    last->u.h.next = 0;
    t->u.tl.list = first;
    return t;
}
INL

// 10bf4ac0 puts a TK_TUPLIST's sub-stream back in its place and frees it
__declspec(noinline) TUPLE* TupInlineTupList(TUPLE* t)
{
    TUPLE* list = t->u.tl.list;

    TupInsertListAfter(t, list);
    t->u.tl.list = 0;
    TupRemove(t);
    return list;
}

NOINL
// 10bf4b10 regs: both on the stack
TUPLE* TupMakeExcept(unsigned opcode, TY ty)
{
    TUPLE* t = TupAlloc(TK_EHINSTR);
    t->u.h.iflags |= 1;
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.ins.line = LineOffset;
    return t;
}
INL

NOINL
// 10bf4b40 regs: id on the stack
__declspec(noinline) TUPLE* TupMakeProbe(int id)
{
    PROBEREC* p = getmem(0, sizeof(PROBEREC));
    TUPLE* t;

    p->id = id;
    p->callSite = PogoCurCallSite;
    t = TupAlloc(TK_EHINSTR);
    t->u.h.iflags |= 1;
    t->u.ins.x20.probe = p;
    t->u.h.opcode = OPPROBE;
    t->u.h.type = 0x1004;
    t->u.ins.line = LineOffset;
    return t;
}
INL

NOINL
// 10bf4b90
TUPLE* TupMakeBlock(void)
{
    TUPLE* t = TupAlloc(TK_BLOCK);
    t->u.h.opcode = OPBLOCK;
    t->u.ins.line = 0;
    return t;
}
INL

NOINL
// 10bf4bb0 regs: s in esi
TUPLE* TupMakeLabel(SSR_LABEL* s)
{
    TUPLE* t = TupAlloc(TK_LABEL);
    t->u.h.opcode = OPLABEL;
    t->u.ins.x24.label = s;
    s->tuple = t;
    t->u.ins.line = 0;
    return t;
}
INL

// 10bf4bd0 regs: t in esi. The label right after t (after any block markers), made if there is none.
__declspec(noinline) TUPLE* TupFindOrMakeAnAdjacentLabel(TUPLE* t)
{
    TUPLE* l = TUP_IS_INSTR(t) ? t->u.h.next : t;

    while (l->u.h.kind == TK_BLOCK)
        l = l->u.h.next;
    if (l->u.h.kind != TK_LABEL) {
        SSR_LABEL* s = newlabel();
        TUPLE* nl = TupAlloc(TK_LABEL);
        nl->u.h.opcode = OPLABEL;
        _ReadWriteBarrier();
        nl->u.ins.x24.label = s;
        s->tuple = nl;
        nl->u.ins.line = 0;
        TupInsertAfter(t, nl);
        l = nl;
    }
    return l;
}

// 10bf4c30 regs: t in eax. Annotation labels ('Z') and the OPUSERLABEL pragmas that stand for them.
int TupIsAnnotation(TUPLE* t)
{
    int r;

    if (t->u.h.kind == TK_LABEL)
        r = t->u.ins.x24.label->subcls == 'Z';
    else if (t->u.h.kind == TK_PRAGMA && t->u.h.opcode == OPUSERLABEL)
        r = ((SSR_LABEL*)t->u.ins.x20.operand)->subcls == 'Z';
    else
        r = 0;
    return r;
}

// 10bf4c70 regs: first in ecx, last in edx, before on the stack (the fourth parameter is unused).
// Moves the annotations in first..last before `before`; returns whether there were any.
int TupTransferAnnotationsInRange(TUPLE* first, TUPLE* last, TUPLE* before, int unused)
{
    TUPLE* end = last->u.h.next;
    TUPLE* t = first;
    TUPLE* next;
    SSR_LABEL* label;
    int any = 0;

    while (t != end) {
        next = t->u.h.next;
        if (t->u.h.kind == TK_LABEL) {
            label = t->u.ins.x24.label;
            goto check_annotation;
        }
        if (t->u.h.kind == TK_PRAGMA && t->u.h.opcode == OPUSERLABEL) {
            label = (SSR_LABEL*)t->u.ins.x20.operand;
            goto check_annotation;
        }
        goto advance;
    check_annotation:
        if (label->subcls == 'Z') {
            any = 1;
            TupMoveBefore(t, before);
        }
    advance:
        t = next;
    }
    return any;
}

NOINL
// 10bf4cf0 regs: value on the stack
__declspec(noinline) TUPLE* TupMakeExit(int value)
{
    TUPLE* t = TupAlloc(TK_EXIT);
    t->u.h.opcode = OPEXIT;
    t->u.exit.value = value;
    t->u.exit.line = LineOffset;
    return t;
}
INL

NOINL
// 10bf4d20 regs: opcode on the stack
TUPLE* TupMakePragma(unsigned opcode)
{
    TUPLE* t = TupAlloc(TK_PRAGMA);
    t->u.h.opcode = opcode;
    t->u.ins.line = 0;
    return t;
}
INL

NOINL
// 10bf4d40 regs: reg in eax, ty on the stack
TUPLE* TupMakePhysReg(int reg, TY ty)
{
    SYM* r = &RegSym[reg];
    TUPLE* t = TupAlloc(TK_REG);
    t->u.reg.sym = r;
    t->u.reg.reg = r;
    t->u.h.opcode = OPREG;
    t->u.h.type = ty;
    return t;
}
INL

NOINL
// 10bf4d70 regs: reg in eax, ty in ecx
__declspec(noinline) TUPLE* TupMakePhysRegTmpReg(int reg, TY ty)
{
    SYM* r = &RegSym[reg];
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.type = ty;
    t->u.reg.reg = r;
    t->u.reg.sym = s;
    t->u.h.opcode = OPREG;
    return t;
}
INL

NOINL
// 10bf4db0 regs: ty in eax
TUPLE* TupMakeTmpReg(TY ty)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* t = TupAlloc(TK_REG);
    t->u.h.type = ty;
    t->u.reg.sym = s;
    t->u.reg.reg = s;
    t->u.h.opcode = OPREG;
    return t;
}
INL

NOINL
// 10bf4de0 regs: ty in eax
TUPLE* TupMakeTmpVar(TY ty)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.type = ty;
    t->u.reg.sym = s;
    t->u.h.opcode = OPLOCAL;
    return t;
}
INL

NOINL
// 10bf4e10 regs: ty in eax. A block-typed temporary register (SymName prints it as "tb<key>").
__declspec(noinline) TUPLE* TupMakeBLT(TY ty)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* t;

    s->fl7 |= 0x40;
    t = TupAlloc(TK_REG);
    t->u.h.type = ty;
    t->u.reg.sym = s;
    t->u.reg.reg = s;
    t->u.h.opcode = OPREG;
    return t;
}
INL

NOINL
// 10bf4e40 regs: ssr in eax (passed through to SymMakeUserVar)
__declspec(noinline) TUPLE* TupMakeUserVar(SSR* ssr)
{
    SYM* s;
    unsigned opcode;
    TY ty;
    TUPLE* t;
    s = SymMakeUserVar(ssr);
    opcode = SymExtractOpcode[s->kind];
    ty = s->ty;
    t = TupAlloc(TK_SYM);
    t->u.h.opcode = opcode;
    t->u.reg.sym = s;
    t->u.h.type = ty;
    return t;
}
INL

// 10bf4e80 regs: ssr in eax. The address of a front-end symbol.
TUPLE* TupMakeUserAddr(SSR* ssr)
{
    TUPLE* t;
    SYM* s;
    unsigned addrOp;

    switch (ssr->cls) {
    case 4:     // function: dllimports go through their import pointer
        if ((SSR_FIELD(ssr, 0x37, u32) & 0x400) && !(SSR_FIELD(Module, 0x454, u8) & 0x80))
            return TupMakeDataAddr(OPGLOBAL, SymMakeUserVar(ssr));
        t = TupAlloc(TK_CODEADDR);
        t->u.h.opcode = OPEXTERNAL;
        t->u.sym.u.ssr = ssr;
        t->u.h.type = TyPtrType;
        return t;
    case 3:
    case 10:
        t = TupAlloc(TK_CODEADDR);
        t->u.h.opcode = OPINTERNAL;
        t->u.h.type = TyPtrType;
        t->u.sym.u.ssr = ssr;
        return t;
    case 1:
        s = SymMakeUserVar(ssr);
        addrOp = SymAddressOpcode[s->kind];
        t = TupAlloc(TK_DATAADDR);
        t->u.h.opcode = addrOp;
        t->u.reg.sym = s;
        t->u.h.type = TyPtrType;
        return t;
    default:
        __assume(0);
    }
}

NOINL1
// 10bf4f60 regs: ty in eax, the rest on the stack. op src into a new temporary register.
__declspec(noinline) TUPLE* TupMakeTmpUnary(unsigned opcode, TY ty, TUPLE* src, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupMakeTmpReg(ty);
    TUPLE* in = TupMakeUnary(opcode, ty, t, src, insert, where);
    t->u.reg.sym->def = in;
    return in;
}
INL

NOINL1
// 10bf4fc0 regs: ty in eax, the rest on the stack. Small block results go in a temporary register, others
// in a temporary variable.
__declspec(noinline) TUPLE* TupMakeTmpMbUnary(unsigned opcode, TY ty, TUPLE* src, TUPLE* size, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t;
    TUPLE* in;

    if ((ty == 0x6001 || ty == 0x6002 || ty == 0x6004 || ty == 0x6008) && !Wvm_flag)
        t = TupMakeTmpReg(ty);
    else
        t = TupMakeTmpVar(ty);
    in = TupMakeMbUnary(opcode, ty, t, src, size, insert, where);
    t->u.reg.sym->def = in;
    return in;
}
INL

// 10bf5060 regs: ty in eax, the rest on the stack
__declspec(noinline) TUPLE* TupMakeTmpBinary(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupMakeTmpReg(ty);
    TUPLE* in = TupMakeBinary(opcode, ty, t, src1, src2, insert, where);
    t->u.reg.sym->def = in;
    return in;
}

NOINL1
// 10bf50c0 regs: ty in eax, the rest on the stack (opcode is unused: always OPQUESTION)
__declspec(noinline) TUPLE* TupMakeTmpQuestion(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPLE* src3, unsigned char cc,
                          TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupMakeTmpReg(ty);
    TUPLE* in = TupMakeQuestion(OPQUESTION, ty, t, src1, src2, src3, cc, insert, where);
    t->u.reg.sym->def = in;
    return in;
}
INL

NOINL1
// 10bf5120 regs: all on the stack (opcode is always OPCMP 0x2b6). The result is a condition-code temporary
// (type 0x9000).
NOINL
TUPLE* TupMakeTmpCompare(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where)
{
    SYM* s = SymAlloc(SK_TMP);
    unsigned n = 8;
    int k = 0;
    TUPLE* t;
    TUPLE* in;

    s->ty = 0x9000;
    s->size = 0;
    s->kind = SK_TMP;
    s->base = s;
    while ((n >>= 1) != 0)
        k++;
    s->alignCode = (u8)(k + 1);
    t = TupAlloc(TK_REG);
    t->u.h.opcode = OPREG;
    t->u.h.type = 0x9000;
    t->u.reg.sym = s;
    t->u.reg.reg = s;
    in = TupMakeBinary(opcode, ty, t, src1, src2, insert, where);
    t->u.reg.sym->def = in;
    return in;
}
INL

NOINL1
// 10bf51b0 regs: ty in eax, the rest on the stack (opcode is unused: always OPCALL 0x2be)
TUPLE* TupMakeTmpCall(unsigned opcode, TY ty, TUPLE* target, unsigned char flags, TUPINSERTFN insert,
                      TUPLE* where)
{
    TUPLE* t = TupMakeTmpReg(ty);
    TUPLE* in = TupMakeCall(0x2be, ty, t, target, flags, insert, where);
    t->u.reg.sym->def = in;
    return in;
}
INL

NOINL1
// 10bf5210 regs: ty in eax, the rest on the stack (opcode unused, src4 always 0)
TUPLE* TupMakeTmpIntrinsic(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPLE* src3, TUPLE* src4,
                           unsigned short intrin, TUPINSERTFN insert, TUPLE* where)
{
    TUPLE* t = TupMakeTmpReg(ty);
    TUPLE* in = TupMakeIntrinsic(OPINTRINSIC, ty, t, src1, src2, src3, src4, intrin, insert, where);
    t->u.reg.sym->def = in;
    return in;
}
INL

NOINL1
// 10bf5270 regs: all on the stack (ty is always 0xf010 and insert TupInsertBefore in the callers)
#pragma inline_depth(0)
TUPLE* TupMakeBLTUnary(unsigned opcode, TY ty, TUPLE* src, TUPINSERTFN insert, TUPLE* where)
{
    SYM* s = SymMakeTmpReg(ty);
    TUPLE* t;

    s->fl7 |= 0x40;
    t = TupAlloc(TK_REG);
    t->u.h.opcode = OPREG;
    t->u.h.type = ty;
    t->u.reg.sym = s;
    t->u.reg.reg = s;
    return TupMakeUnary(opcode, ty, t, src, TupInsertBefore, where);
}
INL

// 10bf52c0 regs: t in eax, kind in dl. The next tuple of that kind in t's block.
TUPLE* TupFindNextBB(TUPLE* t, unsigned char kind)
{
    for (t = t->u.h.next; t && t->u.h.kind != TK_BLOCK; t = t->u.h.next)
        if (t->u.h.kind == kind)
            return t;
    return 0;
}

// 10bf52e0 regs: t in eax
__declspec(noinline) TUPLE* TupFindNextInstrBB(TUPLE* t)
{
    for (t = t->u.h.next; t; t = t->u.h.next) {
        if (TUP_IS_INSTR(t))
            return t;
        if (t->u.h.kind == TK_BLOCK)
            return 0;
    }
    return 0;
}

// 10bf5310 regs: t in eax. The block containing t (from its OPBLOCK marker).
BLOCK* TupFindBlock(TUPLE* t)
{
    do {
        if (t->u.h.kind == TK_BLOCK)
            return t->u.ins.x20.bb;
        t = t->u.ins.prev;
    } while (t);
    return 0;
}

// 10bf5330 regs: t in eax
__declspec(noinline) TUPLE* TupFindPrevInstrBB(TUPLE* t)
{
    for (t = t->u.ins.prev; t; t = t->u.ins.prev) {
        if (TUP_IS_INSTR(t))
            return t;
        if (t->u.h.kind == TK_BLOCK)
            return 0;
    }
    return 0;
}

// 10bf5360 regs: t in eax
__declspec(noinline) TUPLE* TupFindNextInstr(TUPLE* t)
{
    for (t = t->u.h.next; t; t = t->u.h.next)
        if (TUP_IS_INSTR(t))
            return t;
    return 0;
}

// 10bf5380 regs: t in eax
TUPLE* TupFindPrevInstr(TUPLE* t)
{
    for (t = t->u.ins.prev; t; t = t->u.ins.prev)
        if (TUP_IS_INSTR(t))
            return t;
    return 0;
}

// 10bf53a0 regs: t in eax
TUPLE* TupFindPrevLabelOrInstrBB(TUPLE* t)
{
    for (t = t->u.ins.prev; t; t = t->u.ins.prev) {
        if (TUP_IS_INSTR(t) || t->u.h.kind == TK_LABEL)
            return t;
        if (t->u.h.kind == TK_BLOCK)
            return 0;
    }
    return 0;
}

// 10bf53d0
TUPLE* TupFindPrevLabelOrInstr(TUPLE* t)
{
    for (t = t->u.ins.prev; t; t = t->u.ins.prev)
        if (TUP_IS_INSTR(t) || t->u.h.kind == TK_LABEL)
            return t;
    return 0;
}

// 10bf5400 regs: t in eax
TUPLE* TupFindNextLabelOrInstrBB(TUPLE* t)
{
    for (t = t->u.h.next; t; t = t->u.h.next) {
        if (TUP_IS_INSTR(t) || t->u.h.kind == TK_LABEL)
            return t;
        if (t->u.h.kind == TK_BLOCK)
            return 0;
    }
    return 0;
}

// 10bf5430
TUPLE* TupFindNextLabelOrInstr(TUPLE* t)
{
    for (t = t->u.h.next; t; t = t->u.h.next)
        if (TUP_IS_INSTR(t) || t->u.h.kind == TK_LABEL)
            return t;
    return 0;
}

// 10bf5460 regs: t in eax. The line of the code before t: past an OPBLOCKEND-like 0x2da marker, and through
// a label to the last different line number before it.
unsigned short TupFindPrevLineOffset(TUPLE* t)
{
    unsigned short line = t->u.ins.line;
    TUPLE* p;

    if (!line)
        goto ret_line;
    p = TupFindPrevLabelOrInstr(t);
    if (!p)
        goto ret_line;
    if (p->u.h.opcode == 0x2da)
        p = TupFindPrevLabelOrInstr(p);
    if (!p)
        goto ret_line;
    if (p->u.h.kind == TK_LABEL) {
        for (p = p->u.ins.prev; p && !TUP_IS_INSTR(p); p = p->u.ins.prev)
            if (p->u.ins.line && p->u.ins.line != line)
                break;
        if (!p || TUP_IS_INSTR(p))
            goto ret_line;
        return p->u.ins.line;
    }
    if (TUP_IS_INSTR(p))
        return p->u.ins.line;
ret_line:
    return line;
}

NOINL
// 10bf54f0 regs: a in ecx, ty in edx, opcode on the stack, b in eax. A hash (value-numbered) variable for
// opcode(a, b).
TUPLE* TupMakeHshSym(unsigned opcode, TY ty, TUPLE* a, TUPLE* b)
{
    SYM* s = HshEnter(opcode, ty, a, b);
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.type = ty;
    t->u.reg.sym = s;
    t->u.h.opcode = OPLOCAL;
    return t;
}
INL

NOINL
// 10bf5520 regs: ty in eax, opcode in ecx, the rest on the stack. dst = src1 op src2 into a hash variable.
TUPLE* TupMakeHshBinary(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where)
{
    SYM* s = HshEnter(opcode, ty, src1, src2);
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.opcode = OPLOCAL;
    t->u.h.type = ty;
    t->u.reg.sym = s;
    HshUpdateKillLists(s);
    return TupMakeBinary(opcode, ty, t, src1, src2, insert, where);
}
INL

// 10bf5580 regs: t in esi
__declspec(noinline) unsigned char TupQuerySideEffectDst(TUPLE* t)
{
    if (TupQuerySideEffectHelper(t, 0) || (t->u.h.kind == TK_SYM && (t->u.reg.sym->fl6 & 1)))
        return 1;
    return 0;
}

// 10bf55b0 regs: t in eax
unsigned char TupQuerySideEffectForDeadStore(TUPLE* t)
{
    TUPLE* target;
    SSR* s;

    if (t->u.h.kind != TK_CALL)
        return TupQuerySideEffectHelper(t, 1);
    target = t->u.instr.src;
    if (target->u.h.kind == TK_CODEADDR)
        s = target->u.sym.u.ssr;
    else if ((TKBIT(target) & 0x1e) && (s = target->u.reg.sym->base->ssr) != 0
             && (SSR_FIELD(s, 0x37, u32) & 0x400))
        ;
    else
        s = 0;
    if (s && (s->flags & 0x80))
        return 1;
    if (!DontRemoveCalls && s && s->cls == 4 && (SSR_FIELD(s, 0x3b, u8) & 4))
        return 0;
    return TupQueryCallSideEffect(t);
}

// 10bf5630 regs: t in ecx, forDeadStore in dl. Whether t (an operand or instruction) has a side effect;
// for dead-store elimination the operands of plain instructions count as well.
unsigned char TupQuerySideEffectHelper(TUPLE* t, unsigned char forDeadStore)
{
    TUPLE* l;
    unsigned a;

    switch (t->u.h.kind) {
    case TK_REG:
    case TK_SYM:
    case TK_DATAADDR:
    case TK_CODEADDR:
        goto leaf;
    case TK_INDIR:
        if (t->u.mem.base && TupQuerySideEffectHelper(t->u.mem.base, 0))
            return 1;
        if (t->u.mem.index && TupQuerySideEffectHelper(t->u.mem.index, 0))
            return 1;
    leaf:
        return (t->u.leaf.lflags & 0x40) || (t->u.leaf.lflags2 & 8);
    case TK_INSTR:
        if (t->u.h.opcode == 0x2d9 || t->u.h.opcode == 0x298)
            return 1;
        if (t->u.h.opcode > 0 && t->u.h.opcode < 0x273 && MdmQuerySideEffect(t))
            return 1;
        // fall through
    case TK_MBINSTR:
    case TK_QUESTION:
        if (forDeadStore) {
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (TupQuerySideEffectHelper(l, 0))
                    return 1;
                if (l->u.h.kind == TK_SYM && (l->u.reg.sym->fl6 & 1))
                    return 1;
            }
            for (l = t->u.instr.src; l; l = l->u.h.next)
                if (TupQuerySideEffectHelper(l, 0))
                    return 1;
        }
        return 0;
    case TK_RETURN:
    case TK_BRANCH:
    case TK_SWITCH:
        return 1;
    case TK_INTRINSIC:
        a = Intrin_attrs[t->u.intrin.intrin].flags;
        if (((a & 0x20) || MscCanCSEIntrin(t->u.intrin.intrin, t)) && MscWantToCSEIntrin(t))
            return 0;
        return !(a & 4);
    case TK_EHINSTR:
        if (t->u.h.opcode == 0x2e3)
            return !(Function->flags & FUNCF_EHS);
        if (t->u.h.opcode == 0x2d9 && ((int)t->u.eh.aux & 1))
            return 0;
        return 1;
    case TK_CALL:
        if (DontRemoveCalls)
            return 1;
        return TupQueryCallSideEffect(t);
    case TK_TUPLIST:
        if (t->u.h.kind == TK_TUPLIST && t->u.h.opcode == 0x2ce)
            return 1;
        for (l = t->u.tl.list; l; l = l->u.h.next)
            if (TupQuerySideEffectHelper(l, 1))
                return 1;
        return 0;
    case TK_EA:
    case TK_ICONST:
    case TK_8:
    case TK_FCONST:
    case TK_TEXT:
    case TK_REGSET:
    case TK_SYMSET:
    case TK_PRAGMA:
    case TK_ENTRY:
    case TK_EXIT:
    case TK_BLOCK:
    case TK_LABEL:
    case TK_SPLITPOINT:
        return 0;
    default:
        __assume(0);
    }
}

// the front-end symbol a call goes to: a direct target, or a dllimport through its import pointer
__forceinline static SSR* TupCallTargetSsr(TUPLE* t)
{
    TUPLE* target = t->u.instr.src;
    SSR* s;

    if (target->u.h.kind == TK_CODEADDR)
        return target->u.sym.u.ssr;
    if (!(TKBIT(target) & 0x1e))
        return 0;
    s = target->u.reg.sym->base->ssr;
    if (!s || !(SSR_FIELD(s, 0x37, u32) & 0x400))
        return 0;
    return s;
}

// the call-graph node of s is s's own (or, under POGO, that of the function s stands for)
#define CG_NODE_IS(s, node) \
    ((SSR_FUNC*)(s) == (node)->entry || (PogoMasterFlag == 1 && SSR_FIELD(s, 0xac, SSR_FUNC*) == (node)->entry))

// 10bf5810 regs: t in eax. How many globals the call may kill (from the callee's summary), -1 if unknown.
int TupCallSideEffectCardinality(TUPLE* t)
{
    SSR* s;
    CGNODE* node;
    int r = -1;

    if (BottomOpt) {
        s = TupCallTargetSsr(t);
        if (s && s->cls == 4 && (SSR_FIELD(s, 0x37, u32) & 0x4000) && !(((SSR_FUNC*)s)->flags50 & 0x20000)
            && !(t->u.call.f3f & 4) && (!(CurFunc->pragstat & 0x10000) || !TupCallHasIEEE(t))) {
            node = ((SSR_FUNC*)s)->cg;
            if (node && CG_NODE_IS(s, node) && (node->flags & 1))
                r = 0;
            else if (WpaGet_SS_EEIPSAFEGLOBALNOTKILLED(s))
                r = SsrTreeCardinality(WpaGet_SS_EEIPKILLEDSAFEGLOBS(s))
                   + SsrTreeCardinality(node && CG_NODE_IS(s, node) ? (void*)node->wpa[0] : 0);
        }
    }
    return r;
}

// 10bf5940 regs: t in edi
int TupQueryCallSideEffect(TUPLE* t)
{
    SSR* s;
    CGNODE* node;

    if (!BottomOpt)
        return 1;
    s = TupCallTargetSsr(t);
    if (!s || (t->u.call.f3f & 1))
        return 1;
    if ((*(unsigned char*)((char*)CurFunc + 0x1e) & 1) && TupCallHasIEEE(t))
        return 1;
    if ((t->u.call.f3f & 4) || s->cls != 4 || !(SSR_FIELD(s, 0x37, u32) & 0x4000))
        return 1;
    if (!WpaBUPass && (node = ((SSR_FUNC*)s)->cg) != 0 && CG_NODE_IS(s, node)
        && (node->flags >> 10 & 1) && !(t->u.call.f30 & 1))
        return 1;
    return TupQueryCallSsrSideEffect(s);
}

// 10bf5a20 regs: s in ecx. Whether a call to s may write memory, from its call-graph summary.
int TupQueryCallSsrSideEffect(SSR* s)
{
    CGNODE* node;
    int* p;

    if (!BottomOpt)
        return 1;
    if (s->cls == 4 && (SSR_FIELD(s, 0x37, u32) & 0x4000) && (node = ((SSR_FUNC*)s)->cg) != 0
        && CG_NODE_IS(s, node) && (node->flags & 1)) {
        p = CG_NODE_IS(s, node) ? CG_SUMMARY(node) : 0;
        if (*p == 0 && (!(CurFunc->pragstat & 0x10000) || (SSR_FIELD(s, 0x8e, u8) & 0x20))
            && !(((SSR_FUNC*)s)->flags50 & 0x20000)) {
            if (!(Function->entry->flags & 0x1000)
                && (!(Function->flags & FUNCF_EH20) || (SSR_FIELD(Module, 0x44c, u32) & 0x8000)))
                return 0;
            if (CG_NODE_IS(s, node) && (node->flags >> 1 & 1)) {
                p = CG_NODE_IS(s, node) ? CG_SUMMARY2(node) : 0;
                if (*p == 0)
                    return 0;
            }
        }
    }
    return 1;
}

// 10bf5b50 regs: t in eax. Whether a call's arguments reference a PAS index at or below the last
// conservative scope (only once the interference graph is built).
int TupCallReferenceTooBigPasIndex(TUPLE* t)
{
    TUPLE* l;

    if (InterfIsBuilt) {
        l = t->u.instr.src;
        if (t->u.h.kind == TK_CALL)
            l = l->u.h.next;
        for (; l; l = l->u.h.next)
            if (l->u.h.kind == TK_SYMSET && l->u.set.value <= LastConservativeScopeIndex)
                return 1;
    }
    return 0;
}

// 10bf5b90 regs: t on the stack. 0 only for a direct call to a compiled function marked IEEE-safe (0x20 at
// SSR_FUNC+0x8e).
__declspec(noinline) int TupCallHasIEEE(TUPLE* t)
{
    SSR* s;

    if (BottomOpt) {
        s = TupCallTargetSsr(t);
        if (!s)
            return 1;
        if (s->cls == 4 && (SSR_FIELD(s, 0x37, u32) & 0x4000) && (SSR_FIELD(s, 0x8e, u8) & 0x20))
            return 0;
    }
    return 1;
}

// 10bf5c00 regs: t in ecx. Side effects in t and, through single-definition temporaries, the trees that
// compute its operands.
int TupQuerySideEffectInTree(TUPLE* t)
{
    TUPLE* l;

    if (TupQuerySideEffectHelper(t, 0))
        return 1;
    for (l = t->u.instr.src; l; l = l->u.h.next) {
        if ((TKBIT(l) & TK_SYMREF_MASK) && l->u.reg.sym->def) {
            if (TupQuerySideEffectInTree(l->u.reg.sym->def))
                return 1;
        } else if (TupQuerySideEffectHelper(l, 0)) {
            return 1;
        }
    }
    for (l = t->u.instr.dst; l; l = l->u.h.next)
        if (TupQuerySideEffectHelper(l, 0))
            return 1;
    return 0;
}

// 10bf5c80 the front-end symbol behind an operand or instruction
SSR* TupGetFeSym(TUPLE* t)
{
    TUPLE* n;
    for (;;) {
        switch (t->u.h.kind) {
        case TK_CODEADDR:
            return t->u.sym.u.ssr;
        case TK_REG:
        case TK_SYM:
        case TK_DATAADDR:
            return t->u.reg.sym->base->ssr;
        case TK_EA:
        case TK_INDIR:
            if (t->u.mem.sym)
                return t->u.mem.sym->base->ssr;
            return 0;
        case TK_LABEL:
            return (SSR*)t->u.ins.x24.label;
        case TK_CALL:
        case TK_BRANCH:
            n = t->u.instr.src;
            break;
        case TK_ENTRY:
            return *(SSR**)t->u.ins.x20.entryInfo;
        default:
            return 0;
        }
        t = n;
    }
}

// 10bf5d10 regs: t in eax
SSR* TupGetCallFeSym(TUPLE* t)
{
    return TupCallTargetSsr(t);
}

// 10bf5d50 regs: l in eax, reg in ecx. The TK_REG in list l allocated to reg.
TUPLE* TupFindReg(TUPLE* l, SYM* reg)
{
    for (; l; l = l->u.h.next)
        if (l->u.h.kind == TK_REG && l->u.reg.reg == reg)
            break;
    return l;
}

// register r interferes with reg: the same register, or overlapping parts of one (al / ax / eax)
#define REG_OVERLAP(r, reg)                                                                                   \
    ((r)->base == (reg)->base                                                                                 \
     && ((r) == (reg) || ((r)->offset < (reg)->offset + (reg)->size && (reg)->offset < (r)->offset + (r)->size)))

// 10bf5d70 regs: t in eax, reg on the stack. The source of t (a register or register set) that reg
// interferes with.
__declspec(noinline) TUPLE* TupFindSrcRegInterf(TUPLE* t, SYM* reg)
{
    TUPLE* l = t->u.instr.src;
    SYM* rb = reg->base;

    for (; l; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG
            && l->u.reg.reg->base == rb
            && (l->u.reg.reg == reg
                || (l->u.reg.reg->offset < reg->offset + reg->size && reg->offset < l->u.reg.reg->offset + l->u.reg.reg->size)))
            return l;
        if (l->u.h.kind == TK_REGSET && SbvTestBitCInl((SBV*)l->u.set.value, rb->key))
            return l;
    }
    return l;
}

// 10bf5e00 regs: t in eax, reg in edi
__declspec(noinline) TUPLE* TupFindDstRegInterf(TUPLE* t, SYM* reg)
{
    TUPLE* l;
    SYM* base = reg->base;

    for (l = t->u.instr.dst; l; l = l->u.h.next) {
        if (l->u.h.kind == TK_REG) {
            if (l->u.reg.reg->base == base &&
                (l->u.reg.reg == reg ||
                 (l->u.reg.reg->offset < reg->offset + reg->size &&
                  reg->offset < l->u.reg.reg->offset + l->u.reg.reg->size)))
                break;
        } else if (l->u.h.kind == TK_REGSET && SbvTestBit((SBV*)l->u.set.value, base->key)) {
            break;
        }
    }
    return l;
}

// a SYM operand that is s or overlaps it inside the same base
#define SYM_OVERLAP(a, s)                                                                                     \
    ((a) == (s)                                                                                               \
     || ((a)->base == (s)->base && (a)->offset < (s)->offset + (s)->size && (s)->offset < (a)->offset + (a)->size))

// 10bf5e60 regs: t in eax, s in esi
TUPLE* TupFindSrcSym(TUPLE* t, SYM* s)
{
    TUPLE* l;

    for (l = t->u.instr.src; l; l = l->u.h.next)
        if ((TKBIT(l) & TK_SYMREF_MASK) && SYM_OVERLAP(l->u.reg.sym, s))
            break;
    return l;
}

// 10bf5eb0 regs: t in eax, s in esi
TUPLE* TupFindDstSym(TUPLE* t, SYM* s)
{
    TUPLE* l;

    for (l = t->u.instr.dst; l; l = l->u.h.next)
        if ((TKBIT(l) & TK_SYMREF_MASK) && REG_OVERLAP(l->u.reg.sym, s))
            break;
    return l;
}

// 10bf5f00 regs: t in eax, use in esi. Follows t's result through copies to the call or intrinsic using it.
TUPLE* TupFindUseCallOrIntrinsic(TUPLE* t, TUPLE** use)
{
    TUPLE* d;
    for (t = TupFindUseSym(t, (d = t->u.instr.dst)->u.reg.sym, use);
         t && t->u.h.opcode != 0x2be && t->u.h.opcode != OPINTRINSIC;
         t = TupFindUseSym(t, (d = t->u.instr.dst)->u.reg.sym, use))
        ;
    return t;
}

// 10bf5f40 regs: t in eax, s in ecx, use on the stack. The next instruction after t using s (its source
// operand in *use).
__declspec(noinline) TUPLE* TupFindUseSym(TUPLE* t, SYM* s, TUPLE** use)
{
    TUPLE* l;

    for (t = t->u.h.next; t; t = t->u.h.next) {
        if (TUP_IS_INSTR(t)) {
            if ((l = TupFindSrcSym(t, s)) != 0) {
                if (use)
                    *use = l;
                return t;
            }
        } else if ((TKBIT(t) & TK_LEAF_MASK) && (TKBIT(t) & TK_SYMREF_MASK) && SYM_OVERLAP(t->u.reg.sym, s)) {
            if (use)
                *use = t;
            return 0;
        }
    }
    return 0;
}

// 10bf5fd0 regs: s in eax, t in ecx, use on the stack. The next use of block temporary s: first among the
// sources after *use in t, then in the following instructions up to the end of the block or a branch.
TUPLE* TupFindNextBLTUse(SYM* s, TUPLE* t, TUPLE** use)
{
    TUPLE* l = 0;
    TUPLE* b = t;

    if (use && *use)
        for (l = (*use)->u.h.next; l; l = l->u.h.next)
            if (l->u.h.kind == TK_REG && SYM_OVERLAP(l->u.reg.sym, s))
                goto found;
    do {
        b = b->u.h.next;
        if (!b)
            break;
        if (b->u.h.kind == TK_BLOCK || b->u.h.kind == TK_LABEL || (TKBIT(b) & (1 << TK_BRANCH | 1 << TK_SWITCH)))
            return 0;
        if (TUP_IS_INSTR(b))
            l = TupFindSrcSym(b, s);
    } while (!l);
found:
    if (use)
        *use = l;
    return b;
}

// 10bf6070 regs: s in eax, t in ecx, def on the stack. The first definition of block temporary s before t
// that does not also use it.
TUPLE* TupFindFirstBLTDef(SYM* s, TUPLE* t, TUPLE** def)
{
    TUPLE* d;
    TUPLE* b = t->u.ins.prev;

    TUP_ASSERT(s->fl7 & 0x40, 0x2431);
    for (; b; b = b->u.ins.prev) {
        if (TUP_IS_INSTR(b) && (d = TupFindDstSym(b, s)) != 0 && !TupFindSrcSym(b, s)) {
            if (def)
                *def = d;
            return b;
        }
    }
    return 0;
}

// 10bf60e0 regs: t in eax, s in ecx, def on the stack
__declspec(noinline) TUPLE* TupFindDefSym(TUPLE* t, SYM* s, TUPLE** def)
{
    TUPLE* d;

    for (t = t->u.ins.prev; t; t = t->u.ins.prev) {
        if (TUP_IS_INSTR(t) && (d = TupFindDstSym(t, s)) != 0) {
            if (def)
                *def = d;
            return t;
        }
    }
    return 0;
}

// 10bf6120 regs: t in eax, s in ecx, def on the stack (limit is always 0x7fffffff)
TUPLE* TupFindDefSymBBLimited(TUPLE* t, SYM* s, TUPLE** def, int limit)
{
    TUPLE* d;

    for (t = t->u.ins.prev; t && t->u.h.kind != TK_BLOCK; t = t->u.ins.prev) {
        if (TUP_IS_INSTR(t) && (d = TupFindDstSym(t, s)) != 0) {
            if (def)
                *def = d;
            return t;
        }
        if (--limit == 0)
            return 0;
    }
    return 0;
}

// 10bf6170 regs: t in eax, s in ecx (def unused, limit always 0x7fffffff). Like TupFindDefSymBBLimited,
// but gives up at an instruction that may partly write s.
TUPLE* TupFindProperDefSymBBLimited(TUPLE* t, SYM* s, TUPLE** def, int limit)
{
    TUPLE* l;

    for (t = t->u.ins.prev; t && t->u.h.kind != TK_BLOCK; t = t->u.ins.prev) {
        if (TUP_IS_INSTR(t)) {
            if (TupFindDstSym(t, s))
                return t;
            if (!Globopt_flag || FWvmSafe)
                return 0;
            for (l = t->u.instr.dst; l; l = l->u.h.next)
                if (ItfPartialInterfSymLeaf(s, l))
                    return 0;
        }
        if (--limit == 0)
            return 0;
    }
    return 0;
}

// 10bf61e0 regs: t in eax, s in ecx
TUPLE* TupFindNextUseBB(TUPLE* t, SYM* s)
{
    for (t = t->u.h.next; t && t->u.h.kind != TK_BLOCK; t = t->u.h.next)
        if (TUP_IS_INSTR(t) && TupFindSrcSym(t, s))
            return t;
    return 0;
}

// 10bf6220 regs: t in eax, reg in edi, use on the stack. The next instruction in t's block (stopping at a
// label) that reads reg.
TUPLE* TupFindRegUseBB(TUPLE* t, SYM* reg, TUPLE** use)
{
    TUPLE* l;

    *use = 0;
    for (t = TupFindNextLabelOrInstrBB(t); t && TUP_IS_INSTR(t); t = TupFindNextLabelOrInstrBB(t)) {
        if ((l = TupFindSrcRegInterf(t, reg)) != 0) {
            *use = l;
            return t;
        }
    }
    return 0;
}

// 10bf62a0 regs: t in eax, reg in ecx, def on the stack
TUPLE* TupFindRegDefBB(TUPLE* t, SYM* reg, TUPLE** def)
{
    TUPLE* d;

    *def = 0;
    for (t = TupFindPrevInstrBB(t); t; t = TupFindPrevInstrBB(t)) {
        if ((d = TupFindDstRegInterf(t, reg)) != 0) {
            *def = d;
            return t;
        }
    }
    return 0;
}

// an unconditional jump: no condition-code setters, and not one of the machine-level conditional or
// call-like branch opcodes (OPLEAVE-like 0x2c6, MD opcodes 0x316..0x476 except jmp forms)
#define TUP_IS_UNCOND_JUMP(t)                                                                                  \
    ((t)->u.br.ccsetters == 0 && (t)->u.h.opcode != 0x2c6                                                     \
     && !((t)->u.h.opcode > 0x315 && (t)->u.h.opcode < 0x477 && (t)->u.h.opcode != 0x381                      \
          && (t)->u.h.opcode != 0x399 && (t)->u.h.opcode != 0x408 && (t)->u.h.opcode != 0x409))

// 10bf6320 regs: t in eax, reg in ecx, def on the stack. Like TupFindRegDefBB, but continues across block
// boundaries until a jump or return.
TUPLE* TupFindRegDefExtendedBB(TUPLE* t, SYM* reg, TUPLE** def)
{
    TUPLE* d;

    *def = 0;
    for (t = TupFindPrevInstr(t); t; t = TupFindPrevInstr(t)) {
        if (t->u.h.kind == TK_BRANCH && TUP_IS_UNCOND_JUMP(t))
            return 0;
        if (t->u.h.kind == TK_RETURN)
            return 0;
        if ((d = TupFindDstRegInterf(t, reg)) != 0) {
            *def = d;
            return t;
        }
    }
    return 0;
}

// 10bf63d0 regs: t in ecx, reg in edx. Whether reg may be read before it is written on some path from t;
// jumps are followed and labels marked with TupCopyStamp so each is visited once.
int TupListUsesRegInternal(TUPLE* t, SYM* reg)
{
    TUPLE* target;
    SSR_LABEL* lab;

    for (; t->u.h.kind != TK_EXIT; t = t->u.h.next) {
        if (TUP_IS_INSTR(t)) {
            if (TupFindSrcRegInterf(t, reg))
                return 1;
            if (TupFindDstRegInterf(t, reg))
                return 0;
            if (t->u.h.kind == TK_RETURN)
                return 0;
            if (t->u.h.kind == TK_BRANCH) {
                target = t->u.instr.src;
                if (target->u.h.kind != TK_CODEADDR)
                    return 1;
                lab = (SSR_LABEL*)target->u.sym.u.ssr;
                if (lab->cls != 3 || !lab->tuple)
                    return 1;
                if (TUP_IS_UNCOND_JUMP(t))
                    t = lab->tuple;
                else if (TupListUsesRegInternal(lab->tuple, reg))
                    return 1;
            }
        }
        if (t->u.h.kind == TK_LABEL) {
            if (t->u.label.f34 == TupCopyStamp)
                return 0;
            t->u.label.f34 = TupCopyStamp;
        }
    }
    return 0;
}

// 10bf64c0 regs: opcode in eax
unsigned char TupIsOpcodeSignSensitive(unsigned opcode)
{
    switch (opcode) {
    case 0x291:
    case 0x2ad:
    case 0x2ae:
    case 0x2af:
    case 0x2b0:
    case 0x2b6:
    case 0x2b9:
    case 0x2ba:
    case 0x2bb:
    case 0x2bc:
        return 1;
    default:
        return 0;
    }
}

// 10bf6520 regs: opcode in eax
unsigned char TupIsOpcodeAssertion(unsigned opcode)
{
    if (opcode >= 0x2b7) {
        _ReadWriteBarrier();
        if (opcode <= 0x2bc)
            return 1;
    }
    return 0;
}

// 10bf6540 regs: to in esi, from in edx. Appends from's sources to to's.
void TupTransferSrcs(TUPLE* to, TUPLE* from)
{
    TUPLE* l = to->u.instr.src;
    TUPLE* last;

    if (l) {
        do {
            last = l;
            l = l->u.h.next;
        } while (l);
        if (last) {
            last->u.h.next = from->u.instr.src;
            from->u.instr.src = 0;
            return;
        }
    }
    to->u.instr.src = from->u.instr.src;
    from->u.instr.src = 0;
}

// 10bf6570 regs: both on the stack. Moves from's PAS (TK_SYMSET) sources and destinations to to.
NOINL
void TupTransferSymsets(TUPLE* to, TUPLE* from)
{
    TUPLE* l;
    TUPLE* next;

    for (l = from->u.instr.src; l; l = next) {
        next = l->u.h.next;
        if (l->u.h.kind == TK_SYMSET) {
            TupUnlinkSrc(from, l);
            TupAppendSrc(to, l);
        }
    }
    for (l = from->u.instr.dst; l; l = next) {
        next = l->u.h.next;
        if (l->u.h.kind == TK_SYMSET) {
            TupUnlinkDst(from, l);
            TupAppendDst(to, l);
        }
    }
}
INL

// 10bf6610 regs: opcode in eax
unsigned char TupIsOpcodeUnary(unsigned opcode)
{
    switch (opcode) {
    case 0x28a:
    case 0x28c:
    case 0x28d:
    case 0x28f:
    case 0x290:
    case 0x291:
    case 0x292:
    case 0x293:
    case 0x294:
    case 0x295:
    case 0x296:
    case 0x299:
    case 0x29a:
    case 0x29d:
    case 0x29e:
    case 0x2a1:
    case 0x2c0:
    case 0x2c9:
    case 0x2f0:
        return 1;
    default:
        return 0;
    }
}

// 10bf66a0 regs: t in eax
unsigned char TupIsBinary(TUPLE* t)
{
    switch (t->u.h.opcode) {
    case 0x2a5:
    case 0x2a6:
    case 0x2a7:
    case 0x2a9:
    case 0x2aa:
    case 0x2ab:
    case 0x2ac:
    case 0x2ad:
    case 0x2ae:
    case 0x2af:
    case 0x2b0:
    case 0x2b1:
    case 0x2b6:
    case 0x2b7:
    case 0x2b8:
    case 0x2b9:
    case 0x2ba:
    case 0x2bb:
    case 0x2bc:
        return 1;
    default:
        return 0;
    }
}

// 10bf66f0 regs: opcode in eax
unsigned char TupIsOpcodeCommutative(unsigned opcode)
{
    switch (opcode) {
    case 0x2a5:
    case 0x2a7:
    case 0x2aa:
    case 0x2ab:
    case 0x2ac:
    case 0x2b7:
    case 0x2b8:
        return 1;
    default:
        return 0;
    }
}

// 10bf6730 regs: t in eax
unsigned char TupIsCommutative(TUPLE* t)
{
    switch (t->u.h.opcode) {
    case 0x2a5:
    case 0x2a7:
    case 0x2aa:
    case 0x2ab:
    case 0x2ac:
    case 0x2b7:
    case 0x2b8:
        return 1;
    default:
        return 0;
    }
}

// 10bf6770 shifts and rotates (OPSHL 0x2a9, OPSHR 0x2b0, rotate intrinsics 0xe9..0xeb)
unsigned char TupIsShiftOp(TUPLE* t)
{
    switch (t->u.h.opcode) {
    case 0x2a9:
    case 0x2b0:
        return 1;
    case OPINTRINSIC: {
        unsigned intrin = t->u.intrin.intrin;
        if (intrin >= 0xe9 && intrin <= 0xeb)
            return 1;
        break;
    }
    default:
        break;
    }
    return 0;
}

// an operand that names a single-definition temporary: comparisons follow it to its defining tree
#define TUP_IS_TREE_TMP(l) ((TKBIT(l) & TK_SYMREF_MASK) && (l)->u.reg.sym->def)

// 10bf67a0 total order on expression trees (CSE, switch and tail merging); 0 if a and b compute the same
// value. Leaves defined by single-definition temporaries compare by their defining trees.
int TupCmpInstrs(TUPLE* a, TUPLE* b)
{
    volatile __int64 pad;
    TUPLE* la;
    TUPLE* lb;
    TY ta;
    TY tb;
    int r;

    (void)pad;
    while (a != b) {
        if (!a)
            return -1;
        if (!b)
            return 1;
        if (a->u.h.opcode != b->u.h.opcode) {
            if (a->u.h.opcode == OPCONVERT && TyCompatible(a->u.h.type, a->u.instr.src->u.h.type)) {
                a = a->u.instr.src;
                continue;
            }
            if (b->u.h.opcode == OPCONVERT && TyCompatible(b->u.h.type, b->u.instr.src->u.h.type)) {
                b = b->u.instr.src;
                continue;
            }
            return a->u.h.opcode < b->u.h.opcode ? -1 : 1;
        }
        if (TKBIT(a) & TK_LEAF_MASK) {
            if (!(TKBIT(b) & TK_LEAF_MASK))
                return -1;
            if (TUP_IS_TREE_TMP(a) && TUP_IS_TREE_TMP(b)) {
                a = a->u.reg.sym->def;
                b = b->u.reg.sym->def;
                continue;
            }
            if (a->u.h.kind == TK_INDIR && (!a->u.mem.base || TUP_IS_TREE_TMP(a->u.mem.base))
                && (!a->u.mem.index || TUP_IS_TREE_TMP(a->u.mem.index)) && b->u.h.kind == TK_INDIR
                && (!b->u.mem.base || TUP_IS_TREE_TMP(b->u.mem.base))
                && (!b->u.mem.index || TUP_IS_TREE_TMP(b->u.mem.index))) {
                if ((r = TupCmpMemRefFields(a, b)) != 0)
                    return r;
                if (a->u.mem.base && b->u.mem.base) {
                    if ((r = TupCmpInstrs(a->u.mem.base->u.reg.sym->def, b->u.mem.base->u.reg.sym->def)) != 0)
                        return r;
                } else if (a->u.mem.base || b->u.mem.base) {
                    return a->u.mem.base ? 1 : -1;
                }
                if (a->u.mem.index && b->u.mem.index)
                    return TupCmpInstrs(a->u.mem.index->u.reg.sym->def, b->u.mem.index->u.reg.sym->def);
                if (a->u.mem.index || b->u.mem.index)
                    return a->u.mem.index ? 1 : -1;
                return 0;
            }
            return TupCmpLeafs(a, b);
        }
        if (TKBIT(b) & TK_LEAF_MASK)
            return 1;
        if (!FTupCmpPasIndex && a->u.h.kind == TK_EHINSTR) {
            switch (a->u.h.opcode) {
            case 0x2cf:
            case 0x2d1:
            case 0x2d3:
            case 0x2df:
            case 0x2e0:
            case 0x2e8:
                return 1;
            }
        }
        ta = a->u.h.type;
        tb = b->u.h.type;
        if (ta != tb && (TupIsOpcodeSignSensitive(a->u.h.opcode) || !TyCompatible(ta, tb)))
            return ta < tb ? -1 : 1;
        if (a->u.h.opcode == OPCONVERT && (ta & 0xfff) > (a->u.instr.src->u.h.type & 0xfff)
            && a->u.instr.src->u.h.type != b->u.instr.src->u.h.type)
            return a->u.instr.src->u.h.type < b->u.instr.src->u.h.type ? -1 : 1;

        la = a->u.instr.dst;
        lb = b->u.instr.dst;
        while (la) {
            if (!lb)
                return 1;
            if (!FTupCmpPasIndex && (TupSkipPas(&lb) | TupSkipPas(&la)))
                continue;
            if (TUP_IS_TREE_TMP(la) && TUP_IS_TREE_TMP(lb)) {
                if (la->u.h.kind != lb->u.h.kind)
                    return la->u.h.kind < lb->u.h.kind ? -1 : 1;
                if (!TyCompatible(la->u.h.type, lb->u.h.type))
                    return la->u.h.type < lb->u.h.type ? -1 : 1;
            } else if ((r = TupCmpLeafs(la, lb)) != 0) {
                return r;
            }
            la = la->u.h.next;
            lb = lb->u.h.next;
        }
        if (lb)
            return -1;

        la = a->u.instr.src;
        lb = b->u.instr.src;
        while (la) {
            if (!lb)
                return 1;
            if (!FTupCmpPasIndex && (TupSkipPas(&lb) | TupSkipPas(&la)))
                continue;
            if ((r = TupCmpInstrs(la, lb)) != 0)
                return r;
            la = la->u.h.next;
            lb = lb->u.h.next;
        }
        if (lb)
            return -1;

        switch (a->u.h.kind) {
        case TK_CALL:
            if (a->u.h.opcode > 0 && a->u.h.opcode < 0x273 && b->u.h.opcode > 0 && b->u.h.opcode < 0x273)
                return 0;
            if (a->u.call.callflags != b->u.call.callflags)
                return a->u.call.callflags < b->u.call.callflags ? -1 : 1;
            return 0;
        case TK_BRANCH:
            if (((CCBITS*)&a->u.h.type)->cc != ((CCBITS*)&b->u.h.type)->cc)
                return ((CCBITS*)&a->u.h.type)->cc < ((CCBITS*)&b->u.h.type)->cc ? -1 : 1;
            return 0;
        case TK_QUESTION:
            if (a->u.q.cc != b->u.q.cc)
                return a->u.q.cc < b->u.q.cc ? -1 : 1;
            return 0;
        case TK_INTRINSIC:
            if (a->u.intrin.intrin != b->u.intrin.intrin)
                return a->u.intrin.intrin < b->u.intrin.intrin ? -1 : 1;
            return 0;
        case TK_TUPLIST:
            return 1;
        case TK_INSTR:
        case TK_MBINSTR:
        case TK_RETURN:
        case TK_EHINSTR:
            return 0;
        default:
            __assume(0);
        }
    }
    return 0;
}

// 10bf6d20 total order on operands; 0 if a and b are the same operand
int TupCmpLeafs(TUPLE* a, TUPLE* b)
{
    int r;
    char* sa;
    char* sb;

    if (a == b)
        return 0;
    if (!a)
        return -1;
    if (!b)
        return 1;
    if (a->u.h.kind != b->u.h.kind)
        return a->u.h.kind < b->u.h.kind ? -1 : 1;
    if (!TyCompatible(a->u.h.type, b->u.h.type))
        return a->u.h.type < b->u.h.type ? -1 : 1;
    switch (a->u.h.kind) {
    case TK_REG:
        if (a->u.reg.reg != b->u.reg.reg)
            return a->u.reg.reg->key < b->u.reg.reg->key ? -1 : 1;
        // fall through
    case TK_SYM:
    case TK_DATAADDR:
        return SymCmpSym(a->u.reg.sym, b->u.reg.sym);
    case TK_CODEADDR:
        if (a->u.sym.u.ssr == b->u.sym.u.ssr)
            return 0;
        return a->u.sym.u.ssr->key < b->u.sym.u.ssr->key ? -1 : 1;
    case TK_EA:
    case TK_INDIR:
        if ((r = TupCmpMemRefFields(a, b)) != 0)
            return r;
        if ((r = TupCmpLeafs(a->u.mem.base, b->u.mem.base)) != 0)
            return r;
        if ((r = TupCmpLeafs(a->u.mem.index, b->u.mem.index)) != 0)
            return r;
        return 0;
    case TK_ICONST:
        if (a->u.icon.value == b->u.icon.value)
            return 0;
        return a->u.icon.value > b->u.icon.value ? 1 : -1;
    case TK_FCONST:
        if (_FMcompare(a->u.fcon.value, 1, b->u.fcon.value))
            return 0;
        return _FMcompare(a->u.fcon.value, 4, b->u.fcon.value) ? -1 : 1;
    case TK_REGSET:
        if (SbvCmp((SBV*)b->u.set.value, (SBV*)a->u.set.value) == 1)
            return 0;
        return SbvCount((SBV*)a->u.set.value) < SbvCount((SBV*)b->u.set.value) ? -1 : 1;
    case TK_SYMSET:
        if (a->u.set.value == b->u.set.value)
            return 0;
        return a->u.set.value < b->u.set.value ? -1 : 1;
    case TK_TEXT:
        sa = (char*)a->u.set.value;
        sb = (char*)b->u.set.value;
        if (!sa)
            return -1;
        if (!sb)
            return 1;
        return strcmp(sa, sb);
    default:
        __assume(0);
    }
}

// 10bf6f70 regs: a in esi, b in eax. Displacement, segment, scale, (alignment, PAS index) and base symbol.
int TupCmpMemRefFields(TUPLE* a, TUPLE* b)
{
    if (a->u.mem.disp != b->u.mem.disp)
        return a->u.mem.disp >= b->u.mem.disp ? 1 : -1;
    if ((a->u.leaf.lflags2 & 7) != (b->u.leaf.lflags2 & 7))
        return (a->u.leaf.lflags2 & 7) < (b->u.leaf.lflags2 & 7) ? -1 : 1;
    if ((a->u.leaf.lflags & 0xf) != (b->u.leaf.lflags & 0xf))
        return (a->u.leaf.lflags & 0xf) < (b->u.leaf.lflags & 0xf) ? -1 : 1;
    if (FTupCmpIndirAlign && a->u.mem.align != b->u.mem.align)
        return a->u.mem.align < b->u.mem.align ? -1 : 1;
    if (FTupCmpIndirPasIndex && a->u.mem.pas != b->u.mem.pas)
        return a->u.mem.pas < b->u.mem.pas ? -1 : 1;
    return SymCmpSym(a->u.mem.sym, b->u.mem.sym);
}

// 10bf6fe0 whether a and b are the same final (allocated) operand
unsigned char TupAreSameFinalLeaf(TUPLE* a, TUPLE* b)
{
    if (!a)
        return b == 0;
    if (!b || a->u.h.kind != b->u.h.kind || !TyCompatible(a->u.h.type, b->u.h.type))
        return 0;
    switch (a->u.h.kind) {
    case TK_REG:
        return a->u.reg.reg == b->u.reg.reg;
    case TK_SYM:
    case TK_DATAADDR:
        return SymCmpSym(a->u.reg.sym, b->u.reg.sym) == 0;
    case TK_CODEADDR:
        return a->u.sym.u.ssr == b->u.sym.u.ssr;
    case TK_EA:
    case TK_INDIR:
        return a->u.mem.sym == b->u.mem.sym && a->u.mem.disp == b->u.mem.disp
            && !((a->u.leaf.lflags2 ^ b->u.leaf.lflags2) & 7) && !((a->u.leaf.lflags ^ b->u.leaf.lflags) & 0xf)
            && TupAreSameFinalLeaf(a->u.mem.base, b->u.mem.base)
            && TupAreSameFinalLeaf(a->u.mem.index, b->u.mem.index);
    case TK_ICONST:
        return a->u.icon.value == b->u.icon.value;
    case TK_FCONST:
        return _FMcompare(a->u.fcon.value, 1, b->u.fcon.value) != 0;
    case TK_REGSET:
        return SbvCmp((SBV*)b->u.set.value, (SBV*)a->u.set.value);
    case TK_SYMSET:
        return 1;
    default:
        __assume(0);
    }
}

// 10bf7130 skips PAS (TK_SYMSET) operands; whether any were skipped
unsigned char TupSkipPas(TUPLE** pl)
{
    unsigned char skipped = 0;

    while (*pl && (*pl)->u.h.kind == TK_SYMSET) {
        *pl = (*pl)->u.h.next;
        skipped = 1;
    }
    return skipped;
}

// 10bf7150 regs: a in eax, b in ecx. Whether two operand lists name the same final operands, PAS
// operands aside.
unsigned char TupLeafListsAreEquivalent(TUPLE* a, TUPLE* b)
{
    for (; b; b = b->u.h.next) {
        while (b && b->u.h.kind == TK_SYMSET)
            b = b->u.h.next;
        while (a && a->u.h.kind == TK_SYMSET)
            a = a->u.h.next;
        if (!b)
            break;
        if (!a || !TupAreSameFinalLeaf(b, a))
            return 0;
        a = a->u.h.next;
    }
    while (a && a->u.h.kind == TK_SYMSET)
        a = a->u.h.next;
    return a == 0;
}

// 10bf71c0 an instruction that is not just the definition of a tree temporary
unsigned char TupIsStatementRoot(TUPLE* t)
{
    switch (t->u.h.kind) {
    case TK_INSTR:
    case TK_MBINSTR:
    case TK_CALL:
    case TK_QUESTION:
    case TK_INTRINSIC:
        if (t->u.instr.dst && TUP_IS_TREE_TMP(t->u.instr.dst))
            return 0;
        return 1;
    case TK_RETURN:
    case TK_BRANCH:
    case TK_SWITCH:
        return 1;
    default:
        return 0;
    }
}

// 10bf7210 regs: ty in eax, v on the stack. v truncated to ty's size: zero-extended for unsigned types,
// sign-extended otherwise.
__declspec(noinline) __int64 TupFixIval(__int64 v, TY ty)
{
    int shift = (8 - (ty & 0xfff)) * 8;

    if ((ty & 0xf000) == 0x2000)
        return v & (0xffffffffffffffffui64 >> shift);
    return (v << shift) >> shift;
}

// 10bf7270 regs: ty in eax
__int64 TupMinValForType(TY ty)
{
    if ((ty & 0xf000) == 0x1000)
        return -1i64 << ((ty & 0xfff) * 8 - 1);
    return 0;
}

NOINL
// 10bf72a0 regs: t in eax, v on the stack. Compares an integer constant with v taken at t's type.
__declspec(noinline) int TupCmpIval(TUPLE* t, __int64 v)
{
    v = TupFixIval(v, t->u.h.type);
    if (t->u.icon.value == v)
        return 0;
    return t->u.icon.value < v ? -1 : 1;
}
INL

// 10bf72f0 numbers the instructions and labels of first..last
void TupNumberTuplesInRange(TUPLE* first, TUPLE* last)
{
    unsigned n = 0;

    if (first != last->u.h.next) {
        while (first != last->u.h.next) {
            if (TUP_IS_INSTR(first) || first->u.h.kind == TK_LABEL)
                first->u.ins.seqno = (u16)++n;
            first = first->u.h.next;
        }
        TUP_ASSERT(n < 0x10000, 0x2ae8);
    }
}

// 10bf7330 regs: f in eax. Sets every instruction's owning block.
void TupSetInstrBlock(FUNC* f)
{
    TUPLE** end = &((BLOCK*)f->fg->g.last)->end->u.h.next;
    TUPLE* t = ((BLOCK*)f->fg->g.first)->first;
    BLOCK* bb = 0;

    for (; t != *end; t = t->u.h.next) {
        if (t->u.h.kind == TK_BLOCK)
            bb = t->u.ins.x20.bb;
        if (TUP_IS_INSTR(t))
            t->u.ins.x24.bb = bb;
    }
}

// 10bf7360 regs: t in eax
__declspec(noinline) void TupInvertCBranch(TUPLE* t)
{
    if (PogoFlag)
        PogoTupInvertCBranch(t);
    TupInvertCBranchCondCode(t);
}

// the flags register (RegSym[117]) read by a machine-level conditional branch
#define REG_FLAGS (&RegSym[117])

// 10bf7380 regs: t in esi. Negates a conditional branch's condition; a machine branch also gets the flags
// register of the new condition.
void TupInvertCBranchCondCode(TUPLE* t)
{
    unsigned char cc;

    if (t->u.h.opcode > 0 && t->u.h.opcode < OP_MACH_LAST) {
        cc = TupCCInverse[((CCBITS*)&t->u.h.type)->cc];
        {
            TUPLE* fl = TupFindSrcRegInterf(t, REG_FLAGS);
            _ReadWriteBarrier();
            fl->u.reg.reg = &RegSym[MdCCToReg[TupCCEncode[cc]]];
        }
    }
    ((CCBITS*)&t->u.h.type)->cc = TupCCInverse[((CCBITS*)&t->u.h.type)->cc];
    if (t->u.h.opcode > OP_FIRSTWVM && t->u.h.opcode < OP_LASTWVM)
        WvmLoCorrectCBranch(t);
    ((CCBITS*)&t->u.h.type)->inverted = ~((CCBITS*)&t->u.h.type)->inverted;
}

// 10bf7410 regs: t in esi. Swaps the sense of a conditional branch's operands.
void TupReverseCBranch(TUPLE* t)
{
    unsigned char cc;

    if (PogoFlag)
        PogoTupReverseCBranch(t);
    if (t->u.h.opcode > 0 && t->u.h.opcode < OP_MACH_LAST) {
        cc = TupCCReverse[((CCBITS*)&t->u.h.type)->cc];
        TupFindSrcRegInterf(t, REG_FLAGS)->u.reg.reg = &RegSym[MdCCToReg[TupCCEncode[cc]]];
    }
    ((CCBITS*)&t->u.h.type)->cc = TupCCReverse[((CCBITS*)&t->u.h.type)->cc];
}

// 10bf7490 regs: t in eax
__declspec(noinline) int TupHasFallThrough(TUPLE* t)
{
    if ((t->u.h.kind == TK_BRANCH && TUP_IS_UNCOND_JUMP(t)) || t->u.h.kind == TK_SWITCH)
        return 0;
    if (!SdsuIsValid && t->u.h.kind == TK_RETURN)
        return 0;
    return 1;
}

// SymSetSyDef as LTCG inlined it here: set the def of s and of the members of its equivalence class that
// overlap it
__forceinline static void SymSetSyDefInl(SYM* s, TUPLE* t)
{
    SYM* e = s->base;

    if (!e->equivNext) {
        s->def = t;
        return;
    }
    for (; e; e = e->equivNext)
        if (e == s || (e->offset < s->offset + s->size && s->offset < e->offset + e->size))
            e->def = t;
}

// 10bf74f0 regs: tl in ebx. Gives a TK_TUPLIST the summary operands of its sub-stream: the sources not
// computed inside it and the destinations, with the physical registers it clobbers as a register set.
// The original inlines the SBV helpers and SymSetSyDef here but calls the tuple helpers.
NOINL
void TupCanonicalizeTupList(TUPLE* tl)
{
    SBV* regs;
    TUPLE* t;
    TUPLE* l;
    TUPLE* d;
    TUPLE* p;
    TUPLE* prev;
    TUPLE* rs;
    unsigned key;
    SBVNODE* node;
    SYM* s;
    SYM* e;

    // SbvCreate(1), inlined
    regs = rgbvFreeList[1];
    if (regs) {
        rgbvFreeList[1] = *(SBV**)regs;
        *(SBV**)regs = 0;
    } else {
        regs = (SBV*)getmem(1, 8);
    }
    regs->kind = 1;

    for (t = tl->u.tl.list; t; t = t->u.h.next) {
        for (l = t->u.instr.src; l; l = l->u.h.next) {
            if (TUP_IS_TREE_TMP(l) && (d = TupFindDstSym(tl, l->u.reg.sym)) != 0) {
                // computed inside: drop the summary destination
                prev = 0;
                for (p = tl->u.instr.dst; p && p != d; p = p->u.h.next)
                    prev = p;
                if (prev)
                    prev->u.h.next = d->u.h.next;
                else
                    tl->u.instr.dst = d->u.h.next;
                if (TKBIT(d) & (1 << TK_EA | 1 << TK_INDIR))
                    TupRemoveMemRefRegs(tl, d);
                TupFree(d);
                if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG) {
                    // SbvSetBit(key, regs), inlined; SbvGetOrAddNode stays a call
                    key = l->u.reg.reg->base->key;
                    node = SbvGetOrAddNode(regs, key);
                    node->bits |= BIT_masks[key & 63];
                }
            } else if (!(l->u.leaf.lflags & 0x20)) {
                TupAppendSrc(tl, l);
            }
        }
        for (l = t->u.instr.dst; l; l = l->u.h.next) {
            if (l->u.h.kind == TK_REGSET) {
                SbvOr(regs, (SBV*)l->u.set.value);
                continue;
            }
            d = TupAppendDst(tl, l);
            if (TUP_IS_TREE_TMP(l)) {
                // SymSetSyDefInl(d->u.reg.sym, tl), inlined
                s = d->u.reg.sym;
                e = s->base;
                if (!e->equivNext) {
                    s->def = tl;
                } else {
                    for (; e; e = e->equivNext)
                        if (e == s || (e->offset < s->offset + s->size && s->offset < e->offset + e->size))
                            e->def = tl;
                }
            }
            if (l->u.h.kind == TK_REG && l->u.reg.reg->kind == SK_REG) {
                // SbvClrBit(regs, key), inlined; SbvFreeNode stays a call
                key = l->u.reg.reg->base->key;
                for (node = regs->head; node; node = node->next) {
                    if (node->base >= (key & ~63u)) {
                        if (node->base == (key & ~63u)) {
                            node->bits &= BIT_clear_masks[key & 63];
                            if (node->bits == 0)
                                SbvFreeNode(node, regs);
                        }
                        break;
                    }
                }
            }
        }
    }
    if (regs->head) {
        rs = TupAlloc(TK_REGSET);
        rs->u.h.opcode = OPREGSET;
        rs->u.set.value = (u32)regs;
        TupAppendDst(tl, rs);
    } else {
        // SbvFree(regs), inlined; rare path last
        SbvFreeList(regs);
        *(SBV**)regs = rgbvFreeList[regs->kind];
        rgbvFreeList[regs->kind] = regs;
    }
}
INL

// 10bf77b0 regs: tl on the stack. Undoes TupCanonicalizeTupList: the sub-stream's instructions define their
// temporaries again and the summary operands go.
void TupUncanonicalizeTupList(TUPLE* tl)
{
    TUPLE* t;
    TUPLE* l;
    SYM* s;
    SYM* e;
    SYM* q;

    for (t = tl->u.tl.list; t; t = t->u.h.next)
        for (l = t->u.instr.dst; l; l = l->u.h.next)
            if (TUP_IS_TREE_TMP(l)) {
                s = l->u.reg.sym;
                e = s->base;
                if (!s->base->equivNext)
                    s->def = t;
                else
                    for (q = e; q; q = q->equivNext)
                        if (q == s || (q->offset < s->offset + s->size && s->offset < q->offset + q->size))
                            q->def = t;
            }
    TupFreeList(tl->u.instr.dst);
    tl->u.instr.dst = 0;
    TupFreeList(tl->u.instr.src);
    tl->u.instr.src = 0;
}

// 10bf7860 regs: t in esi, frame in edi. Whether t touches the stack frame: a local, a scaled local, or an
// address component based on the frame register.
int TupHasStackSymRef(TUPLE* t, SYM* frame)
{
    TUPLE* l = t->u.instr.src;
    int pass = 0;

    for (;;) {
        if (!l) {
            if (pass++)
                return 0;
            l = t->u.instr.dst;
            if (!l)
                return 0;
        }
        if (l->u.h.opcode == OPLOCAL || l->u.h.opcode == OPLOCALSCALED
            || ((l->u.leaf.lflags & 0x20) && l->u.reg.reg->base == frame))
            return 1;
        l = l->u.h.next;
    }
}

// 10bf78b0 the EH region of t: from the nearest instruction or label after it that has one, else before it
REGION* TupGetRegion(TUPLE* t)
{
    TUPLE* p;

    for (p = t; p; p = TupFindNextLabelOrInstr(p))
        if (p->u.ins.region)
            return p->u.ins.region;
    for (p = t; p; p = TupFindPrevLabelOrInstr(p))
        if (p->u.ins.region)
            return p->u.ins.region;
    return 0;
}

// 10bf7910 regs: t in eax. Whether a branch goes to a label that has its tuple.
__declspec(noinline) int TupHasBranchLabel(TUPLE* t)
{
    TUPLE* target = t->u.instr.src;

    if (target->u.h.kind == TK_CODEADDR && target->u.sym.u.ssr->cls == 3
        && ((SSR_LABEL*)target->u.sym.u.ssr)->tuple)
        return 1;
    return 0;
}
