// safeseh.obj (link.exe 0x488530-0x4896ff): /SAFESEH. Collects the exception handlers of x86 objects (the .sxdata
// sections' symbol tables and the handler symbols the objects name) into two global arrays, sorts and uniquifies them,
// defines ___safe_se_handler_table / ___safe_se_handler_count, allocates .rdata$sxdata and writes the sorted handler
// rvas into it. Also holds the Array / IncrHeapArray instances for those two record types. Status: safeseh.md.
#include "link.h"
#include <wchar.h>
#include <stdlib.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

struct SEC; struct GRP; struct CON; struct EXTERNAL; struct ST; struct LIB; struct SYM_DEF; struct IObjectContrib;
class IMAGE;

#define FLD(T, p, off) (*(T*)((char*)(p) + (off)))
// COM-style call through the vtable slot at byte offset `off` of interface pointer pif
#define VCALL(pif, off, T, ...) ((T)(((void**)*(void***)(pif))[(off) / 4]))((void*)(pif), __VA_ARGS__)

struct SXDataRecord {           // one safe handler given by a contribution + offset (an x86 object's handler symbol)
    CON* pcon;                  // 0x00 the contribution that holds the handler
    unsigned long ib;           // 0x04 offset of the handler in it
    unsigned short w;           // 0x08 0x8000: the symbol is a function (gets a debug fixup)
};
struct SXPextRecord {           // one handler given by symbol (resolved later)
    struct MOD* pmod;           // 0x00 object that listed it
    EXTERNAL* pext;             // 0x04 the handler symbol
};

struct MOD {
    void Error(unsigned int, ...) const;                // 0x...
    __declspec(noreturn) void __cdecl Fatal(unsigned int, ...) const;
    void Warning(unsigned int, ...) const;
    template<unsigned int N> wchar_t* SzComNameEx(wchar_t (&rgch)[N]) const;
};
struct CON {
    __declspec(noreturn) void __cdecl Fatal(unsigned int, ...) const;
};
struct EXTERNAL {
    MOD* PmodOrig(ST* pst);
    EXTERNAL* PextLookupHt;
};
struct LIB {
    MOD* PmodFind(const wchar_t* szName, unsigned long);
};
struct ST {
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long);
};

template<class T> class Array {                         // flat growable array on the process heap
public:
    T* rg;                      // 0x00
    unsigned int c;             // 0x04
    unsigned int cAlloc;        // 0x08
    void clear();
    int setSize(unsigned int cNew);
};
template<class T> class IncrHeapArray {                 // same, allocated from the ILK heap when linking incrementally
public:
    T* rg;
    unsigned int c;
    unsigned int cAlloc;
    int setSize(unsigned int cNew);
};

// class IMAGE: only the fields this module reads, through FLD
class IMAGE {
    LTCG_ROOTS;
public:
    void ResolveExternalsInLibs(bool, bool);
    CON* PconNew(MOD* pmod, MOD* pmodLinker, const char* szName, unsigned long flags, unsigned long cb);
private:
    void WriteSXdata();
};

enum TOOL_TYPE { TOOL_LINK = 5 };
extern TOOL_TYPE Tool;                                  // 0x4a5e94
extern bool fPdb;                                       // 0x4a503d
extern bool g_fSEHEmpty;                                // 0x4a58ce
extern void* bvSafeSEH;                                 // 0x4a59c0
extern MOD* g_pmodCIL;                                  // 0x4a5f00
extern bool fIncrDbFile;                                // 0x4a6208
extern const wchar_t* OutFilename;                      // 0x4a6228
extern int FileWriteHandle;                             // 0x4a6238
extern ERRINC errInc;                                   // 0x4b2b54
extern bool g_fSEHRequired;                             // 0x4b2b66 (fWatsonTest + 1)
extern EXTERNAL* g_pextSEHCount;                        // 0x4b2b14 ___safe_se_handler_count
extern EXTERNAL* g_pextSEHTable;                        // 0x4b2b18 ___safe_se_handler_table
extern Array<SXDataRecord> g_rgsxdata;                  // 0x4b2e64 (rg, c, cAlloc = 4b2e64 / 68 / 6c)
extern Array<SXPextRecord> g_rgsxpext;                  // 0x4b2e70 (4b2e70 / 74 / 78)

struct ELEMENT;
struct HT;
ELEMENT* __stdcall PelementLookup_HT(const char* sz, HT* pht, bool fCreate, void* pv, bool* pfNew);
void __cdecl Message(unsigned int, ...);
void __stdcall SetDefinedExt(EXTERNAL* pext, bool f, ST* pst);
void __stdcall RecordSymDef(SYM_DEF** ppsymdef, EXTERNAL* pext, MOD* pmod);
void __stdcall ForceDoPass2PMOD(MOD* pmod, bool f);
void __stdcall SaveDebugFixup(unsigned short, unsigned short, unsigned long, unsigned long);
bool __stdcall bv_setAndReadBit(void* pbv, unsigned int i);
unsigned int __stdcall FileWrite(int fd, const void* pv, unsigned int cb);
MOD* __stdcall PmodOrig(const char* sz);

#define IMG_machine(p)      FLD(unsigned short, p, 0x40)
#define IMG_cbBitVec(p)     FLD(unsigned int, p, 0x64)
#define IMG_fIncrFull(p)    FLD(bool, p, 0x151)
#define IMG_fOptRef(p)      FLD(bool, p, 0x162)
#define IMG_fSafeSEHReq(p)  FLD(bool, p, 0x168)         // /SAFESEH given
#define IMG_dbgFlags(p)     FLD(unsigned char, p, 0x188)
#define IMG_swFlags(p)      FLD(unsigned int, p, 0x200)
#define IMG_pst(p)          FLD(ST*, p, 0x250)
#define IMG_rgpmodLinker(p) FLD(MOD*, p, 0x37c)
#define IMG_rgSXLocal(p)    FLD(SXDataRecord*, p, 0x3a0)    // IncrHeapArray<SXDataRecord> at 0x3a0 (c at 0x3a4)
#define IMG_cSXLocal(p)     FLD(unsigned int, p, 0x3a4)
#define IMG_rgPextLocal(p)  FLD(SXPextRecord*, p, 0x3ac)    // IncrHeapArray<SXPextRecord> at 0x3ac (c at 0x3b0)
#define IMG_cPextLocal(p)   FLD(unsigned int, p, 0x3b0)
#define IMG_pmodSEH(p)      FLD(MOD*, p, 0x3b8)
#define IMG_pconSxdata(p)   FLD(CON*, p, 0x3bc)
#define IMG_fSafeSEH(p)     FLD(bool, p, 0x3c3)         // the image gets a safe handler table

// @ 0x488530: for an object's .sxdata section, set the bit of each listed symbol index in the SAFESEH bit vector
void __stdcall ProcessSXdataSection(IMAGE* pimage, IObjectContrib* pcontrib, MOD* pmod, CON* pcon)
{
    if ((FLD(unsigned int, pcon, 4) >> 9 & 1) != 0 &&
        memcmp(**(const char***)((char*)FLD(void*, pcon, 0x14) + 8), ".sxdata", 8) == 0 && bvSafeSEH != NULL) {
        void* pdata = NULL;
        unsigned long cb;
        void* psec = NULL;
        if (VCALL(pcontrib, 0x24, int (__stdcall*)(void*, void**), &psec) < 0 ||
            VCALL(psec, 0xc, int (__stdcall*)(void*, void**, unsigned long*), &pdata, &cb) < 0 || (cb & 3) != 0)
            pcon->Fatal(0x4d4);
        unsigned int c = cb / 4;
        for (unsigned int i = 0; i < c; i++) {
            unsigned long isym = ((unsigned long*)pdata)[i];
            if (isym >= IMG_cbBitVec(pimage))
                pcon->Fatal(0x4ff);
            bv_setAndReadBit(bvSafeSEH, isym);
        }
    }
}

// @ 0x488670
void __stdcall AddSafeSEH(MOD* pmod, EXTERNAL* pext)
{
    if (!g_rgsxpext.setSize(g_rgsxpext.c + 1))
        Fatal(NULL, LNK_OUTOFMEMORY);
    g_rgsxpext.rg[g_rgsxpext.c - 1].pmod = pmod;
    g_rgsxpext.rg[g_rgsxpext.c - 1].pext = pext;
}

// @ 0x4886c0
void __stdcall AddSafeSEH(CON* pcon, unsigned long ib, unsigned short w)
{
    if ((FLD(unsigned int, pcon, 4) & 0x20000000) == 0)
        pcon->Fatal(0x4ff);
    if (FLD(unsigned long, pcon, 8) - FLD(unsigned long, pcon, 0x1c) <= ib)
        pcon->Fatal(0x4d3);
    if (!g_rgsxdata.setSize(g_rgsxdata.c + 1))
        Fatal(NULL, LNK_OUTOFMEMORY);
    SXDataRecord* prec = &g_rgsxdata.rg[g_rgsxdata.c - 1];
    prec->pcon = pcon;
    prec->ib = ib;
    prec->w = w;
}

// @ 0x488740: is this module compatible with a /SAFESEH image? (x86 only, in the linker proper)
void __stdcall CheckModSEH(IMAGE* pimage, MOD* pmod)
{
    wchar_t rgch[521];
    if (IMG_machine(pimage) != 0x14c || Tool != TOOL_LINK)
        return;

    bool fSafe;
    if ((FLD(unsigned char, pmod, 0x78) & 1) == 0 && FLD(bool, pmod, 0xb2)) {
        fSafe = false;
        if (!g_fSEHRequired && !IMG_fSafeSEHReq(pimage)) {
            if ((FLD(unsigned char, pimage, 0x19c) & 8) != 0 && (IMG_swFlags(pimage) & 0x2000000) == 0) {
                pmod->SzComNameEx(rgch);
                Message(0x234e, rgch);
            }
        } else {
            pmod->Error(0x7ea);
        }
    } else {
        fSafe = true;
    }

    if (fIncrDbFile && IMG_fSafeSEH(pimage) && !fSafe && (IMG_swFlags(pimage) & 0x2000000) == 0) {
        errInc = (ERRINC)9;
        return;
    }
    bool fNew = IMG_fSafeSEH(pimage) && fSafe;
    IMG_fSafeSEH(pimage) = fNew;
    if (fIncrDbFile && (FLD(unsigned long, FLD(LIB*, pmod, 0x98), 0x30) & 0x10) != 0) {
        MOD* pmodLib = FLD(LIB*, pmod, 0x98)->PmodFind(FLD(const wchar_t*, pmod, 8), 0);
        FLD(unsigned short, pmodLib, 0xac) |= 0x200;
    }
}

static EXTERNAL* PextFindSz(IMAGE* pimage, const char* sz)
{
    bool fNew;
    ST* pst = IMG_pst(pimage);
    ELEMENT* pel = PelementLookup_HT(sz, FLD(HT*, pst, 0xc), false, pst, &fNew);
    return pel != NULL ? FLD(EXTERNAL*, pel, 0) : NULL;
}

// @ 0x488880
void __stdcall DefineSEHSymbols(IMAGE* pimage)
{
    if ((IMG_swFlags(pimage) & 0x2000000) != 0 && !IMG_fSafeSEHReq(pimage))
        return;
    g_pextSEHTable = PextFindSz(pimage, "___safe_se_handler_table");
    g_pextSEHCount = PextFindSz(pimage, "___safe_se_handler_count");
    if (g_pextSEHTable != NULL) {
        if ((FLD(unsigned int, g_pextSEHTable, 0) & 1) != 0) {
            if ((FLD(unsigned int, g_pextSEHTable, 0) >> 1 & 1) != 0)
                Fatal(NULL, 0x483, "___safe_se_handler_table");
            FLD(MOD*, g_pextSEHTable, 0x10)->Fatal(0x483);
        }
        SetDefinedExt(g_pextSEHTable, true, IMG_pst(pimage));
    }
    if (g_pextSEHCount != NULL) {
        if ((FLD(unsigned int, g_pextSEHCount, 0) & 1) != 0) {
            if ((FLD(unsigned int, g_pextSEHCount, 0) >> 1 & 1) != 0)
                Fatal(NULL, 0x483, "___safe_se_handler_count");
            FLD(MOD*, g_pextSEHCount, 0x10)->Fatal(0x483);
        }
        SetDefinedExt(g_pextSEHCount, true, IMG_pst(pimage));
    }
}

// make the linker-defined handler symbol an (undefined-by-origin) absolute 0, as a fresh definition
static void NewLinkerExt(IMAGE* pimage, EXTERNAL* pext, EXTERNAL* pextOld)
{
    if (pextOld == NULL && (FLD(unsigned int, pext, 0) & 1) != 0) {
        if (!fIncrDbFile)
            pext->PmodOrig(IMG_pst(pimage))->Fatal(0x483);
        return;
    }
    MOD* pmodLinker = IMG_rgpmodLinker(pimage);
    SetDefinedExt(pext, false, IMG_pst(pimage));
    if ((FLD(unsigned int, pext, 0) & 0x40c0) != 0)
        FLD(unsigned int, pext, 0) &= 0xffffbf3f;
    FLD(unsigned char, pext, 0x1a) &= 0xfe;
    FLD(CON*, pext, 0x10) = NULL;
    FLD(unsigned long, pext, 8) = 0;
    FLD(long, pext, 0xc) = -1;
    FLD(unsigned short, pext, 0x18) = 0;
    if (fINCR) {
        FLD(void*, pext, 0x20) = FLD(void*, pmodLinker, 0xa8);
        FLD(EXTERNAL*, pmodLinker, 0xa8) = pext;
        RecordSymDef(NULL, pext, NULL);
    }
}

// @ 0x488980
void __stdcall InitSEHImage(IMAGE* pimage)
{
    if ((IMG_swFlags(pimage) & 0x2000000) != 0 && !IMG_fSafeSEHReq(pimage))
        return;
    if (IMG_fIncrFull(pimage))
        IMG_fSafeSEH(pimage) = false;

    EXTERNAL* pextCfg;
    bool fLookup = true;
    if (!IMG_fSafeSEH(pimage)) {
        if (IMG_fSafeSEHReq(pimage))
            Fatal(OutFilename, 0x501);
        if ((FLD(unsigned char, pimage, 0x19c) & 8) != 0)
            Message(0x234d);
        g_rgsxdata.clear();
        g_rgsxpext.clear();
        g_fSEHEmpty = true;
    } else {
        g_fSEHRequired = true;
        g_fSEHEmpty = g_rgsxdata.c == 0 && g_rgsxpext.c == 0;
        if (!fIncrDbFile) {
            if (!g_fSEHEmpty)
                fLookup = false;
        } else if (g_fSEHEmpty && IMG_cPextLocal(pimage) == 0 && IMG_cSXLocal(pimage) == 0) {
            g_fSEHEmpty = true;
        } else {
            g_fSEHEmpty = false;
            fLookup = false;
        }
    }
    if (fLookup) {
        pextCfg = PextFindSz(pimage, "__load_config_used");
    } else {
        bool fNew;
        pextCfg = IMG_pst(pimage)->LookupExternSz("__load_config_used", &fNew, 0);
        if ((FLD(unsigned int, pextCfg, 0) & 1) == 0)
            pimage->ResolveExternalsInLibs(false, true);
        if (g_fSEHRequired && !IMG_fSafeSEH(pimage))
            Fatal(OutFilename, 0x501);
    }
    if (pextCfg != NULL) {
        if ((FLD(unsigned int, pextCfg, 0) & 1) == 0)
            return;
        if (fINCR)
            IMG_pmodSEH(pimage) = FLD(MOD*, FLD(CON*, pextCfg, 0x10), 0x10);
    }

    EXTERNAL* pextTableOld = g_pextSEHTable;
    EXTERNAL* pextCountOld = g_pextSEHCount;
    bool fNew1 = false, fNew2 = false;
    g_pextSEHTable = IMG_pst(pimage)->LookupExternSz("___safe_se_handler_table", &fNew1, 0);
    g_pextSEHCount = IMG_pst(pimage)->LookupExternSz("___safe_se_handler_count", &fNew2, 0);
    if ((fNew1 || fNew2) && !g_fSEHEmpty) {
        // a handler table the objects themselves define: not ours to replace
        MOD* pmodWarn;
        if ((FLD(unsigned int, pextCfg, 0) >> 1 & 1) == 0) {
            pmodWarn = FLD(MOD*, FLD(CON*, pextCfg, 0x10), 0x10);
            if (pmodWarn == g_pmodCIL)
                pmodWarn = PmodOrig((const char*)(FLD(unsigned int, pextCfg, 4) + **(unsigned int**)((char*)pimage + 0x250)));
        } else {
            pmodWarn = NULL;
        }
        if (IMG_fSafeSEHReq(pimage))
            pmodWarn->Fatal(0x500);
        pmodWarn->Warning(0x108f);
        IMG_fSafeSEH(pimage) = false;
        g_rgsxdata.clear();
        g_rgsxpext.clear();
        g_fSEHEmpty = true;
    }
    NewLinkerExt(pimage, g_pextSEHTable, pextTableOld);
    NewLinkerExt(pimage, g_pextSEHCount, pextCountOld);
}

// @ 0x488d70: qsort callback: by contribution (descending), then by offset (descending)
int __cdecl SXDataGTCmpPcon(const void* pv1, const void* pv2)
{
    const SXDataRecord* p1 = (const SXDataRecord*)pv1;
    const SXDataRecord* p2 = (const SXDataRecord*)pv2;
    if (p1->pcon == p2->pcon)
        return (int)(p2->ib - p1->ib);
    return p1->pcon < p2->pcon ? 1 : -1;
}

// @ 0x488da0: qsort callback: by the handler's rva, then by offset
int __cdecl SXDataLTCmpRva(const void* pv1, const void* pv2)
{
    const SXDataRecord* p1 = (const SXDataRecord*)pv1;
    const SXDataRecord* p2 = (const SXDataRecord*)pv2;
    if (*(unsigned long*)p1->pcon == *(unsigned long*)p2->pcon)
        return (int)(p1->ib - p2->ib);
    return (int)(*(unsigned long*)p1->pcon - *(unsigned long*)p2->pcon);
}

// @ 0x488dd0: drop records of discarded contributions and duplicates
void __stdcall MakeUniqueSXdata(bool fOptRef)
{
    for (unsigned int i = 0; i < g_rgsxdata.c; i++) {
        SXDataRecord* prec = &g_rgsxdata.rg[i];
        unsigned int fl = FLD(unsigned int, prec->pcon, 4);
        if ((fl >> 0xb & 1) != 0 || (prec->pcon != NULL && (fl & 0x4000) != 0) || (fOptRef && (fl & 0x2000) == 0))
            prec->pcon = NULL;
    }
    qsort(g_rgsxdata.rg, g_rgsxdata.c, sizeof(SXDataRecord), SXDataGTCmpPcon);
    if (g_rgsxdata.rg[0].pcon == NULL) {
        HeapFree(Heap::hheap, 0, g_rgsxdata.rg);
        g_rgsxdata.rg = NULL;
        g_rgsxdata.cAlloc = 0;
        g_rgsxdata.c = 0;
        return;
    }
    unsigned int cUnique = 1;
    for (unsigned int i = 1; i < g_rgsxdata.c; i++) {
        if (g_rgsxdata.rg[i].pcon == NULL)
            break;
        if (SXDataGTCmpPcon(&g_rgsxdata.rg[cUnique - 1], &g_rgsxdata.rg[i]) != 0)
            g_rgsxdata.rg[cUnique++] = g_rgsxdata.rg[i];
    }
    g_rgsxdata.setSize(cUnique);
}

// @ 0x488f20
void __stdcall UpdateSXdata(IMAGE* pimage)
{
    if (!IMG_fSafeSEH(pimage) || g_fSEHEmpty)
        return;

    if (fIncrDbFile) {
        // records from the previous link's modules that are not being re-linked
        for (unsigned int i = 0; i < IMG_cPextLocal(pimage); i++) {
            SXPextRecord* prec = &IMG_rgPextLocal(pimage)[i];
            if ((FLD(unsigned short, prec->pmod, 0xac) & 0x200) == 0) {
                if (!g_rgsxpext.setSize(g_rgsxpext.c + 1))
                    Fatal(NULL, LNK_OUTOFMEMORY);
                g_rgsxpext.rg[g_rgsxpext.c - 1] = *prec;
            }
        }
        for (unsigned int i = 0; i < IMG_cSXLocal(pimage); i++) {
            SXDataRecord* prec = &IMG_rgSXLocal(pimage)[i];
            if ((FLD(unsigned short, FLD(MOD*, prec->pcon, 0x10), 0xac) & 0x200) == 0) {
                if (!g_rgsxdata.setSize(g_rgsxdata.c + 1))
                    Fatal(NULL, LNK_OUTOFMEMORY);
                g_rgsxdata.rg[g_rgsxdata.c - 1] = *prec;
            }
        }
    }
    if (fINCR) {
        if (!((IncrHeapArray<SXDataRecord>*)&IMG_rgSXLocal(pimage))->setSize(g_rgsxdata.c))
            Fatal(NULL, LNK_OUTOFMEMORY);
        for (unsigned int i = 0; i < g_rgsxdata.c; i++)
            IMG_rgSXLocal(pimage)[i] = g_rgsxdata.rg[i];
        if (!((IncrHeapArray<SXPextRecord>*)&IMG_rgPextLocal(pimage))->setSize(g_rgsxpext.c))
            Fatal(NULL, LNK_OUTOFMEMORY);
    }

    // resolve the handler symbols to (contribution, offset) records
    for (unsigned int i = 0; i < g_rgsxpext.c; i++) {
        EXTERNAL* pext = g_rgsxpext.rg[i].pext;
        if (fINCR)
            IMG_rgPextLocal(pimage)[i] = g_rgsxpext.rg[i];
        if ((FLD(unsigned int, pext, 0) & 1) != 0) {
            bool fFunc;
            if (FLD(long, pext, 0xc) == -1 && (FLD(unsigned int, pext, 0) & 0x20) != 0)
                fFunc = false;
            else
                fFunc = (FLD(unsigned char, pext, 0x1a) & 1) != 0;
            AddSafeSEH(FLD(CON*, pext, 0x10), FLD(unsigned long, pext, 8), fFunc ? 0x8000 : 0);
        }
    }
    if (g_rgsxpext.rg != NULL) {
        HeapFree(Heap::hheap, 0, g_rgsxpext.rg);
        g_rgsxpext.rg = NULL;
    }
    g_rgsxpext.cAlloc = 0;
    g_rgsxpext.c = 0;

    MakeUniqueSXdata(IMG_fOptRef(pimage));
    if (g_rgsxdata.c == 0) {
        g_fSEHEmpty = true;
        return;
    }
    if (fIncrDbFile) {
        CON* pcon = IMG_pconSxdata(pimage);
        if (pcon == NULL || FLD(unsigned long, pcon, 8) < g_rgsxdata.c * 4)
            errInc = (ERRINC)0x17;
        else
            FLD(unsigned long, pcon, 0x1c) = FLD(unsigned long, pcon, 8) - g_rgsxdata.c * 4;
        return;
    }
    CON* pcon = pimage->PconNew(IMG_rgpmodLinker(pimage), IMG_rgpmodLinker(pimage), ".rdata$sxdata", 0x40000040, g_rgsxdata.c * 4);
    IMG_pconSxdata(pimage) = pcon;
    if (IMG_fOptRef(pimage))
        FLD(unsigned int, pcon, 4) |= 0x2000;
}

// @ 0x489270
void __stdcall UpdateSEHSymbols(IMAGE* pimage)
{
    if ((IMG_swFlags(pimage) & 0x2000000) != 0 && !IMG_fSafeSEHReq(pimage))
        return;
    if (fIncrDbFile && IMG_pmodSEH(pimage) != NULL && (FLD(unsigned char, IMG_pmodSEH(pimage), 0xac) & 1) == 0)
        ForceDoPass2PMOD(IMG_pmodSEH(pimage), true);
    if (g_pextSEHTable != NULL) {
        if (!g_fSEHEmpty) {
            FLD(CON*, g_pextSEHTable, 0x10) = IMG_pconSxdata(pimage);
        } else {
            FLD(long, g_pextSEHTable, 0xc) = -1;
            FLD(unsigned long, g_pextSEHTable, 8) = 0;
            FLD(CON*, g_pextSEHTable, 0x10) = NULL;
        }
    }
    if (g_pextSEHCount != NULL)
        FLD(unsigned long, g_pextSEHCount, 8) = g_rgsxdata.c;
}

// @ 0x4892f0: write the sorted handler rvas into .rdata$sxdata
void IMAGE::WriteSXdata()
{
    if (!IMG_fSafeSEH(this) || g_fSEHEmpty)
        return;
    FileSeek(FileWriteHandle, FLD(long, IMG_pconSxdata(this), 0xc), SEEK_SET);
    qsort(g_rgsxdata.rg, g_rgsxdata.c, sizeof(SXDataRecord), SXDataLTCmpRva);
    bool fFixups = fPdb && (IMG_dbgFlags(this) >> 1 & 1) != 0;
    unsigned long ibFixup = *(unsigned long*)IMG_pconSxdata(this);
    for (unsigned int i = 0; i < g_rgsxdata.c; i++) {
        unsigned long rva = g_rgsxdata.rg[i].ib + *(unsigned long*)g_rgsxdata.rg[i].pcon;
        FileWrite(FileWriteHandle, &rva, 4);
        if (fFixups) {
            SaveDebugFixup(7, g_rgsxdata.rg[i].w, ibFixup, rva);
            ibFixup += 4;
        }
    }
}

// @ 0x489420 (Array<SXDataRecord>::clear)
// @ 0x489450 (Array<SXPextRecord>::clear: the same template)
template<class T> void Array<T>::clear()
{
    if (rg != NULL) {
        HeapFree(Heap::hheap, 0, rg);
        rg = NULL;
    }
    c = 0;
    cAlloc = 0;
}

// @ 0x489480 (Array<SXDataRecord>::setSize)
// @ 0x489570 (Array<SXPextRecord>::setSize: the same template)
template<class T> int Array<T>::setSize(unsigned int cNew)
{
    const unsigned int cMax = 0xffffffffu / sizeof(T);
    if (cNew > cMax)
        return 0;
    T* rgNew = rg;
    unsigned int cAllocNew = cAlloc;
    if (cAlloc < cNew) {
        unsigned int cGrow = cAlloc * 3 >> 1;
        cAllocNew = cNew > cGrow ? cNew : cGrow;
        if (cAllocNew > cMax)
            cAllocNew = cMax;
        unsigned __int64 cb64 = (unsigned __int64)cAllocNew * sizeof(T);
        rgNew = (T*)HeapAlloc(Heap::hheap, 0, (cb64 >> 32) != 0 ? (size_t)-1 : (size_t)cb64);
        if (rgNew == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                rgNew[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
    }
    cAlloc = cAllocNew;
    rg = rgNew;
    c = cNew;
    return 1;
}

// @ 0x489650 (IncrHeapArray<SXPextRecord>::setSize)
// @ 0x4896e0 (IncrHeapArray<SXDataRecord>::setSize: the same template)
template<class T> int IncrHeapArray<T>::setSize(unsigned int cNew)
{
    if (cAlloc < cNew) {
        unsigned int cAllocNew = cAlloc * 3 >> 1;
        if (cAllocNew < cNew)
            cAllocNew = cNew;
        unsigned __int64 cb64 = (unsigned __int64)cAllocNew * sizeof(T);
        T* rgNew = (T*)Malloc((cb64 >> 32) != 0 ? (unsigned int)-1 : (unsigned int)cb64);
        if (rgNew == NULL)
            return 0;
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                rgNew[i] = rg[i];
            if (!fINCR)
                HeapFree(Heap::hheap, 0, rg);
        }
        rg = rgNew;
        cAlloc = cAllocNew;
    }
    c = cNew;
    return 1;
}

template class Array<SXDataRecord>;
template class Array<SXPextRecord>;
template class IncrHeapArray<SXDataRecord>;
template class IncrHeapArray<SXPextRecord>;
