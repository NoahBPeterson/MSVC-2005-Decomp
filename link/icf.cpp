// link.exe icf.obj: identical COMDAT folding (/OPT:ICF): groups of contributions with equal sections, CRC
// signatures over their relocation edges, the pairwise comparison (ICFCompareContext), folding and the verbose
// report. 31 functions at 0x4535b0..0x455f00 (plus four compiler-generated EH funclets at 0x49e980..0x49fdc0).
// First draft from the disassembly and Ghidra's C. Build: see icf.md (needs /EHsc: COMRefPtr locals).
#include "link.h"
#include <stddef.h>

/* local declarations: to merge into the shared headers */

#define LTCG_ROOTS template<int> friend struct c2root_access

struct CON;
class IMAGE;
struct MOD;
struct GRP;
struct SEC;
struct EXTERNAL;
struct TKMOD;
struct ICOFFSymRO;
struct ICOFFSymRW;
struct ILinkDataRO;
class ICFCompareContext;
template<class T> class Array;
template<class K, class V, class H> class Map;

template<class T> class COMRefPtr {         // owns one reference of a COM-style interface
public:
    T* p;
    COMRefPtr() : p(0) {}
    ~COMRefPtr() { if (p) p->Release(); }
    T** operator&() { return &p; }
    T* operator->() const { return p; }
};

// COM interfaces as ICF uses them, slots by vtable offset
struct IUnknownX {
    virtual long QueryInterface(void*, void**);                 // 0x00
    virtual unsigned long AddRef();                             // 0x04
    virtual unsigned long Release();                            // 0x08
};
struct IRelocData : IUnknownX {
    virtual long GetPtr(void** ppv, void* pcb);                 // 0x0c
};
struct ILinkDataRO : IUnknownX {
    virtual long GetPtr(unsigned char** ppb, void* pcb);        // 0x0c
    virtual long s10(); virtual long s14(); virtual long s18(); virtual long s1c();
    virtual long s20(); virtual long s24(); virtual long s28(); virtual long s2c();
    virtual long GetRelocs(IRelocData** pp);                    // 0x30
};
struct ICOFFSymRO : IUnknownX {
    virtual long GetAux(ICOFFSymRO** pp);                       // 0x0c? (see uses)
    virtual long GetValue(void* p);                             // 0x10
    virtual long s14();
    virtual long GetClass(void* p);                             // 0x18
    virtual long s1c();
    virtual long GetAuxSym(ICOFFSymRO** pp);                    // 0x20
    virtual long GetName(void* p);                              // 0x24
    virtual long s28();
    virtual long GetSection(void* p);                           // 0x2c
};
struct ICOFFSymTabRO : IUnknownX {
    virtual long s0c();
    virtual long GetSym(unsigned long i, ICOFFSymRO** pp);      // 0x10
};
struct IObjFileRO : IUnknownX {
    virtual long Init(unsigned long);                           // 0x0c
    virtual long CloseA(int);                                   // 0x10
    virtual long CloseB(int);                                   // 0x14
    virtual long s18(); virtual long s1c(); virtual long s20(); virtual long s24();
    virtual long GetSection(unsigned long isec, ILinkDataRO** pp);   // 0x28
    virtual long s2c(); virtual long s30();
    virtual long GetSymTab(ICOFFSymTabRO** pp);                 // 0x34
};

template<class T> class Array {
public:
    T* rg;                      // 0x00
    unsigned int c;             // 0x04
    unsigned int cAlloc;        // 0x08
    int setSize(unsigned int n);
};
template<class T> struct HashClassCRC { };
template<class A, int B, int C> class LHashClass2 { };
template<class K, class V, class H> class Map {      // open hash map; the value array is at +0xc
public:
    int map(K k, V* pv) const;
protected:
    int find(K k, unsigned int* pi) const;
public:
    char pad0[0xc];
    V* rgv;                     // 0x0c
    friend class IMAGE;
};

struct EDGE {                   // one dependency of a contribution (12 bytes)
    CON* pcon;                  // 0x00 a CON, or an EXTERNAL* (flags 0x4000000) or a TKMOD* (0x2000000)
    unsigned long a;            // 0x04 relocation offset/addend: CRC'd with flags
    unsigned long flags;        // 0x08 low 16: relocation type; 0x1000000; 0x2000000 token; 0x4000000 by name; 0x8000000
};
struct EDGECHUNK {              // a chunk of the edge list
    EDGECHUNK* pNext;           // 0x00
    unsigned int c;             // 0x04
    EDGE rg[1];                 // 0x08
};
struct EdgeIter {               // the original's inline enumerator over an edge list
    EDGECHUNK* pchunk;
    unsigned int i;
    EdgeIter(EDGECHUNK* p) : pchunk(p), i(0) {}
    EDGE* Next()
    {
        if (pchunk == NULL)
            return NULL;
        EDGE* pe = NULL;
        if (i == pchunk->c) {
            pchunk = pchunk->pNext;
            if (pchunk == NULL)
                return NULL;
            i = 0;
        }
        if (i < pchunk->c)
            pe = &pchunk->rg[i++];
        return pe;
    }
};
struct CONINFO {                // 0x14 bytes per contribution (MOD::rginfo[i], or right after a CON outside rgcon)
    EDGECHUNK* pedges;          // 0x00
    unsigned long ulMark;       // 0x04 CRC while unstable (ping-pong A), or the pairing mark of a comparison
    unsigned long crc;          // 0x08 CRC of the edges (ping-pong B)
    union {
        unsigned long ulDepth;  // 0x0c CrcEdges recursion marker
        struct _IMAGE_RELOCATION* prel;     //      cached relocations (ReadSymsStringsAndRelocs)
    };
    unsigned char bCand;        // 0x10 passed to CON::FICFCandidate
    unsigned char fUnstable;    // 0x11 depends on a contribution whose CRC is not final
};

struct MODTK { int pad; Map<unsigned int, unsigned int, HashClassCRC<unsigned int> > mpTk; };

struct MOD {                    // object module (only what ICF reads)
    char pad00[0x4c];
    unsigned long ulId;         // 0x4c
    MODTK* pmodtk;              // 0x50
    char pad54[0x94 - 0x54];
    CONINFO* rginfo;            // 0x94
    char pad98[4];
    CON* rgcon;                 // 0x9c
    char pada0[0xac - 0xa0];
    unsigned short flags;       // 0xac 0x20: object loaded, 0x800: discarded/no contributions
    char padae[0xb8 - 0xae];
    IObjFileRO* pobj;           // 0xb8
    unsigned long ccon;         // 0xbc
    bool fPersist;              // 0xc0
    char padc1[3];
    void Close(bool f);                                             // 0x4123d0
    bool FGetRawDataForIsec(unsigned long isec, COMRefPtr<ILinkDataRO>& rdata);   // 0x47f650
    wchar_t* SzComName(wchar_t* rgwch, unsigned int cch) const;     // 0x480cd0
    void __cdecl Fatal(unsigned int msg, ...) const;                // 0x47f230
};
struct SEC {
    const char* szName;         // 0x00
    char pad04[0x2c - 4];
    unsigned long ul2c;         // 0x2c
    unsigned long ul30;         // 0x30
};
struct GRP {
    const char* szName;         // 0x00
    char pad04[4];
    SEC* psec;                  // 0x08
};
struct EXTERNAL {
    unsigned long flags;        // 0x00
    unsigned long ibName;       // 0x04 offset of the name in the string pool
    unsigned long ul08;         // 0x08
    char pad0c[4];
    CON* pcon;                  // 0x10
};
struct ST {
    EXTERNAL* SearchExternSz(const char* sz);                       // 0x495340
};
struct STRPOOL { char* pb; };
struct TKMOD { MOD* pmod; unsigned int tk; };

struct CON {                    // a contribution (0x40 bytes)
    unsigned long rva;          // 0x00
    unsigned long flags;        // 0x04 0x20 code, 0x1e0 kind, 0x2000 candidate, 0x4000 folded, 0x20000000
    unsigned long cb;           // 0x08
    char pad0c[4];
    MOD* pmod;                  // 0x10
    GRP* pgrp;                  // 0x14
    char pad18[4];
    unsigned long cbPad;        // 0x1c
    unsigned long cReloc;       // 0x20
    char pad24[4];
    unsigned long sig;          // 0x28 CRC of the raw data when already known
    char pad2c[0x34 - 0x2c];
    unsigned char sel;          // 0x34 COMDAT selection; 5: associative
    char pad35[7];
    CON* pconICF;               // 0x3c folded into / associated with
    CON* PconAssoc(void) const;                                     // 0x455e50 (this in eax)
    unsigned __int64 ICFId(void) const;                             // 0x455e60
    bool FICFCandidate(IMAGE* pimage, const char* pch, bool f);     // 0x429360
    unsigned long CRelocSrc(void) const;                            // 0x4299d0
    wchar_t* SzComName(wchar_t* rgwch, unsigned int cch) const;     // 0x429940
    void __cdecl Fatal(unsigned int msg, ...) const;                // 0x4292b0
};

struct ICF_GRP {                // a group of contributions with the same section name/kind
    unsigned long ul0;          // 0x00
    Array<CON*> rgcon;          // 0x04
};

class IMAGE {
public:
    char pad00[0x40];
    unsigned short Machine;     // 0x40
    char pad42[0x153 - 0x42];
    bool fKeepData;             // 0x153 /OPT:ICF keeps read-only data groups (InitICFGrps argument)
    char pad154[0x162 - 0x154];
    bool fSelective;            // 0x162 only contributions flagged 0x2000 take part
    char pad163[0x250 - 0x163];
    STRPOOL* pstrpool;          // 0x250
private:
    void ICFAnalysis(void);     // 0x455830
    void VerboseICF(void);      // 0x4559a0
    friend class ICFCompareContext;
    LTCG_ROOTS;
};

class ICFCompareContext {
public:
    ICFCompareContext(CON* pcon1, CON* pcon2, unsigned long ulIter);        // 0x4535b0
    bool FFoldCONs(unsigned long& ulMin);                                   // 0x4552b0
private:
    bool FSameDependency(CON* pcon1, CON* pcon2);                           // 0x4545a0
    bool FFoldCONsEx(unsigned long& ulMin);                                 // 0x454650
    bool FICFIdenticalStatics(unsigned char, int, unsigned long, unsigned char, int, unsigned long);   // 0x454740
    bool FICFIdenticalToken(COMRefPtr<ICOFFSymRO>&, COMRefPtr<ICOFFSymRO>&, unsigned char, unsigned char);   // 0x454800
    bool FICFIdenticalExternals(COMRefPtr<ICOFFSymRO>&, COMRefPtr<ICOFFSymRO>&, unsigned char, unsigned char);   // 0x454a60
    bool FIdenticalDependencies(void);                                      // 0x454ce0
    bool FIdenticalRelocs(void);                                            // 0x454ed0
    bool FICFIdenticalCONs(void);                                           // 0x455310

    unsigned long ulIter;       // 0x00 recursion depth/iteration number of this comparison
    CON* pcon1;                 // 0x04
    CON* pcon2;                 // 0x08
    CONINFO* pinfo1;            // 0x0c
    CONINFO* pinfo2;            // 0x10
    unsigned long ulMin;        // 0x14 lowest pairing mark involved (-1: none)
    static IMAGE* pimage;       // 0x4b2b5c

    friend class IMAGE;
    friend bool __stdcall FICFGetNextBucket(const Array<CON*>&, unsigned long, unsigned long*);
    friend int __cdecl ICFComparePcon(const void*, const void*);
    friend bool __stdcall FIdenticalRelocs(IMAGE*, struct _IMAGE_RELOCATION*, struct _IMAGE_RELOCATION*);
    friend void __stdcall ICFLocateICs(const Array<CON*>&, unsigned int, unsigned int, bool*);
    LTCG_ROOTS;
};

class CCoffContrib {
protected:
    static bool _fRelocsInUse;  // 0x4a58cc
    static BLK _blkRelocs;      // 0x4b2b80
    friend void __stdcall ReadSymsStringsAndRelocs(struct _IMAGE_RELOCATION**, unsigned long, CON*);
};

namespace PDBCRC32 { unsigned long __stdcall SigForPbCb(unsigned char* pb, unsigned int cb, unsigned long ulSeed); }  // 0x412200
CON* __stdcall PconICFPcon(CON* pcon);                                      // 0x421810 follows the fold chain
bool __stdcall TkFromSz(const char* sz, unsigned int& tk);                  // 0x4123a0
MOD* __stdcall PmodOrig(ICOFFSymRO* psym, ICOFFSymRO* psym2);               // 0x480f60
void __cdecl Message(unsigned int msg, ...);                                // 0x44da20
wchar_t* __stdcall SzOutputSymbolName(const char* sz, bool f);              // 0x430bc0

extern unsigned long g_cICFIterMax;                                         // 0x4a5304
extern Map<CON*, MOD*, LHashClass2<void*, 7, 3> >* g_pmpCILPconPmod;        // 0x4a5a20
extern SEC* psecException;                                                  // 0x4a5ee8
extern SEC* psecDebug;                                                      // 0x4a5eec
extern MOD* g_pmodCIL;                                                      // 0x4a5f00
extern bool (__stdcall* FSkipRelocation)(CON*, unsigned short, bool);       // 0x4a623c
extern bool fErr;                                                           // 0x4a83c6
extern Array<ICF_GRP*> g_rgICFGrp;                                          // 0x4b2d78
extern Map<CON*, const char*, LHashClass2<void*, 7, 3> > g_mpPconSzSym;     // 0x4b2eac
extern Map<unsigned int, unsigned int, HashClassCRC<unsigned int> > g_mpTkCil;   // 0x4b2bc8

static bool fICFFolded;         // 0x4a83c7 set by ICFLocateICs when a pair was folded

// the contribution's ICF record (the original has this inline everywhere)
static __forceinline CONINFO* PinfoOf(CON* pcon)
{
    MOD* pmod = pcon->pmod;
    if (pcon < pmod->rgcon || pcon > pmod->rgcon + pmod->ccon)
        return (CONINFO*)((char*)pcon + 0x40);
    return &pmod->rginfo[pcon - pmod->rgcon];
}
static __forceinline void FreeGrp(ICF_GRP* pgrp)
{
    if (pgrp != NULL) {
        if (pgrp->rgcon.rg != NULL)
            HeapFree(Heap::hheap, 0, pgrp->rgcon.rg);
        HeapFree(Heap::hheap, 0, pgrp);
    }
}

// forward declarations of this module's functions
bool __stdcall FICFData(ICF_GRP* pgrp);
bool __stdcall FICFGetNextBucket(const Array<CON*>& rg, unsigned long i, unsigned long* pi);
int __cdecl ICFCompareGrp(CON* pcon1, CON* pcon2);
int __cdecl ICFCompareIcfGrp(const void* pv1, const void* pv2);
int __cdecl ICFComparePcon(const void* pv1, const void* pv2);
bool __stdcall CrcEdges(IMAGE* pimage, CON* pcon, unsigned long depth);
void __stdcall CrcEdgesLoop(IMAGE* pimage, CON* pcon, unsigned long pass);
void __stdcall UpdateCrcEdges(IMAGE* pimage, CON* pcon);
void __stdcall InitCRC(IMAGE* pimage);
void __stdcall InitICFGrps(bool fKeepData);
void __stdcall ICFFold(CON* pconKeep, CON* pconFold, bool fAssoc);
void __stdcall FoldAssocEdges(struct NODE* pnode1, struct NODE* pnode2, bool f);
void __stdcall ReadSymsStringsAndRelocs(struct _IMAGE_RELOCATION** pprel, unsigned long c, CON* pcon);
bool __stdcall FIdenticalRelocs(IMAGE* pimage, struct _IMAGE_RELOCATION* prel1, struct _IMAGE_RELOCATION* prel2);
void __stdcall ICFLocateICs(const Array<CON*>& rg, unsigned int iStart, unsigned int iEnd, bool* pfChanged);
unsigned int __stdcall TkEmitFromPTkMod(const TKMOD* ptk);

IMAGE* ICFCompareContext::pimage;       // 0x4b2b5c

// 0x4535b0 regs: eax=this ecx=pcon1 edx=pcon2
ICFCompareContext::ICFCompareContext(CON* pcon1, CON* pcon2, unsigned long ulIter)
{
    this->pcon1 = pcon1;
    this->pcon2 = pcon2;
    this->pinfo1 = PinfoOf(pcon1);
    this->pinfo2 = PinfoOf(pcon2);
    this->ulIter = ulIter;
    this->ulMin = 0xffffffff;
}

// 0x453650 regs: eax=pgrp
bool __stdcall FICFData(ICF_GRP* pgrp)
{
    if (pgrp->rgcon.c != 0) {
        for (unsigned int i = 0; i < pgrp->rgcon.c; i++) {
            CON* pcon = pgrp->rgcon.rg[i];
            if (pcon != NULL) {
                unsigned long fl = pcon->flags;
                if ((fl & 0x20000000) == 0 && (fl & 0x20) == 0)
                    return true;
                return false;
            }
        }
    }
    return false;
}

// 0x4536a0 regs: eax=&rg ecx=i
bool __stdcall FICFGetNextBucket(const Array<CON*>& rg, unsigned long i, unsigned long* pi)
{
    unsigned int c = rg.c;
    if (c <= i)
        return false;
    CON* pcon = rg.rg[i];
    if (ICFCompareContext::pimage->fSelective && (pcon->flags & 0x2000) == 0)
        return false;
    CONINFO* pinfo = PinfoOf(pcon);
    unsigned long cReloc = pcon->CRelocSrc();
    unsigned long j = i + 1;
    if (j < c) {
        CON** pp = &rg.rg[j];
        for (;;) {
            CON* pcon2 = *pp;
            if (ICFCompareContext::pimage->fSelective && (pcon2->flags & 0x2000) == 0)
                break;
            if (pcon->cb - pcon->cbPad != pcon2->cb - pcon2->cbPad)
                break;
            if (cReloc != pcon2->CRelocSrc())
                break;
            CONINFO* pinfo2 = PinfoOf(pcon2);
            if (pinfo->crc != pinfo2->crc || pinfo->fUnstable != pinfo2->fUnstable)
                break;
            j++;
            pp++;
            if (c <= j)
                break;
        }
    }
    *pi = j;
    return true;
}

// 0x453810 regs: eax=pcon1 ecx=pcon2
int __cdecl ICFCompareGrp(CON* pcon1, CON* pcon2)
{
    GRP* pgrp1 = pcon1->pgrp;
    GRP* pgrp2 = pcon2->pgrp;
    if (pgrp1 != pgrp2) {
        unsigned int k1 = pcon1->flags & 0x1e0;
        unsigned int k2 = pcon2->flags & 0x1e0;
        if (k1 != k2)
            return k1 - k2;
        if (pgrp1->psec == psecException)
            return 1;
        if (pgrp2->psec == psecException)
            return -1;
        return strcmp(pgrp1->szName, pgrp2->szName);
    }
    return 0;
}

// 0x453880 (qsort callback over ICF_GRP*: compares the first contributions of the groups)
int __cdecl ICFCompareIcfGrp(const void* pv1, const void* pv2)
{
    ICF_GRP* pgrp1 = *(ICF_GRP* const*)pv1;
    ICF_GRP* pgrp2 = *(ICF_GRP* const*)pv2;
    return ICFCompareGrp(pgrp1->rgcon.rg[0], pgrp2->rgcon.rg[0]);
}

// 0x4538a0 (qsort callback over CON*: the order of the contributions inside a group)
int __cdecl ICFComparePcon(const void* pv1, const void* pv2)
{
    CON* pcon1 = *(CON* const*)pv1;
    CON* pcon2 = *(CON* const*)pv2;
    if (ICFCompareContext::pimage->fSelective) {
        unsigned long f2 = pcon2->flags & 0x2000;
        if (((pcon1->flags & 0x2000) == 0) != (f2 == 0))
            return (f2 != 0) * 2 - 1;
    }
    CONINFO* pinfo1 = PinfoOf(pcon1);
    CONINFO* pinfo2 = PinfoOf(pcon2);
    if (pinfo1->fUnstable != pinfo2->fUnstable)
        return (pinfo2->fUnstable == 0) * 2 - 1;
    unsigned long a = pcon1->CRelocSrc();
    unsigned long b = pcon2->CRelocSrc();
    bool fLess = a < b;
    if (a == b) {
        a = pcon1->cb - pcon1->cbPad;
        b = pcon2->cb - pcon2->cbPad;
        fLess = a < b;
        if (a == b) {
            fLess = pinfo1->crc < pinfo2->crc;
            if (pinfo1->crc == pinfo2->crc) {
                fLess = pcon1->sig < pcon2->sig;
                if (pcon1->sig == pcon2->sig)
                    return 0;
            }
        }
    }
    return fLess ? -1 : 1;
}

// 0x4539f0
bool __stdcall CrcEdges(IMAGE* pimage, CON* pcon, unsigned long depth)
{
    CONINFO* pinfo = PinfoOf(pcon);
    if (pinfo->crc != 0)
        return pinfo->fUnstable == 0;
    if (pinfo->ulDepth != 0)
        return false;
    pinfo->ulDepth = depth + 1;
    unsigned long crc = 0xffffffff;
    bool fUnstable = false;
    EdgeIter it(pinfo->pedges);
    EDGE* pe;
    while ((pe = it.Next()) != NULL) {
        crc = PDBCRC32::SigForPbCb((unsigned char*)&pe->a, 8, crc);
        unsigned long fl = pe->flags;
        if ((fl & 0x4000000) == 0) {
            if ((fl & 0x2000000) == 0) {
                CON* pc = pe->pcon;
                SEC* psec = pc->pgrp->psec;
                if (psec == psecDebug) {
                    const char* sz = psec->szName;
                    crc = PDBCRC32::SigForPbCb((unsigned char*)sz, (unsigned int)strlen(sz), crc);
                    crc = PDBCRC32::SigForPbCb((unsigned char*)&psec->ul2c, 4, crc);
                    crc = PDBCRC32::SigForPbCb((unsigned char*)&psec->ul30, 4, crc);
                } else {
                    CONINFO* pi = PinfoOf(pc);
                    if (pc->FICFCandidate(pimage, (const char*)(unsigned int)pi->bCand, false)) {
                        if (pc->sel != 5 || pc->pconICF == NULL) {
                            if (CrcEdges(pimage, pc, depth + 1))
                                crc = PDBCRC32::SigForPbCb((unsigned char*)&pi->crc, 4, crc);
                            else
                                fUnstable = true;
                        }
                    } else {
                        unsigned __int64 id = pc->ICFId();
                        crc = PDBCRC32::SigForPbCb((unsigned char*)&id, 8, crc);
                    }
                }
            } else if ((fl & 0x8000000) == 0) {
                unsigned int tk = TkEmitFromPTkMod((const TKMOD*)pe->pcon);
                crc = PDBCRC32::SigForPbCb((unsigned char*)&tk, 4, crc);
            }
        } else {
            const char* sz = pimage->pstrpool->pb + ((EXTERNAL*)pe->pcon)->ibName;
            crc = PDBCRC32::SigForPbCb((unsigned char*)sz, (unsigned int)strlen(sz), crc);
        }
    }
    if (crc == 0)
        crc = 1;
    pinfo->crc = crc;
    pinfo->ulDepth = 0;
    pinfo->fUnstable = fUnstable;
    pinfo->ulMark = fUnstable ? crc : 0;
    return !fUnstable;
}

// 0x453c90 regs: eax=pcon (pimage and pass on the stack)
void __stdcall CrcEdgesLoop(IMAGE* pimage, CON* pcon, unsigned long pass)
{
    CONINFO* pinfo = PinfoOf(pcon);
    if (pinfo->fUnstable != 0) {
        unsigned char fEven = ~(unsigned char)pass & 1;
        unsigned long crc = fEven == 0 ? pinfo->ulMark : pinfo->crc;
        EdgeIter it(pinfo->pedges);
        EDGE* pe;
        while ((pe = it.Next()) != NULL) {
            if ((pe->flags & 0x6000000) == 0) {
                CON* pc = pe->pcon;
                while (pc != NULL && (pc->flags & 0x4000) != 0)
                    pc = pc->pconICF;
                if (pc->pgrp->psec != psecDebug) {
                    CONINFO* pi = PinfoOf(pc);
                    if (pi->fUnstable != 0 && (pc->sel != 5 || pc->pconICF == NULL) &&
                        pc->FICFCandidate(pimage, (const char*)(unsigned int)pi->bCand, false)) {
                        unsigned long ul = fEven == 0 ? pi->ulMark : pi->crc;
                        crc = PDBCRC32::SigForPbCb((unsigned char*)&ul, 4, crc);
                    }
                }
            }
        }
        if (crc == 0)
            crc = 1;
        if (fEven != 0)
            pinfo->ulMark = crc;
        else
            pinfo->crc = crc;
    }
}

// 0x453e30
void __stdcall UpdateCrcEdges(IMAGE* pimage, CON* pcon)
{
    CONINFO* pinfo = PinfoOf(pcon);
    unsigned long crc = pinfo->crc;
    EdgeIter it(pinfo->pedges);
    EDGE* pe;
    while ((pe = it.Next()) != NULL) {
        if ((pe->flags & 0x6000000) == 0) {
            CON* pc = pe->pcon;
            while (pc != NULL && (pc->flags & 0x4000) != 0)
                pc = pc->pconICF;
            if (pc->pgrp->psec != psecDebug) {
                CONINFO* pi = PinfoOf(pc);
                if (pc->FICFCandidate(pimage, (const char*)(unsigned int)pi->bCand, false) && ICFCompareGrp(pcon, pc) < 0) {
                    unsigned __int64 id = pc->ICFId();
                    crc = PDBCRC32::SigForPbCb((unsigned char*)&id, 8, crc);
                }
            }
        }
    }
    pinfo->crc = crc;
}

// 0x453fd0 regs: eax=pimage
void __stdcall InitCRC(IMAGE* pimage)
{
    for (unsigned int g = 0; g < g_rgICFGrp.c; g++) {
        for (unsigned int j = 0; j < g_rgICFGrp.rg[g]->rgcon.c; j++)
            CrcEdges(pimage, g_rgICFGrp.rg[g]->rgcon.rg[j], 0);
    }
    for (unsigned long pass = 3; pass != 0; pass--) {
        for (unsigned int g = 0; g < g_rgICFGrp.c; g++) {
            for (unsigned int j = 0; j < g_rgICFGrp.rg[g]->rgcon.c; j++)
                CrcEdgesLoop(pimage, g_rgICFGrp.rg[g]->rgcon.rg[j], pass);
        }
    }
    for (unsigned int g = 0; g < g_rgICFGrp.c; g++) {
        for (unsigned int j = 0; j < g_rgICFGrp.rg[g]->rgcon.c; j++)
            PinfoOf(g_rgICFGrp.rg[g]->rgcon.rg[j])->ulMark = 0;
    }
}

// 0x4540e0
void __stdcall InitICFGrps(bool fKeepData)
{
    unsigned int cKeep = 0;
    if (g_rgICFGrp.c != 0) {
        for (unsigned int i = 0; i < g_rgICFGrp.c; i++) {
            ICF_GRP* pgrp = g_rgICFGrp.rg[i];
            if (pgrp->rgcon.c == 0) {
                FreeGrp(pgrp);
            } else {
                if (!fKeepData) {
                    if (FICFData(pgrp)) {
                        FreeGrp(pgrp);
                        continue;
                    }
                }
                g_rgICFGrp.rg[cKeep] = pgrp;
                cKeep++;
            }
        }
        if (cKeep > 0x20000000)
            goto sort;
    }
    g_rgICFGrp.setSize(cKeep);
sort:
    qsort(g_rgICFGrp.rg, g_rgICFGrp.c, sizeof(ICF_GRP*), ICFCompareIcfGrp);
}

// 0x4541c0
void __stdcall ICFFold(CON* pconKeep, CON* pconFold, bool fAssoc)
{
    CONINFO* pinfo = PinfoOf(pconFold);
    pconFold->flags |= 0x4000;
    pconFold->pconICF = pconKeep;
    if (pinfo->prel != NULL) {
        HeapFree(Heap::hheap, 0, pinfo->prel);
        pinfo->prel = NULL;
    }
    FoldAssocEdges((NODE*)PinfoOf(pconKeep), (NODE*)pinfo, fAssoc);
}

// 0x454270 regs: eax=pnode1 ecx=pnode2
void __stdcall FoldAssocEdges(NODE* pnode1, NODE* pnode2, bool f)
{
    EdgeIter it1(((CONINFO*)pnode1)->pedges);
    EdgeIter it2(((CONINFO*)pnode2)->pedges);
    for (;;) {
        EDGE* pe1;
        EDGE* pe2;
        do {
            pe1 = it1.Next();
            if (pe1 == NULL)
                return;
            pe2 = it2.Next();
            if (pe2 == NULL)
                return;
        } while ((pe1->flags & 0x6000000) != 0);
        CON* pcon1 = PconICFPcon(pe1->pcon);
        CON* pcon2 = PconICFPcon(pe2->pcon);
        if (pcon1 != pcon2 && pcon1->pgrp->psec != psecDebug)
            ICFFold(pcon1, pcon2, false);
    }
}

// 0x454360 regs: ecx=pcon
void __stdcall ReadSymsStringsAndRelocs(struct _IMAGE_RELOCATION** pprel, unsigned long c, CON* pcon)
{
    MOD* pmod = pcon->pmod;
    CONINFO* pinfo = PinfoOf(pcon);
    if ((pmod->flags & 0x20) == 0) {
        pmod->pobj->Init(0);
        pmod->flags |= 0x20;
    }
    if (pinfo->prel == NULL) {
        COMRefPtr<ILinkDataRO> pdata;
        if (pmod->ccon != 0 &&
            pmod->pobj->GetSection((unsigned long)(pcon - pmod->rgcon) + 1, &pdata) < 0)
            pcon->Fatal(0x4d4);
        COMRefPtr<IRelocData> prd;
        void* pv;
        char rgb[4];
        if (pdata->GetRelocs(&prd) < 0 || prd->GetPtr(&pv, rgb) < 0)
            pcon->Fatal(0x4d4);
        pinfo->prel = (struct _IMAGE_RELOCATION*)HeapAlloc(Heap::hheap, 0, c * 10);
        if (pinfo->prel == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        memcpy(pinfo->prel, pv, c * 10);
        CCoffContrib::_fRelocsInUse = false;
        if (!pmod->fPersist)
            pmod->pobj->CloseA(0);
        else
            pmod->pobj->CloseB(0);
    }
    *pprel = pinfo->prel;
}

// 0x454530 regs: edx=prel1 (pimage unused: the static one is read)
bool __stdcall FIdenticalRelocs(IMAGE* pimage, struct _IMAGE_RELOCATION* prel1, struct _IMAGE_RELOCATION* prel2)
{
    unsigned short m = ICFCompareContext::pimage->Machine;
    if ((m == 0x1c0 || m == 0xebc || m == 0x14c || m == 0x200 || m == 0x266 || m == 0x366 || m == 0x466 ||
         m == 0x166 || m == 0x1a6 || m == 0x1c2 || m == 0x8664) &&
        prel1->Type == 0)
        return true;
    return prel1->VirtualAddress == prel2->VirtualAddress;
}

// 0x4545a0
bool ICFCompareContext::FSameDependency(CON* pcon1, CON* pcon2)
{
    EdgeIter it1(pinfo1->pedges);
    EdgeIter it2(pinfo2->pedges);
    for (;;) {
        EDGE* pe1 = it1.Next();
        if (pe1 == NULL)
            return false;
        EDGE* pe2 = it2.Next();
        if (pe2 == NULL)
            return false;
        if ((pe1->flags & 0x6000000) == 0 && (pe2->flags & 0x6000000) == 0 && pcon1 == pe1->pcon && pcon2 == pe2->pcon)
            return true;
    }
}

// 0x454650 regs: esi=this
bool ICFCompareContext::FFoldCONsEx(unsigned long& ulMinRef)
{
    if (pcon1 == pcon2)
        return true;
    if (!pcon1->FICFCandidate(pimage, (const char*)(unsigned int)pinfo1->bCand, false) ||
        !pcon2->FICFCandidate(pimage, (const char*)(unsigned int)pinfo2->bCand, false))
        return false;
    unsigned long m1 = pinfo1->ulMark;
    if (m1 == pinfo2->ulMark) {
        if (m1 != 0) {
            if (ulMinRef < m1)
                m1 = ulMinRef;
            ulMinRef = m1;
            return true;
        }
    } else {
        if (m1 != 0)
            return false;
        if (pinfo2->ulMark != 0)
            return false;
    }
    if (pcon1->pgrp == pcon2->pgrp && pcon1->cb - pcon1->cbPad == pcon2->cb - pcon2->cbPad) {
        if (pcon1->CRelocSrc() == pcon2->CRelocSrc() && pinfo1->crc == pinfo2->crc &&
            (pcon1->sig == 0 || pcon2->sig == 0 || pcon1->sig == pcon2->sig))
            return FFoldCONs(ulMinRef);
    }
    return false;
}

// 0x454740 regs: eax,ecx,edx
bool ICFCompareContext::FICFIdenticalStatics(unsigned char clsA, int isecA, unsigned long ibA, unsigned char clsB, int isecB, unsigned long ibB)
{
    if ((clsA == 3 || clsA == 6) && (clsB == 3 || clsB == 6) && ibA == ibB && isecA > 0 && isecB > 0) {
        CON* pconA = pcon1->pmod->rgcon + (isecA - 1);
        CON* pconB = pcon2->pmod->rgcon + (isecB - 1);
        if (FSameDependency(pconA, pconB))
            return true;
        ICFCompareContext ctx(PconICFPcon(pconA), PconICFPcon(pconB), ulIter + 1);
        return ctx.FFoldCONsEx(ulMin);
    }
    return false;
}

// 0x454800 regs: ecx,edx
bool ICFCompareContext::FICFIdenticalToken(COMRefPtr<ICOFFSymRO>& rsymA, COMRefPtr<ICOFFSymRO>& rsymB, unsigned char clsA, unsigned char clsB)
{
    if (clsB == 'k') {
        COMRefPtr<ICOFFSymRO> pauxA;
        const char* szA;
        char cbA[12];
        if (rsymA->GetAuxSym(&pauxA) < 0 || pauxA->GetAux((ICOFFSymRO**)&szA) < 0) {
            rsymA->GetName(&szA);
            PmodOrig(NULL, NULL)->Fatal(0x4d3);
        }
        COMRefPtr<ICOFFSymRO> pauxB;
        const char* szB;
        if (rsymB->GetAuxSym(&pauxB) < 0 || pauxB->GetAux((ICOFFSymRO**)&szB) < 0) {
            rsymB->GetName(&szB);
            PmodOrig(NULL, NULL)->Fatal(0x4d3);
        }
        if (szA == NULL || szB == NULL)
            return false;
        unsigned int tkA, tkB;
        if (!TkFromSz(szA, tkA))
            PmodOrig(NULL, NULL)->Fatal(0x4d3);
        if (!TkFromSz(szB, tkB))
            PmodOrig(NULL, NULL)->Fatal(0x4d3);
        MOD* pmodA = pcon1->pmod;
        MOD* pmodB = pcon2->pmod;
        unsigned int tkMapA, tkMapB;
        if (!pmodA->pmodtk->mpTk.map(tkA, &tkMapA))
            pcon1->Fatal(LNK_INTERNALERR);
        if (!pmodB->pmodtk->mpTk.map(tkB, &tkMapB))
            pcon2->Fatal(LNK_INTERNALERR);
        return tkMapA == tkMapB;
    }
    return false;
}

// 0x454a60 regs: ecx,edx
bool ICFCompareContext::FICFIdenticalExternals(COMRefPtr<ICOFFSymRO>& rsymA, COMRefPtr<ICOFFSymRO>& rsymB, unsigned char clsA, unsigned char clsB)
{
    if ((clsA == 2 || clsA == 'i') && (clsB == 2 || clsB == 'i') && clsA == clsB) {
        COMRefPtr<ICOFFSymRO> pauxA;
        const char* szA;
        char cbA[12];
        if (rsymA->GetAuxSym(&pauxA) < 0 || pauxA->GetAux((ICOFFSymRO**)&szA) < 0) {
            rsymA->GetName(&szA);
            PmodOrig(NULL, NULL)->Fatal(0x4d3);
        }
        COMRefPtr<ICOFFSymRO> pauxB;
        const char* szB;
        if (rsymB->GetAuxSym(&pauxB) < 0 || pauxB->GetAux((ICOFFSymRO**)&szB) < 0)
            PmodOrig(NULL, NULL)->Fatal(0x4d3);
        if (szA == NULL || szB == NULL)
            return false;
        ST* pst = (ST*)pimage;
        EXTERNAL* pextA = pst->SearchExternSz(szA);
        EXTERNAL* pextB = pst->SearchExternSz(szB);
        if (pextA->ul08 == pextB->ul08) {
            CON* pconA = pextA->pcon;
            CON* pkeepA = PconICFPcon(pconA);
            CON* pconB = pextB->pcon;
            CON* pkeepB = PconICFPcon(pconB);
            if (pkeepA == pkeepB)
                return true;
            if (pkeepA != NULL && pkeepB != NULL) {
                if (FSameDependency(pconA, pconB))
                    return true;
                ICFCompareContext ctx(pkeepA, pkeepB, ulIter + 1);
                return ctx.FFoldCONsEx(ulMin);
            }
        }
    }
    return false;
}

// 0x454ce0 regs: none (this on the stack)
bool ICFCompareContext::FIdenticalDependencies(void)
{
    int cEdges1 = 0;
    for (EDGECHUNK* p = pinfo1->pedges; p != NULL; p = p->pNext)
        cEdges1 += p->c;
    int cEdges2 = 0;
    for (EDGECHUNK* p = pinfo2->pedges; p != NULL; p = p->pNext)
        cEdges2 += p->c;
    if (cEdges1 != cEdges2)
        return false;
    EdgeIter it1(pinfo1->pedges);
    EdgeIter it2(pinfo2->pedges);
    for (;;) {
        EDGE* pe1 = it1.Next();
        if (pe1 == NULL)
            return true;
        EDGE* pe2 = it2.Next();
        if (pe2 == NULL)
            return true;
        if (pe1->a != pe2->a)
            return false;
        unsigned long f1 = pe1->flags;
        unsigned long f2 = pe2->flags;
        if (((f1 ^ f2) & 0xffff) != 0)
            return false;
        if (*((char*)&pe1->flags + 2) != *((char*)&pe2->flags + 2))
            return false;
        if (((f1 ^ f2) & 0x1000000) != 0)
            return false;
        if ((f1 & 0x2000000) != 0) {
            if ((f2 & 0x2000000) == 0)
                return false;
            unsigned long fTk = f1 >> 27 & 1;
            if (fTk != (f2 >> 27 & 1))
                return false;
            if (fTk == 0) {
                TKMOD* ptkA = (TKMOD*)pe1->pcon;
                TKMOD* ptkB = (TKMOD*)pe2->pcon;
                if (ptkB->tk != ptkA->tk || ptkB->pmod != ptkA->pmod) {
                    if (TkEmitFromPTkMod(ptkA) != TkEmitFromPTkMod(ptkB))
                        return false;
                }
            }
            continue;
        }
        if ((f1 & 0x4000000) != 0) {
            if ((f2 & 0x4000000) == 0)
                return false;
            if (pe1->pcon != pe2->pcon)
                return false;
            continue;
        }
        SEC* psec = pe1->pcon->pgrp->psec;
        if (psec == pe2->pcon->pgrp->psec && psec == psecDebug)
            continue;
        ICFCompareContext ctx(PconICFPcon(pe1->pcon), PconICFPcon(pe2->pcon), ulIter + 1);
        if (!ctx.FFoldCONsEx(ulMin))
            return false;
    }
}

// 0x454ed0 regs: none (this on the stack)
bool ICFCompareContext::FIdenticalRelocs(void)
{
    unsigned long c1 = pcon1->CRelocSrc();
    unsigned long c2 = pcon2->CRelocSrc();
    bool f = FIdenticalDependencies();
    if (c1 != 0 && f) {
        struct _IMAGE_RELOCATION* prel1 = NULL;
        struct _IMAGE_RELOCATION* prel2 = NULL;
        ReadSymsStringsAndRelocs(&prel1, c1, pcon1);
        ReadSymsStringsAndRelocs(&prel2, c2, pcon2);
        for (unsigned long i = 0; i < c1; i++, prel1++, prel2++) {
            if (prel1->Type != prel2->Type)
                return false;
            if (FSkipRelocation(pcon1, prel1->Type, false)) {
                f = ::FIdenticalRelocs(pimage, prel1, prel2);
            } else {
                COMRefPtr<ICOFFSymTabRO> symtab1;
                COMRefPtr<ICOFFSymTabRO> symtab2;
                if (pcon1->pmod->pobj->GetSymTab(&symtab1) < 0)
                    pcon1->Fatal(0x4d3);
                if (pcon2->pmod->pobj->GetSymTab(&symtab2) < 0)
                    pcon2->Fatal(0x4d3);
                COMRefPtr<ICOFFSymRO> symA;
                COMRefPtr<ICOFFSymRO> symB;
                if (symtab1->GetSym(prel1->SymbolTableIndex, &symA) < 0)
                    pcon1->Fatal(0x4d3);
                if (symtab2->GetSym(prel2->SymbolTableIndex, &symB) < 0)
                    pcon2->Fatal(0x4d3);
                unsigned char clsA, clsB;
                if (symA->GetClass(&clsA) < 0)
                    PmodOrig(NULL, NULL)->Fatal(0x4d3);
                if (symB->GetClass(&clsB) < 0)
                    PmodOrig(NULL, NULL)->Fatal(0x4d3);
                unsigned long isecA, isecB, valA, valB;
                if (symA->GetSection(&isecA) < 0 || symA->GetValue(&valA) < 0)
                    pcon1->Fatal(0x4d3);
                if (symB->GetSection(&isecB) < 0 || symB->GetValue(&valB) < 0)
                    pcon2->Fatal(0x4d3);
                if (prel1->VirtualAddress == prel2->VirtualAddress &&
                    (FICFIdenticalExternals(symA, symB, clsA, clsB) ||
                     FICFIdenticalStatics(clsA, isecA, valA, clsB, isecB, valB) ||
                     (clsA == 'k' && FICFIdenticalToken(symA, symB, clsA, clsB))))
                    f = true;
                else
                    f = false;
            }
            if (!f)
                return false;
        }
    }
    return f;
}

// 0x4552b0
bool ICFCompareContext::FFoldCONs(unsigned long& ulMinRef)
{
    if (!FICFIdenticalCONs())
        return false;
    unsigned long m = ulMin;
    if (m < ulIter) {
        if (ulMinRef <= m)
            m = ulMinRef;
        ulMinRef = m;
        return true;
    }
    ICFFold(pcon1, pcon2, m == 0xffffffff);
    fICFFolded = true;
    return true;
}

// 0x455310 regs: none (this on the stack)
bool ICFCompareContext::FICFIdenticalCONs(void)
{
    if (pcon1->flags != pcon2->flags)
        return false;
    pinfo2->ulMark = ulIter;
    pinfo1->ulMark = pinfo2->ulMark;
    bool fRel = FIdenticalRelocs();
    pinfo2->ulMark = 0;
    pinfo1->ulMark = 0;
    bool fSame = false;
    if (fRel) {
        unsigned long cb = pcon1->cb - pcon1->cbPad;
        COMRefPtr<ILinkDataRO> data1;
        unsigned char* pb1 = NULL;
        char rgb[4];
        unsigned long sig1 = pcon1->sig;
        if (sig1 == 0) {
            if (!pcon1->pmod->FGetRawDataForIsec((unsigned long)(pcon1 - pcon1->pmod->rgcon) + 1, data1)) {
                pcon1->pmod->Close(false);
                return false;
            }
            if (data1->GetPtr(&pb1, rgb) < 0)
                pcon1->Fatal(0x4d4);
            sig1 = PDBCRC32::SigForPbCb(pb1, cb, 0);
        }
        COMRefPtr<ILinkDataRO> data2;
        unsigned char* pb2 = NULL;
        unsigned long sig2 = pcon2->sig;
        if (sig2 == 0) {
            if (!pcon2->pmod->FGetRawDataForIsec((unsigned long)(pcon2 - pcon2->pmod->rgcon) + 1, data2)) {
                pcon2->pmod->Close(false);
                pcon1->pmod->Close(false);
                return false;
            }
            if (data2->GetPtr(&pb2, rgb) < 0)
                pcon2->Fatal(0x4d4);
            sig2 = PDBCRC32::SigForPbCb(pb2, cb, 0);
        }
        if (sig1 == sig2) {
            if (pb1 == NULL) {
                if (!pcon1->pmod->FGetRawDataForIsec((unsigned long)(pcon1 - pcon1->pmod->rgcon) + 1, data1)) {
                    pcon1->pmod->Close(false);
                    pcon2->pmod->Close(false);
                    return false;
                }
                if (data1->GetPtr(&pb1, rgb) < 0)
                    pcon1->Fatal(0x4d4);
            }
            if (pb2 == NULL) {
                if (!pcon2->pmod->FGetRawDataForIsec((unsigned long)(pcon2 - pcon2->pmod->rgcon) + 1, data2)) {
                    pcon2->pmod->Close(false);
                    pcon1->pmod->Close(false);
                    return false;
                }
                if (data2->GetPtr(&pb2, rgb) < 0)
                    pcon2->Fatal(0x4d4);
            }
            fSame = memcmp(pb1, pb2, cb) == 0;
        }
    }
    IObjFileRO* pobj1 = pcon1->pmod->pobj;
    if (!pcon1->pmod->fPersist)
        pobj1->CloseA(0);
    else
        pobj1->CloseB(0);
    IObjFileRO* pobj2 = pcon2->pmod->pobj;
    if (!pcon2->pmod->fPersist)
        pobj2->CloseA(0);
    else
        pobj2->CloseB(0);
    return fSame;
}

// 0x455730 regs: ecx=iStart ebx=&rg
void __stdcall ICFLocateICs(const Array<CON*>& rg, unsigned int iStart, unsigned int iEnd, bool* pfChanged)
{
    fICFFolded = false;
    for (unsigned int i = iStart; i + 1 < iEnd; i++) {
        CON* pcon = rg.rg[i];
        if (pcon == NULL || (pcon->flags & 0x4000) == 0) {
            for (unsigned int j = i + 1; j < iEnd; j++) {
                CON* pcon2 = rg.rg[j];
                if (pcon->sig != 0 && pcon->sig != pcon2->sig)
                    break;
                if (pcon != pcon2 && (pcon2 == NULL || (pcon2->flags & 0x4000) == 0)) {
                    ICFCompareContext ctx(pcon, pcon2, 1);
                    if (ctx.FICFIdenticalCONs() && ctx.ulIter <= ctx.ulMin) {
                        ICFFold(ctx.pcon1, ctx.pcon2, ctx.ulMin == 0xffffffff);
                        fICFFolded = true;
                    }
                }
            }
        }
    }
    *pfChanged |= fICFFolded;
}

// 0x455830 regs: none (this on the stack)
void IMAGE::ICFAnalysis(void)
{
    if (g_rgICFGrp.c != 0) {
        ICFCompareContext::pimage = this;
        InitICFGrps(fKeepData);
        InitCRC(this);
        bool fChanged = true;
        for (unsigned int iter = 0; iter < g_cICFIterMax; iter++) {
            if (!fChanged)
                return;
            bool fAny = false;
            fChanged = false;
            for (unsigned int g = 0; g < g_rgICFGrp.c; g++) {
                if (g != 0) {
                    for (unsigned int j = 0; j < g_rgICFGrp.rg[g]->rgcon.c; j++)
                        UpdateCrcEdges(this, g_rgICFGrp.rg[g]->rgcon.rg[j]);
                }
                qsort(g_rgICFGrp.rg[g]->rgcon.rg, g_rgICFGrp.rg[g]->rgcon.c, sizeof(CON*), ICFComparePcon);
                unsigned long iStart = 0;
                unsigned long iNext;
                while (FICFGetNextBucket(g_rgICFGrp.rg[g]->rgcon, iStart, &iNext)) {
                    if (iNext - iStart > 1)
                        ICFLocateICs(g_rgICFGrp.rg[g]->rgcon, (unsigned int)iStart, (unsigned int)iNext, &fAny);
                    iStart = iNext;
                }
                fChanged = fAny;
            }
        }
    }
}

// 0x4559a0
void IMAGE::VerboseICF(void)
{
    wchar_t rgwch[0x20e];
    unsigned long cbSaved = 0;
    if (g_rgICFGrp.c != 0) {
        for (unsigned int g = 0; g < g_rgICFGrp.c; g++) {
            unsigned int c = g_rgICFGrp.rg[g]->rgcon.c;
            for (unsigned int i = 0; i < c; i++) {
                CON* pcon = g_rgICFGrp.rg[g]->rgcon.rg[i];
                if (pcon != NULL && (pcon->flags & 0x4000) != 0) {
                    CON* pconKeep = PconICFPcon(pcon);
                    CONINFO* pinfoKeep = PinfoOf(pconKeep);
                    unsigned int idx;
                    const char* szSym;
                    unsigned int msg;
                    wchar_t* wszName;
                    if (!g_mpPconSzSym.find(pconKeep, &idx) || (szSym = g_mpPconSzSym.rgv[idx]) == NULL) {
                        msg = 0x2346;
                        wszName = WszDupUtf8("");
                    } else {
                        msg = 0x2345;
                        wszName = SzOutputSymbolName(szSym, true);
                    }
                    if (!fStdOutConsole)
                        fputwc(L'\n', pfileStdOut);
                    else
                        _putwch(L'\n');
                    Message(0x2342);
                    MOD* pmod = pconKeep->pmod;
                    if (pmod == g_pmodCIL && g_pmpCILPconPmod != NULL && g_pmpCILPconPmod->find(pconKeep, &idx))
                        pmod = g_pmpCILPconPmod->rgv[idx];
                    wchar_t* wszMod;
                    if (pmod == NULL || (pmod->flags & 0x800) != 0)
                        wszMod = NULL;
                    else
                        wszMod = pmod->SzComName(rgwch, 0x20e);
                    Message(msg, wszName, wszMod);
                    HeapFree(Heap::hheap, 0, wszName);
                    Message(0x2343);
                    for (unsigned int j = i; j < c; j++) {
                        CON* pcon2 = g_rgICFGrp.rg[g]->rgcon.rg[j];
                        if (pcon2 != NULL && (pcon2->flags & 0x4000) != 0) {
                            CON* pkeep2 = pcon2;
                            while (pkeep2 != NULL && (pkeep2->flags & 0x4000) != 0)
                                pkeep2 = pkeep2->pconICF;
                            if (pkeep2 == pconKeep) {
                                CONINFO* pinfo2 = PinfoOf(pcon2);
                                if (pinfo2->crc != pinfoKeep->crc)
                                    break;
                                if (pcon2->cb - pcon2->cbPad != pconKeep->cb - pconKeep->cbPad)
                                    break;
                                if (pcon2->CRelocSrc() != pconKeep->CRelocSrc())
                                    break;
                                cbSaved += pcon2->cb - pcon2->cbPad;
                                if (!g_mpPconSzSym.find(pcon2, &idx) || (szSym = g_mpPconSzSym.rgv[idx]) == NULL) {
                                    msg = 0x2346;
                                    wszName = WszDupUtf8("");
                                } else {
                                    msg = 0x2345;
                                    wszName = SzOutputSymbolName(szSym, true);
                                }
                                Message(msg, wszName, pcon2->SzComName(rgwch, 0x20e));
                                HeapFree(Heap::hheap, 0, wszName);
                                g_rgICFGrp.rg[g]->rgcon.rg[j] = NULL;
                            }
                        }
                    }
                }
            }
        }
        if (cbSaved != 0) {
            if (!fStdOutConsole)
                fputwc(L'\n', pfileStdOut);
            else
                _putwch(L'\n');
            Message(0x2344, cbSaved);
            if (!fStdOutConsole)
                fputwc(L'\n', pfileStdOut);
            else
                _putwch(L'\n');
        }
    }
}

// 0x455d90
template<> int Array<ICF_GRP*>::setSize(unsigned int n)
{
    ICF_GRP** pv = rg;
    unsigned int cNew = cAlloc;
    if (cAlloc < n) {
        unsigned int cGrow = cAlloc * 3 >> 1;
        cNew = n;
        if (n <= cGrow)
            cNew = cGrow;
        if (cNew > 0x20000000)
            cNew = 0x20000000;
        pv = (ICF_GRP**)HeapAlloc(Heap::hheap, 0, cNew * sizeof(ICF_GRP*));
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                pv[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
    }
    cAlloc = cNew;
    rg = pv;
    c = n;
    return 1;
}

// 0x455e50 regs: eax=this
CON* CON::PconAssoc(void) const
{
    if (sel == 5)
        return pconICF;
    return NULL;
}

// 0x455e60
unsigned __int64 CON::ICFId(void) const
{
    if ((pmod->flags & 0x800) != 0)
        return 0xffffffffffffffffUi64;
    return ((unsigned __int64)(unsigned long)((this - pmod->rgcon) + 1) << 32) | pmod->ulId;
}

// 0x455e90 regs: eax=ptk
unsigned int __stdcall TkEmitFromPTkMod(const TKMOD* ptk)
{
    unsigned int tk = ptk->tk;
    unsigned int tkOut;
    if ((ptk->pmod->flags & 0x800) != 0) {
        if (g_mpTkCil.map(tk, &tkOut))
            return tkOut;
        return tk;
    }
    if (ptk->pmod->pmodtk->mpTk.map(tk, &tkOut))
        return tkOut;
    Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
}
