# interf.obj (c2.dll 0x10b71c90..0x10b85e10): status

Interference and aliasing: points-at sets (PAS), address-taken and reaching-definition analysis, setjmp / `__asm` /
EH aliasing, call side effects, and the alias queries the optimizer and register allocator ask (ItfPartialInterf,
Itf*InRange, ...). 137 functions, 81,371 bytes.

**All 137 written and compiling; 30 MATCH (3,312 bytes)** in the merged c2score link (2026-12-13).

## Files

- `interf.c`: every function in address order, each with its VA and register convention.
- `interf.h`: module-private types and `__forceinline` helpers (the `*Inl` copies of other modules' functions that
  LTCG inlined into interf.obj). Types other modules use (PASNODE, PASMAPENT, the interf data, all 137 prototypes)
  are in opt.h's interf block.
- `interf_stubs.c`: stand-ins for other modules (StkGetOverlayedSyms, HshPasBvPairs, ...) so LTCG passes their
  arguments the way the original does. Not interf.obj code.
- `probe_interf.c`: stand-in callers for constants LTCG folded into interf functions (GetDerefSym off = -1,
  AddPasToPas heap = 0).
- Scratch: `work/decomp/interf_parts/` holds the eight part sources (pa.c .. ph.c), their notes (pa.md .. ph.md),
  `merge.py` (rebuilds the four files above from the parts) and per-part build outputs.

## Build

    python3 tools/c2score.py                        # whole merged link; interf row
    python3 tools/c2score.py --disasm ItfPasInterf  # one function side by side
    python3 tools/ltcg.py c2.dll src/c2/interf.c src/c2/interf_stubs.c src/c2/probe_interf.c src/c2/bitvect.c src/c2/misc.c --all-internal

## Conventions worth knowing (decided while matching)

- `Itf*InRange(from, to, x)`: range first, then the leaf / instruction (15.00 order). globlopt.c, tuple.c and
  mdmisc.c callers must use this order.
- `ItfPartialInterfSymLeaf(SYM* sym, TUPLE* leaf)` (15.00 order; sym in ecx, leaf in eax).
- `ItfNewPASAux(valnum, off, size, realPas, pas, oldValnum)`; PASMAPENT is `{pas, valnum, size, offset}`.
- Two different pair records: PASBVPAIR `{next, FBV* bv, pas, fc}` (16 bytes, MapPointsAtSets) and ITFBVPAIR
  `{pas, bv, next}` (12 bytes, ItfAddBvToPasBvPairs / ItfFreePasBvPairs, list HshPasBvPairs).
- Parameters LTCG dropped (unused in both): ComputePointsAtSets 1-2, MapPointsAtSets 2-3, BuildPASLists 2-3,
  GetFuncSetjmpInterf 5, AddSetjmpPointsAtSets 3, ItfBuildCallInterf's SYM*, one int of ProcessEhAliasing
  (guessed as the 3rd), AllocateSymAliasInfoStructs' only parameter.
- Several functions are bracketed `NOINL ... INL` (`#pragma inline_depth(0)`) because the original kept their
  callees out of line (ComputeAddressTaken, part c and d functions).

## Main blockers (shared with other modules, docs/c2/decomp.md)

- **Search-loop `xor eax,eax` placement**: the Itf*InRange family is 4-5 bytes off for this alone.
- **`push ecx` / `and esp,-8` frames**: ItfRepairScopes, MergeAliasedSyms, CreateRestrictUserVarDef,
  ItfGenAggregatePasIndex and ItfAddRestrictUserVarDerefSideEffectBarrier have a padding slot or aligned frame we don't get;
  GetSetjmpLiveness gets one the original lacks.
- **Conventions LTCG picks from our callers**: ItfManagedParseObjectField (t ecx in the original, eax here),
  ItfCSEClearSymValueInfo (ret 4 vs our three stack arguments), ItfCSEGetOpCodeArg2Val (ret 8 vs 0xc),
  SetAsynchronousEhPas, SetDerefSymBits, ItfSymsTotalInterf, ItfInterferenceOffset, ItfChangePasSymEquivBase.
  These settle only when the calling modules exist; ItfFreePasBvPairs' folded argument needs hash.obj.
- **Register allocation in the large functions** (ComputeAddressTaken keeps f in ebp and 1 in ebx; EnumerateDefinitions
  keeps 0 in edx), and which callees get inlined in AllocateSymAliasInfoStructs.
- **Case bodies of a switch come out in reverse source order**; ProcessAsmAliasing matched only after writing its dst
  loop as a switch.
- The large functions (ComputeAddressTaken, ComputeReachingDefs, GetFuncSetjmpInterf, part c's
  ComputeReachesAndAliases, part g's ItfSummarizeFuncInterf) are faithful first passes, not tuned.

## Per-function status (c2score, merged link)

| VA | function | bytes | status |
|---|---|---|---|
| 10b71c90 | ItfGetRealIndex | 25 | MATCH |
| 10b71cb0 | ItfChangeToRealIndex | 100 | diff 24, aligned 56 |
| 10b71d20 | ItfNewValuePas | 64 | diff 36, aligned 52 |
| 10b71d60 | ItfUpdatePasIndex | 61 | diff 37, aligned 58 |
| 10b71da0 | ItfRemoveSymFromPasIndex | 197 | diff 142, aligned 73 |
| 10b71e70 | ItfSimplePasIndex | 107 | diff 79, aligned 47 |
| 10b71ee0 | ItfPartialInterfSymLeaf | 148 | diff 58, aligned 67 |
| 10b71f80 | ItfPartialInterf | 536 | diff 351, aligned 446 |
| 10b721a0 | ItfTotalInterf | 157 | diff 133, aligned 59 |
| 10b72240 | ItfKilledInRange | 213 | diff 209, aligned 232 |
| 10b72320 | ItfMovableInRange | 208 | diff 195, aligned 81 |
| 10b723f0 | ItfUseOrDefInRange | 107 | diff 5, aligned 4 |
| 10b72460 | ItfUseInRange | 69 | diff 4, aligned 4 |
| 10b724b0 | ItfDefInRange | 69 | diff 4, aligned 4 |
| 10b72500 | ItfSymsPartialInterf | 172 | diff 148, aligned 176 |
| 10b725b0 | ItfSymsTotalInterf | 168 | diff 158, aligned 128 |
| 10b72660 | ItfIsMemberOfPas | 304 | MATCH |
| 10b72790 | ItfIsOnlyStackSymPas | 132 | MATCH |
| 10b72820 | ItfChangePasSymEquivBase | 270 | diff 59, aligned 89 |
| 10b72930 | ItfStackLocIsMemberOfPas | 85 | MATCH |
| 10b72990 | ItfPasInterf | 428 | diff 359, aligned 201 |
| 10b72b40 | ItfInterferenceOffset | 79 | diff 10, aligned 24 |
| 10b72b90 | ItfPasInterferenceOffset | 96 | diff 72, aligned 25 |
| 10b72bf0 | ItfNewPAS | 83 | diff 46, aligned 67 |
| 10b72c50 | ItfNewPASAux | 1454 | diff 1022, aligned 1281 |
| 10b73200 | IndirCompleteOverlap | 430 | diff 38, aligned 52 |
| 10b733b0 | ItfWPASetPasIndexTupList | 121 | MATCH |
| 10b73430 | ItfBuildInterference | 2030 | diff 1144, aligned 594 |
| 10b73c20 | ComputeAddressTaken | 1778 | diff 1426, aligned 1420 |
| 10b74320 | ItfRepairScopes | 438 | diff 354, aligned 189 |
| 10b744e0 | ItfRepairOneScope | 345 | diff 213, aligned 55 |
| 10b74640 | AllocateSymAliasInfoStructs | 1797 | diff 1212, aligned 392 |
| 10b74d50 | EnumerateDefinitions | 230 | diff 111, aligned 68 |
| 10b74e40 | ComputeReachingDefs | 1617 | diff 627, aligned 252 |
| 10b754a0 | ComputeReachesAndAliases | 10085 | diff 7828, aligned 8235 |
| 10b77c10 | ItfRemoveScopes | 581 | diff 420, aligned 258 |
| 10b77e60 | ItfProcessFunclet | 461 | diff 389, aligned 300 |
| 10b78030 | ItfProcessInitializerList | 85 | MATCH |
| 10b78090 | ItfGetDummyDefNo | 92 | MATCH |
| 10b780f0 | SetWorstPasForTrackingDef | 211 | MATCH |
| 10b781d0 | ItfSimulateAssignEffect | 168 | MATCH |
| 10b78280 | IndirPas | 233 | diff 159, aligned 79 |
| 10b78370 | ItfMarkParamDeref | 110 | MATCH |
| 10b783e0 | IndirPasAux | 507 | diff 417, aligned 337 |
| 10b785e0 | GetDerefIndex | 768 | diff 705, aligned 532 |
| 10b788e0 | ComputeArrayIndexValue | 330 | diff 284, aligned 416 |
| 10b78a30 | GetDerefSym | 102 | diff 65, aligned 15 |
| 10b78aa0 | NewDerefSym | 132 | diff 8, aligned 20 |
| 10b78b30 | GetSymsAliased | 365 | diff 316, aligned 168 |
| 10b78ca0 | GetUserVarsAux | 284 | diff 285, aligned 119 |
| 10b78dc0 | GetCopy | 59 | MATCH |
| 10b78e00 | ProcessOprGoingGlobal | 436 | diff 374, aligned 123 |
| 10b78fc0 | ProcessOprBeingTracked | 69 | diff 67, aligned 27 |
| 10b79010 | ProcessOprBeingTrackedAux | 480 | diff 417, aligned 146 |
| 10b791f0 | SymReachingDefs | 239 | diff 2, aligned 4 |
| 10b792e0 | ItfSameValue | 167 | diff 3, aligned 7 |
| 10b79390 | AddToPas | 55 | MATCH |
| 10b793d0 | AddPasToPas | 78 | diff 8, aligned 8 |
| 10b79420 | ComputeDefAliasesClosure | 716 | diff 604, aligned 456 |
| 10b796f0 | RemoveAddressTrackableLocals | 65 | MATCH |
| 10b79740 | ComputePointsAtSets | 4504 | diff 3207, aligned 5261 |
| 10b7a8e0 | ComputeSymPointsAtSets | 1190 | diff 940, aligned 1149 |
| 10b7ad90 | ComputeAliasedSymPointsAtSets | 1155 | diff 505, aligned 201 |
| 10b7b220 | MapPointsAtSets | 5343 | diff 3963, aligned 7067 |
| 10b7c700 | ItfGetInitValues | 250 | diff 159, aligned 108 |
| 10b7c800 | ItfInsertInitValueRec | 98 | diff 57, aligned 46 |
| 10b7c870 | ItfRenameInParamPasTable | 199 | diff 84, aligned 35 |
| 10b7c940 | ItfIndirPasIsPtr | 42 | MATCH |
| 10b7c970 | ItfIndirPasIsFP | 42 | MATCH |
| 10b7c9a0 | BuildPasTypeTables | 291 | diff 76, aligned 46 |
| 10b7cad0 | GetShapeAndOffset | 1020 | diff 953, aligned 1227 |
| 10b7ced0 | EnumerateLocalSyms | 430 | diff 303, aligned 374 |
| 10b7d080 | SetjmpGenAndKill | 1518 | diff 1116, aligned 1034 |
| 10b7d670 | GetSetjmpLiveness | 1032 | diff 708, aligned 757 |
| 10b7da80 | GetFuncSetjmpInterf | 2481 | diff 1561, aligned 1898 |
| 10b7e440 | AddSetjmpPointsAtSets | 720 | diff 434, aligned 218 |
| 10b7e710 | ProcessAsmReferencedBySym | 505 | diff 398, aligned 336 |
| 10b7e910 | ProcessAsmAliasing | 224 | MATCH |
| 10b7e9f0 | ProcessEhAliasing | 607 | diff 580, aligned 418 |
| 10b7ec50 | ItfSymIsInScopes | 49 | MATCH |
| 10b7ec90 | FlagNakedAsmParams | 104 | MATCH |
| 10b7ed00 | BuildTupleListPointsAtSets | 532 | diff 134, aligned 21 |
| 10b7ef20 | AdjustAsmInfoForCall | 396 | diff 242, aligned 87 |
| 10b7f0b0 | SetAsynchronousEhPas | 169 | MATCH |
| 10b7f160 | BuildPASLists | 445 | diff 321, aligned 57 |
| 10b7f320 | SetDerefSymBits | 191 | diff 70, aligned 61 |
| 10b7f3e0 | MergeAliasedSyms | 154 | diff 11, aligned 15 |
| 10b7f480 | ItfAddPasForTmpVar | 328 | diff 213, aligned 167 |
| 10b7f5d0 | ItfSummarizeFuncInterf | 6224 | diff 5775, aligned 7159 |
| 10b80e20 | ItfCheckForDeadStorable | 386 | diff 2, aligned 6 |
| 10b80fb0 | ItfFuncInterf2 | 5991 | diff 5200, aligned 6947 |
| 10b82720 | ItfFinalCleanup | 130 | MATCH |
| 10b827b0 | ItfFlagParamsGoingGlobal | 2013 | diff 1465, aligned 1164 |
| 10b82f90 | ItfBuildNoAliasCallInterf | 152 | diff 151, aligned 30 |
| 10b83030 | ItfBuildCallInterf | 2218 | diff 1929, aligned 1346 |
| 10b838e0 | ItfBuildOneSideCallInterf | 843 | diff 710, aligned 255 |
| 10b83c30 | ItfAppendPasFromSsrTree | 231 | MATCH |
| 10b83d20 | ItfCheckForMBarg | 79 | diff 70, aligned 9 |
| 10b83d70 | ItfInlineAssumptions | 228 | diff 63, aligned 98 |
| 10b83e60 | ItfOutlineAssumptions | 252 | diff 119, aligned 89 |
| 10b83f60 | ItfManagedStoreObjectFieldOffset | 75 | diff 53, aligned 34 |
| 10b83fb0 | ItfManagedParseObjectField | 117 | diff 120, aligned 83 |
| 10b84030 | ItfManagedAddObjectFieldOffset | 89 | MATCH |
| 10b84090 | ItfManagedGetObjectFieldOffset | 82 | diff 7, aligned 8 |
| 10b840f0 | IsUsedUnaliasedGlobal | 38 | MATCH |
| 10b84120 | CreateDummyGlobalRef | 206 | diff 127, aligned 73 |
| 10b841f0 | CreateDummyGlobalDef | 204 | diff 181, aligned 132 |
| 10b842c0 | InsertGlobalDummyDefs | 516 | diff 369, aligned 365 |
| 10b844d0 | IsKnownRestrictUserVar | 38 | MATCH |
| 10b84500 | CreateRestrictUserVarDef | 143 | diff 127, aligned 58 |
| 10b84590 | InsertRestrictUserVarEntryDefs | 67 | diff 17, aligned 9 |
| 10b845e0 | ItfAddRestrictUserVarDerefSideEffect | 502 | diff 437, aligned 467 |
| 10b847e0 | ItfAddRestrictUserVarDerefSideEffectBarrier | 80 | diff 51, aligned 18 |
| 10b84830 | ItfCSERefineInfo | 573 | diff 459, aligned 250 |
| 10b84a70 | ItfCSEGetInstrVal | 189 | diff 26, aligned 18 |
| 10b84b30 | ItfCSEGetLeafVal | 140 | diff 122, aligned 40 |
| 10b84bc0 | ItfCSEGetOpCodeArg1Val | 115 | MATCH |
| 10b84c40 | ItfCSEGetOpCodeArg2Val | 159 | diff 50, aligned 25 |
| 10b84ce0 | ItfCSEGetConstVal | 124 | MATCH |
| 10b84d60 | ItfCSEGetDataAddrVal | 124 | MATCH |
| 10b84de0 | ItfCSEGetCodeAddrVal | 94 | MATCH |
| 10b84e40 | ItfCSEGetIndirVal | 118 | MATCH |
| 10b84ec0 | ItfCSEGetSymVal | 70 | diff 10, aligned 4 |
| 10b84f10 | ItfCSEClearInfo | 223 | diff 159, aligned 126 |
| 10b84ff0 | ItfCSEClearSymValueInfo | 120 | diff 116, aligned 80 |
| 10b85070 | ItfCSEConstDiff | 365 | diff 341, aligned 412 |
| 10b851e0 | ItfCSERememberEqIndir | 457 | diff 290, aligned 279 |
| 10b853b0 | ItfCSERewriteInterf | 296 | diff 163, aligned 198 |
| 10b854e0 | ItfCSEAddSymValued | 69 | MATCH |
| 10b85530 | ItfAddBvToPasBvPairs | 140 | diff 116, aligned 124 |
| 10b855c0 | ItfFreePasBvPairs | 68 | diff 17, aligned 34 |
| 10b85610 | ItfGenAggregatePasIndex | 274 | diff 90, aligned 93 |
| 10b85730 | ItfMergeLeafPasIndices | 626 | diff 11, aligned 47 |
| 10b859b0 | ItfConstructAggregatePasSets | 400 | diff 278, aligned 180 |
| 10b85b40 | ItfComputeConservativeAggregatePasIndices | 588 | diff 363, aligned 360 |
| 10b85d90 | ItfCheckConservAggregatePasIndex | 61 | diff 5, aligned 4 |
| 10b85dd0 | ItfSetSymNum | 59 | diff 12, aligned 6 |
