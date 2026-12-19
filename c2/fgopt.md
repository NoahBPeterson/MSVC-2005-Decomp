# fgopt.obj (x86\fgopt.c): first draft

src/c2/fgopt.c holds all 62 functions of c2.dll fgopt.obj (0x10b2aed0..0x10b322c2) in address order, each with its VA.
First draft: every function is written and compiling; byte-matching was not attempted. fgopt is the flow-graph optimiser over the
TUPLE stream: tail-recursion elimination, early tail duplication, return-value merge, goto/jcc clean-up, tail and head merging
through DAGs (the FGDAGGRAPH wrapper around a dag.obj GRAPH), compare merging, label coalescing, code motion, loop inversion.

Build / check:

    python3 tools/ltcg.py c2.dll src/c2/fgopt.c src/c2/bitvect.c --all-internal

Result: 62 written, 62 compiling, 2 MATCH.

The block at the top of fgopt.c headed "local declarations: to merge into the shared headers" holds the shorthand macros, the
IS_CBRANCH/IS_GOTO tests, the FGDAGGRAPH type (a GRAPH plus anchor at +0x38 and the moved flag at +0x3c), the extern globals and the
prototypes of other modules. No shared header was edited. The tuple prev link is +0x10 and next +0; the merge code walks backward.

Functions marked `*` contain operands or control flow reconstructed from lossy decompiler output; see the "[uncertain" / "first draft"
comments in the source. The largest guesses: operand order in FgConvertTailRecursionToLoop and FgReturnValueMerge's final merge,
the argument lists of FgRelocateLabelsForMerge / PogoFgFixMerge in the head-merge paths, FgDoCommonHeadMerge's label placement, and
FgCodeMotion's second pass. FgTupInterferesWithJcc / FgTupInterferesWithCCSetter (called by FgTryHeadMerge) are not fgopt functions
and are only declared. The Ghidra parameter lists are unreliable (custom 14.00 register conventions); signatures come from tools/c2sigs.py.

| VA | bytes | function | status |
|---|---|---|---|
| 10b2aed0 | 55 | FgEliminateTailRecursions | MATCH |
| 10b2af10 | 279 | FgBlockHasOnlyFlow | diff |
| 10b2b030 | 59 | FgEliminateTailRecursionsInPredecessors | diff |
| 10b2b070 | 505 | FgEliminateTailRecursionInBlock | diff |
| 10b2b270 | 2142 | FgConvertTailRecursionToLoop* | diff |
| 10b2bad0 | 844 | FgEarlyTailDup* | diff |
| 10b2be20 | 1256 | FgReturnValueMerge* | diff |
| 10b2c310 | 218 | FgOptimizeLabelBranch | diff |
| 10b2c3f0 | 424 | FgRemoveAllDeadCodeAfterBranchOrReturn | diff |
| 10b2c5a0 | 281 | FgPretendToRemoveExitGoto | diff |
| 10b2c6c0 | 655 | FgDoEarlyLateFlowOptsOnce | diff |
| 10b2c950 | 396 | FgDoLateFlowOpts | diff |
| 10b2cae0 | 434 | FgSimpleBranchPredict | diff |
| 10b2cca0 | 68 | FgInvertAndSwapBranches | diff |
| 10b2ccf0 | 1633 | FgDoLateFlowOptsOnce* | diff |
| 10b2d360 | 71 | FgNextTupleNonPragma | diff |
| 10b2d3b0 | 72 | FgPrevTupleNonPragma | diff |
| 10b2d400 | 303 | FgRemoveJumpToNextInstr | diff |
| 10b2d530 | 400 | FgAdjustJumpToExitGoto | diff |
| 10b2d6c0 | 451 | FgFixJccToJcc* | diff |
| 10b2d890 | 541 | FgRemoveRedundantJcc* | diff |
| 10b2dab0 | 89 | FgRemoveBranch | diff |
| 10b2db10 | 352 | FgRemoveDeadCodeBeforeBranch* | diff |
| 10b2dc70 | 463 | FgRemoveDeadCodeAfterBranchOrReturn | diff |
| 10b2de40 | 424 | FgRemoveUnusedCodeBlock | diff |
| 10b2dff0 | 263 | FgFixInvertedBranches | diff |
| 10b2e100 | 173 | FgRemoveChainCondUncondBranches | diff |
| 10b2e1b0 | 1360 | FgTryTailMerge* | diff |
| 10b2e700 | 1017 | FgCrossJumpRemove* | diff |
| 10b2eb00 | 1044 | FgTryHeadMerge* | diff |
| 10b2ef20 | 206 | FgDoHeadMerge* | diff |
| 10b2eff0 | 1391 | FgTryLoopInversion* | diff |
| 10b2f560 | 95 | FgFindCompare | diff |
| 10b2f5c0 | 320 | FgCompareMergeHelper | diff |
| 10b2f700 | 571 | FgCompareMerge | diff |
| 10b2f940 | 892 | FgCheckConditionalInversion | diff |
| 10b2fcc0 | 169 | FgInvertConditional | diff |
| 10b2fd70 | 278 | FgAreSameCompare | diff |
| 10b2fe90 | 111 | FgBlockHasEhMarker | MATCH |
| 10b2ff00 | 408 | FgFlowOpts | diff |
| 10b300a0 | 200 | FgCoalesceLabelsBlks | diff |
| 10b30170 | 372 | FgCoalesceLabelGroupBlks* | diff |
| 10b302f0 | 298 | FgRemoveImpliedGoto | diff |
| 10b30420 | 426 | FgSimplifyBranchGotoPairs* | diff |
| 10b305d0 | 228 | FgJumpInvert | diff |
| 10b306c0 | 282 | FgTryCommonTailMerge | diff |
| 10b307e0 | 1443 | FgDoCommonTailMerge* | diff |
| 10b30d90 | 361 | FgTailMergeWithoutCheck* | diff |
| 10b30f00 | 321 | FgTryCommonHeadMerge | diff |
| 10b31050 | 609 | FgDoCommonHeadMerge* | diff |
| 10b312c0 | 1772 | FgCodeMotion* | diff |
| 10b319b0 | 237 | FgCanMoveCode | diff |
| 10b31aa0 | 60 | FgSafeLocation | diff |
| 10b31ae0 | 68 | FgDagInitializeGraphHelper | diff |
| 10b31b30 | 248 | FgDagFindStartTuple | diff |
| 10b31c30 | 108 | FgDagFindEndTuple* | diff |
| 10b31ca0 | 113 | FgDagMoveUserLabels | diff |
| 10b31d20 | 279 | FgDagRemoveUserLabelNodes | diff |
| 10b31e40 | 179 | FgDagUseHeadNode | diff |
| 10b31f00 | 179 | FgDagUseTailNode | diff |
| 10b31fc0 | 536 | FgSimpleFoldCmps* | diff |
| 10b321e0 | 226 | FgTryEpilogMerge | diff |
