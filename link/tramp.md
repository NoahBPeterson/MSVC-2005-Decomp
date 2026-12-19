# tramp.obj (src/link/tramp.cpp)

First-draft C++ of every function of this module: 3 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 3 compile and bind, **0 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/tramp.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x49a4d0 | `?Init@TrampSyms@@QAEXW4TRAMP_e@@II@Z` | diff |
| 0x49a560 | `?CreateSym@TrampSyms@@QAEXKKKKHH@Z` | diff |
| 0x49a650 | `?CompressSyms@TrampSyms@@QAEXXZ` | diff |

## Notes

Methods act on the global g_trampSyms (this folded); a probe caller calling them on g_trampSyms is not written.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
