// Hand-written stand-in caller for getflags.obj. Not original code.
// c2's real caller passes p2tab (a constant global address) to crack_cmd; letting LTCG see
// the constant drops one argument and leaves a single stack argument (`ret 4`) as in the original.
#include "c2.h"

extern void __cdecl c2root_use(void*);

void probe_crack_cmd(const u16* arg, int d1, int d2)
{
    c2root_use((void*)(int)crack_cmd(p2tab, d1, d2, arg));
}
