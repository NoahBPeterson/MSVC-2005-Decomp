// c2.dll wpautl.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\wpautl.obj): whole-program-analysis utilities.
// Restrict / no-alias / global-constant tests on symbols and calls, the per-function parameter facts the
// bottom-up WPA pass records in the call-graph node (restrict parameters, constant parameters and globals, value
// ranges, memory-reference alignment), the "Use" functions that turn them into assignments and OPASSUME ranges at the
// top of a function, and the range-based compare folding (WpaRangeGlobopt). Functions in original address order.
// First draft: written from Ghidra's C; see wpautl.md for status.
#include "c2.h"

// ---- types: new header wpa.h (or opt.h next to the WPA prototypes) ----

IL_CHK(WPACONSTINFO, sizeof(WPACONSTINFO) == 0x10);

IL_CHK(CONSTPARAMINFO, sizeof(CONSTPARAMINFO) == 0x18);

IL_CHK(CONSTGLOBINFO, sizeof(CONSTGLOBINFO) == 0x18);

IL_CHK(WPARANGEDESC, sizeof(WPARANGEDESC) == 0x30);

IL_CHK(WPARANGEPARAMINFO, sizeof(WPARANGEPARAMINFO) == 8);

IL_CHK(PARAMMEMO, sizeof(PARAMMEMO) == 0x14);

// ---- il.h: CGNODE fields (the struct has f24[] there; packed, offsets from the 15.00 layout) [C use] ----
#define CG_CONSTPARAM(cg)    SSR_FIELD(cg, 0x24, CONSTPARAMINFO*)
#define CG_CONSTGLOB(cg)     SSR_FIELD(cg, 0x28, CONSTGLOBINFO*)
#define CG_MEMREFALIGN(cg)   SSR_FIELD(cg, 0x2c, u8*)               // pairs {pos, log2 alignment}, pos 0 ends
#define CG_RANGEPARAM(cg)    SSR_FIELD(cg, 0x30, WPARANGEPARAMINFO*)
#define CG_RESTRICT(cg)      SSR_FIELD(cg, 0x34, SBV*)              // bit n = parameter n is restrict
#define CG_ALMOSTRESTRICT(cg) SSR_FIELD(cg, 0x38, SBV*)
#define CG_READTREE(cg)      SSR_FIELD(cg, 0x50, SBV*)              // wpa[0], wpa[1]: SSR trees (SBV by SSR key)
#define CG_WRITETREE(cg)     SSR_FIELD(cg, 0x54, SBV*)
#define CG_KILLEDSAFEGLOBS(cg) SSR_FIELD(cg, 0x58, void*)           // wpa[2]
#define CG_WVMRESTRICT(cg)   SSR_FIELD(cg, 0x64, SBV*)              // wpa[5]
#define CG_UNKNOWNEFFECT(cg) ((*(u8*)&(cg)->wpa70 >> 2) & 1)        // wpa70 bit 2: unknown unaliased side effects
#define CGNODE_OF(e)         (((SSR_FUNC*)(e))->cg)
#define SSR_ORIGENTRY(e)     SSR_FIELD(e, 0xac, SSR_FUNC*)          // PGO: the original entry
#define SSR_FLAGS50(e)       (((SSR_FUNC*)(e))->flags50)
#define FUNC_RETVAR_OF(f)    (*(SYM**)((char*)(f)->retSym + 0x10))   // as interf.h FUNC_RETVAR

// ---- il.h: leaf fields used by SSA-form WPA [C use] ----
#define LEAF_SSAN(l)  ((l)->u.leaf.f0c >> 2)        // SSA name number of a register/symbol leaf (0 = none)
#define LEAF_SSADEF(l) SSR_FIELD(l, 0x10, TUPLE*)   // its SSA definition
#define WPA_ISINT(ty) ((1 << ((ty) >> 12)) & 0x1e)  // integer types: type kinds 1..4
#define WPA_ISFLOAT(ty) (((ty) & 0xf000) == 0x5000)
#define WPA_CONSTKINDS 0x380                        // leaf kinds 7, 8, 9: constants
#define WPA_REGSYMKINDS 0x66                        // leaf kinds 1, 2, 5, 6: names

// ---- c2.h: other modules' prototypes (names and signatures from tools/c2sigs.py) ----

/* ---- file-scope helpers ---- */

// The first tuple of kind TK_ENTRY (it holds the formals list at i.x24.formals)
__forceinline static TUPLE* WpaFindEntryTuple(FUNC* f)
{
    BLOCK* b = (BLOCK*)f->fg->g.first;
    TUPLE* t;
    for (t = b->first->u.h.next; t != 0 && t->u.h.kind != TK_ENTRY; t = t->u.h.next)
        ;
    return t;
}

// The first OPBLKSTART pragma after the entry tuple, else the entry tuple (where the constants are assigned)
static TUPLE* WpaFindBlkStart(TUPLE* entry)
{
    TUPLE* t;
    for (t = entry->u.h.next; t != 0 && t->u.h.kind != TK_PRAGMA; t = t->u.h.next)
        ;
    while (t != 0 && t->u.h.opcode != OPBLKSTART) {
        for (t = t->u.h.next; t != 0 && t->u.h.kind != TK_PRAGMA; t = t->u.h.next)
            ;
    }
    return t ? t : entry;
}

// The SSR of a call's target when it names one: a code address, or a symbol whose SSR is not marked dllimport
static SSR* WpaCallee(TUPLE* call)
{
    TUPLE* tg = call->u.instr.src;
    SSR* s;
    if (tg->u.h.kind == TK_CODEADDR)
        return tg->u.sym.u.ssr;
    if (!(TKBIT(tg) & 0x1e))
        return 0;
    s = tg->u.sym.u.sym->base->ssr;
    if (s == 0 || !(s->attr & 0x400))
        return 0;
    return s;
}

// A function body SSR (class 4, body read)
#define WPA_ISBODY(e) ((e) != 0 && (e)->cls == 4 && ((e)->attr & 0x4000) != 0)

// A symbol leaf for a user variable
static TUPLE* WpaMakeSymLeaf(SYM* sym)
{
    TUPLE* l = TupAlloc(TK_SYM);
    l->u.h.opcode = SymExtractOpcode[sym->kind];
    l->u.h.type = sym->ty;
    l->u.sym.u.sym = sym;
    return l;
}

static TUPLE* WpaMakeIntLeaf(TY ty, i64 v)
{
    TUPLE* l = TupAlloc(TK_ICONST);
    l->u.h.opcode = OPICONST;
    l->u.h.type = ty;
    l->u.icon.value = v;
    return l;
}

static TUPLE* WpaMakeFloatLeaf(TY ty, const u32* w)
{
    TUPLE* l = TupAlloc(TK_FCONST);
    l->u.h.opcode = OPFCONST;
    l->u.h.type = ty;
    l->u.fcon.value[0] = w[0];
    l->u.fcon.value[1] = w[1];
    l->u.fcon.value[2] = w[2];
    return l;
}

static WPACONSTINFO WpaConstOf(u8 kind, i64 v)
{
    WPACONSTINFO c;
    c.kind = kind;
    c.v.ival = v;
    return c;
}

/* forward declarations of this module's functions (the definitions below are the 14.00 shapes) */

/* ======================================================================================================== */

// 10c00b10
void __fastcall WpaMemorizeParamInfo(FUNC* f)
{
    SSR_FUNC* e = f->entry;
    SBV* restrictBv;
    CONSTPARAMINFO* constInfo;
    WPARANGEPARAMINFO* rangeInfo;
    PARAMMEMO* node = 0;
    PARAMMEMO* list = 0;
    CGNODE* cg = e->cg;

    if (PogoMasterFlag == 1 || cg == 0)
        restrictBv = 0;
    else
        restrictBv = CG_RESTRICT(cg);
    if (cg == 0) {
        constInfo = 0;
        rangeInfo = 0;
    } else {
        constInfo = CG_CONSTPARAM(cg);
        rangeInfo = CG_RANGEPARAM(cg);
    }
    if (Ltcg != 0 && (restrictBv != 0 || constInfo != 0 || rangeInfo != 0)) {
        TUPLE* entry;
        TUPLE* formal;
        u8 pos = 1;
        if (f->retSym != 0) {
            if (WpaWpaParamIsRestrict((SSR*)e, 1)) {
                node = (PARAMMEMO*)getmem(0, 0x14);
                node->flags |= 1;
                node->next = 0;
                node->ssr = (SSR*)f->retSym;
                list = node;
            }
            pos = 2;
        }
        entry = WpaFindEntryTuple(f);
        formal = (TUPLE*)entry->u.ins.x24.formals;
        if (formal != 0) {
            for (; formal != 0; formal = formal->u.h.next, pos++) {
                u8 isRestrict;
                u8 ci, ri;
                int hasConst, hasRange;
                isRestrict = WpaWpaParamIsRestrict((SSR*)f->entry, pos);
                hasConst = WpaWpaParamIsConst(pos, (SSR*)f->entry, &ci);
                hasRange = WpaWpaParamHasRange(pos, (SSR*)f->entry, &ri);
                if (isRestrict || hasConst || hasRange) {
                    node = (PARAMMEMO*)getmem(0, 0x14);
                    node->ssr = formal->u.sym.u.sym->ssr;
                    node->next = list;
                    if (isRestrict)
                        node->flags |= 1;
                    if (hasConst)
                        node->constInfo = constInfo + ci;
                    list = node;
                    if (hasRange)
                        node->rangeInfo = rangeInfo + ri;
                }
            }
            SSR_FIELD(f, 0x3c, PARAMMEMO*) = list;
            return;
        }
    }
    SSR_FIELD(f, 0x3c, PARAMMEMO*) = node;
}

// 10c00d00
int __fastcall WpaEntryIsInWPAScope(SSR* e)
{
    if (Ltcg != 0 && e != 0 && e->cls == 4 && (e->attr & 0x4000) != 0) {
        u32 seg = (e->attr >> 5) & 0xf;
        if (seg == 5 || seg == 3)
            return 1;
    }
    return 0;
}

// 10c00d40
int __fastcall WpaEntryIsTrackable(SSR* e)
{
    if (Ltcg != 0 && e != 0 && e->cls == 4 && (e->attr & 0x4000) != 0)
        return (e->flags & 0x2400) == 0;
    return 0;
}

// 10c00d70
int __fastcall WpaTupIsRestrictCall(TUPLE* t)
{
    SSR* s;
    if (t->u.h.opcode == OPINTRINSIC && t->u.intrin.intrin == 0xd8)
        return 1;
    if (t->u.h.kind != TK_CALL)
        return 0;
    s = WpaCallee(t);
    if (s != 0 && s->cls == 4 && (s->flags & 0x4000000) != 0)
        return 1;
    if (Wvm_flag != 0 && WpaIsWvmRestrictCall(t))
        return 1;
    return 0;
}

// 10c00df0
int __fastcall WpaTupIsNoAliasCall(TUPLE* t)
{
    if (t->u.h.kind == TK_CALL) {
        SSR* s = WpaCallee(t);
        if (s != 0 && s->cls == 4 && !WpaEntryIsInWPAScope(s) && (s->flags & 0x8000000) != 0)
            return 1;
    }
    return 0;
}

// 10c00e50
int __fastcall WpaSymIsGlobal(SYM* s)
{
    u32 key;
    int r;
    if (s->base->ssr == 0)
        return 0;
    key = s->base->ssr->key;
    if (Ltcg != 0) {
        r = key >= (u32)LtcgMods;
        if (r == 0)
            return r;
    } else {
        if (symtablook(Symtab0, key) == 0)
            return 0;
    }
    return 1;
}

// 10c00e90
int __fastcall WpaSymIsSafe(SYM* s)
{
    if (s->base->ssr != 0 && s->base->ssr->cls == 1 &&
        (s->base->ssr->attr & 0x1e0) != 0x40 && (s->base->ssr->flags & 0x2000) == 0)
        return 1;
    return 0;
}

// 10c00ec0: the struct-return pointer or the hidden return variable
int __fastcall WpaSymIsHiddenParam(FUNC* f, TUPLE* entry, SYM* s)
{
    if (entry == 0)
        entry = WpaFindEntryTuple(f);
    if (s->base->ssr != 0 && (SSR*)f->retSym == s->base->ssr)
        return 1;
    return EntryHasReturnUDT(WpaFindEntryTuple(f)) == s->base;
}

// 10c00f30: the constructor's `this`
int __fastcall WpaIsCtorThisParam(FUNC* f, TUPLE* entry, SYM* s)
{
    SSR_FUNC* e = f->entry;
    if (e != 0 && e->cls == 4 && (e->attr2 & 1) != 0) {
        TUPLE* first;
        if (entry == 0)
            entry = WpaFindEntryTuple(f);
        first = (TUPLE*)entry->u.ins.x24.formals;
        return first->u.sym.u.sym->base == s->base;
    }
    return 0;
}

// 10c00f80
int __fastcall WpaIsRestrictByDesignParam(FUNC* f, SYM* s)
{
    TUPLE* entry = WpaFindEntryTuple(f);
    if (Wvm_flag == 0 || !WpaIsCtorThisParam(f, entry, s))
        if (!WpaSymIsHiddenParam(f, entry, s))
            return 0;
    return 1;
}

// 10c00fd0
int __fastcall WpaSymCanBeRestrict(SYM* s)
{
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        if (s->base->ssr != 0 && (s->fl7 & 0x20) != 0 && (s->fl5 & 4) == 0 && s->base->equivNext == 0 &&
            s->base->ssr->cls == 1 && (s->base->ssr->attr & 0x1e0) != 0x40 && (s->base->ssr->flags & 0x2080) == 0 &&
            (Ltcg != 0 || s->kind == 3 || s->kind == 4 || s->kind == 5 || s->kind == 6))
            return 1;
    }
    return 0;
}

// 10c01040
int __fastcall WpaTupCanConsiderRestrictSym(TUPLE* t)
{
    if (t->u.h.kind == TK_SYM && WpaSymCanBeRestrict(t->u.sym.u.sym))
        return 1;
    return 0;
}

// 10c01060
int __fastcall WpaTupCanBeRestrictSym(TUPLE* t)
{
    if (t->u.h.kind == TK_SYM && WpaSymCanBeRestrict(t->u.sym.u.sym) && (t->u.leaf.lflags & 0x40) == 0)
        return 1;
    return 0;
}

// 10c01090
int __fastcall WpaSymIsRestrict(SYM* s, int x)
{
    if (x != 0 && s->base->base->ssr != 0 && (s->base->fl7 & 0x20) != 0) {
        SSR* ssr = s->base->ssr;
        if (ssr != 0 && ssr->cls == 1 && (ssr->attr & 0x2000) != 0)
            return 1;
    }
    if (WpaSymCanBeRestrict(s) && (s->base->ssr->attr & 0x800000) == 0)
        return 1;
    return 0;
}

// 10c010f0
void __fastcall WpaSetSymNoRestrict(SYM* s)
{
    SSR* ssr = s->base->ssr;
    if (ssr->cls == 1)
        ssr->attr |= 0x800000;
}

// 10c01110
int __fastcall WpaSymbolCanBeGlobConst(SSR* s)
{
    if (Globopt_flag != 0 && FWvmSafe == 0) {
        if (s->cls == 1 && Ltcg != 0) {
            u32 attr = s->attr;
            if ((attr & 0x1e0) != 0x40) {
                u32 flags = s->flags;
                if ((flags & 0x2000) == 0 && (flags & 0x80) != 0 && SSR_FIELD(s, 0x58, short) != 0) {
                    if (FeSymIsReadOnly(s) == 0 && (attr & 0x1c000) != 0x10000 && is_globsym(s) != 0)
                        return 1;
                }
            }
        }
        return 0;
    }
    return 0;
}

// 10c01190
int __fastcall WpaSymbolIsGlobConst(SSR* s)
{
    if (Globopt_flag != 0 && FWvmSafe == 0 && (NoCodeGenPass == 0 || WpaBUPass == 0) && Fcvtcil == 0 &&
        s != 0 && WpaSymbolCanBeGlobConst(s) && (SSR_FIELD(s, 0x3a, u8) & 1) == 0)
        return 1;
    return 0;
}

// 10c011e0: the call-graph node of the callee of a call, when it is a function in WPA scope whose actual
// parameter count matches
CGNODE* __fastcall WpaChkCallCG(TUPLE* call)
{
    SSR* s;
    if (Ltcg == 0)
        return 0;
    s = WpaCallee(call);
    if (s != 0 && s->cls == 4 && (s->attr & 0x4000) != 0) {
        u32 seg = (s->attr >> 5) & 0xf;
        if (seg == 5 || seg == 3) {
            if (NoCodeGenPass == 0) {
                if (MscNumActualParameters(call) != MscNumFormalParameters(s))
                    return 0;
            }
            return CGNODE_OF(s);
        }
    }
    return 0;
}

// the call-graph node a body SSR owns (BottomOpt, and the node is this function's own or, under PGO, its original's)
#define WPA_OWNCG(e, cg)                                                                                          \
    (BottomOpt != 0 && (e) != 0 && ((e)->attr & 0x4000) != 0 && (SSR_FLAGS50(e) & 2) != 0 &&                       \
     ((cg) = CGNODE_OF(e)) != 0 &&                                                                                \
     ((SSR_FUNC*)(e) == (cg)->entry || (PogoMasterFlag == 1 && SSR_ORIGENTRY(e) == (cg)->entry)))

// 10c01270
int __fastcall WpaGet_SS_EEIPSAFEGLOBALNOTKILLED(SSR* s)
{
    CGNODE* cg;
    if (WPA_OWNCG(s, cg))
        return CG_UNKNOWNEFFECT(cg);
    return 0;
}

// 10c012c0
void* __fastcall WpaGet_SS_EEIPKILLEDSAFEGLOBS(SSR* s)
{
    CGNODE* cg;
    if (WPA_OWNCG(s, cg))
        return CG_KILLEDSAFEGLOBS(cg);
    return 0;
}

// 10c01310
int __fastcall WpaCallAccessUnaliasedGlobal(TUPLE* call, SBV* bv, SYM* s, int isWrite)
{
    CGNODE* cg = WpaChkCallCG(call);
    if (cg != 0) {
        SBV* tree = isWrite != 0 ? CG_WRITETREE(cg) : CG_READTREE(cg);
        if (tree == 0)
            return 1;
        if (WpaSbvTestBit(tree, s->ssr->key))
            return 1;
        if (!WpaCallHasUnknownUnaliasedSideEffect(call))
            return 0;
    }
    if (bv != 0 && !WpaSbvTestBit(bv, s->ssr->key))
        return 0;
    return 1;
}

// 10c01380
int __fastcall WpaCallHasUnknownUnaliasedSideEffect(TUPLE* call)
{
    CGNODE* cg = WpaChkCallCG(call);
    if (cg != 0)
        return CG_UNKNOWNEFFECT(cg);
    return 1;
}

// 10c013a0
SBV* __fastcall WpaEntryAlmostRestrictParamInfo(SSR* e)
{
    if (Ltcg != 0 && e != 0 && e->cls == 4 && (e->attr & 0x4000) != 0) {
        u32 seg = (e->attr >> 5) & 0xf;
        if ((seg == 5 || seg == 3) && CGNODE_OF(e) != 0)
            return CG_ALMOSTRESTRICT(CGNODE_OF(e));
    }
    return 0;
}

// 10c013e0
int __fastcall WpaCallParamIsAlmostRestrict(TUPLE* call, int pos)
{
    CGNODE* cg = WpaChkCallCG(call);
    if (cg != 0 && CG_ALMOSTRESTRICT(cg) != 0) {
        if (SbvTestBit(CG_ALMOSTRESTRICT(cg), pos))
            return 1;
    }
    return 0;
}

// 10c01410: the per-function set-up the bottom-up pass and the global optimizer share. skipPogo: do not run the
// PGO annotation (the flag is saved and restored); noFlow: leave the flow graph alone
void __fastcall WpaInitialOptsAndSetup(FUNC* f, int skipPogo, int noFlow)
{
    int savedPogo;
    BLOCK* b;
    CurFunc = f;
    if (WpaBUPass != 0)
        PtInlInitialTest(f);
    if (PogoMasterFlag == 0) {
        if (skipPogo != 0) {
            savedPogo = PogoFlag;
            PogoFlag = 0;
        }
    } else {
        if (WpaBUPass != 0 && PogoMasterFlag == 2)
            PogoPrepReadDataSets(f);
        if (PogoFlag != 0 && skipPogo == 0) {
            if (noFlow == 0)
                PogoDecorateFG(f);
        } else if (skipPogo != 0) {
            savedPogo = PogoFlag;
            PogoFlag = 0;
        }
    }
    if ((f->entry->flags & 0x1000) == 0) {
        if (Wvm_flag == 0 && (f->flags & 0x140000) != 0)
            RgnCreateRegionTree(f);
    } else {
        postprocess_SEH(f);
        if (Globopt_flag != 0 && FWvmSafe == 0)
            RgnCreateRegionTree(f);
    }
    NextPasIndex = 2;
    b = (BLOCK*)f->fg->g.first;
    ItfWPASetPasIndexTupList(b->first->u.h.next);
    ComputeAddressTaken(f, b->first->u.h.next);
    if ((f->flags & 0x40000) == 0 && (f->flags & 0x500000) == 0) {
        if ((f->entry->flags & 0x1000) != 0)
            SehAddOptConstraints(f);
    } else {
        if ((f->flags & 8) != 0 && (f->flags & 0x40000) != 0 && EhSyncWalk(f, 0) != 0)
            EhSyncWalk(f, 0);
        if ((f->flags & 0x540000) != 0)
            EhStateNumbering(f);
    }
    if (PogoFlag == 2 && noFlow == 0)
        WpaSimulateWrnEmitWarnings(f);
    if (((f->entry->flags & 0x1000) != 0 || (f->flags & 0x140000) != 0) && f->regionTree != 0)
        RgnCleanupInitialEh(f);
    if (Globopt_flag != 0) {
        if (FWvmSafe == 0 && noFlow == 0) {
            WpaRemoveNoiseTuples(f);
            FgSimpleFoldCmps(f);
            if (PogoFlag == 2)
                FPogoScaleBreaksBlock = 1;
            FgBuildFlowGraph(f);
        }
        if (Globopt_flag != 0 && FWvmSafe == 0 && noFlow == 0) {
            FgDFOReorderLoopRecog(f, 0);
            if (PogoMasterFlag == 0)
                PtInlComputeBenefit(f);
        }
    }
    if (skipPogo != 0)
        PogoFlag = savedPogo;
}

// 10c01610: remove the OPBLKSTART / OPBLKEND pragmas
void __fastcall WpaRemoveNoiseTuples(FUNC* f)
{
    BLOCK* first = (BLOCK*)f->fg->g.first;
    TUPLE* end = ((BLOCK*)f->fg->g.last)->end;
    TUPLE* t = first->first->u.h.next;
    while (t != end) {
        TUPLE* next = t->u.h.next;
        if ((t->u.h.iflags & 1) == 0 && t->u.h.kind == TK_PRAGMA &&
            (t->u.h.opcode == OPBLKSTART || t->u.h.opcode == OPBLKEND)) {
            t->u.ins.prev->u.h.next = next;
            t->u.h.next->u.ins.prev = t->u.ins.prev;
            TupFree(t);
        }
        t = next;
    }
}

// 10c01670
void __fastcall WpaSimulateWrnEmitWarnings(FUNC* f)
{
    FgFreeExistingGraph(f);
    FgBuildFlowGraphMinimal(f);
    if (FgNoFatalNumberBlocks(f) != 0 && FgBlockCount < 32000u)
        WrnPrepareFlowGraph(f);
    FgFreeExistingGraph(f);
    WrnRemoveWarnPragmas(f);
}

// 10c016b0
__declspec(noinline) SBV* __fastcall WpaEntryRestrictParamInfo(SSR* e)
{
    if (PogoMasterFlag != 1 && CGNODE_OF(e) != 0)
        return CG_RESTRICT(CGNODE_OF(e));
    return 0;
}

// 10c016e0
int __fastcall WpaWpaParamIsRestrict(SSR* e, u8 pos)
{
    if (PogoMasterFlag == 1)
        return 0;
    if (Ltcg != 0 && e != 0 && e->cls == 4 && (e->attr & 0x4000) != 0 &&
        (e->flags & 0x2400) == 0) {
        CGNODE* cg = CGNODE_OF(e);
        if (cg != 0) {
            SBV* bv = CG_RESTRICT(cg);
            if (bv != 0)
                return SbvTestBit(bv, pos);
        }
    }
    return 0;
}

// 10c01730: at the top of a function, assign the constants the WPA pass proved its read globals hold
void __fastcall WpaGenConstGlobInfoUse(FUNC* f)
{
    CGNODE* cg = f->entry->cg;
    CONSTGLOBINFO* tab;
    TUPLE* entry;
    TUPLE* where;
    u8 i;
    if (cg == 0 || (tab = CG_CONSTGLOB(cg)) == 0)
        return;
    entry = WpaFindEntryTuple(f);
    {
        TUPLE* t;
        for (t = entry->u.h.next; t != 0 && t->u.h.kind != TK_PRAGMA; t = t->u.h.next)
            ;
        while (t != 0 && t->u.h.opcode != OPBLKSTART) {
            for (t = t->u.h.next; t != 0 && t->u.h.kind != TK_PRAGMA; t = t->u.h.next)
                ;
        }
        where = t ? t : entry;
    }
    for (i = 0; tab[i].ssr != 0; i++) {
        SSR* ssr = tab[i].ssr;
        SYM* sym = SymMakeUserVar(ssr);
        TY ty = sym->ty;
        TUPLE* dst = WpaMakeSymLeaf(sym);
        TUPLE* val;
        if (NoCodeGenPass != 0 && ssr->cls == 1) {
            u32 bt = ssr->attr & 0x1f;
            if (bt == 3 || bt == 4 || bt == 0xc)
                sym->fl7 |= 0x20;
        }
        switch (tab[i].info.kind) {
        case 0:
            continue;
        case 1:
            val = WpaMakeIntLeaf(ty, TupFixIval(tab[i].info.v.ival, ty));
            break;
        case 2:
            val = WpaMakeFloatLeaf(ty, tab[i].info.v.fval);
            break;
        default:
            val = TupMakeUserAddr(tab[i].info.v.ssr);
            break;
        }
        if (val != 0) {
            if (ty == val->u.h.type) {
                if (NoCodeGenPass == 0) {
                    TUPLE* a = WpaGenRangeAssume(dst, val, ty, CC_EQ);
                    TupInsertAfter(where, a);
                } else {
                    TupMakeUnary(OPASSIGN, ty, dst, val, TupInsertAfter, where);
                }
            } else if (NoCodeGenPass != 0) {
                TUPLE* cv = TupMakeTmpUnary(OPCONVERT, ty, val, TupInsertAfter, where);
                TupMakeUnary(OPASSIGN, ty, dst, cv->u.instr.dst, TupInsertAfter, cv);
            }
        }
    }
}

// 10c019c0: an OPASSUME tuple saying a == b (cc) that the optimizer may use and the code generator drops: the
// condition is built as OPASSUME { cmp; question(cmp) ? 1 : 0; OPASSUMEEXPR }
TUPLE* __fastcall WpaGenRangeAssume(TUPLE* a, TUPLE* b, unsigned short ty, unsigned char cc)
{
    TUPLE* assume = TupAlloc(TK_EHINSTR);
    TUPLE* list;
    TUPLE* cmp;
    TUPLE* zero;
    TUPLE* one;
    TUPLE* q;
    TUPLE* expr;
    TUPLE* tail;

    assume->u.h.iflags |= 1;
    assume->u.h.opcode = OPASSUME;
    assume->u.h.type = 0x1004;
    assume->u.ins.line = LineOffset;
    list = TupAlloc(TK_BLOCK);
    list->u.h.opcode = OPBLOCK;
    list->u.ins.line = 0;
    assume->u.eh.aux = list;
    cmp = TupMakeTmpCompare(OPCMP, ty, a, b, TupInsertListAfter, list);
    zero = WpaMakeIntLeaf(0x1004, 0);
    one = WpaMakeIntLeaf(0x1004, 1);
    q = TupMakeTmpQuestion(OPQUESTION, 0x1004, cmp->u.instr.dst, one, zero, cc, TupInsertListAfter, cmp);
    expr = TupAlloc(TK_EHINSTR);
    expr->u.h.iflags |= 1;
    expr->u.h.opcode = OPASSUMEEXPR;
    expr->u.h.type = 0x1004;
    expr->u.ins.line = LineOffset;
    TupAppendSrc(expr, q);
    tail = q->u.h.next;
    q->u.h.next = expr;
    expr->u.ins.prev = q;
    if (tail != 0) {
        TUPLE* p = expr->u.h.next;
        TUPLE* last = expr;
        while (p != 0) {
            last = p;
            p = p->u.h.next;
        }
        last->u.h.next = tail;
        tail->u.ins.prev = last;
    }
    return assume;
}

// 10c01ae0: the same for the globals live at entry (bv = their SSR keys)
void __fastcall WpaGenEntryPointConstGlobInfoUse(FUNC* f, SBV* bv)
{
    TUPLE* entry = WpaFindEntryTuple(f);
    TUPLE* where = WpaFindBlkStart(entry);
    unsigned k;
    for (k = SbvNext(bv); k != 0xffffffff; k = SbvNextInl(0)) {
        SSR* ssr = symtablook(Symtab0, k);
        SYM* sym = SymMakeUserVar(ssr);
        TUPLE* val;
        if (ssr->cls == 1) {
            u32 bt = ssr->attr & 0x1f;
            if (bt == 3 || bt == 4 || bt == 0xc)
                sym->fl7 |= 0x20;
        }
        val = GoptFindCopyInitValue(f, sym, sym->ty, 0);
        if (val != 0) {
            TUPLE* dst = WpaMakeSymLeaf(sym);
            TupMakeUnary(OPASSIGN, sym->ty, dst, val, TupInsertAfter, where);
        }
    }
}

// 10c01cd0: forget the constants of globals that are not in bv
void __fastcall WpaKillImplicitConstGlobs(SSR* e, SBV* bv)
{
    CGNODE* cg = CGNODE_OF(e);
    CONSTGLOBINFO* tab;
    u8 i;
    if (cg != 0 && (tab = CG_CONSTGLOB(cg)) != 0) {
        for (i = 0; tab[i].ssr != 0; i++) {
            if (tab[i].info.kind != 0 && bv != 0) {
                int present = SbvTestBit(bv, tab[i].ssr->key);
                if (present == 0)
                    tab[i].info.kind = (u8)present;
            }
        }
    }
}

// 10c01d30: drop the emptied entries of the call-graph node's constant-globals array
void __fastcall WpaCompressConstGlobInfo(CGNODE* cg)
{
    CONSTGLOBINFO* tab = CG_CONSTGLOB(cg);
    CONSTGLOBINFO* out = 0;
    u8 kept = 0, n = 0;
    if (tab == 0)
        return;
    if (tab[0].ssr != 0) {
        do {
            if (tab[n].info.kind != 0)
                kept++;
            n++;
        } while (tab[n].ssr != 0);
        if (kept != 0) {
            u8 j = 0;
            n = 0;
            out = (CONSTGLOBINFO*)getmem(4, kept * 0x18 + 0x18);
            while (tab[n].ssr != 0) {
                if (tab[n].info.kind != 0) {
                    out[j] = tab[n];
                    j++;
                    if (j == kept)
                        break;
                }
                n++;
            }
            out[kept].ssr = 0;
            CG_CONSTGLOB(cg) = out;
        } else {
            CG_CONSTGLOB(cg) = 0;
        }
    } else {
        CG_CONSTGLOB(cg) = 0;
    }
}

// 10c01e20
void __fastcall WpaClearRangeParamInfo(u8 pos, WPARANGEPARAMINFO* info)
{
    int i = 0;
    if (PogoMasterFlag != 1) {
        while (info[i].pos != 0 && info[i].pos != pos)
            i++;
        info[i].list = 0;
    }
}

// 10c01e50
int __fastcall WpaWpaParamHasRange(unsigned pos, SSR* e, u8* idx)
{
    WPARANGEPARAMINFO* tab;
    u8 i;
    if (PogoMasterFlag != 1 && Ltcg != 0 && e != 0 && e->cls == 4 && (e->attr & 0x4000) != 0 &&
        (e->flags & 0x2400) == 0 && CGNODE_OF(e) != 0 && (tab = CG_RANGEPARAM(CGNODE_OF(e))) != 0) {
        i = 0;
        while (tab[i].pos != pos && tab[i].pos != 0)
            i++;
        if (tab[i].pos == pos) {
            *idx = i;
            return tab[i].list != 0;
        }
    }
    return 0;
}

// 10c01ee0: record "var cc const" as a range of parameter number idx
void __fastcall WpaSetRange(int idx, WPARANGEPARAMINFO* info, TUPLE* var, TUPLE* c, unsigned char cc, int pool)
{
    __declspec(noinline) unsigned char __fastcall WpaEqualCondition(WPARANGEDESC* d, TUPLE* lo, TUPLE* hi, unsigned char cc);
    u8 swapped = 0;
    u8 cond = cc;
    TUPLE* hi = 0;
    TUPLE* lo = 0;
    if ((var->u.h.type & 0xf000) != 0x5000 || (CurFunc->pragstat & 0x1000) == 0) {
        if (WpaSetRangeHelper(c, &cond, var, &lo, &hi, &swapped)) {
            WPARANGEDESC* d;
            WPARANGEDESC* nd;
            if (WPA_ISINT(var->u.h.type)) {
                if (cond != 6 && cond != 4) {
                    i64 v = hi->u.icon.value;
                    if (TupFixIval(v, var->u.h.type) != v)
                        return;
                }
                if (cond != 5 && cond != 3) {
                    i64 v = lo->u.icon.value;
                    if (TupFixIval(v, var->u.h.type) != v)
                        return;
                }
            }
            for (d = info[idx].list; d != 0; d = d->next) {
                if (WpaEqualCondition(d, lo, hi, cond))
                    return;
            }
            nd = WpaSetRangeDesc(d, lo, hi, cond, var, pool);
            if (info[idx].list == 0) {
                info[idx].pos = (u8)idx;
                info[idx].list = nd;
            } else {
                nd->next = info[idx].list;
                info[idx].list = nd;
            }
        }
    }
}

// 10c02030: turn "var cc c" into a low/high pair of constant leaves (*lo, *hi); *cc may be rewritten to the
// closed form (LT -> LE, GT -> GE), *swapped is set when NE was turned into EQ. Returns 0 when no range applies
unsigned char __fastcall WpaSetRangeHelper(TUPLE* c, u8* cc, TUPLE* var, TUPLE** lo, TUPLE** hi, u8* swapped)
{
    TY ty = var->u.h.type;
    u32 adj = 0;
    int isInt = WPA_ISINT(ty);
    *swapped = 0;
    if (isInt && *cc == 4) {
        adj = 1;
        *cc = 6;
        goto upper;
    }
    if (isInt && *cc == 3) {
        adj = 1;
        *cc = 5;
        goto lower;
    }
    if (*cc == 2) {
        *cc = 1;
        *swapped = 1;
    }
    if (*cc == 6 || *cc == 4)
        goto upper;
    if (*cc != 5 && *cc != 3) {
        *hi = c;
        *lo = c;
        return 1;
    }
lower:
    // cc 5 / 3: (-inf .. c]
    if (!WPA_ISINT(ty)) {
        if (WPA_ISFLOAT(ty)) {
            union { unsigned __int64 q; double d; } u;
            REALT r;
            u.q = 0xfff0000000000000ull;
            _FMputrt(&r, 8, u.d);
            adj = 0;
            *lo = TupMakeFloatConst(0x5008, r.w);
            *hi = c;
        }
    } else {
        *lo = TupMakeIntConst(ty, (i64)0x8000000000000000ull);
        *hi = TupMakeIntConst(ty, c->u.icon.value - adj);
        if (ty == 0x2008) {
            if ((*hi)->u.icon.value < 0)
                return 0;
            (*lo)->u.icon.value = 0;
        }
    }
    return 1;
upper:
    // cc 6 / 4: [c .. +inf)
    if (!WPA_ISINT(ty)) {
        if (WPA_ISFLOAT(ty)) {
            union { unsigned __int64 q; double d; } u;
            REALT r;
            TUPLE* h;
            u.q = 0x7ff0000000000000ull;
            _FMputrt(&r, 8, u.d);
            adj = 0;
            *lo = c;
            h = TupAlloc(TK_FCONST);
            h->u.fcon.value[0] = r.w[0];
            h->u.fcon.value[1] = r.w[1];
            h->u.fcon.value[2] = r.w[2];
            h->u.h.opcode = OPFCONST;
            h->u.h.type = 0x5008;
            *hi = h;
        }
    } else {
        TUPLE* l = TupAlloc(TK_ICONST);
        TUPLE* h = TupAlloc(TK_ICONST);
        l->u.h.opcode = OPICONST;
        l->u.h.type = 0x1008;
        l->u.icon.value = c->u.icon.value + adj;
        *lo = l;
        h->u.h.opcode = OPICONST;
        h->u.h.type = 0x1008;
        h->u.icon.value = 0x7fffffffffffffffll;
        *hi = h;
        if (ty == 0x2008) {
            if (l->u.icon.value >= -1)
                return 0;
            h->u.icon.value = -1;
        }
    }
    return 1;
}

// 10c02300: a switch case range lo..hi for parameter number idx
void __fastcall WpaSetSwitchRange(int idx, WPARANGEPARAMINFO* info, TUPLE* var, long lo, long hi, int pool)
{
#define WPA_ICONST_INL(l, v, t_) do {                                 \
        t_ = TupSizeFreeList[0x20];                                   \
        if (t_) {                                                     \
            TupSizeFreeList[0x20] = t_->u.h.next;                     \
            memset(t_, 0, 0x20);                                      \
        } else if ((t_ = TupSizeFreeList[0x24]) != 0) {               \
            TupSizeFreeList[0x24] = t_->u.h.next;                     \
            memset(t_, 0, 0x20);                                      \
        } else {                                                      \
            t_ = (TUPLE*)getmem(0, 0x20);                             \
        }                                                             \
        t_->u.h.kind = TK_ICONST;                                     \
        t_->u.h.opcode = OPICONST;                                    \
        t_->u.h.type = (TY)(0x1008);                                  \
        t_->u.icon.value = (v);                                       \
        (l) = t_;                                                     \
    } while (0)
    WPARANGEDESC** head = &info[idx].list;
    WPARANGEDESC* d;
    for (d = *head; ; d = d->next) {
        TUPLE* tl;
        TUPLE* th;
        int same = 0;
        if (d == 0) {
            WPARANGEDESC* n = (WPARANGEDESC*)getmem(pool, 0x30);
            n->flags |= 3;
            n->low.ival = lo;
            n->high.ival = hi;
            n->cc = 0;
            n->kind = 1;
            n->kind2 = 1;
            if (*head != 0) {
                n->next = *head;
                *head = n;
            } else {
                info[idx].pos = (u8)idx;
                *head = n;
            }
            return;
        }
        {
            TUPLE* th_;
            WPA_ICONST_INL(th_, hi, th_);
            th = th_;
        }
        {
            TUPLE* tl_;
            WPA_ICONST_INL(tl_, lo, tl_);
            tl = tl_;
        }
        if (d->kind == 1) {
            if (d->low.ival == tl->u.icon.value && d->high.ival == th->u.icon.value)
                same = 1;
        } else if (d->kind == 2) {
            if (_FMcompare(d->low.fval, 1, &tl->u.icon.value) != 0 &&
                _FMcompare(d->high.fval, 1, &th->u.icon.value) != 0)
                same = 1;
        }
        if (same && d->cc == 0)
            return;
    }
}

// 10c02510
unsigned char __fastcall WpaEqualCondition(WPARANGEDESC* d, TUPLE* lo, TUPLE* hi, unsigned char cc)
{
    if (d->kind == 1) {
        if (d->low.ival != lo->u.icon.value)
            return 0;
        if (d->high.ival != hi->u.icon.value)
            return 0;
        if (d->cc != cc)
            return 0;
        return 1;
    }
    if (d->kind != 2)
        return 0;
    if (_FMcompare(d->low.fval, 1, lo->u.fcon.value) == 0)
        return 0;
    if (_FMcompare(d->high.fval, 1, hi->u.fcon.value) == 0)
        return 0;
    if (d->cc != cc)
        return 0;
    return 1;
}

// 10c02580
void __fastcall WpaCheckRangesForConst(WPACONSTINFO ci, WPARANGEDESC* list)
{
    WPARANGEDESC* d;
    for (d = list; d != 0; d = d->next) {
        if (WpaConstInRange(ci, d))
            d->flags &= 0xfd;
        else
            d->flags &= 0xfe;
    }
}

// 10c025d0
unsigned char __fastcall WpaConstInRange(WPACONSTINFO ci, WPARANGEDESC* d)
{
    if (d->kind == 1) {
        if (d->cc == 2)
            return !(ci.v.ival == d->high.ival);
        if (d->low.ival <= ci.v.ival && ci.v.ival <= d->high.ival)
            return 1;
    } else if (d->kind == 2 && _FMcompare(d->low.fval, 5, ci.v.fval) != 0 &&
               _FMcompare(d->high.fval, 3, ci.v.fval) != 0 && d->cc != 2) {
        u8 cc = d->cc;
        const u32* cmp;
        if ((u8)(cc - 3) > 1)
            return 1;
        if (cc == 4 || cc == 6)
            cmp = d->low.fval;
        else
            cmp = d->high.fval;
        return _FMcompare(ci.v.fval, 1, cmp) == 0;
    }
    return 0;
}

// 10c026b0
void __fastcall WpaCheckRangesInRange(WPARANGEDESC* a, WPARANGEDESC* b)
{
    WPARANGEDESC* x;
    for (x = a; x != 0; x = x->next) {
        WPARANGEDESC* y;
        for (y = b; y != 0; y = y->next) {
            if ((((y->flags >> 1) ^ y->flags) & 1) != 0) {
                int r = WpaRangeInRange(x, y);
                if (r == 1)
                    x->flags &= 0xfd;
                else if (r == 0)
                    x->flags &= 0xfe;
            } else {
                x->flags &= 0xfc;
            }
        }
    }
}

// 10c02710: rewrite a range into a canonical low..high form (NE-flagged ranges inverted, LT/GT closed). Returns 1
// when *out was written
int __fastcall WpaNormalizeRange(WPARANGEDESC* a, WPARANGEDESC* out)
{
    int r = 0;
    WPARANGEDESC* in = a;
    if ((a->flags & 2) != 0) {
        *out = *a;
        r = 1;
        out->cc = TupCCInverse[a->cc];
        out->flags = (out->flags & 0xfd) | 1;
        switch (a->cc) {
        case 1:
        case 2:
            break;
        default: __assume(0);
        case 3:
        case 5:
            out->kind = a->kind2;
            out->low.ival = a->high.ival;
            if (a->kind == 1) {
                out->high.ival = 0x7fffffffffffffffll;
            } else {
                u8 flag = CurFunc == 0 ? 1 : (u8)((CurFunc->pragstat >> 12) & 1);
                _FMneg((REALT*)a->low.fval, (REALT*)out->high.fval, flag);
            }
            break;
        case 4:
        case 6:
            out->kind2 = a->kind;
            out->high.ival = a->low.ival;
            if (a->kind == 1) {
                out->low.ival = (i64)0x8000000000000000ull;
            } else {
                u8 flag = CurFunc == 0 ? 1 : (u8)((CurFunc->pragstat >> 12) & 1);
                _FMneg((REALT*)a->high.fval, (REALT*)out->low.fval, flag);
            }
            break;
        }
        in = out;
    }
    if (in->kind == 1) {
        if (in->cc == 3) {
            *out = *in;
            out->high.ival -= 1;
            out->cc = 5;
            return 1;
        }
        if (in->cc == 4) {
            *out = *in;
            r = 1;
            out->low.ival += 1;
            out->cc = 6;
        }
    }
    return r;
}

// 10c02880: 1 if every value of x is inside y, 0 if none is, -1 if unknown
int __fastcall WpaRangeInRange(WPARANGEDESC* x, WPARANGEDESC* y)
{
    if (x->cc != 0 || (x->flags & 2) == 0) {
        u32 norm[12];
        WPARANGEDESC* nx = (WPARANGEDESC*)norm;
        u8 c1;
        u32 lowIn, highIn, yLowIn;
        if (WpaNormalizeRange(x, nx) != 0)
            x = nx;
        c1 = x->cc;
        lowIn = WpaConstInRange(*(WPACONSTINFO*)((u8*)x + 8), y) & 0xff;
        highIn = WpaConstInRange(*(WPACONSTINFO*)((u8*)x + 0x18), y) & 0xff;
        yLowIn = WpaConstInRange(*(WPACONSTINFO*)((u8*)y + 8), x) & 0xff;
        switch (y->cc) {
        case 0: case 3: case 4: case 5: case 6:
            if (c1 == 1)
                return lowIn;
            if (c1 != 2) {
                if (lowIn == 0) {
                    if (highIn == 0)
                        return 0;
                } else if (highIn != 0) {
                    return 1;
                }
            }
            break;
        case 1:
            switch (c1) {
            case 0: case 3: case 4: case 5: case 6:
                if (yLowIn == 0)
                    return 0;
                break;
            case 1:
                return lowIn;
            case 2:
                if (lowIn != 0)
                    return 0;
                break;
            }
            break;
        case 2:
            switch (c1) {
            case 0: case 1: case 3: case 4: case 5: case 6:
                return yLowIn == 0;
            case 2:
                return yLowIn;
            }
            break;
        default: __assume(0);
        }
    }
    return -1;
}

// 10c02a10: fill (or allocate, from pool) a range descriptor for var cc lo..hi
WPARANGEDESC* __fastcall WpaSetRangeDesc(WPARANGEDESC* d, TUPLE* lo, TUPLE* hi, unsigned char cc, TUPLE* var, int pool)
{
    if (d == 0)
        d = (WPARANGEDESC*)getmem(pool, 0x30);
    d->flags |= 3;
    d->cc = cc;
    if (WPA_ISINT(var->u.h.type)) {
        d->kind = 1;
        d->kind2 = 1;
        d->low.ival = lo->u.icon.value;
        d->high.ival = hi->u.icon.value;
        return d;
    }
    if (WPA_ISFLOAT(var->u.h.type)) {
        u32* p;
        d->kind = 2;
        d->kind2 = 2;
        p = (u32*)getmem(4, 12);
        p[0] = lo->u.fcon.value[0];
        p[1] = lo->u.fcon.value[1];
        p[2] = lo->u.fcon.value[2];
        d->low.fval = p;
        p = (u32*)getmem(4, 12);
        p[0] = hi->u.fcon.value[0];
        p[1] = hi->u.fcon.value[1];
        p[2] = hi->u.fcon.value[2];
        d->high.fval = p;
        return d;
    }
    if (var->u.h.kind == TK_CODEADDR) {
        d->kind = 3;
        d->low.ssr = var->u.sym.u.sym->base->ssr;
        return d;
    }
    if (var->u.h.kind == TK_DATAADDR) {
        d->kind = 4;
        d->low.ssr = var->u.sym.u.sym->base->ssr;
    }
    return d;
}

// 10c02b10
WPARANGEDESC* __fastcall WpaGetRangeParameterInfo(WPARANGEPARAMINFO* info, int pos)
{
    int i = 0;
    while (info[i].pos != 0 && info[i].pos != pos)
        i++;
    return info[i].list;
}

// 10c02b30: keep only the ranges that can still decide a compare; rebuild the array in module memory
void __fastcall WpaCompressRangeParamInfo(CGNODE* cg)
{
    WPARANGEPARAMINFO* info = CG_RANGEPARAM(cg);
    if (info == 0)
        return;
    {
        u8 i = 0, nkept = 0;
        while (info[i].pos != 0) {
            WPARANGEDESC* lst = info[i].list;
            u8 keep = 0;
            if (!WpaParamIsConstProped(info[i].pos, CG_CONSTPARAM(cg))) {
                while (lst != 0 && !keep) {
                    if (((lst->flags >> 1) ^ lst->flags) & 1) {
                        keep = 1;
                        nkept++;
                    } else {
                        lst = lst->next;
                    }
                }
            } else {
                lst = 0;
            }
            info[i].list = lst;
            if (keep) {
                WPARANGEDESC* prev = lst;
                WPARANGEDESC* p;
                for (p = lst->next; p != 0; p = p->next) {
                    if ((((p->flags >> 1) ^ p->flags) & 1) != 0) {
                        prev->next = p;
                        prev = p;
                    }
                }
                prev->next = 0;
            }
            i++;
        }
        if (nkept != 0) {
            WPARANGEPARAMINFO* out = (WPARANGEPARAMINFO*)getmem(4, nkept * 8 + 8);
            u8 j = 0;
            i = 0;
            while (info[i].pos != 0) {
                WPARANGEDESC* p = info[i].list;
                if (p != 0) {
                    WPARANGEDESC* nd = (WPARANGEDESC*)getmem(4, 0x30);
                    out[j].pos = info[i].pos;
                    out[j].list = nd;
                    *nd = *p;
                    for (p = p->next; p != 0; p = p->next) {
                        WPARANGEDESC* n2 = (WPARANGEDESC*)getmem(4, 0x30);
                        *n2 = *p;
                        nd->next = n2;
                        nd = n2;
                    }
                    j++;
                    nd->next = 0;
                    if (j == nkept)
                        break;
                }
                i++;
            }
            out[nkept].pos = 0;
            CG_RANGEPARAM(cg) = out;
            return;
        }
    }
    CG_RANGEPARAM(cg) = 0;
}

// 10c02d00
__declspec(noinline) int __fastcall WpaParamIsConstProped(unsigned pos, CONSTPARAMINFO* tab)
{
    if (PogoMasterFlag != 1 && pos != 0xff && tab != 0) {
        u8 i = 0;
        while (tab[i].pos != pos && tab[i].pos != 0)
            i++;
        return tab[i].pos == pos;
    }
    return 0;
}

// 10c02d50: can the range desc be decided for SSA name `leaf` from the constants and ranges known per name?
// 1 and the desc flags narrowed, or 0
int __fastcall WpaGetSSARangeInfo(TUPLE* leaf, WPARANGEDESC* desc, WPACONSTINFO* constTab, WPARANGEDESC** rangeTab)
{
    for (;;) {
        u32 n;
        TUPLE* def;
        if (leaf->u.h.kind == TK_SYM && leaf->u.sym.u.sym->base->equivNext != 0)
            return 0;
        if (!(TKBIT(leaf) & WPA_REGSYMKINDS))
            return 0;
        if (desc == 0)
            return 0;
        n = (u32)leaf->u.leaf.f0c >> 2;
        if (n == 0)
            return 0;
        if (constTab[n].kind == ((WPARANGEDESC*)desc)->kind) {
            WpaCheckRangesForConst(constTab[n], (WPARANGEDESC*)desc);
            return 1;
        }
        if (rangeTab[n] != 0) {
            WpaCheckRangesInRange(desc, rangeTab[n]);
            return 1;
        }
        def = LEAF_SSADEF(leaf);
        switch (def->u.h.opcode) {
        default:
            return 0;
        case OPCONVERT:
            if (!WpaRangeCanSkipConvert(def))
                return 0;
            // fall through
        case OPARG:
        case OPASSIGN:
        case OPPAREN: {
            TUPLE* src = def->u.instr.src;
            TUPLE* next;
            u32 m;
            if (!(TKBIT(src) & WPA_REGSYMKINDS))
                return 0;
            next = LEAF_SSADEF(src);
            if (next == 0)
                return 0;
            m = (u32)next->u.leaf.f0c >> 2;
            if (m == 0)
                return 0;
            if (src->u.h.type != next->u.h.type)
                return 0;
            if (m >= n)
                return 0;
            leaf = next;
            break;
        }
        case OPPHI: {
            TUPLE* p = def->u.instr.src;
            int r = 1;
            if (p != 0) {
                while (r != 0) {
                    TUPLE* l = LEAF_SSADEF(p);
                    if (l == 0 || ((u32)l->u.leaf.f0c >> 2) >= n)
                        break;
                    r &= WpaGetSSARangeInfo(l, desc, constTab, rangeTab);
                    p = p->u.h.next;
                    if (p == 0)
                        return r;
                }
                r = 0;
            }
            return r;
        }
        }
    }
}

// 10c02f10: an OPCONVERT that does not change the range of its operand
int __fastcall WpaRangeCanSkipConvert(TUPLE* cvt)
{
    TY from = cvt->u.instr.src->u.h.type;
    TY to = cvt->u.instr.dst->u.h.type;
    if ((to & 0xfff) >= (from & 0xfff) && !(WPA_ISFLOAT(to) ^ WPA_ISFLOAT(from)) &&
        (!WPA_ISINT(to) || !WPA_ISINT(from) || (from & 0xfff) != (to & 0xfff) || to == from))
        return 1;
    return 0;
}

// 10c02fa0: at the top of a function, assume the ranges the WPA pass proved for its parameters
void __fastcall WpaGenRangeParamInfoUse(FUNC* f)
{
    SSR_FUNC* e;
    WPARANGEPARAMINFO* info;
    if (PogoMasterFlag == 1)
        return;
    e = f->entry;
    if (e->cg != 0 && (info = CG_RANGEPARAM(e->cg)) != 0 && info[0].pos != 0) {
        TUPLE* entry = WpaFindEntryTuple(f);
        TUPLE* formal;
        u8 idx;
        u8 pos;
        if (f->retSym == 0) {
            pos = 1;
        } else {
            if (WpaWpaParamHasRange(1, (SSR*)e, &idx))
                WpaClearRangeParamInfo(idx, info);
            pos = 2;
        }
        for (formal = (TUPLE*)entry->u.ins.x24.formals; formal != 0; formal = formal->u.h.next, pos++) {
            if (WpaWpaParamHasRange(pos, (SSR*)e, &idx)) {
                TY ty = formal->u.h.type;
                WPARANGEDESC* d;
                for (d = info[idx].list; d != 0; d = d->next) {
                    u8 cc = d->cc;
                    if (cc != 0) {
                        TUPLE* c;
                        u8 cc2;
                        TUPLE* a;
                        switch (d->kind) {
                        case 1:
                            c = WpaMakeIntLeaf(ty, TupFixIval((cc == 4 || cc == 6) ? d->low.ival : d->high.ival, ty));
                            break;
                        case 2:
                            c = WpaMakeFloatLeaf(ty, (cc == 4 || cc == 6) ? d->low.fval : d->high.fval);
                            break;
                        case 5: {
                            SYM* s = SymMakeUserVar(d->low.ssr);
                            c = WpaMakeSymLeaf(s);
                            break;
                        }
                        default:
                            c = TupMakeUserAddr(d->low.ssr);
                            break;
                        }
                        cc2 = (d->flags & 1) != 0 ? d->cc : TupCCInverse[d->cc];
                        a = WpaGenRangeAssume(formal, c, ty, cc2);
                        TupInsertAfter(entry, a);
                    }
                }
            }
            if (pos + 1 == 0xfe)
                return;
        }
    }
}

// 10c031f0: an OPCMP followed by an OPQUESTION and OPASSUME: record the range it assumes. 1 when it was one
unsigned char __fastcall WpaGenRangeFromAssume(TUPLE* t)
{
    TUPLE* q = t->u.h.next;
    if (q != 0 && q->u.h.opcode == OPQUESTION && q->u.h.next != 0 && q->u.h.next->u.h.opcode == OPASSUME) {
        u8 cc = q->u.q.cc;
        TUPLE* first = t->u.instr.src;
        u8 swapped = 0;
        TUPLE* lo = 0;
        TUPLE* hi = 0;
        TUPLE* c;
        TUPLE* var;
        if (!(TKBIT(first) & WPA_CONSTKINDS))
            goto nonconst;
        var = first->u.h.next;
        c = first;
        if (cc != 1 && cc != 2)
            cc = TupCCReverse[cc];
        goto common;
    nonconst:
        if (!(TKBIT(first->u.h.next) & WPA_CONSTKINDS))
            return 1;
        var = first;
        c = first->u.h.next;
    common:
        if (WpaSetRangeHelper(c, &cc, var, &lo, &hi, &swapped)) {
            WPARANGEDESC* d = WpaSetRangeDesc(0, lo, hi, cc, var, 7);
            d->flags = ((swapped == 0) & 1) | ((swapped & 1) * 2) | (d->flags & 0xfc);
            if ((TKBIT(var) & WPA_REGSYMKINDS) && LEAF_SSADEF(var) != 0 &&
                (((u32)LEAF_SSADEF(var)->u.leaf.f0c) >> 2) != 0) {
                u32 n = ((u32)LEAF_SSADEF(var)->u.leaf.f0c) >> 2;
                d->next = WpaRangeTab[n];
                WpaRangeTab[n] = d;
            }
            return 1;
        }
    }
    return 0;
}

// 10c03330: fold compares the ranges of their operands decide
void __fastcall WpaRangeGlobopt(FUNC* f)
{
    BLOCK* b;
    WpaRangeTab = (WPARANGEDESC**)getmem(7, ssaDefOrdinal * 4 + 4);
    WpaRangeConstTab = (WPACONSTINFO*)getmem(7, (ssaDefOrdinal + 1) * 0x10);
    for (b = (BLOCK*)f->fg->g.first; b != 0; b = (BLOCK*)b->n.next) {
        TUPLE* end = b->end;
        TUPLE* t = b->first->u.h.next;
        while (t != end) {
            TUPLE* next = t->u.h.next;
            if ((t->u.h.iflags & 1) != 0 && t->u.h.opcode == OPCMP && (b->number > 1 || !WpaGenRangeFromAssume(t))) {
                TUPLE* first = t->u.instr.src;
                TUPLE* c;
                TUPLE* var;
                int constFirst = 0;
                TUPLE* lo = 0;
                TUPLE* hi = 0;
                TUPLE* user;
                u8 swapped;
                u8 cc;
                u8 ccw;
                if (!(TKBIT(first) & WPA_CONSTKINDS)) {
                    if (!(TKBIT(first->u.h.next) & WPA_CONSTKINDS))
                        goto skip;
                    var = first;
                    c = first->u.h.next;
                } else {
                    var = first->u.h.next;
                    c = first;
                    constFirst = 1;
                }
                if ((TKBIT(var) & WPA_REGSYMKINDS) && LEAF_SSADEF(var) != 0 &&
                    (user = TupFindUseSym(t, t->u.instr.dst->u.sym.u.sym, &user)) != 0) {
                    if (user->u.h.kind != TK_QUESTION && user->u.h.kind != TK_BRANCH)
                        goto skip;
                    if (user->u.h.kind == TK_QUESTION)
                        cc = ccw = user->u.q.cc;
                    else
                        cc = ccw = (u8)(user->u.h.type & 0xf);
                    if (cc != 1 && cc != 2 && constFirst)
                        cc = TupCCInverse[cc];
                    {
                        if (WpaSetRangeHelper(c, &ccw, var, &lo, &hi, &swapped)) {
                            WPARANGEDESC* d = WpaSetRangeDesc(0, lo, hi, ccw, var, 7);
                            if (var->u.h.type == LEAF_SSADEF(var)->u.h.type &&
                                WpaGetSSARangeInfo(LEAF_SSADEF(var), d, WpaRangeConstTab, WpaRangeTab)) {
                                u8 fl = d->flags;
                                if (((fl >> 1) ^ fl) & 1) {
                                    u8 truth = (fl & 1) ^ swapped;
                                    u8 want = cc;
                                    if (truth == 0)
                                        want = TupCCInverse[want];
                                    WpaMakeCmpTautology(t, want);
                                }
                            }
                        }
                    }
                }
            }
skip:
            t = next;
        }
    }
}

// 10c03550: make the compare a tautology: the sources become constants 0 / 1 so it folds to cc's result
void __fastcall WpaMakeCmpTautology(TUPLE* cmp, unsigned char cc)
{
    u8 k = TK_ICONST;
    TUPLE* one;
    TUPLE* zero;
    one = TupAlloc(k);
    one->u.h.opcode = OPICONST;
    one->u.h.type = 0x1004;
    one->u.icon.value = 1;
    zero = TupAlloc(k);
    zero->u.h.opcode = OPICONST;
    zero->u.h.type = 0x1004;
    zero->u.icon.value = 0;
    if (cc == 1) {
        TupReplaceSrc(cmp, cmp->u.instr.src, one);
        TupReplaceSrc(cmp, cmp->u.instr.src->u.h.next, one);
        return;
    }
    if (cc != 2 && cc != 4 && cc != 6) {
        TupReplaceSrc(cmp, cmp->u.instr.src, zero);
        TupReplaceSrc(cmp, cmp->u.instr.src->u.h.next, one);
        return;
    }
    TupReplaceSrc(cmp, cmp->u.instr.src, one);
    TupReplaceSrc(cmp, cmp->u.instr.src->u.h.next, zero);
}

// 10c03610: the constant fact for the value an assignment or phi defines; out = &WpaConstInfoTab[its SSA number]
// is filled when the source's fact is known. flag 0: not for user-visible (SSR-backed) symbols
unsigned char __fastcall WpaAnalyzeConstInfo(TUPLE* t, WPACONSTINFO* unused, int flag)
{
    volatile unsigned char res = 0;
    TUPLE* dst = t->u.instr.dst;
    if (dst != 0 && (TKBIT(dst) & WPA_REGSYMKINDS) && ((u32)dst->u.leaf.f0c >> 2) != 0) {
        WPACONSTINFO* tab = WpaConstInfoTab;
        WPACONSTINFO* ent = &tab[(u32)dst->u.leaf.f0c >> 2];
        if (ent->kind == 0) {
            if (flag == 0 && dst->u.sym.u.sym->base->ssr != 0)
                return 0;
            switch (t->u.h.opcode) {
            case OPPHI: {
                TUPLE* first = t->u.instr.src;
                TUPLE* def = LEAF_SSADEF(first);
                if (def != 0) {
                    WPACONSTINFO* e2 = &tab[(u32)def->u.leaf.f0c >> 2];
                    if (e2->kind != 0) {
                        TUPLE* p = first->u.h.next;
                        unsigned char bad = 0;
                        if (p != 0) {
                            do {
                                if (bad)
                                    return 0;
                                if (LEAF_SSADEF(p) == 0)
                                    return 0;
                                bad = !WpaEqualConstInfo(e2, &tab[(u32)LEAF_SSADEF(p)->u.leaf.f0c >> 2]);
                                p = p->u.h.next;
                            } while (p != 0);
                            if (bad)
                                return 0;
                        }
                        *ent = *e2;
                        return 1;
                    }
                }
                break;
            }
            case OPARG:
            case OPASSIGN:
            case OPPAREN: {
                TUPLE* src = t->u.instr.src;
                u8 k;
                if ((TKBIT(src) & WPA_REGSYMKINDS) && LEAF_SSADEF(src) != 0 && ((u32)LEAF_SSADEF(src)->u.leaf.f0c >> 2) != 0 &&
                    tab[(u32)LEAF_SSADEF(src)->u.leaf.f0c >> 2].kind != 0) {
                    *ent = tab[(u32)LEAF_SSADEF(src)->u.leaf.f0c >> 2];
                    return 1;
                }
                res = src->u.h.kind == TK_ICONST;
                if (res) {
                    ent->kind = 1;
                    ent->v.ival = src->u.icon.value;
                }
                k = src->u.h.kind;
                if (k == TK_FCONST && (CurFunc->pragstat & 0x1000) == 0) {
                    u32* p;
                    ent->kind = 2;
                    p = (u32*)getmem(4, 12);
                    p[0] = src->u.fcon.value[0];
                    p[1] = src->u.fcon.value[1];
                    p[2] = src->u.fcon.value[2];
                    ent->v.fval = p;
                    return 1;
                }
                if (k == TK_CODEADDR) {
                    if (src->u.sym.u.ssr != 0) {
                        ent->kind = 3;
                        ent->v.ssr = src->u.sym.u.ssr;
                        return 1;
                    }
                } else if (k == TK_DATAADDR) {
                    SYM* s = src->u.sym.u.sym;
                    if (s != 0 && s->base->equivNext == 0 && s->base->ssr != 0 && WpaSymIsGlobal(s)) {
                        ent->kind = 4;
                        ent->v.ssr = s->ssr;
                        res = 1;
                    }
                }
                break;
            }
            }
        }
    }
    return res;
}

// 10c03880
__declspec(noinline) void __fastcall WpaClearConstParamInfo(u8 idx, CONSTPARAMINFO* tab)
{
    if (PogoMasterFlag != 1)
        tab[idx].pos = 0xff;
}

// 10c038a0
int __fastcall WpaWpaParamIsConst(unsigned pos, SSR* e, u8* idx)
{
    CONSTPARAMINFO* tab;
    if (PogoMasterFlag != 1 && Ltcg != 0 && e != 0 && e->cls == 4 && (e->attr & 0x4000) != 0 &&
        (e->flags & 0x2400) == 0 && pos != 0xff && CGNODE_OF(e) != 0 && (tab = CG_CONSTPARAM(CGNODE_OF(e))) != 0) {
        u8 i = 0;
        while (tab[i].pos != pos && tab[i].pos != 0)
            i++;
        if (tab[i].pos == pos) {
            *idx = i;
            return 1;
        }
    }
    return 0;
}

// 10c03930
void __fastcall WpaCompressConstParamInfo(CGNODE* cg)
{
    CONSTPARAMINFO* tab = CG_CONSTPARAM(cg);
    if (tab == 0)
        return;
    {
        u8 kept = 0, n = 0;
        while (tab[n].pos != 0) {
            if (tab[n].pos != 0xff)
                kept++;
            n++;
        }
        if (kept == 0) {
            CG_CONSTPARAM(cg) = 0;
            return;
        }
        {
            CONSTPARAMINFO* out = (CONSTPARAMINFO*)getmem(4, kept * 0x18 + 0x18);
            u8 j = 0;
            n = 0;
            while (tab[n].pos != 0) {
                if (tab[n].pos != 0xff) {
                    out[j] = tab[n];
                    j++;
                    if (j == kept)
                        break;
                }
                n++;
            }
            out[kept].pos = 0;
            CG_CONSTPARAM(cg) = out;
        }
    }
}

// 10c03a20: at the top of a function, assign the constants the WPA pass proved its parameters hold (a data-address
// constant is only used when the function never writes the parameter; indirect calls through it become direct)
static __forceinline int WpaLog2Inl(unsigned n)
{
    int k = 0;
    while ((n >>= 1) != 0)
        k++;
    return k;
}
void __fastcall WpaGenConstParamInfoUse(FUNC* f)
{
    SSR_FUNC* e;
    CONSTPARAMINFO* tab;
    TUPLE* entry;
    TUPLE* blkStart;
    TUPLE* formal;
    SBV* set = 0;
    WPAFORMALREC* recs = 0;
    WPACALLREC* calls = 0;
    u8 idx = 0;
    u8 pos;
    int setEmpty = 0;

    if (PogoMasterFlag == 1)
        return;
    e = f->entry;
    if (e->cg == 0)
        return;
    tab = CG_CONSTPARAM(e->cg);
    if (tab == 0)
        return;
    entry = WpaFindEntryTuple(f);
    {
        TUPLE* t;
        for (t = entry->u.h.next; t != 0 && t->u.h.kind != TK_PRAGMA; t = t->u.h.next)
            ;
        while (t != 0 && t->u.h.opcode != OPBLKSTART) {
            for (t = t->u.h.next; t != 0 && t->u.h.kind != TK_PRAGMA; t = t->u.h.next)
                ;
        }
        blkStart = t ? t : entry;
    }
    if (f->retSym == 0) {
        pos = 1;
    } else {
        if (WpaWpaParamIsConst(1, (SSR*)e, &idx))
            tab[idx].pos = 0xff;
        pos = 2;
    }
    if (NoCodeGenPass == 0 && (!MscAllowCallingConventionChange(f) || !MscCanReorderParams((SSR*)e))) {
        tab[0].pos = 0;
        return;
    }

    // pass 1: drop the facts whose type does not fit the formal; collect the pointer-to-global facts
    for (formal = (TUPLE*)entry->u.ins.x24.formals; formal != 0; formal = formal->u.h.next, pos++) {
        SYM* sym;
        TY ty;
        CONSTPARAMINFO* ci;
        int ok = 1;
        if (pos == 0xfe)
            break;
        if (!WpaWpaParamIsConst(pos, (SSR*)e, &idx))
            continue;
        sym = formal->u.sym.u.sym;
        ty = sym->ty;
        if (((ty >> 12) == 6 || (ty >> 12) == 7 ||
             ((ty == 0x6001 || ty == 0x6002 || ty == 0x6004 || ty == 0x6008) && Wvm_flag == 0)) &&
            PogoMasterFlag != 1)
            tab[idx].pos = 0xff;
        ci = &tab[idx];
        switch (ci->info.kind) {
        case 1:
            ok = WPA_ISINT(ty) != 0;
            break;
        case 2:
            ok = (ty >> 12) == 5;
            break;
        case 3:
            if (NoCodeGenPass != 0 || (sym->fl5 & 6) != 0 || sym->base->equivNext != 0 || PogoFlag != 0)
                continue;
            if (set == 0)
                set = SbvCreate(7);
            SbvSetBit(idx, set);
            {
                WPAFORMALREC* r = (WPAFORMALREC*)getmem(7, 0xc);
                r->next = recs;
                r->sym = sym;
                r->pos = idx;
                recs = r;
            }
            continue;
        case 4:
        case 5:
            if ((ci->info.v.ssr->flags & 0x480) != 0)
                ok = initializers_available(ci->info.v.ssr) != 0;
            break;
        default:
            continue;
        }
        if (!ok)
            WpaClearConstParamInfo(idx, tab);
    }

    // pass 2: a parameter the function writes or passes to an __asm block cannot be replaced by its address
    if (set != 0) {
        TUPLE* t;
        for (t = ((BLOCK*)f->fg->g.first)->first; t != 0 && !setEmpty; t = t->u.h.next) {
            TUPLE* leaf;
            WPAFORMALREC* r;
            if ((t->u.h.iflags & 1) == 0)
                continue;
            if (t->u.h.opcode == OPASM) {
                TUPLE* node;
                for (node = (TUPLE*)t->u.eh.aux; node != 0; node = node->u.h.next) {
                    int pass;
                    for (pass = 0; pass < 2; pass++) {
                        for (leaf = pass == 0 ? node->u.instr.dst : node->u.instr.src; leaf != 0; leaf = leaf->u.h.next) {
                            if (leaf->u.h.kind != TK_SYM || leaf->u.sym.u.sym->kind != SK_PARAM)
                                continue;
                            for (r = recs; r != 0; r = r->next) {
                                if (r->sym == leaf->u.sym.u.sym) {
                                    SbvClrBit(set, r->pos);
                                    if (SbvNext(set) == 0xffffffff) {
                                        setEmpty = 1;
                                        calls = 0;
                                    }
                                    break;
                                }
                            }
                        }
                    }
                }
            } else {
                for (leaf = t->u.instr.dst; leaf != 0; leaf = leaf->u.h.next) {
                    if (leaf->u.h.kind != TK_SYM || leaf->u.sym.u.sym->kind != SK_PARAM)
                        continue;
                    for (r = recs; r != 0; r = r->next) {
                        if (r->sym == leaf->u.sym.u.sym) {
                            SbvClrBit(set, r->pos);
                            if (SbvNext(set) == 0xffffffff)
                                goto pass3;
                            break;
                        }
                    }
                }
                if (t->u.h.kind == TK_CALL && t->u.instr.src->u.h.kind == TK_SYM &&
                    t->u.instr.src->u.sym.u.sym->kind == SK_PARAM) {
                    for (r = recs; r != 0; r = r->next) {
                        if (r->sym == t->u.instr.src->u.sym.u.sym) {
                            WPACALLREC* c = (WPACALLREC*)getmem(7, 8);
                            c->call = t;
                            c->next = calls;
                            calls = c;
                            break;
                        }
                    }
                }
            }
        }
        // a call through a parameter whose address is still known becomes a direct call
        for (; calls != 0; calls = calls->next) {
            TUPLE* call = calls->call;
            WPAFORMALREC* r;
            for (r = recs; r != 0; r = r->next) {
                if (r->sym == call->u.instr.src->u.sym.u.sym)
                    break;
            }
            if (r != 0 && SbvTestBit(set, r->pos))
                TupReplaceSrc(call, call->u.instr.src, TupMakeUserAddr(tab[r->pos].info.v.ssr));
        }
    }

pass3:
    // pass 3: assign the constants
    pos = f->retSym != 0 ? 2 : 1;
    for (formal = (TUPLE*)entry->u.ins.x24.formals; formal != 0; formal = formal->u.h.next, pos++) {
        TY ty;
        TUPLE* val;
        TUPLE* where = blkStart;
        if (pos == 0xfe)
            break;
        if (!WpaWpaParamIsConst(pos, (SSR*)e, &idx))
            continue;
        ty = formal->u.h.type;
        switch (tab[idx].info.kind) {
        case 0:
            continue;
        case 1:
            val = WpaMakeIntLeaf(ty, TupFixIval(tab[idx].info.v.ival, ty));
            break;
        case 2:
            val = WpaMakeFloatLeaf(ty, tab[idx].info.v.fval);
            break;
        case 5:
            val = WpaMakeSymLeaf(SymMakeUserVar(tab[idx].info.v.ssr));
            break;
        default:
            val = TupMakeUserAddr(tab[idx].info.v.ssr);
            break;
        }
        if (ty != val->u.h.type) {
            // the constant's type differs from the formal's: convert through a temporary
            SYM* tmp = SymAlloc(SK_TMP);
            TUPLE* tl;
            TUPLE* cv;
            u32 size = ty & 0xfff;
            tmp->ty = ty;
            tmp->size = size;
            tmp->base = tmp;
            if (size == 0) {
                tmp->alignCode = WpaLog2Inl(4) + 2;
            } else {
                tmp->alignCode = (u8)(WpaLog2Inl(size * 2 - 1) + 1);
            }
            tl = TupAlloc(TK_REG);
            tl->u.h.opcode = OPREG;
            tl->u.h.type = ty;
            tl->u.reg.sym = tmp;
            tl->u.reg.reg = tmp;
            cv = TupMakeUnary(OPCONVERT, ty, tl, val, TupInsertAfter, where);
            tmp->def = cv;
            val = cv->u.instr.dst;
            where = cv;
        }
        TupMakeUnary(OPASSIGN, ty, WpaMakeSymLeaf(formal->u.sym.u.sym), val, TupInsertAfter, where);
    }
    if (set != 0)
        SbvFree(set);
}

// 10c043e0
int __fastcall WpaEqualConstInfo(WPACONSTINFO* a, WPACONSTINFO* b)
{
    if (a->kind == b->kind) {
        if (a->kind != 1) {
            if (a->kind != 2)
                return a->v.ssr == b->v.ssr;
            return _FMcompare(a->v.fval, 1, b->v.fval);
        }
        if (a->v.ival == b->v.ival)
            return 1;
    }
    return 0;
}

// 10c04430: *dst |= src; a missing src empties *dst
void __fastcall WpaSbvOrDestructive(SBV** dst, SBV* src)
{
    SBV* d = *dst;
    if (d != 0) {
        if (src != 0) {
            SbvOr(src, d);
            return;
        }
        SbvFreeHInl(d);
        *dst = 0;
    }
}

// 10c04470
void __fastcall WpaSbvSetBit(SBV* v, unsigned long n)
{
    if (v != 0) {
        SBVNODE* p = SbvGetOrAddNode(v, n);
        p->bits |= BIT_masks[n & 63];
    }
}

// 10c044a0
__declspec(noinline) int __fastcall WpaSbvTestBit(SBV* v, unsigned long n)
{
    if (v != 0)
        return SbvTestBit(v, n);
    return 1;
}

// 10c044c0: pairs {pos, log2 alignment}: drop those that promise less than 2-byte alignment, cap the rest
void __fastcall WpaCompressMemRefAlignParamInfo(CGNODE* cg)
{
    u8* tab = CG_MEMREFALIGN(cg);
    u8 kept = 0, i = 0;
    if (tab == 0)
        return;
    if (tab[0] != 0) {
        do {
            if (tab[i * 2] != 0xff) {
                u8 al = tab[i * 2 + 1];
                if (al > 1) {
                    u8 cap = (u8)(log2(0x40) + 1);
                    if (al > cap)
                        tab[i * 2 + 1] = cap;
                    kept++;
                } else {
                    tab[i * 2] = 0xff;
                }
            }
            i++;
        } while (tab[i * 2] != 0);
        if (kept == 0) {
            CG_MEMREFALIGN(cg) = 0;
            return;
        }
        {
            u8* out = (u8*)getmem(4, kept * 2 + 2);
            u8 j = 0;
            i = 0;
            while (tab[i * 2] != 0) {
                if (tab[i * 2] != 0xff) {
                    *(u16*)(out + j * 2) = *(u16*)(tab + i * 2);
                    j++;
                    if (j == kept)
                        break;
                }
                i++;
            }
            out[kept * 2] = 0;
            CG_MEMREFALIGN(cg) = out;
        }
    }
}

// 10c045a0: the position of formal s: 1 is the hidden return variable, then the formals from 1 or 2
unsigned char __fastcall WpaGetFormalParamPos(FUNC* f, SYM* s)
{
    TUPLE* entry;
    TUPLE* formal;
    u8 pos;
    if (f->retSym != 0) {
        if (FUNC_RETVAR_OF(f) == s)
            return 1;
        pos = 2;
    } else {
        pos = 1;
    }
    entry = WpaFindEntryTuple(f);
    for (formal = (TUPLE*)entry->u.ins.x24.formals; ; formal = formal->u.h.next) {
        if (formal->u.sym.u.sym == s)
            return pos;
        pos++;
        if (pos == 0xfe)
            break;
    }
    return 0;
}

// 10c045f0: the 1-based position of an argument leaf among the call's OPARG / OPMBARG arguments
int __fastcall WpaGetActualParamPos(TUPLE* call, TUPLE* arg)
{
    TUPLE* p;
    int pos;
    if (call->u.h.kind == TK_CALL)
        p = call->u.instr.src->u.h.next;
    else
        p = call->u.instr.src;
    pos = 1;
    for (;; p = p->u.h.next) {
        if ((TKBIT(p) & 6) != 0 && p->u.sym.u.sym->def != 0 &&
            (p->u.sym.u.sym->def->u.h.opcode == OPARG || p->u.sym.u.sym->def->u.h.opcode == OPMBARG)) {
            if (p == arg)
                return pos;
            pos++;
        }
    }
}

// 10c04640 (this and the next function are one code body in c2.dll)
__declspec(noinline) BESYMLIST* __fastcall WpaAddSymToList(BESYMLIST* list, SYM* sym, int pool)
{
    BESYMLIST* n = (BESYMLIST*)getmem(pool, 8);
    n->next = list;
    n->sym = sym;
    return n;
}

// 10c04640
__declspec(noinline) SYMLIST* __fastcall WpaAddSymbolToList(SYMLIST* list, SSR* sym, int pool)
{
    SYMLIST* n = (SYMLIST*)getmem(pool, 8);
    n->next = list;
    n->sym = (SYM*)sym;
    return n;
}

// 10c04660
int __fastcall WpaSymIsListMember(BESYMLIST* list, SYM* s)
{
    for (; list != 0; list = list->next) {
        if (list->sym == s)
            return 1;
    }
    return 0;
}

// 10c04680: a constructor call
__declspec(noinline) int __fastcall WpaTupIsCtorCall(TUPLE* t)
{
    SSR* s;
    if (t->u.h.kind != TK_CALL)
        return 0;
    if ((t->u.call.f3f & 8) != 0)
        return 1;
    s = WpaCallee(t);
    if (s == 0 || s->cls != 4 || (s->attr2 & 1) == 0)
        return 0;
    return 1;
}

// 10c046e0: a constructor call whose callee returns restrict (WVM)
int __fastcall WpaIsWvmRestrictCall(TUPLE* t)
{
    SSR* s;
    CGNODE* cg;
    if (!WpaTupIsCtorCall(t))
        return 0;
    s = WpaCallee(t);
    if (s != 0 && s->cls == 4 && (s->attr & 0x4000) != 0) {
        if (NoCodeGenPass != 0) {
            int r = WpaWpaParamIsRestrict(s, 1);
            if (r != 0) {
                s->flags |= 0x4000000;
                return r;
            }
        } else {
            if (BottomOpt != 0 && (SSR_FUNC*)s != Entry && (SSR_FLAGS50(s) & 2) != 0 && (cg = CGNODE_OF(s)) != 0 &&
                ((SSR_FUNC*)s == cg->entry || (PogoMasterFlag == 1 && SSR_ORIGENTRY(s) == cg->entry)) &&
                CG_WVMRESTRICT(cg) != 0 && SbvTestBit(CG_WVMRESTRICT(cg), 0)) {
                s->flags |= 0x4000000;
                return 1;
            }
        }
    }
    return 0;
}
