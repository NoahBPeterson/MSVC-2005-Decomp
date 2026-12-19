# fpreg.obj (c2.dll x86 code generator): first-draft C

Source: `src/c2/fpreg.c` (original path `x86\fpreg.c`). 97 functions, 44373 bytes, 0x10c2eb00 to 0x10c39270. All written, all compile.

Build check (also the per-function byte comparison):

```
python3 tools/ltcg.py c2.dll src/c2/fpreg.c src/c2/bitvect.c --all-internal
```

Status: 97 of 97 written, 97 compiling, 5 MATCH (processEgFLD, processEgFNOP/FTST/FXCH, CanFoldPop), the rest diff. This is a first draft: effort went into getting the logic right, not into byte-matching.

Local declarations (X87STK, FPBLK overlay, RegAttrib/RegSym externs, opcode names, helper macros, prototypes of callees outside the shared headers) are in the block at the top of fpreg.c headed "local declarations: to merge into the shared headers"; each names its target header. Prototypes of the functions in fpreg.c itself are generated forward declarations in the same block.

Aliases (identical code folding, one body): X87StkRaiseGFxToST0 = PrependFxchGFx, FLDCostDif = FOPCostDif, processFMOV_Mem_Mem = processFMOV_STd_Mem, processFMOV_Mem_STs = processFMOV_STd_STs, processEgFTST = processEgFXCH = processEgFNOP.

Notes: the ICE line numbers 0x3b8 (FinalizeBlock) and 0x1646 (PropagateBlocksLiveOnExit) are from the original. The tuple depth byte (+0x1c) and temporaries byte (+0x1d) of the FP* allocator pass are macros TDEPTH/TTEMPS. 0x295 is OPENTERLOAD (a web loaded from memory) and 0x296 OPLEAVESTORE.

| VA | function | status | note |
|---|---|---|---|
| 10c2eb00 | X87MapGFxToSTx | diff (aligned 250) |  |
| 10c2ec10 | TupAddImplicitDstsSrcs | diff (aligned 30) |  |
| 10c2ec80 | AppendFldZeroToBlock | diff (aligned 125) |  |
| 10c2ed30 | AppendFstpGFxToBlock | diff (aligned 413) |  |
| 10c2ee30 | AppendFxchSTxToBlock | diff (aligned 161) |  |
| 10c2eef0 | BalanceBlockWithConstraint | diff (aligned 148) |  |
| 10c2efb0 | BuildLiveOnEntryAndExitSets | diff (aligned 693) |  |
| 10c2f380 | BvFP0ToFP7 | diff (aligned 16) |  |
| 10c2f3a0 | BvGF0ToGF7 | diff (aligned 179) |  |
| 10c2f440 | BvST0ToST7 | diff (aligned 179) |  |
| 10c2f4e0 | FinalizeBlock | diff (aligned 247) |  |
| 10c2f620 | InitializeFunctionBlockList | diff (aligned 61) |  |
| 10c2f6c0 | FgCanonicalizeBlock | diff (aligned 156) |  |
| 10c2f790 | InsertConstraintAirLockBlockBetween | diff (aligned 10) |  |
| 10c2f810 | InsertExitToEntryAdjustments | diff (aligned 193) |  |
| 10c2f8d0 | PerformPostMappingPeepholes | diff (aligned 138) |  |
| 10c2f9a0 | qualifyAndCountFMOVsAndGFxSrcs | diff (aligned 225) |  |
| 10c2fa80 | dstInterferesInInterval | diff (aligned 26) |  |
| 10c2fb40 | PerformPreMappingPeepholes | diff (aligned 1282) |  |
| 10c2ff30 | PrependFxchSrc | diff (aligned 58) |  |
| 10c2ff60 | PrependFxchGFx | diff (aligned 12) |  |
| 10c2ff60 | X87StkRaiseGFxToST0 | alias of PrependFxchGFx |  |
| 10c2ffb0 | PrependFxchSTx | diff (aligned 87) |  |
| 10c30030 | PrependKillGFx | diff (aligned 329) |  |
| 10c30170 | ProcessBlock | diff (aligned 391) |  |
| 10c30350 | X87InstrRefsMmxReg | diff (aligned 65) |  |
| 10c303b0 | processASM | diff (aligned 130) |  |
| 10c30510 | processEMMS | diff (aligned 70) |  |
| 10c30590 | processEgFLD | MATCH |  |
| 10c305b0 | processEgFSIN | diff (aligned 33) |  |
| 10c30610 | processEgFST | diff (aligned 210) | no Ghidra output: written from disassembly |
| 10c30700 | processEgFADD | diff (aligned 364) |  |
| 10c30870 | processEgFSUB | diff (aligned 364) |  |
| 10c309e0 | processEgFCOM | diff (aligned 1537) | form-table field names inferred from FcomTab layout |
| 10c310d0 | processCALL | diff (aligned 215) |  |
| 10c31190 | processEXITGOTO | diff (aligned 307) |  |
| 10c31330 | processFMOV | diff (aligned 872) |  |
| 10c31650 | processFMOV_GFd_GFs | diff (aligned 1426) |  |
| 10c31c60 | processFMOV_GFd_STs | diff (aligned 6) |  |
| 10c31cd0 | processFMOV_GFd_Mem | diff (aligned 349) |  |
| 10c31e70 | processFMOV_STd_GFs | diff (aligned 214) |  |
| 10c31f50 | processFMOV_Mem_Mem | alias of processFMOV_STd_Mem |  |
| 10c31f50 | processFMOV_STd_Mem | diff (aligned 117) |  |
| 10c32000 | processFMOV_Mem_GFs | diff (aligned 149) |  |
| 10c320c0 | processFMOV_Mem_STs | alias of processFMOV_STd_STs |  |
| 10c320c0 | processFMOV_STd_STs | diff (aligned 70) |  |
| 10c32140 | processFCVT | diff (aligned 293) |  |
| 10c321f0 | processMiscFP | diff (aligned 301) | no Ghidra output: written from disassembly |
| 10c322d0 | processSIDEEFFECT | diff (aligned 239) |  |
| 10c323b0 | processEgFNOP | MATCH |  |
| 10c323b0 | processEgFTST | alias of processEgFNOP |  |
| 10c323b0 | processEgFXCH | alias of processEgFNOP |  |
| 10c323c0 | processEgFATAN | diff (aligned 13) |  |
| 10c32410 | processEgFTAN | diff (aligned 171) | no Ghidra output: written from disassembly |
| 10c324d0 | ProcessAnST0Result | diff (aligned 157) |  |
| 10c32550 | PropagateBlocksLiveOnExit | diff (aligned 124) |  |
| 10c32630 | SetGFxLifeAndDeath | diff (aligned 109) |  |
| 10c32780 | validateInstructionIsMapped | diff (aligned 322) |  |
| 10c32850 | validateSrcIsMapped | diff (aligned 129) |  |
| 10c328d0 | X87StkCopy | diff (aligned 12) |  |
| 10c32920 | X87StkEQ | diff (aligned 18) |  |
| 10c329c0 | X87StkMapGFxToSTx | diff (aligned 3) |  |
| 10c32a20 | X87StkMapSTxToGFxAndPop | diff (aligned 303) |  |
| 10c32b80 | X87StkOrderGFxSrc | diff (aligned 574) |  |
| 10c32db0 | X87StkPop | diff (aligned 54) |  |
| 10c32ec0 | X87StkPushGFx | diff (aligned 341) |  |
| 10c33030 | X87StkRaiseGFxyToST01 | diff (aligned 273) |  |
| 10c33100 | X87StkRaiseAndMapSrcsToST0X | diff (aligned 653) |  |
| 10c332e0 | X87StkMapSrcsToSTxy | diff (aligned 151) |  |
| 10c33330 | X87StkWhichStxDoesSrcMapTo | diff (aligned 58) |  |
| 10c33390 | X87StkRenameGFxToST0 | diff (aligned 131) |  |
| 10c334c0 | X87StkSwap | diff (aligned 148) |  |
| 10c33550 | FPColor | diff (aligned 693) |  |
| 10c337d0 | FPInitialRegPressure | diff (aligned 1376) | faithful in structure; line-number tracking omitted |
| 10c33f00 | TryToReverseFCOMP | diff (aligned 325) |  |
| 10c340d0 | FPSpillcosts | diff (aligned 2249) | line-number tracking omitted |
| 10c34a40 | FPAddToPriorityList | diff (aligned 386) |  |
| 10c34c20 | FPSpillWorthless | diff (aligned 786) |  |
| 10c34f80 | FPCheckColorability | diff (aligned 2832) |  |
| 10c35ac0 | GetFPStackLevel | diff (aligned 44) |  |
| 10c35bb0 | SplitAtMismatchedFlowJoinPoints | diff (aligned 931) |  |
| 10c360a0 | SplitAtPostDefEndPoints | diff (aligned 450) |  |
| 10c36210 | GetLiveColoredAtInstr | diff (aligned 21) |  |
| 10c363b0 | InsertColoredLifetimeEndSplit | diff (aligned 676) |  |
| 10c366f0 | FPUpdateRegisterPressure | diff (aligned 3588) | structure per x87.md; exact fld/fxch bookkeeping of the original not reproduced |
| 10c377a0 | FPRewriteAsReal | diff (aligned 3490) | fxch / pop-folding corner cases simplified |
| 10c38530 | FPRemoveSplitGlobregs | diff (aligned 224) |  |
| 10c38690 | FPMakeSplitPoint | diff (aligned 22) |  |
| 10c386b0 | FLDCost | diff (aligned 91) |  |
| 10c38710 | FLDCostDif | alias of FOPCostDif |  |
| 10c38710 | FOPCostDif | diff (aligned 98) |  |
| 10c38770 | FPHoistOutOfLoop | diff (aligned 1370) | airlock set-up and fxch placement condensed |
| 10c38ce0 | CanFoldPop | MATCH |  |
| 10c38d40 | MoveEndPoints | diff (aligned 42) |  |
| 10c38e40 | CanExtendLifetime | diff (aligned 581) |  |
| 10c39200 | UndoDummy | diff (aligned 101) |  |
| 10c39270 | FPSinkIndirStores | diff (aligned 1847) | alias tests and web creation condensed; Itf* call arguments not recovered |
