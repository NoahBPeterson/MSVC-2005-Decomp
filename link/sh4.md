# sh4.obj (link.exe 0x489800-0x48aa70)

First draft (2026-12-13). `src/link/sh4.cpp`: all 7 functions plus the file-local helper `PsecFindSz` (0x4897a0) written in
address order and compiling; 1 of 7 MATCH (Sh4LinkerInit). Compiled with `/EHsc` (ApplySh4Fixups and CSh4BaseRelocs have
C++ EH; the two static rows at 0x49eda0 and 0x49edd0 are their unwind funclet and handler, not source).

Build:

    python3 tools/ltcg.py link.exe src/link/sh4.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

Local declarations (same offset-built records as mips.cpp/ia64.cpp, plus SEC::szName/psecNext/cbVirt and
IMAGE::psecFirst for PsecFindSz) are in the block at the top of sh4.cpp.

| va | size | function | status | detail |
|---|---|---|---|---|
| 004897a0 | 84 | static `PsecFindSz(IMAGE*, const char*)` (`__fastcall`) | diff | aligned 55 (80 bytes); ecx = image, esi = name in the original |
| 00489800 | 47 | `?FSh4SkipRelocation@@YG_NPAUCON@@G_N@Z` | diff | aligned 74 (59 vs 47 bytes) |
| 00489830 | 3160 | `?ApplySh4Fixups@@YGXPAUCON@@PAU_IMAGE_RELOCATION@@KPAEAAV?$COMRefPtr@UICOFFSymTabRW@@@@PAVIMAGE@@KPBK@Z` | diff | aligned 4051 (ours 3072 bytes, 966 vs 960 insns); one wrong callee (SzSymbol call vs the PsecFindSz argument order) |
| 0048a490 | 108 | `?Sh4LinkerInit@@YGXPAVIMAGE@@PA_N@Z` | MATCH | |
| 0048a500 | 457 | `?CSh4BaseRelocs@@YGKPAVIMAGE@@PAUCON@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@KPAU_IMAGE_RELOCATION@@KK@Z` | diff | aligned 492 (same size) |
| 0048a6d0 | 552 | `?SzSh4RelocationType@@YGPBGGPAGPA_N@Z` | diff | aligned 147 (556 vs 552 bytes); static buffer `szBuf[0x32]` at 0x4b3068, `_swprintf_c` for the mode suffix |
| 0048a900 | 75 | `?CfixupSh4FromRgxfixup@@YGIPBUXFIXUP@@IKK@Z` | diff | aligned 29 |
| 0048a950 | 286 | `?Sh4BuildRgfixupFromRgxfixup@@YGX_K0PBUXFIXUP@@IKKPBEPAUFIXUP@@@Z` | diff | aligned 325 (ours 240 bytes) |

Notes:
- Relocation types carry a mode flag in bit 0x8000 (`& 0x7fff` selects the type; with the flag the target's low bit is
  cleared and SzSh4RelocationType appends ",NOMODE").
- In SzSh4RelocationType the `,0x%04X` branch is dead in the original (the mode word is zero after the NOMODE branch);
  the draft keeps the source shape that LTCG folds the same way.
