# codew.obj (c2.dll) first draft

Build: `python3 tools/ltcg.py c2.dll src/c2/codew.c src/c2/bitvect.c --all-internal`

All 9 functions are written; 9 compile and score; 1 MATCH. Local types, field overlays, globals and prototypes are in the "local declarations" block at the top of codew.c, for merging into the shared headers.

WvmDecode's 20 operand classes were read from the jump table at 0x10c7470c. WvmEmitEITRecord's argument roles were read from its disassembly (eax end2, ecx end1, stack kind/start1/start2/token/hasToken, ebx sym); WvmEmitEITForSEH has it inlined. The ehgen.c record layout (WVMEH) is local.

| function | VA | status |
|---|---|---|
| WvmDecode | 10c74420 | diff (630 aligned 762) |
| WvmEmitFunctionHeader | 10c74760 | diff (141 aligned 81) |
| WvmEmitEITForSEH | 10c74840 | diff (397 aligned 728) |
| WvmEmitEITForEH | 10c74a40 | diff (383 aligned 561) |
| WvmEmitEITRecord | 10c74c10 | diff (122 aligned 224) |
| WvmCoApplyFixup | 10c74cb0 | diff (104 aligned 92) |
| WvmCoGenCallFixup | 10c74d30 | diff (114 aligned 101) |
| CoGetBranchOffset | 10c74db0 | MATCH |
| WvmOptimizeOpcodes | 10c74dd0 | diff (204 aligned 81) |
