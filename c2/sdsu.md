# sdsu.obj (c2.dll, cl 14.00.50727.762): first draft

Source: `src/c2/sdsu.c`. 25 functions in original address order, each with a `// 0x<VA>` comment. All 25 compile; 5 byte-match
(first draft, no byte-matching effort). The shared-header additions are collected in the `local declarations` block at the top of the file.

Build and check:

    python3 tools/ltcg.py c2.dll src/c2/sdsu.c src/c2/bitvect.c --all-internal

(the MATCH lines for Fbv*/Sbv* in that output are bitvect.c's.)

## Per-function status

| VA | function | orig bytes | status | detail (ours vs original) |
|---|---|---|---|---|
| 0x10bde700 | SduReplicateDeftree | 338 | diff | ours 320 bytes, 132 vs 122 insns |
| 0x10bde860 | cant_replicate | 197 | MATCH |  |
| 0x10bde930 | SduReplicatePureTree | 341 | diff | ours 372 bytes, 120 vs 127 insns |
| 0x10bdea90 | SduRemoveBLTUse | 470 | diff | ours 464 bytes, 155 vs 162 insns |
| 0x10bdec70 | SduRemoveNoEffectDef | 526 | diff | ours 544 bytes, 195 vs 196 insns |
| 0x10bdee80 | SduRemoveNoEffect | 1062 | diff | ours 896 bytes, 374 vs 322 insns |
| 0x10bdf2b0 | SduRemoveNoEffectLeaf | 555 | diff | ours 496 bytes, 196 vs 181 insns |
| 0x10bdf4e0 | SduCheckSafeToRemoveDst | 105 | diff | ours 96 bytes, 37 vs 36 insns |
| 0x10bdf550 | SduCheckSafeToRemove | 90 | diff | ours 90 bytes, 36 vs 36 insns |
| 0x10bdf5b0 | SduHoistTuple | 389 | diff | ours 384 bytes, 134 vs 140 insns |
| 0x10bdf740 | SduRemoveTuple | 434 | diff | ours 461 bytes, 148 vs 158 insns |
| 0x10bdf900 | SduTreeHasSideEffect | 117 | MATCH |  |
| 0x10bdf980 | SduMoveTreeAfter | 105 | MATCH |  |
| 0x10bdf9f0 | SduMoveTreeBefore | 105 | MATCH |  |
| 0x10bdfa60 | SduMoveExpr | 107 | MATCH |  |
| 0x10bdfad0 | SduRemoveTree | 215 | diff | ours 215 bytes, 80 vs 82 insns |
| 0x10bdfbb0 | remove_tmpreg | 386 | diff | ours 368 bytes, 123 vs 123 insns |
| 0x10bdfd40 | removesym | 90 | diff | ours 99 bytes, 37 vs 41 insns |
| 0x10bdfda0 | SduTreeTop | 235 | diff | ours 238 bytes, 70 vs 71 insns |
| 0x10bdfe90 | SduTreeRoot | 66 | diff | ours 69 bytes, 26 vs 27 insns |
| 0x10bdfee0 | SduWalkTree2 | 90 | diff | ours 90 bytes, 41 vs 43 insns |
| 0x10bdff40 | SduTreeQuerySideEffect2 | 139 | diff | ours 140 bytes, 56 vs 55 insns |
| 0x10bdffd0 | SduHasMballo | 109 | diff | ours 109 bytes, 46 vs 51 insns |
| 0x10be0040 | SduHoistArgs | 475 | diff | ours 448 bytes, 152 vs 143 insns |
| 0x10be0220 | SduUnnestTrees | 284 | diff | ours 286 bytes, 100 vs 102 insns |
