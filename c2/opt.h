// The global optimizer: globopt.obj (Gopt*, GlobalOptimize), globlopt.obj (the loop optimizer Lopt*, plus
// DisamRemoveConvert/DisamCalcBinary; src/c2/globlopt.c), value numbering (hash.obj, Hsh*), interference
// (interf.obj, Itf*), sdu.obj, opt.obj. Loop records are il.h's LOOP (GLOOP is the same type).
// Signatures from cl 15.00's names (tools/c2sigs.py); `regs:` where the 14.00 register convention was read.
// Included by c2.h; include c2.h, not this file.
#ifndef C2_OPT_H
#define C2_OPT_H
#ifdef __cplusplus
extern "C" {
#endif

/* two-word list node from GoptListAlloc's free list (GoptListNextAvail). SYM.defs/uses, LOOP.subsume/initInfo,
 * the Lopt candidate lists. [C] */
typedef struct GOPTLIST {
    struct GOPTLIST* next;  // 0x00
    void* data;             // 0x04 (a TUPLE* or SYM* per list)
    void* aux8;             // 0x08 nodes are 16 bytes apart (GoptListAlloc 0x10b4a400): single-use copy prop keeps
    void* auxc;             // 0x0c the def/leaf (+8) and the use/leaf (+0xc) here (GoptSingleUseCpropUse/Def) [C]
} GOPTLIST;

/* GOPTLIST push / pop on the shared node free list (GoptListNextAvail; GoptListAlloc refills it, and LTCG often
 * inlines that refill as getmem(5, 0xff8) + a link loop). The pop also writes the head back when the list is
 * empty. [C shape] */
#define GOPT_LIST_PUSH(head, x) do { GOPTLIST* n_; if (!GoptListNextAvail) GoptListAlloc(); n_ = GoptListNextAvail; \
    GoptListNextAvail = n_->next; n_->data = (void*)(x); n_->next = (head); (head) = n_; } while (0)
#define GOPT_LIST_POP(head, x, T) do { GOPTLIST* n_ = (head); GOPTLIST* x_; if (n_) { x_ = n_->next; \
    (x) = (T)n_->data; n_->next = GoptListNextAvail; GoptListNextAvail = n_; } else { (x) = 0; x_ = 0; } \
    (head) = x_; } while (0)     /* the head is written back also when the list is empty (10b4f4e4) */

/* induction-variable record returned by LoptFindBestIV / LoptFindNextIV (15.00: struct _induct):
 * getmem(5, 0x14) in LoptFindNextIV 0x10b3f392; LoptFindBestIV chains them through +0x10. [C] */
typedef struct INDUCT {
    SYM*   iv;              // 0x00 the derived induction variable (a hash var whose value is base op step) [C]
    TUPLE* step;            // 0x04 the other operand of its defining expression (the non-base leaf) [C]
    u32    opcode;          // 0x08 LoptTranslateOpcode of that expression's opcode [C]
    SYM*   base;            // 0x0c the variable it is derived from [C]
    struct INDUCT* next;    // 0x10 [C]
} INDUCT;

/* hash kill-list node: HshInsertKill 0x10b604d0, getmem(0xb, 0x10). SYM.kills (+0x38) lists the nodes whose
 * killer is the SYM (linked by next), SYM.killedBy (+0x3c) the nodes where it is killed (nextKilled). [C] */
typedef struct HSHKILL {
    struct HSHKILL* next;       // 0x00 in killer->kills
    struct HSHKILL* nextKilled; // 0x04 in killed->killedBy
    SYM*  killed;               // 0x08 hash var whose value depends on killer [C]
    SYM*  killer;               // 0x0c [C]
} HSHKILL;

/* points-at sets (PAS): PointsAtSets[pas] is a PASNODE list; a SYM of kind SK_12 in it stands for a nested list
 * kept at SYM.pasList (+0x34). PASMap maps indexes >= NextPasIndex (16-byte entries, +0 = the real index). [C] */
typedef struct PASNODE { struct PASNODE* next; SYM* sym; } PASNODE;
// PASMap entry of a value-numbered PAS index (ItfNewPASAux 0x10b72c50): the bytes [offset, offset + size) from the
// pointer value valnum, within real PAS pas [C]
typedef struct PASMAPENT {
    u32  pas;               // 0x00 the real PAS index
    u32  valnum;            // 0x04 value number of the pointer (MaxGlobalValueNum++)
    u32  size;              // 0x08 bytes (TY & 0xfff of the reference)
    long offset;            // 0x0c from the pointer
} PASMAPENT;

// accessors kept from globlopt.c's first pass (the fields are named in il.h now)
#define SYM_KILLS(s)    ((s)->kills)
#define SYM_PASLIST(s)  ((s)->pasList)
#define SYMX(s)         ((SYM*)(s))                 // SYMX(s)->gflags / ->defs / ->uses
#define TUP_GMARK(t)    (((u8*)(t))[0x1d])          // INSTRHDR.seqno high byte: the optimizer's mark
#define BLK_AVAILIN(b)  ((b)->availIn)              // BLOCK+0x50
#define BLK_AVAILOUT(b) ((b)->availOut)             // BLOCK+0x54

/* ---- globlopt.obj data (defined in globlopt.c) ----------------------------------------------------------- */
extern u8 LoptRemoveArtificialSideEffects, LoptInGlobLoopOpt, LoptKeepDeadStoredIrregularInductiveVars;
// 0x10d0d750: not a set but a SYM key (-1 = none), the one equivalence-class member that stays an IV
// (LoptCheckEquivClassVars / Helper) [C]
extern u32 LoptMustBeInductionVariable;
extern SBV *LoptInductionVariable, *LoptIrregularInductionVariableBases,
    *LoptRegionConstant, *LoptScalarReplacement, *LoptNonInductionVariable, *LoptCantCopyProp,
    *LoptInductionVariableWidenOk, *LoptInitializedWithInductionVariable, *LoptAvail, *LoptInitAssign,
    *LoptEquivInductionVariables, *LoptScratch, *LoptSymReferenced;
extern GOPTLIST *LoptCandidateList, *LoptScratchList, *LoptDeleteList, *LoptInitList;
// SYM work list linked through SYM.hshIndirNext (+0x30); empty = (SYM*)-1 (LoptMakeIVorRC 0x10b3d730) [C]
extern SYM *LoptSymWorkListHead, *LoptSymWorkListTail;
extern u16 LoptCounterType;
extern TUPLE* LoptFinalValueLoopControl;    // the loop-control final-value assign
extern TUPLE* LoptLoopCountTemp;
extern TUPLE *LoptScratchBufferTail, *LoptScratchBufferHead, *LoptCalcBufferTail, *LoptCalcBufferHead;
// 0x10d0ed1c, which is Pools[5] (memallo's kind-5 pool, 0x10d0ecb8 + 5 * 0x14): LoptInit/LoptTerm reset it as
// freememInl(5) does. globlopt.c defines it as its own variable for the probe build.
extern POOL LoptPool;

/* ---- globopt.obj data ------------------------------------------------------------------------------------- */
extern SBV *GoptAvail, *GoptLoopAltered, *GoptLoopLiveIn, *GoptLoopHoisted, *GoptLoopLiveOut,
    *GoptLoopLandingPadAvailOut, *GoptLoopSinkPadAvailOut;
extern int GoptLoopUpdateLiveOut;           // 0x10d0d7b4 a 0/1 flag [C]
extern GOPTLIST* GoptListNextAvail;         // 0x10d0d7c8
// 0x10d12318: the insertion point in the landing pad: loop->pad->end, the TK_BLOCK after it; inits are made
// TupInsertBefore it (LoptMakeLoopCountTemp, LoptLinearFunctionTestReplace) [C]
extern TUPLE* GoptLandingPad;
extern GOPTLIST* GoptTupRehash;             // 0x10d12324 instructions to rehash (GoptOptimizeInstr pops them)
extern u8 GoptDeletedInductionVariableUse, GoptIgnoreIncrements, GoptDoRehashEditAssigns, GoptDoIVCPROPCHECK,
    GoptDoCSE, GoptFlowAltered;
extern TUPLE* GoptNext;                     // 0x10d12328 next tuple of the block walk; folds that delete move it [C]
extern u8 GoptDoTMPCPROP, GoptDoBranchFold;  // 0x10d0f806, 0x10d0f803 [C]
// GoptReverseCopyProp's work list: SYMs linked through SYM.hshIndirNext, (SYM*)-1 = empty; 0 in the link = not
// on the list (GoptReverseCopyProp 0x10b4d059) [C]
extern SYM* GoptReverseCopyPropList;        // 0x10d0d7c0
extern GOPTLIST* GoptExpressionOptimizeList;// 0x10d0d7cc instructions to re-optimise (GoptSingleUseCopyProp) [C]
extern SBV* GoptSingleUseCopyPropCandidates;// 0x10d1232c SYM keys; GoptSingleUseCopyProp frees it [C]
extern BLOCK* GoptInstrBlock;               // 0x10d12294 block GoptSetInstrBlock stores (SduWalkTree2 callback) [C]
extern int GoptLoopOptimizeThreshold;       // 0x10d0d390 loops of at most this many blocks use GdfAvailableExpressions [C]
// GlobalOptimize's phase: 0 simple folding, 1 first block pass, 2 loops, 3 CSE pass (0x10d12320) [C]
extern int GoptPass;
extern u8 GoptAssumesRemoved;               // 0x10d0f7ba GoptRebuildSdsu runs after OPASSUMEs were removed [C]
extern u8 GoptDeletedLoopLiveInVariable;    // 0x10d0f7bb set: GlobalOptimize runs one more dead-store pass [C]
extern u8 GoptInSdsuForm;                   // 0x10d0f7c2 1 from GoptInitFunc until HshBuildTable [C]
extern u8 GoptHasConstantReturnValues;      // 0x10d0f7ff -> CGNODE.flags |= 0x200 [C]
extern u8 GoptDoConstantCompare, GoptDoRCE, GoptDoFullRehash;   // 0x10d0f802, 0x10d0f83e, 0x10d0ef8f [C]
extern u8 GoptDoICM;                        // 0x10d0f807 set while GoptOptimizeLoopHelper hoists invariants
extern SBV* GoptLoopDeadIn;                 // 0x10d0d7c4 loop's dead-in set (BLOCK.gDead3c of the head)
extern SBV* GoptGlobalRefs;                 // 0x10d0d7d4 keys of globals whose initializer is read [C]
extern int GoptKillCnt;                     // 0x10d1231c GoptUpdateAvail bumps it; SYM.killStamp records it [C]
extern GOPTLIST* GoptConstantCompareBlkList;// 0x10d0d7d0 blocks that lost an arc to GoptRedirectConstantCompareJump [C]
extern int UninitVars;                      // 0x10d12274 GoptCleanUp clears it (owner obj unknown) [I]

/* ---- hash.obj data ---------------------------------------------------------------------------------------- */
// kill vectors by PAS index (HshUpdateKillVectors 0x10b603cc): what a store through / to a variable of that PAS kills
extern SBV** HshAliasIndirKillVector;      // 0x10d11fac
extern SBV** HshAliasSymKillVector;        // 0x10d11fb0 (entries may be 0)
extern SBV* HshRhsTmpAssigns;              // 0x10d11f9c assignments to SK_TMP hash vars (HshEnterAssign 0x10b5f5de) [I name]
extern HSH* HshTable[101];
extern int HshTableSize;
extern SBV *HshTmps, *HshAssigns;
extern TUPLE* HshSrcArray[];
extern PASMAPENT* PASMap;                // 0x10d11694 interf.obj
extern PASNODE** PointsAtSets;           // 0x10d116b0 interf.obj
extern void* rgpScalarReplaceHash[];

/* ---- globlopt.obj's functions, in address order ---------------------------------------------------------- */
void __fastcall LoptOptimizeLoop(GLOOP* loop, FUNC* func);  // 10b39c50
void __fastcall LoptInitFunc(FUNC* func);  // 10b39df0
void __fastcall LoptInit(GLOOP* loop);  // 10b3a040
void __fastcall LoptTerm(GLOOP* loop);  // 10b3a670
void __fastcall LoptTermFunc(FUNC* func);  // 10b3ace0
u8 __fastcall LoptIsInductionVariable(TUPLE* t);  // 10b3af50
TUPLE* __fastcall LoptGetSubsumeInfo(TUPLE* t, GLOOP* loop);  // 10b3af80
u8 __fastcall LoptIsLoopLiveOut(TUPLE* t);  // 10b3afc0
u8 __fastcall LoptIsLoopLiveIn(TUPLE* t);  // 10b3b050
u8 __fastcall LoptIsRegionConstant(TUPLE* t);  // 10b3b080
u8 __fastcall LoptRegionConstRequiresReg(TUPLE* t);  // 10b3b0e0
u8 __fastcall LoptIsLengthened(TUPLE* t);  // 10b3b120
void __fastcall LoptFindNonInductionVariables(GLOOP* loop);  // 10b3b170
int __fastcall LoptClearInductionVariable(TUPLE* t);  // 10b3bc90
int __fastcall LoptFindInductionVariables(GLOOP* loop);  // 10b3bd20
int __fastcall LoptCheckEquivClassVars(GLOOP* loop);  // 10b3c210
int __fastcall LoptCheckEquivClassVarsHelper(TUPLE* o, SYM* s, u32 key);  // 10b3c390
u8 __fastcall LoptCanonInductionVariableRef(TUPLE* o, TUPLE* instr);  // 10b3c440
u8 __fastcall LoptCanonInductionVariables(GLOOP* loop);  // 10b3c590
TUPLE* __fastcall LoptFindSymSet(TUPLE* t);  // 10b3c630
TUPLE* __fastcall LoptGetArg(int n, TUPLE* instr);  // 10b3c650
TUPLE* __fastcall LoptFindIncrementAddSub(SYM* v);  // 10b3c6d0
GOPTLIST* __fastcall LoptFindCandidates(GLOOP* loop, int mode);  // 10b3c730
void __fastcall LoptAddCandidate(TUPLE* t);  // 10b3d480
TUPLE* __fastcall LoptGetCandidate(void);  // 10b3d4c0
void __fastcall LoptAddScratch(TUPLE* t);  // 10b3d4f0
u8 __fastcall LoptAddDeleteList(TUPLE* t);  // 10b3d530
void __fastcall LoptPurgeDeleteList(void);  // 10b3d580
TUPLE* __fastcall LoptMakeIVorRC(u16 ty, u32 op, TUPLE* s1, TUPLE* s2);  // 10b3d730
TUPLE* __fastcall LoptGenExpression(u16 ty, TUPLE* t, TUPLE* where, u8 force);  // 10b3d8c0
int __fastcall LoptSymIsBadSRCandidateMul(SYM* sym);  // 10b3dc70
int __fastcall LoptSymHasSRBlockingHshDefs(SYM* sym);  // 10b3dd70
int __fastcall LoptSrcIsBadSRCandidateMul(TUPLE* s);  // 10b3ddf0
u32 __fastcall LoptTranslateOpcode(u32 op);  // 10b3de40
int __fastcall LoptHasMoreUses(TUPLE* leaf, TUPLE* t);  // 10b3ded0
void __fastcall LoptDeleteExpression(TUPLE* t);  // 10b3df40
void __fastcall LoptStrengthReduce(GLOOP* loop, FUNC* func, u8 reopt);  // 10b3e000
int __fastcall LoptIsIrregularIV(SYM* sym);  // 10b3ed70
void __fastcall LoptChangeLeafType(TUPLE* t, u16 ty);  // 10b3ee20
INDUCT* __fastcall LoptFindBestIV(SYM* sym, TUPLE* init, GLOOP* loop, u16 ty, int lo, int hi);  // 10b3f010
INDUCT* __fastcall LoptFindNextIV(GLOOP* loop, INDUCT* prev, SYM* base, TUPLE** pinit, u16 ty, int lo, int hi);
    // 10b3f070
int __fastcall LoptDerivationDepth(SYM* sym, SYM* base, int depth);  // 10b3f3e0
void __fastcall LoptLFTRCmp(TUPLE* cmp, GLOOP* loop, FUNC* func);  // 10b3f4b0
int __fastcall LoptOverflowIV(TUPLE* ivs, TUPLE* cmp, TUPLE* bound, GLOOP* loop, int up, int down);  // 10b3faa0
TUPLE* __fastcall LoptGetInitValue(TUPLE* leaf, GLOOP* loop);  // 10b3fb60
TUPLE* __fastcall LoptLoopTailCompare(BLOCK* b, TUPLE** pbr);  // 10b3fbd0
int __fastcall LoptConsistentTypes(TUPLE* leaf);  // 10b3fc50
u8 __fastcall LoptCalcLoopCount(GLOOP* loop, FUNC* func);  // 10b3fe50
TUPLE* __fastcall LoptFinishLoopCount(GLOOP* loop, TUPLE* iv, TUPLE* cmp, TUPLE* limit, TUPLE* branch);  // 10b400f0
TUPLE* __fastcall LoptMakeLoopCountTemp(GLOOP* loop, FUNC* func);  // 10b402c0
TUPLE* __fastcall LoptConvertLoopCount(GLOOP* loop, u16 ty, FUNC* func);  // 10b404b0
void __fastcall LoptCountedLoop(GLOOP* loop, FUNC* func);  // 10b404f0
u8 __fastcall LoptBoundOk(u16 ty, u32 op, TUPLE* a, TUPLE* b, GLOOP* loop);  // 10b40760
void __fastcall LoptLinearFunctionTestReplace(GLOOP* loop, FUNC* func);  // 10b40960
void __fastcall LoptEliminateInductionVariables(GLOOP* loop, FUNC* func);  // 10b40c00
void __fastcall LoptSubsumeInductionVariables(GLOOP* loop, FUNC* func);  // 10b40dd0
void __fastcall LoptSaveSubsumeInductionVariableInfo(GLOOP* loop);  // 10b40fe0
void __fastcall LoptSimpleCopyPropagate(GLOOP* loop);  // 10b410e0
void __fastcall LoptNestedInit(GLOOP* loop, int set);  // 10b411c0
void __fastcall LoptOptimizeBlocks(GLOOP* loop, FUNC* func, int flags);  // 10b41230
BLOCK* __fastcall LoptGetLastBlock(GLOOP* loop);  // 10b414a0
void __fastcall LoptCalcDefUse(GLOOP* loop);  // 10b41500
void __fastcall LoptCalcClear(void);  // 10b417c0
void __fastcall LoptScratchClear(void);  // 10b41800
TUPLE* __fastcall LoptDiffToConst(TUPLE* t);  // 10b41840
TUPLE* __fastcall LoptCalcLoopLength(GLOOP* loop, TUPLE* init, TUPLE* limit, TUPLE* step, u8 dom, TUPLE* branch);
    // 10b41950
TUPLE* __fastcall LoptCountCalculator(TUPLE* a, TUPLE* b, TUPLE* step, TUPLE* extra, u16 ty, u8 upward, u8 dom, u8 bothConst, u8 sgn);
    // 10b421d0
TUPLE* __fastcall LoptCountLimitCalculator(TUPLE* b, TUPLE* step, TUPLE* n, u16 ty, u8 upward, u8 dom, u8 bothConst, u8 swapped);
    // 10b425a0
TUPLE* __fastcall LoptFoldCmp(TUPLE* x, TUPLE* y, u8 cc);  // 10b42880
TUPLE* __fastcall LoptCalcBinary(TUPLE* a, TUPLE* b, u32 op);  // 10b42940
void __fastcall DisamRemoveConvert(TUPLE* list);  // 10b42b30
TUPLE* __fastcall DisamCalcBinary(TUPLE* a, TUPLE* b, u32 op, GLOOP* loop);  // 10b42c50
void __fastcall LoptReplaceInductionVariable(GLOOP* loop, TUPLE* newDef, TUPLE* oldDef, TUPLE* addend, int* count);
    // 10b42f50
u8 __fastcall LoptCheckBlockMoveInitInterf(TUPLE* srcMem, TUPLE* dstMem, TUPLE* move, GLOOP* loop, u8* partial);
    // 10b434d0
u8 __fastcall LoptBlockDominatesAllExits(BLOCK* b, GLOOP* loop);  // 10b436e0
TUPLE* __fastcall LoptCalcBlockLength(GLOOP* loop, i64 n, FUNC* func);  // 10b43740
void __fastcall LoptAppendBlockMoveInitType(TUPLE* call, u16 ty, u8 flag);  // 10b43880
unsigned __fastcall LoptGetBlockMoveInitType(TUPLE* call, u8* flag);  // 10b438e0 eax movzx (P4)
TUPLE* __fastcall LoptGenerateBlockMoveInit(TUPLE* value, TUPLE* dstAddr, unsigned dstPas, u8 dstAlign, unsigned srcPas, u8 srcAlign, u16 ty, u8 flag, TUPLE* count, TUPLE* where);
    // 10b43920 14.00 slot use (P4)
TUPLE* __fastcall LoptGetRegionConstantValue(TUPLE* leaf, GLOOP* loop);  // 10b43c90
TUPLE* __fastcall LoptCalcRegionConstantValue(TUPLE* leaf, GLOOP* loop);  // 10b43d00
void __fastcall LoptBlockMoveInit(GLOOP* loop, FUNC* func);  // 10b43e60
void __fastcall LoptHoistFinalValues(GLOOP* loop, FUNC* func);  // 10b44660
u8 __fastcall LoptScalarReplace(GLOOP* loop, FUNC* func);  // 10b449d0
void __fastcall LoptUpdateLoopAltered(GLOOP* loop);  // 10b460a0
u8 __fastcall LoptRemoveEmptyLoop(GLOOP* loop, FUNC* func);  // 10b461b0
TUPLE* __fastcall LoptFindCommonBase(TUPLE* a, TUPLE* b);  // 10b464d0
TUPLE* __fastcall LoptBuildNewCommonBase(TUPLE* common, TUPLE* x, TUPLE* t);  // 10b466d0
TUPLE* __fastcall LoptGetCommonBase(TUPLE* e, TUPLE* cand, TUPLE* x, TUPLE* step, u32 op, GLOOP* loop, FUNC* func);
    // 10b467d0
TUPLE* __fastcall LoptRegenIV(TUPLE* nb, u16 ty, TUPLE* step, u32 op, SYM* sym, int addCand, GLOOP* loop, FUNC* func);
    // 10b468f0
u8 __fastcall LoptCombineInterf(TUPLE* a, TUPLE* b, TUPLE* x);  // 10b46bc0
u8 __fastcall LoptCombineInductionVariables(GLOOP* loop, FUNC* func);  // 10b46c00
void __fastcall LoptUpdateUseInAddressMode(TUPLE* leaf, TUPLE* old, TUPLE* new_);  // 10b47420
TUPLE* __fastcall LoptGenAddressModeExpression(TUPLE* mem, TUPLE* where);  // 10b47450
TUPLE* __fastcall LoptGenAddressModeExpressionCommon(TUPLE* where, TUPLE* mem, u16 ty);  // 10b476a0
u8 __fastcall LoptFoldIntoAddressMode(TUPLE* instr, TUPLE* mem, TUPLE* leaf, u32 op, TUPLE* base, TUPLE* other, u8 doit);
    // 10b477a0
void __fastcall LoptBuildAddressModes(GLOOP* loop);  // 10b47a90
int __fastcall LoptGetCanonIV(GLOOP* loop, SYM* sym, TUPLE** iv, TUPLE** scale, TUPLE** add);  // 10b48940
TUPLE* __fastcall LoptUseOrDefInRange(TUPLE* leaf, TUPLE* from, TUPLE* to);  // 10b489d0
void __fastcall LoptUndoOplea(SYM* sym);  // 10b48a10
int __fastcall LoptCompareFoldable(TUPLE* cmp, TUPLE* a, TUPLE* b, u32 op, u8 cc);  // 10b48a50
void __fastcall LoptCompareFold(TUPLE* cmp, TUPLE* a, TUPLE* b, u32 op, TUPLE* newsrc);  // 10b48b50
TUPLE* __fastcall LoptFoldToEa(TUPLE* x, TUPLE* leaf);  // 10b48c40
void __fastcall LoptOptimizeLandingPadPhase1(GLOOP* loop, FUNC* func);  // 10b48cc0
void __fastcall LoptOptimizeLandingPadRange(TUPLE* first, TUPLE* last, GLOOP* loop, FUNC* func);  // 10b48d70
void __fastcall LoptCleanUpLoop(GLOOP* loop, FUNC* func);  // 10b48e20
void __fastcall LoptSaveInitInfo(GLOOP* loop);  // 10b49240
TUPLE* __fastcall LoptGetInitInfo(TUPLE* leaf, GLOOP* loop);  // 10b492c0


/* ---- globopt.obj (src/c2/globopt.c), all 111 functions in address order; signatures from cl 15.00's names
 * (tools/c2sigs.py globopt), `regs:` where the 14.00 convention was read ------------------------------ */
void __fastcall GlobalOptimize(FUNC*);  // 10b49300
void __fastcall GoptInitFunc(FUNC*);  // 10b49cb0
void __fastcall GoptCheckLoop(FUNC* f, LOOP* loop);  // 10b49db0 regs: f ecx (unused), loop edx: 14.00 order (15.00 names (LOOP*, FUNC*))
void __fastcall GoptDeleteTuples(BLOCK*, int);  // 10b49e40
void __fastcall GoptDeleteFlowArc(BLOCK*, BLOCK*, FUNC*, int);  // 10b49f60
void __fastcall GoptRebuildFlowGraph(FUNC*, u8);  // 10b4a0a0
void __fastcall GoptTermFunc(FUNC*);  // 10b4a1e0
void __fastcall GoptRebuildHashTable(FUNC*);  // 10b4a300
void __fastcall GoptListAlloc(void);  // 10b4a3e0
void __fastcall GoptListInit(void);  // 10b4a420
void __fastcall GoptListTerm(void);  // 10b4a460
GOPTLIST* __fastcall GoptListPush(GOPTLIST*, void*);  // 10b4a4a0
GOPTLIST* __fastcall GoptListPop(GOPTLIST*, void**);  // 10b4a4d0
GOPTLIST* __fastcall GoptListRemove(GOPTLIST*, void*);  // 10b4a500
void __fastcall GoptListFree(GOPTLIST**);  // 10b4a530
GOPTLIST* __fastcall GoptAddUniqueDef(SYM* s, TUPLE* t);  // 10b4a560 regs: s edi, t ebx; returns s->defs
void __fastcall GoptRemoveDef(SYM*, TUPLE*);  // 10b4a5b0
GOPTLIST* __fastcall GoptAddUniqueUse(SYM* s, TUPLE* t);  // 10b4a5f0 regs: s edi, t ebx; returns s->uses
TUPLE* __fastcall GoptGetUse(SYM*);  // 10b4a640
void __fastcall GoptRemoveUse(SYM*, TUPLE*);  // 10b4a670
u8 __fastcall GoptIsOnList(GOPTLIST*, TUPLE*);  // 10b4a6b0
void __fastcall GoptCheckTooCheapCse(TUPLE*);  // 10b4a6d0
void __fastcall GoptCheckTooCheapCseTree(TUPLE*);  // 10b4a840
void __fastcall GoptTrackInitializerReferenced(FUNC*, TUPLE*);  // 10b4a880
void __fastcall GoptCanonicalize(FUNC*);  // 10b4a920
void __fastcall GoptRewriteDeadPopState(TUPLE*);  // 10b4c510
TUPLE* __fastcall GoptFindPrevTupNoArgPopState(TUPLE*, TUPLE*);  // 10b4c5a0
void __fastcall GoptCanonMbAssign(TUPLE*);  // 10b4c5f0
TUPLE* __fastcall GoptFoldRotate(TUPLE*);  // 10b4c770
TUPLE* __fastcall GoptFoldConstantStrlen(TUPLE*);  // 10b4c9d0
TUPLE* __fastcall GoptFoldConstantWcslen(TUPLE*);  // 10b4cb10
u8 __fastcall GoptCheckAssumeNoevalExpr(TUPLE*, int*);  // 10b4cc60
u8 __fastcall GoptCheckAssumeExpr(TUPLE*, int, int*);  // 10b4cc70
void __fastcall GoptRemoveAssumes(FUNC*);  // 10b4ccd0
u8 __fastcall GoptInstrDominates(TUPLE*, TUPLE*);  // 10b4ce50
u8 __fastcall GoptQuickInstrDominates(TUPLE*, TUPLE*);  // 10b4cf00
u8 __fastcall GoptQuickInstrPostDominates(TUPLE*, TUPLE*);  // 10b4cf70
u8 __fastcall GoptReferencedInFlow(TUPLE*, TUPLE*, TUPLE*);  // 10b4cfd0
void __fastcall GoptReverseCopyProp(FUNC*);  // 10b4d050
void __fastcall GoptUpdateDataFlow(LOOP*, FUNC*);  // 10b4d4e0
void __fastcall GoptCalcLoopAltered(LOOP*);  // 10b4d760
void __fastcall GoptSortRegionConstants(FUNC*);  // 10b4d790
void __fastcall GoptCalcLoopLiveOut(LOOP*, SBV*);  // 10b4d950
void __fastcall GoptSingleUseCpropUse(SYM*, TUPLE*, TUPLE*, u8);  // 10b4d9a0
void __fastcall GoptSingleUseCpropDef(SYM*, TUPLE*, TUPLE*, u8);  // 10b4dbc0
void __fastcall GoptSingleUseCpropAliasRefIndex(unsigned);  // 10b4dcd0
TUPLE* __fastcall GoptSummarizeExpression(TUPLE*, u8, u8, u8*);  // 10b4dd50
TUPLE* __fastcall GoptFindTreeTop(TUPLE*);  // 10b4dfc0
u8 __fastcall GoptCoveredBySideEffect(TUPLE*, TUPLE*);  // 10b4e010
u8 __fastcall GoptSingleUseCopyPropOptimizeExprOk(TUPLE*, SYM*);  // 10b4e0b0
void __fastcall GoptSingleUseCopyProp(FUNC*);  // 10b4e110
u8 __fastcall GoptSingleUseCopyPropLegal(TUPLE*, TUPLE*, SYM*);  // 10b4f6e0
u8 __fastcall GoptSetInstrBlock(TUPLE*, int*);  // 10b4fa00
u8 __fastcall GoptSetTempvarCANT_MAKE_SDSU(TUPLE*, int*);  // 10b4fa10
int __fastcall GoptCCKilledInRange(TUPLE*, TUPLE*);  // 10b4fa60
int __fastcall GoptSideEffectsInRange(TUPLE*, TUPLE*);  // 10b4fa90
void __fastcall GoptRebuildSdsu(FUNC*);  // 10b4fab0
u8 __fastcall GoptLocalReverseCopyPropagation(TUPLE*);  // 10b4fb50
u8 __fastcall GoptLocalForwardCopyPropagation(TUPLE*);  // 10b4fc30
void __fastcall GoptLocalCopyPropagation(FUNC*);  // 10b4fd70
void __fastcall GoptOptimizeBlock(BLOCK*, FUNC*);  // 10b4fea0
void __fastcall GoptOptimizeInstr(TUPLE*, BLOCK*, FUNC*);  // 10b4ffb0
void __fastcall GoptOptimizeExpressionRange(TUPLE*, TUPLE*, FUNC*);  // 10b50110
void __fastcall GoptOptimizeLoop(LOOP*, FUNC*);  // 10b501b0
SBV* __fastcall GoptCountLoopAvailOut(LOOP*);  // 10b50300
void __fastcall GoptOptimizeLoopHelper(LOOP*, FUNC*);  // 10b50360
void __fastcall GoptCodeMotionBlock(BLOCK*, LOOP*, FUNC*);  // 10b504c0
void __fastcall GoptRehashMemRefs(TUPLE*);  // 10b50630
void __fastcall GoptRehashLexicalHelper(TUPLE*, u8, u8, u8, u8);  // 10b50900
void __fastcall GoptRehashDst(SYM*, TUPLE*, u16, u8);  // 10b50cd0
void __fastcall GoptRehashExpr(TUPLE*, HSH*, TUPLE*, TUPLE*, TUPLE*);  // 10b50f60
void __fastcall GoptRehashValue(TUPLE*);  // 10b510c0
u8 __fastcall GoptIsRedundantStore(TUPLE*, TUPLE*);  // 10b513a0
int __fastcall GoptDetermineCondition(SBV*, SYM*);  // 10b51400
TUPLE* __fastcall GoptCommonSubExpression(TUPLE*, BLOCK*, FUNC*);  // 10b515e0
TUPLE* __fastcall GoptRemoveRedundantCmp(TUPLE*, TUPLE*, TUPLE*, BLOCK*, FUNC*, int);  // 10b517a0
int __fastcall GoptCantCse(TUPLE*);  // 10b518f0
void __fastcall GoptLimitCsesFromLoop(LOOP*);  // 10b51910
int __fastcall GoptInvariantCodeMotionOk(TUPLE*);  // 10b51a10
TUPLE* __fastcall GoptInvariantCodeMotion(TUPLE*, LOOP*, u8);  // 10b51a60
u8 __fastcall GoptCopyPropagation(TUPLE*);  // 10b51e10
u8 __fastcall GoptEquivable(u16, u16);  // 10b52230
void __fastcall GoptChangeSDSUtoSDMU(SYM*);  // 10b522c0
TUPLE* __fastcall GoptFindCopyInitValue(FUNC*, SYM*, u16, int);  // 10b52320
TUPLE* __fastcall GoptFindCopyValue(TUPLE*, TUPLE*);  // 10b526e0
u8 __fastcall GoptWvmCanCopyPropInto(TUPLE*, TUPLE*);  // 10b52e90
u8 __fastcall GoptWvmCanCopyProp(TUPLE*, TUPLE*);  // 10b52f20
u8 __fastcall GoptWvmCanCopyPropValue(SYM*, SYM*, TUPLE*);  // 10b52f60
void __fastcall GoptSimpleConstantFoldBlock(BLOCK*, FUNC*);  // 10b53030
void __fastcall GoptRehashLexicalBlock(BLOCK*, u8, u8);  // 10b53070
void __fastcall GoptSimpleConstantFoldFunc(FUNC*);  // 10b530a0
TUPLE* __fastcall GoptConvertConstant(u16, TUPLE*);  // 10b53100
u8 __fastcall GoptGetCondCode(TUPLE*);  // 10b53200
void __fastcall GoptRemove(TUPLE*);  // 10b53230
TUPLE* __fastcall GoptConstantFold(TUPLE*, BLOCK*, FUNC*);  // 10b53290
int __fastcall GoptIntCmpEval(i64 a, i64 b, int size, unsigned sgn, u8 cc);  // 10b538e0 regs: size edx; a, b, sgn, cc stack
int __fastcall GoptRangeCmpFold(TUPLE*, FUNC*);  // 10b53b40
void __fastcall GoptUpdateAvail(TUPLE*);  // 10b53f60
u8 __fastcall GoptIsSymAvail(SYM*);  // 10b54440
void __fastcall GoptGenSym(SYM*);  // 10b54460
void __fastcall GoptKillExpr(SYM*, SYM*);  // 10b544a0
void __fastcall GoptKillAssigns(SYM*, SYM*);  // 10b54510
void __fastcall GoptCleanUp(FUNC*);  // 10b54570
int __fastcall GoptEquivClassIsLive(SYM*, SBV*, SBV*);  // 10b54f80
u8 __fastcall GoptCompareSpecialCase(TUPLE*, i64*, i64*, unsigned __int64*, unsigned __int64*, u8*);  // 10b55080
void __fastcall GoptConstantFoldCompareBlk(BLOCK*, FUNC*, int);  // 10b55460
ARC* __fastcall GoptRedirectConstantCompareJump(FUNC*, ARC*, TUPLE*, int, BLOCK*, TUPLE*);  // 10b55b20
TUPLE* __fastcall GoptFindNextCompareInstr(BLOCK**, TUPLE**, i64);  // 10b55fe0
void __fastcall GoptConstantReturnBlk(BLOCK*, FUNC*);  // 10b56150
u8 __fastcall GoptMarkNodesDontUse4CSE(TUPLE*, int*);  // 10b56280
void __fastcall GoptSymFree(SYM*);  // 10b56290
/* ---- other modules the loop optimizer calls ---- */
void __fastcall GdfRemoveDeadStores(BLOCK* a, BLOCK* b);
// globdf.obj (global data flow; used by GoptRebuildSdsu)
SBV* __fastcall GdfCalcUserNonEquivBaseSyms(int pool);         // 0x10b34420 (LTCG folded pool = 8)
void __fastcall GdfCalcLiveDead(BLOCK* first, BLOCK* last);    // 0x10b34880 regs: stack
void __fastcall GdfCalcGenKillForLiveDead(BLOCK* b);           // 0x10b359c0 regs: stack
void __fastcall GdfWvmRestoreSdsu(FUNC* f);                     // 0x10b385a0 regs: stack
void __fastcall GdfBuildSdsu(FUNC* f, BLOCK* first, BLOCK* last);   // 0x10b38730 regs: stack
void __fastcall GdfUpdateRangeAvail(BLOCK* from, BLOCK* to);  // 0x10b39640
void __fastcall GdfCalcLoopAvail(LOOP* loop);                  // 0x10b396f0 regs: stack
void __fastcall GdfAvailableExpressions(BLOCK* head, BLOCK* tail);  // 0x10b38d60 regs: head ebx, tail stack
extern SBV* GdfUserNonEquivBaseSyms;                            // 0x10d12360
void __fastcall GdfInitFunc(FUNC* f);                            // 0x10b33fa0 regs: f stack
void __fastcall GdfInitFlowGraph(FUNC* f, int pool);              // 0x10b34050 regs: f eax, pool ebx (5 or 1) [I name]
void __fastcall GdfResetRegionConstants(FUNC* f);                // 0x10b337b0 regs: f eax
void __fastcall GdfMarkRegionConstants(FUNC* f);                 // 0x10b337f0 regs: f eax
void __fastcall GdfInsertArtificialAssigns(FUNC* f);             // 0x10b349b0 regs: f stack
void __fastcall GdfRemoveArtificialAssigns(FUNC* f);             // 0x10b351f0 regs: f eax
void __fastcall GdfInsertAssertions(FUNC* f);                    // 0x10b35240 regs: f stack
void __fastcall GdfRemoveAssertions(FUNC* f);                    // 0x10b35940 regs: f eax
void __fastcall GdfNoteDeadStore(TUPLE* t);                      // 0x10b37d30 regs: t eax
void __fastcall GdfCalcGenKillForAvail(BLOCK* b);                // 0x10b38e50 regs: b edi
void __fastcall GdfCalcAvail(BLOCK* first, BLOCK* last);         // 0x10b394c0 regs: stack
int __fastcall LurIsUnrenamableIV(TUPLE* t, GLOOP* loop);

/* ---- hash.obj (value numbering) --------------------------------------------------------------------------- */
void __fastcall HshCleanupTypedKillVectors(unsigned pas, SBV* v);  // 0x10b60120 regs: pas eax, v edi
SYM* __fastcall HshEnter(u32 opcode, TY ty, TUPLE* a, TUPLE* b);    // 0x10b5f480 regs: opcode esi, ty edi, a ecx, b eax
SYM* __fastcall HshEnterAssign(TUPLE* t, u8 x);
SYM* __fastcall HshEnterAssertion(u32 opcode, TY ty, TUPLE* a, TUPLE* b);
void __fastcall HshUpdateKillLists(SYM* s);                         // 0x10b60650
HSH* __fastcall HshFindEntry(unsigned key, u32 opcode, TY ty);
HSH* __fastcall HshInsertEntry(unsigned key, u32 opcode, TY ty);     // 0x10b5f880
SYM* __fastcall HshLookUp(u32 opcode, TY ty, TUPLE* a, TUPLE* b);  // 0x10b5f850 regs: opcode edi, ty si, a ecx, b eax
u32 __fastcall HshGetAssertionOpcode(u8 cc);                        // 0x10b5fd60
void __fastcall HshInit(void);                                      // 0x10b5e580
void __fastcall HshFreeSymsAndLeafTuples(void);                     // 0x10b5ea60
void __fastcall HshMarkFreeSyms(FUNC* f);                           // 0x10b5eac0 regs: f stack
void __fastcall HshBuildTable(FUNC* f);                             // 0x10b5eb30 regs: f stack
void __cdecl HshMakeSrcList(unsigned n, ...);
TUPLE* __fastcall HshUseSrcList(void);
unsigned __fastcall HshGetKey(u32 opcode, TY ty);                   // 0x10b5f9b0
u8 __fastcall HshDependsOn(TUPLE* a, TUPLE* b);
void __fastcall HshAddToKillList(SYM* killer, SYM* killed);
void __fastcall HshRemoveInductionVariables(void);
void __fastcall HshInsertKill(SYM* killed, SYM* killer);            // 0x10b604d0
TUPLE* __fastcall HshOperand(TUPLE* l);                             // 0x10b5f1b0 regs: l eax
SYM* __fastcall HshEnterArgList(TUPLE* t);                          // 0x10b5f230 regs: stack
SYM* __cdecl HshEnterSrcList(u32 opcode, TY ty, unsigned n, ...);   // 0x10b5f370 (globopt passes opcode in ebx, ty in edi)
unsigned __fastcall HshGetLeafVal(TUPLE* l);                        // 0x10b5f940 regs: l eax (inlined into HshGetKey copies)
const u32* __fastcall HshGetTrueAssertionOpcodeTable(u32 opcode);    // 0x10b5fdb0 regs: opcode eax
const u32* __fastcall HshGetFalseAssertionOpcodeTable(u32 opcode);   // 0x10b5fe00 regs: opcode eax

/* ---- interf.obj (src/c2/interf.c): interference / aliasing ("points-at sets", PAS) ---------------------------
 * A PAS index names a set of SYMs a memory reference may touch (TK_INDIR TMEM.pas, TK_SYMSET TSET.value).
 * Indexes >= NextPasIndex are value-numbered copies mapped through PASMap to the real index (ItfGetRealIndex). */
typedef struct DEFINFO DEFINFO;             // 0x18-byte entries of DefInfo (ComputeReachingDefs) [C size]
typedef struct PASRDLIST PASRDLIST;
typedef struct BLOCKLIST BLOCKLIST;
typedef struct SETJMPLIST SETJMPLIST;
typedef struct FUNCINTERF FUNCINTERF;
typedef struct ASMINFO ASMINFO;
typedef struct EH_INFO EH_INFO;             // 15.00 struct _eh_info
typedef struct USERSCOPELIST USERSCOPELIST;
typedef struct USERSCOPESTACK USERSCOPESTACK;   // open user scopes, innermost first (ProcessEhAliasing)
typedef struct SSRTREE SSRTREE;
typedef struct PASBVPAIR PASBVPAIR;
typedef struct ITFBVPAIR ITFBVPAIR;         // {pas, bv, next}, getmem(7, 0xc) (ItfAddBvToPasBvPairs)
typedef struct SCOPESTACK { unsigned pas; SYM* f4; } SCOPESTACK;  // 8-byte array entries passed by value (SetAsynchronousEhPas@20):
                                            // pas = PAS index appended as src/dst SYMSET, f4 -> ASMINFO.scopeSym [C 10b7f0b9, I f4 type]

/* interf.obj data, .data 0x10d0d884.. and .bss 0x10d115fc.. (InterfIsBuilt, GlobMemSym, GlobMemSymIndex,
 * NextPasIndex, LastConservativeScopeIndex, PasReferencedByIndirOrSymset are declared in c2.h; PASMap and
 * PointsAtSets above) */
extern unsigned MaxPASIndex;                // 0x10d0d888
extern PASNODE** PASLists;                  // 0x10d0d88c
extern int FItfCalledSummarize;             // 0x10d0d890
extern int PostStackPack;                   // 0x10d0d894
extern int WorstPASIndexUsed;               // 0x10d0d898
extern SBV* PasReferenced;                  // 0x10d0d89c
extern SBV* PasReferencedBySym;             // 0x10d0d8a0
extern SBV* PasAliasedSyms;                 // 0x10d0d8a8
extern void* ConstDerefMap;                 // 0x10d0d8ac [I type]
extern SYM* UnknownGlobMemSym;              // 0x10d0d8b0
extern SYM* KnownGlobMemSym;                // 0x10d0d8b4
extern void** ArrayIndexValues;             // 0x10d0d8bc getmem(7, FirstValueNumber * 4) [I type]
extern GOPTLIST* ArtificialDefs;            // 0x10d0d8c0 {next, dummy def TUPLE*}; unlinked and freed by ItfBuildInterference
extern SBV* BvUnknownAliasPas;              // 0x10d0d8c4
extern SBV* BvReturnDefs;                   // 0x10d0d8c8
extern SBV* BvPtrDefs;                      // 0x10d0d8cc
extern SBV* BvDstDeref;                     // 0x10d0d8d0
extern SBV* BvSrcDeref;                     // 0x10d0d8d4
extern unsigned MaxGlobalValueNum;          // 0x10d0d8d8
extern SBV* BvExceptDst;                    // 0x10d0d8dc
extern void* ItfInitValTable[256];          // 0x10d0d8e0 by SSR byte [I type]
extern unsigned* ItfSymNumMap;              // 0x10d115fc [I type]
extern void* ItfTlClosedBlocks;             // 0x10d11600 [I type]
extern int maxAggregatePasPerFunc;          // 0x10d11604
extern int ItfCanMergeCallPasIndices;       // 0x10d11608
extern SBV* BvAggregatePasIndices;          // 0x10d1160c
extern void* AggregatePasIndices;           // 0x10d11610 [I type]
extern int ItfParamPasTableSz;              // 0x10d11614
extern void** ItfParamPasTable;             // 0x10d11618 [I type]
extern unsigned peqIndirNumber;             // 0x10d1161c
extern void** peqIndirTable;                // 0x10d11620 getmem(7, 0x1000) [I type]
extern unsigned valueCounter;               // 0x10d11624
extern void* symValuedFreedList;            // 0x10d11628 [I type]
extern void* symValuedLast;                 // 0x10d1162c [I type]
extern void* symValued;                     // 0x10d11630 [I type]
extern void* valueTable;                    // 0x10d11634 getmem(7, 0x1000), 16-byte entries [I type]
extern unsigned CurTmpvarSymNum;            // 0x10d11638
extern unsigned CurTmpvarPasIndex;          // 0x10d1163c
extern unsigned FirstTmpvarSymNum;          // 0x10d11640
extern unsigned FirstTmpvarPasIndex;        // 0x10d11644
extern int WhichSide;                       // 0x10d11648
extern int ItfHasGlobalBarrier;             // 0x10d1164c
extern int FuncTooBigForReachingDefs;       // 0x10d11650
extern unsigned ConstDerefIndex;            // 0x10d11654
extern unsigned FirstArrayPasIndex;         // 0x10d11658
extern unsigned NumDefs;                    // 0x10d1165c
extern unsigned NumDummyIndices;            // 0x10d11660
extern SYM* GenericTmpSym;                  // 0x10d11664
extern SYM* TempSymsList;                   // 0x10d11668 linked through SYM.hshIndirNext (+0x30)
extern SYM* FirstDerefSym;                  // 0x10d1166c
extern unsigned NextSymNum;                 // 0x10d11670
extern SYM* SetSymList;                     // 0x10d1167c getmem(0, 0x60), kind SK_12
extern unsigned KnownGlobMemSymIndex;       // 0x10d11684
extern unsigned FirstValueNumber;           // 0x10d11688
extern DEFINFO* DefInfo;                    // 0x10d1168c
extern unsigned NumPASMapElems;             // 0x10d11690
extern SBV* BvCantPackInScope;              // 0x10d11698
extern u8* PasPtrIndirTable;                // 0x10d1169c getmem(0, NextPasIndex), 1 = pointer
extern u8* PasFPIndirTable;                 // 0x10d116a0
extern SBV* PasPtrIndirs;                   // 0x10d116a4
extern SBV* PasFPIndirs;                    // 0x10d116a8
extern FBV** PointsAtSetBvs;                // 0x10d116ac by PAS index
extern void* ManagedFieldOffsets;           // 0x10d116b4 [I type]
extern void* RestrictUserVars;              // 0x10d116b8 [I type]
extern void* UsedUnaliasedGlobals;          // 0x10d116bc [I type]
extern unsigned NumPASListsElems;           // 0x10d116c0
extern SSR* DummySafeGlobal;                // 0x10d116c4 newnametab(&Symtab0, ...)
extern SSR* DummyGlobal;                    // 0x10d116c8

/* interf.obj's 137 functions in address order: signatures from cl 15.00's names (tools/c2sigs.py interf;
 * tagBV = SBV, tagSYMBOL = SSR, tagPAS = PASNODE), `regs:` where the 14.00 convention was read */
unsigned __fastcall ItfGetRealIndex(unsigned);  // 10b71c90
void __fastcall ItfChangeToRealIndex(TUPLE*);  // 10b71cb0
unsigned __fastcall ItfNewValuePas(unsigned);  // 10b71d20
void __fastcall ItfUpdatePasIndex(TUPLE*, unsigned);  // 10b71d60
void __fastcall ItfRemoveSymFromPasIndex(unsigned, SYM*);  // 10b71da0
SYM* __fastcall ItfSimplePasIndex(unsigned);  // 10b71e70
int __fastcall ItfPartialInterfSymLeaf(SYM*, TUPLE*);  // 10b71ee0
int __fastcall ItfPartialInterf(TUPLE*, TUPLE*);  // 10b71f80
int __fastcall ItfTotalInterf(TUPLE*, TUPLE*);  // 10b721a0
int __fastcall ItfKilledInRange(TUPLE*, TUPLE*, TUPLE*);  // 10b72240
int __fastcall ItfMovableInRange(TUPLE*, TUPLE*, TUPLE*);  // 10b72320
TUPLE* __fastcall ItfUseOrDefInRange(TUPLE*, TUPLE*, TUPLE*);  // 10b723f0
TUPLE* __fastcall ItfUseInRange(TUPLE*, TUPLE*, TUPLE*);  // 10b72460
TUPLE* __fastcall ItfDefInRange(TUPLE*, TUPLE*, TUPLE*);  // 10b724b0
int __fastcall ItfSymsPartialInterf(SYM*, SYM*);  // 10b72500
int __fastcall ItfSymsTotalInterf(SYM*, SYM*);  // 10b725b0
int __fastcall ItfIsMemberOfPas(SYM*, unsigned);  // 10b72660
int __fastcall ItfIsOnlyStackSymPas(unsigned);  // 10b72790
void __fastcall ItfChangePasSymEquivBase(SYM*, SYM*);  // 10b72820
int __fastcall ItfStackLocIsMemberOfPas(SYM*, unsigned);  // 10b72930
int __fastcall ItfPasInterf(unsigned, unsigned);  // 10b72990
int __fastcall ItfInterferenceOffset(TUPLE*, TUPLE*, long*);  // 10b72b40
int __fastcall ItfPasInterferenceOffset(unsigned, unsigned, int, int, long*);  // 10b72b90
unsigned __fastcall ItfNewPAS(unsigned, long, unsigned);  // 10b72bf0
unsigned __fastcall ItfNewPASAux(unsigned, long, unsigned, unsigned, unsigned, unsigned);  // 10b72c50
int __fastcall IndirCompleteOverlap(TUPLE*, TUPLE*);  // 10b73200
void __fastcall ItfWPASetPasIndexTupList(TUPLE*);  // 10b733b0
void __fastcall ItfBuildInterference(FUNC*);  // 10b73430
unsigned __fastcall ComputeAddressTaken(FUNC*, TUPLE*);  // 10b73c20
void __fastcall ItfRepairScopes(FUNC*);  // 10b74320
TUPLE* __fastcall ItfRepairOneScope(TUPLE*, TUPLE*);  // 10b744e0
unsigned __fastcall AllocateSymAliasInfoStructs(int);  // 10b74640
unsigned __fastcall EnumerateDefinitions(TUPLE*, unsigned);  // 10b74d50
DEFINFO* __fastcall ComputeReachingDefs(FUNC*, unsigned, unsigned);  // 10b74e40
unsigned __fastcall ComputeReachesAndAliases(FUNC*, BLOCK*, unsigned);  // 10b754a0 regs: block eax, nscopes edx, f stack
void __fastcall ItfRemoveScopes(FUNC*);  // 10b77c10
void __fastcall ItfProcessFunclet(TUPLE*, SBV*, SCOPESTACK*, unsigned);  // 10b77e60
void __fastcall ItfProcessInitializerList(void);  // 10b78030
unsigned __fastcall ItfGetDummyDefNo(SYM*);  // 10b78090
void __fastcall SetWorstPasForTrackingDef(TUPLE*, SYM*);  // 10b780f0
void __fastcall ItfSimulateAssignEffect(TUPLE*, TUPLE*, SCOPESTACK*, unsigned, SBV*);  // 10b781d0
unsigned __fastcall IndirPas(TUPLE*, SBV*, unsigned, BLOCK*);  // 10b78280
void __fastcall ItfMarkParamDeref(SYM*);  // 10b78370
unsigned __fastcall IndirPasAux(SYM*, SBV*, unsigned, BLOCK*, int*);  // 10b783e0
unsigned __fastcall GetDerefIndex(SYM*, SBV*, SBV*, BLOCK*, int, int*);  // 10b785e0
void __fastcall ComputeArrayIndexValue(SYM*, unsigned, SBV*, BLOCK*);  // 10b788e0
SYM* __fastcall GetDerefSym(SYM*, long);  // 10b78a30
SYM* __fastcall NewDerefSym(void);  // 10b78aa0
int __fastcall GetSymsAliased(SYM*, SYM**, int);  // 10b78b30
int __fastcall GetUserVarsAux(SYM*, SBV*, SYM**, SBV**, int*);  // 10b78ca0
SBV* __fastcall GetCopy(SYM**, int);  // 10b78dc0
void __fastcall ProcessOprGoingGlobal(TUPLE*, SBV*);  // 10b78e00
int __fastcall ProcessOprBeingTracked(TUPLE*, SBV*, DEFINFO*);  // 10b78fc0
int __fastcall ProcessOprBeingTrackedAux(TUPLE*, SBV*, DEFINFO*, int, int*);  // 10b79010
SBV* __fastcall SymReachingDefs(SYM*, SBV*);  // 10b791f0
int __fastcall ItfSameValue(PASRDLIST*, BLOCK*, SBV*, int);  // 10b792e0
PASNODE* __fastcall AddToPas(PASNODE*, SYM*, int);  // 10b79390
PASNODE* __fastcall AddPasToPas(PASNODE*, PASNODE*, int);  // 10b793d0
void __fastcall ComputeDefAliasesClosure(unsigned, unsigned);  // 10b79420
void __fastcall RemoveAddressTrackableLocals(void);  // 10b796f0
void __fastcall ComputePointsAtSets(unsigned, unsigned, unsigned, unsigned);  // 10b79740
void __fastcall ComputeSymPointsAtSets(SYM*, unsigned, unsigned, int);  // 10b7a8e0
void __fastcall ComputeAliasedSymPointsAtSets(SYM*, unsigned, SYM*);  // 10b7ad90
SBV* __fastcall MapPointsAtSets(TUPLE*, unsigned, unsigned);  // 10b7b220
SBV* __fastcall ItfGetInitValues(SSR*);  // 10b7c700
SBV* __fastcall ItfInsertInitValueRec(SSR*);  // 10b7c800
void __fastcall ItfRenameInParamPasTable(unsigned, unsigned);  // 10b7c870
u8 __fastcall ItfIndirPasIsPtr(unsigned);  // 10b7c940
u8 __fastcall ItfIndirPasIsFP(unsigned);  // 10b7c970
void __fastcall BuildPasTypeTables(void);  // 10b7c9a0
int __fastcall GetShapeAndOffset(TUPLE*, char*, unsigned*, long*, int*);  // 10b7cad0
unsigned __fastcall EnumerateLocalSyms(SBV*, SBV*);  // 10b7ced0
BLOCKLIST* __fastcall SetjmpGenAndKill(BLOCK*, unsigned, SBV*, SYM**, SBV*);  // 10b7d080 regs: map eax, rest stack
SETJMPLIST* __fastcall GetSetjmpLiveness(BLOCKLIST*, SBV*, unsigned, SYM**);  // 10b7d670 regs: all on the stack
FUNCINTERF* __fastcall GetFuncSetjmpInterf(BLOCK*, SETJMPLIST*, unsigned, SBV*, SBV*, SYM**, SBV*);  // 10b7da80 regs: all on the stack, 5th (SBV*) unused and dropped
void __fastcall AddSetjmpPointsAtSets(SETJMPLIST*, FUNCINTERF*, unsigned);  // 10b7e440 regs: fi eax, sj stack, 3rd unused (reads NextSymNum)
void __fastcall ProcessAsmReferencedBySym(TUPLE*, SBV*);  // 10b7e710 regs: all on the stack
void __fastcall ProcessAsmAliasing(TUPLE*);  // 10b7e910 regs: eax
void __fastcall ProcessEhAliasing(TUPLE*, TUPLE*, int, int, int, int);  // 10b7e9f0 regs: first eax, rest stack; one int unused and dropped (guessed the 3rd)
int __fastcall ItfSymIsInScopes(USERSCOPESTACK*, SYM*);  // 10b7ec50 regs: scopes ecx, sym eax (15.00 names the
                                            // stack tagUSERSCOPELIST; here that name is the SSR list, part b)
void __fastcall FlagNakedAsmParams(FUNC*);  // 10b7ec90 regs: eax
void __fastcall BuildTupleListPointsAtSets(TUPLE*, TUPLE*, SBV*, int, int, ASMINFO*);  // 10b7ed00 regs: all on the stack
void __fastcall AdjustAsmInfoForCall(TUPLE*, ASMINFO*);  // 10b7ef20 regs: all on the stack
void __fastcall SetAsynchronousEhPas(TUPLE*, SBV*, EH_INFO*, SCOPESTACK);  // 10b7f0b0 regs: eh eax, rest stack
void __fastcall BuildPASLists(SBV*, unsigned, unsigned);  // 10b7f160 regs: bv stack; 2nd/3rd unused (reads NextPasIndex, MaxPASIndex)
void __fastcall SetDerefSymBits(SYM*, FBV*, int, int);  // 10b7f320 regs: sym edx, bv esi, size eax, off stack (15.00 tagBV; used as an FBV)
void __fastcall MergeAliasedSyms(FUNC*);  // 10b7f3e0 regs: eax
unsigned __fastcall ItfAddPasForTmpVar(SYM*);  // 10b7f480 regs: eax
void __fastcall ItfSummarizeFuncInterf(FUNC*, unsigned, unsigned);  // 10b7f5d0
void __fastcall ItfCheckForDeadStorable(FUNC*, SBV*);  // 10b80e20
void __fastcall ItfFuncInterf2(FUNC*);  // 10b80fb0
void __fastcall ItfFinalCleanup(void);  // 10b82720
void __fastcall ItfFlagParamsGoingGlobal(FUNC*, unsigned, unsigned);  // 10b827b0
void __fastcall ItfBuildNoAliasCallInterf(TUPLE*, SBV*, unsigned, BLOCK*);  // 10b82f90
void __fastcall ItfBuildCallInterf(TUPLE*, SBV*, unsigned, SYM*, BLOCK*);  // 10b83030
void __fastcall ItfBuildOneSideCallInterf(int, TUPLE* (__fastcall*)(TUPLE*, unsigned), TUPLE*, SSR*, TUPLE*, unsigned, SBV*, SBV*, unsigned, BLOCK*, SSRTREE*, int, SSRTREE*);  // 10b838e0
int __fastcall ItfAppendPasFromSsrTree(SSRTREE*, SYM*, TUPLE*, TUPLE* (__fastcall*)(TUPLE*, unsigned));  // 10b83c30
SYM* __fastcall ItfCheckForMBarg(TUPLE*);  // 10b83d20
void __fastcall ItfInlineAssumptions(FUNC*);  // 10b83d70
void __fastcall ItfOutlineAssumptions(FUNC*);  // 10b83e60
void __fastcall ItfManagedStoreObjectFieldOffset(TUPLE*);  // 10b83f60
int __fastcall ItfManagedParseObjectField(TUPLE*, int*, int*, MODULE**);  // 10b83fb0
void __fastcall ItfManagedAddObjectFieldOffset(int, int);  // 10b84030
long __fastcall ItfManagedGetObjectFieldOffset(TUPLE*);  // 10b84090
int __fastcall IsUsedUnaliasedGlobal(SSR*);  // 10b840f0
void __fastcall CreateDummyGlobalRef(SYM*, TUPLE*);  // 10b84120
void __fastcall CreateDummyGlobalDef(SYM*, TUPLE*);  // 10b841f0
void __fastcall InsertGlobalDummyDefs(FUNC*);  // 10b842c0
int __fastcall IsKnownRestrictUserVar(SSR*);  // 10b844d0
void __fastcall CreateRestrictUserVarDef(SYM*, TUPLE*);  // 10b84500
void __fastcall InsertRestrictUserVarEntryDefs(FUNC*);  // 10b84590
void __fastcall ItfAddRestrictUserVarDerefSideEffect(TUPLE*, SBV*, unsigned, BLOCK*);  // 10b845e0
void __fastcall ItfAddRestrictUserVarDerefSideEffectBarrier(TUPLE*, SBV*, unsigned, BLOCK*);  // 10b847e0
void __fastcall ItfCSERefineInfo(FUNC*);  // 10b84830
unsigned __fastcall ItfCSEGetInstrVal(TUPLE*);  // 10b84a70
unsigned __fastcall ItfCSEGetLeafVal(TUPLE*);  // 10b84b30
unsigned __fastcall ItfCSEGetOpCodeArg1Val(unsigned long, unsigned);  // 10b84bc0
unsigned __fastcall ItfCSEGetOpCodeArg2Val(unsigned long, unsigned, unsigned);  // 10b84c40
unsigned __fastcall ItfCSEGetConstVal(TUPLE*);  // 10b84ce0
unsigned __fastcall ItfCSEGetDataAddrVal(SYM*);  // 10b84d60
unsigned __fastcall ItfCSEGetCodeAddrVal(SSR*);  // 10b84de0
unsigned __fastcall ItfCSEGetIndirVal(unsigned, TUPLE*);  // 10b84e40
unsigned __fastcall ItfCSEGetSymVal(SYM*);  // 10b84ec0
void __fastcall ItfCSEClearInfo(SYM*, TUPLE*, unsigned);  // 10b84f10
void __fastcall ItfCSEClearSymValueInfo(SYM*, TUPLE*, unsigned);  // 10b84ff0
int __fastcall ItfCSEConstDiff(unsigned, unsigned, long*);  // 10b85070
void __fastcall ItfCSERememberEqIndir(TUPLE*, TUPLE*);  // 10b851e0
void __fastcall ItfCSERewriteInterf(void);  // 10b853b0
void __fastcall ItfCSEAddSymValued(SYM*);  // 10b854e0
ITFBVPAIR* __fastcall ItfAddBvToPasBvPairs(ITFBVPAIR*, unsigned, SBV*, int);  // 10b85530
void __fastcall ItfFreePasBvPairs(ITFBVPAIR**);  // 10b855c0
unsigned __fastcall ItfGenAggregatePasIndex(SBV*, int, int*);  // 10b85610
void __fastcall ItfMergeLeafPasIndices(TUPLE*);  // 10b85730
void __fastcall ItfConstructAggregatePasSets(unsigned);  // 10b859b0
void __fastcall ItfComputeConservativeAggregatePasIndices(SBV*);  // 10b85b40
void __fastcall ItfCheckConservAggregatePasIndex(unsigned, int*, int*);  // 10b85d90
void __fastcall ItfSetSymNum(SYM*, unsigned);  // 10b85dd0

/* ---- sdu.obj / opt.obj ------------------------------------------------------------------------------------ */
TUPLE* __fastcall SduReplicatePureTree(SYM* s, TUPLE** a, TUPLE** b);
TUPLE* __fastcall SduRemoveNoEffectDef(TUPLE* t);
TUPLE* __fastcall SduRemoveNoEffect(TUPLE* def, int x);             // 0x10bdee80
int __fastcall SduWalkTree2(TUPLE* root, u8 (__fastcall* fn)(TUPLE*, int*), int* arg);   // 0x10bdfee0 sdsu.obj regs:
                                                            // root ecx, fn edx, arg stack
void __fastcall SduMoveTreeBefore(TUPLE* where, TUPLE* root);     // 0x10bdf9f0 regs: where ecx, root edx
TUPLE* __fastcall OptInstrExpr(TUPLE* t);
TUPLE* __fastcall OptExpr(TUPLE* t);
TUPLE* __fastcall OptApplyIntArith(TUPLE* t, TY ty, TUPLE* a, TUPLE* b);    // 0x10bb5480 optimize.obj regs: ty bx, a esi
TUPLE* __fastcall OptApplyFloatArith(TUPLE* t, TY ty, TUPLE* a, TUPLE* b);  // 0x10bb5730 regs: t ebx, a ecx

#ifdef __cplusplus
}
#endif
#endif
