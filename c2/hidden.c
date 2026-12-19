// Stand-in, not one of the original's modules. /LTCG folds a parameter that gets the same constant from every caller and drops
// the argument; the original passes the constants of the functions below all the same, so other callers existed when the
// convention was chosen. A call in a branch that is removed later is enough (docs/c2/ltcg.md 2.4). the hidden_callers() call in
// the DLL's entry point is such a branch: nothing of this file is in the DLL.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201 4312 4311)
extern int hidden_value;
void __fastcall GoptSingleUseCpropUse(SYM* s, TUPLE* leaf, TUPLE* instr, u8 merge);
void __fastcall GoptSingleUseCpropDef(SYM* s, TUPLE* leaf, TUPLE* instr, u8 merge);
TUPLE* __fastcall GoptSummarizeExpression(TUPLE* t, u8 noDsts, u8 callSrcs, u8* hasCall);
int __fastcall WpaSymIsRestrict(SYM* s, int x);
int hidden_value;

__declspec(noinline)
void __fastcall hidden_callers(void)
{
    int h = hidden_value;

    GoptSingleUseCpropUse((SYM*)h, (TUPLE*)h, (TUPLE*)h, (u8)h);   // not in modules.h
    GoptSingleUseCpropDef((SYM*)h, (TUPLE*)h, (TUPLE*)h, (u8)h);   // not in modules.h
    GoptSummarizeExpression((TUPLE*)h, (u8)h, (u8)h, (u8*)h);   // not in modules.h
    GrgGetOpeqDst((TUPLE*)h, (unsigned char)h);
    LtcgGetNextCOFFSym((unsigned long*)h, (unsigned int)h);
    MscPow((unsigned long)h, (int)h);
    MscOpcodeAddr((TUPLE*)h, (int)h, (unsigned char)h);
    MscNewLeafForLVO((SYM*)h, (SYM*)h, (int)h, (TUPLE*)h, (TUPLE*)h);
    ModMarkWeakEntryReferenced((SSR*)h, (int)h);
    MsTryOption((int)h, (msnode*)h, (MulOp)h, (int)h);
    MsCreateMulHi((unsigned short)h, (TUPLE*)h, (TUPLE*)h, (TUPLE*)h, (TUPLE*)h);
    symadd((SSR*)h, (int)h);
    walk_syms_with_context((void*)h, (int)h, (void*)h);
    identify_initsyms((SYMLIST*)h);
    BinHeaderGetIl((char*)h, (ILMAP*)h);
    RdrPreHoistTuples((TUPSTACK*)h, (TUPLE*)h);
    StkBuildFreshStack((FUNC*)h, (int)h);
    TupRemoveVolatilePASes((TUPLE*)h, (int)h);
    TupGetCallDescr((void*)h, (void*)h);
    TupMakeTupList((unsigned)h, (TY)h);
    TupMakeExit((int)h);
    WpaBUTupUsedInRestrictSafeContextOnly((TUPLE*)h, (int)h, (int)h, (int)h);
    WpaSymIsRestrict((SYM*)h, (int)h);   // not in modules.h
    ExitP2((int)h);
    LoMapI64Early((TUPLE*)h, (unsigned char)h);
    coff_fixoffset((int)h, (SSR*)h);
    precanon_CxxEH((FUNC*)h, (int)h, (int)h);
    SehGetScopeGotoLabel((TUPLE*)h, (TUPLE*)h, (int)h, (void*)h);
    WvmLowerSrcIndir((TUPLE*)h, (TUPLE*)h, (int)h);
    WvmLoGetFuncDescrSym((SSR*)h, (unsigned char)h);
    WvmMakeCall((unsigned long)h, (unsigned short)h, (TUPLE*)h, (unsigned char)h, (CALLDESCR*)h);
    WvmMdCreateParam((FUNC*)h, (char *)h, (unsigned int)h);
    PogoModuleDone((int)h);
    PogoAllocProbeInfo((int)h);
    PogoAddBranchStatus((CALLSITE*)h, (unsigned)h, (unsigned char)h, (unsigned)h, (unsigned)h, (unsigned)h);
    PogoFgDynInstrDelta((FUNC*)h, (char*)h);
    PogoSbInitLive((BLOCK*)h, (SBV*)h);
    new_assocseg((int)h, (SYMBOL*)h, (SYMBOL*)h);
    CoffPatchMbyte((char*)h, (unsigned)h, (unsigned)h);
    assert((unsigned short*)h, (int)h);
    IMetaAddNewMemberRef((CILMETASCOPE*)h, (char*)h, (unsigned long)h, (unsigned long)h, (struct tagCORSIG*)h, (struct tagCORSIG*)h, (struct tagCORSIG**)h, (unsigned int*)h, (unsigned char)h, (unsigned char)h, (unsigned int)h);
    PogoProbeIntrinsicLoop((BLOCK*)h, (BLOCK*)h, (i64)h, (int)h);
    PogoFgFixJccToJcc((TUPLE*)h, (TUPLE*)h, (int)h);
    PogoPrepOutputValueData((unsigned*)h, (void*)h, (void*)h, (unsigned long)h);
    MSILBinaryOp((TUPLE*)h, (unsigned long)h, (TUPLE*)h, (int)h, (int)h);
    MSILConv((TUPLE*)h, (unsigned short)h, (TUPLE*)h, (int)h, (int)h, 0);
    MSILStoreIndir((TUPLE*)h, (unsigned short)h, (TUPLE*)h, (unsigned char*)h, (int*)h, (int)h);
    MSILLoadElem((TUPLE*)h, (unsigned short)h, (TUPLE*)h, (int)h);
    MSILStoreElem((TUPLE*)h, (unsigned short)h, (TUPLE*)h, (int)h);
    MSILBuildLocalSyms((FUNC*)h, (unsigned int*)h, (unsigned int*)h, (struct tagCORSIG**)h, (int)h, (int)h, (char**)h);
    MSILInit((struct tagMOD*)h, (unsigned short*)h, (struct tagSYMBOL**)h, 0);
    PogoCgDontProfile((SSR_FUNC*)h);
    LiModuleBegin((unsigned short*)h);
    PogoFgCheckCountsAux((FUNC*)h, (int)h);
    SsaThreadKillActions((TUPLE*)h, (OPTRENAME*)h, (int)h);
    PogoGetProfileCount((unsigned)h, (i64*)h);
    WpaTDCollectSSABasedInfo((FUNC*)h, (int)h, (int)h, (int)h);
    CiCreateNativeEntrySymbol((SSR_FUNC*)h, (int)h);
    PogoFgMergeBlockInternal((FUNC*)h, (BLOCK*)h, (BLOCK*)h, (int)h);
}
