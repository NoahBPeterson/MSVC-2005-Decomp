# cimportcontrib.obj (src/link/cimportcontrib.cpp)

First-draft C++ of every function of this module: 5 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 5 compile and bind, **2 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/cimportcontrib.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x4218d0 | `?PbContents@CImportContrib@@UAGJPAEKPAK@Z` | MATCH |
| 0x421930 | `?PbContentsRO@CImportContrib@@UAGJPAPAUILinkDataRO@@@Z` | diff |
| 0x421a20 | `?PbContentsRW@CImportContrib@@UAGJPAPAUILinkDataRW@@@Z` | diff |
| 0x421b00 | `?RgRelocs@CImportContrib@@UAGJPAPAUILinkDataRO@@@Z` | diff |
| 0x421bd0 | `?RgRelocsEx@CImportContrib@@UAGJPAEK@Z` | MATCH |

## Notes

CImplib emitter tables and the import object's fields are accessed by offset (0x58f/0x5b4/0x5fc). CLinkDataRO::malloc 0x416a60 is called with an unused this.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
