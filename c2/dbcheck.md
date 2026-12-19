# dbcheck.obj (c2.dll 14.00.50727.762) -> src/c2/dbcheck.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/dbcheck.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10b1d510 | diff |   145   106 diff  aligned 160  (ours 128 bytes, 57 vs 54 insns)  @removetmp@8 |
| 10b1d5b0 | diff |   384   255 diff  aligned 86  (ours 404 bytes, 114 vs 115 insns)  @DbCheckSdsuRange@8 |

Local declarations at the top of the .c are to be merged into the shared headers.
