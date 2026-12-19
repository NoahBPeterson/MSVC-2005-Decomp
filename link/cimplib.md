# cimplib.obj (src/link/cimplib.cpp)

link.exe's import-library generator (`CImplib`: /DEF and `lib /DEF` output, import descriptor / null thunk / export-directory members), plus Buffer, BufferDefaultAllocator, IMAGE::FSafeMSIL/FPureMSIL, EXTERNAL::FFunction/FPerAppDomain and a few helpers the compiler put in this object. 72 functions (including the ICF aliases), 0x419eb0..0x4218d0, first draft. **All 72 written and compiling; 7 MATCH** (ltcg.py, 2026-12-13).

## Build

    python3 tools/ltcg.py link.exe src/link/cimplib.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

All new classes/globals/prototypes are in the "local declarations: to merge into the shared headers" block at the top of cimplib.cpp (CImplib, Buffer, BufferAllocator, EXTERNAL, ST, IMAGE stand-in, THUNK_INFO, CV record structs, prototypes of other modules' functions).

## Notes / uncertainty

- Ghidra's C for this object is lossy: LTCG gave 40 of the functions custom conventions (this in edx/ecx, constants folded). Parameter order of the registers was inferred; the weakest reconstructions are **EmitThunk** (0x41f530), **EmitDllExportDirectory** (0x41bcb0), **BuildSectionHeader / BuildThunkSectionHeader** (0x41a230, the first argument of the original is a section cursor), **EmitDataAndRelocs** (its ImportData fill is only sketched) and **EmitMember(EXTERNAL*)** (the IMPORT_OBJECT_HEADER it builds is a guess).
- `FileWrite(fd, p, cb)` stands for the inlined `if (fCtrlCSignal) BadExitCleanup(); if (rgpfi[fd]->flags & 8) MappedWrite else BufferedWrite` pairs; FileSeek likewise. `FilePad(fd, 0)`: the second argument is unrecoverable.
- IMAGE is a stand-in with only the fields cimplib touches (rest through `IMG_*` offset macros): merge with the real IMAGE.
- The static `Buffer` inside `GenerateThunk(int, ...)` (0x4b3f3c, atexit destructor at 0x4a0670) shows as unbound: its dynamic initializer is not matched.
- Unresolved externals in the single-module link are the other modules' functions (expected until those modules are in the same /LTCG link).

## Functions

| VA | size | status | function |
|---|---|---|---|
| 0x00419eb0 | 48 | diff, diff aligned 17 | `?FIsASCIIString@@YG_NPBG@Z` |
| 0x00419ee0 | 85 | diff, diff aligned 17 | `?FIsANSIConvertible@@YG_NPBG@Z` |
| 0x00419f40 | 95 | diff, diff aligned 159 | `??0CImplib@@QAE@PAVIMAGE@@HPBGGK@Z` |
| 0x00419fa0 | 112 | diff, diff aligned 18 | `??1CImplib@@QAE@XZ` |
| 0x0041a010 | 544 | diff, diff aligned 377 | `?BuildRawDataFromExternTable@CImplib@@AAEXPAUBLK@@PAKKK@Z` |
| 0x0041a230 | 152 | diff, diff aligned 115 | `?BuildSectionHeader@@YGXPAU_IMAGE_SECTION_HEADER@@PAKPBDKGK@Z` |
| 0x0041a230 | 152 | diff, diff aligned 148 | `?BuildThunkSectionHeader@CImplib@@CGXPAU_IMAGE_SECTION_HEADER@@PAKPBDIGK@Z` |
| 0x0041a2d0 | 68 | diff, diff aligned 55 | `?CEATEntries@CImplib@@AAEKK@Z` |
| 0x0041a320 | 158 | diff, diff aligned 56 | `?CbCvExportSyms@CImplib@@ABEIXZ` |
| 0x0041a3c0 | 505 | diff, diff aligned 465 | `?CompleteLinkerMembers@CImplib@@AAEXXZ` |
| 0x0041a5c0 | 247 | diff, diff aligned 279 | `?CreateImportSymbols@CImplib@@AAEXPAK@Z` |
| 0x0041a6c0 | 735 | diff, diff aligned 795 | `?CsymCreateThunkSymbols@CImplib@@AAEKXZ` |
| 0x0041a9a0 | 1133 | diff, diff aligned 873 | `?DefLibMain@CImplib@@QAEHXZ` |
| 0x0041ae10 | 449 | diff, diff aligned 416 | `?EmitCvExportSyms@CImplib@@ABEXH@Z` |
| 0x0041afe0 | 1028 | diff, diff aligned 1309 | `?EmitDataAndRelocs@CImplib@@AAEX_NPAUImportData@@PAGGW4IMPORT_OBJECT_TYPE@@W4IMPORT_OBJECT_NAME_TYPE@@PBDI5II@Z` |
| 0x0041b3f0 | 437 | diff, diff aligned 381 | `?EmitDataCv@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041b5b0 | 483 | diff, diff aligned 401 | `?EmitDataCvThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041b7a0 | 283 | diff, diff aligned 306 | `?EmitDataHintName@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041b8c0 | 142 | diff, diff aligned 163 | `?EmitDataIATByName@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041b8c0 | 142 | diff, diff aligned 163 | `?EmitDataINTByName@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041b950 | 156 | diff, diff aligned 116 | `?EmitDataINTByOrdinal@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041b950 | 156 | diff, diff aligned 156 | `?EmitDataIATByOrdinal@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041b9f0 | 136 | diff, diff aligned 125 | `?EmitDataPlabel@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041ba80 | 120 | diff, diff aligned 60 | `?EmitDataText@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041bb00 | 423 | diff, diff aligned 429 | `?EmitDefLibExternals@CImplib@@AAEXAAVBuffer@@PAUStringTableUnique@@K@Z` |
| 0x0041bcb0 | 4229 | diff, diff aligned 5454 | `?EmitDllExportDirectory@CImplib@@AAEXKK_N@Z` |
| 0x0041cd40 | 389 | diff, diff aligned 337 | `?EmitExportDataFixups@CImplib@@AAEXHKKKK@Z` |
| 0x0041ced0 | 3150 | diff, diff aligned 3939 | `?EmitImportDescriptor@CImplib@@AAEXXZ` |
| 0x0041db20 | 1721 | diff, diff aligned 1691 | `?EmitLinkerMembers@CImplib@@AAEXK@Z` |
| 0x0041e1e0 | 365 | diff, diff aligned 427 | `?EmitMember@CImplib@@QAEXAAUIMPORT_OBJECT_HEADER@@PBD@Z` |
| 0x0041e350 | 418 | diff, diff aligned 382 | `?EmitMember@CImplib@@AAEXPAUEXTERNAL@@@Z` |
| 0x0041e500 | 1518 | diff, diff aligned 1903 | `?EmitNullImportDescriptor@CImplib@@AAEXXZ` |
| 0x0041eaf0 | 1872 | diff, diff aligned 2197 | `?EmitNullThunkData@CImplib@@AAEXXZ` |
| 0x0041f240 | 168 | diff, diff aligned 135 | `?EmitRelocsDebugAssoc@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041f2f0 | 106 | diff, diff aligned 28 | `?EmitRelocsIATByName@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041f2f0 | 106 | diff, diff aligned 106 | `?EmitRelocsINTByName@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041f360 | 175 | diff, diff aligned 227 | `?EmitRelocsPlabel@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041f410 | 281 | diff, diff aligned 250 | `?EmitRelocsThunk@CImplib@@AAEXPAUImportData@@PAEK@Z` |
| 0x0041f530 | 4078 | diff, diff aligned 5518 | `?EmitThunk@CImplib@@AAEXPBD_NK1G1PAU_IMAGE_ARCHIVE_MEMBER_HEADER@@PAU_IMAGE_FILE_HEADER@@PAU_IMAGE_SECTION_HEADER@@PAEPAUImportData@@@Z` |
| 0x00420520 | 123 | diff, diff aligned 87 | `?FEmitMembers@CImplib@@AAE_NXZ` |
| 0x004205a0 | 1221 | diff, diff aligned 2121 | `?GenerateSymbolTable@CImplib@@AAEXAAVBuffer@@PAUStringTableUnique@@PAKPAGKK2KKKAAUBLK@@@Z` |
| 0x00420a70 | 153 | diff, diff aligned 188 | `?GenerateThunk@CImplib@@QAEXABUIMPORT_OBJECT_HEADER@@PBD_NPAU_IMAGE_ARCHIVE_MEMBER_HEADER@@PAU_IMAGE_FILE_HEADER@@PAU_IMAGE_SECTION_HEADER@@PAEPAUImportData@@@Z` |
| 0x00420b10 | 274 | diff, diff aligned 159 | `?GenerateThunk@CImplib@@QAEXHABUIMPORT_OBJECT_HEADER@@_NPAU_IMAGE_ARCHIVE_MEMBER_HEADER@@PAU_IMAGE_FILE_HEADER@@PAU_IMAGE_SECTION_HEADER@@PAEPAUImportData@@@Z` |
| 0x00420c30 | 261 | diff, diff aligned 139 | `?GetDllFilename@CImplib@@AAEXXZ` |
| 0x00420d40 | 301 | diff, diff aligned 76 | `?GetThunkInfo@CImplib@@AAEX_N@Z` |
| 0x00420e70 | 162 | diff, diff aligned 51 | `?IdentifyAssignedOrdinals@CImplib@@AAEXXZ` |
| 0x00420f20 | 139 | diff, diff aligned 116 | `?Init@CImplib@@AAEXXZ` |
| 0x00420fb0 | 406 | diff, diff aligned 374 | `?MakeDllNames@CImplib@@AAEXPBG@Z` |
| 0x00421150 | 207 | MATCH | `?ReSortExportNamePtrs@CImplib@@CGXPAEPAKKK@Z` |
| 0x00421220 | 175 | diff, diff aligned 54 | `?SzExport@CImplib@@CGPBD_N0PBDPAI@Z` |
| 0x004212d0 | 82 | diff, diff aligned 32 | `?SzNullThunk@CImplib@@ABEPADXZ` |
| 0x00421330 | 223 | diff, diff aligned 297 | `?WriteArchive@CImplib@@AAEXKKK_N@Z` |
| 0x00421410 | 42 | diff, diff aligned 7 | `??$PvAlloc@G@@YGPAGI@Z` |
| 0x00421440 | 104 | diff, diff aligned 106 | `?InitImage@@YGXPAPAVIMAGE@@@Z` |
| 0x004214b0 | 61 | diff, diff aligned 60 | `?FileRead@@YGXHPAXI@Z` |
| 0x004214f0 | 39 | diff, diff aligned 4 | `?Ensure@Buffer@@QAEHJ@Z` |
| 0x00421520 | 213 | diff, diff aligned 28 | `?grow@Buffer@@IAEHJ@Z` |
| 0x00421600 | 36 | diff, diff aligned 37 | `?sgetl@@YGKPAK@Z` |
| 0x00421630 | 47 | diff, diff aligned 19 | `?FileTell@@YGJH@Z` |
| 0x00421660 | 38 | diff, diff aligned 4 | `??1Buffer@@QAE@XZ` |
| 0x00421690 | 35 | MATCH | `?GetDefaultAllocator@Buffer@@KGPAVBufferAllocator@@XZ` |
| 0x004216c0 | 38 | MATCH | `?Alloc@BufferDefaultAllocator@@UAEPAEJ@Z` |
| 0x004216f0 | 38 | MATCH | `?AllocZeroed@BufferDefaultAllocator@@UAEPAEJ@Z` |
| 0x00421720 | 23 | MATCH | `?DeAlloc@BufferDefaultAllocator@@UAEXPAE@Z` |
| 0x00421740 | 39 | diff, diff aligned 20 | `??0Buffer@@QAE@P6GXPAX00@Z0PAVBufferAllocator@@@Z` |
| 0x00421770 | 103 | diff, diff aligned 78 | `?Append@Buffer@@QAEHPAEJPAPAE@Z` |
| 0x004217e0 | 34 | diff, diff aligned 50 | `?Reserve@Buffer@@QAEHJPAPAE@Z` |
| 0x00421810 | 30 | diff, diff aligned 49 | `?PconICFPcon@@YGPAUCON@@PAU1@@Z` |
| 0x00421830 | 36 | MATCH | `?FSafeMSIL@IMAGE@@QBE_NXZ` |
| 0x00421860 | 36 | diff, diff aligned 9 | `?FPureMSIL@IMAGE@@QBE_NXZ` |
| 0x00421890 | 20 | diff, diff aligned 7 | `?FFunction@EXTERNAL@@QBE_NXZ` |
| 0x004218b0 | 20 | MATCH | `?FPerAppDomain@EXTERNAL@@QBE_NXZ` |
