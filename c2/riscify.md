# riscify.obj (c2.dll 14.00.50727.762) -> src/c2/riscify.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/riscify.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10c5ecd0 | MATCH |    31  MATCH  @RegnumFindInLeafList@8 |
| 10c5ecf0 | diff |   495   420 diff  aligned 220  (ours 495 bytes, 161 vs 157 insns)  @RiscUndoOne@12 |

Local declarations at the top of the .c are to be merged into the shared headers.
