# pogomd.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/pogomd.c: all 38 functions written and compiling; 4 MATCH (PogoMdIntrinIsCall, PogoMdSubstituting, PogoMdGetRegSaveSet, PogoMdGetRegRestoreSet), the rest diff.
Plus five static helpers (PogoMdRegLeaf, PogoMdIConst, PogoMdPush, PogoMdUnlink, PogoMdInsertAfter, PogoMdFreeGoptList) that stand for tuple-building sequences the original wrote inline.

Build:

    python3 tools/ltcg.py c2.dll src/c2/pogomd.c src/c2/bitvect.c --all-internal

Notes:
- The register arguments Ghidra hides were recovered from the disassembly for the probe-lowering functions (LowerValueProbe,
  LowerPathProbe, LowerProbe, GenExit, ProbeInt64Compare, FoldLEA, SingleDefRewrite, SbInit): TupMakeBinary/Unary/Indir/Call
  argument lists follow the asm. Register numbers: RegSym[5] = esp (0x10d0a150), RegSym[6] = frame reg, RegSym[3] = ebx.
- Structural approximations (arguments or roles inferred, not verified by a diff): PogoMdSingleDefRewrite (hidden
  arguments of ItfDefInRange/ItfMovableInRange/TupAreSameFinalLeaf), PogoMdOptTrace (the inline block-number code is
  replaced by FgNumberBlocksHelper; FgInsertSafeAirlockBlock2/FgIsTransferTarget argument lists guessed), PogoMdOptSuperBlock
  (the TRACE start/end), PogoMdSeparateDeadTrace (return value unknown; Ghidra shows void), PogoMdInstrIdiom (4th argument unused).
- SingleDefOpt zeroes its two 9-entry arrays; the original leaves them uninitialised.
- Types, macros and externs of other modules are in the "local declarations" block, each tagged with the header it belongs in;
  prototypes of other modules use the logical signatures (conventions not recovered).

| VA | bytes | status | function |
|---|---|---|---|
| 10cbe600 | 157 | MATCH | PogoMdIntrinIsCall |
| 10cbe6a0 | 126 | diff | PogoMdSaveXMM |
| 10cbe720 | 126 | diff | PogoMdRestoreXMM |
| 10cbe7a0 | 411 | diff | PogoMdLowerValueProbe |
| 10cbe940 | 366 | diff | PogoMdLowerPathProbe |
| 10cbeab0 | 592 | diff | PogoMdLowerProbe |
| 10cbed00 | 278 | diff | PogoMdProbeInt64Compare |
| 10cbee20 | 78 | diff | PogoMdProbeTryEnd |
| 10cbee70 | 69 | diff | PogoMdProbeCatch |
| 10cbeec0 | 278 | diff | PogoMdGetReturnRegs |
| 10cbefe0 | 317 | diff | PogoMdGenExit |
| 10cbf120 | 414 | diff | PogoMdInitSeparation |
| 10cbf2c0 | 855 | diff | PogoMdSeparateDeadTrace |
| 10cbf620 | 271 | diff | PogoMdAddStackRefReg |
| 10cbf730 | 137 | diff | PogoMdSbUndoRiscify |
| 10cbf7c0 | 302 | diff | PogoMdOptSuperBlock |
| 10cbf8f0 | 1883 | diff | PogoMdOptTrace |
| 10cc0050 | 1009 | diff | PogoMdSbBlockLive |
| 10cc0450 | 105 | diff | PogoMdSbUndoRiscifyBlock |
| 10cc04c0 | 1007 | diff | PogoMdSingleDefOpt |
| 10cc08b0 | 1361 | diff | PogoMdSingleDefRewrite |
| 10cc0e10 | 521 | diff | PogoMdSbDontMoveOpcode |
| 10cc1020 | 386 | diff | PogoMdCantSubstituteOpcode |
| 10cc11b0 | 382 | diff | PogoMdCanSubstitute |
| 10cc1330 | 133 | MATCH | PogoMdSubstituting |
| 10cc13c0 | 582 | diff | PogoMdSbInit |
| 10cc1610 | 87 | diff | PogoMdSbUnInit |
| 10cc1670 | 232 | diff | PogoMdGetConstantSource |
| 10cc1760 | 279 | diff | PogoMdInstrIdiom |
| 10cc1880 | 82 | MATCH | PogoMdGetRegSaveSet |
| 10cc18e0 | 82 | MATCH | PogoMdGetRegRestoreSet |
| 10cc1940 | 547 | diff | PogoMdOptIfThenElse |
| 10cc1b70 | 380 | diff | PogoMdCleanCalleeSaved |
| 10cc1cf0 | 119 | diff | PogoMdAddProbeInterf |
| 10cc1d70 | 121 | diff | PogoMdSbUndoRiscifyRange |
| 10cc1df0 | 488 | diff | PogoMdFoldLEA |
| 10cc1fe0 | 131 | diff | PogoMdFallThroughProbeLoc |
| 10cc2070 | 23 | diff | PogoMdValueProfileOpcode |
