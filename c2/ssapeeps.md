# ssapeeps.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/ssapeeps.c: all 13 functions of ssapeeps.obj written and compiling; 0 MATCH, the rest diff (not tuned).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/ssapeeps.c src/c2/bitvect.c --all-internal

Types, field overlays, globals and prototypes the shared headers lack are in the "local declarations" block at the top of ssapeeps.c, each marked with the header it belongs in. No shared header was edited.

ssapeeps.obj is the x86 half of the SSA peepholes: SsaPeepsMd (backward sweeps applying ssapeepscommon.obj's PpSsaIndirLoad / IndirStore / Rematerialize / RegCopy / RemoveDummyAssign) and the CleanSsaMd* callbacks of the CleanSsa value-equivalence pass. Argument orders were read from the asm (many have custom registers); the callees' signatures are ssapeepscommon.c's. Notes: PpSsaIsTailMergeCand compares a's first source against every source of b (a's list does not advance in the original). PpSsaMdSubstPreventsTailMerge returns 1 in every case but a PHI user whose other sources are all tail-merge candidates (as the asm does). SSAUSEVEC/SSAUSE, the CleanSsa* globals and the SEQLO/REGIDX overlays are in the local block.

| VA | bytes | status | function |
|---|---|---|---|
| 10ccf200 | 67 | diff (aligned 42) | PpSsaMdCanDelete |
| 10ccf250 | 54 | diff (aligned 34) | PpSsaLeafIsImm8 |
| 10ccf290 | 312 | diff (aligned 106) | PpSsaMdConstSubstWorthIt |
| 10ccf3d0 | 112 | diff (aligned 68) | PpSsaMdSubstWorthIt |
| 10ccf440 | 134 | diff (aligned 23) | PpSsaMdSubstPreventsTailMerge |
| 10ccf4d0 | 186 | diff (aligned 76) | PpSsaIsTailMergeCand |
| 10ccf590 | 494 | diff (aligned 516) | SsaPeepsMd |
| 10ccf780 | 383 | diff (aligned 225) | CleanSsaMdSubstMem |
| 10ccf900 | 149 | diff (aligned 26) | CleanSsaMdSubstConst |
| 10ccf9a0 | 971 | diff (aligned 847) | CleanSsaMdIsRedundantLoad |
| 10ccfd70 | 1162 | diff (aligned 1699) | CleanSsaMdUpdateSets |
| 10cd0200 | 158 | diff (aligned 81) | CleanSsaDependsOnRiscified |
| 10cd02a0 | 88 | diff (aligned 32) | CleanSsaMarkDependsOnRiscified |
