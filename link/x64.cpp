// x64.obj (link.exe 0x49a6b0-0x49c1b3): the x64 (AMD64) back end: applying relocations to a contribution, the
// dynamic-base padding computation, the relocation names, the fixup-array conversions, and the /DUMP of an x64
// UNWIND_INFO. First draft: status in x64.md.
#include "link.h"

#pragma warning(disable: 4311 4312 4244 4355 4018 4146 4090 4102 4700 4533)

/* local declarations: to merge into the shared headers */
// ---------------------------------------------------------------------------------------------------------
// LTCG_ROOTS as src/c1/c1.h: lets the generated forwarders call private/protected members
// ---------------------------------------------------------------------------------------------------------
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

struct CON;
struct MOD;
struct SEC;
struct GRP;
struct FIXUP;
struct XFIXUP;
struct DUMPSTATE;
class IMAGE;
class JmpTblMgr;
class PdataMgr;

// ---- COM-style plumbing (objfile.obj / coffwriter.obj own the implementations) -------------------------
struct IUnk {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
};
struct ICOFFSymRO : IUnk {                      // one symbol
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall GetIsec(unsigned long* pdw) = 0;                             // 4  0x10
    virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;                      // 6  0x18
    virtual long __stdcall GetFileName(void** pp) = 0;                                  // 7  0x1c
    virtual long __stdcall GetName(void** pp) = 0;                                      // 8  0x20 (C_FILE and C_LABEL names)
    virtual long __stdcall vf9(void) = 0;
    virtual long __stdcall GetType(unsigned short* pw) = 0;                             // 10 0x28
    virtual long __stdcall GetValue(unsigned long* pdw) = 0;                            // 11 0x2c
};
struct ICOFFAuxSym : IUnk {                     // the PAIR's symbol is fetched through this interface type
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall GetIsec(unsigned long* pdw) = 0;                             // 4  0x10
    virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall GetStorageClass(unsigned char* pb) = 0;                      // 6  0x18
    virtual long __stdcall vf7(void) = 0;
    virtual long __stdcall vf8(void) = 0;
    virtual long __stdcall vf9(void) = 0;
    virtual long __stdcall GetType(unsigned short* pw) = 0;                             // 10 0x28
    virtual long __stdcall GetValue(unsigned long* pdw) = 0;                            // 11 0x2c
};
struct ICOFFSymRW : IUnk { };
struct ICOFFSymTabRO : IUnk {
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRO** pp) = 0;          // 4  0x10
};
struct ICOFFSymTabRW : IUnk {
    virtual long __stdcall vf3(void) = 0;
    virtual long __stdcall GetSymbol(unsigned long isym, ICOFFSymRO** pp) = 0;          // 4  0x10
};
template <class T> class COMRefPtr {            // smart pointer: operator& releases what it held and hands out the slot
public:
    T* p;
    COMRefPtr() : p(NULL) { }
    ~COMRefPtr() { if (p) p->Release(); }
    T** operator&();
    T* operator->() const { return p; }
};

template<class T> class HashClassCRC { };
template<class K, class V, class H> class Map {
public:
    int map(K k, V* pv) const;
};
struct CMapToken {                              // MOD+0x50: the token map of a module
    void* pvtbl;                                // 0x00
    Map<unsigned int, unsigned int, HashClassCRC<unsigned int> > mapTk;     // 0x04
};

// ---- linker records, by offset (only what this module touches) ----------------------------------------
struct SEC {                    // an output section
    unsigned char pad00[0x10];
    short isec;                 // 0x10
    unsigned char pad12[2];
    unsigned long rva;          // 0x14
};
struct GRP {                    // a group of contributions
    unsigned char pad00[8];
    SEC* psec;                  // 0x08
};
struct MOD {
    unsigned char pad00[0x50];
    CMapToken* pmaptoken;       // 0x50
};
struct CON {
    unsigned long rva;          // 0x00
    unsigned long flags;        // 0x04 bit 3: no alignment
    unsigned long cb;           // 0x08
    unsigned long ibFile;       // 0x0c
    MOD* pmod;                  // 0x10
    GRP* pgrp;                  // 0x14
    unsigned char pad18[0x35 - 0x18];
    unsigned char bFlags35;     // 0x35 bit 1: has misaligned ADDR32/ADDR64 relocations
    unsigned char pad36[0x40 - 0x36];
    __declspec(noreturn) void __cdecl Fatal(unsigned int msg, ...) const;           // 0x4292b0
    void __cdecl Error(unsigned int msg, ...) const;                                // 0x429250
};
class IMAGE {
public:
    unsigned char pad00[0x42];
    unsigned short cSections;   // 0x42
    unsigned char pad44[0x52 - 0x44];
    unsigned short wCharacteristics;    // 0x52 bit 5: large address aware; bit 13: DLL
    unsigned char pad54[0x6c - 0x54];
    unsigned __int64 ulImageBase;       // 0x6c
    unsigned long ulSectionAlign;       // 0x74
    unsigned long ulFileAlign;          // 0x78
    unsigned char pad7c[0x152 - 0x7c];
    bool fFixed;                // 0x152 no base relocations
    unsigned char pad153[0x188 - 0x153];
    unsigned long flags188;     // 0x188 bit 1: debug fixups
    unsigned char pad18c[0x200 - 0x18c];
    unsigned long flags200;     // 0x200
    unsigned char pad204[0x34c - 0x204];
    PdataMgr* ppdatamgr;        // 0x34c
    unsigned char pad350[4];
    unsigned long ibJmpTbl;     // 0x354 argument of PconNearestJmpTbl
    unsigned char pad358[0x3c1 - 0x358];
    bool fPtrSize;              // 0x3c1
    SEC* PsecFindIsec(int isec);                // 0x4275a0
    bool FBuildGraph(void) const;               // 0x412360
};
class JmpTblMgr {               // the incremental jump tables; the manager is the start of the IMAGE
public:
    CON* PconNearestJmpTbl(unsigned long ib);   // 0x459730
};
class PdataMgr {                // the .pdata manager
public:
    void SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long ibFixup, unsigned long ulValue);    // 0x487a10
};
struct FIXUP {                  // 0x18 bytes (ICF/PDB fixup list entry)
    unsigned long type;         // 0x00 0: 32-bit, 1: rva, 2: section-relative, 4: 64-bit
    unsigned long ibFixup;      // 0x04
    unsigned long isym;         // 0x08 (the symbol index; the addend for the xfixup form)
    unsigned long dw0c;         // 0x0c never set
    unsigned long ulLo;         // 0x10 value
    unsigned long ulHi;         // 0x14
};
struct XFIXUP {                 // 0x0c bytes (an IMAGE_RELOCATION re-expressed with an addend)
    unsigned short wType;       // 0x00
    unsigned short pad;
    unsigned long ibFixup;      // 0x04
    unsigned long ulAddend;     // 0x08
};

// ---- other modules' functions this one calls ------------------------------------------------------------
void __stdcall CountFixupError(IMAGE* pimage);                                      // 0x475630 lnkp2.obj
const char* __stdcall SzSymbol(CON* pcon, const COMRefPtr<ICOFFSymRW>& psym);       // 0x480e70 objfile.obj
void __stdcall MarkExtern_FuncFixup(const char* sz, IMAGE* pimage, CON* pcon);      // 0x45cfc0 incr.obj
unsigned short __stdcall WExtraFromScType(unsigned char sc, unsigned short wType);  // 0x46b550 link.obj
void __stdcall SaveDebugFixup(unsigned short wType, unsigned short wExtra, unsigned long ibFixup, unsigned long ulValue);   // 0x46b600
void __stdcall StoreBaseRelocation(unsigned short wType, unsigned long rva, int swExtra, unsigned long ulExtra, bool f);    // 0x412400 am.obj
bool __stdcall FValid32BitTarget(unsigned __int64 va);                              // 0x475750 lnkp2.obj
template <class T, class S> unsigned int __stdcall TkFromCoffSym(T* p, S* psym);    // 0x4944f0 shared.obj
MOD* __stdcall PmodOrig(ICOFFSymRO* psym, MOD* pmodDefault);                        // 0x480f60 objfile.obj
unsigned long __stdcall RvaAlign(unsigned long rva, unsigned long flags);           // 0x492ce0 shared.obj
void __stdcall ProcessRelocForTCE(CON* pcon, COMRefPtr<ICOFFSymTabRO>& pst, _IMAGE_RELOCATION* prel);   // 0x4973a0 tce.obj
bool __stdcall FIsSymbolName(const DUMPSTATE* pds, unsigned long rva, const char* sz);                  // 0x43ea30 dump.obj
bool __stdcall FPrintSymbolName(const DUMPSTATE* pds, const wchar_t* szSep, unsigned long rva);        // 0x43e8e0 dump.obj
void __stdcall FileRead(int fd, void* pv, unsigned int cb);                         // 0x4214b0 cimplib.obj
long FileSeek(int fd, long ib, int origin);                                         // 0x4122d0 am.obj

extern SEC* psecException;                                                          // 0x4a5eec
extern SEC* psecDebug;                                                              // 0x4a5eec/0x4a5ee8
extern bool fImageMappedAsFile;                                                     // 0x4a5a6d
extern bool (__stdcall* FSkipRelocation)(CON*, unsigned short, bool);               // 0x4a623c
extern unsigned long (__stdcall* pfnCbAdjustForDynamicBase)(unsigned long, unsigned long, _IMAGE_RELOCATION*, unsigned long);   // 0x4a6240
extern void (__stdcall* ApplyFixups)(CON*, _IMAGE_RELOCATION*, unsigned long, unsigned char*, COMRefPtr<ICOFFSymTabRW>&, IMAGE*, unsigned long, const unsigned long*);   // 0x4a6244

static const wchar_t* const rgszReg[16] = {         // 0x4017f0: the integer register names, in unwind-code order
    L"rax", L"rcx", L"rdx", L"rbx", L"rsp", L"rbp", L"rsi", L"rdi",
    L"r8", L"r9", L"r10", L"r11", L"r12", L"r13", L"r14", L"r15"
};
static const wchar_t* const rgszXmm[16] = {         // 0x401830
    L"xmm0", L"xmm1", L"xmm2", L"xmm3", L"xmm4", L"xmm5", L"xmm6", L"xmm7",
    L"xmm8", L"xmm9", L"xmm10", L"xmm11", L"xmm12", L"xmm13", L"xmm14", L"xmm15"
};

// @ 0x0049a6b0 regs: esi=pcon edi=wType
bool __stdcall FX64SkipRelocation(CON* pcon, unsigned short wType, bool fIncr)
{
    if (wType > 0x10)
        pcon->Fatal(0x4a6);
    switch (wType) {
    case 0:
        return true;
    default:
        return false;
    case 0xf:
        if (fIncr)
            pcon->Fatal(0x4a3);
        return true;
    }
}

// @ 0x0049a720 regs: ebx esi (the arguments are all on the stack)
void __stdcall ApplyX64Fixups(CON* pcon, _IMAGE_RELOCATION* prel, unsigned long crel, unsigned char* pb,
                              COMRefPtr<ICOFFSymTabRW>& pst, IMAGE* pimage, unsigned long ibBase, const unsigned long* rgulIat)
{
    bool fFixed = pimage->fFixed;
    bool fNoLargeAddr = !((pimage->wCharacteristics >> 5) & 1);
    SEC* psec = pcon->pgrp->psec;
    bool fDebugSec = psec == psecDebug;
    bool fDebugFixups = ((pimage->flags188 >> 1) & 1) && !fDebugSec;
    bool fPdata = psec == psecException;
    unsigned long ibCon = pcon->rva;

    for (; crel != 0; prel++, crel--) {
        unsigned short wType = prel->Type;
        if (wType == 0)
            continue;
        if (wType == 0xf)
            pcon->Fatal(0x4a3);
        if (wType > 0x10)
            pcon->Fatal(0x4a6);

        unsigned long ib = prel->VirtualAddress - ibBase;
        unsigned long isym = prel->SymbolTableIndex;
        unsigned long ibAbs = ib + ibCon;
        ICOFFSymRO* psym = NULL;
        unsigned long isec;
        unsigned char sc;
        unsigned long ulValue;
        if (FAILED(pst->GetSymbol(isym, &psym)) || FAILED(psym->GetIsec(&isec)) ||
            FAILED(psym->GetStorageClass(&sc)) || FAILED(psym->GetValue(&ulValue)))
            pcon->Fatal(0x4d3);

        if (psecException != NULL && isec != 0 && psecException->isec == (short)isec) {
            pcon->Error(0x7e8);
            CountFixupError(pimage);
        }
        if (fINCR && !fDebugSec && !fPdata && rgulIat[isym] != 0 && (sc == 2 || sc == 'i')) {
            bool fMark = false;
            switch (wType) {
            case 1:
                if (*(long*)(pb + ib) != 0 || *(long*)(pb + ib + 4) != 0)
                    fMark = true;
                break;
            case 2:
            case 3:
                if (*(long*)(pb + ib) != 0)
                    fMark = true;
                break;
            case 4: case 5: case 6: case 7: case 8: case 9: case 0x10:
                break;
            default:
                pcon->Fatal(0x4a6);
            }
            if (fMark) {
                MarkExtern_FuncFixup(SzSymbol(pcon, *(COMRefPtr<ICOFFSymRW>*)&psym), pimage, pcon);
            } else {
                CON* pconJmp = ((JmpTblMgr*)pimage)->PconNearestJmpTbl(pimage->ibJmpTbl);
                ulValue = pconJmp->rva + rgulIat[isym];
            }
        }

        bool fAbs = (isec == (unsigned long)-1);
        unsigned __int64 va = fAbs ? (unsigned __int64)ulValue : (unsigned __int64)ulValue + pimage->ulImageBase;
        if (fDebugFixups && !fAbs) {
            unsigned short wSymType = 0;
            if (FAILED(psym->GetType(&wSymType)))
                pcon->Fatal(0x4d3);
            unsigned short wExtra = WExtraFromScType(sc, wSymType);
            if (!fPdata)
                SaveDebugFixup(wType, wExtra, ibAbs, ulValue);
            else
                pimage->ppdatamgr->SaveDebugFixup(wType, wExtra, ibAbs - ibCon, ulValue);
        }

        switch (wType) {
        case 1:                                         // ADDR64
            *(unsigned __int64*)(pb + ib) += va;
            if (!fAbs && !fFixed)
                StoreBaseRelocation(0xa, ibAbs, 0, isec, false);
            break;
        case 2: {                                       // ADDR32
            unsigned long ulOld = *(unsigned long*)(pb + ib);
            *(unsigned long*)(pb + ib) = (unsigned long)va + ulOld;
            if (!fAbs) {
                if (!fNoLargeAddr && (!fFixed || !FValid32BitTarget(va + (__int64)(long)ulOld))) {
                    wchar_t* wszSym = WszDupUtf8(SzSymbol(pcon, *(COMRefPtr<ICOFFSymRW>*)&psym));
                    pcon->Error(0x7e1, L"ADDR32", wszSym);
                    HeapFree(Heap::hheap, 0, wszSym);
                    CountFixupError(pimage);
                }
                if (!fFixed)
                    StoreBaseRelocation(3, ibAbs, 0, isec, false);
            }
            break;
        }
        case 3:                                         // ADDR32NB
            if (fAbs) {
                wchar_t* wszSym = WszDupUtf8(SzSymbol(pcon, *(COMRefPtr<ICOFFSymRW>*)&psym));
                pcon->Error(0x7e0, wszSym, L"ADDR32NB");
                HeapFree(Heap::hheap, 0, wszSym);
                CountFixupError(pimage);
            }
            *(unsigned long*)(pb + ib) += ulValue;
            break;
        case 4: case 5: case 6: case 7: case 8: case 9: // REL32 .. REL32_5
            if (fAbs && !fFixed) {
                wchar_t* wszSym = WszDupUtf8(SzSymbol(pcon, *(COMRefPtr<ICOFFSymRW>*)&psym));
                pcon->Error(0x7e0, wszSym, L"REL32");
                HeapFree(Heap::hheap, 0, wszSym);
                CountFixupError(pimage);
            }
            *(unsigned long*)(pb + ib) += ulValue + ((-4 - (wType - 4)) - ibAbs);
            break;
        case 10:                                        // SECTION
            if ((long)isec < 1) {
                if (fAbs)
                    *(short*)(pb + ib) += pimage->cSections + 1;
            } else {
                *(short*)(pb + ib) += (short)isec;
            }
            break;
        case 0xb:                                       // SECREL
            if (fAbs) {
                if (!fDebugSec) {
                    wchar_t* wszSym = WszDupUtf8(SzSymbol(pcon, *(COMRefPtr<ICOFFSymRW>*)&psym));
                    pcon->Error(0x7e0, wszSym, L"SECREL");
                    HeapFree(Heap::hheap, 0, wszSym);
                    CountFixupError(pimage);
                }
                *(unsigned long*)(pb + ib) += ulValue;
            } else {
                SEC* psecT = pimage->PsecFindIsec(isec);
                if (psecT != NULL)
                    ulValue -= psecT->rva;
                *(unsigned long*)(pb + ib) += ulValue;
            }
            break;
        case 0xc: {                                     // SECREL7
            if (fAbs) {
                if (!fDebugSec) {
                    wchar_t* wszSym = WszDupUtf8(SzSymbol(pcon, *(COMRefPtr<ICOFFSymRW>*)&psym));
                    pcon->Error(0x7e0, wszSym, L"SECREL7");
                    HeapFree(Heap::hheap, 0, wszSym);
                    CountFixupError(pimage);
                }
            } else {
                SEC* psecT = pimage->PsecFindIsec(isec);
                if (psecT != NULL)
                    ulValue -= psecT->rva;
            }
            ulValue += (char)*(unsigned char*)(pb + ib);
            if (ulValue > 0x7f) {
                wchar_t* wszSym = WszDupUtf8(SzSymbol(pcon, *(COMRefPtr<ICOFFSymRW>*)&psym));
                pcon->Error(0x7de, wszSym);
                HeapFree(Heap::hheap, 0, wszSym);
                CountFixupError(pimage);
            }
            *(unsigned char*)(pb + ib) = (unsigned char)ulValue;
            break;
        }
        case 0xd: {                                     // TOKEN
            unsigned int tk = TkFromCoffSym<CON, ICOFFSymRO>(pcon, psym);
            unsigned int tkNew;
            MOD* pmod = PmodOrig(psym, pcon->pmod);
            if (!pmod->pmaptoken->mapTk.map(tk, &tkNew))
                pcon->Fatal(1000);
            *(unsigned long*)(pb + ib) = tkNew;
            break;
        }
        case 0x10: {                                    // SSPAN32 (followed by its PAIR)
            if (prel[1].Type != 0xf || prel[1].VirtualAddress != prel[0].VirtualAddress)
                pcon->Fatal(0x4a3);
            crel--;
            unsigned long isymPair = prel[1].SymbolTableIndex;
            COMRefPtr<ICOFFAuxSym> psym2;
            unsigned long isec2;
            unsigned char sc2;
            unsigned long ulValue2;
            if (FAILED(pst->GetSymbol(isymPair, (ICOFFSymRO**)&psym2)) || FAILED(psym2->GetIsec(&isec2)) ||
                FAILED(psym2->GetStorageClass(&sc2)) || FAILED(psym2->GetValue(&ulValue2)))
                pcon->Fatal(0x4d3);
            bool fAbs2 = (isec2 == (unsigned long)-1);
            if (fAbs != fAbs2) {
                if (fAbs) {
                    wchar_t* wszSym = WszDupUtf8(SzSymbol(pcon, *(COMRefPtr<ICOFFSymRW>*)&psym));
                    pcon->Error(0x7e0, wszSym, L"SSPAN32");
                    HeapFree(Heap::hheap, 0, wszSym);
                } else {
                    wchar_t* wszSym = WszDupUtf8(SzSymbol(pcon, *(COMRefPtr<ICOFFSymRW>*)&psym2));
                    pcon->Error(0x7e0, wszSym, L"PAIR");
                    HeapFree(Heap::hheap, 0, wszSym);
                }
                CountFixupError(pimage);
            }
            if (fINCR && !fDebugSec && !fPdata && rgulIat[isymPair] != 0 && (sc2 == 2 || sc2 == 'i')) {
                CON* pconJmp = ((JmpTblMgr*)pimage)->PconNearestJmpTbl(pimage->ibJmpTbl);
                ulValue2 = pconJmp->rva + rgulIat[isymPair];
            }
            if (fDebugFixups && !fAbs) {
                unsigned short wSymType2 = 0;
                if (FAILED(psym2->GetType(&wSymType2)))
                    pcon->Fatal(0x4d3);
                unsigned short wExtra = WExtraFromScType(sc2, wSymType2);
                if (!fPdata)
                    SaveDebugFixup(0xf, wExtra, ibAbs, ulValue2);
                else
                    pimage->ppdatamgr->SaveDebugFixup(0xf, wExtra, ibAbs - ibCon, ulValue2);
            }
            *(unsigned long*)(pb + ib) = ulValue - ulValue2;
            prel++;
            break;
        }
        }
        if (psym)
            psym->Release();
    }
}

// @ 0x0049b140
unsigned long __stdcall CbX64AdjustForDynamicBase(unsigned long ibBase, unsigned long cbStep, _IMAGE_RELOCATION* prel, unsigned long crel)
{
    unsigned long rgc[0x48];
    memset(rgc, 0, sizeof(rgc));
    for (; crel != 0; prel++, crel--) {
        int cb;
        if (prel->Type == 1)
            cb = 8;
        else if (prel->Type == 2)
            cb = 4;
        else
            continue;
        if (ibBase < prel->VirtualAddress + 0x40 + cb) {
            int off = (((prel->VirtualAddress - ibBase) + 0x40 + cb) & 0xfff) - cb;
            if (off + cb > 0 && off < 0x41) {
                for (int k = 1; k < cb; k++) {
                    if (off + k >= 0)
                        rgc[off + k]++;
                }
            }
        }
    }
    unsigned long cbBest = 0;
    unsigned long cMin = 0xffffffff;
    unsigned long i = 0;
    do {
        if (rgc[i] <= cMin) {
            cbBest = 0x40 - i;
            cMin = rgc[i];
        }
        i += cbStep;
    } while (i < 0x41);
    return cbBest;
}

// @ 0x0049b260 regs: eax=pimage ecx=pf
void __stdcall X64LinkerInit(IMAGE* pimage, bool* pf)
{
    if (!(pimage->flags200 & 1))
        pimage->ulSectionAlign = 0x1000;
    *pf = true;
    ApplyFixups = ApplyX64Fixups;
    pfnCbAdjustForDynamicBase = CbX64AdjustForDynamicBase;
    FSkipRelocation = FX64SkipRelocation;
    pimage->fPtrSize = true;
    if (pimage->ulSectionAlign < 0x1000) {
        fImageMappedAsFile = true;
        pimage->ulFileAlign = pimage->ulSectionAlign;
    }
}

// @ 0x0049b2b0
const unsigned short* __stdcall SzX64RelocationType(unsigned short wType, unsigned short* pcb, bool* pfHasSym)
{
    const wchar_t* sz;
    switch (wType) {
    case 0:  sz = L"ABS"; break;
    case 1:  *pcb = 8; *pfHasSym = true; return L"ADDR64";
    case 2:  *pcb = 4; *pfHasSym = true; return L"ADDR32";
    case 3:  *pcb = 4; *pfHasSym = true; return L"ADDR32NB";
    case 4:  *pcb = 4; *pfHasSym = true; return L"REL32";
    case 5:  *pcb = 4; *pfHasSym = true; return L"REL32_1";
    case 6:  *pcb = 4; *pfHasSym = true; return L"REL32_2";
    case 7:  *pcb = 4; *pfHasSym = true; return L"REL32_3";
    case 8:  *pcb = 4; *pfHasSym = true; return L"REL32_4";
    case 9:  *pcb = 4; *pfHasSym = true; return L"REL32_5";
    case 10: *pcb = 2; *pfHasSym = true; return L"SECTION";
    case 0xb: *pcb = 4; *pfHasSym = true; return L"SECREL";
    case 0xc: *pcb = 1; *pfHasSym = true; return L"SECREL7";
    case 0xd: *pcb = 4; *pfHasSym = true; return L"TOKEN";
    case 0xe: *pcb = 4; *pfHasSym = true; return L"SREL32";
    case 0xf: sz = L"PAIR"; break;
    case 0x10: *pcb = 4; *pfHasSym = true; return L"SSPAN32";
    default: sz = NULL; break;
    }
    *pcb = 0;
    *pfHasSym = false;
    return sz;
}

// @ 0x0049b520 regs: none (all on the stack; the seventh argument is unused)
unsigned long __stdcall CX64BaseRelocs(IMAGE* pimage, CON* pcon, COMRefPtr<ICOFFSymTabRO>& pst, unsigned long ibCon,
                                       _IMAGE_RELOCATION* prel, unsigned long crel, unsigned long dwUnused)
{
    unsigned long cBase = 0;
    bool fMisaligned = false;
    unsigned long cbAlign;
    if (pcon->flags & 8)
        cbAlign = 1;
    else
        cbAlign = RvaAlign(1, pcon->flags);
    for (; crel != 0; prel++, crel--) {
        if (prel->Type == 0 || prel->Type == 0xf)
            continue;
        if (prel->Type > 0x10)
            pcon->Fatal(0x4a6);
        COMRefPtr<ICOFFSymRO> psym;
        unsigned char sc;
        if (FAILED(pst->GetSymbol(prel->SymbolTableIndex, &psym)) || FAILED(psym->GetStorageClass(&sc)))
            pcon->Fatal(0x4d3);
        if (sc == 0xe)
            pcon->Fatal(0x4a2);
        if (pimage->FBuildGraph())
            ProcessRelocForTCE(pcon, pst, prel);
        if (prel->Type == 1) {
            cBase++;
            if (!(cbAlign > 7 && ((prel->VirtualAddress - ibCon) & 7) == 0))
                fMisaligned = true;
        } else if (prel->Type == 2) {
            cBase++;
            if (!(cbAlign > 3 && ((prel->VirtualAddress - ibCon) & 3) == 0))
                fMisaligned = true;
        }
    }
    pcon->bFlags35 ^= ((fMisaligned << 1) ^ pcon->bFlags35) & 2;
    return cBase;
}

// @ 0x0049b730
unsigned int __stdcall CfixupX64FromRgimgreloc(const _IMAGE_RELOCATION* prel, unsigned int c)
{
    const _IMAGE_RELOCATION* prelEnd = prel + c;
    unsigned int cfixup = 0;
    while (prel < prelEnd) {
        switch (prel->Type) {
        case 0:
        case 10:
        case 0xd:
            break;
        case 1: case 2: case 3: case 4: case 5: case 6: case 7: case 8: case 9: case 0xb: case 0xc:
            cfixup++;
            break;
        default:
            return 0;
        case 0x10:
            prel++;
            if (prel->Type != 0xf)
                return 0;
            cfixup++;
            break;
        }
        prel++;
    }
    return cfixup;
}

// @ 0x0049b7a0
void __stdcall X64BuildRgfixupFromRgimgreloc(const _IMAGE_RELOCATION* prel, unsigned int c, const unsigned char* pb, FIXUP* pfixup)
{
    const _IMAGE_RELOCATION* prelEnd = prel + c;
    for (; prel < prelEnd; prel++) {
        unsigned long isym = prel->SymbolTableIndex;
        unsigned long ib = prel->VirtualAddress;
        unsigned long type;
        unsigned long ulHi;
        switch (prel->Type) {
        case 1:
            ulHi = *(unsigned long*)(pb + ib + 4);
            type = 4;
            break;
        case 2:
        case 4: case 5: case 6: case 7: case 8: case 9:
            type = 0;
            ulHi = 0;
            break;
        case 3:
            type = 1;
            ulHi = 0;
            break;
        case 0xb:
            type = 2;
            ulHi = 0;
            break;
        default:
            continue;
        }
        pfixup->type = type;
        pfixup->ibFixup = ib;
        pfixup->isym = isym;
        pfixup->ulLo = *(unsigned long*)(pb + ib);
        pfixup->ulHi = ulHi;
        pfixup++;
    }
}

// @ 0x0049b870
unsigned int __stdcall CfixupX64FromRgxfixup(const XFIXUP* pxfixup, unsigned int c, unsigned long ibLo, unsigned long ibHi)
{
    const XFIXUP* pxfixupEnd = pxfixup + c;
    unsigned int cfixup = 0;
    while (pxfixup < pxfixupEnd) {
        switch (pxfixup->wType) {
        case 0:
        case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 0xb: case 0xc: case 0xd:
            pxfixup++;
            continue;
        case 1: case 2: case 3:
            break;
        default:
            return 0;
        case 0x10:
            pxfixup++;
            if (pxfixup->wType != 0xf)
                return 0;
            break;
        }
        if (ibLo <= pxfixup->ibFixup && pxfixup->ibFixup < ibHi)
            cfixup++;
        pxfixup++;
    }
    return cfixup;
}

// @ 0x0049b900
void __stdcall X64BuildRgfixupFromRgxfixup(unsigned __int64 vaBase, unsigned __int64 vaUnused, const XFIXUP* pxfixup, unsigned int c,
                                           unsigned long ibLo, unsigned long ibHi, const unsigned char* pb, FIXUP* pfixup)
{
    const XFIXUP* pxfixupEnd = pxfixup + c;
    unsigned long rgdwDummy[2] = { 0, 0 };
    for (; pxfixup < pxfixupEnd; pxfixup++) {
        unsigned long ulAddend = pxfixup->ulAddend;
        unsigned long ib = pxfixup->ibFixup;
        unsigned __int64 va = vaBase + ulAddend;
        bool fOut = (ib < ibLo || ibHi <= ib);
        const unsigned long* pdw = fOut ? rgdwDummy : (const unsigned long*)(pb + (ib - ibLo));
        unsigned long type;
        unsigned __int64 val;
        switch (pxfixup->wType) {
        case 1:
            type = 4;
            val = *(const unsigned __int64*)pdw - va;
            break;
        case 2:
            type = 0;
            val = (unsigned __int64)pdw[0] - va;
            break;
        case 3:
            type = 1;
            val = (unsigned __int64)pdw[0] - ulAddend;
            break;
        default:
            continue;
        case 0x10:
            type = 1;
            va = (unsigned __int64)(unsigned long)(ulAddend - pxfixup[1].ulAddend);
            pxfixup++;
            val = (unsigned __int64)pdw[0] - va;
            break;
        }
        if (!fOut) {
            pfixup->type = type;
            pfixup->ibFixup = ib;
            pfixup->isym = ulAddend;
            pfixup->ulLo = (unsigned long)val;
            pfixup->ulHi = (unsigned long)(val >> 32);
            pfixup++;
        }
    }
}

// @ 0x0049ba60
unsigned short __stdcall ReadWord(int fd)
{
    unsigned long dw = 0;
    FileRead(fd, &dw, 2);
    return (unsigned short)dw;
}

// @ 0x0049bad0
unsigned long __stdcall ReadDword(int fd)
{
    unsigned long dw;
    FileRead(fd, &dw, 4);
    return dw;
}

// the scope table of a C-specific / GS SEH handler: count, then Begin/End/Handler/Target rows
static __forceinline unsigned long PrintScopeTable(int fd)
{
    unsigned long c = ReadDword(fd);
    InfoPrintf(L"\n    Count of scope table entries: %u\n\n", c);
    if (c != 0) {
        InfoPrintf(L"      Begin    End      Handler  Target\n\n");
        do {
            unsigned long rgdw[4];
            FileRead(fd, rgdw, 16);
            InfoPrintf(L"      %08X %08X %08X %08X\n", rgdw[0], rgdw[1], rgdw[2], rgdw[3]);
        } while (--c != 0);
    }
    return c;
}

// @ 0x0049bb20 regs: ecx=ibStart
void __stdcall DumpX64UnwindInfo(int fd, const DUMPSTATE* pds, unsigned long ibStart)
{
    FileSeek(fd, ibStart, SEEK_SET);
    unsigned char rgb[4];
    FileRead(fd, rgb, 4);
    InfoPrintf(L"    Unwind version: %u\n    Unwind flags:", rgb[0] & 7);
    unsigned char flags = rgb[0] >> 3;
    if (flags == 0) {
        InfoPrintf(L" None");
    } else {
        if (flags & 1)
            InfoPrintf(L" EHANDLER");
        if (flags & 2)
            InfoPrintf(L" UHANDLER");
        if (flags & 4)
            InfoPrintf(L" CHAININFO");
    }
    unsigned int cCodes = rgb[2];
    InfoPrintf(L"\n    Size of prologue: 0x%02X\n    Count of codes: %u\n", rgb[1], cCodes);
    unsigned int ibFrame = 0;
    unsigned int iregFrame = 0;
    if (rgb[3] & 0xf) {
        ibFrame = (rgb[3] >> 4) << 4;
        iregFrame = rgb[3] & 0xf;
        InfoPrintf(L"    Frame register: %s\n    Frame offset: 0x%X\n", rgszReg[iregFrame], ibFrame);
    }
    if (cCodes != 0) {
        InfoPrintf(L"    Unwind codes:\n");
        unsigned int cLeft = cCodes;
        do {
            cLeft--;
            unsigned char rgbCode[2];
            FileRead(fd, rgbCode, 2);
            InfoPrintf(L"      %02X: ", rgbCode[0]);
            unsigned int info = rgbCode[1] >> 4;
            switch (rgbCode[1] & 0xf) {
            case 0:                                     // UWOP_PUSH_NONVOL
                InfoPrintf(L"PUSH_NONVOL, register=%s\n", rgszReg[info]);
                break;
            case 1:                                     // UWOP_ALLOC_LARGE
                if (info == 0) {
                    cLeft--;
                    InfoPrintf(L"ALLOC_LARGE, size=0x%X\n", ReadWord(fd) * 8);
                } else {
                    cLeft -= 2;
                    InfoPrintf(L"ALLOC_LARGE, size=0x%X\n", ReadDword(fd));
                }
                break;
            case 2:                                     // UWOP_ALLOC_SMALL
                InfoPrintf(L"ALLOC_SMALL, size=0x%X\n", info * 8 + 8);
                break;
            case 3:                                     // UWOP_SET_FPREG
                InfoPrintf(L"SET_FPREG, register=%s, offset=0x%02X\n", rgszReg[iregFrame], ibFrame);
                break;
            case 4:                                     // UWOP_SAVE_NONVOL
                cLeft--;
                InfoPrintf(L"SAVE_NONVOL, register=%s offset=0x%X\n", rgszReg[info], ReadWord(fd) * 8);
                break;
            case 5:                                     // UWOP_SAVE_NONVOL_FAR
                cLeft -= 2;
                InfoPrintf(L"SAVE_NONVOL_FAR, register=%s offset=0x%X\n", rgszReg[info], ReadDword(fd));
                break;
            case 6:                                     // UWOP_SAVE_XMM128
                cLeft--;
                InfoPrintf(L"SAVE_XMM128, register=%s offset=0x%X\n", rgszXmm[info], ReadWord(fd) << 4);
                break;
            case 7:                                     // UWOP_SAVE_XMM128_FAR
                cLeft -= 2;
                InfoPrintf(L"SAVE_XMM128_FAR, register=%s offset=0x%X\n", rgszXmm[info], ReadDword(fd));
                break;
            case 8:                                     // UWOP_PUSH_MACHFRAME
                if (info == 0)
                    InfoPrintf(L"PUSH_MACHFRAME without error code\n");
                else
                    InfoPrintf(L"PUSH_MACHFRAME with error code\n");
                break;
            default:
                break;
            }
        } while (cLeft != 0);
    }

    if (flags & 3) {
        if (cCodes & 1)
            ReadWord(fd);
        unsigned long rvaHandler = ReadDword(fd);
        InfoPrintf(L"    Handler: %08X", rvaHandler);
        FPrintSymbolName(pds, L" ", rvaHandler);
        InfoPutc(L'\n');
        if (FIsSymbolName(pds, rvaHandler, "__C_specific_handler")) {
            PrintScopeTable(fd);
        } else if (FIsSymbolName(pds, rvaHandler, "__CxxFrameHandler3")) {
            InfoPrintf(L"    EH Handler Data: %08X\n", ReadDword(fd));
        } else {
            bool fGS = false;
            if (FIsSymbolName(pds, rvaHandler, "__GSHandlerCheck")) {
                fGS = true;
            } else if (FIsSymbolName(pds, rvaHandler, "__GSHandlerCheck_EH")) {
                InfoPrintf(L"    EH Handler Data: %08X\n", ReadDword(fd));
                fGS = true;
            } else if (FIsSymbolName(pds, rvaHandler, "__GSHandlerCheck_SEH")) {
                PrintScopeTable(fd);
                InfoPutc(L'\n');
                fGS = true;
            }
            if (fGS) {
                unsigned long dwGS = ReadDword(fd);
                bool fEH = (dwGS & 1) != 0;
                bool fUH = ((dwGS >> 1) & 1) != 0;
                bool fAlign = ((dwGS >> 2) & 1) != 0;
                InfoPrintf(L"    GS Unwind flags:");
                if (fEH)
                    InfoPrintf(L" EHandler");
                if (fUH)
                    InfoPrintf(L" UHandler");
                if (fAlign)
                    InfoPrintf(L" HasAlignment");
                if (!fEH && !fUH && !fAlign)
                    InfoPrintf(L" None");
                InfoPrintf(L"\n    Cookie Offset: %08X\n", dwGS & ~7ul);
                if (fAlign) {
                    unsigned long ibAligned = ReadDword(fd);
                    unsigned long dwAlign = ReadDword(fd);
                    InfoPrintf(L"    Aligned Base Offset: %08X\n", ibAligned);
                    InfoPrintf(L"    Alignment: %08X\n", dwAlign);
                }
            }
        }
    } else if (flags & 4) {
        if (cCodes & 1)
            ReadWord(fd);
        unsigned long dwBegin = ReadDword(fd);
        unsigned long dwEnd = ReadDword(fd);
        unsigned long dwInfo = ReadDword(fd);
        InfoPrintf(L"    Chained: %08X %08X %08X\n", dwBegin, dwEnd, dwInfo);
    }
    InfoPutc(L'\n');
}
