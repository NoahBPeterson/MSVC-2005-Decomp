# ccoffenumsections.obj (src/link/ccoffenumsections.cpp)

First-draft C++ of every function of this module: 6 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 6 compile and bind, **2 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/ccoffenumsections.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x416a90 | `?Release@CCoffEnumSections@@UAGKXZ` | diff |
| 0x416ad0 | `?Next@CCoffEnumSections@@UAGJKPAPAUIObjectContrib@@PAK@Z` | diff |
| 0x416c10 | `?QueryInterface@CCoffContrib@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x416c10 | `?QueryInterface@CCoffEnumSections@@UAGJABU_GUID@@PAPAX@Z` | MATCH |
| 0x416c70 | `??2CCoffContrib@@SGPAXI@Z` | diff |
| 0x416c70 | `??2CImportContrib@@SGPAXI@Z` | diff |

## Notes

operator new is folded to a constant size (0x18) in the original; a probe caller would be needed to match.

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
