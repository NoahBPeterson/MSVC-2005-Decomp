# lur.obj (c2.dll 14.00.50727.762) -> src/c2/lur.c

First draft of the loop unroller (0x10b8d670..0x10b97d9f, 141 functions, 41,822 bytes). All 141 are written and compile; 11 MATCH in the standalone link.

## Build

    python3 tools/ltcg.py c2.dll src/c2/lur.c src/c2/bitvect.c --all-internal

## Notes

- Second half (DisamMultiplierResolution .. LurCollectModified) written from Ghidra plus disassembly for register arguments. Approximate: LurGuardAndPeel/LurUnrollModuloDoLoop (PAS renumbering, the LurPeelBody t argument), LurUnrollWhileLoop (goto target, secondary IV signs), LurClassifyLinearCycle (trip-count arithmetic). LurPushBMoveCandidate takes (instr, blk); c2sigs showed a third argument that the body does not use. LurQuirkVarLeaf: SYM leaves always pass in LurAdmissibleConstIvInc, LurGatherCycle, LurTmpRestrictToSi32 (checked in the disassembly).

- No shared header was edited: new types (LUR, CONS_CELL, LURRED, PTERM...), globals and prototypes are in the block "local declarations: to merge into the shared headers" at the top of lur.c, each tagged with its header. LOOP.f40/f44/f48 are the LUR record, secondary IV list and loop-limit leaf (LOOP_LUR / LOOP_SECIV / LOOP_LIMIT).
- Ghidra loses register arguments of this module's custom conventions; argument order follows tools/c2sigs.py and call sites, so some roles are inferred.
- Approximate bodies: LurTransformDoLoopWithOneIfIteration, LurProcessIndirInterf, LurDeriveReduction, LurCalculateFinalValues, LurInsertTripCountCode, LurDetermineReductionUnrollAmount, LurLinearStrideOverhead, LurInitialReductionCode.

## Functions

| VA | size | function | status |
|---|---|---|---|
| 10b8d670 | 215 | LurUnroll | diff (140 diff aligned 106) |
| 10b8d750 | 935 | LurEndUnroll | diff (583 diff aligned 539) |
| 10b8db00 | 125 | LurWorthIt | MATCH |
| 10b8db80 | 49 | LurClearVisited | MATCH |
| 10b8dbc0 | 93 | LurIntermediateInterfInfo | MATCH |
| 10b8dc20 | 47 | LurBlockMoveInit | MATCH |
| 10b8dc50 | 76 | LurNullOutIvInformation | diff (54 diff aligned 39) |
| 10b8dca0 | 226 | LurLoopTailIsTrivial | diff (148 diff aligned 130) |
| 10b8dd90 | 448 | LurLoopIsOneIfIteration | diff (434 diff aligned 310) |
| 10b8df50 | 39 | LurIsInstrInLoop | MATCH |
| 10b8df80 | 259 | LurIsDoubleIndirLoad | diff (214 diff aligned 134) |
| 10b8e090 | 545 | LurCountTuples | diff (519 diff aligned 348) |
| 10b8e2c0 | 344 | LurDetermineReductionUnrollAmount | diff (275 diff aligned 146) |
| 10b8e420 | 238 | LurPullInvariantInstr | diff (103 diff aligned 93) |
| 10b8e510 | 53 | LurContainedInNests | MATCH |
| 10b8e550 | 70 | LurContainedInLoop | diff (14 diff aligned 11) |
| 10b8e5a0 | 82 | LurInvariantDef | diff (136 diff aligned 107) |
| 10b8e600 | 125 | LurInvariantLeaf | diff (114 diff aligned 79) |
| 10b8e680 | 70 | LurDefPulled | diff (10 diff aligned 12) |
| 10b8e6d0 | 198 | LurIndirBasePulled | diff (135 diff aligned 93) |
| 10b8e7a0 | 298 | LurSsaInvariantSrc | diff (282 diff aligned 244) |
| 10b8e8d0 | 298 | LurSearchUse | diff (292 diff aligned 176) |
| 10b8ea00 | 550 | LurDominatingCycle | diff (525 diff aligned 649) |
| 10b8ec30 | 201 | SsaInvariantDst | diff (148 diff aligned 69) |
| 10b8ed00 | 117 | LurFindSdsuUseInstr | MATCH |
| 10b8ed80 | 129 | LurWorthMoving | diff (3 diff aligned 7) |
| 10b8ee10 | 501 | LurOptimizeBlock | diff (456 diff aligned 274) |
| 10b8f010 | 157 | LurInvariantTree | diff (152 diff aligned 59) |
| 10b8f0b0 | 160 | LurChangeToTempVar | diff (141 diff aligned 199) |
| 10b8f150 | 309 | LurPreprocessFor | diff (285 diff aligned 91) |
| 10b8f290 | 95 | LurPreProcessDoWhile | diff (40 diff aligned 74) |
| 10b8f2f0 | 97 | LurFindInsertionPoint | diff (25 diff aligned 26) |
| 10b8f360 | 396 | LurSimplePreprocessDo | diff (355 diff aligned 435) |
| 10b8f4f0 | 235 | LurClassifyDo | diff (202 diff aligned 177) |
| 10b8f5e0 | 164 | LurClassifyWhile | diff (2 diff aligned 8) |
| 10b8f690 | 198 | LurClassifyDoWhile | diff (83 diff aligned 100) |
| 10b8f760 | 234 | LurClassifyReduction | diff (86 diff aligned 30) |
| 10b8f850 | 596 | LurClassifyNests | diff (505 diff aligned 328) |
| 10b8fab0 | 117 | LurObtainSecondaryIvs | diff (129 diff aligned 59) |
| 10b8fb30 | 421 | LurStridePostDominatesFullAnalysis | diff (394 diff aligned 588) |
| 10b8fce0 | 410 | LurStrideDominates | diff (382 diff aligned 518) |
| 10b8fe80 | 545 | LurClassifySecondaryLinearCycle | diff (494 diff aligned 318) |
| 10b900b0 | 109 | LurCacheUnrollInfo | diff (9 diff aligned 6) |
| 10b90120 | 84 | LurSecondaryIvPositions | diff (73 diff aligned 42) |
| 10b90180 | 128 | LurReductionOnlyInStride | diff (1 diff aligned 7) |
| 10b90200 | 839 | LurDeriveReduction | diff (809 diff aligned 1034) |
| 10b90550 | 196 | LurReductionsPresent | diff (171 diff aligned 128) |
| 10b90620 | 48 | LurNothingToRename | diff (37 diff aligned 8) |
| 10b90650 | 243 | LurClassifyLoop | diff (96 diff aligned 7) |
| 10b90750 | 170 | LurUnrollNests | diff (97 diff aligned 129) |
| 10b90800 | 160 | LurFixedTripCount | diff (151 diff aligned 117) |
| 10b908a0 | 74 | LurMultiExitSingleTarget | diff (43 diff aligned 37) |
| 10b908f0 | 254 | LurUnrollDoWhileLoop | diff (232 diff aligned 181) |
| 10b909f0 | 98 | LurUnrollReduction | diff (93 diff aligned 87) |
| 10b90a60 | 983 | LurTransformDoLoopWithOneIfIteration | diff (974 diff aligned 935) |
| 10b90e40 | 208 | LurUnrollLoop | diff (136 diff aligned 136) |
| 10b90f10 | 121 | LurPogoBasedTripCount | diff (77 diff aligned 69) |
| 10b90f90 | 252 | LurCheapDivision | diff (237 diff aligned 196) |
| 10b91090 | 200 | LurAdmissibleTuple | diff (194 diff aligned 16) |
| 10b91160 | 675 | LurDetermineDoUnrollAmount | diff (690 diff aligned 474) |
| 10b91410 | 381 | LurDetermineWhileUnrollAmount | diff (356 diff aligned 266) |
| 10b91590 | 109 | LurCompletelyUnroll | diff (107 diff aligned 60) |
| 10b91600 | 178 | LurCreatePeelGuard | diff (164 diff aligned 67) |
| 10b916c0 | 77 | LurEarlyExit | diff (9 diff aligned 18) |
| 10b91710 | 775 | LurGenFinalValueCode | diff (719 diff aligned 750) |
| 10b91a20 | 40 | LurMultipleExits | MATCH |
| 10b91a50 | 218 | LurDeriveExitLabel | diff (173 diff aligned 217) |
| 10b91b30 | 128 | LurPeelBody | diff (98 diff aligned 34) |
| 10b91bb0 | 156 | LurNewBlock | diff (153 diff aligned 44) |
| 10b91c50 | 229 | LurGenBinary | diff (225 diff aligned 343) |
| 10b91d40 | 582 | LurInsertTripCountCode | diff (1038 diff aligned 1280) |
| 10b91f90 | 89 | LurPeelLoop | diff (70 diff aligned 65) |
| 10b91ff0 | 354 | LurInsertIntermediateIv | diff (455 diff aligned 453) |
| 10b92160 | 356 | LurRenameInstr | diff (331 diff aligned 299) |
| 10b922d0 | 215 | LurRemoveIvStride | diff (168 diff aligned 147) |
| 10b923b0 | 219 | LurRenameIvs | diff (217 diff aligned 239) |
| 10b92490 | 1272 | LurCalculateFinalValues | diff (1968 diff aligned 2930) |
| 10b92990 | 511 | LurCompletelyUnrollLoop | diff (611 diff aligned 647) |
| 10b92b90 | 187 | LurGenUpperCheck | diff (176 diff aligned 155) |
| 10b92c50 | 436 | LurRestoreIvStrides | diff (378 diff aligned 288) |
| 10b92e10 | 816 | LurGenerateNewStrideCode | diff (752 diff aligned 1010) |
| 10b93140 | 124 | DisamFinalValue | diff (69 diff aligned 56) |
| 10b931c0 | 152 | DisamParseTerminal | diff (67 diff aligned 100) |
| 10b93260 | 129 | DisamMultiplierResolution | diff (70 diff aligned 96) |
| 10b932f0 | 166 | DisamParseMultTerms | diff (270 diff aligned 303) |
| 10b933a0 | 180 | DisamParseMultiply | diff (164 diff aligned 156) |
| 10b93460 | 457 | DisamParseExpr | diff (363 diff aligned 424) |
| 10b93630 | 115 | DisamLinearizedLevelZero | diff (55 diff aligned 54) |
| 10b936b0 | 130 | LurHasUnknownLeaf | diff (4 diff aligned 4) |
| 10b93740 | 694 | LurProcessIndirInterf | diff (683 diff aligned 614) |
| 10b93a00 | 73 | LurIsUnrenamableIV | MATCH |
| 10b93a50 | 141 | LurModifyInterf | diff (110 diff aligned 151) |
| 10b93ae0 | 544 | LurInitialModuloReductionCode | diff (494 diff aligned 523) |
| 10b93d00 | 1164 | LurGuardAndPeel | diff (954 diff aligned 1481) |
| 10b94190 | 168 | LurRenameResetReductionRenaming | diff (143 diff aligned 168) |
| 10b94240 | 968 | LurUnrollModuloDoLoop | diff (810 diff aligned 1084) |
| 10b94610 | 97 | LurLinearStrideOverhead | diff (115 diff aligned 125) |
| 10b94680 | 84 | LurCanRemoveEntireLoop | diff (82 diff aligned 65) |
| 10b946e0 | 239 | LurRenameReductionInstrs | diff (229 diff aligned 104) |
| 10b947d0 | 118 | LurRenameReductions | diff (109 diff aligned 70) |
| 10b94850 | 493 | LurInitialReductionCode | diff (456 diff aligned 515) |
| 10b94a40 | 697 | LurFinalReductionCode | diff (643 diff aligned 739) |
| 10b94d00 | 1740 | LurUnrollDoFixedAmount | diff (1576 diff aligned 2012) |
| 10b953d0 | 266 | LurGatherLinearAddressExpression | diff (231 diff aligned 199) |
| 10b954e0 | 174 | LurIsLinearAddress | diff (153 diff aligned 175) |
| 10b95590 | 180 | LurTempDefIsMoveCandidate | diff (176 diff aligned 208) |
| 10b95650 | 378 | LurTupIsRegionConst | diff (363 diff aligned 395) |
| 10b957d0 | 43 | LurPushBMoveCandidate | diff (2 diff aligned 12) |
| 10b95800 | 243 | LurQualifyAssign | diff (284 diff aligned 157) |
| 10b95900 | 95 | LurBlockDominatesAllExits | diff (84 diff aligned 87) |
| 10b95960 | 57 | LurGenerateBlockMoves | diff (15 diff aligned 12) |
| 10b959a0 | 474 | LurBlockCandidateValid | diff (273 diff aligned 179) |
| 10b95b80 | 111 | LurPreferBlockMoveIntrinsics | diff (93 diff aligned 78) |
| 10b95bf0 | 418 | LurUnrollDoLoop | diff (349 diff aligned 271) |
| 10b95da0 | 449 | LurInvertBackEdge | diff (411 diff aligned 433) |
| 10b95f70 | 184 | LurUndoBackEdge | diff (172 diff aligned 147) |
| 10b96030 | 816 | LurWhileGenFinalValues | diff (780 diff aligned 839) |
| 10b96360 | 53 | LurLoopWithOneBackEdge | diff (15 diff aligned 20) |
| 10b963a0 | 1174 | LurUnrollWhileLoop | diff (1045 diff aligned 1542) |
| 10b96840 | 318 | LurAdmissibleConstIvInc | diff (305 diff aligned 391) |
| 10b96980 | 312 | LurCalculateConstInit | diff (280 diff aligned 252) |
| 10b96ac0 | 65 | LurDeriveInitial | diff (16 diff aligned 16) |
| 10b96b10 | 71 | LurNegate | diff (69 diff aligned 67) |
| 10b96b60 | 416 | LurDeriveStep | diff (413 diff aligned 417) |
| 10b96d00 | 81 | LurMakeConstWithType | diff (71 diff aligned 85) |
| 10b96d60 | 340 | LurDemandDrivenConstProp | diff (320 diff aligned 433) |
| 10b96ec0 | 441 | LurDeriveFinal | diff (424 diff aligned 404) |
| 10b97080 | 631 | LurTmpRestrictToSi32 | diff (617 diff aligned 634) |
| 10b97300 | 139 | LurPostIncremented | diff (100 diff aligned 49) |
| 10b97390 | 816 | LurClassifyLinearCycle | diff (783 diff aligned 714) |
| 10b976c0 | 56 | LurStillInLoop | MATCH |
| 10b97700 | 64 | LurPushInstr | MATCH |
| 10b97740 | 219 | LurGatherCycle | diff (221 diff aligned 278) |
| 10b97820 | 99 | LurTupIsLinearIv | diff (84 diff aligned 11) |
| 10b97890 | 393 | LurLinearTest | diff (384 diff aligned 309) |
| 10b97a20 | 226 | LurCanonicalBottomTested | diff (218 diff aligned 58) |
| 10b97b10 | 142 | LurDeriveTestFromSsa | diff (135 diff aligned 134) |
| 10b97ba0 | 101 | LurInvariantSrc | diff (96 diff aligned 58) |
| 10b97c10 | 138 | LurInvariantDst | diff (135 diff aligned 60) |
| 10b97ca0 | 96 | LurTupIsPrimaryOrRenamableSecondary | diff (4 diff aligned 2) |
| 10b97d00 | 235 | LurCollectModified | diff (146 diff aligned 100) |
