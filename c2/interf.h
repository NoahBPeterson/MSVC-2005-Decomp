// interf.obj module-private types and inline helpers (shared by interf.c, interf_stubs.c, probe_interf.c).
// Types other modules use (PASNODE, PASMAPENT, the interf data and prototypes) are in opt.h.
#ifndef C2_INTERF_H
#define C2_INTERF_H
#ifdef __cplusplus
extern "C" {
#endif
/* ---- part e (pe.c, 0x10b7b220..0x10b7d080) ------------------------------------------------------------------ */

#define ItfInitVals ((ITFINITVAL**)ItfInitValTable)

#define SSR_INITLIST(s) (*(SSRINIT**)&(s)->aliasKey)

#define ItfSymNums ((ITFSYMNUM*)ItfSymNumMap)
// ItfParamPasTable[0 .. ItfParamPasTableSz): SBV of PAS indexes per parameter (ItfRenameInParamPasTable) [C]
#define ItfParamPasSets ((SBV**)ItfParamPasTable)
// SYM+0x38 while interf runs: the local-sym number given by EnumerateLocalSyms (0 = not a local) [C]
#define SYM_ITFNUM(s) (*(unsigned*)&(s)->canon)

// ItfGetRealIndex (10b71c90) as LTCG inlined it
__forceinline static unsigned ItfGetRealIndexInl(unsigned pas)
{
    if (pas >= NextPasIndex)
        pas = PASMap[pas - NextPasIndex].pas;
    return pas;
}

// INDIR leaf +0x10 between MapPointsAtSets' two passes: its PASVALUE [C]
#define LEAF_PASVALUE(l) (*(PASVALUE**)&(l)->u.leaf.pair)

// FbvEqual as LTCG inlined it (MapPointsAtSets): same size and words
__forceinline static int FbvEqualInl(FBV* a, FBV* b)
{
    unsigned n;
    u32 *p, *q;
    if (a->nbits != b->nbits)
        return 0;
    for (n = (a->nbits + 63) >> 6, p = (u32*)a->bits, q = (u32*)b->bits; n; n--, p += 2, q += 2)
        if (p[0] != q[0] || p[1] != q[1])
            return 0;
    return 1;
}
/* ---- end of part e -------------------------------------------------------------------------------------------- */

/* ---- part g (pg.c, 0x10b7f5d0..0x10b83030) ------------------------------------------------------------------ */

IL_CHK(DEFINFO, sizeof(struct DEFINFO) == 0x18);
// SYM+0x34 while interf runs: points at a record whose +4 is the sym's DefInfo index (ItfFlagParamsGoingGlobal
// 0x10b82819) [C]
#define SYM_ITFDEFNUM(s) ((s)->vinfo[1])
// SSR+0x5f of a data symbol: its own PAS index (ItfBuildNoAliasCallInterf 0x10b82fd0; set to NextPasIndex++ by
// the PAS builders) [C]
#define SSR_PASINDEX(s) (*(unsigned*)((char*)(s) + 0x5f))
// SSR_FUNC+0x3b bit 2: no side effects a dead-store eliminator in a caller must keep (ItfCheckForDeadStorable) [C]
#define SSRF_ATTR2_BYTE(e) (*(u8*)&(e)->attr2)
// SSR_FUNC+0xac: the function this one was cloned from; compared with CGNODE.entry under PGO [C use, I meaning]
#define SSRF_ORIGENTRY(e) (*(SSR_FUNC**)((char*)(e) + 0xac))
// CGNODE.wpa[5] (+0x64): SBV of parameters that do not go global (bit 0 = struct-return) [C]
#define CG_PARAMSNOTGLOBAL(cg) (*(SBV**)&(cg)->wpa[5])

// SbvNextEx(0, it) as LTCG inlined it after an out-of-line first SbvNextEx(v, it) (ItfFlagParamsGoingGlobal)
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

// SbvSetBit(0, v) with SbvGetOrAddNode inlined and the mask folded (BIT_masks is .rdata in c2)
__forceinline static void SbvSetBit0Inl(SBV* v)
{
    SBVNODE* p = v->head;
    if (!p || p->base != 0) {
        p = SbvAlloc(v);
        p->base = 0;
        p->next = v->head;
        v->head = p;
    }
    p->bits |= 1;
}

// A formal parameter ItfFlagParamsGoingGlobal tracks: not address-taken, alone in its equivalence class, of
// pointer basetype (3, 4, 0xc), and its def not already going global
__forceinline static int ItfParamIsTracked(SYM* s)
{
    u32 bt;
    if (s->fl5 & 2)
        return 0;
    if (s->base->equivNext)
        return 0;
    bt = s->ssr->attr & 0x1f;
    if (bt != 3 && bt != 4 && bt != 0xc)
        return 0;
    if (DefInfo[SYM_ITFDEFNUM(s)].goesGlobal)
        return 0;
    return 1;
}

// The function's call-graph node when whole-program information is kept for it (BottomOpt, and the node is the
// function's own or, under PGO, its original's), else NULL. c2 evaluates this test at every use, also where it
// then dereferences the result unconditionally (ItfSummarizeFuncInterf).
__forceinline static CGNODE* ItfWpaNode(SSR_FUNC* e)
{
    CGNODE* cg;
    if (!BottomOpt)
        return 0;
    cg = e->cg;
    if (!cg)
        return 0;
    if (e != cg->entry && (PogoMasterFlag != 1 || SSRF_ORIGENTRY(e) != cg->entry))
        return 0;
    return cg;
}
// CGNODE fields written by ItfSummarizeFuncInterf (bit n = n-th parameter, bit 0 = struct-return when present) [C]
#define CG_PARAMDEREFDST(cg) (*(SBV**)((char*)(cg) + 0x3c))  // parameters written through
#define CG_PARAMDEREFSRC(cg) (*(SBV**)((char*)(cg) + 0x40))  // parameters read through
#define CG_PARAMRETURNED(cg) (*(SBV**)&(cg)->wpa[6])        // 0x68 parameters whose value may be returned
// CGNODE.flags (0xb3) bit 0: writes no memory outside its parameters' PAS sets; bit 1: reads none [C use, I name]
#define CGF_NOUNKNOWNWRITES 0x1u
#define CGF_NOUNKNOWNREADS  0x2u
// CGNODE.wpa70 bit 0: no unknown writes (ignoring unknown-alias ones); bit 1: no unknown reads [C use, I name]
#define CG_WPA70_BYTE(cg) (*(u8*)&(cg)->wpa70)

// Stores the parameter set in the function's call-graph node
__forceinline static void ItfRecordParamsGoingGlobal(FUNC* f, SBV* bv)
{
    CGNODE* cg = ItfWpaNode(f->entry);
    if (cg)
        CG_PARAMSNOTGLOBAL(cg) = bv;
}

// FUNC.retSym is not a SYM here: its +0x10 is the SYM of the hidden return pointer whose PAS info interf keeps
// (ItfSummarizeFuncInterf 0x10b7f603, 0x10b7f869) [C use, I meaning]
#define FUNC_RETVAR(f) (*(SYM**)((char*)(f)->retSym + 0x10))
// instruction bytes +0x1c / +0x1d while interf runs: nonzero = skip the dst / src operands when summarizing
// (ItfCheckForDeadStorable, ItfSummarizeFuncInterf; +0x1c is part d's INSTR_AIV) [C use, I meaning]
#define INSTR_B1C(t) (*(u8*)&(t)->u.ins.seqno)
#define INSTR_B1D(t) (((u8*)&(t)->u.ins.seqno)[1])

// ItfCheckConservAggregatePasIndex as LTCG inlined it: c1 = bit 0, c2 = bit 1; both 1 when pas is not listed
__forceinline static void ItfCheckConservAggregatePasIndexInl(unsigned pas, int* c1, int* c2)
{
    AGGRPAS* a;
    for (a = (AGGRPAS*)AggregatePasIndices; a; a = a->next)
        if (a->pas == pas)
            break;
    if (!a) {
        *c1 = 1;
        *c2 = 1;
        return;
    }
    *c1 = a->flags & 1;
    *c2 = (a->flags >> 1) & 1;
}

#define MODULE_MDIMPORT(m)  (*(void***)((char*)(m) + 0x2f4))
#define MODULE_MDTYPES(m)   (*(MDTYPEENT***)((char*)(m) + 0x310))

#define MD_GETMEMBERREFPROPS(mdi) ((MDGETMEMBERREFPROPS)(*(void***)(mdi))[0x7c / 4])
#define MD_GETMEMBERPROPS(mdi)    ((MDGETMEMBERPROPS)(*(void***)(mdi))[0xe0 / 4])

// CGNODE trees of global SSRs (SsrTree*) kept by ItfFuncInterf2: written / read c2-created globals (all globals when
// KnownGlobMemSym has no PAS), and written / read user globals (part f's CG_MODTREE is wpa[2]) [C use, I meaning]
#define CG_DSTTREE(cg)      (*(void**)&(cg)->wpa[0])
#define CG_SRCTREE(cg)      (*(void**)&(cg)->wpa[1])
#define CG_USERDSTTREE(cg)  (*(void**)&(cg)->wpa[2])
#define CG_USERSRCTREE(cg)  (*(void**)&(cg)->wpa[3])
// CGNODE.wpa70 bit 2 / bit 3: CG_USERDSTTREE / CG_USERSRCTREE are exact (no asm, no unknown callee) [C use, I meaning]
// SSR_FUNC+0xb0 bit 0x200: under PGO, every call of the function is to a function with a body that has the bit
// (ItfFuncInterf2 sets it) [C use, I meaning]
#define SSRF_FLAGSB0(e) (*(u32*)((char*)(e) + 0xb0))

// One memory operand of ItfSummarizeFuncInterf's scan: a PAS index outside the parameters' sets (bvParamPas) is
// "unknown"; one inside that may alias anything is "unknown alias"
__forceinline static void ItfSummarizePasRef(unsigned pas, SBV* bvParamPas, int* unknown, int* unknownAlias)
{
    if (pas < FirstArrayPasIndex)
        *unknown = 1;
    else if (pas >= FirstValueNumber) {
        if (BvAggregatePasIndices && SbvTestBitCInl(BvAggregatePasIndices, pas)) {
            int c1, c2;
            ItfCheckConservAggregatePasIndexInl(pas, &c1, &c2);
            if (c1)
                *unknown = 1;
            if (c2)
                *unknownAlias = 1;
        } else if (!SbvTestBitCInl(bvParamPas, pas))
            *unknown = 1;
        else if (SbvTestBitCInl(BvUnknownAliasPas, pas))
            *unknownAlias = 1;
    }
}
/* ---- end of part g -------------------------------------------------------------------------------------------- */

/* ---- part d (pd.c, 0x10b77c10..0x10b7b220) ------------------------------------------------------------------ */

IL_CHK(PASRDLIST, sizeof(struct PASRDLIST) == 0x18);

#define SYM_ITF(s) ((ITFSYM*)(s)->pasList)
// DEFINFO.list04 is the def's points-at set (AddToPas) [C]
#define DI_PAS(d) (*(PASNODE**)&(d)->list04)
// leaf +0x10 of a dst operand while interf runs: its DefInfo index (0 = not tracked) (ItfSimulateAssignEffect,
// SetWorstPasForTrackingDef) [C]
#define LEAF_DEFNO(l) ((l)->u.leaf.globId)
// low byte of a defining instruction's +0x1c: the array-index value number (ComputeArrayIndexValue) [C]
#define INSTR_AIV(t) (*(u8*)&(t)->u.ins.seqno)

IL_CHK(ASMINFO, sizeof(struct ASMINFO) == 0x1c);

// SYM+0x38 of GlobMemSym, KnownGlobMemSym, UnknownGlobMemSym and SetSymList syms: the FBV of SYM numbers its set
// covers (ComputePointsAtSets) [C]
#define SYM_PASBV(s) (*(FBV**)&(s)->canon)

// SYM+0x30 of a deref SYM's base: deref SYMs it may alias (ComputeDefAliasesClosure) [C]
#define SYM_DEREFALIASES(s) (*(PASNODE**)&(s)->hshIndirNext)
// SbvSetBit(n, v) for a constant n < 64 with SbvGetOrAddNode inlined (ComputePointsAtSets)
__forceinline static void SbvSetBitLowInl(SBV* v, unsigned __int64 mask)
{
    SBVNODE* p = v->head;
    if (!p || p->base != 0) {
        p = SbvAlloc(v);
        p->base = 0;
        p->next = v->head;
        v->head = p;
    }
    p->bits |= mask;
}

#define EH_FUNCLET(t) (((ITFFUNCLET**)(t)->u.eh.aux)[1])

// A pointer SYM whose derefs may get their own PAS: a restrict pointer (FE attr 0x2000) or one WPA proved
// restrict (ItfGetDummyDefNo, GetDerefIndex, ProcessOprGoingGlobal inline this test)
__forceinline static int ItfIsRestrictInl(SYM* s)
{
    SYM* b = s->base;
    if (b->base->ssr && (b->fl7 & 0x20) && b->ssr && b->ssr->cls == 1 && (b->ssr->attr & 0x2000))
        return 1;
    if (WpaSymCanBeRestrict(s) && !(b->ssr->attr & 0x800000))
        return 1;
    return 0;
}

// SbvCreateFrom as LTCG inlined it (SbvCopy stays a call): SymReachingDefs
__forceinline static SBV* SbvCreateFromInl(SBV* src)
{
    int k = src->kind;
    SBV* v = rgbvFreeList[k];
    if (v) {
        rgbvFreeList[k] = *(SBV**)v;
        *(SBV**)v = 0;
    } else
        v = (SBV*)getmem(k, 8);
    v->kind = k;
    SbvCopy(src, v);
    return v;
}

// AddToPas (10b79390) as LTCG inlined it
__forceinline static PASNODE* AddToPasInl(PASNODE* list, SYM* s, int heap)
{
    PASNODE* p;
    if (s->kind == SK_FUNC || s->kind == SK_LABEL)
        return list;
    for (p = list; p; p = p->next)
        if (p->sym == s)
            return list;
    p = (PASNODE*)getmem(heap, 8);
    p->sym = s;
    p->next = list;
    return p;
}
/* ---- end of part d -------------------------------------------------------------------------------------------- */

/* ---- part b (pb.c, 0x10b73c20..0x10b754a0) ------------------------------------------------------------------ */

#define TUP_SCOPELIST(t) (*(USERSCOPELIST**)&(t)->u.ins.x20.operand)

#define ItfClosedBlocks ((ITFTUPNODE*)ItfTlClosedBlocks)
#define ArtificialDefList ((ITFTUPNODE*)ArtificialDefs)
// RestrictUserVars / UsedUnaliasedGlobals: {next, SYM*} lists, getmem(7, 8) (ComputeAddressTaken) [C]
#define RestrictUserVarList ((PASNODE*)RestrictUserVars)
#define UsedUnaliasedGlobalList ((PASNODE*)UsedUnaliasedGlobals)
// SYM+0x34 of a base local during ItfRepairScopes: the OPBLKSTART pragma of its scope [C]
#define SYM_ITFSCOPE(s) (*(TUPLE**)&(s)->pasList)
// FirstDerefSym (0x10d1166c) holds a SYM number, not a SYM* (AllocateSymAliasInfoStructs stores NextSymNum) [C]
#define FirstDerefSymNum ((unsigned)FirstDerefSym)
// BLOCK sets of the reaching-defs solver (ComputeReachingDefs 0x10b74e40), all SbvCreate(8) [C]
#define BLK_RDGEN(b)  (*(SBV**)&(b)->spGen)     // 0x2c defs generated
#define BLK_RDKILL(b) (*(SBV**)&(b)->spDef)     // 0x34 defs killed
#define BLK_RDIN(b)   (*(SBV**)&(b)->spX)       // 0x38 reaching in
#define BLK_RDOUT(b)  (*(SBV**)&(b)->spY)       // 0x3c reaching out
#define BLK_RDIN0(b)  ((b)->liveIn)             // 0x48 copy of in after the first pass
#define BLK_RDOUT0(b) ((b)->liveOut)            // 0x4c copy of out after the first pass

// SbvCmp(a, b) as LTCG inlined it (1 = equal)
__forceinline static int SbvCmpInl(SBV* a, SBV* b)
{
    SBVNODE* x = a->head;
    SBVNODE* y = b->head;
    while (y) {
        if (!x || y->base != x->base || y->bits != x->bits)
            return 0;
        y = y->next;
        x = x->next;
    }
    if (x == 0)
        return 1;
    return 0;
}

// ItfSetSymNum (10b85dd0) as LTCG inlined it
__forceinline static void ItfSetSymNumInl(SYM* s, unsigned num)
{
    ITFSYMNUM* p;
    SYM_ITFNUM(s) = num;
    for (p = ItfSymNums; p; p = p->next)
        if (p->sym == s)
            break;
    if (!p) {
        p = (ITFSYMNUM*)getmem(0, 0xc);
        p->sym = s;
        p->next = ItfSymNums;
        ItfSymNums = p;
    }
    p->num = num;
}
// TupInsertAfter / TupInsertBefore (tuple.obj) as LTCG inlined them into ComputeAddressTaken
__forceinline static void TupInsertAfterInl(TUPLE* a, TUPLE* b)
{
    b->u.h.next = a->u.h.next;
    a->u.h.next = b;
    b->u.ins.prev = a;
    b->u.h.next->u.ins.prev = b;
}
__forceinline static void TupInsertBeforeInl(TUPLE* a, TUPLE* b)
{
    b->u.ins.prev = a->u.ins.prev;
    a->u.ins.prev = b;
    b->u.h.next = a;
    b->u.ins.prev->u.h.next = b;
}
/* ---- end of part b -------------------------------------------------------------------------------------------- */

/* ---- part f (pf.c, 0x10b7d080..0x10b7f5d0) ------------------------------------------------------------------ */

IL_CHK(SETJMPLIST, sizeof(struct SETJMPLIST) == 0x14);
IL_CHK(FUNCINTERF, sizeof(struct FUNCINTERF) == 0x14);

// setjmp intrinsics (TINTRIN.intrin) [C values, I names]
#define INTRIN_SETJMP   0xdb
#define INTRIN_SETJMP3  0x11e
#define INTRIN_SETJMPEX 0x14c
#define IS_SETJMP_INTRIN(n) ((n) == INTRIN_SETJMP || (n) == INTRIN_SETJMP3 || (n) == INTRIN_SETJMPEX)

// SymSetAddrTaken (sym.obj 10bf0090; SymSetAddrTakenInl, part e) behind the "alone in its class" shortcut every
// interf caller has
__forceinline static void ItfSetAddrTakenInl(SYM* s)
{
    SYM* m;
    if (!s->base->equivNext)
        s->fl5 |= 2;
    else
        for (m = s->base; m; m = m->equivNext)
            m->fl5 |= 2;
}

// FbvCreate (bitvect.obj 10b04120) inlined
__forceinline static FBV* FbvCreateInl(int kind, unsigned nbits)
{
    FBV* v = (FBV*)rgbvFreeList[kind];
    if (v) {
        rgbvFreeList[kind] = (SBV*)v->bits;
        v->bits = 0;
    } else
        v = (FBV*)getmem(kind, 8);
    v->nbits = nbits;
    v->bits = (unsigned __int64*)getmem(kind, ((nbits + 63) >> 6) * 8);
    v->kind = kind;
    return v;
}

// FbvSetBit (10b04180) inlined
__forceinline static void FbvSetBitInl(unsigned n, FBV* v)
{
    v->bits[n >> 6] |= BIT_masks[n & 63];
}

// dst |= src, same size
__forceinline static void FbvOrInl(FBV* src, FBV* dst)
{
    unsigned __int64* d = dst->bits;
    unsigned __int64* s = src->bits;
    unsigned n = (src->nbits + 63) >> 6;
    do {
        *d++ |= *s++;
    } while (--n);
}

// TupMakeSym (tuple.obj 10bf1e70) inlined (TupAlloc stays a call)
__forceinline static TUPLE* TupMakeSymInl(unsigned opcode, TY ty, SYM* sym)
{
    TUPLE* t = TupAlloc(TK_SYM);
    t->u.h.opcode = opcode;
    t->u.h.type = ty;
    t->u.sym.u.sym = sym;
    return t;
}

// The call-graph node whose whole-program information applies to function f (its own, or the original's under
// PGO); 0 without BottomOpt
__forceinline static CGNODE* ItfGetCgNodeInl(SSR_FUNC* f)
{
    CGNODE* cg;
    if (BottomOpt && (cg = f->cg) != 0 && (f == cg->entry || (PogoMasterFlag == 1 && SSRF_ORIGENTRY(f) == cg->entry)))
        return cg;
    return 0;
}
// CGNODE+0x58: SSR tree of the globals the function (transitively) writes (SsrTreePopulateBvSyms) [C use, I meaning]
#define CG_MODTREE(cg) (*(void**)&(cg)->wpa[2])
/* ---- end of part f -------------------------------------------------------------------------------------------- */

/* ---- part c (pc.c, 0x10b754a0..0x10b77c10) ------------------------------------------------------------------ */

#define ConstDerefList ((ITFCONSTDEREF*)ConstDerefMap)

#define EH_AUX(t) ((ITFEHAUX*)(t)->u.eh.aux)
#define EHI_FLAGS10(e) (*(u32*)&(e)->f00[0x10])     // EH_INFO+0x10 bit 12: funclet summarised even without /EHs [C]

// except.c's try-record lookup by level, as LTCG inlined it (ICE except.c line 0x8b2)
__forceinline static ITFTRYREC* ItfFindTryRecInl(int state)
{
    ITFTRYREC* r;
    for (r = Trylist; ; r = r->next) {
        if (!r)
            C2_ICE(C2_SRCDIR L"except.c", 0x8b2);
        if (r->state == state)
            break;
    }
    return r;
}

// PAS of what an address leaf points at: the SSR's own index when the leaf's def takes a data address, else
// IndirPasAux on the register/symbol it copies (intrinsic operands, intrinsic 0x6f9)
__forceinline static unsigned ItfDefPasInl(TUPLE* leaf, unsigned pas, SBV* reach, BLOCK* b)
{
    TUPLE* a = leaf->u.sym.u.sym->def->u.instr.src;
    if (a->u.h.kind == TK_DATAADDR)
        pas = SSR_PASINDEX(a->u.sym.u.sym->base->ssr);
    else if (a->u.h.kind == TK_SYM || a->u.h.kind == TK_REG)
        pas = IndirPasAux(a->u.sym.u.sym, reach, pas, b, 0);
    return pas;
}

// A definition kills the reaching defs of every equivalent it covers, then reaches itself
__forceinline static void ItfKillAndGenInl(TUPLE* leaf, SBV* reach)
{
    SYM* s = leaf->u.sym.u.sym;
    SYM* e;
    for (e = s->base; e; e = e->equivNext)
        if (s->offset <= e->offset && e->offset + e->size <= s->offset + s->size)
            SbvMinus(SYM_ITF(e)->defs, reach);
    SbvSetBitInl(LEAF_DEFNO(leaf), reach);
}

// TupMakeSymSet (tuple.obj 10bf1d60) with TupAlloc and SbvSetBit fully inlined, as at most of
// ComputeReachesAndAliases' intrinsic sites (0x10b75b0e)
__forceinline static TUPLE* TupMakeSymSetInl(unsigned pas)
{
    TUPLE* t = TupSizeFreeList[0x1c];
    if (t) {
        TupSizeFreeList[0x1c] = t->u.h.next;
    } else if ((t = TupSizeFreeList[0x20]) != 0) {
        TupSizeFreeList[0x20] = t->u.h.next;
    } else {
        t = (TUPLE*)getmem(0, 0x1c);
        goto made;
    }
    memset(t, 0, 0x1c);
made:
    t->u.h.kind = TK_SYMSET;
    t->u.h.opcode = OPSYMSET;
    t->u.h.type = 0x8000;
    t->u.set.value = pas;
    if (PasReferencedByIndirOrSymset)
        SbvSetBitInl(pas, PasReferencedByIndirOrSymset);
    return t;
}

// TupMakeSymSet inlined with TupAlloc and SbvGetOrAddNode left as calls (0x10b766b8)
__forceinline static TUPLE* TupMakeSymSetCInl(unsigned pas)
{
    TUPLE* t = TupAlloc(TK_SYMSET);
    t->u.h.opcode = OPSYMSET;
    t->u.h.type = 0x8000;
    t->u.set.value = pas;
    if (PasReferencedByIndirOrSymset)
        SbvSetBitGInl(pas, PasReferencedByIndirOrSymset);
    return t;
}
/* ---- end of part c -------------------------------------------------------------------------------------------- */

/* ---- part h (ph.c, 0x10b83030..0x10b85e10) ------------------------------------------------------------------ */

// SYM+0x34 during ItfCSERefineInfo: the value number of the symbol's current value (0 = none) [C]
#define SYM_CSEVAL(s) (*(unsigned*)&(s)->vinfo)
// valueTable: 0x100 16-byte entries (getmem(7, 0x1000)), valueCounter = next free (1 = empty) [C]
enum { CSEV_FREE = 0, CSEV_CONST = 1, CSEV_SYM = 2, CSEV_OP = 3, CSEV_CODEADDR = 4, CSEV_DATAADDR = 5, CSEV_INDIR = 6 };

#define CseValues ((CSEVALUE*)valueTable)
// symValued: SYMs given a value number, {next, sym} nodes getmem(7, 8); symValuedLast = the first one pushed
// (the tail), symValuedFreedList = recycled nodes [C]
#define SymValuedList ((PASNODE*)symValued)
#define SymValuedLast ((PASNODE*)symValuedLast)
#define SymValuedFree ((PASNODE*)symValuedFreedList)

#define PeqIndirs ((PEQINDIR**)peqIndirTable)

#define MgdFieldList ((MGDFIELD*)ManagedFieldOffsets)
// AggregatePasIndices node (part g's AGGRPAS): +8 the member PAS set, +0xc the sum of the members [C]
#define AGGR_BV(a)    ((a)->members)
#define AGGR_SUM(a)   (*(int*)&(a)->fc)
#define AggrPasList ((AGGRPAS*)AggregatePasIndices)
// TupCallTargetSsr (tuple.c) as LTCG inlined it: the called function's SSR, 0 when unknown
__forceinline static SSR* ItfCallTargetSsrInl(TUPLE* t)
{
    TUPLE* target = t->u.instr.src;
    SSR* s;
    if (target->u.h.kind == TK_CODEADDR)
        return target->u.sym.u.ssr;
    if (!((1 << target->u.h.kind) & 0x1e))
        return 0;
    s = target->u.reg.sym->base->ssr;
    if (!s || !(s->attr & 0x400))
        return 0;
    return s;
}
// A defined function other than the current one whose whole-program summary is kept (flags50 bit 1)
__forceinline static int ItfIsSummarizedCalleeInl(SSR* s)
{
    return BottomOpt && s && s != (SSR*)Entry && s->cls == 4 && (s->attr & 0x4000)
        && (((SSR_FUNC*)s)->flags50 & 2);
}
// An argument leaf: a register/symbol whose single def is an OPARG / OPMBARG; returns that def
__forceinline static TUPLE* ItfArgDefInl(TUPLE* a)
{
    TUPLE* d;
    if (((1 << a->u.h.kind) & 6) && (d = a->u.reg.sym->def) != 0
        && (d->u.h.opcode == OPARG || d->u.h.opcode == OPMBARG))
        return d;
    return 0;
}
// SsrTreeFindSymInTree (misc.obj 10ba50e0) inlined one level
__forceinline static int SsrTreeFindSymInTreeInl(SSRTREE* tree, SSR* ssr)
{
    SSRTREELIST* l;
    if (tree->syms && SbvTestBitInl(tree->syms, ssr->key))
        return 1;
    for (l = tree->kids; l; l = l->next)
        if (SsrTreeFindSymInTree(l->tree, ssr))
            return 1;
    return 0;
}
// ItfNewPAS (10b72bf0) as LTCG inlined it
__forceinline static unsigned ItfNewPASInl(unsigned pas, long off, unsigned size)
{
    PASMAPENT* m;
    if (Globopt_flag && !FWvmSafe && InterfIsBuilt && pas >= NextPasIndex) {
        m = &PASMap[pas - NextPasIndex];
        return ItfNewPASAux(m->valnum, off + m->offset, size, m->pas, pas, 0);
    }
    return pas;
}
/* ---- end of part h -------------------------------------------------------------------------------------------- */
#ifdef __cplusplus
}
#endif
#endif
