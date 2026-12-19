# pogofg.obj (c2.dll 14.00.50727.762, 0x10ca22e0..0x10ca7fc0)

First-draft C for all 49 functions in `src/c2/pogofg.c`, in address order. The module is the PGO flow-graph code:
writing the final flow graph to the PGD, gathering probe counts into block and arc counts, count propagation,
infinite-loop fixup, branch probabilities, region scaling for inlined code, and the flow-graph fixups
(split/merge, redirected compare, jcc-to-jcc, TRE).

Build / compile check:

    python3 tools/ltcg.py c2.dll src/c2/pogofg.c src/c2/bitvect.c --all-internal

Result: 49 of 49 written, 49 compiling, 0 MATCH (all `diff`). Columns are original size, our size, status.

## How the draft was made
Most bodies were converted from the Ghidra C for the module and then cleaned up. Raw offsets (`*(int *)(p + 0x20)`)
remain in many functions, so these are not yet readable source. Ghidra hides the register arguments at call sites,
so those were rebuilt from the typed prototypes in `pogo.c` and `c2sigs`; the guessed ones are listed below.
Rewritten by hand in typed form: PogoFgGatherBranchCounts, PogoFgGatherCallIntrinCounts (call-count part),
PogoFgCheckZeroTripTestsAndCalls, PogoFgAnnotationPropagation, PogoFgExpandFlow, PogoFgScaleRegion,
PogoFgI64SplitBlock, PogoFgHandleTRE.

Scaling formula (ScaleRegion and the zero-count helpers, `__ftol2` in Ghidra):
`(__int64)((((double)x * ((double)new * 1000.0)) / (double)old + 500.0) / 1000.0)`.
Probabilities use a scale of 1e8.

## Unverified guesses (register args Ghidra did not show)
- PogoFgHandleTRE: the `type` argument of PogoGetCallInfoCount / PogoInsertCallProbe, and `before` = the call tuple.
- PogoFgCodeMotion: the three TupMoveRangeBefore arguments and the TupFindPrevLabelOrInstr / TupHasFallThrough operands.
- PogoFgCreateScaledZeroCounts / PogoFgCreateZeroCountProbabilities: FgSplitBlock split points and FgAddArc endpoints.
- PogoFgScaleCountsProbability: PogoFgConnectScaleBlock and PogoFgGenCountsRegion arguments.
- PogoFgI64SplitBlock: the FgAddArc call is shown as written in the original (inline arc allocation).

## Per-function status
| VA | function | orig / ours bytes | status |
|---|---|---|---|
| 10ca22e0 | PogoFgComputeChecksumHelper | 138 / 156 | diff (compiles) |
| 10ca2370 | PogoReadFG | 64 / 49 | diff (compiles) |
| 10ca23b0 | PogoFgWriteFinalFG | 2024 / 1732 | diff (compiles) |
| 10ca2ba0 | PogoFgPrepFinalFG | 557 / 514 | diff (compiles) |
| 10ca2dd0 | PogoFgCheckZeroTripTestsAndCalls | 724 / 676 | diff (compiles) |
| 10ca30b0 | PogoFgRemoveRedundantExceptProbes | 139 / 87 | diff (compiles) |
| 10ca3140 | PogoFgInconsistencyAbort | 255 / 179 | diff (compiles) |
| 10ca3240 | PogoFgAnnotationPropagation | 425 / 386 | diff (compiles) |
| 10ca33f0 | PogoFgGenProbabilities | 916 / 1133 | diff (compiles) |
| 10ca3790 | PogoFgBackArcCount | 185 / 150 | diff (compiles) |
| 10ca3850 | PogoFgGenCountsRegion | 1765 / 1796 | diff (compiles) |
| 10ca3f40 | PogoFgGatherCounts | 604 / 437 | diff (compiles) |
| 10ca41a0 | PogoFgGetScaleRegion | 342 / 289 | diff (compiles) |
| 10ca4300 | PogoFgGatherBranchCounts | 800 / 688 | diff (compiles) |
| 10ca4620 | PogoFgGatherCallIntrinCounts | 524 / 437 | diff (compiles) |
| 10ca4830 | PogoFgGatherSwitchCounts | 385 / 373 | diff (compiles) |
| 10ca49c0 | PogoFgInitIgnoredArcs | 279 / 273 | diff (compiles) |
| 10ca4ae0 | PogoFgPropagateCounts | 157 / 147 | diff (compiles) |
| 10ca4b80 | PogoFgPropagateCountsRegion | 1180 / 1074 | diff (compiles) |
| 10ca5020 | PogoFgFixInfiniteLoops | 623 / 538 | diff (compiles) |
| 10ca5290 | PogoFgThresholdComputation | 592 / 534 | diff (compiles) |
| 10ca54e0 | PogoFgQSortBuckets | 427 / 445 | diff (compiles) |
| 10ca5690 | PogoFgSimulateSEHFlow | 935 / 1026 | diff (compiles) |
| 10ca5a40 | PogoFgRemoveSimulatedSEHFlow | 348 / 302 | diff (compiles) |
| 10ca5ba0 | PogoFgInitFlowGraph | 367 / 355 | diff (compiles) |
| 10ca5d10 | PogoFgPrepForAnnotation | 142 / 74 | diff (compiles) |
| 10ca5da0 | PogoFgExpandFlow | 106 / 80 | diff (compiles) |
| 10ca5e10 | PogoFgScaleRegion | 768 / 737 | diff (compiles) |
| 10ca6110 | PogoFgScaleCountsPropagation | 556 / 508 | diff (compiles) |
| 10ca6340 | PogoFgScaleCountsProbability | 509 / 547 | diff (compiles) |
| 10ca6540 | PogoFgI64SplitBlock | 124 / 121 | diff (compiles) |
| 10ca65c0 | PogoFgMergeBlockInternal | 217 / 97 | diff (compiles) |
| 10ca66a0 | PogoFgConnectScaleBlock | 124 / 12 | diff (compiles) |
| 10ca6720 | PogoFgFixRedirectedCompare | 1148 / 1113 | diff (compiles) |
| 10ca6ba0 | PogoFgPushCountsUp | 369 / 363 | diff (compiles) |
| 10ca6d20 | PogoFgFixJccToJcc | 318 / 302 | diff (compiles) |
| 10ca6e60 | PogoFgFixMerge | 258 / 260 | diff (compiles) |
| 10ca6f70 | PogoFgAirlockCount | 396 / 410 | diff (compiles) |
| 10ca7100 | PogoFgHandleTRE | 377 / 304 | diff (compiles) |
| 10ca7280 | PogoFgSetSegmentLoc | 58 / 46 | diff (compiles) |
| 10ca72c0 | PogoFgDynamicInstrCount | 282 / 139 | diff (compiles) |
| 10ca73e0 | PogoFgDynInstrDelta | 54 / 27 | diff (compiles) |
| 10ca7420 | PogoFgCodeMotion | 544 / 526 | diff (compiles) |
| 10ca7640 | PogoFgSplitBlock | 232 / 172 | diff (compiles) |
| 10ca7730 | PogoFgSimulateEHFlow | 69 / 49 | diff (compiles) |
| 10ca7780 | PogoFgCreateScaledZeroCounts | 803 / 789 | diff (compiles) |
| 10ca7ab0 | PogoFgCreateZeroCountProbabilities | 355 / 332 | diff (compiles) |
| 10ca7c20 | PogoFgRemoveDummyFlow | 142 / 105 | diff (compiles) |
| 10ca7cb0 | PogoFgCheckCountsAux | 769 / 653 | diff (compiles) |

## Local declarations
The block at the top of `pogofg.c` ("local declarations: to merge into the shared headers") holds the new types
(POGOBR, CALLSITE, PROBEINFO), the extern globals, the prototypes of this module and the Ghidra idiom macros. Each
item names the header it belongs in. No shared header was edited.
