# ssapeepscommon.obj (c2.dll 14.00.50727.762)

First draft: `src/c2/ssapeepscommon.c`, all 32 functions (VA 0x10ccbd30..0x10ccf1ff, 13275 bytes) written in address
order, all compiling, 2 MATCH. Written from Ghidra output plus disassembly (argument orders and register
conventions read from the asm where Ghidra lost them); byte-matching not attempted.

Build command:

    python3 tools/ltcg.py c2.dll src/c2/ssapeepscommon.c src/c2/bitvect.c --all-internal

Local declarations (types SSAUSE / SSAUSEVEC / STNODE, field-overlay macros, the PpSsa* / CleanSsa* globals with
VAs, prototypes of ssapeeps.obj / mdmisc.obj / sizeopt.obj callees) are in a block at the top of the .c file,
each marked with the header it belongs in. No shared header was edited.

## Status

| VA | bytes | function | status | note |
|---|---|---|---|---|
| 10ccbd30 | 47 | PpSsaDeadStores | diff | aligned 8  (ours 47 bytes, 15 vs 15 insns) |
| 10ccbd60 | 307 | PpSsaIndir1Covers2 | diff | aligned 191  (ours 304 bytes, 106 vs 113 insns) |
| 10ccbea0 | 1041 | PpSsaStCollectCandidates | diff | aligned 912  (ours 896 bytes, 324 vs 293 insns) |
| 10ccc2c0 | 2508 | PpSsaStKillDead | diff | aligned 2177  (ours 2112 bytes, 766 vs 657 insns) |
| 10cccc90 | 76 | PpSsaRemoveDummyAssign | diff | aligned 14  (ours 76 bytes, 30 vs 30 insns) |
| 10cccce0 | 431 | PpSsaRegCopy | diff | aligned 263  (ours 431 bytes, 133 vs 136 insns) |
| 10ccce90 | 1858 | PpSsaIndirLoad | diff | aligned 1111  (ours 1840 bytes, 556 vs 573 insns) |
| 10ccd5e0 | 706 | PpSsaIndirStore | diff | aligned 410  (ours 723 bytes, 230 vs 243 insns) |
| 10ccd8b0 | 166 | PpSsaCreateSideEffect | diff | aligned 136  (ours 160 bytes, 54 vs 57 insns) |
| 10ccd960 | 518 | PpSsaTupRemove | diff | aligned 310  (ours 526 bytes, 174 vs 173 insns) |
| 10ccdb70 | 206 | PpSsaDefInRange | diff | aligned 98  (ours 192 bytes, 78 vs 88 insns) |
| 10ccdc40 | 87 | PpCanPropagateForwardStep | diff | aligned 14  (ours 87 bytes, 35 vs 34 insns) |
| 10ccdca0 | 771 | PpCanPropagateForward | diff | aligned 457  (ours 768 bytes, 261 vs 258 insns) |
| 10ccdfb0 | 86 | PpDstUse | diff | aligned 33  (ours 80 bytes, 41 vs 36 insns) |
| 10cce010 | 109 | PpSsaTupExtendSrc | diff | aligned 79  (ours 96 bytes, 41 vs 47 insns) |
| 10cce080 | 119 | PpSsaTupReplaceSrc | diff | aligned 176  (ours 215 bytes, 47 vs 78 insns) |
| 10cce100 | 268 | PpSsaTupDominatesIndir | diff | aligned 119  (ours 256 bytes, 98 vs 102 insns) |
| 10cce210 | 79 | PpSsaDefInSdsuChain | diff | aligned 10  (ours 81 bytes, 31 vs 32 insns) |
| 10cce260 | 330 | CleanSsaBegin | diff | aligned 92  (ours 333 bytes, 78 vs 83 insns) |
| 10cce3b0 | 143 | CleanSsaEnd | diff | aligned 46  (ours 128 bytes, 37 vs 39 insns) |
| 10cce440 | 264 | CleanSsaComputeGlobalInfo | diff | aligned 187  (ours 256 bytes, 85 vs 88 insns) |
| 10cce550 | 694 | CleanSsaCollectLocalInfo | diff | aligned 435  (ours 560 bytes, 203 vs 170 insns) |
| 10cce810 | 843 | CleanSsaOpt | diff | aligned 686  (ours 720 bytes, 258 vs 224 insns) |
| 10cceb60 | 52 | CleanSsaMakeSet | diff | aligned 7  (ours 54 bytes, 16 vs 17 insns) |
| 10cceba0 | 36 | CleanSsaAddToSet | diff | aligned 30  (ours 40 bytes, 11 vs 13 insns) |
| 10ccebd0 | 86 | CleanSsaMakeSubset | diff | aligned 29  (ours 86 bytes, 28 vs 29 insns) |
| 10ccec30 | 55 | CleanSsaSearchSetForIntConst | MATCH |  |
| 10ccec70 | 278 | CleanSsaProveDef1Eq2 | diff | aligned 387  (ours 345 bytes, 97 vs 122 insns) |
| 10cced90 | 387 | CleanSsaProveDef1EqLeaf | diff | aligned 302  (ours 391 bytes, 144 vs 137 insns) |
| 10ccef20 | 110 | CleanSsaHandleRedundantLoad | diff | aligned 9  (ours 110 bytes, 35 vs 35 insns) |
| 10ccef90 | 73 | CleanSsaOtherDstsHaveNoSsaUses | MATCH |  |
| 10ccefe0 | 541 | PpSsaRematerialize | diff | aligned 188  (ours 564 bytes, 158 vs 163 insns) |

## Notes

- Not-sure argument orders (guessed from c2sigs / Ghidra, not fully traced): `CleanSsaAddToSet` (a esi, b edi),
  `CleanSsaMakeSubset` (parent eax, leaf ecx, sub stack), the unseen first `PpCanPropagateForward` call in
  `PpSsaIndirStore`, and the size argument of its `MdmCanResizeRegisterToSize`. `CleanSsaProveDef1Eq2` has four stack
  arguments (size, def1, def2, one unread).
- `CleanSsaMakeSet` is inlined at its callers in ssapeeps.obj in this build (kept as a function here).
- `PpSsaTupReplaceSrc` is bigger than the original (SzoRetypeLeaf / TupCopy inlining), `CleanSsaProveDef1Eq2` too.
- Static helpers `StAddrOk`, `StAddrOkNoPhi`, `StDropMemDst`, `CsTracked` fold code the original has inline (the base /
  index SSA test of a store candidate, the "drop the memory destination but keep the register result" block, the
  tracked-register bit test); they are not original functions.
- The dead-store pass keeps its candidate mark in the tuple's byte +0x1c (INSTRHDR.seqno low byte).
