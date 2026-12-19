# schedmd.obj (c2.dll 14.00.50727.762, 0x10c5eee0..0x10c60fb5)

First-draft C for all 22 functions in `src/c2/schedmd.c`, in address order: the x86 side of the instruction scheduler
(per-function set-up, prologue/epilogue marker handling, P6 functional-unit pick, dag latency and stall adjustments,
and the address-generation-interlock dependence breaking).

Build / compile check:

    python3 tools/ltcg.py c2.dll src/c2/schedmd.c src/c2/bitvect.c --all-internal

Result: 22 of 22 written, 22 compiling, 0 MATCH (all diff; aligned scores below).

## Notes
- No shared header was edited. The "local declarations" block of schedmd.c holds the tuple/dag shorthands, the scheduler
  tables and globals (OpSchedInfo, SchmdUnits, preSched, readyHead, ...), the prologue/epilogue statics and the
  prototypes of the Dag*/Lf*/Sch* functions it calls (dag.c has the dag ones already).
- Source parameter order follows c2sigs; Ghidra shows register order. The first parameter of most functions arrives in
  eax or esi/edi; the draft passes everything as plain arguments.
- SchmdDepIsBreakable / SchmdBreakDep are the AGI folding: an `add/sub/inc/dec/lea/shl` that writes the register of a
  neighbouring memory operand is folded into that operand's displacement/index/scale. The flavour is stored in the low five
  bits of DAGEDGE.f16 (1 add imm, 2 add reg, 3 sub imm, 4 shl imm, 5..10 lea forms, 0xb inc, 0xc dec, 0x10.. the mirror cases of
  the anti-dependence); the reading of the lea/shl forms is the least certain part.
- Unverified: the argument roles of SchmdFindAGI (producer in eax, consumer second), SchmdPseudoCCDef (leaf, end-prev,
  start-prev), the dependence kind passed to DagMakeOrUpdateDep in SchmdBuildFPTrueDep, the exact tuple used as the base
  in the epilogue scan of SchmdAdjustProEpi, and the names of the module globals (addresses in comments where known).

## Per function
| VA | size | ours | status | function |
|---|---|---|---|---|
| 10c5f000 | 1165 | 1152 | diff (aligned 491) | SchmdAdjustProEpi |
| 10c5f490 | 118 | 112 | diff (aligned 26) | SchmdStackDefInFirstBlk |
| 10c5f510 | 397 | 352 | diff (aligned 418) | SchmdRestoreProEpi |
| 10c5f6a0 | 54 | 54 | diff (aligned 35) | SchmdDagLatency |
| 10c5f6e0 | 40 | 32 | diff (aligned 10) | SchmdInstrFuncUnitID |
| 10c5f710 | 175 | 175 | diff (aligned 72) | SchmdGetP6FuncUnit |
| 10c5f7c0 | 164 | 160 | diff (aligned 89) | SchmdComputeDynamicPriority |
| 10c5f870 | 102 | 96 | diff (aligned 44) | SchmdNeedToCheckTrueDep |
| 10c5f8e0 | 78 | 78 | diff (aligned 64) | SchmdAdjustRegTrueDepStall |
| 10c5f930 | 1821 | 1808 | diff (aligned 2059) | SchmdDepIsBreakable |
| 10c60050 | 242 | 240 | diff (aligned 187) | SchmdFindAGI |
| 10c60150 | 129 | 131 | diff (aligned 39) | SchmdBadForFPSch |
| 10c601e0 | 1804 | 1280 | diff (aligned 1860) | SchmdBreakDep |
| 10c608f0 | 79 | 79 | diff (aligned 72) | SchmdAdjustRegOutputDepStall |
| 10c60940 | 129 | 135 | diff (aligned 34) | SchmdPseudoCCDef |
| 10c609d0 | 215 | 215 | diff (aligned 77) | SchmdFindCBranchDep |
| 10c60ab0 | 498 | 480 | diff (aligned 266) | SchmdAdjustDagLatency |
| 10c60cb0 | 100 | 96 | diff (aligned 88) | SchmdBlockTailForPreSched |
| 10c60d20 | 174 | 160 | diff (aligned 76) | SchmdBlockNeedPreSchedule |
| 10c60dd0 | 289 | 304 | diff (aligned 174) | SchmdBuildFPTrueDep |
| 10c60f00 | 181 | 176 | diff (aligned 117) | SchmdShiftOPParenDep |
