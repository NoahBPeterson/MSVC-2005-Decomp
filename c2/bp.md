# bp.obj (c2.dll, cl 14.00.50727.762)

First draft of src/c2/bp.c: all 26 functions of bp.obj written and compiling; 4 MATCH, the rest diff (not tuned).

Build and score:

    python3 tools/ltcg.py c2.dll src/c2/bp.c src/c2/bitvect.c --all-internal

Types, field overlays, globals and prototypes the shared headers lack are in the "local declarations" block at the top of bp.c, each marked with the header it belongs in. No shared header was edited.

bp.obj is static branch prediction: ten Ball & Larus heuristics (loop branch, rare call, loop header, pointer, call, opcode, loop exit, return, guard, store) are folded per two-way branch with Dempster-Shafer (BpBlockProbabilities), arc probabilities are 1e8-scaled i64 at ARC+0x28, and propagate_freq/BpProcessLoop turn them into block frequencies; PGO builds copy the profile counts instead. Notes: BpGuardHeuristic's computation is dead in the original (it ends in return -1), our compiler drops it (16 bytes vs 132). The BLOCK fields bp reuses (+0x24 visited mark, +0x190 frequency / applied-heuristics mask), ARC+0x28/+0x30 and TCASE+0x1c are named by macros in the local block. BpIsRareCall's two namestring2 calls were collapsed (original calls it three times with a length in between). BpHeuristics table values read from 0x10cd9680 (the SH entry's hit rate is read as 0.55 from the Ball & Larus table; the bytes at its slot are not a double).

| VA | bytes | status | function |
|---|---|---|---|
| 10c727a0 | 27 | diff (aligned 15) | BpIsExitBlock |
| 10c727c0 | 81 | diff (aligned 53) | BpLoopBranchHeuristic |
| 10c72820 | 118 | diff (aligned 9) | BpCmpHeuristicTemplate |
| 10c728a0 | 224 | diff (aligned 223) | BpPointerHeuristicHelper |
| 10c72980 | 31 | diff (aligned 17) | BpGetCondCode |
| 10c729a0 | 107 | diff (aligned 35) | BpPointerHeuristic |
| 10c72a10 | 220 | diff (aligned 153) | BpIsNot0Result |
| 10c72af0 | 516 | diff (aligned 897) | BpOpcodeHeuristicHelper |
| 10c72d00 | 107 | diff (aligned 35) | BpOpcodeHeuristic |
| 10c72d70 | 51 | MATCH | BpLoopExitHeuristic |
| 10c72db0 | 191 | diff (aligned 24) | BpLoopHeaderHeuristic |
| 10c72e70 | 132 | diff (aligned 136) | BpGuardHeuristic |
| 10c72f00 | 302 | diff (aligned 40) | BpReturnHeuristic |
| 10c73030 | 233 | diff (aligned 102) | BpCallHeuristic |
| 10c73120 | 149 | diff (aligned 100) | BpIsRareCall |
| 10c731c0 | 287 | diff (aligned 173) | BpRareCallHeuristic |
| 10c732e0 | 382 | diff (aligned 8) | BpStoreHeuristic |
| 10c73460 | 646 | diff (aligned 511) | PogoFindPostDominators |
| 10c736f0 | 441 | diff (aligned 235) | propagate_freq |
| 10c738b0 | 84 | diff (aligned 14) | BpMarkReachedFrom |
| 10c73910 | 60 | MATCH | BpProcessLoop |
| 10c73950 | 70 | MATCH | BpAnnotateBranchTuple |
| 10c739a0 | 148 | MATCH | BpAnnotateSwitchTuple |
| 10c73a40 | 799 | diff (aligned 865) | BpBlockProbabilities |
| 10c73d60 | 142 | diff (aligned 68) | BpComputeFlowgraphPogoProbabilities |
| 10c73df0 | 62 | diff (aligned 33) | BpComputeFlowgraphProbabilities |
