// tramp.obj (link.exe 0x49a4d0-0x49a6a6): the trampoline (thunk) symbol records link.exe writes into the debug info
// for the long-branch thunks: one S_THUNK32-style record of 0x14 bytes per thunk, in a heap buffer behind a
// 12-byte header. Status: tramp.md.
#include "link.h"

/* local declarations: to merge into the shared headers */
enum TRAMP_e { TRAMP_NONE = 0, TRAMP_LONGBRANCH = 1 };
struct DbgThunkSymHdr {                 // the 12-byte header copied to the start of the buffer
    unsigned long d0, d4, d8;
};
struct LONG_BRANCH_REGION {             // list of long-branch regions
    LONG_BRANCH_REGION* plbrNext;       // 0x00
    unsigned long f4;                   // 0x04
    unsigned long cThunks;              // 0x08
};
struct TrampSym {                       // 0x14 bytes
    unsigned short cb;                  // 0x00 record length minus 2 (0x12)
    unsigned short rectyp;              // 0x02 0x112c
    unsigned short w4;                  // 0x04 (TrampSyms::e)
    unsigned short w6;                  // 0x06 (TrampSyms::u4)
    unsigned long dwDelta;              // 0x08
    unsigned long dwTarget;             // 0x0c
    unsigned short wA;                  // 0x10
    unsigned short wB;                  // 0x12
};
class TrampSyms {
public:
    void Init(TRAMP_e e, unsigned int u, unsigned int cExtra);                                     // 0x49a4d0
    void CreateSym(unsigned long a, unsigned long b, unsigned long c, unsigned long d, int e, int f);  // 0x49a560
    void CompressSyms(void);                                                                        // 0x49a650
    TRAMP_e e;                          // 0x00 (0x4b2ce0)
    unsigned int u4;                    // 0x04
    unsigned int cbAlloc;               // 0x08
    unsigned char* pb;                  // 0x0c buffer: header, then the TrampSym records
    unsigned char* pbCur;               // 0x10 end of the used part
};
extern struct DbgThunkSymHdr const g_c13SymHdr;         // 0x402634
extern struct LONG_BRANCH_REGION* plbrHead;             // 0x4a5ea4
extern class TrampSyms g_trampSyms;                     // 0x4b2ce0

// @ 0x0049a4d0 regs: eax=e edx=u ecx=cExtra (this is always g_trampSyms)
void TrampSyms::Init(TRAMP_e eNew, unsigned int u, unsigned int cExtra)
{
    if (pb != NULL)
        return;
    e = eNew;
    u4 = u;
    if (eNew == TRAMP_LONGBRANCH) {
        for (LONG_BRANCH_REGION* plbr = plbrHead; plbr != NULL; plbr = plbr->plbrNext)
            cExtra += plbr->cThunks;
    }
    cbAlloc = cExtra * sizeof(TrampSym) + sizeof(DbgThunkSymHdr);
    pb = (unsigned char*)PvAllocInl(cbAlloc);
    *(DbgThunkSymHdr*)pb = g_c13SymHdr;
    pbCur = pb + sizeof(DbgThunkSymHdr);
}

// @ 0x0049a560 regs: eax=a, e unused (this is always g_trampSyms)
void TrampSyms::CreateSym(unsigned long a, unsigned long b, unsigned long c, unsigned long d, int, int f)
{
    TrampSym sym;
    sym.cb = 0x12;
    sym.rectyp = 0x112c;
    sym.w4 = (unsigned short)e;
    sym.w6 = (unsigned short)u4;
    unsigned char* pbNew = pbCur;
    if (pbCur + sizeof(TrampSym) > pb + cbAlloc) {
        unsigned int cbOld = cbAlloc;
        cbAlloc *= 2;
        if (pb != NULL) {
            pb = (unsigned char*)HeapReAlloc(Heap::hheap, 0, pb, cbAlloc);
            if (pb == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
        } else {
            pb = (unsigned char*)PvAllocInl(cbAlloc);
        }
        pbNew = pb + cbOld;
    }
    pbCur = pbNew + sizeof(TrampSym);
    TrampSym* psym = (TrampSym*)pbNew;
    psym->cb = sym.cb;
    psym->rectyp = sym.rectyp;
    psym->w4 = sym.w4;
    psym->w6 = sym.w6;
    psym->dwDelta = b - c;
    psym->dwTarget = a - d;
    psym->wA = (unsigned short)c;
    psym->wB = (unsigned short)f;
}

// @ 0x0049a650 (this is always g_trampSyms)
void TrampSyms::CompressSyms(void)
{
    TrampSym* psym = (TrampSym*)(pb + sizeof(DbgThunkSymHdr));
    while ((unsigned char*)psym < pbCur) {
        if (psym->rectyp == 0x112c && psym->w4 == 0) {
            psym++;
        } else {
            memmove(psym, psym + 1, pbCur - (unsigned char*)psym - sizeof(TrampSym));
            pbCur -= sizeof(TrampSym);
        }
    }
}
