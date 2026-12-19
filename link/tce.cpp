// tce.obj (link.exe 0x496d70-0x498ef0, dynamic initializers 0x4a0600-0x4a0650): transitive COMDAT elimination
// (/OPT:REF). Builds the graph of contribution (CON) edges (relocations, associated COMDATs, managed-metadata
// tokens), colors everything reachable from the entry points, and discards the rest. Also holds the ENM_NODE
// enumerator over every live contribution and the Map/Array/EnumMap template instances this object emitted.
// Status: tce.md.
#include "link.h"
#include <wchar.h>
#include <conio.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

struct SEC; struct GRP; struct MOD; struct CON; struct EXTERNAL; struct ST; struct LIB; struct NODE; struct EDGE;
struct ICOFFSymRO; struct ICOFFSymRW; struct ICOFFSymTabRO; struct ICOFFAuxSym;
struct TkEmitTCEInfo; struct CORTCEInfo; struct WEAK_DEFAULT;
class IMAGE; class ENM_NODE; class ENM_SEC; class ENM_GRP; class ENM_CON; class ENM_LIB; class ENM_MOD; class ENM_MOD_EXT;
struct TKMOD;

// raw COM call through the vtable slot at byte offset `off` of interface pointer p
#define VCALL(p, off, T, ...) ((T)(((void**)*(void***)(p))[(off) / 4]))((void*)(p), __VA_ARGS__)

template<class T> class COMRefPtr {         // shared.obj: releases (vtable slot 2) in the destructor
public:
    T* p;
    COMRefPtr() : p(NULL) {}
    ~COMRefPtr();
    T** operator&() { return &p; }
};

// ---- the linker's records, partial: [C va] = offset confirmed at that address ----
struct SEC {                    // output section
    char _p0[4];
    SEC* psecNext;              // 0x04 [C 0x4982c4]
    char _p1[4];
    GRP* pgrpFirst;             // 0x0c [C 0x4982e9] first group (ENM_GRP starts here)
};
struct GRP {                    // group of contributions of one name inside a section
    const char* szName;         // 0x00 [C 0x49814a]
    SEC* psecA;                 // 0x04 [C 0x4977cc] (an edge target's group is compared with psecXdata through this)
    SEC* psec;                  // 0x08 [C 0x49813b] the output section (psecDebug / psecException tests)
    GRP* pgrpNext;              // 0x0c [C 0x4982ec]
    CON* pconFirst;             // 0x10 [C 0x49830c]
};
struct TKMOD { MOD* pmod; unsigned int tk; };           // icf.obj: a metadata token and its module (EXTERNAL+0x20)
struct EDGE {                   // one outgoing reference of a contribution (0xc bytes, EDGEBLK::rgedge)
    union {
        CON* pcon;              // 0x00 target contribution
        EXTERNAL* pext;         //      target symbol (once resolved from its symbol-table index)
        unsigned long isym;     //      symbol-table index, before it is resolved (fIsym)
        TKMOD* ptkmod;          //      metadata token and module (fTkMod)
    };
    unsigned long ulAddend;     // 0x04 [C 0x4972ea]
    unsigned int wType : 16;    // 0x08 [C 0x4972f2] relocation type
    unsigned int bClass : 8;    // 0x0a [C 0x4972fd] storage class of the target symbol
    unsigned int fFunc : 1;     // 0x0b bit 0 [C 0x497304] target is a function
    unsigned int fTkMod : 1;    //      bit 1: ptkmod
    unsigned int fIsym : 1;     //      bit 2: isym
    unsigned int fTkNew : 1;    //      bit 3 (PedgeNew_TCE with a token)
    unsigned int fSpare : 4;
};
struct EDGEBLK {                // chunk of an edge list (0x68 bytes for 8 edges)
    EDGEBLK* pblkNext;          // 0x00
    unsigned int cedge;         // 0x04 edges used
    EDGE rgedge[8];             // 0x08
};
struct EDGELIST {               // per contribution (0x14 bytes: MOD::rgel[icon], or the 0x40 bytes after a linker CON)
    EDGEBLK* pblk;              // 0x00 [C 0x4972a3]
    unsigned int cedgeBlk;      // 0x04 [C 0x4972ac] capacity of the head block
    unsigned int f8;            // 0x08
    unsigned int fC;            // 0x0c
    bool fInit;                 // 0x10 [C 0x497120] the contribution is a dynamic initializer / terminator (??__E, $E)
};
struct CON {                    // contribution (0x40 bytes)
    char _p0[4];
    unsigned int flags;         // 0x04 [C 0x496e0b] 0x800 discarded, 0x2000 reachable (colored), 0x1000 comdat
    unsigned long cb;           // 0x08 [C 0x497d84]
    char _pc[4];
    MOD* pmod;                  // 0x10 [C 0x497100]
    GRP* pgrp;                  // 0x14 [C 0x4977a6]
    CON* pconNextGrp;           // 0x18 [C 0x49831b] next contribution of the group
    char _p1c[4];
    unsigned long cEdgeHint;    // 0x20 [C 0x497125] edges to expect
    char _p24[0x34 - 0x24];
    unsigned char bSelection;   // 0x34 [C 0x4977ec] 5: associative
    char _p35[0x3c - 0x35];
    CON* pconAssocTo;           // 0x3c [C 0x4977f2]
    CON* PconAssoc() const;                                     // icf.obj 0x455e50
    wchar_t* SzComName(wchar_t* rgch, unsigned int cch) const;  // conx.obj 0x429940
    __declspec(noreturn) void __cdecl Fatal(unsigned int, ...) const;
};
struct MOD {                    // input object
    char _p0[8];
    wchar_t* szName;            // 0x08 [C 0x497ca0]
    char _p1[0x50 - 0x0c];
    struct CMapToken* pmaptoken;    // 0x50 [C 0x496e1e]
    char _p2[0x94 - 0x54];
    EDGELIST* rgel;             // 0x94 [C 0x49728d] edge lists, one per contribution
    LIB* plib;                  // 0x98 [C 0x497cb4]
    CON* rgcon;                 // 0x9c [C 0x497100]
    char _p3[0xac - 0xa0];
    unsigned short flags;       // 0xac [C 0x497109] bit 6: MSIL object, bit 11: no edges kept
    char _p4[0xbc - 0xae];
    unsigned long ccon;         // 0xbc [C 0x49727e]
};
struct ST {                     // external symbol table (IMAGE::pst)
    char _p[0xc];
    HT* pht;                    // 0x0c [C 0x497f56]
};
struct EXTERNAL {
    unsigned int flags;         // 0x00 [C 0x497c3a] 1 defined, 0x20 comdat
    char _p4[8];
    long isec;                  // 0x0c [C 0x497c3f] -1: absolute
    CON* pcon;                  // 0x10 [C 0x497c4f]
    char _p14[0x20 - 0x14];
    TKMOD tkmod;                // 0x20 [C 0x497042] module and metadata token
};
class IMAGE {                   // only the fields tce.obj reads
public:
    char _p0[0x40];
    unsigned short wMachine;    // 0x40 [C 0x497fe8] 0x200: IA64
    char _p1[0x161 - 0x42];
    bool fTce;                  // 0x161 [C 0x497790]
    char _p2[0x19c - 0x162];
    unsigned char bFlags19c;    // 0x19c [C 0x497170] bits 1, 2: keep symbol names (/VERBOSE:REF)
    char _p3[0x234 - 0x19d];
    SEC* psecFirst;             // 0x234 [C 0x4982a4]
    char _p4[0x250 - 0x238];
    ST* pst;                    // 0x250 [C 0x497f50]
    char _p5[0x3c1 - 0x254];
    bool fStubIsLarge;          // 0x3c1 [C 0x497e14] the import-descriptor terminator is 8 bytes, not 4
};

struct TkEmitTCEInfo {          // the contributions that carry one metadata token: the head record is the first node
    CON* pcon;                  // 0x00 [C 0x496d95]
    TkEmitTCEInfo* pnext;       // 0x04 [C 0x496d9f]
    bool fColored;              // 0x08 [C 0x497895]
};
struct CORTCEInfo {             // a managed entry point to keep: (module, token, section number of its contribution)
    MOD* pmod;                  // 0x00 [C 0x496fb6]
    unsigned int tk;            // 0x04 [C 0x496fe0]
    int isec;                   // 0x08 [C 0x496fbf]
};
struct TCEPEXTASSOC { CON* pcon; EXTERNAL* pext; TCEPEXTASSOC* pnext; };          // 0x4b2b38 list node
struct TCETKMODINFO { EXTERNAL* pext; unsigned int tk; MOD* pmod; TCETKMODINFO* pnext; };   // 0x4b2b34 list node
struct TCENODE { TCENODE* pnext; void* pv; int kind; };                           // 0x4b2b74: 1 CON*, 2 EXTERNAL*, 3 TKMOD*

// ---- containers (as in shared.obj/cmaptoken.obj) ----
template<class T> class Array {
public:
    T* rg;                      // 0x00
    unsigned int cItem;         // 0x04
    unsigned int cAlloc;        // 0x08
    ~Array() { if (rg) HeapFree(Heap::hheap, 0, rg); }
    int setSize(unsigned int c);
};

template<class K, class V, class H> class Map;
template<> int Array<CORTCEInfo>::setSize(unsigned int c);   // 0x498680 (below)
class ISet {
public:
    unsigned int* rg;           // 0x00 bits
    unsigned int cdw;           // 0x04 dwords in use
    unsigned int cAlloc;        // 0x08
private:
    int ensureRoomFor(unsigned int i);                          // 0x422a00 (cmaptoken.obj)
    template<class K, class V, class H> friend class Map;
    LTCG_ROOTS;
};

namespace PDBCRC32 { unsigned long __stdcall SigForPbCb(unsigned char* pb, unsigned int cb, unsigned long ulSeed); }  // 0x412200
template<class T> class HashClassCRC {
public:
    static unsigned long Hash(unsigned long k) { return PDBCRC32::SigForPbCb((unsigned char*)&k, sizeof(k), 0); }
};
template<class T, int A, int B> class LHashClass2 {
public:
    static unsigned long Hash(unsigned long k) { return k >> 3; }
};
class RvaTargetHashClass {
public:
    static unsigned long Hash(unsigned long k) { return k; }
};
struct WEAK_DEFAULT { EXTERNAL* pext; MOD* pmod; };

template<class K, class V, class H> class Map {
public:
    Array<K> rgKey;             // 0x00 keys; cItem is the table size (the modulus)
    Array<V> rgVal;             // 0x0c
    ISet isetUsed;              // 0x18 slot holds a key
    ISet isetDeleted;           // 0x24 slot was deleted (the probe continues)
    unsigned int cEntries;      // 0x30
    Map(unsigned int);
    ~Map()      // out of line (0x47a170) in the EH funclets of grow; inlined in the atexit destructors
    {
        if (isetDeleted.rg != NULL)
            HeapFree(Heap::hheap, 0, isetDeleted.rg);
        if (isetUsed.rg != NULL)
            HeapFree(Heap::hheap, 0, isetUsed.rg);
        if (rgVal.rg != NULL)
            HeapFree(Heap::hheap, 0, rgVal.rg);
        if (rgKey.rg != NULL)
            HeapFree(Heap::hheap, 0, rgKey.rg);
    }
    int add(K k, V v);
    int remove(K k);
    int transfer(K k, V* pv);
    void clear();
    void swap(Map& m);                                          // elsewhere
protected:
    int find(K k, unsigned int* pi) const;
    int grow();
    friend void __stdcall SaveTkEmitPcon_TCE(unsigned int, CON*);
    friend void __stdcall SavePconTkMOD(CON*, unsigned int, MOD*);
    friend void __stdcall BuildTokenMap(IMAGE*);
    friend bool __stdcall ColorTkEmit(ST*, unsigned int);
    friend void __stdcall ColorPCON(ST*, CON*);
    friend void __stdcall MarkCOMEntrypoints(void);
    friend void __stdcall DisplayDiscardedPcon(CON*, NODE*);
    LTCG_ROOTS;
};

template<class K, class V, class H> class EnumMap {
public:
    EnumMap(Map<K, V, H>* pm) : pmap(pm), iCur(-1) {}
    virtual int next();
    virtual void reset() { iCur = -1; }
    Map<K, V, H>* pmap;         // 0x04
    int iCur;                   // 0x08
};

template<unsigned int N> class SafeStackAllocator {
public:
    virtual void Free(void* pv);
};

struct CMapToken {              // cmaptoken.obj: the old-token -> new-token map the metadata merge produced
    void* pvtbl;
    Map<unsigned int, unsigned int, HashClassCRC<unsigned int> > map;     // 0x04
};

// ---- enumerators (contrib.obj, and the combined one tce.obj defines) ----
class ENM_SEC {
public:
    bool (__stdcall* pfnNext)(ENM_SEC*);
    void (__stdcall* pfnEnd)(ENM_SEC*);
    SEC* psec;                  // 0x08 current
    SEC* psecFirst;             // 0x0c
};
class ENM_GRP {
public:
    bool (__stdcall* pfnNext)(ENM_GRP*);
    void (__stdcall* pfnEnd)(ENM_GRP*);
    GRP* pgrp;                  // 0x08 current
    SEC* psec;                  // 0x0c
};
class ENM_CON {
public:
    bool (__stdcall* pfnNext)(ENM_CON*);
    void (__stdcall* pfnEnd)(ENM_CON*);
    CON* pcon;                  // 0x08 current
    GRP* pgrp;                  // 0x0c
};
class ENM_NODE {                // every non-discarded contribution of the image, with its edge list
public:
    bool (__stdcall* pfnNext)(ENM_NODE*);       // 0x00
    void (__stdcall* pfnEnd)(ENM_NODE*);        // 0x04
    EDGELIST* pel;              // 0x08 edge list of pcon
    CON* pcon;                  // 0x0c current contribution
    ENM_SEC esec;               // 0x10
    ENM_GRP egrp;               // 0x20
    ENM_CON econ;               // 0x30
    CON* pconNext;              // 0x40 look-ahead
};
bool __stdcall FNextEnmNode(ENM_NODE*);                 // 0x498330
void __stdcall InitEnmNode(ENM_NODE*, IMAGE*);          // 0x498280
void __stdcall EndEnmCon(ENM_CON*);                     // 0x498430 (ICF'd with the other EndEnm*)
void __stdcall EndEnmGrp(ENM_GRP*);
void __stdcall EndEnmLib(ENM_LIB*);
void __stdcall EndEnmMod(ENM_MOD*);
void __stdcall EndEnmModExt(ENM_MOD_EXT*);
void __stdcall EndEnmNode(ENM_NODE*);
void __stdcall EndEnmSec(ENM_SEC*);
bool __stdcall FNextEnmSec(ENM_SEC*);                   // 0x428110
bool __stdcall FNextEnmGrp(ENM_GRP*);                   // 0x428140
bool __stdcall FNextEnmCon(ENM_CON*);                   // 0x428180

// other modules
GRP* __stdcall PgrpFind(SEC* psec, const char* szName);                                         // 0x426b50
CON* __stdcall PconSelectedComdat(CON* pcon);                                                   // 0x42b4c0
void __stdcall CorFatal(MOD* pmod, unsigned int msg, long hr, bool f);                          // 0x429da0
unsigned int __stdcall TkEmitFromPTkMod(const TKMOD* ptkmod);                                   // 0x455e90
template<class T, class S> unsigned int __stdcall TkFromCoffSym(T* p, S* psym);                 // 0x4944f0
MOD* __stdcall PmodOrig(ICOFFSymRO* psym, MOD* pmodDefault);                                    // 0x480f60
wchar_t* __stdcall SzOutputSymbolName(const char* sz, bool f);                                  // 0x430bc0
void __cdecl Message(unsigned int msg, ...);                                                    // 0x44da20

extern MOD* g_pmodCIL;                                  // 0x4a5f00
extern EXTERNAL* pextEntry;                             // 0x4a5ea0
extern unsigned int g_tkEntry;                          // 0x4a59e0
extern SEC* psecIdata5;                                 // 0x4a5ec8
extern SEC* psecIdata2;                                 // 0x4a5ecc
extern SEC* psecDelayLoadDescriptor;                    // 0x4a5ed0
extern SEC* psecImportDescriptor;                       // 0x4a5ed4
extern SEC* psecXdata;                                  // 0x4a5ed8
extern SEC* psecGpData;                                 // 0x4a5ee0
extern SEC* psecException;                              // 0x4a5ee8
extern SEC* psecDebug;                                  // 0x4a5eec
extern SEC* psecData;                                   // 0x4a5ef0
extern void* pMDFilter;                                 // 0x4a599c IMetaDataFilter*: slot 4 (0x10) marks a token to keep
extern EXTERNAL** g_rgpextIsym;                         // 0x4b2b24 externals by symbol-table index
extern Map<CON*, const char*, LHashClass2<void*, 7, 3> > g_mpPconSzSym;     // 0x4b2eac [D tce.obj]

#define PfnFilterKeep(tk)   VCALL(pMDFilter, 0x10, long (__stdcall*)(void*, unsigned int), (tk))

// ---- tce.obj's own state (no publics: addresses from the code) ----
static TCETKMODINFO* s_ptkmodinfoList;      // 0x4b2b34 SavePextCommonTkMODInfoTCE
static TCEPEXTASSOC* s_ppextassocList;      // 0x4b2b38 SavePconPextAssocTCE
static LHEAPV* s_plheapvTk;                 // 0x4b2b3c token lists and records
static LHEAPV* s_plheapvEdge;               // 0x4b2b40 edge blocks
static LHEAPV* s_plheapvAux;                // 0x4b2b44 (released by Cleanup_TCE)
static LHEAPV* s_plheapvNode;               // 0x4b2b48 edge token records, node list, name copies
static TCENODE* s_pnodeList;                // 0x4b2b74 roots handed to the coloring walk
static unsigned int s_tkEntryMark;          // 0x4b2b78 token of the managed entry point to keep

// ---------------------------------------------------------------------------------------------------------
// template bodies (instantiated explicitly below at the addresses of their original copies)
// ---------------------------------------------------------------------------------------------------------
#define BIT_SET(iset, i) ((iset).rg[(i) >> 5] |= 1u << ((i) & 0x1f))

template<class K, class V, class H> Map<K, V, H>::Map(unsigned int)
{
    rgKey.rg = (K*)HeapAlloc(Heap::hheap, 0, sizeof(K));
    if (rgKey.rg == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY, _ReturnAddress());
    rgKey.cAlloc = 1;
    rgKey.cItem = 1;
    rgVal.rg = (V*)HeapAlloc(Heap::hheap, 0, sizeof(V));
    if (rgVal.rg == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY, _ReturnAddress());
    rgVal.cAlloc = 1;
    rgVal.cItem = 1;
    isetUsed.rg = NULL;
    isetUsed.cdw = 0;
    isetUsed.cAlloc = 0;
    isetDeleted.rg = NULL;
    isetDeleted.cdw = 0;
    isetDeleted.cAlloc = 0;
    cEntries = 0;
}

template<class K, class V, class H> void Map<K, V, H>::clear()
{
    cEntries = 0;
    if (isetUsed.rg != NULL) {
        HeapFree(Heap::hheap, 0, isetUsed.rg);
        isetUsed.rg = NULL;
    }
    isetUsed.cAlloc = 0;
    isetUsed.cdw = 0;
    if (isetDeleted.rg != NULL) {
        HeapFree(Heap::hheap, 0, isetDeleted.rg);
        isetDeleted.rg = NULL;
    }
    isetDeleted.cAlloc = 0;
    isetDeleted.cdw = 0;
    if (rgKey.rg != NULL) {
        HeapFree(Heap::hheap, 0, rgKey.rg);
        rgKey.rg = NULL;
    }
    rgKey.cAlloc = 0;
    rgKey.cItem = 0;
    if (rgVal.rg != NULL) {
        HeapFree(Heap::hheap, 0, rgVal.rg);
        rgVal.rg = NULL;
    }
    rgVal.cAlloc = 0;
    rgVal.cItem = 0;
}

template<class K, class V, class H> int Map<K, V, H>::find(K k, unsigned int* pi) const
{
    unsigned int c = rgKey.cItem;
    unsigned int h = H::Hash((unsigned long)k) % c;
    unsigned int iFree = (unsigned int)-1;
    unsigned int i = h;
    do {
        if (i < isetUsed.cdw * 32 && (isetUsed.rg[i >> 5] & (1u << (i & 0x1f))) != 0) {
            if (rgKey.rg[i] == k) {
                *pi = i;
                return 1;
            }
        } else {
            if (iFree == (unsigned int)-1)
                iFree = i;
            if (i >= isetDeleted.cdw * 32 || (isetDeleted.rg[i >> 5] & (1u << (i & 0x1f))) == 0)
                break;
        }
        i = (i + 1) & -(unsigned int)(i + 1 < c);
    } while (i != h);
    *pi = iFree;
    return 0;
}

template<class K, class V, class H> int Map<K, V, H>::add(K k, V v)
{
    unsigned int i;
    if (find(k, &i)) {
        rgVal.rg[i] = v;
        return 1;
    }
    if (i == (unsigned int)-1)
        return 0;
    if (i < isetDeleted.cdw * 32)
        isetDeleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (isetUsed.ensureRoomFor(i))
        BIT_SET(isetUsed, i);
    rgKey.rg[i] = k;
    rgVal.rg[i] = v;
    grow();
    return 1;
}

template<class K, class V, class H> int Map<K, V, H>::remove(K k)
{
    unsigned int i;
    if (find(k, &i)) {
        if (i < isetUsed.cdw * 32)
            isetUsed.rg[i >> 5] &= ~(1u << (i & 0x1f));
        if (isetDeleted.ensureRoomFor(i))
            BIT_SET(isetDeleted, i);
        cEntries--;
    }
    return 1;
}

template<class K, class V, class H> int Map<K, V, H>::transfer(K k, V* pv)
{
    unsigned int i;
    if (find(k, &i))
        return 0;
    if (i < isetDeleted.cdw * 32)
        isetDeleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (isetUsed.ensureRoomFor(i))
        BIT_SET(isetUsed, i);
    rgKey.rg[i] = k;
    rgVal.rg[i] = *pv;
    grow();
    return 1;
}

// grows (rehashes into a table 4/3 as large) once the load passes 2/3
template<class K, class V, class H> int Map<K, V, H>::grow()
{
    cEntries++;
    if (rgKey.cItem * 2 / 3 + 1 <= cEntries) {
        Map<K, V, H> mapNew(cEntries);
        unsigned int cNew = ((rgKey.cItem * 2) / 3 & ~1u) + 2;
        if (cNew > 0x20000000 || !mapNew.rgKey.setSize(cNew) || !mapNew.rgVal.setSize(cNew))
            return 0;
        EnumMap<K, V, H> en(this);
        while (en.next()) {
            if (!mapNew.transfer(rgKey.rg[en.iCur], &rgVal.rg[en.iCur]))
                return 0;
        }
        swap(mapNew);
    }
    return 1;
}

template<class K, class V, class H> int EnumMap<K, V, H>::next()
{
    iCur++;
    while ((unsigned int)iCur < pmap->rgKey.cItem) {
        if ((unsigned int)iCur < pmap->isetUsed.cdw * 32 &&
            (pmap->isetUsed.rg[(unsigned int)iCur >> 5] & (1u << (iCur & 0x1f))) != 0)
            return 1;
        iCur++;
    }
    return 0;
}

template<unsigned int N> void SafeStackAllocator<N>::Free(void*)
{
}

// ---------------------------------------------------------------------------------------------------------
// tce.obj's file-scope objects (dynamic initializers and atexit destructors at 0x4a0600-0x4a0e49)
// ---------------------------------------------------------------------------------------------------------
// @ 0x4a0600 ??__Eg_mpPconSzSym@@YAXXZ
// @ 0x4a0d10 ??__Fg_mpPconSzSym@@YAXXZ
Map<CON*, const char*, LHashClass2<void*, 7, 3> > g_mpPconSzSym(0x400);       // 0x4b2eac /VERBOSE:REF: contribution -> symbol name
// @ 0x4a0620 ??__Es_rgCorTceInfo@@YAXXZ
// @ 0x4a0d70 ??__Fs_rgCorTceInfo@@YAXXZ
static Array<CORTCEInfo> s_rgCorTceInfo;                                      // 0x4b2ee0 managed entry points (module, token, isec)
// @ 0x4a0630 ??__Es_mpPconTk@@YAXXZ
// @ 0x4a0d90 ??__Fs_mpPconTk@@YAXXZ
static Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> > s_mpPconTk(0x400);   // 0x4b2eec contribution -> tokens it needs
// @ 0x4a0650 ??__Es_mpTkEmit@@YAXXZ
// @ 0x4a0df0 ??__Fs_mpTkEmit@@YAXXZ
static Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> > s_mpTkEmit(0x400);   // 0x4b2f20 token -> contributions emitting it

// ---------------------------------------------------------------------------------------------------------
// the functions
// ---------------------------------------------------------------------------------------------------------

// enumerates the edges of an edge list, block by block (inlined at each use in the original)
struct ENM_EDGE {
    EDGEBLK* pblk;
    unsigned int i;
    ENM_EDGE(EDGELIST* pel) : pblk(pel->pblk), i(0) {}
    __forceinline EDGE* PedgeNext()
    {
        if (pblk == NULL)
            return NULL;
        bool fMore = i < pblk->cedge;
        if (i == pblk->cedge) {
            pblk = pblk->pblkNext;
            if (pblk == NULL)
                return NULL;
            i = 0;
            fMore = pblk->cedge != 0;
        }
        if (!fMore)
            return NULL;
        return &pblk->rgedge[i++];
    }
};

// the edge list of a contribution: MOD::rgel[icon] for a contribution of its module, else the 0x40 bytes after it
__forceinline EDGELIST* PelFromPcon(CON* pcon)
{
    MOD* pmod = pcon->pmod;
    if (pcon < pmod->rgcon || pcon > pmod->rgcon + pmod->ccon)
        return (EDGELIST*)((char*)pcon + 0x40);
    return pmod->rgel + (pcon - pmod->rgcon);
}

// @ 0x00496d70
// records that the contribution pcon carries the metadata token tk
void __stdcall SaveTkEmitPcon_TCE(unsigned int tk, CON* pcon)
{
    unsigned int i;
    if (s_mpTkEmit.find(tk, &i)) {
        TkEmitTCEInfo* pinfo = s_mpTkEmit.rgVal.rg[i];
        TkEmitTCEInfo* pnode = (TkEmitTCEInfo*)PvAllocVirtHeap(&s_plheapvTk, sizeof(TkEmitTCEInfo));
        pnode->pcon = pcon;
        pnode->pnext = pinfo->pnext;
        pinfo->pnext = pnode;
        return;
    }
    TkEmitTCEInfo* pinfo = (TkEmitTCEInfo*)PvAllocVirtHeap(&s_plheapvTk, sizeof(TkEmitTCEInfo));
    if (!s_mpTkEmit.add(tk, pinfo))
        Fatal(NULL, LNK_OUTOFMEMORY);
    pinfo->pcon = pcon;
}

// @ 0x00496e00 regs: edi=pcon, ecx=pmod, tk on the stack
// pcon needs the token tk of module pmod (renumbered by the metadata merge)
void __stdcall SavePconTkMOD(CON* pcon, unsigned int tk, MOD* pmod)
{
    if (pcon->flags & 0x800)
        return;
    CMapToken* pmaptoken = pmod->pmaptoken;
    unsigned int i;
    if (!pmaptoken->map.find(tk, &i))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    unsigned int tkNew = pmaptoken->map.rgVal.rg[i];
    Array<unsigned int>* parr;
    if (!s_mpPconTk.find(pcon, &i)) {
        parr = (Array<unsigned int>*)HeapAlloc(Heap::hheap, 0, sizeof(Array<unsigned int>));
        if (parr == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        parr->rg = NULL;
        parr->cAlloc = 0;
        parr->cItem = 0;
        if (!s_mpPconTk.add(pcon, parr))
            Fatal(NULL, LNK_OUTOFMEMORY);
    } else {
        parr = s_mpPconTk.rgVal.rg[i];
    }
    if (!parr->setSize(parr->cItem + 1))
        Fatal(NULL, LNK_OUTOFMEMORY);
    parr->rg[parr->cItem - 1] = tkNew;
    SaveTkEmitPcon_TCE(tkNew, pcon);
}

// @ 0x00496ed0
// remembers pcon as associated with the symbol pext (its token is resolved once the map is known)
void __stdcall SavePconPextAssocTCE(CON* pcon, EXTERNAL* pext)
{
    TCEPEXTASSOC* p = (TCEPEXTASSOC*)PvAllocVirtHeap(&s_plheapvTk, sizeof(TCEPEXTASSOC));
    p->pcon = pcon;
    p->pext = pext;
    p->pnext = s_ppextassocList;
    s_ppextassocList = p;
}

// @ 0x00496f00
void __stdcall SavePextCommonTkMODInfoTCE(EXTERNAL* pext, unsigned int tk, MOD* pmod)
{
    TCETKMODINFO* p = (TCETKMODINFO*)PvAllocVirtHeap(&s_plheapvTk, sizeof(TCETKMODINFO));
    p->pext = pext;
    p->tk = tk;
    p->pmod = pmod;
    p->pnext = s_ptkmodinfoList;
    s_ptkmodinfoList = p;
}

// @ 0x00496f40
void __stdcall SaveCORTCEInfo(MOD* pmod, unsigned int tk, int isec)
{
    if (!s_rgCorTceInfo.setSize(s_rgCorTceInfo.cItem + 1))
        Fatal(NULL, LNK_OUTOFMEMORY);
    CORTCEInfo* pinfo = &s_rgCorTceInfo.rg[s_rgCorTceInfo.cItem - 1];
    pinfo->pmod = pmod;
    pinfo->tk = tk;
    pinfo->isec = isec;
}

// @ 0x00496f90
// after the metadata merge: attaches the new tokens to the contributions that need them
void __stdcall BuildTokenMap(IMAGE* pimage)
{
    for (unsigned int i = 0; i < s_rgCorTceInfo.cItem; i++) {
        CORTCEInfo* pinfo = &s_rgCorTceInfo.rg[i];
        MOD* pmod = pinfo->pmod;
        MOD* pmodCon = (pmod->flags & 0x40) ? g_pmodCIL : pmod;
        CON* pcon = PconSelectedComdat(&pmodCon->rgcon[pinfo->isec - 1]);
        SavePconTkMOD(pcon, pinfo->tk, pmod);
    }
    for (TCETKMODINFO* p = s_ptkmodinfoList; p != NULL; p = p->pnext)
        SavePconTkMOD(p->pext->pcon, p->tk, p->pmod);
    for (TCEPEXTASSOC* p = s_ppextassocList; p != NULL; p = p->pnext) {
        if (p->pcon->flags & 0x800)
            continue;
        CMapToken* pmaptoken = p->pext->tkmod.pmod->pmaptoken;
        unsigned int j;
        if (!pmaptoken->map.find(p->pext->tkmod.tk, &j))
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        SaveTkEmitPcon_TCE(pmaptoken->map.rgVal.rg[j], p->pcon);
    }
}

// @ 0x00497090
void __stdcall Cleanup_TCE(void)
{
    s_mpTkEmit.clear();
    if (s_rgCorTceInfo.rg != NULL) {
        HeapFree(Heap::hheap, 0, s_rgCorTceInfo.rg);
        s_rgCorTceInfo.rg = NULL;
    }
    s_rgCorTceInfo.cAlloc = 0;
    s_rgCorTceInfo.cItem = 0;
    s_mpPconTk.clear();
    g_mpPconSzSym.clear();
    FreeVirtHeap(s_plheapvNode);
    FreeVirtHeap(s_plheapvTk);
    FreeVirtHeap(s_plheapvAux);
    FreeVirtHeap(s_plheapvEdge);
}

// @ 0x00497100
// sets up the edge list of pcon; the name (for /VERBOSE:REF) is kept in g_mpPconSzSym
void __stdcall InitNodePcon(IMAGE* pimage, CON* pcon, const char* szName, bool fRoot)
{
    EDGELIST* pel = PelFromPcon(pcon);
    if (!(pcon->pmod->flags & 0x800)) {
        pel->cedgeBlk = pcon->cEdgeHint;
        if (pcon->cEdgeHint != 0)
            pel->pblk = (EDGEBLK*)PvAllocVirtHeap(&s_plheapvEdge, pcon->cEdgeHint * sizeof(EDGE) + 8);
    }
    pel->fInit = false;
    if (szName != NULL) {
        if (pimage->bFlags19c & 6) {
            char* szCopy = (char*)PvAllocVirtHeap(&s_plheapvNode, (strlen(szName) + 1 + 3) & ~3);
            memcpy(szCopy, szName, strlen(szName) + 1);
            if (!g_mpPconSzSym.add(pcon, szCopy))
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
        // dynamic initializer / terminator: ??__E.. / ??__F.. (C++), _$E / $E (the old naming)
        bool fInit = false;
        if (szName[0] == '?') {
            if (szName[1] == '?' && szName[2] == '_' && szName[3] == '_' && (szName[4] == 'E' || szName[4] == 'F'))
                fInit = true;
        } else {
            unsigned int i = (szName[0] == '_');
            if (szName[i] == '$' && szName[i + 1] == 'E')
                fInit = true;
        }
        pel->fInit = fInit;
    }
    if (fRoot) {
        TCENODE* pnode = (TCENODE*)PvAllocVirtHeap(&s_plheapvNode, sizeof(TCENODE));
        pnode->pnext = s_pnodeList;
        s_pnodeList = pnode;
        pnode->pv = pcon;
        pnode->kind = 1;
    }
    pel->fC = 0;
    pel->f8 = 0;
}

// appends an edge to pcon's list, starting a new block when the head block is full (static; regs: eax=pcon)
// @ 0x00497270
static EDGE* PedgeAlloc(CON* pcon, unsigned short wType, unsigned long ulAddend, unsigned char bClass, bool fFunc)
{
    EDGELIST* pel = PelFromPcon(pcon);
    if (pel->pblk == NULL || pel->pblk->cedge == pel->cedgeBlk) {
        pel->cedgeBlk = 8;
        EDGEBLK* pblk = (EDGEBLK*)PvAllocVirtHeap(&s_plheapvEdge, sizeof(EDGEBLK));
        pblk->pblkNext = pel->pblk;
        pel->pblk = pblk;
    }
    EDGEBLK* pblk = pel->pblk;
    EDGE* pedge = &pblk->rgedge[pblk->cedge++];
    pedge->ulAddend = ulAddend;
    pedge->wType = wType;
    pedge->bClass = bClass;
    pedge->fFunc = fFunc;
    return pedge;
}

// @ 0x00497310 regs: eax=f ecx=bClass edx=ulAddend
// an edge from pcon to the contribution pconTo
EDGE* __stdcall PedgeNew_TCE(CON* pcon, CON* pconTo, unsigned short wType, unsigned long ulAddend, unsigned char bClass, bool fFunc)
{
    EDGE* pedge = PedgeAlloc(pcon, wType, ulAddend, bClass, fFunc);
    pedge->fTkMod = 0;
    pedge->fIsym = 0;
    pedge->fTkNew = 0;
    pedge->pcon = pconTo;
    return pedge;
}

// @ 0x00497340 regs: eax=f ecx=bClass edx=ulAddend
// an edge from pcon to a metadata token of module pmod
EDGE* __stdcall PedgeNew_TCE(CON* pcon, MOD* pmod, unsigned int tk, bool fTkNew, unsigned short wType,
                             unsigned long ulAddend, unsigned char bClass, bool fFunc)
{
    EDGE* pedge = PedgeAlloc(pcon, wType, ulAddend, bClass, fFunc);
    pedge->fIsym = 0;
    pedge->fTkNew = fTkNew;
    pedge->fTkMod = 1;
    TKMOD* ptkmod = (TKMOD*)PvAllocVirtHeap(&s_plheapvNode, sizeof(TKMOD));
    pedge->ptkmod = ptkmod;
    ptkmod->tk = tk;
    ptkmod->pmod = pmod;
    return pedge;
}

// @ 0x004973a0 regs: edx=prgsym esi=pcon, prel on the stack
// the edge for one relocation of pcon, from the symbol it refers to
void __stdcall ProcessRelocForTCE(CON* pcon, COMRefPtr<ICOFFSymTabRO>& psymtab, _IMAGE_RELOCATION* prel)
{
    unsigned long ulAddend = prel->VirtualAddress;
    unsigned long isymReloc = prel->SymbolTableIndex;
    unsigned short wType = prel->Type;
    MOD* pmod = pcon->pmod;
    COMRefPtr<ICOFFSymRO> psym;
    unsigned char bClass;
    long isec;
    unsigned long dwType;
    unsigned long dwFlags;
    if (VCALL(psymtab.p, 0x10, long (__stdcall*)(void*, unsigned long, ICOFFSymRO**), isymReloc, &psym.p) < 0 ||
        VCALL(psym.p, 0x18, long (__stdcall*)(void*, unsigned char*), &bClass) < 0 ||
        VCALL(psym.p, 0x10, long (__stdcall*)(void*, long*), &isec) < 0 ||
        VCALL(psym.p, 0x28, long (__stdcall*)(void*, unsigned long*), &dwType) < 0)
        pcon->Fatal(0x4d3);
    bool fFunc = (dwType & 0x30) == 0x20;
    if (bClass == 2 || bClass == 0x69) {
        EDGE* pedge = PedgeAlloc(pcon, wType, ulAddend, bClass, fFunc);
        pedge->fTkMod = 0;
        pedge->fIsym = 1;
        pedge->isym = isymReloc;
    } else if (bClass == 0x6b) {
        unsigned int tk = TkFromCoffSym<CON, ICOFFSymRO>(pcon, psym.p);
        PedgeNew_TCE(pcon, PmodOrig(psym.p, g_pmodCIL), tk, false, wType, ulAddend, bClass, fFunc);
    } else if (isec > 0) {
        PedgeNew_TCE(pcon, &pmod->rgcon[isec - 1], wType, ulAddend, bClass, fFunc);
    }
}

// @ 0x00497580 (the symbol table argument is folded: g_rgpextIsym)
// resolves the symbol-table indexes of every edge of module pmod to EXTERNALs
void __stdcall MakeEdgePextFromISym(MOD* pmod, EXTERNAL** rgpext, unsigned long)
{
    EXTERNAL** rgpextIsym = g_rgpextIsym;
    for (unsigned int icon = 0; icon < pmod->ccon; icon++) {
        CON* pcon = &pmod->rgcon[icon];
        if (pcon->flags & 0x800)
            continue;
        EDGELIST* pel = PelFromPcon(pcon);
        if (pel == NULL)
            continue;
        ENM_EDGE enm(pel);
        EDGE* pedge;
        while ((pedge = enm.PedgeNext()) != NULL) {
            if (pedge->fIsym) {
                pedge->pext = rgpextIsym[pedge->isym];
                if (pedge->pext == NULL)
                    Fatal(NULL, LNK_INTERNALERR);
            }
        }
    }
}

// @ 0x00497650
void __stdcall PentNew_TCE(EXTERNAL* pext)
{
    TCENODE* pnode = (TCENODE*)PvAllocVirtHeap(&s_plheapvNode, sizeof(TCENODE));
    pnode->pnext = s_pnodeList;
    s_pnodeList = pnode;
    pnode->pv = pext;
    pnode->kind = 2;
}

// @ 0x00497680
void __stdcall PentNew_TCE(CON* pcon)
{
    TCENODE* pnode = (TCENODE*)PvAllocVirtHeap(&s_plheapvNode, sizeof(TCENODE));
    pnode->pnext = s_pnodeList;
    s_pnodeList = pnode;
    pnode->pv = pcon;
    pnode->kind = 1;
}

// @ 0x004976b0
void __stdcall PentNew_TCE(MOD* pmod, unsigned int tk)
{
    TCENODE* pnode = (TCENODE*)PvAllocVirtHeap(&s_plheapvNode, sizeof(TCENODE));
    pnode->pnext = s_pnodeList;
    s_pnodeList = pnode;
    TKMOD* ptkmod = (TKMOD*)PvAllocVirtHeap(&s_plheapvNode, sizeof(TKMOD));
    pnode->pv = ptkmod;
    ptkmod->tk = tk;
    ptkmod->pmod = pmod;
    pnode->kind = 3;
}

// @ 0x00497700
// resolves the edges that name a defined symbol and adds the .pdata -> unwind info edges the linker needs
void __stdcall CreateGraph_TCE(IMAGE* pimage)
{
    ENM_NODE enm;
    InitEnmNode(&enm, pimage);
    while (FNextEnmNode(&enm)) {
        ENM_EDGE enmEdge(enm.pel);
        EDGE* pedge;
        while ((pedge = enmEdge.PedgeNext()) != NULL) {
            if (pedge->fIsym && (pedge->pext->flags & 1) && pedge->pext->pcon != NULL) {
                pedge->pcon = pedge->pext->pcon;
                pedge->fIsym = 0;
            }
            if (pimage->fTce && (*(unsigned int*)((char*)pedge + 8) & 0x6000000) == 0 &&
                enm.pcon->pgrp->psec == psecException && enm.pcon->PconAssoc() != NULL) {
                CON* pconTo = pedge->pcon;
                if (pconTo->pgrp->psecA != psecXdata && pconTo->PconAssoc() != pconTo) {
                    CON* pconAssoc = (pconTo->bSelection == 5) ? pconTo->pconAssocTo : NULL;
                    if (enm.pcon->PconAssoc() == pconAssoc) {
                        EDGE* pedgeNew = PedgeAlloc(pconTo, 0xffff, 0, 0, false);
                        pedgeNew->fTkMod = 0;
                        pedgeNew->fIsym = 0;
                        pedgeNew->fTkNew = 0;
                        pedgeNew->pcon = enm.pcon;
                    }
                }
            }
        }
    }
}

// @ 0x00497850
// marks the contributions that carry token tk as reachable; true if tk was already colored
bool __stdcall ColorTkEmit(ST* pst, unsigned int tk)
{
    unsigned int i;
    TkEmitTCEInfo* pinfo;
    if (s_mpTkEmit.find(tk, &i)) {
        pinfo = s_mpTkEmit.rgVal.rg[i];
    } else {
        pinfo = (TkEmitTCEInfo*)PvAllocVirtHeap(&s_plheapvTk, sizeof(TkEmitTCEInfo));
        if (!s_mpTkEmit.add(tk, pinfo))
            Fatal(NULL, LNK_OUTOFMEMORY);
    }
    if (pinfo->fColored)
        return true;
    pinfo->fColored = true;
    for (TkEmitTCEInfo* p = pinfo; p->pcon != NULL; p = p->pnext)
        ColorPCON(pst, p->pcon);
    return false;
}

// @ 0x004978e0
// colors pcon and everything it refers to
void __stdcall ColorPCON(ST* pst, CON* pcon)
{
    if (pcon->flags & 0x2000)
        return;
    pcon->flags |= 0x2000;
    ENM_EDGE enm(PelFromPcon(pcon));
    EDGE* pedge;
    while ((pedge = enm.PedgeNext()) != NULL) {
        if (pedge->fTkMod) {
            unsigned int tk = TkEmitFromPTkMod(pedge->ptkmod);
            if (!ColorTkEmit(pst, tk)) {
                long hr = PfnFilterKeep(tk);
                if (hr < 0)
                    CorFatal(NULL, 0x4bf, hr, false);
            }
        } else if (!pedge->fIsym) {
            ColorPCON(pst, pedge->pcon);
        }
    }
    unsigned int i;
    if (s_mpPconTk.find(pcon, &i)) {
        Array<unsigned int>* parr = s_mpPconTk.rgVal.rg[i];
        s_mpPconTk.remove(pcon);
        for (unsigned int j = 0; j < parr->cItem; j++) {
            unsigned int tk = parr->rg[j];
            unsigned int k;
            if (!s_mpTkEmit.find(tk, &k) || !s_mpTkEmit.rgVal.rg[k]->fColored) {
                long hr = PfnFilterKeep(tk);
                if (hr < 0)
                    CorFatal(NULL, 0x4bf, hr, false);
            }
        }
        if (parr->rg != NULL)
            HeapFree(Heap::hheap, 0, parr->rg);
        HeapFree(Heap::hheap, 0, parr);
    }
}

// @ 0x00497a90
// keeps the managed entry points (and the tokens they need) alive
void __stdcall MarkCOMEntrypoints(void)
{
    long hr;
    if (s_tkEntryMark != 0) {
        hr = PfnFilterKeep(s_tkEntryMark);
        if (hr < 0)
            CorFatal(NULL, 0x4bf, hr, false);
    }
    EXTERNAL* pext = pextEntry;
    for (unsigned int i = 0; i < s_rgCorTceInfo.cItem; i++) {
        CORTCEInfo* pinfo = &s_rgCorTceInfo.rg[i];
        MOD* pmod = pinfo->pmod;
        MOD* pmodCon = (pmod->flags & 0x40) ? g_pmodCIL : pmod;
        CON* pcon = &pmodCon->rgcon[pinfo->isec - 1];
        if (pcon != NULL && (!(pcon->flags & 0x1000) || (pext != NULL && pcon == pext->pcon))) {
            CMapToken* pmaptoken = pmod->pmaptoken;
            unsigned int j;
            if (!pmaptoken->map.find(pinfo->tk, &j))
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
            hr = PfnFilterKeep(pmaptoken->map.rgVal.rg[j]);
            if (hr < 0)
                CorFatal(NULL, 0x4bf, hr, false);
        }
    }
    if (g_tkEntry != 0 && pext->pcon != NULL) {
        hr = PfnFilterKeep(g_tkEntry);
        if (hr < 0)
            CorFatal(NULL, 0x4bf, hr, false);
    }
}

// @ 0x00497bd0
// colors from every root recorded with PentNew_TCE
void __stdcall WalkGraphEntryPoints_TCE(ST* pst)
{
    MarkCOMEntrypoints();
    for (TCENODE* pnode = s_pnodeList; pnode != NULL; pnode = pnode->pnext) {
        TKMOD* ptkmod = NULL;
        CON* pcon = NULL;
        if (pnode->kind == 1) {
            pcon = (CON*)pnode->pv;
        } else if (pnode->kind == 2) {
            EXTERNAL* pext = (EXTERNAL*)pnode->pv;
            if (!(pext->flags & 1))
                continue;
            if (pext->isec == -1 && (pext->flags & 0x20))
                ptkmod = &pext->tkmod;
            else
                pcon = pext->pcon;
        } else if (pnode->kind == 3) {
            ptkmod = (TKMOD*)pnode->pv;
        } else {
            continue;
        }
        if (ptkmod != NULL) {
            unsigned int tk = TkEmitFromPTkMod(ptkmod);
            if (!ColorTkEmit(pst, tk)) {
                long hr = PfnFilterKeep(tk);
                if (hr < 0)
                    CorFatal(NULL, 0x4bf, hr, false);
            }
            continue;
        }
        if (pcon != NULL)
            ColorPCON(pst, pcon);
    }
}

// @ 0x00497c70 regs: eax=psec ebx=wszMod edi=plib esi=szGrp
// discards the contributions of module wszMod from library plib in group szGrp of psec
__declspec(noinline) void __stdcall DiscardPCONsLibGroup(LIB* plib, SEC* psec, const char* szGrp, const wchar_t* wszMod)
{
    GRP* pgrp = PgrpFind(psec, szGrp);
    CON* pcon = pgrp->pconFirst;
    if (pcon == NULL)
        return;
    while (pcon->pmod->plib != plib) {
        pcon = pcon->pconNextGrp;
        if (pcon == NULL)
            return;
    }
    do {
        if (pcon->pmod->plib != plib)
            return;
        if (wcscmp(pcon->pmod->szName, wszMod) == 0)
            pcon->flags |= 0x800;
        pcon = pcon->pconNextGrp;
    } while (pcon != NULL);
}

// @ 0x00497cf0 regs: eax=psecNull edx=psecNull edi=szNull
// an import descriptor module whose contributions were all discarded takes its stub contributions (in the
// libraries rgplib) and its terminator symbol with it
void __stdcall RemoveStaleRefs(IMAGE* pimage, Array<LIB*>& rgplib, const char* szNull, SEC* psecNull,
                               const char* szGrp, SEC* psec1, const char* sz1, SEC* psec2, const char* sz2,
                               SEC* psec3, const char* sz3, SEC* psec4, const char* sz4, SEC* psec5, const char* sz5)
{
    if (psecNull == NULL)
        return;
    GRP* pgrp = PgrpFind(psecNull, szGrp);
    if (pgrp == NULL)
        return;
    CON* pcon = pgrp->pconFirst;
    LIB* plib = pcon->pmod->plib;
    bool fKept = false;
    CON* pconPrev = pcon;
    while (pcon->pconNextGrp != NULL) {
        unsigned long cbColored = 0;
        pconPrev = pcon;
        for (;;) {
            if (wcscmp(pcon->pmod->szName, pconPrev->pmod->szName) != 0)
                break;
            if (pcon->flags & 0x2000)
                cbColored += pcon->cb;
            unsigned int i = 0;
            for (; i < rgplib.cItem; i++) {
                if (rgplib.rg[i] == plib)
                    break;
            }
            if (i >= rgplib.cItem) {
                if (rgplib.cItem + 1 > 0x20000000 || !rgplib.setSize(rgplib.cItem + 1))
                    Fatal(NULL, LNK_OUTOFMEMORY);
                rgplib.rg[rgplib.cItem - 1] = plib;
            }
            CON* pconNext = pcon->pconNextGrp;
            pconPrev = pcon;
            pcon = pconNext;
            if (pcon == NULL) {
                plib = NULL;
                break;
            }
            plib = pcon->pmod->plib;
        }
        if (cbColored == (pimage->fStubIsLarge ? 8u : 4u)) {
            pconPrev->flags |= 0x800;
            for (unsigned int i = 0; i < rgplib.cItem; i++) {
                if (sz1 != NULL)
                    DiscardPCONsLibGroup(rgplib.rg[i], psec1, szGrp, pconPrev->pmod->szName);
                if (sz2 != NULL)
                    DiscardPCONsLibGroup(rgplib.rg[i], psec2, szGrp, pconPrev->pmod->szName);
                if (sz3 != NULL)
                    DiscardPCONsLibGroup(rgplib.rg[i], psec3, szGrp, pconPrev->pmod->szName);
                if (sz4 != NULL && PgrpFind(psec4, szGrp) != NULL)
                    DiscardPCONsLibGroup(rgplib.rg[i], psec4, szGrp, pconPrev->pmod->szName);
                if (sz5 != NULL && PgrpFind(psec5, szGrp) != NULL)
                    DiscardPCONsLibGroup(rgplib.rg[i], psec5, szGrp, pconPrev->pmod->szName);
            }
        } else {
            fKept = true;
        }
        rgplib.setSize(0);
        if (pcon == NULL)
            break;
    }
    if (fKept)
        return;
    bool fNew;
    ELEMENT* pelement = PelementLookup_HT(szNull, pimage->pst->pht, false, NULL, &fNew);
    if (pelement != NULL && pelement->pv != NULL)
        ((EXTERNAL*)pelement->pv)->pcon->flags |= 0x800;
}

// @ 0x00497f90 regs: edi=pimage
// drops the import-descriptor stubs (and the delay-load ones) of modules whose imports are all unreferenced
void __stdcall RemoveStaleRefs_TCE(IMAGE* pimage)
{
    Array<LIB*> rgplib;
    rgplib.rg = (LIB**)HeapAlloc(Heap::hheap, 0, 5 * sizeof(LIB*));
    if (rgplib.rg == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    rgplib.cAlloc = 5;
    rgplib.cItem = 5;
    rgplib.setSize(0);
    RemoveStaleRefs(pimage, rgplib, "__NULL_IMPORT_DESCRIPTOR", psecIdata2, ".idata$2", psecIdata5, ".idata$5",
                    psecImportDescriptor, ".idata$6", NULL, NULL, NULL, NULL, NULL, NULL);
    SEC* psecDelay = (pimage->wMachine == 0x200) ? psecGpData : psecData;
    RemoveStaleRefs(pimage, rgplib, "__NULL_DELAY_IMPORT_DESCRIPTOR", psecDelayLoadDescriptor, ".didat$2", psecDelay,
                    ".didat$5", NULL, NULL, psecDelayLoadDescriptor, ".didat$7", psecDelayLoadDescriptor, ".didat$8",
                    NULL, NULL);
}

// @ 0x004980c0
// /VERBOSE:REF: prints one discarded contribution (nothing for debug-section ones)
void __stdcall DisplayDiscardedPcon(CON* pcon, NODE*)
{
    wchar_t rgchName[0x200];
    const char* szSym = NULL;
    wchar_t* wszName;
    unsigned int msg;
    unsigned int i;
    if (g_mpPconSzSym.find(pcon, &i))
        szSym = g_mpPconSzSym.rgVal.rg[i];
    if (szSym != NULL) {
        wszName = SzOutputSymbolName(szSym, true);
        msg = 0x233a;
    } else {
        if (pcon->pgrp->psec == psecDebug)
            return;
        wszName = WszDupUtf8(pcon->pgrp->szName);
        msg = 0x233c;
    }
    if (wszName == NULL)
        return;
    if (fStdOutConsole)
        _cputws(L"    ");
    else
        fputws(L"    ", pfileStdOut);
    if (pcon->pmod->flags & 0x800) {
        wchar_t* wszSym = WszDupUtf8(szSym);
        Message(0x233b, wszSym);
        HeapFree(Heap::hheap, 0, wszSym);
    } else {
        Message(msg, wszName, pcon->SzComName(rgchName, 0x200));
    }
    HeapFree(Heap::hheap, 0, wszName);
}

// @ 0x00498230
void __stdcall Verbose_TCE(IMAGE* pimage)
{
    ENM_NODE enm;
    InitEnmNode(&enm, pimage);
    while (FNextEnmNode(&enm)) {
        if (!(enm.pcon->flags & 0x2000))
            DisplayDiscardedPcon(enm.pcon, NULL);
    }
}

// @ 0x00498280 regs: eax=penm ecx=pimage
// starts the enumeration of every non-discarded contribution of the image
void __stdcall InitEnmNode(ENM_NODE* penm, IMAGE* pimage)
{
    penm->pfnNext = FNextEnmNode;
    penm->pfnEnd = EndEnmNode;
    penm->pconNext = NULL;
    penm->esec.pfnNext = FNextEnmSec;
    penm->esec.pfnEnd = EndEnmSec;
    penm->esec.psec = NULL;
    penm->esec.psecFirst = pimage->psecFirst;
    for (;;) {
        SEC* psec = penm->esec.psec ? penm->esec.psec->psecNext : penm->esec.psecFirst;
        penm->esec.psec = psec;
        if (psec == NULL)
            return;
        penm->egrp.pfnNext = FNextEnmGrp;
        penm->egrp.pfnEnd = EndEnmGrp;
        penm->egrp.pgrp = NULL;
        penm->egrp.psec = psec;
        for (;;) {
            GRP* pgrp = penm->egrp.pgrp ? penm->egrp.pgrp->pgrpNext : penm->egrp.psec->pgrpFirst;
            penm->egrp.pgrp = pgrp;
            if (pgrp == NULL)
                break;
            penm->econ.pfnNext = FNextEnmCon;
            penm->econ.pfnEnd = EndEnmCon;
            penm->econ.pcon = NULL;
            penm->econ.pgrp = pgrp;
            for (;;) {
                CON* pcon = penm->econ.pcon ? penm->econ.pcon->pconNextGrp : penm->econ.pgrp->pconFirst;
                penm->econ.pcon = pcon;
                if (pcon == NULL)
                    break;
                if (!(pcon->flags & 0x800)) {
                    penm->pconNext = pcon;
                    return;
                }
            }
        }
    }
}

// @ 0x00498330
// the next non-discarded contribution (one ahead: pconNext is the following one)
bool __stdcall FNextEnmNode(ENM_NODE* penm)
{
    CON* pcon = penm->pconNext;
    if (pcon == NULL)
        return false;
    penm->pcon = pcon;
    penm->pel = PelFromPcon(pcon);
    for (;;) {
        for (;;) {
            CON* pconNext = penm->econ.pcon ? penm->econ.pcon->pconNextGrp : penm->econ.pgrp->pconFirst;
            penm->econ.pcon = pconNext;
            if (pconNext == NULL)
                break;
            if (!(pconNext->flags & 0x800)) {
                penm->pconNext = pconNext;
                return true;
            }
        }
        GRP* pgrp;
        for (;;) {
            pgrp = penm->egrp.pgrp ? penm->egrp.pgrp->pgrpNext : penm->egrp.psec->pgrpFirst;
            penm->egrp.pgrp = pgrp;
            if (pgrp != NULL)
                break;
            SEC* psec = penm->esec.psec ? penm->esec.psec->psecNext : penm->esec.psecFirst;
            penm->esec.psec = psec;
            if (psec == NULL) {
                penm->pconNext = NULL;
                return true;
            }
            penm->egrp.pfnNext = FNextEnmGrp;
            penm->egrp.pfnEnd = EndEnmGrp;
            penm->egrp.pgrp = NULL;
            penm->egrp.psec = psec;
        }
        penm->econ.pfnNext = FNextEnmCon;
        penm->econ.pfnEnd = EndEnmCon;
        penm->econ.pcon = NULL;
        penm->econ.pgrp = pgrp;
    }
}

// the end-of-enumeration hooks do nothing; ICF folds them (and SafeStackAllocator<4096>::Free) into one
// @ 0x00498430
void __stdcall EndEnmCon(ENM_CON*)
{
}
// @ 0x00498430
void __stdcall EndEnmGrp(ENM_GRP*)
{
}
// @ 0x00498430
void __stdcall EndEnmLib(ENM_LIB*)
{
}
// @ 0x00498430
void __stdcall EndEnmMod(ENM_MOD*)
{
}
// @ 0x00498430
void __stdcall EndEnmModExt(ENM_MOD_EXT*)
{
}
// @ 0x00498430
void __stdcall EndEnmNode(ENM_NODE*)
{
}
// @ 0x00498430
void __stdcall EndEnmSec(ENM_SEC*)
{
}
// @ 0x00498430
template void SafeStackAllocator<4096>::Free(void*);

// @ 0x00498440
template Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >::Map(unsigned int);
// @ 0x00498440
template Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::Map(unsigned int);
// @ 0x00498440
template Map<unsigned long, unsigned int, RvaTargetHashClass>::Map(unsigned int);
// @ 0x00498440
template Map<CON*, CON*, LHashClass2<void*, 7, 3> >::Map(unsigned int);
// @ 0x00498440
template Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::Map(unsigned int);
// @ 0x00498440
template Map<CON*, const char*, LHashClass2<void*, 7, 3> >::Map(unsigned int);
// @ 0x00498440
template Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> >::Map(unsigned int);
// @ 0x00498440
template Map<MOD*, unsigned long, LHashClass2<void*, 7, 3> >::Map(unsigned int);
// @ 0x00498440
template Map<MOD*, Array<CON*>*, LHashClass2<void*, 7, 3> >::Map(unsigned int);

// @ 0x00498510
template void Map<CON*, const char*, LHashClass2<void*, 7, 3> >::clear();

// @ 0x004985c0 regs: eax=key ebx=value
template int Map<CON*, const char*, LHashClass2<void*, 7, 3> >::add(CON*, const char*);

// @ 0x00498680
template<> int Array<CORTCEInfo>::setSize(unsigned int c)
{
    if (c > 0x15555555)
        return 0;
    CORTCEInfo* pv = rg;
    unsigned int n = cAlloc;
    if (cAlloc < c) {
        n = cAlloc * 3 / 2;
        if (c > n)
            n = c;
        if (n > 0x15555555)
            n = 0x15555555;
        pv = (CORTCEInfo*)HeapAlloc(Heap::hheap, 0, n * sizeof(CORTCEInfo));
        if (pv == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
        if (rg != NULL) {
            for (unsigned int i = 0; i < cItem; i++)
                pv[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
    }
    cAlloc = n;
    rg = pv;
    cItem = c;
    return 1;
}

// @ 0x00498770
template void Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::clear();

// @ 0x00498820 regs: eax=key ebx=value
template int Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::add(CON*, Array<unsigned int>*);

// @ 0x004988e0 regs: ecx
template int Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::remove(CON*);

// @ 0x00498960
template void Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::clear();

// @ 0x00498a10 regs: eax=key ebx=value
template int Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::add(unsigned int, TkEmitTCEInfo*);

// @ 0x00498ad0 regs: edi=this
template int Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::grow();
// @ 0x00498ad0
template int Map<CON*, const char*, LHashClass2<void*, 7, 3> >::grow();

// @ 0x00498c00 regs: esi=this
template int Map<unsigned int, unsigned int, HashClassCRC<unsigned int> >::find(unsigned int, unsigned int*) const;
// @ 0x00498c00
template int Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::find(unsigned int, unsigned int*) const;

// @ 0x00498cd0 regs: edi=this
template int Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::grow();

// @ 0x00498df0
template int EnumMap<unsigned int, unsigned int, HashClassCRC<unsigned int> >::next();
// @ 0x00498df0
template int EnumMap<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::next();
// @ 0x00498df0
template int EnumMap<unsigned long, unsigned int, RvaTargetHashClass>::next();
// @ 0x00498df0
template int EnumMap<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<CON*, CON*, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<CON*, MOD*, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<CON*, const char*, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<EXTERNAL*, unsigned __int64, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<MOD*, unsigned long, LHashClass2<void*, 7, 3> >::next();
// @ 0x00498df0
template int EnumMap<MOD*, Array<CON*>*, LHashClass2<void*, 7, 3> >::next();

// @ 0x00498e50
template int Map<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::transfer(CON*, Array<unsigned int>**);
// @ 0x00498e50
template int Map<CON*, const char*, LHashClass2<void*, 7, 3> >::transfer(CON*, const char**);

// @ 0x00498ef0
template int Map<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::transfer(unsigned int, TkEmitTCEInfo**);
