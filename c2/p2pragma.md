# p2pragma.obj (c2.dll 14.00.50727.762) -> src/c2/p2pragma.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/p2pragma.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10bba130 | diff |   709   488 diff  aligned 479  (ours 749 bytes, 238 vs 243 insns)  @read_pragma_info@4 |
| 10bba400 | diff |   179   144 diff  aligned 158  (ours 160 bytes, 61 vs 63 insns)  @ReadWarningInfo@8 |

Local declarations at the top of the .c are to be merged into the shared headers.
