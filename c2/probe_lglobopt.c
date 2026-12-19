// Stand-in callers for lglobopt.c (not original code). Kept as an empty, valid translation unit:
// a hand-written `__asm` caller for LgoAddCvts was tried and did not give the callee the original's
// `esi` / stack / `ret 4` convention (LTCG kept the declared __fastcall shape), so it is not used.
#include "c2.h"
