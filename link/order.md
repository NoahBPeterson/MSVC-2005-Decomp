# order.obj (link.exe)

First draft (2026-12-13). `src/link/order.cpp`: 3 functions, 3 written and compiling, 0 MATCH (ltcg.py, one module). Names and field names are guesses from the disassembly; new structs, interfaces and prototypes are in the block at the top of the .cpp headed "local declarations: to merge into the shared headers".

Build:

    python3 tools/ltcg.py link.exe src/link/order.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal

| va | size | function | status |
|---|---|---|---|
| 0x004857f0 | 461 | `?VerboseOrder@IMAGE@@AAEXXZ` | 362 diff  aligned 354 |
| 0x004859c0 | 790 | `?CconOrderFile@@YGKPAUST@@PAPAPAUCON@@PAVIMAGE@@PBG@Z` | 662 diff  aligned 361 |
| 0x00485ce0 | 398 | `?OrderSemantics@IMAGE@@AAEXXZ` | diff (bound by marker; ltcg shows the original name differently) |
