// c2.dll pogoprepass.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\pogoprepass.obj): the PGO pre-pass.
// Before the optimizer runs, reads each profiled function's PGD data (flow graph, per-arc counts, switch and value
// probes, call sites) into per-function data sets hung off the call-graph node (CGNODE + 0x5c), annotates the flow
// graph with counts, merges data sets along inline paths, computes the dynamic-instruction percentile of every
// function (/Speed vs /Size decision) and rewrites the PGD database (PogoPrepUpdateProfile).
// First draft (see pogoprepass.md): the functions follow the Ghidra decompilation closely; the PGO records have
// local field names (PGINFO, PGDS, PGN, ...) defined below.
#include "c2.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdarg.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4311 4312 4018 4101 4189 4700 4701 4703 4020 4028 4029 4098 4113 4054 4055 4056 4305 4306 4267 4996 4715 4313 4146 4003 4019 4129)
#define ICE_FILE C2_SRCDIR L"pogoprepass.c"

// raw field access for fields il.h does not name yet [il.h]
#define AT8(p, o)   (*(unsigned char*)((char*)(p) + (o)))
#define AT16(p, o)  (*(unsigned short*)((char*)(p) + (o)))
#define AT32(p, o)  (*(unsigned*)((char*)(p) + (o)))
#define ATP(p, o)   (*(void**)((char*)(p) + (o)))
#define AT64(p, o)  (*(i64*)((char*)(p) + (o)))

#pragma pack(push, 4)

// the 0x74 flag word is at +0x74; the struct above puts it at 0x78: keep the access by offset
#define PG_FLAGS(pg) AT16(pg, 0x74)

#pragma pack(pop)

// accessors for CGNODE fields il.h does not name (CGNODE is packed) [il.h]
#define CG_PG(cg)       ((PGINFO*)AT32(cg, 0x5c))
#define CG_FLAGS(cg)    AT32(cg, 0xb3)
#define CG_ENTRY(cg)    ((SSR_FUNC*)AT32(cg, 4))
#define CG_KEYPATH(cg)  AT32(cg, 0x86)   // data set key of this node's own copy
#define CG_PATHKEY2(cg) AT32(cg, 0x8a)
#define CG_STATICINL(cg) ((int)AT32(cg, 0x92))
#define CG_STATICADD(cg) ((int)AT32(cg, 0x9a))
#define CG_CALLERS(cg)  ((unsigned**)AT32(cg, 0x0c))

// a CGNODE of this module's own function: its entry's own cg, or the master's
#define CG_OWNED(cg, ent) ((cg) != 0 && (((SSR_FUNC*)AT32(cg, 4)) == (ent) || (PogoMasterFlag == 1 && AT32(ent, 0xac) == AT32(cg, 4))))
#define CG_OWNED2(ent, cg) ((cg) != 0 && ((ent) == AT32(cg, 4) || (PogoMasterFlag == 1 && AT32(ent, 0xac) == AT32(cg, 4))))

// FBV/SBV header allocation with LTCG's inlined FbvCreate / SbvCreate (kind 0x13) [bitvect.h]
__forceinline static FBV* FbvCreateInl13(unsigned nbits)
{
    FBV* v = (FBV*)rgbvFreeList[0x13];
    if (v) { rgbvFreeList[0x13] = *(SBV**)v; *(SBV**)v = 0; }
    else v = (FBV*)getmem(0x13, 8);
    ((unsigned*)v)[1] = (((unsigned*)v)[1] & 0xff) | (nbits << 8);
    v->bits = (unsigned __int64*)getmem(0x13, ((nbits + 63) >> 6) * 8);
    ((unsigned char*)v)[4] = 0x13;
    return v;
}
__forceinline static SBV* SbvCreateInl13(void)
{
    SBV* v = rgbvFreeList[0x13];
    if (v) { rgbvFreeList[0x13] = *(SBV**)v; *(SBV**)v = 0; }
    else v = (SBV*)getmem(0x13, 8);
    v->kind = 0x13;
    return v;
}

// value-info record allocation shared by the copy and the merge paths (PogoPrepCopyValueInfo, PogoPrepAddDataSetArcs)
__forceinline static VALUEINFO* PogoPrepNewValueInfo(void)
{
    VALUEINFO* vi = (VALUEINFO*)getmem(0x13, 0x50);
    vi->cs = (CALLSITE*)PogoCurCallSite;
    vi->type = 0x15;
    vi->cnt = (unsigned*)getmem(0x13, 4);
    if (PogoFlag == 2) {
        vi->vals = (i64**)getmem(0x13, 4);
        vi->cnts = (i64**)getmem(0x13, 4);
        vi->f1c = getmem(0x13, 8);
    }
    vi->cap = 4;
    return vi;
}

#define NOINL __pragma(inline_depth(0))
#define INL __pragma(inline_depth())

/* prototypes of this module [opt.h] */

// 0x10cb0590, 65 bytes
void __fastcall PogoPrepInit(void)
{
    unsigned n;
    PogoSimpleBase = (unsigned)PogoDbGetSimpleData();
    PogoValueBase = PogoDbGetValueData();
    n = AT32(PogoDbHdr, 0x3c);
    PogoNodes = (CGNODE**)getmem(0x13, n * 4);
    PogoNodeCount = 0;
}

// 0x10cb05e0, 1644 bytes: build the flow graph of the PGD's next function from its flow-graph records
FGRAPH* __fastcall PogoPrepReadFG(void)
{
    FGRAPH* g = (FGRAPH*)getmem(0x13, 0x34);
    BLOCK* b;
    BLOCK* entry;
    BLOCK* exit;
    PGDFGREC* r;
    unsigned maxId;
    GRNODE* n;

    g->g.first = 0; g->g.last = 0; g->g.post_first = 0; g->g.dfo_first = 0;
    g->g.heap = 0x13; g->g.node_size = 0x1a0; g->g.edge_size = 0x38;
    g->g.node_free = 0; g->g.edge_free = 0;
    // the entry and exit pseudo blocks
    entry = (BLOCK*)GrAddNode(&g->g);
    ((PGN*)(entry->spIn = (u32)getmem(0x13, 0x28)))->arcs = 0;
    ((PGN*)entry->spIn)->nInstr = 0; ((PGN*)entry->spIn)->nArcs = 0; ((PGN*)entry->spIn)->info = 0; ((PGN*)entry->spIn)->kind = 5;
    exit = (BLOCK*)GrAddNode(&g->g);
    exit->spIn = (u32)getmem(0x13, 0x28);
    ((PGN*)exit->spIn)->arcs = 0; ((PGN*)exit->spIn)->nInstr = 0; ((PGN*)exit->spIn)->nArcs = 0; ((PGN*)exit->spIn)->info = 0;
    ((PGN*)exit->spIn)->kind = 4;
    maxId = 0;
    for (r = (PGDFGREC*)PogoDbReadFlowGraph(0); r != 0; r = (PGDFGREC*)PogoDbReadFlowGraph(r)) {
        PGN* pg;
        PGARCREF* prev;
        unsigned i;
        // new block before the exit block
        b = (BLOCK*)g->g.node_free;
        if (b == 0)
            b = (BLOCK*)getmem(g->g.heap, g->g.node_size);
        else {
            g->g.node_free = b->n.next;
            memset(b, 0, g->g.node_size);
        }
        b->n.next = &exit->n;
        b->n.prev = exit->n.prev;
        if (exit->n.prev == 0) g->g.first = &b->n; else exit->n.prev->next = &b->n;
        exit->n.prev = &b->n;
        pg = (PGN*)getmem(0x13, 0x28);
        b->spIn = (u32)pg;
        b->number = r->id;
        if (maxId < r->id) maxId = r->id;
        pg->nInstr = r->nInstr;
        pg->nArcs = r->nArcs;
        pg->kind = r->kind;
        switch (r->kind) {
        case 0: {       // conditional branch: PROBEINFO of the branch, one successor edge
            PROBEINFO* pi = (PROBEINFO*)getmem(0x13, 0x50);
            GREDGE* e;
            pi->cs = (CALLSITE*)PogoCurCallSite;
            pi->type = 0x13;
            AT32(pi, 0x10) = r->u2c.f2c;
            pi->id = r->info;
            pi->b14 = r->u28.b;
            pi->fl16 = (unsigned short)(((r->flags << 11) ^ pi->fl16) & 0x800) ^ pi->fl16;
            pg->info = pi;
            e = (GREDGE*)getmem(0x13, 0x38);
            e->dst = (GRNODE*)r->target;
            e->next_succ = b->n.succs;
            b->n.succs = e;
            break;
        }
        case 1: {
            GREDGE* e = (GREDGE*)getmem(0x13, 0x38);
            e->dst = (GRNODE*)r->target;
            e->next_succ = b->n.succs;
            b->n.succs = e;
            break;
        }
        case 3:
            pg->kind = 2;
            // fall through
        case 2: {       // switch
            VALUEINFO* vi = (VALUEINFO*)getmem(0x13, 0x50);
            unsigned k;
            PGCASE* prevc = 0;
            vi->cs = (CALLSITE*)PogoCurCallSite;
            vi->type = 0x15;
            vi->cnt = (unsigned*)getmem(0x13, 4);
            if (PogoFlag == 2) {
                vi->vals = (i64**)getmem(0x13, 4);
                vi->cnts = (i64**)getmem(0x13, 4);
                vi->f1c = getmem(0x13, 8);
            }
            vi->cap = 4;
            pg->info = vi;
            vi->id = (unsigned short)r->info;
            vi->cap = 2;
            vi->f24 = ((r->flags ^ vi->f24) & 1) ^ vi->f24;
            pg->target = (BLOCK*)r->target;
            if (r->target != (unsigned)-1) {
                GREDGE* e = (GREDGE*)getmem(0x13, 0x38);
                e->dst = (GRNODE*)r->target;
                e->next_succ = b->n.succs;
                b->n.succs = e;
            }
            pg->cases = 0;
            for (k = 0; k < r->u28.ncases; k++) {
                PGCASE* c = (PGCASE*)getmem(0x13, 0x18);
                c->value = r->u2c.cases[k].value;
                c->target = (BLOCK*)r->u2c.cases[k].target;
                if (r->u2c.cases[k].target != (unsigned)-1) {
                    GREDGE* e = (GREDGE*)getmem(0x13, 0x38);
                    e->dst = (GRNODE*)r->u2c.cases[k].target;
                    e->next_succ = b->n.succs;
                    b->n.succs = e;
                }
                if (prevc) prevc->next = c; else pg->cases = c;
                prevc = c;
            }
            break;
        }
        default:
            break;
        }
        // the block's call / probe records
        prev = 0;
        if (pg->nArcs == 0)
            pg->arcs = 0;
        else {
            for (i = 0; i < pg->nArcs; i++) {
                PGARCREF* ref = (PGARCREF*)getmem(0x13, 0x10);
                PROBEINFO* ai;
                if (prev) prev->next = ref; else pg->arcs = ref;
                ai = (PROBEINFO*)getmem(0x13, 0x50);
                ai->cs = (CALLSITE*)PogoCurCallSite;
                ai->type = 0x12;
                ai->id = r->arcs[i].id;
                AT32(ai, 0x10) = r->arcs[i].id2;
                ref->sym = (SSR*)r->arcs[i].sym;
                AT32(ai, 0x14) = r->arcs[i].hasValue;
                ref->info = ai;
                if (r->arcs[i].hasValue != 0) {
                    VALUEINFO* vi = (VALUEINFO*)getmem(0x13, 0x50);
                    vi->cs = (CALLSITE*)PogoCurCallSite;
                    vi->type = 0x15;
                    vi->cnt = (unsigned*)getmem(0x13, 4);
                    if (PogoFlag == 2) {
                        vi->vals = (i64**)getmem(0x13, 4);
                        vi->cnts = (i64**)getmem(0x13, 4);
                        vi->f1c = getmem(0x13, 8);
                    }
                    vi->cap = 4;
                    AT32(ai, 0x18) = (unsigned)vi;
                    vi->id = AT32(ai, 0x14);
                }
                if ((int)ref->sym == -1)
                    ref->flags |= 1;
                prev = ref;
            }
            prev->next = 0;
        }
    }
    // resolve the numbers into blocks and turn the edge records into real edges
    for (b = (BLOCK*)g->g.first; b != 0; b = (BLOCK*)b->n.next) {
        PGN* pg;
        GREDGE* e;
        GRNODE* dst;
        if (b->n.succs != 0) {
            GREDGE* list = b->n.succs;
            b->n.succs = 0;
            for (e = list; e != 0; e = e->next_succ) {
                GREDGE* ne;
                for (dst = g->g.first; dst != 0; dst = dst->next)
                    if (((BLOCK*)dst)->number == (int)(unsigned)e->dst) break;
                ne = g->g.edge_free;
                if (ne == 0)
                    ne = (GREDGE*)getmem(g->g.heap, g->g.edge_size);
                else
                    g->g.edge_free = ne->next_succ;
                ne->next_succ = b->n.succs;
                ne->next_pred = dst->preds;
                ne->src = &b->n;
                ne->dst = dst;
                b->n.succs = ne;
                dst->preds = ne;
            }
        }
        pg = (PGN*)b->spIn;
        switch (pg->kind) {
        case 0: case 5: case 6:
            if (b->n.next != 0) {
                GREDGE* ne = g->g.edge_free;
                if (ne == 0)
                    ne = (GREDGE*)getmem(g->g.heap, g->g.edge_size);
                else
                    g->g.edge_free = ne->next_succ;
                ne->next_succ = b->n.succs;
                ne->next_pred = b->n.next->preds;
                ne->src = &b->n;
                ne->dst = b->n.next;
                b->n.succs = ne;
                b->n.next->preds = ne;
            }
            break;
        case 2: {
            PGCASE* c;
            if ((int)(unsigned)pg->target == -1)
                pg->target = 0;
            else {
                for (dst = g->g.first; dst != 0; dst = dst->next)
                    if (((BLOCK*)dst)->number == (int)(unsigned)pg->target) break;
                pg->target = (BLOCK*)dst;
            }
            for (c = pg->cases; c != 0; c = c->next) {
                if ((int)(unsigned)c->target == -1)
                    c->target = 0;
                else {
                    for (dst = g->g.first; dst != 0; dst = dst->next)
                        if (((BLOCK*)dst)->number == (int)(unsigned)c->target) break;
                    c->target = (BLOCK*)dst;
                }
            }
            break;
        }
        case 4:
            if (b != exit) {
                GREDGE* ne = g->g.edge_free;
                if (ne == 0)
                    ne = (GREDGE*)getmem(g->g.heap, g->g.edge_size);
                else
                    g->g.edge_free = ne->next_succ;
                ne->next_succ = b->n.succs;
                ne->next_pred = exit->n.preds;
                ne->src = &b->n;
                ne->dst = &exit->n;
                b->n.succs = ne;
                exit->n.preds = ne;
                pg->kind = (exit == (BLOCK*)b->n.next) * 4 + 1;
            }
            break;
        }
    }
    return g;
}

// 0x10cb0c50, 1856 bytes: read this function's data sets from the PGD and annotate its flow graph
void __fastcall PogoPrepReadDataSets(FUNC* f)
{
    SSR_FUNC* ent = f->entry;
    CGNODE* cg = ent->cg;
    PGINFO* pg = CG_PG(cg);
    FGRAPH* fg;
    unsigned* rec;
    unsigned* info;
    SSR* sym;
    CGNODE* cg2;

    if ((CG_FLAGS(cg) & 0x20000) != 0) {
        if (pg->rank != 0) {
            PogoNodeCount--;
            PogoNodes[PogoNodeCount] = 0;
        }
        pg->rank = (unsigned)-1;
        PogoPrepDeleteLayoutArcs(cg);
        return;
    }
    if ((CG_FLAGS(cg) & 0x4000) == 0) {
        PogoPrepInconsistencyAbort(f);
        return;
    }
    if (PogoPrepLookupFG(ent, &fg, (void**)&rec, (void**)&info) == 0) {
        for (;;) {
            void* it;
            PogoCurFuncRec = (unsigned*)PogoDbReadFunction(PogoCurFuncRec);
            if (PogoCurFuncRec != 0) {
                unsigned key = PogoCurFuncRec[0xd];
                sym = (SSR*)PogoSymHash[((key - PogoDbGetSymbolHashPrime()) & ~3u) / 4];
                if (sym != 0 && (AT32(sym, 0x37) & 0x4000) != 0 && (cg2 = ((SSR_FUNC*)sym)->cg) != 0 &&
                    ((~(CG_FLAGS(cg2) >> 0x11)) & 1) != 0) {
                    PG_FLAGS(CG_PG(cg2));      // (touch only)
                    CG_PG(cg2)->lastFG = PogoDbGetLastFG();
                    CG_PG(cg2)->funcRec = PogoCurFuncRec;
                    if ((SSR_FUNC*)sym == ent) {
                        fg = PogoPrepReadFG();
                        info = (unsigned*)PogoDbReadFlowGraphInfo();
                        rec = PogoCurFuncRec;
                        break;
                    }
                }
            }
            it = 0;
            do it = PogoDbReadFlowGraph(it); while (it != 0);
            PogoDbReadFlowGraphInfo();
        }
    }
    pg->fg = fg;
    pg->simple = (unsigned*)(rec[10] + PogoSimpleBase);
    if ((AT8(rec, 0x14) & 1) == 0)
        pg->nProbes = AT16(rec, 8);
    else
        pg->nProbes = AT16(rec, 0x3c);
    pg->nVProbes = AT16(rec, 0xc);
    CG_FLAGS(cg) ^= ((AT16(rec, 0x14) << 5) ^ CG_FLAGS(cg)) & 0x40;
    CG_FLAGS(cg) ^= ((AT16(rec, 0x14) << 5) ^ CG_FLAGS(cg)) & 0x80;
    if (BottomOpt != 0) {
        SSR_FUNC* e2 = ent;
        if (ent->cg != 0 && CG_OWNED2((unsigned)ent, ent->cg))
            CG_FLAGS(ent->cg) ^= ((AT8(rec, 0x14) >> 3) ^ CG_FLAGS(ent->cg)) & 1;
        if (ent->cg != 0 && CG_OWNED2((unsigned)ent, ent->cg) && (CG_FLAGS(ent->cg) & 1) != 0)
            AT32(ent->cg, 0x3c) = (unsigned)SbvCreate(0);
        if (BottomOpt != 0) {
            if (ent->cg != 0 && CG_OWNED2((unsigned)ent, ent->cg))
                CG_FLAGS(ent->cg) ^= ((AT8(rec, 0x14) >> 3) ^ CG_FLAGS(ent->cg)) & 2;
            if (ent->cg != 0 && CG_OWNED2((unsigned)ent, ent->cg) && ((CG_FLAGS(ent->cg) >> 1) & 1) != 0)
                AT32(ent->cg, 0x40) = (unsigned)SbvCreate(0);
        }
    }
    pg->f40 = *(i64*)info;
    pg->rank = PogoNodeCount;
    PogoNodes[PogoNodeCount] = cg;
    PogoNodeCount++;
    PogoPrepStaticInfo(cg, fg);
    PG_FLAGS(pg) ^= (unsigned short)((((f->flags & 0x140000) != 0) * 4) ^ PG_FLAGS(pg)) & 4;
    {   // the original scans the entry block's tuples for opcode 0x18; the result is unused
        TUPLE* t = ((BLOCK*)f->fg->g.first)->first->u.h.next;
        while (t != 0 && t->u.h.kind != 0x18) t = t->u.h.next;
    }
    PG_FLAGS(pg) ^= (unsigned short)((EntryHasReturnUDT(ent) != 0) * 8 ^ PG_FLAGS(pg)) & 8;
    PG_FLAGS(pg) ^= (unsigned short)(((f->flags >> 1) ^ PG_FLAGS(pg)) & 1);
    PG_FLAGS(pg) ^= (unsigned short)(((f->flags >> 2) * 2 ^ PG_FLAGS(pg)) & 2);
    if ((~(f->flags2 >> 0xb) & 1) == 0) {
        if (BottomOpt != 0) {
            SSR_FUNC* e = (SSR_FUNC*)cg->entry;
            if (e->cg != 0 && CG_OWNED2((unsigned)e, e->cg))
                CG_FLAGS(e->cg) &= 0xfffffbff;
        }
    } else {
        PogoAnnotateTuples(f);
        FgBuildFlowGraphMinimal(f);
        FgNumberBlocksHelper(f->fg, (SSR*)ent, 1);
        if (pg->nCalls != 0)
            PogoPrepAnalyzeCallSites(f);
        FgNumberBlocksHelper(fg, (SSR*)ent, 1);
        FgFindDominatorsGraph(fg);
        FgFindDominatedGraph(fg);
        LgFindReachableGraph(fg);
        {
            unsigned short nprobes = AT16(rec, 10), nvprobes = AT16(rec, 0xe);
            ((CALLSITE*)PogoCurCallSite)->probes = nprobes;
            ((CALLSITE*)PogoCurCallSite)->vprobes = nvprobes;
            PogoFgPrepForAnnotation((FUNC*)(unsigned)nprobes, (int)nvprobes);
        }
        if ((rec[5] & 1) == 0) {
            if (BottomOpt != 0) {
                SSR_FUNC* e = (SSR_FUNC*)cg->entry;
                if (e->cg != 0 && CG_OWNED2((unsigned)e, e->cg))
                    CG_FLAGS(e->cg) &= 0xfffffbff;
            }
            if (PogoReadSimpleProbes() == 0 || PogoPrepReadValueCounts(fg) == 0) {
                PogoPrepInconsistencyAbort(f);
                return;
            }
            PogoReadPBI();
            {
                i64 total;
                if (PogoGetProfileCount(0, &total) != 0) {
                    ((BLOCK*)fg->g.first)->has_count = 1;
                    if (PogoPrepPostRead(fg) == 0) {
                        PogoPrepInconsistencyAbort(f);
                        return;
                    }
                    PogoPrepAnnotateFlowGraph(fg);
                    pg->main = PogoPrepAllocateDataSet(cg, (unsigned)-1);
                    PogoPrepAnnotateDataSet(ent, pg->main, fg);
                }
            }
            PogoInlineTryDirectSubstParams(f);
        } else {
            BLOCK* b;
            PGDS* ds;
            pg->main = PogoPrepAllocateDataSet(cg, 0xffffffff);
            PogoPrepClearPGDDataSet(cg, pg->main);
            PogoDataSetPtr = (unsigned*)PogoDbReadDataSet(0);
            while (PogoDataSetPtr != 0) {
                unsigned* cur = PogoDataSetPtr;
                if ((*cur & 0x3fffffff) != 0 && (int)*cur >= 0) {
                    CALLSITE* cs;
                    if (PogoReadSimpleProbes() == 0 || PogoPrepReadValueCounts(fg) == 0) {
                        PogoPrepInconsistencyAbort(f);
                        return;
                    }
                    PogoReadPBI();
                    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
                        PGARCREF* a;
                        b->has_count = 0;
                        for (a = ((PGN*)b->spIn)->arcs; a != 0; a = a->next)
                            AT8(a->info, 0x20) = 0;
                    }
                    cs = (CALLSITE*)PogoCurCallSite;
                    if (((unsigned)cs->counts[0] & (unsigned)(cs->counts[0] >> 32)) != 0xffffffff) {
                        AT32(fg->g.first, 400) = (unsigned)cs->counts[0];
                        AT32(fg->g.first, 0x194) = (unsigned)(cs->counts[0] >> 32);
                        ((BLOCK*)fg->g.first)->has_count = 1;
                        if (PogoPrepPostRead(fg) == 0) {
                            PogoPrepInconsistencyAbort(f);
                            return;
                        }
                        PogoPrepAnnotateFlowGraph(fg);
                        ds = PogoPrepAllocateDataSet(cg, cur[0] & 0x3fffffff);
                        PogoPrepAnnotateDataSet(ent, ds, fg);
                        ds->probes = (unsigned*)(cur[1] + PogoSimpleBase);
                        if (BottomOpt != 0) {
                            SSR_FUNC* e = (SSR_FUNC*)cg->entry;
                            if (e->cg != 0 && CG_OWNED2((unsigned)e, e->cg) && ((CG_FLAGS(e->cg) >> 10) & 1) != 0 &&
                                PogoInlineFindPartialInlinee(f, ds) == 0)
                                SbvFreeList(0);
                        }
                    }
                }
                PogoDataSetPtr = (unsigned*)PogoDbReadDataSet(cur);
            }
            FgFreeDomInfoGraph(fg);
            LgFreeReachInfoGraph(fg);
            PogoDataSetPtr = 0;
            PogoInlineTryDirectSubstParams(f);
        }
    }
    freelst(&Pools[7]);
    DAT_10d0ed44[0] = 0; DAT_10d0ed44[2] = 0; DAT_10d0ed44[1] = 0; DAT_10d0ed44[4] = 0; DAT_10d0ed44[3] = 0;
    WvmDat10d0d4cc = 0; WvmDat10d0d53c = 0; WvmDat10d0d5ac = 0;
}

// 0x10cb1390, 75 bytes
void __fastcall PogoPrepInconsistencyAbort(FUNC* f)
{
    CGNODE* cg = f->entry->cg;
    if (CG_PG(cg)->rank != 0) {
        PogoNodeCount--;
        PogoNodes[PogoNodeCount] = 0;
    }
    CG_PG(cg)->rank = (unsigned)-1;
    NOINL
    PogoPrepDeleteLayoutArcs(cg);
    INL
    CG_FLAGS(cg) &= 0xffffbfff;
}

// 0x10cb13e0, 48 bytes
__declspec(noinline) int __fastcall PogoPrepPostRead(FGRAPH* fg)
{
    PogoHaveCounts = 1;
    if (FPogoHasSwitch != 0) {
        if (PogoPrepMassageSwitchInfo(fg) == 0)
            return 0;
    }
    return PogoPrepCombineZeroTripCounts(fg) != 0;
}

// 0x10cb1410, 101 bytes
int __fastcall PogoPrepLookupFG(SSR_FUNC* sym, FGRAPH** fg, void** rec, void** info)
{
    CGNODE* cg = sym->cg;
    void* last;
    if (CG_PG(cg)->funcRec == 0)
        return 0;
    last = PogoDbGetLastFG();
    PogoDbSetLastFG(CG_PG(cg)->lastFG);
    *rec = CG_PG(cg)->funcRec;
    *fg = PogoPrepReadFG();
    *info = PogoDbReadFlowGraphInfo();
    PogoDbSetLastFG(last);
    return 1;
}

// 0x10cb1480, 957 bytes: find the call sites of the function that inlining may take; mark the rest dead
void __fastcall PogoPrepAnalyzeCallSites(FUNC* f)
{
    int tryDepth = 0;           // EH / SEH nesting while walking
    int sehDepth = 0;
    CGNODE* cg = f->entry->cg;
    PGINFO* pg = CG_PG(cg);
    BLOCK* b;
    NoCodeGenPass = 0;
    FgBuildFlowGraphMinimal(f);
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    FgNumberArcs(f);
    FgFindDominatorsGraph(f->fg);
    LgBuildLoopGraphMinimal(f, 0);   // the original passes 0 (ebx) as the landing-pad flag
    FgNumberBlocksHelper(f->fg, (SSR*)f->entry, 1);
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        int insPtFlag = 0;
        for (t = b->first; t != b->end; t = t->u.h.next) {
            if (t->u.h.kind == 0xf) {                  // call
                unsigned id = AT32(AT32(t, 0x20), 0x10);
                if (id != 0 && id <= pg->nCalls) {
                    unsigned fl;
                    SSR_FUNC* callee;
                    unsigned tgt = AT32(t, 0x28);
                    if (AT8(tgt, 8) == 4)
                        callee = (SSR_FUNC*)AT32(tgt, 0x18);
                    else if (((1 << (AT8(tgt, 8) & 0x1f)) & 0x1e) == 0 ||
                             (callee = *(SSR_FUNC**)(*(unsigned*)(AT32(tgt, 0x18) + 8)), callee == 0) ||
                             (AT32(callee, 0x37) & 0x400) == 0)
                        goto next;
                    if (callee != 0 && AT8(callee, 0x30) == 4 && (AT32(callee, 0x37) & 0x4000) != 0 &&
                        (AT8(callee, 0xb0) & 0x80) == 0) {
                        CGNODE* ccg = callee->cg;
                        fl = 0;
                        if ((f->flags & 4) != 0) fl = 0x10;
                        if (AT16(b, 0x17e) != 0) fl |= 2;
                        if (tryDepth != 0) fl |= 4;
                        if (sehDepth != 0) fl |= 8;
                        if (InlCallTupleIsCandidate(t, f, (f->entry->flags >> 12) & 1, 0, 0) != 0 &&
                            GetCandidateInsertionPoint(t, f, &insPtFlag) != 0) {
                            int r = InlCheckInlineeAttribs(callee, 0, AT8(ccg, 0x71) & 1, insPtFlag, AT8(CG_PG(ccg), 0x74) & 1, fl);
                            if (r != 0) {
                                unsigned short pf = PG_FLAGS(CG_PG(ccg));
                                if ((((pf >> 2) & 1) == 0 ||
                                     InlCheckInlineeAttribsPostCanon(f, t, 0, (pf >> 3) & 1) != 0) &&
                                    InlBadCandidate((CGNODE*)t, (TUPLE*)cg, AT16(b, 0x17e) != 0, 0) == 0) {
                                    if (AT16(b, 0x17e) != 0) {
                                        if (pg->inl20 == 0) pg->inl20 = FbvCreate(0x13, pg->nCalls);
                                        FbvSetBit(id - 1, pg->inl20);
                                    }
                                    if (tryDepth != 0) {
                                        if (pg->inl24 == 0) pg->inl24 = FbvCreate(0x13, pg->nCalls);
                                        FbvSetBit(id - 1, pg->inl24);
                                    }
                                    if (sehDepth != 0) {
                                        if (pg->inl28 == 0) pg->inl28 = FbvCreate(0x13, pg->nCalls);
                                        FbvSetBit(id - 1, pg->inl28);
                                    }
                                    goto next;
                                }
                            }
                        }
                        // not inlinable: mark the call site in the dead-call set
                        {
                            unsigned long long* w = (unsigned long long*)((char*)pg->deadCalls->bits + ((id - 1) >> 6) * 8);
                            *w |= BIT_masks[(id - 1) & 0x3f];
                        }
                    }
                }
            } else if (t->u.h.kind == 0x15) {          // EH / SEH marker
                int op = t->u.h.opcode;
                switch (op) {
                case 0x2d1: case 0x2d5:
                case_enter:
                    tryDepth++;
                    if (op == 0x2d1) sehDepth++;
                    break;
                case 0x2d2: case 0x2d7: case 0x2e1:
                    tryDepth--;
                    if (op == 0x2d2) sehDepth--;
                    break;
                case 0x2e0:
                    if (*(int*)AT32(t, 0x30) == *(int*)(AT32(AT32(t, 0x30), 0xc) + 0x20))
                        goto case_enter;
                    break;
                }
            }
next:       ;
        }
    }
    NoCodeGenPass = 1;
}

// 0x10cb1840, 397 bytes: static instruction count of the live part of a data set (re-reads its counts)
void __fastcall PogoPrepComputeStaticLiveInstDS(CGNODE* cg, PGDS* ds)
{
    SSR_FUNC* ent;
    PGINFO* pg;
    FGRAPH* fg;
    BLOCK* b;
    void* savedRec;
    int savedSwitch;
    if (ds->liveStatic != -1)
        return;
    if (ds->count == 0) {
        ds->liveStatic = 0;
        return;
    }
    ent = CG_ENTRY(cg);
    pg = CG_PG(cg);
    if ((AT32(ent, 0xb0) & 0x60) == 0x20) {
        ds->liveStatic = pg->staticInst;
        return;
    }
    savedRec = pg->funcRec;
    savedSwitch = FPogoHasSwitch;
    FPogoHasSwitch = 0;
    PogoDbOpenFunction(savedRec);
    Entry = ent;
    fg = pg->fg;
    FgNumberBlocksHelper(fg, (SSR*)Entry, 1);
    PogoFgPrepForAnnotation(0, 0);   // the callee ignores its arguments; no explicit setup in the original
    ((CALLSITE*)PogoCurCallSite)->probes = AT16(savedRec, 10);
    ((CALLSITE*)PogoCurCallSite)->vprobes = AT16(savedRec, 0xe);
    PogoFuncRec = (unsigned char*)savedRec;
    memset(((CALLSITE*)PogoCurCallSite)->table, 0, ((CALLSITE*)PogoCurCallSite)->tabsize * 4);
    if (ds->probes == 0)
        PogoDat10d06988 = 0;
    else
        PogoDat10d06988 = (int)ds->probes - PogoSimpleBase;
    if (PogoReadSimpleProbes() != 0 && PogoPrepReadValueCounts(fg) != 0)
        PogoReadPBI();
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        GREDGE* a;
        b->has_count = 0;
        for (a = b->n.succs; a != 0; a = a->next_succ)
            ((ARC*)a)->count_valid = 0;
    }
    PogoDat10d06988 = 0;
    {
        CALLSITE* cs = (CALLSITE*)PogoCurCallSite;
        unsigned lo = (unsigned)cs->counts[0], hi = (unsigned)(cs->counts[0] >> 32);
        if ((lo & hi) != 0xffffffff) {
            AT32(fg->g.first, 400) = lo;
            AT32(fg->g.first, 0x194) = hi;
        }
    }
    ((BLOCK*)fg->g.first)->has_count = 1;
    PogoPrepPostRead(fg);
    PogoPrepAnnotateFlowGraph(fg);
    PogoDbCloseFunction();
    ds->liveStatic = 0;
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        if (b->count != 0)
            ds->liveStatic += ((PGN*)b->spIn)->nInstr;
    }
    FPogoHasSwitch = savedSwitch;
}

// 0x10cb19d0, 294 bytes: distribute the switch counts read from the PGD over the case list
int __fastcall PogoPrepMassageSwitchInfo(FGRAPH* fg)
{
    BLOCK* b;
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        PGN* pg = (PGN*)b->spIn;
        if (pg->kind == 2) {
            VALUEINFO* vi = (VALUEINFO*)pg->info;
            PGCASE* c = pg->cases;
            unsigned i = 0;
            int idx = 1;
            i64 rest = 0;
            for (; c != 0; c = c->next) {
                AT64(c, 8) = 0;
            }
            c = pg->cases;
            if (*vi->cnt != 0) {
                do {
                    unsigned key = ((unsigned*)*vi->vals)[i * 2];
                    if ((key & 1) == 0) {
                        unsigned want;
                        for (want = idx * 2; ((unsigned*)*vi->vals)[i * 2 + 1] != 0 || want < key; want += 2) {
                            if (c == 0)
                                return 0;
                            idx++;
                            c = c->next;
                        }
                        {
                            i64 cnt = ((i64*)*vi->cnts)[i];
                            if (c->target == 0)
                                rest += cnt;
                            else
                                AT64(c, 8) = cnt;
                        }
                    } else
                        rest += ((i64*)*vi->cnts)[i];
                    i++;
                } while (i < *vi->cnt);
            }
            AT64(vi, 0x30) = rest;
        }
    }
    return 1;
}

// 0x10cb1b00, 476 bytes: fold the zero-trip-test counts into the loop branch and call counts
int __fastcall PogoPrepCombineZeroTripCounts(FGRAPH* fg)
{
    BLOCK* b;
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        PGN* pg = (PGN*)b->spIn;
        PROBEINFO* pi;
        POGOBR* br;
        if (pg->kind == 0 && (pi = (PROBEINFO*)pg->info) != 0 && AT32(pi, 0x10) == 0 && AT8(pi, 0x14) == 0 &&
            (br = PogoLookupBranchInfoFromData(pi->cs, pi->id, AT8(pi, 0x14), AT32(pi, 0x10))) != 0 && br->f14 != 0) {
            PGARCREF* a;
            i64 z, c;
            if (PogoGetZTripBranchInfoCount(pi, 0, &z) != 0) {
                if (PogoGetBranchInfoCount(pi, 0, &c) == 0)
                    return 0;
                PogoSetBranchInfoCount(pi, 0, z + c);
            }
            if (PogoGetZTripBranchInfoCount(pi, 1, &z) != 0) {
                if (PogoGetBranchInfoCount(pi, 1, &c) == 0)
                    return 0;
                PogoSetBranchInfoCount(pi, 1, z + c);
            }
            for (a = pg->arcs; a != 0; a = a->next) {
                PROBEINFO* ai = a->info;
                if (ai != 0) {
                    CALLSITE* cs = (CALLSITE*)PogoCurCallSite;
                    AT8(ai, 0x49) ^= (((cs->ids[ai->id] >> 0x1d) * 2) ^ AT8(ai, 0x49)) & 2;
                    if ((AT8(ai, 0x49) & 2) != 0) {
                        if (PogoGetZTripCallInfoCount(ai, 0, &z) == 0)
                            return 0;
                        if (PogoGetCallInfoCount(ai, 0, &c) == 0)
                            return 0;
                        PogoSetCallInfoCount(ai, 0, z + c);
                        if (PogoGetZTripCallInfoCount(ai, 1, &z) == 0)
                            return 0;
                        if (PogoGetCallInfoCount(ai, 1, &c) == 0)
                            return 0;
                        PogoSetCallInfoCount(ai, 1, z + c);
                    }
                }
            }
        }
    }
    return 1;
}

// 0x10cb1ce0, 591 bytes: static instruction, call-site and switch-slot totals of the read flow graph
void __fastcall PogoPrepStaticInfo(CGNODE* cg, FGRAPH* fg)
{
    PGINFO* volatile pg = CG_PG(cg);
    BLOCK* b;
    unsigned inst = 0;
    unsigned maxCall = 0;
    unsigned nSw = 0;
    unsigned lastCalls;
    unsigned sw = 0;
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        PGARCREF* a;
        for (a = ((PGN*)b->spIn)->arcs; a != 0; a = a->next) {
            unsigned id = AT32(a->info, 0x10);
            if (id != 0xffffffff && id > maxCall)
                maxCall = id;
        }
        inst += ((PGN*)b->spIn)->nInstr;
        if (((PGN*)b->spIn)->kind == 0) {
            if ((((PROBEINFO*)((PGN*)b->spIn)->info)->fl16 & 0x800) != 0) nSw++;
        } else if (((PGN*)b->spIn)->kind == 2) {
            if ((AT8(((PGN*)b->spIn)->info, 0x24) & 1) != 0) nSw++;
        }
    }
    pg->nSw = nSw;
    if (nSw == 0)
        pg->sw = 0;
    else
        pg->sw = (unsigned*)getmem(0x13, nSw * 8);
    lastCalls = maxCall;
    if ((~(AT32(CG_ENTRY(cg), 0xb0) >> 0xb) & 1) == 0) {
        maxCall = 0;
        lastCalls = 0;
    }
    pg->nCalls = lastCalls;
    if (lastCalls != 0) {
        pg->callees = (CGNODE**)getmem(0x13, lastCalls * 4);
        pg->deadCalls = FbvCreateInl13(lastCalls);
    }
    if ((nSw != 0 || lastCalls != 0) && (b = (BLOCK*)fg->g.first) != 0) {
        for (; b != 0; b = (BLOCK*)b->n.next) {
            PGN* n = (PGN*)b->spIn;
            if (lastCalls != 0) {
                PGARCREF* a;
                for (a = n->arcs; a != 0; a = a->next) {
                    if ((a->flags & 1) == 0) {
                        unsigned id = AT32(a->info, 0x10);
                        if (a->sym != 0) {
                            SSR* s = (SSR*)PogoSymHash[(((unsigned)a->sym - PogoDbGetSymbolHashPrime()) & ~3u) / 4];
                            if (s != 0)
                                pg->callees[id - 1] = (CGNODE*)s;
                        }
                    }
                }
            }
            if (n->kind == 0) {
                PROBEINFO* pi = (PROBEINFO*)n->info;
                if ((pi->fl16 & 0x800) != 0) {
                    pg->sw[sw] = pi->id;
                    pg->sw[sw + 1] = AT8(pi, 0x14);
                    sw += 2;
                }
            } else if (n->kind == 2 && (AT8(n->info, 0x24) & 1) != 0) {
                pg->sw[sw] = ((VALUEINFO*)n->info)->id;
                pg->sw[sw + 1] = 0xffffffff;
                sw += 2;
            }
        }
    }
    PogoTotalStatic += (i64)inst;
    pg->staticInst = inst;
}

// 0x10cb1f30, 644 bytes: total the dynamic instructions per function, sort, and assign percentiles
void __fastcall PogoPrepDynamicInfo(void)
{
    unsigned i, n;
    i64 total, run;
    double dTotal;
    PogoPrepOptimization();
    PogoInlinePruneBadPICallSites();
    for (i = 0; i < PogoNodeCount; i++) {
        CGNODE* cg = PogoNodes[i];
        PGDS* ds;
        i64 hot;
        if (CG_PG(cg)->main != 0)
            PogoPrepDynamicInfoDataSet(cg, CG_PG(cg)->main);
        hot = 0;
        for (ds = CG_PG(cg)->first; ds != 0; ds = ds->next) {
            PogoPrepDynamicInfoDataSet(cg, ds);
            if ((CG_FLAGS(cg) & 0x400) != 0 && ds->partial->head != 0)
                hot += ds->count;
        }
        if ((CG_FLAGS(cg) & 0x400) != 0) {
            if (hot != 0 && hot >= (CG_PG(cg)->count * 9) / 10)
                continue;
            PogoInlineUndoPartialInlinee(CG_ENTRY(cg));
        }
    }
    total = 0;
    PogoTotalDyn = 0;
    for (i = 0; i < PogoNodeCount; i++)
        total += CG_PG(PogoNodes[i])->liveDyn;
    PogoTotalDyn = (i64)total;
    if (total != 0) {
        qsort(PogoNodes, PogoNodeCount, 4, FCmpNodeDynInstr);
        dTotal = (double)PogoTotalDyn;
        run = 0;
        for (i = 0; i < PogoNodeCount; i++) {
            PGINFO* pg = CG_PG(PogoNodes[i]);
            pg->rank = i;
            pg->pct = ((double)run * 100.0) / dTotal;
            run += pg->liveDyn;
        }
    }
}

// 0x10cb21c0, 343 bytes: add a data set's counts to the function's totals and to its callees'
void __fastcall PogoPrepDynamicInfoDataSet(CGNODE* cg, PGDS* ds)
{
    unsigned i;
    CG_PG(cg)->liveDyn += ds->liveDyn;
    CG_PG(cg)->count += ds->count;
    for (i = 0; i < CG_PG(cg)->nCalls; i++) {
        CGNODE* callee = CG_PG(cg)->callees[i];
        if (callee != 0 && (CG_FLAGS(((SSR_FUNC*)callee)->cg) & 0x20000) == 0 &&
            (~(AT32(callee, 0xb0) >> 0xb) & 1) == 0 && i < CG_PG(CG_ENTRY(ds->cg)->cg)->nCalls) {
            i64 c = ds->callCounts[i];
            if (c != 0) {
                PGINFO* cp = CG_PG(((SSR_FUNC*)callee)->cg);
                cp->count += c;
                cp->liveDyn += c * (i64)cp->staticInst;
            }
        }
    }
    if (ds->values != 0) {
        VALUEINFO* vi = ds->values;
        for (i = 0; i < *vi->cnt; i++) {
            i64 key = ((i64*)*vi->vals)[i];
            if (key != 0) {
                SSR_FUNC* s = (SSR_FUNC*)PogoGetVCallSymbol((int)key - 1);
                if (s != 0 && (CG_FLAGS(s->cg) & 0x20000) == 0 && (~(AT32(s, 0xb0) >> 0xb) & 1) == 0) {
                    i64 c = ((i64*)*vi->cnts)[i];
                    PGINFO* cp = CG_PG(s->cg);
                    cp->count += c;
                    cp->liveDyn += c * (i64)cp->staticInst;
                }
            }
        }
    }
}

// 0x10cb2320, 52 bytes
void __fastcall PogoPrepDeleteLayoutArcs(CGNODE* cg)
{
    void* layout = CG_PG(cg)->layout;
    if (layout != 0) {
        PGARCREF* a = *(PGARCREF**)((char*)layout + 0xc);
        while (a != 0) {
            PGARCREF* nx = (PGARCREF*)AT32(a, 0x14);
            PogoLayoutUnlinkArc(a);
            *(PGARCREF**)a = PogoLayoutArcFree;
            PogoLayoutArcFree = a;
            a = nx;
        }
    }
}

// 0x10cb2360, 468 bytes: release the bottom-up sets of every call-graph node and combine data sets along paths
#define OWN(ent, cg) ((cg) != 0 && ((ent) == AT32(cg, 4) || (pogo == 1 && AT32(ent, 0xac) == AT32(cg, 4))))
void __fastcall PogoPrepOptimization(void)
{
    CGNODE* cg;
    int pogo;
    cg = CGnodes;
    if (cg != 0) {
    pogo = PogoMasterFlag;
    do {
        SBV* s;
        SSR_FUNC* ent = cg->entry;
        if (BottomOpt) {
            if (ent->cg && OWN((unsigned)ent, ent->cg) && (s = (SBV*)AT32(ent->cg, 0x40))) {
                if (OWN((unsigned)ent, ent->cg)) {
                    SbvFreeList(s);
                    *(SBV**)s = rgbvFreeList[s->kind];
                    rgbvFreeList[s->kind] = s;
                }
                if (ent->cg && OWN((unsigned)ent, ent->cg))
                    AT32(ent->cg, 0x40) = 0;
            }
            if (ent->cg && OWN((unsigned)ent, ent->cg) && (s = (SBV*)AT32(ent->cg, 0x3c))) {
                if (OWN((unsigned)ent, ent->cg)) {
                    SbvFreeList(s);
                    *(SBV**)s = rgbvFreeList[s->kind];
                    rgbvFreeList[s->kind] = s;
                }
                if (ent->cg && OWN((unsigned)ent, ent->cg))
                    AT32(ent->cg, 0x3c) = 0;
            }
            if (ent->cg && OWN((unsigned)ent, ent->cg))
                CG_FLAGS(ent->cg) &= 0xfffffffe;
            if (ent->cg && OWN((unsigned)ent, ent->cg))
                CG_FLAGS(ent->cg) &= 0xfffffffd;
        }
        if ((CG_FLAGS(cg) & 0x20000) == 0) {
            if ((AT32(ent, 0xb0) & 0x60) != 0x20 && CG_PG(cg)->main)
                CG_PG(cg)->main->id = CG_KEYPATH(cg);
            if ((CG_FLAGS(cg) & 0x2000) != 0 && (int)CG_PATHKEY2(cg) != -1) {
                PogoPrepCombineDataSetsOnPath(cg, CG_KEYPATH(cg), CG_PATHKEY2(cg));
                pogo = PogoMasterFlag;
            }
        }
        cg = cg->next;
    } while (cg);
    }
}

// 0x10cb2540, 65 bytes: qsort callback, descending dynamic instructions
int __cdecl FCmpNodeDynInstr(const void* a, const void* b)
{
    PGINFO* y = CG_PG(*(CGNODE**)b);
    PGINFO* x = CG_PG(*(CGNODE**)a);
    if (y->liveDyn > x->liveDyn)
        return 1;
    if (y->liveDyn == x->liveDyn)
        return 0;
    return -1;
}

// 0x10cb2590, 136 bytes
PGDS* __fastcall PogoPrepAllocateDataSet(CGNODE* cg, unsigned long key)
{
    PGDS* ds = PogoDataSetsFreeList;
    if (ds != 0) {
        PogoDataSetsFreeList = ds->next;
        memset(ds, 0, 0x58);
    } else
        ds = (PGDS*)getmem(0x13, 0x58);
    if (key != (unsigned long)-1) {
        if (CG_PG(cg)->last != 0)
            CG_PG(cg)->last->next = ds;
        else
            CG_PG(cg)->first = ds;
        CG_PG(cg)->last = ds;
    }
    ds->callCounts = (i64*)getmem(0x13, CG_PG(cg)->nCalls * 8);
    ds->swCounts = (i64*)getmem(0x13, CG_PG(cg)->nSw * 8);
    ds->id = key;
    ds->cg = cg;
    return ds;
}

// 0x10cb2620, 450 bytes: fill a data set from the annotated flow graph
void __fastcall PogoPrepAnnotateDataSet(SSR_FUNC* sym, PGDS* ds, FGRAPH* fg)
{
    CGNODE* cg = sym->cg;
    BLOCK* b;
    i64 live = 0;
    int liveStatic = 0;
    BLOCK* first = (BLOCK*)fg->g.first;
    ds->count = *(i64*)((char*)first + 400);
    ds->maxStatic = CG_PG(cg)->staticInst;
    for (b = first; b != 0; b = (BLOCK*)b->n.next) {
        PGN* n = (PGN*)b->spIn;
        i64 w = b->count * n->nInstr;
        PROBEINFO* pi;
        live += w;
        if (live != 0)
            liveStatic += n->nInstr;
        pi = (PROBEINFO*)n->info;
        if (pi != 0) {
            if (n->kind == 0 && (pi->fl16 & 0x800) != 0) {
                unsigned i;
                for (i = 0; i < CG_PG(cg)->nSw; i++) {
                    if ((int)CG_PG(cg)->sw[i * 2] == (short)pi->id && CG_PG(cg)->sw[i * 2 + 1] == AT8(pi, 0x14)) {
                        if (i < CG_PG(ds->cg)->nSw)
                            ds->swCounts[i] = b->count * 2;
                        break;
                    }
                }
            } else if (n->kind == 2 && (AT8(pi, 0x24) & 1) != 0) {
                unsigned i;
                for (i = 0; i < CG_PG(cg)->nSw; i++) {
                    if ((int)CG_PG(cg)->sw[i * 2] == (short)pi->id && CG_PG(cg)->sw[i * 2 + 1] == (unsigned)-1) {
                        if (i < CG_PG(ds->cg)->nSw)
                            ds->swCounts[i] = b->count * 2;
                        break;
                    }
                }
            }
        }
    }
    ds->liveStatic = liveStatic;
    ds->liveDyn = live;
    PogoPrepAddDataSetArcs(sym, fg, ds);
}

// 0x10cb27f0, 176 bytes
int __fastcall PogoPrepReadValueCounts(FGRAPH* fg)
{
    CALLSITE* cs = (CALLSITE*)PogoCurCallSite;
    unsigned short n = cs->vprobes;
    BLOCK* b;
    cs->n32 = n;
    if (n != AT16(PogoFuncRec, 0xe)) {
        if (PogoIncrementalAllowed != 0)
            return 0;
        fatal(0x133, PogoPGDName);
    }
    if (n != 0) {
            void** tab = (void**)getmem(7, n * 4);
            for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
                PGN* pg = (PGN*)b->spIn;
                PGARCREF* a;
                if (pg->kind == 2) {
                    VALUEINFO* vi = (VALUEINFO*)pg->info;
                    tab[vi->id] = vi;
                }
                pg = (PGN*)b->spIn;
                for (a = pg->arcs; a != 0; a = a->next) {
                    PROBEINFO* ai = a->info;
                    if (ai != 0 && AT32(ai, 0x14) != 0)
                        tab[AT32(ai, 0x14)] = (void*)AT32(ai, 0x18);
                }
            }
            PogoValReadValueCountsEx(tab);
        }
        return 1;
}

// 0x10cb28a0, 1084 bytes: derive block and arc counts from the probe counts
void __fastcall PogoPrepAnnotateFlowGraph(FGRAPH* fg)
{
    BLOCK* b;
    memset(FHasOutCount, 0, FgBlockCount * 4);
    memset(BlkOutCount, 0, FgBlockCount * 8);
    FHasEH = 0;
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        PGN* pg = (PGN*)b->spIn;
        CALLSITE* cs = (CALLSITE*)PogoCurCallSite;
        PGARCREF* a;
        i64 cur = (b->has_count != 0) ? b->count : 0;
        for (a = pg->arcs; a != 0; a = a->next) {
            PROBEINFO* ai = a->info;
            i64 callCnt;
            i64 rem = cur;
            if ((a->flags & 1) == 0) {
                VALUEINFO* vi = (VALUEINFO*)AT32(ai, 0x18);
                i64 c1;
                if (vi != 0) {
                    unsigned k;
                    callCnt = 0;
                    for (k = 0; k < *vi->cnt; k++)
                        callCnt += ((i64*)*vi->cnts)[k];
                } else {
                    if ((cs->ids[ai->id] & 0x20000000) == 0)
                        continue;
                    callCnt = cs->counts[ai->id + AT8(ai, 0x48) * 2];
                    if (callCnt == -1)
                        continue;
                    if ((AT8(ai, 0x4a) & 0x10) != 0) {
                        callCnt = AT64(ai, 0x40);
                        if (callCnt == -1)
                            continue;
                    }
                }
                c1 = cs->counts[ai->id + 1 + AT8(ai, 0x48) * 2];
                if (c1 != -1) {
                    rem = c1;
                    if ((AT8(ai, 0x4a) & 0x10) != 0 && AT64(ai, 0x40) != -1)
                        rem = AT64(ai, 0x40);
                }
                if (callCnt < rem && vi != 0)
                    callCnt = rem;
            } else {
                i64 c = cs->counts[ai->id];
                FHasEH = 1;
                if (c != -1)
                    rem = c;
                callCnt = cur;
                if (b->has_count == 0 && a == pg->arcs) {
                    pg->flags |= 1;
                    callCnt = rem;
                }
            }
            BlkOutCount[b->number] = rem;
            if (b->has_count == 0) {
                FHasOutCount[b->number] = 1;
                b->has_count = 1;
                b->count = callCnt;
            }
            AT64(ai, 0x28) = callCnt - rem;
            cur = rem;
        }
        if (pg->kind == 0) {
            ARC* e0 = (ARC*)b->n.succs;
            ARC* e1 = (ARC*)e0->e.next_succ;
            ARC* fall = e1;
            ARC* taken = e0;
            PROBEINFO* pi = (PROBEINFO*)pg->info;
            i64 c;
            int ix = pi->id + AT8(pi, 0x14) * 2;
            if ((BLOCK*)e1->e.dst != (BLOCK*)b->n.next) {
                fall = e0;
                taken = e1;
            }
            c = cs->counts[ix];
            if (c != -1) {
                AT64(pi, 0x20) = c;
                if (taken->count_valid == 0) {
                    taken->count_valid = 1;
                    taken->count = AT64(pi, 0x20);
                }
            }
            c = cs->counts[ix + 1];
            if (c != -1) {
                AT64(pi, 0x28) = c;
                if (fall->count_valid == 0) {
                    fall->count_valid = 1;
                    fall->count = AT64(pi, 0x28);
                }
            }
            if (taken->count_valid != 0 && fall->count_valid != 0 && b->has_count == 0) {
                b->has_count = 1;
                b->count = taken->count + fall->count;
            }
        } else if (pg->kind == 2) {
            VALUEINFO* vi = (VALUEINFO*)pg->info;
            PGCASE* c;
            GREDGE* e;
            if (pg->target != 0) {
                for (e = b->n.succs; e != 0 && e->dst != &pg->target->n; e = e->next_succ)
                    ;
                ((ARC*)e)->count = AT64(vi, 0x30);
                ((ARC*)e)->count_valid = 1;
            }
            if (b->has_count == 0) {
                b->count = **(i64**)((char*)vi + 0x1c);
                b->has_count = 1;
            }
            for (c = pg->cases; c != 0; c = c->next) {
                if (c->target != 0) {
                    for (e = b->n.succs; e != 0 && e->dst != &c->target->n; e = e->next_succ)
                        ;
                    if (((ARC*)e)->count_valid == 0) {
                        ((ARC*)e)->count = 0;
                        ((ARC*)e)->count_valid = 1;
                    }
                    ((ARC*)e)->count += AT64(c, 8);
                }
            }
            for (e = b->n.succs; e != 0; e = e->next_succ) {
                if (((ARC*)e)->count_valid == 0) {
                    ((ARC*)e)->count = 0;
                    ((ARC*)e)->count_valid = 1;
                }
            }
        }
    }
    PogoFgPropagateCountsRegion((BLOCK*)fg->g.first, (BLOCK*)fg->g.last, 0);
    PogoPrepAnnotateBranches(fg);
}

// 0x10cb2ce0, 107 bytes: record the taken / not-taken counts on each conditional branch's PROBEINFO
void __fastcall PogoPrepAnnotateBranches(FGRAPH* fg)
{
    BLOCK* b;
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        PGN* pg = (PGN*)b->spIn;
        if (pg->kind == 0) {
            PROBEINFO* pi = (PROBEINFO*)pg->info;
            if ((pi->fl16 & 0x10) == 0) {
                GREDGE* e0 = b->n.succs;
                GREDGE* e1 = e0->next_succ;
                GREDGE* taken;
                GREDGE* fall;
                taken = e0;
                fall = e1;
                if (e1 != 0 && e1->dst != b->n.next) { taken = e1; fall = e0; }
                {
                    unsigned tlo = AT32(taken, 0x18);
                    unsigned flo = AT32(fall, 0x18);
                    unsigned thi = AT32(taken, 0x1c);
                    unsigned fhi = AT32(fall, 0x1c);
                    AT32(pi, 0x20) = tlo;
                    AT32(pi, 0x24) = thi;
                    AT32(pi, 0x28) = flo;
                    AT32(pi, 0x2c) = fhi;
                }
                pi->fl16 |= 0x10;
            }
        }
    }
}

// 0x10cb2d50, 606 bytes: transfer the arc counts into the data set and the layout graph
void __fastcall PogoPrepAddDataSetArcs(SSR_FUNC* sym, FGRAPH* fg, PGDS* ds)
{
    CGNODE* cg = sym->cg;
    PGINFO* volatile pg = CG_PG(cg);
    BLOCK* b;
    unsigned total = 0;
    VALUEINFO* vi = 0;
    unsigned i;
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        PGARCREF* a;
        for (a = ((PGN*)b->spIn)->arcs; a != 0; a = a->next)
            if ((a->flags & 1) == 0 && AT32(a->info, 0x18) != 0)
                total += **(unsigned**)(AT32(a->info, 0x18) + 0x10);
    }
    if (total != 0) {
        vi = PogoPrepNewValueInfo();
        *(i64**)vi->vals = (i64*)getmem(0x13, total * 8);
        *(i64**)vi->cnts = (i64*)getmem(0x13, total * 8);
    }
    for (b = (BLOCK*)fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        PGARCREF* a;
        unsigned __int64 cnt = (unsigned __int64)b->count;
        for (a = ((PGN*)b->spIn)->arcs; a != 0; a = a->next) {
            if ((a->flags & 1) == 0) {
                PROBEINFO* ai = a->info;
                int id = ai->id;
                if (AT32(ai, 0x18) == 0 || vi == 0) {
                    if (id - 1 >= 0) {
                        if ((unsigned)(id - 1) < CG_PG(CG_ENTRY(pg->main->cg))->nCalls)
                            ds->callCounts[id - 1] = cnt;
                        if (id - 1 >= 0 && (unsigned)(id - 1) < pg->nCalls) {
                            CGNODE* callee = pg->callees[id - 1];
                            if (callee != 0 && cnt != 0)
                                PogoLayoutAddArc((SYMBOL*)cg, (SYMBOL*)callee, cnt);
                        }
                    }
                } else
                    PogoPrepMergeValueInfo(vi, (VALUEINFO*)AT32(ai, 0x18));
                cnt -= AT64(ai, 0x28);
            }
        }
    }
    ds->values = vi;
    if (vi != 0) {
        for (i = 0; i < *vi->cnt; i++) {
            int key = (int)((i64*)*vi->vals)[i];
            if (key != 0) {
                SSR* s = PogoGetVCallSymbol(key - 1);
                if (s != 0 && AT8(s, 0x30) == 4 && (AT32(s, 0x37) & 0x4000) != 0) {
                    i64 c = ((i64*)*vi->cnts)[i];
                    PogoLayoutAddArc((SYMBOL*)cg, (SYMBOL*)((SSR_FUNC*)s)->cg, c);
                }
            }
        }
    }
}

// 0x10cb2fb0, 965 bytes: re-sort the node table after a data set moved dynamic instructions between two functions
void __fastcall PogoPrepUpdatePercentile(CGNODE* a, CGNODE* b, PGDS* ds)
{
    PGINFO* pa;
    PGINFO* pb;
    double total, add, sub;
    unsigned ra, rb, i;
    i64 bLive;
    if (PogoTotalDyn == 0)
        return;
    pa = CG_PG(a);
    pb = CG_PG(b);
    ra = pa->rank;
    rb = pb->rank;
    // move the data set's counts from b to a
    pa->liveDyn += ds->liveDyn;
    pb->count -= ds->count;
    pb->liveDyn -= ds->liveDyn;
    if (ds->count != 0) {
        PogoPrepComputeStaticLiveInstDS(a, ds);
        CG_STATICADD(a) += ds->liveStatic - CG_STATICINL(b);
        if ((int)CG_STATICADD(a) < 0)
            CG_STATICADD(a) = 0;
    }
    total = (double)PogoTotalDyn;
    add = ((double)ds->liveDyn * 100.0) / total;
    bLive = pa->liveDyn;
    sub = ((double)pb->liveDyn * 100.0) / total;
    (void)bLive; (void)ra; (void)rb; (void)sub; (void)i;
    // percentile of every function between the two ranks changes by the moved share
    for (i = rb; i > ra; i--)
        CG_PG(PogoNodes[i])->pct += add;
    for (i = rb + 1; i <= ra; i++)
        CG_PG(PogoNodes[i])->pct -= add;
    // bubble the two nodes to their new sorted positions
    for (; ra != 0; ra--) {
        CGNODE* prev = PogoNodes[ra - 1];
        if (CG_PG(prev)->liveDyn >= pa->liveDyn)
            break;
        CG_PG(prev)->pct += ((double)pa->liveDyn * 100.0) / total;
        pa->pct -= ((double)CG_PG(prev)->liveDyn * 100.0) / total;
        PogoNodes[ra] = prev;
        CG_PG(prev)->rank = ra;
        if (prev == b) rb = ra;
    }
    PogoNodes[ra] = a;
    pa->rank = ra;
    for (; rb < PogoNodeCount - 1; rb++) {
        CGNODE* nxt = PogoNodes[rb + 1];
        if (CG_PG(nxt)->liveDyn <= pb->liveDyn)
            break;
        CG_PG(nxt)->pct -= ((double)pb->liveDyn * 100.0) / total;
        pb->pct += ((double)CG_PG(nxt)->liveDyn * 100.0) / total;
        PogoNodes[rb] = nxt;
        CG_PG(nxt)->rank = rb;
    }
    PogoNodes[rb] = b;
    pb->rank = rb;
}

// 0x10cb3380, 849 bytes: functions in the hot 99% (by dynamic instructions) are compiled for speed, the rest for size
void __fastcall PogoPrepDecideSizeSpeed(void)
{
    int nTotal = 0;
    int nSpeed = 0;
    unsigned i;
    unsigned hiStatic = (unsigned)(PogoTotalStatic >> 32);
    for (i = 0; i < PogoNodeCount; i++) {
        CGNODE* cg = PogoNodes[i];
        PGINFO* pg = CG_PG(cg);
        if ((int)hiStatic >= 0 && ((int)hiStatic > 0 || (unsigned)PogoTotalStatic > 140000) &&
            ((int)hiStatic > 0 || ((int)hiStatic >= 0 && (unsigned)PogoTotalStatic > 280000) || pg->liveDyn == 0) &&
            pg->pct > 99.0) {
            // the rest of the table is cold: all of it is compiled for size
            unsigned j;
            nTotal += PogoNodeCount - i;
            for (j = i; j < PogoNodeCount; j++)
                CG_FLAGS(PogoNodes[j]) &= 0xfffbffff;
            goto done;
        }
        CG_FLAGS(cg) |= 0x40000;
        nTotal++;
        nSpeed++;
        if (pg->pct <= 99.0)
            AT64(PogoDbHdr, 0x48) = pg->liveDyn;
    }
done:
    if (nTotal != 0) {
        double s = (double)(unsigned)nSpeed;
        double t = (double)(unsigned)nTotal;
        dbprint("%lu of %lu (%6.2f%%) profiled functions will be compiled for speed\n", nSpeed, nTotal, (s / t) * 100.0);
    } else
        dbprint("No profiled functions were found\n");
}

// 0x10cb36e0, 131 bytes: interpolated cumulative percentile of a dynamic-instruction count (binary search of the table)
double __fastcall PogoPrepDynInstPercentile(i64 dyn)
{
    int hi = (int)PogoNodeCount - 1;
    int lo = 0;
    int mid;
    double r;
    if (hi > 0) {
        do {
            mid = (hi + lo) / 2;
            if (CG_PG(PogoNodes[mid])->liveDyn > dyn)
                lo = mid + 1;
            else
                hi = mid;
        } while (lo < hi);
    } else
        mid = hi;
    mid = (hi + lo) / 2;
    r = CG_PG(PogoNodes[mid])->pct;
    if (mid == 0)
        return r;
    return r - ((double)dyn / (double)CG_PG(PogoNodes[mid - 1])->liveDyn) * (r - CG_PG(PogoNodes[mid - 1])->pct);
}

// 0x10cb3770, 223 bytes
VALUEINFO* __fastcall PogoPrepCopyValueInfo(VALUEINFO* src)
{
    unsigned n;
    VALUEINFO* vi = (VALUEINFO*)getmem(0x13, 0x50);
    vi->type = 0x15;
    vi->cs = (CALLSITE*)PogoCurCallSite;
    vi->cnt = (unsigned*)getmem(0x13, 4);
    if (PogoFlag == 2) {
        vi->vals = (i64**)getmem(0x13, 4);
        vi->cnts = (i64**)getmem(0x13, 4);
        vi->f1c = getmem(0x13, 8);
    }
    vi->cap = 4;
    n = *src->cnt;
    *vi->vals = (i64*)getmem(0x13, n * 8);
    *vi->cnts = (i64*)getmem(0x13, n * 8);
    memcpy(*vi->cnts, *src->cnts, n * 8);
    memcpy(*vi->vals, *src->vals, n * 8);
    *vi->cnt = n;
    return vi;
}

// 0x10cb3850, 239 bytes: add src's values and counts into dst
void __fastcall PogoPrepMergeValueInfo(VALUEINFO* dst, VALUEINFO* src)
{
    unsigned n = *dst->cnt;
    unsigned i, j;
    if (n == 0) {
        unsigned m = *src->cnt;
        memcpy(*dst->vals, *src->vals, m * 8);
        memcpy(*dst->cnts, *src->cnts, m * 8);
        *dst->cnt = m;
        return;
    }
    for (i = 0; i < *src->cnt; i++) {
        for (j = 0; j < n; j++)
            if ((*dst->vals)[j] == (*src->vals)[i])
                goto found;
        j = (*dst->cnt)++;
        (*dst->vals)[j] = (*src->vals)[i];
found:
        (*dst->cnts)[j] += (*src->cnts)[i];
    }
}

// 0x10cb3940, 143 bytes: number of distinct values after merging a into b
int __fastcall PogoPrepGetCombinedValueInfoSize(VALUEINFO* a, VALUEINFO* b)
{
    unsigned n, size, i, j;
    if (b == 0)
        return *a->cnt;
    if (a == 0)
        return *b->cnt;
    n = *a->cnt;
    size = n;
    for (i = 0; i < *b->cnt; i++) {
        for (j = 0; j < n; j++)
            if ((*b->vals)[i] == (*a->vals)[j])
                goto found;
        size++;
    found:;
    }
    return size;
}

// 0x10cb39d0, 378 bytes: combine the data set of this node for one inline path into the destination path (recursing to the callees)
__declspec(noinline) static PGDS* __fastcall allocDSNoInl(CGNODE* cg) { return PogoPrepAllocateDataSet(cg, 0xffffffff); }
void __fastcall PogoPrepCombineDataSetsOnPath(CGNODE* cg, unsigned from, unsigned to)
{
    PGDS* src;
    PGDS* dst;
    PGDS* drop;
    unsigned** e;
    if ((CG_FLAGS(cg) & 0x20000) != 0)
        return;
    for (src = CG_PG(cg)->first; src != 0 && src->id != to; src = src->next)
        ;
    if (src == 0)
        return;
    if (src->rmdrCalls != 0) {
        PogoInlineUndoPartialInlineDS(cg, src);
        SbvFreeList(src->partial);
    }
    drop = src;
    dst = CG_PG(cg)->first;
    for (; dst != 0; dst = dst->next)
        if (dst->id == from) break;
    if (dst == 0) {
        if (from != CG_KEYPATH(cg)) {
            if ((src->flags & 2) == 0)
                dst = PogoPrepCopyDataSet(cg, src, from);
            else {
                src->id = from;
                drop = 0;
                dst = src;
            }
            goto fin;
        }
        goto own;
    }
    if (from == CG_KEYPATH(cg)) {
own:
        dst = CG_PG(cg)->main;
        if (dst == 0) {
            dst = allocDSNoInl(cg);
            CG_PG(cg)->main = dst;
            dst->id = CG_KEYPATH(cg);
        }
    }
    PogoPrepAddDataSet(cg, dst, src);
fin:
    dst->liveStatic = -1;
    if (drop != 0) {
        PGDS* p = CG_PG(cg)->first;
        if (p == drop) {
            CG_PG(cg)->first = drop->next;
            if (CG_PG(cg)->last == drop)
                CG_PG(cg)->last = 0;
        } else {
            do {
                dst = p;
                if (dst == 0) break;
                p = dst->next;
            } while (dst->next != drop);
            dst->next = drop->next;
            if (CG_PG(cg)->last == drop)
                CG_PG(cg)->last = dst;
        }
        drop->next = PogoDataSetsFreeList;
        PogoDataSetsFreeList = drop;
    }
    for (e = CG_CALLERS(cg) ? (unsigned**)AT32(cg, 0x0c) : 0; e != 0; e = (unsigned**)*e) {
        unsigned** s;
        for (s = (unsigned**)e[2]; s != 0; s = (unsigned**)*s) {
            if ((int)s[2] != -1)
                PogoPrepCombineDataSetsOnPath((CGNODE*)e[1], from + (unsigned)s[2], to + (unsigned)s[2]);
        }
    }
}

// 0x10cb3b50, 185 bytes
PGDS* __fastcall PogoPrepCopyDataSet(CGNODE* cg, PGDS* src, unsigned key)
{
    PGDS* ds = PogoPrepAllocateDataSet(cg, key);
    ds->flags |= 2;
    memcpy(ds->callCounts, src->callCounts, CG_PG(cg)->nCalls * 8);
    memcpy(ds->swCounts, src->swCounts, CG_PG(cg)->nSw * 8);
    ds->count = src->count;
    ds->liveDyn = src->liveDyn;
    ds->maxStatic = src->maxStatic;
    if (src->values != 0)
        ds->values = PogoPrepCopyValueInfo(src->values);
    ds->partial = src->partial;
    {
        unsigned n = (unsigned)CG_PG(cg)->nProbes + (unsigned)CG_PG(cg)->nVProbes;
        ds->probes = (unsigned*)getmem(0x13, n * 8);
    }
    PogoPrepMergePGDDataSet(cg, ds, src);
    return ds;
}

// 0x10cb3c10, 101 bytes: zero the simple-probe counters and the value-probe table of a data set
void __fastcall PogoPrepClearPGDDataSet(CGNODE* cg, PGDS* ds)
{
    unsigned* p = ds->probes;
    unsigned n;
    if (p == 0) {
        PG_FLAGS(CG_PG(cg)) |= 0x10;
        p = CG_PG(cg)->simple;
    }
    n = CG_PG(cg)->nProbes;
    if (n != 0) {
        unsigned __int64* q = (unsigned __int64*)p;
        unsigned k;

        for (k = 0; k < n; k++)                 // c2 expands this as one 8-byte store and an overlapping rep movsd
            q[k] = 0;
        p += n * 2;
    }
    for (n = CG_PG(cg)->nVProbes; n != 0; n--) {
        p[0] &= 1;
        p[1] = 0;
        p += 2;
    }
}

// 0x10cb3c80, 552 bytes: add data set src into dst
void __fastcall PogoPrepAddDataSet(CGNODE* cg, PGDS* dst, PGDS* src)
{
    unsigned i;
    for (i = 0; i < CG_PG(cg)->nCalls; i++)
        dst->callCounts[i] += src->callCounts[i];
    for (i = 0; i < CG_PG(cg)->nSw; i++)
        dst->swCounts[i] += src->swCounts[i];
    dst->count += src->count;
    dst->liveDyn += src->liveDyn;
    if (src->maxStatic > dst->maxStatic)
        dst->maxStatic = src->maxStatic;
    if (src->values != 0) {
        if (dst->values == 0)
            dst->values = PogoPrepCopyValueInfo(src->values);
        else {
            unsigned size = PogoPrepGetCombinedValueInfoSize(dst->values, src->values);
            if (size > *dst->values->cnt) {
                VALUEINFO* vi = PogoPrepNewValueInfo();
                unsigned n;
                *(i64**)vi->vals = (i64*)getmem(0x13, size * 8);
                *(i64**)vi->cnts = (i64*)getmem(0x13, size * 8);
                n = *src->values->cnt;
                memcpy(*vi->vals, *src->values->vals, n * 8);
                memcpy(*vi->cnts, *src->values->cnts, n * 8);
                *vi->cnt = n;
                PogoPrepMergeValueInfo(vi, dst->values);
                dst->values = vi;
            } else
                PogoPrepMergeValueInfo(dst->values, src->values);
        }
    }
#pragma inline_depth(0)
    PogoPrepMergePGDDataSet(cg, dst, src);
#pragma inline_depth()
    if ((CG_FLAGS(cg) & 0x400) != 0)
        dst->partial = SbvCreateInl13();
}

// 0x10cb3eb0, 454 bytes: merge n pairs of value-probe tables (sorted {value, count} lists) of src into dst
void __fastcall PogoPrepMergeValueProbes(unsigned short n, unsigned** dst, unsigned** src, int addCounts)
{
    while (n != 0) {
        unsigned ns, nd;
        unsigned* ps;
        unsigned* pd;
        unsigned* out;
        unsigned* mem;
        int cnt;
        n--;
        ns = (unsigned)src[0];
        if ((ns & 1) == 0) {
            ps = (unsigned*)((unsigned)src[1] * 0x10 + (unsigned)PogoValueBase);
            ns >>= 1;
        } else {
            ps = (unsigned*)(ns & ~1u);
            src[0] = (unsigned*)((unsigned)ps | 1);
            ns = *ps;
            ps += 2;
        }
        nd = (unsigned)dst[0];
        if ((nd & 1) == 0) {
            pd = (unsigned*)((unsigned)dst[1] * 0x10 + (unsigned)PogoValueBase);
            nd >>= 1;
        } else {
            pd = (unsigned*)(nd & ~1u);
            dst[0] = (unsigned*)((unsigned)pd | 1);
            nd = *pd;
            pd += 2;
        }
        mem = (unsigned*)malloc((nd + ns) * 0x10 + 8);
        if (mem == 0)
            fatal(2);
        out = mem + 2;
        cnt = 0;
        while (ns != 0 || nd != 0) {
            unsigned* from;
            if (ns != 0 && nd != 0) {
                i64 vs = *(i64*)ps, vd = *(i64*)pd;
                if (vs == vd) {
                    if (addCounts != 0)
                        *(i64*)(pd + 2) += *(i64*)(ps + 2);
                    ps += 4;
                    ns--;
                    continue;               // (the equal entry is emitted from pd on the next pass)
                }
                if (vd < vs) {
                    from = pd; pd += 4; nd--;
                } else {
                    from = ps; ps += 4; ns--;
                }
            } else if (ns != 0) {
                from = ps; ps += 4; ns--;
            } else {
                from = pd; pd += 4; nd--;
            }
            out[0] = from[0];
            out[1] = from[1];
            if (addCounts == 0) { out[2] = 0; out[3] = 0; }
            else { out[2] = from[2]; out[3] = from[3]; }
            out += 4;
            cnt++;
        }
        *(int*)mem = cnt;
        if (((unsigned)dst[0] & 1) != 0) {
            void* old = (void*)((unsigned)dst[0] & ~1u);
            dst[0] = (unsigned*)old;
            free(old);
        }
        src += 2;
        dst[0] = (unsigned*)((unsigned)mem | 1);
        dst += 2;
    }
}

// 0x10cb4080, 94 bytes: add src's PGD probe counts to dst's, then merge the value probes
void __fastcall PogoPrepMergePGDDataSet(CGNODE* cg, PGDS* dst, PGDS* src)
{
    unsigned* pd = dst->probes;
    unsigned short n;
    unsigned* ps;
    if (pd == 0) {
        PG_FLAGS(CG_PG(cg)) |= 0x10;
        pd = CG_PG(cg)->simple;
    }
    ps = src->probes;
    if (ps == 0)
        ps = CG_PG(cg)->simple;
    n = CG_PG(cg)->nProbes;
    if (n) do {
        n--;
        *(i64*)pd += *(i64*)ps;
        pd += 2;
        ps += 2;
    } while (n);
    PogoPrepMergeValueProbes(CG_PG(cg)->nVProbes, (unsigned**)pd, (unsigned**)ps, 1);
}

// 0x10cb40e0, 2264 bytes: rewrite the PGD database from the processed data sets
static int __cdecl PogoPrepFormat(wchar_t* buf, size_t n, const wchar_t* fmt, ...);
void __fastcall PogoPrepUpdateProfile(void)
{
    // history record handed to PogoDbUpdateHistory: 0x28 bytes cleared, +0x20 = 4
    struct { unsigned f00[8]; int f20; unsigned f24; } hist;
    unsigned char text[0x40];
    unsigned* fn;
    int fnModified;             // a function record changed
    int dsModified = 0;         // a data set's hot bit changed
    unsigned nPlain = 0;        // data sets without value probes
    unsigned nHot = 0;
    unsigned nCold = 0;
    unsigned* out = 0;          // new data-set table (12-byte records)
    unsigned* outEnd = 0;
    unsigned* outBase = 0;
    int modified = 0;
    int rewrite;
    unsigned minKey = 0;
    unsigned simpleOff = 0;
    unsigned simpleStart;
    unsigned minVal = 0;        // lowest value-table index in use
    unsigned* vrec;             // value-probe record
    memset(&hist, 0, sizeof(hist));
    PogoDbStreamReplace(0, (unsigned)PogoDbHdr, 0x58);
    if (PogoIncrementalAllowed != 0) {
        // clear the hot flag of data sets whose function got a different set of inlinees
        for (fn = (unsigned*)PogoDbReadFunction(0); fn != 0; fn = (unsigned*)PogoDbReadFunction(fn)) {
            SSR* sym = (SSR*)PogoSymHash[((fn[0xd] - PogoDbGetSymbolHashPrime()) & ~3u) / 4];
            CGNODE* cg;
            if (sym == 0 || (AT32(sym, 0x37) & 0x4000) == 0)
                continue;
            cg = ((SSR_FUNC*)sym)->cg;
            if (cg != 0 && ((~(CG_FLAGS(cg) >> 0x11)) & 1) != 0) {
                PGDS* ds = CG_PG(cg)->first;
                unsigned* rec;
                PogoDbOpenFunction(fn);
                for (rec = (unsigned*)PogoDbReadDataSet(0); rec != 0; rec = (unsigned*)PogoDbReadDataSet(rec)) {
                    unsigned key = *rec & 0x3fffffff;
                    if ((int)*rec >= 0 && key != 0) {
                        for (; ds != 0; ds = ds->next)
                            if (ds->probes != 0) {
                                if (ds->id == key)
                                    ds = ds->next;
                                else {
                                    PGDS* p = CG_PG(cg)->first;
                                    for (; p != 0 && p->id != key; p = p->next)
                                        ;
                                    if (p != 0) {
                                        do {
                                            PGDS* next;
                                            if (ds == p) break;
                                            ds->flags &= 0xfe;
                                            next = ds->next;
                                            PogoPrepCombineDataSetsOnPath(cg, CG_KEYPATH(cg), ds->id);
                                            ds = next;
                                        } while (ds != 0);
                                        ds = p->next;
                                    }
                                }
                                break;
                            }
                    }
                }
                PogoDbCloseFunction();
            }
        }
    }
    // count the data sets and the value probes, to size the rewritten tables
    {
        PogoDbStreamQueryCb(10, &minKey);
        PogoDbStreamQueryCb(0xb, &minVal);
        minVal >>= 4;
        for (fn = (unsigned*)PogoDbReadFunction(0); fn != 0; fn = (unsigned*)PogoDbReadFunction(fn)) {
            unsigned* rec;
            void* vp;
            PogoDbOpenFunction(fn);
            for (rec = (unsigned*)PogoDbReadDataSet(0); rec != 0; rec = (unsigned*)PogoDbReadDataSet(rec)) {
                if ((*rec & 0x80000000) == 0)
                    nPlain++;
                else {
                    nHot++;
                    if ((int)rec[1] < (int)minKey)
                        minKey = rec[1];
                    for (vp = PogoDbReadValueProbe(0, &vrec, rec[1]); vp != 0; vp = PogoDbReadValueProbe(vp, &vrec, rec[1]))
                        if ((int)vrec[1] < (int)minVal)
                            minVal = vrec[1];
                }
            }
            PogoDbCloseFunction();
            {
                SSR* sym = (SSR*)PogoSymHash[((fn[0xd] - PogoDbGetSymbolHashPrime()) & ~3u) / 4];
                if (sym != 0 && (AT32(sym, 0x37) & 0x4000) != 0) {
                    CGNODE* cg = ((SSR_FUNC*)sym)->cg;
                    if (cg != 0 && ((~(CG_FLAGS(cg) >> 0x11)) & 1) != 0) {
                        PGDS* ds;
                        for (ds = CG_PG(cg)->first; ds != 0; ds = ds->next)
                            if (ds->probes != 0 && (ds->flags & 2) != 0)
                                nCold++;
                        if ((PG_FLAGS(CG_PG(cg)) & 0x10) != 0)
                            modified = 1;
                    }
                }
            }
        }
        if (nHot + nCold == 0) {
            rewrite = 1;
            dsModified = 0;
            fnModified = 0;
        } else {
            rewrite = 0;
            fnModified = 1;
            out = (unsigned*)malloc((nCold + nPlain) * 0xc);
            if (out == 0)
                fatal(2);
            outBase = out;
            outEnd = out + (nCold + nPlain) * 3;
        }
    }
    if (modified == 0) {
        if (nHot != 0) {
            PogoDbStreamTruncate(10, minKey);
            PogoDbStreamTruncate(0xb, minVal << 4);
        }
    } else {
        unsigned* fr;
        PogoDbStreamTruncate(0xb, 0);
        for (fr = (unsigned*)PogoDbReadFunction(0); fr != 0; fr = (unsigned*)PogoDbReadFunction(fr))
            PogoPrepOutputValueData((unsigned*)PogoSimpleBase, PogoValueBase, fr, fr[10]);
        for (fr = (unsigned*)PogoDbReadFunction(0); fr != 0; fr = (unsigned*)PogoDbReadFunction(fr)) {
            if (AT16(fr, 0x12) != 0) {
                unsigned* rec;
                PogoDbOpenFunction(fr);
                for (rec = (unsigned*)PogoDbReadDataSet(0); rec != 0; rec = (unsigned*)PogoDbReadDataSet(rec))
                    if ((*rec & 0x80000000) == 0)
                        PogoPrepOutputValueData((unsigned*)PogoSimpleBase, PogoValueBase, fr, rec[1]);
                PogoDbCloseFunction();
            }
        }
        PogoDbStreamReplace(10, PogoSimpleBase, minKey);
    }
    simpleOff = minKey;
    simpleStart = simpleOff;
    PogoDbStreamTruncate(0x14, 0);
    PogoDbStreamTruncate(0x15, 0);
    // walk the functions again: update their records and write the surviving data sets
    for (fn = (unsigned*)PogoDbReadFunction(0); fn != 0; fn = (unsigned*)PogoDbReadFunction(fn)) {
        SSR* sym;
        CGNODE* cg = 0;
        PogoDbOpenFunction(fn);
        sym = (SSR*)PogoSymHash[((fn[0xd] - PogoDbGetSymbolHashPrime()) & ~3u) / 4];
        if (sym != 0 && (AT32(sym, 0x37) & 0x4000) != 0) {
            cg = ((SSR_FUNC*)sym)->cg;
            if (cg != 0 && ((~(CG_FLAGS(cg) >> 0x11)) & 1) != 0) {
                if (((AT16(fn, 0x16) ^ (CG_FLAGS(cg) >> 0x12)) & 1) != 0) {
                    AT16(fn, 0x16) ^= (unsigned short)((AT16(fn, 0x16) ^ (CG_FLAGS(cg) >> 0x12)) & 1);
                    fnModified = 1;
                }
                if (CG_STATICADD(cg) != (int)AT32(fn, 0x44)) {
                    AT32(fn, 0x44) = CG_STATICADD(cg);
                    fnModified = 1;
                }
                if (AT32(cg, 0x7e) != AT16(fn, 0x18)) {
                    AT16(fn, 0x18) = (unsigned short)AT32(cg, 0x7e);
                    fnModified = 1;
                }
            }
        } else
            cg = 0;
        if ((AT8(fn, 0x14) & 1) != 0) {
            unsigned stride = ((unsigned)AT16(fn, 0x3c) + (unsigned)AT16(fn, 0xc)) * 8;
            PGDS* ds = (cg == 0) ? 0 : CG_PG(cg)->first;
            unsigned* rec;
            int firstOut = ((char*)out - (char*)outBase) / 12;
            for (rec = (unsigned*)PogoDbReadDataSet(0); rec != 0 && (rewrite == 1 || out < outEnd);
                 rec = (unsigned*)PogoDbReadDataSet(rec)) {
                unsigned key = *rec & 0x3fffffff;
                unsigned hot;
                if (key == 0) {
                    if (!rewrite) {
                        out[0] = *rec; out[1] = rec[1]; out[2] = rec[2];
                        out += 3;
                    }
                } else {
                    for (; ds != 0 && ds->probes == 0; ds = ds->next)
                        ;
                    if ((int)*rec >= 0) {
                        if (ds == 0 || ds->id != key)
                            hot = 0;
                        else {
                            hot = ds->flags & 1;
                            if ((ds->flags & 2) != 0)
                                nCold--;
                            ds = ds->next;
                        }
                        if (rewrite) {
                            if (((*rec >> 0x1e) & 1) != hot) {
                                *rec = ((hot << 0x1e) ^ *rec) & 0x40000000 ^ *rec;
                                dsModified = 1;
                            }
                        } else {
                            *rec = ((hot << 0x1e) ^ *rec) & 0x40000000 ^ *rec;
                            if ((int)rec[1] >= (int)simpleStart) {
                                PogoDbStreamAppend(10, (void*)(rec[1] + PogoSimpleBase), stride);
                                rec[1] = simpleOff;
                                simpleOff += stride;
                            }
                            if (modified == 0 && AT16(fn, 0xc) != 0) {
                                vrec = (unsigned*)(rec[1] + AT16(fn, 0x3c) * 8 + PogoSimpleBase);
                                if ((int)vrec[1] >= (int)minVal)
                                    PogoPrepOutputValueData((unsigned*)PogoSimpleBase, PogoValueBase, fn, rec[1]);
                            }
                            out[0] = *rec; out[1] = rec[1]; out[2] = rec[2];
                            out += 3;
                        }
                    }
                }
            }
            if (nCold != 0) {
                for (; ds != 0 && out < outEnd; ds = ds->next) {
                    if (ds->probes != 0 && (ds->flags & 2) != 0) {
                        out[0] = (out[0] ^ ds->id) & 0x3fffffff ^ out[0];
                        out[0] = ((ds->flags | 0xfffffffe) << 0x1e) | (out[0] & 0x3fffffff);
                        out[1] = simpleOff;
                        PogoPrepOutputValueData(ds->probes, PogoValueBase, fn, 0);
                        PogoDbStreamAppend(10, ds->probes, stride);
                        simpleOff += stride;
                        nCold--;
                        out += 3;
                    }
                }
            }
            if (rewrite == 0) {
                AT32(fn, 0x30) = firstOut;
                AT16(fn, 0x12) = (unsigned short)(((char*)out - (char*)outBase) / 12 - AT32(fn, 0x30));
            }
        }
        if (cg != 0) {
            PGDS* ds;
            if (CG_PG(cg)->main != 0)
                PogoPrepWriteLinearFlowInlinees(cg, CG_PG(cg)->main);
            for (ds = CG_PG(cg)->first; ds != 0; ds = ds->next) {
                if (ds->probes != 0) {
                    PogoPrepWriteLinearFlowInlinees(cg, ds);
                    if ((CG_FLAGS(cg) & 0x400) != 0 && *(int*)ds->partial != 0)
                        PogoPrepWritePartialInlinee(cg, ds);
                }
            }
        }
        PogoDbCloseFunction();
    }
    if (fnModified != 0)
        PogoDbModifiedFunctionData();
    if (rewrite == 0) {
        PogoDbStreamReplace(0xc, (unsigned)outBase, ((char*)out - (char*)outBase) / 12 * 12);
        free(outBase);
    } else if (dsModified != 0)
        PogoDbModifiedDataSets();
    {
#pragma inline_depth(0)
        PogoPrepFormat((wchar_t*)text, 0x1f, L"/Speed %d, /Inline %d", 99, 0x32);
#pragma inline_depth()
    }
    memset(&hist, 0, sizeof(hist));
    hist.f20 = 4;
    PogoDbUpdateHistory(&hist, text);
}

// 0x10cb49c0, 182 bytes: move a function's value-probe tables (heap-allocated sorted lists) to the value-data stream
void __fastcall PogoPrepOutputValueData(unsigned* counts, void* valueData, void* func, unsigned long off)
{
    unsigned n = ((AT8(func, 0x14) & 1) == 0) ? AT16(func, 8) : AT16(func, 0x3c);
    unsigned* p = (unsigned*)((char*)counts + off + n * 8);
    int i;
    for (i = 0; i < AT16(func, 0xc); i++) {
        unsigned cnt = p[0];
        unsigned* tab;
        if ((cnt & 1) == 0) {
            tab = (unsigned*)(p[1] * 0x10 + (unsigned)valueData);
            cnt >>= 1;
        } else {
            tab = (unsigned*)(cnt & ~1u);
            p[0] = (unsigned)tab | 1;
            cnt = *tab;
            tab += 2;
        }
        PogoDbStreamQueryCb(0xb, &n);
        PogoDbStreamAppend(0xb, tab, cnt << 4);
        if ((p[0] & 1) != 0) {
            void* old = (void*)(p[0] & ~1u);
            p[0] = (unsigned)old;
            free(old);
            p[0] = (p[0] & 1) | (cnt * 2);
        }
        p[1] = n >> 4;
        p += 2;
    }
}

// 0x10cb4a80, 109 bytes
void __fastcall PogoPrepWriteLinearFlowInlinees(CGNODE* cg, PGDS* ds)
{
    u16* p;
    unsigned short v;
    if (ds->linear != 0 && *ds->linear != 0) {
        SSR_FUNC* ent = CG_ENTRY(cg);
        unsigned key = AT32(ent, 4);
        int id = PogoDbLookupId(key, 0xfffff, *(unsigned*)AT32(AT32(ent, 8), 0x2d8));
        PogoDbWriteLinearFlowInlineesStart(id, ds->id);
        for (p = ds->linear; (v = *p) != 0; p++)
            PogoDbWriteLinearFlowInlinee((unsigned)v);
        PogoDbWriteLinearFlowInlineesEnd();
    }
}

// 0x10cb4af0, 204 bytes
void __fastcall PogoPrepWritePartialInlinee(CGNODE* cg, PGDS* ds)
{
    SSR_FUNC* ent = CG_ENTRY(cg);
    int id = PogoDbLookupId(AT32(ent, 4), 0xfffff, *(unsigned*)AT32(AT32(ent, 8), 0x2d8));
    SBVITER it;
    unsigned bit;
    unsigned i = 0;
    PogoDbWritePartialInlineesStart(id, ds->id);
    for (bit = SbvNextEx(ds->partial, &it); bit != 0xffffffff; bit = SbvNextEx(ds->partial, &it)) {
        PogoDbWritePartialInlineeEntry(bit, ((unsigned*)ds->partialInfo)[i]);
        i++;
    }
    PogoDbWritePartialInlineesEnd();
}

// 0x10cb4bc0, 28 bytes: static swprintf with a counted buffer (_vswprintf_c_l)
// @ 0x10cb4bc0 PogoPrepFormat
static int __cdecl PogoPrepFormat(wchar_t* buf, size_t n, const wchar_t* fmt, ...)
{
    va_list ap;
    int r;
    va_start(ap, fmt);
    r = _vswprintf_c_l(buf, n, fmt, 0, ap);
    va_end(ap);
    return r;
}
