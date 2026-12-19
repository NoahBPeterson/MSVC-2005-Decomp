# cmetadatahandler.obj (src/link/cmetadatahandler.cpp)

First-draft C++ of every function of this module: 4 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 4 compile and bind, **2 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/cmetadatahandler.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x4307a0 | `?QueryInterface@CMetadataHandler@@UAGJABU_GUID@@PAPAX@Z` | diff |
| 0x4309c0 | `?AddRef@CMetadataHandler@@UAGKXZ` | MATCH |
| 0x4309d0 | `?Release@CMetadataHandler@@UAGKXZ` | diff |
| 0x430a00 | `?MarkToken@CMetadataHandler@@UAGJI@Z` | MATCH |

## Notes

IHostFilter at +0, IMapToken at +4; the Map slot of IMapToken is defined elsewhere.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
