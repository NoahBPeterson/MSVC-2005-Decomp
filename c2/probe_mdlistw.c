// Stand-in callers for mdlistw.o.  These are never scored; they only pin conventions that LTCG must not
// customise, by letting the functions' addresses escape to an external use.
#include "c2.h"

extern void __cdecl c2root_use(void*);

// The original WvmMdGetType / WvmMdGetType2 use the plain __fastcall convention (their `ty` arrives in ecx).
// Under /LTCG our copies were being given a custom convention with `ty` in eax; pin the standard convention.
void probe_mdlistw_pin_conventions(void)
{
    c2root_use(0);
    c2root_use((void*)WvmMdGetSegDirective);
}
