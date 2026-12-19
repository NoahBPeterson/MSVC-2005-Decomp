# contrib.obj

contrib.obj (45 functions): the linker's contribution bookkeeping (SEC/GRP/CON/MOD/LIB creation, merging, enumerators, the pconcil Map). 3 rows (0x49e3f0, 0x49f0e0, 0x49f130) are EH unwind handlers and have no source.

Build/check command:

```
python3 tools/ltcg.py link.exe src/link/contrib.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal
```

All functions are written and compile; local classes/globals/prototypes are in the "local declarations" block at the top of the .cpp, to be merged into the shared headers. Diffs come mostly from LTCG custom register conventions, EH state numbering and scheduling; no byte-matching effort was spent.

| VA | bytes | status | aligned diff | function |
|---|---|---|---|---|
| 0x00426940 | 95 | diff | 4 | `?ReallocRgci@@YGXK@Z` |
| 0x004269a0 | 364 | diff | 326 | `?ContribInit@IMAGE@@QAEXXZ` |
| 0x00426b10 | 58 | diff | 8 | `?PsecApplyMergePsec@@YGPAUSEC@@PAU1@@Z` |
| 0x00426b50 | 146 | diff | 60 | `?PgrpFind@@YGPAUGRP@@PAUSEC@@PBD@Z` |
| 0x00426bf0 | 183 | diff | 99 | `?PgrpNew@IMAGE@@QAEPAUGRP@@PBDPAUSEC@@1@Z` |
| 0x00426cb0 | 147 | diff | 181 | `?MovePgrp@@YGXPBDPAUSEC@@1@Z` |
| 0x00426d50 | 22 | MATCH | 0 | `?PconFirstJmpTbl@IMAGE@@QAEPAUCON@@XZ` |
| 0x00426d70 | 450 | diff | 374 | `?PconNew@IMAGE@@QAEPAUCON@@PAUMOD@@0PBDKK@Z` |
| 0x00426f40 | 146 | diff | 87 | `?PmodCreate@IMAGE@@AAEPAUMOD@@PBG0KPAULIB@@K@Z` |
| 0x00426fe0 | 189 | diff | 178 | `?PmodUncreate@IMAGE@@QAEXPAUMOD@@@Z` |
| 0x004270a0 | 136 | diff | 40 | `?PmodNew@IMAGE@@QAEPAUMOD@@PBG0KPAULIB@@PA_NK@Z` |
| 0x00427130 | 188 | diff | 79 | `?PlibNew@IMAGE@@QAEPAULIB@@PBGK@Z` |
| 0x004271f0 | 324 | diff | 310 | `?FreePLIB@@YGXPAULIBS@@@Z` |
| 0x00427340 | 325 | diff | 243 | `?ProcessSectionFlags@IMAGE@@SGKPBDKK@Z` |
| 0x00427490 | 79 | diff | 18 | `?PsecFind@IMAGE@@QAEPAUSEC@@PAUMOD@@PBDKPA_N@Z` |
| 0x004274e0 | 45 | diff | 44 | `?PsecFindFlags@IMAGE@@QAEPAUSEC@@KK@Z` |
| 0x00427510 | 131 | diff | 116 | `?PsecFindGrp@IMAGE@@QAEPAUSEC@@PAUMOD@@PBDK@Z` |
| 0x004275a0 | 72 | diff | 54 | `?PsecFindIsec@IMAGE@@QAEPAUSEC@@H@Z` |
| 0x004275f0 | 82 | diff | 91 | `?PsecFindNoFlags@IMAGE@@QAEPAUSEC@@PBD@Z` |
| 0x00427650 | 270 | diff | 169 | `?PsecFindNoMerge@IMAGE@@QAEPAUSEC@@PAUMOD@@PBDKPA_N@Z` |
| 0x00427760 | 72 | diff | 18 | `?PsecNew@IMAGE@@QAEPAUSEC@@PAUMOD@@PBDK@Z` |
| 0x004277b0 | 154 | diff | 109 | `?PsecNewNoMerge@IMAGE@@QAEPAUSEC@@PAUMOD@@PBDK@Z` |
| 0x00427850 | 474 | diff | 658 | `?MergePsec@@YGXPAUMOD@@PAUSEC@@1@Z` |
| 0x00427a30 | 134 | diff | 211 | `?AppendPsec@@YGXPAUSEC@@0@Z` |
| 0x00427ac0 | 197 | diff | 86 | `?OrderPsecs@@YGXPAUSECS@@IKK@Z` |
| 0x00427b90 | 164 | diff | 96 | `?SortSectionList@@YGXPAUSECS@@IP6AHPBX1@Z@Z` |
| 0x00427c40 | 53 | MATCH | 0 | `?ComparePsecPsecName@@YAHPBX0@Z` |
| 0x00427c80 | 42 | MATCH | 0 | `?FValidSecName@@YG_NPBG@Z` |
| 0x00427cb0 | 303 | diff | 308 | `?PlibFind@@YGPAULIB@@PBGPAU1@_N@Z` |
| 0x00427de0 | 70 | diff | 39 | `?PmodFind@LIB@@QAEPAUMOD@@PBGK@Z` |
| 0x00427e80 | 171 | diff | 52 | `?SortPGRPByPMOD@@YGXPAUGRP@@@Z` |
| 0x00427f30 | 134 | diff | 126 | `?MoveToEndOfPMODsPCON@@YG_NPAUCON@@@Z` |
| 0x00427fc0 | 42 | diff | 45 | `?MoveToBeginningOfPSECsPGRP@@YGXPAUGRP@@@Z` |
| 0x00427ff0 | 46 | diff | 67 | `?MoveToEndPSEC@@YGXPAUSEC@@PAUSECS@@@Z` |
| 0x00428020 | 50 | diff | 20 | `?FreeModList@@YGXPAPAULMOD@@@Z` |
| 0x00428060 | 58 | MATCH | 0 | `?AddToModList@@YGXPAPAULMOD@@PAUMOD@@@Z` |
| 0x004280a0 | 48 | diff | 30 | `?FNextEnmLib@@YG_NPAVENM_LIB@@@Z` |
| 0x004280d0 | 59 | diff | 64 | `?FNextEnmMod@@YG_NPAVENM_MOD@@@Z` |
| 0x00428110 | 48 | diff | 30 | `?FNextEnmSec@@YG_NPAVENM_SEC@@@Z` |
| 0x00428140 | 51 | diff | 34 | `?FNextEnmGrp@@YG_NPAVENM_GRP@@@Z` |
| 0x00428180 | 51 | diff | 31 | `?FNextEnmCon@@YG_NPAVENM_CON@@@Z` |
| 0x004281c0 | 182 | diff | 120 | `?add@?$Map@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUCON@@PAUMOD@@@Z` |
| 0x00428280 | 305 | diff | 268 | `?grow@?$Map@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@IAEHXZ` |
| 0x004283c0 | 234 | diff | 222 | `??0?$Map@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@QAE@I@Z` |
| 0x004284b0 | 149 | diff | 97 | `?transfer@?$Map@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUCON@@PAPAUMOD@@@Z` |
| 0x00427e30 | 67 | MATCH | 0 | `)` |

Rows listed are those the checker bound inside this module's address range; statics/EH funclets not listed are unbound.
