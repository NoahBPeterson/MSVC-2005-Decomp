// cmaptoken.obj (link.exe 0x4225a0-0x422a4b): CMapToken, the IMapToken callback of the metadata merge (old token ->
// new token, kept in a Map<uint,uint,HashClassCRC<uint>>), that map's add/grow/transfer, ISet::ensureRoomFor, and the
// 16 EnumMap/IncrEnumMap::release instances the linker folded into one body (0x422950).
// First draft, status: cmaptoken.md.  Compiled /EHsc (Map::grow has a Map local that is unwound).
#include "link.h"
#include <objbase.h>

#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

/* local declarations: to merge into the shared headers */

struct CON; struct MOD; struct EXTERNAL; struct TKMOD; struct TkEmitTCEInfo;
struct TOCMgr { struct TOCEntry; struct StatID; };

template<class T> class Array {
public:
    T* rg;                              // 0x00
    unsigned int c;                     // 0x04 elements in use
    unsigned int cMax;                  // 0x08 allocated
    int setSize(unsigned int cNew);
};
template<> int Array<unsigned long>::setSize(unsigned int cNew);       // image.obj 0x457d50
template<> int Array<unsigned int>::setSize(unsigned int cNew);

class ISet : public Array<unsigned long> {
    int ensureRoomFor(unsigned int i);  // 0x422a00 regs: eax=this ecx=i (private)
    template<class K, class V, class H> friend class Map;
    LTCG_ROOTS;
};

template<class T> class HashClassCRC { };
template<class T, int A, int B> class LHashClass2 { };
template<class T, int A> class LHashClass { };
class RvaTargetHashClass { };
struct WEAK_DEFAULT { };

template<class K, class V, class H> class Map {
public:
    Array<K> keys;                      // 0x00
    Array<V> vals;                      // 0x0c
    ISet present;                       // 0x18
    ISet deleted;                       // 0x24
    unsigned int cEntries;              // 0x30
    Map(unsigned int c);                // 0x498440
    ~Map();                             // 0x47a170
    int add(K k, V v);
    int transfer(K k, V* pv);
    void swap(Map<K, V, H>& other);     // 0x45f9f0
protected:
    int find(K k, unsigned int* pi) const;      // 0x498c00
    int grow(void);
    LTCG_ROOTS;
};

template<class K, class V, class H> class EnumMap {
public:
    virtual int next(void);             // 0x498df0
    virtual void reset(void);
    virtual void release(void);         // 0x422950
    Map<K, V, H>* pmap;                 // 0x04
    int i;                              // 0x08
};
template<class K, class V, class H> class IncrEnumMap {
public:
    virtual int next(void);
    virtual void reset(void);
    virtual void release(void);         // 0x422950
    Map<K, V, H>* pmap;
    int i;
};

typedef Map<unsigned int, unsigned int, HashClassCRC<unsigned int> > MapTk;

extern const GUID IID_IMapToken;        // 0x...: the IMapToken IID (cor.h)

class CMapToken {                       // IMapToken: Map(tkImp, tkEmit) is called by IMetaDataEmit::Merge
public:
    virtual long __stdcall QueryInterface(const GUID& riid, void** ppv);        // 0x4225a0
    virtual unsigned long __stdcall AddRef(void);                               // 0x4226f0
    virtual unsigned long __stdcall Release(void);                              // 0x422700
    virtual long __stdcall Map(unsigned int tkImp, unsigned int tkEmit);        // 0x422730
    MapTk map;                          // 0x04
    unsigned long cRef;                 // 0x38
};
class CMetadataHandler {                // another IMapToken implementation whose Map folds into CMapToken::Map
public:
    virtual long __stdcall Map(unsigned int tkImp, unsigned int tkEmit);        // 0x422730
    MapTk map;                          // 0x04
};

/* end of local declarations */

// @ 0x004225a0
long __stdcall CMapToken::QueryInterface(const GUID& riid, void** ppv)
{
    if (memcmp(&riid, &IID_IMapToken, sizeof(GUID)) != 0 && memcmp(&riid, &IID_IUnknown, sizeof(GUID)) != 0) {
        *ppv = NULL;
        return E_NOINTERFACE;
    }
    *ppv = this;
    AddRef();
    return 0;
}

// @ 0x004226f0
unsigned long __stdcall CMapToken::AddRef(void)
{
    return ++cRef;
}

// @ 0x00422700
unsigned long __stdcall CMapToken::Release(void)
{
    unsigned long c = --cRef;
    if (c == 0) {
        map.~MapTk();
        HeapFree(Heap::hheap, 0, this);
    }
    return c;
}

// @ 0x00422730
long __stdcall CMapToken::Map(unsigned int tkImp, unsigned int tkEmit)
{
    return map.add(tkImp, tkEmit) ? S_OK : E_OUTOFMEMORY;
}

// @ 0x00422730
long __stdcall CMetadataHandler::Map(unsigned int tkImp, unsigned int tkEmit)
{
    return map.add(tkImp, tkEmit) ? S_OK : E_OUTOFMEMORY;
}

// @ 0x00422760 regs: eax=this
template <> int MapTk::add(unsigned int k, unsigned int v)
{
    unsigned int i;
    if (find(k, &i)) {
        vals.rg[i] = v;
        return 1;
    }
    if (i == (unsigned int)-1)
        return 0;
    if (i < (deleted.c << 5))
        deleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (present.ensureRoomFor(i))
        present.rg[i >> 5] |= 1u << (i & 0x1f);
    keys.rg[i] = k;
    vals.rg[i] = v;
    grow();
    return 1;
}

// @ 0x00422820
template <> int MapTk::grow(void)
{
    cEntries++;
    if (keys.c * 2 / 3 + 1 <= cEntries) {
        MapTk mapNew(cEntries);
        unsigned int cNew = keys.c * 2;
        if (((cNew / 3) & ~1u) + 2 > 0x20000000 || !mapNew.keys.setSize(cNew) || !mapNew.vals.setSize(cNew))
            return 0;
        EnumMap<unsigned int, unsigned int, HashClassCRC<unsigned int> > e;
        e.pmap = this;
        e.i = -1;
        while (e.next()) {
            if (!mapNew.transfer(keys.rg[e.i], &vals.rg[e.i]))
                return 0;
        }
        swap(mapNew);
    }
    return 1;
}

// @ 0x00422950 (one body for all sixteen: HeapFree(this))
template <class K, class V, class H> void EnumMap<K, V, H>::release(void)
{
    HeapFree(Heap::hheap, 0, this);
}
template <class K, class V, class H> void IncrEnumMap<K, V, H>::release(void)
{
    HeapFree(Heap::hheap, 0, this);
}

// @ 0x00422950
template void EnumMap<unsigned int, unsigned int, HashClassCRC<unsigned int> >::release(void);
// @ 0x00422950
template void EnumMap<unsigned int, TkEmitTCEInfo*, HashClassCRC<unsigned int> >::release(void);
// @ 0x00422950
template void EnumMap<unsigned long, unsigned int, RvaTargetHashClass>::release(void);
// @ 0x00422950
template void EnumMap<unsigned short*, unsigned char, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<CON*, CON*, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<CON*, MOD*, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<CON*, Array<unsigned int>*, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<CON*, const char*, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<EXTERNAL*, EXTERNAL*, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<EXTERNAL*, unsigned __int64, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<MOD*, unsigned long, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void EnumMap<MOD*, Array<CON*>*, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void IncrEnumMap<EXTERNAL*, TOCMgr::TOCEntry*, LHashClass2<void*, 7, 3> >::release(void);
// @ 0x00422950
template void IncrEnumMap<TOCMgr::StatID, TOCMgr::TOCEntry*, LHashClass<TOCMgr::StatID, 0> >::release(void);

// @ 0x00422960 regs: eax=this
template <> int MapTk::transfer(unsigned int k, unsigned int* pv)
{
    unsigned int i;
    if (find(k, &i))
        return 0;
    if (i < (deleted.c << 5))
        deleted.rg[i >> 5] &= ~(1u << (i & 0x1f));
    if (present.ensureRoomFor(i))
        present.rg[i >> 5] |= 1u << (i & 0x1f);
    keys.rg[i] = k;
    vals.rg[i] = *pv;
    grow();
    return 1;
}

// @ 0x00422a00 regs: eax=this ecx=i
int ISet::ensureRoomFor(unsigned int i)
{
    unsigned int cdwNeed = (i >> 5) + 1;
    while (cdwNeed > c) {
        if (c + 1 > 0x20000000 || !setSize(c + 1))
            return 0;
        rg[c - 1] = 0;
    }
    return 1;
}
