# memallo.obj (c2.dll 14.00.50727.762) -> src/c2/memallo.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/memallo.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10b03b60 | diff |   341   241 diff  aligned 80  (ours 336 bytes, 139 vs 132 insns)  @getmem@8 |
| 10b03cc0 | diff |    31    23 diff  aligned 18  (ours 31 bytes, 13 vs 17 insns)  @p2malloc@4 |
| 10b03ce0 | diff |    51    56 diff  aligned 43  (ours 62 bytes, 23 vs 28 insns)  @p2wcsdup@4 |
| 10b03d20 | diff |    86     6 diff  aligned 8  (ours 86 bytes, 39 vs 39 insns)  @freelst@4 |
| 10b03d80 | MATCH |    57  MATCH  @freemem@4 |
| 10b03dc0 | MATCH |   124  MATCH  @realfreeallpools@0 |
| 10b03e40 | diff |    52    51 diff  aligned 15  (ours 48 bytes, 23 vs 22 insns)  @pstrdup@8 |
| 10b03e80 | diff |   101    65 diff  aligned 72  (ours 101 bytes, 44 vs 47 insns)  @pstrconcatdup@12 |

Local declarations at the top of the .c are to be merged into the shared headers.
