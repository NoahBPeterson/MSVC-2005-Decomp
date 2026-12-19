# sehgen.obj (c2.dll, cl 14.00.50727.762): first draft

Source: `src/c2/sehgen.c`. 11 functions in original address order, each with a `// 0x<VA>` comment. All 11 compile; 1 byte-match
(first draft, no byte-matching effort). The shared-header additions are collected in the `local declarations` block at the top of the file.

Build and check:

    python3 tools/ltcg.py c2.dll src/c2/sehgen.c src/c2/bitvect.c --all-internal

(the MATCH lines for Fbv*/Sbv* in that output are bitvect.c's.)

## Per-function status

| VA | function | orig bytes | status | detail (ours vs original) |
|---|---|---|---|---|
| 0x10c60fc0 | EhgStartupSehCodegen | 334 | diff | ours 334 bytes, 103 vs 107 insns |
| 0x10c61110 | gen_sehPrologCall | 592 | diff | ours 544 bytes, 163 vs 153 insns |
| 0x10c61360 | SehMDGetEhHandler | 83 | diff | ours 84 bytes, 25 vs 25 insns |
| 0x10c613c0 | gen_sehentry | 1112 | diff | ours 1040 bytes, 322 vs 284 insns |
| 0x10c61820 | gen_sehexit | 245 | diff | ours 192 bytes, 79 vs 61 insns |
| 0x10c61920 | gen_seh | 2308 | diff | ours 2368 bytes, 718 vs 711 insns |
| 0x10c62230 | seh_FindContainingFinally | 57 | MATCH |  |
| 0x10c62270 | seh_setjmp | 630 | diff | ours 560 bytes, 178 vs 173 insns |
| 0x10c624f0 | emit_scopetable | 694 | diff | ours 592 bytes, 225 vs 200 insns |
| 0x10c627b0 | SehEmitCookieRecord | 643 | diff | ours 662 bytes, 218 vs 219 insns |
| 0x10c62a40 | ExceptUpdateEsp | 156 | diff | ours 156 bytes, 41 vs 49 insns |
