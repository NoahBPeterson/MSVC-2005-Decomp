# lnkp2.obj (link.exe 0x474aa0-0x4764d0)

First draft (2026-12-13). `src/link/lnkp2.cpp`: Pass 2: symbol write-back (Pass2PSYM*), PDB section/group records, IMAGE::Pass2. All functions written in address order and compiling; 1 of 16 rows MATCH (ltcg.py, one module).

Build:

    python3 tools/ltcg.py link.exe src/link/lnkp2.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

Everything the module needs that is not in link.h (records as offset-built structs, COM interfaces with vtable slots, prototypes of other modules' functions) is in the block at the top of the .cpp headed "local declarations: to merge into the shared headers". Offsets are from the disassembly; names are guesses.

| va | size | function | status | detail |
|---|---|---|---|---|
| 00474aa0 | 519 | `?Pass2PSYM_static_label@@YGXPAVIMAGE@@PAUICOFFSymRW@@PAUMOD@@2EH@Z` | diff | aligned 366 (ours 512 bytes, 182 vs 191 insns) |
| 00474cb0 | 392 | `?PextPass2PSYM_external@@YGPAUEXTERNAL@@PAVIMAGE@@PAUICOFFSymRW@@PAUMOD@@@Z` | diff | aligned 263 (ours 392 bytes, 143 vs 145 insns) |
| 00474e40 | 459 | `?Pass2PSYM_section@@YGXPAVIMAGE@@PAUICOFFSymRW@@PAUMOD@@2@Z` | diff | aligned 181 (ours 479 bytes, 171 vs 172 insns) |
| 00475010 | 590 | `?ComMetaUpdateFromSymbol@@YGXPAVIMAGE@@PAUICOFFSymRW@@PAUMOD@@K_N@Z` | diff | aligned 535 (ours 576 bytes, 204 vs 217 insns) |
| 00475260 | 332 | `?Pass2PSYM_clr_token@@YGXPAVIMAGE@@PAUICOFFSymRW@@PAUMOD@@H@Z` | diff | aligned 339 (ours 332 bytes, 130 vs 135 insns) |
| 004753b0 | 214 | `?AddPublicMod@@YGXPAVIMAGE@@PAUEXTERNAL@@@Z` | diff | aligned 292 (ours 208 bytes, 86 vs 84 insns) |
| 00475490 | 406 | `?Pass2PSYM@@YGXPAVIMAGE@@PAUMOD@@PAUICOFFSymRW@@PAK_N@Z` | diff | aligned 267 (ours 410 bytes, 145 vs 153 insns) |
| 00475630 | 46 | `?CountFixupError@@YGXPAVIMAGE@@@Z` | MATCH |  |
| 00475660 | 232 | `?Pass2InitUninitDataPcon@@YGXPAUCON@@@Z` | diff | aligned 202 (ours 160 bytes, 80 vs 60 insns) |
| 00475750 | 54 | `?FValid32BitTarget@@YG_N_K@Z` | diff | aligned 57 (ours 54 bytes, 18 vs 20 insns) |
| 00475790 | 334 | `?Pass2ReadWriteLineNumbersPCON@@YGXPAVIMAGE@@PAUIObjectContrib@@PAUCON@@@Z` | diff | aligned 133 (ours 334 bytes, 107 vs 112 insns) |
| 004758e0 | 349 | `?AddSectionsToDBI@@YGXPAVIMAGE@@@Z` | diff | aligned 234 (ours 272 bytes, 115 vs 99 insns) |
| 00475a40 | 541 | `?AddSectionAndGroupSyms@IMAGE@@QAEXXZ` | diff | aligned 498 (ours 528 bytes, 189 vs 185 insns) |
| 00475c60 | 2153 | `?Pass2@IMAGE@@QAEXPAUCON@@PAULEXT@@@Z` | diff | aligned 1440 (ours 2161 bytes, 611 vs 639 insns) |
| 004764d0 | 191 | `??$TkFromCoffSym@UMOD@@UICOFFSymRO@@@@YGIPAUMOD@@PAUICOFFSymRO@@@Z` | diff | aligned 125 (ours 210 bytes, 63 vs 70 insns) |
| 004764d0 | 191 | `??$TkFromCoffSym@UMOD@@UICOFFSymRW@@@@YGIPAUMOD@@PAUICOFFSymRW@@@Z` | diff | aligned 125 (ours 210 bytes, 63 vs 70 insns) |

Notes: `TkFromCoffSym<MOD,ICOFFSymRO>` and `<MOD,ICOFFSymRW>` share 0x4764d0 (ICF); both are explicit instantiations of one template. IMAGE::Pass2's early `return`s (errInc set during an incremental update) skip restoring `szPhase`, as the original does. `*(unsigned short*)&szCombinedFilenames = 0` mirrors the original's 16-bit store to that global's address. The PDB failure stubs (`DBG_AppendSectionHdr`/`DBG_AppendXdata`, both 0x434670) are called after a failed `Append` on the DBG streams.
