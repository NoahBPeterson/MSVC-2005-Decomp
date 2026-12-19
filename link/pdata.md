# pdata.obj (src/link/pdata.cpp)

link.exe's exception-table support for the dumper (`link /dump /exceptions`): LoadRelocs / LoadPdata read the `.pdata`
table and the image's base relocations back from the file; DumpFunctionTable, DumpObjFunctionTable and
DumpDbgFunctionTable print them per machine family (ARM/SH/THUMB 8-byte packed entries, IA-64/x64 12-byte entries,
Alpha-style 20-byte entries); FUnwindDataFileOffset maps an unwind-info rva to a file offset; PdataMgr has two machine
predicates. 0x4861c0-0x4872ff. First draft (2026-12-13): all 9 functions written and compile; **2 of 9 MATCH**
(PdataMgr::FUseNewPdata, FUseCompressedPdata) built alone.

## Build

    python3 tools/ltcg.py link.exe src/link/pdata.cpp --all-internal --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

`_CRT_SECURE_CPP_OVERLOAD_STANDARD_NAMES=1` is defined at the top of the .cpp: `??$sprintf@$0M@@@YAHAAY0M@DPBDZZ` is the
CRT's `sprintf(char (&)[N], ...)` template overload, instantiated for N=12 by DumpFunctionTable's type string.
Declarations are in the "local declarations" block (PdataMgr, DFT, the DUMPSTATE data-directory offsets, FLD() accessors
on IMAGE); the three RUNTIME_FUNCTION_ENTRY structs come from winnt.h.

## Functions

| va | function | status |
|---|---|---|
| 0x4861c0 | LoadRelocs | diff (160 vs 105 insns: FileSeek / FileRead are real calls when built alone) |
| 0x4863d0 | LoadPdata | diff (custom: two args in ecx/edx, the original returns in-place pointers) |
| 0x486790 | DumpDbgFunctionTable | diff (seeks/reads inlined in the original; custom eax/ecx) |
| 0x486a50 | FUnwindDataFileOffset | diff (custom: pimage in ebx) |
| 0x486bb0 | DumpFunctionTable | diff (381 vs 329 insns; the pds is the only stack argument, fd and pimage are folded to FileReadHandle / pimageDump) |
| 0x487070 | DumpObjFunctionTable | diff (custom: machine in eax, section header in edx, index in ecx) |
| 0x4872a0 | sprintf<12> | diff (custom: buffer in edx) |
| 0x4872c0 | PdataMgr::FUseNewPdata | MATCH |
| 0x4872e0 | PdataMgr::FUseCompressedPdata | MATCH |

## Notes

- DUMPSTATE: +0x10 / +0x14 = ddReloc (rva, size), +0x38 / +0x3c = ddException (rva, size).
- Where the output count goes is unclear from the PDB types (Ghidra's C stores the entry count through the `CE**` slot);
  the draft returns it through `pcEntries`.
- FPrintSymbolName's arguments (symbol string, rva) are register-folded in the original; the draft passes NULL / 0.
