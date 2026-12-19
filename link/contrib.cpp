// contrib.obj (link.exe 0x426940..0x428545): the linker's contribution bookkeeping. Linker-defined module and
// library, sections (SEC), groups (GRP), contributions (CON), modules (MOD) and libraries (LIB) of the image:
// creating, finding, merging and ordering them, the ENM_* enumerators' FNext functions, and the pconcil Map.
// Status: contrib.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif
#define AT(off, T, n) struct { char _p_##n[off]; T n; };
#define AT0(T, n) T n;
#pragma warning(disable: 4201)

struct SEC; struct GRP; struct CON; struct MOD; struct LIB; struct LIBS; struct LMOD; struct SECS;
class IMAGE; class ENM_LIB; class ENM_MOD; class ENM_SEC; class ENM_GRP; class ENM_CON;

template<class K, class V, class H> class Map;
template<class T, int A, int B> class LHashClass2 { };
typedef LHashClass2<void*, 7, 3> LHash;

template<class T> class Array {             // growable vector (image.obj / cmaptoken.obj)
public:
    T* rg;                                  // 0x00
    unsigned int c;                         // 0x04 elements in use
    unsigned int cAlloc;                    // 0x08 allocated
    int setSize(unsigned int n);
};

class ISet {                                // growable bit set (cmaptoken.obj)
public:
    unsigned long* rg;                      // 0x00
    unsigned long cdw;                      // 0x04 dwords in use
    unsigned long cAlloc;                   // 0x08
private:
    int ensureRoomFor(unsigned int i);      // 0x422a00
    template<class K, class V, class H> friend class Map;
    LTCG_ROOTS;
};

// open hash map: keys, values, live and deleted bit sets (0x34 bytes). Only the CON -> MOD instantiation is here.
template<class K, class V, class H> class Map {
public:
    Map(unsigned int cInit);                // 0x4283c0
    ~Map();                                 // 0x47a170 (one body for every instantiation)
    int add(K k, V v);                      // 0x4281c0
    int transfer(K k, V* pv);               // 0x4284b0
    void swap(Map& m);                      // 0x45f9f0 (ICF)
    Array<K> rgKey;                         // 0x00
    Array<V> rgVal;                         // 0x0c
    ISet isetUsed;                          // 0x18 slot holds a key
    ISet isetDeleted;                       // 0x24 slot was deleted (the probe continues)
    unsigned int cUsed;                     // 0x30
protected:
    int grow();                             // 0x428280
    int find(K k, unsigned int* pi) const;  // 0x47xxxx (ICF with every other Map::find)
    LTCG_ROOTS;
};
template<class K, class V, class H> class EnumMap {
public:
    EnumMap(Map<K, V, H>& m) : pmap(&m), i(-1) { }
    virtual int next();
    virtual void release();
    Map<K, V, H>* pmap;                     // 0x04
    int i;                                  // 0x08
};

struct SEC {                                // section of the image (0x3c bytes)
    char* szName;                           // 0x00 UTF-8 name
    SEC* psecNext;                          // 0x04
    SEC* psecMerge;                         // 0x08 section this one was merged into (/MERGE), or NULL
    GRP* pgrpHead;                          // 0x0c groups, sorted by name
    union {
        short isec;                         // 0x10 section number (1-based)
        char pad10[4];
    };
    char pad14[0x2c - 0x14];
    unsigned long flags;                    // 0x2c current characteristics (0x200: removed)
    unsigned long flagsOrig;                // 0x30 characteristics as processed at creation
    unsigned long cbAlign;                  // 0x34 alignment limit (0: image default)
    char pad38[4];
};
struct SECS {                               // list of sections: IMAGE+0x234
    SEC* psecFirst;                         // 0x00
    SEC** ppsecLast;                        // 0x04 slot to store the next section in
};
struct GRP {                                // group of contributions inside a section (0x2c bytes)
    char* szName;                           // 0x00
    SEC* psecOrig;                          // 0x04 section as the object file named it
    SEC* psec;                              // 0x08 section after merging
    GRP* pgrpNext;                          // 0x0c
    CON* pconHead;                          // 0x10
    CON* pconTail;                          // 0x14
    unsigned long ccon;                     // 0x18 contributions
    char pad1c[0x28 - 0x1c];
    unsigned short wAlign;                  // 0x28 largest alignment seen
    char pad2a[2];
};
struct CON {                                // contribution (0x40 bytes; 0x54 with /ICF or /OPT:REF)
    unsigned long rva;                      // 0x00
    unsigned long flags;                    // 0x04 characteristics (bit 3: no alignment)
    unsigned long cb;                       // 0x08
    char pad0c[4];
    MOD* pmod;                              // 0x10
    GRP* pgrp;                              // 0x14
    CON* pconNext;                          // 0x18
    char pad1c[0x3c - 0x1c];
    CON* pconAlias;                         // 0x3c
};
struct LMOD {                               // list of modules
    MOD* pmod;                              // 0x00
    LMOD* plmodNext;                        // 0x04
};
struct MOD {                                // input module (0xc8 bytes)
    union {
        const wchar_t* szFile;              // 0x00 object file: its path
        unsigned long ibMember;             // 0x00 archive member: header offset
    };
    unsigned long cbMember;                 // 0x04 archive member: size
    const wchar_t* szName;                  // 0x08
    char pad0c[0x68 - 0x0c];
    unsigned long ccon;                     // 0x68 contributions created so far
    char pad6c[0x98 - 0x6c];
    LIB* plib;                              // 0x98
    CON* rgcon;                             // 0x9c contribution array (preallocated)
    MOD* pmodNext;                          // 0xa0
    char padA4[0xac - 0xa4];
    unsigned short wFlags;                  // 0xac 0x400: another module of the same name; 0x800: linker defined
    char padAe[0xbc - 0xae];
    unsigned long ccontribAlloc;            // 0xbc contributions the array holds
    char padC0;                             // 0xc0 [set to 1 for the linker's own module]
    char padC1[7];
    void __cdecl Warning(unsigned int msg, ...) const;      // 0x47f3d0
    void __cdecl PostNote(unsigned int msg, ...) const;     // 0x47f2c0
    void __cdecl Fatal(unsigned int msg, ...) const;        // 0x47f230
};
struct LIBMBR {                             // per-member record a library keeps (0x5c+ bytes)
    char pad00[0x0c];
    void* pv0c;
    char pad10[0x08];
    void* pv18;
    char pad1c[4];
    void* pv20;
    char pad24[4];
    void* pv28;
    void* pv2c;
    char pad30[0x48 - 0x30];
    void* pv48;
    char pad4c[0x58 - 0x4c];
    void* pv58;
};
struct LIB {                                // input library (0x50 bytes)
    const wchar_t* szName;                  // 0x00 (NULL: the pseudo library of the object files)
    LIBMBR** rgpmbr;                        // 0x04 member records
    unsigned long cAlloc;                   // 0x08
    unsigned long cmbr;                     // 0x0c
    char pad10;                             // 0x10 byte, set to 1
    char pad11[3];
    unsigned long dw14;                     // 0x14
    char pad18[4];
    void* pv1c;                             // 0x1c
    void* pv20;                             // 0x20
    void* pv24;                             // 0x24
    void* pv28;                             // 0x28
    void* pv2c;                             // 0x2c
    unsigned long flags;                    // 0x30 0x10: pseudo library of object files (MOD::szFile is a path)
    char pad34[0x40 - 0x34];
    MOD* pmodFirst;                         // 0x40
    LIB* plibNext;                          // 0x44
    unsigned long dw48;                     // 0x48
    unsigned long dw4c;                     // 0x4c
    MOD* PmodFind(const wchar_t* sz, unsigned long ib);     // 0x427de0
};
struct LIBS {                               // the image's list of libraries (IMAGE+0x23c)
    LIB* plibFirst;                         // 0x00
    LIB** pplibLast;                        // 0x04 slot to store the next library in
    unsigned char f08;                      // 0x08
    char pad09[3];
    unsigned long dw0c;                     // 0x0c
};
struct JmpTblMgr {                          // incr.obj
    char pad0[4];
    CON* pconCur;                           // 0x04
    char pad8[0x404 - 8];
    unsigned long cTbl;                     // 0x404
};

class ENM_LIB {                             // enumerator over the libraries
public:
    bool (__stdcall* pfnNext)(ENM_LIB*);    // 0x00
    void (__stdcall* pfnEnd)(ENM_LIB*);     // 0x04
    LIB* plib;                              // 0x08 current
    LIB* plibFirst;                         // 0x0c
};
class ENM_MOD {                             // enumerator over the modules of a library
public:
    bool (__stdcall* pfnNext)(ENM_MOD*);    // 0x00
    void (__stdcall* pfnEnd)(ENM_MOD*);     // 0x04
    MOD* pmod;                              // 0x08 current
    LIB* plib;                              // 0x0c
};
class ENM_SEC {                             // enumerator over the sections
public:
    bool (__stdcall* pfnNext)(ENM_SEC*);    // 0x00
    void (__stdcall* pfnEnd)(ENM_SEC*);     // 0x04
    SEC* psec;                              // 0x08 current
    SEC* psecFirst;                         // 0x0c
};
class ENM_GRP {                             // enumerator over the groups of a section
public:
    bool (__stdcall* pfnNext)(ENM_GRP*);    // 0x00
    void (__stdcall* pfnEnd)(ENM_GRP*);     // 0x04
    GRP* pgrp;                              // 0x08 current
    SEC* psec;                              // 0x0c
};
class ENM_CON {                             // enumerator over the contributions of a group
public:
    bool (__stdcall* pfnNext)(ENM_CON*);    // 0x00
    void (__stdcall* pfnEnd)(ENM_CON*);     // 0x04
    CON* pcon;                              // 0x08 current
    GRP* pgrp;                              // 0x0c
};

class IMAGE {
public:
    union {
        char _size[0x3d8];
        AT(0x040, unsigned short, wMachine)
        AT(0x074, unsigned long, cbSecAlign)            // default section alignment
        AT(0x155, bool, fLtcg)                          // keep the CON -> MOD map
        AT(0x161, bool, fIcf)
        AT(0x162, bool, fOptRef)
        AT(0x234, SECS, secs)
        AT(0x23c, LIBS, libs)
        AT(0x354, JmpTblMgr*, pjmptbl)
        AT(0x37c, MOD*, pmodLinker)                     // the linker-defined module
        AT(0x3cc, unsigned long, csec)
        AT(0x3d0, LHEAPV*, plheapv)                     // virtual heap of the records
        AT(0x3d4, LHEAPV*, plheapvCon)                  // virtual heap of the contributions
    };
    void ContribInit(void);                                     // 0x4269a0
    GRP* PgrpNew(const char* szGrp, SEC* psec, SEC* psecOrig);  // 0x426bf0
    CON* PconFirstJmpTbl(void);                                 // 0x426d70
    CON* PconNew(MOD* pmod, MOD* pmodOrig, const char* szSec, unsigned long flags, unsigned long cb);  // 0x426d70
    void PmodUncreate(MOD* pmod);                               // 0x426fe0
    MOD* PmodNew(const wchar_t* szFile, const wchar_t* szName, unsigned long ib, LIB* plib, bool* pfNew,
                 unsigned long cb);                             // 0x4270a0
    LIB* PlibNew(const wchar_t* sz, unsigned long);             // 0x427130
    static unsigned long __stdcall ProcessSectionFlags(const char* sz, unsigned long flags, unsigned long wMachine);
    SEC* PsecFind(MOD* pmod, const char* sz, unsigned long flags, bool* pfNoMatch);     // 0x427490
    SEC* PsecFindFlags(unsigned long flagsMask, unsigned long flags);                   // 0x4274e0
    SEC* PsecFindGrp(MOD* pmod, const char* szGrp, unsigned long flags);                // 0x427510
    SEC* PsecFindIsec(int isec);                                // 0x4275a0
    SEC* PsecFindNoFlags(const char* sz);                       // 0x4275f0
    SEC* PsecFindNoMerge(MOD* pmod, const char* sz, unsigned long flags, bool* pfNoMatch);  // 0x427650
    SEC* PsecNew(MOD* pmod, const char* sz, unsigned long flags);                       // 0x427760
    SEC* PsecNewNoMerge(MOD* pmod, const char* sz, unsigned long flags);                // 0x4277b0
private:
    MOD* PmodCreate(const wchar_t* szFile, const wchar_t* szName, unsigned long ib, LIB* plib, unsigned long cb);   // 0x426f40
    LTCG_ROOTS;
};

// frees a heap-allocated wide string at scope exit (the EH state in PsecFindNoMerge, MergePsec)
struct WszFree {
    wchar_t* p;
    WszFree(wchar_t* q) : p(q) { }
    ~WszFree() { HeapFree(Heap::hheap, 0, p); }
};

// other modules
unsigned long __stdcall RvaAlign(unsigned long rva, unsigned long flags);               // 0x492ce0 (shared.obj)
LIB* __stdcall PlibFind(const wchar_t* sz, LIB* plib, bool fBase);                      // 0x427cb0 (below)

// globals (PDB publics, owner module in brackets); `fPdb`, `fTest`, `fINCR`, `fIncrDbFile` come from link.h
extern bool fImageMappedAsFile;                                                         // 0x4a5a6d
extern SEC* psecGpData;                                                                 // 0x4a5ee0
extern Map<CON*, MOD*, LHash>* g_pmpCILPconPmod;                                        // 0x4a5a20
extern struct _IMAGE_SECTION_HEADER* GlobalImgSecHdr;                                   // 0x4b2b28
extern unsigned long cGlobalRgciCon;                                                    // 0x4b2b30

// file-local data of contrib.obj
static char szSecTrunc[0x21];                                                           // 0x4b3578 section name up to '$'
static SEC* psecIsecCache;                                                              // 0x4b32ec last PsecFindIsec result
static LMOD* plmodList;                                                                 // 0x4b2868 FreeModList's list head

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------------

// @ 0x00426940
// regs: eax = cMin
// Grows the global array of section headers (ARRAY of IMAGE_SECTION_HEADER, 0x28 bytes each) to at least cMin + 500.
void __stdcall ReallocRgci(unsigned long cMin)
{
    if (cMin < cGlobalRgciCon + 500)
        cMin = cGlobalRgciCon + 500;
    if (GlobalImgSecHdr != NULL)
        VirtualFree(GlobalImgSecHdr, 0, MEM_RELEASE);
    _IMAGE_SECTION_HEADER* p = (_IMAGE_SECTION_HEADER*)VirtualAlloc(NULL, cMin * sizeof(_IMAGE_SECTION_HEADER),
                                                                    MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (p == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    cGlobalRgciCon = cMin;
    GlobalImgSecHdr = p;
}

// @ 0x004269a0
// regs: ebx = this
// Creates the linker-defined module and its library (the "owner" of linker-made contributions).
void IMAGE::ContribInit(void)
{
    if (fINCR) {
        MOD* pmod = (MOD*)Malloc(sizeof(MOD));
        memset(pmod, 0, sizeof(MOD));
        pmodLinker = pmod;
        pmodLinker->plib = (LIB*)Calloc(1, sizeof(LIB));
    } else {
        pmodLinker = (MOD*)PvAllocVirtHeap(&plheapv, sizeof(MOD));
        pmodLinker->plib = (LIB*)PvAllocVirtHeap(&plheapv, sizeof(LIB));
    }
    pmodLinker->szName = Strdup(L" linker defined module");
    pmodLinker->plib->szName = Strdup(L" linker defined library");
    pmodLinker->padC0 = 1;
    pmodLinker->wFlags |= 0x800;
}

// @ 0x00426b10
// regs: edx = psec
// The section a (possibly merged) section ended up in; a merge cycle is fatal.
SEC* __stdcall PsecApplyMergePsec(SEC* psec)
{
    if (psec == NULL)
        return NULL;
    SEC* p = psec;
    while (p->psecMerge != NULL) {
        p = p->psecMerge;
        if (p == psec)
            Fatal(NULL, 0x479, WszDupUtf8(psec->szName));
    }
    return p;
}

// @ 0x00426b50
// regs: edx = psec, esi = scratch, edi = scratch; ret 4
GRP* __stdcall PgrpFind(SEC* psec, const char* szName)
{
    SEC* psecEff = PsecApplyMergePsec(psec);
    GRP* pgrp = NULL;
    for (;;) {
        pgrp = (pgrp == NULL) ? psecEff->pgrpHead : pgrp->pgrpNext;
        if (pgrp == NULL)
            return NULL;
        if (strcmp(pgrp->szName, szName) == 0)
            return pgrp;
    }
}

// @ 0x00426bf0
// regs: eax = psec, ecx = szGrp; ret 8
GRP* IMAGE::PgrpNew(const char* szGrp, SEC* psec, SEC* psecOrig)
{
    GRP* pgrp = PgrpFind(psec, szGrp);
    if (pgrp == NULL) {
        if (!fINCR)
            pgrp = (GRP*)PvAllocVirtHeap(&plheapv, sizeof(GRP));
        else
            pgrp = (GRP*)Calloc(1, sizeof(GRP));
        pgrp->szName = Strdup(szGrp);
        pgrp->psecOrig = psecOrig != NULL ? psecOrig : psec;
        pgrp->psec = psec;
        pgrp->wAlign = 1;
        GRP** ppgrp = &psec->pgrpHead;
        GRP* pgrpCur = *ppgrp;
        while (pgrpCur != NULL) {
            if (strcmp(pgrp->szName, pgrpCur->szName) < 0)
                break;
            ppgrp = &pgrpCur->pgrpNext;
            pgrpCur = *ppgrp;
        }
        *ppgrp = pgrp;
        pgrp->pgrpNext = pgrpCur;
    }
    return pgrp;
}

// @ 0x00426cb0
// regs: eax = szGrp, ecx = psecFrom; ret 4
// Moves the group named szGrp from section psecFrom to psecTo (keeping psecTo's group list sorted).
void __stdcall MovePgrp(const char* szGrp, SEC* psecFrom, SEC* psecTo)
{
    GRP* pgrp = PgrpFind(psecFrom, szGrp);
    if (pgrp != NULL) {
        GRP** ppgrp = &psecFrom->pgrpHead;
        GRP* pgrpCur = *ppgrp;
        while (pgrpCur != pgrp && pgrpCur != NULL) {
            ppgrp = &pgrpCur->pgrpNext;
            pgrpCur = *ppgrp;
        }
        *ppgrp = pgrp->pgrpNext;
        SEC* psecEff = PsecApplyMergePsec(psecTo);
        ppgrp = &psecEff->pgrpHead;
        pgrpCur = *ppgrp;
        while (pgrpCur != NULL) {
            if (strcmp(pgrp->szName, pgrpCur->szName) < 0)
                break;
            ppgrp = &pgrpCur->pgrpNext;
            pgrpCur = *ppgrp;
        }
        *ppgrp = pgrp;
        pgrp->pgrpNext = pgrpCur;
        pgrp->psec = psecEff;
    }
}

// @ 0x00426d50
// regs: eax = this
CON* IMAGE::PconFirstJmpTbl(void)
{
    if (pjmptbl->cTbl != 0)
        return pjmptbl->pconCur;
    return NULL;
}

// @ 0x00426d70
// regs: eax = pmod, edi = ...; the original passes `this` on the stack; ret 20
// A new contribution of pmod in section szSec (name cut at '$'), flags and size cb.
CON* IMAGE::PconNew(MOD* pmod, MOD* pmodOrig, const char* szSec, unsigned long flags, unsigned long cb)
{
    strncpy_s(szSecTrunc, sizeof(szSecTrunc), szSec, _TRUNCATE);
    char* pch = strchr(szSecTrunc, '$');
    if (pch != NULL)
        *pch = '\0';
    SEC* psec;
    if (fIncrDbFile && wMachine == 0x200 && memcmp(szSec, ".idata$5", 9) == 0)
        psec = psecGpData;
    else
        psec = PsecNewNoMerge(pmod, szSecTrunc, flags);
    SEC* psecEff = PsecApplyMergePsec(psec);
    GRP* pgrp = PgrpNew(szSec, psecEff, psec);
    CON* pcon;
    if (pmod->ccon < pmod->ccontribAlloc) {
        pcon = pmod->rgcon + pmod->ccon;
    } else {
        unsigned int cbCon = 0x40;
        if (fOptRef || fIcf)
            cbCon = 0x54;
        if (!fINCR)
            pcon = (CON*)PvAllocVirtHeap(&plheapvCon, cbCon);
        else
            pcon = (CON*)Calloc(1, cbCon);
    }
    pmod->ccon++;
    pgrp->ccon++;
    pcon->cb = cb;
    pcon->pconAlias = NULL;
    pcon->pgrp = pgrp;
    pcon->flags = flags;
    pcon->pmod = pmod;
    unsigned long cbAlign = 1;
    if (!(flags & 8))
        cbAlign = RvaAlign(1, flags);
    unsigned long cbAlignMax = psecEff->cbAlign;
    if (cbAlignMax == 0)
        cbAlignMax = cbSecAlign;
    if (cbAlignMax < cbAlign)
        pmod->Fatal(0x48c, pmod->ccon, cbAlign);
    if (pgrp->wAlign < (unsigned short)cbAlign)
        pgrp->wAlign = (unsigned short)cbAlign;
    if (!fIncrDbFile) {
        if (pgrp->pconTail != NULL)
            pgrp->pconTail->pconNext = pcon;
        else
            pgrp->pconHead = pcon;
        pgrp->pconTail = pcon;
        if (pmod != pmodOrig && fLtcg)
            g_pmpCILPconPmod->add(pcon, pmodOrig);
    }
    return pcon;
}

// @ 0x00426f40
// regs: ebx = plib; ret 20
MOD* IMAGE::PmodCreate(const wchar_t* szFile, const wchar_t* szName, unsigned long ib, LIB* plib, unsigned long cb)
{
    MOD* pmod;
    if (fINCR) {
        pmod = (MOD*)Malloc(sizeof(MOD));
        memset(pmod, 0, sizeof(MOD));
    } else {
        pmod = (MOD*)PvAllocVirtHeap(&plheapv, sizeof(MOD));
    }
    pmod->plib = plib;
    pmod->pmodNext = plib->pmodFirst;
    plib->pmodFirst = pmod;
    if (szName != NULL)
        pmod->szName = Strdup(szName);
    if (szFile != NULL) {
        pmod->szFile = Strdup(szFile);
        return pmod;
    }
    pmod->ibMember = ib;
    pmod->cbMember = cb;
    return pmod;
}

// @ 0x00426fe0
// regs: ebx = pmod
void IMAGE::PmodUncreate(MOD* pmod)
{
    if ((pmod->plib->flags & 0x10) && pmod->szFile != NULL) {
        if (fINCR)
            Free((void*)pmod->szFile, (wcslen(pmod->szFile) + 1) * sizeof(wchar_t));
        else
            HeapFree(Heap::hheap, 0, (void*)pmod->szFile);
    }
    if (pmod->szName != NULL) {
        if (!fINCR)
            HeapFree(Heap::hheap, 0, (void*)pmod->szName);
        else
            Free((void*)pmod->szName, (wcslen(pmod->szName) + 1) * sizeof(wchar_t));
    }
    pmod->plib->pmodFirst = pmod->pmodNext;
    if (fINCR)
        Free(pmod, sizeof(MOD));
}

// @ 0x004270a0
// regs: eax = pfNew, ecx = ib; ret 16
MOD* IMAGE::PmodNew(const wchar_t* szFile, const wchar_t* szName, unsigned long ib, LIB* plib, bool* pfNew,
                    unsigned long cb)
{
    MOD* pmod = plib->PmodFind(szName, ib);
    if (pfNew != NULL)
        *pfNew = (pmod == NULL);
    if (pmod == NULL) {
        MOD* pmodSame = NULL;
        if (fPdb && ib != 0) {
            for (pmodSame = plib->pmodFirst; pmodSame != NULL; pmodSame = pmodSame->pmodNext) {
                if (lstrcmpiW(szName, pmodSame->szName) == 0)
                    break;
            }
        }
        pmod = PmodCreate(szFile, szName, ib, plib, cb);
        if (pmodSame != NULL) {
            pmod->wFlags |= 0x400;
            pmodSame->wFlags |= 0x400;
        }
    }
    return pmod;
}

// @ 0x00427130
// ret 8: the second parameter is unused
LIB* IMAGE::PlibNew(const wchar_t* sz, unsigned long)
{
    LIB* plib = PlibFind(sz, libs.plibFirst, false);
    if (plib == NULL) {
        if (!fINCR)
            plib = (LIB*)PvAllocVirtHeap(&plheapv, sizeof(LIB));
        else
            plib = (LIB*)Calloc(1, sizeof(LIB));
        if (sz == NULL)
            plib->szName = NULL;
        else
            plib->szName = Strdup(sz);
        plib->dw14 = 0;
        plib->pmodFirst = NULL;
        plib->plibNext = NULL;
        plib->dw48 = 0;
        plib->dw4c = 0;
        plib->cAlloc = 5;
        plib->cmbr = 0;
        plib->rgpmbr = (LIBMBR**)HeapAlloc(Heap::hheap, 0, 5 * sizeof(LIBMBR*));
        if (plib->rgpmbr == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        plib->pad10 = 1;
        *libs.pplibLast = plib;
        libs.pplibLast = &plib->plibNext;
    }
    return plib;
}

// @ 0x004271f0
// Frees every library's member records and resets the list.
void __stdcall FreePLIB(LIBS* plibs)
{
    LIB* plibPrev = NULL;
    for (;;) {
        LIB* plib = (plibPrev != NULL) ? plibPrev->plibNext : plibs->plibFirst;
        if (plib == NULL)
            break;
        HeapFree(Heap::hheap, 0, plib->pv1c);
        HeapFree(Heap::hheap, 0, plib->pv20);
        HeapFree(Heap::hheap, 0, plib->pv24);
        HeapFree(Heap::hheap, 0, plib->pv28);
        HeapFree(Heap::hheap, 0, plib->pv2c);
        for (int i = 0; i < (int)plib->cmbr; i++) {
            LIBMBR* pmbr = plib->rgpmbr[i];
            if (pmbr != NULL) {
                HeapFree(Heap::hheap, 0, pmbr->pv0c);
                HeapFree(Heap::hheap, 0, pmbr->pv48);
                HeapFree(Heap::hheap, 0, pmbr->pv18);
                HeapFree(Heap::hheap, 0, pmbr->pv20);
                HeapFree(Heap::hheap, 0, pmbr->pv28);
                HeapFree(Heap::hheap, 0, pmbr->pv2c);
                HeapFree(Heap::hheap, 0, pmbr->pv58);
                HeapFree(Heap::hheap, 0, pmbr);
            }
        }
        HeapFree(Heap::hheap, 0, plib->rgpmbr);
        plib->rgpmbr = NULL;
        plib->cAlloc = 0;
        plib->cmbr = 0;
        plibPrev = plib;
    }
    plibs->plibFirst = NULL;
    plibs->dw0c = 0;
    plibs->pplibLast = &plibs->plibFirst;
    plibs->f08 = 0;
}

// @ 0x00427340
// regs: eax = flags, edx = sz, ebx = wMachine
// The characteristics a section of this name and these object-file flags gets in the image.
unsigned long __stdcall IMAGE::ProcessSectionFlags(const char* sz, unsigned long flags, unsigned long wMachine)
{
    unsigned long f = flags & 0xfe0feff7;
    if (flags & 0x20000)
        f = flags & 0xfe0deff7;
    if (memcmp(sz, ".debug", 7) == 0)
        f |= 0x2000000;
    if (fImageMappedAsFile && (char)f < 0)
        f = (f & 0xffffff7f) | 0x40;
    if ((f & 0x1e0) == 0)
        f |= 0x40;
    if (f == 0xc0000040 && sz[0] == '.' && sz[1] == 'C' && sz[2] == 'R' && sz[3] == 'T' && sz[4] == '\0') {
        switch (wMachine) {
        case 0x14c: case 0x166: case 0x1a6: case 0x1c0: case 0x1c2:
        case 0x266: case 0x366: case 0x466:
            f = 0x40000040;
            break;
        }
    }
    if ((f & 0xe0000000) == 0) {
        if (f & 0x20)
            return f | 0x60000000;
        f |= 0xc0000000;
    }
    return f;
}

// @ 0x00427490
// regs: eax = pmod?, ecx = flags, edx; ret 4
SEC* IMAGE::PsecFind(MOD* pmod, const char* sz, unsigned long flags, bool* pfNoMatch)
{
    SEC* psec = PsecFindNoMerge(pmod, sz, flags, NULL);
    if (psec == NULL)
        return NULL;
    SEC* p = psec;
    while (p->psecMerge != NULL) {
        p = p->psecMerge;
        if (p == psec)
            Fatal(NULL, 0x479, WszDupUtf8(psec->szName));
    }
    return p;
}

// @ 0x004274e0
// regs: ecx = this
// The first section that is code, readable and writable (flags 0x60000020 all set).
SEC* IMAGE::PsecFindFlags(unsigned long flagsMask, unsigned long flags)
{
    SEC* psecPrev = NULL;
    SEC* psec;
    do {
        psec = secs.psecFirst;
        if (psecPrev != NULL)
            psec = psecPrev->psecNext;
        if (psec == NULL)
            break;
        psecPrev = psec;
    } while ((psec->flagsOrig & 0x60000020) != 0x60000020);
    return psec;
}

// @ 0x00427510
// regs: eax = pmod; ret 8
// The section psec named szGrp's section holds a group of the name, else the first section with such a group.
SEC* IMAGE::PsecFindGrp(MOD* pmod, const char* szGrp, unsigned long flags)
{
    strncpy_s(szSecTrunc, sizeof(szSecTrunc), szGrp, _TRUNCATE);
    char* pch = strchr(szSecTrunc, '$');
    if (pch != NULL)
        *pch = '\0';
    SEC* psec = PsecFind(pmod, szSecTrunc, flags, NULL);
    if (psec == NULL || PgrpFind(psec, szGrp) == NULL) {
        SEC* psecPrev = NULL;
        do {
            psec = secs.psecFirst;
            if (psecPrev != NULL)
                psec = psecPrev->psecNext;
            if (psec == NULL)
                break;
            psecPrev = psec;
        } while (PgrpFind(psec, szGrp) == NULL);
    }
    return psec;
}

// @ 0x004275a0
// regs: edx = isec; ret 4: this on the stack
SEC* IMAGE::PsecFindIsec(int isec)
{
    if (isec <= 0)
        return NULL;
    if (psecIsecCache == NULL || psecIsecCache->isec != isec) {
        SEC* psecPrev = NULL;
        do {
            psecIsecCache = secs.psecFirst;
            if (psecPrev != NULL)
                psecIsecCache = psecPrev->psecNext;
            if (psecIsecCache == NULL)
                break;
            psecPrev = psecIsecCache;
        } while (psecIsecCache->isec != isec);
    }
    return psecIsecCache;
}

// @ 0x004275f0
// regs: ecx = this, esi = sz
// First section of this name whose flags don't have 0x200 (removed).
SEC* IMAGE::PsecFindNoFlags(const char* sz)
{
    SEC* psecPrev = NULL;
    for (;;) {
        SEC* psec;
        do {
            psec = secs.psecFirst;
            if (psecPrev != NULL)
                psec = psecPrev->psecNext;
            if (psec == NULL)
                return NULL;
            psecPrev = psec;
        } while (psec->flags & 0x200);
        if (strcmp(psec->szName, sz) == 0)
            return psec;
    }
}

// @ 0x00427650
// First section of this name whose characteristics agree with flags. *pfNoMatch: a section of the name exists but none
// agrees. Without pfNoMatch the mismatch is warned about (0xfee).
SEC* IMAGE::PsecFindNoMerge(MOD* pmod, const char* sz, unsigned long flags, bool* pfNoMatch)
{
    unsigned long f = ProcessSectionFlags(sz, flags, wMachine);
    bool fNoMatch = false;
    SEC* psecPrev = NULL;
    SEC* psec;
    for (;;) {
        psec = secs.psecFirst;
        if (psecPrev != NULL)
            psec = psecPrev->psecNext;
        if (psec == NULL)
            break;
        psecPrev = psec;
        if (strcmp(psec->szName, sz) == 0) {
            if (f == psec->flagsOrig || (f & 0xffffffbf) == (psec->flagsOrig & 0xdfffffdf))
                break;
            if ((psec->flags & 0x200) == 0)
                fNoMatch = true;
        }
    }
    if (pfNoMatch == NULL) {
        if (fNoMatch && psec == NULL) {
            WszFree wsz(WszDupUtf8(sz));
            pmod->Warning(0xfee, wsz.p, flags);
        }
    } else {
        *pfNoMatch = fNoMatch;
    }
    return psec;
}

// @ 0x00427760
// regs: eax = pmod, ecx = this, edx = sz
SEC* IMAGE::PsecNew(MOD* pmod, const char* sz, unsigned long flags)
{
    SEC* psec = PsecNewNoMerge(pmod, sz, flags);
    if (psec == NULL)
        return NULL;
    SEC* p = psec;
    while (p->psecMerge != NULL) {
        p = p->psecMerge;
        if (p == psec)
            Fatal(NULL, 0x479, WszDupUtf8(psec->szName));
    }
    return p;
}

// @ 0x004277b0
// regs: eax = pmod; ret 12
SEC* IMAGE::PsecNewNoMerge(MOD* pmod, const char* sz, unsigned long flags)
{
    SEC* psec = PsecFindNoMerge(pmod, sz, flags, NULL);
    if (psec == NULL) {
        unsigned long f = ProcessSectionFlags(sz, flags, wMachine);
        if (!fINCR)
            psec = (SEC*)PvAllocVirtHeap(&plheapv, 0x3c);
        else
            psec = (SEC*)Calloc(1, 0x3c);
        psec->szName = Strdup(sz);
        psec->flags = f;
        psec->flagsOrig = f;
        psec->pgrpHead = NULL;
        psec->psecMerge = NULL;
        *secs.ppsecLast = psec;
        csec++;
        secs.ppsecLast = &psec->psecNext;
    }
    return psec;
}

// @ 0x00427850
// Merges section psecFrom into psecTo (/MERGE): moves its groups, merging the two sorted lists.
void __stdcall MergePsec(MOD* pmod, SEC* psecFrom, SEC* psecTo)
{
    if (psecFrom->psecMerge == NULL) {
        if (fTest) {
            WszFree wszTo(WszDupUtf8(psecTo->szName));
            WszFree wszFrom(WszDupUtf8(psecFrom->szName));
            pmod->PostNote(0x1798, wszFrom.p, psecFrom->flags, wszTo.p, psecTo->flags);
        }
        SEC* psecEff = PsecApplyMergePsec(psecTo);
        GRP** ppgrp = &psecEff->pgrpHead;
        GRP* pgrpTo = psecEff->pgrpHead;
        GRP* pgrpFrom = psecFrom->pgrpHead;
        for (;;) {
            while (pgrpFrom != NULL) {
                if (pgrpTo != NULL && strcmp(pgrpFrom->szName, pgrpTo->szName) >= 0)
                    break;
                pgrpFrom->psec = psecEff;
                GRP* pgrpNext = pgrpFrom->pgrpNext;
                *ppgrp = pgrpFrom;
                ppgrp = &pgrpFrom->pgrpNext;
                pgrpFrom = pgrpNext;
            }
            if (pgrpTo == NULL)
                break;
            GRP* pgrpNext = pgrpTo->pgrpNext;
            *ppgrp = pgrpTo;
            ppgrp = &pgrpTo->pgrpNext;
            pgrpTo = pgrpNext;
        }
        *ppgrp = NULL;
        psecFrom->pgrpHead = NULL;
        psecFrom->psecMerge = psecTo;
    } else if (psecFrom->psecMerge != psecTo) {
        WszFree wszTo(WszDupUtf8(psecTo->szName));
        WszFree wszOld(WszDupUtf8(psecFrom->psecMerge->szName));
        WszFree wszFrom(WszDupUtf8(psecFrom->szName));
        pmod->Warning(0x109d, wszFrom.p, wszOld.p, wszTo.p);
    }
}

// @ 0x00427a30
// regs: esi = psecFrom, edi = psecTo
// Appends psecFrom's groups to psecTo's (no sorting) and records the merge.
void __stdcall AppendPsec(SEC* psecFrom, SEC* psecTo)
{
    SEC* p = psecFrom;
    if (psecFrom != NULL) {
        while (p->psecMerge != NULL) {
            p = p->psecMerge;
            if (p == psecFrom)
                Fatal(NULL, 0x479, WszDupUtf8(psecFrom->szName));
        }
    }
    if (p != psecTo) {
        SEC* psecEff = PsecApplyMergePsec(psecTo);
        if (psecFrom != psecEff) {
            GRP** ppgrp = &psecEff->pgrpHead;
            while (*ppgrp != NULL)
                ppgrp = &(*ppgrp)->pgrpNext;
            *ppgrp = psecFrom->pgrpHead;
            for (GRP* pgrp = *ppgrp; pgrp != NULL; pgrp = pgrp->pgrpNext)
                pgrp->psec = psecEff;
            psecFrom->pgrpHead = NULL;
            psecFrom->psecMerge = psecTo;
        }
    }
}

// @ 0x00427ac0
// regs: ebx = c, esi = psecs; ret 8
// Reorders the section list: sections whose (flags & mask) == value first, the rest after, each in list order.
void __stdcall OrderPsecs(SECS* psecs, unsigned int c, unsigned long mask, unsigned long value)
{
    if (c >= 0x3fffffff)
        Fatal(NULL, LNK_OUTOFMEMORY);
    SEC** rgpsec = (SEC**)HeapAlloc(Heap::hheap, 0, c * sizeof(SEC*));
    if (rgpsec == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    SEC* psecPrev = NULL;
    SEC** ppsec = rgpsec;
    for (;;) {
        SEC* psec = (psecPrev != NULL) ? psecPrev->psecNext : psecs->psecFirst;
        if (psec == NULL)
            break;
        *ppsec++ = psec;
        psecPrev = psec;
    }
    psecs->ppsecLast = &psecs->psecFirst;
    for (unsigned int i = 0; i < c; i++) {
        if ((rgpsec[i]->flags & mask) == value) {
            *psecs->ppsecLast = rgpsec[i];
            psecs->ppsecLast = &(*psecs->ppsecLast)->psecNext;
        }
    }
    for (unsigned int i = 0; i < c; i++) {
        if ((rgpsec[i]->flags & mask) != value) {
            *psecs->ppsecLast = rgpsec[i];
            psecs->ppsecLast = &(*psecs->ppsecLast)->psecNext;
        }
    }
    *psecs->ppsecLast = NULL;
    HeapFree(Heap::hheap, 0, rgpsec);
}

// @ 0x00427b90
// regs: ebx = c, esi = psecs
// Sorts the section list by name (the comparator is ComparePsecPsecName).
void __stdcall SortSectionList(SECS* psecs, unsigned int c, int (__cdecl* pfnCmp)(const void*, const void*))
{
    if (c >= 0x3fffffff)
        Fatal(NULL, LNK_OUTOFMEMORY);
    SEC** rgpsec = (SEC**)HeapAlloc(Heap::hheap, 0, c * sizeof(SEC*));
    if (rgpsec == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    SEC* psecPrev = NULL;
    SEC** ppsec = rgpsec;
    for (;;) {
        SEC* psec = (psecPrev != NULL) ? psecPrev->psecNext : psecs->psecFirst;
        if (psec == NULL)
            break;
        *ppsec++ = psec;
        psecPrev = psec;
    }
    qsort(rgpsec, c, sizeof(SEC*), pfnCmp);
    psecs->ppsecLast = &psecs->psecFirst;
    for (unsigned int i = 0; i < c; i++) {
        *psecs->ppsecLast = rgpsec[i];
        psecs->ppsecLast = &(*psecs->ppsecLast)->psecNext;
    }
    *psecs->ppsecLast = NULL;
    HeapFree(Heap::hheap, 0, rgpsec);
}

// @ 0x00427c40
// qsort comparator over SEC* elements: by name
int __cdecl ComparePsecPsecName(const void* pv1, const void* pv2)
{
    return strcmp((*(SEC* const*)pv1)->szName, (*(SEC* const*)pv2)->szName);
}

// @ 0x00427c80
// regs: esi = sz (the parameter was removed from the stack)
// A section name may not contain '$' or ' '.
bool __stdcall FValidSecName(const wchar_t* sz)
{
    return wcschr(sz, L'$') == NULL && wcschr(sz, L' ') == NULL;
}

// @ 0x00427cb0
// regs: ecx = sz, edi; ret 8
// The library named sz (its base name + extension when fBase) in the list starting at plib; sz == NULL finds the
// unnamed one.
LIB* __stdcall PlibFind(const wchar_t* sz, LIB* plib, bool fBase)
{
    wchar_t szFname[0x100];
    wchar_t szExt[0x100];
    wchar_t szName[MAX_PATH];
    LIB* plibPrev = NULL;
    for (;;) {
        LIB* plibCur = (plibPrev != NULL) ? plibPrev->plibNext : plib;
        if (plibCur == NULL)
            return NULL;
        const wchar_t* szCmp;
        if (!fBase || plibCur->szName == NULL) {
            szCmp = plibCur->szName;
        } else {
            _wsplitpath_s(plibCur->szName, NULL, 0, NULL, 0, szFname, 0x100, szExt, 0x100);
            wcscpy_s(szName, MAX_PATH, szFname);
            wcscat_s(szName, MAX_PATH, szExt);
            szCmp = szName;
        }
        plibPrev = plibCur;
        if (sz == NULL) {
            if (plibCur->szName == NULL)
                return plibCur;
        } else {
            if (plibCur->szName == NULL)
                continue;
            if (lstrcmpiW(szCmp, sz) == 0)
                return plibCur;
        }
    }
}

// @ 0x00427de0
// regs: eax = this, ebx = ib; ret 4
// The module with this archive-member offset (ib != 0) or else this name.
MOD* LIB::PmodFind(const wchar_t* sz, unsigned long ib)
{
    for (MOD* pmod = pmodFirst; pmod != NULL; pmod = pmod->pmodNext) {
        bool fMatch;
        if (ib == 0)
            fMatch = lstrcmpiW(sz, pmod->szName) == 0;
        else
            fMatch = ib == pmod->ibMember;
        if (fMatch)
            return pmod;
    }
    return NULL;
}

// @ 0x00427e30
// qsort comparator over CON* elements: by their module's name
static int __cdecl ComparePconPmodName(const void* pv1, const void* pv2)
{
    return wcscmp((*(CON* const*)pv1)->pmod->szName, (*(CON* const*)pv2)->pmod->szName);
}

// @ 0x00427e80
// regs: esi, edi = pgrp
// Sorts the group's contribution list by module name.
void __stdcall SortPGRPByPMOD(GRP* pgrp)
{
    if (pgrp->ccon >= 0x3fffffff)
        Fatal(NULL, LNK_OUTOFMEMORY);
    CON** rgpcon = (CON**)HeapAlloc(Heap::hheap, 0, pgrp->ccon * sizeof(CON*));
    if (rgpcon == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    CON* pconPrev = NULL;
    CON** ppcon = rgpcon;
    for (;;) {
        CON* pcon = (pconPrev != NULL) ? pconPrev->pconNext : pgrp->pconHead;
        if (pcon == NULL)
            break;
        *ppcon++ = pcon;
        pconPrev = pcon;
    }
    qsort(rgpcon, pgrp->ccon, sizeof(CON*), ComparePconPmodName);
    for (unsigned int i = 0; i < pgrp->ccon - 1; i++)
        rgpcon[i]->pconNext = rgpcon[i + 1];
    pgrp->pconHead = rgpcon[0];
    rgpcon[pgrp->ccon - 1]->pconNext = NULL;
    HeapFree(Heap::hheap, 0, rgpcon);
}

// @ 0x00427f30
// regs: ebx = pcon
// Moves pcon behind the last contribution of the same module in its group's list. False when it is already there.
bool __stdcall MoveToEndOfPMODsPCON(CON* pcon)
{
    CON** ppcon = &pcon->pgrp->pconHead;
    while (*ppcon != pcon)
        ppcon = &(*ppcon)->pconNext;
    CON* pconLast = pcon;
    CON* pconCur = pcon;
    for (;;) {
        pconLast = pconCur;
        if (wcscmp(pcon->pmod->szName, pconLast->pmod->szName) != 0 ||
            (pconCur = pconLast->pconNext) == NULL) {
            if (pconLast == pcon)
                return false;
            *ppcon = pcon->pconNext;
            pcon->pconNext = pconLast->pconNext;
            pconLast->pconNext = pcon;
            return true;
        }
    }
}

// @ 0x00427fc0
// regs: ecx = pgrp
// Moves the group to the front of its section's list.
void __stdcall MoveToBeginningOfPSECsPGRP(GRP* pgrp)
{
    SEC* psec = pgrp->psec;
    GRP* pgrpHead = psec->pgrpHead;
    if (pgrpHead != pgrp) {
        GRP* pgrpPrev = pgrpHead;
        while (pgrpPrev->pgrpNext != pgrp)
            pgrpPrev = pgrpPrev->pgrpNext;
        pgrpPrev->pgrpNext = pgrp->pgrpNext;
        pgrp->pgrpNext = psec->pgrpHead;
        psec->pgrpHead = pgrp;
    }
}

// @ 0x00427ff0
// regs: edx = psec, esi = psecs
// Moves the section to the end of the section list.
void __stdcall MoveToEndPSEC(SEC* psec, SECS* psecs)
{
    SEC** ppsecNext = &psec->psecNext;
    if (psecs->ppsecLast != ppsecNext) {
        SEC** ppsec = &psecs->psecFirst;
        while (*ppsec != psec)
            ppsec = &(*ppsec)->psecNext;
        *ppsec = *ppsecNext;
        *psecs->ppsecLast = psec;
        psecs->ppsecLast = ppsecNext;
        *ppsecNext = NULL;
    }
}

// @ 0x00428020
// regs: none (the one caller passes the global list)
void __stdcall FreeModList(LMOD** pplmod)
{
    LMOD* plmod = *pplmod;
    while (plmod != NULL) {
        LMOD* plmodNext = plmod->plmodNext;
        HeapFree(Heap::hheap, 0, plmod);
        plmod = plmodNext;
    }
    *pplmod = NULL;
}

// @ 0x00428060
// regs: esi = pplmod, edi = pmod
void __stdcall AddToModList(LMOD** pplmod, MOD* pmod)
{
    for (LMOD* plmod = *pplmod; plmod != NULL; plmod = plmod->plmodNext) {
        if (plmod->pmod == pmod)
            return;
    }
    LMOD* plmod = (LMOD*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(LMOD));
    if (plmod == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    plmod->pmod = pmod;
    plmod->plmodNext = *pplmod;
    *pplmod = plmod;
}

// @ 0x004280a0
bool __stdcall FNextEnmLib(ENM_LIB* penm)
{
    if (penm->plib == NULL) {
        penm->plib = penm->plibFirst;
        return penm->plib != NULL;
    }
    penm->plib = penm->plib->plibNext;
    return penm->plib != NULL;
}

// @ 0x004280d0
bool __stdcall FNextEnmMod(ENM_MOD* penm)
{
    if (penm->plib != NULL) {
        if (penm->pmod == NULL) {
            penm->pmod = penm->plib->pmodFirst;
            return penm->pmod != NULL;
        }
        penm->pmod = penm->pmod->pmodNext;
    }
    return penm->pmod != NULL;
}

// @ 0x00428110
bool __stdcall FNextEnmSec(ENM_SEC* penm)
{
    if (penm->psec == NULL) {
        penm->psec = penm->psecFirst;
        return penm->psec != NULL;
    }
    penm->psec = penm->psec->psecNext;
    return penm->psec != NULL;
}

// @ 0x00428140
bool __stdcall FNextEnmGrp(ENM_GRP* penm)
{
    if (penm->pgrp == NULL) {
        penm->pgrp = penm->psec->pgrpHead;
        return penm->pgrp != NULL;
    }
    penm->pgrp = penm->pgrp->pgrpNext;
    return penm->pgrp != NULL;
}

// @ 0x00428180
bool __stdcall FNextEnmCon(ENM_CON* penm)
{
    if (penm->pcon == NULL) {
        penm->pcon = penm->pgrp->pconHead;
        return penm->pcon != NULL;
    }
    penm->pcon = penm->pcon->pconNext;
    return penm->pcon != NULL;
}

// the "slot found" tail of add/transfer: clear the deleted bit, set the live bit (growing the set)
#define MAP_CLAIM_SLOT(i) \
    if ((i) < (isetDeleted.cdw << 5)) \
        isetDeleted.rg[(i) >> 5] &= ~(1 << ((i) & 0x1f)); \
    if (isetUsed.ensureRoomFor(i)) \
        isetUsed.rg[(i) >> 5] |= 1 << ((i) & 0x1f);

// @ 0x004281c0
template<> int Map<CON*, MOD*, LHash>::add(CON* k, MOD* v)
{
    unsigned int i;
    if (find(k, &i)) {
        rgVal.rg[i] = v;
        return 1;
    }
    if (i == (unsigned int)-1)
        return 0;
    MAP_CLAIM_SLOT(i)
    rgKey.rg[i] = k;
    rgVal.rg[i] = v;
    grow();
    return 1;
}

// @ 0x00428280
// Once the live count reaches two thirds of the slots, rebuild into a map twice as big and swap.
template<> int Map<CON*, MOD*, LHash>::grow()
{
    cUsed++;
    if (cUsed >= (rgKey.c * 2) / 3 + 1) {
        Map<CON*, MOD*, LHash> mpNew(cUsed);
        unsigned long cNew = rgKey.c * 2;
        if (0x20000000 < ((unsigned long)(((unsigned __int64)cNew * 0xaaaaaaabULL) >> 32) & 0xfffffffe) + 2 ||
            !mpNew.rgKey.setSize(cNew) || !mpNew.rgVal.setSize(cNew))
            return 0;
        EnumMap<CON*, MOD*, LHash> en(*this);
        while (en.next()) {
            if (!mpNew.transfer(rgKey.rg[en.i], &rgVal.rg[en.i]))
                return 0;
        }
        swap(mpNew);
    }
    return 1;
}

// @ 0x004283c0
// regs: ebx = cInit; ret 4
template<> Map<CON*, MOD*, LHash>::Map(unsigned int cInit)
{
    unsigned int c = (cInit == 0) ? 1 : cInit;
    unsigned __int64 cb = (unsigned __int64)c * sizeof(CON*);
    CON** pk = (CON**)HeapAlloc(Heap::hheap, 0, (cb >> 32) != 0 ? (SIZE_T)-1 : (SIZE_T)cb);
    if (pk == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    rgKey.rg = pk;
    rgKey.cAlloc = c;
    rgKey.c = c;
    c = (cInit == 0) ? 1 : cInit;
    MOD** pv;
    if (c == 0) {
        pv = NULL;
    } else {
        cb = (unsigned __int64)c * sizeof(MOD*);
        pv = (MOD**)HeapAlloc(Heap::hheap, 0, (cb >> 32) != 0 ? (SIZE_T)-1 : (SIZE_T)cb);
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
    }
    rgVal.rg = pv;
    rgVal.c = rgVal.cAlloc = (pv != NULL) ? c : 0;
    isetUsed.rg = NULL; isetUsed.cdw = 0; isetUsed.cAlloc = 0;
    isetDeleted.rg = NULL; isetDeleted.cdw = 0; isetDeleted.cAlloc = 0;
    cUsed = 0;
}

// @ 0x004284b0
// regs: eax = this; ret 8
template<> int Map<CON*, MOD*, LHash>::transfer(CON* k, MOD** pv)
{
    unsigned int i;
    if (find(k, &i))
        return 0;
    MAP_CLAIM_SLOT(i)
    rgKey.rg[i] = k;
    rgVal.rg[i] = *pv;
    grow();
    return 1;
}
