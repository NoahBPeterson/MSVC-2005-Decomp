# lvalue.obj (c2.dll 14.00.50727.762) -> src/c2/lvalue.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/lvalue.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10ccac30 | diff |    81     1 diff  aligned 5  (ours 81 bytes, 19 vs 19 insns)  @VtInit@4 |

Local declarations at the top of the .c are to be merged into the shared headers.
