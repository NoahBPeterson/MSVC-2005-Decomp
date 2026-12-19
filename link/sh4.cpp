// sh4.obj (link.exe 0x489800-0x48aa70): Hitachi SH-4 support for the linker: applies the SH-4 relocations of one
// contribution (DIRECT16/32/8/4 and their WORD/LONG scaled forms, PCREL8/12, STARTOF/SIZEOF_SECT, SECTION, SECREL,
// DIRECT32_NB, GPREL4_LONG, TOKEN), counts base relocations, names relocation types, and converts the XFIXUP records the
// debug directory keeps into FIXUPs. 7 functions plus one file-local helper. First draft; status in sh4.md.
// Build: python3 tools/ltcg.py link.exe src/link/sh4.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal
#include "link.h"

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#pragma warning(disable: 4201)

struct SEC; struct GRP; struct CON; struct MOD; struct EXTERNAL; struct ST;
class IMAGE; class PdataMgr;
struct ICOFFSymRO; struct ICOFFSymRW; struct ICOFFSymTabRO; struct ICOFFSymTabRW;

// ---- COM interfaces of the COFF symbol tables (vtable slots confirmed by the calls: Release is +8) ----
struct ICOFFName {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetName(const char** psz, unsigned long* pcch) = 0;     // +0x0c
};
struct ICOFFSymRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;                      // +0x00
    virtual unsigned long __stdcall AddRef(void) = 0;                               // +0x04
    virtual unsigned long __stdcall Release(void) = 0;                              // +0x08
    virtual long __stdcall v3(void) = 0;                                            // +0x0c
    virtual long __stdcall GetSection(int* pisec) = 0;                              // +0x10 -1: absolute
    virtual long __stdcall v5(void) = 0;                                            // +0x14
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;                  // +0x18
    virtual long __stdcall v7(void) = 0;                                            // +0x1c
    virtual long __stdcall GetNameObj(ICOFFName** pp) = 0;                          // +0x20
    virtual long __stdcall v9(void) = 0;                                            // +0x24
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
template <class K> class HashClassCRC { };
template <class K, class V, class H> class Map {
public:
    int map(K key, V* pval) const;                                              // 0x412430
};

// ---- link.exe records (only the fields these modules touch; offsets from the disassembly) ----
struct SEC {
    union {
        char _size[0x30];
        AT0(const char*, szName)
        AT(0x04, SEC*, psecNext)
        AT(0x10, short, isec)
        AT(0x14, unsigned long, rva)
        AT(0x20, unsigned long, cbVirt)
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
        AT(0x04, unsigned long, flags)          // bit 3: no alignment
        AT(0x10, MOD*, pmod)
        AT(0x14, GRP*, pgrp)
        AT(0x35, unsigned char, bFlags35)       // bit 1: has misaligned REFWORD relocations
    };
    void __cdecl Error(unsigned int msg, ...) const;        // 0x429250
    void __cdecl Fatal(unsigned int msg, ...) const;        // 0x4292b0
};
struct MOD {
    union {
        char _size[0xc4];
        AT(0x54, (Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >), mapTk)    // token map
    };
};
struct EXTERNAL {
    union {
        char _size[0x30];
        AT(0x08, unsigned long, ibValue)        // gp value
        AT(0x1c, unsigned long, rva)
    };
};
class PdataMgr {
public:
    void SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long rvaFix, unsigned long rvaTarget);   // 0x487a10
    void AddBaseRelocation(unsigned short wType, unsigned long rva, int isec);                                         // 0x487300
    void TrackReloc(CON* pcon, unsigned long, unsigned long, unsigned long);                                           // 0x487eb0
};
class IMAGE {
public:
    union {
        char _size[0x3d0];
        AT(0x03c, unsigned long, ulImageBase)           // 32-bit image base
        AT(0x040, unsigned short, wMachine)
        AT(0x042, unsigned short, cSec)
        AT(0x074, unsigned long, cbSecAlign)
        AT(0x078, unsigned long, cbFileAlign)
        AT(0x098, unsigned short, wSubsystem)           // 9: Windows CE
        AT(0x152, bool, fFixed)                         // no base relocations
        AT(0x188, unsigned long, dwDbgFlags)            // bit 1: save fixups
        AT(0x200, unsigned long, dwOpt)
        AT(0x234, SEC*, psecFirst)
        AT(0x34c, PdataMgr*, ppdata)
    };
    SEC* PsecFindIsec(int isec);                                // 0x4275a0
    bool FBuildGraph(void) const;                               // 0x412360
};
enum TOOL_TYPE { TOOL_5 = 5 };

// globals owned by other modules
extern enum TOOL_TYPE Tool;                         // 0x4a5e94
extern struct SEC* psecException;                   // 0x4a5ee8
extern struct SEC* psecDebug;                       // 0x4a5eec
extern struct EXTERNAL* pextGp;                     // 0x4a5a70
extern void* bvGprel;                               // 0x4a59ec
extern unsigned long rvaGpMax;                      // 0x4a5a10
extern unsigned long rvaGp;                         // 0x4a5a14
extern bool fImageMappedAsFile;                     // 0x4a5a6d
extern bool (__stdcall* FSkipRelocation)(struct CON*, unsigned short, bool);                          // 0x4a623c
extern unsigned long (__stdcall* pfnCbAdjustForDynamicBase)(unsigned long, unsigned long, struct _IMAGE_RELOCATION*, unsigned long);   // 0x4a6240
extern void (__stdcall* ApplyFixups)(struct CON*, struct _IMAGE_RELOCATION*, unsigned long, unsigned char*, class COMRefPtr<struct ICOFFSymTabRW>&, class IMAGE*, unsigned long, unsigned long const*);   // 0x4a6244

// prototypes of other modules' functions these modules call
void __stdcall SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long rvaFix, unsigned long rvaTarget);   // 0x46b600
void __stdcall StoreBaseRelocation(unsigned short wType, unsigned long rva, int swExtra, unsigned long ulExtra, bool f);    // 0x412400
void __stdcall CountFixupError(IMAGE* pimage);                                                                      // 0x475630
unsigned short __stdcall WExtraFromScType(unsigned char sc, unsigned short w);                                       // 0x46b550
const char* __stdcall SzNameFromISec(IMAGE* pimage, int isec);                                                       // 0x48abe0
const char* __stdcall SzSymbol(CON* pcon, const COMRefPtr<ICOFFSymRW>& psym);                                        // 0x480e70
unsigned int __stdcall TkFromCoffSym(CON* pcon, ICOFFSymRO* psym);                                                   // 0x4944f0 (template TkFromCoffSym<CON,ICOFFSymRO>)
unsigned long __stdcall RvaAlign(unsigned long rva, unsigned long flags);                                            // 0x492ce0
bool __stdcall bv_setAndReadBit(void* bv, unsigned int i);                                                           // 0x4932e0
void __stdcall ProcessRelocForTCE(CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, _IMAGE_RELOCATION* prel);            // 0x4973a0

// the MIPS/SH-4 (RISC) relocation records and the debug fixup records
struct XFIXUP { unsigned short wType, wUnused; unsigned long rva, rvaTarget; };    // 0xc bytes: an IMAGE_RELOCATION's type, rva, target/addend
struct FIXUP {                                  // 0x18 bytes: the resolved fixup the debug directory stores
    unsigned long dwType;                       // 0x00 (the PE debug fixup type, 0..10)
    unsigned long rva;                          // 0x04
    unsigned long rvaTarget;                    // 0x08
    unsigned long dwExtra;                      // 0x0c
    unsigned __int64 ullValue;                  // 0x10
};

// a wide copy of a symbol's name for an error message, freed at the end of the statement block
struct WSZSYM {
    wchar_t* p;
    WSZSYM(CON* pcon, const COMRefPtr<ICOFFSymRW>& psym) { p = WszDupUtf8(SzSymbol(pcon, psym)); }
    ~WSZSYM() { HeapFree(Heap::hheap, 0, p); }
};

// the SH-4 relocation types (IMAGE_REL_SH3_*); bit 0x8000 is the "mode" flag (SzSh4RelocationType prints ,NOMODE)
enum {
    REL_SH4_ABSOLUTE = 0, REL_SH4_DIRECT16, REL_SH4_DIRECT32, REL_SH4_DIRECT8, REL_SH4_DIRECT8_WORD, REL_SH4_DIRECT8_LONG,
    REL_SH4_DIRECT4, REL_SH4_DIRECT4_WORD, REL_SH4_DIRECT4_LONG, REL_SH4_PCREL8_WORD, REL_SH4_PCREL8_LONG,
    REL_SH4_PCREL12_WORD, REL_SH4_STARTOF_SECT, REL_SH4_SIZEOF_SECT, REL_SH4_SECTION, REL_SH4_SECREL,
    REL_SH4_DIRECT32_NB, REL_SH4_GPREL4_LONG, REL_SH4_TOKEN
};
// the base relocation type StoreBaseRelocation takes
enum { BASED_HIGHLOW = 3 };

const unsigned short* __stdcall SzSh4RelocationType(unsigned short wType, unsigned short* pcb, bool* pfReal);

// Find the section whose name is sz (file-local; the original takes the image in ecx and the name in esi).
// @ 0x004897a0
static SEC* __fastcall PsecFindSz(IMAGE* pimage, const char* sz)
{
    for (SEC* psec = pimage->psecFirst; psec != NULL; psec = psec->psecNext) {
        if (strcmp(sz, psec->szName) == 0)
            return psec;
    }
    return NULL;
}

// Does a relocation of this type leave the contribution's bytes alone (true: the ABS record)?
// @ 0x00489800
bool __stdcall FSh4SkipRelocation(CON* pcon, unsigned short wType, bool fPairOk)
{
    if ((wType & 0x7fff) == REL_SH4_ABSOLUTE)
        return true;
    if ((unsigned int)(wType & 0x7fff) - 1 < 0x12)
        return false;
    pcon->Fatal(0x4a6, (unsigned int)wType);
    return false;
}

// Apply the SH-4 relocations of one contribution to its raw data.  prel/crel: its relocations; pbRaw: the raw data
// (ibRaw is the file offset of its first byte).
// @ 0x00489830
void __stdcall ApplySh4Fixups(CON* pcon, _IMAGE_RELOCATION* prel, unsigned long crel, unsigned char* pbRaw,
                              COMRefPtr<ICOFFSymTabRW>& psymtab, IMAGE* pimage, unsigned long ibRaw,
                              const unsigned long* rgrvaExtern)
{
    bool fFixed = pimage->fFixed;
    bool fInDebug = pcon->pgrp->psec == psecDebug;
    bool fSaveFixups = (pimage->dwDbgFlags & 2) != 0 && !fInDebug;
    bool fPdata = pcon->pgrp->psec == psecException;
    unsigned long rvaCon = pcon->rva;

    for (; crel != 0; ++prel, --crel) {
        unsigned short wTypeRaw = prel->Type;
        unsigned int wType = wTypeRaw & 0x7fff;
        if (wType == REL_SH4_ABSOLUTE)
            continue;
        if (wType - 1 > 0x11)
            pcon->Fatal(0x4a6, (unsigned int)wTypeRaw);

        unsigned long dRva = prel->VirtualAddress - ibRaw;
        unsigned long rvaFix = dRva + rvaCon;
        unsigned char* pb = pbRaw + dRva;
        COMRefPtr<ICOFFSymRW> psym;
        int isecSym;
        unsigned char bClass;
        unsigned long rvaTarget;
        if (psymtab->GetSymbol(prel->SymbolTableIndex, &psym) < 0 || psym->GetSection(&isecSym) < 0 ||
            psym->GetStorageClass(&bClass) < 0 || psym->GetValue(&rvaTarget) < 0)
            pcon->Fatal(0x4d3);
        if ((short)wTypeRaw < 0)
            rvaTarget &= ~1UL;

        if (psecException != NULL && isecSym != 0 && psecException->isec == isecSym) {
            pcon->Error(0x7e8);
            CountFixupError(pimage);
        }

        bool fAbs = isecSym == -1;
        unsigned long va = fAbs ? rvaTarget : rvaTarget + pimage->ulImageBase;
        unsigned long wExtra = 0;
        if (fSaveFixups && !fAbs) {
            unsigned long scType;
            if (psym->GetType(&scType) < 0)
                pcon->Fatal(0x4d3);
            wExtra = WExtraFromScType(bClass, (unsigned short)scType);
            if (pextGp != NULL && rvaTarget == pextGp->rva && (bClass == 2 || bClass == 0x69)) {
                if (strcmp(SzSymbol(pcon, psym), "_gp") == 0)
                    wExtra |= 1;
            }
        }

        switch (wType) {
        case REL_SH4_DIRECT16:
            *(short*)pb += (short)va;
            break;
        case REL_SH4_DIRECT32:
            *(unsigned long*)pb += va;
            if (!fAbs) {
                if (fPdata)
                    pimage->ppdata->AddBaseRelocation(BASED_HIGHLOW, rvaFix - rvaCon, isecSym);
                else if (!fFixed)
                    StoreBaseRelocation(BASED_HIGHLOW, rvaFix, 0, isecSym, false);
            }
            break;
        case REL_SH4_DIRECT8:
            *pb += (unsigned char)va;
            break;
        case REL_SH4_DIRECT8_WORD:
            if ((va & 1) != 0) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7d8, wsz.p); }
                CountFixupError(pimage);
                va &= ~1UL;
            }
            *pb = (unsigned char)((unsigned short)(*pb * 2 + (short)va) >> 1);
            break;
        case REL_SH4_DIRECT8_LONG:
            if ((va & 3) != 0) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7d8, wsz.p); }
                CountFixupError(pimage);
                va &= ~3UL;
            }
            *pb = (unsigned char)((unsigned short)(*pb * 4 + (short)va) >> 2);
            break;
        case REL_SH4_DIRECT4:
            *pb = (*pb & 0xf0) | (unsigned char)((*pb & 0xf) + (char)va);
            break;
        case REL_SH4_DIRECT4_WORD:
            if ((va & 1) != 0) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7d8, wsz.p); }
                CountFixupError(pimage);
                va &= ~1UL;
            }
            *pb = (*pb & 0xf0) | (unsigned char)((va + (*pb & 0xf) * 2) >> 1);
            break;
        case REL_SH4_DIRECT4_LONG:
            if ((va & 3) != 0) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7d8, wsz.p); }
                CountFixupError(pimage);
                va &= ~3UL;
            }
            *pb = (*pb & 0xf0) | (unsigned char)((va + (*pb & 0xf) * 4) >> 2);
            break;
        case REL_SH4_PCREL8_WORD:
            if (fAbs) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7e0, wsz.p, L"PCREL8_WORD"); }
                CountFixupError(pimage);
            }
            va = rvaTarget + (-4 - rvaFix);
            if ((va & 1) != 0) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7d8, wsz.p); }
                CountFixupError(pimage);
                va &= ~1UL;
            }
            *pb = (unsigned char)((int)(va + *pb * 2) >> 1);
            break;
        case REL_SH4_PCREL8_LONG:
            if (fAbs) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7e0, wsz.p, L"PCREL8_LONG"); }
                CountFixupError(pimage);
            }
            va = rvaTarget + (-4 - rvaFix);
            if ((va & 3) != 0) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7d8, wsz.p); }
                CountFixupError(pimage);
                va &= ~3UL;
            }
            *pb = (unsigned char)((int)(va + *pb * 4) >> 2);
            break;
        case REL_SH4_PCREL12_WORD: {
            if (fAbs) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7e0, wsz.p, L"PCREL12_WORD"); }
                CountFixupError(pimage);
            }
            va = rvaTarget + (-4 - rvaFix);
            if ((va & 1) != 0) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7d8, wsz.p); }
                CountFixupError(pimage);
                va &= ~1UL;
            }
            unsigned short w = *(unsigned short*)pb;
            unsigned int disp = w & 0xfff;
            if ((w & 0x800) != 0)
                disp |= 0xfffff000;
            *(unsigned short*)pb = ((unsigned short)((va + disp * 2) >> 1) ^ w) & 0xfff ^ w;
            break;
        }
        case REL_SH4_STARTOF_SECT: {
            SEC* psec = PsecFindSz(pimage, SzSymbol(pcon, psym));
            if (psec == NULL) {
                WSZSYM wsz(pcon, psym);
                pcon->Fatal(0x4a4, wsz.p);
            }
            rvaTarget = psec->rva;
            *(unsigned long*)pb += pimage->ulImageBase + psec->rva;
            fAbs = false;
            if (!fFixed)
                StoreBaseRelocation(BASED_HIGHLOW, rvaFix, 0, psec->isec, false);
            break;
        }
        case REL_SH4_SIZEOF_SECT: {
            SEC* psec = PsecFindSz(pimage, SzSymbol(pcon, psym));
            if (psec == NULL) {
                WSZSYM wsz(pcon, psym);
                pcon->Fatal(0x4a4, wsz.p);
            }
            rvaTarget = psec->rva;
            *(unsigned long*)pb += psec->cbVirt;
            fAbs = false;
            break;
        }
        case REL_SH4_SECTION:
            if (isecSym < 1) {
                if (fAbs)
                    *(short*)pb += (short)(pimage->cSec + 1);
            } else {
                *(short*)pb += (short)isecSym;
            }
            break;
        case REL_SH4_SECREL:
            if (fAbs) {
                if (!fInDebug) {
                    { WSZSYM wsz(pcon, psym); pcon->Error(0x7e0, wsz.p, L"SECREL"); }
                    CountFixupError(pimage);
                }
            } else {
                SEC* psec = pimage->PsecFindIsec(isecSym);
                if (psec != NULL) {
                    rvaTarget -= psec->rva;
                    *(unsigned long*)pb += rvaTarget;
                    break;
                }
            }
            *(unsigned long*)pb += rvaTarget;
            break;
        case REL_SH4_DIRECT32_NB:
            if (fAbs) {
                { WSZSYM wsz(pcon, psym); pcon->Error(0x7e0, wsz.p, L"DIRECT32_NB"); }
                CountFixupError(pimage);
            }
            *(unsigned long*)pb += rvaTarget;
            break;
        case REL_SH4_GPREL4_LONG:
            if (pextGp == NULL) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
            } else if (fAbs || rvaTarget < rvaGp || rvaGpMax <= rvaTarget) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
            } else {
                int off = (int)(rvaTarget - pextGp->ibValue);
                if (off < 0 || off > 0x3c) {
                    wchar_t* wszSec = WszDupUtf8(SzNameFromISec(pimage, isecSym));
                    {
                        WSZSYM wsz(pcon, psym);
                        pcon->Error(0x7d4, wsz.p, wszSec);
                    }
                    HeapFree(Heap::hheap, 0, wszSec);
                    CountFixupError(pimage);
                }
                if ((off & 3) != 0) {
                    { WSZSYM wsz(pcon, psym); pcon->Error(0x7d8, wsz.p); }
                    CountFixupError(pimage);
                }
                *pb = (unsigned char)(off >> 2) | (*pb & 0xf0);
            }
            break;
        case REL_SH4_TOKEN: {
            unsigned int tk = TkFromCoffSym(pcon, psym.p);
            unsigned int tkNew;
            if (!pcon->pmod->mapTk.map(tk, &tkNew))
                pcon->Fatal(1000);
            *(unsigned long*)pb = tkNew;
            break;
        }
        }

        if (fSaveFixups && !fAbs) {
            if (!fPdata)
                SaveDebugFixup(wTypeRaw, (unsigned short)wExtra, rvaFix, rvaTarget);
            else
                pimage->ppdata->SaveDebugFixup(wTypeRaw, (unsigned short)wExtra, rvaFix - rvaCon, rvaTarget);
        }
    }
}

// Set up the SH-4 flavour of the linker: section alignment 4 KB unless /OPT:NOWIN98, the relocation hooks.
// @ 0x0048a490
void __stdcall Sh4LinkerInit(IMAGE* pimage, bool* pfBaseRelocs)
{
    if ((pimage->dwOpt & 1) == 0)
        pimage->cbSecAlign = 0x1000;
    if (Tool == TOOL_5 && pimage->wSubsystem != 9)
        Fatal(NULL, 0x4ab, L"SH4", L"/SUBSYSTEM:WINDOWSCE");
    *pfBaseRelocs = false;
    ApplyFixups = ApplySh4Fixups;
    FSkipRelocation = FSh4SkipRelocation;
    if (pimage->cbSecAlign < 0x1000) {
        fImageMappedAsFile = true;
        pimage->cbFileAlign = pimage->cbSecAlign;
    }
}

// Count the base relocations a contribution needs (DIRECT32 and STARTOF_SECT: 1 each) and note gp-relative symbols.
// @ 0x0048a500
unsigned long __stdcall CSh4BaseRelocs(IMAGE* pimage, CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, unsigned long ibRaw,
                                        _IMAGE_RELOCATION* prel, unsigned long crel, unsigned long isecCon)
{
    unsigned long cBase = 0;
    if (crel != 0) {
        do {
            unsigned short wType = prel->Type;
            if ((wType & 0x7fff) != REL_SH4_ABSOLUTE) {
                if ((unsigned int)(wType & 0x7fff) - 1 > 0x11)
                    pcon->Fatal(0x4a6, (unsigned int)wType);
                COMRefPtr<ICOFFSymRO> psym;
                unsigned char bClass;
                int isecSym;
                if (psymtab->GetSymbol(prel->SymbolTableIndex, &psym) < 0 || psym->GetStorageClass(&bClass) < 0 ||
                    psym->GetSection(&isecSym) < 0)
                    pcon->Fatal(0x4d3);
                if (bClass == 0xe) {
                    COMRefPtr<ICOFFName> pname;
                    const char* szName;
                    unsigned long cch;
                    if (psym->GetNameObj(&pname) < 0 || pname->GetName(&szName, &cch) < 0)
                        pcon->Fatal(0x4d3);
                    pcon->Fatal(0x4a2, WszDupUtf8(szName));
                }
                if (pimage->FBuildGraph())
                    ProcessRelocForTCE(pcon, psymtab, prel);
                unsigned int w = wType & 0x7fff;
                if (w == REL_SH4_DIRECT32 || w == REL_SH4_STARTOF_SECT)
                    cBase++;
                else if (w == REL_SH4_GPREL4_LONG)
                    bv_setAndReadBit(bvGprel, prel->SymbolTableIndex);
            }
            prel++;
        } while (--crel != 0);
    }
    return cBase;
}

// Name and width of an SH-4 relocation type: *pcb the width of the patched field, *pfReal false for ABS/unknown.
// With the 0x8000 flag the name is copied to a static buffer with ",NOMODE" appended.
// @ 0x0048a6d0
const unsigned short* __stdcall SzSh4RelocationType(unsigned short wType, unsigned short* pcb, bool* pfReal)
{
    static wchar_t szBuf[0x32];                 // 0x4b3068
    const wchar_t* sz;
    unsigned short cb = 0;
    switch (wType & 0x7fff) {
    case REL_SH4_ABSOLUTE:        sz = L"ABS"; break;
    case REL_SH4_DIRECT16:        sz = L"DIRECT16"; cb = 2; break;
    case REL_SH4_DIRECT32:        sz = L"DIRECT32"; cb = 4; break;
    case REL_SH4_DIRECT8:         sz = L"DIRECT8"; cb = 1; break;
    case REL_SH4_DIRECT8_WORD:    sz = L"DIRECT8_WORD"; cb = 1; break;
    case REL_SH4_DIRECT8_LONG:    sz = L"DIRECT8_LONG"; cb = 1; break;
    case REL_SH4_DIRECT4:         sz = L"DIRECT4"; cb = 1; break;
    case REL_SH4_DIRECT4_WORD:    sz = L"DIRECT4_WORD"; cb = 1; break;
    case REL_SH4_DIRECT4_LONG:    sz = L"DIRECT4_LONG"; cb = 1; break;
    case REL_SH4_PCREL8_WORD:     sz = L"PCREL8_WORD"; cb = 1; break;
    case REL_SH4_PCREL8_LONG:     sz = L"PCREL8_LONG"; cb = 1; break;
    case REL_SH4_PCREL12_WORD:    sz = L"PCREL12_WORD"; cb = 1; break;
    case REL_SH4_STARTOF_SECT:    sz = L"STARTOF_SECT"; cb = 4; break;
    case REL_SH4_SIZEOF_SECT:     sz = L"SIZEOF_SECT"; cb = 4; break;
    case REL_SH4_SECTION:         sz = L"SECTION"; cb = 4; break;
    case REL_SH4_SECREL:          sz = L"SECREL"; cb = 4; break;
    case REL_SH4_DIRECT32_NB:     sz = L"DIRECT32_NB"; cb = 4; break;
    case REL_SH4_GPREL4_LONG:     sz = L"GPREL4_LONG"; cb = 1; break;
    case REL_SH4_TOKEN:           sz = L"TOKEN"; cb = 4; break;
    default:                      sz = NULL; break;
    }
    *pcb = cb;
    unsigned int wMode = wType & 0x8000;
    *pfReal = cb != 0;
    if (wMode == 0)
        return sz;
    wcscpy(szBuf, sz);
    if ((wMode & 0x8000) != 0) {
        wcscat(szBuf, L",NOMODE");
        wMode = 0;
    }
    if ((unsigned short)wMode != 0) {
        size_t cch = wcslen(szBuf);
        _swprintf_c(szBuf + cch, 0x32 - cch, L",0x%04X", (unsigned short)wMode);
    }
    return szBuf;
}

// How many fixups of rgxfixup[0..cxfixup) point into [rvaLo, rvaHi); 0 if one has a type this module does not know.
// @ 0x0048a900
unsigned int __stdcall CfixupSh4FromRgxfixup(const XFIXUP* pxf, unsigned int cxf, unsigned long rvaLo, unsigned long rvaHi)
{
    const XFIXUP* pxfEnd = pxf + cxf;
    unsigned int cfixup = 0;
    if (pxf < pxfEnd) {
        while (pxf->wType < 0x13) {
            if (pxf->rva >= rvaLo && pxf->rva < rvaHi)
                cfixup++;
            pxf++;
            if (pxf >= pxfEnd)
                return cfixup;
        }
        return 0;
    }
    return cfixup;
}

// Resolve the debug directory's XFIXUPs that lie in [rvaLo, rvaHi) (raw bytes at pbRaw) into FIXUP records: the value
// each patched field held minus the target.  ullBase: the image base (ullGp is unused for SH-4).
// @ 0x0048a950
void __stdcall Sh4BuildRgfixupFromRgxfixup(unsigned __int64 ullBase, unsigned __int64 ullGp, const XFIXUP* pxf,
                                           unsigned int cxf, unsigned long rvaLo, unsigned long rvaHi,
                                           const unsigned char* pbRaw, FIXUP* pfixup)
{
    const XFIXUP* pxfEnd = pxf + cxf;
    for (; pxf < pxfEnd; pxf++) {
        unsigned long zero[2] = { 0, 0 };
        unsigned long rva = pxf->rva;
        unsigned long rvaTarget = pxf->rvaTarget;
        unsigned __int64 ullTarget = ullBase + rvaTarget;
        bool fOut = rva < rvaLo || rvaHi <= rva;
        const unsigned char* pb = fOut ? (const unsigned char*)zero : pbRaw + (rva - rvaLo);
        unsigned long dwType;
        unsigned __int64 ullValue;
        if (pxf->wType == REL_SH4_DIRECT16) {
            dwType = 5;
            ullValue = (unsigned short)(*(const unsigned short*)pb - (unsigned short)ullTarget);
        } else if (pxf->wType == REL_SH4_DIRECT32) {
            dwType = 0;
            ullValue = (unsigned __int64)*(const unsigned long*)pb - ullTarget;
        } else if (pxf->wType == REL_SH4_DIRECT32_NB) {
            dwType = 1;
            ullValue = (unsigned __int64)*(const unsigned long*)pb - (unsigned __int64)rvaTarget;
        } else {
            continue;
        }
        if (!fOut) {
            pfixup->dwType = dwType;
            pfixup->rva = rva;
            pfixup->rvaTarget = rvaTarget;
            pfixup->dwExtra = 0;
            pfixup->ullValue = ullValue;
            pfixup++;
        }
    }
}
