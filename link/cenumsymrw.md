# cenumsymrw.obj (src/link/cenumsymrw.cpp)

First-draft C++ of every function of this module: 2 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 2 compile and bind, **0 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/cenumsymrw.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x419c90 | `?Next@?$CEnumSymRWT@VIMAGE_FILE@@@@UAGJKPAPAUICOFFSymRW@@PAK@Z` | diff |
| 0x419da0 | `?Next@?$CEnumSymRWT@VIMAGE_FILE_EX@@@@UAGJKPAPAUICOFFSymRW@@PAK@Z` | diff |

## Notes

Same shape as cenumsymro Next; the single-element path does an inline AddRef (cRef = 1).

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
