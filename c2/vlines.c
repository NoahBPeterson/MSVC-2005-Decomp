// c2.dll vlines.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\vlines.obj): virtual line numbers. The front
// end hands c2 "virtual" line numbers; each run of them maps to a run of physical lines of one source file.
// See vlines.md.
#include "c2.h"
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

// 10b03ef0 LinSetLinenum: map a physical line of the current file to a virtual one: extend the newest run if the
// line continues it (within 1000), else start a new run
unsigned long __fastcall LinSetLinenum(unsigned long line)
{
    LINRUN* r;
    unsigned v;
    unsigned expect;

    if (LinHead != 0 && LinForceNewRun == 0 && LinHead->file == LinCurFile) {
        if (line < (LinHead->vlast - LinHead->vfirst) + LinHead->pfirst)
            goto NewRun;
        expect = (LinHead->vlast - LinHead->vfirst) + LinHead->pfirst;
        if (line > expect + 1000)
            goto NewRun;
        v = (LinHead->vfirst - LinHead->pfirst) + line;
        if (v > LinLastVirtual) {
            LinHead->vlast = v;
            LinLastVirtual = v;
        }
        return v;
    }
NewRun:
    r = (LINRUN*)getmem(0, 0x1c);
    v = LinLastVirtual + 1;
    LinForceNewRun = 0;
    LinLastVirtual = v;
    if (LinHead == 0)
        LinOldest = r;
    else
        LinHead->next = r;
    r->file = LinCurFile;
    r->pfirst = line;
    r->vfirst = v;
    r->vlast = v;
    r->hash = LinCurHash;
    r->prev = LinHead;
    LinHead = r;
    return v;
}

// 10b03fa0 LinVirtualToPhysicalLine
unsigned long __declspec(noinline) LinVirtualToPhysicalLine(unsigned long vline)
{
    LINRUN* p;
    if (vline == 0 || vline > LinLastVirtual)
        return 0;
    p = LinCache;
    if (p == 0)
        p = LinHead;
    do {
        if (vline >= p->vfirst) {
            if (vline <= p->vlast)
                break;
            p = p->next;
            if (vline < p->vfirst)
                goto Prev;
            if (vline <= p->vlast)
                break;
            p = p->next;
            continue;
        }
    Prev:
        p = p->prev;
    } while (1);
    LinCache = p;
    return (p->pfirst - p->vfirst) + vline;
}

// 10b03ff0 LinVirtualToPhysicalExtended: also returns the run's file name and source hash
unsigned long __fastcall LinVirtualToPhysicalExtended(unsigned long vline, unsigned short** file,
                                                      struct tagSOURCEHASH** hash)
{
    if (vline == 0 || vline > LinLastVirtual) {
        *file = 0;
        return 0;
    }
    if (LinCache == 0)
        LinCache = LinHead;
    do {
        if (vline >= LinCache->vfirst) {
            if (vline <= LinCache->vlast)
                break;
            LinCache = LinCache->next;
            if (vline < LinCache->vfirst)
                goto Prev;
            if (vline <= LinCache->vlast)
                break;
            LinCache = LinCache->next;
            continue;
        }
    Prev:
        LinCache = LinCache->prev;
    } while (1);
    {
        unsigned short* name = LinCache->file;
        *file = name;
    }
    *hash = LinCache->hash;
    return (LinCache->pfirst - LinCache->vfirst) + vline;
}
