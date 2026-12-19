// c2.dll globregs.obj (F:\SP\vctools\compiler\utc\src\P2\globregs.c): register-candidate selection, reaching
// definitions, enterloads, lifetimes and GLOBREG creation (the front half of the register allocator; Color is
// color.c). First draft: per-function status in globregs.md. Functions in original address order.
// Spec: docs/c2/regalloc.md (Globregs step of dop2_GlobalRegAlloc), docs/c2/immcand.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4028 4142 4244 4267 4101 4005 4113 4029 4311 4312 4018 4146)
#define ICE_FILE C2_SRCDIR L"globregs.c"

// ---- field overlays (il.h): the Grg passes' names for the BLOCK / SYM / TUPLE fields they reuse ---------------------
#define VI(s)           ((SYMVINFO*)(s)->vinfo)             // SYM+0x34
#define SYM_CANON(s)    ((s)->canon)                        // SYM+0x38 sym a field was mapped onto (FindMapSym)
#define SYM_GRGFLAGS(s) (*(u32*)&(s)->assignVars)           // SYM+0x40 bit0: killed in an enter (GrgCollectEnterKilledLocal)
#define SYM_END(s)      ((s)->offset + (s)->size)
#define SYMS_OVERLAP(a, b)   ((a)->offset < SYM_END(b) && (b)->offset < SYM_END(a))
#define SYMS_INSIDE(a, b)    ((a)->offset <= (b)->offset && SYM_END(b) <= SYM_END(a))   // b inside a
#define B_GEN(b)        ((b)->gLiveIn)                      // 0x2c SBV: syms defined in the block (GrgPropagateSets*)
#define B_USE(b)        ((b)->gSet30)                       // 0x30 SBV: upward-exposed uses
#define B_KILL(b)       ((b)->sjDef)                        // 0x34 SBV: syms defined without a prior use
#define B_IN(b)         ((b)->sjAvail)                      // 0x38 SBV: dataflow in-set
#define B_OUT(b)        ((b)->sj3c)                         // 0x3c SBV: dataflow out-set
#define B_LIVEIN(b)     ((b)->liveIn)                       // 0x48 SBV
#define B_LIVEOUT(b)    ((b)->liveOut)                      // 0x4c SBV
#define B_LIFEIN(b)     ((b)->regsIn)                       // 0x40 SBV of lifetime numbers live into the block
#define B_LIFEOUT(b)    ((b)->regsOut)                      // 0x44 SBV of lifetime numbers live out of the block
#define B_PRESENT(b)    ((b)->present)                      // 0x50
#define B_TAKEN(b)      ((b)->regsTaken)                    // 0x54
#define B_COUNT(b)      ((b)->count)                        // 0x190 profile count
#define T_SRC(t)        ((t)->u.instr.src)                  // 0x28
#define T_DST(t)        ((t)->u.instr.dst)                  // 0x2c
#define T_PREV(t)       ((t)->u.ins.prev)                   // 0x10
#define T_LINE(t)       ((t)->u.ins.line)                   // 0x14
#define T_OP(t)         ((t)->u.h.opcode)
#define T_KIND(t)       ((t)->u.h.kind)
#define LF_SYM(l)       ((l)->u.reg.sym)                    // 0x18
#define LF_REG(l)       ((l)->u.reg.reg)                    // 0x1c: &DummyGlobreg while a candidate, then the GLOBREG
#define LF_LIFE(l)      ((l)->u.leaf.globId)                // 0x10 lifetime number of a candidate leaf (ComputeLifetimes)
#define LF_FL(l)        ((l)->u.leaf.lflags)                // 0x14
#define LF_FL2(l)       ((l)->u.leaf.lflags2)               // 0x15
#define EH_FLAGS(t)     (*(u8*)&(t)->u.eh.aux)              // 0x30 OPSIDEEFFECT flags (bit0 kills locals, bit1 [I])
#define SSRF_CONV(e)    (*(int*)((u8*)(e) + 0xb4))   // SSR_FUNC+0xb4: non-zero = may get a private convention (ltcg.md 2.5)
#define IS_DUMMY_REG(l) ((l)->u.reg.reg == (SYM*)&DummyGlobreg)

// the canonical sym of a candidate leaf: SYM+0x38 if set, else the sym itself
__forceinline static SYM* LeafCanon(TUPLE* l)
{
    SYM* s = LF_SYM(l);
    return s->canon ? s->canon : s;
}
// SetLineNum as inlined everywhere: the tuple's line becomes the current line
#define SETLINE(t, f) do { if (T_LINE(t)) { LineOffset = T_LINE(t); LineNumber = (f)->baseLine + LineOffset; } } while (0)
// SbvFree of a set whose nodes go to the free list, then its header
#define SBVFREE(v)  SbvFreeInl(v)
// SbvCreate(8) as inlined (GrgBv sets)
#define SBVNEW()    SbvCreateInl(8)
// SbvCreateFrom with the source's kind as inlined by LTCG (create a header of kind `src->kind`, then SbvCopy)
__forceinline static SBV* SbvDupInl(SBV* src)
{
    SBV* v = SbvCreateInl(src->kind);
    SbvCopy(src, v);
    return v;
}
// does any instruction operand in the list carry the volatile bit (kinds 1..6) or hide a volatile one
static int GrgSrcsVolatile(TUPLE* t)
{
    TUPLE* l;
    for (l = T_SRC(t); l; l = l->u.h.next) {
        if ((1 << (T_KIND(l) & 31)) & TK_VOLMASK) {
            if (LF_FL(l) & 0x40)
                return 1;
        } else if (l->u.h.iflags & 1) {
            TUPLE* d;
            if (TupHasVolatileSrc(l))
                return 1;
            for (d = T_DST(l); d; d = d->u.h.next)
                if (TupHasVolatile(d))
                    return 1;
        }
    }
    return 0;
}
static int GrgDstsVolatile(TUPLE* t)
{
    TUPLE* l;
    for (l = T_DST(t); l; l = l->u.h.next) {
        if ((1 << (T_KIND(l) & 31)) & TK_VOLMASK) {
            if (LF_FL(l) & 0x40)
                return 1;
        } else if (l->u.h.iflags & 1) {
            TUPLE* s;
            for (s = T_SRC(l); s; s = s->u.h.next)
                if (TupHasVolatile(s))
                    return 1;
            if (TupHasVolatileDst(l))
                return 1;
        }
    }
    return 0;
}

static SYM* PasNext(PASITER* it)
{
    for (;;) {
        PASNODE* n = it->n;
        SYM* s;
        if (!n) {
            if (!it->save)
                return 0;
            n = it->save->next;
            it->save = 0;
            if (!n) {
                it->n = 0;
                return 0;
            }
        }
        s = n->sym;
        if (s->kind == SK_12) {
            PASNODE* inner = s->pasList;
            it->save = n;
            if (!inner) {
                it->n = n->next;
                continue;
            }
            it->n = inner->next;
            return inner->sym;
        }
        it->n = n->next;
        return s;
    }
}
__forceinline static u32 PasIndex(u32 pas)
{
    if (NextPasIndex <= pas)
        pas = PASMap[pas - NextPasIndex].pas;
    return pas;
}
// the sym's field bits of a points-at-set member: set if the sym has a candidate number record with a field set
#define PASSYM_FIELDS(s)    ((s)->vinfo && VI(s)->fields ? VI(s)->fields : 0)

// 10b562b0: turn a candidate leaf into the "will be a register" form (kind TK_REG, reg = DummyGlobreg)
// regs: leaf eax
void __fastcall GrgMarkDummyGlobreg(TUPLE* leaf)
{
    if (Globopt_flag && !FWvmSafe) {
        T_KIND(leaf) = TK_REG;
        T_OP(leaf) = OPREG;
        LF_REG(leaf) = (SYM*)&DummyGlobreg;
    }
}

// 10b562e0: every sym operand that may live in a register becomes a dummy-register operand
void __fastcall GrgIdentifyCandidates(FUNC* f)
{
    TUPLE* t;
    TUPLE* l;
    int second;

    DummyGlobreg.self = &DummyGlobreg;
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (!(t->u.h.iflags & 1))
            continue;
        if (T_OP(t) == OPSIDEEFFECT && (EH_FLAGS(t) & 2))
            continue;
        second = 0;
        l = T_SRC(t);
        for (;;) {
            SYM* s;
            TY ty;
            if (!l) {
                if (second++)
                    break;
                l = T_DST(t);
                if (!l)
                    break;
            }
            if (T_KIND(l) == TK_SYM && (T_KIND(t) != TK_CALL || l != T_SRC(t)) &&
                ((s = (SYM*)l->u.sym.u.sym), !(LF_FL(l) & 0x40)) &&
                (s->base->ssr != 0 || (s->kind == SK_TMP && s->def == 0))) {
                ty = l->u.h.type;
                if (TyAttrTab[TyGetIndex(ty)][0] && s->kind != SK_FUNC && !Wvm_flag && (ty & 0xf000) != 0x5000 &&
                    Globopt_flag && !FWvmSafe) {
                    T_KIND(l) = TK_REG;
                    T_OP(l) = OPREG;
                    LF_REG(l) = (SYM*)&DummyGlobreg;
                }
            }
            l = l->u.h.next;
        }
    }
}

// 10b563f0: the register candidate passes, then the lifetimes and GLOBREGs (dop2_GlobalRegAlloc calls this first)
__declspec(noinline) void __fastcall GrgCollectEnterKilledLocal(FUNC* f);
void __fastcall Globregs(FUNC* f)
{
    int nsyms, nlife, i;
    unsigned long nImmed;
    LOOP* l;
    BLOCK* b;
    GLOBREG** map;

    freememInl(7);
    freememInl(8);
    for (i = 0; i < 7; i++)
        NewGlobregs[i] = SBVNEW();
    NextGlobregNum = 1;
    FreeGlobs = 0;
    if (!CalledCmdInit) {
        CalledCmdInit = 1;
        CmdInit();
    }
    memset(GlobregHash, 0, sizeof(GlobregHash));
    memset(ImmedHashTable, 0, sizeof(ImmedHashTable));
    nImmed = CmdIdentifyImmedCandidates(f);
    GrgBvAliasedCands = SBVNEW();
    if (((unsigned char*)&CurFunc->pragstat)[2] & 1) {
        GrgAvoidBadFpEnterloads = 1;
        GrgBvFpCands = SBVNEW();
    } else
        GrgAvoidBadFpEnterloads = 0;
    nsyms = EnumerateSymbols(nImmed);
    GrgCollectEnterKilledLocal(f);
    BitNumToSym = (SYM**)getmem(7, nsyms * 4);
    ReachingOccurGenKill(f, nsyms);
    if (GrgAvoidBadFpEnterloads)
        GrgAvoidFpEnterloads(f);
    if (GrgBvAliasedCands->head)
        GrgAvoidLousyLoadsInLoops(f, f->loops);
    GrgPropagateSetsBackwards(f);
    GrgPropagateSetsForwards(f, 1);
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        SbvAnd(B_IN(b), B_LIVEIN(b));
        SbvAnd(B_OUT(b), B_LIVEOUT(b));
    }
    if (!(f->flags & FUNCF_EH20) && !(f->entry->flags & 0x1000))
        AvoidAirlocks(f);
    Enterloads(f);
    SingleBlockLoops = 0;
    InitLoopRefdSyms(f->loops, nsyms);
    nlife = ComputeLifetimes((BLOCK*)f->fg->g.last, nImmed);
    for (l = f->loops; l; l = l->next) {
        PropagateRefsUp(l->child);
        if (l->parent)
            SbvOr(l->varsRef, l->parent->varsRef);
    }
    GrgPropagateSetsBackwards(f);
    if (PogoFlag == 2 && Speed)
        GrgSpillCheapSyms(f);
    map = (GLOBREG**)getmem(7, nlife * 4);
    CreateGlobregs((SYM**)map);
    RewriteAsGlobregs(f, (SYM**)map);
    RewriteNewBLTsAsGlobregs(f);
    if (GlobMemSym)
        MscVolatileCleanup(f);
}

// 10b566c0: a local killed by an OPSIDEEFFECT "enter" is flagged
void __fastcall GrgCollectEnterKilledLocal(FUNC* f)
{
    TUPLE* t;

    // [I] il.h's FUNCF_B27 is 0x08000000, but the original tests f->flags+0xac bit 0x04000000 here.
    if (f->flags & 0x4000000u) {
        for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next)
            if (T_OP(t) == OPSIDEEFFECT && (EH_FLAGS(t) & 1))
                SYM_GRGFLAGS(T_DST(t)->u.sym.u.sym) |= 1;
    }
}

// 10b56700: a constant operand becomes a register candidate (one pseudo sym per distinct constant)
// regs: first two arguments unused, instr/leaf/count on the stack
// GrgRewriteImmedAsReg inlines TupAlloc(TK_REG) and log2, as in the original
// The original calls GrgImmedTupleHash out of line (codegen 6.5 noinline); LTCG inlined ours at this call site.
__declspec(noinline) unsigned int __fastcall GrgImmedTupleHash(TUPLE* leaf, SYM* sym);
__forceinline static TUPLE* TupAllocRegInl(void)
{
    TUPLE* t = TupSizeFreeList[32];
    if (t) {
        TupSizeFreeList[32] = t->u.h.next;
    } else if ((t = TupSizeFreeList[36]) != 0) {
        TupSizeFreeList[36] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, 32);
    }
    memset(t, 0, 32);
    return t;
}
TUPLE* __fastcall GrgRewriteImmedAsReg(TUPLE* instr, TUPLE* leaf, unsigned long* count)
{
    unsigned h;
    IMMEDNODE* n;
    SYM* fake;
    TUPLE* reg;
    SYMVINFO* vi;
    TY ty;
    int al;

    h = GrgImmedTupleHash(leaf, 0);
    for (n = ImmedHashTable[h]; n; n = n->next) {
        TUPLE* c = n->sym->u28.leaf;
        if (T_KIND(c) == T_KIND(leaf)) {
            if (T_KIND(c) == TK_ICONST) {
                unsigned v = (unsigned)leaf->u.icon.value;
                if (c->u.icon.value != v)
                    continue;
            } else if (T_KIND(c) == TK_DATAADDR) {
                if ((int)c->u.icon.value != (int)leaf->u.icon.value)
                    continue;
            } else if ((int)c->u.icon.value != (int)leaf->u.icon.value)
                continue;
            n->sym->fl5 |= 0x10;
            break;
        }
    }
    if (n) {
        fake = n->sym;
    } else {
        fake = (SYM*)getmem(0, sizeof(SYM));
        fake->kind = SK_COMPLEX;
        fake->ty = 0x1004;
        fake->u28.leaf = TupCopy(leaf);
        fake->base = fake;
        fake->size = 4;
        vi = (SYMVINFO*)getmem(0xe, sizeof(SYMVINFO));
        fake->vinfo = (u32*)vi;
        vi->num = (*count)++;
        n = (IMMEDNODE*)getmem(7, sizeof(IMMEDNODE));
        n->next = ImmedHashTable[h];
        ImmedHashTable[h] = n;
        n->sym = fake;
        vi->u0c.g = GrgNewGlobreg(fake);
        ty = fake->ty;
        if ((ty & 0xfff) == 0)
            al = log2(4) + 2;
        else
            al = log2((ty & 0xfff) * 2 - 1) + 1;
        if (((ty >> 12) == 6 || (ty >> 12) == 7) && ((i64)1 << al) > 8)
            al = log2(4) + 2;
        fake->alignCode = al;
    }
    reg = TupAllocRegInl();
    T_KIND(reg) = TK_REG;
    T_OP(reg) = OPREG;
    reg->u.h.type = leaf->u.h.type;
    LF_SYM(reg) = fake;
    LF_REG(reg) = (SYM*)&DummyGlobreg;
    return TupReplaceSrc(instr, leaf, reg);
}

// 10b568f0: number every sym that may become a register (and its enregisterable fields); returns the next number
int __fastcall EnumerateSymbols(unsigned long n)
{
    SYMPOOL* pool;
    SYM* s;
    SYM* m;
    int addrTaken;
    SBV* fields;

    pool = BESymTab->poolHead;
    fields = 0;
    GrgExcludeSymCount = 0;
    for (; pool; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            if (s->kind == SK_FREE)
                continue;
            SYM_GRGFLAGS(s) &= ~1u;
            if (s->base != s)
                continue;
            addrTaken = 0;
            switch (s->kind) {
            case SK_TMP:
                if (s->def != 0)
                    goto exclude;
                s->fl6 &= ~2;
                goto fields;
            case SK_AUTO:
            case SK_PARAM:
                if (!(s->fl5 & 2))
                    goto fields;
                // fall through
            case SK_GLOBAL:
            case SK_GLOBAL8:
                addrTaken = 1;
            fields:
                for (m = s; m; m = m->equivNext) {
                    TY ty;
                    SYM_CANON(m) = 0;
                    ty = m->ty;
                    if (TyAttrTab[TyGetIndex(ty)][0]) {
                        SYM* map;
                        if (m != s && (map = FindMapSym(m, s)) != 0) {
                            SYM_CANON(m) = map;
                            m->vinfo = 0;
                        } else {
                            SYMVINFO* vi;
                            if (GrgAvoidBadFpEnterloads && ((s->ty & 0xf000) == 0x5000 || (ty & 0xf000) == 0x5000))
                                SbvSetBitGInl(n, GrgBvFpCands);
                            if (addrTaken) {
                                if (!fields)
                                    fields = SBVNEW();
                                SbvSetBitGInl(n, fields);
                            }
                            vi = (SYMVINFO*)getmem(0xe, sizeof(SYMVINFO));
                            m->vinfo = (u32*)vi;
                            vi->num = n++;
                        }
                    } else
                        m->vinfo = 0;
                }
                if (fields) {
                    SBV* f = fields;
                    if (!s->vinfo)
                        s->vinfo = (u32*)getmem(0xe, sizeof(SYMVINFO));
                    VI(s)->fields = f;
                    SbvOr(f, GrgBvAliasedCands);
                    fields = 0;
                }
                break;
            case SK_FUNC:
                if ((s->ssr->attr & 0x400) && !(s->ssr->attr & 0x4000)) {
                    for (m = s; m; m = m->equivNext) {
                        if (m->size == 4) {
                            SYMVINFO* vi = (SYMVINFO*)getmem(0xe, sizeof(SYMVINFO));
                            m->vinfo = (u32*)vi;
                            vi->num = n++;
                        } else
                            m->vinfo = 0;
                        SYM_CANON(m) = 0;
                    }
                    break;
                }
                // fall through
            default:
            exclude:
                GrgExcludeSymCount++;
                for (m = s; m; m = m->equivNext) {
                    m->vinfo = 0;
                    SYM_CANON(m) = 0;
                }
            }
        }
    }
    return n;
}

// 10b56b80: forward / backward dataflow over the FP candidates, so FP enterloads are not hoisted across blocks
// that would force an x87 spill (GrgBvFpCands)
void __fastcall GrgAvoidFpEnterloads(FUNC* f)
{
    BLOCK* b;
    SBV* tmp;
    ARC* e;
    int first;

    if (!GrgBvFpCands->head)
        return;
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        B_IN(b) = SBVNEW();
        B_OUT(b) = SbvDupInl(B_GEN(b));
    }
    tmp = SBVNEW();
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        SbvFreeListInl(tmp);
        first = 1;
        for (e = (ARC*)b->n.preds; e; e = (ARC*)e->e.next_pred) {
            BLOCK* p = (BLOCK*)e->e.src;
            if (b->number > p->number) {
                if (first) {
                    SbvCopy(B_OUT(p), tmp);
                    first = 0;
                } else
                    SbvAnd(B_OUT(p), tmp);
                SbvAnd(GrgBvFpCands, tmp);
            }
        }
        SbvCopy(tmp, B_IN(b));
        SbvCopy(tmp, B_OUT(b));
        SbvOr(B_GEN(b), B_OUT(b));
    }
    for (b = (BLOCK*)f->fg->g.last; b; b = (BLOCK*)b->n.prev) {
        B_LIVEIN(b) = SbvDupInl(B_USE(b));
        B_LIVEOUT(b) = SBVNEW();
    }
    for (b = (BLOCK*)((BLOCK*)f->fg->g.last)->n.prev; b; b = (BLOCK*)b->n.prev) {
        SbvFreeListInl(tmp);
        first = 1;
        for (e = (ARC*)b->n.succs; e; e = (ARC*)e->e.next_succ) {
            BLOCK* s = (BLOCK*)e->e.dst;
            if (b->number < s->number) {
                if (first) {
                    SbvCopy(B_LIVEIN(s), tmp);
                    first = 0;
                } else
                    SbvAnd(B_LIVEIN(s), tmp);
                SbvAnd(GrgBvFpCands, tmp);
            }
        }
        SbvCopy(tmp, B_LIVEOUT(b));
        SbvCopy(tmp, B_LIVEIN(b));
        SbvMinus(B_KILL(b), B_LIVEIN(b));
        SbvOr(B_USE(b), B_LIVEIN(b));
        SbvCopy(GrgBvFpCands, tmp);
        SbvMinus(B_IN(b), tmp);
        SbvMinus(B_LIVEIN(b), tmp);
        SbvOr(tmp, B_KILL(b));
    }
    SBVFREE(tmp);
}

// ReachingOccurGenKill helpers ---------------------------------------------------------------------------------------
// every other field of the sym's base that overlaps it is treated like the sym (def: set in `defs`, clear in `uses`)
__forceinline static void GrgDefOverlaps(SYM* sym, SBV* defs, SBV* uses)
{
    SYM* m;
    if (!sym->base->equivNext)
        return;
    for (m = sym->base; m; m = m->equivNext) {
        if (m != sym && SYMS_OVERLAP(sym, m) && m->vinfo && VI(m)->num) {
            SbvSetBitInl(VI(m)->num, defs);
            SbvClrBitInl(uses, VI(m)->num);
        }
    }
}
// the cheap volatile test of a SYMSET leaf (ReachingOccurGenKill, Enterloads): 1 if only the dsts are volatile
#define GRG_ONLY_DST_VOLATILE(t) (!GrgSrcsVolatile(t) && GrgDstsVolatile(t))

// 10b56f20: per block: gen (occurrences reaching the end), use (upward-exposed uses) and kill (defs) sets of the
// candidate syms, walking each block backwards; also turns operands into dummy-register candidates (or back)
__forceinline static int GrgKillerTupleInl(TUPLE* t)
{
    if (T_KIND(t) == TK_EHINSTR || T_OP(t) == 0x2c1) {
        switch (T_OP(t)) {
        case 0x2c1: case 0x2d1: case 0x2d3: case 0x2d5: case 0x2d7:
        case 0x2d8: case 0x2e0: case 0x2e8: case 0x2e9: case 0x2eb:
            return 1;
        }
    }
    return 0;
}
void __fastcall ReachingOccurGenKill(FUNC* f, int nsyms)
{
    BLOCK* b;
    TUPLE* t;
    TUPLE* l;
    SBV *OCC, *USE, *DEF;   // +0x2c, +0x30, +0x34

    if (SSRF_CONV(f->entry) != 0) {
        TUPLE* ins = ((BLOCK*)f->fg->g.first)->end->u.h.next;
        TUPLE* e;
        SETLINE(ins, f);
        for (e = ((BLOCK*)f->fg->g.first)->first->u.h.next; e && T_KIND(e) != TK_ENTRY; e = e->u.h.next)
            ;
        for (l = (TUPLE*)e->u.ins.x24.formals; l; l = l->u.h.next) {
            if (T_KIND(l) != TK_REG) {
                switch (TyGetIndex(l->u.h.type)) {
                case 1: case 2: case 4: case 7: case 8: case 10: {
                    TUPLE* en = CmdInsertEnter(LF_SYM(l), &DummyGlobreg, ins);
                    *(u8*)&en->u.ins.seqno = 1;     // parameter enterload: UndoRegCandidate just deletes it
                }
                }
            }
        }
    }
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        OCC = SBVNEW();
        USE = SBVNEW();
        DEF = SBVNEW();
        for (t = T_PREV(b->end); t != b->first; t = T_PREV(t)) {
            if (!(t->u.h.iflags & 1))
                continue;
            if (GrgKillerTupleInl(t)) {
                SbvSetAll(DEF, nsyms + 1);
                SbvFreeListInl(USE);
            }
            // ---- destinations
            for (l = T_DST(t); l; l = l->u.h.next) {
                switch (T_KIND(l)) {
                case TK_REG: {
                    SYM* sym;
                    u32 num;
                    LF_FL(l) &= 0xf0;
                    if ((LF_REG(l)->fl7 & 0x40) && Globopt_flag && !FWvmSafe) {
                        T_KIND(l) = TK_REG;
                        T_OP(l) = OPREG;
                        LF_REG(l) = (SYM*)&DummyGlobreg;
                    }
                    if (!IS_DUMMY_REG(l))
                        break;
                    sym = LeafCanon(l);
                    num = VI(sym)->num;
                    BitNumToSym[num] = sym;
                    if (!Wvm_flag && ((t->u.h.type & 0xf000) == 0x5000 ||
                                      (T_OP(t) != 0 && T_OP(t) < 0x273 && (Opcode_dope[T_OP(t)] & 1)))) {
                        // an x87 / memory-form instruction: the operand cannot be a register after all
                        LF_REG(l) = 0;
                        T_KIND(l) = TK_SYM;
                        T_OP(l) = SymExtractOpcode[LF_SYM(l)->kind];
                        SbvSetBitInl(num, DEF);
                        if (sym->kind == SK_TMP)
                            sym->fl6 |= 2;
                    } else {
                        if (!SbvTestBitInl(DEF, num)) {
                            if (!FPMNeedToStoreToRound(t))
                                SbvSetBitGInl(num, OCC);
                            SbvSetBitInl(num, DEF);
                        }
                    }
                    SbvClrBitInl(USE, num);
                    GrgDefOverlaps(sym, DEF, USE);
                    break;
                }
                case TK_SYM: {
                    SYM* sym = LF_SYM(l);
                    if (VI(sym) && VI(sym)->num) {
                        u32 num = VI(sym)->num;
                        if ((LF_FL(l) & 0x40) || T_OP(t) == 0x5b || T_OP(t) == 0x1a5 || T_OP(t) == 0x5a ||
                            T_OP(t) == 0x6d) {
                            SbvSetBitInl(num, DEF);
                            SbvClrBitInl(USE, num);
                        } else {
                            if (T_OP(t) != OPSIDEEFFECT || (EH_FLAGS(t) & 3) == 0) {
                                if (CmdCanChangeSymToReg(t, l, sym)) {
                                    LF_FL(l) &= 0xf0;
                                    T_KIND(l) = TK_REG;
                                    T_OP(l) = OPREG;
                                    LF_REG(l) = (SYM*)&DummyGlobreg;
                                }
                            }
                            BitNumToSym[num] = sym;
                            if (!SbvTestBit(DEF, num)) {
                                if (!FPMNeedToStoreToRound(t) && T_KIND(l) == TK_REG)
                                    SbvSetBit(num, OCC);
                                SbvSetBit(num, DEF);
                            }
                            SbvClrBit(USE, num);
                        }
                    }
                    GrgDefOverlaps(sym, DEF, USE);
                    break;
                }
                case TK_INDIR:
                case TK_SYMSET: {
                    PASITER it;
                    SYM* s;
                    u32 pas = T_KIND(l) == TK_INDIR ? l->u.mem.pas : (u32)l->u.sym.u.sym;
                    if (T_KIND(l) == TK_SYMSET && (LF_FL(l) & 0x40) && GRG_ONLY_DST_VOLATILE(t))
                        break;
                    it.n = PointsAtSets[PasIndex(pas)];
                    it.save = 0;
                    while ((s = PasNext(&it)) != 0) {
                        if (s->vinfo && VI(s)->fields) {
                            SbvOr(VI(s)->fields, DEF);
                            SbvMinus(VI(s)->fields, USE);
                        }
                    }
                    break;
                }
                }
            }
            // ---- sources
            if (T_OP(t) != OPENTERLOAD) {
                for (l = T_SRC(t); l; l = l->u.h.next) {
                    if (T_KIND(l) == TK_REG) {
                        SYM* sym;
                        u32 num;
                        LF_FL(l) &= 0xf0;
                        if ((LF_REG(l)->fl7 & 0x40) && Globopt_flag && !FWvmSafe) {
                            T_KIND(l) = TK_REG;
                            T_OP(l) = OPREG;
                            LF_REG(l) = (SYM*)&DummyGlobreg;
                        }
                        if (!IS_DUMMY_REG(l))
                            continue;
                        sym = LeafCanon(l);
                        num = VI(sym)->num;
                        BitNumToSym[num] = sym;
                        if (sym->kind == SK_COMPLEX && !(sym->fl5 & 0x10) && (b->loop == 0 || !Speed)) {
                            // a constant used once: put it back as a constant operand
                            TUPLE* c = sym->u28.leaf;
                            if (T_KIND(c) == TK_ICONST) {
                                TY ty = l->u.h.type;
                                TUPLE* nc = TupAlloc(TK_ICONST);
                                T_OP(nc) = OPICONST;
                                nc->u.h.type = ty;
                                nc->u.icon.value = TupFixIval(c->u.icon.value, ty);
                                l = TupReplaceSrc(t, l, nc);
                            } else
                                l = TupReplaceSrc(t, l, TupCopy(c));
                        } else if (!Wvm_flag && ((t->u.h.type & 0xf000) == 0x5000 ||
                                                 (T_OP(t) != 0 && T_OP(t) < 0x273 && (Opcode_dope[T_OP(t)] & 1))) &&
                                   !(LF_FL(l) & 0x20)) {
                            LF_REG(l) = 0;
                            T_KIND(l) = TK_SYM;
                            T_OP(l) = SymExtractOpcode[LF_SYM(l)->kind];
                            if (sym->kind == SK_TMP)
                                sym->fl6 |= 2;
                        } else {
                            if (!SbvTestBitInl(DEF, num))
                                SbvSetBitInl(num, OCC);
                            SbvSetBitInl(num, USE);
                        }
                    } else if (T_KIND(l) == TK_SYM && LF_SYM(l)->vinfo && VI(LF_SYM(l))->num && !(LF_FL(l) & 0x40)) {
                        SYM* sym = LF_SYM(l);
                        if (CmdCanChangeSymToReg(t, l, sym)) {
                            u32 num = VI(sym)->num;
                            LF_FL(l) &= 0xf0;
                            T_KIND(l) = TK_REG;
                            T_OP(l) = OPREG;
                            LF_REG(l) = (SYM*)&DummyGlobreg;
                            BitNumToSym[num] = sym;
                            if (!SbvTestBitInl(DEF, num))
                                SbvSetBitInl(num, OCC);
                            SbvSetBitInl(num, USE);
                        }
                    }
                }
                CmdFlagOpeq(t);
            }
        }
        B_GEN(b) = OCC;
        B_USE(b) = USE;
        B_KILL(b) = DEF;
    }
}

// 10b57c60: a loop that stores to an aliased candidate gets it killed at the loop head (so no enterload is
// hoisted out of the loop and reloaded after each store)
void __fastcall GrgAvoidLousyLoadsInLoops(FUNC* f, LOOP* l)
{
    SBV* refs = SBVNEW();
    SBV* defs = SBVNEW();

    for (; l; l = l->next) {
        if (l->child)
            GrgAvoidLousyLoadsInLoops(f, l->child);
        if (!(l->flags & 1)) {
            BLOCK* b;
            BLOCK* volatile stop;
            SbvFreeList(refs);
            SbvFreeList(defs);
            stop = (BLOCK*)l->head->n.prev;
            for (b = l->tail; b != stop; b = (BLOCK*)b->n.prev) {
                SbvOr(B_GEN(b), refs);
                SbvOr(B_USE(b), refs);
                SbvOr(B_KILL(b), defs);
            }
            SbvMinus(refs, defs);
            SbvAnd(GrgBvAliasedCands, defs);
            if (defs->head)
                SbvOr(defs, B_KILL(l->head));
        }
    }
    SbvFreeList(refs);
    *(SBV**)refs = rgbvFreeList[refs->kind];
    rgbvFreeList[refs->kind] = refs;
    SbvFreeList(defs);
    *(SBV**)defs = rgbvFreeList[defs->kind];
    rgbvFreeList[defs->kind] = defs;
}

// 10b57da0: forward dataflow: in = union of the predecessors' out (and the live-in set when `x`), out = in - kill + gen
// regs: f, x on the stack
// SbvCmp as LTCG inlined it in this loop (1 = equal)
__forceinline static int GrgSbvCmpInlFwd(SBV* a, SBV* b)
{
    SBVNODE* x = a->head;
    SBVNODE* y = b->head;
    while (y) {
        if (!x || y->base != x->base || y->bits != x->bits)
            return 0;
        y = y->next;
        x = x->next;
    }
    return x == 0;
}
void __fastcall GrgPropagateSetsForwards(FUNC* f, int x)
{
    BLOCK* b;
    SBV* tmp;
    int changed;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        B_IN(b) = SBVNEW();
        B_OUT(b) = SbvDupInl(B_GEN(b));
    }
    tmp = SBVNEW();
    do {
        changed = 0;
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
            ARC* e;
            SbvFreeListInl(tmp);
            for (e = (ARC*)b->n.preds; e; e = (ARC*)e->e.next_pred)
                SbvOr(B_OUT((BLOCK*)e->e.src), tmp);
            if (x)
                SbvAnd(B_LIVEIN(b), tmp);
            if (!GrgSbvCmpInlFwd(B_IN(b), tmp)) {
                SbvCopy(tmp, B_IN(b));
                SbvCopy(tmp, B_OUT(b));
                SbvMinus(B_KILL(b), B_OUT(b));
                SbvOr(B_GEN(b), B_OUT(b));
                changed = 1;
            }
        }
    } while (changed);
    SbvFreeListInl(tmp);
    *(SBV**)tmp = rgbvFreeList[tmp->kind];
    rgbvFreeList[tmp->kind] = tmp;
}

// 10b57fd0: backward dataflow: liveOut = union of the successors' liveIn, liveIn = liveOut - kill + use
// regs: f on the stack
// SbvCmp as LTCG inlined it in this loop (1 = equal)
__forceinline static int GrgSbvCmpInl(SBV* a, SBV* b)
{
    SBVNODE* x = a->head;
    SBVNODE* y = b->head;
    while (y) {
        if (!x || y->base != x->base || y->bits != x->bits)
            return 0;
        y = y->next;
        x = x->next;
    }
    return x == 0;
}
void __fastcall GrgPropagateSetsBackwards(FUNC* f)
{
    BLOCK* b;
    SBV* tmp;
    int changed;

    for (b = (BLOCK*)f->fg->g.last; b; b = (BLOCK*)b->n.prev) {
        B_LIVEIN(b) = SbvDupInl(B_USE(b));
        B_LIVEOUT(b) = SBVNEW();
    }
    tmp = SBVNEW();
    do {
        changed = 0;
        for (b = (BLOCK*)((BLOCK*)f->fg->g.last)->n.prev; b; b = (BLOCK*)b->n.prev) {
            ARC* e;
            SbvFreeListInl(tmp);
            for (e = (ARC*)b->n.succs; e; e = (ARC*)e->e.next_succ)
                SbvOr(B_LIVEIN((BLOCK*)e->e.dst), tmp);
            if (!GrgSbvCmpInl(B_LIVEOUT(b), tmp)) {
                SbvCopy(tmp, B_LIVEOUT(b));
                SbvCopy(tmp, B_LIVEIN(b));
                SbvMinus(B_KILL(b), B_LIVEIN(b));
                SbvOr(B_USE(b), B_LIVEIN(b));
                changed = 1;
            }
        }
    } while (changed);
    SbvFreeListInl(tmp);
    *(SBV**)tmp = rgbvFreeList[tmp->kind];
    rgbvFreeList[tmp->kind] = tmp;
}

// 10b581f0: a variable needed in a block but not live out of one predecessor would need an airlock block for its
// enterload; instead extend its liveness back to the nearest dominator and load it there
void __fastcall AvoidAirlocks(FUNC* f)
{
    SBV* tmp = SBVNEW();
    FBV* domCopy = 0;
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.last; b; b = (BLOCK*)b->n.prev) {
        ARC* e;
        for (e = (ARC*)b->n.preds; e; e = (ARC*)e->e.next_pred) {
            BLOCK* p = (BLOCK*)e->e.src;
            BLOCK* dom;
            SBV* ext;
            u32 n;

            if (!(p->number < b->number))
                continue;
            SbvCopy(B_LIVEIN(b), tmp);
            SbvMinus(B_LIVEOUT(p), tmp);
            if (!tmp->head)
                continue;
            if (!domCopy)
                domCopy = FbvCreateFrom(b->dom);
            else
                memcpy(domCopy->bits, b->dom->bits, ((b->dom->nbits + 63) >> 6) * 8);
            dom = GrgFindNearestDominator(domCopy, b, e);
            if (!dom)
                continue;
            if (PogoFlag == 2 && Speed && B_COUNT(b) * 2 < B_COUNT(dom))
                continue;
            ext = 0;
            for (n = SbvNext(tmp); n != -1; n = SbvNext(0)) {
                SYM* sym = BitNumToSym[n];
                if (sym->kind == SK_COMPLEX || CanExtendLiveness(n, b, dom)) {
                    if (!ext)
                        ext = SBVNEW();
                    SbvSetBitGInl(n, ext);
                    if (!SbvTestBitCInl(B_LIVEOUT(dom), n)) {
                        SbvSetBitGInl(n, B_LIVEOUT(dom));
                        SbvSetBitGInl(n, B_KILL(dom));
                        SbvSetBitGInl(n, B_GEN(dom));
                        CmdInsertEnter(sym, &DummyGlobreg, GetEnterInsertPoint(dom, sym, f));
                    }
                }
            }
            if (ext) {
                DoExtendLiveness(ext, b, dom);
                SbvFreeList(ext);
                *(SBV**)ext = rgbvFreeList[ext->kind];
                rgbvFreeList[ext->kind] = ext;
            }
        }
    }
    SbvFreeList(tmp);
    *(SBV**)tmp = rgbvFreeList[tmp->kind];
    rgbvFreeList[tmp->kind] = tmp;
    if (domCopy) {
        *(FBV**)domCopy = (FBV*)rgbvFreeList[domCopy->kind];
        rgbvFreeList[domCopy->kind] = (SBV*)domCopy;
    }
}

// 10b58500: where to insert an enterload in `b`: before the block's branch/last instruction (after a leading
// split point); sets the current line number
// regs: b eax, sym stack, f edi
// The original calls GrgSetLineNum once at the tail; LTCG inlined ours into two line-clearing loops.
__declspec(noinline) void __fastcall GrgSetLineNum(TUPLE* t, FUNC* f);
TUPLE* __fastcall GetEnterInsertPoint(BLOCK* b, SYM* sym, FUNC* f)
{
    TUPLE* t = T_PREV(b->end);
    TUPLE* p;
    int line = 1;

    while (T_KIND(t) == TK_SPLITPOINT)
        t = T_PREV(t);
    if (T_KIND(t) != TK_RETURN) {
        if (!((1 << T_KIND(t)) & 0x140000))
            t = t->u.h.next;
        else if (sym->kind == SK_COMPLEX) {
            p = T_PREV(t);
            while (T_OP(p) == OPENTERLOAD)
                p = T_PREV(p);
            if ((p->u.h.iflags & 1) && T_OP(p) != 0x1cd && T_DST(p) && T_DST(p)->u.h.next == 0 &&
                T_KIND(T_DST(p)) == TK_REG && LF_SYM(T_DST(p))->kind == SK_TMP && LF_SYM(T_DST(p))->def != 0)
                t = p;
        }
    }
    if (!(t->u.h.iflags & 1)) {
        for (p = T_PREV(t); p; p = T_PREV(p))
            if (p->u.h.iflags & 1)
                goto have;
        p = t->u.h.next;
        while (!(p->u.h.iflags & 1))
            p = p->u.h.next;
    have:
        ;
    } else
        p = t;
    if (T_LINE(p) == 0)
        goto no_line;
    LineOffset = T_LINE(p);
    line = f->baseLine + LineOffset;
    LineNumber = line;
no_line:
    if (Wvm_flag && T_KIND(t) == TK_BRANCH &&
        (t->u.br.ccsetters || T_OP(t) == 0x2c6 ||
         (T_OP(t) > 0x315 && T_OP(t) < 0x477 && T_OP(t) != 0x381 && T_OP(t) != 0x399 && T_OP(t) != 0x408 &&
          T_OP(t) != 0x409))) {
        line = (int)T_SRC(t);       // (passed on as GrgSetLineNum's ignored second argument)
        t = *(TUPLE**)((u8*)T_SRC(t)->u.h.next->u.sym.u.ssr + 0x14);
    }
    GrgSetLineNum(t, f);
    return t;
}

// 10b58650: can the variable's liveness be extended from `from` back to `to` (no predecessor path has it live)
__declspec(noinline) int __fastcall CanExtendLiveness(unsigned long n, BLOCK* from, BLOCK* to)
{
    SBV* seen = SBVNEW();
    int r = CanExtendLivenessAux(n, from, to, seen);
    SbvFreeList(seen);
    *(SBV**)seen = rgbvFreeList[seen->kind];
    rgbvFreeList[seen->kind] = seen;
    return r;
}

// 10b586c0
int __fastcall CanExtendLivenessAux(unsigned long n, BLOCK* from, BLOCK* stop, SBV* seen)
{
    ARC* e;
    for (e = (ARC*)from->n.preds; e; e = (ARC*)e->e.next_pred) {
        BLOCK* p = (BLOCK*)e->e.src;
        if (p == stop)
            continue;
        if (SbvTestBitCInl(seen, p->number))
            continue;
        if (SbvTestBit(B_KILL(p), n))     // defined in p: cannot extend through it
            return 0;
        SbvSetBitGInl(p->number, seen);
        if (!CanExtendLivenessAux(n, p, stop, seen))
            return 0;
    }
    return 1;
}

// 10b587a0
__declspec(noinline) void __fastcall DoExtendLiveness(SBV* set, BLOCK* from, BLOCK* to)
{
    SBV* seen = SBVNEW();
    DoExtendLivenessAux(set, from, to, seen);
    SbvFreeList(seen);
    *(SBV**)seen = rgbvFreeList[seen->kind];
    rgbvFreeList[seen->kind] = seen;
}

// 10b58800: the variables in `set` become live through every block between `from` and `stop`
void __fastcall DoExtendLivenessAux(SBV* set, BLOCK* from, BLOCK* stop, SBV* seen)
{
    ARC* e;
    for (e = (ARC*)from->n.preds; e; e = (ARC*)e->e.next_pred) {
        BLOCK* p = (BLOCK*)e->e.src;
        if (p == stop)
            continue;
        if (SbvTestBitCInl(seen, p->number))
            continue;
        SbvOr(set, B_LIVEIN(p));
        SbvOr(set, B_LIVEOUT(p));
        SbvSetBitGInl(p->number, seen);
        DoExtendLivenessAux(set, p, stop, seen);
    }
}

// 10b588e0: a forward walk of each block with the set of candidates currently live in registers: the first use of a
// candidate not live gets an OPENTERLOAD in front of it; a candidate that is defined or used in a way that cannot
// be a register is undone (UndoRegCandidate)
__declspec(noinline) int __fastcall GrgKillerTuple(TUPLE* t);
void __fastcall Enterloads(FUNC* f)
{
    SBV* undo = SBVNEW();   // candidates seen so far in this block
    SBV* live = SBVNEW();   // candidates in a register at this point
    BLOCK* b;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        u32 n;

        GrgAirlockEnterloads(f, b, 0);
        SbvCopy(B_LIVEIN(b), live);
        for (t = b->first; t != b->end; t = t->u.h.next) {
            TUPLE* l;

            if (!(t->u.h.iflags & 1))
                continue;
            SETLINE(t, f);
            if (GrgKillerTuple(t) && live->head)
                SbvFreeListInl(live);
            // ---- sources
            for (l = T_SRC(t); l; l = l->u.h.next) {
                SYM* sym;
                u32 num;
                if (T_KIND(l) != TK_REG || !IS_DUMMY_REG(l))
                    continue;
                sym = LeafCanon(l);
                num = VI(sym)->num;
                if (SbvTestBitInl(live, num)) {
                    SbvClrBitInl(undo, num);
                    continue;
                }
                if (SbvTestBitInl(undo, num)) {
                    UndoRegCandidate(f, sym, t);
                    SETLINE(t, f);
                } else
                    SbvSetBitInl(num, undo);
                if (!Wvm_flag && (LF_FL(l) & 0x20) && T_OP(t) == OP_LEA)
                    SbvClrBitInl(undo, VI(sym)->num);
                SbvSetBitInl(VI(sym)->num, live);
                VI(sym)->u10.lastDef = CmdInsertEnter(sym, &DummyGlobreg, t);
            }
            // ---- destinations
            for (l = T_DST(t); l; l = l->u.h.next) {
                switch (T_KIND(l)) {
                case TK_REG: {
                    SYM* sym;
                    TY ty;
                    int isBad;
                    if (!IS_DUMMY_REG(l))
                        break;
                    sym = LeafCanon(l);
                    num_label:
                    n = VI(sym)->num;
                    if (SbvTestBitInl(undo, n)) {
                        UndoRegCandidate(f, sym, t);
                        SETLINE(t, f);
                    } else if ((LF_FL(l) & 0xf) == 0)
                        SbvSetBitInl(n, undo);
                    ty = l->u.h.type;
                    isBad = 0;
                    if ((ty >> 12) == 5) {
                        if ((ty & 0xfff) == 4) {
                            isBad = (CurFunc->pragstat >> 12) & 1;
                            if (isBad)
                                warning(3, 0x2e2);
                        } else if ((ty & 0xfff) == 8)
                            isBad = (CurFunc->pragstat >> 7) & 1;
                    }
                    if (!isBad)
                        SbvSetBitInl(VI(sym)->num, live);
                    else
                        SbvClrBitInl(live, VI(sym)->num);
                    VI(sym)->u10.lastDef = t;
                    if (T_OP(t) == OPENTERLOAD)
                        break;
                    VI(sym)->nDefs++;
                    if (sym->base->equivNext) {
                        SYM* m;
                        for (m = sym->base; m; m = m->equivNext)
                            if (m != sym && SYMS_OVERLAP(sym, m) && m->vinfo && VI(m)->num)
                                SbvClrBitInl(live, VI(m)->num);
                    }
                    break;
                }
                case TK_SYM: {
                    SYM* sym = LF_SYM(l);
                    SYM* m;
                    if (sym->vinfo && VI(sym)->num)
                        SbvClrBitInl(live, VI(sym)->num);
                    if (sym->base->equivNext)
                        for (m = sym->base; m; m = m->equivNext)
                            if (m != sym && SYMS_OVERLAP(sym, m) && m->vinfo && VI(m)->num)
                                SbvClrBitInl(live, VI(m)->num);
                    break;
                }
                case TK_INDIR:
                case TK_SYMSET: {
                    PASITER it;
                    SYM* s;
                    u32 pas = T_KIND(l) == TK_INDIR ? l->u.mem.pas : (u32)l->u.sym.u.sym;
                    if (T_KIND(l) == TK_SYMSET && (LF_FL(l) & 0x40) && GRG_ONLY_DST_VOLATILE(t))
                        break;
                    it.n = PointsAtSets[PasIndex(pas)];
                    it.save = 0;
                    while ((s = PasNext(&it)) != 0)
                        if (s->vinfo && VI(s)->fields)
                            SbvMinus(VI(s)->fields, live);
                    break;
                }
                }
            }
        }
        SbvMinus(B_LIVEOUT(b), undo);
        if (undo->head) {
            for (n = SbvNext(undo); n != -1; n = SbvNext(0))
                UndoRegCandidate(f, BitNumToSym[n], 0);
            SbvFreeListInl(undo);
            for (t = T_PREV(b->end); !(t->u.h.iflags & 1) && T_KIND(t) != TK_BLOCK; t = T_PREV(t))
                ;
            SETLINE(t, f);
        }
        B_LIFEIN(b) = 0;
        B_LIFEOUT(b) = 0;
    }
    SBVFREE(live);
    SBVFREE(undo);
}

// 10b59320: for every predecessor arc whose source has other successors (or is a catch-ret block) and where the
// block needs variables the source does not have live out, put the enterloads in an airlock block on the arc
// (mode != 0: after colouring, with GLOBREGs instead of syms)
// regs: f, b, mode on the stack
void __fastcall GrgAirlockEnterloads(FUNC* f, BLOCK* b, int mode)
{
    ARC* e = (ARC*)b->n.preds;
    BLOCK* airlock = 0;
    SBV* tmp;
    ARC* next;
    TUPLE* br = 0;

    if (!e || !e->e.next_pred)
        return;
    tmp = SBVNEW();
    do {
        BLOCK* src;
        u32 n;
        next = (ARC*)e->e.next_pred;
        SbvCopy(B_LIVEIN(b), tmp);
        SbvMinus(B_LIVEOUT((BLOCK*)e->e.src), tmp);
        if (tmp->head) {
            src = (BLOCK*)e->e.src;
            if (src->n.succs->next_succ != 0 || (src->n.flags & 0x1000000)) {
                if (airlock) {
                    SBV* s2 = SBVNEW();
                    TUPLE* t;
                    for (t = airlock->first->u.h.next; t != airlock->end; t = t->u.h.next) {
                        if (T_OP(t) == OPENTERLOAD) {
                            u32 id = mode == 0 ? VI(LF_SYM(T_DST(t)))->num : ((GLOBREG*)LF_REG(T_DST(t)))->id;
                            SbvSetBitGInl(id, s2);
                        }
                    }
                    if (SbvCmp(tmp, s2)) {
                        // same set as the airlock made for the previous arc: share it
                        TUPLE* p;
                        TUPLE* lab;
                        TUPLE* tgt = b->first->u.h.next;
                        SbvFree(s2);
                        while (T_KIND(tgt) == TK_SPLITPOINT)
                            tgt = tgt->u.h.next;
                        for (p = T_PREV(src->end); p; p = T_PREV(p)) {
                            int stop;
                            if (!((1 << (T_KIND(p) & 31)) & 0x140000))
                                stop = T_KIND(p) != TK_SPLITPOINT;
                            else {
                                br = (TUPLE*)FgIsTransferTarget(p, tgt);
                                stop = br != 0;
                            }
                            if (stop)
                                break;
                        }
                        lab = airlock->first->u.h.next;
                        while (T_KIND(lab) == TK_SPLITPOINT)
                            lab = lab->u.h.next;
                        if (T_KIND(lab) != TK_LABEL) {
                            SSR_LABEL* nl = newlabel();
                            lab = TupMakeLabel(nl);
                            TupInsertAfter(airlock->first, lab);
                            lab->u.ins.x20.bb = airlock;
                            lab->u.ins.line = airlock->first->u.ins.line;
                        }
                        TupReplaceBranchTarget(lab, br, (int)br);
                        FgChangeSink(e, airlock, f);
                        goto nextarc;
                    }
                    SbvFree(s2);
                }
                airlock = FgInsertAirlockBlock(e, f, src, b);
                B_LIVEIN(airlock) = SbvCreateFrom(B_LIVEIN(b));
                SbvAnd(B_LIVEOUT(src), B_LIVEIN(airlock));
                B_LIVEOUT(airlock) = SbvCreateFrom(B_LIVEIN(airlock));
                airlock->f17e = b->f17e;
                airlock->loop = b->loop;
                if (mode) {
                    B_PRESENT(airlock) = SbvCreateFrom(B_LIVEIN(airlock));
                    B_LIFEIN(airlock) = SbvCreateFrom(B_LIFEIN(b));
                    SbvAnd(B_LIFEOUT(src), B_LIFEIN(airlock));
                    B_LIFEOUT(airlock) = SbvCreateFrom(B_LIFEIN(airlock));
                    B_TAKEN(airlock) = SBVNEW();
                    SbvCopy(B_LIFEIN(airlock), B_TAKEN(airlock));
                }
            }
            for (n = SbvNext(tmp); n != -1; n = SbvNext(0)) {
                TUPLE* en;
                if (mode == 0) {
                    SYM* sym = BitNumToSym[n];
                    en = CmdInsertEnter(sym, &DummyGlobreg, GetEnterInsertPoint(airlock, sym, f));
                } else {
                    GLOBREG* g = ColGetGlobregInl(n);
                    en = CmdInsertEnter(g->sym, g, GetEnterInsertPoint(airlock, g->sym, f));
                    if (!Wvm_flag && (en->u.h.type & 0xfff) == 1)
                        g->fl5 |= 0x80;
                }
                LF_FL2(T_DST(en)) |= 0x80;       // the destination is an airlock enterload
            }
            SbvOr(tmp, B_LIVEOUT(airlock));
            if (mode)
                SbvOr(tmp, B_PRESENT(airlock));
        }
    nextarc:
        e = next;
    } while (e);
    SbvFree(tmp);
}

// 10b597e0: this candidate cannot be a register after all: undo its enterload(s)/def conversions
// regs: f stack, sym ebx, t stack
void __fastcall UndoRegCandidate(FUNC* f, SYM* sym, TUPLE* t)
{
    TUPLE* def = VI(sym)->u10.lastDef;
    TUPLE* leaf;
    TUPLE* p;

    if (T_OP(def) == OPENTERLOAD) {
        if (*(u8*)&def->u.ins.seqno != 0) {
            T_PREV(def)->u.h.next = def->u.h.next;
            T_PREV(def->u.h.next) = T_PREV(def);
            TupFree(def);
            return;
        }
        leaf = 0;
        for (p = def->u.h.next; p; p = p->u.h.next) {
            for (leaf = T_SRC(p); leaf; leaf = leaf->u.h.next)
                if (T_KIND(leaf) == TK_REG &&
                    (LF_SYM(leaf) == sym || (LF_REG(leaf)->kind == SK_GR && LF_SYM(leaf)->canon == sym)))
                    goto found;
        }
    found:
        if (p == t)
            return;
        T_PREV(def)->u.h.next = def->u.h.next;
        T_PREV(def->u.h.next) = T_PREV(def);
        TupFree(def);
        def = p;
    } else {
        for (leaf = T_DST(def); leaf; leaf = leaf->u.h.next)
            if (T_KIND(leaf) == TK_REG &&
                (LF_SYM(leaf) == sym || (LF_REG(leaf)->kind == SK_GR && LF_SYM(leaf)->canon == sym)))
                break;
        if (LF_FL(leaf) & 0xf)
            return;
        VI(sym)->nDefs--;
        if (sym->kind == SK_TMP && sym->def == 0 && sym->base->equivNext == 0 && leaf == T_DST(def) &&
            (leaf->u.h.type & 0xf000) != 0x5000 && leaf->u.h.next == 0 && !(sym->fl6 & 2)) {
            if (CanRemoveDeadDef(def)) {
                TupRemove(def);
                return;
            }
        }
    }
    SETLINE(def, f);
    if (sym->kind != SK_COMPLEX) {
        LF_REG(leaf) = 0;
        T_KIND(leaf) = TK_SYM;
        T_OP(leaf) = SymExtractOpcode[LF_SYM(leaf)->kind];
        if ((leaf->u.h.type & 0xf000) != 0x5000) {
            if (LF_FL(leaf) & 0x20)
                LoFixIndir(def, leaf, (TUPLE*(__fastcall*)(TUPLE*, TUPLE*, TUPLE*))TupReplaceSrc);
            else
                LoLegalizeTuple(def);
        }
        return;
    }
#pragma inline_depth(0)
    GrgChangeRegToImmed(def, leaf, (int)sym);
#pragma inline_depth()
}

// 10b599b0: a constant pseudo-register operand goes back to the constant (eax = the pseudo sym)
// regs: instr, leaf on the stack, the sym passed through the third argument slot
__declspec(noinline) TUPLE* __fastcall GrgChangeRegToImmed(TUPLE* instr, TUPLE* leaf, int sym)
{
    TUPLE* c = ((SYM*)sym)->u28.leaf;
    TUPLE* nc;

    if (T_KIND(c) == TK_ICONST) {
        TY ty = leaf->u.h.type;
        nc = TupAlloc(TK_ICONST);
        T_OP(nc) = OPICONST;
        nc->u.h.type = ty;
        nc->u.icon.value = TupFixIval(c->u.icon.value, ty);
    } else
        nc = TupCopy(c);
    return TupReplaceSrc(instr, leaf, nc);
}

// 10b59a20: lifetime numbers for the candidates, built by a backward scan of each block (the live list is the chain
// of syms through SYM.hshIndirNext, the sym's curLife its open lifetime). A def closes the lifetime, a use opens
// one; syms live out of a block join the lifetimes of the matching syms live into its successors (SetUpSyms),
// so one lifetime = one set of blocks. Result: the next free lifetime number.
// NOTE (first draft): the SBV arguments Ghidra dropped are reconstructed from the data flow; the matching of the
// predecessor/successor lifetime sets (second half) follows the original's shape, not its exact order.
// regs: last block in the third slot, nsyms in the fourth
int __fastcall ComputeLifetimes(BLOCK* last, int nsyms)
{
    BLOCK* b;
    SBV* tmp;
    SBV* life;
    SYM* liveList = 0;
    int next = 1;
    SYMPOOL* pool;
    SYM* s;

    tmp = SBVNEW();
    SbvSetAll(tmp, nsyms);
    // per block: B_IN/B_OUT hold the candidates that stay live (not aliased) across the block edges
    for (b = last; b; b = (BLOCK*)b->n.prev) {
        if (!B_IN(b)) {
            B_IN(b) = SBVNEW();
            B_OUT(b) = SBVNEW();
            B_USE(b) = SBVNEW();
            B_KILL(b) = SBVNEW();
        } else {
            if (B_GEN(b)) {
                SBVFREE(B_GEN(b));
                B_GEN(b) = 0;
            }
            SbvFreeList(B_USE(b));
            SbvFreeList(B_KILL(b));
        }
        SbvCopy(tmp, B_IN(b));
        SbvMinus(GrgBvAliasedCands, B_IN(b));
        SbvAnd(B_LIVEIN(b), B_IN(b));
        SbvCopy(tmp, B_OUT(b));
        SbvMinus(GrgBvAliasedCands, B_OUT(b));
        SbvAnd(B_LIVEOUT(b), B_OUT(b));
    }
    SbvFreeList(tmp);
    SBVFREE(tmp);

    // forget the field-less syms' sets and reset every sym's lifetime state
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            SYM* m;
            if (s->kind == SK_FREE || !s->vinfo || !VI(s)->fields)
                continue;
            for (m = s->base; m; m = m->equivNext) {
                SBV* f = VI(s)->fields;
                if (m->vinfo && VI(m)->num && VI(m)->nDefs == 0)
                    SbvClrBitInl(f, VI(m)->num);
            }
            if (!VI(s)->fields->head) {
                SbvFreeHInl(VI(s)->fields);
                VI(s)->fields = 0;
            }
        }
    }

    life = SBVNEW();
    for (b = last; b; b = (BLOCK*)b->n.prev) {
        SBV* use = B_USE(b);
        SBV* def = B_KILL(b);
        SBV* loopRefs = b->loop ? b->loop->varsRef : 0;
        TUPLE* t;

        B_LIFEIN(b) = SBVNEW();
        for (t = T_PREV(b->end); t != b->first; t = T_PREV(t)) {
            TUPLE* l;
            if (!(t->u.h.iflags & 1))
                continue;
            // ---- destinations: a def closes the open lifetime
            for (l = T_DST(t); l; l = l->u.h.next) {
                SYM* sym;
                if (T_KIND(l) == TK_REG) {
                    if (LF_REG(l) != (SYM*)&DummyGlobreg)
                        continue;
                    sym = LeafCanon(l);
                    if (sym->kind != SK_COMPLEX) {
                        if (!VI(sym)->curLife) {
                            next = NewLifetime(sym, next);
                            sym->hshIndirNext = liveList;
                            if (liveList)
                                VI(liveList)->u10.prevLive = sym;
                            VI(sym)->u10.prevLive = 0;
                            liveList = sym;
                        }
                        LF_LIFE(l) = VI(sym)->curLife;
                        if (!(LF_FL(l) & 0xf)) {
                            // unlink from the live list
                            VI(sym)->curLife = 0;
                            if (sym == liveList) {
                                liveList = sym->hshIndirNext;
                                if (liveList)
                                    VI(liveList)->u10.prevLive = 0;
                            } else {
                                VI(VI(sym)->u10.prevLive)->u10.prevLive->hshIndirNext = sym->hshIndirNext;
                                if (sym->hshIndirNext)
                                    VI(sym->hshIndirNext)->u10.prevLive = VI(sym)->u10.prevLive;
                            }
                        }
                        SbvClrBitInl(use, VI(sym)->num);
                        SbvSetBitGInl(VI(sym)->num, def);
                        {
                            SYM* m;
                            for (m = sym->base; m && sym->base->equivNext; m = m->equivNext)
                                if (m != sym && SYMS_INSIDE(sym, m) && m->vinfo && VI(m)->num) {
                                    SbvClrBitInl(use, VI(m)->num);
                                    SbvSetBitGInl(VI(m)->num, def);
                                }
                        }
                    } else {
                        LF_REG(l) = (SYM*)VI(sym)->u0c.g;
                        LF_LIFE(l) = 0;
                    }
                } else if (T_KIND(l) == TK_SYM) {
                    sym = LF_SYM(l);
                    if (sym->vinfo && VI(sym)->num) {
                        SbvClrBitInl(use, VI(sym)->num);
                        SbvSetBitGInl(VI(sym)->num, def);
                    }
                    if (sym->base->equivNext) {
                        SYM* m;
                        for (m = sym->base; m; m = m->equivNext)
                            if (m != sym && SYMS_INSIDE(sym, m) && m->vinfo && VI(m)->num) {
                                SbvClrBitInl(use, VI(m)->num);
                                SbvSetBitGInl(VI(m)->num, def);
                            }
                    }
                }
            }
            // ---- sources: a use opens a lifetime
            for (l = T_SRC(t); l; l = l->u.h.next) {
                SYM* sym;
                switch (T_KIND(l)) {
                case TK_REG:
                    if (LF_REG(l) != (SYM*)&DummyGlobreg)
                        break;
                    sym = LeafCanon(l);
                    if (sym->kind == SK_COMPLEX) {
                        VI(sym)->curLife++;
                        LF_REG(l) = (SYM*)VI(sym)->u0c.g;
                        LF_LIFE(l) = 0;
                    } else {
                        if (!VI(sym)->curLife) {
                            next = NewLifetime(sym, next);
                            sym->hshIndirNext = liveList;
                            if (liveList)
                                VI(liveList)->u10.prevLive = sym;
                            VI(sym)->u10.prevLive = 0;
                            liveList = sym;
                        }
                        LF_LIFE(l) = VI(sym)->curLife;
                    }
                    break;
                case TK_SYM: {
                    SYM* m;
                    sym = LF_SYM(l);
                    for (m = sym->base; m; m = m->equivNext) {
                        if ((m == sym || (sym->offset < m->offset + m->size && m->offset < sym->offset + sym->size)) &&
                            m->vinfo && VI(m)->num > 0) {
                            SbvSetBitGInl(VI(m)->num, use);
                            if (loopRefs)
                                SbvSetBitGInl(VI(m)->num, loopRefs);
                        }
                    }
                    break;
                }
                case TK_SYMSET:
                case TK_INDIR: {
                    PASITER it;
                    SYM* ps;
                    u32 pas = T_KIND(l) == TK_INDIR ? l->u.mem.pas : (u32)l->u.sym.u.sym;
                    it.n = PointsAtSets[PasIndex(pas)];
                    it.save = 0;
                    while ((ps = PasNext(&it)) != 0)
                        if (ps->vinfo && VI(ps)->fields) {
                            SbvOr(VI(ps)->fields, use);
                            if (loopRefs)
                                SbvOr(VI(ps)->fields, loopRefs);
                        }
                    break;
                }
                }
            }
        }
        // the lifetimes still open at the top of the block are its live-in lifetimes
        {
            SYM* p;
            for (p = liveList; p; p = p->hshIndirNext)
                SbvSetBitGInl(VI(p)->curLife, B_LIFEIN(b));
        }
        // ---- join with the predecessors: what is live out of a predecessor must continue the same lifetime
        {
            ARC* e;
            BLOCK* prevBlk = (BLOCK*)b->n.prev;
            int fallsFrom = 0;
            SBV* want;
            for (e = (ARC*)b->n.preds; e; e = (ARC*)e->e.next_pred) {
                BLOCK* p = (BLOCK*)e->e.src;
                SYM* q;
                if (p == prevBlk)
                    fallsFrom = 1;
                if (!B_LIFEOUT(p)) {
                    B_LIFEOUT(p) = SbvDupInl(B_LIFEIN(b));
                } else {
                    for (q = liveList; q; q = q->hshIndirNext) {
                        LIFETIME* lf;
                        for (lf = VI(q)->u0c.lives; lf; lf = lf->next)
                            if (SbvAnyCommon(B_LIFEOUT(p), lf->blocks)) {
                                SbvSetBitGInl(VI(q)->curLife, lf->blocks);
                                break;
                            }
                        if (!lf)
                            SbvSetBitGInl(VI(q)->curLife, B_LIFEOUT(p));
                    }
                }
            }
            // the lifetimes of the live-out set of the lexically previous block seed this block's scan
            if (prevBlk) {
                if (!fallsFrom) {
                    for (s = liveList; s; s = s->hshIndirNext)
                        VI(s)->curLife = 0;
                    liveList = 0;
                    if (!B_LIFEOUT(prevBlk))
                        B_LIFEOUT(prevBlk) = SBVNEW();
                    want = B_LIFEOUT(prevBlk);
                    next = 0 ? 0 : next;
                    liveList = SetUpSyms(liveList, B_LIVEOUT(prevBlk), want, &next);
                } else {
                    SBV* d = SBVNEW();
                    SbvCopy(B_LIVEOUT(prevBlk), d);
                    SbvMinus(B_LIVEIN(b), d);
                    liveList = SetUpSyms(liveList, d, B_LIFEOUT(prevBlk), &next);
                    SBVFREE(d);
                }
            }
        }
    }
    SBVFREE(life);
    // globals memory syms are live out of everything: merge their field sets into the block sets
    {
        PASNODE* g;
        for (g = UnknownGlobMemSym->pasList; g; g = g->next)
            if (g->sym->vinfo && VI(g->sym)->fields)
                SbvOr(VI(g->sym)->fields, B_USE(last));
        for (g = KnownGlobMemSym->pasList; g; g = g->next)
            if (g->sym->vinfo && VI(g->sym)->fields)
                SbvOr(VI(g->sym)->fields, B_USE(last));
    }
    // the dataflow sets move back: liveIn/liveOut become the in/out sets, the temporaries go
    for (b = last; b; b = (BLOCK*)b->n.prev) {
        SBVFREE(B_IN(b));
        B_IN(b) = B_LIVEIN(b);
        B_LIVEIN(b) = 0;
        SBVFREE(B_OUT(b));
        B_OUT(b) = B_LIVEOUT(b);
        B_LIVEOUT(b) = 0;
    }
    return next;
}

// 10b5a8f0: start a new lifetime of the sym: a fresh block-number set holding the number, pushed on the sym's list
// regs: sym ebx, number esi; returns the next free number
int __fastcall NewLifetime(SYM* s, int n)
{
    LIFETIME* life = (LIFETIME*)getmem(7, sizeof(LIFETIME));
    SBV* set = SBVNEW();

    life->blocks = set;
    SbvSetBitGInl(n, set);
    life->next = VI(s)->u0c.lives;
    VI(s)->u0c.lives = life;
    VI(s)->curLife = n;
    return n + 1;
}

// 10b5a970: walk the syms in `set`: chain them into the live list (SYM.hshIndirNext / vinfo prevLive) and give each a
// lifetime number: reuse a lifetime of the sym that shares a bit with `lives`, else start a new one
// regs: prev, lives, next on the stack (and the set in eax); returns the last sym
SYM* __fastcall SetUpSyms(SYM* prev, SBV* set, SBV* lives, int* next)
{
    int n = *next;
    u32 bit;

    for (bit = SbvNextInl(set); bit != -1; bit = SbvNextInl(0)) {
        SYM* sym = BitNumToSym[bit];
        LIFETIME* life;

        sym->hshIndirNext = prev;
        if (prev)
            VI(prev)->u10.prevLive = sym;
        VI(sym)->u10.prevLive = 0;
        if (lives->head) {
            for (life = VI(sym)->u0c.lives; life; life = life->next) {
                int c = SbvFirstBitCommon(lives, life->blocks);
                if (c != -1) {
                    VI(sym)->curLife = c;
                    goto done;
                }
            }
        }
        SbvSetBitGInl(n, lives);
        {
            LIFETIME* nl = (LIFETIME*)getmem(7, sizeof(LIFETIME));
            nl->blocks = SBVNEW();
            SbvSetBitGInl(n, nl->blocks);
            nl->next = VI(sym)->u0c.lives;
            VI(sym)->u0c.lives = nl;
        }
        VI(sym)->curLife = n;
        n++;
    done:
        prev = sym;
    }
    *next = n;
    return prev;
}

// 10b5abe0: drop the immediate candidates that never got a lifetime, then make a GLOBREG for every lifetime of
// every candidate sym; lifeToSym[n] (really GLOBREG*) maps lifetime numbers to them
void __fastcall CreateGlobregs(SYM** lifeToSym)
{
    GLOBREG** map = (GLOBREG**)lifeToSym;
    u32 i;
    SYMPOOL* pool;
    SYM* s;

    for (i = 0; i < 64; i++) {
        IMMEDNODE* e;
        for (e = ImmedHashTable[i]; e; e = e->next) {
            SYMVINFO* vi;
            GLOBREG* g;
            int cls;
            SYM* sy = e->sym;
            if (PogoFlag == 2 && sy->kind != SK_COMPLEX)
                continue;
            vi = VI(sy);
            if (vi->curLife >= 1)
                continue;
            g = vi->u0c.g;
            cls = RegClass[g->sym->ty >> 12];
            vi->u0c.g = 0;
            ColRemoveGlobregFromHashTable(g, 0);
            SbvClrBitInl(NewGlobregs[cls], g->id);
        }
    }
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = pool->slot; s < pool->bump; s++) {
            LIFETIME* life;
            if (s->kind == SK_FREE || !s->vinfo)
                continue;
            for (life = VI(s)->u0c.lives; life; life = life->next) {
                GLOBREG* g = GrgNewGlobreg(s);
                u32 bit;
                for (bit = SbvNext(life->blocks); bit != -1; bit = SbvNextInl(0))
                    map[bit] = g;
                if (life->blocks)
                    SBVFREE(life->blocks);
            }
        }
    }
}

// 10b5ae50: the lifetimes become GLOBREGs: every candidate leaf gets the GLOBREG of its lifetime, the block's live
// sets are converted from lifetime numbers to GLOBREG ids, and a def that is live-out (or an airlock/volatile
// case) gets an exit store (CmdInsertExit). lifeToGlob comes from CreateGlobregs.
// regs: f in the third slot, lifeToGlob in the fourth
void __fastcall RewriteAsGlobregs(FUNC* f, GLOBREG** lifeToGlob)
{
    BLOCK* b;
    int ord = 0;

    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        SBV* liveOut;
        SBV* liveIn;
        SBV* lifeOutOld;
        TUPLE* t;
        u32 n;

        // the per-block scratch sets of ComputeLifetimes go
        SBVFREE(B_USE(b));
        B_USE(b) = 0;
        SBVFREE(B_KILL(b));
        B_KILL(b) = 0;
        if (B_GEN(b)) {
            SBVFREE(B_GEN(b));
            B_GEN(b) = 0;
        }
        // live-out: lifetime numbers -> GLOBREG ids (the old +0x3c becomes the new +0x4c)
        liveOut = B_OUT(b);
        lifeOutOld = B_LIVEOUT(b);
        B_OUT(b) = 0;
        B_LIVEOUT(b) = liveOut;
        for (n = SbvNextInl(B_LIFEOUT(b)); n != -1; n = SbvNextInl(0)) {
            GLOBREG* g = lifeToGlob[n];
            if (!g->firstBlk)
                g->firstBlk = b;
            SbvSetBitInl(g->id, liveOut);
        }
        // walk the instructions backwards, numbering them
        for (t = T_PREV(b->end); t != b->first; ) {
            TUPLE* l;
            TUPLE* tprev = T_PREV(t);
            if (t->u.h.iflags & 1) {
                SETLINE(t, f);
                ord++;
                for (l = T_DST(t); l; l = l->u.h.next) {
                    if (T_KIND(l) == TK_REG && LF_REG(l) == (SYM*)&DummyGlobreg) {
                        SYM* sym = LeafCanon(l);
                        GLOBREG* g = lifeToGlob[LF_LIFE(l)];
                        LF_REG(l) = (SYM*)g;
                        g->defOrd = ord;
                        if (T_OP(t) == OPENTERLOAD) {
                            LF_LIFE(l) = 0;
                        } else if (SbvTestBitCInl(liveOut, g->id) || (LF_FL2(l) & 8) || (sym->canon ? 0 : 0) ||
                                   (sym->base->fl6 & 1)) {
                            TUPLE* ex;
                            LF_LIFE(l) = 0;
                            ex = CmdInsertExit(sym, g, t);
                            if ((LF_FL2(l) & 8) || (sym->base->fl6 & 1))
                                LF_FL2(T_DST(ex)) |= 8;
                        }
                    }
                }
                for (l = T_SRC(t); l; l = l->u.h.next) {
                    switch (T_KIND(l)) {
                    case TK_REG:
                        if (LF_REG(l) == (SYM*)&DummyGlobreg) {
                            GLOBREG* g = lifeToGlob[LF_LIFE(l)];
                            LF_LIFE(l) = 0;
                            LF_REG(l) = (SYM*)g;
                            if (!g->lastBlk)
                                g->lastBlk = b;
                        }
                        break;
                    default:
                        break;
                    }
                }
            }
            t = tprev;
        }
        SBVFREE(lifeOutOld);
        // live-in likewise (the old +0x38 becomes the new +0x48)
        liveIn = B_IN(b);
        B_LIVEIN(b) = liveIn;
        B_IN(b) = 0;
        for (n = SbvNextInl(B_LIFEIN(b)); n != -1; n = SbvNextInl(0)) {
            GLOBREG* g = lifeToGlob[n];
            if (!g->firstBlk)
                g->firstBlk = b;
            SbvSetBitInl(g->id, liveIn);
        }
        if (B_LIFEIN(b)) {
            SBVFREE(B_LIFEIN(b));
            B_LIFEIN(b) = 0;
        }
        b->n.flags &= ~1u;
        if (B_LIFEOUT(b)) {
            SBVFREE(B_LIFEOUT(b));
            B_LIFEOUT(b) = 0;
        }
    }
}

// 10b5b6c0: operands of the instructions in the new blocks that are still dummy-register syms become the GLOBREG
// of their sym (one per sym, made on first sight; the sym's +0x38 remembers it)
void __fastcall RewriteNewBLTsAsGlobregs(FUNC* f)
{
    BLOCK* b;
    TUPLE* t;

    t = 0;
    b = (BLOCK*)f->fg->g.first;
    for (; b; b = (BLOCK*)b->n.next) {
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            TUPLE* l;
            if (!(t->u.h.iflags & 1))
                continue;
            /* SETLINE with a barrier between test and use forces a reload; cl then emits cmp word [mem],0 */
            if (T_LINE(t)) {
                _ReadWriteBarrier();
                LineOffset = T_LINE(t);
                LineNumber = f->baseLine + LineOffset;
            }
            for (l = T_DST(t); l; l = l->u.h.next) {
                GLOBREG* g;
                SYM* sym;
                TUPLE* o;
                if (T_KIND(l) != TK_REG || !(LF_REG(l)->fl7 & 0x40))
                    continue;
                sym = LF_REG(l);
                for (o = T_SRC(t); o; o = o->u.h.next)
                    if (T_KIND(o) == TK_REG && LF_REG(o) == sym) {
                        g = (GLOBREG*)sym->canon;
                        goto have;
                    }
                g = GrgNewGlobreg(LF_SYM(l));
                sym->canon = (SYM*)g;
                if (!g->firstBlk)
                    g->firstBlk = b;
                g->lastBlk = b;
            have:
                LF_REG(l) = (SYM*)g;
            }
            for (l = T_SRC(t); l; l = l->u.h.next)
                if (T_KIND(l) == TK_REG && (LF_REG(l)->fl7 & 0x40))
                    LF_REG(l) = (SYM*)LF_REG(l)->canon;
        }
    }
}

// 10b5b7b0: a new GLOBREG for the (canonical) sym, hashed by id and entered in the class's new-globreg set
// regs: sym in eax
GLOBREG* __fastcall GrgNewGlobreg(SYM* sym)
{
    GLOBREG* g;
    int cls;

    if (sym->canon)
        sym = sym->canon;
    if (FreeGlobs) {
        g = FreeGlobs;
        FreeGlobs = FreeGlobs->hashNext;
    } else {
        g = (GLOBREG*)getmem(14, sizeof(GLOBREG));
        g->id = NextGlobregNum++;
    }
    g->fl5 |= 1;
    g->self = g;
    g->kind = 2;
    g->sym = sym;
    cls = RegClass[sym->ty >> 12];
    _ReadWriteBarrier();
    g->avail = SBVNEW();
    SbvCopy(ClassAvailRegs[cls], g->avail);
    SbvSetBitGInl(g->id, NewGlobregs[cls]);
    g->hashNext = GlobregHash[g->id & 0x3ff];
    GlobregHash[g->id & 0x3ff] = g;
    return g;
}

// 10b5b890: the n-th destination of an op-assign tuple (n counted from 1)
__declspec(noinline) TUPLE* __fastcall GrgGetOpeqDst(TUPLE* t, unsigned char n)
{
    TUPLE* l = T_DST(t);
    if (n > 1) {
        unsigned char k = n - 1;
        int m = k;
        do {
            --m;
            l = l->u.h.next;
        } while (m);
    }
    return l;
}

// 10b5b8b0: each loop gets the set of candidates referenced in it (everything not live-through?) and single-block
// loops that qualify are chained on SingleBlockLoops (for the later forcing of single-block lifetimes)
void __fastcall InitLoopRefdSyms(LOOP* l, unsigned long nsyms)
{
    SBV* tmp = SBVNEW();

    for (; l; l = l->next) {
        SBV* refd = SBVNEW();
        l->varsRef = refd;
        SbvSetAll(refd, nsyms);
        if (!(l->flags & 1) && !LoopSharesExits(l) && !LoopTailsBadFlow(l)) {
            LOOPEXIT* x;
            BLOCK* b;
            TUPLE* t;
            SbvCopy(l->head->liveIn, tmp);
            for (x = l->exits; x; x = x->next)
                SbvAnd(x->block->liveOut, tmp);
            SbvMinus(tmp, refd);
            if (l->head == l->tail) {
                b = l->head;
                for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
                    TUPLE* c;
                    if (!(t->u.h.iflags & 1) || !(c = T_SRC(t)))
                        continue;
                    if (T_KIND(c) == TK_BRANCH && T_OP(c) == 0x27c &&
                        T_KIND(c->u.instr.dst->u.h.next) == TK_REG) {
                        SBV* fields = ((SYM*)LF_SYM(c->u.instr.dst))->vinfo ? VI(LF_SYM(c->u.instr.dst))->fields : 0;
                        if (fields && !SbvTestBit(fields, VI(LF_SYM(c->u.instr.dst))->num) &&
                            SbvTestBit(l->head->liveIn, VI(LF_SYM(c->u.instr.dst))->num))
                            break;
                    }
                }
                if (t != b->end) {
                    l->subsume = (struct GOPTLIST*)SingleBlockLoops;
                    SingleBlockLoops = (int)l;
                }
            }
        }
        InitLoopRefdSyms(l->child, nsyms);
    }
    SbvFreeHInl(tmp);
}

// 10b5ba50: does some enclosing loop exit through one of this loop's exit blocks
int __fastcall LoopSharesExits(LOOP* l)
{
    LOOP* o;
    for (o = l->parent; o; o = o->parent) {
        LOOPEXIT* a;
        for (a = o->exits; a; a = a->next) {
            LOOPEXIT* b;
            for (b = l->exits; b; b = b->next)
                if (a->block == b->block)
                    return 1;
        }
    }
    return 0;
}

// 10b5baa0: an exit block with no number yet, or one with a successor outside the loop that is numbered before it
int __fastcall LoopTailsBadFlow(LOOP* l)
{
    LOOPEXIT* x;
    for (x = l->exits; x; x = x->next) {
        ARC* e;
        int num = x->block->number;
        if (num < 0)
            return 1;
        for (e = (ARC*)x->block->n.succs; e; e = (ARC*)e->e.next_succ) {
            BLOCK* p = (BLOCK*)e->e.dst;
            if (p->loop != l && p->number < num)
                return 1;
        }
    }
    return 0;
}

// 10b5baf0: each loop's referenced set is added to its parent's
void __fastcall PropagateRefsUp(LOOP* l)
{
    for (; l; l = l->next) {
        PropagateRefsUp(l->child);
        if (l->parent)
            SbvOr(l->varsRef, l->parent->varsRef);
    }
}

// 10b5bb20: the (canonical) candidate sym is marked referenced in the loop and every enclosing loop
// regs: loop, sym on the stack
void __fastcall GrgUpdateLoopRefs(LOOP* l, SYM* sym)
{
    if (!sym->vinfo || sym->kind == SK_COMPLEX)
        return;
    if (sym->canon)
        sym = sym->canon;
    do {
        SbvSetBitInl(VI(sym)->num, l->varsRef);
        l = l->parent;
    } while (l);
}

// 10b5bbb0: the dead def `t` can go when none of its register sources is a physical register and every temp source
// is itself only fed by plain pseudo-registers that are referenced again; it then turns the sources into OPREFERENCE
// (0x2d9) placeholders / removes the single-use temp defs
// regs: t on the stack
// CanRemoveDeadDef inlines TupAlloc(TK_INSTR) as in the original (free list [0x34]/[0x38], memset 0x34)
__forceinline static TUPLE* TupAllocInstrInl(void)
{
    TUPLE* t = TupSizeFreeList[0x34];
    if (t) {
        TupSizeFreeList[0x34] = t->u.h.next;
    } else if ((t = TupSizeFreeList[0x38]) != 0) {
        TupSizeFreeList[0x38] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, 0x34);
        goto made;
    }
    memset(t, 0, 0x34);
made:
    t->u.h.iflags |= 1;
    return t;
}
int __fastcall CanRemoveDeadDef(TUPLE* t)
{
    TUPLE* l;
    TUPLE* d;

    for (l = T_SRC(t); l; l = l->u.h.next) {
        SYM* s;
        if (((1 << (T_KIND(l) & 31)) & 0x7e) && (LF_FL(l) & 0x40))
            return 0;
        if (T_KIND(l) != TK_REG)
            continue;
        s = LF_SYM(l);
        if (s->kind == SK_REG)
            return 0;
        if (s->kind == SK_GR) {
            if (!IsSymRefd(LF_REG(l), T_PREV(t)))
                return 0;
        } else {
            TUPLE* m;
            d = (s->fl7 & 0x40) ? TupFindDefSymBBLimited(t, s, &d, 0x7fffffff) : s->def;
            if (T_DST(d)->u.h.next != 0)
                return 0;
            for (m = T_SRC(d); m; m = m->u.h.next) {
                if (((1 << (T_KIND(m) & 31)) & 0x7e) && (LF_FL(m) & 0x40))
                    return 0;
                if (T_KIND(m) == TK_REG) {
                    if (LF_SYM(m)->kind != SK_GR)
                        return 0;
                    if (!IsSymRefd(LF_REG(m), T_PREV(d)))
                        return 0;
                }
            }
        }
    }
    for (l = T_SRC(t); l; l = l->u.h.next) {
        if (T_KIND(l) != TK_REG)
            continue;
        if (LF_SYM(l)->kind == SK_REG) {
            TUPLE* r = TupAllocInstrInl();
            T_LINE(r) = LineOffset;
            T_OP(r) = 0x2d9;
            r->u.h.type = l->u.h.type;
            TupAppendSrc(r, 0);
            r->u.h.next = t->u.h.next;
            t->u.h.next = r;
            T_PREV(r) = t;
            T_PREV(r->u.h.next) = r;
        } else if (LF_SYM(l)->kind == SK_TMP) {
            SYM* s = LF_SYM(l);
            TUPLE* dd = (s->fl7 & 0x40) ? TupFindDefSymBBLimited(t, s, &dd, 0x7fffffff) : s->def;
            T_PREV(dd)->u.h.next = dd->u.h.next;
            T_PREV(dd->u.h.next) = T_PREV(dd);
            TupFree(dd);
        }
    }
    return 1;
}

// 10b5bdc0: the narrower overlapping sym (inside `s`, same register class) that a field `base`...: the smallest sym
// of the same base that `s` fits in and that is itself a register candidate type; 0 under -wvm
// regs: s eax, base on the stack
SYM* __fastcall FindMapSym(SYM* s, SYM* base)
{
    SYM* best = 0;
    int size = base->size;
    int smallOk;

    if (Wvm_flag)
        return 0;
    smallOk = !(size >= 4 || (base->ty >> 12) == 5 || (base->ty >> 12) == 12 || (base->ty >> 12) == 13 ||
                (base->ty >> 12) == 14 || (base->ty >> 12) == 15);
    if ((smallOk || size <= 8) && (size < s->size || base->kind == SK_TMP) && s->vinfo == 0) {
        do {
            if (s != base) {
                u32 ty = s->ty >> 12;
                if (TyAttrTab[TyGetIndex(s->ty)][0] &&
                    ((smallOk && ty != 5 && ty != 12 && ty != 13 && ty != 14 && ty != 15) ||
                     (size < 9 && (ty == 13 || ty == 14 || ty == 15) && ty == (u32)(base->ty >> 12)))) {
                    int so = s->offset, bo = base->offset;
                    if (so <= bo && bo + size <= so + s->size && size < s->size &&
                        (bo == so || (bo == so + 1 && size == 1)) && (!best || s->size > best->size))
                        best = s;
                }
            }
            s = s->equivNext;
        } while (s);
        return best;
    }
    return 0;
}

// 10b5bf40: is the sym referenced as a source by this instruction or any earlier one (back to the first with
// no iflags bit 0)
// regs: sym in esi
int __fastcall IsSymRefd(SYM* sym, TUPLE* t)
{
    while (t->u.h.iflags & 1) {
        TUPLE* l;
        for (l = T_SRC(t); l; l = l->u.h.next)
            if (T_KIND(l) == TK_REG && LF_SYM(l) == sym)
                return 1;
        t = T_PREV(t);
    }
    return 0;
}

// 10b5bf80: make the line number current: the nearest tuple at or before `t` that has one, else clear t's own
void __fastcall GrgSetLineNum(TUPLE* t, FUNC* f)
{
    TUPLE* p;
    for (p = t; p; p = T_PREV(p))
        if (T_LINE(p))
            goto have;
    for (p = t; p; p = T_PREV(p))
        if (T_LINE(p))
            goto have;
    p = t;
    T_LINE(t) = 0;
    _ReadWriteBarrier();
    if (!T_LINE(p))
        return;
have:
    LineOffset = T_LINE(p);
    LineNumber = f->baseLine + LineOffset;
}

// 10b5bfe0: instructions that can write any candidate (calls and the like): all enregistered values are dead after
int __fastcall GrgKillerTuple(TUPLE* t)
{
    if (T_KIND(t) == TK_EHINSTR || T_OP(t) == 0x2c1) {
        switch (T_OP(t)) {
        case 0x2c1: case 0x2d1: case 0x2d3: case 0x2d5: case 0x2d7:
        case 0x2d8: case 0x2e0: case 0x2e8: case 0x2e9: case 0x2eb:
            return 1;
        }
    }
    return 0;
}

// 10b5c050: ImmedHashTable bucket of an immediate-candidate key: leaf == 0: the sym's own id; else by the kind of
// leaf (reg: the constant it stands for / sym number)
// regs: leaf eax, sym on the stack
unsigned int __fastcall GrgImmedTupleHashNullProbe(void);
unsigned int __fastcall GrgImmedTupleHashNullProbe(void) { return GrgImmedTupleHash(0, 0); }
unsigned int __fastcall GrgImmedTupleHash(TUPLE* leaf, SYM* sym)
{
    TUPLE* c;
    u8 kind;
    if (!leaf)
        return ((GLOBREG*)sym)->id & 0x3f;     // (the stack argument is the key's id holder)
    if (T_KIND(leaf) == TK_REG && (c = (TUPLE*)LF_SYM(leaf)->u28.leaf) != 0)
        leaf = c;
    kind = T_KIND(leaf);
    if (kind == TK_ICONST)
        return (unsigned)leaf->u.icon.value & 0x3f;
    if (kind == TK_DATAADDR)
        return *(unsigned*)((u8*)leaf->u.sym.u.sym->base->ssr + 0x28) & 0x3f;
    if (kind == TK_REG)
        return (unsigned)((GLOBREG*)LF_SYM(leaf))->id & 0x3f;
    return (unsigned)leaf->u.sym.u.sym->u28.leaf & 0x3f;
}

// 10b5c0c0: the closest dominator of `b` that comes before it: the dominators common to the arc source and b,
// the highest-numbered below b's number (or the block after it when that block's first instruction is a loop
// guard)
BLOCK* __fastcall GrgFindNearestDominator(FBV* dom, BLOCK* b, ARC* a)
{
    FBV* sd = ((BLOCK*)a->e.src)->dom;
    u64* x = (u64*)dom->bits;
    u64* y = (u64*)sd->bits;
    int words = (sd->nbits + 63) >> 6;
    int best = -1;
    int i;
    BLOCK* p;

    while (words--)
        *x++ &= *y++;
    for (i = FbvNext(dom); i != -1; i = FbvNext(dom))
        best = i;
    if (best < b->number) {
        TUPLE* t;
        for (p = (BLOCK*)b->n.prev; p && p->number != best; p = (BLOCK*)p->n.prev)
            ;
        t = T_PREV(p->end);
        if (T_KIND(t) == 0x12 && T_KIND(T_PREV(t)) == 0x1a && T_SRC(t)->u.h.next != 0)
            p = (BLOCK*)p->n.prev;
        return p;
    }
    return 0;
}

// ImmedHashTable lookup/create for the key sym of an immediate-candidate operand
static IMMEDNODE* ImmedNode(TUPLE* leaf, SYM* key)
{
    u32 h = GrgImmedTupleHash(leaf, key);
    IMMEDNODE* e;
    for (e = ImmedHashTable[h]; e; e = e->next)
        if (e->sym == key)
            return e;
    e = (IMMEDNODE*)getmem(7, sizeof(IMMEDNODE));
    h = GrgImmedTupleHash(leaf, key);
    e->next = ImmedHashTable[h];
    ImmedHashTable[h] = e;
    e->sym = key;
    return e;
}

// 10b5c160: -pogo, /Ot: weigh each constant / global candidate by its profile count: uses as a memory operand cost
// useCost, the enterloads enterCost; a candidate whose enterloads outweigh its uses is not worth a register, so its
// enterload is removed (or, for a constant that cannot be an immediate, re-materialised with a temp)
// regs: f in the third slot
static __forceinline u32 ImmHashInl(TUPLE* h)
{
    if (T_KIND(h) == TK_ICONST)
        return (unsigned)h->u.icon.value & 0x3f;
    if (T_KIND(h) == TK_DATAADDR)
        return *(unsigned*)((u8*)h->u.sym.u.sym->base->ssr + 0x28) & 0x3f;
    if (T_KIND(h) == TK_REG)
        return (unsigned)((GLOBREG*)LF_SYM(h))->id & 0x3f;
    return (unsigned)h->u.sym.u.sym->u28.leaf & 0x3f;
}

static __forceinline IMMEDNODE* ImmedNodeLk(TUPLE* leaf, SYM* key)
{
    IMMEDNODE* e;
    e = ImmedHashTable[GrgImmedTupleHash(leaf, key)];
    while (e && e->sym != key)
        e = e->next;
    if (!e) {
        u32 hh = GrgImmedTupleHash(leaf, key);
        e = (IMMEDNODE*)getmem(7, sizeof(IMMEDNODE));
        e->next = ImmedHashTable[hh];
        ImmedHashTable[hh] = e;
        e->sym = key;
    }
    return e;
}

void __fastcall GrgSpillCheapSyms(FUNC* f)
{
    SBV* doomed = SBVNEW();     // candidates to drop
    SBV* avail = SBVNEW();      // candidates still available while walking a block backwards
    SBV* seen = SBVNEW();
    BLOCK* b;
    int i;

    // pass 1: collect the weights
    for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
        TUPLE* t;
        SbvCopy(B_LIVEIN(b), avail);
        for (t = T_PREV(b->end); t != b->first; t = T_PREV(t)) {
            TUPLE* l;
            SYM* key;
            IMMEDNODE* e;
            if (!(t->u.h.iflags & 1))
                continue;
            SETLINE(t, f);
            if (T_OP(t) == OPENTERLOAD) {
                SYM* s = LF_SYM(T_DST(t));
                key = s->canon ? s->canon : s;
                if (key->kind == SK_COMPLEX || key->kind == 7 || key->kind == 8) {
                    e = ImmedNodeLk(T_DST(t), key);
                    e->enterCost += b->count;
                    e->nEnters++;
                }
            } else {
                TUPLE* l2;
                for (l2 = T_DST(t); l2; l2 = l2->u.h.next) {
                    SYM* s;
                    SYM* m;
                    if (T_KIND(l2) == TK_REG && LF_REG(l2)->kind == SK_GR) {
                        s = LF_SYM(l2);
                        key = s->canon ? s->canon : s;
                        if (key->kind == 7 || key->kind == 8)
                            ImmedNodeLk(l2, key)->inSyms = 1;
                    } else if (T_KIND(l2) != TK_SYM)
                        continue;
                    else
                        s = LF_SYM(l2);
                    for (m = s->base; m; m = m->equivNext)
                        if (SYMS_INSIDE(s, m) && m->vinfo && VI(m)->num)
                            SbvClrBitInl(avail, VI(m)->num);
                }
                SbvFreeListInl(seen);
                for (l = T_SRC(t); l; l = l->u.h.next) {
                    SYM* s;
                    SYM* kk;
                    if (T_KIND(l) != TK_REG || LF_REG(l)->kind != SK_GR)
                        continue;
                    s = LF_SYM(l);
                    kk = s->canon ? s->canon : s;
                    if (kk->kind == SK_COMPLEX || kk->kind == 7 || kk->kind == 8) {
                        TUPLE* h = s->u28.leaf ? (TUPLE*)s->u28.leaf : l;
                        i64 w;
                        for (e = ImmedHashTable[ImmHashInl(h)]; e; e = e->next)
                            if (e->sym == kk)
                                break;
                        if (!e) {
                            u32 hh = ImmHashInl(h);
                            e = (IMMEDNODE*)getmem(7, sizeof(IMMEDNODE));
                            e->next = ImmedHashTable[hh];
                            ImmedHashTable[hh] = e;
                            e->sym = kk;
                        }
                        w = b->count;
                        if (kk->kind == SK_COMPLEX && !CmdCanEnregImmed(1, t))
                            w += b->count;
                        e->useCost += w;
                        e->nUses++;
                    }
                }
            }
        }
    }
    SbvFreeListInl(seen);
    // which candidates lose
    for (i = 0; i < 64; i++) {
        IMMEDNODE* e;
        for (e = ImmedHashTable[i]; e; e = e->next) {
            if (e->inSyms)
                continue;
            if (e->enterCost != 0 && e->enterCost >= e->useCost && e->sym->kind != 7 &&
                e->sym->kind != 8)
                SbvSetBitGInl(VI(e->sym)->num, doomed);
        }
    }
    if (doomed->head) {
        for (b = (BLOCK*)f->fg->g.first; b; b = (BLOCK*)b->n.next) {
            TUPLE* t;
            TUPLE* tp;
            SbvMinus(doomed, B_LIVEOUT(b));
            SbvMinus(doomed, B_OUT(b));
            SbvMinus(doomed, B_IN(b));
            SbvMinus(doomed, B_LIVEOUT(b));
            SbvMinus(doomed, B_LIVEIN(b));
            for (t = b->first; t != b->end; t = tp) {
                TUPLE* l;
                tp = t->u.h.next;
                if (!(t->u.h.iflags & 1))
                    continue;
                SETLINE(t, f);
                if (T_OP(t) == OPENTERLOAD) {
                    SYM* s = LF_SYM(T_SRC(t));
                    SYM* key = s->canon ? s->canon : s;
                    if ((key->kind == SK_COMPLEX || key->kind == 7 || key->kind == 8) && SbvTestBitInl(doomed, VI(key)->num)) {
                        VI(key)->curLife = 0;
                        T_PREV(t)->u.h.next = t->u.h.next;
                        T_PREV(t->u.h.next) = T_PREV(t);
                        TupFree(t);
                    }
                    continue;
                }
                SbvFreeListInl(seen);
                for (l = T_SRC(t); l; l = l->u.h.next) {
                    SYM* s;
                    SYM* key;
                    if (T_KIND(l) != TK_REG || LF_REG(l)->kind != SK_GR)
                        continue;
                    s = LF_SYM(l);
                    key = s->canon ? s->canon : s;
                    if ((key->kind == SK_COMPLEX || key->kind == 7 || key->kind == 8) && SbvTestBitInl(doomed, VI(key)->num) &&
                        key->kind == SK_COMPLEX) {
                        TUPLE* c = GrgChangeRegToImmed(t, l, (int)key);
                        if (!CmdCanEnregImmed(1, c)) {
                            // not usable as an immediate here: load it into a temp first
                            TUPLE* tmp = TupMakeTmpReg(c->u.h.type);
                            TUPLE* ld = TupMakeUnary(0x28d, c->u.h.type, tmp, c, TupInsertBefore, t);
                            T_LINE(ld) = T_LINE(t);
                            TupReplaceSrc(t, c, T_DST(ld));
                            LoLowerTuple(ld);
                        }
                    }
                }
            }
        }
    }
    SBVFREE(doomed);
    SBVFREE(avail);
    SBVFREE(seen);
}
