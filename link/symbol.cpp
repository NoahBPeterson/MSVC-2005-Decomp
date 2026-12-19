// symbol.obj (link.exe 0x495120-0x496d65): the external symbol table (ST): lookup and definition of EXTERNALs, the
// module-reference lists on an undefined external, the sorted views of the table, the "fuzzy" search for a symbol
// by its undecorated/decorated variants in the objects and the libraries, the UTF-16 string table and the small
// pool allocator it uses. First draft: status in symbol.md.
#include "link.h"

#pragma warning(disable: 4311 4312 4244 4355 4018 4146 4090 4102 4700)

/* local declarations: to merge into the shared headers */
// ---------------------------------------------------------------------------------------------------------
// LTCG_ROOTS as src/c1/c1.h: lets the generated forwarders call private/protected members
// ---------------------------------------------------------------------------------------------------------
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

struct CON;
struct MOD;
struct LIB;
struct ST;
struct EXTERNAL;
struct ENM_CON;
struct LSL;
class IMAGE;

// ---- COM-style plumbing used by PmodOrig ---------------------------------------------------------------
struct IUnk {
    virtual long __stdcall QueryInterface(const GUID&, void**) = 0;
    virtual unsigned long __stdcall AddRef(void) = 0;
    virtual unsigned long __stdcall Release(void) = 0;
};
struct ILinkDataRO : IUnk {
    virtual long __stdcall GetData(const unsigned char** ppb, unsigned long* pcb) = 0;
};
struct ICOFFObj : IUnk {                        // the COFF view of a module (MOD+0xb8): slot 15 maps a symbol to its module token
    virtual long __stdcall vf3(void) = 0;  virtual long __stdcall vf4(void) = 0;  virtual long __stdcall vf5(void) = 0;
    virtual long __stdcall vf6(void) = 0;  virtual long __stdcall vf7(void) = 0;  virtual long __stdcall vf8(void) = 0;
    virtual long __stdcall vf9(void) = 0;  virtual long __stdcall vf10(void) = 0; virtual long __stdcall vf11(void) = 0;
    virtual long __stdcall vf12(void) = 0; virtual long __stdcall vf13(void) = 0; virtual long __stdcall vf14(void) = 0;
    virtual long __stdcall ObjtkFromSzSymbol(ILinkDataRO* pld, unsigned __int64* ptok) = 0;     // 15  0x3c
};
class CLinkDataRO : public ILinkDataRO {        // 0x14 bytes (objfile.obj owns the vftable and the methods)
public:
    unsigned long cRef;         // 0x04
    bool fStatic;               // 0x08
    bool fBorrowed;             // 0x09
    unsigned char* pb;          // 0x0c
    unsigned long cb;           // 0x10
    static void* operator new(size_t cb) { return PvAllocInl(cb); }
    CLinkDataRO() : cRef(0), fStatic(false), fBorrowed(false), pb(NULL), cb(0) { }
    virtual long __stdcall QueryInterface(const GUID&, void**);
    virtual unsigned long __stdcall AddRef(void);
    virtual unsigned long __stdcall Release(void);
    virtual long __stdcall GetData(const unsigned char** ppb, unsigned long* pcb);
    __forceinline void Init(unsigned char* pbIn, unsigned long cbIn, bool fBorrow)     // 0x421f00
    {
        if (fBorrow) {
            fBorrowed = true;
            cb = cbIn;
            pb = pbIn;
            return;
        }
        fBorrowed = false;
        if (pb == NULL) {
            cb = cbIn;
            pb = (unsigned char*)PvAllocInl(cbIn);
            memcpy(pb, pbIn, cb);
        }
    }
};

// ---- containers (image.obj / shared.obj / incr.obj own the code) ---------------------------------------
template<class T> class Array {                // growable vector
public:
    T* rg;                      // 0x00
    unsigned int c;             // 0x04 elements in use
    unsigned int cMax;          // 0x08
    Array() : rg(0), c(0), cMax(0) { }
    ~Array() { if (rg) HeapFree(Heap::hheap, 0, rg); }
    int setSize(unsigned int cNew);
    int append(const T& t);
};
template<class A, int B, int C> class LHashClass2 { };
struct WEAK_DEFAULT { EXTERNAL* pextDefault; EXTERNAL* pextAlias; };
template<class K, class V, class H> class Map {
public:
    int map(K k, V* pv) const;
};

// ---- linker records, by offset (only what this module touches) ----------------------------------------
struct StringTableBase { BLK blk; };                        // shared.obj: the names (offset 0 reserved)

struct MODNODE {                // 0x14 bytes: more than one module refers to an undefined external
    MODNODE* pnext;             // 0x00
    MOD* rgpmod[4];             // 0x04
};

struct EXTERNAL {               // one external symbol (g_cbExternal bytes)
    unsigned long flags;        // 0x00 1 defined, 2 [PmodOrig skips], 0x10, 0x100 replaced by a decorated twin, 0x200 alias is a mangled
                                //      "name.#", 0x1000: the module list at 0x28 is a MODNODE chain
    unsigned long ibName;       // 0x04 offset of the name in the string table
    unsigned long ulValue;      // 0x08
    long isec;                  // 0x0c -1: absolute / undefined
    CON* pcon;                  // 0x10
    char* szAlias;              // 0x14
    unsigned short wType;       // 0x18
    unsigned char b1a;          // 0x1a bit 0: function
    unsigned char b1b;
    unsigned long ibData;       // 0x1c
    EXTERNAL** ppextPrev;       // 0x20 link in the undefined list
    EXTERNAL* pextNext;         // 0x24
    void* pvMods;               // 0x28 a MOD*, or a MODNODE chain when flags & 0x1000
    MOD* PmodOrig(ST* pst);                                 // 0x495200
    EXTERNAL* PextWeak(void);                               // 0x496a40
};
struct ST : StringTableBase {   // the external symbol table (0x28 bytes)
    HT* pht;                    // 0x0c
    LHEAPV* plheapv;            // 0x10 EXTERNALs come from here when not incremental
    EXTERNAL** rgpext;          // 0x14 sorted by name (cached)
    void* pv18;                 // 0x18 sorted copies released by AllowInserts
    void* pv1c;                 // 0x1c
    EXTERNAL* pextUndef;        // 0x20 head of the undefined list
    EXTERNAL** ppextTail;       // 0x24
    EXTERNAL* LookupExternSz(const char* sz, bool* pfNew, unsigned long ibData);    // 0x495230
    EXTERNAL* LookupExternSz(const wchar_t* sz, bool* pfNew);                       // 0x495300
    EXTERNAL* SearchExternSz(const char* sz);                                       // 0x495340
    void AllowInserts(void);                                                        // 0x4958b0
};
struct CON {
    unsigned long rva;          // 0x00
    unsigned long flags;        // 0x04
    const wchar_t* szLib;       // 0x08 (the library/object name the symbol came from, see FuzzyBsearch)
    unsigned long dw0c;         // 0x0c
    MOD* pmod;                  // 0x10
    unsigned char pad14[0x40 - 0x14];
    wchar_t* SzComName(wchar_t* rgch, unsigned int cch) const;                      // 0x429940
};
struct MOD {
    const wchar_t* szName;      // 0x00
    unsigned char pad04[0xb8 - 4];
    ICOFFObj* pobj;             // 0xb8
    unsigned char padbc[0x100 - 0xbc];
    __declspec(noreturn) void __cdecl Fatal(unsigned int msg, ...) const;           // 0x47f230
};
struct LIB {                    // an opened library (lnkp1.obj ProcessLib reads its member table)
    const wchar_t* szName;      // 0x00
    unsigned char pad04[0x18 - 4];
    unsigned long csym;         // 0x18 public symbols
    unsigned char pad1c[0x28 - 0x1c];
    char** rgszSym;             // 0x28 sorted symbol names
    unsigned char pad2c[4];
    unsigned long flags;        // 0x30 1: sorted (bsearch), 4: skip
    unsigned char pad34[0x44 - 0x34];
    LIB* plibNext;              // 0x44
};
class IMAGE {
public:
    unsigned char pad0[0x52];
    unsigned short wCharacteristics;    // 0x52 bit 13: DLL
    unsigned char pad54[0x174 - 0x54];
    int clrType;                // 0x174
    bool fCLRStub;              // 0x178
    unsigned char pad179[0x23c - 0x179];
    LIB* plibHead;              // 0x23c
    unsigned char pad240[0x250 - 0x240];
    ST* pst;                    // 0x250
    unsigned char pad254[0x3c4 - 0x254];
    bool fMixedMsil;            // 0x3c4
    bool fMsilMod;              // 0x3c5
};

class ENM_MOD_EXT {             // enumerates the modules that reference an undefined external
public:
    bool (__stdcall* pfnNext)(ENM_MOD_EXT*);        // 0x00
    void (__stdcall* pfnEnd)(ENM_CON*);             // 0x04
    MOD* pmod;                  // 0x08 the module the last call returned
    EXTERNAL* pext;             // 0x0c
    MODNODE* pnode;             // 0x10
    unsigned int ich;           // 0x14
};
void __stdcall EndEnmCon(ENM_CON*);                                                 // 0x498430 tce.obj
bool __stdcall FNextEnmModExt(ENM_MOD_EXT* penm);                                   // 0x495530
void __stdcall SetDefinedExt(EXTERNAL* pext, bool fDefined, ST* pst);               // 0x495370 regs: al, esi
void __stdcall AddReferenceExt(EXTERNAL* pext, MOD* pmod);                          // 0x495440 regs: esi, edi

// ---- the pool allocator (a chain of chunks) and the UTF-16 string table built on it ---------------------
template<int N> class POOL {
public:
    struct CHUNK {
        unsigned int cbFree;    // 0x00
        unsigned char* pbFree;  // 0x04
        CHUNK* pnext;           // 0x08
        // data follows
    };
    CHUNK* pchunkHead;          // 0x00
    CHUNK* pchunkCur;           // 0x04
    unsigned int cbTotal;       // 0x08
    unsigned int cbChunk;       // 0x0c
    bool fIlk;                  // 0x10 chunks come from the .ilk heap
    void* alloc(unsigned int cb);                           // 0x496cb0
private:
    void init(void);                                        // 0x496c10
    void uninit(void);                                      // 0x496c70
    LTCG_ROOTS;
};
class UniqUTF16StringTable : public POOL<4> {
public:
    LSL* root;                  // 0x14 AVL tree of the strings
    Array<LSL**> path;          // 0x18 scratch: the path taken by the last szFind
    const unsigned short* SzAdd(const unsigned short* sz, bool* pfNew);    // 0x496b30
private:
    const unsigned short* szFind(const unsigned short* sz, LSL**& ppl, Array<LSL**>& path);   // 0x496a80
    LTCG_ROOTS;
};
struct LSL {                    // AVL node
    LSL* left;                  // 0x00
    LSL* right;                 // 0x04
    int height;                 // 0x08
    const unsigned short* sz;   // 0x0c
};

// ---- other modules' functions this one calls ------------------------------------------------------------
unsigned long __stdcall AppendLongName(StringTableBase* pstb, const char* sz);      // 0x491de0 shared.obj
void __stdcall AVLBalance(Array<LSL**>& path);                                      // 0x491f60 shared.obj
int __cdecl Compare(const void* a, const void* b);                                  // 0x4921d0 shared.obj
bool __stdcall IsMSILSymbol(const char* sz);                                        // 0x49d240 dnutils.obj
char* __stdcall SzT2M(const char* sz, char* pbuf, unsigned int cb);                 // 0x457280 image.obj
char* __stdcall SzEntryConv(const char* sz, bool f);                                // 0x4657c0 link.obj
unsigned short* __stdcall SzOutputSymbolName(const char* sz, bool f);               // 0x430bc0 cpp.obj
int __stdcall FileOpen(const unsigned short* szFile, int flags, int mode, unsigned long dw);     // 0x414230 bufio.obj
int __stdcall FileClose(int fd, bool f);                                            // 0x4145d0 bufio.obj
void __stdcall ProcessLib(int fd, LIB* plib);                                       // 0x4721b0 lnkp1.obj

extern bool g_fSawCORMeta;                                                          // 0x4a620b
extern bool g_fSkipUnderscore;                                                      // 0x4a5a53
extern bool BadFuzzyMatch;                                                          // 0x4a5e8a
extern EXTERNAL* pextEntry;                                                         // 0x4a5ea0
extern MOD* g_pmodCIL;                                                              // 0x4a5f00
extern const unsigned short* ToolName;                                              // 0x4a5f14
extern unsigned int g_cbExternal;                                                   // 0x4a5314
extern Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> > g_mpPextWeak;        // 0x4b2c40
extern Map<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> > g_mpMPextUMPext;         // 0x4b2cf4 cor.obj
extern void* g_pbIlkNext;                                                           // 0x4b2afc memory.obj s_pbNext
extern void* g_pvIlkBase;                                                           // 0x4b2b00 memory.obj s_pvBase

// the ST header snapshot the sort comparers read (0x4b2ea0; lib.obj's comparers read it too)
unsigned long g_stSortCtx[3];

// key of a FuzzyBsearch/FuzzyBsearchInLib search: the string to find and where in the sorted array a hit may start
struct FUZZYKEY { ST* pst; const char* sz; size_t cch; void* pvBase; };
struct FUZZYKEYLIB { const char* sz; size_t cch; void* pvBase; };

// a stand-in for an EXTERNAL's unlink-from-the-defined-list code; shared by SetDefinedExt's callers
static __forceinline void UnlinkUndefined(EXTERNAL* pext, ST* pst)
{
    pext->flags &= ~1u;
    bool fNotIncr = !fINCR;
    EXTERNAL** ppextTail = pst->ppextTail;
    pext->pextNext = NULL;
    pext->ppextPrev = ppextTail;
    *ppextTail = pext;
    pst->ppextTail = &pext->pextNext;
    if (fNotIncr)
        pext->pvMods = NULL;
}

// @ 0x00495120
MOD* __stdcall PmodOrig(const char* sz)
{
    CLinkDataRO* pld = new CLinkDataRO;
    pld->Init((unsigned char*)sz, strlen(sz) + 1, false);
    pld->AddRef();
    unsigned __int64 tok;
    if (FAILED(g_pmodCIL->pobj->ObjtkFromSzSymbol(pld, &tok)) || tok == 0)
        return g_pmodCIL;
    return (MOD*)(unsigned long)tok;
}

// @ 0x00495200
MOD* EXTERNAL::PmodOrig(ST* pst)
{
    if (flags & 2)
        return NULL;
    MOD* pmod = pcon->pmod;
    if (pmod == g_pmodCIL)
        return ::PmodOrig((const char*)(pst->blk.pb + ibName));
    return pmod;
}

// @ 0x00495230 regs: all stack (this first); every caller passes pfNew=NULL here
EXTERNAL* ST::LookupExternSz(const char* sz, bool* pfNew, unsigned long ibData)
{
    bool fNew = false;
    ELEMENT* pel = PelementLookup_HT(sz, pht, true, this, &fNew);
    if (fNew) {
        EXTERNAL* pextNew;
        if (fINCR)
            pextNew = (EXTERNAL*)Calloc(1, g_cbExternal);
        else
            pextNew = (EXTERNAL*)PvAllocVirtHeap(&plheapv, g_cbExternal);
        pel->pv = pextNew;
        if (pfNew)
            *pfNew = true;
        EXTERNAL* pext = (EXTERNAL*)pel->pv;
        unsigned long ib = AppendLongName(this, sz);
        pext->flags |= 1;
        pext->b1a &= 0xfe;
        pext->ibName = ib;
        pext->ibData = ibData;
        pext->ulValue = 0;
        pext->isec = 0;
        pext->pcon = NULL;
        if (pext->flags & 1)
            UnlinkUndefined(pext, this);
    }
    return (EXTERNAL*)pel->pv;
}

// @ 0x00495300 regs: eax=sz (this on the stack)
EXTERNAL* ST::LookupExternSz(const wchar_t* sz, bool* pfNew)
{
    char* szUtf8 = SzUtf8Dup(sz);
    EXTERNAL* pext = LookupExternSz(szUtf8, NULL, 0);
    HeapFree(Heap::hheap, 0, szUtf8);
    return pext;
}

// @ 0x00495340 regs: eax=this
EXTERNAL* ST::SearchExternSz(const char* sz)
{
    bool f;
    ELEMENT* pel = PelementLookup_HT(sz, pht, false, this, &f);
    if (pel)
        return (EXTERNAL*)pel->pv;
    return NULL;
}

// @ 0x00495370 regs: al=fDefined esi=pext
void __stdcall SetDefinedExt(EXTERNAL* pext, bool fDefined, ST* pst)
{
    if ((pext->flags & 1) != (unsigned)fDefined) {
        if (fDefined) {
            if (!fINCR && (pext->flags & 0x1000)) {
                while (pext->pvMods) {
                    MODNODE* pnode = (MODNODE*)pext->pvMods;
                    pext->pvMods = pnode->pnext;
                    HeapFree(Heap::hheap, 0, pnode);
                }
                pext->flags &= ~0x1000u;
            }
            pext->flags |= 1;
            EXTERNAL** ppextNext = &pext->pextNext;
            if (pext->pextNext)
                pext->pextNext->ppextPrev = pext->ppextPrev;
            *pext->ppextPrev = pext->pextNext;
            if (pst->ppextTail == ppextNext)
                pst->ppextTail = pext->ppextPrev;
            pext->ppextPrev = NULL;
            *ppextNext = NULL;
            return;
        }
        UnlinkUndefined(pext, pst);
    }
}

// @ 0x00495440 regs: esi=pext edi=pmod
void __stdcall AddReferenceExt(EXTERNAL* pext, MOD* pmod)
{
    if (fINCR || !(pext->flags & 1)) {
        if (!(pext->flags & 0x1000)) {
            if (pext->pvMods == NULL) {
                pext->pvMods = pmod;
                return;
            }
            MODNODE* pnode = (MODNODE*)Calloc(1, sizeof(MODNODE));
            pnode->rgpmod[0] = (MOD*)pext->pvMods;
            pnode->rgpmod[1] = pmod;
            pnode->pnext = NULL;
            pext->flags |= 0x1000;
            pext->pvMods = pnode;
            return;
        }
        MODNODE* pnode = (MODNODE*)pext->pvMods;
        for (unsigned int i = 1; i < 4; i++) {
            if (pnode->rgpmod[i] == NULL) {
                pnode->rgpmod[i] = pmod;
                return;
            }
        }
        MODNODE* pnodeNew = (MODNODE*)PvCallocInl(sizeof(MODNODE));
        pnodeNew->rgpmod[0] = pmod;
        pnodeNew->pnext = (MODNODE*)pext->pvMods;
        pext->pvMods = pnodeNew;
    }
}

// @ 0x00495500 regs: eax=penm ecx=pext
void __stdcall InitEnmModExt(ENM_MOD_EXT* penm, EXTERNAL* pext)
{
    penm->pfnNext = FNextEnmModExt;
    penm->pfnEnd = EndEnmCon;
    penm->pext = pext;
    if (pext->flags & 0x1000) {
        penm->pnode = (MODNODE*)pext->pvMods;
        penm->ich = 0;
    }
}

// @ 0x00495530
bool __stdcall FNextEnmModExt(ENM_MOD_EXT* penm)
{
    EXTERNAL* pext = penm->pext;
    if (pext == NULL)
        return false;
    if (!(pext->flags & 0x1000)) {
        MOD* pmod = (MOD*)pext->pvMods;
        penm->pmod = pmod;
        penm->pext = NULL;
        return pmod != NULL;
    }
    while (penm->pnode != NULL) {
        MODNODE* pnode = penm->pnode;
        unsigned int i = penm->ich;
        if (i < 4) {
            do {
                if (pnode->rgpmod[penm->ich] != NULL)
                    break;
                i = ++penm->ich;
            } while (i < 4);
            i = penm->ich;
        }
        if (i != 4) {
            penm->pmod = pnode->rgpmod[penm->ich];
            penm->ich++;
            return true;
        }
        penm->pnode = pnode->pnext;
        penm->ich = 0;
    }
    return false;
}

// @ 0x004955d0 (the HT's key function: the element is an EXTERNAL, the context its ST)
const char* __stdcall SzFromExternal(void* pvExt, void* pvSt)
{
    return (const char*)(((ST*)pvSt)->blk.pb + ((EXTERNAL*)pvExt)->ibName);
}

// @ 0x004955e0 regs: eax=ppst
void __stdcall InitExternalSymbolTable(ST** ppst, unsigned long cbucket, unsigned long cblk)
{
    *ppst = (ST*)PvCallocInl(sizeof(ST));
    Init_HT(&(*ppst)->pht, cbucket, cblk, SzFromExternal, 0);
    (*ppst)->pextUndef = NULL;
    (*ppst)->ppextTail = &(*ppst)->pextUndef;
    (*ppst)->plheapv = NULL;
    ST* pst = *ppst;
    pst->blk.pb = NULL;
    pst->blk.cbAlloc = 0;
    pst->blk.cb = 0;
}

// @ 0x00495660 regs: edi=ppst
void __stdcall FreeExternalSymbolTable(ST** ppst)
{
    FreeVirtHeap((*ppst)->plheapv);
    HT* pht = (*ppst)->pht;
    if (!pht->fIlk) {
        FreeVirtHeap(pht->plheapv);
        HeapFree(Heap::hheap, 0, pht);
    }
    (*ppst)->pht = NULL;
    FreeBlk(&(*ppst)->blk);
    if (!fINCR)
        HeapFree(Heap::hheap, 0, *ppst);
    *ppst = NULL;
}

// @ 0x004956d0
int __cdecl CompareExternalAddr(const void* pva, const void* pvb)
{
    EXTERNAL* pa = *(EXTERNAL**)pva;
    EXTERNAL* pb = *(EXTERNAL**)pvb;
    bool faAbs = pa->isec == -1;
    if (faAbs != (pb->isec == -1))
        return !faAbs * 2 - 1;
    return pa->ibData - pb->ibData;
}

// @ 0x00495710
int __cdecl CompareExternalModName(const void* pva, const void* pvb)
{
    EXTERNAL* pa = *(EXTERNAL**)pva;
    EXTERNAL* pb = *(EXTERNAL**)pvb;
    if (pa->wType < pb->wType)
        return -1;
    if (pb->wType < pa->wType)
        return 1;
    return strcmp((const char*)(g_stSortCtx[0] + pa->ibName), (const char*)(g_stSortCtx[0] + pb->ibName));
}

// @ 0x00495770
int __cdecl CompareExternalName(const void* pva, const void* pvb)
{
    EXTERNAL* pa = *(EXTERNAL**)pva;
    EXTERNAL* pb = *(EXTERNAL**)pvb;
    return strcmp((const char*)(g_stSortCtx[0] + pa->ibName), (const char*)(g_stSortCtx[0] + pb->ibName));
}

// @ 0x004957c0 regs: ebx=pst
EXTERNAL** __stdcall RgpexternalSort(ST* pst, int (__cdecl* pfnCmp)(const void*, const void*))
{
    pst->pht->flags = 2;
    unsigned int cext = pst->pht->celement;
    if (cext < 0x3fffffff) {
        EXTERNAL** rgpext = (EXTERNAL**)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cext * sizeof(EXTERNAL*));
        if (rgpext != NULL) {
            struct HTENUMSAVE { HTENUM e; HTENUM* penumPrev; };         // the enumeration state pushed over the HT's own
            HT* pht = pst->pht;
            HTENUM* penumPrev = pht->penum;
            HTENUMSAVE* pnew = (HTENUMSAVE*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, sizeof(HTENUMSAVE));
            if (pnew != NULL) {
                pht->penum = &pnew->e;
                pnew->penumPrev = penumPrev;
                pht->penum->ibucket = 0;
                pht->penum->celement = 0;
                pht->penum->pelement = NULL;
                for (unsigned int i = 0; i < cext; i++) {
                    ELEMENT* pel = PelementEnumerateNext_HT(pst->pht);
                    rgpext[i] = pel ? (EXTERNAL*)pel->pv : NULL;
                }
                HTENUMSAVE* pold = (HTENUMSAVE*)pst->pht->penum;
                pst->pht->penum = pold->penumPrev;
                HeapFree(Heap::hheap, 0, pold);
                qsort(rgpext, cext, sizeof(EXTERNAL*), pfnCmp);
                return rgpext;
            }
            Fatal(NULL, LNK_OUTOFMEMORY);
        }
    }
    Fatal(NULL, LNK_OUTOFMEMORY);
}

// @ 0x004958b0 regs: esi=this
void ST::AllowInserts(void)
{
    unsigned short wFlags = pht->flags;
    if (wFlags & 2) {
        pht->flags = wFlags & ~2;
        if (pv18) {
            HeapFree(Heap::hheap, 0, pv18);
            pv18 = NULL;
        }
        if (pv1c) {
            HeapFree(Heap::hheap, 0, pv1c);
            pv1c = NULL;
        }
        if (rgpext) {
            HeapFree(Heap::hheap, 0, rgpext);
            rgpext = NULL;
        }
    }
}

// @ 0x00495920 (bsearch comparer: the key says how many characters must match; a hit whose left neighbour also matches
// sorts low, so the search lands on the first of a run)
int __cdecl FuzzyCompareInLib(const void* pvKey, const void* pvElem)
{
    const FUZZYKEYLIB* pkey = (const FUZZYKEYLIB*)pvKey;
    int r = strncmp(pkey->sz, *(const char**)pvElem, pkey->cch);
    if (r == 0) {
        if (pkey->pvBase == pvElem)
            return 0;
        r = strncmp(pkey->sz, *((const char**)pvElem - 1), pkey->cch);
        r = (r != 0) - 1;
    }
    return r;
}

// @ 0x00495970
void __stdcall FuzzyBsearchInLib(LIB* plib, const char* sz, Array<char*>& rgszOut, Array<const unsigned short*>& rgszLib, bool fSkipMSIL)
{
    char** rgszSym = plib->rgszSym;
    unsigned int csym = plib->csym;
    size_t cch = strlen(sz);
    FUZZYKEYLIB key;
    key.sz = sz;
    key.cch = cch;
    key.pvBase = rgszSym;
    char** ppsz = (char**)bsearch(&key, rgszSym, csym, sizeof(char*), FuzzyCompareInLib);
    if (ppsz == NULL)
        return;
    for (; ppsz < rgszSym + csym; ppsz++) {
        const char* szSym = *ppsz;
        if (strncmp(sz, szSym, cch) != 0)
            return;
        if ((szSym[cch] == 0 || szSym[cch] == '@') && (!fSkipMSIL || !IsMSILSymbol(szSym))) {
            if (rgszOut.c != 0 && strcmp(rgszOut.rg[0], szSym) == 0)
                continue;
            char* szDup = SzDup(szSym);
            if (rgszOut.setSize(rgszOut.c + 1))
                rgszOut.rg[rgszOut.c - 1] = szDup;
            if (rgszLib.setSize(rgszLib.c + 1))
                rgszLib.rg[rgszLib.c - 1] = plib->szName;
        }
    }
}

// @ 0x00495b00 regs: edi=plib
void __stdcall FuzzyLinearSearchInLib(LIB* plib, const char* sz, Array<char*>& rgszOut, Array<const unsigned short*>& rgszLib, bool fSkipUnderscore, bool fSkipMSIL)
{
    size_t cch = strlen(sz);
    for (unsigned int i = 0; i < plib->csym; i++) {
        const char* szSym = plib->rgszSym[i];
        if (fSkipMSIL && IsMSILSymbol(szSym))
            continue;
        unsigned char ch = szSym[0];
        int ich = (ch == '?' || ch == '@' || (fSkipUnderscore && ch == '_')) ? 1 : 0;
        if (strncmp(sz, szSym + ich, cch) == 0 && (szSym[ich + cch] == 0 || szSym[ich + cch] == '@')) {
            if (rgszOut.c != 0 && strcmp(rgszOut.rg[0], szSym) == 0)
                continue;
            char* szDup = SzDup(szSym);
            if (rgszOut.setSize(rgszOut.c + 1))
                rgszOut.rg[rgszOut.c - 1] = szDup;
            if (rgszLib.setSize(rgszLib.c + 1))
                rgszLib.rg[rgszLib.c - 1] = plib->szName;
        }
    }
}

// @ 0x00495c80 regs: eax=sz (the variants: "?sz", "@sz", and "_sz" when asked, plus the managed-name forms)
char** __stdcall FuzzySearchVariants(IMAGE* pimage, const char* sz, bool fUnderscore, int* pc)
{
    size_t cch = strlen(sz);
    bool fDecorated = (sz[0] == '?' || sz[0] == '@');
    size_t cb = cch * 7 + 0x4a;
    char** rgpsz = (char**)HeapAlloc(Heap::hheap, 0, cb);
    if (rgpsz == NULL)
        Fatal(NULL, LNK_OUTOFMEMORY);
    rgpsz[0] = (char*)sz;
    rgpsz[1] = (char*)(rgpsz + 8);
    *rgpsz[1] = '?';
    strcpy_s(rgpsz[1] + 1, (char*)rgpsz + cb - (rgpsz[1] + 1), sz);
    rgpsz[2] = rgpsz[1] + cch + 2;
    *rgpsz[2] = '@';
    strcpy_s(rgpsz[2] + 1, (char*)rgpsz + cb - (rgpsz[2] + 1), sz);
    int n = 3;
    if (fUnderscore) {
        rgpsz[3] = rgpsz[2] + cch + 2;
        *rgpsz[3] = '_';
        strcpy_s(rgpsz[3] + 1, (char*)rgpsz + cb - (rgpsz[3] + 1), sz);
        n = 4;
        if (!fDecorated)
            fDecorated = (sz[0] == '_');
    }
    char* pbuf = rgpsz[n - 1] + cch + 2;
    if (fDecorated) {
        n--;
        rgpsz[0] = rgpsz[n];
    }
    if (g_fSawCORMeta && (pimage->clrType < 2 || (!pimage->fMsilMod && !pimage->fMixedMsil))) {
        char** ppOut = rgpsz + n;
        for (int i = 0; i < n; i++) {
            *ppOut++ = SzT2M(rgpsz[i], pbuf, (unsigned int)((char*)rgpsz + cb - pbuf));
            pbuf += cch + 9;
        }
        n *= 2;
    }
    qsort(rgpsz, n, sizeof(char*), Compare);
    *pc = n;
    return rgpsz;
}

// @ 0x00495e40 regs: eax=pimage
void __stdcall SearchForDuplicateInLibs(IMAGE* pimage, const char* sz, Array<char*>& rgszOut, Array<const unsigned short*>& rgszLib, bool fSkipUnderscore, bool fSkipMSIL)
{
    int cvar;
    char** rgszVar = FuzzySearchVariants(pimage, sz, true, &cvar);
    LIB* plibPrev = NULL;
    for (;;) {
        LIB* plib = plibPrev ? plibPrev->plibNext : pimage->plibHead;
        if (plib == NULL)
            break;
        plibPrev = plib;
        if (!(plib->flags & 4)) {
            if (plib->szName != NULL && plib->rgszSym == NULL) {
                int fd = FileOpen(plib->szName, 0, 0, 0);
                ProcessLib(fd, plib);
                FileClose(fd, false);
            }
            if (!(plib->flags & 1)) {
                FuzzyLinearSearchInLib(plib, sz, rgszOut, rgszLib, fSkipUnderscore, fSkipMSIL);
            } else {
                for (int i = 0; i < cvar; i++)
                    FuzzyBsearchInLib(plib, rgszVar[i], rgszOut, rgszLib, fSkipMSIL);
            }
        }
    }
    HeapFree(Heap::hheap, 0, rgszVar);
}

// @ 0x00495f30 (bsearch comparer over the sorted externals; the key's ST gives the string table)
int __cdecl FuzzyCompare(const void* pvKey, const void* pvElem)
{
    const FUZZYKEY* pkey = (const FUZZYKEY*)pvKey;
    char* pbNames = (char*)pkey->pst->blk.pb;
    int r = strncmp(pkey->sz, pbNames + (*(EXTERNAL**)pvElem)->ibName, pkey->cch);
    if (r == 0) {
        if (pkey->pvBase == pvElem)
            return 0;
        r = strncmp(pkey->sz, pbNames + (*((EXTERNAL**)pvElem - 1))->ibName, pkey->cch);
        r = (r != 0) - 1;
    }
    return r;
}

// @ 0x00495f90
void __stdcall FuzzyBsearch(ST* pst, const char* sz, Array<char*>& rgszOut, Array<const unsigned short*>& rgszLib, bool fFromLib, bool fSkipMSIL)
{
    if (pst->rgpext == NULL) {
        g_stSortCtx[0] = pst->blk.pb ? (unsigned long)pst->blk.pb : 0;
        g_stSortCtx[1] = pst->blk.cb;
        g_stSortCtx[2] = pst->blk.cbAlloc;
        pst->rgpext = RgpexternalSort(pst, CompareExternalName);
    }
    unsigned int cext = pst->pht->celement;
    EXTERNAL** rgpext = pst->rgpext;
    size_t cch = strlen(sz);
    FUZZYKEY key;
    key.pst = pst;
    key.sz = sz;
    key.cch = cch;
    key.pvBase = rgpext;
    EXTERNAL** ppext = (EXTERNAL**)bsearch(&key, rgpext, cext, sizeof(EXTERNAL*), FuzzyCompare);
    if (ppext == NULL || !(ppext < rgpext + cext))
        return;
    do {
        EXTERNAL* pext = *ppext;
        const char* szSym = (const char*)(pst->blk.pb + pext->ibName);
        if (strncmp(sz, szSym, cch) != 0)
            return;
        if ((pext->flags & 1) && !(pext->flags & 0x10) && (szSym[cch] == 0 || szSym[cch] == '@') &&
            (!fSkipMSIL || !IsMSILSymbol(szSym))) {
            if (rgszOut.c == 0 || strcmp(rgszOut.rg[0], szSym) != 0) {
                char* szDup = SzDup(szSym);
                rgszOut.append(szDup);
                const unsigned short* szWhere;
                if (pext->pcon == NULL)
                    szWhere = L"(common)";
                else if (fFromLib)
                    szWhere = pext->pcon->pmod->szName;
                else
                    szWhere = pext->pcon->szLib;
                rgszLib.append(szWhere);
            }
        }
        ppext++;
    } while (ppext < rgpext + cext);
}

// @ 0x00496140 regs: ebx=pimage ecx=fUnderscore
void __stdcall SearchForDuplicate(IMAGE* pimage, const char* sz, Array<char*>& rgszOut, Array<const unsigned short*>& rgszLib, bool fUnderscore, bool fFromLib, bool fSkipMSIL)
{
    int cvar;
    char** rgszVar = FuzzySearchVariants(pimage, sz, fUnderscore, &cvar);
    for (int i = 0; i < cvar; i++)
        FuzzyBsearch(pimage->pst, rgszVar[i], rgszOut, rgszLib, fFromLib, fSkipMSIL);
    HeapFree(Heap::hheap, 0, rgszVar);
}

// @ 0x004961b0 regs: ecx=pimage
char* __stdcall FuzzyLookupSz(const unsigned short* szFile, const char* sz, IMAGE* pimage, bool fLibs, bool fFromLib, bool fSkipMSIL, bool fEntryConv)
{
    Array<char*> rgsz;
    Array<const unsigned short*> rglib;
    SearchForDuplicate(pimage, sz, rgsz, rglib, true, fFromLib, fSkipMSIL);
    char* szConv = NULL;
    if (fEntryConv && (szConv = SzEntryConv(sz, false)) != NULL)
        SearchForDuplicate(pimage, szConv, rgsz, rglib, true, fFromLib, fSkipMSIL);
    if (fLibs) {
        bool fNonCpp = false;
        for (unsigned int i = 0; i < rgsz.c; i++) {
            if (rgsz.rg[i][0] != '?') {
                fNonCpp = true;
                break;
            }
        }
        if (rgsz.c == 0 || !fNonCpp) {
            SearchForDuplicateInLibs(pimage, sz, rgsz, rglib, fFromLib, fLibs);
            if (szConv != NULL)
                SearchForDuplicateInLibs(pimage, szConv, rgsz, rglib, fFromLib, fLibs);
        }
    }
    if (szConv != NULL)
        HeapFree(Heap::hheap, 0, szConv);

    unsigned int c = rgsz.c;
    if (c == 0)
        return NULL;
    char* szResult = NULL;
    if (c == 1)
        return rgsz.rg[0];

    unsigned int cNonCpp = 0, cMSIL = 0, cNonT2M = 0;
    unsigned int iNonCpp = 0, iMSIL = 0, iNonT2M = 0, i;
    for (i = 0; i < c; i++) {
        char* szCand = rgsz.rg[i];
        if (!fEntryConv && strcmp(szCand, sz) == 0)
            break;
        bool fT2M = false;
        if (g_fSawCORMeta) {
            const char* szT = szCand;
            if (*szT == '.')
                szT++;
            fT2M = strncmp(szT, "__t2m@", 6) == 0;
            if (!fT2M) {
                cNonT2M++;
                iNonT2M = i;
            }
        }
        if (szCand[0] != '?' && !fT2M) {
            cNonCpp++;
            iNonCpp = i;
        }
        if (g_fSawCORMeta && IsMSILSymbol(szCand)) {
            cMSIL++;
            iMSIL = i;
        }
    }
    if (i == c) {
        if (cMSIL == 1 && !fLibs) {
            i = iMSIL;
        } else if (cNonCpp == 1) {
            i = iNonCpp;
        } else {
            if (cNonT2M != 1) {
                BadFuzzyMatch = true;
                wchar_t* wszSym = WszDupUtf8(sz);
                Warning(szFile, 0xfb6, wszSym);
                HeapFree(Heap::hheap, 0, wszSym);
                for (unsigned int j = 0; j < c; j++) {
                    unsigned short* szOut = SzOutputSymbolName(rgsz.rg[j], true);
                    Warning(szFile, 0xfa2, szOut, rglib.rg[j]);
                    HeapFree(Heap::hheap, 0, szOut);
                    HeapFree(Heap::hheap, 0, rgsz.rg[j]);
                }
                return NULL;
            }
            i = iNonT2M;
        }
    }
    szResult = rgsz.rg[i];
    for (unsigned int j = 0; j < c; j++) {
        if (j != i)
            HeapFree(Heap::hheap, 0, rgsz.rg[j]);
    }
    return szResult;
}

// @ 0x00496570 regs: ecx=pst edx=pimage
void __stdcall FuzzyLookupPext(EXTERNAL* pext, ST* pst, IMAGE* pimage, bool fSkipUnderscore, bool fFromLib, bool fSkipMSIL, bool fEntryConv)
{
    wchar_t rgchMod[0x20e];
    const char* szName = pext->szAlias;
    if (szName != NULL) {
        if (!(pext->flags & 0x200))
            goto haveName;
        szName = strchr(szName, '.') + 1;
        if (*szName != '#')
            goto haveName;
    }
    szName = (const char*)(pst->blk.pb + pext->ibName);
haveName:
    if (strchr(szName, '@') == NULL) {
        const unsigned short* szMod = ToolName;
        if (pext->pcon != NULL)
            szMod = pext->pcon->SzComName(rgchMod, 0x20e);
        char* szFound = FuzzyLookupSz(szMod, szName, pimage, true, fSkipUnderscore, fFromLib, false);
        if (szFound == NULL) {
            if (pext->flags & 1)
                UnlinkUndefined(pext, pst);
            if (pext->pcon != NULL)
                AddReferenceExt(pext, pext->pcon->pmod);
        } else {
            if (pext->szAlias != NULL) {
                char* szOld = szFound;
                if (!(pext->flags & 0x200)) {
                    HeapFree(Heap::hheap, 0, pext->szAlias);
                    pext->szAlias = szFound;
                }
                const char* szSelf = (const char*)(pst->blk.pb + pext->ibName);
                size_t cch = strlen(szSelf);
                bool fPrefix = false;
                if (*szFound == '?' || *szFound == '@' || (fSkipUnderscore && *szFound == '_')) {
                    cch++;
                    fPrefix = true;
                    szFound++;
                }
                char* szAt = strchr(szFound, '@');
                if (szAt != NULL)
                    cch += strlen(szAt);
                cch++;
                char* szNew = (char*)HeapAlloc(Heap::hheap, HEAP_ZERO_MEMORY, cch);
                if (szNew == NULL)
                    Fatal(NULL, LNK_OUTOFMEMORY);
                if (fPrefix)
                    *szNew = *szOld;
                strcat_s(szNew, cch, szSelf);
                if (szAt != NULL)
                    strcat_s(szNew, cch, szAt);
                if (szOld != pext->szAlias)
                    HeapFree(Heap::hheap, 0, szOld);
                szFound = szNew;
            }
            EXTERNAL* pextNew = pst->LookupExternSz(szFound, NULL, 0);
            if (pextNew != pext) {
                pextNew->pcon = pext->pcon;
                pextNew->szAlias = pext->szAlias;
                SetDefinedExt(pextNew, (pext->flags & 1) != 0, pst);
                pextNew->flags = pext->flags | 0x10;
                pextNew->ibData = pext->ibData;
                pextNew->wType = pext->wType;
                pextNew->ulValue = pext->ulValue;
                if (pext->flags & 1)
                    UnlinkUndefined(pext, pst);
                if (pext->pcon != NULL)
                    AddReferenceExt(pext, pext->pcon->pmod);
                pext->flags |= 0x100;
            }
            HeapFree(Heap::hheap, 0, szFound);
        }
    }
}

// @ 0x00496800 regs: eax=pst
void __stdcall FuzzyLookup(ST* pst, IMAGE* pimage, bool fSkipUnderscore, bool fFromLib, bool fSkipMSIL, bool fEntryConv)
{
    bool fSkipUnderscoreSaved = g_fSkipUnderscore;
    if (pst->rgpext == NULL) {
        g_stSortCtx[0] = (unsigned long)pst->blk.pb;
        g_stSortCtx[1] = pst->blk.cb;
        g_stSortCtx[2] = pst->blk.cbAlloc;
        pst->rgpext = RgpexternalSort(pst, CompareExternalName);
    }
    unsigned int cext = pst->pht->celement;
    EXTERNAL** rgpext = pst->rgpext;
    if (cext < 0x3fffffff) {
        EXTERNAL** rgpextCopy = (EXTERNAL**)HeapAlloc(Heap::hheap, 0, cext * sizeof(EXTERNAL*));
        if (rgpextCopy != NULL) {
            memcpy(rgpextCopy, rgpext, cext * sizeof(EXTERNAL*));
            pst->AllowInserts();
            for (unsigned int i = 0; i < cext; i++) {
                EXTERNAL* pext = rgpextCopy[i];
                if ((pext->flags & 1) && !(pext->flags & 0x10))
                    FuzzyLookupPext(pext, pst, pimage, fSkipUnderscoreSaved, fFromLib, fSkipMSIL, fEntryConv);
            }
            pimage->pst->AllowInserts();
            pst->AllowInserts();
            HeapFree(Heap::hheap, 0, rgpextCopy);
            return;
        }
    }
    Fatal(NULL, LNK_OUTOFMEMORY);
}

// @ 0x004969b0 regs: edi=pimage
void __stdcall CheckManagedDllEntry(IMAGE* pimage)
{
    if ((pimage->wCharacteristics >> 13 & 1) && g_fSawCORMeta && pimage->fCLRStub) {
        EXTERNAL* pextNew;
        if (g_mpMPextUMPext.map(pextEntry, &pextNew)) {
            pextEntry = pextNew;
        } else {
            const char* szEntry = (const char*)(pimage->pst->blk.pb + pextEntry->ibName);
            if (IsMSILSymbol(szEntry)) {
                SzOutputSymbolName(szEntry, true);
                pextEntry->PmodOrig(pimage->pst)->Fatal(0x51a);
            }
        }
    }
}

// @ 0x00496a40
EXTERNAL* EXTERNAL::PextWeak(void)
{
    WEAK_DEFAULT wd;
    g_mpPextWeak.map(this, &wd);
    return wd.pextDefault;
}

// @ 0x00496a80 regs: eax=this ecx=&path
const unsigned short* UniqUTF16StringTable::szFind(const unsigned short* sz, LSL**& ppl, Array<LSL**>& pathOut)
{
    LSL* pnode = root;
    ppl = &root;
    pathOut.setSize(0);
    while (pnode != NULL) {
        int r = wcscmp(sz, pnode->sz);
        if (r == 0)
            return pnode->sz;
        if (pathOut.c + 1 <= 0x20000000 && pathOut.setSize(pathOut.c + 1))
            pathOut.rg[pathOut.c - 1] = ppl;
        if (r < 0) {
            ppl = &pnode->left;
            pnode = pnode->left;
        } else {
            ppl = &pnode->right;
            pnode = pnode->right;
        }
    }
    return NULL;
}

// @ 0x00496b30 regs: eax=pfNew ecx=sz edx=this
const unsigned short* UniqUTF16StringTable::SzAdd(const unsigned short* sz, bool* pfNew)
{
    if (pfNew)
        *pfNew = false;
    LSL** ppl;
    const unsigned short* szFound = szFind(sz, ppl, path);
    if (szFound == NULL) {
        if (pfNew)
            *pfNew = true;
        LSL* pnode = (LSL*)alloc(sizeof(LSL));
        pnode->height = 1;
        size_t cch = wcslen(sz) + 1;
        unsigned short* szNew = (unsigned short*)alloc(cch * sizeof(unsigned short));
        wcscpy_s(szNew, cch, sz);
        pnode->sz = szNew;
        pnode->left = NULL;
        pnode->right = NULL;
        *ppl = pnode;
        AVLBalance(path);
        szFound = szNew;
    }
    return szFound;
}

// @ 0x00496be0 regs: ecx=pchDst edx=szSrc (an 8-byte COFF short name: copy, zero-padded)
void __stdcall SetSymbolShortName(char* const pchDst, const char* szSrc)
{
    strncpy(pchDst, szSrc, 8);
}

// @ 0x00496c10 regs: esi=this
template<> void POOL<4>::init(void)
{
    CHUNK* pchunk;
    if (!fIlk) {
        pchunk = (CHUNK*)HeapAlloc(Heap::hheap, 0, cbChunk + sizeof(CHUNK));
        if (pchunk == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY, this);
    } else {
        pchunk = (CHUNK*)Malloc(cbChunk + sizeof(CHUNK));
        if (pchunk == NULL) {
            pchunkHead = NULL;
            pchunkCur = NULL;
            cbTotal = 0;
            return;
        }
    }
    pchunk->cbFree = cbChunk;
    pchunk->pbFree = (unsigned char*)(pchunk + 1);
    pchunk->pnext = NULL;
    pchunkHead = pchunk;
    pchunkCur = pchunk;
    cbTotal = 0;
}

// @ 0x00496c70 regs: eax=this
template<> void POOL<4>::uninit(void)
{
    if (!fIlk) {
        CHUNK* pchunk = pchunkHead;
        while (pchunk != NULL) {
            CHUNK* pchunkNext = pchunk->pnext;
            if ((void*)pchunk < g_pvIlkBase || !((void*)pchunk < g_pbIlkNext))
                HeapFree(Heap::hheap, 0, pchunk);
            pchunk = pchunkNext;
        }
    }
}

// @ 0x00496cb0 regs: eax=cb edi=this
template<> void* POOL<4>::alloc(unsigned int cb)
{
    CHUNK* pchunk = pchunkCur;
    unsigned int cbAligned = (cb + 3) & ~3u;
    if (cbAligned <= pchunk->cbFree) {
        pchunk->cbFree -= cbAligned;
        unsigned char* pv = pchunk->pbFree;
        pchunk->pbFree += cbAligned;
        if (pv != NULL) {
            cbTotal += cbAligned;
            return pv;
        }
    }
    unsigned int cbNew = (cbChunk - 1 + cbAligned) & ~(cbChunk - 1);
    if (!fIlk) {
        pchunk = (CHUNK*)HeapAlloc(Heap::hheap, 0, cbNew + sizeof(CHUNK));
        if (pchunk == NULL)
            Fatal(NULL, LNK_OUTOFMEMORY);
    } else {
        pchunk = (CHUNK*)Malloc(cbNew + sizeof(CHUNK));
    }
    if (pchunk != NULL) {
        pchunk->cbFree = cbNew;
        pchunk->pbFree = (unsigned char*)(pchunk + 1);
        pchunk->pnext = NULL;
    }
    pchunkCur->pnext = pchunk;
    pchunk = pchunkCur->pnext;
    pchunkCur = pchunk;
    if (cbAligned <= pchunk->cbFree) {
        pchunk->cbFree -= cbAligned;
        unsigned char* pv = pchunk->pbFree;
        pchunk->pbFree += cbAligned;
        cbTotal += cbAligned;
        return pv;
    }
    cbTotal += cbAligned;
    return NULL;
}
