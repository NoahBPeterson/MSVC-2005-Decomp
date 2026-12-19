// c2.dll pogoinline.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\pogoinline.obj): profile-guided inlining.
// Walks the call graph bottom-up with the PGD call counts (PogoInlineDecisions / DecisionsFunc), scores each call site
// (ProcessCallSite, Benefit, BusyTest), picks the inlines that fit the size budget, and for partial inlining finds the
// "remainder" blocks of a function (FindPartialInlinee, MarkPtInlBlocks, FindRmdrEntries, PruneRmdr, ThwartedPath),
// splits the data set between inlinee and remainder (SplitDataSet, SplitCountsBlock), marks the parameters that can be
// substituted directly (MarkDirectSubstParams, TryDirectSubstParams) and decodes the stored partial-inlinee shapes
// (DecodeAllEntries, DecodeInlineeShape).
// First draft (see pogoinline.md): written from the Ghidra decompilation and the disassembly; every function is
// present and follows the original's structure. Register arguments Ghidra lost were recovered from the disassembly
// where it mattered; a few argument roles are guesses (marked "guess"). Not tuned for the byte match.
#include "c2.h"
#include <math.h>
#include <string.h>

// the continuation of an SbvNextEx walk, as LTCG inlined it
__forceinline static unsigned SbvNextExInl(SBVITER32* it)
{
    unsigned bits;
    int add;
    unsigned long i;
    unsigned r;
    if (it->lo == 0 && it->hi == 0) {
        if (!it->node)
            return -1;
        it->node = it->node->next;
        if (!it->node)
            return -1;
        it->lo = (unsigned)it->node->bits;
        it->hi = (unsigned)(it->node->bits >> 32);
    }
    if (it->lo) {
        add = 0;
        bits = it->lo;
    } else {
        add = 32;
        bits = it->hi;
    }
    if (!_BitScanForward(&i, bits))
        return -1;
    r = it->node->base + i + add;
    it->lo &= (unsigned)BIT_clear_masks[r & 63];
    it->hi &= (unsigned)(BIT_clear_masks[r & 63] >> 32);
    return r;
}
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146 4003 4019 4129)
#define ICE_FILE C2_SRCDIR L"pogoinline.c"

// Stop LTCG inlining callees into a function: our probe has far fewer call sites than c2.dll.
#define NOINL __pragma(inline_depth(0))
#define INL   __pragma(inline_depth())

// raw field access for fields il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define AT64(p, o)  (*(i64*)((char*)(p) + (o)))

#define BLK_PGN(b)  ((PGN*)AT32(b, 0x24))

#pragma pack(push, 4)

#pragma pack(pop)

// accessors for CGNODE fields il.h does not name (CGNODE is packed) [il.h]
#define CG_PG(cg)       ((PGINFO*)AT32(cg, 0x5c))
#define PG_FLAGS(pg)    AT16(pg, 0x74)      // bit0 returns UDT-ish, bit1 from FUNC flags, bit2 EH
#define CG_FLAGS(cg)    AT32(cg, 0xb3)
#define CG_ENTRY(cg)    ((SSR_FUNC*)AT32(cg, 4))
#define CG_CALLEES(cg)  ((CGEDGE*)AT32(cg, 0x0c))
#define CG_KEYPATH(cg)  AT32(cg, 0x86)      // data set key of this node's own copy
#define CG_STATICINL(cg) ((int)AT32(cg, 0x92))
#define CG_STATICADD(cg) ((int)AT32(cg, 0x9a))
#define CGF_PARTIAL     0x400u              // CG_FLAGS: partially inlined function
#define CGF_PGO         0x4000u             // CG_FLAGS: has profile data
#define CGF_DEAD        0x20000u            // CG_FLAGS: removed
#define SSR_CG(s)       ((CGNODE*)AT32(s, 0x88))    // SSR_FUNC.cg
#define SSR_FL(s)       AT32(s, 0xb0)               // & 0x60: 0x20 always inline, 0x40 never
#define SSR_FL37(s)     AT32(s, 0x37)               // & 0x4000: has profile data, & 0x1f: type kind
#define SSR_KIND(s)     AT8(s, 0x30)                // 4 = function

// tuple fields (il.h TUPLE) read by raw offset
#define T_KIND(t)   AT8(t, 8)
#define T_OPC(t)    AT32(t, 4)
#define T_FL9(t)    AT8(t, 9)               // bit0: real instruction
#define T_NEXT(t)   ((TUPLE*)AT32(t, 0))
#define T_PREV(t)   ((TUPLE*)AT32(t, 0x10))
#define T_PINFO(t)  ((PROBEINFO*)AT32(t, 0x20))
#define T_SRCS(t)   AT32(t, 0x28)           // operand list
#define T_DSTS(t)   AT32(t, 0x2c)
#define T_ENTRYPARAMS(e) AT32(e, 0x24)      // TK_ENTRY (kind 0x18): parameter leaf list
// a TK_BRANCH that is not a plain jump (pogofg.c IS_CBRANCH)
#define IS_CBRANCH(t) (AT32(t, 0x30) != 0 || T_OPC(t) == 0x2c6 \
    || (T_OPC(t) > 0x315 && T_OPC(t) < 0x477 && T_OPC(t) != 0x381 && T_OPC(t) != 0x399 \
        && T_OPC(t) != 0x408 && T_OPC(t) != 0x409))

// ---- small helpers the original had inline -------------------------------------------------------------------------
static __forceinline int FbvTestInl(FBV* v, unsigned n) { return (v->bits[n >> 6] & BIT_masks[n & 63]) != 0; }
static __forceinline void FbvSetInl(FBV* v, unsigned n) { v->bits[n >> 6] |= BIT_masks[n & 63]; }
static __forceinline void FbvFreeInl(FBV* v) { *(SBV**)v = rgbvFreeList[v->kind]; rgbvFreeList[v->kind] = (SBV*)v; }

// a data set / call-site-number lookup LTCG inlined everywhere: callee SSR of call site `num` of node cg, or 0
static __forceinline SSR_FUNC* PogoSiteCallee(CGNODE* cg, CGSITE* s)
{
    PGINFO* pg = CG_PG(cg);
    unsigned n = s->num - 1;
    if ((int)n < 0 || n >= pg->nCalls)
        return 0;
    return (SSR_FUNC*)pg->callees[n];
}
// "this site is live": not pruned, or the callee is a forced inline that PogoAlwaysInline does not refuse
#define SITE_LIVE(callee, s) ((s)->key != (unsigned)-1 || ((SSR_FL(callee) & 0x60) == 0x20 && PogoAlwaysInline(callee) == 0))

// the edge of cg's callee list that leads to node `to`, or 0
static __forceinline CGEDGE* PogoFindEdge(CGNODE* cg, CGNODE* to)
{
    CGEDGE* e;
    for (e = CG_CALLEES(cg); e != 0; e = e->next)
        if (e->node == to)
            break;
    return e;
}
static __forceinline CGSITE* PogoFindSite(CGEDGE* e, unsigned num)
{
    CGSITE* s;
    for (s = e->sites; s != 0; s = s->next)
        if (s->num == num)
            break;
    return s;
}
static __forceinline BLOCKLIST* PogoNewBlockListNode(void)
{
    BLOCKLIST* n = PogoBlockListFree;
    if (n == 0)
        return (BLOCKLIST*)getmem(0x13, 12);
    PogoBlockListFree = *(BLOCKLIST**)n;
    n->block = 0; n->next = 0; n->f08 = 0;
    return n;
}
static __forceinline void PogoFreeBlockListNode(BLOCKLIST* n) { *(BLOCKLIST**)n = PogoBlockListFree; PogoBlockListFree = n; }
// block whose number is `num`, searched forward from `hint`, else from the flow graph's head (RmdrPathTooShort)
static BLOCK* PogoBlockByNumber(FGRAPH* fg, BLOCK* hint, int num)
{
    BLOCK* b;
    if (num < hint->number) {
        for (b = (BLOCK*)fg->g.first; b != 0 && b->number != num; b = (BLOCK*)b->n.next)
            ;
        return b;
    }
    b = hint;
    do {
        if (b->number == num)
            return b;
    } while (b->number < num && (b = (BLOCK*)b->n.next) != 0);
    for (b = (BLOCK*)Function->fg->g.first; b != 0 && b->number != num; b = (BLOCK*)b->n.next)
        ;
    return b;
}
// caller-parameter number of a leaf symbol, as GetSymParamNumber / InlGetSymParamNumber inlined into MarkSubstParamsBlock
static __forceinline unsigned PogoParamNumInl(TUPLE* entry, unsigned key, unsigned sym)
{
    unsigned n;
    unsigned char* p;
    if (key == 0) {
        n = 1;
        for (p = (unsigned char*)T_ENTRYPARAMS(entry); p != 0; p = (unsigned char*)AT32(p, 0)) {
            if (sym == AT32(AT32(p, 0x18), 8))
                return n - 1;
            n++;
        }
        return (unsigned)-2;
    }
    if (sym == key)
        return 0;
    n = 1;
    for (p = (unsigned char*)T_ENTRYPARAMS(entry); p != 0; p = (unsigned char*)AT32(p, 0)) {
        if (sym == AT32(AT32(p, 0x18), 8))
            return n;
        n++;
    }
    return (unsigned)-1;
}

// 10ca7fc0 regs: cg eax. Sets the inline budget of a profiled function and starts the recursive walk.
void __fastcall PogoInlineDecisions(CGNODE* cg)
{
    PGINFO* pg;
    unsigned n;
    int budget;
    if ((CG_FLAGS(cg) & CGF_DEAD) == 0 && (CG_FLAGS(cg) & CGF_PGO) != 0) {
        pg = CG_PG(cg);
        n = pg->staticInst;
        budget = (int)((double)n * 11.0);
        if (budget < 100)
            budget = 100;
        if (n < 9000 && budget > 9000)
            budget = 9000;
        else if (n >= 9000 && budget > 25000)
            budget = 25000;
        if (pg->main == 0)
            pg->main = PogoPrepAllocateDataSet(cg, (unsigned long)-1);
        pg->main->id = CG_KEYPATH(cg);
        PogoPrepComputeStaticLiveInstDS(cg, pg->main);
        CG_STATICADD(cg) = pg->main->liveStatic;
        PogoInlineDecisionsFunc(cg, cg, pg->main, pg->main, budget, 0, 0);
    }
}

// 10ca8090: for node b (data set ds, running totals in root) decides which call sites are inlined, best benefit first,
// within `budget` instructions; recurses into the inlined callees. Returns the budget left.
int __fastcall PogoInlineDecisionsFunc(CGNODE* a, CGNODE* b, PGDS* root, PGDS* ds, int budget, int flags, SBV* seen)
{
    SBV* inl;                   // local_28: caller parameters substituted along the path
    BENEFITNODE* list = 0;      // local_24: call sites by benefit
    BENEFITNODE* cur;
    int nLinear = 0;            // local_2c: forced-inline sites
    CGEDGE* e;
    CGSITE* s;
    CGNODE* c;
    unsigned num;
    int n;
    if (!((CG_FLAGS(b) & CGF_PGO) != 0 && (CG_FLAGS(b) & CGF_DEAD) == 0))
        return budget;
    NoCodeGenPass = 0;
    inl = SbvCreateInl(8);
    for (e = CG_CALLEES(b); e != 0; e = e->next) {
        c = e->node;
        if ((CG_FLAGS(c) & CGF_PGO) != 0 && (CG_FLAGS(c) & CGF_DEAD) == 0
            && ((AT32(CG_ENTRY(a), 0x20) & 0x1000) == 0 || (PG_FLAGS(CG_PG(c)) & 4) == 0)) {
            n = 0;
            for (s = e->sites; s != 0; s = s->next) {
                SSR_FUNC* callee = PogoSiteCallee(b, s);
                if (SITE_LIVE(CG_ENTRY(c), s) && callee != 0 && (SSR_FUNC*)CG_ENTRY(c) == callee)
                    n++;
            }
            if (n != 0) {
                for (s = e->sites; s != 0; s = s->next) {
                    SSR_FUNC* callee = PogoSiteCallee(b, s);
                    if (SITE_LIVE(CG_ENTRY(c), s) && callee != 0) {
                        if ((AT8(a, 0x70) & 0x10) != 0 && (CG_FLAGS(c) & CGF_PARTIAL) != 0)
                            PogoInlineUndoPartialInlinee(CG_ENTRY(c));
                        if (CG_ENTRY(c) == callee)
                            PogoInlineProcessCallSite(callee, ds, root, root, b, s, &list, flags, &nLinear);
                    }
                }
            }
        }
    }
    NoCodeGenPass = 1;
    if (nLinear != 0) {
        ds->linear = (u16*)getmem(0x13, nLinear * 2 + 2);
        nLinear = 0;
    }
    while (list != 0) {
        PGDS* cd;               // data set of the callee for this call path
        PGINFO* bpg = CG_PG(b);
        unsigned idx;
        CGNODE* cc;
        int fnd;
        int lim;
        unsigned char fl;
        long cnt;
        cur = list;
        list = cur->next;
        num = cur->site->num;
        idx = num - 1;
        if ((int)idx < 0 || idx >= bpg->nCalls)
            continue;
        {
            SSR_FUNC* callee = (SSR_FUNC*)bpg->callees[idx];
            unsigned key;
            if (callee == 0)
                continue;
            cc = SSR_CG(callee);
            lim = CG_STATICINL(cc);
            key = cur->site->key + ds->id;
            if ((SSR_FL(callee) & 0x60) == 0x20) {
                // forced inline: use the pseudo data set
                key = 0;
                fnd = 0;
                cd = &PogoInlineTmpDS;
                if (idx < CG_PG((CGNODE*)ds->cg)->nCalls)
                    PogoInlineTmpDS.count = ds->callCounts[idx];
                else
                    PogoInlineTmpDS.count = 0;
                PogoInlineTmpDS.liveDyn = (i64)CG_PG(cc)->staticInst * PogoInlineTmpDS.count;
            } else {
                for (cd = CG_PG(cc)->first; cd != 0; cd = cd->next)
                    if (cd->id == key)
                        break;
                if (cd == 0) {
                    cd = PogoPrepAllocateDataSet(cc, key);
                    cd->flags |= 2;
                    cd->probes = (unsigned*)getmem(0x13, ((unsigned)CG_PG(cc)->nVProbes + (unsigned)CG_PG(cc)->nProbes) * 8);
                    if ((CG_FLAGS(cc) & CGF_PARTIAL) != 0)
                        cd->partial = SbvCreateInl(0x13);
                }
                fnd = key;
            }
            if ((cur->benefit == 0) ||
                (cur->benefit >= 0 && (unsigned)budget < (unsigned)(cd->maxStatic - lim))) {
                if ((CG_FLAGS(cc) & CGF_PARTIAL) != 0 && cd->count != 0) {
                    PogoInlineUndoPartialInlinee(callee);
                }
                if (cd->rmdrCalls != 0)
                    SbvFreeList((SBV*)cd->rmdrCalls);
                PogoPrepCombineDataSetsOnPath(cc, CG_KEYPATH(cc), key);
                continue;
            }
            // inlined: collect the caller parameters substituted into the callee
            SbvFreeList(inl);
            if (CG_PG(a)->dataAddrParams != 0 && CG_PG(a)->dataAddrParams[idx] != 0)
                SbvCopy(CG_PG(a)->dataAddrParams[idx], inl);
            if (seen != 0 && CG_PG(a)->paramMap != 0) {
                SBVITER32 it;
                unsigned bit;
                for (bit = SbvNextEx(seen, (SBVITER*)&it); bit != (unsigned)-1; bit = SbvNextExInl(&it)) {
                    SBV*** pm = CG_PG(a)->paramMap;
                    if (pm[bit] != 0 && pm[bit][idx] != 0)
                        SbvOr((SBV*)pm[bit][idx], inl);
                }
            }
            if ((SSR_FL(callee) & 0x60) == 0x20) {
                // forced inline: record the site in the linear-flow list, layout it with the pseudo data set
                ds->linear[nLinear++] = (u16)num;
                cnt = (idx < CG_PG((CGNODE*)ds->cg)->nCalls) ? ds->callCounts[idx] : 0;
                PogoLayoutInline((SSR_FUNC*)CG_ENTRY(a), callee, cd, cnt);
            } else {
                if (cd->rmdrCalls != 0) {
                    if (cd->rmdrParams == 0 || !SbvAnyCommon((SBV*)cd->rmdrParams, inl)) {
                        PogoInlineCombineRmdrDS(cc, cd);
                        cd->rmdrCalls = 0;
                        *(PGDS**)cd = PogoDataSetsFreeList;     // (sic: the original recycles it on the data set list)
                        PogoDataSetsFreeList = cd;
                    } else {
                        PogoPrepAddDataSet(cc, cd, (PGDS*)cd->rmdrCalls);
                        *(PGDS**)cd->rmdrCalls = PogoDataSetsFreeList;
                        PogoDataSetsFreeList = (PGDS*)cd->rmdrCalls;
                        cd->rmdrCalls = 0;
                        cd->maxStatic = CG_PG(cc)->staticInst;
                    }
                }
                cd->flags |= 1;
                cnt = (idx < CG_PG((CGNODE*)ds->cg)->nCalls) ? ds->callCounts[idx] : 0;
                PogoLayoutInline((SSR_FUNC*)CG_ENTRY(a), callee, cd, cnt);
            }
            PogoPrepUpdatePercentile(a, cc, cd);
            root->liveDyn += cd->liveDyn;
            {
                PGINFO* cpg = CG_PG(b);
                unsigned f = flags;
                int hasA = cpg->inl28 != 0 && FbvTestInl(cpg->inl28, idx);
                int hasB = cpg->inl24 != 0 && FbvTestInl(cpg->inl24, idx);
                int hasC = cpg->inl20 != 0 && FbvTestInl(cpg->inl20, idx);
                if ((PG_FLAGS(cpg) & 2) != 0)
                    f |= 0x10;
                if (hasC)
                    f |= 2;
                if (hasB)
                    f |= 4;
                if (hasA)
                    f |= 8;
                budget = PogoInlineDecisionsFunc(a, cc, root, cd, budget, f, inl);
                n = cd->maxStatic - lim;
                if (n < 0)
                    n = 0;
                budget = budget - n;
                if (budget < 0)
                    budget = 0;
            }
        }
    }
    if (ds->linear != 0)
        ds->linear[nLinear] = 0;
    SbvFreeList(inl);
    *(SBV**)inl = rgbvFreeList[inl->kind];
    rgbvFreeList[inl->kind] = inl;
    return budget;
}

// 10ca87d0: scores one call site and inserts it into the node's benefit list (best first, then lowest key)
void __fastcall PogoInlineProcessCallSite(SSR_FUNC* callee, PGDS* d, PGDS* unused, PGDS* root, CGNODE* b, CGSITE* site,
                                          BENEFITNODE** list, unsigned flags, int* nLinear)
{
    unsigned idx = site->num;
    PGDS* cd;
    CGNODE* cc = SSR_CG(callee);
    i64 benefit;
    BENEFITNODE* node;
    BENEFITNODE* prev;
    BENEFITNODE* p;
    if ((SSR_FL(callee) & 0x60) == 0x20) {
        if ((int)(idx - 1) < 0 || idx - 1 >= CG_PG((CGNODE*)d->cg)->nCalls)
            PogoInlineTmpDS.count = 0;
        else
            PogoInlineTmpDS.count = d->callCounts[idx - 1];
        PogoInlineTmpDS.liveDyn = (i64)CG_PG(cc)->staticInst * PogoInlineTmpDS.count;
        cd = &PogoInlineTmpDS;
    } else {
        for (cd = CG_PG(cc)->first; cd != 0 && cd->id != d->id + site->key; cd = cd->next)
            ;
    }
    benefit = PogoInlineBenefit(root, b, callee, site, cd, flags, 0);
    if (benefit != 0 && (SSR_FL(callee) & 0x60) == 0x20)
        (*nLinear)++;
    node = (BENEFITNODE*)getmem(7, sizeof(BENEFITNODE));
    node->site = site;
    node->benefit = benefit;
    prev = 0;
    for (p = *list; p != 0; p = p->next) {
        if (p->benefit <= benefit && (p->benefit != benefit || p->site->key >= site->key))
            break;
        prev = p;
    }
    if (prev != 0) {
        prev->next = node;
        node->next = p;
        return;
    }
    node->next = *list;
    *list = node;
}

// 10ca8920: benefit of inlining one call site (instructions saved * counts), or a negative reason (-1 never, -2 too big,
// -3 refused), or 0 for "not worth it". flags: 2 call site in EH/SEH, 4/8 other caller conditions, 0x10 caller flag.
__int64 __fastcall PogoInlineBenefit(PGDS* root, CGNODE* b, SSR_FUNC* callee, CGSITE* site, PGDS* d, unsigned flags, int unused)
{
    CGNODE* cc = SSR_CG(callee);
    PGINFO* bpg = CG_PG(b);
    PGINFO* cpg;
    unsigned n = site->num - 1;
    int avail, fixed;
    int condA, condB, condC;
    i64 benefit, total;
    double y;
    if (FbvTestInl(bpg->deadCalls, n))
        return 0;
    condA = bpg->inl28 != 0 && FbvTestBit(n, bpg->inl28);
    condB = bpg->inl24 != 0 && FbvTestBit(n, bpg->inl24);
    condC = bpg->inl20 != 0 && FbvTestBit(n, bpg->inl20);
    if ((PG_FLAGS(bpg) & 2) != 0)
        flags |= 0x10;
    if (condC)
        flags |= 2;
    if (condB)
        flags |= 4;
    if (condA)
        flags |= 8;
    if (!ValidateInlineeSwitches((MODULE*)CG_ENTRY(b)->module, callee))
        return 0;
    if ((flags & 0x10) != 0 && (PG_FLAGS(CG_PG(cc)) & 1) != 0)
        return 0;
    if ((AT8(cc, 0x71) & 1) != 0) {
        if ((flags & 4) != 0)
            return 0;
        if (!(((PogoFlag == 2 || (AT32(callee, 0x50) & 0x80) != 0) && (flags & 2) == 0) || (AT32(callee, 0x50) & 0x2000) != 0))
            return 0;
    }
    if ((AT32(callee, 0x50) & 0x2000) != 0)
        return -3;
    if ((SSR_FL(callee) & 0x60) == 0x40)
        return -1;
    avail = (d == 0 ? (int)CG_PG(cc)->staticInst : (int)d->maxStatic) - CG_STATICINL(cc);
    if (avail <= 0)
        return -2;
    if (d == 0)
        return 0;
    if (d->count == 0)
        return 0;
    cpg = CG_PG(cc);
    benefit = ((i64)log((double)(i64)AT32(b, 0x96) * 10.0 + 1.0) + (i64)(int)(*(int*)((char*)cpg + 0x44) + *(int*)((char*)cpg + 0x40))) * d->count;
    {
        int* args = (int*)site->f04;
        if (args != 0) {
            int k;
            int* p = args + 2;
            for (k = args[1]; k != 0; k--, p += 2) {
                unsigned idx = PogoInlineFoldableNum(cc, (short)p[0], (short)p[1]);
                if (idx != (unsigned)-1) {
                    if ((int)idx < 0 || CG_PG((CGNODE*)d->cg)->nSw <= idx)
                        benefit += 0;
                    else
                        benefit += d->swCounts[idx];
                }
            }
            avail -= args[0];
            if (avail <= 0)
                return -2;
            if (AT32(callee, 0x90) == 1 && (AT32(callee, 0x20) & 0x2000) == 0 && (AT32(callee, 0x20) & 0x20) != 0 && OptRef != 0)
                benefit += ((i64)((unsigned)args[7] * 6) * d->liveDyn) / (i64)avail;
        }
    }
    {
        double pct = PogoPrepDynInstPercentile(root->liveDyn + d->liveDyn);
        total = benefit + (i64)CG_STATICINL(cc) * d->count;
        y = (pow(1.0 / (double)avail, 2.5) * 6000000.0) / log((double)avail);
        if (PogoInlineBusyTest(PogoTotalDyn, total, 100.0 / (y * 1275.0))) {
            if (PogoInlineBusyTest((i64)(int)(*(int*)((char*)cpg + 0x44) + *(int*)((char*)cpg + 0x40)) * d->count + d->liveDyn, benefit,
                                   pct / (y * 3.5)))
                return total;
        }
    }
    return 0;
}

// 10ca8d20 regs: cg ecx, a si, b di. Index of the switch/value slot {a, b} in the callee's slot table, or -1.
__declspec(noinline) unsigned int __fastcall PogoInlineFoldableNum(CGNODE* cg, short a, short b)
{
    PGINFO* pg = CG_PG(cg);
    unsigned n = pg->nSw;
    int aa = a, bb = b;
    unsigned i = 0;
    if (n <= 0) goto done;
    {
        int* p = (int*)pg->sw;
        do {
            if (p[0] == aa && p[1] == bb)
                return i;
            p += 2;
            i++;
        } while (i < n);
    }
done:
    return (unsigned)-1;
}

// 10ca8d50: is benefit*100/total at least the threshold
int __fastcall PogoInlineBusyTest(__int64 total, __int64 benefit, double threshold)
{
    if (threshold <= ((double)benefit * 100.0) / (double)total)
        return 1;
    return 0;
}

// 10ca8d80: tries to split the function into an inlinee (hot entry part) and a remainder; fills ds->partial
int __fastcall PogoInlineFindPartialInlinee(FUNC* f, PGDS* ds)
{
    SBV* set = SbvCreateInl(0x13);
    SSR_FUNC* ent = f->entry;
    CGNODE* cg = SSR_CG(ent);
    FGRAPH* fg = CG_PG(cg)->fg;
    FBV* fbv;
    FBV* thw;
    BLOCKLIST* list;
    BLOCK* b;
    int flag;
    ds->partial = set;
    if ((SSR_FL(ent) & 0x60) != 0x20 && (((BLOCK*)fg->g.first)->count != 0)) {
        for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next)
            b->n.flags &= ~1u;
        for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next)
            b->n.flags &= ~2u;
        flag = 0;
        if (PogoInlineMarkPtInlBlocks(fg, (BLOCK*)fg->g.first, 0, CG_STATICINL(cg), set, &flag) != 0 && set->head != 0 && flag != 0) {
            FgBlockCount = ((BLOCK*)fg->g.last)->number + 1;
            fbv = FbvCreate(8, FgBlockCount);
            list = PogoInlineFindRmdrEntries(fg, ds, set, fbv);
            if (list != 0 && (list = PogoInlinePruneRmdr(fg, set, fbv, list)) != 0) {
                FgInitUnvisited(f);
                FgBlockCount = ((BLOCK*)fg->g.last)->number + 1;
                thw = FbvCreate(8, FgBlockCount);
                if (PogoInlineThwartedPath(f, (BLOCK*)fg->g.first, set, thw) == 0) {
                    PogoInlineSplitDataSet(cg, list, ds, thw);
                    FbvFreeInl(thw);
                    PogoInlineMarkDirectSubstParams(f, ds, fbv);
                    FgBlockCount = ((BLOCK*)fg->g.last)->number + 1;
                    return 1;
                }
            }
        }
    }
    return 0;
}

// 10ca8f40: marks (flag 1) the blocks reachable from b whose arcs stay at or below `limit`; blocks that start a
// remainder go into `set`; *flag |= the region contains an exit-like block (kind 4)
int __fastcall PogoInlineMarkPtInlBlocks(FGRAPH* fg, BLOCK* b, __int64 limit, int n, SBV* set, int* flag)
{
    GREDGE* e;
    if ((b->n.flags & 1) == 0) {
        b->n.flags |= 1;
        for (e = b->n.succs; e != 0; e = e->next_succ) {
            BLOCK* dst = (BLOCK*)e->dst;
            ARC* arc = (ARC*)e;
            if ((b->n.succs == 0 || b->n.succs->next_succ != 0)
                && b->count > limit
                && arc->count <= limit
                && BLK_PGN(b)->kind == 0
                && !FbvTestInl(b->reach, dst->number)
                && PogoInlineRmdrPathTooShort(fg, dst, n) == 0) {
                PROBEINFO* pi = (PROBEINFO*)BLK_PGN(b)->info;
                unsigned base = (e->dst == b->n.next ? 1u : 0u) + pi->id;
                SbvSetBit(base + (unsigned)pi->b14 * 2, set);
            } else if (PogoInlineMarkPtInlBlocks(fg, dst, limit, n, set, flag) == 0)
                return 0;
        }
        *flag |= (BLK_PGN(b)->kind == 4);
    }
    return 1;
}

// 10ca90a0: does the part of the graph dominated by b hold fewer than `limit` instructions (or a hot/EH block)?
// local copy of PogoBlockByNumber with the hint-search arm first (the original's `jl` layout)
static BLOCK* PogoBlockByNumber90(FGRAPH* fg, BLOCK* hint, int num)
{
    BLOCK* b;
    if (num >= hint->number) {
        b = hint;
        do {
            if (b->number == num)
                return b;
        } while (b->number <= num && (b = (BLOCK*)b->n.next) != 0);
        for (b = (BLOCK*)Function->fg->g.first; b != 0 && b->number != num; b = (BLOCK*)b->n.next)
            ;
        return b;
    }
    for (b = (BLOCK*)fg->g.first; b != 0 && b->number != num; b = (BLOCK*)b->n.next)
        ;
    return b;
}
int __fastcall PogoInlineRmdrPathTooShort(FGRAPH* fg, BLOCK* b, int limit)
{
    FBVITER it;
    int total = 0;
    int i = FbvNextEx(b->dominated, &it);
    BLOCK* x = b;
    while (i != -1) {
        PGN* pn;
        PROBEINFO* info;
        x = PogoBlockByNumber90(fg, x, i);
        if (x->count > 0)
            return 1;
        pn = BLK_PGN(x);
        info = (PROBEINFO*)pn->info;
        if (info != 0) {
            if (pn->kind == 0 && (info->fl16 & 0x800) != 0)
                return 1;
            if (pn->kind == 2 && (AT8(info, 0x24) & 1) != 0)
                return 1;
        }
        total += pn->nInstr;
        i = FbvNextEx(0, &it);
    }
    return total <= limit;
}

// 10ca9190: walks the blocks from `start`; does a thwarting tuple (PtInlThwartedTup) sit on the way? Branches whose
// direction `set` decides are followed one way only (the other target is recorded in `fbv`).
int __fastcall PogoInlineThwartedPath(FUNC* f, BLOCK* start, SBV* set, FBV* fbv)
{
    BLOCKLIST* stack = 0;
    BLOCK* b = start;
    int thwarted = 0;
    BLOCKLIST* nd;
    BLOCK* skip = 0;
    GREDGE* e;
    TUPLE* t;
    TUPLE* last;
    while (b != 0) {
        if ((b->n.flags & 1) == 0) {
            b->n.flags |= 1;
            for (t = T_NEXT(b->first); t != b->end; t = T_NEXT(t)) {
                if ((T_FL9(t) & 1) != 0 && PtInlThwartedTup(f, t, &thwarted) != 0) {
                    thwarted = 1;
                    goto done;
                }
            }
            last = T_PREV(b->end);
            if (T_KIND(last) == 0x12 && IS_CBRANCH(last) && T_PINFO(last) != 0) {
                PROBEINFO* pi = T_PINFO(last);
                unsigned id = (unsigned)pi->id;
                POGOBR* br;
                for (br = pi->cs->table[id % pi->cs->tabsize]; br != 0; br = br->next)
                    if (br->id16 == id && br->b10 == pi->b14 && br->f08 == pi->ty10)
                        break;
                if (br != 0) {
                    unsigned cc1 = pi->b15;
                    unsigned cc2 = AT8(last, 10) & 0xf;
                    int inv;
                    GREDGE* e1;
                    GREDGE* e2;
                    GREDGE* sel;
                    GREDGE* other;
                    if (TupCCUnsigned[cc1] != 0) cc1 = TupCCUnsigned[cc1];
                    if (TupCCUnsigned[cc2] != 0) cc2 = TupCCUnsigned[cc2];
                    inv = (cc1 != cc2) != (br->f0c == 1);
                    e1 = b->n.succs;
                    e2 = e1->next_succ;
                    sel = e2; other = e1;
                    if (e2->dst != b->n.next) { sel = e1; other = e2; }
                    if (SbvTestBit(set, id + (unsigned)pi->b14 * 2 + 1)) {
                        if (inv) sel = other;
                    } else if (SbvTestBit(set, id + (unsigned)pi->b14 * 2)) {
                        if (!inv) sel = other;
                    } else
                        sel = 0;
                    if (sel != 0) {
                        skip = (BLOCK*)sel->dst;
                        FbvSetInl(fbv, skip->number);
                    }
                }
            }
            e = b->n.succs;
            while (e != 0) {
                if (e->dst != (GRNODE*)skip) {
                    nd = PogoNewBlockListNode();
                    nd->next = stack;
                    nd->block = (BLOCK*)e->dst;
                    stack = nd;
                }
                e = e->next_succ;
            }
        }
        if (stack == 0)
            break;
        b = stack->block;
        nd = stack;
        stack = stack->next;
        PogoFreeBlockListNode(nd);
    }
done:
    while (stack != 0) {
        nd = stack;
        stack = stack->next;
        PogoFreeBlockListNode(nd);
    }
    return thwarted;
}

// 10ca9450: for every bit (branch arc) of `set` finds its target block, records the entry arc counts in
// ds->partialInfo and returns the list of target blocks with their share of the weight (f08, in 1e-8)
#pragma intrinsic(_BitScanForward)
// 4-byte-aligned stand-in for SBVITER (node, lo, hi, chunk); avoids the 8-byte-aligned local's frame
typedef struct PGO_IT { SBVNODE* node; unsigned lo, hi; int chunk; } PGO_IT;

// continuation of an SbvNextEx walk (the v==0 form), inlined at the loop's back edge as in the original
__forceinline static unsigned PgoSbvNextEx0(SBVITER* it)
{
    SBVNODE* n;
    int bit;
    unsigned r;
    if (it->bits == 0) {
        n = it->node;
        if (!n) return (unsigned)-1;
        n = n->next;
        it->node = n;
        if (!n) return (unsigned)-1;
        it->bits = n->bits;
    }
    {
        unsigned lo = (unsigned)it->bits, hi = (unsigned)(it->bits >> 32);
        unsigned long i;
        int add = 0;
        if (lo == 0) { add = 32; lo = hi; }
        if (!_BitScanForward(&i, lo)) return (unsigned)-1;
        bit = (int)i + add;
    }
    r = it->node->base + bit;
    it->bits &= BIT_clear_masks[r & 63];
    return r;
}

BLOCKLIST* __fastcall PogoInlineFindRmdrEntries(FGRAPH* fg, PGDS* ds, SBV* set, FBV* fbv)
{
    SBVNODE* nd;
    int total = 0;
    SBV* work;
    PGO_IT it;
    unsigned bit;
    BLOCKLIST* list = 0;
    unsigned off = 0;
    for (nd = set->head; nd != 0; nd = nd->next)
        total += BvBitCount(nd->bits);
    ds->partialInfo = getmem(0x13, total * 4);
    work = SbvCreateFrom(set);
    for (bit = SbvNextEx(work, (SBVITER*)&it); bit != (unsigned)-1; bit = PgoSbvNextEx0((SBVITER*)&it)) {
        BLOCK* b;
        for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
            PGN* pn = BLK_PGN(b);
            PROBEINFO* pi;
            unsigned u;
            GREDGE* e;
            if (pn->kind != 0)
                continue;
            pi = (PROBEINFO*)pn->info;
            u = pi->id + (unsigned)pi->b14 * 2;
            e = b->n.succs;
            if (bit == u + 1) {
                if (e->dst != b->n.next) e = e->next_succ;
            } else if (bit == u) {
                if (e->dst == b->n.next) e = e->next_succ;
            } else
                continue;
            if (e == 0)
                continue;
            {
                BLOCK* dst = (BLOCK*)e->dst;
                ARC* arc = (ARC*)e;
                if ((dst->n.flags & 1) == 0) {
                    BLOCKLIST* node;
                    int added;
                    ((unsigned*)ds->partialInfo)[off / 4] = (unsigned)arc->count;
                    off += 4;
                    added = !FbvTestInl(fbv, dst->number);
                    FbvSetInl(fbv, dst->number);
                    if (added) {
                        node = PogoNewBlockListNode();
                        node->block = dst;
                        node->next = list;
                        list = node;
                    } else {
                        for (node = list; node != 0 && node->block != dst; node = node->next)
                            ;
                    }
                    node->f08 += (int)((arc->count * 100000000) / b->count);
                } else
                    SbvClrBitInl(set, bit);
            }
            break;
        }
    }
    if (work != 0) {
        SbvFreeList(work);
        *(SBV**)work = rgbvFreeList[work->kind];
        rgbvFreeList[work->kind] = work;
    }
    return list;
}

// 10ca9740 (fg eax): drops from fbv the blocks reached from hot/EH blocks and removes the remainder entries they cover
BLOCKLIST* __fastcall PogoInlinePruneRmdr(FGRAPH* fg, SBV* set, FBV* fbv, BLOCKLIST* list)
{
    BLOCK* b;
    int any = 0;
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        if ((b->n.flags & 1) == 0) {
            int cut = b->count > 0;
            if (!cut) {
                PGN* pn = BLK_PGN(b);
                PROBEINFO* info = (PROBEINFO*)pn->info;
                if (info != 0 && ((pn->kind == 0 && (info->fl16 & 0x800) != 0) || (pn->kind == 2 && (AT8(info, 0x24) & 1) != 0)))
                    cut = 1;
            }
            if (cut) {
                unsigned __int64* dst = fbv->bits;
                unsigned __int64* src = b->reach->bits;
                unsigned nw = (b->reach->nbits + 63) >> 6;
                if (nw != 0) {
                    for (; nw != 0; nw--, dst++, src++)
                        *dst &= ~*src;
                }
                any = 1;
            }
        }
    }
    if (any) {
        BLOCKLIST* p;
        while (list != 0) {
            if (FbvTestInl(fbv, list->block->number))
                break;
            PogoInlinePruneArcsFromShape(list->block, set);
            p = list;
            list = list->next;
            PogoFreeBlockListNode(p);
        }
        for (p = list; p != 0 && p->next != 0; p = p->next) {
            if (!FbvTestInl(fbv, p->next->block->number)) {
                BLOCKLIST* q = p->next;
                PogoInlinePruneArcsFromShape(q->block, set);
                PogoFreeBlockListNode(q);
                p->next = q->next;
            }
        }
    }
    return list;
}

// 10ca98c0 regs: set eax: removes from `set` the bits of the arcs into b, then marks b and what follows it
NOINL
void __fastcall PogoInlinePruneArcsFromShape(BLOCK* b, SBV* set)
{
    GREDGE* e;
    GREDGE* s;
    for (e = b->n.preds; e != 0; e = e->next_pred) {
        BLOCK* src = (BLOCK*)e->src;
        if ((src->n.flags & 1) != 0) {
            PROBEINFO* pi = (PROBEINFO*)BLK_PGN(src)->info;
            unsigned bit = (src->n.next == &b->n ? 1u : 0u) + pi->id + (unsigned)pi->b14 * 2;
            SbvClrBitInl(set, bit);
        }
    }
    b->n.flags |= 1;
    for (s = b->n.succs; s != 0; s = s->next_succ) {
        GRNODE* d = s->dst;
        if ((d->flags & 1) == 0) {
            d->flags |= 1;
            PogoInlineMarkPtInlSuccs((BLOCK*)d);
        }
    }
}
INL

// 10ca9970: marks every block reachable from b
void __fastcall PogoInlineMarkPtInlSuccs(BLOCK* b)
{
    GREDGE* e;
    for (e = b->n.succs; e != 0; e = e->next_succ) {
        BLOCK* d = (BLOCK*)e->dst;
        unsigned f = d->n.flags;
        if ((f & 1) == 0) {
            d->n.flags = f | 1;
            PogoInlineMarkPtInlSuccs(d);
        }
    }
}

// 10ca99a0: makes the data set `ds` of the inlinee out of cg's blocks: the counts of the blocks outside the
// remainder (set `thwarted` marks blocks that stay) move into it
void __fastcall PogoInlineSplitDataSet(CGNODE* cg, BLOCKLIST* list, PGDS* ds, FBV* thwarted)
{
    PGINFO* pg = CG_PG(cg);
    FGRAPH* fg = pg->fg;
    PGDS* nd = PogoDataSetsFreeList;
    BLOCK* b;
    FBV* tmp;
    if (nd == 0)
        nd = (PGDS*)getmem(0x13, 0x58);
    else {
        PogoDataSetsFreeList = *(PGDS**)nd;
        memset(nd, 0, 0x58);
    }
    nd->callCounts = (i64*)getmem(0x13, pg->nCalls * 8);
    nd->swCounts = (i64*)getmem(0x13, pg->nSw * 8);
    nd->flags |= 4;
    nd->id = (unsigned)-1;
    nd->cg = cg;
    nd->maxStatic = 0;
    nd->id = ds->id;
    nd->probes = (unsigned*)getmem(0x13, ((unsigned)pg->nVProbes + (unsigned)pg->nProbes) * 8);
    nd->rmdrCalls = FbvCreate(0x13, pg->nCalls + 1);
    if (ds->values != 0) {
        // copy the value-probe record of the original (VALUEINFO, getmem(0x13, 0x50), type 0x15)
        void** vi = (void**)getmem(0x13, 0x50);
        void* src = ds->values;
        unsigned n8;
        vi[0] = PogoCurCallSite;
        vi[1] = (void*)0x15;
        vi[4] = getmem(0x13, 4);
        if (PogoFlag == 2) {
            vi[5] = getmem(0x13, 4);
            vi[6] = getmem(0x13, 4);
            vi[7] = getmem(0x13, 8);
        }
        vi[8] = (void*)4;
        n8 = *(unsigned*)AT32(src, 0x10) * 8;
        *(void**)vi[5] = getmem(0x13, n8);
        memcpy(*(void**)vi[5], *(void**)AT32(src, 0x14), n8);
        *(void**)vi[6] = getmem(0x13, n8);
        nd->values = vi;
    }
    ds->rmdrCalls = (FBV*)nd;               // (sic) +0x44 of the inlinee data set holds the remainder data set pointer
    {
        unsigned off = (unsigned)pg->nProbes * 8;
        unsigned** dst = (unsigned**)((char*)nd->probes + off);
        unsigned** src = (unsigned**)((char*)ds->probes + off);
        PogoPrepMergeValueProbes(pg->nVProbes, dst, src, 0);
    }
    tmp = FbvCreate(7, FgBlockCount);
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        if ((b->n.flags & 1) != 0) {
            FbvAnd3(tmp, b->reach, thwarted);
            if (!FbvIsEmpty(tmp)) {
                b->n.flags |= 2;
                PogoInlineSplitCountsBlock(b, ds, nd, 0);
            }
        } else {
            GREDGE* e;
            b->n.flags |= 2;
            PogoInlineSplitCountsBlock(b, ds, nd, b->count);
            if (FbvTestInl(thwarted, b->number)) {
                for (e = b->n.preds; e != 0; e = e->next_pred) {
                    if ((((BLOCK*)e->src)->n.flags & 1) != 0)
                        nd->count += ((ARC*)e)->count;
                }
            }
        }
    }
    FbvFreeInl(tmp);
}

void __fastcall PogoInlineSplitCountsBlock(BLOCK* b, PGDS* from, PGDS* to, __int64 count)
{
    PGN* pn = BLK_PGN(b);
    unsigned short nInstr;
    unsigned inRmdr;
    PGARCREF* r;
    GREDGE* e;
    i64 total;
    if (count != 0) {
        Nerrors++;
        fatal(1, ICE_FILE, 0x64f);
    }
    nInstr = pn->nInstr;
    inRmdr = b->n.flags & 1;
    if (inRmdr == 0)
        from->maxStatic -= nInstr;
    to->maxStatic += nInstr;
    for (r = (PGARCREF*)pn->arcs; r != 0; r = r->next) {
        if ((r->flags & 1) == 0) {
            PROBEINFO* info = r->info;
            unsigned short id = (unsigned short)info->ty10;
            void* vp = (void*)AT32(info, 0x18);         // value probe of the arc, or 0 for a call-site probe
            if (vp == 0) {
                if (inRmdr == 0)
                    FbvSetInl(to->rmdrCalls, id);
                if (b->count != 0) {
                    i64 q1, q2, c0, c1;
                    int idx = id - 1;
                    i64* counts;
                    unsigned i2;
                    q1 = count / b->count;
                    if (idx >= 0 && (unsigned)idx < CG_PG(CG_ENTRY(from->cg) ? from->cg : from->cg)->nCalls)
                        from->callCounts[idx] -= q1;
                    if (idx >= 0 && (unsigned)idx < CG_PG(to->cg)->nCalls)
                        to->callCounts[idx] += q1;
                    if (PogoGetCallInfoCount(info, 0, &c0) != 0) {
                        PogoGetCallInfoCount(info, 1, &c1);
                        q1 = count / b->count;
                        counts = ((CALLSITE*)PogoCurCallSite)->counts;
                        i2 = info->id + (unsigned)AT8(info, 0x48) * 2;
                        counts[i2] = c0 - q1;
                        c0 = q1;
                        q2 = q1;
                        if ((AT32(info, 0x28) | AT32(info, 0x2c)) != 0)
                            q2 = count / b->count;
                        counts[i2 + 1] = c1 - q2;
                        counts[i2] = c0;
                        counts[i2 + 1] = q2;
                        c1 = q2;
                    }
                    PogoDat10d06988 = 0;
                }
            } else if (b->count != 0 && from->values != 0 && *(unsigned*)AT32(from->values, 0x10) != 0) {
                unsigned i, j;
                for (i = 0; i < *(unsigned*)AT32(from->values, 0x10); i++) {
                    i64* fv = *(i64**)AT32(from->values, 0x14);
                    i64* pv = *(i64**)AT32(vp, 0x14);
                    for (j = 0; j < **(unsigned**)AT32(vp, 0x10); j++, pv++) {
                        if (fv[i] == *pv) {
                            i64 q = count / b->count;
                            i64* fc = *(i64**)AT32(from->values, 0x18);
                            i64* tc = *(i64**)AT32(to->values, 0x18);
                            fc[i] -= q;
                            tc[i] += q;
                            break;
                        }
                    }
                }
            }
        }
    }
    if (pn->kind == 0 && b->count != 0) {
        PROBEINFO* info = (PROBEINFO*)pn->info;
        total = 0;
        for (e = b->n.succs; e != 0; e = e->next_succ)
            total += ((ARC*)e)->count;
        if (total != 0) {
            i64* counts = ((CALLSITE*)PogoCurCallSite)->counts;
            unsigned idx = info->id + (unsigned)info->b14 * 2;
            i64 c0, c1;
            c1 = counts[idx + 1];
            if (c1 != -1) {
                counts[idx + 1] = (total * c1) / total;
                counts[idx + 1] = count / total;
            }
            c0 = counts[idx];
            if (c0 != -1) {
                c1 = counts[idx + 1];
                if (c1 != -1) {
                    i64 x;
                    counts[idx] = total - c1;
                    x = counts[idx + 1];
                    if (x == -1)
                        x = total - c1;
                    counts[idx] = -x;
                    PogoDat10d06988 = 0;
                    return;
                }
                counts[idx] = (total * c0) / total;
                counts[idx] = count / total;
            }
            PogoDat10d06988 = 0;
        }
    }
}

// 10caa160: finds the caller parameters whose value is the argument of a call site that stays in the remainder
// (the blocks of fbv's reach), as data-address / param-based arguments; the result goes to ds->rmdrParams
void __fastcall PogoInlineMarkDirectSubstParams(FUNC* f, PGDS* ds, FBV* fbv)
{
    FGRAPH* fg = f->fg;
    TUPLE* entry;
    TUPLE* p;
    int nIn;
    int key;
    SBV* all;
    SBV* ptr;
    BLOCK* b;
    int haveKey;
    for (entry = T_NEXT(((BLOCK*)fg->g.first)->first); entry != 0 && T_KIND(entry) != 0x18; entry = T_NEXT(entry))
        ;
    nIn = 0;
    for (p = (TUPLE*)T_ENTRYPARAMS(entry); p != 0; p = T_NEXT(p)) {
        unsigned k = AT32(AT32(AT32(AT32(p, 0x18), 8), 0), 0x37) & 0x1f;
        if (k == 3 || k == 4 || k == 0xc)
            nIn++;
    }
    if (f->retSym == 0 || (key = AT32(f->retSym, 0x10)) == 0) {
        haveKey = 0;
        key = 0;
    } else
        haveKey = 1;
    if (haveKey + nIn != 0) {
        all = SbvCreateInl(0x13);
        ptr = SbvCreateInl(8);
        FgBlockCount = ((BLOCK*)fg->g.last)->number + 1;
        LgFindReachableGraph(fg);
        for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
            volatile unsigned nw = (b->reach->nbits + 63) >> 6;
            unsigned w = 0;
            int hit = 0;
            for (; nw != 0; w++, nw--) {
                if (fbv->bits[w] & b->reach->bits[w]) {
                    hit = 1;
                    break;
                }
            }
            PogoInlineMarkSubstParamsBlock(b, (SYM*)key, entry, all, ptr, hit);
        }
        SbvMinus(ptr, all);
        ds->rmdrParams = all;
        SbvFreeInl(ptr);
    }
}

// 10caa380: marks, per instruction of block b, which caller parameters its operands read. `all` gets the number of every
// parameter read through a pointer-typed or by-value operand when flag is set, `ptr` those used as a data address.
#define PGO_SETBIT(n, v) do { SBVNODE* node_ = SbvGetOrAddNode((v), (n)); node_->bits |= BIT_masks[(n) & 63]; } while (0)
void __fastcall PogoInlineMarkSubstParamsBlock(BLOCK* b, SYM* key, TUPLE* entry, SBV* all, SBV* ptr, int flag)
{
    TUPLE* t;
    TUPLE* op;
    for (t = T_NEXT(b->first); t != b->end; t = T_NEXT(t)) {
        if ((T_FL9(t) & 1) == 0)
            continue;
        for (op = (TUPLE*)T_SRCS(t); op != 0; op = T_NEXT(op)) {
            unsigned char k = T_KIND(op);
            unsigned idx;
            if ((k == 2 || k == 3) && AT8(AT32(op, 0x18), 4) == 5) {
                idx = PogoParamNumInl(entry, (unsigned)key, AT32(AT32(op, 0x18), 8));
                if (flag)
                    PGO_SETBIT(idx, all);
                if (k == 3 || (AT8(op, 0x14) & 0x40) != 0 || AT16(op, 10) != TyPtrType)
                    PGO_SETBIT(idx, ptr);
            } else if (k == 6 && AT8(AT32(AT32(op, 0x2c), 0x18), 4) == 5) {
                idx = PogoParamNumInl(entry, (unsigned)key, AT32(AT32(AT32(op, 0x2c), 0x18), 8));
                if (flag)
                    PGO_SETBIT(idx, all);
                if ((AT8(op, 0x14) & 0x40) != 0)
                    PGO_SETBIT(idx, ptr);
            }
        }
        if (T_OPC(t) != 0x2b6) {
            for (op = (TUPLE*)T_DSTS(t); op != 0; op = T_NEXT(op)) {
                if (T_KIND(op) == 2 && AT8(AT32(op, 0x18), 4) == 5) {
                    unsigned idx = PogoParamNumInl(entry, (unsigned)key, AT32(AT32(op, 0x18), 8));
                    PGO_SETBIT(idx, ptr);
                }
            }
        }
    }
}

// 10caa6d0 regs: entry eax. Caller-parameter number of sym relative to the entry tuple's parameter list
int __fastcall PogoInlineGetSymParamNumber(TUPLE* entry, SYM* sym, SYM* key)
{
    TUPLE* p;
    int n;
    if (key != 0) {
        if (AT32(sym, 8) != (unsigned)key)
            return InlGetSymParamNumber(entry, sym);
        return 0;
    }
    n = 1;
    for (p = (TUPLE*)T_ENTRYPARAMS(entry); p != 0; p = T_NEXT(p)) {
        if (AT32(sym, 8) == AT32(AT32(p, 0x18), 8))
            break;
        n++;
    }
    if (p == 0)
        n = -1;
    return n - 1;
}

// 10caa710: for each call in the function's first block whose callee has PGO data, notes which of the caller's own
// parameters flow straight into the callee (data addresses, param-based arguments): PGINFO.dataAddrParams / paramMap
void __fastcall PogoInlineTryDirectSubstParams(FUNC* f)
{
    SSR_FUNC* ent = f->entry;
    CGNODE* cg = SSR_CG(ent);
    TUPLE* entryT;
    TUPLE* t;
    int nParams;
    unsigned key;
    if (CG_PG(cg)->nCalls == 0)
        return;
    if (CG_PG(cg)->first != 0) {
        nParams = (short)AT16(ent, 0x56);
        if (MscHasStructParam(AT32(ent, 0x3c), AT32(ent, 0x20) & 0x1c, p2type(AT32(ent, 0x37) & 0x1f, AT32(ent, 0x3c))))
            nParams++;
        entryT = T_NEXT(((BLOCK*)f->fg->g.first)->first);
        while (entryT != 0 && T_KIND(entryT) != 0x18)
            entryT = T_NEXT(entryT);
        key = f->retSym != 0 ? AT32(f->retSym, 0x10) : 0;
    }
    for (t = ((BLOCK*)f->fg->g.first)->first; t != 0; t = T_NEXT(t)) {
        PROBEINFO* info;
        SSR_FUNC* callee;
        if ((T_FL9(t) & 1) && T_KIND(t) == 0x0f && (info = T_PINFO(t)) != 0 && AT32(info, 0x10) >= 1u
            && AT32(info, 0x10) < CG_PG(cg)->nCalls && (callee = (SSR_FUNC*)CG_PG(cg)->callees[AT32(info, 0x10) - 1]) != 0
            && (SSR_FL37(callee) & 0x4000) != 0 && SSR_CG(callee) != 0 && (CG_FLAGS(SSR_CG(callee)) & CGF_DEAD) == 0
            && (CG_FLAGS(SSR_CG(callee)) & CGF_PGO) != 0) {
            int argi = 0;                       // counts the OPARG sources only
            TUPLE* op;
            for (op = *(TUPLE**)T_SRCS(t); op != 0; op = T_NEXT(op)) {
                if (((1 << T_KIND(op)) & 6) && AT32(AT32(op, 0x18), 0x14) != 0
                    && (T_OPC((TUPLE*)AT32(AT32(op, 0x18), 0x14)) == 0x28a || T_OPC((TUPLE*)AT32(AT32(op, 0x18), 0x14)) == 0x29d)) {
                    TUPLE* src = (TUPLE*)AT32(AT32(AT32(op, 0x18), 0x14), 0x28);
                    if (T_KIND(src) == 3) {
                        PogoInlineMarkDataAddrParam(cg, AT32(info, 0x10) - 1, argi);
                    } else if (CG_PG(cg)->first != 0 && ((1 << T_KIND(src)) & 6)) {
                        SYM* param;
                        int single;
                        if (InlParamBasedSrc((TUPLE*)AT32(AT32(AT32(op, 0x18), 0x14), 0x28), 0, &param, &single)
                            && (AT8(AT32(param, 8), 7) & 0x20) != 0)
                            PogoInlineSetParamMapping(cg, PogoInlineGetSymParamNumber(entryT, param, (SYM*)key), nParams,
                                                      AT32(info, 0x10) - 1, argi);
                    }
                    argi++;
                }
            }
        }
    }
}

// 10caa950: records that call site `call` of cg gets the address of data from caller parameter number `bit`
void __fastcall PogoInlineMarkDataAddrParam(CGNODE* cg, unsigned call, unsigned bit)
{
    if (CG_PG(cg)->dataAddrParams == 0)
        CG_PG(cg)->dataAddrParams = (SBV**)getmem(0x13, CG_PG(cg)->nCalls * 4);
    if (CG_PG(cg)->dataAddrParams[call] == 0)
        CG_PG(cg)->dataAddrParams[call] = SbvCreateInl(0x13);
    {
        SBVNODE* node = SbvGetOrAddNode(CG_PG(cg)->dataAddrParams[call], bit);
        node->bits |= BIT_masks[bit & 63];
    }
}

// 10caa9e0: records that parameter `param` of call site `call`'s callee is passed from caller parameter `bit`
void __fastcall PogoInlineSetParamMapping(CGNODE* cg, unsigned call, unsigned nParams, unsigned param, unsigned bit)
{
    if (CG_PG(cg)->paramMap == 0)
        CG_PG(cg)->paramMap = (SBV***)getmem(0x13, nParams * 4);
    if (CG_PG(cg)->paramMap[call] == 0)
        CG_PG(cg)->paramMap[call] = (SBV**)getmem(0x13, CG_PG(cg)->nCalls * 4);
    if (CG_PG(cg)->paramMap[call][param] == 0)
        CG_PG(cg)->paramMap[call][param] = SbvCreateInl(0x13);
    {
        SBVNODE* node = SbvGetOrAddNode(CG_PG(cg)->paramMap[call][param], bit);
        node->bits |= BIT_masks[bit & 63];
    }
}

// 10caaab0: after reading the call graph from the PGD, marks the call sites the profile never saw (key -1)
void __fastcall PogoInlinePruneCallSites(void)
{
    unsigned* rec;
    unsigned* seen = 0;
    unsigned cap = 0;
    for (rec = (unsigned*)PogoDbReadCallGraphNode(0); rec != 0; rec = (unsigned*)PogoDbReadCallGraphNode(rec)) {
        SSR_FUNC* s = (SSR_FUNC*)*(void**)((char*)PogoSymHash + ((rec[0] - PogoDbGetSymbolHashPrime()) & ~3u));
        CGNODE* cg;
        unsigned n;
        if (s != 0 && (SSR_FL37(s) & 0x4000) != 0 && (cg = SSR_CG(s)) != 0 && ((~CG_FLAGS(cg) >> 17) & 1) != 0
            && (CG_FLAGS(cg) & CGF_PGO) != 0 && (n = CG_PG(cg)->nCalls) != 0) {
            unsigned* c;
            CGEDGE* e;
            if (cap < n) {
                seen = (unsigned*)getmem(7, n * 4 + 4);
                cap = n;
            } else
                memset(seen, 0, n * 4 + 4);
            for (c = (unsigned*)PogoDbReadCallGraphCallee(0, rec); c != 0; c = (unsigned*)PogoDbReadCallGraphCallee(c, rec)) {
                unsigned num = c[1];
                SSR_FUNC* callee;
                if (num <= n && (int)(num - 1) >= 0 && num - 1 < n && (callee = (SSR_FUNC*)CG_PG(cg)->callees[num - 1]) != 0
                    && SSR_KIND(callee) == 4 && (SSR_FL37(callee) & 0x4000) != 0 && SSR_CG(callee) != 0) {
                    CGEDGE* ed = PogoFindEdge(cg, SSR_CG(callee));
                    if (ed != 0) {
                        CGSITE* site = PogoFindSite(ed, num);
                        if (site != 0)
                            seen[num] = (unsigned)c;
                    }
                }
            }
            for (e = CG_CALLEES(cg); e != 0; e = e->next) {
                CGSITE* site;
                for (site = e->sites; site != 0; site = site->next) {
                    unsigned num = site->num;
                    if (num != 0 && num <= CG_PG(cg)->nCalls && seen[num] == 0)
                        site->key = (unsigned)-1;
                }
            }
        }
    }
    PogoDbCloseCallGraph();
}

// 10caac70: merges the remainder data set ds into the function's own data set and re-combines the data sets of the
// call sites that stay in the remainder (bits of ds->rmdrCalls)
void __fastcall PogoInlineCombineRmdrDS(CGNODE* cg, PGDS* ds)
{
    FBVITER it;
    unsigned bit;
    if (CG_PG(cg)->main == 0) {
        CG_PG(cg)->main = PogoPrepAllocateDataSet(cg, (unsigned long)-1);
        CG_PG(cg)->main->id = CG_KEYPATH(cg);
    }
    PogoPrepAddDataSet(cg, CG_PG(cg)->main, ds);
    for (bit = FbvNextEx(ds->rmdrCalls, &it); bit != (unsigned)-1; bit = FbvNextEx(0, &it)) {
        SSR_FUNC* callee;
        CGNODE* cc;
        CGEDGE* e;
        CGSITE* site;
        if ((int)(bit - 1) >= 0 && bit - 1 < CG_PG(cg)->nCalls && (callee = (SSR_FUNC*)CG_PG(cg)->callees[bit - 1]) != 0
            && SSR_KIND(callee) == 4 && (SSR_FL37(callee) & 0x4000) != 0 && (cc = SSR_CG(callee)) != 0) {
            e = PogoFindEdge(cg, cc);
            if (e != 0 && (site = PogoFindSite(e, bit)) != 0 && site->key != (unsigned)-1)
                PogoPrepCombineDataSetsOnPath(cc, CG_KEYPATH(cg) + site->key, ds->id + site->key);
        }
    }
}

// Original calls PogoPrepAddDataSet@12 as stdcall (3 stack args); modules.h says __fastcall.
#define PPADS(c, d, s) PogoPrepAddDataSet((c), (d), (s))
// 10caad70 regs: s eax. Forgets the partial-inlinee split of s's data sets
void __fastcall PogoInlineUndoPartialInlinee(SSR_FUNC* s)
{
    CGNODE* cg = SSR_CG(s);
    PGDS* d;
    CG_FLAGS(cg) &= ~CGF_PARTIAL;
    if (WpaBUPass != 0) {
        for (d = CG_PG(cg)->first; d != 0; d = d->next) {
            if (d->partial != 0)
                SbvFreeHInl(d->partial);
            d->partial = 0;
            if (d->rmdrCalls != 0) {
                PPADS(cg, d, (PGDS*)d->rmdrCalls);
                *(PGDS**)d->rmdrCalls = PogoDataSetsFreeList;
                PogoDataSetsFreeList = (PGDS*)d->rmdrCalls;
                d->rmdrCalls = 0;
            }
            d->maxStatic = CG_PG(cg)->staticInst;
        }
    }
}

// 10caae00 regs: cg edi, ds esi.
void __fastcall PogoInlineUndoPartialInlineDS(CGNODE* cg, PGDS* ds)
{
    if (ds->rmdrCalls != 0) {
        PGDS* rem = (PGDS*)ds->rmdrCalls;
        PPADS(cg, ds, rem);
        rem = (PGDS*)ds->rmdrCalls;
        *(PGDS**)rem = PogoDataSetsFreeList;
        PogoDataSetsFreeList = rem;
        ds->rmdrCalls = 0;
    }
    ds->maxStatic = CG_PG(cg)->staticInst;
}

// 10caae40 regs: s eax, key edi. The stored partial-inlinee record of s whose path key is `key`
static int (__stdcall *ldp)(unsigned, unsigned, unsigned) = (void*)PogoDbLookupId;
static PGDPARTIALINLINEESRECORD* (__stdcall *rdp)(int) = (void*)PogoDbReadPartialInlinees;
PGDPARTIALINLINEESRECORD* __fastcall PogoInlineReadPartialInlinee(SSR_FUNC* s, unsigned long key)
{
    unsigned k = AT32(s, 4);
    unsigned mod = **(unsigned**)((char*)AT32(s, 8) + 0x2d8);
    int id = ldp(k, 0xfffff, mod);
    PGDPARTIALINLINEESRECORD* (__stdcall *rd)(int) = rdp;
    PGDPARTIALINLINEESRECORD* r = rd(id);
    while (r != 0 && r->key != key)
        r = rd(0);
    return r;
}

// 10caae80: builds the list of entry blocks of the partial-inlinee shapes stored for f's function
// Original DB imports are stdcall (callee cleans stack); modules.h declares them cdecl.
#define DBLUK(k, m, mod) ((int (__stdcall *)(unsigned, unsigned, unsigned))PogoDbLookupId)((k), (m), (mod))
#define DBRDP(id) ((PGDPARTIALINLINEESRECORD* (__stdcall *)(int))PogoDbReadPartialInlinees)((id))
void __fastcall PogoInlineDecodeAllEntries(FUNC* f, BLOCKLIST** out, unsigned long* n)
{
    SSR_FUNC* ent = f->entry;
    unsigned k = AT32(ent, 4);
    unsigned mod = **(unsigned**)((char*)AT32(ent, 8) + 0x2d8);
    int id = DBLUK(k, 0xfffff, mod);
    FBV* seen = FbvCreate(8, FgBlockCount);
    BLOCKLIST* list = 0;
    PGDPARTIALINLINEESRECORD* r;
    long sum = 0;
    BLOCK* first;
    BLOCK* blk;
    i64 total;
    *n = 0;
    for (r = DBRDP(id); r != 0; r = DBRDP(0)) {
        int i;
        first = (BLOCK*)f->fg->g.first;
        for (i = 0; r->e[i].branch != -1; i++) {
            blk = PogoInlineEntryBlockFromBranchNum(first, r->e[i].branch);
            list = PogoInlineAddEntryBlock(list, seen, blk, r->e[i].count, n);
            sum += (unsigned)r->e[i].count;
        }
    }
    blk = PogoInlineEntryBlockFromBranchNum((BLOCK*)f->fg->g.first, 0);
    total = ((long long*)((CALLSITE*)PogoCurCallSite)->counts)[0];
    if (total == -1)
        total = 0;                          // (the original takes the count from a stack slot here; not recovered)
    list = PogoInlineAddEntryBlock(list, seen, blk, (long)(total - sum), n);
    *out = list;
    FbvFreeInl(seen);
}

// 10caafb0: the shape of the partial inlinee of f for call probe pi: entry blocks into *out (counted in *n); runs the
// inlinee / remainder closure. Returns 1.
NOINL
int __fastcall PogoInlineDecodeInlineeShape(FUNC* f, PROBEINFO* pi, BLOCKLIST** out, unsigned long* n)
{
    SSR_FUNC* ent = f->entry;
    FBV* seen = FbvCreate(8, FgBlockCount);
    BLOCK* first = (BLOCK*)f->fg->g.first;
    TUPLE* t;
    PGDPARTIALINLINEESRECORD* r;
    BLOCKLIST* list = 0;
    BLOCK* blk;
    *n = 0;
    t = first->first;
    for (;;) {
        for (t = T_NEXT(t); t != 0 && T_OPC(t) != 0x2f1; t = T_NEXT(t))
            ;
        if (T_PINFO(t)->cs->path != pi->cs->path)
            break;
    }
    r = PogoInlineReadPartialInlinee(ent, (unsigned long)T_PINFO(t)->cs->path);
    if (r == 0) {
        i64 c;
        long cnt;
        BLOCK* b;
        blk = PogoInlineEntryBlockFromBranchNum(first, 0);
        cnt = PogoGetCallInfoCount(pi, 0, &c) == 0 ? -1 : (long)c;
        list = PogoInlineAddEntryBlock(0, seen, blk, cnt, n);
        first->n.flags |= 1;
        for (b = (BLOCK*)first->n.next; b != 0; b = (BLOCK*)b->n.next)
            b->n.flags |= 2;
    } else {
        int i;
        for (i = 0; r->e[i].branch != -1; i++) {
            blk = PogoInlineEntryBlockFromBranchNum(first, r->e[i].branch);
            list = PogoInlineAddEntryBlock(list, seen, blk, r->e[i].count, n);
        }
        PtInlDoInlineeClosure(f, first);
        PtInlDoRemainderClosure(f, list);
    }
    *out = list;
    FbvFreeInl(seen);
    return 1;
}
INL

// 10cab120: the block reached by following branch `n` (id*2 + direction) from the first block that matches; 0 = entry
BLOCK* __fastcall PogoInlineEntryBlockFromBranchNum(BLOCK* first, unsigned n)
{
    BLOCK* b;
    for (b = first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* last;
        if (n == 0 && b->number == 1)
            return b;
        last = T_PREV(b->end);
        if (T_KIND(last) == 0x12 && IS_CBRANCH(last)) {
            PROBEINFO* pi = T_PINFO(last);
            unsigned idx = pi->id + (unsigned)pi->b14 * 2;
            unsigned cc1 = pi->b15;
            unsigned cc2 = AT8(last, 10) & 0xf;
            int dir, inv;
            GREDGE* e1;
            GREDGE* e2;
            GREDGE* sel;
            GREDGE* other;
            if (TupCCUnsigned[cc1] != 0) cc1 = TupCCUnsigned[cc1];
            if (TupCCUnsigned[cc2] != 0) cc2 = TupCCUnsigned[cc2];
            if (pi->ty10 == 5)
                dir = 4;
            else if (pi->ty10 < 3) {
                POGOBR* br = PogoLookupBranchInfoFromData(pi->cs, pi->id, pi->b14, pi->ty10);
                dir = (br == 0) ? 6 : br->f0c;
            } else
                dir = 0;
            inv = (cc1 != cc2) != (dir == 1);
            e1 = b->n.succs;
            e2 = e1->next_succ;
            sel = e2; other = e1;
            if (e2->dst != b->n.next) { sel = e1; other = e2; }
            if (n == idx + 1) {
                if (inv) sel = other;
            } else if (n == idx) {
                if (!inv) sel = other;
            } else
                continue;
            if (sel != 0)
                return (BLOCK*)sel->dst;
        }
    }
    return 0;
}

// 10cab2d0 regs: block ebx. Adds b to the entry list (once; counts add up) and the seen set
BLOCKLIST* __fastcall PogoInlineAddEntryBlock(BLOCKLIST* list, FBV* seen, BLOCK* b, long count, unsigned long* n)
{
    BLOCKLIST* p;
    unsigned bit = b->number;
    int had = (seen->bits[bit >> 6] & BIT_masks[bit & 63]) != 0;
    seen->bits[bit >> 6] |= BIT_masks[bit & 63];
    if (!had) {
        (*n)++;
        p = (BLOCKLIST*)getmem(7, 12);
        p->next = list;
        p->block = b;
        b->n.flags |= 2;
        p->f08 += count;
        return p;
    }
    for (p = list; p != 0 && p->block != b; p = p->next)
        ;
    p->f08 += count;
    return list;
}

// 10cab370: for every partially inlined callee whose inline path has no counts, folds its remainder data set back
void __fastcall PogoInlinePruneBadPICallSites(void)
{
    CGNODE* cg;
    for (cg = CGnodes; cg != 0; cg = (CGNODE*)cg->next) {
        FBVITER it;
        unsigned bit;
        PGINFO* pg;
        if ((CG_FLAGS(cg) & CGF_DEAD) != 0 || (pg = CG_PG(cg))->nCalls == 0)
            continue;
        for (bit = FbvNextEx(pg->deadCalls, &it); bit != (unsigned)-1; bit = FbvNextEx(pg->deadCalls, &it)) {
            SSR_FUNC* callee;
            CGNODE* cc;
            CGEDGE* e;
            CGSITE* site;
            PGDS* d;
            PGDS* d2;
            if ((int)bit < 0 || bit >= pg->nCalls || (callee = (SSR_FUNC*)pg->callees[bit]) == 0)
                continue;
            cc = SSR_CG(callee);
            if ((CG_FLAGS(cc) & CGF_PARTIAL) == 0 || SSR_KIND(callee) != 4 || (SSR_FL37(callee) & 0x4000) == 0 || cc == 0)
                continue;
            e = PogoFindEdge(cg, cc);
            site = (e == 0) ? 0 : PogoFindSite(e, bit + 1);
            if (site == 0 || site->key == (unsigned)-1)
                continue;
            for (d = pg->first; d != 0; d = d->next) {
                PGINFO* cpg = CG_PG(cc);
                for (d2 = cpg->first; d2 != 0; d2 = d2->next)
                    if (d2->id == d->id + site->key)
                        break;
                if (d2 != 0) {
                    if (d2->rmdrCalls != 0) {
                        PogoPrepAddDataSet(cc, d2, (PGDS*)d2->rmdrCalls);
                        *(PGDS**)d2->rmdrCalls = PogoDataSetsFreeList;
                        PogoDataSetsFreeList = (PGDS*)d2->rmdrCalls;
                        d2->rmdrCalls = 0;
                    }
                    d2->maxStatic = cpg->staticInst;
                    SbvFreeList(d2->partial);
                }
            }
            {
                PGINFO* cpg = CG_PG(cc);
                for (d2 = cpg->first; d2 != 0; d2 = d2->next)
                    if (d2->id == CG_KEYPATH(cg) + site->key)
                        break;
                if (d2 != 0) {
                    if (d2->rmdrCalls != 0) {
                        PogoPrepAddDataSet(cc, d2, (PGDS*)d2->rmdrCalls);
                        *(PGDS**)d2->rmdrCalls = PogoDataSetsFreeList;
                        PogoDataSetsFreeList = (PGDS*)d2->rmdrCalls;
                        d2->rmdrCalls = 0;
                    }
                    d2->maxStatic = cpg->staticInst;
                    SbvFreeList(d2->partial);
                }
            }
        }
    }
}
