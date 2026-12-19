// Stand-in caller for debug.obj (not original code).  This exists only to give LTCG the
// same call shape c2.dll had; none of this is original code.
#include "c2.h"
#include <stdio.h>

// dboutputToDbOutputStream takes its string in EAX in c2 (dbprint does `mov eax,ebx; call`).
// ltcg.py's generated forwarder passed it in ECX and forced a different convention.  A hand
// stand-in whose argument is the result of a trivial `return s` helper makes LTCG coalesce
// the parameter into EAX, and marks the function "covered" so no forwarder is generated.
__forceinline static const unsigned short* probe_dbgout_eax(const unsigned short* s)
{
    return s;
}

void __fastcall probe_dbgout_call(const unsigned short* s)
{
    dboutputToDbOutputStream(probe_dbgout_eax(s));
}
