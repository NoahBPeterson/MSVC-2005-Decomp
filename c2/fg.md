# fg.obj (c2.dll 14.00.50727.762, 0x10b26a20..0x10b2aec0)

First-draft C for all 73 functions in `src/c2/fg.c`, in address order. The module is the flow graph: block and arc
construction from the tuple stream, label coalescing, block numbering, dominators and post-dominators, DFO reordering,
the block/arc edit primitives (split, merge, move, delete, airlock, break fall-through, redirect) and the scope-goto
fixups.

Build / compile check:

    python3 tools/ltcg.py c2.dll src/c2/fg.c src/c2/bitvect.c --all-internal

Result: 73 of 73 written, 73 compiling, 7 MATCH (FgInitUnvisited, FgFreeDomInfoGraph, FgAddArc, FgFindArc,
FgFindBackArcDest, FgIsInvBranch, FgSetBranchPassCount). Columns: original size, our size, status.

## Notes
- Signatures follow c2sigs fg (source parameter order). c2 gave nearly every function a custom register convention, so
  the order the Ghidra C shows (in_EAX, unaff_EDI, ...) is not the source order; the disassembly checks (FgSplitBlock,
  FgMoveBlock, FgBuildNullFlowGraph, FgBreakFallThrough) agree with c2sigs.
- No shared header was edited. Everything new is in the "local declarations" block of fg.c: macros, globals
  (FgArcCount 0x10d1283c, FgIgnorePragmas, FgDeadLabels, KeepLoopLabels, FFgEHFlowIsSpecial, FPogoScaleBreaksBlock,
  FPogoFreeWheelingRemove, FromInlining) and prototypes of graph/lg/loop/switchmd/pogo functions. c2.h declares
  FgInsertAirlockBlock as (ARC*, FUNC*, src, dst); fg.c follows that (c2sigs says FUNC* first).
- Helper statics not in the original (inlined there): FindTransferTo, NewLabelAtBlock, MergeLeafList, FgTooManyBlocks,
  and Fbv*Inl set operations. The original open-coded arc allocation and GrDeleteEdge in many functions; fg.c calls
  FgAddArc / GrDeleteEdge.
- FgPragmasMatch and FgHandlePragmas decode jump tables over the pragma opcode (read from the disassembly, not Ghidra).
- Unverified guesses (hidden register arguments): the ranges passed to ItfDefInRange/ItfUseInRange in
  FgTupInterferesWithCCSetter; the register arguments of TupFind*RegInterf in FgTupInterferesWithJcc; the arguments of
  PogoFgAirlockCount / PogoNonReturnCount; which tuple SwMdLowerJumpTable gets as its third argument; the loop arguments
  of LgInvertBreak / LgIsParentLoop; FgRelocateLabelsForMerge's parameter roles (a..b stream 1, c..d stream 2, e = pass
  count); what FgGetNextScopeExit returns (it returns its first argument here).
- FgMergeInterferenceInfo calls TupMakeSymSet (the original inlines it, hence 1495 vs 208 bytes).

## Per function
| VA | size | ours | status | function |
|---|---|---|---|---|
| 10b26a20 | 129 | 113 | diff | FgBuildNullFlowGraph |
| 10b26ab0 | 132 | 99 | diff | FgInsertPragmas |
| 10b26b40 | 114 | 6 | diff | FgBuildFlowGraph |
| 10b26bc0 | 182 | 124 | diff | FgBuildFlowGraphMinimal |
| 10b26c80 | 26 | 26 | MATCH | FgInitUnvisited |
| 10b26ca0 | 64 | 58 | diff | FgDFOReorderLoopRecog |
| 10b26ce0 | 106 | 88 | diff | FgNaturalLoopRecog |
| 10b26d50 | 243 | 118 | diff | FgFreeExistingGraph |
| 10b26e50 | 307 | 265 | diff | FgCoalesceLabels |
| 10b26f90 | 171 | 13 | diff | FgCantCoalesceLabel |
| 10b27040 | 86 | 71 | diff | FgCoalesceLabel |
| 10b270a0 | 193 | 237 | diff | FgCoalesceLabelGroup |
| 10b27170 | 103 | 93 | diff | FgDeleteUnusedLabels |
| 10b271e0 | 136 | 120 | diff | FgCanRemoveLabel |
| 10b27270 | 71 | 49 | diff | FgRemoveLabelIfUnused |
| 10b272c0 | 702 | 521 | diff | FgBuildBasicBlocks |
| 10b27580 | 131 | 111 | diff | FgHandlePragmas |
| 10b27610 | 74 | 43 | diff | FgNoFatalNumberBlocks |
| 10b27660 | 130 | 96 | diff | FgNumberBlocksHelper |
| 10b276f0 | 123 | 51 | diff | FgNumberBlocksDFO |
| 10b27770 | 172 | 105 | diff | FgFindDominatorsGraph |
| 10b27820 | 72 | 21 | diff | FgCorrectDominatorsGraph |
| 10b27870 | 454 | 492 | diff | FgComputeDominatorsGraph |
| 10b27a40 | 356 | 319 | diff | FgFindDominatedGraph |
| 10b27bb0 | 204 | 108 | diff | FgFindPostDominators2 |
| 10b27c80 | 454 | 474 | diff | FgCorrectPostDominators2 |
| 10b27e50 | 800 | 642 | diff | FgFindForwardPostDominators |
| 10b28170 | 97 | 97 | MATCH | FgFreeDomInfoGraph |
| 10b281e0 | 129 | 132 | diff | FgChangeNextToDFOEx |
| 10b28270 | 150 | 149 | diff | FgMoveBlock |
| 10b28310 | 348 | 453 | diff | FgBreakFallThrough |
| 10b28470 | 143 | 241 | diff | FgThreadDFOAndFreeDeadCode |
| 10b28500 | 135 | 129 | diff | FgTransferLabelRefsNoRemove |
| 10b28590 | 48 | 47 | diff | FgTransferLabelRefs |
| 10b285c0 | 69 | 75 | diff | FgCoalesceNBRefs |
| 10b28610 | 196 | 183 | diff | FgSplitBlock |
| 10b286e0 | 179 | 178 | diff | FgDeleteTuples |
| 10b287a0 | 358 | 335 | diff | FgDeleteBlock |
| 10b28910 | 552 | 291 | diff | FgAddAllArcs |
| 10b28b40 | 75 | 75 | MATCH | FgAddArc |
| 10b28b90 | 210 | 156 | diff | FgSortFlow |
| 10b28c70 | 87 | 124 | diff | FgCaseArcs |
| 10b28cd0 | 21 | 21 | MATCH | FgFindArc |
| 10b28cf0 | 178 | 152 | diff | FgChangeSource |
| 10b28db0 | 178 | 152 | diff | FgChangeSink |
| 10b28e70 | 88 | 58 | diff | FgIsTransferTarget |
| 10b28ed0 | 1126 | 1032 | diff | FgInsertAirlockBlock |
| 10b29340 | 333 | 354 | diff | FgInsertSafeAirlockBlock2 |
| 10b29490 | 60 | 58 | diff | FgMakeLabelInBlock |
| 10b294d0 | 53 | 53 | MATCH | FgFindBackArcDest |
| 10b29510 | 179 | 205 | diff | FgMergeBlock |
| 10b295d0 | 44 | 35 | diff | FgMakeGoto |
| 10b29600 | 1502 | 1495 | diff | FgMergeInterferenceInfo |
| 10b29be0 | 104 | 104 | MATCH | FgIsInvBranch |
| 10b29c50 | 119 | 116 | diff | FgOnePathToLabel |
| 10b29cd0 | 140 | 139 | diff | FgLabelHasFallThrough |
| 10b29d60 | 187 | 161 | diff | FgTupInterferesWithCCSetter |
| 10b29e20 | 112 | 96 | diff | FgTupInterferesWithJcc |
| 10b29e90 | 468 | 381 | diff | FgMdInstrsMatch |
| 10b2a070 | 98 | 35 | diff | FgPragmasMatch |
| 10b2a0e0 | 146 | 130 | diff | FgLowerSwitches |
| 10b2a180 | 197 | 168 | diff | FgRemoveDuplicateArcs |
| 10b2a250 | 105 | 105 | MATCH | FgSetBranchPassCount |
| 10b2a2c0 | 312 | 290 | diff | FgRelocateLabelsForMerge |
| 10b2a400 | 58 | 43 | diff | FgRemoveDeadRelocatedLabels |
| 10b2a440 | 493 | 450 | diff | FgRedirectTransfer |
| 10b2a630 | 366 | 317 | diff | FgBreakFallThrough2 |
| 10b2a7a0 | 51 | 2 | diff | FgFindBlock2 |
| 10b2a7e0 | 98 | 48 | diff | FgNumberArcs |
| 10b2a850 | 103 | 91 | diff | FgGetScopeGotoArc |
| 10b2a8c0 | 172 | 123 | diff | FgGetNextScopeExit |
| 10b2a970 | 669 | 618 | diff | FgFixScopeGotoFlow |
| 10b2ac10 | 691 | 606 | diff | FgUnFixScopeGotoFlow |
