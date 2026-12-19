// discardrva.obj (link.exe 0x43abf0-0x43ad04): the list of RVA ranges to discard (g_discardRva) and the growable
// array under it. Status: discardrva.md.
#include "link.h"

/* local declarations: to merge into the shared headers */
#ifndef LTCG_ROOTS
#define LTCG_ROOTS template<int> friend struct c2root_access
#endif

struct RVACB {                  // one discarded range
    unsigned long rva;          // 0x00
    unsigned long cb;           // 0x04
};

template <class T> class Array {        // growable array {rg, c, cAlloc}
    LTCG_ROOTS;
public:
    int setSize(unsigned int cNew);                     // 0x43ac40 (RVACB)
    T* rg;                      // 0x00
    unsigned int c;             // 0x04
    unsigned int cAlloc;        // 0x08
};

class DiscardRVA : public Array<RVACB> {
    LTCG_ROOTS;
public:
    void append(unsigned long rva, unsigned long cb);   // 0x43abf0
    bool fEnabled;              // 0x0c
};
extern class DiscardRVA g_discardRva;                   // 0x4b2d5c

// @ 0x0043abf0 (this is always g_discardRva)
void DiscardRVA::append(unsigned long rva, unsigned long cb)
{
    if (!fEnabled)
        return;
    unsigned int cNew = c + 1;
    if (cNew > 0x1fffffff)
        return;
    if (!setSize(cNew))
        return;
    rg[c - 1].rva = rva;
    rg[c - 1].cb = cb;
}

// @ 0x0043ac40 (this is always g_discardRva)
template <class T>
int Array<T>::setSize(unsigned int cNew)
{
    if (cNew > cAlloc) {
        unsigned int cGrow = cAlloc + cAlloc / 2;
        unsigned int cNewAlloc = cNew > cGrow ? cNew : cGrow;
        if (cNewAlloc > 0x1fffffff)
            cNewAlloc = 0x1fffffff;
        T* rgNew = (T*)PvAllocInl(cNewAlloc * sizeof(T));
        if (rg != NULL) {
            for (unsigned int i = 0; i < c; i++)
                rgNew[i] = rg[i];
            HeapFree(Heap::hheap, 0, rg);
        }
        rg = rgNew;
        cAlloc = cNewAlloc;
    }
    c = cNew;
    return 1;
}
template int Array<RVACB>::setSize(unsigned int);
