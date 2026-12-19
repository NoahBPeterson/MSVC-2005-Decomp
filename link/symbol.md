# symbol.obj (src/link/symbol.cpp)

link.exe external symbol table: EXTERNAL/ST lookup, fuzzy (decorated-name variant) search in libs and the symbol table, the sort comparers, the unique UTF-16 string pool (POOL<4>). 36 functions, 0x495120..0x496d64.

All 36 functions are written and compile; **5 MATCH** (2026-12-13).

## Build

    python3 tools/ltcg.py link.exe src/link/symbol.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | function | status | aligned |
|---|---|---|---|
| 0x495120 | `?PmodOrig@@YGPAUMOD@@PBD@Z` | diff | 37 |
| 0x495200 | `?PmodOrig@EXTERNAL@@QAEPAUMOD@@PAUST@@@Z` | diff | 28 |
| 0x495230 | `?LookupExternSz@ST@@QAEPAUEXTERNAL@@PBDPA_NK@Z` | diff | 199 |
| 0x495300 | `?LookupExternSz@ST@@QAEPAUEXTERNAL@@PBGPA_N@Z` | diff | 20 |
| 0x495340 | `?SearchExternSz@ST@@QAEPAUEXTERNAL@@PBD@Z` | diff | 27 |
| 0x495370 | `?SetDefinedExt@@YGXPAUEXTERNAL@@_NPAUST@@@Z` | diff | 39 |
| 0x495440 | `?AddReferenceExt@@YGXPAUEXTERNAL@@PAUMOD@@@Z` | diff | 39 |
| 0x495500 | `?InitEnmModExt@@YGXPAVENM_MOD_EXT@@PAUEXTERNAL@@@Z` | MATCH |  |
| 0x495530 | `?FNextEnmModExt@@YG_NPAVENM_MOD_EXT@@@Z` | diff | 59 |
| 0x4955d0 | `?SzFromExternal@@YGPBDPAX0@Z` | MATCH |  |
| 0x4955e0 | `?InitExternalSymbolTable@@YGXPAPAUST@@KK@Z` | diff | 57 |
| 0x495660 | `?FreeExternalSymbolTable@@YGXPAPAUST@@@Z` | diff | 103 |
| 0x4956d0 | `?CompareExternalAddr@@YAHPBX0@Z` | diff | 25 |
| 0x495710 | `?CompareExternalModName@@YAHPBX0@Z` | diff | 7 |
| 0x495770 | `?CompareExternalName@@YAHPBX0@Z` | MATCH |  |
| 0x4957c0 | `?RgpexternalSort@@YGPAPAUEXTERNAL@@PAUST@@P6AHPBX1@Z@Z` | diff | 74 |
| 0x4958b0 | `?AllowInserts@ST@@QAEXXZ` | MATCH |  |
| 0x495920 | `?FuzzyCompareInLib@@YAHPBX0@Z` | diff | 14 |
| 0x495970 | `?FuzzyBsearchInLib@@YGXPAULIB@@PBDAAV?$Array@PAD@@AAV?$Array@PBG@@_N@Z` | diff | 203 |
| 0x495b00 | `?FuzzyLinearSearchInLib@@YGXPAULIB@@PBDAAV?$Array@PAD@@AAV?$Array@PBG@@_N4@Z` | diff | 214 |
| 0x495c80 | `?FuzzySearchVariants@@YGPAPADPAVIMAGE@@PBD_NPAH@Z` | diff | 70 |
| 0x495e40 | `?SearchForDuplicateInLibs@@YGXPAVIMAGE@@PBDAAV?$Array@PAD@@AAV?$Array@PBG@@_N4@Z` | diff | 196 |
| 0x495f30 | `?FuzzyCompare@@YAHPBX0@Z` | diff | 63 |
| 0x495f90 | `?FuzzyBsearch@@YGXPAUST@@PBDAAV?$Array@PAD@@AAV?$Array@PBG@@_N4@Z` | diff | 188 |
| 0x496140 | `?SearchForDuplicate@@YGXPAVIMAGE@@PBDAAV?$Array@PAD@@AAV?$Array@PBG@@_N44@Z` | diff | 48 |
| 0x4961b0 | `?FuzzyLookupSz@@YGPADPBGPBDPAVIMAGE@@_N333@Z` | diff | 1002 |
| 0x496570 | `?FuzzyLookupPext@@YGXPAUEXTERNAL@@PAUST@@PAVIMAGE@@_N333@Z` | diff | 90 |
| 0x496800 | `?FuzzyLookup@@YGXPAUST@@PAVIMAGE@@_N222@Z` | diff | 534 |
| 0x4969b0 | `?CheckManagedDllEntry@@YGXPAVIMAGE@@@Z` | diff | 88 |
| 0x496a40 | `?PextWeak@EXTERNAL@@QAEPAU1@XZ` | diff | 45 |
| 0x496a80 | `?szFind@UniqUTF16StringTable@@AAEPBGPBGAAPAPAULSL@@AAV?$Array@PAPAULSL@@@@@Z` | diff | 127 |
| 0x496b30 | `?SzAdd@UniqUTF16StringTable@@QAEPBGPBGPA_N@Z` | diff | 86 |
| 0x496be0 | `?SetSymbolShortName@@YGXQADPBD@Z` | diff | 44 |
| 0x496c10 | `?init@?$POOL@$03@@AAEXXZ` | diff | 124 |
| 0x496c70 | `?uninit@?$POOL@$03@@AAEXXZ` | MATCH |  |
| 0x496cb0 | `?alloc@?$POOL@$03@@QAEPAXI@Z` | diff | 149 |

## Notes

- Several functions use LTCG custom register conventions; callers are stand-ins from the generated roots. Folded constants (ST::this on the stack, pimage in ecx/edx) are listed as `regs:` comments in the source.
- Guessed: which of SearchForDuplicate's three bool parameters maps where; FuzzyLookupSz's `szFile` is the Warning() file argument.
- `g_stSortCtx` (0x4b2ea0) is the name cimplib.cpp uses; lib.cpp calls it Ext_rgHdr. Merge when the headers are unified.
- SetSymbolShortName is an unrolled strncpy in the original; FuzzyLookup compiles 90 insns shorter than the original (inlined helpers missing).
- Array<T> dtor ICF aliases (0x432580) belong to another module and are not counted.
