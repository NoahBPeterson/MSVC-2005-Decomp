# lowerw.obj (c2.dll): first draft

`src/c2/lowerw.c`: the /clr (managed, MSIL) lowering path of c2.dll, `Wvm*` functions at 0x10c74f10..0x10c801fa (93 functions, 45254 bytes).
FIRST DRAFT, written from the Ghidra decompilation plus targeted disassembly. All 93 functions are written and compile; 6 match byte-for-byte (the two functions at 10c79080 are identical code).

Build: `python3 tools/ltcg.py c2.dll src/c2/lowerw.c src/c2/bitvect.c --all-internal`  (19 of 132 bound functions MATCH, of which 6 are lowerw.obj and the rest bitvect.c's).

Shared headers were not edited: every new type, global, prototype and macro is in the `local declarations` block at the top of lowerw.c, each with the header it should move to.

## Per-function status

| VA | size | function | status |
|---|---|---|---|
| 10c74f10 | 150 | WvmInit | diff (ours 150 bytes, 37 vs 38 insns) |
| 10c74fb0 | 186 | WvmCreateIndirCallSymbol | diff (ours 186 bytes, 51 vs 54 insns) |
| 10c75070 | 211 | WvmFuncInit | diff (ours 160 bytes, 71 vs 48 insns) |
| 10c75150 | 479 | WvmSetReferenceOpcodes | diff (ours 464 bytes, 94 vs 103 insns) |
| 10c75330 | 63 | WvmLowerSwitches | diff (ours 69 bytes, 27 vs 31 insns) |
| 10c75370 | 52 | WvmLoCorrectCBranch | diff (ours 57 bytes, 18 vs 22 insns) |
| 10c753b0 | 586 | WvmCodegen | diff (ours 496 bytes, 132 vs 128 insns) |
| 10c75600 | 71 | WvmFuncReturnsByRef | diff (ours 71 bytes, 29 vs 31 insns) |
| 10c75650 | 3132 | WvmCanon | diff (ours 3072 bytes, 955 vs 938 insns) |
| 10c76290 | 375 | WvmTryMBCopyProp | diff (ours 352 bytes, 120 vs 116 insns) |
| 10c76410 | 2566 | WvmCanonLiveness | diff (ours 944 bytes, 775 vs 321 insns) |
| 10c76e20 | 125 | WvmPromoteStructTemp | diff (ours 129 bytes, 43 vs 43 insns) |
| 10c76ea0 | 111 | WvmLoRemoveSymSets | diff (ours 123 bytes, 45 vs 52 insns) |
| 10c76f10 | 199 | WvmLowerSrcsToTmps | diff (ours 199 bytes, 80 vs 80 insns) |
| 10c76fe0 | 50 | WvmLowerSrcToTmp | diff (ours 50 bytes, 21 vs 20 insns) |
| 10c77020 | 203 | WvmLowerSymToTmp | diff (ours 32 bytes, 68 vs 22 insns) |
| 10c770f0 | 231 | WvmLowerSrcIndir | diff (ours 64 bytes, 74 vs 27 insns) |
| 10c771e0 | 208 | WvmChangeIntrinToCall | diff (ours 96 bytes, 66 vs 31 insns) |
| 10c772b0 | 736 | WvmGenerateRotate | diff (ours 528 bytes, 236 vs 170 insns) |
| 10c77590 | 180 | WvmReplaceIntrinsic | diff (ours 160 bytes, 70 vs 68 insns) |
| 10c77650 | 2988 | WvmExpandIntrin | diff (ours 3072 bytes, 1320 vs 1305 insns) |
| 10c78200 | 146 | WvmExpandIntrinAsCall | diff (ours 144 bytes, 45 vs 54 insns) |
| 10c782a0 | 409 | WvmChangeToInterlocked | diff (ours 384 bytes, 134 vs 138 insns) |
| 10c78440 | 363 | WvmChangeToSystemMath | diff (ours 304 bytes, 116 vs 95 insns) |
| 10c785b0 | 299 | WvmLower | diff (ours 364 bytes, 104 vs 123 insns) |
| 10c786e0 | 140 | WvmLoPreprocess | diff (ours 140 bytes, 52 vs 56 insns) |
| 10c78770 | 102 | WvmLoTerm | diff (ours 80 bytes, 28 vs 25 insns) |
| 10c787e0 | 325 | WvmDeleteExpression | diff (ours 176 bytes, 102 vs 71 insns) |
| 10c78930 | 682 | WvmLoStatement | diff (ours 608 bytes, 224 vs 202 insns) |
| 10c78be0 | 85 | WvmTypeIsSmallMbEquivBase | MATCH |
| 10c78c40 | 264 | WvmSymRequiresIndir | diff (ours 283 bytes, 95 vs 100 insns) |
| 10c78d50 | 66 | WvmLoIsIndirectStore | MATCH |
| 10c78da0 | 80 | WvmLoLabel | MATCH |
| 10c78df0 | 100 | WvmLoEntry | diff (ours 101 bytes, 34 vs 34 insns) |
| 10c78e60 | 536 | WvmLoExit | diff (ours 605 bytes, 158 vs 184 insns) |
| 10c79080 | 59 | WvmMoveTuple | MATCH |
| 10c79080 | 59 | WvmLoMoveOpcode | MATCH |
| 10c790c0 | 676 | WvmLoOperand | diff (ours 672 bytes, 262 vs 253 insns) |
| 10c79370 | 52 | WvmLoDst | diff (ours 62 bytes, 20 vs 22 insns) |
| 10c793b0 | 462 | WvmLoLoadSym | diff (ours 432 bytes, 151 vs 146 insns) |
| 10c79580 | 123 | WvmLoStoreSym | diff (ours 123 bytes, 44 vs 42 insns) |
| 10c79600 | 109 | WvmLoAddr | diff (ours 120 bytes, 33 vs 36 insns) |
| 10c79670 | 325 | WvmLoSymbolAddr | diff (ours 272 bytes, 98 vs 97 insns) |
| 10c797c0 | 645 | WvmLoIndirAddr | diff (ours 624 bytes, 221 vs 216 insns) |
| 10c79a50 | 80 | WvmMakeUnaligned | diff (ours 64 bytes, 22 vs 31 insns) |
| 10c79aa0 | 149 | WvmMakeIndirLoadStore | diff (ours 173 bytes, 45 vs 54 insns) |
| 10c79b40 | 422 | WvmLoExpr | diff (ours 320 bytes, 217 vs 165 insns) |
| 10c79cf0 | 169 | WvmLoIntConst | diff (ours 178 bytes, 53 vs 53 insns) |
| 10c79da0 | 205 | WvmLoUnary | diff (ours 128 bytes, 64 vs 43 insns) |
| 10c79e70 | 1224 | WvmLoConvert | diff (ours 1024 bytes, 374 vs 312 insns) |
| 10c7a340 | 77 | WvmLoOvConvert | diff (ours 77 bytes, 25 vs 22 insns) |
| 10c7a390 | 886 | WvmLoMBUnary | diff (ours 800 bytes, 288 vs 259 insns) |
| 10c7a710 | 496 | WvmLoBinary | diff (ours 464 bytes, 151 vs 157 insns) |
| 10c7a900 | 247 | WvmLoOvCheck | diff (ours 248 bytes, 84 vs 89 insns) |
| 10c7aa00 | 461 | WvmLoPopState | diff (ours 416 bytes, 146 vs 136 insns) |
| 10c7abd0 | 856 | WvmLoCall | diff (ours 560 bytes, 255 vs 172 insns) |
| 10c7af30 | 216 | WvmLoGetFuncDescrSym | diff (ours 208 bytes, 87 vs 78 insns) |
| 10c7b010 | 576 | WvmLoBranch | diff (ours 464 bytes, 195 vs 167 insns) |
| 10c7b250 | 228 | WvmMapCondcodeToOpcode | diff (ours 176 bytes, 86 vs 62 insns) |
| 10c7b340 | 1216 | WvmLoSwitch | diff (ours 400 bytes, 387 vs 140 insns) |
| 10c7b800 | 1068 | WvmLoQuestion | diff (ours 1132 bytes, 330 vs 351 insns) |
| 10c7bc30 | 252 | WvmLoVaIntrinConvertName | diff (ours 252 bytes, 84 vs 89 insns) |
| 10c7bd30 | 32 | WvmGetIntrinArg | diff (ours 32 bytes, 13 vs 14 insns) |
| 10c7bd50 | 291 | WvmMatchFieldType | diff (ours 302 bytes, 129 vs 123 insns) |
| 10c7be80 | 5721 | WvmLoIntrin | diff (ours 4368 bytes, 1890 vs 1437 insns) |
| 10c7d4e0 | 1005 | WvmLoExcept | diff (ours 976 bytes, 317 vs 314 insns) |
| 10c7d8d0 | 3935 | WvmFinLowerExcept | diff (ours 1760 bytes, 1257 vs 689 insns) |
| 10c7e830 | 846 | WvmFinLoEhBranches | diff (ours 416 bytes, 267 vs 142 insns) |
| 10c7eb80 | 21 | WvmMakeInstr | diff (ours 21 bytes, 9 vs 9 insns) |
| 10c7eba0 | 25 | WvmMakeUnary | diff (ours 25 bytes, 8 vs 8 insns) |
| 10c7ebc0 | 40 | WvmMakeBranch | diff (ours 43 bytes, 14 vs 15 insns) |
| 10c7ebf0 | 55 | WvmMakeCall | diff (ours 55 bytes, 16 vs 16 insns) |
| 10c7ec30 | 103 | WvmMakeReturn | diff (ours 80 bytes, 35 vs 28 insns) |
| 10c7eca0 | 184 | WvmMakeStackAdjust | diff (ours 96 bytes, 59 vs 40 insns) |
| 10c7ed60 | 103 | WvmGetAddrOfSig | MATCH |
| 10c7edd0 | 101 | WvmGetNontrivialRetTypeFromSig | diff (ours 105 bytes, 43 vs 45 insns) |
| 10c7ee40 | 258 | WvmGetRetTypeFromFnptrSig | diff (ours 354 bytes, 104 vs 132 insns) |
| 10c7ef50 | 167 | WvmGetTypeSigCallSrc | diff (ours 96 bytes, 72 vs 41 insns) |
| 10c7f000 | 32 | WvmGetTypeSigSymSrc | diff (ours 32 bytes, 14 vs 14 insns) |
| 10c7f020 | 524 | WvmGetTypeSigIntrinsic | diff (ours 464 bytes, 214 vs 197 insns) |
| 10c7f230 | 141 | WvmGetCorsigFromSymbol | diff (ours 141 bytes, 56 vs 60 insns) |
| 10c7f2c0 | 136 | WvmGetCorsigFromLeafTuple | diff (ours 212 bytes, 51 vs 85 insns) |
| 10c7f350 | 563 | WvmGetTypeSigOperand | diff (ours 560 bytes, 233 vs 203 insns) |
| 10c7f590 | 137 | WvmGetTypeSigSrc | diff (ours 128 bytes, 57 vs 49 insns) |
| 10c7f620 | 29 | WvmEmitVerifiableByrefError | diff (ours 29 bytes, 8 vs 12 insns) |
| 10c7f640 | 763 | WvmCheckGeneratingInstruction | diff (ours 544 bytes, 374 vs 327 insns) |
| 10c7f940 | 557 | WvmProcessFindDef | diff (ours 416 bytes, 175 vs 132 insns) |
| 10c7fb70 | 1035 | WvmStackAllocByRefReturnValues | diff (ours 384 bytes, 306 vs 123 insns) |
| 10c7ff80 | 64 | WvmClearVisitedSym | diff (ours 64 bytes, 28 vs 28 insns) |
| 10c7ffc0 | 307 | WvmTypeTmps | diff (ours 371 bytes, 97 vs 122 insns) |
| 10c80100 | 72 | WvmCorsigSkipCMod | diff (ours 72 bytes, 29 vs 30 insns) |
| 10c80150 | 28 | WvmCorsigCompressedDataSize | diff (ours 28 bytes, 12 vs 13 insns) |
| 10c80170 | 142 | WvmCorsigGetNextElement | diff (ours 48 bytes, 62 vs 23 insns) |

## Notes on what is inferred ([I]) or approximate

- Register-passed arguments that Ghidra dropped were inferred from the disassembly or from the callers: SduMoveTreeBefore, TupFindUseSym, WvmChangeToSystemMath's last parameter, FgBuildNullFlowGraph's mode, WvmMatchFieldType's first argument, SymPromoteTmpvar's second, CiEmitManagedToNativeEntryAddrData's second, FgDoLateFlowOpts' second.
- WvmLoIntrin (5721 bytes): the cases are transcribed, but the cpblk/initblk alignment helpers (`WvmLoBlkAlign`) and the one-operand cases (ldobj/stobj/box/unbox/...) are a factored rewrite; the original is one switch with the logic inlined. Cases 0x17a/0x340/0x21b/0x21c operand paths are approximate.
- WvmFinLowerExcept and WvmFinLoEhBranches (EH clause lowering): structure and opcodes follow the Ghidra output, but TCF stack records, the clause list and the leave-branch construction are written with raw field offsets (`TF(p, off, type)`) and helper calls (`TCFpop`, `TCFpush3`, `TupAllocInstrZeroed`) standing in for inlined free-list code. Not close to matching (1257 vs 689 insns).
- WvmStackAllocByRefReturnValues: only the block walk and the TCF stack tracking are written; the SEH-scope successor walk (SehGetScopeGotoLabel part) is not transcribed.
- Dispatch tables (WvmLoExprClass, WvmLoUnaryClass, WvmLoConvCase, WvmLoConversion, ...) are `extern`; their contents live in the original's .rdata and were not dumped except WvmLoExceptClass/WvmEhEndKind/WvmCorsigSimpleElement.
- WvmLoCorrectCBranch, WvmSymRequiresIndir keep the c2.h prototypes.
- Static helpers not in the original (WvmNewLabel, WvmLoBlkAlign, WvmMakeTmpSymSized, WvmVerifMsg) factor code the original inlines; they show as `absent` in the ltcg report.
