# ccoffsymrw.obj (src/link/ccoffsymrw.cpp)

The writable COFF symbol, CCoffSymRWT<IMAGE_FILE> / <IMAGE_FILE_EX> (SetISection, SetType, SetValue and its own
SzFile/SzName/EnumAuxSym/Init), plus the accessors CCoffSymROT and CCoffSymRWT share and the linker folded (ISection,
ISym, StorageClass, Type, Value, Release), 0x417470..0x417cc3. Types and class templates are the same local block as
ccoffsymro.cpp (they are one family); this file defines the RWT QueryInterface GUID (0x4033f8).

Open: SzFile, SzName, EnumAuxSym, Init differ in instruction order only; ISection<IMAGE_FILE> loads the section number
with movsx first in the original (ours movzx then movsx on the high path).

**38 function rows written and compiling; 28 MATCH** (first draft, 2026-12-13; 29 / 39 bound functions MATCH  (LTCG, flags /O2 /MD /Gy /Gz /TP /Zc:wchar_t-, all internal); 26 written, 15 absent (0 original functions), 0 unbound).

## Build

    python3 tools/ltcg.py link.exe src/link/ccoffsymrw.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

New types, globals and prototypes are in the "local declarations" block at the top of ccoffsymrw.cpp (not merged into link.h: several agents work at once).

## Functions

| VA | bytes | symbol | status |
|---|---|---|---|
| 0x00417470 | 42 | `?ISection@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPAH@Z` | 26 diff  aligned 7  (ours 45 bytes, 14 vs 15 insns) |
| 0x00417470 | 42 | `?ISection@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPAH@Z` | 26 diff  aligned 7  (ours 45 bytes, 14 vs 15 insns) |
| 0x004174a0 | 41 | `?ISym@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x004174a0 | 41 | `?ISym@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x004174d0 | 21 | `?StorageClass@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPAE@Z` | MATCH |
| 0x004174d0 | 21 | `?StorageClass@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPAE@Z` | MATCH |
| 0x004174f0 | 215 | `?SzFile@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPAPAUILinkDataRO@@@Z` | 167 diff  aligned 267  (ours 221 bytes, 76 vs 80 insns) |
| 0x004175d0 | 228 | `?SzName@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPAPAUILinkDataRO@@@Z` | 177 diff  aligned 143  (ours 224 bytes, 86 vs 94 insns) |
| 0x004176c0 | 23 | `?Type@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPAG@Z` | MATCH |
| 0x004176c0 | 23 | `?Type@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPAG@Z` | MATCH |
| 0x004176e0 | 79 | `?EnumAuxSym@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPAPAUIEnumAuxSym@@@Z` | 54 diff  aligned 61  (ours 79 bytes, 31 vs 33 insns) |
| 0x00417730 | 21 | `?SetISection@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJH@Z` | MATCH |
| 0x00417750 | 21 | `?SetType@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJG@Z` | MATCH |
| 0x00417770 | 19 | `?SetValue@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJK@Z` | MATCH |
| 0x00417770 | 19 | `?SetValue@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJK@Z` | MATCH |
| 0x00417790 | 221 | `?Init@?$CCoffSymRWT@VIMAGE_FILE@@@@SGXXZ` | 33 diff  aligned 34  (ours 221 bytes, 73 vs 73 insns) |
| 0x00417870 | 83 | `?QueryInterface@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x00417870 | 83 | `?QueryInterface@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x004178d0 | 41 | `?Release@?$CCoffSymROT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x004178d0 | 41 | `?Release@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x004178d0 | 41 | `?Release@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x004178d0 | 41 | `?Release@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00417900 | 21 | `?CAuxSym@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPAE@Z` | MATCH |
| 0x00417900 | 21 | `?CAuxSym@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPAE@Z` | MATCH |
| 0x00417920 | 41 | `?ISym@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00417920 | 41 | `?ISym@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00417950 | 21 | `?StorageClass@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPAE@Z` | MATCH |
| 0x00417950 | 21 | `?StorageClass@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPAE@Z` | MATCH |
| 0x00417970 | 215 | `?SzFile@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPAPAUILinkDataRO@@@Z` | 166 diff  aligned 267  (ours 221 bytes, 76 vs 80 insns) |
| 0x00417a50 | 228 | `?SzName@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPAPAUILinkDataRO@@@Z` | 177 diff  aligned 143  (ours 224 bytes, 86 vs 94 insns) |
| 0x00417b40 | 21 | `?Value@?$CCoffSymROT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x00417b40 | 21 | `?Value@?$CCoffSymROT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00417b40 | 21 | `?Value@?$CCoffSymRWT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x00417b40 | 21 | `?Value@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00417b60 | 79 | `?EnumAuxSym@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumAuxSym@@@Z` | 54 diff  aligned 61  (ours 79 bytes, 31 vs 33 insns) |
| 0x00417bb0 | 20 | `?SetISection@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJH@Z` | MATCH |
| 0x00417bd0 | 21 | `?SetType@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@UAGJG@Z` | MATCH |
| 0x00417bf0 | 221 | `?Init@?$CCoffSymRWT@VIMAGE_FILE_EX@@@@SGXXZ` | 33 diff  aligned 34  (ours 221 bytes, 73 vs 73 insns) |
