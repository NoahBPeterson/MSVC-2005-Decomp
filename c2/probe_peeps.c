// Stand-in callers / callee experiments for peeps.obj. Not original code.
// Experiment (reverted): a __declspec(naked) caller that loaded esi/edx before
// `call PpSafeSrc` did give PpSafeSrc the original's t=esi, leaf=edx convention
// internally (diff 97 -> 91), but the generated c2root_peeps caller still passes
// t in ecx, so LTCG added `push esi; mov esi,ecx` / `pop esi` and PpMovProp lost
// 18 bytes (211 -> 229 diff). Net worse; not linked.
#include "c2.h"
