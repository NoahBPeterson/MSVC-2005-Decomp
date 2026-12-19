// Stand-in callers / callees for pogolur.obj. Not original code.
//
// This file is intentionally empty (just a valid translation unit): the fixed scored build command
//   python3 tools/ltcg.py c2.dll src/c2/pogolur.c src/c2/bitvect.c --all-internal --tag fl_pogolur
// does not compile it, and ltcg.py does not auto-include probe_<module>.c. See work/fleet/pogolur.md
// for the full analysis. Experiments that were tried, failed and reverted:
//
// 1. Defining PogoSetBranchProb here with a body reading its argument in eax (c2's convention:
//    pogo.c "regs: t eax" vs modules.h's plain __fastcall). With inline_depth(0) around
//    PogoLurUpdateLoopBranch our call site did emit `mov eax,ebp` like the original, but the call
//    became a tail jump (original: call + 6 pops + ret) and the stand-in showed as a 16-byte diff
//    function at 0x10c9d820. Net worse: reverted.
// 2. probe_pogolur_prep/unroll/peel callers that call the function and then c2root_use the argument
//    (to keep it live after the call, hoping to pin the callee's entry register). ltcg.py correctly
//    stopped generating forwarders, but PogoLurPrep was inlined into the root (absent) and the other
//    three compiled byte-identically to the forwarder version. No register changed: reverted.
// 3. A volatile pad local in PogoLurUpdateLoopBranch to force the original's unused `push ecx`
//    frame slot. It did emit push ecx, but left dead stores/reloads and `add esp,4` at each exit:
//    reverted. The frame slot is an alignment artifact that cannot be reproduced from this module.
//
// The four functions are semantically complete and correct; all remaining diffs are ABI / frame /
// unresolved-callee-convention differences that need the real lur.obj/pogo.obj/graph.obj callers.
#include "c2.h"
