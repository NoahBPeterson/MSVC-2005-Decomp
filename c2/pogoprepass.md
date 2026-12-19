# pogoprepass.obj: status

`src/c2/pogoprepass.c` holds all 38 functions of c2.dll's pogoprepass.obj (the PGO pre-pass: reads the PGD flow graph, counts and data sets into
CGNODE+0x5c, annotates counts, merges data sets along inline paths, computes the speed/size percentile, rewrites the PGD), in address order,
0x10cb0590 to 0x10cb4bdb (17,708 bytes). First draft: **all 38 written, all 38 compile, 0 MATCH.** The static function at 0x10cb4bc0 (a counted `_vswprintf_c_l`
wrapper) is `PogoPrepFormat`; LTCG inlined it into PogoPrepUpdateProfile so it does not appear as its own function. The shared headers are untouched; every new type
(PGINFO = CGNODE+0x5c, PGDS data set, PGN = BLOCK+0x24 record, PGARCREF, PGCASE, VALUEINFO, PGDFGREC), global and prototype is in the block headed
"local declarations: to merge into the shared headers" at the top of pogoprepass.c.

Known approximations: PogoPrepReadDataSets (hidden register arguments of the callees were reconstructed from the callers), PogoPrepUpdateProfile (Ghidra's
frame was muddled; the rewrite loop is reconstructed, its history-record layout is a guess), PogoPrepUpdatePercentile and PogoPrepDecideSizeSpeed (unrolled
in the original; written as plain loops).

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/pogoprepass.c src/c2/bitvect.c --all-internal
```

## Per function (aligned = aligned-instruction score; ours/orig instruction counts)

| VA | function | orig bytes | status | aligned | ours bytes | insns orig / ours |
|---|---|---|---|---|---|---|
| 10cb0590 | @PogoPrepInit@0 | 65 | diff | 30 | 64 | 14 / 19 |
| 10cb05e0 | @PogoPrepReadFG@0 | 1644 | diff | 1873 | 1600 | 508 / 493 |
| 10cb0c50 | @PogoPrepReadDataSets@4 | 1856 | diff | 2188 | 1840 | 537 / 533 |
| 10cb1390 | @PogoPrepInconsistencyAbort@4 | 75 | diff | 114 | 149 | 18 / 44 |
| 10cb13e0 | @PogoPrepPostRead@4 | 48 | diff | 12 | 57 | 17 / 21 |
| 10cb1410 | @PogoPrepLookupFG@16 | 101 | diff | 98 | 96 | 39 / 35 |
| 10cb1480 | @PogoPrepAnalyzeCallSites@4 | 957 | diff | 901 | 912 | 282 / 275 |
| 10cb1840 | @PogoPrepComputeStaticLiveInstDS@8 | 397 | diff | 347 | 463 | 133 / 155 |
| 10cb19d0 | @PogoPrepMassageSwitchInfo@4 | 294 | diff | 332 | 272 | 101 / 99 |
| 10cb1b00 | @PogoPrepCombineZeroTripCounts@4 | 476 | diff | 468 | 499 | 160 / 164 |
| 10cb1ce0 | @PogoPrepStaticInfo@8 | 591 | diff | 539 | 576 | 191 / 196 |
| 10cb1f30 | @PogoPrepDynamicInfo@0 | 644 | diff | 385 | 624 | 203 / 200 |
| 10cb21c0 | @PogoPrepDynamicInfoDataSet@8 | 343 | diff | 296 | 320 | 116 / 119 |
| 10cb2320 | @PogoPrepDeleteLayoutArcs@4 | 52 | diff | 2 | 52 | 21 / 21 |
| 10cb2360 | @PogoPrepOptimization@0 | 468 | diff | 11 | 468 | 138 / 138 |
| 10cb2540 | _FCmpNodeDynInstr | 65 | diff | 58 | 81 | 29 / 40 |
| 10cb2590 | @PogoPrepAllocateDataSet@8 | 136 | diff | 108 | 136 | 48 / 51 |
| 10cb2620 | @PogoPrepAnnotateDataSet@12 | 450 | diff | 590 | 416 | 147 / 149 |
| 10cb27f0 | @PogoPrepReadValueCounts@4 | 176 | diff | 115 | 182 | 61 / 61 |
| 10cb28a0 | @PogoPrepAnnotateFlowGraph@4 | 1084 | diff | 1507 | 1131 | 333 / 345 |
| 10cb2ce0 | @PogoPrepAnnotateBranches@4 | 107 | diff | 79 | 109 | 45 / 47 |
| 10cb2d50 | @PogoPrepAddDataSetArcs@12 | 606 | diff | 391 | 663 | 193 / 210 |
| 10cb2fb0 | @PogoPrepUpdatePercentile@12 | 965 | diff | 1009 | 1090 | 324 / 357 |
| 10cb3380 | @PogoPrepDecideSizeSpeed@0 | 849 | diff | 903 | 320 | 261 / 114 |
| 10cb36e0 | @PogoPrepDynInstPercentile@8 | 131 | diff | 85 | 131 | 54 / 58 |
| 10cb3770 | @PogoPrepCopyValueInfo@4 | 223 | diff | 106 | 232 | 70 / 73 |
| 10cb3850 | @PogoPrepMergeValueInfo@8 | 239 | diff | 61 | 250 | 91 / 95 |
| 10cb3940 | @PogoPrepGetCombinedValueInfoSize@8 | 143 | diff | 175 | 158 | 58 / 65 |
| 10cb39d0 | @PogoPrepCombineDataSetsOnPath@12 | 378 | diff | 545 | 539 | 137 / 181 |
| 10cb3b50 | @PogoPrepCopyDataSet@12 | 185 | diff | 243 | 185 | 69 / 77 |
| 10cb3c10 | @PogoPrepClearPGDDataSet@8 | 101 | diff | 180 | 96 | 34 / 44 |
| 10cb3c80 | @PogoPrepAddDataSet@12 | 552 | diff | 593 | 587 | 175 / 185 |
| 10cb3eb0 | @PogoPrepMergeValueProbes@16 | 454 | diff | 520 | 475 | 152 / 155 |
| 10cb4080 | @PogoPrepMergePGDDataSet@12 | 94 | diff | 73 | 94 | 36 / 44 |
| 10cb40e0 | @PogoPrepUpdateProfile@0 | 2264 | diff | 2837 | 1936 | 707 / 625 |
| 10cb49c0 | @PogoPrepOutputValueData@16 | 182 | diff | 149 | 195 | 71 / 70 |
| 10cb4a80 | @PogoPrepWriteLinearFlowInlinees@8 | 109 | diff | 67 | 110 | 39 / 37 |
| 10cb4af0 | @PogoPrepWritePartialInlinee@8 | 204 | diff | 192 | 128 | 74 / 46 |
| 10cb4bc0 | PogoPrepFormat (static) | 28 | written, inlined away (not in the probe) | | | |
