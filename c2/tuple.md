# tuple.obj (c2.dll 14.00.50727.762) -> src/c2/tuple.c

All 203 functions of tuple.obj (0x10bf0a00..0x10bf7930, 27,006 bytes) are written, in address order, and
compile. Scored with tools/ltcg.py through a probe build: **65 of 203 MATCH, 3,710 of 27,006 bytes**
(work/decomp/progress/tuple.txt holds the last run).

## Files

- `src/c2/tuple.c`: the functions. Each has a one-line comment with its VA; `regs:` notes the register
  convention LTCG gave it in c2 (those are built `--internal`).
- Shared headers (`src/c2/c2.h`): tuple.obj's records, macros and prototypes (with their `regs:`) are in
  `src/c2/tuple.h`; il.h declares `TupKindSize` const (LTCG folds it into the inlined TupAlloc). Workflow:
  docs/c2/decomp.md.
- `src/c2/probe_tuple.c`: generated stand-in callers (`stub_<fn>`, not original code) for every `regs:`
  function, under `#pragma inline_depth(0)`, so those functions stay out of line with custom conventions.
  The generator appends `src/c2/probe_tuple_ext.c`: a stand-in `getmem` and hand-written callers for the
  functions whose constant arguments LTCG propagated in c2 (TupMakeTernary, MultiSrc, Question, Intrinsic,
  Switch, TupMakeTupListFromStream, TupMakeTmpCompare, TupMakeTmpIntrinsic, TupMakeBLTUnary,
  TupFindDefSymBBLimited, TupFindProperDefSymBBLimited).
- Build now (after the 2026-12-13 header merge, 66 of 203 MATCH; 66 also in the full `tools/c2score.py` link):
  `python3 tools/ltcg.py c2.dll src/c2/tuple.c src/c2/probe_tuple.c src/c2/bitvect.c src/c2/misc.c --all-internal`.
  The merge moved TupFixIval, TupMakeTmp*, TupMakeBLTUnary, TupMakeHsh* to 15.00's argument order (opcode first;
  TupFixIval(v, ty)) and TupQuerySideEffect* to unsigned char results.
- Earlier build: `python3 tools/ltcg.py c2.dll src/c2/tuple.c src/c2/probe_tuple.c --internal <the regs: functions>`
  (the generator script lived in the session scratchpad; it only regenerates probe_tuple.c and builds that list).

## Source-level levers that worked

- `NOINL` / `NOINL1` / `INL` (`#pragma inline_depth(0)`, `(1)`, `()`) around functions where the original
  inlines nothing (or only one level): our build otherwise inlines TupAlloc, TupUseLeaf, etc. into them.
  Bracketing the 15 TupMake* constructors and 20 small makers took the score from 54 to 65.
  `__forceinline static` helpers still inline under inline_depth(0) (TupUseLeafInl, TupFinishInstr,
  SymSetSyDefInl, TupCallTargetSsr).
- `__declspec(noinline)` on a callee is wrong here: LTCG then gives it the standard fastcall convention.
- Search loops written `for (...) if (hit) break; return l;` (not `return l; ... return 0;`) match.
- Switches with no bounds check in the original take `default: __assume(0)`; case bodies are laid out in
  source order (used to order the cases of TupGetFeSym, TupCmpLeafs, TupAreSameFinalLeaf, TupCmpInstrs).

## Main blockers (why the rest differ)

1. **Calls to other modules with custom conventions.** LTCG gave many c2 callees register conventions
   (SymSetSyDef esi/edi, SymMakeTmpReg edi, HshEnter esi/edi/ecx/eax, MscRestrictAlign, GCSetPtrRefTuple,
   ItfPartialInterfSymLeaf eax/ecx, SbvGetOrAddNode, TyCompatible eax/edx, SymCmpSym, PogoTup*). Unresolved
   in the probe they are plain fastcall, so every call site differs. Fix: build with those modules' sources
   (or forceinline stand-ins with the right shape) once they exist.
2. **8-byte stack alignment.** The original keeps esp 8-aligned around calls into getmem: `push ecx` pads in
   TupMakeRegSet/SymSet/FloatConst/Sym/Exit/Pragma/Switch..., and `and esp,-8` frames in TupFree, TupRemove,
   TupRemoveRange, TupReplace, TupCopy, TupRemoveSrc, TupInlineTupList, TupCmpInstrs, TupCmpLeafs. A stand-in
   getmem with a double local does not reproduce it; making the stand-in internal breaks TupAlloc instead.
3. **Register conventions chosen from our stand-in callers.** For internal functions the register a parameter
   arrives in follows the callers LTCG sees; stand-ins differ from c2's real callers (TupHasVolatile,
   TupCallReferenceTooBigPasIndex, TupLeafListsAreEquivalent, TupFindNextBLTUse are 1-9 instructions off for
   that reason only).
4. **Inlining differences not expressible with inline_depth**: TupAppendSrc/Dst, TupAppendSrcInstrMemRefRegs,
   TupRemoveSrc/Dst, TupReplaceDstVolatile, TupUnlinkSrc and TupAddToBranchList inline more than c2 did;
   TupAppendSrcSymSet/DstSymSet, TupChangeSDSUtoSDMU, TupReplaceTmpRegDst, TupReplaceSwitchCaseTarget inline
   less (c2 inlined a cross-module callee such as SbvGetOrAddNode or SymMakeTmpReg).
5. TupFree's case bodies are not yet in c2's layout order; TupCmpInstrs/TupCmpLeafs/TupGetCallSignature/
   TupCanonicalizeTupList are faithful but register allocation differs throughout.

Uncertain semantics (marked `?` or "meaning ?" in tuple.h): CALLSIG field roles, CALLDESCR, CGNODE
summaries at +0x3c/+0x40, MscCanCSEIntrin's arguments, the 0x316..0x476 branch-opcode test in
TUP_IS_UNCOND_JUMP.

## Per-function status

| VA | function | bytes | status |
|---|---|---|---|
| 10bf0a00 | TupAlloc | 92 | MATCH |
| 10bf0a60 | TupFree | 471 | 335 diffs |
| 10bf0c40 | TupReadsVolatile | 88 | 107 diffs |
| 10bf0ca0 | TupHasVolatile | 68 | 1 diffs |
| 10bf0cf0 | TupHasVolatileSrc | 36 | 1 diffs |
| 10bf0d20 | TupHasVolatileDst | 36 | MATCH |
| 10bf0d50 | TupRemoveVolatilePASes | 103 | 97 diffs |
| 10bf0dc0 | TupFreeList | 67 | 59 diffs |
| 10bf0e10 | TupInsertAfter | 15 | MATCH |
| 10bf0e20 | TupInsertBefore | 17 | MATCH |
| 10bf0e40 | TupInsertListAfter | 33 | 33 diffs |
| 10bf0e70 | TupUnlink | 33 | MATCH |
| 10bf0ea0 | TupMoveAfter | 53 | MATCH |
| 10bf0ee0 | TupMoveBefore | 55 | MATCH |
| 10bf0f20 | TupMoveRangeBefore | 42 | MATCH |
| 10bf0f50 | TupUnlinkMemRefRegs | 71 | MATCH |
| 10bf0fa0 | TupUnlinkSrc | 86 | 82 diffs |
| 10bf1000 | TupUnlinkDst | 72 | MATCH |
| 10bf1050 | TupRemove | 30 | 29 diffs |
| 10bf1070 | TupRemoveLabel | 211 | 194 diffs |
| 10bf1150 | TupRemoveBranch | 22 | MATCH |
| 10bf1170 | TupRemoveSwitch | 22 | MATCH |
| 10bf1190 | TupRemoveRange | 162 | 146 diffs |
| 10bf1240 | TupReplace | 46 | 41 diffs |
| 10bf1270 | TupCopy | 704 | 583 diffs |
| 10bf1530 | TupCopyList | 48 | 14 diffs |
| 10bf1560 | TupCopyUniqueList | 766 | 551 diffs |
| 10bf1860 | TupCopyUniqueTupleList | 46 | 12 diffs |
| 10bf1890 | TupCopyOneUnique | 835 | 844 diffs |
| 10bf1be0 | TupClearRenameTmpSyms | 120 | MATCH |
| 10bf1c60 | TupSetRenameTmpSym | 97 | 95 diffs |
| 10bf1cd0 | TupUseLeaf | 36 | MATCH |
| 10bf1d00 | TupMakeIntConst | 54 | MATCH |
| 10bf1d40 | TupMakeRegSet | 28 | 26 diffs |
| 10bf1d60 | TupMakeSymSet | 76 | 16 diffs |
| 10bf1db0 | TupMakeFloatConst | 47 | 45 diffs |
| 10bf1de0 | TupMakeReg | 42 | MATCH |
| 10bf1e10 | TupMakeDataAddr | 37 | 3 diffs |
| 10bf1e40 | TupMakeCodeAddr | 37 | 3 diffs |
| 10bf1e70 | TupMakeSym | 37 | 36 diffs |
| 10bf1ea0 | TupMakeSymSimple | 35 | MATCH |
| 10bf1ed0 | TupMakeEa | 159 | 196 diffs |
| 10bf1f70 | TupMakeIndir | 333 | 311 diffs |
| 10bf20c0 | TupChangeToSym | 29 | MATCH |
| 10bf20e0 | TupChangeSDSUtoSDMU | 155 | 137 diffs |
| 10bf2180 | TupChangeSDSULeafToBLT | 176 | 25 diffs |
| 10bf2230 | TupChangeLeafType | 96 | MATCH |
| 10bf2290 | TupMakeCondSetterList | 29 | 87 diffs |
| 10bf22b0 | TupCopyCondSetterList | 157 | MATCH |
| 10bf2350 | TupMakeCaseListNext | 99 | 107 diffs |
| 10bf23c0 | TupInsertBeforeSrc | 71 | 6 diffs |
| 10bf2410 | TupReverseList | 19 | MATCH |
| 10bf2430 | TupAppendSrc | 182 | 170 diffs |
| 10bf24f0 | TupPrependSrc | 112 | 78 diffs |
| 10bf2560 | TupAppendDst | 189 | 184 diffs |
| 10bf2620 | TupPrependDst | 119 | 83 diffs |
| 10bf26a0 | TupAppendTmpregDst | 73 | 72 diffs |
| 10bf26f0 | TupAppendMemRefReg | 107 | 74 diffs |
| 10bf2760 | TupAppendSrcMemRefRegs | 41 | 47 diffs |
| 10bf2790 | TupAppendSrcInstrMemRefRegs | 141 | 331 diffs |
| 10bf2820 | TupAppendSrcSymSet | 273 | 242 diffs |
| 10bf2940 | TupAppendDstSymSet | 273 | 242 diffs |
| 10bf2a60 | TupDetachInstrMemRefRegs | 104 | MATCH |
| 10bf2ad0 | TupAttachInstrMemRefRegs | 95 | MATCH |
| 10bf2b30 | TupQueryLeafLocation | 54 | MATCH |
| 10bf2b70 | TupRemoveMemRefRegs | 87 | 80 diffs |
| 10bf2bd0 | TupRemoveSrc | 81 | 169 diffs |
| 10bf2c30 | TupRemoveDst | 74 | 128 diffs |
| 10bf2c80 | TupAddToBranchList | 68 | 107 diffs |
| 10bf2cd0 | TupRemoveFromBranchList | 87 | 93 diffs |
| 10bf2d30 | TupRemoveFromCondSetterList | 52 | 16 diffs |
| 10bf2d70 | TupFindMemRef | 97 | MATCH |
| 10bf2de0 | TupReplaceDstMemOpt | 94 | 86 diffs |
| 10bf2e40 | TupReplaceDst | 138 | 128 diffs |
| 10bf2ed0 | TupReplaceDstVolatile | 223 | 441 diffs |
| 10bf2fb0 | TupReplaceTmpRegDst | 146 | 146 diffs |
| 10bf3050 | TupReplaceSrcMemOpt | 106 | 49 diffs |
| 10bf30c0 | TupReplaceSrc | 213 | 134 diffs |
| 10bf31a0 | TupReplaceSrcVolatile | 98 | 131 diffs |
| 10bf3210 | TupReplaceBranchTarget | 113 | 110 diffs |
| 10bf3290 | TupReplaceSwitchCaseTarget | 164 | 154 diffs |
| 10bf3340 | TupReplaceJumpTableTarget | 406 | 331 diffs |
| 10bf34e0 | TupInsertAfterLeaf | 93 | 59 diffs |
| 10bf3540 | TupMakeInstr | 93 | MATCH |
| 10bf35a0 | TupMakeInstrNoSrc | 144 | 125 diffs |
| 10bf3630 | TupMakeUnaryNoDst | 151 | 132 diffs |
| 10bf36d0 | TupVolatilize | 319 | 366 diffs |
| 10bf3810 | TupMakeUnary | 174 | 162 diffs |
| 10bf38c0 | TupMakeMbUnary | 204 | 184 diffs |
| 10bf3990 | TupChangeMbOpToOp | 87 | 75 diffs |
| 10bf39f0 | TupMakeBinary | 235 | 213 diffs |
| 10bf3ae0 | TupMakeTernary | 282 | 242 diffs |
| 10bf3c00 | TupMakeMultiSrc | 250 | 177 diffs |
| 10bf3d00 | TupMakeQuestion | 288 | 257 diffs |
| 10bf3e20 | TupSameArgsInCallSignature | 57 | MATCH |
| 10bf3e60 | TupLookUpCallSignature | 131 | 71 diffs |
| 10bf3ef0 | TupEnterCallSignature | 182 | 88 diffs |
| 10bf3fb0 | TupGetCallSignature | 990 | 934 diffs |
| 10bf4390 | TupGetCallDescr | 28 | MATCH |
| 10bf43b0 | TupMakeCall | 200 | 161 diffs |
| 10bf4480 | TupChangeToCall | 398 | 366 diffs |
| 10bf4610 | TupMakeReturn | 193 | 119 diffs |
| 10bf46e0 | TupMakeIntrinsic | 362 | 317 diffs |
| 10bf4850 | TupMakeBranch | 294 | 277 diffs |
| 10bf4980 | TupMakeSwitch | 169 | 132 diffs |
| 10bf4a30 | TupMakeTupList | 43 | MATCH |
| 10bf4a60 | TupMakeTupListFromStream | 93 | 73 diffs |
| 10bf4ac0 | TupInlineTupList | 80 | 76 diffs |
| 10bf4b10 | TupMakeExcept | 43 | MATCH |
| 10bf4b40 | TupMakeProbe | 74 | MATCH |
| 10bf4b90 | TupMakeBlock | 23 | MATCH |
| 10bf4bb0 | TupMakeLabel | 29 | MATCH |
| 10bf4bd0 | TupFindOrMakeAnAdjacentLabel | 85 | 83 diffs |
| 10bf4c30 | TupIsAnnotation | 55 | 52 diffs |
| 10bf4c70 | TupTransferAnnotationsInRange | 122 | 82 diffs |
| 10bf4cf0 | TupMakeExit | 39 | 32 diffs |
| 10bf4d20 | TupMakePragma | 27 | 25 diffs |
| 10bf4d40 | TupMakePhysReg | 48 | MATCH |
| 10bf4d70 | TupMakePhysRegTmpReg | 56 | 45 diffs |
| 10bf4db0 | TupMakeTmpReg | 40 | 36 diffs |
| 10bf4de0 | TupMakeTmpVar | 37 | 34 diffs |
| 10bf4e10 | TupMakeBLT | 44 | 40 diffs |
| 10bf4e40 | TupMakeUserVar | 50 | 43 diffs |
| 10bf4e80 | TupMakeUserAddr | 209 | 125 diffs |
| 10bf4f60 | TupMakeTmpUnary | 82 | 80 diffs |
| 10bf4fc0 | TupMakeTmpMbUnary | 145 | 90 diffs |
| 10bf5060 | TupMakeTmpBinary | 85 | 80 diffs |
| 10bf50c0 | TupMakeTmpQuestion | 92 | 90 diffs |
| 10bf5120 | TupMakeTmpCompare | 129 | 127 diffs |
| 10bf51b0 | TupMakeTmpCall | 87 | 86 diffs |
| 10bf5210 | TupMakeTmpIntrinsic | 94 | 93 diffs |
| 10bf5270 | TupMakeBLTUnary | 77 | 69 diffs |
| 10bf52c0 | TupFindNextBB | 27 | MATCH |
| 10bf52e0 | TupFindNextInstrBB | 35 | MATCH |
| 10bf5310 | TupFindBlock | 19 | MATCH |
| 10bf5330 | TupFindPrevInstrBB | 36 | MATCH |
| 10bf5360 | TupFindNextInstr | 22 | MATCH |
| 10bf5380 | TupFindPrevInstr | 31 | MATCH |
| 10bf53a0 | TupFindPrevLabelOrInstrBB | 44 | MATCH |
| 10bf53d0 | TupFindPrevLabelOrInstr | 36 | MATCH |
| 10bf5400 | TupFindNextLabelOrInstrBB | 35 | MATCH |
| 10bf5430 | TupFindNextLabelOrInstr | 35 | MATCH |
| 10bf5460 | TupFindPrevLineOffset | 135 | 86 diffs |
| 10bf54f0 | TupMakeHshSym | 45 | 28 diffs |
| 10bf5520 | TupMakeHshBinary | 93 | 74 diffs |
| 10bf5580 | TupQuerySideEffectDst | 34 | 32 diffs |
| 10bf55b0 | TupQuerySideEffectForDeadStore | 118 | 106 diffs |
| 10bf5630 | TupQuerySideEffectHelper | 480 | 348 diffs |
| 10bf5810 | TupCallSideEffectCardinality | 301 | 257 diffs |
| 10bf5940 | TupQueryCallSideEffect | 216 | 168 diffs |
| 10bf5a20 | TupQueryCallSsrSideEffect | 290 | 224 diffs |
| 10bf5b50 | TupCallReferenceTooBigPasIndex | 57 | 2 diffs |
| 10bf5b90 | TupCallHasIEEE | 103 | 93 diffs |
| 10bf5c00 | TupQuerySideEffectInTree | 128 | 41 diffs |
| 10bf5c80 | TupGetFeSym | 131 | 68 diffs |
| 10bf5d10 | TupGetCallFeSym | 51 | MATCH |
| 10bf5d50 | TupFindReg | 23 | MATCH |
| 10bf5d70 | TupFindSrcRegInterf | 140 | 135 diffs |
| 10bf5e00 | TupFindDstRegInterf | 90 | 70 diffs |
| 10bf5e60 | TupFindSrcSym | 77 | MATCH |
| 10bf5eb0 | TupFindDstSym | 77 | MATCH |
| 10bf5f00 | TupFindUseCallOrIntrinsic | 52 | 2 diffs |
| 10bf5f40 | TupFindUseSym | 136 | MATCH |
| 10bf5fd0 | TupFindNextBLTUse | 160 | 8 diffs |
| 10bf6070 | TupFindFirstBLTDef | 105 | 79 diffs |
| 10bf60e0 | TupFindDefSym | 63 | MATCH |
| 10bf6120 | TupFindDefSymBBLimited | 78 | MATCH |
| 10bf6170 | TupFindProperDefSymBBLimited | 109 | 2 diffs |
| 10bf61e0 | TupFindNextUseBB | 55 | MATCH |
| 10bf6220 | TupFindRegUseBB | 121 | 128 diffs |
| 10bf62a0 | TupFindRegDefBB | 117 | 21 diffs |
| 10bf6320 | TupFindRegDefExtendedBB | 175 | 21 diffs |
| 10bf63d0 | TupListUsesRegInternal | 240 | 220 diffs |
| 10bf64c0 | TupIsOpcodeSignSensitive | 84 | MATCH |
| 10bf6520 | TupIsOpcodeAssertion | 20 | 20 diffs |
| 10bf6540 | TupTransferSrcs | 46 | MATCH |
| 10bf6570 | TupTransferSymsets | 152 | 53 diffs |
| 10bf6610 | TupIsOpcodeUnary | 143 | MATCH |
| 10bf66a0 | TupIsBinary | 68 | MATCH |
| 10bf66f0 | TupIsOpcodeCommutative | 60 | MATCH |
| 10bf6730 | TupIsCommutative | 64 | MATCH |
| 10bf6770 | TupIsShiftOp | 40 | 41 diffs |
| 10bf67a0 | TupCmpInstrs | 1404 | 1206 diffs |
| 10bf6d20 | TupCmpLeafs | 584 | 519 diffs |
| 10bf6f70 | TupCmpMemRefFields | 112 | MATCH |
| 10bf6fe0 | TupAreSameFinalLeaf | 332 | 261 diffs |
| 10bf7130 | TupSkipPas | 27 | MATCH |
| 10bf7150 | TupLeafListsAreEquivalent | 108 | 9 diffs |
| 10bf71c0 | TupIsStatementRoot | 80 | MATCH |
| 10bf7210 | TupFixIval | 91 | 40 diffs |
| 10bf7270 | TupMinValForType | 43 | MATCH |
| 10bf72a0 | TupCmpIval | 68 | 17 diffs |
| 10bf72f0 | TupNumberTuplesInRange | 63 | 57 diffs |
| 10bf7330 | TupSetInstrBlock | 45 | 39 diffs |
| 10bf7360 | TupInvertCBranch | 24 | 14 diffs |
| 10bf7380 | TupInvertCBranchCondCode | 140 | 29 diffs |
| 10bf7410 | TupReverseCBranch | 115 | 24 diffs |
| 10bf7490 | TupHasFallThrough | 94 | 19 diffs |
| 10bf74f0 | TupCanonicalizeTupList | 690 | 618 diffs |
| 10bf77b0 | TupUncanonicalizeTupList | 171 | 104 diffs |
| 10bf7860 | TupHasStackSymRef | 71 | MATCH |
| 10bf78b0 | TupGetRegion | 93 | MATCH |
| 10bf7910 | TupHasBranchLabel | 33 | MATCH |
