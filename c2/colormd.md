# colormd.obj (src/c2/colormd.c)

c2.dll's x86 register-allocator half: 44 functions, 0x10c22eb0..0x10c265bf (13,819 bytes). Spec: docs/c2/regalloc.md, regalloc_cost.md, immcand.md.
FIRST DRAFT: all 44 are written from the Ghidra C and disassembly in original address order and compile; **4 MATCH** (CmdShrinkEnterloads, RemapEBP, CmdCanDoubleAlign, CmdSetDoubleAlignFlags). Nothing was tuned for bytes.

## Build

    python3 tools/ltcg.py c2.dll src/c2/colormd.c src/c2/bitvect.c --all-internal

Output of the last run: work/decomp/colormd_parts/ltcg.txt.

## Per function

| VA | size | result | function |
|---|---|---|---|
| 10c22eb0 | 1134 | diff (944  aligned 1222) | CmdInit@0 |
| 10c23320 | 89 | diff (41  aligned 39) | CmdAdjustIntRegAvail@4 |
| 10c23380 | 217 | diff (162  aligned 135) | CmdGetNumIntRegs@4 |
| 10c23460 | 83 | diff (16  aligned 19) | CmdGetStartPos@4 |
| 10c234c0 | 83 | diff (16  aligned 27) | CmdGetNextPos@4 |
| 10c23520 | 83 | diff (16  aligned 9) | CmdSetNextPos@8 |
| 10c23580 | 60 | diff (33  aligned 26) | CmdSpillPtrUse@4 |
| 10c23580 | 60 | diff (33  aligned 26) | LoFixIndirections@4 |
| 10c235c0 | 225 | diff (215  aligned 185) | CmdInsertEnter@12 |
| 10c236b0 | 141 | diff (129  aligned 164) | CmdInsertExit@12 |
| 10c23740 | 116 | diff (78  aligned 76) | CmdLoadCost@4 |
| 10c237c0 | 436 | diff (412  aligned 497) | CmdSubCost@8 |
| 10c23980 | 1584 | diff (1259  aligned 2073) | CmdCanDirectSubstitute@8 |
| 10c23fb0 | 796 | diff (542  aligned 956) | CmdCanEnregImmed@8 |
| 10c242d0 | 311 | diff (313  aligned 248) | CmdUpdateCost@12 |
| 10c24410 | 311 | diff (252  aligned 333) | CmdGetEBPCostBenefit@12 |
| 10c24550 | 64 | diff (57  aligned 8) | CmdCanFoldDef@4 |
| 10c24590 | 193 | diff (175  aligned 207) | CmdGetComponents@12 |
| 10c24660 | 109 | diff (102  aligned 90) | CmdIsLegalFold@12 |
| 10c246d0 | 557 | diff (539  aligned 413) | CmdDoFoldDef@12 |
| 10c24900 | 138 | diff (150  aligned 172) | CmdNoFoldBenefit@8 |
| 10c24990 | 139 | diff (149  aligned 85) | CmdTooCheapDef@4 |
| 10c24a20 | 121 | diff (106  aligned 75) | CmdCanFoldTooCheapDef@8 |
| 10c24aa0 | 1114 | diff (991  aligned 1088) | CmdReduceSplits@12 |
| 10c24f00 | 209 | diff (11  aligned 26) | TryToDirectSubstitute@8 |
| 10c24fe0 | 1023 | diff (927  aligned 1009) | CmdProcessBytePressure@12 |
| 10c253e0 | 143 | MATCH | CmdShrinkEnterloads@8 |
| 10c25470 | 185 | diff (159  aligned 74) | CmdSpillImmedBytes@4 |
| 10c25530 | 245 | diff (212  aligned 101) | CmdFixSegRefs@8 |
| 10c25630 | 305 | diff (282  aligned 173) | CmdFoldCheapAdd@8 |
| 10c25770 | 182 | diff (155  aligned 90) | CmdFlagOpeq@4 |
| 10c25830 | 195 | diff (140  aligned 14) | CmdSpillSingleUse@8 |
| 10c25900 | 256 | diff (239  aligned 164) | CmdSpillSingleDef@8 |
| 10c25a00 | 140 | diff (41  aligned 144) | CmdInitPhysregsForPostspill@0 |
| 10c25a90 | 282 | diff (126  aligned 21) | CmdPostspill@4 |
| 10c25bb0 | 441 | diff (340  aligned 288) | SpillReg@8 |
| 10c25d70 | 126 | MATCH | RemapEBP@8 |
| 10c25df0 | 441 | diff (403  aligned 325) | CmdSubstDef@12 |
| 10c25fb0 | 114 | diff (2  aligned 12) | CmdSetConstraints@4 |
| 10c26030 | 776 | diff (708  aligned 1279) | CmdIdentifyImmedCandidates@4 |
| 10c26340 | 148 | diff (150  aligned 75) | CmdClearByteConstraints@4 |
| 10c263e0 | 75 | MATCH | CmdCanDoubleAlign@4 |
| 10c26430 | 99 | MATCH | CmdSetDoubleAlignFlags@4 |
| 10c264a0 | 270 | diff (73  aligned 30) | CmdCanChangeSymToReg@12 |

## Notes and blockers

- Shared headers were not edited (many agents at once). Everything new is in the "local declarations" block at the top of
  colormd.c: the colormd globals (IntPhysRegs 0x10d0cfd0, GFXPhysRegs, MMXPhysRegs, XMMXPhysRegs, NextIntPos 0x10d0f854 and its
  three neighbours, IntRegOrder 0x10ce59a0, FPRegOrder 0x10d439b0, RegUsed 0x10d40c40) and the prototypes of the Cmd* functions
  regalloc.h does not list yet (they belong in regalloc.h's colormd block).
- Signatures follow tools/c2sigs.py, except where Ghidra and the disassembly agree on a different meaning:
  `CmdCanChangeSymToReg(TUPLE* t, TUPLE* leaf, SYM* sym)` has three arguments (leaf in esi); globregs.c declares two
  ([I sig]). `CmdIdentifyImmedCandidates(FUNC*)` returns the candidate count (globregs.c declares it as `SBV*(void)`).
  `CmdCanEnregImmed(SYM*, TUPLE*)`: ecx only has a leaf kind in its low byte, edx = the instruction, esi = 0 in both callers
  (LTCG folded the constant), so the second flag test of the original is dropped here.
- Opcode_dope is a u32 array: index it by opcode (color.c's `Opcode_dope[op * 4]` is Ghidra's byte-offset spelling).
- CmdSpillPtrUse and LoFixIndirections are one body at 0x10c23580 (identical-COMDAT folded); both are written.
- Leaf `reg` fields hold a GLOBREG (kind 2) after RewriteAsGlobregs: `LGR(l)`. SYM+0x38 of RegSym[] is the use count that
  CmdInitPhysregsForPostspill / CmdPostspill read (`RegSym[r].canon` overlay).
- Far from byte-identical: CmdInit, CmdReduceSplits and CmdProcessBytePressure are about half the original size because LTCG
  inlined SbvSetBit/SbvGetOrAddNode/SbvNext/SbvFree there (use the *Inl copies in bitvect.h to approach the original);
  the big switches (CmdCanDirectSubstitute, CmdCanEnregImmed) differ in how cases are grouped into jump tables.
- Unverified readings (marked in the source or here): the argument of GrgGetOpeqDst in CmdCanDirectSubstitute (only its result
  is used), which of `ByteAbleRegs` / `UnByteAbleRegs` Ghidra's `SbvAnd` calls take in CmdProcessBytePressure (read from the
  disassembly: UnByteAbleRegs, the second in CmdSetConstraints), and the TupMakeUnary / TupReplaceSrc operand order in
  CmdSpillSingleUse / CmdSpillSingleDef.
