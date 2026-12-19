# mips.obj (link.exe 0x47d9a0-0x47f020)

First draft (2026-12-13). `src/link/mips.cpp`: all 8 functions written in address order, compiling; 1 of 8 MATCH
(MipsLinkerInit). Compiled with `/EHsc` (ApplyMipsFixups and CMipsBaseRelocs have C++ EH: COM smart pointers and the
temporary wide-string copies of symbol names; the two file-local rows at 0x49ee80 and 0x49f690 are their unwind
funclets/handlers, not source).

Build:

    python3 tools/ltcg.py link.exe src/link/mips.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

Everything the module needs that is not in link.h (CON/SEC/GRP/MOD/EXTERNAL/IMAGE/PdataMgr as offset-built records, the
COM symbol-table interfaces, `COMRefPtr`, `XFIXUP`/`FIXUP`, prototypes of other modules' functions) is in the block at the
top of mips.cpp headed "local declarations: to merge into the shared headers". Same shapes as ia64.cpp / sh4.cpp.

| va | size | function | status | detail |
|---|---|---|---|---|
| 0047d9a0 | 130 | `?FMipsSkipRelocation@@YG_NPAUCON@@G_N@Z` | diff | aligned 64 (ours 142 bytes); switch/jump-table shape differs |
| 0047da30 | 3306 | `?ApplyMipsFixups@@YGXPAUCON@@PAU_IMAGE_RELOCATION@@KPAEAAV?$COMRefPtr@UICOFFSymTabRW@@@@PAVIMAGE@@KPBK@Z` | diff | aligned 4289 (ours 3168 bytes, 993 vs 979 insns); all 14 relocation types written |
| 0047e720 | 203 | `?CbMipsAdjustForDynamicBase@@YGKKKPAU_IMAGE_RELOCATION@@K@Z` | diff | aligned 141 (same size, 65 vs 70 insns) |
| 0047e7f0 | 163 | `?MipsLinkerInit@@YGXPAVIMAGE@@PA_N@Z` | MATCH | |
| 0047e8a0 | 644 | `?CMipsBaseRelocs@@YGKPAVIMAGE@@PAUCON@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@KPAU_IMAGE_RELOCATION@@KK@Z` | diff | aligned 465 (ours 624 bytes) |
| 0047eb30 | 630 | `?SzMipsRelocationType@@YGPBGGPAGPA_N@Z` | diff | aligned 591 (ours 544 bytes: the original keeps the out-parameter stores per case) |
| 0047edb0 | 167 | `?CfixupMipsFromRgxfixup@@YGIPBUXFIXUP@@IKK@Z` | diff | aligned 52 (same size and instruction count) |
| 0047ee60 | 446 | `?MipsBuildRgfixupFromRgxfixup@@YGX_K0PBUXFIXUP@@IKKPBEPAUFIXUP@@@Z` | diff | aligned 342 (ours 400 bytes) |

Notes:
- The original's FIXUP record has an uninitialised dword at +0xc (a stack temporary); the draft stores 0.
- The `PdataMgr::TrackReloc/AddBaseRelocation` argument order is inferred (the callee has a custom convention); the third
  argument of AddBaseRelocation is the folded constant 3 (IMAGE_REL_BASED_HIGHLOW).
- `StoreBaseRelocation` has a custom convention too (ecx = type, edx = rva); the draft calls it with its PDB signature.
- Names of the MIPS relocation types follow IMAGE_REL_MIPS_*; the base-relocation numbers passed to StoreBaseRelocation
  are 1 REFHALF, 3 REFWORD, 5 JMPADDR, 4 REFHI (HIGHADJ, with the sum as extra), 2 REFLO, 9 JMPADDR16.
