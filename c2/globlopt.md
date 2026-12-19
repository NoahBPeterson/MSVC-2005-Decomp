# globlopt.obj: status

`src/c2/globlopt.c` holds all 108 functions of c2.dll's globlopt.obj, in address order (0x10b39c50 to 0x10b492f2,
62,379 bytes). Despite the name, this object is the **loop optimizer** (`Lopt*`, plus `DisamRemoveConvert` and
`DisamCalcBinary`): induction variables, strength reduction, linear-function test replacement, counted loops,
block-move init, scalar replacement and address modes. `GlobalOptimize` and the `Gopt*` driver are in globopt.obj.
Its types, globals and prototypes are in the shared headers (`src/c2/c2.h`: LOOP/GLOOP fields in il.h, GOPTLIST,
INDUCT, HSHKILL and the Lopt*/Gopt*/Hsh* prototypes in opt.h); workflow in docs/c2/decomp.md.

All 108 functions compile and **9 MATCH** (626 bytes). The build output is in work/decomp/progress/globlopt.txt.

## How it was checked

```sh
python3 tools/ltcg.py c2.dll src/c2/globlopt.c --internal <all 108 decorated names>
```

Since the 2026-12-13 header merge: `python3 tools/ltcg.py c2.dll src/c2/globlopt.c src/c2/bitvect.c src/c2/misc.c
--all-internal` (12 MATCH), or `python3 tools/c2score.py` with every module linked (16 MATCH).

Every function is marked `--internal`, so LTCG picks each one's calling convention from its callers, as it did in
c2.dll. The functions that other modules call (LoptOptimizeLoop, LoptInitFunc/TermFunc, LoptGetLastBlock,
LoptIsInductionVariable, LoptIsRegionConstant, LoptBlockDominatesAllExits, LoptScratchClear,
LoptSimpleCopyPropagate, DisamCalcBinary) get a stand-in caller, `probe_globlopt`, at the end of the file. It is
not original code.

`NOINL` (`__declspec(noinline)`) is on 15 functions that c2.dll keeps out of line but our link would inline into
their single caller. It only steers the probe build.

## What blocks matches

1. **Other modules' functions inlined by LTCG.** c2.dll inlines bit-vector helpers (SbvCreate, SbvSetBit,
   SbvTestBit, SbvNextEx loops, SbvFree), tuple constructors (TupAlloc's free-list pop plus memset, TupMakeIntConst,
   TupMakeSym, TupMakeTmpReg, TupMakeHshBinary, TupMakeBlock), SymKeyToSym, GoptListAlloc, TupInsertBefore,
   TupFindBlock, log2 and others. The source writes these as calls, with a comment at each one.
   This accounts for most of the size gap: our functions total 49,434 bytes (15,850 instructions) against 61,753
   (19,718 instructions) for the functions that don't match. It can only close once those modules' sources are
   linked in the same build.
2. **Custom conventions on external callees.** SbvTestBit takes its set in eax. TupAlloc takes its kind in bl.
   TupMakeIntConst takes its type in edi. TupMakeHshBinary, TupMakeEa, TupFree, TupUnlink, SbvOr/And/Minus,
   GoptInstrDominates and GoptRehashLexicalHelper have other register layouts. In a probe these callees are
   unresolved externals, so our calls use plain `__fastcall`, and the argument setup differs around every such call.
3. **Inliner decisions differ.** Without NOINL our link inlines 5 small functions that c2.dll keeps out of line,
   plus 10 more when parts are built alone. The reason is probably (1): the callers are smaller here.
4. **Small residues seen in the near-misses.**
   - LoptGetSubsumeInfo, LoptFindIncrementAddSub and LoptGetInitInfo differ only in where `xor eax,eax` sits
     against `pop edi`. Three loop shapes and five flag sets (/Ox, /GS-, /Oy-, /Og..., /G7) don't change it.
   - LoptAddCandidate, LoptAddScratch and LoptAddDeleteList take their argument on the stack, and the original has
     an extra `push ecx` slot.
   - LoptCalcClear and LoptScratchClear get an 8-byte-aligned frame in our build.

## Per function (merged build, all internal)

| VA | function | bytes | status | ours bytes | insns orig / ours |
|---|---|---|---|---|---|
| 10b39c50 | LoptOptimizeLoop | 412 | diff 318, aligned 142 | 419 | 141 / 135 |
| 10b39df0 | LoptInitFunc | 588 | diff 456, aligned 460 | 272 | 192 / 74 |
| 10b3a040 | LoptInit | 1583 | diff 1381, aligned 1254 | 880 | 458 / 257 |
| 10b3a670 | LoptTerm | 1648 | diff 1432, aligned 1791 | 512 | 498 / 124 |
| 10b3ace0 | LoptTermFunc | 619 | diff 444, aligned 491 | 352 | 152 / 105 |
| 10b3af50 | LoptIsInductionVariable | 41 | diff 16, aligned 6 | 42 | 15 / 15 |
| 10b3af80 | LoptGetSubsumeInfo | 49 | diff 3, aligned 2 | 49 | 23 / 23 |
| 10b3afc0 | LoptIsLoopLiveOut | 143 | diff 130, aligned 215 | 96 | 62 / 42 |
| 10b3b050 | LoptIsLoopLiveIn | 34 | diff 9, aligned 6 | 35 | 11 / 11 |
| 10b3b080 | LoptIsRegionConstant | 96 | diff 79, aligned 68 | 96 | 39 / 39 |
| 10b3b0e0 | LoptRegionConstRequiresReg | 53 | diff 48, aligned 28 | 53 | 23 / 25 |
| 10b3b120 | LoptIsLengthened | 67 | MATCH |  |  |
| 10b3b170 | LoptFindNonInductionVariables | 2847 | diff 2534, aligned 3389 | 1520 | 877 / 461 |
| 10b3bc90 | LoptClearInductionVariable | 130 | diff 102, aligned 88 | 80 | 47 / 30 |
| 10b3bd20 | LoptFindInductionVariables | 1256 | diff 1006, aligned 916 | 944 | 386 / 289 |
| 10b3c210 | LoptCheckEquivClassVars | 383 | diff 347, aligned 303 | 256 | 130 / 96 |
| 10b3c390 | LoptCheckEquivClassVarsHelper | 161 | diff 113, aligned 64 | 165 | 65 / 67 |
| 10b3c440 | LoptCanonInductionVariableRef | 336 | diff 305, aligned 293 | 320 | 118 / 114 |
| 10b3c590 | LoptCanonInductionVariables | 158 | diff 94, aligned 62 | 158 | 68 / 70 |
| 10b3c630 | LoptFindSymSet | 18 | MATCH |  |  |
| 10b3c650 | LoptGetArg | 116 | diff 12, aligned 38 | 116 | 48 / 48 |
| 10b3c6d0 | LoptFindIncrementAddSub | 82 | diff 3, aligned 2 | 82 | 32 / 32 |
| 10b3c730 | LoptFindCandidates | 3399 | diff 2919, aligned 2385 | 3296 | 1051 / 1006 |
| 10b3d480 | LoptAddCandidate | 54 | diff 29, aligned 8 | 54 | 16 / 16 |
| 10b3d4c0 | LoptGetCandidate | 47 | diff 15, aligned 60 | 47 | 15 / 19 |
| 10b3d4f0 | LoptAddScratch | 54 | diff 29, aligned 8 | 54 | 16 / 16 |
| 10b3d530 | LoptAddDeleteList | 74 | diff 29, aligned 36 | 76 | 27 / 23 |
| 10b3d580 | LoptPurgeDeleteList | 418 | diff 356, aligned 339 | 240 | 159 / 88 |
| 10b3d730 | LoptMakeIVorRC | 390 | diff 316, aligned 342 | 384 | 117 / 129 |
| 10b3d8c0 | LoptGenExpression | 938 | diff 787, aligned 1160 | 942 | 317 / 313 |
| 10b3dc70 | LoptSymIsBadSRCandidateMul | 242 | diff 37, aligned 38 | 240 | 83 / 81 |
| 10b3dd70 | LoptSymHasSRBlockingHshDefs | 125 | diff 19, aligned 9 | 125 | 47 / 47 |
| 10b3ddf0 | LoptSrcIsBadSRCandidateMul | 68 | MATCH |  |  |
| 10b3de40 | LoptTranslateOpcode | 137 | MATCH |  |  |
| 10b3ded0 | LoptHasMoreUses | 98 | diff 28, aligned 4 | 98 | 45 / 45 |
| 10b3df40 | LoptDeleteExpression | 191 | diff 176, aligned 97 | 144 | 75 / 59 |
| 10b3e000 | LoptStrengthReduce | 3425 | diff 2856, aligned 3759 | 2400 | 1073 / 725 |
| 10b3ed70 | LoptIsIrregularIV | 176 | diff 38, aligned 54 | 176 | 67 / 67 |
| 10b3ee20 | LoptChangeLeafType | 496 | diff 390, aligned 347 | 352 | 159 / 117 |
| 10b3f010 | LoptFindBestIV | 83 | diff 94, aligned 54 | 94 | 39 / 46 |
| 10b3f070 | LoptFindNextIV | 867 | diff 787, aligned 524 | 874 | 274 / 275 |
| 10b3f3e0 | LoptDerivationDepth | 205 | diff 115, aligned 43 | 213 | 86 / 87 |
| 10b3f4b0 | LoptLFTRCmp | 1508 | diff 1377, aligned 1547 | 1562 | 474 / 487 |
| 10b3faa0 | LoptOverflowIV | 187 | diff 178, aligned 101 | 190 | 70 / 73 |
| 10b3fb60 | LoptGetInitValue | 108 | diff 81, aligned 44 | 108 | 38 / 37 |
| 10b3fbd0 | LoptLoopTailCompare | 115 | diff 92, aligned 71 | 122 | 48 / 49 |
| 10b3fc50 | LoptConsistentTypes | 503 | diff 377, aligned 223 | 480 | 161 / 160 |
| 10b3fe50 | LoptCalcLoopCount | 661 | diff 762, aligned 633 | 831 | 211 / 251 |
| 10b400f0 | LoptFinishLoopCount | 457 | diff 475, aligned 290 | 507 | 142 / 163 |
| 10b402c0 | LoptMakeLoopCountTemp | 481 | diff 406, aligned 417 | 272 | 165 / 94 |
| 10b404b0 | LoptConvertLoopCount | 58 | MATCH |  |  |
| 10b404f0 | LoptCountedLoop | 623 | diff 479, aligned 387 | 544 | 191 / 172 |
| 10b40760 | LoptBoundOk | 502 | diff 481, aligned 258 | 511 | 181 / 182 |
| 10b40960 | LoptLinearFunctionTestReplace | 661 | diff 500, aligned 543 | 464 | 206 / 149 |
| 10b40c00 | LoptEliminateInductionVariables | 452 | diff 342, aligned 437 | 416 | 145 / 130 |
| 10b40dd0 | LoptSubsumeInductionVariables | 524 | diff 397, aligned 360 | 496 | 156 / 157 |
| 10b40fe0 | LoptSaveSubsumeInductionVariableInfo | 249 | diff 241, aligned 119 | 275 | 81 / 88 |
| 10b410e0 | LoptSimpleCopyPropagate | 224 | diff 58, aligned 16 | 225 | 75 / 75 |
| 10b411c0 | LoptNestedInit | 111 | diff 76, aligned 70 | 96 | 45 / 43 |
| 10b41230 | LoptOptimizeBlocks | 616 | diff 464, aligned 592 | 560 | 186 / 186 |
| 10b414a0 | LoptGetLastBlock | 90 | MATCH |  |  |
| 10b41500 | LoptCalcDefUse | 695 | diff 625, aligned 765 | 368 | 220 / 119 |
| 10b417c0 | LoptCalcClear | 55 | diff 46, aligned 22 | 55 | 24 / 25 |
| 10b41800 | LoptScratchClear | 55 | diff 46, aligned 22 | 55 | 24 / 25 |
| 10b41840 | LoptDiffToConst | 271 | diff 291, aligned 174 | 314 | 99 / 106 |
| 10b41950 | LoptCalcLoopLength | 2168 | diff 2025, aligned 2086 | 2064 | 666 / 635 |
| 10b421d0 | LoptCountCalculator | 971 | diff 879, aligned 883 | 736 | 294 / 238 |
| 10b425a0 | LoptCountLimitCalculator | 735 | diff 656, aligned 715 | 480 | 226 / 159 |
| 10b42880 | LoptFoldCmp | 188 | diff 145, aligned 173 | 160 | 62 / 53 |
| 10b42940 | LoptCalcBinary | 488 | diff 454, aligned 247 | 400 | 170 / 139 |
| 10b42b30 | DisamRemoveConvert | 285 | diff 9, aligned 14 | 285 | 90 / 90 |
| 10b42c50 | DisamCalcBinary | 768 | diff 693, aligned 573 | 656 | 253 / 217 |
| 10b42f50 | LoptReplaceInductionVariable | 1396 | diff 1293, aligned 1380 | 704 | 448 / 232 |
| 10b434d0 | LoptCheckBlockMoveInitInterf | 519 | diff 527, aligned 803 | 583 | 167 / 200 |
| 10b436e0 | LoptBlockDominatesAllExits | 92 | MATCH |  |  |
| 10b43740 | LoptCalcBlockLength | 319 | diff 271, aligned 347 | 256 | 115 / 86 |
| 10b43880 | LoptAppendBlockMoveInitType | 81 | diff 80, aligned 57 | 80 | 28 / 33 |
| 10b438e0 | LoptGetBlockMoveInitType | 52 | MATCH |  |  |
| 10b43920 | LoptGenerateBlockMoveInit | 870 | diff 754, aligned 1112 | 816 | 254 / 255 |
| 10b43c90 | LoptGetRegionConstantValue | 107 | diff 101, aligned 55 | 107 | 42 / 40 |
| 10b43d00 | LoptCalcRegionConstantValue | 344 | diff 243, aligned 267 | 288 | 112 / 96 |
| 10b43e60 | LoptBlockMoveInit | 2045 | diff 1842, aligned 1386 | 1952 | 597 / 563 |
| 10b44660 | LoptHoistFinalValues | 879 | diff 689, aligned 1075 | 736 | 254 / 206 |
| 10b449d0 | LoptScalarReplace | 5840 | diff 5398, aligned 6297 | 3184 | 1836 / 934 |
| 10b460a0 | LoptUpdateLoopAltered | 269 | diff 250, aligned 225 | 96 | 91 / 35 |
| 10b461b0 | LoptRemoveEmptyLoop | 799 | diff 689, aligned 553 | 799 | 267 / 275 |
| 10b464d0 | LoptFindCommonBase | 500 | diff 465, aligned 439 | 192 | 166 / 80 |
| 10b466d0 | LoptBuildNewCommonBase | 253 | diff 187, aligned 95 | 253 | 95 / 105 |
| 10b467d0 | LoptGetCommonBase | 281 | diff 274, aligned 336 | 281 | 118 / 109 |
| 10b468f0 | LoptRegenIV | 714 | diff 592, aligned 824 | 416 | 227 / 131 |
| 10b46bc0 | LoptCombineInterf | 57 | diff 18, aligned 26 | 58 | 23 / 24 |
| 10b46c00 | LoptCombineInductionVariables | 2065 | diff 1764, aligned 2537 | 1632 | 611 / 481 |
| 10b47420 | LoptUpdateUseInAddressMode | 44 | MATCH |  |  |
| 10b47450 | LoptGenAddressModeExpression | 584 | diff 544, aligned 341 | 658 | 202 / 238 |
| 10b476a0 | LoptGenAddressModeExpressionCommon | 247 | diff 219, aligned 258 | 144 | 88 / 64 |
| 10b477a0 | LoptFoldIntoAddressMode | 747 | diff 731, aligned 879 | 751 | 243 / 237 |
| 10b47a90 | LoptBuildAddressModes | 3753 | diff 3002, aligned 4196 | 3648 | 1160 / 1101 |
| 10b48940 | LoptGetCanonIV | 132 | diff 80, aligned 28 | 133 | 45 / 45 |
| 10b489d0 | LoptUseOrDefInRange | 62 | diff 53, aligned 56 | 66 | 32 / 34 |
| 10b48a10 | LoptUndoOplea | 62 | diff 59, aligned 15 | 68 | 25 / 26 |
| 10b48a50 | LoptCompareFoldable | 244 | diff 233, aligned 328 | 240 | 98 / 97 |
| 10b48b50 | LoptCompareFold | 235 | diff 228, aligned 134 | 192 | 83 / 74 |
| 10b48c40 | LoptFoldToEa | 128 | diff 82, aligned 106 | 128 | 55 / 63 |
| 10b48cc0 | LoptOptimizeLandingPadPhase1 | 173 | diff 134, aligned 125 | 128 | 54 / 45 |
| 10b48d70 | LoptOptimizeLandingPadRange | 164 | diff 132, aligned 140 | 128 | 52 / 44 |
| 10b48e20 | LoptCleanUpLoop | 1041 | diff 956, aligned 387 | 1063 | 311 / 314 |
| 10b49240 | LoptSaveInitInfo | 115 | diff 63, aligned 15 | 116 | 42 / 42 |
| 10b492c0 | LoptGetInitInfo | 50 | diff 3, aligned 2 | 50 | 23 / 23 |
