# clinkdatarw.obj (src/link/clinkdatarw.cpp)

First-draft C++ of every function of this module: 2 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 2 compile and bind, **1 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/clinkdatarw.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x421ff0 | `?QueryInterface@CLinkDataRW@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x422050 | `?Release@CLinkDataRW@@UAGKXZ` | diff |

## Notes

Release inlines the destructor of CLinkDataRW.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
