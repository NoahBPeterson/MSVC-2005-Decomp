# link.exe ltcg.obj (src/link/ltcg.cpp)

First draft, 2026-12-13: all 61 functions (0x476590..0x47aaf0, 18,676 bytes) written in address order, every one compiling and bound by mangled name or `// @` marker. 3 MATCH (SetLTCGBE, FreePGDObjRec, the static ReleaseAll 0x477a20).

## Build

    python3 tools/ltcg.py link.exe src/link/ltcg.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

`/EHsc` is needed: GenerateLTCGInfo, DoCodeGen, InitPconPmodMap, AddPogoLinkInfo, EmitCILDebugInfo, CheckPogoCommandLine, WriteLTCGObject/MetaObject and the Map::grow instantiations have EH state tables (`__ehhandler$` statics).

All new types, globals and prototypes are in the "local declarations" block at the top of ltcg.cpp (not in link.h: many agents at once); merge them into the shared headers later.

## Per function (status from the run: MATCH, or diff with the aligned-diff size; `unresolved` callees are other modules)

| va | size | status | symbol |
|---|---|---|---|
| 0x00476590 | 101 | diff (aligned 22) | `?PgoAllowSwitchCmp@@YAHPBX0@Z` |
| 0x00476600 | 334 | diff (aligned 301) | `?CConOrderLTCG@@YGKPAPAPAUCON@@K@Z` |
| 0x00476750 | 123 | diff (aligned 19) | `?AddCompilerArg@@YGXPAG@Z` |
| 0x004767d0 | 101 | diff (aligned 108) | `?AddEntryISYMForPext@@YGXPAUEXTERNAL@@@Z` |
| 0x00476840 | 157 | diff (aligned 78) | `?GetLTCGEntryPoints@@YGXPAPAUILinkDataRO@@@Z` |
| 0x004768e0 | 768 | diff (aligned 458) | `?argv_LTCG@@YGPAPAGPAVIMAGE@@PBG@Z` |
| 0x00476be0 | 184 | diff (aligned 83) | `?SetLTCGArgs@@YGXPBG@Z` |
| 0x00476ca0 | 216 | diff (aligned 7) | `?SzBE@@YGPBGXZ` |
| 0x00476d80 | 340 | diff (aligned 153) | `?InitializeILHandler@@YGXPAVIMAGE@@PBGABULinkerInputFileInfo@@@Z` |
| 0x00476ee0 | 555 | diff (aligned 530) | `?DoCodeGen@@YGXPAVIMAGE@@@Z` |
| 0x00477110 | 169 | diff (aligned 108) | `?ResolveLinkerDefinedSymbols@IMAGE@@QAEXXZ` |
| 0x004771c0 | 938 | diff (aligned 565) | `?ProcessPGDFile@@YGXPAVIMAGE@@_N@Z` |
| 0x00477570 | 486 | diff (aligned 383) | `?ResetExternalSymbolTable@IMAGE@@QAEXXZ` |
| 0x00477760 | 153 | diff (aligned 41) | `?InitPconPmodMap@@YGXXZ` |
| 0x00477800 | 325 | diff (aligned 314) | `?BuildExternalSymbolTable@IMAGE@@QAEXXZ` |
| 0x00477950 | 23 | MATCH | `?SetLTCGBE@@YGXPBG@Z` |
| 0x00477970 | 174 | diff (aligned 126) | `?AddCILDeferredPCON@@YGXPAUCON@@_K@Z` |
| 0x00477a40 | 520 | diff (aligned 333) | `?EmitCILDebugInfoMOD@@YGXPAVIMAGE@@PAPAUIObjectContrib@@AAV?$COMRefPtr@UICOFFSymTabRW@@@@PAUMOD@@PAV?$Array@PAUCON@@@@@Z` |
| 0x00477c50 | 581 | diff (aligned 585) | `?EmitCILDebugInfo@@YGXPAVIMAGE@@@Z` |
| 0x00477ea0 | 99 | diff (aligned 55) | `?AppendPogoLinkInfo@@YGXPBG@Z` |
| 0x00477f10 | 1065 | diff (aligned 954) | `?AddPogoLinkInfo@@YGXPAVIMAGE@@@Z` |
| 0x00478340 | 567 | diff (aligned 543) | `?AddPogoFileInfo@@YGXPAVIMAGE@@@Z` |
| 0x00478580 | 89 | diff (aligned 17) | `?PPGDObjRecFromSz@@YGPAUtagPGDOBJECTRECORD@@PBG@Z` |
| 0x004785e0 | 107 | MATCH | `?FreePGDObjRec@@YGXXZ` |
| 0x00478650 | 502 | diff (aligned 307) | `?VerifyPogoFileTimes@@YGXPAVIMAGE@@@Z` |
| 0x00478850 | 1695 | diff (aligned 1652) | `?CheckPogoCommandLine@@YGXPAULinkInfoW@@@Z` |
| 0x00478ef0 | 731 | diff (aligned 523) | `?ReadPogoLinkInfo@@YGXXZ` |
| 0x004791d0 | 560 | diff (aligned 253) | `?PogoOpt@@YGXXZ` |
| 0x00479400 | 32 | diff (aligned 4) | `??1CFileIO@@QAE@XZ` |
| 0x00479420 | 286 | diff (aligned 74) | `?Read@CFileIO@@UAEJJPAXI@Z` |
| 0x00479540 | 251 | diff (aligned 53) | `?Write@CFileIO@@UAEJJPBXI@Z` |
| 0x00479640 | 1318 | diff (aligned 1022) | `?GenerateLTCGInfo@@YG_NPAUICOFFObj@@AAVBuffer@@@Z` |
| 0x00479b70 | 442 | diff (aligned 448) | `?WriteLTCGObject@@YGXPBGPAUIObjFile2@@PAUICOFFObj@@_NPAVBuffer@@@Z` |
| 0x00479d30 | 1082 | diff (aligned 1523) | `?WriteLTCGMetaObject@@YGXPBGPAUIObjFile2@@PAUICOFFObj@@PAUNAME_LIST@@0@Z` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@KIVRvaTargetHashClass@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@IIV?$HashClassCRC@I@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a170 | 82 | diff (aligned 10) | `??1?$Map@PAGEV?$LHashClass2@PAX$06$02@@@@QAE@XZ` |
| 0x0047a1d0 | 224 | diff (aligned 149) | `?add@?$Map@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@_K@Z` |
| 0x0047a2b0 | 94 | diff (aligned 61) | `??$PvReallocEx@PAUCON@@@@YGPAPAUCON@@PAPAU0@I@Z` |
| 0x0047a310 | 178 | diff (aligned 123) | `?add@?$Map@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUMOD@@PAV?$Array@PAUCON@@@@@Z` |
| 0x0047a3d0 | 128 | diff (aligned 66) | `?remove@?$Map@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUMOD@@@Z` |
| 0x0047a450 | 246 | diff (aligned 230) | `?setSize@?$Array@UtagPGDOBJECTRECORD@@@@QAEHI@Z` |
| 0x0047a550 | 55 | diff (aligned 23) | `?map@?$Map@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@QBEHPAUMOD@@PAK@Z` |
| 0x0047a590 | 178 | diff (aligned 131) | `?add@?$Map@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@QAEHPAUMOD@@K@Z` |
| 0x0047a650 | 299 | diff (aligned 282) | `?grow@?$Map@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@IAEHXZ` |
| 0x0047a780 | 292 | diff (aligned 292) | `?grow@?$Map@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@IAEHXZ` |
| 0x0047a8b0 | 301 | diff (aligned 170) | `?grow@?$Map@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@IAEHXZ` |
| 0x0047a9e0 | 161 | diff (aligned 88) | `?transfer@?$Map@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@PA_K@Z` |
| 0x0047aa90 | 149 | diff (aligned 87) | `?transfer@?$Map@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUMOD@@PAPAV?$Array@PAUCON@@@@@Z` |
| 0x00477a20 | 27 | MATCH | `?ReleaseAll@@YGXPAPAUIObjectContrib@@K@Z` |

## Notes and blockers

- Callee conventions: most callees are in modules not yet in the link (Buffer::Append, SzDup, AppendList, Map::find/swap, EnumMap::next...), so calls push arguments where the original uses registers; that is most of the diffs (SzBE differs only in the SzDup call).
- The 14 `Map<K,V,H>::~Map` rows at 0x47a170 are ICF aliases of one body; each is written as an explicit specialization of the stand-in `Map` template (4 `HeapFree`s). Ours is 86 bytes against 82: the original tests and frees without the extra spill.
- The Map/EnumMap/Array/ISet templates and every COM interface (IObjFile2, ICOFFObj, c2.dll's handler) are stand-ins: COM objects are called by vtable slot through `ComCall0..4` with the slot numbers read from the disassembly (guessed names in comments).
- GenerateLTCGInfo, EmitCILDebugInfo and WriteLTCGMetaObject were reconstructed from the disassembly (Ghidra's C was unusable there); their object protocols are the least certain parts.
- Constant-folded arguments: WriteLTCGMetaObject (szName and suffix are always the two globals), InitExternalSymbolTable (the two ulong arguments), ProcessPGDFile's bool are passed as placeholders; a probe caller would be needed to match their register conventions.
- No probe_ltcg.cpp was written (first draft).
