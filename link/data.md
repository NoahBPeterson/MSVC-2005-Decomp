# data.obj (src/link/data.cpp)

First-draft C++ of every function of this module: 14 written, all in address order with `// @ 0x<va>` markers (ICF aliases included); 14 compile and bind, **0 MATCH**.

## Build

    python3 tools/ltcg.py link.exe src/link/data.cpp --all-internal \
        --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc"

## Functions

| VA | symbol | status |
|---|---|---|
| 0x4324b0 | `??0?$Map@PAUEXTERNAL@@UTKMOD@@V?$LHashClass2@PAX$06$02@@@@QAE@I@Z` | diff |
| 0x4324b0 | `??0?$Map@PAUEXTERNAL@@UWEAK_DEFAULT@@V?$LHashClass2@PAX$06$02@@@@QAE@I@Z` | diff |
| 0x4324b0 | `??0?$Map@PAUEXTERNAL@@_KV?$LHashClass2@PAX$06$02@@@@QAE@I@Z` | diff |
| 0x432580 | `??1?$Array@D@@QAE@XZ` | diff |
| 0x432580 | `??1?$Array@I@@QAE@XZ` | diff |
| 0x432580 | `??1?$Array@K@@QAE@XZ` | diff |
| 0x432580 | `??1?$Array@PAD@@QAE@XZ` | diff |
| 0x432580 | `??1?$Array@PAG@@QAE@XZ` | diff |
| 0x432580 | `??1?$Array@PAUCON@@@@QAE@XZ` | diff |
| 0x432580 | `??1?$Array@PAUEXTERNAL@@@@QAE@XZ` | diff |
| 0x432580 | `??1?$Array@PAULIB@@@@QAE@XZ` | diff |
| 0x432580 | `??1?$Array@PAUMOD@@@@QAE@XZ` | diff |
| 0x432580 | `??1?$Array@PBG@@QAE@XZ` | diff |
| 0x432580 | `??1ISet@@QAE@XZ` | diff |

## Notes

Compiled with /EHsc (the Map constructor has an EH frame). Array<T>::~Array and ISet::~ISet are one folded body; our `if (rg)` shape differs slightly. Map constructor uses PvAllocInl, the original uses an overflow-checked operator new[].

Local declarations (classes, globals, prototypes) sit in a block at the top of the .cpp, to merge into link.h later.
