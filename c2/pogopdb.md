# pogopdb.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/pogopdb.c src/c2/bitvect.c --all-internal`

All 8 functions are written; 8 compile and score; 0 MATCH. Local types, field overlays, globals and prototypes are in the "local declarations" block at the top of pogopdb.c, for merging into the shared headers.

PGO database glue. Pogo database API and globals are local externs. PogoDumpPGUReport is a structured rewrite from the Ghidra C (message ids from GetMsgW are not recovered; the report layout is inferred). PGUSortSelector is the qsort comparator on the i64 count at +8, heaviest first.

| function | VA | status |
|---|---|---|
| PogoDbFatal | 10caf7b0 | diff (33 aligned 22) |
| PogoOpenDatabase | 10caf7f0 | diff (280 aligned 481) |
| PogoCloseDatabase | 10cafa30 | diff (107 aligned 92) |
| PogoDumpPGUReport | 10cafae0 | diff (1818 aligned 2458) |
| PGUSortSelector | 10cb03d0 | diff (69 aligned 22) |
| PogoGetVCallSymbol | 10cb0410 | diff (96 aligned 73) |
| PogoLocateDataSet | 10cb04b0 | diff (40 aligned 36) |
| PogoQueryLinearFlowInlinee | 10cb04f0 | diff (126 aligned 214) |
