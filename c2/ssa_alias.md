# ssa_alias.obj (c2.dll 14.00.50727.762)

First draft: `src/c2/ssa_alias.c`, all 74 functions (VA 0x10be3c00..0x10be8634, 18507 bytes) written in address
order, all compiling, 7 MATCH. Draft written from Ghidra output plus disassembly; byte-matching not attempted.

Build command:

    python3 tools/ltcg.py c2.dll src/c2/ssa_alias.c src/c2/bitvect.c --all-internal

Local declarations (types OPTRENAME / KILLACT / SSAHSHNODE / SSAUSEVEC, SSA_* accessors, ssa globals, predicates
SsaLeafSym / SsaLeafIsUnaliased / SsaInstrIsInteresting / SsaStackOf) are in a block at the top of the .c file, each
marked with the header it belongs in. No shared header was edited.

## Status

| VA | bytes | function | status | note |
|---|---|---|---|---|
| 10be3c00 | 148 | SsaOptHshAliasedSym | diff | ours 148 bytes, 56 vs 56 insns |
| 10be3ca0 | 171 | SsaOptHshRegOrUnaliasedSym | diff | ours 175 bytes, 64 vs 63 insns |
| 10be3d50 | 60 | SsaDeriveLvalDef | diff | ours 61 bytes, 21 vs 21 insns |
| 10be3d90 | 254 | SsaOptHshLeaf | diff | ours 160 bytes, 88 vs 64 insns |
| 10be3e90 | 75 | SsaOptHshIndirBase | diff | ours 77 bytes, 25 vs 26 insns |
| 10be3ee0 | 78 | SsaDetermineIndirBucket | diff | ours 153 bytes, 31 vs 57 insns |
| 10be3f30 | 208 | SsaOptHshIndir | diff | ours 399 bytes, 76 vs 130 insns |
| 10be4000 | 147 | SsaOptTos | diff | ours 48 bytes, 52 vs 17 insns |
| 10be40a0 | 252 | SsaObtainStackAndBv | diff | ours 144 bytes, 69 vs 56 insns |
| 10be41a0 | 311 | SsaOptPushDef | diff | ours 315 bytes, 100 vs 101 insns |
| 10be42e0 | 790 | SsaOptMaintainAssociateSet | diff | ours 790 bytes, 264 vs 263 insns |
| 10be4600 | 576 | SsaOptCheckAssociateDef | diff | ours 628 bytes, 190 vs 210 insns |
| 10be4840 | 834 | SsaOptInsertRho | diff | ours 832 bytes, 270 vs 277 insns |
| 10be4b90 | 269 | SsaLoptTerminatePartials | diff | ours 176 bytes, 93 vs 59 insns |
| 10be4ca0 | 105 | SsaOptWireRvalUse | diff | ours 105 bytes, 36 vs 36 insns |
| 10be4d10 | 254 | SsaDefThroughEquiv | diff | ours 254 bytes, 91 vs 97 insns |
| 10be4e10 | 384 | SsaLoptRenameRval | diff | ours 384 bytes, 143 vs 149 insns |
| 10be4f90 | 426 | SsaThreadKillActions | diff | ours 288 bytes, 145 vs 102 insns |
| 10be5140 | 117 | SsaOptIgnoreOperation | MATCH |  |
| 10be51c0 | 181 | SsaOptKillWithRegSet | diff | ours 96 bytes, 63 vs 35 insns |
| 10be5280 | 47 | SsaOptKillWith | MATCH |  |
| 10be52b0 | 239 | SsaOptKillWithCall | diff | ours 208 bytes, 88 vs 84 insns |
| 10be53a0 | 150 | SsaKillCurrentUnaliasedScalars | diff | ours 193 bytes, 54 vs 70 insns |
| 10be5440 | 250 | SsaKillCurrentAliasedScalars | diff | ours 160 bytes, 88 vs 62 insns |
| 10be5540 | 172 | SsaOptKillReaching | diff | ours 80 bytes, 62 vs 43 insns |
| 10be55f0 | 380 | SsaLoptRenameInstrUnaliased | diff | ours 272 bytes, 131 vs 106 insns |
| 10be5770 | 824 | SsaOptEnd | diff | ours 496 bytes, 263 vs 177 insns |
| 10be5ab0 | 91 | SsaOptPutPhiInTupleStream | diff | ours 91 bytes, 28 vs 29 insns |
| 10be5b10 | 127 | SsaOptMakeSimplePhiNode | diff | ours 127 bytes, 45 vs 49 insns |
| 10be5b90 | 229 | SsaOptInstantiateHshNoPhi | diff | ours 277 bytes, 79 vs 99 insns |
| 10be5c80 | 764 | SsaGoptPageInPhis | diff | ours 432 bytes, 244 vs 148 insns |
| 10be5f80 | 153 | SsaGoptProbeTos | diff | ours 48 bytes, 56 vs 20 insns |
| 10be6020 | 246 | SsaGoptPopDef | diff | ours 112 bytes, 75 vs 47 insns |
| 10be6120 | 101 | SsaOptRenamePhiArg | diff | ours 137 bytes, 38 vs 49 insns |
| 10be6190 | 83 | SsaGoptRenamePhis | diff | ours 84 bytes, 35 vs 36 insns |
| 10be61f0 | 162 | SsaLoptPushEntryTup | diff | ours 160 bytes, 63 vs 61 insns |
| 10be62a0 | 508 | SsaLoptRename | diff | ours 416 bytes, 150 vs 131 insns |
| 10be64a0 | 173 | SsaGoptCseWithPhi | diff | ours 80 bytes, 59 vs 31 insns |
| 10be6550 | 113 | SsaGoptRenameOperation | diff | ours 150 bytes, 45 vs 53 insns |
| 10be65d0 | 340 | SsaGoptRenameLvals | diff | ours 224 bytes, 125 vs 97 insns |
| 10be6730 | 284 | SsaGoptRenameRval | diff | ours 256 bytes, 107 vs 100 insns |
| 10be6850 | 382 | SsaGoptRenameRvals | diff | ours 352 bytes, 135 vs 126 insns |
| 10be69d0 | 344 | SsaGoptPopTup | diff | ours 402 bytes, 123 vs 139 insns |
| 10be6b30 | 79 | SsaGoptPopUnaliased | diff | ours 175 bytes, 34 vs 64 insns |
| 10be6b80 | 223 | SsaOptPop | diff | ours 281 bytes, 74 vs 84 insns |
| 10be6c60 | 377 | SsaGoptOptimize | diff | ours 521 bytes, 133 vs 169 insns |
| 10be6de0 | 89 | SsaGoptResetStack | diff | ours 89 bytes, 22 vs 22 insns |
| 10be6e40 | 199 | SsaGoptPushEntry | diff | ours 199 bytes, 81 vs 79 insns |
| 10be6f10 | 85 | SsaGoptRename | diff | ours 185 bytes, 26 vs 50 insns |
| 10be6f70 | 400 | SsaOptRenameInit | diff | ours 400 bytes, 112 vs 124 insns |
| 10be7100 | 182 | SsaRealloc | MATCH |  |
| 10be71c0 | 33 | SsaPotentialPRE | diff | ours 35 bytes, 15 vs 16 insns |
| 10be71f0 | 124 | SsaEditEdge | diff | ours 124 bytes, 47 vs 53 insns |
| 10be7270 | 383 | SsaGoptPartial | diff | ours 530 bytes, 119 vs 170 insns |
| 10be73f0 | 82 | SsaMarkInitialUselessPhis | MATCH |  |
| 10be7450 | 142 | SsaMarkWeb | diff | ours 153 bytes, 57 vs 62 insns |
| 10be74e0 | 201 | SsaMarkWebsOfUselessPhis | diff | ours 204 bytes, 72 vs 71 insns |
| 10be75b0 | 99 | SsaRemoveDeadPhis | diff | ours 99 bytes, 45 vs 46 insns |
| 10be7620 | 120 | SsaPartiallyAvailable | MATCH |  |
| 10be76a0 | 328 | SsaOptInitializeInstr | diff | ours 330 bytes, 123 vs 123 insns |
| 10be77f0 | 583 | SsaOptInitialize | diff | ours 583 bytes, 177 vs 177 insns |
| 10be7a40 | 135 | SsaIncreaseCurrentVarLimit | MATCH |  |
| 10be7ad0 | 300 | SsaPostPass | diff | ours 310 bytes, 103 vs 108 insns |
| 10be7c00 | 310 | SsaOptShit | diff | ours 310 bytes, 56 vs 56 insns |
| 10be7d40 | 406 | SsaOptIncludeAllUnaliasedUses | diff | ours 400 bytes, 122 vs 125 insns |
| 10be7ee0 | 422 | SsaOptimize | diff | ours 422 bytes, 97 vs 96 insns |
| 10be8090 | 449 | SsaOptimizeEnd | diff | ours 448 bytes, 115 vs 114 insns |
| 10be8260 | 112 | SsaAddUse | diff | ours 114 bytes, 40 vs 40 insns |
| 10be82d0 | 122 | SsaRemoveAllUses | diff | ours 130 bytes, 51 vs 53 insns |
| 10be8350 | 61 | SsaAddAllUses | diff | ours 194 bytes, 26 vs 66 insns |
| 10be8390 | 254 | SsaComputeForwardVectSizes | diff | ours 255 bytes, 82 vs 86 insns |
| 10be8490 | 75 | SsaAllocateForwardVects | diff | ours 75 bytes, 23 vs 26 insns |
| 10be84e0 | 230 | SsaFillForwardVects | diff | ours 426 bytes, 79 vs 125 insns |
| 10be85d0 | 100 | SsaComputeForwardEdges | MATCH |  |

## Uncertainties and known deviations

- Parameter orders were read from the asm; a few differ from the c2sigs orders: SsaOptPushDef(leaf, ctx, instr, hsh, blk),
  SsaOptWireRvalUse(leaf, instr, hsh, blk, node), SsaOptCheckAssociateDef(list, leaf, instr, blk, hsh),
  SsaOptMaintainAssociateSet(leaf, instr, hsh, node, prev, blk), SsaOptInsertRho(leaf, instr, list, blk).
- SsaInsertVirtualDominanceFrontier (ssa_core) is declared locally as (kind, hsh, blk): the asm has ebx = kind,
  [esp+4] = hsh, [esp+8] = blk; c2sigs lists (int, BLOCK*, int).
- SsaOptInstantiateHshNoPhi and SsaGoptPageInPhis take an unused BLOCK* (register-passed, never read).
- SsaKillCurrentUnaliasedScalars calls SsaOptHshLeaf(l) with the same leaf each loop iteration, as the compiled code does.
- SsaOptKillWithRegSet uses TSET.value as an SBV*. SsaDeriveLvalDef returns an instruction's +0x0c as a pointer when
  its tag bits are 0.
- SsaPotentialPRE / SsaEditEdge: the roles of the two arguments are inferred from the asm.
- The mark byte of a phi (INSTRHDR.seqno low byte) is the "useless phi" mark used by SsaMarkWeb and friends.
- SsaOptShit / SsaOptimize / SsaOptimizeEnd free the SSA pools (kinds 0x15..0x19) with freememInl; the Ghidra output
  shows inlined freelst + field clears, taken here to be that inline.
- SsaOptimizeEnd clears BLOCK +0x188 (named cpropPending in il.h; ssa reuses it).
- Several diffs are inlining differences (SsaOptHshLeaf / SsaOptTos / predicates are inlined in the original in
  places); the SsaLeafIsUnaliased predicate shows as "unbound" in the build report.
