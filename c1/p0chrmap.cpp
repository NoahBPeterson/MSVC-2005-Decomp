// p0chrmap.obj: the global operator delete (free with a null check). The character map this obj is named for is
// data only; operator new has no body in c1.dll (inlined at every call).
// Status: src/c1/p0chrmap.md.
#include "c1.h"

#define C1_FILE "p0chrmap.c"

/* local declarations: to merge into the shared headers */
// (none: operator delete is declared in c1.h; probe_p0chrmap.cpp holds a stand-in of it and of operator new)

// @ 0x10a01000
void __cdecl operator delete(void* p)
{
    if (p)
        free(p);
}
