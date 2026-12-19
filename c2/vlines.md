# vlines.obj (c2.dll 14.00.50727.762) -> src/c2/vlines.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/vlines.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10b03ef0 | diff |   175    82 diff  aligned 64  (ours 176 bytes, 52 vs 53 insns)  @LinSetLinenum@4 |
| 10b03fa0 | diff |    80    41 diff  aligned 29  (ours 80 bytes, 29 vs 35 insns)  @LinVirtualToPhysicalLine@4 |
| 10b03ff0 | diff |   106    74 diff  aligned 43  (ours 96 bytes, 39 vs 33 insns)  @LinVirtualToPhysicalExtended@12 |

Local declarations at the top of the .c are to be merged into the shared headers.
