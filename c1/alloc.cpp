// alloc.obj: pstrdup, a string copy into one of the lifetime heaps.
// Status: src/c1/alloc.md.
#include "c1.h"

#define C1_FILE "alloc.c"

/* local declarations: to merge into the shared headers */
char* __fastcall pstrdup(char* s, lifetime_e life);                                        // 0x10a50320

// @ 0x10a50320
char* __fastcall pstrdup(char* s, lifetime_e life)
{
    size_t cb = strlen(s) + 1;
    char* p = (char*)HeapManager::ActiveHeaps[life].AllocEven((cb + 3) & ~3);
    memcpy(p, s, cb);
    return p;
}
