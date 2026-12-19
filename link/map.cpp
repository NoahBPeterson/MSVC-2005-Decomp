// map.obj (link.exe 0x47bb40-0x47cbbf): the /MAP file. Sections, public symbols by address, static symbols, the
// entry point and the export table. Status: map.md.
#include "link.h"
#include <wchar.h>
#include <time.h>
#include <stdlib.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

struct MOD; struct CON; struct EXTERNAL; struct SEC; struct GRP; struct ST; struct DL; struct TKMOD;
struct IObjectContrib; struct ICOFFAuxSym;
class IMAGE;

#define FLD(T, p, off) (*(T*)((char*)(p) + (off)))
// COM-style call through the vtable slot at byte offset `off` of interface pointer pif
#define VCALL(pif, off, T, ...) ((T)(((void**)*(void***)(pif))[(off) / 4]))((void*)(pif), __VA_ARGS__)
#define VCALL0(pif, off) ((unsigned long (__stdcall*)(void*))(((void**)*(void***)(pif))[(off) / 4]))((void*)(pif))

template<class T> class COMRefPtr {         // shared.obj: releases (vtable slot 2) in the destructor
public:
    T* p;
    COMRefPtr() : p(NULL) {}
    ~COMRefPtr() { if (p) VCALL0(p, 8); }
    T** operator&() { return &p; }
};

struct SEC {                    // output section (partial)
    char _p0[4];
    SEC* psecNext;              // 0x04
    char _p8[4];
    GRP* pgrpFirst;             // 0x0c
    short isec;                 // 0x10 section number (0: not emitted)
    char _p12[2];
    unsigned long rva;          // 0x14
    char _p18[0x2c - 0x18];
    unsigned long flags;        // 0x2c characteristics
};
struct GRP {                    // group of contributions of one name inside a section (partial)
    const char* szName;         // 0x00
    char _p4[4];
    SEC* psec;                  // 0x08
    GRP* pgrpNext;              // 0x0c
    CON* pconFirst;             // 0x10
    char _p14[0x1c - 0x14];
    unsigned long rva;          // 0x1c
    char _p20[4];
    unsigned long cb;           // 0x24
};
struct CON {                    // contribution (partial)
    unsigned long rva;          // 0x00
    unsigned int flags;         // 0x04 0x800 discarded, 0x1000 comdat, 0x2000 reachable, 0x4000 associated
    char _p8[8];
    MOD* pmod;                  // 0x10
    GRP* pgrp;                  // 0x14
    char _p18[0x34 - 0x18];
    unsigned char bSelection;   // 0x34 2: any
    char _p35[0x3c - 0x35];
    CON* pconAssocTo;           // 0x3c
    __declspec(noreturn) void __cdecl Fatal(unsigned int, ...) const;
    MOD* PmodOrig() const;
};
struct MOD {                    // input object (partial)
    wchar_t* szName;            // 0x08 is used below via FLD (the full path)
};
struct EXTERNAL {               // symbol (partial)
    unsigned int flags;         // 0x00 bit 0 defined, bit 1 common, bit 5 comdat
    unsigned int ichName;       // 0x04 offset of the name in the symbol-table string pool
    unsigned long ib;           // 0x08 value (offset in its contribution)
    long isec;                  // 0x0c -1: absolute
    CON* pcon;                  // 0x10
    char _p14[0x1a - 0x14];
    unsigned char bFlags;       // 0x1a bit 0: function
    char _p1b[5];
    unsigned long ibValue;      // 0x1c absolute value
    TKMOD* ptkmod;              // 0x20 (when not NULL: a metadata token owner) -- 0x20 is the TKMOD itself
    MOD* PmodOrig(ST* pst);
};
struct MSTAT {                  // one static symbol saved for the map (SaveStaticForMapFile); 0x14 bytes
    MSTAT* pmstatNext;          // 0x00
    char* szName;               // 0x04 heap copy of the name
    CON* pcon;                  // 0x08
    unsigned long ib;           // 0x0c
    bool fFunc;                 // 0x10
};
struct EI {                     // one exported function (EmitMapExports)
    bool fForward;              // 0x00 the name field is a forwarder string
    char* szName;               // 0x04
    char* szExportedName;       // 0x08
};

struct EXP_DIR {                // IMAGE_EXPORT_DIRECTORY
    unsigned long Characteristics, TimeDateStamp;
    unsigned short MajorVersion, MinorVersion;
    unsigned long Name, Base, NumberOfFunctions, NumberOfNames;
    unsigned long AddressOfFunctions, AddressOfNames, AddressOfNameOrdinals;
};

template<class T, int A, int B> class LHashClass2 { };
template<class K, class V, class H> class Map {
public:
    K* rgKey;                   // 0x00
    char _p04[0x0c - 4];
    V* rgVal;                   // 0x0c
protected:
    int find(K key, unsigned int* pidx) const;
    friend void __stdcall EmitMapSymbol(const char*, EXTERNAL*, CON*, bool, unsigned long, unsigned __int64, bool, IMAGE*);
    LTCG_ROOTS;
};

extern const unsigned short* szPhase;                   // 0x4a530c
extern bool CCoffContrib_fRelocsInUse;                  // 0x4a58cc (CCoffContrib::_fRelocsInUse)
extern EXTERNAL* pextComEntry;                          // 0x4a5e98
extern SEC* psecExport;                                 // 0x4a5ee4
extern SEC* psecDebug;                                  // 0x4a5eec
extern MOD* g_pmodCIL;                                  // 0x4a5f00
extern const unsigned short* OutFilename;               // 0x4a6228
extern Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> > g_mpMPextUMPext;    // 0x4b2cf4
extern MSTAT* g_pmstatHead;                             // 0x4b2af0 list of saved statics
extern unsigned int g_cmstat;                           // 0x4b2b70 how many
extern MSTAT** g_ppmstatTail;                           // 0x4a5030 &tail->pmstatNext (starts at &g_pmstatHead)

GRP* __stdcall PgrpFind(SEC* psec, const char* szName);                     // 0x426b50
EXTERNAL** __stdcall RgpexternalSort(ST* pst, int (__cdecl* pfn)(const void*, const void*));    // 0x4957c0
int __cdecl CompareExternalAddr(const void*, const void*);                  // 0x4956d0
EXTERNAL* __stdcall PextEntryPoint(IMAGE* pimage);                          // 0x4... (entry symbol)
MOD* __stdcall PmodOrig(const char* sz);
unsigned int __stdcall TkEmitFromPTkMod(const TKMOD* ptkmod);
unsigned short* __stdcall SzOutputSymbolName(const char* sz, bool f);       // 0x430bc0
bool __stdcall GetTempSectionReloc(IObjectContrib* pcontrib, unsigned long* pc, struct _IMAGE_RELOCATION** pprel);  // 0x48d1e0
char* __stdcall SzDup_(const char*);

template<class T> T* __stdcall PvAllocZ(unsigned int c);
template<> EI* __stdcall PvAllocZ<EI>(unsigned int c);

#define IMG_pst(p)          FLD(ST*, p, 0x250)
#define IMG_psecFirst(p)    FLD(SEC*, p, 0x234)
#define IMG_baseLo(p)       FLD(unsigned long, p, 0x6c)
#define IMG_baseHi(p)       FLD(unsigned long, p, 0x70)
#define IMG_f64(p)          FLD(bool, p, 0x3c1)         // wide preferred base (PE32+)
#define IMG_fTokens(p)      FLD(bool, p, 0x15a)         // managed image: token column
#define IMG_fOptRef(p)      FLD(bool, p, 0x162)         // /OPT:REF: only reachable contributions
#define IMG_fExports(p)     FLD(bool, p, 0x159)
#define IMG_szEntry(p)      FLD(void*, p, 0x204)
#define IMG_pincr(p)        FLD(char*, p, 0x354)
#define IMG_plibs(p)        FLD(void*, p, 0x24c)

// @ 0x47bb40
int __cdecl MSTAT_CompareAddr(const void* pv1, const void* pv2)
{
    const MSTAT* pm1 = *(const MSTAT* const*)pv1;
    const MSTAT* pm2 = *(const MSTAT* const*)pv2;
    return (int)(pm1->pcon->rva - pm2->pcon->rva) - (int)pm2->ib + (int)pm1->ib;
}

// @ 0x47bb60
void __stdcall EmitMapSections(IMAGE* pimage)
{
    InfoPuts(L" Start         Length     Name                   Class\n");
    for (SEC* psec = IMG_psecFirst(pimage); psec != NULL; psec = psec->psecNext) {
        if (psec->isec == 0 || psec == psecDebug)
            continue;
        for (GRP* pgrp = psec->pgrpFirst; pgrp != NULL; pgrp = pgrp->pgrpNext) {
            const wchar_t* szClass = L"CODE";
            if ((psec->flags & 0x1e0) != 0x20)
                szClass = L"DATA";
            InfoPrintf(L" %04x:%08x %08xH %-23S %s\n", (int)psec->isec, pgrp->rva - psec->rva, pgrp->cb,
                       pgrp->szName, szClass);
        }
    }
}

// @ 0x47bc10: one line of the map. pext is NULL for a static; pcon is the symbol's contribution (NULL: absolute or
// linker-defined)
void __stdcall EmitMapSymbol(const char* szName, EXTERNAL* pext, CON* pcon, bool fCommon, unsigned long ib,
                             unsigned __int64 ibBase, bool fFunc, IMAGE* pimage)
{
    wchar_t szFile[256];
    wchar_t szExt[258];

    unsigned int idx;
    bool fHasDefault = g_mpMPextUMPext.find(pext, &idx) != 0;

    MOD* pmod;
    unsigned long rva;
    int isec;
    unsigned long rvaSec;
    bool fInline;
    bool fAbs;
    if (pcon == NULL) {
        fAbs = pext->isec == -1;
        rva = pext->ibValue;
        pmod = NULL;
        isec = 0;
        rvaSec = 0;
        fInline = false;
        if (fAbs) {
            ib = 0;
            ibBase = 0;
        }
    } else {
        pmod = pcon->pmod;
        if (pmod == g_pmodCIL)
            pmod = PmodOrig(szName);
        isec = pcon->pgrp->psec->isec;
        rva = pcon->rva + ib;
        rvaSec = pcon->pgrp->psec->rva;
        fInline = fFunc && (pcon->flags & 0x1000) != 0 && pcon->bSelection == 2;
        fAbs = false;
    }
    bool f64 = IMG_f64(pimage);
    void* plibs = IMG_plibs(pimage);

    unsigned short* wszName = WszDupUtf8(szName);
    InfoPrintf(L" %04x:%08x  ", isec, rva - rvaSec);
    if (!IMG_fTokens(pimage)) {
        InfoPrintf(L"    ");
    } else if (!fINCR && pext != NULL) {
        unsigned int tk;
        if (pext->ptkmod == NULL || (tk = TkEmitFromPTkMod((TKMOD*)&pext->ptkmod)) == 0)
            InfoPrintf(L"        ");
        else
            InfoPrintf(L"%08x", tk);
    }
    InfoPrintf(L" %-26s %0*I64x %c %c ", wszName, (f64 ? 8 : 0) + 8, (unsigned __int64)(rva + ib) + ibBase,
               fFunc ? 'F' : ' ', fInline ? 'I' : ' ');
    HeapFree(Heap::hheap, 0, wszName);
    if (IMG_fTokens(pimage))
        InfoPrintf(L"%c ", fHasDefault ? 'P' : ' ');

    if (fCommon) {
        InfoPuts(L"<common>");
    } else if (fAbs) {
        InfoPuts(L"<absolute>");
    } else if (pmod != NULL && (FLD(unsigned short, pmod, 0xac) & 0x800) == 0) {
        MOD* pmodO = pmod;
        if (pext != NULL)
            pmodO = pext->PmodOrig(IMG_pst(pimage));
        if (FLD(void*, pmodO, 0x98) != plibs) {
            _wsplitpath_s(*FLD(wchar_t**, FLD(void*, pmodO, 0x98), 0), NULL, 0, NULL, 0, szFile, 0x100, NULL, 0);
            InfoPrintf(L"%s:", szFile);
        }
        _wsplitpath_s(FLD(wchar_t*, pmodO, 8), NULL, 0, NULL, 0, szFile, 0x100, szExt, 0x100);
        InfoPrintf(L"%s%s", szFile, szExt);
    } else {
        InfoPuts(L"<linker-defined>");
    }
    InfoPutc(L'\n');
}

// @ 0x47bf90
void __stdcall EmitMapStatics(IMAGE* pimage)
{
    if (fINCR)
        return;
    unsigned int cmstat = 0;
    InfoPuts(L" Static symbols\n\n");
    unsigned long baseLo = IMG_baseLo(pimage);
    unsigned long baseHi = IMG_f64(pimage) ? IMG_baseHi(pimage) : 0;

    MSTAT** rgpmstat = (MSTAT**)PvAllocInl(g_cmstat * sizeof(MSTAT*));
    while (g_pmstatHead != NULL) {
        MSTAT* pmstatNext = g_pmstatHead->pmstatNext;
        if (!IMG_fOptRef(pimage) || (g_pmstatHead->pcon->flags & 0x2000) != 0) {
            rgpmstat[cmstat++] = g_pmstatHead;
        } else {
            HeapFree(Heap::hheap, 0, g_pmstatHead->szName);
            HeapFree(Heap::hheap, 0, g_pmstatHead);
        }
        g_pmstatHead = pmstatNext;
    }
    qsort(rgpmstat, cmstat, sizeof(MSTAT*), MSTAT_CompareAddr);
    for (unsigned int i = 0; i < cmstat; i++) {
        MSTAT* pmstat = rgpmstat[i];
        EmitMapSymbol(pmstat->szName, NULL, pmstat->pcon, false, pmstat->ib,
                      ((unsigned __int64)baseHi << 32) | baseLo, pmstat->fFunc, pimage);
        HeapFree(Heap::hheap, 0, rgpmstat[i]->szName);
        HeapFree(Heap::hheap, 0, rgpmstat[i]);
    }
    HeapFree(Heap::hheap, 0, rgpmstat);
}

// @ 0x47c100: the "Exports" section, read back from the .edata contribution through the object's COFF interfaces
void __stdcall EmitMapExports(void)
{
    GRP* pgrp = PgrpFind(psecExport, ".edata");
    if (pgrp == NULL)
        return;
    CON* pcon = pgrp->pconFirst;
    if (pcon == NULL)
        return;
    MOD* pmod = pcon->pmod;
    void* pobj = FLD(void*, pmod, 0xb8);                // the object's COFF reader (ICOFFObj)

    COMRefPtr<IObjectContrib> pcontrib;                 // the .edata contribution's data

    if (VCALL(pobj, 0x34, int (__stdcall*)(void*, void**), (void**)&pcontrib.p) < 0)
        pcon->Fatal(0x4d3);

    void* pcontribObj = NULL;
    void* psym = NULL;
    if (FLD(unsigned long, pmod, 0xbc) != 0) {          // the module has contributions
        if (VCALL(pobj, 0x24, int (__stdcall*)(void*, void**), &pcontribObj) >= 0 &&
            VCALL(pcontribObj, 0x10, int (__stdcall*)(void*, unsigned int, void**),
                  (unsigned int)(((char*)pcon - FLD(char*, pmod, 0x9c)) >> 6), &psym) >= 0) {
            COMRefPtr<ICOFFAuxSym> paux;
            if (VCALL(psym, 0xc, int (__stdcall*)(void*, int, ICOFFAuxSym**), 1, &paux.p) >= 0 && psym != NULL)
                goto have_data;
        }
        pcon->Fatal(0x4d4);
    }
have_data:
    void* pcontribSec = NULL;
    void* pexpData = NULL;
    if (VCALL(psym, 0x24, int (__stdcall*)(void*, void**), &pcontribSec) < 0 ||
        VCALL(pcontribSec, 0xc, int (__stdcall*)(void*, void**, void**), &pexpData, NULL) < 0)
        pcon->Fatal(0x4d4);

    EXP_DIR* pexp = (EXP_DIR*)pexpData;
    unsigned long crel;
    _IMAGE_RELOCATION* prel;
    if (!GetTempSectionReloc((IObjectContrib*)pcontrib.p, &crel, &prel))
        pcon->Fatal(0x4d4);

    unsigned int cexp = pexp->NumberOfFunctions;
    EI* rgei = PvAllocZ<EI>(cexp);
    unsigned long rvaFunc = pexp->AddressOfFunctions;
    unsigned long rvaNames = pexp->AddressOfNames;
    unsigned long rvaOrd = pexp->AddressOfNameOrdinals;

    // relocations against the three tables move them by the symbol's value
    for (unsigned long i = 0; i < crel; i++) {
        unsigned long off = *(unsigned long*)((char*)prel + i * 10);
        void* psymRel = NULL;
        long dwVal;
        if (VCALL(pcontribObj, 0x10, int (__stdcall*)(void*, unsigned long, void**), *(unsigned long*)((char*)prel + i * 10 + 4), &psymRel) < 0 ||
            VCALL(psymRel, 0x2c, int (__stdcall*)(void*, long*), &dwVal) < 0)
            pcon->Fatal(0x4d3);
        if (off == 0x1c)
            rvaFunc += dwVal;
        else if (off == 0x20)
            rvaNames += dwVal;
        else if (off == 0x24)
            rvaOrd += dwVal;
        VCALL0(psymRel, 8);
    }
    unsigned long rvaFuncEnd = rvaFunc + cexp * 4;
    unsigned long rvaNamesEnd = rvaNames + pexp->NumberOfNames * 4;

    for (unsigned long i = 0; i < crel; i++) {
        unsigned long off = *(unsigned long*)((char*)prel + i * 10);
        void* psymRel = NULL;
        long dwVal;
        if (VCALL(pcontribObj, 0x10, int (__stdcall*)(void*, unsigned long, void**), *(unsigned long*)((char*)prel + i * 10 + 4), &psymRel) < 0 ||
            VCALL(psymRel, 0x2c, int (__stdcall*)(void*, long*), &dwVal) < 0)
            pcon->Fatal(0x4d3);
        if (off >= rvaFunc && off < rvaFuncEnd) {
            unsigned int iexp = (off - rvaFunc) >> 2;
            char bType;
            if (VCALL(psymRel, 0x18, int (__stdcall*)(void*, char*), &bType) < 0)
                pcon->Fatal(0x4d3);
            if (bType == 2) {                           // forwarder: the target name is the symbol's aux record
                void* paux = NULL;
                if (VCALL(psymRel, 0x20, int (__stdcall*)(void*, void**), &paux) >= 0)
                    VCALL(paux, 0xc, int (__stdcall*)(void*, void*, void*), NULL, NULL);
                rgei[iexp].szName = SzDup_(NULL);
                if (paux != NULL)
                    VCALL0(paux, 8);
            } else {
                rgei[iexp].fForward = true;
                rgei[iexp].szName = (char*)(*(unsigned long*)((char*)off + (unsigned long)pexp) + dwVal + (unsigned long)pexp);
            }
        } else if (off >= rvaNames && off < rvaNamesEnd) {
            unsigned int iName = (off - rvaNames) >> 2;
            unsigned short iexp = *(unsigned short*)((char*)pexp + rvaOrd + iName * 2);
            rgei[iexp].szExportedName = (char*)(*(unsigned long*)((char*)off + (unsigned long)pexp) + dwVal + (unsigned long)pexp);
        }
        VCALL0(psymRel, 8);
    }

    InfoPuts(L"\n Exports\n\n  ordinal    name\n\n");
    for (unsigned int i = 0; i < cexp; i++) {
        char* szName = rgei[i].szName;
        if (szName == NULL)
            continue;
        InfoPrintf(L"    %5u    ", pexp->Base + i);
        if (!rgei[i].fForward) {
            unsigned short* wszOut = SzOutputSymbolName(szName, false);
            InfoPrintf(L"%s\n", wszOut);
            HeapFree(Heap::hheap, 0, wszOut);
        } else {
            InfoPrintf(L"Forwarded to %S\n", szName);
        }
        char* szExported = rgei[i].szExportedName;
        if (szExported != NULL && strcmp(szExported, szName) != 0)
            InfoPrintf(L"               exported name: %S\n", szExported);
        if (!rgei[i].fForward)
            HeapFree(Heap::hheap, 0, szName);
    }

    // give the section data back to the object
    void* pobjRel = FLD(void*, pmod, 0xb8);
    if (!FLD(bool, pmod, 0xc0))
        VCALL(pobjRel, 0x10, int (__stdcall*)(void*, int), 1);
    else
        VCALL(pobjRel, 0x14, int (__stdcall*)(void*, int), 1);
    CCoffContrib_fRelocsInUse = false;
    HeapFree(Heap::hheap, 0, rgei);
}

// @ 0x47c720
void __stdcall EmitMap(IMAGE* pimage, const unsigned short* szMapFile)
{
    wchar_t szName[258];
    szPhase = L"EmitMap";

    _wsplitpath_s(OutFilename, NULL, 0, NULL, 0, szName, 0x100, NULL, 0);
    InfoPrintf(L" %s\n\n", szName);

    __time64_t tm = (unsigned long)FLD(unsigned long, pimage, 0x44);
    const wchar_t* szTime = _wctime64(&tm);
    if (szTime == NULL) {
        szTime = L"invalid";
    } else {
        ((wchar_t*)szTime)[wcslen(szTime) - 1] = 0;
    }
    InfoPrintf(L" Timestamp is %08x (%s)\n\n", FLD(unsigned long, pimage, 0x44), szTime);

    unsigned long baseLo = IMG_baseLo(pimage);
    unsigned long baseHi = IMG_f64(pimage) ? IMG_baseHi(pimage) : 0;
    InfoPrintf(L" Preferred load address is %0*I64x\n\n", IMG_f64(pimage) ? 16 : 8,
               ((unsigned __int64)baseHi << 32) | baseLo);
    EmitMapSections(pimage);
    InfoPrintf(L"\n  Address         Publics by Value              Rva+Base       %sLib:Object\n\n",
               IMG_f64(pimage) ? L"        " : L"");

    ST* pst = IMG_pst(pimage);
    if (FLD(EXTERNAL**, pst, 0x18) == NULL)
        FLD(EXTERNAL**, pst, 0x18) = RgpexternalSort(pst, CompareExternalAddr);
    EXTERNAL** rgpext = FLD(EXTERNAL**, pst, 0x18);
    unsigned int cext = FLD(unsigned int, FLD(void*, pst, 0xc), 0xc);
    for (unsigned int i = 0; i < cext; i++) {
        EXTERNAL* pext = rgpext[i];
        CON* pcon = pext->pcon;
        while (pcon != NULL && (pcon->flags & 0x4000) != 0)
            pcon = pcon->pconAssocTo;
        if ((pext->flags & 1) == 0)
            continue;
        if (pcon != NULL && ((pcon->flags & 0x800) != 0 || (IMG_fOptRef(pimage) && (pcon->flags & 0x2000) == 0)))
            continue;

        char* sz = (char*)pext->ichName + *FLD(unsigned long*, pst, 0);
        char* szCopy = NULL;
        if (*sz < 0) {                                  // high-bit first character: prefix with "\177"
            size_t cb = strlen(sz + 1) + 4;
            szCopy = (char*)PvAllocInl(cb);
            strcpy_s(szCopy, cb, "\\177");
            strcpy_s(szCopy + 4, cb - 4, sz + 1);
            sz = szCopy;
        }
        bool fCommon;
        if (pext->isec == -1 && (pext->flags & 0x20) != 0)
            fCommon = false;
        else
            fCommon = (pext->bFlags & 1) != 0;
        EmitMapSymbol(sz, pext, pcon, (pext->flags >> 1) & 1, pext->ib,
                      ((unsigned __int64)baseHi << 32) | baseLo, fCommon, pimage);
        if (szCopy != NULL)
            HeapFree(Heap::hheap, 0, szCopy);
    }

    // drop the sorted copies if the table is no longer needed
    void* pht = FLD(void*, pst, 0xc);
    unsigned short flHt = FLD(unsigned short, pht, 0x1c);
    if ((flHt & 2) != 0) {
        FLD(unsigned short, pht, 0x1c) = flHt & 0xfffd;
        if (FLD(void*, pst, 0x18) != NULL) {
            HeapFree(Heap::hheap, 0, FLD(void*, pst, 0x18));
            FLD(void*, pst, 0x18) = NULL;
        }
        if (FLD(void*, pst, 0x1c) != NULL) {
            HeapFree(Heap::hheap, 0, FLD(void*, pst, 0x1c));
            FLD(void*, pst, 0x1c) = NULL;
        }
        if (FLD(void*, pst, 0x14) != NULL) {
            HeapFree(Heap::hheap, 0, FLD(void*, pst, 0x14));
            FLD(void*, pst, 0x14) = NULL;
        }
    }

    // entry point
    EXTERNAL* pextEntry = NULL;
    unsigned short isecEntry = 0;
    int ibEntry = 0;
    if (IMG_szEntry(pimage) != NULL)
        pextEntry = PextEntryPoint(pimage);
    if (pextComEntry != NULL)
        pextEntry = pextComEntry;
    if (pextEntry != NULL && (pextEntry->flags & 1) != 0) {
        GRP* pgrp;
        int ibIncr;
        if (!fINCR || (ibIncr = FLD(int, pextEntry, 0x2c)) == 0) {
            pgrp = pextEntry->pcon->pgrp;
            ibEntry = pextEntry->ib + pextEntry->pcon->rva;
        } else {
            CON* pconIncr = FLD(CON*, IMG_pincr(pimage), 4);
            pgrp = pconIncr->pgrp;
            ibEntry = pconIncr->rva + ibIncr;
        }
        ibEntry -= pgrp->psec->rva;
        isecEntry = pgrp->psec->isec;
    }
    InfoPrintf(L"\n entry point at        %04x:%08x\n\n", (unsigned int)isecEntry, ibEntry);

    EmitMapStatics(pimage);
    if (IMG_fExports(pimage) && psecExport != NULL)
        EmitMapExports();
}

// @ 0x47cae0: remember a static symbol for the map (the bool argument is always true: folded)
void __stdcall SaveStaticForMapFile(const char* szName, CON* pcon, unsigned long ib, bool fFunc)
{
    MSTAT* pmstat = (MSTAT*)PvAllocInl(sizeof(MSTAT));
    *g_ppmstatTail = pmstat;
    (*g_ppmstatTail)->szName = Strdup(szName);
    (*g_ppmstatTail)->pcon = pcon;
    (*g_ppmstatTail)->ib = ib;
    g_cmstat++;
    (*g_ppmstatTail)->fFunc = fFunc;
    (*g_ppmstatTail)->pmstatNext = NULL;
    g_ppmstatTail = &(*g_ppmstatTail)->pmstatNext;
}

// @ 0x47cb90
template<> EI* __stdcall PvAllocZ<EI>(unsigned int c)
{
    if (c < 0x15555555) {
        EI* pei = (EI*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, c * sizeof(EI));
        if (pei != NULL)
            return pei;
    }
    Fatal(NULL, LNK_OUTOFMEMORY);
}
