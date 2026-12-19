# fpo.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/fpo.c src/c2/bitvect.c --all-internal`

All 13 functions are written; 13 compile and score; 1 MATCH. Local types, field overlays, globals and prototypes are in the "local declarations" block at the top of fpo.c, for merging into the shared headers.

Argument roles of the register-passed functions (FpoAddFunc: f edx, ebpOff ecx, ebxOff eax, isSeh stack; FpoShrunkrecord: start ecx, end eax) were read from the disassembly. FpoGenerateFuncFPO passes its trailing cb argument through; in 14.00 the callback is called as cb(ctx, FRAMEDATA*). The twelve FPO program strings are in FpoAddFunc/FpoCalcEbpProg.

| function | VA | status |
|---|---|---|
| FpoShrinkWrapRegisterOffsetHelper | 10c2de10 | diff (441 aligned 435) |
| FpoHandleOutOfLineCode | 10c2e060 | diff (477 aligned 411) |
| FpoGenerateFuncFPO | 10c2e230 | diff (221 aligned 195) |
| FpoShrunkrecord | 10c2e300 | diff (226 aligned 335) |
| FpoSehrecord | 10c2e3f0 | diff (315 aligned 378) |
| FpoBeginframedata | 10c2e540 | diff (194 aligned 188) |
| FpoCalcEbpProg | 10c2e610 | diff (125 aligned 104) |
| FpoAddFunc | 10c2e6d0 | diff (537 aligned 497) |
| FpoGenKeySpec | 10c2e8c0 | diff (82 aligned 38) |
| FpoGetStringOffsetFromKey | 10c2e920 | MATCH |
| FpoAddFuncToTable | 10c2e960 | diff (53 aligned 44) |
| FpoAppendOffsets | 10c2e9a0 | diff (347 aligned 465) |
| FpoLengthOfInt | 10c2eae0 | diff (15 aligned 8) |
