# cimportenumsections.obj (src/link/cimportenumsections.cpp)

First-draft C++ of every function of this module: 4 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 4 compile and bind, **1 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/cimportenumsections.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x421c30 | `?FInit@CImportEnumSections@@IAE_NXZ` | diff |
| 0x421cc0 | `?Release@CImportEnumSections@@UAGKXZ` | diff |
| 0x421d20 | `?Next@CImportEnumSections@@UAGJKPAPAUIObjectContrib@@PAK@Z` | diff |
| 0x421e70 | `?Init@CImportContrib@@EAEXKPAVCObjFileBase@@PAU_IMAGE_SECTION_HEADER@@@Z` | MATCH |

## Notes

CImportEnumSections has its own cache at +0x1c; FInit is custom (this on the stack).

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
