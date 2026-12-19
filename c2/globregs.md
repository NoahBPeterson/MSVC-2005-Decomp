# globregs.obj

First-draft C for all 42 functions of the Grg (global register candidate) pass: `src/c2/globregs.c`.

Build command:

    python3 tools/ltcg.py c2.dll src/c2/globregs.c src/c2/bitvect.c --all-internal

All 42 functions compile; 7 MATCH. The rest are `diff` (original bytes / ours bytes in the table).

| VA | function | original bytes | status |
|---|---|---|---|
| 10b562b0 | GrgMarkDummyGlobreg | 37 | MATCH |
| 10b562e0 | GrgIdentifyCandidates | 267 | diff (ours 268 bytes, 77 vs 75 insns) |
| 10b563f0 | Globregs | 720 | diff (ours 811 bytes, 202 vs 231 insns) |
| 10b566c0 | GrgCollectEnterKilledLocal | 62 | diff (ours 62 bytes, 20 vs 21 insns) |
| 10b56700 | GrgRewriteImmedAsReg | 484 | diff (ours 464 bytes, 159 vs 156 insns) |
| 10b568f0 | EnumerateSymbols | 644 | diff (ours 660 bytes, 191 vs 196 insns) |
| 10b56b80 | GrgAvoidFpEnterloads | 922 | diff (ours 768 bytes, 281 vs 239 insns) |
| 10b56f20 | ReachingOccurGenKill | 3392 | diff (ours 3556 bytes, 1053 vs 1090 insns) |
| 10b57c60 | GrgAvoidLousyLoadsInLoops | 312 | diff (ours 335 bytes, 96 vs 104 insns) |
| 10b57da0 | GrgPropagateSetsForwards | 559 | diff (ours 496 bytes, 181 vs 158 insns) |
| 10b57fd0 | GrgPropagateSetsBackwards | 544 | diff (ours 496 bytes, 174 vs 159 insns) |
| 10b581f0 | AvoidAirlocks | 773 | diff (ours 1174 bytes, 236 vs 346 insns) |
| 10b58500 | GetEnterInsertPoint | 327 | diff (ours 375 bytes, 111 vs 124 insns) |
| 10b58650 | CanExtendLiveness | 98 | MATCH |
| 10b586c0 | CanExtendLivenessAux | 223 | diff (ours 226 bytes, 77 vs 78 insns) |
| 10b587a0 | DoExtendLiveness | 94 | diff (ours 94 bytes, 28 vs 28 insns) |
| 10b58800 | DoExtendLivenessAux | 212 | diff (ours 215 bytes, 72 vs 73 insns) |
| 10b588e0 | Enterloads | 2620 | diff (ours 2884 bytes, 844 vs 904 insns) |
| 10b59320 | GrgAirlockEnterloads | 1202 | diff (ours 1466 bytes, 348 vs 428 insns) |
| 10b597e0 | UndoRegCandidate | 456 | diff (ours 588 bytes, 153 vs 195 insns) |
| 10b599b0 | GrgChangeRegToImmed | 105 | diff (ours 105 bytes, 38 vs 46 insns) |
| 10b59a20 | ComputeLifetimes | 3788 | diff (ours 4048 bytes, 1185 vs 1193 insns) |
| 10b5a8f0 | NewLifetime | 119 | diff (ours 122 bytes, 36 vs 37 insns) |
| 10b5a970 | SetUpSyms | 612 | diff (ours 616 bytes, 198 vs 180 insns) |
| 10b5abe0 | CreateGlobregs | 612 | diff (ours 758 bytes, 179 vs 221 insns) |
| 10b5ae50 | RewriteAsGlobregs | 2152 | diff (ours 1856 bytes, 674 vs 543 insns) |
| 10b5b6c0 | RewriteNewBLTsAsGlobregs | 229 | diff (ours 229 bytes, 79 vs 82 insns) |
| 10b5b7b0 | GrgNewGlobreg | 222 | diff (ours 222 bytes, 63 vs 64 insns) |
| 10b5b890 | GrgGetOpeqDst | 24 | diff (ours 24 bytes, 10 vs 10 insns) |
| 10b5b8b0 | InitLoopRefdSyms | 409 | diff (ours 503 bytes, 129 vs 159 insns) |
| 10b5ba50 | LoopSharesExits | 78 | MATCH |
| 10b5baa0 | LoopTailsBadFlow | 78 | MATCH |
| 10b5baf0 | PropagateRefsUp | 42 | MATCH |
| 10b5bb20 | GrgUpdateLoopRefs | 139 | diff (ours 96 bytes, 56 vs 44 insns) |
| 10b5bbb0 | CanRemoveDeadDef | 514 | diff (ours 416 bytes, 177 vs 156 insns) |
| 10b5bdc0 | FindMapSym | 376 | diff (ours 336 bytes, 125 vs 123 insns) |
| 10b5bf40 | IsSymRefd | 50 | MATCH |
| 10b5bf80 | GrgSetLineNum | 88 | diff (ours 88 bytes, 28 vs 32 insns) |
| 10b5bfe0 | GrgKillerTuple | 103 | MATCH |
| 10b5c050 | GrgImmedTupleHash | 103 | diff (ours 96 bytes, 37 vs 44 insns) |
| 10b5c0c0 | GrgFindNearestDominator | 151 | diff (ours 177 bytes, 60 vs 67 insns) |
| 10b5c160 | GrgSpillCheapSyms | 2649 | diff (ours 2208 bytes, 799 vs 668 insns) |

## Notes

- Ghidra drops arguments passed in eax/ecx/edx under LTCG; the elided SBV arguments were reconstructed from the disassembly (Sbv* helpers are `(src, dst)`), but several are guesses, notably in ComputeLifetimes (second half: predecessor lifetime joining), GrgSpillCheapSyms, RewriteAsGlobregs and Enterloads.
- Signatures of CmdInit, CmdIdentifyImmedCandidates, CmdCanChangeSymToReg, CmdCanEnregImmed, CmdFlagOpeq, FPMNeedToStoreToRound, LoLowerTuple, FgIsTransferTarget, FgChangeSink are inferred and declared in the local block at the top of the .c (to merge into the headers).
- SYMVINFO (SYM+0x34) is assumed 0x18 bytes; its num/fields/nDefs/lives/lastDef/curLife fields are named from use.
- LOOP.subsume doubles as the SingleBlockLoops list link (cast), as in the original.
- SSR_FUNC+0xb4 is read through the SSRF_CONV macro (private-convention flag).
