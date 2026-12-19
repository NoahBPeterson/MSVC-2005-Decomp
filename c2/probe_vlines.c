// Stand-in callers for vlines.c: the real callers are in modules not linked with this probe yet (pogo, dbg,
// encode, list, error), and their argument order matters: c2 passes the virtual line in edx and the out
// pointers on the stack (LinVirtualToPhysicalLine(vline), LinVirtualToPhysicalExtended(vline, &file, &hash)).
#include "c2.h"

unsigned long __cdecl probe_LinVirtualToPhysicalLine(unsigned long v);
unsigned long __cdecl probe_LinVirtualToPhysicalExtended(unsigned long v, unsigned short** file,
                                                         struct tagSOURCEHASH** hash);

unsigned long __fastcall probe_LinSetLinenum(unsigned long line);

unsigned long __cdecl probe_LinVirtualToPhysicalLine(unsigned long v)
{
    return LinVirtualToPhysicalLine(v);
}

unsigned long __cdecl probe_LinVirtualToPhysicalExtended(unsigned long v, unsigned short** file,
                                                         struct tagSOURCEHASH** hash)
{
    return LinVirtualToPhysicalExtended(v, file, hash);
}

unsigned long __fastcall probe_LinSetLinenum(unsigned long line)
{
    return LinSetLinenum(line);
}
