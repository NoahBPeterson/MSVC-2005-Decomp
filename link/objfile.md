# link.exe objfile.obj

First-draft C++ in `objfile.cpp`: 101 functions (100 listed below by name, ICF aliases carry their own `// @` marker).

Build: `python3 tools/ltcg.py link.exe src/link/objfile.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal`

`/EHsc` is needed (SzSymbol, FIsecOffForRelocIsym, RefreshModuleContent, PObjFileForFile have unwind funclets).

Result: compiles; 33 of 122 bound functions MATCH (templates counted per instantiation and alias).

Approximations: argument mapping of CreateMember/GenerateThunk/EmitDelayLoadCode/CopyFileToReproDir, the IL enumeration loops in PObjFileForFile, FILImage and FHasCorMeta (diff is large) are best-effort. Unbound (no probe symbol): CObjFileBase scalar deleting dtor, CEnumPubsT dtors, COMRefPtr dtors for IILFileEnum2/IUnk, EH funclets.

| VA | status | symbol |
|---|---|---|
| 00482da0 | diff (20/20 bytes aligned 20) | `?Machine@IMAGE_FILE@@SGGABU_IMAGE_FILE_HEADER@@@Z` |
| 00483010 | diff (17/18 bytes aligned 18) | `?CSymbols@IMAGE_FILE@@SGKABU_IMAGE_FILE_HEADER@@@Z` |
| 004810b0 | diff (19/19 bytes aligned 19) | `?Characteristics@IMAGE_FILE@@SGKABU_IMAGE_FILE_HEADER@@@Z` |
| 00482da0 | diff (20/20 bytes aligned 20) | `?Machine@IMAGE_FILE_EX@@SGGABU_IMAGE_FILE_HEADER_EX@@@Z` |
| 00483010 | diff (17/18 bytes aligned 18) | `?CSymbols@IMAGE_FILE_EX@@SGKABU_IMAGE_FILE_HEADER_EX@@@Z` |
| 004810b0 | diff (19/19 bytes aligned 28) | `?Characteristics@IMAGE_FILE_EX@@SGKABU_IMAGE_FILE_HEADER_EX@@@Z` |
| 00421740 | diff (36/39 bytes aligned 23) | `??0Buffer@@QAE@XZ` |
| 00421660 | diff (24/38 bytes aligned 39) | `??1Buffer@@QAE@XZ` |
| 00480e10 | diff (59/93 bytes aligned 66) | `?FCILExternalFile@@YG_NPBG@Z` |
| 00480e70 | diff (114/228 bytes aligned 65) | `?SzSymbol@@YGPBDPAUCON@@ABV?$COMRefPtr@UICOFFSymRW@@@@@Z` |
| 00480f90 | diff (1/40 bytes aligned 3) | `?PmodOrig@@YGPAUMOD@@PAUIObjectContrib@@PAU1@@Z` |
| 00480f60 | diff (1/40 bytes aligned 3) | `?PmodOrig@@YGPAUMOD@@PAUICOFFSymRO@@PAU1@@Z` |
| 00480f60 | diff (1/40 bytes aligned 3) | `?PmodOrig@@YGPAUMOD@@PAUICOFFSymRW@@PAU1@@Z` |
| 00480fc0 | diff (45/55 bytes aligned 45) | `?SzComNameObj@CObjFileBase@@IAEPAGXZ` |
| 00481000 | MATCH | `?Release@CObjFileBase@@UAGKXZ` |
| 00481050 | MATCH | `?Release@CImportObject@@UAGKXZ` |
| 004810d0 | diff (26/61 bytes aligned 13) | `?VerifyOpen@CObjFileBase@@MAEXXZ` |
| 00481110 | diff (51/93 bytes aligned 29) | `?VerifyOpen@CImportObject@@MAEXXZ` |
| 00481170 | diff (99/131 bytes aligned 135) | `?LoadStringTable@CImportObject@@MAEXXZ` |
| 00481200 | diff (207/242 bytes aligned 153) | `?FFetchContent@CObjFileBase@@IAE_NPAEKK@Z` |
| 00481300 | diff (454/614 bytes aligned 452) | `?PObjFileFromFile@CObjFileBase@@SGPAUIObjFile2@@PBG0PAVIMAGE@@_KKPAULIB@@0PBD_NPAK@Z` |
| 00481570 | diff (276/279 bytes aligned 173) | `?FInit@CImportObject@@MAE_NPAVIMAGE@@PAXPAULIB@@PBGPBD_N5PAK@Z` |
| 00481690 | diff (8/82 bytes aligned 12) | `?PbDirectives@CImportObject@@UAGJPAPAUILinkDataRO@@@Z` |
| 004816f0 | diff (126/144 bytes aligned 107) | `?GetContribForISec@CImportObject@@UAGJKPAPAUIObjectContrib@@@Z` |
| 00481780 | diff (126/185 bytes aligned 141) | `?EnumContrib@CImportObject@@UAGJPAPAUIEnumContrib@@@Z` |
| 00481840 | MATCH | `?ReadSectionHeaders@CImportObject@@MAEXPAPAU_IMAGE_SECTION_HEADER@@@Z` |
| 00481850 | diff (149/219 bytes aligned 144) | `?GetStringTable@CImportObject@@UAGJPAPAUILinkDataRO@@@Z` |
| 00481930 | diff (289/354 bytes aligned 242) | `?ReadSymbolTable@CImportObject@@MAEPAU_IMAGE_SYMBOL@@_N@Z` |
| 00481aa0 | MATCH | `?FComdatIsec@CImportObject@@MAE_NH@Z` |
| 00481ac0 | diff (852/1031 bytes aligned 965) | `?RefreshModuleContent@CImportObject@@IAEX_N@Z` |
| 00481ed0 | diff (919/1052 bytes aligned 1544) | `?FILImage@@YG_NHPBGKPAULinkerInputFileInfo@@@Z` |
| 004822f0 | diff (347/399 bytes aligned 275) | `?FHasCorMeta@@YG_NHKAAU_IMAGE_FILE_HEADER@@@Z` |
| 00482480 | diff (250/268 bytes aligned 151) | `?FUseLinkerHandler@@YG_NPAULinkerInputFileInfo@@PBGKKK@Z` |
| 00482590 | diff (1182/1620 bytes aligned 1021) | `?PObjFileForFile@@YGPAUIObjFile2@@PBG0PAVIMAGE@@PAUMOD@@PA_NKKPAULIB@@0PBD_NPAK66@Z` |
| 00484440 | MATCH | `?FImportObj@CImportObject@@UAGJPAH@Z` |
| 00484440 | MATCH | `?FNative@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAH@Z` |
| 00484440 | MATCH | `?FNative@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAH@Z` |
| 00485720 | diff (93/120 bytes aligned 29) | `??0CImportObject@@QAE@_K_N@Z` |
| 0045dab0 | diff (23/45 bytes aligned 25) | `??_ECImportObject@@UAEPAXI@Z` |
| 0045dab0 | diff (23/45 bytes aligned 25) | `??_GCImportObject@@UAEPAXI@Z` |
| 0045dab0 | diff (23/45 bytes aligned 25) | `??_E?$CObjFileT@VIMAGE_FILE@@@@UAEPAXI@Z` |
| 0045dab0 | diff (23/45 bytes aligned 25) | `??_G?$CObjFileT@VIMAGE_FILE@@@@UAEPAXI@Z` |
| 004857a0 | diff (27/72 bytes aligned 9) | `??2CImportObject@@SGPAXI@Z` |
| 00482bf0 | diff (27/66 bytes aligned 9) | `??2?$CObjFileT@VIMAGE_FILE@@@@SGPAXI@Z` |
| 004856e0 | diff (36/59 bytes aligned 39) | `??0?$CObjFileT@VIMAGE_FILE@@@@QAE@_K@Z` |
| 00483630 | diff (15/145 bytes aligned 13) | `??1?$CObjFileT@VIMAGE_FILE@@@@UAE@XZ` |
| 004836d0 | diff (149/304 bytes aligned 52) | `?Init@?$CObjFileT@VIMAGE_FILE@@@@SGXXZ` |
| 004810b0 | MATCH | `?Characteristics@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAK@Z` |
| 00482cf0 | diff (67/166 bytes aligned 68) | `?EnumPublics@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAPAUIEnumPublics@@_K@Z` |
| 00482da0 | MATCH | `?Machine@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAG@Z` |
| 00482dc0 | diff (166/298 bytes aligned 146) | `?PbDirectives@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAPAUILinkDataRO@@@Z` |
| 00482ef0 | MATCH | `?EnumExternalFilenames@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAPAUIEnumExternalFilenames@@@Z` |
| 00482ef0 | MATCH | `?EnumExternalFilenames@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumExternalFilenames@@@Z` |
| 00482f20 | MATCH | `?CContrib@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAK@Z` |
| 00482ff0 | MATCH | `?COFFTimeStamp@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAK@Z` |
| 00483010 | MATCH | `?CSymbols@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAK@Z` |
| 00483030 | diff (168/194 bytes aligned 214) | `?EnumContrib@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAPAUIEnumContrib@@@Z` |
| 00483100 | diff (210/243 bytes aligned 245) | `?GetContribForISec@?$CObjFileT@VIMAGE_FILE@@@@UAGJKPAPAUIObjectContrib@@@Z` |
| 00483200 | MATCH | `?Characteristics@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` |
| 00483200 | MATCH | `?FImportObj@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAH@Z` |
| 00483200 | MATCH | `?FImportObj@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAH@Z` |
| 00483210 | diff (108/156 bytes aligned 154) | `?GetStringTable@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAPAUILinkDataRO@@@Z` |
| 004832b0 | diff (317/412 bytes aligned 525) | `?GetSymbolTableRO@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAPAUICOFFSymTabRO@@@Z` |
| 00483450 | diff (227/309 bytes aligned 251) | `?GetSymbolTableRW@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAPAUICOFFSymTabRW@@@Z` |
| 004835b0 | diff (112/116 bytes aligned 104) | `?SzRefForIsym@?$CObjFileT@VIMAGE_FILE@@@@UAGJ_KPAPAUILinkDataRO@@@Z` |
| 00483830 | diff (1/185 bytes aligned 2) | `?FInit@?$CObjFileT@VIMAGE_FILE@@@@MAE_NPAVIMAGE@@PAXPAULIB@@PBGPBD_N5PAK@Z` |
| 004838f0 | diff (384/409 bytes aligned 238) | `?FInit@?$CObjFileT@VIMAGE_FILE@@@@MAE_NHPAXPBG1PAVIMAGE@@KPAULIB@@1PBD_N5PAK@Z` |
| 00483a90 | MATCH | `?FInitDummy@?$CObjFileT@VIMAGE_FILE@@@@MAE_NXZ` |
| 00483d70 | diff (46/69 bytes aligned 22) | `?LoadStringTable@?$CObjFileT@VIMAGE_FILE@@@@MAEXXZ` |
| 00483800 | diff (23/39 bytes aligned 29) | `?FComdatIsec@?$CObjFileT@VIMAGE_FILE@@@@MAE_NH@Z` |
| 00483dc0 | diff (218/298 bytes aligned 212) | `?ReadSectionHeaders@?$CObjFileT@VIMAGE_FILE@@@@MAEXPAPAU_IMAGE_SECTION_HEADER@@@Z` |
| 00484090 | diff (282/351 bytes aligned 230) | `?ReadSymbolTable@?$CObjFileT@VIMAGE_FILE@@@@MAEPAU_IMAGE_SYMBOL@@_N@Z` |
| 00483ac0 | diff (532/564 bytes aligned 674) | `?FIsecOffForRelocIsym@?$CObjFileT@VIMAGE_FILE@@@@IAE_N_KPAHPAK@Z` |
| 00483d00 | diff (89/108 bytes aligned 77) | `?FLoadSectionHeaderInfo@?$CObjFileT@VIMAGE_FILE@@@@IAE_NPAU_IMAGE_SECTION_HEADER@@@Z` |
| 00485240 | diff (403/396 bytes aligned 271) | `?ReadStringTable@?$CObjFileT@VIMAGE_FILE_EX@@@@IAEXHPBGK@Z` |
| 00483ef0 | diff (401/406 bytes aligned 286) | `?ReadStringTable@?$CObjFileT@VIMAGE_FILE@@@@IAEXHPBGK@Z` |
| 004841f0 | diff (337/414 bytes aligned 277) | `?SzFuncFromSecOff@?$CObjFileT@VIMAGE_FILE@@@@IAEXHKPAPAUILinkDataRO@@@Z` |
| 00482c80 | diff (27/72 bytes aligned 9) | `??2?$CObjFileT@VIMAGE_FILE_EX@@@@SGPAXI@Z` |
| 00482c40 | diff (38/60 bytes aligned 39) | `??0?$CObjFileT@VIMAGE_FILE_EX@@@@QAE@_K@Z` |
| 00484be0 | diff (15/145 bytes aligned 13) | `??1?$CObjFileT@VIMAGE_FILE_EX@@@@UAE@XZ` |
| 00484c80 | diff (149/304 bytes aligned 52) | `?Init@?$CObjFileT@VIMAGE_FILE_EX@@@@SGXXZ` |
| 00482cd0 | MATCH | `?CloseCache@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJH@Z` |
| 00482cd0 | MATCH | `?CloseCache@?$CObjFileT@VIMAGE_FILE@@@@UAGJH@Z` |
| 00484390 | diff (67/169 bytes aligned 71) | `?EnumPublics@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumPublics@@_K@Z` |
| 00484450 | MATCH | `?Machine@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAG@Z` |
| 00484470 | diff (166/298 bytes aligned 146) | `?PbDirectives@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAPAUILinkDataRO@@@Z` |
| 00482f10 | MATCH | `?BeginOptCaching@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJXZ` |
| 00482f10 | MATCH | `?BeginOptCaching@?$CObjFileT@VIMAGE_FILE@@@@UAGJXZ` |
| 004845a0 | MATCH | `?CContrib@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` |
| 00482f40 | diff (80/163 bytes aligned 39) | `?Close@?$CObjFileT@VIMAGE_FILE@@@@UAGJH@Z` |
| 00482f40 | diff (80/163 bytes aligned 39) | `?Close@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJH@Z` |
| 004845c0 | MATCH | `?COFFTimeStamp@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` |
| 004845e0 | MATCH | `?CSymbols@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` |
| 00484600 | MATCH | `?EndOptCaching@?$CObjFileT@VIMAGE_FILE@@@@UAGJXZ` |
| 00484600 | MATCH | `?EndOptCaching@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJXZ` |
| 00484610 | diff (164/192 bytes aligned 213) | `?EnumContrib@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumContrib@@@Z` |
| 004846d0 | diff (204/238 bytes aligned 240) | `?GetContribForISec@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJKPAPAUIObjectContrib@@@Z` |
| 004847c0 | diff (111/159 bytes aligned 157) | `?GetStringTable@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAPAUILinkDataRO@@@Z` |
| 00484860 | diff (333/424 bytes aligned 550) | `?GetSymbolTableRO@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAPAUICOFFSymTabRO@@@Z` |
| 00484a10 | diff (234/321 bytes aligned 270) | `?GetSymbolTableRW@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAPAUICOFFSymTabRW@@@Z` |
| 00483590 | diff (1/24 bytes aligned 4) | `?ObjtkFromSzSymbol@?$CObjFileT@VIMAGE_FILE@@@@UAGJPAUILinkDataRO@@PA_K@Z` |
| 00483590 | diff (1/24 bytes aligned 4) | `?ObjtkFromSzSymbol@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJPAUILinkDataRO@@PA_K@Z` |
| 00484b60 | diff (112/116 bytes aligned 104) | `?SzRefForIsym@?$CObjFileT@VIMAGE_FILE_EX@@@@UAGJ_KPAPAUILinkDataRO@@@Z` |
| 00484de0 | diff (1/169 bytes aligned 2) | `?FInit@?$CObjFileT@VIMAGE_FILE_EX@@@@MAE_NPAVIMAGE@@PAXPAULIB@@PBGPBD_N5PAK@Z` |
| 00484e90 | diff (384/409 bytes aligned 238) | `?FInit@?$CObjFileT@VIMAGE_FILE_EX@@@@MAE_NHPAXPBG1PAVIMAGE@@KPAULIB@@1PBD_N5PAK@Z` |
| 00485030 | MATCH | `?FInitDummy@?$CObjFileT@VIMAGE_FILE_EX@@@@MAE_NXZ` |
| 004850d0 | diff (46/73 bytes aligned 22) | `?LoadStringTable@?$CObjFileT@VIMAGE_FILE_EX@@@@MAEXXZ` |
| 00484db0 | diff (133/39 bytes aligned 135) | `?FComdatIsec@?$CObjFileT@VIMAGE_FILE_EX@@@@MAE_NH@Z` |
| 00485120 | diff (209/283 bytes aligned 214) | `?ReadSectionHeaders@?$CObjFileT@VIMAGE_FILE_EX@@@@MAEXPAPAU_IMAGE_SECTION_HEADER@@@Z` |
| 004853d0 | diff (292/362 bytes aligned 246) | `?ReadSymbolTable@?$CObjFileT@VIMAGE_FILE_EX@@@@MAEPAU_IMAGE_SYMBOL_EX@@_N@Z` |
| 00483ac0 | diff (532/564 bytes aligned 674) | `?FIsecOffForRelocIsym@?$CObjFileT@VIMAGE_FILE_EX@@@@IAE_N_KPAHPAK@Z` |
| 00485060 | diff (57/103 bytes aligned 67) | `?FLoadSectionHeaderInfo@?$CObjFileT@VIMAGE_FILE_EX@@@@IAE_NPAU_IMAGE_SECTION_HEADER@@@Z` |
| 00485540 | diff (313/401 bytes aligned 220) | `?SzFuncFromSecOff@?$CObjFileT@VIMAGE_FILE_EX@@@@IAEXHKPAPAUILinkDataRO@@@Z` |
| 0045d8a0 | diff (23/45 bytes aligned 25) | `??_E?$CObjFileT@VIMAGE_FILE_EX@@@@UAEPAXI@Z` |
| 0045d8a0 | diff (23/45 bytes aligned 25) | `??_G?$CObjFileT@VIMAGE_FILE_EX@@@@UAEPAXI@Z` |
| 00493cb0 | diff (1/15 bytes aligned 2) | `??1?$COMRefPtr@UIObjectContrib@@@@QAE@XZ` |
| 00493cb0 | diff (1/15 bytes aligned 2) | `??1?$COMRefPtr@UILinkDataRO@@@@QAE@XZ` |
| 00493cb0 | diff (1/15 bytes aligned 2) | `??1?$COMRefPtr@UIEnumContrib@@@@QAE@XZ` |
| 0045d9f0 | MATCH | `?QueryInterface@CObjFileBase@@W3AGJABU_GUID@@PAPAX@Z` |
| 0045d9d0 | MATCH | `?Release@CObjFileBase@@W3AGKXZ` |
| 0045db10 | MATCH | `?Release@CImportObject@@W3AGKXZ` |
| 0045d9e0 | MATCH | `?AddRef@CObjFileBase@@W3AGKXZ` |
| 004836d0 | not in probe (inlined/dropped by LTCG) | `Init<IMAGE_FILE>` |
