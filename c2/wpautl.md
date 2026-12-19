# wpautl.obj: status

`src/c2/wpautl.c` holds all 72 functions of c2.dll's wpautl.obj (0x10c00b10 to 0x10c047c3, 15,084 bytes; 73 symbols,
`WpaAddSymToList` and `WpaAddSymbolToList` share one code body at 0x10c04640). Whole-program-analysis utilities:
restrict / no-alias / global-constant tests, the per-parameter facts kept in the call-graph node (restrict, constant,
range, memory-reference alignment), their `*Use` functions that emit assignments / OPASSUME tuples, and range-based
compare folding (`WpaRangeGlobopt`).

First draft written from Ghidra's C: **all 72 compile; 18 MATCH** (19 symbol rows). No shared header was edited; the new types
(WPACONSTINFO, CONSTPARAMINFO, CONSTGLOBINFO, WPARANGEDESC, WPARANGEPARAMINFO, PARAMMEMO, CGNODE field macros) and
externs sit in the `local declarations: to merge into the shared headers` block at the top of the .c.

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/wpautl.c src/c2/bitvect.c --all-internal
```

Output: work/decomp/wpautl_build.txt.

## Per function

| VA | size | function | status |
|---|---|---|---|
| 10c00b10 | 487 | WpaMemorizeParamInfo | diff (546 aligned) |
| 10c00d00 | 54 | WpaEntryIsInWPAScope | MATCH |
| 10c00d40 | 47 | WpaEntryIsTrackable | MATCH |
| 10c00d70 | 119 | WpaTupIsRestrictCall | MATCH |
| 10c00df0 | 94 | WpaTupIsNoAliasCall | MATCH |
| 10c00e50 | 60 | WpaSymIsGlobal | diff (57 aligned) |
| 10c00e90 | 48 | WpaSymIsSafe | diff (22 aligned) |
| 10c00ec0 | 99 | WpaSymIsHiddenParam | diff (82 aligned) |
| 10c00f30 | 78 | WpaIsCtorThisParam | diff (49 aligned) |
| 10c00f80 | 77 | WpaIsRestrictByDesignParam | diff (160 aligned) |
| 10c00fd0 | 112 | WpaSymCanBeRestrict | diff (14 aligned) |
| 10c01040 | 27 | WpaTupCanConsiderRestrictSym | MATCH |
| 10c01060 | 33 | WpaTupCanBeRestrictSym | MATCH |
| 10c01090 | 81 | WpaSymIsRestrict | diff (26 aligned) |
| 10c010f0 | 19 | WpaSetSymNoRestrict | MATCH |
| 10c01110 | 120 | WpaSymbolCanBeGlobConst | diff (59 aligned) |
| 10c01190 | 73 | WpaSymbolIsGlobConst | diff (6 aligned) |
| 10c011e0 | 139 | WpaChkCallCG | diff (39 aligned) |
| 10c01270 | 76 | WpaGet_SS_EEIPSAFEGLOBALNOTKILLED | MATCH |
| 10c012c0 | 69 | WpaGet_SS_EEIPKILLEDSAFEGLOBS | MATCH |
| 10c01310 | 109 | WpaCallAccessUnaliasedGlobal | diff (53 aligned) |
| 10c01380 | 26 | WpaCallHasUnknownUnaliasedSideEffect | diff (1 aligned) |
| 10c013a0 | 62 | WpaEntryAlmostRestrictParamInfo | diff (11 aligned) |
| 10c013e0 | 42 | WpaCallParamIsAlmostRestrict | diff (1 aligned) |
| 10c01410 | 507 | WpaInitialOptsAndSetup | diff (692 aligned) |
| 10c01610 | 93 | WpaRemoveNoiseTuples | diff (26 aligned) |
| 10c01670 | 58 | WpaSimulateWrnEmitWarnings | diff (17 aligned) |
| 10c016b0 | 34 | WpaEntryRestrictParamInfo | diff (14 aligned) |
| 10c016e0 | 78 | WpaWpaParamIsRestrict | diff (18 aligned) |
| 10c01730 | 652 | WpaGenConstGlobInfoUse | diff (579 aligned) |
| 10c019c0 | 279 | WpaGenRangeAssume | diff (144 aligned) |
| 10c01ae0 | 486 | WpaGenEntryPointConstGlobInfoUse | diff (437 aligned) |
| 10c01cd0 | 91 | WpaKillImplicitConstGlobs | diff (8 aligned) |
| 10c01d30 | 232 | WpaCompressConstGlobInfo | diff (79 aligned) |
| 10c01e20 | 42 | WpaClearRangeParamInfo | MATCH |
| 10c01e50 | 135 | WpaWpaParamHasRange | MATCH |
| 10c01ee0 | 324 | WpaSetRange | diff (415 aligned) |
| 10c02030 | 711 | WpaSetRangeHelper | diff (841 aligned) |
| 10c02300 | 516 | WpaSetSwitchRange | diff (555 aligned) |
| 10c02510 | 101 | WpaEqualCondition | diff (38 aligned) |
| 10c02580 | 78 | WpaCheckRangesForConst | diff (93 aligned) |
| 10c025d0 | 222 | WpaConstInRange | diff (276 aligned) |
| 10c026b0 | 86 | WpaCheckRangesInRange | diff (59 aligned) |
| 10c02710 | 368 | WpaNormalizeRange | diff (303 aligned) |
| 10c02880 | 395 | WpaRangeInRange | diff (513 aligned) |
| 10c02a10 | 246 | WpaSetRangeDesc | MATCH |
| 10c02b10 | 31 | WpaGetRangeParameterInfo | MATCH |
| 10c02b30 | 453 | WpaCompressRangeParamInfo | diff (426 aligned) |
| 10c02d00 | 78 | WpaParamIsConstProped | diff (8 aligned) |
| 10c02d50 | 441 | WpaGetSSARangeInfo | diff (155 aligned) |
| 10c02f10 | 143 | WpaRangeCanSkipConvert | diff (50 aligned) |
| 10c02fa0 | 592 | WpaGenRangeParamInfoUse | diff (516 aligned) |
| 10c031f0 | 310 | WpaGenRangeFromAssume | diff (163 aligned) |
| 10c03330 | 537 | WpaRangeGlobopt | diff (284 aligned) |
| 10c03550 | 189 | WpaMakeCmpTautology | diff (66 aligned) |
| 10c03610 | 609 | WpaAnalyzeConstInfo | diff (527 aligned) |
| 10c03880 | 20 | WpaClearConstParamInfo | MATCH |
| 10c038a0 | 140 | WpaWpaParamIsConst | MATCH |
| 10c03930 | 228 | WpaCompressConstParamInfo | diff (86 aligned) |
| 10c03a20 | 2484 | WpaGenConstParamInfoUse | diff (2608 aligned) |
| 10c043e0 | 78 | WpaEqualConstInfo | diff (45 aligned) |
| 10c04430 | 52 | WpaSbvOrDestructive | diff (43 aligned) |
| 10c04470 | 37 | WpaSbvSetBit | diff (38 aligned) |
| 10c044a0 | 19 | WpaSbvTestBit | MATCH |
| 10c044c0 | 218 | WpaCompressMemRefAlignParamInfo | diff (305 aligned) |
| 10c045a0 | 69 | WpaGetFormalParamPos | diff (18 aligned) |
| 10c045f0 | 80 | WpaGetActualParamPos | diff (22 aligned) |
| 10c04640 | 26 | WpaAddSymbolToList | MATCH |
| 10c04640 | 26 | WpaAddSymToList | MATCH |
| 10c04660 | 24 | WpaSymIsListMember | MATCH |
| 10c04680 | 86 | WpaTupIsCtorCall | diff (28 aligned) |
| 10c046e0 | 229 | WpaIsWvmRestrictCall | diff (151 aligned) |

## Notes / known doubts

- Argument order of `WpaSetRangeHelper` follows Ghidra / the 14.00 code (c, &cc, var, &lo, &hi, &swapped); c2sigs.py's 15.00 prototype differs.
- `TupMakeTmpQuestion`'s arguments in `WpaGenRangeAssume` are a guess (Ghidra shows `*(cmp+0x2c)` twice).
- `WpaGenConstParamInfoUse` (ours 1664 bytes vs 2484) is the least faithful: the asm-block/call-through-parameter scan and the
  conversion temp were reconstructed from a tangled decompile, and the helper constructors (WpaMake*Leaf) are not in the original,
  which inlined TupAlloc and the free-list pops by hand.
- `WpaGetSSARangeInfo` / `WpaAnalyzeConstInfo`: leaf+0x10 is treated as the SSA definition tuple (LEAF_SSADEF); the field is not named in il.h.
- Data globals `WpaConstInfoTab` (0x10d434e0), `WpaRangeConstTab` (0x10d434e4), `WpaRangeTab` (0x10d434e8) are extern; owner module not determined.
- Helpers WpaFindEntryTuple / WpaFindBlkStart / WpaCallee are file-scope and inlined in the original.

