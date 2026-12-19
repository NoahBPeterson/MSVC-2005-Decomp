// c2.dll wpatd.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\wpatd.obj): whole-program-analysis, top-down pass.
// WpaTopDown walks every function after the bottom-up pass (wpabu.obj), puts it into SSA form with the
// tracked globals / formals as initial definitions, records restrict-ness (a symbol that is ever assigned an
// unsafe value, or used in an unsafe context, gets SSR.attr bit 0x800000 = "not restrict"), propagates constants
// into the function through its SSA names, and at every call site collects the facts the callee's call-graph node
// keeps: restrict parameters, constant parameters, constant globals and value ranges of the arguments.
// Functions are in original address order. First draft written from Ghidra's C; see wpatd.md for status.
#include "c2.h"

// ---- types: wpa.h (or opt.h next to the WPA prototypes) ----

IL_CHK(WPACONSTINFO, sizeof(WPACONSTINFO) == 0x10);

IL_CHK(CONSTPARAMINFO, sizeof(CONSTPARAMINFO) == 0x18);

IL_CHK(CONSTGLOBINFO, sizeof(CONSTGLOBINFO) == 0x18);

IL_CHK(WPARANGEPARAMINFO, sizeof(WPARANGEPARAMINFO) == 8);

// ---- il.h: field overlays used by this pass [C use] ----
#define SSR_FIELD(s, off, type) (*(type*)((char*)(s) + (off)))   // as tuple.h
#define CG_CONSTPARAM(cg)    SSR_FIELD(cg, 0x24, CONSTPARAMINFO*)
#define CG_CONSTGLOB(cg)     SSR_FIELD(cg, 0x28, CONSTGLOBINFO*)
#define CG_MEMREFALIGN(cg)   SSR_FIELD(cg, 0x2c, u8*)              // pairs {pos, log2 alignment}, pos 0 ends
#define CG_RANGEPARAM(cg)    SSR_FIELD(cg, 0x30, WPARANGEPARAMINFO*)
#define CG_RESTRICT(cg)      SSR_FIELD(cg, 0x34, SBV*)             // bit n = parameter n is restrict
#define CG_READTREE(cg)      SSR_FIELD(cg, 0x50, SBV*)
#define CG_WRITETREE(cg)     SSR_FIELD(cg, 0x54, SBV*)
#define CG_WPA58(cg)         SSR_FIELD(cg, 0x58, CGWPA58*)
#define CG_UNKNOWNEFFECT(cg) ((*(u8*)&(cg)->wpa70 >> 2) & 1)       // wpa70 bit 2: unknown unaliased side effects
#define CGF_NOTRESTRICTD     0x00000030u    // CGNODE.flags bits cleared at the start/end of each WpaTopDown walk
#define CGF_CANTFORCEDBL     0x00800000u    // CGNODE.flags: cannot force double alignment (CgPropagateCannotForceDoubleAlign)
#define CGF_BOTTOMUP         0x00000400u    // as il.h
#define SSR_ORIGENTRY(e)     SSR_FIELD(e, 0xac, SSR_FUNC*)         // PGO: the original entry
#define SSR_FLAGSB0(e)       SSR_FIELD(e, 0xb0, u32)               // PGO: 0x400 = this entry has an original
#define SSR_TUPLIST(s)       SSR_FIELD(s, 0x1c, TUPLE*)            // function SSR: the body's tuple list (OPPUSHSTATE target)
#define SSRATTR_NOTRESTRICT  0x00800000u    // SSR.attr bit: the symbol is not a restrict candidate [C use]
#define SSRATTR_ADDRCONV     0x00200000u    // SSR.attr bit: address already converted (WpaTDTupChangeSymAddrSrcToSymSrc)
#define SYM_WPAFLAGS(s)      (*(unsigned*)((char*)(s) + 0x40))           // SYM+0x40 byte, bit 4 = candidate for an initial SSA def
#define SYM_WPANEWSSR(s)     SSR_FIELD(s, 0x34, SSR*)              // SYM+0x34: the SSR made for a converted address-taken local
#define FUNC_RETVAR_OF(f)    (*(SYM**)((char*)(f)->retSym + 0x10)) // as interf.h FUNC_RETVAR

#define LEAF_SSAN(l)   ((u32)(l)->u.leaf.f0c >> 2)  // SSA name number of a register/symbol leaf (0 = none): shr, not sar
#define LEAF_SSADEF(l) SSR_FIELD(l, 0x10, TUPLE*)   // its SSA definition (a def leaf: its instruction)
#define SSA_WORD(t)    ((t)->u.leaf.f0c)            // (ordinal << 2) | tag; tag 1 use, 2 def
#define LF_VOLATILE    0x40                         // LEAFHDR.lflags
#define LF_ADDRCOMP    0x20                         // LEAFHDR.lflags: address component of a memory reference
#define LF2_IMPLICIT   0x80                         // LEAFHDR.lflags2: leaf made for an implicit def/use (call side effect, entry def)
#define WPA_REGSYMKINDS 0x66                        // leaf kinds 1, 2, 5, 6
#define WPA_ISFLOAT(ty) (((ty) & 0xf000) == 0x5000)
#define WPA_PUSHSTATE_BODY(t) SSR_TUPLIST(SSR_FIELD(((EHSTATE*)(t)->u.eh.aux)->ehinfo, 0x34, SYM*)->base->ssr)

// ---- c2.h: other modules' prototypes (names and signatures from tools/c2sigs.py) ----

/* forward declarations of this module's functions (-> a wpa.h section of c2.h; signatures as tools/c2sigs.py wpatd,
 * except WpaTopDown's list and WpaTDCollectSSABasedInfo's 14.00 argument shape) */

/* ---- file-scope helpers ---- */

// A module-level (global) symbol, as the Ltcg / non-Ltcg tests the original inlined everywhere
static int WpaSsrIsGlobal(SSR* ssr)
{
    if (Ltcg == 0)
        return symtablook(Symtab0, ssr->key) != 0;
    return ssr->key >= (u32)LtcgMods;
}

// The first tuple of kind TK_ENTRY (it holds the formals list at i.x24.formals)
static TUPLE* WpaTdFindEntry(FUNC* f)
{
    BLOCK* b = (BLOCK*)f->fg->g.first;
    TUPLE* t;
    for (t = b->first->u.h.next; t != 0 && t->u.h.kind != TK_ENTRY; t = t->u.h.next)
        ;
    return t;
}

// Mark the SSR behind a symbol "not restrict" (when it is a user data symbol)
static void WpaTdKillSsr(SSR* ssr)
{
    if (ssr->cls == 1)
        ssr->attr |= SSRATTR_NOTRESTRICT;
}

// A symbol leaf for a variable
static TUPLE* WpaTdMakeSymLeaf(SYM* sym)
{
    TUPLE* l = TupAlloc(TK_SYM);
    l->u.h.opcode = SymExtractOpcode[sym->kind];
    l->u.h.type = sym->ty;
    l->u.sym.u.sym = sym;
    return l;
}

// 10bfd8b0
void __fastcall WpaTopDown(ENTRYLIST* list)
{
    MODULE* savedModule = Module;
    CGNODE* cg;
    SSR_FUNC* e;
    int savedPogo;

    NoCodeGenPass = 1;
    WpaTDPass = 1;
    for (cg = CGnodes; cg != 0; cg = cg->next)
        cg->flags &= ~CGF_NOTRESTRICTD;
    if (PogoMasterFlag == 0) {
        for (e = Eentry_list; e != 0; e = e->entryNext) {
            if (!(e->module->flags444 & 4)) {
                ENTRYLIST* n = (ENTRYLIST*)getmem(0x11, 8);
                n->next = list;
                n->e = e;
                e->cg->flags &= ~CGF_NOTRESTRICTD;
                list = n;
            }
        }
    }
    if (WpaInitializedTrackableGlobals != 0) {
        if (WpaDynInitializerSideEffect != 0) {
            SbvMinus(WpaDynInitializerSideEffect, WpaInitializedTrackableGlobals);
        } else {
            SBV* bv = WpaInitializedTrackableGlobals;
            SbvFreeList(bv);
            *(SBV**)bv = rgbvFreeList[bv->kind];
            rgbvFreeList[bv->kind] = bv;
            WpaInitializedTrackableGlobals = 0;
        }
    }
    for (; list != 0; list = list->next) {
        FUNC* f;
        Entry = list->e;
        Module = Entry->module;
        Modulename = Module->name;
        if ((Entry->flags50 & 0x20) && !(Module->flags444 & 4) &&
            (PogoMasterFlag != 1 || !(SSR_FLAGSB0(Entry) & 0x400))) {
            startproc();
            if (PogoMasterFlag != 0) {
                PogoFunctionInit(Entry);
                savedPogo = PogoFlag;
            }
            f = dop2_GetInitialTuples();
            if (PogoMasterFlag != 0)
                PogoFlag = savedPogo;
            FAnyGloboptEnabled |= (Globopt_flag != 0 && FWvmSafe == 0) ? 1 : 0;
            if (f != 0)
                WpaTDProcessFunc(f);
            if (PogoMasterFlag == 2)
                PogoDbCloseFunction();
            PogoFlag = PogoMasterFlag;
            SSR_FIELD(Module, 0x18, int) = 0;           // MODULE+0x18 / +0x1c cleared after each function
            SSR_FIELD(Module, 0x1c, int) = 0;
            endproc();
            Alloc_local = 0;
            Alloc_params = 8;
            CanonLocal = 0;
            EH_CondVar = 0;
            CanonLocalManual = 0;
            MDCanonLocalPad = 0;
            NeedAFrame = 0;
            memset(WpaTdMdState, 0, sizeof(WpaTdMdState));
            FASMHasFlow = 0;
            FASMEBXMod = 0;
            FASMEBPMod = 0;
        }
    }
    if (PogoMasterFlag != 1) {
        CgComputeAccumWeight();
        CgNewDoubleAlignDecision();
        CgHoistForceAlign();
        CgAccumFlag1 = 0;
        CgAccumFlag2 = 0;
    }
    for (cg = CGnodes; cg != 0; cg = cg->next) {
        void** edge;
        if (CG_CONSTPARAM(cg) != 0)
            WpaCompressConstParamInfo(cg);
        if (CG_CONSTGLOB(cg) != 0)
            WpaCompressConstGlobInfo(cg);
        if (CG_RANGEPARAM(cg) != 0)
            WpaCompressRangeParamInfo(cg);
        if (CG_MEMREFALIGN(cg) != 0)
            WpaCompressMemRefAlignParamInfo(cg);
        if (cg->flags & CGF_CANTFORCEDBL) {
            for (edge = (void**)cg->callees; edge != 0; edge = (void**)*edge) {
                CGNODE* callee = (CGNODE*)edge[1];
                if (!(callee->flags & 0x880000)) {
                    callee->flags |= CGF_CANTFORCEDBL;
                    CgPropagateCannotForceDoubleAlign(callee);
                }
            }
        }
        if (cg->flags & CGF_BOTTOMUP) {
            if (PogoMasterFlag == 0) {
                CGWPA58* w = CG_WPA58(cg);
                if (w->f0c == 0 && (cg->wpa70 & 8))
                    cg->flags &= ~CGF_BOTTOMUP;
                if (w->f18 <= 0)
                    cg->flags &= ~CGF_BOTTOMUP;
            }
            if (cg->flags & 0x80000)
                cg->flags &= ~CGF_BOTTOMUP;
        }
        cg->flags &= ~CGF_NOTRESTRICTD;
    }
    Module = savedModule;
    freememInl(0x11);
    WpaTDPass = 0;
    NoCodeGenPass = 0;
}

// 10bfdc20
void __fastcall WpaTDProcessFunc(FUNC* f)
{
    GRNODE* b;
    TUPLE* t;

    WpaTDEnterFunc(f);
    for (b = f->fg->g.first; b != 0; b = b->next) {
        BLOCK* blk = (BLOCK*)b;
        for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;
            if (t->u.h.kind == TK_INTRINSIC && (t->u.intrin.intrin == 0xac || t->u.intrin.intrin == 0xad))
                WpaSawIntrinsicAC = 1;
            if (t->u.h.kind == TK_CALL) {
                if (PogoMasterFlag == 0)
                    PtInlProcessCallSite(f, blk, t);
                WpaCollectCallRestrictParamInfo(t);
                WpaCollectCallConstGlobInfo(t);
                if (PogoMasterFlag != 1) {
                    WpaCollectCallRangeParamInfo(t);
                    WpaCollectCallConstParamInfo(t);
                }
            }
        }
    }
    if (PogoMasterFlag == 0 || PogoMasterFlag == 2)
        CgAnnotateCallGraph(f);
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        SsaOptimizeEnd(f);
        FgFreeExistingGraph(f);
    }
}

// 10bfdcf0
void __fastcall WpaTDEnterFunc(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    CGNODE* cg = e->cg;
    SBV* scalars;
    BESYMLIST* tracked = 0;
    TUPLE* entry;
    TUPLE* formal;
    BESYMTAB* tab = BESymTab;
    SYMPOOL* pool;

    cg->flags = (cg->flags & ~0x20u) | 0x10;
    scalars = SbvCreateInl(8);
    WpaTDCollectOriginallyRefdScalars(f, ((BLOCK*)f->fg->g.first)->first->u.h.next, scalars);
    if ((cg->wpa70 & 3) == 0) {
        if (Ltcg == 0 || e->cls != 4 || !(e->attr & 0x4000) || (e->flags & 0x2400) != 0) {
            if (is_entrypoint_helper((SSR*)e, 1)) {
                EPLIST* p;
                for (p = WpaEntryPointsBeingAddrTaken; p != 0; p = p->next)
                    if (p->e == e)
                        goto skipGen;
                WpaGenEntryPointConstGlobInfoUse(f, scalars);
            }
        } else {
            if (PogoMasterFlag != 1)
                WpaGenConstParamInfoUse(f);
            WpaGenConstGlobInfoUse(f);
        }
    }
skipGen:
    WpaKillImplicitConstGlobs((SSR*)e, scalars);
    SbvFree(scalars);
    entry = WpaTdFindEntry(f);
    if ((cg->wpa70 & 3) == 0) {
        u8 pos = 1;
        if (f->retSym != 0) {
            if (!WpaWpaParamIsRestrict((SSR*)e, 1) && FUNC_RETVAR_OF(f)->base->ssr->cls == 1)
                FUNC_RETVAR_OF(f)->base->ssr->attr |= SSRATTR_NOTRESTRICT;
            pos = 2;
        }
        for (formal = (TUPLE*)entry->u.ins.x24.formals; formal != 0; formal = formal->u.h.next, pos++) {
            SSR* ssr = formal->u.sym.u.sym->base->ssr;
            if (!WpaWpaParamIsRestrict((SSR*)e, pos) && ssr->cls == 1)
                ssr->attr |= SSRATTR_NOTRESTRICT;
        }
    } else {
        if (f->retSym != 0 && FUNC_RETVAR_OF(f)->base->ssr->cls == 1)
            FUNC_RETVAR_OF(f)->base->ssr->attr |= SSRATTR_NOTRESTRICT;
        for (formal = (TUPLE*)entry->u.ins.x24.formals; formal != 0; formal = formal->u.h.next) {
            SSR* ssr = formal->u.sym.u.sym->base->ssr;
            if (ssr->cls == 1)
                ssr->attr |= SSRATTR_NOTRESTRICT;
        }
    }
    WpaInitialOptsAndSetup(f, PogoFlag == 0, 0);
    // every symbol the front end made (the frame/global/temp pools): reset the per-symbol WPA fields
    for (pool = BESymTab->poolHead; pool != 0; pool = pool->next) {
        SYM* s;
        for (s = &pool->slot[0]; s < pool->bump; s++) {
            if (s->kind != SK_FREE) {
                SYM* base = s->base;
                SSR* ssr = base->ssr;
                s->vinfo = 0;                               // SYM+0x34 and +0x3c cleared
                s->killedBy = 0;
                if (ssr != 0) {
                    if (!(s->fl5 & 2)) {
                        if (!WpaSymCanBeRestrict(s) && ssr->cls == 1)
                            ssr->attr |= SSRATTR_NOTRESTRICT;
                    } else {
                        SYM* m;
                        for (m = base; m != 0; m = m->equivNext)
                            m->fl6 |= 0x80;
                    }
                }
            }
        }
    }
    if (PogoMasterFlag != 1 && Globopt_flag != 0 && FWvmSafe == 0)
        OptFuncExpr(2, f);
    WpaTDEnterTupList(f, ((BLOCK*)f->fg->g.first)->first->u.h.next, &tracked);
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        WpaTDPrepareSSA(f, tracked);
        SsaOptimize(f, 0, 1, 0);
        SsaPrunePhis(f);
    }
    WpaTDCollectSSABasedInfo(f, 1, 1, 1);
}

// 10bfe000: every global scalar (data symbol of class 1 not in the "unnamed" segclass) read by the function body
// is recorded by SSR key in bv; OPPUSHSTATE's nested body is walked too
void __fastcall WpaTDCollectOriginallyRefdScalars(FUNC* f, TUPLE* t, SBV* bv)
{
    for (; t != 0; t = t->u.h.next) {
        TUPLE* l;
        switch (t->u.h.opcode) {
        case OPASM:
            continue;
        case OPPUSHSTATE:
            WpaTDCollectOriginallyRefdScalars(f, WPA_PUSHSTATE_BODY(t), bv);
            continue;
        }
        if (t->u.h.iflags & 1) {
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM) {
                    SYM* base = l->u.sym.u.sym->base;
                    if (TY_CLASS(base->ty) != TYC_BLOCK && TY_CLASS(base->ty) != TYC_BLOCK7 &&
                        base->base->ssr != 0 && base->base->ssr->cls == 1 && (base->base->ssr->attr & 0x1e0) != 0x40 &&
                        (base->base->ssr->flags & 0x2000) == 0 && base->base->equivNext == 0 && WpaSymIsGlobal(base)) {
                        {
                            unsigned key = base->ssr->key;
                            if (bv != 0)
                                SbvSetBitGInl(key, bv);
                        }
                    }
                }
            }
        }
    }
}

// 10bfe110: collect the symbols the function references (the SSA candidates) into *list and mark the
// non-global outputs of __asm blocks as not restrict
void __fastcall WpaTDEnterTupList(FUNC* f, TUPLE* t, BESYMLIST** list)
{
    while (t != 0) {
        TUPLE* l;
        switch (t->u.h.opcode) {
        case OPPUSHSTATE:
            WpaTDEnterTupList(f, WPA_PUSHSTATE_BODY(t), list);
            break;
        case OPASM:
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM && l->u.sym.u.sym != 0 && l->u.sym.u.sym->base->ssr != 0) {
                    SSR* ssr = l->u.sym.u.sym->base->ssr;
                    if (!WpaSsrIsGlobal(ssr) && ssr->cls == 1)
                        ssr->attr |= SSRATTR_NOTRESTRICT;
                }
            }
            WpaTDMakeAsmConserv(t);
            break;
        default:
            if (t->u.h.iflags & 1) {
            for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM) {
                    SYM* base = l->u.sym.u.sym->base;
                    SSR* ssr = base->base->ssr;
                    if (TY_CLASS(base->ty) != TYC_BLOCK && TY_CLASS(base->ty) != TYC_BLOCK7 &&
                        ssr != 0 && ssr->cls == 1 && (ssr->attr & 0x1e0) != 0x40 &&
                        (ssr->flags & 0x2000) == 0 && base->equivNext == 0 &&
                        (WpaSymIsGlobal(base) ||
                         ((f->flags & 0x100) && (base->kind == SK_TMP || base->kind == SK_AUTO ||
                                                  base->kind == SK_PARAM || base->kind == SK_TA)))) {
                        BESYMLIST* n;
                        for (n = *list; n != 0; n = n->next)
                            if (n->sym == base)
                                break;
                        if (n == 0) {
                            n = (BESYMLIST*)getmem(0, 8);
                            n->next = *list;
                            n->sym = base;
                            *list = n;
                        }
                    }
                }
            }
            for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM) {
                    SYM* base = l->u.sym.u.sym->base;
                    SSR* ssr = base->ssr;
                    if (TY_CLASS(base->ty) != TYC_BLOCK && TY_CLASS(base->ty) != TYC_BLOCK7 &&
                        ssr != 0 && ssr->cls == 1 && (ssr->attr & 0x1e0) != 0x40 &&
                        (ssr->flags & 0x2000) == 0 && base->equivNext == 0) {
                        if (WpaSsrIsGlobal(ssr) || base->kind == SK_AUTO ||
                            ((f->flags & 0x100) && (base->kind == SK_PARAM || base->kind == SK_TA))) {
                            BESYMLIST* n;
                            for (n = *list; n != 0; n = n->next)
                                if (n->sym == base)
                                    break;
                            if (n == 0) {
                                n = (BESYMLIST*)getmem(0, 8);
                                n->next = *list;
                                n->sym = base;
                                *list = n;
                            }
                        }
                    }
                }
            }
            if (!(f->flags & 0x140000) && !(f->entry->flags & 0x1000))
                WpaTDTupChangeSymAddrSrcToSymSrc(t);
            }
            break;
        }
        t = t->u.h.next;
    }
}

// 10bfe3e0: an __asm block (and everything after it in the list) may touch any symbol it names: every non-global
// data symbol named by an instruction's operands is marked not restrict
void __fastcall WpaTDMakeAsmConserv(TUPLE* t)
{
    for (; t != 0; t = t->u.h.next) {
        TUPLE* l;
        if (!(t->u.h.iflags & 1))
            continue;
        for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
            SYM* sym;
            switch (l->u.h.kind) {
            case TK_SYM:
            case TK_DATAADDR:
                sym = l->u.sym.u.sym;
                break;
            case TK_EA:
                sym = l->u.mem.sym;
                break;
            default:
                continue;
            }
            if (sym != 0 && sym->base->ssr != 0) {
                u32 key = sym->base->ssr->key;
                int isGlobal;
                if (Ltcg != 0)
                    isGlobal = key >= (u32)LtcgMods;
                else
                    isGlobal = symtablook(Symtab0, key);
                if (!isGlobal)
                    WpaTdKillSsr(sym->base->ssr);
            }
        }
        for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
            SYM* sym;
            switch (l->u.h.kind) {
            case TK_SYM:
                sym = l->u.sym.u.sym;
                break;
            case TK_INDIR:
                sym = l->u.mem.sym;
                break;
            default:
                continue;
            }
            if (sym != 0 && sym->base->ssr != 0) {
                u32 key = sym->base->ssr->key;
                int isGlobal;
                if (Ltcg != 0)
                    isGlobal = key >= (u32)LtcgMods;
                else
                    isGlobal = symtablook(Symtab0, key);
                if (!isGlobal)
                    WpaTdKillSsr(sym->base->ssr);
            }
        }
    }
}

// 10bfe4f0: the address of an address-taken local (a data-address leaf) becomes a load of a fresh pointer-sized
// local symbol (SYM+0x34 keeps the made SSR so the local is converted once)
void __fastcall WpaTDTupChangeSymAddrSrcToSymSrc(TUPLE* t)
{
    TUPLE* l = t->u.instr.src;
    while (l != 0) {
        TUPLE* cur = l;
        SYM* sym;
        SYM* base;
        l = l->u.h.next;
        if (cur->u.h.kind != TK_DATAADDR)
            continue;
        sym = cur->u.sym.u.sym;
        if (sym == 0)
            continue;
        base = sym->base;
        if (base != sym || base->ssr == 0 || sym->kind != SK_AUTO ||
            (sym->ssr->attr & SSRATTR_ADDRCONV) != 0)
            continue;
        {
            SYM* newsym;
            TUPLE* leaf;
            TY ty;
            if (SYM_WPANEWSSR(sym) == 0) {
                SYM* m;
                SSR* ns;
                for (m = sym; m != 0; m = m->equivNext)
                    m->fl6 |= 0x80;
                ns = (SSR*)getmem(0, ssr_sizeof(1));
                ns->fl32 |= 0x10;
                ns->module = Module;
                ns->cls = 1;
                SYM_WPANEWSSR(sym) = ns;
                if (Key == 0) {
                    Nerrors++;
                    fatal(0x37);
                }
                ns->key = Key++;
                ns->size = 4;
                ns->attr = (ns->attr & 0xfffe7fe3) | 0x4003;
            }
            newsym = SymMakeUserVar(SYM_WPANEWSSR(sym));
            newsym->fl7 |= 0x20;
            ty = (TY)(newsym->size | 0x2000);
            newsym->killedBy = (struct HSHKILL*)sym;
            newsym->ty = ty;
            leaf = TupAlloc(TK_SYM);
            leaf->u.h.opcode = OPLOCAL;
            leaf->u.h.type = ty;
            leaf->u.sym.u.sym = newsym;
            TupReplaceSrc(t, cur, leaf);
        }
    }
}

// 10bfe630: give every tracked symbol an initial definition at the entry (OPSIDEEFFECT with the symbol as its
// destination, or an OPASSIGN of the initializer value of a read-only one), mark candidate symbols (SYM+0x40 bit 4)
// and make every call an implicit definition / use of the globals it may modify / reference
// The original inlines TupAlloc here (TupSizeFreeList fast path + getmem slow path).
static __forceinline TUPLE* WpaTdTupAllocSz(unsigned char kind, unsigned size)
{
    TUPLE* t = TupSizeFreeList[size];
    if (t) {
        TupSizeFreeList[size] = t->u.h.next;
    } else if (size + 4 > 0x40 || (t = TupSizeFreeList[size + 4]) == 0) {
        t = (TUPLE*)getmem(0, size);
        t->u.h.kind = kind;
        return t;
    } else {
        TupSizeFreeList[size + 4] = t->u.h.next;
    }
    memset(t, 0, size);
    t->u.h.kind = kind;
    return t;
}
void __fastcall WpaTDPrepareSSA(FUNC* f, BESYMLIST* list)
{
    BLOCK* b = (BLOCK*)f->fg->g.first;
    TUPLE* entry;
    TUPLE* t;
    BESYMLIST* n;

    for (entry = b->first; entry != 0 && entry->u.h.kind != TK_ENTRY; entry = entry->u.h.next)
        ;
    for (n = list; n != 0; n = n->next) {
        SYM* s = n->sym;
        TUPLE* init;
        if (!(s->fl7 & 0x80) || (init = GoptFindCopyInitValue(f, s, s->ty, 0)) == 0) {
            TUPLE* ins = WpaTdTupAllocSz(TK_EHINSTR, 0x34);
            TUPLE* leaf;
            ins->u.h.iflags |= 1;
            ins->u.h.opcode = OPSIDEEFFECT;
            ins->u.h.type = s->ty;
            ins->u.ins.line = (u16)LineOffset;
            leaf = WpaTdTupAllocSz(TK_SYM, 0x20);
            leaf->u.h.opcode = SymExtractOpcode[s->kind];
            leaf->u.h.type = s->ty;
            leaf->u.sym.u.sym = s;
            TupAppendDst(ins, leaf);
            TupInsertAfter(entry, ins);
            ins->u.instr.dst->u.leaf.lflags2 |= LF2_IMPLICIT;
        } else {
            TUPLE* leaf = WpaTdTupAllocSz(TK_SYM, 0x20);
            leaf->u.h.opcode = SymExtractOpcode[s->kind];
            leaf->u.h.type = s->ty;
            leaf->u.sym.u.sym = s;
            TupMakeUnary(OPASSIGN, s->ty, leaf, init, TupInsertAfter, entry);
        }
    }
    for (t = b->first; t != 0; t = t->u.h.next) {
        int pass;
        if (!(t->u.h.iflags & 1))
            continue;
        for (pass = 0; pass < 2; pass++) {
            TUPLE* l = pass == 0 ? t->u.instr.dst : t->u.instr.src;
            for (; l != 0; l = l->u.h.next) {
                SYM* sym;
                SYM* base;
                SSR* ssr;
                if (l->u.h.kind != TK_SYM)
                    continue;
                sym = l->u.sym.u.sym;
                if (SYM_WPAFLAGS(sym) & 4)
                    continue;
                base = sym->base;
                if (base->equivNext != 0)
                    continue;
                ssr = base->ssr;
                if (!((ssr != 0 && WpaSsrIsGlobal(ssr)) ||
                      (sym->kind == SK_TMP || sym->kind == SK_AUTO || sym->kind == SK_PARAM || sym->kind == SK_TA)))
                    continue;
                if (l->u.leaf.lflags & LF_VOLATILE)
                    continue;
                if (ssr == 0 || !WpaSsrIsGlobal(ssr)) {
                    if (sym->kind == SK_TMP || sym->kind == SK_AUTO || sym->kind == SK_PARAM || sym->kind == SK_TA) {
                        if (!(sym->fl5 & 2) || !(sym->fl6 & 0x80))
                            SYM_WPAFLAGS(sym) |= 4;
                    }
                } else if (ssr->cls == 1 && (ssr->attr & 0x1e0) != 0x40 && (ssr->flags & 0x2000) == 0) {
                    SYM_WPAFLAGS(sym) |= 4;
                }
            }
        }
        if (t->u.h.opcode == OPCALL) {
            for (n = list; n != 0; n = n->next) {
                SYM* s = n->sym;
                SSR* ssr = s->base->ssr;
                CGNODE* cg;
                SBV* tree;
                int mayMod, mayRef;
                if (ssr == 0 || !WpaSsrIsGlobal(ssr))
                    continue;
                // may the callee modify the global?
                cg = WpaChkCallCG(t);
                mayMod = -1;
                if (cg != 0) {
                    tree = CG_WRITETREE(cg);
                    if (tree == 0)
                        mayMod = 1;
                    else if (SbvTestBitCInl(tree, ssr->key))
                        mayMod = 1;
                    else if (!CG_UNKNOWNEFFECT(cg))
                        mayMod = 0;
                }
                if (mayMod < 0) {
                    SBV* cons = WpaModConservativeSummarySideEffect->bv;
                    mayMod = (cons == 0 || SbvTestBitCInl(cons, ssr->key)) ? 1 : 0;
                }
                if (mayMod) {
                    TUPLE* leaf = WpaTdTupAllocSz(TK_SYM, 0x20);
                    leaf->u.h.opcode = SymExtractOpcode[s->kind];
                    leaf->u.h.type = s->ty;
                    leaf->u.sym.u.sym = s;
                    TupAppendDst(t, leaf);
                    leaf->u.leaf.lflags2 |= LF2_IMPLICIT;
                }
                // may it reference it?
                cg = WpaChkCallCG(t);
                mayRef = -1;
                if (cg != 0) {
                    tree = CG_READTREE(cg);
                    if (tree == 0)
                        mayRef = 1;
                    else if (SbvTestBitCInl(tree, ssr->key))
                        mayRef = 1;
                    else if (!CG_UNKNOWNEFFECT(cg))
                        mayRef = 0;
                }
                if (mayRef < 0) {
                    SBV* cons = WpaRefConservativeSummarySideEffect->bv;
                    mayRef = (cons == 0 || SbvTestBitCInl(cons, ssr->key)) ? 1 : 0;
                }
                if (mayRef) {
                    TUPLE* leaf = WpaTdTupAllocSz(TK_SYM, 0x20);
                    leaf->u.h.opcode = SymExtractOpcode[s->kind];
                    leaf->u.h.type = s->ty;
                    leaf->u.sym.u.sym = s;
                    TupAppendSrc(t, leaf);
                    leaf->u.leaf.lflags2 |= LF2_IMPLICIT;
                }
            }
        }
    }
}

// 10bfed00: walk the SSA form: gather the restrict facts (definitions and uses), the constants and ranges of
// every SSA name, and fold constants into their uses until nothing changes
void __fastcall WpaTDCollectSSABasedInfo(FUNC* f, int doDefUse, int doConst, int doRange)
{
    int changed = 0;
    GRNODE* g;
    TUPLE* t;

    if (doConst != 0)
        WpaConstInfoTab = (WPACONSTINFO*)getmem(7, (ssaDefOrdinal + 1) * 0x10);
    if (doRange != 0)
        WpaTDPrepareFuncForRangePropAnalysis(f);
    for (g = f->fg->g.first; g != 0; g = g->next) {
        BLOCK* blk = (BLOCK*)g;
        for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
            if (!(t->u.h.iflags & 1))
                continue;
            if (doDefUse != 0) {
                WpaTDProcessDefinitions(t);
                WpaTDProcessUses(f, t);
            }
            if (doConst != 0 && PogoMasterFlag != 1) {
                if (WpaAnalyzeConstInfo(t, 0, !((f->flags >> 8) & 1)) != 0) {
                    u32 n = LEAF_SSAN(t->u.instr.dst);
                    u8 kind = WpaConstInfoTab[n].kind;
                    if (kind == 1 || kind == 2)
                        WpaSSAConstPropOptOnFly(n);
                    changed = 1;
                }
            }
        }
    }
    if (f->loops != 0) {
        int again = changed;
        while (again) {
            changed = 0;
            for (g = f->fg->g.first; g != 0; g = g->next) {
                BLOCK* blk = (BLOCK*)g;
                for (t = blk->first->u.h.next; t != blk->end; t = t->u.h.next) {
                    if (!(t->u.h.iflags & 1))
                        continue;
                    if (WpaAnalyzeConstInfo(t, 0, !((f->flags >> 8) & 1)) != 0) {
                        u32 n = LEAF_SSAN(t->u.instr.dst);
                        u8 kind = WpaConstInfoTab[n].kind;
                        if (kind == 1 || kind == 2)
                            WpaSSAConstPropOptOnFly(n);
                        changed = 1;
                    }
                }
            }
            again = changed;
        }
    }
}

// 10bfeee0: the value ranges the call graph recorded for the formals, indexed by the formal's SSA name
void __fastcall WpaTDPrepareFuncForRangePropAnalysis(FUNC* f)
{
    struct WPARANGEDESC** tab = (struct WPARANGEDESC**)getmem(7, ssaDefOrdinal * 4 + 4);
    CGNODE* cg = f->entry->cg;
    WPARANGEPARAMINFO* info;

    WpaSSARangeTab = tab;
    if ((info = CG_RANGEPARAM(cg)) != 0 && info->pos != 0 &&
        (f->entry == 0 || cg == 0 || (cg->wpa70 & 3) == 0)) {
        TUPLE* formal;
        u32 pos = (f->retSym != 0) ? 1 : 0;
        for (formal = (TUPLE*)WpaTdFindEntry(f)->u.ins.x24.formals; formal != 0; formal = formal->u.h.next) {
            pos++;
            if ((TKBIT(formal) & WPA_REGSYMKINDS) && LEAF_SSAN(formal) != 0) {
                int i = 0;
                while (info[i].pos != 0 && info[i].pos != pos)
                    i++;
                tab[LEAF_SSAN(formal)] = info[i].list;
            }
        }
    }
}

// 10bfefb0: a definition of a symbol that is not a plain assignment of a safe value makes it not restrict
void __fastcall WpaTDProcessDefinitions(TUPLE* t)
{
    TUPLE* l;
    switch (t->u.h.opcode) {
    case OPPUSHSTATE: {
        TUPLE* p;
        for (p = WPA_PUSHSTATE_BODY(t); p != 0; p = p->u.h.next) {
            if (!(p->u.h.iflags & 1))
                continue;
            for (l = p->u.instr.dst; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM && WpaSymCanBeRestrict(l->u.sym.u.sym) &&
                    !(l->u.leaf.lflags & LF_VOLATILE)) {
                    SSR* ssr = l->u.sym.u.sym->base->ssr;
                    if (ssr != 0) {
                        int isglob;
                        if (Ltcg == 0)
                            isglob = symtablook(Symtab0, ssr->key);
                        else
                            isglob = ssr->key >= (u32)LtcgMods;
                        if (isglob)
                            continue;
                    }
                    WpaTdKillSsr(l->u.sym.u.sym->base->ssr);
                }
            }
        }
        break;
    }
    case OPASSIGN:
    case OPPAREN:
        l = t->u.instr.dst;
        if (l->u.h.kind == TK_SYM && WpaSymCanBeRestrict(l->u.sym.u.sym) && !(l->u.leaf.lflags & LF_VOLATILE) &&
            !WpaSymIsGlobal(l->u.sym.u.sym) && !WpaTDIsAssignedSafeValueOnly(t, 0)) {
            WpaSetSymNoRestrict(l->u.sym.u.sym);
            return;
        }
        break;
    default:
        for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
            if (!(l->u.leaf.lflags2 & LF2_IMPLICIT) && l->u.h.kind == TK_SYM &&
                WpaSymCanBeRestrict(l->u.sym.u.sym) && !(l->u.leaf.lflags & LF_VOLATILE)) {
                SSR* ssr = l->u.sym.u.sym->base->ssr;
                if (ssr != 0) {
                    int isglob;
                    if (Ltcg == 0)
                        isglob = symtablook(Symtab0, ssr->key);
                    else
                        isglob = ssr->key >= (u32)LtcgMods;
                    if (isglob)
                        continue;
                }
                WpaTdKillSsr(l->u.sym.u.sym->base->ssr);
            }
        }
        break;
    case OPPHI:
    case OPASM:
    case OPSIDEEFFECT:
        break;
    }
}

// 10bff1a0: a use of a restrict candidate that is not in a restrict-safe context makes it not restrict
void __fastcall WpaTDProcessUses(FUNC* f, TUPLE* t)
{
    TUPLE* l;
    int safe;
    int safeKnown;

    WpaTDCheckVolatileMemRefBase(t);
    switch (t->u.h.opcode) {
    case OPPUSHSTATE: {
        TUPLE* p;
        for (p = WPA_PUSHSTATE_BODY(t); p != 0; p = p->u.h.next) {
            if (!(p->u.h.iflags & 1))
                continue;
            for (l = p->u.instr.src; l != 0; l = l->u.h.next) {
                if (l->u.h.kind == TK_SYM && WpaSymCanBeRestrict(l->u.sym.u.sym) &&
                    !(l->u.leaf.lflags & LF_VOLATILE) && !WpaSymIsGlobal(l->u.sym.u.sym))
                    WpaTdKillSsr(l->u.sym.u.sym->base->ssr);
            }
        }
        break;
    }
    case OPRET:
        l = t->u.instr.src;
        if (l == 0)
            return;
        if (!WpaTupCanBeRestrictSym(l))
            return;
        if (l->u.sym.u.sym->kind != SK_PARAM && l->u.sym.u.sym->kind != SK_TA)
            return;
        if (WpaIsRestrictByDesignParam(f, l->u.sym.u.sym) == 0)
            WpaSetSymNoRestrict(l->u.sym.u.sym);
        break;
    case OPARG:
        l = t->u.instr.src;
        if (!WpaTupCanBeRestrictSym(l))
            return;
        if (WpaSymIsGlobal(l->u.sym.u.sym))
            return;
        if (WpaTDOpargIsRestrict(t) == 0)
            WpaSetSymNoRestrict(l->u.sym.u.sym);
        break;
    default:
        safeKnown = 0;
        safe = 1;
        for (l = t->u.instr.src; l != 0; l = l->u.h.next) {
            if (!(l->u.leaf.lflags2 & LF2_IMPLICIT) && l->u.h.kind == TK_SYM &&
                WpaSymCanBeRestrict(l->u.sym.u.sym) && !(l->u.leaf.lflags & LF_VOLATILE)) {
                SSR* ssr = l->u.sym.u.sym->base->ssr;
                if (ssr != 0) {
                    int isglob;
                    if (Ltcg == 0)
                        isglob = symtablook(Symtab0, ssr->key);
                    else
                        isglob = ssr->key >= (u32)LtcgMods;
                    if (isglob)
                        continue;
                }
                // the original re-tests lflags after the (inlined) global test, and kills a volatile
                // candidate there; the first test makes this unreachable, but the bytes are emitted
                if (l->u.leaf.lflags & LF_VOLATILE) {
                    SSR* ssr2 = l->u.sym.u.sym->base->ssr;
                    if (ssr2->cls == 1)
                        ssr2->attr |= SSRATTR_NOTRESTRICT;
                }
                if (!(l->u.leaf.lflags & LF_ADDRCOMP)) {
                    if (!safeKnown) {
                        safe = WpaTDTupUsedInRestrictSafeContextOnly(t, 0, 1, 0);
                        safeKnown = 1;
                    }
                    if (safe == 0)
                        WpaTdKillSsr(l->u.sym.u.sym->base->ssr);
                }
            }
        }
        break;
    case OPPHI:
    case OPCMP:
    case OPASM:
    case OPSIDEEFFECT:
        break;
    }
}

// 10bff3f0: the destination of an OPARG is passed to a restrict (or no-alias) parameter
int __fastcall WpaTDOpargIsRestrict(TUPLE* t)
{
    TUPLE* d = t->u.instr.dst;
    TUPLE* user;
    TUPLE* use;
    int pos;

    if ((TKBIT(d) & 6) && d->u.sym.u.sym->def != 0 &&
        (user = TupFindUseSym(t, d->u.sym.u.sym, &use)) != 0) {
        pos = WpaGetActualParamPos(user, use);
        if (WpaTupIsNoAliasIntrinsicCall(user, pos))
            return 1;
        if (user->u.h.kind == TK_CALL) {
            if (WpaTupIsNoAliasCall(user) && WpaTDInstrHasNoAlivePtrResults(user))
                return 1;
            if (WpaCallParamIsAlmostRestrict(user, pos))
                return 1;
        }
    }
    return 0;
}

// 10bff470: the value assigned by t (an OPASSIGN / OPPAREN / OPRET / call) is built only from safe values
// (zero, addresses of locals, other safe assignments), depth-limited
int __fastcall WpaTDIsAssignedSafeValueOnly(TUPLE* t, int depth)
{
    TUPLE* s;
    switch (t->u.h.opcode) {
    case OPASSIGN:
    case OPPAREN:
        s = t->u.instr.src;
        if (s->u.h.kind == TK_ICONST && s->u.icon.value == 0)
            return 1;
        if (((TKBIT(s) & 6) && s->u.sym.u.sym->kind == SK_TMP && s->u.sym.u.sym->def == 0) ||
            ((TKBIT(s) & 6) && s->u.sym.u.sym->def != 0)) {
            TUPLE* d = LEAF_SSADEF(s);
            if (d != 0 && (SSA_WORD(d) & 3) == 2 && LEAF_SSADEF(d) != 0 && !(d->u.leaf.lflags2 & LF2_IMPLICIT) &&
                depth + 1 != 10 && WpaTDIsAssignedSafeValueOnly(LEAF_SSADEF(d), depth + 1) != 0)
                return 1;
        }
        break;
    case OPPHI:
        for (s = t->u.instr.src; s != 0; s = s->u.h.next) {
            TUPLE* d = LEAF_SSADEF(s);
            if (d == 0)
                return 0;
            if ((SSA_WORD(d) & 3) != 2)
                return 0;
            if (LEAF_SSADEF(d) == 0)
                return 0;
            if (d->u.leaf.lflags2 & LF2_IMPLICIT)
                return 0;
            if (depth + 1 == 10)
                return 0;
            if (WpaTDIsAssignedSafeValueOnly(LEAF_SSADEF(d), depth + 1) == 0)
                return 0;
        }
        return 1;
    case OPCALL:
    case OPINTRINSIC:
        return WpaTupIsRestrictCall(t);
    }
    return 0;
}

// 10bff5b0: a volatile memory reference makes the address expression of its base not restrict
void __fastcall WpaTDCheckVolatileMemRefBase(TUPLE* t)
{
    TUPLE* l = t->u.instr.src;
    int doneSrc = 0;

    while (l != 0 || (doneSrc++ == 0 && (l = t->u.instr.dst) != 0)) {
        if (l->u.h.kind == TK_INDIR && (l->u.leaf.lflags & LF_VOLATILE))
            WpaTDSetNotRestrictAddrExprChain(t, l->u.mem.base);
        l = l->u.h.next;
    }
}

// 10bff5f0: follow the address expression of leaf l back through its SSA definitions (copies, adds, return
// values); the restrict candidate it ends in becomes not restrict
void __fastcall WpaTDSetNotRestrictAddrExprChain(TUPLE* instr, TUPLE* l)
{
    if (l == 0)
        return;
    for (;;) {
        unsigned char kind = (unsigned char)l->u.h.kind;
        TUPLE* d;
        TUPLE* i;
        if (kind == TK_SYM) {
            SYM* sym = l->u.sym.u.sym;
            if (WpaSymCanBeRestrict(sym) && !(l->u.leaf.lflags & LF_VOLATILE)) {
                SSR* ssr = sym->base->ssr;
                if (ssr->cls == 1)
                    ssr->attr |= SSRATTR_NOTRESTRICT;
                return;
            }
        }
        if (!((1u << kind) & 6 && l->u.sym.u.sym->kind == SK_TMP && l->u.sym.u.sym->def == 0)) {
            if (((1u << kind) & 6) == 0)
                return;
            if (l->u.sym.u.sym->def == 0)
                return;
        }
        d = LEAF_SSADEF(l);
        if (d == 0)
            return;
        if ((SSA_WORD(d) & 3) != 2)
            return;
        i = LEAF_SSADEF(d);
        if (i == 0)
            return;
        if (i->u.h.opcode == OPPHI) {
            TUPLE* s;
            for (s = i->u.instr.src; s != 0; s = s->u.h.next)
                WpaTDSetNotRestrictAddrExprChain(instr, s);
            return;
        }
        if (i->u.h.opcode <= OPADD - 1 || i->u.h.opcode > OPSUB)
            return;
        WpaTDSetNotRestrictAddrExprChain(instr, i->u.instr.src);
        l = i->u.instr.src->u.h.next;
        if (l == 0)
            return;
    }
}

// 10bff6d0: every use of the value defined by t is a restrict-safe context (compare, restrict argument, a
// further copy / add chain), depth-limited; allowCopy / afterAdd track what the chain so far allows
int __fastcall WpaTDTupUsedInRestrictSafeContextOnly(TUPLE* t, int depth, int allowCopy, int afterAdd)
{
    for (;;) {
        TUPLE* d;
        SSAUSEVEC* vec;
        u32 i;
        int next = 0;

        if (depth == 10)
            return 0;
        d = t->u.instr.dst;
        if (t->u.h.opcode == OPCMP)
            return 1;
        if (!(d != 0 && d->u.h.next == 0 && (TKBIT(d) & WPA_REGSYMKINDS) && LEAF_SSAN(d) != 0))
            return 0;
        vec = &SsaUseVector[LEAF_SSAN(d)];
        for (i = 0; ; i++) {
            TUPLE* leaf;
            TUPLE* ins;
            int a, b;
            if (i >= (u32)vec->count)
                return 1;
            leaf = *vec->uses[i].slot;
            ins = vec->uses[i].instr;
            if (leaf->u.leaf.lflags & LF_ADDRCOMP)
                continue;
            switch (ins->u.h.opcode) {
            case OPARG:
                if (afterAdd != 0)
                    return 0;
                return WpaTDOpargIsRestrict(ins);
            default:
                return 0;
            case OPASSIGN:
                if (allowCopy == 0)
                    return 0;
                if (WpaTDSingleUsedSSADst(ins->u.instr.dst) == 0)
                    return 0;
                t = ins;
                depth++;
                next = 1;
                break;
            case OPPHI:
                if (leaf->u.sym.u.sym->base->ssr != 0)
                    return 0;
                a = allowCopy;
                b = afterAdd;
                goto recurse;
            case OPADD:
            case OPSUB:
                a = 0;
                b = 1;
            recurse:
                if (WpaTDTupUsedInRestrictSafeContextOnly(ins, depth + 1, a, b) == 0)
                    return 0;
                break;
            case OPCMP:
                break;
            }
            if (next)
                break;
        }
    }
}

// 10bff830: the SSA name defined by leaf d has exactly one use
// 10bff830: the SSA name defined by leaf d has exactly one use
int __fastcall WpaTDSingleUsedSSADst(TUPLE* d)
{
    if (d != 0 && d->u.h.next == 0 && (TKBIT(d) & WPA_REGSYMKINDS) && LEAF_SSAN(d) != 0)
        return SsaUseVector[LEAF_SSAN(d)].count == 1;
    return 0;
}

// 10bff870: none of the destinations of the call is a live pointer result (a temp pointer with uses)
int __fastcall WpaTDInstrHasNoAlivePtrResults(TUPLE* t)
{
    TUPLE* l;
    for (l = t->u.instr.dst; l != 0; l = l->u.h.next) {
        if (!(l->u.leaf.lflags2 & LF2_IMPLICIT) &&
            ((TKBIT(l) & 6) == 0 || l->u.sym.u.sym->kind != SK_TMP ||
             ((l->u.sym.u.sym->fl7 & 0x20) && (LEAF_SSAN(l) == 0 || SsaUseVector[LEAF_SSAN(l)].count != 0))))
            return 0;
    }
    return 1;
}

// 10bff8d0: SSA name n has a known constant: substitute it into every use that is a plain instruction, and
// fold the instruction (the result becomes the new definition of its destination)
void __fastcall WpaSSAConstPropOptOnFly(unsigned int n)
{
    u32 i = 0;
    SSAUSEVEC* vec = &SsaUseVector[n];

    if (vec->count == 0)
        return;
    do {
        TUPLE** slot = vec->uses[i].slot;
        TUPLE* leaf = *slot;
        TUPLE* ins = vec->uses[i].instr;
        WPACONSTINFO* ci;
        if (!(leaf->u.leaf.lflags & LF_ADDRCOMP) &&
            WPA_ISFLOAT(leaf->u.h.type) == WPA_ISFLOAT(ins->u.h.type) &&
            ins->u.h.kind == TK_INSTR && ins->u.h.opcode != OPPHI && ins->u.h.opcode != OPCMP &&
            ins->u.h.opcode != OPCALL) {
            TUPLE* c;
            TUPLE* s;
            TUPLE* odst;
            TUPLE* tmp;
            TUPLE* nd;
            SYM* tsym;
            int clearedDef = 0;
            TY ty;

            SsaRemoveAllUses(ins);
            ci = &WpaConstInfoTab[n];
            if (ci->kind == 1) {
                c = TupAlloc(TK_ICONST);
                c->u.h.opcode = OPICONST;
                c->u.h.type = leaf->u.h.type;
                c->u.icon.value = TupFixIval(ci->v.ival, leaf->u.h.type);
            } else {
                c = TupAlloc(TK_FCONST);
                c->u.h.opcode = OPFCONST;
                c->u.h.type = leaf->u.h.type;
                c->u.fcon.value[0] = ci->v.fval[0];
                c->u.fcon.value[1] = ci->v.fval[1];
                c->u.fcon.value[2] = ci->v.fval[2];
            }
            TupReplaceSrc(ins, leaf, c);
            for (s = ins->u.instr.src; s != 0; s = s->u.h.next)
                if (s->u.h.kind != TK_ICONST && s->u.h.kind != TK_FCONST)
                    goto addUses;
            // every source is a constant now: fold the instruction through OptExpr with a fresh temp as destination
            if ((TKBIT(ins->u.instr.dst) & 6) && ins->u.instr.dst->u.sym.u.sym->def != 0) {
                ins->u.instr.dst->u.sym.u.sym->def = 0;
                clearedDef = 1;
            }
            ty = ins->u.instr.dst->u.h.type;
            tsym = SymMakeTmpReg(ty);
            tmp = TupAlloc(TK_REG);
            tmp->u.reg.sym = tsym;
            tmp->u.reg.reg = tsym;
            tmp->u.h.opcode = OPREG;
            tmp->u.h.type = ty;
            TupAppendDst(ins, tmp);
            {
                SYM* sym = tmp->u.reg.sym;
                SYM* m = sym->base;
                if (m->equivNext == 0) {
                    sym->def = ins;
                } else {
                    for (; m != 0; m = m->equivNext) {
                        if (m == sym)
                            m->def = ins;
                        else if (m->offset < sym->size + sym->offset && sym->offset < m->size + m->offset)
                            m->def = ins;
                    }
                }
            }
            odst = ins->u.instr.dst;
            TupUnlinkDst(ins, odst);
            SsaFormIsValid = 0;
            ins = OptExpr(ins);
            for (s = ins->u.instr.src; s != 0; s = s->u.h.next)
                LEAF_SSADEF(s) = 0;
            TupAppendDst(ins, odst);
            nd = ins->u.instr.dst;
            ins->u.instr.dst = nd->u.h.next;
            if (TKBIT(nd) & 0x60) {
                TUPLE* r = nd->u.mem.base;
                if (r != 0) {
                    r->u.leaf.lflags &= ~LF_ADDRCOMP;
                    if (!(nd->u.leaf.lflags2 & 0x20))
                        TupRemoveSrc(ins, r);
                    else
                        TupFree(r);
                    nd->u.mem.base = 0;
                }
                r = nd->u.mem.index;
                if (r != 0) {
                    r->u.leaf.lflags &= ~LF_ADDRCOMP;
                    if (!(nd->u.leaf.lflags2 & 0x20))
                        TupRemoveSrc(ins, r);
                    else
                        TupFree(r);
                    nd->u.mem.index = 0;
                }
            }
            TupFree(nd);
            LEAF_SSADEF(odst) = ins;
            if (clearedDef)
                ins->u.instr.dst->u.sym.u.sym->def = ins;
            SsaFormIsValid = 1;
addUses:
            SsaAddAllUses(ins);
            vec = &SsaUseVector[n];
        }
        if (vec->uses[i].slot == slot)
            i++;
    } while (i < (u32)vec->count);
}

// 10bffc00: at a call to a function whose body we have: which actual arguments are restrict. The callee's restrict
// bit vector keeps a bit only while every call site passes a restrict-safe, unaliased pointer there
void __fastcall WpaCollectCallRestrictParamInfo(TUPLE* call)
{
    SSR_FUNC* e;
    TUPLE* tg = call->u.instr.src;
    u8 pos = 1;
    SYMLIST* seenOnce = 0;
    SYMLIST* seenTwice = 0;

    if (tg->u.h.kind == TK_CODEADDR) {
        e = (SSR_FUNC*)tg->u.sym.u.ssr;
    } else {
        if (!(TKBIT(tg) & 0x1e))
            return;
        e = (SSR_FUNC*)tg->u.sym.u.sym->base->ssr;
        if (e == 0)
            return;
        if (!(e->attr & 0x400))
            return;
    }
    if (e != 0 && Ltcg != 0 && e->cls == 4 && (e->attr & 0x4000) != 0 && (e->flags & 0x2400) == 0) {
        SSR_FUNC* e2 = e;
        if (PogoMasterFlag == 1 && (SSR_FLAGSB0(e) & 0x400))
            e2 = SSR_ORIGENTRY(e);
        if ((e2->flags & 0x2440) == 0) {
            CGNODE* cg = e->cg;
            if (WpaEntryAlmostRestrictParamInfo((SSR*)e) != 0) {
                SBV* restr = WpaEntryRestrictParamInfo((SSR*)e);
                u8 fresh = (restr == 0);
                TUPLE* a;
                if (fresh) {
                    restr = SbvCreate(4);
                    CG_RESTRICT(cg) = restr;
                }
                for (a = call->u.instr.src->u.h.next; a != 0; a = a->u.h.next) {
                    TUPLE* d;
                    if ((TKBIT(a) & 6) && (d = a->u.sym.u.sym->def) != 0 &&
                        (d->u.h.opcode == OPARG || d->u.h.opcode == OPMBARG) &&
                        d->u.instr.src->u.h.kind == TK_SYM) {
                        SYM* sym = d->u.instr.src->u.sym.u.sym;
                        SYM* base = sym->base;
                        if (((base->ssr != 0 && (base->fl7 & 0x20) && base->ssr->cls == 1 &&
                              (base->ssr->attr & 0x2000)) ||
                             (WpaSymCanBeRestrict(sym) && !(base->ssr->attr & SSRATTR_NOTRESTRICT))) &&
                            !WpaSymIsListMember((BESYMLIST*)seenTwice, sym)) {
                            if (!WpaSymIsListMember((BESYMLIST*)seenOnce, sym))
                                seenOnce = WpaAddSymbolToList(seenOnce, base->ssr, 7);
                            else
                                seenTwice = WpaAddSymbolToList(seenTwice, base->ssr, 7);
                        }
                    }
                }
                for (a = call->u.instr.src->u.h.next; a != 0; a = a->u.h.next) {
                    TUPLE* d;
                    if ((TKBIT(a) & 6) && (d = a->u.sym.u.sym->def) != 0) {
                        if (d->u.h.opcode == OPARG) {
                            TUPLE* src0 = d->u.instr.src;
                            if (src0->u.h.kind == TK_SYM && SbvTestBit(restr, pos)) {
                                SYM* sym = src0->u.sym.u.sym;
                                SYM* base = sym->base;
                                if (((base->ssr != 0 && (base->fl7 & 0x20) && base->ssr->cls == 1 &&
                                      (base->ssr->attr & 0x2000)) ||
                                     (WpaSymCanBeRestrict(sym) && !(base->ssr->attr & SSRATTR_NOTRESTRICT))) &&
                                    !WpaSymIsListMember((BESYMLIST*)seenTwice, sym)) {
                                    if (!WpaSymIsGlobal(sym) ||
                                        (!WpaCallAccessUnaliasedGlobal(call, WpaModConservativeSummarySideEffect->bv, sym, 1) &&
                                         !WpaCallAccessUnaliasedGlobal(call, WpaRefConservativeSummarySideEffect->bv, sym, 0))) {
                                        if (fresh)
                                            SbvSetBit(pos, restr);
                                        pos++;
                                        continue;
                                    }
                                }
                            }
                            SbvClrBit(restr, pos);
                            pos++;
                        } else if (d->u.h.opcode == OPMBARG) {
                            pos++;
                        }
                    }
                }
            }
        }
    }
}

// 10bfff10: at a call: the value range of each actual argument is intersected into the callee's recorded range
void __fastcall WpaCollectCallRangeParamInfo(TUPLE* call)
{
    TUPLE* tg;
    SSR_FUNC* e;

    if (PogoMasterFlag == 1)
        return;
    tg = call->u.instr.src;
    if (tg->u.h.kind == TK_CODEADDR) {
        e = (SSR_FUNC*)tg->u.sym.u.ssr;
    } else {
        if (!(TKBIT(tg) & 0x1e))
            return;
        e = (SSR_FUNC*)tg->u.sym.u.sym->base->ssr;
        if (e == 0)
            return;
        if (!(e->attr & 0x400))
            return;
    }
    if (e != 0 && Ltcg != 0 && e->cls == 4 && (e->attr & 0x4000) != 0 && (e->flags & 0x2400) == 0 &&
        MscCanReorderParams((SSR*)e) != 0) {
        int nformal = MscNumFormalParameters((SSR*)e);
        int nact = MscNumActualParameters(call);
        CGNODE* cg = e->cg;
        if (nact == nformal) {
            WPARANGEPARAMINFO* info;
            if (cg != 0 && (info = CG_RANGEPARAM(cg)) != 0 && info->pos != 0) {
                TUPLE* a;
                u8 pos = 1;
                for (a = call->u.instr.src->u.h.next; a != 0; a = a->u.h.next) {
                    TUPLE* d;
                    if ((TKBIT(a) & 6) && (d = a->u.sym.u.sym->def) != 0) {
                        if (d->u.h.opcode == OPARG) {
                            if (!WpaGetSSARangeInfo(d->u.instr.dst, WpaGetRangeParameterInfo(info, pos),
                                                    WpaConstInfoTab, WpaSSARangeTab))
                                WpaClearRangeParamInfo(pos, info);
                            pos++;
                        } else if (d->u.h.opcode == OPMBARG) {
                            pos++;
                        }
                    }
                }
            }
        } else if (cg != 0) {
            CG_RANGEPARAM(cg) = 0;
        }
    }
}

// 10c00080: at a call: the constant value of each actual argument (from SSA constant info, or the address of a
// global) is kept in the callee's table at the first call; later calls clear the entries they disagree with
void __fastcall WpaCollectCallConstParamInfo(TUPLE* call)
{
    TUPLE* tg;
    SSR_FUNC* e;
    CGNODE* cg;
    int nformal, nact;

    if (PogoMasterFlag == 1)
        return;
    tg = call->u.instr.src;
    if (tg->u.h.kind == TK_CODEADDR) {
        e = (SSR_FUNC*)tg->u.sym.u.ssr;
    } else {
        if (!(TKBIT(tg) & 0x1e))
            return;
        e = (SSR_FUNC*)tg->u.sym.u.sym->base->ssr;
        if (e == 0)
            return;
        if (!(e->attr & 0x400))
            return;
    }
    if (!(e != 0 && Ltcg != 0 && e->cls == 4 && (e->attr & 0x4000) != 0 && (e->flags & 0x2400) == 0 &&
          MscCanReorderParams((SSR*)e) != 0))
        return;
    nformal = MscNumFormalParameters((SSR*)e);
    nact = MscNumActualParameters(call);
    cg = e->cg;
    if (nact != nformal) {
        if (cg != 0)
            CG_CONSTPARAM(cg) = (CONSTPARAMINFO*)getmem(4, 0x18);
        return;
    }
    {
        CONSTPARAMINFO* tab;
        TUPLE* a;
        if (cg == 0 || (tab = CG_CONSTPARAM(cg)) == 0) {
            SBV* bv = SbvCreate(8);
            u8 pos = 0;
            u8 count = 0;
            u8 k;
            for (a = call->u.instr.src->u.h.next; a != 0; a = a->u.h.next) {
                TUPLE* d;
                if ((TKBIT(a) & 6) && (d = a->u.sym.u.sym->def) != 0) {
                    if (d->u.h.opcode == OPARG) {
                        TUPLE* dd = d->u.instr.dst;
                        int usable = 0;
                        if ((TKBIT(dd) & WPA_REGSYMKINDS) && LEAF_SSAN(dd) != 0 &&
                            WpaConstInfoTab[LEAF_SSAN(dd)].kind != 0)
                            usable = 1;
                        if (usable) {
                            count++;
                            SbvSetBit(pos, bv);
                        } else {
                            TUPLE* s0 = d->u.instr.src;
                            SYM* sym;
                            if (s0->u.h.kind == TK_SYM && (sym = s0->u.sym.u.sym) != 0 &&
                                sym->base->ssr != 0 && sym->base->equivNext == 0 && sym->ssr->cls == 1 &&
                                WpaSymIsGlobal(sym)) {
                                TY ty = sym->ty;
                                if (TY_CLASS(ty) != TYC_BLOCK && TY_CLASS(ty) != TYC_BLOCK7 &&
                                    ((ty != 0x6001 && ty != 0x6002 && ty != 0x6004 && ty != 0x6008) ||
                                     Wvm_flag != 0)) {
                                    count++;
                                    SbvSetBit(pos, bv);
                                }
                            }
                        }
                        pos++;
                        if (pos == 0xfe)
                            break;
                    } else if (d->u.h.opcode == OPMBARG) {
                        pos++;
                        if (pos == 0xfe)
                            break;
                    }
                }
            }
            tab = (CONSTPARAMINFO*)getmem(0x11, (count + 1) * 0x18);
            CG_CONSTPARAM(cg) = tab;
            if (count == 0) {
                SbvFree(bv);
                return;
            }
            pos = 0;
            k = 0;
            for (a = call->u.instr.src->u.h.next; a != 0; a = a->u.h.next) {
                if (TKBIT(a) & 6) {
                    TUPLE* d = a->u.sym.u.sym->def;
                    if (d != 0 && (d->u.h.opcode == OPARG || d->u.h.opcode == OPMBARG)) {
                        if (SbvTestBit(bv, pos)) {
                            TUPLE* dd = d->u.instr.dst;
                            if ((TKBIT(dd) & WPA_REGSYMKINDS) && LEAF_SSAN(dd) != 0 &&
                                WpaConstInfoTab[LEAF_SSAN(dd)].kind != 0) {
                                tab[k].pos = pos + 1;
                                tab[k].info = WpaConstInfoTab[LEAF_SSAN(dd)];
                            } else {
                                tab[k].pos = pos + 1;
                                tab[k].info.kind = 5;
                                tab[k].info.v.ssr = d->u.instr.src->u.sym.u.sym->ssr;
                            }
                            k++;
                            if (k == count)
                                break;
                        }
                        pos++;
                        if (pos == 0xfe)
                            break;
                    }
                }
            }
            SbvFree(bv);
        } else {
            u8 pos = 0;
            for (a = call->u.instr.src->u.h.next; a != 0; a = a->u.h.next) {
                TUPLE* d;
                u8 idx;
                if ((TKBIT(a) & 6) && (d = a->u.sym.u.sym->def) != 0) {
                    if (d->u.h.opcode == OPARG) {
                        if (WpaWpaParamIsConst(pos + 1, (SSR*)e, &idx)) {
                            TUPLE* dd = d->u.instr.dst;
                            WPACONSTINFO* ci = 0;
                            if ((TKBIT(dd) & WPA_REGSYMKINDS) && LEAF_SSAN(dd) != 0)
                                ci = &WpaConstInfoTab[LEAF_SSAN(dd)];
                            if (ci == 0 || ci->kind == 0 || tab[idx].info.kind != ci->kind) {
                                SYM* sym;
                                if (tab[idx].info.kind != 5 || d->u.instr.src->u.h.kind != TK_SYM ||
                                    (sym = d->u.instr.src->u.sym.u.sym) == 0 || sym->base->equivNext != 0 ||
                                    sym->base->ssr == 0 || !WpaSymIsGlobal(sym) ||
                                    sym->ssr != tab[idx].info.v.ssr)
                                    WpaClearConstParamInfo(idx, tab);
                            } else if (!WpaEqualConstInfo(&tab[idx].info, ci)) {
                                WpaClearConstParamInfo(idx, tab);
                            }
                        }
                        pos++;
                    } else if (d->u.h.opcode == OPMBARG) {
                        pos++;
                    }
                }
            }
        }
    }
}

// 10c00540: at a call: the constant value of each global passed implicitly (an implicit-use leaf with an SSA
// constant) is kept in the callee's table; later calls clear the entries they disagree with
void __fastcall WpaCollectCallConstGlobInfo(TUPLE* call)
{
    TUPLE* tg = call->u.instr.src;
    SSR_FUNC* e;
    CGNODE* cg;
    CONSTGLOBINFO* tab;

    if (tg->u.h.kind == TK_CODEADDR) {
        e = (SSR_FUNC*)tg->u.sym.u.ssr;
    } else {
        if (!(TKBIT(tg) & 0x1e))
            return;
        e = (SSR_FUNC*)tg->u.sym.u.sym->base->ssr;
        if (e == 0)
            return;
        if (!(e->attr & 0x400))
            return;
    }
    if (e != 0 && Ltcg != 0 && e->cls == 4 && (e->attr & 0x4000) != 0 && (e->flags & 0x2400) == 0) {
        cg = e->cg;
        if (cg == 0 || (tab = CG_CONSTGLOB(cg)) == 0) {
            TUPLE* a;
            u32 num;
            u8 count = 0;
            for (a = call->u.instr.src->u.h.next; a != 0; a = a->u.h.next) {
                if (WpaLeafIsSSAGlobArg(a, &num) && (u8)(WpaConstInfoTab[num].kind - 1) <= 3)
                    count++;
            }
            tab = (CONSTGLOBINFO*)getmem(0x11, (count + 1) * 0x18);
            CG_CONSTGLOB(cg) = tab;
            if (count != 0) {
                u8 k = 0;
                a = call->u.instr.src->u.h.next;
                if (a != 0) {
                    while (k < count) {
                        if (WpaLeafIsSSAGlobArg(a, &num) && (u8)(WpaConstInfoTab[num].kind - 1) <= 3) {
                            tab[k].ssr = a->u.sym.u.sym->ssr;
                            tab[k].info = WpaConstInfoTab[num];
                            k++;
                        }
                        a = a->u.h.next;
                        if (a == 0)
                            return;
                    }
                }
            }
        } else {
            u8 i = 0;
            while (tab[i].ssr != 0) {
                u32 num;
                if (!WpaFindSSAGlobArgInCall(call, tab[i].ssr, &num)) {
                    tab[i].info.kind = 0;
                } else if (tab[i].info.kind != 0 && !WpaEqualConstInfo(&tab[i].info, &WpaConstInfoTab[num])) {
                    tab[i].info.kind = 0;
                }
                i++;
            }
        }
    }
}

// 10c00730: leaf l is an implicit-use leaf of a global with an SSA definition; *num = its SSA name
int __fastcall WpaLeafIsSSAGlobArg(TUPLE* l, u32* num)
{
    if ((l->u.leaf.lflags2 & LF2_IMPLICIT) && l->u.h.kind == TK_SYM) {
        if (WpaSymIsGlobal(l->u.sym.u.sym) && (TKBIT(l) & WPA_REGSYMKINDS) && LEAF_SSADEF(l) != 0 &&
            LEAF_SSAN(LEAF_SSADEF(l)) != 0) {
            *num = LEAF_SSAN(LEAF_SSADEF(l));
            return 1;
        }
    }
    return 0;
}

// 10c00780: the implicit-use leaf of global ssr among the call's arguments, as its SSA name in *num
int __fastcall WpaFindSSAGlobArgInCall(TUPLE* call, SSR* ssr, u32* num)
{
    TUPLE* a;
    for (a = call->u.instr.src->u.h.next; a != 0; a = a->u.h.next) {
        if ((a->u.leaf.lflags2 & LF2_IMPLICIT) && a->u.h.kind == TK_SYM && ssr == a->u.sym.u.sym->ssr &&
            LEAF_SSADEF(a) != 0) {
            u32 n = LEAF_SSAN(LEAF_SSADEF(a));
            if (n != 0) {
                *num = n;
                return 1;
            }
        }
    }
    return 0;
}

// 10c007d0: formal parameter `from` moved to position `to` (the optimizer reordered the parameters): renumber
// the per-parameter facts of the call-graph node (constants, memory-reference alignments, ranges, restrict bits)
void __fastcall WpaShuffleParamNum(FUNC* f, int from, int to)
{
    SSR_FUNC* e = f->entry;
    CGNODE* cg = e->cg;
    SBV* restr = CG_RESTRICT(cg);

    if (to != from && PogoMasterFlag != 1 && Ltcg != 0 && NoCodeGenPass == 0 && FromInlining == 0) {
        u8* constTab = (u8*)CG_CONSTPARAM(cg);
        u8* rangeTab = (u8*)CG_RANGEPARAM(cg);
        u8* alignTab = CG_MEMREFALIGN(cg);
        u8 idx = 0;

        if (!WpaEntryIsTrackable((SSR*)e)) {
            if (constTab != 0)
                *constTab = 0;
            if (alignTab != 0)
                *alignTab = 0;
            if (rangeTab != 0)
                *rangeTab = 0;
            CG_RESTRICT(cg) = 0;
            return;
        }
        if (constTab != 0) {
            u32 k;
            if (WpaWpaParamIsConst(from, (SSR*)e, &idx)) {
                u32 *sp = (u32*)(constTab + idx * 0x18);
                u32 s0 = sp[0], s1 = sp[1], s2 = sp[2], s3 = sp[3], s4 = sp[4], s5 = sp[5];
                u8 j;
                j = idx + 1;
                while (constTab[j * 0x18] != 0) {
                    if (to < (int)constTab[j * 0x18])
                        break;
                    {
                        u32 *d = (u32*)(constTab + (j - 1) * 0x18);
                        u32 *s = (u32*)(constTab + j * 0x18);
                        d[0] = s[0]; d[1] = s[1]; d[2] = s[2];
                        d[3] = s[3]; d[4] = s[4]; d[5] = s[5];
                    }
                    j++;
                }
                if ((u8)(j - 1) != idx) {
                    u32 *dp = (u32*)(constTab + (u8)(j - 1) * 0x18);
                    dp[0] = s0; dp[1] = s1; dp[2] = s2; dp[3] = s3; dp[4] = s4; dp[5] = s5;
                }
            }
            for (k = 0; constTab[k * 0x18] != 0; k = (u8)(k + 1)) {
                u32 p = constTab[k * 0x18];
                if (from < (int)p && (int)p <= to)
                    constTab[k * 0x18] = (u8)(p - 1);
                else if (p == (u32)from)
                    constTab[k * 0x18] = (u8)to;
            }
        }
        if (alignTab != 0) {
            u8 k = 0;
            while (alignTab[k * 2] != 0) {
                u32 p = alignTab[k * 2];
                if (from < (int)p && (int)p <= to)
                    alignTab[k * 2] = (u8)(p - 1);
                else if (p == (u32)from)
                    alignTab[k * 2] = (u8)to;
                k++;
            }
        }
        if (rangeTab != 0) {
            u8 j, k = 0;
            idx = 0;
            if (WpaWpaParamHasRange(from, (SSR*)e, &idx)) {
                u32 w0 = *(u32*)(rangeTab + idx * 8);
                u32 w1 = *(u32*)(rangeTab + idx * 8 + 4);
                j = idx + 1;
                while (rangeTab[j * 8] != 0 && (int)rangeTab[j * 8] <= to) {
                    memcpy(rangeTab + (j - 1) * 8, rangeTab + j * 8, 8);
                    j++;
                }
                j--;
                if (j != idx) {
                    *(u32*)(rangeTab + j * 8) = w0;
                    *(u32*)(rangeTab + j * 8 + 4) = w1;
                }
            }
            while (rangeTab[k * 8] != 0) {
                u32 p = rangeTab[k * 8];
                if (from < (int)p && (int)p <= to)
                    rangeTab[k * 8] = (u8)(p - 1);
                else if (p == (u32)from)
                    rangeTab[k * 8] = (u8)to;
                k++;
            }
        }
        if (restr != 0) {
            SBV* nbv = SbvCreate(4);
            static SBVITER it;
            unsigned n;
            for (n = SbvNextEx(restr, &it); n != (unsigned)-1; n = SbvNextEx(0, &it)) {
                unsigned m = n;
                if ((int)n > from && (int)n <= to)
                    m = n - 1;
                else if ((int)n == from)
                    m = (unsigned)to;
                SbvSetBit(m, nbv);
            }
            CG_RESTRICT(cg) = nbv;
        }
    }
}
