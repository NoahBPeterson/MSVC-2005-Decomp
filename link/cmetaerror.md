# cmetaerror.obj (src/link/cmetaerror.cpp)

First-draft C++ of every function of this module: 2 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 2 compile and bind, **0 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/cmetaerror.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x430a20 | `?QueryInterface@CMetaError@@UAGJABU_GUID@@PAPAX@Z` | diff |
| 0x430b70 | `?OnError@CMetaError@@UAGJJI@Z` | diff |

## Notes

CMetaError also appears in cor.cpp (ctor); here only QueryInterface and OnError.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
