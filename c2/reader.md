# reader.obj (src/c2/reader.c): first draft

c2.dll reader.obj, 80 functions / 60,509 bytes. FIRST DRAFT: all 80 functions written and compiling, 1 MATCH (RdrCallHasMbArg).

Build / score:

    python3 tools/ltcg.py c2.dll src/c2/reader.c src/c2/bitvect.c --all-internal

Written from the Ghidra decompilation (Tup* allocation / free-list code that LTCG inlined is folded back into TupAlloc, TupMakeIntConst,
TupMakeTmpVar, ... calls). Local declarations (TUPSTACK, NODE, SCOPEMAP, reader globals, prototypes of other modules) are in the block at the top
of reader.c headed "local declarations: to merge into the shared headers". `RdrTupStackPopFree*` and `RdrNewLabelTuple` are not original functions
(inlined idioms). Branch targets of RdrInlineMemcmpFastIntrinsic and the jump-table mappings of RdrCompareOps / RdrBinaryOps / RdrOpEqs are inferred.

## Per-function status (aligned = bytes still different per tools/ltcg.py)

| VA | function | status | aligned |
|---|---|---|---|
| 10bcb360 | RdrReadProc | diff | 924 |
| 10bcb910 | RdrGenerateThunk | diff | 153 |
| 10bcb9a0 | RdrAddVolatileAssignment | diff | 308 |
| 10bcbad0 | RdrInlineMemcmpFastIntrinsic | diff | 5595 |
| 10bccd00 | RdrFinalCleanup | diff | 5463 |
| 10bce230 | RdrReadProcEnd | diff | 145 |
| 10bce2a0 | RdrGetTuples | diff | 8820 |
| 10bd0030 | RdrOpName | diff | 302 |
| 10bd01f0 | RdrEmitPostList | diff | 638 |
| 10bd05b0 | RdrGetEntrySymbol | diff | 7 |
| 10bd0630 | RdrEntry | diff | 1341 |
| 10bd0b00 | RdrReturn | diff | 982 |
| 10bd0dd0 | RdrOpPushState | diff | 863 |
| 10bd1150 | RdrPragma | diff | 1258 |
| 10bd1540 | RdrOpIndex | diff | 322 |
| 10bd16b0 | RdrOpField | diff | 966 |
| 10bd1990 | RdrCompareOps | diff | 375 |
| 10bd1b10 | RdrBinaryOps | diff | 239 |
| 10bd1c10 | RdrBinaryOp | diff | 1385 |
| 10bd21c0 | RdrCheckBasedComp | diff | 134 |
| 10bd2250 | RdrUnaryOp | diff | 229 |
| 10bd2300 | RdrOpEqs | diff | 239 |
| 10bd2400 | RdrOpEq | diff | 256 |
| 10bd2530 | RdrAssign | diff | 648 |
| 10bd2850 | RdrFixVolatileStore | diff | 130 |
| 10bd28f0 | RdrProcessPushState | diff | 147 |
| 10bd2990 | RdrHoistMbAssign | diff | 217 |
| 10bd2ab0 | RdrExtract | diff (approximate) | 594 |
| 10bd2da0 | RdrUnextract | diff | 349 |
| 10bd3050 | RdrFunction | diff (approximate: written from the disassembly; setjmp / thunk / aggregate-return branches condensed) | 6776 |
| 10bd4830 | RdrGetUnextractType | diff | 8 |
| 10bd48d0 | RdrFixLdObjArgs | diff | 219 |
| 10bd49e0 | RdrFindDefSymFromTheInstr | diff | 23 |
| 10bd4a10 | RdrProcessMbArg | diff (approximate: second half condensed) | 1396 |
| 10bd4fa0 | RdrGetCallsiteToken | diff | 25 |
| 10bd5030 | RdrRevArgs | diff | 136 |
| 10bd50a0 | RdrArgument | diff | 2193 |
| 10bd5730 | RdrCallHasMbArg | MATCH |  |
| 10bd57b0 | RdrEndOfExpr | diff | 413 |
| 10bd5a00 | RdrQOpArmShouldBeNull | diff | 45 |
| 10bd5aa0 | RdrOverflowcheck | diff | 881 |
| 10bd5e30 | RdrQuestionOp | diff (approximate: general (branching) form partly condensed) | 2857 |
| 10bd6a20 | RdrUnsafeQuestionArm | diff | 23 |
| 10bd6a70 | RdrUnsafeQuestionArm1 | diff | 122 |
| 10bd6b00 | RdrOpThunkX | diff (approximate: kinds 4/6 and 3/5 condensed) | 1980 |
| 10bd73a0 | RdrPopArgSrc | diff | 5 |
| 10bd7420 | RdrShortCircuit | diff | 832 |
| 10bd7650 | RdrBitAccess | diff (approximate (bit position / size of the pending field are read from the deferred list)) | 445 |
| 10bd7880 | RdrBitAssign | diff (approximate) | 839 |
| 10bd7bf0 | RdrMemcpy | diff (approximate) | 980 |
| 10bd8030 | RdrTopStackHoistCalls | diff | 118 |
| 10bd80f0 | RdrTLSAccess | diff | 346 |
| 10bd82a0 | RdrGetCondCode | diff | 563 |
| 10bd8530 | RdrRegenTupVal | diff | 566 |
| 10bd8780 | type_aryth | diff | 291 |
| 10bd88b0 | RdrTopStackCvts | diff | 117 |
| 10bd8970 | RdrAddCvts | diff | 1377 |
| 10bd8fe0 | RdrRemoveBaseComp | diff | 92 |
| 10bd90a0 | RdrCheckLongAddrAux | diff | 81 |
| 10bd9140 | const_cvt | diff (approximate: _FM* calls declared locally) | 634 |
| 10bd9410 | RdrNewTupStack | diff | 74 |
| 10bd9470 | RdrTupStackPush | diff | 139 |
| 10bd94c0 | RdrTupStackPop | diff | 5 |
| 10bd9510 | RdrTopStackMerge | diff | 269 |
| 10bd9620 | RdrTopStackDst | diff | 295 |
| 10bd9830 | RdrTupStackGen | diff | 84 |
| 10bd98b0 | RdrInsertPrelist | diff | 219 |
| 10bd9970 | RdrMergePrelists | diff | 127 |
| 10bd99d0 | RdrAppendPostList | diff | 124 |
| 10bd9a30 | RdrHoistTupStack | diff | 272 |
| 10bd9b30 | RdrPreHoistTuples | diff | 134 |
| 10bd9b80 | RdrFreePreList | diff | 7 |
| 10bd9bf0 | RdrFreePostList | diff | 7 |
| 10bd9c60 | RdrStrParam | diff (approximate) | 293 |
| 10bd9dc0 | RdrSetLocBlk | diff | 78 |
| 10bd9e10 | RdrAppendTuple | diff | 39 |
| 10bd9e40 | RdrCmpToSub | diff (approximate) | 319 |
| 10bda060 | RdrFixupBrokenMbarg | diff | 84 |
| 10bda130 | RdrFixupBrokenMballo | diff | 153 |
| 10bda1a0 | RdrIsFiberSafeCall | diff | 60 |

## Not written

none.

## Second pass notes (RdrExtract .. RdrCmpToSub, 35 functions)

Written from the Ghidra decompilation; RdrFunction and RdrOpThunkX (jump tables Ghidra could not recover) from the
disassembly. Their rarely taken branches (setjmp detection, thunk this-adjust arithmetic, aggregate-return paths,
the second half of RdrProcessMbArg, the else-arm relinking of RdrQuestionOp) are condensed or approximated and marked in
the code. The inlined `*piVar = t; link tail` idiom is RdrAppendTuple, the stack-top swap is RdrSwapTop2Inl (not original).
Types for the new locals/globals/other-module prototypes are in the block "declarations added by the second pass" at the
top of reader.c; `_FMrt_*_` / `_FMputrt_` are stand-in declarations of fmath.obj functions (real ones use REALT). RdrFunction is
declared with 6 argument words (14.00: 24 bytes); the 7th of 15.00 is dropped.
