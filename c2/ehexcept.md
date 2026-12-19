# ehexcept.obj (c2.dll, cl 14.00.50727.762): first draft

Source: `src/c2/ehexcept.c`. 48 functions in original address order, each with a `// 0x<VA>` comment. All 48 compile; 0 byte-match
(first draft, no byte-matching effort).

Build and check:

    python3 tools/ltcg.py c2.dll src/c2/ehexcept.c src/c2/bitvect.c --all-internal

(the 13 MATCH lines in that output are bitvect.c's.)

## Per-function status

All rows are `diff` (compiles, does not match). `orig`/`ours` = bytes; insns = ours vs original.

| VA | function | orig | ours | insns (ours vs orig) |
|---|---|---|---|---|
| 0x10c66d40 | precanon_CxxEH | 113 | 175 | 30 vs 42 |
| 0x10c66dc0 | preprocess_EH | 1039 | 960 | 319 vs 292 |
| 0x10c671d0 | new_ehtry | 94 | 80 | 35 vs 35 |
| 0x10c67230 | new_catch | 139 | 139 | 45 vs 44 |
| 0x10c672c0 | new_finally | 59 | 48 | 21 vs 26 |
| 0x10c67300 | EhNewCatchLabel | 113 | 112 | 42 vs 42 |
| 0x10c67380 | fix_function_popstate_early_ivmbarg | 104 | 80 | 44 vs 39 |
| 0x10c673f0 | fix_function_popstate | 321 | 325 | 100 vs 102 |
| 0x10c67540 | CxxEH_canons | 1906 | 1664 | 574 vs 504 |
| 0x10c67cc0 | canon_OPEHTRYCATCH | 167 | 171 | 52 vs 53 |
| 0x10c67d70 | canon_OPPUSHSTATE | 2362 | 2336 | 723 vs 713 |
| 0x10c686b0 | canon_OPDTORACTION | 2508 | 1632 | 772 vs 512 |
| 0x10c69080 | canon_OPPOPSTATE | 325 | 320 | 117 vs 120 |
| 0x10c691d0 | TupIsReturnFromCatch | 71 | 71 | 26 vs 26 |
| 0x10c69220 | postprocess_CxxEH | 3011 | 1856 | 965 vs 607 |
| 0x10c69df0 | get_handler_thunk_label | 116 | 112 | 41 vs 41 |
| 0x10c69e70 | init_ehinfo | 223 | 96 | 46 vs 33 |
| 0x10c69f50 | reinit_ehinfo | 173 | 32 | 36 vs 9 |
| 0x10c6a000 | allocate_ehflag | 261 | 256 | 78 vs 86 |
| 0x10c6a110 | new_ehinfo | 95 | 122 | 32 vs 45 |
| 0x10c6a170 | new_copy_ehinfo | 168 | 168 | 59 vs 58 |
| 0x10c6a220 | ehstate_push | 83 | 80 | 26 vs 29 |
| 0x10c6a280 | get_ehinfo | 44 | 32 | 16 vs 15 |
| 0x10c6a2b0 | EhSyncWalk | 910 | 954 | 286 vs 337 |
| 0x10c6a640 | EhSyncCleanDtor | 289 | 240 | 106 vs 90 |
| 0x10c6a770 | EhStateNumbering | 4150 | 2864 | 1285 vs 891 |
| 0x10c6b7b0 | EhLowerArgplaceArgs | 147 | 149 | 58 vs 57 |
| 0x10c6b850 | EhRemoveArgplace | 108 | 64 | 43 vs 28 |
| 0x10c6b8c0 | EhInitEhCodegen | 263 | 287 | 81 vs 86 |
| 0x10c6b9d0 | EhRemoveExitGotos | 75 | 75 | 32 vs 35 |
| 0x10c6ba20 | NumOPPUSHSTATE | 479 | 517 | 164 vs 175 |
| 0x10c6bc00 | EhgColor | 73 | 73 | 19 vs 18 |
| 0x10c6bc50 | EhGenFunclet | 347 | 410 | 98 vs 106 |
| 0x10c6bdb0 | NumOPDTORACTION | 1453 | 1360 | 457 vs 429 |
| 0x10c6c360 | NumOPPOPSTATE | 216 | 176 | 86 vs 61 |
| 0x10c6c440 | NumOPCATCH | 178 | 230 | 54 vs 69 |
| 0x10c6c500 | NumOPEHENDTRY | 145 | 149 | 51 vs 51 |
| 0x10c6c5a0 | EhFreeOPPUSHSTATE | 203 | 192 | 56 vs 58 |
| 0x10c6c670 | EhFreeLabel | 372 | 394 | 102 vs 108 |
| 0x10c6c7f0 | EhFreeOPEHTRY | 111 | 120 | 39 vs 43 |
| 0x10c6c860 | ComEHCleanupDeadTuples | 211 | 211 | 77 vs 79 |
| 0x10c6c940 | analyze_dtorlist | 295 | 256 | 123 vs 109 |
| 0x10c6ca70 | pop_mbargs | 1004 | 784 | 310 vs 240 |
| 0x10c6ce60 | EhFuncletStackAlloc | 81 | 64 | 32 vs 32 |
| 0x10c6cec0 | EhCatchObjectAlloc | 262 | 224 | 91 vs 82 |
| 0x10c6cfd0 | EhMakeFunclet | 131 | 112 | 45 vs 35 |
| 0x10c6d060 | EhMainstreamFunclet | 395 | 352 | 127 vs 111 |
| 0x10c6d1f0 | EhEmitFuncinfo | 5090 | 2432 | 1572 vs 671 |

## Notes and guesses

- Local helpers not in the original (unbound/absent in the probe, as intended): EhPlantFwait, EhListAppend, EhCloseGroup, EhSetAlign,
  EhNamedTable, DiPutInt, DiPutSym, EhEmitOnError (forceinline).
- EhEmitFuncinfo now builds the full table set: FuncInfo, unwind map, try-block map, per-try __catchsym$ tables, ES-type list and
  table. The original open-codes the init-node free list (DAT_10d397f8) at every item; ours calls new_init() through small static
  helpers (DiPutConst/DiPutSym), hence 2432 vs 5090 bytes. Item +0x1a is a repeat count (2 for the collapsed zero try-block
  count+map). EhgIpToStateMap's arguments are unknown (called with 0, 0).
- canon_OPDTORACTION, postprocess_CxxEH, EhStateNumbering are materially shorter than the original (772 vs 512, 965 vs 607, 1285 vs 891
  insns means the original is smaller in the first two, larger in none); pieces marked [I] in the source are guesses: new_catch's type arg,
  the flag-test insertion point in canon_OPDTORACTION, the Wvm operator-delete rewrite in canon_OPPUSHSTATE, the OnError target of the
  backward-goto / Wvm try edges in EhStateNumbering, TupMakeTmpUnary/TupInsertBeforeSrc args, analyze_dtorlist's exact relinking.
- new_copy_ehinfo is defined returning `(TUPLE*)(EHINFO*)` to match the c2.h declaration (`TUPLE* new_copy_ehinfo(void*)`).
- Prototypes of other modules (AddrModes, Lower, Wvm*, StkAllocateLocals, put_init/new_init, ...) are guessed in the local-declarations
  block; no shared header was edited. The block is headed `/* local declarations: to merge into the shared headers */`.
- pop_mbargs and NumOPDTORACTION's mismatch path are reconstructions of lossy Ghidra output (register args invisible).
