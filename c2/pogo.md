# pogo.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/pogo.c: all 117 functions of pogo.obj written (116 distinct addresses; PogoSetBranchStatusDammit shares 0x10c9e790 with PogoSetBranchStatus, one definition). Plus one static helper, PogoLookupFuncRecFor, which the original inlines.

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/pogo.c src/c2/bitvect.c --all-internal

Result (2026-12-13): every function compiles; 13 MATCH, the rest diff. None is "not compiling" or "not written".

Types, field overlays (AT8/AT16/AT32 raw offsets), globals and the jump-table index bytes the shared headers lack are in the "local declarations" block at the top of pogo.c, each with its target header. Several struct names (CALLSITE, PROBEINFO, POGOBR, CGSITE, CGEDGE) are recovered from field use; PROBEINFO is only partly named (the rest is read through AT8/AT16/AT32). PogoCurCallSite is `void*` in c2.h, so the code reads it through the CURCS macro.

Known weak spots (control flow follows the original, details approximate): PogoProbeIntrinsicFunc, PogoIntrinBranchFromCount, PogoProbeIntrinsicLoop, PogoGenerateThunk (register helper names PogoThunkRegA/B and TupAllocReg are placeholders), PogoAnnotateTuples, PogoLowerProbeTuples, PogoProbeZeroTripTest. Several function signatures take the original's register arguments as ordinary parameters; the `regs:` comment in the source names them.

| VA | bytes | status | function | note |
|---|---|---|---|---|
| 10c986d0 | 77 | diff | PogoDatabaseInit |  |
| 10c98720 | 120 | diff | PogoModuleInit |  |
| 10c987a0 | 61 | diff | PogoModuleDone |  |
| 10c987e0 | 103 | diff | PogoPrint |  |
| 10c98850 | 34 | MATCH | PogoWriteLog |  |
| 10c98880 | 187 | diff | PogoSetFunctionSegment |  |
| 10c98940 | 808 | diff | PogoFunctionInit |  |
| 10c98c70 | 160 | diff | PogoFunctionDone |  |
| 10c98d10 | 69 | diff | PogoNeedPathProfileEntry |  |
| 10c98d60 | 49 | diff | PogoNeedPathProfile |  |
| 10c98da0 | 31 | diff | PogoProbeFlavor |  |
| 10c98dc0 | 823 | diff | PogoBottomUpExit |  |
| 10c99100 | 93 | diff | PogoCreateFinalOrder |  |
| 10c99160 | 741 | diff | PogoDecorateFG |  |
| 10c99450 | 87 | diff | PogoProbedTupleMismatch |  |
| 10c994b0 | 87 | diff | PogoAlwaysInline |  |
| 10c99510 | 242 | diff | PogoShouldSpeculativeInline |  |
| 10c99610 | 24 | MATCH | PogoShouldNormalInline |  |
| 10c99630 | 42 | MATCH | PogoIsScaledInlinee |  |
| 10c99660 | 1353 | diff | PogoAllowInline |  |
| 10c99bb0 | 111 | diff | PogoInlineWarn |  |
| 10c99c20 | 725 | diff | PogoCreateCallSite |  |
| 10c99f00 | 52 | diff | PogoShouldAbortInline |  |
| 10c99f40 | 132 | diff | PogoInsertCallProbe |  |
| 10c99fd0 | 385 | diff | PogoLowerProbes |  |
| 10c9a160 | 135 | diff | PogoCanBindProbesInLoops |  |
| 10c9a1f0 | 1437 | diff | PogoAnnotateTuples |  |
| 10c9a790 | 450 | diff | PogoAnnotateCatchRet |  |
| 10c9a960 | 57 | diff | PogoRemoveIllegalTuples |  |
| 10c9a9a0 | 289 | diff | PogoProbeEntry |  |
| 10c9aad0 | 308 | diff | PogoPlacePathProbes |  |
| 10c9ac10 | 81 | diff | PogoGenInternalCall |  |
| 10c9ac70 | 144 | diff | PogoCallNeedsProbes |  |
| 10c9ad00 | 497 | diff | PogoPlaceNonBranchProbes |  |
| 10c9af00 | 234 | diff | PogoProbeExcept |  |
| 10c9aff0 | 219 | diff | PogoProbeCall |  |
| 10c9b0d0 | 193 | diff | PogoBindCallProbe |  |
| 10c9b1a0 | 55 | diff | PogoPlaceMultiProbeAssignments |  |
| 10c9b1e0 | 761 | diff | PogoComputeArcProbeTypes |  |
| 10c9b4e0 | 319 | diff | PogoProbeBranches |  |
| 10c9b620 | 188 | diff | PogoHandleTrivialCycle |  |
| 10c9b6e0 | 1189 | diff | PogoBindProbes |  |
| 10c9bb90 | 255 | diff | PogoQuickSortArcs |  |
| 10c9bc90 | 164 | diff | PogoQuickSortArcsRec |  |
| 10c9bd40 | 567 | diff | PogoProbeArc |  |
| 10c9bf80 | 812 | diff | PogoBindLateBranchProbes |  |
| 10c9c2b0 | 2467 | diff | PogoLowerProbeTuples |  |
| 10c9cc60 | 389 | diff | PogoWriteFunctionInfo |  |
| 10c9cdf0 | 136 | diff | PogoRemoveProbes |  |
| 10c9ce80 | 35 | diff | PogoReadCounts |  |
| 10c9ceb0 | 308 | diff | PogoReadSimpleProbes |  |
| 10c9cff0 | 187 | diff | PogoReadPBI |  |
| 10c9d0b0 | 171 | diff | PogoCheckBranches |  |
| 10c9d160 | 171 | diff | PogoAllowZeroTripTest |  |
| 10c9d210 | 281 | diff | PogoPreProbeZeroTripTest |  |
| 10c9d330 | 54 | diff | PogoZTripBranchIsDead |  |
| 10c9d370 | 676 | diff | PogoProbeZeroTripTest |  |
| 10c9d620 | 87 | diff | PogoMakeProbeTmpVar |  |
| 10c9d680 | 59 | diff | PogoGetBranchInfoCount |  |
| 10c9d6c0 | 46 | diff | PogoGetZTripBranchInfoCount |  |
| 10c9d6f0 | 38 | diff | PogoGetProfileCount |  |
| 10c9d720 | 86 | diff | PogoGetCallInfoCount |  |
| 10c9d780 | 58 | MATCH | PogoGetZTripCallInfoCount |  |
| 10c9d7c0 | 41 | MATCH | PogoSetCallInfoCount |  |
| 10c9d7f0 | 41 | MATCH | PogoSetBranchInfoCount |  |
| 10c9d820 | 73 | diff | PogoSetBranchProb |  |
| 10c9d870 | 175 | diff | PogoAnnotateValueOpFromPool |  |
| 10c9d920 | 367 | diff | PogoAnnotateBranches |  |
| 10c9da90 | 111 | diff | PogoAnnotateValueBranch |  |
| 10c9db00 | 140 | diff | PogoProbeExceptEntry |  |
| 10c9db90 | 51 | diff | PogoBranchInverted |  |
| 10c9dbd0 | 65 | diff | PogoTupInvertCBranch |  |
| 10c9dc20 | 89 | diff | PogoTupReverseCBranch |  |
| 10c9dc80 | 65 | MATCH | PogoFixCBranch |  |
| 10c9dcd0 | 110 | MATCH | PogoRemoveLoopBranchReferences |  |
| 10c9dd40 | 275 | diff | PogoTupCondToUncondBranch |  |
| 10c9de60 | 89 | diff | PogoTupRemove |  |
| 10c9dec0 | 259 | diff | PogoTupRemoveBranch |  |
| 10c9dfd0 | 55 | diff | PogoTupRemoveProbe |  |
| 10c9e010 | 343 | diff | PogoTupRemoveCall |  |
| 10c9e170 | 219 | diff | PogoTupChangeSDSUtoSDMU |  |
| 10c9e250 | 119 | diff | PogoLoopRecogDone |  |
| 10c9e2d0 | 511 | diff | PogoFixOPEXITGOTOs |  |
| 10c9e4d0 | 191 | diff | PogoTupNeedsSimpleProbe |  |
| 10c9e590 | 120 | diff | PogoTupNeedsValueProbe |  |
| 10c9e610 | 30 | MATCH | PogoAllocProbeInfo |  |
| 10c9e630 | 84 | diff | PogoSetBranchInfo |  |
| 10c9e690 | 54 | diff | PogoSetSwitchBranchInfo |  |
| 10c9e6d0 | 50 | diff | PogoSetCallIntrInfo |  |
| 10c9e710 | 64 | diff | PogoLookupZTripBranchInfo |  |
| 10c9e750 | 52 | MATCH | PogoLookupBranchInfoFromData |  |
| 10c9e790 | 71 | diff | PogoSetBranchStatus |  |
| 10c9e790 | 71 | diff | PogoSetBranchStatusDammit | same address as PogoSetBranchStatus; one definition serves both |
| 10c9e7e0 | 75 | MATCH | PogoAddBranchStatus |  |
| 10c9e830 | 18 | MATCH | PogoBranchStatusIsLive |  |
| 10c9e850 | 62 | diff | PogoBranchIsLive |  |
| 10c9e890 | 57 | MATCH | PogoGetBranchStatus |  |
| 10c9e8d0 | 120 | diff | PogoTupCopy |  |
| 10c9e950 | 95 | diff | PogoDuplicateBranch |  |
| 10c9e9b0 | 190 | diff | PogoDuplicateCallIntrin |  |
| 10c9ea70 | 60 | diff | PogoNonReturnCount |  |
| 10c9eab0 | 72 | diff | PogoRecordDynInstr |  |
| 10c9eb00 | 75 | diff | PogoBiasedBranch |  |
| 10c9eb50 | 633 | diff | PogoGenerateThunk |  |
| 10c9edd0 | 343 | diff | PogoProbeIntrinsicFuncPre |  |
| 10c9ef30 | 967 | diff | PogoProbeIntrinsicFunc |  |
| 10c9f300 | 407 | diff | PogoIntrinBranchFromCount |  |
| 10c9f4a0 | 790 | diff | PogoProbeIntrinsicLoop |  |
| 10c9f7c0 | 121 | diff | PogoPlaceScaleProbes |  |
| 10c9f840 | 121 | diff | PogoHandleLateIntrinsicBranch |  |
| 10c9f8c0 | 163 | diff | PogoOverridePragStat |  |
| 10c9f970 | 294 | diff | PogoEmitTemplateData |  |
| 10c9faa0 | 108 | diff | PogoPreLower |  |
| 10c9fb10 | 102 | diff | PogoSetDontExpandIntrin |  |
| 10c9fb80 | 91 | diff | PogoTupRemoveCallAndArgs |  |
| 10c9fbe0 | 46 | diff | PogoIgnoreCallTuple |  |
| 10c9fc10 | 91 | diff | PogoEmitWarnings |  |
