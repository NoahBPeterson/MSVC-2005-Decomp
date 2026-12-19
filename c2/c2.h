// c2.dll (cl 14.00.50727.762, VS2005 SP1) decompilation: the umbrella header every src/c2/<obj>.c includes.
// Workflow: docs/c2/decomp.md. Types: il.h (spec: docs/c2/il.md). One header per subsystem below; prototypes of
// modules that have no header of their own yet are in the "other modules" section here, sorted by obj.
//
// Conventions for every prototype in these headers
//   * Signatures follow cl 15.00's C++ names (tools/c2sigs.py <obj>) unless the 14.00 code says otherwise.
//     Declare a function once, here or in its subsystem header, with the types its own module defines it with:
//     tools/c2score.py reports a SIGNATURE CLASH when two modules disagree, and then does not link them.
//   * Everything is __fastcall (/Gr). The comment gives the VA and, where read, `regs:` = the register
//     convention LTCG gave the function in c2.dll ("stack" = on the stack). Those conventions only appear in our
//     build when the callee is in the same /LTCG link and internal (tools/ltcg.py --all-internal, c2score.py).
//   * Globals carry their VA. [I] = type inferred.
#ifndef C2_H
#define C2_H

#ifdef __cplusplus
extern "C" {
#endif

#pragma warning(disable: 4201)  // anonymous struct/union (il.h's phase-dependent fields)

#include "il.h"                 // also bitvect.h
#include <string.h>             // memset/memcpy: intrinsic; variable sizes call the CRT
#include <stdio.h>              // the CRT the modules call (modules.h leaves these to the CRT headers)
#include <stdlib.h>
#include <stdarg.h>
#include <wchar.h>
#include <malloc.h>
#include <ctype.h>
#include <errno.h>

// An argument the module draft left out of a call (the prototype in modules.h has more parameters):
// work/decomp/integ/padargs.py put it there so the module compiles. Replace it with what the original
// passes (tools/disasm.py c2.dll <caller>).
#define C2_MISSING_ARG 0

/* ============================================================================================================
 * Errors (error.obj): c2's internal-error check is `add Nerrors,1; push line; push L"<file>"; push 1;
 * call _fatal` with the original source's file name and __LINE__. Pass the original line numbers literally.
 * A module defines ICE_FILE before using ICE()/C2_ASSERT(), e.g. #define ICE_FILE C2_SRCDIR L"color.c".
 * ========================================================================================================== */
extern int Nerrors;                                         // 0x10d0d2f0
__declspec(noreturn) void __cdecl fatal(int code, ...);     // 0x10b017f0 (_fatal, cdecl varargs; no cleanup)
#define C2_SRCDIR L"F:\\SP\\vctools\\compiler\\utc\\src\\P2\\"
#define C2_ICE(file, line) (Nerrors++, fatal(1, (file), (line)))
#define ICE(line) C2_ICE(ICE_FILE, line)
#define C2_ASSERT(e, line) do { if (!(e)) { Nerrors++; fatal(1, ICE_FILE, line); } } while (0)

/* ============================================================================================================
 * Memory (memallo.obj). getmem is declared in bitvect.h. Pool kinds seen: 0 per-function, 3 loops, 4 module,
 * 5 loop optimizer, 7 register allocator lists, 0xb hash/global optimizer.
 * ========================================================================================================== */
typedef struct POOL { void* head; void* f04; void* f08; void* f0c; void* f10; } POOL;   // 0x14 bytes
IL_CHK(POOL, sizeof(POOL) == 0x14);
extern POOL Pools[];                                        // 0x10d0ecb8 by kind (Pools[5] = 0x10d0ed1c)
void __fastcall freelst(POOL* p);                           // 0x10b03d20 regs: p eax
char* __fastcall pstrdup(char* s, int heap);                // 0x10b03e40

// freemem@4 0x10b03d80 (kind in edi), as LTCG inlined it (Color inlines it three times; LoptInit/LoptTerm do the
// same for kind 5)
__forceinline static void freememInl(int k)
{
    POOL* p = &Pools[k];
    freelst(p);
    p->head = 0; p->f08 = 0; p->f04 = 0; p->f10 = 0; p->f0c = 0;
    rgsbvFreeList[k] = 0;
    rgsbvFreeLast[k] = 0;
    rgbvFreeList[k] = 0;
}

/* ============================================================================================================
 * Driver and per-function state (globals, il_pipeline.md)
 * ========================================================================================================== */
extern FUNC*    CurFunc;                    // 0x10d123ac
extern FUNC*    Function;                   // 0x10d0d700
extern MODULE*  Module;                     // 0x10d195cc
extern int      LineNumber;                 // 0x10d0d6f4
extern u32      LineOffset;                 // 0x10d0d6fc (dword: color writes it with mov dword)
extern TY       TyPtrType;                  // 0x10d0d6e0
extern BESYMTAB* BESymTab;                  // 0x10d40e4c
extern int      Globopt_flag;               // 0x10d0d708
extern int      BottomOpt;                  // 0x10d0d714
extern int      Speed;                      // 0x10d0d71c (/Ot 1, /Os 0)
extern int      PogoFlag;                   // 0x10d0ffdc
extern int      PogoMasterFlag;             // 0x10d44b4c
extern int      GenFiber;                   // 0x10d0d378 /GT (fiber-safe TLS)
extern i64      PogoMaxCount;               // 0x10d0fed0 [I type]
extern void*    PogoCurCallSite;
extern int      FPogoAnyIntrinsics;
extern int      FWvmSafe;                   // 0x10d07a24
extern int      Wvm_flag;
extern int      WpaBUPass;
extern int      DontRemoveCalls;
extern int      SdsuIsValid;
extern int      InterfIsBuilt;
extern unsigned LastConservativeScopeIndex;
extern int      VolatileOpsConverted;
extern SYM*     GlobMemSym;                 // 0x10d0d8b8
extern unsigned GlobMemSymIndex;
extern SBV*     PasReferencedByIndirOrSymset;
extern unsigned NextPasIndex;               // 0x10d11678 (interf.obj; compared unsigned)
extern u8       PtrValueSensitivity, OptWarning756Emitted;

/* ============================================================================================================
 * Other modules, sorted by obj. Move a block to its own header when that module is decompiled.
 * ========================================================================================================== */
// ---- eh.obj / seh.obj
void __fastcall EhFreeOPPUSHSTATE(TUPLE* t);                // 0x10c6c5a0
void __fastcall EhFreeOPEHTRY(TUPLE* t);                    // 0x10c6c7f0
void __fastcall EhFreeLabel(SSR_LABEL* s);                  // 0x10c6c670
void __fastcall free_seh_label(SSR_LABEL* s, int unused);   // 0x10c6e810
TUPLE* __fastcall new_copy_ehinfo(void* ehinfo);            // 0x10c6a170 (returns the copy)
void __fastcall SehFreeOPFINALLYCALL(TUPLE* t);             // 0x10c70850
void __fastcall SehFreeOPFINALLYRET(TUPLE* t);              // 0x10c708f0
void __fastcall SehCopyOPFINALLYCALL(TUPLE* from, TUPLE* to);   // 0x10c70890
TUPLE* __fastcall EhgUpdateEhState(int state, int a2, void* ehinfo, TUPLE* t); // 0x10c27d30 ehgen.obj regs: state ecx,
                                                            // rest stack (15.00: int, int, _eh_info*, TUPLE*)
// ---- error.obj
int __fastcall our_ltoa(char* buf, int unused, long value, int size);   // 0x10b02500 regs: buf ecx, value/size stack
                                                            // (14.00 order; edx not read)
void __cdecl warning(unsigned level, int code, ...);        // 0x10b01ab0 (_warning; /LTCG passes level in ecx)
// ---- fg.obj / graph.obj
BLOCK* __fastcall FgInsertAirlockBlock(ARC* a, FUNC* f, BLOCK* src, BLOCK* dst);   // 0x10b28ed0 regs: eax, stack
void __fastcall GrDeleteEdge(GRAPH* g, GREDGE* e);
void __fastcall GrInitDFOWalk(GRAPH* g);                   // 0x10b5cd30 regs: g esi
void __fastcall FgCorrectDominatorsGraph(FGRAPH* fg);       // 0x10b27820 regs: fg edi
ARC* __fastcall FgFindArc(BLOCK* src, BLOCK* dst);          // 0x10b28cd0 regs: src eax, dst ecx
void __fastcall FgBuildFlowGraph(FUNC* f);                  // 0x10b26b40
int __fastcall FgNumberBlocksHelper(FGRAPH* fg, SSR* entry, int x);    // 0x10b27660 regs: fg eax, entry/x stack
                                                            // (15.00: tagFLOWGRAPH*, tagSYMBOL*, int)
void __fastcall FgFindDominatorsGraph(FGRAPH* fg);          // 0x10b27770 regs: fg stack
void __fastcall FgThreadDFOAndFreeDeadCode(FUNC* f);        // 0x10b28470 regs: f edi
// ---- fpmodel.obj
unsigned char __fastcall FPMIsPowTwo(TUPLE* c);           // 0x10b32dd0 regs: c stack
// ---- gc.obj
void __fastcall GCSetPtrRefTuple(TUPLE* instr);             // 0x10c74360
u8 __fastcall GCAddIsInteriorPointer(TUPLE* t);
void __fastcall GCPropogateGCRefs(FUNC* f);                 // 0x10c73e30 regs: f stack
// ---- cgi / intrinsics
typedef struct INTRINATTR { u32 flags; int f4, f8, fc; } INTRINATTR;   // _Intrin_attrs, 16 bytes per intrinsic
extern INTRINATTR Intrin_attrs[];
int __fastcall CgiIntrinProducesFlow(u16 intrin);
// ---- lower.obj
int __fastcall LoMoveOpcode(TY ty);                         // 0x10c3ede0 regs: ty ax
int __fastcall LoUnalignedMoveOpcode(TY ty);                // 0x10c3eec0
TUPLE* __fastcall LoLegalizeTuple(TUPLE* t);                // 0x10c3f3d0
void __fastcall LoFixIndir(TUPLE* t, TUPLE* leaf, TUPLE* (__fastcall *repl)(TUPLE*, TUPLE*, TUPLE*));
                                                            // 0x10c41f50 regs: leaf esi
void __fastcall LoAttemptToChangeOpcodeFromFMOVToMOV(TUPLE* t, int x);  // 0x10c40500 regs: esi, stack
extern int lowerGenIntSSE2Scalar;
int __fastcall LoSpecialDivRem(TUPLE* t);                   // 0x10c4a270 regs: t eax
// ---- lg.obj (loops)
int __fastcall LgIsParentLoop(LOOP* a, LOOP* b);            // 0x10b87140 regs: a ecx, b eax
void __fastcall LgBuildLoopGraph(FUNC* f, int x);           // 0x10b85e90 (GoptRebuildFlowGraph passes 0)
// ---- lur.obj (loop unrolling)
int __fastcall LurWorthIt(FUNC* f);                         // 0x10b8db00 regs: f edx
void __fastcall LurUnroll(FUNC* f);                         // 0x10b8d670 regs: f stack
// ---- md.obj / mdm.obj
int __fastcall MdmQuerySideEffect(TUPLE* t);                // 0x10c58b20
void __fastcall MdmDetermineDoubleAlignAndFpo(FUNC* f);     // 0x10c57f80 regs: stack
int __fastcall MdmPutShorteningConverts(void);             // 0x10c55980
extern const int MdCCToReg[];
int __fastcall SwMdTwoLevelJumpTable(TUPLE* sw);            // 0x10c63c70
// ---- meta
void __fastcall IMetaGetCallSiteInfo(void* meta, int token, int a3, int* cls, unsigned* info, int a6, int a7,
                                     int a8, int a9, int a10, int a11);   // 0x10b661e0 (@44)
int __fastcall IMetaIsPtrOrByRef(void* sig);                // 0x10b617d0 imeta.obj (15.00: tagCORSIG*)
int __fastcall IMetaIsByRefOrPinned(void* sig);             // 0x10b61800 regs: sig edi
int __fastcall IMetaIsConstructor(void* meta, unsigned token);  // 0x10b61ab0 regs: meta ecx, token stack
unsigned __fastcall IMetaGetClassFromMember(unsigned token, void* meta);   // 0x10b62da0 regs: meta edx, token ecx
int __fastcall IMetaIsSafeLayout(void* meta, unsigned long token);  // 0x10b66f00 regs: meta ecx, token eax
// ---- mulshift.obj
int __fastcall MsIntConsiderDiv(TUPLE* div);               // 0x10baa5c0 regs: div eax
// ---- misc.obj (src/c2/misc.c)
int __fastcall log2(unsigned n);                            // 0x10b98820 (LTCG inlines it)
unsigned char __fastcall MscRestrictAlign(TY ty, int align);    // 0x10ba31f0
int __fastcall MscCorManagedMemAccessIntrin(u16 intrin);    // 0x10ba2670 regs: intrin ax
int __fastcall MscCanCSEIntrin(unsigned short id, TUPLE* t);  // 0x10ba2650 (registers not checked)
int __fastcall MscWantToCSEIntrin(TUPLE* t);                // 0x10ba2620
int __fastcall MscInterferesWithInitializers(TUPLE* t);     // 0x10ba3880 regs: t eax
int __fastcall SsrTreeCardinality(void* tree);              // 0x10ba5130
void __fastcall SsrTreePopulateBvSyms(void* tree, SBV* bv); // 0x10ba51a0 sets bv's bit for each SSR key in the tree
int __fastcall SsrTreeFindSymInTree(void* tree, SSR* ssr);  // 0x10ba50e0 1 if ssr's key is in the tree
// SSR trees (sets of global SSRs kept across functions for WPA); pool = getmem kind (c2 folded 4 into all three)
void* __fastcall SsrTreeAddTreeToTree(void* dst, SBV* bv, void* src, int pool);  // 0x10ba4fc0 regs: dst ecx, bv eax, src edi
void* __fastcall SsrTreeAddSymToTree(void* tree, SBV* bv, SSR* ssr, int pool);   // 0x10ba5020 regs: tree eax, bv stack, ssr ebx
void* __fastcall SsrTreeCompressTree(void* tree, SBV* bv, int pool);             // 0x10ba51e0 regs: tree esi, bv stack
int __fastcall MscNumFormalParameters(SSR* f);              // 0x10ba3460 regs: f esi
int __fastcall MscGetFirstFormalParameterPos(SSR* f);       // 0x10ba3490 regs: f eax (not in 15.00)
SYM* __fastcall MscFindFloatConst(const u32* value, int size);             // 0x10b9cf50 regs: value ebx, size stack
void __fastcall MscAddFloatConstSsr(const u32* value, SSR* ssr, int size, int offset);   // 0x10b9d070
void __fastcall MscHandleBlockIntrinsic(TUPLE* t, u16 size);   // 0x10b9ea60 regs: stack
// ---- ov.obj (overflow checks)
int __fastcall OvAddOverflowed(i64 a, i64 b, TY ty);
int __fastcall OvSubtractOverflowed(i64 a, i64 b, TY ty);
int __fastcall OvMultiplyOverflowed(i64 a, i64 b, TY ty);
// ---- p2symtab.obj
extern SSR* Symtab0[SSR_BUCKETS];          // 0x10d3db78 module SSR table (_Symtab0)
SSR* __fastcall symtablook(SSR** table, u32 key);           // 0x10bbdfb0 regs: table ecx, key eax
SSR* __fastcall SsrInitSymLookup(FUNC* f, SSR* s, int key); // 0x10bbe1f0 regs: f esi, s ecx, key eax (initializer
                                                            // address record -> its SSR)
char* __fastcall und_name_aux(SSR* s, int a2, int a3);     // 0x10bbc1e0 regs: s eax, a2/a3 stack (15.00: tagSYMBOL*)
extern unsigned short Tmp_wbufname[0x1020];                // 0x10d39af0 wide name buffer for warnings [I owner]
// ---- pogo
void __fastcall PogoTupRemove(TUPLE* t);                    // 0x10c9de60
void __fastcall PogoTupCopy(int unique, TUPLE* to, TUPLE* from);    // 0x10c9e8d0
void __fastcall PogoTupInvertCBranch(TUPLE* t);             // 0x10c9dbd0
void __fastcall PogoTupReverseCBranch(TUPLE* t);            // 0x10c9dc20
void __fastcall PogoTupCondToUncondBranch(TUPLE* t, int taken);
void __fastcall PogoFixCBranch(TUPLE* t, u8 x);
int __fastcall PogoMdIntrinIsCall(u16 intrin);              // 0x10cbe600 pogomd.obj regs: intrin eax
void __fastcall PogoTupRemoveBranch(TUPLE* t);              // 0x10c9dec0 regs: stack
int __fastcall PogoBranchIsLive(TUPLE* br);                 // 0x10c9e850 regs: br eax
void __fastcall PogoFgFixRedirectedCompare(TUPLE* br, TUPLE* jmp, int newJump, int toTaken);
                                                            // 0x10ca6720 pogofg.obj regs: br eax, newJump ecx, stack
int __fastcall PogoFgAnnotationPropagation(FUNC* f);        // 0x10ca3240 pogofg.obj regs: f eax
extern int PogoDontAnnotateFG, PogoCountCheckFailed, PogoHaveCounts, PogoFirstAnnotation;
                                                            // 0x10d0ff80, 0x10d0ff1c, 0x10d0ff90, 0x10d0ff8c
extern int FIntrinsicBranchRedirection;                     // 0x10d0fea4
// ---- reader (rdr.obj) / symbol reader
SSR_LABEL* __fastcall newlabel(void);                       // 0x10bbe280
char* __fastcall namestring2(SSR* s, int flags);            // 0x10bbc930
TY __fastcall p2type(int feType, int unused);               // 0x10b33670 (@8)
TUPLE* __fastcall RdrAddCvts(TUPLE** a, TY ty, TUPLE** b);
SSR* __fastcall newnametab(SSR** tab, int a, int b, int c, int d, int e, int f, int g);   // 0x10bbe330 (@32)
// ---- rgn.obj
void __fastcall RgnPropagateRegionsThruFlowGraph(FUNC* f);  // 0x10bdd440 regs: f stack
// ---- ssa_core.obj / ssa_alias.obj / ssa_seh.obj
void __fastcall SsaOptimize(FUNC* f, int a, int b, int c);  // 0x10be7ee0 regs: f ecx, a eax, b stack (globopt:
                                                            // a = 0, b = 0 or 1; c not seen passed)
void __fastcall SsaOptimizeEnd(FUNC* f);                    // 0x10be8090 regs: f eax (or stack)
void __fastcall SsaPrunePhis(FUNC* f);                      // 0x10be2c60 regs: f stack
void __fastcall SsaDeriveEHWriteThroughScalars(FUNC* f);    // 0x10be3a10 regs: f eax
// ---- stack.obj
typedef struct SYMLIST { struct SYMLIST* next; SYM* sym; } SYMLIST;   // 15.00 tagSYMLIST [C layout]
SYMLIST* __fastcall StkGetOverlayedSyms(SYM* s);            // 0x10bec5f0 regs: s eax
// ---- sym.obj
extern const unsigned SymAddressOpcode[];   // 0x10cec770 by SYM.kind
extern const unsigned SymExtractOpcode[];   // 0x10cec728 OPREG/OPLOCAL/... by SYM.kind
SYM* __fastcall SymAlloc(u8 kind);                          // 0x10bef1d0 regs: kind al
SYM* __fastcall SymMakeTmpReg(TY ty);                       // 0x10bef6c0 regs: ty edi
SYM* __fastcall SymMakeUserVar(SSR* ssr);                   // 0x10bef7b0
SYM* __fastcall SymMakeEquiv(SYM* base, TY ty, int size, int offset);  // 0x10befa00
SYM* __fastcall SymMakeHashVar(TY ty);
SYM* __fastcall SymKeyToSym(u32 key);                       // 0x10bef650 (LTCG inlines it)
void __fastcall SymFree(SYM* s);
void __fastcall SymSetAddrTaken(SYM* s);                    // 0x10bf0090 regs: s eax
void __fastcall SymSetSyDef(SYM* s, TUPLE* def);            // 0x10bf0060 regs: esi, edi
int __fastcall SymCmpSym(SYM* a, SYM* b);                   // 0x10bf00b0
// ---- type.obj / typeutil.obj
extern u8 TyAttrTab[][4];   // 0x10ceb338 = TyBase+0xa0 (no public), indexed by TyGetIndex; byte 0 = the type may
                            // live in a register (color.c called it TyEnregTab) [I meaning]
int __fastcall TyGetIndex(TY ty);                           // 0x10bf7940 regs: ty ax (color_stubs.c stand-in)
unsigned char __fastcall TyCompatible(TY a, TY b);          // 0x10bf7b50 regs: eax, edx
TY __fastcall type_aryth(TY a, TY b);
i64 __fastcall TyMaxInt(TY ty);
i64 __fastcall TyMinInt(TY ty);
// ---- wpa
int __fastcall WpaGet_SS_EEIPSAFEGLOBALNOTKILLED(SSR* s);   // 0x10c01270
void* __fastcall WpaGet_SS_EEIPKILLEDSAFEGLOBS(SSR* s);     // 0x10c012c0
int __fastcall WpaSymCanBeRestrict(SYM* s);                // 0x10c00fd0
int __fastcall WpaSymIsRestrict(SYM* s, int x);             // 0x10c01090 wpautl.obj regs: s ecx, x stack
int __fastcall WpaTupIsNoAliasCall(TUPLE* t);               // 0x10c00df0 wpautl.obj regs: t eax
int __fastcall WpaTupIsRestrictCall(TUPLE* t);              // 0x10c00d70 wpautl.obj regs: t esi
void __fastcall WpaRangeGlobopt(FUNC* f);                   // 0x10c03330 wpautl.obj regs: f stack
// ---- wpabu.obj
void __fastcall WpaBottomUpLocalProcessFunc(FUNC* f);       // 0x10bfbb30 regs: stack
void __fastcall WpaBUEnterTupList(TUPLE* t);                // 0x10bfbe20
// ---- wvm
void __fastcall WvmLoCorrectCBranch(TUPLE* t);              // 0x10c75370
u8 __fastcall WvmSymRequiresIndir(SYM* s);                  // 0x10c78c40 lowerw.obj regs: s eax
// ---- CRT / Win32
__declspec(dllimport) int __stdcall MultiByteToWideChar(unsigned cp, unsigned long flags, const char* s, int n,
                                                    unsigned short* w, int wn);   // kernel32
int __cdecl _FMcompare(const void* a, int op, const void* b);   // 0x10cd5b60 long-double compare (a in eax)
typedef union REALT { u8 ld[12]; u32 w[3]; } REALT;        // 10-byte long double + pad (TFCONST.value); the CRT's
                                                            // _LDBL12: its char array makes /GS put a cookie in callers
void __cdecl _FMputrt(REALT* dst, int bytes, double v);                // 0x10cd54a0 double -> long double; c2 passes the result
                                                            // pointer in ecx
void __cdecl _FMr4_rt(const float* v, REALT* dst);                     // 0x10cd57b0 float -> long double (v eax, result ecx)
extern REALT Flzero, Flone, Flnegzero;                      // 0x10d188a0, 0x10d18880, 0x10d18890 long-double 0, 1, -0

/* ============================================================================================================
 * Subsystems
 * ========================================================================================================== */
#include "tuple.h"      // tuple.obj: Tup*, CALLSIG
#include "opt.h"        // global optimizer: globopt/globlopt (Gopt*, Lopt*), hash (Hsh*), interf (Itf*), sdu
#include "regalloc.h"
#include "types.h"      // record types first written in module drafts (merged; fold into il.h)
#include "modules.h"    // prototypes and globals of every other module, by obj   // register allocator: color/colormd/globregs/regasg/fpreg (GLOBREG, PREF, DEFLIST)

#ifdef __cplusplus
}
#endif
#endif
