# cpp.obj (src/link/cpp.cpp)

First-draft C++ of every function of this module: 1 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 1 compile and bind, **0 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/cpp.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x430bc0 | `?SzOutputSymbolName@@YGPAGPBD_N@Z` | diff |

## Notes

Same size as the original (771 bytes); differs in register allocation. The prefix table is a function-local static.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
