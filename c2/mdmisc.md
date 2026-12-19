# mdmisc.obj (x86\mdmisc.c): first draft

src/c2/mdmisc.c holds all 113 functions of c2.dll mdmisc.obj (0x10c51040..0x10c5b78b) in address order, each with its VA.
First draft: every function is written, structurally faithful and compiling; byte-matching was not attempted.

Build / check:

    python3 tools/ltcg.py c2.dll src/c2/mdmisc.c src/c2/bitvect.c --all-internal

Result: 113 written, 113 compiling, 15 MATCH.

The block at the top of mdmisc.c headed "local declarations: to merge into the shared headers" holds every type, macro,
global and prototype not yet in the shared headers: register numbers, the FUNC 0x48..0x7c and SSR overlays, the extern
functions of other modules, and three small static helpers (EhCookieEnabled, MkEspBinary, ProfCallRegs). No shared header was edited.

Functions marked `*` contain operands or control flow reconstructed from lossy decompiler output; see the "[uncertain" /
"first draft" comments in the source. The biggest ones: MdmSuperHack, MdmFlexParams, MdmWrnMMXFloatMixing, MdmDetermineDoubleAlignAndFpo,
MdmGenEpilog, MdmFixEbxIntrinsics, MdmAlignCall, MdmRemoveOrModifyDef.

The prolog/epilog helper-name tables (MdmGetPrologHelper / MdmGetEpilogHelper) are 13-way jump tables of `libentry(name)` thunks in the
original; here they are a name table.

| VA | bytes | function | status |
|---|---|---|---|
| 10c51040 | 98 | resetMD | MATCH |
| 10c510b0 | 220 | MDCanonLocal | diff |
| 10c51190 | 46 | adjust_locals_for_canon | MATCH |
| 10c511c0 | 34 | adjust_params_for_eflags_push | MATCH |
| 10c511f0 | 65 | MdmGSBufferCandidate | diff |
| 10c51240 | 420 | datalloc | diff |
| 10c513f0 | 56 | alloalign | MATCH |
| 10c51430 | 32 | MdmSizeBasedAlignment | diff |
| 10c51450 | 364 | MdmDataAlignment | diff |
| 10c515c0 | 115 | allotemp | diff |
| 10c51640 | 1614 | MdmInsertProfileCode | diff |
| 10c51c90 | 26 | MdmNeedChkstk | MATCH |
| 10c51cb0 | 635 | MdmInsertStackAlloc | diff |
| 10c51f30 | 169 | MdmSetFramePointerRegs | diff |
| 10c51fe0 | 84 | MdmMustUseEbpForLocalReg | diff |
| 10c52040 | 796 | MdmFixEbxIntrinsics* | diff |
| 10c52360 | 75 | MdmInitFrameInfo | diff |
| 10c523b0 | 1940 | MdmGenFrameInit | diff |
| 10c52b50 | 84 | MdmCanUseNewEhPrologCall | MATCH |
| 10c52bb0 | 1716 | MdmGenProlog | diff |
| 10c53270 | 2306 | MdmGenEpilog* | diff |
| 10c53b80 | 154 | MdmInstrFaultsIfNot16ByteAligned | diff |
| 10c53c20 | 376 | MdmOpcodeFaultsIfNot16ByteAligned | diff |
| 10c53da0 | 218 | MdmFixupXMMAlignment | diff |
| 10c53e80 | 486 | MdmInsertEntryExit | diff |
| 10c54070 | 3221 | MdmFixFrameAlignment | diff |
| 10c54d10 | 85 | MdmAlignCallParams | diff |
| 10c54d70 | 107 | MdmAlignCallTree | MATCH |
| 10c54de0 | 188 | MdmAlignWalkParams | diff |
| 10c54ea0 | 246 | MdmAlignCall | diff |
| 10c54fa0 | 63 | MdmAlignNestedCall | diff |
| 10c54fe0 | 196 | MdmCanShrinkWrap | diff |
| 10c550b0 | 543 | MdmGenerateGSCookieCheck | diff |
| 10c552d0 | 536 | MdmEmitGSCookieInit | diff |
| 10c554f0 | 64 | MdmMakePushReg | diff |
| 10c55530 | 64 | MdmMakePopReg | diff |
| 10c55570 | 130 | SaveCalleesManaged | diff |
| 10c55600 | 89 | RestoreCalleesManaged | diff |
| 10c55660 | 183 | SaveCallees | diff |
| 10c55720 | 185 | RestoreCallees | diff |
| 10c557e0 | 254 | MdmGenRegSave | diff |
| 10c558e0 | 153 | MdmGenRegRestore | diff |
| 10c55980 | 20 | MdmPutShorteningConverts | MATCH |
| 10c559a0 | 74 | MdmClearStackLevels | MATCH |
| 10c559f0 | 72 | MdmClearStackLevel | diff |
| 10c55a40 | 223 | MdmTrackEBP | diff |
| 10c55b20 | 40 | MdmSetStackLevels | MATCH |
| 10c55b50 | 405 | MdmSetStackLevel | diff |
| 10c55cf0 | 1146 | MdmSetTupleStackLevel | diff |
| 10c56170 | 138 | MdmSetOperandStackLevels | diff |
| 10c56200 | 88 | MdmAdjustOffs | diff |
| 10c56260 | 257 | WorthitFPO | diff |
| 10c56370 | 54 | MdmCanAlloRegType | MATCH |
| 10c563b0 | 1003 | MdmAlloRegParams* | diff |
| 10c567a0 | 296 | MdmAlloXMMXRegParams | diff |
| 10c568d0 | 188 | MdmParamNum | diff |
| 10c56990 | 125 | MdmGetParam | MATCH |
| 10c56a10 | 101 | MdmDebugReg | diff |
| 10c56a80 | 31 | MdTmpregIsColored | MATCH |
| 10c56aa0 | 298 | MdAdjustFrame | diff |
| 10c56bd0 | 149 | MdmGetTlsArrayBase | diff |
| 10c56c70 | 172 | MdmAdjustTlsArrayBaseSafety | diff |
| 10c56d20 | 116 | md_create_this | diff |
| 10c56da0 | 34 | md_create_scratch_thunk_reg | diff |
| 10c56dd0 | 371 | MdPrepAdjustBranchLength | diff |
| 10c56f50 | 160 | MdAdjustBranchLength | diff |
| 10c56ff0 | 101 | MdmCCUsed | diff |
| 10c57060 | 79 | MdmInitClean | diff |
| 10c570b0 | 168 | MdmFixOpcodeForMemToReg | diff |
| 10c57160 | 71 | MdmCanResizeRegisterToSize | diff |
| 10c571b0 | 77 | MdmCanReplaceMemWithReg | diff |
| 10c57200 | 612 | MdmCanReplaceRegWithReg | diff |
| 10c57470 | 614 | MdmCanReplaceImmedWithReg | diff |
| 10c576e0 | 133 | MdmReplaceImmedWithReg | diff |
| 10c57770 | 161 | MdmIsLongLoadImmed | diff |
| 10c57820 | 237 | MdmShortenLoadImmedWithReg | diff |
| 10c57910 | 648 | MdmGetLoadedImmed | diff |
| 10c57ba0 | 868 | MdmRemoveOrModifyDef* | diff |
| 10c57f10 | 104 | MdmCheckTupleForParamRef | diff |
| 10c57f80 | 1908 | MdmDetermineDoubleAlignAndFpo | diff |
| 10c58700 | 108 | MdmChangeTupSymAlign | diff |
| 10c58770 | 149 | MdmCanPromoteTupSym | diff |
| 10c58810 | 368 | MdmDeterminePromoteAlign | diff |
| 10c58980 | 159 | MdmWillUseEbxConservative | diff |
| 10c58a20 | 88 | MdmIsFPOLegal | diff |
| 10c58a80 | 43 | MdmCanDoubleAlign | MATCH |
| 10c58ab0 | 102 | data_cache_opt | diff |
| 10c58b20 | 275 | MdmQuerySideEffect | diff |
| 10c58c40 | 1630 | MdmSuperHack* | diff |
| 10c592a0 | 298 | MdmAddToGenSet | diff |
| 10c593d0 | 80 | MdmSaveAndRestoreCallees | MATCH |
| 10c59420 | 64 | MdmAllowFlexParams | diff |
| 10c59460 | 2977 | MdmFlexParams* | diff |
| 10c5a010 | 498 | MdmAllocateFlexParam | diff |
| 10c5a210 | 376 | MdmAllocateXmmFlexParam | diff |
| 10c5a390 | 1335 | MdmWrnMMXFloatMixing | diff |
| 10c5a8d0 | 368 | MdmWrnProcessTuple | diff |
| 10c5aa40 | 108 | MdmEmitWarning | diff |
| 10c5aab0 | 502 | MdmWrnAssembly | diff |
| 10c5acb0 | 122 | MdmGetShortSegment | diff |
| 10c5ad30 | 306 | MdmFlagUnsafeForStackPackParams | diff |
| 10c5ae70 | 222 | MdmEnsureNotEndInCall | diff |
| 10c5af50 | 47 | coff_fixoffset | diff |
| 10c5af80 | 232 | MdmAdjustStackLevelAfterCall | diff |
| 10c5b070 | 47 | MdmGetGlobalSecurityCookie | diff |
| 10c5b0a0 | 472 | MdmDeterminePrologCall | diff |
| 10c5b280 | 252 | MdmGetPrologHelper | diff |
| 10c5b380 | 180 | MdmGetEpilogHelper | diff |
| 10c5b440 | 264 | MdmRegisterEHRecordLate | diff |
| 10c5b550 | 156 | MdmXorScopeTable | diff |
| 10c5b5f0 | 149 | MdmGetHelperStackLevelAdjustment | diff |
| 10c5b690 | 97 | MdmAlignFuncStartForHotPatch | diff |
| 10c5b700 | 139 | MdmEnsureFuncHotPatchable | diff |
