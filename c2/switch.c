// c2.dll switch.obj (F:\SP\vctools\compiler\utc\src\P2\switch.c): switch lowering. A switch's case list is tidied
// (SwTidyCases), then SwChooseMethod picks linear search, jump table or binary search and emits tuples for it.
// Functions in original address order; status in switch.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4305 4306 4702 4189 4101)

#define AT(p, off, type) (*(type*)((char*)(p) + (off)))

#define NEXT(t)  ((t)->u.h.next)
#define OPC(t)   ((t)->u.h.opcode)
#define KIND(t)  ((t)->u.h.kind)
#define IS_INSTR(t) (((t)->u.h.iflags & 1) != 0)

// the C2 14.00 branch opcodes a "branch-like" instruction may have (the test repeated in the original)
#define CCBRANCH_OPC(u) ((u) != 0x2c6 && ((u) <= 0x315 || (u) >= 0x477 || (u) == 0x381 || (u) == 0x399 || (u) == 0x408 || (u) == 0x409))

// first real instruction at or after t
static TUPLE* __fastcall FirstInstr(TUPLE* t)
{
    while (t != 0 && !IS_INSTR(t))
        t = NEXT(t);
    return t;
}

// the instruction t, if it is a plain branch instruction with no pending flag (only its opcode is checked)
static TUPLE* __fastcall BranchLike(TUPLE* t)
{
    if (t != 0 && KIND(t) == TK_BRANCH && AT(t, 0x30, int) == 0 && CCBRANCH_OPC(OPC(t)))
        return t;
    return 0;
}

// TupAlloc(OPICONST) with TupMakeIntConst 0x10bf1d00 inlined, as SwLinearSearch 0x10bee11e..0x10bee1df inlines it
// (the il kind-7 free list keeps the 8 dwords cleared, the value masked to the type width)
__forceinline static TUPLE* TupMakeIconInl(TY ty, __int64 value)
{
    TUPLE* t;
    int sh;
    if (TupSizeFreeList[7] != 0) {
        t = TupSizeFreeList[7];
        TupSizeFreeList[7] = t->u.h.next;
        AT(t, 0x00, int) = 0;
        AT(t, 0x04, int) = 0;
        AT(t, 0x08, int) = 0;
        AT(t, 0x0c, int) = 0;
        AT(t, 0x10, int) = 0;
        AT(t, 0x14, int) = 0;
        AT(t, 0x18, int) = 0;
        AT(t, 0x1c, int) = 0;
    } else {
        t = (TUPLE*)getmem(0, 0x20);
    }
    t->u.h.type = ty;
    t->u.h.kind = TK_ICONST;
    t->u.h.opcode = 0x275;
    sh = 8 - (ty & 0xfff);
    sh += sh;
    sh += sh;
    sh += sh;
    if ((ty & 0xf000) == 0x2000)
        value &= 0xffffffffffffffffull >> sh;
    else
        value = (__int64)((__int64)((unsigned __int64)value << sh) >> sh);
    t->u.icon.value = value;
    return t;
}

// 0x10bed250 SwGenSwitch: tidy the case list and lower the switch (cases esi, tuple edi, as LTCG passes them)
TUPLE* __fastcall SwGenSwitch(CASENODE* cases, TUPLE* sw)
{
    int savedNoDefault = NoDefault;
    long n;
    int nonzero = 0;
    TUPLE* r;

    NoDefault = SwNoDefault(cases);
    n = SwTidyCases(cases, 1);
    if (PogoFlag == 2) {
        TUPLE* br = NEXT(sw);
        PROBEINFO* probe = AT(br, 0x20, PROBEINFO*);
        AT(probe, 0x30, __int64) += cases->cum;
        if (cases->count != 0) {
            cases->count = 0;
            nonzero = 1;
        }
        r = SwChooseMethod(cases->next, (TUPLE*)cases->label, n, AT(sw, 0x2c, TUPLE*), sw,
                       probe, AT(probe, 0x30, __int64), **(__int64**)((char*)probe + 0x1c), nonzero);
    } else {
        r = SwChooseMethod(cases->next, (TUPLE*)cases->label, n, AT(sw, 0x2c, TUPLE*), sw,
                       0, 0, 0, nonzero);
    }
    NoDefault = savedNoDefault;
    return r;
}

// 0x10bed2e0 SwNoDefPossibleCollapseCount: could the default be dropped by merging it into a neighbouring case that
// jumps the same place? (cases eax, tuple ecx)
int __fastcall SwNoDefPossibleCollapseCount(CASENODE* c, TUPLE* sw)
{
    int pogo;
    TUPLE* t;
    TUPLE* b;
    int target;

    t = FirstInstr(NEXT((TUPLE*)c->label));
    pogo = PogoFlag;
    if (pogo == 1)
        t = NEXT(t);
    t = FirstInstr(NEXT(t));
    if (t != 0 && OPC(t) == 0x2c7)
        t = FirstInstr(NEXT(t));
    if (t == 0)
        return 0;
    b = BranchLike(t);
    if (b == 0)
        return 0;
    target = AT(AT(b, 0x28, TUPLE*), 0x18, int);
    for (; c != 0; c = c->next) {
        t = FirstInstr(NEXT((TUPLE*)c->label));
        if (t == 0)
            continue;
        if (pogo == 1)
            t = NEXT(t);
        if (t != 0) {
            while (OPC(t) == 0x2ef && NEXT(t) != 0)
                t = FirstInstr(NEXT(t));
            if (OPC(t) == 0x2c7)
                t = TupFindNextInstr(t);
            b = BranchLike(t);
            if (b != 0 && AT(AT(b, 0x28, TUPLE*), 0x18, int) == target)
                return 1;
        }
    }
    return 0;
}

// 0x10bed470 SwChooseMethod: choose linear search, jump table or binary search for these cases and emit it
TUPLE* __fastcall SwChooseMethod(CASENODE* cases, TUPLE* sw, long n, TUPLE* sel, TUPLE* where, PROBEINFO* probe,
                                 __int64 count, __int64 count2, int int64sw)
{
    long ncases = n;
    CASENODE* list = cases;
    unsigned long span, nranges;
    unsigned __int64 range;
    unsigned int nlabels;
    int method;
    TUPLE* a;
    TUPLE* b;

    if (n == 0)
        return TupMakeBranch(0x2c0, 0, sw, 0, 0, TupInsertListAfter, where);
    SwNumCases(list, n, &span, &range, &nranges, &nlabels);
    if (Wvm_flag == 0 && SzoWantInt64Switch(list, where) != 0)
        int64sw = SzoInt64Switch(list, where, sw, 0, 0, 0, 0);
    method = SwSelectType(list, range, nranges, n, nlabels, sel);
    if (NoDefault != 0 && SwNoDefPossibleCollapseCount(list, sw) != 0) {
        CASENODE* copy = SwCopyNodeList(list, sw);
        TUPLE* assumeA = NEXT(sw);
        TUPLE* assumeB;
        long n2;

        if (PogoFlag == 1)
            assumeA = NEXT(assumeA);
        assumeB = NEXT(assumeA);
        // unlink the two trailing marker tuples
        if (AT(assumeA, 0x10, TUPLE**) != 0)
            *AT(assumeA, 0x10, TUPLE**) = assumeB;
        if (NEXT(assumeA) != 0)
            AT(NEXT(assumeA), 0x10, void*) = AT(assumeA, 0x10, void*);
        AT(assumeA, 0x10, void*) = 0;
        NEXT(assumeA) = 0;
        if (AT(assumeB, 0x10, TUPLE**) != 0)
            *AT(assumeB, 0x10, TUPLE**) = NEXT(assumeB);
        if (NEXT(assumeB) != 0)
            AT(NEXT(assumeB), 0x10, void*) = AT(assumeB, 0x10, void*);
        AT(assumeB, 0x10, void*) = 0;
        NEXT(assumeB) = 0;
        n2 = SwTidyCases(copy, 1);
        if (n2 == 0) {
            TupFree(assumeA);
            TupFree(assumeB);
            if (PogoFlag == 2)
                where = PogoSwDeadSwitch(where);
            return TupMakeBranch(0x2c0, 0, (TUPLE*)copy->label, 0, 0, TupInsertListAfter, where);
        }
        NoDefault = 0;
        {
            unsigned long span2, nranges2;
            unsigned __int64 range2;
            unsigned int nlabels2;
            int method2;
            SwNumCases(copy->next, n2, &span2, &range2, &nranges2, &nlabels2);
            method2 = SwSelectType(copy->next, range2, nranges2, n2, nlabels2, sel);
            if (SwUseIgnore(method, method2, copy->next, range2, nranges2, n2, nlabels2, list,
                            range, nranges, n, nlabels) == 0) {
                // keep the original: relink the markers after sw
                TUPLE* p = sw;
                if (PogoFlag == 1)
                    p = NEXT(p);
                NEXT(assumeA) = NEXT(p);
                NEXT(p) = assumeA;
                AT(assumeA, 0x10, void*) = p;
                AT(NEXT(assumeA), 0x10, void*) = assumeA;
                NEXT(assumeB) = NEXT(assumeA);
                NEXT(assumeA) = assumeB;
                AT(assumeB, 0x10, void*) = assumeA;
                AT(NEXT(assumeB), 0x10, void*) = assumeB;
                NoDefault = 1;
            } else {
                if (PogoFlag == 2)
                    count += copy->cum;
                method = method2;
                TupFree(assumeA);
                TupFree(assumeB);
                list = copy->next;
                ncases = n2;
            }
        }
    }
    if (method == 0) {
        if (PogoFlag != 0 && PogoExpandSwitchMethod == 0)
            PogoExpandSwitchMethod = 1;
        return SwLinearSearch(list, sw, ncases, sel, where, count, count2);
    }
    if (method == 1) {
        CurFunc->flags |= 0x1000;
        if (PogoFlag != 0 && PogoExpandSwitchMethod == 0)
            PogoExpandSwitchMethod = 2;
        return SwJumpTable(list, sw, ncases, 0, 0, sel, where, int64sw, probe,
                           count, count2);
    }
    {   // binary search: split in two, recurse on each half
        long split = SwSplit(list, ncases, 0, 0) - 1;
        long left = split;
        CASENODE* mid = list;
        TUPLE* lab;

        if (split == ncases)
            left = split = ncases / 2;
        for (; split != 0; split--)
            mid = mid->next;
        lab = SwBinarySearch(mid, &a, sel, where);
        if (PogoFlag != 0 && PogoExpandSwitchMethod == 0)
            PogoExpandSwitchMethod = 3;
        if (PogoFlag == 2) {
            PogoSwAdjustBinarySplit(mid);
            b = SwChooseMethod(list, sw, left, sel, lab, probe, count - mid->cum, mid->pgo20, 0);
            TupInsertListAfter(b, a);
            return SwChooseMethod(mid->next, sw, ncases - 1 - left, sel, a, probe,
                                  mid->cum, mid->pgo30, 0);
        }
        b = SwChooseMethod(list, sw, left, sel, lab, 0, 0, 0, 0);
        TupInsertListAfter(b, a);
        return SwChooseMethod(mid->next, sw, ncases - 1 - left, sel, a, 0, 0, 0, 0);
    }
}

// 0x10bed900 SwCopyNodeList: duplicate a case list under a new head that points at sw
CASENODE* __fastcall SwCopyNodeList(CASENODE* list, TUPLE* sw)
{
    CASENODE* head = (CASENODE*)getmem(7, 0x48);
    CASENODE* tail = head;
    CASENODE* src = list;

    head->label = sw;
    head->next = src;
    memset(&head->prev, 0, 0x14);
    for (; src != 0; src = src->next) {
        CASENODE* n = (CASENODE*)getmem(7, 0x48);
        tail->next = n;
        n->prev = tail;
        tail = n;
        memcpy(n, src, 0x48);
    }
    tail->next = 0;
    return head;
}

// 0x10bed980 SwUseIgnore: after the default has been dropped (NoDefault), is the new method cheaper than the old one?
// Jump table indexed by [new method][old method] of the 3 methods (0 linear, 1 jump table, 2 binary search).
int __fastcall SwUseIgnore(int method, int method2, CASENODE* cases2, unsigned __int64 range2, unsigned long span2,
                           long nr2, unsigned int nl2, CASENODE* cases, unsigned __int64 range, unsigned long span,
                           long nr, unsigned int nl)
{
    switch (method + method2 * 4) {
    case 0:                                                 // linear -> linear
    case 10:                                                // binary -> binary
        return span2 < span;
    case 1:                                                 // jump table -> linear
        if (Speed != 0)
            return span < span2;
        return SwMdLinearSearchSize(cases2, nr2) < SwMdJumpTableSize((long)range, 0, nl);
    case 2:                                                 // binary -> anything
    case 6:
        return 1;
    case 4:                                                 // linear -> jump table
        if (Speed != 0)
            return span >= 4;
        return SwMdJumpTableSize((long)range2, 0, nl2) < SwMdLinearSearchSize(cases, nr);
    case 5:                                                 // jump table -> jump table
        if (Speed != 0)
            return 0;
        return SwMdJumpTableSize((long)range2, 0, nl2) < SwMdJumpTableSize((long)range, 0, nl);
    case 8:                                                 // linear / jump table -> binary
    case 9:
        return 0;
    default: __assume(0);                                   // the jump table has no bounds check
    }
}

// 0x10beda70 SwSelectType: 0 linear search, 1 jump table, 2 binary search for this case count and span
__declspec(noinline) int __fastcall SwSelectType(CASENODE* cases, unsigned __int64 range, unsigned long span, long nranges,
                            unsigned int nlabels, TUPLE* sel)
{
    if (span < (unsigned)Switch_Parameters[(Speed == 0) * 4])
        return 0;
    if ((sel->u.h.type & 0xfff) > 4)
        return 2;
    if (Speed != 0) {
        if (range < 0xff || range <= (unsigned __int64)(span * 4))
            return 1;
    } else if (range == (unsigned)range) {
        if (SwMdLinearSearchSize(cases, nranges) > SwMdJumpTableSize((long)range, 0, nlabels))
            return 1;
    }
    return 2;
}

// 0x10bedb20 SwTidyCases: merge adjacent cases that go to the same place (or whose target is unreachable) and return
// the new number of ranges - 1; copy != 0 when working on SwCopyNodeList's copy
long __fastcall SwTidyCases(CASENODE* head, int copy)
{
    CASENODE* c = head;
    TUPLE* first;
    TUPLE* b = 0;
    long defLabel = 0;
    int idx = -1;

    first = NEXT(head->label);
    for (;;) {
        if (first == 0)
            goto keepDefault;
        if ((first->u.h.iflags & 1) == 0) {
            first = NEXT(first);
            continue;
        }
        if (OPC(first) != 0x2c7)
            break;
        first = NEXT(first);
    }
    if (KIND(first) != TK_BRANCH || AT(first, 0x30, int) != 0 || !CCBRANCH_OPC(OPC(first)))
        goto keepDefault;
    defLabel = AT(AT(first, 0x28, TUPLE*), 0x18, int);
keepDefault:
    for (;;) {
        CASENODE* n = c->next;
        TUPLE* t;

        idx++;
        if (n == 0) {
            if (copy == 0 && n != 0)
                n->prev = c;
            return idx - 1;
        }
        t = NEXT(n->label);
        while (t != 0 && !IS_INSTR(t))
            t = NEXT(t);
        if (t != 0 && KIND(t) == TK_EHINSTR && OPC(t) == 0x2f1 && AT(AT(t, 0x20, int), 4, int) == 5)
            t = NEXT(t);
        b = t;
        if (Globopt_flag != 0 && FWvmSafe == 0 && t != 0 && OPC(t) == 0x2ef) {
            TUPLE* a;
            for (a = AT(t, 0x30, TUPLE*); a != 0; a = NEXT(a)) {
                TUPLE* k = AT(a, 0x28, TUPLE*);
                if (OPC(a) == 0x2f0 && KIND(k) == TK_ICONST
                    && AT(k, 0x18, int) == 0 && AT(k, 0x1c, int) == 0) {
                    if (PogoFlag == 2) {
                        if ((n->pgo20 | n->count) != 0)
                            PogoPrint("ERR:\tCase %d-%d is UNREACHED, yet has non-zero count %I64d!\n",
                                      (int)n->lo, (int)n->hi, n->count);
                        if (n->next != 0)
                            n->next->prev = n->prev;
                    }
                    c->next = n->next;
                    n = c;
                    idx--;
                    goto L_cont;
                }
            }
        }
        /* does this range just jump to the default's destination? then merge it into the default */
        if (n->label != head->label
            && (KIND(b) != TK_BRANCH || AT(b, 0x30, int) != 0 || !CCBRANCH_OPC(OPC(b))
                || (AT(AT(b, 0x28, TUPLE*), 0x18, int) != AT(head->label, 0x24, int)
                    && (defLabel == 0 || AT(AT(b, 0x28, TUPLE*), 0x18, int) != defLabel)))) {
            // not mergeable with the default: try merging with the previous range
            if (copy != 0) {
                if (n->next != 0 && c->label == n->label && c->hi + 1 == n->next->lo) {
                    CASENODE* nn = n->next;
                    if (PogoFlag == 2) {
                        n->cum += nn->cum;
                        n->pgo30 = nn->pgo30;
                        if (nn->next != 0)
                            nn->next->prev = nn->prev;
                    }
                    n->hi = nn->hi;
                    n->next = nn->next;
                    n = c;
                    idx--;
                    goto L_cont;
                }
            }
            if (n != 0)
                n->prev = c;
            c = n;
            goto L_cont;
        }
        if (PogoFlag == 2) {
            CASENODE* p;
            for (p = c; p != 0; p = p->prev)
                p->cum += n->count;
            if (n->next != 0)
                n->next->prev = n->prev;
        }
        c->next = n->next;
        n = c;
        idx--;
L_cont:
        c = n;
        if (c == 0)
            return idx;
    }
}

// 0x10bedf20 SwNumCases: count the values (nranges), distinct targets (nlabels) and the span of the first n cases
void __fastcall SwNumCases(CASENODE* cases, long n, unsigned long* nvalues, unsigned __int64* span,
                           unsigned long* nranges, unsigned int* nlabels)
{
    CASENODE* c;
    CASENODE* last = 0;
    long values = 0;
    volatile long ranges = 0;
    long labels = 0;
    long left = n;
    long oneL = 1;
    unsigned char one = 1;
    unsigned char zero = 0;
    for (c = cases; c != 0; c = c->next)
        AT(c->label, 0x1c, unsigned char) = zero;
    *nlabels = labels;
    *nranges = ranges;
    *nvalues = values;
    *span = (unsigned __int64)(cases->lo);
    if (n != 0) {
        c = cases;
        do {
            last = c;
            values += (last->hi - last->lo) + oneL;
            left -= oneL;
            ranges += oneL;
            if (last->hi != last->lo && NoDefault == 0)
                ranges += oneL;
            if (AT(last->label, 0x1c, unsigned char) == zero) {
                (*nlabels)++;
                AT(last->label, 0x1c, unsigned char) = one;
            }
            c = last->next;
        } while (left != 0);
        *nvalues = values;
        *nranges = ranges;
    }
    *span = (unsigned __int64)(last->hi - *span);
    c = cases;
    do {
        AT(c->label, 0x1c, unsigned char) = zero;
        c = c->next;
    } while (c != 0);
}

// 0x10bee000 SwLinearSearch: compare against each case in turn (or a single OPSWITCH for a byte-swap compare)
// PogoSetSwitchBranchInfo, which /LTCG inlines in the linear search
__forceinline static void SwSetBranchInfo(TUPLE* br)
{
    PROBEINFO* p = (PROBEINFO*)getmem(0, 0x50);
    unsigned char cc;
    AT(p, 4, int) = 0x13;
    *(void**)p = PogoCurCallSite;
    AT(br, 0x20, PROBEINFO*) = p;
    AT(p, 0x10, int) = 4;
    cc = AT(br, 10, unsigned char) & 0xf;
    AT(p, 0x16, unsigned short) |= 3;
    AT(p, 0x15, unsigned char) = cc;
}

TUPLE* __fastcall SwLinearSearch(CASENODE* cases, TUPLE* sw, long n, TUPLE* sel, TUPLE* where, __int64 count,
                                 __int64 count2)
{
    CASENODE* c = cases;
    long i;
    __int64 used;                       // PGO: counts already consumed
    TUPLE* cmp;
    unsigned char cc;
    __int64 v;

    if (Wvm_flag == 0) {
        if (SwMdDoCmpAsSub(cases, n, sel->u.h.type) != 0) {
            TUPLE* s = TupMakeSwitch(OPSWITCH, sel->u.h.type, sel, sw, 0, TupInsertListAfter, where);
            AT(s, 0x3c, unsigned) = (((NoDefault * 2) ^ AT(s, 0x3c, unsigned)) & 2 ^ AT(s, 0x3c, unsigned)) | 1;
            SwMakeCaseList(s, cases, n);
            if (PogoFlag == 2) {
                PROBEINFO* p = PogoAnnotateValueOpFromPool(s, 0, count, 1);
                AT(p, 0x20, int) = 1;
                **(__int64**)((char*)p + 0x1c) = count2;
            }
            return s;
        }
        if (PogoFlag != 1)
            SmdByteSwitch(cases, where, n);
    }
    used = 0;
    for (i = n - 1; i >= 0; i--, c = c->next) {
        if (NoDefault != 0 && i == 0)
            break;
        if (c->lo == c->hi) {
            cmp = TupMakeTmpCompare(OPCMP, (TY)sel->u.h.type, sel, TupMakeIconInl((TY)sel->u.h.type, c->lo),
                                    TupInsertListAfter, where);
            where = TupMakeBranch(0x2bf, 1, c->label, cmp->u.instr.dst, cmp, TupInsertListAfter, cmp);
            if (PogoFlag != 0) {
                if (PogoFlag == 1) {
                    SwSetBranchInfo(where);
                } else {
                    PogoAnnotateValueBranch(where, c->count, c->pgo30 + c->pgo20 - used);
                    used += c->count;
                }
            }
        } else {
            if (NoDefault == 0) {                               // below the range: to the default
                v = c->lo;
                if (v == 0 || (i == n - 1 && v != 1))
                    cc = 3;
                else {
                    v--;
                    cc = 5;
                }
                cmp = TupMakeTmpCompare(OPCMP, (TY)sel->u.h.type, sel, TupMakeIntConst((TY)sel->u.h.type, v),
                                        TupInsertListAfter, where);
                where = TupMakeBranch(0x2bf, cc, sw, cmp->u.instr.dst, cmp, TupInsertListAfter, cmp);
                if (PogoFlag != 0) {
                    if (PogoFlag == 1) {
                        SwSetBranchInfo(where);
                    } else {
                        __int64 below = c->pgo20 - used;
                        PogoAnnotateValueBranch(where, below, c->pgo30 + c->count);
                        used += below;
                    }
                }
            }
            v = c->hi;
            if (v == -1 && (sel->u.h.type & 0xf000) == 0x1000) {   // up to -1 of a signed type: test against zero
                v = 0;
                cc = 3;
            } else {
                cc = 5;
            }
            cmp = TupMakeTmpCompare(OPCMP, (TY)sel->u.h.type, sel, TupMakeIconInl((TY)sel->u.h.type, v),
                                    TupInsertListAfter, where);
            where = TupMakeBranch(0x2bf, cc, c->label, cmp->u.instr.dst, cmp, TupInsertListAfter, cmp);
            if (PogoFlag != 0) {
                if (PogoFlag == 1) {
                    SwSetBranchInfo(where);
                } else {
                    PogoAnnotateValueBranch(where, c->count, c->pgo30);
                    used += c->count;
                }
            }
        }
    }
    return TupMakeBranch(0x2c0, 0, NoDefault != 0 ? c->label : sw, 0, 0, TupInsertListAfter, where);
}

// 0x10bee590 SwBinarySearch: emit the compare-and-branch pair that splits the range at `mid` (the low half is entered
// through a fresh label returned in *lab)
TUPLE* __fastcall SwBinarySearch(CASENODE* mid, TUPLE** lab, TUPLE* sel, TUPLE* where)
{
    SSR** savedTab = Symtab;
    SSR_LABEL* l;
    TUPLE* lt;
    TUPLE* k;
    TUPLE* cmp;
    TUPLE* br;

    Symtab = AT(CurFunc, 0x14, SSR**);
    l = newlabel();
    Symtab = savedTab;
    lt = TupAlloc(0x1b);
    OPC(lt) = 0x2f2;
    lt->u.ins.x24.label = l;
    AT(l, 0x33, TUPLE*) = lt;
    lt->u.ins.line = 0;
    *lab = lt;
    k = TupMakeIntConst(sel->u.h.type, mid->hi);
    cmp = TupMakeTmpCompare(OPCMP, sel->u.h.type, sel, k, TupInsertListAfter, where);
    br = TupMakeBranch(0x2bf, 4, *lab, cmp->u.instr.dst, cmp, TupInsertListAfter, cmp);
    if (PogoFlag != 0) {
        if (PogoFlag == 1)
            PogoSetSwitchBranchInfo(br);
        else
            PogoAnnotateValueBranch(br, mid->pgo30, mid->pgo20 + mid->count);
    }
    k = TupMakeIntConst(sel->u.h.type, mid->lo);
    cmp = TupMakeTmpCompare(OPCMP, sel->u.h.type, sel, k, TupInsertListAfter, br);
    br = TupMakeBranch(0x2bf, (mid->hi != mid->lo) ? 6 : 1, mid->label, cmp->u.instr.dst, cmp, TupInsertListAfter, cmp);
    if (PogoFlag != 0) {
        if (PogoFlag == 1)
            PogoSetSwitchBranchInfo(br);
        else
            PogoAnnotateValueBranch(br, mid->count, mid->pgo20);
    }
    return br;
}

// 0x10bee750 SwJumpTable: bias the selector to zero, range-check it, then emit an OPSWITCH over the cases
TUPLE* __fastcall SwJumpTable(CASENODE* cases, TUPLE* sw, long n, unsigned long span, unsigned long nranges,
                              TUPLE* sel, TUPLE* where, int int64sw, PROBEINFO* probe, __int64 count, __int64 count2)
{
    CASENODE* last = cases;
    __int64 base = cases->lo;
    __int64 size;
    long i;
    TUPLE* s;

    for (i = n - 1; i != 0; i--)
        last = last->next;
    size = last->hi - base;
    if (base != 0) {                                        // subtract the lowest case
        TUPLE* k = TupMakeIntConst(sel->u.h.type, base);
        CASENODE* c;
        where = TupMakeTmpBinary(OPSUB, sel->u.h.type, sel, k, TupInsertListAfter, where);
        where = TupMakeUnary(OPASSIGN, sel->u.h.type, sel, where->u.instr.dst, TupInsertListAfter, where);
        for (i = n, c = cases; i != 0; c = c->next) {
            i--;
            c->lo -= base;
            c->hi -= base;
        }
    }
    if (int64sw == 0 && NoDefault == 0 && Wvm_flag == 0) {  // range check against the default
        TY uty = (TY)((sel->u.h.type & 0xfff) | 0x2000);
        TUPLE* k = TupMakeIntConst(uty, size);
        TUPLE* cmp = TupMakeTmpCompare(OPCMP, uty, TupChangeLeafType(TupCopy(sel), uty), k, TupInsertListAfter, where);
        where = TupMakeBranch(0x2bf, 4, sw, cmp->u.instr.dst, cmp, TupInsertListAfter, cmp);
        if (PogoFlag != 0) {
            if (PogoFlag == 1)
                PogoSetSwitchBranchInfo(where);
            else {
                CASENODE* p = cases;
                __int64 inside;
                __int64 rest;
                __int64 sub;
                for (i = n - 1; i != 0; i--)
                    p = p->next;
                inside = cases->cum - p->cum;
                rest = inside - count + count2;
                PogoAnnotateValueBranch(where, count - inside, rest);
                sub = p->cum;
                for (p = cases; p != 0; p = p->next)
                    p->cum -= sub;
                count2 = rest;
                count = inside;
            }
        }
    }
    s = TupMakeSwitch(OPSWITCH, sel->u.h.type, sel, sw, 0, TupInsertListAfter, where);
    AT(s, 0x3c, unsigned) ^= ((NoDefault * 2) ^ AT(s, 0x3c, unsigned)) & 2;
    SwMakeCaseList(s, cases, n);
    if (PogoFlag == 2) {
        PROBEINFO* p = PogoAnnotateValueOpFromPool(s, 0, count, 1);
        AT(p, 0x20, int) = 2;
        **(__int64**)((char*)p + 0x1c) = count2;
        AT(p, 4, int) = 0x14;
        PogoSwAnnotateJumpTable(sel, probe, p, (long)base, (long)(size + base));
    }
    AT(s, 0x38, int) = 0;
    return s;
}

// 0x10beea00 SwJumpTableSplit: choose where to split the cases for the best jump-table runs (speed switches); returns
// the number of cases in the first part + 1
long __fastcall SwJumpTableSplit(CASENODE* cases, long unused, long n, unsigned __int64 unused2)
{
    struct { __int64 lo, hi; int cnt; } run[0x6e];
    int nruns = 0;
    int minRun = Switch_Parameters[(Speed == 0) * 4 + 0];
    int minTable = Switch_Parameters[(Speed == 0) * 4 + 1];
    CASENODE* c = cases;
    long left = n;
    int i, merged, j, best, bestAt, extra;
    long total;

    // group the cases into dense runs: a run continues while the gap stays under minRun per case
    for (;;) {
        run[nruns].lo = c->lo;
        run[nruns].hi = c->hi;
        run[nruns].cnt = 1;
        for (;;) {
            if (--left == 0) {
                run[nruns].hi = c->hi;
                break;
            }
            c = c->next;
            if (c->lo - run[nruns].hi > 0 && (c->lo - run[nruns].hi > (__int64)minRun || (c->lo - run[nruns].hi) < 0)
                && left != 1) {
                if ((__int64)2 * c->lo - run[nruns].lo <= c->next->hi)
                    break;
            }
            if ((__int64)run[nruns].cnt * minRun < c->lo - run[nruns].lo + 1)
                break;
            run[nruns].cnt++;
            run[nruns].hi = c->hi;
        }
        nruns++;
        if (nruns == 0x6d || left == 0)
            break;
    }
    if (nruns == 1)
        return n + 1;
    // merge runs that are close together
    for (i = 0; i < nruns; i++) {
        merged = 0;
        extra = 0;
        for (j = i + 1; j < nruns; j++) {
            if (run[j].lo - run[i].hi >= 0 && run[j].lo - run[i].hi >= 0xff)
                break;
            extra += run[j].cnt;
            merged++;
        }
        if (run[i].cnt + extra >= 10 && merged != 0) {
            run[i].hi = run[i + merged].hi;
            run[i].cnt += extra;
            for (j = i + merged + 1; j < nruns; j++)
                run[j - merged] = run[j];
            nruns -= merged;
        }
    }
    if (nruns < 2)
        return n + 1;
    best = 0xffffffff;
    bestAt = 0;
    for (i = 0; i < nruns; i++) {
        if (run[i].cnt > best) {
            best = run[i].cnt;
            bestAt = i;
        }
    }
    if (run[bestAt].cnt < minRun)
        return n + 1;
    if (run[0].cnt >= minRun)
        return run[0].cnt + 1;
    total = 0;
    i = 0;
    for (; i < nruns; i++) {
        if (n / 2 < total + run[i].cnt)
            break;
        total += run[i].cnt;
    }
    if (total != 0)
        return (long)total + 1;
    return run[i].cnt + 1;
}

// 0x10beed10 SwSplit: choose where to split the cases for a binary search; returns the size of the first part + 1
long __fastcall SwSplit(CASENODE* cases, long n, long unused, unsigned __int64 unused2)
{
    CASENODE* c = cases;
    __int64 lo = c->lo;
    __int64 prev = lo;
    long run = 1;
    long left = n - 1;

    if (Speed != 0)
        return SwJumpTableSplit(cases, unused, n, unused2);
    if (left != 0) {
        do {
            c = c->next;
            if (c->lo - prev > 3 && left != 1) {
                if (2 * c->lo - prev <= c->next->hi)
                    break;
            }
            if ((__int64)run * 3 < (c->lo - lo) + 1)
                break;
            run++;
            left--;
            prev = c->lo;
        } while (left != 0);
        if (run > 8)
            return run + 1;
    }
    return n + 1;
}

// 0x10beee10 SwMakeCaseList: append the first n cases to the switch, last case first (so the list ends up in order)
__declspec(noinline) void __fastcall SwMakeCaseList(TUPLE* sw, CASENODE* cases, long n)
{
    CASENODE* last;
    CASENODE* c;
    CASENODE* volatile vcases = cases;

    if (cases == 0 || n == 0)
        return;
    c = cases;
    do {
        last = c;
        n--;
        if (last->next == 0)
            break;
        c = last->next;
    } while (n > 0);
    for (;;) {
        TUPLE* e = TupMakeCaseListNext(sw, (int)last->hi, (int)last->lo, (TUPLE*)last->label,
                                       AT(sw, 0x34, TUPLE*));
        if (PogoFlag == 2) {
            __int64 c0 = last->count;
            __int64 c1 = last->pgo20;
            __int64 c2 = last->pgo30;
            __int64* p = AT(e, 0x1c, __int64*);
            if (p == 0) {
                p = (__int64*)getmem(0, 0x20);
                AT(e, 0x1c, __int64*) = p;
            }
            p[0] = c0;
            p[1] = c1;
            p[2] = c2;
        }
        if (last == vcases)
            break;
        last = last->prev;
    }
}

// 0x10beeee0 SwNoDefault: is the default's block just an OPASSUME that the selector cannot be anything else (0 == 0)?
int __fastcall SwNoDefault(CASENODE* head)
{
    TUPLE* t;
    TUPLE* a;

    if (Globopt_flag == 0 || FWvmSafe != 0)
        return 0;
    t = NEXT(head->label);
    if (PogoFlag == 1)
        t = NEXT(t);
    if (t != 0 && OPC(t) == 0x2ef) {
        a = AT(t, 0x30, TUPLE*);
        while (a != 0) {
            if (OPC(a) == 0x2f0) {
                TUPLE* k = AT(a, 0x28, TUPLE*);
                if (KIND(k) == TK_ICONST && AT(k, 0x18, __int64) == 0)
                    return 1;
            }
            a = NEXT(a);
        }
    }
    return 0;
}
