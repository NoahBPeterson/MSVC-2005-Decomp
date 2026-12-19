# link.exe shared.obj (0x48aa70-0x495117)

First-draft C++ of all 181 functions in `shared.cpp`; every function compiles under the build below.
Cross-module signatures are right; bodies of the functions marked "approximate" are partial reconstructions (Ghidra marked most blocks unreachable).

Build / score:

```
python3 tools/ltcg.py link.exe src/link/shared.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal
```

Status: 181 written, 181 compile, 29 MATCH. The other ~30 `static` initializer/atexit rows (compiler-generated, e.g. at 0x49e2b0) are not in this object's 181 named functions and are not written.

Opaque records (IMAGE, MOD, CON, EXTERNAL, ST, LIB) are reached by offset through the accessor macros in the local-declarations block; those, the template bodies (Array, Map, EnumMap, COMRefPtr, ISet) and prototypes should be merged into the shared headers. ICF aliases share one template body with one `// @` marker per address copy.

| VA | bytes | status | function |
|---|---|---|---|
| 0x0048aa70 | 357 | diff (248 bytes differ) | `?SzGetArgument@@YGPAGPAGPA_N@Z` |
| 0x0048abe0 | 22 | diff (16 bytes differ) | `?SzNameFromISec@@YGPBDPAVIMAGE@@H@Z` |
| 0x0048ac00 | 185 | diff (76 bytes differ) | `?_find@@YGPAGPBG@Z` |
| 0x0048acc0 | 162 | diff (220 bytes differ) | `?ProcessWildCards@@YGXPBG@Z` |
| 0x0048ad70 | 283 | diff (59 bytes differ) | `?FSearchLibPath@@YG_NPBGPAGI@Z` |
| 0x0048ae90 | 275 | diff (216 bytes differ) | `?SzSearchLibEnv@@YGPAGPBG0PA_N@Z` |
| 0x0048afb0 | 118 | diff (73 bytes differ) | `?AppendArg@@YGXPBG@Z` |
| 0x0048b030 | 79 | diff (7 bytes differ) | `?SaveIncrCmdLine@IMAGE@@QAEXXZ` |
| 0x0048b080 | 1310 | diff (835 bytes differ) | `?ProcessArgument@@YGXPAG_N1@Z` |
| 0x0048b5a0 | 420 | diff (183 bytes differ) | `?ParseCommandString@@YGXPAG@Z` |
| 0x0048b750 | 43 | MATCH | `?PrintCommandLine@@YGXPAPBG@Z` |
| 0x0048b780 | 469 | diff (269 bytes differ) | `?ProcessCommandFile@@YGXPBG@Z` |
| 0x0048b960 | 107 | diff (3 bytes differ) | `?PrescanCommandLine@@YGXHQBQAGPBG1@Z` |
| 0x0048b9d0 | 250 | diff (145 bytes differ) | `?ParseCommandLine@@YGXHQBQAGPBG1_N@Z` |
| 0x0048bad0 | 98 | MATCH | `?AddArgumentToList@@YGXPAUMOD@@PAUNAME_LIST@@PBG2@Z` |
| 0x0048bb40 | 63 | MATCH | `?FreeArgumentList@@YGXPAUNAME_LIST@@@Z` |
| 0x0048bb80 | 90 | diff (78 bytes differ) | `?AddUtf8Argument@@YGXPAUMOD@@PAUUTF8_NAME_LIST@@PBG@Z` |
| 0x0048bbe0 | 53 | MATCH | `?AddToList@STR_LIST@@QAEXPBG@Z` |
| 0x0048bc20 | 271 | diff (231 bytes differ) | `?IsArchiveFile@@YG_NH@Z` |
| 0x0048bd30 | 287 | MATCH | `?SzMachine@@YGPBGK@Z` |
| 0x0048be50 | 423 | diff (287 bytes differ) | `?SetMachine@IMAGE@@QAEXPBGG_N@Z` |
| 0x0048c000 | 1451 | diff (1277 bytes differ) | `?ReadSpecialLinkerInterfaceMembers@LIB@@QAEXH@Z` |
| 0x0048c5b0 | 267 | diff (213 bytes differ) | `?ReadArchiveMemberHeader@@YGPAU_IMAGE_ARCHIVE_MEMBER_HEADER@@H@Z` |
| 0x0048c6c0 | 169 | diff (98 bytes differ) | `?ExpandMemberName@@YGPAGPBDPAE@Z` |
| 0x0048c770 | 356 | diff (313 bytes differ) [approximate body] | `?SzRefFunc@@YGPAGPAUST@@PAUEXTERNAL@@PAUMOD@@@Z` |
| 0x0048c8e0 | 456 | diff (344 bytes differ) | `?PrintUndefinedExternals@ST@@QAEX_N@Z` |
| 0x0048cab0 | 218 | diff (137 bytes differ) | `?FGetMember@LIB@@QAE_NPBDPAK@Z` |
| 0x0048cb90 | 1608 | diff (1269 bytes differ) [approximate body] | `?Search@LIB@@QAEXPAVIMAGE@@PA_N1_N2@Z` |
| 0x0048d1e0 | 115 | diff (56 bytes differ) | `?GetTempSectionReloc@@YG_NPAUIObjectContrib@@PAKPAPAU_IMAGE_RELOCATION@@@Z` |
| 0x0048d260 | 707 | diff (558 bytes differ) | `?AddDebugTokenToGraph@@YGXPAVIMAGE@@PAUCON@@PAUIObjectContrib@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@@Z` |
| 0x0048d530 | 575 | diff (399 bytes differ) | `?CountRelocsInSection@@YGXPAVIMAGE@@PAUCON@@PAUIObjectContrib@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@PAUMOD@@@Z` |
| 0x0048d770 | 80 | MATCH | `?DiscardSectionPCON@@YGXPAVIMAGE@@PAUCON@@@Z` |
| 0x0048d7c0 | 300 | diff (267 bytes differ) | `?AddWeakExtToList@@YGXPAUST@@PAUMOD@@PAUEXTERNAL@@2@Z` |
| 0x0048d8f0 | 62 | diff (33 bytes differ) | `?ResetWeakExtList@@YGXXZ` |
| 0x0048d930 | 1079 | diff (994 bytes differ) [approximate body] | `?ProcessWeakExtern@@YGXPAVIMAGE@@PAUICOFFSymTabRO@@PAUICOFFSymRO@@PAUEXTERNAL@@PAUMOD@@PA_N_NG@Z` |
| 0x0048dd70 | 162 | diff (89 bytes differ) | `?SaveIDLSymSection@@YGXPAUIObjectContrib@@K@Z` |
| 0x0048de20 | 74 | diff (169 bytes differ) | `?ProcessIDLSymSection@@YGXPAVIMAGE@@PAUIObjectContrib@@PAUCON@@PBD@Z` |
| 0x0048de70 | 435 | diff (469 bytes differ) | `?ProcessDirectives@@YGXPAVIMAGE@@PAUCON@@PAUIObjectContrib@@PBDPAUNAME_LIST@@@Z` |
| 0x0048e030 | 1523 | diff (1341 bytes differ) [approximate body] | `?ProcessSectionInModule@@YGXPAVIMAGE@@PAUMOD@@HPAUIObjectContrib@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@PAUNAME_LIST@@AAV?$Array@PAUCON@@@@AA_N@Z` |
| 0x0048e630 | 48 | diff (47 bytes differ) | `??$MultiplyDefinedSym@UEXTERNAL@@@@YGXPAVIMAGE@@PBGPBDPAUEXTERNAL@@@Z` |
| 0x0048e660 | 95 | diff (1 bytes differ) | `?ProcessAbsSymForIlink@@YGXPAVIMAGE@@PAUEXTERNAL@@KPBD_NPAUMOD@@@Z` |
| 0x0048e6c0 | 45 | diff (38 bytes differ) | `?ProcessInitSymReplacingCommonSym@@YGXPAUEXTERNAL@@PBD_N@Z` |
| 0x0048e6f0 | 485 | diff (427 bytes differ) | `?ProcessCommonSymForIlink@@YGXPAVIMAGE@@PAUEXTERNAL@@KPBD_NPAUMOD@@@Z` |
| 0x0048e8e0 | 356 | diff (285 bytes differ) | `?UpdateExternalSymbol@@YGXPAUEXTERNAL@@PAUST@@PAUCON@@KHGPAUMOD@@GI@Z` |
| 0x0048ea50 | 98 | diff (100 bytes differ) | `?SetIdataNullThunkPMOD@@YGXPAUMOD@@@Z` |
| 0x0048eac0 | 122 | diff (69 bytes differ) | `?PICOFFAuxSymComFind@@YGPAUICOFFAuxSym@@PAUMOD@@AAV?$COMRefPtr@UIEnumAuxSym@@@@E@Z` |
| 0x0048eb40 | 48 | diff (52 bytes differ) | `?RemoveAssociativeSymbolComdats@@YGXPAUEXTERNAL@@@Z` |
| 0x0048eb70 | 244 | diff (205 bytes differ) | `?FPerAppDomainPickAny@@YG_NAAV?$COMRefPtr@UICOFFSymRO@@@@PAUMOD@@@Z` |
| 0x0048ec70 | 4885 | diff (4806 bytes differ) [approximate body] | `?ProcessSymbolsInModule@@YGXPAVIMAGE@@PAUMOD@@PA_NAAV?$COMRefPtr@UICOFFSymTabRO@@@@G_N@Z` |
| 0x0048ff90 | 516 | diff (446 bytes differ) [approximate body] | `?FIncludeComdatEx@@YG_NPAVIMAGE@@PBGPAUEXTERNAL@@PAUIPublicSym@@E@Z` |
| 0x004901a0 | 372 | diff (306 bytes differ) | `?ProcessWeakPublic@@YGXPAUST@@PAUIPublicSym@@PAUEXTERNAL@@PAUMOD@@_NG@Z` |
| 0x00490320 | 1550 | diff (1428 bytes differ) [approximate body] | `?ProcessPublicSymbolsInModule@@YGXPAVIMAGE@@PAUMOD@@PA_NG@Z` |
| 0x00490930 | 461 | diff (401 bytes differ) | `?BuildPublicSymbolTable@@YGXPAVIMAGE@@PA_NPAUMOD@@G@Z` |
| 0x00490b00 | 1269 | diff (1130 bytes differ) [approximate body] | `?BuildExternalSymbolTable@@YGXPAVIMAGE@@PA_NPAUMOD@@G@Z` |
| 0x00491000 | 450 | diff (364 bytes differ) | `?BuildIsecToIsymMapping@@YGPAUCOMDAT_ISYMS@@PAUCON@@PAUICOFFSymTabRO@@@Z` |
| 0x004911d0 | 48 | diff (52 bytes differ) | `?RemoveAssociativeComdats@@YGXPAUCON@@@Z` |
| 0x00491200 | 82 | diff (82 bytes differ) | `?FIncludeAssocativeComdat@@YG_NPAVIMAGE@@PAUCON@@HAAV?$COMRefPtr@UICOFFAuxSym@@@@@Z` |
| 0x00491260 | 779 | diff (718 bytes differ) | `?FIncludeAssocativeSymbolComdat@@YG_NPAVIMAGE@@PAUCON@@HAAV?$COMRefPtr@UICOFFAuxSym@@@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@@Z` |
| 0x00491570 | 2160 | diff (2053 bytes differ) [approximate body] | `?FIncludeComdat@@YG_NPAVIMAGE@@PAUCON@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@HPAPAUILinkDataRO@@@Z` |
| 0x00491de0 | 96 | diff (95 bytes differ) | `?AppendLongName@@YGKPAUStringTableBase@@PBD@Z` |
| 0x00491e40 | 144 | diff (136 bytes differ) | `?AVLRotateLeft@@YGXPAPAULSL@@@Z` |
| 0x00491ed0 | 142 | diff (136 bytes differ) | `?AVLRotateRight@@YGXPAPAULSL@@@Z` |
| 0x00491f60 | 193 | diff (223 bytes differ) | `?AVLBalance@@YGXAAV?$Array@PAPAULSL@@@@@Z` |
| 0x00492030 | 303 | diff (230 bytes differ) | `?LookupLongName@@YGKPAUStringTableUnique@@PBD@Z` |
| 0x00492160 | 98 | diff (12 bytes differ) | `?SearchLongName@@YGKPAUStringTableUnique@@PBD@Z` |
| 0x004921d0 | 53 | MATCH | `?Compare@@YAHPBX0@Z` |
| 0x00492210 | 165 | diff (147 bytes differ) | `?ReadStringTableMapped@@YG_NHJPAKPAPADK@Z` |
| 0x004922c0 | 273 | diff (201 bytes differ) | `?ReadStringTable@@YGPADHPBGJPAK@Z` |
| 0x004923e0 | 219 | diff (83 bytes differ) | `?ReadSymbolTableEx@@YGPAU_IMAGE_SYMBOL_EX@@HKK_N0@Z` |
| 0x004924c0 | 88 | diff (66 bytes differ) | `?ValidateImportHeader@@YGXPBGPBUIMPORT_OBJECT_HEADER@@@Z` |
| 0x00492520 | 333 | diff (302 bytes differ) | `?ReadFileHeader@@YGXHPBGPAULinkerInputFileHeaderInfo@@PAU_IMAGE_FILE_HEADER@@@Z` |
| 0x00492670 | 120 | diff (98 bytes differ) | `?WriteFileHeader@@YGXH_NPAU_IMAGE_FILE_HEADER@@1@Z` |
| 0x004926f0 | 219 | MATCH | `?ConvertOHdr64To32@@YGXKPAU_IMAGE_OPTIONAL_HEADER64@@PAU_IMAGE_OPTIONAL_HEADER@@@Z` |
| 0x004927d0 | 238 | MATCH | `?ConvertOHdr32To64@@YGXAAKPAU_IMAGE_OPTIONAL_HEADER@@PAU_IMAGE_OPTIONAL_HEADER64@@@Z` |
| 0x004928c0 | 189 | diff (175 bytes differ) | `?ReadOptionalHeader@@YGXHAAU_IMAGE_OPTIONAL_HEADER64@@AAKKPAU_IMAGE_DATA_DIRECTORY@@@Z` |
| 0x00492980 | 65 | diff (61 bytes differ) | `?WriteRelocations@@YGXHPAU_IMAGE_RELOCATION@@K@Z` |
| 0x004929d0 | 224 | MATCH | `?SzModifyFilename@@YGPAGPBG0@Z` |
| 0x00492ab0 | 352 | diff (83 bytes differ) | `?PrintLogo@@YGXXZ` |
| 0x00492c10 | 201 | diff (140 bytes differ) | `?SzObjSectionName@@YGPBDPBD0@Z` |
| 0x00492ce0 | 300 | diff (267 bytes differ) | `?RvaAlign@@YGKKK@Z` |
| 0x00492e10 | 47 | diff (37 bytes differ) | `?AddToLext@@YGXPAPAULEXT@@PAUEXTERNAL@@@Z` |
| 0x00492e40 | 162 | diff (159 bytes differ) | `?FValidFileHdr@@YG_NPBGABULinkerInputFileHeaderInfo@@@Z` |
| 0x00492ef0 | 181 | diff (142 bytes differ) | `?FDupFilename@@YG_NPBGPAUARGUMENT_LIST@@PAG@Z` |
| 0x00492fb0 | 81 | diff (63 bytes differ) | `?CheckDupFilename@@YGXPBGPAUARGUMENT_LIST@@@Z` |
| 0x00493010 | 152 | MATCH | `?SzSubsystemOption@@YGPBGG@Z` |
| 0x004930b0 | 202 | diff (121 bytes differ) | `?Checksum@IMAGE@@QAEXXZ` |
| 0x00493180 | 307 | MATCH | `?wMachineFromSz@@YGGPBG@Z` |
| 0x004932c0 | 31 | MATCH | `?bv_readBit@@YG_NPAXI@Z` |
| 0x004932e0 | 39 | diff (41 bytes differ) | `?bv_setAndReadBit@@YG_NPAXI@Z` |
| 0x004933a0 | 179 | diff (176 bytes differ) | `?CbDefPage@@YGKPAVIMAGE@@@Z` |
| 0x00493460 | 293 | diff (178 bytes differ) | `?EmitHelp@@YGXII@Z` |
| 0x00493590 | 197 | diff (91 bytes differ) | `?OnExitCleanup@@YGXXZ` |
| 0x00493660 | 844 | diff (699 bytes differ) [approximate body] | `?MergeIDL@@YG_NAAV?$Array@PAX@@AAV?$Array@H@@_NPBG@Z` |
| 0x004939b0 | 762 | diff (501 bytes differ) | `?WriteManifest@@YGXPAVIMAGE@@@Z` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UICOFFAuxSym@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UICOFFObj@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UICOFFSymRO@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UICOFFSymRW@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UICOFFSymTabRO@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UICOFFSymTabRW@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIEnumAuxSym@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIEnumCOFFSymRO@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIEnumCOFFSymRW@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIEnumContrib@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIEnumExternalFilenames2@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIEnumExternalFilenames@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIEnumPublics@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UILinkDataRO@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UILinkDataRW@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIMetaDataAssemblyImport@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIObjectContrib@@@@QAE@XZ` |
| 0x00493cb0 | 15 | diff (1 bytes differ) | `??1?$COMRefPtr@UIPublicSym@@@@QAE@XZ` |
| 0x00493cc0 | 188 | diff (155 bytes differ) | `??0?$Map@PAGEV?$LHashClass2@PAX$06$02@@@@QAE@I@Z` |
| 0x00493d80 | 230 | diff (193 bytes differ) | `?add@?$Map@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@UWEAK_DEFAULT@@@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@H@@QAEHI@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@I@@QAEHI@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@PAD@@QAEHI@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@PAUMOD@@@@QAEHI@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@PAUTkEmitTCEInfo@@@@QAEHI@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@PAV?$Array@I@@@@QAEHI@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@PAV?$Array@PAUCON@@@@@@QAEHI@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@PAX@@QAEHI@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@PBD@@QAEHI@Z` |
| 0x00493e70 | 162 | diff (129 bytes differ) | `?setSize@?$Array@PBG@@QAEHI@Z` |
| 0x00493f20 | 191 | diff (132 bytes differ) | `??$MultiplyDefinedSym@UMOD@@@@YGXPAVIMAGE@@PBGPBDPAUMOD@@@Z` |
| 0x00493fe0 | 173 | diff (115 bytes differ) | `??$MultiplyDefinedSym@UCON@@@@YGXPAVIMAGE@@PBGPBDPAUCON@@@Z` |
| 0x00494090 | 56 | diff (45 bytes differ) | `?map@?$Map@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@QBEHPAUEXTERNAL@@PAUTKMOD@@@Z` |
| 0x004940d0 | 21 | diff (16 bytes differ) | `?contains@?$Map@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@QBEHPAUEXTERNAL@@@Z` |
| 0x004940f0 | 230 | diff (192 bytes differ) | `?add@?$Map@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@UTKMOD@@@Z` |
| 0x004941e0 | 299 | diff (229 bytes differ) | `??$ReadSymbolTableT@U_IMAGE_SYMBOL_EX@@@@YGPAU_IMAGE_SYMBOL_EX@@HKK_N@Z` |
| 0x00494310 | 297 | diff (229 bytes differ) | `??$ReadSymbolTableT@U_IMAGE_SYMBOL@@@@YGPAU_IMAGE_SYMBOL@@HKK_N@Z` |
| 0x00494440 | 172 | diff (168 bytes differ) | `?add@?$Map@PAGEV?$LHashClass2@PAX$06$02@@@@QAEHPAGE@Z` |
| 0x004944f0 | 191 | diff (172 bytes differ) | `??$TkFromCoffSym@UCON@@UICOFFSymRO@@@@YGIPAUCON@@PAUICOFFSymRO@@@Z` |
| 0x004944f0 | 191 | diff (187 bytes differ) | `??$TkFromCoffSym@UCON@@UICOFFSymRW@@@@YGIPAUCON@@PAUICOFFSymRW@@@Z` |
| 0x004945b0 | 300 | diff (301 bytes differ) | `?grow@?$Map@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@IAEHXZ` |
| 0x004946e0 | 298 | diff (282 bytes differ) | `?grow@?$Map@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@IAEHXZ` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAGEV?$LHashClass2@PAX$06$02@@@@IBEHPAGPAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@IBEHPAUCON@@PAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@IBEHPAUCON@@PAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@IBEHPAUCON@@PAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@IBEHPAUCON@@PAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@IBEHPAUEXTERNAL@@PAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@IBEHPAUEXTERNAL@@PAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@IBEHPAUEXTERNAL@@PAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@IBEHPAUEXTERNAL@@PAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@IBEHPAUMOD@@PAI@Z` |
| 0x00494810 | 188 | diff (156 bytes differ) | `?find@?$Map@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@IBEHPAUMOD@@PAI@Z` |
| 0x004948d0 | 297 | diff (288 bytes differ) | `?grow@?$Map@PAGEV?$LHashClass2@PAX$06$02@@@@IAEHXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@IIV?$HashClassCRC@I@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@IPAUTkEmitTCEInfo@@V?$HashClassCRC@I@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@KIVRvaTargetHashClass@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAGEV?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUCON@@PAUMOD@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUCON@@PAV?$Array@I@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUCON@@PBDV?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUMOD@@KV?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$EnumMap@PAUMOD@@PAV?$Array@PAUCON@@@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$IncrEnumMap@PAUEXTERNAL@@PAUTOCEntry@TOCMgr@@V?$LHashClass2@PAX$06$02@@@@UAEXXZ` |
| 0x00494a00 | 8 | MATCH | `?reset@?$IncrEnumMap@UStatID@TOCMgr@@PAUTOCEntry@2@V?$LHashClass@UStatID@TOCMgr@@$0A@@@@@UAEXXZ` |
| 0x00494a10 | 156 | diff (155 bytes differ) | `?transfer@?$Map@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@PAUWEAK_DEFAULT@@@Z` |
| 0x00494ab0 | 156 | diff (155 bytes differ) | `?transfer@?$Map@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@PAUTKMOD@@@Z` |
| 0x00494b50 | 169 | diff (138 bytes differ) | `?setSize@?$Array@UTKMOD@@@@QAEHI@Z` |
| 0x00494b50 | 169 | diff (138 bytes differ) | `?setSize@?$Array@_K@@QAEHI@Z` |
| 0x00494c00 | 149 | diff (148 bytes differ) | `?transfer@?$Map@PAGEV?$LHashClass2@PAX$06$02@@@@QAEHPAGPAE@Z` |
| 0x00494ca0 | 151 | diff (93 bytes differ) | `?setSize@?$Array@E@@QAEHI@Z` |
| 0x00494d40 | 238 | diff (226 bytes differ) | `?ConvertToUint@__B64@@AAEXPBD@Z` |
| 0x00494e30 | 287 | diff (291 bytes differ) | `?ICFAddPCON@@YGXPAUCON@@@Z` |
| 0x00494f50 | 153 | diff (129 bytes differ) | `??0ICF_GRP@@QAE@PAUGRP@@@Z` |
| 0x00494ff0 | 47 | diff (12 bytes differ) | `?add@IncrISet@@QAEHI@Z` |
| 0x00495020 | 67 | diff (62 bytes differ) | `?ensureRoomFor@IncrISet@@AAEHI@Z` |
| 0x00495070 | 43 | diff (42 bytes differ) | `?contains@IncrISet@@QBEHI@Z` |
| 0x004950a0 | 82 | diff (76 bytes differ) | `?IncrReviveIgnoredExternal@@YGXPAVIMAGE@@PAUEXTERNAL@@@Z` |
| 0x00495100 | 28 | diff (4 bytes differ) | `??1?$IncrHeapArray@PAUEXTERNAL@@@@QAE@XZ` |
| 0x00495100 | 28 | diff (4 bytes differ) | `??1?$IncrHeapArray@PAUTOCEntry@TOCMgr@@@@QAE@XZ` |
| 0x00495100 | 28 | diff (4 bytes differ) | `??1?$IncrHeapArray@UStatID@TOCMgr@@@@QAE@XZ` |
| 0x00495100 | 28 | diff (40 bytes differ) | `??1IncrISet@@QAE@XZ` |
