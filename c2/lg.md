# lg.obj (c2.dll 14.00.50727.762, 0x10b85e10..0x10b87f82)

First-draft C for all 26 functions in `src/c2/lg.c`, in address order: the loop graph (finding natural and irreducible
loops, tail fix-up, break-block removal, zero-trip tests, exit blocks, landing and sink pads).

Build / compile check:

    python3 tools/ltcg.py c2.dll src/c2/lg.c src/c2/bitvect.c --all-internal

Result: 26 of 26 written, 26 compiling, 3 MATCH (LgMarkLoopBody, LgIsParentLoop, LgFindExitBlocks1).

## Notes
- No shared header was edited. The "local declarations" block of lg.c holds the macros (tuple/block shorthands, LOOPF_*
  and BLKF_* flag names), the lg.obj prototypes (c2sigs lg order) and the fg/pogo prototypes lg calls.
- Source parameter order follows c2sigs; the Ghidra C shows register order. Checked on the disassembly: LgFindLoops
  (f, changed-flag that is also LgBuildLoopGraph's x), LgUsefulZtripTest (f, loop, head, tail), LgHasZtripTest
  (loop, head), LgInvertBreak (second argument unused), FgMoveBlock (b, next, f).
- In LgFindLoops, x != 0 (also the zero-trip flag of LgBuildLoopGraph) means every reducible loop gets an empty
  preheader block of its own; LgZtripTest1 relies on that (it copies `pre->first->next->next ...`, i.e. the head's test
  it just moved into the preheader).
- The original inlined FgAddArc, TupAlloc, the FBV create/copy/or/compare loops and LgIsParentLoop; ours calls them.
- Unverified: the `all` argument of TupReplaceSwitchCaseTarget (0 here, read from the disassembly), the argument roles of
  PogoProbeZeroTripTest(f, jcc, jcc2), PogoLookupZTripBranchInfo's argument, the LOOP.flags bit names (bit 0 irreducible
  or EH, 2 EH inside, 1 zero-trip done: il.h only knows 0 and 2).

## Per function
| VA | size | ours | status | function |
|---|---|---|---|---|
| 10b85e10 | 126 | 172 | diff (aligned 120) | LgBuildLoopGraphMinimal |
| 10b85e90 | 665 | 768 | diff (aligned 830) | LgBuildLoopGraph |
| 10b86130 | 67 | 67 | diff (aligned 8) | LgFlowGraphMayHaveLoops |
| 10b86180 | 138 | 128 | diff (aligned 27) | LgB1ReachesB2Search |
| 10b86210 | 1974 | 1408 | diff (aligned 2065) | LgFindLoops |
| 10b869d0 | 53 | 53 | MATCH | LgMarkLoopBody |
| 10b86a10 | 92 | 92 | diff (aligned 8) | LgMarkNRFLoopBody |
| 10b86a70 | 582 | 432 | diff (aligned 844) | LgFindReachableGraph |
| 10b86cc0 | 88 | 88 | diff (aligned 5) | LgFreeReachInfoGraph |
| 10b86d20 | 49 | 52 | diff (aligned 30) | LgRemoveBreakBlocks |
| 10b86d60 | 434 | 446 | diff (aligned 283) | LgRemoveBreakBlocks1 |
| 10b86f20 | 42 | 42 | diff (aligned 6) | LgInvertBreak |
| 10b86f50 | 496 | 416 | diff (aligned 534) | LgFixupTails |
| 10b87140 | 24 | 24 | MATCH | LgIsParentLoop |
| 10b87160 | 49 | 52 | diff (aligned 30) | LgZtripTest |
| 10b871a0 | 1789 | 1520 | diff (aligned 1356) | LgZtripTest1 |
| 10b878a0 | 263 | 256 | diff (aligned 82) | LgHasZtripTest |
| 10b879b0 | 296 | 300 | diff (aligned 126) | LgUsefulZtripTest |
| 10b87ae0 | 48 | 48 | diff (aligned 10) | LgFindExitBlocks |
| 10b87b10 | 119 | 119 | MATCH | LgFindExitBlocks1 |
| 10b87b90 | 49 | 51 | diff (aligned 26) | LgMakeLandingPad |
| 10b87bd0 | 346 | 336 | diff (aligned 349) | LgMakeLandingPad1 |
| 10b87d30 | 123 | 125 | diff (aligned 121) | LgCanMakeLandingPad |
| 10b87db0 | 49 | 51 | diff (aligned 11) | LgMakeSinkPad |
| 10b87df0 | 274 | 272 | diff (aligned 248) | LgMakeSinkPad1 |
| 10b87f10 | 114 | 114 | diff (aligned 15) | LgDontDupLoopTest |
