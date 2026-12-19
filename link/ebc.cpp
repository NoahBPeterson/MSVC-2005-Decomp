// ebc.obj (link.exe 0x449610-0x449c90): EFI Byte Code (/MACHINE:EBC) support: the four relocation types (ADDR32NB,
// REL32, SECTION, SECREL), the per-relocation fixup routine, base-relocation counting and the machine's linker setup.
// The sibling of am.obj's ARM code. Compiled /EHsc (COM smart pointers). Status: ebc.md.
#include "link.h"

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#pragma warning(disable: 4201)

struct SEC; struct GRP; struct CON; struct MOD; struct EXTERNAL;
class IMAGE;
struct ICOFFSymRO; struct ICOFFSymRW; struct ICOFFSymTabRO; struct ICOFFSymTabRW;

// COM interfaces of the object-file layer (vtable slots confirmed by the calls)
struct ICOFFName {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetName(const char** psz, unsigned long* pcch) = 0;     // +0x0c
};
struct ICOFFSymRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSection(int* pisec) = 0;                              // +0x10 -1: absolute
    virtual long __stdcall v5(void) = 0;
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;                  // +0x18
    virtual long __stdcall v7(void) = 0;
    virtual long __stdcall GetNameObj(ICOFFName** pp) = 0;                          // +0x20
    virtual long __stdcall v9(void) = 0;
    virtual long __stdcall GetType(unsigned long* pul) = 0;                         // +0x28
    virtual long __stdcall GetValue(unsigned long* pul) = 0;                        // +0x2c
};
struct ICOFFSymRW : ICOFFSymRO { };
struct ICOFFSymTabRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRO** ppsym) = 0;   // +0x10
};
struct ICOFFSymTabRW {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRW** ppsym) = 0;   // +0x10
};
template <class T> class COMRefPtr {
public:
    T* p;
    COMRefPtr() : p(0) { }
    ~COMRefPtr() { if (p != 0) p->Release(); }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
};

struct SEC {
    union {
        char _size[0x30];
        AT(0x14, unsigned long, rva)
    };
};
struct GRP {
    union {
        char _size[0x44];
        AT(0x08, SEC*, psec)
    };
};
struct CON {
    union {
        char _size[0x40];
        AT0(unsigned long, rva)
        AT(0x14, GRP*, pgrp)
    };
    void __cdecl Error(unsigned int msg, ...) const;        // 0x429250
    void __cdecl Fatal(unsigned int msg, ...) const;        // 0x4292b0
};
class IMAGE {
public:
    union {
        char _size[0x3d0];
        AT(0x042, unsigned short, cSec)
        AT(0x074, unsigned long, cbSecAlign)
        AT(0x078, unsigned long, cbFileAlign)
        AT(0x098, unsigned short, wSubsystem)           // 10-13: the EFI subsystems
        AT(0x152, bool, fFixed)                         // no base relocations
        AT(0x188, unsigned long, dwDbgFlags)            // bit 1: save fixups
        AT(0x200, unsigned long, dwOpt)
    };
    SEC* PsecFindIsec(int isec);                                // 0x4275a0
    bool FBuildGraph(void) const;                               // 0x412360
};

enum TOOL_TYPE { TOOL_LINK = 5 };                               // [I] 5: the linker proper
extern TOOL_TYPE Tool;                                          // 0x4a5e94
extern bool fImageMappedAsFile;                                 // 0x4a5a6d
extern struct SEC* psecDebug;                                   // 0x4a5eec
extern bool (__stdcall* FSkipRelocation)(struct CON*, unsigned short, bool);     // 0x4a623c
extern void (__stdcall* ApplyFixups)(struct CON*, struct _IMAGE_RELOCATION*, unsigned long, unsigned char*,
                                     COMRefPtr<ICOFFSymTabRW>&, IMAGE*, unsigned long, const unsigned long*);   // 0x4a6244

unsigned short __stdcall WExtraFromScType(unsigned char sc, unsigned short w);                                  // 0x46b550
void __stdcall SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long rvaFix, unsigned long rvaTarget);   // 0x46b600
void __stdcall CountFixupError(IMAGE* pimage);                                                                  // 0x475630
const char* __stdcall SzSymbol(CON* pcon, const COMRefPtr<ICOFFSymRW>& psym);                                   // 0x480e70
void __stdcall ProcessRelocForTCE(CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, _IMAGE_RELOCATION* prel);      // 0x4973a0
void __stdcall FreePv(void* pv);                                                                                // 0x412260

/* end of local declarations */

// @ 0x00449610
bool __stdcall FEbcSkipRelocation(CON* pcon, unsigned short wType, bool f)
{
    if (wType == 0)
        return true;
    if ((unsigned short)(wType - 1) < 4)
        return false;
    pcon->Fatal(0x4a6, wType);
    return false;
}

// @ 0x00449640
void __stdcall ApplyEbcFixups(CON* pcon, _IMAGE_RELOCATION* prel, unsigned long crel, unsigned char* pbRaw,
                              COMRefPtr<ICOFFSymTabRW>& psymtab, IMAGE* pimage, unsigned long rvaBase,
                              const unsigned long* rgul)
{
    bool fFixed = pimage->fFixed;
    bool fDebugSec = pcon->pgrp->psec == psecDebug;
    bool fSaveDbg = ((pimage->dwDbgFlags >> 1) & 1) && !fDebugSec;
    unsigned long rvaCon = pcon->rva;

    for (; crel != 0; crel--, prel++) {
        if (prel->Type == 0)
            continue;
        if ((unsigned short)(prel->Type - 1) > 3)               // ADDR32NB, REL32, SECTION, SECREL
            pcon->Fatal(0x4a6, prel->Type);

        unsigned long off = prel->VirtualAddress - rvaBase;     // offset of the field in the raw data
        COMRefPtr<ICOFFSymRW> psym;
        int isec;
        unsigned long value;
        if (psymtab->GetSymbol(prel->SymbolTableIndex, &psym) < 0 || psym->GetSection(&isec) < 0 ||
            psym->GetValue(&value) < 0)
            pcon->Fatal(0x4d3);
        bool fAbs = (isec == -1);
        if (fSaveDbg && !fAbs) {
            unsigned char sc;
            unsigned long ulType;
            if (psym->GetStorageClass(&sc) < 0 || psym->GetType(&ulType) < 0)
                pcon->Fatal(0x4d3);
            unsigned short wExtra = WExtraFromScType(sc, (unsigned short)ulType);
            SaveDebugFixup(prel->Type, wExtra, rvaCon + off, value);
        }
        switch (prel->Type) {
        case 1:                                                 // ADDR32NB
            if (fAbs) {
                wchar_t* wsz = WszDupUtf8(SzSymbol(pcon, psym));
                pcon->Error(0x7e0, wsz, L"ADDR32NB");
                FreePv(wsz);
                CountFixupError(pimage);
            }
            *(unsigned long*)(pbRaw + off) += value;
            break;
        case 2:                                                 // REL32
            if (fAbs && !fFixed) {
                wchar_t* wsz = WszDupUtf8(SzSymbol(pcon, psym));
                pcon->Error(0x7e0, wsz, L"REL32");
                FreePv(wsz);
                CountFixupError(pimage);
            }
            value += -4 - (off + rvaCon);
            *(unsigned long*)(pbRaw + off) += value;
            break;
        case 3:                                                 // SECTION
            if (isec > 0)
                *(unsigned short*)(pbRaw + off) += (unsigned short)isec;
            else if (fAbs)
                *(unsigned short*)(pbRaw + off) += pimage->cSec + 1;
            break;
        case 4:                                                 // SECREL
            if (!fAbs) {
                SEC* psec = pimage->PsecFindIsec(isec);
                if (psec != NULL)
                    value -= psec->rva;
            } else if (!fDebugSec) {
                wchar_t* wsz = WszDupUtf8(SzSymbol(pcon, psym));
                pcon->Error(0x7e0, wsz, L"SECREL");
                FreePv(wsz);
                CountFixupError(pimage);
            }
            *(unsigned long*)(pbRaw + off) += value;
            break;
        }
    }
}

// @ 0x004499e0 regs: eax=pimage
void __stdcall EbcLinkerInit(IMAGE* pimage, bool* pf)
{
    unsigned short wSubsystem = pimage->wSubsystem;
    if (wSubsystem == 0xd || !(pimage->dwOpt & 1))
        pimage->cbSecAlign = 0x40;
    if (Tool == TOOL_LINK && (wSubsystem < 10 || wSubsystem > 0xd))
        Fatal(NULL, 0x4ab, L"EBC", L"/SUBSYSTEM:EFI_APPLICATION|EFI_BOOT_SERVICE_DRIVER|EFI_ROM|EFI_RUNTIME_DRIVER");
    *pf = false;
    ApplyFixups = ApplyEbcFixups;
    FSkipRelocation = FEbcSkipRelocation;
    if (wSubsystem != 0xd && pimage->cbSecAlign < 0x40) {
        fImageMappedAsFile = true;
        pimage->cbFileAlign = pimage->cbSecAlign;
    }
}

// @ 0x00449a60 regs: ecx=pcon edx=prel
unsigned long __stdcall CEbcBaseRelocs(IMAGE* pimage, CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab,
                                       unsigned long rvaBase, _IMAGE_RELOCATION* prel, unsigned long crel,
                                       unsigned long ulUnused)
{
    for (; crel != 0; crel--, prel++) {
        if (prel->Type == 0)
            continue;
        if ((unsigned short)(prel->Type - 1) > 3)
            pcon->Fatal(0x4a6, prel->Type);
        COMRefPtr<ICOFFSymRO> psym;
        if (psymtab->GetSymbol(prel->SymbolTableIndex, &psym) < 0)
            pcon->Fatal(0x4d3);
        unsigned char sc;
        if (psym->GetStorageClass(&sc) < 0)
            pcon->Fatal(0x4d3);
        if (sc == 0xe) {                                        // a label: no base relocation can name it
            COMRefPtr<ICOFFName> pname;
            const char* szName;
            unsigned long cch;
            if (psym->GetNameObj(&pname) < 0 || pname->GetName(&szName, &cch) < 0)
                pcon->Fatal(0x4d3);
            pcon->Fatal(0x4a2, WszDupUtf8(szName));
        }
        if (pimage->FBuildGraph())
            ProcessRelocForTCE(pcon, psymtab, prel);
    }
    return 0;
}

// @ 0x00449bc0: the name of an EBC relocation type; *pcb = the field size, *pfReal = a real type
const unsigned short* __stdcall SzEbcRelocationType(unsigned short wType, unsigned short* pcb, bool* pfReal)
{
    const wchar_t* sz;
    switch (wType) {
    case 0:
        sz = L"ABS";
        break;
    case 1:
        *pcb = 4;
        *pfReal = true;
        return L"ADDR32NB";
    case 2:
        *pcb = 4;
        *pfReal = true;
        return L"REL32";
    case 3:
        *pcb = 4;
        *pfReal = true;
        return L"SECTION";
    case 4:
        *pcb = 4;
        *pfReal = true;
        return L"SECREL";
    default:
        sz = NULL;
    }
    *pcb = 0;
    *pfReal = false;
    return sz;
}
