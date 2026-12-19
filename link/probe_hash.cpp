// Stand-in callers for hash.obj (never scored): constant arguments every link.exe caller passes, which LTCG folded
// into the callees. Not original code.
#include "link.h"

#pragma inline_depth(0)
void probe_hash_Init_HT(HT** ppht)
{
    Init_HT(ppht, 0x400, 0x80, SzFromExternal, 0);
}
#pragma inline_depth()
