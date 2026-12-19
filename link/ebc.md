# ebc.obj (link.exe)

First draft (2026-12-13). `src/link/ebc.cpp`: 5 functions, 5 written and compiling, 0 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/ebc.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00449610 | 42 | `?FEbcSkipRelocation@@YG_NPAUCON@@G_N@Z` | 47 diff  aligned 62 |
| 0x00449640 | 920 | `?ApplyEbcFixups@@YGXPAUCON@@PAU_IMAGE_RELOCATION@@KPAEAAV?$COMRefPtr@UICOFFSymTabRW@@@@PAVIMAGE@@KPBK@Z` | 806 diff  aligned 630 |
| 0x004499e0 | 127 | `?EbcLinkerInit@@YGXPAVIMAGE@@PA_N@Z` | 57 diff  aligned 74 |
| 0x00449a60 | 347 | `?CEbcBaseRelocs@@YGKPAVIMAGE@@PAUCON@@AAV?$COMRefPtr@UICOFFSymTabRO@@@@KPAU_IMAGE_RELOCATION@@KK@Z` | 361 diff  aligned 394 |
| 0x00449bc0 | 208 | `?SzEbcRelocationType@@YGPBGGPAGPA_N@Z` | 127 diff  aligned 184 |
