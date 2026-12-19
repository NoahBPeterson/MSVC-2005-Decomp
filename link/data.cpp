// data.obj (link.exe 0x4324b0-0x432597): template instantiations: the Map constructor shared by three external
// maps and the Array<T> destructor shared by eleven array/set types (identical code folded by ICF).
// Status: data.md.
#include "link.h"

/* local declarations: to merge into the shared headers */
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

struct EXTERNAL; struct CON; struct MOD; struct LIB;
struct TKMOD { unsigned long a, b; };                   // 8-byte value types of the three Maps
struct WEAK_DEFAULT { unsigned long a, b; };
template <class K, int a, int b> class LHashClass2 { };

template <class K, class V, class H> class Map {        // open-addressing map: keys, values, and hash bookkeeping
    LTCG_ROOTS;
public:
    Map(unsigned int cInit);                                    // 0x4324b0
    K* rgkey;                   // 0x00
    unsigned int cEntries;      // 0x04
    unsigned int cUsed;         // 0x08
    V* rgval;                   // 0x0c
    unsigned int cAlloc;        // 0x10
    unsigned int cMax;          // 0x14
    unsigned int rgf18[8];      // 0x18..0x34 cleared
};

template <class T> class Array {                                // growable array {rg, c, cAlloc}
    LTCG_ROOTS;
public:
    ~Array();                                                   // 0x432580
    T* rg;                      // 0x00
    unsigned int c;             // 0x04
    unsigned int cAlloc;        // 0x08
};
class ISet {                                                    // bit set; first member is its heap block
    LTCG_ROOTS;
public:
    ~ISet();                                                    // 0x432580
    unsigned char* pb;          // 0x00
    unsigned int cb;            // 0x04
};

// @ 0x004324b0 Map<EXTERNAL*, TKMOD, LHashClass2<void*,7,3>>  (ICF: the same code for the three maps)
// @ 0x004324b0 Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*,7,3>>
// @ 0x004324b0 Map<EXTERNAL*, unsigned __int64, LHashClass2<void*,7,3>>
template <class K, class V, class H>
Map<K, V, H>::Map(unsigned int cInit)
{
    rgkey = (K*)PvAllocInl(cInit * sizeof(K));
    cUsed = cInit;
    cEntries = cInit;
    rgval = (V*)PvAllocInl(cInit * sizeof(V));
    cMax = cInit;
    cAlloc = cInit;
    memset(rgf18, 0, 0x1c);
}
template Map<EXTERNAL*, TKMOD, LHashClass2<void*, 7, 3> >::Map(unsigned int);
template Map<EXTERNAL*, WEAK_DEFAULT, LHashClass2<void*, 7, 3> >::Map(unsigned int);
template Map<EXTERNAL*, unsigned __int64, LHashClass2<void*, 7, 3> >::Map(unsigned int);

// @ 0x00432580 regs: eax=this  Array<char>
// @ 0x00432580 Array<unsigned int>
// @ 0x00432580 Array<unsigned long>
// @ 0x00432580 Array<char*>
// @ 0x00432580 Array<unsigned short*>
// @ 0x00432580 Array<CON*>
// @ 0x00432580 Array<EXTERNAL*>
// @ 0x00432580 Array<LIB*>
// @ 0x00432580 Array<MOD*>
// @ 0x00432580 Array<unsigned short const*>
template <class T>
Array<T>::~Array()
{
    if (rg != NULL)
        HeapFree(Heap::hheap, 0, rg);
}
template Array<char>::~Array();
template Array<unsigned int>::~Array();
template Array<unsigned long>::~Array();
template Array<char*>::~Array();
template Array<unsigned short*>::~Array();
template Array<CON*>::~Array();
template Array<EXTERNAL*>::~Array();
template Array<LIB*>::~Array();
template Array<MOD*>::~Array();
template Array<const unsigned short*>::~Array();

// @ 0x00432580 ISet
ISet::~ISet()
{
    if (pb != NULL)
        HeapFree(Heap::hheap, 0, pb);
}
