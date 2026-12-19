// Stand-in callers for memory.obj (never scored): constant arguments link.exe's callers pass. Not original code.
#include "link.h"

#pragma inline_depth(0)
unsigned int probe_memory_IbAppendStr(BLK* pblk, const char* sz)
{
    return IbAppendStr(pblk, sz, true);
}
#pragma inline_depth()
