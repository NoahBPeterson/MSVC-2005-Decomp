# cgintrin.obj (src/c2/cgintrin.c)

First draft of c2.dll cgintrin.obj (x86 intrinsic expansion, cl 14.00.50727.762): all 109 functions written in original address order,
all compiling under cl 14.00 (/O2 /MD /Gy /Gr /TC) and linking in the all-internal LTCG probe. Written from Ghidra output plus spot checks
of the disassembly; no byte matching was attempted (1 of 109 MATCH).

Caveats for whoever refines it:

- Ghidra lost many register arguments (LTCG custom conventions), so some call arguments are recovered from the disassembly and some are
  guesses; calls to functions of other modules were forced to the typed prototypes (c2sigs.py), several with placeholder arguments.
- Functions marked `skeleton` have the right control skeleton and calls but their case bodies are not transcribed one by one; `condensed` ones
  are full but with TupAlloc / SymSetSyDef / SymAlloc inlining collapsed to helper calls.
- `local declarations: to merge into the shared headers` at the top of cgintrin.c lists the types, globals, prototypes and helpers that belong in c2.h / il.h / tuple.h.
  Several globals there are inferred ([I]).

## Build

```
python3 tools/ltcg.py c2.dll src/c2/cgintrin.c src/c2/bitvect.c --all-internal
```

## Per-function status

| VA | name | bytes (orig) | status | draft quality |
|---|---|---|---|---|
| 10c0ba70 | CgiRemoveConstArg | 46 | diff (aligned 34) |  |
| 10c0baa0 | blkmovOverlap | 82 | diff (aligned 4) |  |
| 10c0bb00 | generateCall | 296 | diff (aligned 207) |  |
| 10c0bc30 | addSrcTmpViaSideEffect | 159 | diff (aligned 176) |  |
| 10c0bcd0 | addDstTmpViaSideEffect | 133 | diff (aligned 151) |  |
| 10c0bd60 | intrinsicOpcodeWithGFx | 164 | diff (aligned 149) |  |
| 10c0be10 | setSrcAndDefReg | 80 | diff (aligned 80) |  |
| 10c0be60 | gen_intrin | 10579 | diff (aligned 12644) |  |
| 10c0e7c0 | CgiExpandLockedLogical | 793 | diff (aligned 718) |  |
| 10c0eae0 | CgiExpandLocked | 1589 | diff (aligned 2056) |  |
| 10c0f120 | CgiExpandLocked64 | 3692 | diff (aligned 3451) | condensed |
| 10c0ff90 | CgiExpandMBARG | 525 | diff (aligned 492) |  |
| 10c101a0 | CgiExpandMBALLO | 897 | diff (aligned 934) |  |
| 10c10530 | CgiExpandSETJMP | 470 | diff (aligned 533) |  |
| 10c10710 | CgiExpandOUTP | 444 | diff (aligned 420) |  |
| 10c108d0 | CgiExpandINP | 354 | diff (aligned 351) |  |
| 10c10a40 | CgiExpandREP_INOUT | 725 | diff (aligned 734) |  |
| 10c10d20 | CgiExpandIABS | 263 | diff (aligned 328) |  |
| 10c10e30 | make_stinst | 705 | diff (aligned 1149) |  |
| 10c11100 | CgiExtraTmpregDst | 174 | diff (aligned 123) |  |
| 10c111b0 | CgiColorTmpregs | 119 | diff (aligned 161) |  |
| 10c11230 | CgiColorTmpregsDst | 121 | diff (aligned 81) |  |
| 10c112b0 | make_string_instr | 823 | diff (aligned 1009) |  |
| 10c115f0 | do_blksetval | 663 | diff (aligned 571) |  |
| 10c11890 | force_regarg | 144 | diff (aligned 133) |  |
| 10c11920 | MakeStinstOpr | 78 | diff (aligned 99) |  |
| 10c11970 | intrinsicToCall | 510 | diff (aligned 474) |  |
| 10c11b70 | CgiBlkMovUnrollWorthIt | 78 | diff (aligned 30) |  |
| 10c11bc0 | CgiBlkMovLegalizeSdsu | 281 | diff (aligned 236) |  |
| 10c11ce0 | CgiBlkMovLegalizeOpr | 487 | diff (aligned 480) |  |
| 10c11ed0 | CgiBlkMovUseXmm | 732 | diff (aligned 767) |  |
| 10c121b0 | blkmovbody | 3169 | diff (aligned 3758) | condensed |
| 10c12e20 | CgiHandleIntrinsicReturn | 251 | diff (aligned 254) |  |
| 10c12f20 | do_strcat | 922 | diff (aligned 1176) |  |
| 10c132c0 | do_strlen2 | 1938 | diff (aligned 2211) |  |
| 10c13a60 | tmpreg_instr | 234 | diff (aligned 246) |  |
| 10c13b50 | tmpreg_mov | 91 | diff (aligned 112) |  |
| 10c13bb0 | CgiIntrin | 979 | diff (aligned 1231) |  |
| 10c13f90 | IntrinRegarg | 362 | diff (aligned 263) |  |
| 10c14100 | CgiInsertSideEffect | 99 | diff (aligned 93) |  |
| 10c14170 | CgiCheckForLargeTypeCoverage | 444 | diff (aligned 419) |  |
| 10c14330 | do_blkmov | 1509 | diff (aligned 1596) | condensed |
| 10c14920 | CgiStructOp | 34 | diff (aligned 43) |  |
| 10c14950 | struct_mov | 520 | diff (aligned 714) |  |
| 10c14b60 | struct_arg | 136 | diff (aligned 65) |  |
| 10c14bf0 | make_memcpy | 121 | diff (aligned 65) |  |
| 10c14c70 | map_addr | 86 | diff (aligned 117) |  |
| 10c14cd0 | make_2dst | 212 | diff (aligned 230) |  |
| 10c14db0 | do_strcmp | 1319 | diff (aligned 1351) | skeleton |
| 10c152e0 | make_str_cmp | 434 | diff (aligned 729) |  |
| 10c154a0 | do_alloca | 372 | diff (aligned 330) |  |
| 10c15620 | do_memcmp | 1377 | diff (aligned 1558) |  |
| 10c15b90 | CgiGenSBBs | 353 | diff (aligned 428) |  |
| 10c15d00 | CgiAppendCCDst | 109 | diff (aligned 77) |  |
| 10c15d70 | CgiChangeToCall | 150 | diff (aligned 173) |  |
| 10c15e10 | DetermineMBAlloPos | 603 | diff (aligned 639) |  |
| 10c16070 | CgiIntrinProducesFlow | 111 | diff (aligned 79) |  |
| 10c160e0 | CgiExpandHardIntrin | 2592 | diff (aligned 2748) | skeleton |
| 10c16b00 | CgiFinalLowerHardIntrin | 2521 | diff (aligned 2597) | skeleton |
| 10c174e0 | CgiForceMMXSource | 161 | diff (aligned 242) |  |
| 10c17590 | CgiExpandMMIntrin | 13092 | diff (aligned 13042) | skeleton |
| 10c1a8c0 | CgiExpandMMPrefetch | 360 | diff (aligned 252) |  |
| 10c1aa30 | CgiExpandKNIGetCSR | 257 | diff (aligned 303) |  |
| 10c1ab40 | CgiExpandKNISetCSR | 413 | diff (aligned 484) |  |
| 10c1ace0 | CgiPrepMMXArgument | 190 | diff (aligned 207) |  |
| 10c1ada0 | CgiMakeFLDTemp | 118 | diff (aligned 163) |  |
| 10c1ae20 | CgiExpandHardBitTestIntrin | 135 | diff (aligned 118) |  |
| 10c1aeb0 | CgiBitTest | 1732 | diff (aligned 1713) | skeleton |
| 10c1b580 | CgiExpandBswap | 1383 | diff (aligned 1391) |  |
| 10c1baf0 | CgiReaderRot64 | 1655 | diff (aligned 1752) |  |
| 10c1c170 | CgiExpandRot64Swap | 640 | diff (aligned 557) |  |
| 10c1c3f0 | CgiExpandRot64 | 1790 | diff (aligned 1806) |  |
| 10c1caf0 | CgiExpandAbs64 | 1811 | diff (aligned 1926) |  |
| 10c1d210 | CgiLogicalHardIntrin | 814 | diff (aligned 806) |  |
| 10c1d540 | CgiRemoveEspUse | 38 | MATCH |  |
| 10c1d570 | CgiReadWriteFS | 481 | diff (aligned 489) |  |
| 10c1d760 | CgiLowerHardIncAddFS | 82 | diff (aligned 36) |  |
| 10c1d7c0 | CgiLowerIncAddFS | 386 | diff (aligned 348) |  |
| 10c1d950 | CgiBitScan | 877 | diff (aligned 925) |  |
| 10c1dcc0 | CgiExpandSqrt | 325 | diff (aligned 410) |  |
| 10c1de10 | CgiExpandAbs | 842 | diff (aligned 832) |  |
| 10c1e160 | CgiProcessPtrArg | 625 | diff (aligned 631) |  |
| 10c1e3e0 | CgiGetIntrinMemOpType | 305 | diff (aligned 25) |  |
| 10c1e520 | CgiIsUnalignedIntrin | 43 | diff (aligned 43) |  |
| 10c1e550 | CgiExpandIntrinPeep | 481 | diff (aligned 223) |  |
| 10c1e740 | CgiGetLibmName | 52 | diff (aligned 6) |  |
| 10c1e780 | CgiSseExpandFloor | 1759 | diff (aligned 1914) |  |
| 10c1ee60 | CgiExpandInvlpg | 275 | diff (aligned 343) |  |
| 10c1ef80 | CgiExpandWriteMsr | 421 | diff (aligned 557) |  |
| 10c1f130 | CgiExpandRdReg | 951 | diff (aligned 1108) |  |
| 10c1f4f0 | CgiMovs | 564 | diff (aligned 740) |  |
| 10c1f730 | CgiStos | 542 | diff (aligned 650) |  |
| 10c1f950 | CgiReadCR | 156 | diff (aligned 199) |  |
| 10c1f9f0 | CgiWriteCR | 257 | diff (aligned 276) |  |
| 10c1fb00 | CgiReadEflags | 299 | diff (aligned 319) |  |
| 10c1fc30 | CgiWriteEflags | 385 | diff (aligned 377) |  |
| 10c1fdc0 | CgiReadDR | 103 | diff (aligned 69) |  |
| 10c1fe30 | CgiWriteDR | 101 | diff (aligned 67) |  |
| 10c1fea0 | CgiCpuid | 1586 | diff (aligned 1643) | skeleton |
| 10c204e0 | CgiCallersEflags | 340 | diff (aligned 267) |  |
| 10c20640 | CgiSegmentLimit | 320 | diff (aligned 349) |  |
| 10c20780 | CgiGetFlConstTup | 153 | diff (aligned 195) |  |
| 10c20820 | CgiCanLegalizeBlkMovOperand | 58 | diff (aligned 34) |  |
| 10c20860 | CgiOverflowCheck | 762 | diff (aligned 809) | skeleton |
| 10c20b60 | CgiAdjustThis | 116 | diff (aligned 115) |  |
| 10c20be0 | CgiSimpleIntrinsicMemoryBarrier | 81 | diff (aligned 59) |  |
| 10c20c40 | CgiLidtSidt | 421 | diff (aligned 444) | skeleton |
| 10c20df0 | CgiVmInstr | 194 | diff (aligned 92) |  |
| 10c20ec0 | CgiInvlpga | 240 | diff (aligned 261) |  |

Not compiling: none. Not written: none.
