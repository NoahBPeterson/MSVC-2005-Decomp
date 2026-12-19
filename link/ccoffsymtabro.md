# ccoffsymtabro.obj (src/link/ccoffsymtabro.cpp)

The read-only COFF symbol table of an object file, CCoffSymTabROT<IMAGE_FILE> / <IMAGE_FILE_EX>: GetCOFFSymRO hands out
one of two cached CCoffSymROT objects pointed at a record, EnumCOFFSymRO builds a CEnumSymROT, EmitCOFFSymbolTable
copies the records out, Init allocates the two cached symbols. Also the private scalar deleting destructor
(0x418260/0x418290), QueryInterface of the enumerator CEnumSymROT, and the Release body that the linker folded for
CEnumSymROT/CEnumSymRWT/CLinkNotify/CMetaError (ICF). Types are the shared local block of ccoffsymro.cpp plus the
table and enumerator classes. This file defines the GUIDs at 0x403480 and 0x403490.

Open: in the original Release calls the out-of-line `??_G` destructor; our inline destructor is folded into Release
(the destructor body is the same). GetCOFFSymRO/EnumCOFFSymRO/Init differ in instruction order.

**26 function rows written and compiling; 15 MATCH** (first draft, 2026-12-13; 16 / 27 bound functions MATCH  (LTCG, flags /O2 /MD /Gy /Gz /TP /Zc:wchar_t-, all internal); 24 written, 24 absent (0 original functions), 0 unbound).

## Build

    python3 tools/ltcg.py link.exe src/link/ccoffsymtabro.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of ccoffsymtabro.cpp (not merged into link.h: several agents work at once).

## Functions

| VA | bytes | symbol | status |
|---|---|---|---|
| 0x00417cd0 | 33 | `?Release@?$CCoffSymTabROT@VIMAGE_FILE@@@@UAGKXZ` | 58 diff  aligned 53  (ours 81 bytes, 13 vs 26 insns) |
| 0x00417d00 | 159 | `?GetCOFFSymRO@?$CCoffSymTabROT@VIMAGE_FILE@@@@UAGJKPAPAUICOFFSymRO@@@Z` | 104 diff  aligned 71  (ours 159 bytes, 58 vs 61 insns) |
| 0x00417da0 | 53 | `?ISYMNextCOFFSymRO@?$CCoffSymTabROT@VIMAGE_FILE@@@@UAGJPAUICOFFSymRO@@PAK@Z` | MATCH |
| 0x00417da0 | 53 | `?ISYMNextCOFFSymRW@?$CCoffSymTabRWT@VIMAGE_FILE@@@@UAGJPAUICOFFSymRW@@PAK@Z` | MATCH |
| 0x00417de0 | 220 | `?EnumCOFFSymRO@?$CCoffSymTabROT@VIMAGE_FILE@@@@UAGJPAPAUIEnumCOFFSymRO@@@Z` | 131 diff  aligned 63  (ours 220 bytes, 81 vs 85 insns) |
| 0x00417ec0 | 114 | `?Init@?$CCoffSymTabROT@VIMAGE_FILE@@@@SGXXZ` | 10 diff  aligned 8  (ours 114 bytes, 39 vs 39 insns) |
| 0x00417f40 | 83 | `?QueryInterface@?$CCoffSymTabROT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x00417f40 | 83 | `?QueryInterface@?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x00417fa0 | 33 | `?Release@?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@UAGKXZ` | 58 diff  aligned 53  (ours 81 bytes, 13 vs 26 insns) |
| 0x00417fd0 | 159 | `?GetCOFFSymRO@?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@UAGJKPAPAUICOFFSymRO@@@Z` | 104 diff  aligned 71  (ours 159 bytes, 58 vs 61 insns) |
| 0x00418070 | 53 | `?ISYMNextCOFFSymRO@?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@UAGJPAUICOFFSymRO@@PAK@Z` | MATCH |
| 0x00418070 | 53 | `?ISYMNextCOFFSymRW@?$CCoffSymTabRWT@VIMAGE_FILE_EX@@@@UAGJPAUICOFFSymRW@@PAK@Z` | MATCH |
| 0x004180b0 | 79 | `?EmitCOFFSymbolTable@?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@UAGJPAEK@Z` | 61 diff  aligned 10  (ours 83 bytes, 33 vs 35 insns) |
| 0x004180b0 | 79 | `?EmitCOFFSymbolTable@?$CCoffSymTabROT@VIMAGE_FILE@@@@UAGJPAEK@Z` | MATCH |
| 0x00418100 | 220 | `?EnumCOFFSymRO@?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumCOFFSymRO@@@Z` | 131 diff  aligned 63  (ours 220 bytes, 81 vs 85 insns) |
| 0x004181e0 | 114 | `?Init@?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@SGXXZ` | 10 diff  aligned 8  (ours 114 bytes, 39 vs 39 insns) |
| 0x00418260 | 45 | `??_G?$CCoffSymTabROT@VIMAGE_FILE@@@@AAEPAXI@Z` | 37 diff  aligned 16  (ours 58 bytes, 17 vs 22 insns) |
| 0x00418290 | 45 | `??_G?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@AAEPAXI@Z` | 40 diff  aligned 19  (ours 61 bytes, 17 vs 24 insns) |
| 0x004182c0 | 83 | `?QueryInterface@?$CEnumSymROT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x004182c0 | 83 | `?QueryInterface@?$CEnumSymROT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x00418320 | 35 | `?Release@?$CEnumSymROT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00418320 | 35 | `?Release@?$CEnumSymROT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00418320 | 35 | `?Release@?$CEnumSymRWT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00418320 | 35 | `?Release@?$CEnumSymRWT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00418320 | 35 | `?Release@CLinkNotify@@UAGKXZ` | MATCH |
| 0x00418320 | 35 | `?Release@CMetaError@@UAGKXZ` | MATCH |
