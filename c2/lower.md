# lower.obj (c2.dll x86 lowering): first draft

Source: `src/c2/lower.c`, 91 functions in original address order (10c3e5e0 .. 10c4b6xx, 53050 bytes), written from the Ghidra
decompilation with prototypes from `tools/c2sigs.py lower.obj`. Hidden register arguments and several operand orders are
guesses, marked `[unverified]` in the source. The block of declarations after the includes ("local declarations") lists
what belongs in the shared headers.

Build and score: `python3 tools/ltcg.py c2.dll src/c2/lower.c src/c2/bitvect.c --all-internal`

Status: 91 of 91 written, 91 of 91 compiling, 3 MATCH, 88 diff.
Not written: none. Not compiling: none.

| VA | bytes | function | status | note |
|---|---|---|---|---|
| 10c3e5e0 | 1486 | Lower | diff |  |
| 10c3ebb0 | 345 | LoLowerTuple | diff |  |
| 10c3ed10 | 61 | LoOpLook | diff |  |
| 10c3ed50 | 141 | LoMOVorLEAHelper | diff |  |
| 10c3ede0 | 219 | LoMoveOpcode | diff |  |
| 10c3eec0 | 199 | LoUnalignedMoveOpcode | diff |  |
| 10c3ef90 | 357 | LoLdsrcTmpreg | diff |  |
| 10c3f100 | 317 | LoMakeTmp | diff |  |
| 10c3f240 | 95 | LoFindLinkedAddrReg1 | diff |  |
| 10c3f2a0 | 298 | LoAddMMXSideEffects | diff |  |
| 10c3f3d0 | 542 | LoLegalizeTuple | diff |  |
| 10c3f5f0 | 1558 | LoAddCallScratchRegs | diff |  |
| 10c3fc10 | 210 | LoInsertIntermediateDstTmp | diff |  |
| 10c3fcf0 | 46 | LoAddCallSrcDst | diff |  |
| 10c3fd20 | 426 | LoDivRem | diff |  |
| 10c3fed0 | 30 | LoDivMulAlreadyLowered | diff |  |
| 10c3fef0 | 235 | LoMakeCDQ | diff |  |
| 10c3ffe0 | 44 | LoMovSrc1ToEnd | diff |  |
| 10c40010 | 284 | LoLowerArgs | diff |  |
| 10c40130 | 971 | LoParameters | diff |  |
| 10c40500 | 297 | LoAttemptToChangeOpcodeFromFMOVToMOV | diff |  |
| 10c40630 | 1444 | LoProcessArgs | diff |  |
| 10c40be0 | 211 | LoProcessI64Arg | diff |  |
| 10c40cc0 | 960 | LoLowerCall | diff |  |
| 10c41080 | 232 | LoUseSdsuCC | diff |  |
| 10c41170 | 932 | LoSpecialOpcodes | diff |  |
| 10c41520 | 534 | LoForceSrcAtDef | diff |  |
| 10c41740 | 840 | LoLoadRegArg | diff |  |
| 10c41a90 | 39 | LoFindTmpRegUse | diff |  |
| 10c41ac0 | 836 | LoForceDst | diff |  |
| 10c41e10 | 309 | LoForceSrc | diff |  |
| 10c41f50 | 234 | LoFixIndir | diff |  |
| 10c42040 | 695 | LoSrcSubsIsLegal | diff |  |
| 10c42300 | 158 | LoLegalTuple | diff |  |
| 10c423a0 | 5268 | LoLegalTupleDstSrcs | diff | operand-class table (LoSseClass 0x10c434c6) lost to a truncated jump table; classes taken from the visible cases |
| 10c43840 | 178 | LoLinkRegs | diff |  |
| 10c43900 | 354 | LoLinkTmpregs | diff |  |
| 10c43a70 | 162 | LoSrcToLink | diff |  |
| 10c43b20 | 667 | LoOkInstr | diff |  |
| 10c43dc0 | 221 | LoMapToMachine | diff |  |
| 10c43ea0 | 17 | LoMapI64 | diff |  |
| 10c43ec0 | 4437 | LoMapI64Early | diff | opcode tables LoI64OpHi1/2 not located |
| 10c45020 | 138 | LoIndirRedef | diff |  |
| 10c450b0 | 432 | LoI64HoistInstr | diff |  |
| 10c45260 | 405 | LoAndOrOpt64 | diff |  |
| 10c45400 | 962 | LoShiftOpt64 | diff |  |
| 10c457d0 | 97 | LoI64HiWordZero | diff |  |
| 10c45840 | 142 | LoI64RemoveHiWordZero | diff |  |
| 10c458d0 | 767 | LoI64InlineHelper | diff |  |
| 10c45bd0 | 379 | LoI64BinaryHelper | diff |  |
| 10c45d50 | 30 | LoChangeToCall | diff |  |
| 10c45d70 | 215 | LoShortenInt64 | diff |  |
| 10c45e50 | 285 | LoInsArgs | diff |  |
| 10c45f70 | 3328 | LoSetFCVTOpcode | diff | many TupMake* operand orders guessed |
| 10c46c70 | 5347 | LoSetOpcode | diff | several hidden register args guessed |
| 10c48160 | 468 | LoXmmCmp | diff | tail reconstructed: Ghidra could not resolve a jump table |
| 10c48340 | 1061 | LoXmmdConvert | diff |  |
| 10c48770 | 126 | LoXmmxConvert | diff |  |
| 10c487f0 | 114 | LoRetypeShiftCount | diff |  |
| 10c48870 | 928 | LoI64HiWord | diff | switch cases reconstructed: Ghidra jump table truncated |
| 10c48c10 | 702 | LoGenSh32 | diff |  |
| 10c48ed0 | 124 | LoLoadToTmpVar | diff |  |
| 10c48f50 | 75 | LoSDSUPeepLegal | MATCH |  |
| 10c48fa0 | 1657 | LoSDSUPeep | diff |  |
| 10c49620 | 190 | LoLoadConst | diff |  |
| 10c496e0 | 90 | LoFindRealSrcSym | diff |  |
| 10c49740 | 140 | LoMakePopReg | diff |  |
| 10c497d0 | 137 | LoMakePushReg | diff |  |
| 10c49860 | 1252 | LoHandleAsm | diff |  |
| 10c49d50 | 676 | LoDivide | diff |  |
| 10c4a000 | 615 | LoRemainder | diff |  |
| 10c4a270 | 278 | LoSpecialDivRem | diff |  |
| 10c4a390 | 51 | LoCorrectCBranch | diff |  |
| 10c4a3d0 | 333 | LoCheckStack | diff |  |
| 10c4a520 | 474 | LoMbArg | diff |  |
| 10c4a700 | 391 | LoLowerArgplace | diff |  |
| 10c4a890 | 60 | LoAddXmmChainStack | MATCH |  |
| 10c4a8d0 | 376 | LoXmmChainLegalSrc | diff |  |
| 10c4aa50 | 218 | LoWalkXmmChain | diff |  |
| 10c4ab30 | 21 | LoOpcodeSatisfyXmmChainSeed | diff |  |
| 10c4ab50 | 52 | LoOpcodeSatisfyXmmChainEle | MATCH |  |
| 10c4ab90 | 903 | LoIdentifyXmmChain | diff |  |
| 10c4af20 | 48 | LoChangeDstToXmmType | diff |  |
| 10c4af50 | 90 | LoChangeSrcToXmmType | diff |  |
| 10c4afb0 | 254 | LoTupXmmMakeSrc | diff |  |
| 10c4b0b0 | 135 | LoTupleChangeConvertToXmmType | diff |  |
| 10c4b140 | 179 | LoTupleChangeToXmmType | diff |  |
| 10c4b200 | 531 | LoChangeXmmChainToXmmType | diff |  |
| 10c4b420 | 210 | LoFindXmmChainTail | diff |  |
| 10c4b500 | 368 | LoXmmRemoveDeadConvert | diff |  |
| 10c4b670 | 307 | LoAvoidExtraSdsuOp | diff |  |
