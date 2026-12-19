# ssa_seh.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/ssa_seh.c src/c2/bitvect.c --all-internal`

All 11 functions are written; 11 compile and score; 1 MATCH. Local types, field overlays, globals and prototypes are in the "local declarations" block at the top of ssa_seh.c, for merging into the shared headers.

Register-argument roles of SsaReachesThroughHandler, SsaTryRegionLCA, SsaDefReachesAsynchronously and SsaBasedGnarlyEhDefTD are guessed (Ghidra dropped them).

| function | VA | status |
|---|---|---|
| SsaFindContainingSehTry | 10be3060 | diff (40 aligned 13) |
| SsaSehCollectUseFromDef | 10be30c0 | diff (415 aligned 378) |
| SsaDefIsTryWithExcept | 10be32c0 | MATCH |
| SsaReachesThroughHandler | 10be3300 | diff (79 aligned 98) |
| SsaDefReachesAsynchronously | 10be3350 | diff (444 aligned 458) |
| SsaTryRegionLCA | 10be3490 | diff (115 aligned 56) |
| SsaOptimizeWriteThru | 10be3510 | diff (127 aligned 116) |
| SsaSehMarkWriteThru | 10be35c0 | diff (98 aligned 8) |
| SsaBasedGnarlyEhDefTD | 10be3660 | diff (531 aligned 577) |
| SsaDeriveWriteThroughScalarsTD | 10be37f0 | diff (501 aligned 150) |
| SsaDeriveEHWriteThroughScalars | 10be3a10 | diff (556 aligned 365) |
