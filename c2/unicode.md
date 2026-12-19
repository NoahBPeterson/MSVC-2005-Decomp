# unicode.obj (c2.dll 14.00.50727.762) -> src/c2/unicode.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/unicode.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10bf7d20 | diff |    48    33 diff  aligned 4  (ours 48 bytes, 18 vs 18 insns)  @GetMsgW@4 |
| 10bf7d50 | MATCH |    64  MATCH  @IsConsole@4 |
| 10bf7d90 | diff |    71    42 diff  aligned 43  (ours 76 bytes, 23 vs 27 insns)  @UncMaxStrLenInCodepage@8 |
| 10bf7de0 | diff |    29     2 diff  aligned 4  (ours 29 bytes, 13 vs 13 insns)  @UncStrIsUTF8@4 |

Local declarations at the top of the .c are to be merged into the shared headers.
