# main.obj: status

`src/c1/main.cpp` holds all 42 rows of c1.dll's main.obj (0x10a47ba0 to 0x10a4afaf, 13,172 bytes): the driver. DllMain and
InvokeCompilerPassW (startup inits, UTF-8 argv, Trap_CallMain), the `-Bm/-ZB/-zm/-Zm` and MSC_CMD_FLAGS pre-parse,
init_main2/init_main3 (options to globals, predefined types, PDB/IDB open, IncrParseMgr), main_compile (forced
includes, parse, IL flush, shutdown), CleanupMemory/ErrorCleanup/Ctrl-C handling, the SQM telemetry log, four
`dict_new` instantiations (ICF: three share 0x10a4ae70), DelObjFile, szIDBName, PositionGenerator_t::Initialize.

**42 of 42 written and compiling; 1 of 33 scored rows MATCH (ExitPass; the 4 dict_new rows and 5 C-named rows are compile-only)** - first draft, nothing tuned. All classes,
globals and prototypes are in the "local declarations" block at the top of main.cpp (c1.h untouched, to be merged).

## Build

```sh
# full file, compile check (the link step dies in tools/msvc.py on the 400-character /EXPORT names of dict_new)
python3 tools/ltcg.py c1.dll src/c1/main.cpp --flags "/O2 /MD /Gy /Gr /TP" --tag c1main_plain
# scoring: a copy without the four dict_new rows (cut `// @ 0x10a4ae20` .. before `// @ 0x10a4aec0`), then
python3 tools/ltcg.py c1.dll src/c1/zz_main_score.cpp --flags "/O2 /MD /Gy /Gr /TP" --all-internal --tag c1main
```

Use `--tag c1main`: the default tag is `main`, which collides with the c2 main.obj build folder (stale c2 objects
get linked in and every function reads "absent").

## Per function

| VA | size | status | function |
|---|---|---|---|
| 10a47ba0 | 180 | diff (ours 191 bytes, 60 vs 64 insns) | `?OpenClSqmLogFileForWriting@@YIPAU_iobuf@@PBG@Z` |
| 10a47c60 | 2681 | diff (ours 2714 bytes, 656 vs 655 insns) | `?init_main2@@YIXXZ` |
| 10a486e0 | 1123 | diff (ours 1120 bytes, 305 vs 308 insns) | `?init_main3@@YIXXZ` |
| 10a48b50 | 376 | diff (ours 256 bytes, 136 vs 104 insns) | `?inspectArgument@preParseArgsHelpers@@CIHPADH@Z` |
| 10a48cd0 | 183 | diff (ours 176 bytes, 70 vs 82 insns) | `?gatherOneCommandLineNugget@preParseArgsHelpers@@CIPADPAD0I@Z` |
| 10a48d90 | 281 | diff (ours 281 bytes, 90 vs 93 insns) | `?PreParseArgs@@YIXPAPAD@Z` |
| 10a48eb0 | 190 | diff (ours 176 bytes, 69 vs 69 insns) | `??0ArgConvertor_t@@QAE@HPAPAG@Z` |
| 10a48f70 | 57 | diff (ours 61 bytes, 28 vs 29 insns) | `??1ArgConvertor_t@@QAE@XZ` |
| 10a48fb0 | 502 | diff (ours 503 bytes, 146 vs 146 insns) | `?CallMain@@YAHHPAPAD@Z` |
| 10a491b0 | 118 | diff (ours 118 bytes, 38 vs 39 insns) | `?CheckFrontendExitException@@YIHPAU_EXCEPTION_POINTERS@@PAH@Z` |
| 10a49230 | 159 | diff (ours 159 bytes, 51 vs 55 insns) | `?Trap_CallMain@@YIHHPAPAD@Z` |
| 10a492d0 | 120 | compiles; not scored (C-named export/entry, no stand-in root) | `_InvokeCompilerPassW@16` |
| 10a49350 | 136 | compiles; not scored (C-named export/entry, no stand-in root) | `_CloseTypeServerPDB@0` |
| 10a493e0 | 227 | diff (ours 235 bytes, 70 vs 70 insns) | `?CheckException@@YIHPAU_EXCEPTION_POINTERS@@H@Z` |
| 10a494d0 | 136 | diff (ours 128 bytes, 42 vs 40 insns) | `?CheckDelayLoadErrors@@YIXXZ` |
| 10a49560 | 169 | diff (ours 171 bytes, 52 vs 52 insns) | `?Trap_main_compile@@YIHXZ` |
| 10a49610 | 18 | compiles; not scored (C-named export/entry, no stand-in root) | `__purecall` |
| 10a49630 | 149 | diff (ours 149 bytes, 45 vs 44 insns) | `?OutputNV@@YIXXZ` |
| 10a496d0 | 2304 | diff (ours 2256 bytes, 589 vs 583 insns) | `?main_compile@@YIHXZ` |
| 10a49fd0 | 790 | diff (ours 592 bytes, 219 vs 171 insns) | `?RewindForcedIncludes@@YIX_N@Z` |
| 10a4a2f0 | 122 | diff (ours 124 bytes, 29 vs 29 insns) | `?GetCurrentPath@@YIPADXZ` |
| 10a4a370 | 153 | diff (ours 155 bytes, 57 vs 57 insns) | `?OpenFileName@@YIHPAE@Z` |
| 10a4a410 | 133 | diff (ours 136 bytes, 39 vs 41 insns) | `?CleanupMemory@@YIXXZ` |
| 10a4a4a0 | 180 | diff (ours 176 bytes, 55 vs 51 insns) | `?ErrorCleanup@@YIXXZ` |
| 10a4a560 | 29 | MATCH | `?ExitPass@@YIXH@Z` |
| 10a4a580 | 95 | diff (ours 110 bytes, 28 vs 33 insns) | `?OKToHandleCtrlC@@YIXXZ` |
| 10a4a5e0 | 235 | compiles; not scored (C-named export/entry, no stand-in root) | `_AbortCompilerPass@4` |
| 10a4a6d0 | 150 | compiles; not scored (C-named export/entry, no stand-in root) | `_DllMain@12` |
| 10a4a770 | 550 | diff (ours 256 bytes, 151 vs 86 insns) | `?DoStartupInits@@YIHXZ` |
| 10a4a9a0 | 434 | diff (ours 160 bytes, 122 vs 59 insns) | `?DoAtExitFuncs@@YIHXZ` |
| 10a4ab60 | 230 | diff (ours 208 bytes, 87 vs 81 insns) | `?to_human@@YIXXZ` |
| 10a4ac50 | 136 | diff (ours 136 bytes, 43 vs 52 insns) | `?FlushToDisk@SqmLogger_t@@QAEX_N@Z` |
| 10a4ace0 | 102 | diff (ours 96 bytes, 44 vs 41 insns) | `?OpenLog@SqmLogger_t@@AAE_NXZ` |
| 10a4ad50 | 82 | diff (ours 89 bytes, 26 vs 31 insns) | `?WriteSqmDatapoint@SqmLogger_t@@AAE_NGK@Z` |
| 10a4adb0 | 108 | diff (ours 115 bytes, 41 vs 47 insns) | `?WriteSqmArray@SqmLogger_t@@AAE_NGHPAK@Z` |
| 10a4ae20 | 77 | compiles; not scored (generator cannot forward it) | `??$dict_new@V?$DictionaryNoMoveToFront@PAUId_t@@PAU1@U?$DictionaryBucket@PAUId_t@@PAU1@$1?` |
| 10a4ae70 | 77 | compiles; not scored (generator cannot forward it) | `??$dict_new@V?$DictionaryNoMoveToFront@GPAUId_t@@U?$DictionaryBucket@GPAUId_t@@$1??$Bucket` |
| 10a4ae70 | 77 | compiles; not scored (generator cannot forward it) | `??$dict_new@V?$DictionaryNoMoveToFront@PAVSymbol_t@@JU?$DictionaryBucket@PAVSymbol_t@@J$1?` |
| 10a4ae70 | 77 | compiles; not scored (generator cannot forward it) | `??$dict_new@V?$DictionaryNoMoveToFront@PAVSymbol_t@@KU?$DictionaryBucket@PAVSymbol_t@@K$1?` |
| 10a4aec0 | 73 | diff (ours 73 bytes, 30 vs 28 insns) | `?DelObjFile@@YIXXZ` |
| 10a4af10 | 27 | diff (ours 27 bytes, 8 vs 8 insns) | `?szIDBName@@YIPADXZ` |
| 10a4af30 | 126 | diff (ours 112 bytes, 40 vs 40 insns) | `?Initialize@PositionGenerator_t@@QAEXXZ` |

## Notes / blockers

- Many callees live in modules nobody has drafted; their signatures are guesses from the mangled names and Ghidra
  (marked in the declaration block). Arguments the original folded or LTCG moved to registers (IncrParseMgr::open,
  OpenPDBFile's age pointer, `p0_init`, CVTSInit, the `LifetimeStack::Push` life) are best guesses.
- Command-line options are PchC fields read by offset (`PC_*` macros in the declaration block); pch.cpp has the
  full PchC_s. The predefined types are PchS fields (`m_ty<bt>`), also saved in a PCH.
- Trap_CallMain, Trap_main_compile, DoStartupInits, DoAtExitFuncs and main_compile's retry loop use `__try/__except`
  (the SEH frames are in the original; no /EH). The filter in the two init/exit loops is CheckException inlined.
- `new (p) SBRDisabled/SBREnabled` stands in for the inline `*p = vftable` store; ours calls the (undefined)
  constructor, which shows up as "wrong callee" in main_compile. `MetaDataEmitter` members are called on a null this
  because the global instance was not recovered.
- ltcgcpp's generated roots cannot forward `dict_new<...>` (long /EXPORT names), so those 4 rows are compile-only.
- Frame/register-use diffs are expected everywhere: ExitPass is the only MATCH so far.
