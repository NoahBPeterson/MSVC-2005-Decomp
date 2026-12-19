// Stand-in roots for fmath.obj: its C-named functions (__FMadd ... ) carry no mangled signature, so the scoring
// build generates no root for them. Taking their addresses keeps each one out of line.
#include "c1.h"

struct s_realt;
extern "C" void __cdecl c2root_use(void*);
extern "C" int __cdecl _FMrt_trunc(int, s_realt*);
extern "C" int __cdecl _FMrt_r4(s_realt const*, float*);
extern "C" int __cdecl _FMrt_r8(s_realt const*, double*);
extern "C" int __cdecl _FMneg(s_realt*, s_realt const*, int);
extern "C" int __cdecl _FMadd(s_realt*, s_realt const*, s_realt const*, int);
extern "C" int __cdecl _FMsub(s_realt*, s_realt const*, s_realt const*, int);
extern "C" int __cdecl _FMmul(s_realt*, s_realt const*, s_realt const*, int);
extern "C" int __cdecl _FMdiv(s_realt*, s_realt const*, s_realt const*, int);
extern "C" int __cdecl _FMcompare(s_realt const*, s_realt const*, int);
extern "C" int __cdecl _FMs_rt(char const*, s_realt*);

void __cdecl probe_fmath_roots(void)
{
    c2root_use((void*)_FMrt_trunc);
    c2root_use((void*)_FMrt_r4);
    c2root_use((void*)_FMrt_r8);
    c2root_use((void*)_FMneg);
    c2root_use((void*)_FMadd);
    c2root_use((void*)_FMsub);
    c2root_use((void*)_FMmul);
    c2root_use((void*)_FMdiv);
    c2root_use((void*)_FMcompare);
    c2root_use((void*)_FMs_rt);
}
