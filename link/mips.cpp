// mips.obj (link.exe 0x47d9a0-0x47f020): MIPS (R4000, MIPS16, MIPSFPU, MIPSFPU16) support for the linker: applies the
// MIPS relocations of one contribution (REFHALF/REFWORD/JMPADDR/REFHI+PAIR/REFLO/GPREL/LITERAL/SECTION/SECREL*/TOKEN/
// JMPADDR16/REFWORDNB), counts base relocations, names relocation types, and converts the XFIXUP records the debug
// directory keeps into FIXUPs. 8 functions. First draft; status in mips.md.
// Build: python3 tools/ltcg.py link.exe src/link/mips.cpp --flags "/O2 /MD /Gy /Gz /TP /Zc:wchar_t- /EHsc" --all-internal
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
        AT(0x10, short, isec)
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

// the MIPS relocation types (IMAGE_REL_MIPS_*)
enum {
    REL_MIPS_ABSOLUTE = 0, REL_MIPS_REFHALF, REL_MIPS_REFWORD, REL_MIPS_JMPADDR, REL_MIPS_REFHI, REL_MIPS_REFLO,
    REL_MIPS_GPREL, REL_MIPS_LITERAL, REL_MIPS_SECTION = 10, REL_MIPS_SECREL, REL_MIPS_SECRELLO, REL_MIPS_SECRELHI,
    REL_MIPS_TOKEN, REL_MIPS_JMPADDR16 = 0x10, REL_MIPS_REFWORDNB = 0x22, REL_MIPS_PAIR = 0x25
};
// the base relocation types StoreBaseRelocation takes (IMAGE_REL_BASED_*)
enum { BASED_HIGH = 1, BASED_LOW = 2, BASED_HIGHLOW = 3, BASED_HIGHADJ = 4, BASED_MIPS_JMPADDR = 5, BASED_MIPS_JMPADDR16 = 9 };

const unsigned short* __stdcall SzMipsRelocationType(unsigned short wType, unsigned short* pcb, bool* pfReal);

// Does a relocation of this type leave the contribution's bytes alone (true: the ABS record)?  PAIR alone is an error.
// @ 0x0047d9a0
bool __stdcall FMipsSkipRelocation(CON* pcon, unsigned short wType, bool fPairOk)
{
    switch (wType) {
    case REL_MIPS_ABSOLUTE:
        return true;
    case REL_MIPS_REFHALF: case REL_MIPS_REFWORD: case REL_MIPS_JMPADDR: case REL_MIPS_REFHI: case REL_MIPS_REFLO:
    case REL_MIPS_GPREL: case REL_MIPS_LITERAL: case REL_MIPS_SECTION: case REL_MIPS_SECREL: case REL_MIPS_SECRELLO:
    case REL_MIPS_SECRELHI: case REL_MIPS_TOKEN: case REL_MIPS_JMPADDR16: case REL_MIPS_REFWORDNB:
        return false;
    case REL_MIPS_PAIR:
        if (!fPairOk)
            return true;
        pcon->Fatal(0x4a3, L"PAIR");
    }
    pcon->Fatal(0x4a6, (unsigned int)wType);
    return false;
}

// Apply the MIPS relocations of one contribution to its raw data.  prel/crel: its relocations; pbRaw: the raw data
// (ibRaw is the file offset of its first byte).
// @ 0x0047da30
void __stdcall ApplyMipsFixups(CON* pcon, _IMAGE_RELOCATION* prel, unsigned long crel, unsigned char* pbRaw,
                               COMRefPtr<ICOFFSymTabRW>& psymtab, IMAGE* pimage, unsigned long ibRaw,
                               const unsigned long* rgrvaExtern)
{
    bool fFixed = pimage->fFixed;
    bool fInDebug = pcon->pgrp->psec == psecDebug;
    bool fSaveFixups = (pimage->dwDbgFlags & 2) != 0 && !fInDebug;
    bool fPdata = pcon->pgrp->psec == psecException;
    unsigned long rvaCon = pcon->rva;

    for (; crel != 0; ++prel, --crel) {
        unsigned short wType = prel->Type;
        switch (wType) {
        case REL_MIPS_ABSOLUTE:
            continue;
        case REL_MIPS_REFHALF: case REL_MIPS_REFWORD: case REL_MIPS_JMPADDR: case REL_MIPS_REFHI: case REL_MIPS_REFLO:
        case REL_MIPS_GPREL: case REL_MIPS_LITERAL: case REL_MIPS_SECTION: case REL_MIPS_SECREL: case REL_MIPS_SECRELLO:
        case REL_MIPS_SECRELHI: case REL_MIPS_TOKEN: case REL_MIPS_JMPADDR16: case REL_MIPS_REFWORDNB:
            break;
        case REL_MIPS_PAIR:
            pcon->Fatal(0x4a3, L"PAIR");
        default:
            pcon->Fatal(0x4a6, (unsigned int)wType);
        }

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

        if (psecException != NULL && isecSym != 0 && psecException->isec == isecSym) {
            if (wType == REL_MIPS_REFWORD) {
                pimage->ppdata->TrackReloc(pcon, rvaFix, rvaTarget, *(unsigned long*)pb);
            } else {
                unsigned short cb;
                bool fReal;
                pcon->Error(0x7e5, SzMipsRelocationType(wType, &cb, &fReal), L"REFWORD");
                CountFixupError(pimage);
            }
        }

        bool fAbs = isecSym == -1;
        unsigned long va = fAbs ? rvaTarget : rvaTarget + pimage->ulImageBase;
        if (fSaveFixups && !fAbs) {
            unsigned long scType;
            if (psym->GetType(&scType) < 0)
                pcon->Fatal(0x4d3);
            unsigned long wExtra = WExtraFromScType(bClass, (unsigned short)scType);
            if (pextGp != NULL && rvaTarget == pextGp->rva && (bClass == 2 || bClass == 0x69)) {
                if (strcmp(SzSymbol(pcon, psym), "_gp") == 0)
                    wExtra |= 1;
            }
            if (!fPdata)
                SaveDebugFixup(wType, (unsigned short)wExtra, rvaFix, rvaTarget);
            else
                pimage->ppdata->SaveDebugFixup(wType, (unsigned short)wExtra, rvaFix - rvaCon, rvaTarget);
        }

        switch (wType) {
        case REL_MIPS_REFHALF:
            *(short*)pb += (short)(va >> 16);
            if (!fAbs && !fFixed)
                StoreBaseRelocation(BASED_HIGH, rvaFix, 0, isecSym, false);
            break;
        case REL_MIPS_REFWORD:
            *(unsigned long*)pb += va;
            if (!fAbs) {
                if (fPdata)
                    pimage->ppdata->AddBaseRelocation(BASED_HIGHLOW, rvaFix - rvaCon, isecSym);
                else if (!fFixed)
                    StoreBaseRelocation(BASED_HIGHLOW, rvaFix, 0, isecSym, false);
            }
            break;
        case REL_MIPS_JMPADDR: {
            if (fAbs && !fFixed) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"JMPADDR");
                CountFixupError(pimage);
            }
            unsigned long ulInsn = *(unsigned long*)pb;
            if ((va & 1) != 0) {
                if ((ulInsn & 0xfc000000) != 0xc000000) {       // not a JAL: cannot become a JALX
                    pcon->Error(0x7df);
                    CountFixupError(pimage);
                    break;
                }
                ulInsn = (ulInsn & 0x3ffffff) | 0x74000000;
                va &= ~1UL;
            }
            if ((va & 3) != 0) {
                {
                    WSZSYM wsz(pcon, psym);
                    pcon->Error(0x7d8, wsz.p);
                }
                CountFixupError(pimage);
                va &= ~3UL;
            }
            *(unsigned long*)pb = ((((va >> 2) + ulInsn) ^ ulInsn) & 0x3ffffff) ^ ulInsn;
            if (!fAbs && !fFixed)
                StoreBaseRelocation(BASED_MIPS_JMPADDR, rvaFix, 0, isecSym, false);
            break;
        }
        case REL_MIPS_REFHI: {
            if (prel[1].Type != REL_MIPS_PAIR)
                pcon->Fatal(0x4a3, L"REFHI");
            --crel;
            if (fSaveFixups && !fAbs)
                SaveDebugFixup(prel[1].Type, 0, prel[1].VirtualAddress - ibRaw + rvaCon, prel[1].SymbolTableIndex);
            unsigned long v = va + *(short*)pb * 0x10000 + (short)prel[1].SymbolTableIndex;
            if (!fAbs && !fFixed)
                StoreBaseRelocation(BASED_HIGHADJ, rvaFix, (int)v, isecSym, false);
            *(short*)pb = (short)((v + 0x8000) >> 16);
            ++prel;
            break;
        }
        case REL_MIPS_REFLO:
            *(short*)pb += (short)va;
            if (!fAbs && !fFixed)
                StoreBaseRelocation(BASED_LOW, rvaFix, 0, isecSym, false);
            break;
        case REL_MIPS_GPREL:
        case REL_MIPS_LITERAL:
            if (pextGp == NULL) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
            } else if (!fAbs && rvaTarget >= rvaGp && rvaTarget < rvaGpMax) {
                int v = (int)*(short*)pb - (int)pextGp->ibValue + (int)rvaTarget;
                if (v < -0x8000 || v > 0x7fff) {
                    wchar_t* wszSec = WszDupUtf8(SzNameFromISec(pimage, isecSym));
                    {
                        WSZSYM wsz(pcon, psym);
                        pcon->Error(0x7d4, wsz.p, wszSec);
                    }
                    HeapFree(Heap::hheap, 0, wszSec);
                    CountFixupError(pimage);
                }
                *(short*)pb = (short)v;
            } else {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7d3, wsz.p);
                CountFixupError(pimage);
            }
            break;
        case REL_MIPS_SECTION:
            if (isecSym < 1) {
                if (fAbs)
                    *(short*)pb += (short)(pimage->cSec + 1);
            } else {
                *(short*)pb += (short)isecSym;
            }
            break;
        case REL_MIPS_SECREL: {
            bool fCheck = false;
            if (!fAbs) {
                SEC* psec = pimage->PsecFindIsec(isecSym);
                if (psec != NULL)
                    rvaTarget -= psec->rva;
                fCheck = !fInDebug;
            } else if (!fInDebug) {
                {
                    WSZSYM wsz(pcon, psym);
                    pcon->Error(0x7e0, wsz.p, L"SECREL");
                }
                CountFixupError(pimage);
                fCheck = true;
            }
            if (fCheck && rvaTarget > 0x7fff) {
                wchar_t* wszSec = WszDupUtf8(SzNameFromISec(pimage, isecSym));
                {
                    WSZSYM wsz(pcon, psym);
                    pcon->Error(0x7d4, wsz.p, wszSec);
                }
                HeapFree(Heap::hheap, 0, wszSec);
                CountFixupError(pimage);
            }
            *(unsigned long*)pb += rvaTarget;
            break;
        }
        case REL_MIPS_SECRELLO:
            if (!fAbs) {
                SEC* psec = pimage->PsecFindIsec(isecSym);
                if (psec != NULL)
                    rvaTarget -= psec->rva;
            } else {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"SECRELLO");
                CountFixupError(pimage);
            }
            *(short*)pb += (short)rvaTarget;
            break;
        case REL_MIPS_SECRELHI: {
            if (!fAbs) {
                SEC* psec = pimage->PsecFindIsec(isecSym);
                if (psec != NULL)
                    rvaTarget -= psec->rva;
            } else {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"SECRELHI");
                CountFixupError(pimage);
            }
            if (prel[1].Type != REL_MIPS_PAIR)
                pcon->Fatal(0x4a3, L"SECRELHI");
            --crel;
            if (fSaveFixups && !fAbs)
                SaveDebugFixup(prel[1].Type, 0, prel[1].VirtualAddress - ibRaw + rvaCon, prel[1].SymbolTableIndex);
            *(short*)pb = (short)((rvaTarget + *(short*)pb * 0x10000 + 0x8000 + (short)prel[1].SymbolTableIndex) >> 16);
            ++prel;
            break;
        }
        case REL_MIPS_TOKEN: {
            unsigned int tk = TkFromCoffSym(pcon, psym.p);
            unsigned int tkNew;
            if (!pcon->pmod->mapTk.map(tk, &tkNew))
                pcon->Fatal(1000);
            *(unsigned long*)pb = tkNew;
            break;
        }
        case REL_MIPS_JMPADDR16: {
            if (fAbs && !fFixed) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"JMPADDR16");
                CountFixupError(pimage);
            }
            int w = *(short*)pb;
            if ((w & 0xfc00) == 0x1800) {
                unsigned short* pw2 = (unsigned short*)(pb + 2);
                int lo = (((w & 0x1f) << 10 | (w & 0x3e0)) << 11) | (int)(short)*pw2;
                unsigned long vaHi = va;
                va &= ~1UL;
                unsigned short wHi = (unsigned short)((~(vaHi << 10) & 0x400) | 0x1800);
                if ((vaHi & 2) != 0) {
                    {
                        WSZSYM wsz(pcon, psym);
                        pcon->Error(0x7d8, wsz.p);
                    }
                    CountFixupError(pimage);
                    va &= ~2UL;
                }
                int v = (int)(va >> 2) + lo;
                *(unsigned short*)pb = (unsigned short)((v >> 11) & 0x3e0) | (unsigned short)((v >> 21) & 0x1f) | wHi;
                *pw2 = (unsigned short)v;
                if (!fAbs && !fFixed)
                    StoreBaseRelocation(BASED_MIPS_JMPADDR16, rvaFix, 0, isecSym, false);
            } else {
                pcon->Error(0x7df);
                CountFixupError(pimage);
            }
            break;
        }
        case REL_MIPS_REFWORDNB:
            if (fAbs) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"REFWORDNB");
                CountFixupError(pimage);
            }
            *(unsigned long*)pb += rvaTarget;
            break;
        }
    }
}

// Choose the offset (in a 64-byte window of the contribution) at which a dynamic-base relocation record should start so
// the fewest REFWORDs fall across a 4 KB page boundary.  Returns the padding to insert.
// @ 0x0047e720
unsigned long __stdcall CbMipsAdjustForDynamicBase(unsigned long rvaBase, unsigned long cStep, _IMAGE_RELOCATION* prel,
                                                   unsigned long crel)
{
    unsigned int rgc[0x44];
    memset(rgc, 0, sizeof(rgc));
    for (; crel != 0; --crel, ++prel) {
        if (prel->Type == REL_MIPS_REFWORD && rvaBase < prel->VirtualAddress + 0x44U) {
            unsigned int off = (prel->VirtualAddress - rvaBase + 0x44) & 0xfff;
            if (off != 0 && (int)(off - 4) < 0x41) {
                if ((int)(off - 3) >= 0)
                    rgc[off - 3]++;
                if ((int)(off - 2) >= 0)
                    rgc[off - 2]++;
                if ((int)(off - 1) >= 0)
                    rgc[off - 1]++;
            }
        }
    }
    unsigned long cbBest = 0;
    unsigned int cMin = 0xffffffff;
    unsigned int i = 0;
    do {
        if (rgc[i] <= cMin) {
            cbBest = 0x40 - i;
            cMin = rgc[i];
        }
        i += cStep;
    } while (i < 0x41);
    return cbBest;
}

// Set up the MIPS flavour of the linker: section alignment 4 KB unless /OPT:NOWIN98, the relocation hooks.
// @ 0x0047e7f0
void __stdcall MipsLinkerInit(IMAGE* pimage, bool* pfBaseRelocs)
{
    const wchar_t* szMachine;
    if (pimage->wMachine == 0x266)
        szMachine = L"MIPS16";
    else if (pimage->wMachine == 0x366)
        szMachine = L"MIPSFPU";
    else if (pimage->wMachine == 0x466)
        szMachine = L"MIPSFPU16";
    else
        szMachine = L"MIPS";
    if ((pimage->dwOpt & 1) == 0)
        pimage->cbSecAlign = 0x1000;
    if (Tool == TOOL_5 && pimage->wSubsystem != 9)
        Fatal(NULL, 0x4ab, szMachine, L"/SUBSYSTEM:WINDOWSCE");
    *pfBaseRelocs = false;
    FSkipRelocation = FMipsSkipRelocation;
    pfnCbAdjustForDynamicBase = CbMipsAdjustForDynamicBase;
    ApplyFixups = ApplyMipsFixups;
    if (pimage->cbSecAlign < 0x1000) {
        fImageMappedAsFile = true;
        pimage->cbFileAlign = pimage->cbSecAlign;
    }
}

// Count the base relocations a contribution needs (REFHALF/REFWORD/JMPADDR/REFLO/JMPADDR16: 1, REFHI+PAIR: 2) and note
// misaligned REFWORDs and gp-relative symbols.
// @ 0x0047e8a0
unsigned long __stdcall CMipsBaseRelocs(IMAGE* pimage, CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, unsigned long ibRaw,
                                         _IMAGE_RELOCATION* prel, unsigned long crel, unsigned long isecCon)
{
    unsigned long cBase = 0;
    bool fMisaligned = false;
    unsigned long cbAlign = (pcon->flags & 8) != 0 ? 1 : RvaAlign(1, pcon->flags);

    if (crel != 0) {
        do {
            unsigned short wType = prel->Type;
            switch (wType) {
            case REL_MIPS_ABSOLUTE:
            case REL_MIPS_PAIR:
                break;
            case REL_MIPS_REFHALF: case REL_MIPS_REFWORD: case REL_MIPS_JMPADDR: case REL_MIPS_REFHI: case REL_MIPS_REFLO:
            case REL_MIPS_GPREL: case REL_MIPS_LITERAL: case REL_MIPS_SECTION: case REL_MIPS_SECREL: case REL_MIPS_SECRELLO:
            case REL_MIPS_SECRELHI: case REL_MIPS_TOKEN: case REL_MIPS_JMPADDR16: case REL_MIPS_REFWORDNB: {
                unsigned long isymTarget = prel->SymbolTableIndex;
                COMRefPtr<ICOFFSymRO> psym;
                unsigned char bClass;
                if (psymtab->GetSymbol(isymTarget, &psym) < 0 || psym->GetStorageClass(&bClass) < 0)
                    pcon->Fatal(0x4d3);
                {
                    COMRefPtr<ICOFFName> pname;
                    const char* szName;
                    unsigned long cch;
                    if (psym->GetNameObj(&pname) < 0 || pname->GetName(&szName, &cch) < 0)
                        pcon->Fatal(0x4d3);
                    if (bClass == 0xe)
                        pcon->Fatal(0x4a2, WszDupUtf8(szName));
                    if (pimage->FBuildGraph())
                        ProcessRelocForTCE(pcon, psymtab, prel);
                    unsigned long dRva = prel->VirtualAddress - ibRaw;
                    switch (wType) {
                    case REL_MIPS_REFWORD:
                        if (cbAlign < 4 || (dRva & 3) != 0)
                            fMisaligned = true;
                        // fall through
                    case REL_MIPS_REFHALF: case REL_MIPS_JMPADDR: case REL_MIPS_REFLO: case REL_MIPS_JMPADDR16:
                        cBase++;
                        break;
                    case REL_MIPS_REFHI:
                        cBase += 2;
                        break;
                    case REL_MIPS_GPREL: case REL_MIPS_LITERAL:
                        bv_setAndReadBit(bvGprel, isymTarget);
                        break;
                    }
                }
                break;
            }
            default:
                pcon->Fatal(0x4a6, (unsigned int)wType);
            }
            prel++;
        } while (--crel != 0);
    }
    pcon->bFlags35 = (pcon->bFlags35 & ~2) | (fMisaligned ? 2 : 0);
    return cBase;
}

// Name and size of a MIPS relocation type: *pcb the width of the patched field, *pfReal false for ABS/PAIR.
// @ 0x0047eb30
const unsigned short* __stdcall SzMipsRelocationType(unsigned short wType, unsigned short* pcb, bool* pfReal)
{
    const wchar_t* sz;
    switch (wType) {
    case REL_MIPS_ABSOLUTE:  sz = L"ABS"; break;
    case REL_MIPS_REFHALF:   *pcb = 2; *pfReal = true; return L"REFHALF";
    case REL_MIPS_REFWORD:   *pcb = 4; *pfReal = true; return L"REFWORD";
    case REL_MIPS_JMPADDR:   *pcb = 4; *pfReal = true; return L"JMPADDR";
    case REL_MIPS_REFHI:     *pcb = 2; *pfReal = true; return L"REFHI";
    case REL_MIPS_REFLO:     *pcb = 2; *pfReal = true; return L"REFLO";
    case REL_MIPS_GPREL:     *pcb = 2; *pfReal = true; return L"GPREL";
    case REL_MIPS_LITERAL:   *pcb = 2; *pfReal = true; return L"LITERAL";
    case REL_MIPS_SECTION:   *pcb = 2; *pfReal = true; return L"SECTION";
    case REL_MIPS_SECREL:    *pcb = 4; *pfReal = true; return L"SECREL";
    case REL_MIPS_SECRELLO:  *pcb = 2; *pfReal = true; return L"SECRELLO";
    case REL_MIPS_SECRELHI:  *pcb = 2; *pfReal = true; return L"SECRELHI";
    case REL_MIPS_TOKEN:     *pcb = 4; *pfReal = true; return L"TOKEN";
    case REL_MIPS_JMPADDR16: *pcb = 4; *pfReal = true; return L"JMPADDR16";
    case REL_MIPS_REFWORDNB: *pcb = 4; *pfReal = true; return L"REFWORDNB";
    case REL_MIPS_PAIR:      sz = L"PAIR"; break;
    default:                 sz = NULL; break;
    }
    *pcb = 0;
    *pfReal = false;
    return sz;
}

// How many fixups of rgxfixup[0..cxfixup) point into [rvaLo, rvaHi) and would become FIXUP records.
// @ 0x0047edb0
unsigned int __stdcall CfixupMipsFromRgxfixup(const XFIXUP* pxf, unsigned int cxf, unsigned long rvaLo, unsigned long rvaHi)
{
    const XFIXUP* pxfEnd = pxf + cxf;
    unsigned int cfixup = 0;
    if (pxf >= pxfEnd)
        return 0;
    do {
        switch (pxf->wType) {
        case REL_MIPS_ABSOLUTE: case REL_MIPS_JMPADDR: case REL_MIPS_SECREL: case REL_MIPS_SECRELLO: case REL_MIPS_TOKEN:
        case REL_MIPS_JMPADDR16:
            break;
        case REL_MIPS_REFHI:
            pxf++;
            if (pxf->wType != REL_MIPS_PAIR)
                return 0;
            // fall through
        case REL_MIPS_REFHALF: case REL_MIPS_REFWORD: case REL_MIPS_REFLO: case REL_MIPS_GPREL: case REL_MIPS_LITERAL:
        case REL_MIPS_REFWORDNB:
            if (pxf->rva >= rvaLo && pxf->rva < rvaHi)
                cfixup++;
            break;
        default:
            return 0;
        case REL_MIPS_SECRELHI:
            pxf++;
            if (pxf->wType != REL_MIPS_PAIR)
                return 0;
        }
        pxf++;
    } while (pxf < pxfEnd);
    return cfixup;
}

// Resolve the debug directory's XFIXUPs that lie in [rvaLo, rvaHi) (raw bytes at pbRaw) into FIXUP records:
// the value each patched field held minus the target, in the record's units.  ullBase/ullGp: image base and gp.
// @ 0x0047ee60
void __stdcall MipsBuildRgfixupFromRgxfixup(unsigned __int64 ullBase, unsigned __int64 ullGp, const XFIXUP* pxf,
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
        switch (pxf->wType) {
        case REL_MIPS_REFHALF: {
            unsigned int v = *(const unsigned short*)pb - ((unsigned long)ullTarget >> 16);
            dwType = 8;
            ullValue = (unsigned __int64)((__int64)(int)v << 16);
            break;
        }
        case REL_MIPS_REFWORD:
            dwType = 0;
            ullValue = (unsigned __int64)*(const unsigned long*)pb - ullTarget;
            break;
        case REL_MIPS_REFHI: {
            unsigned int v = *(const unsigned short*)pb * 0x10000 + (int)(short)((short)pxf[1].rvaTarget + (short)ullTarget);
            pxf++;
            dwType = 10;
            ullValue = (unsigned __int64)v - ullTarget;
            break;
        }
        case REL_MIPS_REFLO:
            dwType = 5;
            ullValue = (unsigned short)(*(const unsigned short*)pb - (unsigned short)ullTarget);
            break;
        case REL_MIPS_GPREL:
        case REL_MIPS_LITERAL:
            dwType = 7;
            ullValue = ullGp + ((unsigned __int64)(__int64)*(const short*)pb - ullTarget);
            break;
        case REL_MIPS_SECRELHI:
            pxf++;
            continue;
        case REL_MIPS_REFWORDNB:
            dwType = 1;
            ullValue = (unsigned __int64)*(const unsigned long*)pb - (unsigned __int64)rvaTarget;
            break;
        default:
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
