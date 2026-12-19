// Prototypes of every c2.dll function the subsystem headers (bitvect.h tuple.h opt.h regalloc.h) and c2.h's
// "other modules" block don't declare, grouped by obj (work/index/c2.dll.csv) in address order, then extern
// globals. Each prototype is the one its module defines (merged from the modules' local declaration blocks by
// work/decomp/integ/merge_decls.py). Comment: VA and the `regs:` convention LTCG gave it, where read.
#ifndef C2_MODULES_H
#define C2_MODULES_H
#ifdef __cplusplus
extern "C" {
#endif

// ---- addr.obj
void __fastcall AddrModes(FUNC* f);  // 0x10c09cf0
void __fastcall BuildAddr(TUPLE* def, TUPLE* instr, TUPLE* leaf, long disp, TUPLE* (__fastcall* repl)(TUPLE*, TUPLE*, TUPLE*));
    // 0x10c09ea0
void __fastcall LoadIndirs(TUPLE* t);  // 0x10c0b560
int __fastcall AdrKilledBetween(TUPLE* start, TUPLE* leaf, TUPLE* end, SYM* reg);  // 0x10c0b5c0
TUPLE* __fastcall AdrFoldLea(TUPLE* mem, TUPLE* instr);  // 0x10c0b640

// ---- bp.obj
int __fastcall BpIsExitBlock(LOOP* l, BLOCK* b);  // 0x10c727a0
int __fastcall BpLoopBranchHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c727c0
int __fastcall BpCmpHeuristicTemplate(BLOCK* b, int (__fastcall* helper)(TUPLE*));  // 0x10c72820
int __fastcall BpPointerHeuristicHelper(TUPLE* t);  // 0x10c728a0
unsigned char __fastcall BpGetCondCode(TUPLE* t);  // 0x10c72980
int __fastcall BpPointerHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c729a0
int __fastcall BpIsNot0Result(TUPLE* t);  // 0x10c72a10
int __fastcall BpOpcodeHeuristicHelper(TUPLE* t);  // 0x10c72af0
int __fastcall BpOpcodeHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c72d00
int __fastcall BpLoopExitHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c72d70
int __fastcall BpLoopHeaderHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c72db0
int __fastcall BpGuardHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c72e70
int __fastcall BpReturnHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c72f00
int __fastcall BpCallHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c73030
int __fastcall BpIsRareCall(TUPLE* call);  // 0x10c73120
int __fastcall BpRareCallHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c731c0
int __fastcall BpStoreHeuristic(BLOCK* b, BLOCK* s1, BLOCK* s2);  // 0x10c732e0
void __fastcall PogoFindPostDominators(FUNC* f);  // 0x10c73460
void __fastcall propagate_freq(BLOCK* b, BLOCK* head);  // 0x10c736f0
void __fastcall BpMarkReachedFrom(FUNC* f, BLOCK* x);  // 0x10c738b0
void __fastcall BpProcessLoop(FUNC* f, LOOP* l);  // 0x10c73910
void __fastcall BpAnnotateBranchTuple(TUPLE* t, BLOCK* b);  // 0x10c73950
void __fastcall BpAnnotateSwitchTuple(TUPLE* t, BLOCK* b);  // 0x10c739a0
void __fastcall BpBlockProbabilities(BLOCK* b);  // 0x10c73a40
void __fastcall BpComputeFlowgraphPogoProbabilities(FUNC* f);  // 0x10c73d60
void __fastcall BpComputeFlowgraphProbabilities(FUNC* f);  // 0x10c73df0

// ---- cap.obj
TUPLE* __fastcall CapChangeSDSUtoSDMU(TUPLE* t);  // 0x10cc2090
void __fastcall CapInsertProbes(FUNC* f);  // 0x10cc2120

// ---- cg.obj
CGNODE* __fastcall CgFindNode(SSR* s);  // 0x10b05240
CGNODE* __fastcall CgAddNode(SSR* s);  // 0x10b05260
void __fastcall CgRemoveNode(CGNODE* n);  // 0x10b052b0
void __fastcall CgAddCallee(CGNODE* n, SSR* callee, unsigned count);  // 0x10b05340
void __fastcall CgAddCaller(SSR* callee, CGNODE* n);  // 0x10b05410
void __fastcall CgAddVirtualCallee(CGNODE* n, SSR* callee);  // 0x10b05470
void __fastcall CgRemoveCallees(CGNODE* n);  // 0x10b05510
void __fastcall CgRemoveCallee(CGNODE* n, SSR* callee);  // 0x10b055c0
void __fastcall CgRemoveCaller(CGNODE* n, SSR* caller);  // 0x10b05660
void __fastcall CgBuildCallGraph(void);  // 0x10b056b0
void __fastcall CgIdentifyNodeRecursion(CGNODE* n, CGCSTACK* st);  // 0x10b058c0
CGCALLEE** __fastcall CgCalleeStackTop(CGCSTACK* st);  // 0x10b05a20
void __fastcall CgCalleeStackPush(CGCSTACK* st, CGCALLEE* c);  // 0x10b05a40
void __fastcall CgIdentifyRecursion(void);  // 0x10b05a90
void __fastcall CgMarkInstantiateAndPropagate(SSR* s0, int ltcgAll);  // 0x10b05ae0
void __fastcall CgPropagateInstantiate(void);  // 0x10b05b60
void __fastcall CgBottomUpOrder(int sortInit);  // 0x10b05bd0
void __fastcall CgRemoveUnreachable(void);  // 0x10b05de0
int __fastcall CgPropagateReferenced(CGNODE* n);  // 0x10b060a0
unsigned char __fastcall CgCanForceDoubleAlign(FUNC* f);  // 0x10b06130
void __fastcall CgPropagateCannotForceDoubleAlign(CGNODE* n);  // 0x10b06190
void __fastcall CgAnnotateEdgeWeight(CGNODE* caller, TUPLE* call, int depth);  // 0x10b061d0
void __fastcall CgEnumCallGraph(CGNODE* n);  // 0x10b06250
CGWEDGE* __fastcall CgGetCallerEdge(CGNODE* n);  // 0x10b062b0
CGWEDGE* __fastcall CgGetCalleeEdge(CGNODE* n);  // 0x10b062d0
CGWEDGE* __fastcall CgGetCallGraphEdge(CGNODE* callee, CGNODE* caller);  // 0x10b062f0
void __fastcall CgAddCallGraphEdge(CGNODE* caller, CGNODE* callee, int x, unsigned short rec);  // 0x10b06330
void __fastcall CgDoubleAlignInit(void);  // 0x10b063f0
int __fastcall CgDoubleAlignCollectInfo(FUNC* f);  // 0x10b06560
void __fastcall CgAnnotateCallGraph(FUNC* f);  // 0x10b06930
void __fastcall CgComputeAccumWeight(void);  // 0x10b06a10
void __fastcall CgFinalDoubleAlignDecision(void);  // 0x10b06b00
void __fastcall CgHoistForceAlign(void);  // 0x10b06d90
void __fastcall CgRecursiveNodeDoubleAlign(CGNODE* n);  // 0x10b06ee0
void __fastcall CgNewDoubleAlignDecision(void);  // 0x10b06f90
void __fastcall CgAddToOrderList(SSR* s);  // 0x10b071e0
void __fastcall CgReverseOrderList(void);  // 0x10b07220
void __fastcall CgMoveCallees(CGNODE* from, CGNODE* to);  // 0x10b07260

// ---- cgintrin.obj
void __fastcall CgiRemoveConstArg(TUPLE* t, TUPLE* arg);  // 0x10c0ba70
int __fastcall blkmovOverlap(TUPLE* t);  // 0x10c0baa0
TUPLE* __fastcall generateCall(TUPLE* t, unsigned short intrin, int unused);  // 0x10c0bb00
void __fastcall addSrcTmpViaSideEffect(TUPLE* t, unsigned short unused, unsigned long reg);  // 0x10c0bc30
void __fastcall addDstTmpViaSideEffect(TUPLE* t, unsigned short unused, unsigned long reg);  // 0x10c0bcd0
TUPLE* __fastcall intrinsicOpcodeWithGFx(TUPLE* t, unsigned long opc);  // 0x10c0bd60
void __fastcall setSrcAndDefReg(unsigned long reg, TUPLE* leaf, TUPLE* instr);  // 0x10c0be10
TUPLE* __fastcall gen_intrin(TUPLE* t, int allowCall);  // 0x10c0be60
void __fastcall CgiExpandLockedLogical(TUPLE* t, TUPLE** args);  // 0x10c0e7c0
void __fastcall CgiExpandLocked(TUPLE* t, TUPLE** args);  // 0x10c0eae0
TUPLE* __fastcall CgiExpandLocked64(TUPLE* t);  // 0x10c0f120
TUPLE* __fastcall CgiExpandMBARG(TUPLE* t, TUPLE** args);  // 0x10c0ff90
void __fastcall CgiExpandMBALLO(TUPLE* t, TUPLE** args);  // 0x10c101a0
TUPLE* __fastcall CgiExpandSETJMP(TUPLE* t, TUPLE** args);  // 0x10c10530
void __fastcall CgiExpandOUTP(TUPLE* t, TUPLE** args);  // 0x10c10710
void __fastcall CgiExpandINP(TUPLE* t, TUPLE** args);  // 0x10c108d0
void __fastcall CgiExpandREP_INOUT(TUPLE* t, unsigned short ty, TUPLE** args, unsigned long opcode);
    // 0x10c10a40
TUPLE* __fastcall CgiExpandIABS(TUPLE* t, TUPLE** args);  // 0x10c10d20
void __fastcall make_stinst(TUPLE* where, int size, TUPLE** src, TUPLE** dst, int direct, int off, int last, unsigned pasDst, unsigned pasSrc, int useExtraTmp, enum BLKMOVXMMCOPY kind);
    // 0x10c10e30
TUPLE* __fastcall CgiExtraTmpregDst(TUPLE* instr, SYM* sym, int define);  // 0x10c11100
void __fastcall CgiColorTmpregs(TUPLE* use, TUPLE* r);  // 0x10c111b0
void __fastcall CgiColorTmpregsDst(TUPLE* instr, TUPLE* y, TUPLE* r, SYM* oldReg);  // 0x10c11230
TUPLE* __fastcall make_string_instr(unsigned long opcode, int type, TUPLE** dstLeaf, TUPLE** srcLeaf, TUPLE** cnt, TUPLE* where, unsigned keep, unsigned pasDst, unsigned pasSrc);  // 0x10c112b0
    // 0x10c112b0
TUPLE* __fastcall do_blksetval(TUPLE* where, TUPLE* valueLeaf, int size, unsigned long count, SYM* sym);
    // 0x10c115f0
TUPLE* __fastcall force_regarg(TUPLE* leaf, TUPLE* where, SYM* reg);  // 0x10c11890
TUPLE* __fastcall MakeStinstOpr(TUPLE* base, unsigned short ty, int disp, unsigned pas);  // 0x10c11920
TUPLE* __fastcall intrinsicToCall(TUPLE* t);  // 0x10c11970
int __fastcall CgiBlkMovUnrollWorthIt(unsigned long bytes, unsigned long chunk, int hasTail);  // 0x10c11b70
void __fastcall CgiBlkMovLegalizeSdsu(TUPLE* leaf, TUPLE* where, TUPLE** out, int mode);  // 0x10c11bc0
void __fastcall CgiBlkMovLegalizeOpr(TUPLE* opr, TUPLE* where, TUPLE** out, int mode);  // 0x10c11ce0
enum BLKMOVXMMCOPY __fastcall CgiBlkMovUseXmm(TUPLE* instr, TUPLE* dstArg, TUPLE* srcArg, int bytes, int fixedSize, int* chunk, int* count, int noAlign);
    // 0x10c11ed0
void __fastcall blkmovbody(unsigned long nbytes, TUPLE* cntLeaf, TUPLE* cntVal, TUPLE* dst, TUPLE* src, int constCount, int scaled, int elem, int isSet, TUPLE* t, int rem, int unused1, int unused2, int unused3);  // 0x10c121b0
    // 0x10c121b0
TUPLE* __fastcall CgiHandleIntrinsicReturn(TUPLE* instr, TUPLE* ret, int unused);  // 0x10c12e20
void __fastcall do_strcat(TUPLE* t, TUPLE** args, int isWide);  // 0x10c12f20
TUPLE* __fastcall do_strlen2(TUPLE* t, TUPLE* strLeaf, TUPLE** out, enum STRLEN_MODE mode, int isWide, int pasKind, int unused);
    // 0x10c132c0
TUPLE* __fastcall tmpreg_instr(unsigned long opcode, TUPLE** leaf, TUPLE** other, TUPLE* where);  // 0x10c13a60
    // 0x10c13a60
TUPLE* __fastcall tmpreg_mov(unsigned short ty, TUPLE* where, TUPLE* dst, TUPLE* src);  // 0x10c13b50
TUPLE* __fastcall CgiIntrin(FUNC* f, TUPLE* t);  // 0x10c13bb0
void __fastcall IntrinRegarg(TUPLE* t);  // 0x10c13f90
void __fastcall CgiInsertSideEffect(TUPLE* leaf);  // 0x10c14100
int __fastcall CgiCheckForLargeTypeCoverage(SYM* base, int* flag);  // 0x10c14170
void __fastcall do_blkmov(TUPLE* t, TUPLE** args, int align, int isSet, int unusedFlag);  // 0x10c14330
TUPLE* __fastcall CgiStructOp(TUPLE* t);  // 0x10c14920
TUPLE* __fastcall struct_mov(TUPLE* t);  // 0x10c14950
TUPLE* __fastcall struct_arg(TUPLE* t);  // 0x10c14b60
TUPLE* __fastcall make_memcpy(TUPLE* dstAddr, TUPLE* a, TUPLE* b, TUPLE* size, TUPLE* where, unsigned pasD, unsigned pasS, void (__fastcall* insert)(TUPLE*, TUPLE*));
    // 0x10c14bf0
TUPLE* __fastcall map_addr(TUPLE* t, TUPLE* unused, TUPLE* (__fastcall* fn)(TUPLE*, TUPLE*, TUPLE*));
    // 0x10c14c70
TUPLE* __fastcall make_2dst(unsigned long opcode, unsigned short ty, TUPLE* dstOrg, TUPLE** src, TUPLE* where);
    // 0x10c14cd0
void __fastcall do_strcmp(TUPLE* t, TUPLE** args, int isWide);  // 0x10c14db0
TUPLE* __fastcall make_str_cmp(TUPLE* a, TY ty, TUPLE* b, long off, TUPLE* target, TUPLE* where, TUPLE** cmpOut);
    // 0x10c152e0
TUPLE* __fastcall do_alloca(TUPLE* t);  // 0x10c154a0
void __fastcall do_memcmp(TUPLE* t);  // 0x10c15620
TUPLE* __fastcall CgiGenSBBs(TUPLE* t);  // 0x10c15b90
TUPLE* __fastcall CgiAppendCCDst(TUPLE* t);  // 0x10c15d00
TUPLE* __fastcall CgiChangeToCall(TUPLE* t);  // 0x10c15d70
TUPLE* __fastcall DetermineMBAlloPos(TUPLE* t);  // 0x10c15e10
void __fastcall CgiExpandHardIntrin(FUNC* f, TUPLE* t);  // 0x10c160e0
int __fastcall CgiFinalLowerHardIntrin(TUPLE* t);  // 0x10c16b00
void __fastcall CgiForceMMXSource(TUPLE* user, TUPLE* src, unsigned short ty);  // 0x10c174e0
TUPLE* __fastcall CgiExpandMMIntrin(TUPLE* t);  // 0x10c17590
TUPLE* __fastcall CgiExpandMMPrefetch(TUPLE* t);  // 0x10c1a8c0
TUPLE* __fastcall CgiExpandKNIGetCSR(TUPLE* t);  // 0x10c1aa30
TUPLE* __fastcall CgiExpandKNISetCSR(TUPLE* t);  // 0x10c1ab40
TUPLE* __fastcall CgiPrepMMXArgument(TUPLE* t, TUPLE* arg);  // 0x10c1ace0
TUPLE* __fastcall CgiMakeFLDTemp(unsigned short ty, TUPLE* t);  // 0x10c1ada0
void __fastcall CgiExpandHardBitTestIntrin(unsigned long opcode, TUPLE* t);  // 0x10c1ae20
TUPLE* __fastcall CgiBitTest(TUPLE* t, TUPLE** args);  // 0x10c1aeb0
TUPLE* __fastcall CgiExpandBswap(TUPLE* t);  // 0x10c1b580
TUPLE* __fastcall CgiReaderRot64(FUNC* f, TUPLE* t);  // 0x10c1baf0
TUPLE* __fastcall CgiExpandRot64Swap(TUPLE* t);  // 0x10c1c170
TUPLE* __fastcall CgiExpandRot64(TUPLE* t);  // 0x10c1c3f0
TUPLE* __fastcall CgiExpandAbs64(TUPLE* t);  // 0x10c1caf0
void __fastcall CgiLogicalHardIntrin(unsigned long opcode, TUPLE* t);  // 0x10c1d210
void __fastcall CgiRemoveEspUse(TUPLE* def);  // 0x10c1d540
void __fastcall CgiReadWriteFS(TUPLE* t, TUPLE** args, unsigned short ty, int write);  // 0x10c1d570
void __fastcall CgiLowerHardIncAddFS(unsigned short ty, TUPLE* mem, TUPLE* addend, TUPLE* where);
    // 0x10c1d760
void __fastcall CgiLowerIncAddFS(unsigned short ty, TUPLE* offLeaf, TUPLE* t, TUPLE* addend);  // 0x10c1d7c0
void __fastcall CgiBitScan(TUPLE* t, TUPLE** args);  // 0x10c1d950
TUPLE* __fastcall CgiExpandSqrt(TUPLE* t);  // 0x10c1dcc0
TUPLE* __fastcall CgiExpandAbs(TUPLE* t);  // 0x10c1de10
void __fastcall CgiProcessPtrArg(TUPLE* arg, TUPLE* t);  // 0x10c1e160
unsigned short __fastcall CgiGetIntrinMemOpType(TUPLE* t);  // 0x10c1e3e0
int __fastcall CgiIsUnalignedIntrin(TUPLE* t);  // 0x10c1e520
void __fastcall CgiExpandIntrinPeep(TUPLE* t);  // 0x10c1e550
char* __fastcall CgiGetLibmName(TUPLE* t);  // 0x10c1e740
TUPLE* __fastcall CgiSseExpandFloor(TUPLE* t);  // 0x10c1e780
TUPLE* __fastcall CgiExpandInvlpg(TUPLE* t);  // 0x10c1ee60
TUPLE* __fastcall CgiExpandWriteMsr(TUPLE* t);  // 0x10c1ef80
TUPLE* __fastcall CgiExpandRdReg(TUPLE* t);  // 0x10c1f130
TUPLE* __fastcall CgiMovs(TUPLE* t, unsigned short ty);  // 0x10c1f4f0
TUPLE* __fastcall CgiStos(TUPLE* t, unsigned short ty);  // 0x10c1f730
void __fastcall CgiReadCR(TUPLE* t, unsigned long reg);  // 0x10c1f950
void __fastcall CgiWriteCR(TUPLE* t, unsigned long reg);  // 0x10c1f9f0
void __fastcall CgiReadEflags(TUPLE* t);  // 0x10c1fb00
void __fastcall CgiWriteEflags(TUPLE* t);  // 0x10c1fc30
void __fastcall CgiReadDR(TUPLE* t);  // 0x10c1fdc0
void __fastcall CgiWriteDR(TUPLE* t);  // 0x10c1fe30
void __fastcall CgiCpuid(TUPLE* t);  // 0x10c1fea0
void __fastcall CgiCallersEflags(TUPLE* t);  // 0x10c204e0
void __fastcall CgiSegmentLimit(TUPLE* t);  // 0x10c20640
TUPLE* __fastcall CgiGetFlConstTup(int size, double d, float f);  // 0x10c20780
int __fastcall CgiCanLegalizeBlkMovOperand(TUPLE* l);  // 0x10c20820
TUPLE* __fastcall CgiOverflowCheck(TUPLE* t);  // 0x10c20860
void __fastcall CgiAdjustThis(TUPLE* t);  // 0x10c20b60
void __fastcall CgiSimpleIntrinsicMemoryBarrier(TUPLE* t, unsigned short ty, unsigned long opcode);  // 0x10c20be0
void __fastcall CgiLidtSidt(TUPLE* t, unsigned long op, TY ty);  // 0x10c20c40
void __fastcall CgiVmInstr(TUPLE* t, unsigned long opcode);  // 0x10c20df0
void __fastcall CgiInvlpga(TUPLE* t);  // 0x10c20ec0

// ---- cinfo.obj
SSR* __fastcall CiGetFormalDescrSym(SSR_FUNC* s, int flag);  // 0x10b07390
void __fastcall CiEmitM2NandN2Mentries(SSR_FUNC* s);  // 0x10b07430
SSR* __fastcall CiChangeManagedEntryToUnmanaged(SSR_FUNC* n, SSR_FUNC* m, int emit);  // 0x10b07480
SSR* __fastcall CiCreateNativeEntrySymbol(SSR_FUNC* s, int flag);  // 0x10b07610
void __fastcall CiEmitManagedToNativeEntryAddrData(SSR_FUNC* s);  // 0x10b07840
SSR* __fastcall CiCreateUnmanagedEntryDataSymbol(SSR_FUNC* s, int kind);  // 0x10b078b0

// ---- code.obj
int __fastcall csize(TUPLE* t);  // 0x10c20fb0
int __fastcall decode(int emit, TUPLE* t, unsigned char* buf, unsigned off, SSR* seg);  // 0x10c21010
void __fastcall ea(TUPLE* t, int regfield);  // 0x10c22780
int __fastcall get_mod(TUPLE* a, TUPLE* unused, int* sizeout);  // 0x10c229d0
int __fastcall immed(TUPLE* op, int size, int sext, int unused);  // 0x10c22ac0
void __fastcall immedcall(TUPLE* op, int size);  // 0x10c22df0
void __fastcall value(long v, int size);  // 0x10c22e60

// ---- codew.obj
int __fastcall WvmDecode(TUPLE* t, char* buf, long base, int fixup);  // 0x10c74420
int __fastcall WvmEmitFunctionHeader(FUNC* f, long base);  // 0x10c74760
void __fastcall WvmEmitEITForSEH(FUNC* f, long base);  // 0x10c74840
void __fastcall WvmEmitEITForEH(FUNC* f, long base);  // 0x10c74a40
void __fastcall WvmEmitEITRecord(unsigned end2, unsigned end1, unsigned kind, unsigned start1, unsigned start2, unsigned token, int hasToken, SSR* sym);
    // 0x10c74c10
void __fastcall WvmCoApplyFixup(TUPLE* operand, long off);  // 0x10c74cb0
void __fastcall WvmCoGenCallFixup(TUPLE* t, long off);  // 0x10c74d30
long __fastcall CoGetBranchOffset(TUPLE* t, long base);  // 0x10c74db0
void __fastcall WvmOptimizeOpcodes(FUNC* f);  // 0x10c74dd0

// ---- coff.obj
void __fastcall coff_start(void);  // 0x10b07b10
void __fastcall coff_closesection(SYMBOL* seg);  // 0x10b07e20
void __fastcall coff_end(void);  // 0x10b07e60
void __fastcall coff_initfunc(SYMBOL* s, int stdFpo);  // 0x10b080b0
void __fastcall coff_setsection(SYMBOL* seg);  // 0x10b08360
void __fastcall coff_entry(SYMBOL* s);  // 0x10b083c0
void __fastcall coff_entryend(SYMBOL* s);  // 0x10b08430
void __fastcall coff_symbol(SYMBOL* s);  // 0x10b084a0
void __fastcall coff_fixup(unsigned long off, SYMBOL* s, unsigned short type);  // 0x10b08a40
void __fastcall coff_fixup_helper(unsigned long off, SYMBOL* s, unsigned short type, unsigned char flag);
    // 0x10b08ab0
void __fastcall coff_fixbase(unsigned long off, SYMBOL* s);  // 0x10b08b40
void __fastcall coff_fixrelative(unsigned long off, SYMBOL* s);  // 0x10b08b90
void __fastcall coff_fixfaroffset48(unsigned long off, SYMBOL* s);  // 0x10b08be0
void __fastcall coff_FPOfixoffset(unsigned long off, SYMBOL* s);  // 0x10b08ce0
void __fastcall coff_fixManagedOffset(unsigned long off, SYMBOL* s, SYMBOL* a, SYMBOL* b, int flag);
    // 0x10b08d30
void __fastcall coff_fixWvmoffset(unsigned long off, SYMBOL* s, SYMBOL* a, SYMBOL* b, int flag);  // 0x10b08dc0
void __fastcall coff_fixTokenOffset(unsigned long off, SYMBOL* s, unsigned char flag);  // 0x10b08e10
long __fastcall coff_initrec(initil* rec, SYMBOL* s, SYMBOL* seg, int arg);  // 0x10b08e30
void __fastcall coff_tokenfuncptrreloc(SYMBOL* seg, SYMBOL* target, int a, unsigned b);  // 0x10b09220
void __fastcall coff_funcptrreloc(SYMBOL* seg, SYMBOL* target, int a, unsigned b);  // 0x10b09390
int __fastcall CoffAddAssembly(char* name, ASSEMBLYLIST** out);  // 0x10b09510
void __fastcall coff_comment(COMMENT* c);  // 0x10b095e0
void __fastcall coff_directive(const char* prefix, const char* name, const char* extra, int quote);  // 0x10b096a0
void* __fastcall coff_memallo(unsigned n);  // 0x10b09910
void __fastcall coff_fatal(int code, unsigned short* const msg, int x);  // 0x10b09920
long __fastcall coff_sectid(SYMBOL* seg);  // 0x10b09980
unsigned long __fastcall coff_gettime(void);  // 0x10b09a60
unsigned char __fastcall coff_comdat_type(unsigned char t);  // 0x10b09a90
unsigned short __fastcall coff_type(SYMBOL* s);  // 0x10b09ae0
unsigned long __fastcall coff_scn_align(unsigned a);  // 0x10b09b20
unsigned long __fastcall align_from_coff_scn_align(unsigned long a);  // 0x10b09c10
SYMBOL* __fastcall new_assocseg(int sel, SYMBOL* src, SYMBOL* assoc);  // 0x10b09cc0
SYMBOL* __fastcall get_assocseg(SYMBOL* s, SYMBOL* seg);  // 0x10b09d20
unsigned long __fastcall CoffWriteMeta(unsigned char* p, unsigned long n);  // 0x10b09f70
void __fastcall CoffOpenMetaData(void);  // 0x10b09fa0
void __fastcall CoffCloseMetaData(void);  // 0x10b0a0e0
void __fastcall coff_ltcg_comment(COMMENT* c);  // 0x10b0a170
void __fastcall coff_fix2faroffsets48(unsigned long off, SYMBOL* a, SYMBOL* b);  // 0x10b0a260

// ---- coffemit.obj
int __fastcall CoffInit(COFF_INIT* ci);  // 0x10b0a3e0
void __fastcall CoffEnd(void);  // 0x10b0a670
void __fastcall CoffSetSectionTableSize(unsigned short unused);  // 0x10b0a6c0
void __fastcall CoffCheckNumberOfSections(long n);  // 0x10b0a720
void __fastcall CoffTerm(void);  // 0x10b0a760
long __fastcall CoffCreateSection(char* name, unsigned long chars, int spare);  // 0x10b0ab20
long __fastcall CoffCreateComdatSection(char* name, unsigned long chars, unsigned char selection, long assoc, int spare);
    // 0x10b0ab70
int __fastcall CoffOpenSection(long id, unsigned long attr, FESYM* sym);  // 0x10b0abd0
void __fastcall CoffCloseAllSections(void);  // 0x10b0acf0
unsigned long __fastcall CoffEmitSymbol(char* name, long sec, unsigned char sc, unsigned long value, unsigned short type, FESYM* sym);
    // 0x10b0ad40
unsigned long __fastcall CoffEmitTokenDef(FESYM* sym, long sec, unsigned long token, unsigned long value, unsigned short type, unsigned long spare);
    // 0x10b0adf0
unsigned long __fastcall CoffEmitTokenFieldDef(FESYM* sym, long sec, unsigned long token, unsigned long value, unsigned short type, unsigned long parent);
    // 0x10b0ae90
unsigned long __fastcall CoffEmitTokenRef(FESYM* sym, unsigned long token, unsigned short type, unsigned char spare);
    // 0x10b0af30
unsigned long __fastcall CoffEmitDefFuncEntry(FESYM* sym, long sec, unsigned char sc, unsigned long value, unsigned short type);
    // 0x10b0afa0
COFF_RELOC* __fastcall CoffGetNextReloc(COFF_PHYSSECT* phys);  // 0x10b0afe0
unsigned long __fastcall CoffGetOffset(long sectid);  // 0x10b0b040
void __fastcall CoffObjComment(char* s);  // 0x10b0b0e0
void __fastcall CoffStartChecksum(void);  // 0x10b0b120
void __fastcall CoffStopChecksum(void);  // 0x10b0b150
void __fastcall CoffUpdateChecksum(unsigned len, char const* data);  // 0x10b0b180
void __fastcall CoffWriteChar(char c);  // 0x10b0b1d0
void __cdecl CoffWriteShort(unsigned short v);  // 0x10b0b230
void __cdecl CoffWriteLong(unsigned long v);  // 0x10b0b290
void __fastcall CoffPatchMbyte(char* data, unsigned len, unsigned back);  // 0x10b0b2f0
void __fastcall CoffWriteMbyte(char const* data, unsigned len);  // 0x10b0b330
unsigned long __fastcall CoffEmitSymAndAux(char* name, long sec, unsigned char sc, unsigned long value, unsigned short type, void** aux, FESYM* sym);
    // 0x10b0b360
void __fastcall HashRelocInsert(FESYM* sym, COFF_RELOC* reloc);  // 0x10b0b3e0
void __fastcall PatchReloc(FESYM* sym, unsigned long newIndex, int isType0xc);  // 0x10b0b440
void __fastcall RemoveReloc(FESYM* sym);  // 0x10b0b4b0
void __fastcall FlushSection(COFF_VIRTSECT* v);  // 0x10b0b500
void __fastcall EmitSectionSym(COFF_PHYSSECT* phys, FESYM* sym);  // 0x10b0b5a0
unsigned long __fastcall CalculateTargetChecksum(COFF_PHYSSECT* phys, unsigned long seed);  // 0x10b0b680
void __fastcall SymbolWrite(void* slot);  // 0x10b0b7c0
long __fastcall CoffGetSectionAuxSym(COFF_AUX* out, COFF_SYM* sym);  // 0x10b0bd00
void __fastcall SectionWrite(void* slot);  // 0x10b0bd70
void __fastcall CoffWriteSymName(char* name, char* dest, FESYM* sym);  // 0x10b0be40
void __fastcall CoffWriteSectionName(char* dest, char* name);  // 0x10b0beb0
IFILE* __fastcall IfileCreate(int a, int b);  // 0x10b0bff0
COFF_BUF* __fastcall IfileAllocBuf(void);  // 0x10b0c050
void __fastcall CoffWriteConstByte(unsigned long n, char c);  // 0x10b0c070
void __fastcall IfilePutNbytes(char const* p, unsigned n);  // 0x10b0c270
unsigned short* __fastcall CoffGetTmpFileName(void);  // 0x10b0c3f0
void __fastcall CoffSpillIfileToTmpFile(IFILE* f);  // 0x10b0c470
void __fastcall CoffSpillIfilesToTmpFiles(void);  // 0x10b0c5c0
void __fastcall CoffSmallMemcpy(char* dst, char const* src, unsigned n);  // 0x10b0c6a0
void __fastcall IfilePatchNbytes(char* data, unsigned len, unsigned back);  // 0x10b0c6d0
void __fastcall IfileCopy(IFILE* f, char* dst, unsigned size);  // 0x10b0c8c0
void __fastcall StringWrite(COFF_STI* sti);  // 0x10b0c9b0
void __fastcall IfileWrite(IFILE* f);  // 0x10b0c9f0
unsigned long __fastcall WriteReloc(COFF_PHYSSECT* phys, unsigned long delta, char* dst);  // 0x10b0cb80
COFF_STI* __fastcall CoffAllocSTI(unsigned long* idx);  // 0x10b0ccc0
void __fastcall CoffEmitSymbolString(COFF_SYM16* rec);  // 0x10b0cd20
void* __fastcall CoffGetSym(unsigned int* pos, unsigned int* outIdx);  // 0x10b0cd50
int __fastcall CoffGetSymName(void* slot, char** out);  // 0x10b0cdd0
int __fastcall CoffCopySymName(void* slot, char* dst, int unused);  // 0x10b0ce60
void* __fastcall CoffGetNextAuxSym(unsigned long* pos);  // 0x10b0cec0

// ---- colormd.obj
void __fastcall CmdInit(void);  // 0x10c22eb0
void __fastcall CmdAdjustIntRegAvail(FUNC* f);  // 0x10c23320
unsigned long* __fastcall CmdGetStartPos(unsigned short ty);  // 0x10c23460
unsigned long* __fastcall CmdGetNextPos(unsigned short ty);  // 0x10c234c0
void __fastcall CmdSetNextPos(unsigned short ty, unsigned long* pos);  // 0x10c23520
void __fastcall CmdSpillPtrUse(TUPLE* t);  // 0x10c23580
void __fastcall LoFixIndirections(TUPLE* t);  // 0x10c23580
int __fastcall CmdCanEnregImmed(int other, TUPLE* t);  // 0x10c23fb0
void __fastcall CmdReduceSplits(DEFLIST* splits, SBV* regs, SYM* g);  // 0x10c24aa0
TUPLE* __fastcall TryToDirectSubstitute(TUPLE* t, SYM* g);  // 0x10c24f00
TUPLE* __fastcall CmdProcessBytePressure(TUPLE* t, SBV* live, SYM* g);  // 0x10c24fe0
void __fastcall CmdShrinkEnterloads(GLOBREG* g, int size);  // 0x10c253e0
void __fastcall CmdFixSegRefs(GLOBREG* g, unsigned char seg);  // 0x10c25530
void __fastcall CmdFlagOpeq(TUPLE* t);  // 0x10c25770
void __fastcall CmdInitPhysregsForPostspill(void);  // 0x10c25a00
void __fastcall CmdPostspill(FUNC* f);  // 0x10c25a90
void __fastcall SpillReg(FUNC* f, SYM* reg);  // 0x10c25bb0
void __fastcall RemapEBP(FUNC* f, SYM* reg);  // 0x10c25d70
unsigned long __fastcall CmdIdentifyImmedCandidates(FUNC* f);  // 0x10c26030
int __fastcall CmdCanChangeSymToReg(TUPLE* t, TUPLE* leaf, SYM* sym);  // 0x10c264a0

// ---- dag.obj
DAGGRAPH* __fastcall DagCreateGraph(DAGNODECTOR nodeCtor, DAGEDGECTOR edgeCtor);  // 0x10b1bc70
void __fastcall DagInitializeGraph(DAGGRAPH* g, int schedule);  // 0x10b1bcc0
void __fastcall DagBuildGraph(DAGGRAPH* g, TUPLE* first, TUPLE* last);  // 0x10b1be00
void __fastcall DagMakeTrueDeps(DAGNODE* n, TUPLE* t);  // 0x10b1c3f0
void __fastcall DagMakeAntiOutputDeps(DAGNODE* n, TUPLE* t, TUPLE* last);  // 0x10b1c4d0
DAGNODE* __fastcall DagCreateNode(TUPLE* t);  // 0x10b1c650
DAGEDGE* __fastcall DagMakeDep(DAGNODE* src, DAGNODE* dst, unsigned kind);  // 0x10b1c740
void __fastcall DagRemoveDep(DAGEDGE* e);  // 0x10b1c790
void __fastcall DagMakeOrUpdateDep(DAGNODE* src, DAGNODE* dst, unsigned kind);  // 0x10b1c7d0
void __fastcall DagMakeControlPoint(DAGNODE* n, int unused);  // 0x10b1c800
void __fastcall DagMakeBackwardControlDep(DAGNODE* n);  // 0x10b1c920
void __fastcall DagMakeForwardControlDep(DAGNODE* n);  // 0x10b1c9c0
void __fastcall DagAddSymRef(SYM* sym, DAGNODE* n);  // 0x10b1ca60
void __fastcall DagAddSymDef(SYM* sym, DAGNODE* n);  // 0x10b1cab0
void __fastcall DagAddRegsetRef(SBV* set, DAGNODE* n);  // 0x10b1cb00
void __fastcall DagAddRegsetDef(SBV* set, DAGNODE* n);  // 0x10b1cc10
void __fastcall DagChkSymRefs(SYM* sym, DAGNODE* n, unsigned kind, TUPLE* t);  // 0x10b1cd20
void __fastcall DagChkSymDefs(SYM* sym, DAGNODE* n, unsigned kind, TUPLE* t);  // 0x10b1cdd0
void __fastcall DagChkRegsetDefs(SBV* set, DAGNODE* n, unsigned kind, TUPLE* t);  // 0x10b1cf60
void __fastcall DagChkRegsetRefs(SBV* set, DAGNODE* n, unsigned kind, TUPLE* t);  // 0x10b1d030
void __fastcall DagChkMemrefRefs(TUPLE* leaf, DAGNODE* n, unsigned kind, TUPLE* t);  // 0x10b1d0f0
void __fastcall DagChkMemrefDefs(TUPLE* leaf, DAGNODE* n, unsigned kind, TUPLE* t);  // 0x10b1d2d0
int __fastcall DagGetNoFuncUnit(DAGNODE* n);  // 0x10b1d500
int __fastcall DagGetNoLatency(DAGNODE* n);  // 0x10b1d500

// ---- dbcheck.obj
int __fastcall removetmp(void* unused, SYM* sym);  // 0x10b1d510
int __fastcall DbCheckSdsuRange(TUPLE* first, TUPLE* last);  // 0x10b1d5b0

// ---- dbg.obj
unsigned __fastcall DbgAddStringToStringTable(const char* s);  // 0x10b1e470
SSR* __fastcall DbgGetDebugSSectionForSymbol(SSR* sym);  // 0x10b21c60
SSR* __fastcall DbgCreateDebugSSectionForSymbol(SSR* sym);  // 0x10b21d30
void __fastcall DbgInitModuleDebugInfo(void);  // 0x10b21f40
void __fastcall DbgEmitAllFileNames(void);  // 0x10b22280
void __fastcall DbgWriteFrameDataForFunc(FUNC* f, void* shrunk, int n, long x);  // 0x10b22600
void __fastcall ArrAppend4K(ARR4K* a, const void* p, unsigned n);
void __fastcall DebugSLines_FlushFileBlock(DebugSLines* self);
void __fastcall DebugSLines_db_lines(DebugSLines* self, FUNC* f, unsigned long x);
void __fastcall DebugSLines_dtor(DebugSLines* self);
void __fastcall DebugSSymbols_db_annotation(DebugSSymbols* self, SSR* sym);
void __fastcall DebugSSymbols_db_attrSlotSym(DebugSSymbols* self, SSR* sym);
void __fastcall DebugSSymbols_db_blockend(DebugSSymbols* self);
void __fastcall DebugSSymbols_db_blockstart(DebugSSymbols* self, SSR* fn, long off, long len);
void __fastcall DebugSSymbols_db_callsiteinfo(DebugSSymbols* self, SSR* fn, unsigned long typeIdx, int off);
void __fastcall DebugSSymbols_db_cconst(DebugSSymbols* self, SSR* sym);
void __fastcall DebugSSymbols_db_constant(DebugSSymbols* self, SSR* sym);
void __fastcall DebugSSymbols_db_entry(DebugSSymbols* self, FUNC* f, int first);
void __fastcall DebugSSymbols_db_framecookie(DebugSSymbols* self, SSR* sym, long off);
void __fastcall DebugSSymbols_db_frameproc(DebugSSymbols* self, SSR_FUNC* fn);
void __fastcall DebugSSymbols_db_frameproc_update(DebugSSymbols* self, SSR_FUNC* fn);
void __fastcall DebugSSymbols_db_funcwalk(DebugSSymbols* self, FUNC* f);
void __fastcall DebugSSymbols_db_globsym(DebugSSymbols* self, SSR* sym, long off);
void __fastcall DebugSSymbols_db_label(DebugSSymbols* self, SSR* sym);
void __fastcall DebugSSymbols_db_locals(DebugSSymbols* self, SSR_FUNC* fn);
void __fastcall DebugSSymbols_db_locsym(DebugSSymbols* self, SSR* sym, long off);
int __fastcall DebugSSymbols_db_numeric(DebugSSymbols* self, char* out, __int64 v);
void __fastcall DebugSSymbols_db_procinfo(DebugSSymbols* self, SSR_FUNC* fn);
void __fastcall DebugSSymbols_db_procstart(DebugSSymbols* self, SSR_FUNC* fn);
void __fastcall DebugSSymbols_db_regsym(DebugSSymbols* self, SSR* sym);
void __fastcall DebugSSymbols_db_sepstart(DebugSSymbols* self, SSR* sepSym, SSR* entry, long len, long unused);
void __fastcall DebugSSymbols_db_stacksym(DebugSSymbols* self, SSR* sym, int off);
void __fastcall DebugSSymbols_db_symbol_with_offset(DebugSSymbols* self, SSR* sym, long off);
void __fastcall DebugSSymbols_db_thunk(DebugSSymbols* self, SSR_FUNC* fn);
void __fastcall DebugSSymbols_db_typedef(DebugSSymbols* self, SSR* sym);
void __fastcall DebugSSymbols_wmdb_procstart(DebugSSymbols* self, SSR_FUNC* fn);
HASHARR* __fastcall FixedSizeArray_ctor(HASHARR* h, unsigned n, int zero);
void __fastcall GbAppend0(GBUF* b, const void* p, unsigned n, void** where);
void __fastcall GbAppend4(GBUF* b, const void* p, unsigned n, void** where);
void __fastcall GbGrow0(GBUF* b, unsigned need);
void __fastcall GbGrow4(GBUF* b, unsigned need);
void __fastcall HashedArray_Add(HASHARR* h, const HPAIR* p, unsigned* idx);
void __fastcall HashedArray_AppendHashed(HASHARR* h, const HPAIR* p, unsigned* idx);
void __fastcall HashedArray_ExtendTable(HASHARR* h, unsigned n);
unsigned char __fastcall HashedArray_Find(HASHARR* h, const HPAIR* key, HPAIR* out, unsigned* idx);
void __fastcall LineAppend256(CVLINEARR* a, const CVLINE* l);
unsigned long __fastcall ModFileHash_AddSourceFile(ModFileHash* self, const char* name, unsigned char hashLen, unsigned char hashType, unsigned char* hash);
ModFileHash* __fastcall ModFileHash_ctor(ModFileHash* self);
void* __fastcall PMA0_AllocBytes(unsigned n);
void* __fastcall PMA4_AllocBytes(unsigned n);
void __fastcall RelAppend16(RELARR16* a, const RELOC* r);
void __fastcall RelAppend64(RELARR64* a, const RELOC* r);
void __fastcall Sb1kAppendDWord(SB1K* sb, unsigned long v);
void __fastcall Sb4kAppendDWord(ARR4K* a, unsigned long v);
unsigned __fastcall StringTable_Add(STRTAB* st, const char* s);
int __fastcall StringTable_Find(STRTAB* st, const char* s, unsigned* idx);
STRTAB* __fastcall StringTable_ctor(STRTAB* st);

// ---- debug.obj
int __fastcall dboutputToDbOutputStream(const unsigned short* s);  // 0x10b23280
int __cdecl dbprint(const char* fmt, ...);  // 0x10b232d0
void __fastcall assert(const unsigned short* file, int line);  // 0x10b233f0

// ---- dll.obj
#ifndef _WINDOWS_
int __stdcall DllMain(void* hinst, unsigned reason, void* reserved);  // 0x10cc2460
#endif
#ifndef _WINDOWS_
int __stdcall InvokeCompilerPass(int argc, char** argv, void* unused);  // 0x10cc25a0
#endif
#ifndef _WINDOWS_
void __stdcall InvokeCompilerPassW(int argc, unsigned short** argv, void* unused, void** pUIHandle);
    // 0x10cc2720
#endif
#ifndef _WINDOWS_
void __stdcall WriteMessage(const char* s);  // 0x10cc2800
#endif
#ifndef _WINDOWS_
void __stdcall OKToHandleCtrlC(void);  // 0x10cc2830
#endif
void __fastcall CheckForAbort(void);  // 0x10cc28b0
#ifndef _WINDOWS_
void __stdcall AbortCompilerPass(int unused);  // 0x10cc28d0
#endif
void __fastcall DllInitLtcg(void);  // 0x10cc29b0
#ifndef _WINDOWS_
long __stdcall DllGetObjHandler(const void* clsid, const void* riid, void** out);  // 0x10cc2a30
#endif
int __fastcall DoStartupInits(void);

// ---- dnutils.obj
#ifndef _WINDOWS_
int __stdcall ConvertDName(const char* in, char* out, unsigned machine);
#endif
#ifndef _WINDOWS_
long __stdcall GetAssemblyRefForMSCORLIB(void* emit, unsigned* out);
#endif
#ifndef _WINDOWS_
long __stdcall GetAssemblyRefFromName(void* emit, unsigned* out, const unsigned short* name);
#endif
#ifndef _WINDOWS_
int __stdcall IsMSILSymbol(const char* name);
#endif

// ---- ehexcept.obj
void __fastcall precanon_CxxEH(FUNC* f, int arg, int doit);  // 0x10c66d40
void __fastcall preprocess_EH(FUNC* f, int param_4);  // 0x10c66dc0
EHTRY* __fastcall new_ehtry(void);  // 0x10c671d0
EHCATCH* __fastcall new_catch(TUPLE* t, EHTRY* try_, SSR* type, SYM* a, SYM* b);  // 0x10c67230
EHFINALLY* __fastcall new_finally(void);  // 0x10c672c0
SSR_LABEL* __fastcall EhNewCatchLabel(void);  // 0x10c67300
TUPLE* __fastcall fix_function_popstate_early_ivmbarg(TUPLE* t, TUPLE* from, int a, int b, FUNC* f);
    // 0x10c67380
TUPLE* __fastcall fix_function_popstate(TUPLE* blk, TUPLE* pop, FUNC* f);  // 0x10c673f0
void __fastcall CxxEH_canons(FUNC* f, int arg);  // 0x10c67540
void __fastcall canon_OPEHTRYCATCH(TUPLE* t);  // 0x10c67cc0
int __fastcall canon_OPPUSHSTATE(FUNC* f, TUPLE* t, int arg);  // 0x10c67d70
void __fastcall canon_OPDTORACTION(TUPLE* t);  // 0x10c686b0
void __fastcall canon_OPPOPSTATE(TUPLE* t);  // 0x10c69080
int __fastcall TupIsReturnFromCatch(TUPLE* t);  // 0x10c691d0
void __fastcall postprocess_CxxEH(FUNC* f, int arg);  // 0x10c69220
SSR_LABEL* __fastcall get_handler_thunk_label(void);  // 0x10c69df0
void __fastcall init_ehinfo(void);  // 0x10c69e70
void __fastcall reinit_ehinfo(void);  // 0x10c69f50
void __fastcall allocate_ehflag(unsigned long* bit, SYM** sym);  // 0x10c6a000
EHINFO* __fastcall new_ehinfo(unsigned bit9, unsigned wantFlag, unsigned kind);  // 0x10c6a110
void __fastcall ehstate_push(EHINFO* e);  // 0x10c6a220
EHINFO* __fastcall get_ehinfo(int state);  // 0x10c6a280
int __fastcall EhSyncWalk(FUNC* f, int arg);  // 0x10c6a2b0
void __fastcall EhSyncCleanDtor(TUPLE* t, EHINFO* state, EHLIST* node);  // 0x10c6a640
void __fastcall EhStateNumbering(FUNC* f);  // 0x10c6a770
TUPLE* __fastcall EhLowerArgplaceArgs(TUPLE* t, TUPLE* first);  // 0x10c6b7b0
void __fastcall EhRemoveArgplace(TUPLE* d, TUPLE* ap);  // 0x10c6b850
void __fastcall EhInitEhCodegen(FUNC* f);  // 0x10c6b8c0
void __fastcall EhRemoveExitGotos(FUNC* f);  // 0x10c6b9d0
int __fastcall NumOPPUSHSTATE(TUPLE* t, int unused, int mode);  // 0x10c6ba20
void __fastcall EhgColor(FUNC* f);  // 0x10c6bc00
int __fastcall EhGenFunclet(TUPLE* t);  // 0x10c6bc50
int __fastcall NumOPDTORACTION(TUPLE* t, int numbering, int sync);  // 0x10c6bdb0
int __fastcall NumOPPOPSTATE(TUPLE* t, int sync, int numbering);  // 0x10c6c360
void __fastcall NumOPCATCH(TUPLE* t);  // 0x10c6c440
void __fastcall NumOPEHENDTRY(TUPLE* t, FUNC* f);  // 0x10c6c500
void __fastcall ComEHCleanupDeadTuples(EHTRY* tr);  // 0x10c6c860
EHLIST* __fastcall analyze_dtorlist(EHLIST* list, int count);  // 0x10c6c940
int __fastcall pop_mbargs(TUPLE* t, int sync, int numbering);  // 0x10c6ca70
void __fastcall EhFuncletStackAlloc(FUNC* f);  // 0x10c6ce60
void __fastcall EhCatchObjectAlloc(FUNC* f);  // 0x10c6cec0
FUNC* __fastcall EhMakeFunclet(SYMBOL* sym, SYMTAB* symtab);  // 0x10c6cfd0
void __fastcall EhMainstreamFunclet(FUNC* f);  // 0x10c6d060
void __fastcall EhEmitFuncinfo(FUNC* f);  // 0x10c6d1f0

// ---- ehgen.obj
void __fastcall EhgStartupEhCodegen(FUNC* f);  // 0x10c265b0
SYM* __fastcall build_ehtext_segm(SYM* s);  // 0x10c26660
void __fastcall EhgSetFuncletStackLevels(FUNC* f, FUNC* parent);  // 0x10c266e0
void __fastcall EhgSetOprStackLevels(TUPLE* o, FUNC* f);  // 0x10c26770
TUPLE* __fastcall gen_ehentry(TUPLE* where, int hasEh, int size);  // 0x10c267e0
TUPLE* __fastcall gen_ehPrologCall(TUPLE* where, int frame, int size);  // 0x10c26c10
TUPLE* __fastcall gen_ehEpilogCall(TUPLE* where);  // 0x10c27040
TUPLE* __fastcall gen_ehexit(TUPLE* where);  // 0x10c27110
void __fastcall EhgRegisterFuncinfo(FUNC* f);  // 0x10c27900
void __fastcall EhgIpToStateMap(FUNC* f, initil*** pp);  // 0x10c27c70
int __fastcall EhgCheckFuncletForParamRef(FUNC* f);  // 0x10c27fe0
void __fastcall EhgAddEHAlignCodeFunclet(FUNC* f);  // 0x10c28010
void __fastcall EhgAddEHAlignCode(FUNC* f);  // 0x10c280e0
TUPLE* __fastcall EhGetSehField(void);  // 0x10c281e0
void __fastcall EhgMdPostProcessSEH(FUNC* f);  // 0x10c28220
void __fastcall EhRemoveExceptNodes(FUNC* f);  // 0x10c284c0

// ---- emit.obj
void __fastcall obj_add_comments(void);  // 0x10c081a0
void __fastcall obj_end(void);  // 0x10c08260
void __fastcall to_be_emitted_aux(SSR* sym, int atEnd);  // 0x10c08320
void __fastcall to_be_emitted(SSR* sym);  // 0x10c083f0
void __fastcall obj_symbols(void);  // 0x10c08410
void __fastcall EmitClearEmitList(void);  // 0x10c08480
void __fastcall EmitResetEmitLists(void);  // 0x10c084e0
void __fastcall obj_initializer(int* init);  // 0x10c08520
void __fastcall obj_comments(int clear);  // 0x10c08690
void __fastcall obj_ltcg_comments(int clear);  // 0x10c086d0
void __fastcall add_comment(int type, const char* text);  // 0x10c08750
void __fastcall obj_fpo_dbg_table(FPOREC* f, int hasEbp, int stk);  // 0x10c08790
void __fastcall emit_fpo_record(unsigned ulOffStart, unsigned cbProcSize, unsigned cdwLocals, unsigned short cdwParams, unsigned char cbProlog, unsigned char cbRegs, int fHasSEH, int nonFpo, int fUseBP, SSR* s);
    // 0x10c08830
void __fastcall db_emit_eh_labels(int* fn);  // 0x10c08a20
void __fastcall db_to_be_emitted(SSR* sym, void** list);  // 0x10c08c40
void __fastcall addsegment(SSR* seg);  // 0x10c08f30
void __fastcall remove_segment(SSR* seg);  // 0x10c08f90
SSR* __fastcall newseg(const char* name, const char* cls, unsigned key, unsigned char segType);
    // 0x10c08ff0
SSR* __fastcall newcomdat(SSR* group, int selection, const char* name, const char* cls, unsigned key, char segType);
    // 0x10c090d0
void __fastcall build_predef(void);  // 0x10c091c0
char* __fastcall add_sect_completer(SSR* seg, const char* suffix);  // 0x10c092e0
SSR* __fastcall build_deadtext_segm(SSR* textSeg);  // 0x10c09370
SSR* __fastcall build_septext_segm(SSR* textSeg);  // 0x10c09410
SSR* __fastcall build_septext_segm_comdat(SSR* sym);  // 0x10c094b0
void __fastcall build_Text_seg(void);  // 0x10c09540
void __fastcall build_Symbols_seg(void);  // 0x10c09590
void __fastcall build_Types_seg(void);  // 0x10c095e0
unsigned __fastcall EmitWvmCompressInitRelocs(int** pit, int unused, int** it, SSR* sym, SSR* seg);  // 0x10c09630
int __fastcall GetSegmentType(SSR* seg);  // 0x10c09860
int __fastcall GetSegmentAlign(int type, SSR* seg);  // 0x10c09990
void __fastcall obj_start(void);  // 0x10c09a60

// ---- encode.obj
void __fastcall EncPutEntryInitOnGlobalEmitList(SSR_FUNC* entry);  // 0x10b23410
void __fastcall EncEmitGlobalInitializers(void);  // 0x10b234d0
void __fastcall EncInit(void);  // 0x10b235a0
void __fastcall EncEmitFunc(FUNC* f);  // 0x10b23700
void __fastcall EncProcessSymbols(FUNC* f);  // 0x10b23a50
SYMLIST* __fastcall EncAllocInitSymbols(FUNC* f, int keepAll);  // 0x10b23ea0
void __fastcall EncEmitSymbols(SYMLIST* l);  // 0x10b24040
void __fastcall Encode(FUNC* f);  // 0x10b24080
int __fastcall AlignmentWins(TUPLE* t, int pos);  // 0x10b243f0
void __fastcall EncSetOffsets(FUNC* f, unsigned char emitPad, unsigned char dbg);  // 0x10b24480
void __fastcall EncMainstreamAsm(FUNC* f);  // 0x10b24b40
void __fastcall EncCondCodes(FUNC* f);  // 0x10b24d70
void __fastcall EncLengthenBranches(FUNC* f);  // 0x10b24ee0
void __fastcall EncExpandLateIntrins(FUNC* f);  // 0x10b25140

// ---- error.obj
int __fastcall IsRunningUnderIDE(void* out);  // 0x10b016e0
void __cdecl error(int code, ...);  // 0x10b01760
void __cdecl fatal_sz(int code, ...);  // 0x10b017b0
void __cdecl fatalnoexit(int code, ...);  // 0x10b01840
int __fastcall WillEmitWarning(unsigned code, int level);  // 0x10b01870
int __cdecl is_known_warning(int code);  // 0x10b01900
void __cdecl warning_helper(unsigned level, int code, int sz, char* args);  // 0x10b01940
void __cdecl warning_sz(unsigned level, int code, ...);  // 0x10b01ad0
void __fastcall SetUserWarningLevel(short level, short code);  // 0x10b01af0
short __fastcall MergeInlineeWarning(short level, short other);  // 0x10b01bc0
int __fastcall GetWarnLevel(int code);  // 0x10b01cc0
void __fastcall ResetUserWarningLevel(short level, short code);  // 0x10b01d10
int __fastcall OutputToFile(FILE* f, const wchar_t* s);  // 0x10b01d40
void __fastcall OutputToStdErr(const wchar_t* s);  // 0x10b01e10
void __cdecl message(int base, int code, wchar_t* fmt, int sz, char* args);  // 0x10b01ea0
void __cdecl print(const wchar_t* fmt, ...);  // 0x10b02160
void __cdecl format(wchar_t* buf, int size, const wchar_t* fmt, ...);  // 0x10b021c0
void __cdecl do_format(wchar_t* buf, int size, const wchar_t* fmt, int sz, char* args);  // 0x10b021e0
int __fastcall our_ltoaw(long value, wchar_t* buf, int size, int radix);  // 0x10b025d0
int __fastcall our_lltoa(i64 value, char* buf, int unused, int size);  // 0x10b026d0
void __fastcall io_fatal(int code, wchar_t* name, wchar_t* extra);  // 0x10b027a0
void __fastcall check_filename(wchar_t* name, unsigned code);  // 0x10b02810

// ---- except.obj
int __fastcall FuncHasScopeExitFlow(FUNC* f);  // 0x10c6e5e0
void __fastcall canon_SEH(FUNC* f);  // 0x10c6e630
void __fastcall postprocess_SEH(FUNC* f);  // 0x10c6e6d0
void __fastcall preprocess_SEH(FUNC* f);  // 0x10c6e860
TUPLE* __fastcall move_na_unwind(TUPLE* t, TUPLE** pending);  // 0x10c6ea80
void __fastcall process_SEH(FUNC* f);  // 0x10c6eb60
SEHINFO* __fastcall new_tryinfo(void);  // 0x10c6f5c0
TUPLE* __fastcall out_of_scope(FUNC* f, TUPLE* where, int level, TUPLE* label);  // 0x10c6f6a0
void __fastcall SehAddOptConstraints(FUNC* f);  // 0x10c6f7b0
void __fastcall SehLookAssignsInFilter(TUPLE* t);  // 0x10c707b0
void __fastcall SehFixFinallyFlow(FUNC* f);  // 0x10c70930
SSR_LABEL* __fastcall SehAddNBRefLabel(TUPLE* where);  // 0x10c70a60
void __fastcall SehRemoveExceptNodes(FUNC* f);  // 0x10c70ac0
void __fastcall SehSymAddFilterDef(SYM* s);  // 0x10c70c80
int __fastcall SehSymIsFilterDef(SYM* s);  // 0x10c70d60
TUPLE* __fastcall iv_local_unwind(int level, TUPLE* label, TUPLE* where);  // 0x10c70df0
TUPLE* __fastcall iv_resetsp(int level, TUPLE* where);  // 0x10c70f80
TUPLE* __fastcall iv_reset_trylevel(int level, TUPLE* where);  // 0x10c710d0
SEHINFO* __fastcall find_ti(SEHINFO* from, int level);  // 0x10c71220
void __fastcall except_push(SEHINFO* ti);  // 0x10c71260
void __fastcall except_pop(void);  // 0x10c712a0
SEHINFO* __fastcall current_try(void);  // 0x10c712c0
int __fastcall EhTupIsAsyncStateUpdate(TUPLE* t);  // 0x10c712d0
void __fastcall emit_SEH_debug(FUNC* f);  // 0x10c71340
TUPLE* __fastcall SehGetScopeGotoLabel(TUPLE* from, TUPLE* where, int level, void (__fastcall* each)(TUPLE*));
    // 0x10c713e0
TUPLE* __fastcall EhgMakeEHRetVar(TUPLE* t);  // 0x10c71530

// ---- factor.obj
TUPLE* __fastcall Factoring(TUPLE* t, TUPLE* parent);  // 0x10b251b0
int __fastcall FactIsCandidate(TUPLE* t, unsigned long opf, unsigned long uskip);  // 0x10b254f0
int __fastcall FactPullMaskUp(TUPLE* t, __int64* saved);  // 0x10b255c0
void __fastcall FactPushDownMask(TUPLE* t, __int64 mask);  // 0x10b25690
int __fastcall FactXor(TUPLE* t, TUPLE* parent);  // 0x10b256f0
int __fastcall FactVar(TUPLE* t, unsigned long opf, unsigned long uskip);  // 0x10b25940
void __fastcall FactMergeFact(TUPLE* t, TUPLE* a, TUPLE* b, unsigned long opf, unsigned long uskip);
    // 0x10b25b90
TUPLE* __fastcall FactGetRem(TUPLE* term, TUPLE* common, unsigned long opf, unsigned long uskip);  // 0x10b25c90
TUPLE* __fastcall FactRemConst(TUPLE* term, TUPLE* common, unsigned long opf);  // 0x10b25d20
TUPLE* __fastcall FactGetCommonFactor(TUPLE* a, TUPLE* b, unsigned long opf);  // 0x10b25e90
int __fastcall FactIsConstFactor(TUPLE* a, TUPLE* b, TUPLE* t, unsigned long opf);  // 0x10b25fb0
int __fastcall FactConst(TUPLE* t, unsigned long opf, unsigned long uskip);  // 0x10b26280
void __fastcall FactUseCounts(TUPLE* t, unsigned long opf, unsigned long uskip);  // 0x10b26440
void __fastcall FactVarSort(TUPLE* t, unsigned long opf, unsigned long uskip);  // 0x10b26490
void __fastcall FactConstSort(TUPLE* t, unsigned long opf, unsigned long uskip);  // 0x10b26520
int __fastcall FactCmpUseCount(TUPLE* a, TUPLE* b);  // 0x10b265b0
int __fastcall FactCmpConst(TUPLE* a, TUPLE* b);  // 0x10b266a0
void __fastcall FactHashInit(void);  // 0x10b26790
void __fastcall FactHashAdd(TUPLE* t);  // 0x10b267f0
void __fastcall FactCanonSort(TUPLE* t);  // 0x10b26860

// ---- fg.obj
void __fastcall FgBuildNullFlowGraph(FUNC* f, TUPLE* first, TUPLE* end, int heap);  // 0x10b26a20
void __fastcall FgInsertPragmas(FUNC* f);  // 0x10b26ab0
void __fastcall FgBuildFlowGraphMinimal(FUNC* f);  // 0x10b26bc0
void __fastcall FgInitUnvisited(FUNC* f);  // 0x10b26c80
void __fastcall FgDFOReorderLoopRecog(FUNC* f, int x);  // 0x10b26ca0
void __fastcall FgNaturalLoopRecog(FUNC* f);  // 0x10b26ce0
void __fastcall FgFreeExistingGraph(FUNC* f);  // 0x10b26d50
void __fastcall FgCoalesceLabels(FUNC* f);  // 0x10b26e50
int __fastcall FgCantCoalesceLabel(TUPLE* l);  // 0x10b26f90
void __fastcall FgCoalesceLabel(TUPLE* a, TUPLE* b);  // 0x10b27040
void __fastcall FgCoalesceLabelGroup(TUPLE* a, TUPLE* b, TUPLE* c);  // 0x10b270a0
void __fastcall FgDeleteUnusedLabels(FUNC* f);  // 0x10b27170
unsigned char __fastcall FgCanRemoveLabel(TUPLE* l);  // 0x10b271e0
unsigned char __fastcall FgRemoveLabelIfUnused(TUPLE* l);  // 0x10b27270
void __fastcall FgBuildBasicBlocks(FUNC* f);  // 0x10b272c0
int __fastcall FgHandlePragmas(TUPLE* t);  // 0x10b27580
int __fastcall FgNoFatalNumberBlocks(FUNC* f);  // 0x10b27610
void __fastcall FgNumberBlocksDFO(FUNC* f);  // 0x10b276f0
void __fastcall FgComputeDominatorsGraph(FGRAPH* fg);  // 0x10b27870
void __fastcall FgFindDominatedGraph(FGRAPH* fg);  // 0x10b27a40
void __fastcall FgFindPostDominators2(FUNC* f);  // 0x10b27bb0
void __fastcall FgCorrectPostDominators2(FUNC* f);  // 0x10b27c80
void __fastcall FgFindForwardPostDominators(FUNC* f);  // 0x10b27e50
void __fastcall FgFreeDomInfoGraph(FGRAPH* fg);  // 0x10b28170
void __fastcall FgChangeNextToDFOEx(FUNC* f, int x);  // 0x10b281e0
void __fastcall FgMoveBlock(BLOCK* b, BLOCK* next, FUNC* f);  // 0x10b28270
BLOCK* __fastcall FgBreakFallThrough(BLOCK* b, BLOCK* next, TUPLE* t, FUNC* f);  // 0x10b28310
void __fastcall FgTransferLabelRefsNoRemove(TUPLE* from, TUPLE* to);  // 0x10b28500
void __fastcall FgTransferLabelRefs(TUPLE* from, TUPLE* to);  // 0x10b28590
void __fastcall FgCoalesceNBRefs(TUPLE* from, TUPLE* to);  // 0x10b285c0
BLOCK* __fastcall FgSplitBlock(FUNC* f, BLOCK* b, TUPLE* t);  // 0x10b28610
void __fastcall FgDeleteTuples(BLOCK* b, unsigned char removeLabels);  // 0x10b286e0
void __fastcall FgDeleteBlock(FUNC* f, BLOCK* b);  // 0x10b287a0
void __fastcall FgAddAllArcs(FUNC* f);  // 0x10b28910
ARC* __fastcall FgAddArc(FUNC* f, BLOCK* src, BLOCK* dst);  // 0x10b28b40
void __fastcall FgSortFlow(FUNC* f);  // 0x10b28b90
void __fastcall FgCaseArcs(FUNC* f, BLOCK* b, TUPLE* cases);  // 0x10b28c70
void __fastcall FgChangeSource(ARC* a, BLOCK* newSrc, FUNC* f);  // 0x10b28cf0
void __fastcall FgChangeSink(ARC* a, BLOCK* newDst, FUNC* f);  // 0x10b28db0
TUPLE* __fastcall FgIsTransferTarget(TUPLE* t, TUPLE* label);  // 0x10b28e70
BLOCK* __fastcall FgInsertSafeAirlockBlock2(FUNC* f, ARC* a, BLOCK* src, BLOCK* dst, BLOCK** out);  // 0x10b29340
TUPLE* __fastcall FgMakeLabelInBlock(SSR_LABEL* lab, BLOCK* b);  // 0x10b29490
BLOCK* __fastcall FgFindBackArcDest(BLOCK* b);  // 0x10b294d0
void __fastcall FgMergeBlock(FUNC* f, BLOCK* a, BLOCK* b);  // 0x10b29510
TUPLE* __fastcall FgMakeGoto(TUPLE* target, TUPLE* where);  // 0x10b295d0
void __fastcall FgMergeInterferenceInfo(TUPLE* a, TUPLE* b, TUPLE* c, TUPLE* d, TUPLE* e);  // 0x10b29600
TUPLE* __fastcall FgIsInvBranch(TUPLE* a, TUPLE* b);  // 0x10b29be0
unsigned char __fastcall FgOnePathToLabel(TUPLE* l);  // 0x10b29c50
unsigned char __fastcall FgLabelHasFallThrough(TUPLE* l);  // 0x10b29cd0
unsigned char __fastcall FgTupInterferesWithCCSetter(TUPLE* a, TUPLE* b, TUPLE* c);  // 0x10b29d60
unsigned char __fastcall FgTupInterferesWithJcc(TUPLE* t, TUPLE* jcc);  // 0x10b29e20
unsigned char __fastcall FgMdInstrsMatch(TUPLE* a, TUPLE* b);  // 0x10b29e90
unsigned char __fastcall FgPragmasMatch(TUPLE* a, TUPLE* b);  // 0x10b2a070
void __fastcall FgLowerSwitches(FUNC* f);  // 0x10b2a0e0
void __fastcall FgRemoveDuplicateArcs(FUNC* f);  // 0x10b2a180
void __fastcall FgSetBranchPassCount(TUPLE* label, TUPLE* stop, unsigned long n);  // 0x10b2a250
void __fastcall FgRelocateLabelsForMerge(TUPLE* a, TUPLE* b, TUPLE* c, TUPLE* d, unsigned long e, int moveAll);
    // 0x10b2a2c0
void __fastcall FgRemoveDeadRelocatedLabels(void);  // 0x10b2a400
void __fastcall FgRedirectTransfer(FUNC* f, ARC* a, BLOCK* newDst);  // 0x10b2a440
void __fastcall FgBreakFallThrough2(BLOCK* b, BLOCK* next, TUPLE* t, FUNC* f);  // 0x10b2a630
BLOCK* __fastcall FgFindBlock2(int number, BLOCK* hint);  // 0x10b2a7a0
int __fastcall FgNumberArcs(FUNC* f);  // 0x10b2a7e0
ARC* __fastcall FgGetScopeGotoArc(TUPLE* t);  // 0x10b2a850
TUPLE* __fastcall FgGetNextScopeExit(TUPLE** pt, long* plevel, ARC** parc, TUPLE** pcase);  // 0x10b2a8c0
int __fastcall FgFixScopeGotoFlow(FUNC* f);  // 0x10b2a970
void __fastcall FgUnFixScopeGotoFlow(FUNC* f);  // 0x10b2ac10

// ---- fgopt.obj
unsigned char __fastcall FgEliminateTailRecursions(FUNC* f);  // 0x10b2aed0
unsigned char __fastcall FgEliminateTailRecursionsInPredecessors(FUNC* f, BLOCK* b);  // 0x10b2b030
unsigned char __fastcall FgEliminateTailRecursionInBlock(FUNC* f, BLOCK* b);  // 0x10b2b070
unsigned char __fastcall FgConvertTailRecursionToLoop(FUNC* f, BLOCK* b, TUPLE* call);  // 0x10b2b270
void __fastcall FgEarlyTailDup(FUNC* f);  // 0x10b2bad0
void __fastcall FgReturnValueMerge(FUNC* f);  // 0x10b2be20
void __fastcall FgOptimizeLabelBranch(FUNC* f);  // 0x10b2c310
void __fastcall FgRemoveAllDeadCodeAfterBranchOrReturn(FUNC* f);  // 0x10b2c3f0
int __fastcall FgPretendToRemoveExitGoto(TUPLE* t);  // 0x10b2c5a0
unsigned int __fastcall FgDoEarlyLateFlowOptsOnce(FUNC* f);  // 0x10b2c6c0
void __fastcall FgDoLateFlowOpts(FUNC* f, enum FG_MERGE_ENUM mode);  // 0x10b2c950
void __fastcall FgSimpleBranchPredict(FUNC* f);  // 0x10b2cae0
void __fastcall FgInvertAndSwapBranches(TUPLE* jcc, TUPLE* go);  // 0x10b2cca0
TUPLE* __fastcall FgNextTupleNonPragma(TUPLE* t);  // 0x10b2d360
TUPLE* __fastcall FgPrevTupleNonPragma(TUPLE* t);  // 0x10b2d3b0
int __fastcall FgRemoveJumpToNextInstr(TUPLE* br, TUPLE** pnext);  // 0x10b2d400
int __fastcall FgAdjustJumpToExitGoto(TUPLE* br);  // 0x10b2d530
int __fastcall FgFixJccToJcc(TUPLE* br);  // 0x10b2d6c0
TUPLE* __fastcall FgRemoveRedundantJcc(TUPLE* br);  // 0x10b2d890
void __fastcall FgRemoveBranch(TUPLE* br);  // 0x10b2dab0
void __fastcall FgRemoveDeadCodeBeforeBranch(TUPLE* br);  // 0x10b2db10
unsigned int __fastcall FgRemoveDeadCodeAfterBranchOrReturn(FUNC* f, TUPLE* anchor);  // 0x10b2dc70
void __fastcall FgRemoveUnusedCodeBlock(FUNC* f, TUPLE* lab);  // 0x10b2de40
int __fastcall FgFixInvertedBranches(TUPLE* jcc);  // 0x10b2dff0
int __fastcall FgRemoveChainCondUncondBranches(TUPLE* jcc);  // 0x10b2e100
int __fastcall FgTryTailMerge(TUPLE* jmp, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init);  // 0x10b2e1b0
TUPLE* __fastcall FgCrossJumpRemove(TUPLE* jmp);  // 0x10b2e700
int __fastcall FgTryHeadMerge(TUPLE* jcc, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init);  // 0x10b2eb00
void __fastcall FgDoHeadMerge(FGDAGGRAPH* ga, FGDAGGRAPH* gb, TUPLE* cmp, TUPLE* jcc, TUPLE* label);
    // 0x10b2ef20
int __fastcall FgDoLateFlowOptsOnce(FUNC* f, enum FG_MERGE_ENUM mode, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init);  // 0x10b2ccf0
int __fastcall FgTryEpilogMerge(FUNC* f, TUPLE* label, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init);  // 0x10b321e0
int __fastcall FgTryLoopInversion(FUNC* f, TUPLE* jmp, FGDAGGRAPH* ga, FGDAGGRAPH* gb, int* init);  // 0x10b2eff0
TUPLE* __fastcall FgFindCompare(TUPLE* t, TUPLE* (__fastcall *step)(TUPLE*));  // 0x10b2f560
TUPLE* __fastcall FgCompareMergeHelper(TUPLE* cmp, TUPLE* cmp0, TUPLE* br, int useTarget);  // 0x10b2f5c0
int __fastcall FgCompareMerge(TUPLE* cmp, TUPLE* br, TUPLE** pnext);  // 0x10b2f700
int __fastcall FgCheckConditionalInversion(TUPLE* t, unsigned long* newOp);  // 0x10b2f940
int __fastcall FgInvertConditional(TUPLE* t);  // 0x10b2fcc0
int __fastcall FgAreSameCompare(TUPLE* brA, TUPLE* cmpX, TUPLE* cmpY, int doInvert);  // 0x10b2fd70
int __fastcall FgBlockHasEhMarker(BLOCK* b);  // 0x10b2fe90
int __fastcall FgFlowOpts(FUNC* f);  // 0x10b2ff00
int __fastcall FgCoalesceLabelsBlks(BLOCK* b, FUNC* f);  // 0x10b300a0
void __fastcall FgCoalesceLabelGroupBlks(TUPLE* start, TUPLE* lastBlk, TUPLE* keeper, FUNC* f);  // 0x10b30170
int __fastcall FgRemoveImpliedGoto(BLOCK* b, FUNC* f);  // 0x10b302f0
int __fastcall FgSimplifyBranchGotoPairs(BLOCK* b, FUNC* f);  // 0x10b30420
BLOCK* __fastcall FgJumpInvert(BLOCK* b, FUNC* f);  // 0x10b305d0
int __fastcall FgTryCommonTailMerge(FUNC* f, TUPLE* label);  // 0x10b306c0
int __fastcall FgDoCommonTailMerge(FUNC* f, TUPLE* a0, TUPLE* b0, unsigned long pass, int* swapped);
    // 0x10b307e0
int __fastcall FgTailMergeWithoutCheck(TUPLE* t, TUPLE* p);  // 0x10b30d90
int __fastcall FgTryCommonHeadMerge(TUPLE* label);  // 0x10b30f00
int __fastcall FgDoCommonHeadMerge(TUPLE* unused1, TUPLE* label, TUPLE* a0, TUPLE* b0);  // 0x10b31050
void __fastcall FgCodeMotion(FUNC* f);  // 0x10b312c0
TUPLE* __fastcall FgCanMoveCode(TUPLE* br, TUPLE* lab, FUNC* f);  // 0x10b319b0
int __fastcall FgSafeLocation(TUPLE* t);  // 0x10b31aa0
void __fastcall FgDagInitializeGraphHelper(FGDAGGRAPH* g, int firstTime);  // 0x10b31ae0
TUPLE* __fastcall FgDagFindStartTuple(TUPLE* t, TUPLE* stop);  // 0x10b31b30
TUPLE* __fastcall FgDagFindEndTuple(TUPLE* t, TUPLE* stop);  // 0x10b31c30
int __fastcall FgDagMoveUserLabels(TUPLE* from, TUPLE* to, TUPLE** anchor);  // 0x10b31ca0
void __fastcall FgDagRemoveUserLabelNodes(FGDAGGRAPH* g);  // 0x10b31d20
void __fastcall FgDagUseHeadNode(FGDAGGRAPH* g, DAGNODE* n);  // 0x10b31e40
void __fastcall FgDagUseTailNode(FGDAGGRAPH* g, DAGNODE* n);  // 0x10b31f00
void __fastcall FgSimpleFoldCmps(FUNC* f);  // 0x10b31fc0

// ---- fgweight.obj
void __fastcall FgWeightFlowGraph(FUNC* f);  // 0x10b322d0
void __fastcall FgWeightGraph(FUNC* f, ARC** arcs, int zerotrip);  // 0x10b32360
void __fastcall WGIdentifyLoops(FUNC* f, int zerotrip);  // 0x10b324c0
void __fastcall WGIdentifyBackArcs(FUNC* f);  // 0x10b325d0
void __fastcall WGIdentifyZeroTripTest(ARC* a, LOOP* l);  // 0x10b326e0
void __fastcall WGWeightFG(FUNC* f, int zerotrip);  // 0x10b32760
void __fastcall WGIdentifyLoopExits(ARC* a, LOOP* l, LOOP* top);  // 0x10b32b90

// ---- finlower.obj
int __fastcall LoFinalLeftShiftToAdd(int n);  // 0x10c286c0
void __fastcall LoFinishFinalLower(FUNC* f);  // 0x10c286f0
void __fastcall LoFinalLower(FUNC* f);  // 0x10c28970
int __fastcall LoFinalLEAtoMOV(TUPLE* t);  // 0x10c2a6e0
void __fastcall TrySignBitTestPeep(TUPLE* t);  // 0x10c2a750
void __fastcall LoFinalSahfOpt(TUPLE* t);  // 0x10c2a850
void __fastcall LoFinalAddToIncOpt(TUPLE* t);  // 0x10c2a9d0
int __fastcall LoFinalIncDecOpt(TUPLE* t, TUPLE** next);  // 0x10c2aa60
void __fastcall LoShortenLogicalInstrSize(FUNC* f);  // 0x10c2ad80
void __fastcall LoRewriteOpscale(TUPLE* instr, TUPLE* leaf);  // 0x10c2af30
void __fastcall LoRewriteEBPOpindexed(TUPLE* instr, TUPLE* leaf, int isSrc);  // 0x10c2afb0
int __fastcall LoFinalTupIsCommutative(TUPLE* t);  // 0x10c2b040
void __fastcall LoFinalNoopInst(TUPLE* t, SYM* pend);  // 0x10c2b110
int __fastcall LfTryAnd0ToXorPeep(TUPLE* t);  // 0x10c2b190
void __fastcall LoFinalStackOpt(FUNC* f);  // 0x10c2b1d0
void __fastcall LoFixStackIndir(TUPLE* t, TUPLE* last);  // 0x10c2b720
int __fastcall LoLegalCMOV(TUPLE* t);  // 0x10c2b770
int __fastcall LoTupElseDefs(TUPLE* t, TUPLE* leaf);  // 0x10c2b7b0
TUPLE* __fastcall LoConvertCMOVBlock(TUPLE* first, TUPLE* cond, unsigned long cmov, FBV* bv, TUPLE* elseStart);
    // 0x10c2b870
TUPLE* __fastcall LoTryCMOVBlock(TUPLE* br);  // 0x10c2b980
void __fastcall LoFinalSHLtoADD(TUPLE* t);  // 0x10c2bcc0
void __fastcall loFixImplicitFCW(TUPLE* t);  // 0x10c2bd40

// ---- fmath.obj
int __cdecl _FMget(double* out, const void* v);  // 0x10cd52b0
int __cdecl _FMcheck(double* p, short size);  // 0x10cd5660
int __cdecl _FMrt_trunc(REALT* p, int size);  // 0x10cd5700
void __cdecl _FMqnan(void);  // 0x10cd5780
int __cdecl _FMrt_r4(const REALT* v, float* out);  // 0x10cd57d0
void __cdecl _FMr8_rt(const double* v, REALT* dst);  // 0x10cd5800
int __cdecl _FMrt_r8(const REALT* v, double* out);  // 0x10cd5820
void __cdecl _FMi4_rt(const int* v, REALT* dst);  // 0x10cd5840
void __cdecl _FMu4_rt(const unsigned* v, REALT* dst);  // 0x10cd5860
int __cdecl _FMrt_u4(const REALT* v, unsigned* out);  // 0x10cd5890
int __cdecl _FMneg(const REALT* a, REALT* dst, int check);  // 0x10cd58e0
int __cdecl _FMadd(const REALT* a, const REALT* b, REALT* dst, int check);  // 0x10cd5940
int __cdecl _FMsub(const REALT* a, const REALT* b, REALT* dst, int check);  // 0x10cd59c0
int __cdecl _FMmul(const REALT* a, const REALT* b, REALT* dst, int check);  // 0x10cd5a40
int __cdecl _FMdiv(const REALT* a, const REALT* b, REALT* dst, int check);  // 0x10cd5ac0
int __cdecl _FMexact_match(const void* a, const void* b);  // 0x10cd5bd0

// ---- fpmodel.obj
unsigned char __fastcall FPMNeedToStoreToRound(TUPLE* t);  // 0x10b32c90
unsigned char __fastcall FPMNeedToStoreCmp(TUPLE* t);  // 0x10b32d00
unsigned char __fastcall FPMIsTupAssociative(unsigned long opcode);  // 0x10b32eb0
unsigned char __fastcall FPMInliningIsAllowed(FUNC* a, FUNC* b, TUPLE* site);  // 0x10b32f00
void __fastcall FPMPropagateFlags(FUNC* to, FUNC* from);  // 0x10b32f40
unsigned char __fastcall FPMPrecisionsMatch(FUNC* a, FUNC* b, TUPLE* site);  // 0x10b32fa0
unsigned char __fastcall FPMShouldFWait(TUPLE* t, int* unused);  // 0x10b33000

// ---- fpo.obj
void __fastcall FpoShrinkWrapRegisterOffsetHelper(FUNC* f, TUPLE* t, int n, int* pLeft, long* pMask, SHRUNKREGSTRUCT* arr, long off, int* sp);
    // 0x10c2de10
void __fastcall FpoHandleOutOfLineCode(FUNC* f, int n, SHRUNKREGSTRUCT* arr, FRAMEDATACB cb, void* ctx);
    // 0x10c2e060
void __fastcall FpoGenerateFuncFPO(FUNC* f, int n, SHRUNKREGSTRUCT* arr, long start, FRAMEDATACB cb, void* ctx);
    // 0x10c2e230
void __fastcall FpoShrunkrecord(FUNC* f, unsigned long start, unsigned long end, int nregs, int ebpOff, int ebxOff, FRAMEDATACB cb, void* ctx);
    // 0x10c2e300
void __fastcall FpoSehrecord(FUNC* f, void* seh, int ebxOff, FRAMEDATACB cb, void* ctx);  // 0x10c2e3f0
void __fastcall FpoBeginframedata(FUNC* f, int n, long start, FRAMEDATACB cb, void* ctx);  // 0x10c2e540
unsigned long __fastcall FpoCalcEbpProg(FUNC* f, int variant, char** out);  // 0x10c2e610
unsigned long __fastcall FpoAddFunc(FUNC* f, int ebpOff, int ebxOff, int isSeh);  // 0x10c2e6d0
unsigned long __fastcall FpoGenKeySpec(int a, int b, int c);  // 0x10c2e8c0
int __fastcall FpoGetStringOffsetFromKey(unsigned long key, unsigned long flags);  // 0x10c2e920
unsigned long __fastcall FpoAddFuncToTable(const char* s, int len);  // 0x10c2e960
unsigned long __fastcall FpoAppendOffsets(const char* prog, char** out, unsigned long baseLen, int ebpOff, int ebxOff);
    // 0x10c2e9a0
unsigned long __fastcall FpoLengthOfInt(int v);  // 0x10c2eae0

// ---- fppeeps.obj
TUPLE* __fastcall try_op_pop_peep(TUPLE* t);  // 0x10c2bdc0
TUPLE* __fastcall try_rev_op_peep(TUPLE* t);  // 0x10c2c0d0
int __fastcall is_load(unsigned long op);  // 0x10c2c1b0
TUPLE* __fastcall try_fxch_peep(TUPLE* t);  // 0x10c2c220
void __fastcall FldFp0FopMemPeep(TUPLE* fop, TUPLE* fld);  // 0x10c2c930
int __fastcall findFPDepth(int v);  // 0x10c2c9a0
void __fastcall FPexchange(int n);  // 0x10c2c9d0
void __fastcall fppFPXchToTop(TUPLE* t, int n);  // 0x10c2ca20
void __fastcall SaveFPStack(void);  // 0x10c2cb50
void __fastcall CheckFPStack(TUPLE* first);  // 0x10c2cc20
TUPLE* __fastcall try_fld_fstp_peep(TUPLE* t);  // 0x10c2cc90
TUPLE* __fastcall try_fld_fopp_peep(TUPLE* t, int idx);  // 0x10c2cef0
TUPLE* __fastcall try_rev_op_peep2(TUPLE* t, int idx);  // 0x10c2d2b0
TUPLE* __fastcall try_int_move(TUPLE* t);  // 0x10c2d540
void __fastcall FpEliminateFxch(FUNC* f);  // 0x10c2d6e0
int __fastcall FpTrackFPStack(TUPLE* last, TUPLE* first);  // 0x10c2d7d0
void __fastcall FpAssignStackLevelAndFxch(TUPLE* last, TUPLE* first);  // 0x10c2da20

// ---- fpreg.obj
void __fastcall X87MapGFxToSTx(FUNC* f);  // 0x10c2eb00
TUPLE* __fastcall TupAddImplicitDstsSrcs(TUPLE* t);  // 0x10c2ec10
void __fastcall AppendFldZeroToBlock(BLOCK* b, u32 reg);  // 0x10c2ec80
void __fastcall AppendFstpGFxToBlock(BLOCK* b, u32 reg);  // 0x10c2ed30
void __fastcall AppendFxchSTxToBlock(BLOCK* b, u32 st);  // 0x10c2ee30
void __fastcall BalanceBlockWithConstraint(FUNC* f, BLOCK* b, ARC* a, BLOCK* succ);  // 0x10c2eef0
void __fastcall BuildLiveOnEntryAndExitSets(FUNC* f);  // 0x10c2efb0
SBV* __fastcall BvFP0ToFP7(void);  // 0x10c2f380
BLOCK* __fastcall FinalizeBlock(FUNC* f, BLOCK* b, BLOCK* next);  // 0x10c2f4e0
BLOCK* __fastcall InitializeFunctionBlockList(FUNC* f);  // 0x10c2f620
void __fastcall FgCanonicalizeBlock(FUNC* f, BLOCK* b);  // 0x10c2f6c0
BLOCK* __fastcall InsertConstraintAirLockBlockBetween(FUNC* f, BLOCK* pred, ARC* a, BLOCK* succ);  // 0x10c2f790
BLOCK* __fastcall InsertExitToEntryAdjustments(FUNC* f, BLOCK* pred, ARC* a, BLOCK* succ);  // 0x10c2f810
void __fastcall PerformPostMappingPeepholes(FUNC* f);  // 0x10c2f8d0
void __fastcall PerformPreMappingPeepholes(FUNC* f);  // 0x10c2fb40
unsigned long __fastcall PrependFxchSrc(X87STK* stk, TUPLE* before, TUPLE* leaf);  // 0x10c2ff30
void __fastcall PrependFxchGFx(X87STK* stk, TUPLE* before, TUPLE* leaf);  // 0x10c2ff60
void __fastcall PrependFxchSTx(X87STK* stk, TUPLE* before, u32 st);  // 0x10c2ffb0
void __fastcall PrependKillGFx(X87STK* stk, TUPLE* before, TUPLE* leaf);  // 0x10c30030
void __fastcall ProcessBlock(FUNC* f, BLOCK* b);  // 0x10c30170
int __fastcall X87InstrRefsMmxReg(TUPLE* t);  // 0x10c30350
TUPLE* __fastcall processASM(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c303b0
TUPLE* __fastcall processEMMS(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c30510
TUPLE* __fastcall processEgFLD(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c30590
TUPLE* __fastcall processEgFSIN(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c305b0
TUPLE* __fastcall processEgFST(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c30610
TUPLE* __fastcall processEgFADD(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c30700
TUPLE* __fastcall processEgFSUB(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c30870
TUPLE* __fastcall processEgFCOM(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c309e0
TUPLE* __fastcall processCALL(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c310d0
TUPLE* __fastcall processEXITGOTO(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c31190
TUPLE* __fastcall processFMOV(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c31330
TUPLE* __fastcall processFMOV_GFd_GFs(X87STK* stk, TUPLE* t);  // 0x10c31650
TUPLE* __fastcall processFMOV_GFd_STs(X87STK* stk, TUPLE* t);  // 0x10c31c60
TUPLE* __fastcall processFMOV_GFd_Mem(X87STK* stk, TUPLE* t);  // 0x10c31cd0
TUPLE* __fastcall processFMOV_STd_GFs(X87STK* stk, TUPLE* t);  // 0x10c31e70
TUPLE* __fastcall processFMOV_STd_Mem(X87STK* stk, TUPLE* t);  // 0x10c31f50
TUPLE* __fastcall processFMOV_Mem_GFs(X87STK* stk, TUPLE* t);  // 0x10c32000
TUPLE* __fastcall processFMOV_STd_STs(X87STK* stk, TUPLE* t);  // 0x10c320c0
TUPLE* __fastcall processFCVT(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c32140
TUPLE* __fastcall processMiscFP(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c321f0
TUPLE* __fastcall processSIDEEFFECT(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c322d0
TUPLE* __fastcall processEgFNOP(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c323b0
TUPLE* __fastcall processEgFATAN(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c323c0
TUPLE* __fastcall processEgFTAN(X87STK* stk, FUNC* f, BLOCK* b, TUPLE* t);  // 0x10c32410
TUPLE* __fastcall ProcessAnST0Result(X87STK* stk, TUPLE* d, TUPLE* after);  // 0x10c324d0
BLOCK* __fastcall PropagateBlocksLiveOnExit(FUNC* f, BLOCK* b, BLOCK* next);  // 0x10c32550
void __fastcall SetGFxLifeAndDeath(FUNC* f);  // 0x10c32630
int __fastcall validateInstructionIsMapped(TUPLE* t);  // 0x10c32780
int __fastcall validateSrcIsMapped(TUPLE* l, TUPLE* t);  // 0x10c32850
void __fastcall X87StkCopy(X87STK* src, X87STK* dst);  // 0x10c328d0
int __fastcall X87StkEQ(X87STK* a, X87STK* b);  // 0x10c32920
void __fastcall X87StkMapGFxToSTx(X87STK* stk, TUPLE* l);  // 0x10c329c0
void __fastcall X87StkMapSTxToGFxAndPop(X87STK* stk, TUPLE* t, TUPLE* src, TUPLE* dst);  // 0x10c32a20
int __fastcall X87StkOrderGFxSrc(X87STK* stk, TUPLE* t);  // 0x10c32b80
void __fastcall X87StkPop(X87STK* stk);  // 0x10c32db0
void __fastcall X87StkPushGFx(X87STK* stk, TUPLE* l);  // 0x10c32ec0
void __fastcall X87StkRaiseGFxyToST01(X87STK* stk, TUPLE* before, TUPLE* x, TUPLE* y);  // 0x10c33030
int __fastcall X87StkRaiseAndMapSrcsToST0X(X87STK* stk, TUPLE* t, int mode);  // 0x10c33100
void __fastcall X87StkMapSrcsToSTxy(X87STK* stk, TUPLE* t);  // 0x10c332e0
unsigned long __fastcall X87StkWhichStxDoesSrcMapTo(X87STK* stk, TUPLE* l);  // 0x10c33330
void __fastcall X87StkRenameGFxToST0(X87STK* stk, TUPLE* l);  // 0x10c33390
void __fastcall X87StkSwap(X87STK* stk, unsigned long st);  // 0x10c334c0
SBV* __fastcall FPInitialRegPressure(FUNC* f, SBV* set);  // 0x10c337d0
void __fastcall TryToReverseFCOMP(TUPLE* t);  // 0x10c33f00
void __fastcall FPSpillcosts(FUNC* f, SBV* set);  // 0x10c340d0
SYM* __fastcall FPAddToPriorityList(SBV* set, SYM* head0);  // 0x10c34a40
SYM* __fastcall FPSpillWorthless(FUNC* f, SYM* list, SBV* splits);  // 0x10c34c20
int __fastcall FPCheckColorability(FUNC* f, SYM* w, SBV* S);  // 0x10c34f80
int __fastcall GetFPStackLevel(TUPLE* t);  // 0x10c35ac0
int __fastcall SplitAtMismatchedFlowJoinPoints(FUNC* f, SYM* w);  // 0x10c35bb0
int __fastcall SplitAtPostDefEndPoints(SYM* w, TUPLE* e);  // 0x10c360a0
SBV* __fastcall GetLiveColoredAtInstr(TUPLE* t, SBV* S);  // 0x10c36210
int __fastcall InsertColoredLifetimeEndSplit(TUPLE* P, SYM* w, SYM* c, UNDOINFO* undo);  // 0x10c363b0
SBV* __fastcall FPUpdateRegisterPressure(FUNC* f, SYM* w, SBV* colored, SBV* all);  // 0x10c366f0
void __fastcall FPRewriteAsReal(FUNC* f, SBV* all, SBV* colored);  // 0x10c377a0
SYM* __fastcall FPRemoveSplitGlobregs(SYM* splitsSym, SYM* head0);  // 0x10c38530
TUPLE* __fastcall FPMakeSplitPoint(TUPLE* t, SBV* plus);  // 0x10c38690
int __fastcall FLDCost(SYM* s, FUNC* f);  // 0x10c386b0
int __fastcall FOPCostDif(SYM* s, FUNC* f);  // 0x10c38710
void __fastcall FPHoistOutOfLoop(LOOP* loop, TUPLE* t, SYM* sym, SBV* unused, FUNC* f);  // 0x10c38770
int __fastcall CanFoldPop(TUPLE* t);  // 0x10c38ce0
void __fastcall MoveEndPoints(TUPLE* t);  // 0x10c38d40
TUPLE* __fastcall CanExtendLifetime(SYM* w, TUPLE* e, TUPLE* z, SBV* Y);  // 0x10c38e40
void __fastcall UndoDummy(TUPLE* dummy);  // 0x10c39200
void __fastcall FPSinkIndirStores(void);  // 0x10c39270

// ---- gc.obj
int __fastcall GCPropogateInstrGCRefs(TUPLE* t);  // 0x10c73eb0
int __fastcall GCSetGCPtrRefonSDSUChainUpwards(TUPLE* t);  // 0x10c73fe0
int __fastcall GCSetGCPtrRefonSDSUChainDownwards(TUPLE* t);  // 0x10c740e0
unsigned char __fastcall GCHashEntryIsInteriorPointer(HASHENTRY* e);  // 0x10c742d0

// ---- get_err.obj
void __fastcall preload_msgs(void);  // 0x10b02850
unsigned short* __fastcall get_msg(int unused, int msg);  // 0x10b028c0
unsigned short* __fastcall get_message(unsigned short* res);  // 0x10b02970

// ---- getattr.obj
FENODE* __fastcall getattrib(int op, FUNC* f, FENODE* n);  // 0x10b33060
void __fastcall do_type(FENODE* n);  // 0x10b334b0
int __fastcall iltype(TY ty);  // 0x10b335c0

// ---- getflags.obj
int __fastcall tailsubstr(const u16* s, const u16* pat);  // 0x10b02a10
int __fastcall crack_cmd(const P2SWITCH* tab, int unused1, int unused2, const u16* arg);  // 0x10b02ab0
void __fastcall substr(const u16* arg, P2SWITCH* e);  // 0x10b02c70
int __fastcall getnumber(const u16* s);  // 0x10b02ec0
int __fastcall tailmatch(const u16* s, const u16* pat);  // 0x10b02f50
u16** __fastcall copyover(void);  // 0x10b02fb0
void __fastcall unconcat(u16* p);  // 0x10b03020

// ---- globdf.obj
void __fastcall GdfMarkRegionConstantsLoop(LOOP* loop);  // 0x10b338f0
void __fastcall GdfInitFlowGraphNode(BLOCK* b, int flags);  // 0x10b340b0
SBV* __fastcall GdfCalcUserSyms(int pool);  // 0x10b343d0
void __fastcall GdfUpdateLiveDead(BLOCK* b, unsigned char* changed);  // 0x10b34920
void __fastcall GdfInsertArtificialAssign(FUNC* f, TUPLE* t, BLOCK* blk);  // 0x10b34cb0
void __fastcall GdfInsertAssertion(FUNC* f, TUPLE* t, BLOCK* blk);  // 0x10b35500
unsigned long __fastcall GdfGetNaNSafeFloatAssertion(unsigned long op, int unused);  // 0x10b35920
void __fastcall GdfUpdateGenKillForLiveDead(TUPLE* t, BLOCK* b);  // 0x10b35a80
void __fastcall GdfGenSym(SYM* s);  // 0x10b35b60
void __fastcall GdfKillSym(SYM* s);  // 0x10b35cb0
void __fastcall GdfGenAliases(unsigned int pas);  // 0x10b35d90
void __fastcall GdfInstrLiveDead(TUPLE** next, int unused, TUPLE* t, SBV* live, SBV* dead, TUPLE** nextOut);
    // 0x10b36da0
unsigned char __fastcall GdfIsSymLive(SYM* s, SBV* live);  // 0x10b37da0
unsigned char __fastcall GdfIsSymDead(SYM* s, SBV* dead);  // 0x10b37dc0
void __fastcall GdfSetSymLive(TUPLE* l, SBV* live, SBV* dead);  // 0x10b37de0
void __fastcall GdfSetSymDead(TUPLE* l, SBV* live, SBV* dead);  // 0x10b37f30
void __fastcall GdfSetAliasSymsLive(unsigned pas, SBV* dead, SBV* live);  // 0x10b38000
void __fastcall GdfMarkNonDeadIndirs(SYM* s);  // 0x10b38140
void __fastcall GdfUpdateDeadIndirList(SYM* s, unsigned pas);  // 0x10b38190
TUPLE* __fastcall GdfFindNextLabelOrRealInstr(TUPLE* t, int* skipped);  // 0x10b38270
void __fastcall GdfHandleExitGoto(TUPLE* t, int toExit);  // 0x10b382d0
void __fastcall GdfInstrSdsu(TUPLE** next, SBV* b2, TUPLE* t, SBV* a, SBV* b, SBV* c, TUPLE** nextOut);
    // 0x10b38a10
SYM* __fastcall GdfFindSingleUseSym(SBV* set, SYM* s, SBV* other);  // 0x10b38ce0
void __fastcall GdfZeroGenKillForAvail(void);  // 0x10b38d90
void __fastcall GdfTermGenKillForAvail(void);  // 0x10b38dc0
void __fastcall GdfUpdateGenKillForAvail(TUPLE* t);  // 0x10b38ec0
void __fastcall GdfGenExprSym(SYM* hsh);  // 0x10b39330
void __fastcall GdfKillExpr(SYM* s, SYM* base);  // 0x10b39370
void __fastcall GdfKillAssigns(SYM* s, SYM* base);  // 0x10b39400
void __fastcall GdfKillAliasesSym(SYM* s);  // 0x10b39480
void __fastcall GdfUpdateAvail(BLOCK* b, char* changed);  // 0x10b39560
void __fastcall GdfUpdateAvailConservative(BLOCK* b, char* changed);  // 0x10b395d0
int __fastcall GdfQueryCodeMotionInNestedLoops(LOOP* l);  // 0x10b39690
void __fastcall GdfUpdateLoopAvail(BLOCK* b, char isHead, char* changed);  // 0x10b397f0
void __fastcall GdfInteriorPtrSdsu(TUPLE* t, TUPLE** nextOut);  // 0x10b398e0
void __fastcall GdfSDSUInterf(FUNC* f);  // 0x10b39a70
int __fastcall GdfSDSUInterfInstr(TUPLE* t);  // 0x10b39ae0
int __fastcall GdfSDSUInterfHelper(TUPLE* t, TUPLE** pt, TUPLE* use);  // 0x10b39b80
int __fastcall GdfSDSUInterfLeafHelper(TUPLE* l, TUPLE** pt, TUPLE* use);  // 0x10b39bc0
void __fastcall GdfSdsuRestoreTemps(TUPLE* first, TUPLE** pend);

// ---- globregs.obj
void __fastcall GrgMarkDummyGlobreg(TUPLE* leaf);  // 0x10b562b0
void __fastcall GrgIdentifyCandidates(FUNC* f);  // 0x10b562e0
void __fastcall Globregs(FUNC* f);  // 0x10b563f0
void __fastcall GrgCollectEnterKilledLocal(FUNC* f);  // 0x10b566c0
TUPLE* __fastcall GrgRewriteImmedAsReg(TUPLE* instr, TUPLE* leaf, unsigned long* count);  // 0x10b56700
int __fastcall EnumerateSymbols(unsigned long n);  // 0x10b568f0
void __fastcall GrgAvoidFpEnterloads(FUNC* f);  // 0x10b56b80
void __fastcall ReachingOccurGenKill(FUNC* f, int nsyms);  // 0x10b56f20
void __fastcall GrgAvoidLousyLoadsInLoops(FUNC* f, LOOP* l);  // 0x10b57c60
void __fastcall AvoidAirlocks(FUNC* f);  // 0x10b581f0
TUPLE* __fastcall GetEnterInsertPoint(BLOCK* b, SYM* sym, FUNC* f);  // 0x10b58500
int __fastcall CanExtendLiveness(unsigned long n, BLOCK* from, BLOCK* to);  // 0x10b58650
int __fastcall CanExtendLivenessAux(unsigned long n, BLOCK* from, BLOCK* stop, SBV* seen);  // 0x10b586c0
void __fastcall DoExtendLiveness(SBV* set, BLOCK* from, BLOCK* to);  // 0x10b587a0
void __fastcall DoExtendLivenessAux(SBV* set, BLOCK* from, BLOCK* stop, SBV* seen);  // 0x10b58800
void __fastcall Enterloads(FUNC* f);  // 0x10b588e0
void __fastcall UndoRegCandidate(FUNC* f, SYM* sym, TUPLE* t);  // 0x10b597e0
int __fastcall ComputeLifetimes(BLOCK* last, int nsyms);  // 0x10b59a20
int __fastcall NewLifetime(SYM* s, int n);  // 0x10b5a8f0
SYM* __fastcall SetUpSyms(SYM* prev, SBV* set, SBV* lives, int* next);  // 0x10b5a970
void __fastcall CreateGlobregs(SYM** lifeToSym);  // 0x10b5abe0
void __fastcall RewriteAsGlobregs(FUNC* f, GLOBREG** lifeToGlob);  // 0x10b5ae50
void __fastcall RewriteNewBLTsAsGlobregs(FUNC* f);  // 0x10b5b6c0
TUPLE* __fastcall GrgGetOpeqDst(TUPLE* t, unsigned char n);  // 0x10b5b890
void __fastcall InitLoopRefdSyms(LOOP* l, unsigned long nsyms);  // 0x10b5b8b0
int __fastcall LoopSharesExits(LOOP* l);  // 0x10b5ba50
int __fastcall LoopTailsBadFlow(LOOP* l);  // 0x10b5baa0
void __fastcall PropagateRefsUp(LOOP* l);  // 0x10b5baf0
int __fastcall CanRemoveDeadDef(TUPLE* t);  // 0x10b5bbb0
SYM* __fastcall FindMapSym(SYM* s, SYM* base);  // 0x10b5bdc0
int __fastcall IsSymRefd(SYM* sym, TUPLE* t);  // 0x10b5bf40
void __fastcall GrgSetLineNum(TUPLE* t, FUNC* f);  // 0x10b5bf80
int __fastcall GrgKillerTuple(TUPLE* t);  // 0x10b5bfe0
unsigned int __fastcall GrgImmedTupleHash(TUPLE* leaf, SYM* sym);  // 0x10b5c050
BLOCK* __fastcall GrgFindNearestDominator(FBV* dom, BLOCK* b, ARC* a);  // 0x10b5c0c0
void __fastcall GrgSpillCheapSyms(FUNC* f);  // 0x10b5c160

// ---- graph.obj
GRNODE* __fastcall GrAddNode(GRAPH* g);  // 0x10b5cbc0
GRNODE* __fastcall GrInsertNode(GRAPH* g, GRNODE* before);  // 0x10b5cc10
GREDGE* __fastcall GrAddEdge2(GRAPH* g, GRNODE* src, GRNODE* dst);  // 0x10b5cc70

// ---- gz.obj
void __fastcall RtcInitSeg(void);  // 0x10b5cdb0
void __fastcall RtcEmitInitialization(void);  // 0x10b5ce50
void __fastcall RtcEmitSymb(char* name1, char* name2, SSR* seg);  // 0x10b5cea0
TUPLE* __fastcall RtcGetOverflowFnName(TUPLE* t);  // 0x10b5d1d0
void __fastcall RtcAllocateAddrTaken(SSR* s);  // 0x10b5d330
void __fastcall RtcReallocateLocal(SSR* s);  // 0x10b5d370
TUPLE* __fastcall RtcEmitFrameDescriptor(FUNC* f, TUPLE* last);  // 0x10b5d3d0
void __fastcall RtcUninitAddSym(SYM* sym);  // 0x10b5d870
void __fastcall RtcUninitMakeChecks(FUNC* f);  // 0x10b5d8b0
void __fastcall RtcUninitUse(TUPLE* where, int idx, SYM* sym);  // 0x10b5e0b0
void __fastcall RtcInsertAllocaChecks(FUNC* f);  // 0x10b5e2b0

// ---- gzmd.obj
TUPLE* __fastcall RtcMDAddChkEsp(FUNC* f, TUPLE* where, unsigned long adjust);  // 0x10c398f0
void __fastcall RtcMDAddCallEspCheck(TUPLE* call);  // 0x10c39af0
TUPLE* __fastcall RtcMDInsertStackInitialization(FUNC* f, TUPLE* where, int size, int offset);  // 0x10c3a330
TUPLE* __fastcall RtcMDCheckStackVars(TUPLE* where, int flag);  // 0x10c3a710

// ---- half.obj
void __fastcall Half(FUNC* f);  // 0x10c3aa80
void __fastcall HalfTuple(TUPLE* t);  // 0x10c3aae0
unsigned __fastcall IsHalf(int skipFlags, TUPLE* leaf, int noSrcRetry);  // 0x10c3aec0
unsigned __fastcall IsHalfShr(TUPLE* t, int* nbytes, TUPLE** shr);  // 0x10c3b0e0
int __fastcall IsHalfAndShr(TUPLE* leaf, int* nbytes, TUPLE** shr);  // 0x10c3b230
TUPLE* __fastcall SkipLenCvt(TUPLE* leaf, int flags);  // 0x10c3b3b0
TUPLE* __fastcall HalfGen(TUPLE* leaf, TUPLE* dst, TY ty, int keep, int code);  // 0x10c3b490
TUPLE* __fastcall LoadByteToByte(TUPLE* leaf, TUPLE* dst, TY ty, TUPLE* instr, int n, int keep);  // 0x10c3b740
TUPLE* __fastcall byteopr(TUPLE* leaf, int off, int mk);  // 0x10c3b970
int __fastcall is_const(TUPLE* leaf, int v);  // 0x10c3ba20
TUPLE* __fastcall HalfSrcIsLoByte(TUPLE* leaf);  // 0x10c3ba40

// ---- hash.obj
void __fastcall HshCompareAssertion(TUPLE* t);  // 0x10b5f0a0
void __fastcall HshFixDst(FUNC* f, TUPLE* t, TUPLE* leaf);  // 0x10b5f0f0
void __fastcall HshCleanupFPKillVectors(unsigned pas, SBV* v);  // 0x10b5fe50
void __fastcall HshCleanupPtrKillVectors(unsigned pas, SBV* v);  // 0x10b5ffc0
void __fastcall HshMarkKillVectorsUpdated(unsigned pas);  // 0x10b601a0
void __fastcall HshUpdateKillVectors(SYM* s);  // 0x10b60210
void __fastcall HshInjectMassiveData(void);  // 0x10b60780
void __fastcall HshBuildKillLists(void);  // 0x10b607f0
unsigned char __fastcall HshCmpLeafs(TUPLE* a, TUPLE* b);  // 0x10b60900

// ---- ilpdb.obj
tagILPDB* __fastcall InitializePDB(unsigned short* name, unsigned short* unused);  // 0x10b03150
char* __fastcall GetMoreIL(tagILPDB* p, char* streamName, unsigned int* size);  // 0x10b031e0

// ---- iltcg.obj
void __fastcall IltcgInit(unsigned short* name, unsigned long end, unsigned long off);  // 0x10b60a90
void __fastcall IltcgImportSection(OBJFOBJ* sec, ILTCGOBJ* obj, void* map);
int __fastcall IltcgSectionKind(char* name);

// ---- imeta.obj
#ifndef IsEqualGUID     // guiddef.h (windows.h) makes it a macro
int __fastcall IsEqualGUID(const GUID* a, const GUID* b);  // 0x10b60bb0
#endif
void __fastcall DecoderInit(ILDECODER* d, const unsigned char* hdr);  // 0x10b60e80
void __fastcall IMetaOpenScope(CILMETASCOPE* scope, char* data, unsigned cb);  // 0x10b60f30
void __fastcall IMetaLoadALink(void);  // 0x10b61050
void __fastcall IMetaUnloadALink(void);  // 0x10b610d0
void __fastcall IMetaOpenImportedScope(ASSEMBLYLIST* al, unsigned short* path);  // 0x10b61100
unsigned short* __fastcall IMetaGetAlternativeScopeName(unsigned short* path);  // 0x10b61360
void __fastcall IMetaGetImportedMetaData(void);  // 0x10b61400
void __fastcall IMetaCloseImportedScopes(void);  // 0x10b61470
unsigned long __fastcall IMetaSigCompressData(unsigned long val, void* buf);  // 0x10b614e0
void __fastcall IMetaWrite(CILMETASCOPE* scope);  // 0x10b61540
unsigned long __fastcall IMetaMakeGlobal(CILMETASCOPE* scope, const char* name, unsigned char* sig, int cbSig, int isMethod);
    // 0x10b615b0
unsigned long __fastcall IMetaClassToken(CILMETASCOPE* scope, const unsigned short* name);  // 0x10b616c0
char* __fastcall IMetaMakePrettyName(const unsigned short* type, const unsigned short* method);  // 0x10b61740
void __fastcall IMetaDeleteMethodDef(CILMETASCOPE* scope, int unused1, int tok);  // 0x10b61830
void __fastcall IMetaCreateUniqStruct(CILMETASCOPE* scope, CORSIG* out, int size, unsigned int id);  // 0x10b618f0
unsigned int __fastcall IMetaResolveTypeRef(CILMETASCOPE* scope, unsigned token, CILMETASCOPE* from);
    // 0x10b61bb0
unsigned short* __fastcall IMetaGetScopeName(CILMETASCOPE* scope, int unused);  // 0x10b61ca0
unsigned short* __fastcall IMetaGetModuleRefName(CILMETASCOPE* scope, unsigned token, int unused);  // 0x10b61d40
unsigned short* __fastcall IMetaGetStrongAssemblyName(CILMETASCOPE* scope, unsigned token, int flag);
    // 0x10b61d90
struct tagCILMETASCOPE* __fastcall IMetaFindAssemblyByWeakName(unsigned short* name, unsigned int token);
    // 0x10b62070
struct tagCILMETASCOPE* __fastcall IMetaFindAssemblyByName(const unsigned short* name, unsigned int token);
    // 0x10b62110
unsigned long __fastcall IMetaGetInlineeMemberFlags(CILMETASCOPE* scope, unsigned int member, unsigned int callerClass);
    // 0x10b62180
void __fastcall IMetaSetTypeProperties(struct tagOONODE* node, unsigned int token, CILMETASCOPE* scopeIn, int scopeIdx);
    // 0x10b62300
int __fastcall IMetaResolveTypeRefImport(CILMETASCOPE* scope, unsigned int token, unsigned short** pName, CILMETASCOPE** pScope, unsigned short** pOwner, int* pIdx, unsigned int* pTd);
    // 0x10b62a00
unsigned int __fastcall IMetaFindTypeDefByName(CILMETASCOPE* scope, const unsigned short* name, unsigned int enclosing, int* pIdx);
    // 0x10b62be0
unsigned long __fastcall IMetaGetTypeDefFlags(CILMETASCOPE* scope, unsigned long idx, unsigned int token);
    // 0x10b62c80
int __fastcall IMetaIsDirectAncestor(CILMETASCOPE* scope, unsigned int cls, CILMETASCOPE* scope2, unsigned int ancestor);
    // 0x10b62cd0
unsigned int __fastcall IMetaFindTypeFromScope(CILMETASCOPE* to, CILMETASCOPE* from, unsigned int token);
    // 0x10b62e10
unsigned long __fastcall IMetaGetMemberFlags(CILMETASCOPE* scope, unsigned int member);  // 0x10b62ed0
struct tagCORSIG* __fastcall IMetaGetTypeSigFromToken(struct tagMOD* mod, unsigned int token, int withPrefix, enum CorElementType prefix);
    // 0x10b62f10
enum CorElementType __fastcall IMetaGetBaseTypeFromTypeSpec(CILMETASCOPE* scope, unsigned int token, unsigned int* pBase);
    // 0x10b63140
unsigned int __fastcall IMetaGetTokenFromMemberRef(CILMETASCOPE* scope, unsigned int token);  // 0x10b631c0
int __fastcall IMetaIsTypeToken(unsigned int token);  // 0x10b632e0
int __fastcall IMetaTypeHasCCTor(CILMETASCOPE* scope, int idx, unsigned int td);  // 0x10b63310
int __fastcall IMetaHasClassSecurityCheckHelper(CILMETASCOPE* scope, unsigned int member);  // 0x10b63370
int __fastcall IMetaHasSecurityCheck(CILMETASCOPE* scope, unsigned int method);  // 0x10b633e0
int __fastcall IMetaCanInlineSecurity(CILMETASCOPE* callerScope, unsigned int caller, CILMETASCOPE* calleeScope, unsigned int callee);
    // 0x10b63420
int __fastcall IMetaFindPinnedInSigModifier(const unsigned char* sig, unsigned long cb, const unsigned char** pEnd, unsigned long* pLen);
    // 0x10b634e0
unsigned long __fastcall IMetaSkipSigModifier(const unsigned char* sig, unsigned long cb);  // 0x10b635b0
enum CorElementType __fastcall IMetaPeekElementType(const unsigned char* sig, unsigned long cb, unsigned long* pOff);
    // 0x10b63680
unsigned long __fastcall IMetaGetTypeSig(const unsigned char* sig, unsigned long cb, CORSIG** out, int pool);
    // 0x10b63960
unsigned int __fastcall IMetaGetTokenFromScope(CILMETASCOPE* src, CILMETASCOPE* dst, unsigned int tk);
    // 0x10b63a40
unsigned long __fastcall IMetaCopySigToken(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, unsigned char* out, unsigned long cb, unsigned long* outcb);
    // 0x10b64170
unsigned long __fastcall IMetaCopySigModifier(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, unsigned char* out, unsigned long cb, unsigned long* outcb);
    // 0x10b64200
unsigned long __fastcall IMetaCopyElementType(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, unsigned char* out, unsigned long cb, unsigned long* outcb, enum CorElementType* pEt);
    // 0x10b64320
unsigned long __fastcall IMetaCopySig(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, const unsigned char** pOut, unsigned long cb, unsigned long* outcb);
    // 0x10b64800
unsigned long __fastcall IMetaCopyMethodSig(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, const unsigned char** pOut, unsigned long cb, unsigned long* outcb);
    // 0x10b648c0
struct tagCORSIG* __fastcall IMetaCopyCorSigToScope(CILMETASCOPE* src, CILMETASCOPE* dst, struct tagCORSIG* sig, int pool);
    // 0x10b64b50
unsigned long __fastcall IMetaGetSigInfo(CILMETASCOPE* scope, const unsigned char* sig, unsigned long cb, unsigned int* pKind, unsigned int* pSize, CORSIG** pRet, unsigned int* pCC, int* pNArgs, int* pHasThis, int pool);
    // 0x10b64f70
unsigned int __fastcall IMetaGetClassSize(CILMETASCOPE* scope, unsigned long token);  // 0x10b651e0
unsigned long __fastcall IMetaCorSigUncompressToken(unsigned char* p, unsigned int* pOut);  // 0x10b653c0
void __fastcall IMetaExeReadInit(CILMETASCOPE* scope, unsigned short* path, void* data, unsigned long cb);
    // 0x10b65410
int __fastcall IMetaGetSymbolStoreFileName(CILMETASCOPE* scope, unsigned short* buf, unsigned long* pLen);
    // 0x10b65520
void __fastcall IMetaExeReadFinish(CILMETASCOPE* scope);  // 0x10b655c0
void __fastcall IMetaEmit(CILMETASCOPE* scope, unsigned long (__fastcall* write)(unsigned char*, unsigned long));
    // 0x10b65630
int __cdecl MSILEHClauseSort(const void* a, const void* b);  // 0x10b65690
int __cdecl MSILEHMarkerSort(const void* a, const void* b);  // 0x10b656c0
void __fastcall IMetaGetDefdFuncSyms(CILMETASCOPE* scope, unsigned long methodTok, int unused);  // 0x10b658e0
void __fastcall IMetaEnumerateDefdMethods(CILMETASCOPE* scope, unsigned long unused, int current);  // 0x10b65a20
char __fastcall IMetaGetMethodType(CILMETASCOPE* scope, unsigned long token);  // 0x10b65b60
void __fastcall IMetaGetFuncData(CILMETASCOPE* scope, void* ilHdr, unsigned long token, unsigned int** argKinds, unsigned int** argSizes, CORSIG*** argSigs, unsigned int** locKinds, unsigned int** locSizes, CORSIG*** locSigs, unsigned int* p10, unsigned char** p11, unsigned int* initLocals, int* p13, unsigned int* nEhMarks, void** ehMarks, int flag);
    // 0x10b65cb0
void __fastcall IMetaCheckSize(CORSIGBUILDER* b, unsigned long need);  // 0x10b66540
void __fastcall IMetaEncodeElementType(CORSIGBUILDER* b, enum CorElementType et);  // 0x10b66590
void __fastcall IMetaEncodeULong(CORSIGBUILDER* b, unsigned long v);  // 0x10b665c0
unsigned long __fastcall IMetaGetCustomAttributeData(char* name, char* out);  // 0x10b66640
unsigned int __fastcall IMetaGetTypeRefToken(CILMETASCOPE* scope, unsigned int* cache, const unsigned short* name, int visualc);
    // 0x10b66700
unsigned int __fastcall IMetaGetMethodParentToken(CILMETASCOPE* scope, unsigned int method);  // 0x10b667a0
unsigned long __fastcall IMetaDefineMemberDef(CILMETASCOPE* scope, char* name, unsigned long flags, const unsigned char* sig, unsigned long cb, unsigned int cplus);
    // 0x10b66800
unsigned long __fastcall IMetaDefineMemberRef(CILMETASCOPE* scope, char* name, unsigned char* sig, unsigned long cb, unsigned int parent);
    // 0x10b668c0
unsigned long __fastcall IMetaAddNewMemberDef(CILMETASCOPE* scope, char* name, unsigned long nparams, unsigned char flags, struct tagCORSIG* ret, struct tagCORSIG* params, unsigned long dflags, unsigned char hasThis, unsigned int cplus);
    // 0x10b66980
unsigned long __fastcall IMetaAddNewMemberRef(CILMETASCOPE* scope, char* name, unsigned long nparams, unsigned long hasVarargs, struct tagCORSIG* ret, struct tagCORSIG* varargSig, struct tagCORSIG** params, unsigned int* retParent, unsigned char hasThis, unsigned char explicitThis, unsigned int parent);
    // 0x10b66a40
unsigned long __fastcall IMetaAddCustomAttribute(CILMETASCOPE* scope, unsigned int target, unsigned int* ctorCache, char* arg, const unsigned short* typeName, int visualc);
    // 0x10b66c70
void __fastcall IMetaGetFieldInfo(CILMETASCOPE* scope, unsigned long field, unsigned int* pCls, unsigned int* pSize, struct tagCORSIG** pSig, int pool);
    // 0x10b66df0
unsigned long __fastcall IMetaGetFieldTypeDefToken(CILMETASCOPE* scope, unsigned long field);  // 0x10b66f80
unsigned long __fastcall IMetaGetFieldRVA(CILMETASCOPE* scope, unsigned long field);  // 0x10b67000
int __fastcall IMetaIsMethodToken(CILMETASCOPE* scope, unsigned long token);  // 0x10b67090
char* __fastcall IMetaGetMethodInfo(CILMETASCOPE* scope, unsigned long token, unsigned int* pKind, unsigned int* pSize, struct tagCORSIG** pRet, unsigned int* pCC, char** pOwner, int pool);
    // 0x10b67120
int __fastcall IMetaGetFullClassName(CILMETASCOPE* scope, unsigned int token, char* buf, int cap);  // 0x10b67290
char* __fastcall IMetaGetName(CILMETASCOPE* scope, unsigned long token, char** pOwner);  // 0x10b673f0
void __fastcall IMetaExtractDebugInfo(CILMETASCOPE* scope, unsigned long method, COMLINEINFO** pLines, unsigned int* pCount, char*** pNames, unsigned int nLocals, int flag);
    // 0x10b679e0
unsigned char __fastcall IMetaMapGuidToChksum(GUID* g);  // 0x10b67df0
int __fastcall IMetaExtractLanguage(CILMETASCOPE* scope);  // 0x10b67f20
int __fastcall IMetaMapGuidToLanguage(GUID* g);  // 0x10b67fd0
int __fastcall IMetaTokenIsDefOfMethodSpec(CILMETASCOPE* scope, unsigned long method, unsigned long spec);
    // 0x10b68590
#ifndef _WINDOWS_
unsigned long __stdcall CMapToken_AddRef(void* self);
#endif
#ifndef _WINDOWS_
long __stdcall CMapToken_Map(void* self, unsigned from, unsigned to);
#endif
#ifndef _WINDOWS_
long __stdcall CMapToken_QueryInterface(void* self, const GUID* riid, void** ppv);
#endif
#ifndef _WINDOWS_
unsigned long __stdcall CMapToken_Release(void* self);
#endif
const unsigned char* __fastcall COR_ILMETHOD_SECT_Next(const unsigned char* sect);
unsigned long __fastcall CorSigCompressData(unsigned long val, void* p);
unsigned long __fastcall CorSigCompressToken(unsigned int tk, void* p);
unsigned long __fastcall CorSigUncompressData(const unsigned char* p, unsigned long* pOut);
long __fastcall CorSigUncompressDataEx(const unsigned char* p, unsigned long* pOut, unsigned long* pcb);
unsigned long __fastcall CorSigUncompressSignedInt(const unsigned char* p, int* pOut);
unsigned long __fastcall CorSigUncompressToken(const unsigned char* p, unsigned int* pOut);
void __fastcall IMetaBuildEHMarkers(unsigned short n, void* clauses, unsigned int* outCount, void** outMarks, int unused);
int __fastcall IMetaConvertCorElemType(CILMETASCOPE* scope, const unsigned char* sig, unsigned long cb, unsigned int* pKind, unsigned int* pSize);
unsigned long __fastcall IMetaCopySubSignature(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, unsigned char* out, unsigned long cb, unsigned long* outcb);
unsigned long __fastcall IMetaCopyTypeSig(CILMETASCOPE* src, CILMETASCOPE* dst, const unsigned char* sig, const unsigned char* out, unsigned long cb, unsigned long* outcb);
unsigned int __fastcall IMetaGetVisualCScope(CILMETASCOPE* scope);
unsigned long __fastcall IMetaSkipSubSignature(const unsigned char* sig, unsigned long cb);
void __cdecl imeta_static_init(void);

// ---- inasm.obj
TUPLE* __fastcall InaExpandAsm(FUNC* f, unsigned char* p, SYMTAB* st);  // 0x10c3bac0
unsigned char* __fastcall ExpandOpnd(TUPLE** out, unsigned char* p, SYMTAB* st, int op, int size);  // 0x10c3cfa0
unsigned char* __fastcall ExpandOpndEx(TUPLE** out, unsigned char* p, SYMTAB* st, int op, int* sizep);
    // 0x10c3cfc0
TUPLE* __fastcall InaDefaultReg(int op, unsigned short ty);  // 0x10c3dcf0
int __fastcall InaAsmPhysregInstrKills(TUPLE* t, SBV* kills);  // 0x10c3dd50
void __fastcall InaAsmPhysregKills(TUPLE* t, SBV* kills, SBV* uses);  // 0x10c3e210

// ---- inline.obj
void __fastcall InlCreateWarning(unsigned int level, int number, unsigned short* text);  // 0x10b685f0
void __fastcall InlEmitAllWarnings(void);  // 0x10b686a0
void __fastcall InlInit(unsigned __int64 nInstrs);  // 0x10b68750
void __fastcall InlSetConsts(void);  // 0x10b687c0
void __fastcall InlInitUsrSetting(INLINECONSTS* c);  // 0x10b68810
void __fastcall InlInitLtcgSetting(unsigned __int64 nInstrs);  // 0x10b68980
void __fastcall InlInitNative(void);  // 0x10b68a20
void __fastcall InlInitNativeByte(void);  // 0x10b68c20
void __fastcall InlInitWvm(void);  // 0x10b68e40
void __fastcall Inline(FUNC* f);  // 0x10b69110
int __fastcall PosOfHighBit(unsigned __int64 x);  // 0x10b693a0
unsigned __int64 __fastcall ApproxMulDiv(unsigned __int64 a, unsigned __int64 b, unsigned __int64 scale);
    // 0x10b693d0
int __fastcall DoInline(FUNC* f, int depth, int budget, int flags, unsigned __int64 weight);  // 0x10b694e0
int __fastcall ValidateInlineeSwitches(MODULE* m, SSR_FUNC* e);  // 0x10b69820
int __fastcall ConsiderCandidate(CAND* cand, FUNC* f, int depth, int maxDepth, int* budget, unsigned char* life, int flags, int nRemain, __int64 weight);
    // 0x10b69860
SSR_FUNC* __fastcall GetCandidateEntry(TUPLE* call);  // 0x10b69a80
void __fastcall WarnForFailedInline(SSR_FUNC* e, TUPLE* call);  // 0x10b69aa0
int __fastcall InlMightInlineEntry(SSR_FUNC* e, FUNC* f);  // 0x10b69b50
int __fastcall InlCallTupleIsCandidate(TUPLE* call, FUNC* f, int a3, int a4, int a5);  // 0x10b69bd0
int __fastcall InlCallTupleIsPtInlCandidate(TUPLE* call, FUNC* f, SSR_FUNC* e, int a4);  // 0x10b69d60
int __fastcall ShouldInlineCallTuple(CAND* cand, FUNC* f, int depth, int maxDepth, int budget, unsigned char life, __int64 weight);
    // 0x10b69e90
int __fastcall InlCallGraphDecision(CGNODE* cg, CAND* cand, FUNC* f, unsigned char life);  // 0x10b6a040
unsigned char __fastcall InlMergeActualFormalPres(TUPLE* call);  // 0x10b6a5d0
int __fastcall InlBadCandidate(CGNODE* cg, TUPLE* call, int inLoop, FUNC* f);  // 0x10b6a690
int __fastcall InlBadSegmentCrossing(SSR_FUNC* e, FUNC* f);  // 0x10b6a6f0
int __fastcall InlInvariantArgs(TUPLE* call);  // 0x10b6a860
INLSAVINGS* __fastcall InlBenefit(CGNODE* cg, TUPLE* call, FUNC* f, int flag);  // 0x10b6ae90
void __fastcall InlBenefitForScope(PARAMCMP* tab, unsigned long n, TUPLE** args, INLSAVINGS* sav, unsigned long size);
    // 0x10b6b1d0
TUPLE* __fastcall GetCandidateInsertionPoint(TUPLE* call, FUNC* f, int* flag);  // 0x10b6b310
SYM* __fastcall EntryHasReturnUDT(TUPLE* entry);  // 0x10b6b380
int __fastcall PrepareInlinee(FUNC* inlinee, FUNC* f, CAND* cand, int* budget, int depth, int p8, int pflags, int placeFlag);
    // 0x10b6b3f0
int __fastcall InlSetParentFlags(int base, int a, int b, int c, int d, int e);  // 0x10b6b880
int __fastcall InlCheckInlineeAttribs(SSR_FUNC* e, int unused, int a3, int a4, int a5, int a6);  // 0x10b6b8c0
int __fastcall InlCheckInlineeAttribsPostCanon(FUNC* f, TUPLE* t, int a3, int udt);  // 0x10b6b910
FUNC* __fastcall GetInlinee(CAND* cand, FUNC* f, int* budget, int depth, int p8, int flags, int placeFlag);
    // 0x10b6b950
int __fastcall InlArgumentsTypeMatch(TUPLE* formal, TUPLE* actual);  // 0x10b6bc10
int __fastcall ShouldInlineInlinee(FUNC* inlinee, FUNC* f, TUPLE* entryTup, TUPLE* call, int* budget, int p6, int flags);
    // 0x10b6bca0
void __fastcall PropagateFlags(FUNC* from, FUNC* to);  // 0x10b6bfa0
void __fastcall InlFixLDOBJ(TUPLE* call);  // 0x10b6c140
TUPLE* __fastcall InlFixMBAllocs(TUPLE* call, ARGMAP* map, FUNC* f, TUPLE* ip);  // 0x10b6c250
int __fastcall InlineInlinee(FUNC* inl, FUNC* f, TUPLE* entryTup, TUPLE* ip, TUPLE* call, int placeFlag, int pflags);
    // 0x10b6c770
TUPLE* __fastcall CreateOpInlineArg(TUPLE* call);  // 0x10b6d040
int __fastcall InlIsNormalCall(TUPLE* call);  // 0x10b6d180
int __fastcall UsesMBArg(TUPLE* call);  // 0x10b6d240
CAND* __fastcall GetInlineCandidates(FUNC* f, int* count, int inlineFlag, int hasFg);  // 0x10b6d2f0
void __fastcall RemoveBESyms(FUNC* f, int minWeight);  // 0x10b6d830
void __fastcall MergeSymTab(SSR** from, SSR** to);  // 0x10b6d970
ARGMAP* __fastcall BuildArgMap(FUNC* inl, TUPLE* ent, TUPLE* call);  // 0x10b6da60
int __fastcall ExamineInlinee(TUPLE* body, ARGMAP* map, TUPLE** firstRet);  // 0x10b6de70
int __fastcall CanMoveReturnExpr(TUPLE* ret, TUPLE* call, TUPLE* anchor);  // 0x10b6e3e0
SYM* __fastcall UseCallDst(TUPLE* call, TUPLE** anchor, TUPLE* entry);  // 0x10b6e4d0
TUPLE* __fastcall ActualsToFormals(TUPLE* call, ARGMAP* map, TUPLE* anchor, TUPLE* end, SYM** out, int noReverse);
    // 0x10b6e670
void __fastcall RewriteFormal(TUPLE* instr, TUPLE* l, TUPLE* (__fastcall* repl)(TUPLE*, TUPLE*, TUPLE*));
    // 0x10b6f040
void __fastcall RewriteFormals(TUPLE* t);  // 0x10b6f320
PROBEINFO* __fastcall CleanupInlinee(FUNC* inl, FUNC* f, SYM* retSym, TUPLE* call, SYM* retSym2);  // 0x10b6f410
TUPLE* __fastcall MoveExpr(TUPLE* t, int delta);  // 0x10b6fa20
int __fastcall CanAvoidTempCopy(TUPLE* dst, TUPLE* v);  // 0x10b6faa0
TUPLE* __fastcall SubstituteReturnExpr(TUPLE* instr, TUPLE* v);  // 0x10b6fb60
int __fastcall MovingTreeKilledBetween(TUPLE* root, TUPLE* a, TUPLE* b);  // 0x10b6fdb0
int __fastcall TreeKilledBetween(TUPLE* root, TUPLE* a, TUPLE* b);  // 0x10b6fdb0
int __fastcall KilledBetween(TUPLE* leaf, TUPLE* a, TUPLE* b);  // 0x10b6fe30
int __fastcall InstrKills(TUPLE* leaf, TUPLE* ins);  // 0x10b6fe80
int __fastcall RecursiveInstrKills(TUPLE* ins, TUPLE* leaf);  // 0x10b6ff90
int __fastcall KilledOrRefdBetween(TUPLE* leaf, TUPLE* a, TUPLE* b);  // 0x10b70040
int __fastcall InstrKillsOrRefs(TUPLE* leaf, TUPLE* ins);  // 0x10b70080
int __fastcall CallKilledBetween(TUPLE* a, TUPLE* b);  // 0x10b701a0
void __fastcall MoveBlkends(TUPLE* t, TUPLE* to, FUNC* f);  // 0x10b70240
int __fastcall NumActualAddresses(FUNC* inl, TUPLE* call, SSR_FUNC* entry);  // 0x10b702b0
int __fastcall NumCanSubstituteActualAddresses(TUPLE* body, int n);  // 0x10b703d0
void __fastcall SubstituteActualAddresses(TUPLE* t, int weight);  // 0x10b70520
int __fastcall AsmReachesExit(TUPLE* t);  // 0x10b70780
void __fastcall FlagAsmAliasedVars(TUPLE* t);  // 0x10b707e0
int __fastcall InlineeIsTooBig(TUPLE* call, FUNC* inl, SSR_FUNC* entry);  // 0x10b70870
unsigned char __fastcall InlGetMaxLoopSize(FUNC* f);  // 0x10b70ad0
void __fastcall InlCollectInfo(FUNC* f);  // 0x10b70b50
unsigned __fastcall InlCollectBlockCmpInfo(FUNC* f, BLOCK* bb, TUPLE* ent, PARAMCMP** tab, unsigned short* cnt, unsigned short* subCnt, unsigned* sideEffect);
    // 0x10b70de0
PARAMCMP* __fastcall InlNewParamCmpTable(PARAMCMPLIST* l, unsigned short n);  // 0x10b71690
int __fastcall InlParamBasedLeafHelper(TUPLE* l, TUPLE* ins, SYM** param, int* single);  // 0x10b71730
int __fastcall InlParamBasedSrc(TUPLE* l, TUPLE* ins, SYM** param, int* single);  // 0x10b71890
int __fastcall InlGetSymParamNumber(TUPLE* ent, SYM* s);  // 0x10b718b0
int __fastcall InlGetParamNumber(TUPLE* leaf, TUPLE* ent);  // 0x10b718e0
int __fastcall InlCanInlineDllImport(SSR_FUNC* e, int deep);  // 0x10b71910
void __fastcall InlFixRelativeCmpSize(PARAMCMP* t, unsigned long n, unsigned long size);  // 0x10b71a20
void __fastcall InlXmmfyCollectInlineeInfo(TUPLE* t, SYM* chain);  // 0x10b71aa0
SYM* __fastcall InlXmmfyCollectInlinerInfo(TUPLE* t, SYM* chain);  // 0x10b71b00
void __fastcall InlCollectCallRegPres(BLOCK* b, TUPLE* t, unsigned char pres);  // 0x10b71bd0
unsigned char __fastcall InlGetCalleeRegPres(TUPLE* call);  // 0x10b71bf0
unsigned char __fastcall InlGetCalleeMaxLifeTimes(TUPLE* call);  // 0x10b71c40

// ---- ioin.obj
unsigned long __fastcall keyread(void);  // 0x10b03280
short __fastcall short_read(void);  // 0x10b032e0
short __fastcall shread(void);  // 0x10b03310
long __fastcall loread(void);  // 0x10b03350
void __fastcall int64read(long* lo, long* hi);  // 0x10b033a0
__int64 __fastcall int64read_return(void);  // 0x10b03430
long __fastcall long_read(void);  // 0x10b034c0
unsigned long __fastcall flread(void);  // 0x10b03500
__int64 __fastcall doread(void);  // 0x10b03540
REALT __fastcall rtread(void);  // 0x10b035b0
void __fastcall zswread(unsigned short* dst, int size);  // 0x10b03620
void __fastcall zsread(char* dst, int size);  // 0x10b036b0
void __fastcall nread(int n, char* dst);  // 0x10b03700
short __fastcall lsread(char* dst, int size);  // 0x10b03730
char* __fastcall FMapFile(unsigned short* name, unsigned* size, unsigned off, unsigned len);
    // 0x10b037c0
void __fastcall ilmap_error(unsigned short* name, unsigned err);  // 0x10b038c0
void __fastcall ilmap_open(unsigned short* a, unsigned short* b, ILMAP* map);  // 0x10b03950
struct _iobuf* __fastcall il_file(unsigned short* b, unsigned short* a, unsigned short* unused);  // 0x10b03a10
unsigned int __fastcall primtype_read(void);  // 0x10b03b00

// ---- lg.obj
void __fastcall LgBuildLoopGraphMinimal(FUNC* f, int landingPad);  // 0x10b85e10
int __fastcall LgFlowGraphMayHaveLoops(FUNC* f);  // 0x10b86130
int __fastcall LgB1ReachesB2Search(BLOCK* b1, BLOCK* b2, BLOCK* cur);  // 0x10b86180
int __fastcall LgFindLoops(FUNC* f, int x);  // 0x10b86210
void __fastcall LgMarkLoopBody(LOOP* l, BLOCK* b);  // 0x10b869d0
void __fastcall LgMarkNRFLoopBody(LOOP* l, BLOCK* head, BLOCK* tail, BLOCK* b);  // 0x10b86a10
void __fastcall LgFindReachableGraph(FGRAPH* fg);  // 0x10b86a70
void __fastcall LgFreeReachInfoGraph(FGRAPH* fg);  // 0x10b86cc0
int __fastcall LgRemoveBreakBlocks(LOOP* l, FUNC* f);  // 0x10b86d20
int __fastcall LgRemoveBreakBlocks1(LOOP* l, FUNC* f);  // 0x10b86d60
void __fastcall LgInvertBreak(BLOCK* b, LOOP* l, FUNC* f);  // 0x10b86f20
BLOCK* __fastcall LgFixupTails(LOOP* l, FUNC* f);  // 0x10b86f50
int __fastcall LgZtripTest(LOOP* l, FUNC* f);  // 0x10b87160
int __fastcall LgZtripTest1(LOOP* l, FUNC* f);  // 0x10b871a0
int __fastcall LgHasZtripTest(LOOP* l, BLOCK* head);  // 0x10b878a0
int __fastcall LgUsefulZtripTest(FUNC* f, LOOP* l, BLOCK* head, BLOCK* tail);  // 0x10b879b0
void __fastcall LgFindExitBlocks(LOOP* l, FUNC* f, int depth);  // 0x10b87ae0
void __fastcall LgFindExitBlocks1(LOOP* l, FUNC* f, int depth);  // 0x10b87b10
int __fastcall LgMakeLandingPad(LOOP* l, FUNC* f);  // 0x10b87b90
int __fastcall LgMakeLandingPad1(LOOP* l, FUNC* f);  // 0x10b87bd0
int __fastcall LgCanMakeLandingPad(LOOP* l, FUNC* f);  // 0x10b87d30
int __fastcall LgMakeSinkPad(LOOP* l, FUNC* f);  // 0x10b87db0
int __fastcall LgMakeSinkPad1(LOOP* l, FUNC* f);  // 0x10b87df0
int __fastcall LgDontDupLoopTest(BLOCK* b);  // 0x10b87f10

// ---- lglobmd.obj
void __fastcall LmdEnd(FUNC* f, int a);  // 0x10ccac90
void __fastcall LmdBegin(FUNC* f, int a);  // 0x10ccade0
void __fastcall LmdInsertEntryDefaultPseudoDefinitions(FUNC* f, TUPLE* entry);  // 0x10ccb060
void __fastcall LmdInsertLiveOutPseudoUses(FUNC* f, TUPLE* ret);  // 0x10ccb3f0
int __fastcall LmdIsSpecialInstr(TUPLE* t);  // 0x10ccb4f0
void __fastcall LmdEvaluateHiZero(BLOCK* b, BLKINFO* bi, unsigned* bits);  // 0x10ccb7a0

// ---- lglobopt.obj
void __fastcall LateGlobalOptimize(FUNC* f, int a, int b, int c);  // 0x10cc9e20
void __fastcall LgoInitValueTable(FUNC* f);  // 0x10cc9f70
void __fastcall LgoCreateSideEffect(TUPLE* leaf, TUPLE* where);  // 0x10cca1c0
void __fastcall LgoDeadCode(FUNC* f);  // 0x10cca260
int __fastcall LgoCanDeleteTup(TUPLE* t);  // 0x10cca630
void __fastcall LgoInitFgDead(FUNC* f);  // 0x10cca740
int __fastcall LgoIsSpecialInstr(TUPLE* t);  // 0x10cca770
void __fastcall LgoMarkTreeVisited(TUPLE* t, LGOLIST** work);  // 0x10cca7b0
void __fastcall LgoMarkTreeRecurseSrc(TUPLE* t, TUPLE* leaf, LGOLIST** work);  // 0x10cca8a0
void __fastcall LgoDelete(FUNC* f);  // 0x10cca960
void __fastcall LgoAddCvts(BLKINFO* bi, TUPLE* t);  // 0x10ccaa40
void __fastcall LgoTrackHiZero(FUNC* f);  // 0x10ccaa90

// ---- list.obj
void __fastcall LiSetFile(void);  // 0x10b885d0
int __cdecl LiPrintW(unsigned short const* fmt, ...);  // 0x10b88680
int __cdecl LiPrint(char const* fmt, ...);  // 0x10b88780
void __fastcall LiInit(void);  // 0x10b887b0
void __fastcall LiModuleBegin(unsigned short* name);  // 0x10b88840
void __fastcall LiModuleEnd(void);  // 0x10b88910
void __fastcall LiListFunction(FUNC* f);  // 0x10b889e0
long __fastcall LiPrintLabel(FUNC* f, TUPLE* label, int* segFlag, unsigned long* lastLine);  // 0x10b89080
void __fastcall LiDumpFuncOpts(void);  // 0x10b89220
int __fastcall LiGetSrcLine(char* buf, unsigned long line);  // 0x10b893d0
unsigned long __fastcall LiGetPrevLine(unsigned long line);  // 0x10b89510
void __fastcall LiPrintBlock(BLOCK* b, long unused);  // 0x10b89560
void __fastcall LiPrintRangeSrcLines(unsigned long from, unsigned long to);  // 0x10b89750
void __fastcall LiSetCurSource(unsigned short* name);  // 0x10b89850
void __fastcall LiAddLineNum(unsigned long line);  // 0x10b89ad0
void __fastcall LiInitLineNumberList(FUNC* f);  // 0x10b89b60
void __fastcall LiPrintFeSym(SSR* s);  // 0x10b89c20
void __fastcall LiPrintBeSym(SYM* s);  // 0x10b89c50
void __fastcall LiSetColumn(int col);  // 0x10b89ca0
void __fastcall LiIndent(int n);  // 0x10b89d50
void __fastcall LiStartComment(void);  // 0x10b89de0
int __fastcall LiNextComment(int col);  // 0x10b89e00
int __fastcall LiUndnameComment(int first, SSR* s);  // 0x10b89e40
TUPLE* __fastcall LiPrintInstr(TUPLE* t, long* pos);  // 0x10b89f70
void __fastcall LiPrintPublic(SSR* s);  // 0x10b8a220
void __fastcall LiPrintExtern(SSR* s);  // 0x10b8a2f0
void __fastcall LiPrintUninit(SSR* s);  // 0x10b8a3f0
void __fastcall LiPrintInitSymName(SSR* s, long size, SSR* seg);  // 0x10b8a690
void __fastcall LiPrintInitData(char* data, int count);  // 0x10b8a760
void __fastcall LiPrintFloatObject(int ty, char* data, long count);  // 0x10b8a940
void __fastcall LiPrintInitObject(INITITEM* it);  // 0x10b8ab40
long __fastcall LiPrintInit(INITITEM* it);  // 0x10b8acd0
void __fastcall LiPrintInitSym(initil* il);  // 0x10b8af00
void __fastcall LiMdMasmListSymbols(void);  // 0x10b8b010
SSR* __fastcall LiMdMasmPrintSegDef(SSR* seg, int flag);  // 0x10b8b0b0
void __fastcall LiPrintInitSyms(SYMLIST* l);  // 0x10b8b230
SSR* __fastcall LiPrintSegDef(SSR* seg, int flag);  // 0x10b8b2a0
SSR* __fastcall LiPrintSegEnd(SSR* seg);  // 0x10b8b2d0
char* __fastcall LiSizeToMasmSz(unsigned int ty, int sizeMinus1);  // 0x10b8b300
char* __fastcall LiAlignToSz(int a);  // 0x10b8b390
unsigned char __fastcall LiFSetNewFile(void);  // 0x10b8b3c0

// ---- loadui.obj
#ifdef _WINDOWS_
long __fastcall LoadUILibrary(const wchar_t* dir, HINSTANCE* phInst, wchar_t* outPath);  // 0x10b01000
#endif
void* __fastcall LoadSearchPath(int unused1, int unused2, wchar_t* outPath);  // 0x10b01530
void* __fastcall LoadCLUI(int unused1, int unused2);  // 0x10b01610

// ---- loop.obj
void __fastcall LpBuildLoopGraph(FUNC* f);  // 0x10b87f90
int __fastcall LpCanonicalizeLoops(FUNC* f);  // 0x10b88040
LPLOOP* __fastcall LpFindNaturalLoop(BLOCK* header, FUNC* f, BLOCK* latch);  // 0x10b88370
void __fastcall LpPushOntoBlockStack(BLOCKSTACK** top, BLOCK* b);  // 0x10b884e0
void __fastcall LpAddBlockToBlockListInDFO(LPLOOP* lp, BLOCK* b);  // 0x10b88530

// ---- lower.obj
void __fastcall Lower(FUNC* f);  // 0x10c3e5e0
TUPLE* __fastcall LoLowerTuple(TUPLE* t);  // 0x10c3ebb0
unsigned long __fastcall LoOpLook(const OPVECT* v, unsigned long op);  // 0x10c3ed10
unsigned long __fastcall LoMOVorLEAHelper(TUPLE* leaf, unsigned char unaligned);  // 0x10c3ed50
TUPLE* __fastcall LoLdsrcTmpreg(unsigned long opcode, TUPLE* t, TUPLE* src, SYM* sym);  // 0x10c3ef90
TUPLE* __fastcall LoMakeTmp(unsigned long opcode, unsigned short ty, TUPLE* src1, TUPLE* src2, TUPLE* where);
    // 0x10c3f100
TUPLE* __fastcall LoFindLinkedAddrReg1(TUPLE* leaf, TUPLE* instr, SYM** out);  // 0x10c3f240
void __fastcall LoAddMMXSideEffects(TUPLE* t);  // 0x10c3f2a0
void __fastcall LoAddCallScratchRegs(TUPLE* call);  // 0x10c3f5f0
void __fastcall LoInsertIntermediateDstTmp(TUPLE* call);  // 0x10c3fc10
void __fastcall LoAddCallSrcDst(TUPLE* call);  // 0x10c3fcf0
void __fastcall LoDivRem(TUPLE* t, SYM* sym, int isConst);  // 0x10c3fd20
int __fastcall LoDivMulAlreadyLowered(TUPLE* t);  // 0x10c3fed0
TUPLE* __fastcall LoMakeCDQ(unsigned short ty, TUPLE* where, TUPLE* dst, TUPLE** src);  // 0x10c3fef0
void __fastcall LoMovSrc1ToEnd(TUPLE* t);  // 0x10c3ffe0
void __fastcall LoLowerArgs(TUPLE* t);  // 0x10c40010
void __fastcall LoParameters(FUNC* f, TUPLE* entry, int conv);  // 0x10c40130
int __fastcall LoProcessArgs(TUPLE* call, int* outBytes);  // 0x10c40630
TUPLE* __fastcall LoProcessI64Arg(TUPLE* arg, TUPLE* unused);  // 0x10c40be0
void __fastcall LoLowerCall(TUPLE* call);  // 0x10c40cc0
void __fastcall LoUseSdsuCC(TUPLE* t, TUPLE* call);  // 0x10c41080
TUPLE* __fastcall LoSpecialOpcodes(TUPLE* t);  // 0x10c41170
TUPLE* __fastcall LoForceSrcAtDef(TUPLE* t, TUPLE* leaf);  // 0x10c41520
TUPLE* __fastcall LoLoadRegArg(TUPLE* call, TUPLE* arg);  // 0x10c41740
TUPLE* __fastcall LoFindTmpRegUse(TUPLE* t, TUPLE* r, TUPLE** use);  // 0x10c41a90
void __fastcall LoForceDst(TUPLE* t, SYM* reg);  // 0x10c41ac0
TUPLE* __fastcall LoForceSrc(TUPLE* t, TUPLE* leaf, SYM* reg);  // 0x10c41e10
int __fastcall LoSrcSubsIsLegal(TUPLE* leaf, int which, TUPLE* t);  // 0x10c42040
void __fastcall LoLegalTuple(TUPLE* t, force_action* fa);  // 0x10c42300
void __fastcall LoLegalTupleDstSrcs(TUPLE* t, TUPLE* dst, TUPLE* s0, TUPLE* s1, force_action* fa);  // 0x10c423a0
void __fastcall LoLinkRegs(TUPLE* t);  // 0x10c43840
void __fastcall LoLinkTmpregs(TUPLE* t, int srcIsFirst);  // 0x10c43900
TUPLE* __fastcall LoSrcToLink(TUPLE* t);  // 0x10c43a70
void __fastcall LoOkInstr(TUPLE* t, TUPLE* dst, TUPLE* src0, TUPLE* src1, force_action* fa);  // 0x10c43b20
TUPLE* __fastcall LoMapToMachine(TUPLE* t);  // 0x10c43dc0
TUPLE* __fastcall LoMapI64(TUPLE* t);  // 0x10c43ea0
TUPLE* __fastcall LoMapI64Early(TUPLE* t, unsigned char flag);  // 0x10c43ec0
void __fastcall LoIndirRedef(TUPLE* t, TUPLE* leaf);  // 0x10c45020
void __fastcall LoI64HoistInstr(TUPLE* t);  // 0x10c450b0
TUPLE* __fastcall LoAndOrOpt64(TUPLE* t, unsigned long op);  // 0x10c45260
TUPLE* __fastcall LoShiftOpt64(TUPLE* t, unsigned long op);  // 0x10c45400
int __fastcall LoI64HiWordZero(TUPLE* leaf);  // 0x10c457d0
void __fastcall LoI64RemoveHiWordZero(TUPLE* leaf);  // 0x10c45840
TUPLE* __fastcall LoI64InlineHelper(TUPLE* t);  // 0x10c458d0
TUPLE* __fastcall LoI64BinaryHelper(TUPLE* t);  // 0x10c45bd0
TUPLE* __fastcall LoChangeToCall(TUPLE* old, unsigned long opcode, TUPLE* target, unsigned char flags);
    // 0x10c45d50
void __fastcall LoShortenInt64(TUPLE* t);  // 0x10c45d70
TUPLE* __fastcall LoInsArgs(TUPLE* t, int n);  // 0x10c45e50
TUPLE* __fastcall LoSetFCVTOpcode(TUPLE* t);  // 0x10c45f70
TUPLE* __fastcall LoSetOpcode(TUPLE* t);  // 0x10c46c70
void __fastcall LoXmmCmp(TUPLE* t);  // 0x10c48160
TUPLE* __fastcall LoXmmdConvert(TUPLE* t);  // 0x10c48340
void __fastcall LoXmmxConvert(TUPLE* t);  // 0x10c48770
void __fastcall LoRetypeShiftCount(TUPLE* t);  // 0x10c487f0
TUPLE* __fastcall LoI64HiWord(TUPLE* t, TUPLE* leaf, TUPLE** pOut, int flag);  // 0x10c48870
TUPLE* __fastcall LoGenSh32(unsigned long op, TUPLE* t);  // 0x10c48c10
TUPLE* __fastcall LoLoadToTmpVar(TUPLE* t, TUPLE* leaf);  // 0x10c48ed0
int __fastcall LoSDSUPeepLegal(TUPLE* t);  // 0x10c48f50
void __fastcall LoSDSUPeep(TUPLE* t);  // 0x10c48fa0
TUPLE* __fastcall LoLoadConst(TUPLE* dst, TUPLE* where, long v, int isSym);  // 0x10c49620
int __fastcall LoFindRealSrcSym(TUPLE* t, SYM* s);  // 0x10c496e0
TUPLE* __fastcall LoMakePopReg(int reg, TUPLE* where);  // 0x10c49740
TUPLE* __fastcall LoMakePushReg(int reg, TUPLE* where);  // 0x10c497d0
void __fastcall LoHandleAsm(TUPLE* t);  // 0x10c49860
void __fastcall LoDivide(TUPLE* t);  // 0x10c49d50
void __fastcall LoRemainder(TUPLE* t);  // 0x10c4a000
void __fastcall LoCorrectCBranch(TUPLE* t, unsigned char cc);  // 0x10c4a390
TUPLE* __fastcall LoCheckStack(TUPLE* where, void (__fastcall* fn)(TUPLE*, TUPLE*), TUPLE* size);  // 0x10c4a3d0
TUPLE* __fastcall LoMbArg(TUPLE* t, TUPLE* sp);  // 0x10c4a520
void __fastcall LoLowerArgplace(FUNC* f);  // 0x10c4a700
void __fastcall LoAddXmmChainStack(TUPLE* a, TUPLE* b, TUPLE* c);  // 0x10c4a890
int __fastcall LoXmmChainLegalSrc(TUPLE* t, TUPLE* l, TUPLE** tail, int second);  // 0x10c4a8d0
void __fastcall LoWalkXmmChain(TUPLE* t);  // 0x10c4aa50
int __fastcall LoOpcodeSatisfyXmmChainSeed(int op);  // 0x10c4ab30
int __fastcall LoOpcodeSatisfyXmmChainEle(int op);  // 0x10c4ab50
void __fastcall LoIdentifyXmmChain(FUNC* f);  // 0x10c4ab90
void __fastcall LoChangeDstToXmmType(TUPLE* l, TY ty, TUPLE* t);  // 0x10c4af20
void __fastcall LoChangeSrcToXmmType(TUPLE* l, TY ty, TUPLE* t);  // 0x10c4af50
void __fastcall LoTupXmmMakeSrc(TY ty, TUPLE* unused, TUPLE* t, int first);  // 0x10c4afb0
void __fastcall LoTupleChangeConvertToXmmType(TUPLE* t);  // 0x10c4b0b0
void __fastcall LoTupleChangeToXmmType(TUPLE* t, TY ty, int srcA, int srcB);  // 0x10c4b140
void __fastcall LoChangeXmmChainToXmmType(TUPLE* unused);  // 0x10c4b200
void __fastcall LoFindXmmChainTail(TUPLE* t, TUPLE** pTail, TUPLE** pUse);  // 0x10c4b420
void __fastcall LoXmmRemoveDeadConvert(TUPLE* t);  // 0x10c4b500
void __fastcall LoAvoidExtraSdsuOp(TUPLE* l, TUPLE* t);  // 0x10c4b670

// ---- lowerflt.obj
unsigned long __fastcall LfInumToOp(int inum);  // 0x10c4b7b0
void __fastcall force_src1_to_st0(TUPLE* t);  // 0x10c4b7d0
void __fastcall spill_fp_stack(TUPLE* t, int n, int skip);  // 0x10c4b8e0
void __fastcall spill_fp_stackreg(TUPLE* t, int pos);  // 0x10c4b940
void __fastcall handle_binary_fp(TUPLE* t);  // 0x10c4bb50
TUPLE* __fastcall LowerFloat(TUPLE* t);  // 0x10c4bda0
TUPLE* __fastcall float_intrin(TUPLE* t);  // 0x10c4d8b0
int __fastcall FindFltMov(TUPLE* t);  // 0x10c4e3f0
TUPLE* __fastcall LoInlineFtol(TUPLE* t);  // 0x10c4e6d0
SSR* __fastcall IsFloatConstant(TUPLE* l);  // 0x10c4ede0
void __fastcall ConvertFltMovToIntMov(TUPLE* t);  // 0x10c4ee20
TUPLE* __fastcall float_const_to_int_const(struct s_realt* v, unsigned short ty);  // 0x10c4efd0
void __fastcall LfMakeFxch(TUPLE* t, unsigned short ty);  // 0x10c4f040
TUPLE* __fastcall intrin_opcode(TUPLE* t, unsigned long op);  // 0x10c4f0c0
void __fastcall LfAllocAndDefST0(TUPLE* t, TUPLE* leaf);  // 0x10c4f140
TUPLE* __fastcall pop_st0(TUPLE* t);  // 0x10c4f1b0
TUPLE* __fastcall LfFindPrevFPOpInBlock(TUPLE* t);  // 0x10c4f270
void __fastcall LfFPCanonicalFormSrc(TUPLE* t);  // 0x10c4f2d0
void __fastcall LfFPCanonicalFormDst(TUPLE* t);  // 0x10c4f4b0
int __fastcall LfFPNeedSrc1AtST1(TUPLE* t);  // 0x10c4f5e0
int __fastcall LfFPRegsPressure(TUPLE* t);  // 0x10c4f690
void __fastcall EmitFcomiCompare(TUPLE* t);  // 0x10c4f830
void __fastcall LoFltUseSdsuCC(FUNC* f);  // 0x10c4fb40

// ---- lowerw.obj
void WvmInit(void);  // 0x10c74f10
void WvmCreateIndirCallSymbol(void);  // 0x10c74fb0
void __fastcall WvmFuncInit(FUNC* f);  // 0x10c75070
void WvmSetReferenceOpcodes(void);  // 0x10c75150
void __fastcall WvmLowerSwitches(FUNC* f);  // 0x10c75330
void __fastcall WvmCodegen(FUNC* f);  // 0x10c753b0
int __fastcall WvmFuncReturnsByRef(SSR* s);  // 0x10c75600
void __fastcall WvmCanon(FUNC* f);  // 0x10c75650
int __fastcall WvmTryMBCopyProp(TUPLE* t, SBV* bv, int mode);  // 0x10c76290
void __fastcall WvmCanonLiveness(FUNC* f, SBV* bv);  // 0x10c76410
void __fastcall WvmPromoteStructTemp(TUPLE* leaf, CORSIG* sig);  // 0x10c76e20
void __fastcall WvmLoRemoveSymSets(TUPLE* t);  // 0x10c76ea0
void __fastcall WvmLowerSrcsToTmps(TUPLE* t);  // 0x10c76f10
void __fastcall WvmLowerSrcToTmp(TUPLE* t, TUPLE* src);  // 0x10c76fe0
void __fastcall WvmLowerSymToTmp(TUPLE* t, SYM* s);  // 0x10c77020
void __fastcall WvmLowerSrcIndir(TUPLE* t, TUPLE* leaf, int toTmp);  // 0x10c770f0
TUPLE* __fastcall WvmChangeIntrinToCall(TUPLE* t, unsigned char x);  // 0x10c771e0
TUPLE* __fastcall WvmGenerateRotate(TUPLE* value, TUPLE* count, TUPLE* where, int isRight);  // 0x10c772b0
void __fastcall WvmReplaceIntrinsic(TUPLE* old, TUPLE* n);  // 0x10c77590
TUPLE* __fastcall WvmExpandIntrin(FUNC* f, TUPLE* t);  // 0x10c77650
TUPLE* __fastcall WvmExpandIntrinAsCall(FUNC* f, TUPLE* t);  // 0x10c78200
TUPLE* __fastcall WvmChangeToInterlocked(TUPLE* t, const u16* name, int nargs, int elemType);  // 0x10c782a0
TUPLE* __fastcall WvmChangeToSystemMath(TUPLE* t, const u16* name, int nargs, int isFloat, int size, char* unused);
    // 0x10c78440
void __fastcall WvmLower(FUNC* f);  // 0x10c785b0
void __fastcall WvmLoPreprocess(FUNC* f);  // 0x10c786e0
void __fastcall WvmLoTerm(FUNC* f);  // 0x10c78770
void __fastcall WvmDeleteExpression(TUPLE* t, unsigned long opcode);  // 0x10c787e0
void __fastcall WvmLoStatement(FUNC* f, TUPLE* t);  // 0x10c78930
unsigned char __fastcall WvmTypeIsSmallMbEquivBase(unsigned short ty, SYM* s);  // 0x10c78be0
int __fastcall WvmLoIsIndirectStore(TUPLE* t);  // 0x10c78d50
void __fastcall WvmLoLabel(TUPLE* t);  // 0x10c78da0
void __fastcall WvmLoEntry(FUNC* f, TUPLE* t);  // 0x10c78df0
void __fastcall WvmLoExit(FUNC* f, TUPLE* t);  // 0x10c78e60
void __fastcall WvmLoMoveOpcode(FUNC* f, TUPLE* t);  // 0x10c79080
void __fastcall WvmMoveTuple(TUPLE* t);  // 0x10c79080
void __fastcall WvmLoOperand(FUNC* f, TUPLE* t);  // 0x10c790c0
void __fastcall WvmLoDst(FUNC* f, TUPLE* t);  // 0x10c79370
void __fastcall WvmLoLoadSym(TUPLE* t);  // 0x10c793b0
void __fastcall WvmLoStoreSym(TUPLE* t);  // 0x10c79580
void __fastcall WvmLoAddr(FUNC* f, TUPLE* t);  // 0x10c79600
void __fastcall WvmLoSymbolAddr(TUPLE* t);  // 0x10c79670
unsigned char __fastcall WvmLoIndirAddr(FUNC* f, TUPLE* ind, int noFold);  // 0x10c797c0
void __fastcall WvmMakeUnaligned(unsigned short bits, int align);  // 0x10c79a50
TUPLE* __fastcall WvmMakeIndirLoadStore(unsigned short ty, unsigned char align, int isVolatile, int isLoad);
    // 0x10c79aa0
void __fastcall WvmLoExpr(FUNC* f, TUPLE* t);  // 0x10c79b40
void __fastcall WvmLoIntConst(TUPLE* t);  // 0x10c79cf0
void __fastcall WvmLoUnary(FUNC* f, TUPLE* t);  // 0x10c79da0
void __fastcall WvmLoConvert(TUPLE* t, unsigned char flag);  // 0x10c79e70
void __fastcall WvmLoOvConvert(TUPLE* t);  // 0x10c7a340
void __fastcall WvmLoMBUnary(FUNC* f, TUPLE* t);  // 0x10c7a390
void __fastcall WvmLoBinary(FUNC* f, TUPLE* t, int ovf);  // 0x10c7a710
void __fastcall WvmLoOvCheck(FUNC* f, TUPLE* t);  // 0x10c7a900
void __fastcall WvmLoPopState(FUNC* f, TUPLE* t);  // 0x10c7aa00
void __fastcall WvmLoCall(FUNC* f, TUPLE* t);  // 0x10c7abd0
SSR* __fastcall WvmLoGetFuncDescrSym(SSR* s, unsigned char make);  // 0x10c7af30
void __fastcall WvmLoBranch(FUNC* f, TUPLE* t);  // 0x10c7b010
unsigned long __fastcall WvmMapCondcodeToOpcode(TUPLE* t, unsigned short ty);  // 0x10c7b250
void __fastcall WvmLoSwitch(FUNC* f, TUPLE* sw, unsigned char expand);  // 0x10c7b340
void __fastcall WvmLoQuestion(FUNC* f, TUPLE* q);  // 0x10c7b800
SSR* __fastcall WvmLoVaIntrinConvertName(SSR* orig);  // 0x10c7bc30
TUPLE* __fastcall WvmGetIntrinArg(TUPLE* t);  // 0x10c7bd30
int __fastcall WvmMatchFieldType(SSR* a, SSR* b);  // 0x10c7bd50
void __fastcall WvmLoIntrin(FUNC* f, TUPLE* t);  // 0x10c7be80
void __fastcall WvmLoExcept(FUNC* f, TUPLE* t);  // 0x10c7d4e0
void __fastcall WvmFinLowerExcept(FUNC* f);  // 0x10c7d8d0
void __fastcall WvmFinLoEhBranches(TUPLE* br);  // 0x10c7e830
TUPLE* __fastcall WvmMakeInstr(unsigned long opcode, unsigned short ty);  // 0x10c7eb80
TUPLE* __fastcall WvmMakeUnary(unsigned long opcode, unsigned short ty, TUPLE* src);  // 0x10c7eba0
TUPLE* __fastcall WvmMakeBranch(unsigned long opcode, unsigned short ty, unsigned char cc, TUPLE* target);
    // 0x10c7ebc0
TUPLE* __fastcall WvmMakeCall(unsigned long opcode, unsigned short ty, TUPLE* target, unsigned char flags, CALLDESCR* d);
    // 0x10c7ebf0
void __fastcall WvmMakeReturn(unsigned long opcode, unsigned short ty);  // 0x10c7ec30
void __fastcall WvmMakeStackAdjust(int unused);  // 0x10c7eca0
CORSIG* __fastcall WvmGetAddrOfSig(CORSIG* sig, int pinned);  // 0x10c7ed60
CORSIG* __fastcall WvmGetNontrivialRetTypeFromSig(SSR* s);  // 0x10c7edd0
CORSIG* __fastcall WvmGetRetTypeFromFnptrSig(CORSIG* sig);  // 0x10c7ee40
CORSIG* __fastcall WvmGetTypeSigCallSrc(TUPLE* call);  // 0x10c7ef50
CORSIG* __fastcall WvmGetTypeSigSymSrc(TUPLE* leaf);  // 0x10c7f000
CORSIG* __fastcall WvmGetTypeSigIntrinsic(TUPLE* t, int viaPtr);  // 0x10c7f020
CORSIG* __fastcall WvmGetCorsigFromSymbol(SYM* s, unsigned char addr);  // 0x10c7f230
CORSIG* __fastcall WvmGetCorsigFromLeafTuple(TUPLE* leaf);  // 0x10c7f2c0
CORSIG* __fastcall WvmGetTypeSigOperand(TUPLE* t);  // 0x10c7f350
CORSIG* __fastcall WvmGetTypeSigSrc(TUPLE* t);  // 0x10c7f590
void __fastcall WvmEmitVerifiableByrefError(const u16* msg, int emit);  // 0x10c7f620
int __fastcall WvmCheckGeneratingInstruction(TUPLE* t, int warn);  // 0x10c7f640
int __fastcall WvmProcessFindDef(TUPLE* ld, int warn);  // 0x10c7f940
void __fastcall WvmStackAllocByRefReturnValues(FUNC* f);  // 0x10c7fb70
void __fastcall WvmClearVisitedSym(FUNC* f);  // 0x10c7ff80
void __fastcall WvmTypeTmps(FUNC* f);  // 0x10c7ffc0
unsigned char* __fastcall WvmCorsigSkipCMod(CORSIG* sig);  // 0x10c80100
int __fastcall WvmCorsigCompressedDataSize(unsigned char* p);  // 0x10c80150
unsigned char* __fastcall WvmCorsigGetNextElement(unsigned char* p);  // 0x10c80170

// ---- ltcg.obj
void __fastcall LtcgCilToObj(int argc, unsigned short** argv);  // 0x10b8b4d0
void __fastcall LtcgWriteCilObjHeader(FILE* f, unsigned a, unsigned b);  // 0x10b8b9d0
void* __fastcall CilToObj(FILE* f, char* name, unsigned long size);  // 0x10b8ba30
void __fastcall CilWriteFlags(unsigned int argc, char** argv);  // 0x10b8bb80
void* __fastcall LtcgProcessIlObj(unsigned short* name, unsigned long a, unsigned long b, unsigned __int64 id);
    // 0x10b8be20
void* __fastcall LtcgProcessMSIlExe(unsigned short* name, unsigned long a, unsigned long b, unsigned __int64 id, unsigned short flag);
    // 0x10b8bf70
tagOBJMAPLIST* __fastcall LtcgNewObj(MODULE* m);  // 0x10b8c0c0
void __fastcall LtcgProcessSection(char* name, unsigned char* data, unsigned int size);  // 0x10b8c180
unsigned __int64 __fastcall LtcgInlClassify(void);  // 0x10b8c400
void __fastcall LtcgReportMessage(int code, unsigned short* msg);  // 0x10b8c450
void __fastcall LtcgMarkExtRef_OneSym(SSR* s);  // 0x10b8c4c0
void __fastcall LtcgMarkExtRefSyms(unsigned __int64* list, int n);  // 0x10b8c510
SSR* __fastcall LtcgGetNextSym(MODULE* first);  // 0x10b8c560
void __fastcall LtcgGetSymDefaultName(SSR* s, void* out);  // 0x10b8c740
void __fastcall LtcgGetSymType(SSR* s, int* kind, int* storage);  // 0x10b8c7a0
void __fastcall LtcgCleanupPreviousModule(void);  // 0x10b8c810
void __fastcall LtcgReadGlobals(MODULE* m);  // 0x10b8c870
void __fastcall LtcgGetDirectives(void* a, void* out);  // 0x10b8c8c0
void __fastcall LtcgDirective(const char* prefix, char* name, const char* extra, int quote);  // 0x10b8ca20
void __fastcall LtcgWriteMbyte(const char* p, int n);  // 0x10b8cbf0
void __fastcall LtcgGetExternalFilenames(void* out);  // 0x10b8cc40
void __fastcall LtcgGetOrderList(void* out);  // 0x10b8cc90
void* __fastcall LtcgGetNextCOFFSym(unsigned long* isym, unsigned int after);  // 0x10b8cd30
void __fastcall LtcgGetCOFFSymName(void* name, void* out);  // 0x10b8cd70
void* __fastcall LtcgGetNextCOFFAuxSym(unsigned long idx);  // 0x10b8cdb0
int __fastcall LtcgGetCOFFFileName(void* sym, void* out);  // 0x10b8ce00
void __fastcall LtcgGetContribContentsRW(void* contrib, void* out);  // 0x10b8ce50
void* __fastcall LtcgMapFile(unsigned short* name, unsigned int* sizeOut, int pch);  // 0x10b8ce90
void __fastcall LtcgPromoteObj(tagOBJMAPLIST* o);  // 0x10b8d150
void __fastcall LtcgPromoteFile(tagFILEMAPLIST* f);  // 0x10b8d190
char* __fastcall LtcgMapILSection(unsigned short* name, tagOBJMAPLIST* o, int idx, int* unused);  // 0x10b8d1e0
void __fastcall LtcgCachePolicy(unsigned size, int keep);  // 0x10b8d2d0
void __fastcall LtcgUnmapAnObj(tagOBJMAPLIST* o);  // 0x10b8d430
void __fastcall LtcgUnmapAllFiles(void);  // 0x10b8d4a0
void __fastcall LtcgRemoveFromDifferentSizeSymbolList(SSR* s);  // 0x10b8d580
void __fastcall LtcgWarnAboutDifferentSizeSymbols(void);  // 0x10b8d5c0

// ---- lur.obj
void __fastcall LurEndUnroll(FUNC* f, int changed);  // 0x10b8d750
void __fastcall LurClearVisited(FUNC* f);  // 0x10b8db80
void __fastcall LurIntermediateInterfInfo(LOOP* loop);  // 0x10b8dbc0
void __fastcall LurBlockMoveInit(LOOP* loop);  // 0x10b8dc20
void __fastcall LurNullOutIvInformation(LOOP* loop);  // 0x10b8dc50
int __fastcall LurLoopTailIsTrivial(LOOP* loop);  // 0x10b8dca0
int __fastcall LurLoopIsOneIfIteration(LOOP* loop);  // 0x10b8dd90
int __fastcall LurIsInstrInLoop(LOOP* loop, TUPLE* t);  // 0x10b8df50
int __fastcall LurIsDoubleIndirLoad(LOOP* loop, TUPLE* leaf);  // 0x10b8df80
int __fastcall LurCountTuples(LOOP* loop, int* nTuples, int* nBlocks, int* nLoads, int* nStores, int* nSrcRegs, int* nDstRegs, int* nBranches, int* nMuls, int* nDivs, int* nCmps, int* nDouble, int* nCmpBr);
    // 0x10b8e090
int __fastcall LurDetermineReductionUnrollAmount(LOOP* loop, i64 a, i64 c, int* outBlocks, int* outTuples, int* outBranches, int* outFull);
    // 0x10b8e2c0
void __fastcall LurPullInvariantInstr(LOOP* loop, TUPLE* t);  // 0x10b8e420
int __fastcall LurContainedInNests(LOOP* a, LOOP* b);  // 0x10b8e510
int __fastcall LurContainedInLoop(LOOP* loop, TUPLE* t);  // 0x10b8e550
int __fastcall LurInvariantDef(LOOP* loop, TUPLE* t);  // 0x10b8e5a0
int __fastcall LurInvariantLeaf(LOOP* loop, TUPLE* unused, TUPLE* leaf, int skip);  // 0x10b8e600
int __fastcall LurDefPulled(TUPLE* t);  // 0x10b8e680
int __fastcall LurIndirBasePulled(TUPLE* t);  // 0x10b8e6d0
int __fastcall LurSsaInvariantSrc(LOOP* loop, TUPLE* leaf, TUPLE* instr, BLOCK* blk);  // 0x10b8e7a0
int __fastcall LurSearchUse(TUPLE* leaf, BLOCK* b, SBV* visited);  // 0x10b8e8d0
int __fastcall LurDominatingCycle(LOOP* loop, TUPLE* dst, TUPLE* instr);  // 0x10b8ea00
int __fastcall SsaInvariantDst(LOOP* loop, TUPLE* dst, TUPLE* instr);  // 0x10b8ec30
TUPLE* __fastcall LurFindSdsuUseInstr(BLOCK* b, TUPLE* leaf, TUPLE** pinstr);  // 0x10b8ed00
int __fastcall LurWorthMoving(TUPLE* t);  // 0x10b8ed80
void __fastcall LurOptimizeBlock(LOOP* loop, BLOCK* b);  // 0x10b8ee10
int __fastcall LurInvariantTree(LOOP* loop, TUPLE* leaf, int noIndir);  // 0x10b8f010
TUPLE* __fastcall LurChangeToTempVar(TUPLE* leaf, TUPLE* instr);  // 0x10b8f0b0
void __fastcall LurPreprocessFor(LOOP* loop, BLOCK* b, TUPLE* br);  // 0x10b8f150
void __fastcall LurPreProcessDoWhile(LOOP* loop, BLOCK* b);  // 0x10b8f290
TUPLE* __fastcall LurFindInsertionPoint(LOOP* loop);  // 0x10b8f2f0
void __fastcall LurSimplePreprocessDo(LOOP* loop);  // 0x10b8f360
int __fastcall LurClassifyDo(LOOP* loop, i64 a, i64 b, i64 c);  // 0x10b8f4f0
int __fastcall LurClassifyWhile(LOOP* loop, i64 a, i64 b, i64 c);  // 0x10b8f5e0
int __fastcall LurClassifyDoWhile(LOOP* loop, i64 a, i64 b, i64 c);  // 0x10b8f690
int __fastcall LurClassifyReduction(LOOP* loop, i64 a, i64 b, i64 c);  // 0x10b8f760
int __fastcall LurClassifyNests(FUNC* f, LOOP* loop);  // 0x10b8f850
void __fastcall LurObtainSecondaryIvs(LOOP* loop);  // 0x10b8fab0
int __fastcall LurStridePostDominatesFullAnalysis(LOOP* loop, TUPLE* instr, TUPLE* leaf);  // 0x10b8fb30
int __fastcall LurStrideDominates(LOOP* loop, TUPLE* instr, TUPLE* leaf);  // 0x10b8fce0
int __fastcall LurClassifySecondaryLinearCycle(LOOP* loop, TUPLE* instr);  // 0x10b8fe80
void __fastcall LurCacheUnrollInfo(LOOP* loop, int cls, int a, int b, i64 c, i64 d, i64 e, int f, int g, int h);
    // 0x10b900b0
void __fastcall LurSecondaryIvPositions(LOOP* loop);  // 0x10b90120
int __fastcall LurReductionOnlyInStride(LOOP* loop, TUPLE* leaf, SYM* sym);  // 0x10b90180
TUPLE* __fastcall LurDeriveReduction(TUPLE* instr, LOOP* loop, TUPLE** outDef, TUPLE** outInit);  // 0x10b90200
int __fastcall LurReductionsPresent(LOOP* loop);  // 0x10b90550
int __fastcall LurNothingToRename(LOOP* loop);  // 0x10b90620
enum lurClassTag __fastcall LurClassifyLoop(LOOP* loop, i64* out);  // 0x10b90650
int __fastcall LurUnrollNests(FUNC* f, LOOP* loop);  // 0x10b90750
i64 __fastcall LurFixedTripCount(LOOP* loop, LUR* lur);  // 0x10b90800
BLOCK* __fastcall LurMultiExitSingleTarget(LOOP* loop);  // 0x10b908a0
int __fastcall LurUnrollDoWhileLoop(LOOP* loop, FUNC* f);  // 0x10b908f0
void __fastcall LurUnrollReduction(FUNC* f, LOOP* loop);  // 0x10b909f0
int __fastcall LurTransformDoLoopWithOneIfIteration(LOOP* loop);  // 0x10b90a60
int __fastcall LurUnrollLoop(FUNC* f, LOOP* loop);  // 0x10b90e40
i64 __fastcall LurPogoBasedTripCount(LOOP* loop, i64* out);  // 0x10b90f10
int __fastcall LurCheapDivision(LOOP* loop, TUPLE* t);  // 0x10b90f90
int __fastcall LurAdmissibleTuple(LOOP* loop, TUPLE* t);  // 0x10b91090
int __fastcall LurDetermineDoUnrollAmount(LOOP* loop, i64 a, i64 b, i64 c, int* outBlocks, int* outTuples, int* outBranches, int* outFull);
    // 0x10b91160
int __fastcall LurDetermineWhileUnrollAmount(LOOP* loop, i64 a, int* outTuples, int* outBlocks, int* outBranches);
    // 0x10b91410
int __fastcall LurCompletelyUnroll(LOOP* loop, i64 tc);  // 0x10b91590
TUPLE* __fastcall LurCreatePeelGuard(BLOCK* b, TUPLE** last);  // 0x10b91600
int __fastcall LurEarlyExit(LOOP* loop, TUPLE* br);  // 0x10b916c0
void __fastcall LurGenFinalValueCode(LOOP* loop, TUPLE* br, TUPLE* where, TUPLE* val, int n);  // 0x10b91710
int __fastcall LurMultipleExits(LOOP* loop);  // 0x10b91a20
TUPLE* __fastcall LurDeriveExitLabel(LOOP* loop);  // 0x10b91a50
TUPLE* __fastcall LurPeelBody(LOOP* loop, TUPLE* t, TUPLE** last, TUPLE* where, int n);  // 0x10b91b30
BLOCK* __fastcall LurNewBlock(FUNC* f, BLOCK* after, BLOCK* like);  // 0x10b91bb0
TUPLE* __fastcall LurGenBinary(unsigned long op, TUPLE* dst, TUPLE* a, TUPLE* b, TUPLE* where);  // 0x10b91c50
TUPLE* __fastcall LurInsertTripCountCode(LOOP* loop, BLOCK* pad);  // 0x10b91d40
void __fastcall LurPeelLoop(FUNC* f, LOOP* loop, int n);  // 0x10b91f90
TUPLE* __fastcall LurInsertIntermediateIv(TUPLE* instr, TUPLE* iv, TUPLE* operand, i64 amt);  // 0x10b91ff0
TUPLE* __fastcall LurRenameInstr(TUPLE* iv, TUPLE* instr, int n, i64 stride);  // 0x10b92160
void __fastcall LurRemoveIvStride(LOOP* loop);  // 0x10b922d0
void __fastcall LurRenameIvs(LOOP* loop, TUPLE* list, int n);  // 0x10b923b0
void __fastcall LurCalculateFinalValues(LOOP* loop, u8 cc, TUPLE* where);  // 0x10b92490
void __fastcall LurCompletelyUnrollLoop(LOOP* loop, i64 tc);  // 0x10b92990
TUPLE* __fastcall LurGenUpperCheck(TUPLE** where, TUPLE* ref, i64 step, int n);  // 0x10b92b90
void __fastcall LurRestoreIvStrides(LOOP* loop);  // 0x10b92c50
TUPLE* __fastcall LurGenerateNewStrideCode(LOOP* loop, int n, TUPLE* unused1, TUPLE* unused2, TUPLE* where);
    // 0x10b92e10
TUPLE* __fastcall DisamFinalValue(void);  // 0x10b93140
int __fastcall DisamParseTerminal(TUPLE* leaf);  // 0x10b931c0
int __fastcall DisamMultiplierResolution(PTERM* p, TUPLE* leaf);  // 0x10b93260
int __fastcall DisamParseMultTerms(TUPLE* var, TUPLE* coef);  // 0x10b932f0
int __fastcall DisamParseMultiply(TUPLE* t);  // 0x10b933a0
int __fastcall DisamParseExpr(TUPLE* t);  // 0x10b93460
TUPLE* __fastcall DisamLinearizedLevelZero(TUPLE* t, unsigned ty);  // 0x10b93630
int __fastcall LurHasUnknownLeaf(TUPLE* leaf, LOOP* loop);  // 0x10b936b0
void __fastcall LurProcessIndirInterf(unsigned pas, TUPLE* op, TUPLE* origOp, TUPLE* newInstr, TUPLE* origInstr, LOOP* loop);
    // 0x10b93740
void __fastcall LurModifyInterf(LOOP* loop, TUPLE* list);  // 0x10b93a50
void __fastcall LurInitialModuloReductionCode(LOOP* loop, BLOCK* blk);  // 0x10b93ae0
TUPLE* __fastcall LurGuardAndPeel(FUNC* f, LOOP* loop, int count, TUPLE** outBr, int reductions);  // 0x10b93d00
void __fastcall LurRenameResetReductionRenaming(void);  // 0x10b94190
void __fastcall LurUnrollModuloDoLoop(FUNC* f, LOOP* loop, int reductions, int amount);  // 0x10b94240
int __fastcall LurLinearStrideOverhead(TUPLE* t, LOOP* loop);  // 0x10b94610
int __fastcall LurCanRemoveEntireLoop(LOOP* loop);  // 0x10b94680
TUPLE* __fastcall LurRenameReductionInstrs(TUPLE* instr, TUPLE* list);  // 0x10b946e0
TUPLE* __fastcall LurRenameReductions(LOOP* loop, TUPLE* unused, TUPLE* list);  // 0x10b947d0
void __fastcall LurInitialReductionCode(LOOP* loop);  // 0x10b94850
void __fastcall LurFinalReductionCode(LOOP* loop, TUPLE* where);  // 0x10b94a40
void __fastcall LurUnrollDoFixedAmount(LOOP* loop, int amount, int reductions);  // 0x10b94d00
int __fastcall LurGatherLinearAddressExpression(LOOP* loop, TUPLE* t);  // 0x10b953d0
int __fastcall LurIsLinearAddress(LOOP* loop, TUPLE* leaf);  // 0x10b954e0
TUPLE* __fastcall LurTempDefIsMoveCandidate(LOOP* loop, TUPLE* instr);  // 0x10b95590
int __fastcall LurTupIsRegionConst(LOOP* loop, TUPLE* leaf);  // 0x10b95650
void __fastcall LurPushBMoveCandidate(TUPLE* instr, BLOCK* blk);  // 0x10b957d0
void __fastcall LurQualifyAssign(LOOP* loop, TUPLE* instr, BLOCK* blk);  // 0x10b95800
int __fastcall LurBlockDominatesAllExits(BLOCK* b, LOOP* loop);  // 0x10b95900
int __fastcall LurGenerateBlockMoves(LOOP* loop);  // 0x10b95960
int __fastcall LurBlockCandidateValid(TUPLE* instr, LOOP* loop);  // 0x10b959a0
int __fastcall LurPreferBlockMoveIntrinsics(LOOP* loop);  // 0x10b95b80
int __fastcall LurUnrollDoLoop(LOOP* loop, LUR* lur, FUNC* f);  // 0x10b95bf0
void __fastcall LurInvertBackEdge(LOOP* loop, FUNC* f, TUPLE* br, TUPLE* label, BLOCK* exitBlk);  // 0x10b95da0
TUPLE* __fastcall LurUndoBackEdge(LOOP* loop, FUNC* f, BLOCK** outBlk, int* outIsBranch);  // 0x10b95f70
TUPLE* __fastcall LurWhileGenFinalValues(LOOP* loop, TUPLE* br, TUPLE* where, int n);  // 0x10b96030
int __fastcall LurLoopWithOneBackEdge(LOOP* loop);  // 0x10b96360
void __fastcall LurUnrollWhileLoop(LOOP* loop, LUR* lur, FUNC* f);  // 0x10b963a0
int __fastcall LurAdmissibleConstIvInc(TUPLE* instr);  // 0x10b96840
TUPLE* __fastcall LurCalculateConstInit(LOOP* loop, TUPLE* phi, i64* val, int* isConst, int unused);
    // 0x10b96980
TUPLE* __fastcall LurDeriveInitial(TUPLE* phi, i64* val, int* isConst, int flag);  // 0x10b96ac0
TUPLE* __fastcall LurNegate(TUPLE* c);  // 0x10b96b10
TUPLE* __fastcall LurDeriveStep(CONS_CELL* unused, i64* out);  // 0x10b96b60
TUPLE* __fastcall LurMakeConstWithType(TUPLE* c, u16 ty);  // 0x10b96d00
TUPLE* __fastcall LurDemandDrivenConstProp(TUPLE* leaf, i64* val, int* isConst);  // 0x10b96d60
TUPLE* __fastcall LurDeriveFinal(LOOP* loop, TUPLE* cmp, SYM* sym, i64* val, int* isConst);  // 0x10b96ec0
int __fastcall LurTmpRestrictToSi32(TUPLE* cmp);  // 0x10b97080
int __fastcall LurPostIncremented(TUPLE* inc, TUPLE* phi, LOOP* loop);  // 0x10b97300
int __fastcall LurClassifyLinearCycle(LOOP* loop, TUPLE* cmp, i64* count);  // 0x10b97390
int __fastcall LurStillInLoop(LOOP* loop, TUPLE* t);  // 0x10b976c0
void __fastcall LurPushInstr(TUPLE* instr);  // 0x10b97700
void __fastcall LurGatherCycle(LOOP* loop, TUPLE* instr);  // 0x10b97740
int __fastcall LurTupIsLinearIv(LOOP* loop, TUPLE* leaf, TUPLE* cmp, i64* out);  // 0x10b97820
int __fastcall LurLinearTest(LOOP* loop, TUPLE* br, TUPLE* cmp, i64* out);  // 0x10b97890
int __fastcall LurCanonicalBottomTested(LOOP* loop, TUPLE* br);  // 0x10b97a20
TUPLE* __fastcall LurDeriveTestFromSsa(TUPLE* br);  // 0x10b97b10
int __fastcall LurInvariantSrc(LOOP* loop, TUPLE* leaf);  // 0x10b97ba0
int __fastcall LurInvariantDst(LOOP* loop, TUPLE* d);  // 0x10b97c10
int __fastcall LurTupIsPrimaryOrRenamableSecondary(TUPLE* leaf, LOOP* loop);  // 0x10b97ca0
void __fastcall LurCollectModified(LOOP* loop);  // 0x10b97d00

// ---- lvalue.obj
void __fastcall VtInit(struct tagVALTABLEENTRY** vt);  // 0x10ccac30

// ---- main.obj
void __fastcall GetDllName(struct _EXCEPTION_POINTERS* ep, unsigned short* buf);  // 0x10c05620
int __fastcall ExceptFilter(unsigned long code, struct _EXCEPTION_POINTERS* ep);  // 0x10c05650
void __fastcall ExceptHandler(unsigned long code, struct _EXCEPTION_POINTERS* ep);  // 0x10c057a0
int __cdecl CallMain(int argc, unsigned short** argv);  // 0x10c05870
void __fastcall MainInit(int argc, unsigned short** argv);  // 0x10c058c0
void __fastcall MainContReal(void);  // 0x10c05a90
void __fastcall MainCont(void);  // 0x10c05c40
void __fastcall MainEnd(void);  // 0x10c05cd0
void __fastcall MainFinal(void);  // 0x10c05dd0
void __fastcall read_globsym(void);  // 0x10c05e70
void __fastcall dop2(void);  // 0x10c05fb0
FUNC* __fastcall ReadFunction(SSR* s);  // 0x10c06480
void __fastcall EmitFunction(FUNC* f);  // 0x10c06540
FUNC* __fastcall dop2_GetInitialTuples(void);  // 0x10c06670
void __fastcall dop2_InitialOptsAndSetup(FUNC* f);  // 0x10c06890
int __fastcall dop2_PreLowerGlobalOpts(FUNC* f);  // 0x10c06cc0
int __fastcall dop2_Codegen(FUNC* f);  // 0x10c06fa0
void __fastcall dop2_PostLowerPreRegAllocGlobalOpts(FUNC* f);  // 0x10c072b0
void __fastcall dop2_GlobalRegAlloc(FUNC* f);  // 0x10c07350
void __fastcall dop2_CodegenUpdate(FUNC* f);  // 0x10c07400
void __fastcall dop2_PostCodegenFlowOpts(FUNC* f);  // 0x10c07630
void __fastcall dop2_CodegenFinish(FUNC* f);  // 0x10c07690
void __fastcall dop2_FinalFlowOpts(FUNC* f);  // 0x10c07780
void __fastcall dop2_PreEncode(FUNC* f);  // 0x10c07850
void __fastcall dop2_EncodeAndRelated(FUNC* f);  // 0x10c079a0
void __fastcall startproc(void);  // 0x10c07a60
void __fastcall endproc(void);  // 0x10c07b40
void __cdecl ExitCleanup(int final);  // 0x10c07d30
void __fastcall ExitP2(int unwind);  // 0x10c07f30
void __fastcall IlOpen(char* suffix, ILMAP* map);  // 0x10c07f80
void __fastcall IlClose(ILMAP* m);  // 0x10c08010

// ---- mdlist.obj
void __fastcall MdModuleBegin(unsigned short* name);  // 0x10c4fc70
char* __fastcall MdGetSegName(SSR* seg);  // 0x10c4fd20
void __fastcall MdModuleEnd(void);  // 0x10c4fd50
void __fastcall LiMdFuncBegin(FUNC* f);  // 0x10c4fda0
void __fastcall MdFuncEnd(FUNC* f);  // 0x10c4ff30
int __fastcall MdPrintInstr(TUPLE* t, char* unused);  // 0x10c4ffa0
void __fastcall MdPrintLocal(SYM* s);  // 0x10c50080
void __fastcall MdPrintLocals(void);  // 0x10c500f0
char* __fastcall MdGetSymStorageSz(int size);  // 0x10c501f0
unsigned char __fastcall MdPrintSpecial(TUPLE* t);  // 0x10c50270
void __fastcall MdPrintOpcode(TUPLE* t);  // 0x10c505b0
void __fastcall MdPrintPrefix(TUPLE* l, TUPLE* instr, int size);  // 0x10c507f0
void __fastcall MdPrintOperand(TUPLE* l, int size, TUPLE* instr);  // 0x10c50890
char* __fastcall MdGetOpcodeSuffix(int size);  // 0x10c50d20
void __fastcall MdPrintOffset(long off, int unused);  // 0x10c50d80
void __fastcall MdPrintComment(TUPLE* t, char* unused, int n);  // 0x10c50da0
void __fastcall LiMdX86PrintSegDefHelper(SSR* seg, char* attr, int flag);  // 0x10c50f00
SSR* __fastcall LiMdX86PrintSegEnd(SSR* seg);  // 0x10c50fd0

// ---- mdlistw.obj
void __fastcall WvmMdModuleBegin(unsigned short* name);  // 0x10c80200
void __fastcall WvmMdPrintPublic(SYMBOL* s);  // 0x10c80250
void __fastcall WvmMdPrintPublicEntry(SYMBOL* s);  // 0x10c803a0
void __fastcall WvmMdFuncBegin(FUNC* f);  // 0x10c80420
void __fastcall WvmMdPrintFormal(SYMBOL* s);  // 0x10c80790
void __fastcall WvmMdPrintSlotLocal(SYMBOL* s);  // 0x10c808c0
void __fastcall WvmMdFuncEnd(FUNC* f);  // 0x10c809f0
void __fastcall WvmMdPrintSig(CORSIGBLOB* sig, unsigned long idx);  // 0x10c80ae0
char* __fastcall WvmMdGetType(unsigned short ty, long size, int isMptr);  // 0x10c80e40
void __fastcall WvmMdPrintCallsig(CALLSIG* cs);  // 0x10c80f50
char* __fastcall WvmMdGetType2(unsigned short ty, long size);  // 0x10c81020
SYMBOL* __fastcall WvmMdPrintSegDef(SYMBOL* seg, int x);  // 0x10c810e0
void __fastcall LiMdWvmUndnameComment(SYMBOL* s, unsigned char flag);  // 0x10c81280
char* __fastcall WvmMdGetSegDirective(SYMBOL* seg);  // 0x10c812a0
void __fastcall WvmMdPrintInitSym(MDINIT* ii);  // 0x10c81340
void __fastcall WvmMdPrintInitSymName(SYMBOL* sym, long size, SYMBOL* seg, MDINIT* ii);  // 0x10c814c0
void __fastcall WvmMdPrintInitSymNameSeg(SYMBOL* sym, SYMBOL* seg, MDINIT* first);  // 0x10c81550
long __fastcall WvmMdPrintInit(MDINIT* n);  // 0x10c815e0
void __fastcall WvmMdPrintInitData(char* p, int n);  // 0x10c81840
void __fastcall WvmMdPrintInitObject(MDINIT* n);  // 0x10c81a90
void __fastcall WvmMdPrintFloatObject(int ty, char* p, long count);  // 0x10c81c60
void __fastcall LiMdWvmListSymbols(void);  // 0x10c81d30
void __fastcall WvmMdPrintUninit(SYMBOL* s);  // 0x10c81db0
int __fastcall WvmMdPrintInstr(TUPLE* t, long* x);  // 0x10c82030
void __fastcall WvmMdPrintCodeBytes(long off, int count, unsigned char* bytes);  // 0x10c82410
void __fastcall WvmMdPrintComment(TUPLE* t, char* s, int n);  // 0x10c824d0
void __fastcall WvmMdPrintOrg(long n);  // 0x10c82510
void __fastcall MdPrintAlign(long log2);  // 0x10c82560
char* __fastcall LiComdatAttrib(unsigned char sel);  // 0x10c825b0

// ---- mdmisc.obj
void __fastcall resetMD(void);  // 0x10c51040
SYM* __fastcall MDCanonLocal(unsigned int size, int unused, char* name);  // 0x10c510b0
void __fastcall adjust_locals_for_canon(SSR* s);  // 0x10c51190
void __fastcall adjust_params_for_eflags_push(SSR* s);  // 0x10c511c0
int __fastcall MdmGSBufferCandidate(FUNC* f, SSR* sym);  // 0x10c511f0
long __fastcall datalloc(SSR* sym);  // 0x10c51240
long __fastcall alloalign(long n);  // 0x10c513f0
int __fastcall MdmSizeBasedAlignment(int align, int size);  // 0x10c51430
int __fastcall MdmDataAlignment(SSR* sym);  // 0x10c51450
long __fastcall allotemp(long size, long align);  // 0x10c515c0
void __fastcall MdmInsertProfileCode(FUNC* f);  // 0x10c51640
int __fastcall MdmNeedChkstk(unsigned long size);  // 0x10c51c90
TUPLE* __fastcall MdmInsertStackAlloc(TUPLE* where, unsigned long size);  // 0x10c51cb0
void __fastcall MdmSetFramePointerRegs(FUNC* f);  // 0x10c51f30
int __fastcall MdmMustUseEbpForLocalReg(FUNC* f);  // 0x10c51fe0
void __fastcall MdmFixEbxIntrinsics(FUNC* f);  // 0x10c52040
void __fastcall MdmInitFrameInfo(FUNC* f);  // 0x10c52360
TUPLE* __fastcall MdmGenFrameInit(FUNC* f, TUPLE* where);  // 0x10c523b0
int __fastcall MdmCanUseNewEhPrologCall(FUNC* f);  // 0x10c52b50
unsigned long __fastcall MdmGenProlog(FUNC* f);  // 0x10c52bb0
void __fastcall MdmGenEpilog(FUNC* f, unsigned long frame);  // 0x10c53270
int __fastcall MdmInstrFaultsIfNot16ByteAligned(TUPLE* t);  // 0x10c53b80
int __fastcall MdmOpcodeFaultsIfNot16ByteAligned(unsigned long opcode, int m64);  // 0x10c53c20
void __fastcall MdmFixupXMMAlignment(FUNC* f);  // 0x10c53da0
void __fastcall MdmInsertEntryExit(FUNC* f);  // 0x10c53e80
void __fastcall MdmFixFrameAlignment(FUNC* f);  // 0x10c54070
void __fastcall MdmAlignCallParams(TUPLE* call);  // 0x10c54d10
void __fastcall MdmAlignCallTree(TUPLE* call, int level);  // 0x10c54d70
int __fastcall MdmAlignWalkParams(TUPLE* p, TUPLE* call, int level);  // 0x10c54de0
void __fastcall MdmAlignCall(TUPLE* call, int pad);  // 0x10c54ea0
void __fastcall MdmAlignNestedCall(TUPLE* t, int level);  // 0x10c54fa0
int __fastcall MdmCanShrinkWrap(FUNC* f);  // 0x10c54fe0
TUPLE* __fastcall MdmGenerateGSCookieCheck(FUNC* f, TUPLE* where);  // 0x10c550b0
TUPLE* __fastcall MdmEmitGSCookieInit(FUNC* f, TUPLE* where);  // 0x10c552d0
TUPLE* __fastcall MdmMakePushReg(FUNC* f, int reg, TUPLE* where);  // 0x10c554f0
TUPLE* __fastcall MdmMakePopReg(FUNC* f, int reg, TUPLE* where);  // 0x10c55530
TUPLE* __fastcall SaveCalleesManaged(FUNC* f, TUPLE* where, unsigned int skip);  // 0x10c55570
TUPLE* __fastcall RestoreCalleesManaged(FUNC* f, TUPLE* where, unsigned long skip);  // 0x10c55600
TUPLE* __fastcall SaveCallees(FUNC* f, TUPLE* where, unsigned int skip);  // 0x10c55660
TUPLE* __fastcall RestoreCallees(FUNC* f, TUPLE* where, unsigned long skip);  // 0x10c55720
TUPLE* __fastcall MdmGenRegSave(FUNC* f, int reg, TUPLE* where);  // 0x10c557e0
TUPLE* __fastcall MdmGenRegRestore(FUNC* f, int reg, TUPLE* where);  // 0x10c558e0
void __fastcall MdmClearStackLevels(FUNC* f);  // 0x10c559a0
void __fastcall MdmClearStackLevel(TUPLE* t);  // 0x10c559f0
int __fastcall MdmTrackEBP(TUPLE* t);  // 0x10c55a40
void __fastcall MdmSetStackLevels(FUNC* f);  // 0x10c55b20
int __fastcall MdmSetStackLevel(TUPLE* t, int level);  // 0x10c55b50
int __fastcall MdmSetTupleStackLevel(TUPLE* t, int level);  // 0x10c55cf0
void __fastcall MdmSetOperandStackLevels(TUPLE* l, int level);  // 0x10c56170
int __fastcall MdmAdjustOffs(SYM* s);  // 0x10c56200
int __fastcall WorthitFPO(FUNC* f, int nLocals);  // 0x10c56260
int __fastcall MdmCanAlloRegType(unsigned short ty);  // 0x10c56370
int __fastcall MdmAlloRegParams(FUNC* callee, long* state, TUPLE* arg, TUPLE* call, int conv, int commit);
    // 0x10c563b0
int __fastcall MdmAlloXMMXRegParams(FUNC* callee, long* state, TUPLE* call, TUPLE* arg, int unused);
    // 0x10c567a0
unsigned int __fastcall MdmParamNum(TUPLE* call, TUPLE* arg, unsigned long reg);  // 0x10c568d0
TUPLE* __fastcall MdmGetParam(TUPLE* call, TUPLE* arg);  // 0x10c56990
unsigned short __fastcall MdmDebugReg(SSR* s);  // 0x10c56a10
int __fastcall MdTmpregIsColored(TUPLE* t);  // 0x10c56a80
void __fastcall MdAdjustFrame(TUPLE* call, unsigned char conv, int popped, int extra);  // 0x10c56aa0
TUPLE* __fastcall MdmGetTlsArrayBase(TUPLE** where);  // 0x10c56bd0
void __fastcall MdmAdjustTlsArrayBaseSafety(TUPLE* t, int safe);  // 0x10c56c70
TUPLE* __fastcall md_create_this(unsigned char unused);  // 0x10c56d20
TUPLE* __fastcall md_create_scratch_thunk_reg(void);  // 0x10c56da0
void __fastcall MdPrepAdjustBranchLength(FUNC* f);  // 0x10c56dd0
long __fastcall MdAdjustBranchLength(TUPLE* br, long pos, unsigned char flag, long adj, SYM* s);  // 0x10c56f50
TUPLE* __fastcall MdmCCUsed(TUPLE* t);  // 0x10c56ff0
void __fastcall MdmInitClean(void);  // 0x10c57060
void __fastcall MdmFixOpcodeForMemToReg(TUPLE* t, TUPLE* ref);  // 0x10c570b0
int __fastcall MdmCanResizeRegisterToSize(SYM* reg, unsigned int size);  // 0x10c57160
int __fastcall MdmCanReplaceMemWithReg(TUPLE* t, TUPLE* mem, SYM* reg);  // 0x10c571b0
int __fastcall MdmCanReplaceRegWithReg(TUPLE* t, SYM* reg);  // 0x10c57200
int __fastcall MdmCanReplaceImmedWithReg(TUPLE* t, SYM* reg, TUPLE* imm);  // 0x10c57470
int __fastcall MdmReplaceImmedWithReg(TUPLE* t, SYM* reg, TUPLE* imm);  // 0x10c576e0
int __fastcall MdmIsLongLoadImmed(TUPLE* t, TUPLE** imm, SYM** reg);  // 0x10c57770
int __fastcall MdmShortenLoadImmedWithReg(TUPLE* t, TUPLE* known, SYM* reg);  // 0x10c57820
TUPLE* __fastcall MdmGetLoadedImmed(TUPLE* t, SYM** reg);  // 0x10c57910
TUPLE* __fastcall MdmRemoveOrModifyDef(TUPLE* t, SYM* reg);  // 0x10c57ba0
int __fastcall MdmCheckTupleForParamRef(TUPLE* t);  // 0x10c57f10
void __fastcall MdmChangeTupSymAlign(TUPLE* leaf, int unused);  // 0x10c58700
int __fastcall MdmCanPromoteTupSym(FUNC* f, TUPLE* leaf);  // 0x10c58770
void __fastcall MdmDeterminePromoteAlign(FUNC* f);  // 0x10c58810
int __fastcall MdmWillUseEbxConservative(FUNC* f);  // 0x10c58980
int __fastcall MdmIsFPOLegal(FUNC* f);  // 0x10c58a20
unsigned __fastcall MdmCanDoubleAlign(FUNC* f);  // 0x10c58a80
void __fastcall data_cache_opt(DATALIST* p);  // 0x10c58ab0
void __fastcall MdmSuperHack(FUNC* f);  // 0x10c58c40
void __fastcall MdmAddToGenSet(TUPLE* t, GENSET* gen);  // 0x10c592a0
void __fastcall MdmSaveAndRestoreCallees(FUNC* f);  // 0x10c593d0
int __fastcall MdmAllowFlexParams(FUNC* f);  // 0x10c59420
void __fastcall MdmFlexParams(FUNC* f);  // 0x10c59460
void __fastcall MdmAllocateFlexParam(FUNC* f, TUPLE* pe, TUPLE* mv, int reg, SYM* regsym, int keepMove);
    // 0x10c5a010
void __fastcall MdmAllocateXmmFlexParam(TUPLE* mv, FUNC* f, TUPLE* pe, int xreg);  // 0x10c5a210
void __fastcall MdmWrnMMXFloatMixing(FUNC* f);  // 0x10c5a390
int __fastcall MdmWrnProcessTuple(TUPLE* t, BLOCK* b, FUNC* f, int seen);  // 0x10c5a8d0
void __fastcall MdmEmitWarning(FUNC* f, TUPLE* t, int num);  // 0x10c5aa40
void __fastcall MdmWrnAssembly(FUNC* f);  // 0x10c5aab0
SSR* __fastcall MdmGetShortSegment(SSR* sym, SSR* size);  // 0x10c5acb0
void __fastcall MdmFlagUnsafeForStackPackParams(FUNC* f);  // 0x10c5ad30
void __fastcall MdmEnsureNotEndInCall(FUNC* f);  // 0x10c5ae70
void __fastcall coff_fixoffset(int off, SSR* sym);  // 0x10c5af50
void __fastcall MdmAdjustStackLevelAfterCall(TUPLE* call, int* level, int neg);  // 0x10c5af80
SSR* __fastcall MdmGetGlobalSecurityCookie(void);  // 0x10c5b070
char __fastcall MdmDeterminePrologCall(FUNC* f);  // 0x10c5b0a0
SSR* __fastcall MdmGetPrologHelper(FUNC* f);  // 0x10c5b280
SSR* __fastcall MdmGetEpilogHelper(FUNC* f);  // 0x10c5b380
TUPLE* __fastcall MdmRegisterEHRecordLate(FUNC* f, TUPLE* where);  // 0x10c5b440
TUPLE* __fastcall MdmXorScopeTable(FUNC* f, TUPLE* where);  // 0x10c5b550
int __fastcall MdmGetHelperStackLevelAdjustment(TUPLE* call);  // 0x10c5b5f0
unsigned __fastcall MdmAlignFuncStartForHotPatch(SSR_FUNC* ent, SSR* seg, int pos);  // 0x10c5b690
void __fastcall MdmEnsureFuncHotPatchable(FUNC* f);  // 0x10c5b700

// ---- mdmiscw.obj
void __fastcall WvmAllocParams(FUNC* f);  // 0x10c82630
int __fastcall WvmWriteCEEType(unsigned char* buf, int unused, unsigned short ty);  // 0x10c826f0
CORSIG* __fastcall WvmEncodeOmpArg(unsigned char kind);  // 0x10c827a0
CORSIG** __fastcall WvmEncodeOmpParams(char* kinds, unsigned long n);  // 0x10c82960
unsigned long __fastcall WvmGetCorsigFromTupleList(SIGBUF* b, TUPLE* unused, TUPLE* list);  // 0x10c829a0
void __fastcall WvmCastArgumentToVoidPtr(TUPLE* call);  // 0x10c82a30
void __fastcall WvmCastArgumentFromVoidPtr(TUPLE** unused, SSR* ssr, SYM* from, SYM* to);  // 0x10c82b20
int __fastcall WvmWriteSig(unsigned char* buf, SYM* s, unsigned long cap);  // 0x10c82c00
void __fastcall WvmAllocUnrefLocal(SSR* ssr);  // 0x10c82ce0
void __fastcall WvmAllocLocal(SYM* s);  // 0x10c82d30
void __fastcall WvmVarSigEnd(void);  // 0x10c82e50
void __fastcall WvmStackAlloc(FUNC* f);  // 0x10c82f80
TUPLE* __fastcall WvmMdCreateParam(FUNC* f, char const* name, unsigned int index);  // 0x10c83220
int __fastcall WvmGetStackLevelAfterInstruction(TUPLE* t, int level);  // 0x10c832e0
int __fastcall WvmGetMaxStackLevel(TUPLE* t, int unused, int quitOnLeave);  // 0x10c83400
int __fastcall WvmGetMaxStackLevelRecurse(TUPLE* t, int level);  // 0x10c83490
void __fastcall WvmCalculateStackLevels(FUNC* f);  // 0x10c83910
void __fastcall WvmMdPrepAdjustBranchLength(FUNC* f);  // 0x10c83a00
long __fastcall WvmMdAdjustBranchLength(TUPLE* t, long pos, unsigned char pass, long bias);  // 0x10c83bc0
void __fastcall WvmInitFuncFlags(SSR* ssr);  // 0x10c83da0
void __fastcall WvmSetFuncFlagState(WVMFUNCFLAGSSTATE* st);  // 0x10c83e10
void __fastcall WvmAddFuncFlagState(WVMFUNCFLAGSSTATE* st);  // 0x10c83e60
void __fastcall WvmMdInitEntry(void);  // 0x10c83f30
SSR* __fastcall WvmMdMapSsrEntry(SSR* s, FUNC* f);  // 0x10c84090
void __fastcall WvmMdMakeUnmanagedThunk(FUNC* f, TUPLE* where);  // 0x10c84170
void __fastcall WvmMdMakeUnmanagedThunkNativeEntry(SSR* s);  // 0x10c841e0
void __fastcall WvmConvertInlineAsm(FUNC* f);  // 0x10c84280
int __fastcall WvmCheckFunc(FUNC* f);  // 0x10c84400
void __fastcall WvmMessage(int warnOnly, int mask, SSR* ssr);  // 0x10c84640
int __fastcall WvmContainsSecurityCheckedCall(FUNC* f);  // 0x10c84880
int __fastcall WvmIsKnownPublicMember(CILMETASCOPE* scope, unsigned int token, unsigned int unused);
    // 0x10c84960
int __fastcall WvmIsBaseClassInitialization(CILMETASCOPE* scopeA, unsigned classA, unsigned memberA, CILMETASCOPE* scopeB, unsigned classB, unsigned memberB);
    // 0x10c849f0
int __fastcall WvmCanInlineManagedTypeMethod(SSR* caller, SSR* callee);  // 0x10c84a40
int __fastcall WvmCanInlineEntry(SSR* callee, SSR* caller);  // 0x10c84d50
int __fastcall WvmCanInlineFunc(FUNC* f);  // 0x10c84dc0
void __fastcall WvmFixLocalCorSigsTups(FUNC* dst, FUNC* src, TUPLE* t);  // 0x10c84e40
int __fastcall WvmGetUnsupportedIntrinsicFromMSIL(TUPLE* t);  // 0x10c84fc0
int __fastcall WvmGetUnsupportedMSIL(FUNC* f);  // 0x10c85160
int __fastcall WvmGetUnsupportedNativeFromMSIL(FUNC* f);  // 0x10c851c0
void __fastcall WvmInsertMPtrInit(FUNC* f, int flag);  // 0x10c85230
void __fastcall WvmEliminateTmps(FUNC* f);  // 0x10c85440
TUPLE* __fastcall WvmGetQuestionOpDef(SYM* s, TUPLE* def, TUPLE** out);  // 0x10c85b70
void __fastcall WvmUndoCSEs(FUNC* f);  // 0x10c85d70
void __fastcall WvmUndoCanonAssigns(FUNC* f);  // 0x10c85ec0
void __fastcall WvmUndoGetInfo(FUNC* f);  // 0x10c86090
void __fastcall WvmUndoAddrCSEs(FUNC* f);  // 0x10c86460
void __fastcall WvmUndoAttemptUndo(SYM* sym, TUPLE* t, WVMUNDOINFO* info, int flag);  // 0x10c86530
void __fastcall WvmUndoBreakupLEA(TUPLE* t);  // 0x10c86970
WVMUNDOINFO* __fastcall WvmUndoGetUndoInfo(SYM* s, TUPLE* t);  // 0x10c86b20
void __fastcall WvmUndoRecalcs(FUNC* f);  // 0x10c86b40
void __fastcall WvmUndoRemoveDeadPhis(FUNC* f);  // 0x10c86c50
int __fastcall WvmUndoUsedInAddr(TUPLE* t, TUPLE* leaf, WVMUNDOINFO* info);  // 0x10c86ce0
void __fastcall WvmRenameLifetimes(FUNC* f);  // 0x10c86db0
void __fastcall WvmIdentifyLifetimes(FUNC* f);  // 0x10c86e10
void __fastcall WvmCheckForLifeDef(TUPLE* leaf, TUPLE* instr);  // 0x10c86e70
void __fastcall WvmGetRelatedDefs(SYM* s, SBV* life, TUPLE* instr);  // 0x10c86f20
SBV* __fastcall WvmGetDefLifetime(SYM* s, unsigned int ord);  // 0x10c87020
void __fastcall WvmRemoveLifetime(SYM* s, SBV* bv);  // 0x10c87080
SYM** __fastcall WvmCreateLifetimeSyms(FUNC* f);  // 0x10c870e0
void __fastcall WvmReplaceSyms(FUNC* f, SYM** map);  // 0x10c87550
SYM* __fastcall WvmStackPack(FUNC* f, SYM* locals, WVMOVERLAY** overlays);  // 0x10c875d0
SYM* __fastcall WvmExtractRegCandidates(SYM* list, SYM** rest);  // 0x10c87730
WVMOVERLAY* __fastcall WvmOverlayLocals(FUNC* f, SYM* locals);  // 0x10c877a0
void __fastcall WvmComputeLiveOnDef(FUNC* f, SYM* locals);  // 0x10c878a0
int __fastcall WvmOverlayOneLocal(WVMOVERLAY* groups, SYM* s);  // 0x10c87bd0
WVMOVERLAY* __fastcall WvmBreakupOneOverlay(WVMOVERLAY* groups);  // 0x10c87d80
SYM* __fastcall WvmReinsertRegCandidates(SYM* cands, WVMOVERLAY* groups);  // 0x10c87df0
void __fastcall WvmAllocOverlayedSyms(WVMOVERLAY* groups);  // 0x10c87e50
SYM* __fastcall WvmGetTypeSigHash(unsigned char* sig, unsigned len);  // 0x10c87ec0
void __fastcall WvmAttachTypeSigSym(SSR* s);  // 0x10c881a0
void __fastcall WvmHashStoreToken(unsigned tok, SYM* sym);  // 0x10c88210
SYM* __fastcall WvmHashLookupToken(unsigned tok);  // 0x10c88280
unsigned char __fastcall WvmComputeRegisterPressure(FUNC* f, void* cb);  // 0x10c882c0
unsigned char __fastcall WvmComputeMaxLifeTimes(FUNC* f);  // 0x10c88370
void __fastcall WvmRPComputeLocalLiveness(FUNC* f, WVMRPBLK* rp);  // 0x10c885c0
unsigned __fastcall WvmRPComputeHighWaterMarks(FUNC* f, WVMRPBLK* rp, void (__cdecl* cb)(unsigned));
    // 0x10c89020
int __fastcall WvmTupIsRPCandidate(TUPLE* l, unsigned* key);  // 0x10c89320
int __fastcall WvmSymIsRPCandidate(unsigned* key, SYM* s);  // 0x10c89360
void __fastcall WvmCollectDirectSubstCandidates(FUNC* f);  // 0x10c893c0
TUPLE* __fastcall WvmRetypeSingleFloatAsDouble(TUPLE* ins);  // 0x10c894e0

// ---- memallo.obj
void* __fastcall p2malloc(unsigned size);  // 0x10b03cc0
unsigned short* __fastcall p2wcsdup(unsigned short* s);  // 0x10b03ce0
void __fastcall freemem(int kind);  // 0x10b03d80
void __fastcall realfreeallpools(void);  // 0x10b03dc0
char* __fastcall pstrconcatdup(char* a, char* b, int heap);  // 0x10b03e80

// ---- misc.obj
void __fastcall MscProcessSwitches(void);  // 0x10b97df0
void __fastcall MscProcessPchMap(void);  // 0x10b986d0
unsigned long __fastcall MscPow(unsigned long n, int base);  // 0x10b98800
int __fastcall MscAlignedDataLength(TUPLE* t);  // 0x10b98830
void __fastcall MscProcessWarnings(struct warning_struct* w);  // 0x10b98880
void __fastcall MscClearParamUsedAttrib(TUPLE* entry);  // 0x10b988d0
void __fastcall MscTrackParameterAndFunctionUsage(FUNC* f);  // 0x10b98910
void __fastcall MscCleanupParameterAppearances(FUNC* f);  // 0x10b98ab0
int __fastcall MscAllowCallingConventionChange(FUNC* f);  // 0x10b98b90
int __fastcall MscInlineAsmAssumesCallingConvention(FUNC* f, SSR* s);  // 0x10b98bd0
void __fastcall MscSetDeadParamMap(FUNC* f);  // 0x10b98c20
void __fastcall MscRemoveDeadArguments(FUNC* f);  // 0x10b98da0
int __fastcall MscParamIsDead(TUPLE* call, int idx);  // 0x10b99080
void __fastcall MscProcessParams(FUNC* f, int doLower);  // 0x10b99100
void __fastcall MscStructParam(FUNC* f, TUPLE* entry);  // 0x10b99330
TUPLE* __fastcall MscProcessIntrinsic(FUNC* f, TUPLE* t);  // 0x10b99380
TUPLE* __fastcall MscStringCopy(FUNC* f, TUPLE* t, int wide);  // 0x10b9a100
TUPLE* __fastcall MscStringSet(FUNC* f, TUPLE* t, int wide);  // 0x10b9a460
TUPLE* __fastcall MscStringCat(FUNC* f, TUPLE* t);  // 0x10b9a7d0
TUPLE* __fastcall MscCompare(FUNC* f, TUPLE* t);  // 0x10b9abf0
TUPLE* __fastcall MscStringLen(FUNC* f, TUPLE* t);  // 0x10b9b280
void __fastcall MscGSShadowPtrParams(FUNC* f);  // 0x10b9b620
void __fastcall MscGSInitShadowParams(FUNC* f, TUPLE* entry);  // 0x10b9b820
void __fastcall MscGSCleanupShadowParams(void);  // 0x10b9b9d0
void __fastcall MscGSPropagateVulnerable(void);  // 0x10b9ba60
void __fastcall MscGSMakeProtectedCopy(FUNC* f, TUPLE* where, SYM* sym, TUPLE* leaf, TUPLE* unused, TUPLE** effect);
    // 0x10b9baa0
int __fastcall MscGSIsPtrParamCandidateFunction(FUNC* f);  // 0x10b9be40
void __fastcall MscGSLookForUnsafeBuffersHelper(void* ctx, SSR* s);  // 0x10b9be90
void __fastcall MscGSReplaceVulnerableAppearances(FUNC* f, TUPLE* entry, TUPLE* t);  // 0x10b9bed0
void __fastcall MscGSVisitAllAppearancesFwd(FUNC* f, TUPLE* entry, TUPLE* t, void (__fastcall* fn)(FUNC*, TUPLE*, TUPLE*));
    // 0x10b9bf70
void __fastcall MscGSMarkPtrSym(TUPLE* l);  // 0x10b9c000
void __fastcall MscGSPropagatePtrUse(TUPLE* t);  // 0x10b9c080
void __fastcall MscGSMarkParamCands(FUNC* f, TUPLE* entry, TUPLE* t);  // 0x10b9c250
void __fastcall MscMakeArrayPad(FUNC* f);  // 0x10b9c480
void __fastcall MscGSMakeArrayPadIfNeeded(FUNC* f, SSR* s);  // 0x10b9c4c0
void __fastcall MscGSRecordVulnerableParameters(FUNC* f);  // 0x10b9c520
int __fastcall MscGSCallArgIsVulnerable(TUPLE* call, unsigned idx);  // 0x10b9c5f0
void __fastcall MscTypeIntrinArgs(TUPLE* t);  // 0x10b9c6c0
unsigned short* __fastcall MscGetIntrinArgType(int intrin);  // 0x10b9c870
unsigned short __fastcall MscGetIntrinReturnType(int intrin);  // 0x10b9c990
void __fastcall MscUnlinkAndFreeArgs(TUPLE* t);  // 0x10b9ca20
TUPLE* __fastcall MscOpcodeAddr(TUPLE* t, int size, unsigned char pas);  // 0x10b9ca60
int __fastcall MscHasStructParam(int argNum, unsigned short size, unsigned long ty);  // 0x10b9cb10
void __fastcall MscFltInit(void);  // 0x10b9cbc0
void __fastcall MscMemCpyWarning(TUPLE* dst, TUPLE* size);  // 0x10b9ccd0
SSR* __fastcall do_allotemp(unsigned long key, int bt, unsigned size, FUNC* f, unsigned char align, int dyn);  // 0x10b9cd20
struct hashtab* __fastcall init_hashtab(int heap, int unused, unsigned long (__fastcall* hashfn)(unsigned long));
    // 0x10b9ce90
unsigned long __fastcall get_hashtab(struct hashtab* h, unsigned long key, int* found);  // 0x10b9ced0
void __fastcall put_hashtab(struct hashtab* h, unsigned long key, unsigned long value);  // 0x10b9cf10
struct s_realt* __fastcall MscFindFloatValue(SSR* s, long size, int offset);  // 0x10b9d040
SYM* __fastcall MscFloatConst(TUPLE* c);  // 0x10b9d0c0
void __fastcall MscRoundFloatToSize(TUPLE* c);  // 0x10b9d370
unsigned int __fastcall MscGetDstPasIndex(TUPLE* t);  // 0x10b9d3f0
unsigned int __fastcall MscGetSrcPasIndex(TUPLE* t);  // 0x10b9d430
unsigned int __fastcall MscGetSrc2PasIndex(TUPLE* t);  // 0x10b9d470
void* __fastcall MscMergeSort(void* list, int (__fastcall* cmp)(void*, void*));  // 0x10b9d4b0
void** __fastcall merge(void** a, void** b, int (__fastcall* cmp)(void**, void**));  // 0x10b9d590
LIST* MscRevList(LIST* l);  // 0x10b9d5f0
void* __fastcall MscListNew(int heap, int size, void** freelist);  // 0x10b9d610
void __fastcall MscListUnlink(void* list, void** node);  // 0x10b9d640
int __fastcall MscIsAsmOnly(FUNC* f);  // 0x10b9d660
int __fastcall MscCheckAsm(FUNC* f);  // 0x10b9d6a0
int __fastcall MscIsCopyConstructorForRVO(TUPLE* t, SYM* sym, SYM** src);  // 0x10b9d7c0
TUPLE* __fastcall MscNewLeafForLVO(SYM* newSym, SYM* oldSym, int create, TUPLE* inst, TUPLE* leaf);  // 0x10b9d8d0
int __fastcall MscReplaceLeafsForLVO(TUPLE* inst, SYM* oldSym, SYM* newSym);  // 0x10b9da30
TUPLE* __fastcall MscTupListFindSym(TUPLE* t, SYM* sym);  // 0x10b9dac0
int __fastcall MscDestructorForSym(TUPLE* list, SYM* sym);  // 0x10b9db00
int __fastcall MscIsConstructorForRVO(TUPLE* t, SYM* sym);  // 0x10b9db90
void __fastcall MscRVO(FUNC* f);  // 0x10b9dc00
void __fastcall MscBuildQuestion(FUNC* f);  // 0x10b9dfe0
TUPLE* __fastcall FindTreeRoot(TUPLE* t);  // 0x10b9e090
int __fastcall MscIsQuestionable(TUPLE* a, int flag, unsigned short ty, TUPLE* cmp, TUPLE* b, unsigned char cc);
    // 0x10b9e0e0
int __fastcall MscCmpToSubLegalSrc(TUPLE* cmp, unsigned char cc, TUPLE* before);  // 0x10b9e250
int __fastcall MscCmpToSubIsLegal(TUPLE* cmp, unsigned char cc, TUPLE* before);  // 0x10b9e540
TUPLE* __fastcall BuildQuestion(FUNC* f, TUPLE* br, int flag);  // 0x10b9e5c0
unsigned char __fastcall MscUnsafeQuestionArmLeaf(TUPLE* l);  // 0x10b9e970
TUPLE* __fastcall MscMakeStoreInstOpr(TUPLE* leaf, TY ty, int offset, unsigned pas, unsigned char align);
    // 0x10b9ea00
SYM* __fastcall MscFindGroup(SYM* a, SYM* g);  // 0x10b9f010
void __fastcall MscClean(FUNC* f);  // 0x10b9f040
SYM* __fastcall AddToGroups(SYM* g, SYM* groups, TUPLE* leaf);  // 0x10b9fcf0
void __fastcall MscFixOpexitGoto(FUNC* f);  // 0x10b9fd50
TUPLE* __fastcall MscShrinkWrap(FUNC* f, TUPLE* ret);  // 0x10b9fdc0
int __fastcall MscSWGatherLiveness(FUNC* f, TUPLE* ret, unsigned mask);  // 0x10ba0850
void __fastcall MscSWReachOut(FUNC* f);  // 0x10ba0980
void __fastcall MscSWReachIn(FUNC* f);  // 0x10ba0a60
int __fastcall MscExpandSaveLoc(FUNC* f, FBV* tmp, SHRINKLOC** saves, SHRINKLOC** restores, int reg);
    // 0x10ba0b40
int __fastcall MscSaveLocationsDontReachExit(FUNC* f, SHRINKLOC** saves, int reg);  // 0x10ba0c20
int __fastcall MscExpandRestoreLoc(FUNC* f, FBV* tmp, SHRINKLOC** saves, SHRINKLOC** restores, int* pinned, int reg);
    // 0x10ba0c90
BLOCK* __fastcall MscCreateAirlock(FUNC* f, GREDGE* edge, BLOCK* dst);  // 0x10ba0f60
void __fastcall MscSWPrepRestoreAirlocks(FUNC* f, int* pinned, SHRINKLOC** saves, SHRINKLOC** restores);
    // 0x10ba10b0
void __fastcall MscSWEqualize(FUNC* f, SHRINKLOC** saves, SHRINKLOC** restores);  // 0x10ba1490
void __fastcall MscInsertOpSpAdjust(BLOCK* b);  // 0x10ba1790
void __fastcall MscSWSaveRestoreLoc(FUNC* f, SHRINKLOC** saves, SHRINKLOC** restores, FBV* exitBv);  // 0x10ba19e0
TUPLE* __fastcall MscSWRestoreAtEndOfBlock(BLOCK* b, int reg);  // 0x10ba1ef0
SBV* __fastcall MscCollectUsedRegs(FUNC* f, int* flag);  // 0x10ba2030
void __fastcall MscRecordInterProcRegInfo(FUNC* f);  // 0x10ba2290
int __fastcall MscCheckNoReturnBlock(BLOCK* b);  // 0x10ba24f0
void __fastcall MscRemoveAcyclicScopeEntryKills(FUNC* f);  // 0x10ba2540
void __fastcall MscProcessPragstat(TUPLE* p);  // 0x10ba26b0
char* __fastcall default_lib(void);  // 0x10ba2860
void __fastcall MscSwapSsrToBeAllocatedSegs(SSR* a, SSR* b);  // 0x10ba28e0
void __fastcall MscRemoveSsrFromToBeAllocated(SSR* ssr);  // 0x10ba2910
void __fastcall MscAddToSegment(SSR* ssr);  // 0x10ba2970
unsigned char __fastcall MscDeleteUnrefSsr(SSR* ssr);  // 0x10ba2a40
TUPLE* __fastcall MscAllocateSegments(TUPLE* pending);  // 0x10ba2ab0
int __fastcall allocateSortedSsr(TUPLE* node, SSR* ssr);  // 0x10ba2d40
int __fastcall MscCompareSymPriority(TUPLE* a, TUPLE* b);  // 0x10ba2dc0
void __fastcall MscConvertVolatileOps(FUNC* f);  // 0x10ba2e00
int __fastcall MscMovableInRange(TUPLE* from, TUPLE* to, TUPLE* t);  // 0x10ba2f70
void __fastcall MscVolatileCleanup(FUNC* f);  // 0x10ba2fa0
void __fastcall CacheString(SYM* sym, short* text);  // 0x10ba3240
int __fastcall GetCachedString(SYM* sym, char** outStr, unsigned long* outLen);  // 0x10ba32d0
int MscMustReorderParamsForDblAlign(SYM* fn);  // 0x10ba3340
int __fastcall MscCanReorderParams(SYM* fn);  // 0x10ba3390
int MscIsDblParam(TUPLE* leaf);  // 0x10ba33c0
int __fastcall MscNumActualParameters(TUPLE* call);  // 0x10ba3410
void __fastcall MscGlobalCtorPrePass(FUNC* f);  // 0x10ba34d0
void __fastcall MscUpdateSeenDynInitializers(FUNC* f);  // 0x10ba3910
int __fastcall MscGlobalCtorOpt(FUNC* f);  // 0x10ba3980
INITIL** __fastcall MscDoInitIl(TUPLE* leaf, int count, INITIL** tail, int size);  // 0x10ba4210
void __fastcall MscAvoidStoreForwardStalls(FUNC* f);  // 0x10ba44d0
void __fastcall MscAvoidBackArcStoreForwardStall(BLOCK* hdr, unsigned idx);  // 0x10ba49c0
BTREE* __fastcall BtreeCreate(int heap, unsigned innerBits, unsigned leafBits);  // 0x10ba4a70
void __fastcall BtreeAdd(unsigned key, int value, BTREE* b);  // 0x10ba4ad0
int* __fastcall BtreeFindHelp(unsigned key, BTREE* b);  // 0x10ba4bd0
void __fastcall BtreeWalkHelp(BTREE* b, unsigned* node, int level, void (*cb)(void));  // 0x10ba4c10
int __fastcall BtreeForeach(unsigned reset, BTREE* b);  // 0x10ba4c80
int __fastcall SsrTreeFindTreeInTree(SSRTREE* a, SSRTREE* b);  // 0x10ba4e10
int __fastcall SsrTreeFindAddTreeInTreeBv(SSRTREE* tree, SBV* bv);  // 0x10ba4f20
void __fastcall MscFixGotoLinenumber(FUNC* f);  // 0x10ba5260
void __fastcall MscStoreMnUnmRatio(void);  // 0x10ba5310
void __fastcall MscUpdateMnUnmRatio(FUNC* f);  // 0x10ba5420

// ---- mod.obj
void __fastcall ModRepointILPtrs(unsigned long base);  // 0x10ba5470
ILMAP* __fastcall ModGetILMap(ILMAP* map, FILEMAPLIST* file, OBJMAPLIST* obj, int kind);  // 0x10ba5510
MODULE* __fastcall ModNew(unsigned short* name, int fromLtcg);  // 0x10ba55f0
void __fastcall ModSaveLtcgModule(void);  // 0x10ba56f0
void __fastcall ModSetModuleFlags(MODULE* m);  // 0x10ba5730
SSR* __fastcall ModPutSsr(SSR* s);  // 0x10ba5aa0
SSRMAP* __fastcall ModNewMap(SSR* s, unsigned long key);  // 0x10ba5b30
SSR* __fastcall ModPutL2Ssr(SSR* s);  // 0x10ba5b80
void __fastcall ModFormatSsrTypeInfo(unsigned short* buf, unsigned int n, SSR* s);  // 0x10ba5c10
SSR* __fastcall ModFindL2Ssr(SSR* s, unsigned long hash, int flag);  // 0x10ba5ff0
int __fastcall ModDontMergeSymbol(SSR* s);  // 0x10ba6630
int __fastcall ModSymbolsNotCompatible(SSR* a, SSR* b);  // 0x10ba66f0
int __fastcall ModKeepNewRef(SSR* a, SSR* b);  // 0x10ba6880
int __fastcall ModKeepNewDef(SSR* a, SSR* b);  // 0x10ba68c0
SSR* __fastcall ModFindL2GlobDefSymByName(char* name);  // 0x10ba6940
SSR* __fastcall ModReplaceL2Ssr(SSR* old, SSR* nw, int flag);  // 0x10ba69f0
int __fastcall ModRevertReplacedSymbol(SSR* s);  // 0x10ba6be0
SSR* __fastcall ModGetReplacedSymbol(SSR* s);  // 0x10ba6d30
void __fastcall ModDeleteSsrInNameSymtab(SSR* s);  // 0x10ba6dd0
void __fastcall ModAddSsrInNameSymtab(SSR* s, unsigned long hash);  // 0x10ba6e20
void __fastcall ModResetReplacedSymtab(void);  // 0x10ba6e80
void __fastcall ModDeleteSsrInL2Symtab(SSR* s);  // 0x10ba6f10
void __fastcall ModMergeL2Ssr(SSR* dst, SSR* src);  // 0x10ba6f90
SSR* __fastcall ModSymLook(unsigned long key, MODULE* m);  // 0x10ba7080
unsigned long __fastcall ModGetL2KeyFromL1Key(unsigned long key, MODULE* m);  // 0x10ba7110
unsigned long __fastcall ModGetL1KeyFromL2Key(unsigned long key);  // 0x10ba7160
SSR* __fastcall ModL2SymLook(unsigned long key);  // 0x10ba71b0
void __fastcall ModWalkL2SymsWithContext(void (__fastcall* fn)(void*, SSR*), void* ctx);  // 0x10ba71e0
int __fastcall ModRemoveFromToBeEmitted(SSR* s);  // 0x10ba7230
unsigned long __fastcall ModHashFileName(unsigned short* name);  // 0x10ba7290
unsigned long __fastcall ModHashName(char const* name);  // 0x10ba72d0
ILMAP* __fastcall ModGetPchData(MODULE* m);  // 0x10ba7310
int __fastcall ModPchMatches(PCHFILELIST* p, unsigned char* id);  // 0x10ba7370
void __fastcall ModPchAdjustPath(PCHFILELIST* p);  // 0x10ba7430
ILMAP* __fastcall ModMapPch(PCHFILELIST* p);  // 0x10ba7550
void __fastcall ModOpenPch(unsigned short* name, char* id);  // 0x10ba75b0
void __fastcall ModCheckPchTimestamp(MODULE* m);  // 0x10ba7790
unsigned long __fastcall ModEnumerateExternalFilenames(unsigned short* buf, unsigned int size);  // 0x10ba78e0
void __fastcall ModReleasePchs(void);  // 0x10ba7ac0
void __fastcall ModTransitiveReferenceClosure(void);  // 0x10ba7bf0
void __fastcall ModCheckReplacedSymtabReferences(SSR* s, unsigned short n);  // 0x10ba7d50
void __fastcall ModMarkExtEntryReferenced(SSR* s, int x);  // 0x10ba7e50
int __fastcall ModUpdateSsrFromCall(SSR* a, SSR* b);  // 0x10ba7f80
void __fastcall ModMarkSubsidiariesAsReferenced(SSR* s);  // 0x10ba80f0
int __fastcall ModMarkSymAsReferenced(SSR* s, int x);  // 0x10ba81e0
void __fastcall ModMarkWeakEntryReferenced(SSR* s, int doRefs);  // 0x10ba8320
void __fastcall ModMarkSymKeyListAsReferenced(SSRREFN* list);  // 0x10ba83b0
void __fastcall ModRemoveFromEeList(SSR_FUNC* f);  // 0x10ba8530
void __fastcall ModResetSsrList(void);  // 0x10ba8580
void __fastcall ModAddToSsrList(SSR* s);  // 0x10ba8630
void __fastcall ModRemoveFromSsrList(SSR* s);  // 0x10ba8690
SSR* __fastcall ModForeachSsr(MODULE* m);  // 0x10ba86d0
void __fastcall ModPatchSegmentName(SSR* s);  // 0x10ba8810
void __fastcall ModAddNotReadyList(SSR* s);  // 0x10ba8880
void __fastcall ModProcessNotReadyList(void);  // 0x10ba88c0
void __fastcall ModAddCorSig(SSR* s);  // 0x10ba8920
void __fastcall ModAddCorSigToMod(SSR* s, void* sigA, void* sigB, MODULE* m);  // 0x10ba8980
void* __fastcall ModGetCorSig(SSR* s, int flag);  // 0x10ba8a40
void* __fastcall ModGetCorSigInTable(SSR* s, int flag, MODULE* m);  // 0x10ba8ac0

// ---- msil.obj
TUPLE* MSILLoweredBranch(unsigned long op, TUPLE* operand, TUPLE* where, unsigned int base, LABELOFFSETLIST* labels);
    // 0x10c8dc30
TUPLE* MSILLoweredCall(unsigned long op, CILMETASCOPE* scope, TUPLE* operand, TUPLE* where, FUNC* f);
    // 0x10c8dc90
TUPLE* MSILLoweredLoadStoreAddr(unsigned long op, TUPLE* operand, TUPLE* where);  // 0x10c8deb0
TUPLE* MSILLoweredSwitch(TUPLE* cases, TUPLE* where, FUNC* f, unsigned int base, LABELOFFSETLIST* labels);
    // 0x10c8df10
void MSILBytesToTuples(CILMETASCOPE* scope, FUNC* f, unsigned char* code, unsigned int len, unsigned long nEh, struct tagCOMEHMARKER* ehm, struct COMLINEINFO* lines, unsigned int nLines);
    // 0x10c8e200
LABELOFFSETLIST* MSILBuildLabelOffsetList(CILMETASCOPE* scope, FUNC* f, unsigned char* code, unsigned int len);
    // 0x10c906c0
LABELOFFSETLIST* MSILAddLabelOffset(LABELOFFSETLIST* list, unsigned int offset, FUNC* f);  // 0x10c90920
void MSILFixMkRefAny(FUNC* f);  // 0x10c90a00
TUPLE* MSILBinaryOp(TUPLE* stack, unsigned long op, TUPLE* where, int isUnsigned, int ovf);  // 0x10c90ca0
TUPLE* MSILCondBranch(TUPLE* stack, unsigned char cc, TUPLE* operand, TUPLE* where, unsigned int base, LABELOFFSETLIST* labels, TARGETFIXUPLIST** fix, int isUnsigned);
    // 0x10c90dc0
void MSILBranch(TUPLE* operand, TUPLE* where, unsigned int base, LABELOFFSETLIST* labels);  // 0x10c90f30
TUPLE* MSILBoolBranch(TUPLE* stack, unsigned char cc, TUPLE* operand, TUPLE* where, unsigned int base, LABELOFFSETLIST* labels, TARGETFIXUPLIST** fix);
    // 0x10c90f90
TUPLE* MSILHandleNonEmptyStack(TUPLE* stack, unsigned int target, TARGETFIXUPLIST** fixes, TUPLE* where);
    // 0x10c91090
TUPLE* MSILCopyStack(TUPLE* stack);  // 0x10c913a0
TUPLE* MSILCmp(TUPLE* stack, unsigned char cc, TUPLE* where, int isUnsigned, FUNC* f);  // 0x10c913e0
TUPLE* MSILCall(CILMETASCOPE* scope, TUPLE* stack, TUPLE* operand, TUPLE* where, int isCalli, int a6, int first, FUNC* f, int vcall);
    // 0x10c91820
TUPLE* MSILConv(TUPLE* stack, unsigned short ty, TUPLE* where, int ovf, int isUnsigned, FUNC* f);  // 0x10c91c10
TUPLE* MSILCkfinite(TUPLE* stack, TUPLE* where);  // 0x10c91d20
TUPLE* MSILLoadSym(TUPLE* leaf, TUPLE* stack, TUPLE* where);  // 0x10c91d90
TUPLE* MSILAddrToIndir(TUPLE* addr, unsigned short ty, unsigned char* align, int* isVolatile, TUPLE* where);
    // 0x10c91e40
TUPLE* MSILLengthenOpr(TUPLE* v, TUPLE* where);  // 0x10c91f00
TUPLE* MSILUnaryOp(TUPLE* stack, unsigned long op, TUPLE* where, int unused1, int unused2);  // 0x10c91f40
TUPLE* MSILReturn(TUPLE* stack, TUPLE* where, FUNC* f);  // 0x10c91fe0
TUPLE* MSILShift(TUPLE* stack, unsigned long op, TUPLE* where, int isUnsigned);  // 0x10c92060
TUPLE* MSILStoreSym(TUPLE* leaf, TUPLE* stack, TUPLE* where);  // 0x10c92110
TUPLE* MSILStoreIndir(TUPLE* stack, unsigned short ty, TUPLE* where, unsigned char* align, int* isVolatile, int vol);
    // 0x10c92220
TUPLE* MSILPop(TUPLE* stack, TUPLE* where);  // 0x10c92320
TUPLE* MSILSwitch(TUPLE* where, TUPLE* cases, TUPLE* stack, FUNC* f, unsigned int base, LABELOFFSETLIST* labels);
    // 0x10c923c0
TUPLE* MSILNewArr(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c925b0
TUPLE* MSILNewObj(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where, FUNC* f);  // 0x10c926f0
TUPLE* MSILLoadStr(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c927f0
TUPLE* MSILLoadToken(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c92950
TUPLE* MSILLoadVirtFunc(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c92aa0
TUPLE* MSILLoadElem(TUPLE* stack, unsigned short ty, TUPLE* where, int vol);  // 0x10c92be0
TUPLE* MSILGenArrayElemAddress(TUPLE* arr, TUPLE* idx, TUPLE* extra, TUPLE* where);  // 0x10c92d40
TUPLE* MSILLoadField(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c92ea0
TUPLE* MSILLoadStaticField(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack);  // 0x10c93050
TUPLE* MSILGenFieldAddress(CILMETASCOPE* scope, TUPLE* operand, TUPLE* obj, TUPLE* where, int isLoad);
    // 0x10c93170
TUPLE* MSILStoreElem(TUPLE* stack, unsigned short ty, TUPLE* where, int vol);  // 0x10c932f0
TUPLE* MSILStoreField(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c93430
TUPLE* MSILStoreStaticField(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c93550
TUPLE* MSILCpblk(TUPLE* stack, TUPLE* where, unsigned char* align, int* isVolatile);  // 0x10c936b0
TUPLE* MSILDup(TUPLE* stack);  // 0x10c93980
TUPLE* MSILInitblk(TUPLE* stack, TUPLE* where, unsigned char* align, int* isVolatile);  // 0x10c93a30
TUPLE* MSILLoadNull(TUPLE* stack);  // 0x10c93c40
TUPLE* MSILLocAlloc(TUPLE* stack, TUPLE* where);  // 0x10c93c90
TUPLE* MSILBox(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c93e00
TUPLE* MSILUnbox(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c93f60
TUPLE* MSILCast(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c94090
TUPLE* MSILCpObj(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c941c0
TUPLE* MSILStoreObj(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c94310
TUPLE* MSILIsInst(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c94490
TUPLE* MSILLoadLen(TUPLE* stack, TUPLE* where);  // 0x10c945d0
TUPLE* MSILLoadObj(CILMETASCOPE* scope, TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c94750
TUPLE* MSILMakeRefAny(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c948a0
TUPLE* MSILRefAnyType(TUPLE* stack, TUPLE* where);  // 0x10c949d0
TUPLE* MSILRefAnyVal(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c94b40
TUPLE* MSILSizeof(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c94c70
TUPLE* MSILArglist(TUPLE* stack, TUPLE* where);  // 0x10c94de0
TUPLE* MSILInitObj(TUPLE* operand, TUPLE* stack, TUPLE* where);  // 0x10c94eb0
TUPLE* MSILExceptSrc(TUPLE* stack, unsigned long op, TUPLE* where);  // 0x10c95030
TUPLE* MSILUntangleExprs(TUPLE* stack, TUPLE* where);  // 0x10c95090
void MSILByteCodesPrePass(CILMETASCOPE* scope, unsigned char* code, unsigned int len);  // 0x10c95230
TUPLE* __fastcall MSILReadLocNum(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c952e0
TUPLE* __fastcall MSILReadLocNum_S(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95340
TUPLE* __fastcall MSILGenLocNum0(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c953a0
TUPLE* __fastcall MSILGenLocNum1(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c953f0
TUPLE* __fastcall MSILGenLocNum2(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95440
TUPLE* __fastcall MSILGenLocNum3(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95490
TUPLE* __fastcall MSILReadArgNum(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c954e0
TUPLE* __fastcall MSILReadArgNum_S(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95540
TUPLE* __fastcall MSILGenArgNum0(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c955a0
TUPLE* __fastcall MSILGenArgNum1(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c955f0
TUPLE* __fastcall MSILGenArgNum2(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95640
TUPLE* __fastcall MSILGenArgNum3(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95690
TUPLE* __fastcall MSILReadI1(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c956e0
TUPLE* __fastcall MSILReadI4(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95750
TUPLE* __fastcall MSILReadI8(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c957c0
TUPLE* __fastcall MSILReadU1(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95830
TUPLE* __fastcall MSILReadU2(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c958a0
void __fastcall MSILReadU4(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95910
void __fastcall MSILReadR4(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95960
void __fastcall MSILReadR8(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c959e0
TUPLE* __fastcall MSILReadToken(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95a70
TUPLE* __fastcall MSILMakeSymTupleFromToken(CILMETASCOPE* scope, unsigned token);  // 0x10c95af0
SSR* __fastcall MSILMakeTokenSym(CILMETASCOPE* scope, unsigned token, int isMethod);  // 0x10c95b60
TUPLE* __fastcall MSILReadRVA(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95df0
void __fastcall MSILAddRVA(unsigned long rva, int token);  // 0x10c95e50
TUPLE* __fastcall MSILReadSwitch(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95ec0
TUPLE* __fastcall MSILGenConstM1(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95f40
TUPLE* __fastcall MSILGenConst0(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95f80
TUPLE* __fastcall MSILGenConst1(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c95fd0
TUPLE* __fastcall MSILGenConst2(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c96020
TUPLE* __fastcall MSILGenConst3(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c96070
TUPLE* __fastcall MSILGenConst4(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c960c0
TUPLE* __fastcall MSILGenConst5(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c96110
TUPLE* __fastcall MSILGenConst6(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c96160
TUPLE* __fastcall MSILGenConst7(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c961b0
TUPLE* __fastcall MSILGenConst8(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c96200
TUPLE* __fastcall MSILReadAnnPhi(CILMETASCOPE* scope, unsigned char** pp, unsigned* remaining);  // 0x10c96250
void __fastcall MSILInit(struct tagMOD* mod, unsigned short* path, struct tagSYMBOL** firstEntry, unsigned short flags);
    // 0x10c96270
void __fastcall MsilMapNTHeader32To64(struct _IMAGE_NT_HEADERS* from, struct _IMAGE_NT_HEADERS64* to);
    // 0x10c96750
void __fastcall MSILCreateSymbolName(char* const buf, unsigned long cap, char* typeName, char* name, unsigned char const* sig, unsigned long sigLen);
    // 0x10c96860
void MSILCreateNameFromSig(char* const out, unsigned long cap, unsigned char const* sig, unsigned long sigLen);
    // 0x10c96930
void MSILCreateSsrExtEntry(char* typeName, char* name, unsigned int flags, unsigned int sigType, unsigned int nargs, struct tagCORSIG* sig, int sigRet, unsigned long rva, void* meta, int bodySize, char callconv, unsigned char const* sigBytes, unsigned long sigLen);
    // 0x10c96a00
void MSILCreateGlobalVars(struct tagMOD* mod);  // 0x10c96bd0
FUNC* MSILReadProc(struct tagMOD* mod, struct tagSYMBOL* entry);  // 0x10c97260
void MSILReorderEh(FUNC* f);  // 0x10c98180
unsigned int MSILBuildLocalSyms(FUNC* f, unsigned int* names, unsigned int* sizes, struct tagCORSIG** sigs, int size0, int count, char** nameTab);
    // 0x10c98260
void MSILInitRvaMapElem(CILMETASCOPE* scope);  // 0x10c984c0
struct RVAMapStruct* MSILGetRvaMapElem(unsigned long rva);  // 0x10c98560
int MSILRvaToSection(struct _IMAGE_SECTION_HEADER* sect, struct _IMAGE_NT_HEADERS64* nt, void* unused, unsigned long rva, struct _IMAGE_SECTION_HEADER** out);
    // 0x10c985b0
void* MSILRvaToVa(CILMETASCOPE* scope, unsigned long rva);  // 0x10c985f0
void MSILLower(FUNC* f);  // 0x10c98620

// ---- mulshift.obj
unsigned int __fastcall MsEstimateShiftCost(int n);  // 0x10ba8b10
unsigned int __fastcall MsEstimateLeaCost(MulOp op, int flag);  // 0x10ba8b50
MulOp __fastcall MsFindEquivLeaOpcode(int mult, int unused);  // 0x10ba8bd0
unsigned int __fastcall MsEstimateOpcodeCost(MulOp op, int shift);  // 0x10ba8c10
void __fastcall MsCreateRealCopy(TUPLE** pp, TUPLE** out, int unused);  // 0x10ba8d10
void __fastcall MsEmitShift(int n, int base, TUPLE** pp, TUPLE* t);  // 0x10ba8e40
int __fastcall MsFindMultiple(MulOp lea);  // 0x10ba8ee0
MulOp __fastcall MsFindLea(int mult);  // 0x10ba8f30
int __fastcall MsEmitCode(msnode* n, TUPLE** pp, TUPLE* t);  // 0x10ba8f80
void __fastcall MsTryOption(int n, msnode* node, MulOp op, int unused);  // 0x10ba9200
msnode* __fastcall MsFindSequence(int n, unsigned budget);  // 0x10ba9250
int __fastcall MsGenMulShift(TUPLE* t);  // 0x10ba9550
int __fastcall MsMakeOdd(int v, int* shift);  // 0x10ba9730
msnode** __fastcall MsInit(void);  // 0x10ba9750
msnode* __fastcall MsLookup(msnode** table, int key);  // 0x10ba9a60
int __fastcall MsIntDivide(TUPLE* t);  // 0x10ba9ad0
TUPLE* __fastcall MsCreateMulHi(unsigned short ty, TUPLE* dst, TUPLE* a, TUPLE* b, TUPLE* where);  // 0x10ba9b30
void __fastcall MsSignedDivide(TUPLE* t);  // 0x10ba9ba0
smag* __fastcall MsGetSignedMagic(long d);  // 0x10baa000
void __fastcall MsUnsignedDivide(TUPLE* t);  // 0x10baa0d0
umag* __fastcall MsGetUnsignedMagic(unsigned long d);  // 0x10baa4a0
int __fastcall MsIntConsiderMul(TUPLE* t);  // 0x10baa640
int __fastcall MsOpmul(TUPLE* t);  // 0x10baa6d0
void __fastcall Mul2Shift(FUNC* f);  // 0x10baa730

// ---- omp.obj
int __fastcall OmpTransform(FUNC* f);  // 0x10baa7b0
TUPLE* __fastcall OmpDoParallel(FUNC* f, TUPLE* t);  // 0x10baa990
TUPLE* __fastcall OmpDoLoop(TUPLE* t);  // 0x10bab2d0
void __fastcall OmpStaticScheduleNoChunkSize(SYM* iv, void* p1, void* p2, unsigned char dir, TUPLE* p4, TUPLE* p5, TUPLE* p6, TUPLE* p7, BLKNEST* p8, TUPLE* p9, SYM* p10, SYM* p11, SYM* p12, int size, int cvt);
    // 0x10baba90
void __fastcall OmpStaticScheduleChunkSizeOne(SYM* chunk, void* p1, TUPLE* p3, TUPLE* p4, TUPLE* p5, TUPLE* p6, BLKNEST* p7, TUPLE* p8, SYM* p9, SYM* p10, SYM* p11, SYM* p12, int size, int cvt);
    // 0x10babf20
void __fastcall OmpStaticSchedule(SYM* iv, void* p1, void* p2, unsigned char dir, TUPLE* p4, TUPLE* p5, TUPLE* p6, TUPLE* p7, BLKNEST* p8, TUPLE* p9, SYM* p10, SYM* p11, SYM* p12, SYM* p13, int chunkLo, int chunkHi, int size, int cvt);
    // 0x10bac490
void __fastcall OmpDynamicSchedule(unsigned flags, void* p1, unsigned char dir, TUPLE* p3, TUPLE* p4, TUPLE* p5, TUPLE* p6, TUPLE* p7, BLKNEST* p8, TUPLE* p9, SYM* p10, SYM* p11, SYM* p12, SYM* p13, SYM* chunkSym, int chunkLo, int chunkHi, int size, int cvt);
    // 0x10bace80
TUPLE* __fastcall OmpMakeInnerLoopAssume(unsigned char dir, SYM* lb, SYM* ub);  // 0x10bad520
TUPLE* __fastcall OmpDoOrdered(TUPLE* t);  // 0x10bad680
TUPLE* __fastcall OmpDoSections(TUPLE* t);  // 0x10bad6f0
TUPLE* __fastcall OmpDoSingle(TUPLE* t);  // 0x10badbd0
TUPLE* __fastcall OmpDoCopyIn(TUPLE* t, TUPLE* par);  // 0x10bae2e0
void __fastcall OmpReductionDeadAssign(TUPLE* t, TUPLE* where);  // 0x10bae600
TUPLE* __fastcall OmpDoReduction(TUPLE* t);  // 0x10bae6a0
TUPLE* __fastcall OmpDoCritical(TUPLE* t);  // 0x10bae7a0
TUPLE* __fastcall OmpDoMaster(TUPLE* t);  // 0x10bae8c0
TUPLE* __fastcall OmpDoAtomic(TUPLE* t);  // 0x10baea40
TUPLE* __fastcall OmpDoFlush(TUPLE* t);  // 0x10baeb00
TUPLE* __fastcall OmpDoBarrier(TUPLE* t);  // 0x10baf080
TUPLE* __fastcall OmpMakeHelperCall(enum OMPHELPER_ENUM id, TUPINSERTFN insert, TUPLE* where);  // 0x10baf0c0
SSR* __fastcall OmpLibHelper(enum OMPHELPER_ENUM id);  // 0x10baf190
void __fastcall OmpGetLibHelperMetadata(SSR* ssr, enum OMPHELPER_ENUM id, unsigned long token, void* sig);
    // 0x10baf200
SSR* __fastcall OmpGetCallSymbolInfo(enum OMPHELPER_ENUM id);  // 0x10baf2e0
void __fastcall OmpAddSymArg(TUPLE* call, SYM* s);  // 0x10baf3d0
void __fastcall OmpAddSymAddrArg(TUPLE* call, SYM* s);  // 0x10baf480
void __fastcall OmpAddIntConstArg(TUPLE* call, unsigned short ty, __int64 v);  // 0x10baf550

// ---- oograph.obj
void __fastcall ooBuildInheritanceGraph(MODULE* m);  // 0x10c047d0
int __fastcall ooIsAncestorToken(OOHASH* h, unsigned a, unsigned b);  // 0x10c04a70
int __fastcall ooTypeHasCCtor(OOHASH* h, unsigned tok);  // 0x10c04af0
int __fastcall ooTypeHasShortcut(OOHASH* h, unsigned tok, unsigned* etype);  // 0x10c04b30
int __fastcall ooTypeMightRemote(OOHASH* h, unsigned tok);  // 0x10c04b90
int __fastcall ooTypeIsVoid(OOHASH* h, unsigned tok);  // 0x10c04bd0
int __fastcall ooTypeIsValueType(OOHASH* h, unsigned tok);  // 0x10c04c30
long __fastcall ooParentFromTypeSpec(IMDI* imd, unsigned token, unsigned long* flagsOut, unsigned* parent);
    // 0x10c04fa0
OOHASH* __fastcall ooCreateGraph(void);  // 0x10c05450
OONODE* __fastcall ooAddType(OOHASH* h, unsigned token);  // 0x10c055a0

// ---- opeq.obj
void __fastcall Opeq(FUNC* f);  // 0x10c715f0
void __fastcall opeq_tuple(TUPLE* t);  // 0x10c71660
int __fastcall deep_opeq(TUPLE* x, int flag);  // 0x10c71950
int __fastcall opeq_tryToCreateOpeq(TUPLE* def, TUPLE* t);  // 0x10c71ac0
void __fastcall opeq_xform(TUPLE* t, TUPLE* def, TUPLE* a, TUPLE* b);  // 0x10c71b90
__int64 __fastcall nop_val(TUPLE* t);  // 0x10c71c70
TUPLE* __fastcall nop_const(TUPLE* t);  // 0x10c71cc0
TUPLE* __fastcall opeq_optimize(TUPLE* t);  // 0x10c71d10

// ---- optdbg.obj
void __fastcall Array_Operand_64_Append(ARR_OPERAND_64* self, const Operand* v);
void __fastcall Array_U32_16_Append(ARR_U32_16* self, const u32* v);
void __fastcall Array_U32_256_Append(ARR_U32_256* self, const u32* v);
void __fastcall Array_U32_64_Append(ARR_U32_64* self, const u32* v);
void __fastcall Array_U8_4096_Append(ARR4K* self, const u8* v);
void __fastcall BitSet_SetSize(BITSET* self, unsigned nbits);
void __fastcall CControlBlock_AddPredecessor(CControlBlock* self, CControlBlock* pred);
CControlBlock* __fastcall CControlBlock_CControlBlock(CControlBlock* self, unsigned id, TUPLE* first, TUPLE* last, ISymIdCallback* cb);
void __fastcall CControlBlock_ComputeOutgoingDefns(CControlBlock* self);
void __fastcall CControlBlock_GenerateGenKillSets(CControlBlock* self);
unsigned char __fastcall CControlBlock_PropagateReachingDefinitions(CControlBlock* self);
unsigned char __fastcall CControlBlock_UpdateLiveSetsFromSuccessors(CControlBlock* self);
void __fastcall CControlGraph_AnalyzeLiveVars(CControlGraph* self);
void __fastcall CControlGraph_BreadthFirstSearch_ProcessBlockForReachingDefs(CControlGraph* self, unsigned char* changed);
CControlGraph* __fastcall CControlGraph_CControlGraph(CControlGraph* self, FUNC* f, ISymIdCallback* cb);
void __fastcall CControlGraph_DepthFirstSearch_ProcessBlockForLiveVars(CControlGraph* self, unsigned char* changed);
void __fastcall CControlGraph_FreeExistingFlowGraph(CControlGraph* self);
unsigned char __fastcall CControlGraph_GetOffsetForInstruction(CControlGraph* self, TUPLE* t, SYMBOL** sym, unsigned* off);
void __fastcall CControlGraph_Init(CControlGraph* self);
void __fastcall CControlGraph_InitLiveVarAnalysis(CControlGraph* self);
void __fastcall CControlGraph_ProcessFunc(CControlGraph* self, ILivenessCallback* cb);
void __fastcall CControlGraph_SetBlockOffsets(CControlGraph* self);
CDbgInfoGenerator* __fastcall CDbgInfoGenerator_CDbgInfoGenerator(CDbgInfoGenerator* self, FUNC* f, DBGSYMS* out);
void __fastcall CDbgInfoGenerator_GenerateDefRange2Sym(CDbgInfoGenerator* self, unsigned count, unsigned symid, CVRANGE10* ranges, unsigned strId, SYMBOL* sym);
void __fastcall CDbgInfoGenerator_GenerateDefRangeSym(CDbgInfoGenerator* self, unsigned symid, CV_lvar_addr_range range, unsigned strId, SYMBOL* sym);
void __fastcall CDbgInfoGenerator_GenerateLiveInstance(CDbgInfoGenerator* self, const CControlBlock* b, const Operand* op, TUPLE* t1, TUPLE* t2);
void __fastcall CDbgInfoGenerator_GenerateLocalSym(CDbgInfoGenerator* self, unsigned symid, unsigned type, unsigned flags, unsigned parentId, unsigned off, const char* name);
void __fastcall CDbgInfoGenerator_GenerateProcSym(CDbgInfoGenerator* self);
void __fastcall CDbgInfoGenerator_GenerateSDefRangeSyms(CDbgInfoGenerator* self);
void __fastcall CDbgInfoGenerator_GenerateSLocalSyms(CDbgInfoGenerator* self);
CDbgSymbol* __fastcall CDbgInfoGenerator_GetDbgSymbolForSymid(CDbgInfoGenerator* self, unsigned symid);
unsigned char __fastcall CDbgInfoGenerator_GetProgramStringForDefn(CDbgInfoGenerator* self, TUPLE* leaf, STR256* s);
void __fastcall CDbgInfoGenerator_ProcessBlockEnd(ILivenessCallback* cbp, unsigned dummy, const CControlBlock* b, const SymSet* live);
void __fastcall CDbgInfoGenerator_ProcessBlockStart(ILivenessCallback* cbp, unsigned dummy, const CControlBlock* b, const SymSet* live);
void __fastcall CDbgInfoGenerator_ProcessLiveVars(ILivenessCallback* cbp, const CControlBlock* b, TUPLE* t, const ARR_OPERAND_64* defs, const ARR_OPERAND_64* uses, const SymSet* live);
void __fastcall CDbgSymbol_AddLiveRanges(CDbgSymbol* self, unsigned strId, SYMBOL* sym, unsigned start, unsigned end);
CDbgSymbol* __fastcall CDbgSymbol_CDbgSymbol(CDbgSymbol* self, unsigned symid, const char* name, unsigned type, unsigned flags, CDbgSymbol* parent, unsigned offset);
void __fastcall CSymIdCallbackDefault_GetDefsAndUsesForInstruction(ISymIdCallback* self, TUPLE* t, ARR_OPERAND_64* defs, ARR_OPERAND_64* uses);
void __fastcall CSymIdCallbackDefault_GetOperandsFromTuple(CSymIdCallbackDefault* self, TUPLE* t, ARR_OPERAND_64* out);
void __fastcall DebugSOptimizedCodeSymbols_db_entry(DBGSYMS* self, FUNC* f);
void __fastcall FSA_TUP4096_FixedSizeArray(FSA_TUP4096* h, unsigned n, int zero);
void __fastcall HA_DEF_Add(HA_DEF* h, const DEFPAIR* p, unsigned* idx);
void __fastcall HA_DEF_ExtendTable(HA_DEF* h, unsigned newn);
unsigned char __fastcall HA_DEF_Find(HA_DEF* h, const DEFPAIR* key, DEFPAIR* out, unsigned* idx);
void __fastcall HA_DEF_FixedSizeArray(HA_DEF* h, unsigned nrows, int zero);
void __fastcall HA_INSTR_Add(HA_INSTR* h, const INSTRPAIR* p, unsigned* idx);
void __fastcall HA_INSTR_ExtendTable(HA_INSTR* h, unsigned newn);
unsigned char __fastcall HA_INSTR_Find(HA_INSTR* h, const INSTRPAIR* key, INSTRPAIR* out, unsigned* idx);
void __fastcall HA_INSTR_FixedSizeArray(HA_INSTR* h, unsigned nrows, int zero);
void __fastcall HA_LI_Add(HA_LI* h, const LiveInstance* inst, unsigned* idx);
void __fastcall HA_LI_ExtendTable(HA_LI* h, unsigned newn);
unsigned char __fastcall HA_LI_Find(HA_LI* h, const LiveInstance* key, unsigned* idx);
void __fastcall HA_LI_FixedSizeArray(HA_LI* h, unsigned nrows, int zero);
void __fastcall HA_SYM_Add(HA_SYM* h, const SYMPAIR* p, unsigned* idx);
void __fastcall HA_SYM_ExtendTable(HA_SYM* h, unsigned newn);
unsigned char __fastcall HA_SYM_Find(HA_SYM* h, const SYMPAIR* key, SYMPAIR* out, unsigned* idx);
void __fastcall HA_SYM_FixedSizeArray(HA_SYM* h, unsigned nrows, int zero);
void __fastcall HA_TUP_Add(HA_TUP* h, const TUPPAIR* p, unsigned* idx);
void __fastcall HA_TUP_ExtendTable(HA_TUP* h, unsigned newn);
unsigned char __fastcall HA_TUP_Find(HA_TUP* h, const TUPPAIR* key, TUPPAIR* out, unsigned* idx);
void __fastcall HA_TUP_FixedSizeArray(HA_TUP* h, unsigned nrows, int zero);
void __fastcall MapBuckets_Add(HA_TUP* self, TUPLE* const* key, const u32* value);
void __fastcall Queue_U32_Grow(QUEUE_U32* self);
int __cdecl SortedArray_LiveRange_Compare(const void* a, const void* b);
STRTAB0* __fastcall StringTable_StringTable(STRTAB0* self);
void __fastcall String_Append(STR256* self, const char* s);
void __fastcall SymSet_Add(SymSet* self, unsigned id);
void __fastcall SymSet_CompressRgSymIds(SymSet* self);
SymSetIterator* __fastcall SymSet_Iterator_Iterator(SymSetIterator* it, SymSet* set, unsigned start);
void __fastcall SymSet_Iterator_Next(SymSetIterator* it);
SymSet* __fastcall SymSet_MinusAssign(SymSet* self, const SymSet* rhs);
SymSet* __fastcall SymSet_MinusAssignOperands(SymSet* self, const ARR_OPERAND_64* arr);
unsigned char __fastcall SymSet_NotEqual(SymSet* self, const SymSet* rhs);
SymSet* __fastcall SymSet_OrAssign(SymSet* self, const SymSet* rhs);
void __fastcall SymSet_Reset(SymSet* self);
SymSet* __fastcall SymSet_SymSet(SymSet* self);

// ---- optimize.obj
void __fastcall OptFuncExpr(int pass, FUNC* f);  // 0x10baf600
TUPLE* __fastcall OptTreeToTuples(TUPLE* tree);  // 0x10baf850
TUPLE* __fastcall OptExpr2(TUPLE* t, int isMem);  // 0x10baf8b0
void __fastcall OptFindPureExpr(TUPLE* t);  // 0x10bafa20
TUPLE* __fastcall OptZapDummyAssign(TUPLE* leaf, TUPLE* parent);  // 0x10bafb10
int __fastcall OptEndOfPureExpr(TUPLE* t, TUPLE* leaf);  // 0x10bafce0
TUPLE* __fastcall OptPureExpr(TUPLE* t, int flag);  // 0x10bafe90
TUPLE* __fastcall OptBuildTree(TUPLE* t);  // 0x10bb0140
TUPLE* __fastcall OptTdCanonTree(TUPLE* t, TUPLE* parent);  // 0x10bb0300
TUPLE* __fastcall OptPushShortConvert(TUPLE* t, TUPLE* parent);  // 0x10bb0610
TUPLE* __fastcall OptPushLengthConvert(TUPLE* t, TUPLE* parent, int unused);  // 0x10bb09d0
TUPLE* __fastcall OptPushShortConvertWayDown(TUPLE* t, TUPLE* parent);  // 0x10bb0ba0
int __fastcall OptDistrib(TUPLE** pt, unsigned long op, TUPLE* parent);  // 0x10bb0bf0
int __fastcall OptIsLegalDistrib(TUPLE* k, TUPLE* t);  // 0x10bb0de0
TUPLE* __fastcall OptTree(TUPLE* t, TUPLE* parent);  // 0x10bb0f10
TUPLE* __fastcall OptPopFloatConvert(TUPLE* t, TUPLE* parent, TUPLE* r);  // 0x10bb1060
int __fastcall OptDoubleConstMakeSingle(TUPLE* k);  // 0x10bb12a0
void __fastcall OptPopOpr(TUPLE* parent, TUPLE* old, TUPLE* nw);  // 0x10bb1380
void __fastcall OptRemoveCvt(TUPLE* parent, TUPLE* node);  // 0x10bb13c0
void __fastcall OptRetypeOp(TUPLE* t, TY ty);  // 0x10bb1420
TUPLE* __fastcall OptPopParenConvert(TUPLE* t);  // 0x10bb1440
TUPLE* __fastcall OptPopLengthConvert(TUPLE* t, TUPLE* r, TUPLE* parent);  // 0x10bb14a0
TUPLE* __fastcall OptTryBinPopCvt(TUPLE* t, TUPLE* r, TY ty, TUPLE* parent);  // 0x10bb1760
TUPLE* __fastcall OptPopCvt(TUPLE* t, TUPLE* r, TY ty, TUPLE* parent);  // 0x10bb19a0
TUPLE* __fastcall OptCleanupHelper(TUPLE* t, TUPLE* parent, int flag);  // 0x10bb1ab0
TUPLE* __fastcall OptFoldConvert(TUPLE* t, TUPLE* parent);  // 0x10bb1c20
TUPLE* __fastcall OptLengthenShorten(TUPLE* t, TUPLE* leaf);  // 0x10bb1da0
TUPLE* __fastcall OptPopShortenConvert(TUPLE* t, TUPLE* parent);  // 0x10bb1e70
TUPLE* __fastcall OptFixup(TUPLE* t, TUPLE* parent);  // 0x10bb2120
void __fastcall OptModifyAddr(TUPLE* leaf, int size, long off);  // 0x10bb21d0
int __fastcall OptIsDataRef(TUPLE* l);  // 0x10bb2410
TUPLE* __fastcall OptShiftRightByOffset(TUPLE* t, int size);  // 0x10bb2440
TUPLE* __fastcall OptExtractUnsigned(TUPLE* t, TUPLE* parent);  // 0x10bb2530
TUPLE* __fastcall OptBitfieldStores(TUPLE* t, TUPLE** pdst);  // 0x10bb25a0
TUPLE* __fastcall OptPeeps(TUPLE* t, TUPLE* parent);  // 0x10bb29f0
TUPLE* __fastcall OptFinalPeeps(TUPLE* t, TUPLE* parent);  // 0x10bb4200
int __fastcall OptTryNeg(TUPLE* t, TUPLE* parent, int mode);  // 0x10bb45b0
int __fastcall OptShlToMul(TUPLE* t);  // 0x10bb4950
TUPLE* __fastcall OptFoldShifts(TUPLE* c, TUPLE* cp, TUPLE* t, TUPLE* parent);  // 0x10bb49d0
void __fastcall OptPushCstMask(TUPLE* t, TUPLE* c, unsigned __int64 mask);  // 0x10bb4d00
__int64 __fastcall OptLog2(unsigned __int64 x);  // 0x10bb50c0
__int64 __fastcall OptAndMask(TUPLE* t);  // 0x10bb50f0
TUPLE* __fastcall OptConstFold(TUPLE* t, TUPLE* parent);  // 0x10bb51b0
TUPLE* __fastcall OptRebuildTuples(TUPLE* t);  // 0x10bb59c0
TUPLE* __fastcall OptRebuildSrc(TUPLE* l);  // 0x10bb63b0
int __fastcall OptCmpHashVal(TUPLE* a, TUPLE* b);  // 0x10bb6490
TUPLE* __fastcall OptLeftWeightTree(TUPLE* t);  // 0x10bb64b0
unsigned __fastcall OptNodeComplexity(TUPLE* t);  // 0x10bb6670
unsigned __fastcall OptHashNode(TUPLE* t);  // 0x10bb6720
TUPLE* __fastcall OptInsertUnary(TUPLE* leaf, TUPLE* parent, TUPLE* prev);  // 0x10bb68f0
TUPLE* __fastcall OptInsertConvert(TUPLE* leaf, TUPLE* parent, TY ty);  // 0x10bb6960
TUPLE* __fastcall OptTupMakeTmpUnary(unsigned long opcode, TY ty, TUPLE* src);  // 0x10bb69e0
TUPLE* __fastcall OptLiftSrc(TUPLE* instr, TUPLE* parent);  // 0x10bb6a40
int __fastcall OptHoistOutSideEffect(TUPLE* t);  // 0x10bb6a90
int __fastcall OptIsPureTree(TUPLE* t);  // 0x10bb6c40
TUPLE* __fastcall OptDupPureTree(TUPLE* t);  // 0x10bb6d20
void __fastcall OptRenameTmpRegs(TUPLE* t);  // 0x10bb6d50
void __fastcall OptRenameLeafTmpRegs(TUPLE* l);  // 0x10bb6df0
TUPLE* __fastcall OptIdentityCst(unsigned long op, TY ty);  // 0x10bb6f00
TUPLE* __fastcall OptDegenerateCst(unsigned long op, TY ty);  // 0x10bb7080
TUPLE* __fastcall OptHasConst(TUPLE* l);  // 0x10bb70f0
int __fastcall OptIsPositive(TUPLE* t);  // 0x10bb7110
__int64 __fastcall OptAdjustLongVal(TUPLE* t, long unused);  // 0x10bb71e0
int __fastcall OptAreEqualTrees(TUPLE* a, TUPLE* b);  // 0x10bb7240
TUPLE* __fastcall OptSimpleQopPeeps(TUPLE* t, TUPLE* parent);  // 0x10bb7270
TUPLE* __fastcall OptSingleBitQop(TUPLE* t, TUPLE* parent);  // 0x10bb7380
TUPLE* __fastcall OptRotatePeep(TUPLE* t, TUPLE* parent, unsigned short intr);  // 0x10bb7730
void __fastcall OptChangeSrcType(TUPLE* l, TY ty);  // 0x10bb7ba0
void __fastcall OptChangeDstType(TUPLE* l, TY ty);  // 0x10bb7bc0

// ---- outline.obj
void __fastcall OtlPrepareOutlinePass(FUNC* f);  // 0x10bb7bf0
int __fastcall OtlEnqueueOutlinedFuncs(FUNC* f);  // 0x10bb7e40
#ifndef _WINDOWS_
SSR_FUNC* __fastcall OtlMakeOutlineEntry(SSR_FUNC* orig, int n);  // 0x10bb7f30
#endif
FUNC* __fastcall OtlMakeOutlineFunction(FUNC* cur, SSR_FUNC* newEntry, BLKNEST* blk, void* decl);  // 0x10bb8270
void __fastcall OtlSplitDebugInfo(BLKNEST* b, FUNC* nf);  // 0x10bb8510
void __fastcall OtlFinalizeFuncSplit(FUNC* cur, FUNC* nf);  // 0x10bb85d0
void __fastcall OtlCreateMetadataForOutlinee(FUNC* nf, FUNC* cur);  // 0x10bb8700
void __fastcall OtlInsertProperArgumentCasts(FUNC* nf);  // 0x10bb8860
unsigned __fastcall OtlScanTuplist(FUNC* f, FUNC* target, TUPLE* t, unsigned flags);  // 0x10bb88d0
unsigned __fastcall OtlScanFuncLeaves(FUNC* f, TUPLE* t);  // 0x10bb8d80
void* __fastcall OtlSplitSymbolTable(FUNC* cur, FUNC* nf, BLKNEST* blk, void* decl);  // 0x10bb8ec0
void __fastcall OtlSplitSymtabCallbackNew(SYMWALKDATA* d);  // 0x10bb9300
void __fastcall OtlSplitSymtabCallbackOld(SYMWALKDATA* d);  // 0x10bb9360
void __fastcall OtlSplitSharedSymbol(SYM* s, FUNC* nf, void* newTab, TUPLE* call, TUPLE** tail);  // 0x10bb9390
void __fastcall OtlCopyUnsharedSymbol(SYM* s, FUNC* from, FUNC* to, BESYMTAB* tab);  // 0x10bb9b00
void __fastcall OtlSplitSymtabCallbackRewrite(SYMWALKDATA* d);  // 0x10bb9c60
FUNC* __fastcall OtlRetrieveOutlinedProc(SSR* s);  // 0x10bb9dd0
void __fastcall OtlReallocLocals(SYM* s);  // 0x10bb9e40
void __fastcall OtlMakeVolatile(TUPLE* t, TUPLE** end);  // 0x10bb9e70

// ---- p2pragma.obj
void __fastcall read_pragma_info(PRAGNODE* n);  // 0x10bba130
int __fastcall ReadWarningInfo(short* w, int unused);  // 0x10bba400

// ---- p2symtab.obj
SSR* __fastcall SsrFindInitializerSeg(SSR* s);  // 0x10bba4c0
SSR* __fastcall putsym(SSR** table, SSR* s);  // 0x10bba520
void __fastcall SsrFixAaAddressed(SSR* s);  // 0x10bba650
void __fastcall getsym(FUNC* f);  // 0x10bba720
void __fastcall read_015(SSR* s);  // 0x10bbad30
void __fastcall CreateSsrAlignment(SSR* s);  // 0x10bbadc0
void __fastcall read_024(SSR* s, int unused);  // 0x10bbae30
SSR* __fastcall readsym(int isGlobal, int inl);  // 0x10bbaea0
void __fastcall read_gloil_header(void);  // 0x10bbbd60
void __fastcall read_comment(int kind);  // 0x10bbc0a0
unsigned long __fastcall newkey(void);  // 0x10bbc190
unsigned short* __fastcall und_namew(SSR* s, int a2);  // 0x10bbc1b0
void* __cdecl undname_getmem(unsigned int n);  // 0x10bbc560
void __cdecl undname_freemem(void* p);  // 0x10bbc570
unsigned short* __fastcall cxx_undnamew(char* name, int a2);  // 0x10bbc580
char* __fastcall cxx_undname_aux(char* name, int a2, int a3);  // 0x10bbc5b0
int __fastcall share_namestring(SSR* s, int unused);  // 0x10bbc740
char* __fastcall coff_namestring(SSR* s);  // 0x10bbc7b0
char* __fastcall list_segnamestring(SSR* s);  // 0x10bbc820
char* __fastcall list_namestring(SSR* s);  // 0x10bbc8a0
void __fastcall SsrInitializeHashLabel(FUNC* f);  // 0x10bbcc80
unsigned int __fastcall SsrLabelHashPut(char const* name);  // 0x10bbcf20
char* __fastcall symnames(SSR* s, char* name, int pool);  // 0x10bbcf60
SSR* __fastcall add_import(SSR* s);  // 0x10bbd190
SSR* __fastcall get_nonimport(SSR* s);  // 0x10bbd2f0
SSR* __fastcall get_import(SSR* s);  // 0x10bbd330
SSR* __fastcall remove_import(SSR* s);  // 0x10bbd360
SSR* __fastcall symadd(SSR* s, int local);  // 0x10bbd3a0
void __fastcall symmove(SSR* s, SSR** from, SSR** to);  // 0x10bbd410
int __fastcall ssr_sizeof(enum tagSSR_TYPE cls);  // 0x10bbd450
int __fastcall SsrFree(SSR* s);  // 0x10bbd520
void __fastcall SsrSetAlignment(SSR* s);  // 0x10bbd7b0
void __fastcall SsrAlignParam(SSR* s);  // 0x10bbd800
int __fastcall SsrMapSectionAttributes(SSR* seg, char** pname, unsigned long* pflags);  // 0x10bbd8c0
void __fastcall SsrBasemap(SSR* s);  // 0x10bbdab0
void __fastcall SsrSegmap(SSR* s);  // 0x10bbdb30
SSR* __fastcall newsym(enum tagSSR_TYPE cls, enum tagMEMPOOL pool, int notC2);  // 0x10bbde50
SSR* __fastcall dupsym(SSR* s, enum tagMEMPOOL pool);  // 0x10bbdef0
SSR* __fastcall symlookglobal(unsigned long key, MODULE* mod);  // 0x10bbe110
SSR* __fastcall symlooklocal(unsigned long key, unsigned long unused, MODULE* mod);  // 0x10bbe170
SSR* __fastcall symlook(unsigned long key, MODULE* mod);  // 0x10bbe1b0
int __fastcall is_inlocalsymtab(SSR* s);  // 0x10bbe220
SSR_LABEL* __fastcall funcnewlabel(FUNC* f);  // 0x10bbe310
SSR* __fastcall newnametabwithname(char* name, SSR** tab, unsigned int basetype, long size, unsigned short sclass, enum tagMEMPOOL pool, int segclass, unsigned long flags, unsigned char align);
    // 0x10bbe360
FILENAMESTRINGITEM* __fastcall LookupFilenameString(unsigned short* name);  // 0x10bbe4f0
void __fastcall insertfilename(unsigned char* hash, SSR* unused, unsigned char len, unsigned char kind);
    // 0x10bbe5e0
FILEENT* __fastcall getfilename(unsigned long key);  // 0x10bbe780
SSR* __fastcall libname(char* name, unsigned int basetype, long size);  // 0x10bbe7c0
SSR* __fastcall libentry(char const* name, enum tagSSR_TYPE type, int a3);  // 0x10bbe910
void __fastcall remove_libentry(SSR* s);  // 0x10bbeb80
SSR* __fastcall foreach_ssr(SSR** table, SSR* cur);  // 0x10bbebc0
void __fastcall walk_syms_call_adaptor(void (__fastcall *fn)(SSR*), SSR* s);  // 0x10bbec50
#define WALK_EACH ((void (__fastcall *)(void*, SSR*))walk_syms_call_adaptor)
void __fastcall walk_syms_with_context(void (__fastcall *fn)(void*, SSR*), int local, void* ctx);  // 0x10bbec60
void __fastcall read_initil(void);  // 0x10bbed10
void __fastcall process_initil(ILMAP* m);  // 0x10bbed80
void __fastcall init_values(INITIL* head);  // 0x10bbf080
INITIL* __fastcall find_initil(unsigned long key, MODULE* mod);  // 0x10bbf5c0
INITIL* __fastcall put_init(INITIL* i);  // 0x10bbf690
INITIL* __fastcall new_init(enum INIT_TYPE kind);  // 0x10bbf8c0
void __fastcall free_init(INITIL* i);  // 0x10bbf900
int __fastcall is_globsym(SSR* s);  // 0x10bbf930
int __fastcall is_entrypoint_helper(SSR* s, int wide);  // 0x10bbf960
void __fastcall remove_processed_initializers(MODULE* mod, unsigned char clear);  // 0x10bbfa30
int __fastcall initializers_available(SSR* s);  // 0x10bbfa90
void __fastcall consider_initializer(SSR* s, MODULE* mod);  // 0x10bbfcb0
int __fastcall init_object_is_zero(INITIL* v);  // 0x10bbff70
SYMLIST* __fastcall identify_initsyms(SYMLIST* list);  // 0x10bc0080
void __fastcall InitAddToEmitList(INITIL* i, MODULE* mod);  // 0x10bc0110
void __fastcall InitFindGlobalReadySyms(void);  // 0x10bc0160
void __fastcall InitMarkReadySymsWasUsed(void);  // 0x10bc0280
SYMLIST* __fastcall InitBuildReadySymList(SYMLIST* tail);  // 0x10bc0370
void __fastcall BinHeaderGetIl(const char* name, ILMAP* out);  // 0x10bc0530
void __fastcall ProcessSegmentInits(void);  // 0x10bc0560
void __fastcall SsrAddToDynamicInit(SSR* s);  // 0x10bc08c0
void __fastcall SsrEmitDelayedInit(void);  // 0x10bc0900
void __fastcall SsrAddInitializerSyms(SSR* s);  // 0x10bc0ad0
SSR* __fastcall SsrInitGetFirstSymbolic(SSR* s);  // 0x10bc0c00
void __fastcall SsrSortInitializerEvalOrder(SSR* first, SSR* last);  // 0x10bc0c60
void __fastcall SsrOrderInitializer(void);  // 0x10bc0f50
SYMLIST* __fastcall SsrRemoveFromSymList(SYMLIST** list, SSR* s);  // 0x10bc0fd0
int __fastcall SsrRemoveFromGAllocSymList(SSR* s, SYMLIST** list);  // 0x10bc1000
SSR* __cdecl GetCorMethodSym(unsigned short const* name, unsigned short const* cls, char kind, char* a4, CORSIG* sig, int nargs, ...);
    // 0x10bc1040
CORSIG* __fastcall ReadCorSig(int isGlobal, int pool);  // 0x10bc1220
void __fastcall SsrTryAddEntryPredefinedInfo(SSR* s);  // 0x10bc12b0
SSR* __fastcall findsym(char const* name);  // 0x10bc13e0
unsigned short* __fastcall SSGetUnameW(SSR* s);  // 0x10bc14d0
unsigned long __fastcall RefTIHashTabFunc(unsigned long x);  // 0x10bc1500

// ---- peeps.obj
void __fastcall CCSetUse(TUPLE* t);  // 0x10c5b790
void __fastcall Peeps(FUNC* f);  // 0x10c5ba80
void __fastcall PpMovProp(TUPLE* t);  // 0x10c5bf80
int __fastcall PpSafeSrc(TUPLE* t, TUPLE* leaf);  // 0x10c5c070
int __fastcall PpSafeMove(TUPLE* t);  // 0x10c5c0e0
TUPLE* __fastcall PpExtraCompare(TUPLE* t, SYM** pend);  // 0x10c5c110
void __fastcall CCPChangeCC(TUPLE* br, unsigned char cc);  // 0x10c5c980
unsigned char __fastcall CCPTupCondcode(TUPLE* br);  // 0x10c5c9f0
int __fastcall PpCanShortenTest(TUPLE* t, unsigned size);  // 0x10c5cba0
TUPLE* __fastcall PpTestFold(TUPLE* t, TUPLE* next, SYM** pend);  // 0x10c5cc20
TUPLE* __fastcall PpCallRetToJmp(TUPLE* call, FUNC* f);  // 0x10c5cef0
int __fastcall PpCallTupleReferencesStack(TUPLE* call, int nbytes);  // 0x10c5d6f0
TUPLE* __fastcall PpCallRetToJmpHelper(TUPLE* start, TUPLE* unused, TUPLE* call, int copy, TUPLE** anchor, int* sawExit, int* needTail, int* needExtra);
    // 0x10c5d7f0
int __fastcall PpLookForLocalRefs(TUPLE* from, TUPLE* to, int move);  // 0x10c5db10

// ---- pogo.obj
void __fastcall PogoDatabaseInit(unsigned short* name);  // 0x10c986d0
void __fastcall PogoModuleInit(MODULE* mod, unsigned short* name);  // 0x10c98720
void __fastcall PogoModuleDone(int haveFunc);  // 0x10c987a0
int __cdecl PogoPrint(const char* fmt, ...);  // 0x10c987e0
int __cdecl PogoWriteLog(const char* fmt, ...);  // 0x10c98850
void __fastcall PogoSetFunctionSegment(SSR_FUNC* s);  // 0x10c98880
void __fastcall PogoFunctionInit(SSR_FUNC* s);  // 0x10c98940
void __fastcall PogoFunctionDone(FUNC* f);  // 0x10c98c70
int __fastcall PogoNeedPathProfileEntry(SSR_FUNC* s);  // 0x10c98d10
int __fastcall PogoNeedPathProfile(FUNC* f);  // 0x10c98d60
int __fastcall PogoProbeFlavor(FUNC* f);  // 0x10c98da0
void __fastcall PogoBottomUpExit(SYMLIST** lst);  // 0x10c98dc0
void __fastcall PogoCreateFinalOrder(SYMLIST** out);  // 0x10c99100
void __fastcall PogoDecorateFG(FUNC* f);  // 0x10c99160
void __fastcall PogoProbedTupleMismatch(FUNC* f);  // 0x10c99450
int __fastcall PogoAlwaysInline(SSR_FUNC* s);  // 0x10c994b0
int __fastcall PogoShouldSpeculativeInline(CGNODE* cg, i64 count);  // 0x10c99510
int __fastcall PogoShouldNormalInline(SSR_FUNC* s, PROBEINFO* pi, int* out);  // 0x10c99610
int __fastcall PogoIsScaledInlinee(PROBEINFO* pi, SSR_FUNC* s, int x);  // 0x10c99630
int __fastcall PogoAllowInline(FUNC* f, TUPLE* call, int* out1, int* out2);  // 0x10c99660
void __fastcall PogoInlineWarn(FUNC* f, TUPLE* call, char* why);  // 0x10c99bb0
int __fastcall PogoCreateCallSite(FUNC* inl, FUNC* caller, TUPLE* call);  // 0x10c99c20
int __fastcall PogoShouldAbortInline(FUNC* f);  // 0x10c99f00
int __fastcall PogoInsertCallProbe(TUPLE* call, TUPLE* before, int which);  // 0x10c99f40
void __fastcall PogoLowerProbes(FUNC* f);  // 0x10c99fd0
int __fastcall PogoCanBindProbesInLoops(LOOP* l, FUNC* f);  // 0x10c9a160
void __fastcall PogoAnnotateTuples(FUNC* f);  // 0x10c9a1f0
void __fastcall PogoAnnotateCatchRet(TUPLE* cr);  // 0x10c9a790
void __fastcall PogoRemoveIllegalTuples(FUNC* f);  // 0x10c9a960
void __fastcall PogoProbeEntry(FUNC* f);  // 0x10c9a9a0
void __fastcall PogoPlacePathProbes(FUNC* f);  // 0x10c9aad0
SSR* __fastcall PogoGenInternalCall(TUPLE* call, SSR* callee);  // 0x10c9ac10
int __fastcall PogoCallNeedsProbes(TUPLE* t);  // 0x10c9ac70
void __fastcall PogoPlaceNonBranchProbes(FUNC* f);  // 0x10c9ad00
void __fastcall PogoProbeExcept(TUPLE* t, BLOCK* b, FUNC* f);  // 0x10c9af00
void __fastcall PogoProbeCall(BLOCK* b, TUPLE* t);  // 0x10c9aff0
void __fastcall PogoBindCallProbe(BLOCK* b, TUPLE* t);  // 0x10c9b0d0
void __fastcall PogoPlaceMultiProbeAssignments(GLOOP* loop, TUPLE* a, TUPLE* probe, TUPLE* c);  // 0x10c9b1a0
void __fastcall PogoComputeArcProbeTypes(FUNC* f, int* types);  // 0x10c9b1e0
void __fastcall PogoProbeBranches(FUNC* f);  // 0x10c9b4e0
void __fastcall PogoHandleTrivialCycle(ARC* a, int* types);  // 0x10c9b620
void __fastcall PogoBindProbes(FUNC* f);  // 0x10c9b6e0
void __fastcall PogoQuickSortArcs(unsigned** order, long n, ARC*** arcs, long hi);  // 0x10c9bb90
void __fastcall PogoQuickSortArcsRec(long lo, long hi);  // 0x10c9bc90
void __fastcall PogoProbeArc(FUNC* f, BLOCK* b, TUPLE* t, int which);  // 0x10c9bd40
void __fastcall PogoBindLateBranchProbes(FUNC* f);  // 0x10c9bf80
void __fastcall PogoLowerProbeTuples(FUNC* f);  // 0x10c9c2b0
void __fastcall PogoWriteFunctionInfo(FUNC* f, long entryId, int x);  // 0x10c9cc60
void __fastcall PogoRemoveProbes(FUNC* f);  // 0x10c9cdf0
int __fastcall PogoReadCounts(FUNC* f);  // 0x10c9ce80
int __fastcall PogoReadSimpleProbes(void);  // 0x10c9ceb0
void __fastcall PogoReadPBI(void);  // 0x10c9cff0
void __fastcall PogoCheckBranches(FUNC* f);  // 0x10c9d0b0
int __fastcall PogoAllowZeroTripTest(TUPLE* t);  // 0x10c9d160
int __fastcall PogoPreProbeZeroTripTest(BLOCK* b);  // 0x10c9d210
int __fastcall PogoZTripBranchIsDead(TUPLE* t);  // 0x10c9d330
void __fastcall PogoProbeZeroTripTest(FUNC* f, TUPLE* t1, TUPLE* t2);  // 0x10c9d370
TUPLE* __fastcall PogoMakeProbeTmpVar(unsigned short unused);  // 0x10c9d620
int __fastcall PogoGetBranchInfoCount(PROBEINFO* pi, int which, i64* out);  // 0x10c9d680
int __fastcall PogoGetZTripBranchInfoCount(PROBEINFO* pi, int which, i64* out);  // 0x10c9d6c0
int __fastcall PogoGetProfileCount(unsigned unused, i64* out);  // 0x10c9d6f0
int __fastcall PogoGetCallInfoCount(PROBEINFO* pi, int type, i64* out);  // 0x10c9d720
int __fastcall PogoGetZTripCallInfoCount(PROBEINFO* pi, int type, i64* out);  // 0x10c9d780
void __fastcall PogoSetCallInfoCount(PROBEINFO* pi, int type, i64 count);  // 0x10c9d7c0
void __fastcall PogoSetBranchInfoCount(PROBEINFO* pi, int which, i64 count);  // 0x10c9d7f0
void __fastcall PogoSetBranchProb(TUPLE* t);  // 0x10c9d820
PROBEINFO* __fastcall PogoAnnotateValueOpFromPool(TUPLE* t, unsigned pool, i64 count, unsigned nsets);  // 0x10c9d870
void __fastcall PogoAnnotateBranches(FUNC* f);  // 0x10c9d920
void __fastcall PogoAnnotateValueBranch(TUPLE* t, i64 c1, i64 c2);  // 0x10c9da90
void __fastcall PogoProbeExceptEntry(FUNC* f, TUPLE* t);  // 0x10c9db00
int __fastcall PogoBranchInverted(TUPLE* t);  // 0x10c9db90
void __fastcall PogoRemoveLoopBranchReferences(TUPLE* br);  // 0x10c9dcd0
void __fastcall PogoTupRemoveProbe(TUPLE* t);  // 0x10c9dfd0
void __fastcall PogoTupRemoveCall(TUPLE* t);  // 0x10c9e010
void __fastcall PogoTupChangeSDSUtoSDMU(TUPLE* t);  // 0x10c9e170
void __fastcall PogoLoopRecogDone(FUNC* f);  // 0x10c9e250
void __fastcall PogoFixOPEXITGOTOs(FUNC* f);  // 0x10c9e2d0
int __fastcall PogoTupNeedsSimpleProbe(TUPLE* t);  // 0x10c9e4d0
int __fastcall PogoTupNeedsValueProbe(TUPLE* t);  // 0x10c9e590
PROBEINFO* __fastcall PogoAllocProbeInfo(int type);  // 0x10c9e610
PROBEINFO* __fastcall PogoSetBranchInfo(TUPLE* t, int type, int id);  // 0x10c9e630
void __fastcall PogoSetSwitchBranchInfo(TUPLE* t);  // 0x10c9e690
PROBEINFO* __fastcall PogoSetCallIntrInfo(TUPLE* t, int id);  // 0x10c9e6d0
POGOBR* __fastcall PogoLookupZTripBranchInfo(PROBEINFO* pi);  // 0x10c9e710
POGOBR* __fastcall PogoLookupBranchInfoFromData(CALLSITE* cs, unsigned id, unsigned kind, unsigned f08);
    // 0x10c9e750
void __fastcall PogoSetBranchStatus(PROBEINFO* pi, int status);  // 0x10c9e790
void __fastcall PogoAddBranchStatus(CALLSITE* cs, unsigned id, unsigned char kind, unsigned f08, unsigned f0c, unsigned f14);
    // 0x10c9e7e0
int __fastcall PogoBranchStatusIsLive(int status);  // 0x10c9e830
int __fastcall PogoGetBranchStatus(PROBEINFO* pi);  // 0x10c9e890
void __fastcall PogoDuplicateBranch(TUPLE* from, TUPLE* to, int unique);  // 0x10c9e950
void __fastcall PogoDuplicateCallIntrin(TUPLE* from, TUPLE* to, int unique);  // 0x10c9e9b0
i64 __fastcall PogoNonReturnCount(TUPLE* from, TUPLE* end);  // 0x10c9ea70
void __fastcall PogoRecordDynInstr(FUNC* f);  // 0x10c9eab0
int __fastcall PogoBiasedBranch(TUPLE* t, int pct);  // 0x10c9eb00
void __fastcall PogoGenerateThunk(FUNC* f);  // 0x10c9eb50
TUPLE* __fastcall PogoProbeIntrinsicFuncPre(PROBEINFO** out, TUPLE* t);  // 0x10c9edd0
void __fastcall PogoProbeIntrinsicFunc(TUPLE* unused, TUPLE* start, PROBEINFO* pi);  // 0x10c9ef30
i64 __fastcall PogoIntrinBranchFromCount(TUPLE* lab, TUPLE* stop, i64 cnt);  // 0x10c9f300
void __fastcall PogoProbeIntrinsicLoop(BLOCK* first, BLOCK* last, i64 count, int flag);  // 0x10c9f4a0
void __fastcall PogoPlaceScaleProbes(TUPLE* where, TUPLE* after);  // 0x10c9f7c0
void __fastcall PogoHandleLateIntrinsicBranch(TUPLE* br, int id, int taken);  // 0x10c9f840
void __fastcall PogoOverridePragStat(SSR* s);  // 0x10c9f8c0
SSR* __fastcall PogoEmitTemplateData(PGDREC* rec);  // 0x10c9f970
void __fastcall PogoPreLower(FUNC* f);  // 0x10c9faa0
void __fastcall PogoSetDontExpandIntrin(FUNC* f);  // 0x10c9fb10
void __fastcall PogoTupRemoveCallAndArgs(TUPLE* call);  // 0x10c9fb80
int __fastcall PogoIgnoreCallTuple(TUPLE* t);  // 0x10c9fbe0
void __fastcall PogoEmitWarnings(void);  // 0x10c9fc10

// ---- pogocg.obj
void __fastcall PogoCgDontProfile(SSR_FUNC* s);  // 0x10c9fc70
void __fastcall PogoCgInitCallGraph(void);  // 0x10c9fc90
void __fastcall PogoCgPrePass(int readPgd);  // 0x10ca0040
void __fastcall PogoCgExamineFunc(FUNC* f, CGNODE* cg);  // 0x10ca0200
void __fastcall PogoCgExamineCallGraph(void);  // 0x10ca08c0
void __fastcall PogoCgPrePassNoLTCG(SSR_FUNC* s);  // 0x10ca0b20
void __fastcall PogoCgCreateThunk(SSR_FUNC* s);  // 0x10ca0b90
SSR_FUNC* __fastcall PogoCgDuplicateInternalSymbol(SSR_FUNC* s);  // 0x10ca0cd0
void __fastcall PogoCgInitOrderList(void);  // 0x10ca0d70
unsigned __fastcall PogoCgGenerateLTCGOrderList(void);  // 0x10ca0f00
void __fastcall PogoCgWriteCallGraph(void);  // 0x10ca0f40
void __fastcall PogoCgEnumCallGraphPaths(void);  // 0x10ca13d0
void __fastcall PogoCgDetermineAttributes(void);  // 0x10ca16e0
void __fastcall PogoCgInitCallGraphPaths(void);  // 0x10ca17d0
void __fastcall PogoCgAddImportEntries(void);  // 0x10ca1830
void __fastcall PogoCgBottomUpVirtualCallees(void);  // 0x10ca1880
PGEDGE* __fastcall PogoCgFindCallGraphCallee(CGNODE* node, SSR_FUNC* callee);  // 0x10ca18e0
PGSITE* __fastcall PogoCgFindCallGraphCallSite(PGEDGE* edge, unsigned callno);  // 0x10ca1920
void __fastcall PogoCgInlBenefit(FUNC* f);  // 0x10ca1940
unsigned long __fastcall PogoCgBuildPogoSymIdToSsrMap(void);  // 0x10ca1d30
void __fastcall PogoCgReadPGDCallgraphInfo(void);  // 0x10ca1e90
void __fastcall PogoCgEstimateRunTimeConstraints(void);  // 0x10ca2200

// ---- pogofg.obj
long __fastcall PogoFgComputeChecksumHelper(long seed, TUPLE* tup);  // 0x10ca22e0
int __fastcall PogoReadFG(FUNC* f);  // 0x10ca2370
void __fastcall PogoFgWriteFinalFG(FUNC* f);  // 0x10ca23b0
void __fastcall PogoFgPrepFinalFG(FUNC* f);  // 0x10ca2ba0
int __fastcall PogoFgCheckZeroTripTestsAndCalls(FUNC* f, int unused);  // 0x10ca2dd0
void __fastcall PogoFgRemoveRedundantExceptProbes(FUNC* f);  // 0x10ca30b0
void __fastcall PogoFgInconsistencyAbort(FUNC* f);  // 0x10ca3140
void __fastcall PogoFgGenProbabilities(FUNC* f);  // 0x10ca33f0
__int64 __fastcall PogoFgBackArcCount(ARC* a);  // 0x10ca3790
void __fastcall PogoFgGenCountsRegion(BLOCK* first, BLOCK* last, __int64 n);  // 0x10ca3850
int __fastcall PogoFgGatherCounts(FUNC* f);  // 0x10ca3f40
BLOCK* __fastcall PogoFgGetScaleRegion(FUNC* f, BLOCK* b, TUPLE* t, int first);  // 0x10ca41a0
void __fastcall PogoFgGatherBranchCounts(BLOCK* b, TUPLE* t, PROBEINFO* p);  // 0x10ca4300
void __fastcall PogoFgGatherCallIntrinCounts(BLOCK* b, TUPLE* t, PROBEINFO* p);  // 0x10ca4620
void __fastcall PogoFgGatherSwitchCounts(BLOCK* b, TUPLE* t, PROBEINFO* p);  // 0x10ca4830
void __fastcall PogoFgInitIgnoredArcs(FUNC* f);  // 0x10ca49c0
void __fastcall PogoFgPropagateCounts(FUNC* f);  // 0x10ca4ae0
void __fastcall PogoFgPropagateCountsRegion(BLOCK* first, BLOCK* last, int once);  // 0x10ca4b80
int __fastcall PogoFgFixInfiniteLoops(BLOCK* first, BLOCK* last);  // 0x10ca5020
void __fastcall PogoFgThresholdComputation(FUNC* f);  // 0x10ca5290
void __fastcall PogoFgQSortBuckets(struct tagPOGOCOUNTBUCKET* v, int lo, int hi);  // 0x10ca54e0
int __fastcall PogoFgSimulateSEHFlow(FUNC* f);  // 0x10ca5690
int __fastcall PogoFgRemoveSimulatedSEHFlow(FUNC* f);  // 0x10ca5a40
void __fastcall PogoFgInitFlowGraph(FUNC* f, int arg);  // 0x10ca5ba0
void __fastcall PogoFgPrepForAnnotation(FUNC* f, int arg);  // 0x10ca5d10
int __fastcall PogoFgExpandFlow(FUNC* f);  // 0x10ca5da0
void __fastcall PogoFgScaleRegion(FUNC* f, BLOCK* first, BLOCK* last);  // 0x10ca5e10
void __fastcall PogoFgScaleCountsPropagation(FUNC* f);  // 0x10ca6110
void __fastcall PogoFgScaleCountsProbability(FUNC* f);  // 0x10ca6340
BLOCK* __fastcall PogoFgI64SplitBlock(FUNC* f, BLOCK* b, TUPLE* t);  // 0x10ca6540
void __fastcall PogoFgMergeBlockInternal(FUNC* f, BLOCK* into, BLOCK* from, int keepEdges);  // 0x10ca65c0
void __fastcall PogoFgConnectScaleBlock(FUNC* f, BLOCK* from, BLOCK* to);  // 0x10ca66a0
void __fastcall PogoFgPushCountsUp(TUPLE* t, __int64 n);  // 0x10ca6ba0
void __fastcall PogoFgFixJccToJcc(TUPLE* a, TUPLE* b, int c);  // 0x10ca6d20
void __fastcall PogoFgFixMerge(TUPLE* a, TUPLE* b, TUPLE* c, TUPLE* d, TUPLE* e);  // 0x10ca6e60
__int64 __fastcall PogoFgAirlockCount(ARC* a, BLOCK* b);  // 0x10ca6f70
void __fastcall PogoFgHandleTRE(TUPLE* call, int type, TUPLE* lab);  // 0x10ca7100
void __fastcall PogoFgSetSegmentLoc(FUNC* f);  // 0x10ca7280
__int64 __fastcall PogoFgDynamicInstrCount(FUNC* f);  // 0x10ca72c0
void __fastcall PogoFgDynInstrDelta(FUNC* f, char* tag);  // 0x10ca73e0
void __fastcall PogoFgCodeMotion(FUNC* f);  // 0x10ca7420
void __fastcall PogoFgSplitBlock(BLOCK* from, BLOCK* to, TUPLE* t);  // 0x10ca7640
void __fastcall PogoFgSimulateEHFlow(FUNC* f);  // 0x10ca7730
void __fastcall PogoFgCreateScaledZeroCounts(FUNC* f, BLOCK* a, BLOCK* b, __int64 n);  // 0x10ca7780
void __fastcall PogoFgCreateZeroCountProbabilities(FUNC* f, BLOCK* a, BLOCK* b, __int64 n);  // 0x10ca7ab0
void __fastcall PogoFgRemoveDummyFlow(FUNC* f);  // 0x10ca7c20
void __fastcall PogoFgCheckCountsAux(FUNC* f, int arg);  // 0x10ca7cb0

// ---- pogoinline.obj
void __fastcall PogoInlineDecisions(CGNODE* cg);  // 0x10ca7fc0
int __fastcall PogoInlineDecisionsFunc(CGNODE* a, CGNODE* b, PGDS* root, PGDS* ds, int budget, int flags, SBV* seen);
    // 0x10ca8090
void __fastcall PogoInlineProcessCallSite(SSR_FUNC* callee, PGDS* d, PGDS* unused, PGDS* root, CGNODE* b, CGSITE* site, BENEFITNODE** list, unsigned flags, int* nLinear);
    // 0x10ca87d0
__int64 __fastcall PogoInlineBenefit(PGDS* root, CGNODE* b, SSR_FUNC* callee, CGSITE* site, PGDS* d, unsigned flags, int unused);
    // 0x10ca8920
unsigned int __fastcall PogoInlineFoldableNum(CGNODE* cg, short a, short b);  // 0x10ca8d20
int __fastcall PogoInlineBusyTest(__int64 total, __int64 benefit, double threshold);  // 0x10ca8d50
int __fastcall PogoInlineFindPartialInlinee(FUNC* f, PGDS* ds);  // 0x10ca8d80
int __fastcall PogoInlineMarkPtInlBlocks(FGRAPH* fg, BLOCK* b, __int64 limit, int n, SBV* set, int* flag);
    // 0x10ca8f40
int __fastcall PogoInlineRmdrPathTooShort(FGRAPH* fg, BLOCK* b, int limit);  // 0x10ca90a0
int __fastcall PogoInlineThwartedPath(FUNC* f, BLOCK* start, SBV* set, FBV* fbv);  // 0x10ca9190
BLOCKLIST* __fastcall PogoInlineFindRmdrEntries(FGRAPH* fg, PGDS* ds, SBV* set, FBV* fbv);  // 0x10ca9450
BLOCKLIST* __fastcall PogoInlinePruneRmdr(FGRAPH* fg, SBV* set, FBV* fbv, BLOCKLIST* list);  // 0x10ca9740
void __fastcall PogoInlinePruneArcsFromShape(BLOCK* b, SBV* set);  // 0x10ca98c0
void __fastcall PogoInlineMarkPtInlSuccs(BLOCK* b);  // 0x10ca9970
void __fastcall PogoInlineSplitDataSet(CGNODE* cg, BLOCKLIST* list, PGDS* ds, FBV* thwarted);  // 0x10ca99a0
void __fastcall PogoInlineSplitCountsBlock(BLOCK* b, PGDS* from, PGDS* to, __int64 count);  // 0x10ca9c60
void __fastcall PogoInlineMarkDirectSubstParams(FUNC* f, PGDS* ds, FBV* fbv);  // 0x10caa160
void __fastcall PogoInlineMarkSubstParamsBlock(BLOCK* b, SYM* key, TUPLE* entry, SBV* all, SBV* ptr, int flag);
    // 0x10caa380
int __fastcall PogoInlineGetSymParamNumber(TUPLE* entry, SYM* sym, SYM* key);  // 0x10caa6d0
void __fastcall PogoInlineTryDirectSubstParams(FUNC* f);  // 0x10caa710
void __fastcall PogoInlineMarkDataAddrParam(CGNODE* cg, unsigned call, unsigned bit);  // 0x10caa950
void __fastcall PogoInlineSetParamMapping(CGNODE* cg, unsigned call, unsigned nParams, unsigned param, unsigned bit);
    // 0x10caa9e0
void __fastcall PogoInlinePruneCallSites(void);  // 0x10caaab0
void __fastcall PogoInlineCombineRmdrDS(CGNODE* cg, PGDS* ds);  // 0x10caac70
void __fastcall PogoInlineUndoPartialInlinee(SSR_FUNC* s);  // 0x10caad70
void __fastcall PogoInlineUndoPartialInlineDS(CGNODE* cg, PGDS* ds);  // 0x10caae00
PGDPARTIALINLINEESRECORD* __fastcall PogoInlineReadPartialInlinee(SSR_FUNC* s, unsigned long key);  // 0x10caae40
void __fastcall PogoInlineDecodeAllEntries(FUNC* f, BLOCKLIST** out, unsigned long* n);  // 0x10caae80
int __fastcall PogoInlineDecodeInlineeShape(FUNC* f, PROBEINFO* pi, BLOCKLIST** out, unsigned long* n);
    // 0x10caafb0
BLOCK* __fastcall PogoInlineEntryBlockFromBranchNum(BLOCK* first, unsigned n);  // 0x10cab120
BLOCKLIST* __fastcall PogoInlineAddEntryBlock(BLOCKLIST* list, FBV* seen, BLOCK* b, long count, unsigned long* n);
    // 0x10cab2d0
void __fastcall PogoInlinePruneBadPICallSites(void);  // 0x10cab370

// ---- pogolayout.obj
void __fastcall PogoLayoutAddArc(SYMBOL* a, SYMBOL* b, __int64 weight);  // 0x10cab580
POGOCOMP* __fastcall PogoLayoutGetComponent(SYMBOL* s);  // 0x10cab620
void __fastcall PogoLayoutAddComponentArc(POGOCOMP* a, POGOCOMP* b, __int64 weight);  // 0x10cab660
void __fastcall PogoLayoutSubComponentArc(POGOCOMP* a, POGOCOMP* b, __int64 weight);  // 0x10cab6d0
void __fastcall PogoLayoutInsertArcForComp(COMPARC* arc, int which);  // 0x10cab770
void __fastcall PogoLayoutInline(SYMBOL* caller, SYMBOL* callee, POGODATASET* ds, __int64 count);  // 0x10cab7f0
void __fastcall PogoLayoutPlaceProcedures(void);  // 0x10cab920
POGOCOMP* __fastcall PogoLayoutInsertComponents(unsigned long* pCount);  // 0x10caba50
POGOCOMP* __fastcall PogoLayoutInsertComponent(POGOCOMP* head, POGOCOMP* c, POGOCOMP* ref, int after);
    // 0x10cabc40
POGOCOMP* __fastcall PogoLayoutReinsert(POGOCOMP* c, POGOCOMP* list);  // 0x10cabca0
POGOCOMP* __fastcall PogoLayoutCombineComponents(POGOCOMP** pRest, POGOCOMP* other, POGOCOMP* head);
    // 0x10cabd10
POGOCOMP* __fastcall PogoLayoutResortComp(POGOCOMP* head, POGOCOMP* c);  // 0x10cac000
void __fastcall PogoLayoutUnlinkArc(COMPARC* arc);  // 0x10cac0a0
enum PPAFF __fastcall PogoLayoutAffinity(POGOCOMP* a, POGOCOMP* b);  // 0x10cac140
void __fastcall PogoLayoutComputeAffinity(POGOCOMP* x, POGOCOMP* y, __int64* const acc, int which);  // 0x10cac230
COMPARC* __fastcall PogoLayoutAllocArc(POGOCOMP* a, POGOCOMP* b, __int64 weight);  // 0x10cac360

// ---- pogolur.obj
void __fastcall PogoLurPrep(FUNC* f);  // 0x10cac3c0
void __fastcall PogoLurUnrollFixed(LOOP* loop, int factor, TUPLE* br);  // 0x10cac400
void __fastcall PogoLurGuardAndPeel(LOOP* loop, int peel, TUPLE* br);  // 0x10cac480
void __fastcall PogoLurUpdateLoopBranch(TUPLE* t);  // 0x10cac5e0

// ---- pogomd.obj
void __fastcall PogoMdProbeTryEnd(TUPLE* t);  // 0x10cbee20
void __fastcall PogoMdProbeCatch(TUPLE* t);  // 0x10cbee70
SBV* __fastcall PogoMdGetReturnRegs(SYM* sym);  // 0x10cbeec0
TUPLE* __fastcall PogoMdGenExit(FUNC* f, TUPLE* t);  // 0x10cbefe0
unsigned __fastcall PogoMdInitSeparation(FUNC* f);  // 0x10cbf120
int __fastcall PogoMdSeparateDeadTrace(TRACE* tr, unsigned a);  // 0x10cbf2c0
void __fastcall PogoMdAddStackRefReg(SBV* bv, SYM* sym);  // 0x10cbf620
void __fastcall PogoMdSbUndoRiscify(FUNC* f, TRACE* tr, int* changed);  // 0x10cbf730
void __fastcall PogoMdOptSuperBlock(FUNC* f);  // 0x10cbf7c0
void __fastcall PogoMdOptTrace(FUNC* f, TRACE* tr, int a, int b);  // 0x10cbf8f0
void __fastcall PogoMdSbBlockLive(FUNC* f, BLOCK* b, unsigned* used, unsigned* saved, unsigned* usedOther, int* special);
    // 0x10cc0050
void __fastcall PogoMdSbUndoRiscifyBlock(BLOCK* b, long mask);  // 0x10cc0450
void __fastcall PogoMdSingleDefOpt(FUNC* f);  // 0x10cc04c0
void __fastcall PogoMdSingleDefRewrite(unsigned reg, TUPLE* push, TUPLE* pop);  // 0x10cc08b0
int __fastcall PogoMdSbDontMoveOpcode(unsigned long opc);  // 0x10cc0e10
int __fastcall PogoMdCantSubstituteOpcode(unsigned long opc);  // 0x10cc1020
int __fastcall PogoMdCanSubstitute(TUPLE* instr, TUPLE* rep, TUPLE* leaf);  // 0x10cc11b0
void __fastcall PogoMdSubstituting(int isLea, TUPLE* leaf, TUPLE* instr, TUPLE* rep);  // 0x10cc1330
void __fastcall PogoMdSbInit(FUNC* f);  // 0x10cc13c0
void __fastcall PogoMdSbUnInit(FUNC* f);  // 0x10cc1610
TUPLE* __fastcall PogoMdGetConstantSource(TUPLE* t);  // 0x10cc1670
unsigned char __fastcall PogoMdInstrIdiom(TUPLE* t, SBV* a, SBV* b, SBV* unused);  // 0x10cc1760
long __fastcall PogoMdGetRegSaveSet(BLOCK* b);  // 0x10cc1880
int __fastcall PogoMdGetRegRestoreSet(BLOCK* b);  // 0x10cc18e0
void __fastcall PogoMdOptIfThenElse(FUNC* f);  // 0x10cc1940
void __fastcall PogoMdCleanCalleeSaved(FUNC* f, BLOCK* b);  // 0x10cc1b70
TUPLE* __fastcall PogoMdSbUndoRiscifyRange(TUPLE* start, TUPLE* end, TUPLE* leaf);  // 0x10cc1d70
int __fastcall PogoMdFoldLEA(TUPLE* reg, TUPLE* instr, TUPLE* other, TUPLE* lea, int flag);  // 0x10cc1df0
int __fastcall PogoMdValueProfileOpcode(unsigned long opc);  // 0x10cc2070

// ---- pogoopt.obj
TRACE* __fastcall PogoOptBuildRuns(FUNC* f);  // 0x10cac660
void __fastcall PogoOptPrepTraceFormation(FUNC* f);  // 0x10cac7d0
TRACE* __fastcall PogoOptFormTracesCoreImpact(TRACE* traces, BLOCK* first, BLOCK* last, BLOCK** scratch, int dead);
    // 0x10cac920
BLOCK* __fastcall PogoOptFindBestSuccessorFull(BLOCK* b, BLOCK* first, BLOCK* last, unsigned minPct);
    // 0x10cacad0
BLOCK* __fastcall PogoOptFindBestPredecessorFull(BLOCK* b, BLOCK* first, BLOCK* last, unsigned minPct);
    // 0x10cacd90
void __fastcall PogoOptSplitTraces(TRACE* all, TRACE** live, TRACE** dead);  // 0x10cad040
int __fastcall PogoOptTraceIsDead(TRACE* t);  // 0x10cad080
BLOCK* __fastcall PogoOptSeparateDeadTraces(FUNC* f, TRACE** dead);  // 0x10cad0d0
void __fastcall PogoQuickSortBlocks(BLOCK** a, long lo, long hi);  // 0x10cad230
TRACE* __fastcall PogoOptReorderTracesImpactAffinityMod(FUNC* f, TRACE* traces, BLOCK* cur);  // 0x10cad310
void __fastcall PogoOptMoveBlock(BLOCK* b, BLOCK* after, FUNC* f, int first);  // 0x10cad520
int __fastcall PogoOptTailDuplicate(TRACEBLOCK* nodes, FUNC* f, int limit);  // 0x10cad6b0
i64 __fastcall PogoOptScaleCounts(BLOCK* orig, BLOCK* dup, i64 count, TRACEBLOCK* node, int x);  // 0x10cadd10
void __fastcall PogoOptBreakTailDupFallThrough(FUNC* f, BLOCK* nb, BLOCK* orig);  // 0x10cae0e0
BLOCK* __fastcall PogoOptNewBlock(FUNC* f);  // 0x10cae1b0
BLOCK* __fastcall PogoOptDuplicateBlock(FUNC* f, BLOCK* b);  // 0x10cae2d0
void __fastcall PogoOptRemoveDeadCode(FUNC* f);  // 0x10cae3b0
void __fastcall PogoOptCodeMotion(FUNC* f);  // 0x10cae590
void __fastcall PogoOptPeeps(FUNC* f);  // 0x10cae640
void __fastcall PogoOptBranchPairPeep(FUNC* f);  // 0x10caeaa0
void __fastcall PogoOptSeparateDeadCode(FUNC* f, BLOCK* anchor);  // 0x10caedc0
i64 __fastcall PogoOptTotalTaken(FUNC* f, char* what);  // 0x10caef20
TRACE* __fastcall PogoOptSESETrace(FUNC* f, POGOSESEREGION* r);  // 0x10caf040
int __fastcall PogoOptHotTrace(TRACE* t);  // 0x10caf520
int __fastcall PogoOptCanonBlock(FUNC* f, BLOCK* b);  // 0x10caf590
void __fastcall PogoOptCanonFlowGraph(FUNC* f);  // 0x10caf6f0

// ---- pogopdb.obj
void __fastcall PogoDbFatal(void);  // 0x10caf7b0
void __fastcall PogoOpenDatabase(unsigned short* a, unsigned short* b);  // 0x10caf7f0
void __fastcall PogoCloseDatabase(void);  // 0x10cafa30
void __fastcall PogoDumpPGUReport(void);  // 0x10cafae0
int __cdecl PGUSortSelector(const void* a, const void* b);  // 0x10cb03d0
SYMBOL* __fastcall PogoGetVCallSymbol(unsigned id);  // 0x10cb0410
int __fastcall PogoLocateDataSet(unsigned long id);  // 0x10cb04b0
int __fastcall PogoQueryLinearFlowInlinee(SYMBOL* sym, PROBEINFO* pi);  // 0x10cb04f0

// ---- pogoprepass.obj
void __fastcall PogoPrepInit(void);  // 0x10cb0590
FGRAPH* __fastcall PogoPrepReadFG(void);  // 0x10cb05e0
void __fastcall PogoPrepReadDataSets(FUNC* f);  // 0x10cb0c50
void __fastcall PogoPrepInconsistencyAbort(FUNC* f);  // 0x10cb1390
int __fastcall PogoPrepPostRead(FGRAPH* fg);  // 0x10cb13e0
int __fastcall PogoPrepLookupFG(SSR_FUNC* sym, FGRAPH** fg, void** rec, void** info);  // 0x10cb1410
void __fastcall PogoPrepAnalyzeCallSites(FUNC* f);  // 0x10cb1480
void __fastcall PogoPrepComputeStaticLiveInstDS(CGNODE* cg, PGDS* ds);  // 0x10cb1840
int __fastcall PogoPrepMassageSwitchInfo(FGRAPH* fg);  // 0x10cb19d0
int __fastcall PogoPrepCombineZeroTripCounts(FGRAPH* fg);  // 0x10cb1b00
void __fastcall PogoPrepStaticInfo(CGNODE* cg, FGRAPH* fg);  // 0x10cb1ce0
void __fastcall PogoPrepDynamicInfo(void);  // 0x10cb1f30
void __fastcall PogoPrepDynamicInfoDataSet(CGNODE* cg, PGDS* ds);  // 0x10cb21c0
void __fastcall PogoPrepDeleteLayoutArcs(CGNODE* cg);  // 0x10cb2320
void __fastcall PogoPrepOptimization(void);  // 0x10cb2360
int __cdecl FCmpNodeDynInstr(const void* a, const void* b);  // 0x10cb2540
PGDS* __fastcall PogoPrepAllocateDataSet(CGNODE* cg, unsigned long key);  // 0x10cb2590
void __fastcall PogoPrepAnnotateDataSet(SSR_FUNC* sym, PGDS* ds, FGRAPH* fg);  // 0x10cb2620
int __fastcall PogoPrepReadValueCounts(FGRAPH* fg);  // 0x10cb27f0
void __fastcall PogoPrepAnnotateFlowGraph(FGRAPH* fg);  // 0x10cb28a0
void __fastcall PogoPrepAnnotateBranches(FGRAPH* fg);  // 0x10cb2ce0
void __fastcall PogoPrepAddDataSetArcs(SSR_FUNC* sym, FGRAPH* fg, PGDS* ds);  // 0x10cb2d50
void __fastcall PogoPrepUpdatePercentile(CGNODE* a, CGNODE* b, PGDS* ds);  // 0x10cb2fb0
void __fastcall PogoPrepDecideSizeSpeed(void);  // 0x10cb3380
double __fastcall PogoPrepDynInstPercentile(i64 dyn);  // 0x10cb36e0
VALUEINFO* __fastcall PogoPrepCopyValueInfo(VALUEINFO* src);  // 0x10cb3770
void __fastcall PogoPrepMergeValueInfo(VALUEINFO* dst, VALUEINFO* src);  // 0x10cb3850
int __fastcall PogoPrepGetCombinedValueInfoSize(VALUEINFO* a, VALUEINFO* b);  // 0x10cb3940
void __fastcall PogoPrepCombineDataSetsOnPath(CGNODE* cg, unsigned from, unsigned to);  // 0x10cb39d0
PGDS* __fastcall PogoPrepCopyDataSet(CGNODE* cg, PGDS* src, unsigned key);  // 0x10cb3b50
void __fastcall PogoPrepClearPGDDataSet(CGNODE* cg, PGDS* ds);  // 0x10cb3c10
void __fastcall PogoPrepAddDataSet(CGNODE* cg, PGDS* dst, PGDS* src);  // 0x10cb3c80
void __fastcall PogoPrepMergeValueProbes(unsigned short n, unsigned** dst, unsigned** src, int addCounts);
    // 0x10cb3eb0
void __fastcall PogoPrepMergePGDDataSet(CGNODE* cg, PGDS* dst, PGDS* src);  // 0x10cb4080
void __fastcall PogoPrepUpdateProfile(void);  // 0x10cb40e0
void __fastcall PogoPrepOutputValueData(unsigned* counts, void* valueData, void* func, unsigned long off);
    // 0x10cb49c0
void __fastcall PogoPrepWriteLinearFlowInlinees(CGNODE* cg, PGDS* ds);  // 0x10cb4a80
void __fastcall PogoPrepWritePartialInlinee(CGNODE* cg, PGDS* ds);  // 0x10cb4af0

// ---- pogosb.obj
void __fastcall PogoSbPrepFG(FUNC* f, int x);  // 0x10cb4be0
void __fastcall PogoSbDefPush(FUNC* f);  // 0x10cb4c30
void __fastcall PogoSbCopyElim(FUNC* f);  // 0x10cb4c80
int __fastcall PogoSbPushDefs(FUNC* f, POGOSESEREGION* regions);  // 0x10cb4d10
int __fastcall PogoSbPushDefsTrace(FUNC* f, TRACE* t);  // 0x10cb4f40
GOPTLIST* __fastcall PogoSbBlockCandidates(TRACEBLOCK* node, SBV* avail, GOPTLIST* list);  // 0x10cb51c0
void __fastcall PogoSbDefPushWorkList(PSBP_WORKLIST* w, int which, int* changed);  // 0x10cb5400
int __fastcall PogoSbPushDefCopies(PSBP_RANGE* r, unsigned reg);  // 0x10cb57c0
int __fastcall PogoSbPushDef(PSBP_RANGE* r, SYM* sym);  // 0x10cb58a0
int __fastcall PogoSbMovableInRange(PSBP_RANGE* r, SYM* reg);  // 0x10cb5bd0
TUPLE* __fastcall PogoSbRewriteIfMovable(PSBP_RANGE* r, TRACEBLOCK* node, PSBP_FLAGS flags);  // 0x10cb5e60
int __fastcall PogoSbComputeNotAvail(PSBP_RANGE* r, SBV* bv, int checkDom, SYM* reg);  // 0x10cb6550
int __fastcall PogoSbUpdateTraceDataFlow(PSBP_RANGE* r, unsigned regA, unsigned regB, PSBP_FLAGS flags);
    // 0x10cb6790
int __fastcall PogoSbSubstitutionPossible(PSBP_RANGE* r, PSBP_FLAGS* flagsp);  // 0x10cb6a20
void __fastcall PogoSbRewriteTraceRange(PSBP_RANGE* r, PSBP_FLAGS flags);  // 0x10cb6f10
void __fastcall PogoSbRewriteTupleRange(PSBP_REWRITE* r, PSBP_FLAGS flags);  // 0x10cb7020
void __fastcall PogoSbBlockAppearances(BLOCK* b, SBV* bv, SYM* reg);  // 0x10cb73d0
int __fastcall PogoSbPushDefsIfThenElse(FUNC* f);  // 0x10cb7540
void __fastcall PogoSbSymDefEffect(SYM* s, SBV* defs, SBV* kills);  // 0x10cb7b10
void __fastcall PogoSbInitLive(BLOCK* b, SBV* any);  // 0x10cb7b50
int __fastcall PogoSbRewriteLegal(PSBP_REWRITE* r, int* sawSub);  // 0x10cb7bc0
void __fastcall PogoSbCopyElimination(FUNC* f);  // 0x10cb7e00
void __fastcall PogoSbDeadStores(FUNC* f);  // 0x10cb8da0
void __fastcall PogoSbRemove(TUPLE* t);  // 0x10cb94d0
BLOCK* __fastcall PogoSbIterateLiveness(FUNC* f, BLOCK* b);  // 0x10cb9550
void __fastcall PogoSbCalculateLiveness(FUNC* f, int regsLive, int deadStores);  // 0x10cb96f0
void __fastcall PogoSbBlockLiveness(BLOCK* b, SBV* live);  // 0x10cb9b60
void __fastcall PogoSbFreeLiveness(FUNC* f);  // 0x10cb9c90
int __fastcall PogoSbInstrEffect(TUPLE* t, SBV* defs, SBV* uses, SBV* kills);  // 0x10cb9cf0
void __fastcall PogoSbComputeCalleesUsed(FUNC* f);  // 0x10cba010
int __fastcall PogoSbDefinesByteRegister(TUPLE* t);  // 0x10cba290
int __fastcall PogoSbAnyECMembersSet(SBV* bv, SYM* s);  // 0x10cba2c0
int __fastcall PogoSbPartialOverlapECMembersSet(SBV* bv, SYM* s);  // 0x10cba350
int __fastcall PogoSbAnyOverlapECMembersSet(SBV* bv, SYM* s);  // 0x10cba410
int __fastcall PogoSbNonOverlapECMembersSet(SBV* bv, SYM* s);  // 0x10cba4d0
void __fastcall PogoSbSetAllPartialOverlap(SBV* bv, SYM* s);  // 0x10cba580
void __fastcall PogoSbClearAllPartialOverlap(SBV* bv, SYM* s);  // 0x10cba650
void __fastcall PogoSbSetAllStrictPartialOverlap(SBV* bv, SYM* s);  // 0x10cba700
void __fastcall PogoSbSetAllCompleteOverlap(SBV* bv, SYM* s);  // 0x10cba7c0
void __fastcall PogoSbClearAllCompleteOverlap(SBV* bv, SYM* s);  // 0x10cba850
POGOSESEREGION* __fastcall PogoSbFindSESE(FUNC* f);  // 0x10cba8c0
int __fastcall PogoSbTupQuerySideEffect(TUPLE* t);  // 0x10cbaab0
void __fastcall PogoSbRemoveDummyDests(FUNC* f);  // 0x10cbab30

// ---- pogovalop.obj
TUPLE* __fastcall PogoSwMakeSwitch(struct casenode_st* cases, TUPLE* deflt, TUPLE* where);  // 0x10cbac50
void __fastcall PogoSwMarkSwitch(TUPLE* sw);  // 0x10cbae20
void __fastcall PogoAddValueProbe(TUPLE* t, unsigned id);  // 0x10cbb090
int __fastcall PogoValReadValueCounts(FUNC* f);  // 0x10cbb0d0
void __fastcall PogoValReadValueCountsEx(struct tagPROBEINFO** table);  // 0x10cbb260
void __fastcall PogoSwExpandSwitches(FUNC* f);  // 0x10cbb460
TUPLE* __fastcall PogoSwDeadSwitch(TUPLE* sw);  // 0x10cbbb10
struct casenode_st* __fastcall PogoSwUseProfileInfo(struct tagPOGOVALUEPROBE* vp, TUPLE* sw);  // 0x10cbbb90
struct casenode_st* __fastcall PogoSwUseTemplatedProfileInfo(struct tagPOGOVALUEPROBE* vp, TUPLE* sw);
    // 0x10cbbd20
void __fastcall PogoSwAdjustForRemovedCase(struct casenode_st* c, int both);  // 0x10cbc500
struct casenode_st* __fastcall PogoSwFrequentCase(struct casenode_st* c, struct tagPROBEINFO* pi, int hot);
    // 0x10cbc540
void __fastcall PogoSwQuickSortCounts(struct tagPROBEINFO* pi, long lo, long hi);  // 0x10cbc660
void __fastcall PogoSwSwapPC(struct tagPROBEINFO* pi, long a, long b);  // 0x10cbc790
void __fastcall PogoSwExpandTemplate(struct tagPROBEINFO* pi, struct casenode_st* cases);  // 0x10cbc7e0
void __fastcall PogoSwAnnotateJumpTable(TUPLE* sw, struct tagPROBEINFO* src, struct tagPROBEINFO* dst, long lo, long hi);
    // 0x10cbc840
void __fastcall PogoSwAdjustBinarySplit(struct casenode_st* c);  // 0x10cbc950
void __fastcall PogoLowerValueProbes(FUNC* f);  // 0x10cbc9c0
void __fastcall PogoExpandValueProbes(FUNC* f);  // 0x10cbcbe0
void __fastcall PogoAnalyzeValueProbe(FUNC* f, TUPLE* t);  // 0x10cbcc60
void __fastcall PogoOptimizeValueProbes(FUNC* f);  // 0x10cbce80
void __fastcall PogoInsertValueCheck(FUNC* f, TUPLE* t, struct tagPROBEINFO* pi, unsigned srcIdx, i64 value, i64 hits, i64 total);
    // 0x10cbd080
void __fastcall PogoAnalyzeVCallProbe(FUNC* f, TUPLE* call);  // 0x10cbd4a0
void __fastcall PogoInsertVCallCheck(TUPLE* call, struct tagPROBEINFO* pi, struct tagSYMBOL* callee, i64 hits, i64 rest, int first);
    // 0x10cbd750

// ---- ptinl.obj
void __fastcall PtInlInitialTest(FUNC* f);  // 0x10bc1510
void __fastcall PtInlGetPartialInlineeShape(FUNC* f);  // 0x10bc16e0
void __fastcall PtInlCollectBUInfo(FUNC* f, BLOCKLIST* list, int mask);  // 0x10bc18f0
void __fastcall PtInlBUParamInfo(FUNC* f, BLOCKLIST* shape, SBV* a, SBV* b);  // 0x10bc1a00
void __fastcall PtInlProcessInlBlockForBenefit(BLOCK* blk, SBV* a, SBV* b, TUPLE* entryT, int* const counts);
    // 0x10bc1f10
unsigned int __fastcall PtInlProcessRmdrBlockForBenefit(BLOCK* blk, SBV* A, SBV* B, SBV* C);  // 0x10bc2280
int __fastcall PtInlClrOverlappedSyms(SYM* sym, SBV* bv);  // 0x10bc24b0
void __fastcall PtInlMakeInlineeCopy(FUNC* f, TUPLE** head, TUPLE** tail, SBV* a, SBV* b);  // 0x10bc2500
TUPLE* __fastcall PtInlCopyInlineeLabel(TUPLE* lab);  // 0x10bc3100
void __fastcall PtInlRetargetInlineeTransfer(TUPLE* t);  // 0x10bc3140
void __fastcall PtInlRestoreOrigFunc(FUNC* f, TUPLE* head, TUPLE* tail);  // 0x10bc3210
BLOCKLIST* __fastcall PtInlEnumRmdrEntries(FUNC* f);  // 0x10bc32b0
int __fastcall PtInlHasBigStack(FUNC* f);  // 0x10bc3330
void __fastcall PtInlHasBigStackHelper(SSR* s);  // 0x10bc3360
void __fastcall PtInlEncodeDecodeShape(FUNC* f, BLOCKLIST** list, unsigned long* count);  // 0x10bc3380
int __fastcall PtInlFindInitialPartialInlinee(FUNC* f, int* out);  // 0x10bc3500
int __fastcall PtInlFindInitialPartialInlineeAux(FUNC* f, SBV* seenBv, int* out);  // 0x10bc3540
int __fastcall PtInlThwartedTup(FUNC* f, TUPLE* t, int* flag);  // 0x10bc3720
int __fastcall PtInlCGCycle(CGNODE* a, CGNODE* b, CGNODE* c);  // 0x10bc39b0
int __fastcall PtInlFindInlineeTail(FUNC* f, BLOCK* b, int* flag);  // 0x10bc3a10
int __fastcall PtInlFindOneInlineeTail(FUNC* f, BLOCK* blk, int* flag);  // 0x10bc3a70
unsigned int __fastcall PtInlEstInstrCount(TUPLE* t);  // 0x10bc3ba0
int __fastcall PtInlFindRmdrEntry(FUNC* f);  // 0x10bc3c60
void __fastcall PtInlMarkInlinedCallees(FUNC* f);  // 0x10bc3ca0
void __fastcall PtInlProcessCallSite(FUNC* f, BLOCK* blk, TUPLE* call);  // 0x10bc3d30
int __fastcall PtInlCGPathMixesSegments(CGNODE* a, CGNODE* b);  // 0x10bc3e30
int __fastcall PtInlCGPathMixesPrecision(CGNODE* a, CGNODE* b);  // 0x10bc3e90
void __fastcall PtInlComputeBenefit(FUNC* f);  // 0x10bc3ec0
void __fastcall PtInlGetInlinee(FUNC* f, TUPLE* call);  // 0x10bc4370
void __fastcall PtInlGetRemainder(FUNC* f);  // 0x10bc4500
void __fastcall PtInlDoInlineeClosure(FUNC* f, BLOCK* blk);  // 0x10bc46c0
void __fastcall PtInlDupInlineeBlock(FUNC* f, BLOCK* blk);  // 0x10bc47a0
void __fastcall PtInlFixDupBlockFlow(FUNC* f, BLOCK* blk);  // 0x10bc4a80
void __fastcall PtInlDeleteBlockStartEnd(BLOCK* b);  // 0x10bc4b50
void __fastcall PtInlDoRemainderClosure(FUNC* f, BLOCKLIST* list);  // 0x10bc4ba0
void __fastcall PtInlFinishInlinee(FUNC* f, BLOCKLIST* list, unsigned long mask, TUPLE* call);  // 0x10bc4da0
void __fastcall PtInlFinishRemainder(FUNC* f, BLOCKLIST* list, unsigned long mask);  // 0x10bc5180
void __fastcall PtInlGenCall(FUNC* f, BLOCK* nb, TUPLE* call, SBV* a, SBV* b, unsigned long pogoCount, unsigned long mask, int idx);
    // 0x10bc5ea0
int __fastcall PtInlArgNeededAtEntry(BLOCK* blk, SYM* s);  // 0x10bc6b90
void __fastcall PtInlDeleteBlock(FUNC* f, BLOCK* blk, TUPLE** pending, int moveEh);  // 0x10bc6c90
void __fastcall PtInlKeepBlock(FUNC* f, BLOCK* blk, TUPLE* pending, SBV* a, SBV* c);  // 0x10bc6db0
void __fastcall PtInlProcessInstr(FUNC* f, TUPLE* t, SBV* a, SBV* b, int nested);  // 0x10bc6e50
int __fastcall PtInlRemoveExitGotos(FUNC* f);  // 0x10bc73f0
void __fastcall PtInlReplaceExitGotos(FUNC* f);  // 0x10bc7470
TUPLE* __fastcall PtInlUpdateEntryParamList(FUNC* f, TUPLE* entryT, SBV* a, SBV* b, SBV* c, unsigned long mask);
    // 0x10bc7630
void __fastcall PtInlFindRemainderParams(FUNC* f, BLOCKLIST* list, SBV* a, SBV* b);  // 0x10bc7e10
void __fastcall PtInlParamsGenKill(FUNC* f, SBV* enclosing);  // 0x10bc7f90
void __fastcall PtInlSetEnclosingSym(SBV* set, SYM* s);  // 0x10bc84f0
SYM* __fastcall PtInlGetEnclosingSym(SBV* set, SYM* s);  // 0x10bc85e0
void __fastcall PtInlIterateParamSets(FUNC* f);  // 0x10bc8680
void __fastcall PtInlGetMinParamSets(FUNC* f, BLOCKLIST* list, SBV* a, SBV* b, SBV* c);  // 0x10bc8b60
void __fastcall PtInlCodeMotion(FUNC* f, BLOCKLIST** entries, unsigned long* count);  // 0x10bc91e0
void __fastcall PtInlCodeMotionEnd(FUNC* f, BLOCKLIST* entries);  // 0x10bc95c0
BLOCK* __fastcall PtInlCodeMotionPred(BLOCK* b);  // 0x10bc9690
void __fastcall PtInlCreateUniqueEntries(FUNC* f, BLOCKLIST** entries, unsigned long* count);  // 0x10bc96e0
void __fastcall PtInlCollapseEntryPoints(FUNC* f, BLOCKLIST** entries, unsigned long* count);  // 0x10bc9950
void __fastcall PtInlComputeReachingAddresses(FUNC* f);  // 0x10bc9aa0
int __fastcall PtInlCodeMotionCand(TUPLE* t);  // 0x10bc9fc0
int __fastcall PtInlCodeMotionCandTree(TUPLE* t, unsigned long* seen);  // 0x10bca030
int __fastcall PtInlIsConstantExpr(TUPLE* t);  // 0x10bca100
void __fastcall PtInlGetInstrEffect(TUPLE* t, SBV* use, SBV* def);  // 0x10bca140
int __fastcall PtInlMovableExpr(TUPLE* t, SBV* a, SBV* defs);  // 0x10bca800
int __fastcall PtInlRedefdExpr(TUPLE* t, SBV* defs);  // 0x10bca8c0
int __fastcall PtInlRedefdTree(TUPLE* t, SBV* defs);  // 0x10bca970
void __fastcall PtInlCopyExprToAllSuccs(TUPLE* t, BLOCK* blk, BLOCK* stop);  // 0x10bcabe0
void __fastcall PtInlCopyExprOneBlock(TUPLE* t, BLOCK* blk);  // 0x10bcac40
void __fastcall PtInlPropAssertion(TUPLE* cmp, SBV* set, BLOCK* blk, BLOCK* pred);  // 0x10bcace0
TUPLE* __fastcall PtInlAssertExpr(TUPLE* lhs, TUPLE* rhs, unsigned char cc, BLOCK* blk);  // 0x10bcaf20
BLOCK* __fastcall PtInlNewEntryBlock(FUNC* f, BLOCKLIST* el);  // 0x10bcb060
void __fastcall PtInlRedirectDeadCondBranches(BLOCK* blk, BLOCK* a, BLOCK* b);  // 0x10bcb1a0
void __fastcall PtInlRedirect(FUNC* f, ARC* e, BLOCK* nb);  // 0x10bcb240

// ---- question.obj
int __fastcall QuesNoJumpsNeeded(TUPLE* t);  // 0x10c5dc60
TUPLE* __fastcall QuestionLower(TUPLE* t);  // 0x10c5dd00
TUPLE* __fastcall FindSetccPattern(TUPLE* t, int doit, unsigned long* cost, int flag);  // 0x10c5dd50
TUPLE* __fastcall FindSbbPattern(TUPLE* t, int doit, unsigned long* cost, int flag);  // 0x10c5e470
int __fastcall QuesSccArmsSimple(TUPLE* armA, TUPLE* armB, int* swap, int doit);  // 0x10c5ebb0
int __fastcall QuesSbbArmsSimple(TUPLE* armA, TUPLE* armB, unsigned char* cc, int* swap, int doit);  // 0x10c5ec50

// ---- reader.obj
FUNC* __fastcall RdrReadProc(SSR_FUNC* ssr);  // 0x10bcb360
void __fastcall RdrGenerateThunk(FUNC* f, void (__fastcall* gen)(FUNC*, TUPLE*));  // 0x10bcb910
TUPLE* __fastcall RdrAddVolatileAssignment(TUPLE* instr, TUPLE* leaf, int isSrc);  // 0x10bcb9a0
TUPLE* __fastcall RdrInlineMemcmpFastIntrinsic(FUNC* f, TUPLE* call);  // 0x10bcbad0
void __fastcall RdrFinalCleanup(FUNC* f, TUPLE* first, int* pNoFpFlag);  // 0x10bccd00
void __fastcall RdrReadProcEnd(void);  // 0x10bce230
TUPLE* __fastcall RdrGetTuples(FUNC* f, TUPSTACK** pstk, TUPLE* tail, int scopeDepth, int top);  // 0x10bce2a0
void __fastcall RdrOpName(TUPSTACK** stk, NODE* n, FUNC* f);  // 0x10bd0030
void __fastcall RdrEmitPostList(TUPSTACK** pstk, NODE* n);  // 0x10bd01f0
TUPLE* __fastcall RdrGetEntrySymbol(TUPSTACK** pstk);  // 0x10bd05b0
void __fastcall RdrEntry(FUNC* f, TUPSTACK** pstk, NODE* n, enum RDRFUNCTYPE type);  // 0x10bd0630
void __fastcall RdrReturn(FUNC* f, TUPSTACK** pstk, NODE* n);  // 0x10bd0b00
void __fastcall RdrOpPushState(TUPSTACK** pstk, NODE* n);  // 0x10bd0dd0
void __fastcall RdrPragma(FUNC* f, TUPSTACK** pstk, NODE* n, TUPLE** pTail);  // 0x10bd1150
void __fastcall RdrOpIndex(TUPSTACK** pstk, NODE* n);  // 0x10bd1540
void __fastcall RdrOpField(TUPSTACK** pstk, NODE* n);  // 0x10bd16b0
void __fastcall RdrCompareOps(TUPSTACK** pstk, enum p1opcodes_e op);  // 0x10bd1990
void __fastcall RdrBinaryOps(TUPSTACK** pstk, enum p1opcodes_e op);  // 0x10bd1b10
void __fastcall RdrBinaryOp(TUPSTACK** pstk, unsigned opcode);  // 0x10bd1c10
void __fastcall RdrCheckBasedComp(TUPLE* a, TUPLE* b, int skipTypes);  // 0x10bd21c0
void __fastcall RdrUnaryOp(TUPSTACK** pstk, unsigned opcode);  // 0x10bd2250
void __fastcall RdrOpEqs(TUPSTACK** pstk, NODE* n);  // 0x10bd2300
void __fastcall RdrOpEq(TUPSTACK** pstk, unsigned opcode, NODE* n);  // 0x10bd2400
void __fastcall RdrAssign(TUPSTACK** pstk, NODE* n);  // 0x10bd2530
TUPLE* __fastcall RdrFixVolatileStore(TUPLE* t, TUPLE* store);  // 0x10bd2850
int __fastcall RdrProcessPushState(TUPLE* t, int* pFlag, FUNC* f);  // 0x10bd28f0
void __fastcall RdrHoistMbAssign(TUPSTACK** pstk);  // 0x10bd2990
TUPLE* __fastcall RdrExtract(TUPSTACK* s, TY ty, u32 size, TY flags, u8 align);  // 0x10bd2ab0
TUPLE* __fastcall RdrUnextract(TUPSTACK* s, u8* pAlign, u8* pAlign2);  // 0x10bd2da0
void __fastcall RdrFunction(TUPSTACK** pstk, NODE* n, int depth, FUNC* f, int kind, SSR* ssr);  // 0x10bd3050
TY __fastcall RdrGetUnextractType(TUPLE* t);  // 0x10bd4830
void __fastcall RdrFixLdObjArgs(TUPSTACK* s);  // 0x10bd48d0
TUPLE* __fastcall RdrFindDefSymFromTheInstr(TUPLE* t, SYM* sym);  // 0x10bd49e0
void __fastcall RdrProcessMbArg(TUPSTACK* s, FUNC* f);  // 0x10bd4a10
SSR* __fastcall RdrGetCallsiteToken(TUPSTACK** pstk);  // 0x10bd4fa0
TUPSTACK* __fastcall RdrRevArgs(TUPSTACK* s);  // 0x10bd5030
void __fastcall RdrArgument(TUPSTACK* s, NODE* n);  // 0x10bd50a0
int __fastcall RdrCallHasMbArg(TUPLE* call);  // 0x10bd5730
void __fastcall RdrEndOfExpr(TUPSTACK* s);  // 0x10bd57b0
int __fastcall RdrQOpArmShouldBeNull(TUPSTACK* s);  // 0x10bd5a00
void __fastcall RdrOverflowcheck(TUPSTACK** pstk);  // 0x10bd5aa0
void __fastcall RdrQuestionOp(TUPSTACK** pstk, TUPLE* t, NODE* n);  // 0x10bd5e30
unsigned char __fastcall RdrUnsafeQuestionArm(TUPLE* t);  // 0x10bd6a20
unsigned char __fastcall RdrUnsafeQuestionArm1(TUPLE* t);  // 0x10bd6a70
void __fastcall RdrOpThunkX(TUPSTACK** pstk, int depth, FUNC* f);  // 0x10bd6b00
TUPLE* __fastcall RdrPopArgSrc(TUPSTACK** pstk);  // 0x10bd73a0
void __fastcall RdrShortCircuit(TUPSTACK** pstk, TUPLE* t, NODE* n);  // 0x10bd7420
TUPLE* __fastcall RdrBitAccess(TUPSTACK* s, TY ty);  // 0x10bd7650
void __fastcall RdrMemcpy(TUPSTACK** pstk, NODE* n);  // 0x10bd7bf0
void __fastcall RdrTopStackHoistCalls(TUPLE* t, TUPSTACK* s);  // 0x10bd8030
void __fastcall RdrTLSAccess(TUPSTACK* s);  // 0x10bd80f0
u8 __fastcall RdrGetCondCode(TUPSTACK** pstk);  // 0x10bd82a0
TUPLE* __fastcall RdrRegenTupVal(TUPSTACK* s);  // 0x10bd8530
void __fastcall RdrTopStackCvts(TUPSTACK* s, TY ty, TY flags, enum p1opcodes_e op);  // 0x10bd88b0
void __fastcall RdrRemoveBaseComp(TUPLE* t);  // 0x10bd8fe0
void __fastcall RdrCheckLongAddrAux(TUPLE* t, int flag);  // 0x10bd90a0
TUPLE* __fastcall const_cvt(TUPLE* v, TY ty, TUPLE* where);  // 0x10bd9140
TUPSTACK* __fastcall RdrNewTupStack(void);  // 0x10bd9410
void __fastcall RdrTupStackPush(TUPSTACK** pstk, TUPLE* v);  // 0x10bd9470
TUPLE* __fastcall RdrTupStackPop(TUPSTACK** pstk);  // 0x10bd94c0
void __fastcall RdrTopStackMerge(TUPSTACK** pstk, TUPLE** a, TUPLE** b, int keepList);  // 0x10bd9510
TUPLE* __fastcall RdrTopStackDst(TUPSTACK* s);  // 0x10bd9620
TUPLE* __fastcall RdrTupStackGen(TUPSTACK* s, TUPLE* tail);  // 0x10bd9830
void __fastcall RdrInsertPrelist(TUPSTACK* s);  // 0x10bd98b0
void __fastcall RdrMergePrelists(TUPSTACK* s);  // 0x10bd9970
void __fastcall RdrAppendPostList(TUPSTACK* s);  // 0x10bd99d0
void __fastcall RdrHoistTupStack(TUPSTACK* s);  // 0x10bd9a30
void __fastcall RdrPreHoistTuples(TUPSTACK* s, TUPLE* t);  // 0x10bd9b30
void __fastcall RdrFreePreList(TUPSTACK* s);  // 0x10bd9b80
void __fastcall RdrFreePostList(TUPSTACK* s);  // 0x10bd9bf0
TUPLE* __fastcall RdrStrParam(FUNC* f, TUPLE* call, u32 size, NODE* n);  // 0x10bd9c60
void __fastcall RdrSetLocBlk(FUNC* f);  // 0x10bd9dc0
void __fastcall RdrAppendTuple(TUPSTACK* s, TUPLE* t);  // 0x10bd9e10
TUPLE* __fastcall RdrCmpToSub(TUPSTACK** pstk, TUPLE* t);  // 0x10bd9e40
int __fastcall RdrFixupBrokenMbarg(TUPLE* call, TUPSTACK* s);  // 0x10bda060
void __fastcall RdrFixupBrokenMballo(TUPSTACK* s);  // 0x10bda130
int __fastcall RdrIsFiberSafeCall(TUPLE* call);  // 0x10bda1a0
void __fastcall RdrTupStackPopFree(TUPSTACK* p);

// ---- regasg.obj
void __fastcall RegSimpleAssignBody(FUNC* f);  // 0x10bda210
void __fastcall RegAssignSrcs(TUPLE* t);  // 0x10bda4a0
void __fastcall RegAssignDsts(TUPLE* t);  // 0x10bda5c0
SYM* __fastcall RegAssign(TUPLE* leaf, TUPLE* t);  // 0x10bda7c0
SYM* __fastcall RegAssigned(unsigned long r, SYM* tmp);  // 0x10bdac90
int __fastcall RegFindPhysRegUse(TUPLE* t, unsigned long r, TUPLE** out);  // 0x10bdacc0
void __fastcall RegSpill(unsigned long r, TUPLE* cur, TUPLE* use);  // 0x10bdad70
void __fastcall RegRewriteBLTAppears(SYM* s, TUPLE* from);  // 0x10bdb180
void __fastcall RegBuildConflict(FUNC* f);  // 0x10bdb270
void __fastcall RegBuildGlobalConflict(FUNC* f);  // 0x10bdba20
void __fastcall RegResetRegMap(TUPLE* t);  // 0x10bdc830
void __fastcall RegFixConflict(TUPLE* t, unsigned long r);  // 0x10bdc8e0

// ---- rgn.obj
REGION* __fastcall RgnMakeRegion(int kind, TUPLE* t, int num, REGION* parent);  // 0x10bdcd90
void __fastcall RgnPushRegionChild(REGION* parent, REGION* child);  // 0x10bdce00
void __fastcall RgnCreateAndPushTry(int num, TUPLE* t);  // 0x10bdce40
void __fastcall RgnPopTry(int unused, TUPLE* t);  // 0x10bdce90
void __fastcall RgnPopExcept(TUPLE* t);  // 0x10bdcee0
void __fastcall RgnPopFinally(TUPLE* t);  // 0x10bdcf30
void __fastcall RgnCreateAndPushRoot(FUNC* f);  // 0x10bdcfa0
void __fastcall RgnCreateRegionTree(FUNC* f);  // 0x10bdd000
int __fastcall RgnIs1ContainedBy2(REGION* a, REGION* b);  // 0x10bdd3d0
int __fastcall RgnIs1DominatedBy2(REGION* a, REGION* b);  // 0x10bdd420
void __fastcall RgnPropagateRegionInfo(FUNC* f);  // 0x10bdd7d0
TUPLE* __fastcall RgnBacktrackFromLabelForRgnTup(TUPLE* label);  // 0x10bdd900
TUPLE* __fastcall RgnBacktrackFromInstrForRgnTup(TUPLE* t);  // 0x10bdd970
void __fastcall RgnCleanupInitialEh(FUNC* f);  // 0x10bdd9e0
void __fastcall RgnCleanupTransfer(FUNC* f, TUPLE* t);  // 0x10bddb80
void __fastcall RgnCleanupNewStatesHelper(TUPLE* t, REGION* newr, REGION* oldr);  // 0x10bde060
void __fastcall RgnCleanupNewStates(FUNC* f, TUPLE* t);  // 0x10bde170
void __fastcall RgnTranslateTry(REGION* r);  // 0x10bde290
void __fastcall RgnTranslateFilter(REGION* r);  // 0x10bde340
void __fastcall RgnTranslateExcept(REGION* r);  // 0x10bde3b0
void __fastcall RgnRemoveOpleave(FUNC* f, int unused);  // 0x10bde400

// ---- riscify.obj
TUPLE* __fastcall RegnumFindInLeafList(unsigned long regnum, TUPLE* list);  // 0x10c5ecd0
TUPLE* __fastcall RiscUndoOne(TUPLE* t, int* changed, int unused);  // 0x10c5ecf0

// ---- sched.obj
void __fastcall Schedule(FUNC* f, int unused);  // 0x10c71dc0
void __fastcall SchComputeStaticPriority(DAGGRAPH* g);  // 0x10c71f00
void __fastcall SchSchedGraph(DAGGRAPH* g);  // 0x10c720d0
int __fastcall SchSelectInstrs(unsigned int a);  // 0x10c722c0
void __fastcall SchAddToReadyList(DAGNODE* n);  // 0x10c72490
void __fastcall SchRemoveFromReadyList(DAGNODE* n);  // 0x10c72520
void __fastcall SchResortReadyList(void);  // 0x10c72570
TUPLE* __fastcall SchBlockTail(TUPLE* begin);  // 0x10c725c0
int __fastcall SchNeedSchedule(TUPLE* begin, TUPLE* end);  // 0x10c72650
void __fastcall SchRemoveDag(DAGNODE* n);  // 0x10c726b0

// ---- schedmd.obj
void __fastcall SchmdInitialize(FUNC* f);  // 0x10c5eee0
void __fastcall SchmdAdjustProEpi(FUNC* f);  // 0x10c5f000
int __fastcall SchmdStackDefInFirstBlk(TUPLE* t);  // 0x10c5f490
void __fastcall SchmdRestoreProEpi(FUNC* f);  // 0x10c5f510
int __fastcall SchmdDagLatency(DAGNODE* n);  // 0x10c5f6a0
int __fastcall SchmdInstrFuncUnitID(TUPLE* t);  // 0x10c5f6e0
short __fastcall SchmdGetP6FuncUnit(DAGNODE* n, DAGNODE** ready, int nready);  // 0x10c5f710
void __fastcall SchmdComputeDynamicPriority(DAGNODE* n, unsigned int stamp);  // 0x10c5f7c0
int __fastcall SchmdNeedToCheckTrueDep(TUPLE* t);  // 0x10c5f870
void __fastcall SchmdAdjustRegTrueDepStall(DAGEDGE* e, SYM* a, SYM* b);  // 0x10c5f8e0
int __fastcall SchmdDepIsBreakable(DAGEDGE* e);  // 0x10c5f930
TUPLE* __fastcall SchmdFindAGI(TUPLE* producer, TUPLE* consumer, SYM** reg);  // 0x10c60050
int __fastcall SchmdBadForFPSch(DAGNODE* n, int unused, DAGNODE* m, TUPLE* t);  // 0x10c60150
int __fastcall SchmdBreakDep(DAGEDGE* e);  // 0x10c601e0
void __fastcall SchmdAdjustRegOutputDepStall(SYM* sym, DAGEDGE* e);  // 0x10c608f0
int __fastcall SchmdPseudoCCDef(TUPLE* leaf, TUPLE* endPrev, TUPLE* startPrev);  // 0x10c60940
void __fastcall SchmdFindCBranchDep(DAGNODE* a, DAGNODE* b);  // 0x10c609d0
int __fastcall SchmdAdjustDagLatency(DAGNODE* n);  // 0x10c60ab0
TUPLE* __fastcall SchmdBlockTailForPreSched(TUPLE* t, TUPLE* unused);  // 0x10c60cb0
int __fastcall SchmdBlockNeedPreSchedule(TUPLE* start, TUPLE* end);  // 0x10c60d20
void __fastcall SchmdBuildFPTrueDep(DAGNODE* start, DAGNODE* end);  // 0x10c60dd0
void __fastcall SchmdShiftOPParenDep(DAGNODE* n, SYM* s);  // 0x10c60f00

// ---- sdsu.obj
TUPLE* __fastcall SduReplicateDeftree(TUPLE* leaf, TUPLE* user, TUPLE** first, TUPLE** last);  // 0x10bde700
int __fastcall cant_replicate(TUPLE* leaf);  // 0x10bde860
void __fastcall SduRemoveBLTUse(TUPLE* t, TUPLE* leaf);  // 0x10bdea90
TUPLE* __fastcall SduRemoveNoEffectLeaf(TUPLE* leaf);  // 0x10bdf2b0
int __fastcall SduCheckSafeToRemoveDst(TUPLE* leaf, TUPLE* t);  // 0x10bdf4e0
int __fastcall SduCheckSafeToRemove(TUPLE* t, TUPLE* leaf);  // 0x10bdf550
void __fastcall SduHoistTuple(TUPLE* t);  // 0x10bdf5b0
void __fastcall SduRemoveTuple(TUPLE* t);  // 0x10bdf740
int __fastcall SduTreeHasSideEffect(TUPLE* t);  // 0x10bdf900
void __fastcall SduMoveTreeAfter(TUPLE* where, TUPLE* root);  // 0x10bdf980
TUPLE* __fastcall SduMoveExpr(TUPLE* t);  // 0x10bdfa60
void __fastcall SduRemoveTree(TUPLE* t);  // 0x10bdfad0
int __fastcall remove_tmpreg(TUPLE* t, TUPLE* leaf);  // 0x10bdfbb0
int __fastcall removesym(SYM* s);  // 0x10bdfd40
TUPLE* __fastcall SduTreeTop(TUPLE* t);  // 0x10bdfda0
TUPLE* __fastcall SduTreeRoot(TUPLE* t);  // 0x10bdfe90
int __fastcall SduTreeQuerySideEffect2(TUPLE* t);  // 0x10bdff40
int __fastcall SduHasMballo(TUPLE* t, int depth);  // 0x10bdffd0
int __fastcall SduHoistArgs(TUPLE* call, TUPLE* limit);  // 0x10be0040
void __fastcall SduUnnestTrees(FUNC* f);  // 0x10be0220

// ---- sehgen.obj
void __fastcall EhgStartupSehCodegen(FUNC* f);  // 0x10c60fc0
TUPLE* __fastcall gen_sehPrologCall(TUPLE* where, int size);  // 0x10c61110
SSR* __fastcall SehMDGetEhHandler(void);  // 0x10c61360
TUPLE* __fastcall gen_sehentry(TUPLE* where, int first);  // 0x10c613c0
TUPLE* __fastcall gen_sehexit(TUPLE* where);  // 0x10c61820
TUPLE* __fastcall gen_seh(TUPLE* t);  // 0x10c61920
TUPLE* __fastcall seh_FindContainingFinally(TUPLE* t);  // 0x10c62230
TUPLE* __fastcall seh_setjmp(TUPLE* t, TUPLE** a, TUPLE** b, TUPLE** c);  // 0x10c62270
void __fastcall emit_scopetable(void);  // 0x10c624f0
void __fastcall SehEmitCookieRecord(FUNC* f, int*** pp);  // 0x10c627b0
void __fastcall ExceptUpdateEsp(TUPLE* where);  // 0x10c62a40

// ---- sehgenw.obj
void __fastcall WvmPostProcessSEH(FUNC* f);  // 0x10c89880
void __fastcall WvmEHTransformCatch(TUPLE* unused, TUPLE* before, TUPLE* catchT, int depth);  // 0x10c89f00
void __fastcall ComEHTryCatchFinallyTransform(FUNC* f);  // 0x10c8a1b0
SYM* __fastcall WvmEHMakeVar(const char* name, int sclass, int ty, int idx);  // 0x10c8a430
TUPLE* __fastcall WvmEhMakeComCall(TUPLE* dst, const unsigned short* name, TUPINSERTFN insert, TUPLE* where);
    // 0x10c8a4c0
TUPLE* __fastcall WvmEhMakeCrtCall(TUPLE* dst, int idx, TUPINSERTFN insert, TUPLE* where);  // 0x10c8a5c0
void __fastcall WvmEHTransformUnmanagedHandler(TUPLE* t, EHTRY* try_, EHCATCH* c);  // 0x10c8a650
EHTRY* __fastcall TCFinTry(void);  // 0x10c8b8f0
EHAUX* __fastcall TCFinCatch(void);  // 0x10c8b910
EHAUX* __fastcall TCFgetCatch(void);  // 0x10c8b930
EHFINALLY* __fastcall TCFinFinally(void);  // 0x10c8b960
void __fastcall TCFpushTry(EHTRY* rec);  // 0x10c8b980
void __fastcall TCFpushCatch(EHAUX* rec);  // 0x10c8b9c0
void __fastcall TCFpushFinally(EHFINALLY* rec);  // 0x10c8ba00
void __fastcall TCFpushSEH(SEHINFO* rec);  // 0x10c8ba40
SEHINFO* __fastcall TCFenclosingSEHTry(void);  // 0x10c8ba80
SEHINFO* __fastcall TCFenclosingSEHTryOrHandler(void);  // 0x10c8bab0
void __fastcall ComEhPostprocess(FUNC* f);  // 0x10c8bae0
int __fastcall ComEHState(void);  // 0x10c8bfb0
int __fastcall ComEHStatePush(void);  // 0x10c8bfd0
void __fastcall ComEhRecalcStates(FUNC* f);  // 0x10c8c020
TUPLE* __fastcall ExceptPrevInstrOrLab(TUPLE* t);  // 0x10c8c4b0
void __fastcall ExceptInsertScopeExit(TUPLE* t, TUPLE* cs, TUPLE* scope, TUPLE* scope2);  // 0x10c8c4e0
TUPLE* __fastcall ExceptMakeScopeExit(TUPINSERTFN insert, TUPLE* where, TUPLE* label);  // 0x10c8c8c0
void __fastcall WvmEHLoInit(void);  // 0x10c8c930
int __fastcall WvmEhReachable(int state, int target);  // 0x10c8c9a0
TUPLE* __fastcall WvmEhMakeFault(FUNC* f, TUPLE* where, TUPLE* param);  // 0x10c8c9e0
TUPLE* __fastcall WvmEhMakeTryForFault(int state);  // 0x10c8ca60
TUPLE* __fastcall WvmEhSetDtorFlag(EHINFO* e, int value, TUPINSERTFN insert, TUPLE* where);  // 0x10c8cac0
int __fastcall WvmEhCloseState(int state, TUPLE* where);  // 0x10c8cb50
TUPLE* __fastcall WvmEhStateChange(int from, TUPLE* t, int to);  // 0x10c8cc70
void __fastcall WvmEhStatesToTryFaults(FUNC* f);  // 0x10c8ce60
void __fastcall WvmEhMoveCodeOut(TUPLE* first, TUPLE* before, TUPLE* after);  // 0x10c8d2a0
void __fastcall WvmEhRealignClauses(FUNC* f);  // 0x10c8d2f0
void __fastcall WvmSplitTryFault(TUPLE* tryT, TUPLE* br, TUPLE* lab);  // 0x10c8d420
void __fastcall WvmEhgSetUnknownEhState(FUNC* f);  // 0x10c8d5b0
void __fastcall WvmEhgPropagateEhState(FUNC* f);  // 0x10c8d5e0
int __fastcall WvmEhgPropagateEhStateTup(TUPLE* sref, TUPLE* t);  // 0x10c8d780
void __fastcall WvmEhCreateRetStubs(RETSTUB* first, FUNC* f, RETSTUB* stubs);  // 0x10c8d7e0

// ---- sizeext.obj
void __fastcall Sizeext(FUNC* f);  // 0x10c65000
void __fastcall SizeextTuple(TUPLE* t);  // 0x10c650f0
void __fastcall SizeextExtendTupleDst(TUPLE* t, TUPLE* dst, SYM* wide);  // 0x10c651f0
int __fastcall SizeextRegLiveNoConflict(TUPLE* t, TUPLE* dst, SYM* reg, SYM* orig);  // 0x10c65240

// ---- sizemd.obj
int __fastcall InstrInterferesCondCode(TUPLE* t);  // 0x10c62ae0
void __fastcall SmdDoI64MulPeep(TUPLE* t);  // 0x10c62b50
int __fastcall InstrFixesPartialStall(TUPLE* t, SYM* s);  // 0x10c62cb0
void __fastcall FindPartialStallInExpr(TUPLE* t, SYM* s);  // 0x10c62d90
void __fastcall FindPartialStallInSrcs(TUPLE* t, SYM* s);  // 0x10c63020
void __fastcall FindPartialStallInRegSrc(TUPLE* t, TUPLE* leaf, SYM* s);  // 0x10c630f0
void __fastcall SmdFixPartialStalls(FUNC* f);  // 0x10c631f0
int __fastcall SmdCanResizeReg(SYM* s, int a, int size);  // 0x10c63320
int __fastcall SmdResizeWorthIt(TUPLE* t, int size);  // 0x10c63350
void __fastcall SmdByteSwitch(struct casenode_st* cases, TUPLE* t, int n);  // 0x10c63600
unsigned char __fastcall SmdShortenLogicalCandidate(TUPLE* t, int* size, int* shift);  // 0x10c63760
void __fastcall SmdDoShortenLogical(TUPLE* t, int size, int shift);  // 0x10c63a10
int __fastcall SmdRemoveHiGarbage(TUPLE* t);  // 0x10c63af0

// ---- sizeopt.obj
void __fastcall SizeOpt(FUNC* f);  // 0x10be0340
void __fastcall SizeOptBlock(BLOCK* b);  // 0x10be03b0
int __fastcall SzoHiZero(BLOCK* b);  // 0x10be0400
int __fastcall SzoHiGarbage(BLOCK* b);  // 0x10be0710
void __fastcall SzoShortenToWord(BLOCK* b);  // 0x10be0ae0
int __fastcall SzoResizeCmp(TUPLE* user, TUPLE* cond);  // 0x10be0bf0
int __fastcall SzoUnnecessaryConvert(TUPLE* t);  // 0x10be0ed0
void __fastcall SzoRemoveOp(TUPLE* t);  // 0x10be0fb0
int __fastcall SzoInstrChangeable(TUPLE* t, int size);  // 0x10be11e0
int __fastcall SzoInstrPropagatesHiGarbage(TUPLE* t);  // 0x10be1360
int __fastcall SzoLeafChangeable(TUPLE* leaf, int size);  // 0x10be13c0
void __fastcall SzoResizeInstr(TUPLE* t, int size);  // 0x10be1580
void __fastcall SzoSetHiZero(TUPLE* t, int n);  // 0x10be16e0
void __fastcall SzoResetLeafHiZero(TUPLE* leaf);  // 0x10be1730
int __fastcall SzoInstrHiZero(TUPLE* t);  // 0x10be1780
int __fastcall SzoBaseLeafHiZeros(TUPLE* leaf);  // 0x10be1920
int __fastcall SzoLeafHiZero(TUPLE* leaf);  // 0x10be1950
int __fastcall SzoHiZeros(TUPLE* leaf);  // 0x10be1980
int __fastcall SzoInstrSrc1HiGarb(TUPLE* t);  // 0x10be1a20
int __fastcall SzoInstrHiSignExtensionOfLo16(TUPLE* t);  // 0x10be1af0
int __fastcall SzoInstrHiSignExtensionOfLo8(TUPLE* t);  // 0x10be1b60
int __fastcall SzoLeafHiSignExtensionOfLo8(TUPLE* leaf);  // 0x10be1bd0
int __fastcall SzoLeafHiSignExtensionOfLo16(TUPLE* leaf);  // 0x10be1c30
int __fastcall SzoUnsignedCC(TUPLE* t);  // 0x10be1c90
TUPLE* __fastcall SzoMakeRetypeLeaf(TUPLE* leaf, unsigned short ty, int off);  // 0x10be1cd0
TUPLE* __fastcall SzoRetypeLeaf(TUPLE* leaf, unsigned short ty, int off);  // 0x10be1db0
int __fastcall SzoReplace(TUPLE* instr, TUPLE* old, TUPLE* nw, SZOREPLFN fn);  // 0x10be1ed0
int __fastcall SzoWantInt64Switch(struct casenode_st* cases, TUPLE* t);  // 0x10be20a0
int __fastcall SzoInt64Switch(struct casenode_st* cases, TUPLE* sw, TUPLE* target, __int64 v1, __int64 v2, __int64 v3, __int64 v4);
    // 0x10be2190

// ---- ssa_alias.obj
int __fastcall SsaOptHshAliasedSym(TUPLE* t);  // 0x10be3c00
int __fastcall SsaOptHshRegOrUnaliasedSym(SYM* s);  // 0x10be3ca0
TUPLE* __fastcall SsaDeriveLvalDef(TUPLE* l);  // 0x10be3d50
int __fastcall SsaOptHshLeaf(TUPLE* t);  // 0x10be3d90
int __fastcall SsaOptHshIndirBase(TUPLE* t);  // 0x10be3e90
int __fastcall SsaDetermineIndirBucket(TUPLE* t);  // 0x10be3ee0
int __fastcall SsaOptHshIndir(TUPLE* t);  // 0x10be3f30
OPTRENAME* __fastcall SsaOptTos(int hsh, TUPLE* l);  // 0x10be4000
OPTRENAME** __fastcall SsaObtainStackAndBv(TUPLE* l, TUPLE* instr, SBV** bv);  // 0x10be40a0
OPTRENAME* __fastcall SsaOptPushDef(TUPLE* l, int ctx, TUPLE* instr, int hsh, BLOCK* blk);  // 0x10be41a0
OPTRENAME* __fastcall SsaOptMaintainAssociateSet(TUPLE* l, TUPLE* instr, int hsh, OPTRENAME* n, OPTRENAME* prev, BLOCK* blk);
    // 0x10be42e0
OPTRENAME* __fastcall SsaOptCheckAssociateDef(OPTRENAME* list, TUPLE* l, TUPLE* instr, BLOCK* blk, int hsh);
    // 0x10be4600
void __fastcall SsaOptInsertRho(TUPLE* l, TUPLE* instr, OPTRENAME* list, BLOCK* blk);  // 0x10be4840
void __fastcall SsaLoptTerminatePartials(BLOCK* blk, int unused);  // 0x10be4b90
void __fastcall SsaOptWireRvalUse(TUPLE* l, TUPLE* instr, int hsh, BLOCK* blk, OPTRENAME* node);  // 0x10be4ca0
int __fastcall SsaDefThroughEquiv(TUPLE* l, TUPLE* instr, BLOCK* blk);  // 0x10be4d10
void __fastcall SsaLoptRenameRval(TUPLE* l, TUPLE* instr, BLOCK* blk, int flag);  // 0x10be4e10
void __fastcall SsaThreadKillActions(TUPLE* instr, OPTRENAME* thread, int ctx);  // 0x10be4f90
int __fastcall SsaOptIgnoreOperation(TUPLE* t);  // 0x10be5140
void __fastcall SsaOptKillWithRegSet(TUPLE* rs, TUPLE* instr, BLOCK* blk);  // 0x10be51c0
void __fastcall SsaOptKillWith(KILLACT* k);  // 0x10be5280
void __fastcall SsaOptKillWithCall(TUPLE* call, BLOCK* blk);  // 0x10be52b0
void __fastcall SsaKillCurrentUnaliasedScalars(TUPLE* l);  // 0x10be53a0
void __fastcall SsaKillCurrentAliasedScalars(TUPLE* l);  // 0x10be5440
void __fastcall SsaOptKillReaching(TUPLE* instr, BLOCK* blk);  // 0x10be5540
void __fastcall SsaLoptRenameInstrUnaliased(TUPLE* instr, BLOCK* blk, int flag);  // 0x10be55f0
void __fastcall SsaOptEnd(BLOCK* blk, int unused1, int unused2);  // 0x10be5770
void __fastcall SsaOptPutPhiInTupleStream(TUPLE* phi, BLOCK* blk, int flag);  // 0x10be5ab0
TUPLE* __fastcall SsaOptMakeSimplePhiNode(TUPLE* leaf, BLOCK* blk);  // 0x10be5b10
void __fastcall SsaOptInstantiateHshNoPhi(BLOCK* unused, BLOCK* blk, OPTRENAME* n, int flag);  // 0x10be5b90
void __fastcall SsaGoptPageInPhis(BLOCK* blk, BLOCK* unused, int flag);  // 0x10be5c80
OPTRENAME* __fastcall SsaGoptProbeTos(TUPLE* instr, BLOCK* blk);  // 0x10be5f80
OPTRENAME* __fastcall SsaGoptPopDef(TUPLE* l, TUPLE* instr, BLOCK* blk);  // 0x10be6020
void __fastcall SsaOptRenamePhiArg(TUPLE* phi, int idx);  // 0x10be6120
void __fastcall SsaGoptRenamePhis(ARC* a);  // 0x10be6190
void __fastcall SsaLoptPushEntryTup(TUPLE* entry, BLOCK* blk, int unused);  // 0x10be61f0
void __fastcall SsaLoptRename(FUNC* f, int unused, int flag);  // 0x10be62a0
void __fastcall SsaGoptCseWithPhi(BLOCK* blk, TUPLE* instr, TUPLE* leaf, OPTRENAME* node);  // 0x10be64a0
void __fastcall SsaGoptRenameOperation(TUPLE* instr, BLOCK* blk);  // 0x10be6550
void __fastcall SsaGoptRenameLvals(BLOCK* blk, TUPLE* instr, int flag);  // 0x10be65d0
void __fastcall SsaGoptRenameRval(BLOCK* blk, TUPLE* instr, TUPLE* leaf, int flag);  // 0x10be6730
void __fastcall SsaGoptRenameRvals(BLOCK* blk, TUPLE* instr, int flag);  // 0x10be6850
OPTRENAME* __fastcall SsaGoptPopTup(TUPLE* instr, BLOCK* blk);  // 0x10be69d0
OPTRENAME* __fastcall SsaGoptPopUnaliased(TUPLE* instr, BLOCK* blk);  // 0x10be6b30
void __fastcall SsaOptPop(BLOCK* blk, int flag);  // 0x10be6b80
void __fastcall SsaGoptOptimize(BLOCK* blk, int unused, int flag);  // 0x10be6c60
void __fastcall SsaGoptResetStack(int unused);  // 0x10be6de0
void __fastcall SsaGoptPushEntry(FUNC* f, int unused);  // 0x10be6e40
void __fastcall SsaGoptRename(FUNC* f, int a, int unused);  // 0x10be6f10
void __fastcall SsaOptRenameInit(FUNC* f, int unused);  // 0x10be6f70
void __fastcall SsaRealloc(int unused);  // 0x10be7100
void __fastcall SsaPotentialPRE(TUPLE* x, TUPLE* leaf);  // 0x10be71c0
void __fastcall SsaEditEdge(TUPLE* l, TUPLE* instr);  // 0x10be71f0
void __fastcall SsaGoptPartial(FUNC* f);  // 0x10be7270
void __fastcall SsaMarkInitialUselessPhis(FUNC* f);  // 0x10be73f0
int __fastcall SsaMarkWeb(TUPLE* phi, SBV* seen);  // 0x10be7450
void __fastcall SsaMarkWebsOfUselessPhis(BLOCK* b, SBV* seen);  // 0x10be74e0
void __fastcall SsaRemoveDeadPhis(FUNC* f);  // 0x10be75b0
void __fastcall SsaPartiallyAvailable(FUNC* f, int unused);  // 0x10be7620
void __fastcall SsaOptInitializeInstr(TUPLE* instr, int unused);  // 0x10be76a0
void __fastcall SsaOptInitialize(FUNC* f, int* ssatosOut, int* hasMerge, int unused);  // 0x10be77f0
void __fastcall SsaIncreaseCurrentVarLimit(void);  // 0x10be7a40
void __fastcall SsaPostPass(FUNC* f, int unused1, int unused2);  // 0x10be7ad0
void __fastcall SsaOptShit(FUNC* f, int unused1, int unused2);  // 0x10be7c00
void __fastcall SsaOptIncludeAllUnaliasedUses(FUNC* f);  // 0x10be7d40
void __fastcall SsaAddUse(unsigned ord, TUPLE** slot, TUPLE* instr);  // 0x10be8260
void __fastcall SsaRemoveAllUses(TUPLE* instr);  // 0x10be82d0
void __fastcall SsaAddAllUses(TUPLE* instr);  // 0x10be8350
void __fastcall SsaComputeForwardVectSizes(BLOCK* b);  // 0x10be8390
void __fastcall SsaAllocateForwardVects(void);  // 0x10be8490
void __fastcall SsaFillForwardVects(FUNC* f);  // 0x10be84e0
void __fastcall SsaComputeForwardEdges(FUNC* f);  // 0x10be85d0

// ---- ssa_core.obj
void __fastcall SsaDeriveDomTree(BLOCK* b);  // 0x10be24c0
void __fastcall SsaConstructIDF(FUNC* f, int n);  // 0x10be2630
void __fastcall SsaInsertVirtualDominanceFrontier(int kind, BLOCK* b, int n);  // 0x10be28a0
void __fastcall SsaColor(FUNC* f);  // 0x10be2b30
void __fastcall SsaSetContainingBlocks(FUNC* f);  // 0x10be2be0
void __fastcall SsaClearContainingBlocks(FUNC* f);  // 0x10be2c20
void __fastcall SsaClearPhiVisited(FUNC* f);  // 0x10be3010

// ---- ssa_seh.obj
REGION* __fastcall SsaFindContainingSehTry(TUPLE* t);  // 0x10be3060
int __fastcall SsaSehCollectUseFromDef(TUPLE* def, SSAUSENODE** list, SBV* visited, int* count);  // 0x10be30c0
int __fastcall SsaDefIsTryWithExcept(REGION* r, REGION** except);  // 0x10be32c0
int __fastcall SsaReachesThroughHandler(REGION* a, REGION* b, REGION* c);  // 0x10be3300
int __fastcall SsaDefReachesAsynchronously(TUPLE* def, TUPLE* use, TUPLE* x);  // 0x10be3350
int __fastcall SsaTryRegionLCA(TUPLE* t, REGION* handler, REGION* tryRegion);  // 0x10be3490
int __fastcall SsaOptimizeWriteThru(TUPLE* t, REGION* handler, TUPLE* leaf, int force);  // 0x10be3510
void __fastcall SsaSehMarkWriteThru(unsigned key, REGION* r);  // 0x10be35c0
void __fastcall SsaBasedGnarlyEhDefTD(TUPLE* a, TUPLE* instr, TUPLE* leaf);  // 0x10be3660
void __fastcall SsaDeriveWriteThroughScalarsTD(FUNC* f);  // 0x10be37f0

// ---- ssapeeps.obj
int __fastcall PpSsaMdCanDelete(TUPLE* t);  // 0x10ccf200
int __fastcall PpSsaLeafIsImm8(TUPLE* leaf);  // 0x10ccf250
int __fastcall PpSsaMdConstSubstWorthIt(TUPLE* instr, TUPLE* leaf, TUPLE* def);  // 0x10ccf290
int __fastcall PpSsaMdSubstWorthIt(TUPLE* instr, TUPLE* leaf, TUPLE* def);  // 0x10ccf3d0
int __fastcall PpSsaMdSubstPreventsTailMerge(TUPLE* instr, TUPLE* unused);  // 0x10ccf440
int __fastcall PpSsaIsTailMergeCand(TUPLE* a, TUPLE* b);  // 0x10ccf4d0
void __fastcall SsaPeepsMd(FUNC* f);  // 0x10ccf590
int __fastcall CleanSsaMdSubstMem(TUPLE* t, BLOCK* b, TUPLE* leaf, unsigned int* in);  // 0x10ccf780
int __fastcall CleanSsaMdSubstConst(TUPLE* t, BLOCK* b, TUPLE* leaf, unsigned int* in);  // 0x10ccf900
int __fastcall CleanSsaMdIsRedundantLoad(TUPLE* t, BLOCK* b, unsigned int* in);  // 0x10ccf9a0
void __fastcall CleanSsaMdUpdateSets(TUPLE* t);  // 0x10ccfd70
int __fastcall CleanSsaDependsOnRiscified(TUPLE* t);  // 0x10cd0200
void __fastcall CleanSsaMarkDependsOnRiscified(TUPLE* t);  // 0x10cd02a0

// ---- ssapeepscommon.obj
void __fastcall PpSsaDeadStores(FUNC* f);  // 0x10ccbd30
int __fastcall PpSsaIndir1Covers2(TUPLE* a, TUPLE* b);  // 0x10ccbd60
STNODE* __fastcall PpSsaStCollectCandidates(FUNC* f);  // 0x10ccbea0
int __fastcall PpSsaStKillDead(FUNC* f, STNODE* cands);  // 0x10ccc2c0
int __fastcall PpSsaRemoveDummyAssign(TUPLE* t, TUPLE** pnext);  // 0x10cccc90
int __fastcall PpSsaRegCopy(TUPLE* t, TUPLE** pnext);  // 0x10cccce0
int __fastcall PpSsaIndirLoad(TUPLE* t, TUPLE** pnext);  // 0x10ccce90
int __fastcall PpSsaIndirStore(TUPLE* t, TUPLE** pnext);  // 0x10ccd5e0
void __fastcall PpSsaCreateSideEffect(TUPLE* leaf, TUPLE* instr);  // 0x10ccd8b0
void __fastcall PpSsaTupRemove(TUPLE* t);  // 0x10ccd960
TUPLE* __fastcall PpSsaDefInRange(TUPLE* from, TUPLE* to, TUPLE* leaf);  // 0x10ccdb70
int __fastcall PpCanPropagateForwardStep(TUPLE* leaf, BLOCK* b);  // 0x10ccdc40
int __fastcall PpCanPropagateForward(TUPLE* leaf, TUPLE* def, TUPLE* use);  // 0x10ccdca0
int __fastcall PpDstUse(TUPLE* instr, TUPLE* leaf);  // 0x10ccdfb0
void __fastcall PpSsaTupExtendSrc(TUPLE* leaf, TUPLE* unused);  // 0x10cce010
void __fastcall PpSsaTupReplaceSrc(TUPLE* instr, TUPLE* newLeaf, TUPLE* oldLeaf);  // 0x10cce080
int __fastcall PpSsaTupDominatesIndir(TUPLE* a, TUPLE* b, unsigned long unused, TUPLE* mem);  // 0x10cce100
int __fastcall PpSsaDefInSdsuChain(TUPLE* leaf);  // 0x10cce210
void __fastcall CleanSsaBegin(FUNC* f);  // 0x10cce260
void __fastcall CleanSsaEnd(FUNC* f);  // 0x10cce3b0
void __fastcall CleanSsaComputeGlobalInfo(FUNC* f);  // 0x10cce440
void __fastcall CleanSsaCollectLocalInfo(FUNC* f);  // 0x10cce550
void __fastcall CleanSsaOpt(FUNC* f);  // 0x10cce810
unsigned int __fastcall CleanSsaMakeSet(TUPLE* leaf, unsigned int def);  // 0x10cceb60
void __fastcall CleanSsaAddToSet(unsigned int a, unsigned int b, TUPLE* unused);  // 0x10cceba0
void __fastcall CleanSsaMakeSubset(unsigned int parent, unsigned int sub, TUPLE* leaf);  // 0x10ccebd0
TUPLE* __fastcall CleanSsaSearchSetForIntConst(unsigned int set);  // 0x10ccec30
int __fastcall CleanSsaProveDef1Eq2(unsigned int size, unsigned int def1, unsigned int def2, unsigned int unused);
    // 0x10ccec70
int __fastcall CleanSsaProveDef1EqLeaf(unsigned int set, unsigned int def, unsigned int size, TUPLE* leaf);
    // 0x10cced90
int __fastcall CleanSsaHandleRedundantLoad(TUPLE* t, unsigned int def);  // 0x10ccef20
int __fastcall CleanSsaOtherDstsHaveNoSsaUses(TUPLE* t, TUPLE* skip);  // 0x10ccef90
int __fastcall PpSsaRematerialize(TUPLE* t, TUPLE** pnext);  // 0x10ccefe0

// ---- sse.obj
void __fastcall SseFloatToXmm(FUNC* f);  // 0x10c654d0
int __fastcall SseInitTup(FUNC* f);  // 0x10c655c0
EXPRTREE* __fastcall SseBuildExprList(FUNC* f, int mix);  // 0x10c656d0
void __fastcall SseExprSearch(TUPLE* t, EXPRTREE* e, int top);  // 0x10c65800
void __fastcall SseFindNearbyMix(void);  // 0x10c658f0
void __fastcall SseMarkXfyTup(FUNC* f, EXPRTREE* chain);  // 0x10c659a0
void __fastcall SseDoXfyTup(TUPLE* t, int all);  // 0x10c65a50
void __fastcall SseXfyTup(FUNC* f);  // 0x10c65bf0
u16 __fastcall SseRetypeOpr(TUPLE* opr, u16 cls);  // 0x10c65c20
void __fastcall SseInsertConvert(TUPLE* t, TUPLE* opr);  // 0x10c65c90
void __fastcall SseAddSym(TUPLE* opr, int num, unsigned isDef);  // 0x10c65d90
void __fastcall SsePeep(FUNC* f);  // 0x10c65e30
void __fastcall SseTypeExpr(EXPRTREE* e, int inlineAsmOk, int mode3, int flag);  // 0x10c66020
void __fastcall SseXfyCheckUses(TUPLE* t, TUPLIST* uses);  // 0x10c66590
void __fastcall SseInlXfy(SYM* syms, TUPLE* start);  // 0x10c66830
char* __fastcall SseGetLibmFuncName(u16 in);  // 0x10c66880
void __fastcall SseXfyExpr(EXPRTREE* e, int mode3, int flag);  // 0x10c66ad0
void __fastcall SseExprFloatToXmm(TUPLE* t, int mode3);  // 0x10c66b20
void __fastcall SseElimIntrinConverts(FUNC* f);  // 0x10c66b70
void __fastcall SseElimOneIntrinConverts(TUPLE* t);  // 0x10c66bb0

// ---- stack.obj
void __fastcall StkStackAlloc(FUNC* f);  // 0x10be8640
void __fastcall StkAllocateSecurityCookie(void);  // 0x10be8880
void __fastcall StkAllocateLocals(FUNC* f, int doAuto);  // 0x10be88e0
void __fastcall StkAllocateInstrLocals(TUPLE* t, int doAuto);  // 0x10be8ac0
void __fastcall StackPacking(FUNC* f);  // 0x10be8b80
void __fastcall Init(FUNC* f);  // 0x10be8e10
void __fastcall WvmFreeLocal(SSR* s);  // 0x10be8ef0
void __fastcall unalloc(SSR* s);  // 0x10be8ef0
void __fastcall CollectStackElements(FUNC* f);  // 0x10be8f10
void __fastcall AddStackElement(int unused, SYM* s);  // 0x10be9190
void __fastcall InsertStackElements(SYM* s, SYM* after);  // 0x10be9290
int __fastcall EnumerateStackElements(void);  // 0x10be92d0
void __fastcall ComputeLocalLiveness(FUNC* f);  // 0x10be9390
void __fastcall ComputeLiveOnDef(FUNC* f);  // 0x10be9ed0
void __fastcall ColorStackElements(FUNC* f, int unused, unsigned nbits);  // 0x10beaef0
u8 __fastcall StkGSBufferLevel(SSR* s);  // 0x10beb730
int __fastcall colorElemental(SYM* s, int unused, int total);  // 0x10beb760
int __fastcall StkColorCmp(int i, int j, int desc);  // 0x10bebb30
void __fastcall QSortColors(int left, int right, int desc);  // 0x10bebbb0
void __fastcall SwapColors(int i, int j);  // 0x10bebcf0
void __fastcall TryEbpAdjust(FUNC* f, int total);  // 0x10bebd40
int __fastcall EbpAdjIsLegal(FUNC* f);  // 0x10bebe50
int __fastcall WorthitEbpAdj(FUNC* f);  // 0x10bebeb0
int __fastcall StkColorWeightForEBPAdj(int i, int pos, int adj);  // 0x10bec120
void __fastcall FixOffsetsForEbpAdj(FUNC* f);  // 0x10bec220
int __fastcall StkEbpAdjustFixOffset(int off);  // 0x10bec370
void __fastcall StkInsertDummyColor(int unused, int after);  // 0x10bec3c0
int __fastcall StkCheckIfDummyColorNeeded(int idx);  // 0x10bec500
int __fastcall StkIsOverlayedWithAddrTakenSyms(SYM* s);  // 0x10bec650
void __fastcall StkGenPseudoStackSyms(void);  // 0x10bec680
struct ObjectCode* __fastcall GetEnCFile(void);  // 0x10bec820
unsigned short* __fastcall GetEnCFileName(unsigned short* unused);  // 0x10bec910
void __fastcall AllocatePad(FUNC* f, int size, TEMPLIST* temps);  // 0x10bec960
void __fastcall CalculatePadSize(FunctionSymbols* fs, FUNC* f, TEMPLIST* unused);  // 0x10bec9d0
void __fastcall AllocatePreviousLocals(FunctionSymbols* fs);  // 0x10beca90
void __fastcall StkInitAllocation(FUNC* f);  // 0x10becc50
void __fastcall initSymbolForCleanStackAlloc(SSR* s);  // 0x10becd20
void __fastcall StkAllocateTemp(SYM* s);  // 0x10becde0
void __fastcall StkAddEncTemp(SYM* s);  // 0x10bece50
void __fastcall StkAllocateAutomatic(SSR* s);  // 0x10bece80
void __fastcall AllocateAutomatics(FUNC* f);  // 0x10becf60
void __fastcall StkBuildFreshStack(FUNC* f, int encRebuild);  // 0x10becfb0
void __fastcall StkSetStackAlignment(FUNC* f);  // 0x10bed0a0
void __fastcall StkUpdateOverlayOffsets(int unused, int delta);  // 0x10bed1a0

// ---- switch.obj
TUPLE* __fastcall SwGenSwitch(CASENODE* cases, TUPLE* sw);  // 0x10bed250
int __fastcall SwNoDefPossibleCollapseCount(CASENODE* c, TUPLE* sw);  // 0x10bed2e0
TUPLE* __fastcall SwChooseMethod(CASENODE* cases, TUPLE* sw, long n, TUPLE* sel, TUPLE* where, PROBEINFO* probe, __int64 count, __int64 count2, int int64sw);
    // 0x10bed470
CASENODE* __fastcall SwCopyNodeList(CASENODE* list, TUPLE* sw);  // 0x10bed900
int __fastcall SwUseIgnore(int method, int method2, CASENODE* cases2, unsigned __int64 range2, unsigned long span2, long nr2, unsigned int nl2, CASENODE* cases, unsigned __int64 range, unsigned long span, long nr, unsigned int nl);
    // 0x10bed980
int __fastcall SwSelectType(CASENODE* cases, unsigned __int64 range, unsigned long span, long nranges, unsigned int nlabels, TUPLE* sel);
    // 0x10beda70
long __fastcall SwTidyCases(CASENODE* head, int copy);  // 0x10bedb20
void __fastcall SwNumCases(CASENODE* cases, long n, unsigned long* nvalues, unsigned __int64* span, unsigned long* nranges, unsigned int* nlabels);
    // 0x10bedf20
TUPLE* __fastcall SwLinearSearch(CASENODE* cases, TUPLE* sw, long n, TUPLE* sel, TUPLE* where, __int64 count, __int64 count2);
    // 0x10bee000
TUPLE* __fastcall SwBinarySearch(CASENODE* mid, TUPLE** lab, TUPLE* sel, TUPLE* where);  // 0x10bee590
TUPLE* __fastcall SwJumpTable(CASENODE* cases, TUPLE* sw, long n, unsigned long span, unsigned long nranges, TUPLE* sel, TUPLE* where, int int64sw, PROBEINFO* probe, __int64 count, __int64 count2);
    // 0x10bee750
long __fastcall SwJumpTableSplit(CASENODE* cases, long unused, long n, unsigned __int64 unused2);  // 0x10beea00
long __fastcall SwSplit(CASENODE* cases, long n, long unused, unsigned __int64 unused2);  // 0x10beed10
void __fastcall SwMakeCaseList(TUPLE* sw, CASENODE* cases, long n);  // 0x10beee10
int __fastcall SwNoDefault(CASENODE* head);  // 0x10beeee0

// ---- switchmd.obj
unsigned long __fastcall SwMdLinearSearchSize(struct casenode_st* c, int n);  // 0x10c63bc0
unsigned long __fastcall SwMdJumpTableSize(long range, unsigned long unused, unsigned int n);  // 0x10c63c30
void __fastcall SwMdLowerJumpTable(TUPLE* where, TUPLE* sw, FUNC* f);  // 0x10c63cf0
int __fastcall SwMdDoCmpAsSub(struct casenode_st* c, int n, unsigned short ty);  // 0x10c64a30
TUPLE* __fastcall SwMdLowerSubSwitch(TUPLE* sw);  // 0x10c64ae0

// ---- sym.obj
SYMPOOL* __fastcall SymAllocPool(void);  // 0x10beef50
void __fastcall SymInit(void);  // 0x10bef020
void __fastcall SymTerm(void);  // 0x10bef150
void __fastcall SymReset(void);  // 0x10bef190
SYM* __fastcall SymCopyToSymtab(SYM* list, BESYMTAB* tab);  // 0x10bef470
void __fastcall SymChangeAlignment(SYM* s, u8 align);  // 0x10bef670
SYM* __fastcall SymMakeTmpVar(TY ty);  // 0x10bef6c0
unsigned char __fastcall FeSymIsReadOnly(SSR* s);  // 0x10bef780
unsigned char __fastcall SymCheckEquiv(SYM* s, long off);  // 0x10bef9b0
void __fastcall SymNewBaseEquiv(SYM* oldBase, SYM* newBase, SYM* prev);  // 0x10bef9d0
SYM* __fastcall SymNewEquiv(SYM* sym, TY ty, unsigned long size, long offset);  // 0x10befce0
SYM* __fastcall SymFindEquiv(SYM* s, TY ty, unsigned long size, long offset, SYM** pprev);  // 0x10befdd0
void __fastcall SymSetOffsets(FUNC* f);  // 0x10beff60
void __fastcall SymPromoteTmpvar(SYM* s, int flag);  // 0x10bf0260
void __fastcall SymPromoteTmpvarInSymtab(SYM* s, SSR** tab);  // 0x10bf0380
int __fastcall SymGarbageCollection(FUNC* f);  // 0x10bf0470
void __fastcall SymMarkVisited(SYMWALKDATA* d);  // 0x10bf04f0
void __fastcall SymWalkFunction(FUNC* f, SYMWALKFN cb);  // 0x10bf0500
void __fastcall SymWalkTuples(TUPLE* t, SYMWALKFN cb, SYMWALKDATA* d);  // 0x10bf0560
char* __fastcall SymName(SYM* s);  // 0x10bf0750

// ---- type.obj
unsigned char __fastcall TyIsLessPrecise(TY a, TY b);  // 0x10bf7c20

// ---- unicode.obj
unsigned short* __fastcall GetMsgW(unsigned int id);  // 0x10bf7d20
int __fastcall IsConsole(FILE* f);  // 0x10bf7d50
int __fastcall UncMaxStrLenInCodepage(unsigned cp, const unsigned short* s);  // 0x10bf7d90
int __fastcall UncStrIsUTF8(const char* s);  // 0x10bf7de0

// ---- utccom.obj
void __fastcall UtcCOMWriteCilObjHeader(FILE* f, unsigned long a, unsigned long b, unsigned long c, unsigned long d);
    // 0x10cc2ca0
void __fastcall UtcCOMReportError(int type, unsigned long long tk1, unsigned long long tk2, unsigned short* sz, unsigned long dw);
    // 0x10cc2da0
int __fastcall CC2_ExternalQueryInterface(CC2* c, const COMGUID* riid, void** ppv);
void __fastcall CC2_dtor(CC2* c);
int __fastcall CCOFFAuxSym_ExternalQueryInterface(CCOFFAuxSym* c, const COMGUID* riid, void** ppv);
void* __fastcall CCOFFAuxSym_sdd(void* c, unsigned flags);
int __fastcall CCOFFSym_ExternalQueryInterface(CCOFFSym* c, const COMGUID* riid, void** ppv);
void __fastcall CCOFFSym_ctor(CCOFFSym* c);
void* __fastcall CCOFFSym_new(unsigned size);
void* __fastcall CCOFFSym_sdd(void* c, unsigned flags);
int __fastcall CCOFF_ExternalQueryInterface(CCOFF* c, const COMGUID* riid, void** ppv);
void* __fastcall CCOFF_sdd(void* c, unsigned flags);
int __fastcall CEnumExternalFilenames_ExternalQueryInterface(CEnumExternalFilenames* c, const COMGUID* riid, void** ppv);
void* __fastcall CEnumExternalFilenames_sdd(void* c, unsigned flags);
int __fastcall CLinkData_ExternalQueryInterface(CLinkData* c, const COMGUID* riid, void** ppv);
void __fastcall CLinkData_QI(CLinkData* c, void** ppv);
void __fastcall CLinkData_ctor(CLinkData* c);
void* __fastcall CLinkData_new(unsigned size);
void* __fastcall CLinkData_sdd(void* p, unsigned flags);
int __fastcall CLinkError_ExternalQueryInterface(CLinkError* c, const COMGUID* riid, void** ppv);
void __fastcall CLinkError_Set(CLinkError* e, int type, unsigned long long tk1, unsigned short* sz);
void* __fastcall CLinkError_sdd(void* c, unsigned flags);
int __fastcall CObjectContrib_ExternalQueryInterface(CObjectContrib* c, const COMGUID* riid, void** ppv);
void* __fastcall CObjectContrib_new(unsigned size);
void* __fastcall CObjectContrib_sdd(void* c, unsigned flags);
int __fastcall CPublicSym_ExternalQueryInterface(CPublicSym* c, const COMGUID* riid, void** ppv);
void* __fastcall CPublicSym_sdd(void* c, unsigned flags);
int __fastcall ComExceptFilter(unsigned long code, struct _EXCEPTION_POINTERS* info);
void __fastcall FreeAllRecycledObjects(void);

// ---- vlines.obj
unsigned long __fastcall LinSetLinenum(unsigned long line);  // 0x10b03ef0
unsigned long __fastcall LinVirtualToPhysicalLine(unsigned long vline);  // 0x10b03fa0
unsigned long __fastcall LinVirtualToPhysicalExtended(unsigned long vline, unsigned short** file, struct tagSOURCEHASH** hash);
    // 0x10b03ff0

// ---- warn.obj
void __fastcall WrnEmitWarnings(FUNC* f);  // 0x10bf7e00
void __fastcall WrnUninitSyms(FUNC* f);  // 0x10bf7f50
unsigned long __fastcall EnumerateAutomatics(void);  // 0x10bf8050
void __fastcall WrnAddToSymList(WRNSYMLIST** head, SYM* s);  // 0x10bf80c0
void __fastcall WrnUninitGenKill(FUNC* f, unsigned long nAutos);  // 0x10bf8100
void __fastcall WrnUninitGenKillCatch(TUPLE* t, SBV* def, SBV* use);  // 0x10bf8410
int __fastcall WrnUninitGenKillIntrinsic(TUPLE* t, SBV* def, SBV* use, unsigned long n, WRNSYMLIST** plist);
    // 0x10bf84a0
void __fastcall WrnUninitGenKillDstSym(TUPLE* leaf, TUPLE* t, SBV* def, SBV* use);  // 0x10bf8520
void __fastcall WrnUninitGenKillSrcSym(TUPLE* leaf, TUPLE* t, SBV* def, SBV* use, int unused);  // 0x10bf85b0
int __fastcall WrnIsEmptyClass(SYM* s, unsigned short ty);  // 0x10bf8630
void __fastcall WrnUninitGenKillSrcDataAddr(TUPLE* leaf, TUPLE* t, SBV* def, SBV* use);  // 0x10bf8660
void __fastcall PropagateSetsForwards(BLOCK* first, int x);  // 0x10bf8740
void __fastcall PropagateSetsBackwards(BLOCK* last);  // 0x10bf89a0
void __fastcall ComputeMinimalSets(BLOCK* first);  // 0x10bf8bc0
void __fastcall EmitUninitWarnings(FUNC* f, SBV* bv, unsigned long n, int x);  // 0x10bf8bf0
void __fastcall WalkBlockAndEmit4700(FUNC* f, BLOCK* b, SBV* use, SBV* bv, int x);  // 0x10bf8c70
int __fastcall False4700(FUNC* f, BLOCK* b, unsigned long idx);  // 0x10bf8ee0
void __fastcall Emit4701(FUNC* f, SBV* bv, unsigned long n);  // 0x10bf8fe0
int __fastcall RecursivelyFindUseWithoutDef(FUNC* f, BLOCK* b, unsigned long idx);  // 0x10bf9270
int __fastcall ApparentlyLegalUseBeforeDef(TUPLE* t, TUPLE* leaf);  // 0x10bf9580
int __fastcall WrnIsMMIntrinProvidesDefOfArg(TUPLE* t, TUPLE* leaf);  // 0x10bf9680
int __fastcall WrnIsPackedBitfieldIntrin(TUPLE* t);  // 0x10bf9770
int __fastcall WrnIsMMIntrinApparentlyLegalUseBeforeDef(TUPLE* t, TUPLE* leaf);  // 0x10bf97b0
void __fastcall WrnPrepareFlowGraph(FUNC* f);  // 0x10bf9920
void __fastcall WrnFixExitGotoArcs(FUNC* f);  // 0x10bf99a0
void __fastcall WrnFixWVMEhFlow(FUNC* f);  // 0x10bf99f0
void __fastcall WrnRemoveFalseWVMFlow(FUNC* f, TUPLE* t);  // 0x10bf9a50
void __fastcall WrnUnreachable(FUNC* f);  // 0x10bf9ab0
void __fastcall WrnReturn(FUNC* f);  // 0x10bf9d40
int __fastcall WrnMarkReturnBlocks(FUNC* f, FBV* bv);  // 0x10bf9e50
void __fastcall WrnIgnoreArcs(TUPLE* t, BLOCK* b);  // 0x10bfa330
void __fastcall WrnReturnEmitWarning(FUNC* f, int code);  // 0x10bfa3e0
void __fastcall WrnInjectReturn0(FUNC* f, BLOCK* exitb, int r, FBV* bv);  // 0x10bfa460
void __fastcall WrnFixUpReturnGotoLabels(FUNC* f, FBV* bv, TUPLE* retLabel);  // 0x10bfa6d0
void __fastcall WrnVirtualConstantFoldCompareMarkArcs(FUNC* f, int second);  // 0x10bfa850
void __fastcall WrnVirtualConstantFoldComparePropagateVisited(FUNC* f);  // 0x10bfaa00
void __fastcall WrnVirtualConstantFoldCompare(FUNC* f);  // 0x10bfaa70
void __fastcall WrnCanonicalizeWarnPragmas(FUNC* f);  // 0x10bfaa90
void __fastcall WrnInsertWarnPragmas(FUNC* f);  // 0x10bfab70
void __fastcall WrnRemoveWarnPragmas(FUNC* f);  // 0x10bfad30
int __fastcall WrnHasDefOfAutoSym(SYM* s, TUPLE* t);  // 0x10bfae00
int __fastcall WrnQuestionIsC4701(BLOCK* b, SYM* s);  // 0x10bfaef0
void __fastcall WrnNoReturn(FUNC* f);  // 0x10bfafa0

// ---- wpabu.obj
void __fastcall WpaBottomUp(SYMLIST** unused);  // 0x10bfb030
void __fastcall WpaBottomUpCore(SSR* a, SSR* b);  // 0x10bfb0b0
void __fastcall WpaBottomUpEnter(void);  // 0x10bfb180
void __fastcall WpaBottomUpExit(SYMLIST** unused);  // 0x10bfb2c0
void __fastcall WpaBottomUpProcessFunc(FUNC* f);  // 0x10bfb610
void __fastcall WpaBUSetUnoptimizedCaller(WPACG* cg);  // 0x10bfb8c0
void __fastcall WpaBUPropagateAlloca(WPACG* cg);  // 0x10bfb930
void __fastcall WpaBUSetCallerInitsCookie(WPACG* cg);  // 0x10bfb970
void __fastcall WpaBUMarkPagedCaller(WPACG* cg, SSR* seg);  // 0x10bfb9e0
void __fastcall WpaBUMarkCallerPrecision(WPACG* cg, int prec);  // 0x10bfbac0
void __fastcall WpaRestoreRestrictness(void);  // 0x10bfbcc0
void __fastcall WpaBUEnterFunc(FUNC* f, int mode);  // 0x10bfbcf0
void __fastcall WpaBUMakeAsmConserv(TUPLE* t);  // 0x10bfbf40
void __fastcall WpaBUCollectTupUnaliasedGlobals(SSR* f, TUPLE* t, SBV* mod, SBV* ref, int* unknown);
    // 0x10bfc030
void __fastcall WpaBUProcessDefinitions(TUPLE* t, int mode, int inPushState);  // 0x10bfc550
void __fastcall WpaBUProcessUses(FUNC* f, TUPLE* t, int mode, int inPushState);  // 0x10bfc690
int __fastcall WpaBUOpargIsRestrict(TUPLE* call, int pos, int mode);  // 0x10bfc8d0
void __fastcall WpaBUProcessRanges(FUNC* f, TUPLE* t, WPARANGEPARAMINFO* info);  // 0x10bfca50
void __fastcall WpaBUCopyRanges(unsigned char pos, WPARANGEPARAMINFO* info, WPARANGEDESC* from);  // 0x10bfce90
WPARANGEPARAMINFO* __fastcall WpaBUCompressRangeInfo(FUNC* f, WPARANGEPARAMINFO* info);  // 0x10bfd040
void __fastcall WpaBottomUpSetSymNoRestrict(SYM* s, TUPLE* t, int mode);  // 0x10bfd110
int __fastcall WpaTupIsNoAliasIntrinsicCall(TUPLE* t, int pos);  // 0x10bfd1a0
int __fastcall WpaTupIsWvmNoAliasIntrinsicCall(TUPLE* t, int pos);  // 0x10bfd250
void __fastcall WpaBUCollectAlmostRestrictParams(FUNC* f);  // 0x10bfd2c0
void __fastcall WpaBUTryMakeFuncRestrict(SSR* f, TUPLIST* rets);  // 0x10bfd440
void __fastcall WpaBUCheckVolatileMemRefBase(TUPLE* t, int mode);  // 0x10bfd540
void __fastcall WpaBUSetNotRestrictAddrExprChain(TUPLE* t, TUPLE* leaf, int mode);  // 0x10bfd580
int __fastcall WpaBUTupUsedInRestrictSafeContextOnly(TUPLE* t, int allowCopy, int viaAdd, int mode);
    // 0x10bfd5f0
TUPLE* __fastcall WpaBUFindDef(TUPLE* leaf);  // 0x10bfd700
int __fastcall WpaBUIsTempSDSU(TUPLE* leaf);  // 0x10bfd760
TUPLE* __fastcall WpaBUFindUse(TUPLE* leaf, TUPLE** use);  // 0x10bfd7b0
int __fastcall WpaBUInstrHasNoAlivePtrResults(TUPLE* t);  // 0x10bfd860

// ---- wpatd.obj
void __fastcall WpaTopDown(ENTRYLIST* list);  // 0x10bfd8b0
void __fastcall WpaTDProcessFunc(FUNC* f);  // 0x10bfdc20
void __fastcall WpaTDEnterFunc(FUNC* f);  // 0x10bfdcf0
void __fastcall WpaTDCollectOriginallyRefdScalars(FUNC* f, TUPLE* t, SBV* bv);  // 0x10bfe000
void __fastcall WpaTDEnterTupList(FUNC* f, TUPLE* t, BESYMLIST** list);  // 0x10bfe110
void __fastcall WpaTDMakeAsmConserv(TUPLE* t);  // 0x10bfe3e0
void __fastcall WpaTDTupChangeSymAddrSrcToSymSrc(TUPLE* t);  // 0x10bfe4f0
void __fastcall WpaTDPrepareSSA(FUNC* f, BESYMLIST* list);  // 0x10bfe630
void __fastcall WpaTDCollectSSABasedInfo(FUNC* f, int doDefUse, int doConst, int doRange);  // 0x10bfed00
void __fastcall WpaTDPrepareFuncForRangePropAnalysis(FUNC* f);  // 0x10bfeee0
void __fastcall WpaTDProcessDefinitions(TUPLE* t);  // 0x10bfefb0
void __fastcall WpaTDProcessUses(FUNC* f, TUPLE* t);  // 0x10bff1a0
int __fastcall WpaTDOpargIsRestrict(TUPLE* t);  // 0x10bff3f0
int __fastcall WpaTDIsAssignedSafeValueOnly(TUPLE* t, int depth);  // 0x10bff470
void __fastcall WpaTDCheckVolatileMemRefBase(TUPLE* t);  // 0x10bff5b0
void __fastcall WpaTDSetNotRestrictAddrExprChain(TUPLE* instr, TUPLE* l);  // 0x10bff5f0
int __fastcall WpaTDTupUsedInRestrictSafeContextOnly(TUPLE* t, int depth, int allowCopy, int afterAdd);
    // 0x10bff6d0
int __fastcall WpaTDSingleUsedSSADst(TUPLE* d);  // 0x10bff830
int __fastcall WpaTDInstrHasNoAlivePtrResults(TUPLE* t);  // 0x10bff870
void __fastcall WpaSSAConstPropOptOnFly(unsigned int n);  // 0x10bff8d0
void __fastcall WpaCollectCallRestrictParamInfo(TUPLE* call);  // 0x10bffc00
void __fastcall WpaCollectCallRangeParamInfo(TUPLE* call);  // 0x10bfff10
void __fastcall WpaCollectCallConstParamInfo(TUPLE* call);  // 0x10c00080
void __fastcall WpaCollectCallConstGlobInfo(TUPLE* call);  // 0x10c00540
int __fastcall WpaLeafIsSSAGlobArg(TUPLE* l, u32* num);  // 0x10c00730
int __fastcall WpaFindSSAGlobArgInCall(TUPLE* call, SSR* ssr, u32* num);  // 0x10c00780
void __fastcall WpaShuffleParamNum(FUNC* f, int from, int to);  // 0x10c007d0

// ---- wpautl.obj
void __fastcall WpaMemorizeParamInfo(FUNC* f);  // 0x10c00b10
int __fastcall WpaEntryIsInWPAScope(SSR* e);  // 0x10c00d00
int __fastcall WpaEntryIsTrackable(SSR* e);  // 0x10c00d40
int __fastcall WpaSymIsGlobal(SYM* s);  // 0x10c00e50
int __fastcall WpaSymIsSafe(SYM* s);  // 0x10c00e90
int __fastcall WpaSymIsHiddenParam(FUNC* f, TUPLE* entry, SYM* s);  // 0x10c00ec0
int __fastcall WpaIsRestrictByDesignParam(FUNC* f, SYM* s);  // 0x10c00f80
int __fastcall WpaTupCanConsiderRestrictSym(TUPLE* t);  // 0x10c01040
int __fastcall WpaTupCanBeRestrictSym(TUPLE* t);  // 0x10c01060
void __fastcall WpaSetSymNoRestrict(SYM* s);  // 0x10c010f0
int __fastcall WpaSymbolCanBeGlobConst(SSR* s);  // 0x10c01110
int __fastcall WpaSymbolIsGlobConst(SSR* s);  // 0x10c01190
CGNODE* __fastcall WpaChkCallCG(TUPLE* call);  // 0x10c011e0
int __fastcall WpaCallAccessUnaliasedGlobal(TUPLE* call, SBV* bv, SYM* s, int isWrite);  // 0x10c01310
int __fastcall WpaCallHasUnknownUnaliasedSideEffect(TUPLE* call);  // 0x10c01380
SBV* __fastcall WpaEntryAlmostRestrictParamInfo(SSR* e);  // 0x10c013a0
int __fastcall WpaCallParamIsAlmostRestrict(TUPLE* call, int pos);  // 0x10c013e0
void __fastcall WpaInitialOptsAndSetup(FUNC* f, int skipPogo, int noFlow);  // 0x10c01410
void __fastcall WpaRemoveNoiseTuples(FUNC* f);  // 0x10c01610
void __fastcall WpaSimulateWrnEmitWarnings(FUNC* f);  // 0x10c01670
SBV* __fastcall WpaEntryRestrictParamInfo(SSR* e);  // 0x10c016b0
int __fastcall WpaWpaParamIsRestrict(SSR* e, u8 pos);  // 0x10c016e0
void __fastcall WpaGenConstGlobInfoUse(FUNC* f);  // 0x10c01730
TUPLE* __fastcall WpaGenRangeAssume(TUPLE* a, TUPLE* b, unsigned short ty, unsigned char cc);  // 0x10c019c0
void __fastcall WpaGenEntryPointConstGlobInfoUse(FUNC* f, SBV* bv);  // 0x10c01ae0
void __fastcall WpaKillImplicitConstGlobs(SSR* e, SBV* bv);  // 0x10c01cd0
void __fastcall WpaCompressConstGlobInfo(CGNODE* cg);  // 0x10c01d30
void __fastcall WpaClearRangeParamInfo(u8 pos, WPARANGEPARAMINFO* info);  // 0x10c01e20
int __fastcall WpaWpaParamHasRange(unsigned pos, SSR* e, u8* idx);  // 0x10c01e50
void __fastcall WpaSetRange(int idx, WPARANGEPARAMINFO* info, TUPLE* var, TUPLE* c, unsigned char cc, int pool);
    // 0x10c01ee0
unsigned char __fastcall WpaSetRangeHelper(TUPLE* c, u8* cc, TUPLE* var, TUPLE** lo, TUPLE** hi, u8* swapped);
    // 0x10c02030
void __fastcall WpaSetSwitchRange(int idx, WPARANGEPARAMINFO* info, TUPLE* var, long lo, long hi, int pool);
    // 0x10c02300
unsigned char __fastcall WpaEqualCondition(WPARANGEDESC* d, TUPLE* lo, TUPLE* hi, unsigned char cc);
    // 0x10c02510
void __fastcall WpaCheckRangesForConst(WPACONSTINFO ci, WPARANGEDESC* list);  // 0x10c02580
unsigned char __fastcall WpaConstInRange(WPACONSTINFO ci, WPARANGEDESC* d);  // 0x10c025d0
void __fastcall WpaCheckRangesInRange(WPARANGEDESC* a, WPARANGEDESC* b);  // 0x10c026b0
int __fastcall WpaNormalizeRange(WPARANGEDESC* a, WPARANGEDESC* out);  // 0x10c02710
int __fastcall WpaRangeInRange(WPARANGEDESC* x, WPARANGEDESC* y);  // 0x10c02880
WPARANGEDESC* __fastcall WpaSetRangeDesc(WPARANGEDESC* d, TUPLE* lo, TUPLE* hi, unsigned char cc, TUPLE* var, int pool);
    // 0x10c02a10
WPARANGEDESC* __fastcall WpaGetRangeParameterInfo(WPARANGEPARAMINFO* info, int pos);  // 0x10c02b10
void __fastcall WpaCompressRangeParamInfo(CGNODE* cg);  // 0x10c02b30
int __fastcall WpaParamIsConstProped(unsigned pos, CONSTPARAMINFO* tab);  // 0x10c02d00
int __fastcall WpaGetSSARangeInfo(TUPLE* leaf, WPARANGEDESC* desc, WPACONSTINFO* constTab, WPARANGEDESC** rangeTab);
    // 0x10c02d50
int __fastcall WpaRangeCanSkipConvert(TUPLE* cvt);  // 0x10c02f10
void __fastcall WpaGenRangeParamInfoUse(FUNC* f);  // 0x10c02fa0
unsigned char __fastcall WpaGenRangeFromAssume(TUPLE* t);  // 0x10c031f0
void __fastcall WpaMakeCmpTautology(TUPLE* cmp, unsigned char cc);  // 0x10c03550
unsigned char __fastcall WpaAnalyzeConstInfo(TUPLE* t, WPACONSTINFO* unused, int flag);  // 0x10c03610
void __fastcall WpaClearConstParamInfo(u8 idx, CONSTPARAMINFO* tab);  // 0x10c03880
int __fastcall WpaWpaParamIsConst(unsigned pos, SSR* e, u8* idx);  // 0x10c038a0
void __fastcall WpaCompressConstParamInfo(CGNODE* cg);  // 0x10c03930
void __fastcall WpaGenConstParamInfoUse(FUNC* f);  // 0x10c03a20
int __fastcall WpaEqualConstInfo(WPACONSTINFO* a, WPACONSTINFO* b);  // 0x10c043e0
void __fastcall WpaSbvOrDestructive(SBV** dst, SBV* src);  // 0x10c04430
void __fastcall WpaSbvSetBit(SBV* v, unsigned long n);  // 0x10c04470
int __fastcall WpaSbvTestBit(SBV* v, unsigned long n);  // 0x10c044a0
void __fastcall WpaCompressMemRefAlignParamInfo(CGNODE* cg);  // 0x10c044c0
unsigned char __fastcall WpaGetFormalParamPos(FUNC* f, SYM* s);  // 0x10c045a0
int __fastcall WpaGetActualParamPos(TUPLE* call, TUPLE* arg);  // 0x10c045f0
SYMLIST* __fastcall WpaAddSymbolToList(SYMLIST* list, SSR* sym, int pool);  // 0x10c04640
int __fastcall WpaSymIsListMember(BESYMLIST* list, SYM* s);  // 0x10c04660
int __fastcall WpaTupIsCtorCall(TUPLE* t);  // 0x10c04680
int __fastcall WpaIsWvmRestrictCall(TUPLE* t);  // 0x10c046e0

// ---- (not in c2.dll)
#ifndef _WINDOWS_
__declspec(dllimport) int __stdcall CloseHandle(void* h);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) long __stdcall CoCreateInstance(const GUID_* clsid, void* outer, unsigned ctx, const GUID_* iid, void** out);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) long __stdcall CoInitialize(void* r);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) void __stdcall CoUninitialize(void);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) HANDLE __stdcall CreateFileMappingW(HANDLE, void*, unsigned long, unsigned long, unsigned long, const unsigned short*);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) HANDLE __stdcall CreateFileW(const unsigned short*, unsigned long, unsigned long, void*, unsigned long, unsigned long, HANDLE);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) void* __stdcall CreateSemaphoreW(void* sa, long initial, long max, const unsigned short* name);
#endif
void __fastcall DbgEmitEhLabelSym(void* writer, SSR* label);
void __fastcall DbgEmitSection(void* writer);
#ifndef _WINDOWS_
__declspec(dllimport) int __stdcall DisableThreadLibraryCalls(void* h);
#endif
__declspec(dllimport) void __cdecl ESVGet(void* e, void** v);
__declspec(dllimport) int __cdecl ESVNext(void* e);
__declspec(dllimport) void __cdecl ESVRelease(void* e);
#ifndef _WINDOWS_
__declspec(dllimport) void __stdcall ExitProcess(unsigned code);
#endif
__declspec(dllimport) int __cdecl FSGetEnumLocals(FunctionSymbols* fs, void** e);
__declspec(dllimport) int __cdecl FSGetFrameInfo(FunctionSymbols* fs, unsigned* total, int* a, int* b);
__declspec(dllimport) void __cdecl FSRelease(FunctionSymbols* fs);
void __fastcall FUN_10c08ca0(void);
void __fastcall FbvFree(FBV* v);
#ifndef _WINDOWS_
__declspec(dllimport) void* __stdcall FindResourceW(void* mod, const unsigned short* name, const unsigned short* type);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) int __stdcall FreeLibrary(void* mod);
#endif
__declspec(dllimport) int __cdecl FuncSymsGet(void* name, void* encfile, FunctionSymbols** out);
#ifndef _WINDOWS_
__declspec(dllimport) unsigned __stdcall GetACP(void);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) int __stdcall GetCPInfo(unsigned cp, _cpinfo* info);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) int __stdcall GetConsoleMode(void* h, unsigned long* mode);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) unsigned long __stdcall GetCurrentDirectoryW(unsigned long n, wchar_t* buf);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableW(const wchar_t*, wchar_t*, unsigned long);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) unsigned __stdcall GetFileSize(void* h, unsigned* high);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) unsigned long __stdcall GetFileType(void* h);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) unsigned long __stdcall GetFullPathNameW(const unsigned short*, unsigned long, unsigned short*, unsigned short**);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) unsigned long __stdcall GetLastError(void);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) void* __stdcall GetProcAddress(void* mod, const char* name);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) void __stdcall GetSystemInfo(void* si);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) unsigned int __stdcall GetTempFileNameW(const wchar_t* path, const wchar_t* prefix, unsigned unique, wchar_t* out);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) unsigned long __stdcall GetTempPathW(unsigned long n, wchar_t* buf);
#endif
void __fastcall GrAddEdge(GRAPH* g, GRNODE* src, GRNODE* dst);
void* __fastcall GrNewEdge(GRAPH*);
#ifndef _WINDOWS_
__declspec(dllimport) long __stdcall InterlockedDecrement(volatile long*);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) long __stdcall InterlockedIncrement(volatile long*);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) void* __stdcall LoadLibraryExW(const unsigned short* name, void* file, unsigned long flags);
#endif
#ifndef _WINDOWS_
long __stdcall LoadLibraryShim(const wchar_t* name, int a, int b, void** mod);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) void* __stdcall LoadResource(void* mod, void* res);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) void* __stdcall MapViewOfFile(HANDLE, unsigned long, unsigned long, unsigned long, unsigned long);
#endif
char* __fastcall MdGetSymStorageSzDummy(int);
int __fastcall MdPrintCodeBytesDecl(void);
void __fastcall MscDummyDecl(void);
void __fastcall MsilClearInitLists(void);
__declspec(dllimport) void __cdecl OCRelease(void* f);
__declspec(dllimport) int __cdecl ObjectCodeGetW(struct ObjectCode** out, int machine, const unsigned short* name);
__declspec(dllimport) void __cdecl PDBClose(void* pdb);
#ifndef _WINDOWS_
__declspec(dllimport) int __cdecl PDBOpen2W(const unsigned short* name, const char* mode, long* ec, unsigned short* err, unsigned cchErr, void** ppdb);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) int __cdecl PDBOpenStream(void* pdb, const char* name, void** pstream);
#endif
TUPLE* __fastcall cxxeh_setjmp(TUPLE* where, TUPLE** a, TUPLE** b, TUPLE** c);
TUPLE* __fastcall EhgStateUpdateDst(unsigned short ty);
TUPLE* __fastcall FactUnary(TUPLE* t, TUPLE* parent, unsigned long op);
TUPLE* __fastcall gen_ehtrycatch(TUPLE* t);
void __fastcall PogoMdAddProbeInterf(FUNC* f);
TUPLE* __fastcall PogoMdFallThroughProbeLoc(TUPLE* t);
void __fastcall PogoMdLowerPathProbe(FUNC* f, TUPLE* t);
void __fastcall PogoMdLowerProbe(TUPLE* t, TUPLE* list, struct tagPOGOVALUETEMPLATE* tmpl, enum POGO_VECTOR_ENUM vec);
TUPLE* __fastcall PogoMdLowerValueProbe(TUPLE* t, TUPLE* where, enum POGO_VECTOR_ENUM vec);
void __fastcall PogoMdProbeInt64Compare(TUPLE* a, TUPLE* b);
int __fastcall RtcConvertCheck(TUPLE* t);
__declspec(dllimport) int __stdcall PogoDbAllocEntryProbeId(void);
__declspec(dllimport) int __stdcall PogoDbAllocSimpleProbeId(void);
__declspec(dllimport) int __stdcall PogoDbAllocValueProbeId(void);
__declspec(dllimport) int __stdcall PogoDbFinishFunction(void);
__declspec(dllimport) int __stdcall PogoDbInitOffsetAllocation(unsigned);
__declspec(dllimport) int __stdcall PogoDbReadBranchDataEx(unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbReadFunctionOverride(unsigned);
__declspec(dllimport) int __stdcall PogoDbReadSimpleProbeEx(unsigned, unsigned, unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbSetFunction(unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbStartNewFunction(void);
__declspec(dllimport) int __stdcall PogoDbUpdateProfileBufs(void);
__declspec(dllimport) int __stdcall PogoDbWriteBranchInfo(unsigned, unsigned, unsigned, unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteBranchInfoEnd(void);
__declspec(dllimport) int __stdcall PogoDbWriteBranchInfoStart(void);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphCall(unsigned, unsigned, unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphCond(unsigned, unsigned, unsigned, unsigned, unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphDummy(void);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphEnd(unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphFallThrough(void);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphNode(unsigned, unsigned, unsigned, unsigned, unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphReturn(void);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphStart(void);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphSwitch(unsigned, unsigned, unsigned, unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphSwitchData(unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteFlowGraphUncond(unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteFunctionChecksum(unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteFunctionInfo(unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteProbeInfoEnd(void);
__declspec(dllimport) int __stdcall PogoDbWriteProbeInfoStart(void);
__declspec(dllimport) int __stdcall PogoDbWriteSimpleProbeInfo(unsigned, unsigned, unsigned, unsigned);
__declspec(dllimport) int __stdcall PogoDbWriteValueProbeInfo(unsigned, unsigned, unsigned, unsigned, unsigned);
__declspec(dllimport) void __stdcall PogoDbClose(void);
__declspec(dllimport) void __stdcall PogoDbCloseCallGraph(void);
__declspec(dllimport) void __stdcall PogoDbCloseFunction(void);
__declspec(dllimport) void __stdcall PogoDbCloseModule(void);
__declspec(dllimport) void* __stdcall PogoDbCreateGlobalStreams(void);
__declspec(dllimport) int __stdcall PogoDbFormatTime_s(void* t, char* buf, int cch);
__declspec(dllimport) int __stdcall PogoDbGenerateModuleName(wchar_t* pgd, int unused, wchar_t* out, int cch);  // pgodb80 _PogoDbGenerateModuleName@16; returns success
__declspec(dllimport) int __stdcall PogoDbGetDllVersion(void);
__declspec(dllimport) const char* __stdcall PogoDbGetErrorText(int err);
__declspec(dllimport) int __stdcall PogoDbGetLastError(void);
__declspec(dllimport) void* __stdcall PogoDbGetLastFG(void);
__declspec(dllimport) void* __stdcall PogoDbGetLogicalModule(void);
__declspec(dllimport) void* __stdcall PogoDbGetSimpleData(void);
__declspec(dllimport) char* __stdcall PogoDbGetSymbol(unsigned idx);
__declspec(dllimport) unsigned __stdcall PogoDbGetSymbolHashPrime(void);
__declspec(dllimport) wchar_t* __stdcall PogoDbGetSymbolW(unsigned idx);
__declspec(dllimport) int* __stdcall PogoDbGetSymtabRecord(int idx);
__declspec(dllimport) void* __stdcall PogoDbGetValueData(void);
__declspec(dllimport) int __stdcall PogoDbLocateFunctionRecord(int id, PGDFUNC** rec);
__declspec(dllimport) unsigned __stdcall PogoDbLookupFunctionRef(char* name, int create, unsigned flags);
__declspec(dllimport) int __stdcall PogoDbLookupId(unsigned key, unsigned mask, unsigned module);
__declspec(dllimport) void __stdcall PogoDbModifiedDataSets(void);
__declspec(dllimport) void __stdcall PogoDbModifiedFunctionData(void);
__declspec(dllimport) int __stdcall PogoDbOpen(wchar_t* name, int mode, int ltcg);
__declspec(dllimport) void __stdcall PogoDbOpenCallGraph(void* h);
__declspec(dllimport) void __stdcall PogoDbOpenFunction(PGDFUNC* rec);
__declspec(dllimport) PGDCALLEE* __stdcall PogoDbReadCallGraphCallee(PGDCALLEE* prev, PGDCGNODE* node);
__declspec(dllimport) PGDCGNODE* __stdcall PogoDbReadCallGraphNode(PGDCGNODE* prev);
__declspec(dllimport) void* __stdcall PogoDbReadDataSet(void* prev);
__declspec(dllimport) void* __stdcall PogoDbReadDataSetEx(void* prev, void* func);
__declspec(dllimport) void* __stdcall PogoDbReadFlowGraph(void* prev);
__declspec(dllimport) void* __stdcall PogoDbReadFlowGraphInfo(void);
__declspec(dllimport) void* __stdcall PogoDbReadFunction(void* prev);
__declspec(dllimport) int __stdcall PogoDbReadFunctionChecksum(PGDFUNC* rec);
__declspec(dllimport) int __stdcall PogoDbReadGlobalStreams(void);
__declspec(dllimport) void* __stdcall PogoDbReadHeader(void);
__declspec(dllimport) void* __stdcall PogoDbReadHistory(void* prev);
__declspec(dllimport) void* __stdcall PogoDbReadLinearFlowInlinees(void* prev);
__declspec(dllimport) void* __stdcall PogoDbReadModule(int);
__declspec(dllimport) unsigned __stdcall PogoDbReadModuleChecksum(void);
__declspec(dllimport) void* __stdcall PogoDbReadPartialInlinees(int id);
__declspec(dllimport) void* __stdcall PogoDbReadStream(int kind, void* pCount);
__declspec(dllimport) void __stdcall PogoDbReadVCallTargets(SYMBOL*** pTargets, unsigned* pCount);
__declspec(dllimport) void* __stdcall PogoDbReadValueProbe(void* prev, unsigned** rec, unsigned off);
__declspec(dllimport) void* __stdcall PogoDbReadValueProbeData(void* prev, unsigned* rec);
__declspec(dllimport) unsigned char* __stdcall PogoDbReadValueProbeEx(int prev, unsigned** data, void* hdr, int count);
__declspec(dllimport) void __stdcall PogoDbSetLastFG(void* fg);
__declspec(dllimport) void __stdcall PogoDbSetLogicalModule(void* m);
__declspec(dllimport) int __stdcall PogoDbSetLogicalModuleFromName(void* name);  // pgodb80 _PogoDbSetLogicalModuleFromName@4; pogo tests the result
__declspec(dllimport) int __stdcall PogoDbSetModule(wchar_t* name);
__declspec(dllimport) void __stdcall PogoDbStreamAppend(int stream, void* data, unsigned size);
__declspec(dllimport) void __stdcall PogoDbStreamQueryCb(int stream, void* out);
__declspec(dllimport) void __stdcall PogoDbStreamReplace(int stream, unsigned offset, unsigned size);
__declspec(dllimport) void __stdcall PogoDbStreamTruncate(int stream, unsigned size);
__declspec(dllimport) void __stdcall PogoDbUpdateHistory(PGHIST* h, void* name);
__declspec(dllimport) void __stdcall PogoDbWriteCallGraphCallee(unsigned idx, unsigned callno, unsigned pathval, int x);
__declspec(dllimport) void __stdcall PogoDbWriteCallGraphCalleeFoldedCmp(unsigned a, unsigned b);
__declspec(dllimport) void __stdcall PogoDbWriteCallGraphCalleeInlineSavings(unsigned a, unsigned n);
__declspec(dllimport) void __stdcall PogoDbWriteCallGraphEnd(void);
__declspec(dllimport) void __stdcall PogoDbWriteCallGraphNode(unsigned ref, unsigned flags, unsigned startopt, unsigned startinst, int ncallees, unsigned nparams, unsigned benefit);
__declspec(dllimport) void __stdcall PogoDbWriteCallGraphStart(int n);
__declspec(dllimport) void __stdcall PogoDbWriteExtraInlSavings(unsigned idx, short a, short b, short c, short d, short e);
__declspec(dllimport) void __stdcall PogoDbWriteExtraInlSavingsEnd(void);
__declspec(dllimport) void __stdcall PogoDbWriteExtraInlSavingsStart(unsigned idx);
__declspec(dllimport) void __stdcall PogoDbWriteLinearFlowInlinee(unsigned v);
__declspec(dllimport) void __stdcall PogoDbWriteLinearFlowInlineesEnd(void);
__declspec(dllimport) void __stdcall PogoDbWriteLinearFlowInlineesStart(int id, unsigned a);
__declspec(dllimport) void __stdcall PogoDbWriteModuleChecksum(unsigned c);
__declspec(dllimport) void __stdcall PogoDbWritePartialInlineeEntry(unsigned idx, unsigned v);
__declspec(dllimport) void __stdcall PogoDbWritePartialInlineesEnd(void);
__declspec(dllimport) void __stdcall PogoDbWritePartialInlineesStart(int id, unsigned a);
__declspec(dllimport) void __stdcall PogoDbWriteVCallTarget(unsigned ref);
#ifndef _WINDOWS_
__declspec(dllimport) void __stdcall RaiseException(unsigned code, unsigned flags, unsigned n, const unsigned* args);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) int __stdcall ReleaseSemaphore(void* h, long n, long* prev);
#endif
__declspec(dllimport) void __cdecl SVName(void* v, char* buf);
__declspec(dllimport) int __cdecl SVOffBP(void* v);
__declspec(dllimport) void __cdecl SVRelease(void* v);
__declspec(dllimport) int __cdecl SVTypeIndex(void* v);
void __fastcall Sb256AppendDWord(SB256* sb, unsigned long v);
__declspec(dllimport) unsigned __cdecl SigForPbCb(const void* p, unsigned cb, unsigned seed);
#ifndef _WINDOWS_
__declspec(dllimport) void __stdcall Sleep(unsigned ms);
#endif
int __cdecl SsrSnwprintf(wchar_t* buf, int cnt, const wchar_t* fmt, ...);
#ifndef _WINDOWS_
__declspec(dllimport) int __cdecl StreamQueryCb(void* stream);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) int __cdecl StreamRead(void* stream, long off, void* buf, long* pcb);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) int __cdecl StreamRelease(void* stream);
#endif
#ifndef _WINDOWS_
void __stdcall StrongNameFreeBuffer(unsigned char* p);
#endif
#ifndef _WINDOWS_
long __stdcall StrongNameTokenFromPublicKey(const unsigned char* key, unsigned cb, unsigned char** tok, unsigned* cbTok);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) unsigned short* __stdcall SysAllocString(const unsigned short*);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) void __stdcall SysFreeString(unsigned short*);
#endif
void __fastcall TCFpop(void);
void __fastcall TCFpush3(void*, int);
__declspec(dllimport) void __cdecl TruncStFromSz(char* dst, const char* src, unsigned len);
TUPLE* __fastcall TupAllocInstrZeroed(void);
TUPLE* __fastcall TupFindUseSymFn(TUPLE* t, SYM* s, TUPLE** use);
TUPLE* __fastcall TupInsertAfterFn(TUPLE*, TUPLE*);
TUPLE* __fastcall TupMakeUnaryX(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPINSERTFN insert, TUPLE* where);
#ifndef _WINDOWS_
__declspec(dllimport) int __stdcall UnmapViewOfFile(const void* p);
#endif
VIRTSECT* __fastcall VirtSectLookup(u32 sectid);
#ifndef _WINDOWS_
__declspec(dllimport) unsigned __stdcall WaitForSingleObject(void* h, unsigned ms);
#endif
#ifndef _WINDOWS_
__declspec(dllimport) int __stdcall WideCharToMultiByte(unsigned cp, unsigned long flags, const unsigned short* w, int nw, char* mb, int nmb, const char* def, int* used);
#endif
#ifndef _WINDOWS_
int __stdcall __security_check_cookie_(unsigned c);
#endif
#ifndef _WINDOWS_
char* __stdcall __unDName(char* out, const char* name, int n, void* (__cdecl *alloc)(unsigned), void (__cdecl *fr)(void*), unsigned flags);
#endif
unsigned long __cdecl _exception_code(void);
void* __cdecl _exception_info(void);
void __cdecl assert_(const wchar_t* s);
void __cdecl exit_(int);
void __cdecl op_delete(void* p);
void* __cdecl op_new(unsigned n);
void* __cdecl operator_new(unsigned n);
void probe_use(int);
int __cdecl swprintf_c(wchar_t* buf, size_t n, const wchar_t* fmt, ...);

// ---- globals (VA where read; [D] = defined in src/c2/<obj>.c, else in src/c2/c2data.c)
extern void* ALink;
extern void* ALinkModule;
extern int AbortXmmChain;
extern SSR* SSEAbsDoubleMask;
extern SSR* SSEAbsFloatMask;
extern int AlignPad;
extern int AlignmentInfo;
extern int Alloc_local;
extern int Alloc_params;
extern SSR* AllocaSsr;
extern unsigned AllocationGranularity;
extern ALLOTEMP* Allotemp_list;
extern int AlwaysOPfunctionTI;
extern int AnsiFlg;
extern int Argc;
extern u16** Argv;
extern u16* ArgvCopy[50];
extern int AsmDepth;
extern TUPLE* AsmList;
extern TUPLE* AsmListTail;
extern ASSEMBLYLIST* AssemblyList;
extern unsigned AuxCursor;
extern char BackendBssEnd[];
extern char BackendBssStart[];
extern void* BackendDataCopy;
extern char BackendDataEnd[];
extern int BackendDataSaved;
extern char BackendDataStart[];
extern int BaseLineNumber;
extern wchar_t* Basename;
extern SYM** BitNumToSym;
extern BLKNEST** BlkNestLookup;
extern int BlkNestLookupLen;
extern BLKNEST* BlkNestRoot;
extern int *BlkNonReturnCount;
extern int *BlkOutCount;
extern int BlockNumberMax;
extern BLOCKSTACK* BlockStackRecycleList;
extern SSR* Bss;
extern char* BssName;
extern SBV* BvConflicts[0x5c];
extern const struct ILivenessCallbackVtbl CDbgInfoGenerator_vftable;  // [D optdbg] 
extern CGNODE* CGnodes;
extern int CIl_List;
extern const unsigned char CLSID_C2A[16];
extern const unsigned char CLSID_C2B[16];
extern const GUID_ CLSID_CorMetaDataDispenser;
extern const GUID CLSID_CorSymReader;
extern void** CMapTokenVtblSlot;
extern void* CMapToken_vftable[];
extern void* COMEH_rec;
extern CSNODE* CSfree;
extern int CShighstate;
extern CSNODE* CSstack;
extern void* CStream_vftable[];
extern const struct ISymIdCallbackVtbl CSymIdCallbackDefault_vftable;  // [D optdbg] 
extern int CalledCmdInit;
extern int CalleeUsedEbp;
extern int CalleeUsedEdi;
extern int CalleeUsedEsi;
extern int Callees;
extern int Callers;
extern int CanPromoteAlign;
extern SSR* CanonLocal;
extern int CanonLocalManual;
extern int CanonLocalUsed_;
extern SSR* CapEndProfilingSsr;
extern SSR* CapProfilingSsr;
extern SSR* CapStartProfilingSsr;
extern int CgAccumFlag1;
extern int CgAccumFlag2;
extern void* CgEdgeFreeList;
extern CGNODE* CgNodeFreeList;
extern void* CgSiteFreeList;
extern const GUID ChecksumAlgMD5;
extern const GUID ChecksumAlgSHA1;
extern SSR* ChkStkSsr;
extern unsigned CilInlHi;
extern unsigned CilInlLo;
extern void* CilMdSeg;
extern int CilToObjPass;
extern SBV* ClassAvailRegs[7];
extern SBV* CleanSsaDefDependsOnRiscifiedLoadBv;
extern TUPLE** CleanSsaDefTable;
extern unsigned* CleanSsaDefToSet;
extern unsigned* CleanSsaGen[16];
extern unsigned* CleanSsaIn[16];
extern const int CleanSsaMdTrackedRegs[16];
extern unsigned CleanSsaNumSets;
extern unsigned* CleanSsaOut[16];
extern unsigned* CleanSsaParentSet;
extern TUPLE** CleanSsaSetData;
extern FBV* CleanSsaTrackedRegsBv;
extern int ClrCallIL;
extern unsigned short* CluiPath;
extern int CodeBasedStrings;
extern int CodeInComdat;
extern COFF_STI* CoffAllocSTI_pSTI;
extern char CoffAttrib;
extern COFF_AUX CoffAuxBuf;
extern int CoffAuxSymIndex;
extern unsigned CoffCurrentStringOffset;
extern unsigned CoffCursor;
extern int CoffEmitterMode;
extern int CoffEntryFlagA;
extern void (__fastcall* CoffErrorHandler)(int code, const wchar_t* file, int line);
extern FILE* CoffFileObj;
extern void* CoffFilename;
extern unsigned CoffGetNextAuxSym_lastIndex;
extern COFF_SYM CoffGetNextAuxSym_sym_wrap;
extern IFILE* CoffIfileListHead;
extern IFILE* CoffIfileListTail;
extern void* (__fastcall* CoffMemoryHandler)(int size);
extern unsigned CoffMemoryThreshold;
extern int CoffPreHeaderSize;
extern BTREE* CoffStrTab;
#define CoffSymCursor ((void*)CoffCursor)
extern BTREE* CoffSymTab;
extern u16 CoffTargetMachine;
extern unsigned (__cdecl* CoffTimeHandler)(void);
extern wchar_t* CoffTmpFile;
extern unsigned CoffTmpFileSize;
extern FILE* CoffTmpFileStream;
extern unsigned CoffTotalBufferSize;
extern void* CoffWriteMeta_8;
#define ComErrSink ((void**)PdbProgress)
extern void* ComHost;
extern int ComHostLtcg;
extern RECYC ComRecycle[RC_COUNT];
extern char CommentChar;
extern COMMENT* Comment_list;
extern char* CondCodeName[];
extern SSR* Const;
extern const char* ConstName;
extern int CorSigLenIsLong;
extern const GUID CorSym_LanguageType_Basic;
extern const GUID CorSym_LanguageType_C;
extern const GUID CorSym_LanguageType_CPlusPlus;
extern const GUID CorSym_LanguageType_CSharp;
extern const GUID CorSym_LanguageType_Cobol;
extern const GUID CorSym_LanguageType_ILAssembly;
extern const GUID CorSym_LanguageType_JScript;
extern const GUID CorSym_LanguageType_Java;
extern const GUID CorSym_LanguageType_MCPlusPlus;
extern const GUID CorSym_LanguageType_Pascal;
extern unsigned char* Cp;
extern MODULE* CurModForSym;
extern TRYNODE* CurTry;
extern int CurTypeDefToken;
extern TUPLE* Cur_tuple;
extern void* CurrentIfile;
extern int CurrentSectid;
extern COFF_VIRTSECT* CurrentVirtSect;
extern const unsigned char DAT_10ca4184[];
extern int DAT_10cd856c[];
extern TUPLE* DAT_10d07cf4;
#define DAT_10d0d118 ((int)LtcgFirstKey)
extern wchar_t* DAT_10d0d120;
extern int DAT_10d0d130;
extern int DAT_10d0d134;
extern int DAT_10d0d138;
extern int DAT_10d0d13c;
extern int DAT_10d0d140;
extern int DAT_10d0d144;
extern int DAT_10d0d148;
extern int DAT_10d0d14c;
extern int DAT_10d0d150;
extern int DAT_10d0d154;
extern int DAT_10d0d158;
extern int DAT_10d0d15c;
extern int DAT_10d0d164;
extern int DAT_10d0d168;
extern int DAT_10d0d16c;
extern int DAT_10d0d170;
extern int DAT_10d0d174;
extern int DAT_10d0d178;
extern int DAT_10d0d17c;
extern int DAT_10d0d188;
extern int DAT_10d0d1ac;
extern int DAT_10d0e5a0;
extern unsigned DAT_10d0ed44[6];
extern unsigned* DAT_10d0ffb4;
extern int DAT_10d1265c;
extern int DAT_10d1942c;
extern int DAT_10d19430;
extern int DAT_10d1943c;
extern int DAT_10d19440;
extern int DAT_10d19444;
extern int DAT_10d19448;
extern TUPLE* DAT_10d1944c;
extern TUPLE* DAT_10d19450;
extern TUPLE* DAT_10d19454;
extern int DAT_10d19458;
extern TUPLE* DAT_10d1945c;
extern int DAT_10d19460;
extern int DAT_10d19464;
extern wchar_t* DAT_10d19468;
extern int DAT_10d1946c;
extern wchar_t* DAT_10d19470;
extern int DAT_10d19474;
extern int DAT_10d19478;
extern int DAT_10d1947c;
extern int DAT_10d19480;
extern int DAT_10d19484;
extern int DAT_10d19488;
extern int DAT_10d1948c;
extern int DAT_10d19490;
#define DAT_10d397f8 ((void*)InitFreeList)
extern SSR* DAT_10d3db70;
extern const char* DGroupName;
extern DAGGRAPH* DagGraph;
extern int Dag_EdgeCount;
extern SSR* Data;
extern char* DataName;
extern unsigned DataSortHigh;
#define DataSortIndex ((unsigned)DAT_10d0d1ac)
extern unsigned DataSortLow;
extern int DbCtorDeadInstrs;
extern int DbCtorInstrs;
extern int DbCtors;
extern int DbDeadCtors;
extern FILE* DbOutputStream;
extern DBTMPNODE* DbTmpFreeList;
extern LGOLIST* DeadWorkListFree;
extern int DebugCallSiteInfo;
extern DECNAMEINFO DecNameInfoTbl[7];
extern int DefaultInt;
extern const char* DefaultSegName[];
extern wchar_t* DiagnosticMutexHandleName;
extern struct DIFFARG { short intrin; unsigned short ret; unsigned short args[8]; } Diff_arg_intrinsics[];
extern const char DigitsTab[];
extern int DirectivesAreUTF8;
extern unsigned short* DirectivesBuf;
extern int DirectivesLen;
extern int DirectivesWrite;
extern void* DllObject;
extern int DoCallCapProbes;
extern int DoCapProbes;
extern int DoFastCapProbes;
extern int DontTrapExceptions;
extern int Dop2ResetBlock[8];
extern int DopeRegDelta[];
extern int DoubleToIntCount;
extern SYMBOL* Drectve;
extern GLOBREG DummyGlobreg;
extern SSRLISTNODE *DynInitFree;
extern SSRLISTNODE *DynInitList;
extern int ECoff;
extern TUPLE *EHCookieDoubleAlignInsertPopTuple;
extern TUPLE *EHCookieDoubleAlignInsertPushTuple;
extern SSR* EHDataSeg;
extern EHINFO* EHInfo_Hash[32];
extern int EH_CondVar;
extern TUPLE* EH_FlagInits;
extern EHFLAGSNODE* EH_FlagsRoot;
extern SSR_LABEL* EH_HandlerThunk;
extern EHINFO* EH_ReturnUDT;
#define EH_ReturnUDT_ ((int)EH_ReturnUDT)
extern EHINFO* EH_Root;
extern TUPLE* EH_SaveFlagInits;
extern EHINFO* EH_Stack;
extern u32 EH_StateCount;
extern int EH_TryCount;
extern EHTRYREC* EH_TryList;
extern EHTRY* EH_TryListEnd;
extern EHTRY* EH_TryStack;
extern int EbpAdj;
extern int EbxModified;
extern SSR_FUNC** EentryCursor;
extern SSR_FUNC* Eentry_list;
extern SSR* Eflags;
extern SSR* EflagsParamSsr;
extern const char EhCookieCheckName[];
extern ITFEHCALL* EhOutOfScopeCalls;
extern int EhPrologEmitted;
extern const char EhTextClass[];
extern int EnCForceStaleCode;
extern int EnCRebuildFile;
extern int EnC_build;
extern int EnC_cwdlen;
extern int EnC_rebuild;
extern void* EncFile;
extern int EncShrinkState[3];
extern TEMPLIST* EncTemps;
extern SSR_FUNC* Entry;
extern CGNODE* EntryOrderList;
extern const u16* ErrString;
extern EXCNODE* Exception_Stack;
extern EXCNODE* Exception_free;
extern int ExecutionState;
extern int ExitCleanupDone;
extern TUPLE* ExitLabel;
extern TUPLE* Exit_labeltu;
extern const char* ExpandOpndKind[][2];
extern const unsigned char Expdat_ilattrib[];
extern const unsigned short Expdat_nodeattrib[];
extern int ExpectAssemblyLocations;
extern EXPRLIST* ExprList;
extern int ExtNamLen;
extern int FASMEBPMod;
extern int FASMEBXMod;
extern int FASMHasFlow;
extern int FAnyGloboptEnabled;
extern int FCantMergeStackRef;  // [D fgopt] 
extern int FChangeExitGotos;  // [D fgopt] 
extern int FDoingCodeGen;
extern int FFgEHFlowIsSpecial;
extern int FHasAddressTakenLocals;
extern int FHasEH;
extern int FHasMustAlign;
extern int *FHasNonReturnCount;
extern int *FHasOutCount;
extern int FInitialized;
extern int FIsEntryPoint;
extern int FManagedOffsets;
extern int FMdmFormalsUsed;
extern int FNeedFreshStack;
extern int FPPEEPS_id;
extern int FPRegOrder[9];
extern int FPogoAnyLateIntrinsics;
extern int FPogoAnyVirtualCallees;
extern int FPogoCodeCoverage;
extern int FPogoDataSetsRead;
extern int FPogoDontAnnotateTuples;
extern int FPogoFreeWheelingProbeRemove;
extern int FPogoFreeWheelingRemove;
extern int FPogoHasLocalUnwind;
extern int FPogoHasScaledInlinee;
extern int FPogoHasSwitch;
extern int FPogoKmode;
extern int FPogoNtoskrnl;
extern int FPogoOverride;
extern int FPogoProbabilitiesUsed;
extern int FPogoProbabilitiesValid;
extern int FPogoSbMakeStackAdjust;
extern int FPogoSbRecomputeCallees;
extern int FPogoScaleBreaksBlock;
extern int FPogoSeparatedCode;
extern int FPogoSkipPGOPT;
extern int FPogoVCallSpeculation;
extern int FSawOPFINALLYCALL;
extern int *FScaleBlk;
extern int FUsedXmm;
extern int FWvmAlignedTypesUsed;
extern int FWvmAmbientManaged;
extern int FWvmAppDomainVarUsed;
extern int FWvmCanCompileFunc;
extern int FWvmInLoTerm;
extern int FWvmManagedNative;
extern int FWvmMapSsrEntrys;
extern int FWvmMbRequiresIndir;
extern int FWvmMgdTypesUsed;
extern int FWvmNonNativePtrUsed;
extern int FWvmSIAuthor;
#define FWvmSafeFlag ((int)FWvmSafe)
extern FPARITHTAB FaddTab[16];
extern FCOMFORM FcomTab[0x40];
extern int Fcvtcil;
extern u16 FeBuild;
extern u16 FeMajor;
extern u16 FeMinor;
extern int FgArcCount;  // [D fg] 
extern FGDEADLABEL* FgDeadLabels;
extern int FgIgnorePragmas;
extern tagFILEMAPLIST* FileMapList;
extern tagFILEMAPLIST* FileMapListEnd;
extern FILENAMESTRINGITEM* FileNameTab[0x7ff];
extern const char* Filename;
#define FilenameG ((void*)Filename)
extern int Finallylevel;
extern MODULE* FirstILModule;
extern int FirstILVersion;
extern int FixupTailsEnum;
extern int Fixups;
extern SYM FlagsSym;
extern REALT Fl2PowE;       // 0x10d18850 log2(e)
extern REALT Flneg1;        // 0x10d18860
extern FLOATREC* Floathead;
extern REALT Flqnan;
extern u8 Fltused;
extern REALT Fltwo;         // 0x10d18870
extern REALT Fltwopow32;    // 0x10d18840
extern int ForceFuncAlign;
extern int ForceVC6Debug;
extern FPHANDLER FpOpHandler[0x273];
extern int FpStack[16];
extern SBV* FpWebSet;
extern int Fpo_flag;
extern SYMBOL* Fpo_table;
extern SYM* Fpstack[8];
extern int Fptop;
extern POOLCHUNK* FreeChunks;
extern SYMLIST* FreeGAllocSymList;
extern SSR* FreeSsr;
extern int FromInlining;  // [D inline] 
extern FPARITHTAB FsubTab[16];
extern int FuHasDoubles;
#define FuncPtrSeg ((SYMBOL*)WvmFuncPtrRelocs)
#define FuncPtrSegKey ((unsigned)WvmFuncPtrRelocsKey)
extern unsigned FuncSymid;
#define Function_regs ((SYM*)Function)
extern TUPLE* GCCastTuples;
extern int GEH_funcinfo;
extern int GEH_opt;
extern GEHREC* GEH_rec;  // [D interf_stubs] 
extern u32 GFXPhysRegs[9];
extern SBV* GdfModifiableGlobalsAndStatics;  // [D globdf] 
extern int GenApplication;
extern int GeneralizedOPthunkx;
extern int GetFileHash;
extern ENCEMIT* GlobInitEmitList;
extern ENCEMIT* GlobInitEmitListEnd;
extern SSR* GlobTypedefList;
extern SSR* GlobalSegments;
extern int Gpfscreen;
extern u8 GrgAvoidBadFpEnterloads;
extern SBV* GrgBvAliasedCands;
extern SBV* GrgBvFpCands;
extern int GrgExcludeSymCount;
extern int HandlingControlC;
extern u8 HasExitGoto;
extern int HasFloat;
extern int HaveOpenMP;
extern SBV** HshAliasSymDeadKillVector;  // [D hash] 
extern SBV** HshAliasSymLiveGenVector;  // [D hash] 
extern int HshFPAliasKillVectorsAltered;  // [D hash] 
extern int HshInMassiveKillComputation;  // [D hash] 
extern SYM* HshIndirList;  // [D hash] 
extern int HshIndirListCnt;  // [D hash] 
extern int HshKillCleanupCount;  // [D hash] 
extern ITFBVPAIR* HshBigPasKillVectorSummary;  // [D interf_stubs] 
extern int HshPtrAliasKillVectorsAltered;  // [D hash] 
extern const GUID IID_IALink;
extern const COMGUID IID_ICOFFAuxSym;
extern const COMGUID IID_ICOFFSymRO;
extern const COMGUID IID_ICOFFSymRW;
extern const COMGUID IID_ICOFFSymTabRO;
extern const COMGUID IID_ICOFFSymTabRW;
extern const COMGUID IID_IEnumAuxSym;
extern const COMGUID IID_IEnumCOFFSymRO;
extern const COMGUID IID_IEnumCOFFSymRW;
extern const COMGUID IID_IEnumContrib;
extern const COMGUID IID_IEnumExternalFilenames;
extern const COMGUID IID_IEnumPublics;
extern const COMGUID IID_ILinkDataRO;
extern const COMGUID IID_ILinkDataRW;
extern const COMGUID IID_ILinkError2;
extern const COMGUID IID_ILinkErrorSink;
extern const GUID IID_IMapToken;
extern const GUID IID_IMetaDataAssemblyEmit;
extern const GUID IID_IMetaDataAssemblyImport;
extern const unsigned char IID_IMetaDataAssemblyImport_[16];
extern const GUID_ IID_IMetaDataDispenserEx;
extern const GUID IID_IMetaDataEmit;
extern const GUID IID_IMetaDataEmit2;
extern const GUID IID_IMetaDataImport;
extern const GUID IID_IMetaDataImport2;
extern const COMGUID IID_IObjFile2;
extern const COMGUID IID_IObjectContrib;
extern const COMGUID IID_IPublicSym;
extern const CSTREAM_GUID IID_IStream_;
extern const GUID IID_ISymUnmanagedReader;
extern const GUID IID_IUnknown;
extern const CSTREAM_GUID IID_IUnknown_;
extern const GUID IID_ProgressSink;
extern IFILE* IfileComments;
extern COFF_BUF* IfileFreelist;
extern IFILE* IfileSymbols;
extern unsigned char* Ihead;
extern int IlHas88;
extern IMMEDNODE* ImmedHashTable[64];
extern void* ImpFixupTable;
extern IMPORTNODE *ImportFree;
extern IMPORTNODE* ImportList;
#ifdef _WINDOWS_
extern HMODULE ImportedMetaDll;
#endif
extern INITIL *InitFreeList;
extern void (__cdecl *InitFuncEnd[])(void);
extern void (__cdecl *InitFuncStart[])(void);
extern INITIL *InitListHead;
extern INITIL *InitListTail;
extern SSRREFS* InitRefFreeList;
extern SSRREFS* InitRefList;
extern INITSEGNODE* InitSegList;
extern int InitialAppDomain;
#define InitilFree ((int*)InitFreeList)
extern int InlPGODisableParent;  // [D inline] 
extern int InlWeightA;
extern int InlWeightAddr;
extern int InlWeightArgConst;
extern int InlWeightCall;
extern int InlWeightCompare;
extern int InlWeightConst;
extern int InlWeightE;
extern int InlWeightLocalAddr;
extern int InlWeightLoop;
extern int InlineeNOSWITCHFIBER;  // [D inline] 
extern u32 IntPhysRegs[8];
extern const int IntRegOrder[];
extern unsigned short IntrinArgTypeBuf[8];
extern const u32 IntrinDesc[][4];
extern u8 IntrinInfo[][16];
extern INTRINNAME IntrinNameTab[];
extern INTRINTAB IntrinOpTab[];
extern struct INTRINOPMAP { u32 opcode; u32 f4, f8; } IntrinOpcodeMap[];
extern INTRINOP IntrinOpcodeTab[];
typedef struct INTRINREGARG { unsigned intrin; int reg[4]; } INTRINREGARG;
extern INTRINREGARG Intrin_regarg[43];
extern int Intsize;
extern int IsCorModule;
extern int IsVirtualLineNumber;
extern ASMINFO* ItfAsmInfoList;  // [D interf_stubs] 
extern int KeepLoopLabels;
extern KEPTNODE* KeptReplacedList;
extern int Key;
extern NAMENODE* L2NameSymtab[0x3e81];
extern SSR* L2ReplacedSymtab[0x200];
extern SSR* L2Symtab[0x4000];
extern unsigned L2SymtabMin;
extern int LabelCounter;
extern void* LabelHashMap;
extern u32 LastFileKey;
extern char* LastFileName;
extern u8 LastRecByte;
extern char LastRecKind;
extern int LastWarnEntry;
extern int LdDstRegDefCount[0x5b];
extern const int LfFpOpTab[];
extern const int LfInumTab[];
extern int LgMaxLoopNestLevel;
extern LGOLIST* LgoCvtRecycleList;
extern int LgoRebuildFlowGraph;
extern int LiAsmFile;
extern struct LISRC* LiCurSrc;
extern MODULE* LiFileModule;
extern LIFUNCTABLE* LiFuncTable;
extern u16* LiLastFilename;
extern struct LILINE* LiLineCursor;
extern struct LILINE* LiLineList;
extern void* LiMdNativeFuncTable[];
extern void* LiMdWvmFuncTable[];
extern struct LISRC* LiOpenSrc[10];
extern int LiOpenSrcCount;
extern FILE* LiSrcFile;
extern unsigned LiSrcLine;
extern struct LISRC* LiSrcList;
extern long LiSrcPos;
extern unsigned LiSrcPosLine;
extern int LibD;
extern int LibDd;
extern int LibL;
extern int LibLd;
extern int LibSrchFlg;
extern int LibT;
extern SSR* LibTab[0x80];
extern int LibTd;
extern LINRUN* LinCache;
extern unsigned short* LinCurFile;
extern struct tagSOURCEHASH* LinCurHash;
extern int LinForceNewRun;
extern LINRUN* LinHead;
extern unsigned LinLastVirtual;
extern LINRUN* LinOldest;
extern LINEREC* LineInfoCur;
#define LineOffset16 ((unsigned short)LineOffset)
extern int LinenumbersAre32bit;
extern int Listing;
extern int LmdWantOpRhos;
extern SYM* LoCdqDstReg[];
extern unsigned LoCdqOpcode[];
extern SYM* LoDivSrcReg[];
extern int LoHelperX87Regs[][4];
extern I64LIBENT LoI64LibS[];
extern I64LIBENT LoI64LibU[];
extern const OPVECT LoI64OpHi1[];
extern const OPVECT LoI64OpHi2[];
extern int LoOpClass[];
extern unsigned char LoSseClass[];
extern void* LocBlk;
extern SYM LocalFrameRegSym;
extern TEMPLIST* LocalSyms;
extern wchar_t* LocaleBuf;
extern unsigned LocaleBufLen;
extern int LocalsCount;
extern unsigned char LockedKind[];
extern int LongTypeIndex;
extern LOOP** LoopBackArc;
extern unsigned char* LoopEntryBlock;
extern unsigned char* LoopExit;
extern WGEXITS* LoopExits;
extern unsigned char* LoopZeroTrip;
extern int Loop_flag;
extern int LowerCnt[7];
extern int LowerIlToXmm;
extern int Ltcg;
extern char* LtcgCommentBuf;
extern unsigned LtcgCommentLen;
extern tagDIFFSIZE* LtcgDifferentSizeSymbolList;
extern u32 LtcgFirstKey;
extern int LtcgFlag194b0;
#define LtcgMods LtcgFirstKey
extern MODULE* LtcgModule;
#define LtcgPending ((void**)FreeChunks)
extern i64 LtcgProgressDone;
extern i64 LtcgProgressTotal;
extern int LurAddressInvolvesIv;
extern LURMOVE* LurBlockMoveCandidates;
extern int LurCompletelyCnt;
extern int LurFixedCnt;
extern TUPLE* LurInsertionPoint;
extern LURINV LurInvariantStack[0x40];
extern int LurInvariantTOS;
extern int LurLoopLevel;
extern int LurModuloDoCnt;
extern int LurMultipleExitLoops;
extern int LurPeelCnt;
extern int LurPeelLoops;
extern int LurPerformIvRenaming;
extern int LurPerformPreProcessDoWhile;
extern i64 LurPogoMinTotalCount;
extern SCCNODE *LurSccBot;
extern SCCNODE *LurSccTop;
extern SBV* LurSsaHoldingInitValues;
extern int LurUnrollCompletely;
extern int LurUnrollDoWhileLoops;
extern int LurUnrollFixedAmount;
extern int LurUnrollModuloDoLoops;
extern int LurUnrollReductions;
extern int LurUnrollWhileLoopCnt;
extern int LurUnrollWhileLoopMaxCnt;
extern int LurUnrollWhileLoops;
extern int MBAlloMap;
extern int MDCanonLocalPad;
extern u32 MMXPhysRegs[9];
extern MSGENT MSGTAB[];
extern int MSILDebug;
extern int MSILEntryRva;
extern SSR_FUNC* MSILFirstEntry;
extern int MSILHasTry;
extern int MSILInLabelScan;
extern int MSILLowered;
extern int MSILOptSize;
extern int MSILOptSpeed;
extern int MSILRvaCount;
extern void* MSILRvaMap;
extern MODULE MainMod;     // the main MODULE record [I: 0x458 bytes]
extern char **MainNames;
extern int MaxDepth;
extern short MaxFpPressure;
extern int MaxMustAlignSize;
extern const int MdCCToSetccInstr[];
extern SYM* MdLocalList;
extern int MdRegUsed[9];
extern int MdmFastcallRegs[];
extern int MdmFlexParamMap[];
extern SSR* MdmGenProlog_SecurityCookie;
extern int MdmState884;
extern int MdmState888;
extern int MdmState88c;
extern int MdmState890;
extern int MdmState894;
extern int MdmState898;
extern int MdmState89c;
extern int MdmState8a0;
extern int MdmThiscallRegs[];
extern const GUID MetaDataSetUpdate;
extern void* MetaDispenser;
extern int MetaV1;
extern wchar_t* MnUnmRatioFileName;
extern MODULE* ModListHead;
extern MODULE* ModListTail;
extern const int Mod_table[];
extern unsigned char ModuleGeneratesCode;
extern MODULE* ModuleOfInliner;
#define ModulePtr ((void*)Module)
extern u16* Modulename;
extern const int MsOpCost[];
extern const smag MsSmagTab[];
extern const umag MsUmagTab[];
extern int MscGSHasUnsafeBuffers;
extern GSNODE* MscGSPtrParamSymList;
extern SBV* MscGSVulnerableSymKeysBv;
extern TUPLE* MscInitializerList;  // [D interf_stubs] 
extern int MscNeedToCleanupParameterAppearances;
extern unsigned MscorlibAssemblyRef;
extern const unsigned short MscorlibName[];
extern int Msdos;
extern unsigned short MsgBuf[0x180];
extern void* MsgMutex;
extern const unsigned char MsilArgType[];
extern int MsilEntryCount;
extern SSR_FUNC* MsilLastEntry;
extern const unsigned char MsilLowerKind[];
extern int MsilOpTab[0xe2];
extern int MsilOpTabFE[0x21];
extern MSILREADFN MsilReadTab[0x164];     // indexed by op - 0x314
extern void* MsilRvaList;
extern SYM MxcsrSym;
extern int NMaxSections;
extern int NOpenSections;
extern NAMEENT* NameEntFree;
extern int NeedAFrame;
extern int NewSyms;  // [D inline] 
extern u16* NextArg;
extern u32* NextGFXPos;
extern u32* NextIntPos;
extern u32* NextMMXPos;
extern u32* NextXMMXPos;
extern int NoCodeGenPass;
extern int NoDataSort;
extern int NoDefault;
extern int NoExtraOPextractOnOPmfunc;
extern int NoMoreMapping;
extern int NoResetArgc;
extern unsigned short** NoResetArgv;
extern char NogroupRec[];
extern const unsigned char Nop_pad[];
extern SSRLNODE* NotReadyList;
extern int NumOfRemovedInstrs;
extern int NumOfSchedInstrs;
extern EXPRTREE** NumToExpr;
extern FILE* Obj;
extern int ObjDirty;
extern int (__cdecl *ObjFCreateFromBytesW)(OBJFOBJ** out, int machine, void* map, unsigned size, unsigned short* name, unsigned short* x, unsigned off, unsigned len);
extern tagOBJMAPLIST* ObjMapList;
extern tagOBJMAPLIST* ObjMapListEnd;
extern wchar_t* Obj_name;
extern const unsigned OmpAtomicTab1[8];
extern const unsigned OmpAtomicTab2[24];
extern OMPHELPERINFO OmpHelperArray[];
extern int OmpVarArgsCounter;
extern TUPLE *OneOpnd;
extern int OpPopCount[];
extern int OpPopForm[];
extern int OpReverseForm[];
extern const SCHOPINFO* OpSchedInfo;  // 0x10d439dc; latency at +0, unit at +8 (SchmdDagLatency, SchmdInstrFuncUnitID)
extern const SCHOPINFO OpSchedInfoP5[];
extern const SCHOPINFO* OpSchedInfoP5Ptr;
extern const signed char Opc_byte[];
extern const unsigned char Opc_enc[][6];
extern const unsigned char Opc_modrm[][6];
extern const signed char Opc_nops[];
extern int OpenedWmain234;
extern int OptChanged;
extern int OptCodeDebug;
extern unsigned char OptInstrClass[];
extern int OptPass;
extern int OptPhase;
extern int OptRef;
extern int OutlineCount;
extern int OutlineInlineCtrl;
extern SSR_FUNC* OutlineList;
extern int OutlineScanDepth;
extern SSR_FUNC* OutlineTail;
extern int OutlinedCount;
extern const unsigned __int64 OvTypeMask[9];
extern const unsigned __int64 OvTypeSignBit[9];
extern STKOVERLAY* OverlayList;  // [D interf_stubs] 
extern void* P2Handle;
extern int P2IsCOM;
#define P2StartKey ((int)P2_Start_Key)
extern unsigned P2_Start_Key;
extern wchar_t* PDBName;
extern ILMAP* PIlPtr;
extern void* PMA0_pblkEnd;
extern void* PMA0_pblkStart;
extern void* PMA4_pblkEnd;
extern void* PMA4_pblkStart;
extern int PTermParseIsNegative;
extern int Pc;
extern int PchHasSig;
extern PCHFILELIST* PchList;
extern PCHMAPENT* PchMap;
extern void* PdbProgress;
#define PgdFuncRec ((PGDFUNC*)PogoFuncRec)
#define PgdFuncRec2 ((PGDFUNC*)PogoFuncRecSave)
#define PgdFuncW1 ((int)PogoDataSetPtr)
extern BTREE* PhysSectTab;
extern int PogoAnyLateFixupBranches;
extern COMPARC* PogoArcFree;
extern BLOCKLIST* PogoBlockListFree;
extern CALLSITE PogoCallSite;
#define PogoCallSite0 (*(int*)&PogoCallSite)
extern CALLSITE* PogoCallSiteP;
extern i64 PogoCountSegment[];
extern void* PogoCurDataSet;
extern unsigned* PogoCurFuncRec;
extern POGOVALUEPROBE* PogoCurrentSwitch;
extern int PogoDat10d06988;
extern int PogoDat10d0ff9c;
extern int PogoDat10d0ffa8;
extern int PogoDat10d0ffac;
#define PogoDat10d0ffb4 ((int)DAT_10d0ffb4)
extern int PogoDat10d0ffb8;
extern int PogoDataSetKind;
extern unsigned* PogoDataSetPtr;
extern PGDS* PogoDataSetsFreeList;
extern void* PogoDbHdr;
extern int PogoDbOpened;
extern int PogoDisableCompletely;
extern int PogoDisableCompletelyAlreadyWarned;
extern i64 PogoDynBefore;
extern int PogoExpandSwitchMethod;
extern i64 PogoFgDynInstrDelta_dynBefore;
extern wchar_t* PogoFilename;
extern int PogoFinishedLoopRecog;
extern int PogoFlakyChecksums;
extern int PogoFlakyCounts;
extern int PogoFromSplitting;
extern i64 PogoFuncDynamicInstr;
struct PGOFUNCINFO { int f0[0x10]; int align; };
#define PogoFuncInfo ((struct PGOFUNCINFO*)PogoFuncRec)
extern unsigned char* PogoFuncRec;
extern int PogoFuncRecFlag;
extern unsigned char* PogoFuncRecSave;
extern SYMBOL* PogoImportEntries;
extern int PogoIncrementalAllowed;
extern int PogoIncrementalEngaged;
extern PGDS PogoInlineTmpDS;
extern int PogoInt64Expanded;
extern PGARCREF* PogoLayoutArcFree;
extern int PogoLineNumber_funcBaseLine;
extern int PogoLinkOrderIndex;
extern SYM* PogoLocalStorage;
extern void* PogoLogFile;
extern char* PogoLogFilename;
#define PogoLogicalModule ((MODULE*)PogoDbHdr)
extern int PogoLoopMarkerID;
extern i64* PogoLurGuardAndPeel_li;
extern int PogoLurGuardAndPeel_peelAmount;
extern i64* PogoLurUnrollFixed_li;
extern SSR_FUNC* PogoMasterList;
extern wchar_t PogoModuleName[0x104];
extern int PogoNoConsistencyCheck;
extern int PogoNoMDSThunks;
extern int PogoNoPGDData;
extern unsigned PogoNodeCount;
extern CGNODE** PogoNodes;
extern int PogoNonReturningBlocks;
extern int PogoNumSegments;
extern unsigned PogoOrderMax;
extern unsigned PogoOrderN;
extern CGNODE** PogoOrderTab;
extern char* PogoPGDName;
extern const unsigned char PogoProbeCase1[15];  // [D pogo] 
extern const unsigned char PogoProbeCase2[15];  // [D pogo] 
extern const unsigned char PogoProbeCase3[15];  // [D pogo] 
extern int PogoProbeFlavorInstInstr[];
extern const char* PogoProbeFlavorNames[];
extern unsigned PogoProcCount;
#define PogoProcs ((SYMBOL**)PogoNodes)
extern ARC** PogoQsArcs;
extern unsigned* PogoQsIdx;
extern CGNODE* PogoRootNode;
extern int PogoSavedFuncSpeedFlag;
extern SYM* PogoSbEHStateSym;
extern int PogoScaleID;
extern void* PogoScaleRegions;
extern int PogoScenarioDeadFunction;
extern unsigned PogoSimpleBase;
extern int PogoStaInstLiveCount;
extern void** PogoSymHash;
extern SYMBOL** PogoSymIdToSsr;
extern char PogoThunkRegA[];
extern char PogoThunkRegB[];
extern i64 PogoTotalDyn;
extern i64 PogoTotalDyn;
extern i64 PogoTotalStatic;
extern int PogoTuplesAnnotated;
extern int PogoUsingSweepData;
extern unsigned PogoVCallCount;
extern SYMBOL** PogoVCallSyms;
extern void* PogoValueBase;
extern void* PogoValueProbes;
extern int PpSsaPostColor;
extern STNODE* PpSsaTlFree;
extern PRAGATTR Pragma_attrs[];
extern int PrecisionFlag;
extern int Precision_flag;
extern int PreloadedMsgs;
extern int PrologCall;
extern int PromoteAlignChecked;
extern int PtInlHasBigStackAllocAccum;
extern int PtInlParamCost;
extern PTERMINDEP PtermIndep;
extern PTERM PtermVector[16];
extern const unsigned char QuesCostExtra[];
extern const unsigned char QuesCostTab[];
extern const unsigned QuesOpcodeTab[];
extern int QuestionHasCorsig;
extern int QuitOnLeave;
extern int RTC_GZFlag;
extern int RTC_ShorteningConvert;
extern int RTC_StackVerify;
extern int RTC_Uninit;
extern int RdrAddrBased;
extern void* RdrCaseLabelChain;
extern int RdrNoQuestion;
extern int RdrRawMode;
extern int RecordChecksum;
extern struct hashtab* RefTIHashTable;
extern unsigned RegAttrib[];
extern SYM* RegMap[0x5c];
extern char* RegName[];
extern SYM RegSymByte[];
extern char RegSymEsp[];
extern SYM* RegSymFrame;
extern int RegUsed[];
extern int RegnumToCleanSsaIndex[0x5c];
extern RELOCNODE* RelocHashTable[0x400];
extern SSR* ReturnAddr;
extern FUNC* RgnCurFunc;
extern REGION* RgnCurrentParent;
extern REGION* RgnGraph;
extern SSR* RtcAllocaListHead;
extern RTCFRAMEDESC* RtcFuncFrameDesc;
extern unsigned RtcInitEmitted;
extern unsigned RtcUninitCount;
extern unsigned RtcUninitMaxKey;
extern RTCUNINIT* RtcUninitSyms;
extern int Runtime_checks;
extern int SCHED_ccc;
extern DAGNODE* SCHED_dagExit;
extern SYM* SEH_rec;
extern void (__fastcall *InlineLevelHandlers[])(SSR*);
extern SSR* STls;
extern SYMBOL* SXData;
extern int SbDat_d4c4;
extern int SbDat_d534;
extern int SbDat_d5a4;
extern int SbDat_ed1c;
extern int SbDat_ed20;
extern int SbDat_ed24;
extern int SbDat_ed28;
extern int SbDat_ed2c;
extern SBV* SbvFree8;
extern TUPLE* SchBeginBlockTuple;
extern const short SchDefStall[];
extern TUPLE* SchEndBlockTuple;
extern const short SchOutStall[];
extern short SchPId;
extern TUPLE* SchScheduledTupleHead;
extern struct SCHUNITSTATE { int busy; int f4, f8; } SchUnit[];
extern short (__fastcall *SchmdGetFuncUnit)(int slot);
extern const short* SchmdHWT;  // heuristic weight shifts: movsx word [HWT+2i] (SchComputeStaticPriority)
extern const short SchmdHWTPost[];  // 0x10cd9830
extern const short SchmdHWTPre[];  // 0x10cd981c
extern short SchmdIssueRate;
extern short SchmdNumOfUnits;
extern short SchmdRetireRate;
extern SCHUNIT SchmdUnits[];
extern const SCHUNIT SchmdUnitsInit[];
extern SCOPEMAP* ScopeMap;
extern void* Scope_table;
extern int SearchAltPathForScope;
#define SectTree ((void*)PhysSectTab)
extern SECTNODE* Section_table[16];
extern int SegHasAttrs;
extern SEGNODE* SegList;
#define SegNameConst ((char *)ConstName)
#define SegNameText ((char *)TextName)
extern const u8 SegTypeCase[34];
extern int Seg_align;
extern int SehDefaultTryLevel;
extern SYMBOL* SehHandler;
extern int Self_build;
extern const SETCCPAT SetccPatTab[];
extern int SsaAliasedHshNo;
extern int SsaAliasedHshTableSize;
extern SBV* SsaComPlusDontRename;
extern FUNC* SsaCurrentFunc;
extern int SsaCurrentVarLimit;
extern int SsaDefTableSize;
extern int SsaFormIsValid;
extern int SsaMachineOpsHshNo;
extern int SsaMachineOpsHshTableSize;
extern int SsaOptPhiCnt;
extern int SsaUnaliasedHshNo;
extern int SsaUnaliasedHshTableSize;
extern SSAUSEVEC* SsaUseVector;
extern int SsaWantOpRhos;
extern const u8 SsrBasetypeMap[3];
extern int SsrEmitAll;
extern SSR* SsrFreeList[0x22];     // 0x10d3eb98: freed symbol records, one list per class
extern SSR* SsrFtol2;
extern int SsrHasRefs;
extern SSRLNODE* SsrLNodeFree;
extern SSRLNODE* SsrListBuckets[0x40];
extern MODULE* SsrListModule;
extern int SsrLongRefs;
extern SSRMAP* SsrMapFree;
extern int SsrOrdinal;
extern int SsrSharedCorSig;
extern int SsrTrailerOffset;
extern int StackCheck;
extern int StackThreshold;
extern SYMBOL* Std_Fpo_table;
extern int StkDontPack;
extern int Switch_Parameters[8];
extern SYM** SymExCode;
extern SSRREFN* SymKeyFreeList;
extern SYM* SymList;
extern char SymNameBuf[0x1038];
extern char SymNameBuf2[0x1038];
extern char SymNameFlag;
extern const char* SymNameFmtIndex;
extern const char* SymNameFmtOffset;
extern SYM** SymRethrow;
extern SYM* SymSize;
extern SYM** SymStorage;
#define SymTree ((void*)CoffSymTab)
extern const u8 SymnamesCase[0x20];
extern SSR** Symtab;
extern int Synchronous_EH;
extern TCF* TCFfree;
extern TCF* TCFstack;
extern TUPLE* (__fastcall* PrefetchHandlers[])(TUPLE*);
extern const char* TextName;
extern TKHASHNODE* TkHash[0x29];
extern SSR* Tls;
extern char TmpBufName[];
extern wchar_t TmpWBufName[];
extern char Tmp_bufname[0x1020];
extern char Tmp_bufname2[0x1020];
extern wchar_t Tmp_wbufname_[];
extern void* TokenMapFrom[256];
extern void* TokenMapTo[256];
extern int Trylevel;
extern ITFTRYREC* Trylist;
extern TUPLE* TuRoot;
extern const unsigned TupCCChain[16];
extern const int TupCCEncodeI[];
extern const unsigned TupCCExclude[16];
extern const unsigned char TupCCInverse_[];
extern const unsigned char TupCCUnsigned[];
extern TUPLE *TupCheckStack;
extern TUPLE *TupCheckStack2;
extern TUPLE* TupEpilogHelper;
extern TUPLE* TupFreeListLabel;
extern TUPLE* TupMinusOne;
extern TUPLE* TupPrologHelper;
extern SCCNODE* TupReductionWorkList[32];
extern int TupReductionWorkListTos;
extern void* TupSizeFreeList0;
extern void* TupSizeFreeList1;
extern TUPSTACK* TupStackFree;
extern TUPLE* TupZero;
extern TY TyUPtrType;
extern void* UIHandle;
extern const int UTC_KNOWN_WARNINGS[];
#define UnitSymList ((SYMLIST*)KeptReplacedList)
extern int UseOldHandlers;
extern int UserProbe_Flag;
extern struct tagVALTABLEENTRY** ValTable;
extern unsigned char *VarSig;
extern unsigned char VarSigBuf[0x400];
extern int VarSigByteCount;
extern int VarSigMaxCount;
extern BTREE* VirtSectTab;
extern EHCLAUSE* WVM_eh_head;
extern EHCLAUSE* WVM_eh_tail;
extern int WideAsmIL;
extern char **WideMainNames;
extern WPACONSTINFO* WpaConstInfoTab;
extern SBV* WpaDynInitializerSideEffect;
extern SYMLIST* WpaEntryPointsBeingAddrTaken;
extern SBV* WpaInitializedTrackableGlobals;
extern WPASUMMARY* WpaModConservativeSummarySideEffect;
extern SYMLIST* WpaNoRestrictSyms;
extern WPACONSTINFO* WpaRangeConstTab;
extern WPARANGEDESC** WpaRangeTab;
extern WPASUMMARY* WpaRefConservativeSummarySideEffect;
extern struct WPARANGEDESC** WpaSSARangeTab;
extern int WpaSawIntrinsicAC;
extern int WpaTDPass;
extern int WpaTdMdState[8];
extern int Wrn4715;
extern int Wrn4786;
extern SYM** WrnAutoSyms;
extern WRNSYMLIST* WrnSymListFree;
extern int WvmDat10d0d4cc;
extern int WvmDat10d0d53c;
extern int WvmDat10d0d5ac;
extern int WvmEHClauseCount;
extern SSR* WvmFuncPtrRelocs;
extern int WvmFuncPtrRelocsKey;
extern u8 WvmHasSwitch;
extern SSR* WvmIndirCallSymbol;
extern unsigned char WvmInstrEncodeRef[];
extern unsigned char WvmInstrEncodeStd[];
extern unsigned short WvmLoConvOpcode[];
extern const unsigned WvmLoConversion[49];
extern unsigned short WvmLoLdcOpcode[];
extern unsigned short WvmLoLoadArrElemOpcode[];
extern unsigned short WvmLoLoadIndOpcode[];
extern unsigned short WvmLoOvConvOpcode[];
extern unsigned short WvmLoOvConvUOpcode[];
extern unsigned short WvmLoStoreArrElemOpcode[];
extern unsigned short WvmLoStoreIndOpcode[];
extern unsigned char WvmOpBytes[][3];
extern int WvmOpClass[];
extern unsigned char WvmOpFlags[];
extern const char* WvmOpName[];
extern int WvmOpNoImm[];
extern int WvmParamIndex;
extern unsigned char WvmRPPools[0x40];
extern const WVMREFENT WvmRefOpcodeTab[];
extern unsigned char WvmRetypeIdx[];
extern WVMSHORTMAP WvmShortOpcodeMap[];
extern SSR* WvmSsrCallUnwindDelDtor;
extern SSR* WvmSsrCallUnwindDtor;
extern SSR* WvmSsrCallUnwindVecDtor;
extern signed char WvmStackPop[];
extern signed char WvmStackPush[];
extern TUPLE* WvmStreamHead;
extern TUPLE* WvmStreamTail;
extern unsigned char WvmTabA[];
extern unsigned char WvmTabB[];
extern unsigned char WvmTabD[];
extern void* WvmThisName;
extern int WvmUnsupportedCode;
extern u32 WvmUnsupportedCodeFlags;
extern void* XCOFFObj_vftable[];
extern void* XEnumPublics_vftable[];
extern u32 XMMXPhysRegs[9];
extern void* XObjFile2_vftable[];
extern void* XObjHandler2_vftable[];
extern int XmmChainAllocated;
extern XMMCHAINSTK* XmmChainHead;
extern TUPLE *ZeroOpnd;
extern unsigned __security_cookie;  // [D probe_utccom] 
extern SSR* addsegment_lastGlobalSegment;
extern int bIsStdErrConsoleEvaluated;
extern int bIsStdErrConsoleResult;
extern int bisDbOutputStreamConsoleEvaluated;
extern int bisDbOutputStreamConsoleResult;
extern int colCur;
extern DAGNODE* dagEntry;
extern DAGGRAPH* dagGraph;
extern DAGNODE* dagPrev;
extern DBTMPREGS* dbTmpregs;
extern void (__fastcall* dbg_entry)(FUNC* f);
extern int dbprintFlag;
extern int fEBPisParam;
extern int fRiscCallees;
extern const int f_opc_m_r_table[6];
extern const int f_opc_m_table[6];
extern const int f_opc_p_table[6];
extern const int f_opc_r_p_table[6];
extern const int f_opc_r_table[6];
extern const int f_opc_table[6];
extern int foreach_ssr_ix;
extern SSR* foreach_ssr_saved_ssr;
extern SSR** foreach_ssr_saved_symtab;
extern int fpStack;
extern int fpStackSave[16];
extern short fpTop;
extern int fpWork[7];
extern int fpd;
extern int fpdSave;
extern short fpsd;
extern int funcfpo;
extern int funcletCount;
extern int g1;
extern int g2;
extern int g3;
extern int g4;
extern int g5;
extern int g6;
extern int g7;
extern int g_10d0d068;
extern int g_10d0d06c;
extern int g_10d0d3c8;
extern int g_10d0d4cc;
extern int g_10d0d53c;
extern int g_10d0d5ac;
extern int g_10d0ed44;
extern int g_10d0ed48;
extern int g_10d0ed4c;
extern int g_10d0ed50;
extern int g_10d0ed54;
#define g_10d0eee8 ((int)LinCache)
#define g_10d0eeec ((int)LinHead)
#define g_10d0eef0 ((int)LinLastVirtual)
extern int g_10d0eef4;
extern int g_10d0eef8;
extern short* g_10d0eefc;
extern int g_10d0ef00;
extern u16 g_10d40c30;
extern unsigned g_10d40c38;
extern int g_10d40c3c;
extern SBV* garr[100];
extern void* hSemaphore;
extern int hiTry;
extern const IFENTRY ifaces_CC2[];
extern const IFENTRY ifaces_CCOFF[];
extern const IFENTRY ifaces_CCOFFAuxSym[];
extern const IFENTRY ifaces_CCOFFSym[];
extern const IFENTRY ifaces_CEnumExternalFilenames[];
extern const IFENTRY ifaces_CLinkData[];
extern const IFENTRY ifaces_CLinkError[];
extern const IFENTRY ifaces_CObjectContrib[];
extern const IFENTRY ifaces_CPublicSym[];
extern DAGNODE* issueArray[];
extern int lengthOfReadyList;
extern unsigned mapCtr;
extern unsigned mappedILSize;
extern wchar_t mbuff[];
extern msnode** mulshift_hash_table;
extern int multiplier;
extern int needAdjCallAgi;
extern int nextId;
extern int nodesFromInlining;
extern void (__fastcall* obj_FPOfixoffset)(int off, SSR* sym);
extern void (__fastcall *obj_entry)(void*);
extern void (__fastcall *obj_entryend)(void*);
extern void (__fastcall* obj_fix2faroffsets48)(int off, SSR* sym, SSR* sym2);
extern void (__fastcall* obj_fixTokenOffset)(int off, SSR* sym, int one);
extern void (__fastcall *obj_fixbase)(int off, SSR* s);
extern void (__fastcall* obj_fixfaroffset48)(int off, SSR* sym);
extern void (__fastcall *obj_fixoffset)(int off, SSR* s);
extern void (__fastcall *obj_fixrelative)(int off, SSR* s);
extern void (__fastcall *obj_fixup)(unsigned off, SSR* sym, int type);
extern void (__fastcall* obj_initfunc)(SSR_FUNC* e, int ehprolog);
extern void (__fastcall* obj_mbyte)(const void* data, unsigned len);
extern void (__fastcall* obj_mbyteTarget)(unsigned char* buf, int len);
extern void (__fastcall* obj_setcurrent)(SYMBOL* seg);
extern void (__fastcall *obj_startcode)(void);
extern void (__fastcall *obj_stopcode)(void);
extern u32 p2symtab_10d0d118;
extern int p2symtab_10d1882c;
extern const P2SWITCH p2tab[];
extern void (__fastcall *pdb_end)(void);
extern void (__fastcall* pob_comment)(COMMENT* c);
extern void (__fastcall *pob_end)(void);
extern void (__fastcall *pob_funcptrreloc)(unsigned, int);
extern int (__fastcall *pob_initrec)(void*, int);
extern void (__fastcall *pob_outputsymbol)(void* sym);
extern void (__fastcall *pob_tokenfuncptrreloc)(unsigned, int);
extern int preRegAssignEBPUsed;
extern int preSched;
extern DAGNODE* readyHead;
extern DAGNODE* readyTail;
extern SBV* sbvVars;
extern int ssaAllocOrdinal;
extern BLOCK** ssaBlockUniv;
extern OPTRENAME** ssaDefMap;
extern int ssaDefOrdinal;
extern void** ssaDomTreeChildren;
extern int* ssaHshMap;
extern SBV* ssaIDF;
extern SBV* ssaOptAliasedBv;
extern SSAHSHNODE** ssaOptAliasedHsh;
extern OPTRENAME** ssaOptAliasedRenameStack;
extern SBV* ssaOptMachineOpsBv;
extern OPTRENAME** ssaOptMachineOpsRenameStack;
extern SBV* ssaOptUnaliasedBv;
extern SSAHSHNODE** ssaOptUnaliasedHsh;
extern OPTRENAME** ssaOptUnaliasedRenameStack;
extern int ssaPhis;
extern BLOCK** ssapdl;
extern int ssatos;
extern int ssrCxxEHTokens[5];
extern STATENODE* stateStack;
extern SSR* symSegCur;
extern const char szNewline[];
extern unsigned long long totalNumberOfFunc;
extern unsigned long long totalNumberOfMnFunc;
extern SDUTMP* treeTopTmps;
extern int* tryOpen;
extern TUPLE* tuFDlab;
extern TUPLE* tupRegTmpVar[];
extern const char vt_CCOFFAuxSym_XCOFFAuxSym[];
extern const char vt_CCOFFSym_XCOFFSymRO[];
extern const char vt_CCOFFSym_XCOFFSymRW[];
extern const char vt_CCOFFSym_XEnumAuxSym[];
extern const char vt_CCOFF_XCOFFSymTabRO[];
extern const char vt_CCOFF_XCOFFSymTabRW[];
extern const char vt_CCOFF_XEnumCOFFSymRO[];
extern const char vt_CCOFF_XEnumCOFFSymRW[];
extern const char vt_CCOFF_XEnumContrib[];
extern const char vt_CEnumExternalFilenames_XEnum[];
extern const char vt_CEnumExternalFilenames_XEnum2[];
extern const char vt_CLinkData_XLinkDataRO[];
extern const char vt_CLinkData_XLinkDataRW[];
extern const char vt_CLinkError_XLinkError2[];
extern const char vt_CObjectContrib_XObjectContrib[];
extern const char vt_CPublicSym_XPublicSym[];

#ifdef __cplusplus
}
#endif
#endif
