# graph.obj (c2.dll 14.00.50727.762) -> src/c2/graph.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/graph.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10b5cbc0 | diff |    75    55 diff  aligned 59  (ours 75 bytes, 32 vs 34 insns)  @GrAddNode@4 |
| 10b5cc10 | diff |    94   135 diff  aligned 143  (ours 140 bytes, 46 vs 60 insns)  @GrInsertNode@8 |
| 10b5cc70 | diff |   109    94 diff  aligned 69  (ours 109 bytes, 41 vs 38 insns)  @GrAddEdge2@12 |
| 10b5cce0 | MATCH |    77  MATCH  @GrDeleteEdge@8 |
| 10b5cd30 | diff |   123    52 diff  aligned 69  (ours 123 bytes, 50 vs 50 insns)  @GrInitDFOWalk@4 |

Local declarations at the top of the .c are to be merged into the shared headers.
