# link.obj (src/link/link.cpp)


link.exe image building: 66 functions, 0x464b30..0x46bc3a (28,489 bytes). First draft: all 66 written in address order and
compiling; **5 MATCH** (AddLongBranchRegion, FreeLongBranchRegions, BaseRelocAddrCompare, cmpPmodOffCompare, CloseReproDir).

## Build

    python3 tools/ltcg.py link.exe src/link/link.cpp --all-internal --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

No probe file is needed. All new types (IMAGE with ~120 named fields at their offsets, SEC, GRP, CON, EXTERNAL, ST, MOD, LIB,
the list/array types), the globals and the prototypes of other modules are in the block at the top of link.cpp headed
"local declarations: to merge into the shared headers"; field offsets are checked with C_ASSERT(FIELD_OFFSET). Field names are
inferred from the code (offsets in comments), not from the PDB.

## Known weak spots (Ghidra output was damaged: lost arguments, custom register conventions)

- BuildImage 0x469f20: call arguments of many callees are reconstructed (FileWrite of the DOS stub and PE header, PconNew first
  argument, MergeIDL), several branch conditions are paraphrased from the decompile.
- FCheckAddJumpTable / FUpdateLongBranchRegion / PconCreateLBR: the PDB parameter types (CON*, unsigned long, GRP*) are carried
  through casts the original makes; the values were deduced from the uses (rva, pgrp, pconCur), not confirmed.
- CalculatePtrs 0x466450: the ARM thunk and dynamic-base padding paths are the least certain; the inlined FileSeek/FileTell
  pairs of WriteBaseRelocations/WriteDebugInfo are written with the FileSeek/FileWrite calls (FileSeek(fd,0,SEEK_CUR) for tell).
- szPhase and OutFilename are `const wchar_t* const` in the PDB; assignments go through a cast.
- ImportSemantics keeps its two-entry name table as a function-static (the original guards it with a dynamic init, 0x4b3e74).

## Functions

| VA | function | status |
|---|---|---|
| 0x00464b30 | `?FSubsetAlternateNames@@YG_NPAVIMAGE@@0@Z` | diff, 184aligned 126 |
| 0x00464ba0 | `?FindAlternateName@@YGPAUALTERNATE_NAME@@PAVIMAGE@@PBD@Z` | diff, 8aligned 4 |
| 0x00464bf0 | `?AddAlternateName@@YGXPAVIMAGE@@PBD1_N@Z` | diff, 111aligned 165 |
| 0x00464c80 | `?ResolveAlternateNames@@YGXPAVIMAGE@@_N1@Z` | diff, 391aligned 742 |
| 0x00464e10 | `?CreateDefaultSections@IMAGE@@AAEXXZ` | diff, 731aligned 981 |
| 0x004650e0 | `?CbBuildProdidBlock@IMAGE@@AAEKPAPAX@Z` | diff, 396aligned 401 |
| 0x004652b0 | `?FMergeSectionsSzSz@IMAGE@@AAE_NPAUMOD@@PBD1@Z` | diff, 321aligned 322 |
| 0x00465410 | `?ProcessMergeSwitches@IMAGE@@AAEXXZ` | diff, 236aligned 129 |
| 0x00465530 | `?MarkNonPAGESections@IMAGE@@AAEXXZ` | diff, 182aligned 80 |
| 0x00465610 | `?FMergeBssIntoData@IMAGE@@ABE_NXZ` | diff, 47aligned 76 |
| 0x00465650 | `?FOptimizeIdata@IMAGE@@ABE_NXZ` | diff, 49aligned 76 |
| 0x004656b0 | `?OptimizeIdata@IMAGE@@AAEXXZ` | diff, 194aligned 253 |
| 0x00465790 | `?CbSecDebugData@@YGKPAUSEC@@@Z` | diff, 43aligned 46 |
| 0x004657c0 | `?SzEntryConv@@YGPADPBD_N@Z` | diff, 192aligned 120 |
| 0x004658f0 | `?SzEntryConvToDot@@YGPBDPBD@Z` | diff, 33aligned 9 |
| 0x004659a0 | `?ResolveEntryPoint@IMAGE@@QAEXPBD_N@Z` | diff, 171aligned 197 |
| 0x00465aa0 | `?CsecNonEmpty@IMAGE@@AAEGXZ` | diff, 188aligned 138 |
| 0x00465b70 | `?ZeroPadImageSections@@YGXPAVIMAGE@@PAE@Z` | diff, 187aligned 232 |
| 0x00465c70 | `?OrderSections@IMAGE@@AAEXXZ` | diff, 473aligned 493 |
| 0x00465e80 | `?AddLongBranchRegion@@YGXPAUCON@@KI@Z` | MATCH |
| 0x00465f00 | `?PconCreateLBR@@YGPAUCON@@PAVIMAGE@@PAUGRP@@KKK@Z` | diff, 130aligned 161 |
| 0x00465fc0 | `?PrintLongBranchRegionsStat@@YGXXZ` | diff, 20aligned 18 |
| 0x00466050 | `?FreeLongBranchRegions@@YGXXZ` | MATCH |
| 0x004660a0 | `?FCheckAddJumpTable@IMAGE@@AAE_NPAK0PAUCON@@1KPAUGRP@@@Z` | diff, 281aligned 330 |
| 0x004661e0 | `?FUpdateLongBranchRegion@IMAGE@@AAE_NPAK0PAUCON@@1KPAUGRP@@@Z` | diff, 380aligned 508 |
| 0x004663a0 | `?AllocStaticThunkSpace@@YGXPAVIMAGE@@PAUCON@@@Z` | diff, 137aligned 96 |
| 0x00466450 | `?CalculatePtrs@IMAGE@@AAEXPAK0@Z` | diff, 2533aligned 3225 |
| 0x00466ff0 | `?CalculateGpRange@@YGXPAVIMAGE@@@Z` | diff, 135aligned 152 |
| 0x004670e0 | `?BuildSectionHeader@@YGXPAUSEC@@PAU_IMAGE_SECTION_HEADER@@@Z` | diff, 17aligned 10 |
| 0x00467160 | `?EmitSectionHeaders@IMAGE@@AAEXXZ` | diff, 97aligned 97 |
| 0x004671f0 | `?AllocateCommonPEXT@@YGXPAVIMAGE@@PAUEXTERNAL@@@Z` | diff, 211aligned 166 |
| 0x004672f0 | `?AllocateCommonPMOD@@YGXPAVIMAGE@@PAUMOD@@@Z` | diff, 122aligned 108 |
| 0x00467390 | `?AllocateCommon@IMAGE@@AAEXXZ` | diff, 98aligned 124 |
| 0x00467400 | `?CheckForWin32Imports@IMAGE@@AAEXXZ` | diff, 224aligned 297 |
| 0x00467530 | `?ImportSemantics@IMAGE@@AAEXXZ` | diff, 527aligned 813 |
| 0x00467870 | `?DefineSelfImports@IMAGE@@AAEXPAPAUCON@@PAPAULEXT@@@Z` | diff, 706aligned 778 |
| 0x00467bd0 | `?DefineImageBaseSymbol@IMAGE@@AAEXXZ` | diff, 264aligned 203 |
| 0x00467d00 | `?CalculateSectionSize@IMAGE@@QAEKPAUSEC@@@Z` | diff, 155aligned 159 |
| 0x00467da0 | `?CbTextSection@IMAGE@@QAEKXZ` | diff, 211aligned 236 |
| 0x00467e80 | `?DefineENCSymbols@IMAGE@@AAEXPAPAUCON@@PAPAULEXT@@@Z` | diff, 247aligned 207 |
| 0x00467ff0 | `?InitializeBaseRelocations@IMAGE@@AAEXXZ` | diff, 236aligned 77 |
| 0x00468130 | `?ApplyCommandLineSectionAttributes@@YGXPAVIMAGE@@PAUSEC@@@Z` | diff, 608aligned 487 |
| 0x00468480 | `?BaseRelocAddrCompare@@YAHPBX0@Z` | MATCH |
| 0x00468490 | `?WriteBaseRelocationsToFile@IMAGE@@AAEXPBG@Z` | diff, 18aligned 36 |
| 0x00468550 | `?WriteBaseRelocations@IMAGE@@AAEXXZ` | diff, 1358aligned 1511 |
| 0x00468b70 | `?EmitRelocations@IMAGE@@QAEXXZ` | diff, 253aligned 239 |
| 0x00468cb0 | `?DefaultRelocType@@YGGPAVIMAGE@@@Z` | diff, 69aligned 38 |
| 0x00468da0 | `?RvaRelocType@@YGGPAVIMAGE@@@Z` | diff, 71aligned 36 |
| 0x00468ea0 | `?WriteSelfImports@IMAGE@@AAEXPAUCON@@PAPAULEXT@@@Z` | diff, 553aligned 604 |
| 0x00469120 | `?WriteENCSymbols@IMAGE@@AAEXXZ` | diff, 158aligned 249 |
| 0x004691e0 | `?WriteDebugInfo@IMAGE@@AAEXXZ` | diff, 511aligned 818 |
| 0x00469470 | `?FDefaultOptWin98@IMAGE@@AAE_NXZ` | diff, 418aligned 472 |
| 0x00469640 | `?UpdateOptionalHeader@IMAGE@@AAEXXZ` | diff, 608aligned 515 |
| 0x00469950 | `?cmpPmodOffCompare@@YAHPBX0@Z` | MATCH |
| 0x00469970 | `?SortLibMods@IMAGE@@AAEXXZ` | diff, 202aligned 152 |
| 0x00469a90 | `?SetDefaultDynamicBase@@YGXPAVIMAGE@@@Z` | diff, 111aligned 128 |
| 0x00469b90 | `?SetDefaultNXCompat@@YGXPAVIMAGE@@@Z` | diff, 117aligned 150 |
| 0x00469ca0 | `?SetDefaultTSAware@@YGXPAVIMAGE@@@Z` | diff, 208aligned 155 |
| 0x00469dc0 | `?CheckCRTSection@IMAGE@@QAEXPBD@Z` | diff, 301aligned 322 |
| 0x00469f20 | `?BuildImage@IMAGE@@QAEHXZ` | diff, 4061aligned 4450 |
| 0x0046b550 | `?WExtraFromScType@@YGGEG@Z` | diff, 36aligned 58 |
| 0x0046b600 | `?SaveDebugFixup@@YGXGGKK@Z` | diff, 54aligned 47 |
| 0x0046b6b0 | `?CheckForReproDir@@YGXXZ` | diff, 263aligned 127 |
| 0x0046b870 | `?CopyFileToReproDir@@YGXPBG000_N@Z` | diff, 580aligned 493 |
| 0x0046bc00 | `?CloseReproDir@@YGXXZ` | MATCH |
| 0x0046bc20 | `?NotePdbUsed@@YAXPAXPBGHH@Z` | diff, 21aligned 13 |
