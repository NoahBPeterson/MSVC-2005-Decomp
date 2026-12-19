// c2.dll wpabu.obj (F:\SP\vctools\compiler\utc\src\P2\wpabu.c): whole-program analysis, bottom-up pass (LTCG only).
// Walks the call graph callees-first, summarising per function which globals it reads/writes (CGNODE mod/ref
// sets), which parameters are restrict-like, and which parameters have known value ranges. Status: wpabu.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4244 4267)
#define ICE_FILE C2_SRCDIR L"wpabu.c"
#define WPA_RANGE_ENTRIES(info) ((WPARANGEENTRY*)(info))   // WPARANGEPARAMINFO[] viewed as {used, ranges} by parameter position

// ---- il.h: CGNODE, WPA view of its fields (the il.h struct names only the driver's fields) [C unless noted]
#pragma pack(push, 1)

#pragma pack(pop)
IL_CHK(WPACG, sizeof(WPACG) == 0xb7);

// ---- il.h: SYM fields WPA uses (SK_TMP: single def/use bookkeeping; WpaBUEnterFunc clears them)

IL_CHK(WPASYM, sizeof(WPASYM) == 0x60);
#define WS(s) ((WPASYM*)(s))
#define SSR_FUNC_FLAGS_DYNINIT 0x400000u     // SSR.flags: dynamic initializer (il.h)
#define SSRATTR_WPA_NOTRACK 0x800000u        // SSR.attr: not a restrict/unaliased candidate (il.h, WPA bit)
#define SSRATTR_WPA_REF     0x1000000u       // SSR.attr: referenced / volatile-referenced (il.h, WPA bit)

// ---- ssr: this file's SYMLIST use (15.00 tagSYMLIST holds a tagSYMBOL = SSR)
#define SL_SSR(n) ((SSR*)(n)->sym)

// ---- wpabu.obj prototypes not yet in c2.h (only WpaBottomUpLocalProcessFunc and WpaBUEnterTupList are)

// (WpaSymCanBeRestrict, WpaTupIsRestrictCall, WpaTupIsNoAliasCall, TupFindUseSym ... are in c2.h / tuple.h)

/* ---- file-scope helpers ---- */
#define TKIND(t)     ((t)->u.h.kind)
#define TOPC(t)      ((t)->u.h.opcode)
#define NEXT(t)      ((t)->u.h.next)
#define ISINSTR(t)   ((t)->u.h.iflags & 1)
#define SRC(t)       ((t)->u.instr.src)
#define DST(t)       ((t)->u.instr.dst)
#define LSYM(l)      ((SYM*)(l)->u.sym.u.sym)
#define ISSYMREF(l)  ((1 << TKIND(l)) & TK_SYMREF_MASK)
#define ISCONSTLEAF(l) ((1 << TKIND(l)) & 0x380)             // kinds 7, 8, 9
#define BASESSR(s)   (WS(s)->base->ssr)                      // the front-end symbol of a SYM's equivalence root
#define FIRST_TUPLE(f) (((BLOCK*)(f)->fg->g.first)->first)
#define RETSYM(f)    (*(SYM**)((char*)(f)->retSym + 0x10))   // FUNC.retSym is not a SYM here [I]
#define PUSHSTATE_BODY(t) \
    (((BLOCK*)(*(FUNC**)((char*)*(void**)((char*)(t)->u.eh.aux + 4) + 0x34))->fg->g.first)->first)   // handler body [I]

// a global data SSR that WPA tracks: class 1, segclass != 2, not made by c2, and in the module's symbol scope
static int WpaTrackedGlobal(SSR* s)
{
    if (s->cls != 1 || (s->attr & 0x1e0) == 0x40 || (s->flags & 0x2000))
        return 0;
    if (Ltcg == 0)
        return symtablook(Symtab0, s->key) != 0;
    return s->key >= LtcgFirstKey;
}

// the call-graph node of a defined function that LTCG has a body for
static WPACG* WpaDefinedCG(SSR_FUNC* s)
{
    if (Ltcg && s && s->cls == 4 && (s->attr & 0x4000) && ((s->attr >> 5 & 0xf) == 5 || (s->attr >> 5 & 0xf) == 3) && s->cg)
        return (WPACG*)s->cg;
    return 0;
}

// follow OPASSIGN / OPCONVERT / OPARG chains from a leaf back to its source leaf (WpaBUProcessRanges)
static TUPLE* WpaSkipCopies(TUPLE* t, TUPLE* leaf)
{
    for (;;) {
        TUPLE* def = 0;
        TUPLE* tmp;
        if (ISSYMREF(leaf) && (def = LSYM(leaf)->def))
            ;
        else if (ISSYMREF(leaf) && LSYM(leaf)->kind == SK_TMP && !LSYM(leaf)->def)
            def = TupFindDefSym(t, LSYM(leaf), &tmp);
        if (!def)
            break;
        if (!(TOPC(def) == OPASSIGN || TOPC(def) == 0x291 || TOPC(def) == 0x28a || TOPC(def) == 0x294))
            break;
        if (TOPC(def) == 0x291 && !WpaRangeCanSkipConvert(def))
            break;
        t = def;
        leaf = SRC(def);
    }
    return leaf;
}

/* ====================================================================================================== */

// 0x10bfb030
void __fastcall WpaBottomUp(SYMLIST** unused)
{
    SSR_FUNC* next;
    int sawFlagged = 0;

    WpaBottomUpEnter();
    Entry = Eentry_list;
    if (Eentry_list) {
        do {
            next = Entry->entryNext;
            if (((u8*)Entry)[0x39] & 1)
                sawFlagged = 1;
            else
                WpaBottomUpCore(0, 0);
            Entry = next;
        } while (next);
        if (sawFlagged) {
            Entry = Eentry_list;
            if (Eentry_list) {
                do {
                    next = Entry->entryNext;
                    if (((u8*)Entry)[0x39] & 1)
                        WpaBottomUpCore(0, 0);
                    Entry = next;
                } while (next);
            }
        }
    }
    WpaBottomUpExit(unused);
}

// 0x10bfb0b0
void __fastcall WpaBottomUpCore(SSR* a, SSR* b)
{
    MODULE* mod;
    int pogoEntry;
    FUNC* f;
    u32* m;

    pogoEntry = PogoMasterFlag != 0 && ((~(*(u32*)((char*)Entry + 0xb0) >> 11)) & 1);   // SSR_FUNC+0xb0 bit 11
    if ((Entry->flags50 & 0x20) || pogoEntry) {
        Module = mod = Entry->module;
        if (!(mod->flags444 & 4)) {
            Modulename = mod->name;
            startproc();
            if (PogoMasterFlag)
                PogoFunctionInit(Entry);
            f = dop2_GetInitialTuples();
            if (PogoMasterFlag)
                PogoCgPrePass(pogoEntry);
            if (f)
                WpaBottomUpProcessFunc(f);
            if (PogoMasterFlag == 2 && pogoEntry)
                PogoDbCloseFunction();
            m = (u32*)Module;           // MODULE +0x18 / +0x1c (il.h f18/f1c)
            m[6] = 0;
            m[7] = 0;
            endproc();
            resetMD();
            Module = mod;
        }
    }
}

// 0x10bfb180
void __fastcall WpaBottomUpEnter(void)
{
    NoCodeGenPass = 1;
    WpaBUPass = 1;
    if (PogoMasterFlag == 2)
        PogoPrepInit();
    if (PogoMasterFlag != 1)
        CgDoubleAlignInit();
    WpaModConservativeSummarySideEffect = (WPASUM*)getmem(4, 8);
    WpaModConservativeSummarySideEffect->bv = SbvCreateInl(4);
    WpaRefConservativeSummarySideEffect = (WPASUM*)getmem(4, 8);
    WpaRefConservativeSummarySideEffect->bv = SbvCreateInl(4);
    WpaInitializedTrackableGlobals = SbvCreateInl(4);
    WpaDynInitializerSideEffect = SbvCreateInl(4);
    WpaEntryPointsBeingAddrTaken = 0;
}

// 0x10bfb2c0
void __fastcall WpaBottomUpExit(SYMLIST** unused)
{
    SYMLIST* l;
    SSR_FUNC* e;
    WPACG* cg;
    SBV* v;
    SYMLIST* eps;

    if (PogoMasterFlag)
        PogoBottomUpExit(unused);
    eps = WpaEntryPointsBeingAddrTaken;
    // entry points whose address is taken: their summaries join the conservative ones
    for (l = eps; l; l = l->next) {
        SBV* modSet = 0;
        SBV* refSet = 0;
        cg = WpaDefinedCG((SSR_FUNC*)SL_SSR(l));
        if (cg) {
            modSet = cg->modSet;
            refSet = cg->refSet;
        }
        v = WpaModConservativeSummarySideEffect->bv;
        if (v) {
            if (!modSet) {
                SbvFreeHInl(v);
                WpaModConservativeSummarySideEffect->bv = 0;
            } else
                SbvOr(modSet, v);
        }
        v = WpaRefConservativeSummarySideEffect->bv;
        if (v) {
            if (!refSet) {
                SbvFreeHInl(v);
                WpaRefConservativeSummarySideEffect->bv = 0;
            } else
                SbvOr(refSet, v);
        }
    }
    for (e = Eentry_list; e; e = e->entryNext) {
        if ((e->flags50 & 0x20) && !(e->module->flags444 & 4)) {
            cg = WpaDefinedCG(e);
            if (!cg || (cg->wf70 & 4)) {
                if (!WpaModConservativeSummarySideEffect->bv)
                    ((WPACG*)e->cg)->modSet = 0;
                if (!WpaRefConservativeSummarySideEffect->bv)
                    ((WPACG*)e->cg)->refSet = 0;
            }
            cg = WpaDefinedCG(e);
            if ((!cg || (e->flags & 0x2400) || !cg->modSet || !cg->refSet) && e->cg)
                ((WPACG*)e->cg)->sideEff = getmem(4, 0x18);
        }
    }
    // globals whose address a function takes (list built by CollectTupUnaliasedGlobals): not trackable if some
    // summary may touch them
    for (l = eps; l; l = l->next) {
        SSR* s = SL_SSR(l);
        if (!(s->attr & SSRATTR_WPA_NOTRACK)) {
            unsigned key = s->key;
            SBV* mv = WpaModConservativeSummarySideEffect->bv;
            SBV* rv = WpaRefConservativeSummarySideEffect->bv;
            if (mv && !SbvTestBitInl(mv, key) && rv && !SbvTestBitInl(rv, key))
                continue;
            s->attr |= SSRATTR_WPA_NOTRACK;
        }
    }
    WpaBUPass = 0;
    freememInl(0x12);
    NoCodeGenPass = 0;
}

// 0x10bfb610
void __fastcall WpaBottomUpProcessFunc(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    WPACG* cg = (WPACG*)e->cg;
    SBV* modSet;
    SBV* refSet;
    TUPLIST* rets = 0;
    TUPLE* t;
    int unknown = 0;
    int nparams;
    WPARANGEPARAMINFO* ranges;

    WpaBUEnterFunc(f, 0);
    cg->flags ^= ((f->flags << 10) ^ cg->flags) & 0x800;
    if (!(cg->wf70 & 0x10) && (!Globopt_flag || FWvmSafe))
        WpaBUSetUnoptimizedCaller(cg);
    if (!(cg->wf70 & 0x80) && (f->flags & 4))
        WpaBUSetCallerInitsCookie(cg);
    if (!(f->flags & 0x200))
        WpaBUPropagateAlloca(cg);
    else
        cg->wf71 |= 1;
    WpaBUMarkPagedCaller(cg, 0);
    WpaBUMarkCallerPrecision(cg, 0);
    modSet = SbvCreateInl(0x11);
    refSet = SbvCreateInl(0x11);
    for (t = FIRST_TUPLE(f); t; t = NEXT(t)) {
        if (!ISINSTR(t))
            continue;
        WpaBUCollectTupUnaliasedGlobals(e, t, modSet, refSet, &unknown);
        if (TKIND(t) == TK_RETURN && t->u.instr.src) {
            TUPLIST* n = (TUPLIST*)getmem(0x12, 8);
            n->t = t;
            n->next = rets;
            rets = n;
        }
    }
    cg->refSet = refSet;
    cg->modSet = modSet;
    cg->wf70 ^= (unknown << 2 ^ cg->wf70) & 4;
    nparams = (short)((SSR_FUNC*)e)->f56;
    if (MscHasStructParam((void*)e->f14, e->flags & 0x1c, p2type(e->attr & 0x1f, *(int*)((char*)e + 0x3c))))
        nparams++;
    ranges = (WPARANGEPARAMINFO*)getmem(0x12, nparams * 8 + 8);
    for (t = FIRST_TUPLE(f); t; t = NEXT(t)) {
        if (ISINSTR(t)) {
            TUPLE* d = DST(t);
            if (d && ISSYMREF(d)) {
                WPASYM* b = WS(LSYM(d))->base;
                if (b->ssr && b->kind == SK_PARAM)
                    b->wflags |= 8;         // a parameter that is assigned to is not restrict
            }
            WpaBUProcessDefinitions(t, 0, 0);
            WpaBUProcessUses(f, t, 0, 0);
            WpaBUProcessRanges(f, t, ranges);
        }
    }
    cg->ranges = WpaBUCompressRangeInfo(f, ranges);
    if ((!is_entrypoint_helper(e, 0) && (e->flags & 0x2000)) || (cg->wf70 & 3) || (f->flags & 0x100)) {
        if (WpaModConservativeSummarySideEffect->bv)
            SbvOr(modSet, WpaModConservativeSummarySideEffect->bv);
        if (WpaRefConservativeSummarySideEffect->bv)
            SbvOr(refSet, WpaRefConservativeSummarySideEffect->bv);
    }
    WpaBUTryMakeFuncRestrict(e, rets);
    WpaBUCollectAlmostRestrictParams(f);
    if (Globopt_flag && !FWvmSafe)
        FgFreeExistingGraph(f);
}

// 0x10bfb8c0
void __fastcall WpaBUSetUnoptimizedCaller(WPACG* cg)
{
    CGEDGE* ed;

    cg->wf70 |= 0x10;
    for (ed = cg->edges; ed; ed = ed->next) {
        WPACG* n = ed->node;
        SSR_FUNC* entry;
        if (n && !(n->wf70 & 0x10) && ((entry = n->entry)->attr & 0x4000)) {
            if (n->flags & 0x400) {
                n->flags &= ~0x400u;
                if (PogoMasterFlag == 2)
                    PogoInlineUndoPartialInlinee(entry);
            }
            if (entry->flags50 & 0x2080)
                WpaBUSetUnoptimizedCaller(n);
        }
    }
}

// 0x10bfb930
void __fastcall WpaBUPropagateAlloca(WPACG* cg)
{
    CGEDGE* ed;

    for (ed = cg->edges; ed; ed = ed->next) {
        WPACG* n = ed->node;
        if (n && (n->wf71 & 1) && (n->entry->attr & 0x4000) && (n->entry->flags50 & 0x2000)) {
            cg->wf71 |= 1;
            return;
        }
    }
}

// 0x10bfb970
void __fastcall WpaBUSetCallerInitsCookie(WPACG* cg)
{
    CGEDGE* ed;

    cg->wf70 |= 0x80;
    for (ed = cg->edges; ed; ed = ed->next) {
        WPACG* n = ed->node;
        if (n && !(n->wf70 & 0x80) && (n->entry->attr & 0x4000)) {
            u32 fl = n->flags;
            if (!(fl & 0x800))
                WpaBUSetCallerInitsCookie(n);
            else if (fl & 0x400) {
                int pogo2 = PogoMasterFlag == 2;
                n->flags = fl & ~0x400u;
                if (pogo2)
                    PogoInlineUndoPartialInlinee(n->entry);
            }
        }
    }
}

// 0x10bfb9e0
void __fastcall WpaBUMarkPagedCaller(WPACG* cg, SSR* seg)
{
    SSR* cur = cg->pagedSeg;
    SSR* merged;
    CGEDGE* ed;

    if (cur == (SSR*)-1)
        return;
    merged = seg;
    if (seg != (SSR*)-1) {
        SSR* mine = cg->entry->seg;
        if ((cg->entry->flags & 0x20) && *(u8*)((char*)mine + 0x4c) == 7 && *(u8*)((char*)mine + 0x5b) == 5)
            mine = *(SSR**)((char*)mine + 0x57); // segment alias target: see wpabu.md
        if (cur == 0 && strncmp(mine->name, "PAGE", 4) != 0)
            cur = 0;
        else if (cur == 0)
            cur = mine;
        if (seg == cur)
            return;
        merged = cur;
        if (seg != 0 && cur != 0) {
            merged = strcmp(seg->name, cur->name) ? (SSR*)-1 : cur;
        }
    }
    if (cg->pagedSeg != merged) {
        cg->pagedSeg = merged;
        for (ed = cg->edges; ed; ed = ed->next)
            if (ed->node->entry->flags50 & 0x2080)
                WpaBUMarkPagedCaller((WPACG*)ed->node->entry->cg, merged);
    }
}

// 0x10bfbac0
void __fastcall WpaBUMarkCallerPrecision(WPACG* cg, int prec)
{
    CGEDGE* ed;

    if (cg->pragstat & 0x40000)
        prec |= 2;
    else
        prec |= 1;
    if (prec != (cg->wf70 >> 5 & 3)) {
        cg->wf70 = ((prec << 5 ^ cg->wf70) & 0x60) ^ cg->wf70;
        for (ed = cg->edges; ed; ed = ed->next)
            if (ed->node->entry->flags50 & 0x2000)
                WpaBUMarkCallerPrecision(cg, prec);
    }
}

// 0x10bfbb30
void __fastcall WpaBottomUpLocalProcessFunc(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    TUPLE* t;
    TUPLE* entry;
    TUPLE* formal;
    TUPLIST* rets = 0;

    WpaNoRestrictSyms = 0;
    WpaBUEnterFunc(f, 2);
    for (entry = FIRST_TUPLE(f); entry && TKIND(entry) != TK_ENTRY; entry = NEXT(entry))
        ;
    for (formal = (TUPLE*)entry->u.entry.i.x24.formals; formal; formal = NEXT(formal)) {
        SYM* ps = LSYM(formal);
        TUPLE* ent2;
        for (ent2 = FIRST_TUPLE(f); ent2 && TKIND(ent2) != TK_ENTRY; ent2 = NEXT(ent2))
            ;
        if (Wvm_flag && e && e->cls == 4 && (e->attr2 & 1)) {
            TUPLE* en = ent2 ? ent2 : FIRST_TUPLE(f);
            if (((SYM*)((TUPLE*)en->u.entry.i.x24.formals)->u.sym.u.sym)->base->ssr == ps->base->ssr)
                continue;
        }
        if (!WpaSymIsHiddenParam(f, ent2, ps)) {
            SSR* s = ps->base->ssr;
            int found = 0;
            SYMLIST* l;
            for (l = (SYMLIST*)((int*)f)[0xf]; l; l = l->next)    // FUNC+0x3c list of "by design" parameters
                if ((SSR*)l->sym == s) {
                    found = (((u8*)l)[0x11] & 1) != 0;
                    break;
                }
            if (!found && s->cls == 1)
                s->attr |= SSRATTR_WPA_NOTRACK;
        }
    }
    for (t = FIRST_TUPLE(f); t; t = NEXT(t)) {
        if (ISINSTR(t)) {
            WpaBUProcessDefinitions(t, 2, 0);
            WpaBUProcessUses(f, t, 2, 0);
            if (!Ltcg && TKIND(t) == TK_RETURN && t->u.instr.src) {
                TUPLIST* n = (TUPLIST*)getmem(0x12, 8);
                n->t = t;
                n->next = rets;
                rets = n;
            }
        }
    }
    if (!Ltcg)
        WpaBUTryMakeFuncRestrict(e, rets);
}

// 0x10bfbcc0
void __fastcall WpaRestoreRestrictness(void)
{
    if (Ltcg) {
        for (; WpaNoRestrictSyms; WpaNoRestrictSyms = WpaNoRestrictSyms->next)
            SL_SSR(WpaNoRestrictSyms)->attr &= ~SSRATTR_WPA_NOTRACK;
    }
    WpaNoRestrictSyms = 0;
}

// 0x10bfbcf0
void __fastcall WpaBUEnterFunc(FUNC* f, int mode)
{
    SYMPOOL* pool;
    u32 key;

    if (mode != 2)
        WpaInitialOptsAndSetup(f, 1, 1);
    for (pool = BESymTab->poolHead; pool; pool = pool->next) {
        SYM* s;
        for (s = pool->slot; s < pool->bump; s++) {
            WPASYM* w = WS(s);
            SSR* ssr;
            if (s->kind == SK_FREE)
                continue;
            w->wflags &= ~3u;
            w->wdef = 0;
            w->wuse = 0;
            w->f3c = 0;
            if (!w->base->ssr)
                continue;
            ssr = w->base->ssr;
            if (!WpaSymCanBeRestrict(s) && ssr->cls == 1)
                ssr->attr |= SSRATTR_WPA_NOTRACK;
            if (w->base->ssr && w->base->ssr->cls == 1 && (w->base->ssr->attr & 0x1e0) != 0x40 &&
                !(w->base->ssr->flags & 0x2000)) {
                key = ssr->key;
                if (Ltcg == 0) {
                    if (!symtablook(Symtab0, key))
                        goto tagref;
                } else if (key < LtcgFirstKey)
                    goto tagref;
                if (w->base->ssr && w->base->equivNext == 0 && WpaSymbolCanBeGlobConst(w->base->ssr))
                    continue;
            }
tagref:
            if (w->base->ssr && w->base->ssr->cls == 1)
                w->base->ssr->attr |= SSRATTR_WPA_REF;
        }
    }
    WpaBUEnterTupList(FIRST_TUPLE(f));
}

// 0x10bfbe20
void __fastcall WpaBUEnterTupList(TUPLE* t)
{
    TUPLE* l;

    for (; t; t = NEXT(t)) {
        if (!ISINSTR(t))
            continue;
        if (!FHasMustAlign && MdmInstrFaultsIfNot16ByteAligned(t))
            FHasMustAlign = 1;
        switch (TOPC(t)) {
        case OPASM:
            for (l = DST(t); l; l = NEXT(l)) {
                if (TKIND(l) == TK_SYM && LSYM(l)) {
                    if (BASESSR(LSYM(l))) {
                        SSR* s = BASESSR(LSYM(l));
                        if (s->cls == 1)
                            s->attr |= SSRATTR_WPA_NOTRACK;
                    }
                }
            }
            WpaBUMakeAsmConserv(*(TUPLE**)((char*)t + 0x30));
            break;
        case OPPUSHSTATE:
            WpaBUEnterTupList(PUSHSTATE_BODY(t));
            break;
        default:
            for (l = DST(t); l; l = NEXT(l)) {
                if (TKIND(l) == TK_SYM) {
                    WPASYM* s = WS(LSYM(l));
                    if (s->kind == SK_TMP && !(s->wflags & 1)) {
                        if (s->wdef != 0) {
                            s->wdef = 0;
                            s->wflags |= 1;
                        } else
                            s->wdef = t;
                    }
                }
            }
            for (l = SRC(t); l; l = NEXT(l)) {
                if (TKIND(l) == TK_SYM) {
                    WPASYM* s = WS(LSYM(l));
                    if (s->kind == SK_TMP && !(s->wflags & 2)) {
                        if (s->wuse != 0) {
                            s->wuse = 0;
                            s->wflags |= 2;
                        } else
                            s->wuse = t;
                    }
                }
            }
            break;
        }
    }
}

// 0x10bfbf40: an __asm block makes every symbol it names unanalysable
void __fastcall WpaBUMakeAsmConserv(TUPLE* t)
{
    for (; t; t = NEXT(t)) {
        TUPLE* l;
        if (!ISINSTR(t))
            continue;
        for (l = SRC(t); l; l = NEXT(l)) {
            SYM* s = 0;
            switch (TKIND(l)) {
            case TK_SYM:
                break;
            case TK_DATAADDR:
                s = LSYM(l);
                break;
            case TK_EA:
                s = l->u.mem.sym;
                break;
            default:
                continue;
            }
            if (s && BASESSR(s)) {
                SSR* ssr = BASESSR(s);
                SYM* q;
                ssr->flags |= 0x2000;
                if (ssr->cls == 1)
                    ssr->attr |= SSRATTR_WPA_NOTRACK;
                for (q = (SYM*)WS(s)->base; q; q = (SYM*)WS(q)->equivNext)
                    q->fl5 |= 4;
            }
        }
        for (l = DST(t); l; l = NEXT(l)) {
            SYM* s;
            switch (TKIND(l)) {
            case TK_SYM:
                s = LSYM(l);
                break;
            case TK_INDIR:
                s = l->u.mem.sym;
                break;
            default:
                continue;
            }
            if (s && BASESSR(s)) {
                SSR* ssr = BASESSR(s);
                SYM* q;
                ssr->flags |= 0x2000;
                if (ssr->cls == 1)
                    ssr->attr |= SSRATTR_WPA_NOTRACK;
                for (q = (SYM*)WS(s)->base; q; q = (SYM*)WS(q)->equivNext)
                    q->fl5 |= 4;
            }
        }
    }
}

// 0x10bfc030
void __fastcall WpaBUCollectTupUnaliasedGlobals(SSR* f, TUPLE* t, SBV* mod, SBV* ref, int* unknown)
{
    int pass;
    unsigned op = TOPC(t);
    switch (op) {
    case OPCALL: {
        TUPLE* target = SRC(t);
        SSR* callee;
        WPACG* cg;
        if (TKIND(target) == TK_CODEADDR)
            callee = target->u.sym.u.ssr;
        else if (!((1 << TKIND(target)) & 0x1e) || !(callee = BASESSR(target->u.sym.u.sym)) || !(callee->attr & 0x400))
            callee = 0;
        if (callee != f) {
            SBV* cmod = 0;
            SBV* cref = 0;
            cg = WpaChkCallCG(t);
            if (!cg || (cg->wf70 & 4))
                *unknown = 1;
            cg = WpaChkCallCG(t);
            if (cg)
                cmod = cg->modSet;
            cg = WpaChkCallCG(t);
            if (cg)
                cref = cg->refSet;
            if (!cmod || !cref)
                *unknown = 1;
            else {
                WpaSbvOrDestructive(&mod, cmod);
                WpaSbvOrDestructive(&ref, cref);
            }
            if (f->flags & SSR_FUNC_FLAGS_DYNINIT)
                WpaSbvOrDestructive(&WpaDynInitializerSideEffect, mod);
            if (TKIND(SRC(t)) == TK_SYM && WpaSymIsSafe(LSYM(SRC(t))) && WpaSymIsGlobal(LSYM(SRC(t))))
                WpaSbvSetBit(ref, BASESSR(LSYM(SRC(t)))->key);
        }
        return;
    }
    case OPASM:
        *unknown = 1;
        return;
    case OPPUSHSTATE: {
        TUPLE* b;
        for (b = PUSHSTATE_BODY(t); b; b = NEXT(b))
            if (ISINSTR(b))
                WpaBUCollectTupUnaliasedGlobals(f, b, mod, ref, unknown);
        return;
    }
    }
    // pass 0: the instruction's results (dst) are written; pass 1: its operands (src) are read
    for (pass = 0; pass < 2; pass++) {
        TUPLE* l = pass == 0 ? DST(t) : SRC(t);
        for (; l; l = NEXT(l)) {
            switch (TKIND(l)) {
            case TK_SYM: {
                SSR* s = BASESSR(l->u.sym.u.sym);
                if (s && WpaTrackedGlobal(s)) {
                    unsigned key;
                    SBV* which;
                    if (l->u.leaf.lflags & 0x40)
                        s->attr |= SSRATTR_WPA_REF;
                    key = BASESSR(l->u.sym.u.sym)->key;
                    which = pass == 0 ? mod : ref;
                    if (which) {
                        SBVNODE* node = SbvGetOrAddNode(which, key);
                        node->bits |= BIT_masks[key & 63];
                    }
                    if (pass == 0) {
                        WPASYM* b = WS(l->u.sym.u.sym)->base;
                        if (b->ssr && b->equivNext == 0 && WpaSymbolCanBeGlobConst(b->ssr)) {
                            WpaSbvSetBit(WpaInitializedTrackableGlobals, key);
                            if (f->flags & SSR_FUNC_FLAGS_DYNINIT)
                                WpaSbvSetBit(WpaDynInitializerSideEffect, key);
                        }
                        if (WS(l->u.sym.u.sym)->base->ssr && WS(l->u.sym.u.sym)->base->ssr->cls == 1)
                            WS(l->u.sym.u.sym)->base->ssr->attr |= SSRATTR_WPA_REF;
                    }
                }
                break;
            }
            case TK_DATAADDR: {
                SSR* s = BASESSR(l->u.sym.u.sym);
                if (s && WpaTrackedGlobal(s)) {
                    unsigned key;
                    SBV* cons;
                    if (l->u.leaf.lflags & 0x40)
                        s->attr |= SSRATTR_WPA_REF;
                    key = BASESSR(l->u.sym.u.sym)->key;
                    if (mod) {
                        SBVNODE* node = SbvGetOrAddNode(mod, key);
                        node->bits |= BIT_masks[key & 63];
                    }
                    if (ref) {
                        SBVNODE* node = SbvGetOrAddNode(ref, key);
                        node->bits |= BIT_masks[key & 63];
                    }
                    if ((cons = WpaModConservativeSummarySideEffect->bv) != 0) {
                        SBVNODE* node = SbvGetOrAddNode(cons, key);
                        node->bits |= BIT_masks[key & 63];
                    }
                    if ((cons = WpaRefConservativeSummarySideEffect->bv) != 0) {
                        SBVNODE* node = SbvGetOrAddNode(cons, key);
                        node->bits |= BIT_masks[key & 63];
                    }
                    if (pass == 0) {
                        WPASYM* b = WS(l->u.sym.u.sym)->base;
                        if (b->ssr && b->equivNext == 0 && WpaSymbolCanBeGlobConst(b->ssr)) {
                            WpaSbvSetBit(WpaInitializedTrackableGlobals, key);
                            if (f->flags & SSR_FUNC_FLAGS_DYNINIT)
                                WpaSbvSetBit(WpaDynInitializerSideEffect, key);
                        }
                        if (WS(l->u.sym.u.sym)->base->ssr && WS(l->u.sym.u.sym)->base->ssr->cls == 1)
                            WS(l->u.sym.u.sym)->base->ssr->attr |= SSRATTR_WPA_REF;
                    }
                }
                if (TOPC(l) == OPGLOBAL) {
                    SSR* addr = BASESSR(l->u.sym.u.sym);
                    if (is_entrypoint_helper(addr, 1)) {
                        SYMLIST* n = (SYMLIST*)getmem(0x11, 8);
                        n->next = WpaEntryPointsBeingAddrTaken;
                        n->sym = (SYM*)addr;
                        WpaEntryPointsBeingAddrTaken = n;
                    }
                }
                break;
            }
            case TK_CODEADDR:
                {
                SSR* addr = l->u.sym.u.ssr;
                if (is_entrypoint_helper(addr, 1)) {
                    SYMLIST* n = (SYMLIST*)getmem(0x11, 8);
                    n->next = WpaEntryPointsBeingAddrTaken;
                    n->sym = (SYM*)addr;
                    WpaEntryPointsBeingAddrTaken = n;
                }
                }
                break;
            }
        }
    }
}

// 0x10bfc550
void __fastcall WpaBUProcessDefinitions(TUPLE* t, int mode, int inPushState)
{
    TUPLE* l;

    if (inPushState != 0) {
        for (l = DST(t); l; l = NEXT(l))
            if (TKIND(l) == TK_SYM && WpaSymCanBeRestrict(LSYM(l)))
                WpaBottomUpSetSymNoRestrict(LSYM(l), t, mode);
        return;
    }
    {
        switch (TOPC(t)) {
        case OPASSIGN: {
            TUPLE* dst = DST(t);
            if (TKIND(dst) == TK_SYM && WpaSymCanBeRestrict(LSYM(dst))) {
                if (dst->u.leaf.lflags & 0x40) {
                    WpaBottomUpSetSymNoRestrict(LSYM(dst), t, mode);
                    return;
                }
                {
                    TUPLE* src = SRC(t);
                    if ((TKIND(src) != TK_ICONST || (src->u.icon.value != 0))) {
                        TUPLE* def = WpaBUFindDef(src);
                        if (!def || !WpaTupIsRestrictCall(def))
                            WpaBottomUpSetSymNoRestrict(LSYM(dst), t, mode);
                    }
                }
            }
            break;
        }
        case OPASM:
            break;
        case OPPUSHSTATE:
            for (l = PUSHSTATE_BODY(t); l; l = NEXT(l))
                if (ISINSTR(l))
                    WpaBUProcessDefinitions(l, mode, 1);
            break;
        default:
            for (l = DST(t); l; l = NEXT(l))
                if (!(l->u.leaf.lflags2 & 0x80) && TKIND(l) == TK_SYM && WpaSymCanBeRestrict(LSYM(l)))
                    WpaBottomUpSetSymNoRestrict(LSYM(l), t, mode);
            break;
        }
    }
}

// 0x10bfc690
void __fastcall WpaBUProcessUses(FUNC* f, TUPLE* t, int mode, int inPushState)
{
    TUPLE* l;

    WpaBUCheckVolatileMemRefBase(t, mode);
    if (inPushState != 0) {
        for (l = SRC(t); l; l = NEXT(l))
            if (TKIND(l) == TK_SYM && WpaSymCanBeRestrict(LSYM(l)))
                WpaBottomUpSetSymNoRestrict(LSYM(l), t, mode);
        return;
    }
    {
        switch (TOPC(t)) {
        case OPPUSHSTATE:
            for (l = PUSHSTATE_BODY(t); l; l = NEXT(l))
                if (ISINSTR(l))
                    WpaBUProcessUses(f, l, mode, 1);
            break;
        case OPRET: {
            TUPLE* v = SRC(t);
            if (v) {
                TUPLE* d = WpaBUFindDef(v);
                if (d)
                    v = d;
                if (WpaTupCanConsiderRestrictSym(v) &&
                    ((v->u.leaf.lflags & 0x40) ||
                     (LSYM(v)->kind != SK_AUTO &&
                      !WpaIsRestrictByDesignParam(f, LSYM(v))))) {
                    WpaBottomUpSetSymNoRestrict(LSYM(v), t, mode);
                    return;
                }
            }
            break;
        }
        case OPARG:
            if (WpaTupCanConsiderRestrictSym(SRC(t)) &&
                ((SRC(t)->u.leaf.lflags & 0x40) || !WpaBUOpargIsRestrict(t, 1, mode))) {
                WpaBottomUpSetSymNoRestrict(LSYM(SRC(t)), t, mode);
                return;
            }
            break;
        default: {
            int checked = 0;
            int safe = 1;
            for (l = SRC(t); l; l = NEXT(l)) {
                if (!(l->u.leaf.lflags2 & 0x80) && TKIND(l) == TK_SYM && WpaSymCanBeRestrict(LSYM(l))) {
                    int bad = 0;
                    if (l->u.leaf.lflags & 0x40)
                        bad = 1;
                    else if (!(l->u.leaf.lflags & 0x20)) {
                        if (!checked) {
                            safe = WpaBUTupUsedInRestrictSafeContextOnly(t, 1, 0, mode);
                            checked = 1;
                        }
                        if (!safe)
                            bad = 1;
                    }
                    if (bad)
                        WpaBottomUpSetSymNoRestrict(LSYM(l), t, mode);
                }
            }
            break;
        }
        case OPCMP:
        case OPASM:
            break;
        }
    }
}

// 0x10bfc8d0
int __fastcall WpaBUOpargIsRestrict(TUPLE* call, int pos, int mode)
{
    SSR* callee = BASESSR(LSYM(SRC(call)));
    TUPLE* arg = DST(call);
    TUPLE* use;
    TUPLE* user;

    if (ISSYMREF(arg) && LSYM(arg)->def && (user = TupFindUseSym(LSYM(arg)->def, LSYM(arg), &use)) != 0) {
        SBV* cmod = 0;
        SBV* cref = 0;
        WPACG* cg;
        SSR* gs;
        int p = WpaGetActualParamPos(user, use);
        if (WpaTupIsNoAliasIntrinsicCall(user, p))
            return 1;
        if (TKIND(user) == TK_CALL) {
            if (WpaTupIsNoAliasCall(user) && WpaBUInstrHasNoAlivePtrResults(user))
                return 1;
            if (WpaCallParamIsAlmostRestrict(user, pos)) {
                if (!WpaSymIsGlobal(LSYM(arg)))
                    return 1;
                if (mode == 2)
                    return 1;
                cg = WpaChkCallCG(user);
                if (cg)
                    cmod = cg->modSet;
                cg = WpaChkCallCG(user);
                if (cg)
                    cref = cg->refSet;
                gs = callee;
                if (!WpaSbvTestBit(WpaModConservativeSummarySideEffect->bv, gs->key) &&
                    !WpaSbvTestBit(cmod, gs->key)) {
                    if (cmod && cref && !WpaCallHasUnknownUnaliasedSideEffect(user))
                        return 0;
                    if (!WpaSbvTestBit(cref, gs->key) &&
                        !WpaSbvTestBit(WpaRefConservativeSummarySideEffect->bv, gs->key) && pos) {
                        WpaEntryPointsBeingAddrTaken = WpaAddSymbolToList(WpaEntryPointsBeingAddrTaken, gs, 0x12);
                        return 1;
                    }
                }
            }
        }
    }
    return 0;
}

// 0x10bfca50: record "parameter N compared against / switched on constants" ranges for the callers' benefit
#define WPA_SKIP_COPIES(t, leaf) do {                                                                    \
    TUPLE* df_;                                                                                         \
    TUPLE* tm_;                                                                                         \
    for (;;) {                                                                                          \
        df_ = 0;                                                                                        \
        if (ISSYMREF(leaf) && (df_ = LSYM(leaf)->def))                                                  \
            ;                                                                                           \
        else if (ISSYMREF(leaf) && LSYM(leaf)->kind == SK_TMP && !LSYM(leaf)->def)                      \
            df_ = TupFindDefSym(t, LSYM(leaf), &tm_);                                                   \
        if (!df_)                                                                                       \
            break;                                                                                      \
        if (!(TOPC(df_) == OPASSIGN || TOPC(df_) == 0x291 || TOPC(df_) == 0x28a || TOPC(df_) == 0x294)) \
            break;                                                                                      \
        if (TOPC(df_) == 0x291 && !WpaRangeCanSkipConvert(df_))                                         \
            break;                                                                                      \
        t = df_;                                                                                        \
        leaf = SRC(df_);                                                                                \
    }                                                                                                   \
} while (0)
void __fastcall WpaBUProcessRanges(FUNC* f, TUPLE* t, WPARANGEPARAMINFO* info)
{
    TUPLE* var;
    TUPLE* cnst;
    TUPLE* use;
    TUPLE* tmp;

    switch (TOPC(t)) {
    case OPCMP:
    case OPQUESTION: {
        u8 swapped = 0;
        TUPLE* br;
        unsigned char cc;

        cnst = SRC(t);
        if (ISCONSTLEAF(cnst)) {
            var = NEXT(cnst);
            swapped = 1;
        } else {
            var = cnst;
            cnst = NEXT(var);
            if (!ISCONSTLEAF(cnst))
                return;
        }
        WPA_SKIP_COPIES(t, var);
        if (TKIND(var) != TK_SYM && TKIND(var) != TK_REG)
            return;
        {
            SYM* s = LSYM(var);
            WPASYM* b = WS(s)->base;
            if (!b->ssr || WS(s)->kind != SK_PARAM || b->equivNext || (WS(s)->wflags & 8) || (b->ssr->flags & 0x2000))
                return;
            br = TupFindUseSym(t, LSYM(DST(t)), &use);
            if (!br)
                return;
            if (TKIND(br) == TK_QUESTION)
                cc = br->u.q.cc;
            else if (TKIND(br) == TK_BRANCH)
                cc = br->u.h.type & 0xf;
            else
                return;
            if (cc != CC_EQ && cc != CC_NE && swapped)
                cc = TupCCInverse[cc];
            WpaSetRange(WpaGetFormalParamPos(f, s), info, var, cnst, cc, 0);
        }
        return;
    }
    case OPSWITCH: {
        TUPLE* def = TupFindDefSym(t, LSYM(SRC(t)), &tmp);
        TUPLE* c;
        SYM* s;
        WPASYM* b;

        if (!def)
            return;
        if (!(TOPC(def) == OPASSIGN || TOPC(def) == 0x291 || TOPC(def) == OPARG || TOPC(def) == 0x294))
            return;
        if (TOPC(def) == 0x291 && !WpaRangeCanSkipConvert(def))
            return;
        var = SRC(def);
        if (!var || (TKIND(var) != TK_SYM && TKIND(var) != TK_REG))
            return;
        s = LSYM(var);
        b = WS(s)->base;
        if (!b->ssr || WS(s)->kind != SK_PARAM || b->equivNext || (WS(s)->wflags & 8))
            return;
        for (c = t->u.sw.cases; c; c = NEXT(c)) {
            int lo = c->u.cs.v0c, hi = c->u.cs.v10;
            if (lo == hi) {
                TUPLE* k = TupMakeIntConst(0x1004, (i64)lo);
                WpaSetRange(WpaGetFormalParamPos(f, s), info, var, k, CC_EQ, 1);
            } else
                WpaSetSwitchRange(WpaGetFormalParamPos(f, s), info, var, lo, hi, 1);
        }
        return;
    }
    case OPCALL: {
        TUPLE* first = SRC(t);
        SSR* callee = TupGetCallFeSym(t);
        WPACG* cg;
        TUPLE* a;
        int pos = 0;

        if (!callee || !WpaEntryIsTrackable(callee) || !MscCanReorderParams(callee))
            return;
        cg = (WPACG*)((SSR_FUNC*)callee)->cg;
        if (!cg || !cg->ranges)
            return;
        for (a = first; a; a = NEXT(a)) {
            TUPLE* leaf;
            if (a != first)
                pos++;
            WPA_SKIP_COPIES(t, a);
            leaf = a;
            if (TKIND(leaf) == TK_SYM || TKIND(leaf) == TK_REG) {
                SYM* s = LSYM(leaf);
                WPASYM* b = WS(s)->base;
                if (b->ssr && WS(s)->kind == SK_PARAM && !b->equivNext && !(WS(s)->wflags & 8)) {
                    if (s->ty != leaf->u.h.type)
                        return;
                    WpaBUCopyRanges(WpaGetFormalParamPos(f, s), info, WpaGetRangeParameterInfo(cg->ranges, pos));
                }
            }
        }
        return;
    }
    }
}

// 0x10bfce90: add each of `from`'s ranges to the parameter's list unless it (or its inverse) is already there
static int WpaRangeSame(WPARANGEDESC* e, WPARANGEDESC* d, unsigned char cc)
{
    if (e->kind == 1) {
        if (e->low.ival == d->low.ival && e->high.ival == d->high.ival)
            return e->cc == cc;
    } else if (e->kind == 2) {
        if (_FMcompare(e->low.fval, 1, d->low.fval) && _FMcompare(e->high.fval, 1, d->high.fval))
            return e->cc == cc;
    }
    return 0;
}

void __fastcall WpaBUCopyRanges(unsigned char pos, WPARANGEPARAMINFO* info, WPARANGEDESC* from)
{
    WPARANGEDESC* head = WPA_RANGE_ENTRIES(info)[pos].ranges;
    WPARANGEDESC* e;

    for (; from; from = from->next) {
        for (e = head; e; e = e->next)
            if (WpaRangeSame(e, from, from->cc) || WpaRangeSame(e, from, TupCCInverse[from->cc]))
                break;
        if (!e) {
            WPARANGEDESC* n = (WPARANGEDESC*)getmem(0x11, 0x30);
            memcpy(n, from, 0x30);
            n->next = head;
            head = n;
        }
    }
    WPA_RANGE_ENTRIES(info)[pos].ranges = head;
}

// 0x10bfd040: keep only the parameters that have ranges
WPARANGEPARAMINFO* __fastcall WpaBUCompressRangeInfo(FUNC* f, WPARANGEPARAMINFO* info)
{
    SSR_FUNC* e = f->entry;
    int n = 1, i = 1, np;
    WPARANGEPARAMINFO* out;
    WPARANGEENTRY* o;

    for (;;) {
        np = (short)e->f56;
        if (MscHasStructParam(*(u32*)((char*)e + 0x3c), *(volatile u32*)((char*)e + 0x20) & 0x1c,
                              (u32)p2type(e->attr & 0x1f, *(u32*)((char*)e + 0x3c))))
            np++;
        if (np < i)
            break;
        if (WPA_RANGE_ENTRIES(info)[i].used)
            n++;
        i++;
    }
    out = (WPARANGEPARAMINFO*)getmem(0x11, n * 8);
    i = 1;
    o = WPA_RANGE_ENTRIES(out);
    for (;;) {
        np = (short)e->f56;
        if (MscHasStructParam(*(u32*)((char*)e + 0x3c), *(volatile u32*)((char*)e + 0x20) & 0x1c,
                              (u32)p2type(e->attr & 0x1f, *(u32*)((char*)e + 0x3c))))
            np++;
        if (np < i)
            break;
        if (WPA_RANGE_ENTRIES(info)[i].used) {
            o->ranges = WPA_RANGE_ENTRIES(info)[i].ranges;
            o->used = WPA_RANGE_ENTRIES(info)[i].used;
            o++;
        }
        i++;
    }
    return out;
}

// 0x10bfd110
void __fastcall WpaBottomUpSetSymNoRestrict(SYM* s, TUPLE* t, int mode)
{
    SSR* ssr = BASESSR(s);
    u32 key;

    if (mode == 2 && ssr) {
        key = ssr->key;
        if (Ltcg ? key >= LtcgFirstKey : symtablook(Symtab0, key) != 0) {
            if (WpaSymCanBeRestrict(s) && !(BASESSR(s)->attr & SSRATTR_WPA_NOTRACK)) {
                SYMLIST* n = (SYMLIST*)getmem(0, 8);
                n->next = WpaNoRestrictSyms;
                n->sym = (SYM*)s->ssr;
                WpaNoRestrictSyms = n;
            }
        }
    }
    if (ssr->cls == 1)
        ssr->attr |= SSRATTR_WPA_NOTRACK;
}

// 0x10bfd1a0
int __fastcall WpaTupIsNoAliasIntrinsicCall(TUPLE* t, int pos)
{
    int n;

    if (TKIND(t) != TK_INTRINSIC)
        goto ret0;
    n = t->u.intrin.intrin;
    if (n <= 0x34c) {
        if (n < 0x34b) {
            switch (n) {
            case 0xa3: case 0xa4: case 0xa6: case 0xac: case 0xad:
                goto caseA;
            case 0xa5: case 0xa7: case 0xaa:
                goto ret1;
            default:
                goto other;
            }
        }
caseA:
        if (pos != 1)
            goto ret1;
        if (!WpaBUInstrHasNoAlivePtrResults(t))
            goto ret0;
        goto ret1;
    }
    switch (n) {
    case 0x34d: case 0x34f:
        goto ret1;
    case 0x34e: case 0x35b:
        goto caseA;
    default:
other:
        if (!Wvm_flag)
            goto ret0;
        if (WpaTupIsWvmNoAliasIntrinsicCall(t, pos))
            goto ret1;
        goto ret0;
    }
ret1:
    return 1;
ret0:
    return 0;
}

// 0x10bfd250
int __fastcall WpaTupIsWvmNoAliasIntrinsicCall(TUPLE* t, int pos)
{
    u16 n = t->u.intrin.intrin;
    int m = n;

    if (m > 0x6ee) {
        if (m != 0x6f4)
            return 0;
    } else if (m < 0x6ec) {
        if (m < 0x21a)
            return 0;
        if (m > 0x21e && m != 0x608)
            return 0;
    }
    if (n == 0x6ec)
        return pos == 1;
    return pos == 1 && WpaBUTupUsedInRestrictSafeContextOnly(t, 1, 0, NoCodeGenPass == 0 ? 2 : 0) != 0;
}

// SbvCreateInl(4) then bit 1 set with SbvGetOrAddNode inlined and BIT_masks[1] folded to 2,
// the shape c2 uses at the start of WpaBUCollectAlmostRestrictParams.
static __forceinline SBV* WpaBvCreateBit1(void)
{
    SBV* v = rgbvFreeList[4];
    SBVNODE* n;
    if (v) {
        rgbvFreeList[4] = *(SBV**)v;
        *(SBV**)v = 0;
    } else
        v = (SBV*)getmem(4, 8);
    v->kind = 4;
    n = SbvGetOrAddNode(v, 1);
    n->bits |= 2;
    return v;
}

// 0x10bfd2c0: bit n = parameter n (the hidden struct return is 1) may be restrict
void __fastcall WpaBUCollectAlmostRestrictParams(FUNC* f)
{
    SBV* bv = 0;
    unsigned char pos;
    TUPLE* entry;
    TUPLE* formal;

    if (f->retSym) {
        if (WpaSymCanBeRestrict(RETSYM(f)) && !(BASESSR(RETSYM(f))->attr & SSRATTR_WPA_NOTRACK))
            bv = WpaBvCreateBit1();
        pos = 2;
    } else {
        pos = 1;
    }
    for (entry = FIRST_TUPLE(f); entry && TKIND(entry) != TK_ENTRY; entry = NEXT(entry))
        ;
    for (formal = (TUPLE*)entry->u.entry.i.x24.formals; formal; formal = NEXT(formal), pos++) {
        SYM* s = LSYM(formal);
        if (WpaSymCanBeRestrict(s) && !(BASESSR(s)->attr & SSRATTR_WPA_NOTRACK)) {
            if (!bv)
                bv = SbvCreateInl(4);
            SbvSetBitInl(pos, bv);
        }
    }
    ((WPACG*)f->entry->cg)->almostRestrict = bv;
}

// 0x10bfd440: a pointer-returning function whose every return value is restrict-like is itself restrict
void __fastcall WpaBUTryMakeFuncRestrict(SSR* f, TUPLIST* rets)
{
    unsigned type;
    TUPLIST* r;

    if (!rets || (f->flags & 0x4000000) == 1)
        return;
    type = f->attr & 0x1f;
    if (type != 3 && type != 4 && type != 0xc)
        return;
    for (r = rets; r; r = r->next) {
        TUPLE* leaf = SRC(r->t);
        if (TKIND(leaf) == TK_ICONST && leaf->u.icon.value == 0)
            continue;
        if (TKIND(leaf) != TK_SYM)
            return;
        {
            SYM* s = LSYM(leaf);
            WPASYM* b = WS(s)->base;
            if (!b->ssr || WS(s)->kind != SK_AUTO || !WpaSymCanBeRestrict(s) || (b->ssr->attr & SSRATTR_WPA_NOTRACK)) {
                TUPLE* d = WpaBUFindDef(leaf);
                if (!d)
                    return;
                if (!WpaTupIsRestrictCall(d)) {
                    TUPLE* src;
                    if (TOPC(d) != OPASSIGN)
                        return;
                    src = SRC(d);
                    if ((1 << TKIND(src)) & TK_MEMREF_MASK)
                        return;
                    if (TKIND(src) == TK_SYM) {
                        SYM* s2 = LSYM(src);
                        WPASYM* b2 = WS(s2)->base;
                        if (!b2->ssr || WS(s2)->kind != SK_AUTO || !WpaSymCanBeRestrict(s2) ||
                            (b2->ssr->attr & SSRATTR_WPA_NOTRACK))
                            return;
                    }
                }
            }
        }
    }
    f->flags |= 0x4000000;
}

// 0x10bfd540: a volatile memory reference makes its base address expression's symbols non-restrict
void __fastcall WpaBUCheckVolatileMemRefBase(TUPLE* t, int mode)
{
    TUPLE* l;
    int pass = 0;

    for (l = SRC(t); l || (pass++ == 0 && (l = DST(t))); l = NEXT(l))
        if (TKIND(l) == TK_INDIR && (l->u.leaf.lflags & 0x40))
            WpaBUSetNotRestrictAddrExprChain(t, l->u.mem.base, mode);
}

// 0x10bfd580
__pragma(inline_depth(0))
void __fastcall WpaBUSetNotRestrictAddrExprChain(TUPLE* t, TUPLE* leaf, int mode)
{
    while (leaf) {
        TUPLE* def;
        if (TKIND(leaf) == TK_SYM && WpaSymCanBeRestrict(LSYM(leaf)) && !(leaf->u.leaf.lflags & 0x40)) {
            WpaBottomUpSetSymNoRestrict(LSYM(leaf), t, mode);
            return;
        }
        def = WpaBUFindDef(leaf);
        if (!def)
            return;
        if ((unsigned)(TOPC(def) - OPADD) > 1)
            return;
        WpaBUSetNotRestrictAddrExprChain(t, SRC(def), mode);
        leaf = NEXT(SRC(def));
    }
}
__pragma(inline_depth())

// 0x10bfd5f0: is every use of t's result a restrict-safe one (compare, or pointer arithmetic leading to one)
__pragma(inline_depth(0))
int __fastcall WpaBUTupUsedInRestrictSafeContextOnly(TUPLE* t, int allowCopy, int viaAdd, int mode)
{
    unsigned op = TOPC(t);
    TUPLE* l = DST(t);
    TUPLE* use = 0;

    while (op != OPCMP) {
        TUPLE* user;

        if (!l || NEXT(l))
            return 0;
        user = WpaBUFindUse(l, &use);
        if (!user)
            return 0;
        if (use->u.leaf.lflags & 0x20)
            return 1;
        op = TOPC(user);
        switch (op) {
        case OPADD:
        case OPSUB:
            viaAdd = 1;
            allowCopy = 0;
            break;
        case OPASSIGN:
            if (!allowCopy || !WpaBUIsTempSDSU(user))
                return 0;
            break;
        case OPARG:
            if (viaAdd == 0)
                return WpaBUOpargIsRestrict(user, 0, mode);
            return 0;
        case OPCMP:
            return 1;
        default:
            return 0;
        }
        l = DST(user);
        use = 0;
        if (op == OPCMP)
            break;
    }
    return 1;
}
__pragma(inline_depth())

// 0x10bfd700: the single definition of a temporary leaf (looking through one copy)
TUPLE* __fastcall WpaBUFindDef(TUPLE* leaf)
{
    TUPLE* def = 0;
    int symref = ISSYMREF(leaf);

    if (symref && (def = LSYM(leaf)->def)) {
    } else if (symref) {
        WPASYM* s = WS(LSYM(leaf));
        if (s->kind == SK_TMP && !(s->wflags & 2))
            def = s->wdef;
    }
    if (def) {
        if (TOPC(def) == OPASSIGN) {
            TUPLE* inner = WpaBUFindDef(SRC(def));
            if (inner)
                return inner;
        }
    }
    return def;
}

// 0x10bfd760: a temp with exactly one def and one use (single def, single use)
int __fastcall WpaBUIsTempSDSU(TUPLE* leaf)
{
    WPASYM* s;

    if (ISSYMREF(leaf) && LSYM(leaf)->def)
        return 1;
    if (ISSYMREF(leaf)) {
        s = WS(LSYM(leaf));
        if (s->kind == SK_TMP && !(s->wflags & 2) && s->wuse && !(s->wflags & 1) && s->wdef)
            return 1;
    }
    return 0;
}

// 0x10bfd7b0: the single use of a temporary leaf (looking through one copy); *use = the use leaf
TUPLE* __fastcall WpaBUFindUse(TUPLE* leaf, TUPLE** use)
{
    TUPLE* user;
    TUPLE* inner;
    int symref = ISSYMREF(leaf);

    *use = 0;
    inner = leaf;
    if (symref && LSYM(leaf)->def) {
        TUPLE* def = LSYM(leaf)->def;
        user = TupFindUseSym(def, LSYM(DST(def)), use);
    } else {
        WPASYM* s;
        TUPLE* l;
        if (!symref)
            return 0;
        s = WS(LSYM(leaf));
        if (s->kind != SK_TMP || (s->wflags & 1))
            return 0;
        user = s->wuse;
        if (!user)
            return 0;
        for (l = SRC(user); l; l = NEXT(l))
            if (TKIND(l) == TK_SYM && LSYM(l) == LSYM(leaf)) {
                *use = l;
                break;
            }
    }
    if (user && TOPC(user) == OPASSIGN) {
        TUPLE* u2 = WpaBUFindUse(DST(user), &inner);
        if (u2) {
            *use = inner;
            return u2;
        }
    }
    return user;
}

// 0x10bfd860: none of the call's pointer-typed results can stay alive
int __fastcall WpaBUInstrHasNoAlivePtrResults(TUPLE* t)
{
    TUPLE* l;

    for (l = DST(t); l; l = NEXT(l)) {
        if (!ISSYMREF(l) || WS(LSYM(l))->kind != SK_TMP)
            return 0;
        if ((LSYM(l)->fl7 & 0x20) && ((WS(LSYM(l))->wflags & 2) || WS(LSYM(l))->wuse))
            return 0;
    }
    return 1;
}
