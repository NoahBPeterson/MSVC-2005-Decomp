# ssa_core.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/ssa_core.c src/c2/bitvect.c --all-internal`

All 8 functions are written; 8 compile and score; 0 MATCH. Local types, field overlays, globals and prototypes are in the "local declarations" block at the top of ssa_core.c, for merging into the shared headers.

SbvNextEx/SbvSetBit are written as calls and inline copies; the empty block loop at the end of SsaConstructIDF is dropped.

| function | VA | status |
|---|---|---|
| SsaDeriveDomTree | 10be24c0 | diff (258 aligned 280) |
| SsaConstructIDF | 10be2630 | diff (547 aligned 373) |
| SsaInsertVirtualDominanceFrontier | 10be28a0 | diff (589 aligned 507) |
| SsaColor | 10be2b30 | diff (146 aligned 74) |
| SsaSetContainingBlocks | 10be2be0 | diff (36 aligned 10) |
| SsaClearContainingBlocks | 10be2c20 | diff (37 aligned 9) |
| SsaPrunePhis | 10be2c60 | diff (836 aligned 669) |
| SsaClearPhiVisited | 10be3010 | diff (7 aligned 4) |
