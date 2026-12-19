# pogoopt.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/pogoopt.c: all 26 functions written and compiling; 0 MATCH (all diff; sizes within about 10% of the original except PogoOptDuplicateBlock and PogoOptBranchPairPeep).

Build:

    python3 tools/ltcg.py c2.dll src/c2/pogoopt.c src/c2/bitvect.c --all-internal

Notes:
- Hidden register arguments were taken from Ghidra's use of in_EAX/extraout_* plus the c2sigs prototypes; where the call sites could not be
  read the reading is marked [I] in the code. Known soft spots: the TupCmpLeafs arguments and the FgMakeGoto arguments in PogoOptPeeps
  (read as SRC of the two compares), the `anchor` block that PogoOptSeparateDeadTraces returns and PogoOptSeparateDeadCode takes
  (first block of the first separated trace), PogoOptTailDuplicate's third parameter (unused in the body; the caller passes
  instruction count * 200), the PogoOptBreakTailDupFallThrough operand roles (copy, original), and the PogoOptBranchPairPeep block
  numbering (stored in the TK_BLOCK tuple's +0x34 word).
- The trace record (0x20 bytes: next, first, last, f0c, i64 weight, flags) differs from the SESE region record pogosb.c also calls TRACE
  (0x14 bytes, flags at +0x10); here they are two types (tagTRACE, tagPOGOSESEREGION) and PogoOptSESETrace takes (FUNC*, region) as c2sigs says.
- PogoOptCodeMotion's two pool clears are freememInl(7) (c2.h).
- Counts: BLOCK.count (+0x190), ARC.count (+0x18) and the probe record behind a branch's x20 (+0x20 taken, +0x28 not taken, +0x10 type
  3 = no data, +0x4 type 0x12 = single-count record, +0x49 flags) are used through macros/AT64.
- Local types, macros and externs are in the "local declarations" block at the top of the .c, each tagged with the header it belongs in.

| VA | bytes | status | function |
|---|---|---|---|
| 10cac660 | 354 | diff | PogoOptBuildRuns |
| 10cac7d0 | 328 | diff | PogoOptPrepTraceFormation |
| 10cac920 | 427 | diff | PogoOptFormTracesCoreImpact |
| 10cacad0 | 697 | diff | PogoOptFindBestSuccessorFull |
| 10cacd90 | 673 | diff | PogoOptFindBestPredecessorFull |
| 10cad040 | 59 | diff | PogoOptSplitTraces |
| 10cad080 | 80 | diff | PogoOptTraceIsDead |
| 10cad0d0 | 351 | diff | PogoOptSeparateDeadTraces |
| 10cad230 | 224 | diff | PogoQuickSortBlocks |
| 10cad310 | 513 | diff | PogoOptReorderTracesImpactAffinityMod |
| 10cad520 | 394 | diff | PogoOptMoveBlock |
| 10cad6b0 | 1631 | diff | PogoOptTailDuplicate |
| 10cadd10 | 975 | diff | PogoOptScaleCounts |
| 10cae0e0 | 203 | diff | PogoOptBreakTailDupFallThrough |
| 10cae1b0 | 277 | diff | PogoOptNewBlock |
| 10cae2d0 | 224 | diff | PogoOptDuplicateBlock |
| 10cae3b0 | 473 | diff | PogoOptRemoveDeadCode |
| 10cae590 | 175 | diff | PogoOptCodeMotion |
| 10cae640 | 1117 | diff | PogoOptPeeps |
| 10caeaa0 | 795 | diff | PogoOptBranchPairPeep |
| 10caedc0 | 351 | diff | PogoOptSeparateDeadCode |
| 10caef20 | 275 | diff | PogoOptTotalTaken |
| 10caf040 | 1241 | diff | PogoOptSESETrace |
| 10caf520 | 100 | diff | PogoOptHotTrace |
| 10caf590 | 344 | diff | PogoOptCanonBlock |
| 10caf6f0 | 186 | diff | PogoOptCanonFlowGraph |
