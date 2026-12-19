# get_err.obj (c2.dll 14.00.50727.762) -> src/c2/get_err.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/get_err.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10b02850 | diff |   112    86 diff  aligned 95  (ours 112 bytes, 42 vs 45 insns)  @preload_msgs@0 |
| 10b028c0 | diff |   172    79 diff  aligned 51  (ours 172 bytes, 59 vs 59 insns)  @get_msg@8 |
| 10b02970 | diff |   157    99 diff  aligned 131  (ours 158 bytes, 44 vs 44 insns)  @get_message@4 |

Local declarations at the top of the .c are to be merged into the shared headers.
