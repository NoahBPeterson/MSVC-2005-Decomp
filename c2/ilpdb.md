# ilpdb.obj (c2.dll 14.00.50727.762) -> src/c2/ilpdb.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/ilpdb.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10b03150 | diff |   138   104 diff  aligned 35  (ours 138 bytes, 44 vs 43 insns)  @InitializePDB@8 |
| 10b031e0 | diff |   148   114 diff  aligned 86  (ours 148 bytes, 54 vs 54 insns)  @GetMoreIL@12 |

Local declarations at the top of the .c are to be merged into the shared headers.
