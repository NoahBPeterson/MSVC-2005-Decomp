// tocmgr.obj (link.exe 0x498f90..0x49a4c8): the IA64 table of contents (TOC) manager and the ILK-heap containers
// it uses (IncrHeapArray, IncrHeapMap, IncrEnumMap, LHashClass<StatID>). A TOC entry is reserved per
// (symbol or module+symbol-index, addend) during pass 1 and its 64-bit value set and written out at layout time.
// Status: tocmgr.md.
#include "link.h"

/* local declarations: to merge into the shared headers */

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

struct EXTERNAL; struct MOD;

// array allocated from the ILK heap when linking incrementally
template<class T> class IncrHeapArray {
public:
    T* rg;                                  // 0x00
    unsigned int c;                         // 0x04 elements in use
    unsigned int cAlloc;                    // 0x08 allocated
    IncrHeapArray(unsigned int n);          // 0x499a70 (StatID), 0x499b10 (the 4-byte element types)
    ~IncrHeapArray() { if (!fINCR) HeapFree(Heap::hheap, 0, rg); }      // 0x495100 in shared.obj, inlined here
    int setSize(unsigned int n);            // 0x499fd0 (StatID), 0x49a2e0 (the 4-byte element types)
};

// ILK-heap bit set of the maps (shared.obj has its members; only the fields and a zeroing constructor are used here)
template<> IncrHeapArray<unsigned long>::IncrHeapArray(unsigned int n);
class IncrISet : public IncrHeapArray<unsigned long> {
public:
    IncrISet() : IncrHeapArray<unsigned long>(0) { }
    static void* operator new(size_t cb) { return Malloc((unsigned int)cb); }
    int ensureRoomFor(unsigned int i);      // 0x495020
};

template<class K, int N> class LHashClass {
public:
    unsigned long __fastcall operator()(K k);          // 0x49a460 (StatID)
};
template<class T, int A, int B> class LHashClass2 { };
typedef LHashClass2<void*, 7, 3> LHash2;

template<class K, class V, class H> class IncrHeapMap;
class TOCMgr {
public:
    struct TOCEntry {                       // one TOC slot (0x18 bytes)
        unsigned long ulAddend;             // 0x00 the addend this slot is for
        unsigned long idx;                  // 0x04 slot number: byte offset is idx * cbEntry
        unsigned __int64 va;                // 0x08 the value stored
        TOCEntry* pNext;                    // 0x10 next entry (other addend) of the same symbol; free list link
        bool fSet;                          // 0x14 SetTOCEntry stored va
    };
    struct StatID {                         // a module-local symbol: (module, symbol index)
        MOD* pmod;
        unsigned long isym;
        StatID() : pmod(0), isym(0) { }
    };
    unsigned long cEntries;                 // 0x00 slots handed out
    unsigned long cbEntry;                  // 0x04 bytes per slot
    unsigned short wMachine;                // 0x08 0: no TOC; 0x200: IA64
    IncrHeapMap<EXTERNAL*, TOCEntry*, LHash2>* pmapExt;                       // 0x0c
    IncrHeapMap<StatID, TOCEntry*, LHashClass<StatID, 0> >* pmapStat;         // 0x10
    TOCEntry* pfree;                        // 0x14 recycled entries
    bool FInit(void);                                                               // 0x4992e0
    void ReserveTOCEntry(EXTERNAL* pext, unsigned long ulAddend, unsigned long* pfNew);                     // 0x499390
    void ReserveTOCEntry(MOD* pmod, unsigned long isym, unsigned long ulAddend, unsigned long* pfNew);      // 0x499440
    void Reset(void);                                                               // 0x499500
    void SetTOCEntry(EXTERNAL* pext, unsigned long ulAddend, unsigned __int64 va, unsigned long* pib, bool* pfNew);    // 0x499650
    void SetTOCEntry(MOD* pmod, unsigned long isym, unsigned long ulAddend, unsigned __int64 va, unsigned long* pib,
                     bool* pfNew);                                                  // 0x499730
    void Remove(MOD* pmod);                                                         // 0x499810
    void EmitTOC(int fd, unsigned long ibBase);                                     // 0x498fd0
private:
    TOCEntry* TOCEntryNew(unsigned long ulAddend);                                  // 0x498f90
    LTCG_ROOTS;
};

// open hash map in the ILK heap: keys, values, live and deleted bit sets (0x24 bytes)
template<class K, class V, class H> class IncrHeapMap {
public:
    IncrHeapMap(unsigned int n);            // 0x4998b0 (StatID), 0x4999d0 (EXTERNAL*)
    ~IncrHeapMap() { }                      // 0x49a370: the array destructors, inlined
    static void __cdecl operator delete(void* pv);                                  // 0x499950
    static void* operator new(size_t cb) { return Malloc((unsigned int)cb); }
    int add(K k, V v);                      // 0x499b80 / 0x499cc0
    int remove(K k);                        // 0x499c40
    void swap(IncrHeapMap& m);              // 0x49a3b0
    IncrHeapArray<K> rgKey;                 // 0x00
    IncrHeapArray<V> rgVal;                 // 0x0c
    IncrISet* pisetUsed;                    // 0x18 slot holds a key
    IncrISet* pisetDeleted;                 // 0x1c slot was deleted (the probe continues)
    unsigned int cUsed;                     // 0x20
private:
    int find(K k, unsigned int* pi) const;  // 0x499d70 / 0x49a090
    int grow();                             // 0x499e50 / 0x49a160
    friend class TOCMgr;
    LTCG_ROOTS;
};

template<class K, class V, class H> class IncrEnumMap {
public:
    IncrEnumMap(IncrHeapMap<K, V, H>* pm) : pmap(pm), i(-1) { }
    virtual void release() { }              // 0x422950
    virtual void reset() { i = -1; }        // 0x494a00
    virtual int next();                     // 0x499970
    IncrHeapMap<K, V, H>* pmap;             // 0x04
    int i;                                  // 0x08
};

unsigned long __stdcall BufferedWrite(FI* pfi, const void* pv, unsigned long cb);      // 0x414xxx (bufio.obj)

/* end of local declarations */

// ---------------------------------------------------------------------------------------------------------

typedef TOCMgr::TOCEntry TOCEntry;
typedef TOCMgr::StatID StatID;
typedef IncrHeapMap<EXTERNAL*, TOCEntry*, LHash2> ExtMap;
typedef IncrHeapMap<StatID, TOCEntry*, LHashClass<StatID, 0> > StatMap;
typedef IncrEnumMap<EXTERNAL*, TOCEntry*, LHash2> ExtEnum;
typedef IncrEnumMap<StatID, TOCEntry*, LHashClass<StatID, 0> > StatEnum;

// @ 0x00498f90
// regs: esi = this, edi = ulAddend
// A TOC entry: a recycled one if there is one, else a new slot at the end of the table.
TOCEntry* TOCMgr::TOCEntryNew(unsigned long ulAddend)
{
    TOCEntry* p = pfree;
    if (p != NULL) {
        pfree = p->pNext;
        p->ulAddend = ulAddend;
        p->pNext = NULL;
        p->fSet = false;
        return p;
    }
    p = (TOCEntry*)Malloc(sizeof(TOCEntry));
    if (p != NULL) {
        p->ulAddend = ulAddend;
        p->idx = cEntries;
        p->pNext = NULL;
        p->fSet = false;
        cEntries++;
        return p;
    }
    cEntries++;
    return NULL;
}

// writes pv[0..cb) at the current position of fd, as bufio's FileWrite (inlined)
static __forceinline void FileWriteInl(int fd, const void* pv, unsigned long cb)
{
    unsigned long dwErr;
    if (fCtrlCSignal)
        BadExitCleanup();
    FI* pfi = rgpfi[fd];
    if (!(pfi->flags & 8)) {
        BufferedWrite(pfi, pv, cb);
    } else {
        dwErr = 0;
        if (pfi->cbMapView - pfi->ibCur < (long)cb && !ExtendMapView(pfi, pfi->ibCur + cb, &dwErr))
            Fatal(pfi->szFileName, 0x452, pfi->ibCur + cb);
        long ibEnd = pfi->ibCur + cb;
        if (pfi->cbFile < ibEnd)
            pfi->cbFile = ibEnd;
        memcpy((unsigned char*)pfi->f14 + pfi->ibCur, pv, cb);
        pfi->ibCur += cb;
    }
}

// @ 0x00498fd0
// regs: esi = this; ret 12
// Writes every entry's value at ibBase + idx * cbEntry in the output file fd: external-keyed entries, then the
// module-local ones.
void TOCMgr::EmitTOC(int fd, unsigned long ibBase)
{
    unsigned long dwErr;
    ExtEnum enExt(pmapExt);
    while (enExt.next()) {
        for (TOCEntry* pe = pmapExt->rgVal.rg[enExt.i]; pe != NULL; pe = pe->pNext) {
            FileSeekSetInl(fd, pe->idx * cbEntry + ibBase, &dwErr);
            FileWriteInl(fd, &pe->va, cbEntry);
        }
    }
    StatEnum enStat(pmapStat);
    while (enStat.next()) {
        for (TOCEntry* pe = pmapStat->rgVal.rg[enStat.i]; pe != NULL; pe = pe->pNext) {
            FileSeekSetInl(fd, pe->idx * cbEntry + ibBase, &dwErr);
            FileWriteInl(fd, &pe->va, cbEntry);
        }
    }
}

// @ 0x004992e0
// regs: ecx, esi = this
bool TOCMgr::FInit(void)
{
    pmapExt = new ExtMap(0x1000);
    pmapStat = new StatMap(0x1000);
    return pmapExt != NULL && pmapStat != NULL;
}

// @ 0x00499390
// regs: eax = pext, ecx = this; ret 8
// Reserves a TOC slot for (pext, ulAddend); *pfNew says a slot was added on IA64.
void TOCMgr::ReserveTOCEntry(EXTERNAL* pext, unsigned long ulAddend, unsigned long* pfNew)
{
    *pfNew = 0;
    if (wMachine != 0) {
        unsigned int i;
        if (!pmapExt->find(pext, &i)) {
            TOCEntry* pe = TOCEntryNew(ulAddend);
            if (wMachine == 0x200)
                *pfNew = 1;
            if (!pmapExt->add(pext, pe))
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        } else {
            TOCEntry* peHead = pmapExt->rgVal.rg[i];
            for (TOCEntry* pe = peHead; pe != NULL; pe = pe->pNext) {
                if (pe->ulAddend == ulAddend)
                    return;
            }
            TOCEntry* peNew = TOCEntryNew(ulAddend);
            if (wMachine == 0x200)
                *pfNew = 1;
            peNew->pNext = peHead->pNext;
            peHead->pNext = peNew;
        }
    }
}

// @ 0x00499440
// regs: eax = pmod, ecx = this; ret 12
void TOCMgr::ReserveTOCEntry(MOD* pmod, unsigned long isym, unsigned long ulAddend, unsigned long* pfNew)
{
    *pfNew = 0;
    if (wMachine != 0) {
        StatID id;
        id.pmod = pmod;
        id.isym = isym;
        unsigned int i;
        if (!pmapStat->find(id, &i)) {
            TOCEntry* pe = TOCEntryNew(ulAddend);
            if (wMachine == 0x200)
                *pfNew = 1;
            if (!pmapStat->add(id, pe))
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        } else {
            TOCEntry* peHead = pmapStat->rgVal.rg[i];
            for (TOCEntry* pe = peHead; pe != NULL; pe = pe->pNext) {
                if (pe->ulAddend == ulAddend)
                    return;
            }
            TOCEntry* peNew = TOCEntryNew(ulAddend);
            if (wMachine == 0x200)
                *pfNew = 1;
            peNew->pNext = peHead->pNext;
            peHead->pNext = peNew;
        }
    }
}

// @ 0x00499500
// ret 4: this on the stack
// Releases every entry (not in an incremental link) and empties both maps.
void TOCMgr::Reset(void)
{
    ExtEnum enExt(pmapExt);
    while (enExt.next()) {
        TOCEntry* pe = pmapExt->rgVal.rg[enExt.i];
        while (pe != NULL) {
            TOCEntry* peNext = pe->pNext;
            if (!fINCR)
                HeapFree(Heap::hheap, 0, pe);
            pe = peNext;
        }
    }
    StatEnum enStat(pmapStat);
    while (enStat.next()) {
        TOCEntry* pe = pmapStat->rgVal.rg[enStat.i];
        while (pe != NULL) {
            TOCEntry* peNext = pe->pNext;
            if (!fINCR)
                HeapFree(Heap::hheap, 0, pe);
            pe = peNext;
        }
    }
    pmapExt->cUsed = 0;
    pmapExt->pisetUsed->setSize(0);
    pmapExt->pisetDeleted->setSize(0);
    pmapExt->rgKey.setSize(1);
    pmapExt->rgVal.setSize(1);
    pmapStat->cUsed = 0;
    pmapStat->pisetUsed->setSize(0);
    pmapStat->pisetDeleted->setSize(0);
    pmapStat->rgKey.setSize(1);
    pmapStat->rgVal.setSize(1);
}

// @ 0x00499650
// regs: eax = pext, ecx = this, ebx = ulAddend; ret 16
// Stores the 64-bit value of the (pext, ulAddend) entry; *pib is its offset in the TOC, *pfNew whether it was unset.
void TOCMgr::SetTOCEntry(EXTERNAL* pext, unsigned long ulAddend, unsigned __int64 va, unsigned long* pib,
                         bool* pfNew)
{
    unsigned int i;
    if (!pmapExt->find(pext, &i))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    TOCEntry* pe = pmapExt->rgVal.rg[i];
    for (;;) {
        if (pe == NULL)
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        if (pe->ulAddend == ulAddend)
            break;
        pe = pe->pNext;
    }
    if (pe->fSet) {
        if (pe->va != va) {
            if (!fIncrDbFile)
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
            pe->va = va;
        }
        *pfNew = false;
        *pib = pe->idx * cbEntry;
        return;
    }
    pe->va = va;
    pe->fSet = true;
    *pfNew = true;
    *pib = pe->idx * cbEntry;
}

// @ 0x00499730
// regs: eax = pmod, ecx = this, ebx; ret 20
void TOCMgr::SetTOCEntry(MOD* pmod, unsigned long isym, unsigned long ulAddend, unsigned __int64 va,
                         unsigned long* pib, bool* pfNew)
{
    StatID id;
    id.pmod = pmod;
    id.isym = isym;
    unsigned int i;
    if (!pmapStat->find(id, &i))
        Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
    TOCEntry* pe = pmapStat->rgVal.rg[i];
    for (;;) {
        if (pe == NULL)
            Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        if (pe->ulAddend == ulAddend)
            break;
        pe = pe->pNext;
    }
    if (pe->fSet) {
        if (pe->va != va) {
            if (!fIncrDbFile)
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
            pe->va = va;
        }
        *pfNew = false;
        *pib = pe->idx * cbEntry;
        return;
    }
    pe->va = va;
    pe->fSet = true;
    *pfNew = true;
    *pib = pe->idx * cbEntry;
}

// @ 0x00499810
// regs: edi = this; ret 4
// Drops the module's module-local entries onto the free list.
void TOCMgr::Remove(MOD* pmod)
{
    StatEnum en(pmapStat);
    while (en.next()) {
        StatID id = pmapStat->rgKey.rg[en.i];
        if (id.pmod == pmod) {
            TOCEntry* peHead = pmapStat->rgVal.rg[en.i];
            TOCEntry* peTail = peHead;
            while (peTail->pNext != NULL)
                peTail = peTail->pNext;
            peTail->pNext = pfree;
            pfree = peHead;
            if (!pmapStat->remove(id))
                Fatal(NULL, LNK_INTERNALERR, _ReturnAddress());
        }
    }
}

// @ 0x004998b0
// regs: ecx = n
template<> StatMap::IncrHeapMap(unsigned int n) : rgKey(n), rgVal(n)
{
    cUsed = 0;
    pisetUsed = new IncrISet;
    pisetDeleted = new IncrISet;
}

// @ 0x00499950
template<> void __cdecl StatMap::operator delete(void* pv)
{
    if (!fINCR)
        HeapFree(Heap::hheap, 0, pv);
}
// @ 0x00499950
template<> void __cdecl ExtMap::operator delete(void* pv)
{
    if (!fINCR)
        HeapFree(Heap::hheap, 0, pv);
}

// @ 0x00499970
template<> int StatEnum::next()
{
    i++;
    if ((unsigned int)i < pmap->rgKey.c) {
        do {
            unsigned int j = i;
            if (j < (pmap->pisetUsed->c << 5) && (pmap->pisetUsed->rg[j >> 5] & (1u << (j & 0x1f))))
                return 1;
            i++;
        } while ((unsigned int)i < pmap->rgKey.c);
    }
    return 0;
}
// @ 0x00499970
template<> int ExtEnum::next()
{
    i++;
    if ((unsigned int)i < pmap->rgKey.c) {
        do {
            unsigned int j = i;
            if (j < (pmap->pisetUsed->c << 5) && (pmap->pisetUsed->rg[j >> 5] & (1u << (j & 0x1f))))
                return 1;
            i++;
        } while ((unsigned int)i < pmap->rgKey.c);
    }
    return 0;
}

// @ 0x004999d0
template<> ExtMap::IncrHeapMap(unsigned int n) : rgKey(n), rgVal(n)
{
    cUsed = 0;
    pisetUsed = new IncrISet;
    pisetDeleted = new IncrISet;
}

// @ 0x00499a70
// regs: esi = n, edi = this
template<> IncrHeapArray<StatID>::IncrHeapArray(unsigned int n)
{
    StatID* p;
    if (n == 0) {
        p = NULL;
    } else {
        unsigned __int64 cb = (unsigned __int64)n * sizeof(StatID);
        unsigned int cbAlloc = (cb >> 32) != 0 ? (unsigned int)-1 : (unsigned int)cb;
        if (fINCR) {
            p = (StatID*)Malloc(cbAlloc);
        } else {
            p = (StatID*)HeapAlloc(Heap::hheap, 0, cbAlloc);
            if (p == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
        if (p != NULL) {
            for (unsigned int i = 0; i < n; i++)
                p[i] = StatID();
        }
    }
    rg = p;
    c = cAlloc = (p != NULL) ? n : 0;
}

// @ 0x00499b10
// regs: esi = this, edi = n
template<> IncrHeapArray<unsigned long>::IncrHeapArray(unsigned int n)
{
    unsigned long* p;
    if (n == 0) {
        p = NULL;
    } else {
        unsigned __int64 cb = (unsigned __int64)n * sizeof(unsigned long);
        unsigned int cbAlloc = (cb >> 32) != 0 ? (unsigned int)-1 : (unsigned int)cb;
        if (fINCR) {
            p = (unsigned long*)Malloc(cbAlloc);
        } else {
            p = (unsigned long*)HeapAlloc(Heap::hheap, 0, cbAlloc);
            if (p == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
    }
    rg = p;
    c = cAlloc = (p != NULL) ? n : 0;
}
// @ 0x00499b10
template<> IncrHeapArray<EXTERNAL*>::IncrHeapArray(unsigned int n)
{
    EXTERNAL** p;
    if (n == 0) {
        p = NULL;
    } else {
        unsigned __int64 cb = (unsigned __int64)n * sizeof(EXTERNAL*);
        unsigned int cbAlloc = (cb >> 32) != 0 ? (unsigned int)-1 : (unsigned int)cb;
        if (fINCR) {
            p = (EXTERNAL**)Malloc(cbAlloc);
        } else {
            p = (EXTERNAL**)HeapAlloc(Heap::hheap, 0, cbAlloc);
            if (p == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
    }
    rg = p;
    c = cAlloc = (p != NULL) ? n : 0;
}
// @ 0x00499b10
template<> IncrHeapArray<TOCEntry*>::IncrHeapArray(unsigned int n)
{
    TOCEntry** p;
    if (n == 0) {
        p = NULL;
    } else {
        unsigned __int64 cb = (unsigned __int64)n * sizeof(TOCEntry*);
        unsigned int cbAlloc = (cb >> 32) != 0 ? (unsigned int)-1 : (unsigned int)cb;
        if (fINCR) {
            p = (TOCEntry**)Malloc(cbAlloc);
        } else {
            p = (TOCEntry**)HeapAlloc(Heap::hheap, 0, cbAlloc);
            if (p == NULL)
                Fatal(NULL, LNK_OUTOFMEMORY);
        }
    }
    rg = p;
    c = cAlloc = (p != NULL) ? n : 0;
}

// the "slot found" tail of add: clear the deleted bit, set the live bit (growing the set)
#define INCRMAP_CLAIM_SLOT(i) \
    if ((i) < (pisetDeleted->c << 5)) \
        pisetDeleted->rg[(i) >> 5] &= ~(1 << ((i) & 0x1f)); \
    { IncrISet* pset = pisetUsed; \
      if (pset->ensureRoomFor(i)) \
          pset->rg[(i) >> 5] |= 1 << ((i) & 0x1f); }

// @ 0x00499b80
// regs: eax = this; ret 12
template<> int StatMap::add(StatID k, TOCEntry* v)
{
    unsigned int i;
    if (find(k, &i)) {
        rgVal.rg[i] = v;
        return 1;
    }
    INCRMAP_CLAIM_SLOT(i)
    rgKey.rg[i] = k;
    rgVal.rg[i] = v;
    grow();
    return 1;
}

// @ 0x00499c40
// regs: eax = this; ret 8
template<> int StatMap::remove(StatID k)
{
    unsigned int i;
    if (find(k, &i)) {
        if (i < (pisetUsed->c << 5))
            pisetUsed->rg[i >> 5] &= ~(1 << (i & 0x1f));
        IncrISet* pset = pisetDeleted;
        if (pset->ensureRoomFor(i))
            pset->rg[i >> 5] |= 1 << (i & 0x1f);
        cUsed--;
    }
    return 1;
}

// @ 0x00499cc0
// regs: eax = this; ret 8
template<> int ExtMap::add(EXTERNAL* k, TOCEntry* v)
{
    unsigned int i;
    if (find(k, &i)) {
        rgVal.rg[i] = v;
        return 1;
    }
    INCRMAP_CLAIM_SLOT(i)
    rgKey.rg[i] = k;
    rgVal.rg[i] = v;
    grow();
    return 1;
}

// the hash of a module-local symbol: h = h * 33 + byte over its 8 bytes (djb)
// @ 0x0049a460
template<> unsigned long __fastcall LHashClass<StatID, 0>::operator()(StatID id)
{
    const unsigned char* pb = (const unsigned char*)&id;
    unsigned long h = 0;
    for (int j = 0; j < 8; j++)
        h = h * 33 + pb[j];
    return h;
}

// @ 0x00499d70
// regs: edi = this; ret 12
// Slot of k, else (0) the first free slot on its probe chain, in *pi.
template<> int StatMap::find(StatID k, unsigned int* pi) const
{
    unsigned int cSlots = rgKey.c;
    LHashClass<StatID, 0> hash;
    unsigned int iHome = hash(k) % cSlots;
    unsigned int iFree = (unsigned int)-1;
    unsigned int j = iHome;
    do {
        if (j < (pisetUsed->c << 5) && (pisetUsed->rg[j >> 5] & (1 << (j & 0x1f)))) {
            if (k.pmod == rgKey.rg[j].pmod && k.isym == rgKey.rg[j].isym) {
                *pi = j;
                return 1;
            }
        } else {
            if (iFree == (unsigned int)-1)
                iFree = j;
            if (j >= (pisetDeleted->c << 5) || !(pisetDeleted->rg[j >> 5] & (1 << (j & 0x1f))))
                break;
        }
        j = (j + 1) & -(int)(j + 1 < cSlots);
    } while (j != iHome);
    *pi = iFree;
    return 0;
}

// @ 0x00499e50
// Once the live count reaches two thirds of the slots, rebuild into a map twice as big and swap.
template<> int StatMap::grow()
{
    cUsed++;
    if (cUsed >= (rgKey.c * 2) / 3 + 1) {
        StatMap mpNew(cUsed);
        if (!mpNew.rgKey.setSize(rgKey.c * 2) || !mpNew.rgVal.setSize(rgKey.c * 2))
            return 0;
        StatEnum en(this);
        while (en.next()) {
            if (!mpNew.add(rgKey.rg[en.i], rgVal.rg[en.i]))
                return 0;
        }
        swap(mpNew);
    }
    return 1;
}

// @ 0x00499fd0
// regs: edi = this; ret 4
template<> int IncrHeapArray<StatID>::setSize(unsigned int n)
{
    if (cAlloc < n) {
        unsigned int cGrown = (cAlloc * 3) >> 1;
        unsigned int cNew = (n <= cGrown) ? cGrown : n;
        unsigned __int64 cb = (unsigned __int64)cNew * sizeof(StatID);
        StatID* pNew = (StatID*)Malloc((cb >> 32) != 0 ? (unsigned int)-1 : (unsigned int)cb);
        if (pNew == NULL)
            return 0;
        for (unsigned int j = 0; j < cNew; j++)
            pNew[j] = StatID();
        if (rg != NULL) {
            for (unsigned int j = 0; j < c; j++)
                pNew[j] = rg[j];
            if (!fINCR)
                HeapFree(Heap::hheap, 0, rg);
        }
        rg = pNew;
        cAlloc = cNew;
    }
    c = n;
    return 1;
}

// @ 0x0049a090
// regs: edi = this; ret 8
template<> int ExtMap::find(EXTERNAL* k, unsigned int* pi) const
{
    unsigned int cSlots = rgKey.c;
    unsigned int iHome = ((unsigned int)k >> 3) % cSlots;
    unsigned int iFree = (unsigned int)-1;
    unsigned int j = iHome;
    do {
        if (j < (pisetUsed->c << 5) && (pisetUsed->rg[j >> 5] & (1 << (j & 0x1f)))) {
            if (rgKey.rg[j] == k) {
                *pi = j;
                return 1;
            }
        } else {
            if (iFree == (unsigned int)-1)
                iFree = j;
            if (j >= (pisetDeleted->c << 5) || !(pisetDeleted->rg[j >> 5] & (1 << (j & 0x1f))))
                break;
        }
        j = (j + 1) & -(int)(j + 1 < cSlots);
    } while (j != iHome);
    *pi = iFree;
    return 0;
}

// @ 0x0049a160
template<> int ExtMap::grow()
{
    cUsed++;
    if (cUsed >= (rgKey.c * 2) / 3 + 1) {
        ExtMap mpNew(cUsed);
        if (!mpNew.rgKey.setSize(rgKey.c * 2) || !mpNew.rgVal.setSize(rgKey.c * 2))
            return 0;
        ExtEnum en(this);
        while (en.next()) {
            if (!mpNew.add(rgKey.rg[en.i], rgVal.rg[en.i]))
                return 0;
        }
        swap(mpNew);
    }
    return 1;
}

// @ 0x0049a2e0
// regs: ebx = n, esi = this
template<> int IncrHeapArray<unsigned long>::setSize(unsigned int n)
{
    if (cAlloc < n) {
        unsigned int cGrown = (cAlloc * 3) >> 1;
        unsigned int cNew = (n <= cGrown) ? cGrown : n;
        unsigned __int64 cb = (unsigned __int64)cNew * sizeof(unsigned long);
        unsigned long* pNew = (unsigned long*)Malloc((cb >> 32) != 0 ? (unsigned int)-1 : (unsigned int)cb);
        if (pNew == NULL)
            return 0;
        if (rg != NULL) {
            for (unsigned int j = 0; j < c; j++)
                pNew[j] = rg[j];
            if (!fINCR)
                HeapFree(Heap::hheap, 0, rg);
        }
        rg = pNew;
        cAlloc = cNew;
    }
    c = n;
    return 1;
}
// @ 0x0049a2e0
template<> int IncrHeapArray<EXTERNAL*>::setSize(unsigned int n)
{
    if (cAlloc < n) {
        unsigned int cGrown = (cAlloc * 3) >> 1;
        unsigned int cNew = (n <= cGrown) ? cGrown : n;
        unsigned __int64 cb = (unsigned __int64)cNew * sizeof(EXTERNAL*);
        EXTERNAL** pNew = (EXTERNAL**)Malloc((cb >> 32) != 0 ? (unsigned int)-1 : (unsigned int)cb);
        if (pNew == NULL)
            return 0;
        if (rg != NULL) {
            for (unsigned int j = 0; j < c; j++)
                pNew[j] = rg[j];
            if (!fINCR)
                HeapFree(Heap::hheap, 0, rg);
        }
        rg = pNew;
        cAlloc = cNew;
    }
    c = n;
    return 1;
}
// @ 0x0049a2e0
template<> int IncrHeapArray<TOCEntry*>::setSize(unsigned int n)
{
    if (cAlloc < n) {
        unsigned int cGrown = (cAlloc * 3) >> 1;
        unsigned int cNew = (n <= cGrown) ? cGrown : n;
        unsigned __int64 cb = (unsigned __int64)cNew * sizeof(TOCEntry*);
        TOCEntry** pNew = (TOCEntry**)Malloc((cb >> 32) != 0 ? (unsigned int)-1 : (unsigned int)cb);
        if (pNew == NULL)
            return 0;
        if (rg != NULL) {
            for (unsigned int j = 0; j < c; j++)
                pNew[j] = rg[j];
            if (!fINCR)
                HeapFree(Heap::hheap, 0, rg);
        }
        rg = pNew;
        cAlloc = cNew;
    }
    c = n;
    return 1;
}

// @ 0x0049a370 ExtMap::~IncrHeapMap, @ 0x0049a370 StatMap::~IncrHeapMap: defined in the class (the two array
// destructors, inlined); the original has them out of line (ICF'd, edi = this)

// @ 0x0049a3b0
// regs: eax = other, ecx = this
// Exchanges the contents of two maps (the bit-set objects by value, the arrays and the count).
template<> void ExtMap::swap(ExtMap& m)
{
    IncrISet* p1 = m.pisetUsed;
    IncrISet* p2 = pisetUsed;
    IncrISet t = *p2; *p2 = *p1; *p1 = t;
    p1 = m.pisetDeleted;
    p2 = pisetDeleted;
    t = *p2; *p2 = *p1; *p1 = t;
    IncrHeapArray<EXTERNAL*> ak = rgKey; rgKey.rg = m.rgKey.rg; rgKey.c = m.rgKey.c; rgKey.cAlloc = m.rgKey.cAlloc;
    m.rgKey.rg = ak.rg; m.rgKey.c = ak.c; m.rgKey.cAlloc = ak.cAlloc;
    ak.rg = NULL;
    IncrHeapArray<TOCEntry*>* pav = &rgVal;
    TOCEntry** rgT = pav->rg; unsigned int cT = pav->c; unsigned int caT = pav->cAlloc;
    pav->rg = m.rgVal.rg; pav->c = m.rgVal.c; pav->cAlloc = m.rgVal.cAlloc;
    m.rgVal.rg = rgT; m.rgVal.c = cT; m.rgVal.cAlloc = caT;
    unsigned int cu = cUsed; cUsed = m.cUsed; m.cUsed = cu;
}
// @ 0x0049a3b0
template<> void StatMap::swap(StatMap& m)
{
    IncrISet* p1 = m.pisetUsed;
    IncrISet* p2 = pisetUsed;
    IncrISet t = *p2; *p2 = *p1; *p1 = t;
    p1 = m.pisetDeleted;
    p2 = pisetDeleted;
    t = *p2; *p2 = *p1; *p1 = t;
    StatID* rgK = rgKey.rg; unsigned int cK = rgKey.c; unsigned int caK = rgKey.cAlloc;
    rgKey.rg = m.rgKey.rg; rgKey.c = m.rgKey.c; rgKey.cAlloc = m.rgKey.cAlloc;
    m.rgKey.rg = rgK; m.rgKey.c = cK; m.rgKey.cAlloc = caK;
    TOCEntry** rgT = rgVal.rg; unsigned int cT = rgVal.c; unsigned int caT = rgVal.cAlloc;
    rgVal.rg = m.rgVal.rg; rgVal.c = m.rgVal.c; rgVal.cAlloc = m.rgVal.cAlloc;
    m.rgVal.rg = rgT; m.rgVal.c = cT; m.rgVal.cAlloc = caT;
    unsigned int cu = cUsed; cUsed = m.cUsed; m.cUsed = cu;
}
