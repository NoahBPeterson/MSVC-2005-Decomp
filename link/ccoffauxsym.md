# ccoffauxsym.obj (link.exe)

First draft (2026-12-13). `src/link/ccoffauxsym.cpp`: 32 functions, 32 written and compiling, 30 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/ccoffauxsym.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00415f40 | 76 | `?ISection@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAH@Z` | MATCH |
| 0x00415f90 | 31 | `?ISection@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAH@Z` | MATCH |
| 0x00415fb0 | 21 | `?MiscTotalSize@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x00415fb0 | 21 | `?MiscTotalSize@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00415fd0 | 83 | `?QueryInterface@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | 33 diff  aligned 22 |
| 0x00415fd0 | 83 | `?QueryInterface@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | 33 diff  aligned 22 |
| 0x00416030 | 14 | `?Release@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGKXZ` | MATCH |
| 0x00416030 | 14 | `?Release@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGKXZ` | MATCH |
| 0x00416040 | 46 | `?ImgAuxSym@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAE@Z` | MATCH |
| 0x00416070 | 44 | `?ImgAuxSym@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAE@Z` | MATCH |
| 0x004160a0 | 22 | `?CRelocs@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x004160a0 | 22 | `?CRelocs@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x004160a0 | 22 | `?MiscLineNo@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x004160c0 | 22 | `?CLineNo@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x004160c0 | 22 | `?CLineNo@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x004160e0 | 21 | `?CheckSum@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x004160e0 | 21 | `?CheckSum@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00416100 | 21 | `?SelType@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAE@Z` | MATCH |
| 0x00416100 | 21 | `?SelType@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAE@Z` | MATCH |
| 0x00416120 | 20 | `?Length@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x00416120 | 20 | `?Length@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00416120 | 20 | `?NewSymCrc@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x00416120 | 20 | `?NewSymCrc@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00416120 | 20 | `?TagIndex@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x00416120 | 20 | `?TagIndex@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00416140 | 20 | `?AuxType@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAE@Z` | MATCH |
| 0x00416140 | 20 | `?AuxType@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAE@Z` | MATCH |
| 0x00416160 | 48 | `?FileName@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAEK@Z` | MATCH |
| 0x00416160 | 48 | `?FileName@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAEK@Z` | MATCH |
| 0x00416190 | 21 | `?TokenDef@?$CCoffAuxSymT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x00416190 | 21 | `?TokenDef@?$CCoffAuxSymT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x004161b0 | 148 | `_IsEqualGUID@8` | MATCH |
