# safeseh.obj (src/link/safeseh.cpp)

link.exe's /SAFESEH support for x86: objects' `.sxdata` sections and handler symbols are collected into two global
arrays (SXDataRecord = contribution + offset, SXPextRecord = module + symbol), made unique and sorted, then
`___safe_se_handler_table` / `___safe_se_handler_count` are defined, `.rdata$sxdata` is allocated and the handler rvas are
written into it (IMAGE::WriteSXdata). The Array / IncrHeapArray template instances for both record types live here.
0x488530-0x4896ff. First draft (2026-12-13): all 18 functions written and compile; **1 of 18 MATCH** (SXDataGTCmpPcon)
built alone.

## Build

    python3 tools/ltcg.py link.exe src/link/safeseh.cpp --all-internal --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

Declarations are in the "local declarations" block at the top of the .cpp: SXDataRecord / SXPextRecord, partial MOD / CON /
EXTERNAL / LIB / ST, Array / IncrHeapArray (with this module's member bodies, explicitly instantiated at the end),
class IMAGE (LTCG_ROOTS for the private WriteSXdata; every other field is read through FLD()), and the globals.

## Functions

| va | function | status |
|---|---|---|
| 0x488530 | ProcessSXdataSection | diff (100 vs 116 insns; pcontrib in edx, MOD folded away) |
| 0x488670 | AddSafeSEH(MOD*, EXTERNAL*) | diff (custom: Array<SXPextRecord> `this` folded into the global) |
| 0x4886c0 | AddSafeSEH(CON*, ulong, ushort) | diff |
| 0x488740 | CheckModSEH | diff (81 vs 82 insns) |
| 0x488880 | DefineSEHSymbols | diff (79 vs 79 insns; the lookups are PelementLookup_HT with the name in ebx) |
| 0x488980 | InitSEHImage | diff (260 vs 186 insns when built alone; NewLinkerExt is a static helper standing for the duplicated block) |
| 0x488d70 | SXDataGTCmpPcon | MATCH |
| 0x488da0 | SXDataLTCmpRva | diff |
| 0x488dd0 | MakeUniqueSXdata | diff (105 vs 107 insns) |
| 0x488f20 | UpdateSXdata | diff (233 vs 248 insns) |
| 0x489270 | UpdateSEHSymbols | diff (32 vs 32 insns) |
| 0x4892f0 | IMAGE::WriteSXdata | diff (custom: this in eax) |
| 0x489420 / 0x489450 | Array<SXDataRecord>::clear / Array<SXPextRecord>::clear | diff (the originals touch the globals: `this` folded) |
| 0x489480 / 0x489570 | Array<...>::setSize | diff |
| 0x489650 / 0x4896e0 | IncrHeapArray<...>::setSize | diff (custom: this in esi, count in ebx / stack) |

## Notes

- Globals not in the PDB's data list: g_rgsxdata 0x4b2e64 (rg, c, cAlloc), g_rgsxpext 0x4b2e70, g_pextSEHTable 0x4b2b18,
  g_pextSEHCount 0x4b2b14, g_fSEHRequired 0x4b2b66. The Array<> members use the globals directly in the original
  (LTCG folded the constant `this`), so their `sigs` "std" is a false positive: they match once the arrays are
  referenced through `this` and callers pass the globals (stand-in callers).
- Constants used by every caller are folded in the originals: IMAGE offsets of the swap-in pointers in
  InitSEHImage/DefineSEHSymbols (names in ebx), the bool of ForceDoPass2PMOD.
- IMAGE offsets: 0x3a0 SXDataRecord array (previous link), 0x3ac SXPextRecord array, 0x3b8 module defining the load config,
  0x3bc the `.rdata$sxdata` contribution, 0x3c3 the image gets a handler table, 0x168 /SAFESEH given.
