# inline.obj (src/c2/inline.c)

First draft of the inliner (F:\SP\vctools\compiler\utc\src\P2\inline.c), c2.dll cl 14.00 x86. 88 functions, all written, in original address order, all compiling; 11 byte-match.

Spec for the cost model and candidate rules: docs/c2/inline.md.

## Build

```
python3 tools/ltcg.py c2.dll src/c2/inline.c src/c2/bitvect.c --all-internal
```

## Status

MATCH = byte-identical; diff = compiles, bytes differ (the column shows ours vs original byte count where the tool reported it). No function is `not compiling` or `not written`.

| VA | bytes | function | status |
|---|---|---|---|
| 10b685f0 | 171 | InlCreateWarning@12 | diff (108 diff aligned 93 (ours 160 bytes, 53 vs 53 insns)) |
| 10b686a0 | 162 | InlEmitAllWarnings@0 | diff (44 diff aligned 30 (ours 160 bytes, 45 vs 45 insns)) |
| 10b68750 | 112 | InlInit@8 | diff (58 diff aligned 65 (ours 115 bytes, 30 vs 31 insns)) |
| 10b687c0 | 70 | InlSetConsts@0 | diff (1 diff aligned 2 (ours 70 bytes, 22 vs 22 insns)) |
| 10b68810 | 363 | InlInitUsrSetting@4 | diff (44 diff aligned 87 (ours 363 bytes, 73 vs 73 insns)) |
| 10b68980 | 156 | InlInitLtcgSetting@8 | diff (101 diff aligned 90 (ours 128 bytes, 41 vs 35 insns)) |
| 10b68a20 | 509 | InlInitNative@0 | MATCH |
| 10b68c20 | 535 | InlInitNativeByte@0 | MATCH |
| 10b68e40 | 720 | InlInitWvm@0 | MATCH |
| 10b69110 | 652 | Inline@4 | diff (358 diff aligned 264 (ours 608 bytes, 195 vs 191 insns)) |
| 10b693a0 | 35 | PosOfHighBit@8 | MATCH |
| 10b693d0 | 262 | ApproxMulDiv@24 | diff (264 diff aligned 393 (ours 269 bytes, 109 vs 110 insns)) |
| 10b694e0 | 829 | DoInline@24 | diff (679 diff aligned 722 (ours 907 bytes, 252 vs 281 insns)) |
| 10b69820 | 58 | ValidateInlineeSwitches@8 | diff (38 diff aligned 46 (ours 58 bytes, 18 vs 21 insns)) |
| 10b69a80 | 22 | GetCandidateEntry@4 | MATCH |
| 10b69aa0 | 170 | WarnForFailedInline@8 | diff (132 diff aligned 83 (ours 170 bytes, 56 vs 58 insns)) |
| 10b69b50 | 115 | InlMightInlineEntry@8 | diff (102 diff aligned 76 (ours 80 bytes, 39 vs 33 insns)) |
| 10b69bd0 | 399 | InlCallTupleIsCandidate@20 | diff (278 diff aligned 80 (ours 384 bytes, 121 vs 124 insns)) |
| 10b69d60 | 297 | InlCallTupleIsPtInlCandidate@16 | diff (230 diff aligned 71 (ours 306 bytes, 101 vs 103 insns)) |
| 10b69e90 | 423 | ShouldInlineCallTuple@32 | diff (346 diff aligned 408 (ours 423 bytes, 148 vs 151 insns)) |
| 10b69860 | 534 | ConsiderCandidate@40 | diff (467 diff aligned 447 (ours 544 bytes, 185 vs 186 insns)) |
| 10b6a040 | 1416 | InlCallGraphDecision@16 | diff (1099 diff aligned 1418 (ours 1526 bytes, 428 vs 474 insns)) |
| 10b6a5d0 | 190 | InlMergeActualFormalPres@4 | diff (167 diff aligned 136 (ours 196 bytes, 68 vs 71 insns)) |
| 10b6a690 | 84 | InlBadCandidate@16 | diff (61 diff aligned 39 (ours 84 bytes, 28 vs 27 insns)) |
| 10b6a6f0 | 364 | InlBadSegmentCrossing@8 | diff (249 diff aligned 127 (ours 320 bytes, 119 vs 108 insns)) |
| 10b6a860 | 1574 | InlInvariantArgs@4 | diff (1397 diff aligned 2179 (ours 1456 bytes, 484 vs 438 insns)) |
| 10b6ae90 | 820 | InlBenefit@16 | diff (730 diff aligned 590 (ours 736 bytes, 242 vs 220 insns)) |
| 10b6b1d0 | 311 | InlBenefitForScope@20 | diff (286 diff aligned 207 (ours 314 bytes, 112 vs 109 insns)) |
| 10b6b310 | 111 | GetCandidateInsertionPoint@12 | diff (89 diff aligned 30 (ours 111 bytes, 34 vs 35 insns)) |
| 10b6b380 | 109 | EntryHasReturnUDT@4 | diff (4 diff aligned 10 (ours 109 bytes, 51 vs 51 insns)) |
| 10b6b3f0 | 1157 | PrepareInlinee@32 | diff (944 diff aligned 896 (ours 1191 bytes, 357 vs 362 insns)) |
| 10b6b880 | 53 | InlSetParentFlags@24 | MATCH |
| 10b6b8c0 | 74 | InlCheckInlineeAttribs@24 | diff (44 diff aligned 14 (ours 74 bytes, 23 vs 23 insns)) |
| 10b6b910 | 53 | InlCheckInlineeAttribsPostCanon@16 | diff (33 diff aligned 25 (ours 48 bytes, 14 vs 22 insns)) |
| 10b6b950 | 698 | GetInlinee@28 | diff (470 diff aligned 846 (ours 640 bytes, 201 vs 193 insns)) |
| 10b6bc10 | 131 | InlArgumentsTypeMatch@8 | diff (123 diff aligned 132 (ours 128 bytes, 52 vs 64 insns)) |
| 10b6bca0 | 758 | ShouldInlineInlinee@28 | diff (641 diff aligned 399 (ours 736 bytes, 243 vs 236 insns)) |
| 10b6bfa0 | 415 | PropagateFlags@8 | diff (337 diff aligned 268 (ours 415 bytes, 91 vs 91 insns)) |
| 10b6c140 | 257 | InlFixLDOBJ@4 | diff (222 diff aligned 155 (ours 256 bytes, 84 vs 92 insns)) |
| 10b6c250 | 1300 | InlFixMBAllocs@16 | diff (1206 diff aligned 913 (ours 1216 bytes, 410 vs 391 insns)) |
| 10b6c770 | 2241 | InlineInlinee@28 | diff (1996 diff aligned 1521 (ours 1824 bytes, 715 vs 594 insns)) |
| 10b6d040 | 317 | CreateOpInlineArg@4 | diff (301 diff aligned 261 (ours 304 bytes, 106 vs 116 insns)) |
| 10b6d180 | 190 | InlIsNormalCall@4 | diff (192 diff aligned 250 (ours 211 bytes, 72 vs 78 insns)) |
| 10b6d240 | 170 | UsesMBArg@4 | diff (184 diff aligned 71 (ours 191 bytes, 64 vs 69 insns)) |
| 10b6d2f0 | 1342 | GetInlineCandidates@16 | diff (1203 diff aligned 993 (ours 1342 bytes, 415 vs 417 insns)) |
| 10b6d830 | 306 | RemoveBESyms@8 | diff (265 diff aligned 131 (ours 288 bytes, 114 vs 110 insns)) |
| 10b6d970 | 229 | MergeSymTab@8 | diff (174 diff aligned 63 (ours 229 bytes, 71 vs 71 insns)) |
| 10b6da60 | 1033 | BuildArgMap@12 | diff (983 diff aligned 1216 (ours 1045 bytes, 314 vs 316 insns)) |
| 10b6de70 | 1384 | ExamineInlinee@12 | diff (1250 diff aligned 1363 (ours 1384 bytes, 443 vs 442 insns)) |
| 10b6e3e0 | 236 | CanMoveReturnExpr@12 | diff (229 diff aligned 229 (ours 236 bytes, 93 vs 98 insns)) |
| 10b6e4d0 | 406 | UseCallDst@12 | diff (368 diff aligned 377 (ours 368 bytes, 131 vs 123 insns)) |
| 10b6e670 | 2499 | ActualsToFormals@24 | diff (2427 diff aligned 2545 (ours 1056 bytes, 792 vs 342 insns)) |
| 10b6f040 | 732 | RewriteFormal@12) | diff (575 diff aligned 802 (ours 732 bytes, 267 vs 259 insns) @RewriteFormal@16 (bound by base: original) |
| 10b6f320 | 234 | RewriteFormals@4 | diff (169 diff aligned 89 (ours 234 bytes, 83 vs 89 insns)) |
| 10b6f410 | 1548 | CleanupInlinee@20 | diff (1357 diff aligned 1964 (ours 1344 bytes, 473 vs 420 insns)) |
| 10b6fa20 | 114 | MoveExpr@8 | diff (97 diff aligned 27 (ours 112 bytes, 46 vs 52 insns)) |
| 10b6faa0 | 188 | CanAvoidTempCopy@8 | diff (185 diff aligned 190 (ours 202 bytes, 71 vs 74 insns)) |
| 10b6fb60 | 588 | SubstituteReturnExpr@8 | diff (501 diff aligned 755 (ours 592 bytes, 223 vs 209 insns)) |
| 10b6fdb0 | 123 | TreeKilledBetween@12 | diff (72 diff aligned 8 (ours 127 bytes, 55 vs 56 insns)) |
| 10b6fdb0 | 123 | MovingTreeKilledBetween@12 | diff (123 diff aligned 121 (ours 16 bytes, 55 vs 12 insns)) |
| 10b6fe30 | 67 | KilledBetween@12 | diff (2 diff aligned 4 (ours 67 bytes, 27 vs 27 insns)) |
| 10b6fe80 | 260 | InstrKills@8 | diff (225 diff aligned 198 (ours 256 bytes, 113 vs 125 insns)) |
| 10b6ff90 | 175 | RecursiveInstrKills@8 | diff (140 diff aligned 72 (ours 177 bytes, 76 vs 75 insns)) |
| 10b70040 | 57 | KilledOrRefdBetween@12 | MATCH |
| 10b70080 | 286 | InstrKillsOrRefs@8 | diff (296 diff aligned 286 (ours 303 bytes, 127 vs 122 insns)) |
| 10b701a0 | 155 | CallKilledBetween@8 | diff (150 diff aligned 78 (ours 144 bytes, 62 vs 62 insns)) |
| 10b70240 | 98 | MoveBlkends@12 | diff (81 diff aligned 76 (ours 96 bytes, 36 vs 36 insns)) |
| 10b702b0 | 286 | NumActualAddresses@12 | diff (228 diff aligned 388 (ours 296 bytes, 99 vs 101 insns)) |
| 10b703d0 | 329 | NumCanSubstituteActualAddresses@8 | diff (294 diff aligned 399 (ours 329 bytes, 116 vs 121 insns)) |
| 10b70520 | 599 | SubstituteActualAddresses@8 | diff (429 diff aligned 457 (ours 616 bytes, 186 vs 190 insns)) |
| 10b70780 | 90 | AsmReachesExit@4 | diff (89 diff aligned 73 (ours 100 bytes, 36 vs 39 insns)) |
| 10b707e0 | 137 | FlagAsmAliasedVars@4 | diff (115 diff aligned 108 (ours 128 bytes, 59 vs 54 insns)) |
| 10b70870 | 595 | InlineeIsTooBig@12 | diff (589 diff aligned 672 (ours 644 bytes, 191 vs 208 insns)) |
| 10b70ad0 | 122 | InlGetMaxLoopSize@4 | diff (44 diff aligned 28 (ours 125 bytes, 57 vs 58 insns)) |
| 10b70b50 | 647 | InlCollectInfo@4 | diff (524 diff aligned 573 (ours 624 bytes, 197 vs 189 insns)) |
| 10b70de0 | 2221 | InlCollectBlockCmpInfo@28 | diff (2041 diff aligned 2313 (ours 1776 bytes, 660 vs 528 insns)) |
| 10b71690 | 149 | InlNewParamCmpTable@8 | diff (143 diff aligned 38 (ours 158 bytes, 54 vs 56 insns)) |
| 10b71730 | 352 | InlParamBasedLeafHelper@16 | diff (292 diff aligned 388 (ours 356 bytes, 143 vs 150 insns)) |
| 10b71890 | 31 | InlParamBasedSrc@16 | MATCH |
| 10b718b0 | 44 | InlGetSymParamNumber@8 | diff (43 diff aligned 17 (ours 44 bytes, 17 vs 22 insns)) |
| 10b718e0 | 47 | InlGetParamNumber@8 | diff (46 diff aligned 23 (ours 47 bytes, 18 vs 23 insns)) |
| 10b71910 | 257 | InlCanInlineDllImport@8 | diff (173 diff aligned 258 (ours 256 bytes, 95 vs 106 insns)) |
| 10b71a20 | 126 | InlFixRelativeCmpSize@12 | diff (19 diff aligned 37 (ours 126 bytes, 47 vs 47 insns)) |
| 10b71aa0 | 89 | InlXmmfyCollectInlineeInfo@8 | diff (85 diff aligned 15 (ours 89 bytes, 38 vs 38 insns)) |
| 10b71b00 | 196 | InlXmmfyCollectInlinerInfo@8 | diff (190 diff aligned 97 (ours 176 bytes, 72 vs 77 insns)) |
| 10b71bd0 | 19 | InlCollectCallRegPres@12 | MATCH |
| 10b71bf0 | 78 | InlGetCalleeRegPres@4 | MATCH |
| 10b71c40 | 78 | InlGetCalleeMaxLifeTimes@4 | MATCH |

## Notes and weak spots

- Prototypes follow the 15.00 names from tools/c2sigs.py. 14.00 passes many arguments in hidden registers, so a few parameter orders are decided from the Ghidra output and the callers (ActualsToFormals, CleanupInlinee, UseCallDst, CanMoveReturnExpr, InlineeIsTooBig, BuildArgMap, MoveBlkends).
- Fields il.h does not name yet are reached through `IFLD(p, T, off)` raw accessors; the `local declarations` block at the top of inline.c lists every new type, global and prototype to merge into the shared headers.
- Rough transliterations that need a second pass against the disassembly: InlFixMBAllocs, InlineInlinee (the return-value plumbing and the placement of the OPINLINESTART/END pragmas), ActualsToFormals, CleanupInlinee, ExamineInlinee, InlCollectBlockCmpInfo, GetInlineCandidates (operand-stack counter), InlBenefit (flag != 0 branch), UseCallDst.
- The warning number InlineInlinee passes to InlCreateWarning (0x2cb) and the one in Inline() (0x2c7) are inferred, not checked.
- MovingTreeKilledBetween and TreeKilledBetween share VA 10b6fdb0 (identical-COMDAT fold); here the first is a wrapper.
- `DropActualLeaf` is a static helper that factors out a block ActualsToFormals repeats three times; it has no counterpart in the original.
