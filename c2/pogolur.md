# pogolur.obj (c2.dll 14.00.50727.762) -> src/c2/pogolur.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/pogolur.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10cac3c0 | diff |    61    50 diff  aligned 20  (ours 61 bytes, 23 vs 22 insns)  @PogoLurPrep@4 |
| 10cac400 | diff |   114    98 diff  aligned 114  (ours 112 bytes, 47 vs 46 insns)  @PogoLurUnrollFixed@12 |
| 10cac480 | diff |   339   260 diff  aligned 241  (ours 320 bytes, 121 vs 114 insns)  @PogoLurGuardAndPeel@12 |
| 10cac5e0 | diff |   115   110 diff  aligned 58  (ours 112 bytes, 54 vs 51 insns)  @PogoLurUpdateLoopBranch@4 |

Local declarations at the top of the .c are to be merged into the shared headers.
