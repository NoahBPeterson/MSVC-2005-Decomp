# iltcg.obj (c2.dll 14.00.50727.762) -> src/c2/iltcg.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/iltcg.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10b60960 | not compiling / not bound | |
| 10b60a00 | not compiling / not bound | |
| 10b60a90 | diff |   274   228 diff  aligned 255  (ours 274 bytes, 106 vs 102 insns)  @IltcgInit@12 |

Local declarations at the top of the .c are to be merged into the shared headers.
