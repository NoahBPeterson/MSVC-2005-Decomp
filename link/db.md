# db.obj (src/link/db.cpp)

First-draft C++ of every function of this module: 1 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 1 compile and bind, **1 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/db.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x4325a0 | `?dbsetflags@@YGXPBG0@Z` | MATCH |

## Notes

MATCH.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
