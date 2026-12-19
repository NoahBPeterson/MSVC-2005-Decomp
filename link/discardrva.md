# discardrva.obj (src/link/discardrva.cpp)

First-draft C++ of every function of this module: 2 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 2 compile and bind, **0 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/discardrva.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x43abf0 | `?append@DiscardRVA@@QAEXKK@Z` | diff |
| 0x43ac40 | `?setSize@?$Array@URVACB@@@@QAEHI@Z` | diff |

## Notes

this is always g_discardRva in the original (folded); no probe written.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
