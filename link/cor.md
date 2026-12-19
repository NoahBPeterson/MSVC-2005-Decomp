# cor.obj (src/link/cor.cpp)

link.exe's managed-code (CLR) support: metadata emit/merge through IMetaDataEmit/IMetaDataImport, the assembly
manifest through alink.dll's IALink, the CLR header and import-stub contributions, and the IJW/pure-MSIL transition
generation. 86 functions (0x4299f0..0x42fe40, 25,829 bytes). First draft: all 86 are written and compile; **3 MATCH**
(CompareW, PargFindSzModified, TkMSVC) in the cor.obj-only link (2026-12-13). Everything else is `diff`.

## Build

    python3 tools/ltcg.py link.exe src/link/cor.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc /DCOR_NO_ARRAYREF_FN"

- `/EHsc`: ProcessCORMeta, WriteComStructures, UpdateCORPcons, ComMetaMergeEnd, TkFromSzSymbol, PextFromTk, the
  InconsistentMetadata* and GenerateTransition* functions have EH state tables (COMRefPtr, CTickCount, SafeStackAllocator).
- `/DCOR_NO_ARRAYREF_FN` leaves out `MOD::SzComNameEx<521>` (0x42fdd0) only because tools/ltcgcpp.py cannot spell the
  forwarder for its `unsigned short (&)[521]` parameter (it writes `unsigned short (&)[521] c2r_0`). Without the define
  (and without `--all-internal`) it compiles: aligned 34, 14 vs 11 insns. So all 86 compile; the build above covers 85.
- The metadata interfaces (IMetaDataEmit/Import/AssemblyImport, IALink, ICOFF*) are called through raw vtable slots
  (`COMn(p, byteoffset, args)` macros, slot names in comments): no SDK header for them is on the build box.
- Local declarations (IMAGE, MOD, CON, EXTERNAL, ARGUMENT_LIST/NAME_LIST, Map/EnumMap/Array/ISet, CMapToken, ...) are in
  the block at the top of cor.cpp, marked "to merge into the shared headers". Field offsets are from the code that uses
  them ([C <va>] comments); anything not used here is padding.

## Functions

| VA | function | status |
|---|---|---|
| 0x004299f0 | `??0CTickCount@@QAE@PAU_iobuf@@PAV0@PBG@Z` | diff (aligned 72) |
| 0x00429a30 | `??1CTickCount@@QAE@XZ` | diff (aligned 76) |
| 0x00429a30 | `?FinalTime@CTickCount@@QAEXXZ` | diff (aligned 76) |
| 0x00429a80 | `?CompareW@@YAHPBX0@Z` | MATCH |
| 0x00429aa0 | `?AddSupportLastErrorDll@@YGXPBG@Z` | diff (aligned 93) |
| 0x00429b00 | `?FCorSupportLastError@@YG_NPAVIMAGE@@PBG@Z` | diff (aligned 47) |
| 0x00429b60 | `?AddAssemblyModuleMap@@YGXPBG0@Z` | diff (aligned 40) |
| 0x00429bb0 | `?SzMapAssemblyModule@@YGPBGPBG@Z` | diff (aligned 13) |
| 0x00429bd0 | `?PargFindSzModified@@YGPAUARGUMENT_LIST@@PBGPAUNAME_LIST@@@Z` | MATCH |
| 0x00429c30 | `?AddAssemblyResource@@YGXPBG0_N@Z` | diff (aligned 24) |
| 0x00429c90 | `?AddAssemblyLinkResource@@YGXPBG0_N@Z` | diff (aligned 24) |
| 0x00429cf0 | `?CorGetErrorString@@YGPAGJ_N@Z` | diff (aligned 55) |
| 0x00429da0 | `?CorFatal@@YGXPAUMOD@@IJ_N@Z` | diff (aligned 24) |
| 0x00429dd0 | `?CorError@@YGXPAUMOD@@IJ@Z` | diff (aligned 47) |
| 0x00429e50 | `?CorWarning@@YGXPAUMOD@@IJ@Z` | diff (aligned 47) |
| 0x00429ed0 | `?TkMscorlib@@YGI_N@Z` | diff (aligned 154) |
| 0x00429f30 | `?TkMSVC@@YGIXZ` | MATCH |
| 0x00429f60 | `?GetCorDLLSig@@YGXPAPBEPAK@Z` | diff (aligned 902) |
| 0x0042a0f0 | `?FFriendAssembly@@YG_NXZ` | diff (aligned 184) |
| 0x0042a190 | `?DefineVoidCtorCustomAttribute@@YGXIIPBG@Z` | diff (aligned 526) |
| 0x0042a240 | `?ComDefineMethod@@YGIPAVIMAGE@@PBGPBEKK@Z` | diff (aligned 504) |
| 0x0042a350 | `?CreateUnmanagedEntry@@YGIPAVIMAGE@@PBDPAUEXTERNAL@@@Z` | diff (aligned 284) |
| 0x0042a490 | `?WriteComStructures@IMAGE@@QAEXXZ` | diff (aligned 1534) |
| 0x0042aa40 | `?PrepClrResources@IMAGE@@QAEXXZ` | diff (aligned 78) |
| 0x0042ab00 | `?InitCor@@YGXPAVIMAGE@@@Z` | diff (aligned 906) |
| 0x0042ad00 | `?ProcessCORMeta@@YGXPAVIMAGE@@PAUMOD@@PAUCON@@@Z` | diff (aligned 2224) |
| 0x0042b370 | `?ComMetaMergeEnd@@YGXPAVIMAGE@@@Z` | diff (aligned 320) |
| 0x0042b4c0 | `?PconSelectedComdat@@YGPAUCON@@PAU1@@Z` | diff (aligned 57) |
| 0x0042b520 | `?ComInitTCE@@YGXPAVIMAGE@@@Z` | diff (aligned 202) |
| 0x0042b580 | `?ComCloseAssembly@@YGXXZ` | diff (aligned 9) |
| 0x0042b5e0 | `?SetAssemblyDebug@@YGXPAVIMAGE@@@Z` | diff (aligned 1156) |
| 0x0042b8f0 | `?FDupAssemblyModule@@YG_NPBGPAUARGUMENT_LIST@@@Z` | diff (aligned 58) |
| 0x0042b9c0 | `?VerifyModuleRef@@YGXXZ` | diff (aligned 958) |
| 0x0042bd50 | `?ComBuildAssembly@@YGXPAVIMAGE@@@Z` | diff (aligned 2926) |
| 0x0042c450 | `?FValidCorEntry@@YG_NI@Z` | diff (aligned 678) |
| 0x0042c630 | `?CreateCOREntry@@YGXPAVIMAGE@@@Z` | diff (aligned 276) |
| 0x0042c7b0 | `?VerifyCOREntry@@YGXPAVIMAGE@@@Z` | diff (aligned 59) |
| 0x0042c890 | `?CreateCORPcons@@YGXPAVIMAGE@@@Z` | diff (aligned 4) |
| 0x0042c8e0 | `?UpdateCORPcons@@YGXXZ` | diff (aligned 600) |
| 0x0042ca90 | `?WriteComdatMetainfo@@YGX_N@Z` | diff (aligned 137) |
| 0x0042cb40 | `?InvMapTk@@YG_NPAVIMAGE@@IIPAIPAPAUMOD@@@Z` | diff (aligned 147) |
| 0x0042cc30 | `?TkFromSzSymbol@@YG_NPBDPAUMOD@@PAIPAK@Z` | diff (aligned 684) |
| 0x0042cf60 | `?SzRefFuncToken@@YGJPAUST@@PAUEXTERNAL@@PAUMOD@@PAPAUILinkDataRO@@@Z` | diff (aligned 128) |
| 0x0042cfe0 | `?PextFromTk@@YGPAUEXTERNAL@@PAVIMAGE@@PAUMOD@@I@Z` | diff (aligned 628) |
| 0x0042d2d0 | `?GetDecoratedNameFromTkInput@@YG_NPAVIMAGE@@IPAGKPAPBEPAKPADK@Z` | diff (aligned 189) |
| 0x0042d340 | `?GetCallingConventionFromCorSig@@YG?AW4CorPinvokeMap@@PBEK@Z` | diff (aligned 335) |
| 0x0042d540 | `?SzClrImageType@@YGPBGW4CLRIMAGE_TYPE@@@Z` | diff (aligned 28) |
| 0x0042d570 | `?SzClrImageTypeSwitch@@YGPBGW4CLRIMAGE_TYPE@@@Z` | diff (aligned 28) |
| 0x0042d5a0 | `?CheckModMSILType@@YGXPAVIMAGE@@PAUMOD@@W4CLRIMAGE_TYPE@@@Z` | diff (aligned 82) |
| 0x0042d650 | `?CheckModMSIL@@YGXPAVIMAGE@@PAUMOD@@@Z` | diff (aligned 121) |
| 0x0042d700 | `?DefineImplicitDllImport@@YGXPAVIMAGE@@PAUEXTERNAL@@PBD2_N@Z` | diff (aligned 147) |
| 0x0042d7d0 | `?FCorImplictDllImport@@YG_NPAVIMAGE@@PAUEXTERNAL@@PBGK_N@Z` | diff (aligned 712) |
| 0x0042da80 | `?RecordTransitionIJW@@YGXPAVIMAGE@@IPAUEXTERNAL@@@Z` | diff (aligned 215) |
| 0x0042db60 | `?GenerateTransitionIJW@@YGXPAVIMAGE@@PAUEXTERNAL@@IPBEKW4CorPinvokeMap@@@Z` | diff (aligned 365) |
| 0x0042dc40 | `?GenerateTransitionPure@@YGXPAVIMAGE@@PAUEXTERNAL@@1IPBEKW4CorPinvokeMap@@@Z` | diff (aligned 752) |
| 0x0042dd80 | `?GenerateFieldTransition@@YGXPAVIMAGE@@PBGPBEKPBDK@Z` | diff (aligned 638) |
| 0x0042df60 | `?PinvokeNoCallConvError@@YGXPAVIMAGE@@PAUEXTERNAL@@@Z` | diff (aligned 166) |
| 0x0042e000 | `?InconsistentMetadata3@@YGXPAVIMAGE@@PAUEXTERNAL@@I@Z` | diff (aligned 282) |
| 0x0042e160 | `?MultipleMetadataError@@YGXPAVIMAGE@@PAUEXTERNAL@@@Z` | diff (aligned 972) |
| 0x0042e3f0 | `?GenerateMethodTransition@@YGXPAVIMAGE@@PBGPBEKPBDKI@Z` | diff (aligned 493) |
| 0x0042e620 | `?InconsistentMetadataError@@YGXPAVIMAGE@@PAUEXTERNAL@@@Z` | diff (aligned 868) |
| 0x0042ea50 | `?GenerateTransitions@IMAGE@@QAEXXZ` | diff (aligned 635) |
| 0x0042ed80 | `?ComMetaUpdate@@YGXPAUMOD@@IK@Z` | diff (aligned 243) |
| 0x0042ee00 | `?ComPrintUndefinedTokens@@YGKPAVIMAGE@@@Z` | diff (aligned 1734) |
| 0x0042f3c0 | `?MSILCreateStub@@YGXPAVIMAGE@@@Z` | diff (aligned 155) |
| 0x0042f5e0 | `?MSILWriteStubEntry@@YGXPAVIMAGE@@@Z` | diff (aligned 936) |
| 0x0042fae0 | `?add@?$Map@PAUCON@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAEHPAUCON@@0@Z` | diff (aligned 123) |
| 0x0042fba0 | `?setSize@?$Array@UTransInfo@@@@QAEHI@Z` | diff (aligned 201) |
| 0x0042fcc0 | `?setSize@?$Array@UImplicitDllImportInfo@@@@QAEHI@Z` | diff (aligned 288) |
| 0x0042fe00 | `?map@?$Map@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@QBEHPAUEXTERNAL@@PAPAU2@@Z` | diff (aligned 23) |
| 0x0042fe40 | `?remove@?$Map@PAUEXTERNAL@@PAU1@V?$LHashClass2@PAX$06$02@@@@QAEHPAUEXTERNAL@@@Z` | diff (aligned 66) |
| 0x0042fdb0 | `??$sprintf@$06@@YAHAAY06DPBDZZ` | diff (aligned 12) |
| 0x0042fa70 | `?AllocBytes@?$SafeStackAllocator@$0BAAA@@@UAEPAXI@Z` | diff (aligned 21) |
| 0x0042fa30 | `??1?$SafeStackAllocator@$0BAAA@@@QAE@XZ` | diff (aligned 25) |
| 0x42fdd0 | `MOD::SzComNameEx<521>` | diff (aligned 34; compiles without the define, see above) |

## Known weak spots (guesses to fix first)

- **ProcessCORMeta** (0x42ad00), **VerifyModuleRef**, **TkFromSzSymbol**, **PextFromTk**, **SzRefFuncToken**: Ghidra's C was
  mostly COM vtable noise; the ICOFFSymTabRW/ICOFFSymRO slot numbers (0x28, 0x34, 0x1c, 0x0c, 0x18, ...) are as the code calls them but
  their meaning is inferred. Control flow is re-derived, not transcribed.
- **InitCor/ComBuildAssembly/SetAssemblyDebug** were checked against the disassembly only in part (InitCor fully); IALink slot
  arguments in ComBuildAssembly are best guesses (`SetAssemblyProps`, `EmbedResource`, `AddResFile`).
- Calls where LTCG folded constant arguments (CorError/CorWarning: message numbers 0x7e6/0x1083; GenerateTransitionIJW:
  signature and size dropped) are written with the constants; stand-in callers (probe_cor.cpp) are not written yet.
- Custom-convention callees from other modules (CorFatal's `eax=fNoErrorInfo esi=hr`, PconNew's first argument, FileSeek/FileWrite
  inline expansions) match only once those modules are in the link.
- `IMAGE::PconNew((MOD*)pimage, pimage->pmodLinker, ...)`: the original pushes the image itself as the first MOD* argument.
- Array/Map/SafeStackAllocator template members are written as explicit specialisations/definitions; their `find`/`grow`/`ensureRoomFor`
  callees are other modules' instantiations.
## Notes

- The 0x49e280..0x49ff00 "static" rows of cor.obj are the compiler's EH unwind funclets and `__ehhandler$` thunks for the
  functions above, not source functions; with `/EHsc` ours are generated (listed `unbound` in the run) and not scored.
- The 79 named functions are all present: 78 in the all-internal run plus `MOD::SzComNameEx<521>`; the ICF alias
  `CTickCount::FinalTime` (0x429a30) is written separately from the destructor with an identical body.
