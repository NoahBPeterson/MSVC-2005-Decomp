# pdatamgr.obj (src/link/pdatamgr.cpp)

link.exe pdatamgr.obj: PdataMgr, the runtime-function (.pdata) collector (14 functions, 0x487300-0x48810f).

First draft: every function is written and the file compiles. 2 of 14 bound functions MATCH (tools/ltcg.py, per module).

## Build

    python3 tools/ltcg.py link.exe src/link/pdatamgr.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

## Functions

| VA | size | status | symbol |
|---|---|---|---|
| 0x00487300 | 57 | diff ( aligned 24 (ours 60 bytes, 17 vs 18 insns)) | `?AddBaseRelocation@PdataMgr@@QAEXGKH@Z` |
| 0x00487340 | 140 | diff ( aligned 165 (ours 112 bytes, 50 vs 48 insns)) | `?ApplyRelocs@PdataMgr@@AAEXPAVIMAGE@@PAUPdataEntry@1@PAEK@Z` |
| 0x004873d0 | 80 | diff ( aligned 68 (ours 80 bytes, 25 vs 29 insns)) | `?CbRFE@PdataMgr@@QBEKXZ` |
| 0x00487420 | 27 | MATCH | `?ComparePdataEntries@PdataMgr@@CAHPBX0@Z` |
| 0x00487440 | 236 | diff ( aligned 134 (ours 160 bytes, 90 vs 60 insns)) | `?FAddRFEsForPcon@PdataMgr@@QAE_NPAVIMAGE@@PAXPAUCON@@@Z` |
| 0x00487530 | 418 | diff ( aligned 341 (ours 384 bytes, 142 vs 140 insns)) | `?FInit@PdataMgr@@QAE_NXZ` |
| 0x004876e0 | 675 | diff ( aligned 273 (ours 672 bytes, 231 vs 232 insns)) | `?FInitIncr@PdataMgr@@QAE_NXZ` |
| 0x00487990 | 127 | diff ( aligned 50 (ours 127 bytes, 40 vs 42 insns)) | `?FSetCurrentPcon@PdataMgr@@QAE_NPAUCON@@@Z` |
| 0x00487a10 | 80 | MATCH | `?SaveDebugFixup@PdataMgr@@QAEXGGKK@Z` |
| 0x00487a60 | 109 | diff ( aligned 56 (ours 109 bytes, 33 vs 37 insns)) | `?SetCbRFEMax@PdataMgr@@QAEXK@Z` |
| 0x00487ad0 | 981 | diff ( aligned 1205 (ours 912 bytes, 305 vs 292 insns)) | `?SortAndEmitPdata@PdataMgr@@QAEXPAVIMAGE@@_N@Z` |
| 0x00487eb0 | 187 | diff ( aligned 102 (ours 176 bytes, 63 vs 70 insns)) | `?TrackReloc@PdataMgr@@QAEXPAUCON@@KKK@Z` |
| 0x00487f70 | 242 | diff ( aligned 280 (ours 224 bytes, 79 vs 83 insns)) | `?UpdateRelocTargets@PdataMgr@@AAEXXZ` |
| 0x00488070 | 160 | diff ( aligned 218 (ours 144 bytes, 57 vs 57 insns)) | `?VerifyPdataContents@PdataMgr@@CGXPAXKGPAUCON@@@Z` |

## Notes

Whole class layout (0x40 bytes) and PdataEntry (0x2c) recovered from the code; field names are inferred. FUseNewPdata 0x4872c0 and FUseCompressedPdata 0x4872e0 are PdataMgr static members in another object (declared only). TrackReloc parameter roles and the SortAndEmitPdata PDB-writer calls (g_ppdbWriter vtable +0x1c, g_ppdbError +0x48, DBG_AppendFpo) are best guesses.

All local types, globals and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".
