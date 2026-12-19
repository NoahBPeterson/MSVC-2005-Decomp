// Stand-ins for p0chrmap.obj: the global operator new and delete (c1.h). operator delete's address is 0x10a01000;
// operator new has no body in c1.dll, every call is inlined.
#include "c1.h"

void* __cdecl operator new(size_t cb)
{
    void* p = malloc(cb);
    if (!p)
        fatal(FATAL_NOMEM);
    return p;
}

// @ 0x10a01000
void __cdecl operator delete(void* p)
{
    if (p)
        free(p);
}
