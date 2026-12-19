# convert.obj (src/link/convert.cpp)

Converting .res files into COFF objects with cvtres.exe, and checking the objects named on the command line,
0x428550..0x42924a. ConvertResFile builds the cvtres command line (/machine from SzMachineForCvt, /out:<temporary object>,
/readonly, the IDL typelib wrapped into a temporary .res entry through g_resHdr, then the .res inputs) and spawns
it (cvtres next to link.exe first, else on the path); EnsureCoffObject and VerifyObjects open an object argument, convert
it first if it is a .res and load it through PObjFileForFile; RemoveConvertTempFilesPNL deletes the temporaries;
Buffer::Alloc is the first-allocation path of the growable buffer.

ConvertResFile's frame, the cvtres argument vector and the FI cache sequence of VerifyObjects are reconstructed from
the Ghidra C and disassembly; the diffs are in the inlined wide-string loops and the open sequence, not in behaviour.
SzMachineForCvt is a switch in the original (a compare tree on 0x200/0x466/0xebc); the draft's jump table differs.

**6 function rows written and compiling; 1 MATCH** (first draft, 2026-12-13; 1 / 6 bound functions MATCH  (LTCG, flags /O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc, all internal); 7 written, 1 absent (0 original functions), 2 unbound).

## Build

    python3 tools/ltcg.py link.exe src/link/convert.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of convert.cpp (not merged into link.h: several agents work at once).

## Functions

| VA | bytes | symbol | status |
|---|---|---|---|
| 0x00428550 | 291 | `?SzMachineForCvt@@YGPAGK@Z` | 74 diff  aligned 84  (ours 288 bytes, 80 vs 82 insns) |
| 0x00428680 | 1905 | `?ConvertResFile@@YGXPAVIMAGE@@PAUARGUMENT_LIST@@PAPBG@Z` | 1297 diff  aligned 1492  (ours 1840 bytes, 515 vs 510 insns) |
| 0x00428e00 | 311 | `?EnsureCoffObject@@YGGPAVIMAGE@@PAUARGUMENT_LIST@@PAKPAPAUIObjFile2@@PAUMOD@@PA_N@Z` | 287 diff  aligned 132  (ours 311 bytes, 125 vs 132 insns) |
| 0x00428f40 | 546 | `?VerifyObjects@@YGXPAVIMAGE@@@Z` | 543 diff  aligned 411  (ours 607 bytes, 196 vs 212 insns) |
| 0x00429170 | 156 | `?RemoveConvertTempFilesPNL@@YGXPAUNAME_LIST@@@Z` | MATCH |
| 0x00429210 | 58 | `?Alloc@Buffer@@QAEHJ@Z` | 53 diff  aligned 25  (ours 58 bytes, 27 vs 29 insns) |
