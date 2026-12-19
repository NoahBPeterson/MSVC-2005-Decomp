# lbropt.obj (src/link/lbropt.cpp)

The IA64 long-branch optimizer: LayoutCode, CollectLongBranchRecord/CollectLongBranch, EliminateLongBranch,
CountUniqueTargets, GenerateLBR, GenerateOptimizedLBR, plus its Array<LongBranch*> and Map<ulong,uint,RvaTargetHashClass>
instances and the 14 folded Map::swap aliases. 0x45e460..0x45fb2f.
**All 34 function rows written and compiling; 15 MATCH** (first draft, 2026-12-13).

## Build

    python3 tools/ltcg.py link.exe src/link/lbropt.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of lbropt.cpp (not merged into
link.h: several agents work at once). Offsets are written with an `AT(off, T, name)` union-member macro.

## Functions

| VA | bytes | symbol | status | notes |
|---|---|---|---|---|
| 0x0045e460 | 13 | `?FRvaSourceCmp@@YAHPBX0@Z` | MATCH |  |
| 0x0045e470 | 428 | `?CollectLongBranchRecord@@YGXPAUCON@@EPAU_IMAGE_RELOCATION@@HPBDK@Z` | 321 diff, aligned 190 (ours 368 bytes, 161 vs 150 insns) |  |
| 0x0045e620 | 540 | `?LayoutCode@@YGKPAVIMAGE@@KKPAK1@Z` | 523 diff, aligned 623 (ours 540 bytes, 173 vs 172 insns) |  |
| 0x0045e840 | 944 | `?CollectLongBranch@@YGXPAVIMAGE@@KK@Z` | 652 diff, aligned 835 (ours 928 bytes, 310 vs 310 insns) |  |
| 0x0045ebf0 | 273 | `?EliminateLongBranch@@YGKKK@Z` | 189 diff, aligned 242 (ours 294 bytes, 82 vs 88 insns) |  |
| 0x0045ed10 | 240 | `?CountUniqueTargets@@YGKKKPAKKKK@Z` | 200 diff, aligned 137 (ours 240 bytes, 79 vs 81 insns) |  |
| 0x0045ee00 | 1037 | `?GenerateLBR@@YGXPAVIMAGE@@KK@Z` | 906 diff, aligned 1010 (ours 992 bytes, 317 vs 321 insns) |  |
| 0x0045f210 | 344 | `?GenerateOptimizedLBR@@YGXPAVIMAGE@@@Z` | 227 diff, aligned 287 (ours 288 bytes, 97 vs 84 insns) |  |
| 0x0045f370 | 71 | `?append@?$Array@ULongBranch@@@@QAEHABULongBranch@@@Z` | 50 diff, aligned 59 (ours 64 bytes, 20 vs 30 insns) |  |
| 0x0045f3f0 | 71 | `?append@?$Array@ULongBranchTarget@@@@QAEHABULongBranchTarget@@@Z` | 50 diff, aligned 59 (ours 64 bytes, 20 vs 30 insns) |  |
| 0x0045f440 | 46 | `?clear@?$Array@ULongBranchTarget@@@@QAEXXZ` | 13 diff, aligned 42 (ours 46 bytes, 15 vs 27 insns) |  |
| 0x0045f3c0 | 46 | `?clear@?$Array@ULongBranch@@@@QAEXXZ` | 13 diff, aligned 42 (ours 46 bytes, 15 vs 27 insns) |  |
| 0x0045f470 | 239 | `?setSize@?$Array@ULongBranchRecord@@@@QAEHI@Z` | 191 diff, aligned 307 (ours 252 bytes, 77 vs 90 insns) |  |
| 0x0045f630 | 196 | `?setSize@?$Array@ULongBranchTarget@@@@QAEHI@Z` | 123 diff, aligned 186 (ours 192 bytes, 61 vs 80 insns) |  |
| 0x0045f560 | 196 | `?setSize@?$Array@ULongBranch@@@@QAEHI@Z` | 123 diff, aligned 186 (ours 192 bytes, 61 vs 80 insns) |  |
| 0x0045f700 | 55 | `?map@?$Map@KIVRvaTargetHashClass@@@@QBEHKPAI@Z` | 51 diff, aligned 23 (ours 48 bytes, 23 vs 20 insns) |  |
| 0x0045f740 | 178 | `?add@?$Map@KIVRvaTargetHashClass@@@@QAEHKI@Z` | 170 diff, aligned 89 (ours 176 bytes, 71 vs 70 insns) |  |
| 0x0045fa90 | 149 | `?transfer@?$Map@KIVRvaTargetHashClass@@@@QAEHKPAI@Z` | 141 diff, aligned 61 (ours 149 bytes, 60 vs 61 insns) |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAGEV?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@IIV?$HashClassCRC@I@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@KIVRvaTargetHashClass@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f9f0 | 155 | `?swap@?$Map@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` | MATCH |  |
| 0x0045f800 | 188 | `?find@?$Map@KIVRvaTargetHashClass@@@@IBEHKPAI@Z` | 196 diff, aligned 128 (ours 205 bytes, 70 vs 78 insns) |  |
| 0x0045f8c0 | 302 | `?grow@?$Map@KIVRvaTargetHashClass@@@@IAEHXZ` | 267 diff, aligned 299 (ours 302 bytes, 95 vs 111 insns) |  |

## Blockers / guesses

- The 14 `Map::swap` aliases (0x45f9f0) and FRvaSourceCmp MATCH; everything else is a `diff` (declared conventions;
  the original passes pimage/cRegions in edi/ecx etc.).
- CollectLongBranch's third parameter is the region count (the `ecx` input); in GenerateOptimizedLBR the caller passes
  LayoutCode's second output. PconCreateLBR's last parameter is unused. `CON+0xc` (`cLongBr`) is summed by LayoutCode;
  the name is inferred. The index used for `rgcon[...]` in CollectLongBranch (types 3, 6, 7) is a guess.
- g_rgLBRecord / g_rgLB / g_rgLBT (0x4b2d90 / 0x4b2d9c / 0x4b2da8) are file-statics; the Array<T> members are written
  with `this` (LTCG folded the constant address into the original).
- CTickCount is declared locally (ctor/LapTime/FinalTime/dtor are other modules'); the unresolved externals are those.
