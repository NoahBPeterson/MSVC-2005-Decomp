# cpubsym.obj (link.exe)

First draft (2026-12-13). `src/link/cpubsym.cpp`: 16 functions, 16 written and compiling, 4 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/cpubsym.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00430ed0 | 83 | `?QueryInterface@?$CPubSymT@VIMAGE_FILE@@@@UAGJABU_GUID@@PAPAX@Z` | 33 diff  aligned 22 |
| 0x00430ed0 | 83 | `?QueryInterface@?$CPubSymT@VIMAGE_FILE_EX@@@@UAGJABU_GUID@@PAPAX@Z` | 33 diff  aligned 22 |
| 0x00430f30 | 28 | `?FComdat@?$CPubSymT@VIMAGE_FILE@@@@UAGJPAHPAE@Z` | MATCH |
| 0x00430f30 | 28 | `?FComdat@?$CPubSymT@VIMAGE_FILE_EX@@@@UAGJPAHPAE@Z` | MATCH |
| 0x00430f50 | 18 | `?SymType@?$CPubSymT@VIMAGE_FILE@@@@UAGJPAW4__MIDL___MIDL_itf_objint_0000_0001@@@Z` | MATCH |
| 0x00430f50 | 18 | `?SymType@?$CPubSymT@VIMAGE_FILE_EX@@@@UAGJPAW4__MIDL___MIDL_itf_objint_0000_0001@@@Z` | MATCH |
| 0x00430f70 | 54 | `?Release@?$CPubSymT@VIMAGE_FILE@@@@UAGKXZ` | 20 diff  aligned 18 |
| 0x00430fb0 | 45 | `?ISym@?$CPubSymT@VIMAGE_FILE@@@@UAGJPA_K@Z` | 1 diff  aligned 3 |
| 0x00430fe0 | 252 | `?SzName@?$CPubSymT@VIMAGE_FILE@@@@UAGJPAPAUILinkDataRO@@@Z` | 190 diff  aligned 127 |
| 0x00430fe0 | 252 | `?SzName@?$CPubSymT@VIMAGE_FILE_EX@@@@UAGJPAPAUILinkDataRO@@@Z` | 190 diff  aligned 127 |
| 0x004310e0 | 291 | `?SzNameDefaultSym@?$CPubSymT@VIMAGE_FILE@@@@UAGJPAPAUILinkDataRO@@@Z` | 229 diff  aligned 343 |
| 0x00431210 | 54 | `?Release@?$CPubSymT@VIMAGE_FILE_EX@@@@UAGKXZ` | 20 diff  aligned 18 |
| 0x00431250 | 45 | `?ISym@?$CPubSymT@VIMAGE_FILE_EX@@@@UAGJPA_K@Z` | 1 diff  aligned 3 |
| 0x00431280 | 30 | `?TkFile@?$CPubSymT@VIMAGE_FILE@@@@UAGJPA_K@Z` | 1 diff  aligned 3 |
| 0x00431280 | 30 | `?TkFile@?$CPubSymT@VIMAGE_FILE_EX@@@@UAGJPA_K@Z` | 1 diff  aligned 3 |
| 0x004312a0 | 291 | `?SzNameDefaultSym@?$CPubSymT@VIMAGE_FILE_EX@@@@UAGJPAPAUILinkDataRO@@@Z` | 237 diff  aligned 343 |
