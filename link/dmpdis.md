# dmpdis.obj (link.exe 0x43ad10-0x43c1b7)

First draft (2026-12-13). `src/link/dmpdis.cpp`: all 18 functions written in address order (the ICF alias at 0x43b1e0 has
two markers) and compiling; 5 of 18 MATCH. No `/EHsc`: FDisasmBuffer uses SEH (`__try/__except` around PdisInitDisasm with
`DelayLoadExceptionFilter`, since mspdis80.dll is delay-loaded).

Build:

    python3 tools/ltcg.py link.exe src/link/dmpdis.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

Local declarations (top of dmpdis.cpp): the DIS class (non-virtual members as `dllimport`, signatures from the delay-load
thunk names; vtable slots 0 dtor, 5 AddrTarget, 8 CbDisassemble, 12 CchFormatBytes, 13 CchBytesWidth, 14 Cline,
22 SetLine; the names of the slots are mine), the DBI/Mod/GSI/EnumContrib slots called, FIXUP, DUMPSTATE (the fields used,
same offsets as dump.cpp plus pfnCchAddr 0xa0 and the window vaWindow/pbWindow/cbWindow 0xb8-0xc4), the DIST values.

| va | size | function | status | detail |
|---|---|---|---|---|
| 0043ad10 | 248 | `?CchAddrGsi@@YGIPBUDUMPSTATE@@_KPAGIPA_K@Z` | diff | aligned 203 |
| 0043ae10 | 86 | `?CchAddrGsi16@@YGIPBUDUMPSTATE@@_KPAGIPA_K@Z` | MATCH | |
| 0043ae70 | 148 | `?CchAddrCoff@@YGIPBUDUMPSTATE@@_KPAGIPA_K@Z` | diff | aligned 56 (the original passes a junk bool in ebx to PsymDisasmLookup) |
| 0043af10 | 47 | `?CchAddr@@YGIPBVDIS@@_KPAGIPA_K@Z` | MATCH | |
| 0043af40 | 26 | `?cmpPrvaPfixup@@YAHPBX0@Z` | MATCH | |
| 0043af60 | 207 | `?CchFixupObject@@YGIPBVDIS@@_KIPAGIPA_K@Z` | diff | aligned 64 (same size) |
| 0043b030 | 118 | `?CchFixup@@YGIPBVDIS@@_KIPAGIPA_K@Z` | diff | aligned 27 (same size and instruction count) |
| 0043b0b0 | 147 | `?CchNoFixup32@@YGIPBVDIS@@_KIPAGIPA_K@Z` | diff | aligned 46 (same size) |
| 0043b150 | 140 | `?CchNoFixup64@@YGIPBVDIS@@_KIPAGIPA_K@Z` | diff | aligned 89 |
| 0043b1e0 | 25 | `?ComparePtrValues@@YAHPBX0@Z` | MATCH | ICF alias of cmpPcontribPcontrib |
| 0043b1e0 | 25 | `?cmpPcontribPcontrib@@YAHPBX0@Z` | MATCH | |
| 0043b200 | 733 | `?CbDisassemble@@YGIPAVDIS@@0I_KPBEI_N@Z` | diff | aligned 456 (720 vs 733 bytes) |
| 0043b4e0 | 157 | `?FFindCvCpuInBuffer@@YG_NPAEIPAW4CV_CPU_TYPE_e@@@Z` | diff | aligned 179 |
| 0043b580 | 485 | `?FFindCvCpuInObj@@YG_NPAUDUMPSTATE@@PAW4CV_CPU_TYPE_e@@@Z` | diff | aligned 615 (320 bytes: FileSeek/FileRead stay calls, the original inlines them from am.obj/bufio.obj) |
| 0043b770 | 209 | `?FFindCvCpuInPdb@@YG_NPAUDUMPSTATE@@KPAW4CV_CPU_TYPE_e@@@Z` | diff | aligned 151 |
| 0043b850 | 136 | `?IdisLookup@@YGIPAUDUMPSTATE@@KPBW4DIST@DIS@@II@Z` | diff | aligned 72 |
| 0043b8e0 | 187 | `?PdisInitDisasm@@YGPAVDIS@@PAUDUMPSTATE@@W4DIST@1@@Z` | diff | aligned 78 (same size) |
| 0043b9a0 | 2209 | `?FDisasmBuffer@@YG_NPAUDUMPSTATE@@G_NH_KPBEIIW4DUMP_DISASM_BYTES_TYPE@@@Z` | diff | aligned 1643 (2208 vs 2209 bytes) |

Notes:
- DUMPSTATE+0xa0 is the address callback (CchAddrGsi / CchAddrGsi16 / CchAddrCoff); the DIS callbacks CchAddr/CchFixup*
  forward to it.
- FDisasmBuffer returns true without printing once mspdis80.dll failed to load (static flag at 0x4b3f38); false for an
  unknown machine. IdisLookup's last parameter is unused.
- The rdata `DIS::DIST` arrays at 0x40615c-0x4061a0 are written as separate `static const` arrays.
- szStringTable (0x4a832c) has no public in the PDB; declared as in dump.cpp.
