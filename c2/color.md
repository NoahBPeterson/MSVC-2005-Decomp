# color.obj (src/c2/color.c)

c2.dll's priority-based register colourer: 59 functions, 0x10b0cf40..0x10b1bc67, 60,371 bytes. What the functions
do is in docs/c2/regalloc.md. All 59 are written in original address order and compile; **11 MATCH (1,269 bytes)**.
The other 48 are written from the disassembly to do the same thing but are not byte-identical.

## Build

    python3 tools/ltcg.py c2.dll src/c2/color.c src/c2/color_stubs.c src/c2/bitvect.c --all-internal

(11 MATCH alone; 12 in the full `python3 tools/c2score.py` link after the 2026-12-13 header merge.)

- `--all-internal`: every function gets stand-in callers from the original's cross-references, so LTCG may give it a
  custom register convention. All but four color.obj functions have one in the original (arguments in eax/ebx/edi
  or all on the stack); the four standard ones are ColGetGlobreg, UsedAgainPhysreg, InsertByBenefit, ColGetNewDefList.
- `bitvect.c` in the link: its Sbv* functions then get the original's register conventions (SbvCopy(src=eax,
  dst=ecx), SbvFreeList(esi), ...). Worth 20-200 aligned per function.
- `color_stubs.c`: stand-ins for other modules' functions whose argument registers matter (TyGetIndex takes ax).
  Not color.obj code. Matched NoOverlappingEnregisterableSyms.
- Output of the last run: work/decomp/progress/color.txt.

## Source conventions

- Shared headers (`src/c2/c2.h`): GLOBREG, PREF, DEFLIST, BLKLIST, COMPONENT, the colour globals and the
  color/colormd/globregs prototypes with their observed registers are in `src/c2/regalloc.h`; the BLOCK 0x24..0x5c
  and SYM 0x34..0x5f fields are named in il.h (`CB(b)`, `RS(s)` are plain casts now). Workflow: docs/c2/decomp.md.
- Other modules' functions that LTCG inlined into color.obj are written as `__forceinline static ...Inl` copies:
  SbvCreate, SbvFree(List), SbvSetBit, SbvTestBit, SbvNext (its iterator globals), memallo's freemem (Color inlines
  it three times), TupAlloc (free list by size, then size+4, then getmem). Several variants exist (e.g. SbvSetBit with
  SbvGetOrAddNode inlined or called) because the original differs per call site.
- `ICE(line)` is c2's internal-error check (`Nerrors++; fatal(1, L"...\P2\color.c", line)`); `fatal` is noreturn.
  The line numbers are the original color.c's.
- `#pragma inline_depth(0)` brackets: the original calls every color.obj callee out of line (checked on Color's 20
  callees). inline_depth(0) is on for all functions except Color, ColProcessSplitGlobregs, RewriteSplitGlobregs,
  InsertSplitPoints and CorrectDeadBits, where the default scored better. `__declspec(noinline)` was dropped: it
  forces the standard convention.

## Status (ltcg.py --all-internal; aligned = instruction-level diff, lower is closer)

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10b0cf40 | Color | 1871 | aligned 1270 |
| 10b0d690 | SpillOrDefer | 413 | aligned 10 |
| 10b0d830 | HandleCurrUncolorable | 350 | aligned 85 |
| 10b0d990 | CreateBlockBvs | 239 | aligned 25 |
| 10b0da80 | FoldTooCheapDefs | 1098 | aligned 508 |
| 10b0ded0 | InitialSplitPoints | 5748 | aligned 7270 |
| 10b0f550 | SubsumePseudos | 1763 | aligned 1012 |
| 10b0fc40 | GlobregDeemedDead | 353 | aligned 178 |
| 10b0fdb0 | SubsumeGlobregs | 1646 | aligned 1443 |
| 10b10420 | Spillcosts | 4411 | aligned 5176 |
| 10b11560 | SpillObvious | 513 | aligned 259 |
| 10b11770 | OrderGlobregs | 501 | aligned 340 |
| 10b11970 | InsertInList | 123 | MATCH |
| 10b119f0 | InsertByBenefit | 210 | aligned 72 |
| 10b11ad0 | RemoveSplitGlobregs | 68 | MATCH |
| 10b11b20 | ColProcessSplitGlobregs | 1025 | aligned 667 |
| 10b11f30 | CreateGenAndKill | 916 | aligned 1238 |
| 10b122d0 | ComputeNewLiveness | 421 | MATCH |
| 10b12480 | NewLiveRanges | 1304 | aligned 164 |
| 10b129a0 | FlagSplitAppears | 882 | aligned 537 |
| 10b12d20 | RewriteSplitGlobregs | 1723 | aligned 1388 |
| 10b133e0 | InsertNewGlobregs | 123 | aligned 20 |
| 10b13460 | InsertSplitPoints | 5890 | aligned 3493 |
| 10b14b70 | ChoosePhysReg | 1808 | aligned 968 |
| 10b15280 | FlagAsNotReallyLastUseEasy | 80 | MATCH |
| 10b152d0 | FlagAsNotReallyLastUseHard | 416 | aligned 168 |
| 10b15470 | UpdateAffectedGlobregs | 2258 | aligned 2098 |
| 10b15d50 | InsertAdditionalSplits | 1551 | aligned 1362 |
| 10b16360 | BlockSplits | 947 | aligned 448 |
| 10b16720 | InsertAdditionalSplitsOne | 1191 | aligned 963 |
| 10b16bd0 | BlockSplitsOne | 1613 | aligned 1206 |
| 10b17220 | Spill | 1728 | aligned 1083 |
| 10b178e0 | RewriteAsReal | 733 | aligned 462 |
| 10b17bc0 | SpillPseudo | 2576 | aligned 2570 |
| 10b185d0 | ColMakeSplitPoint | 299 | aligned 100 |
| 10b18700 | ColMakeSplitPointOne | 136 | aligned 44 |
| 10b18790 | ColRemoveGlobregFromHashTable | 211 | MATCH |
| 10b18870 | ColGetGlobreg | 55 | MATCH |
| 10b188b0 | CorrectDeadBits | 1783 | aligned 481 |
| 10b18fb0 | UsedAgain | 35 | MATCH |
| 10b18fe0 | UsedAgainPhysreg | 74 | aligned 38 |
| 10b19030 | ProcessFoldableDefs | 417 | aligned 298 |
| 10b191e0 | ComputeFoldLegalityAndWorth | 1014 | aligned 491 |
| 10b195e0 | DoFoldDef | 2034 | aligned 1349 |
| 10b19de0 | BetterToDefer | 239 | aligned 93 |
| 10b19ed0 | FoldAwaySplitGlobreg | 264 | aligned 108 |
| 10b19fe0 | ComponentKilled | 408 | aligned 247 |
| 10b1a180 | TryToRecalc | 4137 | aligned 4094 |
| 10b1b1b0 | CanRecalc | 126 | aligned 10 |
| 10b1b230 | UsesNonGlobregRegs | 39 | MATCH |
| 10b1b260 | ColGetNewDefList | 29 | MATCH |
| 10b1b280 | ForceNoAirlocks | 300 | aligned 147 |
| 10b1b3b0 | ForceSingleBlockLives | 119 | aligned 15 |
| 10b1b430 | RestrictToReg | 287 | aligned 80 |
| 10b1b550 | IsFoldWorthIt | 269 | aligned 231 |
| 10b1b660 | HoistOutOfLoop | 699 | aligned 289 |
| 10b1b920 | CanColorPseudoreg | 609 | aligned 210 |
| 10b1bb90 | NoOverlappingEnregisterableSyms | 73 | MATCH |
| 10b1bbe0 | ColCheckForOneInstrLife | 135 | MATCH |

## What blocks matches

1. **Other modules' calling conventions.** Callees in colormd (Cmd*), tuple (Tup*), type, lower take custom registers
   in the original (CmdSetConstraints g in esi, CmdIsLegalFold eax/edx/esi, TupFindMemRef ecx/edx/stack, TupAlloc
   kind in bl, TyGetIndex ax). Declared extern they get standard fastcall, which moves register choice around every
   call. InsertNewGlobregs (one extra `mov ecx,esi`), HandleCurrUncolorable, OrderGlobregs, GlobregDeemedDead,
   ColMakeSplitPoint(One) are held by this. Fix: decompile those modules, or add stand-ins to color_stubs.c.
2. **Our LTCG picks different conventions for some color functions** than the original (FoldAwaySplitGlobreg,
   IsFoldWorthIt get registers where the original uses the stack; ColMakeSplitPointOne's `at` in ebx). Scores also
   move with the stand-in callers: InitialSplitPoints, Spillcosts, ChoosePhysReg, TryToRecalc, InsertNewGlobregs
   were 10-30% lower under the older hand-written probe callers.
3. **Unexplained frames.** The original has `and esp,-8` aligned frames in RewriteAsReal, DoFoldDef,
   ProcessFoldableDefs, FlagSplitAppears, ForceNoAirlocks, UpdateAffectedGlobregs (no 8-byte local found), and unused
   `push ecx` / `sub esp,8` slots in CreateBlockBvs, ForceSingleBlockLives, RestrictToReg.
4. **Tail merging.** Our compiler merges identical exits the original keeps apart (CanRecalc, aligned 10;
   RewriteAsReal's enter-load / exit-save branches).
5. **Large functions** (InitialSplitPoints, Spillcosts, TryToRecalc, InsertSplitPoints, SpillPseudo, Color): control
   flow and calls line up, register allocation does not. InitialSplitPoints and SubsumePseudos were restructured from
   badly tangled Ghidra output, so their block order is ours.

## Types found wrong or new (for the shared headers)

- BLOCK+0x40/+0x44/+0x54 are SBV* (registers live in/out, taken), not words; +0x24..+0x3c are split-batch masks and
  per-pass scratch (region number, list link, seen mark); +0x48/+0x4c/+0x50 SBV* live-in/out/present.
- SYM+0x34 points at the variable's index, +0x38 canonical SYM, +0x58/+0x5c temp's using instruction and leaf.
- LEAFHDR+0x10 (stack_bias) carries a globreg id / partner leaf during colouring; INSTRHDR.seqno low bits are flags.
- NeedNewLives, ByteAbleRegs, UnByteAbleRegs are SBV*. bitvect.h's Sbv argument order is (source, destination).
- LOOP+0x24 exit list, +0x38 SBV of referenced variables.

## Levers that worked here

Declaration order of locals (ColCheckForOneInstrLife MATCH); the list pointer initialised in the `for` header
(UsedAgain MATCH); one shared exit with if/else-if chains (SpillOrDefer 49 to 10, RestrictToReg 132 to 80);
union-find branch order (NewLiveRanges 380 to 164); a stand-in for an other-module callee (NoOverlapping... MATCH);
nested `if` instead of a second early return (CanRecalc 20 to 10); `x == 0 ? a : b` operand order.
