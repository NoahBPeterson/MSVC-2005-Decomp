# incr.obj (link.exe 0x457e90-0x45db20)

First draft (2026-12-13). `src/link/incr.cpp`: all 100 functions written in address order; every function compiles and the module
links under /LTCG (ltcg.py: 15 of 104 bound functions MATCH; 15 of the 100 original rows).

Build:

    python3 tools/ltcg.py link.exe src/link/incr.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

Declarations the module needs (IMAGE, MOD, CON, EXTERNAL, ST, LIB, ... as offset-built records, the COM object-file classes,
prototypes of other modules' functions, file-local statics) are in the block at the top of incr.cpp headed "local declarations:
to merge into the shared headers". The records are built with `AT(offset, type, name)` so offsets and sizes follow the disassembly;
field names are guesses from use (only the offsets are confirmed).

| va | size | function | status | detail |
|---|---|---|---|---|
| 00457e90 | 128 | `?LapTime@CTickCount@@QAE_NPBG0@Z` | MATCH | CH |
| 00457f10 | 75 | `?AddPmodFromLibSearch@@YGXPAUMOD@@@Z` | diff | 2 diff  aligned 12  (ours 75 bytes, 24 vs 24 insns) |
| 00457f60 | 114 | `?FArgOnList@@YG_NPAUNAME_LIST@@PAUARGUMENT_LIST@@@Z` | MATCH | CH |
| 00457fe0 | 166 | `?AddArgToListOnHeap@@YGXPAUNAME_LIST@@PAUARGUMENT_LIST@@@Z` | diff | 6 diff  aligned 86  (ours 160 bytes, 66 vs 66 insns) |
| 00458090 | 114 | `?FUtf8ArgOnList@@YG_NPAUUTF8_NAME_LIST@@PAUUTF8_ARGUMENT_LIST@@@Z` | MATCH | CH |
| 00458110 | 160 | `?AddUtf8ArgToListOnHeap@@YGXPAUUTF8_NAME_LIST@@PAUUTF8_ARGUMENT_LIST@@@Z` | diff | 9 diff  aligned 98  (ours 160 bytes, 63 vs 66 insns) |
| 004581b0 | 112 | `?AddExtToList@@YGXPAULPEXT@@_NPAUEXTERNAL@@@Z` | diff | 0 diff  aligned 69  (ours 112 bytes, 32 vs 32 insns) |
| 00458220 | 68 | `?DelExtFromList@@YGXPAULPEXT@@PAUEXTERNAL@@@Z` | MATCH | CH |
| 00458270 | 85 | `?AddExtToModRefList@@YGXPAUMOD@@PAUEXTERNAL@@@Z` | diff | 9 diff  aligned 19  (ours 85 bytes, 25 vs 25 insns) |
| 004582d0 | 107 | `?RemoveAllRefsToPext@@YGXPAUEXTERNAL@@@Z` | diff | 0 diff  aligned 105  (ours 182 bytes, 33 vs 58 insns) |
| 00458340 | 47 | `?RemoveExtFromDefList@@YG_NPAUMOD@@PAUEXTERNAL@@@Z` | MATCH | CH |
| 00458370 | 130 | `?RemovePrevDefn@@YGXPAUEXTERNAL@@@Z` | diff | 7 diff  aligned 65  (ours 128 bytes, 40 vs 54 insns) |
| 00458400 | 259 | `?ProcessUndefinedExternals@@YGXPAVIMAGE@@@Z` | diff | 0 diff  aligned 156  (ours 256 bytes, 78 vs 92 insns) |
| 00458510 | 264 | `?IsExpObj@@YG_NPBG@Z` | diff | 2 diff  aligned 8  (ours 266 bytes, 77 vs 78 insns) |
| 00458620 | 60 | `?PargFindSz@@YGPAUARGUMENT_LIST@@PBGPAUNAME_LIST@@@Z` | MATCH | CH |
| 00458660 | 124 | `?AddToModList@@YGPAUARGUMENT_LIST@@PAU1@G@Z` | diff | 7 diff  aligned 22  (ours 124 bytes, 32 vs 37 insns) |
| 004586e0 | 550 | `?FExtractedMembersModified@LIB@@QAE_NPAVIMAGE@@PAUARGUMENT_LIST@@@Z` | diff | 7 diff  aligned 458  (ours 630 bytes, 183 vs 214 insns) |
| 00458910 | 363 | `?ProcessFileArg@@YG_NPAUARGUMENT_LIST@@GAAVTIME64@@KKPBG_N3PA_N4PAVIMAGE@@PAULIB@@@Z` | diff | 8 diff  aligned 383  (ours 420 bytes, 125 vs 151 insns) |
| 00458a80 | 1007 | `?InitModFileList@@YGXPAVIMAGE@@PA_N111PAUNAME_LIST@@_N@Z` | diff | 9 diff  aligned 868  (ours 1052 bytes, 308 vs 320 insns) |
| 00458e70 | 314 | `?DoPass2PMOD@@YGXPAUMOD@@_N@Z` | diff | 9 diff  aligned 203  (ours 304 bytes, 95 vs 97 insns) |
| 00458fb0 | 99 | `?ForceDoPass2PMOD@@YGXPAUMOD@@_N@Z` | diff | 5 diff  aligned 56  (ours 96 bytes, 36 vs 37 insns) |
| 00459020 | 96 | `?DetermineTimeStamps@@YGXXZ` | diff | 0 diff  aligned 34  (ours 98 bytes, 37 vs 37 insns) |
| 00459080 | 86 | `?AssignWeakDefinition@@YGXPAUEXTERNAL@@0PAUST@@@Z` | diff | 1 diff  aligned 48  (ours 90 bytes, 28 vs 29 insns) |
| 004590e0 | 474 | `?ResolveExistingWeakAndLazyExterns@@YGXPAVIMAGE@@@Z` | diff | 3 diff  aligned 374  (ours 506 bytes, 139 vs 151 insns) |
| 004592c0 | 228 | `?ResolveWeakExterns@@YGXPAVIMAGE@@@Z` | diff | 6 diff  aligned 147  (ours 224 bytes, 67 vs 77 insns) |
| 004593b0 | 211 | `?CThunks@IMAGE@@QAEKXZ` | diff | 9 diff  aligned 165  (ours 192 bytes, 78 vs 69 insns) |
| 00459490 | 275 | `?PconCreateJmpTbl@JmpTblMgr@@QAEPAUCON@@PAVIMAGE@@PAUGRP@@K@Z` | diff | 6 diff  aligned 206  (ours 291 bytes, 77 vs 80 insns) |
| 004595b0 | 93 | `?PconCreateJumpTable@IMAGE@@AAEPAUCON@@XZ` | diff | 3 diff  aligned 106  (ours 113 bytes, 39 vs 43 insns) |
| 00459610 | 180 | `?BuildThunkMap@JmpTblMgr@@QAEXPBXPAPAKKPAVIMAGE@@@Z` | diff | 8 diff  aligned 250  (ours 180 bytes, 61 vs 63 insns) |
| 004596d0 | 82 | `?CompressSecMap@@YGXPAUSO@@GG@Z` | diff | 5 diff  aligned 35  (ours 83 bytes, 33 vs 34 insns) |
| 00459730 | 107 | `?PconNearestJmpTbl@JmpTblMgr@@QAEPAUCON@@K@Z` | diff | 9 diff  aligned 17  (ours 107 bytes, 47 vs 47 insns) |
| 004597a0 | 1304 | `?WriteJumpTable@JmpTblMgr@@QAEXPAVIMAGE@@PAPAKPAKPAPAUSO@@PAG@Z` | diff | 0 diff  aligned 1215  (ours 1136 bytes, 402 vs 355 insns) |
| 00459cc0 | 1690 | `?UpdateJumpTable@JmpTblMgr@@QAEXPAVIMAGE@@PAPAKPAKPAPAUSO@@PAG@Z` | diff | 5 diff  aligned 1387  (ours 1312 bytes, 500 vs 414 insns) |
| 0045a360 | 50 | `?PmodFindPrevPMOD@@YGPAUMOD@@PAU1@@Z` | diff | 3 diff  aligned 23  (ours 48 bytes, 19 vs 24 insns) |
| 0045a3a0 | 60 | `?PconFindOldPMOD@@YGPAUCON@@PAUMOD@@PAU1@@Z` | diff | 1 diff  aligned 22  (ours 68 bytes, 24 vs 26 insns) |
| 0045a3e0 | 169 | `?ZeroPCONSpace@@YGXPAUCON@@E@Z` | diff | 8 diff  aligned 86  (ours 169 bytes, 57 vs 61 insns) |
| 0045a490 | 193 | `?FreePCONSpace@@YGXPAUCON@@0PAVIMAGE@@@Z` | diff | 1 diff  aligned 73  (ours 192 bytes, 70 vs 72 insns) |
| 0045a560 | 129 | `?OverflowInPCON@@YGXPAUCON@@0PAVIMAGE@@@Z` | diff | 4 diff  aligned 160  (ours 128 bytes, 55 vs 53 insns) |
| 0045a5f0 | 104 | `?GrowPCON@@YGXPAUCON@@0@Z` | diff | 6 diff  aligned 112  (ours 104 bytes, 43 vs 43 insns) |
| 0045a660 | 220 | `?FindSlotForPCON@@YGXPAVIMAGE@@PAUCON@@@Z` | diff | 0 diff  aligned 148  (ours 220 bytes, 83 vs 88 insns) |
| 0045a740 | 214 | `?FreePMOD@@YGXPAVIMAGE@@PAUMOD@@@Z` | diff | 7 diff  aligned 239  (ours 192 bytes, 79 vs 80 insns) |
| 0045a820 | 634 | `?AllocSpaceForImportPCON@@YGXPAVIMAGE@@PAUCON@@_N@Z` | diff | 3 diff  aligned 222  (ours 636 bytes, 181 vs 188 insns) |
| 0045aaa0 | 453 | `?CalcPtrsPMOD@@YGXPAUMOD@@0PAVIMAGE@@@Z` | diff | 7 diff  aligned 408  (ours 464 bytes, 144 vs 154 insns) |
| 0045ac70 | 528 | `?IncrCalcPtrs@@YGXPAVIMAGE@@@Z` | diff | 4 diff  aligned 458  (ours 609 bytes, 154 vs 159 insns) |
| 0045ae80 | 341 | `?CollectWeakAndLazyExterns@@YGXPAUMOD@@PAVIMAGE@@@Z` | diff | 1 diff  aligned 349  (ours 343 bytes, 100 vs 100 insns) |
| 0045afe0 | 139 | `?RemoveReferencesPMOD@@YGXPAUMOD@@@Z` | diff | 2 diff  aligned 177  (ours 156 bytes, 54 vs 55 insns) |
| 0045b070 | 190 | `?MarkSymbolsUndefinedPMOD@@YGXPAVIMAGE@@PAUMOD@@@Z` | diff | 9 diff  aligned 394  (ours 334 bytes, 72 vs 108 insns) |
| 0045b130 | 154 | `?MarkSymbols@@YGXPAVIMAGE@@@Z` | diff | 9 diff  aligned 115  (ours 164 bytes, 55 vs 62 insns) |
| 0045b1d0 | 119 | `?ChckExtSym@@YG?AW4ERRINC@@PBDKGPAUEXTERNAL@@_N@Z` | diff | 6 diff  aligned 61  (ours 112 bytes, 38 vs 39 insns) |
| 0045b250 | 92 | `?IncrAllocCommonPMOD@@YGXPAUMOD@@PAVIMAGE@@@Z` | diff | 5 diff  aligned 83  (ours 92 bytes, 35 vs 38 insns) |
| 0045b2b0 | 66 | `?IncrAllocateCommon@@YGXPAVIMAGE@@@Z` | diff | 4 diff  aligned 38  (ours 66 bytes, 24 vs 26 insns) |
| 0045b300 | 698 | `?CollectIDL@@YGXPAVIMAGE@@@Z` | diff | 4 diff  aligned 829  (ours 624 bytes, 218 vs 222 insns) |
| 0045b5c0 | 422 | `?IncrPass1@IMAGE@@QAEXXZ` | diff | 8 diff  aligned 279  (ours 425 bytes, 116 vs 119 insns) |
| 0045b770 | 198 | `?FRefByModFilesOnly@@YG_NPAUEXTERNAL@@PAUST@@PAK@Z` | diff | 5 diff  aligned 76  (ours 206 bytes, 68 vs 70 insns) |
| 0045b840 | 61 | `?CheckIfMovedDataRefByModFiles@@YGXPAUST@@PAK@Z` | diff | 9 diff  aligned 18  (ours 69 bytes, 23 vs 29 insns) |
| 0045b880 | 45 | `?ReleaseMovedDataRefList@@YGXXZ` | diff | 9 diff  aligned 21  (ours 56 bytes, 19 vs 20 insns) |
| 0045b8b0 | 208 | `?UpdateDebugDir@@YGXPAVIMAGE@@@Z` | diff | 7 diff  aligned 184  (ours 64 bytes, 67 vs 32 insns) |
| 0045b980 | 693 | `?UpdateImgHdrsAndComment@@YGXPAVIMAGE@@_N@Z` | diff | 3 diff  aligned 641  (ours 384 bytes, 201 vs 119 insns) |
| 0045bc40 | 281 | `?IncrInit@IMAGE@@QAEXXZ` | diff | 1 diff  aligned 313  (ours 272 bytes, 88 vs 86 insns) |
| 0045bd60 | 2152 | `?IncrBuildImage@@YGHPAPAVIMAGE@@PAK@Z` | diff | 7 diff  aligned 1563  (ours 2166 bytes, 557 vs 570 insns) |
| 0045c5d0 | 628 | `?CleanUp@@YGHPAPAVIMAGE@@PAK@Z` | diff | 0 diff  aligned 575  (ours 576 bytes, 201 vs 184 insns) |
| 0045c850 | 165 | `?SaveExportInfo@@YGXPBGPAUEXPINFO@@@Z` | diff | 8 diff  aligned 110  (ours 160 bytes, 61 vs 62 insns) |
| 0045c900 | 161 | `?FExportsChanged@@YG_NPAUEXPINFO@@_N@Z` | diff | 3 diff  aligned 84  (ours 144 bytes, 67 vs 67 insns) |
| 0045c9b0 | 520 | `?FExpFileChanged@@YG_NPAUEXPINFO@@@Z` | diff | 1 diff  aligned 306  (ours 464 bytes, 167 vs 152 insns) |
| 0045cbc0 | 210 | `?WriteFpoRecordsToPdb@@YGXPAUFPOI@@@Z` | diff | 8 diff  aligned 39  (ours 211 bytes, 75 vs 79 insns) |
| 0045cca0 | 787 | `?FVerifyDirectivesPMOD@@YG_NPAVIMAGE@@PAUMOD@@PAUNAME_LIST@@@Z` | diff | 0 diff  aligned 878  (ours 688 bytes, 215 vs 199 insns) |
| 0045cfc0 | 60 | `?MarkExtern_FuncFixup@@YGXPBDPAVIMAGE@@PAUCON@@@Z` | diff | 9 diff  aligned 51  (ours 60 bytes, 23 vs 23 insns) |
| 0045d000 | 147 | `?WalkRefPext@@YGXPAUEXTERNAL@@PAVIMAGE@@@Z` | diff | 3 diff  aligned 78  (ours 144 bytes, 54 vs 59 insns) |
| 0045d0a0 | 145 | `?WalkRefListPMOD@@YGXPAUMOD@@PAVIMAGE@@@Z` | diff | 1 diff  aligned 106  (ours 144 bytes, 50 vs 54 insns) |
| 0045d140 | 617 | `?MarkAllRefPMODs@@YGXPAVIMAGE@@@Z` | diff | 8 diff  aligned 501  (ours 697 bytes, 202 vs 233 insns) |
| 0045d3b0 | 131 | `?AnyUnrefLibMods@@YG_NPAVIMAGE@@@Z` | diff | 0 diff  aligned 189  (ours 128 bytes, 55 vs 60 insns) |
| 0045d440 | 41 | `?RecordSymDef@@YGXPAPAUSYM_DEF@@PAUEXTERNAL@@PAUMOD@@@Z` | MATCH | CH |
| 0045d470 | 22 | `?FindPmodDefiningSym@@YGPAUMOD@@PAUSYM_DEF@@PAUEXTERNAL@@@Z` | MATCH | CH |
| 0045d490 | 540 | `?MultDefFound@@YGXPAVIMAGE@@PAULIB@@PAULPEXT@@@Z` | diff | 0 diff  aligned 497  (ours 596 bytes, 172 vs 192 insns) |
| 0045d6b0 | 86 | `?CheckForMultDefns@@YGXPAVIMAGE@@PAULPEXT@@@Z` | diff | 8 diff  aligned 112  (ours 105 bytes, 29 vs 36 insns) |
| 0045d710 | 116 | `?NoRefsByCmdLineObjs@@YG_NPAUEXTERNAL@@@Z` | diff | 8 diff  aligned 37  (ours 116 bytes, 37 vs 41 insns) |
| 0045d790 | 75 | `?AddExtToMultDefList@@YGXPAUEXTERNAL@@@Z` | diff | 9 diff  aligned 41  (ours 75 bytes, 29 vs 34 insns) |
| 0045d7e0 | 52 | `?append@?$Array@PAUARGUMENT_LIST@@@@QAEHABQAUARGUMENT_LIST@@@Z` | MATCH | CH |
| 0045d820 | 59 | `??0?$Array@PAG@@QAE@I@Z` | diff | 8 diff  aligned 39  (ours 73 bytes, 22 vs 26 insns) |
| 0045d860 | 59 | `?append@?$Array@K@@QAEHABK@Z` | diff | 7 diff  aligned 36  (ours 59 bytes, 23 vs 24 insns) |
| 0045d860 | 59 | `?append@?$Array@PAG@@QAEHABQAG@Z` | diff | (shared body with another symbol at this address) |
| 0045d860 | 59 | `?append@?$Array@PAUCON@@@@QAEHABQAUCON@@@Z` | diff | (shared body with another symbol at this address) |
| 0045d8a0 | 45 | `??_E?$CObjFileT@VIMAGE_FILE_EX@@@@UAEPAXI@Z` | diff | 3 diff  aligned 18  (ours 53 bytes, 15 vs 16 insns) |
| 0045d8a0 | 45 | `??_G?$CObjFileT@VIMAGE_FILE_EX@@@@UAEPAXI@Z` | diff | 3 diff  aligned 18  (ours 53 bytes, 15 vs 16 insns) |
| 0045d8d0 | 202 | `?setSize@?$Array@PAUARGUMENT_LIST@@@@QAEHI@Z` | diff | 6 diff  aligned 112  (ours 202 bytes, 64 vs 62 insns) |
| 0045d9a0 | 47 | `??$PvAlloc@UBASE_RELOC@@@@YGPAUBASE_RELOC@@I@Z` | diff | 2 diff  aligned 7  (ours 47 bytes, 16 vs 16 insns) |
| 0045d9d0 | 10 | `?Release@CObjFileBase@@W3AGKXZ` | MATCH | CH |
| 0045d9e0 | 10 | `?AddRef@CObjFileBase@@W3AGKXZ` | MATCH | CH |
| 0045d9f0 | 10 | `?QueryInterface@CObjFileBase@@W3AGJABU_GUID@@PAPAX@Z` | MATCH | CH |
| 0045da00 | 30 | `?IncrInit@?$CObjFileT@VIMAGE_FILE@@@@UAEXK@Z` | MATCH | CH |
| 0045da00 | 30 | `?IncrInit@?$CObjFileT@VIMAGE_FILE_EX@@@@UAEXK@Z` | MATCH | (shared body with another symbol at this address) |
| 0045da20 | 14 | `?AddRef@CObjFileBase@@UAGKXZ` | MATCH | CH |
| 0045da30 | 126 | `?QueryInterface@CObjFileBase@@UAGJABU_GUID@@PAPAX@Z` | diff | 0 diff  aligned 86  (ours 130 bytes, 47 vs 49 insns) |
| 0045dab0 | 45 | `??_E?$CObjFileT@VIMAGE_FILE@@@@UAEPAXI@Z` | diff | 3 diff  aligned 18  (ours 53 bytes, 15 vs 16 insns) |
| 0045dab0 | 45 | `??_ECImportObject@@UAEPAXI@Z` | diff | 3 diff  aligned 18  (ours 53 bytes, 15 vs 16 insns) |
| 0045dab0 | 45 | `??_G?$CObjFileT@VIMAGE_FILE@@@@UAEPAXI@Z` | diff | 3 diff  aligned 18  (ours 53 bytes, 15 vs 16 insns) |
| 0045dab0 | 45 | `??_GCImportObject@@UAEPAXI@Z` | diff | 3 diff  aligned 18  (ours 53 bytes, 15 vs 16 insns) |
| 0045dae0 | 43 | `?IncrInit@CImportObject@@UAEXK@Z` | diff | 3 diff  aligned 13  (ours 43 bytes, 12 vs 12 insns) |
| 0045db10 | 10 | `?Release@CImportObject@@W3AGKXZ` | diff | compiler-generated (no separate source) |
| 0045db20 | 52 | `?FThunkLibs@IMAGE@@QBE_NXZ` | diff | 6 diff  aligned 10  (ours 52 bytes, 17 vs 20 insns) |

## Blockers / notes

- Struct layouts are inferred from this module only: many fields are `fXX`/guesses; confirm against other modules.
- Two enumerators are modelled by hand: `ENM_MOD_EXT` (symbol.obj `InitEnmModExt` 0x495500 is a real function; here a forceinline helper) and the HT enumeration push/pop (`PushHtEnum`).
- ILINKINFO tables (0x4019c4 x86, 0x401a68 IA64) and the IID globals are declared `extern` only (unresolved in a probe link).
- FExtractedMembersModified, InitModFileList, ProcessFileArg: Ghidra mixed the register and stack parameters; argument roles were reassigned from the code and may be permuted.
- CollectIDL is written from vtable slots (COM calls); slot meanings are guesses.
- IncrBuildImage: the EXPINFO (edi), several string arguments passed in registers, and the exact flow are approximate (aligned 1563 of 2152).
- File statics (no public names) 0x49e370/0x49eb90 (EH funclets) and 0x4a0a30/0x4a0a50 (atexit destructors of FVerifyDirectivesPMOD's function statics) are not written separately.
