// c2.dll globdf.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\globdf.obj): global data flow for the global
// optimizer. Live/dead sets and dead-store removal (GdfRemoveDeadStores), artificial assigns and assertions
// (x == K facts on branch arms), region constants, single-def/single-use (SDSU) form, and available expressions
// (GdfCalcAvail, GdfCalcLoopAvail). Functions are in the original's address order (0x10b337b0 .. 0x10b39c4c), each
// with its VA; status per function in src/c2/globdf.md. First draft: faithful to the Ghidra C and the disassembly,
// not tuned for byte matching.
#include "c2.h"
#define ICE_FILE C2_SRCDIR L"globdf.c"

/* ---- data (.data / .bss), by VA: opt.h, next to GdfUserNonEquivBaseSyms ---- */
// GdfUserNonEquivBaseSyms is already declared in opt.h; defined here (0x10d12360)
SBV* GdfUserNonEquivBaseSyms;           // 0x10d12360
SBV* GdfUserSyms;                       // 0x10d12364 frameKeys | globalKeys (GdfCalcUserSyms)
SBV* GdfRegionAltered;                  // 0x10d1235c syms written inside the loop being scanned
SBV* GdfRegionPasAltered;               // 0x10d12358 PAS indexes stored through inside the loop
int  GdfDeadStoreBlk;                   // 0x10d12350 BLOCK*: the loop-header block while removing dead stores (or 0)
SYM* GdfDeadIndirList;                  // 0x10d12354 SYMs (dead-through-indir) linked through SYM+0x28
SBV* GdfAvailGen;                       // 0x10d12370
SBV* GdfAvailKill;                      // 0x10d1236c
SBV* GdfAvailAltered;                   // 0x10d12368
SBV* GdfDeadKill;                       // 0x10d12374
SBV* GdfDeadGen;                        // 0x10d12378
SBV* GdfLiveKill;                       // 0x10d1237c
SBV* GdfLiveGen;                        // 0x10d12380
SBV* GdfZero;                           // 0x10d12384 an always-empty set (GdfUpdateLoopAvail's gen)
SBV* GdfModifiableGlobalsAndStatics;    // 0x10d12388 BESymTab->modGlobalKeys, saved by GdfInitFunc
u8   GdfEquivMemberLive;                // 0x10d12331

/* ---- other modules, c2.h "other modules" block ---- */

#define GB(b) ((GDFBLK*)(b))

// BLOCK.n.flags bits used here (BLOCK +0x18)
#define GNF_SHARE_IN   0x00100000u  // liveIn/deadIn/availIn are the predecessor's out sets
#define GNF_SHARE_OUT  0x00200000u  // this block's out sets are shared with the following block
// LOOP: the region-constant set GdfMarkRegionConstantsLoop builds sits at +0x34 (LOOP.f34): il.h
#define LOOP_REGCONST(l) (*(SBV**)&(l)->f34)
// SYM bytes +0x34 / +0x35: "live" and "dead" flags of an SDSU/aliased sym during dead-store removal (il.h SYM.f34 union)
#define SYM_GLIVE(s) (((u8*)(s))[0x34])
#define SYM_GDEAD(s) (((u8*)(s))[0x35])
#define SYM_GINDIRNEXT(s) ((s)->u28.cpropNext)           // +0x28: GdfDeadIndirList link
// SYM +0x58 / +0x5c: SDSU def tuple and the leaf (GdfBuildSdsu); +0x5c's low word also carries flags 1, 2 (WvmRestoreSdsu)
#define SYM_SDSU_DEF(s)  ((s)->tmpUse)
#define SYM_SDSU_LEAF(s) ((s)->tmpUseLeaf)
#define SYM_SDSU_FLAGS(s) (*(u16*)&(s)->tmpUseLeaf)
// SYM.gflags bits used here: 0x20 loop-bottom live-out scratch, 0x40 same, 0x200 SDSU temp (GdfInstrSdsu), 0x60 cleared
#define SYM_BASE_OVL(m, s) ((m)->offset < (s)->size + (s)->offset && (s)->offset < (m)->size + (m)->offset)
#define SYM_WITHIN(m, s)   ((s)->offset <= (m)->offset && (m)->size + (m)->offset <= (s)->size + (s)->offset)
// INSTRHDR.seqno high byte marks (the optimizer's, il.h INSTRHDR.seqno): 1 artificial assign, 2 assertion, 3 ?, 4 increment
#define GMARK_ARTIFICIAL 1
#define GMARK_ASSERTION  2
// sym leaf kinds (TK_REG, TK_SYM)
#define LEAF_IS_SYM(l) (TKBIT(l) & TK_SYMREF_MASK)
#define LEAF_SYM(l)    ((l)->u.reg.sym)
// iterate a sparse bit vector with the stateless-by-caller iterator
#define SBV_FOREACH(v, k, it) for ((k) = SbvNextEx((v), &(it)); (k) != (u32)-1; (k) = SbvNextEx(0, &(it)))
// PASMap-aware real index of a PAS (ItfGetRealIndex inlined)
#define GDF_REAL_PAS(p) ((p) >= NextPasIndex ? PASMap[(p) - NextPasIndex].pas : (p))

// Walk to the TK_BLOCK that starts the block a tuple belongs to; the backwards search used when a label has no block yet
static BLOCK* GdfLabelBlock(TUPLE* label)
{
    TUPLE* p;
    if (label->u.ins.x20.bb)
        return label->u.ins.x20.bb;
    for (p = label->u.ins.prev; p && p->u.h.kind != TK_BLOCK; p = p->u.ins.prev)
        ;
    return p->u.ins.x20.bb;
}

// Set the key of every member of s's equivalence class that overlaps s in set (as LTCG inlined SbvSetBit)
static void GdfSetOverlapping(SYM* s, SBV* set)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext)
        if (m == s || SYM_BASE_OVL(m, s))
            SbvSetBitInl(m->key, set);
}

/* ========================================================================================================== */

// 10b337b0 regs: f eax. Clear the "region constant" mark (lflags2 bit 7) on every operand of the function.
void __fastcall GdfResetRegionConstants(FUNC* f)
{
    TUPLE* t;
    TUPLE* l;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (t->u.h.iflags & 1) {
            for (l = t->u.instr.src; l; l = l->u.h.next)
                l->u.leaf.lflags2 &= 0x7f;
            for (l = t->u.instr.dst; l; l = l->u.h.next)
                l->u.leaf.lflags2 &= 0x7f;
        }
    }
}

// 10b337f0 regs: f eax. For every top-level loop mark the operands whose value cannot change in the loop.
__declspec(noinline) SBV* __fastcall GdfCalcUserSyms(int pool);
void __fastcall GdfMarkRegionConstants(FUNC* f)
{
    GRNODE* n;
    LOOP* l;

    if (f->loops) {
        GdfUserSyms = GdfCalcUserSyms(7);
        GdfRegionAltered = SbvCreateInl(7);
        GdfRegionPasAltered = SbvCreateInl(7);
        for (n = f->fg->g.first; n; n = n->next)
            n->flags &= ~1u;
        for (l = f->loops; l; l = l->next) {
            GdfMarkRegionConstantsLoop(l);
            SbvFreeList(GdfRegionAltered);
            SbvFreeList(GdfRegionPasAltered);
        }
        freememInl(7);
    }
}

// 10b338f0. Inner loops first (their blocks get n.flags bit 0 when done). Pass 1 collects the syms and PASes the
// loop may write, pass 2 makes loop->f34 = user syms - altered, pass 3 marks source operands that are loop
// constants (lflags2 bit 7), pass 4 extends the mark to single-def temps computed only from constants.
static __forceinline void GdfSetOverlappingInl(SYM* s, SBV* set)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext)
        if (m == s || SYM_BASE_OVL(m, s))
            SbvSetBitInl(m->key, set);
}
void __fastcall GdfMarkRegionConstantsLoop(LOOP* loop)
{
    LOOP* c;
    BLOCK *b, *endb;
    TUPLE *t, *l, *use;
    u32 pas;

    for (c = loop->child; c; c = c->next)
        GdfMarkRegionConstantsLoop(c);
    if (loop->flags & 1) {                  // irreducible / EH loop: nothing is constant
        LOOP_REGCONST(loop) = SbvCreateInl(3);
        return;
    }
    endb = (BLOCK*)loop->tail->n.next;
    // pass 1
    for (b = loop->head; b != endb; b = (BLOCK*)b->n.next) {
        if (b->n.flags & 1)
            continue;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (l->u.h.kind < 3) {
                    if (l->u.reg.sym->def == 0)
                        GdfSetOverlappingInl(l->u.reg.sym, GdfRegionAltered);
                } else {
                    PASNODE* nd;
                    SBVNODE* sn;
                    unsigned __int64 bit;
                    pas = (l->u.h.kind == TK_INDIR) ? l->u.mem.pas : l->u.set.value;
                    bit = BIT_masks[pas & 63];
                    sn = SbvGetOrAddNode(GdfRegionPasAltered, pas);
                    if (sn->bits & bit)
                        continue;
                    sn->bits |= bit;
                    for (nd = PointsAtSets[GDF_REAL_PAS(pas)]; nd; nd = nd->next) {
                        if (nd->sym->kind == SK_12) {
                            PASNODE* m;
                            for (m = nd->sym->pasList; m; m = m->next)
                                GdfSetOverlapping(m->sym, GdfRegionAltered);
                        } else
                            GdfSetOverlappingInl(nd->sym, GdfRegionAltered);
                    }
                }
            }
        }
    }
    // pass 2
    LOOP_REGCONST(loop) = SbvCreateInl(3);
    SbvCopy(GdfUserSyms, LOOP_REGCONST(loop));
    SbvMinus(GdfRegionAltered, LOOP_REGCONST(loop));
    // pass 3
    for (b = loop->head; b != endb; b = (BLOCK*)b->n.next) {
        if (b->n.flags & 1)
            continue;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                int notconst = 0;
                l->u.leaf.lflags2 &= 0x7f;
                switch (l->u.h.kind) {
                case TK_REG: case TK_SYM:
                    if (l->u.reg.sym->def == 0 && !SbvTestBitCInl(GdfRegionAltered, l->u.reg.sym->key))
                        l->u.leaf.lflags2 |= 0x80;
                    break;
                case TK_INDIR: {                // a memory value: not constant if any aliased sym changes
                    PASNODE* nd;
                    unsigned rp = GDF_REAL_PAS(l->u.mem.pas);
                    for (nd = PointsAtSets[rp]; nd && !notconst; nd = nd->next) {
                        SYM* m;
                        if (nd->sym->kind == SK_12) {
                            PASNODE* q;
                            for (q = nd->sym->pasList; q && !notconst; q = q->next)
                                for (m = q->sym->base; m; m = m->equivNext)
                                    if (SbvTestBitCInl(GdfRegionAltered, m->key)) { notconst = 1; break; }
                        } else {
                            for (m = nd->sym->base; m; m = m->equivNext)
                                if (SbvTestBitCInl(GdfRegionAltered, m->key)) { notconst = 1; break; }
                        }
                    }
                    if (notconst)
                        break;
                }
                // fall through: same test as an address expression
                case TK_EA: {
                    TUPLE* base;
                    if (l->u.h.opcode == OPBASED) {
                        base = l->u.mem.base;
                        if (!LEAF_IS_SYM(base) || LEAF_SYM(base)->def == 0) {
                            if (!SbvTestBitCInl(GdfRegionAltered, LEAF_SYM(base)->key))
                                l->u.leaf.lflags2 |= 0x80;
                        }
                    } else
                        l->u.leaf.lflags2 |= 0x80;
                    break;
                }
                case TK_DATAADDR: case TK_CODEADDR: case TK_ICONST: case TK_8: case TK_FCONST: case TK_TEXT:
                    l->u.leaf.lflags2 |= 0x80;
                    break;
                default:                        // TK_REGSET, TK_SYMSET: never constant
                    break;
                }
            }
        }
    }
    // pass 4: a single-def temp whose operands are all constants is a constant too
    for (b = loop->head; b != endb; b = (BLOCK*)b->n.next) {
        if (b->n.flags & 1)
            continue;
        for (t = b->first->u.h.next; t != b->end; t = t->u.h.next) {
            TUPLE* d;
            if (!(t->u.h.iflags & 1))
                continue;
            d = t->u.instr.dst;
            if (d && LEAF_IS_SYM(d) && LEAF_SYM(d)->def && !(d->u.leaf.lflags2 & 0x80)) {
                for (l = t->u.instr.src; l; l = l->u.h.next)
                    if (!(l->u.leaf.lflags2 & 0x80))
                        break;
                if (l == 0) {
                    d->u.leaf.lflags2 |= 0x80;
                    TupFindUseSym(t, LEAF_SYM(d), &use);
                    use->u.leaf.lflags2 |= 0x80;
                }
            }
        }
        b->n.flags |= 1;
    }
}

// 10b33fa0 regs: f stack. Per-function init: clear the dataflow words of every live SYM, keep the list of
// modifiable globals, make the empty set, zero the global optimizer's kill stamps.
void __fastcall GdfInitFunc(FUNC* f)
{
    SYMPOOL* p;
    SYM* s;
    TUPLE* t;

    for (p = BESymTab->poolHead; p; p = p->next) {
        for (s = p->slot; s < p->bump; s++) {
            if (s->kind != SK_FREE) {
                memset(&s->hshIndirNext, 0, 0x30);      // SYM +0x30 .. +0x5f
                if (s->kind != SK_SC)
                    s->u28.freeNext = 0;                // +0x28
            }
        }
    }
    GdfModifiableGlobalsAndStatics = BESymTab->modGlobalKeys;
    GdfZero = SbvCreateInl(0xb);
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next)
        t->u.ins.seqno = 0;
    GoptKillCnt = 0;
}

// 10b34050 regs: f eax, flags ebx (5 = live/dead + available, 1 = live/dead only). Reset the kind-8 pool and give
// every block fresh dataflow sets.
void __fastcall GdfInitFlowGraph(FUNC* f, int flags)
{
    GRNODE* n;
    FGRAPH* fg = f->fg;

    freememInl(8);
    for (n = fg->g.first; n; n = n->next)
        GdfInitFlowGraphNode((BLOCK*)n, flags);
}

// 10b340b0. flags bit 0: live/dead sets (0x24..0x40); bit 2: available-expression sets (0x44..0x60). A block with a
// single predecessor that is its lexical predecessor and has no other successor shares that predecessor's out sets
// as its own in sets (n.flags 0x100000 / 0x200000).
#define GDF_SOLE_FALLTHRU_PRED(b, p)                                                                             \
    ((b)->n.preds && !(b)->n.preds->next_pred && ((p) = (GRNODE*)(b)->n.preds->src) && (p)->succs &&            \
     !(p)->succs->next_succ && (p)->next == &(b)->n)
void __fastcall GdfInitFlowGraphNode(BLOCK* b, int flags)
{
    GDFBLK* g = GB(b);
    GRNODE* p;

    b->n.flags &= 0xffcfffff;
    if (flags & 1) {
        if (!GDF_SOLE_FALLTHRU_PRED(b, p)) {
            g->liveIn = SbvCreateInl(8);
            g->deadIn = SbvCreateInl(8);
        } else {
            b->n.flags |= GNF_SHARE_IN;
            p->flags |= GNF_SHARE_OUT;
            g->liveIn = GB(p)->liveOut;
            g->deadIn = GB(p)->deadOut;
        }
        g->liveGen = SbvCreateInl(8);
        g->liveKill = SbvCreateInl(8);
        g->liveOut = SbvCreateInl(8);
        g->deadGen = SbvCreateInl(8);
        g->deadKill = SbvCreateInl(8);
        g->deadOut = SbvCreateInl(8);
    } else {
        g->liveGen = 0;
        g->liveKill = 0;
        g->liveIn = 0;
        g->liveOut = 0;
        g->deadGen = 0;
        g->deadKill = 0;
        g->deadIn = 0;
        g->deadOut = 0;
    }
    if (flags & 4) {
        if (!GDF_SOLE_FALLTHRU_PRED(b, p)) {
            g->availIn = SbvCreateInl(8);
            g->loopAvailIn = SbvCreateInl(8);
        } else {
            b->n.flags |= GNF_SHARE_IN;
            p->flags |= GNF_SHARE_OUT;
            g->availIn = GB(p)->availOut;
            g->loopAvailIn = GB(p)->loopAvailOut;
        }
        g->availGen = SbvCreateInl(8);
        g->availKill = SbvCreateInl(8);
        g->availAltered = SbvCreateInl(8);
        g->availOut = SbvCreateInl(8);
        g->f58 = 0;
        g->loopAvailOut = SbvCreateInl(8);
    } else {
        g->availGen = 0;
        g->availKill = 0;
        g->availAltered = 0;
        g->availIn = 0;
        g->availOut = 0;
        g->f58 = 0;
        g->loopAvailIn = 0;
        g->loopAvailOut = 0;
    }
}

// 10b343d0. pool = 7 (LTCG folded it): every user variable (frame and global keys).
SBV* __fastcall GdfCalcUserSyms(int pool)
{
    SBV* v = SbvCreateInl(7);
    SbvOr(BESymTab->frameKeys, v);
    SbvOr(BESymTab->globalKeys, v);
    return v;
}

// 10b34420. pool = 8: the user variables whose symbol is an equivalence-class member that is not the whole base
// (it lies partly outside the base's byte range, or the base extends past it).
__forceinline static SYM* GdfSymKeyToSymInl(u32 key)
{
    return &BESymTab->keyMap[key >> 5]->slot[key & 31];
}
__forceinline static unsigned GdfSbvNextExInl(SBVITER* it)
{
    unsigned lo, add;
    unsigned long i;
    if (it->bits == 0) {
        if (!it->node || !(it->node = it->node->next))
            return (unsigned)-1;
        it->bits = it->node->bits;
    }
    lo = (unsigned)it->bits;
    if (lo == 0) {
        lo = (unsigned)(it->bits >> 32);
        add = 32;
    } else {
        add = 0;
    }
    if (!_BitScanForward(&i, lo))
        return (unsigned)-1;
    lo = it->node->base + i + add;
    it->bits &= BIT_clear_masks[lo & 63];
    return lo;
}
static __forceinline TUPLE* GdfTupAlloc32(unsigned char kind)
{
    TUPLE* t = TupSizeFreeList[0x20];
    if (t) {
        TupSizeFreeList[0x20] = t->u.h.next;
    } else if ((t = TupSizeFreeList[0x24]) != 0) {
        TupSizeFreeList[0x24] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, 0x20);
        goto made;
    }
    memset(t, 0, 0x20);
made:
    t->u.h.kind = kind;
    return t;
}
static __forceinline __int64 GdfFixIvalZero(TY ty)
{
    int shift = (8 - (ty & 0xfff)) * 8;
    __int64 v = 0;
    if ((ty & 0xf000) == 0x2000)
        return v & (0xffffffffffffffffui64 >> shift);
    return (v << shift) >> shift;
}
static __forceinline TUPLE* GdfTupMakeIConstZero(TY ty)
{
    TUPLE* t = GdfTupAlloc32(TK_ICONST);
    t->u.h.opcode = OPICONST;
    t->u.h.type = ty;
    t->u.icon.value = GdfFixIvalZero(ty);
    return t;
}
SBV* __fastcall GdfCalcUserNonEquivBaseSyms(int pool)
{
    SBV* v = SbvCreateInl(8);
    SBVITER it;
    u32 k;
    SYM *s, *base;

    for (k = SbvNextEx(BESymTab->frameKeys, &it); k != (u32)-1; k = GdfSbvNextExInl(&it)) {
        s = GdfSymKeyToSymInl(k);
        base = s->base;
        if (base != s && (base->offset < s->offset || s->size + s->offset < base->offset + base->size))
            SbvSetBitGInl(s->key, v);
    }
    for (k = SbvNextEx(BESymTab->globalKeys, &it); k != (u32)-1; k = GdfSbvNextExInl(&it)) {
        s = GdfSymKeyToSymInl(k);
        base = s->base;
        if (base != s && (base->offset < s->offset || s->size + s->offset < base->offset + base->size))
            SbvSetBitInl(s->key, v);
    }
    return v;
}

// 10b34670. For every aliased symbol, add the members of its equivalence chain to the dead-kill vector of each
// PAS the symbol appears in.
void __fastcall GdfUpdateDeadKillForAliasedSyms(void)
{
    SBV* v = SbvCreateInl(8);
    SBVITER it;
    u32 k;
    SYM *s, *m;
    PASNODE* pn;

    for (k = SbvNextEx(PasAliasedSyms, &it); k != (u32)-1; k = GdfSbvNextExInl(&it)) {
        s = GdfSymKeyToSymInl(k);
        SbvFreeListInl(v);
        for (m = s; m; m = m->equivNext)
            SbvSetBitInl(m->key, v);
        for (pn = PASLists[*(int*)((u8*)s->ssr + 0x5f)]; pn; pn = pn->next)
            if (HshAliasSymDeadKillVector[(unsigned)pn->sym])
                SbvOr(v, HshAliasSymDeadKillVector[(unsigned)pn->sym]);
    }
    SbvFreeHInl(v);
}

// 10b34880 regs: first/last on the stack. Solve the live/dead dataflow over [first, last] backwards until no set
// changes. A block that is the target of a back arc from a branching block starts with the non-equivalent base
// syms as its dead-in (they cannot be proven dead across the loop).
void __fastcall GdfCalcLiveDead(BLOCK* first, BLOCK* last)
{
    BLOCK* b;
    GREDGE* e;
    u8 changed;

    for (b = last; &b->n != first->n.prev; b = (BLOCK*)b->n.prev) {
        if (b->loop && !(b->loop->flags & 1)) {
            for (e = b->n.preds; e; e = e->next_pred) {
                GRNODE* src = e->src;
                if (b->number <= ((BLOCK*)src)->number && src->succs->next_succ) {
                    SbvCopy(GdfUserNonEquivBaseSyms, GB(b)->deadIn);
                    break;
                }
            }
        }
    }
    do {
        changed = 0;
        for (b = last; &b->n != first->n.prev; b = (BLOCK*)b->n.prev)
            GdfUpdateLiveDead(b, &changed);
    } while (changed);
}

// 10b34920. Recompute out = union / intersection of the successors' in sets, then in = gen | (out - kill).
void __fastcall GdfUpdateLiveDead(BLOCK* b, unsigned char* changed)
{
    GDFBLK* g = GB(b);
    GREDGE* e = b->n.succs;

    if (e && !(b->n.flags & GNF_SHARE_OUT)) {
        SbvCopy(GB(e->dst)->liveIn, g->liveOut);
        SbvCopy(GB(e->dst)->deadIn, g->deadOut);
        for (e = e->next_succ; e; e = e->next_succ) {
            SbvOr(GB(e->dst)->liveIn, g->liveOut);
            SbvAnd(GB(e->dst)->deadIn, g->deadOut);
        }
    }
    SbvCalcDataFlow(g->liveIn, g->liveGen, g->liveOut, g->liveKill, (char*)changed);
    SbvCalcDataFlow(g->deadIn, g->deadGen, g->deadOut, g->deadKill, (char*)changed);
}

// 10b349b0 regs: f stack. Entry/branch/assume instructions are scanned for facts "x == K" on one arm; each is
// recorded by an artificial assign x = K (mark 1) that GdfRemoveArtificialAssigns deletes. With /clr (FUNCF2_CTOR
// and not -clrpure) the globals whose initializers are referenced also get an artificial assign of their
// initial value in the entry block.
void __fastcall GdfInsertArtificialAssigns(FUNC* f)
{
    FUNC* fn = f;
    TUPLE* t;
    BLOCK* blk = 0;
    SBVITER it;
    u32 k;

    if (Wvm_flag && FWvmSafe)
        WvmInsertMPtrInit(fn, 1);
    for (t = ((BLOCK*)fn->fg->g.first)->first; t; t = t->u.h.next) {
        if (t->u.h.kind == TK_BLOCK)
            blk = t->u.ins.x20.bb;
        {
            int op = t->u.h.opcode - OPCMP;
            if (op == 0 || (op -= OPSWITCH - OPCMP) == 0 || (op -= OPASSUME - OPSWITCH) == 0)
                GdfInsertArtificialAssign(fn, t, blk);
        }
    }
    if ((fn->flags2 & FUNCF2_CTOR) && !(Module->flags454 & MODFLAG2_CLRPURE)) {
        for (k = SbvNextEx(GoptGlobalRefs, &it); k != (u32)-1; k = GdfSbvNextExInl(&it)) {
            SYM* s = GdfSymKeyToSymInl(k);
            TY ty = s->ty;
            TUPLE *init = 0, *dst, *asg;
            int have = 0;

            if ((s->ssr->attr & 0x1c000) == 0x18000) {
                if ((1 << (ty >> 12)) & 0x1e) {
                    have = 1;
                } else if (s->size > 0 && (s->size & (s->size - 1)) == 0 && (u32)s->size <= 8) {
                    ty = (TY)((ty & 0xfff) | 0x1000);
                    have = 1;
                }
                if (have)
                    init = GdfTupMakeIConstZero(ty);
            } else
                init = GoptFindCopyInitValue(fn, s, ty, 0);
            if (init) {
                dst = GdfTupAlloc32(TK_SYM);
                dst->u.h.opcode = SymExtractOpcode[s->kind];
                dst->u.h.type = ty;
                dst->u.sym.u.sym = s;
                asg = TupMakeUnary(OPASSIGN, ty, dst, init, TupInsertAfter, ((BLOCK*)fn->fg->g.first)->first);
                asg->u.ins.seqno = (asg->u.ins.seqno & 0xff) | (GMARK_ARTIFICIAL << 8);
                HshEnterAssign(asg, 1);
            }
        }
    }
}

// Set INSTRHDR.seqno's high byte (the optimizer's mark byte at +0x1d)
#define GDF_MARK(t, m) (((u8*)(t))[0x1d] = (u8)(m))
// Make the line number state follow a tuple (LoptXXX do the same): LineOffset = its line, LineNumber = base + line
#define GDF_SET_LINE(f, instr) do { TUPLE* n_ = (instr); if (n_ && n_->u.ins.line) { LineOffset = n_->u.ins.line; \
    LineNumber = (f)->baseLine + LineOffset; } } while (0)
// the label SSR's "user label" byte (SSR_LABEL rest[], +0x43 bit 0): a label tuple that must stay a block boundary
#define LABEL_USER(lab) (((u8*)(lab)->u.ins.x24.label)[0x43] & 1)

// 10b34cb0. x == K on one arm of a CMP+branch, a SWITCH case, or an assume: make an assign of K to x at the head
// of the arm that holds. blk is the block the instruction is in.
void __fastcall GdfInsertArtificialAssign(FUNC* f, TUPLE* t, BLOCK* blk)
{
    TUPLE *a, *b, *use, *var, *konst, *where, *leaf;
    TY ty;
    BLOCK* tb;

    if (!blk->n.succs)
        return;
    if (t->u.h.opcode == OPCMP) {
        a = t->u.instr.src;
        if (LEAF_IS_SYM(a) && LEAF_SYM(a)->def)
            return;
        b = a->u.h.next;
        if (LEAF_IS_SYM(b) && LEAF_SYM(b)->def)
            return;
        use = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &leaf);
        if (!use || use->u.h.kind != TK_BRANCH)
            return;
        if ((use->u.h.type & 0xf) != CC_NE && (use->u.h.type & 0xf) != CC_EQ)
            return;
        if (!(TKBIT(a) & 0x380)) {
            konst = b;
            var = a;
        } else {
            if (TKBIT(b) & 0x380)
                return;
            konst = a;
            var = b;
        }
        if (konst->u.h.kind != TK_ICONST)
            return;
        if (!LEAF_IS_SYM(var) || LEAF_SYM(var)->def)
            return;
        if ((use->u.h.type & 0xf) == CC_EQ) {                   // the taken arm
            where = use->u.instr.src->u.sym.u.ssr ? ((SSR_LABEL*)use->u.instr.src->u.sym.u.ssr)->tuple : 0;
            tb = GdfLabelBlock(where);
        } else {                                                // the fall-through arm
            tb = (BLOCK*)blk->n.next;
            where = tb->first->u.h.next;
            if (where->u.h.kind != TK_LABEL)
                where = tb->first;
        }
        if (!tb->n.preds || tb->n.preds->next_pred)
            return;
        if (where->u.h.next->u.h.kind == TK_LABEL && LABEL_USER(where->u.h.next))
            return;
        if (!blk->n.succs->next_succ)
            return;
        {
            u32 lo = (u32)konst->u.icon.value, hi = (u32)(konst->u.icon.value >> 32);
            i64 cur = konst->u.icon.value;
            TUPLE* prev = 0;
            TUPLE* p;
            (void)lo; (void)hi;
            for (p = use->u.ins.prev; p != t; p = p->u.ins.prev) {
                if (p->u.h.opcode - OPASSIGN == 0) {
                    if (TupCmpLeafs(var, p->u.instr.dst))
                        return;
                    prev = p->u.instr.src;
                } else if (p->u.h.opcode - OPADD == 0) {
                    if (TupCmpLeafs(prev, p->u.instr.dst) || TupCmpLeafs(var, p->u.instr.src))
                        return;
                    if (p->u.instr.src->u.h.next->u.h.kind != TK_ICONST)
                        return;
                    cur += p->u.instr.src->u.h.next->u.icon.value;
                } else if (p->u.h.opcode - OPSUB == 0) {
                    if (TupCmpLeafs(prev, p->u.instr.dst) || TupCmpLeafs(var, p->u.instr.src))
                        return;
                    if (p->u.instr.src->u.h.next->u.h.kind != TK_ICONST)
                        return;
                    cur -= p->u.instr.src->u.h.next->u.icon.value;
                } else
                    return;
            }
            if (cur != konst->u.icon.value) {
                konst = TupCopy(konst);
                konst->u.icon.value = TupFixIval(cur, konst->u.h.type);
            }
        }
        GDF_SET_LINE(f, TupFindNextInstr(where));
        ty = use->u.h.type;
        ty = t->u.h.type;
        {
            TUPLE* asg = TupMakeUnary(OPASSIGN, ty, var, konst, TupInsertAfter, where);
            GDF_MARK(asg, GMARK_ARTIFICIAL);
            HshEnterAssign(asg, 1);
        }
        return;
    }
    if (t->u.h.opcode == OPSWITCH) {
        var = t->u.instr.src;
        if (LEAF_IS_SYM(var) && LEAF_SYM(var)->kind == SK_TMP) {
            TUPLE* pv = t->u.ins.prev;
            if (pv->u.h.opcode == OPASSIGN && TupCmpLeafs(pv->u.instr.dst, var) == 0)
                var = pv->u.instr.src;
        }
        if (LEAF_IS_SYM(var) && LEAF_SYM(var)->def)
            return;
        if (var->u.h.kind == TK_ICONST)
            return;
        {
            TUPLE* cs = t->u.sw.cases;
            if (!cs)
                return;
            for (; cs; cs = cs->u.h.next) {
                if (cs->u.cs.v0c == cs->u.cs.v10) {             // a single-valued case
                    TUPLE* lab = cs->u.cs.label;
                    BLOCK* cb = lab->u.ins.x20.bb;
                    if (cb->n.preds && !cb->n.preds->next_pred && !lab->u.label.refs->u.h.next) {
                        GDF_SET_LINE(f, TupFindNextInstr(lab));
                        {
                            TUPLE* k2 = TupMakeIntConst(var->u.h.type, TupFixIval(cs->u.cs.v0c, var->u.h.type));
                            TUPLE* asg = TupMakeUnary(OPASSIGN, var->u.h.type, var, k2, TupInsertAfter, lab);
                            GDF_MARK(asg, GMARK_ARTIFICIAL);
                            HshEnterAssign(asg, 1);
                        }
                    }
                }
            }
        }
        return;
    }
    // OPASSUME of a boolean temp built by "q = (cmp == K1) ? K2 : 0"-style question: assume(q) means cmp holds
    {
        TUPLE *q, *cmp, *k1, *k2, *c1, *c2, *p;
        q = t->u.ins.prev;
        if (!LEAF_IS_SYM(t->u.instr.src) || !q || q->u.h.opcode != OPQUESTION)
            return;
        cmp = q->u.ins.prev;
        if (!cmp || cmp->u.h.opcode != OPCMP)
            return;
        if (TupCmpLeafs(t->u.instr.src, q->u.instr.dst) || TupCmpLeafs(q->u.instr.src, cmp->u.instr.dst))
            return;
        if (q->u.q.cc != CC_EQ)
            return;
        k1 = q->u.instr.src->u.h.next;
        if (k1->u.h.kind != TK_ICONST)
            return;
        k2 = k1->u.h.next;
        if (k2->u.h.kind != TK_ICONST)
            return;
        if (k1->u.icon.value == 0)
            return;
        if (k2->u.icon.value != 0)
            return;
        c1 = cmp->u.instr.src;
        if (c1->u.h.kind == TK_ICONST) {
            if (c1->u.h.next->u.h.kind == TK_ICONST)
                return;
            var = c1->u.h.next;
            konst = c1;
        } else {
            var = c1;
            konst = c1->u.h.next;
        }
        if (!LEAF_IS_SYM(var) || LEAF_SYM(var)->def)
            return;
        if (!t->u.h.next)
            return;
        GDF_SET_LINE(f, TupFindNextInstr(t));
        ty = cmp->u.h.type;
        {
            TUPLE* asg = TupMakeUnary(OPASSIGN, ty, var, konst, TupInsertAfter, t);
            GDF_MARK(asg, GMARK_ARTIFICIAL);
            HshEnterAssign(asg, 1);
        }
        (void)c2; (void)p;
    }
}

// 10b351f0 regs: f eax. Delete the artificial assigns (mark 1).
__declspec(noinline) void __fastcall GdfRemoveArtificialAssigns(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE *t, *next;
    __int64 tally = 0;

    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != end; t = next) {
        next = t->u.h.next;
        if (((u8*)t)[0x1d] == GMARK_ARTIFICIAL) {
            tally++;
            t->u.ins.prev->u.h.next = next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
        }
    }
}

// 10b35240 regs: f stack. Insert assertions (mark 2): after `if (x op y)` the fact x op y holds on each arm
// (GdfInsertAssertion), and after a memory reference through a pointer variable p, p != 0 holds.
void __fastcall GdfInsertAssertions(FUNC* f)
{
    TUPLE *t, *l;
    BLOCK* blk = 0;
    int second;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (t->u.h.kind == TK_BLOCK)
            blk = t->u.ins.x20.bb;
        if (t->u.h.opcode == OPCMP || t->u.h.opcode == OPASSUME)
            GdfInsertAssertion(f, t, blk);
        if (!(t->u.h.iflags & 1))
            continue;
        l = t->u.instr.src;
        second = 0;
        for (;;) {
            TUPLE* base;
            if (!l) {
                if (second++)
                    break;
                if (!(l = t->u.instr.dst))
                    break;
            }
            if (l->u.h.kind == TK_INDIR && (base = l->u.mem.base) && base->u.h.kind == TK_SYM) {
                int ok = 0;
                if (base->u.sym.u.sym->base->ssr == 0) {            // a temp: p = q + c, q a user variable
                    HSH* h = base->u.sym.u.sym->hsh;
                    if (h && h->opcode == OPADD) {
                        TUPLE* q = h->srcs;
                        if (q->u.h.kind == TK_SYM && q->u.sym.u.sym->base->ssr != 0 && q->u.h.next->u.h.kind == TK_ICONST)
                            ok = 1;
                    }
                } else {                                            // a user variable: not written by this instruction
                    TUPLE* d;
                    ok = 1;
                    for (d = t->u.instr.dst; d; d = d->u.h.next)
                        if (ItfPartialInterf(base, d)) {
                            ok = 0;
                            break;
                        }
                }
                if (ok) {
                    TY ty = base->u.h.type;
                    TUPLE *zero, *dst, *asg;
                    SYM* h;
                    if (t->u.ins.line) {
                        LineOffset = t->u.ins.line;
                        LineNumber = f->baseLine + LineOffset;
                    }
                    zero = GdfTupMakeIConstZero(ty);
                    h = HshEnterAssertion(OPNE, ty, base, zero);
                    dst = GdfTupAlloc32(TK_SYM);
                    dst->u.h.opcode = OPLOCAL;
                    dst->u.h.type = ty;
                    dst->u.sym.u.sym = h;
                    HshUpdateKillLists(h);
                    asg = TupMakeBinary(OPNE, ty, dst, base, zero, TupInsertAfter, t);
                    GDF_MARK(asg, GMARK_ASSERTION);
                }
            }
            l = l->u.h.next;
        }
    }
}

#undef GdfGetNaNSafeFloatAssertion

// 10b35500. For an OPCMP followed by a branch: x op y holds in the taken target and its inverse in the fall-through
// block (each only when that block has a single predecessor). For OPASSUME: assume(p) means p != 0, and
// assume(q) where q = cmp ? K1 : K2 with exactly one of K1/K2 nonzero means that comparison holds.
#pragma inline_depth(0)
void __fastcall GdfInsertAssertion(FUNC* f, TUPLE* t, BLOCK* blk)
{
    TUPLE *a, *b, *use, *leaf, *label, *where;
    u32 op;
    BLOCK* tb;
    TY ty;

    if (t->u.h.opcode == OPASSUME) {
        TUPLE* q = t->u.ins.prev;
        TUPLE* cmp;
        a = t->u.instr.src;
        if (!((1 << (t->u.h.type >> 12)) & 0x1e))
            return;
        if (LEAF_IS_SYM(a) && q && q->u.h.opcode == OPQUESTION && (cmp = q->u.ins.prev) != 0 && cmp->u.h.opcode == OPCMP) {
            if (TupCmpLeafs(a, q->u.instr.dst) == 0 && TupCmpLeafs(q->u.instr.src, cmp->u.instr.dst) == 0) {
                TUPLE* c1 = cmp->u.instr.src;
                TUPLE* c2 = c1->u.h.next;
                if (!(c1->u.h.kind == TK_ICONST && c2->u.h.kind == TK_ICONST)) {
                    TUPLE* k1 = q->u.instr.src->u.h.next;
                    if (k1->u.h.kind == TK_ICONST) {
                        TUPLE* k2 = k1->u.h.next;
                        if (k2->u.h.kind == TK_ICONST && ((k1->u.icon.value != 0) != (k2->u.icon.value != 0))) {
                            u8 cc = q->u.q.cc;
                            if (k1->u.icon.value == 0)
                                cc = TupCCInverse[cc];
                            op = HshGetAssertionOpcode(cc);
                            if (t->u.ins.line) {
                                LineOffset = t->u.ins.line;
                                LineNumber = f->baseLine + LineOffset;
                            }
                            leaf = TupMakeHshBinary(op, cmp->u.h.type, c1, c2, TupInsertAfter, t);
                            GDF_MARK(leaf, GMARK_ASSERTION);
                            return;
                        }
                    }
                }
            }
        }
        {
            TUPLE* src = t->u.instr.src;
            TY sty = src->u.h.type;
            TUPLE* zero;
            if (!((1 << (sty >> 12)) & 0x1e))
                return;
            zero = TupMakeIntConst(sty, 0);
            if (t->u.ins.line) {
                LineOffset = t->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            leaf = TupMakeHshBinary(OPNE, sty, src, zero, TupInsertAfter, t);
            GDF_MARK(leaf, GMARK_ASSERTION);
        }
        return;
    }
    // OPCMP + branch
    if (!blk->n.succs)
        return;
    a = t->u.instr.src;
    if (LEAF_IS_SYM(a) && LEAF_SYM(a)->def)
        return;
    b = a->u.h.next;
    if (LEAF_IS_SYM(b) && LEAF_SYM(b)->def)
        return;
    use = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, &leaf);
    if (!use || use->u.h.kind != TK_BRANCH)
        return;
    if (GoptCCKilledInRange(t, use))
        return;
    if (!blk->n.succs->next_succ)
        return;
    if ((TKBIT(a) & 0x380) && (TKBIT(b) & 0x380))
        return;
    ty = t->u.h.type;
    // taken arm
    op = HshGetAssertionOpcode(use->u.h.type & 0xf);
    if ((ty & 0xf000) == 0x5000) {
        if (!(((u8*)use)[0xb] & 1))
            op = GdfGetNaNSafeFloatAssertion(op, 0);
    }
    if (op != OPILLEGAL) {
        label = ((SSR_LABEL*)use->u.instr.src->u.sym.u.ssr)->tuple;
        tb = GdfLabelBlock(label);
        if (tb->n.preds && !tb->n.preds->next_pred &&
            (label->u.h.next->u.h.kind != TK_LABEL || !LABEL_USER(label->u.h.next))) {
            if (label->u.ins.line) {
                LineOffset = label->u.ins.line;
                LineNumber = f->baseLine + LineOffset;
            }
            leaf = TupMakeHshBinary(op, ty, a, b, TupInsertAfter, label);
            GDF_MARK(leaf, GMARK_ASSERTION);
        }
    }
    // fall-through arm: the inverse condition
    op = HshGetAssertionOpcode(TupCCInverse[use->u.h.type & 0xf]);
    if ((ty & 0xf000) == 0x5000) {
        if (((u8*)use)[0xb] & 1)
            op = GdfGetNaNSafeFloatAssertion(op, 0);
        if (op == OPILLEGAL)
            return;
    }
    tb = (BLOCK*)blk->n.next;
    where = tb->first->u.h.next;
    if (where->u.h.kind != TK_LABEL)
        where = tb->first;
    if (tb->n.preds && !tb->n.preds->next_pred &&
        (where->u.h.next->u.h.kind != TK_LABEL || !LABEL_USER(where->u.h.next))) {
        TUPLE* nx = TupFindNextLabelOrInstrBB(where);
        if (nx && nx->u.ins.line) {
            LineOffset = nx->u.ins.line;
            LineNumber = f->baseLine + LineOffset;
        }
        leaf = TupMakeHshBinary(op, ty, a, b, TupInsertAfter, where);
        GDF_MARK(leaf, GMARK_ASSERTION);
    }
}
#pragma inline_depth()

// 10b35920. Float compares are only usable as facts when NaN cannot make them false: EQ and the orderings give
// nothing (OPILLEGAL); the rest become "!=". The second argument is unused.
unsigned long __fastcall GdfGetNaNSafeFloatAssertion(unsigned long op, int unused)
{
    if (op == 0x2b7 || op > 0x2ba)
        return OPILLEGAL;
    return OPNE;
}

// 10b35940 regs: f eax. Delete the assertions (mark 2).
__declspec(noinline) void __fastcall GdfRemoveAssertions(FUNC* f)
{
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE *t, *next;
    __int64 tally = 0;

    for (t = ((BLOCK*)f->fg->g.first)->first->u.h.next; t != end; t = next) {
        next = t->u.h.next;
        if (((u8*)t)[0x1d] == GMARK_ASSERTION) {
            tally++;
            t->u.ins.prev->u.h.next = next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
        }
    }
}

// 10b35990. A fresh kind-8 bit vector.
SBV* __fastcall GdfAllocBitVector(void)
{
    return SbvCreateInl(8);
}

// 10b359c0 regs: b stack. Rebuild the live/dead gen and kill sets of one block by walking it backwards.
void __fastcall GdfCalcGenKillForLiveDead(BLOCK* b)
{
    GDFBLK* g = GB(b);
    TUPLE* t;

    GdfLiveGen = g->liveGen;
    GdfLiveKill = g->liveKill;
    GdfDeadGen = g->deadGen;
    GdfDeadKill = g->deadKill;
    SbvFreeList(GdfLiveGen);
    SbvFreeList(GdfLiveKill);
    SbvFreeList(GdfDeadGen);
    SbvFreeList(GdfDeadKill);
    SbvFreeList(g->liveIn);
    SbvFreeList(g->liveOut);
    SbvFreeList(g->deadIn);
    SbvFreeList(g->deadOut);
    if (!b->n.next)
        SbvCopy(GdfModifiableGlobalsAndStatics, g->liveOut);
    for (t = b->end->u.ins.prev; t != b->first; t = t->u.ins.prev)
        if (t->u.h.iflags & 1)
            GdfUpdateGenKillForLiveDead(t, b);
    SbvAnd(GdfUserNonEquivBaseSyms, GdfDeadGen);
}

// 10b35a80. One instruction, seen backwards: its destinations kill, its sources gen. Increments, assertions and
// artificial assigns are ignored.
void __fastcall GdfUpdateGenKillForLiveDead(TUPLE* t, BLOCK* b)
{
    TUPLE* l;
    u8 mark = ((u8*)t)[0x1d];

    if ((GoptIgnoreIncrements && mark == 4) || mark == GMARK_ASSERTION || mark == GMARK_ARTIFICIAL ||
        (mark == 0x12 && !GoptAssumesRemoved))
        return;
    for (l = t->u.instr.dst; l; l = l->u.h.next) {
        if ((TKBIT(l) & 6) && !LEAF_SYM(l)->def)
            GdfKillSym(LEAF_SYM(l));
    }
    for (l = t->u.instr.src; l; l = l->u.h.next) {
        switch (l->u.h.kind) {
        case TK_REG: case TK_SYM:
            if (!LEAF_SYM(l)->def)
                GdfGenSym(LEAF_SYM(l));
            break;
        case TK_SYMSET:
            GdfGenAliases(l->u.set.value);
            break;
        case TK_INDIR:
            GdfGenAliases(l->u.mem.pas);
            break;
        case TK_DATAADDR: case TK_CODEADDR: case TK_EA: case TK_ICONST: case TK_8: case TK_FCONST: case TK_TEXT:
            break;
        default: __assume(0);
        }
    }
}

// 10b35b60. A use of s: it is live above here (gen) and no longer killed; its overlapping members are no longer dead.
void __fastcall GdfGenSym(SYM* s)
{
    SYM *base = s->base, *m;
    SSR* ssr = base->ssr;

    if (ssr && (ssr->flags & 0x400))
        return;
    SbvSetBitGInl(s->key, GdfLiveGen);
    SbvClrBit(GdfLiveKill, s->key);
    for (m = s->base; m; m = m->equivNext) {
        if (m == s || SYM_BASE_OVL(m, s)) {
            SbvClrBit(GdfDeadGen, m->key);
            SbvSetBitGInl(m->key, GdfDeadKill);
        }
        if (Wvm_flag && m != s) {
            u16 mt = m->ty, st = s->ty;
            if (((mt >> 12) == 6 || (mt >> 12) == 7 || (st >> 12) == 6 || (st >> 12) == 7) && !((st ^ mt) & 0xfff) &&
                m->offset == s->offset) {
                SbvSetBitGInl(m->key, GdfLiveGen);
                SbvClrBit(GdfLiveKill, m->key);
            }
        }
    }
}

// 10b35cb0. A definition of s: it kills every member of its class that lies inside s's bytes, and (for a based
// hash var) every sym killed through it.
void __fastcall GdfKillSym(SYM* s)
{
    SYM *base = s->base, *m;
    SSR* ssr = base->ssr;
    HSHKILL* k;

    if (ssr && (ssr->flags & 0x400))
        return;
    for (m = base; m; m = m->equivNext) {
        if (SYM_WITHIN(m, s)) {
            SbvSetBitGInl(m->key, GdfLiveKill);
            SbvClrBit(GdfLiveGen, m->key);
            SbvSetBitGInl(m->key, GdfDeadGen);
            SbvClrBit(GdfDeadKill, m->key);
        }
    }
    if (s->hsh && s->hsh->opcode == OPBASED)
        for (k = s->kills; k; k = k->next)
            GdfKillSym(k->killed);
}

// 10b35d90. A reference through points-at set pas: its aliased syms are live-gen / dead-kill.
void __fastcall GdfGenAliases(unsigned int pas)
{
    SBV* d;
    SBV* g;

    g = HshAliasSymLiveGenVector[pas];
    d = HshAliasSymDeadKillVector[pas];
    SbvOr(g, GdfLiveGen);
    SbvMinus(g, GdfLiveKill);
    SbvOr(d, GdfDeadKill);
    SbvMinus(d, GdfDeadGen);
}

// 10b35de0. The block a loop containing b starts at: the back-arc destination of b, lowered to the lowest-numbered
// target of any back arc found going backwards from b.
BLOCK* __fastcall GdfFindStartOfLoop(BLOCK* b)
{
    BLOCK* dest = FgFindBackArcDest(b);
    BLOCK* p = b;

    if (p != dest) {
        for (; p != dest; p = (BLOCK*)p->n.prev) {
            GREDGE* e;
            BLOCK* m;
            for (e = p->n.succs; e; e = e->next_succ)
                if (((BLOCK*)e->dst)->number <= p->number)
                    break;
            if (!e)
                continue;
            m = 0;
            for (e = p->n.succs; e; e = e->next_succ) {
                BLOCK* d = (BLOCK*)e->dst;
                if (d->number <= p->number && (!m || d->number < m->number))
                    m = d;
            }
            if (m->number < dest->number)
                dest = m;
        }
    }
    return dest;
}

// Remove s's equivalence-class members overlapping s from the candidate set, drop their candidate mark, and note s
// as seen (mark 0x40, newLive).
static void GdfDropCandidates(SYM* s, SBV* cand, SBV* newLive)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext) {
        if (m == s || SYM_BASE_OVL(m, s)) {
            m->gflags &= ~0x20;
            SbvClrBitInl(cand, m->key);
        }
    }
    s->gflags |= 0x40;
    SbvSetBitInl(s->key, newLive);
}

// 10b35e60. The loop-bottom block b: a user variable that is live out of b only because it is live at the loop
// head, is not aliased, is not live out of the loop and is touched in the loop only by plain copies of itself, is
// really dead at the bottom: take it out of b's live-out and add it to its dead-out.
__forceinline static unsigned GdfSbvNextExInl32(SBVITER32* it)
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
#define GDF_SBV_FOREACH(v, k, it) for ((k) = SbvNextEx((v), (SBVITER*)(&(it))); (k) != (u32)-1; (k) = GdfSbvNextExInl32(&(it)))
__forceinline static void GdfDropCandidatesInl(SYM* s, SBV* cand, SBV* newLive)
{
    SYM* m;
    for (m = s->base; m; m = m->equivNext) {
        if (m == s || SYM_BASE_OVL(m, s)) {
            m->gflags &= ~0x20;
            SbvClrBitInl(cand, m->key);
        }
    }
    s->gflags |= 0x40;
    SbvSetBitInl(s->key, newLive);
}
void __fastcall GdfModifyLoopBottomLiveOut(BLOCK* b)
{
    GDFBLK* g = GB(b);
    BLOCK* hdr = FgFindBackArcDest(b);
    LOOP* lp = b->loop;
    SBV *cand, *loopLive, *newLive = 0;
    SBVITER32 it;
    u32 k;
    SYM *s, *m;

    if (!(hdr->loop == lp && lp && lp->tail == b && !(lp->flags & 1)))
        return;
    cand = GdfAllocBitVector();
    SbvCopy(g->liveOut, cand);
    SbvAnd(BESymTab->frameKeys, cand);
    GDF_SBV_FOREACH(PasAliasedSyms, k, it) {                // aliased syms cannot be proven dead
        s = SymKeyToSym(k);
        for (m = s->base; m; m = m->equivNext)
            if (m == s || SYM_BASE_OVL(m, s))
                SbvClrBit(cand, m->key);
    }
    loopLive = 0;
    if (cand->head) {
        loopLive = GdfAllocBitVector();
        GoptCalcLoopLiveOut(lp, loopLive);
        GDF_SBV_FOREACH(loopLive, k, it) {                  // live out of the loop
            s = SymKeyToSym(k);
            for (m = s->base; m; m = m->equivNext)
                if (m == s || SYM_BASE_OVL(m, s))
                    SbvClrBitInl(cand, m->key);
        }
        if (cand->head) {
            BLOCK* blk;
            GDF_SBV_FOREACH(cand, k, it)
                SymKeyToSym(k)->gflags |= 0x20;
            newLive = GdfAllocBitVector();
            for (blk = hdr; blk != (BLOCK*)b->n.next; blk = (BLOCK*)blk->n.next) {
                TUPLE* t;
                for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
                    TUPLE* l;
                    if (!(t->u.h.iflags & 1))
                        continue;
                    for (l = t->u.instr.src; l; l = l->u.h.next) {
                        if (!LEAF_IS_SYM(l))
                            continue;
                        s = LEAF_SYM(l);
                        if (!(s->gflags & 0x20)) {
                            if (s->base->ssr && !(s->gflags & 0x40))
                                GdfDropCandidatesInl(s, cand, newLive);
                        } else {
                            TUPLE* tree = t;
                            TUPLE* d = t->u.instr.dst;
                            TUPLE* use;
                            if (d && LEAF_IS_SYM(d) && LEAF_SYM(d)->def &&
                                (use = TupFindUseSym(t, LEAF_SYM(d), &use)) != 0)
                                tree = GoptFindTreeTop(use);
                            if (tree && tree->u.h.opcode == OPASSIGN && TupCmpLeafs(tree->u.instr.dst, l) == 0 &&
                                !GoptCoveredBySideEffect(t, l))
                                continue;
                            GdfDropCandidatesInl(s, cand, newLive);
                        }
                    }
                    for (l = t->u.instr.dst; l; l = l->u.h.next) {
                        if (!LEAF_IS_SYM(l))
                            continue;
                        s = LEAF_SYM(l);
                        if (!(s->gflags & 0x20)) {
                            if (s->base->ssr && !(s->gflags & 0x40))
                                GdfDropCandidatesInl(s, cand, newLive);
                        } else if (t->u.h.opcode != OPASSIGN)
                            GdfDropCandidatesInl(s, cand, newLive);
                    }
                }
            }
            GDF_SBV_FOREACH(newLive, k, it)
                SymKeyToSym(k)->gflags &= ~0x40;
            GDF_SBV_FOREACH(cand, k, it)
                SymKeyToSym(k)->gflags &= ~0x20;
            if (cand->head) {
                SbvMinus(cand, g->liveOut);
                SbvOr(cand, g->deadOut);
            }
        }
        SbvFreeHInl(loopLive);
    }
    SbvFreeHInl(cand);
    if (newLive)
        SbvFreeHInl(newLive);
}

/* ---- raw-offset helpers for SYM / SSR / LEAF bytes the shared structs do not name yet ---- */
#define GF32(p, o) (*(int*)((u8*)(p) + (o)))
#define GFU32(p, o) (*(u32*)((u8*)(p) + (o)))
#define GF16(p, o) (*(u16*)((u8*)(p) + (o)))
#define GF8(p, o) (*(u8*)((u8*)(p) + (o)))
#define SSR_ATTR(ssr) GFU32(ssr, 0x37)          // the SSR's attribute dword (unaligned): 0x1c000 storage class, 0x400000 gdf mark
#define LEAF_LIVEAFTER 0x10                     // lflags (+0x15) bit 4: this reference is the last use / dead store marker
#define GF_INSTR(t) ((t)->u.h.iflags & 1)

// 10b36920 regs: first/last on the stack. Backwards live/dead analysis of [first, last], then one pass over each
// block (GdfInstrLiveDead) that removes assignments whose destination is dead.
void __fastcall GdfRemoveDeadStores(BLOCK* first, BLOCK* last)
{
    BLOCK *b, *stop = (BLOCK*)first->n.prev;
    TUPLE *t, *next;
    TUPLE* l;
    GREDGE* e;

    if (!last->n.next)
        SbvCopy(GdfModifiableGlobalsAndStatics, GB(last)->liveOut);
    for (b = last; b != stop; b = (BLOCK*)b->n.prev) {          // forget what an earlier run recorded on the operands
        for (t = b->first; t != b->end; t = t->u.h.next) {
            if (!GF_INSTR(t))
                continue;
            if (t->u.h.opcode == OPINTRINSIC && t->u.intrin.intrin == 0xde) {
                TUPLE* use = TupFindUseSym(t, t->u.instr.dst->u.reg.sym, 0);
                if (use->u.h.opcode == OPASSIGN) {
                    TUPLE* d = use->u.instr.dst;
                    if (LEAF_IS_SYM(d)) {
                        SSR* ssr = LEAF_SYM(d)->base->ssr;
                        SYM* ds = LEAF_SYM(d);
                        if (ssr != 0 && GF8(ssr, 0x30) == 1 && (SSR_ATTR(ssr) & 0x1c000) == 0x4000 && GF32(ssr, 4) == 0)
                            SSR_ATTR(ds->ssr) |= 0x400000;
                    }
                }
            }
            for (l = t->u.instr.src; l; l = l->u.h.next) {
                if (LEAF_IS_SYM(l)) {
                    SYM* s = LEAF_SYM(l);
                    s->gflags &= 0xff9f;
                    SYM_GLIVE(s) = 0;
                    SYM_GDEAD(s) = 0;
                    GF8(l, 0x15) &= ~LEAF_LIVEAFTER;
                } else if (l->u.h.kind == TK_INDIR && GF32(l, 0x18)) {
                    SYM_GLIVE((SYM*)GF32(l, 0x18)) = 0;
                    SYM_GDEAD((SYM*)GF32(l, 0x18)) = 0;
                }
            }
            for (l = t->u.instr.dst; l; l = l->u.h.next) {
                if (LEAF_IS_SYM(l)) {
                    SYM* s = LEAF_SYM(l);
                    s->gflags &= 0xff9f;
                    SYM_GLIVE(s) = 0;
                    SYM_GDEAD(s) = 0;
                    GF8(l, 0x15) &= ~LEAF_LIVEAFTER;
                } else if (l->u.h.kind == TK_INDIR && GF32(l, 0x18)) {
                    SYM_GLIVE((SYM*)GF32(l, 0x18)) = 0;
                    SYM_GDEAD((SYM*)GF32(l, 0x18)) = 0;
                }
            }
        }
    }
    GdfUpdateDeadKillForAliasedSyms();
    GdfDeadIndirList = 0;
    GdfAvailGen = SbvCreateInl(8);
    GdfAvailKill = SbvCreateInl(8);
    GdfAvailAltered = SbvCreateInl(8);
    GdfUserNonEquivBaseSyms = GdfCalcUserNonEquivBaseSyms(8);
    for (b = last; b != stop; b = (BLOCK*)b->n.prev) {
        GDFBLK* g = GB(b);
        int loopBottom = 0;
        SBV *live, *dead;
        int sawInstr = 0;

        for (e = b->n.succs; e; e = e->next_succ) {
            if (b->number >= ((BLOCK*)e->dst)->number) {         // a back arc: b ends a loop
                BLOCK* start = GdfFindStartOfLoop(b);
                LOOP* lp = start->loop;
                BLOCK* p;
                if (lp && lp->head == start && lp->pad)
                    start = lp->pad;
                for (p = b; p != (BLOCK*)start->n.prev; p = (BLOCK*)p->n.prev)
                    GdfCalcGenKillForLiveDead(p);
                GdfCalcLiveDead(start, b);
                loopBottom = 1;
                break;
            }
        }
        if (b->n.succs && !(b->n.flags & GNF_SHARE_OUT)) {
            e = b->n.succs;
            SbvFreeList(g->liveOut);
            SbvCopy(GB(e->dst)->liveIn, g->liveOut);
            SbvFreeList(g->deadOut);
            SbvCopy(GB(e->dst)->deadIn, g->deadOut);
            for (e = e->next_succ; e; e = e->next_succ) {
                SbvOr(GB(e->dst)->liveIn, g->liveOut);
                SbvAnd(GB(e->dst)->deadIn, g->deadOut);
            }
            if (loopBottom && GoptInSdsuForm)
                GdfModifyLoopBottomLiveOut(b);
        }
        if (GoptDeletedLoopLiveInVariable || !b->loop || !b->loop->pad || b->f17e <= 1) {
            GdfDeadStoreBlk = 0;
        } else {
            GdfDeadStoreBlk = (int)b->loop->pad;
        }
        live = g->liveIn;                                        // the in sets double as the running sets of this pass
        dead = g->deadIn;
        SbvCopy(g->liveOut, live);
        SbvCopy(g->deadOut, dead);
        while (GdfDeadIndirList) {
            SYM_GDEAD(GdfDeadIndirList) = 0;
            GdfDeadIndirList = SYM_GINDIRNEXT(GdfDeadIndirList);
        }
        for (t = b->end->u.ins.prev; t != b->first; t = next) {
            next = t->u.ins.prev;
            if (!GF_INSTR(t))
                continue;
            if (t->u.h.kind == TK_INSTR)
                sawInstr = 1;
            GdfInstrLiveDead(&next, 0, t, live, dead, &next);
        }
        SbvAnd(GdfUserNonEquivBaseSyms, dead);
        if (sawInstr) {
            for (t = b->first->u.h.next; t; t = t->u.h.next) {
                if (GF_INSTR(t))
                    goto have_instr;
                if (t->u.h.kind == TK_BLOCK)
                    break;
            }
            GoptFlowAltered = 1;
        have_instr:;
        }
    }
    SbvFreeInl(GdfUserNonEquivBaseSyms);
    GdfTermGenKillForAvail();
}

#define SYMK_TMP 3          // SYM.kind (+4) of a temp: il_sym.h
#define LEAF_VOLATILE_SYM(l) ((l)->u.h.kind == TK_SYM && (GF8(LEAF_SYM(l), 6) & 1))
#define TINTRIN_ID(t) ((t)->u.intrin.intrin)
// the same-class / overlap test GdfInstrLiveDead repeats: m is s itself or overlaps it
#define SYM_SAMEORBASE(m, s) ((m) == (s) || SYM_BASE_OVL(m, s))

// 10b36da0. Backward step over one tuple t of a block. live / dead are the running sets (BLOCK liveIn / deadIn slots).
// A tuple whose destinations are all dead and which has no side effect is removed (GoptRemove, *nextOut = prior
// tuple when more than t goes). Otherwise its destinations become dead (GdfSetSymDead) and its sources live
// (GdfSetSymLive / GdfSetAliasSymsLive). Also: dead exit gotos (GdfHandleExitGoto), "x = y; z = x" folding when x is
// dead after, dead intrinsic outputs, and the GC/pop-state special cases.
void __fastcall GdfInstrLiveDead(TUPLE** next, int unused, TUPLE* t, SBV* live, SBV* dead, TUPLE** nextOut)
{
    TUPLE *d, *x, *q;
    u8 mark = GF8(t, 0x1d);
    int skipped;

    if (mark == 2 || mark == 1)
        return;
    GoptKillCnt++;
    if (GoptIgnoreIncrements && mark == 3)
        goto L_post;
    for (;;) {
        d = t->u.instr.dst;
        if (!d) {
            u32 op = t->u.h.opcode;
            if (t->u.h.kind == TK_BRANCH &&
                (GF32(t, 0x30) != 0 || op == 0x2c6 ||
                 (op > 0x315 && op < 0x477 && op != 0x381 && op != 0x399 && op != 0x408 && op != 0x409)) &&
                !(t->u.h.iflags & 8))
                goto L_exitgoto;
            break;
        }
        if (t->u.h.opcode == OPASSIGN && TupCmpLeafs(d, t->u.instr.src) == 0 && !TupQuerySideEffectHelper(t, 1))
            goto L_remove;
        GdfEquivMemberLive = 0;
        if (d->u.h.kind == TK_INDIR) {                      // *p = v where p is a user variable whose SSR is flagged
            TUPLE* b = d->u.mem.base;
            if (LEAF_IS_SYM(b)) {
                SSR* ssr = LEAF_SYM(b)->base->ssr;
                if (ssr && GF8(ssr, 0x30) == 1 && (SSR_ATTR(ssr) & 0x1c000) == 0x4000 && GF32(ssr, 4) == 0 &&
                    (SSR_ATTR(ssr) & 0x400000))
                    d = b;
            }
        }
        if (!LEAF_IS_SYM(d)) {
            u8 kind = d->u.h.kind;
            if (kind == TK_INDIR && GF32(d, 0x18)) {
                SYM* hv = (SYM*)GF32(d, 0x18);
                if (SYM_GDEAD(hv)) {
                    TUPLE* b = d->u.mem.base;
                    if (!LEAF_IS_SYM(b) || !LEAF_SYM(b)->def) {
                        u32 key = LEAF_SYM(b)->key;
                        TUPLE* p;
                        TUPLE* hit = 0;
                        GdfZeroGenKillForAvail();
                        GdfUpdateGenKillForAvail(t);
                        for (p = t->u.h.next; p; p = p->u.h.next) {
                            if (!GF_INSTR(p))
                                continue;
                            for (q = p->u.instr.dst; q; q = q->u.h.next) {
                                if (q->u.h.kind == TK_INDIR) {
                                    if (TupCmpLeafs(q, d) == 0) {
                                        if (SbvTestBit(GdfAvailAltered, key))
                                            goto L_post;
                                        hit = p;
                                        goto L_scanned;
                                    }
                                } else if (LEAF_IS_SYM(q))
                                    GdfKillExpr(LEAF_SYM(q), 0);
                            }
                            GdfUpdateGenKillForAvail(p);
                        }
                    L_scanned:
                        if (!ItfUseInRange(t->u.h.next, hit, q) && !TupQuerySideEffectHelper(t, 1))
                            goto L_remove;
                    }
                }
            } else {
                if (kind == TK_SYMSET && t->u.h.kind == TK_INTRINSIC && (TINTRIN_ID(t) == 0xad || TINTRIN_ID(t) == 0xac)) {
                    SYM* s = ItfSimplePasIndex(GF32(d, 0x18));
                    if (s) {
                        SYM* m;
                        if (GdfIsSymDead(s, dead))
                            goto L_remove;
                        for (m = s->base; m; m = m->equivNext)
                            if (SYM_SAMEORBASE(m, s) && GdfIsSymLive(m, live))
                                goto L_equivlive;
                        goto L_remove;
                    }
                }
                if (t->u.h.kind == TK_CALL && kind == TK_SYMSET) {
                    for (q = t->u.instr.src->u.h.next; q; q = q->u.h.next) {
                        TUPLE* def;
                        if (LEAF_IS_SYM(q) && (def = (TUPLE*)LEAF_SYM(q)->def) != 0 && def->u.h.opcode == 0x29d &&
                            LEAF_IS_SYM(def->u.instr.src) && (def = (TUPLE*)LEAF_SYM(def->u.instr.src)->def) != 0 &&
                            def->u.h.kind == TK_INTRINSIC && TINTRIN_ID(def) == 0xdf)
                            goto L_post;
                    }
                    for (q = t->u.instr.dst;;) {
                        TUPLE* cur;
                        SYM *s, *m;
                        if (!q) {
                            TupFreeList(t->u.instr.dst);
                            t->u.instr.dst = 0;
                            goto L_remove;
                        }
                        cur = q;
                        q = q->u.h.next;
                        if (cur->u.h.kind != TK_SYMSET || !(s = ItfSimplePasIndex(GF32(cur, 0x18))) ||
                            TupCallSideEffectCardinality(cur) > 1)
                            break;
                        if (!GdfIsSymDead(s, dead))
                            for (m = s->base; m; m = m->equivNext)
                                if (SYM_SAMEORBASE(m, s) && GdfIsSymLive(m, live))
                                    goto L_post;
                    }
                    goto L_post;
                }
            }
            break;
        } else {
            SYM* s = LEAF_SYM(d);
            SYM* m;
            if (!GdfIsSymDead(s, dead)) {
                for (m = s->base; m; m = m->equivNext) {
                    if (SYM_SAMEORBASE(m, s) && GdfIsSymLive(m, live)) {
                    L_equivlive:
                        GdfEquivMemberLive = 1;
                        goto L_post;
                    }
                }
            }
            if (GoptIgnoreIncrements && t->u.h.opcode == OPASSIGN && mark == 4) {
                TUPLE* src = t->u.instr.src;
                if (!LEAF_IS_SYM(src)) {
                    if (src->u.h.kind != TK_ICONST)
                        ICE(0xb9b);
                    if (src->u.h.next)
                        ICE(0xb9c);
                } else {
                    SYM* ss = LEAF_SYM(src);
                    u8 r = ss->def ? SYM_GLIVE(ss) : SbvTestBit(LoptIrregularInductionVariableBases, ss->key);
                    if (r)
                        break;
                }
            }
            if (!TupQuerySideEffectForDeadStore(t))
                goto L_remove;
            {
                u32 op = t->u.h.opcode;
                if (op == 0x2e5 || (op == OPINTRINSIC && (TINTRIN_ID(t) == 0xdf || TINTRIN_ID(t) == 0xde))) {
                    TUPLE *src, *def, *arg, *call, *x2, *def3, *y, *def4;
                    if (TupQuerySideEffectHelper(d, 0) || LEAF_VOLATILE_SYM(d))
                        break;
                    if (op != OPINTRINSIC || TINTRIN_ID(t) != 0xdf)
                        goto L_remove;
                    src = t->u.instr.src;
                    if (!LEAF_IS_SYM(src) || !(def = (TUPLE*)LEAF_SYM(src)->def))
                        ICE(0xbcc);
                    if (def->u.h.opcode != OPARG)
                        ICE(0xbd0);
                    arg = def->u.instr.src;
                    if (!LEAF_IS_SYM(arg) || !(call = (TUPLE*)LEAF_SYM(arg)->def))
                        goto L_remove;
                    if (call->u.h.opcode != OPCALL)
                        goto L_remove;
                    if (!TupQuerySideEffectHelper(call, 1))
                        goto L_remove;
                    if (!call->u.instr.src->u.h.next)
                        ICE(0xbde);
                    x2 = call->u.instr.src->u.h.next;
                    if (!LEAF_IS_SYM(x2) || !(def3 = (TUPLE*)LEAF_SYM(x2)->def))
                        ICE(0xbdf);
                    if (def3->u.h.opcode != OPARG)
                        ICE(0xbe3);
                    y = def3->u.instr.src;
                    if (LEAF_IS_SYM(y) && (def4 = (TUPLE*)LEAF_SYM(y)->def)) {
                        SSR* nm;
                        if (def4->u.h.opcode != OPINTRINSIC)
                            ICE(0xbe8);
                        if (GF16(def4, 0x30) != 0xde)
                            ICE(0xbe9);
                        {
                            TUPLE* inner = (TUPLE*)LEAF_SYM(def4->u.instr.src)->def;
                            nm = newnametab((SSR**)Symtab, 6, GF32(inner->u.instr.src, 0x18), 1, 0, 4, 0, 0);
                        }
                        TupReplaceSrc(def3, def3->u.instr.src, TupMakeDataAddr(OPLOCAL, SymMakeUserVar(nm)));
                        goto L_remove;
                    }
                    ICE(0xbe4);
                }
            }
            {
                u8 k = t->u.h.kind;
                if (k != TK_CALL && k != TK_INTRINSIC && !(k == TK_TUPLIST && t->u.h.opcode == OPASM)) {
                    if (!TupQuerySideEffectDst(t) && (t->u.h.kind == TK_INSTR || t->u.h.kind == TK_MBINSTR)) {
                        SYM* tmp = SymMakeTmpReg((TY)0);
                        tmp->def = t;
                        TupRemoveDst(t, d);
                        d = TupMakeReg(0x279, tmp->ty, tmp, tmp);
                        TupAppendDst(t, d);
                    }
                    if (d->u.h.kind == TK_REG && LEAF_SYM(d)->kind == SYMK_TMP && LEAF_SYM(d)->def) {
                        TUPLE* ex = TupMakeExcept(0, 0);
                        TupAppendSrc(ex, d);
                        ex->u.h.next = t->u.h.next;
                        t->u.h.next = ex;
                        ex->u.ins.prev = t;
                        ex->u.h.next->u.ins.prev = ex;
                        if (t->u.h.opcode == OPCMP)
                            t->u.h.opcode = OPSUB;
                    }
                    break;
                }
            }
            if (TupQuerySideEffectHelper(d, 0) || (d->u.h.kind == TK_SYM && (GF8(LEAF_SYM(d), 6) & 1))) {
                if (LEAF_IS_SYM(d) && LEAF_SYM(d)->kind == SYMK_TMP) {
                    SYM* ds = LEAF_SYM(d);
                    if (!ds->base->equivNext)
                        ds->def = 0;
                    else
                        SymSetSyDef(ds, 0);
                    if (d->u.h.kind == TK_REG)
                        TupChangeToSym(d);
                }
                break;
            }
            TupRemoveDst(t, d);
            if (!t->u.instr.dst)
                break;
        }
    }
    goto L_post;

L_exitgoto:
    skipped = 0;
    x = t;
    for (;;) {
        x = GdfFindNextLabelOrRealInstr(x, &skipped);
        if (!x)
            break;
        if (x->u.h.kind == TK_LABEL && ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple == x) {
            GdfHandleExitGoto(t, skipped);
            if (!skipped)
                goto L_remove;
            return;
        }
        if (x->u.h.opcode == 0x2c7 || x->u.h.opcode == 0x2c5) {
            GdfHandleExitGoto(t, skipped);
            return;
        }
        if (GF_INSTR(x))
            break;
    }
    x = ((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple;
    do {
        x = GdfFindNextLabelOrRealInstr(x, &skipped);
        if (!x)
            break;
        if (x->u.h.opcode == 0x2c7 || x->u.h.opcode == 0x2c5) {
            GdfHandleExitGoto(t, 0);
            goto L_remove;
        }
    } while (!GF_INSTR(x));

L_post:
    // "x = e; y = x" with x dead afterwards becomes "y = e": fold the pair into the earlier assign
    if (t->u.h.opcode == OPASSIGN) {
        TUPLE* prev = t->u.ins.prev;
        if (prev->u.h.opcode == OPASSIGN) {
            TUPLE* pd = prev->u.instr.dst;
            if (pd->u.h.kind == TK_SYM && t->u.instr.src->u.h.kind == TK_SYM &&
                (!LEAF_IS_SYM(t->u.instr.dst) || !LEAF_SYM(t->u.instr.dst)->def) && GF8(prev, 0x1d) == 0 && mark == 0) {
                SYM* ps = LEAF_SYM(pd);
                SYM* s2 = LEAF_SYM(t->u.instr.src);
                if (ps->base == s2->base && s2->offset <= ps->offset && ps->size + ps->offset <= s2->size + s2->offset &&
                    s2->size == ps->size) {
                    SYM* m;
                    if (!GdfIsSymDead(s2, dead)) {
                        for (m = s2->base; m; m = m->equivNext)
                            if (SYM_SAMEORBASE(m, s2) && GdfIsSymLive(m, live))
                                goto L_notdead;
                    }
                    if (!TupQuerySideEffectDst(t) && !TupQuerySideEffectHelper(t, 1) &&
                        (!Wvm_flag || GoptWvmCanCopyPropValue(ps, s2, prev))) {
                        TUPLE *nl, *scan;
                        TY oldty;
                        for (scan = t->u.instr.src->u.h.next; scan; scan = scan->u.h.next)
                            if ((GF8(scan, 0x14) & 0x20) && GF32(scan, 0x18) == (int)s2)
                                goto L_notdead;
                        if (LoptKeepDeadStoredIrregularInductiveVars) {
                            TUPLE* dl = t->u.instr.dst;
                            if (LEAF_IS_SYM(dl) && SbvTestBit(LoptInductionVariable, LEAF_SYM(dl)->key))
                                goto L_notdead;
                        }
                        oldty = pd->u.h.type;
                        nl = TupReplaceDst(prev, pd, t->u.instr.dst);
                        if (nl->u.h.kind == TK_SYM) {
                            SYM* ns = LEAF_SYM(nl);
                            SYM* eq = SymMakeEquiv(ns, oldty, nl->u.h.type & 0xfff, 0);
                            nl->u.reg.sym = eq;
                            if (eq == ns) {
                                if (eq->kind == SYMK_TMP && !eq->def) {
                                    SYM* ts = LEAF_SYM(t->u.instr.src);
                                    if ((ts->base->ssr || (ts->kind == SYMK_TMP && !ts->def && (GF8(ts, 7) & 4))) &&
                                        !(CurFunc->flags & 0x80))
                                        GF8(eq, 7) |= 4;
                                }
                            } else if (eq->kind == SYMK_TMP && !eq->def) {
                                GF8(eq, 7) |= 4;
                                GF8(ns, 7) |= 4;
                            }
                        } else if (nl->u.h.kind == TK_INDIR) {
                            nl->u.h.type = oldty;
                            if (GF32(nl, 0x18))
                                GoptRehashMemRefs(nl);
                            goto L_hash;
                        }
                        nl->u.h.type = oldty;
                    L_hash:
                        if (GF32(prev, 0x24))
                            HshEnterAssign(prev, 1);
                        if (GF32(t, 0x24) && LEAF_IS_SYM(t->u.instr.dst)) {
                            SYM* ds = LEAF_SYM(t->u.instr.dst);
                            GOPTLIST** pp = (GOPTLIST**)&GF32(ds, 0x40);
                            GOPTLIST* n;
                            if (*pp) {
                                if (GF32(*pp, 4) == GF32(t, 0x24))
                                    *pp = *(GOPTLIST**)*pp;
                                else
                                    for (n = *pp; *(GOPTLIST**)n; n = *(GOPTLIST**)n)
                                        if (GF32(*(GOPTLIST**)n, 4) == GF32(t, 0x24)) {
                                            *(GOPTLIST**)n = **(GOPTLIST***)n;
                                            break;
                                        }
                            }
                        }
                        if (!LEAF_IS_SYM(nl) || LEAF_SYM(nl)->kind != SYMK_TMP)
                            GF16(prev, 0x14) = (u16)GF32(t, 0x14);
                        goto L_remove;
                    }
                }
            }
        }
    }
    goto L_notdead;

L_remove:
    if (LoptKeepDeadStoredIrregularInductiveVars) {
        for (q = t->u.instr.dst; q; q = q->u.h.next) {
            if (LEAF_IS_SYM(q) && SbvTestBit(LoptIrregularInductionVariableBases, LEAF_SYM(q)->key))
                goto L_post;
        }
    }
    GdfNoteDeadStore(t);
    if ((Function->flags & 0x40000) && t->u.h.kind == TK_INTRINSIC && TINTRIN_ID(t) == 0x6eb) {
        *nextOut = GoptFindPrevTupNoArgPopState(*nextOut, t);
        GoptRewriteDeadPopState(t);
    }
    GoptRemove(t);
    return;

L_notdead:
    for (q = t->u.instr.dst; q; q = q->u.h.next) {
        if (q->u.h.kind < 3) {
            GdfSetSymDead(q, live, dead);
            if (GdfDeadIndirList && t->u.h.opcode == OPASSIGN)
                GdfUpdateDeadIndirList(LEAF_SYM(q), 0);
        } else if (q->u.h.kind == TK_INDIR) {
            SYM* hv = (SYM*)GF32(q, 0x18);
            if (hv && !SYM_GDEAD(hv)) {
                SYM_GDEAD(hv) = 1;
                SYM_GINDIRNEXT(hv) = GdfDeadIndirList;
                GdfDeadIndirList = hv;
            }
        } else if (t->u.h.kind == TK_INTRINSIC && (TINTRIN_ID(t) == 0xad || TINTRIN_ID(t) == 0xac)) {
            SYM* ps = ItfSimplePasIndex(GF32(q, 0x18));
            if (ps) {
                TUPLE* a0 = t->u.instr.src;
                TUPLE* first = ((TUPLE*)LEAF_SYM(a0)->def)->u.instr.src;
                SYM* s4 = LEAF_SYM(first);
                if (s4->base == ps->base) {
                    TUPLE* c = ((TUPLE*)LEAF_SYM(a0->u.h.next)->def)->u.instr.src;
                    if (c->u.h.kind == TK_ICONST && (int)c->u.icon.value == s4->size)
                        GdfSetSymDead(first, live, dead);
                }
            }
        }
    }
    if (t->u.h.kind == TK_TUPLIST && t->u.h.opcode == OPASM) {
        TUPLE* a = t->u.instr.dst;
        if (a && LEAF_IS_SYM(a)) {
            u16 c = a->u.h.type >> 12;
            if (c == 6 || c == 7) {
                TUPLE* b = a->u.h.next;
                if (b && LEAF_IS_SYM(b)) {
                    u16 c2 = b->u.h.type >> 12;
                    if (c2 == 6 || c2 == 7) {
                        SYM* as = LEAF_SYM(a);
                        SYM* bs = LEAF_SYM(b);
                        SYM* ab = as->base;
                        if (ab == bs->base && as->offset == 0 && as->size == 4 && bs->offset == 4 && bs->size == 4 && ab->size == 8) {
                            GF8(a, 0x15) &= ~LEAF_LIVEAFTER;
                            a->u.reg.sym = ab;
                            GdfSetSymDead(a, live, dead);
                            a->u.reg.sym = as;
                        }
                    }
                }
            }
        }
    }
    for (q = t->u.instr.src; q; q = q->u.h.next) {
        switch (q->u.h.kind) {
        case TK_REG:
        case TK_SYM:
            GdfSetSymLive(q, live, dead);
            break;
        case TK_SYMSET:
            GdfSetAliasSymsLive(GF32(q, 0x18), dead, live);
            GdfUpdateDeadIndirList(0, GF32(q, 0x18));
            break;
        case TK_REGSET:
            ICE(0xe63);
        case TK_INDIR:
            GdfSetAliasSymsLive(GF32(q, 0x1c), dead, live);
            GdfUpdateDeadIndirList(0, GF32(q, 0x1c));
            break;
        }
    }
}

// 10b37d30 regs: t eax. A store is being deleted: remember whether it touched an induction variable or (in a
// loop with a pad) a live-in variable, so GlobalOptimize knows another pass is needed.
void __fastcall GdfNoteDeadStore(TUPLE* t)
{
    TUPLE* l;

    if (GF8(t, 0x1d) == 4)
        return;
    for (l = t->u.instr.src; l; l = l->u.h.next) {
        if (LEAF_IS_SYM(l)) {
            SYM* s = LEAF_SYM(l);
            if (GF8(s, 0x36) & 1)
                GoptDeletedInductionVariableUse = 1;
            if (GdfDeadStoreBlk && l->u.h.kind == TK_SYM && SbvTestBit(GB((BLOCK*)GdfDeadStoreBlk)->liveIn, s->key))
                GoptDeletedLoopLiveInVariable = 1;
        }
    }
}

// 10b37da0. Is s live? (a multi-def sym keeps the flag in the SYM, a single-def one is in the set)
__declspec(noinline) unsigned char __fastcall GdfIsSymLive(SYM* s, SBV* live)
{
    if (s->def)
        return SYM_GLIVE(s);
    return SbvTestBit(live, s->key);
}

// 10b37dc0. Same for "dead".
unsigned char __fastcall GdfIsSymDead(SYM* s, SBV* dead)
{
    if (s->def)
        return SYM_GDEAD(s);
    return SbvTestBit(dead, s->key);
}

// 10b37de0. The reference l is a use: its sym (and, under /clr safe mode, same-size 6/7-class equivalents) becomes
// live and every overlapping class member stops being dead.
void __fastcall GdfSetSymLive(TUPLE* l, SBV* live, SBV* dead)
{
    SYM *s = LEAF_SYM(l), *m;

    if (!s->def) {
        if (!SbvTestBit(live, s->key)) {
            GF8(l, 0x15) |= LEAF_LIVEAFTER;
            SbvSetBitGInl(s->key, live);
        }
        for (m = s->base; m; m = m->equivNext) {
            if ((m == s || SYM_BASE_OVL(m, s)))
                SbvClrBit(dead, m->key);
            if (Wvm_flag && m != s) {
                TY mt = m->ty, st = s->ty;
                if ((mt >> 12) == 6 || (mt >> 12) == 7 || (st >> 12) == 6 || (st >> 12) == 7) {
                    if (!((st ^ mt) & 0xfff) && m->offset == s->offset)
                        SbvSetBitGInl(m->key, live);
                }
            }
        }
    } else {
        if (!SYM_GLIVE(s)) {
            GF8(l, 0x15) |= LEAF_LIVEAFTER;
            SYM_GLIVE(s) = 1;
        }
        for (m = s->base; m; m = m->equivNext)
            if ((m == s || SYM_BASE_OVL(m, s)))
                SYM_GDEAD(m) = 0;
    }
}

// 10b37f30. The reference l is a definition: its sym and every class member inside it become dead and not live.
void __fastcall GdfSetSymDead(TUPLE* l, SBV* live, SBV* dead)
{
    SYM *s = LEAF_SYM(l), *m;

    if (!GdfIsSymLive(s, live) && !GdfEquivMemberLive)
        GF8(l, 0x15) |= LEAF_LIVEAFTER;
    if (!s->def) {
        for (m = s->base; m; m = m->equivNext) {
            if (s->offset <= m->offset && s->size + s->offset >= m->size + m->offset) {
                unsigned key = m->key;
                SbvClrBit(live, key);
                SbvSetBitGInl(key, dead);
            }
        }
    } else {
        for (m = s->base; m; m = m->equivNext) {
            if (s->offset <= m->offset && s->size + s->offset >= m->size + m->offset) {
                SYM_GLIVE(m) = 0;
                SYM_GDEAD(m) = 1;
            }
        }
    }
}

// 10b38000. A reference through points-at set pas is a use of every sym it may touch: each becomes live (and loses
// "dead").
void __fastcall GdfSetAliasSymsLive(unsigned pas, SBV* dead, SBV* live)
{
    PASNODE* n;
    SYM *s, *m;

    pas = GDF_REAL_PAS(pas);
    n = PointsAtSets[pas];
    while (n) {
        PASNODE* saved = 0;
        if (n->sym->kind == 0xc) {
            saved = n;
            n = (PASNODE*)GF32(n->sym, 0x34);
            if (!n) { n = saved->next; continue; }
        }
        s = n->sym;
        {
            SSR* ssr = s->base->ssr;
            if (ssr && (GFU32(ssr, 0x20) & 0x400)) {
                n = n->next;
                if (!n && saved) n = saved->next;
                continue;
            }
            if (!GdfIsSymLive(s, live))
                SbvSetBitGInl(s->key, live);
            for (m = s->base; m; m = m->equivNext)
                SbvClrBitInl(dead, m->key);
        }
        n = n->next;
        if (!n && saved) n = saved->next;
    }
}

// 10b38140. A sym that stores through a hash var of OPBASED stays alive: clear the dead mark of the based var.
void __fastcall GdfMarkNonDeadIndirs(SYM* s)
{
    SYMLINK* l;

    if (GF32(s, 0x4c) == GoptKillCnt)
        return;
    GF32(s, 0x4c) = GoptKillCnt;
    if (s->hsh) {
        u32 op = s->hsh->opcode;
        if (op == OPBASED) {
            SYM_GDEAD(s) = 0;
            return;
        }
        if (op == OPASSIGN || op == 0x297)
            return;
    }
    for (l = (SYMLINK*)GF32(s, 0x38); l; l = l->next)
        GdfMarkNonDeadIndirs(l->sym);
}

// 10b38190. Maintain GdfDeadIndirList (the syms known dead "through an indirection"). With a sym: its equivalence
// class is no longer known dead; with a pas: entries that interfere with it are dropped; with neither: the list is
// emptied.
void __fastcall GdfUpdateDeadIndirList(SYM* s, unsigned pas)
{
    SYM *p, *nx, *keep = 0;
    __declspec(noinline) void __fastcall GdfMarkNonDeadIndirs(SYM*);

    if (s) {
        if (s->base == s) {
            for (p = s; p; p = p->equivNext)
                GdfMarkNonDeadIndirs(p);
        } else
            GdfMarkNonDeadIndirs(s);
        p = GdfDeadIndirList;
        if (p) {
            do {
                nx = SYM_GINDIRNEXT(p);
                if (SYM_GDEAD(p)) {
                    SYM_GINDIRNEXT(p) = keep;
                    keep = p;
                }
                p = nx;
            } while (p);
        }
        GdfDeadIndirList = keep;
        return;
    }
    if (!pas) {
        p = GdfDeadIndirList;
        if (p) {
            do {
                nx = SYM_GINDIRNEXT(p);
                SYM_GDEAD(p) = 0;
                p = nx;
            } while (p);
        }
        GdfDeadIndirList = 0;
        return;
    }
    p = GdfDeadIndirList;
    while (p) {
        nx = SYM_GINDIRNEXT(p);
        if (ItfPasInterf(pas, GF32(p, 0x1c)) != 0) {
            SYM_GDEAD(p) = 0;
        } else {
            SYM_GINDIRNEXT(p) = keep;
            keep = p;
        }
        p = nx;
    }
    GdfDeadIndirList = keep;
}

// 10b38270. The next label or real instruction after t (skipping assertions, artificial assigns, and OPPROBE-like
// markers); *skipped is set when something was skipped.
TUPLE* __fastcall GdfFindNextLabelOrRealInstr(TUPLE* t, int* skipped)
{
    u8 m;

    for (;;) {
        do {
            t = t->u.h.next;
            if (!t)
                return 0;
        } while (!GF_INSTR(t) && t->u.h.kind != TK_LABEL);
        m = GF8(t, 0x1d);
        if (m != 2 && m != 1 && m != 0x12 &&
            (t->u.h.kind != TK_EHINSTR || t->u.h.opcode != 0x2f1 || GF32(GF32(t, 0x20), 4) != 5))
            return t;
        *skipped = 1;
    }
}

// 10b382d0 regs: t esi, toExit edi. The goto t is to the exit / next label: delete the flow arc and the goto's
// operand (and, when toExit, rewrite the tuple as an OPEXITGOTO-less return).
void __fastcall GdfHandleExitGoto(TUPLE* t, int toExit)
{
    TUPLE* p;
    BLOCK* dst;
    BLOCK* from;

    if (PogoFlag)
        PogoTupCondToUncondBranch(t, toExit);
    for (p = t->u.h.next; p && p->u.h.kind != TK_BLOCK; p = p->u.h.next)
        ;
    from = (BLOCK*)((BLOCK*)GF32(p, 0x20))->n.prev;
    if (toExit)
        dst = *(BLOCK**)from;
    else
        dst = (BLOCK*)GF32(((SSR_LABEL*)t->u.instr.src->u.sym.u.ssr)->tuple, 0x20);
    GoptDeleteFlowArc(from, dst, (FUNC*)Function, 1);
    TupFreeList((TUPLE*)GF32(t, 0x30));
    GF32(t, 0x30) = 0;
    if (toExit) {
        t->u.h.opcode = 0x2c0;
        TupRemoveSrc(t, t->u.instr.src);
        GF8(t, 0xa) &= 0xf0;
    }
}

// the "make a fresh temp reg for the value now defined by `def`" step shared by the SDSU rewrites
static TUPLE* GdfSplitDefToTmp(TUPLE* def, TY ty)
{
    SYM* tmp = SymMakeTmpReg(ty);
    TUPLE* nl = TupAlloc(TK_REG);
    nl->u.h.opcode = 0x279;
    nl->u.h.type = ty;
    nl->u.reg.sym = tmp;
    nl->u.reg.reg = tmp;
    TupReplaceDst(def, def->u.instr.dst, nl);
    tmp->def = def;
    return nl;
}

// insert the replicated tree `root` (head) in front of `t`
static void GdfSpliceTreeBefore(TUPLE* t, TUPLE* root)
{
    TUPLE* p = t->u.ins.prev;
    TUPLE* after = p->u.h.next;
    TUPLE* tail;

    p->u.h.next = root;
    root->u.ins.prev = p;
    if (after) {
        for (tail = root; tail->u.h.next; tail = tail->u.h.next)
            ;
        tail->u.h.next = after;
        after->u.ins.prev = tail;
    }
}

// 10b38350. Over [first, *pend): re-expand the single-use temps GdfBuildSdsu made: an intrinsic 0x6ec..0x6ee result,
// and each source whose temp has a recorded single-use def (SYM +0x58/+0x5c) is rebuilt: the def tree is moved before
// the user (first use) or replicated (later uses).
void __fastcall GdfSdsuRestoreTemps(TUPLE* first, TUPLE** pend)
{
    TUPLE *end = *pend, *t, *next, *l, *nl;

    for (t = first; t != end; t = next) {
        next = t->u.h.next;
        if (!GF_INSTR(t))
            continue;
        if (t->u.h.kind == TK_INTRINSIC) {
            u16 id = TINTRIN_ID(t);
            if (((Intrin_attrs[id].flags & 0x20) || (id == 0x140 && !GenFiber)) &&
                (id == 0x6eb || !(Intrin_attrs[id].flags & 0x1000000) || !TupCallReferenceTooBigPasIndex(t)) &&
                (u32)(id - 0x6ec) < 3) {
                TUPLE* d = t->u.instr.dst;
                if (!LEAF_IS_SYM(d) || !LEAF_SYM(d)->def) {
                    SYM* ds = LEAF_SYM(d);
                    if (!(SYM_SDSU_FLAGS(ds) & 2)) {
                        SYM_SDSU_FLAGS(ds) &= 0xfffe;
                        SYM_SDSU_DEF(ds) = t;
                    } else {
                        TUPLE* tmp = TupMakeTmpReg(d->u.h.type);
                        TupMakeUnary(OPASSIGN, d->u.h.type, tmp, d, TupInsertAfter, t);
                        TupReplaceDst(t, t->u.instr.dst, tmp);
                        LEAF_SYM(tmp)->def = t;
                    }
                }
            }
        }
        for (l = t->u.instr.src; l; l = (TUPLE*)GF32(l, 0)) {
            SYM* s;
            TUPLE* def;
            if (!LEAF_IS_SYM(l))
                continue;
            s = LEAF_SYM(l);
            def = SYM_SDSU_DEF(s);
            if (def && !(SYM_SDSU_FLAGS(s) & 2)) {
                if (!(SYM_SDSU_FLAGS(s) & 1)) {                 // first use: move the def tree here
                    TY ty = def->u.instr.dst->u.h.type;
                    nl = GdfSplitDefToTmp(def, ty);
                    SduMoveTreeBefore(t, def);
                    SYM_SDSU_FLAGS(s) |= 1;
                    GdfSdsuRestoreTemps(def, &t);
                } else {                                        // further uses: replicate it
                    TUPLE *root, *last;
                    nl = SduReplicateDeftree(def->u.instr.dst, 0, &root, &last);
                    GdfSpliceTreeBefore(t, root);
                    GdfSdsuRestoreTemps(root, &t);
                }
                TupReplaceSrc(t, l, nl);
            }
        }
    }
}

// 10b385a0 regs: f stack. Under /clr WVM: forget the SDSU def info of every sym, record the single-def temps of the
// intrinsics 0x6ec..0x6ee again, then expand them (GdfSdsuRestoreTemps).
void __fastcall GdfWvmRestoreSdsu(FUNC* f)
{
    SYMPOOL* pool;
    SYM* s;
    TUPLE* t;

    if (Wvm_flag) {
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = (SYM*)((u8*)pool + 0xc); (u8*)s < (u8*)pool->bump; s++) {
            if (s->kind != 0x10) {
                SYM_SDSU_FLAGS(s) &= 0xfffc;
                SYM_SDSU_DEF(s) = 0;
            }
        }
    }
    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (!GF_INSTR(t))
            continue;
        if (t->u.h.opcode == 0x2cc) {
            int id = TINTRIN_ID(t);
            int attr = GF8(Intrin_attrs + id, 0) & 0x20;
            int fiber = (id == 0x140 && !GenFiber);
            int ok = (id == 0x6eb || !(Intrin_attrs[id].flags & 0x1000000) ||
                      !TupCallReferenceTooBigPasIndex(t));
            if ((attr || fiber) && ok && (u32)(id - 0x6ec) <= 2) {
                TUPLE* d = t->u.instr.dst;
                SYM* ds = LEAF_SYM(d);
                if ((!LEAF_IS_SYM(d) || !ds->def) && !(GF8(ds, 0x5c) & 2) && !TupQuerySideEffectHelper(t, 1) &&
                    !SduTreeQuerySideEffect2(t)) {
                    if (!SYM_SDSU_DEF(ds))
                        SYM_SDSU_DEF(ds) = t;
                    else if (TupCmpInstrs(t, SYM_SDSU_DEF(ds)))
                        SYM_SDSU_FLAGS(ds) |= 2;
                    continue;
                }
            }
        }
        {
            TUPLE* l;
            for (l = t->u.instr.dst; l; l = l->u.h.next)
                if (LEAF_IS_SYM(l) && !LEAF_SYM(l)->def)
                    SYM_SDSU_FLAGS(LEAF_SYM(l)) |= 2;
        }
    }
    GdfSdsuRestoreTemps(((BLOCK*)f->fg->g.first)->first, &((BLOCK*)f->fg->g.last)->end);
    }
}

// 10b38730 regs: f, first, last. Single-def single-use temps: walk the blocks backwards (live-out as the running
// set), let GdfInstrSdsu record and pair up the one use of each temp, then GdfSDSUInterf turns pairs that cannot be
// folded back into multi-use temps.
void __fastcall GdfBuildSdsu(FUNC* f, BLOCK* first, BLOCK* last)
{
    SYMPOOL* pool;
    SYM* s;
    SBV *a, *b, *c;
    BLOCK* blk;
    TUPLE *t, *next;

    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        for (s = (SYM*)((u8*)pool + 0xc); (u8*)s < (u8*)pool->bump; s++) {
            if (s->kind != 0x10) {
                s->gflags &= 0xfdff;
                SYM_GLIVE(s) = 0;
                SYM_GDEAD(s) = 0;
                SYM_SDSU_DEF(s) = 0;
                SYM_SDSU_LEAF(s) = 0;
            }
        }
    }
    GdfEquivMemberLive = 0;
    a = SbvCreateInl(8);
    b = SbvCreateInl(8);
    c = SbvCreateInl(8);
    for (blk = last; blk != (BLOCK*)first->n.prev; blk = (BLOCK*)blk->n.prev) {
        SbvCopy(GB(blk)->liveOut, a);
        SbvFreeListInl(c);
        for (t = blk->end->u.ins.prev; t != blk->first; t = next) {
            next = t->u.ins.prev;
            if (GF_INSTR(t) && (t->u.h.kind != TK_TUPLIST || t->u.h.opcode != OPASM))
                GdfInstrSdsu(&next, b, t, a, b, c, &next);
        }
    }
    GdfSDSUInterf(f);
    SbvFreeInl(a);
    SbvFreeInl(b);
    SbvFreeInl(c);
    LineOffset = 0;
}

// 10b38a10. Backward step for single-def single-use temps. a = live set, b = the dead/seen set, c = syms read so far
// in this block. When the destination temp has exactly one use recorded (GdfFindSingleUseSym), the def is rewritten
// to a fresh temp and the use is re-pointed at it; sources record themselves as the pending single use.
void __fastcall GdfInstrSdsu(TUPLE** next, SBV* b2, TUPLE* t, SBV* a, SBV* b, SBV* c, TUPLE** nextOut)
{
    TUPLE *d = t->u.instr.dst, *q;

    if (d && LEAF_IS_SYM(d)) {
        SYM* s = LEAF_SYM(d);
        int handled = 0;
        if (s->kind == SYMK_TMP && !s->def && !(GF8(s, 7) & 4)) {
            SYM* one = GdfFindSingleUseSym(a, s->base, c);
            if (one) {
                TUPLE* useT = SYM_SDSU_DEF(one);
                TUPLE* useL = SYM_SDSU_LEAF(one);
                TY ty;
                TUPLE* r;
                GdfSetSymDead(d, b, b);
                SYM_SDSU_DEF(one) = 0;
                SYM_SDSU_LEAF(one) = 0;
                SbvClrBit(c, one->key);
                d = TupReplaceDst(t, d, TupMakeTmpReg(d->u.h.type));
                LEAF_SYM(d)->def = t;
                SYM_GLIVE(LEAF_SYM(d)) = 1;
                LEAF_SYM(d)->gflags |= 0x200;
                if (t->u.h.iflags & 0x80)
                    GF8(LEAF_SYM(d), 6) |= 0x40;
                ty = useL->u.h.type;
                r = TupReplaceSrc(useT, useL, d);
                r->u.h.type = ty;
                if (ty != LEAF_SYM(r)->ty)
                    r->u.reg.sym = SymMakeEquiv(LEAF_SYM(r), ty, ty & 0xfff, one->offset - one->base->offset);
                GF8(r, 0x15) |= LEAF_LIVEAFTER;
                handled = 1;
            }
        }
        if (!handled && FWvmManagedNative && !Wvm_flag && !LEAF_SYM(d)->def) {
            int interior = GCAddIsInteriorPointer(t);
            if (!interior && t->u.h.opcode == OPASSIGN && LEAF_IS_SYM(t->u.instr.src) &&
                GF32(LEAF_SYM(t->u.instr.src), 0x18) != 0)
                interior = GCHashEntryIsInteriorPointer(LEAF_SYM(t->u.instr.src));
            if (interior)
                GdfInteriorPtrSdsu(t, nextOut);
        }
        if (t->u.h.kind == TK_INTRINSIC && CgiIntrinProducesFlow(TINTRIN_ID(t))) {
            SbvFreeList(c);
            if (LEAF_IS_SYM(t->u.instr.dst) && LEAF_SYM(t->u.instr.dst)->def)
                SduHoistTuple(t);
        }
        for (q = t->u.instr.dst; q; q = q->u.h.next) {
            if ((u8)(q->u.h.kind - 1) < 2) {
                GF8(q, 0x15) &= ~LEAF_LIVEAFTER;
                GdfSetSymDead(q, b, b);
                SYM_SDSU_DEF(LEAF_SYM(q)) = 0;
                SYM_SDSU_LEAF(LEAF_SYM(q)) = 0;
            }
        }
    }
    for (q = t->u.instr.src; q; q = q->u.h.next) {
        switch (q->u.h.kind) {
        case TK_REG:
        case TK_SYM: {
            SYM* s = LEAF_SYM(q);
            GF8(q, 0x15) &= ~LEAF_LIVEAFTER;
            SbvSetBitInl(s->key, c);
            if (GdfIsSymLive(s, a)) {
                SYM_SDSU_DEF(s) = 0;
                SYM_SDSU_LEAF(s) = 0;
            } else {
                SYM_SDSU_DEF(s) = t;
                SYM_SDSU_LEAF(s) = q;
            }
            GdfSetSymLive(q, a, b);
            break;
        }
        case TK_INDIR:
        case TK_SYMSET:
            GdfSetAliasSymsLive(q->u.h.kind == TK_INDIR ? GF32(q, 0x1c) : GF32(q, 0x18), b, a);
            break;
        case TK_DATAADDR: case TK_CODEADDR: case TK_EA: case TK_ICONST: case TK_8: case TK_FCONST: case TK_TEXT:
            break;
        default: __assume(0);
        }
    }
}

// 10b38ce0. The one equivalence-class member of s that is in the seen set `set`, is live as a single def/use pair
// (it has a recorded def), and is not seen elsewhere in `other`; 0 when there are two candidates.
SYM* __fastcall GdfFindSingleUseSym(SBV* set, SYM* s, SBV* other)
{
    SYM* found = 0;
    SYM* cur = s;

    __pragma(comment(linker, "/EXPORT:" __FUNCDNAME__))
    for (;;) {
        if (SbvTestBitCInl(set, cur->key)) {
            if (found || !SbvTestBit(other, cur->key) || !SYM_SDSU_DEF(cur))
                return 0;
            found = cur;
        }
        cur = cur->equivNext;
        if (!cur)
            break;
    }
    return found;
}

// 10b38d60 regs: head ebx, tail stack. Available expressions over [head, tail].
__declspec(noinline) void __fastcall GdfAvailableExpressions(BLOCK* head, BLOCK* tail)
{
    BLOCK* b;
    BLOCK* end = (BLOCK*)tail->n.next;

    for (b = head; b != end; b = (BLOCK*)b->n.next)
        GdfCalcGenKillForAvail(b);
    GdfCalcAvail(head, tail);
}

// 10b38d90. Empty the three working sets.
__declspec(noinline) void __fastcall GdfZeroGenKillForAvail(void)
{
    SbvFreeList(GdfAvailGen);
    SbvFreeList(GdfAvailKill);
    SbvFreeList(GdfAvailAltered);
}

// 10b38dc0. Release the three working sets.
void __fastcall GdfTermGenKillForAvail(void)
{
    if (GdfAvailGen)
        SbvFreeHInl(GdfAvailGen);
    if (GdfAvailKill)
        SbvFreeHInl(GdfAvailKill);
    if (GdfAvailAltered)
        SbvFreeHInl(GdfAvailAltered);
    GdfAvailGen = 0;
    GdfAvailKill = 0;
    GdfAvailAltered = 0;
}

// 10b38e50 regs: b edi. Rebuild a block's gen/kill/altered sets for available expressions.
void __fastcall GdfCalcGenKillForAvail(BLOCK* b)
{
    TUPLE* t;

    {
        SBV* a = (SBV*)GF32(b, 0x4c);
        SBV* k = (SBV*)GF32(b, 0x48);
        SBV* g = (SBV*)GF32(b, 0x44);
        GdfAvailGen = g;
        GdfAvailKill = k;
        GdfAvailAltered = a;
        SbvFreeList(g);
        SbvFreeList(k);
        SbvFreeList(a);
    }
    for (t = b->first->u.h.next; t != b->end; t = t->u.h.next)
        if (GF_INSTR(t))
            GdfUpdateGenKillForAvail(t);
    GdfAvailAltered = 0;
    GdfAvailKill = 0;
    GdfAvailGen = 0;
}

// 10b38ec0. Effect of t on the available-expression sets: stores to a SYM kill the expressions that read it (its
// killVector) and the assignments to it (killAssigns), stores through pointers kill by PAS; the hash var of an
// assignment (and of a plain sym defined here) becomes available.
void __fastcall GdfUpdateGenKillForAvail(TUPLE* t)
{
    TUPLE *l, *base;
    SYM *dbase = 0, *sbase = 0;
    char dgen, dalt, sgen, salt;
    char ok = 1;

    if (GF8(t, 0x1d) == 0x12)
        return;
    GoptKillCnt++;
    if (t->u.h.opcode == OPASSIGN) {
        if (t->u.instr.dst->u.h.kind == TK_INDIR) {
            base = t->u.instr.dst->u.mem.base;
            if (!LEAF_IS_SYM(base) || !LEAF_SYM(base)->def) {
                dbase = LEAF_SYM(base);
                dgen = SbvTestBit(GdfAvailGen, dbase->key);
                dalt = SbvTestBit(GdfAvailAltered, dbase->key);
                SbvSetBitGInl(dbase->key, GdfAvailGen);
            }
        }
        if (t->u.instr.src->u.h.kind == TK_INDIR) {
            base = t->u.instr.src->u.mem.base;
            if (!LEAF_IS_SYM(base) || !LEAF_SYM(base)->def) {
                sbase = LEAF_SYM(base);
                sgen = SbvTestBit(GdfAvailGen, sbase->key);
                salt = SbvTestBit(GdfAvailAltered, sbase->key);
                SbvSetBitGInl(sbase->key, GdfAvailGen);
            }
        }
    }
    for (l = t->u.instr.dst; l; l = l->u.h.next) {
        switch (l->u.h.kind) {
        case TK_REG:
        case TK_SYM:
            if (GF8(t, 0x1d) != 1) {
                SYM* s = LEAF_SYM(l);
                if (!s->hsh || (s->gflags & 1) || GF8(t, 0x1d) == 0xe)
                    GdfKillExpr(s, 0);
                else
                    GdfKillAssigns(s, 0);
                if (s->kind == 7 || s->kind == 8 || (GF8(s, 5) & 2))
                    GdfKillAliasesSym(s);
            }
            break;
        case TK_INDIR: {
            SBV* v = HshAliasIndirKillVector[l->u.mem.pas];
            HshCleanupTypedKillVectors(l->u.mem.pas, v);
            SbvOr(v, GdfAvailAltered);
            SbvOr(v, GdfAvailKill);
            SbvMinus(v, GdfAvailGen);
            SbvSetBitGInl(l->u.mem.hshVar->key, GdfAvailGen);
            SbvClrBit(GdfAvailKill, l->u.mem.hshVar->key);
            break;
        }
        case TK_SYMSET: {
            SBV* v = HshAliasIndirKillVector[GF32(l, 0x18)];
            HshCleanupTypedKillVectors(GF32(l, 0x18), v);
            SbvOr(v, GdfAvailAltered);
            SbvOr(v, GdfAvailKill);
            SbvMinus(v, GdfAvailGen);
            break;
        }
        case TK_REGSET:
            ICE(0x13ef);
            break;
        default: __assume(0);
        }
    }
    l = t->u.instr.dst;
    if (l) {
        if (!LEAF_IS_SYM(l) || !LEAF_SYM(l)->hsh) {
            if (dbase) {
                ok = SbvTestBit(GdfAvailGen, dbase->key);
                if (!dgen && ok)
                    SbvClrBit(GdfAvailGen, dbase->key);
                if (!dalt && SbvTestBit(GdfAvailAltered, dbase->key))
                    SbvClrBit(GdfAvailAltered, dbase->key);
            }
        } else if (!(LEAF_SYM(l)->gflags & 1))
            GdfGenExprSym((SYM*)LEAF_SYM(l)->hsh);
    }
    if (t->u.instr.src && sbase) {
        char r = SbvTestBit(GdfAvailGen, sbase->key);
        if (!r)
            ok = 0;
        if (!sgen && r)
            SbvClrBit(GdfAvailGen, sbase->key);
        if (!salt && SbvTestBit(GdfAvailAltered, sbase->key))
            SbvClrBit(GdfAvailAltered, sbase->key);
    }
    if (t->u.h.opcode == OPASSIGN && ok && GF32(t, 0x24)) {
        SYM* h = (SYM*)GF32(t, 0x24);
        SbvSetBitGInl(h->key, GdfAvailGen);
        SbvClrBit(GdfAvailKill, h->key);
    }
    if (t->u.h.kind == TK_EHINSTR || t->u.h.opcode == 0x2c1) {
        switch (t->u.h.opcode) {
        case 0x2c1: case 0x2d1: case 0x2d2: case 0x2d3: case 0x2d5: case 0x2d7: case 0x2d8:
        case 0x2e0: case 0x2e8: case 0x2e9: case 0x2eb:
            SbvOr(HshTmps, GdfAvailAltered);
            SbvOr(HshTmps, GdfAvailKill);
            SbvMinus(HshTmps, GdfAvailGen);
        }
    }
}

// 10b39330. hsh (an expression's hash var) is now available: gen it, un-kill it.
void __fastcall GdfGenExprSym(SYM* hsh)
{
    unsigned key = hsh->key;
    SBVNODE* node = SbvGetOrAddNode(GdfAvailGen, key);
    node->bits |= BIT_masks[key & 63];
    SbvClrBit(GdfAvailKill, key);
}

// 10b39370. A write to s (and, through the class, to every overlapping member) kills the expressions in its kill vector.
void __fastcall GdfKillExpr(SYM* s, SYM* base)
{
    SYM *m, *root;

    if (s->killStamp == GoptKillCnt)
        return;
    if (s->killVector) {
        SbvOr(s->killVector, GdfAvailAltered);
        SbvOr(s->killVector, GdfAvailKill);
        SbvMinus(s->killVector, GdfAvailGen);
        s->killStamp = GoptKillCnt;
    }
    root = s->base;
    if (root != base) {
        m = root;
        do {
            if (m != s && SYM_BASE_OVL(m, s))
                GdfKillExpr(m, root);
            m = m->equivNext;
        } while (m);
    }
}

// 10b39400. Same for the assignments (killAssigns) a write to s kills.
void __fastcall GdfKillAssigns(SYM* s, SYM* base)
{
    SYM *m, *root;
    SBV* ka = s->killAssigns;

    if (ka) {
        SbvOr(ka, GdfAvailAltered);
        SbvOr(ka, GdfAvailKill);
        SbvMinus(ka, GdfAvailGen);
    }
    root = s->base;
    if (root != base) {
        m = root;
        do {
            if (m != s && SYM_BASE_OVL(m, s))
                GdfKillAssigns(m, root);
            m = m->equivNext;
        } while (m);
    }
}

// 10b39480. A write to a global/static (or address-taken) s kills the expressions through the PAS it belongs to.
void __fastcall GdfKillAliasesSym(SYM* s)
{
    unsigned pas = *(int*)((u8*)s->base->ssr + 0x5f);
    SBV* v = HshAliasSymKillVector[pas];

    HshCleanupTypedKillVectors(pas, v);
    SbvOr(v, GdfAvailAltered);
    SbvOr(v, GdfAvailKill);
    SbvMinus(v, GdfAvailGen);
}

// 10b394c0 regs: first, last on the stack. Solve available expressions forwards over [first, last]: blocks that
// are the target of a back arc inside a reducible loop start from "everything" on the source side first.
void __fastcall GdfCalcAvail(BLOCK* first, BLOCK* last)
{
    __declspec(noinline) void __fastcall GdfUpdateAvail(BLOCK* b, char* changed);
    BLOCK *b, *end = (BLOCK*)last->n.next;
    GREDGE* e;
    char changed;

    for (b = first; b != end; b = (BLOCK*)b->n.next) {
        if (b->loop && !(b->loop->flags & 1)) {
            for (e = b->n.succs; e; e = e->next_succ) {
                if (b->number >= ((BLOCK*)e->dst)->number) {
                    SbvSetAll(GB(b)->availOut, BESymTab->nextKey);
                    break;
                }
            }
        }
    }
    do {
        changed = 0;
        for (b = first; b != end; b = (BLOCK*)b->n.next)
            GdfUpdateAvail(b, &changed);
    } while (changed);
}

// 10b39560. in = intersection of the predecessors' out sets (the first one copied), out = gen | (in - kill).
void __fastcall GdfUpdateAvail(BLOCK* b, char* changed)
{
    GDFBLK* g = GB(b);
    GREDGE* e = b->n.preds;

    if (e && !(b->n.flags & GNF_SHARE_IN)) {
        SbvCopy(GB(e->src)->availOut, g->availIn);
        for (e = e->next_pred; e; e = e->next_pred)
            SbvAnd(GB(e->src)->availOut, g->availIn);
    }
    SbvCalcDataFlow(g->availOut, g->availGen, g->availIn, g->availKill, changed);
}

// 10b395d0. Like GdfUpdateAvail, but in only shrinks: it is ANDed with every predecessor's out set.
void __fastcall GdfUpdateAvailConservative(BLOCK* b, char* changed)
{
    GDFBLK* g = GB(b);
    GREDGE* e = b->n.preds;

    __pragma(comment(linker, "/EXPORT:" __FUNCDNAME__))
    if (e && !(b->n.flags & GNF_SHARE_IN)) {
        SBV* src = GB(e->src)->availOut;
        _ReadWriteBarrier();
        SbvAnd(src, g->availIn);
        for (e = e->next_pred; e; e = e->next_pred) {
            src = GB(e->src)->availOut;
            _ReadWriteBarrier();
            SbvAnd(src, g->availIn);
        }
    }
    SbvCalcDataFlow(g->availOut, g->availGen, g->availIn, g->availKill, changed);
}

// 10b39640 regs: to ebx, from stack. Recompute gen/kill over [from, to] and run one conservative avail pass.
void __fastcall GdfUpdateRangeAvail(BLOCK* from, BLOCK* to)
{
    __declspec(noinline) void __fastcall GdfUpdateAvailConservative(BLOCK* b, char* changed);
    BLOCK *b, *end = (BLOCK*)to->n.next;
    char changed;

    for (b = from; b != end; b = (BLOCK*)b->n.next)
        GdfCalcGenKillForAvail(b);
    do {
        changed = 0;
        for (b = from; b != end; b = (BLOCK*)b->n.next)
            GdfUpdateAvailConservative(b, &changed);
    } while (changed);
}

// 10b39690. Does any loop in the sibling list l (or below) have real code in its landing pad, or a body that
// code motion could use?
int __fastcall GdfQueryCodeMotionInNestedLoops(LOOP* l)
{
    TUPLE* t;
    unsigned char r;

    for (; l; l = l->next) {
        t = l->pad->first;
        t = t->u.h.next;
        for (; t; t = t->u.h.next) {
            if (GF_INSTR(t))
                return 1;
            if (t->u.h.kind == TK_BLOCK)
                break;
        }
        if (l->bottom && TupFindNextInstrBB(l->bottom->first))
            return 1;
        r = GdfQueryCodeMotionInNestedLoops(l->child);
        if (r)
            return 1;
    }
    return 0;
}

// 10b396f0 regs: loop stack. The expressions available throughout a loop (iterated to a fixed point, innermost
// entries seeded from the nested loops' results).
void __fastcall GdfCalcLoopAvail(LOOP* loop)
{
    BLOCK *head = loop->head, *tail = loop->tail, *b, *end;
    BLOCK* prePad = loop->prePad;
    GREDGE* e;
    char changed;
    int firstPass = 1;

    if ((char)GdfQueryCodeMotionInNestedLoops(loop->child)) {
        for (b = prePad; b != (BLOCK*)tail->n.next; b = (BLOCK*)b->n.next)
            GdfCalcGenKillForAvail(b);
        GdfCalcAvail(prePad, tail);
    }
    for (e = head->n.preds; e; e = e->next_pred)
        if (((BLOCK*)e->src)->loop == loop)
            SbvCopy(GB(e->src)->availOut, GB(e->src)->loopAvailOut);
    do {
        end = (BLOCK*)tail->n.next;
        changed = 0;
        for (b = head; b != end; b = (BLOCK*)b->n.next) {
            if (firstPass && b != head && b->loop->head == b) {
                for (e = b->n.preds; e; e = e->next_pred)
                    if (((BLOCK*)e->src)->loop == b->loop)
                        SbvOr(GB(b)->availIn, GB(e->src)->loopAvailOut);
            }
            GdfUpdateLoopAvail(b, b == head, &changed);
            end = (BLOCK*)tail->n.next;
        }
        firstPass = 0;
    } while (changed);
}

// 10b397f0 regs: b esi. loopAvailIn = intersection over the loop-internal preds (at the head: only back arcs of this loop),
// loopAvailOut = loopAvailIn - availKill.
void __fastcall GdfUpdateLoopAvail(BLOCK* b, char isHead, char* changed)
{
    GDFBLK* g = GB(b);
    GREDGE* e = b->n.preds;

    if (!isHead) {
        if (e && !(b->n.flags & GNF_SHARE_IN)) {
            SbvCopy(GB(e->src)->loopAvailOut, g->loopAvailIn);
            for (e = e->next_pred; e; e = e->next_pred)
                SbvAnd(GB(e->src)->loopAvailOut, g->loopAvailIn);
        }
    } else if (e && !(b->n.flags & GNF_SHARE_IN)) {
        while (((BLOCK*)e->src)->loop != b->loop)
            e = e->next_pred;
        SbvCopy(GB(e->src)->loopAvailOut, g->loopAvailIn);
        for (e = e->next_pred; e; e = e->next_pred)
            if (((BLOCK*)e->src)->loop == b->loop)
                SbvAnd(GB(e->src)->loopAvailOut, g->loopAvailIn);
    }
    SbvCalcDataFlow(g->loopAvailOut, GdfZero, g->loopAvailIn, g->availKill, changed);
}

// 10b398e0. The managed-pointer temp defined by t must stay next to each use (GC interior pointers): give every
// use before the end of the block its own copy of the def tree.
void __fastcall GdfInteriorPtrSdsu(TUPLE* t, TUPLE** nextOut)
{
    TUPLE* x = t->u.h.next;
    int count = 0;
    SYM* sym = LEAF_SYM(t->u.instr.dst);

    if (x->u.h.kind == TK_BLOCK) {
        *nextOut = t->u.ins.prev;
        return;
    }
    for (;;) {
        if (GF_INSTR(x)) {
            TUPLE *d = x->u.instr.dst, *q, *nq;
            if (d && LEAF_IS_SYM(d) && LEAF_SYM(d) == sym) {
                *nextOut = t->u.ins.prev;
                return;
            }
            for (q = x->u.instr.src; q; q = nq) {
                nq = q->u.h.next;
                if (LEAF_IS_SYM(q) && LEAF_SYM(q) == sym) {
                    TUPLE* nl;
                    if (count == 0)
                        nl = GdfSplitDefToTmp(t, q->u.h.type);
                    else {
                        TUPLE *root, *last;
                        nl = SduReplicateDeftree(t->u.instr.dst, 0, &root, &last);
                        GdfSpliceTreeBefore(t, root);
                    }
                    TupReplaceSrc(x, q, nl);
                    count++;
                }
            }
        }
        x = x->u.h.next;
        if (x->u.h.kind == TK_BLOCK) {
            *nextOut = t->u.ins.prev;
            return;
        }
    }
}

// 10b39a70 regs: f eax. A single-def single-use temp (gflags 0x200) whose use cannot take the def moved next to it
// becomes a multi-use temp again.
void __fastcall GdfSDSUInterf(FUNC* f)
{
    TUPLE *t, *d;

    for (t = ((BLOCK*)f->fg->g.first)->first; t; t = t->u.h.next) {
        if (GF_INSTR(t) && (t->u.h.kind != TK_TUPLIST || t->u.h.opcode != OPASM) && (d = t->u.instr.dst) != 0 &&
            LEAF_IS_SYM(d) && LEAF_SYM(d)->def && (LEAF_SYM(d)->gflags & 0x200) && GdfSDSUInterfInstr(t))
            TupChangeSDSUtoSDMU(t);
    }
}

// 10b39ae0. Is there something between the temp's def t and its use that could change what the def reads?
__declspec(noinline) int __fastcall GdfSDSUInterfHelper(TUPLE* t, TUPLE** pt, TUPLE* use);
int __fastcall GdfSDSUInterfInstr(TUPLE* t)
{
    TUPLE *leaf, *use;

    use = TupFindUseSym(t, LEAF_SYM(t->u.instr.dst), &leaf);
    if (!(GF8(leaf, 0x14) & 0x20)) {
        switch (use->u.h.kind) {
        case 0xe: case 0xf: case 0x10: case 0x12: case 0x13: case 0x14: case 0x15:
            return 0;
        default:
            if (use->u.h.opcode == OPASSIGN) {
                u16 c = use->u.h.type >> 12;
                if (c == 6 || c == 7)
                    return 0;
            }
        }
    }
    if ((t->u.h.kind != TK_INTRINSIC || (TINTRIN_ID(t) != 0x6ec && TINTRIN_ID(t) != 0x6ed)) && t->u.h.next != use) {
        TUPLE* tt = t;
        return GdfSDSUInterfHelper(tt, &tt, use);
    }
    return 0;
}

// 10b39b80. Does any source of t read something that is redefined before the use?
int __fastcall GdfSDSUInterfHelper(TUPLE* t, TUPLE** pt, TUPLE* use)
{
    TUPLE* l;
    __int64 tally = 0;

    for (l = t->u.instr.src; l; l = l->u.h.next) {
        tally++;
        if (GdfSDSUInterfLeafHelper(l, pt, use))
            return 1;
    }
    return 0;
}

// 10b39bc0. One operand: constants never interfere; a non-single-def sym or memory is checked for a def in range;
// a single-def temp is expanded into the operands of its def.
int __fastcall GdfSDSUInterfLeafHelper(TUPLE* l, TUPLE** pt, TUPLE* use)
{
    TUPLE *def, *q;

    if (TKBIT(l) & 0x380)
        return 0;
    if (!(TKBIT(l) & 6) || !(def = (TUPLE*)LEAF_SYM(l)->def))
        return ItfDefInRange(*pt, use->u.ins.prev, l) != 0;
    for (q = def->u.instr.src; q; q = q->u.h.next)
        if (GdfSDSUInterfLeafHelper(q, pt, use))
            return 1;
    return 0;
}
