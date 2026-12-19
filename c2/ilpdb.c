// c2.dll ilpdb.obj (F:\SP\vctools\compiler\utc\build\x86\releaseX86\ilpdb.obj): the IL kept in a PDB (/Zi + /GL
// "ilpdb"): open it and read named streams. First draft: see ilpdb.md.
#include "c2.h"
#include <stdlib.h>
#pragma warning(disable: 4013 4047 4024 4022 4133 4090 4716 4201)

// IAT slots, for the naked GetMoreIL's indirect imports (as in c2's `call dword ptr [IAT]`).
extern void* _imp__PDBOpenStream;
extern void* _imp__StreamQueryCb;
extern void* _imp__StreamRead;
extern void* _imp__StreamRelease;

// 10b03150 InitializePDB: open (create, mode "w") the PDB; fatal C1301/C1302 on failure
tagILPDB* __fastcall InitializePDB(unsigned short* name, unsigned short* unused)
{
    unsigned short err[0x400];
    long ec;
    tagILPDB* p = (tagILPDB*)malloc(8);
    if (p == 0)
        fatal(2);
    p->name = name;
    if (!PDBOpen2W(name, "w", &ec, err, 0x400, &p->pdb)) {
        if (ec == 0xb)
            fatal(0x12d, name);
        fatal(0x12c, name);
    }
    return p;
}

// 10b031e0 GetMoreIL: read a whole PDB stream into a malloc'ed buffer
char* __fastcall GetMoreIL(tagILPDB* p, char* streamName, unsigned int* size)
{
    void* stream;
    int cb;
    long n;
    char* buf;

    if (!PDBOpenStream(p->pdb, streamName, &stream))
        fatal(0x12c, p->name);
    cb = StreamQueryCb(stream);
    buf = (cb > 0) ? (char*)p2malloc(cb) : 0;
    n = cb;
    if (!StreamRead(stream, 0, buf, &n))
        fatal(0x12c, p->name);
    StreamRelease(stream);
    *size = cb;
    return buf;
}
