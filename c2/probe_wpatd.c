// Hand-written stand-in callers for wpatd.c (not original code).
// Tried a stand-in for wpautl.obj's WpaSymIsGlobal (eax argument convention); it either got
// inlined into the callers or kept the plain __fastcall ecx convention, and made the scores worse.
// Left here as a placeholder; not linked into the canonical build (see work/fleet/wpatd.md).
#include "c2.h"
