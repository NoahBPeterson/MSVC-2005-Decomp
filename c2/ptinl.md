# ptinl.obj (partial inlining) first draft

All 71 functions of ptinl.obj are written in `src/c2/ptinl.c` in address order and the file compiles under `tools/ltcg.py` (0 errors). Not tuned for the byte match.

Build / check command:

    python3 tools/ltcg.py c2.dll src/c2/ptinl.c src/c2/bitvect.c --all-internal

Result: 71 of 71 compile, 2 MATCH (PtInlHasBigStackHelper, PtInlCGCycle), the rest diff. Per-function rows (VA, original bytes, ours, status):

```
10bc1510   457   340 diff  aligned 362  (ours 416 bytes, 119 vs 115 insns)  @PtInlInitialTest@4
10bc16e0   525   441 diff  aligned 834  (ours 464 bytes, 157 vs 134 insns)  @PtInlGetPartialInlineeShape@4
10bc18f0   269   239 diff  aligned 256  (ours 176 bytes, 83 vs 63 insns)  @PtInlCollectBUInfo@12
10bc1a00  1292  1237 diff  aligned 1227  (ours 624 bytes, 421 vs 225 insns)  @PtInlBUParamInfo@16
10bc1f10   871   800 diff  aligned 684  (ours 544 bytes, 278 vs 180 insns)  @PtInlProcessInlBlockForBenefit@20
10bc2280   554   525 diff  aligned 499  (ours 400 bytes, 175 vs 146 insns)  @PtInlProcessRmdrBlockForBenefit@16
10bc24b0    71    31 diff  aligned 36  (ours 73 bytes, 33 vs 33 insns)  @PtInlClrOverlappedSyms@8
10bc2500  3060  2908 diff  aligned 3300  (ours 992 bytes, 967 vs 321 insns)  @PtInlMakeInlineeCopy@20
10bc3100    52    52 diff  aligned 46  (ours 32 bytes, 19 vs 15 insns)  @PtInlCopyInlineeLabel@4
10bc3140   197   193 diff  aligned 137  (ours 160 bytes, 68 vs 59 insns)  @PtInlRetargetInlineeTransfer@4
10bc3210   154   141 diff  aligned 95  (ours 128 bytes, 52 vs 54 insns)  @PtInlRestoreOrigFunc@12
10bc32b0   117    14 diff  aligned 8  (ours 117 bytes, 50 vs 50 insns)  @PtInlEnumRmdrEntries@4
10bc3330    46     2 diff  aligned 10  (ours 46 bytes, 9 vs 9 insns)  @PtInlHasBigStack@4
10bc3360    31  MATCH  @PtInlHasBigStackHelper@4
10bc3380   383   327 diff  aligned 266  (ours 304 bytes, 116 vs 98 insns)  @PtInlEncodeDecodeShape@12
10bc3500    63     1 diff  aligned 5  (ours 63 bytes, 21 vs 21 insns)  @PtInlFindInitialPartialInlinee@8
10bc3540   466   436 diff  aligned 443  (ours 478 bytes, 144 vs 165 insns)  @PtInlFindInitialPartialInlineeAux@12
10bc3720   641   537 diff  aligned 503  (ours 496 bytes, 230 vs 178 insns)  @PtInlThwartedTup@12
10bc39b0    82  MATCH  @PtInlCGCycle@12
10bc3a10    93    75 diff  aligned 27  (ours 93 bytes, 39 vs 41 insns)  @PtInlFindInlineeTail@12
10bc3a70   303   266 diff  aligned 167  (ours 304 bytes, 105 vs 102 insns)  @PtInlFindOneInlineeTail@12
10bc3ba0   181    83 diff  aligned 96  (ours 181 bytes, 60 vs 60 insns)  @PtInlEstInstrCount@4
10bc3c60    57    44 diff  aligned 34  (ours 62 bytes, 26 vs 28 insns)  @PtInlFindRmdrEntry@4
10bc3ca0   133    22 diff  aligned 14  (ours 133 bytes, 55 vs 55 insns)  @PtInlMarkInlinedCallees@4
10bc3d30   255   243 diff  aligned 118  (ours 264 bytes, 80 vs 83 insns)  @PtInlProcessCallSite@12
10bc3e30    95    89 diff  aligned 83  (ours 95 bytes, 38 vs 42 insns)  @PtInlCGPathMixesSegments@8
10bc3e90    38    38 diff  aligned 8  (ours 40 bytes, 15 vs 15 insns)  @PtInlCGPathMixesPrecision@8
10bc3ec0  1200   916 diff  aligned 1065  (ours 1088 bytes, 356 vs 327 insns)  @PtInlComputeBenefit@4
10bc4370   394   301 diff  aligned 296  (ours 368 bytes, 128 vs 116 insns)  @PtInlGetInlinee@8
10bc4500   436   328 diff  aligned 492  (ours 416 bytes, 143 vs 145 insns)  @PtInlGetRemainder@4
10bc46c0   209   157 diff  aligned 77  (ours 214 bytes, 68 vs 69 insns)  @PtInlDoInlineeClosure@8
10bc47a0   733   702 diff  aligned 816  (ours 624 bytes, 265 vs 218 insns)  @PtInlDupInlineeBlock@8
10bc4a80   202   304 diff  aligned 233  (ours 323 bytes, 86 vs 124 insns)  @PtInlFixDupBlockFlow@8
10bc4b50    69    67 diff  aligned 62  (ours 64 bytes, 30 vs 31 insns)  @PtInlDeleteBlockStartEnd@4
10bc4ba0   504   371 diff  aligned 218  (ours 480 bytes, 158 vs 153 insns)  @PtInlDoRemainderClosure@8
10bc4da0   989   893 diff  aligned 892  (ours 656 bytes, 316 vs 223 insns)  @PtInlFinishInlinee@16
10bc5180  3349  3035 diff  aligned 3666  (ours 1424 bytes, 1031 vs 457 insns)  @PtInlFinishRemainder@12
10bc5ea0  3312  3044 diff  aligned 3234  (ours 1728 bytes, 1018 vs 537 insns)  @PtInlGenCall@32
10bc6b90   249   241 diff  aligned 200  (ours 112 bytes, 89 vs 48 insns)  @PtInlArgNeededAtEntry@8
10bc6c90   287   278 diff  aligned 327  (ours 240 bytes, 102 vs 90 insns)  @PtInlDeleteBlock@16
10bc6db0   159   155 diff  aligned 153  (ours 159 bytes, 66 vs 72 insns)  @PtInlKeepBlock@20
10bc6e50  1433  1221 diff  aligned 1681  (ours 1168 bytes, 438 vs 366 insns)  @PtInlProcessInstr@20
10bc73f0   121   118 diff  aligned 110  (ours 96 bytes, 52 vs 40 insns)  @PtInlRemoveExitGotos@4
10bc7470   441   419 diff  aligned 422  (ours 256 bytes, 145 vs 92 insns)  @PtInlReplaceExitGotos@4
10bc7630  2009  1869 diff  aligned 1824  (ours 1248 bytes, 661 vs 428 insns)  @PtInlUpdateEntryParamList@24
10bc7e10   382   335 diff  aligned 252  (ours 176 bytes, 123 vs 64 insns)  @PtInlFindRemainderParams@16
10bc7f90  1367  1314 diff  aligned 1755  (ours 640 bytes, 450 vs 224 insns)  @PtInlParamsGenKill@8
10bc84f0   230   221 diff  aligned 169  (ours 208 bytes, 78 vs 75 insns)  @PtInlSetEnclosingSym@8
10bc85e0   152    15 diff  aligned 36  (ours 152 bytes, 70 vs 70 insns)  @PtInlGetEnclosingSym@8
10bc8680  1243  1156 diff  aligned 1014  (ours 560 bytes, 401 vs 205 insns)  @PtInlIterateParamSets@4
10bc8b60  1658  1588 diff  aligned 1649  (ours 544 bytes, 532 vs 183 insns)  @PtInlGetMinParamSets@20
10bc91e0   986   842 diff  aligned 960  (ours 736 bytes, 316 vs 259 insns)  @PtInlCodeMotion@12
10bc95c0   208   167 diff  aligned 176  (ours 160 bytes, 64 vs 67 insns)  @PtInlCodeMotionEnd@8
10bc9690    69    42 diff  aligned 37  (ours 70 bytes, 35 vs 34 insns)  @PtInlCodeMotionPred@4
10bc96e0   618   513 diff  aligned 375  (ours 528 bytes, 199 vs 169 insns)  @PtInlCreateUniqueEntries@12
10bc9950   324   251 diff  aligned 200  (ours 327 bytes, 105 vs 103 insns)  @PtInlCollapseEntryPoints@12
10bc9aa0  1310  1254 diff  aligned 1170  (ours 544 bytes, 411 vs 193 insns)  @PtInlComputeReachingAddresses@4
10bc9fc0    99    62 diff  aligned 38  (ours 96 bytes, 43 vs 42 insns)  @PtInlCodeMotionCand@4
10bca030   198   196 diff  aligned 127  (ours 198 bytes, 79 vs 83 insns)  @PtInlCodeMotionCandTree@8
10bca100    52    38 diff  aligned 29  (ours 53 bytes, 19 vs 18 insns)  @PtInlIsConstantExpr@4
10bca140  1717  1672 diff  aligned 1644  (ours 528 bytes, 565 vs 192 insns)  @PtInlGetInstrEffect@12
10bca800   181   138 diff  aligned 130  (ours 144 bytes, 70 vs 70 insns)  @PtInlMovableExpr@12
10bca8c0   171   136 diff  aligned 157  (ours 128 bytes, 70 vs 60 insns)  @PtInlRedefdExpr@8
10bca970   612   548 diff  aligned 371  (ours 384 bytes, 206 vs 143 insns)  @PtInlRedefdTree@8
10bcabe0    94    92 diff  aligned 37  (ours 94 bytes, 40 vs 49 insns)  @PtInlCopyExprToAllSuccs@12
10bcac40   145    87 diff  aligned 58  (ours 144 bytes, 59 vs 67 insns)  @PtInlCopyExprOneBlock@8
10bcace0   570   470 diff  aligned 400  (ours 581 bytes, 188 vs 188 insns)  @PtInlPropAssertion@16
10bcaf20   305   262 diff  aligned 209  (ours 288 bytes, 98 vs 95 insns)  @PtInlAssertExpr@16
10bcb060   310   266 diff  aligned 321  (ours 272 bytes, 104 vs 96 insns)  @PtInlNewEntryBlock@8
10bcb1a0   147   147 diff  aligned 87  (ours 128 bytes, 61 vs 52 insns)  @PtInlRedirectDeadCondBranches@12
10bcb240   286   281 diff  aligned 194  (ours 287 bytes, 99 vs 108 insns)  @PtInlRedirect@12
```

## Caveats / guesses to verify

- The shared-header additions are in the `local declarations` block at the top of ptinl.c (BLOCKLIST, CGEDGE, PTINLBU, INLSAVINGS, CASENODE, EHFLAG, PTINLSSRLIST, globals, external prototypes).

- Argument guesses: InlMightInlineEntry(s, CurFunc); ValidateInlineeSwitches(f->entry->module, callee); FgNumberBlocksHelper(fg, entry, 0|1); FgBreakFallThrough(src, dst, src->end, f); PtInlGenCall 6th/7th args (pogoCount, mask); PtInlKeepBlock argument order; PogoInlineWarn 3rd arg 0.

- Switch case label offset +0x34 is read literally in PtInlRetargetInlineeTransfer (conflicts with il.h TCASE.label at 0x14).

- PtInlGetInlinee/GetRemainder are void here although c2sigs lists FUNC*.

- The later functions (UpdateEntryParamList .. Redirect: parameter dataflow, code motion, assertion propagation) were written from the decompile in condensed form: block/set field offsets (0x2c..0x48), the successor/predecessor-set roles in PtInlIterateParamSets, and the FgIsTransferTarget / FgMakeLabelInBlock argument roles are guesses. PtInlProcessInstr's operand rewrite is also approximate.

- Static helpers (not in the original, inlined there): PtInlWcsEq, PtInlBlockLabel, PtInlMakeArg, PtInlParamToAuto, PtInlNewParam, PtInlSetWithin, PtInlSetOverlapping.
