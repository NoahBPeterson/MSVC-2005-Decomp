# pogovalop.obj (c2.dll 14.00)

PGO value-profile code: switch expansion with profile counts, value probes, value checks, virtual-call speculation. First draft: 23 of 23 functions written and compiling, 1 MATCH.

Build:

    python3 tools/ltcg.py c2.dll src/c2/pogovalop.c src/c2/bitvect.c --all-internal

| va | function | status |
|---|---|---|
| 10cbac50 | PogoSwMakeSwitch | diff (394 aligned of 460) |
| 10cbae20 | PogoSwMarkSwitch | diff; TupAppendSrc source operand inferred |
| 10cbb090 | PogoAddValueProbe | diff |
| 10cbb0d0 | PogoValReadValueCounts | diff |
| 10cbb260 | PogoValReadValueCountsEx | diff |
| 10cbb460 | PogoSwExpandSwitches | diff; TupMakeBranch targets inferred |
| 10cbbb10 | PogoSwDeadSwitch | diff |
| 10cbbb90 | PogoSwUseProfileInfo | diff |
| 10cbbd20 | PogoSwUseTemplatedProfileInfo | diff |
| 10cbc500 | PogoSwAdjustForRemovedCase | diff |
| 10cbc540 | PogoSwFrequentCase | diff |
| 10cbc660 | PogoSwQuickSortCounts | diff |
| 10cbc790 | PogoSwSwapPC | diff |
| 10cbc7e0 | PogoSwExpandTemplate | MATCH |
| 10cbc840 | PogoSwAnnotateJumpTable | diff |
| 10cbc950 | PogoSwAdjustBinarySplit | diff |
| 10cbc9c0 | PogoLowerValueProbes | diff |
| 10cbcbe0 | PogoExpandValueProbes | diff |
| 10cbcc60 | PogoAnalyzeValueProbe | diff |
| 10cbce80 | PogoOptimizeValueProbes | diff |
| 10cbd080 | PogoInsertValueCheck | diff |
| 10cbd4a0 | PogoAnalyzeVCallProbe | diff |
| 10cbd750 | PogoInsertVCallCheck | diff (ours 2080 of 3747 bytes: the original open-codes many pool allocs) |

Notes:
- New types (casenode_st, tagPOGOVALUEPROBE, tagPROBEINFO value record, CALLSITE copy) and globals are in the "local declarations" block at the top of pogovalop.c, to merge into opt.h.
- Open-coded pool allocations (TupAlloc inlined) are written as TupAlloc(kind).
- Argument roles of TupMakeBranch targets, PogoSwMarkSwitch's TupAppendSrc operand, SzoInt64Switch, Sdu* helpers are inferred from Ghidra (marked [I]).
- PogoLowerValueProbes' jump table (Ghidra shows a call) is a switch on opcode giving the probe kind 8/5/6/7.
