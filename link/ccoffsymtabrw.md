# ccoffsymtabrw.obj (link.exe)

First draft (2026-12-13). `src/link/ccoffsymtabrw.cpp`: 18 functions, 18 written and compiling, 4 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/ccoffsymtabrw.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00418350 | 83 | `?QueryInterface@?$CCoffSymTabRWT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | 33 diff  aligned 22 |
| 0x00418350 | 83 | `?QueryInterface@?$CCoffSymTabRWT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | 33 diff  aligned 22 |
| 0x004183b0 | 61 | `?Release@?$CCoffSymTabRWT@VIMAGE_FILE@@@@UAGKXZ` | 22 diff  aligned 27 |
| 0x004183f0 | 18 | `?CSymbols@?$CCoffSymTabROT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x004183f0 | 18 | `?CSymbols@?$CCoffSymTabROT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x004183f0 | 18 | `?CSymbols@?$CCoffSymTabRWT@VIMAGE_FILE@@@@UAGJPAK@Z` | MATCH |
| 0x004183f0 | 18 | `?CSymbols@?$CCoffSymTabRWT@VIMAGE_FILE_EX@@@@UAGJPAK@Z` | MATCH |
| 0x00418410 | 158 | `?GetCOFFSymRW@?$CCoffSymTabRWT@VIMAGE_FILE@@@@UAGJKPAPAUICOFFSymRW@@@Z` | 79 diff  aligned 77 |
| 0x004184b0 | 215 | `?EnumCOFFSymRW@?$CCoffSymTabRWT@VIMAGE_FILE@@@@UAGJPAPAUIEnumCOFFSymRW@@@Z` | 167 diff  aligned 219 |
| 0x00418590 | 114 | `?Init@?$CCoffSymTabRWT@VIMAGE_FILE@@@@SGXXZ` | 66 diff  aligned 107 |
| 0x00418610 | 61 | `?Release@?$CCoffSymTabRWT@VIMAGE_FILE_EX@@@@UAGKXZ` | 22 diff  aligned 27 |
| 0x00418650 | 158 | `?GetCOFFSymRW@?$CCoffSymTabRWT@VIMAGE_FILE_EX@@@@UAGJKPAPAUICOFFSymRW@@@Z` | 79 diff  aligned 77 |
| 0x004186f0 | 108 | `?EmitCOFFSymbolTable@?$CCoffSymTabRWT@VIMAGE_FILE@@@@UAGJPAEK@Z` | 77 diff  aligned 22 |
| 0x004186f0 | 108 | `?EmitCOFFSymbolTable@?$CCoffSymTabRWT@VIMAGE_FILE_EX@@@@UAGJPAEK@Z` | 77 diff  aligned 22 |
| 0x00418760 | 215 | `?EnumCOFFSymRW@?$CCoffSymTabRWT@VIMAGE_FILE_EX@@@@UAGJPAPAUIEnumCOFFSymRW@@@Z` | 167 diff  aligned 219 |
| 0x00418840 | 114 | `?Init@?$CCoffSymTabRWT@VIMAGE_FILE_EX@@@@SGXXZ` | 66 diff  aligned 107 |
| 0x004188c0 | 83 | `?QueryInterface@?$CEnumSymRWT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | 33 diff  aligned 22 |
| 0x004188c0 | 83 | `?QueryInterface@?$CEnumSymRWT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | 33 diff  aligned 22 |
