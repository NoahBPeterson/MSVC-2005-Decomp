# link.exe dump.obj (0x43c250-0x449606)

First-draft C++ of the DUMPBIN-style dumper in `src/link/dump.cpp` (83 functions, all in address order, `// @ 0x<va>` before each).
Local declarations (structs, PDB/DBI interface stubs, prototypes of other modules, unnamed globals) are in the block at the top of dump.cpp, to be merged into link.h; no shared header was edited.

Build check:

    python3 tools/ltcg.py link.exe src/link/dump.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

Result: 83 of 83 written, 83 compiling, 8 MATCH. 8 file-local statics are unbound (they inline into callers in the original): SzFileCharacteristic, SzDllNameFromRva, PrintSzAtFo, PrintTimeDateStamp, IsecFromVa, SzHexBytes, PvReadDbgTable, the rgexport static initializer.

## Per-function status

| VA | function | status |
|---|---|---|
| 0x0043c250 | `?FDftObject@@YG_NXZ` | diff (ours 24 bytes of 24) |
| 0x0043c270 | `?DumperUsage@@YGXXZ` | diff (ours 28 bytes of 28) |
| 0x0043c290 | `?ProcessDumperSwitches@@YGXXZ` | diff (ours 2920 bytes of 2732) |
| 0x0043cd40 | `?SzCoffMachine@@YGPBGG@Z` | diff (ours 325 bytes of 317) |
| 0x0043ce80 | `?ReadOptionalHeader@@YGXPAUDUMPSTATE@@@Z` | diff (ours 384 bytes of 449) |
| 0x0043d050 | `?DumpFileType@@YGX_N@Z` | diff (ours 128 bytes of 256) |
| 0x0043d150 | `?ReadSectionHeaders@@YGXPAUDUMPSTATE@@KK@Z` | diff (ours 144 bytes of 292) |
| 0x0043d280 | `?DumpAnonObjHeader@@YGXABUANON_OBJECT_HEADER2@@@Z` | diff (ours 176 bytes of 197) |
| 0x0043d350 | `?DumpHeaders@@YGXPAUDUMPSTATE@@@Z` | diff (ours 1520 bytes of 1932) |
| 0x0043dae0 | `?LoadStrings@@YGXPAUDUMPSTATE@@PBGK@Z` | diff (ours 80 bytes of 91) |
| 0x0043db40 | `?DumpSectionHeader@@YGXPBUDUMPSTATE@@HPAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 1728 bytes of 1848) |
| 0x0043e280 | `?cmpPfixupPfixupRva@@YAHPBX0@Z` | MATCH |
| 0x0043e2a0 | `?ComparePsym@@YAHPBX0@Z` | diff (ours 64 bytes of 67) |
| 0x0043e2f0 | `?BuildDumpSymbolTable@@YGXPAUDUMPSTATE@@H_K@Z` | diff (ours 532 bytes of 520) |
| 0x0043e500 | `?PsymDisasmLookup@@YGPAU_IMAGE_SYMBOL_EX@@PBUDUMPSTATE@@_K_NPA_K@Z` | diff (ours 176 bytes of 209) |
| 0x0043e5e0 | `?FDisasmSection@@YG_NPAUDUMPSTATE@@GPAU_IMAGE_SECTION_HEADER@@H_KPBEK@Z` | diff (ours 384 bytes of 386) |
| 0x0043e770 | `?DumpNamePsym@@YGXPBGPAU_IMAGE_SYMBOL_EX@@@Z` | diff (ours 115 bytes of 115) |
| 0x0043e7f0 | `?FLsnIbFromRva@@YG_NPBUDUMPSTATE@@KPAGPAK@Z` | diff (ours 98 bytes of 94) |
| 0x0043e850 | `?RvaMapToSrc@@YGKPBUDUMPSTATE@@K@Z` | diff (ours 140 bytes of 140) |
| 0x0043e8e0 | `?FPrintSymbolName@@YG_NPBUDUMPSTATE@@PBGK@Z` | diff (ours 330 bytes of 330) |
| 0x0043ea30 | `?FIsSymbolName@@YG_NPBUDUMPSTATE@@KPBD@Z` | diff (ours 320 bytes of 327) |
| 0x0043eb80 | `?FWithinSection@@YG_NABU_IMAGE_SECTION_HEADER@@K@Z` | diff (ours 24 bytes of 23) |
| 0x0043eba0 | `?DumpRawData@@YGXPAUDUMPSTATE@@_KPBEK@Z` | diff (ours 944 bytes of 1224) |
| 0x0043f070 | `?DumpFpoData@@YGXPBUDUMPSTATE@@KKK@Z` | diff (ours 304 bytes of 503) |
| 0x0043f270 | `?DumpOmap@@YGXPBUDUMPSTATE@@KK_NK@Z` | diff (ours 224 bytes of 394) |
| 0x0043f400 | `?DumpFixup@@YGXPBUDUMPSTATE@@KKK@Z` | diff (ours 240 bytes of 438) |
| 0x0043f5c0 | `?DumpDebugData@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@K@Z` | diff (ours 352 bytes of 656) |
| 0x0043f850 | `?DumpDebugDirectory@@YGXPAU_IMAGE_DEBUG_DIRECTORY@@@Z` | diff (ours 896 bytes of 1316) |
| 0x0043fd80 | `?DumpDebugDirectories@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 208 bytes of 489) |
| 0x0043ff70 | `?DumpDirectives@@YGXKK@Z` | diff (ours 448 bytes of 629) |
| 0x004401f0 | `?PImgSectHdrFromRva@@YGPAU_IMAGE_SECTION_HEADER@@PBUDUMPSTATE@@K@Z` | diff (ours 64 bytes of 69) |
| 0x00440240 | `?SzFromFo@@YGPADHK@Z` | diff (ours 128 bytes of 437) |
| 0x00440400 | `?DumpDependencies@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 208 bytes of 627) |
| 0x00440680 | `?DumpDelayLoadDependencies@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 256 bytes of 666) |
| 0x00440920 | `?DumpExports@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff; also one wrong callee (Fatal vs FPrintSymbolName); C++ EH state not reproduced |
| 0x00441360 | `?DumpHintWord@@YGXPBUDUMPSTATE@@K@Z` | diff (ours 176 bytes of 374) |
| 0x004414e0 | `?DumpImports@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 1440 bytes of 2895) |
| 0x00442030 | `?DumpComHeader@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 448 bytes of 578) |
| 0x00442280 | `?DumpDelayLoadImports@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 1696 bytes of 3870) |
| 0x004431a0 | `?DumpLoadConfig@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 1680 bytes of 2375) |
| 0x00443af0 | `?DumpTLS@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 768 bytes of 1255) |
| 0x00443fe0 | `?DumpBaseRelocations@@YGXPAUDUMPSTATE@@PAU_IMAGE_BASE_RELOCATION@@PAGPBE@Z` | diff (ours 624 bytes of 688) |
| 0x00444290 | `?DumpRelocations@@YGXPBUDUMPSTATE@@PAU_IMAGE_SECTION_HEADER@@KPBEKW4RCT@@H@Z` | diff (ours 1008 bytes of 1133) |
| 0x00444700 | `?DumpLinenumbers@@YGXPBUDUMPSTATE@@KFPAU_IMAGE_SECTION_HEADER@@@Z` | diff (ours 448 bytes of 576) |
| 0x00444940 | `?ExtractImplibExports@@YGXPBUDUMPSTATE@@PAEKH@Z` | diff (ours 297 bytes of 293) |
| 0x00444a70 | `?DumpSections@@YGXPAUDUMPSTATE@@_N@Z` | diff; wrong callee at +b05 (DumpImports vs DumpTLS: the Imports/DelayImports branch order differs) |
| 0x00445c30 | `?ConvertRgImgSymToRgImgSymEx@@YGXPAU_IMAGE_SYMBOL@@KPAU_IMAGE_SYMBOL_EX@@@Z` | diff (ours 245 bytes of 245) |
| 0x00445d30 | `?FetchNextSymbol@@YGPAU_IMAGE_SYMBOL_EX@@PAPAU1@@Z` | diff (ours 144 bytes of 192) |
| 0x00445df0 | `?DumpSecContribMap@@YGXPBUDUMPSTATE@@@Z` | diff (ours 256 bytes of 309) |
| 0x00445f30 | `?DumpSymbolMap@@YGXPBUDUMPSTATE@@@Z` | diff (ours 352 bytes of 440) |
| 0x004460f0 | `?SzClass@@YGPBGPAU_IMAGE_SYMBOL_EX@@@Z` | diff (ours 488 bytes of 488) |
| 0x004462e0 | `?DumpSymbolInfo@@YGXPAU_IMAGE_SYMBOL_EX@@PAGI@Z` | diff (ours 640 bytes of 648) |
| 0x00446570 | `?DumpSymbolTableEntry@@YGXPAU_IMAGE_SYMBOL_EX@@@Z` | diff (ours 96 bytes of 103) |
| 0x004465e0 | `?DumpComdatSelection@@YGXPAT_IMAGE_AUX_SYMBOL_N@@PAU_IMAGE_SYMBOL_EX@@@Z` | diff (ours 256 bytes of 256) |
| 0x004466e0 | `?DumpFunctionAuxSym@@YGXPAT_IMAGE_AUX_SYMBOL_N@@@Z` | MATCH |
| 0x00446700 | `?DumpPerAppDomainAuxSym@@YGXPAT_IMAGE_AUX_SYMBOL_N@@PAU_IMAGE_SYMBOL_EX@@@Z` | diff (ours 16 bytes of 39) |
| 0x00446730 | `?DumpAuxSymbolTableEntry@@YGXPBUDUMPSTATE@@PAU_IMAGE_SYMBOL_EX@@GPAT_IMAGE_AUX_SYMBOL_EX@@1@Z` | diff (ours 864 bytes of 922) |
| 0x00446ad0 | `?DumpCoffSymbols@@YGXPBUDUMPSTATE@@@Z` | diff (ours 359 bytes of 295) |
| 0x00446c00 | `?ReadStringsAndSymbols@@YGXPAUDUMPSTATE@@HPBG@Z` | diff (ours 172 bytes of 128) |
| 0x00446c80 | `?InitializeDumpstateFromHeader@@YGXPAUDUMPSTATE@@ABULinkerInputFileHeaderInfo@@PAK@Z` | MATCH |
| 0x00446d20 | `?DumpCOFFObject@@YGXABULinkerInputFileHeaderInfo@@_NPBG@Z` | diff (ours 256 bytes of 264) |
| 0x00446e30 | `?DumpMemberHeader@@YGXPAULIB@@U_IMAGE_ARCHIVE_MEMBER_HEADER@@K@Z` | diff (ours 800 bytes of 880) |
| 0x004471a0 | `?DumpSpecialLinkerInterfaceMembers@@YGXPAULIB@@@Z` | diff (ours 1600 bytes of 1853) |
| 0x004478e0 | `?DumpImportObject@@YGXHABUIMPORT_OBJECT_HEADER@@@Z` | diff (ours 816 bytes of 1004) |
| 0x00447cd0 | `?DumpObjectFile@@YGX_NPBG@Z` | diff (ours 280 bytes of 208) |
| 0x00447da0 | `?DumpArchiveMembers@@YGXPAULIB@@PBG@Z` | diff (ours 128 bytes of 155) |
| 0x00447e40 | `?DumpArchiveExports@@YGXXZ` | diff (ours 160 bytes of 158) |
| 0x00447ee0 | `?DumpArchive@@YGXPBG@Z` | diff (ours 80 bytes of 103) |
| 0x00447f50 | `?LoadCoffSymbolTable@@YGXPAUDUMPSTATE@@KPBG@Z` | diff (ours 96 bytes of 238) |
| 0x00448040 | `?SzErrorFromEc@@YGPBGW4PDBErrors@@PAGI@Z` | MATCH |
| 0x004480f0 | `?DumpNotifyDebugDir@@YAXPAXHPBU_IMAGE_DEBUG_DIRECTORY@@@Z` | diff (ours 272 bytes of 348) |
| 0x00448250 | `?DumpNotifyOpenDBG@@YAXPAXPBGW4PDBErrors@@1@Z` | diff (ours 159 bytes of 154) |
| 0x004482f0 | `?DumpNotifyOpenPDB@@YAXPAXPBGW4PDBErrors@@1@Z` | MATCH |
| 0x00448380 | `?PfnDumpQueryCallback@@YAP6AHXZPAXW4POVC@@@Z` | MATCH |
| 0x004483b0 | `?InitializeDumpstateFromFile@@YGXPAUDUMPSTATE@@PBG_KK@Z` | diff (ours 720 bytes of 1031) |
| 0x004487c0 | `?FreeDumpstate@@YGXPAUDUMPSTATE@@@Z` | MATCH |
| 0x00448890 | `?DumpDebugFile@@YGXPBG@Z` | diff (ours 1520 bytes of 1524) |
| 0x00448e90 | `?DumpPeFile@@YGXPBG@Z` | diff; Fatal vs DumpFileType ordering |
| 0x00449060 | `?DumpFile@@YGXPBG@Z` | diff; Fatal vs DumpPeFile ordering |
| 0x00449310 | `?DumperMain@@YGHHQAPAG@Z` | diff; BadExitCleanup/Fatal callee order |
| 0x004494c0 | `??0?$Array@UEXPORT@@@@QAE@I@Z` | diff (ours 64 bytes of 82) |
| 0x00449520 | `?setSize@?$Array@UEXPORT@@@@QAEHI@Z` | diff (ours 208 bytes of 211) |
| 0x00449600 | `?VerifyPrintf@@YAHW4VerifyPrefix@@PBGZZ` | MATCH |

## Known gaps and guesses

- DumpExports: the original has C++ EH state (ExceptionList registration); not reproduced.
- DumpSections: the order of the PE branches (imports vs delay imports vs load config) was reconstructed from Ghidra and differs from the original in places; the BASE RELOCATIONS page-buffer loop is approximate.
- DumpPeFile, DumpFile, DumperMain: callee order differs where the original inlines Fatal/BadExitCleanup paths.
- Several unnamed globals have names of my own: szStringTable 0x4a832c, cbStringTable 0x4a8328, fStringsLoaded 0x4a624b, fRawPerLineZero 0x4a6283, cbFileDump 0x4a8330, symFetched 0x4b3ed4, rgexport 0x4b2d6c, fStringsFree/fSymFree1/fSymFree2 0x4b2b21-23.
- DBI/PDB/DBG/GSI interfaces list only the vtable slots dump.obj calls (slot numbers from the disassembly); the other slots are placeholders.
- Buffer in DumpImportObject is a local stand-in for link.exe's Buffer class (0x421660/0x421740).
- DumpDbgFunctionTable (pdata.obj) takes register arguments; its argument order here is a guess from DumpDebugFile's call site.
- InitializeDumpstateFromFile: the section-map walk (rgibLsn when OMAP-from is present) is approximate.
