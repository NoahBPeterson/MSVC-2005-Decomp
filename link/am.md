# am.obj (link.exe 0x412200-0x413e40)

First draft (2026-12-13). `src/link/am.cpp`: ARM/Thumb machine support plus small allocation/file wrappers. ApplyArmFixups, CArmBaseRelocs and CheckArmCodePad have C++ EH (COM smart pointers, wide-string temporaries). All functions written in address order and compiling; 7 of 29 rows MATCH (ltcg.py, one module).

Build:

    python3 tools/ltcg.py link.exe src/link/am.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

Everything the module needs that is not in link.h (records as offset-built structs, COM interfaces with vtable slots, prototypes of other modules' functions) is in the block at the top of the .cpp headed "local declarations: to merge into the shared headers". Offsets are from the disassembly; names are guesses.

| va | size | function | status | detail |
|---|---|---|---|---|
| 00412200 | 52 | `?SigForPbCb@PDBCRC32@@YGKPAEIK@Z` | diff | aligned 98 (ours 94 bytes, 18 vs 26 insns) |
| 00412240 | 32 | `?PvAlloc@@YGPAXI@Z` | diff | aligned 28 (ours 16 bytes, 11 vs 7 insns) |
| 00412260 | 17 | `?FreePv@@YGXPAX@Z` | MATCH |  |
| 00412280 | 36 | `??2@YAPAXI@Z` | MATCH |  |
| 004122b0 | 21 | `??3@YAXPAX@Z` | MATCH |  |
| 00412260 | 17 | `??_V@YAXPAX@Z` | diff | aligned 4 (ours 21 bytes, 6 vs 7 insns) |
| 004122d0 | 78 | `?FileSeek@@YGJHJH@Z` | diff | aligned 83 (ours 48 bytes, 24 vs 18 insns) |
| 00412320 | 61 | `?FileWrite@@YGIHPBXI@Z` | diff | aligned 60 (ours 48 bytes, 23 vs 19 insns) |
| 00412360 | 27 | `?FBuildGraph@IMAGE@@QBE_NXZ` | diff | aligned 10 (ours 27 bytes, 8 vs 11 insns) |
| 00412380 | 19 | `??1WSZTEMPUTF8@@QAE@XZ` | diff | aligned 14 (ours 19 bytes, 7 vs 7 insns) |
| 004123a0 | 38 | `?TkFromSz@@YG_NPBDAAI@Z` | diff | aligned 9 (ours 42 bytes, 14 vs 15 insns) |
| 004123d0 | 34 | `?Close@MOD@@QAEX_N@Z` | diff | aligned 14 (ours 32 bytes, 13 vs 13 insns) |
| 00412400 | 38 | `?StoreBaseRelocation@@YGXGKHK_N@Z` | MATCH |  |
| 00412470 | 193 | `?ArmThunkCount@@YGXPAVIMAGE@@@Z` | diff | aligned 107 (ours 192 bytes, 63 vs 66 insns) |
| 00412540 | 207 | `?ArmThunkRelocationsCount@@YGXPAVIMAGE@@@Z` | diff | aligned 126 (ours 207 bytes, 72 vs 79 insns) |
| 00412610 | 29 | `?ArmThunkInfoSearch@@YGPAUARMTHUNKINFO@@W4ThunkType@@K@Z` | MATCH |  |
| 00412630 | 96 | `?ArmThunkInfoAdd@@YGPAUARMTHUNKINFO@@W4ThunkType@@K@Z` | diff | aligned 19 (ours 99 bytes, 26 vs 27 insns) |
| 00412690 | 411 | `?ArmEmitThunks@@YGXPAVIMAGE@@@Z` | diff | aligned 347 (ours 304 bytes, 122 vs 101 insns) |
| 00412830 | 80 | `?FArmSkipRelocation@@YG_NPAUCON@@G_N@Z` | diff | aligned 44 (ours 84 bytes, 29 vs 30 insns) |
| 00412880 | 3264 | `?ApplyArmFixups@@YGXPAUCON@@PAU_IMAGE_RELOCATION@@KPAEAAV?$COMRefPtr@UICOFFSymTabRW@@@@PAVIMAGE@@KPBK@Z` | diff | aligned 4348 (ours 3184 bytes, 974 vs 979 insns) |
| 00413540 | 196 | `?CbArmAdjustForDynamicBase@@YGKKKPAU_IMAGE_RELOCATION@@K@Z` | diff | aligned 56 (ours 203 bytes, 65 vs 67 insns) |
| 00413610 | 71 | `?ArmLinkerInit@@YGXPAVIMAGE@@PA_N@Z` | MATCH |  |
| 00413660 | 632 | `?CArmBaseRelocs@@YGKPAVIMAGE@@PAUCON@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@KPAU_IMAGE_RELOCATION@@KK@Z` | diff | aligned 460 (ours 624 bytes, 202 vs 224 insns) |
| 004138e0 | 476 | `?SzArmRelocationType@@YGPBGGPAGPA_N@Z` | diff | aligned 464 (ours 272 bytes, 148 vs 90 insns) |
| 00413ac0 | 120 | `?CfixupArmFromRgxfixup@@YGIPBUXFIXUP@@IKK@Z` | diff | aligned 46 (ours 120 bytes, 52 vs 51 insns) |
| 00413b40 | 239 | `?ArmBuildRgfixupFromRgxfixup@@YGX_K0PBUXFIXUP@@IKKPBEPAUFIXUP@@@Z` | diff | aligned 348 (ours 239 bytes, 79 vs 86 insns) |
| 00413c30 | 119 | `?CheckArmHazard@@YG_NPAEKK@Z` | MATCH |  |
| 00413cb0 | 403 | `?CheckArmCodePad@@YGKPAUCON@@K@Z` | diff | aligned 267 (ours 400 bytes, 135 vs 145 insns) |
| 00412430 | 55 | `?map@?$Map@IIV?$HashClassCRC@I@@@@QBEHIPAI@Z` | diff | aligned 34 (ours 48 bytes, 23 vs 21 insns) |

Notes: `??_V@YAXPAX@Z` (operator delete[]) is an ICF alias of FreePv at 0x412260; both are written (the second compiles to a longer stub than the original shared body, so it scores diff). `PDBCRC32` is a namespace (`YG` mangling); its CRC table is the standard CRC-32 table (poly 0xEDB88320). The ARM thunk templates (`Thumb2ArmThunk`, `Arm2ThumbThunk`) and `ArmThunkRegion` are defined here with their initial bytes. SzArmRelocationType's original has one store pair per case (148 vs 90 insns).
