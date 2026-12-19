# tocmgr.obj

tocmgr.obj (35 functions): the TOC manager (IA64/PPC TOC entries) with its IncrHeapMap/IncrISet/IncrEnumMap templates. ICF aliases carry their own `// @` markers.

Build/check command:

```
python3 tools/ltcg.py link.exe src/link/tocmgr.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal
```

All functions are written and compile; local classes/globals/prototypes are in the "local declarations" block at the top of the .cpp, to be merged into the shared headers. Diffs come mostly from LTCG custom register conventions, EH state numbering and scheduling; no byte-matching effort was spent.

| VA | bytes | status | aligned diff | function |
|---|---|---|---|---|
| 0x00498f90 | 62 | diff | 12 | `?TOCEntryNew@TOCMgr@@AAEPAUTOCEntry@1@K@Z` |
| 0x00498fd0 | 778 | diff | 1012 | `?EmitTOC@TOCMgr@@QAEXHK@Z` |
| 0x004992e0 | 172 | diff | 17 | `?FInit@TOCMgr@@QAE_NXZ` |
| 0x00499390 | 176 | diff | 310 | `?ReserveTOCEntry@TOCMgr@@QAEXPAUEXTERNAL@@KPAK@Z` |
| 0x00499440 | 185 | diff | 401 | `?ReserveTOCEntry@TOCMgr@@QAEXPAUMOD@@KKPAK@Z` |
| 0x00499500 | 326 | diff | 306 | `?Reset@TOCMgr@@QAEXXZ` |
| 0x00499650 | 213 | diff | 152 | `?SetTOCEntry@TOCMgr@@QAEXPAUEXTERNAL@@K_KPAKPA_N@Z` |
| 0x00499730 | 215 | diff | 129 | `?SetTOCEntry@TOCMgr@@QAEXPAUMOD@@KK_KPAKPA_N@Z` |
| 0x00499810 | 160 | diff | 72 | `?Remove@TOCMgr@@QAEXPAUMOD@@@Z` |
| 0x004998b0 | 155 | diff | 84 | `??0?$IncrHeapMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@QAE@I@Z` |
| 0x00499950 | 26 | diff | 4 | `??3?$IncrHeapMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@SAXPAX@Z` |
| 0x00499950 | 26 | diff | 4 | `??3?$IncrHeapMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@SAXPAX@Z` |
| 0x00499970 | 90 | diff | 96 | `?next@?$IncrEnumMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@UAEHXZ` |
| 0x00499970 | 90 | diff | 96 | `?next@?$IncrEnumMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@UAEHXZ` |
| 0x004999d0 | 148 | diff | 78 | `??0?$IncrHeapMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@QAE@I@Z` |
| 0x00499a70 | 152 | diff | 129 | `??0?$IncrHeapArray@UStatID@TOCMgr@@@@QAE@I@Z` |
| 0x00499b10 | 105 | diff | 161 | `??0?$IncrHeapArray@K@@QAE@I@Z` |
| 0x00499b10 | 105 | diff | 161 | `??0?$IncrHeapArray@PAUEXTERNAL@@@@QAE@I@Z` |
| 0x00499b10 | 105 | diff | 88 | `??0?$IncrHeapArray@PAUTOCEntry@TOCMgr@@@@QAE@I@Z` |
| 0x00499b80 | 190 | diff | 104 | `?add@?$IncrHeapMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@QAEHUStatID@TOCMgr@@PAUTOCEntry@3@@Z` |
| 0x00499c40 | 127 | diff | 49 | `?remove@?$IncrHeapMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@QAEHUStatID@TOCMgr@@@Z` |
| 0x00499cc0 | 171 | diff | 91 | `?add@?$IncrHeapMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@PAUTOCEntry@TOCMgr@@@Z` |
| 0x0049a460 | 105 | diff | 52 | `??R?$LHashClass@UStatID@TOCMgr@@$0A@@@QAIKUStatID@TOCMgr@@@Z` |
| 0x00499d70 | 216 | diff | 225 | `?find@?$IncrHeapMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@ABEHUStatID@TOCMgr@@PAI@Z` |
| 0x00499e50 | 384 | diff | 300 | `?grow@?$IncrHeapMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@AAEHXZ` |
| 0x00499fd0 | 178 | diff | 183 | `?setSize@?$IncrHeapArray@UStatID@TOCMgr@@@@QAEHI@Z` |
| 0x0049a090 | 201 | diff | 72 | `?find@?$IncrHeapMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@ABEHPAUEXTERNAL@@PAI@Z` |
| 0x0049a160 | 377 | diff | 250 | `?grow@?$IncrHeapMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@AAEHXZ` |
| 0x0049a2e0 | 129 | diff | 86 | `?setSize@?$IncrHeapArray@PAUTOCEntry@TOCMgr@@@@QAEHI@Z` |
| 0x0049a2e0 | 129 | diff | 86 | `?setSize@?$IncrHeapArray@PAUEXTERNAL@@@@QAEHI@Z` |
| 0x0049a2e0 | 129 | diff | 86 | `?setSize@?$IncrHeapArray@K@@QAEHI@Z` |
| 0x0049a3b0 | 163 | diff | 277 | `?swap@?$IncrHeapMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@QAEXAAV1@@Z` |
| 0x0049a3b0 | 163 | diff | 251 | `?swap@?$IncrHeapMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@QAEXAAV1@@Z` |
| 0x0049a370 | 55 | diff | 20 | `??1?$IncrHeapMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@QAE@XZ` |
| 0x0049a370 | 55 | diff | 20 | `??1?$IncrHeapMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@QAE@XZ` |

Rows listed are those the checker bound inside this module's address range; statics/EH funclets not listed are unbound.
