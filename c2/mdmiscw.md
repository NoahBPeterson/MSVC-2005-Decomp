# mdmiscw.obj (c2.dll 14.00): first-draft C

Source: `src/c2/mdmiscw.c` (original `F:\SP\vctools\compiler\utc\src\p2\wvm\mdmiscw.c`). The /clr (MSIL) back end's
miscellany: CorSig/local-variable signature encoding, stack-level calculation, branch shortening, the "can this
function be compiled / inlined as MSIL" checks, CSE undoing, lifetime renaming, local overlaying (stack packing),
register-pressure estimation, single-float retyping.

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/mdmiscw.c src/c2/bitvect.c --all-internal

Result: 80 of 80 functions written, 80 compiling, 6 MATCH (WvmSetFuncFlagState, WvmGetUnsupportedMSIL,
WvmGetUnsupportedNativeFromMSIL, WvmUndoGetUndoInfo, WvmUndoRemoveDeadPhis, WvmHashLookupToken).

Notes on what is guessed:
- Every shared-header addition is in the "local declarations" block at the top of the .c file; no shared header was edited.
- Many externs are declared unprototyped (`int __fastcall f();`) because their argument lists are still [I] guesses.
- `WvmGetMaxStackLevel` has no `__try/__except` (the original catches STATUS_STACK_OVERFLOW and calls fatal(0x138)):
  link.exe /LTCG crashes (LNK1000, IMAGE::BuildImage) on any `__try` in the probe, so the handler is a comment.
- WvmRPComputeLocalLiveness, WvmComputeLiveOnDef, WvmRetypeSingleFloatAsDouble, WvmComputeMaxLifeTimes: the Ghidra output
  inlines SBV helpers (node insert, free-list push); the draft uses the SbvSetBit/SbvFree calls instead, so they are
  much shorter than the original.
- BLOCK fields used by the register-pressure and overlay passes (block number +0x178, high-water mark +0x198, gen/kill
  SBV* at +0x30/+0x34) are raw TF() offsets.
- WVMUNDOINFO's `link` field is a scratch chain used by WvmUndoAttemptUndo [I]; the real record is 0x30 bytes.

## Per function

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10c82630 | WvmAllocParams | 182 | diff: ours 277 bytes, 68 vs 93 insns |
| 10c826f0 | WvmWriteCEEType | 164 | diff: ours 164 bytes, 62 vs 62 insns |
| 10c827a0 | WvmEncodeOmpArg | 440 | diff: ours 304 bytes, 167 vs 103 insns |
| 10c82960 | WvmEncodeOmpParams | 62 | diff: ours 63 bytes, 25 vs 23 insns |
| 10c829a0 | WvmGetCorsigFromTupleList | 137 | diff: ours 137 bytes, 57 vs 60 insns |
| 10c82a30 | WvmCastArgumentToVoidPtr | 231 | diff: ours 176 bytes, 70 vs 67 insns |
| 10c82b20 | WvmCastArgumentFromVoidPtr | 221 | diff: ours 208 bytes, 66 vs 59 insns |
| 10c82c00 | WvmWriteSig | 219 | diff: ours 208 bytes, 80 vs 79 insns |
| 10c82ce0 | WvmAllocUnrefLocal | 71 | diff: ours 71 bytes, 25 vs 26 insns |
| 10c82d30 | WvmAllocLocal | 280 | diff: ours 283 bytes, 84 vs 83 insns |
| 10c82e50 | WvmVarSigEnd | 290 | diff: ours 294 bytes, 100 vs 97 insns |
| 10c82f80 | WvmStackAlloc | 666 | diff: ours 702 bytes, 182 vs 196 insns |
| 10c83220 | WvmMdCreateParam | 181 | diff: ours 160 bytes, 66 vs 60 insns |
| 10c832e0 | WvmGetStackLevelAfterInstruction | 273 | diff: ours 288 bytes, 75 vs 82 insns |
| 10c83400 | WvmGetMaxStackLevel | 141 | diff: ours 32 bytes, 47 vs 18 insns |
| 10c83490 | WvmGetMaxStackLevelRecurse | 1149 | diff: ours 1104 bytes, 319 vs 311 insns |
| 10c83910 | WvmCalculateStackLevels | 231 | diff: ours 260 bytes, 74 vs 75 insns |
| 10c83a00 | WvmMdPrepAdjustBranchLength | 448 | diff: ours 468 bytes, 230 vs 234 insns |
| 10c83bc0 | WvmMdAdjustBranchLength | 476 | diff: ours 480 bytes, 224 vs 225 insns |
| 10c83da0 | WvmInitFuncFlags | 101 | diff: ours 141 bytes, 23 vs 29 insns |
| 10c83e10 | WvmSetFuncFlagState | 72 | MATCH |
| 10c83e60 | WvmAddFuncFlagState | 201 | diff: ours 201 bytes, 50 vs 57 insns |
| 10c83f30 | WvmMdInitEntry | 348 | diff: ours 353 bytes, 82 vs 79 insns |
| 10c84090 | WvmMdMapSsrEntry | 209 | diff: ours 208 bytes, 66 vs 68 insns |
| 10c84170 | WvmMdMakeUnmanagedThunk | 99 | diff: ours 64 bytes, 36 vs 31 insns |
| 10c841e0 | WvmMdMakeUnmanagedThunkNativeEntry | 147 | diff: ours 149 bytes, 47 vs 40 insns |
| 10c84280 | WvmConvertInlineAsm | 373 | diff: ours 336 bytes, 114 vs 112 insns |
| 10c84400 | WvmCheckFunc | 566 | diff: ours 702 bytes, 151 vs 199 insns |
| 10c84640 | WvmMessage | 569 | diff: ours 544 bytes, 155 vs 160 insns |
| 10c84880 | WvmContainsSecurityCheckedCall | 210 | diff: ours 208 bytes, 81 vs 89 insns |
| 10c84960 | WvmIsKnownPublicMember | 144 | diff: ours 901 bytes, 56 vs 349 insns |
| 10c849f0 | WvmIsBaseClassInitialization | 78 | diff: ours 78 bytes, 29 vs 35 insns |
| 10c84a40 | WvmCanInlineManagedTypeMethod | 774 | diff: ours 752 bytes, 230 vs 230 insns |
| 10c84d50 | WvmCanInlineEntry | 105 | diff: ours 105 bytes, 38 vs 37 insns |
| 10c84dc0 | WvmCanInlineFunc | 120 | diff: ours 122 bytes, 39 vs 40 insns |
| 10c84e40 | WvmFixLocalCorSigsTups | 372 | diff: ours 336 bytes, 111 vs 111 insns |
| 10c84fc0 | WvmGetUnsupportedIntrinsicFromMSIL | 409 | diff: ours 409 bytes, 162 vs 162 insns |
| 10c85160 | WvmGetUnsupportedMSIL | 96 | MATCH |
| 10c851c0 | WvmGetUnsupportedNativeFromMSIL | 98 | MATCH |
| 10c85230 | WvmInsertMPtrInit | 518 | diff: ours 464 bytes, 165 vs 156 insns |
| 10c85440 | WvmEliminateTmps | 1830 | diff: ours 1728 bytes, 628 vs 603 insns |
| 10c85b70 | WvmGetQuestionOpDef | 502 | diff: ours 534 bytes, 169 vs 184 insns |
| 10c85d70 | WvmUndoCSEs | 327 | diff: ours 329 bytes, 96 vs 100 insns |
| 10c85ec0 | WvmUndoCanonAssigns | 450 | diff: ours 454 bytes, 146 vs 146 insns |
| 10c86090 | WvmUndoGetInfo | 962 | diff: ours 1003 bytes, 313 vs 322 insns |
| 10c86460 | WvmUndoAddrCSEs | 207 | diff: ours 210 bytes, 72 vs 73 insns |
| 10c86530 | WvmUndoAttemptUndo | 1086 | diff: ours 1024 bytes, 364 vs 348 insns |
| 10c86970 | WvmUndoBreakupLEA | 429 | diff: ours 429 bytes, 156 vs 156 insns |
| 10c86b20 | WvmUndoGetUndoInfo | 31 | MATCH |
| 10c86b40 | WvmUndoRecalcs | 269 | diff: ours 269 bytes, 89 vs 97 insns |
| 10c86c50 | WvmUndoRemoveDeadPhis | 139 | MATCH |
| 10c86ce0 | WvmUndoUsedInAddr | 196 | diff: ours 192 bytes, 71 vs 80 insns |
| 10c86db0 | WvmRenameLifetimes | 81 | diff: ours 80 bytes, 34 vs 31 insns |
| 10c86e10 | WvmIdentifyLifetimes | 81 | diff: ours 80 bytes, 36 vs 36 insns |
| 10c86e70 | WvmCheckForLifeDef | 174 | diff: ours 178 bytes, 66 vs 66 insns |
| 10c86f20 | WvmGetRelatedDefs | 247 | diff: ours 255 bytes, 86 vs 88 insns |
| 10c87020 | WvmGetDefLifetime | 93 | diff: ours 48 bytes, 39 vs 23 insns |
| 10c87080 | WvmRemoveLifetime | 88 | diff: ours 64 bytes, 39 vs 36 insns |
| 10c870e0 | WvmCreateLifetimeSyms | 1124 | diff: ours 912 bytes, 361 vs 306 insns |
| 10c87550 | WvmReplaceSyms | 117 | diff: ours 125 bytes, 49 vs 51 insns |
| 10c875d0 | WvmStackPack | 344 | diff: ours 361 bytes, 117 vs 125 insns |
| 10c87730 | WvmExtractRegCandidates | 104 | diff: ours 106 bytes, 44 vs 43 insns |
| 10c877a0 | WvmOverlayLocals | 241 | diff: ours 128 bytes, 80 vs 53 insns |
| 10c878a0 | WvmComputeLiveOnDef | 803 | diff: ours 368 bytes, 245 vs 137 insns |
| 10c87bd0 | WvmOverlayOneLocal | 427 | diff: ours 416 bytes, 147 vs 147 insns |
| 10c87d80 | WvmBreakupOneOverlay | 100 | diff: ours 100 bytes, 40 vs 41 insns |
| 10c87df0 | WvmReinsertRegCandidates | 92 | diff: ours 93 bytes, 38 vs 40 insns |
| 10c87e50 | WvmAllocOverlayedSyms | 108 | diff: ours 202 bytes, 44 vs 69 insns |
| 10c87ec0 | WvmGetTypeSigHash | 729 | diff: ours 720 bytes, 241 vs 242 insns |
| 10c881a0 | WvmAttachTypeSigSym | 106 | diff: ours 106 bytes, 43 vs 38 insns |
| 10c88210 | WvmHashStoreToken | 103 | diff: ours 96 bytes, 25 vs 23 insns |
| 10c88280 | WvmHashLookupToken | 50 | MATCH |
| 10c882c0 | WvmComputeRegisterPressure | 162 | diff: ours 128 bytes, 52 vs 47 insns |
| 10c88370 | WvmComputeMaxLifeTimes | 577 | diff: ours 288 bytes, 181 vs 100 insns |
| 10c885c0 | WvmRPComputeLocalLiveness | 2650 | diff: ours 1360 bytes, 772 vs 409 insns |
| 10c89020 | WvmRPComputeHighWaterMarks | 761 | diff: ours 576 bytes, 238 vs 189 insns |
| 10c89320 | WvmTupIsRPCandidate | 59 | diff: ours 79 bytes, 21 vs 29 insns |
| 10c89360 | WvmSymIsRPCandidate | 81 | diff: ours 82 bytes, 32 vs 30 insns |
| 10c893c0 | WvmCollectDirectSubstCandidates | 280 | diff: ours 308 bytes, 107 vs 116 insns |
| 10c894e0 | WvmRetypeSingleFloatAsDouble | 921 | diff: ours 464 bytes, 428 vs 156 insns |
