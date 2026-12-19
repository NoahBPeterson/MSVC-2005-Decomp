# ovcheck.obj (c2.dll 14.00.50727.762) -> src/c2/ovcheck.c

First draft: every function written, in address order. Status per function from tools/ltcg.py (diff = compiles, not byte-identical).

Build: `python3 tools/ltcg.py c2.dll src/c2/ovcheck.c  src/c2/bitvect.c --all-internal`

| VA | status | detail |
|---|---|---|
| 10bb9ed0 | diff |   180   158 diff  aligned 123  (ours 186 bytes, 71 vs 71 insns)  @OvMultiplyOverflowed@20 |
| 10bb9f90 | diff |   195   160 diff  aligned 294  (ours 192 bytes, 74 vs 80 insns)  @OvAddOverflowed@20 |
| 10bba060 | diff |   195   160 diff  aligned 285  (ours 192 bytes, 73 vs 79 insns)  @OvSubtractOverflowed@20 |

Local declarations at the top of the .c are to be merged into the shared headers.
