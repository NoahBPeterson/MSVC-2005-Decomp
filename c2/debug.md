# debug.obj (c2.dll 14.00.50727.762) -> src/c2/debug.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/debug.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10b23280 | diff |    78    27 diff  aligned 21  (ours 78 bytes, 22 vs 21 insns)  @dboutputToDbOutputStream@4 |
| 10b232d0 | diff |   278   207 diff  aligned 163  (ours 335 bytes, 86 vs 100 insns)  _dbprint |
| 10b233f0 | MATCH |    17  MATCH  @assert@8 |

Local declarations at the top of the .c are to be merged into the shared headers.
