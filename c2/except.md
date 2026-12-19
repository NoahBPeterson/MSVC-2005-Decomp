# except.obj (c2.dll, 30 functions, 12075 bytes)

Build: `python3 tools/ltcg.py c2.dll src/c2/except.c src/c2/bitvect.c --all-internal`

First draft. All 30 functions are written in address order and compile. 3 MATCH (free_seh_label, current_try, EhTupIsAsyncStateUpdate); the rest are diff.

Uncertain spots: SEHINFO field names beyond +0x0c..+0x18 (labels at +0x1c..+0x34 are guesses); process_SEH 0x2d6 case (filter-end/handler label sequence); SehAddOptConstraints finally-depth bookkeeping (PogoFlag 2 / intrinsic 0x6d9 block) and the volatile-copy temporaries; SehGetScopeGotoLabel's return value and the loop over try records; emit_SEH_debug label roles; SehFixFinallyFlow call branch target. iv_* use shared static helpers (MakeIvArg/MakeIvIntrinsic) where the original open-codes everything, so size differs much. `local declarations` block at the top lists types/globals to merge.

| VA | function | status |
|---|---|---|
| 10c6e5e0 | diff | diff |
| 10c6e630 | diff | diff |
| 10c6e6d0 | diff | diff |
| 10c6e810 | @free_seh_label@8 | MATCH |
| 10c6e860 | diff | diff |
| 10c6ea80 | diff | diff |
| 10c6eb60 | diff | diff |
| 10c6f5c0 | diff | diff |
| 10c6f6a0 | diff | diff |
| 10c6f7b0 | diff | diff |
| wrong | orig | diff |
| 10c707b0 | diff | diff |
| 10c70850 | diff | diff |
| 10c70890 | diff | diff |
| 10c708f0 | diff | diff |
| 10c70930 | diff | diff |
| 10c70a60 | diff | diff |
| 10c70ac0 | diff | diff |
| 10c70c80 | diff | diff |
| 10c70d60 | diff | diff |
| 10c70df0 | diff | diff |
| 10c70f80 | diff | diff |
| wrong | orig | diff |
| 10c710d0 | diff | diff |
| wrong | orig | diff |
| 10c71220 | diff | diff |
| 10c71260 | diff | diff |
| 10c712a0 | diff | diff |
| 10c712c0 | @current_try@0 | MATCH |
| 10c712d0 | @EhTupIsAsyncStateUpdate@4 | MATCH |
