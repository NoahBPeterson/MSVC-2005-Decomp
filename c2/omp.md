# omp.obj: status

`src/c2/omp.c` holds all 26 functions of c2.dll's omp.obj (OpenMP lowering: `OmpTransform` rewrites the
`#pragma omp` intrinsics 0x5fd..0x607 and pragma tuples 0x30b..0x311 into `__vcomp_*` runtime calls and outlines
parallel regions), in address order, 0x10baa7b0 to 0x10baf5ff (19,897 bytes). First draft: **all 26 written, all 26
compile, 0 MATCH.** The shared headers are untouched; every new type, global and prototype is in the block headed
"local declarations: to merge into the shared headers" at the top of omp.c (OMPHELPER_ENUM, OMPHELPERINFO table layout
read from the binary at 0x10cecd10, BLKNEST, the Otl*/Wvm*/IMeta* prototypes, the two OmpDoAtomic tables).

## Build

```sh
python3 tools/ltcg.py c2.dll src/c2/omp.c src/c2/bitvect.c --all-internal
```

## Per function (aligned = aligned-instruction score; ours/orig instruction counts)

| VA | function | orig bytes | status | diff | ours bytes | insns orig / ours |
|---|---|---|---|---|---|---|
| 10baa7b0 | OmpTransform | 480 | diff | 313 | 492 | 157 / 160 |
| 10baa990 | OmpDoParallel | 2359 | diff | 2028 | 1584 | 744 / 480 |
| 10bab2d0 | OmpDoLoop | 1977 | diff | 1795 | 1264 | 654 / 425 |
| 10baba90 | OmpStaticScheduleNoChunkSize | 1168 | diff | 971 | 1204 | 335 / 366 |
| 10babf20 | OmpStaticScheduleChunkSizeOne | 1383 | diff | 1136 | 1264 | 406 / 396 |
| 10bac490 | OmpStaticSchedule | 2530 | diff | 2146 | 1952 | 721 / 602 |
| 10bace80 | OmpDynamicSchedule | 1685 | diff | 1382 | 1664 | 495 / 508 |
| 10bad520 | OmpMakeInnerLoopAssume | 348 | diff | 302 | 288 | 103 / 99 |
| 10bad680 | OmpDoOrdered | 108 | diff | 141 | 168 | 39 / 55 |
| 10bad6f0 | OmpDoSections | 1235 | diff | 1055 | 816 | 378 / 253 |
| 10badbd0 | OmpDoSingle | 1796 | diff | 1481 | 1894 | 564 / 565 |
| 10bae2e0 | OmpDoCopyIn | 795 | diff | 718 | 576 | 235 / 189 |
| 10bae600 | OmpReductionDeadAssign | 159 | diff | 151 | 80 | 50 / 26 |
| 10bae6a0 | OmpDoReduction | 252 | diff | 161 | 252 | 98 / 102 |
| 10bae7a0 | OmpDoCritical | 287 | diff | 251 | 224 | 87 / 77 |
| 10bae8c0 | OmpDoMaster | 382 | diff | 353 | 208 | 119 / 74 |
| 10baea40 | OmpDoAtomic | 180 | diff | 168 | 186 | 65 / 67 |
| 10baeb00 | OmpDoFlush | 1408 | diff | 1301 | 528 | 427 / 168 |
| 10baf080 | OmpDoBarrier | 53 | diff | 66 | 81 | 23 / 28 |
| 10baf0c0 | OmpMakeHelperCall | 207 | diff | 190 | 80 | 62 / 32 |
| 10baf190 | OmpLibHelper | 112 | diff | 65 | 112 | 42 / 42 |
| 10baf200 | OmpGetLibHelperMetadata | 212 | diff | 152 | 160 | 70 / 51 |
| 10baf2e0 | OmpGetCallSymbolInfo | 234 | diff | 139 | 208 | 85 / 78 |
| 10baf3d0 | OmpAddSymArg | 176 | diff | 163 | 96 | 58 / 40 |
| 10baf480 | OmpAddSymAddrArg | 196 | diff | 173 | 128 | 64 / 46 |
| 10baf550 | OmpAddIntConstArg | 175 | diff | 163 | 112 | 59 / 45 |

## Uncertainties (what a second pass should check against the disassembly)

- Ghidra lost the argument registers of the static/dynamic schedule functions (they take 14 to 18 stack arguments plus
  eax). The parameters of OmpStaticScheduleNoChunkSize, OmpStaticScheduleChunkSizeOne, OmpStaticSchedule and
  OmpDynamicSchedule are named positionally (p1..p13) and ordered as Ghidra showed the call in OmpDoLoop; the 15.00
  names from `tools/c2sigs.py omp` list them in a different order, and the OmpStaticScheduleChunkSizeOne signature
  here has 14 parameters. Values passed through registers that Ghidra hides (constant arguments of the __vcomp_for_*
  calls, branch condition codes, the `where` of each inserted tuple) are marked [I] in the source.
- OmpDoLoop's operand leaves (L1..L4) are named positionally (s1, s6, s7, s9); their roles in OpenMP terms are not
  confirmed.
- Tuples that Ghidra shows built by hand (TupAlloc + field stores) are written with the Tup* constructors they inline
  (TupMakeSymSimple for every `opcode = SymExtractOpcode[kind]` leaf, TupMakeTmpUnary/Binary/Compare/Call, TupMakeBranch,
  TupMakeLabel); the TupMakeTmp* functions return the instruction (their dst is read at +0x2c), as in misc.c.
- /clr (`Wvm_flag`) branches of OmpDoParallel, OmpDoSingle and OmpDoFlush are the least certain parts.
- Wrong callees reported by ltcg for OmpTransform (OmpDoReduction vs OmpDoFlush at the second switch: the original's
  case 6 is checked after case 4), OmpDoLoop (OmpDynamicSchedule call position), OmpStaticScheduleChunkSizeOne,
  OmpStaticSchedule, OmpDynamicSchedule and OmpDoMaster point at argument order or helper-call order differences.
- OmpFence (the 0x218/0x5f9 intrinsic pair around calls) is a helper here; the original builds both tuples inline in
  OmpDoParallel, OmpDoCritical, OmpDoFlush and OmpMakeHelperCall.
