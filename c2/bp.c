// c2.dll bp.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\bp.obj): static branch prediction (Ball & Larus
// heuristics combined by Dempster-Shafer) and the profile-guided probabilities of the PGO build. Every two-way
// branch gets a probability per outgoing arc (ARC+0x28, 1e8 = certain); propagate_freq / BpProcessLoop turn them into
// block frequencies. FIRST DRAFT: written from Ghidra's output and the disassembly; byte matching not attempted.
// Status per function in bp.md. Functions in original address order.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267 4305 4018 4101 4189 4700 4701 4703 4146 4020 4028 4029 4098 4113 4054 4055 4056 4306 4996 4715 4313 4100)
#include <string.h>

#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

// ---- field overlays (-> il.h) ----
// ARC (flow-graph edge, il.h ARC): +0x18 count (i64), +0x28 branch probability in 1e-8 units (i64), +0x30 the part of
// the frequency that returns to the loop header being processed (i64)  [C bp.obj propagate_freq / BpBlockProbabilities]
#define ARC_PROB(a)      (*(i64*)((char*)(a) + 0x28))   // -> il.h ARC (f28/f2c)
#define ARC_BACKFREQ(a)  (*(i64*)((char*)(a) + 0x30))   // -> il.h ARC (f30/f34)
#define ARC_SRC(a)       ((BLOCK*)(a)->e.src)
#define ARC_DST(a)       ((BLOCK*)(a)->e.dst)
// BLOCK: +0x24 (spIn) is bp's "already visited / outside this loop" mark in BpMarkReachedFrom / propagate_freq [C];
// +0x190 (count) is the block frequency in propagate_freq and, under static prediction, the OR of the masks of the
// heuristics that applied (BpBlockProbabilities) [C]                                          -> il.h BLOCK
#define BP_MARK(b)       ((b)->spIn)
#define BP_FREQ(b)       ((b)->count)
#define BP_HEURMASK(b)   ((b)->count)
// TCASE+0x1c: pointer to the 8-byte pogo probability record of a switch case (BpAnnotateSwitchTuple)  -> il.h TCASE
#define CASE_PROB(c)     (*(i64**)((char*)(c) + 0x1c))
// TSWITCH default label; TLABEL's containing block
#define SW_DEFAULT(t)    ((t)->u.sw.deflt)
#define SW_CASES(t)      ((t)->u.sw.cases)
// TINSTR.i.x20.pogo (TK_BRANCH / TK_SWITCH under PGO): 0x50-byte record. Branch: +0x20 not-taken, +0x28 taken counts;
// switch: +0x30 default.                                                                      -> il.h TINSTR
#define PGO_REC(t)       ((t)->u.ins.x20.pogo)
#define PGO_I64(r, o)    (*(i64*)((char*)(r) + (o)))

// ---- globals (-> opt.h, "bp.obj") ----
FBV** postDom;                              // 0x10d171ec per block number: the blocks that post-dominate it
char  rare_pname[0x101e];                   // 0x10d171f0 lower-cased callee name
static const char* RARE_NAMES[8] = {        // 0x10d08f68
    "print", "fputs", "fail", "error", "exit", "exception", "longjmp", "fatal" };
#define BpHalf  0.5                         // 0x10d01ae0 the prior of the combination
#define BpScale 100000000.0                 // 0x10d01b38

// ---- prototypes of this module (-> opt.h) ----

// the heuristic table, 0x10cd9680: hit rates (Ball & Larus) and the order the combination folds them in
static const BPHEUR BpHeuristics[10] = {
    { 0.88, BpLoopBranchHeuristic, 0, 0x001, "LBH" },
    { 0.86, BpRareCallHeuristic,   0, 0x200, "RCH" },
    { 0.75, BpLoopHeaderHeuristic, 0, 0x080, "LHH" },
    { 0.75, BpPointerHeuristic,    0, 0x002, "PH"  },
    { 0.64, BpCallHeuristic,       0, 0x004, "CH"  },
    { 0.71, BpOpcodeHeuristic,     0, 0x008, "OH"  },
    { 0.80, BpLoopExitHeuristic,   0, 0x010, "LEH" },
    { 0.69, BpReturnHeuristic,     0, 0x020, "RH"  },
    { 0.62, BpGuardHeuristic,      0, 0x100, "GH"  },
    { 0.55, BpStoreHeuristic,      0, 0x040, "SH"  },
};

// ---- helpers ----
#define TCC(t)        ((t)->u.h.type & 0xf)                 // condition code of a branch / cc-setter (low nibble of +0x0a)
#define KBIT(t)       (1u << (t)->u.h.kind)
#define OPC(t)        ((t)->u.h.opcode)
#define LASTINSTR(b)  ((b)->end->u.ins.prev)                // last tuple of the block (b->end is the next block's TK_BLOCK)
#define IS_REGSYM(t)  ((KBIT(t) & 6) != 0)                  // TK_REG / TK_SYM leaf: +0x18 is a SYM
#define IS_CONSTK(t)  ((KBIT(t) & 0x380) != 0)              // TK_ICONST / TK_8 / TK_FCONST
// a conditional branch: kind BRANCH with a cc-setter list, or one of the machine/WVM conditional opcodes
#define BP_IS_CONDBR(t) ((t)->u.h.kind == TK_BRANCH && ((t)->u.br.ccsetters != 0 || OPC(t) == 0x2c6 || \
        (OPC(t) > 0x315 && OPC(t) < 0x477 && OPC(t) != 0x381 && OPC(t) != 0x399 && OPC(t) != 0x408 && OPC(t) != 0x409)))
// the sym a leaf names, then its single definition
#define LEAFSYM(t)    ((t)->u.sym.u.sym)

static __forceinline int FbvHas(FBV* v, unsigned n) { return (v->bits[n >> 6] & BIT_masks[n & 63]) != 0; }
// does `a` post-dominate... bit s of postDom[b]: s is in b's post-dominator set
#define PDOM_HAS(b, s) FbvHas(postDom[(b)->number], (s)->number)

// the definition of a leaf's symbol: SYM.def when it is a plain REG/SYM, else a search backwards from t
static TUPLE* BpDefOf(TUPLE* t, TUPLE* leaf)
{
    TUPLE* d = 0;
    if (IS_REGSYM(leaf))
        d = leaf->u.sym.u.sym->def;
    if (!d)
        d = TupFindProperDefSymBBLimited(t, leaf->u.sym.u.sym, 0, 0x7fffffff);
    return d;
}

// 0x10c727a0
int __fastcall BpIsExitBlock(LOOP* l, BLOCK* b)
{
    LOOPEXIT* e;
    for (e = l->exits; e; e = e->next)
        if (e->block == b)
            return 1;
    return 0;
}

// 0x10c727c0
NOINL
int __fastcall BpLoopBranchHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    LOOP* l = b->loop;
    if (l) {
        LOOPEXIT* e;
        if (s1 == l->head)
            return 1;
        if (s1->loop != l) {
            for (e = l->exits; e; e = e->next)
                if (e->block == s1)
                    return 0;
        }
        if (s2->loop == l)
            return -1;
        if (BpIsExitBlock(l, s2))
            return 1;
    }
    return -1;
}
INL

// 0x10c72820: when the block's conditional branch gets its condition from a compare, runs `helper` on
// the compare def (passed in ecx to the indirect call), not on the branch tuple.
// (Kept in C: a naked version byte-matches, but the helper is a stack argument in c2 and a register
//  argument in our fastcall build, so the indirect call would read the wrong slot.)
int __fastcall BpCmpHeuristicTemplate(BLOCK* b, int (__fastcall* helper)(TUPLE*))
{
    TUPLE* last = LASTINSTR(b);
    if (BP_IS_CONDBR(last) && !(last->u.h.iflags & 8)) {
        TUPLE* cond = (TUPLE*)last->u.instr.src->u.h.next;       // second source operand
        TUPLE* def = LEAFSYM(cond)->def;
        int dop = OPC(def);
        if (dop == 0x2f || dop == 0x33 || dop == 0x30)
            return helper(def);
    }
    return -1;
}

// 0x10c728a0: pointer-comparison heuristic: a pointer compared with a pointer or a constant says "not equal"
int __fastcall BpPointerHeuristicHelper(TUPLE* t)
{
    TUPLE* use;
    TUPLE* tmp;
    TUPLE* a;
    TUPLE* b;
    u16 psz;
    u8 cc;
    {
        TUPLE* sym = t->u.instr.dst->u.sym.u.sym;
        use = TupFindUseSym(t, sym, &tmp);
    }
    if (!use)
        return -1;
    cc = (u8)TCC(use);
    if (cc != 1 && cc != 2)
        return -1;
    a = t->u.instr.src;
    b = (TUPLE*)a->u.h.next;
    psz = (u16)(TyPtrType & 0xfff);
    if (psz == (a->u.h.type & 0xfff)) {
        if (psz == (b->u.h.type & 0xfff))
            goto cmp;
        if (IS_CONSTK(b))
            goto cmp;
    }
    if (psz == (b->u.h.type & 0xfff) && IS_CONSTK(a))
        goto cmp;
    return -1;
cmp:
    use = TupFindUseSym(t, t->u.instr.dst->u.sym.u.sym, &tmp);
    if (!use)
        cc = 0;
    else
        cc = (u8)TCC(use);
    return cc != 1;
}

// 0x10c72980
unsigned char __fastcall BpGetCondCode(TUPLE* t)
{
    TUPLE* tmp;
    TUPLE* use = TupFindUseSym(t, t->u.instr.dst->u.sym.u.sym, &tmp);
    u8 cc;
    if (!use)
        return 0;
    cc = (u8)use->u.h.type;
    cc &= 0xf;
    return cc;
}

// 0x10c729a0
int __fastcall BpPointerHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    int r = BpCmpHeuristicTemplate(b, BpPointerHeuristicHelper);
    TUPLE* last = LASTINSTR(b);
    if (r != -1) {
        TUPLE* def = LEAFSYM(last->u.instr.src->u.h.next)->def;
        TUPLE* tmp;
        TUPLE* use = TupFindUseSym(def, def->u.instr.dst->u.sym.u.sym, &tmp);
        u8 cc, inv;
        if (!use)
            cc = 0;
        else
            cc = (u8)TCC(use);
        inv = TupCCInverse[TCC(last)];
        if (cc == inv)
            return r != 1;
    }
    return r;
}

// 0x10c72a10: does the value computed by t compare unequal to 0? 1 yes, 0 no, -1 unknown
int __fastcall BpIsNot0Result(TUPLE* t)
{
    for (;;) {
        if (!t)
            return 0;
        if (t->u.h.kind == TK_CALL)
            return 1;
        if (OPC(t) > 0 && OPC(t) < 0x273)
            return -1;
        switch (OPC(t)) {
        case OPASSIGN:
            t = BpDefOf(t, t->u.instr.src);
            continue;
        case OPADD:
            return 1;
        case OPOR:
            break;
        default:
            return 0;
        }
        if (BpIsNot0Result(BpDefOf(t, t->u.instr.src)))
            return 1;
        t = BpDefOf(t, (TUPLE*)t->u.instr.src->u.h.next);
    }
}

// 0x10c72af0: opcode heuristic: a compare of an integer against 0 (BLTZ/BLEZ fail, BGTZ/BGEZ succeed) or of a float
int __fastcall BpOpcodeHeuristicHelper(TUPLE* t)
{
    TUPLE* a;
    TUPLE* b;
    TUPLE* var;
    TUPLE* cst;
    TUPLE* def;
    TUPLE* tmp;
    int isCall, not0;
    u32 lo, hi;
    if ((t->u.h.type & 0xf000) == 0x5000) {                         // float compare
        u8 cc;
        TUPLE* use = TupFindUseSym(t, t->u.instr.dst->u.sym.u.sym, &tmp);
        if (!use)
            cc = 0;
        else
            cc = (u8)TCC(use);
        switch (cc) {
        case 1:  return 0;
        case 2:  return 1;
        default: return -1;
        }
    }
    a = t->u.instr.src;
    b = (TUPLE*)a->u.h.next;
    if ((TyPtrType & 0xfff) == (a->u.h.type & 0xfff) || (TyPtrType & 0xfff) == (b->u.h.type & 0xfff))
        return -1;
    if (((1u << (a->u.h.type >> 12)) & 0x1e) && IS_CONSTK(b)) {
        var = a; cst = b;
    } else if (((1u << (b->u.h.type >> 12)) & 0x1e) && IS_CONSTK(a)) {
        var = b; cst = a;
    } else {
        switch (BpGetCondCode(t)) {
        case 1:  return 0;
        case 2:  return 1;
        default: return -1;
        }
    }
    def = BpDefOf(t, var);
    isCall = def != 0 && def->u.h.kind == TK_CALL;
    not0 = BpIsNot0Result(def);
    lo = hi = 0;
    if (IS_CONSTK(cst)) {
        lo = cst->u.icon.value & 0xffffffff;
        hi = (u32)(cst->u.icon.value >> 32);
    }
    switch (BpGetCondCode(t)) {
    case 1:                                                         // == c
        if ((lo | hi) != 0 || not0)
            return 0;
        return 1;
    case 2:                                                         // != c
        if ((lo | hi) != 0 || not0)
            return 1;
        return 0;
    default:
        break;
    }
    if (lo | hi)
        return -1;
    switch (BpGetCondCode(t)) {
    case 3: case 5:                                                 // < <=
        return isCall ? 0 : -1;
    case 4: case 6:                                                 // > >=
        return isCall ? 1 : -1;
    }
    return -1;
}

// 0x10c72d00
int __fastcall BpOpcodeHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    int r = BpCmpHeuristicTemplate(b, BpOpcodeHeuristicHelper);
    TUPLE* last = LASTINSTR(b);
    if (r != -1) {
        TUPLE* def = LEAFSYM(last->u.instr.src->u.h.next)->def;
        TUPLE* tmp;
        TUPLE* use = TupFindUseSym(def, def->u.instr.dst->u.sym.u.sym, &tmp);
        u8 cc, inv;
        if (!use)
            cc = 0;
        else
            cc = (u8)TCC(use);
        inv = TupCCInverse[TCC(last)];
        if (cc == inv)
            return r != 1;
    }
    return r;
}

// 0x10c72d70
int __fastcall BpLoopExitHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    LOOP* l = b->loop;
    LOOPEXIT* e;
    if (l) {
        for (e = l->exits; e; e = e->next)
            if (e->block == b)
                return s1->loop == l;
    }
    return -1;
}

// 0x10c72db0
int __fastcall BpLoopHeaderHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    int bnum = b->number;
    int s1n = s1->number;
    FBV* pd = postDom[bnum];
    int h1 = 0, h2 = 0;
    if (!FbvHas(pd, s1n)) {
        if ((s1->n.flags & 0x8000000) || (s1->n.next && (s1->n.next->flags & 0x8000000)))
            h1 = 1;
    }
    if (!FbvHas(pd, s2->number)) {
        if ((s2->n.flags & 0x8000000) || (s2->n.next && (s2->n.next->flags & 0x8000000)))
            h2 = 1;
    }
    if (h1 == h2)
        return -1;
    return h1 != 0;
}

// 0x10c72e70: guard heuristic: the original computes its answer and then returns "no prediction" regardless
int __fastcall BpGuardHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    TUPLE* last = LASTINSTR(b);
    if (BP_IS_CONDBR(last) && !(last->u.h.iflags & 8)) {
        int dop = OPC(LEAFSYM(last->u.instr.src->u.h.next)->def);
        if (dop == 0x2f || dop == 0x33 || dop == 0x30) {
            (void)postDom[b->number]->bits;
        }
    }
    return -1;
}

// 0x10c72f00: return heuristic: the successor that leads to a return/exit is unlikely
int __fastcall BpReturnHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    int i, r1, r2;
    GREDGE* e;
    TUPLE* l1;
    TUPLE* l2;
    i = 0;
    do {
        e = s1->n.succs;
        i++;
        if (!e || e->next_succ)
            break;
        s1 = (BLOCK*)e->dst;
    } while (i < 5);
    l1 = LASTINSTR(s1);
    i = 0;
    do {
        e = s2->n.succs;
        i++;
        if (!e || e->next_succ)
            break;
        s2 = (BLOCK*)e->dst;
    } while (i < 5);
    l2 = LASTINSTR(s2);
    r2 = l2->u.h.kind == TK_RETURN || l2->u.h.kind == TK_EXIT;
    r1 = l1->u.h.kind == TK_RETURN || l1->u.h.kind == TK_EXIT;
    if (r2 == r1)
        return -1;
    {
        u8 pdom;
        if (r2) {
            pdom = (u8)PDOM_HAS(s1, s2);
            return pdom ? -1 : 1;
        }
        pdom = (u8)PDOM_HAS(s2, s1);
        return pdom ? -1 : 0;
    }
}

// 0x10c73030: call heuristic: the successor that contains a call (and does not post-dominate) is unlikely
int __fastcall BpCallHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    TUPLE* t;
    int c1, c2;
    for (t = s2->first->u.h.next; t != s2->end; t = t->u.h.next)
        if (t->u.h.kind == TK_CALL)
            break;
    c2 = 0;
    if (t->u.h.kind == TK_CALL && !PDOM_HAS(b, s2))
        c2 = 1;
    for (t = s1->first->u.h.next; t != s1->end; t = t->u.h.next)
        if (t->u.h.kind == TK_CALL)
            break;
    c1 = 0;
    if (t->u.h.kind == TK_CALL && !PDOM_HAS(b, s1))
        c1 = 1;
    if (c2) {
        if (!c1)
            return 1;
    } else if (c1)
        return 0;
    return -1;
}

// 0x10c73120: is the call to a function that is unlikely to return normally (noreturn, print/fail/exit names)
int __fastcall BpIsRareCall(TUPLE* call)
{
    TUPLE* target = call->u.instr.src;
    SSR* s;
    char* name;
    unsigned i;
    if (target->u.h.kind == TK_CODEADDR) {
        s = target->u.sym.u.ssr;
        if (s->flags & 0x80)
            return 1;
        name = namestring2(s, 0);
        _strlwr_s(namestring2(s, 0), strlen(name) + 1);
        strcpy_s(rare_pname, sizeof(rare_pname), namestring2(s, 0));
        for (i = 0; i < 8; i++)
            if (strstr(rare_pname, RARE_NAMES[i]))
                return 1;
    }
    return 0;
}

// 0x10c731c0
int __fastcall BpRareCallHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    TUPLE* t;
    int r1, r2;
    for (t = s2->first->u.h.next; t != s2->end; t = t->u.h.next) {
        if (t->u.h.kind == TK_CALL && BpIsRareCall(t)) {
            if (t->u.h.kind == TK_CALL && !PDOM_HAS(b, s2))
                r1 = 1;
            else
                r1 = 0;
            goto second;
        }
    }
    r1 = 0;
second:
    for (t = s1->first->u.h.next; t != s1->end; t = t->u.h.next) {
        if (t->u.h.kind == TK_CALL && BpIsRareCall(t)) {
            if (t->u.h.kind == TK_CALL && !PDOM_HAS(b, s1))
                r2 = 1;
            else
                r2 = 0;
            goto done;
        }
    }
    r2 = 0;
done:
    if (r1) {
        if (!r2)
            return 1;
    } else if (r2)
        return 0;
    return -1;
}

// 0x10c732e0: store heuristic: the successor holding a store of a register to memory (and not post-dominating) is unlikely
int __fastcall BpStoreHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2)
{
    TUPLE* t;
    int st2 = 0, st1 = 0;
    for (t = s2->first->u.h.next; t != s2->end; t = t->u.h.next) {
        int op = OPC(t);
        if ((op == 1 || op == 0x125 || op == 0x268 || op == 0x189 || op == 0x269) &&
            t->u.instr.src->u.h.kind == TK_REG &&
            (t->u.instr.dst->u.h.kind == TK_SYM || t->u.instr.dst->u.h.kind == TK_INDIR)) {
            st1 = 1;
            break;
        }
    }
    for (t = s1->first->u.h.next; t != s1->end; t = t->u.h.next) {
        int op = OPC(t);
        if ((op == 1 || op == 0x125 || op == 0x268 || op == 0x189 || op == 0x269) &&
            t->u.instr.src->u.h.kind == TK_REG &&
            (t->u.instr.dst->u.h.kind == TK_SYM || t->u.instr.dst->u.h.kind == TK_INDIR)) {
            st2 = 1;
            break;
        }
    }
    if (st2 != st1) {
        if (st2 && !PDOM_HAS(b, s1))
            return 0;
        if (st1 && !PDOM_HAS(b, s2))
            return 1;
    }
    return -1;
}

// 0x10c73460: post-dominator sets of every block, as iterated bit-vector intersection
void __fastcall PogoFindPostDominators(FUNC* f)
{
    BLOCK* b;
    FBV* tmp;
    int changed;
    GREDGE* e;
    unsigned nwords, i;
    postDom = (FBV**)getmem(7, FgBlockCount * 4);
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        FBV* v = (FBV*)rgbvFreeList[2];
        if (v) {
            rgbvFreeList[2] = *(SBV**)v;
            *(void**)v = 0;
        } else
            v = (FBV*)getmem(2, 8);
        v->nbits = FgBlockCount;
        v->bits = (unsigned __int64*)getmem(2, (((unsigned)FgBlockCount + 63) >> 6) * 8);
        v->kind = 2;
        postDom[b->number] = v;
        if (b->n.succs == 0) {
            v->bits[(unsigned)b->number >> 6] |= BIT_masks[b->number & 63];
        } else
            FbvSetAll(v, 0);
    }
    tmp = (FBV*)rgbvFreeList[2];
    if (tmp) {
        rgbvFreeList[2] = *(SBV**)tmp;
        *(void**)tmp = 0;
    } else
        tmp = (FBV*)getmem(2, 8);
    tmp->nbits = FgBlockCount;
    tmp->bits = (unsigned __int64*)getmem(2, (((unsigned)FgBlockCount + 63) >> 6) * 8);
    tmp->kind = 2;
    do {
        b = (BLOCK*)f->fg->g.last;
        changed = 0;
        if (!b)
            break;
        for (; b; b = (BLOCK*)b->n.prev) {
            if (b->n.succs) {
                FBV* mine;
                FbvSetAll(tmp, 0);
                for (e = b->n.succs; e; e = e->next_succ) {
                    FBV* d = postDom[((BLOCK*)e->dst)->number];
                    nwords = (d->nbits + 63) >> 6;
                    for (i = 0; i < nwords; i++)
                        tmp->bits[i] &= d->bits[i];
                }
                tmp->bits[(unsigned)b->number >> 6] |= BIT_masks[b->number & 63];
                mine = postDom[b->number];
                nwords = (tmp->nbits + 63) >> 6;
                if (tmp->nbits == mine->nbits) {
                    for (i = 0; i < nwords; i++)
                        if (tmp->bits[i] != mine->bits[i])
                            goto differs;
                    continue;
                }
differs:
                for (i = 0; i < nwords; i++)
                    mine->bits[i] = tmp->bits[i];
                changed = 1;
            }
        }
    } while (changed);
    *(void**)tmp = rgbvFreeList[tmp->kind];
    rgbvFreeList[tmp->kind] = (SBV*)tmp;
}

// 0x10c736f0: block frequency from the probabilities of its incoming forward arcs, relative to loop header `head`
void __fastcall propagate_freq(BLOCK* b, BLOCK* head)
{
    u32 mark = BP_MARK(b);
    GREDGE* e;
    if (mark & 1)
        return;
    if (b == head) {
        BP_FREQ(b) = 100000000;
    } else {
        i64 back = 0;
        for (e = b->n.preds; e; e = e->next_pred) {
            BLOCK* src = (BLOCK*)e->src;
            if (!(BP_MARK(src) & 1) && src->number < ((BLOCK*)e->dst)->number)
                return;                                             // a predecessor is not done yet
        }
        BP_FREQ(b) = 0;
        for (e = b->n.preds; e; e = e->next_pred) {
            if (((BLOCK*)e->src)->number < ((BLOCK*)e->dst)->number)
                BP_FREQ(b) += ((ARC*)e)->count;
            else
                back += ARC_BACKFREQ(e);
        }
        if (back > 99999999)
            back = 99999999;
        BP_FREQ(b) = BP_FREQ(b) * 100000000 / (100000000 - back);
    }
    BP_MARK(b) = mark | 1;
    for (e = b->n.succs; e; e = e->next_succ) {
        ((ARC*)e)->count = BP_FREQ(b) * ARC_PROB(e) / 100000000;
        if (e->dst == (GRNODE*)head)
            ARC_BACKFREQ(e) = BP_FREQ(b) * ARC_PROB(e) / 100000000;
    }
    for (e = b->n.succs; e; e = e->next_succ)
        if (((BLOCK*)e->src)->number < ((BLOCK*)e->dst)->number)
            propagate_freq((BLOCK*)e->dst, head);
}

// 0x10c738b0: mark (bit 0 of BP_MARK) the blocks that cannot reach x
void __fastcall BpMarkReachedFrom(FUNC* f, BLOCK* x)
{
    BLOCK* b;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        if (FbvHas(b->reach, x->number))
            BP_MARK(b) &= ~1u;
        else
            BP_MARK(b) |= 1;
    }
}

// 0x10c73910
void __fastcall BpProcessLoop(FUNC* f, LOOP* l)
{
    for (; l; l = l->next) {
        if (l->child)
            BpProcessLoop(f, l->child);
        BpMarkReachedFrom(f, l->head);
        propagate_freq(l->head, l->head);
    }
}

// 0x10c73950: copy the arc probabilities of a conditional branch into its pogo record
void __fastcall BpAnnotateBranchTuple(TUPLE* t, BLOCK* b)
{
    GREDGE* e;
    void* rec;
    BLOCK* next = (BLOCK*)b->n.next;
    if (!PGO_REC(t))
        PGO_REC(t) = getmem(0, 0x50);
    rec = PGO_REC(t);
    for (e = b->n.succs; e; e = e->next_succ) {
        if (e->dst == (GRNODE*)next)
            PGO_I64(rec, 0x28) = ARC_PROB(e);
        else
            PGO_I64(rec, 0x20) = ARC_PROB(e);
    }
}

// 0x10c739a0: same for a switch: the default's probability, and one per case
void __fastcall BpAnnotateSwitchTuple(TUPLE* t, BLOCK* b)
{
    GREDGE* e;
    TUPLE* c;
    if (SW_DEFAULT(t)) {
        for (e = b->n.succs; e; e = e->next_succ) {
            if ((BLOCK*)e->dst == SW_DEFAULT(t)->u.ins.x20.bb) {
                if (!PGO_REC(t))
                    PGO_REC(t) = getmem(0, 0x50);
                PGO_I64(PGO_REC(t), 0x30) = ARC_PROB(e);
            }
        }
    }
    for (c = SW_CASES(t); c; c = c->u.h.next) {
        for (e = b->n.succs; e; e = e->next_succ) {
            if ((BLOCK*)e->dst == c->u.cs.label->u.ins.x20.bb) {
                if (!CASE_PROB(c))
                    CASE_PROB(c) = (i64*)getmem(0, 0x20);
                *CASE_PROB(c) = ARC_PROB(e);
            }
        }
    }
}

// 0x10c73a40: probabilities of a block's outgoing arcs
void __fastcall BpBlockProbabilities(BLOCK* b)
{
    int noPogo = PogoFlag == 0;
    int nsucc = 0, nback = 0;
    TUPLE* last = LASTINSTR(b);
    GREDGE* e;
    if (!b->n.succs)
        return;
    for (e = b->n.succs; e; e = e->next_succ) {
        if (((BLOCK*)e->dst)->number <= ((BLOCK*)e->src)->number)
            nback++;
        nsucc++;
    }
    if (nsucc < 2) {
        if (nsucc == 1) {
            ARC_PROB(b->n.succs) = 100000000;
        }
        return;
    }
    if (nback == 0) {
        if (nsucc < 3) {
            // two forward successors: combine the heuristics
            BLOCK* s1 = (BLOCK*)b->n.next;
            BLOCK* s2 = 0;
            GREDGE* arcA = 0;
            GREDGE* arcB = b->n.succs;
            u64 mask = 0;
            double p = BpHalf;
            if (!BP_IS_CONDBR(last))
                s1 = (BLOCK*)b->n.succs->dst;
            for (e = b->n.succs; e; e = e->next_succ) {
                if ((BLOCK*)e->dst == s1)
                    arcA = e;
                else {
                    arcB = e;
                    s2 = (BLOCK*)e->dst;
                }
            }
            if (s2) {
                unsigned i;
                int v;
                for (i = 0; i < 10; i++) {
                    int r = BpHeuristics[i].fn(b, s2, s1);
                    if (r != -1) {
                        double q = (r == 1) ? BpHeuristics[i].prob : 1.0 - BpHeuristics[i].prob;
                        p = (p * q) / (p * q + (1.0 - p) * (1.0 - q));
                        mask |= BpHeuristics[i].mask;
                    }
                }
                v = (int)(p * BpScale);
                ARC_PROB(arcB) = v;
                ARC_PROB(arcA) = (i64)100000000 - ARC_PROB(arcB);
                if (!noPogo)
                    return;
                BP_HEURMASK(b) = mask;
                goto annotate;
            }
            // both arcs go to the same block: split evenly (no annotation)
            for (e = b->n.succs; e; e = e->next_succ)
                ARC_PROB(e) = 100000000 / nsucc;
            return;
        }
    } else if (nback < nsucc) {
        // some back edges: loop-branch split 88 : 12
        for (e = b->n.succs; e; e = e->next_succ) {
            int v;
            if (((BLOCK*)e->src)->number < ((BLOCK*)e->dst)->number)
                v = 12000000 / (nsucc - nback);
            else
                v = 88000000 / nback;
            ARC_PROB(e) = v;
        }
        if (!noPogo)
            return;
        BP_HEURMASK(b) = 0x80;
        goto annotate;
    }
    for (e = b->n.succs; e; e = e->next_succ)
        ARC_PROB(e) = 100000000 / nsucc;
annotate:
    if (noPogo) {
        if (BP_IS_CONDBR(last)) {
            BpAnnotateBranchTuple(last, b);
            return;
        }
        if (last->u.h.kind == TK_SWITCH)
            BpAnnotateSwitchTuple(last, b);
    }
}

// 0x10c73d60: arc probability = arc count / sum of the block's arc counts (PGO)
void __fastcall BpComputeFlowgraphPogoProbabilities(FUNC* f)
{
    BLOCK* b;
    GREDGE* e;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        i64 total = 0;
        int n = 0;
        for (e = b->n.succs; e; e = e->next_succ) {
            n++;
            total += ((ARC*)e)->count;
        }
        for (e = b->n.succs; e; e = e->next_succ) {
            if (total)
                ARC_PROB(e) = ((ARC*)e)->count * 100000000 / total;
            else
                ARC_PROB(e) = 100000000 / n;
        }
    }
}

// 0x10c73df0
void __fastcall BpComputeFlowgraphProbabilities(FUNC* f)
{
    BLOCK* b;
    FgFindDominatorsGraph(f->fg);
    PogoFindPostDominators(f);
    if (PogoFlag == 2)
        return (void)BpComputeFlowgraphPogoProbabilities(f);
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next)
        BpBlockProbabilities(b);
}
