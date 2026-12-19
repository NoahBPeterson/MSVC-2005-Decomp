# optimize.obj (src/c2/optimize.c)

First draft of c2.dll's expression-tree optimizer (MSVC 14.00.50727.762, LTCG), 73 functions, 33739 bytes.
All 73 functions are written and compile; none is byte-identical yet (0 MATCH). Hidden register arguments were
recovered from the disassembly; spots that were guessed are marked `[unverified]` in the source.

Build/check command:

    python3 tools/ltcg.py c2.dll src/c2/optimize.c src/c2/bitvect.c --all-internal

Known weak spots (first draft):
- OptRebuildTuples (812 vs 341 insns), OptDoubleConstMakeSingle, OptApplyIntArith, OptApplyFloatArith, OptAdjustLongVal are
  simplified versions of the original: the call-argument reversal, the n-ary chain and the float helpers are approximations.
- Float constants (10-byte long doubles) are folded as doubles (OptFcGet/OptFcSet); c2 calls its _flt_fn_tab/_FMdiv helpers.
- Local helpers not in the original (inlined or invented): OptFconstEq/IsZero/IsOne/Invert, OptFcGet/OptFcSet,
  OptReverseCallArgs, OptRebuildOperand, OptInsertBeforeCur, OptConstCvt.
- OptFuncExpr is declared `(int pass, FUNC* f)` (14.00: pass in eax, f on the stack; 15.00 has FUNC* first).
- OptTupMakeTmpUnary is declared with its 3 real arguments (the 15.00 name has two more).

| VA | function | bytes | status |
|---|---|---|---|
| 10baf600 | OptFuncExpr | 209 | diff (260 diff  aligned 203) |
| 10baf6e0 | OptInstrExpr | 104 | diff (77 diff  aligned 71) |
| 10baf750 | OptExpr | 246 | diff (217 diff  aligned 278) |
| 10baf850 | OptTreeToTuples | 92 | diff (82 diff  aligned 76) |
| 10baf8b0 | OptExpr2 | 360 | diff (290 diff  aligned 230) |
| 10bafa20 | OptFindPureExpr | 230 | diff (63 diff  aligned 32) |
| 10bafb10 | OptZapDummyAssign | 459 | diff (512 diff  aligned 420) |
| 10bafce0 | OptEndOfPureExpr | 417 | diff (355 diff  aligned 98) |
| 10bafe90 | OptPureExpr | 675 | diff (553 diff  aligned 543) |
| 10bb0140 | OptBuildTree | 436 | diff (482 diff  aligned 443) |
| 10bb0300 | OptTdCanonTree | 770 | diff (612 diff  aligned 431) |
| 10bb0610 | OptPushShortConvert | 955 | diff (873 diff  aligned 878) |
| 10bb09d0 | OptPushLengthConvert | 462 | diff (323 diff  aligned 428) |
| 10bb0ba0 | OptPushShortConvertWayDown | 67 | diff (80 diff  aligned 15) |
| 10bb0bf0 | OptDistrib | 481 | diff (302 diff  aligned 269) |
| 10bb0de0 | OptIsLegalDistrib | 295 | diff (283 diff  aligned 153) |
| 10bb0f10 | OptTree | 323 | diff (307 diff  aligned 281) |
| 10bb1060 | OptPopFloatConvert | 574 | diff (591 diff  aligned 474) |
| 10bb12a0 | OptDoubleConstMakeSingle | 210 | diff (192 diff  aligned 167) |
| 10bb1380 | OptPopOpr | 59 | diff (28 diff  aligned 27) |
| 10bb13c0 | OptRemoveCvt | 81 | diff (35 diff  aligned 5) |
| 10bb1420 | OptRetypeOp | 31 | diff (30 diff  aligned 32) |
| 10bb1440 | OptPopParenConvert | 93 | diff (7 diff  aligned 4) |
| 10bb14a0 | OptPopLengthConvert | 701 | diff (637 diff  aligned 832) |
| 10bb1760 | OptTryBinPopCvt | 572 | diff (547 diff  aligned 700) |
| 10bb19a0 | OptPopCvt | 262 | diff (289 diff  aligned 204) |
| 10bb1ab0 | OptCleanupHelper | 363 | diff (536 diff  aligned 481) |
| 10bb1c20 | OptFoldConvert | 379 | diff (368 diff  aligned 548) |
| 10bb1da0 | OptLengthenShorten | 202 | diff (257 diff  aligned 192) |
| 10bb1e70 | OptPopShortenConvert | 683 | diff (596 diff  aligned 680) |
| 10bb2120 | OptFixup | 170 | diff (126 diff  aligned 109) |
| 10bb21d0 | OptModifyAddr | 571 | diff (527 diff  aligned 664) |
| 10bb2410 | OptIsDataRef | 42 | diff (34 diff  aligned 14) |
| 10bb2440 | OptShiftRightByOffset | 236 | diff (101 diff  aligned 45) |
| 10bb2530 | OptExtractUnsigned | 112 | diff (107 diff  aligned 44) |
| 10bb25a0 | OptBitfieldStores | 1100 | diff (1045 diff  aligned 992) |
| 10bb29f0 | OptPeeps | 6151 | diff (5352 diff  aligned 8051) |
| 10bb4200 | OptFinalPeeps | 939 | diff (902 diff  aligned 1374) |
| 10bb45b0 | OptTryNeg | 917 | diff (828 diff  aligned 1102) |
| 10bb4950 | OptShlToMul | 120 | diff (132 diff  aligned 74) |
| 10bb49d0 | OptFoldShifts | 815 | diff (1069 diff  aligned 988) |
| 10bb4d00 | OptPushCstMask | 948 | diff (819 diff  aligned 1039) |
| 10bb50c0 | OptLog2 | 43 | diff (58 diff  aligned 45) |
| 10bb50f0 | OptAndMask | 185 | diff (178 diff  aligned 263) |
| 10bb51b0 | OptConstFold | 708 | diff (631 diff  aligned 593) |
| 10bb5480 | OptApplyIntArith | 687 | diff (577 diff  aligned 848) |
| 10bb5730 | OptApplyFloatArith | 651 | diff (557 diff  aligned 720) |
| 10bb59c0 | OptRebuildTuples | 2540 | diff (2497 diff  aligned 2401) |
| 10bb63b0 | OptRebuildSrc | 221 | diff (219 diff  aligned 61) |
| 10bb6490 | OptCmpHashVal | 23 | diff (12 diff  aligned 11) |
| 10bb64b0 | OptLeftWeightTree | 448 | diff (21 diff  aligned 28) |
| 10bb6670 | OptNodeComplexity | 166 | diff (122 diff  aligned 54) |
| 10bb6720 | OptHashNode | 450 | diff (369 diff  aligned 479) |
| 10bb68f0 | OptInsertUnary | 98 | diff (167 diff  aligned 119) |
| 10bb6960 | OptInsertConvert | 116 | diff (164 diff  aligned 161) |
| 10bb69e0 | OptTupMakeTmpUnary | 82 | diff (58 diff  aligned 66) |
| 10bb6a40 | OptLiftSrc | 73 | diff (1 diff  aligned 3) |
| 10bb6a90 | OptHoistOutSideEffect | 423 | diff (411 diff  aligned 439) |
| 10bb6c40 | OptIsPureTree | 222 | diff (191 diff  aligned 14) |
| 10bb6d20 | OptDupPureTree | 47 | diff (45 diff  aligned 30) |
| 10bb6d50 | OptRenameTmpRegs | 153 | diff (150 diff  aligned 212) |
| 10bb6df0 | OptRenameLeafTmpRegs | 268 | diff (266 diff  aligned 94) |
| 10bb6f00 | OptIdentityCst | 369 | diff (267 diff  aligned 387) |
| 10bb7080 | OptDegenerateCst | 110 | diff (115 diff  aligned 46) |
| 10bb70f0 | OptHasConst | 26 | diff (5 diff  aligned 4) |
| 10bb7110 | OptIsPositive | 205 | diff (244 diff  aligned 340) |
| 10bb71e0 | OptAdjustLongVal | 86 | diff (85 diff  aligned 83) |
| 10bb7240 | OptAreEqualTrees | 33 | diff (32 diff  aligned 27) |
| 10bb7270 | OptSimpleQopPeeps | 265 | diff (283 diff  aligned 354) |
| 10bb7380 | OptSingleBitQop | 940 | diff (941 diff  aligned 984) |
| 10bb7730 | OptRotatePeep | 1127 | diff (1063 diff  aligned 1421) |
| 10bb7ba0 | OptChangeSrcType | 22 | diff (22 diff  aligned 23) |
| 10bb7bc0 | OptChangeDstType | 40 | diff (40 diff  aligned 16) |
