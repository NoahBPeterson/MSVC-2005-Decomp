# stack.obj (c2.dll 14.00.50727.762) -> src/c2/stack.c

First draft of the stack frame layout module (0x10be8640..0x10bed243, 45 functions, 19,176 bytes). All 45 are written and compile; 5 MATCH in the standalone link.

## Build

    python3 tools/ltcg.py c2.dll src/c2/stack.c src/c2/bitvect.c --all-internal

## Notes

- No shared header was edited: types (OVERLAY, COLOR, TEMPLIST), SYM/BLOCK/FUNC field overlays, globals and prototypes are in the "local declarations" block at the top of stack.c, each tagged with its header. StkGetOverlayedSyms/SYMLIST already exist in c2.h.
- The module inlines bit-vector ops heavily; they are written as Sbv* calls, so instruction counts of ComputeLocalLiveness, ComputeLiveOnDef and ColorStackElements are far from the original (the SBV helpers are inlined there).
- Ghidra loses register arguments; roles of BLOCK +0x24..+0x3c (use/def/kill/liveIn/liveOut/defIn/defOut) were read from the disassembly of ComputeLiveOnDef's head and inferred elsewhere.
- Approximate bodies: ComputeLocalLiveness (entry-block seeding), ComputeLiveOnDef, StkAllocateLocals (PGO counter syms), WorthitEbpAdj / StkColorWeightForEBPAdj (the position register in ebx is reconstructed as a running offset), AllocatePreviousLocals, GetEnCFile (the SEH scope is dropped).
- allotemp is declared (size, align) as the disassembly shows; ehexcept.c declares it with one argument, so c2score may report a SIGNATURE CLASH until headers are merged.
- WvmFreeLocal and unalloc are the same bytes (folded); both are written.
- ColorStackElements: the third argument is the element count passed to SbvSetAll (15.00 names it tagBV*).

## Functions

| VA | size | function | status |
|---|---|---|---|
| 10be8640 | 566 | StkStackAlloc | diff (424 aligned 660) |
| 10be8880 | 94 | StkAllocateSecurityCookie | diff (64 aligned 25) |
| 10be88e0 | 480 | StkAllocateLocals | diff (381 aligned 250) |
| 10be8ac0 | 183 | StkAllocateInstrLocals | diff (239 aligned 195) |
| 10be8b80 | 651 | StackPacking | diff (511 aligned 457) |
| 10be8e10 | 219 | Init | diff (56 aligned 29) |
| 10be8ef0 | 29 | WvmFreeLocal | MATCH |
| 10be8ef0 | 29 | unalloc | MATCH |
| 10be8f10 | 635 | CollectStackElements | diff (579 aligned 498) |
| 10be9190 | 245 | AddStackElement | diff (243 aligned 273) |
| 10be9290 | 56 | InsertStackElements | MATCH |
| 10be92d0 | 179 | EnumerateStackElements | diff (149 aligned 171) |
| 10be9390 | 2876 | ComputeLocalLiveness | diff (2484 aligned 2797) |
| 10be9ed0 | 4123 | ComputeLiveOnDef | diff (3856 aligned 3959) |
| 10beaef0 | 2107 | ColorStackElements | diff (1660 aligned 1967) |
| 10beb730 | 37 | StkGSBufferLevel | diff (11 aligned 18) |
| 10beb760 | 970 | colorElemental | diff (772 aligned 792) |
| 10bebb30 | 120 | StkColorCmp | diff (102 aligned 118) |
| 10bebbb0 | 307 | QSortColors | diff (438 aligned 404) |
| 10bebcf0 | 80 | SwapColors | diff (91 aligned 35) |
| 10bebd40 | 261 | TryEbpAdjust | diff (190 aligned 83) |
| 10bebe50 | 86 | EbpAdjIsLegal | MATCH |
| 10bebeb0 | 613 | WorthitEbpAdj | diff (363 aligned 458) |
| 10bec120 | 247 | StkColorWeightForEBPAdj | diff (206 aligned 186) |
| 10bec220 | 335 | FixOffsetsForEbpAdj | diff (286 aligned 186) |
| 10bec370 | 65 | StkEbpAdjustFixOffset | diff (50 aligned 52) |
| 10bec3c0 | 309 | StkInsertDummyColor | diff (206 aligned 218) |
| 10bec500 | 229 | StkCheckIfDummyColorNeeded | diff (192 aligned 181) |
| 10bec5f0 | 95 | StkGetOverlayedSyms | diff (65 aligned 46) |
| 10bec650 | 39 | StkIsOverlayedWithAddrTakenSyms | diff (12 aligned 4) |
| 10bec680 | 411 | StkGenPseudoStackSyms | diff (382 aligned 272) |
| 10bec820 | 225 | GetEnCFile | diff (180 aligned 159) |
| 10bec910 | 77 | GetEnCFileName | diff (43 aligned 29) |
| 10bec960 | 107 | AllocatePad | diff (66 aligned 113) |
| 10bec9d0 | 191 | CalculatePadSize | diff (109 aligned 239) |
| 10beca90 | 440 | AllocatePreviousLocals | diff (328 aligned 297) |
| 10becc50 | 197 | StkInitAllocation | diff (163 aligned 160) |
| 10becd20 | 180 | initSymbolForCleanStackAlloc | diff (146 aligned 49) |
| 10becde0 | 111 | StkAllocateTemp | diff (81 aligned 56) |
| 10bece50 | 36 | StkAddEncTemp | MATCH |
| 10bece80 | 222 | StkAllocateAutomatic | diff (175 aligned 167) |
| 10becf60 | 73 | AllocateAutomatics | diff (37 aligned 5) |
| 10becfb0 | 233 | StkBuildFreshStack | diff (150 aligned 136) |
| 10bed0a0 | 244 | StkSetStackAlignment | diff (181 aligned 113) |
| 10bed1a0 | 164 | StkUpdateOverlayOffsets | diff (144 aligned 140) |
