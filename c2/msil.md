# msil.obj (src/c2/msil.c)

First draft (Claude Sonnet 5.5): all 114 functions written from the Ghidra output and disassembly, compiling under cl 14.00.

Build: `python3 tools/ltcg.py c2.dll src/c2/msil.c src/c2/bitvect.c --all-internal`

Result: 1 MATCH (MSILReadAnnPhi), 86 diff, 27 not scored (the operand readers MSILReadLocNum.. MSILGenConst8 are only reached through the function-pointer table MsilReadTab, so the probe has no caller and the linker drops them; they compile).

## Caveats

- Handler argument orders are inferred from the prototypes (c2sigs) and the Ghidra call sites; register arguments (ecx/edx) were lost in the decompile, so some calls in MSILBytesToTuples are best guesses (type bytes from MsilArgType, compare condition codes, stack/where order).
- MSILBytesToTuples: the EH-marker preamble (jump table at 0x10c9011c) is summarised; the lowered (LTCG) opcode table MsilLowerKind and the 0x321-based tables are declared extern, not reproduced.
- MSILCreateGlobalVars (init-record list surgery), MSILInit (relocation/vtable-fixup RVA map building), MSILReadProc (formals and prolog marker details) are outlines of the original, not line-faithful.
- Shared declarations needed are in the "local declarations" block at the top of msil.c (to merge into c2.h / il.h).

## Functions

| VA | function | size | status |
|---|---|---|---|
| 10c8dc30 | MSILLoweredBranch | 92 | diff (aligned 30) |
| 10c8dc90 | MSILLoweredCall | 533 | diff (aligned 437) |
| 10c8deb0 | MSILLoweredLoadStoreAddr | 86 | diff (aligned 28) |
| 10c8df10 | MSILLoweredSwitch | 737 | diff (aligned 661) |
| 10c8e200 | MSILBytesToTuples | 9406 | diff (aligned 12659) |
| 10c906c0 | MSILBuildLabelOffsetList | 593 | diff (aligned 444) |
| 10c90920 | MSILAddLabelOffset | 215 | diff (aligned 164) |
| 10c90a00 | MSILFixMkRefAny | 666 | diff (aligned 755) |
| 10c90ca0 | MSILBinaryOp | 276 | diff (aligned 187) |
| 10c90dc0 | MSILCondBranch | 362 | diff (aligned 369) |
| 10c90f30 | MSILBranch | 90 | diff (aligned 26) |
| 10c90f90 | MSILBoolBranch | 253 | diff (aligned 282) |
| 10c91090 | MSILHandleNonEmptyStack | 781 | diff (aligned 678) |
| 10c913a0 | MSILCopyStack | 63 | diff (aligned 23) |
| 10c913e0 | MSILCmp | 1080 | diff (aligned 1120) |
| 10c91820 | MSILCall | 997 | diff (aligned 1123) |
| 10c91c10 | MSILConv | 260 | diff (aligned 138) |
| 10c91d20 | MSILCkfinite | 112 | diff (aligned 107) |
| 10c91d90 | MSILLoadSym | 168 | diff (aligned 124) |
| 10c91e40 | MSILAddrToIndir | 182 | diff (aligned 63) |
| 10c91f00 | MSILLengthenOpr | 61 | diff (aligned 39) |
| 10c91f40 | MSILUnaryOp | 156 | diff (aligned 142) |
| 10c91fe0 | MSILReturn | 121 | diff (aligned 101) |
| 10c92060 | MSILShift | 164 | diff (aligned 230) |
| 10c92110 | MSILStoreSym | 265 | diff (aligned 239) |
| 10c92220 | MSILStoreIndir | 247 | diff (aligned 229) |
| 10c92320 | MSILPop | 155 | diff (aligned 79) |
| 10c923c0 | MSILSwitch | 486 | diff (aligned 501) |
| 10c925b0 | MSILNewArr | 314 | diff (aligned 325) |
| 10c926f0 | MSILNewObj | 252 | diff (aligned 256) |
| 10c927f0 | MSILLoadStr | 347 | diff (aligned 391) |
| 10c92950 | MSILLoadToken | 336 | diff (aligned 366) |
| 10c92aa0 | MSILLoadVirtFunc | 305 | diff (aligned 307) |
| 10c92be0 | MSILLoadElem | 338 | diff (aligned 391) |
| 10c92d40 | MSILGenArrayElemAddress | 350 | diff (aligned 339) |
| 10c92ea0 | MSILLoadField | 422 | diff (aligned 399) |
| 10c93050 | MSILLoadStaticField | 278 | diff (aligned 228) |
| 10c93170 | MSILGenFieldAddress | 377 | diff (aligned 412) |
| 10c932f0 | MSILStoreElem | 315 | diff (aligned 339) |
| 10c93430 | MSILStoreField | 279 | diff (aligned 351) |
| 10c93550 | MSILStoreStaticField | 337 | diff (aligned 343) |
| 10c936b0 | MSILCpblk | 707 | diff (aligned 738) |
| 10c93980 | MSILDup | 174 | diff (aligned 171) |
| 10c93a30 | MSILInitblk | 527 | diff (aligned 530) |
| 10c93c40 | MSILLoadNull | 68 | diff (aligned 66) |
| 10c93c90 | MSILLocAlloc | 356 | diff (aligned 365) |
| 10c93e00 | MSILBox | 346 | diff (aligned 290) |
| 10c93f60 | MSILUnbox | 302 | diff (aligned 307) |
| 10c94090 | MSILCast | 302 | diff (aligned 307) |
| 10c941c0 | MSILCpObj | 332 | diff (aligned 319) |
| 10c94310 | MSILStoreObj | 370 | diff (aligned 339) |
| 10c94490 | MSILIsInst | 317 | diff (aligned 326) |
| 10c945d0 | MSILLoadLen | 372 | diff (aligned 361) |
| 10c94750 | MSILLoadObj | 327 | diff (aligned 349) |
| 10c948a0 | MSILMakeRefAny | 291 | diff (aligned 285) |
| 10c949d0 | MSILRefAnyType | 361 | diff (aligned 358) |
| 10c94b40 | MSILRefAnyVal | 304 | diff (aligned 381) |
| 10c94c70 | MSILSizeof | 363 | diff (aligned 358) |
| 10c94de0 | MSILArglist | 207 | diff (aligned 219) |
| 10c94eb0 | MSILInitObj | 384 | diff (aligned 429) |
| 10c95030 | MSILExceptSrc | 88 | diff (aligned 86) |
| 10c95090 | MSILUntangleExprs | 402 | diff (aligned 298) |
| 10c95230 | MSILByteCodesPrePass | 166 | diff (aligned 123) |
| 10c952e0 | MSILReadLocNum | 86 | compiles, not scored (no probe caller) |
| 10c95340 | MSILReadLocNum_S | 86 | compiles, not scored (no probe caller) |
| 10c953a0 | MSILGenLocNum0 | 70 | compiles, not scored (no probe caller) |
| 10c953f0 | MSILGenLocNum1 | 71 | compiles, not scored (no probe caller) |
| 10c95440 | MSILGenLocNum2 | 71 | compiles, not scored (no probe caller) |
| 10c95490 | MSILGenLocNum3 | 71 | compiles, not scored (no probe caller) |
| 10c954e0 | MSILReadArgNum | 88 | compiles, not scored (no probe caller) |
| 10c95540 | MSILReadArgNum_S | 88 | compiles, not scored (no probe caller) |
| 10c955a0 | MSILGenArgNum0 | 69 | compiles, not scored (no probe caller) |
| 10c955f0 | MSILGenArgNum1 | 70 | compiles, not scored (no probe caller) |
| 10c95640 | MSILGenArgNum2 | 70 | compiles, not scored (no probe caller) |
| 10c95690 | MSILGenArgNum3 | 70 | compiles, not scored (no probe caller) |
| 10c956e0 | MSILReadI1 | 106 | compiles, not scored (no probe caller) |
| 10c95750 | MSILReadI4 | 105 | compiles, not scored (no probe caller) |
| 10c957c0 | MSILReadI8 | 102 | compiles, not scored (no probe caller) |
| 10c95830 | MSILReadU1 | 103 | compiles, not scored (no probe caller) |
| 10c958a0 | MSILReadU2 | 103 | compiles, not scored (no probe caller) |
| 10c95910 | MSILReadU4 | 80 | diff (aligned 70) |
| 10c95960 | MSILReadR4 | 124 | diff (aligned 137) |
| 10c959e0 | MSILReadR8 | 129 | diff (aligned 133) |
| 10c95a70 | MSILReadToken | 128 | diff (aligned 150) |
| 10c95af0 | MSILMakeSymTupleFromToken | 106 | diff (aligned 90) |
| 10c95b60 | MSILMakeTokenSym | 653 | diff (aligned 802) |
| 10c95df0 | MSILReadRVA | 90 | diff (aligned 68) |
| 10c95e50 | MSILAddRVA | 111 | diff (aligned 142) |
| 10c95ec0 | MSILReadSwitch | 119 | diff (aligned 152) |
| 10c95f40 | MSILGenConstM1 | 62 | compiles, not scored (no probe caller) |
| 10c95f80 | MSILGenConst0 | 67 | compiles, not scored (no probe caller) |
| 10c95fd0 | MSILGenConst1 | 67 | compiles, not scored (no probe caller) |
| 10c96020 | MSILGenConst2 | 67 | compiles, not scored (no probe caller) |
| 10c96070 | MSILGenConst3 | 67 | compiles, not scored (no probe caller) |
| 10c960c0 | MSILGenConst4 | 67 | compiles, not scored (no probe caller) |
| 10c96110 | MSILGenConst5 | 67 | compiles, not scored (no probe caller) |
| 10c96160 | MSILGenConst6 | 67 | compiles, not scored (no probe caller) |
| 10c961b0 | MSILGenConst7 | 66 | compiles, not scored (no probe caller) |
| 10c96200 | MSILGenConst8 | 67 | compiles, not scored (no probe caller) |
| 10c96250 | MSILReadAnnPhi | 30 | MATCH |
| 10c96270 | MSILInit | 1236 | diff (aligned 1401) |
| 10c96750 | MsilMapNTHeader32To64 | 264 | diff (aligned 55) |
| 10c96860 | MSILCreateSymbolName | 193 | diff (aligned 224) |
| 10c96930 | MSILCreateNameFromSig | 201 | diff (aligned 347) |
| 10c96a00 | MSILCreateSsrExtEntry | 457 | diff (aligned 360) |
| 10c96bd0 | MSILCreateGlobalVars | 1673 | diff (aligned 1647) |
| 10c97260 | MSILReadProc | 3860 | diff (aligned 3931) |
| 10c98180 | MSILReorderEh | 223 | diff (aligned 190) |
| 10c98260 | MSILBuildLocalSyms | 601 | diff (aligned 780) |
| 10c984c0 | MSILInitRvaMapElem | 160 | diff (aligned 150) |
| 10c98560 | MSILGetRvaMapElem | 70 | diff (aligned 30) |
| 10c985b0 | MSILRvaToSection | 57 | diff (aligned 4) |
| 10c985f0 | MSILRvaToVa | 48 | diff (aligned 64) |
| 10c98620 | MSILLower | 175 | diff (aligned 153) |
