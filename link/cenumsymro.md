# cenumsymro.obj (src/link/cenumsymro.cpp)

First-draft C++ of every function of this module: 14 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 14 compile and bind, **12 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/cenumsymro.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x419a20 | `?Next@?$CEnumSymROT@VIMAGE_FILE@@@@UAGJKPAPAUICOFFSymRO@@PAK@Z` | diff |
| 0x419b30 | `?Skip@?$CEnumSymROT@VIMAGE_FILE@@@@UAGJK@Z` | MATCH |
| 0x419b30 | `?Skip@?$CEnumSymROT@VIMAGE_FILE_EX@@@@UAGJK@Z` | MATCH |
| 0x419b30 | `?Skip@?$CEnumSymRWT@VIMAGE_FILE@@@@UAGJK@Z` | MATCH |
| 0x419b30 | `?Skip@?$CEnumSymRWT@VIMAGE_FILE_EX@@@@UAGJK@Z` | MATCH |
| 0x419b30 | `?Skip@CCoffEnumSections@@UAGJK@Z` | MATCH |
| 0x419b30 | `?Skip@CImportEnumSections@@UAGJK@Z` | MATCH |
| 0x419b70 | `?Next@?$CEnumSymROT@VIMAGE_FILE_EX@@@@UAGJKPAPAUICOFFSymRO@@PAK@Z` | diff |
| 0x419c80 | `?Reset@?$CEnumSymROT@VIMAGE_FILE@@@@UAGJXZ` | MATCH |
| 0x419c80 | `?Reset@?$CEnumSymROT@VIMAGE_FILE_EX@@@@UAGJXZ` | MATCH |
| 0x419c80 | `?Reset@?$CEnumSymRWT@VIMAGE_FILE@@@@UAGJXZ` | MATCH |
| 0x419c80 | `?Reset@?$CEnumSymRWT@VIMAGE_FILE_EX@@@@UAGJXZ` | MATCH |
| 0x419c80 | `?Reset@CCoffEnumSections@@UAGJXZ` | MATCH |
| 0x419c80 | `?Reset@CImportEnumSections@@UAGJXZ` | MATCH |

## Notes

Skip/Reset are ICF-folded across six classes each (ROT, RWT x2 flavours, CCoffEnumSections, CImportEnumSections). Next differs in scheduling only.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
