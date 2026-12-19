# wpatd.obj (src/c2/wpatd.c)

Whole-program-analysis top-down pass: WpaTopDown, the per-function entry set-up and SSA preparation, the restrict
definition/use tests, SSA constant propagation, and the per-call-site collectors for restrict / constant / range
parameters and constant globals. 27 functions, 12720 bytes.

First draft written from Ghidra's C plus disassembly spot checks: **all 27 written, all 27 compile, 0 MATCH.** No shared
header was edited; new types (WPACONSTINFO, CONSTPARAMINFO, CONSTGLOBINFO, WPARANGEPARAMINFO, BESYMLIST, ENTRYLIST,
WPASUMMARY, SSAUSEVEC), CGNODE / SSR / SYM / leaf field macros, globals and callee prototypes are in the
`local declarations: to merge into the shared headers` block at the top of the .c.

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/wpatd.c src/c2/bitvect.c --all-internal
```

Output: work/decomp/wpatd_build.txt.

## Per function

| VA | size | function | status |
|---|---|---|---|
| 10bfd8b0 | 878 | WpaTopDown | diff (338 aligned) |
| 10bfdc20 | 202 | WpaTDProcessFunc | diff (88 aligned) |
| 10bfdcf0 | 784 | WpaTDEnterFunc | diff (653 aligned) |
| 10bfe000 | 257 | WpaTDCollectOriginallyRefdScalars | diff (227 aligned) |
| 10bfe110 | 715 | WpaTDEnterTupList | diff (629 aligned) |
| 10bfe3e0 | 258 | WpaTDMakeAsmConserv | diff (146 aligned) |
| 10bfe4f0 | 317 | WpaTDTupChangeSymAddrSrcToSymSrc | diff (259 aligned) |
| 10bfe630 | 1734 | WpaTDPrepareSSA | diff (1985 aligned) |
| 10bfed00 | 476 | WpaTDCollectSSABasedInfo | diff (323 aligned) |
| 10bfeee0 | 203 | WpaTDPrepareFuncForRangePropAnalysis | diff (110 aligned) |
| 10bfefb0 | 483 | WpaTDProcessDefinitions | diff (264 aligned) |
| 10bff1a0 | 586 | WpaTDProcessUses | diff (333 aligned) |
| 10bff3f0 | 128 | WpaTDOpargIsRestrict | diff (46 aligned) |
| 10bff470 | 312 | WpaTDIsAssignedSafeValueOnly | diff (69 aligned) |
| 10bff5b0 | 56 | WpaTDCheckVolatileMemRefBase | diff (38 aligned) |
| 10bff5f0 | 214 | WpaTDSetNotRestrictAddrExprChain | diff (72 aligned) |
| 10bff6d0 | 349 | WpaTDTupUsedInRestrictSafeContextOnly | diff (103 aligned) |
| 10bff830 | 55 | WpaTDSingleUsedSSADst | diff (24 aligned) |
| 10bff870 | 88 | WpaTDInstrHasNoAlivePtrResults | diff (3 aligned) |
| 10bff8d0 | 806 | WpaSSAConstPropOptOnFly | diff (848 aligned) |
| 10bffc00 | 780 | WpaCollectCallRestrictParamInfo | diff (503 aligned) |
| 10bfff10 | 361 | WpaCollectCallRangeParamInfo | diff (175 aligned) |
| 10c00080 | 1216 | WpaCollectCallConstParamInfo | diff (1261 aligned) |
| 10c00540 | 484 | WpaCollectCallConstGlobInfo | diff (339 aligned) |
| 10c00730 | 77 | WpaLeafIsSSAGlobArg | diff (6 aligned) |
| 10c00780 | 75 | WpaFindSSAGlobArgInCall | diff (21 aligned) |
| 10c007d0 | 826 | WpaShuffleParamNum | diff (771 aligned) |

## Notes and blockers

- Callees outside this module (wpautl, ssa_alias, ptinl, cg, misc) are unresolved or plain `__fastcall` in the probe, so
  register conventions differ everywhere; scores will move once they are linked (c2score.py).
- WpaTDCollectSSABasedInfo takes its four arguments on the stack in 14.00 (`ret 0x10`); c2sigs shows 15.00's five. Written
  as (f, doDefUse, doConst, doRange).
- WpaTDPrepareSSA is much smaller than the original (290 vs 532 insns): the original inlines TupAlloc / free-list pops
  for the new tuples.
- Unverified readings: the element type of the two symbol lists in WpaCollectCallRestrictParamInfo (SYM vs SSR in
  WpaSymIsListMember / WpaAddSymbolToList), the initial position of the `pos` counters (1-based assumed), the SbvCreate
  kinds (4 for restrict vectors, 8 for the scratch set), and the names of SYM+0x40 bit 4 / SYM+0x34 here.
- Globals without a name in the index are given descriptive names with their VA (WpaSawIntrinsicAC 0x10d09f68,
  WpaTdMdState 0x10d0f884.., CgAccumFlag1/2 0x10d0ddd0 / 0x10d0ef14).
