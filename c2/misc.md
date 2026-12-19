# misc.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/misc.c: all 149 functions of misc.obj written (147 in the table below plus the static helper AsmListHas, which the original inlines, and log2/MscRevList which were already matched).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/misc.c src/c2/bitvect.c --all-internal

Result (2026-12-13): 149 of 149 bound functions compile and are scored; 12 MATCH, the rest diff. Every function compiles; none is "not compiling" or "not written".

Types, field overlays (AT8/AT16/AT32 raw offsets) and globals the shared headers lack are in the "local declarations" block at the top of misc.c, each with its target header. Globals known only by address are `DAT_<va>` externs.

"approximate" means the control flow follows the original but constructor arguments, group bookkeeping or inlined helper sequences are condensed; the note says what.

| VA | bytes | status | function | note |
|---|---|---|---|---|
| 10b97df0 | 2259 | diff | MscProcessSwitches |  |
| 10b986d0 | 298 | diff | MscProcessPchMap |  |
| 10b98800 | 25 | diff | MscPow |  |
| 10b98820 | 14 | MATCH | log2 |  |
| 10b98830 | 69 | diff | MscAlignedDataLength |  |
| 10b98880 | 72 | diff | MscProcessWarnings |  |
| 10b988d0 | 62 | MATCH | MscClearParamUsedAttrib |  |
| 10b98910 | 412 | diff | MscTrackParameterAndFunctionUsage |  |
| 10b98ab0 | 220 | diff | MscCleanupParameterAppearances |  |
| 10b98b90 | 51 | diff | MscAllowCallingConventionChange |  |
| 10b98bd0 | 67 | diff | MscInlineAsmAssumesCallingConvention |  |
| 10b98c20 | 377 | diff | MscSetDeadParamMap |  |
| 10b98da0 | 730 | diff | MscRemoveDeadArguments |  |
| 10b99080 | 113 | diff | MscParamIsDead |  |
| 10b99100 | 549 | diff | MscProcessParams |  |
| 10b99330 | 69 | diff | MscStructParam |  |
| 10b99380 | 3449 | diff | MscProcessIntrinsic | constructor arguments approximated |
| 10b9a100 | 863 | diff | MscStringCopy | expansion shape; constructor args approximated |
| 10b9a460 | 876 | diff | MscStringSet | same |
| 10b9a7d0 | 1055 | diff | MscStringCat | same |
| 10b9abf0 | 1673 | diff | MscCompare | same |
| 10b9b280 | 918 | diff | MscStringLen | same |
| 10b9b620 | 511 | diff | MscGSShadowPtrParams |  |
| 10b9b820 | 422 | diff | MscGSInitShadowParams |  |
| 10b9b9d0 | 133 | diff | MscGSCleanupShadowParams |  |
| 10b9ba60 | 53 | diff | MscGSPropagateVulnerable |  |
| 10b9baa0 | 915 | diff | MscGSMakeProtectedCopy |  |
| 10b9be40 | 70 | diff | MscGSIsPtrParamCandidateFunction |  |
| 10b9be90 | 64 | diff | MscGSLookForUnsafeBuffersHelper | from disassembly |
| 10b9bed0 | 160 | diff | MscGSReplaceVulnerableAppearances |  |
| 10b9bf70 | 137 | diff | MscGSVisitAllAppearancesFwd |  |
| 10b9c000 | 124 | diff | MscGSMarkPtrSym |  |
| 10b9c080 | 464 | diff | MscGSPropagatePtrUse |  |
| 10b9c250 | 548 | diff | MscGSMarkParamCands | from disassembly |
| 10b9c480 | 63 | diff | MscMakeArrayPad |  |
| 10b9c4c0 | 85 | diff | MscGSMakeArrayPadIfNeeded |  |
| 10b9c520 | 208 | diff | MscGSRecordVulnerableParameters |  |
| 10b9c5f0 | 196 | diff | MscGSCallArgIsVulnerable |  |
| 10b9c6c0 | 420 | diff | MscTypeIntrinArgs |  |
| 10b9c870 | 274 | diff | MscGetIntrinArgType |  |
| 10b9c990 | 142 | diff | MscGetIntrinReturnType |  |
| 10b9ca20 | 59 | diff | MscUnlinkAndFreeArgs |  |
| 10b9ca60 | 165 | diff | MscOpcodeAddr |  |
| 10b9cb10 | 169 | diff | MscHasStructParam |  |
| 10b9cbc0 | 264 | diff | MscFltInit |  |
| 10b9ccd0 | 75 | diff | MscMemCpyWarning |  |
| 10b9cd20 | 360 | diff | do_allotemp |  |
| 10b9ce90 | 58 | diff | init_hashtab |  |
| 10b9ced0 | 62 | diff | get_hashtab |  |
| 10b9cf10 | 63 | diff | put_hashtab |  |
| 10b9cf50 | 229 | diff | MscFindFloatConst |  |
| 10b9d040 | 44 | diff | MscFindFloatValue |  |
| 10b9d070 | 67 | MATCH | MscAddFloatConstSsr |  |
| 10b9d0c0 | 687 | diff | MscFloatConst | messy; INITIL field uses are the union of several guesses |
| 10b9d370 | 114 | diff | MscRoundFloatToSize |  |
| 10b9d3f0 | 55 | MATCH | MscGetDstPasIndex |  |
| 10b9d430 | 55 | MATCH | MscGetSrcPasIndex |  |
| 10b9d470 | 64 | MATCH | MscGetSrc2PasIndex |  |
| 10b9d4b0 | 224 | diff | MscMergeSort |  |
| 10b9d590 | 82 | diff | merge |  |
| 10b9d5f0 | 19 | MATCH | MscRevList |  |
| 10b9d610 | 46 | MATCH | MscListNew |  |
| 10b9d640 | 27 | diff | MscListUnlink |  |
| 10b9d660 | 54 | diff | MscIsAsmOnly |  |
| 10b9d6a0 | 285 | diff | MscCheckAsm |  |
| 10b9d7c0 | 262 | diff | MscIsCopyConstructorForRVO |  |
| 10b9d8d0 | 338 | diff | MscNewLeafForLVO |  |
| 10b9da30 | 138 | diff | MscReplaceLeafsForLVO |  |
| 10b9dac0 | 55 | diff | MscTupListFindSym |  |
| 10b9db00 | 134 | diff | MscDestructorForSym |  |
| 10b9db90 | 108 | diff | MscIsConstructorForRVO |  |
| 10b9dc00 | 981 | diff | MscRVO |  |
| 10b9dfe0 | 173 | diff | MscBuildQuestion |  |
| 10b9e090 | 71 | diff | FindTreeRoot |  |
| 10b9e0e0 | 365 | diff | MscIsQuestionable |  |
| 10b9e250 | 738 | diff | MscCmpToSubLegalSrc |  |
| 10b9e540 | 128 | diff | MscCmpToSubIsLegal |  |
| 10b9e5c0 | 942 | diff | BuildQuestion |  |
| 10b9e970 | 136 | diff | MscUnsafeQuestionArmLeaf |  |
| 10b9ea00 | 95 | diff | MscMakeStoreInstOpr |  |
| 10b9ea60 | 1442 | diff | MscHandleBlockIntrinsic |  |
| 10b9f010 | 37 | diff | MscFindGroup |  |
| 10b9f040 | 3236 | diff | MscClean | condensed: group bookkeeping outlined from the 3.2 KB original |
| 10b9fcf0 | 82 | diff | AddToGroups |  |
| 10b9fd50 | 100 | diff | MscFixOpexitGoto |  |
| 10b9fdc0 | 2689 | diff | MscShrinkWrap | outline; per-register placement in the MscSW* helpers |
| 10ba0850 | 303 | diff | MscSWGatherLiveness |  |
| 10ba0980 | 217 | diff | MscSWReachOut |  |
| 10ba0a60 | 221 | diff | MscSWReachIn |  |
| 10ba0b40 | 211 | diff | MscExpandSaveLoc |  |
| 10ba0c20 | 105 | diff | MscSaveLocationsDontReachExit |  |
| 10ba0c90 | 711 | diff | MscExpandRestoreLoc |  |
| 10ba0f60 | 333 | diff | MscCreateAirlock |  |
| 10ba10b0 | 983 | diff | MscSWPrepRestoreAirlocks | approximate |
| 10ba1490 | 756 | diff | MscSWEqualize | approximate |
| 10ba1790 | 584 | diff | MscInsertOpSpAdjust |  |
| 10ba19e0 | 1293 | diff | MscSWSaveRestoreLoc | approximate |
| 10ba1ef0 | 313 | diff | MscSWRestoreAtEndOfBlock |  |
| 10ba2030 | 596 | diff | MscCollectUsedRegs | approximate switch |
| 10ba2290 | 604 | diff | MscRecordInterProcRegInfo |  |
| 10ba24f0 | 75 | diff | MscCheckNoReturnBlock |  |
| 10ba2540 | 214 | diff | MscRemoveAcyclicScopeEntryKills |  |
| 10ba2620 | 48 | diff | MscWantToCSEIntrin |  |
| 10ba2650 | 28 | diff | MscCanCSEIntrin |  |
| 10ba2670 | 54 | diff | MscCorManagedMemAccessIntrin |  |
| 10ba26b0 | 423 | diff | MscProcessPragstat |  |
| 10ba2860 | 122 | diff | default_lib |  |
| 10ba28e0 | 44 | diff | MscSwapSsrToBeAllocatedSegs |  |
| 10ba2910 | 91 | diff | MscRemoveSsrFromToBeAllocated |  |
| 10ba2970 | 200 | diff | MscAddToSegment |  |
| 10ba2a40 | 100 | diff | MscDeleteUnrefSsr |  |
| 10ba2ab0 | 656 | diff | MscAllocateSegments | approximate gap-filling loop |
| 10ba2d40 | 114 | diff | allocateSortedSsr |  |
| 10ba2dc0 | 64 | diff | MscCompareSymPriority | from disassembly |
| 10ba2e00 | 368 | diff | MscConvertVolatileOps |  |
| 10ba2f70 | 42 | diff | MscMovableInRange |  |
| 10ba2fa0 | 587 | diff | MscVolatileCleanup | approximate (goto-heavy original) |
| 10ba31f0 | 67 | diff | MscRestrictAlign |  |
| 10ba3240 | 142 | diff | CacheString |  |
| 10ba32d0 | 99 | diff | GetCachedString |  |
| 10ba3340 | 78 | MATCH | MscMustReorderParamsForDblAlign |  |
| 10ba3390 | 43 | MATCH | MscCanReorderParams |  |
| 10ba33c0 | 70 | diff | MscIsDblParam |  |
| 10ba3410 | 72 | diff | MscNumActualParameters |  |
| 10ba3460 | 44 | diff | MscNumFormalParameters |  |
| 10ba3490 | 50 | diff | MscGetFirstFormalParameterPos |  |
| 10ba34d0 | 936 | diff | MscGlobalCtorPrePass | approximate |
| 10ba3880 | 133 | diff | MscInterferesWithInitializers |  |
| 10ba3910 | 112 | diff | MscUpdateSeenDynInitializers |  |
| 10ba3980 | 2192 | diff | MscGlobalCtorOpt | init-list splice for partly initialized aggregates condensed |
| 10ba4210 | 690 | diff | MscDoInitIl |  |
| 10ba44d0 | 1249 | diff | MscAvoidStoreForwardStalls | hazard rewrite condensed |
| 10ba49c0 | 173 | diff | MscAvoidBackArcStoreForwardStall |  |
| 10ba4a70 | 83 | diff | BtreeCreate |  |
| 10ba4ad0 | 253 | diff | BtreeAdd |  |
| 10ba4bd0 | 59 | diff | BtreeFindHelp |  |
| 10ba4c10 | 107 | diff | BtreeWalkHelp |  |
| 10ba4c80 | 391 | diff | BtreeForeach |  |
| 10ba4e10 | 264 | diff | SsrTreeFindTreeInTree |  |
| 10ba4f20 | 150 | diff | SsrTreeFindAddTreeInTreeBv |  |
| 10ba4fc0 | 96 | diff | SsrTreeAddTreeToTree |  |
| 10ba5020 | 177 | diff | SsrTreeAddSymToTree |  |
| 10ba50e0 | 73 | MATCH | SsrTreeFindSymInTree |  |
| 10ba5130 | 106 | diff | SsrTreeCardinality |  |
| 10ba51a0 | 52 | diff | SsrTreePopulateBvSyms |  |
| 10ba51e0 | 126 | diff | SsrTreeCompressTree |  |
| 10ba5260 | 161 | diff | MscFixGotoLinenumber |  |
| 10ba5310 | 268 | diff | MscStoreMnUnmRatio |  |
| 10ba5420 | 77 | MATCH | MscUpdateMnUnmRatio |  |
