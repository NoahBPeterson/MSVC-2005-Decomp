# lglobopt.obj (src/c2/lglobopt.c)

First draft (see docs/c2/decomp.md): every function written in original address order, compiling under `ltcg.py` /LTCG; no byte-matching effort yet.

Build: `python3 tools/ltcg.py c2.dll src/c2/lglobopt.c src/c2/bitvect.c --all-internal`

Result: 12 functions written, 12 compiling, 0 MATCH.

No shared header was edited: new types, globals and prototypes are in the block "local declarations: to merge into the shared headers" at the top of the .c file.

| VA | Function | Bytes | Status |
|---|---|---|---|
| 10cc9e20 | @LateGlobalOptimize@16 | 322 | compiling, diff, aligned 232 |
| 10cc9f70 | @LgoInitValueTable@4 | 584 | compiling, diff, aligned 543 |
| 10cca1c0 | @LgoCreateSideEffect@8 | 155 | compiling, diff, aligned 105 |
| 10cca260 | @LgoDeadCode@4 | 975 | compiling, diff, aligned 395 |
| 10cca630 | @LgoCanDeleteTup@4 | 268 | compiling, diff, aligned 120 |
| 10cca740 | @LgoInitFgDead@4 | 48 | compiling, diff, aligned 3 |
| 10cca770 | @LgoIsSpecialInstr@4 | 60 | compiling, diff, aligned 30 |
| 10cca7b0 | @LgoMarkTreeVisited@8 | 234 | compiling, diff, aligned 96 |
| 10cca8a0 | @LgoMarkTreeRecurseSrc@12 | 191 | compiling, diff, aligned 147 |
| 10cca960 | @LgoDelete@4 | 209 | compiling, diff, aligned 89 |
| 10ccaa40 | @LgoAddCvts@8 | 66 | compiling, diff, aligned 62 |
| 10ccaa90 | @LgoTrackHiZero@4 | 416 | compiling, diff, aligned 244 |

Notes: Needs lglobmd (LmdBegin/LmdEnd/LmdEvaluateHiZero/LmdIsSpecialInstr) and sizemd (InstrFixesPartialStall) linked to bind callee conventions; the late-global-optimizer value table (ValTable, VtInit) belongs to another module.
