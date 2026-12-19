# clinkdataro.obj (src/link/clinkdataro.cpp)

First-draft C++ of every function of this module: 6 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 6 compile and bind, **2 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/clinkdataro.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x421e90 | `??1CLinkDataRO@@QAE@XZ` | diff |
| 0x421ec0 | `?GetDataPointer@CLinkDataRO@@UAGJPAPAEPAH@Z` | diff |
| 0x421ec0 | `?GetDataPointer@CLinkDataRW@@UAGJPAPAEPAH@Z` | diff |
| 0x421f00 | `?Init@CLinkDataRO@@QAEXPAEI_N1@Z` | MATCH |
| 0x421f60 | `?QueryInterface@CLinkDataRO@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x421fc0 | `?Release@CLinkDataRO@@UAGKXZ` | diff |

## Notes

Release calls the scalar deleting destructor 0x4167c0 in the original; ours inlines delete.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
