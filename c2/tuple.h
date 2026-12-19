// tuple.obj (src/c2/tuple.c): the IL tuple allocator, constructors, list editing, searches and comparisons.
// Types are in il.h PART 3; this header adds tuple.obj's own records, macros, globals and prototypes.
// Prototypes are tuple.c's definitions (15.00 argument order; tools/c2sigs.py tuple) with the VA and the
// register convention c2.dll's LTCG gave each (`regs:`; blank = standard __fastcall or not read).
// 15.00 differs from the 14.00 source here, unchecked: TupReplaceDstVolatile/SrcVolatile (15.00: TUPLE*, TUPLE*,
// int, TUPLE*, int), TupReplaceSwitchCaseTarget (TUPLE*, TUPLE*, int), TupSameArgsInCallSignature (int first),
// TupFindNextBLTUse/FirstBLTDef (TUPLE* first), TupMakeExit (FUNC*), TupTransferAnnotationsInRange (3rd is an
// insert function). Check against a caller's 14.00 call site before relying on them.
// Included by c2.h; include c2.h, not this file.
#ifndef C2_TUPLE_H
#define C2_TUPLE_H
#ifdef __cplusplus
extern "C" {
#endif

#define TKBIT(t)        (1 << (t)->u.h.kind)
#define TUP_IS_INSTR(t) ((t)->u.h.iflags & 1)

// TupInsertAfter / TupInsertBefore, passed to the TupMake* constructors
typedef void (__fastcall *TUPINSERTFN)(TUPLE* where, TUPLE* t);
typedef TUPINSERTFN TUPINSFN;

// SYM+0x28 while copying (TupSetRenameTmpSym): the temp's renamed copy
#define SYM_RENAME(s) ((s)->u28.freeNext)

// OPPUSHSTATE's aux record (TEHINSTR.aux; TupCopy 10bf1349)
typedef struct EHSTATE { int f0; void* ehinfo; } EHSTATE;   // +0x04 EH info, copied by new_copy_ehinfo

// call signatures (TupEnterCallSignature 10bf3ef0; getmem(4, 0x18 + 8*nargs)). 15.00: tagCALLSIGNATURE.
typedef struct CALLARG { TY ty; u16 pad; int info; } CALLARG;    // 8 bytes (15.00 tagCALLSIGNATURETYPE); info ?
typedef struct CALLSIG {
    struct CALLSIG* next;       // 0x00 TupCallSignatureList[hash] bucket chain (move-to-front on lookup)
    int   f4;                   // 0x04 0 at creation
    u8    f8;
    u8    conv;                 // 0x09 calling convention (?)
    u16   fa;
    TY    rty;                  // 0x0c return type
    u16   fe;
    int   rinfo;                // 0x10 return info (?)
    int   nargs;                // 0x14
    CALLARG args[1];            // 0x18 nargs entries
} CALLSIG;
extern CALLSIG* TupCallSignatureList[128];
typedef struct CALLDESCR { void* a; void* b; int f8, fc; } CALLDESCR;   // getmem(0, 0x10) TupGetCallDescr

// fields of front-end SSRs not yet named in il.h (SSR_FUNC +0x37 attr, +0x3c, +0x47, +0x4c)
#define SSR_FIELD(s, off, type) (*(type*)((char*)(s) + (off)))

// TK_BRANCH +0x0a: the condition code is a 4-bit field (TupMakeBranch 10bf4868 stores it with the bit-field
// xor/and/xor sequence); +0x0b bit 0: inverted (TupInvertCBranchCondCode)
typedef struct CCBITS { u8 cc : 4; u8 rest : 4; u8 inverted : 1; u8 rest2 : 7; } CCBITS;

typedef struct PROBEREC { void* callSite; int id; char rest[0x48]; } PROBEREC;   // getmem(0, 0x50) TupMakeProbe

// CGNODE fields not yet named in il.h: 0x3c killed-memory summary (empty when *p == 0), 0x40 second summary
// (read when flags bit 1); wpa[0] (0x50) is the SSR tree of safe globals the callee kills
#define CG_SUMMARY(n)   SSR_FIELD(n, 0x3c, int*)
#define CG_SUMMARY2(n)  SSR_FIELD(n, 0x40, int*)

// tuple.obj data
extern const unsigned char TupCCInverse[];  // 0x10cec638
extern const unsigned char TupCCReverse[];  // 0x10ceb0a4 condition code with operands swapped
extern const int TupCCEncode[];             // 0x10cec6e0
extern int FTupCmpPasIndex;
extern int FTupCmpIndirAlign;
extern int FTupCmpIndirPasIndex;

// ---- tuple.obj's functions, in address order ----------------------------------------------------------------
TUPLE* __fastcall TupAlloc(unsigned char kind);  // 10bf0a00 regs: kind in bl
void __fastcall TupFree(TUPLE* t);  // 10bf0a60
int __fastcall TupReadsVolatile(TUPLE* t);  // 10bf0c40 regs: t in esi
int __fastcall TupHasVolatile(TUPLE* t);  // 10bf0ca0
int __fastcall TupHasVolatileSrc(TUPLE* t);  // 10bf0cf0 regs: t in eax
int __fastcall TupHasVolatileDst(TUPLE* t);  // 10bf0d20 regs: t in eax
void __fastcall TupRemoveVolatilePASes(TUPLE* t, int src);  // 10bf0d50 regs: t in edi, src flag on the stack
void __fastcall TupFreeList(TUPLE* list);  // 10bf0dc0 regs: list in eax
void __fastcall TupInsertAfter(TUPLE* a, TUPLE* b);  // 10bf0e10
void __fastcall TupInsertBefore(TUPLE* a, TUPLE* b);  // 10bf0e20
void __fastcall TupInsertListAfter(TUPLE* t, TUPLE* list);  // 10bf0e40
void __fastcall TupUnlink(TUPLE* t);  // 10bf0e70 regs: t in eax
void __fastcall TupMoveAfter(TUPLE* t, TUPLE* after);  // 10bf0ea0 regs: t in eax, after in edx
void __fastcall TupMoveBefore(TUPLE* t, TUPLE* before);  // 10bf0ee0 regs: t in eax, before in edx
void __fastcall TupMoveRangeBefore(TUPLE* first, TUPLE* last, TUPLE* before);
    // 10bf0f20 regs: first in eax, last in edx, before in esi
void __fastcall TupUnlinkMemRefRegs(TUPLE* instr, TUPLE* leaf);  // 10bf0f50 regs: leaf in edi, instr on the stack
void __fastcall TupUnlinkSrc(TUPLE* instr, TUPLE* leaf);  // 10bf0fa0
void __fastcall TupUnlinkDst(TUPLE* instr, TUPLE* leaf);  // 10bf1000
void __fastcall TupRemove(TUPLE* t);  // 10bf1050
void __fastcall TupRemoveLabel(TUPLE* lab);  // 10bf1070 regs: lab on the stack
void __fastcall TupRemoveBranch(TUPLE* t);  // 10bf1150 regs: t in esi
void __fastcall TupRemoveSwitch(TUPLE* t);  // 10bf1170 regs: t in esi
void __fastcall TupRemoveRange(TUPLE* first, TUPLE* end);  // 10bf1190 regs: first in eax, end in ebx
void __fastcall TupReplace(TUPLE* old, TUPLE* t);  // 10bf1240 regs: old in ecx, t in eax
TUPLE* __fastcall TupCopy(TUPLE* t);  // 10bf1270
TUPLE* __fastcall TupCopyList(TUPLE* list);  // 10bf1530 regs: list in eax
TUPLE* __fastcall TupCopyUniqueList(TUPLE* list);  // 10bf1560 regs: list on the stack
TUPLE* __fastcall TupCopyUniqueTupleList(TUPLE* list);  // 10bf1860 regs: list in eax
TUPLE* __fastcall TupCopyOneUnique(TUPLE* t, int unused);
    // 10bf1890 regs: t on the stack (the second parameter is unused)
void __fastcall TupClearRenameTmpSyms(TUPLE* t);  // 10bf1be0 regs: t on the stack
SYM* __fastcall TupSetRenameTmpSym(SYM* s);  // 10bf1c60 regs: s on the stack
TUPLE* __fastcall TupUseLeaf(TUPLE* l);  // 10bf1cd0 regs: l in eax
TUPLE* __fastcall TupMakeIntConst(TY ty, __int64 value);  // 10bf1d00 regs: ty in edi, value on the stack
TUPLE* __fastcall TupMakeRegSet(unsigned value);  // 10bf1d40 regs: value on the stack
TUPLE* __fastcall TupMakeSymSet(unsigned pas);  // 10bf1d60 regs: pas in eax
TUPLE* __fastcall TupMakeFloatConst(TY ty, const u32* value);  // 10bf1db0 regs: value in esi, ty on the stack
TUPLE* __fastcall TupMakeReg(unsigned opcode, TY ty, SYM* sym, SYM* reg);  // 10bf1de0 regs: all on the stack
TUPLE* __fastcall TupMakeDataAddr(unsigned opcode, SYM* sym);  // 10bf1e10 regs: all on the stack
TUPLE* __fastcall TupMakeCodeAddr(unsigned opcode, SSR* ssr);  // 10bf1e40 regs: all on the stack
TUPLE* __fastcall TupMakeSym(unsigned opcode, TY ty, SYM* sym);  // 10bf1e70 regs: all on the stack
TUPLE* __fastcall TupMakeSymSimple(SYM* sym);  // 10bf1ea0 regs: sym in esi
TUPLE* __fastcall TupMakeEa(unsigned opcode, TY ty, SYM* sym, int disp, TUPLE* base, TUPLE* index);
    // 10bf1ed0 regs: base in eax, the rest on the stack
TUPLE* __fastcall TupMakeIndir(unsigned opcode, TY ty, SYM* sym, int disp, TUPLE* base, TUPLE* index, unsigned pas, unsigned char align);
    // 10bf1f70 regs: base in eax, the rest on the stack
void __fastcall TupChangeToSym(TUPLE* l);  // 10bf20c0 regs: l in eax
void __fastcall TupChangeSDSUtoSDMU(TUPLE* t);  // 10bf20e0 regs: t in eax
TUPLE* __fastcall TupChangeSDSULeafToBLT(TUPLE* l);  // 10bf2180
TUPLE* __fastcall TupChangeLeafType(TUPLE* l, TY ty);  // 10bf2230 regs: l in esi, ty in edi
void __fastcall TupMakeCondSetterList(TUPLE* br, TUPLE* setter);  // 10bf2290 regs: br in esi, setter on the stack
TUPLE* __fastcall TupCopyCondSetterList(TUPLE* br);  // 10bf22b0 regs: br in eax
TUPLE* __fastcall TupMakeCaseListNext(TUPLE* sw, int v10, int v0c, TUPLE* label, TUPLE* next);
    // 10bf2350 regs: label in eax, the rest on the stack
void __fastcall TupInsertBeforeSrc(TUPLE* instr, TUPLE* before, TUPLE* l);
    // 10bf23c0 regs: l in eax, instr in esi, before in edi
TUPLE* __fastcall TupReverseList(TUPLE* t);  // 10bf2410
TUPLE* __fastcall TupAppendSrc(TUPLE* instr, TUPLE* l);  // 10bf2430 regs: instr in ecx, l in eax
TUPLE* __fastcall TupPrependSrc(TUPLE* instr, TUPLE* l);  // 10bf24f0 regs: instr in ecx, l in eax
TUPLE* __fastcall TupAppendDst(TUPLE* instr, TUPLE* l);  // 10bf2560 regs: instr in ecx, l in eax
TUPLE* __fastcall TupPrependDst(TUPLE* instr, TUPLE* l);  // 10bf2620 regs: instr in ecx, l in eax
void __fastcall TupAppendTmpregDst(TUPLE* instr, TUPLE* l);  // 10bf26a0 regs: instr in edi, l in eax
TUPLE* __fastcall TupAppendMemRefReg(TUPLE* instr, TUPLE* r);  // 10bf26f0 regs: instr in edi, r in eax
void __fastcall TupAppendSrcMemRefRegs(TUPLE* instr, TUPLE* l);  // 10bf2760
void __fastcall TupAppendSrcInstrMemRefRegs(TUPLE* instr);  // 10bf2790 regs: instr in eax
TUPLE* __fastcall TupAppendSrcSymSet(TUPLE* instr, unsigned pas);  // 10bf2820
TUPLE* __fastcall TupAppendDstSymSet(TUPLE* instr, unsigned pas);  // 10bf2940
void __fastcall TupDetachInstrMemRefRegs(TUPLE* instr);  // 10bf2a60 regs: instr in eax
void __fastcall TupAttachInstrMemRefRegs(TUPLE* instr);  // 10bf2ad0 regs: instr in edi
int __fastcall TupQueryLeafLocation(TUPLE* instr, TUPLE* l);  // 10bf2b30 regs: instr in esi, l in edx
void __fastcall TupRemoveMemRefRegs(TUPLE* instr, TUPLE* l);  // 10bf2b70 regs: instr in edi, l in esi
void __fastcall TupRemoveSrc(TUPLE* instr, TUPLE* l);  // 10bf2bd0
void __fastcall TupRemoveDst(TUPLE* instr, TUPLE* l);  // 10bf2c30
void __fastcall TupAddToBranchList(TUPLE* label, TUPLE* br);  // 10bf2c80 regs: label in eax, br on the stack
void __fastcall TupRemoveFromBranchList(TUPLE* br, TUPLE* label);  // 10bf2cd0 regs: br in ecx, label in esi
void __fastcall TupRemoveFromCondSetterList(TUPLE* br, TUPLE* setter);  // 10bf2d30 regs: br in eax, setter in ecx
TUPLE* __fastcall TupFindMemRef(TUPLE* instr, TUPLE* reg, TUPLE** list);
    // 10bf2d70 regs: reg in edi, instr on the stack, list in edx
TUPLE* __fastcall TupReplaceDstMemOpt(TUPLE* instr, TUPLE* old, TUPLE* n);  // 10bf2de0
TUPLE* __fastcall TupReplaceDst(TUPLE* instr, TUPLE* old, TUPLE* n);  // 10bf2e40
TUPLE* __fastcall TupReplaceDstVolatile(TUPLE* instr, TUPLE* old, TUPLE* n, int unused1, int unused2);
    // 10bf2ed0 regs: instr in ecx, old in eax, n on the stack (the last two parameters are unused)
void __fastcall TupReplaceTmpRegDst(TUPLE* instr, TUPLE* old, TUPLE* n);
    // 10bf2fb0 regs: old in eax, instr and n on the stack
TUPLE* __fastcall TupReplaceSrcMemOpt(TUPLE* instr, TUPLE* old, TUPLE* n);  // 10bf3050
TUPLE* __fastcall TupReplaceSrc(TUPLE* instr, TUPLE* old, TUPLE* n);  // 10bf30c0
TUPLE* __fastcall TupReplaceSrcVolatile(TUPLE* instr, TUPLE* old, TUPLE* n, int oldVol, int newVol);
    // 10bf31a0 regs: instr in edi, oldVol and n on the stack (old and newVol unused)
void __fastcall TupReplaceBranchTarget(TUPLE* br, TUPLE* label, int all);
    // 10bf3210 regs: label in ecx, all in eax, br on the stack
void __fastcall TupReplaceSwitchCaseTarget(TUPLE* t, int all, TUPLE* label);
    // 10bf3290 regs: t and all on the stack, label in edi
void __fastcall TupReplaceJumpTableTarget(TUPLE* jmp, TUPLE* oldLabel, TUPLE* newLabel);
    // 10bf3340 regs: jmp and oldLabel on the stack, newLabel in ebx
TUPLE* __fastcall TupInsertAfterLeaf(TUPLE* instr, TUPLE* after, TUPLE* l);
    // 10bf34e0 regs: l in eax, after in edi, instr on the stack
TUPLE* __fastcall TupMakeInstr(unsigned opcode, TY ty, TUPINSERTFN insert, TUPLE* where);
    // 10bf3540 regs: insert in edi, the rest on the stack
TUPLE* __fastcall TupMakeInstrNoSrc(unsigned opcode, TY ty, TUPLE* dst, TUPINSERTFN insert, TUPLE* where);
    // 10bf35a0 regs: dst in eax, the rest on the stack
TUPLE* __fastcall TupMakeUnaryNoDst(unsigned opcode, TY ty, TUPLE* src, TUPINSERTFN insert, TUPLE* where);
    // 10bf3630 regs: src in eax, the rest on the stack
TUPLE* __fastcall TupVolatilize(TUPLE* t, int flag);  // 10bf36d0 regs: t in ecx, flag in eax
TUPLE* __fastcall TupMakeUnary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPINSERTFN insert, TUPLE* where);
    // 10bf3810 regs: dst in eax, the rest on the stack
TUPLE* __fastcall TupMakeMbUnary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPLE* size, TUPINSERTFN insert, TUPLE* where);
    // 10bf38c0 regs: dst in eax, the rest on the stack
void __fastcall TupChangeMbOpToOp(TUPLE* t, unsigned opcode);  // 10bf3990 regs: opcode in eax, t on the stack
TUPLE* __fastcall TupMakeBinary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where);
    // 10bf39f0 regs: dst in eax, the rest on the stack
TUPLE* __fastcall TupMakeTernary(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPLE* src3, TUPINSERTFN insert, TUPLE* where);
    // 10bf3ae0 regs: dst in eax, the rest on the stack
TUPLE* __fastcall TupMakeMultiSrc(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPLE* src3, TUPLE* src4, TUPINSERTFN insert, TUPLE* where);
    // 10bf3c00 regs: src1 in eax, the rest on the stack
TUPLE* __fastcall TupMakeQuestion(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPLE* src3, unsigned char cc, TUPINSERTFN insert, TUPLE* where);
    // 10bf3d00 regs: dst in eax, the rest on the stack (opcode is always OPQUESTION)
int __fastcall TupSameArgsInCallSignature(CALLARG* a, int n, CALLARG* b);
    // 10bf3e20 regs: a in eax, n in edx, b in ebx
CALLSIG* __fastcall TupLookUpCallSignature(unsigned hash, int nargs, unsigned char conv, TY rty, int rinfo, CALLARG* args);
    // 10bf3e60 regs: hash in eax, nargs in edx, the rest on the stack
CALLSIG* __fastcall TupEnterCallSignature(unsigned char conv, TY rty, int rinfo, int nargs, CALLARG* args);
    // 10bf3ef0 regs: nargs in edi, args in ebx, the rest on the stack
CALLSIG* __fastcall TupGetCallSignature(TUPLE* t);  // 10bf3fb0 regs: t on the stack
CALLDESCR* __fastcall TupGetCallDescr(void* a, void* b);  // 10bf4390 regs: both on the stack
TUPLE* __fastcall TupMakeCall(unsigned opcode, TY ty, TUPLE* dst, TUPLE* target, unsigned char flags, TUPINSERTFN insert, TUPLE* where);
    // 10bf43b0 regs: dst in eax, the rest on the stack
TUPLE* __fastcall TupChangeToCall(TUPLE* old, unsigned opcode, TUPLE* target, unsigned char flags);
    // 10bf4480 regs: target in eax, the rest on the stack
TUPLE* __fastcall TupMakeReturn(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src, TUPINSERTFN insert, TUPLE* where);
    // 10bf4610 regs: dst in eax, the rest on the stack
TUPLE* __fastcall TupMakeIntrinsic(unsigned opcode, TY ty, TUPLE* dst, TUPLE* src1, TUPLE* src2, TUPLE* src3, TUPLE* src4, unsigned short intrin, TUPINSERTFN insert, TUPLE* where);
    // 10bf46e0 regs: dst in eax, the rest on the stack (opcode is always OPINTRINSIC)
TUPLE* __fastcall TupMakeBranch(unsigned opcode, unsigned char cc, TUPLE* target, TUPLE* cond, TUPLE* setter, TUPINSERTFN insert, TUPLE* where);
    // 10bf4850 regs: target in eax, the rest on the stack
TUPLE* __fastcall TupMakeSwitch(unsigned opcode, TY ty, TUPLE* sel, TUPLE* deflt, TUPLE* cases, TUPINSERTFN insert, TUPLE* where);
    // 10bf4980 regs: deflt in edi, the rest on the stack (cases is always 0)
TUPLE* __fastcall TupMakeTupList(unsigned opcode, TY ty);  // 10bf4a30 regs: both on the stack
TUPLE* __fastcall TupMakeTupListFromStream(unsigned opcode, TY ty, TUPLE* first, TUPLE* last);
    // 10bf4a60 regs: first in esi, last in edi (opcode OPTUPLIST and ty 0x8000 are propagated constants)
TUPLE* __fastcall TupInlineTupList(TUPLE* t);  // 10bf4ac0
TUPLE* __fastcall TupMakeExcept(unsigned opcode, TY ty);  // 10bf4b10 regs: both on the stack
TUPLE* __fastcall TupMakeProbe(int id);  // 10bf4b40 regs: id on the stack
TUPLE* __fastcall TupMakeBlock(void);  // 10bf4b90
TUPLE* __fastcall TupMakeLabel(SSR_LABEL* s);  // 10bf4bb0 regs: s in esi
TUPLE* __fastcall TupFindOrMakeAnAdjacentLabel(TUPLE* t);  // 10bf4bd0 regs: t in esi
int __fastcall TupIsAnnotation(TUPLE* t);  // 10bf4c30 regs: t in eax
int __fastcall TupTransferAnnotationsInRange(TUPLE* first, TUPLE* last, TUPLE* before, int unused);
    // 10bf4c70 regs: first in ecx, last in edx, before on the stack (the fourth parameter is unused)
TUPLE* __fastcall TupMakeExit(int value);  // 10bf4cf0 regs: value on the stack
TUPLE* __fastcall TupMakePragma(unsigned opcode);  // 10bf4d20 regs: opcode on the stack
TUPLE* __fastcall TupMakePhysReg(int reg, TY ty);  // 10bf4d40 regs: reg in eax, ty on the stack
TUPLE* __fastcall TupMakePhysRegTmpReg(int reg, TY ty);  // 10bf4d70 regs: reg in eax, ty in ecx
TUPLE* __fastcall TupMakeTmpReg(TY ty);  // 10bf4db0 regs: ty in eax
TUPLE* __fastcall TupMakeTmpVar(TY ty);  // 10bf4de0 regs: ty in eax
TUPLE* __fastcall TupMakeBLT(TY ty);  // 10bf4e10 regs: ty in eax
TUPLE* __fastcall TupMakeUserVar(SSR* ssr);  // 10bf4e40 regs: ssr in eax (passed through to SymMakeUserVar)
TUPLE* __fastcall TupMakeUserAddr(SSR* ssr);  // 10bf4e80 regs: ssr in eax
TUPLE* __fastcall TupMakeTmpUnary(unsigned opcode, TY ty, TUPLE* src, TUPINSERTFN insert, TUPLE* where);
    // 10bf4f60 regs: ty in eax, the rest on the stack
TUPLE* __fastcall TupMakeTmpMbUnary(unsigned opcode, TY ty, TUPLE* src, TUPLE* size, TUPINSERTFN insert, TUPLE* where);
    // 10bf4fc0 regs: ty in eax, the rest on the stack
TUPLE* __fastcall TupMakeTmpBinary(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where);
    // 10bf5060 regs: ty in eax, the rest on the stack
TUPLE* __fastcall TupMakeTmpQuestion(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPLE* src3, unsigned char cc, TUPINSERTFN insert, TUPLE* where);
    // 10bf50c0 regs: ty in eax, the rest on the stack (opcode is unused: always OPQUESTION)
TUPLE* __fastcall TupMakeTmpCompare(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where);
    // 10bf5120 regs: all on the stack (opcode is always OPCMP 0x2b6)
TUPLE* __fastcall TupMakeTmpCall(unsigned opcode, TY ty, TUPLE* target, unsigned char flags, TUPINSERTFN insert, TUPLE* where);
    // 10bf51b0 regs: ty in eax, the rest on the stack (opcode is unused: always OPCALL 0x2be)
TUPLE* __fastcall TupMakeTmpIntrinsic(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPLE* src3, TUPLE* src4, unsigned short intrin, TUPINSERTFN insert, TUPLE* where);
    // 10bf5210 regs: ty in eax, the rest on the stack (opcode unused, src4 always 0)
TUPLE* __fastcall TupMakeBLTUnary(unsigned opcode, TY ty, TUPLE* src, TUPINSERTFN insert, TUPLE* where);
    // 10bf5270 regs: all on the stack (ty is always 0xf010 and insert TupInsertBefore in the callers)
TUPLE* __fastcall TupFindNextBB(TUPLE* t, unsigned char kind);  // 10bf52c0 regs: t in eax, kind in dl
TUPLE* __fastcall TupFindNextInstrBB(TUPLE* t);  // 10bf52e0 regs: t in eax
BLOCK* __fastcall TupFindBlock(TUPLE* t);  // 10bf5310 regs: t in eax
TUPLE* __fastcall TupFindPrevInstrBB(TUPLE* t);  // 10bf5330 regs: t in eax
TUPLE* __fastcall TupFindNextInstr(TUPLE* t);  // 10bf5360 regs: t in eax
TUPLE* __fastcall TupFindPrevInstr(TUPLE* t);  // 10bf5380 regs: t in eax
TUPLE* __fastcall TupFindPrevLabelOrInstrBB(TUPLE* t);  // 10bf53a0 regs: t in eax
TUPLE* __fastcall TupFindPrevLabelOrInstr(TUPLE* t);  // 10bf53d0
TUPLE* __fastcall TupFindNextLabelOrInstrBB(TUPLE* t);  // 10bf5400 regs: t in eax
TUPLE* __fastcall TupFindNextLabelOrInstr(TUPLE* t);  // 10bf5430
unsigned short __fastcall TupFindPrevLineOffset(TUPLE* t);  // 10bf5460 regs: t in eax
TUPLE* __fastcall TupMakeHshSym(unsigned opcode, TY ty, TUPLE* a, TUPLE* b);
    // 10bf54f0 regs: a in ecx, ty in edx, opcode on the stack, b in eax
TUPLE* __fastcall TupMakeHshBinary(unsigned opcode, TY ty, TUPLE* src1, TUPLE* src2, TUPINSERTFN insert, TUPLE* where);
    // 10bf5520 regs: ty in eax, opcode in ecx, the rest on the stack
unsigned char __fastcall TupQuerySideEffectDst(TUPLE* t);  // 10bf5580 regs: t in esi
unsigned char __fastcall TupQuerySideEffectForDeadStore(TUPLE* t);  // 10bf55b0 regs: t in eax
unsigned char __fastcall TupQuerySideEffectHelper(TUPLE* t, unsigned char forDeadStore);
    // 10bf5630 regs: t in ecx, forDeadStore in dl
int __fastcall TupCallSideEffectCardinality(TUPLE* t);  // 10bf5810 regs: t in eax
int __fastcall TupQueryCallSideEffect(TUPLE* t);  // 10bf5940 regs: t in edi
int __fastcall TupQueryCallSsrSideEffect(SSR* s);  // 10bf5a20 regs: s in ecx
int __fastcall TupCallReferenceTooBigPasIndex(TUPLE* t);  // 10bf5b50 regs: t in eax
int __fastcall TupCallHasIEEE(TUPLE* t);  // 10bf5b90 regs: t on the stack
int __fastcall TupQuerySideEffectInTree(TUPLE* t);  // 10bf5c00 regs: t in ecx
SSR* __fastcall TupGetFeSym(TUPLE* t);  // 10bf5c80
SSR* __fastcall TupGetCallFeSym(TUPLE* t);  // 10bf5d10 regs: t in eax
TUPLE* __fastcall TupFindReg(TUPLE* l, SYM* reg);  // 10bf5d50 regs: l in eax, reg in ecx
TUPLE* __fastcall TupFindSrcRegInterf(TUPLE* t, SYM* reg);  // 10bf5d70 regs: t in eax, reg on the stack
TUPLE* __fastcall TupFindDstRegInterf(TUPLE* t, SYM* reg);  // 10bf5e00 regs: t in eax, reg in edi
TUPLE* __fastcall TupFindSrcSym(TUPLE* t, SYM* s);  // 10bf5e60 regs: t in eax, s in esi
TUPLE* __fastcall TupFindDstSym(TUPLE* t, SYM* s);  // 10bf5eb0 regs: t in eax, s in esi
TUPLE* __fastcall TupFindUseCallOrIntrinsic(TUPLE* t, TUPLE** use);  // 10bf5f00 regs: t in eax, use in esi
TUPLE* __fastcall TupFindUseSym(TUPLE* t, SYM* s, TUPLE** use);  // 10bf5f40 regs: t in eax, s in ecx, use on the stack
TUPLE* __fastcall TupFindNextBLTUse(SYM* s, TUPLE* t, TUPLE** use);
    // 10bf5fd0 regs: s in eax, t in ecx, use on the stack
TUPLE* __fastcall TupFindFirstBLTDef(SYM* s, TUPLE* t, TUPLE** def);
    // 10bf6070 regs: s in eax, t in ecx, def on the stack
TUPLE* __fastcall TupFindDefSym(TUPLE* t, SYM* s, TUPLE** def);  // 10bf60e0 regs: t in eax, s in ecx, def on the stack
TUPLE* __fastcall TupFindDefSymBBLimited(TUPLE* t, SYM* s, TUPLE** def, int limit);
    // 10bf6120 regs: t in eax, s in ecx, def on the stack (limit is always 0x7fffffff)
TUPLE* __fastcall TupFindProperDefSymBBLimited(TUPLE* t, SYM* s, TUPLE** def, int limit);
    // 10bf6170 regs: t in eax, s in ecx (def unused, limit always 0x7fffffff)
TUPLE* __fastcall TupFindNextUseBB(TUPLE* t, SYM* s);  // 10bf61e0 regs: t in eax, s in ecx
TUPLE* __fastcall TupFindRegUseBB(TUPLE* t, SYM* reg, TUPLE** use);
    // 10bf6220 regs: t in eax, reg in edi, use on the stack
TUPLE* __fastcall TupFindRegDefBB(TUPLE* t, SYM* reg, TUPLE** def);
    // 10bf62a0 regs: t in eax, reg in ecx, def on the stack
TUPLE* __fastcall TupFindRegDefExtendedBB(TUPLE* t, SYM* reg, TUPLE** def);
    // 10bf6320 regs: t in eax, reg in ecx, def on the stack
int __fastcall TupListUsesRegInternal(TUPLE* t, SYM* reg);  // 10bf63d0 regs: t in ecx, reg in edx
unsigned char __fastcall TupIsOpcodeSignSensitive(unsigned opcode);  // 10bf64c0 regs: opcode in eax
unsigned char __fastcall TupIsOpcodeAssertion(unsigned opcode);  // 10bf6520 regs: opcode in eax
void __fastcall TupTransferSrcs(TUPLE* to, TUPLE* from);  // 10bf6540 regs: to in esi, from in edx
void __fastcall TupTransferSymsets(TUPLE* to, TUPLE* from);  // 10bf6570 regs: both on the stack
unsigned char __fastcall TupIsOpcodeUnary(unsigned opcode);  // 10bf6610 regs: opcode in eax
unsigned char __fastcall TupIsBinary(TUPLE* t);  // 10bf66a0 regs: t in eax
unsigned char __fastcall TupIsOpcodeCommutative(unsigned opcode);  // 10bf66f0 regs: opcode in eax
unsigned char __fastcall TupIsCommutative(TUPLE* t);  // 10bf6730 regs: t in eax
unsigned char __fastcall TupIsShiftOp(TUPLE* t);  // 10bf6770
int __fastcall TupCmpInstrs(TUPLE* a, TUPLE* b);  // 10bf67a0
int __fastcall TupCmpLeafs(TUPLE* a, TUPLE* b);  // 10bf6d20
int __fastcall TupCmpMemRefFields(TUPLE* a, TUPLE* b);  // 10bf6f70 regs: a in esi, b in eax
unsigned char __fastcall TupAreSameFinalLeaf(TUPLE* a, TUPLE* b);  // 10bf6fe0
unsigned char __fastcall TupSkipPas(TUPLE** pl);  // 10bf7130
unsigned char __fastcall TupLeafListsAreEquivalent(TUPLE* a, TUPLE* b);  // 10bf7150 regs: a in eax, b in ecx
unsigned char __fastcall TupIsStatementRoot(TUPLE* t);  // 10bf71c0
__int64 __fastcall TupFixIval(__int64 v, TY ty);  // 10bf7210 regs: ty in eax, v on the stack
__int64 __fastcall TupMinValForType(TY ty);  // 10bf7270 regs: ty in eax
int __fastcall TupCmpIval(TUPLE* t, __int64 v);  // 10bf72a0 regs: t in eax, v on the stack
void __fastcall TupNumberTuplesInRange(TUPLE* first, TUPLE* last);  // 10bf72f0
void __fastcall TupSetInstrBlock(FUNC* f);  // 10bf7330 regs: f in eax
void __fastcall TupInvertCBranch(TUPLE* t);  // 10bf7360 regs: t in eax
void __fastcall TupInvertCBranchCondCode(TUPLE* t);  // 10bf7380 regs: t in esi
void __fastcall TupReverseCBranch(TUPLE* t);  // 10bf7410 regs: t in esi
int __fastcall TupHasFallThrough(TUPLE* t);  // 10bf7490 regs: t in eax
void __fastcall TupCanonicalizeTupList(TUPLE* tl);  // 10bf74f0 regs: tl in ebx
void __fastcall TupUncanonicalizeTupList(TUPLE* tl);  // 10bf77b0 regs: tl on the stack
int __fastcall TupHasStackSymRef(TUPLE* t, SYM* frame);  // 10bf7860 regs: t in esi, frame in edi
REGION* __fastcall TupGetRegion(TUPLE* t);  // 10bf78b0
int __fastcall TupHasBranchLabel(TUPLE* t);  // 10bf7910 regs: t in eax

#ifdef __cplusplus
}
#endif
#endif
