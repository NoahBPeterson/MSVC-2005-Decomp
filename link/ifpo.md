# ifpo.obj (link.exe)

First draft (2026-12-13). `src/link/ifpo.cpp`: 4 functions, 4 written and compiling, 1 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/ifpo.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t-" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x00455f10 | 190 | `?FPOInit@@YG_NK@Z` | 18 diff  aligned 40 |
| 0x00455fd0 | 99 | `?FPOAddFpo@@YG_NKPAU_FPO_DATA@@K@Z` | 1 diff  aligned 2 |
| 0x00456040 | 33 | `?cmpifpo@@YAHPBX0@Z` | MATCH |
| 0x00456070 | 1002 | `?FPOUpdate@@YG_NPAUFPOI@@@Z` | 659 diff  aligned 1581 |
