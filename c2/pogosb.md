# pogosb.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/pogosb.c: all 43 functions written and compiling; 2 MATCH (PogoSbFreeLiveness, PogoSbDefinesByteRegister), the rest diff. Plus two static helpers (PogoSbFindSubReg, PogoSbSymByKey) and the forceinline PogoSbBit.

Build:

    python3 tools/ltcg.py c2.dll src/c2/pogosb.c src/c2/bitvect.c --all-internal

Notes: register arguments Ghidra hid (the Sbv* operands, which live set goes where) were inferred, so several bodies are structural approximations: PogoSbCopyElimination (two passes, record layout guessed), PogoSbPushDefsTrace/BlockCandidates (set roles), PogoSbPushDefsIfThenElse, PogoSbFindSESE (control flow kept as gotos). Block fields 0x2c/0x30 are the live-in/live-out SBVs (BLK_LIVEIN/OUT). Types, macros and externs of other modules are in the "local declarations" block, each tagged with the header it belongs in; their signatures are logical, not the recovered register conventions.

| VA | bytes | status | function |
|---|---|---|---|
| 10cb4be0 | 68 | diff | PogoSbPrepFG |
| 10cb4c30 | 73 | diff | PogoSbDefPush |
| 10cb4c80 | 133 | diff | PogoSbCopyElim |
| 10cb4d10 | 560 | diff | PogoSbPushDefs |
| 10cb4f40 | 640 | diff | PogoSbPushDefsTrace |
| 10cb51c0 | 576 | diff | PogoSbBlockCandidates |
| 10cb5400 | 952 | diff | PogoSbDefPushWorkList |
| 10cb57c0 | 224 | diff | PogoSbPushDefCopies |
| 10cb58a0 | 805 | diff | PogoSbPushDef |
| 10cb5bd0 | 652 | diff | PogoSbMovableInRange |
| 10cb5e60 | 1763 | diff | PogoSbRewriteIfMovable |
| 10cb6550 | 571 | diff | PogoSbComputeNotAvail |
| 10cb6790 | 645 | diff | PogoSbUpdateTraceDataFlow |
| 10cb6a20 | 1251 | diff | PogoSbSubstitutionPossible |
| 10cb6f10 | 264 | diff | PogoSbRewriteTraceRange |
| 10cb7020 | 944 | diff | PogoSbRewriteTupleRange |
| 10cb73d0 | 358 | diff | PogoSbBlockAppearances |
| 10cb7540 | 1488 | diff | PogoSbPushDefsIfThenElse |
| 10cb7b10 | 57 | diff | PogoSbSymDefEffect |
| 10cb7b50 | 111 | diff | PogoSbInitLive |
| 10cb7bc0 | 571 | diff | PogoSbRewriteLegal |
| 10cb7e00 | 3997 | diff | PogoSbCopyElimination |
| 10cb8da0 | 1838 | diff | PogoSbDeadStores |
| 10cb94d0 | 127 | diff | PogoSbRemove |
| 10cb9550 | 416 | diff | PogoSbIterateLiveness |
| 10cb96f0 | 1134 | diff | PogoSbCalculateLiveness |
| 10cb9b60 | 295 | diff | PogoSbBlockLiveness |
| 10cb9c90 | 89 | MATCH | PogoSbFreeLiveness |
| 10cb9cf0 | 800 | diff | PogoSbInstrEffect |
| 10cba010 | 633 | diff | PogoSbComputeCalleesUsed |
| 10cba290 | 39 | MATCH | PogoSbDefinesByteRegister |
| 10cba2c0 | 137 | diff | PogoSbAnyECMembersSet |
| 10cba350 | 180 | diff | PogoSbPartialOverlapECMembersSet |
| 10cba410 | 180 | diff | PogoSbAnyOverlapECMembersSet |
| 10cba4d0 | 171 | diff | PogoSbNonOverlapECMembersSet |
| 10cba580 | 200 | diff | PogoSbSetAllPartialOverlap |
| 10cba650 | 175 | diff | PogoSbClearAllPartialOverlap |
| 10cba700 | 179 | diff | PogoSbSetAllStrictPartialOverlap |
| 10cba7c0 | 134 | diff | PogoSbSetAllCompleteOverlap |
| 10cba850 | 109 | diff | PogoSbClearAllCompleteOverlap |
| 10cba8c0 | 496 | diff | PogoSbFindSESE |
| 10cbaab0 | 124 | diff | PogoSbTupQuerySideEffect |
| 10cbab30 | 277 | diff | PogoSbRemoveDummyDests |
