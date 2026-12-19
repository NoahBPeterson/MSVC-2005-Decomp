// i386.obj (link.exe 0x44eae0-0x44f93f): x86 relocation handling: apply fixups, skip rules, dynamic-base
// adjustment, linker init, relocation type names, base-reloc counting, debug fixup record builders. Status: i386.md.
// Compiled with /EHsc (COM smart pointers).
#include "link.h"

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#pragma warning(disable: 4201)

struct SEC; struct GRP; struct CON; struct MOD; struct EXTERNAL; struct ST; struct LONG_BRANCH_REGION;
class IMAGE; class TOCMgr; class JmpTblMgr; class PdataMgr;
struct ICOFFSymRO; struct ICOFFSymRW; struct ICOFFSymTabRO; struct ICOFFSymTabRW;

// ---- COM interfaces of the COFF symbol tables (vtable slots confirmed by the calls: Release is +8) ----
struct ICOFFName {                          // what a symbol's name object offers
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall GetName(const char** psz, unsigned long* pcch) = 0;     // +0x0c [C 0x4520f4]
};
struct ICOFFSymRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;                      // +0x00
    virtual unsigned long __stdcall AddRef(void) = 0;                               // +0x04
    virtual unsigned long __stdcall Release(void) = 0;                              // +0x08
    virtual long __stdcall v3(void) = 0;                                            // +0x0c
    virtual long __stdcall GetSection(int* pisec) = 0;                              // +0x10 [C 0x452081] -1: absolute
    virtual long __stdcall v5(void) = 0;                                            // +0x14
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;                  // +0x18 [C 0x45209a]
    virtual long __stdcall v7(void) = 0;                                            // +0x1c
    virtual long __stdcall GetNameObj(ICOFFName** pp) = 0;                          // +0x20 [C 0x4520d6]
    virtual long __stdcall v9(void) = 0;                                            // +0x24
    virtual long __stdcall GetType(unsigned long* pul) = 0;                         // +0x28 [C 0x450751]
    virtual long __stdcall GetValue(unsigned long* pul) = 0;                        // +0x2c [C 0x45224a]
};
struct ICOFFSymRW : ICOFFSymRO { };
struct ICOFFSymTabRO {
    virtual long __stdcall QueryInterface(void*, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
    virtual long __stdcall v3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRO** ppsym) = 0;   // +0x10 [C 0x45207e]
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

// ---- link.exe records (only the fields this module touches; offsets from the disassembly) ----
struct SEC {
    union {
        char _size[0x30];
        AT(0x04, SEC*, psecNext)
        AT(0x10, short, isec)
        AT(0x14, unsigned long, rva)
        AT(0x20, unsigned long, cbVirt)
        AT(0x2c, unsigned long, flags)          // 0x8000: IMAGE_SCN_GPREL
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
        AT(0x08, unsigned long, cb)
        AT(0x0c, unsigned long, ibFile)         // (during relocation counting: the long-branch count)
        AT(0x10, MOD*, pmod)
        AT(0x14, GRP*, pgrp)
        AT(0x1c, unsigned long, cbPad)          // free space after the contribution
        AT(0x35, unsigned char, bFlags35)       // bit 1: has misaligned DIR32/DIR64 relocations
        AT(0x38, unsigned long, cLbrStatic)
    };
    void __cdecl Error(unsigned int msg, ...) const;        // 0x429250
    void __cdecl Fatal(unsigned int msg, ...) const;        // 0x4292b0
    void __cdecl Warning(unsigned int msg, ...) const;      // 0x429300
    MOD* PmodOrig(void) const;                              // 0x480f60
};
struct MOD {
    union {
        char _size[0xc4];
        AT(0x54, (Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >), mapTk)    // token map [C 0x45158c]
    };
};
struct EXTERNAL {
    union {
        char _size[0x30];
        AT(0x08, unsigned long, ibValue)        // gp value
        AT(0x0c, long, isec)                    // -1: undefined
        AT(0x1c, unsigned long, rva)
    };
};
struct ST { EXTERNAL* SearchExternSz(const char* sz); EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long ul); };
class JmpTblMgr { public: CON* PconNearestJmpTbl(unsigned long rva); };
class PdataMgr { public: void SaveDebugFixup(unsigned short, unsigned short, unsigned long, unsigned long); };
class IMAGE {
public:
    union {
        char _size[0x3d0];
        AT(0x042, unsigned short, cSec)
        AT(0x052, unsigned short, wCharacteristics)     // 0x20: large address aware
        AT(0x06c, unsigned long, ulBaseLo)
        AT(0x070, unsigned long, ulBaseHi)
        AT(0x03c, unsigned long, ulBase)                // 32-bit image base
        AT(0x074, unsigned long, cbSecAlign)
        AT(0x078, unsigned long, cbFileAlign)
        AT(0x098, unsigned short, wSubsystem)           // 0xd: EFI ROM
        AT(0x09c, unsigned long, cbStackReserveLo)
        AT(0x0a0, unsigned long, cbStackReserveHi)
        AT(0x0a4, unsigned long, cbStackCommitLo)
        AT(0x0a8, unsigned long, cbStackCommitHi)
        AT(0x0ac, unsigned long, cbHeapReserveLo)
        AT(0x0b0, unsigned long, cbHeapReserveHi)
        AT(0x0b4, unsigned long, cbHeapCommitLo)
        AT(0x0b8, unsigned long, cbHeapCommitHi)
        AT(0x150, bool, fXboxFlag)
        AT(0x152, bool, fFixed)                         // no base relocations
        AT(0x161, bool, fIcf)
        AT(0x162, bool, fOptRef)
        AT(0x164, bool, fLbrOpt)
        AT(0x174, int, clrType)
        AT(0x188, unsigned long, dwDbgFlags)            // bit 0: build trampoline symbols, bit 1: save fixups
        AT(0x194, int, fHeapSize)                       // 0: default, 2: reserve given
        AT(0x198, int, fStackSize)
        AT(0x200, unsigned long, dwOpt)
        AT(0x234, SEC*, psecFirst)
        AT(0x250, ST*, pst)
        AT(0x34c, PdataMgr*, ppdata)
        AT(0x350, TOCMgr*, ptoc)
        AT(0x354, JmpTblMgr*, pjmptbl)
        AT(0x37c, MOD*, pmodLinker)
        AT(0x390, CON*, pconLink)                       // the ".srdata" contribution holding the IA-64 link table
        AT(0x3c1, bool, fIa64)
        AT(0x3c4, bool, fClrIl)
        AT(0x3c5, bool, fClrPure)
    };
    void CalcShortSection(void);                                // 0x4524a0
    SEC* PsecFindIsec(int isec);                                // 0x4275a0
    CON* PconNew(MOD* pmod, MOD* pmodLinker, const char* szSec, unsigned long flags, unsigned long cb);   // 0x426d70
    bool FBuildGraph(void) const;                               // 0x412360
};

struct DUMPSTATE { unsigned __int64 ullImageBase; };
enum TOOL_TYPE { TOOL_5 = 5 };

// globals owned by other modules
extern int FileWriteHandle;                         // 0x4a6238
extern enum TOOL_TYPE Tool;                         // 0x4a5e94
extern struct SEC* psecException;                   // 0x4a5eec
extern struct SEC* psecDebug;                       // 0x4a5eec/0x4a5ee8
extern struct EXTERNAL* pextGp;                     // 0x4a5a70
extern unsigned long UndefinedSymbols;              // 0x4a5f04
extern struct LONG_BRANCH_REGION* plbrHead;         // 0x4a5ea4
extern void* bvGprel;                               // 0x4a59ec
extern void* bvLBrStaticTarget;                     // 0x4a59f8
extern void* bvLBrTarget;                           // 0x4a59fc
extern unsigned long cdwLBrBVLen;                   // 0x4a5a00
extern bool fImageMappedAsFile;                     // 0x4a5a6d
extern bool g_fVerbose;                             // 0x4a620f
extern bool (__stdcall* FSkipRelocation)(struct CON*, unsigned short, bool);                          // 0x4a623c
extern unsigned long (__stdcall* pfnCbAdjustForDynamicBase)(unsigned long, unsigned long, struct _IMAGE_RELOCATION*, unsigned long);   // 0x4a6240
extern void (__stdcall* ApplyFixups)(struct CON*, struct _IMAGE_RELOCATION*, unsigned long, unsigned char*, class COMRefPtr<struct ICOFFSymTabRW>&, class IMAGE*, unsigned long, unsigned long const*);   // 0x4a6244

// prototypes of other modules' functions this one calls (mangled names are in ia64.md)
void __stdcall SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long rvaFix, unsigned long rvaTarget);   // 0x46b600
void __stdcall StoreBaseRelocation(unsigned short wType, unsigned long rva, int swExtra, unsigned long ulExtra, bool f);    // 0x412400
void __stdcall CountFixupError(IMAGE* pimage);                                                                      // 0x475630
bool __stdcall FValid32BitTarget(unsigned __int64 va);                                                               // 0x475750
unsigned short __stdcall WExtraFromScType(unsigned char sc, unsigned short w);                                       // 0x46b550
const char* __stdcall SzNameFromISec(IMAGE* pimage, int isec);                                                       // 0x48abe0
const char* __stdcall SzSymbol(CON* pcon, const COMRefPtr<ICOFFSymRW>& psym);                                        // 0x480e70
void __stdcall MarkExtern_FuncFixup(const char* sz, IMAGE* pimage, CON* pcon);                                       // 0x45cfc0
bool __stdcall FWarningAsError(unsigned int);                                                                        // 0x44d580
unsigned int __stdcall TkFromCoffSym(CON* pcon, ICOFFSymRO* psym);                                                   // 0x4944f0 (template TkFromCoffSym<CON,ICOFFSymRO>)
MOD* __stdcall PmodOrig(ICOFFSymRO* psym, ICOFFSymRO* psym2);                                                        // 0x480f60
unsigned long __stdcall RvaAlign(unsigned long rva, unsigned long flags);                                            // 0x492ce0
bool __stdcall bv_setAndReadBit(void* bv, unsigned int i);                                                           // 0x4932e0
void __stdcall CollectLongBranchRecord(CON* pcon, unsigned char bClass, _IMAGE_RELOCATION* prel, int isec, const char* sz, unsigned long ulValue);   // 0x45e470
void __stdcall ProcessRelocForTCE(CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, _IMAGE_RELOCATION* prel);            // 0x4973a0
void __stdcall InitNodePcon(IMAGE* pimage, CON* pcon, const char* sz, bool f);                                       // 0x497100
unsigned long __stdcall MappedWrite(FI* pfi, const void* pv, unsigned long cb);                                      // 0x415550
unsigned long __stdcall BufferedWrite(FI* pfi, const void* pv, unsigned long cb);                                    // 0x414db0
unsigned long __stdcall MappedRead(FI* pfi, void* pv, unsigned long cb);                                             // 0x4154d0
unsigned long __stdcall BufferedRead(FI* pfi, void* pv, unsigned long cb);                                           // 0x414d00
bool __stdcall FPrintSymbolName(const DUMPSTATE* pds, const unsigned short* szPrefix, unsigned long rva);            // 0x43e8e0
bool __stdcall FIsSymbolName(const DUMPSTATE* pds, unsigned long rva, const char* sz);                               // 0x43ea30


struct FIXUP {                      // 0x18 bytes: one fixup record for the debug-info fixup stream
    unsigned long dwType;           // 0 DIR32/REL32, 1 DIR32NB, 2 SECREL
    unsigned long rva;
    unsigned long isymOrAddend;
    unsigned long dwReserved;       // (not written by the original)
    unsigned __int64 ullValue;
};
struct XFIXUP {                     // 0x0c bytes: a saved fixup read back from the incremental database
    unsigned short wType;
    unsigned long rva;
    unsigned long dwAddend;
};
struct WSZSYM {
    wchar_t* p;
    WSZSYM(CON* pcon, const COMRefPtr<ICOFFSymRW>& psym) { p = WszDupUtf8(SzSymbol(pcon, psym)); }
    ~WSZSYM() { HeapFree(Heap::hheap, 0, p); }
};

// 0x0044eae0 regs: ebx=pcon (wType, f on the stack, ret 12)
// Which relocation types the x86 linker leaves out of the "relocations to skip" decision
// @ 0x0044eae0
bool __stdcall FX86SkipRelocation(CON* pcon, unsigned short wType, bool f)
{
    switch (wType) {
    case 0:                         // ABSOLUTE
        return true;
    case 6:                         // DIR32
    case 7:                         // DIR32NB
    case 10:                        // SECTION
    case 0xb:                       // SECREL
    case 0xc:                       // TOKEN
    case 0xd:                       // SECREL7
    case 0x14:                      // REL32
        return false;
    }
    pcon->Fatal(0x4a6, (unsigned int)wType);
    return false;
}

// Apply the x86 relocations of one contribution to its raw data (prel/crel; pbRaw's first byte is file offset ibRaw;
// rgrvaExtern: incremental, per symbol the RVA of its jump-table thunk).
// @ 0x0044eb40
void __stdcall ApplyX86Fixups(CON* pcon, _IMAGE_RELOCATION* prel, unsigned long crel, unsigned char* pbRaw,
                              COMRefPtr<ICOFFSymTabRW>& psymtab, IMAGE* pimage, unsigned long ibRaw,
                              const unsigned long* rgrvaExtern)
{
    bool fFixed = pimage->fFixed;
    bool fInDebug = pcon->pgrp->psec == psecDebug;
    bool fSaveFixups = (pimage->dwDbgFlags & 2) != 0 && !fInDebug;
    unsigned long rvaCon = pcon->rva;

    for (; crel != 0; ++prel, --crel) {
        unsigned short wType = prel->Type;
        if (wType == 0)
            continue;
        switch (wType) {
        case 6: case 7: case 10: case 0xb: case 0xc: case 0xd: case 0x14:
            break;
        default:
            pcon->Fatal(0x4a6, (unsigned int)wType);
        }

        unsigned long ibFix = prel->VirtualAddress - ibRaw;
        unsigned long rvaFix = ibFix + rvaCon;
        unsigned long isymTarget = prel->SymbolTableIndex;
        COMRefPtr<ICOFFSymRW> psym;
        int isecSym;
        unsigned char bClass;
        unsigned long rvaTarget;
        if (psymtab->GetSymbol(isymTarget, &psym) < 0 || psym->GetSection(&isecSym) < 0 ||
            psym->GetStorageClass(&bClass) < 0 || psym->GetValue(&rvaTarget) < 0)
            pcon->Fatal(0x4d3);

        if (fINCR && !fInDebug && rgrvaExtern[isymTarget] != 0 && (bClass == 2 || bClass == 0x69)) {
            // an external reached through the incremental jump table
            unsigned long rvaExt = rgrvaExtern[isymTarget];
            if (*(unsigned long*)(pbRaw + ibFix) == 0)
                rvaTarget = rvaExt + pimage->pjmptbl->PconNearestJmpTbl(rvaFix)->rva;
            else
                MarkExtern_FuncFixup(SzSymbol(pcon, psym), pimage, pcon);
        }
        bool fAbs = isecSym == -1;
        unsigned long vaTarget;
        if (!fAbs)
            vaTarget = pimage->ulBase + rvaTarget;
        else
            vaTarget = rvaTarget;
        if (fSaveFixups && !fAbs) {
            unsigned long scType;
            if (psym->GetType(&scType) < 0)
                pcon->Fatal(0x4d3);
            unsigned short wExtra = WExtraFromScType((unsigned char)scType, (unsigned short)bClass);
            SaveDebugFixup(wType, wExtra, rvaFix, rvaTarget);
        }

        unsigned char* pb = pbRaw + ibFix;
        switch (wType) {
        case 6:                                         // DIR32
            if (fInDebug) {
                if (!fAbs) {
                    SEC* psec = pimage->PsecFindIsec(isecSym);
                    if (psec != NULL) {
                        rvaTarget -= psec->rva;
                        *(short*)(pb + 4) += psec->isec;
                    }
                } else {
                    *(short*)(pb + 4) += pimage->cSec + 1;
                }
                *(unsigned long*)pb += rvaTarget;
                break;
            }
            *(unsigned long*)pb += vaTarget;
            if (!fAbs && !fFixed)
                StoreBaseRelocation(3, rvaFix, 0, isecSym, false);
            break;
        case 7:                                         // DIR32NB
            if (fAbs) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"DIR32NB");
                CountFixupError(pimage);
            }
            *(unsigned long*)pb += rvaTarget;
            break;
        case 10:                                        // SECTION
            if ((int)isecSym > 0)
                *(short*)pb += (short)isecSym;
            else if (fAbs)
                *(short*)pb += pimage->cSec + 1;
            break;
        case 0xb:                                       // SECREL
            if (!fAbs) {
                SEC* psec = pimage->PsecFindIsec(isecSym);
                if (psec != NULL)
                    rvaTarget -= psec->rva;
            } else if (!fInDebug) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"SECREL");
                CountFixupError(pimage);
            }
            *(unsigned long*)pb += rvaTarget;
            break;
        case 0xc: {                                     // TOKEN
            unsigned int tk = TkFromCoffSym(pcon, psym.p);
            MOD* pmodOrig = pcon->PmodOrig();
            unsigned int tkNew;
            if (!pmodOrig->mapTk.map(tk, &tkNew))
                pcon->Fatal(1000);
            *(unsigned int*)pb = tkNew;
            break;
        }
        case 0xd:                                       // SECREL7
            if (!fAbs) {
                SEC* psec = pimage->PsecFindIsec(isecSym);
                if (psec != NULL)
                    rvaTarget -= psec->rva;
            } else if (!fInDebug) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"SECREL7");
                CountFixupError(pimage);
            }
            rvaTarget += (char)*pb;
            if (rvaTarget > 0x7f) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7de, wsz.p);
                CountFixupError(pimage);
            }
            *pb = (unsigned char)rvaTarget;
            break;
        case 0x14:                                      // REL32
            if (!fAbs && !fFixed) {
                WSZSYM wsz(pcon, psym);
                pcon->Error(0x7e0, wsz.p, L"REL32");
                CountFixupError(pimage);
            }
            *(unsigned long*)pb += rvaTarget - rvaFix - 4;
            break;
        }
    }
}

// 0x0044f170 Chooses the offset (modulo cbAlign) inside a 0x40-byte window that holds the fewest DIR32 relocations
// @ 0x0044f170
unsigned long __stdcall CbX86AdjustForDynamicBase(unsigned long rvaBase, unsigned long cbAlign,
                                                  _IMAGE_RELOCATION* prel, unsigned long crel)
{
    unsigned long rgc[0x44];
    memset(rgc, 0, sizeof(rgc));
    for (; crel != 0; crel--, prel++) {
        if (prel->Type == 6 && rvaBase < prel->VirtualAddress + 0x44) {
            unsigned long off = (prel->VirtualAddress - rvaBase + 0x44) & 0xfff;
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
    unsigned long cMin = 0xffffffff;
    for (unsigned long i = 0; i < 0x41; i += cbAlign) {
        if (rgc[i] <= cMin) {
            cbBest = 0x40 - i;
            cMin = rgc[i];
        }
    }
    return cbBest;
}

// 0x0044f240 regs: esi=pimage (pfImageMapped on the stack)
// Sets the section alignment default for the subsystem and installs the x86 callbacks
// @ 0x0044f240
void __stdcall X86LinkerInit(IMAGE* pimage, bool* pfX86)
{
    if (pimage->wSubsystem == 0xd) {                    // EFI ROM
        pimage->cbSecAlign = 0x40;
    } else if (pimage->wSubsystem == 0xe && !pimage->fXboxFlag) {   // XBOX
        if (pimage->dwOpt & 1)
            Warning(NULL, 0xfeb, "ALIGN", "SUBSYSTEM:XBOX");
        pimage->cbSecAlign = 0x20;
    } else if (!(pimage->dwOpt & 1)) {
        pimage->cbSecAlign = 0x1000;
    }
    *pfX86 = true;
    ApplyFixups = ApplyX86Fixups;
    pfnCbAdjustForDynamicBase = CbX86AdjustForDynamicBase;
    FSkipRelocation = FX86SkipRelocation;
    if (pimage->wSubsystem != 0xd && pimage->cbSecAlign < 0x1000) {
        fImageMappedAsFile = true;
        pimage->cbFileAlign = pimage->cbSecAlign;
    }
}

// 0x0044f2f0 The name of an i386 relocation type, its size in bytes and whether it is a real one
// @ 0x0044f2f0
const unsigned short* __stdcall SzX86RelocationType(unsigned short wType, unsigned short* pcb, bool* pfReal)
{
    switch (wType) {
    case 0:
        *pcb = 0;
        *pfReal = false;
        return L"ABS";
    case 1:
        *pcb = 2;
        *pfReal = true;
        return L"DIR16";
    case 2:
        *pcb = 2;
        *pfReal = true;
        return L"REL16";
    case 6:
        *pcb = 4;
        *pfReal = true;
        return L"DIR32";
    case 7:
        *pcb = 4;
        *pfReal = true;
        return L"DIR32NB";
    case 9:
        *pcb = 2;
        *pfReal = true;
        return L"SEG12";
    case 10:
        *pcb = 2;
        *pfReal = true;
        return L"SECTION";
    case 0xb:
        *pcb = 4;
        *pfReal = true;
        return L"SECREL";
    case 0xc:
        *pcb = 4;
        *pfReal = true;
        return L"TOKEN";
    case 0xd:
        *pcb = 1;
        *pfReal = true;
        return L"SECREL7";
    case 0x14:
        *pcb = 4;
        *pfReal = true;
        return L"REL32";
    }
    *pcb = 0;
    *pfReal = false;
    return NULL;
}

// 0x0044f4c0 regs: ecx=pcon edx=prel; counts the DIR32 relocations of a contribution (and notes whether any
// is not 4-byte aligned in the image) and feeds the others to the TCE graph
// @ 0x0044f4c0
unsigned long __stdcall CX86BaseRelocs(IMAGE* pimage, CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab,
                                       unsigned long ibRaw, _IMAGE_RELOCATION* prel, unsigned long crel,
                                       unsigned long ulUnused)
{
    bool fMisaligned = false;
    unsigned long cDir32 = 0;
    unsigned long cbAlign;
    if (!(pcon->flags & 8))
        cbAlign = RvaAlign(pcon->flags, 0);
    else
        cbAlign = 1;
    for (; crel != 0; crel--, prel++) {
        unsigned short wType = prel->Type;
        if (wType == 0)
            continue;
        switch (wType) {
        case 6: case 7: case 10: case 0xb: case 0xc: case 0xd: case 0x14:
            break;
        default:
            pcon->Fatal(0x4a6, (unsigned int)wType);
        }
        COMRefPtr<ICOFFSymRO> psym;
        unsigned char bClass;
        if (psymtab->GetSymbol(prel->SymbolTableIndex, &psym) < 0 || psym->GetStorageClass(&bClass) < 0)
            pcon->Fatal(0x4d3);
        if (bClass == 0xe) {
            COMRefPtr<ICOFFName> pname;
            const char* sz;
            unsigned long cch;
            if (psym->GetNameObj(&pname) < 0 || pname->GetName(&sz, &cch) < 0)
                pcon->Fatal(0x4d3);
            wchar_t* wsz = WszDupUtf8(sz);
            pcon->Fatal(0x4a2, wsz);
        }
        if (pimage->FBuildGraph())
            ProcessRelocForTCE(pcon, psymtab, prel);
        if (wType == 6) {
            cDir32++;
            if (cbAlign < 4 || ((prel->VirtualAddress - ibRaw) & 3) != 0)
                fMisaligned = true;
        }
    }
    pcon->bFlags35 ^= ((fMisaligned << 1) ^ pcon->bFlags35) & 2;
    return cDir32;
}

// 0x0044f6a0 How many fixup records ConvertRgimgreloc needs (0 if a type is unexpected)
// @ 0x0044f6a0
unsigned int __stdcall CfixupX86FromRgimgreloc(const _IMAGE_RELOCATION* prel, unsigned int crel)
{
    const _IMAGE_RELOCATION* prelMax = prel + crel;
    unsigned int cfixup = 0;
    for (; prel < prelMax; prel++) {
        switch (prel->Type) {
        case 0: case 1: case 2: case 9: case 10: case 0xc: case 0xd:
            break;
        default:
            return 0;
        case 6: case 7: case 0xb: case 0x14:
            cfixup++;
        }
    }
    return cfixup;
}

// 0x0044f710
// @ 0x0044f710
void __stdcall X86BuildRgfixupFromRgimgreloc(const _IMAGE_RELOCATION* prel, unsigned int crel,
                                             const unsigned char* pbRaw, FIXUP* pfixup)
{
    const _IMAGE_RELOCATION* prelMax = prel + crel;
    for (; prel < prelMax; prel++) {
        unsigned long isym = prel->SymbolTableIndex;
        unsigned long ib = prel->VirtualAddress;
        unsigned long dwType;
        switch (prel->Type) {
        case 6: case 0x14:
            dwType = 0;
            break;
        case 7:
            dwType = 1;
            break;
        case 0xb:
            dwType = 2;
            break;
        default:
            continue;
        }
        unsigned long dwValue = *(const unsigned long*)(pbRaw + ib);
        pfixup->dwType = dwType;
        pfixup->rva = ib;
        pfixup->isymOrAddend = isym;
        pfixup->ullValue = dwValue;
        pfixup++;
    }
}

// 0x0044f7d0 How many of the saved fixups in [rvaLo, rvaHi) are DIR32 or DIR32NB (0 if a type is unexpected)
// @ 0x0044f7d0
unsigned int __stdcall CfixupX86FromRgxfixup(const XFIXUP* pxfixup, unsigned int cxfixup, unsigned long rvaLo,
                                             unsigned long rvaHi)
{
    const XFIXUP* pxfixupMax = pxfixup + cxfixup;
    unsigned int cfixup = 0;
    for (; pxfixup < pxfixupMax; pxfixup++) {
        switch (pxfixup->wType) {
        case 0: case 1: case 2: case 9: case 10: case 0xb: case 0xc: case 0xd: case 0x14:
            continue;
        default:
            return 0;
        case 6: case 7:
            break;
        }
        if (rvaLo <= pxfixup->rva && pxfixup->rva < rvaHi)
            cfixup++;
    }
    return cfixup;
}

// 0x0044f850 Builds the fixup records of the saved fixups that fall in [rvaLo, rvaHi): the value is the bytes at the
// fixup minus the target (DIR32: the image base plus the addend)
// @ 0x0044f850
void __stdcall X86BuildRgfixupFromRgxfixup(unsigned __int64 ullBase, unsigned __int64 ullUnused,
                                           const XFIXUP* pxfixup, unsigned int cxfixup, unsigned long rvaLo,
                                           unsigned long rvaHi, const unsigned char* pbRaw, FIXUP* pfixup)
{
    const XFIXUP* pxfixupMax = pxfixup + cxfixup;
    unsigned long dwZero = 0;
    for (; pxfixup < pxfixupMax; pxfixup++) {
        unsigned long rva = pxfixup->rva;
        unsigned long dwAddend = pxfixup->dwAddend;
        bool fOut = rva < rvaLo || rvaHi <= rva;
        const unsigned long* pdw = fOut ? &dwZero : (const unsigned long*)(pbRaw + (rva - rvaLo));
        unsigned long dwType;
        unsigned __int64 ullValue;
        if (pxfixup->wType == 6) {
            ullValue = (unsigned __int64)*pdw - (ullBase + dwAddend);
            dwType = 0;
        } else if (pxfixup->wType == 7) {
            ullValue = (unsigned __int64)*pdw - dwAddend;
            dwType = 1;
        } else {
            continue;
        }
        if (!fOut) {
            pfixup->dwType = dwType;
            pfixup->rva = rva;
            pfixup->isymOrAddend = dwAddend;
            pfixup->ullValue = ullValue;
            pfixup++;
        }
    }
}
