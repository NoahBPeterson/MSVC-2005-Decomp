# cenumauxsyms.obj (src/link/cenumauxsyms.cpp)

First-draft C++ of every function of this module: 8 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 8 compile and bind, **4 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/cenumauxsyms.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x418920 | `?Next@?$CEnumAuxSymsT@VIMAGE_FILE@@@@UAGJKPAPAUICOFFAuxSym@@PAK@Z` | diff |
| 0x418a70 | `?Skip@?$CEnumAuxSymsT@VIMAGE_FILE@@@@UAGJK@Z` | MATCH |
| 0x418ab0 | `?Init@?$CEnumAuxSymsT@VIMAGE_FILE@@@@SGXXZ` | diff |
| 0x418b20 | `?Next@?$CEnumAuxSymsT@VIMAGE_FILE_EX@@@@UAGJKPAPAUICOFFAuxSym@@PAK@Z` | diff |
| 0x418c70 | `?Skip@?$CEnumAuxSymsT@VIMAGE_FILE_EX@@@@UAGJK@Z` | MATCH |
| 0x418cb0 | `?Reset@?$CEnumAuxSymsT@VIMAGE_FILE@@@@UAGJXZ` | MATCH |
| 0x418cb0 | `?Reset@?$CEnumAuxSymsT@VIMAGE_FILE_EX@@@@UAGJXZ` | MATCH |
| 0x418cc0 | `?Init@?$CEnumAuxSymsT@VIMAGE_FILE_EX@@@@SGXXZ` | diff |

## Notes

Next copies the original's odd indexing (auxiliary i of a multi-fetch is read at (iCur+1+iCur+i)*cbSym). The static caches _pAuxSymCur/_pAuxSymAlt are declared, not defined, here.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
